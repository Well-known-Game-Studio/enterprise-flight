// Slonk - one ship's campaign for the tests: her crew, missions, fleet and chart in a small galaxy of six stars, headless and off
// the disk.

#pragma once

#include "../CrewRoster.h"
#include "../Missions.h"
#include "../Fleet.h"
#include "../Exploration.h"
#include "../Frontier.h"
#include "../PlanetBody.h"
#include "../StarSystem.h"
#include "../SpaceTraffic.h"
#include "../SpaceVessel.h"
#include "../StarshipPawn.h"
#include "../ShipSystemsComponent.h"
#include "../WarpDriveComponent.h"
#include "Engine/DamageEvents.h"
#include "EngineUtils.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace SlonkCampaign
{
	/** A game instance is told its world by the engine alone. */
	struct FWired : UGameInstance { static FWorldContext*& Of(UGameInstance& G) { return G.*(&FWired::WorldContext); } };

	/** One ship's campaign: her crew, missions, fleet, chart and settlements, and where she is. */
	struct FVoyage
	{
		UWorld* World = nullptr;
		UGameInstance* Outer = nullptr;
		UCrewRosterSubsystem* Roster = nullptr;
		UMissionSubsystem* Missions = nullptr;
		UFleetSubsystem* Fleet = nullptr;
		UExplorationSubsystem* Chart = nullptr;
		UFrontierSubsystem* Frontier = nullptr;
		FMissionShipState Ship;
		FRandomStream Rs;
		explicit FVoyage(int32 Seed) : Rs(Seed * 7919 + 1)
		{
			Outer = NewObject<UGameInstance>(GetTransientPackage()); Outer->AddToRoot();
			// Six charted stars some light-years apart with four worlds each, one of them lived on, and two starbases.
			World = UWorld::CreateWorld(EWorldType::Game, false, *FString::Printf(TEXT("SlonkCampaign%d"), Seed)); World->AddToRoot();
			FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game); Context.SetCurrentWorld(World); FWired::Of(*Outer) = &Context;
			const TCHAR* Names[] = { TEXT("Sol"), TEXT("Vega"), TEXT("Altair"), TEXT("Rigel"), TEXT("Deneb"), TEXT("Mizar") }; const TCHAR* Numbers[] = { TEXT("I"), TEXT("II"), TEXT("III"), TEXT("IV") };
			for (int32 i = 0; i < UE_ARRAY_COUNT(Names); ++i)
			{
				const FVector At = FVector(FMath::Cos(i * 1.1), FMath::Sin(i * 1.1), 0.1 * i) * (i * 2.5 * 9.4607e17);
				AStarSystem* Star = World->SpawnActor<AStarSystem>(At, FRotator::ZeroRotator); Star->SystemName = Names[i]; Star->bCharted = true;
				for (int32 k = 0; k < 4; ++k)
				{
					APlanetBody* P = World->SpawnActor<APlanetBody>(At + FVector(1.5e13 * (k + 1), 0.0, 0.0), FRotator::ZeroRotator);
					P->PlanetName = FString(Names[i]) + TEXT(" ") + Numbers[k]; P->ResolvedArchetype = EPlanetArchetype::Terrestrial; P->Style.NightLightIntensity = k == 1 ? 1.f : 0.f; Star->Planets.Add(P);
				}
				if (i == 0 || i == 3) { ASpaceStation* Base = World->SpawnActor<ASpaceStation>(At + FVector(2.0e13, 0.0, 0.0), FRotator::ZeroRotator); Base->VesselName = i == 0 ? TEXT("Starbase 11") : TEXT("Starbase 24"); }
			}
			Roster = NewObject<UCrewRosterSubsystem>(Outer); Missions = NewObject<UMissionSubsystem>(Outer); Fleet = NewObject<UFleetSubsystem>(Outer);
			Chart = NewObject<UExplorationSubsystem>(Outer); Frontier = NewObject<UFrontierSubsystem>(Outer);
			Roster->AddToRoot(); Missions->AddToRoot(); Fleet->AddToRoot(); Chart->AddToRoot(); Frontier->AddToRoot();
			Roster->InitForTest(Seed); Fleet->InitForTest(Roster, Missions, Seed * 7919 + 13); Missions->InitForTest(Roster, Fleet, Chart, Frontier, Seed);
			Chart->InitForTest(Missions, Frontier); Frontier->InitForTest(Missions, Chart);
			TArray<FString> Stars; for (const FCatalogueEntry& E : Chart->GetCatalogue()) { Stars.Add(E.Designation); }
			for (const FString& D : Stars) { Chart->SetWorldsForTest(D, { D + TEXT(" I"), D + TEXT(" II"), D + TEXT(" III") }, { D + TEXT(" II") }); }
			Ship.SystemName = TEXT("Sol");
		}
		~FVoyage() { FWired::Of(*Outer) = nullptr; GEngine->DestroyWorldContext(World); World->RemoveFromRoot(); World->DestroyWorld(false); for (UObject* O : { (UObject*)Roster, (UObject*)Missions, (UObject*)Fleet, (UObject*)Chart, (UObject*)Frontier, (UObject*)Outer }) { O->RemoveFromRoot(); } }
		void Pass(int32 Hours)
		{
			for (int32 h = 0; h < Hours; ++h) { Roster->LiveHours(1); Tick(); }
		}
		void Tick()
		{
			Missions->AdvanceSeconds(1.f, Ship); Chart->AdvanceSeconds(1.f, Ship); Frontier->AdvanceSeconds(1.f, Ship);
			TArray<FCrewReport> Said; Missions->DrainReports(Said); Reports += Said.Num(); for (const FCrewReport& R : Said) { Heard.Add(R.Text); }
		}
		/** How many of the things said so far have that in them. */
		int32 HeardOf(const TCHAR* What) const { int32 N = 0; for (const FString& H : Heard) { N += H.Contains(What) ? 1 : 0; } return N; }
		const FMission& The(int32 Id) const { return *Missions->Find(Id); }
		int32 Reports = 0; TArray<FString> Heard;
	};
}

#endif
