// Slonk - a torpedo finds the ship it was sent after: one that lies still, one that comes on fast, one that crosses, one that runs.
#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../PhotonTorpedo.h"
#include "../SpaceVessel.h"
#include "../StarshipPawn.h"
#include "../ShipSystemsComponent.h"
#include "../StarshipWeaponsComponent.h"
#include "../VesselDesign.h"
#include "Components/DynamicMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/ProjectileMovementComponent.h"

#ifndef SLONK_TEST_FLAGS
#define SLONK_TEST_FLAGS (EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
#endif

namespace
{
	/** The Enterprise, and a Klingon with a hull that can be hit. */
	struct FRange
	{
		UWorld* World = nullptr; AStarshipPawn* Us = nullptr; AProceduralStarship* S = nullptr;
		FRange()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("SlonkTorpedo")); World->AddToRoot();
			Us = World->SpawnActor<AStarshipPawn>(FVector::ZeroVector, FRotator::ZeroRotator); Us->Systems->bCrewModel = false;
			S = World->SpawnActor<AProceduralStarship>(FVector(0.0, 0.0, 9.0e8), FRotator::ZeroRotator);
			S->ShipClass = EStarshipClass::D7; S->Seed = 7; S->SizeCm = SlonkDesign::WorkingLength(EStarshipClass::D7); S->Hull->bUseAsyncCooking = false; S->Rebuild(); S->FitOut(); S->bShieldsUp = true;
			World->bActorsInitialized = true;   // (or the engine tells nobody that they have been hit)
		}
		~FRange() { World->RemoveFromRoot(); World->DestroyWorld(false); }
		/** Fires one at her as she starts at FromKm and moves at MetresS, frame by frame. Seconds till it hit her, or -1; how near it came, in km. */
		double Shoot(const FVector& FromKm, const FVector& MetresS, float Dt, double& OutNearKm)
		{
			S->SetActorLocation(FromKm * 1.0e5); S->FitOut();
			Us->Weapons->TickComponent(10.f, LEVELTICK_All, nullptr);   // (the tubes are loaded)
			const float Whole = S->Health + S->Shields;
			Us->Weapons->LockedTarget = S; Us->Weapons->FireTorpedo();
			APhotonTorpedo* T = nullptr; for (TActorIterator<APhotonTorpedo> It(World); It; ++It) { if (IsValid(*It)) { T = *It; } }
			double At = -1.0; OutNearKm = 1.0e9;
			if (!T) { return At; }
			T->DispatchBeginPlay(); T->Movement->Activate(true);   // (which a world that is being played does of itself)
			for (double Sec = 0.0; Sec < T->LifeSeconds && IsValid(T) && At < 0.0; Sec += Dt)
			{
				S->SetActorLocation(S->GetActorLocation() + MetresS * 100.0 * Dt);
				T->Tick(Dt);
				if (IsValid(T)) { T->Movement->TickComponent(Dt, LEVELTICK_All, nullptr); }
				if (IsValid(T)) { OutNearKm = FMath::Min(OutNearKm, FVector::Dist(T->GetActorLocation(), S->GetActorLocation()) / 1.0e5); }
				if (S->Health + S->Shields < Whole - 59.f) { At = Sec; }   // (all of it, or it does not count)
			}
			if (IsValid(T)) { T->Destroy(); }
			return At;
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkTorpedoFinds, "Slonk.Torpedo.Finds", SLONK_TEST_FLAGS)
bool FSlonkTorpedoFinds::RunTest(const FString&)
{
	FRange Range;
	struct FCase { const TCHAR* What; FVector FromKm, MetresS; };
	const FCase Cases[] = {
		{ TEXT("lies still at 5 km"), FVector(5.0, 0.5, 0.0), FVector::ZeroVector },
		{ TEXT("comes on at 500 m/s"), FVector(12.0, 1.0, 0.0), FVector(-500.0, 0.0, 0.0) },
		{ TEXT("comes on at 3 km/s from 30 km"), FVector(30.0, 1.0, 0.0), FVector(-3000.0, 0.0, 0.0) },
		{ TEXT("crosses at 500 m/s"), FVector(6.0, -4.0, 0.0), FVector(0.0, 500.0, 0.0) },
		{ TEXT("runs at 600 m/s from 4 km"), FVector(4.0, 0.0, 0.0), FVector(600.0, 0.0, 0.0) },
		{ TEXT("runs at 780 m/s from 3 km, astern"), FVector(-3.0, 0.5, 0.0), FVector(-780.0, 0.0, 0.0) },
		{ TEXT("lies still at 29 km, as far as the phasers reach"), FVector(29.0, 0.0, 0.0), FVector::ZeroVector } };
	for (const FCase& C : Cases)
	{
		for (const float Dt : { 1.f / 24.f, 1.f / 90.f })
		{
			double Near = 0.0; const double At = Range.Shoot(C.FromKm, C.MetresS, Dt, Near);
			AddInfo(FString::Printf(TEXT("%s, %.0f fps: %.1f s, %.2f km"), C.What, 1.f / Dt, At, Near));
			TestTrue(*FString::Printf(TEXT("One that %s, at %.0f frames a second: hit after %.1f s, nearest %.2f km"), C.What, 1.f / Dt, At, Near), At >= 0.0);
		}
	}
	// One that is out of its reach is not fired at, and nothing is lost by asking.
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("SlonkTorpedoReach")); World->AddToRoot();
	{
		AStarshipPawn* Us = World->SpawnActor<AStarshipPawn>(FVector::ZeroVector, FRotator::ZeroRotator);
		AProceduralStarship* S = World->SpawnActor<AProceduralStarship>(FVector(80.0e5, 0.0, 0.0), FRotator::ZeroRotator);
		Us->Weapons->LockedTarget = S; const int32 Carried = Us->Weapons->TorpedoesCarried;
		TestFalse(TEXT("Not at eighty kilometres"), Us->Weapons->FireTorpedo()); TestEqual(TEXT("with none spent"), Us->Weapons->TorpedoesCarried, Carried);
		S->SetActorLocation(FVector(40.0e5, 0.0, 0.0)); TestTrue(TEXT("At forty, yes"), Us->Weapons->FireTorpedo());
	}
	World->RemoveFromRoot(); World->DestroyWorld(false);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
