#include "SlonkGameMode.h"
#include "Misc/App.h"
#include "StarSystem.h"
#include "Exploration.h"
#include "Frontier.h"
#include "Kismet/GameplayStatics.h"
#include "StarshipPawn.h"
#include "SlonkTiming.h"
#include "SlonkPerf.h"
#include "DynamicRHI.h"
#include "RenderTimer.h"

#include "Camera/CameraActor.h"
#include "Engine/DirectionalLight.h"
#include "Engine/SkyLight.h"
#include "Components/SkyLightComponent.h"
#include "FloatingOriginComponent.h"
#include "GameFramework/GameModeBase.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "PlanetBody.h"
#include "Fog.h"
#include "Nebula.h"
#include "SpaceTraffic.h"
#include "SlonkLoadSubsystem.h"
#include "DockPilot.h"
#include "Engine/PlayerStartPIE.h"
#include "SpaceVessel.h"
#include "StarBody.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/VolumetricCloudComponent.h"

// The sky's aerial perspective distances scaled down, so distant terrain stays readable from orbit (the haze volume's
// depth is taken in the scaled distance: ApplyGiantHazeDepth).
static constexpr float GAerialDistanceScale = 0.35f;
// How high over a giant its decks are drawn in depth, and the band over that where they thin out to the face.
static TAutoConsoleVariable<float> CVarGiantDeckRangeKm(TEXT("slonk.Giant.DeckRangeKm"), 3000.f,
	TEXT("How high over a giant's deck its decks are drawn in depth at full density, km (the engine's layer elsewhere starts at VolumetricCloudRangeKm)"));
static TAutoConsoleVariable<float> CVarGiantDeckFadeKm(TEXT("slonk.Giant.DeckFadeKm"), 2000.f,
	TEXT("The band over slonk.Giant.DeckRangeKm where a giant's decks thin out to its face, km"));
// How high over any other world its clouds in depth (our own, WorldClouds.ush) are drawn at full density, and the band
// over that where they thin out to the shell: they are laid out as the shell lays its clouds out, so they take over
// high up.
static TAutoConsoleVariable<float> CVarCloudsRangeKm(TEXT("slonk.Clouds.RangeKm"), 2500.f,
	TEXT("How high over a world its clouds in depth (slonk.Clouds.Ours) are drawn at full density, km (the engine's layer starts at VolumetricCloudRangeKm)"));
static TAutoConsoleVariable<int32> CVarSkyCaptureFollows(TEXT("slonk.Sky.CaptureFollows"), 1,
	TEXT("Keep the sky light (its real-time capture is taken where it stands) on the view, within a km: 0 leaves it where the world was last shifted onto the ship, as before, which under a deck lit the ground near black"));
// Inside a deck world's deck every ray takes the renderer's whole count of samples (APlanetBody::DeckSightKm): the
// layer's share of its 96 there, against 0.6 elsewhere in the air (and the sky light's capture of the clouds the same
// share of its own).
static TAutoConsoleVariable<float> CVarCloudsDeckSamples(TEXT("slonk.Clouds.DeckSamples"), 0.3f,
	TEXT("Inside a deck world's deck, the cloud layer's ViewSampleCountScale (of the renderer's 96 samples a ray, every ray taking them all there)"));
// A giant's decks: the layer's share of the renderer's 96 view samples a ray among them with the sun high (the same 0.3
// from 300 km up as any world's), more as the sun is lower (ASlonkGameMode::UpdateSkyAtmosphere: up to 2.5 times).
static TAutoConsoleVariable<float> CVarGiantDeckSamples(TEXT("slonk.Giant.DeckSamples"), 0.6f,
	TEXT("Among a giant's decks with the sun 30 degrees up or more, the cloud layer's ViewSampleCountScale (of the renderer's 96 samples a ray; as 1/sin of the sun's height under that, up to 2.5 times from some 11.5 degrees down, eased back out between 3 and 9 degrees under the horizon; 0.3 from 300 km up as for any world)"));
// Under and among a world's clouds a ray low in the sky runs a hundred km and more through their layer, its samples km apart:
// a small cloud there was hit by one ray and missed by the next, and stood as a patch of dots. More of them there.
static TAutoConsoleVariable<float> CVarCloudTargetMs(TEXT("slonk.Clouds.TargetGpuMs"), 33.3f,
	TEXT("GPU frame time target in ms for adaptive low cloud samples. 0 keeps the authored counts."));
static TAutoConsoleVariable<float> CVarCloudsLowSamples(TEXT("slonk.Clouds.LowSamples"), 3.f,
	TEXT("Under and among a world's clouds in depth, the cloud layer's ViewSampleCountScale (of the renderer's 96 samples a ray), eased to 0.6 over the 20 km above them"));
// The renderer smooths what is left over some frames, each taking its samples at other places. A view flying through the clouds
// at a km a second has moved on before it has, and the clouds before it came apart in specks: more samples then.
static TAutoConsoleVariable<float> CVarCloudsFastSamples(TEXT("slonk.Clouds.FastSamples"), 7.f,
	TEXT("As slonk.Clouds.LowSamples, for a view moving through the clouds at 800 m a second and more (from 150 m a second, eased)"));
static TAutoConsoleVariable<float> CVarCloudsAmongSamples(TEXT("slonk.Clouds.AmongSamples"), 7.f,
	TEXT("As slonk.Clouds.LowSamples, for a view in among a world's clouds (APlanetBody::WorldCloudsAmong)"));
static TAutoConsoleVariable<float> CVarCloudsLightScale(TEXT("slonk.Clouds.LightScale"), 1.93f,
	TEXT("How much brighter the sun lights a world's clouds in depth than the engine's scattering has it (the light's cloud scattered luminance scale while they are drawn: its multiple scattering is an approximation, and the shell they hand over to is lit brighter)"));
static TAutoConsoleVariable<float> CVarCloudsShadowKmPerKm(TEXT("slonk.Clouds.ShadowKmPerKm"), 5.f,
	TEXT("Over a world's clouds in depth, how far round the sun's cloud shadow map reaches for each km the camera is up (150 km at the least)"));
static TAutoConsoleVariable<float> CVarCloudsShadowKmMax(TEXT("slonk.Clouds.ShadowKmMax"), 400.f,
	TEXT("Over a world's clouds in depth, the furthest round the sun's cloud shadow map reaches, km"));
static TAutoConsoleVariable<float> CVarCloudsFadeKm(TEXT("slonk.Clouds.FadeKm"), 1500.f,
	TEXT("The band over slonk.Clouds.RangeKm where a world's clouds in depth thin out to its cloud shell, km"));
// How far round the camera the sun's cloud shadow map reaches over a giant's decks, km (0: the 150 it has elsewhere).
static TAutoConsoleVariable<float> CVarGiantDeckShadowKm(TEXT("slonk.Giant.DeckShadowKm"), 0.f,
	TEXT("How far round the camera the sun's cloud shadow map reaches over a giant's decks, km (0: 150, as elsewhere: the decks shadow themselves by marching, the map only shades the ship and the face)"));
#include "Engine/Texture2D.h"
#include "RenderUtils.h"
#include "SceneInterface.h"
#include "Materials/Material.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "GameFramework/WorldSettings.h"
#include "SpaceTarget.h"
#include "StarshipHUD.h"
#include "StarshipPawn.h"
#include "StarshipPlayerController.h"
#include "PersonPawn.h"

ASlonkGameMode::ASlonkGameMode()
{
	PrimaryActorTick.bCanEverTick = true;
	FloatingOrigin = CreateDefaultSubobject<UFloatingOriginComponent>(TEXT("FloatingOrigin"));
	DefaultPawnClass = AStarshipPawn::StaticClass();
	PlayerControllerClass = AStarshipPlayerController::StaticClass();
	HUDClass = AStarshipHUD::StaticClass();
	// Three real neighbours of the Sun, at their sky bearings and distances (J2000), one star each.
	{
		FStarSystemSpec A; A.Name = TEXT("Alpha Centauri"); A.RightAscensionHours = 14.66f; A.DeclinationDeg = -60.83f; A.DistanceLy = 4.37f; A.StarClass = EStarClass::G; A.Seed = 4371;
		A.CompanionClass = EStarClass::K; A.CompanionSeparationAU = 23.f;          // Alpha Centauri B, an orange K1 star
		FStarSystemSpec B; B.Name = TEXT("Barnard's Star"); B.RightAscensionHours = 17.96f; B.DeclinationDeg = 4.69f; B.DistanceLy = 5.96f; B.StarClass = EStarClass::M; B.Seed = 5963;
		FStarSystemSpec C; C.Name = TEXT("Sirius"); C.RightAscensionHours = 6.75f; C.DeclinationDeg = -16.72f; C.DistanceLy = 8.6f; C.StarClass = EStarClass::A; C.Seed = 8601;
		C.CompanionClass = EStarClass::WhiteDwarf; C.CompanionSeparationAU = 20.f;  // Sirius B, the white dwarf
		StarSystems = { A, B, C };
	}
}

void ASlonkGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);
	DisableWorldBoundsChecks();
}

void ASlonkGameMode::BeginPlay()
{
	Super::BeginPlay();
	DisableWorldBoundsChecks();

	if (bSpawnTestTargets)
	{
		SpawnTestTargets();
	}
}

UFloatingOriginComponent* ASlonkGameMode::FindFloatingOrigin(const UWorld* World)
{
	if (const ASlonkGameMode* GM = World ? Cast<ASlonkGameMode>(World->GetAuthGameMode()) : nullptr)
	{
		return GM->FloatingOrigin;
	}
	return nullptr;
}

void ASlonkGameMode::StartPlay()
{
	Super::StartPlay();
	// (Now everything that the level has in it is there, or waits to be built behind the loading screen; and the captain has the ship.)
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (AStarshipPawn* Ship = PC ? Cast<AStarshipPawn>(PC->GetPawn()) : nullptr) { BeginInDock(*Ship); }
}

void ASlonkGameMode::BeginInDock(AStarshipPawn& Ship)
{
	UWorld* World = Ship.GetWorld(); const ASlonkGameMode* Mode = World ? World->GetAuthGameMode<ASlonkGameMode>() : nullptr;
	if (!Mode || Ship.IsShuttle() || !Ship.DockPilot) { return; }
	FString Where; const TCHAR* Line = FCommandLine::Get(); const bool bSaid = FParse::Value(Line, TEXT("SlonkStart="), Where);
	// (What is put before the ship to be looked at is put before her where the level has her.)
	FString Shown; const bool bShows = FParse::Value(Line, TEXT("SlonkScript="), Shown) || FParse::Value(Line, TEXT("SlonkProbeSeed="), Shown) || FParse::Value(Line, TEXT("SlonkAlienProbeSeed="), Shown) || FParse::Value(Line, TEXT("SlonkYard="), Shown);
	if (bSaid ? Where != TEXT("dock") : !Mode->bStartInDock || bShows) { return; }
#if WITH_EDITOR
	// (Played from where the editor's camera is: that is where somebody means to be.)
	if (TActorIterator<APlayerStartPIE>(World)) { return; }
#endif
	// (Behind the stations in the queue: there is no berth till one is built. The loading screen is up all the while.)
	USlonkLoadSubsystem::Enqueue(&Ship, TEXT("Making fast in Spacedock"), [Its = TWeakObjectPtr<AStarshipPawn>(&Ship)]()
	{
		AStarshipPawn* Us = Its.Get(); ASpaceStation* Station = Us ? UDockPilotComponent::NearestDock(*Us) : nullptr;
		if (!Station || !Us->DockPilot->BeginIn(*Station)) { UE_LOG(LogTemp, Warning, TEXT("No berth to begin in; starting in the open")); }
		else { UE_LOG(LogTemp, Log, TEXT("Beginning in bay %d of %s"), Us->DockPilot->GetPort() + 1, *Station->GetDisplayName()); }
	}, 0.5f);
}

