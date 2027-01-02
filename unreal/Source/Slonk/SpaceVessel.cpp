#include "SpaceVessel.h"
#include "HullScarComponent.h"
#include "PhotonTorpedo.h"
#include "ImperialStations.h"
#include "Misc/AutomationTest.h"
#include "DynamicMesh/DynamicMeshAttributeSet.h"
#include "StationKit.h"
#include "SpaceCulture.h"
#include "DynamicMeshEditor.h"
#include "VesselDesign.h"
#include "ShuttlecraftPawn.h"
#include "BorgCube.h"
#include "ContactWatch.h"
#include "ScienceScannerComponent.h"
#include "ShipConduct.h"
#include "Standing.h"
#include "StarSystem.h"
#include "GameClock.h"
#include "WarpDriveComponent.h"
#include "Kismet/GameplayStatics.h"
#include "ShipSystemsComponent.h"
#include "PersonPawn.h"
#include "CrewRoster.h"
#include "Fleet.h"

#include "Components/DynamicMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "ExplosionEffect.h"
#include "HullDebris.h"
#include "Engine/World.h"
#include "GeometryScript/MeshNormalsFunctions.h"
#include "MeshPrims.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "SlonkMaterials.h"
#include "SlonkLoadSubsystem.h"
#include "PlanetBody.h"
#include "SpaceTarget.h"
#include "ShieldComponent.h"
#include "RunningLightsComponent.h"
#include "Engine/DamageEvents.h"
#include "UDynamicMesh.h"
#include "StarshipMovementComponent.h"
#include "StarshipPawn.h"
#include "Missions.h"
#include "WarpFlash.h"
#include "SlonkGameMode.h"
#include "FloatingOriginComponent.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"

namespace
{
	UDynamicMeshComponent* MakePart(AActor* Owner, const TCHAR* Name, USceneComponent* Parent, bool bCollide)
	{
		UDynamicMeshComponent* C = Owner->CreateDefaultSubobject<UDynamicMeshComponent>(Name);
		C->SetupAttachment(Parent);
		C->SetMobility(EComponentMobility::Movable);
		C->SetGenerateOverlapEvents(false);
		C->CastShadow = false;
		C->bCastDynamicShadow = false;
		C->bAffectDistanceFieldLighting = false;
		if (bCollide)
		{
			C->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
			C->SetCollisionObjectType(ECC_WorldDynamic);
			C->SetCollisionResponseToAllChannels(ECR_Block);
			C->EnableComplexAsSimpleCollision();
			C->bUseAsyncCooking = true;
		}
		else
		{
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
		return C;
	}

	using namespace SlonkMesh;

	/** Moves a finished scratch mesh into the component. The hulls are built in detached UDynamicMesh objects:
	 *  every GeometryScript append on a component's own mesh broadcasts a change and the component rebuilds its
	 *  render data, which made a few thousand boxes (the Borg cube) take half a minute. */
	void Finish(UDynamicMeshComponent* C, UDynamicMesh* Scratch, bool HardSurface=false, bool SuppliedNormals=false)
	{
		if (!C || !Scratch) { return; }
		FGeometryScriptCalculateNormalsOptions NO;
		if (HardSurface)
		{
			FGeometryScriptSplitNormalsOptions Split;
			Split.OpeningAngleDeg=24.f;
			UGeometryScriptLibrary_MeshNormalsFunctions::ComputeSplitNormals(Scratch,Split,NO);
		}
		else if (!SuppliedNormals) { UGeometryScriptLibrary_MeshNormalsFunctions::RecomputeNormals(Scratch, NO); }
		C->GetDynamicMesh()->SetMesh(MoveTemp(Scratch->GetMeshRef()));
		C->NotifyMeshUpdated();
		C->UpdateCollision(false);
	}
}

ASpaceVessel::ASpaceVessel()
{
	PrimaryActorTick.bCanEverTick = true;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Movable);
	SetRootComponent(Root);
	Hull = MakePart(this, TEXT("Hull"), Root, true);
	Glow = MakePart(this, TEXT("Glow"), Root, false);
	GlowWarm = MakePart(this, TEXT("GlowWarm"), Root, false);
	Shield = CreateDefaultSubobject<UShieldComponent>(TEXT("Shield"));
	Shield->SetupAttachment(Root);
	RunningLights = CreateDefaultSubobject<URunningLightsComponent>(TEXT("RunningLights"));
	RunningLights->SetupAttachment(Root);
	HullMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(SlonkMaterials::HullPath));
	GlowMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(SlonkMaterials::GlowPath));
	Tags.Add(ASpaceTarget::TargetableTag);
}

void ASpaceVessel::SetBeyondHorizon(bool bBeyond)
{
	bBeyondHorizon = bBeyond;
	ApplyHidden();
}

void ASpaceVessel::ApplyHidden()
{
	const bool bHide = bBeyondHorizon || WantsHidden();
	SetActorHiddenInGame(bHide);
	SetMainVisible(!bHide);
}

void ASpaceVessel::SetMainVisible(bool bVisible)
{
	if (Hull) { Hull->SetVisibility(bVisible); }
	if (Glow) { Glow->SetVisibility(bVisible); }
	if (GlowWarm) { GlowWarm->SetVisibility(bVisible); }
	if (RunningLights) { RunningLights->SetVisibility(bVisible, true); }
}

FVector ASpaceVessel::ToUniverse(const FVector& World) const
{
	if (const UFloatingOriginComponent* Origin = ASlonkGameMode::FindFloatingOrigin(GetWorld()))
	{
		return Origin->WorldToUniverse(World);
	}
	return World;
}

FVector ASpaceVessel::ToWorld(const FVector& Universe) const
{
	if (const UFloatingOriginComponent* Origin = ASlonkGameMode::FindFloatingOrigin(GetWorld()))
	{
		return Origin->UniverseToWorld(Universe);
	}
	return Universe;
}

void ASpaceVessel::PlaceNow(const FVector& Location)
{
	SetActorLocation(Location);
	SetBeyondHorizon(IsLocationBeyondHorizon(GetVisualLocation()));
}

void ASpaceVessel::PreRegisterAllComponents()
{
	Super::PreRegisterAllComponents();
	SetBeyondHorizon(IsLocationBeyondHorizon(PreRegistrationLocation(this)));
}

void ASpaceVessel::BeginPlay()
{
	Super::BeginPlay();
	Health = MaxHealth;
	QueueBuild();
	SlonkMaterials::KeepDecalsOff(*this);
}

void ASpaceVessel::QueueBuild()
{
	// Built through the load queue so the first seconds of a level show progress instead of one long frame.
	USlonkLoadSubsystem::Enqueue(this, FString::Printf(TEXT("Building %s"), *GetDisplayName()), [this]() { Rebuild(); }, LoadWeight);
}

namespace
{
	UMaterialInterface* PlatedParent(UMaterialInterface* Base)
	{
		if (Base && Base->GetPathName()==SlonkMaterials::HullPath)
		{
			if (auto* Plated=LoadObject<UMaterialInterface>(nullptr,
				TEXT("/Game/Slonk/Materials/Plating/M_Hull_Plated.M_Hull_Plated"))) { return Plated; }
		}
		return Base;
	}
}

static void CultureFinish(UMaterialInstanceDynamic* Mat,int32 Key,float Size,bool Station,int32 Slot)
{
	if (!Mat) { return; }
	const int32 Family=SlonkCulture::FamilyIndex(Key);
	Mat->SetScalarParameterValue(TEXT("PlateRadius"),Size*.32f);
	Mat->SetScalarParameterValue(TEXT("PlateCourses"),Station?32.f:Family==1?27.f:13.f);
	Mat->SetScalarParameterValue(TEXT("PlateSectors"),Family==0?48.f:36.f);
	Mat->SetScalarParameterValue(TEXT("PlateStrength"),Slot==0?.94f:Slot==2?.35f:0.f);
	Mat->SetScalarParameterValue(TEXT("PlateRadial"),(Station && Family!=1) || Family==0?1.f:0.f);
	Mat->SetScalarParameterValue(TEXT("PlateSeed"),float(uint32(Key)%1024));
	Mat->SetScalarParameterValue(TEXT("PlateStyle"),Family==0?0.f:Family==1?3.f:2.f);
	Mat->SetScalarParameterValue(TEXT("PlateShear"),Family==1?.26f:.04f);
	Mat->SetScalarParameterValue(TEXT("PlateContrast"),Family==1?.135f:.22f);
	Mat->SetScalarParameterValue(TEXT("PlateGloss"),Family==1?.095f:.18f);
	Mat->SetVectorParameterValue(TEXT("PlateTint"),Family==0?FLinearColor(.74f,1.f,1.38f):
		Family==1?FLinearColor(1.34f,.88f,.69f):FLinearColor(1.26f,.73f,1.42f));
	if (Family>=3)
	{
		Mat->SetScalarParameterValue(TEXT("PlateStyle"),Family==4?3.f:1.f);
		Mat->SetScalarParameterValue(TEXT("PlateStrength"),Slot==0?(Family==3?.22f:.8f):0.f);
		Mat->SetScalarParameterValue(TEXT("PlateRadial"),0.f);
		Mat->SetScalarParameterValue(TEXT("PlateShear"),Family==5?.37f:0.f);
		Mat->SetScalarParameterValue(TEXT("PlateContrast"),Family==4?.13f:.18f);
		Mat->SetVectorParameterValue(TEXT("PlateTint"),Family==3?FLinearColor(.61f,.88f,1.45f):FLinearColor(1.16f,1.f,.84f));
	}
	if (Slot>0)
	{
		Mat->SetScalarParameterValue(TEXT("Roughness"),Slot==1?.61f:.29f);
		Mat->SetScalarParameterValue(TEXT("Metallic"),Slot==1?.28f:Family==2?.12f:.65f);
	}
}

void ASpaceVessel::ApplyMaterials()
{
	const auto* Station=Cast<ASpaceStation>(this);
	const auto* Ship=Cast<AProceduralStarship>(this);
	const bool Yard=Station && SlonkYards::IsYard(Station->GetBuiltStyle());
	const bool Native=(Station && Station->GetBuiltStyle()==EStationStyle::NativeOrbital) ||
		(Ship && Ship->GetBuiltClass()==EStarshipClass::Visitor && CivilizationSeed!=0);
	if (!HullMID)
	{
		if (UMaterialInterface* Mat = SlonkMaterials::LoadOrFallback(HullMaterial, TEXT("Hull"), true))
		{
			if (Yard || Native || (Ship && SlonkDesign::UsesPlating(Ship->GetBuiltClass()))) { Mat=PlatedParent(Mat); }
			HullMID = UMaterialInstanceDynamic::Create(Mat, this);
		}
	}
	if (!GlowMID)
	{
		if (UMaterialInterface* Mat = SlonkMaterials::LoadOrFallback(GlowMaterial, TEXT("Glow"), false))
		{
			GlowMID = UMaterialInstanceDynamic::Create(Mat, this);
		}
	}
	// A dynamic mesh component ignores SetMaterial until it has material slots; ConfigureMaterialSet always applies.
	if (HullMID)
	{
		HullMID->SetVectorParameterValue(TEXT("HullColor"), HullColor);
		HullMID->SetScalarParameterValue(TEXT("PanelScale"), 400.f / FMath::Max(SizeCm, 1.f));
		HullMID->SetScalarParameterValue(TEXT("Roughness"), HullRoughness);
		HullMID->SetScalarParameterValue(TEXT("Metallic"), HullMetallic);
		HullMID->SetScalarParameterValue(TEXT("Specular"), HullSpecular);
		ApplyWindowParams(HullMID);
		if (Yard) { SlonkYards::Finish(HullMID,Station->GetBuiltStyle(),SizeCm,Seed,0); }
		if (Native) { CultureFinish(HullMID,CivilizationSeed,SizeCm,Station!=nullptr,0); }
		TArray<UMaterialInterface*> Set = { HullMID.Get() };
		AccentMIDs.SetNum(HullAccentColors.Num());
		for (int32 i = 0; i < HullAccentColors.Num(); ++i)
		{
			if (!AccentMIDs[i])
			{
				AccentMIDs[i] = UMaterialInstanceDynamic::Create(HullMID->Parent, this);
			}
			AccentMIDs[i]->SetVectorParameterValue(TEXT("HullColor"), HullAccentColors[i]);
			AccentMIDs[i]->SetScalarParameterValue(TEXT("PanelScale"), 400.f / FMath::Max(SizeCm, 1.f));
			AccentMIDs[i]->SetScalarParameterValue(TEXT("Roughness"), HullRoughness);
			AccentMIDs[i]->SetScalarParameterValue(TEXT("Metallic"), HullMetallic);
			AccentMIDs[i]->SetScalarParameterValue(TEXT("Specular"), HullSpecular);
			ApplyWindowParams(AccentMIDs[i]);
			if (Yard) { SlonkYards::Finish(AccentMIDs[i],Station->GetBuiltStyle(),SizeCm,Seed,i+1); }
			if (Native) { CultureFinish(AccentMIDs[i],CivilizationSeed,SizeCm,Station!=nullptr,i+1); }
			Set.Add(AccentMIDs[i]);
		}
		Hull->ConfigureMaterialSet(Set);
	}
	if (GlowMID)
	{
		GlowMID->SetVectorParameterValue(TEXT("GlowColor"), GlowColor);
		GlowMID->SetScalarParameterValue(TEXT("Intensity"), GlowIntensity);
		Glow->ConfigureMaterialSet({ GlowMID.Get() });
	}
	const bool Cabins=Native || (Ship && SlonkDesign::UsesPlating(Ship->GetBuiltClass()) &&
		!SlonkDesign::IsFleetClass(Ship->GetBuiltClass()));
	if (GlowMID)
	{
		UMaterialInterface* Parent=GlowMID->Parent;
		if (Cabins)
		{
			if (auto* Glass=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Slonk/Materials/M_CabinGlass.M_CabinGlass")))
			{
				Parent=Glass;
			}
		}
		if (!WarmMID || WarmMID->Parent!=Parent) { WarmMID=UMaterialInstanceDynamic::Create(Parent,this); }
	}
	if (WarmMID && GlowWarm)
	{
		WarmMID->SetVectorParameterValue(TEXT("GlowColor"), WarmGlowColor);
		WarmMID->SetScalarParameterValue(TEXT("Intensity"), GlowIntensity);
		if (Cabins)
		{
			const uint32 Layout=uint32(Seed)*2654435761u ^ uint32(CivilizationSeed)*2246822519u;
			WarmMID->SetScalarParameterValue(TEXT("LayoutSeed"),float(Layout%4093u));
			WarmMID->SetScalarParameterValue(TEXT("Occupancy"),(Station ? .79f : .69f)+float(Layout>>24)*.00055f);
			WarmMID->SetScalarParameterValue(TEXT("Cycle"),90.f+float((Layout>>16)%37u));
		}
		GlowWarm->ConfigureMaterialSet({ WarmMID.Get() });
	}
}

void ASpaceVessel::ApplyWindowParams(UMaterialInstanceDynamic* MID) const
{
	if (!MID)
	{
		return;
	}
	MID->SetVectorParameterValue(TEXT("WindowSaucerCenter"), FLinearColor(WindowSaucerCenter.X, WindowSaucerCenter.Y, WindowSaucerCenter.Z, 1.f));
	MID->SetScalarParameterValue(TEXT("WindowSaucerRadius"), WindowSaucerRadius);
	MID->SetScalarParameterValue(TEXT("WindowSaucerThickness"), WindowSaucerThickness);
	MID->SetScalarParameterValue(TEXT("WindowHullMaxY"), WindowHullMaxY);
	MID->SetScalarParameterValue(TEXT("WindowHullMaxZ"), WindowHullMaxZ);
	MID->SetScalarParameterValue(TEXT("WindowHullMinZ"), WindowHullMinZ);
	MID->SetScalarParameterValue(TEXT("WindowHullMinX"), WindowHullMinX);
	MID->SetScalarParameterValue(TEXT("WindowHullMaxX"), WindowHullMaxX);
	MID->SetScalarParameterValue(TEXT("WindowPitch"), WindowPitch);
	MID->SetScalarParameterValue(TEXT("WindowDeck"), WindowDeck);
	MID->SetScalarParameterValue(TEXT("WindowGlow"), WindowGlow);
	MID->SetScalarParameterValue(TEXT("WindowOnFraction"), WindowOnFraction);
	MID->SetVectorParameterValue(TEXT("WindowRingA"), FLinearColor((float)WindowRingA.X, (float)WindowRingA.Y, (float)WindowRingA.Z, 1.f));
	MID->SetScalarParameterValue(TEXT("WindowRingAHeight"), (float)WindowRingA.W);
	MID->SetVectorParameterValue(TEXT("WindowRingB"), FLinearColor((float)WindowRingB.X, (float)WindowRingB.Y, (float)WindowRingB.Z, 1.f));
	MID->SetScalarParameterValue(TEXT("WindowRingBHeight"), (float)WindowRingB.W);
	MID->SetScalarParameterValue(TEXT("WindowPaneW"), WindowPaneW);
	MID->SetScalarParameterValue(TEXT("WindowPaneH"), WindowPaneH);
}

void ASpaceVessel::Rebuild()
{
	UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld() || !Hull || !Glow)
	{
		return;
	}
	// Scratch meshes with no listeners; Finish moves them into the components in one step each.
	UDynamicMesh* HM = NewObject<UDynamicMesh>(this, NAME_None, RF_Transient);
	UDynamicMesh* GM = NewObject<UDynamicMesh>(this, NAME_None, RF_Transient);
	WarmMesh = GlowWarm ? NewObject<UDynamicMesh>(this, NAME_None, RF_Transient) : nullptr;
	FRandomStream Rng(Seed);
	PendingLights.Reset();
	PendingFloods.Reset();
	CurrentMaterialID() = 0;
	BuildMeshes(HM, GM, Rng);
	CurrentMaterialID() = 0;
	// Measure before Finish moves the meshes. Include luminous appendages and offset spires.
	MeshRadiusCm = 0.f;
	for (UDynamicMesh* Part : { HM, GM, WarmMesh })
	{
		if (!Part) { continue; }
		double RadiusSquared = 0.;
		const auto& Mesh = Part->GetMeshRef();
		for (const int32 Vertex : Mesh.VertexIndicesItr())
		{
			RadiusSquared = FMath::Max(RadiusSquared, Mesh.GetVertex(Vertex).SizeSquared());
		}
		MeshRadiusCm = FMath::Max(MeshRadiusCm, FMath::CeilToFloat(FMath::Sqrt(RadiusSquared)));
	}
	// Keep the old horizontal clearance. Solve the ellipsoid equation for
	// the smallest vertical axis enclosing every hull and light vertex.
	double ShieldHeight = 0.;
	if (Shield && IsA<AProceduralStarship>())
	{
		const double R = FMath::Max(1., GetBoundingRadiusCm() * 1.15);
		double HeightSquared = FMath::Square(.29 * R);
		for (UDynamicMesh* Part : { HM, GM, WarmMesh })
		{
			if (!Part) { continue; }
			const auto& Mesh = Part->GetMeshRef();
			for (const int32 Vertex : Mesh.VertexIndicesItr())
			{
				const FVector P = Mesh.GetVertex(Vertex);
				const double Room = 1. - P.SizeSquared2D() / (R * R);
				HeightSquared = FMath::Max(HeightSquared, P.Z * P.Z / FMath::Max(Room, .001));
			}
		}
		ShieldHeight = FMath::Min(R, 1.19 * FMath::Sqrt(HeightSquared));
	}
	const auto* Orbital=Cast<ASpaceStation>(this);
	const bool Crystalline=Orbital && Orbital->GetBuiltStyle()==EStationStyle::NativeOrbital &&
		SlonkCulture::FamilyIndex(CivilizationSeed)==3;
	Finish(Hull, HM, IsA<AProceduralStarship>() || Crystalline, bSuppliesNormals);
	Finish(Glow, GM, false, bSuppliesNormals);
	if (GlowWarm) { Finish(GlowWarm, WarmMesh, false, bSuppliesNormals); }
	WarmMesh = nullptr;
	bBuilt = true;
	ApplyMaterials();
	if (RunningLights)
	{
		RunningLights->MaxRadiusCm = SizeCm * 0.012f;
		RunningLights->MinAngularRadius = 0.002f;
		const auto* Vessel=Cast<AProceduralStarship>(this);
		if ((Orbital && Orbital->GetBuiltStyle()==EStationStyle::NativeOrbital) ||
			(Vessel && Vessel->GetBuiltClass()==EStarshipClass::Visitor && CivilizationSeed!=0))
		{
			SlonkCulture::Markers(CivilizationSeed,Seed,Orbital!=nullptr,Hull->GetDynamicMesh(),SizeCm,PendingLights);
			RunningLights->SetHullLights(PendingLights,Hull,SizeCm);
		}
		else if (Vessel && SlonkDesign::UsesPlating(Vessel->GetBuiltClass()))
		{
			const auto Class = Vessel->GetBuiltClass();
			if (!SlonkDesign::IsFleetClass(Class))
			{
				// A matched port/starboard pair, with each vessel on its own clock.
				// Keep the authored fitting points and use no layout RNG.
				const FLinearColor Tint = SlonkDesign::IsKlingon(Class) ? FLinearColor(1.f,.18f,.036f) :
					SlonkDesign::IsRomulan(Class) ? FLinearColor(.39f,1.f,.45f) :
					SlonkDesign::IsAndorian(Class) ? FLinearColor(.43f,.81f,1.f) :
					SlonkDesign::IsVulcan(Class) ? FLinearColor(1.f,.68f,.37f) :
					SlonkDesign::IsTellarite(Class) ? FLinearColor(1.f,.37f,.084f) : FLinearColor(1.f,.77f,.16f);
				for (auto& Lamp : PendingLights)
				{
					Lamp.Color = Tint;
					Lamp.Phase = float((uint32(Seed)*2654435761u) >> 16) / 65536.f;
					if (SlonkDesign::IsKlingon(Class)) { Lamp.Mode = ERunningLightMode::Blink; Lamp.Period = 2.85f; }
				}
			}
			RunningLights->SetHullLights(PendingLights, Hull, SizeCm);
		}
		else
		{
			RunningLights->SetLights(PendingLights);
		}
		RunningLights->SetFloodlights(PendingFloods);
	}
	OnMeshesBuilt();
	Secondaries.Reset();
	Sectors.Build(*this);
	RefreshSectorPower(true);
	if (IsDark()) { PutOut(); }
	if (Shield)
	{
		const double Radius = GetBoundingRadiusCm() * 1.15;
		Shield->SetShellExtent(FVector(Radius, Radius, ShieldHeight > 0. ? ShieldHeight : Radius));
	}
}

void ASpaceVessel::PutOut()
{
	if (RunningLights) { RunningLights->SetLights({}); RunningLights->SetFloodlights({}); }
	TInlineComponentArray<UMeshComponent*> Parts(this);
	for (UMeshComponent* Part : Parts)
	{
		for (int32 Slot = 0; Slot < Part->GetNumMaterials(); ++Slot)
		{
			// (Of these each material has what it has: a hull its windows, a glow how bright it is.)
			if (UMaterialInstanceDynamic* Mat = Cast<UMaterialInstanceDynamic>(Part->GetMaterial(Slot))) { for (const TCHAR* Lit : { TEXT("WindowGlow"), TEXT("Intensity"), TEXT("Occupancy") }) { Mat->SetScalarParameterValue(Lit, 0.f); } }
		}
	}
}

double ASpaceVessel::MeetsHull(const FVector& From, const FVector& Way) const
{
	if (!Hull) { return -1.0; }
	const FTransform& T = Hull->GetComponentTransform(); const FVector O = T.InverseTransformPosition(From), D = T.InverseTransformVector(Way);
	FBox Box = Hull->GetLocalBounds().GetBox(); if (Box.GetExtent().GetMax() < 1.0) { Box = FBox::BuildAABB(FVector::ZeroVector, FVector(GetBoundingRadiusCm())); }   // (not built yet)
	double In = 0.0, Out = TNumericLimits<double>::Max();
	for (int32 a = 0; a < 3; ++a)
	{
		if (FMath::Abs(D[a]) < 1.0e-12) { if (O[a] < Box.Min[a] || O[a] > Box.Max[a]) { return -1.0; } continue; }
		const double A = (Box.Min[a] - O[a]) / D[a], B = (Box.Max[a] - O[a]) / D[a]; In = FMath::Max(In, FMath::Min(A, B)); Out = FMath::Min(Out, FMath::Max(A, B));
	}
	return In > 0.0 && In <= Out ? In : -1.0;
}

void ASpaceVessel::KeepBy(AStarshipPawn* With, const AActor* Over)
{
	if (KeptBy.IsValid() && KeptBy->Movement) { KeptBy->Movement->OnTakenRound.RemoveAll(this); }
	KeptBy = With; KeptOver = Over;
	if (With && With->Movement && Over) { With->Movement->OnTakenRound.AddUObject(this, &ASpaceVessel::TakenRound); }
}

void ASpaceVessel::TakenRound(const AActor& World, const FQuat& Turn)
{
	if (&World != KeptOver.Get()) { return; }
	const FVector Centre = World.GetActorLocation();
	SetActorLocationAndRotation(Centre + Turn.RotateVector(GetActorLocation() - Centre), Turn * GetActorQuat(), false, nullptr, ETeleportType::TeleportPhysics);
}

void ASpaceVessel::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (bDying)
	{
		TickDying(DeltaTime);
		return;
	}
	HorizonTimer -= DeltaTime;
	if (HorizonTimer <= 0.f)
	{
		HorizonTimer = 0.5f;
		SetBeyondHorizon(IsLocationBeyondHorizon(GetVisualLocation()));
	}
	// (All of it in two minutes and a half, once nothing has struck for eight seconds.)
	const float Quiet = SinceStruck;
	SinceStruck += DeltaTime;
	Sectors.Regenerate(FMath::Max(0.f,SinceStruck-FMath::Max(Quiet,8.f)));
	Sectors.RoutePower(DeltaTime);
	RepairDisplay=FMath::Max(0.f,RepairDisplay-DeltaTime);
	if (!Secondaries.IsEmpty()) { TickSecondaries(DeltaTime); }
	RefreshSectorPower();
	if (Shields < MaxShields && SinceStruck > 8.f) { Shields = FMath::Min(MaxShields, Shields + Sectors.Output(SlonkSectors::ESystem::Shields) * MaxShields * DeltaTime / 150.f); }
}

float ASpaceVessel::DriveOutput() const
{
	// A scar and its sector describe the same hit. Avoid charging it twice.
	return FMath::Max(.1f, FMath::Min(UHullScarComponent::Thrust(this), Sectors.Output(SlonkSectors::ESystem::Drive)));
}

float ASpaceVessel::TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	const float Applied = Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
	if (Applied > 0.f) { TakeHit(Applied, DamageEvent, DamageCauser); }
	return Applied;
}

void ASpaceVessel::TakeHit(float Applied, const FDamageEvent& DamageEvent, AActor* DamageCauser)
{
	if (Health <= 0.f) { return; }
	SinceStruck = 0.f;
	const float Stopped = bShieldsUp ? FMath::Min(Applied, Shields) : 0.f;
	FVector Point = GetActorLocation();
	FVector Incoming = FVector::ZeroVector;
	const bool bBlast = DamageEvent.IsOfType(FRadialDamageEvent::ClassID);
	const bool bPoint = DamageEvent.IsOfType(FPointDamageEvent::ClassID);
	if (bPoint)
	{
		const auto& Shot = static_cast<const FPointDamageEvent&>(DamageEvent);
		Point = Shot.HitInfo.ImpactPoint;
		Incoming = Shot.ShotDirection;
	}
	else if (bBlast || DamageCauser)
	{
		Point = bBlast ? static_cast<const FRadialDamageEvent&>(DamageEvent).Origin : DamageCauser->GetActorLocation();
		const auto* Photon = Cast<APhotonTorpedo>(DamageCauser);
		Incoming = Photon && Photon->StruckDirectly(this) ? Photon->GetActorForwardVector() : (GetActorLocation() - Point).GetSafeNormal();
	}
	if (Shield && Stopped > 0.f)
	{
		const FVector Contact = SlonkImpact::ShellPoint(Shield->GetComponentTransform(), Point, Incoming);
		Shield->RegisterImpact(Contact, FMath::Clamp(Stopped / 20.f, .3f, 2.5f));
	}
	// (A beam that is matched to them takes more from her shields, and no more from what is behind them.)
	const auto* Gunner = Stopped > 0.f ? Cast<AStarshipPawn>(DamageCauser) : nullptr;
	Shields = FMath::Max(0.f, Shields - Stopped * (Gunner && Gunner->Scanner ? Gunner->Scanner->EdgeOn(*this) : 1.f));
	Health -= Applied - Stopped;
	if (Applied > Stopped && (bPoint || bBlast))
	{
		LastHullHit = GetActorTransform().InverseTransformPosition(Point);
		LastPenetration.LocalPoint = LastHullHit;
		LastPenetration.Penetration = Applied - Stopped;
		LastPenetration.Source = DamageCauser && DamageCauser->IsA<APhotonTorpedo>() ? DamageCauser->GetOwner() : DamageCauser;
		LastPenetration.Drive = UHullScarComponent::DriveAt(this, LastPenetration.LocalPoint);
		// Authored engine axes cover the whole nacelle. Map the hit to the
		// same drive as the existing circuit damage, including either endcap.
		const int32 DriveIndex = LastPenetration.Drive;
		const FVector& Contact = Sectors.Sites.IsValidIndex(DriveIndex) ? Sectors.Sites[DriveIndex].Aim : LastHullHit;
		uint32 Live=0;
		for (int32 I=0; I<Sectors.Sites.Num(); ++I)
		{
			if (Sectors.Sites[I].LocalPower()>0.f) { Live|=1u<<I; }
		}
		const int32 Site=Sectors.Strike(Contact, Applied - Stopped, MaxHealth);
		if (Health>0.f && Site!=INDEX_NONE && (Live & (1u<<Site)) && Sectors.Sites[Site].LocalPower()==0.f)
		{
			Secondaries.Add({Site,LastHullHit});
		}
		RepairDisplay=0.f;
		RefreshSectorPower();
		bHasHullHit = true;
		// A direct, lethal path through the engineering compartment can
		// rupture containment. Proximity blasts and unlocated kills cannot.
		auto* Craft = Cast<AProceduralStarship>(this);
		const auto* Weapon = Cast<APhotonTorpedo>(DamageCauser);
		if (Health<=0.f && Craft && Craft->bCanWarp && (bPoint || (Weapon && Weapon->StruckDirectly(this)))
			&& (SlonkDesign::IsFleetClass(Craft->GetBuiltClass()) || SlonkDesign::IsKlingon(Craft->GetBuiltClass())))
		{
			const FVector Axis = GetActorQuat().UnrotateVector(Incoming).GetSafeNormal();
			const FVector Core = Craft->CoreLocation();
			bCoreFailure = !Axis.IsNearlyZero() && FMath::PointDistToSegment(Core,LastHullHit-Axis*SizeCm*.015,
				LastHullHit+Axis*SizeCm*.19) < .042*SizeCm;
		}
	}
	if (Health > 0.f && Applied > Stopped && (bBlast || bPoint))
	{
		UHullScarComponent::Strike(Hull, Point, Incoming, Applied - Stopped, bBlast, &DamageEvent);
	}
	if (DamageCauser) { LastDamageCauser = DamageCauser; }
	if (Health <= 0.f && !bDying) { BeginDying(); return; }
	// (Whoever fired it did it, not the torpedo.)
	AActor* By = DamageCauser && !DamageCauser->IsA<ASpaceVessel>() && !DamageCauser->IsA<APawn>() && DamageCauser->GetOwner() ? DamageCauser->GetOwner() : DamageCauser;
	if (By) { OnStruck(Applied, By); }
}

