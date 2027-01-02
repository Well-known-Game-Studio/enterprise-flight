#include "StarshipPawn.h"
#include "HullScarComponent.h"
#include "SlonkTiming.h"
#include "SlonkPerf.h"
#include "WormholeMouth.h"

#include "Camera/CameraComponent.h"
#include "GameFramework/PlayerController.h"
#include "StarshipHUD.h"
#include "PlanetBody.h"
#include "PrecipComponent.h"
#include "FogComponent.h"
#include "LightningComponent.h"
#include "SpringsComponent.h"
#include "Camera/CameraActor.h"
#include "PlanetTerrainComponent.h"
#include "HotGround.h"
#include "IcePlumes.h"
#include "LandModel.h"
#include "LandDetail.h"
#include "PlanetFaunaComponent.h"
#include "StarBody.h"
#include "Nebula.h"
#include "GlassWorld.h"
#include "StarSystem.h"
#include "SpaceVessel.h"
#include "Spacedock.h"
#include "EngineUtils.h"
#include "Misc/DefaultValueHelper.h"
#include "DrawDebugHelpers.h"
#include "SlonkGameMode.h"
#include "SlonkMaterials.h"
#include "UObject/UObjectIterator.h"
#include "FloatingOriginComponent.h"
#include "Engine/BlendableInterface.h"
#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/PostProcessComponent.h"
#include "ShieldComponent.h"
#include "TractorBeamComponent.h"
#include "RunningLightsComponent.h"
#include "RcsThrusterComponent.h"
#include "ShuttlecraftPawn.h"
#include "BayDoors.h"
#include "PersonPawn.h"
#include "ScienceScannerComponent.h"
#include "ScienceLog.h"
#include "StarshipPlayerController.h"
#include "SlonkUIRoot.h"
#include "LcarsPanel.h"
#include "MissionPanel.h"
#include "Missions.h"
#include "Exploration.h"
#include "Impactor.h"
#include "Frontier.h"
#include "Fleet.h"
#include "LcarsPanels.h"
#include "CrewPanel.h"
#include "ContactWatch.h"
#include "DockPilot.h"
#include "CloakContact.h"
#include "Orders.h"
#include "CaptainsVoice.h"
#include "ShipConduct.h"
#include "FleetCompany.h"
#include "SnareComponent.h"
#include "ReadingsComponent.h"
#include "HailPanel.h"
#include "SpaceTraffic.h"
#include "Standing.h"
#include "Visitors.h"
#include "BorgCube.h"
#include "CrewRoster.h"
#include "StarChartPanel.h"
#include "MsdPanel.h"
#include "Kismet/GameplayStatics.h"
#include "Rendering/PositionVertexBuffer.h"
#include "StaticMeshResources.h"
#include "Engine/DamageEvents.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/SpringArmComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "StarshipMovementComponent.h"
#include "StarshipWeaponsComponent.h"
#include "ShipSystemsComponent.h"
#include "UObject/ConstructorHelpers.h"
#include "WarpDriveComponent.h"
#include "WarpStreaksComponent.h"
#include "BridgeInteriorComponent.h"
#include "ConsoleScreens.h"
#include "ShipInterior.h"
#include "CrewWalkers.h"
#include "TransporterEffect.h"
#include "PhotonTorpedo.h"
#include "Camera/PlayerCameraManager.h"
#include "TimerManager.h"
#include "DistantStarsComponent.h"
#include "WarpViewComponent.h"
#include "GameClock.h"
#include "Misc/FileHelper.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "HAL/IConsoleManager.h"
#include "Misc/Paths.h"

// How many stops the ship's camera opens up by among a giant's decks (0 none): its exposure is locked for the bright
// worlds seen from orbit, where a giant's face gives back what its cloud tops do, and inside the decks it was a murk.
static TAutoConsoleVariable<float> CVarGiantDeckAdapt(TEXT("slonk.Giant.DeckAdapt"), 1.3f,
	TEXT("How many stops the ship's camera opens up by among a giant's decks, from their tops down (0 none)"));

AStarshipPawn::AStarshipPawn()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostPhysics; // after movement, before cameras render
	SpawnCollisionHandlingMethod = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;
	BaseEyeHeight = 0.f;

	CollisionBox = CreateDefaultSubobject<UBoxComponent>(TEXT("CollisionBox"));
	SetRootComponent(CollisionBox);
	CollisionBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	CollisionBox->SetCollisionObjectType(ECC_Pawn);
	CollisionBox->SetCollisionResponseToAllChannels(ECR_Block);
	CollisionBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
	CollisionBox->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	CollisionBox->SetCollisionResponseToChannel(ECC_GameTraceChannel1, ECR_Ignore);
	CollisionBox->SetGenerateOverlapEvents(false);
	CollisionBox->SetCanEverAffectNavigation(false);

	ShipMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ShipMesh"));
	ShipMesh->SetupAttachment(CollisionBox);
	// The hull answers only the Boots channel, with its complex (per-triangle) collision, so a person on EVA can
	// stand on it; the flight model keeps sweeping the box, and nothing else ever hits the mesh.
	ShipMesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	ShipMesh->SetCollisionObjectType(ECC_WorldDynamic);
	ShipMesh->SetCollisionResponseToAllChannels(ECR_Ignore);
	ShipMesh->SetCollisionResponseToChannel(ECC_GameTraceChannel1, ECR_Block);
	ShipMesh->SetGenerateOverlapEvents(false);
	ShipMesh->SetMobility(EComponentMobility::Movable);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> HullFinder(TEXT("/Game/Enterprise/1701-a.1701-a"));
	SternHullMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/Slonk/Materials/M_ConstitutionMasked.M_ConstitutionMasked")));
	if (HullFinder.Succeeded())
	{
		ShipMesh->SetStaticMesh(HullFinder.Object);
	}
	// The windows and the dish's glow are laid over the hull, and nothing is laid over a Nanite mesh.
	ShipMesh->bForceDisableNanite = true;

	Movement = CreateDefaultSubobject<UStarshipMovementComponent>(TEXT("Movement"));
	Movement->SetUpdatedComponent(CollisionBox);

	Shield = CreateDefaultSubobject<UShieldComponent>(TEXT("Shield"));
	Shield->SetupAttachment(CollisionBox);
	TractorBeam = CreateDefaultSubobject<UTractorBeamComponent>(TEXT("TractorBeam"));
	RunningLights = CreateDefaultSubobject<URunningLightsComponent>(TEXT("RunningLights"));
	RunningLights->SetupAttachment(CollisionBox);
	Thrusters = CreateDefaultSubobject<URcsThrusterComponent>(TEXT("Thrusters"));
	Thrusters->SetupAttachment(CollisionBox);

	WarpDrive = CreateDefaultSubobject<UWarpDriveComponent>(TEXT("WarpDrive"));
	Weapons = CreateDefaultSubobject<UStarshipWeaponsComponent>(TEXT("Weapons"));
	Scanner = CreateDefaultSubobject<UScienceScannerComponent>(TEXT("Scanner"));
	Systems = CreateDefaultSubobject<UShipSystemsComponent>(TEXT("Systems"));
	Watch = CreateDefaultSubobject<UContactWatchComponent>(TEXT("Watch"));
	Company = CreateDefaultSubobject<UFleetCompanyComponent>(TEXT("Company"));
	DockPilot = CreateDefaultSubobject<UDockPilotComponent>(TEXT("DockPilot"));
	Snares = CreateDefaultSubobject<USnareComponent>(TEXT("Snares"));
	Readings = CreateDefaultSubobject<UReadingsComponent>(TEXT("Readings"));

	// Chase camera on a spring arm. Location lag is deliberately off: at impulse speeds the lag
	// distance would already be kilometres; rotation lag gives the weighty feel instead.
	ChaseArm = CreateDefaultSubobject<USpringArmComponent>(TEXT("ChaseArm"));
	ChaseArm->SetupAttachment(CollisionBox);
	ChaseArm->bDoCollisionTest = false;
	ChaseArm->bUsePawnControlRotation = false;
	ChaseArm->bInheritPitch = true;
	ChaseArm->bInheritYaw = true;
	ChaseArm->bInheritRoll = true;
	ChaseArm->bEnableCameraLag = false;
	ChaseArm->bEnableCameraRotationLag = true;
	ChaseArm->CameraRotationLagSpeed = 4.f;
	ChaseArm->CameraLagMaxTimeStep = 1.f / 30.f;

	ChaseCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("ChaseCamera"));
	ChaseCamera->SetupAttachment(ChaseArm, USpringArmComponent::SocketName);
	ChaseCamera->bUsePawnControlRotation = false;
	ChaseCamera->SetFieldOfView(ChaseFOV);

	BridgeCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("BridgeCamera"));
	BridgeCamera->SetupAttachment(CollisionBox);
	BridgeCamera->bUsePawnControlRotation = false;
	BridgeCamera->SetFieldOfView(BridgeFOV);
	BridgeCamera->SetActive(false);

	BridgeInterior = CreateDefaultSubobject<UBridgeInteriorComponent>(TEXT("BridgeInterior"));
	BridgeInterior->SetupAttachment(CollisionBox);
	BridgeInterior->SetVisibility(false, true);
	Interior = CreateDefaultSubobject<UShipInteriorComponent>(TEXT("Interior"));
	Interior->SetupAttachment(CollisionBox);
	Walkers = CreateDefaultSubobject<UCrewWalkersComponent>(TEXT("CrewWalkers"));
	ShownRoom = EShipRoom::Count;

	DistantStars = CreateDefaultSubobject<UDistantStarsComponent>(TEXT("DistantStars"));
	DistantStars->SetupAttachment(CollisionBox);

	OrbitPivot = CreateDefaultSubobject<USceneComponent>(TEXT("OrbitPivot"));
	OrbitPivot->SetupAttachment(CollisionBox);
	// The pivot turns in the ship's frame: the orbit is about the ship's own up axis and the fixed views sit
	// off its nose, sides, dorsal and ventral. (It used to be absolute, so the orbit was about the world's Z,
	// which is an arbitrary axis for a ship anywhere but the ecliptic.)

	CinematicCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("CinematicCamera"));
	CinematicCamera->SetupAttachment(OrbitPivot);
	CinematicCamera->bUsePawnControlRotation = false;
	CinematicCamera->SetFieldOfView(CinematicFOV);
	CinematicCamera->SetActive(false);

	WarpStreaks = CreateDefaultSubobject<UWarpStreaksComponent>(TEXT("WarpStreaks"));
	WarpStreaks->SetupAttachment(ChaseCamera);

	WarpView = CreateDefaultSubobject<UWarpViewComponent>(TEXT("WarpView"));
	PostProcess = CreateDefaultSubobject<UPostProcessComponent>(TEXT("PostProcess"));
	PostProcess->SetupAttachment(CollisionBox);
	PostProcess->bUnbound = true;
	PostProcess->BlendWeight = 1.f;
	PostProcess->Priority = 10.f;

	StarSphere = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("StarSphere"));
	StarSphere->SetupAttachment(CollisionBox);
	StarSphere->SetUsingAbsoluteRotation(true);
	StarSphere->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	StarSphere->SetGenerateOverlapEvents(false);
	StarSphere->CastShadow = false;
	StarSphere->bCastDynamicShadow = false;
	StarSphere->SetReceivesDecals(false);
	StarSphere->bAffectDistanceFieldLighting = false;
	StarSphere->bAffectDynamicIndirectLighting = false;
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SkyFinder(TEXT("/Engine/EngineSky/SM_SkySphere.SM_SkySphere"));
	if (SkyFinder.Succeeded())
	{
		StarSphere->SetStaticMesh(SkyFinder.Object);
	}
	StarMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/Slonk/Materials/M_Stars.M_Stars")));
	WarpPostProcessMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/Slonk/Materials/M_PP_Warp.M_PP_Warp")));
	HullWindowMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/Slonk/Materials/M_HullWindows.M_HullWindows")));
	HullSkinMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/Slonk/Materials/M_Constitution.M_Constitution")));

	// No hull point lights by default: the nacelle grilles, bussards, deflector and impulse deck glow through the
	// mesh's emissive maps (scaled by the warp drive below), which lights more honestly than point lights placed
	// inside the hull. LightSpecs can still be filled in the editor for a one-off.
	// Saucer (slots 1 and 2) and engineering hull (slot 3) plating: no emissive. Nacelles (slot 4): hot.
	// The glow maps carry the lit windows; this weight shows them without the plating reading as self-lit.
	SlotGlowWeights.Add(TEXT("Constitution_1"), 1.3f);
	SlotGlowWeights.Add(TEXT("Constitution_2"), 1.3f);
	SlotGlowWeights.Add(TEXT("Constitution_3"), 1.3f);
	SlotGlowWeights.Add(TEXT("Constitution_4"), 5.0f);
}

void AStarshipPawn::SetupRunningLights()
{
	if (!RunningLights)
	{
		return;
	}
	const float L = GetShipLengthCm();
	const float W = ShipWidthMeters * 100.f;
	const float H = ShipHeightMeters * 100.f;

	// Hull surface points come from the mesh itself (see ProbeHull), so the fittings sit on the skin whatever mesh is fitted.
	GatherHullVerts();
	auto Probe = [this](const FVector& Dir, const FBox& Region, const FVector& Fallback) -> FVector { return ProbeHull(Dir, Region, Fallback); };
	const FBox All(FVector(-L, -W, -H), FVector(L, W, H));
	const FBox Saucer(FVector(L * 0.1f, -W, -H), FVector(L, W, H));
	const FBox PortNacelle(FVector(-L, -W, H * 0.12f), FVector(L, -W * 0.14f, H));
	const FBox StarboardNacelle(FVector(-L, W * 0.14f, H * 0.12f), FVector(L, W, H));
	const FBox PortNacelleMid(FVector(-L * 0.32f, -W, H * 0.12f), FVector(-L * 0.16f, -W * 0.14f, H));
	const FBox StarboardNacelleMid(FVector(-L * 0.32f, W * 0.14f, H * 0.12f), FVector(-L * 0.16f, W, H));
	const FBox Secondary(FVector(-L * 0.45f, -W * 0.13f, -H), FVector(L * 0.05f, W * 0.13f, H * 0.05f));

	using RL = URunningLightsComponent;
	// Bulbs are small fittings, not spheres stuck on the hull: 15 cm in radius on a 305 m ship (at 37 the one over the shuttle bay hid half her
	// name from alongside). They grow with distance, so they read from afar.
	const float Bulb = L * 0.0005f;
	const float Strobe = 1.9f;
	const float Blink = 1.3f;
	TArray<FRunningLight> Lights;
	Lights.Add(FRunningLight(Probe(FVector(0, -1, 0), Saucer, FVector(L * 0.2f, -W * 0.5f, H * 0.1f)), RL::PortRed(), ERunningLightMode::Blink, Blink, 0.f, Bulb * 1.3f));
	Lights.Add(FRunningLight(Probe(FVector(0, 1, 0), Saucer, FVector(L * 0.2f, W * 0.5f, H * 0.1f)), RL::StarboardGreen(), ERunningLightMode::Blink, Blink, 0.f, Bulb * 1.3f));
	Lights.Add(FRunningLight(Probe(FVector(1, 0, 0), All, FVector(L * 0.5f, 0.f, H * 0.1f)), RL::StrobeWhite(), ERunningLightMode::Strobe, Strobe, 0.f, Bulb * 1.2f));
	Lights.Add(FRunningLight(Probe(FVector(0, 0, 1), Saucer, FVector(L * 0.2f, 0.f, H * 0.5f)), RL::StrobeWhite(), ERunningLightMode::Strobe, Strobe, 0.5f, Bulb * 1.2f));
	Lights.Add(FRunningLight(Probe(FVector(0, 0, -1), Saucer, FVector(L * 0.2f, 0.f, -H * 0.1f)), RL::StrobeWhite(), ERunningLightMode::Strobe, Strobe, 0.5f, Bulb * 1.2f));
	{
		const float Angles[4] = { 35.f, 70.f, 110.f, 145.f };
		for (int32 k = 0; k < 8; ++k)
		{
			const float A = FMath::DegreesToRadians(Angles[k % 4] * (k < 4 ? 1.f : -1.f));
			const FVector Dir(FMath::Cos(A), FMath::Sin(A), 0.f);
			Lights.Add(FRunningLight(Probe(Dir, Saucer, FVector(L * 0.2f, 0.f, H * 0.1f) + Dir * W * 0.5f), RL::FormationAmber(), ERunningLightMode::Blink, Blink * 2.f, 0.5f * (k % 2), Bulb * 0.6f, 0.45f));
		}
	}
	Lights.Add(FRunningLight(Probe(FVector(-1, 0, 0), PortNacelle, FVector(-L * 0.45f, -W * 0.26f, H * 0.37f)), RL::PortRed(), ERunningLightMode::Blink, Blink, 0.f, Bulb));
	Lights.Add(FRunningLight(Probe(FVector(-1, 0, 0), StarboardNacelle, FVector(-L * 0.45f, W * 0.26f, H * 0.37f)), RL::StarboardGreen(), ERunningLightMode::Blink, Blink, 0.f, Bulb));
	Lights.Add(FRunningLight(Probe(FVector(0, -1, 0), PortNacelleMid, FVector(-L * 0.25f, -W * 0.3f, H * 0.37f)), RL::StrobeWhite(), ERunningLightMode::Strobe, Strobe, 0.25f, Bulb * 0.9f));
	Lights.Add(FRunningLight(Probe(FVector(0, 1, 0), StarboardNacelleMid, FVector(-L * 0.25f, W * 0.3f, H * 0.37f)), RL::StrobeWhite(), ERunningLightMode::Strobe, Strobe, 0.25f, Bulb * 0.9f));
	Lights.Add(FRunningLight(Probe(FVector(0, 0, -1), Secondary, FVector(-L * 0.2f, 0.f, -H * 0.4f)), RL::StrobeWhite(), ERunningLightMode::Strobe, Strobe, 0.75f, Bulb));
	Lights.Add(FRunningLight(Probe(FVector(-1, 0, 0), Secondary, FVector(-L * 0.42f, 0.f, -H * 0.2f)), RL::FormationAmber(), ERunningLightMode::Steady, 1.f, 0.f, Bulb, 0.7f));

	// Bridge module: a small white lamp on each flank of its lower tier.
	const FBox BridgePort(FVector(7200.f, -1000.f, 3150.f), FVector(8900.f, -300.f, 3400.f));
	const FBox BridgeStbd(FVector(7200.f, 300.f, 3150.f), FVector(8900.f, 1000.f, 3400.f));
	Lights.Add(FRunningLight(Probe(FVector(0, -1, 0), BridgePort, FVector(8050.f, -600.f, 3250.f)), RL::StrobeWhite(), ERunningLightMode::Steady, 1.f, 0.f, Bulb * 0.7f, 0.6f));
	Lights.Add(FRunningLight(Probe(FVector(0, 1, 0), BridgeStbd, FVector(8050.f, 600.f, 3250.f)), RL::StrobeWhite(), ERunningLightMode::Steady, 1.f, 0.f, Bulb * 0.7f, 0.6f));

	RunningLights->SetHullLights(Lights, ShipMesh, L);

	// Floodlights (refit convention). Saucer: lamps near the middle of the top and underside, facing radially out
	// across the plating to the rim. Flanks: lamps at the stern of the engineering hull shining forward along the
	// name. Pylons: lamps at the pylon roots pointing up at the nacelles. Nacelles: lamps on top shining aft.
	TArray<FHullFloodlight> Floods;
	// Hull section bounds (pawn space): saucer X -637..15240, Y +-7190; engineering hull X -7316..5776, Y +-1649,
	// Z -3640..1716; nacelles+pylons X -15221..177, Y +-5333, Z -678..3551; impulse deck X 620..893, Z 1731..2128.
	const FVector SaucerCentre(8050.f, 0.f, 0.f);
	const float SaucerR = 7190.f;
	auto SurfaceAt = [&](const FVector& XY, bool bTop) -> FVector
	{
		// The hull skin straight above (or below) a point on the saucer plan, from the mesh: the highest (or
		// lowest) vertex in a full-height column there. The saucer's underside sits above z 500, so the column
		// must not be cut off at the nominal centre height or the underside fittings fall back into empty space.
		const FBox Column(FVector(XY.X - 250.f, XY.Y - 250.f, -H), FVector(XY.X + 250.f, XY.Y + 250.f, H));
		return Probe(FVector(0, 0, bTop ? 1.f : -1.f), Column, FVector(XY.X, XY.Y, bTop ? 1800.f : 600.f));
	};
	{
		// Three wide lamps on each face of the saucer, as on the refit: one forward and one out to each side. The
		// forward lamp has to light the whole registry, which spans most of the saucer's width ahead of the
		// superstructure, so it stands a little proud of the skin and throws a patch over half the radius wide.
		const float Angles[3] = { 0.f, 90.f, -90.f };
		for (float Deg : Angles)
		{
			const float A = FMath::DegreesToRadians(Deg);
			const FVector Dir(FMath::Cos(A), FMath::Sin(A), 0.f);
			const bool bForward = Deg == 0.f;
			for (int32 Side = 0; Side < 2; ++Side)
			{
				const bool bTop = Side == 0;
				const FVector LampSkin = SurfaceAt(SaucerCentre + Dir * SaucerR * (bForward ? 0.2f : 0.22f), bTop);
				const FVector Patch = SurfaceAt(SaucerCentre + Dir * SaucerR * (bForward ? 0.58f : 0.62f), bTop);
				const float Stand = bForward ? 320.f : 150.f;
				Floods.Add(FHullFloodlight(LampSkin + FVector(0.f, 0.f, bTop ? Stand : -Stand), Patch, SaucerR * (bForward ? 0.62f : 0.4f), bForward ? 30.f : 16.f));
			}
		}
	}
	for (int32 Side = -1; Side <= 1; Side += 2)
	{
		// Engineering hull flank: from the stern, forward along the side to the Starfleet pennant and insignia
		// painted toward the front of the hull.
		const FBox FlankAft(FVector(-6500.f, Side < 0 ? -2500.f : 0.f, -2600.f), FVector(-4500.f, Side < 0 ? 0.f : 2500.f, 800.f));
		const FBox FlankFore(FVector(1800.f, Side < 0 ? -2500.f : 0.f, -2600.f), FVector(3800.f, Side < 0 ? 0.f : 2500.f, 600.f));
		const FVector Stern = Probe(FVector(0, Side, 0), FlankAft, FVector(-5500.f, Side * 1500.f, -900.f));
		const FVector Fore = Probe(FVector(0, Side, 0), FlankFore, FVector(2800.f, Side * 1600.f, -1000.f));
		Floods.Add(FHullFloodlight(Stern + FVector(0.f, Side * 130.f, 0.f), Fore, 1100.f, 14.f));
		// Pylon root on the hull's top shoulder, pointing up the pylon at the nacelle's inboard underside.
		const FBox Shoulder(FVector(-6200.f, Side < 0 ? -1700.f : 300.f, 600.f), FVector(-4200.f, Side < 0 ? -300.f : 1700.f, 2200.f));
		const FVector Root = Probe(FVector(0, 0, 1), Shoulder, FVector(-5200.f, Side * 1000.f, 1600.f));
		const FBox NacelleBelly(FVector(-8500.f, Side < 0 ? -4500.f : 2800.f, 1200.f), FVector(-5500.f, Side < 0 ? -2800.f : 4500.f, 3000.f));
		const FVector Belly = Probe(FVector(0, 0, -1), NacelleBelly, FVector(-7000.f, Side * 3600.f, 2200.f));
		Floods.Add(FHullFloodlight(Root + FVector(0.f, 0.f, 120.f), Belly, 900.f, 14.f));
		// On the nacelle: a lamp on its top shoulder near the front, shining aft along the top where the registry is.
		const FBox NacelleTopFore(FVector(-5000.f, Side < 0 ? -4500.f : 2800.f, 2200.f), FVector(-3200.f, Side < 0 ? -2800.f : 4500.f, H));
		const FBox NacelleTopAft(FVector(-11500.f, Side < 0 ? -4500.f : 2800.f, 2200.f), FVector(-9000.f, Side < 0 ? -2800.f : 4500.f, H));
		const FVector TopFore = Probe(FVector(0, 0, 1), NacelleTopFore, FVector(-4000.f, Side * 3700.f, 3300.f));
		const FVector TopAft = Probe(FVector(0, 0, 1), NacelleTopAft, FVector(-10000.f, Side * 3700.f, 3300.f));
		Floods.Add(FHullFloodlight(TopFore + FVector(0.f, 0.f, 110.f), TopAft, 800.f, 12.f));
		// And one on the nacelle's outboard shoulder lighting the outboard flank.
		const FBox NacelleOutFore(FVector(-5000.f, Side < 0 ? -6000.f : 2800.f, 1500.f), FVector(-3200.f, Side < 0 ? -2800.f : 6000.f, H));
		const FBox NacelleOutAft(FVector(-11500.f, Side < 0 ? -6000.f : 2800.f, 1500.f), FVector(-9000.f, Side < 0 ? -2800.f : 6000.f, H));
		const FVector OutFore = Probe(FVector(0, Side, 0), NacelleOutFore, FVector(-4000.f, Side * 4300.f, 2700.f));
		const FVector OutAft = Probe(FVector(0, Side, 0), NacelleOutAft, FVector(-10000.f, Side * 4300.f, 2700.f));
		Floods.Add(FHullFloodlight(OutFore + FVector(0.f, Side * 110.f, 0.f), OutAft, 800.f, 12.f));
	}
	RunningLights->SetFloodlights(Floods);
}

bool AStarshipPawn::PointsReadable(const UStaticMesh& Mesh)
{
	const FStaticMeshRenderData* Data = Mesh.GetRenderData();
	if (!Data || Data->LODResources.Num() == 0 || (FPlatformProperties::RequiresCookedData() && !Mesh.bAllowCPUAccess)) { return false; }
	const FPositionVertexBuffer& PB = Data->LODResources[0].VertexBuffers.PositionVertexBuffer;
	return PB.GetVertexData() != nullptr && PB.GetNumVertices() > 0;
}

FBox AStarshipPawn::MeshPointsBox(const UStaticMesh& Mesh)
{
	FBox Box(ForceInit);
	const FStaticMeshRenderData* Data = Mesh.GetRenderData();
	if (!Data || Data->LODResources.Num() == 0) { return Box; }
	if (!PointsReadable(Mesh)) { return Box; }
	const FPositionVertexBuffer& PB = Data->LODResources[0].VertexBuffers.PositionVertexBuffer;
	for (uint32 i = 0; i < PB.GetNumVertices(); ++i) { Box += FVector(PB.VertexPosition(i)); }
	return Box;
}

void AStarshipPawn::GatherHullVerts()
{
	HullVerts.Reset();
	HullNormals.Reset();
	HullTris.Reset();
	if (ShipMesh && ShipMesh->GetStaticMesh() && ShipMesh->GetStaticMesh()->GetRenderData() && ShipMesh->GetStaticMesh()->GetRenderData()->LODResources.Num() > 0)
	{
		const FStaticMeshLODResources& LOD = ShipMesh->GetStaticMesh()->GetRenderData()->LODResources[0];
		const FPositionVertexBuffer& PB = LOD.VertexBuffers.PositionVertexBuffer;
		const FStaticMeshVertexBuffer& VB = LOD.VertexBuffers.StaticMeshVertexBuffer;
		if (PointsReadable(*ShipMesh->GetStaticMesh()))
		{
			const FRawStaticIndexBuffer& IB = LOD.IndexBuffer;
			if (IB.GetNumIndices() > 0 && IB.GetAllowCPUAccess())
			{
				HullTris.Reserve(IB.GetNumIndices());
				for (int32 i = 0; i < IB.GetNumIndices(); ++i) { HullTris.Add(IB.GetIndex(i)); }
			}
			const FTransform MeshToPawn = ShipMesh->GetRelativeTransform();
			const bool bNormals = VB.GetTangentData() != nullptr && VB.GetNumVertices() == PB.GetNumVertices();
			HullVerts.Reserve(PB.GetNumVertices());
			if (bNormals)
			{
				HullNormals.Reserve(PB.GetNumVertices());
			}
			for (uint32 i = 0; i < PB.GetNumVertices(); ++i)
			{
				HullVerts.Add(MeshToPawn.TransformPosition(FVector(PB.VertexPosition(i))));
				if (bNormals)
				{
					const FVector4f N = VB.VertexTangentZ(i);
					HullNormals.Add(MeshToPawn.TransformVectorNoScale(FVector(N.X, N.Y, N.Z)).GetSafeNormal());
				}
			}
		}
	}
}

bool AStarshipPawn::SnapToHull(FVector& Pos, FVector& Dir, float Radius) const
{
	double BestD2 = (double)Radius * Radius;
	int32 Best = INDEX_NONE;
	for (int32 i = 0; i < HullVerts.Num(); ++i)
	{
		// Plating facing away from the exhaust is the wrong face of the hull (the underside when we want the top).
		if (HullNormals.IsValidIndex(i) && FVector::DotProduct(HullNormals[i], Dir) < -0.15)
		{
			continue;
		}
		const double D2 = FVector::DistSquared(HullVerts[i], Pos);
		if (D2 < BestD2)
		{
			BestD2 = D2;
			Best = i;
		}
	}
	if (Best == INDEX_NONE)
	{
		return false;
	}
	const FVector N = HullNormals.IsValidIndex(Best) ? HullNormals[Best] : Dir;
	// The nozzle's mouth sits just proud of the plating; the exhaust leaves at least ~30 degrees out of it.
	Pos = HullVerts[Best] + N * 25.f;
	Dir = (Dir + N * 0.6f).GetSafeNormal();
	return true;
}

FVector AStarshipPawn::ProbeHull(const FVector& Dir, const FBox& Region, const FVector& Fallback) const
{
	// The vertex furthest along Dir inside the region: the skin where a fitting would be bolted on. Falls back to
	// the given proportions of the hull box when the vertex data is not CPU-readable (cooked builds without CPU access).
	double Best = -1e30;
	FVector BestP = Fallback;
	for (const FVector& V : HullVerts)
	{
		if (!Region.IsInsideOrOn(V))
		{
			continue;
		}
		const double D = FVector::DotProduct(V, Dir);
		if (D > Best)
		{
			Best = D;
			BestP = V;
		}
	}
	return BestP + Dir * (GetShipLengthCm() * 0.001f);
}

namespace SlonkVentCommands
{
	/** What terrain goto and watch call a vent: a jet of an icy moon's plumes ("plume"), or the nearest basin's highest geyser or
	 *  greatest pool ("spring"), steam vent or mud pot. Where it is (a unit direction, planet-local; none found, zero), what it is in
	 *  words; how far off to stand from it, cm. */
	double Find(const APlanetBody& Planet, const FString& Name, const FVector& From, FVector& OutAt, FString& OutWhat)
	{
		OutAt = FVector::ZeroVector;
		if (!Planet.Terrain) { return 0.0; }
		const FPlanetTerrainParams& TP = Planet.Terrain->GetParams();
		if (Name == TEXT("plume"))
		{
			TArray<FIceJet> Jets;
			SlonkPlumes::JetsOf(TP, Planet.GetSurfaceGravityCmS2(), Jets);
			if (Jets.Num() == 0) { return 0.0; }
			OutAt = Jets[0].Dir;
			OutWhat = FString::Printf(TEXT("a jet %.0f km high"), Jets[0].HeightCm / 1.0e5);
			return 1.5e6;
		}
		const EVent Kind = Name == TEXT("geyser") ? EVent::Geyser : Name == TEXT("steam") ? EVent::Steam : Name == TEXT("mud") ? EVent::Mud : EVent::Pool;
		FHotBasin Basin; FHotVent Vent;
		const FCivilization People = Planet.GetPeople();
		if (!SlonkHot::Nearest(TP, Planet.HasCities() ? &People : nullptr, From, Kind, Basin, Vent)) { return 0.0; }
		OutAt = Vent.Dir;
		OutWhat = FString::Printf(TEXT("a %s %.0f m across%s, one of a basin %.0f m across"), SlonkHot::KindName(Vent.Kind), Vent.RadiusCm / 50.0,
			Vent.Kind == EVent::Geyser ? *FString::Printf(TEXT(", %.0f m high, every %.0f s for %.0f s"), Vent.HeightCm / 100.0, Vent.PeriodS, Vent.EruptS) : TEXT(""), Basin.RadiusCm / 50.0);
		return FMath::Max(1.2e4, 3.0 * Vent.RadiusCm);
	}
}

namespace
{
	/** A mark painted on the Enterprise-A hull: a thruster port or a phaser emitter. */
	enum class EHullPortKind : uint8 { Thruster, Phaser };
	struct FHullPort { EHullPortKind Kind; const TCHAR* Bank; float X, Y, Z, NX, NY, NZ, Size; };

	/** The Enterprise-A hull paints its reaction-control ports and phaser emitters: a tan patch with a mark per
	 *  nozzle or emitter, yellow for a thruster (round on the saucer faces, square on the rim, the deflector housing
	 *  and the nacelle caps) and a larger grey disc for a phaser emitter. Their positions and the plating normals
	 *  under them were read off the model's diffuse maps through its UVs (tools/rcs_ports/find_ports.py), so the
	 *  plumes and the beams leave exactly those marks. Pawn space, cm; phaser emitters carry their bank's name. */
	TArrayView<const FHullPort> EnterpriseAPorts()
	{
		constexpr EHullPortKind T = EHullPortKind::Thruster, P = EHullPortKind::Phaser;
		static const FHullPort Ports[] = {
			// Saucer top: a thruster at each corner; a two-emitter phaser bank at each beam and one ahead of the bridge.
			{ T, nullptr, 3224.f,  4891.f, 2049.f,  0.f,    0.f,   1.f,   1.0f }, { T, nullptr, 3224.f, -4891.f, 2049.f,  0.f,    0.f,   1.f,   1.0f },
			{ T, nullptr, 13025.f, -4891.f, 2049.f, 0.f,    0.f,   1.f,   1.0f }, { T, nullptr, 13027.f, 4891.f, 2049.f,  0.f,    0.f,   1.f,   1.0f },
			{ P, TEXT("DorsalPort"), 8021.f, -2937.f, 2347.f,  0.f,   -0.26f, 0.965f, 1.f }, { P, TEXT("DorsalPort"), 8229.f, -2936.f, 2347.f,  0.f,   -0.26f, 0.965f, 1.f },
			{ P, TEXT("DorsalStbd"), 8022.f,  2936.f, 2347.f,  0.f,    0.26f, 0.965f, 1.f }, { P, TEXT("DorsalStbd"), 8228.f,  2938.f, 2347.f,  0.f,    0.26f, 0.965f, 1.f },
			{ P, TEXT("DorsalFwd"), 11069.f, -104.f, 2344.f,  0.26f,  0.f,   0.965f, 1.f }, { P, TEXT("DorsalFwd"), 11068.f,  103.f, 2345.f,  0.26f,  0.f,   0.965f, 1.f },
			// Saucer rim: a thruster pair on the upper and a pair on the lower bevel at each corner, firing out along the diagonal.
			{ T, nullptr, 2969.f, -4922.f, 1964.f, -0.72f, -0.68f, 0.15f, 0.7f }, { T, nullptr, 3201.f, -5154.f, 1964.f, -0.68f, -0.72f, 0.15f, 0.7f },
			{ T, nullptr, 2969.f,  4922.f, 1964.f, -0.72f,  0.68f, 0.15f, 0.7f }, { T, nullptr, 3201.f,  5154.f, 1964.f, -0.68f,  0.72f, 0.15f, 0.7f },
			{ T, nullptr, 13045.f, -5154.f, 1964.f, 0.68f, -0.72f, 0.15f, 0.7f }, { T, nullptr, 13277.f, -4922.f, 1964.f, 0.72f, -0.68f, 0.15f, 0.7f },
			{ T, nullptr, 13045.f,  5154.f, 1964.f, 0.68f,  0.72f, 0.15f, 0.7f }, { T, nullptr, 13277.f,  4922.f, 1964.f, 0.72f,  0.68f, 0.15f, 0.7f },
			{ T, nullptr, 3060.f, -4835.f, 1507.f, -0.63f, -0.59f, -0.50f, 0.7f }, { T, nullptr, 3288.f, -5064.f, 1507.f, -0.59f, -0.63f, -0.50f, 0.7f },
			{ T, nullptr, 3060.f,  4835.f, 1507.f, -0.63f,  0.59f, -0.50f, 0.7f }, { T, nullptr, 3288.f,  5064.f, 1507.f, -0.59f,  0.63f, -0.50f, 0.7f },
			{ T, nullptr, 12958.f, -5063.f, 1507.f, 0.59f, -0.63f, -0.50f, 0.7f }, { T, nullptr, 13187.f, -4835.f, 1507.f, 0.63f, -0.59f, -0.50f, 0.7f },
			{ T, nullptr, 12958.f,  5063.f, 1507.f, 0.59f,  0.63f, -0.50f, 0.7f }, { T, nullptr, 13187.f,  4835.f, 1507.f, 0.63f,  0.59f, -0.50f, 0.7f },
			// Saucer underside: the same pattern as the top.
			{ T, nullptr, 12979.f, -4845.f, 1434.f, 0.f,    0.f,  -1.f,   1.0f }, { T, nullptr, 12978.f, 4846.f, 1434.f,  0.f,    0.f,  -1.f,   1.0f },
			{ T, nullptr, 3277.f, -4845.f, 1434.f,  0.f,    0.f,  -1.f,   1.0f }, { T, nullptr, 3277.f,  4849.f, 1434.f,  0.f,    0.f,  -1.f,   1.0f },
			{ P, TEXT("VentralFwd"), 10966.f,  -94.f, 1299.f,  0.24f,  0.f,  -0.97f, 1.f }, { P, TEXT("VentralFwd"), 10966.f,  101.f, 1299.f,  0.24f,  0.f,  -0.97f, 1.f },
			{ P, TEXT("VentralStbd"), 8225.f,  2839.f, 1298.f,  0.f,    0.24f, -0.97f, 1.f }, { P, TEXT("VentralStbd"), 8026.f,  2839.f, 1298.f,  0.f,    0.24f, -0.97f, 1.f },
			{ P, TEXT("VentralPort"), 8225.f, -2835.f, 1297.f,  0.f,   -0.24f, -0.97f, 1.f }, { P, TEXT("VentralPort"), 8027.f, -2835.f, 1297.f,  0.f,   -0.24f, -0.97f, 1.f },
			// Engineering hull: a phaser bank on top of the stern (one emitter each side), two two-emitter banks under
			// the keel, and four thrusters round the deflector housing.
			{ P, TEXT("SternPort"), -6242.f, -320.f, -1011.f, -0.1f, -0.3f,  0.95f, 1.f }, { P, TEXT("SternStbd"), -6244.f,  312.f, -1009.f, -0.1f,  0.3f,  0.95f, 1.f },
			{ P, TEXT("KeelStbd"), 154.f,   274.f, -3563.f,  0.f,    0.13f, -0.99f, 1.f }, { P, TEXT("KeelStbd"), -112.f,  273.f, -3557.f,  0.f,    0.13f, -0.99f, 1.f },
			{ P, TEXT("KeelPort"), 155.f,  -267.f, -3564.f,  0.f,   -0.13f, -0.99f, 1.f }, { P, TEXT("KeelPort"), -112.f, -266.f, -3558.f,  0.f,   -0.13f, -0.99f, 1.f },
			{ T, nullptr, 2868.f, -800.f, -1137.f,  0.18f, -0.66f, 0.72f, 0.9f }, { T, nullptr, 2868.f,  801.f, -1138.f,  0.18f,  0.66f, 0.72f, 0.9f },
			{ T, nullptr, 2868.f,  807.f, -2752.f,  0.18f,  0.72f, -0.66f, 0.9f }, { T, nullptr, 2868.f, -807.f, -2751.f,  0.18f, -0.72f, -0.66f, 0.9f },
			// Nacelle aft caps: a thruster firing aft, out and down, and one straight outboard, on each nacelle.
			{ T, nullptr, -14505.f, 5237.f, 2605.f, -0.73f, 0.42f, -0.54f, 1.1f }, { T, nullptr, -14505.f, -5237.f, 2605.f, -0.73f, -0.42f, -0.54f, 1.1f },
			{ T, nullptr, -14362.f, 5313.f, 2602.f,  0.f,   1.f,   0.f,   1.0f }, { T, nullptr, -14362.f, -5313.f, 2602.f,  0.f,  -1.f,   0.f,   1.0f },
		};
		return Ports;
	}

	bool IsEnterpriseAMesh(const UStaticMeshComponent* Mesh)
	{
		return Mesh && Mesh->GetStaticMesh() && Mesh->GetStaticMesh()->GetPathName().Contains(TEXT("1701"));
	}
}

void AStarshipPawn::SetupThrusters()
{
	if (!Thrusters)
	{
		return;
	}
	if (HullVerts.Num() == 0)
	{
		GatherHullVerts();
	}
	// Pawn-space hull sections (see SetupRunningLights): saucer centre (8050, 0), radius 7190, rim about z 250;
	// engineering hull x -7316..5776, y +-1649, z -3640..1716 with the deflector dish centred near (5750, 0, -1700);
	// nacelles x -15221..177, y +-5333, z -678..3551.
	const FVector SaucerCentre(8050.f, 0.f, 250.f);
	const float SaucerR = 7190.f;
	TArray<FRcsNozzle> Nozzles;

	// On the Enterprise-A the plumes leave the painted thruster ports (the yellow marks; see EnterpriseAPorts).
	if (IsEnterpriseAMesh(ShipMesh))
	{
		for (const FHullPort& P : EnterpriseAPorts())
		{
			if (P.Kind != EHullPortKind::Thruster)
			{
				continue;
			}
			const FVector N = FVector(P.NX, P.NY, P.NZ).GetSafeNormal();
			Nozzles.Add(FRcsNozzle(FVector(P.X, P.Y, P.Z) + N * 12.f, N, P.Size));
		}
		Thrusters->PlumeLength = GetShipLengthCm() * 0.04f;
		Thrusters->PlumeWidth = GetShipLengthCm() * 0.018f;
		Thrusters->SetNozzles(Nozzles);
		UE_LOG(LogTemp, Log, TEXT("Starship thrusters: %d nozzles on the painted thruster ports of %s"), Nozzles.Num(), *ShipMesh->GetStaticMesh()->GetPathName());
		return;
	}

	// Saucer rim: four thruster packages, forward and aft of the beam on each side, as on the refit. Each has a
	// nozzle firing up from the rim's top face, one firing down from the bottom face, and a pair firing along the
	// rim tangent for yaw and fore-aft translation.
	{
		const float Angles[4] = { 41.f, -41.f, 139.f, -139.f };
		for (float Deg : Angles)
		{
			const float A = FMath::DegreesToRadians(Deg);
			const FVector Radial(FMath::Cos(A), FMath::Sin(A), 0.f);
			const FVector Tangent(-FMath::Sin(A), FMath::Cos(A), 0.f);
			const FVector OnRim = SaucerCentre + Radial * SaucerR * 0.985f;
			const FBox Column(OnRim - FVector(300.f, 300.f, 1500.f), OnRim + FVector(300.f, 300.f, 1500.f));
			const FVector Top = ProbeHull(FVector::UpVector, Column, OnRim + FVector(0.f, 0.f, 450.f));
			const FVector Bottom = ProbeHull(FVector::DownVector, Column, OnRim - FVector(0.f, 0.f, 450.f));
			// The rim band sits between the top and bottom faces just probed (about z 1440..1960 on this mesh, not
			// at the saucer's nominal centre height), so the tangential pair goes on its outer edge at mid-height.
			const float RimZ = 0.5f * (Top.Z + Bottom.Z);
			const FBox Edge(FVector(OnRim.X - 500.f, OnRim.Y - 500.f, RimZ - 400.f), FVector(OnRim.X + 500.f, OnRim.Y + 500.f, RimZ + 400.f));
			const FVector Rim = ProbeHull(Radial, Edge, FVector(SaucerCentre.X, SaucerCentre.Y, RimZ) + Radial * SaucerR);
			Nozzles.Add(FRcsNozzle(Top + Radial * 100.f, FVector::UpVector));
			Nozzles.Add(FRcsNozzle(Bottom + Radial * 100.f, FVector::DownVector));
			Nozzles.Add(FRcsNozzle(Rim + Tangent * 160.f, Tangent, 0.9f));
			Nozzles.Add(FRcsNozzle(Rim - Tangent * 160.f, -Tangent, 0.9f));
		}
	}
	// Deflector housing: four packages on the ring round the dish, each firing outward along its diagonal and
	// straight ahead (the forward-firing pair is what brakes the ship and backs it out of a dock). On this mesh
	// the dish face is at x ~3500..3800 (radius ~950 about z -1950) and the housing lip round it at x ~2700..3000.
	{
		const FVector Dish(2900.f, 0.f, -1900.f);
		for (int32 k = 0; k < 4; ++k)
		{
			const float A = FMath::DegreesToRadians(45.f + 90.f * k);
			const FVector Radial(0.f, FMath::Cos(A), FMath::Sin(A));
			const FVector Ring = Dish + Radial * 1350.f;
			const FBox Face(FVector(2300.f, Ring.Y - 400.f, Ring.Z - 400.f), FVector(3400.f, Ring.Y + 400.f, Ring.Z + 400.f));
			const FVector Front = ProbeHull(FVector::ForwardVector, Face, FVector(2900.f, Ring.Y, Ring.Z));
			Nozzles.Add(FRcsNozzle(Front + Radial * 120.f, Radial, 0.9f));
			Nozzles.Add(FRcsNozzle(Front + FVector(60.f, 0.f, 0.f), FVector::ForwardVector, 0.9f));
		}
	}
	// Nacelle aft caps: a package on the end of each nacelle firing aft (the main forward translation thrusters,
	// far from the centre so they also help pitch and yaw) and across.
	for (int32 Side = -1; Side <= 1; Side += 2)
	{
		const FBox Cap(FVector(-15600.f, Side < 0 ? -4600.f : 2800.f, 1200.f), FVector(-12500.f, Side < 0 ? -2800.f : 4600.f, 3400.f));
		const FVector Aft = ProbeHull(FVector::BackwardVector, Cap, FVector(-15100.f, Side * 3650.f, 2300.f));
		Nozzles.Add(FRcsNozzle(Aft, FVector::BackwardVector, 1.2f));
		Nozzles.Add(FRcsNozzle(Aft + FVector(400.f, Side * 700.f, 0.f), FVector(0.f, Side, 0.f), 0.9f));
		Nozzles.Add(FRcsNozzle(Aft + FVector(400.f, 0.f, 700.f), FVector::UpVector, 0.9f));
		Nozzles.Add(FRcsNozzle(Aft + FVector(400.f, 0.f, -700.f), FVector::DownVector, 0.9f));
	}
	// Every nozzle is then bedded on the nearest plating that faces its way, and its exhaust canted out of that
	// plating, so the plumes start on the skin rather than in the space beside it.
	int32 Snapped = 0;
	for (FRcsNozzle& N : Nozzles)
	{
		if (SnapToHull(N.Position, N.ExhaustDir, 900.f))
		{
			++Snapped;
		}
	}
	// The plumes are small next to the ship: scale with the hull so a different mesh keeps the proportion.
	Thrusters->PlumeLength = GetShipLengthCm() * 0.04f;
	Thrusters->PlumeWidth = GetShipLengthCm() * 0.018f;
	Thrusters->SetNozzles(Nozzles);
	UE_LOG(LogTemp, Log, TEXT("Starship thrusters: %d nozzles, %d bedded on the mesh (%d verts, %d normals)"), Nozzles.Num(), Snapped, HullVerts.Num(), HullNormals.Num());
}

void AStarshipPawn::SetupWeaponBanks()
{
	if (!Weapons)
	{
		return;
	}
	// On the Enterprise-A the banks sit on the painted emitters (the grey discs; see EnterpriseAPorts). They come
	// in pairs, as the refit's dual banks: the two discs of a patch make one bank that fires twin beams. A bank's
	// field of fire is centred outward as much as away from its plating (the emitters swivel, and what blocks them
	// is the hull inboard): saucer banks lean along their radial, the stern pair astern, the keel banks down and aft.
	if (IsEnterpriseAMesh(ShipMesh))
	{
		const FVector SaucerCentre(8050.f, 0.f, 250.f);
		TArray<FPhaserBank> Banks;
		for (const FHullPort& P : EnterpriseAPorts())
		{
			if (P.Kind != EHullPortKind::Phaser)
			{
				continue;
			}
			const FVector N = FVector(P.NX, P.NY, P.NZ).GetSafeNormal();
			const FName BankName(P.Bank);
			FPhaserBank* Bank = Banks.FindByPredicate([&](const FPhaserBank& B) { return B.Name == BankName; });
			if (!Bank)
			{
				FVector Field;
				if (P.X < -5000.f)
				{
					Field = FVector(-0.75f, FMath::Sign(P.Y) * 0.4f, 0.5f);
				}
				else if (P.Z < -3000.f)
				{
					Field = FVector(-0.2f, FMath::Sign(P.Y) * 0.3f, -0.93f);
				}
				else
				{
					const FVector Radial = FVector(P.X - SaucerCentre.X, P.Y - SaucerCentre.Y, 0.f).GetSafeNormal();
					Field = Radial * 0.85f + FVector(0.f, 0.f, N.Z > 0.f ? 0.5f : -0.5f);
				}
				Bank = &Banks.Add_GetRef(FPhaserBank(BankName, FVector::ZeroVector, Field));
			}
			Bank->Emitters.Add(FVector(P.X, P.Y, P.Z) + N * 20.f);
		}
		for (FPhaserBank& B : Banks)
		{
			for (const FVector& E : B.Emitters)
			{
				B.Offset += E / B.Emitters.Num();
			}
			UE_LOG(LogTemp, Log, TEXT("Phaser bank %-14s %d emitters at %7.0f %7.0f %7.0f  field %5.2f %5.2f %5.2f"), *B.Name.ToString(), B.Emitters.Num(), B.Offset.X, B.Offset.Y, B.Offset.Z, B.Normal.X, B.Normal.Y, B.Normal.Z);
		}
		Weapons->PhaserBanks = Banks;
		return;
	}
	if (HullVerts.Num() == 0)
	{
		GatherHullVerts();
	}
	const float H = ShipHeightMeters * 100.f;
	const FVector SaucerCentre(8050.f, 0.f, 250.f);
	const float SaucerR = 7190.f;
	auto Skin = [&](const FVector& XY, bool bTop) -> FVector
	{
		// Full-height column: the saucer's underside is above z 500, so a column cut off at the nominal centre
		// height finds nothing there and the ventral banks would fall back into empty space.
		const FBox Column(FVector(XY.X - 250.f, XY.Y - 250.f, -H), FVector(XY.X + 250.f, XY.Y + 250.f, H));
		return ProbeHull(FVector(0, 0, bTop ? 1.f : -1.f), Column, FVector(XY.X, XY.Y, bTop ? 1800.f : 600.f));
	};
	auto AtAngle = [&](float Deg, float Frac) -> FVector
	{
		const float A = FMath::DegreesToRadians(Deg);
		return SaucerCentre + FVector(FMath::Cos(A), FMath::Sin(A), 0.f) * SaucerR * Frac;
	};
	// A saucer bank's field of fire is centred outward along its radial as much as away from the plating: the
	// emitters swivel, and what blocks them is the hull inboard, not the plane of the saucer. So a forward
	// target is taken by the forward banks top and bottom, one abeam by that side's quarter banks.
	auto Field = [](float Deg, bool bTop) -> FVector
	{
		const float A = FMath::DegreesToRadians(Deg);
		return FVector(FMath::Cos(A) * 0.85f, FMath::Sin(A) * 0.85f, bTop ? 0.5f : -0.5f).GetSafeNormal();
	};
	TArray<FPhaserBank> Banks;
	// Saucer, as on the refit: a bank on the centreline ahead of the superstructure and one on each forward
	// quarter, top and bottom; the underside also has a pair on the aft quarters, where the top has the impulse
	// deck instead.
	Banks.Add(FPhaserBank(TEXT("DorsalFwd"), Skin(AtAngle(0.f, 0.36f), true), Field(0.f, true)));
	Banks.Add(FPhaserBank(TEXT("DorsalPort"), Skin(AtAngle(-45.f, 0.80f), true), Field(-45.f, true)));
	Banks.Add(FPhaserBank(TEXT("DorsalStbd"), Skin(AtAngle(45.f, 0.80f), true), Field(45.f, true)));
	Banks.Add(FPhaserBank(TEXT("VentralFwd"), Skin(AtAngle(0.f, 0.36f), false), Field(0.f, false)));
	Banks.Add(FPhaserBank(TEXT("VentralPort"), Skin(AtAngle(-45.f, 0.80f), false), Field(-45.f, false)));
	Banks.Add(FPhaserBank(TEXT("VentralStbd"), Skin(AtAngle(45.f, 0.80f), false), Field(45.f, false)));
	Banks.Add(FPhaserBank(TEXT("VentralAftPort"), Skin(AtAngle(-135.f, 0.70f), false), Field(-135.f, false)));
	Banks.Add(FPhaserBank(TEXT("VentralAftStbd"), Skin(AtAngle(135.f, 0.70f), false), Field(135.f, false)));
	// Engineering hull: a bank on each stern flank beside the shuttlebay, covering astern.
	for (int32 Side = -1; Side <= 1; Side += 2)
	{
		const FBox Flank(FVector(-7600.f, Side < 0 ? -1700.f : 300.f, -1600.f), FVector(-6000.f, Side < 0 ? -300.f : 1700.f, 0.f));
		const FVector Normal = FVector(-0.75f, Side * 0.66f, 0.f).GetSafeNormal();
		const FVector P = ProbeHull(Normal, Flank, FVector(-7200.f, Side * 1100.f, -800.f));
		Banks.Add(FPhaserBank(Side < 0 ? TEXT("SternPort") : TEXT("SternStbd"), P, Normal));
	}
	// Bed every bank on the nearest plating that faces its way (the column probes can land on a vertex a few
	// metres off the skin where the mesh is sparse), then stand the emitter a little proud of it.
	for (FPhaserBank& B : Banks)
	{
		FVector Plating = B.Normal.Z > 0.3f ? FVector::UpVector : (B.Normal.Z < -0.3f ? FVector::DownVector : B.Normal);
		FVector P = B.Offset;
		if (SnapToHull(P, Plating, 900.f))
		{
			B.Offset = P + Plating * 30.f;
		}
	}
	Weapons->PhaserBanks = Banks;
	for (const FPhaserBank& B : Banks)
	{
		UE_LOG(LogTemp, Log, TEXT("Phaser bank %-14s pos %7.0f %7.0f %7.0f  field %5.2f %5.2f %5.2f"), *B.Name.ToString(), B.Offset.X, B.Offset.Y, B.Offset.Z, B.Normal.X, B.Normal.Y, B.Normal.Z);
	}
}

void AStarshipPawn::UpdateThrusters()
{
	if (!Thrusters || !Movement)
	{
		return;
	}
	// Attitude demand is the steering the flight model consumed this frame; at warp the field does the steering
	// and the thrusters stay quiet. Translation demand is the manoeuvring thrusters plus the vertical thrusters.
	const FVector Torque = Movement->bWarpActive ? FVector::ZeroVector : Movement->LastSteeringInput;
	FVector Force = Movement->LastThrusterInput;
	Force.Z = FMath::Clamp(Force.Z + Movement->LastVerticalInput, -1.f, 1.f);
	Thrusters->SetDemand(Torque, Force);
}

UPawnMovementComponent* AStarshipPawn::GetMovementComponent() const
{
	// Our movement component is a UMovementComponent, not a pawn movement component.
	return nullptr;
}

void AStarshipPawn::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	ApplyHullDimensions();
}

void AStarshipPawn::ApplyHullDimensions()
{
	const float LengthCm = GetShipLengthCm();
	CollisionBox->SetBoxExtent(FVector(LengthCm * 0.5f, ShipWidthMeters * 50.f, ShipHeightMeters * 50.f));
	if (Shield)
	{
		Shield->SetShellExtent(FVector(LengthCm * 0.6f, ShipWidthMeters * 100.f * 0.75f, ShipHeightMeters * 100.f * 1.3f));
	}
	if (TractorBeam)
	{
		// Deflector dish: forward on the secondary hull, below the centreline.
		TractorBeam->EmitterOffset = FVector(LengthCm * 0.22f, 0.f, -ShipHeightMeters * 100.f * 0.45f);
	}

	if (ShipMesh && ShipMesh->GetStaticMesh())
	{
		// By the hull's points: the bounds kept with the mesh change by 3 % with how it was last built, and the bay, the
		// lights and the windows are placed on the hull to the centimetre.
		const FBox Points = MeshPointsBox(*ShipMesh->GetStaticMesh());
		if (!Points.IsValid) { UE_LOG(LogTemp, Warning, TEXT("Starship: the hull's points cannot be read; sized by its bounds")); }
		const FBoxSphereBounds Bounds = Points.IsValid ? FBoxSphereBounds(Points) : ShipMesh->GetStaticMesh()->GetBounds();
		float Scale = 1.f;
		if (bAutoScaleMesh)
		{
			const float LongestExtent = Bounds.BoxExtent.GetMax();
			if (LongestExtent > KINDA_SMALL_NUMBER)
			{
				Scale = LengthCm / (2.f * LongestExtent);
			}
		}
		const FQuat Rot = MeshRelativeRotation.Quaternion();
		ShipMesh->SetRelativeScale3D(FVector(Scale));
		ShipMesh->SetRelativeRotation(Rot);
		ShipMesh->SetRelativeLocation(-Rot.RotateVector(Bounds.Origin) * Scale + MeshCenterOffset);
		ApplyHullWindows(Scale, Rot, ShipMesh->GetRelativeLocation());
	}

	// Cameras scale with the hull so the framing is the same whatever the real length is.
	// SM_SkySphere is 4096 cm in radius.
	StarSphere->SetRelativeScale3D(FVector(StarSphereRadius / 4096.0));
	StarSphere->SetWorldRotation(FRotator::ZeroRotator);

	ChaseArmBaseLength = LengthCm * ChaseDistanceFactor;
	ChaseArmBaseSocketOffset = FVector(0.0, 0.0, LengthCm * ChaseHeightFactor);
	ChaseArm->TargetArmLength = ChaseArmBaseLength;
	ChaseArm->SocketOffset = ChaseArmBaseSocketOffset;
	ChaseCamera->SetFieldOfView(ChaseFOV);

	BridgeCamera->SetRelativeLocation(BridgeCameraOffset);
	BridgeCamera->SetFieldOfView(BridgeFOV);
	// The set's origin is the deck under the captain's chair; the camera sits at the seated eye point.
	if (BridgeInterior) { BridgeInterior->SetRelativeLocation(BridgeCameraOffset - BridgeInterior->GetEyeOffset()); }

	const float OrbitDistance = LengthCm * CinematicDistanceFactor;
	const FVector OrbitOffset(-OrbitDistance, 0.0, OrbitDistance * 0.18);
	CinematicCamera->SetRelativeLocation(OrbitOffset);
	CinematicCamera->SetRelativeRotation((-OrbitOffset).Rotation());
	CinematicCamera->SetFieldOfView(CinematicFOV);
}

void AStarshipPawn::BeginPlay()
{
	Super::BeginPlay();
	// (The hull's size for the ground it must clear: a glide and the terrain following keep all of it over the ground.)
	if (Movement) { Movement->HullExtentCm = FVector(ShipLengthMeters, ShipWidthMeters, ShipHeightMeters) * 50.0; }
	if (const USlonkSettingsSubsystem* Set = GetGameInstance() ? GetGameInstance()->GetSubsystem<USlonkSettingsSubsystem>() : nullptr) { Displays.Mine = Set->GetCaptainsPanel(); }
	if (Interior)
	{
		// The turbolift's arrivals: at one of the plan's doors the rider walks out; at a set's shut door a fade
		// puts them by it. The decks called off on the way show on the screen.
		TWeakObjectPtr<AStarshipPawn> Self(this);
		Interior->OnLiftMessage = [Self](const FString& M) { if (Self.IsValid()) { Self->ScreenMessage(M, FColor::Cyan, 1.2f); } };
		Interior->OnArrived = [Self](int32 Stop, APersonPawn* Who)
		{
			AStarshipPawn* S = Self.Get();
			if (!S || !S->Interior) { return; }
			const FShipPlan& Plan = S->Interior->GetPlan();
			if (!Plan.Stops.IsValidIndex(Stop)) { return; }
			const FPlanStop& St = Plan.Stops[Stop];
			const FString Deck = Plan.Decks.IsValidIndex(St.Deck) ? Plan.Decks[St.Deck].Label() : TEXT("?");
			if (St.bWalkIn)
			{
				S->ScreenMessage(FString::Printf(TEXT("Deck %s. %s."), *Deck, *St.Name), FColor::Cyan, 5.f);
				UE_LOG(LogTemp, Log, TEXT("Turbolift: arrived at %s"), *St.Name);
				return;
			}
			TWeakObjectPtr<APersonPawn> P(Who);
			const EShipRoom Room = St.Room;
			S->FadeThen([Self, P, Room, Deck]()
			{
				AStarshipPawn* S2 = Self.Get(); APersonPawn* W = P.Get();
				if (!S2 || !W) { return; }
				FTransform L, U; FString Lb;
				if (!S2->RoomSpots(Room, L, U, Lb)) { return; }
				W->PlaceAboard(S2, Room, L * S2->CraftFrame());
				S2->SetInteriorRoom(Room);
				S2->ScreenMessage(FString::Printf(TEXT("Deck %s. %s."), *Deck, *UShipInteriorComponent::RoomName(Room)), FColor::Cyan, 5.f);
				UE_LOG(LogTemp, Log, TEXT("Turbolift: %s"), *UShipInteriorComponent::RoomName(Room));
			});
		};
	}
	// The warp view parameters must see this frame's camera: the spring arm applies its lag in its own tick
	// (post-physics) and the camera manager reads the camera components after every tick group, so push them
	// from a post-update tick that waits for the arm and cameras.
	if (WarpView)
	{
		WarpView->AddTickPrerequisiteComponent(ChaseArm);
		WarpView->AddTickPrerequisiteComponent(ChaseCamera);
		WarpView->AddTickPrerequisiteComponent(BridgeCamera);
		WarpView->AddTickPrerequisiteComponent(CinematicCamera);
	}
	ApplyHullDimensions();
	SetupHullMaterials();
	SetupHullLights();
	SetupRunningLights();
	SetupThrusters();
	SetupWeaponBanks();
	SetCameraMode(CameraMode);
	MarkFarShadowCasters();

	if (Movement)
	{
		Movement->OnCollision.AddDynamic(this, &AStarshipPawn::HandleCollision);
	}

	// Post-process overrides we animate.
	FPostProcessSettings& S = PostProcess->Settings;
	S.bOverride_SceneFringeIntensity = true;
	S.bOverride_BloomIntensity = true;
	S.bOverride_ColorGain = true;
	S.bOverride_VignetteIntensity = true;
	S.bOverride_MotionBlurAmount = true;
	S.SceneFringeIntensity = 0.f;
	S.BloomIntensity = 0.675f;
	S.ColorGain = FVector4(1, 1, 1, 1);
	S.VignetteIntensity = 0.4f;
	S.MotionBlurAmount = 0.3f;
	ApplyExposure();

	if (UMaterialInterface* PPMat = WarpPostProcessMaterial.LoadSynchronous())
	{
		// Its shaders made ready now: it is first drawn as the ship jumps, and that frame would otherwise be the engine's
		// stand-in for a view not compiled yet, a pale grid round the edge of the screen (uncooked runs only).
		PPMat->EnsureIsComplete();
		WarpPPMID = UMaterialInstanceDynamic::Create(PPMat, this);
		S.WeightedBlendables.Array.Add(FWeightedBlendable(0.f, WarpPPMID));
		WarpLooksTex = UDistantStarsComponent::MakeLooksTexture(TEXT("WarpLooks"));
		WarpPPMID->SetTextureParameterValue(TEXT("SkyLooks"), WarpLooksTex);
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("Starship: warp post-process material %s not found; warp visuals limited to streaks."), *WarpPostProcessMaterial.ToString());
	}
	SetupBayDoors();
	SlonkMaterials::KeepDecalsOff(*this);
	// Bind after sizing and ground decal suppression. Restored wounds selectively
	// reopen the exterior and remember that it should block decals after repair.
	if (!IsShuttle() && GetGameInstance())
	{
#if WITH_EDITOR
		// Request editor shaders before combat. Cooked builds use the packaged maps.
		if (FApp::CanEverRender())
		{
			for (const TCHAR* Asset : { TEXT("/Game/Slonk/Materials/M_HullScar.M_HullScar"), TEXT("/Game/Slonk/Materials/M_BreachMetal.M_BreachMetal"),
				TEXT("/Game/Slonk/Materials/M_BreachWell.M_BreachWell"), TEXT("/Game/Slonk/Materials/M_BreachArc.M_BreachArc"),
				TEXT("/Game/Slonk/Materials/M_BreachVent.M_BreachVent"), TEXT("/Game/Slonk/Materials/M_PlasmaFire.M_PlasmaFire"),
				TEXT("/Game/Slonk/Materials/M_Containment.M_Containment"), TEXT("/Game/Slonk/Materials/M_SubspaceFront.M_SubspaceFront") })
			{
				if (auto* Mat = LoadObject<UMaterialInterface>(nullptr,Asset)) { Mat->EnsureIsComplete(); }
			}
		}
#endif
		if (auto* Fleet = GetGameInstance()->GetSubsystem<UFleetSubsystem>()) { Fleet->BindFlagship(this); }
	}
}

FVector AStarshipPawn::GetUniversePosition() const
{
	if (const UFloatingOriginComponent* Origin = ASlonkGameMode::FindFloatingOrigin(GetWorld()))
	{
		return Origin->WorldToUniverse(GetActorLocation());
	}
	return GetActorLocation();
}

void AStarshipPawn::UpdateWarpPostProcess()
{
	if (!WarpPPMID)
	{
		return;
	}
	const float Streak = LastStreak;
	const float Flash = LastFlash;
	FPostProcessSettings& S = PostProcess->Settings;
	for (FWeightedBlendable& B : S.WeightedBlendables.Array)
	{
		if (B.Object == WarpPPMID)
		{
			// All or nothing: at a weight between, the engine takes every number the view is given part of the way from its
			// default, the camera's own axes among them, and the sky past the frame's edge was looked up some other way than
			// the camera faced (a rectangle in the sky as the ship jumped). What fades is faded below.
			B.Weight = Streak > 0.001f ? 1.f : 0.f;
		}
	}
	if (Streak <= 0.001f)
	{
		return;
	}

	const bool bRelativistic = WarpVisualMode == EWarpVisualMode::Relativistic;
	const FVector Travel = (Movement && Movement->Velocity.SizeSquared() > 1.0) ? Movement->Velocity.GetSafeNormal() : GetActorForwardVector();

	// Camera frame, taken from the active camera component itself (this runs after the spring arm and the
	// cameras have ticked, and the camera manager will read the same transform for this frame). The classic
	// look wants the direction of travel as a screen point; the relativistic look works per pixel in view
	// space (x right, y up, z forward) and also needs the camera basis to get back to world space for the sky
	// it synthesises where the frame has no light to sample.
	UCameraComponent* Cam = GetActiveCamera();
	const FTransform CamXf = Cam ? Cam->GetComponentTransform() : GetActorTransform();
	const FVector CamLoc = CamXf.GetLocation();
	const FVector CamFwd = CamXf.GetUnitAxis(EAxis::X);
	const FVector CamRight = CamXf.GetUnitAxis(EAxis::Y);
	const FVector CamUp = CamXf.GetUnitAxis(EAxis::Z);
	auto ToView = [&](const FVector& W) { return FVector(W | CamRight, W | CamUp, W | CamFwd); };
	auto AsColor = [](const FVector& W) { return FLinearColor((float)W.X, (float)W.Y, (float)W.Z, 0.f); };

	// Classic: where the direction of travel lands on screen (viewport UV), projected with the camera's own
	// field of view. If it is behind the camera, use the anti-direction and flag it so the shader pushes outward
	// instead of pulling inward.
	float Aspect = 16.f / 9.f;
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		int32 SizeX = 0, SizeY = 0;
		PC->GetViewportSize(SizeX, SizeY);
		if (SizeX > 0 && SizeY > 0)
		{
			Aspect = (float)SizeX / (float)SizeY;
		}
	}
	const FVector TravelView = ToView(Travel);
	const float Behind = TravelView.Z >= 0.0 ? 0.f : 1.f;
	const FVector Dir = TravelView.Z >= 0.0 ? TravelView : -TravelView;
	const float TanHalfX = FMath::Tan(FMath::DegreesToRadians((Cam ? Cam->FieldOfView : 90.f) * 0.5f));
	const float TanHalfY = TanHalfX / FMath::Max(Aspect, 0.1f);
	const float Z = FMath::Max((float)Dir.Z, 0.05f);
	const float ForwardU = FMath::Clamp(0.5f + 0.5f * (float)Dir.X / Z / TanHalfX, -3.f, 4.f);
	const float ForwardV = FMath::Clamp(0.5f - 0.5f * (float)Dir.Y / Z / TanHalfY, -3.f, 4.f);

	// Effective beta for the relativistic look; see RelativisticMaxBeta.
	const double Speed = Movement ? Movement->GetSpeed() : 0.0;
	const double BetaV = Speed / 2.99792458e10;
	const float BetaEff = (float)FMath::Clamp(BetaV / (1.0 + BetaV), 0.0, (double)FMath::Lerp(RelativisticMaxBeta, RelativisticTranswarpMaxBeta, TranswarpFrac));

	// The stars, nebulae and worlds about, for what aberration brings into view from past the edge of the frame, where there is
	// no picture of them to look up: all of them, near and far, as if nothing else of them were drawn (nothing is, there).
	if (bRelativistic && DistantStars && WarpLooksTex)
	{
		TArray<FDistantLook> Looks;
		DistantStars->DescribeSky(CamLoc, true, Looks);
		WarpPPMID->SetScalarParameterValue(TEXT("SkyLookCount"), (float)DistantStars->PackLooks(Looks, WarpLooksTex));
	}

	// Our own hull is drawn straight and must never be sampled as part of the universe. The hull lies within
	// half a ship length of the actor origin, so the exclusion follows the camera's distance from it rather
	// than a fixed depth, which the chase camera's zoom-out would otherwise exceed.
	{
		const float CamDist = (float)FVector::Dist(CamLoc, GetActorLocation());
		const float L = GetShipLengthCm();
		WarpPPMID->SetScalarParameterValue(TEXT("NearExcludeCm"), CamDist + 0.6f * L);
		WarpPPMID->SetScalarParameterValue(TEXT("FarIncludeCm"), CamDist + 1.1f * L);
	}
	// Eased in and out with the jump: the strengths, and how much of the relativistic view there is over the streaks.
	const float Fade = FMath::Clamp(Streak, 0.f, 1.f);
	WarpPPMID->SetScalarParameterValue(TEXT("Mode"), bRelativistic ? Fade : 0.f);
	// (Each view's strength is none where the other has the whole picture, and it is then not worked out: the streaks under a
	// relativistic view as it stands at warp, and that view under the streaks.)
	WarpPPMID->SetScalarParameterValue(TEXT("Strength"), bRelativistic && Fade >= 1.f ? 0.f : Streak * Fade);
	WarpPPMID->SetScalarParameterValue(TEXT("Flash"), Flash * Fade);
	WarpPPMID->SetScalarParameterValue(TEXT("Behind"), Behind);
	WarpPPMID->SetScalarParameterValue(TEXT("Beta"), bRelativistic ? BetaEff * Fade : 0.f);
	WarpPPMID->SetScalarParameterValue(TEXT("Transwarp"), TranswarpFrac * Fade);
	WarpPPMID->SetScalarParameterValue(TEXT("BlurStrength"), ClassicStreakStrength);
	WarpPPMID->SetScalarParameterValue(TEXT("ContractStrength"), RelativisticContraction);
	WarpPPMID->SetScalarParameterValue(TEXT("DopplerStrength"), RelativisticDoppler);
	WarpPPMID->SetScalarParameterValue(TEXT("SkyDepthCm"), (float)(StarSphereRadius * 0.5));
	WarpPPMID->SetVectorParameterValue(TEXT("ForwardUV"), FLinearColor(ForwardU, ForwardV, 0.f, 0.f));
	WarpPPMID->SetVectorParameterValue(TEXT("TravelView"), AsColor(TravelView));
	WarpPPMID->SetVectorParameterValue(TEXT("CamRight"), AsColor(CamRight));
	WarpPPMID->SetVectorParameterValue(TEXT("CamUp"), AsColor(CamUp));
	WarpPPMID->SetVectorParameterValue(TEXT("CamFwd"), AsColor(CamFwd));
}

void AStarshipPawn::ApplyExposure()
{
	FPostProcessSettings& S = PostProcess->Settings;
	const bool bLock = LockedExposureEV > -100.f;
	S.bOverride_AutoExposureMinBrightness = bLock;
	S.bOverride_AutoExposureMaxBrightness = bLock;
	// (Among a giant's decks, opened up as an eye would be: by DeckAdapt stops from their tops down over their top tenth.)
	float Adapt = 0.f;
	if (const APlanetBody* Giant = Movement ? Cast<APlanetBody>(Movement->GroundBody.Get()) : nullptr; Giant && Giant->IsGiant() && Giant->GetGiantDecksMaterial())
	{
		float BottomKm = 0.f, TopKm = 0.f;
		Giant->GiantDeckSpanKm(BottomKm, TopKm);
		const float Depth = (float)((Movement->AltitudeAGLCm / 1.0e5 - BottomKm) / FMath::Max(TopKm - BottomKm, 1.f));
		Adapt = FMath::Max(CVarGiantDeckAdapt.GetValueOnGameThread(), 0.f) * (1.f - FMath::SmoothStep(0.9f, 1.1f, Depth));
	}
	S.AutoExposureMinBrightness = LockedExposureEV - Adapt;
	S.AutoExposureMaxBrightness = LockedExposureEV - Adapt;
}

void AStarshipPawn::ApplyHullWindows(float Scale, const FQuat& Rot, const FVector& RelLoc)
{
	if (!ShipMesh)
	{
		return;
	}
	if (!HullWindowsMID)
	{
		UMaterialInterface* Mat = HullWindowMaterial.LoadSynchronous();
		if (!Mat)
		{
			return;
		}
		HullWindowsMID = UMaterialInstanceDynamic::Create(Mat, this);
		ShipMesh->SetOverlayMaterial(HullWindowsMID);
	}
	auto V = [](const FVector& X) { return FLinearColor((float)X.X, (float)X.Y, (float)X.Z, 0.f); };
	// Where the saucer rim actually is: the mesh vertices on the outer 4% of the saucer radius give its height
	// and thickness, so the window band lands on the rim whatever the mesh's vertical layout.
	FVector SaucerCenter = WindowSaucerCenter;
	float SaucerThickness = WindowSaucerThickness;
	if (bAutoSaucerRim && ShipMesh->GetStaticMesh() && ShipMesh->GetStaticMesh()->GetRenderData() && ShipMesh->GetStaticMesh()->GetRenderData()->LODResources.Num() > 0)
	{
		const FPositionVertexBuffer& PB = ShipMesh->GetStaticMesh()->GetRenderData()->LODResources[0].VertexBuffers.PositionVertexBuffer;
		if (PointsReadable(*ShipMesh->GetStaticMesh()))
		{
			const FTransform MeshToPawn(Rot, RelLoc, FVector(Scale));
			double SumZ = 0.0, MinZ = 1e30, MaxZ = -1e30;
			int32 Count = 0;
			for (uint32 i = 0; i < PB.GetNumVertices(); ++i)
			{
				const FVector P = MeshToPawn.TransformPosition(FVector(PB.VertexPosition(i)));
				const double R = FVector2D(P.X - SaucerCenter.X, P.Y - SaucerCenter.Y).Size();
				if (R > WindowSaucerRadius * 0.96 && R < WindowSaucerRadius * 1.01 && FMath::Abs(P.Y) > WindowSaucerRadius * 0.3)
				{
					SumZ += P.Z; MinZ = FMath::Min(MinZ, P.Z); MaxZ = FMath::Max(MaxZ, P.Z); ++Count;
				}
			}
			if (Count >= 8)
			{
				SaucerCenter.Z = SumZ / Count;
				SaucerThickness = FMath::Max((float)(MaxZ - MinZ) * 0.5f, 300.f);
			}
			UE_LOG(LogTemp, Log, TEXT("Starship windows: saucer rim verts %d, z %.0f, thickness %.0f (mesh scale %.3f)"), Count, SaucerCenter.Z, SaucerThickness, Scale);
		}
	}
	// Mesh space -> pawn space, so the window zones can be stated in the same frame as the lights and floods.
	HullWindowsMID->SetScalarParameterValue(TEXT("MeshScale"), Scale);
	HullWindowsMID->SetVectorParameterValue(TEXT("MeshRelLoc"), V(RelLoc));
	HullWindowsMID->SetVectorParameterValue(TEXT("AxisX"), V(Rot.RotateVector(FVector::XAxisVector)));
	HullWindowsMID->SetVectorParameterValue(TEXT("AxisY"), V(Rot.RotateVector(FVector::YAxisVector)));
	HullWindowsMID->SetVectorParameterValue(TEXT("AxisZ"), V(Rot.RotateVector(FVector::ZAxisVector)));
	HullWindowsMID->SetVectorParameterValue(TEXT("WindowSaucerCenter"), V(SaucerCenter));
	HullWindowsMID->SetScalarParameterValue(TEXT("WindowSaucerRadius"), WindowSaucerRadius);
	HullWindowsMID->SetScalarParameterValue(TEXT("WindowSaucerThickness"), SaucerThickness);
	HullWindowsMID->SetScalarParameterValue(TEXT("WindowHullMaxY"), WindowHullMaxY);
	HullWindowsMID->SetScalarParameterValue(TEXT("WindowHullMaxZ"), WindowHullMaxZ);
	HullWindowsMID->SetScalarParameterValue(TEXT("WindowHullMinZ"), WindowHullMinZ);
	HullWindowsMID->SetScalarParameterValue(TEXT("WindowHullMinX"), WindowHullMinX);
	HullWindowsMID->SetScalarParameterValue(TEXT("WindowHullMaxX"), WindowHullMaxX);
	HullWindowsMID->SetVectorParameterValue(TEXT("WindowExcludeAMin"), V(WindowExcludeDeflectorMin));
	HullWindowsMID->SetVectorParameterValue(TEXT("WindowExcludeAMax"), V(WindowExcludeDeflectorMax));
	HullWindowsMID->SetVectorParameterValue(TEXT("WindowExcludeBMin"), V(WindowExcludeTorpedoMin));
	HullWindowsMID->SetVectorParameterValue(TEXT("WindowExcludeBMax"), V(WindowExcludeTorpedoMax));
	HullWindowsMID->SetVectorParameterValue(TEXT("PatchAMin"), V(DeflectorPatchMin)); HullWindowsMID->SetVectorParameterValue(TEXT("PatchAMax"), V(DeflectorPatchMax));
	HullWindowsMID->SetVectorParameterValue(TEXT("PatchADir"), FLinearColor(1.f, 0.f, 0.f, 0.f));
	HullWindowsMID->SetScalarParameterValue(TEXT("PatchAFacing"), DeflectorFacing);
	HullWindowsMID->SetScalarParameterValue(TEXT("BridgeRadius"), BridgeWindowRadius);
	HullWindowsMID->SetScalarParameterValue(TEXT("BridgeMinZ"), BridgeWindowMinZ);
	HullWindowsMID->SetScalarParameterValue(TEXT("BridgeMaxZ"), BridgeWindowMaxZ);
	HullWindowsMID->SetScalarParameterValue(TEXT("WindowPitch"), WindowPitch);
	HullWindowsMID->SetScalarParameterValue(TEXT("WindowDeck"), WindowDeck);
	HullWindowsMID->SetScalarParameterValue(TEXT("WindowGlow"), WindowGlow);
	HullWindowsMID->SetScalarParameterValue(TEXT("WindowOnFraction"), WindowOnFraction);
	HullWindowsMID->SetScalarParameterValue(TEXT("WindowPeriod"), WindowPeriod);
}


void AStarshipPawn::ApplyHullSkinParams()
{
	if (!ShipMesh)
	{
		return;
	}
	auto V = [](const FVector& X) { return FLinearColor((float)X.X, (float)X.Y, (float)X.Z, 0.f); };
	const float Scale = (float)ShipMesh->GetRelativeScale3D().X;
	const FQuat Rot = ShipMesh->GetRelativeRotation().Quaternion();
	const FVector RelLoc = ShipMesh->GetRelativeLocation();
	// The skin material keys lamps off the diffuse map; it needs the same mesh->pawn transform as the overlay for its boxes.
	auto SetSkin = [&](UMaterialInstanceDynamic* Mid, int32 i)
	{
		if (!Mid)
		{
			return;
		}
		Mid->SetScalarParameterValue(TEXT("MeshScale"), Scale);
		// Express the same saucer frame in imported mesh space for both
		// the painted hull and its masked stern, without moving the UV maps.
		const float Unit=FMath::Max(Scale,UE_SMALL_NUMBER);
		Mid->SetVectorParameterValue(TEXT("PlateOrigin"),V(Rot.UnrotateVector(WindowSaucerCenter-RelLoc)/Unit));
		Mid->SetVectorParameterValue(TEXT("PlateForward"),V(Rot.UnrotateVector(FVector::ForwardVector)));
		Mid->SetVectorParameterValue(TEXT("PlateSide"),V(Rot.UnrotateVector(FVector::RightVector)));
		Mid->SetVectorParameterValue(TEXT("PlateUp"),V(Rot.UnrotateVector(FVector::UpVector)));
		Mid->SetScalarParameterValue(TEXT("PlateRadius"),WindowSaucerRadius/Unit);
		Mid->SetScalarParameterValue(TEXT("PlateStrength"),i==ThrusterMaterialIndex || Mid==DoorSkin ? 0.f:.74f);
		Mid->SetVectorParameterValue(TEXT("MeshRelLoc"), V(RelLoc));
		Mid->SetVectorParameterValue(TEXT("AxisX"), V(Rot.RotateVector(FVector::XAxisVector)));
		Mid->SetVectorParameterValue(TEXT("AxisY"), V(Rot.RotateVector(FVector::YAxisVector)));
		Mid->SetVectorParameterValue(TEXT("AxisZ"), V(Rot.RotateVector(FVector::ZAxisVector)));
		if (i != ThrusterMaterialIndex)
		{
			Mid->SetScalarParameterValue(TEXT("BlueKeyGlow"), BlueKeyGlow);
			Mid->SetScalarParameterValue(TEXT("RedKeyGlow"), RedKeyGlow);
		}
		Mid->SetVectorParameterValue(TEXT("RedKeyAMin"), V(RedKeyTailMin)); Mid->SetVectorParameterValue(TEXT("RedKeyAMax"), V(RedKeyTailMax));
		Mid->SetVectorParameterValue(TEXT("RedKeyBMin"), V(TorpedoPatchMin)); Mid->SetVectorParameterValue(TEXT("RedKeyBMax"), V(TorpedoPatchMax));
		Mid->SetVectorParameterValue(TEXT("SlotBoxMin"), V(TorpedoPatchMin)); Mid->SetVectorParameterValue(TEXT("SlotBoxMax"), V(TorpedoPatchMax));
		Mid->SetVectorParameterValue(TEXT("SlotColor"), TorpedoBayGlowColor);
		Mid->SetVectorParameterValue(TEXT("TubeCentre"), V(TorpedoTubeCentre));
		Mid->SetVectorParameterValue(TEXT("TubeSize"), V(TorpedoTubeSize));
	};
	for (int32 i = 0; i < HullMaterials.Num(); ++i) { SetSkin(HullMaterials[i], i); }
	SetSkin(DoorSkin, SternSlotIndex);
	// The torpedoes leave from the tube mouths, just proud of the housing face so they never spawn inside the recess.
	if (Weapons)
	{
		const double Face = TorpedoTubeCentre.X + 100.0;
		Weapons->TorpedoTubeOffsets = { FVector(Face, -TorpedoTubeCentre.Y, TorpedoTubeCentre.Z), FVector(Face, TorpedoTubeCentre.Y, TorpedoTubeCentre.Z) };
	}
}

void AStarshipPawn::SetupHullMaterials()
{
	if (UMaterialInterface* Stars = StarMaterial.LoadSynchronous())
	{
		StarSphereMID = UMaterialInstanceDynamic::Create(Stars, this);
		StarSphere->SetMaterial(0, StarSphereMID);
		StarSphereMID->SetScalarParameterValue(TEXT("Fade"), StarFieldFade);
	}
	else
	{
		StarSphere->SetVisibility(false);
	}
	HullMaterials.Reset();
	HullSlotSources.Reset();
	DoorSkin = nullptr;
	SternSlotIndex = INDEX_NONE;
	ThrusterMaterialIndex = INDEX_NONE;
	if (!ShipMesh || !ShipMesh->GetStaticMesh())
	{
		return;
	}
	const int32 NumMaterials = ShipMesh->GetNumMaterials();
	UMaterialInterface* Skin = HullSkinMaterial.LoadSynchronous();
	for (int32 i = 0; i < NumMaterials; ++i)
	{
		HullSlotSources.Add(ShipMesh->GetMaterial(i));
	}
	for (int32 i = 0; i < NumMaterials; ++i)
	{
		// Our own skin material, fed the imported slot's textures.
		UMaterialInstanceDynamic* Mid = Skin ? MakeHullSkin(i, Skin) : nullptr;
		if (Mid)
		{
			ShipMesh->SetMaterial(i, Mid);
		}
		else
		{
			Mid = ShipMesh->CreateAndSetMaterialInstanceDynamic(i);
		}
		HullMaterials.Add(Mid);
	}
	ThrusterMaterialIndex = ShipMesh->GetMaterialIndex(ThrusterSlotName);
	if (HullMaterials.IsValidIndex(ThrusterMaterialIndex) && HullMaterials[ThrusterMaterialIndex])
	{
		// The grille's plating is red paint, not a lamp: no colour keying there, its glow map is the lamp.
		HullMaterials[ThrusterMaterialIndex]->SetScalarParameterValue(TEXT("BlueKeyGlow"), 0.f);
		HullMaterials[ThrusterMaterialIndex]->SetScalarParameterValue(TEXT("RedKeyGlow"), 0.f);
	}
	ApplyHullSkinParams();
}

UMaterialInstanceDynamic* AStarshipPawn::MakeHullSkin(int32 Slot, UMaterialInterface* Parent)
{
	UMaterialInterface* Orig = HullSlotSources.IsValidIndex(Slot) ? HullSlotSources[Slot].Get() : nullptr;
	if (!Parent || !Orig || !ShipMesh) { return nullptr; }
	if (IsEnterpriseAMesh(ShipMesh))
	{
		const FString Path=Parent->GetPathName();
		const bool Masked=Path==TEXT("/Game/Slonk/Materials/M_ConstitutionMasked.M_ConstitutionMasked");
		if (Masked || Path==TEXT("/Game/Slonk/Materials/M_Constitution.M_Constitution"))
		{
			const TCHAR* Asset=Masked?
				TEXT("/Game/Slonk/Materials/Plating/M_ConstitutionMasked_Plated.M_ConstitutionMasked_Plated"):
				TEXT("/Game/Slonk/Materials/Plating/M_Constitution_Plated.M_Constitution_Plated");
			if (auto* Plated=LoadObject<UMaterialInterface>(nullptr,Asset)) { Parent=Plated; }
		}
	}
	UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(Parent, this);
	static const TPair<FName, FName> TexParams[] = { { TEXT("DiffuseColorMap"), TEXT("Diffuse") }, { TEXT("EmissiveColorMap"), TEXT("Glow") }, { TEXT("NormalMap"), TEXT("Normal") } };
	for (const auto& Pair : TexParams)
	{
		UTexture* Tex = nullptr;
		if (Orig->GetTextureParameterValue(FHashedMaterialParameterInfo(Pair.Key), Tex) && Tex)
		{
			Mid->SetTextureParameterValue(Pair.Value, Tex);
		}
	}
	// Roughness (from the set's specular map) and baked occlusion, by slot name: the imported instances never
	// referenced them.
	const FString SlotName = ShipMesh->GetMaterialSlotNames().IsValidIndex(Slot) ? ShipMesh->GetMaterialSlotNames()[Slot].ToString() : FString();
	if (SlotName.StartsWith(TEXT("Constitution_")))
	{
		const FString Base = FString::Printf(TEXT("/Game/Enterprise/Fed_TMP_%s_"), *SlotName);
		if (UTexture* Rough = LoadObject<UTexture>(nullptr, *(Base + TEXT("ROUGH"))))
		{
			Mid->SetTextureParameterValue(TEXT("Rough"), Rough);
		}
		if (UTexture* AO = LoadObject<UTexture>(nullptr, *(Base + TEXT("AO"))))
		{
			Mid->SetTextureParameterValue(TEXT("AO"), AO);
		}
	}
	else
	{
		// The impulse grille has no such maps: plain roughness, no occlusion.
		Mid->SetScalarParameterValue(TEXT("RoughMapWeight"), 0.f);
		Mid->SetScalarParameterValue(TEXT("AOStrength"), 0.f);
	}
	return Mid;
}

void AStarshipPawn::SetupHullLights()
{
	for (UPointLightComponent* L : HullLights)
	{
		if (L)
		{
			L->DestroyComponent();
		}
	}
	HullLights.Reset();

	for (const FStarshipLightSpec& Spec : LightSpecs)
	{
		UPointLightComponent* Light = NewObject<UPointLightComponent>(this, Spec.Name.IsNone() ? NAME_None : Spec.Name);
		if (!Light)
		{
			continue;
		}
		Light->SetupAttachment(CollisionBox);
		Light->SetRelativeLocation(Spec.Offset);
		Light->SetIntensityUnits(ELightUnits::Candelas);
		Light->SetIntensity(Spec.Intensity);
		Light->SetAttenuationRadius(Spec.AttenuationRadius);
		Light->SetLightColor(Spec.Color);
		Light->CastShadows = false;
		Light->SetMobility(EComponentMobility::Movable);
		Light->RegisterComponent();
		HullLights.Add(Light);
	}
}

void AStarshipPawn::HandleCollision(const FHitResult& Hit)
{
	AddCameraShake(0.8f); bStruck = true;
	if (DockPilot) { DockPilot->Struck(); }
	if (ShieldUp <= 0.f)
	{
		// The shields are what a bump wears, when they are up. Down, it is the plating: a point for every kilometre a second she
		// came in at, four at most, and nothing for a nudge at the dock.
		const float Loss = Movement ? FMath::Min((float)(Movement->ImpactSpeed / 1.0e5), 4.f) : 0.f; const double Now = GetWorld()->GetTimeSeconds();
		if (Loss < 0.05f || Now - LastScrape < 2.0) { return; }
		LastScrape = Now; HullIntegrity = FMath::Max(HullIntegrity - Loss, 1.f);
		if (Systems) { Systems->Report(EStation::Engineering, FString::Printf(TEXT("We've hit something, with nothing between it and the plating. Hull at %d percent."), FMath::RoundToInt(HullIntegrity)), FLinearColor(1.f, 0.7f, 0.5f), EReportGrade::Urgent); }
		return;
	}
	if (Shield)
	{
		const FVector Point = Hit.ImpactPoint.IsNearlyZero() ? GetActorLocation() + GetActorForwardVector() * GetShipLengthCm() * 0.5f : FVector(Hit.ImpactPoint);
		Shield->RegisterImpact(Point, 1.5f);
	}
	for (float& F : ShieldFacing) { F = FMath::Max(F - 4.f, 0.f); }
	ShieldStrength = (ShieldFacing[0] + ShieldFacing[1] + ShieldFacing[2] + ShieldFacing[3]) * 0.25f;
	ShieldRechargeTimer = ShieldRechargeDelay;
}

void AStarshipPawn::Graze(float Points)
{
	AddCameraShake(1.f); LastScrape = GetWorld()->GetTimeSeconds();
	// (With the shields up it is they that are worn.)
	if (ShieldUp > 0.f)
	{
		for (float& F : ShieldFacing) { F = FMath::Max(F - 4.f, 0.f); }
		ShieldStrength = (ShieldFacing[0] + ShieldFacing[1] + ShieldFacing[2] + ShieldFacing[3]) * 0.25f; ShieldRechargeTimer = ShieldRechargeDelay;
		if (Systems) { Systems->Report(EStation::Engineering, TEXT("We've scraped along something. The shields took it."), FLinearColor(1.f, 0.7f, 0.5f), EReportGrade::Urgent); }
		return;
	}
	HullIntegrity = FMath::Max(HullIntegrity - Points, 1.f);
	if (Systems) { Systems->Report(EStation::Engineering, FString::Printf(TEXT("We've scraped the hull along something. %d percent."), FMath::RoundToInt(HullIntegrity)), FLinearColor(1.f, 0.7f, 0.5f), EReportGrade::Urgent); }
}

void AStarshipPawn::HelmForTest(float DeltaTime) { TickHarbour(DeltaTime); TickClock(DeltaTime); TickAutopilot(DeltaTime); TickComeAbout(DeltaTime); TickHeight(DeltaTime); if (DockPilot) { DockPilot->Fly(DeltaTime); } TickBreakOff(DeltaTime); TickEvade(DeltaTime); }

bool AStarshipPawn::DockHasHelm() const { return DockPilot && DockPilot->HasHelm(); }

float AStarshipPawn::ShieldsStop(int32 Facing, float Damage)
{
	// (Shields on their way up stop a part of it, and shields that are down none.)
	float Stopped = 0.f;
	if (Facing >= 0)
	{
		Stopped = FMath::Min(ShieldFacing[Facing], Damage * ShieldUp);
		ShieldFacing[Facing] -= Stopped;
	}
	else
	{
		const float Total = ShieldFacing[0] + ShieldFacing[1] + ShieldFacing[2] + ShieldFacing[3];
		Stopped = FMath::Min(Total, Damage * ShieldUp);
		if (Total > 0.f) { for (int32 i = 0; i < 4; ++i) { ShieldFacing[i] -= Stopped * ShieldFacing[i] / Total; } }
	}
	ShieldStrength = (ShieldFacing[0] + ShieldFacing[1] + ShieldFacing[2] + ShieldFacing[3]) * 0.25f;
	return Stopped;
}

void AStarshipPawn::TickShields(float DeltaTime, float SimDt)
{
	const bool bShieldsWanted = ShieldsOrdered();
	if (bShieldsWanted && ShieldUp <= 0.f && Shield && !IsShuttle())
	{
		// The bubble shows for a moment as it closes round her.
		for (const FVector& At : { FVector(1.0, 0.0, 0.0), FVector(-1.0, 0.0, 0.0), FVector(0.0, 1.0, 0.0), FVector(0.0, -1.0, 0.0) }) { Shield->RegisterImpact(GetActorTransform().TransformPosition(At * GetShipLengthCm()), 0.35f); }
	}
	ShieldUp = IsShuttle() ? 1.f : FMath::FInterpConstantTo(ShieldUp, bShieldsWanted ? 1.f : 0.f, DeltaTime, 1.f / FMath::Max(bShieldsWanted ? ShieldRaiseSeconds : ShieldLowerSeconds, 0.01f));
	ShieldRechargeTimer -= SimDt;
	if (ShieldRechargeTimer <= 0.f)
	{
		for (int32 i = 0; i < 4; ++i) { ShieldFacing[i] = FMath::Min(ShieldFacing[i] + ShieldRechargePerSecond * SimDt, ShieldFacingMax[i]); }
	}
	for (int32 i = 0; i < 4; ++i) { ShieldFacing[i] = FMath::Min(ShieldFacing[i], ShieldFacingMax[i]); }
	ShieldStrength = (ShieldFacing[0] + ShieldFacing[1] + ShieldFacing[2] + ShieldFacing[3]) * 0.25f;
}

bool AStarshipPawn::ShieldsOrdered() const { return IsShuttle() || !Systems || Systems->GetAlert() != EAlertState::Green; }

FString AStarshipPawn::ShieldText() const
{
	const int32 Charge = FMath::RoundToInt(GetShieldFraction() * 100.f);
	if (!ShieldsOrdered()) { return ShieldUp > 0.f ? FString(TEXT("Coming down")) : Charge >= 99 ? FString(TEXT("Down")) : FString::Printf(TEXT("Down, charged %d%%"), Charge); }
	return ShieldUp < 1.f ? FString(TEXT("Going up")) : FString::Printf(TEXT("%d%%"), Charge);
}

int32 AStarshipPawn::ShieldFacingOf(const FVector& WorldPoint) const
{
	return ShieldFacingOfLocal(GetActorTransform().InverseTransformPosition(WorldPoint));
}

int32 AStarshipPawn::ShieldFacingOfLocal(const FVector& L) const
{
	// The hull is long: a point counts as fore or aft only when it is clearly ahead of or behind the beam.
	const double Fx = L.X / FMath::Max(GetShipLengthCm() * 0.5, 1.0), Fy = L.Y / FMath::Max(ShipWidthMeters * 50.0, 1.0);
	return FMath::Abs(Fx) >= FMath::Abs(Fy) ? (Fx >= 0.0 ? 0 : 1) : (Fy >= 0.0 ? 3 : 2);
}

float AStarshipPawn::TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	const float Applied = Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
	if (Applied > 0.f) { TakeHit(Applied, DamageEvent, DamageCauser); }
	return Applied;
}

void AStarshipPawn::TakeHit(float Applied, const FDamageEvent& DamageEvent, AActor* DamageCauser)
{
	// Whoever fires on us is an enemy from then on, whatever she is about later. (A torpedo's owner fired it.)
	AActor* From = DamageCauser && !DamageCauser->IsA<ASpaceVessel>() && DamageCauser->GetOwner() ? DamageCauser->GetOwner() : DamageCauser;
	if (ASpaceVessel* Foe = Cast<ASpaceVessel>(From)) { Foe->bHasHitUs = true; }
	FVector Point = GetActorLocation();
	FVector Dir = FVector::ZeroVector;
	bool bLocated = false;
	if (DamageEvent.IsOfType(FPointDamageEvent::ClassID))
	{
		const FPointDamageEvent& PE = static_cast<const FPointDamageEvent&>(DamageEvent);
		Point = PE.HitInfo.ImpactPoint; Dir = PE.ShotDirection; bLocated = !Point.IsNearlyZero();
	}
	else if (DamageEvent.IsOfType(FRadialDamageEvent::ClassID))
	{
		// The origin is the blast, somewhere off the hull: it gives the direction, but the mark and the compartment
		// belong where the blast reached us, the trace's contact when the engine found one, else the origin pulled
		// into the hull's box.
		const FRadialDamageEvent& RE = static_cast<const FRadialDamageEvent&>(DamageEvent);
		Dir = (GetActorLocation() - RE.Origin).GetSafeNormal(); bLocated = true;
		Point = RE.Origin;
		bool bContact = false;
		// (the engine fakes a hit at the component's centre when its trace found nothing: only a real blocking hit counts)
		for (const FHitResult& H : RE.ComponentHits) { if (H.bBlockingHit && H.GetActor() == this && !H.ImpactPoint.IsNearlyZero()) { Point = H.ImpactPoint; bContact = true; break; } }
		if (!bContact)
		{
			const FTransform& T = GetActorTransform();
			const FVector Ext(GetShipLengthCm() * 0.5f, ShipWidthMeters * 50.f, ShipHeightMeters * 50.f);
			const FVector L = T.InverseTransformPosition(RE.Origin);
			Point = T.TransformPosition(FVector(FMath::Clamp(L.X, -Ext.X, Ext.X), FMath::Clamp(L.Y, -Ext.Y, Ext.Y), FMath::Clamp(L.Z, -Ext.Z, Ext.Z)));
		}
	}
	else if (DamageCauser)
	{
		Point = DamageCauser->GetActorLocation();
		Dir = (GetActorLocation() - Point).GetSafeNormal(); bLocated = true;
	}
	// The facing the hit lands on takes it; what it cannot hold goes through to the hull there. Damage with no place
	// (the crush of an atmosphere, a scripted hit) is borne by the whole grid, each facing giving in proportion.
	const int32 Struck = bLocated ? ShieldFacingOf(Point) : -1;
	const float Absorbed = ShieldsStop(Struck, Applied);
	const auto* Photon = Cast<APhotonTorpedo>(DamageCauser);
	const FVector Path = Photon && Photon->StruckDirectly(this) ? Photon->GetActorForwardVector() : Dir;
	if (bLocated && Shield && Absorbed > 0.f)
	{
		const FVector Origin = DamageEvent.IsOfType(FRadialDamageEvent::ClassID) ? static_cast<const FRadialDamageEvent&>(DamageEvent).Origin : Point;
		const FVector Contact = SlonkImpact::ShellPoint(Shield->GetComponentTransform(), Origin, Path);
		Shield->RegisterImpact(Contact, FMath::Clamp(Absorbed / 10.f, .3f, 3.f));
	}
	HullIntegrity = FMath::Max(HullIntegrity - (Applied - Absorbed) * 0.5f, 1.f);
	const bool bBlast = DamageEvent.IsOfType(FRadialDamageEvent::ClassID);
	if (bLocated && Applied > Absorbed && (bBlast || DamageEvent.IsOfType(FPointDamageEvent::ClassID)))
	{
		const FVector Source = bBlast ? static_cast<const FRadialDamageEvent&>(DamageEvent).Origin : Point;
		LastPenetration.LocalPoint = GetActorTransform().InverseTransformPosition(Source);
		LastPenetration.Penetration = Applied - Absorbed;
		LastPenetration.Source = DamageCauser && DamageCauser->IsA<APhotonTorpedo>() ? DamageCauser->GetOwner() : DamageCauser;
		LastPenetration.Drive = UHullScarComponent::DriveAt(this, LastPenetration.LocalPoint);
		UHullScarComponent::Strike(ShipMesh, Source, Path, Applied - Absorbed, bBlast, &DamageEvent);
	}
	if (Watch) { Watch->Struck(Struck, DamageCauser, Struck >= 0 ? ShieldFacing[Struck] / FMath::Max(ShieldFacingMax[Struck], 1.f) : 1.f, ShieldUp > 0.5f, bBlast && !DamageCauser); }
	if (Systems)
	{
		if (bLocated)
		{
			const FTransform& T = GetActorTransform();
			const FVector LocalPoint = T.InverseTransformPosition(Point);
			Systems->MarkHit(LocalPoint, ShieldFacingOf(Point), Applied - Absorbed > 0.f);
			Systems->OnHitAt(Applied, Applied - Absorbed, LocalPoint, T.InverseTransformVectorNoScale(Dir));
		}
		else { Systems->OnHit(Applied, Applied - Absorbed); }
		// She is not to be shot to pieces: at the end of her hull she is beaten, by whoever it was.
		if (HullIntegrity <= 1.01f && !IsShuttle()) { if (const ASpaceVessel* Victor = Cast<ASpaceVessel>(From)) { Systems->Beaten(*Victor, false); } }
	}
	ShieldRechargeTimer = ShieldRechargeDelay;
	AddCameraShake(FMath::Clamp(Applied / 40.f, 0.05f, 0.6f));
}

void AStarshipPawn::ToggleTractorBeam()
{
	if (!TractorBeam)
	{
		return;
	}
	if (TractorBeam->IsBeamActive())
	{
		TractorBeam->Release();
		return;
	}
	AActor* Candidate = Weapons ? Weapons->LockedTarget.Get() : nullptr;
	if (!Candidate)
	{
		AStarshipHUD* H = PlayerHUD();
		FNavObject Info;
		if (H && H->GetNavTargetInfo(Info))
		{
			Candidate = Info.Actor;
		}
	}
	TractorBeam->Engage(Candidate);
}

void AStarshipPawn::AddCameraShake(float Amplitude)
{
	ShakeAmplitude = FMath::Clamp(ShakeAmplitude + Amplitude, 0.f, 2.f);
}

UCameraComponent* AStarshipPawn::GetActiveCamera() const
{
	switch (CameraMode)
	{
	case EStarshipCameraMode::Bridge: return BridgeCamera;
	case EStarshipCameraMode::Chase: return ChaseCamera;
	default: return CinematicCamera;
	}
}

void AStarshipPawn::SetCameraMode(EStarshipCameraMode Mode)
{
	CameraMode = Mode; LeansTo = EBridgeLean::Back; LeanLook = FRotator::ZeroRotator; LeanFrom = FVector::ZeroVector; LeanFov = 0.f;
	ChaseCamera->SetActive(Mode == EStarshipCameraMode::Chase);
	BridgeCamera->SetActive(Mode == EStarshipCameraMode::Bridge);
	CinematicCamera->SetActive(Mode != EStarshipCameraMode::Chase && Mode != EStarshipCameraMode::Bridge);
	ApplyViewVisibility();
	AttachStreaksToActiveCamera();
}

bool AStarshipPawn::SeesBridge() const
{
	// The seated bridge view counts only while someone sits: with the captain out on the hull or beamed down the
	// camera mode is left at Bridge, but they must see the ship.
	// ...and only while the player is at this ship's controls: from the shuttle (or any other viewer) she is a ship
	// seen from outside whatever her own camera mode was left at.
	return SitsOnBridge() || ShownRoom == EShipRoom::Bridge;
}

void AStarshipPawn::ApplyViewVisibility()
{
	// Hide the hull from the bridge so the saucer doesn't fill the lens, and from anyone walking the decks.
	const bool bInside = ShownRoom != EShipRoom::Count, bBridge = SeesBridge();
	// The shuttle bay keeps the hull: its throat is the stern recess itself (two-sided, so its walls read from
	// within), the clamshell door is the hull's own, and the rest of the ship shows through the open door.
	const bool bHullShown = (!bBridge && !bInside) || ShownRoom == EShipRoom::ShuttleBay;
	ShipMesh->SetOwnerNoSee(false);
	ShipMesh->SetVisibility(bHullShown);
	if (RunningLights) { RunningLights->SetVisibility(!bBridge && !bInside, true); }
	if (BridgeInterior) { BridgeInterior->SetVisibility(bBridge, true); }
	if (BayDoors) { BayDoors->SetShown(bHullShown); }
	// On boarding the launch camera is already inside the bay, one tick before the doors move.
	if (Interior) { Interior->SetBayShownFromOutside(bHullShown && !bInside && BayDoors && (BayDoors->WantsOpen() || !BayDoors->IsClosed())); }
}

void AStarshipPawn::SetInteriorRoom(EShipRoom Room)
{
	SetInteriorPlace(Interior && Room != EShipRoom::Count ? Interior->IndexOf(Room) : INDEX_NONE);
}

void AStarshipPawn::SetInteriorPlace(int32 Place)
{
	ShownPlace = Place;
	ShownRoom = Interior ? Interior->KindOf(Place) : EShipRoom::Count;
	if (Interior)
	{
		const APersonPawn* P = ActivePerson.Get();
		const FVector Feet = P && P->IsAboard() ? P->FeetInCraft() : FVector::ZeroVector;
		Interior->ShowPlace(ShownRoom == EShipRoom::Bridge ? INDEX_NONE : Place, P && P->IsAboard() ? &Feet : nullptr);
	}
	if (BridgeInterior) { BridgeInterior->SetWalkCollision(ShownRoom == EShipRoom::Bridge); }
	ApplyViewVisibility();
}

void AStarshipPawn::CycleCameraMode()
{
	switch (CameraMode)
	{
	case EStarshipCameraMode::Chase: SetCameraMode(EStarshipCameraMode::Bridge); break;
	case EStarshipCameraMode::Bridge: SetCameraMode(EStarshipCameraMode::Cinematic); break;
	case EStarshipCameraMode::Cinematic: SetCameraMode(EStarshipCameraMode::Front); break;
	case EStarshipCameraMode::Front: SetCameraMode(EStarshipCameraMode::Port); break;
	case EStarshipCameraMode::Port: SetCameraMode(EStarshipCameraMode::Starboard); break;
	case EStarshipCameraMode::Starboard: SetCameraMode(EStarshipCameraMode::Top); break;
	case EStarshipCameraMode::Top: SetCameraMode(EStarshipCameraMode::Bottom); break;
	case EStarshipCameraMode::Bottom: SetCameraMode(EStarshipCameraMode::Stern); break;
	default: SetCameraMode(EStarshipCameraMode::Chase); break;
	}
}

void AStarshipPawn::AttachStreaksToActiveCamera()
{
	if (UCameraComponent* Cam = GetActiveCamera())
	{
		WarpStreaks->AttachToComponent(Cam, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
		WarpStreaks->SetRelativeLocation(FVector::ZeroVector);
	}
}

void AStarshipPawn::AddLookInput(float YawDegrees, float PitchDegrees)
{
	FreeLookAngles.X = FMath::Clamp(FreeLookAngles.X + YawDegrees, -170.f, 170.f);
	FreeLookAngles.Y = FMath::Clamp(FreeLookAngles.Y + PitchDegrees, -80.f, 80.f);
}

void AStarshipPawn::AdjustChaseZoom(float Steps)
{
	// Each wheel notch moves the chase distance by ~15%; the zoom sticks until R resets it.
	ChaseZoom = FMath::Clamp(ChaseZoom * FMath::Pow(0.85f, Steps), MinChaseZoom, MaxChaseZoom);
}

void AStarshipPawn::ResetCamera()
{
	FreeLookAngles = FVector2D::ZeroVector;
	ChaseZoom = 1.f;
	SetCameraMode(EStarshipCameraMode::Chase);
}

void AStarshipPawn::Tick(float DeltaTime)
{
	if (BayDoors)
	{
		// The bay shows from outside while the doors are anything but shut.
		const bool bClosed = BayDoors->IsClosed();
		if (bClosed != bBayDoorsWereClosed) { bBayDoorsWereClosed = bClosed; ApplyViewVisibility(); }
	}
	FSlonkScopeTimer SlonkTimer_(TEXT("Tick StarshipPawn"));
	Super::Tick(DeltaTime);
	if (FaunaWatchId) { TickFaunaWatch(); }
	if (GroundWatch.IsSet()) { TickGroundWatch(); }
	// The wake under the player's craft, given to the world below once the craft has moved this frame (the worlds tick
	// before it, so theirs would trail it): the craft flown, or the one the crew stepped out of, still hovering.
	{
		const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
		const APersonPawn* Person = Cast<APersonPawn>(Player);
		if (Player == this || (Person && Person->Craft.Get() == this))
		{
			APlanetBody* Ground = Movement ? Cast<APlanetBody>(Movement->GroundBody.Get()) : nullptr;
			if (WakeBody.IsValid() && WakeBody.Get() != Ground) { WakeBody->UpdateShipWake(nullptr); }
			if (Ground) { Ground->UpdateShipWake(this); }
			WakeBody = Ground;
		}
	}
	TickScript();
	ProcessDebugCommand();
	TickHarbour(DeltaTime);
	TickClock(DeltaTime);
	const float SimDt = UGameClockSubsystem::Sim(this, DeltaTime);
	TickShields(DeltaTime, SimDt);
	ApplyExposure();
	// A giant has no ground: the painted deck is the 10 bar level, and above about 3 bar the hull starts to give.
	if (Movement && !Movement->bWarpActive && Movement->AltitudeAGLCm < 2.0e7)
	{
		if (const APlanetBody* P = Cast<APlanetBody>(Movement->GroundBody.Get()); P && P->IsGiant())
		{
			const float Bar = P->PressureBarAt(Movement->AltitudeAGLCm);
			if (Bar > 3.f)
			{
				TakeDamage((Bar - 3.f) * 1.5f * SimDt, FDamageEvent(), nullptr, nullptr);
				CrushWarnTimer -= DeltaTime;
				if (CrushWarnTimer <= 0.f)
				{
					CrushWarnTimer = 3.f;
					ScreenMessage(FString::Printf(TEXT("HULL STRESS: %.1f bar outside. Climb."), Bar), FColor::Red, 3.f);
				}
			}
		}
	}
	if (DebugSteerTime > 0.f && Movement)
	{
		DebugSteerTime -= DeltaTime;
		// Movement ticks before this (pre-physics); set the input it will consume next frame.
		Movement->SetSteeringInput(DebugSteer.X, DebugSteer.Y, DebugSteer.Z);
	}
	TickComeAbout(DeltaTime);
	TickHeight(DeltaTime);
	TickAutopilot(DeltaTime);
	if (DockPilot) { DockPilot->Fly(DeltaTime); }
	TickBreakOff(DeltaTime);
	TickEvade(DeltaTime);
	if (DebugLookTime > 0.f)
	{
		DebugLookTime -= DeltaTime;
		FreeLookAngles = DebugLook;
	}
	if (PlanDrawTime > 0.f)
	{
		PlanDrawTime -= DeltaTime;
		DrawPlanSkeleton();
		if (PlanDrawTime <= 0.f && bPlanDrawHidden) { SetActorHiddenInGame(false); bPlanDrawHidden = false; }
	}
	if (DebugVerticalTime > 0.f && Movement)
	{
		DebugVerticalTime -= DeltaTime;
		Movement->SetVerticalInput(DebugVertical);
	}
	if (DebugThrustTime > 0.f && Movement)
	{
		DebugThrustTime -= DeltaTime;
		Movement->SetThrusterInput(DebugThrust);
	}
	UpdateWarpEffects(DeltaTime);
	UpdateHullGlow(DeltaTime);
	UpdateThrusters();
	if (BridgeInterior && (CameraMode == EStarshipCameraMode::Bridge || ShownRoom == EShipRoom::Bridge))
	{
		const float WarpFrac = WarpDrive ? FMath::Clamp(WarpDrive->WarpFactor / 9.f, 0.f, 1.f) * (WarpDrive->GetState() == EWarpState::AtWarp ? 1.f : 0.3f) : 0.f;
		const bool bRed = Systems && Systems->GetAlert() == EAlertState::Red;
		BridgeInterior->SetLiveReadouts(GetShieldFraction() * ShieldUp, GetHullFraction(), Movement ? (float)Movement->Throttle : 0.f, WarpFrac, bRed || (ShieldsOrdered() && ShieldStrength < MaxShieldStrength * 0.25f));
		BridgeInterior->SetAlertLighting(Systems ? (int32)Systems->GetAlert() : 0, GetWorld()->GetTimeSeconds());
		if (const APlayerController* PC = SeesBridge() ? GetWorld()->GetFirstPlayerController() : nullptr) { BridgeInterior->TickConsoles(*this, *PC); }
	}
	UpdateCameras(DeltaTime);

	// Torpedo launch kick.
	if (Weapons)
	{
		const int32 Fired = Weapons->GetTorpedoesFired();
		if (Fired != LastTorpedoesFired)
		{
			AddCameraShake(0.25f);
		}
		LastTorpedoesFired = Fired;
	}
}

void AStarshipPawn::UpdateWarpEffects(float DeltaTime)
{
	if (!WarpDrive)
	{
		return;
	}
	const float Streak = WarpDrive->GetStreakIntensity();
	const float Flash = WarpDrive->GetFlashIntensity();
	// Transwarp: how far above 9.9 the factor sits, fading with the streaks so it leaves with the drop.
	{
		const float Span = FMath::Max(WarpDrive->MaxWarpFactor - WarpDrive->TranswarpStart, 0.01f);
		const float Raw = WarpDrive->IsWarpEngaged() ? FMath::Clamp((WarpDrive->WarpFactor - WarpDrive->TranswarpStart) / Span, 0.f, 1.f) : 0.f;
		TranswarpFrac = FMath::FInterpTo(TranswarpFrac, Raw * Streak, DeltaTime, 2.f);
	}
	WarpStreaks->SetTranswarp(TranswarpFrac);

	// Relativistic mode has no cartoon star streaks; the scene itself does the work. They must be fully off,
	// not merely faint: the streak cylinders write colour but no depth, so the relativistic view would take
	// them for the universe and draw a contracted copy of the whole tunnel in front of the ship.
	WarpStreaks->SetIntensity(WarpVisualMode == EWarpVisualMode::Relativistic ? 0.f : Streak);
	// The post-process parameters depend on the final camera transform, so WarpView pushes them after the
	// cameras have updated (see UpdateWarpPostProcess).
	LastStreak = Streak;
	LastFlash = Flash;
	// Streaks fly past along the real direction of travel, whatever the camera is doing.
	const FVector Travel = (Movement && Movement->Velocity.SizeSquared() > 1.0) ? Movement->Velocity.GetSafeNormal() : GetActorForwardVector();
	WarpStreaks->SetTravelDirection(Travel);

	FPostProcessSettings& S = PostProcess->Settings;
	// The colour fringe is part of the classic look and of the jump flash in both; the relativistic view
	// shows the scene as it is, so it carries no fringe while cruising at warp.
	const bool bRelView = WarpVisualMode == EWarpVisualMode::Relativistic;
	// The transwarp boost is for the outside views, where the fringe reads as part of the streak field; on the
	// bridge it would put rainbow edges on the whole set.
	const float Boost = CameraMode == EStarshipCameraMode::Bridge ? 0.f : TranswarpFringeBoost * TranswarpFrac;
	S.SceneFringeIntensity = WarpChromaticAberration * (bRelView ? Flash : FMath::Max(Flash, Streak * 0.5f * (1.f + Boost)));
	S.BloomIntensity = 0.675f + WarpFlashBloom * Flash + 0.8f * Streak;
	const float Gain = 1.f + 1.5f * Flash * Flash;
	S.ColorGain = FVector4(
		FMath::Lerp(1.f, WarpFlashTint.R * Gain, Flash),
		FMath::Lerp(1.f, WarpFlashTint.G * Gain, Flash),
		FMath::Lerp(1.f, WarpFlashTint.B * Gain, Flash),
		1.f);
	S.VignetteIntensity = 0.4f + 0.45f * Streak;
	// The bridge set rides with the ship, which the floating origin teleports every frame at warp; the
	// renderer reads that as motion and smears the interior, so leave motion blur to the exterior views.
	S.MotionBlurAmount = (CameraMode == EStarshipCameraMode::Bridge) ? 0.f : 0.3f + 0.5f * Streak;

	// Continuous rumble at warp and on the jump.
	if (Flash > 0.5f)
	{
		ShakeAmplitude = FMath::Max(ShakeAmplitude, 0.6f);
	}
}

void AStarshipPawn::UpdateHullGlow(float DeltaTime)
{
	const float Glow = WarpDrive ? WarpDrive->GetGlowMultiplier() : 1.f;
	const float ThrottleSigned = Movement ? (float)Movement->Throttle : 0.f;
	const float Throttle = FMath::Abs(ThrottleSigned);
	const bool bReverse = ThrottleSigned < -0.01f;
	// The impulse grille's own emissive follows the throttle either way; in reverse its glow map and plating
	// are recoloured blue, so the exhaust reads blue whether it is in shadow or in sunlight.
	const float ImpulseGlow = ImpulseGlowIdle + ImpulseGlowFull * Throttle;
	const float Reverse = bReverse ? FMath::Clamp(Throttle / 0.1f, 0.f, 1.f) : 0.f;
	if (HullMaterials.IsValidIndex(ThrusterMaterialIndex) && HullMaterials[ThrusterMaterialIndex])
	{
		UMaterialInstanceDynamic* Mid = HullMaterials[ThrusterMaterialIndex];
		Mid->SetScalarParameterValue(TEXT("GlowRecolor"), Reverse);
		Mid->SetVectorParameterValue(TEXT("GlowTint"), ReverseGlowColor);
		Mid->SetScalarParameterValue(TEXT("BaseRecolor"), Reverse);
		Mid->SetVectorParameterValue(TEXT("BaseTint"), ReverseBaseTint);
	}
	if (HullWindowsMID)
	{
		const float Ready = Weapons ? Weapons->GetTorpedoReadiness() : 1.f;
		HullWindowsMID->SetVectorParameterValue(TEXT("PatchAColor"), DeflectorGlowColor);
		HullWindowsMID->SetScalarParameterValue(TEXT("PatchAIntensity"), DeflectorGlow * (0.7f + 0.3f * Glow));
		for (UMaterialInstanceDynamic* Mid : HullMaterials)
		{
			if (Mid) { Mid->SetScalarParameterValue(TEXT("SlotGlow"), TorpedoBayGlow * (0.3f + 0.7f * FMath::Clamp(Ready, 0.f, 1.f))); }
		}
		if (DoorSkin) { DoorSkin->SetScalarParameterValue(TEXT("SlotGlow"), TorpedoBayGlow * (0.3f + 0.7f * FMath::Clamp(Ready, 0.f, 1.f))); }
	}

	const TArray<FName> SlotNames = ShipMesh ? ShipMesh->GetMaterialSlotNames() : TArray<FName>();
	auto SetGlow = [&](UMaterialInstanceDynamic* Mid, int32 i)
	{
		if (!Mid) { return; }
		const float* SlotWeight = SlotNames.IsValidIndex(i) ? SlotGlowWeights.Find(SlotNames[i]) : nullptr;
		const float Slot = SlotWeight ? *SlotWeight : 1.f;
		const float Weight = (i == ThrusterMaterialIndex) ? BaseGlowWeight * ImpulseGlow : BaseGlowWeight * Slot * Glow;
		Mid->SetScalarParameterValue(GlowParameterName, Weight);
	};
	for (int32 i = 0; i < HullMaterials.Num(); ++i) { SetGlow(HullMaterials[i], i); }
	SetGlow(DoorSkin, SternSlotIndex);

	for (int32 i = 0; i < HullLights.Num() && i < LightSpecs.Num(); ++i)
	{
		UPointLightComponent* Light = HullLights[i];
		if (!Light)
		{
			continue;
		}
		const FStarshipLightSpec& Spec = LightSpecs[i];
		float Mult = 1.f;
		if (Spec.bWarpLight)
		{
			Mult *= Glow;
		}
		if (Spec.bImpulseLight)
		{
			Mult *= ImpulseGlow;
		}
		Light->SetIntensity(Spec.Intensity * Mult);
	}
}

void AStarshipPawn::SnapCameraThisFrame()
{
	if (ChaseArm) { ChaseArm->bEnableCameraRotationLag = false; }
	CameraSnapFrames = 2;
}

double AStarshipPawn::DockArmFree(const FVector& Way, double Full) const
{
	const AActor* In = Movement->Harbour.Get(); const FVector From = ChaseArm->GetComponentLocation(); FCollisionQueryParams P(SCENE_QUERY_STAT(DockCamera), false, this); double Free = 1.0;
	// (Only the station is a wall to it: a ship that passes between is seen to pass.)
	for (int32 i = 0; i < 4; ++i)
	{
		FHitResult H; if (!GetWorld()->SweepSingleByChannel(H, From, From + Way * Full, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(FMath::Max(GetShipLengthCm() * 0.035, 50.0)), P)) { break; }
		if (H.GetActor() == In) { Free = H.Distance / FMath::Max(Full, 1.0); break; }
		P.AddIgnoredActor(H.GetActor());
	}
	return Free;
}

void AStarshipPawn::TickDockCamera(float DeltaTime)
{
	const bool bIn = Movement && Movement->Harbour.IsValid();
	if (!bIn) { DockYawTo = 0.f; DockLook = 0.f; DockYaw = FMath::FInterpTo(DockYaw, 0.f, DeltaTime, 1.5f); DockArm = FMath::Min(DockArm + DeltaTime * 0.4f, 1.f); return; }
	const FVector Arm(-ChaseArmBaseLength * ChaseZoom, 0.0, ChaseArmBaseSocketOffset.Z * ChaseZoom); const double Full = Arm.Size();
	const ASpaceStation* In = Movement->Harbour.Get(); auto InDoorway = [In, Bay = DockPilot ? DockPilot->GetPort() : 0](const FVector& P) { return SlonkDock::Bearing(Bay).UnrotateVector(In->GetActorTransform().InverseTransformPosition(P) / FMath::Max((double)In->SizeCm, 1.0)).X - (SlonkDock::MouthX - 0.004); };
	// While the helm has her, or she lies moored: she backs off to a ship's width from the wall, and comes about there. By hand the view stays behind her, for that is what one steers by.
	const bool bSwings = !bFreeLook && DebugLookTime <= 0.f && !bCameraOrbit && (Movement->bMoored || DockHasHelm());
	if (!bSwings) { if (!bFreeLook && DebugLookTime <= 0.f) { DockYawTo = 0.f; } }
	else if ((DockLook -= DeltaTime) <= 0.f)
	{
		DockLook = 0.25f; double Best = -1.0; float To = DockYawTo;
		for (int32 i = -6; i <= 6; ++i)
		{
			const float Yaw = i * 25.f; const FVector Way = GetActorQuat().RotateVector(FRotator(0.0, Yaw, 0.0).RotateVector(Arm)).GetSafeNormal();
			double Is = DockArmFree(Way, Full) - 0.35 * FMath::Abs(Yaw) / 180.0 - 0.15 * FMath::Abs(Yaw - DockYawTo) / 180.0;
			// (Not out in the doorway while she is within: one would look over the sill at her, with the stars above the roof.)
			if (InDoorway(GetActorLocation()) <= 0.0 && InDoorway(ChaseArm->GetComponentLocation() + Way * Full) > 0.0) { Is -= 0.5; }
			if (Is > Best) { Best = Is; To = Yaw; }
		}
		DockYawTo = To;
	}
	DockYaw = FMath::FInterpTo(DockYaw, DockYawTo, DeltaTime, 1.2f);
	// In at once, and out again slowly. (Along the line that it is on, which lags behind the one that it is sent to.)
	const FVector Is = ChaseCamera->GetComponentLocation() - ChaseArm->GetComponentLocation(); const double Free = Is.SizeSquared() > 1.0e4 ? DockArmFree(Is.GetSafeNormal(), Full) : 1.0;
	DockArm = FMath::Clamp(FMath::Min((float)Free, DockArm + DeltaTime * 0.25f), 0.3f, 1.f);
}

void AStarshipPawn::UpdateCameras(float DeltaTime)
{
	// (The arm's lag back once it has been drawn a frame without it.)
	if (CameraSnapFrames > 0 && --CameraSnapFrames == 0 && ChaseArm) { ChaseArm->bEnableCameraRotationLag = true; }
	// Recompute from properties every frame so the camera can be tuned live.
	ChaseArmBaseLength = GetShipLengthCm() * ChaseDistanceFactor;
	ChaseArmBaseSocketOffset = FVector(0.0, 0.0, GetShipLengthCm() * ChaseHeightFactor);

	const float Streak = WarpDrive ? WarpDrive->GetStreakIntensity() : 0.f;
	const float Flash = WarpDrive ? WarpDrive->GetFlashIntensity() : 0.f;
	const float ThrottleAbs = Movement ? FMath::Abs((float)Movement->Throttle) : 0.f;

	// A scripted swing round the ship (camera orbit): eased in and out, held where it ends, let go once home.
	if (bCameraOrbit)
	{
		CameraOrbitAge += DeltaTime;
		const float T = FMath::Clamp(CameraOrbitAge / CameraOrbitSeconds, 0.f, 1.f);
		FreeLookAngles = FMath::Lerp(CameraOrbitFrom, CameraOrbitTo, T * T * T * (T * (T * 6.f - 15.f) + 10.f));
		if (T >= 1.f && FMath::IsNearlyZero(FMath::Fmod(CameraOrbitTo.X, 360.f), 0.5f) && FMath::IsNearlyZero(CameraOrbitTo.Y, 0.5f))
		{
			bCameraOrbit = false;
			FreeLookAngles = FVector2D::ZeroVector;
		}
	}
	// Free look: hold to orbit, release to spring back.
	else if (!bFreeLook && DebugLookTime <= 0.f)
	{
		const float A = 1.f - FMath::Exp(-FreeLookReturnRate * DeltaTime);
		FreeLookAngles = FMath::Lerp(FreeLookAngles, FVector2D::ZeroVector, A);
	}

	// Camera shake: decaying impulse plus rumble from warp / full impulse.
	ShakeTime += DeltaTime;
	ShakeAmplitude = FMath::Max(0.f, ShakeAmplitude - ShakeDecayRate * ShakeAmplitude * DeltaTime);
	const float Rumble = WarpRumble * Streak + 0.05f * ThrottleAbs * ThrottleAbs;
	const float Amp = ShakeAmplitude + Rumble;
	const float LengthCm = GetShipLengthCm();
	const FVector ShakeOffset(
		FMath::PerlinNoise1D(ShakeTime * 11.f + 3.1f),
		FMath::PerlinNoise1D(ShakeTime * 13.f + 7.7f),
		FMath::PerlinNoise1D(ShakeTime * 17.f + 1.3f));
	const float ShakeRoll = FMath::PerlinNoise1D(ShakeTime * 9.f + 5.5f) * Amp * 1.5f;

	switch (CameraMode)
	{
	case EStarshipCameraMode::Chase:
	{
		TickDockCamera(DeltaTime);
		ChaseArm->SetRelativeRotation(FRotator(FreeLookAngles.Y, FreeLookAngles.X + DockYaw, 0.f));
		ChaseArm->TargetArmLength = ChaseArmBaseLength * ChaseZoom * (1.f + WarpArmLengthBoost * Streak) * DockArm;
		ChaseArm->SocketOffset = ChaseArmBaseSocketOffset * ChaseZoom * DockArm + ShakeOffset * Amp * LengthCm * 0.01f;
		ChaseCamera->SetRelativeRotation(FRotator(0.f, 0.f, ShakeRoll));
		ChaseCamera->SetFieldOfView(ChaseFOV + WarpFovBoost * Streak + 8.f * Flash);
		// Near the ground the arm has nothing to probe (terrain chunks carry no collision), so lift the pivot
		// whenever the lens would dip under the surface, and let the lift go only as fast as the clearance allows.
		{
			FVector Lift = ChaseArm->TargetOffset;
			const APlanetBody* Ground = Movement ? Cast<APlanetBody>(Movement->GroundBody.Get()) : nullptr;
			if (Ground)
			{
				const FVector Cam = ChaseCamera->GetComponentLocation();
				const FVector Rv = Cam - Ground->GetActorLocation();
				const double D = Rv.Size();
				if (D > 1.0)
				{
					const FVector Radial = Rv / D;
					const double Clearance = D - (Ground->GetSurfaceRadiusCm(Cam) + FMath::Max(LengthCm * 0.25f, 200.f));
					if (Clearance < 0.0)
					{
						Lift += Radial * (-Clearance);
					}
					else if (!Lift.IsNearlyZero())
					{
						const double Drop = FMath::Min(Clearance, Lift.Size() * 2.0 * DeltaTime);
						Lift -= Lift.GetSafeNormal() * Drop;
					}
				}
			}
			else
			{
				Lift = FVector::ZeroVector;
			}
			ChaseArm->TargetOffset = Lift;
		}
		break;
	}
	case EStarshipCameraMode::Bridge:
	{
		// (Leaned to a display all of it is as much less as the view is narrower: what shook the chair would shake the words off the glass.)
		UpdateLean(DeltaTime); const float Near = LeanFov / BridgeFOV;
		BridgeCamera->SetRelativeLocation(BridgeCameraOffset + LeanFrom + ShakeOffset * Amp * 40.f * Near * Near);
		BridgeCamera->SetRelativeRotation(FRotator(FMath::Clamp(LeanLook.Pitch + (float)FreeLookAngles.Y, -88.f, 88.f), LeanLook.Yaw + FreeLookAngles.X, ShakeRoll * 0.5f * Near));
		BridgeCamera->SetFieldOfView(LeanFov + (WarpFovBoost * Streak + 8.f * Flash) * Near);
		break;
	}
	case EStarshipCameraMode::Cinematic:
	{
		OrbitAngle += CinematicOrbitRate * DeltaTime;
		const float Pitch = 8.f * FMath::Sin(OrbitAngle * 0.02f);
		OrbitPivot->SetRelativeRotation(FRotator(Pitch, OrbitAngle, 0.f));
		const float OrbitDistance = LengthCm * CinematicDistanceFactor * (1.f + 0.4f * Streak);
		FVector OrbitOffset(-OrbitDistance, 0.0, OrbitDistance * 0.18);
		FRotator OrbitRot = (-OrbitOffset).Rotation();
		LiftCameraOffGround(OrbitOffset, OrbitRot, OrbitOffset.Size(), DeltaTime);
		CinematicCamera->SetRelativeLocation(OrbitOffset + ShakeOffset * Amp * LengthCm * 0.005f);
		CinematicCamera->SetRelativeRotation(OrbitRot + FRotator(0.f, 0.f, ShakeRoll * 0.3f));
		CinematicCamera->SetFieldOfView(CinematicFOV + 6.f * Flash);
		break;
	}
	case EStarshipCameraMode::Bay:
	{
		if (!UpdateBayCamera(DeltaTime)) { SetCameraMode(EStarshipCameraMode::Chase); }
		break;
	}
	default:
	{
		// Fixed views in the ship's frame: off the nose looking aft, off each beam, above and below. The chase
		// zoom (mouse wheel, `zoom`) scales the distance. The camera roll follows the hull.
		OrbitPivot->SetRelativeRotation(FRotator::ZeroRotator);
		const float D = LengthCm * CinematicDistanceFactor * ChaseZoom * (1.f + 0.4f * Streak);
		FVector Off; FRotator Rot;
		switch (CameraMode)
		{
		case EStarshipCameraMode::Front: Off = FVector(D, 0.0, D * 0.08); Rot = FRotator(0.f, 180.f, 0.f); break;
		case EStarshipCameraMode::Port: Off = FVector(0.0, -D, D * 0.08); Rot = FRotator(0.f, 90.f, 0.f); break;
		case EStarshipCameraMode::Starboard: Off = FVector(0.0, D, D * 0.08); Rot = FRotator(0.f, -90.f, 0.f); break;
		case EStarshipCameraMode::Top: Off = FVector(0.0, 0.0, D); Rot = FRotator(-90.f, 0.f, 0.f); break;
		case EStarshipCameraMode::Stern:
		{
			// Behind the shuttlebay door (0.223 L aft, 0.052 L down on the 1701-A), a little above its height; the
			// free look (mouse, `look`) orbits the view round the door instead of turning the camera.
			const FVector Door(-0.223 * LengthCm, 0.0, -0.052 * LengthCm);
			const FRotator Orbit(FreeLookAngles.Y, FreeLookAngles.X, 0.f);
			Off = Door + Orbit.RotateVector(FVector(-0.28 * D, 0.0, 0.03 * D));
			Rot = FRotator(-3.f + FreeLookAngles.Y, FreeLookAngles.X, 0.f);
			break;
		}
		default: Off = FVector(0.0, 0.0, -D); Rot = FRotator(90.f, 0.f, 0.f); break;
		}
		// Aimed at the ship's middle (the stern view at its door), from wherever the ground lets it stand.
		LiftCameraOffGround(Off, Rot, CameraMode == EStarshipCameraMode::Stern ? 0.28 * D : (double)D, DeltaTime);
		CinematicCamera->SetRelativeLocation(Off + ShakeOffset * Amp * LengthCm * 0.005f);
		CinematicCamera->SetRelativeRotation(Rot + FRotator(0.f, 0.f, ShakeRoll * 0.3f));
		CinematicCamera->SetFieldOfView(CinematicFOV + 6.f * Flash);
		break;
	}
	}
}

bool AStarshipPawn::LiftCameraOffGround(FVector& Off, FRotator& Rot, double AimDistCm, float DeltaTime)
{
	// The terrain chunks carry no collision, so nothing stops a camera standing off the ship from being inside the
	// ground: off the port beam beside a cliff, under a ship hovering low. As the chase arm's pivot is lifted, the lens is
	// raised along the world's radial to clear the surface by a few tens of metres, turned to look where it looked; the
	// lift lets go only as fast as the clearance allows, so a camera crossing broken ground does not bob.
	const APlanetBody* Ground = Movement ? Cast<APlanetBody>(Movement->GroundBody.Get()) : nullptr;
	if (!Ground || !OrbitPivot) { OutsideCameraLiftCm = 0.0; return false; }
	const FTransform& Pivot = OrbitPivot->GetComponentTransform();
	const FVector Cam = Pivot.TransformPosition(Off);
	const FVector Rv = Cam - Ground->GetActorLocation();
	const double Dist = Rv.Size();
	if (Dist <= 1.0) { return false; }
	const FVector Radial = Rv / Dist;
	const double Need = FMath::Max(0.0, Ground->GetSurfaceRadiusCm(Cam) + FMath::Max(GetShipLengthCm() * 0.15, 200.0) - Dist);
	OutsideCameraLiftCm = Need >= OutsideCameraLiftCm ? Need : FMath::Max(Need, OutsideCameraLiftCm * (1.0 - FMath::Min(2.0 * DeltaTime, 1.0)));
	if (OutsideCameraLiftCm <= 1.0) { OutsideCameraLiftCm = 0.0; return false; }
	const FVector Aim = Pivot.TransformPosition(Off + Rot.Vector() * AimDistCm);
	const FVector Lifted = Cam + Radial * OutsideCameraLiftCm;
	Off = Pivot.InverseTransformPosition(Lifted);
	Rot = Pivot.InverseTransformVectorNoScale(Aim - Lifted).Rotation();
	return true;
}

void AStarshipPawn::SetStarFieldFade(float Fade)
{
	Fade = FMath::Clamp(Fade, 0.f, 1.f);
	if (FMath::IsNearlyEqual(StarFieldFade, Fade, 1e-3f)) { return; }
	StarFieldFade = Fade;
	if (StarSphereMID) { StarSphereMID->SetScalarParameterValue(TEXT("Fade"), Fade); }
	SetStarFieldHidden(Fade <= 0.001f);
}

void AStarshipPawn::SetStarFieldHidden(bool bHide)
{
	if (bStarFieldHidden != bHide)
	{
		bStarFieldHidden = bHide;
		if (StarSphere) { StarSphere->SetVisibility(!bHide); }
	}
}

namespace SlonkFloraCommands
{
	/** A star's light by the letter of its class, or by its colour. */
	bool LightNamed(const FString& Name, EStarLight& Out)
	{
		if (Name == TEXT("m") || Name == TEXT("red")) { Out = EStarLight::Red; return true; }
		if (Name == TEXT("k") || Name == TEXT("orange")) { Out = EStarLight::Orange; return true; }
		if (Name == TEXT("g") || Name == TEXT("yellow")) { Out = EStarLight::Yellow; return true; }
		if (Name == TEXT("f") || Name == TEXT("white")) { Out = EStarLight::White; return true; }
		if (Name == TEXT("a") || Name == TEXT("blue")) { Out = EStarLight::Blue; return true; }
		return false;
	}
}

void AStarshipPawn::ProcessDebugCommand()
{
	if (DebugCommand.IsEmpty())
	{
		return;
	}
	TArray<FString> Args;
	DebugCommand.TrimStartAndEnd().ParseIntoArrayWS(Args);
	const FString Cmd = DebugCommand;
	DebugCommand.Empty();
	if (Args.Num() == 0)
	{
		return;
	}
	const FString Op = Args[0].ToLower();
	auto Arg = [&Args](int32 Index, float Default) { return Args.IsValidIndex(Index) ? FCString::Atof(*Args[Index]) : Default; };
	auto ArgStr = [&Args](int32 Index) { return Args.IsValidIndex(Index) ? Args[Index].ToLower() : FString(); };

	UE_LOG(LogTemp, Log, TEXT("Starship debug command: %s"), *Cmd);

	if (HandleCraftCommand(Op, Args)) {}
	else if (Op == TEXT("script") && Args.Num() > 1) { StartScript(Cmd.TrimStartAndEnd().Mid(7).TrimStartAndEnd()); }
	else if (Op == TEXT("throttle") && Movement) { Movement->SetThrottle(Arg(1, 0.f)); }
	else if (Op == TEXT("bridge") && BridgeInterior)
	{
		const FString Which = ArgStr(1);
		BridgeInterior->SetStyle(Which == TEXT("original") || Which == TEXT("tos") ? EBridgeStyle::Original : (Which == TEXT("refit") || Which == TEXT("prims") ? EBridgeStyle::Refit : EBridgeStyle::RefitMesh));
		BridgeInterior->SetRelativeLocation(BridgeCameraOffset - BridgeInterior->GetEyeOffset());
		ApplyViewVisibility();
	}
	else if (Op == TEXT("rcs"))
	{
		if (ArgStr(1) == TEXT("all")) { if (Thrusters) { Thrusters->SetAllOn(Arg(2, 3.f)); } }
		else if (ArgStr(1) == TEXT("dump") && Thrusters)
		{
			int32 i = 0;
			for (const FRcsNozzle& N : Thrusters->GetNozzles())
			{
				UE_LOG(LogTemp, Log, TEXT("RCS nozzle %2d  pos %7.0f %7.0f %7.0f  exhaust %5.2f %5.2f %5.2f"), i++, N.Position.X, N.Position.Y, N.Position.Z, N.ExhaustDir.X, N.ExhaustDir.Y, N.ExhaustDir.Z);
			}
		}
		else { DebugThrust = FVector(Arg(1, 0.f), Arg(2, 0.f), Arg(3, 0.f)); DebugThrustTime = Arg(4, 2.f); }
	}
	else if (Op == TEXT("impulse") && Movement) { Movement->SetThrottle(FMath::Clamp(Arg(1, 4.f), 1.f, 4.f) * 0.25f); }
	else if (Op == TEXT("stop") && Movement) { SetAutopilot(0, 0.0, 0.f); Movement->EndScriptedFlight(); Movement->SetThrottle(0.0); if (WarpDrive) { WarpDrive->DisengageWarp(); } }   // a stop ends the autopilot's leg too
	else if (Op == TEXT("warp") && WarpDrive)
	{
		const FString Mode = ArgStr(1);
		if (Mode == TEXT("on")) { WarpDrive->EngageWarp(); }
		else if (Mode == TEXT("off")) { WarpDrive->DisengageWarp(); }
		else { WarpDrive->ToggleWarp(); }
	}
	else if (Op == TEXT("warpfactor") && WarpDrive) { WarpDrive->SetWarpFactor(Arg(1, 2.f)); }
	else if (Op == TEXT("phasers") && Weapons) { if (ArgStr(1) == TEXT("off")) { Weapons->StopPhasers(); } else { Weapons->StartPhasers(); } }
	else if (Op == TEXT("torpedo") && Weapons) { Weapons->FireTorpedo(); }
	else if (Op == TEXT("target") && Weapons)
	{
		if (ArgStr(1) == TEXT("clear")) { Weapons->ClearTarget(); } else if (ArgStr(1) == TEXT("nearest")) { Weapons->LockNearest(); } else { Weapons->CycleTarget(); }
		if (Weapons->LockedTarget)
		{
			UE_LOG(LogTemp, Log, TEXT("Weapons: locked %s at %.1f km"), *Weapons->LockedTarget->GetName(), FVector::Dist(Weapons->LockedTarget->GetActorLocation(), GetActorLocation()) / 1.0e5);
		}
		else
		{
			UE_LOG(LogTemp, Log, TEXT("Weapons: no target locked"));
		}
	}
	else if (Op == TEXT("zoom")) { ChaseZoom = FMath::Clamp(Arg(1, 1.f), MinChaseZoom, MaxChaseZoom); }
	else if (Op == TEXT("meshdump")) { DumpHullMesh(); }
	else if (Op == TEXT("slotbox") && Args.Num() >= 7)
	{
		// Debug: move the torpedo launcher box (pawn space) and re-apply the skin parameters.
		TorpedoPatchMin = FVector(Arg(1, 0.f), Arg(2, 0.f), Arg(3, 0.f));
		TorpedoPatchMax = FVector(Arg(4, 0.f), Arg(5, 0.f), Arg(6, 0.f));
		ApplyHullSkinParams();
	}
	else if (Op == TEXT("camera"))
	{
		const FString Mode = ArgStr(1);
		if (Mode == TEXT("bridge")) { SetCameraMode(EStarshipCameraMode::Bridge); }
		else if (Mode == TEXT("cinematic")) { SetCameraMode(EStarshipCameraMode::Cinematic); }
		else if (Mode == TEXT("chase")) { SetCameraMode(EStarshipCameraMode::Chase); }
		else if (Mode == TEXT("front")) { SetCameraMode(EStarshipCameraMode::Front); }
		else if (Mode == TEXT("port")) { SetCameraMode(EStarshipCameraMode::Port); }
		else if (Mode == TEXT("starboard")) { SetCameraMode(EStarshipCameraMode::Starboard); }
		else if (Mode == TEXT("top")) { SetCameraMode(EStarshipCameraMode::Top); }
		else if (Mode == TEXT("bottom")) { SetCameraMode(EStarshipCameraMode::Bottom); }
		else if (Mode == TEXT("stern")) { SetCameraMode(EStarshipCameraMode::Stern); }
		else if (Mode == TEXT("bay")) { SetCameraMode(EStarshipCameraMode::Bay); }
		else if (Mode == TEXT("orbit"))
		{
			// camera orbit <yaw> <pitch> <seconds>: swing the free look round the ship to there and hold it.
			CameraOrbitFrom = FreeLookAngles;
			CameraOrbitTo = FVector2D(Arg(2, 0.f), Arg(3, 0.f));
			CameraOrbitSeconds = FMath::Max(Arg(4, 3.f), 0.05f);
			CameraOrbitAge = 0.f;
			bCameraOrbit = true;
		}
		else { CycleCameraMode(); }
	}
	else if (Op == TEXT("steer"))
	{
		DebugSteer = FVector(Arg(1, 0.f), Arg(2, 0.f), Arg(3, 0.f));
		DebugSteerTime = Arg(4, 1.f);
	}
	else if (Op == TEXT("look"))
	{
		DebugLook = FVector2D(Arg(1, 0.f), Arg(2, 0.f));
		DebugLookTime = Arg(3, 2.f);
	}
	else if (Op == TEXT("vert"))
	{
		DebugVertical = Arg(1, 0.f);
		DebugVerticalTime = Arg(2, 1.f);
	}
	else if (Op == TEXT("weather"))
	{
		// weather [remake | storms <kind> | goto ...]: how the nav target's air goes round, or the nearest world's (its day, its cells or
		// jets, its storms); remake drops its weather map so it is made again (after slonk.Weather.Circulation is
		// changed); goto puts the ship over one of its storms (below).
		APlanetBody* Planet = nullptr;
		if (AStarshipHUD* H = PlayerHUD())
		{
			FNavObject Info;
			if (H->GetNavTargetInfo(Info)) { Planet = Cast<APlanetBody>(Info.Actor); }
		}
		if (!Planet)
		{
			double BestD = TNumericLimits<double>::Max();
			for (TActorIterator<APlanetBody> It(GetWorld()); It; ++It)
			{
				const double D = FVector::Dist(It->GetActorLocation(), GetActorLocation()) - It->GetRadiusCm();
				if (D < BestD) { BestD = D; Planet = *It; }
			}
		}
		if (!Planet) { UE_LOG(LogTemp, Log, TEXT("Weather: no world near")); }
		else if (ArgStr(1) == TEXT("show"))
		{
			// weather show <cover|masses|cells|type|storms|wind|cirrus|rise|land|height|warmth|off>: a debug view of the
			// world's weather over it in place of its clouds, to see how its parts fit together; off puts the clouds back.
			// With no layer, the next one after the one shown.
			EWeatherView V = EWeatherView::Off;
			const bool bKnown = Args.Num() < 3 || SlonkWeather::ViewNamed(ArgStr(2), V);
			if (Args.Num() < 3) { V = (EWeatherView)(((int32)Planet->GetWeatherView() + 1) % (int32)EWeatherView::Count); }
			if (!bKnown)
			{
				FString Names; for (int32 i = 0; i < (int32)EWeatherView::Count; ++i) { Names += (i ? TEXT(", ") : TEXT("")) + FString(SlonkWeather::ViewName((EWeatherView)i)); }
				UE_LOG(LogTemp, Warning, TEXT("weather show: %s"), *Names);
				ScreenMessage(FString::Printf(TEXT("weather show: %s"), *Names), FColor::Orange);
			}
			else
			{
				if (!Planet->SetWeatherView(V)) { ScreenMessage(FString::Printf(TEXT("%s has no weather map yet (come within 40 radii)"), *Planet->GetDisplayName()), FColor::Orange); }
				else { ScreenMessage(FString::Printf(TEXT("%s: %s"), *Planet->GetDisplayName(), SlonkWeather::ViewLegend(V)), FColor::Cyan); }
				UE_LOG(LogTemp, Log, TEXT("Weather show: %s on %s"), SlonkWeather::ViewName(V), *Planet->GetDisplayName());
			}
		}
		else if (ArgStr(1) == TEXT("here"))
		{
			// weather here: what falls from the clouds over the camera on the world, and why (the sky over it, the air's
			// temperature, what is drawn about it; slonk.Weather.PrecipForce takes the sky as one kind for filming).
			// And what hangs in the air about it (the fog, the veil of what falls: slonk.Weather.FogForce for filming).
			FString S = Planet->Precip ? Planet->Precip->Describe() : FString(TEXT("nothing falls on this world"));
			if (Planet->Fog) { S += TEXT("\n") + Planet->Fog->Describe(); }
			if (Planet->Lightning) { S += TEXT("\n") + Planet->Lightning->Describe(); }
			if (Planet->Springs && Planet->Springs->NumBasins() > 0) { S += TEXT("\n") + Planet->Springs->Describe(); }
			UE_LOG(LogTemp, Log, TEXT("Weather here on %s: %s"), *Planet->GetDisplayName(), *S.Replace(TEXT("\n"), TEXT("; ")));
			ScreenMessage(S, FColor::Cyan);
		}
		else if (ArgStr(1) == TEXT("column"))
		{
			// weather column: the clouds in depth over the camera as the layer's material has them (its parameters, the
			// maps' texels, the tops and the extinction up the column).
			const FString S = Planet->DescribeCloudColumn();
			UE_LOG(LogTemp, Log, TEXT("Weather column on %s: %s"), *Planet->GetDisplayName(), *S);
			ScreenMessage(S, FColor::Cyan);
		}
		else if (ArgStr(1) == TEXT("storms"))
		{
			// weather storms <thunder|dust|ion|ash|none>: the world's storms of that kind from now on, its map made again
			// (to see one world with each kind, or with none).
			EStormKind K = EStormKind::None;
			if (!SlonkWeather::StormNamed(ArgStr(2), K)) { UE_LOG(LogTemp, Warning, TEXT("weather storms: thunder, dust, ion, ash or none")); }
			else
			{
				Planet->SetStormsForDebug((uint8)K + 1);
				UE_LOG(LogTemp, Log, TEXT("Weather: %s's storms now %s %.2f"), *Planet->GetDisplayName(), SlonkWeather::StormName(Planet->GetStormKind()), Planet->GetStormAmount());
			}
		}
		else if (ArgStr(1) == TEXT("flash"))
		{
			// weather flash [km] [degrees] [ground|cloud]: a lightning flash now, that far off along the ground (3 km), that
			// many degrees right of where the camera looks (0), to the ground (the default) or within the cloud: for filming
			// and checking (it is drawn in any sky).
			const FString How = ArgStr(4);
			const SlonkLightning::EFlashKind Kind = How == TEXT("cloud") ? SlonkLightning::EFlashKind::InCloud : SlonkLightning::EFlashKind::ToGround;
			if (Planet->Lightning)
			{
				// The camera's heading as a bearing from north (north toward the spin axis's pole, east across it, as the
				// lightning lays its flashes out).
				FVector ViewLoc = GetActorLocation();
				FRotator ViewRot = GetActorRotation();
				if (const APlayerController* ViewPC = Cast<APlayerController>(GetController())) { ViewPC->GetPlayerViewPoint(ViewLoc, ViewRot); }
				const FVector Up = (ViewLoc - Planet->GetActorLocation()).GetSafeNormal();
				const FVector Axis = Planet->GetActorUpVector();
				FVector North = Axis - Up * FVector::DotProduct(Axis, Up);
				North = North.IsNearlyZero() ? FVector::CrossProduct(Up, FVector::RightVector).GetSafeNormal() : North.GetSafeNormal();
				const FVector East = FVector::CrossProduct(North, Up);
				const FVector Fwd = ViewRot.Vector();
				const float Heading = (float)FMath::Atan2(FVector::DotProduct(Fwd, East), FVector::DotProduct(Fwd, North));
				// (East lies to the left of north in the engine's axes, so a bearing grows to the left: right of the heading is less.)
				Planet->Lightning->Force(Arg(2, 3.f) * 1000.f, Heading - FMath::DegreesToRadians(Arg(3, 0.f)), Kind);
				UE_LOG(LogTemp, Log, TEXT("Weather flash: %s %.1f km off at %.0f degrees"), Kind == SlonkLightning::EFlashKind::InCloud ? TEXT("within the cloud") : TEXT("to the ground"), Arg(2, 3.f), Arg(3, 0.f));
			}
		}
		else if (ArgStr(1) == TEXT("goto") && (ArgStr(2) == TEXT("fog") || ArgStr(2) == TEXT("seafog")))
		{
			// weather goto <fog|seafog> [m] [heading]: to the thickest fog of that kind on the world now, as its weather and
			// its time of day have it (UPlanetFogComponent::InputAt, FogFor): the night's fog in the low ground where the sun
			// has just risen (1 to 8 degrees up, so it is lit), the more where hills stand out of it; a sea fog where the sun is 5
			// degrees up or more, the more along a coast. m over the fog's top (60 by default), looking along the heading terrain
			// goto takes (across the sun by default). Looked for every 3 degrees from 72 degrees south to 72 north.
			const bool bSea = ArgStr(2) == TEXT("seafog");
			const FTransform& TT = Planet->Terrain ? Planet->Terrain->GetComponentTransform() : Planet->GetActorTransform();
			const FPlanetTerrainParams* TP = Planet->Terrain ? &Planet->Terrain->GetParams() : nullptr;
			const FVector Sun = Planet->GetStarDirection();
			FVector Best = FVector::ZeroVector;
			SlonkFog::FFog BestFog;
			double BestGroundM = 0.0;
			float BestShare = 0.f, BestScore = 0.f;
			int32 Looked = 0;
			for (double Lat = -72.0; TP && Lat <= 72.0; Lat += 3.0)
			{
				for (double Lon = -180.0; Lon < 180.0; Lon += 3.0 / FMath::Max(FMath::Cos(FMath::DegreesToRadians(Lat)), 0.2))
				{
					const double La = FMath::DegreesToRadians(Lat), Lo = FMath::DegreesToRadians(Lon);
					const FVector Dir(FMath::Cos(La) * FMath::Cos(Lo), FMath::Cos(La) * FMath::Sin(Lo), FMath::Sin(La));
					const FVector Ground0 = TT.TransformPositionNoScale(Dir * Planet->GetRadiusCm());
					const double SunUp = FVector::DotProduct((Ground0 - Planet->GetActorLocation()).GetSafeNormal(), Sun);
					if (bSea ? SunUp < 0.087 : (SunUp < 0.017 || SunUp > 0.14)) { continue; }
					const SlonkPrecip::FSkyOver Sky0 = Planet->SkyOver(Ground0);
					if (bSea ? Sky0.GroundDeck < 0.02f : Sky0.Cover > 0.85f) { continue; }
					const FPlanetTerrainSample S0 = SlonkTerrain::SampleStructure(*TP, Dir, 5.0e4);
					const double GroundM = (S0.bWater ? S0.WaterCm : S0.HeightCm) / 100.0;
					if (!bSea && S0.bWater) { continue; }
					const FVector At = TT.TransformPositionNoScale(Dir * (Planet->GetRadiusCm() + FMath::Max(GroundM, 0.0) * 100.0));
					const SlonkPrecip::FPrecip Falls = SlonkPrecip::PrecipFor(UPlanetPrecipComponent::InputAt(*Planet, At));
					double LowM = 0.0, HighM = 0.0; float Land = 1.f, Wet = 0.5f;
					UPlanetFogComponent::ReadLand(*Planet, At, LowM, Land, Wet, &HighM);
					const SlonkFog::FFog F = SlonkFog::FogFor(UPlanetFogComponent::InputAt(*Planet, At, Sky0, Falls, LowM, Land, Wet, GroundM));
					++Looked;
					const float Share = bSea ? F.SeaShare : F.ValleyShare;
					// Worth looking at: hills standing out of it, a sea fog along a coast, and the place itself a little over its top.
					const float Out = (float)FMath::SmoothStep(50.0, 400.0, HighM - (double)F.FogTopM);
					const float Near = 1.f - (float)FMath::SmoothStep(100.0, 400.0, GroundM - (double)F.FogTopM);
					const float Score = Share * (0.25f + 0.75f * Near) * (bSea ? 0.4f + 0.6f * FMath::SmoothStep(0.15f, 0.45f, Land) * (0.5f + 0.5f * Out) : 0.3f + 0.7f * Out);
					if (Score > BestScore) { BestScore = Score; BestShare = Share; Best = Dir; BestFog = F; BestGroundM = GroundM; }
				}
			}
			if (Best.IsNearlyZero() || BestShare < 0.05f) { UE_LOG(LogTemp, Log, TEXT("Weather goto: no %s on %s now (%d places looked at)"), bSea ? TEXT("sea fog") : TEXT("fog in the low ground at sunrise"), *Planet->GetDisplayName(), Looked); }
			else
			{
				const double OverM = FMath::Max((double)BestFog.FogTopM - BestGroundM, 0.0) + (double)Arg(3, 60.f);
				UE_LOG(LogTemp, Log, TEXT("Weather goto: the thickest %s on %s now, %.2f (%d places looked at): %s; the ground %.0f m, %.0f m over it"),
					bSea ? TEXT("sea fog") : TEXT("fog in the low ground at sunrise"), *Planet->GetDisplayName(), BestShare, Looked, *SlonkFog::Describe(BestFog), BestGroundM, OverM);
				if (Movement) { Movement->GroundBody = Planet; }
				DebugCommand = FString::Printf(TEXT("terrain goto dir:%.6f,%.6f,%.6f %.0f %s"), Best.X, Best.Y, Best.Z, OverM, Args.IsValidIndex(4) ? *ArgStr(4) : TEXT("across"));
				ProcessDebugCommand();
			}
		}
		else if (ArgStr(1) == TEXT("goto") && ArgStr(2) == TEXT("ringshadow"))
		{
			// weather goto ringshadow [km up] [degrees off]: over the day side where the rings' shadow lies thickest on the
			// clouds, the sun highest, looking down from that far off the vertical on the sunward side (none on a world
			// without rings; a giant too).
			const FVector Sun = Planet->GetStarDirection();
			const FVector Up = Planet->GetActorUpVector();
			const double Inner = Planet->Style.RingInner, Outer = Planet->Style.RingOuter;
			const double Sn = FVector::DotProduct(Sun, Up);
			FVector BestDir = FVector::ZeroVector;
			double BestScore = 0.0;
			if (Planet->Style.bRings && Outer > Inner && FMath::Abs(Sn) > 1.0e-3)
			{
				// (Every degree over the day side: where the way to the sun crosses the ring plane among the rings, by the
				// rings' density there and the sun's height.)
				const FVector E1 = FVector::CrossProduct(Up, Sun).GetSafeNormal(), E2 = FVector::CrossProduct(Sun, E1);
				for (int32 A = 0; A < 90; ++A)
				{
					for (int32 B = 0; B < 360; B += 2)
					{
						const double Th = FMath::DegreesToRadians((double)A), Ph = FMath::DegreesToRadians((double)B);
						const FVector D = (Sun * FMath::Cos(Th) + (E1 * FMath::Cos(Ph) + E2 * FMath::Sin(Ph)) * FMath::Sin(Th)).GetSafeNormal();
						const double T = -FVector::DotProduct(D, Up) / Sn;
						if (T <= 0.0) { continue; }
						const double R = (D + Sun * T).Size();
						if (R < Inner || R > Outer) { continue; }
						const double Score = Planet->RingDensityAt((float)((R - Inner) / (Outer - Inner))) * Planet->Style.RingOpacity * FMath::Cos(Th);
						if (Score > BestScore) { BestScore = Score; BestDir = D; }
					}
				}
			}
			if (BestScore <= 0.0) { UE_LOG(LogTemp, Log, TEXT("Weather goto: %s's rings cast no shadow on its day side now"), *Planet->GetDisplayName()); }
			else
			{
				const double UpKm = FMath::Max((double)Arg(3, 2000.f), 10.0);
				const double Off = FMath::DegreesToRadians((double)Arg(4, 20.f));
				FVector Side = Sun - BestDir * FVector::DotProduct(Sun, BestDir);
				Side = Side.IsNearlyZero() ? FVector::CrossProduct(BestDir, FVector::UpVector).GetSafeNormal() : Side.GetSafeNormal();
				const FVector Centre = Planet->GetActorLocation(), Over = Centre + BestDir * Planet->GetRadiusCm();
				const FVector Loc = Over + (BestDir * FMath::Cos(Off) + Side * FMath::Sin(Off)) * (UpKm * 1.0e5);
				if (WarpDrive && WarpDrive->IsWarpEngaged()) { WarpDrive->DisengageWarp(); }
				if (Movement) { Movement->SetThrottle(0.0); Movement->Velocity = FVector::ZeroVector; Movement->AngularVelocity = FRotator::ZeroRotator; Movement->SetWarp(false, 0.0); }
				SetActorLocationAndRotation(Loc, (Over - Loc).Rotation(), false, nullptr, ETeleportType::TeleportPhysics);
				if (UFloatingOriginComponent* Origin = ASlonkGameMode::FindFloatingOrigin(GetWorld())) { Origin->ShiftWorld(-GetActorLocation()); }
				FreeLookAngles = FVector2D::ZeroVector;
				UE_LOG(LogTemp, Log, TEXT("Weather goto: the rings' shadow on %s at %.1f degrees latitude, %.0f km up, the sun %.0f degrees from its zenith, %.2f of its light kept off"),
					*Planet->GetDisplayName(), FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(FVector::DotProduct(BestDir, Up), -1.0, 1.0))), UpKm,
					FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(BestDir, Sun), -1.0, 1.0))), FMath::Clamp(BestScore / FMath::Max(FVector::DotProduct(BestDir, Sun), 1.0e-3), 0.0, 1.0));
			}
		}
		else if (ArgStr(1) == TEXT("goto") && (ArgStr(2) == TEXT("closed") || ArgStr(2) == TEXT("open") || ArgStr(2) == TEXT("streets")))
		{
			// weather goto <closed|open|streets> [km up] [degrees off]: over the day side where the clouds' organisation has
			// that regime most as the weather's maps have it now (APlanetBody::OrgRegimesAt: closed cells, open cells or
			// streets), the sun highest among the places within 0.02 of the most, that high over it (400 km: under
			// slonk.Clouds.OrgTopKm, its cells resolved), looking down from that far off the vertical on the sunward side.
			// Looked for every degree where the sun stands over 20 degrees up.
			const int32 Which = ArgStr(2) == TEXT("closed") ? 0 : ArgStr(2) == TEXT("open") ? 1 : 2;
			const FVector Sun = Planet->GetStarDirection();
			const FVector Up = Planet->GetActorUpVector();
			const FVector E1 = FVector::CrossProduct(Up, FMath::Abs(FVector::DotProduct(Up, FVector::XAxisVector)) < 0.9 ? FVector::XAxisVector : FVector::YAxisVector).GetSafeNormal();
			const FVector E2 = FVector::CrossProduct(Up, E1);
			struct FPlace { FVector Dir; double W; double SunUp; };
			TArray<FPlace> Places;
			double BestW = 0.0;
			for (int32 La = -89; La <= 89; ++La)
			{
				for (int32 Lo = 0; Lo < 360; ++Lo)
				{
					const double Lat = FMath::DegreesToRadians((double)La), Lon = FMath::DegreesToRadians((double)Lo);
					const FVector D = (Up * FMath::Sin(Lat) + (E1 * FMath::Cos(Lon) + E2 * FMath::Sin(Lon)) * FMath::Cos(Lat)).GetSafeNormal();
					const double SunUp = FVector::DotProduct(D, Sun);
					if (SunUp < 0.34) { continue; }
					const double W = Planet->OrgRegimesAt(D)[Which];
					if (W < 0.05) { continue; }
					Places.Add({ D, W, SunUp });
					BestW = FMath::Max(BestW, W);
				}
			}
			FVector BestDir = FVector::ZeroVector;
			double BestSun = -1.0;
			for (const FPlace& Pl : Places)
			{
				if (Pl.W >= BestW - 0.02 && Pl.SunUp > BestSun) { BestDir = Pl.Dir; BestSun = Pl.SunUp; }
			}
			if (BestW < 0.05) { UE_LOG(LogTemp, Log, TEXT("Weather goto: no %s on %s's day side now"), Which == 0 ? TEXT("closed cells") : Which == 1 ? TEXT("open cells") : TEXT("streets"), *Planet->GetDisplayName()); }
			else
			{
				const double UpKm = FMath::Max((double)Arg(3, 400.f), 10.0);
				const double Off = FMath::DegreesToRadians((double)Arg(4, 20.f));
				FVector Side = Sun - BestDir * FVector::DotProduct(Sun, BestDir);
				Side = Side.IsNearlyZero() ? FVector::CrossProduct(BestDir, FVector::UpVector).GetSafeNormal() : Side.GetSafeNormal();
				const FVector Centre = Planet->GetActorLocation(), Over = Centre + BestDir * Planet->GetRadiusCm();
				const FVector Loc = Over + (BestDir * FMath::Cos(Off) + Side * FMath::Sin(Off)) * (UpKm * 1.0e5);
				if (WarpDrive && WarpDrive->IsWarpEngaged()) { WarpDrive->DisengageWarp(); }
				if (Movement) { Movement->SetThrottle(0.0); Movement->Velocity = FVector::ZeroVector; Movement->AngularVelocity = FRotator::ZeroRotator; Movement->SetWarp(false, 0.0); }
				SetActorLocationAndRotation(Loc, (Over - Loc).Rotation(), false, nullptr, ETeleportType::TeleportPhysics);
				if (UFloatingOriginComponent* Origin = ASlonkGameMode::FindFloatingOrigin(GetWorld())) { Origin->ShiftWorld(-GetActorLocation()); }
				FreeLookAngles = FVector2D::ZeroVector;
				UE_LOG(LogTemp, Log, TEXT("Weather goto: %s at %.2f over %s at %.1f degrees latitude, %.0f km up, the sun %.0f degrees from its zenith"),
					Which == 0 ? TEXT("closed cells") : Which == 1 ? TEXT("open cells") : TEXT("streets"), BestW, *Planet->GetDisplayName(),
					FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(FVector::DotProduct(BestDir, Up), -1.0, 1.0))), UpKm,
					FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(BestSun, -1.0, 1.0))));
			}
		}
		else if (ArgStr(1) == TEXT("goto") && Planet->IsGiant())
		{
			// weather goto <zone|belt|storm> [km up] [sun's height] [along|across|down|up], on a giant: among its decks, that
			// high over the deck's datum (the 10 bar level; 60 km), in the middle of a zone, of a belt or in one of its
			// thunderstorms, where the sun stands that many degrees up (30), looking along the band (east), across it
			// (north), or along it and 30 degrees down or up. Looked for every 2 degrees from 60 degrees south to 60 north.
			const FString Kind = ArgStr(2);
			const FVector Sun = Planet->GetStarDirection();
			const FVector Pole = Planet->GetActorUpVector();
			if (Kind != TEXT("zone") && Kind != TEXT("belt") && Kind != TEXT("storm"))
			{
				UE_LOG(LogTemp, Warning, TEXT("Weather goto on a giant: zone, belt or storm [km over the deck's datum] [the sun's height] [along|across|down|up]"));
				return;
			}
			const double Want = FMath::Sin(FMath::DegreesToRadians(FMath::Clamp((double)Arg(4, 30.f), -90.0, 90.0)));
			FVector Best = FVector::ZeroVector;
			double BestScore = -1.0e9;
			const FTransform& BT = Planet->GetActorTransform();
			for (double Lat = -60.0; Lat <= 60.0; Lat += 2.0)
			{
				for (double Lon = -180.0; Lon < 180.0; Lon += 2.0 / FMath::Max(FMath::Cos(FMath::DegreesToRadians(Lat)), 0.3))
				{
					const double La = FMath::DegreesToRadians(Lat), Lo = FMath::DegreesToRadians(Lon);
					const FVector Dir = BT.TransformVectorNoScale(FVector(FMath::Cos(La) * FMath::Cos(Lo), FMath::Cos(La) * FMath::Sin(Lo), FMath::Sin(La)));
					const double SunMiss = FMath::Abs(FVector::DotProduct(Dir, Sun) - Want);
					if (SunMiss > 0.12) { continue; }
					const FVector At = Planet->GetActorLocation() + Dir * Planet->GetRadiusCm();
					const SlonkPrecip::FSkyOver Sky = Planet->SkyOver(At);
					// (A zone or a belt as the decks draw them, deep in its band, out of the storms; or the stormiest.)
					bool bZone = false; float Inner = 0.f, Top = 0.f;
					Planet->GiantColumnAt(At, bZone, Inner, Top);
					const double Score = Kind == TEXT("storm") ? Sky.Storm
						: (Kind == TEXT("zone")) == bZone ? Inner - 2.0 * Sky.Storm : -1.0;
					if (Score - SunMiss <= BestScore) { continue; }
					BestScore = Score - SunMiss;
					Best = Dir;
				}
			}
			if (Best.IsNearlyZero()) { UE_LOG(LogTemp, Log, TEXT("Weather goto: no place on %s with the sun that high"), *Planet->GetDisplayName()); }
			else if (Kind == TEXT("storm") && BestScore < 0.05) { UE_LOG(LogTemp, Log, TEXT("Weather goto: no thunderstorm on %s with the sun that high"), *Planet->GetDisplayName()); }
			else
			{
				const double UpKm = FMath::Max((double)Arg(3, 60.f), 0.5);
				const FVector Centre = Planet->GetActorLocation();
				const FVector Loc = Centre + Best * (Planet->GetRadiusCm() + UpKm * 1.0e5);
				const FVector East = FVector::CrossProduct(Pole, Best).GetSafeNormal(), North = FVector::CrossProduct(Best, East);
				const FString Look = ArgStr(5);
				FVector Fwd = Look == TEXT("across") ? North : East;
				if (Look == TEXT("down")) { Fwd = (East * FMath::Cos(PI / 6.0) - Best * FMath::Sin(PI / 6.0)); }
				else if (Look == TEXT("up")) { Fwd = (East * FMath::Cos(PI / 6.0) + Best * FMath::Sin(PI / 6.0)); }
				if (WarpDrive && WarpDrive->IsWarpEngaged()) { WarpDrive->DisengageWarp(); }
				if (Movement) { Movement->GroundBody = Planet; Movement->SetThrottle(0.0); Movement->Velocity = FVector::ZeroVector; Movement->AngularVelocity = FRotator::ZeroRotator; Movement->SetWarp(false, 0.0); }
				SetActorLocationAndRotation(Loc, FRotationMatrix::MakeFromXZ(Fwd, Best).Rotator(), false, nullptr, ETeleportType::TeleportPhysics);
				if (UFloatingOriginComponent* Origin = ASlonkGameMode::FindFloatingOrigin(GetWorld())) { Origin->ShiftWorld(-GetActorLocation()); }
				FreeLookAngles = FVector2D::ZeroVector;
				const FVector At = Planet->GetActorLocation() + Best * Planet->GetRadiusCm();
				const SlonkPrecip::FSkyOver Sky = Planet->SkyOver(At);
				bool bZone = false; float Inner = 0.f, Top = 0.f;
				Planet->GiantColumnAt(At, bZone, Inner, Top);
				UE_LOG(LogTemp, Log, TEXT("Weather goto: %s's %s at %.1f degrees latitude, %.0f km over the deck (%.2f bar), the sun %.0f degrees up; a %s %.2f into its band, its top deck %.2f high, storm %.2f"),
					*Planet->GetDisplayName(), *Kind, FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(FVector::DotProduct(Best, Pole), -1.0, 1.0))), UpKm,
					Planet->PressureBarAt(UpKm * 1.0e5), FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(FVector::DotProduct(Best, Sun), -1.0, 1.0))),
					bZone ? TEXT("zone") : TEXT("belt"), Inner, Top, Sky.Storm);
			}
		}
		else if (ArgStr(1) == TEXT("goto") && (ArgStr(2) == TEXT("rain") || ArgStr(2) == TEXT("snow") || ArgStr(2) == TEXT("storm")))
		{
			// weather goto <rain|snow|storm> [m up] [heading]: down on the land where the most of it falls on the day side (the
			// sun 20 degrees up or more), that high over the ground, looking along the heading terrain goto takes (across
			// the sun by default): rain where the air on the ground is over its freezing point, snow where it is under,
			// a thunderstorm's heart; on ground 300 m under the clouds' base at least (a mountain in the cloud is a
			// whiteout). Looked for every 3 degrees from 66 degrees south to 66 north (78 for snow). A storm on the night side with
			// night after the heading.
			const FString Kind = ArgStr(2);
			const FTransform& TT = Planet->Terrain ? Planet->Terrain->GetComponentTransform() : Planet->GetActorTransform();
			const FPlanetTerrainParams* TP = Planet->Terrain ? &Planet->Terrain->GetParams() : nullptr;
			const FVector Sun = Planet->GetStarDirection();
			FVector Best = FVector::ZeroVector;
			double BestScore = 0.0;
			int32 Looked = 0;
			const double Reach = Kind == TEXT("snow") ? 78.0 : 66.0;
			const double UnderBaseCm = (double)Planet->Style.CloudBaseKm * 1.0e5 - 3.0e4;
			// (A storm by night when asked: weather goto storm 25 across night.)
			const bool bNight = Kind == TEXT("storm") && ArgStr(5) == TEXT("night");
			for (double Lat = -Reach; TP && Lat <= Reach; Lat += 3.0)
			{
				for (double Lon = -180.0; Lon < 180.0; Lon += 3.0 / FMath::Max(FMath::Cos(FMath::DegreesToRadians(Lat)), 0.2))
				{
					const double La = FMath::DegreesToRadians(Lat), Lo = FMath::DegreesToRadians(Lon);
					const FVector Dir(FMath::Cos(La) * FMath::Cos(Lo), FMath::Cos(La) * FMath::Sin(Lo), FMath::Sin(La));
					const FVector World = TT.TransformPositionNoScale(Dir * Planet->GetRadiusCm());
					const double SunUpHere = FVector::DotProduct((World - Planet->GetActorLocation()).GetSafeNormal(), Sun);
					if (bNight ? SunUpHere > -0.2 : SunUpHere < 0.34) { continue; }
					const SlonkPrecip::FSkyOver Sky = Planet->SkyOver(World);
					const float Deck = FMath::SmoothStep(0.9f, 0.99f, Sky.Cover) * Sky.Sheet * (0.15f + 3.85f * FMath::SmoothStep(0.7f, 0.95f, Sky.Masses));
					const float Thunder = Sky.Kind == EStormKind::Thunder ? Sky.Storm : 0.f;
					// (A Titan's rain is out of showers, which its haze does not show: what falls there now, and rather where it rains often: about
					// the equator only the narrow heart of a shower does, and has drifted off in seconds.)
					const double Score = Kind == TEXT("storm") ? Thunder : Planet->bHazyMoon ? SlonkPrecip::PrecipFor(UPlanetPrecipComponent::InputAt(*Planet, World)).MmPerHour * SlonkTerrain::RainShareAt(*TP, Dir) : Deck;
					if (Score <= BestScore) { continue; }
					const double H = SlonkTerrain::Sample(*TP, Dir, 2.0e5).HeightCm;
					if (H <= 0.0 || H > UnderBaseCm) { continue; }
					const double T = SlonkTerrain::TemperatureN(*TP, Dir, H);
					if ((Kind == TEXT("snow") && T > -0.02) || (Kind != TEXT("snow") && T < 0.03)) { continue; }
					++Looked;
					BestScore = Score;
					Best = Dir;
				}
			}
			if (Best.IsNearlyZero()) { UE_LOG(LogTemp, Log, TEXT("Weather goto: no %s on %s's day side"), *Kind, *Planet->GetDisplayName()); }
			else
			{
				UE_LOG(LogTemp, Log, TEXT("Weather goto: the most %s on %s's day side, %.2f (of %d places that beat the one before)"), *Kind, *Planet->GetDisplayName(), BestScore, Looked);
				// On this world: terrain goto takes the ground the ship follows, which is still the last world's after a
				// spawnplanet (it is chosen again each tick, and is this one from the next).
				if (Movement) { Movement->GroundBody = Planet; }
				DebugCommand = FString::Printf(TEXT("terrain goto dir:%.6f,%.6f,%.6f %.0f %s"), Best.X, Best.Y, Best.Z, Arg(3, 25.f), Args.IsValidIndex(4) ? *ArgStr(4) : TEXT("across"));
				ProcessDebugCommand();
			}
		}
		else if (ArgStr(1) == TEXT("goto"))
		{
			// weather goto <tropical|low|noon> [km off] [degrees off] [night]: over the storm of that kind on the world's map
			// nearest the middle of its day side (its night side, with night, anywhere after the kind: for its lightning seen
			// from over it), or over that middle itself (noon: a world with no lows, a Venus's one cell), that far from it along
			// the line of sight, looking down at it from that far off the vertical (on the sunward side, so the sun is behind
			// the camera): as high as that less the slant (the log says how high). A storm in its prime, where there is one
			// (the weather moves: some are newborn or dying).
			const bool bNoon = ArgStr(2) == TEXT("noon");
			const bool bTropical = !bNoon && ArgStr(2) != TEXT("low");
			bool bNight = false;
			TArray<int32> NumAt;
			for (int32 I = 3; I < Args.Num(); ++I) { if (ArgStr(I) == TEXT("night")) { bNight = true; } else { NumAt.Add(I); } }
			const auto NumArg = [&](int32 K, float Default) { return NumAt.IsValidIndex(K) ? Arg(NumAt[K], Default) : Default; };
			const FTransform Frame = Planet->GetWeatherFrame();
			const FVector Sun = Planet->GetStarDirection();
			const FWeatherStorm* Best = nullptr;
			FVector BestDir = FVector::ZeroVector;
			double BestDot = -2.0;
			const TArray<FWeatherStorm> Storms = Planet->GetWeatherStorms();
			float Prime = 0.f;
			for (const FWeatherStorm& S : Storms) { if (S.bTropical == bTropical) { Prime = FMath::Max(Prime, S.Strength); } }
			for (const FWeatherStorm& S : Storms)
			{
				if (bNoon || S.bTropical != bTropical || S.Strength < Prime * 0.7f) { continue; }
				const FVector Dir = Frame.TransformVectorNoScale(S.Centre).GetSafeNormal();
				const double Dot = FVector::DotProduct(Dir, Sun) * (bNight ? -1.0 : 1.0);
				if (Dot > BestDot) { BestDot = Dot; Best = &S; BestDir = Dir; }
			}
			if (bNoon) { BestDir = (bNight ? -Sun : Sun).GetSafeNormal(); BestDot = 1.0; }
			if (!Best && !bNoon) { UE_LOG(LogTemp, Log, TEXT("Weather: %s has no %s on its map"), *Planet->GetDisplayName(), bTropical ? TEXT("tropical cyclone") : TEXT("low")); }
			else
			{
				const double UpCm = Planet->GetRadiusCm() + FMath::Max((double)NumArg(0, 2000.f), 10.0) * 1.0e5;
				const double Off = FMath::DegreesToRadians((double)NumArg(1, 20.f));
				// Off the vertical toward the sun, about the storm's middle.
				FVector Side = Sun - BestDir * FVector::DotProduct(Sun, BestDir);
				Side = Side.IsNearlyZero() ? FVector::CrossProduct(BestDir, FVector::UpVector).GetSafeNormal() : Side.GetSafeNormal();
				const FVector Centre = Planet->GetActorLocation(), Over = Centre + BestDir * Planet->GetRadiusCm();
				const FVector Loc = Over + (BestDir * FMath::Cos(Off) + Side * FMath::Sin(Off)) * (UpCm - Planet->GetRadiusCm());
				if (WarpDrive && WarpDrive->IsWarpEngaged()) { WarpDrive->DisengageWarp(); }
				if (Movement) { Movement->SetThrottle(0.0); Movement->Velocity = FVector::ZeroVector; Movement->AngularVelocity = FRotator::ZeroRotator; Movement->SetWarp(false, 0.0); }
				SetActorLocationAndRotation(Loc, (Over - Loc).Rotation(), false, nullptr, ETeleportType::TeleportPhysics);
				if (UFloatingOriginComponent* Origin = ASlonkGameMode::FindFloatingOrigin(GetWorld())) { Origin->ShiftWorld(-GetActorLocation()); }
				FreeLookAngles = FVector2D::ZeroVector;
				// (The km asked for are how far off the storm's middle the ship stands, along its line of sight; it stands as
				// high as that less the slant, some 47 km at 54 km off and 30 degrees.)
				if (bNoon)
				{
					// (Its latitude in the weather frame, as a storm's is given.)
					const FVector InFrame = Frame.InverseTransformVectorNoScale(BestDir).GetSafeNormal();
					UE_LOG(LogTemp, Log, TEXT("Weather goto: over the middle of the %s side at %.1f degrees latitude, %.0f km off it and %.1f km up"),
						bNight ? TEXT("night") : TEXT("day"), FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(InFrame.Z, -1.0, 1.0))),
						(UpCm - Planet->GetRadiusCm()) / 1.0e5, ((Loc - Centre).Size() - Planet->GetRadiusCm()) / 1.0e5);
				}
				else
				{
					UE_LOG(LogTemp, Log, TEXT("Weather goto: over a %s at %.1f degrees latitude, %.0f km off it and %.1f km up, the sun %.0f degrees from its zenith; %.0f%% through its life, at %.0f%% strength"),
						bTropical ? TEXT("tropical cyclone") : TEXT("low"), FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(Best->Centre.Z, -1.0, 1.0))),
						(UpCm - Planet->GetRadiusCm()) / 1.0e5, ((Loc - Centre).Size() - Planet->GetRadiusCm()) / 1.0e5, FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(bNight ? -BestDot : BestDot, -1.0, 1.0))), Best->Age * 100.f, Best->Strength * 100.f);
				}
			}
		}
		else
		{
			if (ArgStr(1) == TEXT("remake")) { Planet->RemakeWeather(); }
			UE_LOG(LogTemp, Log, TEXT("Weather: %s, a %.1f-hour day: %s; storms: %s %.2f%s"), *Planet->GetDisplayName(),
				FMath::IsNearlyZero(Planet->SpinDegPerSec) ? 0.f : 360.f / FMath::Abs(Planet->SpinDegPerSec) / 3600.f,
				*SlonkWeather::Describe(Planet->GetCirculation()), SlonkWeather::StormName(Planet->GetStormKind()), Planet->GetStormAmount(),
				ArgStr(1) == TEXT("remake") ? TEXT(" (its map made again)") : TEXT(""));
		}
	}
	else if (Op == TEXT("aurora"))
	{
		// aurora [status]: the nav target's auroras, or the nearest world's (Aurora.h): its field, its star's wind on it, where
		//   its ovals lie and how bright.
		// aurora wind <x>: the wind on it times x from now on (a harder wind pushes the ovals toward the equator).
		// aurora star <m|k|g|f|a|wd|young|herbig|pair|none> [AU]: the world's auroras as if it orbited such a star, that far out
		//   (its temperate distance by the star's class, with none given).
		// aurora storm [0..1]: a substorm breaking out now.
		// aurora cme [0..1] [hours]: a storm of that strength from its star, its front here in so many hours (two hours ago if
		//   not said): see below.
		// aurora goto [km] [degrees off]: that far from the night side's oval at magnetic midnight (over the pole turned from
		//   the star), looking at it from that far off its vertical, from the equator's side.
		// aurora ground [km] [pole|along|equator] [m] [cloudy]: on the ground under the night side's oval (below).
		APlanetBody* Planet = nullptr;
		if (AStarshipHUD* H = PlayerHUD())
		{
			FNavObject Info;
			if (H->GetNavTargetInfo(Info)) { Planet = Cast<APlanetBody>(Info.Actor); }
		}
		if (!Planet)
		{
			double BestD = TNumericLimits<double>::Max();
			for (TActorIterator<APlanetBody> It(GetWorld()); It; ++It)
			{
				const double D = FVector::Dist(It->GetActorLocation(), GetActorLocation()) - It->GetRadiusCm();
				if (D < BestD) { BestD = D; Planet = *It; }
			}
		}
		const double Now = UGameClockSubsystem::Get(this) ? UGameClockSubsystem::Get(this)->GetSeconds() : 0.0;
		const FString Sub = ArgStr(1);
		if (!Planet) { UE_LOG(LogTemp, Log, TEXT("Aurora: no world near")); }
		else if (Sub == TEXT("wind")) { Planet->SetAuroraWindScale(Arg(2, 1.f)); }
		else if (Sub == TEXT("storm"))
		{
			Planet->KickSubstormForDebug(Args.Num() > 2 ? Arg(2, 1.f) : 1.f);
			UE_LOG(LogTemp, Log, TEXT("Aurora: a substorm breaks out on %s"), *Planet->GetDisplayName());
		}
		else if (Sub == TEXT("cme"))
		{
			FWorldStorm Sent;
			Sent.Strength = FMath::Clamp(Args.Num() > 2 ? Arg(2, 1.f) : 1.f, 0.f, 1.f);
			Sent.ArrivesS = SlonkSpaceWeather::Now(this) + 3600.0 * (Args.Num() > 3 ? Arg(3, 0.f) : -2.f);
			Sent.LastsS = 86400.0; Sent.SpeedKmS = 900.f + 1300.f * Sent.Strength;
			Sent.LeftS = Sent.ArrivesS - (double)Planet->GetAurora().OrbitAu * AStarSystem::AuCm / 1.0e5 / Sent.SpeedKmS;
			Planet->SendStorm(Sent);
		}
		else if (Sub == TEXT("star"))
		{
			const FString Name = ArgStr(2).ToLower();
			EStarClass Class = EStarClass::G; EStellarKind Kind = EStellarKind::Ordinary;
			bool bKnown = true;
			if (Name == TEXT("m")) { Class = EStarClass::M; }
			else if (Name == TEXT("k")) { Class = EStarClass::K; }
			else if (Name == TEXT("g")) { Class = EStarClass::G; }
			else if (Name == TEXT("f")) { Class = EStarClass::F; }
			else if (Name == TEXT("a")) { Class = EStarClass::A; }
			else if (Name == TEXT("wd")) { Class = EStarClass::WhiteDwarf; }
			else if (Name == TEXT("young")) { Class = EStarClass::K; Kind = EStellarKind::YoungTTauri; }
			else if (Name == TEXT("herbig")) { Class = EStarClass::A; Kind = EStellarKind::YoungHerbig; }
			else if (Name == TEXT("pair")) { Class = EStarClass::K; Kind = EStellarKind::ClosePair; }
			else if (Name == TEXT("none")) { Class = EStarClass::None; }
			else { bKnown = false; UE_LOG(LogTemp, Warning, TEXT("aurora star: m, k, g, f, a, wd, young, herbig, pair or none")); }
			if (bKnown)
			{
				const float Au = Args.Num() > 3 ? Arg(3, 1.f) : (float)AStarSystem::LuminosityScale(Class);
				Planet->SetAuroraStarForDebug(SlonkAurora::ActivityFor(Class, Kind, GetTypeHash(Planet->GetDisplayName())), Au);
			}
		}
		else if (Sub == TEXT("goto"))
		{
			const FAuroraNow N = Planet->GetAuroraNow();
			if (!Planet->GetAurora().bOn) { UE_LOG(LogTemp, Log, TEXT("Aurora: %s has none: %s"), *Planet->GetDisplayName(), *SlonkAurora::Describe(Planet->GetAurora(), Now)); }
			else
			{
				// The pole turned from the star, so its midnight side is dark whatever the season.
				const FVector Sun = Planet->GetStarDirection();
				FVector Pole = Planet->GetMagneticAxisWorld();
				if (FVector::DotProduct(Pole, Sun) > 0.0) { Pole = -Pole; }
				FVector Midnight = -Sun - Pole * FVector::DotProduct(-Sun, Pole);
				Midnight = Midnight.IsNearlyZero() ? FVector::CrossProduct(Pole, FVector::UpVector).GetSafeNormal() : Midnight.GetSafeNormal();
				const double C = N.ColatNight;
				const FVector Dir = (Pole * FMath::Cos(C) + Midnight * FMath::Sin(C)).GetSafeNormal();
				const FVector Equatorward = (Midnight * FMath::Cos(C) - Pole * FMath::Sin(C)).GetSafeNormal();
				const double R = Planet->GetRadiusCm();
				const FVector Over = Planet->GetMagneticCentreWorld() + Dir * R;
				const double Far = FMath::Max((double)Arg(2, 2500.f), 10.0) * 1.0e5;
				const double Off = FMath::DegreesToRadians((double)Arg(3, 30.f));
				const FVector Loc = Over + (Dir * FMath::Cos(Off) + Equatorward * FMath::Sin(Off)) * Far;
				// (Before the floating origin moves the world under these.)
				const double SunBelowDeg = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(-FVector::DotProduct((Over - Planet->GetActorLocation()).GetSafeNormal(), Sun), -1.0, 1.0)));
				if (WarpDrive && WarpDrive->IsWarpEngaged()) { WarpDrive->DisengageWarp(); }
				if (Movement) { Movement->SetThrottle(0.0); Movement->Velocity = FVector::ZeroVector; Movement->AngularVelocity = FRotator::ZeroRotator; Movement->SetWarp(false, 0.0); }
				SetActorLocationAndRotation(Loc, (Over - Loc).Rotation(), false, nullptr, ETeleportType::TeleportPhysics);
				if (UFloatingOriginComponent* Origin = ASlonkGameMode::FindFloatingOrigin(GetWorld())) { Origin->ShiftWorld(-GetActorLocation()); }
				FreeLookAngles = FVector2D::ZeroVector;
				UE_LOG(LogTemp, Log, TEXT("Aurora goto: %.0f km from %s's oval at magnetic midnight, %.0f degrees magnetic latitude, %.0f degrees off its vertical; the sun %.0f degrees below its horizon"),
					Far / 1.0e5, *Planet->GetDisplayName(), 90.0 - FMath::RadiansToDegrees(C), FMath::RadiansToDegrees(Off), SunBelowDeg);
			}
		}
		else if (Sub == TEXT("ground"))
		{
			// aurora ground [km] [pole|along|equator] [m] [cloudy]: down on the night side, that far toward the equator from
			// the oval's middle at magnetic midnight (150 km by default, so its curtains hang in the sky toward the pole; 0
			// under them), m over the ground (30 by default), looking toward the pole, along the oval or away. Of the places
			// within three hours of midnight there with the sun 12 degrees under the horizon or more, the one with the
			// clearest sky (cloudy: the one nearest half covered, to see the clouds hide them).
			const FAuroraNow N = Planet->GetAuroraNow();
			if (!Planet->GetAurora().bOn || !Planet->Terrain) { UE_LOG(LogTemp, Log, TEXT("Aurora ground: %s has none, or no ground: %s"), *Planet->GetDisplayName(), *SlonkAurora::Describe(Planet->GetAurora(), Now)); }
			else
			{
				const FVector Sun = Planet->GetStarDirection();
				FVector Pole = Planet->GetMagneticAxisWorld();
				if (FVector::DotProduct(Pole, Sun) > 0.0) { Pole = -Pole; }
				FVector Midnight = -Sun - Pole * FVector::DotProduct(-Sun, Pole);
				Midnight = Midnight.IsNearlyZero() ? FVector::CrossProduct(Pole, FVector::UpVector).GetSafeNormal() : Midnight.GetSafeNormal();
				const FVector East = FVector::CrossProduct(Pole, Midnight);
				const double R = Planet->GetRadiusCm();
				const double C = N.ColatNight + (double)Arg(2, 150.f) * 1.0e5 / R;
				const FVector Centre = Planet->GetActorLocation();
				FVector Best = FVector::ZeroVector;
				float BestClear = -1.f, BestSunUp = 0.f, BestCover = 0.f;
				const bool bCloudy = ArgStr(5) == TEXT("cloudy");
				for (int32 k = -9; k <= 9; ++k)
				{
					const double A = FMath::DegreesToRadians(5.0 * k);
					const FVector From = (Pole * FMath::Cos(C) + (Midnight * FMath::Cos(A) + East * FMath::Sin(A)) * FMath::Sin(C)).GetSafeNormal();
					const FVector Up = (Planet->GetMagneticCentreWorld() + From * R - Centre).GetSafeNormal();
					const float SunUp = (float)FVector::DotProduct(Up, Sun);
					if (SunUp > -0.21f) { continue; }
					// (A little the nearer midnight among equals.)
					const float Cover = Planet->SkyOver(Centre + Up * R).Cover;
					const float Clear = (bCloudy ? 1.f - FMath::Abs(Cover - 0.55f) : 1.f - Cover) - 0.002f * FMath::Abs(k);
					if (Clear > BestClear) { BestClear = Clear; Best = Up; BestSunUp = SunUp; BestCover = Cover; }
				}
				if (Best.IsNearlyZero()) { UE_LOG(LogTemp, Log, TEXT("Aurora ground: no night under %s's oval near magnetic midnight now"), *Planet->GetDisplayName()); }
				else
				{
					const FVector Local = Planet->Terrain->GetComponentTransform().InverseTransformVectorNoScale(Best).GetSafeNormal();
					UE_LOG(LogTemp, Log, TEXT("Aurora ground: %.0f km toward the equator from %s's oval near magnetic midnight, %.0f degrees magnetic latitude; the sun %.0f degrees below the horizon, the sky %.0f%% covered"),
						Arg(2, 150.f), *Planet->GetDisplayName(), 90.0 - FMath::RadiansToDegrees(C), FMath::RadiansToDegrees(FMath::Asin(-BestSunUp)), 100.f * BestCover);
					if (Movement) { Movement->GroundBody = Planet; }
					DebugCommand = FString::Printf(TEXT("terrain goto dir:%.6f,%.6f,%.6f %.0f across"), Local.X, Local.Y, Local.Z, Arg(4, 30.f));
					ProcessDebugCommand();
					// Then facing the way asked, level.
					const FVector Up = (GetActorLocation() - Planet->GetActorLocation()).GetSafeNormal();
					const FVector ToPole = (Pole - Up * FVector::DotProduct(Pole, Up)).GetSafeNormal();
					const FString Way = ArgStr(3);
					const FVector Fwd = Way == TEXT("along") ? FVector::CrossProduct(Up, ToPole) : (Way == TEXT("equator") ? -ToPole : ToPole);
					if (!Fwd.IsNearlyZero()) { SetActorRotation(FRotationMatrix::MakeFromXZ(Fwd, Up).ToQuat(), ETeleportType::TeleportPhysics); }
				}
			}
		}
		if (Planet)
		{
			const FStarActivity& St = Planet->GetAurora().Star;
			UE_LOG(LogTemp, Log, TEXT("Aurora: %s: %s; its star: %s, %.2g flares a day%s"), *Planet->GetDisplayName(), *SlonkAurora::Describe(Planet->GetAurora(), Now, Planet->GetStarStorm()), St.Kind, St.FlaresPerDay,
				St.CycleYears > 0.f ? *FString::Printf(TEXT(", a %.0f-year cycle at %+.2f"), St.CycleYears, St.CycleAt(Now)) : TEXT(""));
			TArray<FWorldStorm> Storms;
			Planet->GetStorms(Storms);
			const double Calendar = SlonkSpaceWeather::Now(this);
			for (const FWorldStorm& S : Storms)
			{
				UE_LOG(LogTemp, Log, TEXT("Aurora:   a storm of %.2f, %.0f km/s, left the star %.1f h ago, its front %s %.1f h, gone by in %.1f h"), S.Strength, S.SpeedKmS, (Calendar - S.LeftS) / 3600.0,
					S.ArrivesS > Calendar ? TEXT("here in") : TEXT("came over"), FMath::Abs(S.ArrivesS - Calendar) / 3600.0, (S.ArrivesS + S.LastsS - Calendar) / 3600.0);
			}
		}
	}
	else if (Op == TEXT("flora"))
	{
		// flora [status|plans]: what grows on the world under the ship (or the nearest with terrain), a line a species.
		// flora strange <0..1> | flora star <m|k|g|f|a>: the flora the world would roll at another strangeness, or under
		// another star's light, in place of its own (its sky, seas and climate stay as they are).
		// flora goto <cover|bush|tree|cold|giant|slot <n>> <alt m> [night]: parks the ship beside a plant of that slot: the
		// nearest to the wooded ground (for a giant, the giants' groves) nearest under the ship, or with night nearest the
		// middle of the night side; a few of its heights back from it on the sunward side, at the height asked over the
		// ground, nose toward it.
		APlanetBody* Planet = Movement ? Cast<APlanetBody>(Movement->GroundBody.Get()) : nullptr;
		if (!Planet)
		{
			double BestD = TNumericLimits<double>::Max();
			for (TActorIterator<APlanetBody> It(GetWorld()); It; ++It)
			{
				const double D = FVector::Dist(It->GetActorLocation(), GetActorLocation());
				if (It->HasTerrain() && D < BestD) { BestD = D; Planet = *It; }
			}
		}
		const FString Mode = ArgStr(1);
		if (!Planet || !Planet->Terrain) { UE_LOG(LogTemp, Log, TEXT("Flora: no world with terrain near")); }
		else if (Mode == TEXT("strange")) { Planet->SetFloraForDebug(FMath::Clamp(Arg(2, 0.f), 0.f, 1.f), Planet->StarLight); }
		else if (Mode == TEXT("star"))
		{
			EStarLight Light = Planet->StarLight;
			if (SlonkFloraCommands::LightNamed(ArgStr(2), Light)) { Planet->SetFloraForDebug(Planet->FloraProfile.Strangeness, Light); }
			else { UE_LOG(LogTemp, Warning, TEXT("flora star: m, k, g, f or a")); }
		}
		else if (Mode == TEXT("goto") && Movement)
		{
			const FString What = ArgStr(2);
			const bool bBySlot = What == TEXT("slot");
			int32 Slot = bBySlot ? (int32)Arg(3, 0.f) : (What == TEXT("cover") ? SlonkFlora::Slot::Cover : (What == TEXT("bush") ? SlonkFlora::Slot::Bush : (What == TEXT("tree") ? SlonkFlora::Slot::Warm
				: (What == TEXT("cold") ? SlonkFlora::Slot::Cold : (What == TEXT("giant") ? SlonkFlora::Slot::Giant : -1)))));
			const int32 AltArg = bBySlot ? 4 : 3;
			const double AltCm = Arg(AltArg, 60.f) * 100.0;
			const bool bNight = ArgStr(AltArg + 1) == TEXT("night");
			const FTransform TT = Planet->Terrain->GetComponentTransform();
			const double R = (double)Planet->RadiusKm * 1.0e5;
			const FVector Sun = Planet->GetStarDirection();
			const FVector SunL = TT.InverseTransformVectorNoScale(Sun).GetSafeNormal();
			const FVector Under = TT.InverseTransformPositionNoScale(GetActorLocation()).GetSafeNormal();
			FVector Dir = Under, Foot = FVector::ZeroVector;
			double GroundCm = 0.0, TallCm = 0.0;
			bool bFound = Slot >= 0 && Slot < SlonkFlora::MaxSpecies && Planet->FloraProfile.Species[Slot].bLive;
			if (bFound)
			{
				// The country it grows in first (searched over the globe as terrain goto searches), then the plant itself.
				const EFloraClass Class = SlonkFlora::ClassOf(Slot);
				const TCHAR* Country = Class == EFloraClass::Giant ? TEXT("giants") : (Class == EFloraClass::Tree ? TEXT("forest") : TEXT("green"));
				bFound = Planet->Terrain->FindFeature(Country, bNight ? -SunL : Under, Dir, GroundCm, bNight ? -SunL : SunL);
				if (bFound && !bBySlot)
				{
					// Whichever of the role's kind grows nearest there: a wood may be all of the cold's trees, or a
					// role's second species.
					const int32 Tries[4] = { Slot, SlonkFlora::SecondOfRole(Slot), Class == EFloraClass::Tree ? (int32)SlonkFlora::Slot::Cold : -1, Class == EFloraClass::Tree ? (int32)SlonkFlora::Slot::Cold2 : -1 };
					double NearestCm = TNumericLimits<double>::Max();
					bFound = false;
					for (const int32 Try : Tries)
					{
						FVector TryFoot; double TryTall = 0.0;
						if (Try < 0 || (What == TEXT("cold") && SlonkFlora::FirstOfRole(Try) != SlonkFlora::Slot::Cold) || !Planet->Terrain->FindPlant(Try, Dir, 4.0e6, TryFoot, TryTall)) { continue; }
						const double AwayCm = FMath::Acos(FMath::Clamp(FVector::DotProduct(TryFoot.GetSafeNormal(), Dir), -1.0, 1.0)) * R;
						if (AwayCm < NearestCm) { NearestCm = AwayCm; Foot = TryFoot; TallCm = TryTall; Slot = Try; bFound = true; }
					}
				}
				else if (bFound) { bFound = Planet->Terrain->FindPlant(Slot, Dir, 4.0e6, Foot, TallCm); }
			}
			if (!bFound) { UE_LOG(LogTemp, Log, TEXT("Flora goto %s: none found on %s (flora plans lists what grows there)"), *What, *Planet->GetDisplayName()); }
			else
			{
				const FVector UpP = Foot.GetSafeNormal();
				FVector Sunward = SunL - UpP * FVector::DotProduct(SunL, UpP);
				Sunward = Sunward.IsNearlyZero() ? FVector::CrossProduct(UpP, FVector::ZAxisVector).GetSafeNormal() : Sunward.GetSafeNormal();
				const double BackCm = FMath::Max(TallCm * (SlonkFlora::ClassOf(Slot) == EFloraClass::Giant ? 2.2 : 3.0), 3000.0);
				const FVector PosDir = (Foot + Sunward * BackCm).GetSafeNormal();
				SlonkLand::FWaitForDetailTiles Wait;
				const double Ground = SlonkTerrain::SurfaceHeightCm(Planet->Terrain->GetParams(), PosDir);
				const FVector PosL = PosDir * (R + Ground + AltCm);
				const FVector Pos = TT.TransformPositionNoScale(PosL);
				const FVector Up = TT.TransformVectorNoScale(PosDir);
				FVector Fwd = TT.TransformVectorNoScale(Foot - PosL);
				Fwd = (Fwd - Up * FVector::DotProduct(Fwd, Up)).GetSafeNormal();
				if (Fwd.IsNearlyZero()) { Fwd = FVector::CrossProduct(Up, FVector::ZAxisVector).GetSafeNormal(); }
				Movement->SetThrottle(0.0); Movement->Velocity = FVector::ZeroVector; Movement->AngularVelocity = FRotator::ZeroRotator;
				SetActorLocationAndRotation(Pos, FRotationMatrix::MakeFromXZ(Fwd, Up).ToQuat(), false, nullptr, ETeleportType::TeleportPhysics);
				Movement->SetTerrainFollow(AltCm);
				UE_LOG(LogTemp, Log, TEXT("Flora goto %s on %s: %s, %.1f m tall; parked %.0f m from it, %.0f m over the ground, facing it (up.sun %.2f)"), *What, *Planet->GetDisplayName(),
					*SlonkFlora::DescribeSpecies(Planet->FloraProfile, Slot), TallCm / 100.0, BackCm / 100.0, AltCm / 100.0, FVector::DotProduct(Up, Sun));
			}
		}
		else
		{
			UE_LOG(LogTemp, Log, TEXT("Flora on %s at strangeness %.2f: %s"), *Planet->GetDisplayName(), Planet->FloraProfile.Strangeness, *SlonkFlora::Describe(Planet->FloraProfile));
			for (int32 Slot = 0; Slot < SlonkFlora::MaxSpecies; ++Slot)
			{
				if (Planet->FloraProfile.Species[Slot].bLive) { UE_LOG(LogTemp, Log, TEXT("  %s"), *SlonkFlora::DescribeSpecies(Planet->FloraProfile, Slot)); }
			}
			TArray<FString> Lines;
			Planet->Terrain->DescribeFlora(Lines);
			for (const FString& L : Lines) { UE_LOG(LogTemp, Log, TEXT("  %s"), *L); }
		}
	}
	else if (Op == TEXT("spawnplanet"))
	{
		// spawnplanet <archetype> [radius km] [hazy] [strange <0..1>] [seed <n>] [locked] [day <hours>] [star <m|k|g|f|a>]
		// [geology <crystals|polygons|terraces|spires|glass>] [landmarks <arch|monolith|greatring|reef|mound|shell|skyrock|all>] [kind <rocky|icy|lava>]: a planet of that archetype four
		// radii ahead, for looking at worlds the system did not roll. "hazy" re-rolls a moon's seed until it comes out with
		// the orange haze; "strange" gives it a genome that far from Earth's (FWorldGenome), "seed" another roll of it;
		// "locked" holds it to the nearest star by the tides (at least half strange, so it has a genome to lock), its
		// climate laid about that star's bearing; "geology" gives it that geology of its own whatever it rolled (at least
		// half strange likewise); "landmarks" stands that kind of landmark on it (or every kind) whatever it rolled, and
		// may be given more than once; "kind" makes a moon a rocky, an icy or a lava one.
		const FString Kind = ArgStr(1);
		int32 MoonKind = INDEX_NONE;
		float Strange = 0.f; int32 SeedPick = 0;
		// "day <hours>": the length of its day whatever it rolls (negative turns it the other way), which sets how its
		// air goes round: one cell on a slow spinner, three on an Earth's day, a giant's jets.
		float DayHours = 0.f;
		// "storms <thunder|dust|ion|ash|none>": its storms of that kind whatever it rolls.
		uint8 StormPick = 0;
		bool bLocked = false;
		uint8 Geology = 0;
		uint8 Marks = 0;
		// "star <m|k|g|f|a>": the light its plants grow under (FloraTypes.h), which sets their pigment on a strange world;
		// without it the nearest star's, by its colour.
		EStarLight Light = EStarLight::Yellow;
		bool bLightGiven = false;
		for (int32 i = 2; i < Args.Num(); ++i)
		{
			if (ArgStr(i) == TEXT("star")) { bLightGiven = SlonkFloraCommands::LightNamed(ArgStr(i + 1), Light); }
			if (ArgStr(i) == TEXT("strange")) { Strange = FMath::Clamp(Arg(i + 1, 0.f), 0.f, 1.f); }
			if (ArgStr(i) == TEXT("seed")) { SeedPick = (int32)Arg(i + 1, 0.f); }
			if (ArgStr(i) == TEXT("locked")) { bLocked = true; }
			if (ArgStr(i) == TEXT("day")) { DayHours = Arg(i + 1, 0.f); }
			if (ArgStr(i) == TEXT("kind"))
			{
				MoonKind = ArgStr(i + 1) == TEXT("rocky") ? (int32)EMoonKind::Rocky : ArgStr(i + 1) == TEXT("icy") ? (int32)EMoonKind::Icy : ArgStr(i + 1) == TEXT("lava") ? (int32)EMoonKind::Lava : INDEX_NONE;
				if (MoonKind == INDEX_NONE) { UE_LOG(LogTemp, Warning, TEXT("spawnplanet: no kind of moon called %s (rocky, icy, lava)"), *ArgStr(i + 1)); }
			}
			if (ArgStr(i) == TEXT("storms"))
			{
				EStormKind K = EStormKind::None;
				if (SlonkWeather::StormNamed(ArgStr(i + 1), K)) { StormPick = (uint8)K + 1; }
				else { UE_LOG(LogTemp, Warning, TEXT("spawnplanet: no storms called %s (thunder, dust, ion, ash, none)"), *ArgStr(i + 1)); }
			}
			if (ArgStr(i) == TEXT("landmarks"))
			{
				const ELandmark One = SlonkLandmarks::KindNamed(ArgStr(i + 1));
				if (ArgStr(i + 1) == TEXT("all")) { Marks = (uint8)((1 << SlonkLandmarks::NumKinds) - 1); }
				else if (One != ELandmark::Count) { Marks |= (uint8)(1 << (int32)One); }
				else { UE_LOG(LogTemp, Warning, TEXT("spawnplanet: no landmark named %s (arch, monolith, greatring, reef, mound, shell, skyrock, all)"), *ArgStr(i + 1)); }
			}
			if (ArgStr(i) == TEXT("geology"))
			{
				for (uint8 G = 1; G < (uint8)EGeology::Count; ++G)
				{
					// By its name's first word: "crystal fields" is crystals (or crystal), "polygon pans" polygons.
					FString First, Rest;
					FString(SlonkGenome::GeologyName(G)).Split(TEXT(" "), &First, &Rest);
					if (ArgStr(i + 1).StartsWith(First.Left(5))) { Geology = G; }
				}
				if (Geology == 0) { UE_LOG(LogTemp, Warning, TEXT("spawnplanet: no geology named %s (crystals, polygons, terraces, spires, glass)"), *ArgStr(i + 1)); }
			}
		}
		static const TMap<FString, TPair<EPlanetArchetype, float>> Kinds = {
			{ TEXT("terrestrial"), { EPlanetArchetype::Terrestrial, 6371.f } }, { TEXT("ocean"), { EPlanetArchetype::Ocean, 6800.f } },
			{ TEXT("desert"), { EPlanetArchetype::Desert, 5900.f } }, { TEXT("ice"), { EPlanetArchetype::Ice, 5000.f } },
			{ TEXT("lava"), { EPlanetArchetype::Lava, 7000.f } }, { TEXT("gasgiant"), { EPlanetArchetype::GasGiant, 60000.f } },
			{ TEXT("moon"), { EPlanetArchetype::Moon, 2575.f } }, { TEXT("venus"), { EPlanetArchetype::Venus, 6052.f } },
			{ TEXT("mars"), { EPlanetArchetype::Mars, 3390.f } }, { TEXT("icegiant"), { EPlanetArchetype::IceGiant, 25000.f } } };
		if (const TPair<EPlanetArchetype, float>* K = Kinds.Find(Kind))
		{
			if (bLocked && !SlonkGenome::HasClimate(K->Key))
			{
				UE_LOG(LogTemp, Warning, TEXT("spawnplanet: a %s world has no climate to lock (temperate, ocean, desert and ice worlds do); it spins"), *Kind);
				bLocked = false;
			}
			if (bLocked || Geology != 0) { Strange = FMath::Max(Strange, 0.5f); }
			const float RadiusKm = Arg(2, 0.f) > 0.f ? Arg(2, 0.f) : K->Value;
			const bool bHazy = ArgStr(3) == TEXT("hazy");
			// Four radii ahead, stepped sideways until it is clear of every other body by three radii (three
			// worlds spawned in a row otherwise sat inside each other and shared one sky).
			FVector Loc = GetActorLocation() + GetActorForwardVector() * (RadiusKm * 1.0e5 * 4.0);
			for (int32 Side = 0; Side < 20; ++Side)
			{
				bool bClear = true;
				for (TActorIterator<APlanetBody> It(GetWorld()); It; ++It)
				{
					if (FVector::Dist(It->GetActorLocation(), Loc) < (It->GetRadiusCm() + RadiusKm * 1.0e5) * 3.0) { bClear = false; break; }
				}
				if (bClear) { break; }
				Loc += GetActorRightVector() * (RadiusKm * 1.0e5 * 8.0);
			}
			// The bearing of the nearest star, as the world will find it for its light (APlanetBody::UpdateStarDirection):
			// the climate of a locked world is laid about it. None, or nothing asked for, leaves it zero.
			FVector Bearing = FVector::ZeroVector;
			if (bLocked)
			{
				double BestD = TNumericLimits<double>::Max();
				for (TActorIterator<AActor> It(GetWorld()); It; ++It)
				{
					if (!It->ActorHasTag(APlanetBody::StarTag)) { continue; }
					const double D = FVector::DistSquared(It->GetActorLocation(), Loc);
					if (D < BestD) { BestD = D; Bearing = (It->GetActorLocation() - Loc).GetSafeNormal(); }
				}
				if (Bearing.IsNearlyZero()) { UE_LOG(LogTemp, Warning, TEXT("spawnplanet: no star to lock the world to; it spins")); }
			}
			for (int32 Attempt = 0; Attempt < 40; ++Attempt)
			{
				FActorSpawnParameters SP; SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
				APlanetBody* P = GetWorld()->SpawnActorDeferred<APlanetBody>(APlanetBody::StaticClass(), FTransform(Loc), nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
				if (!P) { break; }
				P->Archetype = K->Key; P->RadiusKm = RadiusKm; P->Strangeness = Strange;
				P->StarBearing = Bearing; P->bForceTidalLock = bLocked;
				P->ForcedGeology = Geology;
				P->ForcedLandmarks = Marks;
				P->ForcedDayHours = DayHours;
				P->ForcedStorms = StormPick;
				if (MoonKind != INDEX_NONE) { P->bForceMoonKind = true; P->ForcedMoonKind = (EMoonKind)MoonKind; }
				if (!bLightGiven)
				{
					double NearestD = TNumericLimits<double>::Max();
					for (TActorIterator<AStarBody> It(GetWorld()); It; ++It)
					{
						const double D = FVector::DistSquared(It->GetActorLocation(), Loc);
						if (D < NearestD) { NearestD = D; Light = SlonkFlora::StarLightOf(It->StarColor); }
					}
				}
				P->StarLight = Light;
				P->SeedLocation = Loc + FVector((Attempt + SeedPick) * 1.0e9, 0.0, 0.0); P->bSeedLocationSet = true;
				P->FinishSpawning(FTransform(Loc));
				if (!bHazy || P->bHazyMoon)
				{
					// A geology asked for that the world did not take: its genome does not apply (no air, a moon, a giant)
					// or its crust is already cracked into lineae.
					if (Geology != 0 && P->MakeTerrainParams().Geology == EGeology::None)
					{
						UE_LOG(LogTemp, Warning, TEXT("spawnplanet: this %s world takes no geology of its own (only a world with air whose crust is not lineae does)"), *Kind);
					}
					UE_LOG(LogTemp, Log, TEXT("spawnplanet: %s %.0f km at %s (hazy %d, attempt %d; %s; %s; %s)"), *Kind, RadiusKm, *Loc.ToString(), P->bHazyMoon ? 1 : 0, Attempt, *SlonkGenome::Describe(P->Genome),
						*SlonkFlora::Describe(P->FloraProfile), *SlonkLandmarks::Describe(P->LandmarkProfile));
					// The new world is the nav target, so "jump" goes to it straight away; its day, its air.
					if (AStarshipHUD* NavHUD = PlayerHUD()) { NavHUD->SetNavTargetActor(P); }
					UE_LOG(LogTemp, Log, TEXT("spawnplanet: %s, a %.1f-hour day; circulation: %s; storms: %s %.2f"), *P->GetDisplayName(),
						FMath::IsNearlyZero(P->SpinDegPerSec) ? 0.f : 360.f / FMath::Abs(P->SpinDegPerSec) / 3600.f, *SlonkWeather::Describe(P->GetCirculation()),
						SlonkWeather::StormName(P->GetStormKind()), P->GetStormAmount());
					UE_LOG(LogTemp, Log, TEXT("spawnplanet: who lives on %s: %s%s"), *P->GetDisplayName(), *P->GetPeople().Describe(),
						P->GetPeople().Species.IsEmpty() ? TEXT("") : *FString::Printf(TEXT(" (the %s)"), *P->GetPeople().Species));
					UE_LOG(LogTemp, Log, TEXT("spawnplanet: %s's auroras: %s"), *P->GetDisplayName(), *SlonkAurora::Describe(P->GetAurora(), UGameClockSubsystem::Get(this) ? UGameClockSubsystem::Get(this)->GetSeconds() : 0.0));
					break;
				}
				P->Destroy();
			}
		}
	}
	else if (Op == TEXT("autopilot"))
	{
		// autopilot warp [standoff km] [seconds] | autopilot impulse [standoff km] [seconds] | autopilot off
		const FString Mode = ArgStr(1);
		if (Mode == TEXT("warp")) { SetAutopilot(1, Arg(2, 200000.f), Arg(3, 1.f)); }
		else if (Mode == TEXT("impulse")) { SetAutopilot(2, Arg(2, 5.f), Arg(3, 0.5f)); }
		else if (Mode == TEXT("off")) { SetAutopilot(0, 0.0, 0.f); }
		else { ToggleAutopilot(); }
	}
	else if (Op == TEXT("cruise") && Movement)
	{
		// cruise <seconds> [level] <x> <y> <z> [<x> <y> <z> ...]: for filmed runs, fly through those points in order, each in
		// radii of the nav target from its middle: x toward its star along the plane of its equator (and its rings), z along
		// its pole. As fast as there is room, nose along the way; level ends it upright over the target. waitglide waits for it.
		AStarshipHUD* H = PlayerHUD();
		FNavObject To;
		TArray<double> N;
		bool bLevel = false;
		for (int32 i = 2; i < Args.Num(); ++i) { if (ArgStr(i) == TEXT("level")) { bLevel = true; } else { N.Add(FCString::Atod(*Args[i])); } }
		if (!H || !H->GetNavTargetInfo(To) || !To.Actor || To.RadiusCm <= 0.0) { UE_LOG(LogTemp, Warning, TEXT("cruise: no nav target with a size to go by")); }
		else if (N.Num() < 3 || N.Num() % 3 != 0) { UE_LOG(LogTemp, Warning, TEXT("cruise <seconds> [level] <x> <y> <z> ...: three numbers a point")); }
		else
		{
			TArray<UStarshipMovementComponent::FCruiseMark> Marks;
			const FVector Middle = To.Actor->GetActorLocation();
			for (TActorIterator<APlanetBody> It(GetWorld()); It; ++It)
			{
				UStarshipMovementComponent::FCruiseMark& M = Marks.AddDefaulted_GetRef();
				M.At = It->GetActorLocation() - Middle; M.RadiusCm = It->GetRadiusCm(); M.Name = It->GetDisplayName();
				if (It->Style.bRings && It->Body)
				{
					M.Pole = It->Body->GetComponentQuat().GetUpVector();
					M.RingInnerCm = It->Style.RingInner * M.RadiusCm; M.RingOuterCm = It->Style.RingOuter * M.RadiusCm;
				}
			}
			const AStarBody* Star = nullptr; double BestD = TNumericLimits<double>::Max();
			for (TActorIterator<AStarBody> It(GetWorld()); It; ++It)
			{
				UStarshipMovementComponent::FCruiseMark& M = Marks.AddDefaulted_GetRef();
				M.At = It->GetActorLocation() - Middle; M.RadiusCm = It->GetRadiusCm(); M.Name = TEXT("a star");
				if (*It != To.Actor && M.At.Size() < BestD) { BestD = M.At.Size(); Star = *It; }
			}
			for (TActorIterator<ANebula> It(GetWorld()); It; ++It)
			{
				UStarshipMovementComponent::FCruiseMark& M = Marks.AddDefaulted_GetRef();
				M.At = It->GetActorLocation() - Middle; M.RadiusCm = It->RadiusKm * 1.0e5; M.bCloud = true; M.Name = It->NebulaName;
			}
			// (Anything else steered for, a station or a ship: it is slowed for and not flown through as well.)
			if (!To.Actor->IsA<APlanetBody>() && !To.Actor->IsA<AStarBody>() && !To.Actor->IsA<ANebula>())
			{
				UStarshipMovementComponent::FCruiseMark& M = Marks.AddDefaulted_GetRef();
				M.RadiusCm = To.RadiusCm; M.Name = To.Label;
			}
			const APlanetBody* World = Cast<APlanetBody>(To.Actor);
			const FVector Pole = World && World->Body ? World->Body->GetComponentQuat().GetUpVector() : FVector::UpVector;
			FVector Sunward = Star ? (Star->GetActorLocation() - Middle).GetSafeNormal() : FVector::ForwardVector;
			Sunward = (Sunward - Pole * FVector::DotProduct(Sunward, Pole)).GetSafeNormal();
			if (Sunward.IsNearlyZero()) { Sunward = FVector::CrossProduct(Pole, FMath::Abs(Pole.X) < 0.9 ? FVector::ForwardVector : FVector::RightVector).GetSafeNormal(); }
			const FVector Side = FVector::CrossProduct(Pole, Sunward);
			TArray<FVector> Points;
			for (int32 i = 0; i + 2 < N.Num(); i += 3) { Points.Add((Sunward * N[i] + Side * N[i + 1] + Pole * N[i + 2]) * To.RadiusCm); }
			const FVector Here = (GetActorLocation() - Middle) / To.RadiusCm;
			UE_LOG(LogTemp, Log, TEXT("cruise about %s (radius %.0f km) from %.3f %.3f %.3f"), *To.Label, To.RadiusCm / 1.0e5, FVector::DotProduct(Here, Sunward), FVector::DotProduct(Here, Side), FVector::DotProduct(Here, Pole));
			if (Movement->StartCruise(To.Actor, Points, Marks, Arg(1, 20.f), bLevel))
			{
				SetAutopilot(0, 0.0, 0.f);
				if (WarpDrive && WarpDrive->IsWarpEngaged()) { WarpDrive->DisengageWarp(); }
			}
		}
	}
	else if (Op == TEXT("hover") && Movement)
	{
		// hover <metres> [canyon] follows the ground at that height, steering along the canyon if asked; hover off releases.
		if (ArgStr(1) == TEXT("off")) { Movement->ClearTerrainFollow(); }
		else { Movement->SetTerrainFollow(Arg(1, 300.f) * 100.f); Movement->SetCanyonFollow(ArgStr(2) == TEXT("canyon")); }
	}
	else if (Op == TEXT("people"))
	{
		// people <none|stone|iron|industrial|modern|starfaring> [organic] [cliff] [stacked|hanging|buried] [hex|rings]
		// [small|big] [gone]: who lives (or, gone, lived, their cities burned to glass) on the nearest world from
		// now on (their lights and colours, their towns rebuilt round the view), to look at each kind; with no age,
		// say who lives there.
		APlanetBody* Planet = Movement ? Cast<APlanetBody>(Movement->GroundBody.Get()) : nullptr;
		if (!Planet)
		{
			double BestD = TNumericLimits<double>::Max();
			for (TActorIterator<APlanetBody> It(GetWorld()); It; ++It)
			{
				const double D = FVector::Dist(It->GetActorLocation(), GetActorLocation());
				if (It->HasTerrain() && D < BestD) { BestD = D; Planet = *It; }
			}
		}
		if (Planet)
		{
			static const TMap<FString, ETechAge> Ages = { { TEXT("stone"), ETechAge::Stone }, { TEXT("iron"), ETechAge::Iron }, { TEXT("industrial"), ETechAge::Industrial },
				{ TEXT("modern"), ETechAge::Modern }, { TEXT("starfaring"), ETechAge::Starfaring } };
			const FString Age = ArgStr(1).ToLower();
			bool bOrganic = false, bCliff = false;
			for (int32 i = 2; i < Args.Num(); ++i) { const FString W = ArgStr(i).ToLower(); bOrganic |= W == TEXT("organic"); bCliff |= W == TEXT("cliff"); }
			if (Age == TEXT("none")) { Planet->SetPeople(FCivilization()); }
			else if (const ETechAge* A = Ages.Find(Age))
			{
				FCivilization Who = SlonkCivs::Make(*A, bOrganic ? 0.9f : 0.f, bCliff ? 0.9f : 0.1f, Planet->ResolvedArchetype == EPlanetArchetype::Desert, GetTypeHash(Planet->GetDisplayName()));
				for (int32 i = 2; i < Args.Num(); ++i) { SlonkCivs::ParseStyle(ArgStr(i), Who); }
				// (Of a people who lay out cities and could burn one: a modern or a starfaring one, as SlonkCivs::Perish has them.)
				for (int32 i = 2; i < Args.Num(); ++i) { if (ArgStr(i).ToLower() == TEXT("gone") && Who.StreetGrid > 0.f && Who.Age >= ETechAge::Modern) { SlonkCivs::Glass(Who, 2400); } }
				Planet->SetPeople(Who);
			}
			UE_LOG(LogTemp, Log, TEXT("People on %s: %s"), *Planet->GetDisplayName(), *Planet->GetPeople().Describe());
		}
	}
	else if (Op == TEXT("perf"))
	{
		// perf begin <phase> | perf end | perf report [file] | perf reset: the benchmark flights' phases (SlonkPerf.h). A
		// phase keeps each frame's times and the terrain's samples and logs their spread at its end; the report writes
		// every closed phase as JSON (to Saved/Profiling/SlonkPerf/report.json unless a file is given).
		if (ArgStr(1) == TEXT("begin") && Args.IsValidIndex(2)) { SlonkPerf::BeginPhase(Args[2]); }
		else if (ArgStr(1) == TEXT("end")) { SlonkPerf::EndPhase(); }
		else if (ArgStr(1) == TEXT("report"))
		{
			SlonkPerf::EndPhase();
			// (The file is the rest of the command, spaces and all: a path the words were split on would be cut short.)
			const FString Line = Cmd.TrimStartAndEnd();
			const int32 At = Line.Find(TEXT("report"));
			const FString File = At >= 0 ? Line.Mid(At + 6).TrimStartAndEnd().TrimQuotes() : FString();
			SlonkPerf::WriteReport(!File.IsEmpty() ? File : FPaths::ProjectSavedDir() / TEXT("Profiling/SlonkPerf/report.json"));
		}
		else if (ArgStr(1) == TEXT("reset")) { SlonkPerf::Reset(); }
		else { UE_LOG(LogTemp, Warning, TEXT("perf begin <phase> | perf end | perf report [file] | perf reset")); }
	}
	else if (Op == TEXT("face"))
	{
		// face <ra hours> <dec degrees> | face centre|anticentre|pole: dev, turn the ship (at rest) to that point of the sky:
		// the galaxy's centre (Sagittarius), the opposite way, or its north pole.
		FVector Dir = AStarSystem::DirectionFromSky(Arg(1, 0.f), Arg(2, 0.f));
		if (ArgStr(1) == TEXT("centre") || ArgStr(1) == TEXT("center")) { Dir = FVector(-0.054878, -0.873438, -0.48387); }
		else if (ArgStr(1) == TEXT("anticentre") || ArgStr(1) == TEXT("anticenter")) { Dir = -FVector(-0.054878, -0.873438, -0.48387); }
		else if (ArgStr(1) == TEXT("pole")) { Dir = FVector(-0.86766, -0.19807, 0.45598); }
		if (Movement) { Movement->SetThrottle(0.0); Movement->Velocity = FVector::ZeroVector; Movement->AngularVelocity = FRotator::ZeroRotator; }
		SetActorRotation(Dir.GetSafeNormal().ToOrientationQuat(), ETeleportType::TeleportPhysics);
		UE_LOG(LogTemp, Log, TEXT("Face: %.4f %.4f %.4f"), Dir.X, Dir.Y, Dir.Z);
	}
	else if (Op == TEXT("wormhole"))
	{
		// wormhole spawn [throat km] [2a] [W] [ahead, throat radii] [to <star> | ly <x> <y> <z>]: dev, a pair of mouths (only
		// one pair at a time): A that many throat radii ahead of the ship (25), B 2 AU off the star named, on its side toward
		// A, or that many light-years off along the world's axes, else by the nearest star but this system's own; the throat
		// 50 km in radius, Interstellar's shape (a cylinder 0.01 throat radii long, lensing width 0.05) unless given.
		// wormhole remove | info | sky test|real (the lab's test skies, for comparing a frame with Lab.Wormhole.Pose) |
		// goto <throat radii> [degrees] [yaw] (park that far from A on the side away from B, that far off the line, facing it, or turned yaw degrees off it so the ship is not in front of it) |
		// fly <km/s> [b] [deg] [radii] [from b] (through it: coasting from out of reach, aimed b throat radii past A's centre) |
		// transit (where a ship going through is, its speed and the tides it feels) |
		// pose [file] (the camera's view of A for the lab, to Saved/WormholeLab/pose.txt).
		const FString Sub = ArgStr(1);
		AWormholeMouth* MouthA = nullptr;
		TArray<AWormholeMouth*> Mouths;
		for (TActorIterator<AWormholeMouth> It(GetWorld()); It; ++It) { Mouths.Add(*It); if (It->bIsA) { MouthA = *It; } }
		if (Sub == TEXT("spawn"))
		{
			AWormholeMouth::RemoveAll(GetWorld());
			// (The destination first: the shape's numbers are those before it, each left at its default when not given.)
			int32 LyAt = INDEX_NONE, ToAt = INDEX_NONE;
			for (int32 i = 2; i < Args.Num(); ++i) { if (ArgStr(i) == TEXT("ly") && LyAt == INDEX_NONE) { LyAt = i; } if (ArgStr(i) == TEXT("to") && ToAt == INDEX_NONE) { ToAt = i; } }
			const int32 ShapeEnd = FMath::Min(LyAt == INDEX_NONE ? Args.Num() : LyAt, ToAt == INDEX_NONE ? Args.Num() : ToAt);
			auto ShapeArg = [&](int32 i, float Default) { return i < ShapeEnd ? Arg(i, Default) : Default; };
			const double RhoCm = FMath::Max(ShapeArg(2, 50.f), 0.01f) * 1.0e5;
			const FWormholeMetric Shape = FWormholeMetric::Dneg(FMath::Max(ShapeArg(3, 0.01f), 0.f), FMath::Max(ShapeArg(4, 0.05f), 1.0e-4f));
			const FVector AWorld = GetActorLocation() + GetActorForwardVector() * RhoCm * ShapeArg(5, 25.f);
			FVector BWorld = FVector::ZeroVector;
			bool bPlaced = false;
			constexpr double AuCm = 1.495978707e13, LyCm = 9.4607e17;
			if (LyAt != INDEX_NONE)
			{
				BWorld = AWorld + FVector(Arg(LyAt + 1, 0.f), Arg(LyAt + 2, 0.f), Arg(LyAt + 3, 10.f)) * LyCm;
				bPlaced = true;
			}
			else
			{
				// The star named, or the nearest but the nearest (this system's own).
				AStarBody* Target = nullptr;
				TArray<TPair<double, AStarBody*>> ByDist;
				for (TActorIterator<AStarBody> It(GetWorld()); It; ++It)
				{
					if (ToAt != INDEX_NONE && Args.IsValidIndex(ToAt + 1))
					{
						// (The name runs to "planet", or to the end.)
						TArray<FString> Name;
						for (int32 i = ToAt + 1; i < Args.Num() && ArgStr(i) != TEXT("planet"); ++i) { Name.Add(Args[i]); }
						if (It->StarName.Equals(FString::Join(Name, TEXT(" ")), ESearchCase::IgnoreCase)) { Target = *It; }
					}
					ByDist.Add({ FVector::Dist(It->GetActorLocation(), AWorld), *It });
				}
				ByDist.Sort([](const TPair<double, AStarBody*>& X, const TPair<double, AStarBody*>& Y) { return X.Key < Y.Key; });
				if (!Target && ByDist.Num() > 1) { Target = ByDist[1].Value; }
				if (Target)
				{
					BWorld = Target->GetActorLocation() + (AWorld - Target->GetActorLocation()).GetSafeNormal() * 2.0 * AuCm;
					bPlaced = true;
					// (... planet <i> [radii]: by the star's i-th world instead, that many of its radii off it on its side
					// toward A, so the world is seen through the mouth.)
					int32 PlanetAt = INDEX_NONE;
					for (int32 i = 2; i < Args.Num(); ++i) { if (ArgStr(i) == TEXT("planet")) { PlanetAt = i; } }
					if (PlanetAt != INDEX_NONE)
					{
						for (TActorIterator<AStarSystem> It(GetWorld()); It; ++It)
						{
							// (The system the star is one of: its own, or a companion's, however far from its primary.)
							if (It->Star != Target && It->Companion != Target && FVector::Dist(It->GetStarLocation(), Target->GetActorLocation()) > 1.0e12) { continue; }
							const int32 Index = FMath::Clamp((int32)Arg(PlanetAt + 1, 0.f), 0, FMath::Max(It->Planets.Num() - 1, 0));
							if (It->Planets.IsValidIndex(Index) && It->Planets[Index])
							{
								const APlanetBody* World = It->Planets[Index];
								BWorld = World->GetActorLocation() + (AWorld - World->GetActorLocation()).GetSafeNormal() * World->GetRadiusCm() * FMath::Max(Arg(PlanetAt + 2, 3.f), 1.2f);
								UE_LOG(LogTemp, Log, TEXT("Wormhole: the far mouth by %s, %.1f of its radii off it"), *World->GetDisplayName(), FMath::Max(Arg(PlanetAt + 2, 3.f), 1.2f));
							}
							break;
						}
					}
					UE_LOG(LogTemp, Log, TEXT("Wormhole: the far mouth by %s, %.2f ly off"), *Target->StarName, FVector::Dist(BWorld, AWorld) / LyCm);
				}
			}
			if (!bPlaced) { BWorld = AWorld + FVector(0.0, 0.0, 10.0 * LyCm); }
			AWormholeMouth* A = nullptr;
			AWormholeMouth* B = nullptr;
			AWormholeMouth::SpawnPair(GetWorld(), AWorld, BWorld, RhoCm, Shape, A, B);
		}
		else if (Sub == TEXT("remove"))
		{
			UE_LOG(LogTemp, Log, TEXT("Wormhole: %d mouths removed"), AWormholeMouth::RemoveAll(GetWorld()));
		}
		else if (Sub == TEXT("info"))
		{
			for (const AWormholeMouth* M : Mouths)
			{
				UE_LOG(LogTemp, Log, TEXT("%s"), *M->Describe());
				// The far side's nearest bright things: how far off the line straight through the mouth each lies in the far sky,
				// its disc and glow (angular radii) and their light.
				const FVector Through = M->ToTwin(-M->GetRelCam().GetSafeNormal());
				const TArray<FDistantLook>& Looks = M->GetFarLooks();
				for (int32 i = 0; i < FMath::Min(Looks.Num(), 6); ++i)
				{
					const FDistantLook& L = Looks[Looks.Num() - 1 - i];
					UE_LOG(LogTemp, Log, TEXT("  far %d: %.2f deg off the line through, disc %.3f deg (light %.3g), glow %.2f deg (light %.3g)"), i,
						FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(L.Dir, Through), -1.0, 1.0))),
						FMath::RadiansToDegrees(FMath::Atan(L.DiscFraction * L.Width * 0.5 / 4.0e11)), L.DiscIntensity * L.DiscFill,
						FMath::RadiansToDegrees(FMath::Atan(L.Width * 0.5 / 4.0e11)), L.Intensity);
				}
			}
			if (Mouths.Num() == 0) { UE_LOG(LogTemp, Log, TEXT("Wormhole: none")); }
		}
		else if (Sub == TEXT("sky"))
		{
			for (AWormholeMouth* M : Mouths) { M->bTestSky = ArgStr(2) == TEXT("test"); }
		}
		else if (Sub == TEXT("ride") && MouthA && !MouthA->CanRide())
		{
			UE_LOG(LogTemp, Warning, TEXT("Wormhole ride: no view from inside (M_PP_Wormhole was not found)"));
		}
		else if (Sub == TEXT("ride") && MouthA)
		{
			// wormhole ride <L> | ride <L from> <L to> <seconds> | ride off: the view from inside (stage 3, nothing moves):
			// the camera taken to proper distance L along the wormhole in throat radii (+ on A's side, out past its mouth;
			// 0 the throat's middle; - on B's), looking as it looks, its direction about A kept.
			// (Its word by name: Slonk.Fauna.WatchGoto reads this file for fauna watch's own off.)
			const FString How = ArgStr(2);
			if (How == TEXT("off")) { MouthA->StopRide(); }
			// (ride here: where the camera truly is, outside the mouth: the inside view should then draw what the lens does.)
			else if (How == TEXT("here")) { const double L = MouthA->Shape.LOfR(FMath::Max(MouthA->GetRelCam().Size(), 1.0)); MouthA->StartRide(L, L, 0.0); }
			else if (Args.IsValidIndex(4)) { MouthA->StartRide(Arg(2, 6.f), Arg(3, -6.f), Arg(4, 10.f)); }
			else { MouthA->StartRide(Arg(2, 0.f), Arg(2, 0.f), 0.0); }
			UE_LOG(LogTemp, Log, TEXT("Wormhole ride: %s"), MouthA->IsRiding() ? *FString::Printf(TEXT("from %.3f to %.3f throat radii along it"), Arg(2, 0.f), Args.IsValidIndex(4) ? Arg(3, -6.f) : Arg(2, 0.f)) : TEXT("off"));
		}
		else if (Sub == TEXT("near"))
		{
			// wormhole near cube|sky|both: this side's light bent in from off the screen from the near cube alone (the
			// bodies about the mouth), from the sky alone (the stars, the Milky Way, the bright sprites), or both.
			const int32 Mode = ArgStr(2) == TEXT("cube") ? 1 : ArgStr(2) == TEXT("sky") ? 2 : 0;
			for (AWormholeMouth* M : Mouths) { M->NearDebug = Mode; }
		}
		else if (Sub == TEXT("goto") && MouthA && MouthA->Twin.IsValid() && WarpDrive && WarpDrive->IsWarpEngaged())
		{
			// (Not at warp: the drive would carry the ship on from where it is put.)
			UE_LOG(LogTemp, Warning, TEXT("Wormhole goto: drop out of warp first"));
		}
		else if (Sub == TEXT("goto") && MouthA && MouthA->Twin.IsValid())
		{
			// From the side away from the other mouth, so that looking at this one is looking along the line toward the other,
			// turned that many degrees off the line. (goto ... b: at mouth B, light-years off, looking back along the line.)
			bool bAtB = false;
			for (int32 i = 2; i < Args.Num(); ++i) { bAtB |= ArgStr(i) == TEXT("b"); }
			AWormholeMouth* At = bAtB ? MouthA->Twin.Get() : MouthA;
			// (The world rebased about the mouth first: light-years out, the place by it would lie past the world's bounds,
			// and the offset from it be lost.)
			UFloatingOriginComponent* Origin = ASlonkGameMode::FindFloatingOrigin(GetWorld());
			if (Origin) { Origin->ShiftWorld(-At->GetActorLocation()); }
			const FVector Centre = At->GetActorLocation();
			const FVector F = (At->Twin->GetActorLocation() - Centre).GetSafeNormal();
			const FVector Side = FVector::CrossProduct(F, FMath::Abs(F.Z) < 0.9 ? FVector::ZAxisVector : FVector::XAxisVector).GetSafeNormal();
			const FVector Dir = (-F).RotateAngleAxis(Arg(3, 0.f), Side);
			const FVector Pos = Centre + Dir * At->RhoCm * FMath::Max(Arg(2, 7.0494f), 1.01f);
			// (Parked there: out of an orbit's hold, which would take the ship back to its orbit, and off any ground it stood on.)
			if (Movement && Movement->bOrbitHold) { SetOrbitHold(false); }
			if (Movement && Movement->bLanded) { Movement->TakeOff(); }
			if (Movement) { Movement->SetThrottle(0.0); Movement->Velocity = FVector::ZeroVector; Movement->AngularVelocity = FRotator::ZeroRotator; Movement->ClearTerrainFollow(); }
			// (Turned that many degrees about its own up, off the mouth, however the mouths are set.)
			SetActorLocationAndRotation(Pos, (Centre - Pos).ToOrientationQuat() * FQuat(FVector::ZAxisVector, FMath::DegreesToRadians(Arg(4, 0.f))), false, nullptr, ETeleportType::TeleportPhysics);
			// (And about the ship, as a jump is: the floating origin may have ticked already this frame.)
			if (Origin) { Origin->ShiftWorld(-GetActorLocation()); }
			UE_LOG(LogTemp, Log, TEXT("Wormhole goto: %.3f throat radii from mouth %s, %.1f degrees off the line to the other"), Arg(2, 7.0494f), bAtB ? TEXT("B") : TEXT("A"), Arg(3, 0.f));
		}
		else if (Sub == TEXT("fly") && MouthA && MouthA->Twin.IsValid())
		{
			// wormhole fly <km/s> [b] [degrees] [radii] [from b]: through it (stage 4). The ship set that many throat radii
			// (40, out of reach) from A on the side away from B, that many degrees off the line, its nose on a line past A's
			// centre at b throat radii (0: through the middle), coasting at that speed, the throttle held to it. (from b:
			// from B's side, back through to A.)
			const bool bFromB = Args.Num() >= 2 && ArgStr(Args.Num() - 1) == TEXT("b") && ArgStr(Args.Num() - 2) == TEXT("from");
			// (Its numbers only those before "from b", each left at its default when not given.)
			const int32 FlyEnd = bFromB ? Args.Num() - 2 : Args.Num();
			auto FlyArg = [&](int32 i, float Default) { return i < FlyEnd ? Arg(i, Default) : Default; };
			const double SpeedCm = FMath::Max(FlyArg(2, 10.f), 0.001f) * 1.0e5;
			const AWormholeMouth* At = bFromB ? MouthA->Twin.Get() : MouthA;
			// (The world rebased about the mouth first: from B, light-years out, the place by it would lie past the world's
			// bounds, and the offset from it be lost.)
			UFloatingOriginComponent* FlyOrigin = ASlonkGameMode::FindFloatingOrigin(GetWorld());
			if (FlyOrigin) { FlyOrigin->ShiftWorld(-At->GetActorLocation()); }
			const FVector Centre = At->GetActorLocation();
			const FVector F = (At->Twin->GetActorLocation() - Centre).GetSafeNormal();
			const FVector Side = FVector::CrossProduct(F, FMath::Abs(F.Z) < 0.9 ? FVector::ZAxisVector : FVector::XAxisVector).GetSafeNormal();
			const FVector Dir = (-F).RotateAngleAxis(FlyArg(4, 0.f), Side);
			const FVector Pos = Centre + Dir * MouthA->RhoCm * FMath::Max(FlyArg(5, 40.f), 1.5f);
			const FVector Off = (Side - FVector::DotProduct(Side, Dir) * Dir).GetSafeNormal();
			const FVector Nose = (Centre + Off * MouthA->RhoCm * FlyArg(3, 0.f) - Pos).GetSafeNormal();
			if (WarpDrive && WarpDrive->IsWarpEngaged()) { WarpDrive->AbortWarp(); }
			AutopilotState = 0; bAutopilotWasAtWarp = false;
			// (Out of an orbit's hold, which would take the ship back to its orbit, and off any ground it stood on, which a slow
			// fly would not lift it from.)
			if (Movement && Movement->bOrbitHold) { SetOrbitHold(false); }
			if (Movement && Movement->bLanded) { Movement->TakeOff(); }
			if (Movement)
			{
				Movement->SetWarp(false, 0.0);
				Movement->ClearTerrainFollow();
				Movement->AngularVelocity = FRotator::ZeroRotator;
				Movement->SetThrottle(FMath::Pow(SpeedCm / Movement->FullImpulseSpeed, 1.0 / FMath::Max((double)Movement->ThrottleExponent, 0.1)));
			}
			SetActorLocationAndRotation(Pos, Nose.ToOrientationQuat(), false, nullptr, ETeleportType::TeleportPhysics);
			// (And about the ship, at once.)
			if (FlyOrigin) { FlyOrigin->ShiftWorld(-GetActorLocation()); }
			if (Movement) { Movement->Velocity = Nose * SpeedCm; }
			FreeLookAngles = FVector2D::ZeroVector;
			UE_LOG(LogTemp, Log, TEXT("Wormhole fly: %.3f km/s from %.1f throat radii off %s, %.1f degrees off the line, aimed %.3f throat radii past its centre"), SpeedCm / 1.0e5, FMath::Max(FlyArg(5, 40.f), 1.5f), bFromB ? TEXT("B") : TEXT("A"), FlyArg(4, 0.f), FlyArg(3, 0.f));
		}
		else if (Sub == TEXT("transit") && MouthA)
		{
			UE_LOG(LogTemp, Log, TEXT("%s"), *MouthA->DescribeTransit());
		}
		else if (Sub == TEXT("pose") && MouthA)
		{
			const FString Path = Args.IsValidIndex(2) ? Args[2] : FPaths::ProjectSavedDir() / TEXT("WormholeLab/pose.txt");
			UE_LOG(LogTemp, Log, TEXT("Wormhole pose %s %s (the camera at %.4f throat radii)"), MouthA->ExportPose(Path) ? TEXT("written to") : TEXT("NOT written to"), *Path, MouthA->GetRelCam().Size());
		}
		else { UE_LOG(LogTemp, Warning, TEXT("wormhole spawn [km] [2a] [W] [ahead] [to <star> | ly x y z] | remove | info | sky test|real | goto <radii> [deg] | ride ... | fly <km/s> [b] [deg] [radii] [from b] | transit | pose [file]")); }
	}
	else if (Op == TEXT("terrain") && ArgStr(1) == TEXT("waterside"))
	{
		// terrain waterside [m]: what grows by the water under the ship and on a ring that many metres (30) about it, logged
		// as the nearest planet's terrain reads it (UPlanetTerrainComponent::LogWaterSide).
		APlanetBody* Planet = nullptr;
		double BestD = TNumericLimits<double>::Max();
		for (TActorIterator<APlanetBody> It(GetWorld()); It; ++It)
		{
			const double D = FVector::Dist(It->GetActorLocation(), GetActorLocation());
			if (It->HasTerrain() && D < BestD) { BestD = D; Planet = *It; }
		}
		if (Planet && Planet->Terrain)
		{
			const FVector Local = Planet->Terrain->GetComponentTransform().InverseTransformPosition(GetActorLocation());
			Planet->Terrain->LogWaterSide(Local.GetSafeNormal(), FMath::Max(Arg(2, 30.f), 1.f) * 100.0);
		}
	}
	else if (Op == TEXT("terrain") && ArgStr(1) == TEXT("ahead"))
	{
		// terrain ahead [m] [step]: the ground from under the ship that many metres (1000) the way she points, a point every
		// step (10), logged as the nearest planet's material is handed it (UPlanetTerrainComponent::LogAhead).
		APlanetBody* Planet = nullptr;
		double BestD = TNumericLimits<double>::Max();
		for (TActorIterator<APlanetBody> It(GetWorld()); It; ++It)
		{
			const double D = FVector::Dist(It->GetActorLocation(), GetActorLocation());
			if (It->HasTerrain() && D < BestD) { BestD = D; Planet = *It; }
		}
		if (Planet && Planet->Terrain)
		{
			const FTransform& Ground = Planet->Terrain->GetComponentTransform();
			const FVector Local = Ground.InverseTransformPosition(GetActorLocation()).GetSafeNormal();
			UE_LOG(LogTemp, Log, TEXT("Terrain ahead on %s from dir:%.6f,%.6f,%.6f"), *Planet->GetDisplayName(), Local.X, Local.Y, Local.Z);
			Planet->Terrain->LogAhead(Local, Ground.InverseTransformVectorNoScale(GetActorForwardVector()), FMath::Max(Arg(2, 1000.f), 1.f) * 100.0, FMath::Max(Arg(3, 10.f), 0.1f) * 100.0);
		}
	}
	else if (Op == TEXT("terrain") && ArgStr(1) == TEXT("steep"))
	{
		// terrain steep [km]: the steepest ground within that many km (2) of the point under the ship, logged as the nearest
		// planet's terrain draws it (UPlanetTerrainComponent::LogSteepest).
		APlanetBody* Planet = nullptr;
		double BestD = TNumericLimits<double>::Max();
		for (TActorIterator<APlanetBody> It(GetWorld()); It; ++It)
		{
			const double D = FVector::Dist(It->GetActorLocation(), GetActorLocation());
			if (It->HasTerrain() && D < BestD) { BestD = D; Planet = *It; }
		}
		if (Planet && Planet->Terrain)
		{
			const FVector Local = Planet->Terrain->GetComponentTransform().InverseTransformPosition(GetActorLocation());
			UE_LOG(LogTemp, Log, TEXT("Terrain steep on %s at dir:%.6f,%.6f,%.6f"), *Planet->GetDisplayName(), Local.GetSafeNormal().X, Local.GetSafeNormal().Y, Local.GetSafeNormal().Z);
			Planet->Terrain->LogSteepest(Local.GetSafeNormal(), FMath::Max(Arg(2, 2.f), 0.1f) * 1.0e5);
		}
	}
	else if (Op == TEXT("terrain") && ArgStr(1) == TEXT("seams"))
	{
		// terrain seams [m]: how far apart the ground's chunks of different levels stand along the edges they share, within that
		// many metres (300) of the point under the ship, logged (UPlanetTerrainComponent::LogSeams).
		APlanetBody* Planet = nullptr;
		double BestD = TNumericLimits<double>::Max();
		for (TActorIterator<APlanetBody> It(GetWorld()); It; ++It)
		{
			const double D = FVector::Dist(It->GetActorLocation(), GetActorLocation());
			if (It->HasTerrain() && D < BestD) { BestD = D; Planet = *It; }
		}
		if (Planet && Planet->Terrain)
		{
			const FVector Local = Planet->Terrain->GetComponentTransform().InverseTransformPosition(GetActorLocation());
			Planet->Terrain->LogSeams(Local.GetSafeNormal(), FMath::Max(Arg(2, 300.f), 1.f) * 100.0);
		}
	}
	else if (Op == TEXT("terrain") && ArgStr(1) == TEXT("hull") && Movement)
	{
		// terrain hull: the ground under each point of the hull's underside, drawn and at full detail (UStarshipMovementComponent::
		// LogHullClearance).
		Movement->LogHullClearance();
	}
	else if (Op == TEXT("terrain") && ArgStr(1) == TEXT("cost"))
	{
		// terrain cost [depths...]: what a structure sample costs under the ship, at each chunk depth given (14 and 16), with
		// parts of the land taken away (UPlanetTerrainComponent::LogSampleCost).
		APlanetBody* Planet = nullptr;
		double BestD = TNumericLimits<double>::Max();
		for (TActorIterator<APlanetBody> It(GetWorld()); It; ++It)
		{
			const double D = FVector::Dist(It->GetActorLocation(), GetActorLocation());
			if (It->HasTerrain() && D < BestD) { BestD = D; Planet = *It; }
		}
		if (Planet && Planet->Terrain)
		{
			const FVector Local = Planet->Terrain->GetComponentTransform().InverseTransformPosition(GetActorLocation()).GetSafeNormal();
			TArray<int32> Depths;
			for (int32 i = 2; i < Args.Num(); ++i) { if (ArgStr(i).IsNumeric()) { Depths.Add(FCString::Atoi(*ArgStr(i))); } }
			if (Depths.Num() == 0) { Depths = { 14, 16 }; }
			UE_LOG(LogTemp, Log, TEXT("Terrain cost on %s at dir:%.6f,%.6f,%.6f"), *Planet->GetDisplayName(), Local.X, Local.Y, Local.Z);
			for (const int32 Dp : Depths) { Planet->Terrain->LogSampleCost(Local, FMath::Clamp(Dp, 4, 20)); }
		}
	}
	else if (Op == TEXT("terrain") && Movement && (ArgStr(1) == TEXT("goto") || ArgStr(1) == TEXT("glide")))
	{
		// terrain goto <canyon|mesa|badlands|mountain|dune|coast|land|stream|lake|lake:<a word of what the scanner calls it>|meeting|fall|delta|estuary|reeds|saltmarsh|mangroves|beach|saltscrub|rainshadow|rainlee|geyser|spring|steam|mud|plume> <altitude m> [heading: across|sun|away|wind|upwind]: park over that feature of
		// the nearest planet, level, nose along the horizon. "across" flies with the sun on the beam. On a world the tides
		// hold, also <substellar|ring|nightcap>: under the star, the temperate ring's sunlit edge, the far side's ice.
		// terrain glide <the same> <seconds>: fly there over that long instead (UStarshipMovementComponent::StartGlide).
		const bool bGlide = ArgStr(1) == TEXT("glide");
		// (The view back to the craft from a camera left standing on the ground, terrain watch's.)
		if (GroundWatch.IsSet())
		{
			GroundWatch.Reset();
			APlayerController* WPC = Cast<APlayerController>(GetController());
			if (!WPC) { WPC = GetWorld()->GetFirstPlayerController(); }
			if (WPC && WPC->GetPawn()) { WPC->SetViewTarget(WPC->GetPawn()); }
		}
		APlanetBody* Planet = Cast<APlanetBody>(Movement->GroundBody.Get());
		if (!Planet)
		{
			double BestD = TNumericLimits<double>::Max();
			for (TActorIterator<APlanetBody> It(GetWorld()); It; ++It)
			{
				const double D = FVector::Dist(It->GetActorLocation(), GetActorLocation());
				if (It->HasTerrain() && D < BestD) { BestD = D; Planet = *It; }
			}
		}
		FVector Dir; double H = 0.0;
		const FVector SunLocal = Planet && Planet->Terrain ? Planet->Terrain->GetComponentTransform().InverseTransformVectorNoScale(Planet->GetStarDirection()) : FVector::ZeroVector;
		// Heading "giant": land on the side of this moon that faces the nearest ringed giant, nose toward it.
		APlanetBody* Giant = nullptr;
		if (Planet && ArgStr(4) == TEXT("giant"))
		{
			double BestG = TNumericLimits<double>::Max();
			for (TActorIterator<APlanetBody> It(GetWorld()); It; ++It)
			{
				if (*It == Planet || !It->Style.bRings) { continue; }
				const double D = FVector::Dist(It->GetActorLocation(), Planet->GetActorLocation());
				if (D < BestG) { BestG = D; Giant = *It; }
			}
		}
		const FVector GiantDirW = Giant && Planet ? (Giant->GetActorLocation() - Planet->GetActorLocation()).GetSafeNormal() : FVector::ZeroVector;
		const FVector NearLocal = Giant && Planet && Planet->Terrain ? Planet->Terrain->GetComponentTransform().InverseTransformVectorNoScale(GiantDirW) : FVector::ZeroVector;
		// Towns (and reed beds) are searched out from where the ship is, not from the giant's bearing.
		const bool bTown = ArgStr(2).ToLower() == TEXT("city") || ArgStr(2).ToLower() == TEXT("town") || ArgStr(2).ToLower() == TEXT("cliffs") || ArgStr(2).ToLower() == TEXT("reeds");
		const FVector ShipLocal = Planet && Planet->Terrain ? Planet->Terrain->GetComponentTransform().InverseTransformPosition(GetActorLocation()).GetSafeNormal() : FVector::ZeroVector;
		// "night": search from the middle of the night side and prefer what is dark, to look at the lights.
		const bool bNight = ArgStr(4) == TEXT("night") || ArgStr(5) == TEXT("night");
		const FVector SearchFrom = bNight ? -SunLocal : (bTown ? ShipLocal : NearLocal);
		// A strange world's landmark (arch, monolith, greatring, reef, mound, shell, skyrock, or "landmark" for the nearest of any kind),
		// searched out from the ship's side of the morning (where the sun stands 35 degrees up, so it is seen in a
		// slanting light; "night" from the middle of the night side): the ship stands off it by three times its size
		// and its own half length ("off <m>" for another distance, "near" for beside it), nose to it, with the sun on the beam, behind
		// ("away") or ahead ("sun"); an arch or a ring is seen through its opening from its sunlit side, and a shell
		// on its sunlit flank, unless a heading is given.
		const ELandmark MarkKind = SlonkLandmarks::KindNamed(ArgStr(2));
		const bool bMark = MarkKind != ELandmark::Count || ArgStr(2) == TEXT("landmark");
		const bool bVent = ArgStr(2) == TEXT("plume") || ArgStr(2) == TEXT("geyser") || ArgStr(2) == TEXT("spring") || ArgStr(2) == TEXT("steam") || ArgStr(2) == TEXT("mud");
		FVector MarkLook = FVector::ZeroVector;
		FVector MarkSide = ShipLocal - SunLocal * FVector::DotProduct(ShipLocal, SunLocal);
		if (MarkSide.IsNearlyZero(1.0e-3)) { MarkSide = FVector::CrossProduct(SunLocal, FMath::Abs(SunLocal.Z) < 0.9 ? FVector::ZAxisVector : FVector::XAxisVector); }
		const FVector MarkFrom = bNight ? -SunLocal : (SunLocal * FMath::Sin(FMath::DegreesToRadians(35.0)) + MarkSide.GetSafeNormal() * FMath::Cos(FMath::DegreesToRadians(35.0))).GetSafeNormal();
		bool bFound = false;
		if (Planet && Planet->Terrain && Planet->HasTerrain())
		{
			SlonkScatter::FLandmarkStand Stand;
			// A kind that stands in the sea is looked for from the nearest coast: on a world that is mostly ocean the
			// shallows may be a thousand kilometres from where the search would begin.
			FVector MarkNear = MarkFrom, CoastDir;
			double CoastH = 0.0;
			if (bMark && MarkKind != ELandmark::Count && SlonkLandmarks::SpecOf(MarkKind).bInSea && Planet->Terrain->FindFeature(TEXT("coast"), MarkFrom, CoastDir, CoastH, bNight ? -SunLocal : SunLocal))
			{
				MarkNear = CoastDir;
			}
			if (!bMark && ArgStr(2).StartsWith(TEXT("dir:")))
			{
				// "dir:x,y,z": that direction itself (planet-local, as another goto logged it), to film one place twice.
				TArray<FString> Parts;
				ArgStr(2).RightChop(4).ParseIntoArray(Parts, TEXT(","));
				if (Parts.Num() == 3)
				{
					Dir = FVector(FCString::Atod(*Parts[0]), FCString::Atod(*Parts[1]), FCString::Atod(*Parts[2])).GetSafeNormal();
					H = SlonkTerrain::OverSeaCm(Planet->Terrain->GetParams(), SlonkTerrain::Sample(Planet->Terrain->GetParams(), Dir, 2000.0).HeightCm);
					bFound = !Dir.IsNearlyZero();
				}
			}
			else if (bVent)
			{
				// A jet of an icy moon's plumes, or a hot spring (SlonkVentCommands::Find): so far off it ("off <m>"), nose to it, the sun on the beam,
				// behind ("away") or ahead ("sun").
				const FPlanetTerrainParams& TP = Planet->Terrain->GetParams();
				FVector At = FVector::ZeroVector;
				FString What;
				double OffCm = SlonkVentCommands::Find(*Planet, ArgStr(2), bNight ? -SunLocal : ShipLocal, At, What);
				bFound = !At.IsNearlyZero();
				if (bFound)
				{
					for (int32 i = 4; i < Args.Num(); ++i) { if (ArgStr(i) == TEXT("off")) { OffCm = Arg(i + 1, 0.f) * 100.0; } }
					const FVector SunFlat = (SunLocal - At * FVector::DotProduct(SunLocal, At)).GetSafeNormal();
					FVector Look = ArgStr(4) == TEXT("sun") ? SunFlat : ArgStr(4) == TEXT("away") ? -SunFlat : FVector::CrossProduct(At, SunFlat);
					if (Look.IsNearlyZero()) { Look = FVector::CrossProduct(At, FMath::Abs(At.Z) < 0.9 ? FVector::ZAxisVector : FVector::XAxisVector).GetSafeNormal(); }
					Dir = (At * Planet->GetRadiusCm() - Look * OffCm).GetSafeNormal();
					H = SlonkTerrain::OverSeaCm(TP, SlonkTerrain::Sample(TP, Dir, 2000.0).HeightCm);
					MarkLook = Look;
					UE_LOG(LogTemp, Log, TEXT("Terrain goto: %s, %.0f m off, at dir:%.7f,%.7f,%.7f"), *What, OffCm / 100.0, At.X, At.Y, At.Z);
				}
			}
			else if (!bMark) { bFound = Planet->Terrain->FindFeature(ArgStr(2), SearchFrom, Dir, H, bNight ? -SunLocal : SunLocal); }
			else if (Planet->Terrain->FindLandmark(MarkKind, MarkNear, Stand))
			{
				FVector Ta, Tb;
				SlonkScatter::LandmarkTangents(Stand.Up, Ta, Tb);
				const FVector SunFlat = (SunLocal - Stand.Up * FVector::DotProduct(SunLocal, Stand.Up)).GetSafeNormal();
				const FVector Through = FVector::CrossProduct(Stand.Up, Ta * FMath::Cos(Stand.Yaw) + Tb * FMath::Sin(Stand.Yaw));
				const FString How = ArgStr(4);
				const bool bHowGiven = How == TEXT("sun") || How == TEXT("away") || How == TEXT("across");
				FVector Look = How == TEXT("sun") ? SunFlat : (How == TEXT("away") ? -SunFlat : FVector::CrossProduct(Stand.Up, SunFlat));
				if (!bHowGiven && (Stand.Kind == ELandmark::Arch || Stand.Kind == ELandmark::Ring || Stand.Kind == ELandmark::Shell)) { Look = FVector::DotProduct(Through, SunFlat) > 0.0 ? -Through : Through; }
				if (Look.IsNearlyZero()) { Look = Ta; }
				double OffCm = 3.0 * Stand.SizeCm + 0.5 * GetShipLengthCm();
				for (int32 i = 4; i < Args.Num(); ++i)
				{
					if (ArgStr(i) == TEXT("off")) { OffCm = Arg(i + 1, 0.f) * 100.0; }
					// "near": beside it, to beam down and look up at it; "at": at its foot, where it is solid to the boots.
					if (ArgStr(i) == TEXT("near")) { OffCm = 1.7 * Stand.SizeCm; }
					if (ArgStr(i) == TEXT("at")) { OffCm = 0.6 * Stand.SizeCm; }
				}
				Dir = (Stand.Up * Planet->GetRadiusCm() - Look * OffCm).GetSafeNormal();
				// Over the ground where the ship stands off, or over the sea.
				H = SlonkTerrain::OverSeaCm(Planet->Terrain->GetParams(), SlonkTerrain::Sample(Planet->Terrain->GetParams(), Dir, 2000.0).HeightCm);
				MarkLook = Look;
				bFound = true;
				UE_LOG(LogTemp, Log, TEXT("Terrain goto: %s, this one %.0f m, %.0f m off, standing on %.1f m%s"), SlonkLandmarks::KindName(Stand.Kind), Stand.SizeCm / 100.0, OffCm / 100.0, Stand.BaseCm / 100.0,
					Stand.LiftCm > 0.0 ? *FString::Printf(TEXT(", hanging %.0f m over it"), Stand.LiftCm / 100.0) : TEXT(""));
			}
		}
		if (bFound)
		{
			// (The land shaped by its water (LandShape.h) stands hundreds of metres from what the searches read, in the ranges: the
			// height it comes to is read off that, made there if it is not yet.)
			if (Planet->Terrain->GetParams().Detail.IsValid() && Planet->Terrain->GetParams().Detail->IsShaped())
			{
				SlonkLand::FWaitForDetailTiles Wait;
				H = SlonkTerrain::SurfaceHeightCm(Planet->Terrain->GetParams(), Dir);
			}
			const FTransform& TT = Planet->Terrain->GetComponentTransform();
			const FVector Up = TT.TransformVectorNoScale(Dir).GetSafeNormal();
			const FVector Pos = TT.TransformPositionNoScale(Dir * (Planet->GetRadiusCm() + H)) + Up * (Arg(3, 1000.f) * 100.f);
			const FVector Sun = Planet->GetStarDirection();
			const FString Heading = ArgStr(4);
			FVector Fwd = Heading == TEXT("sun") ? Sun : (Heading == TEXT("away") ? -Sun : FVector::CrossProduct(Up, Sun));
			if (Giant) { Fwd = (Giant->GetActorLocation() - Pos).GetSafeNormal(); }
			if (bMark || bVent) { Fwd = TT.TransformVectorNoScale(MarkLook).GetSafeNormal(); }
			// "wind" or "upwind": along the wind that brings the land its rain (SlonkLand::RainWindAt), downwind or into it.
			if (Heading == TEXT("wind") || Heading == TEXT("upwind"))
			{
				const FVector Wl = SlonkLand::RainWindAt(Planet->Terrain->GetParams(), Dir) * (Heading == TEXT("upwind") ? -1.0 : 1.0);
				if (!Wl.IsNearlyZero()) { Fwd = TT.TransformVectorNoScale(Wl).GetSafeNormal(); }
			}
			if (Heading == TEXT("sea"))
			{
				// Toward the nearest water: sample sixteen bearings out to 12 km and take the closest wet one.
				const FPlanetTerrainParams& TP = Planet->Terrain->GetParams();
				const FVector E = FVector::CrossProduct(FVector::ZAxisVector, Dir).GetSafeNormal();
				const FVector Nn = FVector::CrossProduct(Dir, E).GetSafeNormal();
				double BestKm = 1e9; FVector BestD = FVector::ZeroVector;
				for (int32 b = 0; b < 16; ++b)
				{
					const double A = b * UE_DOUBLE_PI / 8.0;
					const FVector T2 = E * FMath::Cos(A) + Nn * FMath::Sin(A);
					for (double Km = 0.3; Km < 12.0 && Km < BestKm; Km += 0.3)
					{
						if (SlonkTerrain::SampleStructure(TP, (Dir + T2 * (Km * 1.0e5 / Planet->GetRadiusCm())).GetSafeNormal(), 2.0e5).bWater) { BestKm = Km; BestD = T2; break; }
					}
				}
				if (!BestD.IsNearlyZero()) { Fwd = TT.TransformVectorNoScale(BestD).GetSafeNormal(); }
			}
			if (Heading == TEXT("uphill"))
			{
				// Up the slope: toward a cliff that is in front (the way to look at a town built into one).
				const FPlanetTerrainParams& TP = Planet->Terrain->GetParams();
				const FVector E = FVector::CrossProduct(FVector::ZAxisVector, Dir).GetSafeNormal();
				const FVector Nn = FVector::CrossProduct(Dir, E).GetSafeNormal();
				const double S = 3.0e4 / TP.RadiusCm;
				const double Ge = SlonkTerrain::SampleStructure(TP, (Dir + E * S).GetSafeNormal(), 2.0e4).HeightCm - SlonkTerrain::SampleStructure(TP, (Dir - E * S).GetSafeNormal(), 2.0e4).HeightCm;
				const double Gn = SlonkTerrain::SampleStructure(TP, (Dir + Nn * S).GetSafeNormal(), 2.0e4).HeightCm - SlonkTerrain::SampleStructure(TP, (Dir - Nn * S).GetSafeNormal(), 2.0e4).HeightCm;
				if (Ge != 0.0 || Gn != 0.0) { Fwd = TT.TransformVectorNoScale((E * Ge + Nn * Gn).GetSafeNormal()); }
			}
			if (Heading == TEXT("along"))
			{
				// Along the canyon: of eight headings, the one along which the depth of the cut changes least over
				// 400 m each way (a gradient is useless mid-gorge, where the cut is flat on both sides).
				const FPlanetTerrainParams& TP = Planet->Terrain->GetParams();
				const FVector E = FVector::CrossProduct(FVector::ZAxisVector, Dir).GetSafeNormal();
				const FVector Nn = FVector::CrossProduct(Dir, E).GetSafeNormal();
				const double Step = 4.0e4 / TP.RadiusCm;
				const double Cut0 = SlonkTerrain::Sample(TP, Dir, 1.0e4).CutCm;
				double BestVar = TNumericLimits<double>::Max(), BestA = 0.0;
				auto Try = [&](double A)
				{
					const FVector Hd = E * FMath::Cos(A) + Nn * FMath::Sin(A);
					const double C1 = SlonkTerrain::Sample(TP, (Dir + Hd * Step).GetSafeNormal(), 1.0e4).CutCm;
					const double C2 = SlonkTerrain::Sample(TP, (Dir - Hd * Step).GetSafeNormal(), 1.0e4).CutCm;
					const double Var = FMath::Abs(C1 - Cut0) + FMath::Abs(C2 - Cut0);
					if (Var < BestVar) { BestVar = Var; BestA = A; }
				};
				// Every five degrees over the half circle, then every degree around the best: a few degrees off
				// is a kilometre off after a minute at 250 m/s.
				for (int32 k = 0; k < 36; ++k) { Try(k * UE_DOUBLE_PI / 36.0); }
				const double Centre = BestA;
				for (int32 k = -5; k <= 5; ++k) { Try(Centre + k * UE_DOUBLE_PI / 180.0); }
				const FVector AlongLocal = E * FMath::Cos(BestA) + Nn * FMath::Sin(BestA);
				Fwd = TT.TransformVectorNoScale(AlongLocal);
			}
			Fwd = (Fwd - Up * FVector::DotProduct(Fwd, Up)).GetSafeNormal();
			if (Fwd.IsNearlyZero()) { Fwd = FVector::CrossProduct(Up, FVector::ZAxisVector).GetSafeNormal(); }
			if (Movement) { Movement->SetThrottle(0.0); Movement->Velocity = FVector::ZeroVector; Movement->AngularVelocity = FRotator::ZeroRotator; }
			if (bGlide)
			{
				// terrain glide: fly there instead, over the seconds given (the first number after the heading).
				float Seconds = 20.f;
				for (int32 i = 4; i < Args.Num(); ++i)
				{
					// (The number after "off" is a landmark's standoff, not the seconds.)
					if (ArgStr(i) == TEXT("off")) { ++i; continue; }
					if (i >= 5 && ArgStr(i).IsNumeric()) { Seconds = Arg(i, 20.f); break; }
				}
				if (Movement) { Movement->SetCanyonFollow(false); Movement->StartGlide(Planet, FTransform(FRotationMatrix::MakeFromXZ(Fwd, Up).ToQuat(), Pos), Arg(3, 1000.f) * 100.0, Seconds); }
			}
			else
			{
				SetActorLocationAndRotation(Pos, FRotationMatrix::MakeFromXZ(Fwd, Up).ToQuat(), false, nullptr, ETeleportType::TeleportPhysics);
				// Ride the ground from here: with the velocity zeroed the planet would otherwise turn under the ship at
				// its surface speed (close to a kilometre a second on an Earth-size world) and carry the feature away.
				if (Movement) { Movement->SetTerrainFollow(Arg(3, 1000.f) * 100.0); }
			}
			UE_LOG(LogTemp, Log, TEXT("Terrain %s %s on %s: ground %.1f m, %.0f m above it (nose.sun %.2f, up.sun %.2f) at dir:%.6f,%.6f,%.6f"), bGlide ? TEXT("glide") : TEXT("goto"), *ArgStr(2), *Planet->GetDisplayName(), H / 100.0, Arg(3, 1000.f), FVector::DotProduct(Fwd, Sun), FVector::DotProduct(Up, Sun), Dir.X, Dir.Y, Dir.Z);
		}
		else { UE_LOG(LogTemp, Log, TEXT("Terrain goto: no %s found"), *ArgStr(2)); }
	}
	else if (Op == TEXT("terrain") && Movement && ArgStr(1) == TEXT("watch"))
	{
		// terrain watch <plume|geyser|spring|steam|mud|dir:x,y,z> [m off] [m up] [degrees round] [m high to look at]: a camera of its own
		// standing on the ground beside it, the ship out of the way, the sun that many degrees round from behind it (0 behind the
		// camera, 90 on its beam, 180 ahead); terrain watch off: back to the ship.
		APlayerController* PC = Cast<APlayerController>(GetController());
		if (!PC) { PC = GetWorld()->GetFirstPlayerController(); }
		APlanetBody* Planet = Cast<APlanetBody>(Movement->GroundBody.Get());
		GroundWatch.Reset();
		FaunaWatchId = 0;
		if (ArgStr(2) != TEXT("off") && Planet && Planet->Terrain)
		{
			const FPlanetTerrainParams& TP = Planet->Terrain->GetParams();
			const FTransform& TT = Planet->Terrain->GetComponentTransform();
			const FVector Sun = TT.InverseTransformVectorNoScale(Planet->GetStarDirection()), Here = TT.InverseTransformPosition(GetActorLocation()).GetSafeNormal();
			FVector At = FVector::ZeroVector;
			FString What = ArgStr(2);
			double OffCm = 2.0e3;
			if (ArgStr(2).StartsWith(TEXT("dir:")))
			{
				TArray<FString> Parts;
				ArgStr(2).RightChop(4).ParseIntoArray(Parts, TEXT(","));
				if (Parts.Num() == 3) { At = FVector(FCString::Atod(*Parts[0]), FCString::Atod(*Parts[1]), FCString::Atod(*Parts[2])).GetSafeNormal(); }
			}
			else { OffCm = SlonkVentCommands::Find(*Planet, ArgStr(2), Here, At, What); }
			if (!At.IsNearlyZero())
			{
				OffCm = Args.IsValidIndex(3) ? Arg(3, 20.f) * 100.0 : OffCm;
				FVector Flat = (Sun - At * FVector::DotProduct(Sun, At)).GetSafeNormal();
				if (Flat.IsNearlyZero()) { Flat = FVector::CrossProduct(At, FMath::Abs(At.Z) < 0.9 ? FVector::ZAxisVector : FVector::XAxisVector).GetSafeNormal(); }
				const FVector Way = Flat.RotateAngleAxis(Arg(5, 60.f), At);
				const FVector From = (At * TP.RadiusCm + Way * OffCm).GetSafeNormal();
				SlonkLand::FWaitForDetailTiles Wait;
				auto Over = [&TP](const FVector& D) { return TP.RadiusCm + SlonkTerrain::OverSeaCm(TP, SlonkTerrain::Sample(TP, D, 50.0).HeightCm); };
				FGroundWatch W;
				W.Planet = Planet;
				W.FromLocal = From * (Over(From) + Arg(4, 1.8f) * 100.0);
				W.AtLocal = At * (Over(At) + Arg(6, 3.f) * 100.0);
				GroundWatch = W;
				if (!FaunaWatchCamera) { FaunaWatchCamera = GetWorld()->SpawnActor<ACameraActor>(); }
				FaunaWatchId = 0;
				TickGroundWatch();
				if (PC && FaunaWatchCamera) { PC->SetViewTarget(FaunaWatchCamera); }
				UE_LOG(LogTemp, Log, TEXT("Terrain watch: %s, from %.0f m off, at dir:%.7f,%.7f,%.7f"), *What, OffCm / 100.0, At.X, At.Y, At.Z);
			}
			else { UE_LOG(LogTemp, Log, TEXT("Terrain watch: no %s found"), *ArgStr(2)); }
		}
		if (!GroundWatch.IsSet() && PC && PC->GetPawn()) { PC->SetViewTarget(PC->GetPawn()); }
	}
	else if (Op == TEXT("terrain") && Movement && ArgStr(1) == TEXT("find"))
	{
		// terrain find <canyon|mountain|coast|land> [planet name]: logs a world location on that feature.
		APlanetBody* Planet = Cast<APlanetBody>(Movement->GroundBody.Get());
		const FString Want = Args.IsValidIndex(3) ? Args[3] : FString();
		if (!Planet || !Want.IsEmpty())
		{
			double BestD = TNumericLimits<double>::Max();
			for (TActorIterator<APlanetBody> It(GetWorld()); It; ++It)
			{
				if (!Want.IsEmpty() && !It->GetDisplayName().Contains(Want)) { continue; }
				const double D = FVector::Dist(It->GetActorLocation(), GetActorLocation());
				if (D < BestD) { BestD = D; Planet = *It; }
			}
		}
		if (Planet && Planet->Terrain && Planet->HasTerrain())
		{
			const FVector Local = Planet->Terrain->GetComponentTransform().InverseTransformPositionNoScale(GetActorLocation()).GetSafeNormal();
			FVector Dir; double H = 0.0;
			if (Planet->Terrain->FindFeature(ArgStr(2), Local, Dir, H))
			{
				const FVector World = Planet->Terrain->GetComponentTransform().TransformPositionNoScale(Dir * (Planet->GetRadiusCm() + H));
				const FVector Up = Planet->Terrain->GetComponentTransform().TransformVectorNoScale(Dir);
				UE_LOG(LogTemp, Log, TEXT("Terrain feature %s on %s: world %.1f %.1f %.1f up %.6f %.6f %.6f ground %.1f m  local %.6f %.6f %.6f  roundtrip %.1f m  planet %s at %.1f %.1f %.1f"),
					*ArgStr(2), *Planet->GetDisplayName(), World.X, World.Y, World.Z, Up.X, Up.Y, Up.Z, H / 100.0, Dir.X, Dir.Y, Dir.Z,
					Planet->Terrain->SurfaceHeightAtWorld(World) / 100.0, *Planet->GetName(), Planet->GetActorLocation().X, Planet->GetActorLocation().Y, Planet->GetActorLocation().Z);
			}
			else { UE_LOG(LogTemp, Log, TEXT("Terrain feature %s: none found on %s"), *ArgStr(2), *Planet->GetDisplayName()); }
		}
		else { UE_LOG(LogTemp, Log, TEXT("Terrain feature: no terrain planet")); }
	}
	else if (Op == TEXT("terrain") && Movement && ArgStr(1) == TEXT("rocks"))
	{
		// terrain rocks [on|off|density <x>|far <levels>|check]: the rocks and plants on the ground of the world below, and
		// how many are about; far sets how many of each class's thinned far levels are drawn (0 none); check traces the
		// boots' channel through the solid rocks and trunks nearest the pawn.
		APlanetBody* Planet = Cast<APlanetBody>(Movement->GroundBody.Get());
		if (UPlanetTerrainComponent* T = Planet ? Planet->Terrain.Get() : nullptr)
		{
			const FScatterSettings Was = T->GetScatterSettings();
			const FString Mode = ArgStr(2);
			if (Mode == TEXT("on") || Mode == TEXT("off")) { T->SetScatterOptions(Mode == TEXT("on"), Was.Density, Was.bCities, Was.Life, Was.People); }
			else if (Mode == TEXT("density")) { T->SetScatterOptions(true, Arg(3, 1.f), Was.bCities, Was.Life, Was.People); }
			else if (Mode == TEXT("far"))
			{
				// Through the variable the settings use, so it holds for the next world too; at the settings' own priority,
				// so the settings panel's ground detail still takes after it.
				if (IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(TEXT("slonk.Scatter.FarLevels"))) { V->Set((int32)Arg(3, 3.f), ECVF_SetByGameSetting); }
				T->SetScatterFarLevels((int32)Arg(3, 3.f));
			}
			else if (Mode == TEXT("check"))
			{
				int32 Hits = 0;
				const int32 Tried = T->CheckSolidRocks(40, Hits);
				UE_LOG(LogTemp, Log, TEXT("Rock check: %d of the %d solid rocks nearest you stop the boots' trace"), Hits, Tried);
				int32 MarkHits = 0;
				const int32 MarksTried = T->CheckSolidRocks(40, MarkHits, true);
				if (MarksTried > 0) { UE_LOG(LogTemp, Log, TEXT("Landmark check: %d of the %d solid landmarks round you stop the boots' trace"), MarkHits, MarksTried); }
			}
			const FScatterSettings& Now = T->GetScatterSettings();
			const FString Line = FString::Printf(TEXT("Rocks and plants on %s: %s, density %.2f, life %.2f%s; %d rocks and %d plants on the chunks showing, %d solid round you, %d instance sets"), *Planet->GetDisplayName(),
				Now.bEnabled ? TEXT("on") : TEXT("off"), Now.Density, Now.Life, Now.bCities ? TEXT(", clear of the towns") : TEXT(""), T->GetVisibleRockCount(), T->GetVisiblePlantCount(), T->GetSolidRockCount(), T->GetScatterSetCount());
			UE_LOG(LogTemp, Log, TEXT("%s"), *Line);
			int32 TreeLevels = 0;
			const double TreeReach = T->GetTreeReachCm(&TreeLevels);
			UE_LOG(LogTemp, Log, TEXT("Trees reach %.1f km (%d far levels, ground detail %d, world radius %.0f km)"), TreeReach / 1e5, TreeLevels, Now.MaxFarLevels, Planet->GetRadiusCm() / 1e5);
			UE_LOG(LogTemp, Log, TEXT("Scatter by mesh (instances in sets): %s"), *T->DescribeVisibleScatter());
			ScreenMessage(Line, FColor::Cyan);
		}
		else { UE_LOG(LogTemp, Log, TEXT("Terrain: no planet within 1.5 radii")); }
	}
	else if (Op == TEXT("fauna"))
	{
		// fauna [status|on|off|density <x>|only <kind|all>|startle|time <s>|strange <0..1>|cells]: the animals of the world
		// below, and how many are about. on/off and density set slonk.Fauna.Enable and slonk.Fauna.Density (every world;
		// off leaves each as it was before it had any, its seas' plankton and shoals too); only keeps one kind; startle
		// startles every group about from the ship (a sky-jelly only as a craft passing it would: not again within 8 s, nor
		// once 150 m off its loop); time moves the paths' clock (where the flocks will be); strange gives
		// the animals the look of another strangeness; cells lists the groups of the last scan of the cells round you; plans
		// lists the world's species of each kind (its plan in words, its share of the kind's cells, its size), and status
		// counts the groups drawn of each species of a kind of more than one.
		// fauna goto <kind> <alt m> [night] [species <n>]: park over the nearest group of the kind (of its species n alone,
		// as fauna plans numbers them, when asked; searched from the middle of the
		// night side with night), on its path 1.6 times its kind's scare radius ahead of it (400 m for a flock), out of
		// the reach of its fright until it comes, facing it as it comes, the ground followed at that height. A herd walks
		// too slowly to wait for: the ship parks off to the side of where it is now (off its path if a fright or the crew
		// has taken it there), out from the loop's middle, 1.6 times its scare radius off (240 m) when lower than its scare
		// altitude and else half its height off (at least 80 m), so the craft does not startle it, facing it, the herd
		// below and ahead for the chase camera. Leaping fish (goto leaper) likewise off to the side of the shoal they leap
		// from, out from its loop's middle and past all of its loop: 80 m past it when lower than 60 m (out of reach of
		// their dive wherever round its loop the shoal swims), else 0.6 of its height past it (at least 30 m), over the
		// sea's level. A sky-jelly (goto floater, or jelly) likewise off to the side of where it drifts now, out from its
		// loop's middle, its scare radius and a half and its span off (out of its fright's reach), at the height over the
		// ground asked for or else its own, facing it; searched far (its 3 km cells, and a world rolls jellies into only some
		// of them), and on a world with none the line says why (most worlds: too tame, or their air too thin).
		// fauna goto mote <alt m> [night|dusk|day]: park over the densest mote country near (wet, level ground along a forest's
		// edge, where the fireflies are thickest), searched from under the ship, from the middle of the night side with
		// night, from the dusk side of the terminator nearest the ship with dusk (the sun 8 degrees down), or on the ship's
		// meridian with the sun 40 degrees up with day, nose across the sun; beam down there to walk among them.
		APlanetBody* Planet = Movement ? Cast<APlanetBody>(Movement->GroundBody.Get()) : nullptr;
		if (!Planet)
		{
			double BestD = TNumericLimits<double>::Max();
			for (TActorIterator<APlanetBody> It(GetWorld()); It; ++It)
			{
				const double D = FVector::Dist(It->GetActorLocation(), GetActorLocation());
				if (It->HasTerrain() && D < BestD) { BestD = D; Planet = *It; }
			}
		}
		UPlanetFaunaComponent* F = Planet ? Planet->Fauna.Get() : nullptr;
		const FString Mode = ArgStr(1);
		auto SetCVar = [](const TCHAR* Name, const FString& Value)
		{
			if (IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(Name)) { V->Set(*Value, ECVF_SetByConsole); }
		};
		if (Mode == TEXT("on") || Mode == TEXT("off")) { SetCVar(TEXT("slonk.Fauna.Enable"), Mode == TEXT("on") ? TEXT("1") : TEXT("0")); }
		else if (Mode == TEXT("density")) { SetCVar(TEXT("slonk.Fauna.Density"), FString::SanitizeFloat(FMath::Max(Arg(2, 1.f), 0.f))); }
		else if (!F || !F->IsConfigured()) { UE_LOG(LogTemp, Log, TEXT("Fauna: no world with terrain near")); }
		else if (Mode == TEXT("watch"))
		{
			// fauna watch [kind|any] [distance m] [low] | fauna watch off: the view follows the group the last fauna goto found
			// while it is drawn and of the kind asked for (the first watch to take it only: it is forgotten then, and by off),
			// else the drawn flock nearest the camera (of the kind asked for, kept until another or any is asked for; fauna goto
			// floater asks for a sky-jelly, every other goto for any) from that far behind and to one side of it (40 m), a little
			// above it, or below it with low (the birds against the sky), as it flies, through a camera of its own; off gives
			// the view back. A herd from behind and to one side of the way it walks (120 m unless asked), a third of that over
			// the ground, or from where someone would stand with low. A leaping shoal from behind and to one side of the way it
			// swims (25 m), a third of that over the sea, or from a wader's eye height with low. A sky-jelly from four of its
			// spans off, a little above it, or below it with low (its tentacles against the sky).
			APlayerController* PC = Cast<APlayerController>(GetController());
			if (!PC) { PC = GetWorld()->GetFirstPlayerController(); }
			GroundWatch.Reset();		// (terrain watch's camera is the same one)
			if (ArgStr(2) == TEXT("off"))
			{
				// The last goto's group forgotten too: the next watch follows the nearest.
				FaunaWatchId = 0;
				FaunaGotoId = 0;
				if (PC && PC->GetPawn()) { PC->SetViewTarget(PC->GetPawn()); }
				UE_LOG(LogTemp, Log, TEXT("Fauna watch: off"));
			}
			else
			{
				// A kind asked for (or any) comes first; the distance and low after it.
				int32 At = 2;
				EFaunaKind Asked = EFaunaKind::Flier;
				if (ArgStr(2) == TEXT("any")) { FaunaWatchKind = -1; At = 3; }
				else if (SlonkFauna::KindFromName(ArgStr(2), Asked)) { FaunaWatchKind = (int32)Asked; At = 3; }
				bFaunaWatchLow = ArgStr(At + 1) == TEXT("low") || ArgStr(At) == TEXT("low");
				FVector View = GetActorLocation(); FRotator ViewRot;
				if (PC) { PC->GetPlayerViewPoint(View, ViewRot); }
				// The goto's group first, forgotten once this watch has taken it.
				FaunaWatchId = F->NearestDrawnGroup(View, FaunaWatchKind, &FaunaGotoId);
				const bool bGivenDist = Args.IsValidIndex(At) && ArgStr(At) != TEXT("low");
				const EFaunaKind WatchKind = FaunaWatchId ? F->GetDrawnGroupKind(FaunaWatchId) : EFaunaKind::Flier;
				// A jelly from four of its spans off.
				const SlonkFauna::FFaunaGroup* Watched = FaunaWatchId ? F->GetDrawnGroup(FaunaWatchId) : nullptr;
				const float DefaultDist = WatchKind == EFaunaKind::Herd ? 120.f : (WatchKind == EFaunaKind::Leaper ? 25.f : (WatchKind == EFaunaKind::Floater && Watched ? 4.f * Watched->SpanM : 40.f));
				FaunaWatchDistCm = FMath::Max(bGivenDist ? Arg(At, DefaultDist) : DefaultDist, 2.f) * 100.0;
				FVector Pos; FQuat Rot;
				if (FaunaWatchId && F->GetDrawnGroupPose(FaunaWatchId, Pos, Rot))
				{
					if (!FaunaWatchCamera) { FaunaWatchCamera = GetWorld()->SpawnActor<ACameraActor>(); }
					TickFaunaWatch();
					if (PC && FaunaWatchCamera) { PC->SetViewTarget(FaunaWatchCamera); }
					UE_LOG(LogTemp, Log, TEXT("Fauna watch: the %s %016llx, %.0f m from the view, followed from %.0f m%s"),
						WatchKind == EFaunaKind::Herd ? TEXT("herd") : (WatchKind == EFaunaKind::Leaper ? TEXT("leaping shoal") : (WatchKind == EFaunaKind::Floater ? TEXT("sky-jelly") : TEXT("flock"))),
						FaunaWatchId, FVector::Dist(Pos, View) / 100.0, FaunaWatchDistCm / 100.0, bFaunaWatchLow ? TEXT(" (low)") : TEXT(""));
				}
				else if (FaunaWatchKind >= 0) { FaunaWatchId = 0; UE_LOG(LogTemp, Log, TEXT("Fauna watch: no %s drawn (fauna watch any for the nearest of any kind)"), SlonkFauna::KindName((EFaunaKind)FaunaWatchKind)); }
				else { FaunaWatchId = 0; UE_LOG(LogTemp, Log, TEXT("Fauna watch: no flock, herd, leaping shoal or sky-jelly drawn")); }
				// Nothing to follow: the view back to the craft, not left on a watch camera that no longer moves.
				if (!FaunaWatchId && PC && PC->GetPawn()) { PC->SetViewTarget(PC->GetPawn()); }
			}
		}
		else if (Mode == TEXT("only"))
		{
			EFaunaKind Kind;
			if (ArgStr(2) == TEXT("all") || ArgStr(2).IsEmpty()) { F->SetKindMask(SlonkFauna::AllKinds); }
			else if (SlonkFauna::KindFromName(ArgStr(2), Kind)) { F->SetKindMask(SlonkFauna::KindBit(Kind)); }
			else { UE_LOG(LogTemp, Warning, TEXT("fauna only: %s is no kind (flier, herd, mote, leaper, floater, all)"), *ArgStr(2)); }
		}
		else if (Mode == TEXT("startle"))
		{
			// By the player's craft (the one flown, or the one the crew stepped out of), where it is and as it flies; by
			// this ship when the player flies none; by the camera when the crew are out with no craft.
			const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
			const AActor* Craft = this;
			if (const APersonPawn* Person = Cast<APersonPawn>(Player)) { Craft = Person->Craft.Get(); }
			else if (Cast<AStarshipPawn>(Player)) { Craft = Player; }
			UE_LOG(LogTemp, Log, TEXT("Fauna: %d groups startled by %s"), F->StartleAll(Craft), Craft ? *Craft->GetName() : TEXT("the camera"));
		}
		else if (Mode == TEXT("time")) { F->SetTimeOffset(Arg(2, 0.f)); }
		else if (Mode == TEXT("strange"))
		{
			// The world's own genome at its own strangeness, or the genome it would roll at another.
			const float S = FMath::Clamp(Arg(2, 0.f), 0.f, 1.f);
			const SlonkFauna::FFaunaProfile& Was = F->GetProfile();
			const FWorldGenome G = FMath::IsNearlyEqual(S, Planet->Genome.Strangeness) ? Planet->Genome : SlonkGenome::Roll(Planet->ResolvedArchetype, S, Was.Hash);
			F->SetProfile(SlonkFauna::Roll(G, Planet->ResolvedArchetype, Was.Hash));
			UE_LOG(LogTemp, Log, TEXT("Fauna on %s at strangeness %.2f: pigments turned %.0f deg, %.0f%% of the way to the ground's own colour; sky-jellies in %.0f%% of its cells (its air %s); %d species of flier, %d of herd, %d of leaper (fauna plans for them)"),
				*Planet->GetDisplayName(), S, F->GetProfile().Look.HueTurnDeg, F->GetProfile().Look.Vivid * 100.f, F->GetProfile().FloaterShare * 100.f, F->GetProfile().bThickAir ? TEXT("thick") : TEXT("thin"),
				F->GetProfile().Species[(int32)EFaunaKind::Flier].Num, F->GetProfile().Species[(int32)EFaunaKind::Herd].Num, F->GetProfile().Species[(int32)EFaunaKind::Leaper].Num);
		}
		else if (Mode == TEXT("plans"))
		{
			TArray<FString> Lines;
			F->DescribePlans(Lines);
			UE_LOG(LogTemp, Log, TEXT("Fauna species on %s at strangeness %.2f: %d"), *Planet->GetDisplayName(), F->GetProfile().Strangeness, Lines.Num());
			for (const FString& L : Lines) { UE_LOG(LogTemp, Log, TEXT("  %s"), *L); }
		}
		else if (Mode == TEXT("cells"))
		{
			TArray<FString> Lines;
			F->DescribeCells(Lines);
			UE_LOG(LogTemp, Log, TEXT("Fauna groups of the last scan on %s: %d"), *Planet->GetDisplayName(), Lines.Num());
			for (const FString& L : Lines) { UE_LOG(LogTemp, Log, TEXT("  %s"), *L); }
		}
		else if (Mode == TEXT("habitat") && Planet->Terrain)
		{
			// fauna habitat [km]: the ground within that far of the point under the ship (50 km), as the herds read it: how
			// much is water, how much of the land is their grass (and their strict grass, which a herd's middle needs), and
			// what keeps the rest from it, with the land's spread of level, wet and wooded.
			const double ReachCm = FMath::Max(Arg(2, 50.f), 1.f) * 1.0e5;
			const FPlanetTerrainParams& TP = Planet->Terrain->GetParams();
			const FVector From = Planet->Terrain->GetComponentTransform().InverseTransformPositionNoScale(GetActorLocation()).GetSafeNormal();
			const FVector E = FVector::CrossProduct(FMath::Abs(From.Z) < 0.95 ? FVector::ZAxisVector : FVector::XAxisVector, From).GetSafeNormal();
			const FVector N = FVector::CrossProduct(From, E);
			const int32 Count = 3000;
			int32 Water = 0, Land = 0, Grass = 0, Strict = 0, NotFlat = 0, TooDry = 0, TooWet = 0, Wooded = 0, Iced = 0;
			int32 FlatBins[5] = {}, WetBins[5] = {}, WoodBins[5] = {};
			for (int32 i = 0; i < Count; ++i)
			{
				const double Rr = ReachCm * FMath::Sqrt((i + 0.5) / Count), A = i * UE_DOUBLE_PI * (3.0 - FMath::Sqrt(5.0));
				const FVector Dir = (From + (E * FMath::Cos(A) + N * FMath::Sin(A)) * (Rr / TP.RadiusCm)).GetSafeNormal();
				const SlonkScatter::FHabitat H = SlonkScatter::HabitatAt(TP, Dir);
				if (H.bWater) { ++Water; continue; }
				++Land;
				Grass += SlonkFauna::HerdGrass(H, false) ? 1 : 0;
				Strict += SlonkFauna::HerdGrass(H, true) ? 1 : 0;
				NotFlat += H.Flat <= 0.85 ? 1 : 0;
				TooDry += H.Wet < 0.2 ? 1 : 0;
				TooWet += H.Wet > 0.6 ? 1 : 0;
				Wooded += H.Forest >= 0.3 ? 1 : 0;
				Iced += (H.Ice > 0.2 || H.Alpine > 0.7) ? 1 : 0;
				++FlatBins[FMath::Clamp((int32)(H.Flat * 5.0), 0, 4)];
				++WetBins[FMath::Clamp((int32)(H.Wet * 5.0), 0, 4)];
				++WoodBins[FMath::Clamp((int32)(H.Forest * 5.0), 0, 4)];
			}
			auto Pct = [Land](int32 V) { return Land > 0 ? 100.0 * V / Land : 0.0; };
			auto Bins = [&](const int32* B) { return FString::Printf(TEXT("%.0f/%.0f/%.0f/%.0f/%.0f%%"), Pct(B[0]), Pct(B[1]), Pct(B[2]), Pct(B[3]), Pct(B[4])); };
			UE_LOG(LogTemp, Log, TEXT("Fauna habitat within %.0f km on %s: %.0f%% water; of the land, %.1f%% herd grass, %.1f%% strict (a herd's middle); not level %.0f%%, too dry %.0f%%, too wet %.0f%%, wooded %.0f%%, ice or alpine %.0f%%; level by fifths %s, wet %s, wooded %s"),
				ReachCm / 1e5, *Planet->GetDisplayName(), 100.0 * Water / Count, Pct(Grass), Pct(Strict), Pct(NotFlat), Pct(TooDry), Pct(TooWet), Pct(Wooded), Pct(Iced), *Bins(FlatBins), *Bins(WetBins), *Bins(WoodBins));
		}
		else if (Mode == TEXT("goto") && Movement && Planet->Terrain)
		{
			EFaunaKind Kind = EFaunaKind::Flier;
			const bool bKind = SlonkFauna::KindFromName(ArgStr(2), Kind);
			// What fauna watch looks for next: a sky-jelly after goto floater (a flock under the ship may be nearer than the
			// jelly it parked by), any kind after the others, as before.
			if (bKind) { FaunaWatchKind = Kind == EFaunaKind::Floater ? (int32)EFaunaKind::Floater : -1; }
			// Any watch dropped and the view given back to the craft, which the goto moves (so the next shots, and the groups
			// the field keeps about the view, are where it parks, not about the group watched before); the group it finds is
			// the one a watch after it follows first.
			FaunaGotoId = 0;
			if (FaunaWatchId != 0 || GroundWatch.IsSet())
			{
				FaunaWatchId = 0;
				GroundWatch.Reset();
				APlayerController* WPC = Cast<APlayerController>(GetController());
				if (!WPC) { WPC = GetWorld()->GetFirstPlayerController(); }
				if (WPC && WPC->GetPawn()) { WPC->SetViewTarget(WPC->GetPawn()); }
				UE_LOG(LogTemp, Log, TEXT("Fauna goto: the watch dropped, the view back to the craft"));
			}
			if (!bKind) { UE_LOG(LogTemp, Warning, TEXT("fauna goto: %s is no kind (flier, herd, mote, leaper, floater)"), *ArgStr(2)); }
			else if (Kind == EFaunaKind::Mote)
			{
				// The motes are the chunks' (SlonkScatter::PlaceMotes): the field's densest mote country near the start.
				const double AltCm = FMath::Max(Arg(3, 40.f), 2.f) * 100.0;
				const FString When = ArgStr(4);
				const FTransform& TT = Planet->Terrain->GetComponentTransform();
				const FPlanetTerrainParams& TP = Planet->Terrain->GetParams();
				const FVector SunLocal = TT.InverseTransformVectorNoScale(Planet->GetStarDirection()).GetSafeNormal();
				const FVector ShipLocal = TT.InverseTransformPositionNoScale(GetActorLocation()).GetSafeNormal();
				FVector From = ShipLocal;
				if (When == TEXT("night")) { From = -SunLocal; }
				else if (When == TEXT("dusk") || When == TEXT("day"))
				{
					// Where the ship's meridian crosses the terminator, a little into the night: the sun 8 degrees down; or by
					// day, along the same meridian with the sun 40 degrees up.
					FVector Across = ShipLocal - SunLocal * FVector::DotProduct(ShipLocal, SunLocal);
					if (Across.IsNearlyZero()) { Across = FVector::CrossProduct(SunLocal, FVector::ZAxisVector); }
					const double A = FMath::DegreesToRadians(When == TEXT("day") ? 50.0 : 98.0);
					From = (SunLocal * FMath::Cos(A) + Across.GetSafeNormal() * FMath::Sin(A)).GetSafeNormal();
				}
				FVector Dir; double Density = 0.0;
				// (The searches read none of the land's fine tiles nor ask for any: they asked for them by the thousand.)
				bool bFound = false;
				{
					SlonkLand::FNoDetailTiles NoTiles;
					bFound = SlonkScatter::FindMoteSpot(TP, From, 2.0e6, Dir, Density) || SlonkScatter::FindMoteSpot(TP, From, 4.0e7, Dir, Density);
				}
				if (!bFound)
				{
					SlonkLand::FNoDetailTiles NoTiles;
					// The start in open sea or ice: the whole world, where the sun stands as asked (the night side, the band just past
					// the terminator, or the morning and afternoon), the densest point, nearer ones a little ahead; then the ground
					// round it, finer.
					const double Lo = When == TEXT("night") ? -1.0 : (When == TEXT("dusk") ? -0.25 : (When == TEXT("day") ? 0.4 : -1.0));
					const double Hi = When == TEXT("night") ? -0.5 : (When == TEXT("dusk") ? -0.05 : (When == TEXT("day") ? 0.85 : 1.0));
					double Best = 0.0; FVector BestDir = From;
					const int32 N = 20000;
					for (int32 i = 0; i < N; ++i)
					{
						const double Z = 1.0 - (2.0 * i + 1.0) / N, Rr = FMath::Sqrt(FMath::Max(1.0 - Z * Z, 0.0)), A = i * UE_DOUBLE_PI * (3.0 - FMath::Sqrt(5.0));
						const FVector D(Rr * FMath::Cos(A), Rr * FMath::Sin(A), Z);
						const double S = FVector::DotProduct(D, SunLocal);
						if (S < Lo || S > Hi) { continue; }
						const double Score = SlonkScatter::MoteDensityAt(TP, D) * (1.0 - 0.1 * (1.0 - FVector::DotProduct(D, From)));
						if (Score > Best) { Best = Score; BestDir = D; }
					}
					bFound = Best > 0.0 && SlonkScatter::FindMoteSpot(TP, BestDir, 1.0e6, Dir, Density);
					// A patch too small for the finer search's points to land in: the scan's own point.
					if (!bFound && Best > 0.0) { Dir = BestDir; Density = SlonkScatter::MoteDensityAt(TP, BestDir); bFound = true; }
				}
				if (bFound && TP.Detail.IsValid())
				{
					// (Then again on the land as it is drawn, within 3 km: where the motes are; or where they were found, if none are.)
					SlonkLand::FWaitForDetailTiles Wait;
					FVector There; double Share = 0.0;
					if (SlonkScatter::MoteDensityAt(TP, Dir) < 0.5 * Density && SlonkScatter::FindMoteSpot(TP, Dir, 3.0e5, There, Share)) { Dir = There; Density = Share; }
				}
				const SlonkScatter::FMoteSettings& Mo = Planet->Terrain->GetMoteSettings();
				if (!bFound) { UE_LOG(LogTemp, Log, TEXT("Fauna goto mote: no mote country found on %s"), *Planet->GetDisplayName()); }
				else
				{
					SlonkLand::FWaitForDetailTiles Wait;
					const double Ground = SlonkTerrain::SurfaceHeightCm(TP, Dir);
					const FVector Pos = TT.TransformPositionNoScale(Dir * (TP.RadiusCm + Ground + AltCm));
					const FVector Up = TT.TransformVectorNoScale(Dir);
					FVector Fwd = FVector::CrossProduct(Up, Planet->GetStarDirection());
					Fwd = (Fwd - Up * FVector::DotProduct(Fwd, Up)).GetSafeNormal();
					if (Fwd.IsNearlyZero()) { Fwd = FVector::CrossProduct(Up, FVector::ZAxisVector).GetSafeNormal(); }
					Movement->SetThrottle(0.0); Movement->Velocity = FVector::ZeroVector; Movement->AngularVelocity = FRotator::ZeroRotator;
					SetActorLocationAndRotation(Pos, FRotationMatrix::MakeFromXZ(Fwd, Up).ToQuat(), false, nullptr, ETeleportType::TeleportPhysics);
					Movement->SetTerrainFollow(AltCm);
					static const IConsoleVariable* HoldSpin = IConsoleManager::Get().FindConsoleVariable(TEXT("slonk.Planet.HoldSpin"));
					if (HoldSpin && HoldSpin->GetInt() == 0) { UE_LOG(LogTemp, Log, TEXT("Fauna goto mote: the world turns under the ship (slonk.Planet.HoldSpin 0); the ship rides the ground with it")); }
					UE_LOG(LogTemp, Log, TEXT("Fauna goto mote on %s: a cloud in %.0f%% of the ground's cells there (%.0f%% at this world's life %.2f and density %.2f), %.1f km from the search's start, ground %.0f m; parked %.0f m over it, up.sun %.2f; motes %s"),
						*Planet->GetDisplayName(), Density * 100.0, FMath::Min(Density * Mo.Life * Mo.Density, 0.9) * 100.0, Mo.Life, Mo.Density, FVector::Dist(Dir, From) * TP.RadiusCm / 1e5,
						Ground / 100.0, AltCm / 100.0, FVector::DotProduct(Up, Planet->GetStarDirection()), *Planet->Terrain->DescribeMotes());
				}
			}
			else
			{
				const double AltCm = FMath::Max(Arg(3, 40.f), 2.f) * 100.0;
				// Night and a species asked for, in either order after the height.
				bool bNight = false;
				int32 Species = -1;
				for (int32 a = 4; a < Args.Num(); ++a)
				{
					if (ArgStr(a) == TEXT("night")) { bNight = true; }
					else if (ArgStr(a) == TEXT("species") && Args.IsValidIndex(a + 1)) { Species = FMath::Max(FCString::Atoi(*Args[a + 1]), 0); ++a; }
				}
				const FTransform& TT = Planet->Terrain->GetComponentTransform();
				const FVector SunLocal = TT.InverseTransformVectorNoScale(Planet->GetStarDirection()).GetSafeNormal();
				const FVector From = bNight ? -SunLocal : TT.InverseTransformPositionNoScale(GetActorLocation()).GetSafeNormal();
				SlonkFauna::FFaunaWorld W = F->MakeFaunaWorld();
				// The kind asked for is looked for whether or not it can be drawn yet (the line says so).
				W.KindMask |= SlonkFauna::KindBit(Kind);
				// Every cell ring by ring outward, nearest first (every one within 20 km, and on out to 400 km), until none
				// further out could hold a nearer group than one found: at most 120,000 of the herds' 2 km cells (out to about
				// 390 km), 20,000 of the fliers' (about 95 km: their habitat takes longer to read, and they are common).
				SlonkFauna::FFaunaGroup G;
				SlonkFauna::FGroupSearch Search;
				// The leapers' cells are the shoals' 200 m ones: 60,000 of them reach about 28 km.
				const int32 MaxCells = Kind == EFaunaKind::Herd ? 120000 : (Kind == EFaunaKind::Leaper ? 60000 : 20000);
				const int32 NumSpecies = W.Profile.Species[(int32)Kind].Num;
				if (Species >= NumSpecies)
				{
					UE_LOG(LogTemp, Warning, TEXT("Fauna goto %s: species %d asked for, but %s has %d of the kind (fauna plans lists them); any species then"), SlonkFauna::KindName(Kind), Species,
						*Planet->GetDisplayName(), NumSpecies);
					Species = -1;
				}
				// (Over a wide country none of the land's fine tiles is read or asked for; then the nearest to what is found on the land
				// as it is drawn, where the group stands, or what was found where there is none within 10 km.)
				bool bFound = false;
				{
					SlonkLand::FNoDetailTiles NoTiles;
					bFound = SlonkFauna::FindGroupNear(W, Kind, From, 4.0e7, MaxCells, G, &Search, Species);
				}
				if (bFound && W.P.Detail.IsValid())
				{
					SlonkLand::FWaitForDetailTiles Wait;
					SlonkFauna::FFaunaGroup There;
					if (SlonkFauna::FindGroupNear(W, Kind, G.Centre, 1.0e6, 200, There, nullptr, Species)) { G = There; }
				}
				if (bFound) { FaunaGotoId = G.Id; }
				UE_LOG(LogTemp, Log, TEXT("Fauna goto %s%s: looked at %d cells, every one within %.1f km of the search's start, on %s%s"), SlonkFauna::KindName(Kind),
					Species >= 0 ? *FString::Printf(TEXT(" (species #%d)"), Species) : TEXT(""), Search.Cells, Search.ReachCm / 1e5, *Planet->GetDisplayName(),
					bFound ? *FString::Printf(TEXT("; found one of species #%d, %s"), G.Species, *SlonkFauna::DescribePlan(Kind, G.Plan)) : TEXT(""));
				if (!bFound && Kind == EFaunaKind::Floater)
				{
					// Most worlds have none: say why (or how few its cells hold).
					const FString Why = SlonkFauna::FloaterAbsence(W);
					if (!Why.IsEmpty()) { UE_LOG(LogTemp, Log, TEXT("Fauna goto floater: %s has no sky-jellies: %s (they drift only on a living world at least %.1f strange whose air is thick, a haze in its lowlands)"), *Planet->GetDisplayName(), *Why, SlonkFauna::Floater::MinStrangeness); }
					else
					{
						UE_LOG(LogTemp, Log, TEXT("Fauna goto floater: no jelly found within %.1f km on %s (%.0f%% of its 3 km cells hold one)"), Search.ReachCm / 1e5, *Planet->GetDisplayName(),
							100.f * FMath::Min(W.Profile.FloaterShare * W.Life * W.Density, 1.f));
					}
				}
				else if (!bFound)
				{
					UE_LOG(LogTemp, Log, TEXT("Fauna goto: no %s group found within %.1f km on %s%s"), SlonkFauna::KindName(Kind), Search.ReachCm / 1e5, *Planet->GetDisplayName(),
						Kind == EFaunaKind::Leaper && W.Sea.ShoalDensity <= 0.f ? TEXT(" (its seas hold no shoals)") : TEXT(""));
				}
				else if (Kind == EFaunaKind::Floater)
				{
					// A jelly drifts too slowly to wait for: the ship parks off to the side of where it is now (off its loop if a
					// fright has it there), out from its loop's middle, its scare radius and a half and its span off (out of its
					// fright's reach as it drifts on), AltCm over the ground there (at the jelly's own height over it when no
					// height is asked), facing it.
					const double R = W.P.RadiusCm;
					const SlonkFauna::FFaunaKindDesc& FD = SlonkFauna::KindDesc(Kind);
					const FVector HerePos = F->FloaterPlaceNow(G);
					const FVector UpH = HerePos.GetSafeNormal();
					FVector Out = HerePos - G.Centre * R;
					Out = (Out - UpH * FVector::DotProduct(Out, UpH)).GetSafeNormal();
					if (Out.IsNearlyZero()) { Out = (G.East - UpH * FVector::DotProduct(G.East, UpH)).GetSafeNormal(); }
					const double SideCm = 1.6 * FD.ScareRadiusCm + 100.0 * G.SpanM;
					const FVector UpL = (HerePos + Out * SideCm).GetSafeNormal();
					SlonkLand::FWaitForDetailTiles Wait;
					const double Ground = SlonkTerrain::SurfaceHeightCm(W.P, UpL);
					const double GroundUnder = SlonkTerrain::SurfaceHeightCm(W.P, UpH);
					const double JellyUpCm = HerePos.Size() - R - GroundUnder;
					const double ParkCm = Args.IsValidIndex(3) ? AltCm : FMath::Max(JellyUpCm + GroundUnder - Ground, 2000.0);
					const FVector PosL = UpL * (R + Ground + ParkCm);
					const FVector Pos = TT.TransformPositionNoScale(PosL);
					const FVector Up = TT.TransformVectorNoScale(UpL);
					FVector Fwd = TT.TransformVectorNoScale(HerePos - PosL);
					Fwd = (Fwd - Up * FVector::DotProduct(Fwd, Up)).GetSafeNormal();
					if (Fwd.IsNearlyZero()) { Fwd = FVector::CrossProduct(Up, FVector::ZAxisVector).GetSafeNormal(); }
					Movement->SetThrottle(0.0); Movement->Velocity = FVector::ZeroVector; Movement->AngularVelocity = FRotator::ZeroRotator;
					SetActorLocationAndRotation(Pos, FRotationMatrix::MakeFromXZ(Fwd, Up).ToQuat(), false, nullptr, ETeleportType::TeleportPhysics);
					Movement->SetTerrainFollow(ParkCm);
					static const IConsoleVariable* HoldSpin = IConsoleManager::Get().FindConsoleVariable(TEXT("slonk.Planet.HoldSpin"));
					if (HoldSpin && HoldSpin->GetInt() == 0) { UE_LOG(LogTemp, Log, TEXT("Fauna goto floater: the world turns under the ship (slonk.Planet.HoldSpin 0); the ship rides the ground with it")); }
					UE_LOG(LogTemp, Log, TEXT("Fauna goto floater on %s: a jelly of %.0f m (%016llx, %d ribs, pulsing every %.1f s) %.1f km from the search's start, drifting %.1f m/s round a loop of %.1f km, %.0f m over the ground under it (its tentacles' tips %.0f m); parked %.0f m from it (its scare radius %.0f m), %.0f m over the ground, facing it (nose.sun %.2f); %.0f%% of the world's 3 km cells hold one%s"),
						*Planet->GetDisplayName(), G.SpanM, G.Id, G.Ribs, G.FlapHz > 0.f ? 1.0 / G.FlapHz : 0.0, FVector::Dist(G.Centre, From) * R / 1e5, G.SpeedCmS / 100.0, G.LengthCm / 1e5,
						JellyUpCm / 100.0, (JellyUpCm - G.HangCm) / 100.0, FVector::Dist(HerePos, PosL) / 100.0, FD.ScareRadiusCm / 100.0, ParkCm / 100.0, FVector::DotProduct(Fwd, Planet->GetStarDirection()),
						100.f * FMath::Min(W.Profile.FloaterShare * W.Life * W.Density, 1.f), F->CanDrawFloaters() ? TEXT("") : TEXT("; M_Fauna has no floater branch yet, so none is drawn"));
				}
				else if (Kind == EFaunaKind::Leaper)
				{
					// A shoal swims too slowly to wait for: the ship parks off to the side of where it is now, out from its loop's
					// middle (as far past all of its loop), out of its dive's reach when lower than its scare altitude (1.6 times its
					// scare radius off, 80 m) wherever round its loop it swims, else a little off from over it (so the chase camera,
					// behind the ship, sees it ahead), over the sea's level, facing it (SlonkFauna::LeaperWatchDir).
					const double R = W.P.RadiusCm;
					const double WorldNow = GetWorld()->GetTimeSeconds();
					const SlonkFauna::FFaunaKindDesc& LD = SlonkFauna::KindDesc(Kind);
					const SlonkFauna::FFaunaPose Here = SlonkFauna::PathAt(G, R, WorldNow);
					double SideCm = 0.0;
					const FVector UpL = SlonkFauna::LeaperWatchDir(G, R, WorldNow, AltCm, &SideCm);
					const FVector PosL = UpL * (R + AltCm);
					const FVector Pos = TT.TransformPositionNoScale(PosL);
					const FVector Up = TT.TransformVectorNoScale(UpL);
					FVector Fwd = TT.TransformVectorNoScale(Here.PosCm - PosL);
					Fwd = (Fwd - Up * FVector::DotProduct(Fwd, Up)).GetSafeNormal();
					if (Fwd.IsNearlyZero()) { Fwd = FVector::CrossProduct(Up, FVector::ZAxisVector).GetSafeNormal(); }
					Movement->SetThrottle(0.0); Movement->Velocity = FVector::ZeroVector; Movement->AngularVelocity = FRotator::ZeroRotator;
					SetActorLocationAndRotation(Pos, FRotationMatrix::MakeFromXZ(Fwd, Up).ToQuat(), false, nullptr, ETeleportType::TeleportPhysics);
					Movement->SetTerrainFollow(AltCm);
					static const IConsoleVariable* HoldSpin = IConsoleManager::Get().FindConsoleVariable(TEXT("slonk.Planet.HoldSpin"));
					if (HoldSpin && HoldSpin->GetInt() == 0) { UE_LOG(LogTemp, Log, TEXT("Fauna goto leaper: the world turns under the ship (slonk.Planet.HoldSpin 0); the ship rides the ground with it")); }
					UE_LOG(LogTemp, Log, TEXT("Fauna goto leaper on %s: %d fish of %.2f m (%016llx) %.1f km from the search's start, leaping every %.0f s about from a shoal %.0f m down over %.0f m of water at the least; parked %.0f m out past its loop (%.0f m from it now, its dive's reach %.0f m below %.0f m), %.0f m up, facing it (nose.sun %.2f)%s"),
						*Planet->GetDisplayName(), G.Members, G.SpanM, G.Id, FVector::Dist(G.Centre, From) * R / 1e5, G.CycleSec, G.ShoalDepthCm / 100.0, G.WaterCm / 100.0,
						SideCm / 100.0, FVector::Dist(Here.PosCm, PosL) / 100.0, LD.ScareRadiusCm / 100.0, LD.ScareAltitudeCm / 100.0, AltCm / 100.0, FVector::DotProduct(Fwd, Planet->GetStarDirection()),
						F->CanDrawLeapers() ? TEXT("") : TEXT("; M_Fauna has no leaper branch yet, so none is drawn"));
				}
				else if (Kind == EFaunaKind::Herd)
				{
					const double R = W.P.RadiusCm;
					const double Now = F->ClockSeconds();
					const SlonkFauna::FFaunaKindDesc& HD = SlonkFauna::KindDesc(Kind);
					// Where it is now: its frame on the ground if it is drawn (off its path by a fright or the crew), else its path's
					// place off by any fright it is still in.
					const FVector HerePos = F->HerdPlaceNow(G);
					// Off to the side of its loop, out from the loop's middle (its path runs across that way), out of its fright's
					// reach: below its scare altitude its scare radius and more off, above it a little out from under it.
					const FVector UpH = HerePos.GetSafeNormal();
					FVector Out = HerePos - G.Centre * R;
					Out = (Out - UpH * FVector::DotProduct(Out, UpH)).GetSafeNormal();
					if (Out.IsNearlyZero()) { Out = (G.East - UpH * FVector::DotProduct(G.East, UpH)).GetSafeNormal(); }
					const double SideCm = AltCm < HD.ScareAltitudeCm * 1.2 ? 1.6 * HD.ScareRadiusCm : FMath::Max(0.5 * AltCm, 8000.0);
					const FVector UpL = (HerePos + Out * SideCm).GetSafeNormal();
					SlonkLand::FWaitForDetailTiles Wait;
					const double Ground = SlonkTerrain::SurfaceHeightCm(W.P, UpL);
					const FVector PosL = UpL * (R + Ground + AltCm);
					const FVector Pos = TT.TransformPositionNoScale(PosL);
					const FVector Up = TT.TransformVectorNoScale(UpL);
					FVector Fwd = TT.TransformVectorNoScale(HerePos - PosL);
					Fwd = (Fwd - Up * FVector::DotProduct(Fwd, Up)).GetSafeNormal();
					if (Fwd.IsNearlyZero()) { Fwd = FVector::CrossProduct(Up, FVector::ZAxisVector).GetSafeNormal(); }
					Movement->SetThrottle(0.0); Movement->Velocity = FVector::ZeroVector; Movement->AngularVelocity = FRotator::ZeroRotator;
					SetActorLocationAndRotation(Pos, FRotationMatrix::MakeFromXZ(Fwd, Up).ToQuat(), false, nullptr, ETeleportType::TeleportPhysics);
					Movement->SetTerrainFollow(AltCm);
					static const IConsoleVariable* HoldSpin = IConsoleManager::Get().FindConsoleVariable(TEXT("slonk.Planet.HoldSpin"));
					if (HoldSpin && HoldSpin->GetInt() == 0) { UE_LOG(LogTemp, Log, TEXT("Fauna goto herd: the world turns under the ship (slonk.Planet.HoldSpin 0); the ship rides the ground with it")); }
					const double Speed = SlonkFauna::HerdSpeedCmS(G, Now) / 100.0;
					const double U = FMath::Fmod(FMath::Fmod(Now, SlonkFauna::ClockPeriodSec) + SlonkFauna::ClockPeriodSec, SlonkFauna::ClockPeriodSec);
					const double InCycle = FMath::Fmod(U, G.CycleSec);
					const double ToWalk = InCycle < G.WalkA ? G.WalkA - InCycle : G.CycleSec - InCycle + G.WalkA;
					UE_LOG(LogTemp, Log, TEXT("Fauna goto herd on %s: %d walkers of %.1f m (%016llx) %.1f km from the search's start, %s (%.1f m/s; it next sets off in %.0f s, trots %.0f s of each %.0f s); parked %.0f m off its side (%.0f m from it, its scare radius %.0f m below %.0f m), %.0f m up, facing it (nose.sun %.2f)%s"),
						*Planet->GetDisplayName(), G.Members, G.SpanM, G.Id, FVector::Dist(G.Centre, From) * R / 1e5, Speed > 1.8 ? TEXT("trotting") : (Speed > 0.05 ? TEXT("walking") : TEXT("grazing")),
						Speed, ToWalk, G.TrotB - G.TrotA, G.CycleSec, SideCm / 100.0, FVector::Dist(HerePos, PosL) / 100.0, HD.ScareRadiusCm / 100.0, HD.ScareAltitudeCm / 100.0,
						AltCm / 100.0, FVector::DotProduct(Fwd, Planet->GetStarDirection()),
						F->CanDrawHerds() ? TEXT("") : TEXT("; M_Fauna has no walker branch yet, so none is drawn"));
				}
				else
				{
					const double R = W.P.RadiusCm;
					const double Now = F->ClockSeconds();
					// Far enough along its path that the group is not startled the moment the ship comes.
					const double AheadCm = 1.6 * SlonkFauna::KindDesc(Kind).ScareRadiusCm;
					const SlonkFauna::FFaunaPose Here = SlonkFauna::PathAt(G, R, Now);
					const SlonkFauna::FFaunaPose Ahead = SlonkFauna::PathAt(G, R, Now + AheadCm / FMath::Max(G.SpeedCmS, 100.0));
					const FVector UpL = Ahead.PosCm.GetSafeNormal();
					SlonkLand::FWaitForDetailTiles Wait;
					const double Ground = SlonkTerrain::SurfaceHeightCm(W.P, UpL);
					const FVector PosL = UpL * (R + Ground + AltCm);
					const FVector Pos = TT.TransformPositionNoScale(PosL);
					const FVector Up = TT.TransformVectorNoScale(UpL);
					FVector Fwd = TT.TransformVectorNoScale(Here.PosCm - Ahead.PosCm);
					Fwd = (Fwd - Up * FVector::DotProduct(Fwd, Up)).GetSafeNormal();
					if (Fwd.IsNearlyZero()) { Fwd = FVector::CrossProduct(Up, FVector::ZAxisVector).GetSafeNormal(); }
					Movement->SetThrottle(0.0); Movement->Velocity = FVector::ZeroVector; Movement->AngularVelocity = FRotator::ZeroRotator;
					SetActorLocationAndRotation(Pos, FRotationMatrix::MakeFromXZ(Fwd, Up).ToQuat(), false, nullptr, ETeleportType::TeleportPhysics);
					Movement->SetTerrainFollow(AltCm);
					// A world that keeps turning under the ship (slonk.Planet.HoldSpin 0) carries the flock off a little before the
					// ship rides the ground with it: the parking holds exactly with the world held.
					static const IConsoleVariable* HoldSpin = IConsoleManager::Get().FindConsoleVariable(TEXT("slonk.Planet.HoldSpin"));
					if (HoldSpin && HoldSpin->GetInt() == 0) { UE_LOG(LogTemp, Log, TEXT("Fauna goto: the world turns under the ship (slonk.Planet.HoldSpin 0), so the flock drifts off a little at first; set it to 1 for an exact parking")); }
					// The flock's height over the ground under it (the sea's surface over water), not under the ship.
					const double GroundUnder = SlonkTerrain::SurfaceHeightCm(W.P, Here.PosCm.GetSafeNormal());
					UE_LOG(LogTemp, Log, TEXT("Fauna goto %s on %s: a %s group of %d (%016llx, %.2f m span) %.1f km from the search's start, %.0f m over the ground; parked %.0f m ahead of it along its path (%.0f m from it, its scare radius %.0f m), %.0f m up, facing it (nose.sun %.2f)"),
						SlonkFauna::KindName(Kind), *Planet->GetDisplayName(), SlonkFauna::HabitatName(G.Habitat), G.Members, G.Id, G.SpanM, FVector::Dist(G.Centre, From) * R / 1e5,
						(Here.PosCm.Size() - R - GroundUnder) / 100.0, AheadCm / 100.0, FVector::Dist(Here.PosCm, PosL) / 100.0, SlonkFauna::KindDesc(Kind).ScareRadiusCm / 100.0,
						AltCm / 100.0, FVector::DotProduct(Fwd, Planet->GetStarDirection()));
				}
			}
		}
		if (F && F->IsConfigured())
		{
			// A setting just changed is taken at once (the motes on the terrain's chunks with it), so the line reads the
			// settings as they now stand rather than as the last frame had them.
			const SlonkScatter::FMoteSettings MotesBefore = Planet->Terrain ? Planet->Terrain->MoteBuildSettings() : SlonkScatter::FMoteSettings();
			F->RefreshWorld();
			// A change that moved the motes let go of the chunks carrying them; if the planet chose its chunks this frame
			// before the ship's tick, that choice still has them, so choose again and their parents show this frame (no
			// hole). Only then, and only on a terrain the planet draws and updates now: a command that moved no mote (a
			// status, or a goto, which has just moved the ship while the camera is still last frame's) leaves the choosing
			// to the planet's next tick.
			APlayerController* VPC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
			if (VPC && Planet->Terrain && Planet->HasTerrain() && !Planet->IsBeyondHorizon() && !MotesBefore.SamePlacement(Planet->Terrain->MoteBuildSettings()))
			{
				FVector ViewLoc; FRotator ViewRot;
				VPC->GetPlayerViewPoint(ViewLoc, ViewRot);
				const APawn* VP = VPC->GetPawn();
				Planet->Terrain->UpdateView(ViewLoc, VP ? VP->GetActorLocation() : ViewLoc);
			}
			const FString Line = FString::Printf(TEXT("Fauna on %s: %s"), *Planet->GetDisplayName(), *F->Describe());
			UE_LOG(LogTemp, Log, TEXT("%s"), *Line);
			ScreenMessage(Line, FColor::Cyan);
		}
	}
	else if (Op == TEXT("terrain") && Movement && ArgStr(1) == TEXT("param") && Args.Num() > 3)
	{
		// terrain param <name> <value>: a scalar of the ground's material on the world below (CanopyShade, for tuning).
		APlanetBody* Planet = Cast<APlanetBody>(Movement->GroundBody.Get());
		if (UPlanetTerrainComponent* T = Planet ? Planet->Terrain.Get() : nullptr) { T->SetScalarParameter(FName(*Args[2]), Arg(3, 0.f)); UE_LOG(LogTemp, Log, TEXT("Terrain %s = %.3f"), *Args[2], Arg(3, 0.f)); }
	}
	else if (Op == TEXT("planetspin") && Movement)
	{
		// planetspin <deg/s>: the spin of the world below, or with none below the nav target (a measurement aid: what its
		// turning costs each frame; 0 holds a world still from orbit, to watch its weather move over its ground). With
		// slonk.Planet.HoldSpin 1 the world holds it while you are near its surface.
		APlanetBody* Spun = Cast<APlanetBody>(Movement->GroundBody.Get());
		if (!Spun)
		{
			FNavObject Info;
			if (AStarshipHUD* H = PlayerHUD()) { if (H->GetNavTargetInfo(Info)) { Spun = Cast<APlanetBody>(Info.Actor); } }
		}
		if (APlanetBody* Planet = Spun)
		{
			Planet->SpinDegPerSec = Arg(1, 0.f);
			UE_LOG(LogTemp, Log, TEXT("%s spins %.4f deg/s%s"), *Planet->GetDisplayName(), Planet->SpinDegPerSec,
				Planet->IsSpinHeld() ? TEXT(" (held while you are near its surface: slonk.Planet.HoldSpin 0 to let it turn)") : TEXT(""));
			// Its climate stays laid about the star's bearing, so turned it carries the baked side and the night's ice away
			// from where the star stands.
			if (Planet->IsTidallyLocked() && !FMath::IsNearlyZero(Planet->SpinDegPerSec))
			{
				UE_LOG(LogTemp, Warning, TEXT("%s is tidally locked: turning it moves its climate off the star (the day side's heat and the night's ice turn with the ground)"), *Planet->GetDisplayName());
			}
		}
	}
	else if (Op == TEXT("terrain") && Movement)
	{
		if (const APlanetBody* Planet = Cast<APlanetBody>(Movement->GroundBody.Get()))
		{
			const UPlanetTerrainComponent* T = Planet->Terrain;
			const FVector Local = T ? T->GetComponentTransform().InverseTransformPositionNoScale(GetActorLocation()) : FVector::ZeroVector;
			UE_LOG(LogTemp, Log, TEXT("Terrain %s: visible %d built %d pending+inflight %d deepest %d parked %d  ground %.1f m  altitude %.1f m  (%s dist %.1f km R %.1f km spin %.4f local %.6f %.6f %.6f)"), *Planet->GetDisplayName(),
				T ? T->GetVisibleChunkCount() : -1, T ? T->GetBuiltChunkCount() : -1, T ? T->GetPendingBuildCount() : -1, T ? T->GetDeepestVisibleDepth() : -1, T ? T->GetParkedChunkCount() : -1,
				Movement->GroundHeightCm / 100.0, Movement->AltitudeAGLCm / 100.0, *Planet->GetName(), FVector::Dist(GetActorLocation(), Planet->GetActorLocation()) / 1e5, Planet->GetRadiusCm() / 1e5, Planet->SpinDegPerSec,
				Local.GetSafeNormal().X, Local.GetSafeNormal().Y, Local.GetSafeNormal().Z);
		}
		else { UE_LOG(LogTemp, Log, TEXT("Terrain: no planet within 1.5 radii")); }
	}
	else if (Op == TEXT("orbit"))
	{
		const FString Mode = ArgStr(1);
		if (Mode == TEXT("on")) { SetOrbitHold(true); }
		else if (Mode == TEXT("off")) { SetOrbitHold(false); }
		else { ToggleOrbitHold(); }
	}
	else if (Op == TEXT("shake")) { AddCameraShake(Arg(1, 1.f)); }
	else if (Op == TEXT("tractor")) { ToggleTractorBeam(); }
	else if (Op == TEXT("shipwarp"))
	{
		// shipwarp [km] [far]: send the nearest (or farthest) patrolling ship to warp, to another station or, with a
		// distance, to a point that far ahead of this ship and two lengths to starboard (debug / demo).
		const bool bFar = ArgStr(2) == TEXT("far") || ArgStr(1) == TEXT("far");
		AProceduralStarship* Best = nullptr;
		double BestD = bFar ? -1.0 : 1e300;
		for (TActorIterator<AProceduralStarship> It(GetWorld()); It; ++It)
		{
			if (It->IsInWarp() || It->IsDying()) { continue; }
			const double D = FVector::DistSquared(It->GetActorLocation(), GetActorLocation());
			if (bFar ? D > BestD : D < BestD) { BestD = D; Best = *It; }
		}
		const float Km = Arg(1, 0.f);
		if (Best && Km > 0.f)
		{
			Best->WarpTo(GetActorLocation() + GetActorForwardVector() * Km * 1.0e5 + GetActorRightVector() * GetShipLengthCm() * 2.f);
		}
		else if (Best)
		{
			Best->WarpToRandomStation();
		}
	}
	else if (Op == TEXT("cscale")) { WarpVisualLightSpeedScale = FMath::Clamp(Arg(1, 1.f), 1e-7f, 1.f); }
	else if (Op == TEXT("hit"))
	{
		// Test: flare the shields as if struck from the left.
		FPointDamageEvent E(Arg(1, 15.f), FHitResult(), -GetActorRightVector(), nullptr);
		E.HitInfo.ImpactPoint = GetActorLocation() + GetActorRightVector() * ShipWidthMeters * 60.f;
		TakeDamage(Arg(1, 15.f), E, nullptr, nullptr);
	}
	else if (Op == TEXT("hitblast"))
	{
		// Test: hitblast <x> <y> <z> [damage]: a radial damage event with its origin at a pawn-space point, as a torpedo
		// bursting off the hull delivers; no contact in it, so the mark must be placed by the hull's box.
		// The engine's radial damage, finding nothing in the way, fakes its hit at the component's centre and then
		// scales the damage by the distance from the blast to that centre: a hull three hundred metres long takes
		// nothing from a burst off its rim. The test hit mirrors the fake and sets the minimum damage to the full figure.
		FRadialDamageEvent E;
		E.Origin = GetActorTransform().TransformPosition(FVector(Arg(1, 0.f), Arg(2, 0.f), Arg(3, 0.f)));
		E.Params = FRadialDamageParams(Arg(4, 60.f), Arg(4, 60.f), 0.f, 6000.f, 1.f);
		FHitResult Fake; Fake.Init(E.Origin, CollisionBox ? CollisionBox->Bounds.Origin : GetActorLocation());
		Fake.Component = CollisionBox; Fake.HitObjectHandle = FActorInstanceHandle(this);
		E.ComponentHits.Add(Fake);
		TakeDamage(Arg(4, 60.f), E, nullptr, nullptr);
	}
	else if (Op == TEXT("torpedoin"))
	{
		// Test: torpedoin [damage] [km]: an unowned torpedo launched from ahead and to port, homing on us, so the
		// torpedo's own damage path against a starship can be watched (the Borg's torpedoes take this road).
		if (UWorld* World = GetWorld())
		{
			const double Km = Arg(2, 3.f);
			const FVector From = GetActorLocation() + (GetActorForwardVector() * 0.8 - GetActorRightVector() * 0.6).GetSafeNormal() * Km * 1e5;
			const FVector Dir = (GetActorLocation() - From).GetSafeNormal();
			FActorSpawnParameters P;
			P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			if (APhotonTorpedo* T = World->SpawnActorDeferred<APhotonTorpedo>(APhotonTorpedo::StaticClass(), FTransform(Dir.Rotation(), From), nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
			{
				T->Damage = Arg(1, 20.f);
				UGameplayStatics::FinishSpawningActor(T, FTransform(Dir.Rotation(), From));
				T->Launch(Dir, 0.0, this, Dir);
				UE_LOG(LogTemp, Log, TEXT("Torpedo inbound from %.1f km"), Km);
			}
		}
	}
	else if (Op == TEXT("hitblind"))
	{
		// Test: damage with no place to it, as the crush of an atmosphere arrives; the whole grid bears it.
		TakeDamage(Arg(1, 15.f), FDamageEvent(), nullptr, nullptr);
	}
	else if (Op == TEXT("jump"))
	{
		// jump [radii] [degrees]: to the nav target; dev, that many of a star's radii off it (else 1.5), that far
		// above the planets' plane (approaching from the ship's own bearing round it).
		AStarshipHUD* H = PlayerHUD();
		FNavObject Info;
		if (Args.Num() > 1 && H && H->GetNavTargetInfo(Info) && Info.Actor)
		{
			const FVector T = Info.Actor->GetActorLocation();
			// (jump <radii> <degrees> axis: the degrees above the star's own equator instead, its disk's plane: a young
			// star's axis is tipped anyhow, so from the planets' plane its disk may be seen edge-on.)
			const AStarBody* AxisStar = ArgStr(3) == TEXT("axis") ? Cast<AStarBody>(Info.Actor) : nullptr;
			const FVector Pole = AxisStar ? AxisStar->GetActorUpVector() : FVector::UpVector;
			FVector Flat = GetActorLocation() - T;
			// (jump <radii> <degrees> sun|night|dusk, to a world: from its day side with the sun behind, from its night
			// side, or from over its terminator, to see its weather by day, its lightning by night, or both. And low
			// [degrees]: over its day side where the sun stands that many degrees up, 8 by default, to see what its
			// low light picks out and the shadows it casts.)
			if (const APlanetBody* World = Cast<APlanetBody>(Info.Actor))
			{
				const FVector Sun = World->GetStarDirection();
				if (ArgStr(3) == TEXT("sun")) { Flat = Sun; }
				else if (ArgStr(3) == TEXT("night")) { Flat = -Sun; }
				else if (ArgStr(3) == TEXT("dusk")) { Flat = FVector::CrossProduct(Pole, Sun); }
				else if (ArgStr(3) == TEXT("low"))
				{
					// (The bearing round the pole, toward the dusk side, that gives the sun that height at the latitude the
					// ship is put at, the degrees over the plane: from the plane's bearing alone it stood that high only on
					// the equator, 4 degrees for 8 asked at 60.)
					const double Up = FMath::DegreesToRadians(FMath::Clamp((double)Arg(4, 8.f), 0.0, 90.0));
					const double Lat = FMath::DegreesToRadians((double)Arg(2, 0.f));
					const double Sz = FVector::DotProduct(Pole, Sun);
					FVector Sp = Sun - Pole * Sz;
					const double SpLen = Sp.Size();
					Sp = SpLen > 1.0e-6 ? Sp / SpLen : FVector::CrossProduct(Pole, FVector::RightVector).GetSafeNormal();
					const double CosL = FMath::Clamp((FMath::Sin(Up) - FMath::Sin(Lat) * Sz) / FMath::Max(FMath::Cos(Lat) * SpLen, 1.0e-6), -1.0, 1.0);
					Flat = Sp * CosL + FVector::CrossProduct(Pole, Sp).GetSafeNormal() * FMath::Sqrt(FMath::Max(1.0 - CosL * CosL, 0.0));
				}
			}
			Flat -= Pole * FVector::DotProduct(Flat, Pole);
			Flat = Flat.IsNearlyZero() ? FVector::CrossProduct(Pole, FVector::RightVector).GetSafeNormal() : Flat.GetSafeNormal();
			const double E = FMath::DegreesToRadians((double)Arg(2, 0.f));
			SetActorLocation(T + (Flat * FMath::Cos(E) + Pole * FMath::Sin(E)) * (Info.RadiusCm * 1000.0));
			const float Was = StarJumpStandoffRadii;
			StarJumpStandoffRadii = Arg(1, 1.5f);
			JumpToActor(Info.Actor, Info.RadiusCm, StarJumpStandoffRadii);
			StarJumpStandoffRadii = Was;
			if (const APlanetBody* World = Cast<APlanetBody>(Info.Actor))
			{
				// A jump to a world parks on its terminator (JumpToActor); sun, night and dusk put the ship back on the
				// bearing asked for, as far off, facing the world.
				// (The jump rebased the world on the ship: the world is where it is now, not where it was.)
				const FVector Now = World->GetActorLocation();
				if (ArgStr(3) == TEXT("sun") || ArgStr(3) == TEXT("night") || ArgStr(3) == TEXT("dusk") || ArgStr(3) == TEXT("low"))
				{
					// (Low, over a giant's deck as close as a hundredth of a radius: the others, and any world with ground (its
					// mountains may stand over 1.01), not under 1.05.)
					const double Dist = Info.RadiusCm * FMath::Max((double)Arg(1, 1.5f), ArgStr(3) == TEXT("low") && World->IsGiant() ? 1.01 : 1.05);
					const FVector Loc = Now + (Flat * FMath::Cos(E) + Pole * FMath::Sin(E)) * Dist;
					SetActorLocationAndRotation(Loc, (Now - Loc).Rotation(), false, nullptr, ETeleportType::TeleportPhysics);
					if (UFloatingOriginComponent* Origin = ASlonkGameMode::FindFloatingOrigin(GetWorld())) { Origin->ShiftWorld(-GetActorLocation()); }
				}
				const FVector There = World->GetActorLocation();
				const FVector Off = (GetActorLocation() - There).GetSafeNormal();
				UE_LOG(LogTemp, Log, TEXT("jump: %.2f radii off %s, the sun %.0f degrees from the ship's bearing off it, the ship facing %.0f degrees from it"),
					FVector::Dist(GetActorLocation(), There) / FMath::Max((double)Info.RadiusCm, 1.0), *World->GetDisplayName(),
					FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(Off, World->GetStarDirection()), -1.0, 1.0))),
					FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(GetActorForwardVector(), -Off), -1.0, 1.0))));
			}
			// (jump <radii> <degrees> pair: then facing the middle of a close pair, to see both.)
			const AStarBody* SB = Cast<AStarBody>(Info.Actor);
			if (ArgStr(3) == TEXT("pair") && SB && SB->Partner)
			{
				const FVector Mid = (SB->GetActorLocation() + SB->Partner->GetActorLocation()) * 0.5;
				SetActorRotation((Mid - GetActorLocation()).Rotation());
			}
		}
		else { JumpToNavTarget(); }
	}
	else if (Op == TEXT("star") && ArgStr(1) == TEXT("young"))
	{
		// star young: dev, the nearest star made young (its disk and jets), to see them without travelling to one.
		AStarBody* Best = nullptr; double BestD = TNumericLimits<double>::Max();
		for (TActorIterator<AStarBody> It(GetWorld()); It; ++It) { const double D = FVector::DistSquared(It->GetActorLocation(), GetActorLocation()); if (D < BestD) { BestD = D; Best = *It; } }
		// (star young <degrees> [disk AU]: its axis tipped that far, so its disk is not seen edge-on from the planets'
		// plane; and its disk that wide, its jets half again as long, to see it from outside.)
		if (Best)
		{
			Best->bYoung = true; Best->Activity = 1.f;
			if (Args.Num() > 2) { Best->SetActorRotation(FRotator(Arg(2, 0.f), 0.f, 0.f)); }
			if (Args.Num() > 3) { Best->DiskOuterAu = FMath::Max(Arg(3, 4.f), 0.05f); Best->JetLengthAu = Best->DiskOuterAu * 1.5f; }
			Best->ApplyAppearance();
		}
	}
	else if (Op == TEXT("star") && ArgStr(1) == TEXT("shell"))
	{
		// star shell [lobes 0..1] [radius AU] [degrees]: dev, the nearest star in a planetary nebula, round or lobed,
		// its axis tipped that far.
		AStarBody* Best = nullptr; double BestD = TNumericLimits<double>::Max();
		for (TActorIterator<AStarBody> It(GetWorld()); It; ++It) { const double D = FVector::DistSquared(It->GetActorLocation(), GetActorLocation()); if (D < BestD) { BestD = D; Best = *It; } }
		if (Best)
		{
			Best->bShell = true;
			Best->ShellLobes = FMath::Clamp(Arg(2, 0.f), 0.f, 1.f);
			if (Args.Num() > 3) { Best->ShellRadiusAu = FMath::Max(Arg(3, 100.f), 0.1f); }
			if (Args.Num() > 4) { Best->SetActorRotation(FRotator(Arg(4, 0.f), 0.f, 0.f)); }
			Best->ApplyAppearance();
			FVector ViewLoc; FRotator ViewRot;
			if (APlayerController* PC = Cast<APlayerController>(GetController())) { PC->GetPlayerViewPoint(ViewLoc, ViewRot); } else { ViewLoc = GetActorLocation(); }
			UE_LOG(LogTemp, Log, TEXT("Star %s: a shell %.2f AU across it, lobes %.2f; the view %.3f AU from it"), *Best->StarName, Best->ShellRadiusAu, Best->ShellLobes,
				FVector::Dist(ViewLoc, Best->GetActorLocation()) / 1.495978707e13);
		}
	}
	else if (Op == TEXT("star") && ArgStr(1) == TEXT("pair"))
	{
		// star pair [tide]: dev, the nearest star a close pair's donor, a white dwarf going round it at the separation
		// where it fills its Roche lobe, an accretion disk fed from it.
		AStarBody* Best = nullptr; double BestD = TNumericLimits<double>::Max();
		for (TActorIterator<AStarBody> It(GetWorld()); It; ++It) { const double D = FVector::DistSquared(It->GetActorLocation(), GetActorLocation()); if (D < BestD) { BestD = D; Best = *It; } }
		if (Best && !Best->Partner)
		{
			const double Sep = Best->GetRadiusCm() / 0.36;
			const FVector CLoc = Best->GetActorLocation() + FVector(Sep, 0.0, 0.0);
			AStarBody* C = GetWorld()->SpawnActorDeferred<AStarBody>(AStarBody::StaticClass(), FTransform(CLoc), nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
			if (C)
			{
				FRandomStream R(7);
				C->StarName = Best->StarName + TEXT(" B");
				AStarSystem::ApplyStarClass(C, EStarClass::WhiteDwarf, R);
				C->bAccreting = true; C->Partner = Best; C->OrbitRadiusCm = Sep;
				C->OrbitPeriodS = (float)(2.0 * PI * FMath::Sqrt(Sep * Sep * Sep / (1.5 * 1.327e26)));
				C->FinishSpawning(FTransform(CLoc));
				if (AStarSystem* Sys = AStarSystem::Nearest(GetWorld(), Best->GetActorLocation())) { Sys->Adopt(C); }
				Best->Partner = C;
				UE_LOG(LogTemp, Log, TEXT("Star %s: a close pair, separation %.0f km, period %.1f h"), *Best->StarName, Sep / 1.0e5, C->OrbitPeriodS / 3600.f);
			}
		}
		if (Best) { Best->Tide = FMath::Clamp(Arg(2, 0.4f), 0.f, 1.f); Best->ApplyAppearance(); }
	}
	else if (Op == TEXT("farprims"))
	{
		// farprims: dev, the primitives with a render proxy past twice the render horizon (whose place the GPU's large
		// world coordinates cannot hold), by class and owner.
		int32 N = 0;
		for (TObjectIterator<UPrimitiveComponent> It; It; ++It)
		{
			UPrimitiveComponent* P = *It;
			if (!P || P->GetWorld() != GetWorld() || !P->IsRegistered() || !P->SceneProxy) { continue; }
			const double D = P->GetComponentLocation().GetAbsMax();
			if (D <= SlonkMaterials::RenderHorizonCm * 2.0) { continue; }
			if (++N <= 30)
			{
				UE_LOG(LogTemp, Log, TEXT("farprims: %s %s on %s at %.3g cm (visible %d, owner hidden %d)"), *P->GetClass()->GetName(), *P->GetName(), *GetNameSafe(P->GetOwner()), D,
					P->IsVisible() ? 1 : 0, P->GetOwner() && P->GetOwner()->IsHidden() ? 1 : 0);
			}
		}
		// Lights build GPU matrices of their own (their scene info is not a primitive's): any with scene info out there too.
		for (TObjectIterator<ULightComponent> It; It; ++It)
		{
			ULightComponent* Lc = *It;
			if (!Lc || Lc->GetWorld() != GetWorld() || !Lc->IsRegistered() || !Lc->SceneProxy) { continue; }
			const double D = Lc->GetComponentLocation().GetAbsMax();
			if (D <= SlonkMaterials::RenderHorizonCm * 2.0) { continue; }
			if (++N <= 40)
			{
				UE_LOG(LogTemp, Log, TEXT("farprims: light %s %s on %s at %.3g cm (visible %d, owner hidden %d)"), *Lc->GetClass()->GetName(), *Lc->GetName(), *GetNameSafe(Lc->GetOwner()), D,
					Lc->IsVisible() ? 1 : 0, Lc->GetOwner() && Lc->GetOwner()->IsHidden() ? 1 : 0);
			}
		}
		UE_LOG(LogTemp, Log, TEXT("farprims: %d in all"), N);
	}
	else if (Op == TEXT("ring"))
	{
		// ring [fraction across] [km above the plane] [degrees round] [degrees to look in]: dev, the ship placed in the nearest
		// ringed world's ring (0 its inner edge, 1 its outer), facing along it (the last turns the look in toward the world).
		APlanetBody* Best = nullptr; double BestD = TNumericLimits<double>::Max();
		for (TActorIterator<APlanetBody> It(GetWorld()); It; ++It)
		{
			if (!It->Style.bRings || !It->Body) { continue; }
			const double D = FVector::DistSquared(It->GetActorLocation(), GetActorLocation());
			if (D < BestD) { BestD = D; Best = *It; }
		}
		if (Best)
		{
			const double R = Best->GetRadiusCm();
			const double Across = FMath::Lerp((double)Best->Style.RingInner, (double)Best->Style.RingOuter, (double)FMath::Clamp(Arg(1, 0.5f), 0.f, 1.f)) * R;
			const double A = FMath::DegreesToRadians((double)Arg(3, 0.f));
			const FQuat Q = Best->Body->GetComponentQuat();
			const FVector At = Best->GetActorLocation() + Q.RotateVector(FVector(Across * FMath::Cos(A), Across * FMath::Sin(A), Arg(2, 2.f) * 1.0e5));
			const FVector Along = Q.RotateVector(FVector(-FMath::Sin(A), FMath::Cos(A), 0.0));
			const FVector In = (Best->GetActorLocation() - At).GetSafeNormal();
			const double Turn = FMath::DegreesToRadians((double)Arg(4, 0.f));
			const FVector Look = (Along * FMath::Cos(Turn) + In * FMath::Sin(Turn)).GetSafeNormal();
			if (WarpDrive && WarpDrive->IsWarpEngaged()) { WarpDrive->DisengageWarp(); }
			if (Movement) { Movement->SetThrottle(0.0); Movement->Velocity = FVector::ZeroVector; Movement->AngularVelocity = FRotator::ZeroRotator; Movement->SetWarp(false, 0.0); }
			SetActorLocationAndRotation(At, Look.Rotation(), false, nullptr, ETeleportType::TeleportPhysics);
			if (UFloatingOriginComponent* Origin = ASlonkGameMode::FindFloatingOrigin(GetWorld())) { Origin->ShiftWorld(-GetActorLocation()); }
			FreeLookAngles = FVector2D::ZeroVector;
			UE_LOG(LogTemp, Log, TEXT("ring: in %s's ring at %.2f R, %.1f km above its plane"), *Best->GetDisplayName(), Across / R, Arg(2, 2.f));
		}
	}
	else if (Op == TEXT("star") && ArgStr(1) == TEXT("hole"))
	{
		// star hole [suns] [disk radii] [degrees]: dev, the nearest star a black hole of that mass, its disk out to that
		// many Schwarzschild radii, its axis tipped that far.
		AStarBody* Best = nullptr; double BestD = TNumericLimits<double>::Max();
		for (TActorIterator<AStarBody> It(GetWorld()); It; ++It) { const double D = FVector::DistSquared(It->GetActorLocation(), GetActorLocation()); if (D < BestD) { BestD = D; Best = *It; } }
		if (Best)
		{
			Best->bBlackHole = true; Best->Activity = 0.f;
			Best->RadiusKm = 2.953f * FMath::Max(Arg(2, 10.f), 0.1f);
			Best->DiskOuterRs = FMath::Clamp(Arg(3, 30.f), 4.f, 200.f);
			Best->LensRadiusRs = FMath::Max(60.f, Best->DiskOuterRs * 1.6f);
			if (Args.Num() > 4) { Best->SetActorRotation(FRotator(Arg(4, 0.f), 0.f, 0.f)); }
			Best->ApplyAppearance();
			UE_LOG(LogTemp, Log, TEXT("Star %s: a black hole of %.1f suns, horizon %.0f km across, disk to %.0f km"), *Best->StarName, Best->GetMassSuns(), Best->RadiusKm * 2.f, Best->RadiusKm * Best->DiskOuterRs);
		}
	}
	else if (Op == TEXT("star") && ArgStr(1) == TEXT("cme"))
	{
		// star cme: an ejection now from the nearest star.
		AStarBody* Best = nullptr; double BestD = TNumericLimits<double>::Max();
		for (TActorIterator<AStarBody> It(GetWorld()); It; ++It) { const double D = FVector::DistSquared(It->GetActorLocation(), GetActorLocation()); if (D < BestD) { BestD = D; Best = *It; } }
		FVector ViewLoc; FRotator ViewRot;
		if (APlayerController* PC = Cast<APlayerController>(GetController())) { PC->GetPlayerViewPoint(ViewLoc, ViewRot); } else { ViewLoc = GetActorLocation(); }
		if (Best) { Best->TriggerEjectaSeenFrom(ViewLoc); }
	}
	else if (Op == TEXT("systems"))
	{
		// systems: list every star system with its distance.
		for (TActorIterator<AStarSystem> It(GetWorld()); It; ++It)
		{
			const double D = It->DistanceFrom(GetActorLocation());
			const FString Line = D > AStarSystem::LightYearCm * 0.01
				? FString::Printf(TEXT("%s: %d planets, %.2f ly"), *It->SystemName, It->Planets.Num(), D / AStarSystem::LightYearCm)
				: FString::Printf(TEXT("%s: %d planets, %.2f AU (here)"), *It->SystemName, It->Planets.Num(), D / AStarSystem::AuCm);
			UE_LOG(LogTemp, Log, TEXT("%s"), *Line);
			ScreenMessage(Line, FColor::Cyan, 12.f);
		}
	}
	else if (Op == TEXT("warpvis"))
	{
		const FString Mode = ArgStr(1);
		if (Mode == TEXT("classic")) { SetWarpVisualMode(EWarpVisualMode::Classic); }
		else if (Mode == TEXT("real") || Mode == TEXT("relativistic")) { SetWarpVisualMode(EWarpVisualMode::Relativistic); }
		else { ToggleWarpVisualMode(); }
	}
	else if (Op == TEXT("exec"))
	{
		// Everything after "exec" is a console command (e.g. "exec stat unit").
		FString Rest = Cmd.TrimStartAndEnd();
		Rest.RemoveFromStart(TEXT("exec"), ESearchCase::IgnoreCase);
		// The player's controller, or the first one when the player is out on foot or in the shuttle.
		APlayerController* PC = Cast<APlayerController>(GetController());
		if (!PC && GetWorld()) { PC = GetWorld()->GetFirstPlayerController(); }
		if (PC)
		{
			PC->ConsoleCommand(Rest.TrimStartAndEnd());
		}
	}
	else if (Op == TEXT("nav"))
	{
		if (APlayerController* PC = Cast<APlayerController>(GetController()))
		{
			if (AStarshipHUD* H = Cast<AStarshipHUD>(PC->GetHUD()))
			{
				const FString What = ArgStr(1);
				if (What == TEXT("next")) { H->CycleNavTarget(); }
				else if (What == TEXT("clear")) { H->ClearNavTarget(); }
				else if (What == TEXT("markers")) { H->ToggleNavMarkers(); }
				else if (What == TEXT("map")) { H->ToggleMinimap(); }
				else if (What == TEXT("target"))
				{
					// The rest of the line is the name, so "nav target Caerulea I" finds the moon and not the planet.
					FString Name; for (int32 i = 2; i < Args.Num(); ++i) { Name += (i > 2 ? TEXT(" ") : TEXT("")) + Args[i]; }
					const bool bFound = H->SetNavTargetByName(Name);
					UE_LOG(LogTemp, Log, TEXT("nav target %s: %s"), *Name, bFound ? TEXT("set") : TEXT("not found"));
					if (!bFound) { ScreenMessage(FString::Printf(TEXT("nav target: nothing called \"%s\" in range"), *Name), FColor::Orange); }
				}
				else if (What == TEXT("filter"))
				{
					// nav filter [all|stars|worlds|moons|stations|ships|nebulae]: bare cycles.
					if (Args.Num() < 3) { H->CycleNavFilter(); }
					else if (!H->SetNavFilterByName(ArgStr(2))) { ScreenMessage(TEXT("nav filter: all, stars, worlds, moons, stations, ships or nebulae"), FColor::Orange); }
				}
				else { ScreenMessage(TEXT("nav target <name> | nav next | nav clear | nav filter [kind] | nav markers | nav map"), FColor::Orange); }
			}
		}
	}
	else if (Op == TEXT("spacedock") && Movement)
	{
		// spacedock [<bay 1-3>] [<diameters out>]: for filming, before an entrance of the nearest Spacedock (or the nav target, if it
		// is one), in line with it and facing in; and spacedock in <seconds> [<diameters from its middle>]: in by the entrance she
		// lies before, slower the nearer the end, by the doors as they open to any ship. The station's turning is held from then on.
		AStarshipHUD* H = PlayerHUD();
		FNavObject To;
		ASpaceStation* Dock = H && H->GetNavTargetInfo(To) ? Cast<ASpaceStation>(To.Actor) : nullptr;
		if (Dock && Dock->GetBuiltStyle() != EStationStyle::Spacedock) { Dock = nullptr; }
		if (!Dock)
		{
			double Best = TNumericLimits<double>::Max();
			for (TActorIterator<ASpaceStation> It(GetWorld()); It; ++It)
			{
				const double D = FVector::DistSquared(It->GetActorLocation(), GetActorLocation());
				if (It->GetBuiltStyle() == EStationStyle::Spacedock && D < Best) { Best = D; Dock = *It; }
			}
		}
		if (!Dock) { ScreenMessage(TEXT("spacedock: there is none here"), FColor::Orange); }
		else
		{
			Dock->SpinDegPerSec = 0.f;
			const FTransform At(Dock->GetActorQuat(), Dock->GetActorLocation());
			const double Size = Dock->SizeCm;
			const auto Out = [&](int32 Bay) { return At.TransformVectorNoScale(SlonkDock::Bearing(Bay).Vector()); };
			if (ArgStr(1) == TEXT("in"))
			{
				int32 Bay = 0;
				const FVector Off = (GetActorLocation() - Dock->GetActorLocation()).GetSafeNormal();
				for (int32 i = 1; i < SlonkDock::Ports; ++i) { if (FVector::DotProduct(Out(i), Off) > FVector::DotProduct(Out(Bay), Off)) { Bay = i; } }
				TArray<FVector> Points;
				for (const double X : { 0.62, (double)SlonkDock::LeafX, (double)Arg(3, (float)SlonkDock::TransferX) })
				{
					Points.Add(At.TransformVectorNoScale(SlonkDock::LocalPoint(Bay, Size, FVector(X, 0.0, SlonkDock::Mid))));
				}
				// (Paced by the station's core at the height of the bays, the only thing in the way ahead.)
				UStarshipMovementComponent::FCruiseMark Core;
				Core.At = At.TransformVectorNoScale(FVector(0.0, 0.0, SlonkDock::Mid) * Size); Core.RadiusCm = 0.1 * Size; Core.Name = TEXT("the core");
				if (Movement->StartCruise(Dock, Points, { Core }, Arg(2, 30.f), false)) { SetAutopilot(0, 0.0, 0.f); }
			}
			else
			{
				const int32 Bay = FMath::Clamp((int32)Arg(1, 1.f), 1, SlonkDock::Ports) - 1;
				const FVector Loc = At.TransformPositionNoScale(SlonkDock::LocalPoint(Bay, Size, FVector(FMath::Max((double)Arg(2, 1.5f), 0.5), 0.0, SlonkDock::Mid)));
				SetAutopilot(0, 0.0, 0.f);
				Movement->EndScriptedFlight();
				Movement->SetThrottle(0.f);
				SetActorLocationAndRotation(Loc, FRotationMatrix::MakeFromXZ(-Out(Bay), At.GetUnitAxis(EAxis::Z)).Rotator(), false, nullptr, ETeleportType::TeleportPhysics);
				if (UFloatingOriginComponent* Origin = ASlonkGameMode::FindFloatingOrigin(GetWorld())) { Origin->ShiftWorld(-GetActorLocation()); }
				// (What each entrance faces, to choose one by: the light on it, and what stands behind the station from it.)
				const AStarBody* Star = nullptr; const APlanetBody* World = nullptr;
				double StarD = TNumericLimits<double>::Max(), WorldD = StarD;
				for (TActorIterator<AStarBody> It(GetWorld()); It; ++It) { const double D = FVector::Dist(It->GetActorLocation(), Dock->GetActorLocation()); if (D < StarD) { StarD = D; Star = *It; } }
				for (TActorIterator<APlanetBody> It(GetWorld()); It; ++It) { const double D = FVector::Dist(It->GetActorLocation(), Dock->GetActorLocation()); if (D < WorldD) { WorldD = D; World = *It; } }
				for (int32 i = 0; i < SlonkDock::Ports; ++i)
				{
					const auto Angle = [&](const AActor* A) { return A ? FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(Out(i), (A->GetActorLocation() - Dock->GetActorLocation()).GetSafeNormal()), -1.0, 1.0))) : -1.0; };
					UE_LOG(LogTemp, Log, TEXT("spacedock %s (%.1f km across), bay %d: faces %.0f degrees from the star, %.0f from %s"), *Dock->GetDisplayName(), Size / 1.0e5, i + 1, Angle(Star), Angle(World), World ? *World->GetDisplayName() : TEXT("nothing"));
				}
			}
		}
	}
	else if (Op == TEXT("sweep") && Scanner)
	{
		SensorSweep();
	}
	else if (Op == TEXT("meet"))
	{
		// meet <borg|stranger|a class or its people> [km] [degrees off the bow]: another ship, whenever one is wanted.
		const FString Who = ArgStr(1);
		const double Km = FMath::Clamp(Arg(2, 600.f), 5.f, 100000.f), Off = FMath::DegreesToRadians(Arg(3, 0.f));
		const FVector At = GetActorTransform().TransformPositionNoScale(FVector(FMath::Cos(Off), FMath::Sin(Off), 0.0) * Km * 1.0e5);
		// (The first class whose kind has the word in it, spaces and marks aside.)
		auto Plain = [](const FString& From) { FString To; for (TCHAR Ch : From.ToLower()) { if (FChar::IsAlnum(Ch)) { To += Ch; } } return To; };
		TOptional<EStarshipClass> Class;
		if (Who == TEXT("stranger")) { Class = EStarshipClass::Visitor; }
		for (int32 i = 1; !Class.IsSet() && !Plain(Who).IsEmpty() && i <= (int32)EStarshipClass::TellariteTug; ++i)
		{
			if (i != (int32)EStarshipClass::Visitor && Plain(SlonkWatch::KindOf((EStarshipClass)i)).Contains(Plain(Who))) { Class = (EStarshipClass)i; }
		}
		ASpaceVessel* Met = nullptr;
		FRandomStream Rng(FMath::Rand());
		for (TActorIterator<ASpaceTraffic> It(GetWorld()); It && !Met; ++It)
		{
			if (Who == TEXT("borg")) { Met = Cast<ASpaceVessel>(It->SpawnBorg(At, Rng)); }
			else if (Class.IsSet()) { Met = It->SpawnShip(*Class, At, Rng); }
		}
		if (Met) { UE_LOG(LogTemp, Log, TEXT("meet: %s at %.0f km, %.0f degrees off the bow"), *Met->GetDisplayName(), Km, FMath::RadiansToDegrees(Off)); }
		else { ScreenMessage(FString::Printf(TEXT("meet: nobody called \"%s\" (try borg, stranger, klingon, romulan, orion, andorian, vulcan, tellarite, freighter, or a class)"), *Who), FColor::Orange); }
	}
	else if (Op == TEXT("visitors"))
	{
		// visitors <on|off|now [class or people]|back>: the ships that come by of themselves; one at once; one that has met us before.
		TActorIterator<ASpaceTraffic> TrafficIt(GetWorld());
		ASpaceTraffic* Traffic = TrafficIt ? *TrafficIt : nullptr;
		if (Traffic && (ArgStr(1) == TEXT("on") || ArgStr(1) == TEXT("off"))) { Traffic->bVisitors = ArgStr(1) == TEXT("on"); }
		else if (Traffic)
		{
			FRandomStream Rng(FMath::Rand()); TOptional<EStarshipClass> Class; const FString Who = ArgStr(2);
			for (int32 i = 1; !Class.IsSet() && !Who.IsEmpty() && i <= (int32)EStarshipClass::TellariteTug; ++i) { if (SlonkWatch::KindOf((EStarshipClass)i).Contains(Who)) { Class = (EStarshipClass)i; } }
			const UStandingSubsystem* Standing = UStandingSubsystem::Get(this);
			const FShipMemory* Met = ArgStr(1) == TEXT("back") && Standing ? SlonkVisits::WhoComesBack(Standing->GetShips(), 1.0e9, FString(), false, Rng) : nullptr;
			const TOptional<FShipMemory> Kept = Met ? TOptional<FShipMemory>(*Met) : TOptional<FShipMemory>();
			if (ArgStr(1) == TEXT("back") && !Met) { ScreenMessage(TEXT("visitors: nobody has anything to say to us"), FColor::Orange); } else if (!Who.IsEmpty() && !Class.IsSet()) { ScreenMessage(FString::Printf(TEXT("visitors: no ship or people is called \"%s\""), *Who), FColor::Orange); } else { Traffic->CallVisitor(*this, Rng, Kept.GetPtrOrNull(), Class); }
		}
	}
	else if (Op == TEXT("standing"))
	{
		// standing [reset]: what the peoples think of us, and the ships that remember us.
		if (UStandingSubsystem* Standing = UStandingSubsystem::Get(this))
		{
			if (ArgStr(1) == TEXT("reset")) { Standing->Reset(); ScreenMessage(TEXT("Nobody remembers anything of us"), FColor::Orange); }
			for (int32 i = 1; i < (int32)SlonkPowers::EPower::Count; ++i) { const FName Key = SlonkPowers::KeyOf((SlonkPowers::EPower)i); UE_LOG(LogTemp, Log, TEXT("standing: %-10s %+.2f (at first %+.2f)"), *Key.ToString(), Standing->With(Key), SlonkPowers::FirstRegard(Key)); }
			for (const FShipMemory& M : Standing->GetShips()) { UE_LOG(LogTemp, Log, TEXT("standing: the %s, %s: %s, at %s, stardate %.1f; %+.2f%s"), *M.Name, *M.Power.ToString(), *M.Last, *M.System, M.Stardate, M.Regard, M.bLost ? TEXT(", lost") : TEXT("")); }
		}
	}
	else if (Op == TEXT("company") && Company)
	{
		// company [call|with|attack|hold|cover|go]: Starfleet called for help or for company; an order to all who are with us; or who they are.
		static const TCHAR* Orders[] = { TEXT("with"), TEXT("attack"), TEXT("hold"), TEXT("cover"), TEXT("go") }; int32 Order = INDEX_NONE;
		for (int32 i = 0; i < (int32)UE_ARRAY_COUNT(Orders); ++i) { if (ArgStr(1) == Orders[i]) { Order = i; } }
		if (ArgStr(1) == TEXT("call")) { Company->Call(); }
		TArray<AProceduralStarship*> Mates; for (const UFleetCompanyComponent::FMember& M : Company->GetMembers()) { if (M.Ship.IsValid()) { Mates.Add(M.Ship.Get()); } }
		if (Order != INDEX_NONE) { for (AProceduralStarship* M : Mates) { Company->Give(*M, (SlonkAid::EOrder)Order); } }
		for (const UFleetCompanyComponent::FMember& M : Company->GetMembers()) { UE_LOG(LogTemp, Log, TEXT("company: %s, %s, %.0f km off"), *M.Name, *Company->StateText(M), M.Ship.IsValid() ? FVector::Dist(M.Ship->GetActorLocation(), GetActorLocation()) / 1.0e5 : 0.0); }
		for (const UFleetCompanyComponent::FOffer& O : Company->Offers(Company->InNeed())) { UE_LOG(LogTemp, Log, TEXT("company: %s could be asked: answer %d, %.0f s"), O.Ship.IsValid() ? *O.Ship->GetDisplayName() : TEXT("?"), (int32)O.Reply.Answer, O.Seconds); }
	}
	else if (Op == TEXT("snare") && Snares)
	{
		// snare <shadow|lurk|call|off> [true|false]: somebody lies in wait for us, or calls, at once; true and false are whether harm is meant.
		// Or snare <callout|ask|accuse>, what we say to it; and with nothing after it, how it stands.
		static const TCHAR* Kinds[] = { TEXT(""), TEXT("shadow"), TEXT("lurk"), TEXT("call") }; const FString What = ArgStr(1);
		if (What == TEXT("off")) { Snares->Clear(); } else if (What == TEXT("callout")) { Snares->CallOut(); } else if (What == TEXT("ask")) { Snares->Prove(); } else if (What == TEXT("accuse")) { Snares->Accuse(); }
		for (int32 i = 1; i < (int32)UE_ARRAY_COUNT(Kinds); ++i)
		{
			if (What != Kinds[i]) { continue; }
			FRandomStream Rng(FMath::Rand()); Snares->Clear();
			if (!Snares->Set((SlonkSnare::EKind)i, Rng, ArgStr(2).IsEmpty() ? TOptional<bool>() : TOptional<bool>(ArgStr(2) != TEXT("false")))) { ScreenMessage(TEXT("snare: there is no place for one here (lurk wants a world within 50,000 km)"), FColor::Orange); }
		}
		UE_LOG(LogTemp, Log, TEXT("snare: %s; stage %d, %.0f s, suspicion %.2f, %.0f s since there was enough to go by. %s"), Snares->IsOn() ? TEXT("on") : TEXT("none"), (int32)Snares->Get().GetStage(), Snares->Get().GetAge(), Snares->Get().Suspicion(), Snares->Get().SinceFirst(), *Snares->Text());
	}
	else if (Op == TEXT("readings") && Readings)
	{
		// readings <probe|spy|wreck|rock|ground|ghost> [seed]: one is found near us at once. Or readings search; readings off, to have them thought of
		// again; readings reset, as if we had never found any; and with nothing after it, what there is.
		static const TCHAR* Kinds[] = { TEXT("probe"), TEXT("spy"), TEXT("wreck"), TEXT("rock"), TEXT("ground"), TEXT("ghost") }; const FString What = ArgStr(1);
		if (What == TEXT("off") || What == TEXT("reset")) { if (UReadingsSubsystem* Mind = What == TEXT("reset") ? UReadingsSubsystem::Get(this) : nullptr) { Mind->Reset(); } Readings->Clear(); } else if (What == TEXT("search")) { Readings->Begin(UReadingsComponent::EWork::Search, nullptr); }
		for (int32 i = 0; i < (int32)UE_ARRAY_COUNT(Kinds); ++i) { if (What == Kinds[i] && !Readings->Force((SlonkReadings::EKind)i, ArgStr(2).IsEmpty() ? FMath::Rand() : FCString::Atoi(*ArgStr(2)))) { ScreenMessage(TEXT("readings: there is no place for one here"), FColor::Orange); } }
		for (const UReadingsComponent::FHeld& H : Readings->GetAll()) { UE_LOG(LogTemp, Log, TEXT("readings: %s (%s) by %s, state %d, end %d, %.0f km from us"), *SlonkReadings::NameOf(H.T), *H.T.Key, H.World.IsValid() ? *H.World->GetDisplayName() : TEXT("nothing"), (int32)H.State, (int32)H.End, H.It.IsValid() ? FVector::Dist(H.It->GetActorLocation(), GetActorLocation()) / 1.0e5 : -1.0); }
	}
	else if (Op == TEXT("probe")) { if (USnareComponent* S = USnareComponent::Of(this)) { S->SendProbe(); } }
	else if (Op == TEXT("hail"))
	{
		// hail <greet|peace|standdown|withdraw|surrender>: said to whoever is first within hail.
		static const TCHAR* Words[] = { TEXT("greet"), TEXT("peace"), TEXT("standdown"), TEXT("withdraw"), TEXT("surrender") };
		const TArray<UShipConductComponent*> All = UShipConductComponent::InHail(*this); int32 Say = INDEX_NONE;
		for (int32 i = 0; i < (int32)UE_ARRAY_COUNT(Words); ++i) { if (ArgStr(1) == Words[i]) { Say = i; } }
		if (All.Num() == 0 || Say == INDEX_NONE) { ScreenMessage(All.Num() == 0 ? TEXT("hail: nobody can hear us") : TEXT("hail: greet, peace, standdown, withdraw or surrender"), FColor::Orange); }
		else
		{
			const float Odds = All[0]->OddsOf((SlonkMind::EHail)Say, UShipConductComponent::SkillOf(*this));
			const bool bTaken = UShipConductComponent::HailFrom(*this, *All[0], (SlonkMind::EHail)Say);
			UE_LOG(LogTemp, Log, TEXT("hail: %s to %s, odds %.2f: %s"), Words[Say], *All[0]->GetOwner()->GetActorNameOrLabel(), Odds, bTaken ? TEXT("taken") : TEXT("not taken"));
		}
	}
	else if (Op == TEXT("scan"))
	{
		// scan [stop]: the locked target, else the nav target; a landed craft surveys the ground.
		if (ArgStr(1) == TEXT("stop") || ArgStr(1) == TEXT("off")) { if (Scanner) { Scanner->Cancel(); } }
		else { ToggleScan(); }
	}
	else if (Op == TEXT("crew"))
	{
		HandleCrewCommand(Args);
	}
	else if (Op == TEXT("mission") || Op == TEXT("missions"))
	{
		HandleMissionCommand(Args);
	}
	else if (Op == TEXT("fleet"))
	{
		HandleFleetCommand(Args);
	}
	else if (Op == TEXT("chart"))
	{
		HandleChartCommand(Args);
	}
	else if (Op == TEXT("frontier"))
	{
		HandleFrontierCommand(Args);
	}
	else if (Op == TEXT("impact"))
	{
		HandleImpactCommand(Args);
	}
	else if (Op == TEXT("clock") || Op == TEXT("time"))
	{
		// clock [<scale>|up|down|status]: the game clock's scale (1..3600) and what holds it.
		UGameClockSubsystem* Clock = UGameClockSubsystem::Get(this);
		auto Say = [&](const FString& T, FColor C = FColor::Cyan) { ScreenMessage(T, C); UE_LOG(LogTemp, Log, TEXT("Clock: %s"), *T); };
		if (!Clock) { Say(TEXT("No clock"), FColor::Orange); }
		else
		{
			const FString A1 = ArgStr(1);
			if (A1 == TEXT("up")) { StepTimeScale(1); }
			else if (A1 == TEXT("down")) { StepTimeScale(-1); }
			else if (A1.IsNumeric()) { Clock->SetRequested(FCString::Atof(*A1)); StepTimeScale(0); }
			else
			{
				const FString Hold = Clock->HoldReason();
				Say(FString::Printf(TEXT("TIME %s in effect, %s asked%s%s; %.0f s of the world lived"), *UGameClockSubsystem::Format(Clock->GetScale()), *UGameClockSubsystem::Format(Clock->GetRequested()), Hold.IsEmpty() ? TEXT("") : TEXT(", held: "), *Hold, Clock->GetSeconds()), FColor::Cyan);
			}
		}
	}
	else if (Op == TEXT("science"))
	{
		// science [reset]: list the log on screen, or wipe it (testing).
		UScienceLogSubsystem* Log = GetGameInstance() ? GetGameInstance()->GetSubsystem<UScienceLogSubsystem>() : nullptr;
		if (!Log) {}
		else if (ArgStr(1) == TEXT("reset")) { Log->Reset(); ScreenMessage(TEXT("Science log reset"), FColor::Orange); }
		else
		{
			const TArray<FScanRecord>& Recs = Log->GetRecords();
			ScreenMessage(FString::Printf(TEXT("Science log: %d records, %d points, %s"), Recs.Num(), Log->TotalPoints(), *Log->RatingTitle()), FColor::Cyan, 15.f);
			for (int32 i = FMath::Max(0, Recs.Num() - 12); i < Recs.Num(); ++i)
			{
				const FScanRecord& R = Recs[i];
				ScreenMessage(FString::Printf(TEXT("   %-8s %s  +%d%s"), UScienceLogSubsystem::KindName(R.Kind), *R.Label, R.Total(), R.Discovery.IsEmpty() ? TEXT("") : *(TEXT("   ") + R.Discovery)), FColor::White, 15.f);
			}
		}
	}
	else if (Op == TEXT("ui"))
	{
		// ui menu | chart | science | controls | close: the LCARS panels, for scripts and the console.
		// The player may be on foot: the layer belongs to the player's controller, whoever it drives.
		AStarshipPlayerController* SPC = Cast<AStarshipPlayerController>(GetController());
		if (!SPC && GetWorld()) { SPC = Cast<AStarshipPlayerController>(GetWorld()->GetFirstPlayerController()); }
		USlonkUIRoot* UI = SPC ? SPC->GetUIRoot() : nullptr;
		const FString What = ArgStr(1);
		if (!UI) { ScreenMessage(TEXT("ui: no UI layer"), FColor::Orange); }
		else if (What == TEXT("menu")) { UI->TogglePanel(UMainMenuPanel::StaticClass()); }
		else if (What == TEXT("chart") || What == TEXT("map")) { UI->TogglePanel(UStarChartPanel::StaticClass()); }
		else if (What == TEXT("science")) { UI->TogglePanel(UScienceLogPanel::StaticClass()); }
		else if (What == TEXT("controls") || What == TEXT("help")) { UI->TogglePanel(UControlsPanel::StaticClass()); }
		else if (What == TEXT("settings")) { UI->TogglePanel(USettingsPanel::StaticClass()); }
		else if (What == TEXT("engineering") || What == TEXT("eng")) { UI->TogglePanel(UEngineeringPanel::StaticClass()); }
		else if (What == TEXT("tactical") || What == TEXT("tac")) { UI->TogglePanel(UTacticalPanel::StaticClass()); }
		else if (What == TEXT("hail")) { UI->TogglePanel(UHailPanel::StaticClass()); }
		else if (What == TEXT("medical") || What == TEXT("sickbay")) { UI->TogglePanel(UMedicalPanel::StaticClass()); }
		else if (What == TEXT("crew") || What == TEXT("roster"))
		{
			// ui crew [name]: the panel, opened on a person when one is named.
			if (Args.Num() > 2)
			{
				UCrewRosterSubsystem* Ros = GetGameInstance() ? GetGameInstance()->GetSubsystem<UCrewRosterSubsystem>() : nullptr;
				FString Name; for (int32 i = 2; i < Args.Num(); ++i) { Name += (Name.IsEmpty() ? TEXT("") : TEXT(" ")) + Args[i]; }
				const FCrewMember* M = Ros ? Ros->FindByName(Name) : nullptr;
				if (UCrewPanel* P = UI->PushMenu<UCrewPanel>()) { if (M) { P->Select(M->Id); } }
			}
			else { UI->TogglePanel(UCrewPanel::StaticClass()); }
		}
		else if (What == TEXT("missions") || What == TEXT("mission")) { UI->TogglePanel(UMissionPanel::StaticClass()); }
		else if (What == TEXT("msd") || What == TEXT("systems") || What == TEXT("damage")) { UI->TogglePanel(UMsdPanel::StaticClass()); }
		else if (What == TEXT("lift") || What == TEXT("turbolift")) { UI->TogglePanel(UTurboliftPanel::StaticClass()); }
		else if (What == TEXT("close")) { UI->CloseAll(); }
		else if (What == TEXT("view"))
		{
			// ui view plan|side: which drawing the open systems display shows (testing).
			UMsdPanel* Msd = Cast<UMsdPanel>(UI->TopMenu());
			if (Msd && Msd->GetDisplay()) { Msd->GetDisplay()->SetView(Args.IsValidIndex(2) && Args[2].StartsWith(TEXT("plan")) ? EMsdView::Plan : EMsdView::Elevation); }
			else { ScreenMessage(TEXT("ui view: open the systems display first"), FColor::Orange); }
		}
		else if (What == TEXT("select"))
		{
			// ui select <compartment name>: pick a compartment on the open systems display (testing).
			FString Name; for (int32 i = 2; i < Args.Num(); ++i) { Name += (i > 2 ? TEXT(" ") : TEXT("")) + Args[i]; }
			UMsdPanel* Msd = Cast<UMsdPanel>(UI->TopMenu());
			const bool bHit = Msd && Msd->GetDisplay() && Msd->GetDisplay()->SelectByName(Name);
			if (!bHit) { ScreenMessage(FString::Printf(TEXT("ui select: no compartment \"%s\" (is the systems display open?)"), *Name), FColor::Orange); }
		}
		else if (What == TEXT("key"))
		{
			// ui key <key>...: press keys on the top popup, else the top panel, by the engine's names for them (Down, Enter, One).
			for (int32 i = 2; i < Args.Num(); ++i)
			{
				// (Looked for each time: a key may open one, or shut it.)
				ULcarsPanel* Panel = Cast<ULcarsPanel>(UI->TopPopup());
				if (!Panel) { Panel = Cast<ULcarsPanel>(UI->TopMenu()); }
				if (!Panel) { break; }
				const FKey Key(*Args[i]);
				const bool bDone = Key.IsValid() && Panel->PressKey(Key);
				UE_LOG(LogTemp, Log, TEXT("ui key %s: %s, on \"%s\""), *Args[i], bDone ? TEXT("pressed") : TEXT("nothing"), *Panel->HeldName());
			}
		}
		else if (What == TEXT("click"))
		{
			// ui click <button label>: press a button on the top popup, else the top panel (testing).
			FString Label; for (int32 i = 2; i < Args.Num(); ++i) { Label += (i > 2 ? TEXT(" ") : TEXT("")) + Args[i]; }
			ULcarsPanel* Panel = Cast<ULcarsPanel>(UI->TopPopup());
			if (!Panel) { Panel = Cast<ULcarsPanel>(UI->TopMenu()); }
			const bool bHit = Panel && Panel->ClickButton(Label);
			UE_LOG(LogTemp, Log, TEXT("ui click \"%s\": %s"), *Label, bHit ? TEXT("pressed") : TEXT("no such button"));
			if (!bHit) { ScreenMessage(FString::Printf(TEXT("ui click: no button \"%s\""), *Label), FColor::Orange); }
		}
		else { ScreenMessage(TEXT("ui menu | chart | science | engineering | tactical | medical | msd | view plan|side | controls | settings | close | click <button>"), FColor::Orange); }
	}
	else if (Op == TEXT("hullprofile"))
	{
		// Dev: the hull's envelope by length, for placing compartments: X bin, Z min/max, |Y| max (cm).
		const int32 N = 40; const float L = GetShipLengthCm();
		TArray<float> Zmin, Zmax, Ymax; Zmin.Init(1e9f, N); Zmax.Init(-1e9f, N); Ymax.Init(0.f, N);
		for (const FVector& V : HullVerts)
		{
			const int32 B = FMath::Clamp((int32)((V.X + L * 0.5f) / L * N), 0, N - 1);
			Zmin[B] = FMath::Min(Zmin[B], (float)V.Z); Zmax[B] = FMath::Max(Zmax[B], (float)V.Z); Ymax[B] = FMath::Max(Ymax[B], (float)FMath::Abs(V.Y));
		}
		for (int32 b = 0; b < N; ++b) { UE_LOG(LogTemp, Log, TEXT("hullprofile %2d x=%6.0f z=[%6.0f %6.0f] |y|<=%6.0f"), b, -L * 0.5f + (b + 0.5f) * L / N, Zmin[b], Zmax[b], Ymax[b]); }
		UE_LOG(LogTemp, Log, TEXT("hullprofile verts %d tris %d"), HullVerts.Num(), HullTris.Num() / 3);
	}
	else if (Op == TEXT("hitat") && Systems)
	{
		// Dev: hitat <x> <y> <z> [damage]: a located hit at a pawn-space point, from outside along -point.
		const FVector Local(Arg(1, 0.f), Arg(2, 0.f), Arg(3, 0.f));
		const FVector World = GetActorTransform().TransformPosition(Local);
		FPointDamageEvent E(Arg(4, 60.f), FHitResult(), GetActorTransform().TransformVectorNoScale(-Local.GetSafeNormal()), nullptr);
		E.HitInfo.ImpactPoint = World;
		TakeDamage(Arg(4, 60.f), E, nullptr, nullptr);
	}
	else if (Op == TEXT("conduithit") && Systems)
	{
		// Dev drill: damage a single line without changing the equipment it feeds.
		EShipSystem Sys;
		const FString Side=ArgStr(2).ToLower();
		if (UShipSystemsComponent::ParseSystem(ArgStr(1),Sys) && (Side==TEXT("port") || Side==TEXT("starboard")))
		{
			Systems->DamageConduit(Sys,Side==TEXT("port") ? 0 : 1,Arg(3,1.f));
		}
		else { ScreenMessage(TEXT("conduithit <system> port|starboard <loss 0..1>"),FColor::Orange); }
	}
	else if (Op == TEXT("sysdamage") && Systems)
	{
		// Dev: sysdamage <system> <integrity 0..1>
		EShipSystem Sys;
		if (UShipSystemsComponent::ParseSystem(ArgStr(1), Sys)) { Systems->DevSetIntegrity(Sys, Arg(2, 0.f)); }
		else { ScreenMessage(TEXT("sysdamage shields|phasers|torpedoes|warp|impulse|sensors|life <0..1>"), FColor::Orange); }
	}
	else if (Op == TEXT("order") || Op == TEXT("alert"))
	{
		// order alert red | power shields | repair warp | balance | report: the captain's orders to the senior staff.
		TArray<FString> OrderArgs = Args;
		if (Op == TEXT("alert")) { OrderArgs.Insert(TEXT("order"), 0); }
		FString Reply;
		if (!Systems || !Systems->HandleOrder(OrderArgs, Reply)) { ScreenMessage(Reply.IsEmpty() ? TEXT("order: no ship systems") : Reply, FColor::Orange); }
	}
	else if (Op == TEXT("pointer"))
	{
		AStarshipPlayerController* PC = GetWorld() ? Cast<AStarshipPlayerController>(GetWorld()->GetFirstPlayerController()) : nullptr;
		if (const FString No = PC ? PC->PointerCommand(Args) : FString(TEXT("pointer: there is nobody to hold it")); !No.IsEmpty()) { ScreenMessage(No, FColor::Orange); }
	}
#if WITH_DEV_AUTOMATION_TESTS
	else if (Op == TEXT("crewprefs") && Args.Num() == 3)
	{
		if (auto* Prefs = GetGameInstance()->GetSubsystem<USlonkSettingsSubsystem>())
		{
			const int32 Mode = FCString::Atoi(*Args[1]);
			const int32 Percent = FCString::Atoi(*Args[2]);
			if (Args[1].IsNumeric() && Mode >= 0 && Mode <= 3 && Percent >= 85 && Percent <= 130)
			{
				Prefs->SetReports(ECrewReports(Mode));
				Prefs->SetSpeechPercent(Percent);
				UE_LOG(LogTemp, Log, TEXT("CrewPrefs reports=%d pace=%d"), Mode, Percent);
			}
		}
	}
	else if (Op == TEXT("bridgecue") && Systems && Args.Num() == 2)
	{
		extern void RunBridgeCue(UShipSystemsComponent*, int32);
		RunBridgeCue(Systems, FCString::Atoi(*Args[1]));
	}
#endif
	else if (Op == TEXT("say"))
	{
		// say hail the Long Haul | say twenty degrees to port | say ahead one quarter: an order in the captain's own words.
		SlonkOrders::Hear(*this, FString::Join(TArrayView<const FString>(Args).RightChop(1), TEXT(" ")));
	}
	else if (Op == TEXT("voice"))
	{
		// voice off | held | always: whether orders are taken by voice. voice play <file.wav>: a recording, as if it had just been said. voice yes | no.
		AStarshipPlayerController* PC = Cast<AStarshipPlayerController>(GetController()); UCaptainsVoice* V = PC ? PC->GetVoice() : nullptr; USlonkSettingsSubsystem* Set = GetGameInstance() ? GetGameInstance()->GetSubsystem<USlonkSettingsSubsystem>() : nullptr;
		const FString What = Args.IsValidIndex(1) ? Args[1].ToLower() : FString(); const int32 How = What == TEXT("off") ? 0 : What == TEXT("held") ? 1 : What == TEXT("always") ? 2 : -1;
		if (!V || !Set) { ScreenMessage(TEXT("voice: there is nobody to speak"), FColor::Orange); }
		else if (How >= 0) { Set->SetVoice((EVoiceOrders)How); }
		else if (What == TEXT("yes") || What == TEXT("no")) { V->Answer(What == TEXT("yes")); }
		else if (What == TEXT("play") && Args.Num() > 2) { if (!V->Play(FString::Join(TArrayView<const FString>(Args).RightChop(2), TEXT(" ")))) { ScreenMessage(TEXT("voice: cannot play that (a .wav of 16 bits)"), FColor::Orange); } }
		else { ScreenMessage(TEXT("ship voice off | held | always | play <file.wav> | yes | no"), FColor::Orange); }
	}
	else if (Op == TEXT("help"))
	{
		// (A page of the controls panel, where there is room to read them; and the log, which the console shows.)
		for (const TCHAR* L : ConsoleHelp()) { UE_LOG(LogTemp, Display, TEXT("%s"), L); }
		AStarshipPlayerController* SPC = Cast<AStarshipPlayerController>(GetController());
		if (!SPC && GetWorld()) { SPC = Cast<AStarshipPlayerController>(GetWorld()->GetFirstPlayerController()); }
		if (USlonkUIRoot* UI = SPC ? SPC->GetUIRoot() : nullptr)
		{
			UI->CloseAll();
			if (UControlsPanel* P = UI->PushMenu<UControlsPanel>()) { P->ShowPage(UControlsPanel::Commands); }
		}
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("Starship debug command not understood: %s"), *Cmd);
		ScreenMessage(FString::Printf(TEXT("ship: \"%s\" not understood (ship help)"), *Args[0]), FColor::Orange);
	}
}

void AStarshipPawn::ToggleScan()
{
	if (!Scanner) { return; }
	if (Scanner->IsBusy())
	{
		Scanner->Cancel();
		return;
	}
	FString Reason;
	bool bOk = false;
	if (Movement && Movement->bLanded)
	{
		bOk = Scanner->BeginSurfaceSurvey(Cast<APlanetBody>(Movement->GroundBody.Get()), Reason);
	}
	else
	{
		// The weapons lock first, else the nav target, as the tractor beam does.
		AActor* Candidate = Weapons ? Weapons->LockedTarget.Get() : nullptr;
		FString Label = Candidate ? Candidate->GetActorNameOrLabel() : FString();
		if (const ASpaceVessel* V = Cast<ASpaceVessel>(Candidate)) { Label = V->GetDisplayName(); }
		if (const ASpaceTarget* Tg = Cast<ASpaceTarget>(Candidate)) { Label = Tg->GetDisplayName(); }
		if (!Candidate)
		{
			if (AStarshipHUD* H = PlayerHUD())
			{
				FNavObject Info;
				if (H->GetNavTargetInfo(Info)) { Candidate = Info.Actor; Label = Info.Label; }
				// (The record goes by a ship's own name, whatever she is called till it is made.)
				if (const ASpaceVessel* V = Cast<ASpaceVessel>(Candidate)) { Label = V->GetDisplayName(); }
			}
		}
		const AProceduralStarship* Her = Cast<AProceduralStarship>(Candidate); const bool bMinds = Her && Her->Conduct && Her->Conduct->ResentsScan();
		bOk = Scanner->BeginScan(Candidate, Label, Reason);
		if (bOk && bMinds && Systems) { Systems->Report(EStation::Science, TEXT("They'll know that we scan them, Captain, and they may not like it.")); }
	}
	if (!bOk)
	{
		ScreenMessage(FString::Printf(TEXT("Science: %s"), *Reason), FColor::Orange);
		UE_LOG(LogTemp, Log, TEXT("Science: %s"), *Reason);
	}
}

void AStarshipPawn::SensorSweep()
{
	if (!Scanner) { return; }
	const bool bGone = Scanner->ActiveSweep();
	const FString Why = Scanner->SweepSecondsLeft() > 0.f ? FString::Printf(TEXT("The array is still recovering, Captain. %d seconds."), FMath::CeilToInt(Scanner->SweepSecondsLeft())) : FString(TEXT("No sweep at warp, Captain."));
	if (Systems) { Systems->Report(EStation::Science, bGone ? FString(TEXT("Sweeping everything within twelve kilometres.")) : Why); }
}

bool AStarshipPawn::HandleCraftCommand(const FString& Op, const TArray<FString>& Args)
{
	if (Op == TEXT("bay"))
	{
		FString Want = TEXT("toggle");
		for (const FString& A : Args) { const FString L = A.ToLower(); if (L == TEXT("open") || L == TEXT("close") || L == TEXT("toggle")) { Want = L; } }
		const bool bOpen = Want == TEXT("open") || (Want == TEXT("toggle") && !(BayDoors && BayDoors->WantsOpen()));
		OpenBayDoors(bOpen);
		return true;
	}
	if (Op == TEXT("shuttle"))
	{
		ToggleShuttle();
		return true;
	}
	if (Op == TEXT("takeoff") && Movement)
	{
		Movement->TakeOff();
		return true;
	}
	if (Op == TEXT("stand")) { StandUp(); return true; }
	if (Op == TEXT("sit")) { if (APersonPawn* P = ActivePerson.Get()) { if (P->IsAboard()) { SitDown(P); } } return true; }
	if (Op == TEXT("use")) { if (APersonPawn* P = ActivePerson.Get()) { P->Use(); } return true; }
	if (Op == TEXT("consoles"))
	{
		// consoles [save | <0-15>]: how often the bridge's consoles have been drawn and what one costs; save puts all of them as pictures into Saved/Consoles; a number puts whoever is on foot on the bridge before that one.
		if (UConsoleScreens* C = BridgeInterior ? BridgeInterior->GetConsoles() : nullptr)
		{
			if (const int32 Which = Args.Num() > 1 && Args[1].IsNumeric() ? FCString::Atoi(*Args[1]) : INDEX_NONE; UConsoleScreens::Places().IsValidIndex(Which)) { APersonPawn* P = ActivePerson.Get(); if (P && P->IsAboard() && P->GetRoom() == EShipRoom::Bridge) { P->PlaceAboard(this, EShipRoom::Bridge, BridgeInterior->BeforeConsole(Which)); } return true; }
			const int32 N = Args.Num() > 1 && Args[1].ToLower() == TEXT("save") ? C->Save(*this, FPaths::ProjectSavedDir() / TEXT("Consoles")) : 0;
			UE_LOG(LogTemp, Log, TEXT("Consoles: drawn %d times, %.3f ms each, %d saved"), C->TimesDrawn(), C->MillisecondsEach(), N);
		}
		return true;
	}
	if (Op == TEXT("crewpose") && Args.Num() > 5)
	{
		// crewpose <thigh> <calf> <upperarm> <forearm> <lean>: re-pose the seated bridge crew (degrees), for tuning.
		if (BridgeInterior) { BridgeInterior->ReposeCrew(FCString::Atof(*Args[1]), FCString::Atof(*Args[2]), FCString::Atof(*Args[3]), FCString::Atof(*Args[4]), FCString::Atof(*Args[5])); }
		return true;
	}
	if (Op == TEXT("walk") && Args.Num() > 1)
	{
		// walk lift|use: the person on foot walks (for a filmed run) to the place's lift door or its own spot: the
		// chair on the bridge, the shuttle in the bay, the pad in the transporter room.
		if (APersonPawn* P = ActivePerson.Get())
		{
			FTransform Lift, Use; FString Label;
			const FVector Feet = P->FeetInCraft();
			if (P->IsAboard() && PlaceSpots(P->GetPlace(), P->GetRoom(), Lift, Use, Label, &Feet))
			{
				const FVector Target = (Args[1].ToLower() == TEXT("lift") ? Lift : Use).GetLocation();
				P->ScriptWalkTo(Target);
				UE_LOG(LogTemp, Log, TEXT("Walking to the %s in %s, %.1f m"), *Args[1].ToLower(), *UShipInteriorComponent::RoomName(P->GetRoom()), FVector::Dist2D(Feet, Target) / 100.0);
			}
		}
		return true;
	}
	if (Op == TEXT("walkto") && Args.Num() > 1)
	{
		// Test: walkto use|lift puts the person at the room's spot without the walk; walkto <room> puts them just
		// inside that room's door (a room off a corridor included), as if they had walked there.
		if (APersonPawn* P = ActivePerson.Get())
		{
			FTransform Lift, Use; FString Label;
			FString W; for (int32 i = 1; i < Args.Num(); ++i) { W += Args[i].ToLower(); }
			if (W == TEXT("lift") || W == TEXT("use"))
			{
				// The place underfoot (a generated cabin among them), not the first room of its kind.
				const FVector Feet = P->IsAboard() ? P->FeetInCraft() : FVector::ZeroVector;
				if (P->IsAboard() && PlaceSpots(P->GetPlace(), P->GetRoom(), Lift, Use, Label, &Feet)) { P->PlaceAboard(this, P->GetPlace(), (W == TEXT("lift") ? Lift : Use) * CraftFrame()); }
			}
			else if (const EShipRoom Room = (W.StartsWith(TEXT("deck")) || W.StartsWith(TEXT("dorsal"))) ? EShipRoom::Count : RoomFromWord(W); Room != EShipRoom::Count && Room != EShipRoom::Bridge && P->IsAboard() && RoomSpots(Room, Lift, Use, Label))
			{
				P->PlaceAboard(this, Room, Lift * CraftFrame());
				SetInteriorRoom(Room);
				UE_LOG(LogTemp, Log, TEXT("Walked to %s"), *UShipInteriorComponent::RoomName(Room));
			}
			else if (Interior && P->IsAboard())
			{
				// A deck ("walkto deck f", "walkto dorsal l"): the door of its first stop; or a stop by number
				// ("walkto stop 12"); or a place by a word of its name ("walkto biochem").
				const FShipPlan& Plan = Interior->GetPlan();
				int32 Stop = INDEX_NONE;
				FString Num = W; if (Num.RemoveFromStart(TEXT("stop"))) { Stop = FCString::Atoi(*Num); }
				else if (const int32 Deck = Plan.DeckFromWord(W); Deck != INDEX_NONE)
				{
					// The deck's nearest corridor door; a set's shut door only where the deck has no corridor of the plan's.
					const TArray<int32> On = Plan.StopsOnDeck(Deck, P->FeetInCraft());
					for (int32 S : On) { if (Plan.Stops[S].bWalkIn) { Stop = S; break; } }
					if (Stop == INDEX_NONE && On.Num()) { Stop = On[0]; }
				}
				if (Plan.Stops.IsValidIndex(Stop) && Plan.Stops[Stop].bWalkIn)
				{
					const FTransform Door = Interior->StopDoor(Stop);
					const int32 Pl = Interior->RoomAt(Door.GetLocation());
					P->PlaceAboard(this, Pl, Door * CraftFrame());
					SetInteriorPlace(Pl);
					UE_LOG(LogTemp, Log, TEXT("Walked to stop %d %s (place %s)"), Stop, *Plan.Stops[Stop].Name, *Interior->NameOf(Pl));
				}
				else if (Plan.Stops.IsValidIndex(Stop))
				{
					// A set's stop: stand at the set's lift door, inside it (the bridge's is read off its set, the
					// placeholder room carries no spot of its own).
					const int32 Pl = Interior->IndexOf(Plan.Stops[Stop].Room);
					const FVector Feet = P->FeetInCraft();
					if (const FShipRoom* R = PlaceSpots(Pl, Plan.Stops[Stop].Room, Lift, Use, Label, &Feet))
					{
						P->PlaceAboard(this, Pl, Lift * CraftFrame());
						SetInteriorPlace(Pl);
						UE_LOG(LogTemp, Log, TEXT("Walked to %s (stop %d)"), *R->Name, Stop);
					}
				}
				else
				{
					for (int32 i = 0; i < Interior->NumPlaces(); ++i)
					{
						const FShipRoom* R = Interior->Place(i);
						if (!R || R->IsSignature() || R->Id == EShipRoom::Turbolift || !R->Name.Replace(TEXT(" "), TEXT("")).ToLower().Contains(W)) { continue; }
						P->PlaceAboard(this, i, R->Lift * CraftFrame());
						SetInteriorPlace(i);
						UE_LOG(LogTemp, Log, TEXT("Walked to %s"), *R->Name);
						break;
					}
				}
			}
		}
		return true;
	}
	if (Op == TEXT("plan") && Args.Num() > 1 && Args[1].ToLower() == TEXT("draw"))
	{
		// `plan draw <secs> [hide]`: the plan's skeleton over the ship for a while; `hide` takes the hull away.
		PlanDrawTime = Args.Num() > 2 ? FCString::Atof(*Args[2]) : 10.f;
		const bool bHide = Args.Num() > 3 && Args[3].ToLower() == TEXT("hide");
		if (bHide != bPlanDrawHidden) { SetActorHiddenInGame(bHide); bPlanDrawHidden = bHide; }
		if (PlanDrawTime <= 0.f && bPlanDrawHidden) { SetActorHiddenInGame(false); bPlanDrawHidden = false; }
		return true;
	}
	if (Op == TEXT("lift") && Args.Num() > 1)
	{
		// The room in one word or two: "lift deck g" names the deck; "lift stop 12" a stop of the plan.
		FString W; for (int32 i = 1; i < Args.Num(); ++i) { W += Args[i].ToLower(); }
		APersonPawn* P = ActivePerson.Get();
		if (!P) { return true; }
		FString Num = W;
		if (Num.RemoveFromStart(TEXT("stop"))) { LiftTo(P, FCString::Atoi(*Num)); return true; }
		// A deck's letter goes to the plan's stop there; a room's word to the room's set.
		if (Interior && (W.StartsWith(TEXT("deck")) || W.StartsWith(TEXT("dorsal"))))
		{
			const int32 Deck = Interior->GetPlan().DeckFromWord(W);
			if (Deck != INDEX_NONE) { LiftToDeck(P, Deck); return true; }
		}
		const EShipRoom Room = RoomFromWord(W);
		if (Room != EShipRoom::Count) { MoveToRoom(P, Room); return true; }
		return true;
	}
	if (Op == TEXT("beam") && Args.Num() > 1)
	{
		if (APersonPawn* P = ActivePerson.Get()) { if (Args[1].ToLower() == TEXT("up")) { BeamUp(P); } else { BeamDown(P); } }
		return true;
	}
	if (Op == TEXT("away") || Op == TEXT("eva"))
	{
		StepOutside();
		return true;
	}
	if (Op == TEXT("person"))
	{
		// person <command>: hand the rest of the line to the crew member outside (for the test harness).
		if (APersonPawn* P = ActivePerson.Get())
		{
			TArray<FString> Rest(Args);
			Rest.RemoveAt(0);
			P->DebugCommand = FString::Join(Rest, TEXT(" "));
		}
		return true;
	}
	return false;
}

bool AStarshipPawn::CanStepOutside(FString& Reason) const
{
	if (Movement && Movement->bWarpActive) { Reason = TEXT("drop out of warp first"); return false; }
	if (Movement && Movement->GetSpeed() > ShuttleLaunchMaxSpeed) { Reason = FString::Printf(TEXT("slow below %.0f m/s first"), ShuttleLaunchMaxSpeed / 100.0); return false; }
	if (Movement && Movement->AltitudeAGLCm < 3.0e7)
	{
		if (const APlanetBody* P = Cast<APlanetBody>(Movement->GroundBody.Get()); P && P->IsGiant()) { Reason = TEXT("no surface below, and the pressure would crush a suit"); return false; }
	}
	return true;
}

FTransform AStarshipPawn::GetAirlockTransform() const
{
	// A hatch on top of the saucer: trace the Boots channel down through the hull a quarter length forward of the
	// centre, then at a few other stations in case the mesh has nothing there.
	const FTransform T = GetActorTransform();
	const float L = GetShipLengthCm();
	const float H = ShipHeightMeters * 100.f;
	if (UWorld* World = GetWorld())
	{
		FCollisionQueryParams Params(SCENE_QUERY_STAT(Airlock), true);
		for (float Station : { 0.25f, 0.2f, 0.3f, 0.15f, 0.35f, 0.f })
		{
			const FVector Top = T.TransformPosition(FVector(Station * L, 0.f, H));
			const FVector Bottom = T.TransformPosition(FVector(Station * L, 0.f, -H));
			FHitResult Hit;
			if (World->LineTraceSingleByChannel(Hit, Top, Bottom, ECC_GameTraceChannel1, Params) && Hit.GetActor() == this)
			{
				// Facing aft, toward the bridge dome.
				const FQuat Rot = FRotationMatrix::MakeFromZX(Hit.ImpactNormal, -GetActorForwardVector()).ToQuat();
				return FTransform(Rot, Hit.ImpactPoint + Hit.ImpactNormal * APersonPawn::HalfHeightCm);
			}
		}
	}
	// No hull hit (collision still cooking): the top of the box will do.
	const FQuat Rot = FRotationMatrix::MakeFromZX(GetActorUpVector(), -GetActorForwardVector()).ToQuat();
	return FTransform(Rot, T.TransformPosition(FVector(0.25f * L, 0.f, ShipHeightMeters * 50.f + APersonPawn::HalfHeightCm)));
}

bool AStarshipPawn::StepOutside()
{
	APlayerController* PC = Cast<APlayerController>(GetController());
	if (!PC) { return false; }
	if (ActivePerson.IsValid())
	{
		ScreenMessage(TEXT("Someone is already outside"), FColor::Orange);
		return false;
	}
	FString Reason;
	if (!CanStepOutside(Reason))
	{
		ScreenMessage(FString::Printf(TEXT("Airlock: %s"), *Reason), FColor::Orange);
		return false;
	}
	if (Movement && !Movement->bLanded)
	{
		// The craft parks while the crew is outside.
		if (DockPilot) { DockPilot->Belay(); } BelayComeAbout(); LeaveHeight();
		Movement->SetThrottle(0.0);
		Movement->ClearOrbitHold();
		Movement->ClearTerrainFollow();
	}
	SetAutopilot(0, 0.0, 0.f);
	const FTransform Airlock = GetAirlockTransform();
	APersonPawn* Person = SpawnPerson(Airlock);
	if (!Person) { return false; }
	ActivePerson = Person;
	Person->BeginEVA(this, Airlock, PersonStartsOnHull() ? this : nullptr);
	PC->Possess(Person);
	if (Systems && !IsShuttle()) { Systems->HandOverConn(); }
	if (AStarshipHUD* H = Cast<AStarshipHUD>(PC->GetHUD()))
	{
		H->SetNavTargetActor(this);
	}
	ScreenMessage(PersonStartsOnHull()
		? TEXT("Airlock open. Boots on the hull: W A S D walk, Space pushes off, the pack flies (W S, A D, PgUp PgDn, X brakes), B boots, F boards from anywhere on the hull.")
		: TEXT("Hatch open. W A S D walk, Shift runs, Space jumps; F boards again within 10 m of the hatch."), FColor::Cyan, 12.f);
	UE_LOG(LogTemp, Log, TEXT("Person out of %s at %s"), *GetCraftName(), *Airlock.GetLocation().ToString());
	return true;
}

void AStarshipPawn::OnPersonBoarded(APersonPawn* Person)
{
	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	// The starship is entered through its airlock: you arrive in the staging area on foot and walk to the bridge.
	// A shuttle has no decks, so boarding one is sitting down at its controls.
	if (!IsShuttle() && Person && Person == ActivePerson.Get())
	{
		FTransform L, U; FString Lb;
		if (RoomSpots(EShipRoom::Airlock, L, U, Lb))
		{
			TWeakObjectPtr<APersonPawn> P(Person);
			FadeThen([this, P]()
			{
				if (!P.IsValid()) { return; }
				if (!PutAboard(EShipRoom::Airlock, true)) { return; }
				if (AStarshipHUD* H = PlayerHUD()) { if (H->NavTarget == this) { H->ClearNavTarget(); } }
				ScreenMessage(TEXT("Through the airlock. Deck B: the turbolift takes you to the bridge; F at the hatch goes out again."), FColor::Cyan, 8.f);
				UE_LOG(LogTemp, Log, TEXT("Person aboard %s through the airlock"), *GetCraftName());
			});
			return;
		}
	}
	if (PC && PC->GetPawn() == Person)
	{
		PC->Possess(this);
		if (AStarshipHUD* H = Cast<AStarshipHUD>(PC->GetHUD()))
		{
			if (H->NavTarget == this) { H->ClearNavTarget(); }
		}
	}
	if (Person) { Person->Destroy(); }
	ActivePerson = nullptr;
	SetInteriorRoom(EShipRoom::Count);
	if (Systems) { Systems->TakeConn(); }
	ScreenMessage(TEXT("Back aboard"), FColor::Cyan);
}

APersonPawn* AStarshipPawn::SpawnPerson(const FTransform& Where)
{
	FActorSpawnParameters Params;
	Params.Owner = this;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	UClass* Cls = PersonClass ? *PersonClass : APersonPawn::StaticClass();
	return GetWorld() ? GetWorld()->SpawnActor<APersonPawn>(Cls, Where, Params) : nullptr;
}

AStarshipHUD* AStarshipPawn::PlayerHUD() const
{
	if (const APlayerController* PC = Cast<APlayerController>(GetController())) { return Cast<AStarshipHUD>(PC->GetHUD()); }
	// Nobody in the chair: the player is our crew member on foot, or in our shuttle. Their HUD still holds the course.
	const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (!PC) { return nullptr; }
	const APawn* Theirs = PC->GetPawn();
	if (Theirs && (Theirs == ActivePerson.Get() || Theirs == ActiveShuttle.Get())) { return Cast<AStarshipHUD>(PC->GetHUD()); }
	return nullptr;
}

const FShipRoom* AStarshipPawn::RoomSpots(EShipRoom Room, FTransform& Lift, FTransform& Use, FString& Label, const FVector* Near) const
{
	if (!Interior) { return nullptr; }
	const FShipRoom* R = Interior->Room(Room);
	if (!R) { return nullptr; }
	if (Room == EShipRoom::Bridge)
	{
		if (!BridgeInterior) { return nullptr; }
		// The set's frame in the ship's: both read in the same tick, so a ship under way does not come into it.
		const FTransform SetToShip = BridgeInterior->GetComponentTransform().GetRelativeTransform(CraftFrame());
		// Two lifts: the one nearer whoever is asking.
		const FTransform L0 = BridgeInterior->GetLiftSpot(0) * SetToShip, L1 = BridgeInterior->GetLiftSpot(1) * SetToShip;
		Lift = Near && FVector::DistSquared(*Near, L1.GetLocation()) < FVector::DistSquared(*Near, L0.GetLocation()) ? L1 : L0;
		Use = BridgeInterior->GetChairStandSpot() * SetToShip;
		Label = TEXT("sit down");
		return R;
	}
	if (R->Half.IsNearlyZero()) { return nullptr; }
	Lift = R->Lift;
	Use = R->Use;
	Label = R->UseLabel;
	return R;
}

const FShipRoom* AStarshipPawn::PlaceSpots(int32 Place, EShipRoom Room, FTransform& Lift, FTransform& Use, FString& Label, const FVector* Near) const
{
	if ((int32)Room < SlonkSignatureRooms) { return RoomSpots(Room, Lift, Use, Label, Near); }
	const FShipRoom* R = Interior ? Interior->Place(Place) : nullptr;
	if (!R) { return nullptr; }
	Lift = R->Lift; Use = R->Use; Label = R->UseLabel;
	return R;
}

APersonPawn* AStarshipPawn::PutAboard(EShipRoom Room, bool bAtUse)
{
	FTransform Lift, Use; FString Label;
	if (!RoomSpots(Room, Lift, Use, Label)) { return nullptr; }
	const FTransform Feet = (bAtUse ? Use : Lift) * CraftFrame();
	APersonPawn* Person = ActivePerson.Get();
	if (!Person)
	{
		Person = SpawnPerson(FTransform(Feet.GetRotation(), Feet.GetLocation() + Feet.GetRotation().GetUpVector() * APersonPawn::HalfHeightCm));
		if (!Person) { return nullptr; }
		ActivePerson = Person;
	}
	Person->PlaceAboard(this, Room, Feet);
	SetInteriorRoom(Room);
	if (APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr)
	{
		if (PC->GetPawn() != Person) { PC->Possess(Person); }
	}
	return Person;
}

void AStarshipPawn::FadeThen(TFunction<void()> Then)
{
	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	APlayerCameraManager* Cam = PC ? PC->PlayerCameraManager : nullptr;
	if (!Cam)
	{
		Then();
		return;
	}
	Cam->StartCameraFade(0.f, 1.f, 0.35f, FLinearColor::Black, false, true);
	TWeakObjectPtr<AStarshipPawn> Self(this);
	GetWorldTimerManager().SetTimer(LiftTimer, FTimerDelegate::CreateLambda([Self, Then]()
	{
		if (!Self.IsValid()) { return; }
		Then();
		APlayerController* PC2 = Self->GetWorld() ? Self->GetWorld()->GetFirstPlayerController() : nullptr;
		if (PC2 && PC2->PlayerCameraManager) { PC2->PlayerCameraManager->StartCameraFade(1.f, 0.f, 0.5f, FLinearColor::Black, false, false); }
	}), 0.6f, false);
}

bool AStarshipPawn::Transport(APersonPawn* Person, TFunction<void()> Then)
{
	// One sequence at a time: a second F would start another shimmer on the same body and move the cut, and a lift
	// ride finishing under a pending cut would beam the person out of the wrong room.
	if (bTransporting)
	{
		ScreenMessage(TEXT("Transporter: already energising"), FColor::Orange);
		UE_LOG(LogTemp, Log, TEXT("Transporter: refused, already energising"));
		return false;
	}
	if (GetWorldTimerManager().IsTimerActive(LiftTimer))
	{
		ScreenMessage(TEXT("Transporter: wait for the lift"), FColor::Orange);
		return false;
	}
	bTransporting = true;
	const float Half = FMath::Max(0.3f, TransporterSeconds);
	TWeakObjectPtr<APersonPawn> P(Person);
	TWeakObjectPtr<AStarshipPawn> Self(this);
	TWeakObjectPtr<UShipInteriorComponent> Int(Interior);
	// The shimmer follows the body itself; on the pad it also pulses the pad's glow.
	auto PadPulse = [Int](APersonPawn* Who) -> TFunction<void(float)>
	{
		if (!Who->IsAboard()) { return nullptr; }
		return [Int](float E) { if (Int.IsValid()) { Int->SetPadGlow(E); } };
	};
	ATransporterEffect::Spawn(GetWorld(), Person, false, Half, PadPulse(Person));
	// Seen from outside, nothing fades: the figure dissolves in the shimmer and forms again where it lands. Only the
	// helmet view, inside the column, washes to the shimmer's blue over the cut.
	const bool bHelmet = Person->GetCameraMode() == EPersonCamera::Helmet;
	const FLinearColor Shimmer(0.45f, 0.68f, 1.f);
	if (bHelmet)
	{
		GetWorldTimerManager().SetTimer(TransportFadeTimer, FTimerDelegate::CreateLambda([Self, Half, Shimmer]()
		{
			APlayerController* PC = Self.IsValid() && Self->GetWorld() ? Self->GetWorld()->GetFirstPlayerController() : nullptr;
			if (PC && PC->PlayerCameraManager) { PC->PlayerCameraManager->StartCameraFade(0.f, 1.f, Half * 0.45f, Shimmer, false, true); }
		}), Half * 0.5f, false);
	}
	GetWorldTimerManager().SetTimer(TransportTimer, FTimerDelegate::CreateLambda([Self, P, Then, Half, Shimmer, PadPulse, bHelmet]()
	{
		if (!Self.IsValid()) { return; }
		Then();
		APersonPawn* Who = P.Get();
		if (Who)
		{
			ATransporterEffect::Spawn(Self->GetWorld(), Who, true, Half, PadPulse(Who));
		}
		// The arrival's view decides the arrival's fade: the pad puts the helmet on (PlaceAboard), the ground gives
		// back the view from before the deck (BeginEVA), so a departure held in the helmet's wash is simply let go
		// when the figure lands in the third-person view.
		const bool bHelmetNow = Who && Who->GetCameraMode() == EPersonCamera::Helmet;
		APlayerController* PC2 = Self->GetWorld() ? Self->GetWorld()->GetFirstPlayerController() : nullptr;
		if (PC2 && PC2->PlayerCameraManager)
		{
			if (bHelmetNow) { PC2->PlayerCameraManager->StartCameraFade(1.f, 0.f, Half * 0.6f, Shimmer, false, false); }
			else if (bHelmet) { PC2->PlayerCameraManager->StopCameraFade(); }
		}
		// Free again once the second shimmer has finished forming the body.
		Self->GetWorldTimerManager().SetTimer(Self->TransportTimer, FTimerDelegate::CreateLambda([Self]() { if (Self.IsValid()) { Self->bTransporting = false; } }), Half, false);
	}), Half, false);
	return true;
}

bool AStarshipPawn::StandUp()
{
	APlayerController* PC = Cast<APlayerController>(GetController());
	if (!PC || IsShuttle() || !BridgeInterior) { return false; }
	if (ActivePerson.IsValid())
	{
		ScreenMessage(TEXT("Someone is already on their feet"), FColor::Orange);
		return false;
	}
	if (!PutAboard(EShipRoom::Bridge, true)) { return false; }
	if (Systems) { Systems->HandOverConn(); }
	ScreenMessage(TEXT("On your feet. W A S D walk, Shift runs, F uses what you stand at: the chair, a turbolift."), FColor::Cyan, 10.f);
	UE_LOG(LogTemp, Log, TEXT("Captain up from the chair"));
	return true;
}

void AStarshipPawn::SitDown(APersonPawn* Person)
{
	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (PC && PC->GetPawn() == Person) { PC->Possess(this); }
	if (Person) { Person->Destroy(); }
	ActivePerson = nullptr;
	SetInteriorRoom(EShipRoom::Count);
	SetCameraMode(EStarshipCameraMode::Bridge);
	if (Systems) { Systems->TakeConn(); }
	ScreenMessage(TEXT("In the chair. F stands up again; V cycles the view."), FColor::Cyan);
	UE_LOG(LogTemp, Log, TEXT("Captain in the chair"));
}

bool AStarshipPawn::GoOutside(APersonPawn* Person)
{
	if (!Person || Person != ActivePerson.Get() || !Person->IsAboard()) { return false; }
	// The same refusals as the hatch from the chair: not at warp, not too fast, not over a giant.
	FString Reason;
	if (!CanStepOutside(Reason))
	{
		ScreenMessage(FString::Printf(TEXT("Airlock: %s"), *Reason), FColor::Orange);
		return false;
	}
	TWeakObjectPtr<APersonPawn> P(Person);
	FadeThen([this, P]()
	{
		APersonPawn* Who = P.Get();
		if (!Who) { return; }
		FString Why;
		if (!CanStepOutside(Why)) { ScreenMessage(FString::Printf(TEXT("Airlock: %s"), *Why), FColor::Orange); return; }
		SetInteriorRoom(EShipRoom::Count); // the hatch trace must not meet a wall
		if (DockPilot) { DockPilot->Belay(); }
		if ((HelmPlace.Kind != EHelmPlace::None || AutopilotState != 0) && Movement) { Movement->SetThrottle(0.0); }
		if (AutopilotState != 0) { SetAutopilot(0, 0.0, 0.f); }
		BelayComeAbout(); LeaveHeight(); // (nor she be off after somebody, or to somewhere, with one of us on the hull)
		const FTransform Airlock = GetAirlockTransform();
		Who->BeginEVA(this, Airlock, PersonStartsOnHull() ? this : nullptr);
		if (AStarshipHUD* H = PlayerHUD()) { H->SetNavTargetActor(this); }
		ScreenMessage(TEXT("Airlock open. Boots on the hull: W A S D walk, Space pushes off, the pack flies, F boards from anywhere on the hull."), FColor::Cyan, 10.f);
		UE_LOG(LogTemp, Log, TEXT("Person out of %s at %s"), *GetCraftName(), *Airlock.GetLocation().ToString());
	});
	return true;
}

EShipRoom AStarshipPawn::RoomFromWord(const FString& Word)
{
	const FString W = Word.ToLower();
	if (W == TEXT("bridge")) { return EShipRoom::Bridge; }
	if (W.StartsWith(TEXT("eng"))) { return EShipRoom::Engineering; }
	if (W.StartsWith(TEXT("sick")) || W.StartsWith(TEXT("med"))) { return EShipRoom::Sickbay; }
	if (W.StartsWith(TEXT("shuttle")) || W == TEXT("bay")) { return EShipRoom::ShuttleBay; }
	if (W.StartsWith(TEXT("trans"))) { return EShipRoom::Transporter; }
	if (W.StartsWith(TEXT("air")) || W == TEXT("hatch")) { return EShipRoom::Airlock; }
	if (W.StartsWith(TEXT("corr")) || W == TEXT("g") || W == TEXT("deckg")) { return EShipRoom::Corridor; }
	if (W.StartsWith(TEXT("rec"))) { return EShipRoom::RecDeck; }
	if (W.StartsWith(TEXT("mess")) || W.StartsWith(TEXT("lounge"))) { return EShipRoom::Mess; }
	if (W.StartsWith(TEXT("quarters")) || W.StartsWith(TEXT("cabin")) || W.StartsWith(TEXT("captain"))) { return EShipRoom::Quarters; }
	if (W.StartsWith(TEXT("crew"))) { return EShipRoom::CrewQuarters; }
	if (W.StartsWith(TEXT("torp"))) { return EShipRoom::TorpedoBay; }
	if (W.StartsWith(TEXT("cargo"))) { return EShipRoom::CargoBay; }
	// A deck by its letter ("deck g", "deckg"): the lift's stop on that deck.
	FString Letter = W;
	if (Letter.RemoveFromStart(TEXT("deck")) && Letter.Len() == 1)
	{
		for (int32 i = 0; i < (int32)EShipRoom::Count; ++i)
		{
			const EShipRoom R = (EShipRoom)i;
			if (UShipInteriorComponent::IsLiftStop(R) && UShipInteriorComponent::DeckOf(R).ToLower() == Letter) { return R; }
		}
	}
	return EShipRoom::Count;
}

bool AStarshipPawn::MoveToRoom(APersonPawn* Person, EShipRoom Asked)
{
	if (!Person || !Interior) { return false; }
	// The lift stops where it has a door: a room off a corridor is reached along it.
	const EShipRoom Room = UShipInteriorComponent::LiftStop(Asked);
	const FShipRoom* R = Interior->Room(Room);
	if (!R || R->Stop == INDEX_NONE) { return false; }
	if (Person->IsAboard() && UShipInteriorComponent::LiftStop(Person->GetRoom()) == Room && Person->GetRoom() != EShipRoom::Turbolift)
	{
		ScreenMessage(Room == Asked ? TEXT("You are already there") : *FString::Printf(TEXT("%s is along this corridor"), *UShipInteriorComponent::RoomName(Asked)), FColor::Orange);
		return false;
	}
	if (Room != Asked) { ScreenMessage(FString::Printf(TEXT("%s is along the corridor from the lift"), *UShipInteriorComponent::RoomName(Asked)), FColor::Cyan, 4.f); }
	return LiftTo(Person, R->Stop);
}

bool AStarshipPawn::LiftToDeck(APersonPawn* Person, int32 Deck)
{
	if (!Person || !Interior || !Person->IsAboard()) { return false; }
	const FShipPlan& Plan = Interior->GetPlan();
	const int32 Here = Interior->StopFor(Person->GetPlace(), Person->FeetInCraft());
	const FVector From = Plan.Stops.IsValidIndex(Here) ? Plan.Stops[Here].Car : Person->FeetInCraft();
	const TArray<int32> On = Plan.StopsOnDeck(Deck, From);
	if (!On.Num())
	{
		ScreenMessage(FString::Printf(TEXT("Turbolift: no stop on deck %s"), Plan.Decks.IsValidIndex(Deck) ? *Plan.Decks[Deck].Label() : TEXT("?")), FColor::Orange);
		return false;
	}
	// The nearest of the deck's corridor doors, to walk out of; a set's shut door (a fade) only where the deck has
	// no corridor of the plan's.
	int32 Stop = On[0];
	for (int32 S : On) { if (Plan.Stops[S].bWalkIn) { Stop = S; break; } }
	return LiftTo(Person, Stop);
}

bool AStarshipPawn::LiftTo(APersonPawn* Person, int32 Stop)
{
	if (!Person || Person != ActivePerson.Get() || !Person->IsAboard() || !Interior) { return false; }
	const FShipPlan& Plan = Interior->GetPlan();
	if (!Plan.Stops.IsValidIndex(Stop)) { return false; }
	if (bTransporting)
	{
		ScreenMessage(TEXT("Turbolift: the transporter has you, hold still"), FColor::Orange);
		return false;
	}
	if (Interior->IsRiding())
	{
		ScreenMessage(TEXT("Turbolift: the car is under way"), FColor::Orange);
		return false;
	}
	// Already in the car: it goes from where it stands.
	if (Person->GetPlace() == Interior->LiftPlace())
	{
		if (Interior->LiftAtStop() == Stop) { ScreenMessage(TEXT("You are already there"), FColor::Orange); return false; }
		return Interior->Ride(Person, Stop);
	}
	const int32 From = Interior->StopFor(Person->GetPlace(), Person->FeetInCraft());
	if (From == INDEX_NONE)
	{
		ScreenMessage(TEXT("Turbolift: no lift door on this deck"), FColor::Orange);
		return false;
	}
	if (From == Stop) { ScreenMessage(TEXT("You are already there"), FColor::Orange); return false; }
	TWeakObjectPtr<APersonPawn> P(Person);
	TWeakObjectPtr<UShipInteriorComponent> Int(Interior);
	auto Board = [P, Int, From, Stop]()
	{
		APersonPawn* Who = P.Get();
		if (Who && Int.IsValid()) { Int->BoardAndRide(Who, From, Stop); }
	};
	// Through the plan's own lift doors the car is simply boarded; a set's shut door is a fade's worth of walk.
	if (Plan.Stops[From].bWalkIn) { Board(); }
	else { FadeThen(Board); }
	return true;
}

void AStarshipPawn::PersonMoved(APersonPawn* Person)
{
	if (!Person || !Interior || !Person->IsAboard() || Person->GetRoom() == EShipRoom::Bridge) { return; }
	const FVector Feet = Person->FeetInCraft();
	const int32 At = Interior->RoomAt(Feet, Person->GetPlace());
	if (At == INDEX_NONE || At == Person->GetPlace())
	{
		if (Person == ActivePerson.Get())
		{
			Interior->UpdateLive(Feet);
			// In the car and past the doors' sensor: the deck buttons come up (a deck chosen from the doorway would
			// only have the doors open again).
			if (bLiftPanelPending && Person->GetPlace() == Interior->LiftPlace() && !Interior->InCarDoorway(Feet))
			{
				bLiftPanelPending = false;
				AStarshipPlayerController* PC = Cast<AStarshipPlayerController>(Person->GetController());
				if (USlonkUIRoot* UI = PC ? PC->GetUIRoot() : nullptr) { UI->TogglePanel(UTurboliftPanel::StaticClass()); }
			}
		}
		return;
	}
	Person->SetPlace(At, Interior->KindOf(At));
	if (Person == ActivePerson.Get())
	{
		SetInteriorPlace(At);
		ScreenMessage(FString::Printf(TEXT("%s, deck %s"), *Interior->NameOf(At), *Interior->DeckOfPlace(At)), FColor::Cyan, 2.5f);
		UE_LOG(LogTemp, Log, TEXT("Person into %s"), *Interior->NameOf(At));
		// Stepping into the car: the deck buttons come up once the rider is clear of the doorway (above).
		bLiftPanelPending = At == Interior->LiftPlace();
	}
}

bool AStarshipPawn::BeamDown(APersonPawn* Person)
{
	if (!Person || !Person->IsAboard()) { return false; }
	APlanetBody* World = Movement ? Cast<APlanetBody>(Movement->GroundBody.Get()) : nullptr;
	FString Reason;
	if (!World) { Reason = TEXT("no world within transporter range"); }
	else if (World->IsGiant()) { Reason = TEXT("no surface below, and the pressure would crush a suit"); }
	else if (!CanStepOutside(Reason)) {}
	if (!Reason.IsEmpty())
	{
		ScreenMessage(FString::Printf(TEXT("Transporter: %s"), *Reason), FColor::Orange);
		return false;
	}
	TWeakObjectPtr<APersonPawn> P(Person);
	TWeakObjectPtr<APlanetBody> W(World);
	// The buildings at the destination get their collision now, the shimmer's length before the arrival trace
	// below: bodies made in the same frame as a trace are not yet in the physics scene's query structure.
	{
		const FVector Centre = World->GetActorLocation();
		const FVector Radial = (GetActorLocation() - Centre).GetSafeNormal();
		World->PrepareGroundCollisionAt(Centre + Radial * World->GetSurfaceRadiusCm(GetActorLocation()), FMath::Max(0.3f, TransporterSeconds) * 2.f + 5.f);
	}
	return Transport(Person, [this, P, W]()
	{
		APersonPawn* Who = P.Get();
		APlanetBody* Body = W.Get();
		if (!Who || !Body) { return; }
		// The ground straight below the ship.
		const FVector Centre = Body->GetActorLocation();
		const FVector Radial = (GetActorLocation() - Centre).GetSafeNormal();
		FVector Feet = Centre + Radial * (Body->GetSurfaceRadiusCm(GetActorLocation()) + 2.0);
		// Anything standing on the ground there (a landing pad, a building, a landed shuttle: the terrain itself
		// has no collision) takes the feet onto its top rather than inside it. The buildings carry collision only
		// round the view, so the destination was given its own when the transport began; the trace is the boots'
		// (hulls block only that channel, the planet's coarse sphere ignores it), against complex collision like
		// the person's own.
		FHitResult Hit;
		FCollisionQueryParams Query(SCENE_QUERY_STAT(BeamDown), true, this);
		Query.AddIgnoredActor(Who);
		if (GetWorld()->LineTraceSingleByChannel(Hit, Feet + Radial * 30000.0, Feet - Radial * 50.0, APersonPawn::BootsChannel, Query) && Hit.bBlockingHit)
		{
			UE_LOG(LogTemp, Log, TEXT("Beam-down: feet on %s, %.2f m over the ground"), *GetNameSafe(Hit.GetComponent()), FVector::Dist(Hit.ImpactPoint, Feet) / 100.0);
			Feet = Hit.ImpactPoint + Radial * 2.0;
		}
		FVector Fwd = GetActorForwardVector() - Radial * FVector::DotProduct(GetActorForwardVector(), Radial);
		if (Fwd.IsNearlyZero()) { Fwd = FVector::CrossProduct(Radial, FVector::RightVector); }
		const FQuat Rot = FRotationMatrix::MakeFromZX(Radial, Fwd.GetSafeNormal()).ToQuat();
		SetInteriorRoom(EShipRoom::Count);
		Who->BeginEVA(this, FTransform(Rot, Feet + Radial * APersonPawn::HalfHeightCm), nullptr);
		Who->bBeamedDown = true;
		// The course stays as set: the officer with the conn reads the same nav target, and the away team's HUD
		// finds the ship through its own Craft.
		ScreenMessage(FString::Printf(TEXT("Energising. On the surface of %s; F beams you back up while the ship is in range."), *Body->GetDisplayName()), FColor::Cyan, 10.f);
		UE_LOG(LogTemp, Log, TEXT("Beamed down to %s at %s"), *Body->GetDisplayName(), *Feet.ToString());
	});
}

bool AStarshipPawn::BeamUp(APersonPawn* Person)
{
	if (!Person || Person->IsAboard()) { return false; }
	if (FVector::Dist(Person->GetActorLocation(), GetActorLocation()) > TransporterRangeCm)
	{
		ScreenMessage(TEXT("Transporter: out of range"), FColor::Orange);
		return false;
	}
	TWeakObjectPtr<APersonPawn> P(Person);
	return Transport(Person, [this, P]()
	{
		APersonPawn* Who = P.Get();
		if (!Who) { return; }
		FTransform L, U; FString Lb;
		if (!RoomSpots(EShipRoom::Transporter, L, U, Lb)) { return; }
		Who->PlaceAboard(this, EShipRoom::Transporter, U * CraftFrame());
		SetInteriorRoom(EShipRoom::Transporter);
		ScreenMessage(TEXT("Aboard. Transporter room, deck G."), FColor::Cyan, 5.f);
		UE_LOG(LogTemp, Log, TEXT("Beamed up"));
	});
}

bool AStarshipPawn::LaunchShuttleFromBay(APersonPawn* Person)
{
	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (!PC || !Person) { return false; }
	// The launch runs from the chair's point of view: take the ship back, then the shuttle takes the controller.
	PC->Possess(this);
	Person->Destroy();
	ActivePerson = nullptr;
	SetInteriorRoom(EShipRoom::Count);
	if (LaunchShuttle()) { return true; }
	// Refused (too fast, already out): back on foot in the bay.
	PutAboard(EShipRoom::ShuttleBay, true);
	return false;
}

bool AStarshipPawn::PersonUse(APersonPawn* Person)
{
	if (!Person || !Person->IsAboard()) { return false; }
	if (bTransporting)
	{
		ScreenMessage(TEXT("Transporter: energising, hold still"), FColor::Orange);
		return false;
	}
	// Everything in the ship's frame: the person's world position is a tick behind the ship's, and under way that
	// is kilometres.
	FTransform Lift, Use; FString Label;
	const EShipRoom Room = Person->GetRoom();
	const FVector Feet = Person->FeetInCraft();
	if (!PlaceSpots(Person->GetPlace(), Room, Lift, Use, Label, &Feet)) { return false; }
	const double DUse = FVector::Dist(Feet, Use.GetLocation());
	const double DLift = FVector::Dist(Feet, Lift.GetLocation());
	const double Reach = 220.0;
	// A room off a corridor has a doorway where its lift door would be: the spot places people, it is no lift.
	const bool bLift = UShipInteriorComponent::IsLiftStop(Room);
	AStarshipPlayerController* PC = Cast<AStarshipPlayerController>(Person->GetController());
	USlonkUIRoot* UI = PC ? PC->GetUIRoot() : nullptr;
	// In the car, or at one of the plan's lift doors: the car comes (or the deck buttons, once inside).
	if (Room == EShipRoom::Turbolift) { if (UI) { UI->TogglePanel(UTurboliftPanel::StaticClass()); } return true; }
	if (!UShipInteriorComponent::IsLiftStop(Room) && Interior)
	{
		const int32 Stop = Interior->StopAtDoor(Person->GetPlace(), Feet, Reach);
		if (Stop != INDEX_NONE)
		{
			if (Interior->IsRiding()) { ScreenMessage(TEXT("Turbolift: the car is under way"), FColor::Orange); return false; }
			if (Interior->LiftAtStop() == Stop && !Interior->IsRiding() && Interior->OpenLift(Stop)) { ScreenMessage(TEXT("Turbolift: step in"), FColor::Cyan, 2.f); return true; }
			if (Interior->OpenLift(Stop)) { ScreenMessage(TEXT("Turbolift: the car is here, step in"), FColor::Cyan, 3.f); return true; }
		}
	}
	if (DUse <= Reach && (!bLift || DUse <= DLift))
	{
		switch (Room)
		{
		case EShipRoom::Bridge: SitDown(Person); return true;
		case EShipRoom::Engineering: if (UI) { UI->TogglePanel(UEngineeringPanel::StaticClass()); } return true;
		case EShipRoom::Sickbay: if (UI) { UI->TogglePanel(UMedicalPanel::StaticClass()); } return true;
		case EShipRoom::ShuttleBay: return LaunchShuttleFromBay(Person);
		case EShipRoom::Transporter: return BeamDown(Person);
		case EShipRoom::Airlock: return GoOutside(Person);
		case EShipRoom::RecDeck: if (UI) { UI->TogglePanel(UStarChartPanel::StaticClass()); } return true;
		case EShipRoom::Mess: if (UI) { UI->TogglePanel(UCrewPanel::StaticClass()); } return true;
		case EShipRoom::Quarters: if (UI) { UI->TogglePanel(UMissionPanel::StaticClass()); } return true;
		case EShipRoom::CrewQuarters: if (UI) { UI->TogglePanel(UScienceLogPanel::StaticClass()); } return true;
		case EShipRoom::TorpedoBay: if (UI) { UI->TogglePanel(UTacticalPanel::StaticClass()); } return true;
		case EShipRoom::CargoBay: if (UI) { UI->TogglePanel(UMsdPanel::StaticClass()); } return true;
		default: break;
		}
	}
	if (bLift && DLift <= Reach)
	{
		if (UI) { UI->TogglePanel(UTurboliftPanel::StaticClass()); }
		return true;
	}
	ScreenMessage(FString::Printf(TEXT("Nothing here to use: the %s is %.0f m off, the %s %.0f m"), bLift ? TEXT("turbolift") : TEXT("doorway"), DLift / 100.0, Room == EShipRoom::Bridge ? TEXT("chair") : TEXT("console"), DUse / 100.0), FColor::Orange, 3.f);
	UE_LOG(LogTemp, Log, TEXT("Person use: nothing within reach in %s (%s %.1f m, use spot %.1f m)"), *UShipInteriorComponent::RoomName(Room), bLift ? TEXT("lift") : TEXT("doorway"), DLift / 100.0, DUse / 100.0);
	return false;
}

FString AStarshipPawn::PersonUseHint(const APersonPawn* Person) const
{
	if (!Person || !Person->IsAboard()) { return FString(); }
	FTransform Lift, Use; FString Label;
	const FVector Feet = Person->FeetInCraft();
	if (!PlaceSpots(Person->GetPlace(), Person->GetRoom(), Lift, Use, Label, &Feet)) { return FString(); }
	if (Person->GetRoom() == EShipRoom::Turbolift) { return TEXT("F  choose a deck"); }
	if (!UShipInteriorComponent::IsLiftStop(Person->GetRoom()) && Interior && Interior->StopAtDoor(Person->GetPlace(), Feet) != INDEX_NONE) { return TEXT("F  turbolift"); }
	if ((int32)Person->GetRoom() >= SlonkSignatureRooms) { return FString(); }
	const double DUse = FVector::Dist(Feet, Use.GetLocation());
	const double DLift = FVector::Dist(Feet, Lift.GetLocation());
	const bool bLift = UShipInteriorComponent::IsLiftStop(Person->GetRoom());
	if (DUse <= 220.0 && (!bLift || DUse <= DLift) && !Label.IsEmpty()) { return FString::Printf(TEXT("F  %s"), *Label); }
	if (bLift && DLift <= 220.0) { return TEXT("F  turbolift"); }
	return FString::Printf(TEXT("%s %.0f m   %s %.0f m"), bLift ? TEXT("turbolift") : TEXT("doorway"), DLift / 100.0, Person->GetRoom() == EShipRoom::Bridge ? TEXT("chair") : TEXT("console"), DUse / 100.0);
}

void AStarshipPawn::ToggleShuttle()
{
	LaunchShuttle();
}

FTransform AStarshipPawn::GetShuttleBayTransform() const
{
	// The door faces astern: a shuttle leaves along the ship's -X.
	const FQuat Facing = GetActorQuat() * FQuat(FVector::UpVector, PI);
	return FTransform(Facing, GetActorTransform().TransformPosition(ShuttleBayOffset));
}

void AStarshipPawn::SetupBayDoors()
{
	if (!IsEnterpriseAMesh(ShipMesh)) { return; }
	// The masked skin, the painted door's slot and its skin first: without any of them the painted door stays.
	UMaterialInterface* Masked = SternHullMaterial.LoadSynchronous();
	UMaterialInterface* Skin = HullSkinMaterial.LoadSynchronous();
	const int32 Slot = ShipMesh->GetMaterialIndex(TEXT("Constitution_3"));
	if (!Masked || !Skin || Slot == INDEX_NONE || !HullMaterials.IsValidIndex(Slot))
	{
		UE_LOG(LogTemp, Warning, TEXT("BayDoors: no masked stern skin or no Constitution_3 slot on the hull; the painted door stays"));
		return;
	}
	BayDoors = NewObject<UBayDoorsComponent>(this, TEXT("BayDoors"));
	BayDoors->AttachToComponent(ShipMesh, FAttachmentTransformRules::KeepRelativeTransform);
	BayDoors->SetRelativeLocation(BayDoorPivot);
	BayDoors->RegisterComponent();
	if (!BayDoors->Build())
	{
		// No gores, no hole: the painted door stays.
		BayDoors->DestroyComponent();
		BayDoors = nullptr;
		return;
	}
	// Only now, with the eight gores in hand, the hole: the stern slot's skin is remade from the masked skin (the
	// same maps, roughness, occlusion and lamp keys, with the hole where the gores stand), and the gores wear the
	// same skin without the hole, the stern wall the masked one, so the closed door is one surface with the hull.
	UMaterialInstanceDynamic* SternMid = MakeHullSkin(Slot, Masked);
	DoorSkin = MakeHullSkin(Slot, Skin);
	if (!SternMid || !DoorSkin)
	{
		UE_LOG(LogTemp, Warning, TEXT("BayDoors: the stern slot's skin could not be remade; the painted door stays"));
		DoorSkin = nullptr;
		BayDoors->DestroyComponent();
		BayDoors = nullptr;
		return;
	}
	ShipMesh->SetMaterial(Slot, SternMid);
	HullMaterials[Slot] = SternMid;
	SternSlotIndex = Slot;
	BayDoors->ApplySkins(DoorSkin, SternMid);
	ApplyHullSkinParams();
	bBayDoorsWereClosed = true;
	ApplyViewVisibility();
	UE_LOG(LogTemp, Log, TEXT("BayDoors: eight gores on the fantail"));
	MarkFarShadowCasters();
}

FTransform AStarshipPawn::GetShuttleParkTransform() const
{
	FVector C, H;
	if (Interior && Interior->GetRoomBox(EShipRoom::ShuttleBay, C, H))
	{
		// On the landing box, a little up on its skids, nose forward as the set's parked shuttle stands: the launch
		// backs her out and she turns once she is clear of the door.
		const FVector Park(C.X + 150.0, C.Y, C.Z - H.Z + 150.0);
		return FTransform(GetActorQuat(), GetActorTransform().TransformPosition(Park));
	}
	return GetShuttleBayTransform();
}

bool AStarshipPawn::OpenBayDoors(bool bOpen)
{
	if (!BayDoors)
	{
		ScreenMessage(TEXT("Bay doors: none on this hull"), FColor::Orange);
		return false;
	}
	if (BayDoors->WantsOpen() != bOpen)
	{
		BayDoors->SetOpen(bOpen);
		ScreenMessage(bOpen ? TEXT("Bay doors opening") : TEXT("Bay doors closing"), FColor::Cyan, 4.f);
		UE_LOG(LogTemp, Log, TEXT("Bay doors %s"), bOpen ? TEXT("opening") : TEXT("closing"));
	}
	return true;
}

bool AStarshipPawn::AreBayDoorsOpen() const { return !BayDoors || BayDoors->IsOpen(); }
bool AStarshipPawn::AreBayDoorsClosed() const { return !BayDoors || BayDoors->IsClosed(); }

bool AStarshipPawn::LaunchShuttle()
{
	APlayerController* PC = Cast<APlayerController>(GetController());
	if (!PC || IsShuttle())
	{
		return false;
	}
	if (ActiveShuttle.IsValid())
	{
		ScreenMessage(TEXT("The shuttle is already out"), FColor::Orange);
		return false;
	}
	if (Movement && (Movement->bWarpActive || Movement->GetSpeed() > ShuttleLaunchMaxSpeed))
	{
		ScreenMessage(FString::Printf(TEXT("Shuttle launch: drop out of warp and slow below %.0f m/s first"), ShuttleLaunchMaxSpeed / 100.0), FColor::Orange);
		return false;
	}
	if (DockPilot) { DockPilot->Belay(); }   // (nobody takes her anywhere while the captain is out)
	if (Movement)
	{
		// The ship parks: the shuttle has to find the bay again.
		BelayComeAbout(); LeaveHeight();
		Movement->SetThrottle(0.0);
		Movement->ClearOrbitHold();
		Movement->ClearTerrainFollow();
	}
	SetAutopilot(0, 0.0, 0.f);
	FActorSpawnParameters Params;
	Params.Owner = this;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	UClass* Cls = ShuttleClass ? *ShuttleClass : AShuttlecraftPawn::StaticClass();
	OpenBayDoors(true);
	GetWorldTimerManager().ClearTimer(BayDoorTimer);
	AShuttlecraftPawn* Shuttle = GetWorld()->SpawnActor<AShuttlecraftPawn>(Cls, GetShuttleParkTransform(), Params);
	if (!Shuttle)
	{
		return false;
	}
	ActiveShuttle = Shuttle;
	if (Interior) { Interior->SetBayShuttleShown(false); }
	// The two craft pass through each other's collision proxies: the ship's box is the whole hull's extent and the
	// shuttle starts inside it.
	CollisionBox->IgnoreActorWhenMoving(Shuttle, true);
	Shuttle->CollisionBox->IgnoreActorWhenMoving(this, true);
	// One sky at a time: the shuttle carries its own star sphere and distant-star sprites.
	if (StarSphere) { StarSphere->SetVisibility(false); }
	if (DistantStars) { DistantStars->SetVisibility(false, true); }
	Shuttle->BeginLaunch(this);
	PC->Possess(Shuttle);
	if (PC->PlayerCameraManager) { PC->PlayerCameraManager->SetGameCameraCutThisFrame(); }
	ApplyViewVisibility();   // seen from the shuttle now
	if (Systems) { Systems->HandOverConn(); }
	if (AStarshipHUD* H = Cast<AStarshipHUD>(PC->GetHUD()))
	{
		H->SetNavTargetActor(this);
	}
	UE_LOG(LogTemp, Log, TEXT("Shuttle launched from %s at %s"), *GetCraftName(), *GetShuttleBayTransform().GetLocation().ToString());
	return true;
}

namespace
{
	bool ParseDepartmentSafe(const FString& Word, ECrewDepartment& Out) { return !Word.IsEmpty() && UCrewRosterSubsystem::ParseDepartment(Word, Out); }
}

void AStarshipPawn::DrawPlanSkeleton() const
{
	// The plan as lines in the ship's frame, one frame at a time: each bay's floor outline (white; a junction's
	// open side dashed by its absence), each room's floor polygon (yellow) with its doorway (green), each stop's
	// car (magenta) and the shafts joining them, and each deck's hull outline at its floor (grey): the saucer's
	// radius about its centre, the dorsal's and secondary hull's boxes. Over the hull it draws in the foreground.
	UWorld* World = GetWorld();
	if (!World || !Interior) { return; }
	const FShipPlan& P = Interior->GetPlan();
	const FTransform F = CraftFrame();
	const uint8 Depth = bPlanDrawHidden ? SDPG_World : SDPG_Foreground;
	auto Line = [&](const FVector& A, const FVector& B, const FColor& C, float Thick = 0.f)
	{
		DrawDebugLine(World, F.TransformPosition(A), F.TransformPosition(B), C, false, -1.f, Depth, Thick);
	};
	const FColor Bay(230, 230, 230), Room(255, 200, 40), Door(80, 255, 80), Lift(255, 60, 255), Hull(110, 130, 160);
	for (const FPlanStretch& S : P.Stretches)
	{
		for (int32 i = 0; i < S.Bays.Num(); ++i)
		{
			const FPlanBay& B = S.Bays[i];
			const FVector R = B.SideDir(0) * SlonkPlan::CorrW;
			Line(B.P0 + R, B.P1 + R, Bay);
			Line(B.P0 - R, B.P1 - R, Bay);
			if (i == 0 || B.TurnIn != 0.0) { Line(B.P0 + R, B.P0 - R, Bay); }
			if (i == S.Bays.Num() - 1) { Line(B.P1 + R, B.P1 - R, Bay); }
		}
	}
	for (const FPlanRoom& R : P.Rooms)
	{
		for (int32 k = 0; k < 4; ++k) { Line(R.Corners[k], R.Corners[(k + 1) % 4], Room); }
		Line(R.Door, R.Door + R.DoorIn.GetSafeNormal() * 60.0, Door, 2.f);
	}
	TMap<FString, TArray<FVector>> Shafts;
	for (const FPlanStop& St : P.Stops)
	{
		const FVector Up(0, 0, 1);
		DrawDebugCircle(World, F.TransformPosition(St.Car + Up * 10.0), 127.0, 16, Lift, false, -1.f, Depth, 2.f,
			F.TransformVectorNoScale(FVector(1, 0, 0)), F.TransformVectorNoScale(FVector(0, 1, 0)), false);
		Line(St.Car, St.Car + St.Facing.GetSafeNormal2D() * 160.0, Lift, 2.f);
		// The sets' own stops carry no shaft name: they are doors, not a shaft to draw.
		if (!St.Shaft.IsEmpty()) { Shafts.FindOrAdd(St.Shaft).Add(St.Car); }
	}
	for (const auto& Pair : Shafts)
	{
		// A shaft is drawn as a column through its stops' mean footprint, with a tie from each stop; a group
		// whose stops stand further apart than a car's width is not one shaft but a name shared along the ship.
		if (Pair.Value.Num() < 2) { continue; }
		FVector Base = FVector::ZeroVector; double Lo = Pair.Value[0].Z, Hi = Pair.Value[0].Z;
		for (const FVector& V : Pair.Value) { Base += V; Lo = FMath::Min(Lo, V.Z); Hi = FMath::Max(Hi, V.Z); }
		Base /= Pair.Value.Num();
		bool bAligned = true;
		for (const FVector& V : Pair.Value) { if (FVector::Dist2D(V, Base) > 300.0) { bAligned = false; break; } }
		if (!bAligned) { continue; }
		for (const FVector& V : Pair.Value) { Line(V, FVector(Base.X, Base.Y, V.Z), Lift); }
		Line(FVector(Base.X, Base.Y, Lo), FVector(Base.X, Base.Y, Hi), Lift, 3.f);
	}
	// The saucer's measured section (SaucerSkin) as four meridians and the rim's top and underside rings, so the
	// decks read against the skin; each deck's reach as a circle at its floor.
	{
		const double RimR = 7250.0 * P.Scale;
		for (int32 m = 0; m < 4; ++m)
		{
			const double A = m * PI / 2;
			const FVector Dir(FMath::Cos(A), FMath::Sin(A), 0.0);
			FVector PrevU, PrevT; bool bPrev = false;
			for (double r = 0.0; r <= RimR + 1.0; r += 100.0 * P.Scale)
			{
				double Under, Top; SlonkPlan::SaucerSkin(FMath::Min(r, RimR), P.Scale, Under, Top);
				const FVector U = FVector(P.SaucerX, 0, 0) + Dir * FMath::Min(r, RimR) + FVector(0, 0, Under);
				const FVector T = FVector(P.SaucerX, 0, 0) + Dir * FMath::Min(r, RimR) + FVector(0, 0, Top);
				if (bPrev) { Line(PrevU, U, Hull); Line(PrevT, T, Hull); }
				PrevU = U; PrevT = T; bPrev = true;
			}
			Line(PrevU, PrevT, Hull);
		}
		const int32 N = 96;
		for (double z : { 1434.0 * P.Scale, 2048.0 * P.Scale })
		{
			for (int32 i = 0; i < N; ++i)
			{
				const double A0 = 2.0 * PI * i / N, A1 = 2.0 * PI * (i + 1) / N;
				const double r = z < 1500.0 * P.Scale ? 6800.0 * P.Scale : 7250.0 * P.Scale;
				Line(FVector(P.SaucerX + r * FMath::Cos(A0), r * FMath::Sin(A0), z), FVector(P.SaucerX + r * FMath::Cos(A1), r * FMath::Sin(A1), z), Hull);
			}
		}
	}
	for (const FDeckSpec& D : P.Decks)
	{
		if (D.Section == EDeckSection::Saucer)
		{
			const int32 N = 96;
			for (int32 i = 0; i < N; ++i)
			{
				const double A0 = 2.0 * PI * i / N, A1 = 2.0 * PI * (i + 1) / N;
				Line(FVector(P.SaucerX + D.Radius * FMath::Cos(A0), D.Radius * FMath::Sin(A0), D.Floor),
					FVector(P.SaucerX + D.Radius * FMath::Cos(A1), D.Radius * FMath::Sin(A1), D.Floor), Hull);
			}
		}
		else
		{
			const FVector C[4] = { FVector(D.XMin, -D.HalfBeam, D.Floor), FVector(D.XMax, -D.HalfBeam, D.Floor),
				FVector(D.XMax, D.HalfBeam, D.Floor), FVector(D.XMin, D.HalfBeam, D.Floor) };
			for (int32 k = 0; k < 4; ++k) { Line(C[k], C[(k + 1) % 4], Hull); }
		}
	}
}

bool AStarshipPawn::HasCrewModel() const
{
	return Systems && Systems->bCrewModel;
}

void AStarshipPawn::HandleCrewCommand(const TArray<FString>& Args)
{
	UCrewRosterSubsystem* R = GetGameInstance() ? GetGameInstance()->GetSubsystem<UCrewRosterSubsystem>() : nullptr;
	if (!R) { ScreenMessage(TEXT("No crew roster"), FColor::Orange); return; }
	auto Word = [&](int32 i) { return Args.IsValidIndex(i) ? Args[i] : FString(); };
	const FString What = Word(1).ToLower();
	auto Say = [&](const FString& T, FColor C = FColor::Cyan, float Secs = 10.f) { ScreenMessage(T, C, Secs); };
	auto Person = [&](int32 i, int32* OutNext = nullptr) -> const FCrewMember*
	{
		// A name of one or two words, or an id.
		if (!Args.IsValidIndex(i)) { return nullptr; }
		if (Args[i].IsNumeric()) { if (OutNext) { *OutNext = i + 1; } return R->Find(FCString::Atoi(*Args[i])); }
		if (Args.IsValidIndex(i + 1) && !Args[i + 1].IsNumeric())
		{
			if (const FCrewMember* M = R->FindByName(Args[i] + TEXT(" ") + Args[i + 1])) { if (M->FullName().ToLower() == (Args[i] + TEXT(" ") + Args[i + 1]).ToLower()) { if (OutNext) { *OutNext = i + 2; } return M; } }
		}
		if (OutNext) { *OutNext = i + 1; }
		return R->FindByName(Args[i]);
	};
	auto Rest = [&](int32 From) { FString S; for (int32 i = From; i < Args.Num(); ++i) { S += (S.IsEmpty() ? TEXT("") : TEXT(" ")) + Args[i]; } return S; };
	FString Reply;
	if (What == TEXT("walkers"))
	{
		// The crew about the ship: `ship crew walkers` for the nearest, `ship crew walkers <id>` for one's route,
		// `ship crew walkers settle` to put everyone at their hour's place at once.
		if (!Walkers) { Say(TEXT("No walkers"), FColor::Orange); return; }
		if (Word(2) == TEXT("settle")) { Walkers->Settle(); Say(TEXT("Crew: everyone to their places")); return; }
		if (Args.IsValidIndex(2) && Args[2].IsNumeric()) { const FString Rt = Walkers->DescribeRoute(FCString::Atoi(*Args[2])); UE_LOG(LogTemp, Log, TEXT("Crew walker %s: %s"), *Args[2], *Rt); Say(Rt, FColor::White, 20.f); return; }
		int32 Off = 0; for (const FCrewWalker& W : Walkers->GetWalkers()) { if (W.bOffstage) { ++Off; } }
		const APersonPawn* P = ActivePerson.Get();
		const FVector Feet = P && P->IsAboard() ? P->FeetInCraft() : FVector::ZeroVector;
		const FString Status = FString::Printf(TEXT("Crew walkers: %d, %d walking, %d in lifts, %d off the plan, %d figures shown%s"), Walkers->GetWalkers().Num(), Walkers->NumMoving(), Walkers->NumInLift(), Off, Walkers->FiguresShown(), *Walkers->Describe(Feet, 10));
		UE_LOG(LogTemp, Log, TEXT("%s"), *Status);
		Say(Status, FColor::White, 20.f);
		return;
	}
	if (What == TEXT("figures"))
	{
		if (Walkers) { Walkers->bFigures = Word(2) != TEXT("off") && Word(2) != TEXT("0"); Say(FString::Printf(TEXT("Crew figures %s"), Walkers->bFigures ? TEXT("on") : TEXT("off"))); }
		return;
	}
	if (What.IsEmpty() || What == TEXT("status"))
	{
		Say(FString::Printf(TEXT("Crew: stardate %s %02d:00 (%s watch), %d aboard, %d lost, morale %d%%, trust %+.0f, cohesion %d%%, %d in trouble. ship crew list|show|trouble|..."), *R->StardateText(), R->GetHourOfDay(), *UCrewRosterSubsystem::WatchName(R->WatchOnDuty()), R->CountAboard(), R->GetLost().Num(), FMath::RoundToInt(R->Morale() * 100.f), R->MeanTrust() * 100.f, FMath::RoundToInt(R->Cohesion() * 100.f), R->InTrouble().Num()));
	}
	else if (What == TEXT("experience") || What == TEXT("event"))
	{
		// experience <tag> [intensity] [group] [place:<name>] [names...]: dev, until the missions emit their own.
		FCrewExperience E; E.Tag = FName(*Word(2)); E.Intensity = Word(3).IsNumeric() ? FCString::Atof(*Word(3)) : 0.6f;
		int32 i = Word(3).IsNumeric() ? 4 : 3;
		// An optional people or power: a word that is not a modifier, an id or a name aboard.
		if (Args.IsValidIndex(i) && !Args[i].StartsWith(TEXT("place:")) && Args[i].ToLower() != TEXT("choice") && !Args[i].IsNumeric() && Person(i) == nullptr) { E.Group = FName(*Args[i]); ++i; }
		while (i < Args.Num())
		{
			if (Args[i].StartsWith(TEXT("place:"))) { E.Place = Args[i].RightChop(6).Replace(TEXT("_"), TEXT(" ")); ++i; continue; }
			if (Args[i] == TEXT("choice")) { E.bCaptainsChoice = true; ++i; continue; }
			int32 Next = i + 1; if (const FCrewMember* M = Person(i, &Next)) { E.Involved.Add(M->Id); } i = Next;
		}
		if (E.Tag.IsNone()) { Say(TEXT("experience <tag> [intensity] [group] [place:<name>] [choice] [names]"), FColor::Orange); return; }
		E.Text = FString::Printf(TEXT("%s%s%s"), *E.Tag.ToString().Replace(TEXT("."), TEXT(": ")), E.Group.IsNone() ? TEXT("") : *(TEXT(" with the ") + E.Group.ToString()), E.Place.IsEmpty() ? TEXT("") : *(TEXT(" at ") + E.Place));
		R->Experience(E);
		Say(FString::Printf(TEXT("Experience %s (%.1f) lived; trust now %+.0f, cohesion %d%%"), *E.Tag.ToString(), E.Intensity, R->MeanTrust() * 100.f, FMath::RoundToInt(R->Cohesion() * 100.f)));
	}
	else if (What == TEXT("incident"))
	{
		int32 Next = 3; const FCrewMember* A = Person(2, &Next); const FCrewMember* B = A ? Person(Next) : nullptr;
		if (!A || !B) { Say(TEXT("incident <offender> <the one it was said to>"), FColor::Orange); return; }
		Say(R->DevIncident(A->Id, B->Id) ? FString::Printf(TEXT("Words from %s to %s; answer it or let it pass"), *A->Styled(), *B->Styled()) : TEXT("No incident"), FColor::Orange);
	}
	else if (What == TEXT("trust") || What == TEXT("cohesion"))
	{
		int32 Low = 0, High = 0; for (const FCrewMember& M : R->GetRoster()) { if (M.IsAboard()) { if (M.Trust < -0.3f) { ++Low; } if (M.Trust > 0.5f) { ++High; } } }
		Say(FString::Printf(TEXT("Trust in the captain %+.0f on average: %d would follow you anywhere, %d have lost faith. Cohesion %d%%."), R->MeanTrust() * 100.f, High, Low, FMath::RoundToInt(R->Cohesion() * 100.f)), FColor::Cyan, 12.f);
		for (const FCrewMember& M : R->GetRoster()) { if (M.IsAboard() && M.Trust < -0.3f) { Say(FString::Printf(TEXT("   %s trusts you %+.0f"), *M.Styled(), M.Trust * 100.f), FColor::White, 12.f); } }
	}
	else if (What == TEXT("list"))
	{
		ECrewDepartment D; const bool bDept = ParseDepartmentSafe(Word(2), D);
		int32 N = 0;
		for (const FCrewMember& M : R->GetRoster())
		{
			if (!bDept && !(M.bHead || M.bSecond)) { continue; }
			if (bDept && M.Department != D) { continue; }
			if (N >= 40) { break; }
			++N;
			Say(FString::Printf(TEXT("   %3d %-26s %-12s %-20s %-5s mood %d%% %s"), M.Id, *M.Styled(), *UCrewRosterSubsystem::DepartmentName(M.Department), *M.Posting, *UCrewRosterSubsystem::WatchName(M.Watch), FMath::RoundToInt(M.Mood * 100.f), *UCrewRosterSubsystem::ConditionName(M.Condition)), FColor::White, 15.f);
		}
		Say(bDept ? FString::Printf(TEXT("%s: %d shown"), *UCrewRosterSubsystem::DepartmentName(D), N) : TEXT("Senior staff (ship crew list <department> for the rest)"));
	}
	else if (What == TEXT("trouble"))
	{
		for (int32 Id : R->InTrouble())
		{
			const FCrewMember* M = R->Find(Id); if (!M) { continue; }
			float Worst = 1.f; int32 Wi = 0; for (int32 i = 0; i < M->Needs.Num(); ++i) { if (M->Needs[i] < Worst) { Worst = M->Needs[i]; Wi = i; } }
			Say(FString::Printf(TEXT("   %3d %-26s mood %d%% stress %d%% %s, wants for %s"), M->Id, *M->Styled(), FMath::RoundToInt(M->Mood * 100.f), FMath::RoundToInt(M->Stress * 100.f), *UCrewRosterSubsystem::ConditionName(M->Condition), *UCrewRosterSubsystem::NeedName((ECrewNeed)Wi).ToLower()), FColor::White, 15.f);
		}
		Say(FString::Printf(TEXT("%d in trouble"), R->InTrouble().Num()));
	}
	else if (What == TEXT("show") || What == TEXT("file"))
	{
		const FCrewMember* M = Person(2);
		if (!M) { Say(TEXT("Who? ship crew show <name|id>"), FColor::Orange); return; }
		Say(FString::Printf(TEXT("%s (%d): %s, %s dept, %s, %s watch, %s; %s, %d, of %s; %s"), *M->Styled(), M->Id, *UCrewRosterSubsystem::RankName(M->Rank), *UCrewRosterSubsystem::DepartmentName(M->Department), *M->Posting, *UCrewRosterSubsystem::WatchName(M->Watch), *UCrewRosterSubsystem::ConditionName(M->Condition), *M->Species, M->Age, *M->Home, *M->Backstory), FColor::White, 20.f);
		FString Sk; for (int32 i = 0; i < M->Skills.Num(); ++i) { if (M->Skills[i] >= 30.f) { Sk += FString::Printf(TEXT("%s %d  "), *UCrewRosterSubsystem::SkillName((ECrewSkill)i), FMath::RoundToInt(M->Skills[i])); } }
		FString Fa; for (int32 i = 0; i < M->Facets.Num(); ++i) { Fa += FString::Printf(TEXT("%s %d  "), *UCrewRosterSubsystem::FacetName((ECrewFacet)i).Left(3), FMath::RoundToInt(M->Facets[i])); }
		Say(TEXT("   skills: ") + Sk, FColor::White, 20.f); Say(TEXT("   facets: ") + Fa, FColor::White, 20.f);
		FString Tr; for (FName T : M->Traits) { Tr += UCrewRosterSubsystem::TraitText(T) + TEXT("; "); } if (!Tr.IsEmpty()) { Say(TEXT("   ") + Tr, FColor::White, 20.f); }
		FString Nd; for (int32 i = 0; i < M->Needs.Num(); ++i) { Nd += FString::Printf(TEXT("%s %d%%  "), *UCrewRosterSubsystem::NeedName((ECrewNeed)i).ToLower(), FMath::RoundToInt(M->Needs[i] * 100.f)); }
		Say(FString::Printf(TEXT("   mood %d%% stress %d%%  %s now: %s, %s"), FMath::RoundToInt(M->Mood * 100.f), FMath::RoundToInt(M->Stress * 100.f), *Nd, *UCrewRosterSubsystem::ActivityName(M->Activity).ToLower(), *M->Where), FColor::White, 20.f);
		for (const FCrewWant& W : M->Wants) { Say(FString::Printf(TEXT("   %s %s%s"), W.bFear ? TEXT("fears") : (W.bGranted ? TEXT("had") : TEXT("wants")), *W.Text, W.bGranted ? TEXT(" (granted)") : TEXT("")), FColor::White, 20.f); }
		for (const FCrewRelationship& Rl : M->Relationships) { const FCrewMember* O = R->Find(Rl.Other); if (O && FMath::Abs(Rl.Affinity) > 0.3f) { Say(FString::Printf(TEXT("   %s: %s (%+.0f)"), *UCrewRosterSubsystem::RelationName(Rl.Kind), *O->Styled(), Rl.Affinity * 100.f), FColor::White, 20.f); } }
		for (const FCrewTie& T : M->Ties) { Say(FString::Printf(TEXT("   %s: %s, %s %s"), T.bFamily ? TEXT("family") : TEXT("friend"), *T.Name, *T.Relation, *T.Where()), FColor::White, 20.f); }
		Say(FString::Printf(TEXT("   trusts the captain %+.0f"), M->Trust * 100.f), FColor::White, 20.f);
		for (const FCrewBias& B : M->Biases) { if (FMath::Abs(B.Disposition) < 0.08f) { continue; } Say(FString::Printf(TEXT("   %s %ss (%+.0f): %s"), B.Disposition < -0.4f ? TEXT("hates") : B.Disposition < 0.f ? TEXT("wary of") : B.Disposition > 0.4f ? TEXT("admires") : TEXT("warm to"), *B.Group.ToString(), B.Disposition * 100.f, *B.Reason), FColor::White, 20.f); }
		for (const FCrewSuspicion& Su : M->Suspicions) { if (const FCrewMember* O = R->Find(Su.Of)) { Say(FString::Printf(TEXT("   suspects %s: %s (%.0f)"), *O->Styled(), *Su.Why, Su.Weight * 100.f), FColor::White, 20.f); } }
		for (int32 i = FMath::Max(0, M->History.Num() - 6); i < M->History.Num(); ++i) { Say(FString::Printf(TEXT("   %.1f %s"), M->History[i].Stardate, *M->History[i].Text), FColor::White, 20.f); }
	}
	else if (What == TEXT("promote") || What == TEXT("demote") || What == TEXT("commend") || What == TEXT("reprimand") || What == TEXT("discharge"))
	{
		int32 Next = 3; const FCrewMember* M = Person(2, &Next);
		if (!M) { Say(TEXT("Who?"), FColor::Orange); return; }
		bool bOk = false;
		if (What == TEXT("promote")) { bOk = R->Promote(M->Id, Reply); }
		else if (What == TEXT("demote")) { bOk = R->Demote(M->Id, Reply); }
		else if (What == TEXT("commend")) { bOk = R->Commend(M->Id, Rest(Next), Reply); }
		else if (What == TEXT("reprimand")) { bOk = R->Reprimand(M->Id, Rest(Next), Reply); }
		else { bOk = R->Discharge(M->Id, Reply); }
		Say(Reply, bOk ? FColor::Cyan : FColor::Orange);
	}
	else if (What == TEXT("watch"))
	{
		int32 Next = 3; const FCrewMember* M = Person(2, &Next);
		const FString W = Word(Next).ToLower();
		const ECrewWatch Shift = W.StartsWith(TEXT("b")) ? ECrewWatch::Beta : W.StartsWith(TEXT("g")) ? ECrewWatch::Gamma : ECrewWatch::Alpha;
		if (!M) { Say(TEXT("Who?"), FColor::Orange); return; }
		R->SetWatch(M->Id, Shift, Reply); Say(Reply);
	}
	else if (What == TEXT("post"))
	{
		int32 Next = 3; const FCrewMember* M = Person(2, &Next);
		ECrewDepartment D;
		if (!M) { Say(TEXT("Who?"), FColor::Orange); return; }
		if (!UCrewRosterSubsystem::ParseDepartment(Word(Next), D)) { Say(TEXT("post <name> <department> [compartment words]"), FColor::Orange); return; }
		R->SetPosting(M->Id, D, Rest(Next + 1), Reply); Say(Reply);
	}
	else if (What == TEXT("leave"))
	{
		int32 Next = 3; const FCrewMember* M = Person(2, &Next);
		if (!M) { Say(TEXT("Who?"), FColor::Orange); return; }
		R->GrantLeave(M->Id, Word(Next).IsNumeric() ? FCString::Atoi(*Word(Next)) : 3, Reply); Say(Reply);
	}
	else if (What == TEXT("talk"))
	{
		int32 Next = 3; const FCrewMember* M = Person(2, &Next);
		if (!M) { Say(TEXT("Who?"), FColor::Orange); return; }
		const bool bOk = R->Talk(M->Id, Word(Next).IsEmpty() ? TEXT("listen") : Word(Next), Reply); Say(Reply, bOk ? FColor::Cyan : FColor::Orange, 12.f);
	}
	else if (What == TEXT("recruits"))
	{
		if (R->GetRecruits().Num() == 0) { Say(TEXT("No recruits offered: resupply alongside a station first"), FColor::Orange); return; }
		const TArray<FCrewMember>& Rc = R->GetRecruits();
		for (int32 i = 0; i < Rc.Num(); ++i) { Say(FString::Printf(TEXT("   %d  %-26s %-12s %s %d  %s"), i, *Rc[i].Styled(), *UCrewRosterSubsystem::DepartmentName(Rc[i].Department), *UCrewRosterSubsystem::SkillName(UCrewRosterSubsystem::SkillOf(Rc[i].Department)), FMath::RoundToInt(Rc[i].Skill(UCrewRosterSubsystem::SkillOf(Rc[i].Department))), *Rc[i].Backstory), FColor::White, 15.f); }
		Say(FString::Printf(TEXT("Recruits at %s; ship crew signon <n>"), *R->GetRecruitStation()));
	}
	else if (What == TEXT("signon")) { if (!Word(2).IsNumeric()) { Say(TEXT("signon <n> (ship crew recruits lists them)"), FColor::Orange); return; } const bool bOk = R->SignOn(FCString::Atoi(*Word(2)), Reply); Say(Reply, bOk ? FColor::Cyan : FColor::Orange); }
	else if (What == TEXT("transfer")) { TArray<FString> A2 = Args; A2[1] = TEXT("transfer"); HandleFleetCommand(A2); }
	else if (What == TEXT("memorial")) { Say(R->Memorial(), FColor::Cyan, 12.f); if (Systems) { Systems->ReportAs(TEXT("The captain"), TEXT("All hands: a memorial for those we have lost."), FLinearColor(0.8f, 0.8f, 1.f)); } }
	else if (What == TEXT("check"))
	{
		ECrewSkill S;
		if (!UCrewRosterSubsystem::ParseSkill(Word(2), S)) { Say(TEXT("check <skill> <difficulty> [names]"), FColor::Orange); return; }
		const float Diff = Word(3).IsNumeric() ? FCString::Atof(*Word(3)) : 50.f;
		TArray<int32> Ids; int32 i = 4; FName Group;
		while (i < Args.Num()) { if (Args[i].StartsWith(TEXT("group:"))) { Group = FName(*Args[i].RightChop(6)); ++i; continue; } int32 Next = i + 1; if (const FCrewMember* M = Person(i, &Next)) { Ids.Add(M->Id); } i = Next; }
		const FCrewCheck C = R->Check(S, Diff, Ids, 0.f, Group);
		Say(C.Summary, C.bSuccess ? FColor::Green : FColor::Orange, 12.f);
	}
	else if (What == TEXT("time"))
	{
		const int32 H = Word(2).IsNumeric() ? FCString::Atoi(*Word(2)) : 24;
		FCrewShipState St; St.Alert = Systems ? Systems->GetAlert() : EAlertState::Green;
		R->DevAdvanceHours(H, St);
		Say(FString::Printf(TEXT("%d ship's hours lived: stardate %s, morale %d%%"), H, *R->StardateText(), FMath::RoundToInt(R->Morale() * 100.f)));
	}
	else if (What == TEXT("stardate")) { Say(FString::Printf(TEXT("Stardate %s, %02d:00, %s watch, day %d aboard"), *R->StardateText(), R->GetHourOfDay(), *UCrewRosterSubsystem::WatchName(R->WatchOnDuty()), R->GetDay())); }
	else if (What == TEXT("reset")) { R->NewComplement(Word(2).IsNumeric() ? FCString::Atoi(*Word(2)) : 0); if (Systems) { Systems->ResetCountsFromRoster(); } Say(FString::Printf(TEXT("New complement of %d"), R->GetRoster().Num()), FColor::Orange); }
	else if (What == TEXT("lost")) { for (const FCrewMember& L : R->GetLost()) { Say(FString::Printf(TEXT("   %s, %s"), *L.Styled(), L.History.Num() ? *L.History.Last().Text : TEXT("")), FColor::White, 15.f); } Say(FString::Printf(TEXT("%d lost"), R->GetLost().Num())); }
	else { Say(TEXT("ship crew list [dept] | show <name> | trouble | promote|demote|commend|reprimand <name> | watch <name> a|b|g | post <name> <dept> | leave <name> [days] | talk <name> listen|encourage|order|promise | recruits | signon <n> | discharge <name> | transfer <name> <ship> | memorial | lost | check <skill> <difficulty> [names] | time <hours> | stardate | reset [seed]"), FColor::Orange, 12.f); }
}

void AStarshipPawn::MarkFarShadowCasters()
{
	// While the player is on foot the sun's near cascades cover 400 m and far cascades the rest, and only parts
	// flagged for them cast there: every shadowing part of the craft, so she still shadows the ground beside a
	// person on the surface.
	TInlineComponentArray<UPrimitiveComponent*> Parts;
	GetComponents<UPrimitiveComponent>(Parts);
	for (UPrimitiveComponent* P : Parts)
	{
		if (P && P->CastShadow && !P->bCastFarShadow)
		{
			P->bCastFarShadow = true;
			P->MarkRenderStateDirty();
		}
	}
}

void AStarshipPawn::OnShuttleDocked(AShuttlecraftPawn* Shuttle)
{
	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	const bool bPlayerAboard = PC && PC->GetPawn() == Shuttle;
	if (bPlayerAboard)
	{
		PC->Possess(this);
		ApplyViewVisibility();
		if (AStarshipHUD* H = Cast<AStarshipHUD>(PC->GetHUD()))
		{
			if (H->NavTarget == this) { H->ClearNavTarget(); }
		}
	}
	if (StarSphere) { StarSphere->SetVisibility(!bStarFieldHidden); }
	if (DistantStars) { DistantStars->SetVisibility(true, true); }
	if (Shuttle)
	{
		CollisionBox->IgnoreActorWhenMoving(Shuttle, false);
		Shuttle->Destroy();
	}
	ActiveShuttle = nullptr;
	if (Interior) { Interior->SetBayShuttleShown(true); }
	if (BayDoors)
	{
		TWeakObjectPtr<AStarshipPawn> Self(this);
		GetWorldTimerManager().SetTimer(BayDoorTimer, FTimerDelegate::CreateLambda([Self]() { if (Self.IsValid()) { Self->OpenBayDoors(false); } }), 1.5f, false);
	}
	// Home through the bay: out of the shuttle on foot beside her, the officer keeping the conn until the captain
	// reaches the chair.
	if (bPlayerAboard && Interior && !ActivePerson.IsValid() && PutAboard(EShipRoom::ShuttleBay, true))
	{
		ScreenMessage(TEXT("Shuttle docked. On your feet in the bay: the turbolift takes you to the bridge."), FColor::Cyan, 8.f);
		UE_LOG(LogTemp, Log, TEXT("Shuttle docked; captain on foot in the bay"));
		return;
	}
	if (Systems) { Systems->TakeConn(); }
	ScreenMessage(TEXT("Shuttle docked"), FColor::Cyan);
}

TConstArrayView<const TCHAR*> AStarshipPawn::ConsoleHelp()
{
	static const TCHAR* Lines[] = {
		TEXT("ship nav target <name> | nav next | nav clear | nav filter [all|stars|worlds|moons|stations|ships|nebulae] | nav markers | nav map"),
		TEXT("ship autopilot [warp|impulse|off] [standoff km] [seconds]      ship jump  (to the nav target, dev)"),
		TEXT("ship cruise <seconds> [level] <x> <y> <z> ...  (for filming: fly a smooth curve through those points, in radii of the nav target, x toward its star, z up its pole)"),
		TEXT("ship warp [on|off] | warpfactor <f> | impulse <1-4> | throttle <0-1> | stop | orbit [on|off]"),
		TEXT("ship clock [<scale 1-3600>|up|down]  (the game clock; 8 and 9 step it; held at x1 in a fight, near a body, in a warp transition)"),
		TEXT("ship chart [list|here|name <name>|reveal <designation>|contacts|reset]  (the sector catalogue: uncharted stars, charted by arrival; the peoples met)"),
		TEXT("ship frontier [list|propose <outpost|colony|starbase> [<system>]|dev found <kind> [<system>]|reset]  (the Federation's outposts, colonies and starbases in charted space)"),
		TEXT("ship impact [status|raise [<world>]|deflect|shatter|hit]  (a rock on a course for an inhabited world; the dev ops for testing)"),
		TEXT("ship camera [chase|bridge|cinematic|front|port|starboard|top|bottom|stern] | zoom <x> | look <yaw> <pitch> [s]"),
		TEXT("ship warpvis [classic|real] | cscale <0..1> | systems | shipwarp [km] [far]"),
		TEXT("ship meet <borg|stranger|klingon|romulan|orion|andorian|vulcan|tellarite|freighter|a class> [km] [degrees off the bow]  (another ship, whenever one is wanted; the Borg come for you from 200 km)"),
		TEXT("ship hover <m> [canyon] | hover off | terrain goto <canyon|mesa|badlands|cliffs|city|mountain|dune|coast|river|stream|lake|lake:<pink, peat, algae...>|meeting|fall|delta|estuary|linea|green|forest|giants|geology|land|substellar|ring|nightcap|arch|monolith|greatring|reef|mound|shell|skyrock|landmark|geyser|spring|steam|mud|plume> <alt m> [across|sun|away|along|uphill|giant] [night] [off <m>|near|at] | terrain watch <geyser|spring|steam|mud|plume|dir:x,y,z> [m off] [m up] [degrees round] | terrain watch off | terrain rocks [on|off|density <x>|check]"),
		TEXT("ship fauna [status|on|off|density <x>|only <flier|herd|mote|leaper|floater|all>|startle|time <s>|strange <0..1>|cells|plans|habitat [km]] | fauna goto <flier|herd|leaper|floater> <alt m> [night] [species <n>] | fauna goto mote <alt m> [night|dusk|day] | fauna watch [kind|any] [m] [low|off]  (the animals of the world below: flocks, herds, motes, leaping fish, the strange worlds' sky-jellies; slonk.Fauna.Splash 0 throws no splashes)"),
		TEXT("ship target [nearest|clear] | phasers [off] | torpedo | tractor | spawnplanet <archetype> [radius km] [hazy] [strange <0..1>] [seed <n>] [locked] [day <hours>] [storms <kind>] [star <m|k|g|f|a>] [geology <kind>] [landmarks <kind|all>] [kind <rocky|icy|lava>] | people [none|stone|iron|industrial|modern|starfaring] [organic] [cliff]"),
		TEXT("ship shuttle  (launch the shuttlecraft; aboard it, dock when the bay is within 500 m) | ship takeoff | ship bay [open|close]"),
		TEXT("ship stand | ship away  (out of the chair, and out by the airlock; on foot the word is away: away use | away board | away jump | away boots on|off)"),
		TEXT("ship scan [stop]  (sensors on the locked / nav target; landed: survey the ground) | ship sweep  (what is cloaked within 12 km, for a moment) | ship science [reset]"),
		TEXT("ship snare [shadow|lurk|call|off] [true|false]  (somebody lies in wait, or calls for help, at once; true and false: whether harm is meant) | ship snare <callout|ask|accuse>  (what we say to it) | ship probe  (one sent to look)"),
		TEXT("ship ui menu | chart | science | engineering | tactical | medical | crew | msd | controls | settings | close | click <button> | key <key>   (the LCARS panels)"),
		TEXT("ship crew list [dept] | show <name> | trouble | promote|demote|commend|reprimand <name> [why] | watch <name> alpha|beta|gamma | post <name> <dept> | leave <name> [days] | talk <name> listen|encourage|order|promise | recruits | signon <n> | discharge <name> | memorial | check <skill> <difficulty> [group:<people>] [names] | experience <tag> [intensity] [group] [place:<name>] [choice] [names] | trust | time <hours> | stardate | reset [seed]"),
		TEXT("ship say <an order in plain words>  (hail the Long Haul; twenty degrees to port; come to 213 mark 15; ahead one quarter; raise shields)"),
		TEXT("ship voice off | held | always  (orders by voice: not at all, while Left Ctrl or the button is held, or all the time) | ship voice play <file.wav>  (a recording, as if it had just been said)"),
		TEXT("ship pointer on|off | click <x> <y> [right|middle] | pick <name> | drag <x> <y> <dx> <dy> [right|middle]  (the mouse, at a place in the window from 0 to 1)"),
		TEXT("ship consoles [save | <0-15>]  (the bridge's live screens: what they cost; all of them as pictures into Saved/Consoles; on foot on the bridge, to stand before one)"),
		TEXT("ship order alert red|yellow|green | power <system>|balance | repair <system>|auto | shields fore|aft|port|starboard|even | triage critical|walking | resupply | report"),
		TEXT("ship mission [list|log|inbox|read <n>|show <id>|accept <id>|act [<id>] <option>|party <id> <names>|abandon <id>|here <id>|reset]  (the missions, as their panel has them)"),
		TEXT("ship fleet [list|show <ship>|transfer <name> <ship>|request <ship> <name>|reset] | fleet trouble <ship> [<kind>] | fleet work|mission|summon <ship>  (Starfleet's other ships; the last four for testing)"),
		TEXT("ship flora [status|plans|strange <0..1>|star <m|k|g|f|a>] | flora goto <cover|bush|tree|cold|giant|slot <n>> <alt m> [night]"),
		TEXT("ship weather here | weather goto <rain|snow|storm|fog|seafog> [m up] | weather flash [km] [degrees] [ground|cloud]  (what falls here, where to find it, and a lightning flash now)"),
		TEXT("ship aurora | aurora storm [0..1] | aurora cme [0..1] [hours] | aurora goto [km] [degrees off] | aurora ground [km]  (a world's auroras, a storm from its star, and where to see them)"),
		TEXT("ship wormhole spawn [throat km] | wormhole info | wormhole goto <throat radii> | wormhole fly <km/s> | wormhole remove  (a pair of mouths, for testing)"),
		TEXT("ship spacedock [<bay 1-3>] [<diameters out>] | spacedock in <seconds>  (for filming: before an entrance of the nearest Spacedock, and in by it)"),
		TEXT("ship script <file>  (a file of these, a line each, without the word ship) | ship exec <console command>"),
	};
	return Lines;
}

void AStarshipPawn::ScreenMessage(const FString& Text, FColor Color, float Seconds) const
{
	USlonkUIRoot::Message(this, Text, Color, Seconds);
}

void AStarshipPawn::StartScript(const FString& Path)
{
	ScriptLines.Reset();
	ScriptLine = 0;
	ScriptWaitUntil = 0.0;
	bScriptWaitPilot = false;
	if (!FFileHelper::LoadFileToStringArray(ScriptLines, *Path)) { UE_LOG(LogTemp, Warning, TEXT("Script: cannot read %s"), *Path); return; }
	UE_LOG(LogTemp, Log, TEXT("Script: %s, %d lines"), *Path, ScriptLines.Num());
}

void AStarshipPawn::TickGroundWatch()
{
	const APlanetBody* Planet = GroundWatch.IsSet() ? GroundWatch->Planet.Get() : nullptr;
	if (!Planet || !Planet->Terrain || !FaunaWatchCamera)
	{
		GroundWatch.Reset();
		if (APlayerController* PC = GetWorld()->GetFirstPlayerController()) { if (PC->GetPawn()) { PC->SetViewTarget(PC->GetPawn()); } }
		return;
	}
	const FTransform& TT = Planet->Terrain->GetComponentTransform();
	const FVector From = TT.TransformPositionNoScale(GroundWatch->FromLocal), At = TT.TransformPositionNoScale(GroundWatch->AtLocal);
	FaunaWatchCamera->SetActorLocationAndRotation(From, FRotationMatrix::MakeFromXZ(At - From, (From - Planet->GetActorLocation()).GetSafeNormal()).ToQuat());
}

void AStarshipPawn::TickFaunaWatch()
{
	// The watched flock, from behind and to one side of its flight, a little above it, looking at it.
	APlanetBody* Planet = Movement ? Cast<APlanetBody>(Movement->GroundBody.Get()) : nullptr;
	const UPlanetFaunaComponent* F = Planet ? Planet->Fauna.Get() : nullptr;
	FVector Pos; FQuat Rot;
	if (!F || !FaunaWatchCamera || !F->GetDrawnGroupPose(FaunaWatchId, Pos, Rot))
	{
		FaunaWatchId = 0;
		if (APlayerController* PC = GetWorld()->GetFirstPlayerController()) { if (PC->GetPawn()) { PC->SetViewTarget(PC->GetPawn()); } }
		return;
	}
	const FVector Fwd = Rot.GetForwardVector(), Up = (Pos - Planet->GetActorLocation()).GetSafeNormal();
	const FVector Side = FVector::CrossProduct(Up, Fwd).GetSafeNormal();
	FVector Cam = Pos - Fwd * FaunaWatchDistCm + Side * (FaunaWatchDistCm * 0.6) + Up * (FaunaWatchDistCm * (bFaunaWatchLow ? -0.25 : 0.2));
	if (F->GetDrawnGroupKind(FaunaWatchId) == EFaunaKind::Leaper)
	{
		// A leaping shoal from behind and to one side of the way it swims, a third of the distance over the sea's level, or
		// from a wader's eye height with low (as someone on a shore would see it).
		const FVector Centre = Planet->GetActorLocation();
		const FVector Flat = Pos - Fwd * FaunaWatchDistCm + Side * (FaunaWatchDistCm * 0.6);
		Cam = Centre + (Flat - Centre).GetSafeNormal() * (Planet->GetRadiusCm() + (bFaunaWatchLow ? 170.0 : FaunaWatchDistCm * 0.33));
	}
	else if (F->GetDrawnGroupKind(FaunaWatchId) == EFaunaKind::Herd && Planet->Terrain)
	{
		// A herd from a third of the distance over the drawn ground there, or from a walker's eye height with low (as
		// someone on foot would see it).
		const FVector Centre = Planet->GetActorLocation();
		const FVector Flat = Pos - Fwd * FaunaWatchDistCm + Side * (FaunaWatchDistCm * 0.6);
		const double Ground = Planet->Terrain->SurfaceHeightAtWorld(Flat);
		Cam = Centre + (Flat - Centre).GetSafeNormal() * (Planet->GetRadiusCm() + SlonkTerrain::OverSeaCm(Planet->Terrain->GetParams(), Ground) + (bFaunaWatchLow ? 170.0 : FaunaWatchDistCm * 0.33));
	}
	FaunaWatchCamera->SetActorLocationAndRotation(Cam, FRotationMatrix::MakeFromXZ(Pos - Cam, Up).ToQuat());
}

void AStarshipPawn::TickScript()
{
	// A capture's script from the command line, run once, by the ship the player flies (not every starship pawn in
	// play, nor the shuttle when she is taken out).
	static bool bCommandLineScriptTaken = false;
	if (!bCommandLineScriptTaken && IsPlayerControlled() && !IsShuttle())
	{
		bCommandLineScriptTaken = true;
		FString ScriptPath;
		if (FParse::Value(FCommandLine::Get(), TEXT("SlonkScript="), ScriptPath)) { StartScript(ScriptPath); }
	}
	if (ScriptLine >= ScriptLines.Num()) { return; }
	// The craft the player is flying (the shuttle once it is out), else this ship (which sees to its crew on foot):
	// where the commands go, and whose autopilot "waitpilot" waits for.
	AStarshipPawn* To = this;
	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (PC) { if (AStarshipPawn* Flown = Cast<AStarshipPawn>(PC->GetPawn())) { To = Flown; } }
	const double Now = FApp::GetCurrentTime();
	if (Now < ScriptWaitUntil) { return; }
	if (bScriptWaitPilot && To->AutopilotState != 0) { return; }
	if (bScriptWaitWarp && !(To->Movement && To->Movement->bWarpActive)) { return; }
	if (bScriptWaitFoot && !(PC && Cast<APersonPawn>(PC->GetPawn()))) { return; }
	if (bScriptWaitGlide && To->Movement && (To->Movement->IsGliding() || To->Movement->IsCruising())) { return; }
	if (bScriptWaitWalk && ActivePerson.IsValid() && ActivePerson->IsScriptWalking()) { return; }
	// The land's fine tiles made on every world so far, and their making's time all told: what a wait saw made is the change
	// over it, whichever world the view arrived on.
	auto TilesMade = [this](int32& Made, double& Sec)
	{
		Made = 0; Sec = 0.0;
		if (UWorld* World = GetWorld())
		{
			for (TActorIterator<APlanetBody> It(World); It; ++It)
			{
				if (const FLandDetailTiles* D = It->Terrain ? It->Terrain->GetParams().Detail.Get() : nullptr) { Made += D->NumMade(); Sec += D->MadeSeconds(); }
			}
		}
	};
	if (bScriptWaitTerrain)
	{
		// The ground under the view drawn as finely as it wants: no chunk drawn coarser than wanted, no place bare. The world is
		// the one whose terrain follows the player's view (APlanetBody::TickView: a watch camera's or a walker's view, whatever
		// craft is flown and wherever it is), the nearest such. Its counts are taken once it has been updated for the view every
		// frame for a few since the wait began: the update before a jump knew nothing of the new place, and a world not updated
		// keeps its last update's counts.
		const APlanetBody* Planet = nullptr;
		if (UWorld* World = GetWorld(); World && PC)
		{
			FVector ViewLoc; FRotator ViewRot;
			PC->GetPlayerViewPoint(ViewLoc, ViewRot);
			double Best = TNumericLimits<double>::Max();
			for (TActorIterator<APlanetBody> It(World); It; ++It)
			{
				if (!It->Terrain || It->GetPlayerViewFrame() + 1 < GFrameCounter) { continue; }
				const double Above = FVector::Dist(ViewLoc, It->GetActorLocation()) - It->GetRadiusCm();
				if (Above < Best) { Best = Above; Planet = *It; }
			}
		}
		const UPlanetTerrainComponent* T = Planet ? Planet->Terrain.Get() : nullptr;
		const double Real = FPlatformTime::Seconds() - ScriptWaitTerrainReal;
		const bool bFresh = T && GFrameCounter > FMath::Max(Planet->GetPlayerViewSince(), ScriptWaitTerrainFrame) + 3;
		const bool bSettled = bFresh && T->GetDetailDebt() == 0 && T->GetUncoveredCount() == 0;
		if (bFresh && ScriptWaitUnderfoot < 0.0 && T->GetUnderfootDebt() == 0) { ScriptWaitUnderfoot = Real; }
		if (bFresh && ScriptWaitInSight < 0.0 && T->GetInSightDebt() == 0) { ScriptWaitInSight = Real; }
		// (No world's ground in the view for 10 s: a wait in open space, said so rather than waited out.)
		const bool bNoGround = !T && Real >= FMath::Min(10.0, ScriptWaitTerrainMax);
		if (!bSettled && !bNoGround && Real < ScriptWaitTerrainMax) { return; }
		// (And the land's fine tiles made meanwhile, on every world, and how long their making took all told, across every
		// thread; and how many the view's world holds.)
		int32 Made = 0; double MadeSec = 0.0;
		TilesMade(Made, MadeSec);
		const FLandDetailTiles* Tiles = T ? T->GetParams().Detail.Get() : nullptr;
		const FString TileLine = Tiles ? FString::Printf(TEXT("; the land's fine tiles: %d made in %.1f s of work all told (%d held)"), Made - ScriptWaitTilesMade,
			MadeSec - ScriptWaitTilesSec, Tiles->NumTiles()) : FString();
		const FString Underfoot = ScriptWaitUnderfoot >= 0.0 ? FString::Printf(TEXT("; right under the pawn after %.1f s%s"), ScriptWaitUnderfoot,
			ScriptWaitInSight >= 0.0 ? *FString::Printf(TEXT(", on the screen after %.1f s"), ScriptWaitInSight) : TEXT(", not yet all on the screen")) : FString();
		if (T) { T->LogSurfaceCounts(); }
		UE_LOG(LogTemp, Log, TEXT("waitterrain: %s after %.1f s (%.1f s of the app's clock, %llu frames)%s%s%s"),
			bSettled ? TEXT("the ground under the view drawn as wanted") : (T ? TEXT("gave up") : TEXT("no world's ground in the view")),
			Real, Now - ScriptWaitTerrainApp, (unsigned long long)(GFrameCounter - ScriptWaitTerrainFrame),
			T && !bSettled ? *FString::Printf(TEXT(": %d chunks still coarser than wanted, %d places bare"), T->GetDetailDebt(), T->GetUncoveredCount()) : TEXT(""), *Underfoot, *TileLine);
		bScriptWaitTerrain = false;
	}
	bScriptWaitWalk = false;
	bScriptWaitWarp = false;
	bScriptWaitPilot = false;
	bScriptWaitFoot = false;
	bScriptWaitGlide = false;
	while (ScriptLine < ScriptLines.Num())
	{
		const FString L = ScriptLines[ScriptLine++].TrimStartAndEnd();
		if (L.IsEmpty() || L.StartsWith(TEXT("#"))) { continue; }
		UE_LOG(LogTemp, Log, TEXT("Script %d: %s"), ScriptLine, *L);
		if (L.StartsWith(TEXT("wait "))) { ScriptWaitUntil = Now + FCString::Atod(*L.Mid(5)); return; }
		if (L == TEXT("waitpilot")) { bScriptWaitPilot = true; return; }
		if (L == TEXT("waitwarp")) { bScriptWaitWarp = true; return; }
		if (L == TEXT("waitfoot")) { bScriptWaitFoot = true; return; }
		if (L == TEXT("waitglide")) { bScriptWaitGlide = true; return; }
		if (L == TEXT("waitwalk")) { bScriptWaitWalk = true; return; }
		if (L == TEXT("waitterrain") || L.StartsWith(TEXT("waitterrain ")))
		{
			bScriptWaitTerrain = true;
			ScriptWaitTerrainReal = FPlatformTime::Seconds();
			ScriptWaitUnderfoot = -1.0;
			ScriptWaitInSight = -1.0;
			ScriptWaitTerrainApp = Now;
			ScriptWaitTerrainFrame = GFrameCounter;
			// (At most this many seconds of real time, 60 unless given; a limit that is not a number is said so, not taken as 0.)
			ScriptWaitTerrainMax = 60.0;
			if (const FString Arg = L.Mid(11).TrimStartAndEnd(); !Arg.IsEmpty())
			{
				double Max = 0.0;
				if (FDefaultValueHelper::ParseDouble(Arg, Max) && Max > 0.0) { ScriptWaitTerrainMax = Max; }
				else { UE_LOG(LogTemp, Warning, TEXT("waitterrain: '%s' is not a number of seconds over 0; waiting at most 60"), *Arg); }
			}
			TilesMade(ScriptWaitTilesMade, ScriptWaitTilesSec);
			return;
		}
		if (L == TEXT("quit")) { FPlatformMisc::RequestExit(false); return; }
		To->DebugCommand = L;
		To->ProcessDebugCommand();
	}
}

void AStarshipPawn::Ship(const FString& Command)
{
	// Console path: the exec parser hands the rest of the line to the last string parameter.
	DebugCommand = Command;
	ProcessDebugCommand();
}

void AStarshipPawn::AllStop()
{
	if (DockPilot) { DockPilot->Belay(); }
	if (AutopilotState != 0) { SetAutopilot(0, 0.0, 0.f); }
	// (A place by another ship is kept with the throttle; a height over the ground is not, and one that she was on her way to is the one she has.)
	if (HelmPlace.Kind != EHelmPlace::None) { BelayComeAbout(); }
	Evade(false); if (IsBreakingOff()) { BreakFor = -1.f; BelayComeAbout(); }
	if (bKeepsHeight && !bHeightThere && Movement) { if (Movement->AltitudeAGLCm > MostHeightCm) { LeaveHeight(); } else { HeightCm = FMath::Max(Movement->AltitudeAGLCm, Movement->GroundClearanceCm); } }
	if (Movement) { Movement->EndScriptedFlight(); Movement->SetThrottle(0.0); }
	if (WarpDrive && WarpDrive->IsWarpEngaged()) { WarpDrive->DisengageWarp(); }
}

bool AStarshipPawn::IsOnLeg() const { return AutopilotState != 0 || (DockPilot && DockPilot->LegMode() != 0); }

void AStarshipPawn::ToggleAutopilot()
{
	// (Waiting till she is out of the dock, it is called off by the same hand as any other. She is taken out all the same.)
	if (AutopilotState == 0 && DockPilot && DockPilot->HasCourse()) { DockPilot->DropCourse(); return; }
	if (AutopilotState != 0)
	{
		SetAutopilot(0, 0.0, 0.f);
		return;
	}
	AStarshipHUD* H = PlayerHUD();
	FNavObject O;
	if (!H || !H->GetNavTargetInfo(O))
	{
		ScreenMessage(TEXT("AUTOPILOT  no nav target (L selects one)"), FColor::Orange);
		return;
	}
	// Standoffs from the centre: a star is approached to an AU, anything else to 200,000 km or four radii; a warp
	// leg when the target is more than twice that away, else an impulse approach to two radii (five km at least).
	const double Dist = FVector::Dist(O.Location, GetActorLocation());
	const double WarpStandoffCm = O.Kind == ENavObjectKind::Star ? 1.495978707e13 : FMath::Max(2.0e10, O.RadiusCm * 4.0);
	// (Never at warp to a world under glass: she would be past it, and to go to warp by it is to have left it.)
	if (Dist > WarpStandoffCm * 2.0 && WarpDrive && !Cast<AGlassWorld>(O.Actor))
	{
		SetAutopilot(1, WarpStandoffCm / 1.0e5, 1.f); if (AutopilotState == 0) { return; }   // (from a dock she is taken out of it first)
		ScreenMessage(FString::Printf(TEXT("AUTOPILOT  warp %.1f to %s, about %.0f s"), AutopilotCruiseFactor, *O.Label, FMath::Max(AutopilotRealSeconds, (float)(Dist / WarpDrive->GetWarpSpeedForFactor(AutopilotCruiseFactor) / (UGameClockSubsystem::Get(this) ? UGameClockSubsystem::Get(this)->MaxScale : 1.f)))), FColor::Cyan);
	}
	else
	{
		SetAutopilot(2, ImpulseStandoffKm(O), 0.5f); bStandoffByKind = AutopilotState == 2 || (DockPilot && DockPilot->HasCourse());
	}
}

double AStarshipPawn::ImpulseStandoffKm(const FNavObject& O) const
{
	// (To a probe, which is a few metres of it, as near as there is anything to be seen of it. What it is has to be known.)
	const UReadingsComponent::FHeld* Found = UReadingsComponent::FindIn(this, O.Actor);
	const bool bSmall = Found && Found->State >= SlonkReadings::EState::MadeOut && O.Actor->IsA<ASpaceVessel>() && O.RadiusCm < 5.0e3;
	return bSmall ? 0.6 : FMath::Max(5.0e5, O.RadiusCm * 2.0) / 1.0e5;
}

void AStarshipPawn::TickHarbour(float DeltaTime)
{
	if (!Movement) { return; }
	HarbourScanTimer -= DeltaTime;
	if (HarbourScanTimer <= 0.f)
	{
		HarbourScanTimer = 0.5f; HarbourStations.Reset();
		for (TActorIterator<ASpaceStation> It(GetWorld()); It; ++It) { HarbourStations.Add(*It); }
	}
	ASpaceStation* In = nullptr;
	for (const TWeakObjectPtr<ASpaceStation>& S : HarbourStations) { if (S.IsValid() && S->InHarbour(GetActorLocation())) { In = S.Get(); break; } }
	Movement->Harbour = In;
}

static bool IsBeside(const AActor* Other)
{
	const AProceduralStarship* S = Cast<AProceduralStarship>(Other); return S && S->Conduct && S->Conduct->GoesWithUs();
}

FVector AStarshipPawn::WayOf(const AActor* Other)
{
	const AProceduralStarship* S = Cast<AProceduralStarship>(Other); return S && !IsBeside(S) && !S->IsInWarp() ? S->Velocity : FVector::ZeroVector;   // (at warp it is her own affair, and over in a moment)
}

void AStarshipPawn::TickClock(float DeltaTime)
{
	UGameClockSubsystem* Clock = UGameClockSubsystem::Get(this);
	if (!Clock || !IsPlayerControlled()) { return; }   // nobody speaking for the clock (on foot): x1
	// The shuttle is flown in real time: her launch and dock sequences, the ground and the pads are real seconds.
	if (IsShuttle()) { Clock->Allow(1.f, TEXT("aboard the shuttle")); return; }
	float Cap = Clock->MaxScale; FString Why;
	auto Low = [&Cap, &Why](float C, const FString& W) { if (C < Cap) { Cap = C; Why = W; } };
	if (Systems && Systems->GetAlert() == EAlertState::Red) { Low(1.f, TEXT("red alert")); }
	if (Systems && Systems->IsUnderFire()) { Low(1.f, TEXT("under fire")); }
	if (Watch && Watch->IsThreatened()) { Low(1.f, TEXT("an enemy at hand")); }
	if (UShipConductComponent::AboutUs(this)) { Low(1.f, TEXT("something to settle with another ship")); }
	// Held in a fold in time, the watch's hours are spent by what the captain has done in them, not by the reading
	// of the board: the clock runs as the console's does.
	// (A leviathan alongside is the same: what is done under it is what brings it on, never the waiting.)
	if (const UMissionSubsystem* Held = GetGameInstance() ? GetGameInstance()->GetSubsystem<UMissionSubsystem>() : nullptr) { if (Held->IsHeldInTime()) { Low(1.f, TEXT("a fold in time")); } if (Held->IsCompanyAlongside()) { Low(1.f, TEXT("a leviathan alongside")); } if (Held->IsOffGlassWorld()) { Low(1.f, TEXT("a world under glass")); } if (Held->IsHourComing()) { Low(1.f, TEXT("an hour coming")); } if (Held->IsBeforeTheBench()) { Low(1.f, TEXT("before the bench")); } if (Held->IsStormComing()) { Low(1.f, TEXT("a storm coming")); } if (Held->IsAtInquest()) { Low(1.f, TEXT("a salvager coming")); } if (Held->IsAtSentry()) { Low(1.f, TEXT("something watching her")); } if (Held->IsAtArk()) { Low(1.f, TEXT("the old ship by her")); } }
	if (Weapons && Weapons->IsFiringPhasers()) { Low(1.f, TEXT("phasers")); }
	// A torpedo flies in real seconds (the projectile movement, the seek, the fuse): at x60 the ship would overrun
	// her own shot and a target would outrun it, so any torpedo out, anyone's, holds the clock.
	if (APhotonTorpedo::NumInFlight() > 0) { Low(1.f, TEXT("torpedoes in flight")); }
	if (WarpDrive && WarpDrive->IsWarpEngaged() && WarpDrive->GetState() != EWarpState::AtWarp) { Low(1.f, TEXT("warp transition")); }
	if (Movement && Movement->bLanded) { Low(1.f, TEXT("landed")); }
	else if (Movement && Movement->IsLow()) { Low(1.f, TEXT("in atmosphere")); }
	if (TractorBeam && TractorBeam->IsBeamActive()) { Low(1.f, TEXT("tractor beam")); }
	// Under way in a station's harbour, and for some seconds after, so that it does not come and go between two touches of the
	// thrusters. (At rest in a berth, or lying off, the hours may run as fast as they are asked to: the station does not turn then.)
	if (const ASpaceStation* Dock = Movement ? Movement->Harbour.Get() : nullptr)
	{
		const bool bUnderWay = Movement->GetSpeed() > 100.0 || !FMath::IsNearlyZero(Movement->Throttle, 0.001) || !FMath::IsNearlyZero(Movement->LastVerticalInput)
			|| !Movement->LastThrusterInput.IsNearlyZero() || !Movement->LastSteeringInput.IsNearlyZero(0.02);
		HarbourStill = bUnderWay ? 0.f : HarbourStill + DeltaTime;
		if (HarbourStill < 8.f) { Low(1.f, FString::Printf(TEXT("in harbour at %s"), *Dock->GetDisplayName())); }
	}
	else { HarbourStill = 0.f; }
	if (DockHasHelm()) { Low(1.f, TEXT("docking")); }
	// Going through a wormhole is flown in real seconds: the tides go by the speed, and the crossing is one frame.
	if (Movement && Movement->GetWormhole()) { Low(1.f, TEXT("a wormhole")); }
	// Anything we are closing on: a body ten real seconds away at the closing rate holds x1, a hundred seconds away
	// x100, the square of the ratio. The hold tightens late, so an approach takes seconds and not the long tail a
	// hold proportional to the distance would give (the scale keeps the ship from carrying through a world or past
	// a station in one dilated frame; the autopilot's own schedule runs inside it).
	if (Movement)
	{
		ClockScanTimer -= DeltaTime;
		if (ClockScanTimer <= 0.f)
		{
			ClockScanTimer = 0.5f; ClockBodies.Reset();
			for (TActorIterator<APlanetBody> It(GetWorld()); It; ++It) { ClockBodies.Add({ *It, It->GetRadiusCm(), It->GetDisplayName() }); }
			for (TActorIterator<AStarBody> It(GetWorld()); It; ++It) { ClockBodies.Add({ *It, It->GetRadiusCm(), It->StarName.IsEmpty() ? It->GetActorNameOrLabel() : It->StarName }); }
			for (TActorIterator<ASpaceStation> It(GetWorld()); It; ++It) { ClockBodies.Add({ *It, (double)It->SizeCm * 4.0, It->GetDisplayName() }); }
			for (TActorIterator<AImpactor> It(GetWorld()); It; ++It) { ClockBodies.Add({ *It, (double)It->Radius * 6.0, It->GetDisplayName() }); }   // a rock comes to the ship at 25 km/s
			// The ship that is marked, if it is one: whoever is making for her does not want to be past her in a frame. (One beside us
			// in company, or that we are in formation with, we are not making for: we are there.)
			if (AStarshipHUD* H = PlayerHUD()) { FNavObject Mark; if (H->GetNavTargetInfo(Mark) && Cast<ASpaceVessel>(Mark.Actor) && !Cast<ASpaceStation>(Mark.Actor) && !IsBeside(Mark.Actor) && !(Movement->bOrbitHold && Movement->OrbitBody == Mark.Actor)) { ClockBodies.Add({ Mark.Actor, Mark.RadiusCm * 4.0, Mark.Label }); } }
			// A wormhole's mouth by its reach, where the ship is taken into it.
			for (TActorIterator<AWormholeMouth> It(GetWorld()); It; ++It) { ClockBodies.Add({ *It, It->ReachRadii * It->RhoCm, TEXT("a wormhole") }); }
		}
		const FVector Here = GetActorLocation();
		for (const FClockBody& B : ClockBodies)
		{
			const AActor* A = B.Actor.Get(); if (!A) { continue; }
			const FVector To = A->GetActorLocation() - Here; const double Dist = To.Size();
			if (Dist < 1.0) { continue; }
			// The ship's velocity less a rock's own: a rock closing on a ship at rest holds the clock all the same. (And less another ship's.)
			const AImpactor* Rock = Cast<AImpactor>(A);
			const double Closing = FVector::DotProduct(Movement->Velocity - (Rock ? Rock->GetVelocity() : WayOf(A)), To / Dist);
			if (Closing <= 1.0) { continue; }
			const double Seconds = FMath::Max(Dist - B.RadiusCm, 0.0) / Closing;
			Low((float)UStarshipMovementComponent::ClockToGo(Seconds), FString::Printf(TEXT("closing on %s"), *B.Name));
		}
		// On an impulse leg, by the speed that she may have there and not the one she has: she is to turn to it and get under way at the same clock.
		// (Not on her way out round a world, at a fraction of that: it would be minutes.)
		if (AutopilotState == 2 && NavDistanceKm > 0.f && !bAutopilotClimb)
		{
			const double Left = FMath::Max((double)NavDistanceKm * 1.0e5 - AutopilotStandoffCm, 0.0);
			Low((float)UStarshipMovementComponent::ClockToGo(Left / FMath::Max(UStarshipMovementComponent::ApproachSpeed(Left, Movement->ImpulseAcceleration, Movement->FullImpulseSpeed, AutopilotSeconds), 1.0)), TEXT("closing on her mark"));
		}
	}
	if (HelmPlace.Kind != EHelmPlace::None) { Low(PlaceClock(), TEXT("keeping our place by another ship")); }
	Clock->Allow(Cap, Why);
}

void AStarshipPawn::StepTimeScale(int32 Direction)
{
	UGameClockSubsystem* Clock = UGameClockSubsystem::Get(this);
	if (!Clock) { return; }
	if (Direction != 0) { Clock->StepRequested(Direction); }
	const FString Hold = Clock->HoldReason();
	const FString T = Hold.IsEmpty() ? FString::Printf(TEXT("TIME %s"), *UGameClockSubsystem::Format(Clock->GetRequested())) : FString::Printf(TEXT("TIME %s asked; held at %s: %s"), *UGameClockSubsystem::Format(Clock->GetRequested()), *UGameClockSubsystem::Format(Clock->GetScale()), *Hold);
	ScreenMessage(T, FColor::Cyan, 3.f);
	UE_LOG(LogTemp, Log, TEXT("Clock: %s"), *T);
}

void AStarshipPawn::ComeAbout(const FVector& Dir)
{
	BelayComeAbout(); bKeepsWay = false; NoseGoal.Reset(); NoseDelay = 0.f; if (DockPilot) { DockPilot->Belay(); }
	ComeAboutTo = Dir.GetSafeNormal();
	ComeAboutTime = ComeAboutTo.IsNearlyZero() ? 0.f : 40.f;
	ComeAboutWas = ComeAboutError();
	// (A nose swung round with way on her is a course changed, maybe into something; and a held orbit turns it back.)
	if (ComeAboutTime > 0.f)
	{
		if (AutopilotState != 0) { SetAutopilot(0, 0.0, 0.f); }
		SetOrbitHold(false);
		if (Movement) { Movement->SetThrottle(0.0); }
	}
}

float AStarshipPawn::HelmWits() const { return Systems ? Systems->WitsAt(EStation::Helm) : 0.5f; }

void AStarshipPawn::SteerTo(const FVector& Dir, const FString& Goal, AActor* On)
{
	const FVector To = Dir.GetSafeNormal();
	if (To.IsNearlyZero()) { return; }
	if (AutopilotState != 0) { SetAutopilot(0, 0.0, 0.f); }
	SetOrbitHold(false);
	BreakFor = -1.f; BelayComeAbout(); bKeepsWay = true; if (DockPilot) { DockPilot->Belay(); }
	ComeAboutTo = To; ComeAboutWas = ComeAboutError(); NoseOn = On; bNoseKept = On != nullptr; NoseGoal = Goal;
	// (At warp she answers the helm at a third of the rate: right round may take her a minute.)
	ComeAboutTime = 120.f; NoseDelay = FMath::Lerp(0.9f, 0.15f, HelmWits());
}

FVector AStarshipPawn::HeadingOff(const FVector& From, const FVector2D& UpAndOver) const
{
	// (Pitched up out of the plane of the turn, so that ninety to starboard and ten up is just that.)
	const FQuat Frame = FRotationMatrix::MakeFromXZ(From, GetActorUpVector()).ToQuat();
	return Frame.RotateVector(FRotator(UpAndOver.X, UpAndOver.Y, 0.0).Vector());
}

FVector2D AStarshipPawn::ComeAboutError() const
{
	return FVector2D(FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(FVector::DotProduct(ComeAboutTo, GetActorUpVector()), -1.0, 1.0))),
		FMath::RadiansToDegrees(FMath::Atan2(FVector::DotProduct(ComeAboutTo, GetActorRightVector()), FVector::DotProduct(ComeAboutTo, GetActorForwardVector()))));
}

void AStarshipPawn::TickComeAbout(float DeltaTime)
{
	if (ComeAboutTime <= 0.f || !Movement) { return; }
	ComeAboutTime -= DeltaTime;
	if (bNoseKept)
	{
		// Kept on something: on it as it goes, for as long as it is to be seen.
		if (!NoseOn.IsValid() || !SlonkCloak::CanTrack(NoseOn.Get()))
		{
			BelayComeAbout(); Movement->SetSteeringInput(0.f, 0.f, 0.f);
			if (Systems) { Systems->Report(EStation::Helm, TEXT("We've lost it, Captain. Steady as she goes.")); }
			return;
		}
		ComeAboutTime = 120.f;
		if (HelmPlace.Kind != EHelmPlace::None && !TickPlace(DeltaTime)) { return; }
		if (HelmPlace.Kind == EHelmPlace::None) { ComeAboutTo = (NoseOn->GetActorLocation() - GetActorLocation()).GetSafeNormal(); }
	}
	if (NoseDelay > 0.f) { NoseDelay -= DeltaTime; ComeAboutWas = ComeAboutError(); Movement->SetSteeringInput(0.f, 0.f, 0.f); return; }
	// Steered as the autopilot steers, at half the rudder (by order of the captain's, as smartly as the helmsman can). Given up on the
	// ground, to the autopilot, and at warp when she was to have stopped for it.
	const double Rudder = bKeepsWay ? FMath::Lerp(0.4, 0.75, (double)HelmWits()) : 0.5;
	const FVector2D Err = ComeAboutError();
	const FVector2D Rate = DeltaTime > 1e-4f ? FVector2D(Err.X - ComeAboutWas.X, FMath::FindDeltaAngleDegrees(ComeAboutWas.Y, Err.Y)) / DeltaTime : FVector2D::ZeroVector;
	ComeAboutWas = Err;
	const bool bThere = Err.GetAbsMax() < 0.7 && Rate.GetAbsMax() < 1.0;
	if (!NoseGoal.IsEmpty() && (bThere || ComeAboutTime <= 0.f))
	{
		const FString Goal = MoveTemp(NoseGoal); NoseGoal.Reset();
		if (Systems) { Systems->Report(EStation::Helm, bThere ? FString::Printf(TEXT("Steady on %s."), *Goal) : FString(TEXT("She isn't coming round, Captain."))); }
	}
	if ((bThere && !bNoseKept) || AutopilotState != 0 || Movement->bLanded || (!bKeepsWay && WarpDrive && WarpDrive->IsWarpEngaged())) { ComeAboutTime = 0.f; }
	if (ComeAboutTime <= 0.f) { BelayComeAbout(); Movement->SetSteeringInput(0.f, 0.f, 0.f); return; }
	// (Pitch only as far as it is before her: with it abaft the beam, to pitch toward it is to roll her over on the way round.)
	const double Before = FMath::Max(FMath::Cos(FMath::DegreesToRadians(Err.Y)), 0.0);
	Movement->SetSteeringInput((float)(Before * FMath::Clamp(Err.X * 0.1 + Rate.X * 0.02, -Rudder, Rudder)), (float)FMath::Clamp(Err.Y * 0.1 + Rate.Y * 0.02, -Rudder, Rudder), (float)PlaceRoll);
}

void AStarshipPawn::SetAutopilot(int32 Mode, double StandoffKm, float Seconds)
{
	bStandoffByKind = false; if (DockPilot && DockPilot->HoldsCourse(Mode, StandoffKm, Seconds)) { return; }
	// (A leg that has had the drive engaged, called off there or on the approach after it: the throttle stands at what brings her in to the
	// target, and nothing would now end that. One on impulse all the way is a helmsman's to take over as she goes.)
	if (Mode == 0 && bAutopilotWasAtWarp && Movement) { Movement->SetThrottle(0.0); }
	bAutopilotWasAtWarp = false;
	AutopilotState = Mode;
	// (A leg on impulse taken up at warp lets the drive go first: at warp she would be past what it is for in a moment.)
	// (Not with nowhere to go: the leg is called off before it begins, and she flies on. Only charging, she is on impulse yet, and
	// the throttle is the helmsman's.)
	if (Mode == 2 && WarpDrive && WarpDrive->IsWarpEngaged())
	{
		AStarshipHUD* H = PlayerHUD(); FNavObject O;
		if (H && H->GetNavTargetInfo(O)) { bAutopilotWasAtWarp = WarpDrive->GetState() != EWarpState::Charging; WarpDrive->DisengageWarp(); }
	}
	AutopilotStandoffCm = StandoffKm * 1.0e5; bLegForFind = false;
	AutopilotSeconds = FMath::Max(Seconds, 0.5f);
	bAutopilotWarpEngaged = false; bAutopilotDropped = false;
	AutopilotCruiseFactor = 0.f; AutopilotScale0 = 0.f;
	if (Mode == 1 && WarpDrive)
	{
		// The leg's cruise: the drive's setting, raised until the leg fits about a minute of real time at the
		// clock's top scale, and never past 9.9 unless the player already asked for transwarp.
		AStarshipHUD* H = PlayerHUD(); FNavObject O;
		const double Dist = H && H->GetNavTargetInfo(O) ? FMath::Max(FVector::Dist(O.Location, GetActorLocation()) - AutopilotStandoffCm, 1.0) : 1.0;
		const UGameClockSubsystem* C = UGameClockSubsystem::Get(this);
		const double Need = WarpDrive->GetFactorForSpeed(Dist / (AutopilotRealSeconds * (C ? C->MaxScale : 1.f)));
		const float Cap = WarpDrive->WarpFactor > WarpDrive->TranswarpStart ? WarpDrive->WarpFactor : WarpDrive->TranswarpStart;
		AutopilotCruiseFactor = FMath::Clamp((float)FMath::Max((double)WarpDrive->WarpFactor, Need), WarpDrive->MinWarpFactor, FMath::Min(Cap, WarpDrive->MaxWarpFactor));
	}
	if (Mode == 0 && Movement) { Movement->SetSteeringInput(0.f, 0.f, 0.f); }
	if (Mode == 0 && WarpDrive) { WarpDrive->CruiseSpeedResponse = 1.5f; }
	UE_LOG(LogTemp, Log, TEXT("autopilot %d standoff %.0f km over %.1f s"), Mode, StandoffKm, Seconds);
}

void AStarshipPawn::EndLeg()
{
	if (AutopilotState == 0) { return; }
	SetAutopilot(0, 0.0, 0.f); if (WarpDrive && WarpDrive->IsWarpEngaged()) { WarpDrive->DisengageWarp(); } if (Movement) { Movement->SetThrottle(0.0); }
}

void AStarshipPawn::TickAutopilot(float DeltaTime)
{
	NavDistanceKm = -1.f; bAutopilotClimb = false;
	AStarshipHUD* H = PlayerHUD();
	FNavObject O;
	if (!H || !H->GetNavTargetInfo(O))
	{
		// (With nothing there any more there is nowhere to go.)
		if (AutopilotState != 0) { if (bLegForFind) { EndLeg(); } else { SetAutopilot(0, 0.0, 0.f); } }
		return;
	}
	bLegForFind = O.Kind == ENavObjectKind::Reading;
	const FVector Here = GetActorLocation();
	const FVector Rel = O.Location - Here;
	const double Dist = Rel.Size();
	NavDistanceKm = (float)(Dist / 1.0e5);
	if (AutopilotState == 0 || !Movement || Dist < 1.0) { return; }
	const FVector D = Rel / Dist;
	const bool bAtWarp = WarpDrive && WarpDrive->IsWarpEngaged();
	// (Whoever took her there, and whichever leg it is: one can be taken up at warp. While the drive charges too: a warp leg has the
	// throttle from then on, and one on impulse lets the drive go as it is taken up.)
	if (bAtWarp) { bAutopilotWasAtWarp = true; }
	const double C = 2.99792458e10;
	// A body on the straight path to the target (the path within 1.3 radii of its centre, the governor's threat
	// radius, and the body short of the destination): the ship aims for the point beside it where the path would
	// pass closest, pushed out to 1.6 radii, until the path is clear, and then for the target again. Near the body
	// (within four radii of its centre) it climbs out to that point on impulse, since a warp field there is
	// throttled by the governor and drops out; far from it the aim alone does, at warp or impulse alike. (An
	// impulse climb-out from far away never ends: beside a giant a billion km off, the goal differs from the
	// target by a hundredth of a degree, so the path stays blocked while the ship crawls on at impulse.)
	AActor* Block = nullptr; FVector BlockC = FVector::ZeroVector; double BlockR = 0.0, BlockT = TNumericLimits<double>::Max();
	auto Test = [&](AActor* A, double Rad)
	{
		// The destination itself, and anything at its distance, is not in the way. The margin is in radii, not
		// centimetres: at light-year range Dist - 1 cm is the same double as Dist.
		if (A == O.Actor) { return; }
		const FVector Cc = A->GetActorLocation();
		const double Tt = FMath::Clamp(FVector::DotProduct(Cc - Here, D), 0.0, Dist);
		if (Tt < 1.0 || Tt > Dist - Rad * 2.0) { return; }
		const FVector Pp = Here + D * Tt;
		if (FVector::Dist(Pp, Cc) < Rad * 1.3 && Tt < BlockT) { Block = A; BlockC = Cc; BlockR = Rad; BlockT = Tt; }
	};
	for (TActorIterator<APlanetBody> It(GetWorld()); It; ++It) { Test(*It, It->GetRadiusCm()); }
	for (TActorIterator<AStarBody> It(GetWorld()); It; ++It) { Test(*It, It->GetRadiusCm()); }
	for (TActorIterator<AGlassWorld> It(GetWorld()); It; ++It) { Test(*It, AGlassWorld::WallCm); }
	// (And a rock that is some kilometres across, with room for her own length besides: from where she lies by one, the way to the next
	// place is as often as not through it. Nothing brakes her before it, as a world does; and there may be something close behind it, or
	// beside it, that she is to go to: then it is in the way as far as to where she stops, and she passes it as near as that lies to it.)
	const double ToStop = FMath::Max(Dist - AutopilotStandoffCm, 0.0);
	struct FRock { FVector At; double Rad, Clear; }; TArray<FRock, TInlineAllocator<8>> Rocks;
	for (TActorIterator<ASpaceTarget> It(GetWorld()); It; ++It)
	{
		if (It->Radius < 1.0e5f || It->Health <= 0.f || *It == O.Actor || It->IsA<AGlassWorld>()) { continue; }
		const double Rad = It->Radius + 1.0e5; const FVector Cc = It->GetActorLocation();
		const double Clear = FMath::Min(Rad * 1.3, FMath::Max(It->Radius + 3.0e4, FVector::Dist(O.Location, Cc) * 0.9)), Tt = FMath::Min(FVector::DotProduct(Cc - Here, D), ToStop);
		Rocks.Add({ Cc, Rad * 1.2, Clear }); if (Tt > 1.0 && FVector::Dist(Here + D * Tt, Cc) < Clear && Tt < BlockT) { Block = *It; BlockC = Cc; BlockR = Rad; BlockT = Tt; }
	}
	FVector Aim = D, Goal = O.Location;
	bool bClimb = false;
	if (Block)
	{
		FVector Away = (Here + D * BlockT - BlockC).GetSafeNormal();
		if (Away.IsNearlyZero()) { Away = FVector::CrossProduct(D, FVector::UpVector).GetSafeNormal(); }
		Goal = BlockC + Away * (BlockR * 1.6);
		Aim = (Goal - Here).GetSafeNormal();
		const double Rh = FVector::Dist(Here, BlockC);
		bClimb = Rh < BlockR * 4.0; bAutopilotClimb = bClimb;
		if (bClimb)
		{
			// From close in, the straight line to the goal can itself cross the body (from directly behind it, it
			// passes at nine tenths of a radius, and the governor brakes the ship to a crawl at the surface).
			// Inside the governor's radius the climb goes out and across together; outside it the aim swings off
			// the body's centre to the tangent that passes the governor's radius, until the goal is in the clear.
			const double Safe = BlockR * 1.3;
			const FVector Out = (Here - BlockC).GetSafeNormal();
			const FVector Across = (Aim - Out * FVector::DotProduct(Aim, Out)).GetSafeNormal();
			if (Rh < Safe * 1.05) { Aim = (Out + (Across.IsNearlyZero() ? Away : Across)).GetSafeNormal(); }
			else
			{
				const double Toward = FVector::DotProduct(Aim, -Out);
				if (Toward > 0.0 && Rh * FMath::Sqrt(FMath::Max(1.0 - Toward * Toward, 0.0)) < Safe)
				{
					const FVector Side = Across.IsNearlyZero() ? Away : Across;
					const double Ang = FMath::Asin(FMath::Clamp(Safe / Rh, 0.0, 1.0));
					Aim = (-Out * FMath::Cos(Ang) + Side * FMath::Sin(Ang)).GetSafeNormal();
				}
			}
		}
	}
	// Hold the nose on the aim: the bearing error in the ship's frame drives the steering.
	const double Yaw = FMath::RadiansToDegrees(FMath::Atan2(FVector::DotProduct(Aim, GetActorRightVector()), FVector::DotProduct(Aim, GetActorForwardVector())));
	const double Pitch = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(FVector::DotProduct(Aim, GetActorUpVector()), -1.0, 1.0)));
	const double TargetYaw = FMath::RadiansToDegrees(FMath::Atan2(FVector::DotProduct(D, GetActorRightVector()), FVector::DotProduct(D, GetActorForwardVector())));
	// Proportional on the bearing error with a derivative term against the turn rate, so the nose settles instead
	// of hunting about the target; the movement scales steering down at warp, so the gain goes up there.
	const double Gain = bAtWarp ? 0.3 : 0.1;
	const double Kd = bAtWarp ? 0.05 : 0.02;
	const FVector2D Err(Pitch, Yaw);
	const FVector2D Rate = DeltaTime > 1e-4f ? (Err - AutopilotPrevError) / DeltaTime : FVector2D::ZeroVector;
	AutopilotPrevError = Err;
	Movement->SetSteeringInput((float)FMath::Clamp(Pitch * Gain + Rate.X * Kd, -1.0, 1.0), (float)FMath::Clamp(Yaw * Gain + Rate.Y * Kd, -1.0, 1.0), 0.f);
	const bool bAligned = FMath::Abs(Yaw) < 1.0 && FMath::Abs(Pitch) < 1.0;
	AutopilotLogTimer -= DeltaTime;
	if (AutopilotLogTimer <= 0.f)
	{
		AutopilotLogTimer = 1.f;
		UE_LOG(LogTemp, Log, TEXT("autopilot %d: %.0f km, yaw %.2f pitch %.2f%s warp %d%s%s"), AutopilotState, Dist / 1.0e5, Yaw, Pitch, bAligned ? TEXT(" aligned") : TEXT(""), bAtWarp ? 1 : 0, Block ? (bClimb ? TEXT(" climbing out of ") : TEXT(" aiming past ")) : TEXT(""), Block ? *Block->GetName() : TEXT(""));
	}
	// Within this of the standoff, a drive that lets go has brought the leg to its approach on impulse.
	// (The 1.2 s drop from warp 1 covers about half a light-second; and the governor has the drive let go of itself three quarters of
	// one from a world's surface: with a standoff close over it, that was further out than this was, and she stopped dead there.)
	const double DropCoverCm = C * 0.85;
	constexpr float ApproachEase = 0.5f;
	auto SetApproach = [this](double Speed) { Movement->SetThrottle(FMath::Pow(Speed / Movement->FullImpulseSpeed, 1.0 / FMath::Max((double)Movement->ThrottleExponent, 0.1))); };
	// A warp leg whose drive is idle: dropped at the standoff by its own hand, or thrown out within reach of it, it
	// is the impulse approach from here, decided ahead of the arrival test and the climb-out so a finished leg
	// stops; thrown out anywhere else (the governor at a body, the player), it goes to warp again once clear.
	if (AutopilotState == 1 && WarpDrive && !bAtWarp)
	{
		const bool bOwnDrop = bAutopilotWarpEngaged && bAutopilotDropped;
		bAutopilotWarpEngaged = false;
		if (bOwnDrop || Dist < AutopilotStandoffCm + DropCoverCm) { AutopilotState = 2; AutopilotSeconds = ApproachEase; }
	}
	// An impulse leg already at its standoff is done, whatever stands nearby: within a per cent of the standoff (or
	// a kilometre, or a fifth of one that is less than five), since the ease-in approaches it asymptotically. (Nobody gets to where there
	// is no standoff at all.)
	if (AutopilotState == 2 && bStandoffByKind) { AutopilotStandoffCm = ImpulseStandoffKm(O) * 1.0e5; }
	if (AutopilotState == 2 && Dist - AutopilotStandoffCm <= FMath::Max(AutopilotStandoffCm > 0.0 ? FMath::Min(1.0e5, AutopilotStandoffCm * 0.2) : 1.0e5, AutopilotStandoffCm * 0.01))
	{
		Movement->SetThrottle(0.0);
		SetAutopilot(0, 0.0, 0.f);
		return;
	}
	if (bClimb)
	{
		// At warp the field carries the ship on whatever the impulse throttle says: drop out first. Not the leg's
		// own standoff drop, so once the path is clear the leg goes to warp again.
		if (bAtWarp) { WarpDrive->DisengageWarp(); WarpDrive->CruiseSpeedResponse = 1.5f; return; }
		// The climb-out: at up to three thousand km/s, braking to arrive at the goal, once the nose is near it.
		const double V = FMath::Min(3.0e8, 0.9 * FMath::Sqrt(2.0 * Movement->ImpulseAcceleration * FVector::Dist(Goal, Here)));
		Movement->SetThrottle(FMath::Abs(Yaw) < 8.0 && FMath::Abs(Pitch) < 8.0 ? FMath::Pow(V / Movement->FullImpulseSpeed, 1.0 / FMath::Max((double)Movement->ThrottleExponent, 0.1)) : 0.0);
		return;
	}
	if (AutopilotState == 1 && WarpDrive)
	{
		if (!bAtWarp)
		{
			// The drive idle and the leg still a warp leg (see above): go to warp once the nose is on the aim.
			if (bAligned)
			{
				Movement->SetThrottle(0.0);
				const double Cruise = AutopilotCruiseFactor > 0.f ? AutopilotCruiseFactor : WarpDrive->MaxWarpFactor;
				WarpDrive->SetWarpFactor((float)FMath::Clamp(FMath::Min(Cruise, WarpDrive->GetFactorForSpeed((Dist - AutopilotStandoffCm) / AutopilotSeconds)), 1.0, (double)WarpDrive->MaxWarpFactor));
				// The cruise speed follows the factor with a lag; at the drive's 1.5 it trails the deceleration so
				// far that the drop fires at hundreds of c and lands tens of millions of km short. 4 tracks it.
				WarpDrive->CruiseSpeedResponse = 4.f;
				WarpDrive->EngageWarp();
				bAutopilotWarpEngaged = true; bAutopilotDropped = false;
			}
			return;
		}
		// At warp: the cruise factor, and the clock driven so the remaining leg is about a minute of real time; as
		// the ship closes the scale falls to x1, and over the last stretch the factor keeps the time to target at
		// AutopilotSeconds, so the ship decelerates as it closes (docs/time-design.md).
		const double Remaining = FMath::Max(Dist - AutopilotStandoffCm, 1.0);
		const double Cruise = AutopilotCruiseFactor > 0.f ? AutopilotCruiseFactor : WarpDrive->MaxWarpFactor;
		WarpDrive->SetWarpFactor((float)FMath::Clamp(FMath::Min(Cruise, WarpDrive->GetFactorForSpeed(Remaining / AutopilotSeconds)), 1.0, (double)WarpDrive->MaxWarpFactor));
		if (UGameClockSubsystem* Clock = UGameClockSubsystem::Get(this))
		{
			// The leg's plan, made at the first frame at warp: the scale that makes the whole leg about a minute of
			// real time, held until the last stretch, then brought down to x1 over the ten real seconds before the
			// final ten seconds of cruise. A scale proportional to the remaining distance never arrives (the
			// approach goes exponential), so the ramp is by the square root: late and finite.
			const double Speed = FMath::Max(WarpDrive->GetWarpSpeedForFactor((float)Cruise), 1.0);
			if (AutopilotScale0 <= 0.f)
			{
				AutopilotScale0 = (float)FMath::Clamp(Remaining / (Speed * AutopilotRealSeconds), 1.0, (double)Clock->MaxScale);
				AutopilotOneCm = Speed * 10.0;
				AutopilotRampCm = AutopilotOneCm + Speed * AutopilotScale0 * 10.0;
				UE_LOG(LogTemp, Log, TEXT("autopilot leg: %.0f km at warp %.2f, clock x%.0f, ramp from %.0f km"), Remaining / 1.0e5, Cruise, AutopilotScale0, AutopilotRampCm / 1.0e5);
			}
			const double X = FMath::Clamp((Remaining - AutopilotOneCm) / FMath::Max(AutopilotRampCm - AutopilotOneCm, 1.0), 0.0, 1.0);
			Clock->Drive(1.f + (AutopilotScale0 - 1.f) * (float)FMath::Sqrt(X));
		}
		// Drop out where the drop itself (1.2 s easing out from the speed we are actually doing) plus two frames
		// of travel would land on the standoff: at the capture's fixed 24 fps step a warp 9.9 frame is twenty
		// million km, so a fixed window is never hit and the ship overshoots and turns round at warp. And if the
		// target is behind us we have passed it: drop at once. The frames are the world's seconds long.
		// Near enough that the approach follows, the throttle stands at what the ship is to come out of warp at (the drive reads it as
		// it lets go, by its own governor or here): shut, she stopped dead before a world and set off for it again.
		const double Speed = FMath::Max(WarpDrive->GetCurrentWarpSpeed(), C);
		const double DropAt = FMath::Max(C * 0.45, Speed * 1.2 * 0.3 + Speed * UGameClockSubsystem::Sim(this, DeltaTime) * 2.0);
		// (The governor's hold as she moves now: it only falls as the world comes nearer.)
		const double Held = Movement->bProximityLimited ? Movement->GetSpeed() : TNumericLimits<double>::Max();
		SetApproach(Remaining < FMath::Max(DropCoverCm, DropAt) ? UStarshipMovementComponent::SpeedOutOfWarp(Remaining, WarpDrive->GetCurrentWarpSpeed(), Held, WarpDrive->DropDuration,
			UGameClockSubsystem::Sim(this, DeltaTime), Movement->ImpulseAcceleration, Movement->FullImpulseSpeed, ApproachEase) : 0.0);
		if (Dist < AutopilotStandoffCm + DropAt || FMath::Abs(TargetYaw) > 90.0) { WarpDrive->DisengageWarp(); WarpDrive->CruiseSpeedResponse = 1.5f; bAutopilotDropped = true; }
		return;
	}
	// Impulse: brake at four fifths of the drive's acceleration from as fast as that allows (the speed that
	// stops in the remaining distance), and ease the last stretch over AutopilotSeconds; the throttle is the
	// inverse of the movement's power law.
	// (Past the standoff was dealt with above.)
	// Off the bearing she goes no faster than will let her come round to it. (She turns in real seconds, and goes in the world's.)
	const double Off = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(Aim, GetActorForwardVector()), -1.0, 1.0)));
	const double Step = UGameClockSubsystem::Sim(this, DeltaTime), Scale = DeltaTime > 1.0e-4f ? FMath::Max(Step / DeltaTime, 1.0) : 1.0;
	// (And after a ship going away from us as fast as she goes besides, or we should never be there.)
	const double After = FMath::Max(FVector::DotProduct(WayOf(O.Actor), D), 0.0) * FMath::Max(FMath::Cos(FMath::DegreesToRadians(Off)), 0.0);
	SetApproach(After + UStarshipMovementComponent::ImpulseLegSpeed(Dist - AutopilotStandoffCm, FVector::Dist(Goal, Here), Off, FMath::Min(Movement->MaxPitchRate, Movement->MaxYawRate) / Scale, Step,
		Movement->ImpulseAcceleration, Movement->FullImpulseSpeed, AutopilotSeconds));
	// (With a rock in the way that her nose has to go round to it, she turns first: she would be at it before she is past it. And while it
	// is on the rock itself, which from far off is but a degree or two of the sky.)
	const FVector Nose = GetActorForwardVector(), Turn = FVector::CrossProduct(Nose, Aim).GetSafeNormal();
	for (const FRock& Rock : Rocks)
	{
		const FVector To = Rock.At - Here; const double Far = To.Size(), Along = FMath::Min(FVector::DotProduct(To, Nose), ToStop); if (Far < 1.0) { continue; }
		bool bOn = Along > 1.0 && FVector::Dist(Nose * Along, To) < Rock.Clear * 0.95;
		if (!bOn && Off > 3.0 && Far < 1.0e8)
		{
			// (How far off the arc that her nose goes by the middle of it lies, against how big it is from here.)
			const FVector U = To / Far, On = (U - Turn * FVector::DotProduct(U, Turn)).GetSafeNormal();
			const bool bWithin = !Turn.IsNearlyZero() && FVector::DotProduct(FVector::CrossProduct(Nose, On), Turn) >= 0.0 && FVector::DotProduct(FVector::CrossProduct(On, Aim), Turn) >= 0.0;
			const double Least = bWithin ? FVector::DotProduct(U, On) : FMath::Max(FVector::DotProduct(U, Nose), FVector::DotProduct(U, Aim));
			bOn = FMath::Acos(FMath::Clamp(Least, -1.0, 1.0)) < FMath::Asin(FMath::Min(Rock.Rad / Far, 1.0));
		}
		if (bOn) { Movement->SetThrottle(0.0); break; }
	}
}

void AStarshipPawn::JumpToActor(AActor* Target, double TargetRadiusCm, float StandoffRadii)
{
	if (!Target)
	{
		return;
	}
	const FVector TargetLoc = Target->GetActorLocation();
	// Park 90 degrees from the star in the orbital plane, so the view runs straight down the
	// terminator: half lit, half dark. Fall back to "from where we are".
	FVector Approach = FVector::ZeroVector;
	if (const APlanetBody* Planet = Cast<APlanetBody>(Target))
	{
		const FVector ToStar = Planet->GetStarDirection();
		if (!ToStar.IsNearlyZero())
		{
			// Orbits lie in the world XY plane; rotate the star bearing a quarter turn about Z.
			FVector Side = FVector::CrossProduct(FVector::UpVector, ToStar);
			if (Side.IsNearlyZero())
			{
				Side = FVector::CrossProduct(ToStar, FVector::ForwardVector);
			}
			Approach = Side.GetSafeNormal();
		}
	}
	if (Approach.IsNearlyZero())
	{
		Approach = (GetActorLocation() - TargetLoc).GetSafeNormal();
	}
	if (Approach.IsNearlyZero())
	{
		Approach = FVector::ForwardVector;
	}
	if (const AStarBody* SB = Cast<AStarBody>(Target))
	{
		// (A black hole's radius is its horizon's: off it by its disk's radii instead.)
		StandoffRadii = StarJumpStandoffRadii * (SB->bBlackHole ? SB->DiskOuterRs : 1.f);
	}
	double Standoff = FMath::Max(TargetRadiusCm * StandoffRadii, GetShipLengthCm() * 20.0);
	if (Target->IsA<ASpaceVessel>() || Target->IsA<ASpaceTarget>())
	{
		// Ships, stations and rocks are small: arrive close enough to see them (and to hold a rock in the beam).
		Standoff = FMath::Max(TargetRadiusCm * 5.0, GetShipLengthCm() * 3.0);
	}
	const FVector NewLoc = TargetLoc + Approach * Standoff;
	const FRotator NewRot = (-Approach).Rotation();

	if (WarpDrive && WarpDrive->IsWarpEngaged())
	{
		WarpDrive->DisengageWarp();
	}
	if (Movement)
	{
		Movement->SetThrottle(0.0);
		Movement->Velocity = FVector::ZeroVector;
		Movement->AngularVelocity = FRotator::ZeroRotator;
		Movement->SetWarp(false, 0.0);
	}
	SetActorLocationAndRotation(NewLoc, NewRot, false, nullptr, ETeleportType::TeleportPhysics);
	// Rebase right away: the floating origin ticks during physics, which may already have run this frame.
	if (UFloatingOriginComponent* Origin = ASlonkGameMode::FindFloatingOrigin(GetWorld()))
	{
		Origin->ShiftWorld(-GetActorLocation());
	}
	FreeLookAngles = FVector2D::ZeroVector;
	AddCameraShake(0.4f);
}

void AStarshipPawn::JumpToNavTarget()
{
	AStarshipHUD* H = PlayerHUD();
	if (!H)
	{
		return;
	}
	FNavObject Info;
	if (!H->GetNavTargetInfo(Info))
	{
		H->CycleNavTarget();
		if (!H->GetNavTargetInfo(Info))
		{
			return;
		}
	}
	JumpToActor(Info.Actor, Info.RadiusCm);
}

void AStarshipPawn::ToggleOrbitHold()
{
	SetOrbitHold(!(Movement && Movement->bOrbitHold));
}

void AStarshipPawn::SetOrbitHold(bool bEnable)
{
	if (!Movement)
	{
		return;
	}
	if (!bEnable)
	{
		if (AActor* Old = Movement->OrbitBody)
		{
			RemoveTickPrerequisiteActor(Old);
			Movement->RemoveTickPrerequisiteActor(Old);
		}
		Movement->ClearOrbitHold();
		return;
	}
	if (Movement->Harbour.IsValid()) { HelmSays(TEXT("Not in harbour, Captain.")); return; }
	if (DockPilot) { DockPilot->Belay(); }
	// (Held in an orbit, or in formation, she keeps no place of her own by anybody.)
	if (HelmPlace.Kind != EHelmPlace::None) { BelayComeAbout(); }
	AActor* Body = nullptr;
	double Radius = 0.0;
	FString Name;
	// Prefer the nav target, then whatever body is nearest.
	AStarshipHUD* H = PlayerHUD();
	FNavObject Info;
	if (H && H->GetNavTargetInfo(Info) && Info.Actor && Info.RadiusCm > 0.0)
	{
		Body = Info.Actor;
		Radius = Info.RadiusCm;
		Name = Info.Label;
	}
	if (!Body)
	{
		double BestSurface = TNumericLimits<double>::Max();
		auto Consider = [&](AActor* Candidate, double R, const FString& Label)
		{
			const double Surface = FVector::Dist(Candidate->GetActorLocation(), GetActorLocation()) - R;
			if (Surface < BestSurface)
			{
				BestSurface = Surface;
				Body = Candidate;
				Radius = R;
				Name = Label;
			}
		};
		for (TActorIterator<APlanetBody> It(GetWorld()); It; ++It) { Consider(*It, It->GetRadiusCm(), It->GetDisplayName()); }
		for (TActorIterator<AStarBody> It(GetWorld()); It; ++It) { Consider(*It, It->GetRadiusCm(), It->StarName); }
	}
	if (Body)
	{
		if (WarpDrive && WarpDrive->IsWarpEngaged())
		{
			WarpDrive->DisengageWarp();
		}
		Movement->SetOrbitHold(Body, Radius, Name);
		// A moving target must have moved for this frame before we station-keep on it, or we trail a frame behind.
		AddTickPrerequisiteActor(Body);
		Movement->AddTickPrerequisiteActor(Body);
	}
}

void AStarshipPawn::DumpHullMesh() const
{
	if (!ShipMesh || !ShipMesh->GetStaticMesh() || !ShipMesh->GetStaticMesh()->GetRenderData() || ShipMesh->GetStaticMesh()->GetRenderData()->LODResources.Num() == 0)
	{
		return;
	}
	const FStaticMeshLODResources& LOD = ShipMesh->GetStaticMesh()->GetRenderData()->LODResources[0];
	const FPositionVertexBuffer& PB = LOD.VertexBuffers.PositionVertexBuffer;
	if (!PointsReadable(*ShipMesh->GetStaticMesh()))
	{
		UE_LOG(LogTemp, Warning, TEXT("meshdump: vertex data not CPU accessible"));
		return;
	}
	TArray<int32> Section;
	Section.Init(-1, PB.GetNumVertices());
	const FRawStaticIndexBuffer& IB = LOD.IndexBuffer;
	if (IB.GetNumIndices() > 0 && IB.GetAllowCPUAccess())
	{
		for (const FStaticMeshSection& Sec : LOD.Sections)
		{
			for (uint32 i = Sec.FirstIndex; i < Sec.FirstIndex + Sec.NumTriangles * 3 && i < (uint32)IB.GetNumIndices(); ++i)
			{
				const uint32 Vi = IB.GetIndex(i);
				if (Section.IsValidIndex(Vi)) { Section[Vi] = Sec.MaterialIndex; }
			}
		}
	}
	const FTransform MeshToPawn = ShipMesh->GetRelativeTransform();
	FString Out;
	Out.Reserve(PB.GetNumVertices() * 28);
	const TArray<FName> Slots = ShipMesh->GetMaterialSlotNames();
	Out += TEXT("# slots:");
	for (int32 i = 0; i < Slots.Num(); ++i) { Out += FString::Printf(TEXT(" %d=%s"), i, *Slots[i].ToString()); }
	Out += TEXT("\n");
	for (uint32 i = 0; i < PB.GetNumVertices(); ++i)
	{
		const FVector P = MeshToPawn.TransformPosition(FVector(PB.VertexPosition(i)));
		Out += FString::Printf(TEXT("%.0f,%.0f,%.0f,%d\n"), P.X, P.Y, P.Z, Section[i]);
	}
	const FString Path = FPaths::ProjectSavedDir() / TEXT("meshdump.csv");
	FFileHelper::SaveStringToFile(Out, *Path);
	UE_LOG(LogTemp, Log, TEXT("meshdump: %u vertices -> %s"), PB.GetNumVertices(), *Path);
}

void AStarshipPawn::HandleMissionCommand(const TArray<FString>& Args)
{
	UMissionSubsystem* M = GetGameInstance() ? GetGameInstance()->GetSubsystem<UMissionSubsystem>() : nullptr;
	UCrewRosterSubsystem* R = GetGameInstance() ? GetGameInstance()->GetSubsystem<UCrewRosterSubsystem>() : nullptr;
	if (!M) { ScreenMessage(TEXT("No mission system"), FColor::Orange); return; }
	auto Word = [&](int32 i) { return Args.IsValidIndex(i) ? Args[i] : FString(); };
	const FString What = Word(1).ToLower();
	auto Say = [&](const FString& T, FColor C = FColor::Cyan, float Secs = 10.f) { ScreenMessage(T, C, Secs); UE_LOG(LogTemp, Log, TEXT("Missions: %s"), *T); };
	auto Id = [&](int32 i) { return Word(i).IsNumeric() ? FCString::Atoi(*Word(i)) : (M->Objective() ? M->Objective()->Id : -1); };
	auto Line = [&](const FMission& Ms)
	{
		Say(FString::Printf(TEXT("   #%d %-9s %-9s %s%s  due %.1f"), Ms.Id, *UMissionSubsystem::StateName(Ms.State), *UMissionSubsystem::SourceName(Ms.Source), *Ms.Title, Ms.TargetName.IsEmpty() ? TEXT("") : *FString::Printf(TEXT(" @ %s%s"), *Ms.TargetName, M->IsAtTarget(Ms) ? TEXT(" (here)") : TEXT("")), Ms.DeadlineStardate), Ms.State == EMissionState::Active ? FColor::Yellow : FColor::White, 15.f);
	};
	FString Reply;
	if (What.IsEmpty() || What == TEXT("list") || What == TEXT("board"))
	{
		for (const FMission* Ms : M->Open()) { Line(*Ms); }
		Say(FString::Printf(TEXT("Missions: %d open, %d done, %d failed; Starfleet's regard %+d (%s); %d unread"), M->Open().Num(), M->GetCompleted(), M->GetFailed(), M->GetStanding(), *M->StandingTitle(), M->Unread()), FColor::Cyan, 15.f);
	}
	else if (What == TEXT("log")) { for (const FMission& Ms : M->GetMissions()) { if (!Ms.IsOpen()) { Line(Ms); } } }
	else if (What == TEXT("inbox"))
	{
		const TArray<FStarfleetMessage>& In = M->GetInbox();
		for (int32 i = 0; i < In.Num(); ++i) { Say(FString::Printf(TEXT("   %s %d  %.1f  %s: %s (mission #%d)"), In[i].bRead ? TEXT(" ") : TEXT("*"), i, In[i].Stardate, *In[i].From, *In[i].Subject, In[i].MissionId), FColor::White, 15.f); }
		Say(FString::Printf(TEXT("Inbox: %d, %d unread (ship mission read <n>)"), In.Num(), M->Unread()));
	}
	else if (What == TEXT("read"))
	{
		const int32 i = FCString::Atoi(*Word(2));
		if (!M->GetInbox().IsValidIndex(i)) { Say(TEXT("read <n>: no such message"), FColor::Orange); return; }
		const FStarfleetMessage& Msg = M->GetInbox()[i]; M->MarkRead(i);
		Say(FString::Printf(TEXT("From %s, stardate %.1f: %s"), *Msg.From, Msg.Stardate, *Msg.Subject), FColor::Cyan, 15.f);
		Say(Msg.Text, FColor::White, 20.f);
	}
	else if (What == TEXT("show"))
	{
		const FMission* Ms = M->Find(Id(2));
		if (!Ms) { Say(TEXT("show <id>"), FColor::Orange); return; }
		Line(*Ms); Say(Ms->Brief, FColor::White, 20.f);
		if (Ms->State == EMissionState::Active) { if (const FMissionStage* St = Ms->Current()) { Say(FString::Printf(TEXT("%s: %s"), *St->Title, *St->Text), FColor::Yellow, 20.f); for (int32 i = 0; i < St->Options.Num(); ++i) { const FMissionOption& O = St->Options[i]; if (!Ms->Offers(O)) { continue; } Say(FString::Printf(TEXT("   %d. %s  [%s %s %.0f%s%s]"), i, *O.Text, *UCrewRosterSubsystem::DepartmentName(O.Party), *UCrewRosterSubsystem::SkillName(O.Skill).ToLower(), O.Difficulty, O.Hours > 0.f ? *FString::Printf(TEXT(", %.0f h"), O.Hours) : TEXT(""), O.Risk > 0.f || O.WrongBlow > 0.f ? TEXT(", risk") : TEXT("")), FColor::White, 20.f); } } }
		for (const FString& L : Ms->Log) { Say(L, FColor::White, 20.f); }
	}
	else if (What == TEXT("accept")) { const bool bOk = M->Accept(Id(2), Reply); Say(Reply, bOk ? FColor::Cyan : FColor::Orange); }
	else if (What == TEXT("abandon")) { const bool bOk = M->Abandon(Id(2), Reply); Say(Reply, bOk ? FColor::Cyan : FColor::Orange); }
	else if (What == TEXT("act"))
	{
		// act <id> <option>, or act <option> for the mission to steer by.
		int32 MId, Opt;
		if (Word(2).IsNumeric() && Word(3).IsNumeric()) { MId = FCString::Atoi(*Word(2)); Opt = FCString::Atoi(*Word(3)); }
		else if (Word(2).IsNumeric() && Word(3).IsEmpty()) { MId = Id(-1); Opt = FCString::Atoi(*Word(2)); }
		else { Say(TEXT("act <id> <option>, or act <option> for the mission on the HUD"), FColor::Orange); return; }
		FMissionOutcome Out;
		if (!M->Act(MId, Opt, Out, Reply)) { Say(Reply, FColor::Orange); return; }
		Say(Out.CheckSummary, Out.bSuccess ? FColor::Green : FColor::Orange, 15.f);
		Say(Out.Text, FColor::White, 15.f);
		if (Out.bMissionOver) { if (const FMission* Ms = M->Find(MId)) { Say(FString::Printf(TEXT("%s: %s"), *Ms->Title, *UMissionSubsystem::StateName(Ms->State).ToLower()), FColor::Cyan, 15.f); } }
	}
	else if (What == TEXT("party"))
	{
		if (!R) { return; }
		const int32 MId = FCString::Atoi(*Word(2));
		TArray<int32> Ids;
		for (int32 i = 3; i < Args.Num(); ++i)
		{
			const FCrewMember* C = Args[i].IsNumeric() ? R->Find(FCString::Atoi(*Args[i])) : R->FindByName(Args[i]);
			if (!C) { Say(FString::Printf(TEXT("No one called %s; the party is unchanged"), *Args[i]), FColor::Orange); return; }
			Ids.AddUnique(C->Id);
		}
		const bool bOk = M->SetParty(MId, Ids, Reply); Say(Reply, bOk ? FColor::Cyan : FColor::Orange);
	}
	else if (What == TEXT("here")) { const FMission* Ms = M->Find(Id(2)); if (Ms) { Say(FString::Printf(TEXT("%s: %s %s"), *Ms->Title, *Ms->TargetName, M->IsAtTarget(*Ms) ? TEXT("in range") : TEXT("not in range")), FColor::Cyan); } }
	else if (What == TEXT("dev"))
	{
		// dev quiet: nothing else comes up by itself. dev <kind> [orders|board|event]: one of that kind now, as the given source (events are active at once).
		if (Word(2).ToLower() == TEXT("quiet")) { M->DevQuiet(); Say(TEXT("Nothing else will come up by itself"), FColor::Orange); return; }
		EMissionKind K;
		if (!UMissionSubsystem::ParseKind(Word(2), K)) { Say(TEXT("dev <survey|rescue|diplomacy|delivery|anomaly|medical|patrol|contact|derelict|smuggler|explore|firstcontact|prewarp|beacon|outpost|colony|starbase|impact|timeloop|leviathan|glassworld|lostboat|assize|starstorm|inquest|sentry|ark|hand> [orders|board|event] [which telling], or dev quiet"), FColor::Orange); return; }
		const FString Src = Word(3).IsNumeric() ? FString() : Word(3).ToLower();
		const bool bEventKind = K == EMissionKind::Rescue || K == EMissionKind::Anomaly || K == EMissionKind::Contact || K == EMissionKind::Derelict || K == EMissionKind::Smuggler || K == EMissionKind::FirstContact || K == EMissionKind::PreWarp || K == EMissionKind::Beacon || K == EMissionKind::TimeLoop || K == EMissionKind::Leviathan || K == EMissionKind::GlassWorld || K == EMissionKind::LostBoat || K == EMissionKind::Assize || K == EMissionKind::StarStorm || K == EMissionKind::Inquest || K == EMissionKind::Sentry || K == EMissionKind::Ark || K == EMissionKind::Hand;
		const EMissionSource S = Src.StartsWith(TEXT("ev")) ? EMissionSource::Event : Src.StartsWith(TEXT("b")) || Src.StartsWith(TEXT("st")) ? EMissionSource::Starbase : bEventKind && Src.IsEmpty() ? EMissionSource::Event : EMissionSource::Starfleet;
		// (A number after it: the way that an everyday one is told, from 1.)
		for (int32 i = 3; i <= 4; ++i) { if (Word(i).IsNumeric()) { M->DevTell(FCString::Atoi(*Word(i)) - 1); } } const int32 NewId = M->DevSpawn(K, S); M->DevTell(-1);
		if (const FMission* Ms = M->Find(NewId)) { Line(*Ms); } else if (NewId == -2) { Say(TEXT("That kind brings its own hull: it only happens as an event"), FColor::Orange); } else { Say(TEXT("Nothing to make it from (no target in reach)"), FColor::Orange); }
	}
	else if (What == TEXT("reset")) { M->Reset(); Say(TEXT("Missions reset"), FColor::Orange); }
	else { Say(TEXT("ship mission list | log | inbox | read <n> | show <id> | accept <id> | act [<id>] <option> | party <id> <names> | abandon <id> | here [id] | dev <kind> [orders|board|event] | reset"), FColor::Orange, 12.f); }
}

void AStarshipPawn::HandleChartCommand(const TArray<FString>& Args)
{
	// chart [list | here | name <name> | reveal <designation> | contacts | reset]: the sector catalogue.
	UExplorationSubsystem* X = GetGameInstance() ? GetGameInstance()->GetSubsystem<UExplorationSubsystem>() : nullptr;
	if (!X) { ScreenMessage(TEXT("No exploration system"), FColor::Orange); return; }
	auto Word = [&](int32 i) { return Args.IsValidIndex(i) ? Args[i] : FString(); };
	auto Say = [&](const FString& T, FColor C = FColor::Cyan, float Secs = 10.f) { ScreenMessage(T, C, Secs); UE_LOG(LogTemp, Log, TEXT("Chart: %s"), *T); };
	auto Line = [&](const FCatalogueEntry& E)
	{
		const double Ly = FVector::Dist(X->StarLocation(E), GetActorLocation()) / AStarSystem::LightYearCm;
		FString T = FString::Printf(TEXT("   %-9s %-14s %-9s %4.1f ly"), *E.Designation, E.GivenName.IsEmpty() ? TEXT("-") : *E.GivenName, *UExplorationSubsystem::StateName(E.State), Ly);
		if (E.State != EChartState::Unknown || E.Worlds > 0) { T += FString::Printf(TEXT("  %d worlds, %d habitable%s%s"), E.Worlds, E.HabitableWorlds.Num(), E.PreWarpWorld.IsEmpty() ? TEXT("") : TEXT(", a world with a people"), E.Contact.IsEmpty() ? TEXT("") : *FString::Printf(TEXT(", the %s"), *E.Contact)); }
		Say(T, E.State == EChartState::Unknown ? FColor::White : FColor::Yellow, 15.f);
	};
	const FString What = Word(1).ToLower();
	if (What.IsEmpty() || What == TEXT("list"))
	{
		Say(FString::Printf(TEXT("The sector: %d of %d charted, %d peoples met"), X->CountCharted(), X->GetCatalogue().Num(), X->GetContacts().Num()), FColor::Cyan, 15.f);
		TArray<const FCatalogueEntry*> Sorted; for (const FCatalogueEntry& E : X->GetCatalogue()) { Sorted.Add(&E); }
		const FVector Here = GetActorLocation();
		Sorted.Sort([&](const FCatalogueEntry& A, const FCatalogueEntry& B) { return FVector::DistSquared(X->StarLocation(A), Here) < FVector::DistSquared(X->StarLocation(B), Here); });
		for (const FCatalogueEntry* E : Sorted) { Line(*E); }
	}
	else if (What == TEXT("here"))
	{
		const FCatalogueEntry* E = X->Here();
		if (!E) { Say(TEXT("Not in a catalogue system"), FColor::Orange); return; }
		Line(*E);
		for (const FString& W : E->LitWorlds) { if (const FCivilization* Who = X->NativesHere(W)) { Say(FString::Printf(TEXT("   %s: the %s: %s"), *W, *Who->Species, *Who->Describe())); } }
	}
	else if (What == TEXT("name"))
	{
		const FCatalogueEntry* E = X->Here();
		if (!E) { Say(TEXT("Not in a catalogue system; a star is named from inside it"), FColor::Orange); return; }
		FString Name; for (int32 i = 2; i < Args.Num(); ++i) { Name += (i > 2 ? TEXT(" ") : TEXT("")) + Args[i]; }
		FString Reply; X->Name(E->Designation, Name, Reply); Say(Reply, FColor::Cyan);
	}
	else if (What == TEXT("reveal"))
	{
		const FString D = Word(2).ToUpper() == TEXT("UFC") ? FString::Printf(TEXT("UFC %s"), *Word(3)) : Word(2);
		Say(X->Reveal(D) ? FString::Printf(TEXT("%s revealed"), *D) : FString::Printf(TEXT("%s: nothing to reveal"), *D), FColor::Cyan);
	}
	else if (What == TEXT("contacts"))
	{
		if (X->GetContacts().Num() == 0) { Say(TEXT("No peoples met"), FColor::White); }
		for (const FContactRecord& C : X->GetContacts()) { Say(FString::Printf(TEXT("   the %-12s %-9s at %s, stardate %.1f: %s"), *C.Species, *C.RelationName(), *C.System, C.Stardate, *C.Note), FColor::Yellow, 15.f); }
	}
	else if (What == TEXT("reset")) { X->Reset(); Say(TEXT("The chart is blank again"), FColor::Orange); }
	else { Say(TEXT("ship chart [list | here | name <name> | reveal <designation> | contacts | reset]"), FColor::Orange, 12.f); }
}

void AStarshipPawn::HandleFrontierCommand(const TArray<FString>& Args)
{
	// frontier [list | propose <kind> [<system>] | dev found <kind> [<system>] | reset]: the settlements.
	UFrontierSubsystem* F = GetGameInstance() ? GetGameInstance()->GetSubsystem<UFrontierSubsystem>() : nullptr;
	UMissionSubsystem* M = GetGameInstance() ? GetGameInstance()->GetSubsystem<UMissionSubsystem>() : nullptr;
	UExplorationSubsystem* X = GetGameInstance() ? GetGameInstance()->GetSubsystem<UExplorationSubsystem>() : nullptr;
	if (!F || !M || !X) { ScreenMessage(TEXT("No frontier system"), FColor::Orange); return; }
	auto Word = [&](int32 i) { return Args.IsValidIndex(i) ? Args[i] : FString(); };
	auto Say = [&](const FString& T, FColor C = FColor::Cyan, float Secs = 10.f) { ScreenMessage(T, C, Secs); UE_LOG(LogTemp, Log, TEXT("Frontier: %s"), *T); };
	auto Rest = [&](int32 From) { FString N; for (int32 i = From; i < Args.Num(); ++i) { N += (i > From ? TEXT(" ") : TEXT("")) + Args[i]; } return N; };
	auto SystemArg = [&](int32 From) -> FString
	{
		FString N = Rest(From);
		if (N.ToUpper().StartsWith(TEXT("UFC "))) { N = TEXT("UFC ") + N.Mid(4); }
		if (N.IsEmpty()) { if (const FCatalogueEntry* E = X->Here()) { N = E->Name(); } }
		return N;
	};
	const FString What = Word(1).ToLower();
	if (What.IsEmpty() || What == TEXT("list"))
	{
		if (F->GetSettlements().Num() == 0) { Say(TEXT("The Federation has founded nothing in new space yet"), FColor::White); }
		for (const FSettlement& S : F->GetSettlements())
		{
			FString T = FString::Printf(TEXT("   %-9s %-22s at %s"), *UFrontierSubsystem::KindName(S.Kind), *S.Name, S.World.IsEmpty() ? *S.System : *S.World);
			if (S.Kind == ESettlementKind::Colony) { T += FString::Printf(TEXT(", %.0f people"), S.Population); }
			if (S.Kind == ESettlementKind::Starbase && !S.bCommissioned) { T += FString::Printf(TEXT(", works %.0f h to go"), S.WorksHoursLeft); }
			Say(T, FColor::Yellow, 15.f);
		}
	}
	else if (What == TEXT("propose"))
	{
		// The case put to Starfleet: the order comes if the system qualifies, else the reason it does not.
		ESettlementKind K;
		if (!UFrontierSubsystem::ParseKind(Word(2), K)) { Say(TEXT("propose <outpost|colony|starbase> [<system>]"), FColor::Orange); return; }
		FString Sys = SystemArg(3);
		FString World, Why;
		if (!F->CanFound(K, Sys, World, Why)) { Say(FString::Printf(TEXT("Starfleet declines: %s"), *Why), FColor::Orange, 12.f); return; }
		if (const FCatalogueEntry* E = X->Find(Sys)) { Sys = E->Name(); }   // the order by the name in use, so arrival matches it
		const EMissionKind MK = K == ESettlementKind::Outpost ? EMissionKind::Outpost : K == ESettlementKind::Colony ? EMissionKind::Colony : EMissionKind::Starbase;
		if (M->HasOpenExpansion(MK, Sys)) { Say(FString::Printf(TEXT("Starfleet has that order out already for %s"), *Sys), FColor::Orange, 12.f); return; }
		const int32 Id = M->DevSpawnAt(MK, EMissionSource::Starfleet, K == ESettlementKind::Colony ? World : Sys, K == ESettlementKind::Colony ? Sys : FString());
		if (const FMission* Ms = M->Find(Id)) { Say(FString::Printf(TEXT("Starfleet agrees: %s. The order is in your inbox (#%d)."), *Ms->Title, Id)); }
		else { Say(TEXT("Starfleet has no answer"), FColor::Orange); }
	}
	else if (What == TEXT("dev") && Word(2).ToLower() == TEXT("found"))
	{
		ESettlementKind K;
		if (!UFrontierSubsystem::ParseKind(Word(3), K)) { Say(TEXT("dev found <outpost|colony|starbase> [<system>]"), FColor::Orange); return; }
		const FString Sys = SystemArg(4);
		FString World, Why;
		if (!F->CanFound(K, Sys, World, Why)) { Say(Why, FColor::Orange, 12.f); return; }
		if (const FSettlement* S = F->Found(K, Sys, World)) { Say(FString::Printf(TEXT("%s founded at %s"), *S->Name, *S->System)); if (K == ESettlementKind::Starbase) { FString W2; F->Commission(Sys, W2); Say(W2, FColor::White); } }
	}
	else if (What == TEXT("reset")) { F->Reset(); Say(TEXT("The frontier is blank again (the actors stay until the next session)"), FColor::Orange); }
	else { Say(TEXT("ship frontier [list | propose <kind> [<system>] | dev found <kind> [<system>] | reset]"), FColor::Orange, 12.f); }
}

void AStarshipPawn::HandleImpactCommand(const TArray<FString>& Args)
{
	// impact [status | raise [<world>] | deflect | shatter | hit]: the rocks on a course, and the dev ops.
	UMissionSubsystem* M = GetGameInstance() ? GetGameInstance()->GetSubsystem<UMissionSubsystem>() : nullptr;
	if (!M) { ScreenMessage(TEXT("No mission system"), FColor::Orange); return; }
	auto Word = [&](int32 i) { return Args.IsValidIndex(i) ? Args[i] : FString(); };
	auto Say = [&](const FString& T, FColor C = FColor::Cyan, float Secs = 10.f) { ScreenMessage(T, C, Secs); UE_LOG(LogTemp, Log, TEXT("Impact: %s"), *T); };
	// The rock named after the op, else the nearest.
	auto Nearest = [&]() -> AImpactor*
	{
		FString Named; for (int32 i = 2; i < Args.Num(); ++i) { Named += (i > 2 ? TEXT(" ") : TEXT("")) + Args[i]; }
		if (!Named.IsEmpty()) { return AImpactor::FindByName(GetWorld(), Named); }
		AImpactor* Best = nullptr; double BestD = TNumericLimits<double>::Max();
		for (TActorIterator<AImpactor> It(GetWorld()); It; ++It) { const double D = FVector::DistSquared(It->GetActorLocation(), GetActorLocation()); if (D < BestD) { BestD = D; Best = *It; } }
		return Best;
	};
	const FString What = Word(1).ToLower();
	if (What.IsEmpty() || What == TEXT("status"))
	{
		int32 N = 0;
		for (TActorIterator<AImpactor> It(GetWorld()); It; ++It)
		{
			++N;
			Say(FString::Printf(TEXT("   %s: %s for %s, %.1f h to closest approach, %s, %.0f km off, health %.0f%%"), *It->GetDisplayName(), It->IsComet() ? TEXT("a comet") : TEXT("an asteroid"), *It->GetWorldName(), It->HoursToClosest(), It->WillHit() ? TEXT("ON COURSE") : *FString::Printf(TEXT("will miss by %.0f km"), It->MissDistanceCm() / 1.0e5), FVector::Dist(It->GetActorLocation(), GetActorLocation()) / 1.0e5, It->GetHealthFraction() * 100.f), It->WillHit() ? FColor::Orange : FColor::Green, 15.f);
		}
		if (N == 0) { Say(TEXT("Nothing on a course for anywhere"), FColor::White); }
	}
	else if (What == TEXT("raise"))
	{
		// A rock for a named world, else for one the sector picks here.
		FString World; for (int32 i = 2; i < Args.Num(); ++i) { World += (i > 2 ? TEXT(" ") : TEXT("")) + Args[i]; }
		const int32 Id = World.IsEmpty() ? M->DevSpawn(EMissionKind::Impact, EMissionSource::Event) : M->DevSpawnAt(EMissionKind::Impact, EMissionSource::Event, World, FString());
		if (const FMission* Ms = M->Find(Id)) { Say(FString::Printf(TEXT("%s raised (#%d), due %.1f"), *Ms->Title, Id, Ms->DeadlineStardate)); } else { Say(TEXT("No inhabited world here to aim at (name one)"), FColor::Orange); }
	}
	else if (What == TEXT("deflect")) { if (AImpactor* R = Nearest()) { R->DevDeflect(); Say(FString::Printf(TEXT("%s deflected: will miss by %.0f km"), *R->GetDisplayName(), R->MissDistanceCm() / 1.0e5)); } else { Say(TEXT("No rock"), FColor::Orange); } }
	else if (What == TEXT("shatter")) { if (AImpactor* R = Nearest()) { const FString N = R->GetDisplayName(); R->Shatter(); Say(FString::Printf(TEXT("%s shattered"), *N)); } else { Say(TEXT("No rock"), FColor::Orange); } }
	else if (What == TEXT("hit")) { if (AImpactor* R = Nearest()) { R->DevStrike(); Say(FString::Printf(TEXT("%s put at its world"), *R->GetDisplayName())); } else { Say(TEXT("No rock"), FColor::Orange); } }
	else { Say(TEXT("ship impact [status | raise [<world>] | deflect [<rock>] | shatter [<rock>] | hit [<rock>]]"), FColor::Orange, 12.f); }
}

void AStarshipPawn::HandleFleetCommand(const TArray<FString>& Args)
{
	UFleetSubsystem* F = GetGameInstance() ? GetGameInstance()->GetSubsystem<UFleetSubsystem>() : nullptr;
	UCrewRosterSubsystem* R = GetGameInstance() ? GetGameInstance()->GetSubsystem<UCrewRosterSubsystem>() : nullptr;
	if (!F) { ScreenMessage(TEXT("No fleet"), FColor::Orange); return; }
	auto Word = [&](int32 i) { return Args.IsValidIndex(i) ? Args[i] : FString(); };
	const FString What = Word(1).ToLower();
	auto Say = [&](const FString& T, FColor C = FColor::Cyan, float Secs = 10.f) { ScreenMessage(T, C, Secs); UE_LOG(LogTemp, Log, TEXT("Fleet: %s"), *T); };
	auto ShipNamed = [&](const FString& W) -> const FFleetShip*
	{
		// "Hood", "uss hood" or the full name; the first match by prefix or by containing.
		FString Want = W.ToLower().TrimStartAndEnd(); if (Want.StartsWith(TEXT("uss "))) { Want = Want.RightChop(4); }
		if (Want.IsEmpty()) { return nullptr; }
		for (const FFleetShip& S : F->GetShips()) { if (S.Name.ToLower() == TEXT("uss ") + Want) { return &S; } }
		for (const FFleetShip& S : F->GetShips()) { if (S.Name.ToLower().Contains(Want)) { return &S; } }
		return nullptr;
	};
	const TArray<const FFleetShip*> Near = F->Nearby();
	auto Line = [&](const FFleetShip& S)
	{
		const bool bNear = Near.Contains(&S);
		Say(FString::Printf(TEXT("   %-18s %-13s %s%s  regard %+.0f%s"), *S.Name, *S.ShipClass, *S.TaskText(), bNear ? TEXT(" (in range)") : TEXT(""), S.Relation * 100.f, S.Mission.Trouble != EFleetTrouble::None ? TEXT("  IN TROUBLE") : TEXT("")), S.Mission.Trouble != EFleetTrouble::None ? FColor::Orange : bNear ? FColor::Yellow : FColor::White, 15.f);
	};
	FString Reply;
	if (What.IsEmpty() || What == TEXT("list"))
	{
		for (const FFleetShip& S : F->GetShips()) { if (!S.bLost) { Line(S); } }
		Say(FString::Printf(TEXT("The fleet: %d ships, %d in range"), F->GetShips().Num(), F->Nearby().Num()), FColor::Cyan, 15.f);
	}
	else if (What == TEXT("show"))
	{
		const FFleetShip* S = ShipNamed(Word(2));
		if (!S) { Say(TEXT("show <ship>"), FColor::Orange); return; }
		Line(*S);
		Say(FString::Printf(TEXT("Captain %s (%s), out of %s; %d aboard, %d lost, morale %d%%, condition %d%%"), *S->Captain.FullName(), *S->Captain.Species, *S->HomeStation, S->Complement, S->Lost, FMath::RoundToInt(S->Morale * 100.f), FMath::RoundToInt(S->Condition * 100.f)), FColor::White, 15.f);
		for (const FFleetPerson& P : S->Officers) { Say(FString::Printf(TEXT("   %s, %s"), *P.Person.Styled(), *P.Person.Posting), FColor::White, 15.f); }
		for (const FFleetPerson& P : S->Notables) { const FString Ties = UFleetSubsystem::TiesText(P, R); Say(FString::Printf(TEXT("   %s, %s; %s%s"), *P.Person.Styled(), *UCrewRosterSubsystem::DepartmentName(P.Person.Department).ToLower(), *P.Origin, Ties.IsEmpty() ? TEXT("") : *FString::Printf(TEXT(" (%s)"), *Ties)), FColor::White, 15.f); }
		if (S->Mission.Trouble != EFleetTrouble::None) { Say(FString::Printf(TEXT("In trouble: %s (%.0f h)"), *S->Mission.TroubleText, S->Mission.TroubleHours), FColor::Orange, 15.f); }
		for (int32 i = FMath::Max(0, S->Log.Num() - 6); i < S->Log.Num(); ++i) { Say(S->Log[i], FColor::White, 15.f); }
	}
	else if (What == TEXT("transfer"))
	{
		// transfer <name> <ship>: the longest tail of two or more words that names a ship exactly is the ship ("USS Thomas
		// Paine", "Tecumseh II"), else the last word; the rest is the person.
		if (!R || Args.Num() < 4) { Say(TEXT("transfer <name> <ship>"), FColor::Orange); return; }
		auto Join = [&](int32 From, int32 To) { FString J; for (int32 i = From; i < To; ++i) { J += (J.IsEmpty() ? TEXT("") : TEXT(" ")) + Args[i]; } return J; };
		const FFleetShip* S = nullptr; int32 Split = Args.Num() - 1;
		for (int32 k = 3; k <= Args.Num() - 2 && !S; ++k) { const FFleetShip* C = ShipNamed(Join(k, Args.Num())); if (C && C->Name.Equals(Join(k, Args.Num()).StartsWith(TEXT("USS "), ESearchCase::IgnoreCase) ? Join(k, Args.Num()) : TEXT("USS ") + Join(k, Args.Num()), ESearchCase::IgnoreCase)) { S = C; Split = k; } }
		if (!S) { S = ShipNamed(Args.Last()); Split = Args.Num() - 1; }
		const FString Name = Join(2, Split);
		const FCrewMember* M = Name.IsNumeric() ? R->Find(FCString::Atoi(*Name)) : R->FindByName(Name);
		if (!S) { Say(FString::Printf(TEXT("No ship called %s in the fleet"), *Args.Last()), FColor::Orange); return; }
		if (!M) { Say(FString::Printf(TEXT("No one called %s"), *Name), FColor::Orange); return; }
		const bool bOk = F->TransferTo(S->Name, M->Id, Reply); Say(Reply, bOk ? FColor::Cyan : FColor::Orange, 12.f);
	}
	else if (What == TEXT("request"))
	{
		// request <ship> <name>: the longest head of the words that names a ship exactly is the ship, the rest the person.
		auto Join = [&](int32 From, int32 To) { FString J; for (int32 i = From; i < To; ++i) { J += (J.IsEmpty() ? TEXT("") : TEXT(" ")) + Args[i]; } return J; };
		const FFleetShip* S = nullptr; int32 Split = 3;
		for (int32 k = Args.Num() - 1; k >= 3 && !S; --k) { const FString Cand = Join(2, k); const FFleetShip* C = ShipNamed(Cand); if (C && C->Name.Equals(Cand.StartsWith(TEXT("USS "), ESearchCase::IgnoreCase) ? Cand : TEXT("USS ") + Cand, ESearchCase::IgnoreCase)) { S = C; Split = k; } }
		if (!S) { S = ShipNamed(Word(2)); Split = 3; }
		const FString Name = Join(Split, Args.Num());
		if (!S || Name.IsEmpty()) { Say(TEXT("request <ship> <name>"), FColor::Orange); return; }
		const bool bOk = F->RequestPerson(S->Name, Name, Reply); Say(Reply, bOk ? FColor::Cyan : FColor::Orange, 12.f);
	}
	else if (What == TEXT("trouble"))
	{
		const FFleetShip* S = ShipNamed(Word(2)); EFleetTrouble K = EFleetTrouble::Engineering;
		if (!S) { Say(TEXT("trouble <ship> [engineering|medical|hostiles|boarding]"), FColor::Orange); return; }
		if (!Word(3).IsEmpty() && !UFleetSubsystem::ParseTrouble(Word(3), K)) { Say(TEXT("trouble <ship> [engineering|medical|hostiles|boarding]"), FColor::Orange); return; }
		const bool bOk = F->DevTrouble(S->Name, K, Reply); Say(Reply, bOk ? FColor::Cyan : FColor::Orange, 12.f);
	}
	else if (What == TEXT("work"))
	{
		const FFleetShip* S = ShipNamed(Word(2));
		if (!S) { Say(TEXT("work <ship>"), FColor::Orange); return; }
		const bool bOk = F->DevWork(S->Name, Reply); Say(Reply, bOk ? FColor::Cyan : FColor::Orange, 12.f);
	}
	else if (What == TEXT("summon"))
	{
		const FFleetShip* S = ShipNamed(Word(2));
		if (!S) { Say(TEXT("summon <ship>"), FColor::Orange); return; }
		const bool bOk = F->DevSummon(S->Name, Reply); Say(Reply, bOk ? FColor::Cyan : FColor::Orange, 12.f);
	}
	else if (What == TEXT("mission"))
	{
		const FFleetShip* S = ShipNamed(Word(2));
		if (!S) { Say(TEXT("mission <ship>"), FColor::Orange); return; }
		const bool bOk = F->DevMission(S->Name, Reply); Say(Reply, bOk ? FColor::Cyan : FColor::Orange, 12.f);
	}
	else if (What == TEXT("reset")) { F->Reset(); Say(TEXT("Fleet reset; the ships register again as they are seen"), FColor::Orange); }
	else { Say(TEXT("ship fleet list | show <ship> | transfer <name> <ship> | request <ship> <name> | trouble <ship> [kind] | mission <ship> | work <ship> | summon <ship> | reset"), FColor::Orange, 12.f); }
}
