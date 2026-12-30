#include "SpaceTraffic.h"
#include "StarfleetProbe.h"
#include "AlienProbe.h"
#include "Fleet.h"
#include "Exploration.h"
#include "SpaceCulture.h"
#include "ImperialStations.h"
#include "Civilization.h"
#include "Engine/GameInstance.h"
#include "VesselDesign.h"
#include "StarSystem.h"
#include "StarBody.h"
#include "Nebula.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "PlanetBody.h"
#include "SpaceVessel.h"
#include "BorgCube.h"
#include "ContactWatch.h"
#include "Standing.h"
#include "SlonkLoadSubsystem.h"
#include "SlonkTiming.h"

namespace
{
	const TCHAR* ShipNames[] = { TEXT("Farragut"), TEXT("Lexington"), TEXT("Potemkin"), TEXT("Hood"), TEXT("Excalibur"), TEXT("Yorktown"), TEXT("Exeter"), TEXT("Constellation"), TEXT("Defiant"), TEXT("Intrepid"), TEXT("Kongo"), TEXT("Republic"), TEXT("Valiant"), TEXT("Endeavour"), TEXT("Saratoga"), TEXT("Reliant"), TEXT("Eagle"), TEXT("Essex"), TEXT("Hornet"), TEXT("Bozeman"), TEXT("Grissom"), TEXT("Stargazer"), TEXT("Ajax"), TEXT("Antares"), TEXT("Carolina"), TEXT("Hathaway"), TEXT("Lantree"), TEXT("Merrimac"), TEXT("Monitor"), TEXT("Sutherland"), TEXT("Tecumseh"), TEXT("Zhukov"), TEXT("Nautilus"), TEXT("Shenandoah"), TEXT("Trieste"), TEXT("Tsiolkovsky"), TEXT("Yamato"), TEXT("Brattain"), TEXT("Pegasus"), TEXT("Victory"), TEXT("Repulse"), TEXT("Drake"), TEXT("Odyssey"), TEXT("Kyushu"), TEXT("Melbourne"), TEXT("Rutledge"), TEXT("Gage"), TEXT("Bellerophon"), TEXT("Clement"), TEXT("Ahwahnee"), TEXT("Berlin"), TEXT("Thomas Paine"), TEXT("Fearless"), TEXT("Concord"), TEXT("Malinche"), TEXT("Prometheus"), TEXT("Venture"), TEXT("Akagi"), TEXT("Crockett"), TEXT("Firebrand"), TEXT("Magellan"), TEXT("Ulysses"), TEXT("Budapest"), TEXT("Cairo"), TEXT("Charleston"), TEXT("Denver"), TEXT("Hera"), TEXT("Horatio"), TEXT("Jenolan"), TEXT("Kearsarge"), TEXT("Lalo"), TEXT("Nobel"), TEXT("Okinawa"), TEXT("Renegade"), TEXT("Sarek"), TEXT("Tian An Men"), TEXT("Wellington"), TEXT("Zapata"), TEXT("Al-Batani"), TEXT("Honshu"), TEXT("Lakota"), TEXT("Leeds"), TEXT("Majestic"), TEXT("Nash"), TEXT("Orinoco"), TEXT("Sitak"), TEXT("Tecumseh II") };
	// Starbases orbit the home planets; the deep-space stations sit out beyond the planets, beside the nebulae.
	const TCHAR* StationNames[] = { TEXT("Starbase 11"), TEXT("Starbase 6"), TEXT("Starbase 47"), TEXT("Starbase 24"), TEXT("Starbase 12"), TEXT("Starbase 74"), TEXT("Starbase 375"), TEXT("Starbase 234") };
	const TCHAR* DeepSpaceNames[] = { TEXT("Deep Space Station K-7"), TEXT("Regula Station"), TEXT("Epsilon IX"), TEXT("Vanguard") };