FCrewExperience ASpaceVessel::LossExperience(bool bOurs) const
{
	// Whose she was, and by what name if we had it. An enemy is one sworn to be, or that was at us, or had been; a friend is one
	// that says who she is; and one that keeps to herself and did nothing is a stranger, whom it was no victory to destroy.
	const AProceduralStarship* Ship = Cast<AProceduralStarship>(this);
	const EStarshipClass Class = Ship ? Ship->GetBuiltClass() : EStarshipClass::Auto;
	// (And one that only fired back at us, or had struck, or was let go on her word, is no enemy that we can be proud of.)
	const bool bStruckTo = HadStruck(), bHostile = IsSwornFoe() || (UShipConductComponent::IsAtUs(*this) && !bWeBegan && !bStruckTo), bFriend = !bHostile && Declares();
	const bool bNamed = UContactWatchComponent::KnownOf(this, this) == EContactKnown::Name;
	FString Who = TEXT("The ") + GetDisplayName();
	if (!bNamed && !IsSwornFoe()) { Who = SlonkWatch::WithArticle(SlonkWatch::KindOf(*this)); Who = Who.Left(1).ToUpper() + Who.Mid(1); }
	FCrewExperience E;
	E.Tag = bHostile ? TEXT("Combat.EnemyDestroyed") : bFriend ? TEXT("Combat.FriendlyLost") : TEXT("Combat.StrangerLost");
	E.Intensity = bFriend || (bStruckTo && bOurs) ? 0.9f : 0.7f;
	E.Group = IsA<ABorgCube>() ? FName(TEXT("Borg")) : SlonkDesign::IsKlingon(Class) ? FName(TEXT("Klingon")) : SlonkDesign::IsRomulan(Class) ? FName(TEXT("Romulan")) : SlonkDesign::IsOrion(Class) ? FName(TEXT("Orion")) : Declares() ? FName(TEXT("Federation")) : FName();
	E.bCaptainsChoice = bOurs;
	E.Text = Who + (bHostile ? (bOurs ? TEXT(" destroyed by our hand") : TEXT(" destroyed")) : !bOurs ? TEXT(" lost with all hands") : bStruckTo ? TEXT(" destroyed by our fire, after she had struck to us") : bFriend ? TEXT(" lost to our own fire") : bWeBegan ? TEXT(" destroyed in a fight that we began") : TEXT(" destroyed by our fire, and she had done us no harm"));
	if (bNamed) { E.Place = GetDisplayName(); }
	return E;
}

EShipDeed ASpaceVessel::LossDeed() const { return HadStruck() ? EShipDeed::Murdered : EShipDeed::Destroyed; }

void ASpaceVessel::BeginDying()
{
	bDying = true;
	CascadeTime = bCoreFailure ? FMath::Max(DeathSeconds,2.65f) : DeathSeconds;
	DeathTimer = CascadeTime;
	// The ship's people live it: an enemy destroyed, or a friend lost, and by whose hand. (Of a thing that nobody was in, whoever found it tells.)
	if (UWorld* W = bReading ? nullptr : GetWorld())
	{
		const auto* Vessel = Cast<AProceduralStarship>(this);
		if (Vessel && SlonkDesign::IsFleetClass(Vessel->GetBuiltClass()))
		{
			if (UFleetSubsystem* F = W->GetGameInstance() ? W->GetGameInstance()->GetSubsystem<UFleetSubsystem>() : nullptr)
			{
				const AActor* C = LastDamageCauser.Get();
				F->NoteLost(GetDisplayName(), C ? (C->IsA<ABorgCube>() ? TEXT("to the Borg") : TEXT("under fire")) : FString());
			}
		}
		APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(W, 0);
		AStarshipPawn* Craft = Cast<AStarshipPawn>(PlayerPawn);
		if (!Craft) { if (const APersonPawn* P = Cast<APersonPawn>(PlayerPawn)) { Craft = P->Craft.Get(); } }
		// The shuttle's people are the ship's: the roster is the mothership's, the hand that fired is the craft's.
		AStarshipPawn* Ship = Craft;
		if (const AShuttlecraftPawn* Sh = Cast<AShuttlecraftPawn>(Craft)) { Ship = Sh->Mothership.Get(); }
		if (Ship && Ship->Systems && Ship->Systems->GetRoster() && Cast<AActor>(Ship) != Cast<AActor>(this))
		{
			AActor* Causer = LastDamageCauser.Get();
			const bool bOurs = Causer && (Causer == Cast<AActor>(Craft) || Causer->GetOwner() == Cast<AActor>(Craft) || Causer == Cast<AActor>(Ship) || Causer->GetOwner() == Cast<AActor>(Ship));
			Ship->Systems->GetRoster()->Experience(LossExperience(bOurs));
			// And her people hear of it.
			if (bOurs && !IsSwornFoe())
			{
				const AStarSystem* In = AStarSystem::Nearest(W, GetActorLocation());
				if (UStandingSubsystem* Standing = UStandingSubsystem::Get(this)) { Standing->Note(LossDeed(), *this, In ? In->SystemName : FString()); }
				UShipConductComponent::RaiseAlarm(*this, Ship);
			}
		}
	}
	UGameInstance* Game = !bReading && GetWorld() ? GetWorld()->GetGameInstance() : nullptr; UMissionSubsystem* Board = Game ? Game->GetSubsystem<UMissionSubsystem>() : nullptr;
	if (!Board && !bReading) { Board = UMissionSubsystem::StandIn.Get(); }
	if (Board)
	{
		// Whatever the ship had in hand that was about her is over with her.
		const AActor* By = LastDamageCauser.Get(); const AActor* Theirs = By ? By->GetOwner() : nullptr;
		Board->NoteDestroyed(*this, By && (By->IsA<AStarshipPawn>() || (Theirs && Theirs->IsA<AStarshipPawn>())));
	}
	DeathFlashTimer = .20f;
	DeathRng.Initialize(Seed * 13 + 5);
	Tags.Remove(ASpaceTarget::TargetableTag);
	if (Shield) { Shield->SetVisibility(false); }
	// The first blast right away so the kill reads immediately.
	const FVector Site = bHasHullHit && IsA<AProceduralStarship>() ?
		GetActorTransform().TransformPosition(LastHullHit) : AHullDebris::BlastSite(this,DeathRng);
	AExplosionEffect::SpawnExplosion(GetWorld(), Site, SizeCm * (bCoreFailure ? .14f : .33f), 0.64f);
}

void ASpaceVessel::TickDying(float DeltaTime)
{
	if (DeathTimer > CascadeTime*.55f && DeathTimer-DeltaTime <= CascadeTime*.55f)
	{
		UHullScarComponent::Blackout(this);
		if (auto* Ship = Cast<AProceduralStarship>(this)) { Ship->ShedEngine(); }
	}
	DeathTimer -= DeltaTime;
	DeathFlashTimer -= DeltaTime;
	if (DeathFlashTimer <= 0.f && DeathTimer > 0.f)
	{
		// Secondary explosions ripple across the hull.
		DeathFlashTimer = DeathRng.FRandRange(0.12f, 0.3f);
		if (const auto* Ship = Cast<AProceduralStarship>(this))
		{
			const float Progress = 1.f - DeathTimer / FMath::Max(CascadeTime,.001f);
			FVector At = AHullDebris::BlastSite(this,DeathRng);
			if (bHasHullHit)
			{
				const FVector Target = bCoreFailure ? Ship->CoreLocation() : FVector::ZeroVector;
				const FVector Path = FMath::Lerp(LastHullHit,Target,double(Progress));
				At = GetActorTransform().TransformPosition(Path+DeathRng.GetUnitVector()*SizeCm*.038);
			}
			AExplosionEffect::SpawnExplosion(GetWorld(), At, SizeCm * (.072f+.16f*Progress), DeathRng.FRandRange(.38f,.62f));
		}
		else
		{
			const FVector At = GetActorLocation() + GetActorTransform().TransformVector(FVector(DeathRng.FRandRange(-0.45f, 0.45f), DeathRng.FRandRange(-0.3f, 0.3f), DeathRng.FRandRange(-0.15f, 0.15f)) * SizeCm);
			AExplosionEffect::SpawnExplosion(GetWorld(), At, SizeCm * DeathRng.FRandRange(0.25f, 0.5f), DeathRng.FRandRange(0.5f, 0.9f));
		}
	}
	if (DeathTimer <= 0.f)
	{
		UWorld* World = GetWorld();
		const FVector Here = GetActorLocation();
		auto* Ship = Cast<AProceduralStarship>(this);
		if (Ship && bCoreFailure)
		{
			const FVector Center = GetActorTransform().TransformPosition(Ship->CoreLocation());
			AExplosionEffect::Containment(World,FTransform(GetActorQuat(),Center),SizeCm);
		}
		else
		{
			AExplosionEffect::SpawnExplosion(World, Here, SizeCm * 2.2f, 2.0f);
			AExplosionEffect::SpawnExplosion(World, Here, SizeCm * 1.2f, 1.2f);
		}
		UMaterialInterface* Mat = HullMID ? static_cast<UMaterialInterface*>(HullMID) : SlonkMaterials::LoadOrFallback(HullMaterial, TEXT("Hull"), true);
		AHullDebris::BreakApart(Cast<AProceduralStarship>(this),WreckVelocity);
		AHullDebris::Scatter(World, Here, WreckVelocity, SizeCm, Mat, HullColor, FMath::Clamp((int32)(SizeCm / 2500.f), 10, 40), Seed);
		Destroy();
	}
}

// ---------------------------------------------------------------------------------------------------------------
// Starship

AProceduralStarship::AProceduralStarship()
{
	MaxHealth = 400.f;
	Conduct = CreateDefaultSubobject<UShipConductComponent>(TEXT("Conduct"));
	static const TCHAR* HullNames[3] = { TEXT("EchoHull0"), TEXT("EchoHull1"), TEXT("EchoHull2") };
	static const TCHAR* GlowNames[3] = { TEXT("EchoGlow0"), TEXT("EchoGlow1"), TEXT("EchoGlow2") };
	for (int32 i = 0; i < 3; ++i)
	{
		UDynamicMeshComponent* H = MakePart(this, HullNames[i], Root, false);
		UDynamicMeshComponent* G = MakePart(this, GlowNames[i], Root, false);
		H->SetVisibility(false);
		G->SetVisibility(false);
		EchoHulls.Add(H);
		EchoGlows.Add(G);
	}
}

namespace
{
	/** What a class builder leaves behind for the shared running lights, floodlights and window zones. */
	struct FShipLayout
	{
		FVector SaucerC = FVector::ZeroVector;
		float SaucerR = 1.f;            // radius across the beam; an oval saucer is SaucerStretch times longer fore-aft
		float SaucerStretch = 1.f;
		float RimHalf = 1.f;            // half-thickness at the rim
		float TopIn = 0.f, TopOut = 0.f, BotIn = 0.f, BotOut = 0.f;   // skin heights (from SaucerC.z) at 0.24 R and 0.68 R
		float Top = 0.f, Bottom = 0.f;  // bridge dome top and sensor dome bottom (from SaucerC.z)
		bool bHull = false;
		float SternRise=0.f;
		FVector HullStart = FVector::ZeroVector;   // stern point on the engineering hull's axis
		float HullLen = 0.f, HullR = 0.f;
		float BellyStation = .5f; // Fraction of HullLen from the stern to the ventral strobe.
		int32 NacCount = 0;
		FVector NacStart[4];            // aft axis point of each nacelle
		float TailInset = 0.f;
		float NacLen = 0.f, NacH = 0.f, NacW = 0.f;
		FVector PylonRoot[4];
		TArray<FIntPoint> DriveFaces[4];
	};

	struct FShipCtx
	{
		UDynamicMesh* HM;
		UDynamicMesh* GM;
		UDynamicMesh* WM;
		FRandomStream& Rng;
		float L;
		FShipLayout& Lay;
		FString Name{};
		int32 RegistryNumber=0;

		int Outfit() const { return uint32(Rng.GetInitialSeed())%3; }
	};

	// Profiles are unit outlines: saucers in units of their radius as (r, z), hulls and nacelles as (r, x).

	/** The refit saucer: flat underside with a sensor dome, a shallow upper dome stepping up to the B/C deck
	 *  superstructure and the bridge. Heights measured off the Enterprise-A mesh (rim 12 m thick, stepped bridge decks). */
	TArray<FVector2D> RefitSaucerProfile(float R)
	{
		return Scaled({ {0.f, -0.115f}, {0.14f, -0.115f}, {0.19f, -0.095f}, {0.24f, -0.088f}, {0.95f, -0.088f}, {1.f, -0.04f}, {1.f, 0.04f}, {0.96f, 0.088f},
			{0.75f, 0.105f}, {0.45f, 0.12f}, {.31,.16}, {.22,.18}, {.218,.19}, {.14,.19}, {.136,.205}, {0,.205} }, R, R);
	}

	// Normalized radial sections. Keep the outer deck and bridge terraces in the
	// same table as the plating, phaser and registry heights.
	struct FDiscSection
	{
		TArray<FVector2D> Upper,Lower;

		static double Height(const TArray<FVector2D>& Surface,double Radius)
		{
			for (int I=1; I<Surface.Num(); ++I)
			{
				const auto A=Surface[I-1],B=Surface[I];
				if (Radius<=B.X) { return FMath::Lerp(A.Y,B.Y,(Radius-A.X)/(B.X-A.X)); }
			}
			return Surface.Last().Y;
		}

		double Deck(double Radius) const { return Height(Upper,Radius); }
		double Belly(double Radius) const { return Height(Lower,Radius); }
		double Grade(double Radius) const { return (Deck(Radius+.002)-Deck(Radius-.002))/.004; }

		void Build(FShipCtx& C,const FVector& Center,float R) const
		{
			TArray<FVector2D> Outline;
			for (auto P : Lower) { Outline.Add(P*R); }
			for (int I=Upper.Num()-1; I>=0; --I) { Outline.Add(Upper[I]*R); }
			RevolveZ(C.HM,Center,MoveTemp(Outline),120);
			auto& Lay=C.Lay;
			Lay.SaucerC=Center; Lay.SaucerR=R; Lay.RimHalf=Deck(1.)*R;
			Lay.TopIn=Deck(.24)*R; Lay.TopOut=Deck(.68)*R;
			Lay.BotIn=Belly(.24)*R; Lay.BotOut=Belly(.68)*R; Lay.Bottom=Belly(0)*R;
		}
	};

	const FDiscSection& Disc(bool Explorer)
	{
		// Miranda has a pronounced central dome, a thin outer shelf and a
		// lower sensor blister. Excelsior has a broader crown and hollowed rim.
		static const FDiscSection Miranda={
			{{0,.205},{.135,.205},{.145,.190},{.209,.181},{.242,.164},{.30,.124},
			 {.35,.098},{.42,.077},{.50,.065},{.76,.042},{.94,.039},{.974,.037},
			 {.990,.032},{.997,.027},{1,.020}},
			{{0,-.173},{.056,-.17},{.083,-.154},{.10,-.132},{.131,-.129},{.141,-.11},
			 {.19,-.098},{.26,-.079},{.36,-.059},{.51,-.042},{.72,-.036},{.945,-.038},
			 {.979,-.036},{.994,-.030},{1,-.020}}};
		static const FDiscSection Excelsior={
			{{0,.193},{.18,.193},{.20,.179},{.306,.165},{.36,.15},{.43,.128},
			 {.50,.114},{.76,.078},{.895,.056},{.946,.046},{.976,.038},{.992,.028},{1,.016}},
			{{0,-.144},{.064,-.144},{.091,-.13},{.123,-.12},{.174,-.108},{.19,-.083},
			 {.228,-.076},{.255,-.058},{.35,-.044},{.49,-.033},{.68,-.024},{.83,-.023},
			 {.947,-.030},{.975,-.031},{.992,-.026},{1,-.016}}};
		return Explorer?Excelsior:Miranda;
	}

	// Single-stroke lettering. Digits index a 3x3 grid from upper left,
	// spaces lift the pen. Each character follows the local deck slope.
	void Registry(FShipCtx& C,int Number,const FDiscSection* Surface)
	{
		static const TCHAR* Paths[]={
			TEXT("6028 35"),TEXT("602586 35"),TEXT("2068"),TEXT("6015876"),TEXT("2068 35"),TEXT("206 35"),
			TEXT("206854"),TEXT("06 28 35"),TEXT("02 17 68"),TEXT("02863"),TEXT("06 238"),TEXT("068"),
			TEXT("60428"),TEXT("6082"),TEXT("02860"),TEXT("60253"),TEXT("02860 48"),TEXT("60253 48"),
			TEXT("203586"),TEXT("02 17"),TEXT("0682"),TEXT("072"),TEXT("06482"),TEXT("08 26"),TEXT("042 47"),TEXT("0268"),
			TEXT("02860"),TEXT("317 68"),TEXT("025368"),TEXT("0286 35"),TEXT("035 28"),TEXT("203586"),
			TEXT("206853"),TEXT("027"),TEXT("02860 35"),TEXT("82035"),TEXT("35")
		};
		const double R=C.Lay.SaucerR;
		TGuardValue<int32> Ink(CurrentMaterialID(),1);
		auto Line=[&](const FString& Text,double Radius,double HalfHeight,double Step)
		{
			const double Slope=Surface?Surface->Grade(Radius):-.05;
			const double Height=Surface?Surface->Deck(Radius):.105+(Radius-.75)*Slope;
			for (int I=0; I<Text.Len(); ++I)
			{
				const TCHAR Ch=Text[I];
				const int Index=Ch>='A' && Ch<='Z'?Ch-'A':Ch>='0' && Ch<='9'?26+Ch-'0':Ch=='-'?36:-1;
				if (Index<0) { continue; }
				const FRotator Rot(0,((Text.Len()-1)*.5-I)*Step,0);
				auto Point=[&](int K)
				{
					const double X=(K/3-1)*HalfHeight;
					return C.Lay.SaucerC+Rot.RotateVector(FVector(Radius+X,(1-K%3)*HalfHeight*.56,Height+.0025+X*Slope)*R);
				};
				int Last=-1;
				for (const TCHAR* P=Paths[Index]; *P; ++P)
				{
					const int Next=*P==' '?-1:*P-'0';
					if (Last>=0 && Next>=0)
					{
						const FVector A=Point(Last),B=Point(Next);
						Box(C.HM,(A+B)*.5,FVector((B-A).Size()+.002*R,.21*HalfHeight*R,.003*R),(B-A).Rotation());
					}
					Last=Next;
				}
			}
		};
		Line(FString::Printf(TEXT("NCC-%04d"),C.RegistryNumber>0?C.RegistryNumber:Number),.685,.042,5.6);
		if (!C.Name.IsEmpty())
		{
			const FString Name=C.Name.ToUpper().Replace(TEXT("U.S.S."),TEXT("USS"));
			const double Step=FMath::Min(3.65,60./Name.Len());
			Line(Name,.55,.0056*Step,Step);
		}
	}

	void SaucerDetails(FShipCtx& C,EStarshipClass Class)
	{
		const FVector O=C.Lay.SaucerC;
		const double R=C.Lay.SaucerR;
		const bool Explorer=Class==EStarshipClass::Excelsior;
		const bool Light=Class==EStarshipClass::Miranda;
		const int Base=Explorer?2000:Light?1800:1700;
		const FDiscSection* Surface=(Light || Explorer)?&Disc(Explorer):nullptr;
		Registry(C,Base+2+int(uint32(C.Rng.GetInitialSeed())%98),Surface);
		TGuardValue<int32> Paint(CurrentMaterialID(),2);
		// Subdivide the refit superstructure into paired side decks. The
		// explorer has a longer command spine and the light hull a short one.
		const double H=Explorer?.218:.226;
		const double Back=Explorer?.205:Light?.105:.154;
		for (int Side : {-1,1})
		{
			CurrentMaterialID()=2;
			Extrude(C.HM,O+FVector(0,.073*Side,H-.035)*R,FVector::ForwardVector,FVector::RightVector,
				Scaled({{-Back,-.023},{-.03,-.037},{.045,-.025},{.054,.002},{.018,.034},{-Back,.021}},R,R),.031*R);
			CurrentMaterialID()=3;
			Box(C.HM,O+FVector(-Back*.55,.099*Side,H-.019)*R,FVector(Back*.57,.008,.002)*R);
		}
		CurrentMaterialID()=2;
		// Raised bridge, navigation dome and ventral sensor collar.
		CylinderZ(C.HM,O+FVector(0,0,H-.026)*R,.105*R,.03*R,32);
		CurrentMaterialID()=0;
		RevolveZ(C.HM,O+FVector(0,0,H)*R,Scaled({{0,-.014},{.09,-.014},{.09,.002},{.07,.015},{.043,.015},{.04,.021},{0,.021}},R,R),32);
		C.Lay.Top=(H+.021)*R;
		if (Surface)
		{
			CurrentMaterialID()=2;
			RevolveZ(C.HM,O+FVector(0,0,H)*R,Scaled({{0,-.042},{.133,-.042},
				{.124,-.026},{.115,-.022},{.113,-.015},{.10,-.012},{0,-.012}},R,R),48);
			CurrentMaterialID()=1;
			TorusZ(C.HM,O+FVector(0,0,H+.013)*R,.068*R,.003*R,48,4);
			for (double B : {.32,.69})
			{
				TorusZ(C.HM,O+FVector(0,0,Surface->Deck(B))*R,B*R,.0014*R,96,4);
			}
		}
		// Bridge drum, sensor ports and the raised spine behind the dome.
		CurrentMaterialID()=2;
		Box(C.HM,O+FVector(-.5*(Back+.064),0,H-.018)*R,FVector(Back-.038,.097,.043)*R);
		CurrentMaterialID()=1;
		TorusZ(C.HM,O+FVector(0,0,H-.009)*R,.105*R,.006*R,40,5);
		for (int J=-5; J<=5; ++J)
		{
			const FRotator A(0,15.*J,0);
			CurrentMaterialID()=0;
			Box(C.GM,O+A.RotateVector(FVector(.111,0,H-.009)*R),FVector(.004,.011,.005)*R,A);
		}
		CurrentMaterialID()=1;
		if (Surface)
		{
			// Paired rim seams, ventral sensor mounting ring and lower panel courses.
			for (double Sign : {-1.,1.})
			{
				TorusZ(C.HM,O+FVector(0,0,Sign*.011)*R,R*.9995,R*.0016,120,5);
			}
			for (double B : {.132,.282,.68,.925})
			{
				CurrentMaterialID()=B<.2?1:2;
				TorusZ(C.HM,O+FVector(0,0,Surface->Belly(B))*R,R*B,R*(B<.2?.004:.0016),96,5);
			}
			CurrentMaterialID()=0;
			for (int Side : {-1,1})
			{
				Box(C.WM?C.WM:C.GM,O+FVector(.033,.028*Side,Surface->Belly(.043))*R,
					FVector(.012,.021,.004)*R);
			}
		}
		else { TorusZ(C.HM,O+FVector(0,0,C.Lay.Bottom),R*.13,R*.007,32,5); }
		CurrentMaterialID()=2;
		for (double Radius : {.46,.82,.939})
		{
			const double Z=Surface?Surface->Deck(Radius)
				:(Radius<.75?.105+(.75-Radius)*.05:.105-(Radius-.75)*.017/.21);
			TorusZ(C.HM,O+FVector(0,0,Z)*R,R*Radius,.0027*R,72,4);
		}
		for (int J=0; J<72; ++J)
		{
			const int A=J*5-180;
			if (FMath::Abs(A)>(Light?123:163)) { continue; }
			const FRotator Az(0,A,0);
			auto At=[&](double X,double Y,double Z){return O+Az.RotateVector(FVector(X,Y,Z)*R);};
			// Each port/starboard pair shares structure. Cabin lighting has
			// its own seed so a dark room cannot shift the next pylon or pod.
			const int Bay=FMath::Abs(A)/5;
			FRandomStream Plates(C.Rng.GetInitialSeed()^(Bay*7919));
			FRandomStream Cabins(C.Rng.GetInitialSeed()^(J*3557));
			if (J%6==0)
			{
				CurrentMaterialID()=2;
				const double Z=Surface?Surface->Deck(.843):.098;
				const double PitchAngle=Surface?FMath::RadiansToDegrees(FMath::Atan(Surface->Grade(.843))):-4.63;
				Box(C.HM,At(.843,0,Z),FVector(.19,.005,.004)*R,FRotator(PitchAngle,A,0));
				CurrentMaterialID()=1;
				Box(C.HM,At(.997,0,0),FVector(.014,Surface?.042:.061,Surface?.024:.047)*R,Az);
				CurrentMaterialID()=0;
				// The forward and lateral collars carry pulsing navigation lamps.
				// A steady white strip here would cover the lenses.
				if (A != 0 && FMath::Abs(A) != 90)
				{
					Box(C.GM,At(1.005,0,0),FVector(.004,.024,.009)*R,Az);
				}
			}
			else
			{
				const int Count=Plates.RandRange(2,Surface?3:(Explorer?5:4));
				const double Pitch=Explorer?.014:.017;
				const double Deck=Surface?0.:.006;
				for (int K=0; K<Count; ++K)
				{
					const double Y=(K-.5*(Count-1))*Pitch;
					const bool Lit=Cabins.FRand()>.24f;
					const bool Warm=Cabins.FRand()<(Surface?.16f:.62f);
					CurrentMaterialID()=Lit?0:1;
					auto* M=Lit?(Warm && C.WM?C.WM:C.GM):C.HM;
					Box(M,At(1.,Y,Deck),FVector(.005,Surface?.007:.009,Surface?.0055:.0065)*R,Az);
				}
				// Short paired ID bars flank the lateral docking collars.
				if (Bay==17 || Bay==19)
				{
					CurrentMaterialID()=3;
					Box(C.HM,At(.999,0,-.013),FVector(.005,.066,.006)*R,Az);
				}
			}
			// Broken courses of narrow access panels leave a clear registry arc.
			if (FMath::Abs(A)>26 && Plates.FRand()<.46f)
			{
				CurrentMaterialID()=2;
				const double B=.644+.023*Plates.RandRange(0,4);
				const double Z=Surface?Surface->Deck(B):.105-(B-.75)*.05;
				Box(C.HM,At(B,0,Z+.0008),FVector(.046,.009,.0026)*R,FRotator(Surface?FMath::RadiansToDegrees(FMath::Atan(Surface->Grade(B))):-2.86,A,0));
			}
			// Offset alternating rows of flush armour tiles between radial ribs.
			if (J%6 && Plates.FRand()<.42f)
			{
				CurrentMaterialID()=2;
				const double B=.846+.019*Plates.RandRange(0,3);
				const double Z=Surface?Surface->Deck(B):.105-(B-.75)*.017/.21;
				Box(C.HM,At(B,0,Z+.0006),FVector(.032,.059,.0024)*R,FRotator(Surface?FMath::RadiansToDegrees(FMath::Atan(Surface->Grade(B))):-4.63,A,0));
			}
			if (Bay%6==2 || (Explorer && Bay%6==3))
			{
				CurrentMaterialID()=1;
				const FRotator Tilt(Surface?FMath::RadiansToDegrees(FMath::Atan(Surface->Grade(.35))):-16,A,0);
				Box(C.HM,At(.35,0,Surface?Surface->Deck(.35):.15),FVector(.021,.036,.005)*R,Tilt);
				CurrentMaterialID()=0;
				for (int K : {-1,1})
				{
					Box(C.WM?C.WM:C.GM,At(.35,K*.008,Surface?Surface->Deck(.35)+.003:.153),FVector(.006,.008,.002)*R,Tilt);
				}
			}
		}
	}

	// UE 5.8's revolved-path append ignores the primitive material ID.
	// These builders only append triangles, so the new IDs are contiguous.
	void FinishDriveSurface(UDynamicMesh* Mesh,int First,int Slot)
	{
		auto& Data=Mesh->GetMeshRef();
		Data.EnableAttributes();
		Data.Attributes()->EnableMaterialID();
		auto* IDs=Data.Attributes()->GetMaterialID();
		for (int T=First; T<Data.MaxTriangleID(); ++T) { IDs->SetValue(T,Slot); }
	}

