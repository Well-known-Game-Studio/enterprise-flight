// Slonk - a torpedo finds the ship it was sent after: one that lies still, one that comes on fast, one that crosses, one that runs.
#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../GameClock.h"
#include "../PhotonTorpedo.h"
#include "../SpaceVessel.h"
#include "../StarshipPawn.h"
#include "../ShipSystemsComponent.h"
#include "../StarshipWeaponsComponent.h"
#include "../VesselDesign.h"
#include "../ScienceScannerComponent.h"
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
		APhotonTorpedo* InFlight() const { APhotonTorpedo* T = nullptr; for (TActorIterator<APhotonTorpedo> It(World); It; ++It) { if (IsValid(*It)) { T = *It; } } return T; }
		/** (Which a world that is being played does of itself.) */
		static void Start(APhotonTorpedo& T) { T.DispatchBeginPlay(); T.Movement->Activate(true); }
		struct FShot
		{
			bool bFired = false;
			/** Seconds till all of it was felt, or -1; how near it came, km; and for how long it flew away from her, once it had had time to turn. */
			double At = -1.0, Near = 1.0e9, Away = 0.0;
		};
		/** Follows one to its end. Who goes at Go(her place, from him who fired; km) metres a second; bHit is whether she has had it, the torpedo being there still or not. */
		FShot Follow(APhotonTorpedo& T, AActor& Who, const FVector& From, TFunctionRef<FVector(const FVector&)> Go, TFunctionRef<bool(bool)> bHit, float Dt)
		{
			FShot Shot; Shot.bFired = true;
			Start(T);
			for (double Sec = 0.0; Sec < T.LifeSeconds && IsValid(&T) && Shot.At < 0.0; Sec += Dt)
			{
				Who.SetActorLocation(Who.GetActorLocation() + Go((Who.GetActorLocation() - From) / 1.0e5) * 100.0 * Dt);
				T.Tick(Dt);
				if (IsValid(&T)) { T.Movement->TickComponent(Dt, LEVELTICK_All, nullptr); }
				if (IsValid(&T))
				{
					const FVector To = Who.GetActorLocation() - T.GetActorLocation(); Shot.Near = FMath::Min(Shot.Near, To.Size() / 1.0e5);
					if (Sec > 2.2 && To.Size() > 1.0e5 && FVector::DotProduct(To, T.Movement->Velocity) < 0.0) { Shot.Away += Dt; }
				}
				if (bHit(IsValid(&T))) { Shot.At = Sec; }
			}
			if (IsValid(&T)) { T.Destroy(); }
			return Shot;
		}
		/** We fire at her, having watched her for a while, as she is at FromKm. */
		FShot Shoot(const FVector& FromKm, TFunctionRef<FVector(const FVector&)> Go, float Dt)
		{
			S->FitOut(); Us->Weapons->LockedTarget = nullptr; Us->Weapons->TickComponent(10.f, LEVELTICK_All, nullptr);   // (the tubes are loaded)
			Us->Weapons->LockedTarget = S;
			const FVector V = Go(FromKm) * 100.0; for (int32 k = 60; k >= 0; --k) { S->SetActorLocation(FromKm * 1.0e5 - V * (k * Dt)); Us->Weapons->TickComponent(Dt, LEVELTICK_All, nullptr); }
			if (!Us->Weapons->FireTorpedo()) { return FShot(); }
			return Follow(*InFlight(), *S, FVector::ZeroVector, Go, [this, Whole = S->Health + S->Shields](bool) { return S->Health + S->Shields < Whole - 59.f; }, Dt);   // (all of it, or it does not count)
		}
		/** She fires at us, from FromKm. */
		FShot ShootUs(const FVector& FromKm, const FVector& MetresS, float Dt)
		{
			S->SetActorLocation(FromKm * 1.0e5); const FVector Dir = (Us->GetActorLocation() - S->GetActorLocation()).GetSafeNormal();
			FActorSpawnParameters P; P.Owner = S; P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			APhotonTorpedo* T = World->SpawnActor<APhotonTorpedo>(S->GetActorLocation() + Dir * 2.0e4, Dir.Rotation(), P); T->Launch(Dir, 0.0, Us, Dir);
			const FShot Shot = Follow(*T, *Us, S->GetActorLocation(), [&](const FVector&) { return MetresS; }, [](bool bThere) { return !bThere; }, Dt);   // (it has burst: the engine hurts nobody's own ship in a world with no game about it)
			Us->SetActorLocation(FVector::ZeroVector); return Shot;
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkSectorHoming, "Slonk.Torpedo.SectorHoming", SLONK_TEST_FLAGS)
bool FSlonkSectorHoming::RunTest(const FString&)
{
	FRange Range;
	auto* Target=Range.S;
	auto* Guns=Range.Us->Weapons.Get();
	auto* Scanner=Range.Us->Scanner.Get();
	Target->bShieldsUp=false;
	Target->Shields=0.f;
	Target->SetActorLocationAndRotation(FVector(3.e5,0.,0.),FRotator(0.,-90.,0.));
	const auto& Sites=Target->Sectors.Sites;
	const int32 Engine=Sites.IndexOfByPredicate([](const auto& S) { return S.Id==TEXT("Port drive"); });
	if (!TestTrue(TEXT("D7 port drive"),Engine!=INDEX_NONE)) { return false; }
	FString Reason;
	if (!TestTrue(TEXT("scan D7"),Scanner->BeginScan(Target,TEXT("D7"),Reason))) { return false; }
	Scanner->TickComponent(30.f,LEVELTICK_All,nullptr);
	Guns->LockedTarget=Target;
	Guns->TickComponent(.05f,LEVELTICK_All,nullptr);
	if (!TestTrue(TEXT("fire at port drive"),Guns->SelectSector(Engine+1) && Guns->FireTorpedo() && Range.InFlight())) { return false; }
	// Change the gunner's aim as the ship starts to roll and cross the bow.
	Guns->SelectSector(0);
	const float Before=Target->Health;
	Range.Follow(*Range.InFlight(),*Target,FVector::ZeroVector,
		[Target](const FVector&)
		{
			Target->AddActorWorldRotation(FRotator(0.,0.,.12));
			return FVector(0.,22.,0.);
		},
		[Target,Before](bool){ return Target->Health<Before; },.025f);
	TestTrue(TEXT("hit the moving ship"),Target->Health<Before);
	TestTrue(TEXT("launch sector retained after aim changed"),Sites[Engine].Integrity<1.f);
	for (int32 I=0; I<Sites.Num(); ++I)
	{
		if (I!=Engine) { TestEqual(TEXT("other systems intact"),Sites[I].Integrity,1.f); }
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkTorpedoFinds, "Slonk.Torpedo.Finds", SLONK_TEST_FLAGS)
bool FSlonkTorpedoFinds::RunTest(const FString&)
{
	FRange Range;
	struct FCase { const TCHAR* What; FVector FromKm, MetresS; bool bRunIn = false; };
	const FCase Cases[] = {
		{ TEXT("lies still at 5 km"), FVector(5.0, 0.5, 0.0), FVector::ZeroVector },
		{ TEXT("comes on at 500 m/s"), FVector(12.0, 1.0, 0.0), FVector(-500.0, 0.0, 0.0) },
		{ TEXT("comes on at 3 km/s from 30 km"), FVector(30.0, 1.0, 0.0), FVector(-3000.0, 0.0, 0.0) },
		{ TEXT("makes her run in from 25 km"), FVector(25.0, 2.0, 0.0), FVector::ZeroVector, true },
		{ TEXT("makes her run in from 49 km"), FVector(49.0, 2.0, 0.0), FVector::ZeroVector, true },
		{ TEXT("falls on us at 25 km/s from 120 km"), FVector(120.0, 0.0, 0.0), FVector(-25000.0, 0.0, 0.0) },
		{ TEXT("crosses at 500 m/s"), FVector(6.0, -4.0, 0.0), FVector(0.0, 500.0, 0.0) },
		{ TEXT("runs at 600 m/s from 4 km"), FVector(4.0, 0.0, 0.0), FVector(600.0, 0.0, 0.0) },
		{ TEXT("runs at 780 m/s from 3 km, astern"), FVector(-3.0, 0.5, 0.0), FVector(-780.0, 0.0, 0.0) },
		{ TEXT("lies still at 50 km"), FVector(50.0, 0.0, 0.0), FVector::ZeroVector } };
	for (const FCase& C : Cases)
	{
		// (The run in is the helm's own: as fast as will let her stop at the end of it.)
		auto Go = [&C](const FVector& Km) { const double D = Km.Size(); return C.bRunIn ? -Km / FMath::Max(D, 0.001) * FMath::Max((D - 8.5) / 4.0 * 1000.0, 0.0) : C.MetresS; };
		for (const float Dt : { 1.f / 24.f, 1.f / 90.f })
		{
			const FRange::FShot Shot = Range.Shoot(C.FromKm, Go, Dt);
			AddInfo(FString::Printf(TEXT("%s, %.0f fps: %.1f s, %.2f km, going away for %.1f s"), C.What, 1.f / Dt, Shot.At, Shot.Near, Shot.Away));
			TestTrue(*FString::Printf(TEXT("One that %s, at %.0f frames a second: hit after %.1f s, nearest %.2f km"), C.What, 1.f / Dt, Shot.At, Shot.Near), Shot.At >= 0.0);
			TestTrue(*FString::Printf(TEXT("One that %s, at %.0f: it never turns its back on her (%.1f s)"), C.What, 1.f / Dt, Shot.Away), Shot.Away < 0.05);
		}
	}
	// One that is let go at a ship going away comes up with her; and there are those that are not let go.
	int32 Sent = 0, Kept = 0;
	for (const double Km : { 10.0, 20.0, 30.0, 40.0, 50.0 })
	{
		for (const double Speed : { 200.0, 500.0, 800.0, 1500.0 })
		{
			const FRange::FShot Shot = Range.Shoot(FVector(Km, 0.0, 0.0), [Speed](const FVector&) { return FVector(Speed, 0.0, 0.0); }, 1.f / 24.f);
			(Shot.bFired ? Sent : Kept)++;
			TestTrue(*FString::Printf(TEXT("Going at %.0f m/s from %.0f km: sent %d, hit after %.1f s"), Speed, Km, Shot.bFired, Shot.At), !Shot.bFired || Shot.At >= 0.0);
		}
	}
	AddInfo(FString::Printf(TEXT("Of ships going away: %d sent after, %d not"), Sent, Kept));
	TestTrue(TEXT("Some of each"), Sent >= 8 && Kept >= 3);
	// And hers find us, lying still, under way and going hard.
	for (const FVector& V : { FVector::ZeroVector, FVector(0.0, 400.0, 0.0), FVector(-900.0, 300.0, 0.0), FVector(3000.0, 0.0, 0.0) })
	{
		const FRange::FShot Shot = Range.ShootUs(FVector(14.0, 1.0, 0.0), V, 1.f / 24.f);
		AddInfo(FString::Printf(TEXT("At us, making %.0f m/s: %.1f s, %.2f km"), V.Size(), Shot.At, Shot.Near));
		TestTrue(*FString::Printf(TEXT("At us, making %.0f m/s: hit after %.1f s, nearest %.2f km"), V.Size(), Shot.At, Shot.Near), Shot.At >= 0.0 && Shot.Near < 0.3);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkTorpedoKept, "Slonk.Torpedo.Kept", SLONK_TEST_FLAGS)
bool FSlonkTorpedoKept::RunTest(const FString&)
{
	// One that is out of its reach is not fired at, and nothing is lost by asking.
	FRange R; UStarshipWeaponsComponent* W = R.Us->Weapons; W->bUnlimitedTorpedoes = false; W->TorpedoesCarried = 20;
	R.S->SetActorLocation(FVector(80.0e5, 0.0, 0.0)); W->LockedTarget = R.S;
	TestFalse(TEXT("Not at eighty kilometres"), W->FireTorpedo()); TestEqual(TEXT("with none spent"), W->TorpedoesCarried, 20);
	R.S->SetActorLocation(FVector(40.0e5, 0.0, 0.0)); TestTrue(TEXT("At forty, yes"), W->FireTorpedo()); TestEqual(TEXT("and one the fewer"), W->TorpedoesCarried, 19);
	// How she moves is told by the clock that she moves by: at sixty times the pace a slow one is still slow, and one that runs is still not to be caught.
	{
		FRange Q; UStarshipWeaponsComponent* G = Q.Us->Weapons; UGameClockSubsystem* Clock = UGameClockSubsystem::Get(Q.Us);
		if (!TestNotNull(TEXT("A clock"), Clock)) { return false; }
		for (const float Scale : { 1.f, 60.f })
		{
			for (const double Speed : { 60.0, 20000.0 })
			{
				Clock->ScaleForTest(Scale); G->LockedTarget = nullptr; G->TickComponent(10.f, LEVELTICK_All, nullptr); G->LockedTarget = Q.S;
				for (int32 k = 60; k >= 0; --k) { Q.S->SetActorLocation(FVector(30.0e5 - Speed * 100.0 * k * Scale / 24.0, 0.0, 0.0)); G->TickComponent(1.f / 24.f, LEVELTICK_All, nullptr); }
				TestEqual(*FString::Printf(TEXT("At x%.0f, one that makes %.0f m/s is fired at"), Scale, Speed), G->FireTorpedo(), Speed < 1000.0);
			}
		}
	}
	// Stood down, they are gone, hers and ours, and those after somebody else are not.
	FRange::Start(*R.InFlight()); W->TickComponent(10.f, LEVELTICK_All, nullptr); W->LockedTarget = nullptr; TestTrue(TEXT("Another, at nobody"), W->FireTorpedo());
	AProceduralStarship* Else = R.World->SpawnActor<AProceduralStarship>(FVector(0.0, 30.0e5, 0.0), FRotator::ZeroRotator); W->LockedTarget = Else; W->TickComponent(10.f, LEVELTICK_All, nullptr); W->LockedTarget = Else; TestTrue(TEXT("and a third at somebody else"), W->FireTorpedo());
	TestEqual(TEXT("None of hers"), APhotonTorpedo::StandDown(*R.S, *R.Us), 0);
	TestEqual(TEXT("Two of ours"), APhotonTorpedo::StandDown(*R.Us, *R.S), 2); TestEqual(TEXT("once"), APhotonTorpedo::StandDown(*R.Us, *R.S), 0);
	TestNotNull(TEXT("The third flies on"), R.InFlight());
	// Where to steer: ahead of one that crosses, straight at one that cannot be met, and never away from her.
	TestTrue(TEXT("Ahead of her"), APhotonTorpedo::Lead(FVector(1000.0, 0.0, 0.0), FVector(0.0, 50.0, 0.0), 100.0).Equals(FVector(FMath::Sqrt(0.75), 0.5, 0.0), 1.0e-4));
	TestTrue(TEXT("At her"), APhotonTorpedo::Lead(FVector(1000.0, 0.0, 0.0), FVector(300.0, 0.0, 0.0), 100.0).Equals(FVector::ForwardVector, 1.0e-6));
	FRandomStream Rng(3); int32 Behind = 0;
	for (int32 i = 0; i < 20000; ++i) { const FVector To = Rng.GetUnitVector() * 1.0e6; Behind += FVector::DotProduct(APhotonTorpedo::Lead(To, Rng.GetUnitVector() * Rng.FRandRange(0.f, 2.0e6f), 1.0e5), To) < -1.0 ? 1 : 0; }
	TestEqual(TEXT("Never away from her"), Behind, 0);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