	void ConfigurePatrol(AProceduralStarship& Ship, const FString& Name, FRandomStream& Rng)
	{
		// Retain the historical two draws so changes to a hull cannot move subsequent traffic.
		Rng.RandRange(1, 1 << 20);
		Rng.FRand();
		auto* Game = Ship.GetWorld()->GetGameInstance();
		const auto* Fleet = Game ? Game->GetSubsystem<UFleetSubsystem>() : nullptr;
		const auto Recipe = SlonkDesign::Patrol(Name, Fleet ? Fleet->Find(Name) : nullptr);
		Ship.VesselName = Name;
		Ship.Seed = Recipe.Seed;
		Ship.ShipClass = Recipe.Class;
		Ship.SizeCm = Recipe.LengthCm;
		Ship.CruiseWarpFactor = UFleetSubsystem::CruiseFactor(SlonkDesign::ClassName(Recipe.Class));
	}

	EStationStyle StyleForName(const FString& Name)
	{
		if (Name.Contains(TEXT("K-7"))) { return EStationStyle::K7; }
		if (Name.Contains(TEXT("Epsilon"))) { return EStationStyle::Relay; }
		if (Name.Contains(TEXT("Jupiter"))) { return EStationStyle::Campus; }
		if (Name.Contains(TEXT("Regula")) || Name == TEXT("Starbase 375")) { return EStationStyle::Regula; }
		if (Name == TEXT("Starbase 6") || Name == TEXT("Starbase 24")) { return EStationStyle::Ring; }
		return EStationStyle::Spacedock;
	}
}

ASpaceTraffic::ASpaceTraffic()
{
	PrimaryActorTick.bCanEverTick = true;
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Movable);
	SetRootComponent(Root);
}

void ASpaceTraffic::BeginPlay()
{
	Super::BeginPlay();
	VisitRng.GenerateNewSeed();
	Populate();
	USlonkLoadSubsystem::Enqueue(this, TEXT("Spawning traffic"), [this]() { SpawnStartShips(); }, 0.5f);
}

void ASpaceTraffic::Populate()
{
	UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld() || bPopulated)
	{
		return;
	}
	bPopulated = true;
	FSlonkScopeTimer Timer(TEXT("ASpaceTraffic::Populate"));
	FRandomStream Rng(Seed);
	// (In the worlds' own order, for each in turn takes the next starbase's name and the next draws of the stream.)
	TArray<TObjectPtr<APlanetBody>> Worlds;
	for (TActorIterator<APlanetBody> It(World); It; ++It) { Worlds.Add(*It); }
	AStarSystem::OrderLevelWorlds(Worlds);
	TArray<APlanetBody*> Planets;
	for (const TObjectPtr<APlanetBody>& W : Worlds) { Planets.Add(W); }
	PopulateWith(Planets, Rng, false);
}

void ASpaceTraffic::PopulatePlanets(const TArray<TObjectPtr<APlanetBody>>& Planets, int32 SeedValue)
{
	FRandomStream Rng(SeedValue);
	TArray<APlanetBody*> List;
	for (const TObjectPtr<APlanetBody>& P : Planets)
	{
		if (P) { List.Add(P); }
	}
	PopulateWith(List, Rng, true);
}

bool ASpaceTraffic::IsShipName(const FString& Name) { for (const TCHAR* N : ShipNames) { if (Name.Equals(N, ESearchCase::IgnoreCase)) { return true; } } return false; }

FString ASpaceTraffic::SpareShipName() const
{
	for (int32 i = UE_ARRAY_COUNT(ShipNames) - 1; i >= 0; --i)
	{
		const FString N = FString::Printf(TEXT("USS %s"), ShipNames[i]);
		if (!PassedNames.Contains(N) && !Spawned.ContainsByPredicate([&](const TObjectPtr<ASpaceVessel>& V) { return V && V->GetDisplayName() == N; })) { return N; }
	}
	return TEXT("USS Unnamed");
}