	// A dark recessed grille, split exhaust, fore cap and raised dorsal
	// spine sit on each pod. The explorer uses a slimmer, longer casing.
	void Nacelles(FShipCtx& C,float Y,float Z,float X0,float Len,float H,float W,bool Refit,bool DropPod=false)
	{
		TGuardValue<int32> Paint(CurrentMaterialID(),0);
		for (int Side : {-1,1})
		{
			const FVector Start(X0,Side*Y,Z);
			const int HullBegin=C.HM->GetMeshRef().MaxVertexID();
			const int GlowBegin=C.GM->GetMeshRef().MaxVertexID();
			const int32 FirstFace=C.HM->GetMeshRef().MaxTriangleID();
			C.Lay.NacStart[C.Lay.NacCount++]=Start;
			auto P=[&](double X,double B,double V){return Start+FVector(X*Len,Side*B*W,V*H);};
			CurrentMaterialID()=0;
			// Flat side walls and chamfered shoulders carry the grille and spine.
			const auto Section=DropPod?
				Scaled({{-.54,-1},{.54,-1},{.87,-.88},{1,-.59},{1,.69},{.71,.96},{.45,1},
					{-.45,1},{-.71,.96},{-1,.69},{-1,-.59},{-.87,-.88}},W,H):
				!Refit?Scaled({{-.58,-1},{.58,-1},{.94,-.79},{1,-.5},{1,.54},{.86,.87},
					{.60,1},{-.60,1},{-.86,.87},{-1,.54},{-1,-.5},{-.94,-.79}},W,H):
				Scaled({{-.67,-1},{.67,-1},{1,-.65},{1,.65},{.67,1},{-.67,1},{-1,.65},{-1,-.65}},W,H);
			TArray<FTransform> Path;
			for (FVector2D K : {FVector2D(0,.64),FVector2D(.055,.86),FVector2D(.112,.95),FVector2D(.22,1),
				FVector2D(.84,1),FVector2D(.893,.98),FVector2D(.94,.93),FVector2D(.994,.69)})
			{
				Path.Emplace(FQuat::Identity,FVector(K.X*Len,0,0),FVector(1,K.Y,K.Y));
			}
			PF::AppendSweepPolygon(C.HM,Opts(),FTransform(Start),Section,Path);
			CurrentMaterialID()=1;
			// Long recessed grille, with clipped ends and thin separate light strips.
			Extrude(C.HM,P(.51,-.986,0),FVector::ForwardVector,FVector::UpVector,
				Scaled({{-.297,-.12},{-.265,-.46},{.258,-.46},{.297,-.16},
					{.297,.16},{.262,.46},{-.26,.46},{-.297,.13}},Len,H),.104*W);
			// Short faceted collars follow the casing, including its taper.
			auto Collar=[&](double X,double Width,double Rear,double Front,int Slot)
			{
				CurrentMaterialID()=Slot;
				const TArray<FTransform> Ends={
					FTransform(FQuat::Identity,FVector((X-Width*.5)*Len,0,0),FVector(1,Rear,Rear)),
					FTransform(FQuat::Identity,FVector((X+Width*.5)*Len,0,0),FVector(1,Front,Front))};
				PF::AppendSweepPolygon(C.HM,Opts(),FTransform(Start),Section,Ends);
			};
			Collar(.904,.021,1.014,.996,1);
			Collar(.921,.011,1.008,.987,2);
			Collar(.969,.048,.953,.786,2);
			Collar(.997,.011,.765,.691,1);
			Collar(.006,.017,.727,.786,1);
			Collar(.028,.025,.816,.878,2);
			Collar(.205,.009,1.014,1.02,2);
			Collar(.813,.006,1.015,1.014,2);
			for (int S : {-1,1})
			{
				CurrentMaterialID()=2;
				if (!Refit)
				{
					CurrentMaterialID()=1;
					Box(C.HM,P(1.002,.219*S,0),FVector(.002*Len,.338*W,.81*H));
					CurrentMaterialID()=2;
				}
				if (!DropPod) { Box(C.HM,P(1.002,0,.48*S),FVector(.006*Len,.91*W,.096*H)); }
				Box(C.HM,P(.008,0,.45*S),FVector(.023*Len,.91*W,.089*H));
				CurrentMaterialID()=1;
				Box(C.HM,P(.48,S*.726,.928),FVector(.41*Len,.064*W,.062*H));
				CurrentMaterialID()=0;
				Box(C.GM,P(-.003,0,.215*S),FVector(.003*Len,.86*W,.131*H));
				if (DropPod)
				{
					// Dark chamfered ducts with a pale central divider and brow.
					CurrentMaterialID()=1;
					Extrude(C.HM,P(1.003,S*.32,-.028),FVector::RightVector,FVector::UpVector,
						Scaled({{-.217,-.53},{.217,-.53},{.259,-.38},{.259,.35},
							{.19,.51},{-.19,.51},{-.259,.35},{-.259,-.38}},W,H),.002*Len);
					CurrentMaterialID()=2;
					Box(C.HM,P(1.005,.31*S,.307),FVector(.002*Len,.59*W,.06*H));
					CurrentMaterialID()=0;
					Box(C.GM,P(.982,.52*S,.726),FVector(.004*Len,.103*W,.09*H));
				}
				else if (Refit)
				{
					Box(C.GM,P(1.003,0,.233*S),FVector(.003*Len,.96*W,.089*H));
				}
				else
				{
					Box(C.GM,P(1.004,.219*S,0),FVector(.003*Len,.205*W,.684*H));
				}
			}
			CurrentMaterialID()=2;
			for (int J=0; J<4+C.Outfit(); ++J)
			{
				Box(C.HM,P(.089+.016*J,0,.961),FVector(.007*Len,.69*W,.105*H));
			}
			CurrentMaterialID()=2;
			Box(C.HM,P(.51,0,.975),FVector(.65*Len,.67*W,.18*H));
			// Outboard pennant on a pale inset. The red is paint, so it
			// receives the same illumination as the side of the pod.
			Box(C.HM,P(.514,.997,0),FVector(.534*Len,.032*W,.319*H));
			CurrentMaterialID()=3;
			Extrude(C.HM,P(0,1.017,0),FVector::ForwardVector,FVector::UpVector,
				Scaled({{.258,-.056},{.639,-.056},{.742,-.144},{.78,0},{.742,.144},{.639,.056},{.258,.056}},Len,H),.018*W);
			CurrentMaterialID()=0;
			Box(C.HM,P(.448,1.027,0),FVector(.365*Len,.011*W,.031*H));
			CurrentMaterialID()=2;
			Box(C.HM,P(.145,0,.86),FVector(.15*Len,.85*W,.28*H));
			for (int J=0; J<6; ++J)
			{
				CurrentMaterialID()=1;
				Box(C.HM,P(.818+J*.012,.947,0),FVector(.005*Len,.142*W,.83*H),FRotator(18,0,0));
			}
			if (DropPod)
			{
				CurrentMaterialID()=0;
				Box(C.HM,P(1.006,0,-.012),FVector(.003*Len,.142*W,1.28*H));
				Box(C.HM,P(1.005,0,.59),FVector(.002*Len,.99*W,.114*H));
			}
			// A unit square keeps UVs normalized across all pod proportions.
			// The material filters subpixel slats during a distant flyby.
			CurrentMaterialID()=1;
			const int First=C.GM->GetMeshRef().MaxTriangleID();
			PF::AppendRectangleXY(C.GM,Opts(),FTransform(FRotator(0,0,-90.*Side),
				P(.51,-1.047,0),FVector(.564*Len,.704*H,1.)),1.f,1.f);
			FinishDriveSurface(C.GM,First,1);
			CurrentMaterialID()=0;
			Box(C.HM,P(.53,0,1.06),FVector((Refit?.54:.42)*Len,.34*W,.12*H));
			if (DropPod || !Refit)
			{
				// Carry the casing, bands and luminous faces through the same
				// end treatment. The flat grille span retains its original UVs.
				C.Lay.TailInset=DropPod?.60f*H:0.f;
				auto ShapePod=[&](UDynamicMesh* Part,int Begin)
				{
					auto& Mesh=Part->GetMeshRef();
					for (int V=Begin; V<Mesh.MaxVertexID(); ++V)
					{
						FVector Q=Mesh.GetVertex(V)-Start;
						const double U=Q.X/Len;
						const double Aft=1.-FMath::SmoothStep(.035,.204,U);
						const double Fore=FMath::SmoothStep(.814,.963,U);
						if (DropPod)
						{
							Q.X+=Aft*(C.Lay.TailInset-.77*Q.Z)+Fore*(.41*Q.Z+.004*Len);
							Q.Y*=1.+.095*Fore;
						}
						else
						{
							Q.Z=Q.Z*(1.-.27*Aft+.12*Fore)+H*(.16*Aft-.095*Fore);
							Q.Y*=1.-.18*Aft+.17*Fore;
						}
						Mesh.SetVertex(V,Start+Q);
					}
				};
				ShapePod(C.HM,HullBegin);
				ShapePod(C.GM,GlowBegin);
			}
			C.Lay.DriveFaces[C.Lay.NacCount-1].Emplace(FirstFace,C.HM->GetMeshRef().MaxTriangleID());
		}
		C.Lay.NacLen=Len; C.Lay.NacH=H; C.Lay.NacW=W;
	}

	// Build in the span plane. Restrict the buried ends on short drop
	// pylons so they cannot project beyond the opposite side of the pod.
	void Pylon(FShipCtx& C, int32 Idx, const FVector& Root, const FVector& Tip, float RootAft, float RootFwd, float TipAft, float TipFwd, float Thick)
	{
		const int32 FirstFace=C.HM->GetMeshRef().MaxTriangleID();
		const FVector D(0.,Tip.Y-Root.Y,Tip.Z-Root.Z);
		const double Len=D.Size();
		const FVector V=D.GetSafeNormal(),U=FVector::ForwardVector;
		const FVector N=FVector::CrossProduct(U,V);
		const double Bury=FMath::Min(.9*Thick,.19*Len);
		const double Heel=RootFwd-RootAft,Toe=TipFwd-TipAft;
		// A structural foil uses the unglazed light alloy, including the root fillet.
		TGuardValue<int32> Paint(CurrentMaterialID(),2);
		// Spanwise sections form rounded root and tip fillets. The local
		// sweep frame maps Y to fore/aft and Z to the blade thickness.
		TArray<FTransform> Sections;
		auto CrossSection=[&](double T,double Curve,double Scale,double Flare)
		{
			const double Chord=FMath::Lerp(Heel,Toe,Curve);
			const double X=FMath::Lerp(RootAft,TipAft,Curve)+.5*Chord;
			Sections.Emplace(FQuat::Identity,FVector(T,X,0),FVector(1,Chord*Flare,Thick*Scale));
		};
		CrossSection(-Bury,0,1.94,1.15);
		CrossSection(.021*Len,.01,1.61,1.093);
		CrossSection(.073*Len,.028,1.24,1.038);
		CrossSection(.16*Len,.073,1,1.);
		CrossSection(.84*Len,.925,1,1.);
		CrossSection(.919*Len,.976,1.16,1.064);
		CrossSection(.973*Len,1,1.44,1.131);
		CrossSection(Len+Bury,1,1.78,1.18);
		const auto Foil=Scaled({{-.50,0},{-.46,-.33},{-.37,-.5},{.35,-.5},{.47,-.31},
			{.5,0},{.47,.31},{.35,.5},{-.37,.5},{-.46,.33}},1,1);
		PF::AppendSweepPolygon(C.HM,Opts(),FTransform(FRotationMatrix::MakeFromXY(V,U).Rotator(),Root),Foil,Sections);
		for (int Face : {-1,1})
		{
			const FVector Base=Root+N*(Face*.505*Thick);
			for (int Rail=0; Rail<2; ++Rail)
			{
				CurrentMaterialID()=Rail?2:1;
				const double A=Rail?.63:.31,B=A+(Rail?.12:.046);
				Extrude(C.HM,Base,U,V,{{RootAft+Heel*A,.182*Len},{RootAft+Heel*B,.182*Len},
					{TipAft+Toe*B,.845*Len},{TipAft+Toe*A,.845*Len}},Thick*.054);
			}
		}
		C.Lay.PylonRoot[Idx]=Root+U*((RootAft+RootFwd)*.5);
		C.Lay.DriveFaces[Idx].Emplace(FirstFace,C.HM->GetMeshRef().MaxTriangleID());
	}

	// A closed fan of leaves. Each sweep section lies in the vertical
	// plane of a rib. The sill is wider and farther aft than the lintel.
	void Hangar(FShipCtx& C,const FVector& Sill,double Width,double Height,int Leaves,bool Twin=false)
	{
		TGuardValue<int32> Paint(CurrentMaterialID(),1);
		const FTransform Frame(FRotator(0,90,0),Sill);
		// Local +Y points aft. Curve the path in plan and lower the top
		// corners to fit the round stern without a rectangular backing box.
		auto Section=[&](double U)
		{
			return FTransform(FQuat::Identity,FVector(U*Width*.5,-U*U*Height*.235,0),
				FVector(1,1,1.-.22*U*U));
		};
		auto Sweep=[&](int Slot,double A,double B,int Steps,TArray<FVector2D> Outline)
		{
			CurrentMaterialID()=Slot;
			EnsureCCW(Outline);
			TArray<FTransform> Path;
			for (int J=0; J<=Steps; ++J) { Path.Add(Section(FMath::Lerp(A,B,double(J)/Steps))); }
			PF::AppendSweepPolygon(C.HM,Opts(),Frame,Outline,Path);
		};
		Sweep(1,-1,1,24,Scaled({{-.34,-.035},{.53,-.035},{.524,.115},{.243,.93},{.145,1},{-.34,1}},Height,Height));
		for (int I=0; I<Leaves; ++I)
		{
			const double Gap=Twin?.008:.012;
			Sweep(2,2.*I/Leaves-1+Gap,2.*(I+1)/Leaves-1-Gap,3,
				Scaled({{.49,.062},{.564,.062},{.543,.212},{.265,.887},{.211,.887}},Height,Height));
		}
		if (Twin)
		{
			// Recess the fan visually between a curved eyebrow and a projecting apron.
			Sweep(1,-1.06,1.06,20,Scaled({{-.13,1.02},{.20,1.02},{.15,1.14},{-.13,1.14}},Height,Height));
			Sweep(2,-1.08,1.08,20,Scaled({{-.16,1.12},{.22,1.12},{.12,1.18},{-.16,1.18}},Height,Height));
			Sweep(0,-1.07,1.07,20,Scaled({{-.13,-.14},{.72,-.14},{.85,-.086},{.79,-.042},{-.13,-.042}},Height,Height));
			for (int Side : {-1,1})
			{
				CurrentMaterialID()=2;
				Box(C.HM,Sill+FVector(-.57*Height,.51*Side*Width,.085*Height),
					FVector(.17*Height,.063*Width,.39*Height));
				CurrentMaterialID()=0;
				Box(C.GM,Sill+FVector(-.662*Height,.51*Side*Width,.13*Height),
					FVector(.022*Height,.021*Width,.14*Height));
			}
		}
		Sweep(0,-1.04,1.04,24,Scaled({{-.22,.905},{.30,.905},{.276,1.01},{.085,1.089},{-.22,1.089}},Height,Height));
		Sweep(2,-1.02,1.02,24,Scaled({{.12,-.076},{.61,-.076},{.634,.038},{.12,.038}},Height,Height));
		for (int S : {-1,1})
		{
			Sweep(0,S<0?-1.055:.95,S<0?-.95:1.055,3,
				Scaled({{-.27,-.02},{.596,-.02},{.566,.195},{.279,.974},{-.27,.974}},Height,Height));
			CurrentMaterialID()=0;
			for (int J=0; J<3; ++J)
			{
				const double U=S*(.23+.116*J);
				Box(C.WM?C.WM:C.GM,Frame.TransformPosition(Section(U).TransformPosition({0,.304*Height,.953*Height})),
					FVector(.035*Height,.054*Width,.034*Height));
			}
			Box(C.GM,Sill+FVector(-.503*Height,S*.363*Width,-.073*Height),FVector(.094,.093,.052)*Height);
		}
	}

	constexpr double RefitAxis=-.052;
	constexpr double ExplorerRise=.020;
	constexpr double ExplorerAxis=-.046;
	constexpr double DishRadius=.026;
	constexpr double ExplorerBeam=1.24;
	constexpr double ExplorerDish=.0145;

	TArray<UMaterialInterface*> DriveMaterials(UObject* Owner,UMaterialInterface* Base,float Length,EStarshipClass Kind)
	{
		TArray<UMaterialInterface*> Set={Base};
		const bool Explorer=Kind==EStarshipClass::Excelsior;
		auto* Louvres=LoadObject<UMaterialInterface>(nullptr,
			TEXT("/Game/Slonk/Materials/Starfleet/M_NacelleGrille.M_NacelleGrille"));
		if (ensure(Louvres))
		{
			auto* Grille=UMaterialInstanceDynamic::Create(Louvres,Owner);
			Grille->SetScalarParameterValue(TEXT("Rows"),Explorer?7.f:5.f);
			Set.Add(Grille);
		}
		else { Set.Add(Base); }
		if (Kind==EStarshipClass::Miranda) { return Set; }
		auto* Parent=LoadObject<UMaterialInterface>(nullptr,
			TEXT("/Game/Slonk/Materials/Starfleet/M_Deflector.M_Deflector"));
		if (!ensure(Parent)) { Set.Add(Base); return Set; }
		auto* Dish=UMaterialInstanceDynamic::Create(Parent,Owner);
		Dish->SetScalarParameterValue(TEXT("CenterZ"),Length*(Explorer?ExplorerAxis:RefitAxis));
		Dish->SetScalarParameterValue(TEXT("WidthCm"),Length*(Explorer?ExplorerDish*ExplorerBeam:DishRadius));
		Dish->SetScalarParameterValue(TEXT("HeightCm"),Length*(Explorer?ExplorerDish:DishRadius));
		Dish->SetScalarParameterValue(TEXT("Intensity"),Explorer?31.f:12.f);
		Set.Add(Dish);
		return Set;
	}

	// Keep the patrol and dock finishes consistent. The hull can still
	// receive the fleet tint while dark fittings have their own response.
	void PlatingFrame(UMaterialInstanceDynamic* Mat,FVector Center,float Radius,int32 Seed,EStarshipClass Class)
	{
		Mat->SetVectorParameterValue(TEXT("PlateOrigin"),FLinearColor(Center.X,Center.Y,Center.Z));
		Mat->SetScalarParameterValue(TEXT("PlateRadius"),Radius);
		Mat->SetScalarParameterValue(TEXT("PlateSeed"),float(uint32(Seed)%1024));
		Mat->SetScalarParameterValue(TEXT("PlateSectors"),Radius>8500.f?56.f:48.f);
		// Finer pearl courses on the larger saucer, wider satin panels on Miranda.
		const bool Explorer=Class==EStarshipClass::Excelsior;
		const bool Light=Class==EStarshipClass::Miranda;
		Mat->SetScalarParameterValue(TEXT("PlateCourses"),Explorer?14.f:Light?11.f:10.f);
		Mat->SetScalarParameterValue(TEXT("PlateContrast"),Explorer?.202f:Light?.191f:.165f);
		Mat->SetScalarParameterValue(TEXT("PlateGloss"),Explorer?.225f:Light?.187f:.17f);
		Mat->SetScalarParameterValue(TEXT("PlatePearl"),Explorer?.19f:Light?.155f:.14f);
	}

	void ShipFinish(UMaterialInstanceDynamic* Mat,int Slot)
	{
		constexpr float Roughness[]={.37f,.51f,.30f,.44f};
		constexpr float Metal[]={.18f,.42f,.39f,.08f};
		// The saucer already has grouped physical windows and docking collars.
		// Only the engineering hull needs the projected cabin layer.
		Mat->SetScalarParameterValue(TEXT("WindowSaucerRadius"), 0.f);
		Mat->SetScalarParameterValue(TEXT("PanelScale"),1.f/355.f);
		Mat->SetScalarParameterValue(TEXT("Roughness"),Roughness[Slot]);
		Mat->SetScalarParameterValue(TEXT("Metallic"),Metal[Slot]);
		Mat->SetScalarParameterValue(TEXT("Specular"),Slot==2?.48f:.34f);
		if (Slot)
		{
			// The window mask also adds albedo. Disable the projection itself on fittings.
			Mat->SetScalarParameterValue(TEXT("WindowHullMinX"),1.e9f);
			Mat->SetScalarParameterValue(TEXT("WindowHullMaxX"),-1.e9f);
			Mat->SetScalarParameterValue(TEXT("PlateStrength"),0.f);
			Mat->SetVectorParameterValue(TEXT("HullColor"),Slot==3?FLinearColor(.38f,.041f,.029f):Slot==1?
				FLinearColor(.064f,.082f,.10f):FLinearColor(.41f,.466f,.51f));
			Mat->SetScalarParameterValue(TEXT("WindowGlow"),0.f);
		}
	}

	// The forward lip is the reference plane. Positive X faces the bow.
	// The three optical surfaces sit inside the housing, clear of the hull cap.
	void Deflector(FShipCtx& C,const FVector& Lip,double R,double Beam,bool bSpokes=false)
	{
		TGuardValue<int32> Paint(CurrentMaterialID(),1);
		auto Layer=[&](UDynamicMesh* Mesh,int Slot,std::initializer_list<FVector2D> Section)
		{
			CurrentMaterialID()=Slot;
			const int First=Mesh->GetMeshRef().MaxTriangleID();
			RevolveX(Mesh,Lip,Scaled(Section,R,R),48,1,Beam);
			FinishDriveSurface(Mesh,First,Slot);
		};
		Layer(C.HM,1,{{.90,-.49},{1.33,-.32},{1.24,.026},{1.03,.065},{.93,-.06}});
		Layer(C.HM,bSpokes?1:2,{{1.12,.035},{1.27,-.013},{1.29,.041},{1.14,.102},{1.09,.084}});
		// A continuous luminous surface carries the falloff and radial grooves.
		Layer(C.GM,2,{{0,-.39},{.99,-.38},{.99,-.075},{.78,-.152},{.49,-.223},{0,-.26}});
		CurrentMaterialID()=1;
		for (int I=0; I<12; ++I)
		{
			const double A=I*UE_DOUBLE_PI/6.;
			const FVector Radial(0,Beam*FMath::Cos(A),FMath::Sin(A));
			CylinderBetween(C.HM,Lip+(Radial*.94-FVector(.075,0,0))*R,
				Lip+(Radial*1.12+FVector(.087,0,0))*R,.024*R,6);
			if (bSpokes)
			{
				CylinderBetween(C.HM,Lip+(Radial*.39-FVector(.22,0,0))*R,
					Lip+(Radial*.96-FVector(.06,0,0))*R,.015*R,5);
			}
		}
	}

	// Service rings follow the same stations as the longitudinal profile.
	// Window groups alternate with solid pressure bulkheads along each flank.
	void EngineeringHull(FShipCtx& C,float Beam,const TArray<FVector2D>& Stations,
		std::initializer_list<FVector2D> Bow,double Aperture=DishRadius)
	{
		const FVector O=C.Lay.HullStart;
		const double L=C.L;
		TArray<FVector2D> Profile;
		Profile.Add(FVector2D::ZeroVector);
		for (const FVector2D& P : Stations) { Profile.Add(P*L); }
		for (const FVector2D& P : Bow) { Profile.Add(P*L); }
		RevolveX(C.HM,O,MoveTemp(Profile),36,1,Beam);
		Deflector(C,O+FVector(C.Lay.HullLen,0,0),Aperture*L,Beam);
		TGuardValue<int32> Paint(CurrentMaterialID(),2);
		for (int I=1; I<Stations.Num(); ++I)
		{
			const auto A=Stations[I-1],B=Stations[I];
			const double R=B.X,X=B.Y;
			CurrentMaterialID()=2;
			RevolveX(C.HM,O,Scaled({{R-.002,X-.002},{R+.0009,X-.0016},
				{R+.0011,X+.0016},{R-.002,X+.002}},L,L),36,1,Beam);
			// Narrow ventral strake and inspection plates follow the taper.
			const FVector2D Mid=(A+B)*.5;
			const FRotator Pitch=FVector(B.Y-A.Y,0,A.X-B.X).Rotation();
			Box(C.HM,O+FVector(Mid.Y,0,-Mid.X)*L,FVector((B-A).Size()*.88,.011,.0021)*L,Pitch);
			for (int Side : {-1,1})
			{
				const double Y=Mid.X*Beam*.37*Side;
				Box(C.HM,O+FVector(Mid.Y,Y,-.928*Mid.X)*L,FVector((B-A).Size()*.56,.007,.002)*L,
					FRotator(Pitch.Pitch,0,-Side*20.));
			}
			const int Count=FMath::FloorToInt((B.Y-A.Y)/.012);
			for (int J=1; J<Count; ++J)
			{
				if ((J+C.Outfit())%5==0) { continue; }
				const FVector2D P=FMath::Lerp(A,B,double(J)/Count);
				for (int S : {-1,1})
				{
					const FVector Center=O+FVector(P.Y,S*Beam*P.X,0)*L;
					CurrentMaterialID()=1;
					Box(C.HM,Center,FVector(.007,.0028,.004)*L);
					CurrentMaterialID()=0;
					Box((C.WM && J%3)?C.WM:C.GM,Center+FVector(0,.0015*S,0)*L,FVector(.0042,.0006,.0018)*L);
				}
			}
		}
	}

	// A shallow exhaust recess with a separate light behind each louvre.
	void ImpulseExhaust(FShipCtx& C,const FVector& At,double Width,double Height)
	{
		TGuardValue<int32> Paint(CurrentMaterialID(),1);
		const double D=Height*.24;
		Box(C.HM,At,FVector(D,Width,Height));
		CurrentMaterialID()=2;
		for (int S : {-1,1})
		{
			Box(C.HM,At+FVector(-D*.36,0,S*.47*Height),FVector(D,Width*1.04,Height*.12));
		}
		CurrentMaterialID()=0;
		if (C.WM) for (int I=-1; I<=1; ++I)
		{
			for (int S : {-1,1})
			{
				Box(C.WM,At+FVector(-D*.55,S*.227*Width,I*Height*.247),FVector(.18*D,.405*Width,.157*Height));
			}
		}
	}

	/** Twin-emitter phaser banks: low oval turrets on the saucer skin at the given bearings and radius fraction. */
	void PhaserBanks(FShipCtx& C, const FVector& SC, float R, float Stretch, std::initializer_list<float> Bearings, float Frac, float TopZ, float BotZ)
	{
		for (float Deg : Bearings)
		{
			const float A = FMath::DegreesToRadians(Deg);
			const FVector At = SC + FVector(FMath::Cos(A) * Stretch, FMath::Sin(A), 0.f) * R * Frac;
			Ellipsoid(C.HM, At + FVector(0.f, 0.f, TopZ), FVector(R * 0.03f, R * 0.018f, R * 0.012f), 6);
			if (BotZ != 0.f)
			{
				Ellipsoid(C.HM, At + FVector(0.f, 0.f, BotZ), FVector(R * 0.03f, R * 0.018f, R * 0.012f), 6);
			}
		}
	}

	/** The refit cruiser. Proportions from the Enterprise-A mesh: saucer centre 0.266 L forward, radius 0.234 L, the
	 *  engineering hull's axis 0.049 L below the centreline, nacelles 0.155 L out and 0.085 L up, half a ship long. */
	void BuildConstitution(FShipCtx& C)
	{
		const float L = C.L;
		FRandomStream& Rng = C.Rng;
		FShipLayout& Lay = C.Lay;
		const float R = L * 0.234f * Rng.FRandRange(.987f,1.013f);
		const FVector SC(L*.5f-R, 0.f, L * 0.047f);
		RevolveZ(C.HM, SC, RefitSaucerProfile(R), 64);
		Lay.SaucerC = SC; Lay.SaucerR = R; Lay.RimHalf = R * 0.088f;
		Lay.TopIn = R * 0.176f; Lay.TopOut = R * 0.11f; Lay.BotIn = -R * 0.088f; Lay.BotOut = -R * 0.088f; Lay.Top = R * 0.30f; Lay.Bottom = -R * 0.115f;
		PhaserBanks(C, SC, R, 1.f, { 40.f, -40.f, 140.f, -140.f, 90.f, -90.f }, 0.62f, R * 0.112f, -R * 0.088f);
		// Impulse deck at the back of the superstructure, two vents glowing aft.
		Extrude(C.HM,SC+FVector(0,0,.14)*R,FVector::ForwardVector,FVector::RightVector,
			Scaled({{-.94,-.115},{-.86,-.145},{-.56,-.088},{-.56,.088},{-.86,.145},{-.94,.115}},R,R),R*.096);
		for (int S : {-1,1})
		{
			TGuardValue<int32> Dark(CurrentMaterialID(),1);
			ImpulseExhaust(C,SC+FVector(-.94,.059*S,.145)*R,.102*R,.071*R);
			Box(C.HM,SC+FVector(-.755,.117*S,.187)*R,FVector(.157,.009,.006)*R);
		}
		// A narrow fantail opens out into the main pressure hull and a stepped bow.
		const float AxisZ = L*RefitAxis;
		const FVector Stern(-L * 0.254f, 0.f, AxisZ);
		const TArray<FVector2D> Stations={{.021,0},{.029,.039},{.036,.105},{.045,.185},{.051,.241},{.052,.284},{.048,.334}};
		Lay.bHull=true; Lay.HullStart=Stern; Lay.HullLen=L*.377; Lay.HullR=L*.052;
		EngineeringHull(C,1.f,Stations,{{.046,.346},{.04,.351},{.039,.36},{.033,.374},{.027,.377},{.026,.361},{0,.361}});
		// Raised fantail lofts into the circular pressure hull at the pylon roots.
		const auto Crown=Scaled({{-.98,0},{-.96,-.37},{.96,-.37},{.98,0},{.82,.62},
			{.63,.89},{.35,.98},{0,1},{-.35,.98},{-.63,.89},{-.82,.62}},1,1);
		TArray<FTransform> Deck;
		for (FVector Section : {FVector(-.003,.021,.03),FVector(.009,.024,.034),FVector(.033,.026,.038),
			FVector(.067,.028,.041),FVector(.116,.029,.042),FVector(.154,.031,.039)})
		{
			Deck.Emplace(FQuat::Identity,FVector(Section.X*L,0,0),FVector(1,Section.Y*L,Section.Z*L));
		}
		PF::AppendSweepPolygon(C.HM,Opts(),FTransform(Stern),Crown,Deck);
		// Neck leaning forward, with the torpedo launcher at its top.
		Extrude(C.HM,FVector::ZeroVector,FVector::ForwardVector,FVector::UpVector,
			Scaled({{-.014,-.028},{.085,-.028},{.105,.004},{.155,.038},{.066,.038},{.026,.012}},L,L),.025*L);
		Box(C.HM, FVector(L * 0.095f, 0.f, -L * 0.005f), FVector(L * 0.05f, L * 0.032f, L * 0.022f));
		if (C.WM)
		{
			for (int32 S = -1; S <= 1; S += 2)
			{
				Box(C.WM, FVector(L * 0.1205f, S * L * 0.009f, -L * 0.009f), FVector(L * 0.002f, L * 0.006f, L * 0.006f));
			}
		}
		// Segmented aft shutter and the impulse crystal sit on the upper spine.
		{
			TGuardValue<int32> Paint(CurrentMaterialID(),1);
			Hangar(C,FVector(-.258,0,-.051)*L,.043*L,.031*L,10);
			CurrentMaterialID()=2;
			for (int S : {-1,1})
			{
				Box(C.HM,Stern+FVector(.041,S*.019,.031)*L,FVector(.083,.004,.006)*L,FRotator(4,0,0));
				CurrentMaterialID()=1;
				Box(C.HM,FVector(.104,S*.0125,.016)*L,FVector(.008,.002,.039)*L,FRotator(-54,0,0));
				CurrentMaterialID()=2;
			}
			CylinderZ(C.HM,SC+FVector(-.8,0,.181)*R,.082*R,.025*R,24);
			CurrentMaterialID()=0;
			Ellipsoid(C.GM,SC+FVector(-.8,0,.207)*R,FVector(.062,.062,.022)*R,5);
			for (int J=0; J<4; ++J)
			{
				CurrentMaterialID()=2;
				Box(C.HM,FVector(.068+.010*J,0,.009+.007*J)*L,FVector(.059,.026,.0016)*L);
			}
		}
		// Nacelles on pylons swept back and up.
		const float Span=C.Outfit()==1?.172f:C.Outfit()==2?.142f:.155f;
		const float NacY=L*Span*Rng.FRandRange(.98f,1.02f);
		const float NacZ=L*(C.Outfit()==1?.072f:C.Outfit()==2?.099f:.085f)*Rng.FRandRange(.97f,1.03f);
		const float NacLen = L * 0.49f * Rng.FRandRange(0.94f, 1.04f), NacH = L * 0.026f, NacW = L * 0.018f;
		Nacelles(C, NacY, NacZ, -L * 0.5f, NacLen, NacH, NacW, true);
		for (int32 S = -1; S <= 1; S += 2)
		{
			const FVector Root(0.f, S * L * 0.03f, AxisZ + L * 0.033f), Tip(0.f, S * (NacY - NacW * 0.8f), NacZ - NacH * 0.7f);
			Pylon(C, (S + 1) / 2, Root, Tip, -L * .092f, L * .012f, -L * .185f, -L * .118f, L * .009f);
		}
	}