void ASlonkGameMode::DisableWorldBoundsChecks()
{
	// Space has no floor: never kill actors for falling below KillZ, and let the ship roam the LWC range.
	if (AWorldSettings* WorldSettings = GetWorld() ? GetWorld()->GetWorldSettings() : nullptr)
	{
		WorldSettings->bEnableWorldBoundsChecks = false;
		WorldSettings->KillZ = -UE_OLD_HALF_WORLD_MAX;
	}
}

void ASlonkGameMode::SpawnStarSystems()
{
	UWorld* World = GetWorld();
	if (!World) { return; }
	FSlonkScopeTimer Timer(TEXT("ASlonkGameMode::SpawnStarSystems"));
	AStarSystem* Home = AStarSystem::CreateHome(World, HomeSystemName);
	if (Home && bSpawnHomeGiant) { SpawnHomeGiant(Home); }
	const FVector HomeStar = Home ? Home->GetStarLocation() : FVector::ZeroVector;
	for (const FStarSystemSpec& Spec : StarSystems)
	{
		AStarSystem::Generate(World, Spec, HomeStar);
	}
	// The catalogue's uncharted stars: in the sky from the start, their worlds when the ship goes there.
	if (UExplorationSubsystem* X = UExplorationSubsystem::Get(this)) { X->SpawnStars(World, HomeStar); }
	// What the Federation has founded out there: stations off their worlds, colony worlds lit.
	if (UFrontierSubsystem* F = UFrontierSubsystem::Get(this)) { F->SpawnSettlements(World); }
	// The rocks of the impact missions still open, back on their courses.
	if (UMissionSubsystem* Ms = GetGameInstance() ? GetGameInstance()->GetSubsystem<UMissionSubsystem>() : nullptr) { Ms->RestoreImpactors(); }
}

void ASlonkGameMode::SpawnHomeGiant(AStarSystem* Home)
{
	UWorld* World = GetWorld();
	if (!World || !Home) { return; }
	for (TActorIterator<APlanetBody> It(World); It; ++It)
	{
		if (It->Archetype == EPlanetArchetype::GasGiant && It->RadiusKm > 30000.f) { return; }		// the level already has a big one
	}
	const double A = FMath::DegreesToRadians((double)HomeGiantBearingDeg);
	const FVector Loc = Home->GetStarLocation() + FVector(FMath::Cos(A), FMath::Sin(A), 0.0) * (HomeGiantOrbitAu * AStarSystem::AuCm);
	APlanetBody* P = World->SpawnActorDeferred<APlanetBody>(APlanetBody::StaticClass(), FTransform(Loc), nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!P) { return; }
	P->Archetype = EPlanetArchetype::GasGiant; P->RadiusKm = HomeGiantRadiusKm;
	P->PaletteFamily = 0.2f;			// Jovian: cream, rust and orange belts, white zones
	P->bShowcaseMoons = true;
	P->SeedLocation = Loc; P->bSeedLocationSet = true;
	P->FinishSpawning(FTransform(Loc));
	Home->Adopt(P);
	Home->Planets.Add(P);
	Home->NameUnnamedWorlds();
	UE_LOG(LogTemp, Log, TEXT("Home giant %s: %.0f km at %.1f AU"), *P->GetDisplayName(), P->RadiusKm, HomeGiantOrbitAu);
}

void ASlonkGameMode::SpawnShowcaseMoons()
{
	// After the planets' first appearance pass, so each giant's rings are resolved. An icy moon the size of
	// Europa sits just outside the rings in their plane, a hazy moon the size of Titan further out.
	UWorld* World = GetWorld();
	if (!World) { return; }
	TArray<APlanetBody*> Giants;
	for (TActorIterator<APlanetBody> It(World); It; ++It)
	{
		if ((It->Style.bRings || It->bShowcaseMoons) && It->IsGiant()) { Giants.Add(*It); }
	}
	SpawnShowcaseMoonsFor(Giants);
}

void ASlonkGameMode::SpawnShowcaseMoonsFor(const TArray<APlanetBody*>& Giants)
{
	UWorld* World = GetWorld();
	if (!World) { return; }
	int32 N = 0;
	for (APlanetBody* G : Giants)
	{
		const FVector Centre = G->GetActorLocation();
		const double R = G->GetRadiusCm();
		const FVector Plane1 = G->GetActorRightVector(), Plane2 = G->GetActorForwardVector();
		struct FMoon { float RadiusKm; EMoonKind Kind; bool bHazy; double Radii; double Angle; };
		const FMoon Moons[] = {
			{ 1561.f, EMoonKind::Icy, false, FMath::Max(G->Style.RingOuter * 1.7, 3.2), 0.6 },
			{ 2575.f, EMoonKind::Rocky, true, FMath::Max(G->Style.RingOuter * 3.0, 6.0), 2.4 } };
		for (const FMoon& M : Moons)
		{
			const FVector Loc = Centre + (Plane1 * FMath::Cos(M.Angle) + Plane2 * FMath::Sin(M.Angle)) * (M.Radii * R);
			APlanetBody* P = World->SpawnActorDeferred<APlanetBody>(APlanetBody::StaticClass(), FTransform(Loc), nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
			if (!P) { continue; }
			P->Archetype = EPlanetArchetype::Moon; P->RadiusKm = M.RadiusKm;
			P->bForceMoonKind = true; P->ForcedMoonKind = M.Kind; P->bForceHazy = M.bHazy;
			P->PlanetName = AStarSystem::MoonDesignation(World, G);   // the next free numeral after any moon the level gave it
			P->SeedLocation = (G->bSeedLocationSet ? G->SeedLocation : Centre) + (Loc - Centre); P->bSeedLocationSet = true;   // stable under rebasing, like the giant's
			P->FinishSpawning(FTransform(Loc));
			++N;
		}
	}
	UE_LOG(LogTemp, Log, TEXT("Showcase moons: %d around %d ringed giants"), N, Giants.Num());
}

void ASlonkGameMode::SpawnNebulae()
{
	// One cloud a light-second across beyond each ringed giant, on the far side from the star so the giant and
	// its moons sit between; the first is the pink-and-blue emission cloud, the second cooler and greener.
	UWorld* World = GetWorld();
	if (!World) { return; }
	TArray<APlanetBody*> Giants;
	for (TActorIterator<APlanetBody> It(World); It; ++It)
	{
		if (It->Style.bRings && (It->ResolvedArchetype == EPlanetArchetype::GasGiant || It->ResolvedArchetype == EPlanetArchetype::IceGiant)) { Giants.Add(*It); }
	}
	SpawnNebulaeFor(Giants);
}

void ASlonkGameMode::SpawnNebulaeFor(const TArray<APlanetBody*>& Giants)
{
	UWorld* World = GetWorld();
	if (!World) { return; }
	int32 N = 0;
	TMap<const AStarSystem*, int32> Ordinals;   // for giants no system lists (the level's own): the order met
	for (APlanetBody* It : Giants)
	{
		if (!It) { continue; }
		const FVector Centre = It->GetActorLocation();
		// Away from the giant's own sun (the home star sits at the origin; another system's does not).
		const AStarSystem* Sys = AStarSystem::Nearest(World, Centre);
		// The cloud's seed and palette belong to the giant, not to how many clouds this pass has made: a system
		// dressed on arrival and the same system regenerated at the next start must get the same cloud. The
		// giant's place in its system's list and the system's seed give it; the first cloud of a system is the
		// pink one.
		int32 Ordinal = Sys ? Sys->Planets.IndexOfByKey(It) : INDEX_NONE;
		int32 Rank = 0;
		if (Sys && Ordinal != INDEX_NONE)
		{
			for (int32 i = 0; i < Ordinal; ++i) { const APlanetBody* P = Sys->Planets[i]; if (P && P->Style.bRings && P->IsGiant()) { ++Rank; } }
		}
		else { Ordinal = 100 + Ordinals.FindOrAdd(Sys); Rank = Ordinals[Sys]++; }
		const int32 SystemSeed = Sys ? Sys->Spec.Seed : 0;
		const FVector Away = (Centre - (Sys ? Sys->GetStarLocation() : FVector::ZeroVector)).GetSafeNormal();
		const double RadiusCm = 1.5e10;
		const FVector Loc = Centre + Away * (RadiusCm * 2.5) + It->GetActorRightVector() * (RadiusCm * 0.8);
		FActorSpawnParameters SP; SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ANebula* Neb = World->SpawnActor<ANebula>(ANebula::StaticClass(), Loc, FRotator::ZeroRotator, SP);
		if (!Neb) { continue; }
		Neb->NebulaName = It->GetDisplayName() + TEXT(" Nebula");
		Neb->RadiusKm = (float)(RadiusCm / 1.0e5);
		if (Rank == 0) { Neb->ColorA = FLinearColor(0.95f, 0.35f, 0.55f); Neb->ColorB = FLinearColor(0.3f, 0.45f, 1.0f); Neb->EmissiveColor = FLinearColor(1.0f, 0.5f, 0.8f); }
		else { Neb->ColorA = FLinearColor(0.35f, 0.9f, 0.7f); Neb->ColorB = FLinearColor(0.2f, 0.35f, 0.8f); Neb->EmissiveColor = FLinearColor(0.5f, 0.95f, 0.8f); }
		Neb->Seed = (float)((SystemSeed * 31 + Ordinal * 17 + 3) % 1000);
		Neb->ApplyAppearance();
		UE_LOG(LogTemp, Log, TEXT("%s: of its system's world %d, its ringed giant %d; seed %.0f"), *Neb->NebulaName, Ordinal, Rank, Neb->Seed);
		++N;
	}
	UE_LOG(LogTemp, Log, TEXT("Nebulae: %d"), N);
}

void ASlonkGameMode::DressSystem(AStarSystem* System)
{
	UWorld* World = GetWorld();
	if (!World || !System || !bShowcaseMoonsSpawned) { return; }   // the start passes have not run yet: they will cover it
	TArray<APlanetBody*> Moons, Clouds;
	for (APlanetBody* P : System->Planets)
	{
		if (!P || !P->IsGiant()) { continue; }
		if (P->Style.bRings || P->bShowcaseMoons) { Moons.Add(P); }
		if (P->Style.bRings) { Clouds.Add(P); }
	}
	if (bSpawnShowcaseMoons && Moons.Num() > 0) { SpawnShowcaseMoonsFor(Moons); }
	if (bSpawnNebulae && Clouds.Num() > 0) { SpawnNebulaeFor(Clouds); }
	System->AdoptLoose();
}

void ASlonkGameMode::SpawnTestTargets()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	FRandomStream Rng(TestTargetSeed);
	for (int32 i = 0; i < NumTestTargets; ++i)
	{
		// Mostly ahead of the player start (+X) so targets are easy to find, but with a spread.
		FVector Dir = Rng.GetUnitVector();
		Dir.X = FMath::Abs(Dir.X) + 0.5;
		Dir.Normalize();
		const double Distance = Rng.FRandRange(TestTargetMinDistance, TestTargetMaxDistance);

		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ASpaceTarget* Target = World->SpawnActor<ASpaceTarget>(ASpaceTarget::StaticClass(), Dir * Distance, Rng.GetUnitVector().Rotation(), Params);
		if (Target)
		{
			Target->RandomizeAppearance(Rng);
		}
	}
}

