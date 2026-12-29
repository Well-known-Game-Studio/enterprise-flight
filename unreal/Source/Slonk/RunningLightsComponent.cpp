#include "RunningLightsComponent.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/SpotLightComponent.h"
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
	Lights.Reset();
	ClearInstances();
	Radii.Reset();
}

void URunningLightsComponent::SetLights(const TArray<FRunningLight>& InLights)
{
	ClearInstances();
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