FString ASpaceTraffic::NextShipName()
{
	for (int32 Try = 0; Try < (int32)UE_ARRAY_COUNT(ShipNames); ++Try)
	{
		const FString N = FString::Printf(TEXT("USS %s"), ShipNames[ShipIndex++ % UE_ARRAY_COUNT(ShipNames)]);
		bool bUsed = PassedNames.Contains(N); for (const TObjectPtr<ASpaceVessel>& V : Spawned) { bUsed |= V && V->GetDisplayName() == N; }
		if (!bUsed) { return N; }
	}
	// The table is spent: the same names with a numeral, the first numeral no ship carries.
	const int32 K = ShipIndex++;
	const TCHAR* Base = ShipNames[K % UE_ARRAY_COUNT(ShipNames)];
	for (int32 Suffix = 2; ; ++Suffix)
	{
		const FString N = FString::Printf(TEXT("USS %s %d"), Base, Suffix);
		bool bUsed = PassedNames.Contains(N); for (const TObjectPtr<ASpaceVessel>& V : Spawned) { bUsed |= V && V->GetDisplayName() == N; }
		if (!bUsed) { return N; }
	}
}

void ASpaceTraffic::SpawnPatrolShip(FRandomStream& Rng, const FVector& Loc, const FVector& Home, double Patrol, const ASpaceStation* Orbital, int32 Index)
{
	UWorld* World = GetWorld();
	if (!World) { return; }
	// Deferred, so seed, size, colours and patrol data are in place when BeginPlay runs the one Rebuild.
	const FTransform Xf(FRotator(0.f, Rng.FRandRange(0.f, 360.f), 0.f), Loc);
	AProceduralStarship* Ship = World->SpawnActorDeferred<AProceduralStarship>(AProceduralStarship::StaticClass(), Xf, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Ship) { return; }
	if (Orbital)
	{
		// (The name she would have had is passed over, not left for the next: a ship's record goes by her name and says which station
		// is her home, and all after her would be found at another's.)
		PassedNames.Add(NextShipName());
		Ship->CivilizationSeed=Orbital->CivilizationSeed;
		Ship->ShipClass=SlonkYards::Patrol(Orbital->GetBuiltStyle(),Index,Orbital->Seed);
		Ship->bDeclares=false;   // (a people of its own owes nobody its ships' names)
		Ship->Seed=Rng.RandRange(1,1<<20);
		// Use the lengths from the individual hull studies for known patrols.
		const float VisitorLength=Rng.FRandRange(23500.f,48500.f);
		Ship->SizeCm=Ship->ShipClass==EStarshipClass::Visitor ? VisitorLength : SlonkDesign::WorkingLength(Ship->ShipClass);
		Ship->VesselName=FString::Printf(TEXT("%s Patrol %d"),*Orbital->VesselName,Index+1);
	}
	else { ConfigurePatrol(*Ship, NextShipName(), Rng); }
	const float Tint = Rng.FRandRange(0.55f, 0.72f);
	Ship->HullColor = FLinearColor(Tint, Tint * Rng.FRandRange(0.98f, 1.04f), Tint * Rng.FRandRange(1.0f, 1.1f));
	Ship->GlowColor = Rng.FRand() < 0.75f ? FLinearColor(0.35f, 0.6f, 1.0f) : FLinearColor(1.0f, 0.35f, 0.15f);
	Ship->HomeLocation = Home;
	Ship->PatrolRadiusCm = Patrol;
	Ship->CruiseSpeed = Rng.FRandRange(1.5e6, 3.5e6);
	Ship->FinishSpawning(Xf);
	Spawned.Add(Ship);
}