void ASlonkGameMode::Tick(float DeltaTime)
{
	FSlonkScopeTimer SlonkTimer_(TEXT("Tick SlonkGameMode"));
	Super::Tick(DeltaTime);
	if (bTrackStarLighting)
	{
		UpdateStarLighting();
	}
	// Other systems first, so the moon and nebula passes cover their giants too.
	if (!bStarSystemsSpawned)
	{
		bStarSystemsSpawned = true;
		if (bSpawnStarSystems) { SpawnStarSystems(); }
	}
	if (bSpawnShowcaseMoons && !bShowcaseMoonsSpawned)
	{
		bShowcaseMoonsSpawned = true;
		SpawnShowcaseMoons();
		if (bSpawnNebulae) { SpawnNebulae(); }
		// The deep-space stations come after the nebulae so they can sit beside them.
		for (TActorIterator<ASpaceTraffic> It(GetWorld()); It; ++It) { It->SpawnDeepSpaceStations(); }
	}
	// Bodies spawned later (moons, nebulae, traffic, the cube) hang from their system's anchor too.
	AdoptTimer -= DeltaTime;
	if (AdoptTimer <= 0.f)
	{
		AdoptTimer = 3.f;
		for (TActorIterator<AStarSystem> It(GetWorld()); It; ++It) { It->AdoptLoose(); }
	}
	if (bUseSkyAtmosphere)
	{
		UpdateSkyAtmosphere();
	}
}

void ASlonkGameMode::SetCloudWeatherTextures(UTexture* Weather, UTexture* Drift, UTexture* Ground)
{
	if (!CloudMID) { return; }
	auto Bind = [this](const TCHAR* Name, TWeakObjectPtr<UTexture>& Set, UTexture* Want, UTexture* Default)
	{
		UTexture* T = Want ? Want : Default;
		if (Set.Get() == T || !T) { return; }
		Set = T;
		CloudMID->SetTextureParameterValue(Name, T);
	};
	Bind(TEXT("Layout_CloudGlobalPattern"), CloudWeatherSet, Weather, CloudPatternDefault);
	Bind(TEXT("WeatherDrift"), CloudDriftSet, Drift, CloudDriftDefault);
	Bind(TEXT("WeatherGround"), CloudGroundSet, Ground, CloudGroundDefault);
}

double ASlonkGameMode::AirWidth(double DistKm, double RadiusKm, double AirKm)
{
	const double Width = AirKm / FMath::Max(DistKm, 1.0);
	return DistKm - RadiusKm < AirKm ? 1.0 + Width : Width;
}