	/** The light cruiser: the same saucer, grown, with a flat aft section instead of a secondary hull, nacelles
	 *  slung below on short pylons, and (usually) the roll bar with the torpedo pod over the back. */
	void BuildMiranda(FShipCtx& C)
	{
		const float L = C.L;
		FRandomStream& Rng = C.Rng;
		const float R = L * 0.302f * Rng.FRandRange(.98f,1.02f);
		const FVector SC(L*.5f-R, 0.f, 0.f);
		const auto& Surface=Disc(false);
		Surface.Build(C,SC,R);
		PhaserBanks(C,SC,R,1.f,{40,-40,120,-120},.62f,R*Surface.Deck(.62),R*Surface.Belly(.62));
		// A shallow, clipped afterbody carries two independent hangars.
		const float T=.031f*L;
		Extrude(C.HM,FVector::ZeroVector,FVector::ForwardVector,FVector::RightVector,
			Scaled({{.11,-.248},{-.072,-.248},{-.172,-.195},{-.19,-.152},
				{-.19,.152},{-.172,.195},{-.072,.248},{.11,.248}},L,L),2*T);
		TGuardValue<int32> Paint(CurrentMaterialID(),0);
		auto Block=[&](FVector P,FVector Size,int Slot)
		{
			CurrentMaterialID()=Slot;
			Box(C.HM,P*L,Size*L);
		};
		// Taper the impulse spine between the two hangars.
		CurrentMaterialID()=2;
		Extrude(C.HM,FVector(0,0,.036)*L,FVector::ForwardVector,FVector::RightVector,
			Scaled({{-.229,-.021},{-.178,-.090},{.024,-.094},{.024,.094},{-.178,.090},{-.229,.021}},L,L),.019*L);
		Block({-.133,0,.046},{.145,.078,.012},0);
		for (int S : {-1,1})
		{
			Block({-.065,.137*S,.033},{.218,.085,.02},0);
			Hangar(C,FVector(-.192,.106*S,-.022)*L,.094*L,.043*L,14,true);
			ImpulseExhaust(C,FVector(-.191,.023*S,.002)*L,.041*L,.024*L);
			// Keel fairings blend the drop pylons into the broad underside.
			CurrentMaterialID()=0;
			Extrude(C.HM,FVector(-.032,.163*S,-.033)*L,FVector::ForwardVector,FVector::RightVector,
				Scaled({{-.113,-.022},{.066,-.041},{.117,-.014},{.122,.018},{.038,.04},{-.101,.024}},L,L),.014*L);
			Block({-.034,.162*S,-.041},{.162,.021,.004},2);
			for (int J=0; J<6; ++J)
			{
				Block({-.117+J*.021,.083*S,-.0315},{.013,.046,.002},2);
				Block({-.145+J*.026,.086*S,.047},{.017,.012,.003},1);
			}
			Block({-.194,.155*S,0},{.011,.006,.053},2);
			CurrentMaterialID()=0;
			if (C.WM) { Box(C.WM,FVector(-.2,.155*S,.019)*L,FVector(.002,.004,.004)*L); }
			for (int J=0; J<7; ++J)
			{
				Block({-.142+.018*J,.136*S,.044},{.009,.051,.0028},2);
			}
		}
		const float Y=L*(C.Outfit()==2?.221f:C.Outfit()==1?.249f:.265f)*Rng.FRandRange(.975f,1.025f);
		const float Z=-(C.Outfit()==2?.080f:.099f)*L;
		Nacelles(C,Y,Z,-.5f*L,.649f*L,.034f*L,.024f*L,true,true);
		for (int S : {-1,1})
		{
			CurrentMaterialID()=0;
			Pylon(C,(S+1)/2,{0,.169*S*L,-T},{0,S*Y,Z+.025*L},-.118*L,.042*L,-.151*L,-.045*L,.013*L);
			// Sloping shoulder with narrow upper flats and rolled outer edges.
			const auto Shoulder=Scaled({{-.033,0},{.033,0},{.031,.014},{.026,.028},
				{.021,.033},{.014,.035},{-.014,.035},{-.021,.033},{-.026,.028},{-.031,.014}},L,L);
			TArray<FTransform> Stations;
			for (FVector2D K : {FVector2D(-.121,.49),FVector2D(-.091,.94),
				FVector2D(-.060,1.),FVector2D(.067,1.)})
			{
				Stations.Emplace(FQuat::Identity,FVector(K.X*L,0,0),FVector(1,.7+.3*K.Y,K.Y));
			}
			auto& Hull=C.HM->GetMeshRef();
			const int Base=Hull.MaxVertexID();
			PF::AppendSweepPolygon(C.HM,Opts(),FTransform(FVector(0,.204*S,.023)*L),Shoulder,Stations);
			for (int V=Base; V<Hull.MaxVertexID(); ++V)
			{
				FVector Q=Hull.GetVertex(V);
				if (Q.X>0) { Q.X-=(Q.Z-.023*L)*.022/.035; }
				Hull.SetVertex(V,Q);
			}
			// Offset the apertures along the slanted shoulder. Lighting changes
			// independently of the main geometry seed and the running lights.
			FRandomStream Cabins(C.Rng.GetInitialSeed()^(S<0?1723:3499));
			for (int Row=0; Row<3; ++Row)
			{
				const double ZRow=.033+.0086*Row;
				const double XRow=.067-(ZRow-.023)*.022/.035;
				for (int J=-3; J<=3; ++J)
				{
					if ((Row==1 && J==0) || (Row!=1 && J==2)) { continue; }
					const double Width=(J==-2 || J==1)?.0042:.0026;
					const FVector P(XRow,S*(.204+.0061*J+(Row==1?.002:0)),ZRow);
					const FRotator Tilt(32,0,0);
					CurrentMaterialID()=1;
					Box(C.HM,P*L,FVector(.0016,Width+.0015,.0033)*L,Tilt);
					if (Cabins.FRand()>.28f)
					{
						CurrentMaterialID()=0;
						auto* Pane=(C.WM && Cabins.FRand()<.25f)?C.WM:C.GM;
						Box(Pane,(P+Tilt.Vector()*.00094)*L,FVector(.00048,Width,.0017)*L,Tilt);
					}
				}
			}
		}
		// Some survey variants omit the weapons bridge.
		if (C.Outfit()!=2)
		{
			for (int S : {-1,1})
			{
				CurrentMaterialID()=0;
				Extrude(C.HM,FVector(0,.204*S,0)*L,FVector::ForwardVector,FVector::UpVector,
					Scaled({{-.128,.040},{-.014,.040},{-.103,.106},{-.142,.106}},L,L),.012*L);
				Block({-.124,S*.204,.101},{.066,.028,.022},2);
				Block({-.088,S*.204,.101},{.020,.014,.014},1);
				CurrentMaterialID()=0;
				Box(C.GM,FVector(-.077,S*.204,.101)*L,FVector(.003,.008,.006)*L);
			}
			// One continuous foil arches over the bridge and meets both outboard housings.
			TArray<FTransform> Arch;
			for (int J=-16; J<=16; ++J)
			{
				const double U=J/16.;
				Arch.Emplace(FQuat::Identity,FVector(.204*U,0,.122-.021*U*U)*L,
					FVector(1,1+.54*U*U,1+.38*U*U));
			}
			PF::AppendSweepPolygon(C.HM,Opts(),FTransform(FRotator(0,90,0),FVector(-.124*L,0,0)),
				Scaled({{-.019,0},{-.013,-.005},{.014,-.005},{.018,0},{.012,.005},{-.012,.005}},L,L),Arch);
			// Follow the foil curvature so the service strip stays seated at both ends.
			for (int Side : {-1,1})
			{
				for (int J=0; J<6; ++J)
				{
					const double U=.34+.10*J;
					const double StripHeight=.127-.0191*U*U;
					CurrentMaterialID()=J==4?1:2;
					Box(C.HM,FVector(-.124,Side*.204*U,StripHeight)*L,FVector(.016,.018,.0016)*L,
						FRotator(0,0,Side*FMath::RadiansToDegrees(FMath::Atan(.0382*U/.204))));
				}
			}
			if (C.Outfit()==1)
			{
				Block({-.124,0,.122},{.061,.194,.022},2);
				Block({-.092,0,.122},{.004,.172,.014},1);
				CurrentMaterialID()=0;
				Box(C.GM,FVector(-.089,0,.122)*L,FVector(.003,.151,.004)*L);
				return;
			}
			// Tapered launcher with an inset on each end.
			Extrude(C.HM,FVector(-.129,0,.123)*L,FVector::RightVector,FVector::UpVector,
				Scaled({{-.038,0},{-.023,-.015},{.023,-.015},{.038,0},{.024,.016},{-.024,.016}},L,L),.098*L);
			for (int End : {-1,1})
			{
				Block({-.129+End*.049,0,.123},{.004,.054,.020},1);
				Block({-.129+End*.051,0,.123},{.003,.003,.019},2);
				CurrentMaterialID()=0;
				for (int S : {-1,1})
				{
					const FVector Mouth=FVector(-.129+End*.052,.014*S,.123)*L;
					CurrentMaterialID()=2;
					CylinderX(C.HM,Mouth,.0074*L,.003*L,16);
					CurrentMaterialID()=1;
					CylinderX(C.HM,Mouth+FVector(End*.0016*L,0,0),.0059*L,.001*L,16);
					CurrentMaterialID()=0;
					CylinderX(C.WM?C.WM:C.GM,Mouth+FVector(End*.0023*L,0,0),.0035*L,.001*L,16);
				}
			}
		}
	}

	void BuildExcelsior(FShipCtx& C)
	{
		const float L=C.L;
		auto& Lay=C.Lay;
		const float R=L*.207f*C.Rng.FRandRange(.988f,1.012f);
		const FVector SC(.5*L-R,0,.044*L);
		const auto& Surface=Disc(true);
		Surface.Build(C,SC,R);
		PhaserBanks(C,SC,R,1.f,{45,-45,135,-135},.62f,R*Surface.Deck(.62),R*Surface.Belly(.62));
		TGuardValue<int32> Paint(CurrentMaterialID(),0);
		auto Block=[&](FVector P,FVector Size,int Slot)
		{
			CurrentMaterialID()=Slot;
			Box(C.HM,P*L,Size*L);
		};
		// Broad impulse deck and ribbed dorsal interconnect.
		CurrentMaterialID()=2;
		Extrude(C.HM,FVector(.134,0,.058)*L,FVector::ForwardVector,FVector::RightVector,
			Scaled({{-.063,-.076},{-.021,-.085},{.064,-.055},{.064,.055},{-.021,.085},{-.063,.076}},L,L),.025*L);
		Block({.137,0,.071},{.102,.083,.009},0);
		for (int J=0; J<8; ++J)
		{
			Block({.098+.009*J,0,.0755},{.003,.071,.0016},2);
		}
		for (int S : {-1,1})
		{
			ImpulseExhaust(C,FVector(.071,S*.045,.056)*L,.054*L,.02*L);
			Block({.119,S*.057,.072},{.075,.011,.006},0);
			for (int J=0; J<5; ++J)
			{
				Block({.091+J*.012,S*.057,.075},{.005,.01,.0018},1);
			}
			CurrentMaterialID()=0;
		}
		// Rounded, ribbed interconnect below the impulse deck.
		auto Neck=[&](double Z,double Height,double Flare)
		{
			const double Shift=-.004;
			Extrude(C.HM,FVector(.147+Shift,0,Z)*L,FVector::ForwardVector,FVector::RightVector,
				Scaled({{-.095,-.021},{-.062,-.030},{.039,-.030},{.069,-.024},{.079,-.014},
					{.082,0},{.079,.014},{.069,.024},{.039,.030},{-.062,.030},{-.095,.021}},L*Flare,1.26*L*Flare),Height*L);
		};
		Neck(.019,.050,1.);
		CurrentMaterialID()=1;
		for (int J=0; J<12; ++J) { Neck(.005+.0026*J,.0011,1.013); }
		// The fantail rises into the pylon shelf. The forward sections broaden
		// toward the waterline and the inset dish looks slightly downwards.
		const FVector Stern=FVector(-.263,0,ExplorerAxis)*L;
		Lay.bHull=true; Lay.HullStart=Stern; Lay.BellyStation=.78f; Lay.SternRise=ExplorerRise*L; Lay.HullLen=.451*L; Lay.HullR=.050*L;
		const int FirstHull=C.HM->GetMeshRef().MaxVertexID();
		const int FirstGlow=C.GM->GetMeshRef().MaxVertexID();
		const FVector Lip=Stern+FVector(Lay.HullLen,0,0);
		const TArray<FVector2D> Profile=Scaled({
			{0,0},{.012,0},{.015,.024},{.016,.071},{.0165,.129},{.017,.191},
			{.020,.229},{.028,.258},{.040,.285},{.047,.309},{.050,.338},
			{.050,.368},{.048,.392},{.044,.413},{.039,.432},{.033,.448},
			{.028,.459},{.024,.465},{.021,.466},{.0195,.463},{.0188,.459},{.017,.455},{.016,.450},{.0144,.441},{0,.441}},L,L);
		// Assign the return of the lip a matte lining before applying the rake.
		// Keep a single continuous shell so the bezel has no overlapping faces.
		const int FirstFace=C.HM->GetMeshRef().MaxTriangleID();
		RevolveX(C.HM,Stern,Profile,64,1,ExplorerBeam);
		auto& Shell=C.HM->GetMeshRef();
		if (Shell.HasAttributes() && Shell.Attributes()->HasMaterialID())
		{
			auto* Slots=Shell.Attributes()->GetMaterialID();
			for (int T=FirstFace; T<Shell.MaxTriangleID(); ++T)
			{
				if (!Shell.IsTriangle(T)) { continue; }
				const FVector Q=(Shell.GetTriCentroid(T)-Stern)/L;
				if (Q.X>.440 && FMath::Square(Q.Y/ExplorerBeam)+Q.Z*Q.Z<FMath::Square(.021))
				{
					Slots->SetValue(T,1);
				}
			}
		}
		const int FirstWarm=C.WM?C.WM->GetMeshRef().MaxVertexID():0;
		Deflector(C,Lip,ExplorerDish*L,ExplorerBeam,true);
		if (C.WM)
		{
			CurrentMaterialID()=0;
			RevolveX(C.WM,Lip,Scaled({{0,-.32},{.24,-.27},{.23,-.227},{0,-.206}},
				ExplorerDish*L,ExplorerDish*L),32,1,ExplorerBeam);
		}
		// Apply the same continuous rake to the pressure hull, bezel and light.
		// Preserve Y and Z around the aperture for the local-space material.
		auto Shape=[&](UDynamicMesh* Part,int First)
		{
			auto& Mesh=Part->GetMeshRef();
			for (int V=First; V<Mesh.MaxVertexID(); ++V)
			{
				FVector P=Mesh.GetVertex(V)/L;
				const double D=P.Z-ExplorerAxis;
				const double Rake=FMath::SmoothStep(.018,.187,P.X);
				const double Rise=1.-FMath::SmoothStep(-.066,.068,P.X);
				const double Shoulder=FMath::SmoothStep(.020,.048,D);
				P.X+=Rake*(.78*D+.009*Shoulder);
				P.Y*=1.+.13*Shoulder;
				P.Z+=ExplorerRise*Rise;
				Mesh.SetVertex(V,P*L);
			}
		};
		Shape(C.HM,FirstHull);
		Shape(C.GM,FirstGlow);
		if (C.WM) { Shape(C.WM,FirstWarm); }
		// A narrow perimeter belt ties the curved flanks into the ribbed neck.
		auto Belt=[&](double Z,double Width,double Height,int Slot)
		{
			CurrentMaterialID()=Slot;
			RevolveZ(C.HM,FVector(.096,0,Z)*L,
				Scaled({{0,-1},{.90,-1},{.974,-.71},{1,-.22},{1,.44},{.976,1},{0,1}},L,Height*L),
				64,FVector(.139,Width,1));
		};
		Belt(-.007,.065,.009,0);
		Belt(-.003,.0658,.0013,2);
		Belt(-.010,.0653,.00055,1);
		for (int J=0; J<5; ++J)
		{
			CurrentMaterialID()=J==0?1:2;
			const double X=-.169+.015*J;
			const double H=.016+.00011*J;
			RevolveX(C.HM,FVector(X,0,ExplorerAxis+ExplorerRise)*L,
				Scaled({{0,-.001},{H,-.001},{H+.00065,0},{H,.001},{0,.001}},L,L),32,1,ExplorerBeam);
		}
		// Small grouped ports follow the flanks, with spaces between decks.
		for (int Side : {-1,1})
		{
			for (int Row=0; Row<4; ++Row)
			{
				const double D=.021-.009*Row;
				for (int J=0; J<17; ++J)
				{
					if ((J+Row)%5==1 || (J<3 && Row==3)) { continue; }
					const double X=.035+J*.0055;
					const double Local=X+.263-.78*D*FMath::SmoothStep(.018,.187,X);
					double Radius=0;
					for (int I=2; I<Profile.Num(); ++I)
					{
						const auto A=Profile[I-1]/L,B=Profile[I]/L;
						if (Local<=B.Y) { Radius=FMath::Lerp(A.X,B.X,(Local-A.Y)/(B.Y-A.Y)); break; }
					}
					const double Y=FMath::Sqrt(FMath::Max(0.,Radius*Radius-D*D))*ExplorerBeam;
					const double Z=ExplorerAxis+D+ExplorerRise*(1.-FMath::SmoothStep(-.066,.068,X));
					CurrentMaterialID()=0;
					Box(C.GM,FVector(X,Side*Y,Z)*L,FVector(.0022,.0024,.00125)*L);
				}
			}
		}
		CurrentMaterialID()=0;
		// Thin horizontal shelf and rising outer knees beneath the long engines.
		Extrude(C.HM,FVector(0,0,-.019)*L,FVector::ForwardVector,FVector::RightVector,
			Scaled({{-.264,-.028},{-.245,-.049},{-.178,-.052},{-.065,-.029},
				{-.065,.029},{-.178,.052},{-.245,.049},{-.264,.028}},L,L),.022*L);
		Hangar(C,FVector(-.265,0,-.032)*L,.050*L,.030*L,12);
		const float Y=L*(C.Outfit()==1?.143f:C.Outfit()==2?.117f:.126f)*C.Rng.FRandRange(.98f,1.02f);
		const float Z=L*(C.Outfit()==1?.052f:C.Outfit()==2?.064f:.060f);
		Nacelles(C,Y,Z,-.5*L,.528*L,.020*L,.019*L,false);
		for (int S : {-1,1})
		{
			CurrentMaterialID()=0;
			const FVector Root(0,.039*L*S,-.019*L),Knee(0,S*(Y-.022*L),-.015*L);
			const int Index=(S+1)/2;
			Pylon(C,Index,Knee,{0,S*Y,Z-.014*L},-.253*L,-.168*L,-.305*L,-.225*L,.011*L);
			Pylon(C,Index,Root,Knee,-.238*L,-.127*L,-.253*L,-.168*L,.009*L);
			// Layer the drive saddle over the upturned knee and taper its ends.
			CurrentMaterialID()=2;
			Extrude(C.HM,FVector(-.265*L,S*Y,Z),FVector::ForwardVector,FVector::UpVector,
				Scaled({{-.064,-.013},{-.043,-.025},{.034,-.025},{.057,-.015},{.052,-.012},{-.054,-.012}},L,L),.026*L);
			for (int J=0; J<5; ++J)
			{
				Block({-.296+.014*J,S*Y/L,Z/L-.024},{.006,.028,.003},1);
			}
			// A flared knee joins both sweeps at the same station.
			CurrentMaterialID()=2;
			Extrude(C.HM,Knee,FVector::ForwardVector,FVector::UpVector,
				Scaled({{-.264,-.001},{-.246,-.008},{-.181,-.008},{-.159,-.001},
					{-.177,.007},{-.252,.007}},L,L),.018*L);
			for (int J=0; J<7; ++J)
			{
				Block({-.241+.012*J,.031*S,-.008},{.009,.017,.003},2);
			}
			Block({-.201,.044*S,-.011},{.078,.016,.010},2);
		}
	}

	void BuildFamily(FShipCtx& C,EStarshipClass Class)
	{
		switch (Class)
		{
		case EStarshipClass::Miranda: BuildMiranda(C); break;
		case EStarshipClass::Excelsior: BuildExcelsior(C); break;
		default: BuildConstitution(C); break;
		}
		SaucerDetails(C,Class);
		if (Class==EStarshipClass::Miranda || !C.Outfit()) { return; }
		// Alternate mission fits on the aft saucer. Keep the outer rim
		// clear for docking, and leave the impulse deck on the centreline.
		const bool Survey=C.Outfit()==1;
		const double R=C.Lay.SaucerR;
		const double Z=Class==EStarshipClass::Excelsior?Disc(true).Deck(.626):.11;
		TGuardValue<int32> Paint(CurrentMaterialID(),0);
		for (int Side : {-1,1})
		{
			const FVector Base=C.Lay.SaucerC+FVector(-.49,.39*Side,Z)*R;
			CurrentMaterialID()=0;
			Extrude(C.HM,Base,FVector::ForwardVector,FVector::RightVector,
				Scaled({{-.21,-.06},{.13,-.06},{.21,0},{.13,.06},{-.21,.06}},R,Survey?.74*R:1.55*R),.075*R);
			CurrentMaterialID()=2;
			if (Survey)
			{
				Box(C.HM,Base+FVector(-.05,0,.047)*R,FVector(.275,.062,.03)*R);
				CylinderZ(C.HM,Base+FVector(-.12,0,.072)*R,.046*R,.028*R,16);
			}
			else
			{
				for (int J=0; J<6; ++J)
				{
					Box(C.HM,Base+FVector(-.17+.05*J,0,.04)*R,FVector(.032,.142,.011)*R);
				}
			}
			CurrentMaterialID()=0;
			if (C.WM) { Box(C.WM,Base+FVector(-.211,0,.019)*R,FVector(.004,Survey?.055:.13,.012)*R); }
		}
	}

