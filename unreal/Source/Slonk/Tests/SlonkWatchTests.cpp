// Slonk - automation tests for the watch (ContactWatch.h): what the bridge knows of a ship and when, what the officer on
// watch says and does about it, and the shields that go up and come down by it.
#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../ContactWatch.h"
#include "../BorgCube.h"
#include "../CrewRoster.h"
#include "../ScienceScannerComponent.h"
#include "../ShuttlecraftPawn.h"
#include "../SpaceVessel.h"
#include "../StarshipMovementComponent.h"
#include "../StarshipPawn.h"
#include "Engine/DamageEvents.h"
#include "Engine/World.h"

#ifndef SLONK_TEST_FLAGS
#define SLONK_TEST_FLAGS (EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
#endif

namespace
{
	using namespace SlonkWatch;
	constexpr double WatchKm = 1.0e5;

	/** The watch with a bridge round it: what it asks for is done, as the ship does it, and what it says is kept with the time. */
	struct FBridge
	{
		FWatch Watch; FShip Ship; TArray<FSeen> Seen;
		struct FSaid { float At; FString Text; int32 Grade; };
		TArray<FSaid> Said; float Now = 0.f; int32 Raised = 0, Lowered = 0;

		void Step(float Dt = 0.2f)
		{
			Now += Dt; Watch.Look(Dt, Seen, Ship);
			for (const FLine& L : Watch.Lines) { Said.Add({ Now, L.Text, L.Grade }); }
			Watch.Lines.Reset();
			if (Watch.bRaise) { ++Raised; Ship.Alert = EAlertState::Yellow; }
			if (Watch.bStandDown) { ++Lowered; Ship.Alert = EAlertState::Green; }
			Watch.bRaise = Watch.bStandDown = false;
		}
		void Run(float Seconds) { for (float T = 0.f; T < Seconds; T += 0.2f) { Step(); } }
		void Order(EAlertState A) { Watch.CaptainSets(A); Ship.Alert = A; }
		int32 Count(const TCHAR* Words) const { int32 N = 0; for (const FSaid& S : Said) { N += S.Text.Contains(Words) ? 1 : 0; } return N; }
		float When(const TCHAR* Words) const { for (const FSaid& S : Said) { if (S.Text.Contains(Words)) { return S.At; } } return -1.f; }
		FString All() const { FString T; for (const FSaid& S : Said) { T += FString::Printf(TEXT("[%.1f] %s\n"), S.At, *S.Text); } return T; }
	};

