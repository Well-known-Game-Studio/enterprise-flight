// Slonk - automation tests for the minds of other ships (ShipMind.h): what makes them warn, fight, run or give in, what can be
// said to them, how they fly in a fight, and how whole fights come out.
#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../ShipMind.h"
#include "../VesselDesign.h"

#ifndef SLONK_TEST_FLAGS
#define SLONK_TEST_FLAGS (EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
#endif

namespace
{
	using namespace SlonkMind;
	constexpr double MindKm = 1.0e5;

	/** A mind with a ship about it: her shields and hull, and the other ship as she sees it. */
	struct FHead
	{
		FMind Mind; FOther Other; FOwn Own; TArray<ESay> Said; float Now = 0.f;
		explicit FHead(EStarshipClass Class, int32 Seed = 5) { Mind.Begin(NatureOf(Class, Seed), Seed); Other.RangeCm = 100.0 * MindKm; }
		const FNature& N() const { return Mind.GetNature(); }
		void Run(float Seconds, float Dt = 0.2f) { for (float T = 0.f; T < Seconds; T += Dt) { Now += Dt; Mind.Think(Dt, Other, Own); Said.Append(Mind.Says); Mind.Says.Reset(); } }
		void Hit(float Damage)
		{
			const float ToShields = Mind.ShieldsUp() ? FMath::Min(Damage, Own.Shields * N().Shields) : 0.f;
			Own.Shields -= ToShields / N().Shields; Own.Hull = FMath::Max(0.f, Own.Hull - (Damage - ToShields) / N().Hull);
			Mind.Struck(Damage / (N().Shields + N().Hull));
		}
		bool Heard(ESay What) const { return Said.Contains(What); }
		bool Say(EHail What, float Roll, float Skill = 0.5f) { const bool b = Mind.Hear(What, Roll, Skill, Other, Own); Said.Append(Mind.Says); Mind.Says.Reset(); return b; }
	};
	const TCHAR* MoodName(EMood M) { static const TCHAR* N[] = { TEXT("calm"), TEXT("warning"), TEXT("fighting"), TEXT("leaving"), TEXT("yielded") }; return N[(int32)M]; }
}