	/** Running lights and floodlights from the layout. Red to port (-Y), green to starboard (+Y), white strobes
	 *  top, bottom and nose, steady amber formation lights along the saucer rim and the nacelle tails. Every ship
	 *  gets its own blink phase so a fleet never flashes in unison. */
	void ShipLights(FShipCtx& C, TArray<FRunningLight>& Lights, TArray<FHullFloodlight>& Floods, bool DockTraffic=false)
	{
		using RL = URunningLightsComponent;
		const float L = C.L;
		FRandomStream& Rng = C.Rng;
		const FShipLayout& Lay = C.Lay;
		const FVector SC = Lay.SaucerC;
		const float R = Lay.SaucerR, St = Lay.SaucerStretch;
		const float Bulb = L * 0.0012f;
		const float Ph = Rng.FRand();
		const float Strobe = Rng.FRandRange(1.6f, 2.2f);
		const float Blink = Rng.FRandRange(1.1f, 1.5f);
		Lights.Add(FRunningLight(SC + FVector(0.f, -R * 1.01f, 0.f), RL::PortRed(), ERunningLightMode::Blink, Blink, Ph, Bulb * 1.3f));
		Lights.Add(FRunningLight(SC + FVector(0.f, R * 1.01f, 0.f), RL::StarboardGreen(), ERunningLightMode::Blink, Blink, Ph, Bulb * 1.3f));
		Lights.Add(FRunningLight(SC + FVector(R * St * 1.01f, 0.f, 0.f), RL::StrobeWhite(), ERunningLightMode::Strobe, Strobe, Ph, Bulb * 1.2f));
		Lights.Add(FRunningLight(SC + FVector(0.f, 0.f, Lay.Top + Bulb), RL::StrobeWhite(), ERunningLightMode::Strobe, Strobe, Ph + 0.5f, Bulb * 1.2f));
		Lights.Add(FRunningLight(SC + FVector(0.f, 0.f, Lay.Bottom - Bulb), RL::StrobeWhite(), ERunningLightMode::Strobe, Strobe, Ph + 0.5f, Bulb * 1.2f));
		{
			// Formation lights at 35, 70, 110 and 145 degrees either side of the nose, alternating slow blinks.
			const float Angles[4] = { 35.f, 70.f, 110.f, 145.f };
			for (int32 k = 0; k < 8; ++k)
			{
				const float A = FMath::DegreesToRadians(Angles[k % 4] * (k < 4 ? 1.f : -1.f));
				const FVector P = SC + FVector(FMath::Cos(A) * St, FMath::Sin(A), 0.f) * R * 1.005f;
				Lights.Add(FRunningLight(P, RL::FormationAmber(), ERunningLightMode::Blink, Blink * 2.f, Ph + 0.5f * (k % 2), Bulb * 0.6f, 0.45f));
			}
		}
		// The station supplies fill light, so use a lower output in the gallery.
		for (int Side : {-1,1})
		{
			const FVector Lamp=SC+FVector(.2,.055*Side,.228)*R;
			const FVector Target=SC+FVector(.645*R,.135*Side*R,Lay.TopOut);
			Floods.Emplace(Lamp,Target,.22*R,DockTraffic?4.f:18.f);
		}
		if (Lay.bHull)
		{
			// Engineering hull: a white strobe under the belly and an amber tail light; floods along the flanks from the stern.
			Lights.Add(FRunningLight(Lay.HullStart + FVector(Lay.HullLen * Lay.BellyStation, 0.f, -Lay.HullR * 1.02f), RL::StrobeWhite(), ERunningLightMode::Strobe, Strobe, Ph + 0.25f, Bulb));
			Lights.Add(FRunningLight(Lay.HullStart + FVector(-Bulb, 0.f, Lay.SternRise), RL::FormationAmber(), ERunningLightMode::Steady, 1.f, 0.f, Bulb, 0.7f));
			if (!DockTraffic) for (int32 Side = -1; Side <= 1; Side += 2)
			{
				Floods.Add(FHullFloodlight(Lay.HullStart + FVector(Lay.HullLen * 0.08f, Side * Lay.HullR * 1.1f, Lay.SternRise + Lay.HullR * 0.1f), Lay.HullStart + FVector(Lay.HullLen * 0.75f, Side * Lay.HullR * 1.0f, 0.f), Lay.HullR * 0.7f, 14.f));
			}
		}
		for (int32 i = 0; i < Lay.NacCount; ++i)
		{
			const FVector NS = Lay.NacStart[i];
			const float Side = NS.Y < 0.f ? -1.f : 1.f;
			const float NacLen = Lay.NacLen, NacH = Lay.NacH, NacW = Lay.NacW;
			// Tail of each nacelle: red/green by side, plus an outboard strobe at mid-length.
			Lights.Add(FRunningLight(NS + FVector(Lay.TailInset-Bulb, 0.f, 0.f), Side < 0 ? RL::PortRed() : RL::StarboardGreen(), ERunningLightMode::Blink, Blink, Ph, Bulb));
			Lights.Add(FRunningLight(NS + FVector(NacLen * 0.5f, Side * NacW * 1.02f, 0.f), RL::StrobeWhite(), ERunningLightMode::Strobe, Strobe, Ph + 0.25f + 0.1f * i, Bulb * 0.9f));
			if (DockTraffic) { continue; }
			// Pylon root lamp pointing at the nacelle's inboard underside, a lamp on the nacelle's top shoulder shining
			// aft along the registry, and one on its outboard shoulder for the flank.
			const FVector PylonRoot = Lay.PylonRoot[i];
			Floods.Add(FHullFloodlight(PylonRoot + FVector(0.f, 0.f, NacH * 0.5f), NS + FVector(NacLen * 0.5f, -Side * NacW * 0.6f, -NacH * 0.75f), NacH * 1.1f, 14.f));
			Floods.Add(FHullFloodlight(NS + FVector(NacLen * 0.85f, 0.f, NacH * 1.1f), NS + FVector(NacLen * 0.3f, 0.f, NacH * 0.9f), NacH * 0.9f, 12.f));
			Floods.Add(FHullFloodlight(NS + FVector(NacLen * 0.85f, Side * NacW * 1.1f, NacH * 0.2f), NS + FVector(NacLen * 0.3f, Side * NacW * 0.95f, 0.f), NacH * 0.9f, 12.f));
		}
		if (DockTraffic) { return; }
		// Saucer floodlights: lamps near the middle of the top and underside facing radially out across the plating.
		{
			const float Angles[6] = { 35.f, 90.f, 145.f, -35.f, -90.f, -145.f };
			for (float Deg : Angles)
			{
				const float A = FMath::DegreesToRadians(Deg);
				const FVector Dir(FMath::Cos(A) * St, FMath::Sin(A), 0.f);
				for (int32 Up = -1; Up <= 1; Up += 2)
				{
					// No aft-facing lamps under the saucer: they would wash the neck and engineering hull.
					if (Up < 0 && FMath::Abs(Deg) > 100.f) { continue; }
					const float LampZ = Up > 0 ? Lay.TopIn + L * 0.004f : Lay.BotIn - L * 0.004f;
					const float PatchZ = Up > 0 ? Lay.TopOut : Lay.BotOut;
					Floods.Add(FHullFloodlight(SC + Dir * R * 0.24f + FVector(0.f, 0.f, LampZ), SC + Dir * R * 0.68f + FVector(0.f, 0.f, PatchZ), R * 0.16f, 14.f));
				}
			}
		}
	}
}

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkPlateTest,"Slonk.Vessel.HullPlating",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FSlonkPlateTest::RunTest(const FString&)
{
	const TCHAR* Names[]={TEXT("M_Hull_Plated"),TEXT("M_Constitution_Plated"),
		TEXT("M_ConstitutionMasked_Plated"),TEXT("MI_SweptArmour"),TEXT("MI_OverlappingScales")};
	for (int I=0; I<int(UE_ARRAY_COUNT(Names)); ++I)
	{
		const FString Asset=FString::Printf(TEXT("/Game/Slonk/Materials/Plating/%s.%s"),Names[I],Names[I]);
		auto* Parent=LoadObject<UMaterialInterface>(nullptr,*Asset);
		if (!TestNotNull(Asset,Parent)) { continue; }
		if (I==2) { TestTrue(TEXT("Stern aperture keeps its mask"),Parent->GetBlendMode()==BLEND_Masked); }
		float Style=-1;
		TestTrue(Asset+TEXT(" motif"),Parent->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("PlateStyle")),Style)
			&& Style==FMath::Max(0,I-2));
		auto* Mid=UMaterialInstanceDynamic::Create(Parent,GetTransientPackage());
		PlatingFrame(Mid,FVector(3100,0,270),9200.f,33,EStarshipClass::Excelsior);
		float Courses=0;
		TestTrue(Asset+TEXT(" Excelsior courses"),Mid->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("PlateCourses")),Courses) && Courses==14.f);
		PlatingFrame(Mid,FVector(3100,0,270),9200.f,33,EStarshipClass::Miranda);
		TestTrue(Asset+TEXT(" Miranda courses"),Mid->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("PlateCourses")),Courses) && Courses==11.f);
		float Radius=0,Strength=0;
		TestTrue(Asset+TEXT(" mesh scale"),Mid->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("PlateRadius")),Radius)
			&& Radius==9200.f);
		ShipFinish(Mid,2);
		TestTrue(Asset+TEXT(" unpatterned trim"),Mid->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("PlateStrength")),Strength)
			&& Strength==0.f);
		TestTrue(Asset+TEXT(" parent unchanged"),Parent->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("PlateStrength")),Strength)
			&& Strength==1.f);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkRefitGeometry,"Slonk.Vessel.RefitGeometry",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FSlonkRefitGeometry::RunTest(const FString&)
{
	using namespace SlonkMesh;
	for (const auto Class : {EStarshipClass::Miranda,EStarshipClass::Constitution,EStarshipClass::Excelsior})
	{
		const float L=Class==EStarshipClass::Miranda?24300.f:Class==EStarshipClass::Excelsior?46700.f:30500.f;
		for (int Seed : {12,15,13,14,621,-9,66,67,68})
		{
			FRandomStream Rng(Seed);
			FShipLayout Layout;
			TGuardValue<int32> Paint(CurrentMaterialID(),0);
			FShipCtx C{NewObject<UDynamicMesh>(),NewObject<UDynamicMesh>(),NewObject<UDynamicMesh>(),Rng,L,Layout};
			C.Name=TEXT("USS Meridian");
			C.RegistryNumber=1813;
			BuildFamily(C,Class);
			int Bad=0,Total=0;
			FBox Bounds(ForceInit);
			for (auto* Part : {C.HM,C.GM,C.WM})
			{
				const auto& Mesh=Part->GetMeshRef();
				Total+=Mesh.TriangleCount();
				for (int T : Mesh.TriangleIndicesItr())
				{
					if (!(Mesh.GetTriArea(T)>.001)) { ++Bad; }
					if (Mesh.HasAttributes() && Mesh.Attributes()->HasMaterialID())
					{
						const int Slot=Mesh.Attributes()->GetMaterialID()->GetValue(T);
						if (Slot<0 || Slot>(Part==C.HM?3:Part==C.GM?(Layout.bHull?2:1):0)) { ++Bad; }
					}
				}
				for (int V : Mesh.VertexIndicesItr()) { Bounds+=Mesh.GetVertex(V); }
			}
			const FString Label=FString::Printf(TEXT("%s %d"),SlonkDesign::ClassName(Class),Seed);
			TArray<FRunningLight> Lamps;
			TArray<FHullFloodlight> Spots;
			ShipLights(C,Lamps,Spots,true);
			TestEqual(Label+TEXT(" dock spots"),Spots.Num(),2);
			TestTrue(Label+TEXT(" running lamps"),Lamps.Num()>=17);
			TestEqual(Label+TEXT(" faces and slots"),Bad,0);
			TestTrue(Label+TEXT(" hull length"),FMath::Abs(Bounds.GetSize().X/L-1.)<.012);
			TestTrue(Label+TEXT(" symmetric pods"),Layout.NacCount==2 && Layout.NacStart[0].Y==-Layout.NacStart[1].Y);
			TestTrue(Label+TEXT(" engine elevation"),(Layout.NacStart[0].Z<0)==(Class==EStarshipClass::Miranda));
			if (Class==EStarshipClass::Miranda && C.Outfit()==0)
			{
				const double Span=FMath::Abs(Layout.NacStart[0].Y)*2./L;
				TestTrue(Label+TEXT(" outboard nacelle spacing"),Span>.51 && Span<.55);
			}
			if (Class==EStarshipClass::Excelsior)
			{
				TestTrue(Label+TEXT(" raised drives"),Layout.NacStart[0].Z>Layout.SaucerC.Z);
				TestTrue(Label+TEXT(" forward belly lamp"),Layout.BellyStation>.75f);
			}
			if (Class!=EStarshipClass::Constitution)
			{
				const auto& Section=Disc(Class==EStarshipClass::Excelsior);
				TestTrue(Label+TEXT(" thin outer deck"),Section.Deck(.91)-Section.Belly(.91)<.095);
				TestTrue(Label+TEXT(" stepped sensor dome"),Section.Belly(0)<Section.Belly(.62)-.09);
			}
			// Check the first visible surface at physical openings. A valid mesh
			// can still have a hull cap hiding the emissive part behind it.
			auto Visible=[&](FVector Start,FVector End,const UDynamicMesh* Expected,int ExpectedSlot=0)
			{
				const UDynamicMesh* First=nullptr;
				int FirstSlot=0;
				double Best=(End-Start).SizeSquared();
				for (const UDynamicMesh* Part : {C.HM,C.GM,C.WM})
				{
					const auto& Mesh=Part->GetMeshRef();
					for (int T : Mesh.TriangleIndicesItr())
					{
						FVector A,B,D,Hit,Normal;
						Mesh.GetTriVertices(T,A,B,D);
						if (FMath::SegmentTriangleIntersection(Start,End,A,B,D,Hit,Normal))
						{
							const double Dist=(Hit-Start).SizeSquared();
							if (Dist<Best)
							{
								Best=Dist;
								First=Part;
								FirstSlot=Mesh.HasAttributes() && Mesh.Attributes()->HasMaterialID()?
									Mesh.Attributes()->GetMaterialID()->GetValue(T):0;
							}
						}
					}
				}
				return First==Expected && FirstSlot==ExpectedSlot;
			};
			const FVector Step(.02*L,0,0);
			if (Layout.bHull)
			{
				const FVector Dish=Layout.HullStart+FVector(Layout.HullLen,.014*L,.004*L);
				TestTrue(Label+TEXT(" exposed dish"),Visible(Dish+Step,Dish-Step,C.GM,2));
				if (Class==EStarshipClass::Excelsior)
				{
					const FVector Core=Layout.HullStart+FVector(Layout.HullLen,.001*L,0);
					TestTrue(Label+TEXT(" warm center"),Visible(Core+Step,Core-Step,C.WM));
				}
			}
			for (int Pod=0; Pod<2; ++Pod)
			{
				if (Class==EStarshipClass::Miranda && C.Outfit()==0)
				{
					const FVector Tube=FVector(-.183,Pod?.014:-.014,.123)*L;
					TestTrue(Label+TEXT(" aft launcher opening"),Visible(Tube-Step,Tube+Step,C.WM));
				}
				// The Excelsior tail tapers upward. Sample its upper light strip.
				const double Strip=Class==EStarshipClass::Excelsior?.317:.215;
				const FVector Tail=Layout.NacStart[Pod]+FVector(Layout.TailInset,.06*Layout.NacW,Strip*Layout.NacH);
				TestTrue(Label+TEXT(" tail lighting"),Visible(Tail-Step,Tail+Step,C.GM));
				const double Side=Pod?1.:-1.;
				if (Class==EStarshipClass::Excelsior)
				{
					const FVector Intake=Layout.NacStart[Pod]+FVector(Layout.NacLen,Side*.25*Layout.NacW,0);
					TestTrue(Label+TEXT(" forward engine lights"),Visible(Intake+Step,Intake-Step,C.GM));
				}
				const FVector Grille=Layout.NacStart[Pod]+FVector(.503*Layout.NacLen,-Side*Layout.NacW,.002*Layout.NacH);
				const FVector Across(0,.45*Side*Layout.NacW,0);
				TestTrue(Label+TEXT(" exposed grille"),Visible(Grille-Across,Grille+Across,C.GM,1));
				const FVector Exhaust=Class==EStarshipClass::Miranda?FVector(-.191,.032*Side,.0021)*L:
					Class==EStarshipClass::Excelsior?FVector(.071,.057*Side,.0561)*L:
					Layout.SaucerC+FVector(-.94,.082*Side,.1455)*Layout.SaucerR;
				TestTrue(Label+TEXT(" impulse opening"),Visible(Exhaust-Step,Exhaust+Step,C.WM));
			}
			const double D=Class==EStarshipClass::Excelsior?625000.:450000.;
			TestTrue(Label+TEXT(" cradle"),Bounds.GetExtent().Y<.024*D && Bounds.Max.Z<.015*D && Bounds.Min.Z>-.015*D);
			UE_LOG(LogTemp,Display,TEXT("Refit %s %d triangles, cm %s"),*Label,Total,*Bounds.GetSize().ToString());
		}
	}
	return true;
}
#endif

EStarshipClass AProceduralStarship::GetBuiltClass() const
{
	FRandomStream Stream(Seed);
	return SlonkDesign::ResolveShip(ShipClass, Stream);
}

EStationStyle ASpaceStation::GetBuiltStyle() const
{
	FRandomStream Stream(Seed);
	return SlonkDesign::ResolveStation(Style, Stream);
}

namespace
{
	// Filter the render copy only. Collision, cloak field and damage calculations
	// continue to use the complete hull. Ranges are half-open and ordered.
	class FWarbirdDistanceMesh final : public IRenderMeshPostProcessor
	{
		TArray<FIntPoint> Trim;
	public:
		explicit FWarbirdDistanceMesh(const TArray<FIntPoint>& Ranges) : Trim(Ranges) {}
		virtual void ProcessMesh(const UE::Geometry::FDynamicMesh3& Source, UE::Geometry::FDynamicMesh3& Output) override
		{
			using namespace UE::Geometry;
			TArray<int32> Keep;
			Keep.Reserve(Source.TriangleCount());
			int32 Range=0;
			for (int32 ID : Source.TriangleIndicesItr())
			{
				while (Range<Trim.Num() && ID>=Trim[Range].Y) { ++Range; }
				if (Range==Trim.Num() || ID<Trim[Range].X) { Keep.Add(ID); }
			}
			Output.Clear();
			Output.EnableMatchingAttributes(Source);
			FDynamicMeshEditor Editor(&Output);
			FMeshIndexMappings Maps;
			FDynamicMeshEditResult Result;
			Editor.AppendTriangles(&Source,Keep,Maps,Result,false);
		}
	};
}

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWarbirdDetailTest,"Slonk.Vessel.WarbirdDistance",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWarbirdDetailTest::RunTest(const FString&)
{
	auto* Hull=NewObject<UDynamicMesh>();
	TArray<FRunningLight> Lamps;
	TArray<FHullFloodlight> Floods;
	TArray<FIntPoint> Trim;
	SlonkDesign::BuildRomulan(EStarshipClass::Dderidex,66,135300.f,Hull,NewObject<UDynamicMesh>(),
		NewObject<UDynamicMesh>(),Lamps,Floods,&Trim);
	const auto& Source=Hull->GetMeshRef();
	const int32 Full=Source.TriangleCount();
	int32 Expected=Full;
	for (const auto& Range : Trim) { Expected-=Range.Y-Range.X; }
	FWarbirdDistanceMesh Filter(Trim);
	UE::Geometry::FDynamicMesh3 Reduced;
	Filter.ProcessMesh(Source,Reduced);
	TestEqual(TEXT("Source intact"),Source.TriangleCount(),Full);
	TestEqual(TEXT("Only fine sweeps removed"),Reduced.TriangleCount(),Expected);
	TestTrue(TEXT("At least a third fewer hull triangles"),Expected>0 && 3*Expected<2*Full);
	if (!TestTrue(TEXT("Retained material IDs"),Reduced.HasAttributes() && Reduced.Attributes()->HasMaterialID()))
	{
		return false;
	}
	int32 Slots=0;
	for (int32 ID : Reduced.TriangleIndicesItr())
	{
		const int32 Slot=Reduced.Attributes()->GetMaterialID()->GetValue(ID);
		if (Slot>=0 && Slot<5) { Slots|=1<<Slot; }
	}
	TestEqual(TEXT("All hull finishes still present"),Slots,31);
	return true;
}
#endif

void AProceduralStarship::UpdateWarbirdDetail()
{
	const APlayerController* PC=GetWorld()->GetFirstPlayerController();
	const APlayerCameraManager* Camera=PC ? PC->PlayerCameraManager.Get() : nullptr;
	if (!Camera || !Hull) { return; }
	// Use projected length so zoom restores detail. The gap prevents rapid
	// toggling at the boundary. Keep the complete mesh during visual transitions.
	const double Distance=FVector::Dist(Camera->GetCameraLocation(),GetActorLocation());
	const double ViewWidth=2.*Distance*FMath::Tan(FMath::DegreesToRadians(.5*Camera->GetFOVAngle()));
	const bool Far=ViewWidth*(bDistantWarbird?.25:.20)>SizeCm && !IsInWarp() && CloakPhase==0.f;
	if (Far==bDistantWarbird) { return; }
	bDistantWarbird=Far;
	if (Far) { Hull->SetRenderMeshPostProcessor(MakeUnique<FWarbirdDistanceMesh>(WarbirdTrim)); }
	else { Hull->SetRenderMeshPostProcessor(nullptr); }
	Hull->NotifyMeshUpdated();
}

FVector AProceduralStarship::CoreLocation() const
{
	const auto Built = GetBuiltClass();
	if (SlonkDesign::IsKlingon(Built)) { return FVector(-.26,0,.012)*SizeCm; }
	if (Built==EStarshipClass::Miranda) { return FVector(-.083,0.,-.009)*SizeCm; }
	if (Built==EStarshipClass::Excelsior) { return FVector(-.047,0.,ExplorerAxis)*SizeCm; }
	return FVector(-.05,0.,RefitAxis)*SizeCm;
}

void AProceduralStarship::FailContainment()
{
	if (IsDying() || Health<=0.f) { return; }
	bCoreFailure=true;
	if (!bHasHullHit) { LastHullHit=CoreLocation(); bHasHullHit=true; }
	Health=0.f;
	BeginDying();
}

bool AProceduralStarship::IsSeveredFace(int32 Face) const
{
	if (!DriveZones.IsValidIndex(LostDrive)) { return false; }
	for (const auto& Range : DriveZones[LostDrive].Structure)
	{
		if (Face>=Range.X && Face<Range.Y) { return true; }
	}
	return false;
}

void AProceduralStarship::ShedEngine()
{
	if (DriveZones.Num()!=2 || DriveZones[0].Structure.IsEmpty() || LostDrive!=INDEX_NONE) { return; }
	const int32 Side = LastHullHit.Y < 0. ? 0 : 1;
	if (!AHullDebris::Shed(this,Side)) { return; }
	LostDrive = Side;
	const auto& Engine = DriveZones[Side];
	Hull->SetRenderMeshPostProcessor(MakeUnique<FWarbirdDistanceMesh>(Engine.Structure));
	Hull->NotifyMeshUpdated();
	// The drive's glow, nav lights and local effects cannot remain in space.
	Glow->SetVisibility(false);
	GlowWarm->SetVisibility(false);
	RunningLights->SetLights({});
	RunningLights->SetFloodlights({});
	TInlineComponentArray<UHullScarComponent*> Marks(this);
	for (auto* Mark : Marks)
	{
		if (FMath::PointDistToSegment(Mark->GetRelativeLocation(),Engine.A,Engine.B)<1.3*Engine.Radius)
		{
			Mark->DestroyComponent();
		}
	}
	AExplosionEffect::SpawnExplosion(GetWorld(),GetActorTransform().TransformPosition(Engine.Root),SizeCm*.135f,.46f);
}

void AProceduralStarship::BuildMeshes(UDynamicMesh* HM, UDynamicMesh* GM, FRandomStream& Rng)
{
	if (bDistantWarbird) { Hull->SetRenderMeshPostProcessor(nullptr); bDistantWarbird=false; }
	WarbirdTrim.Reset();
	if (WarbirdFlares) { WarbirdFlares->DestroyComponent(); WarbirdFlares=nullptr; }
	// Everything in units of the ship length L, nose at +X, up +Z, origin at the ship's middle.
	const float L = SizeCm;
	DriveZones.Reset();
	FShipLayout Lay;
	FShipCtx C{ HM, GM, WarmMesh, Rng, L, Lay };
	const EStarshipClass BuiltClass = SlonkDesign::ResolveShip(ShipClass, Rng);
	for (auto* Part : {LaunchHull.Get(),LaunchGlow.Get(),LaunchWindows.Get()})
	{
		if (Part) { Part->DestroyComponent(); }
	}
	LaunchHull=nullptr;
	LaunchGlow=nullptr;
	LaunchWindows=nullptr;
	bPlayingSortie=false;
	SortiePhase=0.f;
	if (VulcanRotor) { VulcanRotor->DestroyComponent(); VulcanRotor=nullptr; }
	if (VulcanLiner) { VulcanLiner->DestroyComponent(); VulcanLiner=nullptr; }
	if (SlonkDesign::IsTellarite(BuiltClass))
	{
		WindowSaucerRadius=0.f;
		WindowHullMinX=L;
		WindowHullMaxX=-L;
		const float Steel=Rng.FRandRange(.31f,.39f);
		HullColor=FLinearColor(Steel*1.08f,Steel*1.045f,Steel*.98f);
		HullAccentColors={FLinearColor(.036f,.045f,.047f),FLinearColor(.144f,.181f,.206f),
			FLinearColor(.62f,.302f,.086f),FLinearColor(.69f,.65f,.52f)};
		HullMetallic=.46f;
		HullRoughness=.59f;
		GlowColor=FLinearColor(.098f,1.f,.32f);
		WarmGlowColor=FLinearColor(1.f,.36f,.102f);
		GlowIntensity=17.f;
		SlonkDesign::BuildTellarite(BuiltClass,Seed,L,HM,GM,WarmMesh,PendingLights);
		return;
	}
	if (SlonkDesign::IsVulcan(BuiltClass))
	{
		WindowSaucerRadius=0.f;
		WindowHullMinX=L;
		WindowHullMaxX=-L;
		HullColor=FLinearColor(Rng.FRandRange(.45f,.58f),.152f,.085f);
		HullAccentColors={FLinearColor(.055f,.027f,.028f),FLinearColor(.71f,.364f,.164f),
			FLinearColor(.255f,.063f,.035f),FLinearColor(.85f,.63f,.395f)};
		HullMetallic=.52f;
		HullRoughness=.38f;
		GlowColor=FLinearColor(.135f,.62f,1.f);
		WarmGlowColor=FLinearColor(1.f,.65f,.31f);
		GlowIntensity=14.f;
		const bool Cruiser=BuiltClass==EStarshipClass::VulcanCruiser;
		auto Scratch=[this]() { return NewObject<UDynamicMesh>(this,NAME_None,RF_Transient); };
		auto* Rotor=Cruiser?Scratch():nullptr;
		auto* Liner=Cruiser?Scratch():nullptr;
		SlonkDesign::BuildVulcan(BuiltClass,Seed,L,HM,GM,WarmMesh,PendingLights,Rotor,Liner);
		if (Cruiser)
		{
			auto MovingPart=[this](UDynamicMesh* Data,UDynamicMeshComponent* Parent,bool Solid)
			{
				auto* Part=NewObject<UDynamicMeshComponent>(this,NAME_None,RF_Transient);
				Part->SetupAttachment(Parent);
				Part->SetMobility(EComponentMobility::Movable);
				Part->SetCastShadow(false);
				Part->SetGenerateOverlapEvents(false);
				Part->SetCollisionEnabled(Solid?ECollisionEnabled::QueryOnly:ECollisionEnabled::NoCollision);
				if (Solid)
				{
					Part->SetCollisionObjectType(ECC_WorldDynamic);
					Part->SetCollisionResponseToAllChannels(ECR_Block);
					Part->EnableComplexAsSimpleCollision();
				}
				Part->SetVisibility(Parent->IsVisible());
				Part->RegisterComponent();
				Finish(Part,Data,Solid);
				return Part;
			};
			VulcanRotor=MovingPart(Rotor,Hull,true);
			VulcanLiner=MovingPart(Liner,Glow,false);
			SetVulcanDrivePhase(VulcanDrivePhase);
			auto *Body=Scratch(), *Drive=Scratch(), *Windows=Scratch();
			TArray<FRunningLight> UnusedNav;
			SlonkDesign::BuildVulcan(EStarshipClass::VulcanLaunch,Seed,L*SlonkDesign::VulcanLaunchScale,
				Body,Drive,Windows,UnusedNav);
			LaunchHull=MovingPart(Body,Hull,true);
			LaunchGlow=MovingPart(Drive,Glow,false);
			LaunchWindows=MovingPart(Windows,GlowWarm,false);
			ApplySortiePose();
		}
		return;
	}
	if (SlonkDesign::IsAndorian(BuiltClass))
	{
		WindowSaucerRadius=0.f;
		WindowHullMinX=L;
		WindowHullMaxX=-L;
		const float Tint=Rng.FRandRange(.87f,1.1f);
		const FLinearColor Paints[]={FLinearColor(.135f,.245f,.415f),FLinearColor(.22f,.34f,.44f),
			FLinearColor(.12f,.28f,.38f)};
		HullColor=Paints[uint32(Seed)%3]*Tint;
		HullColor.A=1.f;
		HullAccentColors={FLinearColor(.024f,.052f,.094f),FLinearColor(.35f,.54f,.66f),
			FLinearColor(.095f,.142f,.205f),FLinearColor(.73f,.81f,.83f)};
		HullMetallic=.62f;
		HullRoughness=.355f;
		GlowColor=FLinearColor(.058f,.61f,1.f);
		WarmGlowColor=FLinearColor(.69f,.89f,1.f);
		GlowIntensity=20.f;
		SlonkDesign::BuildAndorian(BuiltClass,Seed,L,HM,GM,WarmMesh,PendingLights);
		return;
	}
	if (SlonkDesign::IsOrion(BuiltClass))
	{
		const bool Cargo = BuiltClass==EStarshipClass::OrionMerchant;
		const bool Scout = BuiltClass==EStarshipClass::OrionInterceptor;
		WindowSaucerRadius=0.f;
		WindowHullMinX=L;
		WindowHullMaxX=-L;
		const float Patina=Rng.FRandRange(.86f,1.14f);
		HullColor=Cargo ? FLinearColor(.31f,.345f*Patina,.239f) :
			Scout ? FLinearColor(.105f,.365f*Patina,.297f) : FLinearColor(.112f,.258f*Patina,.178f);
		HullAccentColors={FLinearColor(.038f,.047f,.051f),FLinearColor(.185f,.222f,.207f),
			FLinearColor(.535f,.261f,.09f),FLinearColor(.53f,.495f,.356f)};
		if (Scout) { HullAccentColors[3]=FLinearColor(.045f,.23f,.32f); }
		HullMetallic=.54f;
		HullRoughness=Cargo?.52f:.39f;
		GlowColor=FLinearColor(.47f,.22f,1.f);
		WarmGlowColor=FLinearColor(.86f,.49f,.135f);
		GlowIntensity=22.f;
		SlonkDesign::BuildOrion(BuiltClass,Seed,L,HM,GM,WarmMesh,PendingLights,PendingFloods);
		return;
	}
	if (SlonkDesign::IsRomulan(BuiltClass))
	{
		const bool Classic=BuiltClass==EStarshipClass::RomulanBirdOfPrey;
		const bool Warbird=SlonkDesign::IsWarbird(BuiltClass);
		WindowSaucerRadius=0.f;
		WindowHullMinX=L;
		WindowHullMaxX=-L;
		HullColor=Classic ? FLinearColor(.56f,.58f,.605f) :
			BuiltClass==EStarshipClass::RomulanScout ? FLinearColor(.175f,.395f,.338f) :
			BuiltClass==EStarshipClass::RomulanEscort ? FLinearColor(.095f,.245f,.205f) :
			BuiltClass==EStarshipClass::RomulanHeavyWarbird ? FLinearColor(.13f,.297f,.148f) :
			Warbird ? FLinearColor(.086f,.285f,.192f) : FLinearColor(.158f,.302f,.245f);
		HullAccentColors={FLinearColor(.021f,.042f,.047f),
			Classic ? FLinearColor(.24f,.28f,.29f) : FLinearColor(.035f,.138f,.117f),
			Classic ? FLinearColor(.58f,.105f,.032f) : FLinearColor(.193f,.385f,.226f),
			Classic ? FLinearColor(1.f,.759f,.396f) : FLinearColor(.375f,.278f,.105f)};
		if (Classic) { HullAccentColors.Add(FLinearColor(.501f,.522f,.548f)); }
		HullMetallic=Classic?.59f:.45f;
		HullRoughness=Classic?.32f:.395f;
		GlowColor=Classic ? FLinearColor(.05f,.26f,1.f) : FLinearColor(.048f,1.f,.415f);
		WarmGlowColor=FLinearColor(1.f,.73f,.39f);
		GlowIntensity=Classic?3.f:28.f;
		if (BuiltClass==EStarshipClass::Dderidex)
		{
			GlowColor=FLinearColor(.13f,1.f,.035f);
			GlowIntensity=44.f;
			WarmGlowColor=FLinearColor(1.f,.88f,.59f);
		}
		else if (BuiltClass==EStarshipClass::RomulanHeavyWarbird)
		{
			HullAccentColors[1]=FLinearColor(.055f,.132f,.087f);
			HullAccentColors[2]=FLinearColor(.22f,.36f,.15f);
			HullAccentColors[3]=FLinearColor(.71f,.44f,.108f);
			GlowColor=FLinearColor(.20f,1.f,.062f);
			GlowIntensity=38.f;
		}
		SlonkDesign::BuildRomulan(BuiltClass,Seed,L,HM,GM,WarmMesh,PendingLights,PendingFloods,&WarbirdTrim);
		return;
	}
	if (SlonkDesign::IsKlingon(BuiltClass))
	{
		const bool Refit = SlonkDesign::IsKtinga(BuiltClass);
		const bool Flagship = BuiltClass == EStarshipClass::KtingaFlagship;
		const bool Brass = Flagship || (Refit && uint32(Seed)%3 == 0);
		WindowSaucerRadius = 0.f;
		WindowHullMinX = L;
		WindowHullMaxX = -L;
		// A separate stable paint seed keeps weathering independent of geometry.
		const float Patina=.92f+.16f*float(GetTypeHash(uint32(Seed)*2654435761u)%101u)/100.f;
		HullColor = Refit ? FLinearColor(.139f*Patina,.231f,.166f*Patina) : FLinearColor(.41f,.46f,.474f);
		HullAccentColors = { FLinearColor(.036f,.049f,.049f),
			Refit ? FLinearColor(.079f,.157f,.114f) : FLinearColor(.322f,.37f,.383f),
			Brass ? FLinearColor(.53f,.29f,.089f) : FLinearColor(.34f,.047f,.024f),
			Refit ? FLinearColor(.27f,.31f,.195f) : FLinearColor(.39f,.45f,.44f) };
		if (Flagship)
		{
			HullColor = FLinearColor(.268f,.263f,.212f);
			HullAccentColors[1] = FLinearColor(.103f,.088f,.072f);
			HullAccentColors[2] = FLinearColor(.62f,.327f,.119f);
			HullAccentColors[3] = FLinearColor(.565f,.527f,.428f);
			HullAccentColors.Add(FLinearColor(.365f,.043f,.025f));
		}
		HullMetallic = Refit ? .52f : .29f;
		HullRoughness = Refit ? .46f : .53f;
		GlowIntensity = Refit ? 26.f : 2.5f;
		GlowColor = Refit ? FLinearColor(1.f,.045f,.013f) : FLinearColor(.27f,.33f,.36f);
		WarmGlowColor = Flagship ? FLinearColor(.91f,.62f,.30f) : FLinearColor(.93f,.38f,.115f);
		SlonkDesign::BuildKlingon(BuiltClass,Seed,L,HM,GM,WarmMesh,PendingLights,PendingFloods,this);
		return;
	}
	if (BuiltClass==EStarshipClass::Visitor && CivilizationSeed!=0)
	{
		WindowGlow=0.f;
		GlowIntensity=14.f;
		SlonkCulture::Build(*this,false,HM,GM,WarmMesh);
		return;
	}
	if (BuiltClass == EStarshipClass::Freighter || BuiltClass == EStarshipClass::Visitor)
	{
		// Both have explicit ports. Never project a saucer window pattern onto their cargo or sails.
		WindowSaucerRadius = 0.f;
		WindowHullMinX = L;
		WindowHullMaxX = -L;
		SlonkDesign::BuildEncounter(BuiltClass, SlonkDesign::Layout(BuiltClass, Seed), L, HM, GM, WarmMesh, PendingLights);
		return;
	}
	HullAccentColors={FLinearColor(.043f,.061f,.081f),FLinearColor(.30f,.355f,.407f),FLinearColor(.38f,.041f,.029f)};
	C.Name=VesselName;
	if (!C.Name.IsEmpty() && GetGameInstance())
	{
		if (auto* Fleet=GetGameInstance()->GetSubsystem<UFleetSubsystem>())
		{
			C.RegistryNumber=Fleet->ReserveHull(C.Name);
		}
	}
	BuildFamily(C,BuiltClass);
	for (int32 i=0; i<Lay.NacCount; ++i)
	{
		const FVector A = Lay.NacStart[i];
		DriveZones.Add({A, A + FVector(Lay.NacLen,0,0), 1.55 * FMath::Max(Lay.NacH,Lay.NacW),MoveTemp(Lay.DriveFaces[i]),Lay.PylonRoot[i]});
	}
	// Window zones for the hull material: the saucer rim and the engineering hull's flanks (the Miranda's slab sides).
	WindowSaucerCenter = Lay.SaucerC;
	WindowSaucerRadius = Lay.SaucerR * (1.f + Lay.SaucerStretch) * 0.5f;
	WindowSaucerThickness = Lay.RimHalf;
	if (Lay.bHull)
	{
		WindowHullMaxY = Lay.HullR * 1.05f;
		WindowHullMaxZ = Lay.HullStart.Z + Lay.HullR * 0.9f;
		WindowHullMinZ = Lay.HullStart.Z - Lay.HullR * 0.9f;
		WindowHullMinX = Lay.HullStart.X;
		WindowHullMaxX = Lay.HullStart.X + Lay.HullLen * 0.8f;
	}
	else
	{
		WindowHullMaxY = L * 0.215f;
		WindowHullMaxZ = Lay.RimHalf * 0.6f;
		WindowHullMinZ = -Lay.RimHalf * 0.6f;
		WindowHullMinX = -L * 0.5f;
		WindowHullMaxX = L * 0.05f;
	}
	WindowPitch = L * 0.018f;
	WindowDeck = 305.f; // Same ship-space datum and spacing as the exposed decks.
	ShipLights(C, PendingLights, PendingFloods);
}

