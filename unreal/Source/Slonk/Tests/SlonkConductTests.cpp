// Slonk - other ships' captains, in real ships: shields and hull, a fight that is flown, a friend that comes, and what is remembered.
#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../SpaceVessel.h"
#include "../CrewRoster.h"
#include "../ShipConduct.h"
#include "../ShipSystemsComponent.h"
#include "../Standing.h"
#include "../StarshipPawn.h"
#include "../StarshipWeaponsComponent.h"
#include "../VesselDesign.h"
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
#endif
