#include "ShuttlecraftPawn.h"
#include "ShipSystemsComponent.h"
#include "ScienceScannerComponent.h"
#include "Components/BoxComponent.h"
#include "Components/DynamicMeshComponent.h"
#include "GeometryScript/MeshNormalsFunctions.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "MeshPrims.h"
#include "RcsThrusterComponent.h"
#include "RunningLightsComponent.h"
#include "ShieldComponent.h"
#include "ShipInterior.h"
#include "Camera/CameraComponent.h"
#include "SlonkMaterials.h"
#include "StarshipMovementComponent.h"
#include "StarshipWeaponsComponent.h"
#include "UDynamicMesh.h"
#include "WarpDriveComponent.h"
#include "BridgeInteriorComponent.h"
#include "PersonPawn.h"

namespace
{
	UDynamicMeshComponent* MakeShuttlePart(AActor* Owner, const TCHAR* Name, USceneComponent* Parent)
	{
		UDynamicMeshComponent* C = Owner->CreateDefaultSubobject<UDynamicMeshComponent>(Name);
		C->SetupAttachment(Parent);
		C->SetMobility(EComponentMobility::Movable);
		C->SetGenerateOverlapEvents(false);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->CastShadow = true;
		C->bCastDynamicShadow = true;
		C->bAffectDistanceFieldLighting = false;
		return C;
	}

	void FinishShuttlePart(UDynamicMeshComponent* C, UDynamicMesh* Scratch)
	{
		if (!C || !Scratch) { return; }
		FGeometryScriptCalculateNormalsOptions NO;
		UGeometryScriptLibrary_MeshNormalsFunctions::RecomputeNormals(Scratch, NO);
		C->GetDynamicMesh()->SetMesh(MoveTemp(Scratch->GetMeshRef()));
		C->NotifyMeshUpdated();
	}

	UMaterialInstanceDynamic* GlowMID(UObject* Outer, const FLinearColor& Color, float Intensity)
	{
		UMaterialInterface* Mat = SlonkMaterials::LoadOrFallback(TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(SlonkMaterials::GlowPath)), TEXT("Glow"), false);
		if (!Mat) { return nullptr; }
		UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Mat, Outer);
		M->SetVectorParameterValue(TEXT("GlowColor"), Color);
		M->SetScalarParameterValue(TEXT("Intensity"), Intensity);
		return M;
	}
}

AShuttlecraftPawn::AShuttlecraftPawn()
{
	// The bay's 7.1 m shuttle (nose at +3.5 m, stern at -3.6 m, pods to 1.95 m each side, roof pod at 2.7 m, on
	// skids 1.5 m under the pawn's origin); the procedural 9.6 m boat stands in when the model is missing.
	ShipLengthMeters = 7.2f;
	ShipWidthMeters = 4.0f;
	ShipHeightMeters = 2.8f;
	// Her rooms are laid out as the Enterprise's are, at her own size: so the place of the tubes, which she has not, is to be at it too.
	TorpedoTubeCentre *= GetShipLengthCm() / 30500.0;
	bAutoScaleMesh = false;
	ShuttleMesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Game/Slonk/Rooms/VI/SM_RoomBayShuttle_VI.SM_RoomBayShuttle_VI")));
	if (ShipMesh)
	{
		ShipMesh->SetStaticMesh(nullptr);
	}
	HullPart = MakeShuttlePart(this, TEXT("HullPart"), CollisionBox);
	GlowPart = MakeShuttlePart(this, TEXT("GlowPart"), CollisionBox);
	WarmPart = MakeShuttlePart(this, TEXT("WarmPart"), CollisionBox);
	GlassPart = MakeShuttlePart(this, TEXT("GlassPart"), CollisionBox);

	// Flight: a few kilometres a second flat out, agile, and quick to answer the throttle: eight g with a three
	// second response, so a tap shows at once and a full stop from top speed takes a dozen seconds, not four
	// minutes. The RCS moves it at docking pace; near the ground it climbs and sinks at a few metres a second.
	if (Movement)
	{
		Movement->FullImpulseSpeed = 5.0e5;
		Movement->ImpulseAcceleration = 8.0e3;
		Movement->SpeedResponseSeconds = 3.f;
		Movement->VerticalRateScale = 0.3f;
		Movement->ThrottleExponent = 2.f;
		Movement->ReverseThrottleLimit = 0.3;
		Movement->MaxPitchRate = 60.f;
		Movement->MaxYawRate = 60.f;
		Movement->MaxRollRate = 90.f;
		Movement->AngularResponse = 5.f;
		Movement->VerticalThrustFraction = 0.02f;
		Movement->ThrusterMaxSpeed = 3.0e3;
		Movement->GroundClearanceCm = 150.0;
		Movement->bCanLand = true;
		Movement->LandingSpeedCm = 600.0;
	}
	if (WarpDrive)
	{
		WarpDrive->bEnabled = false;
	}
	if (Scanner)
	{
		// Short-range sensors: worlds from two radii, vessels from 50 km, but quicker once there.
		Scanner->WorldRangeRadii = 2.f;
		Scanner->VesselRangeCm = 5.0e6;
		Scanner->SpeedFactor = 1.5f;
	}
	if (Weapons)
	{
		Weapons->MaxFiringBanks = 1;
		Weapons->PhaserDamagePerSecond = 6.f;
		Weapons->TorpedoTubeOffsets.Reset();
	}
	MaxShieldStrength = 25.f;
	ShieldStrength = 25.f;

	// Cameras: the chase view a little further out in hull lengths, the "bridge" view at the pilot's eyes behind
	// the model's windscreen (which slopes from 1.7 m to 3.25 m ahead of the bay's centre, 1.6 to 2.4 m up).
	ChaseDistanceFactor = 2.6f;
	ChaseHeightFactor = 0.32f;
	BridgeCameraOffset = FVector(-20.0, 0.0, 45.0);
	BridgeFOV = 95.f;
	CinematicDistanceFactor = 3.f;
	ShuttleBayOffset = FVector::ZeroVector;
	// A two-seat boat: no crew to count, no sickbay, no magazine. Repairs, orders and the alert state still work.
	if (Systems)
	{
		Systems->bCrewModel = false;
		Systems->Crew.Complement = 2; Systems->Crew.Fit = 2.f; Systems->Crew.SickbayBeds = 0;
		Systems->Stores.TorpedoCapacity = 0;
	}
}