static void CruiserFinish(UMaterialInstanceDynamic* Mat, EStarshipClass Kind, float Length, int32 Seed, int32 Slot)
{
	if (!Mat || Slot<0 || Slot>5) { return; }
	const bool Flagship=Kind==EStarshipClass::KtingaFlagship;
	const bool Classic=Kind==EStarshipClass::D7;
	// Painted shell, recess, secondary armor, insignia, alloy and lacquer.
	static constexpr float Metal[]={.42f,.10f,.49f,.68f,.54f,.27f};
	static constexpr float Rough[]={.51f,.77f,.44f,.29f,.38f,.35f};
	const bool Armor=Slot==0 || Slot==2;
	const float Wear=Classic?.13f:Flagship?.58f:1.f;
	Mat->SetScalarParameterValue(TEXT("WindowGlow"),0.f);
	Mat->SetScalarParameterValue(TEXT("Metallic"),Classic && Armor?.21f:Metal[Slot]);
	Mat->SetScalarParameterValue(TEXT("Roughness"),Classic && Armor?.54f:Rough[Slot]);
	Mat->SetScalarParameterValue(TEXT("PlateStrength"),Armor?Wear:Slot==4?.23f:0.f);
	Mat->SetScalarParameterValue(TEXT("PlateRadius"),.245f*Length);
	Mat->SetScalarParameterValue(TEXT("PlateStyle"),Flagship?4.f:3.f);
	Mat->SetScalarParameterValue(TEXT("PlateRadial"),0.f);
	Mat->SetScalarParameterValue(TEXT("PlateShear"),.28f);
	Mat->SetScalarParameterValue(TEXT("PlateCourses"),Classic?7.f:Flagship?14.f:11.f);
	Mat->SetScalarParameterValue(TEXT("PlateSeed"),float(uint32(Seed)%1024));
	Mat->SetScalarParameterValue(TEXT("PlateContrast"),Classic?.085f:.245f);
	Mat->SetScalarParameterValue(TEXT("PlateGloss"),Classic?.06f:.16f);
	Mat->SetVectorParameterValue(TEXT("PlateTint"),Flagship?FLinearColor(1.46f,1.07f,.62f):FLinearColor(1.23f,1.16f,.68f));
}

void SlonkDesign::TellariteFinish(UMaterialInstanceDynamic* Mat,float Length,int32 Seed,int Slot)
{
	if (!Mat) { return; }
	Mat->SetScalarParameterValue(TEXT("WindowGlow"),0.f);
	// Satin armor, recessed gaskets, worn frames, bronze and ceramic.
	static constexpr float Metal[]={.48f,.11f,.62f,.72f,.16f};
	static constexpr float Rough[]={.425f,.73f,.54f,.32f,.48f};
	if (Slot<0 || Slot>=UE_ARRAY_COUNT(Metal)) { return; }
	Mat->SetScalarParameterValue(TEXT("Metallic"),Metal[Slot]);
	Mat->SetScalarParameterValue(TEXT("Roughness"),Rough[Slot]);
	Mat->SetScalarParameterValue(TEXT("PlateStyle"),Slot==2?3.f:1.f);
	Mat->SetScalarParameterValue(TEXT("PlateStrength"),Slot==0?.86f:Slot==2?.72f:Slot==4?.35f:0.f);
	Mat->SetScalarParameterValue(TEXT("PlateRadius"),Length*.235f);
	Mat->SetScalarParameterValue(TEXT("PlateRadial"),0.f);
	Mat->SetScalarParameterValue(TEXT("PlateShear"),.105f);
	Mat->SetScalarParameterValue(TEXT("PlateCourses"),FMath::Clamp(Length/1120.f,12.f,25.f));
	Mat->SetScalarParameterValue(TEXT("PlateSeed"),float(uint32(Seed)%1024));
	Mat->SetScalarParameterValue(TEXT("PlateContrast"),.185f);
	Mat->SetScalarParameterValue(TEXT("PlateGloss"),.165f);
	Mat->SetVectorParameterValue(TEXT("PlateTint"),FLinearColor(1.14f,1.025f,.825f));
}

void SlonkDesign::VulcanFinish(UMaterialInstanceDynamic* Mat,float Length,int32 Seed,int Slot)
{
	if (!Mat) { return; }
	Mat->SetScalarParameterValue(TEXT("WindowGlow"),0.f);
	Mat->SetScalarParameterValue(TEXT("Roughness"),Slot==2?.29f:Slot==3?.51f:.385f);
	Mat->SetScalarParameterValue(TEXT("PlateStyle"),3.f);
	Mat->SetScalarParameterValue(TEXT("PlateStrength"),Slot==1 || Slot==4 ? 0.f : .76f);
	Mat->SetScalarParameterValue(TEXT("PlateRadius"),Length*.24f);
	Mat->SetScalarParameterValue(TEXT("PlateRadial"),0.f);
	Mat->SetScalarParameterValue(TEXT("PlateShear"),-.19f);
	Mat->SetScalarParameterValue(TEXT("PlateCourses"),18.f);
	Mat->SetScalarParameterValue(TEXT("PlateSeed"),float(uint32(Seed)%1024));
	Mat->SetScalarParameterValue(TEXT("PlateContrast"),.32f);
	Mat->SetScalarParameterValue(TEXT("PlateGloss"),.28f);
	Mat->SetVectorParameterValue(TEXT("PlateTint"),FLinearColor(1.25f,.82f,.55f));
}

void SlonkDesign::AndorianFinish(UMaterialInstanceDynamic* Mat,float Length,int32 Seed,int Slot)
{
	if (!Mat) { return; }
	Mat->SetScalarParameterValue(TEXT("WindowGlow"),0.f);
	Mat->SetScalarParameterValue(TEXT("PlateStyle"),3.f);
	const float Wear=.76f+.23f*FRandomStream(Seed).FRand();
	const float Finish[]={.425f,.58f,.27f,.53f,.315f};
	Mat->SetScalarParameterValue(TEXT("Roughness"),Finish[Slot]);
	Mat->SetScalarParameterValue(TEXT("PlateStrength"),Slot==1 || Slot==4 ? 0.f : Slot==2 ? .48f : Wear);
	Mat->SetScalarParameterValue(TEXT("PlateRadius"),Length*.22f);
	Mat->SetScalarParameterValue(TEXT("PlateRadial"),0.f);
	Mat->SetScalarParameterValue(TEXT("PlateShear"),.22f);
	Mat->SetScalarParameterValue(TEXT("PlateCourses"),18.f);
	Mat->SetScalarParameterValue(TEXT("PlateSeed"),float(uint32(Seed)%1024));
	Mat->SetScalarParameterValue(TEXT("PlateContrast"),.315f);
	Mat->SetScalarParameterValue(TEXT("PlateGloss"),.26f);
	Mat->SetVectorParameterValue(TEXT("PlateTint"),FLinearColor(.61f,.87f,1.16f));
}

static void OrionFinish(UMaterialInstanceDynamic* Mat,EStarshipClass Class,float Length,int32 Seed,int Slot)
{
	if (!Mat) { return; }
	Mat->SetScalarParameterValue(TEXT("WindowGlow"),0.f);
	if (Class==EStarshipClass::OrionInterceptor && Slot==4)
	{
		Mat->SetScalarParameterValue(TEXT("PlateStrength"),0.f);
		Mat->SetScalarParameterValue(TEXT("Roughness"),.105f);
		Mat->SetScalarParameterValue(TEXT("Metallic"),.27f);
		Mat->SetScalarParameterValue(TEXT("Specular"),.85f);
		return;
	}
	Mat->SetScalarParameterValue(TEXT("PlateStyle"),3.f);
	Mat->SetScalarParameterValue(TEXT("PlateStrength"),Slot==1 || Slot==3 ? 0.f : .91f);
	Mat->SetScalarParameterValue(TEXT("PlateRadius"),.27f*Length);
	Mat->SetScalarParameterValue(TEXT("PlateRadial"),0.f);
	Mat->SetScalarParameterValue(TEXT("PlateShear"),-.08f);
	Mat->SetScalarParameterValue(TEXT("PlateCourses"),Class==EStarshipClass::OrionInterceptor?6.f:14.f);
	Mat->SetScalarParameterValue(TEXT("PlateSeed"),float(uint32(Seed)%1024));
	Mat->SetScalarParameterValue(TEXT("PlateContrast"),.29f);
	Mat->SetScalarParameterValue(TEXT("PlateGloss"),.19f);
	Mat->SetVectorParameterValue(TEXT("PlateTint"),FLinearColor(1.27f,1.04f,.61f));
}

static void RomulanFinish(UMaterialInstanceDynamic* Mat, EStarshipClass Class, float Length, int32 Seed, int Slot)
{
	if (!Mat) { return; }
	Mat->SetScalarParameterValue(TEXT("WindowGlow"),0.f);
	Mat->SetScalarParameterValue(TEXT("PlateStrength"),Slot==1 || Slot==4 ? 0.f :
		Class==EStarshipClass::RomulanBirdOfPrey ? .14f : .77f);
	const bool Warbird=SlonkDesign::IsWarbird(Class);
	const bool Detailed=Warbird || Class==EStarshipClass::RomulanScout || Class==EStarshipClass::RomulanEscort;
	Mat->SetScalarParameterValue(TEXT("PlateStyle"),Detailed?4.f:2.f);
	if (Detailed)
	{
		Mat->SetScalarParameterValue(TEXT("PlateContrast"),.275f);
		Mat->SetScalarParameterValue(TEXT("PlatePearl"),.095f);
	}
	Mat->SetScalarParameterValue(TEXT("PlateRadial"),0.f);
	Mat->SetScalarParameterValue(TEXT("PlateRadius"),.32f*Length);
	Mat->SetScalarParameterValue(TEXT("PlateShear"),-.16f);
	Mat->SetScalarParameterValue(TEXT("PlateCourses"),Warbird ? 27.f : Class==EStarshipClass::RomulanEscort ? 16.f : 10.f);
	Mat->SetScalarParameterValue(TEXT("PlateSeed"),float(uint32(Seed)%1024));
	Mat->SetScalarParameterValue(TEXT("PlateGloss"),.16f);
	Mat->SetVectorParameterValue(TEXT("PlateTint"),FLinearColor(.55f,1.25f,1.09f));
}

void AProceduralStarship::OnMeshesBuilt()
{
	ResetCloak();
	const EStarshipClass Built=GetBuiltClass();
	if (SlonkDesign::IsTellarite(Built))
	{
		SlonkDesign::TellariteFinish(HullMID,SizeCm,Seed,0);
		for (int I=0; I<AccentMIDs.Num(); ++I) { SlonkDesign::TellariteFinish(AccentMIDs[I],SizeCm,Seed,I+1); }
	}
	if (SlonkDesign::IsVulcan(Built))
	{
		SlonkDesign::VulcanFinish(HullMID,SizeCm,Seed,0);
		if (VulcanRotor && VulcanLiner)
		{
			TArray<UMaterialInterface*> Materials={HullMID.Get()};
			for (auto& Mat : AccentMIDs) { Materials.Add(Mat.Get()); }
			VulcanRotor->ConfigureMaterialSet(Materials);
			VulcanLiner->ConfigureMaterialSet({GlowMID.Get()});
			LaunchHull->ConfigureMaterialSet(Materials);
			LaunchGlow->ConfigureMaterialSet({GlowMID.Get()});
			LaunchWindows->ConfigureMaterialSet({WarmMID.Get()});
		}
		for (int I=0; I<AccentMIDs.Num(); ++I) { SlonkDesign::VulcanFinish(AccentMIDs[I],SizeCm,Seed,I+1); }
	}
	if (SlonkDesign::IsAndorian(Built))
	{
		SlonkDesign::AndorianFinish(HullMID,SizeCm,Seed,0);
		for (int I=0; I<AccentMIDs.Num(); ++I) { SlonkDesign::AndorianFinish(AccentMIDs[I],SizeCm,Seed,I+1); }
	}
	if (SlonkDesign::IsOrion(Built))
	{
		OrionFinish(HullMID,Built,SizeCm,Seed,0);
		for (int I=0; I<AccentMIDs.Num(); ++I) { OrionFinish(AccentMIDs[I],Built,SizeCm,Seed,I+1); }
	}
	if (SlonkDesign::IsRomulan(Built))
	{
		if (Built==EStarshipClass::Dderidex && PendingLights.Num()==2)
		{
			// The existing radial flare material fades to zero at the limb.
			// Both apertures share the seeded engine centerline of the marker.
			auto* Sphere=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere"));
			auto* Flare=LoadObject<UMaterialInterface>(nullptr,SlonkMaterials::ThrusterFlarePath);
			if (Sphere && Flare)
			{
				auto* Halo=NewObject<UInstancedStaticMeshComponent>(this);
				WarbirdFlares=Halo;
				Halo->SetupAttachment(Glow);
				Halo->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				Halo->SetGenerateOverlapEvents(false);
				Halo->SetCastShadow(false);
				Halo->SetStaticMesh(Sphere);
				auto* Tint=UMaterialInstanceDynamic::Create(Flare,this);
				Tint->SetVectorParameterValue(TEXT("Color"),FLinearColor(.03f,5.f,.02f));
				Tint->SetScalarParameterValue(TEXT("Intensity"),1.65f);
				Halo->SetMaterial(0,Tint);
				Halo->SetVisibility(Glow->IsVisible());
				Halo->RegisterComponent();
				for (const auto& Marker : PendingLights)
				{
					const double Y=Marker.LocalPosition.Y-FMath::Sign(Marker.LocalPosition.Y)*.016*.84*SizeCm;
					for (double X : {-.331,.047})
					{
						const FVector Center((.159+.91*X)*SizeCm,Y,0.);
						Halo->AddInstance(FTransform(FQuat::Identity,Center,FVector(SizeCm*.00054)));
					}
				}
			}
		}
		RomulanFinish(HullMID,Built,SizeCm,Seed,0);
		for (int I=0; I<AccentMIDs.Num(); ++I) { RomulanFinish(AccentMIDs[I],Built,SizeCm,Seed,I+1); }
	}
	if (SlonkDesign::IsKlingon(Built))
	{
		CruiserFinish(HullMID,Built,SizeCm,Seed,0);
		if (GlowMID)
		{
			const bool Ceremonial=Built==EStarshipClass::KtingaFlagship;
			auto* Drive=UMaterialInstanceDynamic::Create(GlowMID->Parent,this);
			Drive->SetVectorParameterValue(TEXT("GlowColor"),Ceremonial?
				FLinearColor(.018f,.84f,.91f):FLinearColor(.09f,.19f,.18f));
			Drive->SetScalarParameterValue(TEXT("Intensity"),Ceremonial?32.f:Built==EStarshipClass::D7?.65f:1.25f);
			Glow->ConfigureMaterialSet({GlowMID.Get(),Drive});
		}
		for (int I=0; I<AccentMIDs.Num(); ++I)
		{
			CruiserFinish(AccentMIDs[I],Built,SizeCm,Seed,I+1);
		}
	}
	if (SlonkDesign::IsFleetClass(Built))
	{
		if (HullMID)
		{
			ShipFinish(HullMID,0);
			PlatingFrame(HullMID,WindowSaucerCenter,WindowSaucerRadius,Seed,Built);
		}
		for (int I=0; I<AccentMIDs.Num() && I<3; ++I)
		{
			if (AccentMIDs[I]) { ShipFinish(AccentMIDs[I],I+1); }
		}
		if (GlowMID)
		{
			Glow->ConfigureMaterialSet(DriveMaterials(this,GlowMID,SizeCm,Built));
		}
	}
	// Copies of the hull for the relativistic warp view, each with its own material instance so it can be tinted.
	UMaterialInterface* HullMat = SlonkMaterials::LoadOrFallback(HullMaterial, TEXT("Hull"), true);
	UMaterialInterface* GlowMat = SlonkMaterials::LoadOrFallback(GlowMaterial, TEXT("Glow"), false);
	const bool NativeVisitor=Built==EStarshipClass::Visitor && CivilizationSeed!=0;
	if (NativeVisitor || SlonkDesign::UsesPlating(Built)) { HullMat=PlatedParent(HullMat); }
	EchoHullMIDs.SetNum(EchoHulls.Num());
	EchoGlowMIDs.SetNum(EchoGlows.Num());
	for (int32 i = 0; i < EchoHulls.Num(); ++i)
	{
		if (!EchoHulls[i] || !EchoGlows[i] || !Hull || !Glow)
		{
			continue;
		}
		EchoHulls[i]->GetDynamicMesh()->SetMesh(Hull->GetDynamicMesh()->GetMeshRef());
		EchoGlows[i]->GetDynamicMesh()->SetMesh(Glow->GetDynamicMesh()->GetMeshRef());
		// Warp afterimages are static snapshots in the deployed pose.
		if (VulcanRotor && VulcanLiner)
		{
			auto Append=[](UDynamicMeshComponent* Dest,UDynamicMeshComponent* Source)
			{
				UE::Geometry::FDynamicMeshEditor Editor(&Dest->GetDynamicMesh()->GetMeshRef());
				UE::Geometry::FMeshIndexMappings Maps;
				Editor.AppendMesh(&Source->GetDynamicMesh()->GetMeshRef(),Maps);
			};
			Append(EchoHulls[i],VulcanRotor);
			Append(EchoGlows[i],VulcanLiner);
		}
		EchoHulls[i]->NotifyMeshUpdated();
		EchoGlows[i]->NotifyMeshUpdated();
		if (HullMat && !EchoHullMIDs[i])
		{
			EchoHullMIDs[i] = UMaterialInstanceDynamic::Create(HullMat, this);
		}
		if (GlowMat && !EchoGlowMIDs[i])
		{
			EchoGlowMIDs[i] = UMaterialInstanceDynamic::Create(GlowMat, this);
		}
		if (EchoHullMIDs[i])
		{
			EchoHullMIDs[i]->SetVectorParameterValue(TEXT("HullColor"), HullColor);
			EchoHullMIDs[i]->SetScalarParameterValue(TEXT("PanelScale"), 400.f / FMath::Max(SizeCm, 1.f));
			EchoHullMIDs[i]->SetScalarParameterValue(TEXT("Roughness"), HullRoughness);
			EchoHullMIDs[i]->SetScalarParameterValue(TEXT("Metallic"), HullMetallic);
			EchoHullMIDs[i]->SetScalarParameterValue(TEXT("Specular"), HullSpecular);
			ApplyWindowParams(EchoHullMIDs[i]);
			if (NativeVisitor) { CultureFinish(EchoHullMIDs[i],CivilizationSeed,SizeCm,false,0); }
			if (SlonkDesign::IsTellarite(Built)) { SlonkDesign::TellariteFinish(EchoHullMIDs[i],SizeCm,Seed,0); }
			if (SlonkDesign::IsVulcan(Built)) { SlonkDesign::VulcanFinish(EchoHullMIDs[i],SizeCm,Seed,0); }
			if (SlonkDesign::IsAndorian(Built)) { SlonkDesign::AndorianFinish(EchoHullMIDs[i],SizeCm,Seed,0); }
			if (SlonkDesign::IsOrion(Built)) { OrionFinish(EchoHullMIDs[i],Built,SizeCm,Seed,0); }
			if (SlonkDesign::IsRomulan(Built)) { RomulanFinish(EchoHullMIDs[i],Built,SizeCm,Seed,0); }
			if (SlonkDesign::IsKlingon(Built))
			{
				CruiserFinish(EchoHullMIDs[i],Built,SizeCm,Seed,0);
			}
			if (SlonkDesign::IsFleetClass(Built))
			{
				ShipFinish(EchoHullMIDs[i],0);
				PlatingFrame(EchoHullMIDs[i],WindowSaucerCenter,WindowSaucerRadius,Seed,Built);
			}
			TArray<UMaterialInterface*> Materials={EchoHullMIDs[i].Get()};
			for (const auto& Accent : AccentMIDs) { Materials.Add(Accent.Get()); }
			EchoHulls[i]->ConfigureMaterialSet(Materials);
		}
		if (EchoGlowMIDs[i])
		{
			EchoGlowMIDs[i]->SetVectorParameterValue(TEXT("GlowColor"), GlowColor);
			EchoGlowMIDs[i]->SetScalarParameterValue(TEXT("Intensity"), GlowIntensity);
			TArray<UMaterialInterface*> GlowSet={EchoGlowMIDs[i].Get()};
			for (int J=1; J<Glow->GetNumMaterials(); ++J) { GlowSet.Add(Glow->GetMaterial(J)); }
			EchoGlows[i]->ConfigureMaterialSet(GlowSet);
		}
		EchoHulls[i]->SetVisibility(false);
		EchoGlows[i]->SetVisibility(false);
	}
	// (One that has been under her cloak since before she had a hull to put it on has it on now.)
	if (bCloakedUnbuilt) { bCloakedUnbuilt = false; BeginCloaked(); }
}

void AProceduralStarship::PickWaypoint()
{
	const FVector Dir = NavRng.GetUnitVector();
	WaypointUniverse = HomeUniverse + FVector(Dir.X, Dir.Y, Dir.Z * 0.25f) * PatrolRadiusCm * NavRng.FRandRange(0.4f, 1.f);
	bHasWaypoint = true;
}

void AProceduralStarship::BeginPlay()
{
	Super::BeginPlay();
	if (MaxHealth == GetDefault<AProceduralStarship>()->MaxHealth) { FitOut(); }
	// Traffic spawns ships deferred, so HomeLocation is already set here: convert it to universe space in the
	// frame it was given, before a floating-origin rebase can move the world frame under it.
	EnsureHome();
}

void AProceduralStarship::EnsureHome()
{
	if (bHomeSet)
	{
		return;
	}
	if (HomeLocation.IsNearlyZero())
	{
		HomeLocation = GetActorLocation();
	}
	HomeUniverse = ToUniverse(HomeLocation);
	NavRng.Initialize(Seed * 31 + 7);
	WarpTimer = NavRng.FRandRange(WarpIntervalMin, WarpIntervalMax);
	bHomeSet = true;
}

void AProceduralStarship::ApplySortiePose()
{
	const FTransform Pose=SlonkDesign::VulcanLaunchPose(SizeCm,SortiePhase);
	for (auto* Part : {LaunchHull.Get(),LaunchGlow.Get(),LaunchWindows.Get()})
	{
		if (Part) { Part->SetRelativeTransform(Pose); }
	}
}

bool AProceduralStarship::StartVulcanSortie()
{
	if (!LaunchHull || bPlayingSortie || VulcanDrivePhase>0.f || (SortiePhase>0.f && SortiePhase<1.f)) { return false; }
	SortiePhase=0.f;
	bStowVulcanDrive=false;
	bPlayingSortie=true;
	return true;
}

void AProceduralStarship::SetVulcanSortiePhase(float Phase)
{
	if (!LaunchHull) { return; }
	bPlayingSortie=false;
	SortiePhase=FMath::Clamp(Phase,0.f,1.f);
	SetVulcanDrivePhase(SlonkDesign::VulcanCycleFold(SortiePhase));
	ApplySortiePose();
}

void AProceduralStarship::SetVulcanDrivePhase(float Phase)
{
	VulcanDrivePhase=FMath::Clamp(Phase,0.f,1.f);
	const FTransform Pose=SlonkDesign::VulcanDrivePose(SizeCm,VulcanDrivePhase);
	if (VulcanRotor) { VulcanRotor->SetRelativeTransform(Pose); }
	if (VulcanLiner) { VulcanLiner->SetRelativeTransform(Pose); }
}

void AProceduralStarship::FitOut()
{
	const SlonkMind::FNature N = SlonkMind::NatureOf(GetBuiltClass(), Seed);
	MaxHealth = Health = N.Hull; MaxShields = Shields = N.Shields;
}

void AProceduralStarship::OnStruck(float Applied, AActor* By) { if (Conduct) { Conduct->Struck(Applied / FMath::Max(MaxHealth + MaxShields, 1.f), By); } }

bool AProceduralStarship::HasYielded() const { return Conduct && Conduct->IsEngaged() && Conduct->GetMind().GetMood() == SlonkMind::EMood::Yielded; }
bool AProceduralStarship::HadStruck() const { return HasYielded() || (Conduct && Conduct->IsEngaged() && (Conduct->GetMind().WasBetrayed() || Conduct->GetMind().WasSpared())); }

void AProceduralStarship::SetVelocityOf(const FVector& V)
{
	Velocity = WreckVelocity = V;
	if (Root) { Root->ComponentVelocity = V; }
	if (Hull) { Hull->ComponentVelocity = V; }
}

void AProceduralStarship::GoFrom(const FVector& Way)
{
	if (bCanWarp && !IsCloakActive() && WarpToRandomStation()) { return; }
	// (Five times as far as the Earth is from the Sun.)
	const FVector Here = GetActorLocation(), Off = Way.GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
	// Not through a world that lies that way: a little to one side of it, then.
	auto Clear = [&](const FVector& Dir)
	{
		for (TActorIterator<APlanetBody> It(GetWorld()); It; ++It)
		{
			const FVector To = It->GetActorLocation() - Here; const double Along = FVector::DotProduct(To, Dir);
			if (Along > 0.0 && (To - Dir * Along).Size() < It->GetRadiusCm() * 1.1) { return false; }
		}
		return true;
	};
	FVector Dir = Off, Side, Up; Off.FindBestAxisVectors(Side, Up);
	for (int32 i = 1; i < 24 && !Clear(Dir); ++i) { const double A = i * 2.4, Lean = i * 0.12; Dir = (Off + (Side * FMath::Cos(A) + Up * FMath::Sin(A)) * Lean).GetSafeNormal(); }
	WarpTo(Here + Dir * 7.5e13);
}

void AProceduralStarship::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	// (With nobody aboard there is no power, and no shields.)
	if (Aboard == 0) { Shields = 0.f; bShieldsUp = false; }
	if (!WarbirdTrim.IsEmpty() && !bDying) { UpdateWarbirdDetail(); }
	const float TargetPhase=bStowVulcanDrive?1.f:0.f;
	if (bPlayingSortie)
	{
		SortiePhase=FMath::Min(1.f,SortiePhase+DeltaTime/FMath::Max(1.f,VulcanSortieSeconds));
		SetVulcanDrivePhase(SlonkDesign::VulcanCycleFold(SortiePhase));
		ApplySortiePose();
		if (SortiePhase>=1.f) { bPlayingSortie=false; }
	}
	else if (VulcanRotor && (SortiePhase<=0.f || SortiePhase>=1.f) && VulcanDrivePhase!=TargetPhase)
	{
		SetVulcanDrivePhase(FMath::FInterpConstantTo(VulcanDrivePhase,TargetPhase,DeltaTime,
			1.f/FMath::Max(.1f,VulcanDriveSeconds)));
	}
	EnsureHome();
	if (bDying)
	{
		if (Conduct) { Conduct->StopBeam(); }
		ResetCloak();
		return;
	}
	// (Her captain has the say of her cloak while there is anything to settle.)
	const bool bCaptain = Conduct && Conduct->IsEngaged();
	if (!bCaptain && (bEvading || (bAutoEvade && SlonkDesign::IsRomulan(ShipClass)))) { TickCloakAI(DeltaTime); }
	if (CloakPhase != (bCloakRequested ? 1.f : 0.f))
	{
		CloakPhase = FMath::FInterpConstantTo(CloakPhase, bCloakRequested ? 1.f : 0.f,
			DeltaTime, 1.f/FMath::Max(.1f,CloakSeconds));
		// Blend direction changes so a mid-wave reversal never switches the flare on in one frame.
		RevealWeight = FMath::FInterpConstantTo(RevealWeight, bCloakRequested ? 0.f : 1.f,
			DeltaTime, 7.f);
		if (CloakPhase == 0.f || CloakPhase == 1.f) { RevealWeight = 0.f; }
		ApplyCloak();
	}
	if (EchoTime > 0.f) { TickSweepReturn(DeltaTime); }
	if (AmbushTarget.IsValid() && TickAmbush(DeltaTime)) { return; }
	if (Conduct && Conduct->Conduct(DeltaTime))
	{
		// (The light of her journey goes on arriving, whoever has the conn.)
		if (WarpPhase == EShipWarpPhase::Afterimages) { TickWarp(DeltaTime); }
		return;
	}
	// She moves in the world's seconds; her turn and the stretch of her warp are the frame's.
	const float SimDt = UGameClockSubsystem::Sim(this, DeltaTime);
	if (WarpPhase != EShipWarpPhase::None)
	{
		TickWarp(DeltaTime);
		if (WarpPhase != EShipWarpPhase::Afterimages && WarpPhase != EShipWarpPhase::None)
		{
			return;
		}
	}
	if (FVector There; TakeMeet(There)) { PlaceNow(There); return; }
	if (bBeyondHorizon || bTractored)
	{
		Velocity = FVector::ZeroVector;
		return;
	}
	if (bCanWarp && HasDrive() && !IsCloakActive() && WarpPhase == EShipWarpPhase::None)
	{
		WarpTimer -= SimDt;
		if (WarpTimer <= 0.f)
		{
			WarpTimer = NavRng.FRandRange(WarpIntervalMin, WarpIntervalMax);
			if (WarpToRandomStation())
			{
				return;
			}
		}
	}
	const FVector Here = GetActorLocation();
	const FVector Waypoint = ToWorld(WaypointUniverse);
	if (!bHasWaypoint || FVector::Dist(Here, Waypoint) < SizeCm * 4.0)
	{
		PickWaypoint();
	}
	const FVector ToWp = (ToWorld(WaypointUniverse) - Here).GetSafeNormal();
	// Slow into the waypoint so the turn there is not a snap.
	const double Remaining = FVector::Dist(Here, ToWorld(WaypointUniverse));
	const double TargetSpeed = FMath::Min(CruiseSpeed, FMath::Max(Remaining / 20.0, CruiseSpeed * 0.15));
	const FVector DesiredV = ToWp * TargetSpeed;
	const FVector DeltaV = DesiredV - Velocity;
	const double MaxDv = Acceleration * SimDt * DriveOutput();
	Velocity += DeltaV.Size() > MaxDv ? DeltaV.GetSafeNormal() * MaxDv : DeltaV;
	SetActorLocation(Here + Velocity * SimDt);
	if (Root) { Root->ComponentVelocity = Velocity; }
	if (Hull) { Hull->ComponentVelocity = Velocity; }
	WreckVelocity = Velocity;
	if (!Velocity.IsNearlyZero())
	{
		const FQuat Want = FRotationMatrix::MakeFromXZ(Velocity.GetSafeNormal(), FVector::UpVector).ToQuat();
		SetActorRotation(FQuat::Slerp(GetActorQuat(), Want, FMath::Clamp(TurnRate * DeltaTime, 0.f, 1.f)));
	}
}

