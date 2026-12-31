#include "RunningLightsComponent.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/SpotLightComponent.h"
#include "Components/DynamicMeshComponent.h"
#include "DynamicMesh/DynamicMeshAABBTree3.h"
#include "UDynamicMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "SlonkMaterials.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	// The engine sphere is 50 cm in radius.
	constexpr float MeshRadiusCm = 50.f;
	constexpr int32 CustomFloats = 6; // phase, period, mode, r, g, b
}

URunningLightsComponent::URunningLightsComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetGenerateOverlapEvents(false);
	CastShadow = false;
	bCastDynamicShadow = false;
	bAffectDistanceFieldLighting = false;
	bDisableCollision = true;
	SetMobility(EComponentMobility::Movable);
	SetTranslucentSortPriority(4);
	NumCustomDataFloats = CustomFloats;
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereFinder(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	if (SphereFinder.Succeeded())
	{
		SetStaticMesh(SphereFinder.Object);
	}
	LightMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(SlonkMaterials::RunningLightPath));
}

void URunningLightsComponent::BeginPlay()
{
	Super::BeginPlay();
	EnsureMaterial();
}

void URunningLightsComponent::EnsureMaterial()
{
	if (MID)
	{
		return;
	}
	if (UMaterialInterface* Mat = SlonkMaterials::LoadOrFallback(LightMaterial, TEXT("RunningLight")))
	{
		MID = UMaterialInstanceDynamic::Create(Mat, this);
		MID->SetScalarParameterValue(TEXT("Intensity"), Intensity * LightFade);
		SetMaterial(0, MID);
	}
}

void URunningLightsComponent::ClearLights()
{
	if (Housings) { Housings->DestroyComponent(); Housings = nullptr; }
	Lights.Reset();
	ClearInstances();
	Radii.Reset();
}

void URunningLightsComponent::SetLights(const TArray<FRunningLight>& InLights)
{
	ClearLights();
	Lights = InLights;
	NumCustomDataFloats = CustomFloats;
	for (const FRunningLight& L : Lights)
	{
		const int32 Index = AddInstance(FTransform(FRotator::ZeroRotator, L.LocalPosition, FVector(FMath::Max(L.RadiusCm, 1.f) / MeshRadiusCm)), false);
		if (Index < 0)
		{
			continue;
		}
		const FLinearColor C = L.Color * L.Brightness;
		SetCustomDataValue(Index, 0, L.Phase, false);
		SetCustomDataValue(Index, 1, FMath::Max(L.Period, 0.05f), false);
		SetCustomDataValue(Index, 2, (float)(uint8)L.Mode, false);
		SetCustomDataValue(Index, 3, C.R, false);
		SetCustomDataValue(Index, 4, C.G, false);
		SetCustomDataValue(Index, 5, C.B, false);
	}
	MarkRenderStateDirty();
	Radii.Reset();
	ScaleTimer = 0.f;
	EnsureMaterial();
}