void AShuttlecraftPawn::BeginPlay()
{
	// No bridge set inside a shuttle: drop the component before it builds itself.
	if (BridgeInterior)
	{
		BridgeInterior->DestroyComponent();
		BridgeInterior = nullptr;
	}
	Super::BeginPlay();
	BuildHull();
	SetCameraMode(GetCameraMode());
	MarkFarShadowCasters();   // the hull is built after the base marked its parts
	SlonkMaterials::KeepDecalsOff(*this);
}

void AShuttlecraftPawn::BuildHull()
{
	if (UStaticMesh* Mesh = ShuttleMesh.LoadSynchronous())
	{
		HullMesh = NewObject<UStaticMeshComponent>(this, TEXT("HullMesh"));
		HullMesh->SetupAttachment(CollisionBox);
		HullMesh->SetStaticMesh(Mesh);
		HullMesh->SetMobility(EComponentMobility::Movable);
		HullMesh->SetRelativeLocation(ModelOffset());
		HullMesh->SetGenerateOverlapEvents(false);
		HullMesh->bAffectDistanceFieldLighting = false;
		HullMesh->CastShadow = true;
		HullMesh->bCastDynamicShadow = true;
		// The model's own triangles (imported complex) are what the boots meet on her roof and skids.
		HullMesh->SetCollisionObjectType(ECC_WorldDynamic);
		HullMesh->SetCollisionResponseToAllChannels(ECR_Ignore);
		HullMesh->SetCollisionResponseToChannel(APersonPawn::BootsChannel, ECR_Block);
		HullMesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		HullMesh->RegisterComponent();
		// The lit slots (pod glow, strips, the beacon) by the set's own binding; the hull keeps its imported white.
		if (Interior) { Interior->BindSlots(HullMesh); }
		return;
	}
	UE_LOG(LogTemp, Warning, TEXT("Shuttle: %s missing, flying the procedural hull"), *ShuttleMesh.ToString());
	BuildProceduralHull();
}