// ---- Warp -----------------------------------------------------------------------------------------------------

namespace
{
	constexpr double LightSpeedCmPerSec = 2.99792458e10;

	/** The speed of light the warp visuals use: real, or scaled down by the player's visualisation setting. */
	double VisualLightSpeed(const UWorld* World)
	{
		const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		const AStarshipPawn* Pawn = PC ? Cast<AStarshipPawn>(PC->GetPawn()) : nullptr;
		return LightSpeedCmPerSec * (Pawn ? FMath::Clamp((double)Pawn->GetWarpVisualLightSpeedScale(), 1e-7, 1.0) : 1.0);
	}
}

bool AProceduralStarship::WarpToRandomStation()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}
	const FVector Home = ToWorld(HomeUniverse);
	TArray<ASpaceStation*> Candidates;
	for (TActorIterator<ASpaceStation> It(World); It; ++It)
	{
		if (It->IsDying())
		{
			continue;
		}
		// Not the station we are already patrolling around.
		const double D = FVector::Dist(It->GetActorLocation(), Home);
		if (D < It->SizeCm * 40.0)
		{
			continue;
		}
		// Stations of other star systems are light-years off: patrols stay in their own system.
		if (D > 4.5e15)
		{
			continue;
		}
		Candidates.Add(*It);
	}
	if (Candidates.Num() == 0)
	{
		return false;
	}
	ASpaceStation* Dest = Candidates[NavRng.RandRange(0, Candidates.Num() - 1)];
	const FVector Offset = NavRng.GetUnitVector() * Dest->SizeCm * NavRng.FRandRange(4.f, 8.f);
	PatrolRadiusCm = Dest->SizeCm * 10.0;
	HomeLocation = Dest->GetActorLocation();
	HomeUniverse = ToUniverse(HomeLocation);
	WarpTo(Dest->GetActorLocation() + Offset);
	return true;
}

void AProceduralStarship::RecallTo(const FVector& Loc, double Patrol)
{
	WarpPhase = EShipWarpPhase::None; Meet = nullptr; ResetImages(); SetMainVisible(true);
	Velocity = FVector::ZeroVector; bHasWaypoint = false;
	HomeLocation = Loc; HomeUniverse = ToUniverse(Loc); PatrolRadiusCm = Patrol;
	PlaceNow(Loc);
	if (Root) { Root->ComponentVelocity = FVector::ZeroVector; }
	if (Hull) { Hull->ComponentVelocity = FVector::ZeroVector; }
}

void AProceduralStarship::SetAway(bool bAway)
{
	if (bAwayRun == bAway) { return; }
	bAwayRun = bAway;
	if (bAway) { if (Conduct) { Conduct->StopBeam(); } WarpPhase = EShipWarpPhase::None; Meet = nullptr; ResetImages(); SetMainVisible(true); Velocity = FVector::ZeroVector; }
	ApplyHidden();
	SetActorEnableCollision(!bAway);
	SetActorTickEnabled(!bAway);
	// Not a target while away: no lock finds her, and a lock held on her lets go.
	if (bAway) { Tags.Remove(ASpaceTarget::TargetableTag); } else if (!bDying) { Tags.AddUnique(ASpaceTarget::TargetableTag); }
	if (!bAway) { PlaceNow(ToWorld(HomeUniverse)); bHasWaypoint = false; }
}

void AProceduralStarship::WarpTo(const FVector& DestinationWorld)
{
	UWorld* World = GetWorld();
	if (!World || WarpPhase == EShipWarpPhase::Spooling || WarpPhase == EShipWarpPhase::Travelling || bDying)
	{
		return;
	}
	if (WarpPhase == EShipWarpPhase::Afterimages)
	{
		FinishWarp();
	}
	const FVector Here = GetActorLocation();
	const FVector Delta = DestinationWorld - Here;
	const double Dist = Delta.Size();
	if (Dist < SizeCm * 20.0)
	{
		return;
	}
	ResetCloak(); Meet = nullptr;
	WarpDirection = Delta / Dist;
	WarpStartUniverse = ToUniverse(Here);
	WarpEndUniverse = ToUniverse(DestinationWorld);
	// Her cruise, by the stock curve: the trip takes the time the distance says, in the world's seconds, which is
	// what the fleet's record counts and what the player's dilation makes watchable.
	WarpSpeed = UWarpDriveComponent::SpeedForFactor(CruiseWarpFactor);
	// Provisional: the spool is the stretch's real seconds, and BeginTravel stamps the leg when it actually starts.
	WarpDepartTime = SimNow() + StretchSeconds;
	WarpArriveTime = WarpDepartTime + Dist / WarpSpeed;
	WarpPhase = EShipWarpPhase::Spooling;
	PhaseTimer = 0.f;
	Velocity = FVector::ZeroVector;
	// Point down the track first; the stretch reads wrong otherwise.
	SetActorRotation(FRotationMatrix::MakeFromXZ(WarpDirection, FVector::UpVector).ToQuat());
	HomeUniverse = ToUniverse(DestinationWorld);
	bHasWaypoint = false;
}

void AProceduralStarship::WarpToMeet(TFunction<bool(FVector&)> Where)
{
	FVector There; if (!Where || !Where(There)) { return; }
	WarpTo(There);
	if (WarpPhase == EShipWarpPhase::Spooling) { Meet = MoveTemp(Where); }
}

double AProceduralStarship::SimNow() const
{
	UGameClockSubsystem* C = UGameClockSubsystem::Get(this);
	return C ? C->GetSeconds() : (GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0);
}

bool AProceduralStarship::IsRelativisticView() const
{
	const UWorld* World = GetWorld();
	const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	const AStarshipPawn* Pawn = PC ? Cast<AStarshipPawn>(PC->GetPawn()) : nullptr;
	return Pawn && Pawn->GetWarpVisualMode() == EWarpVisualMode::Relativistic;
}

void AProceduralStarship::BeginTravel()
{
	// The leg runs in the world's seconds from now: the spool before it was the stretch's real time, which at x60
	// would otherwise have been over before the stretch played.
	WarpDepartTime = SimNow();
	WarpArriveTime = WarpDepartTime + FVector::Dist(WarpStartUniverse, WarpEndUniverse) / FMath::Max(WarpSpeed, 1.0);
	WarpPhase = EShipWarpPhase::Travelling;
	PhaseTimer = 0.f;
	SetMainStretch(1.f, 1.f);
	if (!IsRelativisticView())
	{
		AWarpStreakFlash::Spawn(GetWorld(), GetActorLocation(), WarpDirection, SizeCm, false, FLinearColor(0.7f, 0.85f, 1.f));
		SetMainVisible(false);
	}
}

void AProceduralStarship::EndTravel()
{
	PlaceNow(ToWorld(WarpEndUniverse));
	WarpPhase = EShipWarpPhase::Arriving;
	PhaseTimer = 0.f;
	Velocity = FVector::ZeroVector;
	if (!IsRelativisticView())
	{
		AWarpStreakFlash::Spawn(GetWorld(), GetActorLocation(), WarpDirection, SizeCm, true, FLinearColor(0.7f, 0.85f, 1.f));
		SetMainVisible(true);
	}
	// Light from the trip keeps arriving for a long time for a distant observer; give up after ten minutes.
	AfterimageDeadline = SimNow() + 600.0;
}

void AProceduralStarship::FinishWarp()
{
	WarpPhase = EShipWarpPhase::None;
	ResetImages();
	SetMainStretch(1.f, 1.f);
	SetMainVisible(!bBeyondHorizon);
}

void AProceduralStarship::TickWarp(float DeltaTime)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	const double Now = SimNow();
	PhaseTimer += DeltaTime;
	switch (WarpPhase)
	{
	case EShipWarpPhase::Spooling:
		// The stretch animates on PhaseTimer (real seconds, like every presentation): wait for it, not the clock.
		if (PhaseTimer >= StretchSeconds || IsRelativisticView())
		{
			BeginTravel();
		}
		break;
	case EShipWarpPhase::Travelling:
	{
		const double S = FMath::Clamp(Now - WarpDepartTime, 0.0, WarpArriveTime - WarpDepartTime);
		PlaceNow(ToWorld(WarpStartUniverse) + WarpDirection * (WarpSpeed * S));
		Velocity = WarpDirection * WarpSpeed;
		if (Root) { Root->ComponentVelocity = Velocity; }
		if (Hull) { Hull->ComponentVelocity = Velocity; }
		if (Now >= WarpArriveTime)
		{
			if (FVector There; TakeMeet(There)) { WarpEndUniverse = HomeUniverse = ToUniverse(There); }
			EndTravel();
		}
		break;
	}
	case EShipWarpPhase::Arriving:
		if (PhaseTimer >= StretchSeconds || IsRelativisticView())
		{
			WarpPhase = EShipWarpPhase::Afterimages;
			PhaseTimer = 0.f;
			SetMainStretch(1.f, 1.f);
		}
		break;
	default:
		break;
	}
	if (WarpPhase == EShipWarpPhase::Arriving || WarpPhase == EShipWarpPhase::Afterimages) { if (FVector There; TakeMeet(There)) { PlaceNow(There); } }
	UpdateWarpVisuals();
}

FVector AProceduralStarship::GetVisualLocation() const
{
	if (WarpPhase == EShipWarpPhase::Travelling || WarpPhase == EShipWarpPhase::Afterimages)
	{
		const UWorld* World = GetWorld();
		const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		if (PC && PC->PlayerCameraManager && IsRelativisticView())
		{
			FShipImage Images[4];
			ComputeImages(PC->PlayerCameraManager->GetCameraLocation(), SimNow(), Images);
			// The nearest visible image decides whether the actor renders at all.
			double Best = 1e300;
			FVector BestPos = GetActorLocation();
			for (const FShipImage& I : Images)
			{
				if (!I.bVisible) { continue; }
				const double D = I.Position.SizeSquared();
				if (D < Best) { Best = D; BestPos = I.Position; }
			}
			return BestPos;
		}
	}
	return GetActorLocation();
}

void AProceduralStarship::ComputeImages(const FVector& Observer, double Now, FShipImage Out[4]) const
{
	// Slots: 0 = the live ship (after arrival, once its light has had time to get here), 1 = the forward image,
	// 2 = the backward (time-reversed) image, 3 = the ship still sitting at the departure point as seen before the
	// light of its departure arrives. For a superluminal trip the observer sees nothing of the trip until the
	// light front from the closest point sweeps past, then the ship appears at once and splits into an image
	// running on to the destination and another running back to the start.
	for (int32 i = 0; i < 4; ++i) { Out[i] = FShipImage(); }
	const double c = VisualLightSpeed(GetWorld());
	const FVector P0 = ToWorld(WarpStartUniverse);
	const FVector P1 = ToWorld(WarpEndUniverse);
	const double Tau = Now - WarpDepartTime;        // time since departure
	const double SEnd = WarpArriveTime - WarpDepartTime;
	if (Tau < 0.0)
	{
		Out[3].Position = P0; Out[3].bVisible = true; Out[3].Doppler = 1.f;
		return;
	}
	// Departure-point image until the light of the departure gets here.
	if (Tau < FVector::Dist(P0, Observer) / c)
	{
		Out[3].Position = P0; Out[3].bVisible = true; Out[3].Doppler = 1.f;
	}
	// Live ship once the light of its arrival gets here.
	if (Now >= WarpArriveTime && (Now - WarpArriveTime) >= FVector::Dist(P1, Observer) / c)
	{
		Out[0].Position = GetActorLocation(); Out[0].bVisible = true; Out[0].Doppler = 1.f;
	}
	// Retarded positions along the track: |P0 + v s - O| = c (Tau - s).
	const FVector A = P0 - Observer;
	const FVector B = WarpDirection * WarpSpeed;
	const double qa = FVector::DotProduct(B, B) - c * c;
	const double qb = 2.0 * (FVector::DotProduct(A, B) + c * c * Tau);
	const double qc = FVector::DotProduct(A, A) - c * c * Tau * Tau;
	const double Disc = qb * qb - 4.0 * qa * qc;
	if (Disc >= 0.0 && FMath::Abs(qa) > 1e-6)
	{
		const double SqrtDisc = FMath::Sqrt(Disc);
		const double S1 = (-qb + SqrtDisc) / (2.0 * qa);
		const double S2 = (-qb - SqrtDisc) / (2.0 * qa);
		const double Beta = WarpSpeed / c;
		auto Fill = [&](FShipImage& Img, double S)
		{
			if (S < 0.0 || S > SEnd || S > Tau)
			{
				return;
			}
			Img.Position = P0 + B * S;
			const FVector ToObs = (Observer - Img.Position).GetSafeNormal();
			const double CosTheta = FVector::DotProduct(WarpDirection, ToObs);
			Img.Doppler = (float)FMath::Clamp(1.0 / FMath::Max(FMath::Abs(1.0 - Beta * CosTheta), 1e-3), 0.02, 12.0);
			Img.bVisible = true;
		};
		// The larger s is the image further along the track (the forward one).
		Fill(Out[1], FMath::Max(S1, S2));
		Fill(Out[2], FMath::Min(S1, S2));
	}
}

void AProceduralStarship::SetMainVisible(bool bVisible)
{
	const bool bHull = bVisible && CloakPhase < 1.f;
	const bool bLit = bHull && CloakPhase < .19f && !bDark;
	if (LaunchHull) { LaunchHull->SetVisibility(bHull); }
	if (LaunchGlow) { LaunchGlow->SetVisibility(bLit); }
	if (LaunchWindows) { LaunchWindows->SetVisibility(bLit); }
	if (VulcanRotor) { VulcanRotor->SetVisibility(bHull); }
	if (VulcanLiner) { VulcanLiner->SetVisibility(bLit); }
	if (Hull) { Hull->SetVisibility(bHull); }
	if (Glow) { Glow->SetVisibility(bLit); }
	if (WarbirdFlares) { WarbirdFlares->SetVisibility(bLit); }
	if (GlowWarm) { GlowWarm->SetVisibility(bLit); }
	if (RunningLights && RunningLights->IsVisible()!=bLit) { RunningLights->SetVisibility(bLit, true); }
	if (CloakField) { CloakField->SetVisibility(bVisible && ((bHull && CloakPhase > .1f) || EchoTime>0.f)); }
}

void AProceduralStarship::SetMainStretch(float Stretch, float GlowBoost)
{
	const FVector Scale(Stretch, 1.f, 1.f);
	// Stretch forward from the tail so the ship seems to leap ahead.
	const FVector Offset(SizeCm * 0.5f * (Stretch - 1.f), 0.f, 0.f);
	for (USceneComponent* C : { static_cast<USceneComponent*>(Hull.Get()), static_cast<USceneComponent*>(Glow.Get()), static_cast<USceneComponent*>(GlowWarm.Get()), static_cast<USceneComponent*>(RunningLights.Get()) })
	{
		if (C)
		{
			C->SetRelativeScale3D(Scale);
			C->SetRelativeLocation(Offset);
		}
	}
	if (GlowMID)
	{
		GlowMID->SetScalarParameterValue(TEXT("Intensity"), GlowIntensity * GlowBoost);
	}
}

void AProceduralStarship::ApplyImage(int32 Slot, const FShipImage& Image)
{
	UDynamicMeshComponent* H = Slot == 0 ? Hull.Get() : (EchoHulls.IsValidIndex(Slot - 1) ? EchoHulls[Slot - 1].Get() : nullptr);
	UDynamicMeshComponent* G = Slot == 0 ? Glow.Get() : (EchoGlows.IsValidIndex(Slot - 1) ? EchoGlows[Slot - 1].Get() : nullptr);
	UMaterialInstanceDynamic* HM = Slot == 0 ? HullMID.Get() : (EchoHullMIDs.IsValidIndex(Slot - 1) ? EchoHullMIDs[Slot - 1].Get() : nullptr);
	UMaterialInstanceDynamic* GM = Slot == 0 ? GlowMID.Get() : (EchoGlowMIDs.IsValidIndex(Slot - 1) ? EchoGlowMIDs[Slot - 1].Get() : nullptr);
	if (!H || !G)
	{
		return;
	}
	const bool bShow = Image.bVisible && !IsLocationBeyondHorizon(Image.Position);
	H->SetVisibility(bShow);
	G->SetVisibility(bShow);
	if (Slot == 0 && RunningLights)
	{
		RunningLights->SetVisibility(bShow, true);
	}
	if (Slot == 0 && WarbirdFlares) { WarbirdFlares->SetVisibility(bShow); }
	if (Slot == 0 && GlowWarm)
	{
		GlowWarm->SetVisibility(bShow);
	}
	if (!bShow)
	{
		return;
	}
	H->SetWorldLocation(Image.Position);
	G->SetWorldLocation(Image.Position);
	if (Slot == 0 && RunningLights)
	{
		RunningLights->SetWorldLocation(Image.Position);
	}
	if (Slot == 0 && WarbirdFlares) { WarbirdFlares->SetVisibility(bShow); }
	if (Slot == 0 && GlowWarm)
	{
		GlowWarm->SetWorldLocation(Image.Position);
	}
	// Doppler: blue and brighter when the light is compressed, red and dim when it is stretched. The factor
	// diverges where the two images are born, which reads as the flash of the ship appearing.
	const float X = FMath::Clamp(FMath::Log2(Image.Doppler), -3.f, 3.f);
	FLinearColor Tint = FLinearColor::White;
	float Bright = 1.f;
	// Brightness is eased rather than the full Doppler power law: a receding image at a fifth of the frequency
	// would otherwise be black on black, and the point is to be able to see where the images are.
	if (X > 0.f)
	{
		Tint = FMath::Lerp(FLinearColor::White, FLinearColor(0.5f, 0.7f, 2.0f), FMath::Min(X / 2.f, 1.f));
		Bright = 1.f + X * 1.2f;
	}
	else
	{
		Tint = FMath::Lerp(FLinearColor::White, FLinearColor(2.0f, 0.45f, 0.2f), FMath::Min(-X / 2.f, 1.f));
		Bright = FMath::Pow(2.f, X * 0.5f);
	}
	if (HM)
	{
		HM->SetVectorParameterValue(TEXT("HullColor"), HullColor * Tint * FMath::Clamp(Bright, 0.6f, 1.6f));
	}
	if (GM)
	{
		GM->SetVectorParameterValue(TEXT("GlowColor"), GlowColor * Tint);
		GM->SetScalarParameterValue(TEXT("Intensity"), GlowIntensity * FMath::Clamp(Bright, 0.4f, 6.f));
	}
}

void AProceduralStarship::ResetImages()
{
	for (int32 i = 0; i < EchoHulls.Num(); ++i)
	{
		if (EchoHulls[i]) { EchoHulls[i]->SetVisibility(false); }
		if (EchoGlows[i]) { EchoGlows[i]->SetVisibility(false); }
	}
	for (USceneComponent* C : { static_cast<USceneComponent*>(Hull.Get()), static_cast<USceneComponent*>(Glow.Get()), static_cast<USceneComponent*>(GlowWarm.Get()), static_cast<USceneComponent*>(RunningLights.Get()) })
	{
		if (C)
		{
			C->SetRelativeLocation(FVector::ZeroVector);
			C->SetRelativeScale3D(FVector::OneVector);
		}
	}
	if (HullMID) { HullMID->SetVectorParameterValue(TEXT("HullColor"), HullColor); }
	if (GlowMID)
	{
		GlowMID->SetVectorParameterValue(TEXT("GlowColor"), GlowColor);
		GlowMID->SetScalarParameterValue(TEXT("Intensity"), GlowIntensity);
	}
}

void AProceduralStarship::UpdateWarpVisuals()
{
	UWorld* World = GetWorld();
	if (!World || WarpPhase == EShipWarpPhase::None)
	{
		return;
	}
	const bool bRel = IsRelativisticView();
	const double Now = SimNow();
	if (!bRel)
	{
		// Show style: stretch going in, hidden in transit (a streak marks the departure), stretched then relaxing on arrival.
		ResetImages();
		switch (WarpPhase)
		{
		case EShipWarpPhase::Spooling:
		{
			const float T = FMath::Clamp(PhaseTimer / FMath::Max(StretchSeconds, 0.01f), 0.f, 1.f);
			const float E = T * T * T;
			SetMainStretch(1.f + 9.f * E, 1.f + 4.f * E);
			SetMainVisible(!bBeyondHorizon);
			break;
		}
		case EShipWarpPhase::Travelling:
			SetMainVisible(false);
			break;
		case EShipWarpPhase::Arriving:
		{
			const float T = FMath::Clamp(PhaseTimer / FMath::Max(StretchSeconds, 0.01f), 0.f, 1.f);
			const float E = (1.f - T) * (1.f - T);
			SetMainStretch(1.f + 9.f * E, 1.f + 4.f * E);
			SetMainVisible(!bBeyondHorizon);
			break;
		}
		case EShipWarpPhase::Afterimages:
			FinishWarp();
			break;
		default:
			break;
		}
		return;
	}

	// Relativistic: draw the ship where its light says it is, as many times as the light says it is there.
	const APlayerController* PC = World->GetFirstPlayerController();
	if (!PC || !PC->PlayerCameraManager)
	{
		return;
	}
	if (WarpPhase == EShipWarpPhase::Spooling)
	{
		// Nothing to see yet: the ship is still where it was.
		ResetImages();
		SetMainVisible(!bBeyondHorizon);
		return;
	}
	FShipImage Images[4];
	ComputeImages(PC->PlayerCameraManager->GetCameraLocation(), Now, Images);
	// Slot 3 (the departure-point image) borrows the third echo copy.
	ApplyImage(0, Images[0]);
	ApplyImage(1, Images[1]);
	ApplyImage(2, Images[2]);
	ApplyImage(3, Images[3]);
	if (WarpPhase == EShipWarpPhase::Afterimages)
	{
		const bool bAnyEcho = Images[1].bVisible || Images[2].bVisible || Images[3].bVisible;
		if ((!bAnyEcho && Images[0].bVisible) || Now > AfterimageDeadline)
		{
			FinishWarp();
		}
	}
}

// ---------------------------------------------------------------------------------------------------------------
// Station

ASpaceStation::ASpaceStation()
{
	MaxHealth = 5000.f;
	MaxShields = Shields = 9000.f;
	LoadWeight = 2.f;
	SizeCm = 400000.f;
}

void ASpaceStation::BuildMeshes(UDynamicMesh* HM, UDynamicMesh* GM, FRandomStream& Rng)
{
	using RL = URunningLightsComponent;
	const float D = SizeCm; // overall diameter
	UDynamicMesh* WM = WarmMesh;
	const EStationStyle S = SlonkDesign::ResolveStation(Style, Rng);
	if (SlonkYards::IsYard(S))
	{
		WindowGlow=0.f;
		GlowIntensity=10.f;
		SlonkYards::Build(*this,HM,GM,WM);
		return;
	}
	if (S==EStationStyle::NativeOrbital)
	{
		WindowGlow=0.f;
		GlowIntensity=14.f;
		SlonkCulture::Build(*this,true,HM,GM,WM);
		return;
	}
	// Panes a little larger than a ship's, not scaled with the station (at D * 0.012 a 4 km station had 50 m
	// windows): decks of 5.2 m at an 8 m pitch read as lit decks from the kilometres a station is seen from.
	WindowPitch = 800.f;
	WindowDeck = 520.f;
	WindowOnFraction = 0.4f;
	WindowGlow = S == EStationStyle::Spacedock ? 1.4f : 2.f;
	WindowPaneW = 0.45f;
	WindowPaneH = 0.35f;
	const float Bulb = D * 0.0007f;
	auto Dir = [](float Deg) { const float A = FMath::DegreesToRadians(Deg); return FVector(FMath::Cos(A), FMath::Sin(A), 0.f); };
	auto Beacon = [&](const FVector& P, float Phase) { PendingLights.Add(FRunningLight(P, RL::PortRed(), ERunningLightMode::Blink, 1.4f, Phase, Bulb * 1.6f)); };
	// A chase of white strobes round a circle, each a little later than the last.
	auto StrobeRing = [&](float Radius, float Z, int32 Count, float Deg0)
	{
		for (int32 b = 0; b < Count; ++b)
		{
			PendingLights.Add(FRunningLight(Dir(Deg0 + 360.f * b / Count) * Radius + FVector(0.f, 0.f, Z), RL::StrobeWhite(), ERunningLightMode::Strobe, 2.4f, (float)b / Count, Bulb));
		}
	};
	auto AmberRing = [&](float Radius, float Z, int32 Count, float Deg0)
	{
		for (int32 b = 0; b < Count; ++b)
		{
			PendingLights.Add(FRunningLight(Dir(Deg0 + 360.f * b / Count) * Radius + FVector(0.f, 0.f, Z), RL::FormationAmber(), ERunningLightMode::Steady, 1.f, 0.f, Bulb * 0.55f, 0.45f));
		}
	};
	// A lit gallery: a thin ring of glow just proud of the skin.
	auto Gallery = [&](const FVector& C, float Radius, float Minor, int32 Steps = 64) { TorusZ(GM, C, Radius, Minor, Steps, 6); };

	HullAccentColors = { FLinearColor(.085f,.11f,.14f), FLinearColor(.34f,.265f,.196f) };
	WindowSaucerThickness = 0;
	WindowSaucerRadius = 0;
	WindowRingA = WindowRingB = FVector4(0,0,0,0);
	SlonkStation::Build(HM, GM, WM ? WM : GM, S, Seed, D);
	const auto Plan = SlonkStation::Layout(S, Seed);
	switch (S)
	{
	case EStationStyle::Spacedock:
	{
		using namespace SlonkDock;
		HullAccentColors.Add(FLinearColor(.532f,.562f,.606f));
		BuildCrown(HM, GM, WM ? WM : GM, D, Seed);
		// Keep subpixel cabin windows dim and in narrow residential belts.
		// The modelled deck lights carry the silhouette on distant approaches.
		WindowRingA=FVector4(.245*D,0.,.13*D,.022*D);
		WindowRingB=FVector4(-.105*D,0.,.11*D,.027*D);
		WindowSaucerThickness=1.f;
		WindowSaucerRadius=1.f;
		WindowOnFraction=.28f;
		WindowGlow=.65f;
		WindowPaneH=.34f;
		Beacon(FVector(0,0,D*.73+Bulb),0.f);
		Beacon(FVector(0,0,-D*.73-Bulb),.5f);
		StrobeRing(D*.5f,D*.40f,12,15.f);
		AmberRing(D*.041f,-D*.619f,6,0.f);
		break;
	}
	case EStationStyle::K7:
		for (int J=0; J<3; ++J)
		{
			const FVector Tip = Dir(120.f*J)*Plan.Reach + FVector(0,0,.133*Plan.Spread*.41+.076);
			Beacon(Tip*D, J/3.f);
		}
		Beacon(FVector(0,0,.274*D),0.f);
		break;
	case EStationStyle::Regula:
		Beacon(FVector(0,0,-.54*D),.5f);
		StrobeRing(D*.287f*Plan.Spread, D*.176f, 8, 0.f);
		break;
	case EStationStyle::Campus:
		for (int Sgn : {-1,1}) { Beacon(FVector(.235*Sgn,0,.345)*D,Sgn>0?.5f:0.f); }
		break;
	case EStationStyle::Relay:
		for (int Sgn : {-1,1}) { Beacon(FVector(.383*Plan.Spread*Sgn,0,.246)*D,Sgn>0?.5f:0.f); }
		break;
	default:
	{
		// A wheel: hub with domed caps and a mast, a boxy ring on spokes, docking ports round the rim.
		RevolveZ(HM, FVector::ZeroVector, Scaled({ {0.f, -0.14f}, {0.07f, -0.14f}, {0.08f, -0.08f}, {0.08f, 0.08f}, {0.07f, 0.14f}, {0.f, 0.14f} }, D, D), 32);
		Ellipsoid(HM, FVector(0.f, 0.f, D * 0.14f), FVector(D * 0.06f, D * 0.06f, D * 0.03f), 10);
		Ellipsoid(HM, FVector(0.f, 0.f, -D * 0.14f), FVector(D * 0.06f, D * 0.06f, D * 0.03f), 10);
		CylinderZ(HM, FVector(0.f, 0.f, D * 0.16f), D * 0.01f, D * 0.15f, 8);
		const float Major = D * 0.47f, RW = D * Rng.FRandRange(0.026f, 0.034f), RH = D * Rng.FRandRange(0.04f, 0.05f);
		TArray<FVector2D> Section = RoundRect(RW, RH, RW * 0.4f, 3);
		for (FVector2D& P : Section) { P.X += Major; }
		RevolveZ(HM, FVector::ZeroVector, Section, 72);
		const int32 Spokes = Plan.Arms;
		for (int32 s = 0; s < Spokes; ++s)
		{
			const float A = 360.f * s / Spokes;
			Box(HM, Dir(A) * (D * 0.08f + Major) * 0.5f, FVector(Major - D * 0.08f + RW, RW * 0.8f, RH * 0.5f), FRotator(0.f, A, 0.f));
			Box(HM, Dir(A) * (Major + RW + D * 0.012f), FVector(D * 0.024f, D * 0.03f, D * 0.03f), FRotator(0.f, A, 0.f));
		}
		for (int J=0; J<Spokes*8; ++J)
		{
			const float A=360.f*(J+.5f)/(Spokes*8);
			TGuardValue<int32> Mat(CurrentMaterialID(), J%4==0 ? 2 : 1);
			Box(HM, Dir(A)*(Major+RW), FVector(.005*D,.009*D,1.63*RH), FRotator(0,A,0));
		}
		Gallery(FVector(0.f, 0.f, RH * 0.4f), Major + RW, D * 0.00072f, 72);
		Gallery(FVector(0.f, 0.f, -RH * 0.4f), Major + RW, D * 0.00072f, 72);
		for (int32 k = 0; k < 4; ++k)
		{
			Gallery(FVector(0.f, 0.f, -D * 0.1f + D * 0.2f * k / 3.f), D * 0.08f, D * 0.0012f, 32);
		}
		WindowSaucerCenter = FVector::ZeroVector;
		WindowSaucerRadius = D * 0.08f;
		WindowSaucerThickness = D * 0.14f;
		// Decks all round the wheel, and along the spokes.
		WindowRingA = FVector4(0.0, Major, RW * 1.1, RH * 1.05);
		WindowRingB = FVector4(0.0, (Major + D * 0.08) * 0.5, (Major - D * 0.08) * 0.5, RH * 0.5);
		Beacon(FVector(0.f, 0.f, D * 0.31f + Bulb), 0.f);
		Beacon(FVector(0.f, 0.f, -D * 0.17f - Bulb), 0.5f);
		StrobeRing(Major + RW * 1.05f, 0.f, Spokes * 2, 180.f / (Spokes * 2));
		AmberRing(Major, RH * 1.02f, Spokes * 2, 180.f / (Spokes * 2));
		AmberRing(Major, -RH * 1.02f, Spokes * 2, 180.f / (Spokes * 2));
		break;
	}
	}
}