void ASlonkGameMode::UpdateSkyAtmosphere()
{
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (!PC)
	{
		return;
	}
	FVector ViewLoc;
	FRotator ViewRot;
	PC->GetPlayerViewPoint(ViewLoc, ViewRot);

	// The planet whose atmosphere looks the deepest from here, among those near enough for it to show.
	APlanetBody* Best = nullptr;
	double BestWidth = 0.0, BestRadii = TNumericLimits<double>::Max();   // (its distance off its centre in its radii, for the layer below)
	for (TActorIterator<APlanetBody> It(World); It; ++It)
	{
		if (!It->Style.bAtmosphere)
		{
			continue;
		}
		float ScaleKm, AirKm;
		It->GetScatteringAirKm(ScaleKm, AirKm);
		const double DistKm = FVector::Dist(It->GetActorLocation(), ViewLoc) / 1.0e5;
		// (The world that has it keeps it until another's looks a twentieth deeper, and a twentieth past the limits, so it does
		// not go back and forth.)
		const double Hold = *It == AtmospherePlanet ? 1.05 : 1.0;
		const double Width = AirWidth(DistKm, It->RadiusKm, AirKm) * Hold;
		const double Radii = DistKm * 1.0e5 / It->GetRadiusCm();
		if (Radii > SkyAtmosphereRadii * Hold && Width < SkyAtmosphereMinWidth) { continue; }
		if (Width > BestWidth)
		{
			BestWidth = Width;
			BestRadii = Radii;
			Best = *It;
		}
	}

	if (Best != AtmospherePlanet)
	{
		if (AtmospherePlanet)
		{
			AtmospherePlanet->SetUsingSkyAtmosphere(false);
			AtmospherePlanet->SetCloudShellFade(1.f);
		}
		AtmospherePlanet = Best;
		CloudBudget = {};
		CloudViewFast = 0.f;
		CloudViewOf.Reset();
		UE_LOG(LogTemp, Log, TEXT("Sky atmosphere: %s"), Best ? *FString::Printf(TEXT("%s's (%.0f km), from %.1f of its radii off its centre"), *Best->GetDisplayName(), Best->RadiusKm, BestRadii) : TEXT("none"));
		// (Not in the last world's deck any more: the new one's is read below.)
		bSunHiddenInDeck = false;
		// (The last world's weather let go of: it drops its maps far off, and this material would hold them.)
		SetCloudWeatherTextures(nullptr, nullptr, nullptr);
	}

	// The real-time sky capture only has a sky to capture while an atmosphere is active; without one the
	// renderer warns on screen and the capture is black anyway.
	SetSkyCaptureActive(AtmospherePlanet != nullptr);
	// The sky light's real-time capture is taken where the light stands (its component's place), not at the camera: left
	// behind by the floating origin (which skips it), it saw the sky from wherever the world was last shifted onto the
	// ship, and from over a deck it lit the ground and the ship under the deck near black (a ship gliding down from 120 km
	// to 41 km under a Venus's deck), as a capture under a clear sky taken high up lights the ground too dimly. Kept on
	// the view, within a kilometre.
	if (CVarSkyCaptureFollows.GetValueOnGameThread() != 0)
	{
		for (TActorIterator<ASkyLight> It(World); It; ++It)
		{
			if (FVector::DistSquared(It->GetActorLocation(), ViewLoc) > FMath::Square(1.0e5)) { It->SetActorLocation(ViewLoc); }
		}
	}
	// Worlds seen through this sky composite like the sky itself (see APlanetBody::SetSkyBehind): any other world
	// further off than the atmosphere's planet, so a moon in front of it keeps its own light.
	{
		const double PlanetDist = AtmospherePlanet ? FVector::Dist(ViewLoc, AtmospherePlanet->GetActorLocation()) : 0.0;
		for (TActorIterator<APlanetBody> It(World); It; ++It)
		{
			const bool bBehind = AtmospherePlanet && *It != AtmospherePlanet && FVector::Dist(ViewLoc, It->GetActorLocation()) > PlanetDist;
			It->SetSkyBehind(bBehind ? 1.f : 0.f);
		}
	}
	if (!AtmospherePlanet)
	{
		ApplyDeckSightCount(0.f);
		ApplyCloudUpsampling(0.0);
		ApplyGiantHazeDepth(0.f, 0.f);
		ApplyCloudShadowLF(nullptr);
		if (SkyAtmosphere && SkyAtmosphere->IsVisible())
		{
			SkyAtmosphere->SetVisibility(false);
		}
		if (VolumetricCloud && VolumetricCloud->IsVisible())
		{
			VolumetricCloud->SetVisibility(false);
		}
		return;
	}
	// In a deck world's deck (the sun's shadows off the clouds, in the lights below, this frame): from 0.6 optical depths
	// of it over the camera, and back out under 0.4, so it does not flicker as the ship climbs through it. (The engine
	// darkens every order of the clouds' scattered light by the ship's sharp shadow, so in the deck's upper cloud, under
	// about one optical depth, the ship still threw a dark plume kilometres long; over the deck, in its haze, its shadow
	// still falls on the deck's top.)
	{
		const float DeckOver = AtmospherePlanet->DeckOpticalDepthAbove(ViewLoc);
		bSunHiddenInDeck = bSunHiddenInDeck ? DeckOver > 0.4f : DeckOver > 0.6f;
	}

	if (!AtmosphereHolder)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AtmosphereHolder = World->SpawnActor<AActor>(AActor::StaticClass(), AtmospherePlanet->GetActorLocation(), FRotator::ZeroRotator, Params);
		if (!AtmosphereHolder)
		{
			return;
		}
		USceneComponent* Root = NewObject<USceneComponent>(AtmosphereHolder, TEXT("Root"));
		Root->RegisterComponent();
		AtmosphereHolder->SetRootComponent(Root);
		SkyAtmosphere = NewObject<USkyAtmosphereComponent>(AtmosphereHolder, TEXT("SkyAtmosphere"));
		SkyAtmosphere->TransformMode = ESkyAtmosphereTransformMode::PlanetCenterAtComponentTransform;
		SkyAtmosphere->SetupAttachment(Root);
		SkyAtmosphere->RegisterComponent();
		// Volumetric clouds ride the same planet: with a Sky Atmosphere in the scene the renderer takes the
		// cloud layer's centre and ground radius from it, so the layer wraps this planet wherever it is.
		VolumetricCloud = NewObject<UVolumetricCloudComponent>(AtmosphereHolder, TEXT("VolumetricCloud"));
		VolumetricCloud->SetupAttachment(Root);
		// The project's copy of the engine's simple cloud material, which lays the coverage out from each world's
		// weather map instead of a tiled 256 km pattern; the engine instance if the copy is missing.
		UMaterialInterface* CloudMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Slonk/Materials/M_SlonkVolumetricCloud.M_SlonkVolumetricCloud"));
		if (!CloudMat)
		{
			CloudMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/EngineSky/VolumetricClouds/m_SimpleVolumetricCloud_Inst.m_SimpleVolumetricCloud_Inst"));
		}
		if (CloudMat)
		{
			// A dynamic instance so each world can set its coverage, density and colour.
			CloudMID = UMaterialInstanceDynamic::Create(CloudMat, this);
			VolumetricCloud->SetMaterial(CloudMID ? static_cast<UMaterialInterface*>(CloudMID) : CloudMat);
			// (The material's own textures for the weather's, put back where a world has none.)
			if (CloudMID)
			{
				UTexture* T = nullptr;
				if (CloudMID->GetTextureParameterValue(FHashedMaterialParameterInfo(TEXT("Layout_CloudGlobalPattern")), T)) { CloudPatternDefault = T; }
				T = nullptr;
				if (CloudMID->GetTextureParameterValue(FHashedMaterialParameterInfo(TEXT("WeatherDrift")), T)) { CloudDriftDefault = T; }
				T = nullptr;
				if (CloudMID->GetTextureParameterValue(FHashedMaterialParameterInfo(TEXT("WeatherGround")), T)) { CloudGroundDefault = T; }
			}
		}
		VolumetricCloud->SetLayerBottomAltitude(CloudLayerBottomKm);
		VolumetricCloud->SetLayerHeight(CloudLayerHeightKm);
		VolumetricCloud->SetbUsePerSampleAtmosphericLightTransmittance(true);
		CloudViewSamples = 0.6f;
		VolumetricCloud->SetViewSampleCountScale(CloudViewSamples);
		VolumetricCloud->SetShadowViewSampleCountScale(0.5f);
		VolumetricCloud->SetVisibility(false);
		VolumetricCloud->RegisterComponent();
	}

	// Sunlight must be flagged as an atmosphere light for the scattering to pick it up.
	for (TActorIterator<ADirectionalLight> It(World); It; ++It)
	{
		if (UDirectionalLightComponent* LightComp = Cast<UDirectionalLightComponent>(It->GetLightComponent()))
		{
			if (!LightComp->bAtmosphereSunLight)
			{
				LightComp->SetAtmosphereSunLight(true);
			}
			// Without this the engine applies one global transmittance, evaluated at ground level with the
			// atmosphere's +Z as "up". Our sun lies in the orbital plane, so that is a permanent sunset: every
			// lit surface came out dark maroon. Per pixel, each point gets its own sun elevation.
			if (!LightComp->bPerPixelAtmosphereTransmittance)
			{
				LightComp->bPerPixelAtmosphereTransmittance = true;
				LightComp->MarkRenderStateDirty();
			}
			// The clouds throw their shadows on the ground and take the ship's and the terrain's; the sun also
			// shades the atmosphere through them. (Not deep in a deck world's deck, where the sun's own light is gone
			// and what lights the cloud comes from all about: the renderer takes the ship's sharp shadow out of all of
			// it, even its many times scattered light, and a dark plume ran from the ship for kilometres.)
			const bool bOnClouds = bShadowsOnClouds && !bSunHiddenInDeck;
			if (LightComp->bCastShadowsOnClouds != bOnClouds)
			{
				LightComp->bCastShadowsOnClouds = bOnClouds;
				LightComp->MarkRenderStateDirty();
			}
			// What stands in the sun shades the air, but only where there are virtual shadow maps (asked as the renderer asks it).
			// The engine draws the sky's tables before the frame's shadow maps. With virtual ones that early look finds nothing and
			// shades nothing; without them (Direct3D 11, a Mac without SM6) it reads the widest cascade's map before it is drawn, and
			// large parts of a clear day's sky came out dark, with a hard edge. The clouds' shadow on the air is another matter:
			// CloudShadowOnAtmosphereStrength.
			const bool bOnAir = World->Scene && UseVirtualShadowMaps(World->Scene->GetShaderPlatform());
			if (LightComp->bCastShadowsOnAtmosphere != bOnAir)
			{
				LightComp->bCastShadowsOnAtmosphere = bOnAir;
				LightComp->MarkRenderStateDirty();
			}
			if (!LightComp->bCastCloudShadows)
			{
				LightComp->bCastCloudShadows = true;
				LightComp->CloudShadowStrength = CloudShadowStrength;
				LightComp->CloudShadowExtent = 150.f;
				// The shadow map ray-marches the layer per texel: 512 square cost 10 ms on an M1 Pro, 256 costs 3,
				// and cloud shadows are soft anyway.
				LightComp->CloudShadowMapResolutionScale = 0.5f;
				LightComp->CloudShadowRaySampleCountScale = CloudShadowSamples;
				LightComp->MarkRenderStateDirty();
			}
		}
	}

	AtmosphereHolder->SetActorLocation(AtmospherePlanet->GetActorLocation());
	const FPlanetStyle& S = AtmospherePlanet->Style;
	const float RadiusKm = AtmospherePlanet->RadiusKm;
	// The style's AtmosphereDepth sizes the far glow shell; the real scattering layer is much thinner
	// (Earth: 1% of the radius), otherwise the limb from orbit becomes a thick white ring.
	// Per-world layer from the style; the old formula stays as the fallback for hand-placed planets.
	float ScaleKm, HeightKm;
	AtmospherePlanet->GetScatteringAirKm(ScaleKm, HeightKm);
	// The atmosphere's ground sits a little below the rendered surface: pixels at or under the ground radius get
	// the full-atmosphere transmittance (black) from the aerial perspective LUT, which blacked out the un-displaced
	// far sphere and every ocean.
	// 0.05% of the radius (3 km on an Earth) keeps the sea off the LUT's ground while the air at the surface stays
	// near full density; the old 0.8% put the surface 45 km up a real atmosphere.
	SkyAtmosphere->SetBottomRadius(RadiusKm * 0.9995f);
	SkyAtmosphere->SetAtmosphereHeight(HeightKm);
	// Scale heights proportional to the atmosphere thickness (Earth: 60 km / 8 km / 1.2 km).
	SkyAtmosphere->SetRayleighExponentialDistribution(ScaleKm);
	// The haze a quarter of the air's depth, or (the genome's lowland haze) its own, lower: there it keeps the same
	// column over the sea with a denser foot, so it lies in the valleys and thins out over the heights. The sky's
	// ground is 0.05% of the radius under the sea (above), and the haze's density is measured from it: the column
	// kept is the one over the sea, or a low haze's foot would lie under the ground.
	const float AirHazeKm = ScaleKm * 0.25f;
	const float HazeKm = S.HazeScaleHeightKm > 0.f ? FMath::Clamp(S.HazeScaleHeightKm, 0.2f, AirHazeKm * 0.8f) : AirHazeKm;
	const float UnderSeaKm = RadiusKm * 0.0005f;
	const float HazeFoot = S.HazeScaleHeightKm > 0.f ? (AirHazeKm / HazeKm) * FMath::Exp(UnderSeaKm / HazeKm - UnderSeaKm / AirHazeKm) : 1.f;
	SkyAtmosphere->SetMieExponentialDistribution(HazeKm);
	// Artistic Rayleigh: the planet's atmosphere colour decides which wavelengths scatter most.
	// Raised to the 1.6 so the style's sky-blue (0.35, 0.6, 1) becomes the real Rayleigh ratio (0.18, 0.41, 1);
	// taken straight it scatters too much red and the sky goes grey.
	SkyAtmosphere->SetRayleighScattering(SlonkGenome::RayleighOf(S.AtmosphereColor));
	// Thinner atmospheres need stronger coefficients to show at all; Earth is 0.0331 at 60 km.
	// Earth is 0.0331 / 0.004 at 60 km; keep that density regardless of planet size, scaled by the style's intensity.
	// A deeper layer gets a proportionally weaker coefficient (optical depth grows only as the 0.4 power of the
	// scale height), so thickening the atmosphere widens the limb instead of whiting it out.
	const float DepthScale = FMath::Pow(16.f / FMath::Max(ScaleKm, 1.f), 0.6f);
	SkyAtmosphere->SetRayleighScatteringScale(0.0331f * (S.Intensity / 2.2f) * 0.7f * DepthScale * S.SkyScatterScale);
	const float MieScale = 0.003996f * (0.5f + S.Haze * 8.f) * DepthScale * HazeFoot;
	SkyAtmosphere->SetMieScatteringScale(MieScale);
	SkyAtmosphere->SetMieAnisotropy(0.8f);
	// A tinted haze scatters its own colour and takes up the rest, so it dims every colour alike and the sun through it
	// stays white; an untinted one is the component's own, as placed.
	if (!bMieDefaultsKept)
	{
		MieScatteringDefault = SkyAtmosphere->MieScattering;
		MieAbsorptionDefault = SkyAtmosphere->MieAbsorption;
		MieAbsorptionScaleDefault = SkyAtmosphere->MieAbsorptionScale;
		bMieDefaultsKept = true;
	}
	if (!S.HazeColor.Equals(FLinearColor::White, 1.0e-3f))
	{
		const FLinearColor Tint = S.HazeColor / FMath::Max(S.HazeColor.GetMax(), KINDA_SMALL_NUMBER);
		SkyAtmosphere->SetMieScattering(FLinearColor(Tint.R, Tint.G, Tint.B));
		SkyAtmosphere->SetMieAbsorption(FLinearColor(1.f - Tint.R, 1.f - Tint.G, 1.f - Tint.B));
		SkyAtmosphere->SetMieAbsorptionScale(MieScale);
	}
	else
	{
		SkyAtmosphere->SetMieScattering(MieScatteringDefault);
		SkyAtmosphere->SetMieAbsorption(MieAbsorptionDefault);
		SkyAtmosphere->SetMieAbsorptionScale(MieAbsorptionScaleDefault);
	}
	// Keep distant terrain readable from orbit.
	SkyAtmosphere->SetAerialPespectiveViewDistanceScale(GAerialDistanceScale);
	SkyAtmosphere->SetGroundAlbedo(S.OceanColor.ToFColor(true));
	// Full boost inside the atmosphere (the sky needs it to read), easing off with altitude so the limb seen
	// from orbit stays a thin blue line instead of a white ring.
	const double AltitudeKm = (FVector::Dist(ViewLoc, AtmospherePlanet->GetActorLocation()) - AtmospherePlanet->GetRadiusCm()) / 100000.0;
	const float Blend = FMath::Clamp((float)(AltitudeKm / (HeightKm * 8.0)), 0.f, 1.f);
	// The cloud shadow map covers 150 km about the view: from orbit its edge texels smear along a low sun into long
	// dark arcs across the sea, and a clump's shadow is under a pixel from up there anyway. Fade the shadows out
	// between 50 and 250 km up (the light is one actor; the setter is cheap but still gated).
	{
		float ShadowFade = 1.f - FMath::Clamp((float)((AltitudeKm - 50.0) / 200.0), 0.f, 1.f);
		// Among a giant's decks the map is wrong two ways. It keeps one slab a texel (the front of the topmost cloud and
		// the mean extinction under it), so over a belt, with only a thin haze over it, the ship was shadowed as if under
		// the deck below it; and its edge texels, smeared beyond its reach, shadowed the face as if under every deck where
		// it shows past the decks (beyond the layer's tracing distance, toward the horizon): a dark band along it. Over the
		// top deck of the column the camera is in nothing shadows the ship, and the face stands for the decks' tops: no
		// cloud shadow there; under that deck, the map's.
		// (Eased over a third of a second or so: where the CPU's column strays from the drawn one, a band's edge or an
		// anvil's, the shadow comes and goes rather than pops.)
		if (AtmospherePlanet->IsGiant() && AtmospherePlanet->GetGiantDecksMaterial())
		{
			const float Want = AtmospherePlanet->GiantSunShadowAt(ViewLoc, AltitudeKm);
			GiantShadowEased = GiantShadowEased < 0.f || GiantShadowPlanet.Get() != AtmospherePlanet ? Want : FMath::FInterpTo(GiantShadowEased, Want, World->GetDeltaSeconds(), 3.f);
			GiantShadowPlanet = AtmospherePlanet;
			ShadowFade = GiantShadowEased;
		}
		else { GiantShadowEased = -1.f; }
		CloudShadowFadeNow = ShadowFade;
		// (The fade is the shadow's strength on surfaces, the ground's and the ship's, and on the air: the light's cloud
		// shadow strength scales the optical depth the map keeps, so under a thick deck it hardly faded, and at 0 the map is
		// not drawn at all (a switch at 250 km). It stays whole while the shadow is shown. Set in steps, each re-registering
		// the light: of 0.02, of 0.05 while a giant's shadow eases, which moves it every frame; but always onto either end,
		// so it is never left a step short of none, its map still drawn, nor of all of it.)
		float OnSurface = FMath::Clamp(ShadowFade, 0.f, 1.f);
		if (OnSurface < 0.02f) { OnSurface = 0.f; }
		else if (OnSurface > 0.98f) { OnSurface = 1.f; }
		const float Strength = OnSurface > 0.f ? CloudShadowStrength : 0.f;
		// (On the air it goes as she climbs out of the clouds: APlanetBody::CloudShadeOnAir. A giant's goes by its own rule.
		// In steps of 0.05, each from where it was last set, so one height held does not set it to and fro.)
		const float AirShare = GiantShadowEased >= 0.f ? 1.f : AtmospherePlanet->CloudShadeOnAir(AltitudeKm);
		const float OnAir = OnSurface * AirShare;
		const float Step = GiantShadowEased >= 0.f ? 0.05f : 0.02f;
		for (TActorIterator<ADirectionalLight> It(World); It; ++It)
		{
			if (UDirectionalLightComponent* LightComp = Cast<UDirectionalLightComponent>(It->GetLightComponent()))
			{
				const float Had = LightComp->CloudShadowOnSurfaceStrength;
				const float HadOnAir = LightComp->CloudShadowOnAtmosphereStrength;
				const bool bEnd = Had != OnSurface && (OnSurface == 0.f || OnSurface == 1.f);
				// (All of the ground's again, or none.)
				const bool bAirEnd = AirShare >= 1.f ? HadOnAir != Had : AirShare <= 0.f && HadOnAir != 0.f;
				if (bEnd || bAirEnd || FMath::Abs(Had - OnSurface) > Step || FMath::Abs(HadOnAir - OnAir) > 0.05f || LightComp->CloudShadowStrength != Strength)
				{
					LightComp->CloudShadowOnSurfaceStrength = OnSurface;
					LightComp->CloudShadowOnAtmosphereStrength = OnAir;
					LightComp->CloudShadowStrength = Strength;
					LightComp->MarkRenderStateDirty();
				}
			}
		}
	}
	const float Boost = FMath::Lerp(SkyLuminanceBoost, FMath::Max(SkyLuminanceBoost * 0.3f, 1.f), Blend);
	// Aerial perspective washes the surface out from orbit at anything above 1x; only boost it when inside.
	const float ApBoost = FMath::Lerp(FMath::Max(SkyLuminanceBoost * 0.5f, 1.f), 1.f, Blend);
	// The captured sky is full daylight wherever the sky light sits, so in orbit it floods everything with
	// ambient (no dark sides, no visible sun glint). Fade it out with altitude; a trace stays as planetshine.
	// Under an unbroken deck the sun's light reaches the ground only through the deck, as the sky light: it rises
	// as the world's sky is a deck (Venus, a hazy moon); broken and scattered skies, the ocean worlds' marine layer
	// among them, keep the clear sky's, the sun coming through their gaps.
	const float Overcast = S.bClouds ? FMath::SmoothStep(0.6f, 1.f, S.CloudDeck) * FMath::SmoothStep(0.6f, 0.9f, S.CloudCoverage) : 0.f;
	// Deep under a deck world's deck its air keeps the light from the ground as it falls through it, the red most
	// (SlonkFog::DeckAirLight, the deep air's own: a Venus's ground lit some 0.16, 0.09 and 0.04 as brightly as the air
	// just under its base, in red, green and blue): the sky light dimmed and reddened as the camera goes down.
	FLinearColor Deep = FLinearColor::White;
	{
		SlonkFog::FDeckAir Air;
		AtmospherePlanet->GetDeckAir(Air);
		if (Air.IsOn()) { Deep = SlonkFog::DeckAirLight(Air, AltitudeKm * 1000.0); }
	}
	const float DeepMax = FMath::Max3(Deep.R, Deep.G, Deep.B);
	ApplySkyLightIntensity(FMath::Lerp(SkyLightIntensityNearPlanet, SkyLightIntensityOvercast, Overcast) * FMath::Lerp(1.f, 0.04f, Blend) * DeepMax);
	ApplySkyLightColor(DeepMax > 1.0e-4f ? FLinearColor(Deep.R / DeepMax, Deep.G / DeepMax, Deep.B / DeepMax, 1.f) : FLinearColor::White);
	// Daylight: inside the atmosphere with the sun up, the sky outshines the star field, so hide it (the
	// sprites are sized for space and would burn through the blue).
	if (APawn* ViewPawn = UGameplayStatics::GetPlayerPawn(this, 0))
	{
		AStarshipPawn* Ship = Cast<AStarshipPawn>(ViewPawn);
		if (const APersonPawn* Person = Cast<APersonPawn>(ViewPawn)) { Ship = Person->Craft.Get(); } // the sky is still the craft's
		if (Ship)
		{
			const FVector Up = (ViewLoc - AtmospherePlanet->GetActorLocation()).GetSafeNormal();
			const float SunUp = (float)FVector::DotProduct(Up, AtmospherePlanet->GetStarDirection());
			const float Daylight = (1.f - FMath::Clamp((float)(AltitudeKm / (HeightKm * 1.2)), 0.f, 1.f)) * FMath::Clamp(SunUp * 6.f + 0.3f, 0.f, 1.f);
			// Fade the stars out across the middle of the daylight range rather than switching them off: leaving
			// the atmosphere the sky went black a beat before the stars appeared.
			Ship->SetStarFieldFade(1.f - FMath::SmoothStep(0.2f, 0.7f, Daylight));
		}
	}
	SkyAtmosphere->SetSkyLuminanceFactor(FLinearColor(Boost, Boost, Boost));
	SkyAtmosphere->SetSkyAndAerialPerspectiveLuminanceFactor(FLinearColor(ApBoost, ApBoost, ApBoost));
	SkyAtmosphere->SetMultiScatteringFactor(1.f);
	if (!SkyAtmosphere->IsVisible())
	{
		SkyAtmosphere->SetVisibility(true);
	}
	AtmospherePlanet->SetUsingSkyAtmosphere(true);
	// Volumetric clouds near the planet, the shell further out (the shell reads from orbit; the ray-marched
	// layer is for the sky overhead and the shadows it throws).
	if (VolumetricCloud)
	{
		// Crossfade between the ray-marched layer and the cloud shell over a band of altitude: the layer at full
		// density out to VolumetricCloudRangeKm, the shell at full opacity VolumetricCloudFadeKm further out, and
		// in between the layer thins as the shell comes in, so nothing pops at the hand-over.
		const bool bHasLayer = bUseVolumetricClouds && S.bClouds && S.CloudThicknessKm > 0.f;
		// (A giant's own decks from much higher: they are its face in depth, so they can take over while the whole disc
		// is in view, and the hand-over is made where the far-off deck is hard to tell from the face.)
		// (Any other world's clouds in depth, laid out as its shell lays them out, from high up too.)
		const bool bGiantDecksHere = AtmospherePlanet->IsGiant() && AtmospherePlanet->GetGiantDecksMaterial() != nullptr;
		const bool bWorldCloudsHere = !AtmospherePlanet->IsGiant() && AtmospherePlanet->GetWorldCloudsMaterial() != nullptr;
		const float HandRangeKm = bGiantDecksHere ? FMath::Max(CVarGiantDeckRangeKm.GetValueOnGameThread(), 100.f)
			: bWorldCloudsHere ? FMath::Max(CVarCloudsRangeKm.GetValueOnGameThread(), 100.f) : VolumetricCloudRangeKm;
		const float HandFadeKm = bGiantDecksHere ? FMath::Max(CVarGiantDeckFadeKm.GetValueOnGameThread(), 100.f)
			: bWorldCloudsHere ? FMath::Max(CVarCloudsFadeKm.GetValueOnGameThread(), 100.f) : VolumetricCloudFadeKm;
		const float RangeRadii = 1.f + HandRangeKm / FMath::Max(RadiusKm, 1.f);
		const float FadeRadii = HandFadeKm / FMath::Max(RadiusKm, 1.f);
		float Shell = bHasLayer ? FMath::SmoothStep(RangeRadii, RangeRadii + FadeRadii, (float)BestRadii) : 1.f;
		// (Our own clouds' band blended from the engine layer's over the second half of the weather map's fade-in, as ours
		// come in, so the hand-over does not jump the frame the map comes in.)
		if (bHasLayer && bWorldCloudsHere)
		{
			const float OldRange = 1.f + VolumetricCloudRangeKm / FMath::Max(RadiusKm, 1.f);
			const float OldShell = FMath::SmoothStep(OldRange, OldRange + VolumetricCloudFadeKm / FMath::Max(RadiusKm, 1.f), (float)BestRadii);
			Shell = FMath::Lerp(OldShell, Shell, FMath::Clamp(2.f * AtmospherePlanet->GetWeatherStrength() - 1.f, 0.f, 1.f));
		}
		const bool bVolumetric = bHasLayer && Shell < 0.999f;
		if (VolumetricCloud->IsVisible() != bVolumetric)
		{
			VolumetricCloud->SetVisibility(bVolumetric);
		}
		if (!bVolumetric) { AtmospherePlanet->SetLayerReachKm(1.0e9f); ApplyDeckSightCount(0.f); ApplyCloudUpsampling(0.0); ApplyGiantHazeDepth(0.f, 0.f); ApplyCloudShadowLF(nullptr); }
		AtmospherePlanet->SetCloudShellFade(Shell);
		// A giant wearing its face draws its decks inside with a material of its own (M_GiantDecks, its parameters set
		// by the planet each frame), laid out as the face is, in place of the engine's.
		// (Any other world with weather its clouds in depth, M_WorldClouds, laid out as its shell is.)
		UMaterialInterface* Decks = bVolumetric && bGiantDecksHere ? AtmospherePlanet->GetGiantDecksMaterial() : nullptr;
		UMaterialInterface* WorldClouds = bVolumetric && bWorldCloudsHere ? AtmospherePlanet->GetWorldCloudsMaterial() : nullptr;
		UMaterialInterface* Ours = Decks ? Decks : WorldClouds;
		UMaterialInterface* WantMat = Ours ? Ours : (CloudMID ? static_cast<UMaterialInterface*>(CloudMID) : nullptr);
		if (bVolumetric && WantMat && VolumetricCloud->GetMaterial() != WantMat)
		{
			VolumetricCloud->SetMaterial(WantMat);
		}
		if (bVolumetric && CloudMID)
		{
			// (Thinning out over the first half of the weather map's fade-in where our own clouds come in over its second.)
			const bool bWorldCloudsComing = !AtmospherePlanet->IsGiant() && AtmospherePlanet->HasWorldClouds();
			const float EngineIn = bWorldCloudsComing ? FMath::Clamp(1.f - 2.f * AtmospherePlanet->GetWeatherStrength(), 0.f, 1.f) : 1.f;
			CloudMID->SetScalarParameterValue(TEXT("Cloud_GlobalDensity"), 0.008f * S.CloudDensity * (1.f - Shell) * EngineIn);
			// The weather map is laid over the cloud shell's frame: the layer samples it by the direction from the
			// planet's centre in that frame, so the two agree wherever the hand-over catches them.
			const FTransform Frame = AtmospherePlanet->GetCloudFrame();
			const FVector C = AtmospherePlanet->GetActorLocation();
			CloudMID->SetVectorParameterValue(TEXT("PlanetCenter"), FLinearColor((float)C.X, (float)C.Y, (float)C.Z, 0.f));
			const FVector AX = Frame.GetUnitAxis(EAxis::X), AY = Frame.GetUnitAxis(EAxis::Y), AZ = Frame.GetUnitAxis(EAxis::Z);
			CloudMID->SetVectorParameterValue(TEXT("PlanetAxisX"), FLinearColor(AX.X, AX.Y, AX.Z, 0.f));
			CloudMID->SetVectorParameterValue(TEXT("PlanetAxisY"), FLinearColor(AY.X, AY.Y, AY.Z, 0.f));
			CloudMID->SetVectorParameterValue(TEXT("PlanetAxisZ"), FLinearColor(AZ.X, AZ.Y, AZ.Z, 0.f));
			const float WeatherIn = AtmospherePlanet->GetWeatherStrength();
			CloudMID->SetScalarParameterValue(TEXT("WeatherStrength"), WeatherIn);
			// Giants: the layer's albedo by zone and belt from the map and darker with depth; other worlds keep one colour.
			const bool bGiant = AtmospherePlanet->IsGiant();
			CloudMID->SetScalarParameterValue(TEXT("BandTint"), bGiant ? WeatherIn : 0.f);
			CloudMID->SetVectorParameterValue(TEXT("ZoneColor"), S.MountainColor);
			CloudMID->SetVectorParameterValue(TEXT("BeltColor"), S.OceanColor);
			// Beyond the layer's reach the shell covers the rest of the disc (on a giant the horizon is thousands of km off).
			// (Beyond where our own clouds start to thin out, toward the horizon: APlanetBody::WorldCloudShellBandKm.)
			if (WorldClouds)
			{
				float FromKm = 0.f, ToKm = 0.f;
				AtmospherePlanet->WorldCloudShellBandKm(AltitudeKm, FromKm, ToKm);
				AtmospherePlanet->SetLayerReachKm(ToKm, ToKm - FromKm);
			}
			else { AtmospherePlanet->SetLayerReachKm((VolumetricCloudRangeKm + VolumetricCloudFadeKm) * 1.8f); }
			// With the map in, its masses carry the coverage: the bias sits at a scattered sky and the map pushes it
			// to a deck inside a mass and clear air outside; without it the style's bias sets a uniform sky.
			const float StyleBias = S.CloudCoverage * 1.2f - 0.7f + S.CloudDeck * 0.3f;
			CloudMID->SetScalarParameterValue(TEXT("Cloud_GlobalCoverage"), FMath::Lerp(StyleBias, -0.25f + S.CloudDeck * 0.3f, WeatherIn));
			if (!CloudParamOverrides.IsEmpty())
			{
				TArray<FString> Items; CloudParamOverrides.ParseIntoArray(Items, TEXT(";"));
				for (const FString& Item : Items)
				{
					FString Name, Value;
					if (!Item.Split(TEXT("="), &Name, &Value)) { continue; }
					TArray<FString> Comps; Value.ParseIntoArray(Comps, TEXT(","));
					if (Comps.Num() >= 4) { CloudMID->SetVectorParameterValue(*Name.TrimStartAndEnd(), FLinearColor(FCString::Atof(*Comps[0]), FCString::Atof(*Comps[1]), FCString::Atof(*Comps[2]), FCString::Atof(*Comps[3]))); }
					else if (Comps.Num() >= 1) { CloudMID->SetScalarParameterValue(*Name.TrimStartAndEnd(), FCString::Atof(*Comps[0])); }
				}
			}
			// The world's weather map; the weather moves: between its makings the map is carried on round each latitude as
			// the shell carries it (the layer has no map before to fade from: it takes each new one as it comes, close to
			// what it showed). What the ground holds in place (a range's caps, a cool sea's deck) is laid back over its
			// ground as the map is carried on (weather_uv.py's WeatherGround node). (None of them yet, or dropped: the
			// material's own, its advect 0.)
			UTexture2D* GroundTex = AtmospherePlanet->GetWeatherGroundMap();
			SetCloudWeatherTextures(AtmospherePlanet->GetWeatherMap(), AtmospherePlanet->GetWeatherDriftMap(), GroundTex);
			CloudMID->SetScalarParameterValue(TEXT("WeatherAdvect"), AtmospherePlanet->GetWeatherAdvect());
			CloudMID->SetScalarParameterValue(TEXT("WeatherGroundOn"), GroundTex && AtmospherePlanet->IsWeatherMoving() ? 1.f : 0.f);
		}
		if (bVolumetric)
		{
			const float ShadowKm = CVarGiantDeckShadowKm.GetValueOnGameThread();
			// (Over our own clouds on an Earth-like world, as far round as slonk.Clouds.ShadowKmPerKm times the height, up to
			// slonk.Clouds.ShadowKmMax: from some 30 km up the 150 km the map has elsewhere ended in the view, its edge texels
			// smeared beyond it, and a cyclone's eye from 60 km showed the sea in it lit in a square. The map keeps its texels'
			// number, so it costs the same; at 1000 km it shaded the ship and the ground in the clouds' gaps from 200 km up.)
			const float WantExtent = Decks && ShadowKm > 0.f ? ShadowKm : WorldClouds
				? FMath::Clamp((float)AltitudeKm * FMath::Max(CVarCloudsShadowKmPerKm.GetValueOnGameThread(), 0.f), 150.f, FMath::Max(CVarCloudsShadowKmMax.GetValueOnGameThread(), 150.f)) : 150.f;
			if (FMath::Abs(WantExtent - CloudShadowExtentSet) > 0.1f * CloudShadowExtentSet)
			{
				CloudShadowExtentSet = WantExtent;
				for (TActorIterator<ADirectionalLight> It(GetWorld()); It; ++It)
				{
					if (UDirectionalLightComponent* LightComp = Cast<UDirectionalLightComponent>(It->GetLightComponent()))
					{
						LightComp->CloudShadowExtent = WantExtent;
						LightComp->MarkRenderStateDirty();
					}
				}
			}
			// How far a view ray is marched inside the layer: a giant's deck is seen at grazing angles for hundreds of km
			// before the horizon, and its decks of our own out to where they thin out to the face from over them
			// (APlanetBody::GiantDeckTraceKm; their density fades short of it).
			float WantTrace = Decks ? AtmospherePlanet->GiantDeckTraceKm(AltitudeKm) : WorldClouds ? AtmospherePlanet->WorldCloudTraceKm(AltitudeKm)
				: AtmospherePlanet->IsGiant() ? 400.f : 150.f;
			// Inside a deck world's deck, only as far as can be seen through it (APlanetBody::DeckSightKm: from its lower
			// cloud some 6 km), and every ray given the whole count of samples: the renderer spreads its 57 over each ray as
			// traced, so going up through 300 km of it they were km apart, each many optical depths deep, and the sky some
			// ten times too bright where the view turned upward; and below 15 km of ray it takes a whole number of them in
			// proportion, one more every 260 m of the ray's length, which drew rings of 1% about the nadir.
			float DeckInside = 0.f, DeckSteps = 0.f;
			const float SightKm = WorldClouds ? AtmospherePlanet->DeckSightKm(ViewLoc, &DeckInside, &DeckSteps) : 0.f;
			if (SightKm > 0.f) { WantTrace = FMath::Lerp(WantTrace, FMath::Min(WantTrace, FMath::Max(SightKm, 1.f)), DeckInside); }
			ApplyDeckSightCount(DeckInside);
			ApplyCloudUpsampling(AltitudeKm);
			// Among a giant's decks, the air's haze out to the face's horizon (ApplyGiantHazeDepth).
			ApplyGiantHazeDepth(Decks ? AtmospherePlanet->GiantDeckInside(AltitudeKm) : 0.f,
				FMath::Sqrt(FMath::Max(AltitudeKm, 0.0) * (2.0 * AtmospherePlanet->GetRadiusCm() / 100000.0 + FMath::Max(AltitudeKm, 0.0))));
			// From high over the clouds in depth, where the cloud shadow map fades out (between 50 and 250 km up: its 400 km
			// round the camera and some 0.8 km a texel no longer cover what is seen, a cumulus's shadow a few pixels across),
			// their shadows on the ground by the sun's light function, which reads their density at every lit point.
			// (On from 3% of it, off again under 1%: a ship hovering at 50 km does not set the light's function on and off,
			// each time re-making the light, nor pay a pass for nothing.)
			const float LFWant = WorldClouds ? 1.f - CloudShadowFadeNow : 0.f;
			bCloudShadowLFOn = bCloudShadowLFOn ? LFWant > 0.01f : LFWant > 0.03f;
			ApplyCloudShadowLF(bCloudShadowLFOn ? AtmospherePlanet->GetCloudShadowLF(LFWant, CloudShadowStrength) : nullptr);
			if (CloudTraceSet < 0.f || FMath::Abs(WantTrace - CloudTraceSet) > 0.05f * CloudTraceSet)
			{
				CloudTraceSet = WantTrace;
				VolumetricCloud->SetTracingMaxDistance(WantTrace);
			}
			// The layer let down while the camera is in among a world's clouds, its top where it was
			// (APlanetBody::WorldCloudTraceKm).
			const float WantDrop = WorldClouds ? AtmospherePlanet->WorldCloudsDropKm(AltitudeKm, CloudDropSet > 0.f) : 0.f;
			if (WantDrop != CloudDropSet)
			{
				VolumetricCloud->SetLayerBottomAltitude(VolumetricCloud->LayerBottomAltitude + CloudDropSet - WantDrop);
				VolumetricCloud->SetLayerHeight(VolumetricCloud->LayerHeight + WantDrop - CloudDropSet);
				CloudDropSet = WantDrop;
			}
			ApplyCloudShadowSamples();
			// Our own clouds are lit as the shell is, at its height (WorldClouds.ush's SlonkSunGain): the sky's air and haze
			// as they are now, each a km at the sky's ground, their scale heights, and how far that ground lies under the sea.
			if (UMaterialInstanceDynamic* WC = Cast<UMaterialInstanceDynamic>(WorldClouds))
			{
				const FLinearColor AirExt = SkyAtmosphere->RayleighScattering * SkyAtmosphere->RayleighScatteringScale;
				const FLinearColor HazeExt = SkyAtmosphere->MieScattering * SkyAtmosphere->MieScatteringScale + SkyAtmosphere->MieAbsorption * SkyAtmosphere->MieAbsorptionScale;
				WC->SetVectorParameterValue(TEXT("AtmoRayleigh"), FLinearColor(AirExt.R, AirExt.G, AirExt.B, 0.f));
				WC->SetVectorParameterValue(TEXT("AtmoMie"), FLinearColor(HazeExt.R, HazeExt.G, HazeExt.B, 0.f));
				WC->SetVectorParameterValue(TEXT("AtmoHeights"), FLinearColor(SkyAtmosphere->RayleighExponentialDistribution, SkyAtmosphere->MieExponentialDistribution, RadiusKm * 0.0005f, 0.f));
			}
			// And brighter, as the shell is (the light's own scale for what it scatters in clouds; 1 for any other layer).
			const float WantLum = WorldClouds ? FMath::Max(CVarCloudsLightScale.GetValueOnGameThread(), 0.f) : 1.f;
			if (!FMath::IsNearlyEqual(WantLum, CloudLumScaleSet, 0.01f))
			{
				CloudLumScaleSet = WantLum;
				for (TActorIterator<ADirectionalLight> It(GetWorld()); It; ++It)
				{
					if (UDirectionalLightComponent* LightComp = Cast<UDirectionalLightComponent>(It->GetLightComponent()))
					{
						LightComp->CloudScatteredLuminanceScale = FLinearColor(WantLum, WantLum, WantLum);
						LightComp->MarkRenderStateDirty();
					}
				}
			}
			// From orbit the layer is a texture on a disc, not a sky overhead: fewer samples per ray do, and the
			// cost from low orbit (a third again on top of the frame at 300 km) comes back down.
			// 0.6 inside the atmosphere (more under and among a world's own clouds, below), 0.3 from 300 km up: measured at 300 km the layer went from 10 ms to under 1 at
			// 720p with no visible change, and from 900 km it is 3 ms either way.
			const float High = FMath::Clamp((float)((BestRadii - 1.0) * RadiusKm / 300.0), 0.f, 1.f);
			// (Inside a deck world's deck, where every ray takes them all, slonk.Clouds.DeckSamples: at 0.3 its 28 samples
			// a ray cost 0.4 ms over the old 0.2 at 1336x752 from 49 km up in a Venus's, and at 0.6 1 ms, for no ring or band
			// either way; the sky light's capture of the clouds, at the engine's 80 a ray, by the same share, or it cost
			// 1.6 ms a capture there over 0.25.)
			// (Fewer, but as many as keep each step to 0.8 optical depths of the thinnest of the deck, as the lower cloud's 28
			// over its 6.5 km do: some 40 over the upper cloud's 40 km from 64.5 km up; that no more than the 0.6. The
			// variable's own value as set, more or less.)
			const float DeckSamples = FMath::Max(FMath::Max(CVarCloudsDeckSamples.GetValueOnGameThread(), 0.05f), FMath::Min(DeckSteps / 96.f, 0.6f));
			// (Among a giant's decks, more the lower the sun over the camera: under a dome's lit top the light falls off
			// within a km or two toward a low sun, and a step of some 7 km a sample landed anywhere in it. The renderer keeps
			// each pixel's landing for frames on end (it traces a pixel every fourth frame, its jitter cycling every eighth),
			// so the noise stood still: a band of bright specks over the zones' domes with the sun 10 degrees up. As 1/sin of
			// the sun's height from 30 degrees, at most 2.5 times from some 11.5 degrees down, eased back out between 3 and 9
			// degrees under the horizon (switched there in a frame, a ship hovering at it set the layer's count to and fro);
			// and only among the decks, eased out over them as they are (from higher up it was not seen, nor measured): at 0.6
			// some 0.55 ms at 60 km, at 1.5 some 1.25.)
			float Near = 0.6f, AuthoredNear = 0.6f;
			if (WorldClouds)
			{
				const float TopKm = VolumetricCloud->LayerBottomAltitude + VolumetricCloud->LayerHeight;
				// (Not over a deck world's deck, whose top has no small clouds to miss, nor in the haze on it.)
				const float NoSmall = FMath::Max(FMath::SmoothStep(TopKm, TopKm + 20.f, (float)AltitudeKm), FMath::SmoothStep(0.8f, 1.f, S.CloudDeck));
				float Low = CVarCloudsLowSamples.GetValueOnGameThread();
				const float Among = AtmospherePlanet->WorldCloudsAmong(AltitudeKm);
				const float Fast = FastThroughClouds(ViewLoc);
				Low = FMath::Lerp(Low, FMath::Max(CVarCloudsAmongSamples.GetValueOnGameThread(), Low), Among);
				const float Authored = FMath::Max(FMath::Lerp(Low, FMath::Max(CVarCloudsFastSamples.GetValueOnGameThread(), Low), Fast), 0.05f);
				CloudBudget.Update(FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles(0)), FApp::GetDeltaTime(), CVarCloudTargetMs.GetValueOnGameThread());
				Near = FMath::Lerp(CloudBudget.ViewSamples(Authored, Among, Fast), 0.6f, NoSmall);
				AuthoredNear = FMath::Lerp(Authored, 0.6f, NoSmall);
			}
			if (Decks)
			{
				const FVector Up = (ViewLoc - AtmospherePlanet->GetActorLocation()).GetSafeNormal();
				const float SunUp = (float)FVector::DotProduct(Up, AtmospherePlanet->GetStarDirection());
				const float Twilight = FMath::SmoothStep(-0.15f, -0.05f, SunUp);
				const float LowSun = FMath::Lerp(1.f, FMath::Clamp(0.5f / FMath::Max(SunUp, 0.01f), 1.f, 2.5f), Twilight * AtmospherePlanet->GiantDeckInside(AltitudeKm));
				Near = FMath::Max(CVarGiantDeckSamples.GetValueOnGameThread(), 0.05f) * LowSun;
			}
			const float Samples = FMath::Lerp(FMath::Lerp(Near, 0.3f, High), DeckSamples, DeckInside);
			if (!FMath::IsNearlyEqual(Samples, CloudViewSamples, 0.02f))
			{
				CloudViewSamples = Samples;
				VolumetricCloud->SetViewSampleCountScale(Samples);
			}
			if (WorldClouds && SlonkPerf::IsRecording())
			{
				SlonkPerf::Sample(TEXT("Cloud.AuthoredScale"), FMath::Lerp(FMath::Lerp(AuthoredNear, 0.3f, High), DeckSamples, DeckInside));
				SlonkPerf::Sample(TEXT("Cloud.ViewScale"), CloudViewSamples);
			}
			const float CaptureSamples = FMath::Lerp(1.f, FMath::Min(DeckSamples / 0.6f, 1.f), DeckInside);
			if (!FMath::IsNearlyEqual(CaptureSamples, CloudCaptureSamples, 0.02f))
			{
				CloudCaptureSamples = CaptureSamples;
				VolumetricCloud->SetReflectionViewSampleCountScale(CaptureSamples);
			}
		}
		if (bVolumetric && (CloudStyledPlanet.Get() != AtmospherePlanet || CloudStyledOurs.Get() != Ours))
		{
			CloudStyledOurs = Ours;
			// The layer from the style: where it sits, how thick, how dense, how continuous, what colour. The
			// engine's simple cloud material reads a coverage bias (its default -0.2 is a scattered sky) and a
			// density per metre (0.008 is a cumulus), and a deck pushes the bias up so the gaps close.
			CloudStyledPlanet = AtmospherePlanet;
			CloudDropSet = 0.f;
			ApplyCloudShadowSamples();
			// The layer's altitude is measured from the Sky Atmosphere's ground, which sits 0.05% of the radius under
			// the surface (see SetBottomRadius above): without the offset every layer was 3 km low, with its bottom
			// under the sea, where the ocean surface cut the ray march into dark arcs from orbit.
			VolumetricCloud->SetLayerBottomAltitude(S.CloudBaseKm + RadiusKm * 0.0005f);
			VolumetricCloud->SetLayerHeight(S.CloudThicknessKm);
			if (Decks)
			{
				// A giant's decks: from its water clouds' bases at 7 bar to its storms' anvils at 0.3.
				float BottomKm = 0.f, TopKm = 0.f;
				AtmospherePlanet->GiantDeckSpanKm(BottomKm, TopKm);
				VolumetricCloud->SetLayerBottomAltitude(BottomKm + RadiusKm * 0.0005f);
				VolumetricCloud->SetLayerHeight(TopKm - BottomKm);
			}
			else if (WorldClouds)
			{
				// Our own clouds: from the style's cloud base up past its clouds' tops to the storms' and the cirrus.
				float BottomKm = 0.f, TopKm = 0.f;
				AtmospherePlanet->WorldCloudSpanKm(BottomKm, TopKm);
				VolumetricCloud->SetLayerBottomAltitude(BottomKm + RadiusKm * 0.0005f);
				VolumetricCloud->SetLayerHeight(TopKm - BottomKm);
			}
			// Their shadows marched toward the sun from each sample (M_GiantDecks), far enough to cross a deck above with
			// the sun low; the engine's clouds as before.
			VolumetricCloud->SetShadowTracingDistance(Decks ? 40.f : 15.f);
			// Rays may start as far off as the hand-over band's outer edge plus the way round to the limb, and run
			// a long way inside the layer at grazing angles from up there.
			// (A giant's decks out to where their deck map reaches, most of the way to the horizon from 5000 km up, so they
			// fade out before the rays stop.)
			// (Our own clouds alike, out to where their cloud map reaches.)
			VolumetricCloud->SetTracingStartMaxDistance(Ours ? 26000.f : (VolumetricCloudRangeKm + VolumetricCloudFadeKm) * 3.f);
			if (CloudMID)
			{
				// The engine material's shape noises are sized for Earth cumulus; a giant's cells are ten times the size.
				const float K = AtmospherePlanet->IsGiant() ? 0.1f : 1.f;
				CloudMID->SetVectorParameterValue(TEXT("Noise1_Coordinates"), FLinearColor(4.167f * K, 4.444f * K, 9.091f * K, 7.f));
				CloudMID->SetVectorParameterValue(TEXT("Noise2_Coordinates"), FLinearColor(60.f * K, 60.f * K, 75.f * K, -6.f));
				CloudMID->SetVectorParameterValue(TEXT("Noise3_Coordinates"), FLinearColor(30.f * K, 40.f * K, 25.f * K, 8.f));
				CloudMID->SetScalarParameterValue(TEXT("DeepTint"), 0.75f);
			}
			if (CloudMID)
			{
				CloudMID->SetScalarParameterValue(TEXT("Coverage"), S.CloudCoverage);
				CloudMID->SetScalarParameterValue(TEXT("CloudDeck"), S.CloudDeck);
				CloudMID->SetVectorParameterValue(TEXT("Cloud_AlbedoColor"), FLinearColor(S.CloudColor.R, S.CloudColor.G, S.CloudColor.B, 0.5f));
				// (The engine material's own storm clouds read the weather map's alpha as their mask, but switched on
				// (StormClouds 1) they empty the layer laid out by the map: seen 300 km over a tropical cyclone, no cloud
				// at all. They stay off; the storms are drawn on the cloud shell.)
			}
		}
	}
}