void AShuttlecraftPawn::BuildProceduralHull()
{
	using namespace SlonkMesh;
	UDynamicMesh* HM = NewObject<UDynamicMesh>(this);
	UDynamicMesh* GM = NewObject<UDynamicMesh>(this);
	UDynamicMesh* WM = NewObject<UDynamicMesh>(this);
	UDynamicMesh* XM = NewObject<UDynamicMesh>(this);

	// Hull (material 0), accents (material 1). Pawn space: nose +X, up +Z, origin mid-ship; cm.
	CurrentMaterialID() = 0;
	{
		// Fuselage: the side silhouette, extruded across the beam. Sloped windscreen forward, flat roof, a short
		// tumblehome at the stern.
		TArray<FVector2D> Side = { {-400.f, -95.f}, {280.f, -95.f}, {400.f, -30.f}, {400.f, 55.f}, {330.f, 120.f}, {-370.f, 120.f}, {-400.f, 80.f} };
		Extrude(HM, FVector::ZeroVector, FVector::ForwardVector, FVector::UpVector, Side, 260.f);
		Box(HM, FVector(-60.f, 0.f, 128.f), FVector(520.f, 160.f, 20.f));           // roof fairing
		Ellipsoid(HM, FVector(130.f, 0.f, 138.f), FVector(32.f, 32.f, 12.f));       // sensor dome
		for (float S : { -1.f, 1.f })
		{
			CapsuleX(HM, FVector(-350.f, S * 235.f, 5.f), 640.f, 42.f);            // nacelle
		}
	}
	CurrentMaterialID() = 1;
	for (float S : { -1.f, 1.f })
	{
		Box(HM, FVector(-40.f, S * 150.f, -45.f), FVector(700.f, 50.f, 110.f));    // side sponson
		Box(HM, FVector(-40.f, S * 195.f, 10.f), FVector(240.f, 50.f, 24.f));      // nacelle pylon
		Box(HM, FVector(-30.f, S * 95.f, -120.f), FVector(480.f, 28.f, 50.f));     // skid
	}
	Box(HM, FVector(330.f, 0.f, -120.f), FVector(70.f, 70.f, 50.f));              // nose pad
	Box(HM, FVector(-402.f, 0.f, 20.f), FVector(8.f, 200.f, 110.f));              // stern plate round the exhaust

	// Glow: the nacelle grilles (blue), the bussard caps and impulse exhaust (warm), the lit cockpit glass.
	CurrentMaterialID() = 0;
	for (float S : { -1.f, 1.f })
	{
		Box(GM, FVector(-110.f, S * (235.f - 40.f), 5.f), FVector(360.f, 6.f, 28.f));
		Box(GM, FVector(-110.f, S * (235.f + 40.f), 5.f), FVector(360.f, 6.f, 28.f));
		Ellipsoid(WM, FVector(300.f, S * 235.f, 5.f), FVector(40.f, 44.f, 44.f));
	}
	Box(WM, FVector(-404.f, 0.f, 30.f), FVector(6.f, 110.f, 36.f));
	// Windscreen: a pane lying in the sloped nose face, pushed a hair proud of it.
	Box(XM, FVector(366.5f, 0.f, 89.f), FVector(88.f, 190.f, 3.f), FRotator(-43.f, 0.f, 0.f));
	for (float S : { -1.f, 1.f })
	{
		Box(XM, FVector(170.f, S * 131.5f, 70.f), FVector(70.f, 3.f, 30.f));
		Box(XM, FVector(60.f, S * 131.5f, 70.f), FVector(70.f, 3.f, 30.f));
	}

	FinishShuttlePart(HullPart, HM);
	// The hull answers the Boots channel per triangle, so a person can stand on the roof.
	HullPart->SetCollisionObjectType(ECC_WorldDynamic);
	HullPart->SetCollisionResponseToAllChannels(ECR_Ignore);
	HullPart->SetCollisionResponseToChannel(ECC_GameTraceChannel1, ECR_Block);
	HullPart->SetComplexAsSimpleCollisionEnabled(true, true);
	HullPart->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	FinishShuttlePart(GlowPart, GM);
	FinishShuttlePart(WarmPart, WM);
	FinishShuttlePart(GlassPart, XM);

	if (UMaterialInterface* Hull = SlonkMaterials::LoadOrFallback(TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(SlonkMaterials::HullPath)), TEXT("Hull"), true))
	{
		auto Make = [&](const FLinearColor& C)
		{
			UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Hull, this);
			M->SetVectorParameterValue(TEXT("HullColor"), C);
			M->SetScalarParameterValue(TEXT("PanelScale"), 400.f / GetShipLengthCm());
			M->SetScalarParameterValue(TEXT("Roughness"), 0.55f);
			M->SetScalarParameterValue(TEXT("Metallic"), 0.1f);
			return M;
		};
		HullMID = Make(HullColor);
		AccentMID = Make(AccentColor);
		HullPart->ConfigureMaterialSet({ HullMID.Get(), AccentMID.Get() });
	}
	GrilleMID = GlowMID(this, GrilleColor, GrilleGlow);
	BussardMID = GlowMID(this, BussardColor, BussardGlow);
	GlassMID = GlowMID(this, GlassColor, GlassGlow);
	if (GrilleMID) { GlowPart->ConfigureMaterialSet({ GrilleMID.Get() }); }
	if (BussardMID) { WarmPart->ConfigureMaterialSet({ BussardMID.Get() }); }
	if (GlassMID) { GlassPart->ConfigureMaterialSet({ GlassMID.Get() }); }
}