// Keep the housing at its physical size. Only the luminous lens is allowed
// to grow at a distance. Snap once at fit-out, never during the render tick.
void URunningLightsComponent::SetHullLights(const TArray<FRunningLight>& InLights, UPrimitiveComponent* Surface, float LengthCm)
{
	if (!Surface || !GetOwner() || !GetStaticMesh() || InLights.IsEmpty() || GetOwner()->GetNetMode() == NM_DedicatedServer)
	{
		SetLights(InLights);
		return;
	}

	TArray<FRunningLight> Fitted = InLights;
	TArray<FTransform> Bases;
	const FTransform LocalToWorld = GetComponentTransform();
	const FCollisionQueryParams Query(SCENE_QUERY_STAT(NavigationLamp), true);
	// A generated ship starts cooking collision asynchronously during fit-out.
	// Query its completed triangles directly, with a single temporary index.
	auto* Generated = Cast<UDynamicMeshComponent>(Surface);
	const auto* Geometry = Generated ? &Generated->GetDynamicMesh()->GetMeshRef() : nullptr;
	TUniquePtr<UE::Geometry::FDynamicMeshAABBTree3> Tree;
	if (Geometry && Geometry->TriangleCount())
	{
		Tree = MakeUnique<UE::Geometry::FDynamicMeshAABBTree3>(Geometry);
	}
	for (FRunningLight& Lamp : Fitted)
	{
		Lamp.RadiusCm = FMath::Min(Lamp.RadiusCm, FMath::Clamp(LengthCm * .00046f, 7.f, 18.f));
		Lamp.Brightness *= Lamp.Mode == ERunningLightMode::Strobe ? .58f : .34f;
		const FVector P = LocalToWorld.TransformPosition(Lamp.LocalPosition);
		// A location can lie just inside a bevel. Cast from both sides of
		// each axis and reject distant surfaces across an opening.
		const double Reach = FMath::Max(LengthCm * .009, 4. * Lamp.RadiusCm);
		double Best = Reach;
		FVector Point = FVector::ZeroVector, Normal = FVector::ZeroVector;
		if (Tree)
		{
			using namespace UE::Geometry;
			const FTransform& HullToWorld = Surface->GetComponentTransform();
			const FVector Position = HullToWorld.InverseTransformPosition(P);
			double DistanceSquared;
			const int32 Face = Tree->FindNearestTriangle(Position, DistanceSquared);
			if (Face < 0) { continue; }
			const auto Nearest = TMeshQueries<FDynamicMesh3>::TriangleDistance(*Geometry, Face, Position);
			const FVector Skin = HullToWorld.TransformPosition(Nearest.ClosestTrianglePoint);
			Normal = LocalToWorld.InverseTransformVectorNoScale(HullToWorld.TransformVectorNoScale(Geometry->GetTriNormal(Face))).GetSafeNormal();
			if (Normal.IsNearlyZero()) { continue; }
			Point = LocalToWorld.InverseTransformPosition(Skin);
			Best = FVector::Dist(Skin,P);
		}
		else
		{
			for (const FVector& Axis : { FVector::ForwardVector, FVector::RightVector, FVector::UpVector })
			{
				const FVector Ray = LocalToWorld.TransformVectorNoScale(Axis) * Reach;
				for (double Side : {-1., 1.})
				{
					FHitResult Hit;
					if (!Surface->LineTraceComponent(Hit, P + Side * Ray, P - Side * Ray, Query)) { continue; }
					const double Dist = FVector::Dist(Hit.ImpactPoint, P);
					if (Dist >= Best || Hit.ImpactNormal.IsNearlyZero()) { continue; }
					Best = Dist;
					Point = LocalToWorld.InverseTransformPosition(Hit.ImpactPoint);
					Normal = LocalToWorld.InverseTransformVectorNoScale(Hit.ImpactNormal).GetSafeNormal();
				}
			}
		}
		if (Best >= Reach) { continue; }
		Lamp.LocalPosition = Point + Normal * (.30 * Lamp.RadiusCm);
		const double Size = Lamp.RadiusCm / MeshRadiusCm;
		Bases.Emplace(FRotationMatrix::MakeFromZ(Normal).ToQuat(), Point, FVector(1.105,1.105,.38) * Size);
	}
	MinAngularRadius = .00128f;
	MaxRadiusCm = .005f * LengthCm;
	SetLights(Fitted);
	if (Bases.IsEmpty()) { return; }
	Housings = NewObject<UInstancedStaticMeshComponent>(GetOwner(), NAME_None, RF_Transient);
	Housings->SetupAttachment(this);
	Housings->SetMobility(EComponentMobility::Movable);
	Housings->SetStaticMesh(GetStaticMesh());
	Housings->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Housings->SetGenerateOverlapEvents(false);
	Housings->SetCanEverAffectNavigation(false);
	Housings->SetCastShadow(false);
	Housings->SetReceivesDecals(false);
	Housings->SetVisibility(IsVisible());
	Housings->SetHiddenInGame(LightFade <= .01f);
	if (UMaterialInterface* Base = GetStaticMesh()->GetMaterial(0))
	{
		UMaterialInstanceDynamic* Metal = UMaterialInstanceDynamic::Create(Base, Housings);
		Metal->SetVectorParameterValue(TEXT("Color"), FLinearColor(.34f, .37f, .41f));
		Housings->SetMaterial(0, Metal);
	}
	Housings->RegisterComponent();
	Housings->AddInstances(Bases, false, false, false);
}