ASpaceVessel* ASpaceTraffic::SpawnNamedShip(const FString& Name, const FVector& Loc, bool bCivilian, bool bAlien, FName Group)
{
	UWorld* World = GetWorld();
	if (!World) { return nullptr; }
	FRandomStream Rng(GetTypeHash(Name));
	const FTransform Xf(FRotator(0.f, Rng.FRandRange(0.f, 360.f), 0.f), Loc);
	AProceduralStarship* Ship = World->SpawnActorDeferred<AProceduralStarship>(AProceduralStarship::StaticClass(), Xf, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Ship) { return nullptr; }
	Ship->Seed = Rng.RandRange(1, 1 << 20);
	Ship->ShipClass = bAlien ? EStarshipClass::Visitor : bCivilian ? EStarshipClass::Freighter : EStarshipClass::Excelsior;
	Ship->CruiseWarpFactor = UFleetSubsystem::CruiseFactor(SlonkDesign::ClassName(Ship->ShipClass));
	Ship->SizeCm = (bCivilian && !bAlien ? 24300.f : 46700.f) * Rng.FRandRange(.92f, 1.08f);
	Ship->VesselName = Name;
	if (bAlien)
	{
		// Keep the encounter scale while giving the visitor its own geometry.
		Ship->SizeCm *= 1.35f;
		auto* Game=World->GetGameInstance();
		const auto* Exploration=Game?Game->GetSubsystem<UExplorationSubsystem>():nullptr;
		const auto* Local=Exploration && !Group.IsNone()?Exploration->SpacefarersHere(Group.ToString()):nullptr;
		Ship->CivilizationSeed=SlonkCulture::ContactKey(Group.IsNone()?FName(*Name):Group,Local);
		Ship->HullColor = FLinearColor(0.39f, 0.29f, 0.50f); Ship->GlowColor = FLinearColor(0.20f, 0.65f, 0.96f);
		Ship->WarmGlowColor = FLinearColor(0.88f, 0.34f, 0.71f);
		Ship->HullAccentColors = { FLinearColor(0.69f, 0.45f, 0.26f), FLinearColor(0.53f, 0.62f, 0.72f) };
		Ship->HullMetallic = 0.32f; Ship->HullRoughness = 0.42f;
	}
	else if (bCivilian)
	{
		Ship->HullColor = FLinearColor(.54f, .49f, .41f);
		Ship->HullAccentColors = { FLinearColor(.18f, .21f, .23f), FLinearColor(.64f, .24f, .08f) };
		Ship->GlowColor = FLinearColor(.28f, .72f, 1.f);
	}
	else { Ship->HullColor = FLinearColor(0.3f, 0.32f, 0.38f); Ship->GlowColor = FLinearColor(0.4f, 1.0f, 0.6f); }
	Ship->HomeLocation = Loc;
	Ship->PatrolRadiusCm = 0.0;
	Ship->CruiseSpeed = 0.0;
	Ship->bCanWarp = false;
	Ship->bStays = true;
	Ship->FinishSpawning(Xf);
	Spawned.Add(Ship);
	return Ship;
}

ASpaceStation* ASpaceTraffic::SpawnStationAt(const FString& Name, const FString& StyleName, const FVector& Loc, FRandomStream& Rng)
{
	const int32 StationSeed = Rng.RandRange(1, 1 << 20);
	// Preserve the patrol stream and stable navigation names. In remote
	// systems each world gets its own layout instead of replaying Sol.
	EStationStyle Family = StyleForName(StyleName);
	if (Name != StyleName)
	{
		FRandomStream Design(StationSeed);
		Family = SlonkDesign::ResolveStation(EStationStyle::Auto, Design);
	}
	return SpawnStation(Name, Family, Loc, ShipsPerStation, StationSeed);
}

ASpaceStation* ASpaceTraffic::SpawnStation(const FString& Name, EStationStyle Style, const FVector& Loc, int32 Ships, int32 SeedValue, TOptional<int32> YardSeed)
{
	UWorld* World = GetWorld();
	if (!World) { return nullptr; }
	FRandomStream Rng(SeedValue);
	const FTransform StationXf(FRotator(Rng.FRandRange(-15.f, 15.f), Rng.FRandRange(0.f, 360.f), 0.f), Loc);
	ASpaceStation* Station = World->SpawnActorDeferred<ASpaceStation>(ASpaceStation::StaticClass(), StationXf, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Station) { return nullptr; }
	Station->Seed = SlonkYards::IsYard(Style) ? YardSeed.Get(SeedValue) : Rng.RandRange(1, 1 << 20);
	Station->VesselName = Name;
	Station->Style = Style;
	if (Style==EStationStyle::NativeOrbital) { Station->CivilizationSeed=SeedValue?SeedValue:1; }
	// Spacedock-type bases are the giants; the others are a kilometre or two across.
	Station->SizeCm = Station->Style == EStationStyle::Spacedock ? Rng.FRandRange(450000.f, 650000.f) : Rng.FRandRange(150000.f, 300000.f);
	Station->FinishSpawning(StationXf);
	Spawned.Add(Station);
	const int32 PatrolSeed=Rng.RandRange(1,1<<20);
	if (Style==EStationStyle::NativeOrbital || SlonkYards::IsYard(Style))
	{
		FRandomStream Local(PatrolSeed);
		for (int32 I=0; I<Ships; ++I)
		{
			const FVector At=Loc+Local.GetUnitVector()*Station->SizeCm*Local.FRandRange(3.f,8.f);
			SpawnPatrolShip(Local,At,Loc,Station->SizeCm*10.,Station,I);
		}
	}
	else { SpawnPatrols(Loc,Station->SizeCm,Ships,PatrolSeed); }
	return Station;
}