void AShuttlecraftPawn::SetupRunningLights()
{
	if (!RunningLights) { return; }
	using RL = URunningLightsComponent;
	TArray<FRunningLight> Lights;
	if (ShuttleMesh.LoadSynchronous())
	{
		// Type-4 lens centres measured on SM_RoomBayShuttle_VI in mesh centimetres.
		// Keep the running lights in the same frame as the pods and roof when the hull is offset for flight.
		const FVector Offset = ModelOffset();
		RunningLights->MinAngularRadius = .0015f;
		RunningLights->MaxRadiusCm = 6.f;
		Lights.Add(FRunningLight(Offset + FVector(231., -246., 25.), RL::PortRed(), ERunningLightMode::Blink, 1.3f, 0.f, 3.5f));
		Lights.Add(FRunningLight(Offset + FVector(231., 246., 25.), RL::StarboardGreen(), ERunningLightMode::Blink, 1.3f, 0.f, 3.5f));
		Lights.Add(FRunningLight(Offset + FVector(204., 0., 265.), RL::StrobeWhite(), ERunningLightMode::Blink, 1.9f, 0.5f, 3.f));
		Lights.Add(FRunningLight(Offset + FVector(-195., 0., 274.5), RL::StrobeWhite(), ERunningLightMode::Blink, 1.9f, 0.f, 3.f));
	}
	else
	{
		Lights.Add(FRunningLight(FVector(150.f, -177.f, 10.f), RL::PortRed(), ERunningLightMode::Blink, 1.3f, 0.f, 6.f));
		Lights.Add(FRunningLight(FVector(150.f, 177.f, 10.f), RL::StarboardGreen(), ERunningLightMode::Blink, 1.3f, 0.f, 6.f));
		Lights.Add(FRunningLight(FVector(-60.f, 0.f, 140.f), RL::StrobeWhite(), ERunningLightMode::Blink, 1.9f, 0.5f, 6.f));
		Lights.Add(FRunningLight(FVector(-405.f, 0.f, 95.f), RL::StrobeWhite(), ERunningLightMode::Blink, 1.9f, 0.f, 5.f));
	}
	RunningLights->SetLights(Lights);
}

void AShuttlecraftPawn::SetupThrusters()
{
	if (!Thrusters) { return; }
	// Four corner packages (out, up, down) plus fore and aft pairs, all on the sponsons and nose and stern plates.
	TArray<FRcsNozzle> Nozzles;
	if (ShuttleMesh.LoadSynchronous())
	{
		// On the Type-4 model (pawn z = set z - 150): pairs on the pods' outer faces at their ends, on the roof deck
		// and under the chines, and on the nose and the aft door's frame.
		for (float FX : { -330.f, 30.f })
		{
			for (float S : { -1.f, 1.f })
			{
				Nozzles.Add(FRcsNozzle(FVector(FX, S * 242.f, -75.f), FVector(0.f, S, 0.f), 0.7f));
				Nozzles.Add(FRcsNozzle(FVector(FX, S * 60.f, 106.f), FVector::UpVector, 0.6f));
				Nozzles.Add(FRcsNozzle(FVector(FX, S * 70.f, -96.f), FVector::DownVector, 0.6f));
			}
		}
		for (float S : { -1.f, 1.f })
		{
			Nozzles.Add(FRcsNozzle(FVector(366.f, S * 45.f, -38.f), FVector::ForwardVector, 0.6f));
			Nozzles.Add(FRcsNozzle(FVector(-380.f, S * 60.f, -5.f), FVector::BackwardVector, 0.6f));
		}
	}
	else
	{
		for (float FX : { -330.f, 300.f })
		{
			for (float S : { -1.f, 1.f })
			{
				Nozzles.Add(FRcsNozzle(FVector(FX, S * 176.f, -20.f), FVector(0.f, S, 0.f), 0.8f));
				Nozzles.Add(FRcsNozzle(FVector(FX, S * 120.f, 121.f), FVector::UpVector, 0.7f));
				Nozzles.Add(FRcsNozzle(FVector(FX, S * 120.f, -101.f), FVector::DownVector, 0.7f));
			}
		}
		for (float S : { -1.f, 1.f })
		{
			Nozzles.Add(FRcsNozzle(FVector(401.f, S * 70.f, 10.f), FVector::ForwardVector, 0.7f));
			Nozzles.Add(FRcsNozzle(FVector(-407.f, S * 70.f, -30.f), FVector::BackwardVector, 0.7f));
		}
	}
	Thrusters->PlumeLength = GetShipLengthCm() * 0.06f;
	Thrusters->PlumeWidth = GetShipLengthCm() * 0.025f;
	Thrusters->SetNozzles(Nozzles);
}