void ASlonkGameMode::ApplySkyLightIntensity(float Intensity)
{
	for (TActorIterator<ASkyLight> It(GetWorld()); It; ++It)
	{
		if (USkyLightComponent* Sky = It->GetLightComponent())
		{
			if (!FMath::IsNearlyEqual(Sky->Intensity, Intensity, 1e-3f))
			{
				Sky->SetIntensity(Intensity);
			}
		}
	}
}

void ASlonkGameMode::ApplySkyLightColor(const FLinearColor& Color)
{
	const FColor Want = Color.ToFColor(true);
	for (TActorIterator<ASkyLight> It(GetWorld()); It; ++It)
	{
		if (USkyLightComponent* Sky = It->GetLightComponent())
		{
			if (Sky->LightColor != Want) { Sky->SetLightColor(Color); }
		}
	}
}

// The count's own value while a deck holds it (negative while none does): the process's, as the variable is, so a play
// session ended in a deck and the next begun in one do not take the held value for its own.
static float GDeckSightSavedKm = -1.f;

float ASlonkGameMode::FastThroughClouds(const FVector& ViewLoc)
{
	// (In the world's own axes: the scene is shifted onto the ship as she goes, and a world turns with its clouds and a ship
	// hovering over it, at its equator some 460 m a second.)
	const FVector Now = AtmospherePlanet->GetActorTransform().InverseTransformPositionNoScale(ViewLoc);
	const float Dt = GetWorld()->GetDeltaSeconds();
	if (Dt > KINDA_SMALL_NUMBER)
	{
		const float MetresPerSec = CloudViewOf.Get() == AtmospherePlanet ? (float)(FVector::Dist(Now, CloudViewAt) / 100.0) / Dt : 0.f;
		// (Over half a second or so, so a step of the camera's is not a flight.)
		CloudViewFast = FMath::FInterpTo(CloudViewFast, FMath::SmoothStep(150.f, 800.f, MetresPerSec), Dt, 3.f);
		CloudViewAt = Now;
		CloudViewOf = AtmospherePlanet;
	}
	// (By eighths, so a speed that wavers does not set the layer's count every frame.)
	return FMath::RoundToFloat(8.f * CloudViewFast) / 8.f;
}