void ASpaceTraffic::SpawnPatrols(const FVector& Loc, double SizeCm, int32 Ships, int32 SeedValue)
{
	FRandomStream Rng(SeedValue);
	for (int32 i = 0; i < Ships; ++i)
	{
		SpawnPatrolShip(Rng, Loc + Rng.GetUnitVector() * SizeCm * Rng.FRandRange(3.f, 8.f), Loc, SizeCm * 10.0);
	}
}

void ASpaceTraffic::PopulateWith(const TArray<APlanetBody*>& Planets, FRandomStream& Rng, bool bNameStationsByPlanet)
{
	UWorld* World = GetWorld();
	if (!World) { return; }
	for (APlanetBody* Planet : Planets)
	{
		if (!Planet || Planet->IsMoon())
		{
			continue;
		}
		const double R = Planet->GetRadiusCm();
		const float A = Rng.FRandRange(0.f, 2.f * PI);
		const FVector Loc = Planet->GetActorLocation() + FVector(FMath::Cos(A), FMath::Sin(A), 0.f) * R * StationOrbitRadii;
		// Generated systems name their stations after the planet ("Sirius III Station"): the stock starbase names
		// are the home system's, and a nav target by name must be unique across systems.
		const FString Stock = StationNames[StationIndex++ % UE_ARRAY_COUNT(StationNames)];
		const FString Name = bNameStationsByPlanet ? Planet->GetDisplayName() + TEXT(" Station") : Stock;
		if (!bNameStationsByPlanet && Planet->GetDisplayName().Equals(TEXT("Jupiter"), ESearchCase::IgnoreCase))
		{
			SpawnStation(Name, EStationStyle::Campus, Loc, ShipsPerStation, Rng.RandRange(1, 1 << 20));
		}
		else if (bNameStationsByPlanet)
		{
			const int32 SystemDraw=Rng.RandRange(1,1<<20);
			const int32 Key=SlonkCulture::WorldKey(Planet->GetPeople(),SystemDraw);
			FRandomStream Design(SystemDraw);
			auto Family=Key?EStationStyle::NativeOrbital:SlonkDesign::ResolveStation(EStationStyle::Auto,Design);
			if (Key) { Family=SlonkYards::ForSpecies(Planet->GetPeople().Species,SystemDraw); }
			// Vary the dedicated yard mesh per system while keeping the original
			// culture key for native orbitals, sizes, orientations and patrols.
			SpawnStation(Name,Family,Loc,ShipsPerStation,Key?Key:SystemDraw,SystemDraw);
		}
		else { SpawnStationAt(Name, Stock, Loc, Rng); }
		UE_LOG(LogTemp, Log, TEXT("%s stands off a world of %.0f km, %.1f of its radii out at %.0f degrees"), *Name, Planet->RadiusKm, StationOrbitRadii, FMath::RadiansToDegrees(A));
	}
}

