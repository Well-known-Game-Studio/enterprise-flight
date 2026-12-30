// Slonk - other ships' captains, in real ships: shields and hull, a fight that is flown, a friend that comes, and what is remembered.
#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../SpaceVessel.h"
#include "../CrewRoster.h"
#include "../ShipConduct.h"
#include "../ShipSystemsComponent.h"
#include "../SpaceTraffic.h"
#include "../Standing.h"
#include "../StarshipPawn.h"
#include "../StarshipWeaponsComponent.h"
#include "../VesselDesign.h"
#include "../Visitors.h"
#include "Engine/DamageEvents.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"

#ifndef SLONK_TEST_FLAGS
#define SLONK_TEST_FLAGS (EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
#endif

using namespace SlonkMind;

namespace
{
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkConductShields, "Slonk.Conduct.Shields", SLONK_TEST_FLAGS)
bool FSlonkConductShields::RunTest(const FString&)
{
	FMeeting M(TEXT("SlonkConductShields"));
	AProceduralStarship* S = M.Add(EStarshipClass::Miranda, TEXT("USS Test"), FVector(5000.0, 0.0, 0.0));
	const float Hull = S->Health, Shields = S->Shields;
	TestTrue(*FString::Printf(TEXT("Fitted out by her class: hull %.0f, shields %.0f"), Hull, Shields), Hull > 500.f && Shields > 500.f && S->MaxHealth == Hull);
	M.Hit(S, 50.f, S);
	TestTrue(TEXT("With the shields down the hull has it"), S->Health == Hull - 50.f && S->Shields == Shields);
	S->bShieldsUp = true; M.Hit(S, 50.f, S);
	TestTrue(TEXT("With them up they do"), S->Health == Hull - 50.f && S->Shields == Shields - 50.f);
	M.Hit(S, Shields, S);
	TestTrue(TEXT("What they cannot stop goes through"), S->Shields == 0.f && FMath::IsNearlyEqual(S->Health, Hull - 100.f, 0.1f));
	M.Run(7.f); TestEqual(TEXT("Not back yet"), S->Shields, 0.f);
	M.Run(40.f); TestTrue(*FString::Printf(TEXT("Coming back, slowly: %.0f"), S->Shields), S->Shields > Shields * 0.1f && S->Shields < Shields * 0.5f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkConductFight, "Slonk.Conduct.Fight", SLONK_TEST_FLAGS)
bool FSlonkConductFight::RunTest(const FString&)
{
	// A Klingon that we fire on comes for us, fires, and is talked out of it.
	FMeeting M(TEXT("SlonkConductFight"));
	AProceduralStarship* S = M.Add(EStarshipClass::D7, TEXT("Qor'vath"), FVector(120.0, 30.0, 0.0));
	M.Run(10.f);
	TestTrue(TEXT("Left alone she minds her own business"), M.Mood(S) == EMood::Calm && S->GetPosture() == EVesselPosture::Passive && M.Said(TEXT("Klingon")) == 0);
	M.Hit(S, 30.f); M.Run(1.f);
	TestTrue(TEXT("Fired on, she fights"), M.Mood(S) == EMood::Fighting && S->GetPosture() == EVesselPosture::Charging && S->bShieldsUp);
	TestTrue(TEXT("and says so"), M.Said(TEXT("Klingon")) == 1);
	TestTrue(TEXT("We began it"), S->bWeBegan && S->LossExperience(true).Tag == TEXT("Combat.StrangerLost"));
	double Nearest = 1.0e9, Fastest = 0.0; float Firing = 0.f, First = 0.f, T = 0.f; bool bThrough = false;
	M.Run(90.f, [&]() { T += 0.05f; Nearest = FMath::Min(Nearest, M.Km(S)); Fastest = FMath::Max(Fastest, S->Velocity.Size() / 1.0e5); if (S->GetPosture() == EVesselPosture::Firing) { Firing += 0.05f; if (First == 0.f) { First = T; } } bThrough |= M.Km(S) * 1.0e5 < S->GetBoundingRadiusCm() + 1.0e4; });
	AddInfo(FString::Printf(TEXT("Nearest %.1f km, fastest %.1f km/s, first fired after %.0f s, firing for %.0f s of 90; now at %.1f km"), Nearest, Fastest, First, Firing, M.Km(S)));
	TestTrue(TEXT("She came in"), Nearest < 8.0 && !bThrough);
	TestTrue(TEXT("and opened fire"), First > 3.f && First < 60.f && Firing > 10.f);
	S->bHasHitUs = true;
	TestTrue(TEXT("We hail her"), S->Conduct->CanHail(EHail::Peace) && S->Conduct->OddsOf(EHail::Peace, 0.8f) > 0.f && UShipConductComponent::AboutUs(M.Us) == S->Conduct);
	TestTrue(TEXT("and she takes it"), S->Conduct->Hail(EHail::Peace, 0.f, 0.8f));
	TestTrue(TEXT("Over and done with"), M.Mood(S) == EMood::Calm && !S->bHasHitUs && !S->bWeBegan && S->GetPosture() == EVesselPosture::Passive && !UShipConductComponent::AboutUs(M.Us));
	M.Run(20.f); TestTrue(TEXT("and it stays so"), M.Mood(S) == EMood::Calm);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkConductHelp, "Slonk.Conduct.Help", SLONK_TEST_FLAGS)
bool FSlonkConductHelp::RunTest(const FString&)
{
	// A freighter runs and calls; a starship near by takes it up with us, and one of another people does not.
	FMeeting M(TEXT("SlonkConductHelp"));
	AProceduralStarship* Trader = M.Add(EStarshipClass::Freighter, TEXT("Long Haul"), FVector(40.0, 0.0, 0.0)), *Patrol = M.Add(EStarshipClass::Miranda, TEXT("USS Reliance"), FVector(200.0, 100.0, 0.0)), *D7 = M.Add(EStarshipClass::D7, TEXT("Jaghar"), FVector(-150.0, 0.0, 0.0));
	AProceduralStarship* Event = M.Add(EStarshipClass::Excelsior, TEXT("A mission's ship"), FVector(0.0, 90.0, 0.0)); Event->bStays = true;
	M.Run(1.f); M.Hit(Trader, 40.f); M.Run(2.f);
	TestTrue(TEXT("She runs"), M.Mood(Trader) == EMood::Leaving && M.Said(TEXT("Long Haul")) == 1);
	TestTrue(TEXT("The patrol has something to say"), M.Mood(Patrol) == EMood::Warning && M.Said(TEXT("USS Reliance")) == 1);
	TestTrue(TEXT("The Klingon has not"), M.Mood(D7) == EMood::Calm);
	TestTrue(TEXT("nor the one that is there for something else"), M.Mood(Event) == EMood::Calm);
	const double Was = M.Km(Trader); M.Run(6.f); TestTrue(*FString::Printf(TEXT("Getting away, %.0f km and then %.0f"), Was, M.Km(Trader)), M.Km(Trader) > Was + 1.0);
	for (int32 k = 0; k < 6; ++k) { M.Hit(Patrol, 40.f); M.Run(1.f); }
	TestTrue(TEXT("Fired on herself, and again, the patrol fights"), M.Mood(Patrol) == EMood::Fighting);
	const FVector At = Event->GetActorLocation(); for (int32 k = 0; k < 6; ++k) { M.Hit(Event, 40.f); M.Run(1.f); }
	TestTrue(TEXT("The mission's ship fights where she lies"), M.Mood(Event) == EMood::Fighting && Event->GetActorLocation().Equals(At, 1.0));
	M.Run(12.f);
	TestTrue(TEXT("and those who never wanted it leave off when we do"), M.Mood(Event) == EMood::Calm && M.Mood(Patrol) == EMood::Calm);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkConductOthers, "Slonk.Conduct.Others", SLONK_TEST_FLAGS)
bool FSlonkConductOthers::RunTest(const FString&)
{
	// Two others at each other: it is flown, fired and ended without us.
	FMeeting M(TEXT("SlonkConductOthers"));
	AProceduralStarship* D7 = M.Add(EStarshipClass::D7, TEXT("Mek'tal"), FVector(1000.0, 0.0, 0.0), 3), *Fleet = M.Add(EStarshipClass::Constitution, TEXT("USS Potemkin"), FVector(1060.0, 0.0, 0.0), 5);
	D7->Conduct->SetFoe(Fleet); M.Hit(D7, 200.f, Fleet); for (int32 k = 0; k < 4; ++k) { M.Hit(Fleet, 60.f, D7); M.Run(1.f); }
	TestTrue(TEXT("Both at it"), M.Mood(D7) == EMood::Fighting && M.Mood(Fleet) == EMood::Fighting && D7->Conduct->GetFoe() == Fleet && Fleet->Conduct->GetFoe() == D7);
	double Closest = 1.0e9; float T = 0.f, Over = 0.f, Hers = 1.f, Ours = 1.f;
	M.Run(400.f, [&]() { T += 0.05f; if (!IsValid(D7) || !IsValid(Fleet)) { return; } if (Over == 0.f) { Closest = FMath::Min(Closest, FVector::Dist(D7->GetActorLocation(), Fleet->GetActorLocation())); } if (Over == 0.f && (M.Mood(D7) != EMood::Fighting || M.Mood(Fleet) != EMood::Fighting)) { Over = T; Hers = D7->Health / D7->MaxHealth; Ours = Fleet->Health / Fleet->MaxHealth; } });
	AddInfo(FString::Printf(TEXT("Over after %.0f s; nearest %.1f km; the Klingon's hull %.0f%%, ours %.0f%%"), Over, Closest / 1.0e5, 100.f * Hers, 100.f * Ours));
	TestTrue(TEXT("They hurt each other"), Hers < 0.79f && Ours < 0.9f);
	TestTrue(TEXT("and it ended"), Over > 20.f && Over < 399.f);
	TestTrue(TEXT("Never one through the other"), Closest > D7->GetBoundingRadiusCm() + Fleet->GetBoundingRadiusCm());
	TestEqual(TEXT("None of it said to us"), M.Said(TEXT("Klingon")) + M.Said(TEXT("Potemkin")), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkStanding, "Slonk.Conduct.Standing", SLONK_TEST_FLAGS)
bool FSlonkStanding::RunTest(const FString&)
{
	using namespace SlonkPowers;
	FMeeting M(TEXT("SlonkStanding"));
	UStandingSubsystem* St = NewObject<UStandingSubsystem>(NewObject<UGameInstance>()); St->InitForTest(8000.0);
	AProceduralStarship* D7 = M.Add(EStarshipClass::D7, TEXT("Qor'vath"), FVector(100.0, 0.0, 0.0)), *Other = M.Add(EStarshipClass::Ktinga, TEXT("Jaghar"), FVector(200.0, 0.0, 0.0)), *Raider = M.Add(EStarshipClass::OrionPirate, TEXT("Fair Share"), FVector(300.0, 0.0, 0.0));
	const float First = St->With(TEXT("Klingon"));
	TestTrue(TEXT("Klingons to begin with"), First < -0.1f && First > -0.5f && St->WithShip(*D7) == First);
	St->Note(EShipDeed::FiredOn, *D7, TEXT("Sol"));
	TestTrue(*FString::Printf(TEXT("Fired on: her people %.2f, herself %.2f, another of them %.2f"), St->With(TEXT("Klingon")), St->WithShip(*D7), St->WithShip(*Other)), St->With(TEXT("Klingon")) < First && St->WithShip(*D7) < St->WithShip(*Other) - 0.3f);
	TestEqual(TEXT("Nothing to the Orions"), St->With(TEXT("Orion")), FirstRegard(TEXT("Orion")));
	const FShipMemory* R = St->Remembers(TEXT("Qor'vath"));
	TestTrue(TEXT("She is remembered"), R && R->System == TEXT("Sol") && R->Times == 1 && !R->bLost && R->Class == (uint8)EStarshipClass::D7);
	St->Note(EShipDeed::Spared, *Raider, TEXT("Sirius"));
	TestTrue(TEXT("One let go is a friend of sorts"), St->WithShip(*Raider) > 0.4f);
	const float Low = St->With(TEXT("Klingon")); St->SetStardateForTest(8000.0 + HalfBack);
	TestEqual(TEXT("Half of it forgotten in time"), St->With(TEXT("Klingon")), (Low + First) * 0.5f, 0.01f);
	St->Note(EShipDeed::Murdered, *Other, TEXT("Sol"));
	TestTrue(TEXT("Not soon forgiven"), St->With(TEXT("Klingon")) < -0.7f && St->Remembers(TEXT("Jaghar"))->bLost);

	// Whose space is whose: nobody's at home, and an empire to either side.
	int32 K = 0, Ro = 0, None = 0; FRandomStream Rng(4);
	for (int32 i = 0; i < 2000; ++i) { const EPower P = Holder(Rng.GetUnitVector() * 20.0); K += P == EPower::Klingon; Ro += P == EPower::Romulan; None += P == EPower::None; }
	TestTrue(*FString::Printf(TEXT("Klingon %d, Romulan %d, nobody's %d"), K, Ro, None), K > 300 && Ro > 300 && None > 800 && Holder(FVector(4.0, 1.0, 0.0)) == EPower::None);
	TSet<FString> Names; for (int32 i = 0; i < 200; ++i) { Names.Add(ShipName(EStarshipClass::D7, i)); }
	TestTrue(TEXT("Names of their own, the same each time"), Names.Num() >= 15 && ShipName(EStarshipClass::D7, 5) == ShipName(EStarshipClass::D7, 5) && ShipName(EStarshipClass::Miranda, 5).IsEmpty());
	TestTrue(TEXT("Sides"), AreTogether(*D7, *Other) && !AreTogether(*D7, *Raider));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkConductBeaten, "Slonk.Conduct.Beaten", SLONK_TEST_FLAGS)
bool FSlonkConductBeaten::RunTest(const FString&)
{
	// A lost fight is not the end of the ship: she is crippled, something is taken, and whoever did it goes.
	FMeeting M(TEXT("SlonkConductBeaten"));
	UShipSystemsComponent* Y = M.Us->Systems; Y->bCrewModel = true; M.Us->Weapons->bUnlimitedTorpedoes = false; M.Us->Weapons->TorpedoesCarried = 90;
	AProceduralStarship* S = M.Add(EStarshipClass::Ktinga, TEXT("Jaghar"), FVector(12.0, 4.0, 0.0));
	M.Hit(S, 30.f); M.Run(1.f);
	TestTrue(TEXT("She fights"), M.Mood(S) == EMood::Fighting && !Y->IsCrippled());
	const float Fit = Y->GetCrew().Fit;
	for (int32 k = 0; k < 12; ++k) { M.Us->TakeHit(100.f, FDamageEvent(), S); }
	TestTrue(*FString::Printf(TEXT("Crippled and not lost: hull %.0f"), M.Us->HullIntegrity), Y->IsCrippled() && M.Us->HullIntegrity >= 1.f && M.Us->HullIntegrity < 5.f);
	TestTrue(*FString::Printf(TEXT("People hurt: %.0f of %.0f fit"), Y->GetCrew().Fit, Fit), Y->GetCrew().Fit < Fit - 20.f && Y->GetCrew().Fit > Fit * 0.3f);
	TestEqual(TEXT("Two torpedoes in three taken, once"), M.Us->Weapons->TorpedoesCarried, 30);
	M.Run(2.f);
	TestTrue(TEXT("She has won, says so and goes"), M.Mood(S) == EMood::Leaving && S->GetPosture() == EVesselPosture::Passive && M.Said(TEXT("Klingon")) >= 2);

	// Her own people can mend her so far and no further.
	Y->Stores.SpareParts = 1.f; for (int32 k = 0; k < 20000; ++k) { Y->TickComponent(0.5f, LEVELTICK_All, nullptr); Y->Stores.SpareParts = FMath::Max(Y->Stores.SpareParts, 0.5f); }
	TestTrue(*FString::Printf(TEXT("Mended as far as it goes: phasers %.2f, warp %.2f, hull %.0f"), Y->GetSystem(EShipSystem::Phasers).Integrity, Y->GetSystem(EShipSystem::Warp).Integrity, M.Us->HullIntegrity),
		FMath::IsNearlyEqual(Y->GetSystem(EShipSystem::Phasers).Integrity, 0.25f, 0.01f) && FMath::IsNearlyEqual(Y->GetSystem(EShipSystem::Warp).Integrity, 0.45f, 0.01f) && FMath::IsNearlyEqual(M.Us->HullIntegrity, 40.f, 0.5f));
	TestTrue(TEXT("Still crippled"), Y->IsCrippled());
	// (She can be fired on again, and it is the same defeat.)
	for (int32 k = 0; k < 8; ++k) { M.Us->TakeHit(100.f, FDamageEvent(), S); }
	TestEqual(TEXT("Nothing more taken"), M.Us->Weapons->TorpedoesCarried, 30);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkConductStruck, "Slonk.Conduct.Struck", SLONK_TEST_FLAGS)
bool FSlonkConductStruck::RunTest(const FString&)
{
	// Giving in costs what they came for, and nobody's life.
	FMeeting M(TEXT("SlonkConductStruck"));
	UShipSystemsComponent* Y = M.Us->Systems; Y->Stores.SpareParts = Y->Stores.MedicalSupplies = 1.f;
	// (In a bad way already, or a pirate would think better of it.)
	M.Us->HullIntegrity = 35.f; for (float& F : M.Us->ShieldFacing) { F = 0.f; }
	AProceduralStarship* S = M.Add(EStarshipClass::OrionPirate, TEXT("Fair Share"), FVector(12.0, 4.0, 0.0));
	M.Hit(S, 30.f); M.Run(1.f);
	TestTrue(TEXT("She fights, and will hear it"), M.Mood(S) == EMood::Fighting && S->Conduct->CanHail(EHail::Strike));
	TestTrue(TEXT("We strike"), UShipConductComponent::HailFrom(*M.Us, *S->Conduct, EHail::Strike));
	TestTrue(TEXT("The lockers are the poorer"), FMath::IsNearlyEqual(Y->GetStores().SpareParts, 0.2f, 0.01f) && FMath::IsNearlyEqual(Y->GetStores().MedicalSupplies, 0.2f, 0.01f));
	TestTrue(TEXT("and that is all"), !Y->IsCrippled() && M.Us->HullIntegrity == 35.f);
	TestTrue(TEXT("She goes"), M.Mood(S) == EMood::Leaving);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkConductStation, "Slonk.Conduct.Station", SLONK_TEST_FLAGS)
bool FSlonkConductStation::RunTest(const FString&)
{
	// A station fired on puts up her shields, says so, and her patrol takes it up.
	FMeeting M(TEXT("SlonkConductStation"));
	ASpaceStation* St = M.World->SpawnActor<ASpaceStation>(FVector(4.0e6, 0.0, 0.0), FRotator::ZeroRotator); St->VesselName = TEXT("Starbase 11"); St->Health = St->MaxHealth;
	AProceduralStarship* Patrol = M.Add(EStarshipClass::Miranda, TEXT("USS Reliance"), FVector(90.0, 60.0, 0.0)), *D7 = M.Add(EStarshipClass::D7, TEXT("Jaghar"), FVector(-150.0, 100.0, 0.0));
	M.Run(1.f);
	for (int32 k = 0; k < 10; ++k) { St->TakeHit(60.f, FDamageEvent(), M.Us); }
	TestTrue(*FString::Printf(TEXT("Her shields have most of it: hull %.0f, shields %.0f"), St->Health, St->Shields), St->bShieldsUp && St->Health > St->MaxHealth - 100.f && St->Shields < St->MaxShields - 400.f);
	TestEqual(TEXT("She says so, once"), M.Said(TEXT("Starbase 11")), 1);
	M.Run(1.f);
	TestTrue(TEXT("The patrol minds"), M.Mood(Patrol) == EMood::Warning && M.Mood(D7) == EMood::Calm);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkConductVisitors, "Slonk.Conduct.Visitors", SLONK_TEST_FLAGS)
bool FSlonkConductVisitors::RunTest(const FString&)
{
	using namespace SlonkPowers;
	// Who comes by, by whose space it is.
	FRandomStream Rng(11);
	auto Count = [&](const FVector& Ly) { TMap<EPower, int32> N; for (int32 i = 0; i < 1000; ++i) { N.FindOrAdd(Of(SlonkVisits::Caller(Ly, Rng)))++; } return N; };
	TMap<EPower, int32> Home = Count(FVector(2.0, 1.0, 0.0)), Klingon = Count(FVector(0.35, 0.93, 0.1) * 20.0), Romulan = Count(FVector(-0.8, -0.55, 0.15) * 20.0), Between = Count(FVector(0.0, 0.0, 20.0));
	AddInfo(FString::Printf(TEXT("At home: %d Klingon, %d Romulan, %d Orion; between: %d, %d, %d"), Home.FindRef(EPower::Klingon), Home.FindRef(EPower::Romulan), Home.FindRef(EPower::Orion), Between.FindRef(EPower::Klingon), Between.FindRef(EPower::Romulan), Between.FindRef(EPower::Orion)));
	TestTrue(TEXT("At home, friends"), Home.FindRef(EPower::Klingon) + Home.FindRef(EPower::Romulan) < 80);
	TestTrue(TEXT("In an empire, its own"), Klingon.FindRef(EPower::Klingon) > 600 && Klingon.FindRef(EPower::Romulan) == 0 && Romulan.FindRef(EPower::Romulan) > 800);
	TestTrue(TEXT("Between them, anybody"), Between.FindRef(EPower::Klingon) > 60 && Between.FindRef(EPower::Romulan) > 60 && Between.FindRef(EPower::Orion) > 150 && Between.FindRef(EPower::Starfleet) > 60);

	// Every one of them has something to say of everything that can have passed between us.
	const EShipDeed Deeds[] = { EShipDeed::FiredOn, EShipDeed::DroveThem, EShipDeed::Spared, EShipDeed::Talked, EShipDeed::Withdrew, EShipDeed::BeatUs, EShipDeed::Helped };
	for (int32 v = 0; v < (int32)EVoice::Count; ++v)
	{
		for (const EShipDeed D : Deeds)
		{
			const FString W = SlonkVisits::Recollection((EVoice)v, D, TEXT("at Sirius"));
			const bool bDumb = (EVoice)v == EVoice::Starfleet || (EVoice)v == EVoice::Stranger || ((EVoice)v == EVoice::Trader && D == EShipDeed::BeatUs);
			TestTrue(*FString::Printf(TEXT("Voice %d of deed %d: %s"), v, (int32)D, *W), bDumb == W.IsEmpty() && !W.Contains(TEXT("{")));
		}
	}

	// Who comes back: not the lost, nor one that has had her say, nor at once, nor Starfleet.
	UStandingSubsystem* St = NewObject<UStandingSubsystem>(NewObject<UGameInstance>()); St->InitForTest(8000.0);
	FMeeting M(TEXT("SlonkConductVisitors"));
	AProceduralStarship* Raider = M.Add(EStarshipClass::OrionPirate, TEXT("Fair Share"), FVector(300.0, 0.0, 0.0)), *Fleet = M.Add(EStarshipClass::Miranda, TEXT("USS Reliance"), FVector(0.0, 300.0, 0.0));
	St->Note(EShipDeed::Spared, *Raider, TEXT("Sirius")); St->Note(EShipDeed::FiredOn, *Fleet, TEXT("Sirius"));
	TestNull(TEXT("Not at once"), SlonkVisits::WhoComesBack(St->GetShips(), 8000.1, TEXT("Sol"), false, Rng));
	const FShipMemory* Back = SlonkVisits::WhoComesBack(St->GetShips(), 8003.0, TEXT("Sol"), false, Rng);
	TestTrue(TEXT("The one we let go"), Back && Back->Name == TEXT("Fair Share"));
	St->Note(EShipDeed::BeatUs, *Raider, TEXT("Sirius")); TestNull(TEXT("One that beat us waits till we are mended"), SlonkVisits::WhoComesBack(St->GetShips(), 8003.0, TEXT("Sol"), true, Rng));
	TestNotNull(TEXT("and then comes"), SlonkVisits::WhoComesBack(St->GetShips(), 8003.0, TEXT("Sol"), false, Rng));
	St->SpokenOf(TEXT("Fair Share")); TestNull(TEXT("and once"), SlonkVisits::WhoComesBack(St->GetShips(), 8003.0, TEXT("Sol"), false, Rng));

	// A ship comes out of the dark, is what was asked for, and passes the time of day.
	ASpaceTraffic* Traffic = M.World->SpawnActor<ASpaceTraffic>();
	AProceduralStarship* Friend = nullptr;
	for (int32 Try = 0; Try < 20 && !(Friend && FVector::Dist(Friend->HomeLocation, M.Us->GetActorLocation()) > 0.0 && Friend->PatrolRadiusCm < 2.0e7); ++Try) { Friend = Traffic->CallVisitor(*M.Us, Rng, nullptr, EStarshipClass::AndorianCruiser); }
	if (!TestNotNull(TEXT("Somebody comes"), Friend)) { return false; }
	TestTrue(TEXT("under a name of her own, at warp"), Friend->GetBuiltClass() == EStarshipClass::AndorianCruiser && !Friend->GetDisplayName().IsEmpty() && Friend->IsInWarp());
	const FShipMemory Again = *Back; AProceduralStarship* Known = Traffic->CallVisitor(*M.Us, Rng, &Again);
	TestTrue(TEXT("and one that we have met is who she was"), Known && Known->GetDisplayName() == TEXT("Fair Share") && Known->Seed == Raider->Seed && Known->GetBuiltClass() == EStarshipClass::OrionPirate);
	Friend->FitOut(); Friend->SetActorLocation(FVector(4.0e7, 0.0, 0.0)); Friend->RecallTo(FVector(4.0e7, 0.0, 0.0), 1.0e7); M.Ships.Add(Friend); M.Run(2.f);
	TestEqual(TEXT("A friend says good day"), M.Said(*Friend->GetDisplayName()), 1);
	M.Run(10.f); TestEqual(TEXT("once"), M.Said(*Friend->GetDisplayName()), 1);
	return true;
}
#endif