void URunningLightsComponent::SetFloodlights(const TArray<FHullFloodlight>& InFloods)
{
	for (USpotLightComponent* S : Floods)
	{
		if (S) { S->DestroyComponent(); }
	}
	Floods.Reset();
	FullCandela.Reset();
	AActor* Owner = GetOwner();
	if (!Owner)
	{
		return;
	}
	for (const FHullFloodlight& F : InFloods)
	{
		const FVector ToTarget = F.TargetPosition - F.LampPosition;
		const float Dist = FMath::Max((float)ToTarget.Size(), 100.f);
		USpotLightComponent* S = NewObject<USpotLightComponent>(Owner);
		if (!S)
		{
			continue;
		}
		S->SetupAttachment(this);
		S->SetMobility(EComponentMobility::Movable);
		S->SetRelativeLocation(F.LampPosition);
		S->SetRelativeRotation(ToTarget.Rotation());
		S->SetIntensityUnits(ELightUnits::Candelas);
		// Candela = lux at the patch times the lamp-to-patch distance in metres squared.
		const float Metres = Dist / 100.f;
		FullCandela.Add(F.Lux * Metres * Metres);
		S->SetIntensity(FullCandela.Last() * LightFade);
		S->SetLightColor(F.Color);
		S->SetAttenuationRadius(Dist * 1.5f);
		const float Outer = FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan(F.PatchRadiusCm / Dist)), 4.f, 68.f);
		S->SetOuterConeAngle(Outer);
		S->SetInnerConeAngle(Outer * 0.55f);
		S->CastShadows = false;
		S->SetCastShadows(false);
		S->bAffectsWorld = true;
		S->SetVisibility(IsVisible());
		S->RegisterComponent();
		Floods.Add(S);
	}
}

void URunningLightsComponent::SetLightFade(float Fraction)
{
	Fraction = FMath::Clamp(Fraction,0.f,1.f);
	if (LightFade == Fraction) { return; }
	LightFade = Fraction;
	if (Housings) { Housings->SetHiddenInGame(Fraction <= .01f); }
	if (MID) { MID->SetScalarParameterValue(TEXT("Intensity"), Intensity * Fraction); }
	for (int32 I=0; I<Floods.Num(); ++I)
	{
		if (Floods[I]) { Floods[I]->SetIntensity(FullCandela[I] * Fraction); }
	}
}

void URunningLightsComponent::ApplyScale(const FVector& Eye)
{
	// Scale relative to the largest bulb so small formation lights stay smaller than the main beacons.
	float RefRadius = 1.f;
	for (const FRunningLight& L : Lights)
	{
		RefRadius = FMath::Max(RefRadius, L.RadiusCm);
	}
	// Each by how far the eye is from it: by the hull's middle, a lamp ten metres off on a ship three hundred long was as big as
	// one is made to be read from there.
	const bool bAll = Radii.Num() != Lights.Num();
	bool bAny = bAll;
	Radii.SetNum(Lights.Num());
	TArray<FTransform> Transforms;
	Transforms.Reserve(Lights.Num());
	for (int32 i = 0; i < Lights.Num(); ++i)
	{
		const FRunningLight& L = Lights[i];
		const float Seen = FMath::Clamp((float)(FVector::Dist(Eye, L.LocalPosition) * MinAngularRadius), 0.f, MaxRadiusCm);
		const float R = FMath::Max(L.RadiusCm, Seen * (L.RadiusCm / RefRadius));
		if (bAll || FMath::Abs(R - Radii[i]) > FMath::Max(Radii[i], 1.f) * 0.05f) { Radii[i] = R; bAny = true; }
		Transforms.Add(FTransform(FRotator::ZeroRotator, L.LocalPosition, FVector(Radii[i] / MeshRadiusCm)));
	}
	if (bAny && Transforms.Num() > 0)
	{
		BatchUpdateInstancesTransforms(0, Transforms, false, true, false);
	}
}

void URunningLightsComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (Lights.Num() == 0 || !IsVisible())
	{
		return;
	}
	ScaleTimer -= DeltaTime;
	if (ScaleTimer > 0.f)
	{
		return;
	}
	ScaleTimer = 0.1f;
	const UWorld* World = GetWorld();
	const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (!PC || !PC->PlayerCameraManager)
	{
		return;
	}
	const double Distance = FVector::Dist(PC->PlayerCameraManager->GetCameraLocation(), GetComponentLocation());
	// Floodlights only matter when the hull is big on screen; switch them off beyond that to spare the lighting pass.
	const bool bFloodsOn = Distance < FloodlightRangeCm;
	for (USpotLightComponent* S : Floods)
	{
		if (S && S->IsVisible() != bFloodsOn)
		{
			S->SetVisibility(bFloodsOn);
		}
	}
	ApplyScale(GetComponentTransform().InverseTransformPosition(PC->PlayerCameraManager->GetCameraLocation()));
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/SlonkMeeting.h"
#include "CabinGlass.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkCabinGlass, "Slonk.Vessel.CabinGlass",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FSlonkCabinGlass::RunTest(const FString&)
{
	auto* Part=NewObject<UDynamicMesh>();
	const FVector Centre(60.,-200.,80.);
	SlonkGlass::Pane(Part,Centre,FVector(80.,16.,50.));
	const auto& Mesh=Part->GetMeshRef();
	TestEqual(TEXT("four reveals and glass"),Mesh.TriangleCount(),10);
	TestTrue(TEXT("the glass faces the way it is set"),Mesh.GetTriNormal(9).Y<-.99);
	TestTrue(TEXT("pane recessed behind outward lip"),Mesh.GetVertex(0).Y<Mesh.GetVertex(4).Y && Mesh.GetVertex(4).Y<Centre.Y);
	SlonkGlass::Port(Part,Centre,Centre+FVector(0.,-18.,0.),9.,10);
	const int32 End=Mesh.MaxTriangleID();
	SlonkMesh::Box(Part,Centre,FVector(8.));
	const auto* UV=Mesh.Attributes()->PrimaryUV();
	for (int32 T : Mesh.TriangleIndicesItr())
	{
		if (!TestTrue(TEXT("UV present"),UV->IsSetTriangle(T))) { return false; }
		const auto Indices=UV->GetTriangle(T);
		for (int32 J=0; J<3; ++J)
		{
			const FVector2f Coord=UV->GetElement(Indices[J]);
			TestEqual(TEXT("window type or steady equipment"),FMath::FloorToInt(Coord.X*.5f),T<10 ? 1 : T<End ? 2 : 0);
		}
	}
	return true;
}