void ASlonkGameMode::ApplyDeckSightCount(float Inside)
{
	static IConsoleVariable* Count = IConsoleManager::Get().FindConsoleVariable(TEXT("r.VolumetricCloud.DistanceToSampleMaxCount"));
	if (!Count) { return; }
	// (Set from the console, or anything else that outranks the game's code, it is left as set.)
	if ((uint32)(Count->GetFlags() & ECVF_SetByMask) > (uint32)ECVF_SetByCode) { GDeckSightSavedKm = -1.f; return; }
	// (At the priority it has, so it is not raised over what the scalability settings or a device profile may set later.)
	if (Inside <= 0.001f)
	{
		// Out of the deck: as it was.
		if (GDeckSightSavedKm >= 0.f) { Count->SetWithCurrentPriority(GDeckSightSavedKm); GDeckSightSavedKm = -1.f; }
		return;
	}
	if (GDeckSightSavedKm < 0.f) { GDeckSightSavedKm = Count->GetFloat(); }
	// (The renderer takes it in km and holds it to a centimetre at least: 0.05 km gives every ray from 50 m long its whole
	// count, and nothing in a deck is seen along a shorter one.)
	const float Want = FMath::Lerp(GDeckSightSavedKm, 0.05f, FMath::Clamp(Inside, 0.f, 1.f));
	if (!FMath::IsNearlyEqual(Count->GetFloat(), Want, 0.01f * FMath::Max(Want, 0.05f))) { Count->SetWithCurrentPriority(Want); }
}

