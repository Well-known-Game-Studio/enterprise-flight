// Slonk - tests of the helm in a fight: what being thrown about is worth against those who fire at us, a world between us and them, the
// strongest shield to her, and getting out of it.
#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "SlonkHelmStage.h"
#include "../ContactWatch.h"
#include "../CornerDisplay.h"
#include "../GunAim.h"
#include "../Orders.h"
#include "../PhotonTorpedo.h"
#include "../PlanetBody.h"
#include "../ShipConduct.h"
#include "../StarshipWeaponsComponent.h"
#include "../WarpDriveComponent.h"
#include "EngineUtils.h"
#include "GameFramework/ProjectileMovementComponent.h"

#if WITH_DEV_AUTOMATION_TESTS

#ifndef SLONK_TEST_FLAGS
#define SLONK_TEST_FLAGS (EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
#endif

namespace SlonkFightHelm
{
	using namespace SlonkTest;
	using namespace SlonkOrders;
	using EPlace = AStarshipPawn::EHelmPlace;

	static bool HelmSaid(const AStarshipPawn& Us, const TCHAR* What) { for (const FBridgeLogEntry& L : Us.Systems->GetLog()) { if (L.Text.Contains(What)) { return true; } } return false; }

	/** A fight that is flown by both sides: they think, fly and fire, we are steered by the helm, and what is on its way comes on. */
	struct FFight : FHelmStage
	{
		TSet<APhotonTorpedo*> Known; int32 Launched = 0; bool bCanBeHurt = false, bTheyLie = false;
		FFight(const TCHAR* Name, float Wits) : FHelmStage(Name, 1.f) { World->bActorsInitialized = true; Us->Systems->WitsForTest = Wits; Us->EvadeSeedForTest(11); Shields(true); }
		void Shields(bool bUp) { Us->Systems->SetAlert(bUp ? EAlertState::Red : EAlertState::Green); Us->ShieldsForTest(bUp); }
		/** Somebody who fires on us, as she is in the middle of it. */
		AProceduralStarship* Foe(EStarshipClass Class, const TCHAR* Name, const FVector& Km, int32 Seed = 7)
		{
			AProceduralStarship* S = Add(Class, Name, Km, Seed); Hud->GetNavObjects(true); S->Tick(0.05f); Hit(S, 20.f); S->Tick(0.05f); return S;
		}
		void Go(float Seconds_, TFunctionRef<void()> Each = [] {}, float Dt = 1.f / 30.f)
		{
			for (float T = 0.f; T < Seconds_; T += Dt)
			{
				World->DeltaTimeSeconds = Dt; World->TimeSeconds += Dt; ++GFrameCounter; Seconds += Dt;
				for (AProceduralStarship* S : Ships) { if (IsValid(S) && !S->IsDying() && !bTheyLie) { S->Tick(Dt); } }
				for (TActorIterator<APhotonTorpedo> It(World); It; ++It)
				{
					APhotonTorpedo* P = *It; if (!IsValid(P)) { continue; }
					if (!Known.Contains(P)) { Known.Add(P); ++Launched; P->DispatchBeginPlay(); P->Movement->Activate(true); }
					P->Tick(Dt); if (IsValid(P)) { P->Movement->TickComponent(Dt, LEVELTICK_All, nullptr); }
				}
				Us->Movement->TickComponent(Dt, LEVELTICK_All, nullptr); Us->HelmForTest(Dt);
				// (To see what is fired at us, and not what becomes of us.)
				if (!bCanBeHurt) { for (int32 i = 0; i < 4; ++i) { Us->ShieldFacing[i] = Us->ShieldFacingMax[i]; } Us->HullIntegrity = 100.f; }
				Each();
			}
		}
	};
}
using namespace SlonkFightHelm;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkFightAimTest, "Slonk.Fight.Aim", SLONK_TEST_FLAGS)
bool FSlonkFightAimTest::RunTest(const FString&)
{
	// What her thrusters do is found out a moment late, whatever the clock's step is; and while they do nothing, or always the same, she is not missed.
	for (const float Dt : { 1.f / 120.f, 1.f / 30.f, 0.25f })
	{
		SlonkAim::FTrack Straight, Aside, Thrown; double Most = 0.0, Late = 0.0, Far = 0.0; FVector Jink = FVector::ZeroVector; int32 Leg = -1;
		for (float T = 0.f; T < 60.f; T += Dt)
		{
			if (const int32 Now = FMath::FloorToInt(T / 2.2f); Now != Leg) { Leg = Now; Jink = FVector(0.0, 0.0, Leg % 2 ? 2.5e4 : -2.5e4); }
			Straight.Follow(Dt, FVector::ZeroVector, 0.75); Aside.Follow(Dt, FVector(0.0, T > 5.f ? 2.5e4 : 0.0, 0.0), 0.75); Thrown.Follow(Dt, Jink, 0.75);
			Most = FMath::Max(Most, Straight.Off.Size()); if (T > 15.f) { Late = FMath::Max(Late, T > 25.f ? Aside.Off.Size() : 0.0); Far = FMath::Max(Far, Thrown.Off.Size()); }
		}
		AddInfo(FString::Printf(TEXT("Step %.3f s: left alone %.1f m out, shoved aside once %.1f m out 20 s later, thrown about %.0f m"), Dt, Most / 100.0, Late / 100.0, Far / 100.0));
		TestTrue(TEXT("Left alone she is not missed"), Most < 1.0); TestTrue(TEXT("Nor long after one shove"), Late < 500.0); TestTrue(TEXT("Thrown about she is"), Far > 1.2e4 && Far < 6.0e4);
	}
	// One that leaps is found again soon.
	SlonkAim::FTrack Leapt; Leapt.Follow(0.03f, FVector::ZeroVector, 0.75); double Out = 0.0; for (int32 i = 0; i < 600; ++i) { Leapt.Follow(0.033f, FVector(2.0e9, 0.0, 0.0), 0.75); Out = FMath::Max(Out, Leapt.Off.Size()); }
	TestTrue(*FString::Printf(TEXT("Found again (%.0f m at the most, %.1f m after 20 s)"), Out / 100.0, Leapt.Off.Size() / 100.0), Out <= SlonkAim::FTrack::MostOff + 1.0 && Leapt.Off.Size() < 500.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkFightWordsTest, "Slonk.Fight.Words", SLONK_TEST_FLAGS)
bool FSlonkFightWordsTest::RunTest(const FString&)
{
	FFight M(TEXT("SlonkFightWords"), 0.5f); AStarshipPawn& Us = *M.Us; APlanetBody* World = M.World->SpawnActor<APlanetBody>(FVector(0.0, 9.0e8, 0.0), FRotator::ZeroRotator); World->RadiusKm = 1500.f; World->PlanetName = TEXT("Vega Three"); AProceduralStarship* Hood = M.Add(EStarshipClass::Excelsior, TEXT("USS Hood"), FVector(0.0, -60.0, 0.0));
	FOrder O; M.Hud->GetNavObjects(true); const FString Its = Named(Us, World);
	TestEqual(TEXT("A world by its name, and not by what it is in the level"), UContactWatchComponent::Label(&Us, World), FString(TEXT("Vega Three")));
	// With nobody at us.
	TestFalse(TEXT("Nobody to get away from"), Why(Us, FOrder(TEXT("helm.away"))).IsEmpty()); TestFalse(TEXT("nor to hide from"), Why(Us, FOrder(TEXT("helm.screen"), World)).IsEmpty()); TestTrue(TEXT("but she may dance for practice"), Why(Us, FOrder(TEXT("helm.evade"))).IsEmpty());
	// (The key for it in the tactical corner, as text and as it is drawn: which order it gives, and whether it lies over any other.)
	auto Key = [&](bool bDrawn)
	{
		FCornerReadout R; if (bDrawn) { SlonkCorner::Draw(Us, ECornerTab::Tactical, R); } else { SlonkCorner::Read(Us, ECornerTab::Tactical, R); } TArray<FCornerCell> All = R.Things; for (const FCornerRow& W : R.Rows) { All.Append(W.Cells); }
		const FCornerCell* Its_ = All.FindByPredicate([](const FCornerCell& C) { return C.Text == TEXT("Evasive"); }); if (!Its_) { return FString(); }
		if (bDrawn) { for (const FCornerCell& C : All) { if (&C != Its_ && C.At.IsValid() && FSlateRect::DoRectanglesIntersect(C.At, Its_->At)) { return FString::Printf(TEXT("under %s"), *C.Text); } } }
		return Its_->Order.Id.ToString();
	};
	TestEqual(TEXT("No key for it with nobody at us"), Key(false) + Key(true), FString());
	AProceduralStarship* S = M.Foe(EStarshipClass::D7, TEXT("Qor'vath"), FVector(30.0, 0.0, 0.0)); M.Go(1.f); M.Hud->GetNavObjects(true);
	for (AActor* On : { (AActor*)nullptr, (AActor*)S })
	{
		Us.Weapons->LockedTarget = On; const TCHAR* const When = On ? TEXT("Locked on her") : TEXT("Locked on nobody"); TestEqual(*FString::Printf(TEXT("%s, the key"), When), Key(false), FString(TEXT("helm.evade"))); TestEqual(*FString::Printf(TEXT("%s, the drawn one"), When), Key(true), FString(TEXT("helm.evade")));
		Us.Evade(true); TestEqual(*FString::Printf(TEXT("%s and evading, the key"), When), Key(false) + Key(true), FString(TEXT("helm.settlehelm.settle"))); Us.Evade(false);
	}
	Us.Weapons->LockedTarget = nullptr;
	// (The watch has her on its list, and the display, as in a game.)
	for (int32 i = 0; i < 60; ++i) { Us.Watch->TickComponent(0.05f, LEVELTICK_All, nullptr); } M.Hud->GetNavObjects(true);
	if (!TestTrue(TEXT("She is at us"), Us.AllAtUs().Contains(S) && Us.WhoIsAtUs() == S && UContactWatchComponent::Has(&Us, S) && M.Hud->GetNavObjects().ContainsByPredicate([S](const FNavObject& X) { return X.Actor == S; }))) { return false; }
	struct FSaid { const TCHAR* Words; const TCHAR* Id; AActor* Of; double A; };
	for (const FSaid& X : { FSaid{ TEXT("Evasive maneuvers!"), TEXT("helm.evade"), nullptr, 0.0 }, { TEXT("Evasive manoeuvres"), TEXT("helm.evade"), nullptr, 0.0 }, { TEXT("Evasive"), TEXT("helm.evade"), nullptr, 0.0 }, { TEXT("Mr. Sulu, evasive action"), TEXT("helm.evade"), nullptr, 0.0 }, { TEXT("Take evasive action"), TEXT("helm.evade"), nullptr, 0.0 }, { TEXT("Helm, evasive pattern delta"), TEXT("helm.evade"), nullptr, 0.0 },
		{ TEXT("Throw off their aim"), TEXT("helm.evade"), nullptr, 0.0 }, { TEXT("Dodge them"), TEXT("helm.evade"), nullptr, 0.0 }, { TEXT("Stop evading"), TEXT("helm.settle"), nullptr, 0.0 }, { TEXT("Cease evasive maneuvers"), TEXT("helm.settle"), nullptr, 0.0 }, { TEXT("Secure from evasive maneuvers"), TEXT("helm.settle"), nullptr, 0.0 },
		{ TEXT("Put that planet between us"), TEXT("helm.screen"), World, 0.0 }, { TEXT("Put the planet between us and them"), TEXT("helm.screen"), World, 0.0 }, { TEXT("Keep that world between us and them"), TEXT("helm.screen"), World, 0.0 }, { TEXT("Keep that world between us and the enemy"), TEXT("helm.screen"), World, 0.0 }, { TEXT("Keep that world between us and the Klingons"), TEXT("helm.screen"), World, 0.0 }, { TEXT("Get behind that planet"), TEXT("helm.screen"), World, 0.0 }, { TEXT("Take us behind the planet"), TEXT("helm.screen"), World, 0.0 }, { TEXT("Hide behind the planet"), TEXT("helm.screen"), World, 0.0 },
		// (As the ear writes what it has heard.)
		{ TEXT("put the planet between"), TEXT("helm.screen"), World, 0.0 }, { TEXT("put the planet between us them"), TEXT("helm.screen"), World, 0.0 }, { TEXT("keep the planet between and the enemy"), TEXT("helm.screen"), World, 0.0 }, { TEXT("get us behind the planet"), TEXT("helm.screen"), World, 0.0 }, { TEXT("take cover behind the planet"), TEXT("helm.screen"), World, 0.0 },
		{ TEXT("Take cover"), TEXT("helm.screen"), World, 0.0 }, { TEXT("Take cover behind the planet"), TEXT("helm.screen"), World, 0.0 }, { TEXT("Put something between us and them"), TEXT("helm.screen"), World, 0.0 }, { TEXT("Get us out of their sight"), TEXT("helm.screen"), World, 0.0 },
		{ TEXT("Keep our strongest shield to her"), TEXT("helm.strong"), S, 0.0 }, { TEXT("Keep our strongest shields toward the enemy"), TEXT("helm.strong"), S, 0.0 }, { TEXT("Show them our best side"), TEXT("helm.strong"), S, 0.0 }, { TEXT("Strongest shield to them"), TEXT("helm.strong"), S, 0.0 }, { TEXT("Keep our weak side away from her"), TEXT("helm.strong"), S, 0.0 }, { TEXT("Keep our strongest shield to the Hood"), TEXT("helm.strong"), Hood, 0.0 },
		{ TEXT("Get us out of here!"), TEXT("helm.away"), nullptr, 0.0 }, { TEXT("Break off"), TEXT("helm.away"), nullptr, 0.0 }, { TEXT("Break off the attack"), TEXT("helm.away"), nullptr, 0.0 }, { TEXT("Retreat"), TEXT("helm.away"), nullptr, 0.0 }, { TEXT("Withdraw"), TEXT("helm.away"), nullptr, 0.0 }, { TEXT("Fall back"), TEXT("helm.away"), nullptr, 0.0 }, { TEXT("Get us out of here, warp six"), TEXT("helm.away"), nullptr, 6.0 }, { TEXT("Shake them off"), TEXT("helm.away"), nullptr, 0.0 }, { TEXT("Take us out of here"), TEXT("helm.away"), nullptr, 0.0 }, { TEXT("Let's get out of here"), TEXT("helm.away"), nullptr, 0.0 },
		// What these were before they still are.
		{ TEXT("Break off pursuit"), TEXT("helm.belay"), nullptr, 0.0 }, { TEXT("Get behind the Hood"), TEXT("helm.follow"), Hood, 0.0 }, { TEXT("Keep the Hood to starboard"), TEXT("helm.keep"), Hood, 90.0 }, { TEXT("Steady as she goes"), TEXT("helm.steady"), nullptr, 0.0 } })
	{
		FString No; TArray<FOrder> All; const bool bRead = ReadAll(Us, X.Words, All, &No); O = All.Num() > 0 ? All[0] : FOrder();
		TestTrue(*FString::Printf(TEXT("\"%s\" is %s (%s %s%s)"), X.Words, X.Id, *O.Id.ToString(), O.Of.IsValid() ? *Named(Us, O.Of.Get()) : TEXT("-"), *No), bRead && All.Num() == 1 && O.Is(X.Id) && O.Of == X.Of && (X.A == 0.0 || O.A == X.A));
	}
	// Two at once; and talk is no order.
	for (const TCHAR* Said : { TEXT("Evasive maneuvers, and keep our strongest shield to her"), TEXT("Shields up, evasive"), TEXT("Evasive! Fire phasers!") }) { TArray<FOrder> All; Us.Weapons->LockedTarget = S; TestTrue(*FString::Printf(TEXT("\"%s\" is two"), Said), ReadAll(Us, Said, All) && All.Num() == 2); } Us.Weapons->LockedTarget = nullptr;
	for (const TCHAR* Said : { TEXT("They're taking evasive action"), TEXT("He's evasive"), TEXT("Don't retreat"), TEXT("We can't get out of here"), TEXT("Is that moon between us?"), TEXT("Her strongest shield is forward"), TEXT("There's nothing between us"), TEXT("Was that evasive enough?") }) { TestFalse(*FString::Printf(TEXT("\"%s\" is talk"), Said), Read(Us, Said, O)); }
	// What is read back is what it was.
	for (const FOrder& X : { FOrder(TEXT("helm.evade")), FOrder(TEXT("helm.settle")), FOrder(TEXT("helm.screen"), World), FOrder(TEXT("helm.strong"), Hood), FOrder(TEXT("helm.away")), FOrder(TEXT("helm.away"), nullptr, 6.0) })
	{
		FOrder Back; const FString Said = Say(Us, X); TestTrue(*FString::Printf(TEXT("\"%s\" is what it was"), *Said), Read(Us, Said, Back) && Back == X);
	}
	// Several at once, as the ear and the hand write them; and a course is no number of a pattern.
	auto Ids = [&](const TCHAR* Said) { TArray<FOrder> All; FString Is; if (ReadAll(Us, Said, All)) { for (const FOrder& X : All) { Is += (Is.IsEmpty() ? TEXT("") : TEXT(" ")) + X.Id.ToString(); } } return Is; };
	struct FTwo { const TCHAR* Words; const TCHAR* Is; };
	for (const FTwo& X : { FTwo{ TEXT("Evasive, course 270"), TEXT("helm.evade helm.to") }, { TEXT("Evasive maneuvers, course 180"), TEXT("helm.evade helm.to") }, { TEXT("Evasive, course two seven zero"), TEXT("helm.evade helm.to") }, { TEXT("Evasive pattern delta 5"), TEXT("helm.evade") }, { TEXT("Evasive maneuvers, pattern omega"), TEXT("helm.evade") }, { TEXT("Evasive pattern 4"), TEXT("helm.evade") }, { TEXT("No more evasive"), TEXT("helm.settle") },
		{ TEXT("Put that planet between us and raise shields"), TEXT("helm.screen shields.up") }, { TEXT("Put that planet between us and the Klingons and raise shields"), TEXT("helm.screen shields.up") }, { TEXT("Let's retreat"), TEXT("helm.away") }, { TEXT("Retreat at warp six"), TEXT("helm.away") }, { TEXT("Take us out of range"), TEXT("helm.away") }, { TEXT("Could you get us out of here?"), TEXT("helm.away") }, { TEXT("Could you lose them?"), TEXT("helm.away") } })
	{
		TestEqual(*FString::Printf(TEXT("\"%s\""), X.Words), Ids(X.Words), FString(X.Is));
	}
	// What the other side is told to do, or our own people, is not done by the ship: with nobody on the channel, and with her on it.
	auto Runs = [&](const TCHAR* Said) { TArray<FOrder> All; ReadAll(Us, Said, All); return All.ContainsByPredicate([](const FOrder& X) { return X.Is(TEXT("helm.away")) || X.Is(TEXT("helm.screen")) || X.Is(TEXT("helm.evade")); }); };
	for (const bool bLine : { false, true })
	{
		M.Hud->OnChannel = bLine ? S : nullptr; Us.Weapons->LockedTarget = S; const TCHAR* const When = bLine ? TEXT("on the channel") : TEXT("nobody on it");
		for (const TCHAR* Said : { TEXT("Tell them to stand down and withdraw"), TEXT("Tell them to cease fire and withdraw"), TEXT("Order them to stand down and withdraw"), TEXT("Tell them to stand down and take evasive action"), TEXT("Stand down and withdraw"), TEXT("Will you withdraw?"), TEXT("Would you break off?"), TEXT("Security, fall back"), TEXT("Tell security to fall back"), TEXT("All hands, take cover"), TEXT("Everyone, take cover"), TEXT("Tell the crew to take cover"), TEXT("Fall back, security!"), TEXT("Take cover, everyone!"), TEXT("Take cover, all hands"), TEXT("Fall back security team"), TEXT("Hail them, withdraw"), TEXT("Security! Fall back!"), TEXT("All hands! Take cover!"), TEXT("Attention, all hands. Take cover."), TEXT("Security team. Fall back.") }) { TestFalse(*FString::Printf(TEXT("\"%s\", %s, is not for us"), Said, When), Runs(Said)); }
		if (bLine) { for (const TCHAR* Said : { TEXT("Will you break off the attack?"), TEXT("I want you to withdraw"), TEXT("Captain, withdraw"), TEXT("Break off, Captain"), TEXT("Commander, break off") }) { TestFalse(*FString::Printf(TEXT("\"%s\", %s, is not for us"), Said, When), Runs(Said)); } }
		for (const TCHAR* Said : { TEXT("Get us out of here"), TEXT("Retreat!"), TEXT("Break off"), TEXT("Take cover"), TEXT("Mr. Sulu, evasive maneuvers"), TEXT("Could you get us out of here?"), TEXT("Tell them to stand down. Evasive maneuvers!"), TEXT("Battle stations, all hands! Retreat!"), TEXT("Good work, everyone. Withdraw."), TEXT("Retreat! All hands to battle stations!"), TEXT("Hail them, evasive maneuvers!"), TEXT("Open a channel, take cover"), TEXT("Let's get out of here, people!"), TEXT("Let's get out of here, everyone!"), TEXT("Take cover behind that planet, everyone") }) { TestTrue(*FString::Printf(TEXT("\"%s\", %s, is"), Said, When), Runs(Said)); }
	}
	M.Hud->OnChannel = nullptr;
	// Behind a world "her" is who we hide from, and not the world; and to get behind her, when we follow somebody, is to follow her.
	auto Of = [&](const TCHAR* Said, const TCHAR* Id, const AActor* A) { TArray<FOrder> All; FString No; const bool bRead = ReadAll(Us, Said, All, &No); TestTrue(*FString::Printf(TEXT("\"%s\" is %s of %s (%s %s%s)"), Said, Id, *Named(Us, A), All.Num() > 0 ? *All[0].Id.ToString() : TEXT("-"), All.Num() > 0 && All[0].Of.IsValid() ? *Named(Us, All[0].Of.Get()) : TEXT("-"), *No), bRead && All.Num() == 1 && All[0].Is(Id) && All[0].Of == A); };
	Us.Weapons->LockedTarget = S; Give(Us, FOrder(TEXT("helm.screen"), World)); TestTrue(TEXT("In cover"), Us.GetPlace().Kind == EPlace::Screen);
	Of(TEXT("Put our nose on her"), TEXT("helm.nose"), S); Of(TEXT("Keep her to starboard"), TEXT("helm.keep"), S); Of(TEXT("Circle her"), TEXT("helm.circle"), S); Of(TEXT("Follow her"), TEXT("helm.follow"), S);
	// (But a distance that is kept from nobody in particular is from that, and "it" is what hides us.)
	for (const TCHAR* Said : { TEXT("Hold at 500 kilometers"), TEXT("Stay 500 kilometers off"), TEXT("Stay 500 kilometers from it") }) { Of(Said, TEXT("helm.range"), World); Hear(Us, Said); TestTrue(*FString::Printf(TEXT("\"%s\" leaves us in cover"), Said), Us.GetPlace().Kind == EPlace::Screen && Us.GetNoseOn() == World); }
	Of(TEXT("Keep it between us"), TEXT("helm.screen"), World); Of(TEXT("Stay 500 kilometers from her"), TEXT("helm.range"), S); Of(TEXT("Close to 2000 kilometers"), TEXT("helm.range"), S); for (const TCHAR* Said : { TEXT("Stay behind it"), TEXT("Keep us behind it") }) { Of(Said, TEXT("helm.screen"), World); }
	for (const TCHAR* Said : { TEXT("Take cover, and hold at 500 kilometers"), TEXT("Keep that planet between us and hold at 500 kilometers") })
	{
		Us.BelayComeAbout(); for (int32 k = 0; k < 2; ++k) { TArray<FOrder> All; TestTrue(*FString::Printf(TEXT("\"%s\", both of the world"), Said), ReadAll(Us, Said, All) && All.Num() == 2 && All[0].Of == World && All[1].Is(TEXT("helm.range")) && All[1].Of == World); Hear(Us, Said); TestTrue(TEXT("and in cover"), Us.GetPlace().Kind == EPlace::Screen); }
	}
	Us.BelayComeAbout(); Give(Us, FOrder(TEXT("helm.follow"), Hood)); TestTrue(TEXT("Following the Hood"), Us.GetPlace().Kind == EPlace::Behind); Of(TEXT("Get behind her"), TEXT("helm.follow"), S); Of(TEXT("Keep our strongest shield to her"), TEXT("helm.strong"), S); Us.BelayComeAbout();
	// Of two ships near by, the one that is at us is whom our shields are turned to.
	Us.Weapons->LockedTarget = nullptr; M.Hud->NavTarget = nullptr; M.Hud->GetNavObjects(true); Of(TEXT("Keep our strongest shield to her"), TEXT("helm.strong"), S);
	// "That station", as well as "that moon"; but of the two it is the world that hides us.
	{
		ASpaceStation* Base = M.World->SpawnActor<ASpaceStation>(FVector(0.0, -3.0e7, 0.0), FRotator::ZeroRotator); Base->VesselName = TEXT("Starbase 11"); Base->Health = Base->MaxHealth; M.Hud->GetNavObjects(true);
		Of(TEXT("Put that station between us"), TEXT("helm.screen"), Base); Of(TEXT("Get behind that station"), TEXT("helm.screen"), Base); Of(TEXT("Take cover"), TEXT("helm.screen"), World);
		const TArray<FOrder> Its_ = About(Us, Base); const int32 At = Its_.IndexOfByPredicate([](const FOrder& X) { return X.Is(TEXT("helm.screen")); }); TestTrue(*FString::Printf(TEXT("It is not what is offered first of a station (%d of %d)"), At, Its_.Num()), At > 0);
		TestTrue(TEXT("and it is said what it is worth"), Give(Us, FOrder(TEXT("helm.screen"), Base)) && HelmSaid(Us, TEXT("won't lose us behind it"))); Us.BelayComeAbout(); Base->Destroy(); M.Hud->GetNavObjects(true);
	}
	// By the mouse: in her list, and in the world's.
	M.Shields(false);
	auto Can = [&](AActor* A, const TCHAR* Id) { return About(Us, A).ContainsByPredicate([Id](const FOrder& X) { return X.Is(Id); }); };
	TestTrue(TEXT("In the enemy's list"), Can(S, TEXT("helm.evade")) && Can(S, TEXT("helm.away")) && !Can(S, TEXT("helm.strong"))); TestFalse(TEXT("but not in a friend's"), Can(Hood, TEXT("helm.evade")) || Can(Hood, TEXT("helm.away"))); TestTrue(TEXT("The world's"), Can(World, TEXT("helm.screen")));
	M.Shields(true); TestTrue(TEXT("With the shields up there is a strongest"), Can(S, TEXT("helm.strong")));
	Give(Us, FOrder(TEXT("helm.evade"))); TestTrue(TEXT("and it can be stopped"), Us.IsEvading() && Can(S, TEXT("helm.settle")) && !Can(S, TEXT("helm.evade")));
	TestTrue(TEXT("Steady"), Hear(Us, TEXT("Steady as she goes")) && !Us.IsEvading()); Give(Us, FOrder(TEXT("helm.evade"))); TestTrue(TEXT("Belayed"), Hear(Us, TEXT("Belay that")) && !Us.IsEvading()); Give(Us, FOrder(TEXT("helm.evade"))); TestTrue(TEXT("All stop"), Hear(Us, TEXT("All stop")) && !Us.IsEvading());
	// A course goes on under it, and a turn does not end it.
	Give(Us, FOrder(TEXT("helm.evade"))); Hear(Us, TEXT("Forty degrees to port")); Hear(Us, TEXT("Ahead one quarter")); TestTrue(*(TEXT("Turning, ") + Its), Us.IsEvading() && Us.IsComingAbout());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkFightEvadeTest, "Slonk.Fight.Evade", SLONK_TEST_FLAGS)
bool FSlonkFightEvadeTest::RunTest(const FString&)
{
	// What it is worth: by who has the helm, and against whom.
	struct FCase { EStarshipClass Class; const TCHAR* Name; float Wits; bool bEvades; float Throttle, Rudder = 0.f; };
	struct FGot { double On = 0.0, Wide = 0.0, Track = 0.0; double Share() const { return On + Wide > 0.0 ? On / (On + Wide) : -1.0; } };
	auto Fight = [&](const FCase& C, int32 Seed) -> FGot
	{
		FFight M(TEXT("SlonkFightEvade"), C.Wits); M.Us->EvadeSeedForTest(Seed * 17 + 3); M.Us->Movement->SetThrottle(C.Throttle); AProceduralStarship* S = M.Foe(C.Class, C.Name, FVector(12.0, 3.0, 1.0), Seed);
		if (C.bEvades) { M.Us->Evade(true); } FGot Got; const FVector From = M.Us->GetActorLocation(); const FVector Way = M.Us->GetActorForwardVector();
		M.Go(90.f, [&] { if (C.Rudder != 0.f) { M.Us->Movement->SetSteeringInput(0.f, C.Rudder, 0.f); } Got.Track = FMath::Max(Got.Track, FVector::VectorPlaneProject(M.Us->GetActorLocation() - From, Way).Size() / 1.0e5); });
		Got.On = S->Conduct->GetOnUs(); Got.Wide = S->Conduct->GetWide();
		if (C.bEvades) { TestTrue(*FString::Printf(TEXT("%s: still at it, and on an even keel (%.1f degrees)"), C.Name, FMath::Abs(M.Us->GetActorRotation().Roll)), M.Us->IsEvading() && FMath::Abs(M.Us->GetActorRotation().Roll) < 20.0); }
		return Got;
	};
	auto Mean = [&](const FCase& C) { FGot All; for (int32 k = 0; k < 3; ++k) { const FGot G = Fight(C, 7 + k); All.On += G.On; All.Wide += G.Wide; All.Track = FMath::Max(All.Track, G.Track); } AddInfo(FString::Printf(TEXT("%s, wits %.1f, %s: on us %.1f s, wide %.1f s (%.0f%% hits); %.1f km off the line"), C.Name, C.Wits, C.bEvades ? TEXT("evasive") : TEXT("steady"), All.On, All.Wide, All.Share() * 100.0, All.Track)); return All; };
	const FGot Still = Mean({ EStarshipClass::D7, TEXT("D7"), 1.f, false, 0.f });
	TestTrue(TEXT("Lying still she is hit by all of it"), Still.On > 10.0 && Still.Wide == 0.0);
	// Nor does any turn help, or any speed, for that is on their plot.
	const FGot Round = Mean({ EStarshipClass::D7, TEXT("D7, in a hard turn"), 1.f, false, 0.03f, 0.8f }); TestTrue(TEXT("In a hard turn she is hit by all of it as well"), Round.On > 5.0 && Round.Wide == 0.0);
	double Was = 1.01; for (const float Wits : { 0.f, 0.5f, 1.f }) { const FGot G = Mean({ EStarshipClass::D7, TEXT("D7"), Wits, true, 0.f }); TestTrue(*FString::Printf(TEXT("Wits %.1f: %.0f%% of it hits"), Wits, G.Share() * 100.0), G.On + G.Wide > 10.0 && G.Share() < Was && G.Share() > 0.2); TestTrue(TEXT("and she keeps near her course"), G.Track < 3.0); Was = G.Share(); }
	TestTrue(*FString::Printf(TEXT("The best of them halves it (%.0f%%)"), Was * 100.0), Was < 0.65);
	// Of others.
	Mean({ EStarshipClass::Ktinga, TEXT("K't'inga"), 1.f, true, 0.f });
	// Nobody at us: she steadies of herself, and says so; a hand on the thrusters is the captain's.
	{
		FFight M(TEXT("SlonkFightAlone"), 1.f); M.Us->Evade(true); double Leaned = 0.0; M.Go(10.f, [&] { Leaned = FMath::Max(Leaned, FMath::Abs(M.Us->GetActorRotation().Roll)); }); TestTrue(TEXT("For a while she goes on"), M.Us->IsEvading() && !M.Us->Movement->Velocity.IsNearlyZero(1.0e3));
		M.Us->HandOnHelm(FVector::ZeroVector, 0.f, true); M.Go(0.1f); TestTrue(TEXT("With a hand on the thrusters they are left alone"), M.Us->Movement->Jink.IsZero());
		M.Go(12.f); TestTrue(TEXT("and then she is steadied"), !M.Us->IsEvading() && HelmSaid(*M.Us, TEXT("Steadying her"))); M.Go(3.f); TestTrue(*FString::Printf(TEXT("and lies still (%.0f m/s), level (%.1f)"), M.Us->Movement->Velocity.Size() / 100.0, M.Us->GetActorRotation().Roll), M.Us->Movement->Velocity.Size() < 200.0 && FMath::Abs(M.Us->GetActorRotation().Roll) < 2.0); TestTrue(*FString::Printf(TEXT("after she had leaned into it (%.1f)"), Leaned), Leaned > 4.0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkFightTorpedoTest, "Slonk.Fight.Torpedoes", SLONK_TEST_FLAGS)
bool FSlonkFightTorpedoTest::RunTest(const FString&)
{
	// Of so many that are fired at us, how many lose her; and steady, none.
	for (const float Wits : { -1.f, 0.f, 1.f })
	{
		FFight M(TEXT("SlonkFightTorpedo"), FMath::Max(Wits, 0.f)); AProceduralStarship* S = M.Foe(EStarshipClass::D7, TEXT("Qor'vath"), FVector(15.0, 0.0, 0.0)); if (Wits >= 0.f) { M.Us->Evade(true); } int32 N = 0, Struck = 0, Shaken = 0; constexpr int32 Num = 40; int32 After = 0;
		for (; N < Num; ++N)
		{
			FActorSpawnParameters P; P.Owner = S; const FVector Dir = FRotator(N * 7.0, N * 77.0, 0.0).Vector(); APhotonTorpedo* T = M.World->SpawnActor<APhotonTorpedo>(M.Us->GetActorLocation() + Dir * 1.0e5, (-Dir).Rotation(), P); T->Launch(-Dir, 0.0, M.Us, -Dir);
			TWeakObjectPtr<APhotonTorpedo> Its = T; bool bLost = false; for (int32 k = 0; k < 40 && Its.IsValid(); ++k) { M.Go(0.2f); bLost |= Its.IsValid() && Its->GetSeekTarget() != M.Us; if (bLost) { break; } }
			// (Lost, it goes on: by her, or into her after all.)
			const int32 Said = M.Us->GetEvading().Shaken; if (bLost) { M.Go(2.5f); if (!Its.IsValid()) { ++After; } TestTrue(TEXT("Counted when it has gone by, and not if it has not"), (M.Us->GetEvading().Shaken > Said) == Its.IsValid()); }
			(bLost ? Shaken : Struck) += 1; if (Its.IsValid()) { Its->Destroy(); }
		}
		AddInfo(FString::Printf(TEXT("%s: %d of %d lost her, and %d of those struck her all the same"), Wits < 0.f ? TEXT("Steady") : Wits > 0.5f ? TEXT("An ace") : TEXT("A novice"), Shaken, Num, After));
		TestTrue(TEXT("Hardly one that has lost her strikes her"), After <= FMath::CeilToInt(Shaken * 0.15));
		TestTrue(TEXT("As many as it should be"), Wits < 0.f ? Shaken == 0 : Wits > 0.5f ? Shaken > Num * 0.45 && Shaken < Num * 0.85 : Shaken < Num * 0.35); if (Wits > 0.5f) { TestTrue(TEXT("The helm says so"), HelmSaid(*M.Us, TEXT("torpedo's lost us"))); }
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkFightScreenTest, "Slonk.Fight.Screen", SLONK_TEST_FLAGS)
bool FSlonkFightScreenTest::RunTest(const FString&)
{
	// (None smaller than a world is made: what she would run into stays as large as that.)
	struct FCase { const TCHAR* Name; float RadiusKm; double OffKm; FVector Foe; float Wits = 1.f; };
	for (const FCase& C : { FCase{ TEXT("A moon near by"), 700.f, 1600.0, FVector(-14.0, 4.0, 0.0) }, FCase{ TEXT("The same, with a novice"), 700.f, 1600.0, FVector(-14.0, 4.0, 0.0), 0.f }, FCase{ TEXT("A moon off to one side"), 1700.f, 6000.0, FVector(12.0, 3.0, 2.0) }, FCase{ TEXT("A world, far off"), 6000.f, 60000.0, FVector(-10.0, -3.0, 0.0) } })
	{
		FFight M(TEXT("SlonkFightScreen"), C.Wits); APlanetBody* World = M.World->SpawnActor<APlanetBody>(FVector(C.OffKm * 0.8, C.OffKm * 0.6, 0.0) * 1.0e5, FRotator::ZeroRotator); World->RadiusKm = C.RadiusKm; AProceduralStarship* S = M.Foe(EStarshipClass::D7, TEXT("Qor'vath"), C.Foe); M.Hud->GetNavObjects(true);
		if (!TestTrue(*FString::Printf(TEXT("%s: given"), C.Name), Hear(*M.Us, TEXT("Take cover")) && M.Us->GetPlace().Kind == EPlace::Screen)) { continue; }
		float There = -1.f, Hid = 0.f, Lost = -1.f; double Nearest = 1.0e30, Under = 1.0e30, Most = 0.0, Fired = 0.0; M.Seconds = 0.f; FString Trace, Had; float Next = 0.f; double Round = 0.0; FVector Was = M.Us->GetActorLocation() - World->GetActorLocation();
		M.Go(300.f, [&]
		{
			if (Lost >= 0.f) { return; }
			const double R = World->GetRadiusCm(); Nearest = FMath::Min(Nearest, FVector::Dist(M.Us->GetActorLocation(), World->GetActorLocation()) / R); Under = FMath::Min(Under, FVector::Dist(S->GetActorLocation(), World->GetActorLocation()) / R); Most = FMath::Max(Most, M.Us->Movement->Velocity.Size() / 1.0e5);
			{ const FVector Now = M.Us->GetActorLocation() - World->GetActorLocation(); Round += FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(Now.GetSafeNormal(), Was.GetSafeNormal()), -1.0, 1.0))); Was = Now; }
			if (const FString Is = M.Us->GetPlace().Kind != EPlace::Screen ? FString(TEXT("no order")) : M.Us->GetPlace().bWaits ? FString(TEXT("waits")) : FString(); Is != Had) { Had = Is; Trace += FString::Printf(TEXT(" [%.1fs %s: %s]"), M.Seconds, Is.IsEmpty() ? TEXT("goes on") : *Is, M.Us->Systems->GetLog().Num() > 0 ? *M.Us->Systems->GetLog().Last().Text : TEXT("")); }
			if (There < 0.f && M.Us->GetPlace().bThere) { There = M.Seconds; Fired = S->Conduct->GetOnUs(); }
			const bool bHid = UShipConductComponent::WorldBetween(*M.World, S->GetActorLocation(), M.Us->GetActorLocation()) != nullptr; if (bHid && There >= 0.f) { Hid += 1.f / 30.f; }
			if (M.Mood(S) != EMood::Fighting) { Lost = M.Seconds; }
			if (M.Seconds >= Next) { Next += M.Seconds < 20.f ? 2.f : 10.f; Trace += FString::Printf(TEXT(" %.0fs:%.0f km/s, round %.0f, she %.0f km off, %.2fR/%.2fR%s;"), M.Seconds, M.Us->Movement->Velocity.Size() / 1.0e5, Round, M.Km(S), FVector::Dist(M.Us->GetActorLocation(), World->GetActorLocation()) / R, FVector::Dist(S->GetActorLocation(), World->GetActorLocation()) / R, bHid ? TEXT("*") : TEXT("")); }
		});
		AddInfo(FString::Printf(TEXT("%s: behind it after %.0f s, hidden for %.0f s from then on; she gave it up after %.0f; no nearer than %.2f radii (she %.2f); up to %.0f km/s; on us %.1f s, %.1f of it before we were there;%s"), C.Name, There, Hid, Lost, Nearest, Under, Most, S->Conduct->GetOnUs(), Fired, *Trace));
		TestTrue(TEXT("There in good time"), There > 0.f && There < 150.f); TestTrue(TEXT("Not into it"), Nearest > 1.05); TestTrue(TEXT("nor she"), Under > 1.0); TestTrue(TEXT("Hidden for nearly all of it from then on"), Hid > 0.9f * ((Lost >= 0.f ? Lost : 300.f) - There)); TestTrue(TEXT("and hardly fired at"), S->Conduct->GetOnUs() - Fired < 2.0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkFightCoverTest, "Slonk.Fight.Cover", SLONK_TEST_FLAGS)
bool FSlonkFightCoverTest::RunTest(const FString&)
{
	// One who is behind a world from us has not lost us while another with her sees us; and when he does not either, she has.
	{
		FFight M(TEXT("SlonkFightMates"), 0.5f); M.Us->Movement->SetThrottle(0.0); APlanetBody* World = M.World->SpawnActor<APlanetBody>(FVector(2.0e8, 0.0, 0.0), FRotator::ZeroRotator); World->RadiusKm = 1000.f;
		AProceduralStarship* Far = M.Foe(EStarshipClass::D7, TEXT("Qor'vath"), FVector(20.0, 0.0, 0.0)); AProceduralStarship* Near = M.Foe(EStarshipClass::D7, TEXT("Hov'ruk"), FVector(-20.0, 0.0, 0.0), 8); M.Go(1.f);
		const FVector Behind(4.0e8, 1.0e6, 0.0); FVector At(-3.0e6, 0.0, 0.0); float Most = 0.f;
		M.Go(60.f, [&] { Far->SetActorLocation(Behind); Near->SetActorLocation(At); Most = FMath::Max(Most, Far->Conduct->GetBlindFor()); });
		TestTrue(*FString::Printf(TEXT("She is told where we are (blind for %.1f s at the most)"), Most), Most < 1.f && M.Mood(Far) == EMood::Fighting);
		// (He is gone: then there is nobody to tell her.)
		Near->Destroy(); M.Ships.Remove(Near); Most = 0.f; M.Go(50.f, [&] { Far->SetActorLocation(Behind); Most = FMath::Max(Most, Far->Conduct->GetBlindFor()); });
		TestTrue(*FString::Printf(TEXT("Alone she loses us (blind for %.0f s)"), Most), Most > 5.f && M.Mood(Far) != EMood::Fighting);
	}
	// Near enough that she would never give it up for the distance, it is for the world that is between us that she does; and a mate who sees us, but is done with the fight, does not help her.
	for (const bool bMate : { false, true })
	{
		FFight M(TEXT("SlonkFightBlind"), 0.5f); M.Us->Movement->SetThrottle(0.0); APlanetBody* World = M.World->SpawnActor<APlanetBody>(FVector(3.5e7, 0.0, 0.0), FRotator::ZeroRotator); World->RadiusKm = 150.f;
		AProceduralStarship* Far = M.Foe(EStarshipClass::D7, TEXT("Qor'vath"), FVector(20.0, 0.0, 0.0)); AProceduralStarship* Near = bMate ? M.Foe(EStarshipClass::D7, TEXT("Hov'ruk"), FVector(-20.0, 0.0, 0.0), 8) : nullptr; M.Go(1.f);
		if (Near) { Near->Health = Near->MaxHealth * 0.1f; M.Go(3.f, [&] { Near->SetActorLocation(FVector(-3.0e6, 0.0, 0.0)); }); AddInfo(FString::Printf(TEXT("The mate is in mood %d"), (int32)M.Mood(Near))); TestTrue(TEXT("The mate has had enough"), M.Mood(Near) == EMood::Leaving || M.Mood(Near) == EMood::Yielded); }
		const FVector Behind(7.0e7, 1.0e5, 0.0); const double FarOff = Far->Conduct->GetMind().GetNature().FarCm(); float Gave = -1.f, Blind = 0.f; M.Seconds = 0.f;
		M.Go(70.f, [&] { Far->SetActorLocation(Behind); if (Near) { Near->SetActorLocation(FVector(-3.0e6, 0.0, 0.0)); } if (Gave < 0.f) { Blind = FMath::Max(Blind, Far->Conduct->GetBlindFor()); if (M.Mood(Far) != EMood::Fighting) { Gave = M.Seconds; } } });
		TestTrue(*FString::Printf(TEXT("%s: %.0f km off, of the %.0f that are far; blind for %.0f s, she gives it up after %.0f"), bMate ? TEXT("With a mate who is leaving") : TEXT("Alone"), M.Km(Far), FarOff / 1.0e5, Blind, Gave), M.Km(Far) * 1.0e5 < FarOff && Blind > 40.f && Gave > 40.f && Gave < 55.f);
	}
	// Hidden from one who makes peace we have not been lost.
	{
		FFight M(TEXT("SlonkFightPeace"), 0.5f); APlanetBody* World = M.World->SpawnActor<APlanetBody>(FVector(1.0e8, 0.0, 0.0), FRotator::ZeroRotator); World->RadiusKm = 700.f; AProceduralStarship* S = M.Foe(EStarshipClass::D7, TEXT("Qor'vath"), FVector(20.0, 0.0, 0.0)); M.Hud->GetNavObjects(true); M.Go(0.5f);
		TestTrue(TEXT("Take cover"), Hear(*M.Us, TEXT("Take cover")) && M.Us->GetPlace().Kind == EPlace::Screen); auto Far = [&] { S->SetActorLocation(FVector(2.0e8, 1.0e5, 0.0)); }; M.Go(1.f, Far); TestTrue(TEXT("She takes our peace"), S->Conduct->Hail(SlonkMind::EHail::Peace, 0.f, 1.f)); M.Go(6.f, Far);
		TestTrue(TEXT("Nobody after us, and not that she has lost us"), M.Us->GetPlace().Kind == EPlace::None && HelmSaid(*M.Us, TEXT("nobody after us any more")) && !HelmSaid(*M.Us, TEXT("lost us")));
	}
	// Two who have both been left behind in the open do not keep each other at it.
	{
		FFight M(TEXT("SlonkFightOutrun"), 0.5f); AProceduralStarship* Both[] = { M.Foe(EStarshipClass::D7, TEXT("Qor'vath"), FVector(20.0, 0.0, 0.0)), M.Foe(EStarshipClass::D7, TEXT("Hov'ruk"), FVector(-20.0, 0.0, 0.0), 8) }; M.Go(1.f); float Gave = -1.f; M.Seconds = 0.f;
		M.Go(60.f, [&] { for (int32 i = 0; i < 2; ++i) { Both[i]->SetActorLocation(FVector(1.5e8, 3.0e6 * i, 0.0)); } if (Gave < 0.f && M.Mood(Both[0]) != EMood::Fighting && M.Mood(Both[1]) != EMood::Fighting) { Gave = M.Seconds; } });
		TestTrue(*FString::Printf(TEXT("Both have given it up after %.0f s"), Gave), Gave > 10.f && Gave < 55.f);
	}
	// With her engines gone she creeps round it.
	double Goes[2] = { 0.0, 0.0 };
	for (const bool bEngines : { true, false })
	{
		FFight M(TEXT("SlonkFightAdrift"), 0.5f); APlanetBody* World = M.World->SpawnActor<APlanetBody>(FVector(2.0e8, 0.0, 0.0), FRotator::ZeroRotator); World->RadiusKm = 1000.f; AProceduralStarship* S = M.Foe(EStarshipClass::D7, TEXT("Qor'vath"), FVector(20.0, 0.0, 0.0)); M.Go(1.f);
		// (Her hull is not made here, and her sections are made from that.)
		using SlonkSectors::ESystem; S->Sectors.Sites = { SlonkSectors::FSector{ TEXT("Port drive"), ESystem::Drive, FVector(-500.0, 0.0, 0.0), 100.0 }, SlonkSectors::FSector{ TEXT("Fore bank"), ESystem::Beam, FVector(500.0, 0.0, 0.0), 100.0 }, SlonkSectors::FSector{ TEXT("Fore tube"), ESystem::Launcher, FVector(500.0, 0.0, -50.0), 100.0 } }; S->Sectors.Sites[0].Integrity = bEngines ? 1.f : 0.f; TestEqual(TEXT("Engines"), S->HasDrive(), bEngines); S->SetActorLocation(FVector(4.0e8, 1.0e6, 0.0)); S->SetVelocityOf(FVector::ZeroVector); const FVector From = S->GetActorLocation();
		// (For as long as the other is still on her way down to where she goes round.)
		M.Go(3.f); Goes[bEngines ? 0 : 1] = FVector::Dist(From, S->GetActorLocation()) / 1.0e5;
	}
	TestTrue(*FString::Printf(TEXT("She has gone %.0f km with her engines, and %.0f without"), Goes[0], Goes[1]), Goes[0] > 300.0 && Goes[1] < Goes[0] * 0.25);
	// It ends for what it ends for: destroyed, she has not lost us.
	{
		FFight M(TEXT("SlonkFightGone"), 1.f); APlanetBody* World = M.World->SpawnActor<APlanetBody>(FVector(1.3e8, 0.9e8, 0.0), FRotator::ZeroRotator); World->RadiusKm = 700.f; AProceduralStarship* S = M.Foe(EStarshipClass::D7, TEXT("Qor'vath"), FVector(-14.0, 4.0, 0.0)); M.Hud->GetNavObjects(true); TestTrue(TEXT("Given"), Hear(*M.Us, TEXT("Take cover"))); M.Go(3.f);
		S->Destroy(); M.Ships.Remove(S); M.Go(6.f); TestTrue(TEXT("Nobody after us, and nobody who has lost us"), M.Us->GetPlace().Kind == EPlace::None && HelmSaid(*M.Us, TEXT("nobody after us any more")) && !HelmSaid(*M.Us, TEXT("lost us"))); TestTrue(TEXT("and no way on her"), FMath::IsNearlyZero(M.Us->Movement->Throttle, 1.0e-4));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkFightOrbitTest, "Slonk.Fight.Orbit", SLONK_TEST_FLAGS)
bool FSlonkFightOrbitTest::RunTest(const FString&)
{
	// In an orbit she is thrown about within it, and not let go of with her nose on the world.
	for (const double Throttle : { 0.0, 0.1, 0.3 })
	{
		FFight M(TEXT("SlonkFightOrbit"), 1.f); AStarshipPawn& Us = *M.Us; APlanetBody* World = M.World->SpawnActor<APlanetBody>(FVector(0.0, 6.5e8, 0.0), FRotator::ZeroRotator); World->RadiusKm = 6000.f; M.Hud->GetNavObjects(true); M.Hud->NavTarget = World; Us.SetOrbitHold(true); Us.Movement->SetThrottle(Throttle);
		if (!TestTrue(TEXT("In orbit"), Us.Movement->bOrbitHold && Us.Movement->OrbitBody == World)) { continue; } M.Hud->NavTarget = nullptr; M.Go(5.f);
		AProceduralStarship* S = M.Foe(EStarshipClass::D7, TEXT("Qor'vath"), (Us.GetActorLocation() + FVector(1.2e6, 2.0e5, 0.0)) / 1.0e5); M.bTheyLie = Throttle > 0.0; M.Go(0.5f);
		auto High = [&] { return FVector::Dist(Us.GetActorLocation(), World->GetActorLocation()) - World->GetRadiusCm(); }; const double Was = High(); double Least = Was, Most = Was, Thrown = 0.0;
		TestTrue(TEXT("Given"), Hear(Us, TEXT("Evasive maneuvers")) && Us.IsEvading() && HelmSaid(Us, TEXT("hold our orbit")));
		Us.HandOnHelm(FVector::ZeroVector, 0.f, true); M.Go(0.4f); TestFalse(TEXT("With a hand on the thrusters as well"), Us.Movement->Jink.IsZero());
		M.Go(Throttle > 0.0 ? 30.f : 90.f, [&] { Least = FMath::Min(Least, High()); Most = FMath::Max(Most, High()); Thrown = FMath::Max(Thrown, Us.Movement->Thrown.Size()); });
		AddInfo(FString::Printf(TEXT("Throttle %.1f: %.1f km up, then %.1f to %.1f; thrown at up to %.0f m/s; on us %.1f s, wide %.1f s"), Throttle, Was / 1.0e5, Least / 1.0e5, Most / 1.0e5, Thrown / 100.0, S->Conduct->GetOnUs(), S->Conduct->GetWide()));
		TestTrue(TEXT("Still in it, and still at it"), Us.Movement->bOrbitHold && Us.IsEvading()); TestTrue(TEXT("as high as she was, near enough"), Least > Was - 3.0e5 && Most < Was + 3.0e5); TestTrue(TEXT("Thrown about"), Thrown > 1.0e4); if (Throttle == 0.0) { TestTrue(TEXT("and some of it goes wide"), S->Conduct->GetWide() > 5.0); }
		// To turn our best side to her she has to be let go of; but then she lies still.
		M.Hud->GetNavObjects(true); TestTrue(TEXT("Our best side"), Give(Us, FOrder(TEXT("helm.strong"), S)) && !Us.Movement->bOrbitHold && HelmSaid(Us, TEXT("Breaking orbit"))); Us.Evade(false); const double Then = High(); M.Go(15.f); TestTrue(*FString::Printf(TEXT("she does not go down (%.1f km)"), (High() - Then) / 1.0e5), FMath::Abs(High() - Then) < 5.0e5 && FMath::IsNearlyZero(Us.Movement->Throttle, 1.0e-4));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkFightStrongTest, "Slonk.Fight.StrongSide", SLONK_TEST_FLAGS)
bool FSlonkFightStrongTest::RunTest(const FString&)
{
	FFight M(TEXT("SlonkFightStrong"), 1.f); AProceduralStarship* S = M.Foe(EStarshipClass::D7, TEXT("Qor'vath"), FVector(12.0, 2.0, 0.0)); AStarshipPawn& Us = *M.Us; M.bCanBeHurt = true;
	auto Set = [&](float Fore, float Aft, float Port, float Starboard) { const float All[4] = { Fore, Aft, Port, Starboard }; for (int32 i = 0; i < 4; ++i) { Us.ShieldFacing[i] = Us.ShieldFacingMax[i] * All[i]; } };
	Set(0.2f, 0.3f, 1.f, 0.4f); TestEqual(TEXT("Port is the strongest"), Us.StrongestTo(S), 2);
	if (!TestTrue(TEXT("Given"), Hear(Us, TEXT("Keep our strongest shield to her")) && Us.GetPlace().bStrong)) { return false; }
	TestTrue(TEXT("and said"), HelmSaid(Us, TEXT("the port shield to")));
	double To = 0.0, All = 0.0; M.Go(40.f, [&] { Set(0.2f, 0.3f, 1.f, 0.4f); if (M.Seconds > 12.f) { All += 1.0; To += Us.ShieldFacingOf(S->GetActorLocation()) == 2 ? 1.0 : 0.0; } });
	TestTrue(*FString::Printf(TEXT("It is to her for %.0f%% of the time"), To / All * 100.0), To / All > 0.75); TestTrue(TEXT("with no way put on her"), FMath::IsNearlyZero(Us.Movement->Throttle, 1.0e-4));
	// That one is beaten down, and there is a better.
	M.Seconds = 0.f; To = All = 0.0; M.Go(40.f, [&] { Set(0.2f, 0.3f, 0.3f, 0.9f); if (M.Seconds > 15.f) { All += 1.0; To += Us.ShieldFacingOf(S->GetActorLocation()) == 3 ? 1.0 : 0.0; } });
	TestTrue(*FString::Printf(TEXT("Then it is the other (%.0f%%)"), To / All * 100.0), Us.GetPlace().bStrong && To / All > 0.75);
	// (It is not her place to starboard that we keep, though it is there that she is.)
	{ FString Words; for (const FOrder& X : { FOrder(TEXT("helm.keep"), S, 90.0) }) { Words = Why(Us, X); } TestTrue(*FString::Printf(TEXT("To keep her to starboard is another order (%s)"), *Words), Words.IsEmpty()); }
	// The captain's speed is the captain's.
	Hear(Us, TEXT("Ahead two percent")); M.Go(5.f, [&] { Set(0.2f, 0.3f, 0.3f, 0.9f); }); TestTrue(*FString::Printf(TEXT("She keeps to it under way (%.3f)"), Us.Movement->Throttle), FMath::IsNearlyEqual(Us.Movement->Throttle, 0.02, 1.0e-4) && Us.GetPlace().bStrong);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkFightAwayTest, "Slonk.Fight.Away", SLONK_TEST_FLAGS)
bool FSlonkFightAwayTest::RunTest(const FString&)
{
	// Away from her, and to warp as soon as we are round; not into the world that is behind us.
	for (const bool bWorld : { false, true })
	{
		FFight M(TEXT("SlonkFightAway"), 0.5f); AStarshipPawn& Us = *M.Us; APlanetBody* World = bWorld ? M.World->SpawnActor<APlanetBody>(FVector(-9.0e8, 0.0, 0.0), FRotator::ZeroRotator) : nullptr; if (World) { World->RadiusKm = 5000.f; } AProceduralStarship* S = M.Foe(EStarshipClass::D7, TEXT("Qor'vath"), FVector(12.0, 1.0, 0.0)); M.bTheyLie = true; M.Go(2.f); M.Hud->GetNavObjects(true);
		if (!TestTrue(TEXT("Given"), Hear(Us, TEXT("Get us out of here, warp six")) && Us.IsBreakingOff())) { continue; }
		TestTrue(TEXT("and said"), HelmSaid(Us, TEXT("Breaking off, aye. Warp 6"))); const FVector Straight = (Us.GetActorLocation() - S->GetActorLocation()).GetSafeNormal(); M.Seconds = 0.f; while (!Us.WarpDrive->IsWarpEngaged() && M.Seconds < 60.f) { M.Go(0.1f); }
		const double Off = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(Us.GetActorForwardVector(), Straight), -1.0, 1.0))); AddInfo(FString::Printf(TEXT("%s: to warp after %.1f s, %.0f degrees from straight away"), bWorld ? TEXT("With a world behind us") : TEXT("In the open"), M.Seconds, Off));
		TestTrue(TEXT("To warp"), Us.WarpDrive->IsWarpEngaged() && M.Seconds < 30.f); TestTrue(TEXT("At the captain's factor"), FMath::IsNearlyEqual(Us.WarpDrive->WarpFactor, 6.f, 0.01f)); TestTrue(TEXT("Away from her"), bWorld ? Off > 20.0 && Off < 100.0 : Off < 8.0);
		if (World) { const FVector To = World->GetActorLocation() - Us.GetActorLocation(); const double T = FVector::DotProduct(To, Us.GetActorForwardVector()); TestTrue(TEXT("Past the world"), T < 0.0 || FMath::Sqrt(To.SizeSquared() - T * T) > World->GetRadiusCm() * 1.2); }
	}
	// From low over the ground it is up, and not along it or into it, wherever the other is.
	for (const double Up : { 5.0, 50.0, 600.0 })
	{
		for (const double High : { 5.0, 10.0, 30.0, 85.0 })
		{
			FFight M(TEXT("SlonkFightAwayUp"), 0.5f); AStarshipPawn& Us = *M.Us; APlanetBody* World = M.World->SpawnActor<APlanetBody>(FVector(0.0, 0.0, -6.0e8 - Up * 1.0e5), FRotator::ZeroRotator); World->RadiusKm = 6000.f; const double A = FMath::DegreesToRadians(High);
			M.Foe(EStarshipClass::D7, TEXT("Qor'vath"), FVector(FMath::Cos(A), 0.1, FMath::Sin(A)) * 12.0); M.bTheyLie = true; M.Go(0.5f); M.Hud->GetNavObjects(true); auto Alt = [&] { return (FVector::Dist(Us.GetActorLocation(), World->GetActorLocation()) - World->GetRadiusCm()) / 1.0e5; };
			if (!TestTrue(TEXT("Given"), Hear(Us, TEXT("Get us out of here")) && Us.IsBreakingOff())) { continue; }
			double Least = Alt(); M.Seconds = 0.f; while (!Us.WarpDrive->IsWarpEngaged() && M.Seconds < 60.f) { M.Go(0.1f, [&] { Least = FMath::Min(Least, Alt()); }); } const float Then = M.Seconds; const double Nose = FMath::RadiansToDegrees(FMath::Asin(FVector::DotProduct(Us.GetActorForwardVector(), (Us.GetActorLocation() - World->GetActorLocation()).GetSafeNormal())));
			TestTrue(*FString::Printf(TEXT("%.0f km up, she %.0f degrees over us: to warp after %.0f s, never under %.1f km, %.0f km up by then and her nose %.1f degrees up"), Up, High, Then, Least, Alt(), Nose), Then < 60.f && Least > Up * 0.9 && Nose > 5.0);
		}
	}
	// Held over the ground, she is let go of.
	for (const TCHAR* Said : { TEXT("Get us out of here"), TEXT("Keep our strongest shield to her") })
	{
		FFight M(TEXT("SlonkFightAwayLow"), 0.5f); AStarshipPawn& Us = *M.Us; APlanetBody* World = M.World->SpawnActor<APlanetBody>(FVector(0.0, 0.0, -6.6e8), FRotator::ZeroRotator); World->RadiusKm = 6000.f; AProceduralStarship* S = M.Foe(EStarshipClass::D7, TEXT("Qor'vath"), FVector(12.0, 1.0, 0.0)); M.bTheyLie = true; M.Go(0.5f); M.Hud->GetNavObjects(true);
		Us.Movement->SetTerrainFollow(6.0e7); M.Go(0.5f); TestTrue(TEXT("She is held over the ground"), Us.Movement->bTerrainFollow && Us.Movement->AltitudeAGLCm > 0.0); const FVector From = Us.GetActorLocation();
		TestTrue(Said, Hear(Us, Said)); TestFalse(*FString::Printf(TEXT("\"%s\" lets go of her"), Said), Us.Movement->bTerrainFollow);
		if (Us.IsBreakingOff()) { M.Seconds = 0.f; while (!Us.WarpDrive->IsWarpEngaged() && M.Seconds < 60.f) { M.Go(0.1f); } TestTrue(*FString::Printf(TEXT("and she is off after %.0f s"), M.Seconds), Us.WarpDrive->IsWarpEngaged()); }
	}
	// On impulse, if that is what is said; another heading is another order; and all stop is all stop.
	{
		FFight M(TEXT("SlonkFightAwaySlow"), 0.5f); AStarshipPawn& Us = *M.Us; M.Foe(EStarshipClass::D7, TEXT("Qor'vath"), FVector(12.0, 1.0, 0.0)); M.bTheyLie = true; M.Go(1.f); Hear(Us, TEXT("Break off, ahead one half")); TestTrue(TEXT("As soon as she is round"), Us.IsBreakingOff() && HelmSaid(Us, TEXT("as soon as she's round"))); M.Seconds = 0.f; while (Us.Movement->Throttle < 0.4 && M.Seconds < 40.f) { M.Go(0.1f); }
		M.Go(6.f); TestTrue(*FString::Printf(TEXT("On impulse, after %.0f s"), M.Seconds), FMath::IsNearlyEqual(Us.Movement->Throttle, 0.5, 1.0e-3) && !Us.WarpDrive->IsWarpEngaged());
	}
	// What is ordered of her speed while she is turning is for when she is round; and when she is, it is done at once. Belayed, it is over.
	struct FThen { const TCHAR* First; const TCHAR* Then; bool bRound; double Throttle; bool bWarp, bGoesOn; };
	for (const FThen& X : { FThen{ TEXT("Break off, ahead one half"), TEXT("Ahead full"), true, 1.0, false, true }, { TEXT("Break off, ahead one half"), TEXT("Warp six"), true, -1.0, true, true }, { TEXT("Break off, ahead one half"), TEXT("Go to warp"), true, -1.0, true, true }, { TEXT("Break off, ahead one half"), TEXT("Belay that"), true, 0.5, false, false }, { TEXT("Break off, ahead one half"), TEXT("Back her off"), false, -1.0, false, false },
		{ TEXT("Break off, ahead one half"), TEXT("Go to warp"), false, -1.0, true, true }, { TEXT("Break off, ahead one half"), TEXT("Faster"), false, 0.6, false, true }, { TEXT("Retreat"), TEXT("Belay that"), true, 1.0, false, false }, { TEXT("Retreat"), TEXT("Half impulse"), true, 0.5, false, true } })
	{
		FFight M(TEXT("SlonkFightAwayThen"), 0.5f); AStarshipPawn& Us = *M.Us; M.Foe(EStarshipClass::D7, TEXT("Qor'vath"), FVector(12.0, 1.0, 0.0)); M.bTheyLie = true; M.Go(1.f); Hear(Us, X.First); const FString What = FString::Printf(TEXT("\"%s\", then \"%s\" %s"), X.First, X.Then, X.bRound ? TEXT("when she is round") : TEXT("on the way"));
		M.Seconds = 0.f; while (X.bRound && Us.IsTurningAway() && M.Seconds < 40.f) { M.Go(0.1f); } if (!X.bRound) { M.Go(1.f); } TestTrue(*(What + TEXT(": as it should be before")), Us.IsBreakingOff() && Us.IsTurningAway() == !X.bRound);
		TestTrue(*(What + TEXT(": taken")), Hear(Us, X.Then)); if (!X.bRound) { M.Seconds = 0.f; while (Us.IsTurningAway() && M.Seconds < 40.f) { M.Go(0.1f); } } M.Go(1.f);
		TestTrue(*FString::Printf(TEXT("%s: at %.2f, %s, %s"), *What, Us.Movement->Throttle, Us.WarpDrive->IsWarpEngaged() ? TEXT("to warp") : TEXT("on impulse"), Us.IsBreakingOff() ? TEXT("getting clear") : TEXT("over")), (X.Throttle < 0.0 || FMath::IsNearlyEqual(Us.Movement->Throttle, X.Throttle, 1.0e-3)) && Us.WarpDrive->IsWarpEngaged() == X.bWarp && Us.IsBreakingOff() == X.bGoesOn);
	}
	// (And so for warp that is ordered by itself, for as long as it is charging.)
	{
		FFight M(TEXT("SlonkFightNoWarp"), 0.5f); AStarshipPawn& Us = *M.Us; TestFalse(TEXT("Nothing to belay"), Hear(Us, TEXT("Belay that"))); TestTrue(TEXT("Warp six"), Hear(Us, TEXT("Warp six")) && Us.WarpDrive->IsWarpEngaged()); TestTrue(TEXT("Belayed"), Hear(Us, TEXT("Belay that")) && !Us.WarpDrive->IsWarpEngaged());
		// (But only to stop following somebody is not to belay that.)
		AProceduralStarship* Hood = M.Add(EStarshipClass::Excelsior, TEXT("Hood"), FVector(20.0, 0.0, 0.0), 3); M.Hud->GetNavObjects(true); Give(Us, FOrder(TEXT("helm.follow"), Hood)); TestTrue(TEXT("Following"), Us.GetPlace().Kind == EPlace::Behind);
		TestTrue(TEXT("Warp six. Stop following her."), Hear(Us, TEXT("Warp six. Stop following her.")) && Us.WarpDrive->IsWarpEngaged() && Us.GetPlace().Kind == EPlace::None);
	}
	for (const TCHAR* Said : { TEXT("Ninety degrees to port"), TEXT("All stop"), TEXT("Belay that") })
	{
		FFight M(TEXT("SlonkFightAwayNot"), 0.5f); AStarshipPawn& Us = *M.Us; M.Foe(EStarshipClass::D7, TEXT("Qor'vath"), FVector(12.0, 1.0, 0.0)); M.bTheyLie = true; M.Go(1.f); Hear(Us, TEXT("Retreat")); M.Go(1.f); Hear(Us, Said); M.Go(20.f);
		TestTrue(*FString::Printf(TEXT("\"%s\" and no more of it"), Said), !Us.IsBreakingOff() && !Us.WarpDrive->IsWarpEngaged() && FMath::IsNearlyZero(Us.Movement->Throttle, 1.0e-3));
	}
	return true;
}

#endif