void AShuttlecraftPawn::SetupWeaponBanks()
{
	if (!Weapons) { return; }
	// One emitter under the nose, covering ahead.
	Weapons->PhaserBanks = { ShuttleMesh.LoadSynchronous()
		? FPhaserBank(TEXT("Nose"), FVector(196.0, 0.0, -60.0), FVector(1.0, 0.0, -0.15))     // under the model's nose lamp
		: FPhaserBank(TEXT("Nose"), FVector(395.0, 0.0, -60.0), FVector(1.0, 0.0, -0.15)) };
	Weapons->TorpedoTubeOffsets.Reset();
}

void AShuttlecraftPawn::SetCameraMode(EStarshipCameraMode Mode)
{
	Super::SetCameraMode(Mode);
	// Out of the pilot's seat the hull is in the way of the view: hide it, as the starship hides its saucer.
	const bool bShow = Mode != EStarshipCameraMode::Bridge;
	for (UDynamicMeshComponent* P : { HullPart.Get(), GlowPart.Get(), WarmPart.Get(), GlassPart.Get() })
	{
		if (P) { P->SetVisibility(bShow); }
	}
	if (HullMesh) { HullMesh->SetVisibility(bShow, true); }
	if (Thrusters) { Thrusters->SetVisibility(bShow, true); }
}

void AShuttlecraftPawn::BeginLaunch(AStarshipPawn* Ship)
{
	Mothership = Ship;
	SetPhase(EShuttlePhase::Launching);
	RideWith(Ship);
	// The lit slots take the mothership's set materials (the shuttle's own interior never builds any).
	if (HullMesh && Ship->Interior) { Ship->Interior->BindSlots(HullMesh); }
	// The launch is filmed: the bay's camera takes the lift and the slide out, then the fantail's as she clears.
	BayShot = -1;
	SetCameraMode(EStarshipCameraMode::Bay);
	// Possession can query the camera before the first shuttle tick.
	UpdateBayCamera(0.f);
}

bool AShuttlecraftPawn::UpdateBayCamera(float DeltaTime)
{
	AStarshipPawn* Ship = Mothership.Get();
	if (!Ship || Phase == EShuttlePhase::Flying) { return false; }
	const FTransform ShipT = Ship->GetActorTransform();
	const FVector Local = ShipT.InverseTransformPosition(GetActorLocation());
	// Two fixed vantage points in the ship's frame, neither with anything between it and the shuttle: high in the
	// bay's forward port corner below the roof truss looking aft through the door, and astern of the fantail off the
	// port quarter at the door's height, which she passes close by on the way out and in. The cut is where her
	// centre crosses the door's axis plane.
	FVector BayC(-5030.0, 0.0, -1676.0), BayH(1300.0, 800.0, 270.0);
	if (Ship->Interior) { Ship->Interior->GetRoomBox(EShipRoom::ShuttleBay, BayC, BayH); }
	const FVector Door = Ship->ShuttleBayOffset;
	const double AxisX = Ship->BayDoorPivot.X;
	const int32 Shot = Local.X > AxisX - 100.0 ? 0 : 1;
	const FVector Eye = Shot == 0
		? FVector(BayC.X + FMath::Min(BayH.X, 1300.0) - 120.0, -(BayH.Y - 300.0), BayC.Z - BayH.Z + 320.0)
		: FVector(Door.X - 3200.0, -900.0, Door.Z + 350.0);
	const FVector EyeW = ShipT.TransformPosition(Eye);
	const FVector Aim = GetActorLocation() + ShipT.GetUnitAxis(EAxis::Z) * 60.0;
	const FVector Dir = (Aim - EyeW).GetSafeNormal();
	const FRotator Want = FRotationMatrix::MakeFromXZ(Dir, ShipT.GetUnitAxis(EAxis::Z)).Rotator();
	// Frame the craft at about a third of the height, wide when she is close, never past the chase lens.
	const double Dist = FVector::Dist(EyeW, Aim);
	const float WantFOV = FMath::Clamp(2.f * FMath::RadiansToDegrees(FMath::Atan(1250.0 / FMath::Max(Dist, 300.0))), 30.f, 75.f);
	const bool bCut = Shot != BayShot;
	BayShot = Shot;
	const FRotator Rot = bCut ? Want : FMath::RInterpTo(CinematicCamera->GetComponentRotation(), Want, DeltaTime, 7.f);
	BayFOV = bCut ? WantFOV : FMath::FInterpTo(BayFOV, WantFOV, DeltaTime, 3.f);
	CinematicCamera->SetWorldLocationAndRotation(EyeW, Rot);
	CinematicCamera->SetFieldOfView(BayFOV);
	return true;
}

