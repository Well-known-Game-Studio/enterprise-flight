// Slonk - a stage for tests of ships that meet: the Enterprise in the middle of nowhere, and whoever else is wanted.
#pragma once

#include "CoreMinimal.h"
#include "../ShipConduct.h"
#include "../ShipSystemsComponent.h"
#include "../SpaceVessel.h"
#include "../StarshipPawn.h"
#include "../VesselDesign.h"
#include "../PhotonTorpedo.h"
#include "Engine/DamageEvents.h"
#include "Engine/World.h"

namespace SlonkTest
{
	using SlonkMind::EMood;

	/** The Enterprise in the middle of nowhere, and whoever else is wanted. */
	struct FMeeting
	{
		UWorld* World = nullptr;
		AStarshipPawn* Us = nullptr;
		TArray<AProceduralStarship*> Ships;
		explicit FMeeting(const TCHAR* Name)
		{
			World = UWorld::CreateWorld(EWorldType::Game, false, Name); World->AddToRoot();
			Us = World->SpawnActor<AStarshipPawn>(FVector::ZeroVector, FRotator::ZeroRotator); Us->Systems->bCrewModel = false;
			// (Torpedoes are counted for the whole game, and in a world like this nobody tells them that it is over: those of the last test would hold the clock at x1 in this one.)
			APhotonTorpedo::NoneInFlightForTest();
		}
		~FMeeting() { World->RemoveFromRoot(); World->DestroyWorld(false); }
		AProceduralStarship* Add(EStarshipClass Class, const TCHAR* Name, const FVector& Km, int32 Seed = 7)
		{
			AProceduralStarship* S = World->SpawnActor<AProceduralStarship>(Km * 1.0e5, FRotator::ZeroRotator);
			S->ShipClass = Class; S->Seed = Seed; S->VesselName = Name; S->SizeCm = SlonkDesign::WorkingLength(Class); S->bCanWarp = false; S->PatrolRadiusCm = 0.0; S->CruiseSpeed = 0.0; S->FitOut();
			Ships.Add(S); return S;
		}
		void Run(float Seconds, TFunctionRef<void()> Each = []() {}) { for (float T = 0.f; T < Seconds; T += 0.05f) { for (AProceduralStarship* S : Ships) { if (IsValid(S) && !S->IsDying()) { S->Tick(0.05f); } } Each(); } }
		void Hit(AProceduralStarship* S, float Damage, AActor* By = nullptr) { S->TakeHit(Damage, FDamageEvent(), By ? By : Us); }
		int32 Said(const TCHAR* Who) const { int32 N = 0; for (const FBridgeLogEntry& L : Us->Systems->GetLog()) { N += L.Speaker.Contains(Who) ? 1 : 0; } return N; }
		EMood Mood(const AProceduralStarship* S) const { return S->Conduct->GetMind().GetMood(); }
		double Km(const AProceduralStarship* S) const { return FVector::Dist(S->GetActorLocation(), Us->GetActorLocation()) / 1.0e5; }
	};
}