/** Sensors on her: what each makes of it, and of a captain who stops, who goes on, and who says what it is for. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkMindScanned, "Slonk.Mind.Scanned", SLONK_TEST_FLAGS)
bool FSlonkMindScanned::RunTest(const FString&)
{
	using C = EStarshipClass;
	auto Scan = [](FHead& H, float Seconds) { H.Other.bScans = true; H.Run(Seconds); };
	for (int32 i = 1; i <= (int32)C::TellariteTug; ++i)
	{
		FHead H((C)i, 40 + i); const FNature& N = H.N(); const FString Who = FString::Printf(TEXT("Class %d"), i); H.Other.bScans = true; H.Run(0.6f); TestTrue(*(Who + TEXT(" has to notice it first")), H.Said.Num() == 0);
		const bool bActs = H.Mind.ResentsScan(H.Own), bMinds = H.Mind.MindsScan(H.Own); H.Run(2.f); TestEqual(*(Who + TEXT(" speaks of it, or does not")), H.Heard(ESay::Scanned), N.Voice != EVoice::Starfleet); TestEqual(*(Who + TEXT(" minds it")), bMinds, N.Voice != EVoice::Starfleet); TestEqual(*(Who + TEXT(" acts on it, or does not")), H.Mind.GetMood() == EMood::Warning && H.Mind.IsJamming(), bActs);
		// Stopped, it is over; and it is told once, however often it is done.
		H.Other.bScans = false; H.Run(8.f); TestTrue(*(Who + TEXT(" is content when it stops")), H.Mind.GetMood() == EMood::Calm && !H.Heard(ESay::Fight) && !H.Mind.IsJamming()); if (!bActs) { H.Said.Reset(); Scan(H, 20.f); TestTrue(*(Who + TEXT(" has said it")), H.Said.Num() == 0 && H.Mind.GetMood() == EMood::Calm); TestFalse(*(Who + TEXT(" makes nothing of the whole of it")), H.Mind.Looked(H.Other, H.Own)); }
		{ FHead A((C)i, 40 + i); A.Own.Regard = 0.5f; Scan(A, 30.f); TestTrue(*(Who + TEXT(" does nothing about it when we are on good terms")), A.Mind.GetMood() == EMood::Calm && !A.Mind.ResentsScan(A.Own)); TestEqual(*(Who + TEXT(" may wonder")), A.Heard(ESay::Scanned), N.Voice == EVoice::Andorian || (N.Voice != EVoice::Starfleet && A.Mind.IsEasy())); }
		// A friend may look.
		FHead F((C)i, 40 + i); F.Own.Regard = 0.85f; Scan(F, 30.f); TestTrue(*(Who + TEXT(" lets a friend look")), F.Said.Num() == 0 && F.Mind.GetMood() == EMood::Calm);
	}
	// A Klingon scanned from end to end against her word has her last word, and then does as she said.
	{ FHead H(C::D7); H.Own.Regard = -0.3f; Scan(H, 3.f); TestTrue(TEXT("Done against her word"), H.Mind.Looked(H.Other, H.Own)); H.Other.bScans = false; H.Run(0.4f); TestTrue(TEXT("She says so, and waits"), H.Heard(ESay::Looked) && H.Mind.GetMood() == EMood::Warning && H.Mind.AwaitsAnswer() && !H.Mind.IsJamming()); TestFalse(TEXT("It is done the once"), H.Mind.Looked(H.Other, H.Own)); H.Run(20.f); TestTrue(TEXT("and fights, if she gets no answer"), H.Mind.GetMood() == EMood::Fighting && !H.Heard(ESay::Satisfied)); }
	{ FHead H(C::D7); H.Own.Regard = -0.3f; Scan(H, 3.f); H.Mind.Looked(H.Other, H.Own); H.Other.bScans = false; H.Run(1.f); TestTrue(TEXT("Told that we are going, she waits for it"), H.Say(EHail::Withdraw, 0.f)); H.Run(20.f); TestTrue(TEXT("with no shot fired"), H.Mind.GetMood() != EMood::Fighting); }
	{ FHead H(C::D7); H.Own.Regard = -0.3f; H.Other.Might = 4.f; Scan(H, 3.f); H.Mind.Looked(H.Other, H.Own); H.Other.bScans = false; H.Run(60.f); TestTrue(TEXT("One who dares not says what she thinks, and leaves it at that"), H.Mind.GetMood() != EMood::Fighting && H.Heard(ESay::Looked)); }
	// The sly and the wary have been seen, and are off.
	{ FHead H(C::RomulanBirdOfPrey); H.Own.Regard = -0.35f; Scan(H, 3.f); H.Mind.Looked(H.Other, H.Own); H.Run(1.f); TestTrue(TEXT("A Romulan goes"), H.Mind.GetMood() == EMood::Leaving && H.Heard(ESay::Looked)); }
	// Told what it is for, she lets us look; and after that we may.
	{ FHead H(C::D7); Scan(H, 3.f); TestTrue(TEXT("We mean no harm by it"), H.Say(EHail::Peace, 0.f)); H.Said.Reset(); H.Run(30.f); TestTrue(TEXT("She lets us look"), H.Mind.GetMood() == EMood::Calm && H.Said.Num() == 0 && !H.Mind.MindsScan(H.Own)); TestFalse(TEXT("and has nothing to say of it after"), H.Mind.Looked(H.Other, H.Own)); }
	// At odds with us already, she has that against us too.
	{ FHead H(C::D7); H.Own.Regard = -0.3f; H.Other.bLocked = true; H.Run(4.f); TestTrue(TEXT("Aimed at, she says so"), H.Heard(ESay::Locked) && !H.Mind.IsJamming()); Scan(H, 2.f); TestTrue(TEXT("and scanned as well, that"), H.Heard(ESay::Scanned) && H.Mind.IsJamming() && H.Mind.Looked(H.Other, H.Own)); }
	// Locked on and scanned in one: she speaks of the scan, and, that stopped, of the lock, with time to take that off as well.
	for (const bool bOff : { true, false })
	{
		FHead H(C::D7); H.Own.Regard = -0.3f; H.Other.bLocked = true; Scan(H, 2.f); TestTrue(TEXT("Of the scan first"), H.Heard(ESay::Scanned) && !H.Heard(ESay::Locked)); H.Other.bScans = false; H.Run(3.f); TestTrue(TEXT("Then of the lock"), H.Heard(ESay::Locked) && H.Mind.GetMood() == EMood::Warning && H.Mind.AwaitsAnswer());
		H.Run(6.f); TestTrue(TEXT("There is time to put it right"), H.Mind.GetMood() == EMood::Warning); H.Other.bLocked = !bOff; H.Run(bOff ? 9.f : 30.f); TestTrue(bOff ? TEXT("and then it is settled") : TEXT("and she does not wait for ever"), H.Mind.GetMood() == (bOff ? EMood::Calm : EMood::Fighting)); TestEqual(TEXT("It is said once"), H.Said.FilterByPredicate([](ESay X) { return X == ESay::Locked; }).Num(), 1);
	}
	// Who leaves it at that, having been scanned to the end, has the lock against us still.
	{ FHead H(C::D7); H.Own.Regard = -0.05f; H.Other.bLocked = true; Scan(H, 2.f); H.Other.bScans = false; H.Run(3.f); TestTrue(TEXT("Of the lock"), H.Heard(ESay::Locked)); Scan(H, 2.f); TestTrue(TEXT("Scanned to the end"), H.Mind.Looked(H.Other, H.Own) && H.Mind.GetMood() == EMood::Calm); H.Other.bScans = false; H.Said.Reset(); H.Run(1.f); TestTrue(TEXT("she says so again"), H.Heard(ESay::Locked) && H.Mind.GetMood() == EMood::Warning); }
	// A fight later it is all new: neither what was said of it counts any more, nor the leave that was given.
	for (const bool bPeace : { false, true })
	{
		FHead H(C::D7); H.Own.Regard = -0.3f; Scan(H, 3.f); if (bPeace) { H.Say(EHail::Peace, 0.f); } H.Other.bScans = false; H.Run(2.f); H.Hit(20.f); H.Run(1.f); TestTrue(TEXT("Fired on, she fights"), H.Mind.GetMood() == EMood::Fighting);
		H.Other.bGone = true; H.Run(2.f); TestTrue(TEXT("We are gone"), H.Mind.GetMood() == EMood::Calm); H.Other.bGone = false; H.Said.Reset(); H.Run(5.f); Scan(H, 3.f); TestTrue(bPeace ? TEXT("No leave is left") : TEXT("She says it again"), H.Heard(ESay::Scanned) && H.Mind.IsJamming());
	}
	// In the middle of a fight nobody minds that.
	{ FHead H(C::D7); H.Hit(20.f); H.Run(1.f); H.Said.Reset(); Scan(H, 5.f); TestFalse(TEXT("In a fight nobody speaks of it"), H.Heard(ESay::Scanned) || H.Mind.Looked(H.Other, H.Own)); }
	// Nor does a promise not to fight have to do with it.
	{ FHead H(C::D7); H.Hit(5.f); H.Run(3.f); H.Say(EHail::Peace, 0.f); H.Run(1.f); H.Said.Reset(); Scan(H, 3.f); TestTrue(TEXT("There is peace between us, and she minds it all the same"), H.Mind.GetMood() == EMood::Warning && H.Heard(ESay::Scanned)); }
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkMindTemper, "Slonk.Mind.Temper", SLONK_TEST_FLAGS)
bool FSlonkMindTemper::RunTest(const FString&)
{
	using C = EStarshipClass;
	auto Mood = [this](const TCHAR* What, const FHead& H, EMood Want) { TestTrue(*FString::Printf(TEXT("%s: %s"), What, MoodName(H.Mind.GetMood())), H.Mind.GetMood() == Want); };
	// Left alone, everybody is about their own business, and says nothing.
	for (int32 i = 1; i <= (int32)C::TellariteTug; ++i)
	{
		FHead H((C)i, 40 + i); H.Run(120.f);
		TestTrue(*FString::Printf(TEXT("Class %d left alone is calm and quiet"), i), H.Mind.GetMood() == EMood::Calm && H.Said.Num() == 0 && !H.Mind.ShieldsUp());
	}
	// One blow, out of nothing.
	{ FHead H(C::D7); H.Hit(20.f); H.Run(0.4f); Mood(TEXT("A Klingon hit fights"), H, EMood::Fighting); TestTrue(TEXT("with her shields up, and her weapons not yet"), H.Mind.ShieldsUp() && H.Mind.IsArming() && !H.Mind.WeaponsFree() && H.Mind.WeBegan()); H.Run(4.f); TestTrue(TEXT("but soon"), H.Mind.WeaponsFree()); }
	{ FHead H(C::RomulanBirdOfPrey); H.Hit(20.f); H.Run(1.f); Mood(TEXT("A Romulan hit fights"), H, EMood::Fighting); TestTrue(TEXT("and is not to be seen"), H.Mind.WantsCloak() && !H.Mind.WeaponsFree()); H.Run(12.f); TestTrue(TEXT("till she fires"), !H.Mind.WantsCloak() && H.Mind.WeaponsFree()); }
	{ FHead H(C::Freighter); H.Hit(20.f); H.Run(0.4f); Mood(TEXT("A freighter hit runs"), H, EMood::Leaving); TestTrue(TEXT("and cries for help"), H.Heard(ESay::Help)); }
	{ FHead H(C::OrionPirate); H.Other.Might = 2.f; H.Hit(20.f); H.Run(0.4f); Mood(TEXT("An Orion hit by a stronger ship runs"), H, EMood::Leaving); }
	{ FHead H(C::OrionPirate); H.Other.Might = 0.8f; H.Hit(20.f); H.Run(0.4f); Mood(TEXT("and by a weaker one fights"), H, EMood::Fighting); }
	{
		FHead H(C::Constitution); H.Hit(20.f); H.Run(1.f); Mood(TEXT("Starfleet hit asks us to stop"), H, EMood::Warning);
		TestTrue(TEXT("in so many words, with her shields up"), H.Heard(ESay::Protest) && H.Mind.ShieldsUp());
		H.Run(20.f); Mood(TEXT("and takes it for a mistake if we do"), H, EMood::Calm);
		TestFalse(TEXT("without a shot"), H.Heard(ESay::Fight));
	}
	{ FHead H(C::Constitution); for (int32 i = 0; i < 20; ++i) { H.Hit(5.f); H.Run(0.2f); } Mood(TEXT("Hit and hit again she defends herself"), H, EMood::Fighting); H.Run(12.f); Mood(TEXT("and leaves off when we do"), H, EMood::Calm); TestTrue(TEXT("saying so"), H.Heard(ESay::Truce)); }
	{ FHead H(C::Constitution); H.Hit(0.25f * (H.N().Hull + H.N().Shields)); H.Run(0.4f); H.Hit(10.f); H.Run(0.4f); Mood(TEXT("Hurt badly at the first blow she does not wait"), H, EMood::Fighting); }
	{ FHead H(C::D7); H.Mind.Alarmed(); H.Run(0.4f); Mood(TEXT("With one of her own fired on beside her she is on her guard"), H, EMood::Warning); }
	return true;
}

// What a ship does whose weapons, or engines, have been shot from under her while her hull still holds.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkMindSpent, "Slonk.Mind.Spent", SLONK_TEST_FLAGS)
bool FSlonkMindSpent::RunTest(const FString&)
{
	using C = EStarshipClass;
	auto Fighting = [this](FHead& H) { H.Other.Might = 0.8f; H.Hit(20.f); H.Run(0.4f); TestTrue(TEXT("She fights"), H.Mind.GetMood() == EMood::Fighting); };
	{ FHead H(C::D7); Fighting(H); H.Own.bArmed = false; H.Run(4.6f); H.Own.bArmed = true; H.Run(3.f); H.Own.bArmed = false; H.Run(4.6f); TestTrue(TEXT("Seconds without power are nothing to give up for"), H.Mind.GetMood() == EMood::Fighting); }
	{ FHead H(C::D7); Fighting(H); H.Own.bArmed = false; H.Run(8.f); TestTrue(TEXT("Nothing left to fire, she goes"), H.Mind.GetMood() == EMood::Leaving && H.Heard(ESay::Leave)); }
	{ FHead H(C::D7); Fighting(H); H.Own.bArmed = false; H.Own.bAdrift = true; H.Run(8.f); H.Hit(1.f); H.Run(1.f); TestTrue(TEXT("A Klingon does not give in for want of engines"), H.Mind.GetMood() == EMood::Leaving && !H.Heard(ESay::Yield)); }
	{ FHead H(C::OrionPirate); Fighting(H); H.Own.bArmed = false; H.Run(8.f); TestTrue(TEXT("One who gives in at times still runs while she can"), H.Mind.GetMood() == EMood::Leaving); }
	{ FHead H(C::OrionPirate); Fighting(H); H.Own.bArmed = false; H.Own.bAdrift = true; H.Run(8.f); TestTrue(TEXT("and gives in when she cannot"), H.Mind.GetMood() == EMood::Yielded && H.Heard(ESay::Yield)); }
	{ FHead H(C::Freighter); H.Own.bArmed = false; H.Hit(20.f); H.Run(0.4f); TestTrue(TEXT("A freighter runs"), H.Mind.GetMood() == EMood::Leaving); H.Own.bAdrift = true; H.Run(4.f); TestTrue(TEXT("and would still, let be"), H.Mind.GetMood() == EMood::Leaving); H.Hit(5.f); H.Run(0.4f); TestTrue(TEXT("Hit with no engines, she gives in"), H.Mind.GetMood() == EMood::Yielded); }
	{ FHead H(C::D7); H.Own.bArmed = false; H.Run(10.f); H.Hit(5.f); H.Run(0.4f); TestTrue(TEXT("Disarmed before it begins, she does not begin it"), H.Mind.GetMood() == EMood::Leaving && !H.Heard(ESay::Fight)); }
	{ FHead H(C::D7); H.Own.bArmed = false; H.Run(10.f); H.Mind.Ordered(); TestTrue(TEXT("nor when she is asked to"), H.Mind.GetMood() == EMood::Calm); H.Own.bArmed = true; H.Run(0.4f); H.Mind.Ordered(); TestTrue(TEXT("Mended, she does"), H.Mind.GetMood() == EMood::Fighting); }
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkMindWarnings, "Slonk.Mind.Warnings", SLONK_TEST_FLAGS)
bool FSlonkMindWarnings::RunTest(const FString&)
{
	using C = EStarshipClass;
	auto Mood = [this](const TCHAR* What, const FHead& H, EMood Want) { TestTrue(*FString::Printf(TEXT("%s: %s"), What, MoodName(H.Mind.GetMood())), H.Mind.GetMood() == Want); };
	// Near a Klingon whose people have nothing against us, away from her own space: nothing. In her own, she tells us to go.
	{ FHead H(C::D7); H.Own.Regard = -0.3f; H.Run(60.f); Mood(TEXT("Away from home she lets us be"), H, EMood::Calm); }
	{
		FHead H(C::D7); H.Own.Regard = -0.3f; H.Own.bHome = true; H.Run(1.f); Mood(TEXT("At home she tells us to go"), H, EMood::Warning);
		TestTrue(TEXT("and waits for an answer"), H.Heard(ESay::KeepOff) && H.Mind.AwaitsAnswer() && H.Mind.PatienceLeft() > 10.f);
		H.Run(H.N().Patience * 0.8f); Mood(TEXT("For as long as she said"), H, EMood::Warning);
		H.Run(H.N().Patience * 0.4f); Mood(TEXT("and no longer"), H, EMood::Fighting); TestFalse(TEXT("It was she who began it"), H.Mind.WeBegan());
	}
	{ FHead H(C::D7); H.Own.bHome = true; H.Run(3.f); H.Other.RangeCm = H.N().SpaceCm * 1.3; H.Run(6.f); Mood(TEXT("Gone, she is satisfied"), H, EMood::Calm); TestTrue(TEXT("and says so"), H.Heard(ESay::Satisfied)); H.Other.RangeCm = 100.0 * MindKm; H.Run(60.f); Mood(TEXT("and does not start again at once"), H, EMood::Calm); }
	{ FHead H(C::D7); H.Own.Regard = 0.5f; H.Own.bHome = true; H.Run(60.f); Mood(TEXT("A friend may come as near as they like"), H, EMood::Calm); }
	{ FHead H(C::D7); H.Own.Regard = -0.9f; H.Run(1.f); Mood(TEXT("A sworn enemy is not wanted anywhere"), H, EMood::Warning); }
	{ FHead H(C::D7); H.Own.bHome = true; H.Other.bGone = true; H.Run(30.f); Mood(TEXT("Somebody passing at warp is nobody's affair"), H, EMood::Calm); }
	// Weapons locked on them: everybody has something to say about that, and most no more than say it.
	for (const C Class : { C::Constitution, C::VulcanCruiser, C::TellariteCruiser, C::AndorianCruiser, C::D7, C::OrionPirate, C::Freighter })
	{
		FHead H(Class); H.Own.Regard = 0.4f; H.Other.bLocked = true; H.Run(2.f); Mood(TEXT("A lock for a moment is let go by"), H, EMood::Calm);
		H.Run(2.f); TestTrue(*FString::Printf(TEXT("Class %d minds being aimed at"), (int32)Class), H.Heard(ESay::Locked));
		H.Run(5.f); H.Other.bLocked = false; H.Run(8.f); Mood(TEXT("and is content when it is let go"), H, EMood::Calm);
	}
	{ FHead H(C::Constitution); H.Other.bLocked = true; H.Run(120.f); Mood(TEXT("Starfleet does not fire first"), H, EMood::Warning); TestTrue(TEXT("nor threaten to"), H.Mind.PatienceLeft() == 0.f); }
	{ FHead H(C::D7); H.Other.bLocked = true; H.Run(60.f); Mood(TEXT("A Klingon aimed at for a minute does"), H, EMood::Fighting); }
	{ FHead H(C::D7); H.Other.bLocked = true; H.Other.Might = 5.f; H.Run(60.f); Mood(TEXT("but not at five times her strength"), H, EMood::Leaving); }
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkMindHails, "Slonk.Mind.Hails", SLONK_TEST_FLAGS)
bool FSlonkMindHails::RunTest(const FString&)
{
	using C = EStarshipClass;
	auto Mood = [this](const TCHAR* What, const FHead& H, EMood Want) { TestTrue(*FString::Printf(TEXT("%s: %s"), What, MoodName(H.Mind.GetMood())), H.Mind.GetMood() == Want); };
	{ FHead H(C::D7); TestTrue(TEXT("A good day may always be wished"), H.Say(EHail::Greet, 0.99f) && H.Heard(ESay::Greet)); TestFalse(TEXT("and there is nobody to surrender to"), H.Mind.CanHear(EHail::Strike)); }
	// Told to go, we say that we are going: she holds her fire while we do, and no longer.
	{
		FHead H(C::D7); H.Own.bHome = true; H.Run(2.f); TestTrue(TEXT("Going is all she asked"), H.Mind.Odds(EHail::Withdraw, 0.f, H.Other, H.Own) >= 1.f && H.Say(EHail::Withdraw, 0.999f));
		H.Run(40.f); Mood(TEXT("She waits for it"), H, EMood::Warning); H.Other.RangeCm = 1000.0 * MindKm; H.Run(6.f); Mood(TEXT("and is satisfied"), H, EMood::Calm);
	}
	{ FHead H(C::D7); H.Own.bHome = true; H.Run(2.f); H.Say(EHail::Withdraw, 0.5f); H.Run(50.f); Mood(TEXT("Saying it and staying does not do"), H, EMood::Fighting); TestFalse(TEXT("and is not our beginning it"), H.Mind.WeBegan()); }
	// Peace: made, it lasts; refused, she is deaf for a little, and harder to talk to.
	{
		FHead H(C::D7); H.Hit(20.f); H.Run(10.f);
		const float First = H.Mind.Odds(EHail::Peace, 0.5f, H.Other, H.Own);
		TestFalse(TEXT("A bad roll"), H.Say(EHail::Peace, 0.99f)); TestTrue(TEXT("is refused, and she will hear no more of it for now"), H.Heard(ESay::Refuse) && !H.Mind.CanHear(EHail::Peace) && H.Mind.DeafLeft() > 5.f);
		H.Run(11.f); TestTrue(TEXT("and is less likely after"), H.Mind.CanHear(EHail::Peace) && H.Mind.Odds(EHail::Peace, 0.5f, H.Other, H.Own) < First);
		TestTrue(TEXT("A good one"), H.Say(EHail::Peace, 0.f)); Mood(TEXT("makes peace"), H, EMood::Calm); H.Own.bHome = true; H.Run(200.f); Mood(TEXT("that holds"), H, EMood::Calm);
		H.Hit(10.f); H.Run(0.4f); Mood(TEXT("till we break it"), H, EMood::Fighting);
	}
	// What moves the odds, and which way.
	{
		FHead H(C::D7); H.Hit(20.f); H.Run(10.f);
		auto Peace = [&H](float Skill) { return H.Mind.Odds(EHail::Peace, Skill, H.Other, H.Own); }; auto Down = [&H]() { return H.Mind.Odds(EHail::StandDown, 0.5f, H.Other, H.Own); };
		const float P = Peace(0.5f), D = Down();
		TestTrue(TEXT("Somebody good at it speaks better"), Peace(1.f) > P && Peace(0.f) < P);
		H.Other.bLocked = true; TestTrue(TEXT("Words are worth less with a lock behind them"), Peace(0.5f) < P); H.Other.bLocked = false;
		H.Own.Regard = 0.6f; TestTrue(TEXT("and more to a friend"), Peace(0.5f) > P); H.Own.Regard = 0.f;
		H.Other.Might = 3.f; TestTrue(TEXT("The stronger we are the sooner she stands down"), Down() > D); H.Other.Might = 1.f;
		H.Own.Hull = 0.4f; H.Own.Shields = 0.f; TestTrue(TEXT("and the worse she is hurt"), Down() > D + 0.2f);
	}
	// Told to stand down, badly hurt: she strikes, and is let live; a Klingon never strikes, and goes.
	{
		FHead H(C::OrionPirate); H.Other.Might = 0.8f; H.Hit(20.f); H.Run(3.f); H.Own.Hull = 0.55f; H.Own.Shields = 0.1f;
		TestTrue(TEXT("Told to stand down she does"), H.Say(EHail::StandDown, 0.f)); Mood(TEXT("and strikes"), H, EMood::Yielded);
		TestTrue(TEXT("with nothing up and nothing hot"), !H.Mind.ShieldsUp() && !H.Mind.WeaponsFree() && H.Mind.GetMove() == EMove::Stand);
		H.Run(70.f); Mood(TEXT("Let live, she goes home"), H, EMood::Leaving); TestTrue(TEXT("and was spared"), H.Mind.WasSpared());
	}
	// Struck in a running fight, she waits to see what we do though we are far past her by the time she has stopped; and then goes.
	{
		FHead H(C::OrionPirate); H.Other.Might = 0.8f; H.Hit(20.f); H.Run(3.f); H.Own.Hull = 0.1f; H.Run(0.4f); H.Other.RangeCm = 1000.0 * MindKm;
		H.Run(20.f); Mood(TEXT("She waits"), H, EMood::Yielded); H.Run(15.f); Mood(TEXT("and is let go"), H, EMood::Leaving); TestTrue(TEXT("and was spared for it"), H.Mind.WasSpared());
	}
	{ FHead H(C::D7); H.Hit(20.f); H.Run(3.f); H.Own.Hull = 0.4f; H.Say(EHail::StandDown, 0.f); Mood(TEXT("A Klingon goes sooner than strike"), H, EMood::Leaving); }
	{ FHead H(C::OrionPirate); H.Other.Might = 0.8f; H.Hit(20.f); H.Run(3.f); H.Own.Hull = 0.3f; H.Say(EHail::StandDown, 0.f); H.Run(4.f); H.Hit(10.f); H.Run(0.4f); Mood(TEXT("Fired on after she has struck she runs"), H, EMood::Leaving); TestTrue(TEXT("and says what we are"), H.Heard(ESay::Betrayed)); }
	// Held under a beam after she has struck she says it once, runs, and does not strike again; and it is remembered of us till it is over.
	{
		FHead H(C::OrionPirate); H.Other.Might = 0.8f; H.Hit(20.f); H.Run(3.f); H.Own.Hull = 0.1f; H.Run(0.4f); Mood(TEXT("At the end of her hull she strikes"), H, EMood::Yielded);
		for (int32 i = 0; i < 600; ++i) { H.Mind.Struck(0.0001f); H.Run(1.f / 60.f, 1.f / 60.f); }
		int32 Struck = 0, Betrayed = 0; for (const ESay S : H.Said) { Struck += S == ESay::Yield; Betrayed += S == ESay::Betrayed; }
		TestTrue(*FString::Printf(TEXT("Ten seconds of it: struck %d time, betrayed %d"), Struck, Betrayed), Struck == 1 && Betrayed == 1 && H.Mind.GetMood() == EMood::Leaving && H.Mind.WasBetrayed());
	}
	// When it is over it is over: nothing that was done in it is still being done.
	{
		FHead H(C::D7); H.Hit(20.f); H.Run(10.f); TestTrue(TEXT("We began it"), H.Mind.WeBegan()); H.Say(EHail::Peace, 0.f); H.Run(5.f); TestFalse(TEXT("and have made it up"), H.Mind.WeBegan() || H.Mind.WasSpared() || H.Mind.WasBetrayed());
	}
	// What was on its way when peace was made is not a new blow, and what comes after it is.
	{ FHead H(C::D7); H.Hit(20.f); H.Run(10.f); H.Say(EHail::Peace, 0.f); H.Hit(5.f); H.Run(1.f); Mood(TEXT("A beam not yet off when we made it up is let pass"), H, EMood::Calm); H.Run(3.f); H.Hit(5.f); H.Run(0.4f); Mood(TEXT("and one after that is not"), H, EMood::Fighting); }
	// Nor can a fight be put off for ever by saying that we are going.
	{ FHead H(C::D7); H.Hit(20.f); H.Run(10.f); const float First = H.Mind.Odds(EHail::Withdraw, 0.5f, H.Other, H.Own); H.Say(EHail::Withdraw, 0.f); H.Run(3.f); H.Hit(5.f); H.Run(10.f); Mood(TEXT("Said and not done, and a shot with it"), H, EMood::Fighting); TestTrue(TEXT("She is slower to believe it"), H.Mind.Odds(EHail::Withdraw, 0.5f, H.Other, H.Own) < First - 0.15f); }
	// A shot in the first moments of a warning is a shot, even to one that waits to see what it was.
	{ FHead H(C::VulcanCruiser); H.Other.bLocked = true; H.Run(5.f); Mood(TEXT("A Vulcan with our weapons on her asks why"), H, EMood::Warning); H.Hit(5.f); H.Run(0.4f); TestTrue(TEXT("and one shot is our beginning it"), H.Mind.WeBegan()); }
	// Going is believed the first time.
	{ FHead H(C::D7); H.Own.bHome = true; H.Run(2.f); H.Say(EHail::Withdraw, 0.f); H.Run(5.f); const float Second = H.Mind.Odds(EHail::Withdraw, 0.f, H.Other, H.Own); H.Say(EHail::Withdraw, 0.f); TestTrue(*FString::Printf(TEXT("Said again it is worth less: %.2f, then %.2f"), Second, H.Mind.Odds(EHail::Withdraw, 0.f, H.Other, H.Own)), Second < 0.7f && H.Mind.Odds(EHail::Withdraw, 0.f, H.Other, H.Own) < 0.3f); }
	// A lock let go is not complained of afterwards.
	{ FHead H(C::VulcanCruiser); H.Hit(5.f); H.Run(1.f); H.Say(EHail::Peace, 0.f); H.Other.bLocked = true; H.Run(280.f); H.Other.bLocked = false; H.Said.Reset(); H.Run(60.f); TestFalse(TEXT("A lock released is not complained of"), H.Heard(ESay::Locked)); }
	// We strike.
	{ FHead H(C::D7); H.Hit(20.f); H.Run(5.f); TestTrue(TEXT("Our striking is taken"), H.Say(EHail::Strike, 0.99f)); Mood(TEXT("and she is done with us"), H, EMood::Leaving); TestTrue(TEXT("having won"), H.Heard(ESay::Won)); }
	{ FHead H(C::D7); H.Hit(20.f); H.Run(5.f); H.Other.bBeaten = true; H.Run(0.4f); Mood(TEXT("So she is when we can fight no more"), H, EMood::Leaving); TestTrue(TEXT("and says so"), H.Heard(ESay::Won)); }
	// Every people has something of its own to say for everything there is to say.
	TSet<FString> Lines; int32 N = 0;
	for (int32 v = 0; v < (int32)EVoice::Count; ++v) { for (int32 s = 0; s < (int32)ESay::Count; ++s) { for (int32 k = 0; k < 2; ++k) { const FString L = Speech((EVoice)v, (ESay)s, k); ++N; Lines.Add(L); TestTrue(*FString::Printf(TEXT("Voice %d, line %d.%d ends like a sentence: %s"), v, s, k, *L), L.Len() > 2 && (L.EndsWith(TEXT(".")) || L.EndsWith(TEXT("!")) || L.EndsWith(TEXT("?")))); } } }
	TestEqual(TEXT("No two of them the same"), Lines.Num(), N);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkMindHelm, "Slonk.Mind.Helm", SLONK_TEST_FLAGS)
bool FSlonkMindHelm::RunTest(const FString&)
{
	using C = EStarshipClass;
	for (const C Class : { C::D7, C::RomulanBirdOfPrey, C::OrionInterceptor, C::Constitution, C::Dderidex, C::Freighter })
	{
		const FNature N = NatureOf(Class, 3); const double Keep = (SlonkDesign::WorkingLength(Class) + 30500.0) * 0.7;
		const TCHAR* Name = SlonkDesign::ClassName(Class);
		FHelm Helm; Helm.Begin(77);
		FVector Rel(300.0 * MindKm, 40.0 * MindKm, 5.0 * MindKm), Vel(0.0), Face(FVector::ForwardVector);
		const float Dt = 1.f / 30.f; double Nearest = 1.0e12; float Arrived = -1.f, InReach = 0.f, Bearing = 0.f, Fought = 0.f; double Jerk = 0.0, Fastest = 0.0;
		for (float T = 0.f; T < 300.f; T += Dt)
		{
			const FVector Was = Vel; Helm.Fly(Dt, N, EMove::Attack, Keep, Rel, Vel, Face);
			Nearest = FMath::Min(Nearest, Rel.Size());
			if (Rel.Size() < N.BeamCm && Arrived < 0.f) { Arrived = T; }
			if (Arrived >= 0.f && T > Arrived + 20.f)
			{
				Fought += Dt; if (Rel.Size() < N.BeamCm) { InReach += Dt; if (N.bGreat || FVector::DotProduct(Face, -Rel.GetSafeNormal()) > 0.7) { Bearing += Dt; } }
				Fastest = FMath::Max(Fastest, Vel.Size()); Jerk = FMath::Max(Jerk, (Vel - Was).Size() / Dt);
			}
		}
		TestTrue(*FString::Printf(TEXT("%s, 300 km off, is within reach in %.0f s"), Name, Arrived), Arrived > 5.f && Arrived < 90.f);
		TestTrue(*FString::Printf(TEXT("%s never touches them: %.2f km, may come to %.2f"), Name, Nearest / MindKm, Keep / MindKm), Nearest >= Keep * 0.999);
		TestTrue(*FString::Printf(TEXT("%s stays about them: in reach %.0f%% of the time"), Name, 100.f * InReach / Fought), InReach > Fought * 0.9f);
		TestTrue(*FString::Printf(TEXT("%s has her guns on them %.0f%% of the time"), Name, 100.f * Bearing / Fought), Bearing > Fought * 0.3f);
		TestTrue(*FString::Printf(TEXT("%s flies like a ship: %.0f m/s at most, %.0f m/s2"), Name, Fastest / 100.0, Jerk / 100.0), Fastest < N.SpeedCmS * 2.0 && Jerk < N.AccelCmS2 * 4.0);
		// Away: further off every second, and out of reach within the half minute.
		FHelm Run; Run.Begin(78); FVector R(4.0 * MindKm, 0.0, 0.0), V(0.0); double Last = R.Size(); bool bOpening = true; float Clear = -1.f;
		for (float T = 0.f; T < 60.f; T += Dt) { Run.Fly(Dt, N, EMove::Away, Keep, R, V, Face); bOpening &= R.Size() >= Last - 1.0; Last = R.Size(); if (Clear < 0.f && Last > 30.0 * MindKm) { Clear = T; } }
		TestTrue(*FString::Printf(TEXT("%s runs: past thirty kilometres in %.0f s, %.0f km off in a minute"), Name, Clear, Last / MindKm), bOpening && Clear > 3.f && Clear < 45.f);
		// Lying to, she stops and stays.
		FHelm Lie; Lie.Begin(79); R = FVector(20.0 * MindKm, 0.0, 0.0); V = FVector(0.0, 3.0e4, 0.0);
		for (float T = 0.f; T < 30.f; T += Dt) { Lie.Fly(Dt, N, EMove::Stand, Keep, R, V, Face); }
		TestTrue(*FString::Printf(TEXT("%s lying to is still, with her bow to them"), Name), V.Size() < 1.0 && FVector::DotProduct(Face, -R.GetSafeNormal()) > 0.999);
	}
	return true;
}

// Whole fights, against a plain picture of the Enterprise: two banks of phasers, sixty a second for six seconds in fourteen, on whatever
// is within thirty kilometres; a torpedo every second and a half within twelve, of which some hit; four shields of a hundred that come
// back when nothing has struck for four seconds; and a hull of two hundred.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkMindDuels, "Slonk.Mind.Duels", SLONK_TEST_FLAGS)
bool FSlonkMindDuels::RunTest(const FString&)
{
	using C = EStarshipClass;
	struct FEnd { float Seconds = 0.f, Us = 1.f; EMood Her = EMood::Calm; bool bDead = false; };
	auto Duel = [](C Class, int32 Seed, float Aim)
	{
		FEnd E; FHead H(Class, Seed); FRandomStream R(Seed * 7 + 1); const FNature& N = H.N(); FHelm Helm; Helm.Begin(Seed);
		const double Keep = (SlonkDesign::WorkingLength(Class) + 30500.0) * 0.7; const float Dt = 0.1f;
		FVector Rel(25.0 * MindKm, 3.0 * MindKm, 1.0 * MindKm), Vel(0.0), Face; float Facing[4] = { 100.f, 100.f, 100.f, 100.f }, Hull = 200.f, SinceHit = 100.f, Phaser = 0.f, Tube = 2.f, Beam = 0.f, Torp = 4.f;
		H.Other.bLocked = true; H.Other.Might = FMath::Min(FNature::MightOf(50.f, 600.f) / FMath::Max(N.Might(), 1.f), 1.f);   // (as among enough of her own to try it)
		 H.Hit(15.f);
		for (float T = 0.f; T < 600.f; T += Dt)
		{
			E.Seconds = T; SinceHit += Dt; H.Other.RangeCm = Rel.Size(); H.Other.bBeaten = Hull <= 5.f;
			H.Run(Dt * 0.5f, Dt); Helm.Fly(Dt, N, H.Mind.GetMove(), Keep, Rel, Vel, Face);
			const EMood M = H.Mind.GetMood(); E.Her = M;
			if (M != EMood::Fighting && M != EMood::Warning) { break; }
			Phaser += Dt; if (Phaser > 14.f) { Phaser = 0.f; }
			if (Phaser < 6.f && Rel.Size() < 30.0 * MindKm && !H.Mind.WantsCloak()) { H.Hit(60.f * Dt * Aim); }
			Tube -= Dt; if (Tube <= 0.f && Rel.Size() < 12.0 * MindKm && !H.Mind.WantsCloak()) { Tube = 1.6f; if (R.FRand() < Aim * 0.6f) { H.Hit(60.f); } }
			if (H.Own.Hull <= 0.f) { E.bDead = true; break; }
			if (H.Mind.WeaponsFree() && Rel.Size() < N.BeamCm && (N.bGreat || FVector::DotProduct(Face, -Rel.GetSafeNormal()) > 0.7))
			{
				const int32 F = FMath::Abs(Rel.X) > FMath::Abs(Rel.Y) ? (Rel.X > 0 ? 0 : 1) : (Rel.Y > 0 ? 3 : 2); float D = 0.f;
				Beam += Dt; if (Beam > N.BeamSeconds + N.BeamPause) { Beam = 0.f; } if (Beam < N.BeamSeconds) { D += N.BeamDps * Dt; }
				Torp -= Dt; if (N.TorpedoDamage > 0.f && Torp <= 0.f) { Torp = N.TorpedoSeconds; D += N.TorpedoDamage * 0.8f; }
				if (D > 0.f) { const float S = FMath::Min(D, Facing[F]); Facing[F] -= S; Hull -= (D - S); SinceHit = 0.f; }
			}
			if (SinceHit > 4.f) { for (float& S : Facing) { S = FMath::Min(100.f, S + 5.f * Dt); } }
		}
		E.Us = FMath::Max(Hull, 0.f) / 200.f; return E;
	};
	struct FCase { C Class; float Least, Most; };
	for (const FCase& Case : { FCase{ C::OrionInterceptor, 3.f, 60.f }, FCase{ C::OrionPirate, 10.f, 120.f }, FCase{ C::D7, 20.f, 180.f }, FCase{ C::KtingaFlagship, 30.f, 240.f }, FCase{ C::RomulanBirdOfPrey, 12.f, 150.f }, FCase{ C::Dderidex, 40.f, 400.f } })
	{
		// Against somebody who shoots fairly well, a fight lasts long enough to be one, and ends.
		TArray<float> Took; float Worst = 1.f, Sum = 0.f; int32 Beaten = 0, Dead = 0, Gone = 0, Struck = 0;
		for (int32 s = 1; s <= 20; ++s) { const FEnd E = Duel(Case.Class, s * 31, 0.7f); Took.Add(E.Seconds); Worst = FMath::Min(Worst, E.Us); Sum += E.Us; Beaten += E.Us <= 0.03f ? 1 : 0; Dead += E.bDead ? 1 : 0; Gone += E.Her == EMood::Leaving && E.Us > 0.03f && !E.bDead ? 1 : 0; Struck += E.Her == EMood::Yielded ? 1 : 0; }
		Took.Sort();
		const FString What = FString::Printf(TEXT("%s: %.0f to %.0f s, middling %.0f; our hull %.0f%% on the whole, %.0f%% at worst; we lost %d; she ran %d, struck %d, died %d"), SlonkDesign::ClassName(Case.Class), Took[0], Took.Last(), Took[10], Sum * 5.f, Worst * 100.f, Beaten, Gone, Struck, Dead);
		AddInfo(What);
		TestTrue(*What, Took[10] >= Case.Least && Took[10] <= Case.Most && Took.Last() < 590.f);
	}
	// Somebody who sits there and does not shoot is beaten, not killed at a stroke: with time to say something.
	for (const C Class : { C::D7, C::RomulanStormwing, C::KtingaFlagship })
	{
		TArray<float> Took; int32 Beaten = 0; for (int32 s = 1; s <= 10; ++s) { const FEnd E = Duel(Class, s * 17, 0.f); Took.Add(E.Seconds); Beaten += E.Us <= 0.03f ? 1 : 0; } Took.Sort();
		const FString What = FString::Printf(TEXT("%s against somebody who does not fire back: %d of 10 won, in %.0f to %.0f s"), SlonkDesign::ClassName(Class), Beaten, Took[0], Took.Last());
		AddInfo(What); TestTrue(*What, Beaten == 10 && Took[0] > 40.f && Took.Last() < 600.f);
	}
	return true;
}
#endif