void AShuttlecraftPawn::SetPhase(EShuttlePhase NewPhase)
{
	Phase = NewPhase;
	PhaseTime = 0.f;
	DockStep = 0;
	// The filmed slides are over: back to the pilot's own chase view.
	if (Phase == EShuttlePhase::Flying && GetCameraMode() == EStarshipCameraMode::Bay) { SetCameraMode(EStarshipCameraMode::Chase); }
	// The bay slides are kinematic: the flight model sits out until the shuttle is clear.
	if (Movement)
	{
		Movement->SetComponentTickEnabled(Phase == EShuttlePhase::Flying);
		if (Phase != EShuttlePhase::Flying)
		{
			Movement->SetThrottle(0.0);
			Movement->ClearOrbitHold();
			Movement->ClearTerrainFollow();
		}
	}
}

double AShuttlecraftPawn::DistanceToBay() const
{
	const AStarshipPawn* Ship = Mothership.Get();
	return Ship ? FVector::Dist(GetActorLocation(), Ship->GetShuttleBayTransform().GetLocation()) : -1.0;
}

void AShuttlecraftPawn::ToggleShuttle()
{
	RequestDock();
}

bool AShuttlecraftPawn::RequestDock()
{
	AStarshipPawn* Ship = Mothership.Get();
	if (!Ship)
	{
		ScreenMessage(TEXT("No ship to dock with"), FColor::Orange);
		return false;
	}
	if (Phase != EShuttlePhase::Flying)
	{
		return false;
	}
	const double Dist = DistanceToBay();
	if (Dist > DockRangeCm)
	{
		ScreenMessage(FString::Printf(TEXT("Dock: the bay is %.0f m away; close to within %.0f m astern of the %s"), Dist / 100.0, DockRangeCm / 100.0, *Ship->GetCraftName()), FColor::Orange);
		return false;
	}
	const double RelSpeed = Movement && Ship->Movement ? (Movement->Velocity - Ship->Movement->Velocity).Size() : 0.0;
	if (RelSpeed > DockMaxSpeedCm)
	{
		ScreenMessage(FString::Printf(TEXT("Dock: slow to under %.0f m/s relative to the ship (now %.0f m/s)"), DockMaxSpeedCm / 100.0, RelSpeed / 100.0), FColor::Orange);
		return false;
	}
	if (Movement && Movement->bLanded) { Movement->TakeOff(); }
	Ship->OpenBayDoors(true);
	SetPhase(EShuttlePhase::Docking);
	RideWith(Ship);
	DockLocal = Ship->GetActorTransform().InverseTransformPosition(GetActorLocation());
	ScreenMessage(TEXT("Docking: approach under the bay's control"), FColor::Cyan);
	return true;
}

bool AShuttlecraftPawn::CanStepOutside(FString& Reason) const
{
	if (Phase != EShuttlePhase::Flying) { Reason = TEXT("wait until the shuttle is clear of the bay"); return false; }
	if (Movement && !Movement->bLanded && Movement->GetSpeed() > 500.0) { Reason = TEXT("set down, or come to a stop, first"); return false; }
	return true;
}

FTransform AShuttlecraftPawn::GetAirlockTransform() const
{
	// Beside the port door, feet at ground level when the skids are down (the hull sits GroundClearance above
	// the ground), standing the way the shuttle stands.
	const FTransform T = GetActorTransform();
	const double Drop = Movement ? Movement->GroundClearanceCm : 150.0;
	// The Type-4 model's port door is 1 m forward of her centre (x 0.55..1.45) with its step out to 1.8 m, and the
	// port pod runs aft of it (x -3.5..0.5, out to 2.4 m): stand abreast of the door, forward of the pod, 0.6 m
	// out from the step. The primitive boat's door is at the origin.
	const FVector Beside = UsesModel() ? FVector(120.0, -240.0, 0.0) : FVector(0.0, -330.0, 0.0);
	const FVector Pos = T.TransformPosition(Beside + FVector(0.0, 0.0, -Drop + APersonPawn::HalfHeightCm));
	const FQuat Rot = FRotationMatrix::MakeFromZX(GetActorUpVector(), -GetActorRightVector()).ToQuat();
	return FTransform(Rot, Pos);
}