	FSeen Stranger(uint32 Id, double Km, const TCHAR* Kind = TEXT("unidentified vessel"))
	{
		FSeen S; S.Id = Id; S.Local = FVector(Km * WatchKm, 0.0, 0.0); S.Name = FString::Printf(TEXT("Secret %u"), Id); S.Kind = Kind; S.bDeclares = false; return S;
	}
	FSeen Cube(double Km, EVesselPosture Posture)
	{
		FSeen S = Stranger(9, Km, TEXT("Borg cube")); S.bFoe = true; S.Posture = Posture; return S;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkWatchKnowing, "Slonk.Watch.Knowing", SLONK_TEST_FLAGS)
bool FSlonkWatchKnowing::RunTest(const FString&)
{
	// Nothing past the sensors' reach; then something, then what she is, and who she is only by a scan or from close by. What
	// is known of her stays known while she is there.
	FBridge B; B.Seen = { Stranger(1, 60000.0) };
	auto Known = [&]() { const FHeld* H = B.Watch.Find(1); return H ? H->Known : EContactKnown::Nothing; };
	auto At = [&](double Km) { B.Seen[0].Local = FVector(0.0, Km * WatchKm, 0.0); B.Step(); return Known(); };
	TestTrue(TEXT("Past the reach of the sensors she is not there"), At(60000.0) == EContactKnown::Nothing);
	TestTrue(TEXT("Within it something is"), At(40000.0) == EContactKnown::Contact);
	TestEqual(TEXT("called by a number"), B.Watch.Find(1)->Label(), FString(TEXT("Contact 1")));
	TestTrue(TEXT("Nearer, what she is"), At(2500.0) == EContactKnown::Kind);
	TestEqual(TEXT("called by that"), B.Watch.Find(1)->Label(), FString(TEXT("Contact 1, unidentified vessel")));
	TestTrue(TEXT("Farther off again, still what she is"), At(45000.0) == EContactKnown::Kind);
	TestTrue(TEXT("She does not come and go at the edge"), At(55000.0) == EContactKnown::Kind);
	TestTrue(TEXT("Gone, she is let go of"), At(70000.0) == EContactKnown::Nothing);
	At(2000.0); B.Seen[0].bScanned = true;
	TestTrue(TEXT("A scan tells who she is"), At(2000.0) == EContactKnown::Name);
	TestEqual(TEXT("called by her name"), B.Watch.Find(1)->Label(), FString(TEXT("Secret 1")));
	TestEqual(TEXT("Her name was never said before it was known"), B.Count(TEXT("Secret")), 0);
	// Gone for a minute she is the same ship when she comes back, and has the same number; after a quarter of an hour, a new one.
	At(90000.0); B.Run(60.f);
	TestTrue(TEXT("Back within minutes she is who she was"), At(45000.0) == EContactKnown::Name && B.Watch.Find(1)->Number == 1);
	At(90000.0); B.Run(900.f); B.Seen[0].bScanned = false;
	TestTrue(TEXT("and long after, only a contact"), At(45000.0) == EContactKnown::Contact);
	TestTrue(TEXT("From twenty kilometres her name can be read"), At(20.0) == EContactKnown::Name);
	// (Unscanned, and with another there the while: she has her own number yet, and is still what she was made out to be.)
	FBridge Two; Two.Seen = { Stranger(1, 40000.0), Stranger(2, 2000.0, TEXT("Klingon D7")) }; Two.Run(10.f);
	const FSeen Second = Two.Seen[1]; Two.Seen.SetNum(1); Two.Run(60.f); Two.Seen.Add(Second); Two.Seen.Add(Stranger(3, 45000.0)); Two.Seen[1].Local *= 20.0; Two.Run(1.f);
	TestTrue(TEXT("Her own number, and what she is"), Two.Watch.Find(2) && Two.Watch.Find(2)->Number == 2 && Two.Watch.Find(2)->Known == EContactKnown::Kind);
	TestTrue(TEXT("and the next is another"), Two.Watch.Find(3) && Two.Watch.Find(3)->Number == 3);
	// One in the science log from another day is known again when she can be made out, and not before.
	FBridge File; File.Seen = { Stranger(1, 20000.0) }; File.Seen[0].bOnFile = true; File.Run(10.f);
	TestTrue(TEXT("On file, and too far off to tell"), File.Watch.Find(1)->Known == EContactKnown::Contact && File.Count(TEXT("Secret")) == 0);
	File.Seen[0].Local *= 0.1; File.Run(10.f);
	TestTrue(TEXT("On file, and known again"), File.Watch.Find(1)->Known == EContactKnown::Name && File.Count(TEXT("Contact 1 is the Secret 1. We've met her before.")) == 1);

	// Hurt sensors see less far, of everything.
	FBridge Hurt; Hurt.Ship.Sensors = 0.3f; Hurt.Seen = { Stranger(1, 20000.0) }; Hurt.Step();
	TestTrue(TEXT("Hurt sensors do not reach her"), Hurt.Watch.Find(1) == nullptr);
	Hurt.Seen[0].Local = FVector(1500.0 * WatchKm, 0.0, 0.0); Hurt.Step();
	TestTrue(TEXT("nor make her out from where whole ones do"), Hurt.Watch.Find(1) && Hurt.Watch.Find(1)->Known == EContactKnown::Contact);
	// (But what has been made out is no less an enemy for our hurt: the board is not called clear with her on it.)
	FBridge Blind; Blind.Seen = { Cube(2000.0, EVesselPosture::Passive) }; Blind.Run(10.f); Blind.Ship.Sensors = 0.5f; Blind.Run(120.f);
	TestTrue(TEXT("An enemy made out is one on hurt sensors too"), Blind.Raised == 1 && Blind.Lowered == 0 && Blind.Count(TEXT("clear")) == 0 && Blind.Watch.Threat() != nullptr);
	// Farther than she matters from, the watch stands down, and says that she is there.
	Blind.Ship.Sensors = 1.f; Blind.Seen = { Cube(5000.0, EVesselPosture::Passive) }; Blind.Run(120.f);
	TestTrue(TEXT("Far off she is an enemy yet, and no reason for an alert"), Blind.Lowered == 1 && Blind.Watch.Find(9)->IsFoe() && Blind.Count(TEXT("The Borg cube is keeping her distance, Captain. Standing down")) == 1 && Blind.Count(TEXT("board's clear")) == 0);

	// One that says who she is, is known from any distance, and nothing is said of her.
	FBridge Friend; Friend.Seen = { Stranger(1, 900000.0, TEXT("Miranda-class starship")) }; Friend.Seen[0].bDeclares = true; Friend.Run(60.f);
	TestTrue(TEXT("A friend is known from anywhere"), Friend.Watch.Find(1) && Friend.Watch.Find(1)->Known == EContactKnown::Name);
	TestEqual(TEXT("and is not worth a word"), Friend.Said.Num(), 0);

	TestEqual(TEXT("Bearing ahead"), SayBearing(FVector(10.0, 1.0, 0.0)), FString(TEXT("dead ahead")));
	TestEqual(TEXT("Bearing port bow"), SayBearing(FVector(1.0, -0.8, 0.0)), FString(TEXT("off the port bow")));
	TestEqual(TEXT("Bearing starboard"), SayBearing(FVector(0.0, 1.0, 0.3)), FString(TEXT("to starboard")));
	TestEqual(TEXT("Bearing quarter"), SayBearing(FVector(-1.0, 0.8, 0.0)), FString(TEXT("off the starboard quarter")));
	TestEqual(TEXT("Bearing astern"), SayBearing(FVector(-10.0, 0.5, 1.0)), FString(TEXT("dead astern")));
	TestEqual(TEXT("Bearing below"), SayBearing(FVector(0.2, 0.0, -1.0)), FString(TEXT("below us")));
	TestEqual(TEXT("A short range"), SayRange(7.4 * WatchKm), FString(TEXT("7 km")));
	TestEqual(TEXT("A range to two figures"), SayRange(438.0 * WatchKm), FString(TEXT("440 km")));
	TestEqual(TEXT("A long range"), SayRange(41230.0 * WatchKm), FString(TEXT("41,000 km")));
	TestEqual(TEXT("A range at the edge of a figure"), SayRange(999.0 * WatchKm), FString(TEXT("1,000 km")));
	TestEqual(TEXT("An article"), WithArticle(TEXT("Orion raider")), FString(TEXT("an Orion raider")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkWatchStrangers, "Slonk.Watch.Strangers", SLONK_TEST_FLAGS)
bool FSlonkWatchStrangers::RunTest(const FString&)
{
	// Five that turn up together are one word, what they are is another, and that is all there is to say of them. No alert.
	FBridge B; for (uint32 i = 1; i <= 5; ++i) { B.Seen.Add(Stranger(i, 30000.0 + 500.0 * i)); }
	B.Run(60.f);
	TestEqual(TEXT("One word for five"), B.Said.Num(), 1);
	TestTrue(TEXT("It counts them, and says how far the nearest is"), B.Count(TEXT("Five contacts")) == 1 && B.Count(TEXT("31,000 km")) == 1);
	for (FSeen& S : B.Seen) { S.Local *= 0.05; }
	B.Run(600.f);
	TestEqual(TEXT("And one when they can be made out"), B.Said.Num(), 2);
	TestTrue(TEXT("No alert for strangers about their business"), B.Raised == 0 && B.Ship.Alert == EAlertState::Green);
	if (B.Said.Num() != 2) { AddInfo(B.All()); }

	FBridge Pair; Pair.Seen = { Stranger(1, 9000.0), Stranger(2, 20000.0) }; Pair.Run(10.f);
	TestEqual(TEXT("Two are two"), Pair.Count(TEXT("Two contacts, the nearest dead ahead, 9,000 km. Neither gives a name")), 1);

	// Near enough to be made out from the first, they are said to be what they are; and those that are not, not.
	auto Hears = [this](const TArray<FSeen>& Seen, const TCHAR* Words)
	{
		FBridge Q; Q.Seen = Seen; Q.Run(60.f);
		TestTrue(*FString::Printf(TEXT("\"%s\", and no more"), Words), Q.Count(Words) == 1 && Q.Said.Num() == 1);
		if (Q.Count(Words) != 1 || Q.Said.Num() != 1) { AddInfo(Q.All()); }
	};
	auto Named = [](FSeen S) { S.bScanned = true; return S; };
	Hears({ Stranger(1, 1500.0, TEXT("Klingon D7")), Stranger(2, 1800.0, TEXT("Klingon D7")) }, TEXT("Two contacts, the nearest dead ahead, 1,500 km: two Klingon D7s. Neither gives a name."));
	Hears({ Stranger(1, 500.0, TEXT("Romulan Bird-of-Prey")), Stranger(2, 600.0, TEXT("Klingon D7")), Stranger(3, 700.0, TEXT("Romulan Bird-of-Prey")) }, TEXT("Three contacts, the nearest dead ahead, 500 km: two Romulan Birds-of-Prey and a Klingon D7. None of them gives a name."));
	Hears({ Stranger(1, 500.0, TEXT("Klingon D7")), Stranger(2, 9000.0, TEXT("Orion raider")) }, TEXT("Two contacts, the nearest dead ahead, 500 km: a Klingon D7. The other is too far off to make out."));
	Hears({ Stranger(1, 1500.0, TEXT("Klingon D7")) }, TEXT("A Klingon D7, dead ahead, 1,500 km. She gives no name."));
	// One whose name is on the board is not said to have given none.
	Hears({ Stranger(1, 20.0) }, TEXT("The Secret 1, dead ahead, 20 km, by the name on her hull."));
	Hears({ Named(Stranger(1, 1500.0)) }, TEXT("The Secret 1, dead ahead, 1,500 km. We've met her before."));
	Hears({ Named(Stranger(1, 1500.0)), Stranger(2, 2000.0, TEXT("Klingon D7")) }, TEXT("Two contacts, the nearest dead ahead, 1,500 km: the Secret 1 and a Klingon D7."));
	// The other of two is told of when it can be, and a design nobody knows is not called one.
	FBridge Late; Late.Seen = { Stranger(1, 500.0, TEXT("Klingon D7")), Stranger(2, 9000.0) }; Late.Run(20.f); Late.Seen[1].Local *= 0.2; Late.Run(20.f);
	TestTrue(TEXT("The other, in her turn"), Late.Said.Num() == 2 && Late.Count(TEXT("I can make out contact 2 now, and she's no design we have a record of.")) == 1);
	if (HasAnyErrors()) { AddInfo(Late.All()); }
	// A station's two patrols, made out together, and one of them away and back: told apart by her number.
	FBridge Patrol; Patrol.Seen = { Stranger(1, 9000.0), Stranger(2, 9500.0) }; Patrol.Run(20.f); for (FSeen& S : Patrol.Seen) { S.Local *= 0.3; } Patrol.Run(20.f);
	TestEqual(TEXT("Neither a design we know"), Patrol.Count(TEXT("I can make two of them out now, and they're no design we have a record of.")), 1);
	Patrol.Seen[1].bHidden = true; Patrol.Run(20.f); Patrol.Seen[1].bHidden = false; Patrol.Run(20.f);
	TestEqual(TEXT("Which of them is back"), Patrol.Count(TEXT("Contact 2 is back on the board")), 1);
	if (HasAnyErrors()) { AddInfo(Patrol.All()); }

	// At warp the board is not read out, nor low over a world; out of it, once.
	FBridge W; W.Seen = { Stranger(1, 2000.0) }; W.Ship.bAtWarp = true; W.Run(60.f);
	TestEqual(TEXT("Nothing at warp"), W.Said.Num(), 0);
	W.Ship.bAtWarp = false; W.Ship.bLow = true; W.Run(60.f);
	TestEqual(TEXT("Nothing low over a world"), W.Said.Num(), 0);
	W.Ship.bLow = false; W.Run(60.f);
	TestEqual(TEXT("Once in open space"), W.Said.Num(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkWatchThreat, "Slonk.Watch.Threat", SLONK_TEST_FLAGS)
bool FSlonkWatchThreat::RunTest(const FString&)
{
	// A cube, from where it lies to where it fires: each thing it does is told of once, as it does it, and the shields are up
	// from the first.
	auto Attack = [](FBridge& B)
	{
		B.Seen = { Cube(600.0, EVesselPosture::Passive) }; B.Run(20.f);
		B.Seen = { Cube(190.0, EVesselPosture::Closing) }; B.Run(6.f);
		B.Seen = { Cube(120.0, EVesselPosture::Charging) }; B.Run(4.f);
		// (Her beam comes and goes, and with it what she seems to be about.)
		for (int32 k = 0; k < 10; ++k) { B.Seen = { Cube(60.0, k % 2 ? EVesselPosture::Charging : EVesselPosture::Firing) }; B.Run(3.f); }
	};
	FBridge B; Attack(B);
	for (const TCHAR* Words : { TEXT("A Borg cube, Captain, dead ahead, 600 km"), TEXT("coming for us"), TEXT("charging weapons"), TEXT("is firing") }) { TestEqual(FString::Printf(TEXT("Said once: %s"), Words), B.Count(Words), 1); }
	TestEqual(TEXT("Raised once"), B.Raised, 1);
	TestEqual(TEXT("and said with the first of them"), B.Count(TEXT("Yellow alert, shields up")), 1);
	TestTrue(TEXT("before she moved"), B.When(TEXT("Yellow alert")) > 0.f && B.When(TEXT("Yellow alert")) < 20.f);
	for (const FBridge::FSaid& L : B.Said) { AddInfo(FString::Printf(TEXT("%.1f s: %s"), L.At, *L.Text)); }

	// Gone, the watch lowers what it raised.
	const float Left = B.Now; B.Seen.Reset(); B.Run(QuietSeconds - 5.f);
	TestEqual(TEXT("Not at once"), B.Lowered, 0);
	B.Run(10.f);
	TestTrue(TEXT("The watch stands down what it raised"), B.Lowered == 1 && B.Ship.Alert == EAlertState::Green);
	TestTrue(TEXT("forty seconds after"), B.When(TEXT("Standing down")) - Left > QuietSeconds - 1.f);

	// A captain who will have the ship at green, with a cube lying there, has it at green, till the cube does something more.
	FBridge C; C.Seen = { Cube(600.0, EVesselPosture::Passive) }; C.Run(10.f); C.Order(EAlertState::Green); C.Run(120.f);
	TestTrue(TEXT("The captain's green stands"), C.Raised == 1 && C.Ship.Alert == EAlertState::Green);
	C.Seen = { Cube(190.0, EVesselPosture::Closing) }; C.Run(5.f);
	TestTrue(TEXT("till she comes on"), C.Raised == 2 && C.Ship.Alert == EAlertState::Yellow);

	// The captain's own alert is not lowered for them, only spoken of, and once.
	FBridge D; Attack(D); D.Order(EAlertState::Red); D.Seen = { Cube(60.0, EVesselPosture::Firing) }; D.Run(5.f); D.Seen.Reset(); D.Run(600.f);
	TestTrue(TEXT("The captain's red stands"), D.Ship.Alert == EAlertState::Red && D.Lowered == 0);
	TestEqual(TEXT("and is asked about once"), D.Count(TEXT("when you give the word")), 1);
	FBridge E; E.Order(EAlertState::Red); E.Run(600.f);
	TestEqual(TEXT("An alert with nothing behind it is the captain's affair"), E.Said.Num(), 0);

	// A quick officer is sooner than a slow one, and both are before the first shot (she charges for four seconds).
	auto Warned = [&](float Wits) { FBridge Q; Q.Ship.Wits = Wits; Q.Seen = { Cube(120.0, EVesselPosture::Charging) }; Q.Run(4.f); return Q.When(TEXT("Yellow alert")); };
	const float Quick = Warned(1.f), Slow = Warned(0.f);
	TestTrue(*FString::Printf(TEXT("A quick officer %.1f s, a slow one %.1f s"), Quick, Slow), Quick > 0.f && Slow > Quick + 1.f && Slow < 4.f);

	FBridge G; G.Seen = { Cube(190.0, EVesselPosture::Closing) }; G.Run(4.f); G.Seen = { Cube(110.0, EVesselPosture::Charging) }; G.Run(4.f);
	TestTrue(TEXT("Told of first as she comes on, she is a cube, and then the cube"), G.Count(TEXT("A Borg cube is coming for us")) == 1 && G.Count(TEXT("The Borg cube is charging weapons")) == 1);

	// What cannot be made out cannot be seen to mean harm.
	FBridge F; F.Seen = { Cube(20000.0, EVesselPosture::Closing) }; F.Run(30.f);
	TestTrue(TEXT("Too far off to make out, she is a contact and no more"), F.Raised == 0 && F.Watch.Threat() == nullptr && F.Count(TEXT("Borg")) == 0 && F.Count(TEXT("A contact")) == 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkWatchHits, "Slonk.Watch.Hits", SLONK_TEST_FLAGS)
bool FSlonkWatchHits::RunTest(const FString&)
{
	// Out of nowhere, with the shields down: said, and where, and that nobody can be seen; and the shields go up.
	FBridge B; B.Run(5.f);
	for (int32 k = 0; k < 10; ++k) { B.Watch.Struck(2, 0, 1.f, k > 6); B.Step(); }
	TestTrue(TEXT("Told where"), B.Count(TEXT("We're hit on the port side, with the shields down")) == 1);
	TestTrue(TEXT("and that nobody is seen"), B.Count(TEXT("can't see who's firing")) == 1);
	TestTrue(TEXT("and the shields raised within a second and a half"), B.Raised == 1 && B.When(TEXT("Yellow alert")) < 5.2f + 1.5f);

	// Her, when she can be seen; not told of again as something seen; and each shield once as it runs low, once as it goes.
	FBridge C; C.Seen = { Cube(60.0, EVesselPosture::Firing) }; C.Order(EAlertState::Yellow);
	C.Watch = FWatch(); C.Said.Reset();
	for (int32 k = 0; k < 100; ++k) { C.Watch.Struck(0, 9, FMath::Max(1.f - 0.012f * k, 0.f), true); C.Step(); }
	TestEqual(TEXT("Told once who fires"), C.Count(TEXT("The Borg cube is firing")), 1);
	TestEqual(TEXT("The shield runs low, once"), C.Count(TEXT("forward shield is at")), 1);
	TestEqual(TEXT("and goes, once"), C.Count(TEXT("forward shield is gone")), 1);
	if (HasAnyErrors()) { AddInfo(C.All()); }

	// She was seen to fire before it landed: who it is has been said. And a fight of five minutes is hit once, not ten times.
	FBridge L; L.Seen = { Cube(60.0, EVesselPosture::Firing) }; L.Run(4.f);
	for (int32 k = 0; k < 300; ++k) { L.Watch.Struck(1, 9, 0.9f, true); L.Run(1.f); }
	TestEqual(TEXT("Told of once"), L.Count(TEXT("We're hit aft. The shields are holding.")), 1);
	TestEqual(TEXT("and nothing more"), L.Said.Num(), 2);
	if (HasAnyErrors()) { AddInfo(L.All()); }

	// No place and nobody (pressure): the shields go up, and nobody is blamed.
	FBridge D; for (int32 k = 0; k < 25; ++k) { D.Watch.Struck(-1, 0, 1.f, false); D.Step(); }
	TestTrue(TEXT("Pressure raises the shields"), D.Raised == 1 && D.Count(TEXT("firing")) == 0);

	// The captain's green under fire stands for ten seconds, and not for ever.
	FBridge E; E.Watch.Struck(1, 0, 1.f, false); E.Run(3.f); E.Order(EAlertState::Green);
	const float Ordered = E.Now;
	while (E.Raised < 2 && E.Now < Ordered + 60.f) { E.Watch.Struck(1, 0, 1.f, false); E.Step(); }
	TestTrue(*FString::Printf(TEXT("Raised again %.1f s after the order"), E.Now - Ordered), E.Now - Ordered >= OrderSeconds - 0.3f && E.Now - Ordered < OrderSeconds + 3.f);

	// Our own guns raise the shields. Green ordered with them going stands for as long as they go; the next time they begin is another matter.
	FBridge G; G.Ship.bFiring = true; G.Step();
	TestTrue(TEXT("Our own fire raises them"), G.Raised == 1 && G.Count(TEXT("we'll be shot at")) == 1);
	G.Order(EAlertState::Green); G.Run(60.f);
	TestTrue(TEXT("The captain's green stands while we fire"), G.Raised == 1 && G.Ship.Alert == EAlertState::Green);
	G.Ship.bFiring = false; G.Run(20.f); G.Ship.bFiring = true; G.Run(3.f);
	TestEqual(TEXT("and between two bursts, while the banks fill"), G.Raised, 1);
	G.Ship.bFiring = false; G.Run(FireSeconds + 5.f); G.Ship.bFiring = true; G.Step();
	TestEqual(TEXT("and not when we begin again"), G.Raised, 2);

	// What goes up beside us is nobody's fire, and nobody is looked for; but fired on besides, somebody is.
	FBridge Up; Up.Watch.Struck(0, 0, 1.f, false, true); Up.Run(3.f); TestTrue(TEXT("A blast"), Up.Count(TEXT("We're hit forward, with the shields down. Yellow alert")) == 1 && Up.Count(TEXT("who's firing")) == 0 && Up.Raised == 1);
	FBridge Both; Both.Watch.Struck(0, 0, 1.f, false, true); Both.Watch.Struck(0, 0, 1.f, false); Both.Run(3.f); TestEqual(TEXT("And a shot"), Both.Count(TEXT("can't see who's firing")), 1);

	// The captain about the ship is sent for.
	FBridge F; F.Ship.bCaptainAway = true; F.Watch.Struck(0, 0, 1.f, false); F.Run(3.f);
	TestEqual(TEXT("The captain is sent for"), F.Count(TEXT("Captain to the bridge")), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkWatchCloak, "Slonk.Watch.Cloak", SLONK_TEST_FLAGS)
bool FSlonkWatchCloak::RunTest(const FString&)
{
	// One in plain sight that cloaks: said at once, and the shields go up. As a ripple she is on the board by no name; past
	// that she is not on it at all.
	FBridge B; B.Seen = { Stranger(1, 8.0, TEXT("Romulan Bird-of-Prey")) }; B.Run(10.f);
	const int32 Before = B.Said.Num();
	B.Seen[0].bTrace = true; B.Step();
	TestTrue(TEXT("She has gone from the board"), B.Count(TEXT("She's cloaked")) == 1 && B.Said.Num() == Before + 1 && B.Raised == 1);
	TestTrue(TEXT("A ripple has no name"), B.Watch.Find(1) && B.Watch.Find(1)->Label() == TEXT("Sensor distortion"));
	B.Seen[0].bTrace = false; B.Seen[0].bHidden = true; B.Run(5.f);
	TestTrue(TEXT("Hidden, she is not on it"), B.Watch.Find(1) == nullptr);
	TestEqual(TEXT("and it is said once that she is gone"), B.Count(TEXT("She's cloaked")), 1);

	// A sweep every eight seconds finds the same ripple: told of now and then, not every time.
	for (int32 k = 0; k < 10; ++k) { B.Seen[0].bHidden = false; B.Seen[0].bTrace = B.Seen[0].bSwept = true; B.Run(1.4f); B.Seen[0].bHidden = true; B.Seen[0].bTrace = B.Seen[0].bSwept = false; B.Run(6.6f); }
	const int32 Ripples = B.Count(TEXT("something out there"));
	TestTrue(*FString::Printf(TEXT("Told of %d times in ten sweeps"), Ripples), Ripples >= 1 && Ripples <= 4);

	// One that shimmers of herself takes noticing, and by a sharp watch less; and nobody is told of one twice.
	for (const float Wits : { 0.f, 1.f })
	{
		FBridge F; F.Ship.Wits = Wits; F.Seen = { Stranger(1, 8.0, TEXT("Romulan Bird-of-Prey")) }; F.Seen[0].bTrace = true; float After = 0.f;
		while (After < 10.f && F.Count(TEXT("something out there")) == 0) { F.Step(); After += 0.2f; }
		TestTrue(*FString::Printf(TEXT("Noticed after %.1f s"), After), FMath::IsNearlyEqual(After, Delay(Wits), 0.3f) && F.Raised == 1); F.Run(10.f); TestEqual(TEXT("and told of once"), F.Count(TEXT("something out there")), 1);
	}

	// Out of her cloak with her weapons coming up, she is known for what she is.
	B.Seen[0].bHidden = false; B.Seen[0].Posture = EVesselPosture::Charging; B.Run(3.f);
	TestEqual(TEXT("Uncloaked and charging"), B.Count(TEXT("is charging weapons")), 1);

	// Out of it and only lying there she is no new stranger: she is back.
	FBridge C; C.Seen = { Stranger(1, 800.0, TEXT("Romulan scout")) }; C.Run(10.f);
	C.Seen[0].bHidden = true; C.Run(30.f); C.Seen[0].bHidden = false; C.Run(30.f);
	TestTrue(TEXT("She is back"), C.Count(TEXT("The Romulan scout is back on the board, dead ahead, 800 km.")) == 1 && C.Count(TEXT("gives no name")) == 1);
	if (HasAnyErrors()) { AddInfo(C.All()); }
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkWatchShields, "Slonk.Watch.Shields", SLONK_TEST_FLAGS)
bool FSlonkWatchShields::RunTest(const FString&)
{
	// At condition green the shields are down, whatever charge the grid has, and stop nothing; ordered up they take their time.
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("SlonkWatchTest")); World->AddToRoot();
	AStarshipPawn* Ship = World->SpawnActor<AStarshipPawn>(FVector::ZeroVector, FRotator::ZeroRotator);
	Ship->Systems->bCrewModel = false;   // (nobody of the roster's is to be hurt by this)
	auto Pass = [&](float Seconds) { for (float T = 0.f; T < Seconds - 0.01f; T += 0.1f) { Ship->TickShields(0.1f, 0.1f); } };
	auto Hit = [&](float Damage, int32 Facing = 0) { return Damage - Ship->ShieldsStop(Facing, Damage); };   // (what gets through)
	Pass(1.f);
	TestTrue(TEXT("Down at green"), !Ship->ShieldsOrdered() && Ship->GetShieldsUp() == 0.f && Ship->GetShieldFraction() > 0.99f);
	TestEqual(TEXT("and called so"), Ship->ShieldText(), FString(TEXT("Down")));
	TestEqual(TEXT("They stop nothing"), Hit(10.f) + Hit(10.f, -1), 20.f, 0.01f);
	TestTrue(TEXT("nor lose any charge"), Ship->GetShieldFraction() > 0.99f);

	Ship->Systems->SetAlert(EAlertState::Yellow);
	Pass(1.2f);
	const float Half = Hit(10.f);
	TestTrue(*FString::Printf(TEXT("Halfway up they stop some of it: %.1f of 10 through"), Half), Half > 2.f && Half < 8.f);
	TestEqual(TEXT("Going up"), Ship->ShieldText(), FString(TEXT("Going up")));
	Pass(Ship->ShieldRaiseSeconds);
	TestEqual(TEXT("Up, they stop it all"), Hit(10.f) + Hit(10.f, -1), 0.f, 0.01f);

	// Down and up again is no way to fill them: they come back at the usual rate, and no faster.
	for (int32 k = 0; k < 8; ++k) { Hit(10.f); }
	const float Low = Ship->ShieldFacing[0];
	Ship->Systems->SetAlert(EAlertState::Green); Pass(1.f); Ship->Systems->SetAlert(EAlertState::Yellow); Pass(Ship->ShieldRaiseSeconds);
	const float Usual = Ship->ShieldRechargePerSecond * (1.f + Ship->ShieldRaiseSeconds);
	TestTrue(*FString::Printf(TEXT("The charge was %.1f and is %.1f, by %.1f at the usual rate"), Low, Ship->ShieldFacing[0], Usual), Low < 30.f && Ship->ShieldFacing[0] < Low + Usual + 0.6f);

	// A beam cutting at a system sixty times a second for ten, the team mending it all the while: a few words, not hundreds,
	// and that it is whole again once, when it is. A scratch is not worth any.
	FHurtTold Told; float Whole = 1.f, Since = 10.f; int32 Words = 0, Mended = 0;
	for (int32 k = 0; k < 600; ++k)
	{
		const float Before = Whole; Whole -= 0.0008f; Since += 1.f / 60.f;
		if (Told.IsNews(Before, Whole) && Since >= 6.f) { Told.Tell(Whole); Since = 0.f; ++Words; }
		Whole = FMath::Min(1.f, Whole + 0.0001f); Mended += Told.Mended(Whole) ? 1 : 0;
	}
	TestTrue(*FString::Printf(TEXT("Told of %d times on its way to %.0f%%"), Words, Whole * 100.f), Words >= 1 && Words <= 3 && Mended == 0);
	while (Whole < 1.f) { Whole = FMath::Min(1.f, Whole + 0.001f); Mended += Told.Mended(Whole) ? 1 : 0; }
	TestEqual(TEXT("Whole again, once"), Mended, 1);
	int32 Scratches = 0; for (int32 k = 0; k < 600; ++k) { Told.IsNews(1.f, 0.9995f); Scratches += Told.Mended(1.f) ? 1 : 0; }
	TestEqual(TEXT("Scratches mended as they are made are nothing to tell"), Scratches, 0);

	// One that stops altogether is told of, however slowly it came to that, and once.
	FHurtTold Out; Out.Tell(0.05f); int32 Outs = 0; float Left = 0.05f;
	for (int32 k = 0; k < 100; ++k) { const float Before = Left; Left = FMath::Max(Left - 0.001f, 0.f); if (Out.IsNews(Before, Left)) { Out.Tell(Left); ++Outs; } Out.Mended(Left); }
	TestEqual(TEXT("Told that it is out"), Outs, 1);

	// Who gives her name and who does not.
	auto Of = [&](EStarshipClass Class) { AProceduralStarship* S = World->SpawnActor<AProceduralStarship>(FVector(1e7, 0.0, 0.0), FRotator::ZeroRotator); S->ShipClass = Class; return S; };
	for (EStarshipClass C : { EStarshipClass::Miranda, EStarshipClass::Freighter, EStarshipClass::VulcanCruiser }) { TestTrue(*KindOf(*Of(C)), Of(C)->Declares()); }
	for (EStarshipClass C : { EStarshipClass::D7, EStarshipClass::Ktinga, EStarshipClass::RomulanStormwing, EStarshipClass::Dderidex, EStarshipClass::OrionPirate }) { TestFalse(*KindOf(*Of(C)), Of(C)->Declares()); }
	TestEqual(TEXT("A Klingon is called one"), KindOf(*Of(EStarshipClass::D7)), FString(TEXT("Klingon D7")));
	TestEqual(TEXT("A Romulan is called one"), KindOf(*Of(EStarshipClass::RomulanStormwing)), FString(TEXT("Romulan Stormwing")));
	TestEqual(TEXT("and not twice"), KindOf(*Of(EStarshipClass::RomulanScout)), FString(TEXT("Romulan scout")));
	World->RemoveFromRoot(); World->DestroyWorld(false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkWatchAboard, "Slonk.Watch.Aboard", SLONK_TEST_FLAGS)
bool FSlonkWatchAboard::RunTest(const FString&)
{
	// The watch in the ship itself: a real Klingon, far off, scanned, and at us.
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("SlonkWatchAboard")); World->AddToRoot();
	AStarshipPawn* Ship = World->SpawnActor<AStarshipPawn>(FVector::ZeroVector, FRotator::ZeroRotator);
	Ship->Systems->bCrewModel = false;
	UContactWatchComponent* Watch = Ship->Watch;
	auto Pass = [&](float Seconds) { for (float T = 0.f; T < Seconds - 0.01f; T += 0.2f) { Watch->TickComponent(0.21f, LEVELTICK_All, nullptr); Ship->TickShields(0.21f, 0.21f); } };
	AProceduralStarship* D7 = World->SpawnActor<AProceduralStarship>(FVector(2.0e9, 0.0, 0.0), FRotator::ZeroRotator);
	D7->ShipClass = EStarshipClass::D7; D7->VesselName = TEXT("IKS Secret");
	TestTrue(TEXT("Found as the ship of the world"), UContactWatchComponent::Of(D7) == Watch);
	TestFalse(TEXT("Nobody has seen her yet"), UContactWatchComponent::Has(Ship, D7));
	Pass(1.f);
	TestTrue(TEXT("Seen"), UContactWatchComponent::Has(Ship, D7) && UContactWatchComponent::KnownOf(Ship, D7) == EContactKnown::Contact);
	TestEqual(TEXT("by a number"), UContactWatchComponent::Label(Ship, D7), FString(TEXT("Contact 1")));
	D7->SetActorLocation(FVector(1.0e8, 0.0, 0.0)); Pass(1.f);
	TestEqual(TEXT("Made out"), UContactWatchComponent::Label(Ship, D7), FString(TEXT("Contact 1, Klingon D7")));
	// (Scanned from a shuttle, whose own watch keeps no board: her scanner tells the Enterprise's.)
	D7->SetActorLocation(FVector(2.0e9, 0.0, 0.0)); Pass(1.f);
	AShuttlecraftPawn* Boat = World->SpawnActor<AShuttlecraftPawn>(FVector(2.0e9 - 1.0e6, 0.0, 0.0), FRotator::ZeroRotator);
	FString Why; const bool bBegun = Boat && Boat->Scanner && Boat->Scanner->BeginScan(D7, D7->GetDisplayName(), Why);
	TestTrue(*FString::Printf(TEXT("A shuttle beside her can scan her %s"), *Why), bBegun);
	for (int32 k = 0; bBegun && k < 1200 && Boat->Scanner->IsBusy(); ++k) { Boat->Scanner->TickComponent(0.1f, LEVELTICK_All, nullptr); }
	TestFalse(TEXT("and has done"), !bBegun || Boat->Scanner->IsBusy());
	Pass(1.f);
	TestEqual(TEXT("Scanned, from however far"), UContactWatchComponent::Label(Ship, D7), FString(TEXT("IKS Secret")));

	// A hit of hers with the shields down goes to the hull, and the watch has them up; with them up it stops there.
	D7->SetActorLocation(FVector(1.0e6, 0.0, 0.0)); Pass(1.f);
	FHitResult At; At.ImpactPoint = At.Location = Ship->GetActorLocation() + FVector(Ship->GetShipLengthCm() * 0.5, 0.0, 0.0);
	const FPointDamageEvent Blow(10.f, At, FVector(-1.0, 0.0, 0.0), nullptr);
	auto Said = [&](const TCHAR* Words) { int32 N = 0; for (const FBridgeLogEntry& L : Ship->Systems->GetLog()) { N += L.Text.Contains(Words) ? 1 : 0; } return N; };
	const float Whole = Ship->HullIntegrity;
	Ship->TakeHit(10.f, Blow, D7); Pass(4.f);
	TestTrue(*FString::Printf(TEXT("The hull took it: %.1f, then %.1f"), Whole, Ship->HullIntegrity), Ship->HullIntegrity < Whole - 4.f);
	TestTrue(TEXT("Yellow alert, by the watch"), Ship->Systems->GetAlert() == EAlertState::Yellow && Ship->GetShieldsUp() >= 1.f);
	TestEqual(TEXT("Who it was"), Said(TEXT("We're hit forward, with the shields down. IKS Secret is firing on us.")), 1);
	// How grave each is goes with it, whatever its colour: with only emergencies spoken, an attack is one of them.
	auto Grade = [&](const TCHAR* Words) { for (const FBridgeLogEntry& L : Ship->Systems->GetLog()) { if (L.Text.Contains(Words)) { return (int32)L.Grade; } } return -1; };
	TestEqual(TEXT("Told at once"), Grade(TEXT("We're hit forward")), (int32)EReportGrade::Urgent);
	Ship->Systems->Report(EStation::Medical, TEXT("Red as blood"), FLinearColor(1.f, 0.1f, 0.1f)); TestEqual(TEXT("The colour makes nothing urgent"), Grade(TEXT("Red as blood")), (int32)EReportGrade::Routine);
	Ship->Systems->SetAlert(EAlertState::Red); TestEqual(TEXT("Red alert"), Grade(TEXT("Red alert. Shields to full")), (int32)EReportGrade::Urgent);
	Ship->Systems->SetAlert(EAlertState::Yellow, true);
	// (A torpedo is not its own master: whoever sent it has hit us.)
	AProceduralStarship* Sender = World->SpawnActor<AProceduralStarship>(FVector(0.0, 0.0, 9.0e9), FRotator::ZeroRotator);
	AActor* Torpedo = World->SpawnActor<AActor>(); Torpedo->SetOwner(Sender);
	const float Hull = Ship->HullIntegrity; Ship->TakeHit(10.f, Blow, Torpedo);
	TestTrue(TEXT("Who has fired on us"), D7->bHasHitUs && Sender->bHasHitUs); Sender->Destroy();
	TestTrue(TEXT("Now the shields have it"), FMath::IsNearlyEqual(Ship->HullIntegrity, Hull, 0.01f) && Ship->ShieldFacing[0] < Ship->ShieldFacing[1] - 9.f);
	if (HasAnyErrors()) { for (const FBridgeLogEntry& L : Ship->Systems->GetLog()) { AddInfo(L.Text); } }

	// What the end of a ship is to the crew: this one had been at us, and the next had done nothing; and a friend is a friend.
	auto Lost = [&](EStarshipClass Class, bool bOurs) { AProceduralStarship* S = World->SpawnActor<AProceduralStarship>(FVector(5.0e7, 0.0, 0.0), FRotator::ZeroRotator); S->ShipClass = Class; S->VesselName = TEXT("Somebody"); Pass(0.4f); const FCrewExperience E = S->LossExperience(bOurs); S->Destroy(); return E; };
	const FCrewExperience Foe = D7->LossExperience(true), Stray = Lost(EStarshipClass::D7, true), Friend = Lost(EStarshipClass::Miranda, false);
	TestTrue(*Foe.Text, Foe.Tag == TEXT("Combat.EnemyDestroyed") && Foe.Group == TEXT("Klingon") && Foe.Text == TEXT("The IKS Secret destroyed by our hand"));
	TestTrue(*Stray.Text, Stray.Tag == TEXT("Combat.StrangerLost") && Stray.Group == TEXT("Klingon") && Stray.Place.IsEmpty() && Stray.Text == TEXT("A Klingon D7 destroyed by our fire, and she had done us no harm"));
	TestTrue(*Friend.Text, Friend.Tag == TEXT("Combat.FriendlyLost") && Friend.Group == TEXT("Federation") && Friend.Text == TEXT("The Somebody lost with all hands"));

	// A bump: with the shields up they wear it; down, the plating does, by how hard it was; and a nudge at the dock is nothing.
	auto Bump = [&](double MetresPerSecond) { const float Was = Ship->HullIntegrity; Ship->Movement->ImpactSpeed = MetresPerSecond * 100.0; Ship->HandleCollision(At); return Was - Ship->HullIntegrity; };
	const float Grid = Ship->ShieldFacing[1];
	TestTrue(TEXT("The shields wear it"), Bump(2000.0) == 0.f && Ship->ShieldFacing[1] < Grid - 3.f);
	Ship->Systems->SetAlert(EAlertState::Green); Ship->TickShields(5.f, 0.f);
	TestEqual(TEXT("A nudge"), Bump(20.0), 0.f);
	TestEqual(TEXT("A collision"), Bump(2000.0), 2.f, 0.01f);
	TestEqual(TEXT("and not again in the same moment"), Bump(2000.0), 0.f);

	// Whoever is fit has the board; with neither, an enemy is still seen, and late.
	FCrewMember Head, Mate; Head.Skills.Init(90.f, (int32)ECrewSkill::Count); Mate.Skills.Init(50.f, (int32)ECrewSkill::Count);
	const float Best = UShipSystemsComponent::WitsOf(&Head, &Mate); Head.Condition = ECrewCondition::Injured; const float Next = UShipSystemsComponent::WitsOf(&Head, &Mate);
	Mate.Condition = ECrewCondition::Injured;
	TestTrue(*FString::Printf(TEXT("The head's wits %.2f, the second's %.2f"), Best, Next), Best > Next && Next > 0.f && UShipSystemsComponent::WitsOf(&Head, &Mate) == 0.f && UShipSystemsComponent::WitsOf(nullptr, nullptr) == 0.f);
	TestTrue(TEXT("Nobody fit takes over two seconds"), Delay(0.f) > 2.f);

	// The cube's weapons take their four seconds, once in a fight, and again when she has been left well behind.
	ABorgCube* Borg = World->SpawnActor<ABorgCube>(FVector(0.0, 9.0e8, 0.0), FRotator::ZeroRotator);
	auto Charges = [&](double Km) { float T = 0.f; while (T < 60.f && !Borg->ArmWeapons(Km * WatchKm, 0.1f)) { T += 0.1f; } return T; };
	TestFalse(TEXT("Out of reach she has none up"), Borg->ArmWeapons(200.0 * WatchKm, 0.1f));
	const float First = Charges(110.0), Again = Charges(130.0); Borg->ArmWeapons(150.0 * WatchKm, 0.1f); const float After = Charges(110.0);
	TestTrue(*FString::Printf(TEXT("Charged in %.1f s, then %.1f, and after the chase %.1f"), First, Again, After), FMath::Abs(First - Borg->ChargeSeconds) < 0.3f && Again == 0.f && FMath::Abs(After - First) < 0.2f);
	World->RemoveFromRoot(); World->DestroyWorld(false);
	return true;
}
#endif