void ASpaceTraffic::SpawnDeepSpaceStations()
{
	UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld() || bDeepSpaceSpawned) { return; }
	bDeepSpaceSpawned = true;
	FRandomStream Rng(Seed * 7 + 3);
	// The home star is the sun nearest this spawner.
	FVector Star = FVector::ZeroVector;
	double BestD = TNumericLimits<double>::Max();
	for (TActorIterator<AStarBody> It(World); It; ++It)
	{
		const double D = FVector::DistSquared(It->GetActorLocation(), GetActorLocation());
		if (D < BestD) { BestD = D; Star = It->GetActorLocation(); }
	}
	// This system's nebulae that lie far enough out, nearest first; other systems' are light-years away.
	const double MinR = MinDeepSpaceAu * AStarSystem::AuCm;
	TArray<ANebula*> Nebs;
	for (TActorIterator<ANebula> It(World); It; ++It)
	{
		const double D = FVector::Dist(It->GetActorLocation(), Star);
		if (D >= MinR && D < 500.0 * AStarSystem::AuCm) { Nebs.Add(*It); }
	}
	Nebs.Sort([&](const ANebula& A, const ANebula& B) { return FVector::DistSquared(A.GetActorLocation(), Star) < FVector::DistSquared(B.GetActorLocation(), Star); });
	const int32 N = UE_ARRAY_COUNT(DeepSpaceNames);
	for (int32 i = 0; i < N; ++i)
	{
		FVector Loc;
		if (i < Nebs.Num())
		{
			// Just outside the cloud on its far side from the star, so the glow is the backdrop from the inner system.
			const ANebula* Neb = Nebs[i];
			const FVector Away = (Neb->GetActorLocation() - Star).GetSafeNormal();
			const FVector Side = FVector::CrossProduct(Away, FVector::UpVector).GetSafeNormal();
			Loc = Neb->GetActorLocation() + Away * (Neb->GetRadiusCm() * 1.6) + Side * (Neb->GetRadiusCm() * Rng.FRandRange(-0.5f, 0.5f));
		}
		else
		{
			// On its own, spread about the star between eight and twelve AU, a little off the plane.
			const double Ang = 2.0 * PI * i / N + Rng.FRandRange(-0.4f, 0.4f);
			const double R = AStarSystem::AuCm * Rng.FRandRange(8.f, 12.f);
			Loc = Star + FVector(FMath::Cos(Ang) * R, FMath::Sin(Ang) * R, AStarSystem::AuCm * Rng.FRandRange(-0.3f, 0.3f));
		}
		if (ASpaceStation* S = SpawnStationAt(DeepSpaceNames[i], DeepSpaceNames[i], Loc, Rng))
		{
			UE_LOG(LogTemp, Log, TEXT("Deep-space station %s at %.1f AU%s"), *S->VesselName, FVector::Dist(Loc, Star) / AStarSystem::AuCm, i < Nebs.Num() ? *(TEXT(" beside ") + Nebs[i]->GetDisplayName()) : TEXT(""));
		}
	}
}

void ASpaceTraffic::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	TickVisitors(DeltaTime);
}