bool AShuttlecraftPawn::HandleCraftCommand(const FString& Op, const TArray<FString>& Args)
{
	if (Op == TEXT("dock") || Op == TEXT("shuttle"))
	{
		RequestDock();
		return true;
	}
	return Super::HandleCraftCommand(Op, Args);
}

void AShuttlecraftPawn::Tick(float DeltaTime)
{
	// The slides place the craft in the mothership's frame first, so the cameras (Super) frame her where she is
	// this frame, not where she was: a ship holding orbit moves kilometres a second, and filmed from a frame
	// behind she was out of shot.
	switch (Phase)
	{
	case EShuttlePhase::Launching: TickLaunch(DeltaTime); break;
	case EShuttlePhase::Docking: TickDock(DeltaTime); break;
	default: break;
	}
	Super::Tick(DeltaTime);
}

void AShuttlecraftPawn::RideWith(AStarshipPawn* Ship)
{
	// Everything in the sequences is measured in the ship's frame, so the shuttle must tick after the ship has
	// moved, and carry the ship's velocity so the movement integration between the two agrees with the placement.
	AddTickPrerequisiteActor(Ship);
	if (Movement && Ship->Movement) { Movement->Velocity = Ship->Movement->Velocity; }
}

void AShuttlecraftPawn::TickLaunch(float DeltaTime)
{
	AStarshipPawn* Ship = Mothership.Get();
	if (!Ship)
	{
		SetPhase(EShuttlePhase::Flying);
		return;
	}
	PhaseTime += DeltaTime;
	RideWith(Ship);
	const FTransform Bay = Ship->GetShuttleBayTransform();
	const FTransform Park = Ship->GetShuttleParkTransform();
	// The lift: from the landing box up to the door's height, straight above the park spot.
	const FVector Up = Bay.GetRotation().GetUpVector();
	const FVector Lifted = Park.GetLocation() + Up * FVector::DotProduct(Bay.GetLocation() - Park.GetLocation(), Up);
	if (DockStep == 0)
	{
		// Off the deck while the clamshell opens; hold at the door's height until it has.
		const float T = FMath::Clamp(PhaseTime / 2.5f, 0.f, 1.f);
		const float Ease = T * T * (3.f - 2.f * T);
		SetActorLocationAndRotation(FMath::Lerp(Park.GetLocation(), Lifted, Ease), Park.GetRotation(), false, nullptr, ETeleportType::TeleportPhysics);
		if (T >= 1.f && Ship->AreBayDoorsOpen()) { DockStep = 1; PhaseTime = 0.f; }
		return;
	}
	if (DockStep == 1)
	{
		// Backing out: aft through the throat to the door at a crawl.
		const double Dist = FVector::Dist(Lifted, Bay.GetLocation());
		const double Along = FMath::Min((double)PhaseTime * TaxiSpeedCm, Dist);
		SetActorLocationAndRotation(FMath::Lerp(Lifted, Bay.GetLocation(), Dist > 1.0 ? Along / Dist : 1.0), Park.GetRotation(), false, nullptr, ETeleportType::TeleportPhysics);
		if (Along >= Dist - 1.0) { DockStep = 2; PhaseTime = 0.f; }
		return;
	}
	// Out through the door and straight astern, tail first, picking up to bay speed over the first second; once
	// she is clear of the fantail she turns on the spot through the next three seconds to face the way she is
	// going, and flies off nose first.
	const float Run = BaySpeedCm * FMath::Max(PhaseTime - 0.5f * FMath::Min(PhaseTime, 1.f), 0.f);
	const float Turn = FMath::Clamp((PhaseTime - 1.5f) / 3.f, 0.f, 1.f);
	const FQuat Heading = FQuat::Slerp(Park.GetRotation(), Bay.GetRotation(), Turn * Turn * (3.f - 2.f * Turn));
	SetActorLocationAndRotation(Bay.TransformPosition(FVector(Run, 0.f, 0.f)), Heading, false, nullptr, ETeleportType::TeleportPhysics);
	if (Run >= BayRunCm)
	{
		SetPhase(EShuttlePhase::Flying);
		if (Movement)
		{
			Movement->Velocity = Bay.GetUnitAxis(EAxis::X) * BaySpeedCm + (Ship->Movement ? Ship->Movement->Velocity : FVector::ZeroVector);
		}
		ScreenMessage(TEXT("Shuttle clear of the bay. C docks again within 500 m of it; set down on a planet by easing onto the ground."), FColor::Cyan, 10.f);
		Ship->OpenBayDoors(false);
	}
}