void ASpaceStation::OnMeshesBuilt()
{
	using namespace SlonkDock;
	for (UDynamicMeshComponent* C : Leaves) { if (C) { C->DestroyComponent(); } }
	Leaves.Reset();
	for (UDynamicMeshComponent* C : Workbees) { if (C) { C->DestroyComponent(); } }
	Workbees.Reset();
	for (auto& Rig : VisitorLights)
	{
		if (Rig) { Rig->SetFloodlights({}); Rig->DestroyComponent(); }
	}
	VisitorLights.Reset();
	for (auto* Array : {&Visitors,&Gangways,&Guides})
	{
		for (auto& Part : *Array) { if (Part) { Part->DestroyComponent(); } }
		Array->Reset();
	}
	ServiceTime=0.;
	for (auto& Lamp : Lamps) { if (Lamp) { Lamp->DestroyComponent(); } }
	Lamps.Reset();
	// (A station's own shape keeps the sun off what is under it, and out of a Spacedock, whose bays were in full sun through the
	// roof. The ships' hulls cast none, as they were made.)
	// (Far ones too: without virtual shadow maps the sun's near cascades reach 400 m from a person on foot, and only what is marked
	// for the far ones casts past that.)
	Hull->bCastDynamicShadow=true;
	Hull->bCastFarShadow=true;
	Hull->SetCastShadow(true);
	if (GetBuiltStyle() != EStationStyle::Spacedock) { return; }
	LightBays();
	// The cool exterior glazing has its own exposure, independent of the
	// white approach lights and the amber gallery windows.
	if (auto* White=Cast<UMaterialInstanceDynamic>(Glow->GetMaterial(0)))
	{
		auto* Blue=UMaterialInstanceDynamic::Create(White->Parent,this);
		Blue->CopyInterpParameters(White);
		Blue->SetVectorParameterValue(TEXT("GlowColor"),FLinearColor(.024f,.29f,1.f));
		Blue->SetScalarParameterValue(TEXT("Intensity"),GlowIntensity*.43f);
		Glow->ConfigureMaterialSet({White,Blue});
	}
	if (auto* Plate=Cast<UMaterialInstanceDynamic>(Hull->GetMaterial(3)))
	{
		Plate->SetScalarParameterValue(TEXT("Roughness"),.58f);
		Plate->SetScalarParameterValue(TEXT("PanelScale"),860.f/SizeCm);
	}
	// Each moving panel has a local origin. The shaft window bands would
	// otherwise be evaluated again across the lower half of each door.
	TArray<UMaterialInterface*> DoorMaterials;
	for (int32 Slot=0; Slot<2; ++Slot)
	{
		UMaterialInterface* Mat = Hull->GetMaterial(Slot);
		if (auto* Base = Cast<UMaterialInstanceDynamic>(Mat))
		{
			auto* Door = UMaterialInstanceDynamic::Create(Base->Parent, this);
			Door->CopyInterpParameters(Base);
			Door->SetScalarParameterValue(TEXT("WindowGlow"), 0.f);
			Door->SetScalarParameterValue(TEXT("WindowOnFraction"), 0.f);
			Mat = Door;
		}
		DoorMaterials.Add(Mat);
	}
	BuildTraffic();
	UMaterialInterface* Paint=Hull->GetMaterial(2);
	if (auto* Base=Cast<UMaterialInstanceDynamic>(Paint))
	{
		auto* Yellow=UMaterialInstanceDynamic::Create(Base->Parent,this);
		Yellow->CopyInterpParameters(Base);
		Yellow->SetVectorParameterValue(TEXT("HullColor"),FLinearColor(.97f,.50f,.046f));
		Yellow->SetScalarParameterValue(TEXT("WindowGlow"),0.f);
		Paint=Yellow;
	}
	for (int Index=0; Index<2*Ports; ++Index)
	{
		auto* Bee=NewObject<UDynamicMeshComponent>(this,NAME_None,RF_Transient);
		Workbees.Add(Bee);
		Bee->SetupAttachment(Root);
		Bee->SetMobility(EComponentMobility::Movable);
		Bee->SetGenerateOverlapEvents(false);
		Bee->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Bee->SetRelativeTransform(BeePose(Index,ServiceTime,SizeCm));
		Bee->RegisterComponent();
		auto* Scratch=NewObject<UDynamicMesh>(this,NAME_None,RF_Transient);
		BuildBee(Scratch);
		Finish(Bee,Scratch);
		Bee->ConfigureMaterialSet({Paint,DoorMaterials[1],Glow->GetMaterial(0),GlowWarm->GetMaterial(0)});
	}
	for (int32 Port=0; Port<Ports; ++Port)
	{
		Gates[Port] = FGate{};
		for (int32 Side : {-1, 1})
		{
			auto* C = NewObject<UDynamicMeshComponent>(this, NAME_None, RF_Transient);
			Leaves.Add(C);
			C->bCastFarShadow=true;
			C->SetupAttachment(Root);
			C->SetMobility(EComponentMobility::Movable);
			C->SetGenerateOverlapEvents(false);
			C->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
			C->SetCollisionObjectType(ECC_WorldDynamic);
			C->SetCollisionResponseToAllChannels(ECR_Block);
			C->EnableComplexAsSimpleCollision();
			C->bUseAsyncCooking = false;
			C->SetRelativeLocationAndRotation(LocalPoint(Port, SizeCm, {LeafX, Side*Gates[Port].Offset(), Mid}), Bearing(Port));
			C->RegisterComponent();
			auto* Mesh = NewObject<UDynamicMesh>(this, NAME_None, RF_Transient);
			BuildLeaf(Mesh, SizeCm);
			Finish(C, Mesh);
			C->ConfigureMaterialSet(DoorMaterials);
		}
	}
}

void ASpaceStation::LightBays()
{
	// What the strips in the roof and the galleries' windows would throw: they glow, and light nothing. Without shadows, for the shell
	// round them is closed and what faces out faces away from them. (A ship close over the roof catches a little on her keel.) Their light falls off evenly to nothing at Reach and not as the
	// square of the distance, or each would burn a spot into the roof by it. In lux at the lamp; the ships' floodlights give 14.
	auto Hang=[this](double Yaw,double R,double Z,double Reach,float Lux,const FLinearColor& Tint)
	{
		auto* Lamp=NewObject<UPointLightComponent>(this,NAME_None,RF_Transient);
		Lamps.Add(Lamp);
		Lamp->SetupAttachment(Root);
		Lamp->SetMobility(EComponentMobility::Movable);
		Lamp->SetRelativeLocation(FRotator(0.,Yaw,0.).RotateVector(FVector(R,0.,Z)*SizeCm));
		Lamp->bUseInverseSquaredFalloff=false;
		Lamp->LightFalloffExponent=2.f;
		Lamp->IntensityUnits=ELightUnits::Unitless;
		Lamp->SetIntensity(Lux);
		Lamp->SetLightColor(Tint);
		Lamp->SetAttenuationRadius(float(Reach*SizeCm));
		// (Wide and faint in what it is reflected in: a point this near the roof glittered in its grain.)
		Lamp->SetSourceRadius(float(.02*SizeCm));
		Lamp->SetSpecularScale(.06f);
		Lamp->SetCastShadows(false);
		Lamp->MaxDrawDistance=8.f*SizeCm;
		Lamp->MaxDistanceFadeRange=2.f*SizeCm;
		Lamp->RegisterComponent();
	};
	for (int I=0; I<9; ++I)
	{
		Hang(20.+40.*I,.26,.468,.19,20.f,FLinearColor(.80f,.90f,1.f));
		Hang(40.*I,.365,.440,.13,9.f,FLinearColor(.80f,.90f,1.f));
	}
	for (int I=0; I<6; ++I) { Hang(60.*I,.150,.420,.10,10.f,FLinearColor(1.f,.80f,.56f)); }
}

void ASpaceStation::BuildTraffic()
{
	using namespace SlonkDock;
	auto Mesh=[this]() { return NewObject<UDynamicMesh>(this,NAME_None,RF_Transient); };
	auto Part=[this](UDynamicMesh* Data,USceneComponent* Parent,TArray<UMaterialInterface*> Materials,bool Solid=false)
	{
		auto* C=NewObject<UDynamicMeshComponent>(this,NAME_None,RF_Transient);
		C->SetupAttachment(Parent);
		C->SetMobility(EComponentMobility::Movable);
		C->SetGenerateOverlapEvents(false);
		C->SetCollisionEnabled(Solid?ECollisionEnabled::QueryOnly:ECollisionEnabled::NoCollision);
		if (Solid)
		{
			C->SetCollisionResponseToAllChannels(ECR_Block);
			C->EnableComplexAsSimpleCollision();
			C->bUseAsyncCooking=false;
		}
		C->RegisterComponent();
		Finish(C,Data,Solid);
		C->ConfigureMaterialSet(Materials);
		return C;
	};
	const float D=SizeCm;
	TGuardValue<int32> Slot(CurrentMaterialID(),0);
	for (int I=0; I<Ports; ++I)
	{
		auto& Entry=Traffic[I];
		Entry=FPortTraffic{};
		Entry.Lane.Side=OccupiedBerth(Seed,I,1)?1:-1;
		// Stagger the harbour. One ship is returning, one is about to
		// depart, and one is alongside when the station streams in.
		const int Index=(int(uint32(Seed)%3)+I)%3;
		Entry.Lane.Clock=Index==0?34.:Index==1?-3.:-42.;
		auto* H=Mesh(); auto* C=Mesh(); auto* W=Mesh();
		const int32 Recipe=Seed^(37+I);
		FRandomStream Rng(Recipe);
		FShipLayout Layout;
		// Reserve the long-hull route for stations where the full-length
		// explorer fits both the apron and the turning envelope.
		const bool Cargo=Index==0 && D<625000.f;
		const float Length=Cargo?18400.f:Index==0?46700.f:Index==1?24300.f:30500.f;
		FShipCtx Ship{H,C,W,Rng,Length,Layout};
		const auto Kind=Cargo?EStarshipClass::Freighter:Index==0?EStarshipClass::Excelsior:
			Index==1?EStarshipClass::Miranda:EStarshipClass::Constitution;
		if (Cargo)
		{
			TArray<FRunningLight> Lights;
			SlonkDesign::BuildEncounter(Kind,SlonkDesign::Layout(Kind,Recipe),Length,H,C,W,Lights);
			Entry.Socket=FVector(-.36,.09,0)*Length;
		}
		else
		{
			static const TCHAR* Names[]={
				TEXT("Meridian"),TEXT("Tern"),TEXT("Vesper"),TEXT("Kepler"),TEXT("Cirrus"),TEXT("Resolute"),
				TEXT("Ardent"),TEXT("Kestrel"),TEXT("Pioneer"),TEXT("Faraday"),TEXT("Petrel"),TEXT("Endurance"),
				TEXT("Galilei"),TEXT("Linnet"),TEXT("Intrepid"),TEXT("Solstice"),TEXT("Fulmar"),TEXT("Horizon")
			};
			Ship.Name=FString(TEXT("USS "))+Names[(uint32(Seed)/3%6)*3+Index];
			if (GetGameInstance())
			{
				if (auto* Fleet=GetGameInstance()->GetSubsystem<UFleetSubsystem>())
				{
					Ship.RegistryNumber=Fleet->ReserveHull(FString::Printf(TEXT("dock/%s/%d/%d"),*VesselName,Seed,I));
				}
			}
			UE_LOG(LogTemp,Verbose,TEXT("Spacedock %02d %s NCC-%04d"),I,*Ship.Name,Ship.RegistryNumber);
			BuildFamily(Ship,Kind);
			Entry.Socket={-Layout.SaucerC.X,Layout.SaucerR,Layout.SaucerC.Z};
		}
		CurrentMaterialID()=0;
		// Do not sample the station's kilometre-scale panel pattern or
		// cylindrical residential window zones on a moving ship.
		UMaterialInterface* Skin=Hull->GetMaterial(0);
		UMaterialInterface* Engine=Glow->GetMaterial(0);
		if (!Cargo)
		{
			if (auto* Base=Cast<UMaterialInstanceDynamic>(Skin))
			{
				auto* Plate=UMaterialInstanceDynamic::Create(PlatedParent(Base->Parent),this);
				Plate->CopyInterpParameters(Base);
				ShipFinish(Plate,0);
				PlatingFrame(Plate,Layout.SaucerC,Layout.SaucerR,Recipe,Kind);
				Plate->SetScalarParameterValue(TEXT("WindowGlow"),0.f);
				Plate->SetVectorParameterValue(TEXT("HullColor"),FLinearColor(.68f,.70f,.72f));
				Skin=Plate;
			}
			if (auto* Base=Cast<UMaterialInstanceDynamic>(Engine))
			{
				auto* Coil=UMaterialInstanceDynamic::Create(Base->Parent,this);
				Coil->CopyInterpParameters(Base);
				Coil->SetVectorParameterValue(TEXT("GlowColor"),FLinearColor(.09f,.48f,1.f));
				Coil->SetScalarParameterValue(TEXT("Intensity"),GlowIntensity*.44f);
				Engine=Coil;
			}
		}
		TArray<UMaterialInterface*> HullSet={Skin,Hull->GetMaterial(1),Hull->GetMaterial(Cargo?2:3)};
		if (!Cargo)
		{
			if (auto* Base=Cast<UMaterialInstanceDynamic>(Skin))
			{
				HullSet.Add(Skin);
				for (int SlotIndex=1; SlotIndex<=3; ++SlotIndex)
				{
					auto* Accent=UMaterialInstanceDynamic::Create(Base->Parent,this);
					Accent->CopyInterpParameters(Base);
					ShipFinish(Accent,SlotIndex);
					HullSet[SlotIndex]=Accent;
				}
			}
		}
		TArray<UMaterialInterface*> EngineSet={Engine};
		if (!Cargo) { EngineSet=DriveMaterials(this,Engine,Length,Kind); }
		auto* Body=Part(H,Root,HullSet,true);
		Visitors.Add(Body);
		Visitors.Add(Part(C,Body,EngineSet));
		Visitors.Add(Part(W,Body,{GlowWarm->GetMaterial(0)}));
		if (!Cargo)
		{
			TArray<FRunningLight> Lights;
			TArray<FHullFloodlight> Floods;
			ShipLights(Ship,Lights,Floods,true);
			auto* Rig=NewObject<URunningLightsComponent>(this,NAME_None,RF_Transient);
			Rig->SetupAttachment(Body);
			Rig->RegisterComponent();
			Rig->MaxRadiusCm=.0025f*Length;
			Rig->MinAngularRadius=.0008f;
			Rig->SetLights(Lights);
			Rig->SetFloodlights(Floods);
			VisitorLights.Add(Rig);
		}

		// Pivot at the fixed end so the flexible tunnel collapses into the
		// outboard housing before the ship backs away.
		auto* Tube=Mesh();
		const double Reach=.033*D-Entry.Socket.Y;
		Box(Tube,{0,Reach*.5,0},FVector(.004*D,Reach,.0035*D));
		for (int J=1; J<=5; ++J)
		{
			CurrentMaterialID()=J==5?2:1;
			Box(Tube,{0,Reach*(.19*J),0},FVector(.005,.0008,.0043)*D);
		}
		CurrentMaterialID()=0;
		Gangways.Add(Part(Tube,Root,{Hull->GetMaterial(0),Hull->GetMaterial(1),Hull->GetMaterial(2)}));
		auto* Arrow=Mesh();
		for (int S : {-1,1})
		{
			Box(Arrow,FVector(0,.002*S,0)*D,FVector(.006,.001,.0006)*D,FRotator(0,-45.*S,0));
		}
		Guides.Add(Part(Arrow,Root,{Glow->GetMaterial(1)}));
		PositionTraffic(I);
	}
}

bool ASpaceStation::FitsBerths(const AStarshipPawn& Ship) const
{
	return Ship.GetShipLengthCm()<=SizeCm*.075 && Ship.ShipWidthMeters*100.<=SizeCm*.044 && Ship.ShipHeightMeters*100.<=SizeCm*.032;
}

bool ASpaceStation::InHarbour(const FVector& At) const
{
	if (SizeCm<=0 || FVector::DistSquared(At,GetActorLocation())>FMath::Square(1.5*SizeCm) || GetBuiltStyle()!=EStationStyle::Spacedock) { return false; }
	return SlonkDock::InHarbour(GetActorTransform().InverseTransformPosition(At)/SizeCm);
}

bool ASpaceStation::GiveBerth(AStarshipPawn& Ship,int32& Port,int32& Side)
{
	if (GetBuiltStyle()!=EStationStyle::Spacedock || Leaves.Num()!=2*SlonkDock::Ports || !FitsBerths(Ship)) { return false; }
	int Best=INDEX_NONE;
	for (int I=0; I<SlonkDock::Ports; ++I)
	{
		const auto& Entry=Traffic[I];
		if (Entry.Pilot.IsValid() || Entry.Lane.OwnsChannel()) { continue; }
		if (Best==INDEX_NONE || (Entry.Lane.Alongside() && (!Traffic[Best].Lane.Alongside() || Entry.Lane.Clock<Traffic[Best].Lane.Clock))) { Best=I; }
	}
	if (Best==INDEX_NONE) { return false; }
	auto& Entry=Traffic[Best];
	Entry.Pilot=&Ship;
	Entry.WasMoored=true;
	Entry.Leaving=false;
	Entry.PilotSide=Entry.Lane.ReservedSide()?-Entry.Lane.Side:Entry.Lane.Side;
	Port=Best;
	Side=Entry.PilotSide;
	return true;
}

void ASpaceStation::LetOut(const AStarshipPawn& Ship)
{
	for (auto& Entry : Traffic) { if (Entry.Pilot.Get()==&Ship) { Entry.WasMoored=Entry.Leaving=true; } }
}

void ASpaceStation::TurnBack(const AStarshipPawn& Ship)
{
	for (auto& Entry : Traffic) { if (Entry.Pilot.Get()==&Ship) { Entry.WasMoored=Entry.Leaving=false; } }
}

const USceneComponent* ASpaceStation::ServiceVessel(int32 Bay) const { return Visitors.IsValidIndex(3*Bay) ? Visitors[3*Bay].Get() : nullptr; }

bool ASpaceStation::ServiceComesAbout(int32 Bay) const { return Bay>=0 && Bay<Visitors.Num()/3 && Traffic[Bay].Lane.ComesAbout(); }

int32 ASpaceStation::DockingGuidance(const AActor* Ship,int32& Side,FVector& Target,bool& Alongside) const
{
	using namespace SlonkDock;
	Side=0; Target=FVector::ZeroVector; Alongside=false;
	if (!IsValid(Ship) || SizeCm<=0) { return 0; }
	for (int I=0; I<Visitors.Num()/3; ++I)
	{
		const auto& Entry=Traffic[I];

		const auto Frame=GetActorTransform();
		const FVector Q=Bearing(I).UnrotateVector(Frame.InverseTransformPosition(Ship->GetActorLocation())/SizeCm);
		if (Entry.Pilot.Get()!=Ship)
		{
			if (InApproach(Q) || (LiesOff(Q) && (Entry.Lane.OwnsChannel() || Entry.Pilot.IsValid())))
			{
				return -(I+1);
			}
			continue;
		}
		Side=Entry.PilotSide;
		FVector Next=PilotTarget(Q,Side);
		if (Entry.Leaving)
		{
			if (Q.X<TransferX-.005) { Next={TransferX,Side*BerthY,Mid}; }
			else if (FMath::Abs(Q.Y)>.005) { Next={TransferX,0,Mid}; }
			else { Next={.94,0,Mid}; }
			// (The doors were shut behind her: no further than the apron till they are open.)
			if (Gates[I].Aperture<1. && Q.X<.34 && Next.X>TransferX) { Next={TransferX,0,Mid}; }
		}
		if (Gates[I].Aperture<1. && Q.X>.52 && !Entry.Leaving) { Next={.54,0,Mid}; }
		Target=Frame.TransformPosition(LocalPoint(I,SizeCm,Next));
		Alongside=(Q-Berth(Side)).Size()<.005;
		return I+1;
	}
	return 0;
}

void ASpaceStation::PositionTraffic(int I)
{
	using namespace SlonkDock;
	const auto& Entry=Traffic[I];
	const auto& Lane=Entry.Lane;
	const auto Pose=Lane.Pose();
	const auto Frame=Bearing(I);
	const double D=SizeCm;
	auto Place=[&](FVector P){ return Frame.RotateVector(P*D); };
	Visitors[3*I]->SetRelativeLocationAndRotation(Place(Pose.GetLocation()),Frame.Quaternion()*Pose.GetRotation());
	auto* Tube=Gangways[I].Get();
	const double Ext=Lane.Extension();
	Tube->SetVisibility(Ext>.001);
	const FVector Base=Berth(Lane.Side)+FVector(Entry.Socket.X/D,Lane.Side*.033,Entry.Socket.Z/D);
	Tube->SetRelativeTransform(FTransform(FRotator(0,Frame.Yaw+(Lane.Side==1?180:0),0),
		Place(Base),FVector(1,FMath::Max(.001,Ext),1)));

	// A travelling chevron follows the floor, crosses the transfer apron,
	// then points into the allocated cradle. Outbound traffic reverses it.
	auto* Guide=Guides[I].Get();
	const bool Pilot=Entry.Pilot.IsValid();
	const bool Out=Pilot?Entry.Leaving:Lane.Clock<32.;
	const int Side=Pilot?Entry.PilotSide:Lane.Side;
	Guide->SetVisibility(Pilot || Lane.OwnsChannel());
	const bool Ready=Gates[I].Aperture>=1.;
	auto* Mat=Ready?Glow->GetMaterial(1):GlowWarm->GetMaterial(0);
	if (Guide->GetMaterial(0)!=Mat) { Guide->SetMaterial(0,Mat); }
	double U=FMath::Frac(ServiceTime/4.);
	if (Out) { U=1.-U; }
	FVector P;
	double Yaw=180.;
	if (!Ready) { P={.455,0,.432}; Yaw=0.; }
	else if (U<.45)
	{
		P={FMath::Lerp(.454,TransferX,U/.45),0,0};
		P.Z=.433+(P.X-.454)*.118;
	}
	else if (U<.7)
	{
		P={TransferX,Side*BerthY*(U-.45)/.25,.415};
		Yaw=90.*Side;
	}
	else { P={FMath::Lerp(TransferX,BerthX,(U-.7)/.3),Side*BerthY,.415}; }
	Guide->SetRelativeLocationAndRotation(Place(P),FRotator(0,Frame.Yaw+Yaw+(Out && Ready?180:0),0));
}

void ASpaceStation::OnStruck(float Applied, AActor* By)
{
	bShieldsUp = true;
	UShipConductComponent::RaiseAlarm(*this, By);
	AStarshipPawn* Us = Cast<AStarshipPawn>(By);
	if (const AShuttlecraftPawn* Sh = Cast<AShuttlecraftPawn>(Us)) { Us = Sh->Mothership.Get(); }
	if (!Us || !Us->Systems) { return; }
	if (!bWeBegan)
	{
		bWeBegan = true;
		const AStarSystem* In = AStarSystem::Nearest(GetWorld(), GetActorLocation());
		if (UStandingSubsystem* Standing = UStandingSubsystem::Get(this)) { Standing->Note(EShipDeed::FiredOn, *this, In ? In->SystemName : FString()); }
	}
	if (SinceProtest > 20.f)
	{
		SinceProtest = 0.f;
		Us->Systems->ReportAs(GetDisplayName(), CivilizationSeed != 0 ? TEXT("\u201cYou are firing on us! There are families here! Stop, stop!\u201d") : TEXT("\u201cEnterprise, you are firing on a Federation station! There are eleven hundred people here! Cease fire!\u201d"), FLinearColor(1.f, 0.6f, 0.4f));
	}
}

void ASpaceStation::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	SinceProtest += DeltaTime;
	if (bShieldsUp && SinceStruck > 60.f) { bShieldsUp = bWeBegan = false; }
	using namespace SlonkDock;
	const double Seconds = UGameClockSubsystem::Sim(this, DeltaTime);
	ServiceTime+=Seconds;
	if (!IsHidden() && Seconds>0)
	{
		for (int Index=0; Index<Workbees.Num(); ++Index)
		{
			Workbees[Index]->SetRelativeTransform(BeePose(Index,ServiceTime,SizeCm));
		}
	}
	bool bHoldRotation = false;
	if (Leaves.Num() == 2*Ports && SizeCm > 0)
	{
		bool Approach[Ports]{}, Occupied[Ports]{}, Waiting[Ports]{}, Meeting[Ports]{};
		for (int I=0; I<Ports; ++I)
		{
			auto& Entry=Traffic[I];
			if (auto* Pilot=Entry.Pilot.Get())
			{
				const FVector Q=Bearing(I).UnrotateVector(GetActorTransform().InverseTransformPosition(Pilot->GetActorLocation())/SizeCm);
				if ((Q-Berth(Entry.PilotSide)).Size()<.005) { Entry.WasMoored=true; }
				if (Entry.WasMoored && Q.X>BerthX+.006) { Entry.Leaving=true; }
				if (Q.X<.14 || Q.X>.90 || FMath::Abs(Q.Y)>.128 || FMath::Abs(Q.Z-Mid)>.08)
				{
					Entry.Pilot.Reset();
				}
			}
		}
		auto Check = [&](AActor* Ship)
		{
			const FVector P = GetActorTransform().InverseTransformPosition(Ship->GetActorLocation()) / SizeCm;
			if (P.SizeSquared() > 2.) { return; }
			// (Not only at the doors: the clock may run fast for a ship at rest, and the entrance would swing away from one lined up
			// with it, or the cradles through one that lies between the bays.)
			bHoldRotation |= SlonkDock::InHarbour(P);
			// One that is moored keeps no doors open. She keeps her berth.
			const auto* Craft=Cast<AStarshipPawn>(Ship);
			if (Craft && Craft->Movement && Craft->Movement->bMoored) { return; }
			for (int32 I=0; I<Ports; ++I)
			{
				const FVector Q = Bearing(I).UnrotateVector(P);
				Waiting[I] |= LiesOff(Q);
				Approach[I] |= InApproach(Q);
				Occupied[I] |= InThreshold(Q);
				auto& Entry=Traffic[I];
				Meeting[I] |= (LiesOff(Q) || InApproach(Q)) && Entry.Lane.Meets(Q.X);
				if (!InApproach(Q) || Entry.Pilot.IsValid() || Entry.Lane.OwnsChannel()) { continue; }
				auto* Pilot=Cast<AStarshipPawn>(Ship);
				if (!Pilot || !FitsBerths(*Pilot)) { continue; }
				Entry.Pilot=Pilot;
				Entry.WasMoored=false;
				Entry.Leaving=false;
				// While the service ship is away, keep its next berth free.
				Entry.PilotSide=Entry.Lane.ReservedSide() ? -Entry.Lane.Side : Entry.Lane.Side;
				UE_LOG(LogTemp,Display,TEXT("Spacedock %s assigned bay %02d side %d to %s"),
					*GetDisplayName(),I+1,Entry.PilotSide,*Pilot->GetName());
			}
		};
		// Check unpossessed craft too, including the mothership during shuttle flight.
		for (TActorIterator<AStarshipPawn> It(GetWorld()); It; ++It) { Check(*It); }
		for (TActorIterator<AProceduralStarship> It(GetWorld()); It; ++It) { Check(*It); }
		for (int32 I=0; I<Ports; ++I)
		{
			FGate& Gate = Gates[I];
			const double Old = Gate.Aperture;
			auto& Entry=Traffic[I];
			// A service vessel does not set out, nor come in, while a ship is in the lane or lies off it. One under way gives way to a ship
			// in front of her, and goes on before one behind: standing still in the channel, each would wait for the other.
			const bool bHeld=!Entry.Lane.OwnsChannel() && (Approach[I] || Occupied[I] || Waiting[I] || Entry.Pilot.IsValid());
			if (Meeting[I]) { Entry.Lane.Yield(Seconds); }
			else { Entry.Lane.Advance(Seconds,bHeld,Old>=1.); }
			Gate.Step(Seconds, Approach[I] || Entry.Lane.OwnsChannel(), Occupied[I]);
			if (!IsHidden() && Seconds>0.) { PositionTraffic(I); }
			bHoldRotation |= Gate.Aperture > 0 || Approach[I] || Occupied[I];
			if (Old == Gate.Aperture) { continue; }
			for (int32 J=0; J<2; ++J)
			{
				Leaves[2*I+J]->SetRelativeLocation(LocalPoint(I, SizeCm, {LeafX,(2*J-1)*Gate.Offset(),Mid}));
			}
		}
	}
	if (!bHoldRotation && !FMath::IsNearlyZero(SpinDegPerSec))
	{
		AddActorLocalRotation(FRotator(0.f, SpinDegPerSec * Seconds, 0.f));
	}
}