void ASpaceTraffic::SpawnStartShips()
{
	if (bStartShips)
	{
		return;
	}
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	const APawn* Player = PC ? PC->GetPawn() : nullptr;
	if (!Player)
	{
		// The pawn is possessed a frame or two after BeginPlay; try again next frame.
		USlonkLoadSubsystem::Enqueue(this, TEXT("Spawning traffic"), [this]() { SpawnStartShips(); }, 0.01f);
		return;
	}
	bStartShips = true;
	FRandomStream Rng(Seed * 7 + 3);
	const FVector Base = Player->GetActorLocation();
	// Optional art review encounter. Isolate its seed from normal starting traffic.
	int32 ProbeSeed=97;
	if (FParse::Value(FCommandLine::Get(),TEXT("SlonkProbeSeed="),ProbeSeed))
	{
		const EProbeMission Types[]={EProbeMission::Reconnaissance,EProbeMission::PlanetarySurvey,EProbeMission::LongRangeScience};
		for(int I=0;I<3;++I)
		{
			const FVector At=Base+Player->GetActorForwardVector()*36000.+Player->GetActorRightVector()*((I-1)*950.);
			const FTransform Pose((-Player->GetActorForwardVector()).Rotation(),At);
			if (auto* Probe=AStarfleetProbe::SpawnProbe(World,Pose,Types[I],ProbeSeed))
			{
				Spawned.Add(Probe);
				if (Types[I]==EProbeMission::PlanetarySurvey)
				{
					Probe->SetArrayPhase(0.f);
					Probe->DeployArrays(true);
				}
			}
		}
	}
	int32 AlienSeed=0;
	if (FParse::Value(FCommandLine::Get(),TEXT("SlonkAlienProbeSeed="),AlienSeed))
	{
		const EAlienProbeType Types[]={EAlienProbeType::KlingonScout,EAlienProbeType::KlingonSentry,
			EAlienProbeType::RomulanGlider,EAlienProbeType::RomulanWatcher,
			EAlienProbeType::OrionTalon,EAlienProbeType::OrionProspector,EAlienProbeType::AndorianLance,EAlienProbeType::AndorianArc,
			EAlienProbeType::VulcanMeridian,EAlienProbeType::VulcanObservatory,EAlienProbeType::TellariteInspector,EAlienProbeType::TellariteCorer};
		const int32 First=FParse::Param(FCommandLine::Get(),TEXT("SlonkVulcanTellariteProbes"))?8:
			FParse::Param(FCommandLine::Get(),TEXT("SlonkOrionAndorianProbes"))?4:0;
		for(int I=0;I<4;++I)
		{
			const FVector At=Base+Player->GetActorForwardVector()*39000.+Player->GetActorRightVector()*((I-1.5)*1050.);
			const FTransform Pose((-Player->GetActorForwardVector()).Rotation(),At);
			if(auto* Probe=AAlienProbe::SpawnProbe(World,Pose,Types[First+I],AlienSeed))
			{
				Probe->DeploySensors(true);
				if(Probe->Design==EAlienProbeType::OrionTalon) { Probe->OpenSalvageJaws(true); }
				Spawned.Add(Probe);
			}
		}
	}
	FString YardSpecies;
	if (FParse::Value(FCommandLine::Get(),TEXT("SlonkYard="),YardSpecies))
	{
		int32 YardSeed=67;
		FParse::Value(FCommandLine::Get(),TEXT("SlonkYardSeed="),YardSeed);
		const EStationStyle Style=SlonkYards::ForSpecies(YardSpecies,YardSeed);
		if (SlonkYards::IsYard(Style))
		{
			const TCHAR* Label=SlonkYards::YardName(Style);
			const int32 PreviewShips=Style==EStationStyle::RomulanAerie?3:2;
			SpawnStation(Label,Style,Base+Player->GetActorForwardVector()*650000.,PreviewShips,YardSeed);
		}
	}

	for (int32 i = 0; i < ShipsNearStart; ++i)
	{
		const FVector Loc = Base + Rng.GetUnitVector() * StartSpreadCm * Rng.FRandRange(0.3f, 1.f);
		const FTransform Xf(FRotator(0.f, Rng.FRandRange(0.f, 360.f), 0.f), Loc);
		AProceduralStarship* Ship = World->SpawnActorDeferred<AProceduralStarship>(AProceduralStarship::StaticClass(), Xf, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (!Ship) { continue; }
		ConfigurePatrol(*Ship, NextShipName(), Rng);
		Ship->GlowColor = FLinearColor(0.35f, 0.6f, 1.0f);
		Ship->HomeLocation = Base;
		Ship->PatrolRadiusCm = StartSpreadCm * 1.5;
		Ship->FinishSpawning(Xf);
		Spawned.Add(Ship);
	}
	if (BorgDistanceCm > 0.f)
	{
		const float A = Rng.FRandRange(0.f, 2.f * PI);
		const FVector Loc = Base + FVector(FMath::Cos(A), FMath::Sin(A), 0.05f) * BorgDistanceCm;
		SpawnBorg(Loc, Rng);
	}
}

AProceduralStarship* ASpaceTraffic::SpawnShip(EStarshipClass Class, const FVector& Loc, FRandomStream& Rng, const FShipMemory* As)
{
	UWorld* World = GetWorld();
	const FTransform Xf(FRotator(0.f, Rng.FRandRange(0.f, 360.f), 0.f), Loc);
	AProceduralStarship* Ship = World ? World->SpawnActorDeferred<AProceduralStarship>(AProceduralStarship::StaticClass(), Xf, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn) : nullptr;
	if (!Ship) { return nullptr; }
	Ship->ShipClass = Class;
	Ship->bDeclares = Class != EStarshipClass::Visitor;   // (and others by their class)
	Ship->Seed = Rng.RandRange(1, 1 << 20);
	Ship->SizeCm = SlonkDesign::WorkingLength(Class);
	if (SlonkDesign::IsFleetClass(Class)) { Ship->VesselName = SpareShipName(); }
	else if (As) { Ship->Seed = As->Seed; Ship->VesselName = As->Name; }
	else
	{
		// (Not the name of one that is about, nor of one that knows us: she would be taken for her.)
		const UStandingSubsystem* Standing = UStandingSubsystem::Get(this);
		auto Taken = [&](const FString& N) { return (Standing && Standing->Remembers(N)) || Spawned.ContainsByPredicate([&](const TObjectPtr<ASpaceVessel>& V) { return IsValid(V) && V->GetDisplayName() == N; }); };
		Ship->VesselName = SlonkPowers::ShipName(Class, Ship->Seed);
		for (int32 Try = 0; Try < 60 && !Ship->VesselName.IsEmpty() && Taken(Ship->VesselName); ++Try) { Ship->Seed = Rng.RandRange(1, 1 << 20); Ship->VesselName = SlonkPowers::ShipName(Class, Ship->Seed); }
		// (All of them taken, she goes by a number.)
		if (Taken(Ship->VesselName)) { Ship->VesselName.Reset(); }
	}
	if (Ship->VesselName.IsEmpty()) { const FString Kind = SlonkWatch::KindOf(Class); Ship->VesselName = FString::Printf(TEXT("%s%s %d"), *Kind.Left(1).ToUpper(), *Kind.Mid(1), Rng.RandRange(10, 99)); }
	Ship->HomeLocation = Loc;
	Ship->CruiseSpeed = 0.0;
	Ship->bCanWarp = false;
	Ship->FinishSpawning(Xf);
	Spawned.Add(Ship);
	return Ship;
}

ABorgCube* ASpaceTraffic::SpawnBorg(const FVector& Loc, FRandomStream& Rng)
{
	UWorld* World = GetWorld();
	const FTransform CubeXf(FRotator(0.f, Rng.FRandRange(0.f, 360.f), 0.f), Loc);
	ABorgCube* Cube = World ? World->SpawnActorDeferred<ABorgCube>(ABorgCube::StaticClass(), CubeXf, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn) : nullptr;
	if (!Cube) { return nullptr; }
	Cube->Seed = Rng.RandRange(1, 1 << 20);
	Cube->FinishSpawning(CubeXf);
	Spawned.Add(Cube);
	return Cube;
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkVesselPatrols, "Slonk.Vessel.StockRegistry",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FSlonkVesselPatrols::RunTest(const FString&)
{
	TMap<EStarshipClass,int32> Counts;
	TSet<int32> Keys;
	for (const TCHAR* Name : ShipNames)
	{
		const auto Recipe = SlonkDesign::Patrol(FString::Printf(TEXT("USS %s"), Name), nullptr);
		++Counts.FindOrAdd(Recipe.Class);
		Keys.Add(Recipe.Seed);
	}
	TestEqual(TEXT("Distinct registry seeds"), Keys.Num(), int32(UE_ARRAY_COUNT(ShipNames)));
	for (const auto Class : { EStarshipClass::Constitution, EStarshipClass::Miranda, EStarshipClass::Excelsior })
	{
		const int32 Count = Counts.FindRef(Class);
		UE_LOG(LogTemp, Display, TEXT("Patrol designs %s %d"), SlonkDesign::ClassName(Class), Count);
		TestTrue(TEXT("Each class has at least one tenth of the fresh registry"), 10*Count >= int32(UE_ARRAY_COUNT(ShipNames)));
	}
	return true;
}
#endif