void AShuttlecraftPawn::TickDock(float DeltaTime)
{
	AStarshipPawn* Ship = Mothership.Get();
	if (!Ship)
	{
		SetPhase(EShuttlePhase::Flying);
		return;
	}
	PhaseTime += DeltaTime;
	RideWith(Ship);
	const FTransform Bay = Ship->GetShuttleBayTransform();
	const FQuat Facing = Bay.GetRotation() * FQuat(FVector::UpVector, PI); // nose toward the door
	// The approach and the run in are flown in the ship's frame, as a position kept relative to her (DockLocal)
	// and placed from her transform every tick: measured in the world against a ship under way (holding orbit at
	// kilometres a second, or carried with a planet's spin), a 40 m/s approach never arrived.
	const FTransform ShipT = Ship->GetActorTransform();
	FQuat Rot = FQuat::Slerp(GetActorQuat(), Facing, 1.f - FMath::Exp(-1.5f * DeltaTime));
	if (DockStep == 0)
	{
		// To the approach point astern of the door, fast when far, easing in.
		const FVector Goal = ShipT.InverseTransformPosition(Bay.TransformPosition(FVector(BayRunCm, 0.f, 0.f)));
		const FVector To = Goal - DockLocal;
		const double Dist = To.Size();
		const double Speed = FMath::Clamp(Dist / 1.5, 300.0, 4000.0);
		const double Step = FMath::Min(Dist, Speed * DeltaTime);
		DockLocal += To.GetSafeNormal() * Step;
		SetActorLocationAndRotation(ShipT.TransformPosition(DockLocal), Rot, false, nullptr, ETeleportType::TeleportPhysics);
		if (Dist - Step < 50.0 && FMath::RadiansToDegrees(Rot.AngularDistance(Facing)) < 3.f && Ship->AreBayDoorsOpen())
		{
			DockStep = 1;
			// The run in is filmed from the fantail, then from the bay once she is through the door.
			BayShot = -1;
			SetCameraMode(EStarshipCameraMode::Bay);
		}
		return;
	}
	const FVector Door = Bay.GetLocation();
	if (DockStep == 1)
	{
		// Straight in along the bay axis at bay speed, to the door.
		const FVector To = ShipT.InverseTransformPosition(Door) - DockLocal;
		const double Dist = To.Size();
		const double Step = FMath::Min(Dist, (double)BaySpeedCm * DeltaTime);
		DockLocal += To.GetSafeNormal() * Step;
		SetActorLocationAndRotation(ShipT.TransformPosition(DockLocal), Facing, false, nullptr, ETeleportType::TeleportPhysics);
		if (Dist - Step < 20.0) { DockStep = 2; PhaseTime = 0.f; }
		return;
	}
	// Through the throat at a crawl to above the landing box, then down onto it.
	const FTransform Park = Ship->GetShuttleParkTransform();
	const FVector Up = Bay.GetRotation().GetUpVector();
	const FVector Lifted = Park.GetLocation() + Up * FVector::DotProduct(Door - Park.GetLocation(), Up);
	const double Taxi = FVector::Dist(Door, Lifted);
	const double Along = (double)PhaseTime * TaxiSpeedCm;
	if (Along < Taxi)
	{
		SetActorLocationAndRotation(FMath::Lerp(Door, Lifted, Taxi > 1.0 ? Along / Taxi : 1.0), Facing, false, nullptr, ETeleportType::TeleportPhysics);
		return;
	}
	const float T = FMath::Clamp((float)((Along - Taxi) / TaxiSpeedCm) / 2.0f, 0.f, 1.f);
	const float Ease = T * T * (3.f - 2.f * T);
	SetActorLocationAndRotation(FMath::Lerp(Lifted, Park.GetLocation(), Ease), Facing, false, nullptr, ETeleportType::TeleportPhysics);
	if (T >= 1.f)
	{
		Ship->OnShuttleDocked(this);
	}
}