// The way's own value while the view from high up holds it (negative while none does): the process's, as
// GDeckSightSavedKm's.
static int32 GCloudUpsamplingSaved = -1;

void ASlonkGameMode::ApplyCloudShadowSamples()
{
	// (The cloud shadow map spreads its samples over the whole layer, the empty air under the clouds with it while the layer is
	// let down: as many more then, so they stand as close in the clouds as before; and twice that. A ray that meets no cloud is
	// kept as one met at the layer's bottom, and blurred with those beside it: the layer let down, the few that slip between
	// two samples drew the shadow's top down past a ship in among the clouds, and she was lit, by up to 38 levels of 255, with
	// one right over her. At twice as many she is as she was, within 4.)
	const float Height = VolumetricCloud ? VolumetricCloud->LayerHeight : 0.f;
	const float Want = CloudShadowSamples * (CloudDropSet > 0.f && Height > CloudDropSet ? 2.f * Height / (Height - CloudDropSet) : 1.f);
	for (TActorIterator<ADirectionalLight> It(GetWorld()); It; ++It)
	{
		UDirectionalLightComponent* LightComp = Cast<UDirectionalLightComponent>(It->GetLightComponent());
		if (LightComp && LightComp->bCastCloudShadows && !FMath::IsNearlyEqual(LightComp->CloudShadowRaySampleCountScale, Want, 0.005f))
		{
			LightComp->CloudShadowRaySampleCountScale = Want;
			LightComp->MarkRenderStateDirty();
		}
	}
}