// Every flat window of every kind of ship is set in her side and looks out of it.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkWindowsFaceOut, "Slonk.Vessel.WindowsFaceOut",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FSlonkWindowsFaceOut::RunTest(const FString&)
{
	SlonkTest::FMeeting Scene(TEXT("WindowsFaceOut"));
	for (int32 I = 1; I <= int32(EStarshipClass::TellariteTug); ++I)
	{
		const auto Type = EStarshipClass(I);
		if (Type == EStarshipClass::Visitor) { continue; }   // (Slonk.Vessel.SpaceCulture sees to those.)
		// (Those whose windows are in the paint of their hulls, or are all round ports.)
		const bool bPainted = Type == EStarshipClass::Constitution || Type == EStarshipClass::Miranda || Type == EStarshipClass::Excelsior || Type == EStarshipClass::Freighter
			|| Type == EStarshipClass::OrionInterceptor || Type == EStarshipClass::TellariteCruiser;
		for (int32 Seed = 66; Seed < 69; ++Seed)
		{
			const FString Label = FString::Printf(TEXT("%s %d"), SlonkDesign::ClassName(Type), Seed);
			auto* Ship = Scene.Add(Type, *Label, FVector(10. * I, 10. * Seed, 0.), Seed);
			Ship->Hull->bUseAsyncCooking = false;
			Ship->Rebuild();
			const auto Fit = SlonkGlass::Fit(Ship->GlowWarm->GetDynamicMesh()->GetMeshRef(), Ship->Hull->GetDynamicMesh()->GetMeshRef(), Ship->SizeCm);
			if (Fit.Turned || Fit.Loose) { AddInfo(FString::Printf(TEXT("%s: the first of them at %s of her length"), *Label, *Fit.First.ToString())); }
			TestEqual(Label + TEXT(": windows that look inward"), Fit.Turned, 0);
			TestEqual(Label + TEXT(": windows set in nothing"), Fit.Loose, 0);
			TestTrue(Label + TEXT(": windows in the open"), bPainted || Fit.All > Fit.Covered);
			Scene.Ships.Pop(); Ship->Destroy();
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkAlienRunningLights, "Slonk.Vessel.AlienRunningLights",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FSlonkAlienRunningLights::RunTest(const FString&)
{
	SlonkTest::FMeeting Scene(TEXT("AlienRunningLights"));
	int32 Seed = 68;
	for (const auto Type : { EStarshipClass::Ktinga, EStarshipClass::Dderidex, EStarshipClass::OrionPirate,
		EStarshipClass::AndorianCruiser, EStarshipClass::VulcanCruiser, EStarshipClass::TellariteCruiser })
	{
		const FString Label = SlonkDesign::ClassName(Type);
		auto* Ship = Scene.Add(Type, *Label, FVector(Seed, 0., 0.), Seed);
		++Seed;
		Ship->Hull->bUseAsyncCooking = false;
		Ship->Rebuild();
		auto* Glass = Cast<UMaterialInstanceDynamic>(Ship->GlowWarm->GetMaterial(0));
		if (TestNotNull(Label + TEXT(" warm material"), Glass))
		{
			TestEqual(Label + TEXT(" cabin shader"), Glass->Parent->GetFName(), FName(TEXT("M_CabinGlass")));
			const float Fraction = Glass->K2_GetScalarParameterValue(TEXT("Occupancy"));
			TestTrue(Label + TEXT(" mixed occupancy"), Fraction > .6f && Fraction < .9f);
		}
		const auto& Warm = Ship->GlowWarm->GetDynamicMesh()->GetMeshRef();
		const auto* UV = Warm.Attributes()->PrimaryUV();
		bool Tagged = false;
		for (int32 T : Warm.TriangleIndicesItr())
		{
			if (UV->IsSetTriangle(T) && UV->GetElement(UV->GetTriangle(T).A).X > 2.f) { Tagged = true; break; }
		}
		TestTrue(Label + TEXT(" tagged glazing"), Tagged);
		auto* Pair = Ship->RunningLights.Get();
		TestEqual(Label + TEXT(" lens pair"), Pair->GetInstanceCount(), 2);
		UInstancedStaticMeshComponent* Bases = nullptr;
		for (USceneComponent* Child : Pair->GetAttachChildren())
		{
			if (auto* Mesh = Cast<UInstancedStaticMeshComponent>(Child)) { Bases = Mesh; }
		}
		if (!TestNotNull(Label + TEXT(" mounted lamps"), Bases)) { continue; }
		TestEqual(Label + TEXT(" both seated"), Bases->GetInstanceCount(), 2);
		Pair->SetLightFade(0.f);
		TestTrue(Label + TEXT(" hidden fittings under cloak"), Bases->bHiddenInGame);
		Pair->SetLightFade(1.f);
		TestFalse(Label + TEXT(" visible after reveal"), Bases->bHiddenInGame);
	}
	return true;
}
#endif