void ASlonkGameMode::ApplyCloudUpsampling(double HeightKm)
{
	static IConsoleVariable* Way = IConsoleManager::Get().FindConsoleVariable(TEXT("r.VolumetricRenderTarget.UpsamplingMode"));
	if (!Way) { return; }
	// (Set from the console, or anything else that outranks the game's code, it is left as set.)
	if ((uint32)(Way->GetFlags() & ECVF_SetByMask) > (uint32)ECVF_SetByCode) { GCloudUpsamplingSaved = -1; return; }
	const bool bHeld = GCloudUpsamplingSaved >= 0;
	// (From 600 km up, and until under 500, so it does not go back and forth about one height.)
	const bool bHigh = HeightKm > (bHeld ? 500.0 : 600.0);
	if (bHigh && !bHeld)
	{
		GCloudUpsamplingSaved = FMath::Max(Way->GetInt(), 0);
		// (3: bilinear, jittered, keeping to the depth closest to the pixel's.)
		Way->SetWithCurrentPriority(3);
	}
	else if (bHigh && Way->GetInt() != 3)
	{
		// (Set by the settings meanwhile: that is what to go back to.)
		GCloudUpsamplingSaved = FMath::Max(Way->GetInt(), 0);
		Way->SetWithCurrentPriority(3);
	}
	else if (!bHigh && bHeld)
	{
		Way->SetWithCurrentPriority(GCloudUpsamplingSaved);
		GCloudUpsamplingSaved = -1;
	}
}

// The depth's own value while a giant's decks hold it (negative while none does): the process's, as the variable is, as
// GDeckSightSavedKm's.
static float GHazeDepthSavedKm = -1.f;

void ASlonkGameMode::ApplyGiantHazeDepth(float Inside, double HorizonKm)
{
	// Among a giant's decks the face shows past where the decks are drawn (400 km), out to its horizon some thousands of
	// km off; the air's haze over it is taken from the renderer's aerial perspective volume, only 96 km deep (of the
	// distance scaled by the sky's 0.35), past which everything is hazed as at its far end: the face came out as a dark
	// band under the bright sky over the horizon, the decks bright beside it. So the volume reaches the horizon, its
	// distance scaled as the volume takes it; as it was elsewhere.
	static IConsoleVariable* Depth = IConsoleManager::Get().FindConsoleVariable(TEXT("r.SkyAtmosphere.AerialPerspectiveLUT.Depth"));
	if (!Depth) { return; }
	// (Set from the console, or anything else that outranks the game's code, it is left as set.)
	if ((uint32)(Depth->GetFlags() & ECVF_SetByMask) > (uint32)ECVF_SetByCode) { GHazeDepthSavedKm = -1.f; return; }
	if (Inside <= 0.001f || HorizonKm <= 0.0)
	{
		if (GHazeDepthSavedKm >= 0.f) { Depth->SetWithCurrentPriority(GHazeDepthSavedKm); GHazeDepthSavedKm = -1.f; }
		return;
	}
	if (GHazeDepthSavedKm < 0.f) { GHazeDepthSavedKm = Depth->GetFloat(); }
	// (A tenth over the horizon's distance as the volume takes it, never under the engine's own: from 60 km up on a large
	// giant its 16 slices are then some 70 km apart in the scaled distance, 200 of the real, the slight haze over the decks
	// about the camera taken between the first two.)
	const float Reach = FMath::Max(GHazeDepthSavedKm, (float)(HorizonKm * GAerialDistanceScale * 1.1));
	const float Want = FMath::Lerp(GHazeDepthSavedKm, Reach, FMath::Clamp(Inside, 0.f, 1.f));
	// (Set again only once it is a twentieth off, the tenth over covering the horizon's growth between: set at every 1%, a
	// glide down among the decks set it every km or so.)
	if (!FMath::IsNearlyEqual(Depth->GetFloat(), Want, 0.05f * FMath::Max(Want, 1.f))) { Depth->SetWithCurrentPriority(Want); }
}

void ASlonkGameMode::ApplyCloudShadowLF(UMaterialInterface* LightFunction)
{
	for (TActorIterator<ADirectionalLight> It(GetWorld()); It; ++It)
	{
		ULightComponent* LightComp = It->GetLightComponent();
		if (!LightComp || LightComp->LightFunctionMaterial == LightFunction) { continue; }
		// (Only a light with none, or with ours: one a level gave a function of its own keeps it.)
		const UMaterialInterface* Had = LightComp->LightFunctionMaterial;
		const UMaterial* HadBase = Had ? Had->GetMaterial() : nullptr;
		if (Had && !(HadBase && HadBase->GetFName() == FName(TEXT("M_LF_CloudShadow")))) { continue; }
		// (Whole wherever it is not drawn, and not faded with the distance from the camera: from orbit the ground is
		// hundreds of km off.)
		if (LightFunction)
		{
			LightComp->SetLightFunctionFadeDistance(1.0e12f);
			LightComp->SetLightFunctionDisabledBrightness(1.f);
		}
		LightComp->SetLightFunctionMaterial(LightFunction);
	}
}

void ASlonkGameMode::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ApplyDeckSightCount(0.f);
	ApplyCloudUpsampling(0.0);
	ApplyGiantHazeDepth(0.f, 0.f);
	Super::EndPlay(EndPlayReason);
}

void ASlonkGameMode::SetSkyCaptureActive(bool bActive)
{
	if (bSkyCaptureActive == bActive && bSkyCaptureInitialised)
	{
		return;
	}
	bSkyCaptureActive = bActive;
	bSkyCaptureInitialised = true;
	for (TActorIterator<ASkyLight> It(GetWorld()); It; ++It)
	{
		if (USkyLightComponent* Sky = It->GetLightComponent())
		{
			Sky->SetRealTimeCaptureEnabled(bActive);
			Sky->SetIntensity(bActive ? SkyLightIntensityNearPlanet : 0.f);
		}
	}
}

void ASlonkGameMode::RelightNow()
{
	StarSearchTimer = 0.f;
	UpdateStarLighting();
}

void ASlonkGameMode::UpdateStarLighting()
{
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	if (!Pawn)
	{
		return;
	}
	const FVector Here = Pawn->GetActorLocation();

	StarSearchTimer -= World->GetDeltaSeconds();
	if (!CachedStar.IsValid() || StarSearchTimer <= 0.f)
	{
		StarSearchTimer = 1.f;
		AActor* Best = nullptr;
		double BestDist = TNumericLimits<double>::Max();
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			if (It->ActorHasTag(APlanetBody::StarTag))
			{
				const double D = FVector::DistSquared(It->GetActorLocation(), Here);
				if (D < BestDist)
				{
					BestDist = D;
					Best = *It;
				}
			}
		}
		CachedStar = Best;
	}
	AActor* Star = CachedStar.Get();
	if (!Star)
	{
		return;
	}
	const FVector LightDir = (Here - Star->GetActorLocation()).GetSafeNormal();
	if (LightDir.IsNearlyZero())
	{
		return;
	}
	const AStarBody* StarBody = Cast<AStarBody>(Star);
	for (TActorIterator<ADirectionalLight> It(World); It; ++It)
	{
		// Rotating a directional light invalidates every cached / virtual shadow page, so only move it when
		// the direction has drifted by a visible amount (about 0.1 degrees).
		const FVector CurrentDir = It->GetActorForwardVector();
		if (FVector::DotProduct(CurrentDir, LightDir) < FMath::Cos(FMath::DegreesToRadians(0.1f)))
		{
			It->SetActorRotation(LightDir.Rotation());
		}
		if (UDirectionalLightComponent* LightComp = Cast<UDirectionalLightComponent>(It->GetLightComponent()))
		{
			// Casters beyond the dynamic shadow distance are culled; the level's 200 m is inside the chase camera's
			// distance to the hull. On foot the range shrinks so the cascades can resolve a person (see the header).
			const AStarshipPawn* Craft = Cast<AStarshipPawn>(Pawn);
			// Ground and wildlife watch share a surface camera while the ship stays possessed.
			const bool bSurfaceWatch = Craft && Craft->FaunaWatchCamera && PC->GetViewTarget() == Craft->FaunaWatchCamera.Get();
			const bool bGroundView = Pawn->IsA<APersonPawn>() || bSurfaceWatch;
			const bool bShuttle = Craft && Craft->IsShuttle();
			const float WantedDistance = bGroundView ? OnFootShadowDistanceCm : (bShuttle ? ShuttleShadowDistanceCm : SunShadowDistanceCm);
			const int32 WantedFar = bGroundView || bShuttle ? OnFootFarCascades : 0;
			if (!FMath::IsNearlyEqual(LightComp->DynamicShadowDistanceMovableLight, WantedDistance)
				|| LightComp->FarShadowCascadeCount != WantedFar || !FMath::IsNearlyEqual(LightComp->FarShadowDistance, SunShadowDistanceCm))
			{
				LightComp->DynamicShadowDistanceMovableLight = WantedDistance;
				LightComp->FarShadowCascadeCount = WantedFar;
				LightComp->FarShadowDistance = SunShadowDistanceCm;
				LightComp->MarkRenderStateDirty();
			}
		}
		if (StarBody)
		{
			if (UDirectionalLightComponent* LightComp = Cast<UDirectionalLightComponent>(It->GetLightComponent()))
			{
				// Warm/cool the sunlight with the star, keeping it bright.
				const FLinearColor Wanted = SunlightColorOf(StarBody);
				if (!LightComp->GetLightColor().Equals(Wanted, 0.002f))
				{
					LightComp->SetLightColor(Wanted);
				}
				if (BaseSunlightLux < 0.f) { BaseSunlightLux = LightComp->Intensity; }
				const float WantedLux = SunlightLuxAt(StarBody, Here);
				if (!FMath::IsNearlyEqual(LightComp->Intensity, WantedLux, FMath::Max(BaseSunlightLux * 0.002f, 0.001f)))
				{
					LightComp->SetIntensity(WantedLux);
				}
			}
		}
	}
}

FLinearColor ASlonkGameMode::SunlightColorOf(const AStarBody* Star)
{
	if (!Star) { return FLinearColor::White; }
	const FLinearColor C = Star->StarColor / FMath::Max(Star->StarColor.GetMax(), KINDA_SMALL_NUMBER);
	return FLinearColor(FMath::Lerp(1.f, C.R, 0.6f), FMath::Lerp(1.f, C.G, 0.6f), FMath::Lerp(1.f, C.B, 0.6f));
}

float ASlonkGameMode::SunlightLuxAt(const AStarBody* Star, const FVector& Here) const
{
	if (!Star || BaseSunlightLux < 0.f) { return -1.f; }
	// Brightness by distance: inverse square from the reference, floored for the outer system, black between the stars.
	const double DistAU = FVector::Dist(Here, Star->GetActorLocation()) / 1.495978707e13;
	const double Lum = FMath::Square((double)Star->RadiusKm / 696000.0);
	double Frac = Lum * FMath::Pow((double)SunlightReferenceAU / FMath::Max(DistAU, 1.0e-3), (double)SunlightFalloffExponent);
	const double FloorFade = 1.0 - FMath::Clamp((DistAU - SunlightFloorToAU) / FMath::Max(SunlightDarkAU - SunlightFloorToAU, 1.0), 0.0, 1.0);
	Frac = FMath::Clamp(FMath::Max(Frac, (double)SunlightFloorFraction * FloorFade), 0.0, 1.0);
	return BaseSunlightLux * (float)Frac;
}
