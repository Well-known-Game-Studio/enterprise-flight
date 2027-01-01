// Slonk - automation tests for ambushes and calls for help (Snare.h, SnareComponent.h): there is always a sign, what a good crew and
// a careful captain make of it, how they come out of it, and what a probe and a sweep find.
#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../CloakContact.h"
#include "../ContactWatch.h"
#include "../GameClock.h"
#include "../PhaserBeam.h"
#include "../PhotonTorpedo.h"
#include "../PlanetBody.h"
#include "../Snare.h"
#include "../SnareComponent.h"
#include "../SpaceTraffic.h"
#include "../Standing.h"
#include "../StarshipWeaponsComponent.h"
#include "../WarpDriveComponent.h"
#include "SlonkMeeting.h"
#include "Engine/GameInstance.h"
#include "EngineUtils.h"

#ifndef SLONK_TEST_FLAGS
#define SLONK_TEST_FLAGS (EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
#endif

using namespace SlonkSnare;
using SlonkMind::EMood;
using SlonkMind::ETemper;

namespace
{
	/** One played out by itself: the watch raises the shields when it is sure, or they are up from the first. */
	struct FPlay
	{
		FSnare S; FNow Now; float T = 0.f, Struck = -1.f; bool bWatch = true;
		FPlay(EKind Kind, ETemper Temper, bool bMeans, int32 Seed, float Wits, bool bUp = false) { S.Begin(Kind, Temper, bMeans, Seed); Now.Wits = Wits; Now.bShields = bUp; }
		void Run(float Seconds) { for (float U = 0.f; U < Seconds && S.IsOn(); U += 0.25f) { T += 0.25f; S.Look(0.25f, Now); if (bWatch && S.Suspicion() >= Sure) { Now.bShields = true; } if (S.GetStage() == EStage::Struck) { Struck = T; } } }
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkSnareRules, "Slonk.Snare.Rules", SLONK_TEST_FLAGS)
bool FSlonkSnareRules::RunTest(const FString&)
{
	// Whoever they are and however slow we are, nobody strikes without there having been something to go by, for long enough.
	int32 Bad = 0, All = 0; float Least = 1000.f;
	for (int32 Seed = 0; Seed < 400; ++Seed) { for (const EKind K : { EKind::Shadow, EKind::Lurk, EKind::Call }) { for (const float Wits : { 0.f, 0.5f, 1.f }) { for (const float Sensors : { 0.1f, 1.f })
	{
		FPlay P(K, K == EKind::Shadow ? ETemper::Sly : K == EKind::Lurk ? (Seed % 2 ? ETemper::Proud : ETemper::Greedy) : ETemper::Greedy, true, Seed, Wits); P.bWatch = false; P.Now.Sensors = Sensors;
		P.Now.RangeCm = 1.0e9; P.Run(5.f); P.Now.RangeCm = 3.0e6; P.Run(900.f);
		if (P.S.GetStage() != EStage::Struck) { continue; }
		++All; Least = FMath::Min(Least, P.S.SinceFirst()); Bad += P.S.SinceFirst() < GraceSeconds || P.S.Suspicion() < Telling || P.S.GetTold().Num() == 0;
	} } } }
	TestEqual(*FString::Printf(TEXT("Of %d that struck, none without a sign; the least warning %.0f s"), All, Least), Bad, 0); TestTrue(TEXT("and they do strike"), All > 5000);

	// How often they catch us with the shields down, by how quick the crew is: a poor one often, a good one seldom.
	for (const EKind K : { EKind::Shadow, EKind::Lurk })
	{
		float Share[3] = {};
		for (int32 w = 0; w < 3; ++w) { int32 N = 0; for (int32 Seed = 0; Seed < 600; ++Seed) { FPlay P(K, K == EKind::Shadow ? ETemper::Sly : ETemper::Greedy, true, Seed, w * 0.5f); P.Now.Might = 1.1f; P.Run(900.f); N += P.S.GetStage() == EStage::Struck && !P.Now.bShields; } Share[w] = N / 600.f; }
		AddInfo(FString::Printf(TEXT("%s: caught with the shields down %.0f%% with a poor crew, %.0f%% with a fair one, %.0f%% with the best"), K == EKind::Shadow ? TEXT("Followed") : TEXT("Waited for"), Share[0] * 100.f, Share[1] * 100.f, Share[2] * 100.f));
		TestTrue(TEXT("A better crew is caught less"), Share[0] > Share[1] && Share[1] > Share[2]);
		TestTrue(TEXT("There is something to be afraid of, and something to be done about it"), Share[0] > 0.5f && Share[1] > 0.1f && Share[2] < 0.25f);
	}

	// Shields up, who counts on the surprise thinks better of it; who is in it for the fight does not.
	auto Of = [](ETemper T, float Might, bool bUp) { int32 N = 0; for (int32 Seed = 0; Seed < 200; ++Seed) { FPlay P(EKind::Lurk, T, true, Seed, 0.5f, bUp); P.bWatch = false; P.Now.Might = Might; P.Run(900.f); N += P.S.GetStage() == EStage::Struck; } return N; };
	TestEqual(TEXT("A Romulan does not come at raised shields"), Of(ETemper::Sly, 1.2f, true), 0); TestEqual(TEXT("and does at lowered ones"), Of(ETemper::Sly, 1.2f, false), 200);
	TestEqual(TEXT("A Klingon comes all the same"), Of(ETemper::Proud, 1.2f, true), 200); TestEqual(TEXT("but not at a squadron"), Of(ETemper::Proud, 4.f, true), 0);
	const int32 Bold = Of(ETemper::Greedy, 0.95f, true); TestTrue(*FString::Printf(TEXT("Of raiders, some do: %d of 200"), Bold), Bold > 40 && Bold < 170);
	TestEqual(TEXT("and none with a friend beside us"), Of(ETemper::Greedy, 2.f, false), 0);

	// One that only watches never does anything; and one that we leave is left.
	for (int32 Seed = 0; Seed < 50; ++Seed) { FPlay P(EKind::Shadow, ETemper::Sly, false, Seed, 0.5f); P.Run(900.f); if (P.S.GetStage() != EStage::Over || P.S.GetEnd() != EEnd::GaveUp) { AddError(TEXT("She was only to watch")); break; } }
	{ FPlay P(EKind::Shadow, ETemper::Sly, true, 3, 0.5f); P.Run(60.f); P.Now.bLeft = true; P.Run(1.f); TestTrue(TEXT("Left behind"), P.S.GetEnd() == EEnd::LeftBehind); }
	{ FPlay P(EKind::Lurk, ETemper::Proud, true, 3, 0.5f); P.Now.bHeld = true; P.Run(900.f); TestTrue(TEXT("With our hands full nothing comes of it"), P.S.IsOn() && P.S.GetAge() == 0.f && P.S.GetTold().Num() == 0); }
	// Turning finds her out sooner.
	{ FPlay A(EKind::Shadow, ETemper::Sly, true, 8, 0.5f), B(EKind::Shadow, ETemper::Sly, true, 8, 0.5f); B.Now.bTurning = true; while (A.S.GetTold().Num() == 0) { A.Run(1.f); } while (B.S.GetTold().Num() == 0) { B.Run(1.f); } TestTrue(*FString::Printf(TEXT("First sign after %.0f s, and %.0f s when we turn"), A.T, B.T), B.T < A.T * 0.5f); }

	// Called to, she comes out by what we have to go on.
	{
		FSnare S; S.Begin(EKind::Lurk, ETemper::Greedy, true, 4); const float Blind = S.CallOdds(0.5f); FNow N; for (int32 i = 0; i < 800 && S.Suspicion() < Sure && S.IsOn(); ++i) { N.bShields = true; S.Look(0.25f, N); }
		TestTrue(*FString::Printf(TEXT("Odds of her answering: %.2f with nothing, %.2f when we are sure"), Blind, S.CallOdds(0.5f)), Blind < 0.4f && S.CallOdds(0.5f) > Blind + 0.3f);
		TestTrue(TEXT("She does not"), !S.CallOut(0.99f, 0.5f) && S.IsOn() && S.DeafLeft() > 0.f); TestFalse(TEXT("nor to the same words at once"), S.CallOut(0.f, 0.5f));
		N.bShields = true; N.Might = 5.f; for (int32 i = 0; i < 100; ++i) { S.Look(0.25f, N); } TestTrue(TEXT("She does"), S.CallOut(0.f, 0.5f) && S.GetStage() == EStage::Found);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkSnareCalls, "Slonk.Snare.Calls", SLONK_TEST_FLAGS)
bool FSlonkSnareCalls::RunTest(const FString&)
{
	int32 Wrong = 0, Helped = 0, Late = 0, Struck = 0, GaveUp = 0, Repeats = 0;
	for (int32 Seed = 0; Seed < 200; ++Seed)
	{
		// One that is meant is helped by whoever comes and stays, and lost if nobody does.
		{ FPlay P(EKind::Call, ETemper::Meek, false, Seed, 0.5f); P.Now.RangeCm = 2.0e9; P.Run(100.f); P.Now.RangeCm = 1.0e6; P.Run(60.f); Helped += P.S.GetEnd() == EEnd::Helped; Wrong += P.S.Suspicion() > 0.2f; Repeats += P.S.GetTold().Contains(ESign::Repeats); }
		{ FPlay P(EKind::Call, ETemper::Meek, false, Seed, 0.5f); P.Now.RangeCm = 2.0e9; P.Run(1000.f); Late += P.S.GetEnd() == EEnd::Late && P.T >= CallSeconds - 1.f; }
		// One that is not strikes when we are close, and is given up when we do not come.
		{ FPlay P(EKind::Call, ETemper::Greedy, true, Seed, 0.5f); P.bWatch = false; P.Now.RangeCm = 2.0e9; P.Run(200.f); Wrong += P.S.GetStage() != EStage::Waiting; P.Now.RangeCm = 1.0e6; P.Run(60.f); Struck += P.S.GetStage() == EStage::Struck; }
		{ FPlay P(EKind::Call, ETemper::Greedy, true, Seed, 0.5f); P.Now.RangeCm = 2.0e9; P.Run(1000.f); GaveUp += P.S.GetEnd() == EEnd::GaveUp; }
	}
	TestTrue(*FString::Printf(TEXT("Helped %d, late %d, struck %d, given up %d, of 200 each"), Helped, Late, Struck, GaveUp), Helped == 200 && Late == 200 && Struck == 200 && GaveUp == 200);
	TestEqual(TEXT("and nobody honest is suspected, nor anything done before we come"), Wrong, 0); TestTrue(*FString::Printf(TEXT("%d of those who mean it repeat themselves too"), Repeats), Repeats > 40 && Repeats < 130);
	// Asked, a crew may not be able to tell; but it is never wrong. And help half done is not begun again.
	int32 Clear[2] = {}, Lies = 0;
	for (int32 k = 0; k < 2; ++k) { for (int32 i = 0; i < 100; ++i) { FSnare S; S.Begin(EKind::Call, ETemper::Greedy, k == 1, i); const EProof P = S.Prove(i / 100.f, 0.5f); Clear[k] += P != EProof::Unclear; Lies += P == (k == 1 ? EProof::Honest : EProof::Hollow); TestTrue(TEXT("Not twice in a breath"), S.Prove(0.f, 1.f) == EProof::Unclear); TestTrue(TEXT("and we know when we know"), S.HasAnswered() == (P != EProof::Unclear)); } }
	TestTrue(*FString::Printf(TEXT("Asked: clear %d and %d times of 100, wrong %d"), Clear[0], Clear[1], Lies), Lies == 0 && Clear[0] > 40 && Clear[0] == Clear[1] && Clear[0] < 90);
	{ FPlay P(EKind::Call, ETemper::Meek, false, 5, 0.5f); P.Now.RangeCm = 1.0e6; P.Run(15.f); const float Half = P.S.Aside(); P.Now.RangeCm = 1.0e9; P.Run(60.f); TestTrue(TEXT("What was done stays done"), Half > 0.5f && P.S.Aside() == Half); P.Now.RangeCm = 1.0e6; P.Run(11.f); TestTrue(TEXT("and is finished"), P.S.GetEnd() == EEnd::Helped); }
	{ FSnare S; S.Begin(EKind::Call, ETemper::Meek, false, 1); TestTrue(TEXT("Accused for nothing she is still there, and does not forget it"), !S.WasDoubted() && !S.Accuse(0.f, 1.f) && S.IsOn() && S.WasDoubted()); S.Begin(EKind::Call, ETemper::Greedy, true, 1); TestTrue(TEXT("and one that was a trap is one no more"), S.Accuse(0.f, 1.f) && S.GetStage() == EStage::Found); }
	// What she thinks of what we said she thinks however busy we are, whether she means it or not.
	for (const bool bMeans : { true, false }) { FSnare S; S.Begin(EKind::Call, ETemper::Greedy, bMeans, 1); S.Accuse(0.99f, 0.5f); const float Was = S.DeafLeft(); FNow N; N.bHeld = true; for (int32 i = 0; i < 20; ++i) { S.Look(0.25f, N); } TestTrue(TEXT("Five seconds are five seconds"), Was > 10.f && FMath::IsNearlyEqual(S.DeafLeft(), Was - 5.f, 0.01f) && S.GetAge() == 0.f); }
	// With nothing to go by it is a guess, and the same guess twice is no better; with everything told it is nearly sure.
	{
		FSnare S; S.Begin(EKind::Call, ETemper::Greedy, true, 1); const float Blind = S.CallOdds(0.5f); TestTrue(TEXT("They sit it out"), !S.Accuse(0.99f, 0.5f) && S.IsOn() && !S.WasDoubted());
		FNow N; N.RangeCm = 1.0e9; for (int32 i = 0; i < 64; ++i) { S.Look(0.25f, N); } TestTrue(TEXT("Told nothing new, it is not worth saying again"), S.DeafLeft() <= 0.f && (S.GetTold().Num() > 0 || (!S.CanAccuse() && !S.Accuse(0.f, 1.f))));
		N.RangeCm = 1.0e8; for (int32 i = 0; i < 4000 && S.GetTold().Num() < 3; ++i) { S.Look(0.25f, N); } S.Prove(0.f, 1.f);
		TestTrue(*FString::Printf(TEXT("Odds of a bluff: %.2f with nothing, %.2f with everything"), Blind, S.CallOdds(0.5f)), Blind < 0.4f && S.CallOdds(0.5f) > 0.8f && S.CanAccuse());
	}

	// Everything there is to be said is said by somebody.
	for (int32 i = 0; i < (int32)ESign::Count; ++i) { for (int32 k = 0; k < 2; ++k) { const FString T = SignText((ESign)i, TEXT("dead astern"), TEXT("Vulcan"), TEXT("Long Haul"), k); if (T.IsEmpty() || T.Contains(TEXT("{")) || WorthOf((ESign)i) == 0.f) { AddError(FString::Printf(TEXT("Sign %d: %s"), i, *T)); } } }
	// Who does it where.
	const FOdds Home = OddsAt(FVector(2.0, 1.0, 0.0)), Klingon = OddsAt(FVector(0.35, 0.93, 0.1) * 20.0), Romulan = OddsAt(FVector(-0.8, -0.55, 0.15) * 20.0), Between = OddsAt(FVector(0.0, 0.0, 20.0));
	TestTrue(TEXT("None where there are none"), Draw({ 0.f, 0.f, 0.f, 0.f }, 1.0e6f, 0.f) == EKind::None);
	TestTrue(TEXT("Nobody lies in wait at home"), Home.Shadow == 0.f && Home.Lurk == 0.f && Home.False < 0.2f && Klingon.Shadow == 0.f && Klingon.Lurk > 0.f && Romulan.Shadow > Between.Shadow && Between.False > Home.False);
	// How often, over two hundred hours with somebody turning up every seven minutes or so: now and then, and never one after the other.
	for (const FVector& At : { FVector(2.0, 1.0, 0.0), FVector(0.35, 0.93, 0.1) * 20.0, FVector(-0.8, -0.55, 0.15) * 20.0, FVector(0.0, 0.0, 20.0) })
	{
		FRandomStream Rng(17); int32 N[4] = {}; float Since = 600.f, Least = 1.0e9f, Total = 0.f;
		while (Total < 720000.f) { const float Wait = Rng.FRandRange(260.f, 620.f); Total += Wait; Since += Wait; const EKind K = Draw(OddsAt(At), Since, Rng.FRand()); ++N[(int32)K]; if (K == EKind::Shadow || K == EKind::Lurk) { Least = FMath::Min(Least, Since); Since = 0.f; } }
		const float Hours = Total / 3600.f; AddInfo(FString::Printf(TEXT("%s: followed every %.1f h, waited for every %.1f h, called every %.1f h"), *SlonkPowers::KeyOf(SlonkPowers::Holder(At)).ToString(), Hours / FMath::Max(N[1], 1), Hours / FMath::Max(N[2], 1), Hours / FMath::Max(N[3], 1)));
		TestTrue(TEXT("Not twice in a row"), Least >= ApartSeconds); TestTrue(TEXT("Calls everywhere, and not all the time"), Hours / N[3] > 0.5f && Hours / N[3] < 3.f);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkSnareWays, "Slonk.Snare.Ways", SLONK_TEST_FLAGS)
bool FSlonkSnareWays::RunTest(const FString&)
{
	TestTrue(TEXT("A world is in the way"), IsBehind(FVector(-10.0, 0.0, 0.0), FVector(10.0, 0.0, 0.0), FVector(0.0, 3.0, 0.0), 4.0)); TestFalse(TEXT("and beside it"), IsBehind(FVector(-10.0, 0.0, 0.0), FVector(10.0, 0.0, 0.0), FVector(0.0, 5.0, 0.0), 4.0));
	TestFalse(TEXT("nor one that lies beyond"), IsBehind(FVector(-10.0, 0.0, 0.0), FVector(10.0, 0.0, 0.0), FVector(20.0, 0.0, 0.0), 4.0));
	// Round it: from the far side, never lower than she may, in sight for some seconds before she is there, and there beside us.
	FRandomStream Rng(3);
	for (const double R : { 1.7e8, 6.4e8, 7.0e9 }) { for (const double Up : { 5.0e7, 3.0e8, 4.0e9 })
	{
		const FVector Rel = Rng.GetUnitVector() * (R + Up), Side = Rng.GetUnitVector(); const double Low = FMath::Min(R + 4.0e7, R + Up);
		double Lowest = 1.0e30, Seen = -1.0, Step = 0.0; FVector Was = Round(0.0, Rel, Side, Low, 1.4e6);
		for (double T = 0.0; T <= UShipConductComponent::RushSeconds; T += 0.05) { const FVector P = Round(Hurry(T / UShipConductComponent::RushSeconds), Rel, Side, Low, 1.4e6); Lowest = FMath::Min(Lowest, P.Size()); if (Seen < 0.0 && !IsBehind(Rel, P, FVector::ZeroVector, R)) { Seen = T; } Step = FVector::Dist(P, Was); Was = P; }
		const FString At = FString::Printf(TEXT("%.0f km across, we %.0f km up: "), R / 5.0e4, Up / 1.0e5);
		TestTrue(*(At + TEXT("from the far side")), IsBehind(Rel, Round(0.0, Rel, Side, Low, 1.4e6), FVector::ZeroVector, R)); TestTrue(*(At + TEXT("never too low")), Lowest > Low * 0.9999);
		TestTrue(*(At + FString::Printf(TEXT("in sight %.1f s before she is there"), UShipConductComponent::RushSeconds - Seen)), Seen > 0.0 && UShipConductComponent::RushSeconds - Seen > 5.0);
		TestTrue(*(At + TEXT("and there")), FMath::IsNearlyEqual(FVector::Dist(Was, Rel), 1.4e6, 2.0e5));
	} }
	return true;
}

namespace
{
	/** The Enterprise over a world, with everything about her that sees to an ambush running. */
	struct FSnareStage : SlonkTest::FMeeting
	{
		ASpaceTraffic* Traffic; APlanetBody* World_ = nullptr; FRandomStream Rng{ 21 };
		explicit FSnareStage(const TCHAR* Name, bool bWorld = true) : FMeeting(Name)
		{
			Traffic = World->SpawnActor<ASpaceTraffic>(); World->bActorsInitialized = true;
			if (bWorld) { World_ = World->SpawnActor<APlanetBody>(FVector(0.0, 0.0, -5.0e8), FRotator::ZeroRotator); World_->RadiusKm = 3000.f; }
		}
		USnareComponent* Snares() const { return Us->Snares; }
		bool Set(EKind K, bool bMeans) { const bool b = Snares()->Set(K, Rng, bMeans); for (const TWeakObjectPtr<AProceduralStarship>& S : Snares()->GetShips()) { Ships.Add(S.Get()); } if (Snares()->GetCaller()) { Ships.Add(Snares()->GetCaller()); } return b; }
		void Go(float Seconds, TFunctionRef<void()> Each = []() {}, TFunctionRef<void()> Then = []() {})
		{
			Run(Seconds, [&]() { Step = FVector::ZeroVector; Each(); Us->TickShields(0.05f, 0.05f); Us->Watch->TickComponent(0.05f, LEVELTICK_All, nullptr); Snares()->Run(0.05f); Traffic->TickVisitors(0.05f); Land(); if (UGameClockSubsystem* C = UGameClockSubsystem::Get(Us)) { C->PassForTest(0.05); } Then(); });
		}
		/** (Without a game mode the engine lets no pawn be hurt, and no torpedo flies: what was fired at us we have here, all of it.) */
		void Strike(AProceduralStarship* S, float D)
		{
			// (Where it comes from decides which of the shields has it.)
			const FVector Way = (Us->GetActorLocation() - S->GetActorLocation()).GetSafeNormal(); FHitResult H; H.ImpactPoint = H.Location = Us->GetActorLocation() - Way * 1.0e4; H.ImpactNormal = H.Normal = -Way;
			Us->TakeHit(D, FPointDamageEvent(D, H, Way, nullptr), S);
		}
		TSet<const AActor*> Landed; int32 Torpedoes = 0; float Burnt = 0.f;
		void Land()
		{
			for (TActorIterator<APhaserBeam> It(World); It; ++It) { AProceduralStarship* S = Cast<AProceduralStarship>(It->GetOwner()); if (IsValid(*It) && S && S->Conduct->GetFoe() == Us) { const float D = S->Conduct->GetMind().GetNature().BeamDps * 0.05f; Burnt += D; Strike(S, D); } }
			for (TActorIterator<APhotonTorpedo> It(World); It; ++It) { AProceduralStarship* S = Cast<AProceduralStarship>(It->GetOwner()); if (S && S->Conduct->GetFoe() == Us && !Landed.Contains(*It)) { Landed.Add(*It); ++Torpedoes; Strike(S, It->Damage); } }
		}
		FString How() const { FString T; for (const AProceduralStarship* S : Ships) { if (IsValid(S)) { static const TCHAR* N[] = { TEXT("calm"), TEXT("warning"), TEXT("fighting"), TEXT("leaving"), TEXT("yielded") }; T += FString::Printf(TEXT("%s %s%s, %.0f km; "), *S->GetDisplayName(), N[(int32)Mood(S)], S->Conduct->IsLying() ? TEXT(" (lying)") : TEXT(""), Km(S)); } } return T; }
		int32 Heard(const TCHAR* Words) const { int32 N = 0; for (const FBridgeLogEntry& L : Us->Systems->GetLog()) { N += L.Text.Contains(Words); } return N; }
		/** Under way, at so many kilometres a second: we move, and then they do, as it is in the game for those who go with us. */
		void GoAt(float Seconds, double KmS, TFunctionRef<void()> Each = []() {}) { Go(Seconds, Each, [&]() { Step = FVector(KmS * 5.0e3, 0.0, 0.0); Us->SetActorLocation(Us->GetActorLocation() + Step); }); }
		/** What we have gone since they last moved; and how far off they were then. */
		FVector Step = FVector::ZeroVector;
		double Km(const AProceduralStarship* S) const { return FVector::Dist(S->GetActorLocation(), Us->GetActorLocation() - Step) / 1.0e5; }
		/** Whoever is set comes at us, or is given up on after so long. */
		bool Strikes(float Within = 600.f) { for (float T = 0.f; T < Within && Snares()->Get().GetStage() == EStage::Waiting; T += 0.5f) { Go(0.5f); if (Us->Systems->GetAlert() != EAlertState::Green) { Us->Systems->SetAlert(EAlertState::Green); } } return Snares()->Get().GetStage() == EStage::Struck; }
		bool Sees(const AActor* A) const { return UContactWatchComponent::Has(Us, A); }
		/** Behind the world, as many as are wanted: two raiders, or one with a crest on her. */
		bool SetBehind(int32 Want) { for (int32 i = 0; i < 40; ++i) { Snares()->Clear(); Ships.Reset(); if (Set(EKind::Lurk, true) && Ships.Num() == Want) { return true; } } return false; }
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkSnareLurk, "Slonk.Snare.Behind", SLONK_TEST_FLAGS)
bool FSlonkSnareLurk::RunTest(const FString&)
{
	// Two behind a world: not to be seen, whichever way we go; then round it at us, seen in time to do something about it.
	{
		FSnareStage M(TEXT("SlonkSnareLurk"));
		if (!TestTrue(TEXT("Set"), M.SetBehind(2))) { return false; }
		TArray<AProceduralStarship*> Them; for (const TWeakObjectPtr<AProceduralStarship>& S : M.Snares()->GetShips()) { Them.Add(S.Get()); }
		bool bSeen = false; double A = 0.0; const double R = M.World_->GetRadiusCm(); const FVector Middle = M.World_->GetActorLocation();
		M.Go(20.f, [&]() { A += 0.01; M.Us->SetActorLocation(Middle + FVector(FMath::Sin(A), 0.0, FMath::Cos(A)) * 5.0e8); for (AProceduralStarship* S : Them) { bSeen = bSeen || M.Sees(S) || !IsBehind(M.Us->GetActorLocation(), S->GetActorLocation(), Middle, R); } });
		TestFalse(TEXT("Nobody is to be seen"), bSeen); TestTrue(TEXT("and nobody is on the channel, nor locked on to"), UShipConductComponent::InHail(*M.Us).Num() == 0);
		for (float T = 0.f; T < 600.f && M.Snares()->Get().GetStage() == EStage::Waiting; T += 1.f) { M.Go(1.f); }
		if (!TestTrue(TEXT("They strike"), M.Snares()->Get().GetStage() == EStage::Struck)) { return false; }
		TestTrue(TEXT("after there was something to go by"), M.Snares()->Get().SinceFirst() >= GraceSeconds && M.Snares()->Get().GetTold().Num() > 0);
		TestTrue(TEXT("Nobody here can see them start"), M.Snares()->Text().Contains(TEXT("behind"))); bool bThrough = false;
		float Seen = -1.f, There = -1.f, Hit = -1.f, T = 0.f; const float Hull = M.Us->HullIntegrity;
		M.Go(40.f, [&]() { T += 0.05f; if (Seen < 0.f && M.Sees(Them[0])) { Seen = T; bThrough = IsBehind(M.Us->GetActorLocation(), Them[0]->GetActorLocation(), Middle, R); } if (There < 0.f && M.Km(Them[0]) < 20.0) { There = T; } if (Hit < 0.f && Them[0]->GetPosture() == EVesselPosture::Firing) { Hit = T; } });
		AddInfo(FString::Printf(TEXT("Seen after %.1f s, near after %.1f, firing after %.1f; the alert is %d; hull %.0f of %.0f; beams %.0f, torpedoes %d; %s"), Seen, There, Hit, (int32)M.Us->Systems->GetAlert(), M.Us->HullIntegrity, Hull, M.Burnt, M.Torpedoes, *M.How()));
		TestFalse(TEXT("Not seen through a world"), bThrough); TestTrue(TEXT("and with them on the board there is no more to be said of it"), M.Snares()->Text().IsEmpty());
		TestTrue(TEXT("Seen, then near, then firing"), Seen > 0.f && There > Seen + 3.f && Hit > Seen + 4.f); TestTrue(TEXT("The shields are up by then"), M.Us->Systems->GetAlert() != EAlertState::Green);
		TestTrue(TEXT("They are at us, and we did not begin it"), M.Mood(Them[0]) == EMood::Fighting && !Them[0]->bWeBegan && UShipConductComponent::AboutUs(M.Us) != nullptr);
	}
	// A probe sent round it finds them, and they have nothing left to count on.
	{
		for (int32 Want = 1; Want <= 2; ++Want)
		{
		FSnareStage M(*FString::Printf(TEXT("SlonkSnareProbe%d"), Want)); if (!TestTrue(TEXT("Set"), M.SetBehind(Want))) { return false; } M.Go(1.f);
		TestTrue(TEXT("It would go round the world"), M.Snares()->ProbeText().StartsWith(TEXT("round "))); TestTrue(TEXT("Away"), M.Snares()->SendProbe() && M.Snares()->HasProbeOut()); TestFalse(TEXT("One at a time"), M.Snares()->SendProbe());
		M.Go(12.f); TestTrue(TEXT("It takes its time"), M.Snares()->Get().IsOn());
		M.Go(10.f); TestTrue(TEXT("They are found"), M.Snares()->Get().GetStage() == EStage::Found);
		M.Go(14.f); int32 Fights = 0, Said = 0; for (const AProceduralStarship* S : M.Ships) { Fights += M.Mood(S) == EMood::Fighting; Said += M.Mood(S) == EMood::Warning || M.Mood(S) == EMood::Leaving; }
		TestTrue(*(TEXT("and come out to talk, or go: ") + M.How()), Fights == 0 && Said == Want && M.Us->HullIntegrity >= 100.f);
		M.Go(30.f); TestFalse(TEXT("The probe is spent"), M.Snares()->HasProbeOut());
		}
	}
	// With nobody there, it says so. And with nothing there, none goes.
	{ FSnareStage M(TEXT("SlonkSnareNobody")); M.Snares()->SendProbe(); const int32 Was = M.Said(TEXT("")); M.Go(20.f); bool bNobody = false; for (const FBridgeLogEntry& L : M.Us->Systems->GetLog()) { bNobody = bNobody || L.Text.Contains(TEXT("nobody there")); } TestTrue(TEXT("Nobody there"), bNobody); }
	{ FSnareStage M(TEXT("SlonkSnareNowhere"), false); TestTrue(TEXT("Nowhere to send it, nowhere to hide"), !M.Snares()->SendProbe() && M.Snares()->ProbeText().IsEmpty() && !M.Set(EKind::Lurk, true)); }
	// The board says what it always says until somebody has noticed something, and nothing more once they are here.
	for (const EKind K : { EKind::Shadow, EKind::Lurk })
	{
		FSnareStage M(K == EKind::Shadow ? TEXT("SlonkSnareBoardA") : TEXT("SlonkSnareBoardB")); const FString Before = M.Snares()->Board(); M.Set(K, true); bool bGaveAway = M.Snares()->Board() != Before;
		for (float T = 0.f; T < 400.f && M.Snares()->IsOn() && !M.Snares()->HasSuspicion(); T += 0.5f) { bGaveAway = bGaveAway || M.Snares()->Board() != Before; M.Go(0.5f); }
		TestTrue(TEXT("Nobody is given away by the board"), Before == USnareComponent::NothingText && !bGaveAway); TestTrue(TEXT("and it says so when there is something"), M.Snares()->Board() != Before && !M.Snares()->Board().IsEmpty());
		TestTrue(TEXT("They come"), M.Strikes()); M.Go(20.f); TestTrue(TEXT("With them at us it does not say that there is nobody"), M.Snares()->Board().IsEmpty() || !M.Snares()->IsOn());
	}
	// Called to, they sit it out, and are given time to think; or there they are.
	{
		FSnareStage M(TEXT("SlonkSnareCalled")); M.Set(EKind::Lurk, true); while (!M.Snares()->HasSuspicion() && M.Snares()->IsOn()) { M.Go(0.5f); }
		M.Snares()->RollForTest = 0.99f; TestTrue(TEXT("No answer"), !M.Snares()->CallOut() && M.Heard(TEXT("No answer on any channel")) == 1 && M.Ships[0]->Conduct->IsLying());
		M.Snares()->RollForTest = 0.f; TestFalse(TEXT("nor at once"), M.Snares()->CallOut()); M.Go(20.5f); TestTrue(TEXT("There they are"), M.Snares()->CallOut() && M.Snares()->Get().GetStage() == EStage::Found && M.Snares()->Text().Contains(TEXT("coming round")));
		M.Go(14.f); TestTrue(*(TEXT("round to where we can see them: ") + M.How()), !M.Ships[0]->Conduct->IsLying() && M.Sees(M.Ships[0]) && M.Snares()->Text().IsEmpty());
	}
	// Gone to warp with them on their way, we have nobody at our side when we get there: struck at, or found and coming to be spoken to.
	for (const bool bStrike : { true, false })
	{
		FSnareStage M(bStrike ? TEXT("SlonkSnareRushWarp") : TEXT("SlonkSnareRoundWarp")); if (!TestTrue(TEXT("Set"), M.SetBehind(2))) { return false; }
		if (bStrike) { TestTrue(TEXT("They come"), M.Strikes()); } else { M.Snares()->RollForTest = 0.f; TestTrue(TEXT("They are found"), M.Snares()->CallOut()); }
		M.Go(5.f); TestTrue(TEXT("on their way"), M.Ships[0]->Conduct->IsLying()); M.Us->WarpDrive->EngageWarp(); TestTrue(TEXT("We go"), M.Us->WarpDrive->IsWarpEngaged());
		double Near = 1.0e12; M.GoAt(25.f, 1.0e6, [&]() { for (const AProceduralStarship* S : M.Ships) { if (IsValid(S)) { Near = FMath::Min(Near, M.Km(S)); } } });
		TestTrue(*FString::Printf(TEXT("Nobody follows: the nearest was %.0f km off; %s"), Near, *M.How()), Near > 1000.0 && !M.Snares()->IsOn() && UShipConductComponent::AboutUs(M.Us) == nullptr);
	}
	// Hit where she lies, she is up.
	// The far side of a world is out of sight of us for anybody, if we have not seen her yet; and what is over our heads is not, however deep we are.
	{
		FSnareStage M(TEXT("SlonkSnareSight")); const FVector Middle = M.World_->GetActorLocation(); const double R = M.World_->GetRadiusCm();
		AProceduralStarship* S = M.Add(EStarshipClass::D7, TEXT("Korvat"), FVector(0.0, 0.0, -9500.0)); S->bDeclares = false; M.Go(1.f); TestFalse(TEXT("Behind it she is not to be seen"), M.Sees(S));
		S->SetActorLocation(FVector(8.0e8, 0.0, 0.0)); M.Go(1.f); TestTrue(TEXT("clear of it she is"), M.Sees(S)); S->SetActorLocation(FVector(0.0, 0.0, -9.5e8)); M.Go(1.f); TestTrue(TEXT("and where she went is known"), M.Sees(S));
		AProceduralStarship* Over = M.Add(EStarshipClass::D7, TEXT("Over"), FVector(0.0, 0.0, 1000.0)), *Under = M.Add(EStarshipClass::D7, TEXT("Under"), FVector(0.0, 0.0, -9700.0)); Over->bDeclares = Under->bDeclares = false;
		M.Us->SetActorLocation(Middle + FVector(0.0, 0.0, R * 0.99)); M.Go(1.f); TestTrue(TEXT("In a hollow we have the sky over us, and the world under"), M.Sees(Over) && !M.Sees(Under));
	}
	{ FSnareStage M(TEXT("SlonkSnareUp")); M.Set(EKind::Lurk, true); M.Go(1.f); M.Hit(M.Ships[0], 10.f); M.Go(0.5f); TestTrue(TEXT("Up"), M.Snares()->Get().GetStage() == EStage::Found && M.Snares()->IsOn() && !M.Ships[0]->Conduct->IsLying()); }
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkSnareShadow, "Slonk.Snare.Shadow", SLONK_TEST_FLAGS)
bool FSlonkSnareShadow::RunTest(const FString&)
{
	auto Play = [this](const TCHAR* Name, bool bUp, float& OutHull, float Wits)
	{
		FSnareStage M(Name, false); if (!TestTrue(TEXT("Set"), M.Set(EKind::Shadow, true))) { return EStage::Waiting; }
		M.Us->Systems->WitsForTest = Wits;
		AProceduralStarship* S = M.Ships[0]; TestTrue(TEXT("Unseen from the first"), S->GetCloakPhase() >= 1.f && !M.Sees(S));
		if (bUp) { M.Us->Systems->SetAlert(EAlertState::Yellow); }
		// She goes where we go, a little way behind.
		double Near = 1.0e9, Far = 0.0; M.Go(20.f, [&]() { M.Us->SetActorLocation(M.Us->GetActorLocation() + FVector(2.0e6, 0.0, 0.0)); }); Near = Far = M.Km(S);
		TestTrue(*FString::Printf(TEXT("She keeps %.1f km behind us at 400 km a second"), Far), Far > 5.0 && Far < 60.0);
		for (float T = 0.f; T < 700.f && M.Snares()->Get().GetStage() == EStage::Waiting; T += 1.f) { M.Go(1.f); if (!bUp && M.Us->Systems->GetAlert() != EAlertState::Green) { M.Us->Systems->SetAlert(EAlertState::Green); } }
		const EStage End = M.Snares()->Get().GetStage();
		AddInfo(FString::Printf(TEXT("Shields %s: stage %d, end %d, told %d, after %.0f s; %s"), bUp ? TEXT("up") : TEXT("down"), (int32)End, (int32)M.Snares()->Get().GetEnd(), M.Snares()->Get().GetTold().Num(), M.Snares()->Get().GetAge(), *M.How()));
		if (End == EStage::Struck) { TestTrue(TEXT("out of her cloak"), !M.Ships[0]->Conduct->GetMind().WantsCloak()); const float Was = M.Us->HullIntegrity; FString Line; for (int32 i = 0; i < 16; ++i) { M.Go(1.f); Line += FString::Printf(TEXT(" %d s: cloak %.1f, shields %.1f, hull %.0f;"), i + 1, S->GetCloakPhase(), M.Us->GetShieldsUp(), M.Us->HullIntegrity); } AddInfo(TEXT("Shields then,") + Line); { const auto& L = M.Us->Systems->GetLog(); for (int32 i = FMath::Max(0, L.Num() - 9); i < L.Num(); ++i) { AddInfo(TEXT("Shields log: ") + L[i].Speaker + TEXT(": ") + L[i].Text); } } OutHull = Was - M.Us->HullIntegrity; AddInfo(FString::Printf(TEXT("Beams %.0f, torpedoes %d; %s"), M.Burnt, M.Torpedoes, *M.How())); }
		return End;
	};
	// Struck with the shields down, how much of it the hull has is how long the watch took to see what it was.
	float Down[3] = {}, Up = 0.f; static const TCHAR* Worlds[3] = { TEXT("SlonkSnareShadowPoor"), TEXT("SlonkSnareShadowFair"), TEXT("SlonkSnareShadowBest") };
	for (int32 w = 0; w < 3; ++w) { TestTrue(TEXT("With the shields down she strikes"), Play(Worlds[w], false, Down[w], w * 0.5f) == EStage::Struck); }
	TestTrue(*FString::Printf(TEXT("The hull has lost %.0f with a poor watch, %.0f with a fair one, %.0f with the best: it hurts, and does not cripple"), Down[0], Down[1], Down[2]), Down[0] > Down[1] && Down[1] > Down[2] && Down[1] > 5.f && Down[0] < 70.f);
	AddInfo(FString::Printf(TEXT("The hull has lost %.0f, %.0f and %.0f"), Down[0], Down[1], Down[2]));
	TestTrue(TEXT("With them up she does not"), Play(TEXT("SlonkSnareShadowUp"), true, Up, 0.5f) == EStage::Over);
	// In the game her hull is made some frames after she is: she is under her cloak before that, and still when it is there.
	{
		FSnareStage M(TEXT("SlonkSnareUnbuilt"), false); AProceduralStarship* S = M.World->SpawnActor<AProceduralStarship>(FVector(-9.0e5, 0.0, 0.0), FRotator::ZeroRotator), *K = M.World->SpawnActor<AProceduralStarship>(FVector(9.0e5, 0.0, 0.0), FRotator::ZeroRotator);
		S->ShipClass = EStarshipClass::RomulanBirdOfPrey; S->SizeCm = SlonkDesign::WorkingLength(S->ShipClass); K->ShipClass = EStarshipClass::D7; K->SizeCm = SlonkDesign::WorkingLength(K->ShipClass);
		TestTrue(TEXT("Cloaked with no hull yet"), S->BeginCloaked() && S->IsCloakActive() && S->GetCloakPhase() >= 1.f && !SlonkCloak::CanTrack(S)); TestFalse(TEXT("One that has no cloak"), K->BeginCloaked());
		S->Rebuild(); S->FitOut(); TestTrue(TEXT("and with one"), S->IsCloakActive() && S->GetCloakPhase() >= 1.f && !SlonkCloak::CanTrack(S));
		TestTrue(TEXT("Out of it like any other"), S->SetCloaked(false)); for (int32 i = 0; i < 80; ++i) { S->Tick(0.05f); } TestTrue(TEXT("she is there to be seen"), !S->IsCloakActive() && SlonkCloak::CanTrack(S));
	}
	// Swept, she is found.
	{ FSnareStage M(TEXT("SlonkSnareSwept"), false); M.Set(EKind::Shadow, true); M.Go(2.f); AProceduralStarship* S = M.Ships[0]; M.Snares()->Swept(*S); M.Go(6.f); TestTrue(TEXT("Found, uncloaked, and with something to say"), M.Snares()->Get().GetStage() == EStage::Found && S->GetCloakPhase() < 0.1f && M.Mood(S) == EMood::Warning && M.Sees(S)); M.Go(12.f);
		int32 Ripples = 0, Before = 0, There = 0; for (const FBridgeLogEntry& L : M.Us->Systems->GetLog()) { Ripples += L.Text.Contains(TEXT("a ripple, no more")); Before += L.Text.Contains(TEXT("met her before")); There += L.Text.Contains(TEXT("There she is")); }
		TestTrue(*FString::Printf(TEXT("Nobody is surprised at her, nor knows her of old: %d, %d, %d"), Ripples, Before, There), Ripples == 0 && Before == 0 && There == 1); }
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkSnareHelp, "Slonk.Snare.Help", SLONK_TEST_FLAGS)
bool FSlonkSnareHelp::RunTest(const FString&)
{
	UStandingSubsystem* St = NewObject<UStandingSubsystem>(NewObject<UGameInstance>()); St->AddToRoot(); St->InitForTest(8000.0); UStandingSubsystem::StandIn = St;
	// A ship that needs it: we go to her, stay by her, and she is on her way, and remembers it.
	{
		FSnareStage M(TEXT("SlonkSnareHelp"), false); M.Set(EKind::Call, false); AProceduralStarship* Ship = M.Snares()->GetCaller();
		if (!TestNotNull(TEXT("Somebody calls"), Ship)) { UStandingSubsystem::StandIn = nullptr; St->RemoveFromRoot(); return false; }
		const FString Name = Ship->GetDisplayName(); M.Go(5.f); TestTrue(TEXT("We can speak to her from here"), M.Km(Ship) > 3000.0 && UShipConductComponent::InHail(*M.Us).Contains(Ship->Conduct));
		M.Us->SetActorLocation(Ship->GetActorLocation() - FVector(1.0e6, 0.0, 0.0));
		M.Go(27.f); TestTrue(*FString::Printf(TEXT("Helped: on %d, end %d, she spoke %d times; %s"), M.Snares()->IsOn(), (int32)M.Snares()->Get().GetEnd(), M.Said(*Name), *M.How()), !M.Snares()->IsOn() && M.Snares()->Get().GetEnd() == EEnd::Helped && M.Said(*Name) == 1);
		const FShipMemory* Kept = St->Remembers(Name); TestTrue(TEXT("and it is remembered"), Kept && (EShipDeed)Kept->LastDeed == EShipDeed::Helped && Kept->Regard > 0.f); TestTrue(TEXT("She goes on her way with the others that come by"), M.Traffic->NumVisitors() == 1 && !Ship->bStays);
	}
	// One that does not: close to her, two come up out of nothing; and with them gone she is free.
	{
		FSnareStage M(TEXT("SlonkSnareTrap"), false); M.Set(EKind::Call, true); AProceduralStarship* Ship = M.Snares()->GetCaller(); TArray<AProceduralStarship*> Them; for (const TWeakObjectPtr<AProceduralStarship>& S : M.Snares()->GetShips()) { Them.Add(S.Get()); }
		M.Us->SetActorLocation(Ship->GetActorLocation() - FVector(4.0e6, 0.0, 0.0)); bool bSeen = false; float T = 0.f;
		for (; T < 200.f && M.Snares()->Get().GetStage() == EStage::Waiting; T += 0.5f) { for (AProceduralStarship* S : Them) { bSeen = bSeen || M.Sees(S); } M.Go(0.5f); }
		TestFalse(TEXT("They are not to be seen till then"), bSeen); if (TestTrue(TEXT("They come up"), M.Snares()->Get().GetStage() == EStage::Struck))
		{
			M.Go(2.f); TestTrue(TEXT("and are seen now"), M.Sees(Them[0]) && M.Mood(Them[0]) == EMood::Fighting);
			TestTrue(TEXT("and it is told at once"), M.Us->Systems->GetLog().ContainsByPredicate([](const FBridgeLogEntry& L) { return L.Text.Contains(TEXT("coming up out of nothing")) && L.Grade == EReportGrade::Urgent; }));
			for (AProceduralStarship* S : Them) { M.Go(1.f); S->Conduct->Hail(SlonkMind::EHail::Peace, 0.f, 1.f); }
			M.Go(30.f);
		}
		const FShipMemory* Kept = St->Remembers(Ship->GetDisplayName()); TestTrue(TEXT("The freighter is free"), !M.Snares()->IsOn() && Kept && (EShipDeed)Kept->LastDeed == EShipDeed::Helped);
	}
	// Fired on by us, she has nothing to thank us for, whether she meant it or not; and one that we leave to them is theirs still.
	auto Thanks = [](const FSnareStage& M) { int32 N = 0; for (const FBridgeLogEntry& L : M.Us->Systems->GetLog()) { N += L.Text.Contains(TEXT("hank you")) || L.Text.Contains(TEXT("Bless you")); } return N; };
	{
		FSnareStage M(TEXT("SlonkSnareWronged"), false); M.Set(EKind::Call, false); AProceduralStarship* Ship = M.Snares()->GetCaller(); M.Us->SetActorLocation(Ship->GetActorLocation() - FVector(1.0e6, 0.0, 0.0)); M.Go(3.f); M.Hit(Ship, 20.f); M.Go(40.f);
		TestTrue(TEXT("Fired on, she is done with us"), !M.Snares()->IsOn() && Thanks(M) == 0 && !M.Snares()->IsCalling(Ship) && M.Snares()->Text().IsEmpty() && M.Snares()->ProbeText().IsEmpty());
	}
	{
		FSnareStage M(TEXT("SlonkSnareFled"), false); M.Set(EKind::Call, true); AProceduralStarship* Ship = M.Snares()->GetCaller(); const FString Name = Ship->GetDisplayName(); M.Us->SetActorLocation(Ship->GetActorLocation() - FVector(1.0e6, 0.0, 0.0));
		M.Snares()->RollForTest = 0.f; M.Snares()->Accuse(); TestTrue(TEXT("Out they come"), M.Snares()->Get().GetStage() == EStage::Found); M.Us->SetActorLocation(Ship->GetActorLocation() - FVector(9.0e9, 0.0, 0.0)); M.Go(90.f);
		TestTrue(*FString::Printf(TEXT("Found out they went, and wherever we are by then she is free: thanked %d times; %s"), Thanks(M), *M.How()), !M.Snares()->IsOn() && Thanks(M) == 1);
	}
	{
		FSnareStage M(TEXT("SlonkSnareBluff"), false); M.Set(EKind::Call, true); M.Go(1.f); M.Snares()->RollForTest = 0.f; TestTrue(TEXT("Told from far off that we know, they go"), M.Snares()->Accuse()); M.Go(35.f);
		TestTrue(TEXT("and she is free, though we never went near her"), !M.Snares()->IsOn() && Thanks(M) == 1);
	}
	// Told that she lies, one that does not is helped all the same, and thinks the less of us. The same again with nothing new is not said.
	{
		FSnareStage M(TEXT("SlonkSnareDoubted"), false); M.Set(EKind::Call, false); AProceduralStarship* Ship = M.Snares()->GetCaller(); const FString Name = Ship->GetDisplayName(); M.Snares()->RollForTest = 0.f;
		TestTrue(TEXT("Nobody is behind her"), !M.Snares()->Accuse() && M.Snares()->IsOn() && M.Heard(TEXT("nobody behind us")) == 1);
		M.Go(15.5f); if (M.Snares()->Get().GetTold().Num() == 0) { TestTrue(TEXT("Not again with nothing new"), !M.Snares()->Accuse() && M.Heard(TEXT("something new to put to them")) == 1); }
		M.Us->SetActorLocation(Ship->GetActorLocation() - FVector(1.0e6, 0.0, 0.0)); M.Go(27.f); const FShipMemory* Kept = St->Remembers(Name);
		TestTrue(*FString::Printf(TEXT("Helped, and she says so: regard %.2f"), Kept ? Kept->Regard : -9.f), !M.Snares()->IsOn() && Kept && (EShipDeed)Kept->LastDeed == EShipDeed::Helped && Kept->Regard > 0.3f && Kept->Regard < 0.7f && M.Heard(TEXT("nobody behind us, Captain, as you see")) == 1);
	}
	// Nobody the wiser for how she answered, it was the same answer that the other would have given; and somebody wiser, it was not.
	for (const float Roll : { 0.99f, 0.f })
	{
		FString Said[2]; for (const bool bMeans : { false, true }) { FSnareStage M(*FString::Printf(TEXT("SlonkSnareAsked%d%d"), Roll > 0.f, bMeans), false); M.Set(EKind::Call, bMeans); M.Go(1.f); M.Snares()->RollForTest = Roll; TestEqual(TEXT("Heard, or not"), M.Snares()->Prove(), Roll == 0.f); const FString Name = M.Snares()->GetCaller()->GetDisplayName(); for (const FBridgeLogEntry& L : M.Us->Systems->GetLog()) { if (L.Speaker.Contains(Name)) { Said[bMeans] = L.Text; } } }
		TestTrue(*FString::Printf(TEXT("She said \"%s\" and \"%s\""), *Said[0], *Said[1]), !Said[0].IsEmpty() && !Said[1].IsEmpty() && (Said[0] == Said[1]) == (Roll > 0.f));
	}
	// Whose the freighter is when it is over goes by what became of them, and not by where we are.
	enum class EEnding : uint8 { Peace, Withdraw, Destroyed, Fled, Stray };
	auto Ends = [&](const TCHAR* World, EEnding How)
	{
		FSnareStage M(World, false); M.Set(EKind::Call, true); AProceduralStarship* Ship = M.Snares()->GetCaller(); const FString Name = Ship->GetDisplayName(); TArray<AProceduralStarship*> Them; for (const TWeakObjectPtr<AProceduralStarship>& S : M.Snares()->GetShips()) { Them.Add(S.Get()); }
		M.Us->SetActorLocation(Ship->GetActorLocation() - FVector(4.0e6, 0.0, 0.0)); if (!TestTrue(TEXT("They come up"), M.Strikes(200.f))) { return; } M.Go(2.f);
		if (How == EEnding::Stray) { M.Hit(Ship, 5.f); M.Go(1.f); TestTrue(TEXT("Fired on"), Ship->bWeBegan); Ship->bWeBegan = false; /* (She has calmed down by herself; what we did is what we did.) */ }
		for (AProceduralStarship* S : Them)
		{
			if (How == EEnding::Peace || How == EEnding::Stray) { S->Conduct->Hail(SlonkMind::EHail::Peace, 0.f, 1.f); } else if (How == EEnding::Withdraw) { TestTrue(TEXT("Told that we go, she holds her fire"), S->Conduct->Hail(SlonkMind::EHail::Withdraw, 0.f, 1.f)); }
			else if (How == EEnding::Destroyed) { M.Hit(S, 1.0e6f); TestTrue(TEXT("Destroyed"), S->IsDying()); }
		}
		if (How == EEnding::Destroyed || How == EEnding::Fled) { M.Us->WarpDrive->EngageWarp(); }
		double With = 1.0e12; bool bSaid = false;
		M.GoAt(75.f, How == EEnding::Destroyed || How == EEnding::Fled ? 1.0e6 : 0.0, [&]() { if (!bSaid && Thanks(M) > 0) { bSaid = true; for (const AProceduralStarship* S : Them) { if (IsValid(S) && IsValid(Ship) && !S->IsDying() && !S->IsAway() && !S->IsInWarp()) { With = FMath::Min(With, FVector::Dist(S->GetActorLocation(), Ship->GetActorLocation()) / 1.0e5); } } } });
		const FShipMemory* Kept = St->Remembers(Name); const bool bHelped = Kept && (EShipDeed)Kept->LastDeed == EShipDeed::Helped, bFree = How == EEnding::Peace || How == EEnding::Destroyed;
		TestTrue(*FString::Printf(TEXT("%s: thanked %d times, helped %d, the nearest of them %.0f km from her then; %s"), World, Thanks(M), bHelped, With, *M.How()), Thanks(M) == (bFree ? 1 : 0) && bHelped == bFree && (!bFree || With > 900.0));
		if (How == EEnding::Fled) { TestTrue(TEXT("and we are told that they have her"), !M.Snares()->IsOn() && M.Heard(TEXT("is under way again")) == 1); }
		if (How == EEnding::Stray) { TestTrue(TEXT("and she does not answer us"), !M.Snares()->IsOn() && M.Heard(TEXT("doesn't answer us")) == 1); }
	};
	Ends(TEXT("SlonkSnarePeace"), EEnding::Peace); Ends(TEXT("SlonkSnareWithdraw"), EEnding::Withdraw); Ends(TEXT("SlonkSnareDestroyed"), EEnding::Destroyed); Ends(TEXT("SlonkSnareLeft"), EEnding::Fled); Ends(TEXT("SlonkSnareStray"), EEnding::Stray);
	// Found out by us while we are weak they stay for an answer; and when it is we who go off, that is no favour that they asked of us.
	{
		FSnareStage M(TEXT("SlonkSnareNoFavour"), false); M.Set(EKind::Call, true); AProceduralStarship* Ship = M.Snares()->GetCaller(); AProceduralStarship* One = M.Snares()->GetShips()[0].Get(); const FString Name = One->GetDisplayName();
		auto Hurt = [&]() { M.Us->HullIntegrity = 20.f; for (float& F : M.Us->ShieldFacing) { F = 0.f; } }; Hurt(); M.Us->SetActorLocation(One->GetActorLocation() - FVector(1.0e6, 0.0, 0.0)); M.Go(0.5f, Hurt); M.Snares()->RollForTest = 0.f;
		TestTrue(TEXT("Out they come"), M.Snares()->Accuse()); M.Go(1.f, Hurt); TestTrue(*(TEXT("and wait to hear from us: ") + M.How()), M.Mood(One) == EMood::Warning);
		M.Us->SetActorLocation(Ship->GetActorLocation() - FVector(3.0e8, 0.0, 0.0)); M.Go(8.f, Hurt); const FShipMemory* Kept = St->Remembers(Name); TestTrue(*(TEXT("Gone off, we are left alone, and it is not put down to our manners: ") + M.How()), M.Mood(One) == EMood::Calm && !(Kept && (EShipDeed)Kept->LastDeed == EShipDeed::Withdrew));
	}
	// From the other end of the system she is heard still; from another star she is not.
	{
		FSnareStage M(TEXT("SlonkSnareFar"), false); M.Set(EKind::Call, false); M.Us->SetActorLocation(FVector(4.0e14, 0.0, 0.0)); M.Go(60.f); TestTrue(TEXT("Heard from twenty-five astronomical units"), M.Snares()->IsCalling(M.Snares()->GetCaller()));
		M.Us->SetActorLocation(FVector(1.0e17, 0.0, 0.0)); M.Go(1.f); TestTrue(TEXT("and not from another star"), !M.Snares()->IsOn() && M.Heard(TEXT("We can't hear the")) == 1);
	}
	// A probe to a ship that calls sees what is behind her; and says so when it is nobody, or when she is not there any more.
	{ FSnareStage M(TEXT("SlonkSnareAlone"), false); M.Set(EKind::Call, false); M.Us->SetActorLocation(M.Snares()->GetCaller()->GetActorLocation() - FVector(1.0e8, 0.0, 0.0)); while (!M.Snares()->Get().GetTold().Contains(ESign::Failing) && M.Snares()->IsOn()) { M.Go(1.f); }
		M.Snares()->SendProbe(); M.Go(13.f); TestEqual(TEXT("Nobody near her"), M.Heard(TEXT("there's nobody near the")), 1); }
	{ FSnareStage M(TEXT("SlonkSnareVanished"), false); M.Set(EKind::Call, false); M.Go(1.f); M.Snares()->SendProbe(); M.Go(3.f); M.Snares()->GetCaller()->Destroy(); M.Go(2.f); TestTrue(TEXT("Nothing left to look at"), M.Heard(TEXT("nothing left to look at")) == 1 && !M.Snares()->HasProbeOut()); }
	{ FSnareStage M(TEXT("SlonkSnareLook"), false); M.Set(EKind::Call, true); M.Go(1.f); TestTrue(TEXT("It goes to her"), M.Snares()->SendProbe()); M.Go(13.f); TestTrue(TEXT("and finds them"), M.Snares()->Get().GetStage() == EStage::Found && M.Snares()->Get().GetTold().Contains(ESign::Reactor));
		// Found from thousands of kilometres off, they go, and one of them has a word to say about it.
		M.Go(0.2f); int32 Words = 0; for (const FBridgeLogEntry& L : M.Us->Systems->GetLog()) { Words += L.Text.Contains(SlonkMind::Speech(SlonkMind::EVoice::Orion, SlonkMind::ESay::Caught, 0)) || L.Text.Contains(SlonkMind::Speech(SlonkMind::EVoice::Orion, SlonkMind::ESay::Caught, 1)); }
		TestEqual(TEXT("One speaks for them"), Words, 1); bool bGoing = true; for (const TWeakObjectPtr<AProceduralStarship>& S : M.Snares()->GetShips()) { bGoing = bGoing && (M.Mood(S.Get()) == EMood::Leaving || M.Mood(S.Get()) == EMood::Calm); } TestTrue(*(TEXT("and they go: ") + M.How()), bGoing); }
	// Nobody comes: she is lost.
	{ FSnareStage M(TEXT("SlonkSnareLate"), false); M.Set(EKind::Call, false); TWeakObjectPtr<AProceduralStarship> Ship = M.Snares()->GetCaller(); M.Ships.Reset(); for (float T = 0.f; T < CallSeconds + 5.f; T += 0.5f) { M.Snares()->Run(0.5f); } TestTrue(TEXT("Lost"), !M.Snares()->IsOn() && M.Snares()->Get().GetEnd() == EEnd::Late && (!Ship.IsValid() || Ship->IsActorBeingDestroyed())); }
	UStandingSubsystem::StandIn = nullptr; St->RemoveFromRoot();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkSnareUnderWay, "Slonk.Snare.UnderWay", SLONK_TEST_FLAGS)
bool FSlonkSnareUnderWay::RunTest(const FString&)
{
	UStandingSubsystem* St = NewObject<UStandingSubsystem>(NewObject<UGameInstance>()); St->AddToRoot(); St->InitForTest(8000.0); UStandingSubsystem::StandIn = St;
	// However fast we go, whoever comes out of our wake is there when she has said that she is; and one that is found stays to be spoken to.
	int32 n = 0;
	for (const double KmS : { 0.0, 1000.0, 10000.0, 60000.0 })
	{
		{
			FSnareStage M(*FString::Printf(TEXT("SlonkSnareWay%d"), n++), false); M.Set(EKind::Shadow, true); AProceduralStarship* S = M.Ships[0];
			for (float T = 0.f; T < 400.f && M.Snares()->Get().GetStage() == EStage::Waiting; T += 0.5f) { M.GoAt(0.5f, KmS); if (M.Us->Systems->GetAlert() != EAlertState::Green) { M.Us->Systems->SetAlert(EAlertState::Green); } }
			TestTrue(TEXT("She strikes"), M.Snares()->Get().GetStage() == EStage::Struck); double Far = 0.0; M.GoAt(11.f, KmS, [&]() { Far = FMath::Max(Far, M.Km(S)); });
			TestTrue(*FString::Printf(TEXT("At %.0f km/s, never more than %.0f km off, and %.0f hull lost; %s"), KmS, Far, 100.f - M.Us->HullIntegrity, *M.How()), Far < 40.0 && M.Mood(S) == EMood::Fighting && M.Burnt > 0.f && (M.Torpedoes > 0) == (KmS == 0.0));
			M.GoAt(20.f, KmS); TestTrue(*FString::Printf(TEXT("and still at it when she flies for herself: %s"), *M.How()), M.Km(S) < 200.0);
		}
		{
			FSnareStage M(*FString::Printf(TEXT("SlonkSnareWay%d"), n++), false); M.Set(EKind::Shadow, true); AProceduralStarship* S = M.Ships[0]; const FString Name = S->GetDisplayName(); M.GoAt(3.f, KmS); M.Snares()->Swept(*S); M.GoAt(12.f, KmS);
			TestTrue(*FString::Printf(TEXT("Found at %.0f km/s, she waits for an answer beside us: %s"), KmS, *M.How()), M.Mood(S) == EMood::Warning && M.Km(S) < 40.0);
			M.GoAt(60.f, KmS); const FShipMemory* Kept = St->Remembers(Name); TestFalse(TEXT("Nobody asked us to go"), Kept && (EShipDeed)Kept->LastDeed == EShipDeed::Withdrew);
		}
	}
	// Told that we are going, and going, we are let go: she does not come along to see whether we do, though we were under way already.
	for (const TPair<double, double>& KmS : { TPair<double, double>(0.0, 1000.0), TPair<double, double>(25.0, 25.0), TPair<double, double>(1000.0, 1000.0) })
	{
		FSnareStage M(*FString::Printf(TEXT("SlonkSnareWayGo%.0f"), KmS.Key), false); M.Set(EKind::Shadow, true); AProceduralStarship* S = M.Ships[0]; M.GoAt(3.f, KmS.Key); M.Snares()->Swept(*S); M.GoAt(2.f, KmS.Key); auto Hurt = [&]() { M.Us->HullIntegrity = 30.f; for (float& F : M.Us->ShieldFacing) { F = 0.f; } }; M.GoAt(1.f, KmS.Key, Hurt);
		TestTrue(*(TEXT("She has us where she wants us, and lets us go: ") + M.How()), M.Mood(S) == EMood::Warning && S->Conduct->Hail(SlonkMind::EHail::Withdraw, 0.f, 1.f)); bool bFought = false; M.GoAt(90.f, KmS.Value, [&]() { Hurt(); bFought = bFought || M.Mood(S) == EMood::Fighting; });
		TestTrue(*(TEXT("We went, and nothing came of it: ") + M.How()), !bFought && (!M.Snares()->IsOn() || M.Km(S) > 700.0));
	}
	// Held in a beam and towed off, she is here still; and let go she is where she was let go.
	{
		FSnareStage M(TEXT("SlonkSnareWayTow"), false); M.Set(EKind::Shadow, true); AProceduralStarship* S = M.Ships[0]; M.GoAt(3.f, 1000.0); M.Snares()->Swept(*S); M.GoAt(2.f, 1000.0); S->SetTractored(true);
		auto Tow = [&](float Seconds, double KmS) { M.Go(Seconds, []() {}, [&]() { const FVector By(KmS * 5.0e3, 0.0, 0.0); M.Us->SetActorLocation(M.Us->GetActorLocation() + By); S->SetActorLocation(S->GetActorLocation() + By); }); };
		Tow(5.f, 3000.0); TestTrue(*(TEXT("In the beam: ") + M.How()), M.Mood(S) == EMood::Warning); Tow(1.f, 0.0); const double Was = M.Km(S); S->SetTractored(false); M.Go(2.f); TestTrue(*FString::Printf(TEXT("Let go at rest she is where she was, %.0f km off: %s"), Was, *M.How()), FMath::Abs(M.Km(S) - Was) < 10.0);
	}
	// So with those who come round a world to us.
	{
		FSnareStage M(TEXT("SlonkSnareWayRound")); if (!TestTrue(TEXT("Set"), M.SetBehind(1))) { return false; } TestTrue(TEXT("She comes"), M.Strikes());
		M.GoAt(14.f, 1000.0); double Far = 0.0; AProceduralStarship* S = M.Ships[0]; M.GoAt(10.f, 1000.0, [&]() { Far = FMath::Max(Far, M.Km(S)); }); TestTrue(*FString::Printf(TEXT("Round a world to us at a thousand, never more than %.0f km off; %s"), Far, *M.How()), Far < 60.0 && M.Mood(S) == EMood::Fighting);
	}
	// One that was only to watch does not begin a fight when she is found.
	for (const bool bHarm : { true, false })
	{
		FSnareStage M(bHarm ? TEXT("SlonkSnareHarm") : TEXT("SlonkSnareWatch"), false); M.Set(EKind::Shadow, bHarm); AProceduralStarship* S = M.Ships[0]; auto Hurt = [&]() { M.Us->HullIntegrity = 30.f; for (float& F : M.Us->ShieldFacing) { F = 0.f; } }; Hurt(); M.Go(2.f, Hurt); M.Snares()->Swept(*S);
		bool bFought = false; M.Go(60.f, [&]() { bFought = bFought || M.Mood(S) == EMood::Fighting; Hurt(); if (M.Us->Systems->GetAlert() != EAlertState::Green) { M.Us->Systems->SetAlert(EAlertState::Green); } });
		TestEqual(bHarm ? TEXT("Found, and we are hurt, she has a go at us") : TEXT("and one who was only to watch does not"), bFought, bHarm);
	}
	// Followed from open space down to a world, she keeps out of the air of it.
	{
		FSnareStage M(TEXT("SlonkSnareDown")); const FVector Middle = M.World_->GetActorLocation(); const double R = M.World_->GetRadiusCm(); M.Us->SetActorLocation(Middle + FVector(0.0, 0.0, 5.0e9)); M.Set(EKind::Shadow, false); M.Go(3.f);
		M.Us->SetActorLocation(Middle + FVector(0.0, 0.0, R + 2.0e6)); M.Go(4.f); TestTrue(*FString::Printf(TEXT("She keeps %.0f km up"), (FVector::Dist(M.Ships[0]->GetActorLocation(), Middle) - R) / 1.0e5), M.Ships[0]->Conduct->IsLying() && FVector::Dist(M.Ships[0]->GetActorLocation(), Middle) > R + 1.1e7);
	}
	// How long it is since the last one is counted from the end of it, in the time that there was.
	{
		FSnareStage M(TEXT("SlonkSnareSince"), false); const float Was = M.Traffic->SinceAmbush(); M.Go(10.f); TestTrue(TEXT("It is counted"), FMath::IsNearlyEqual(M.Traffic->SinceAmbush(), Was + 10.f, 0.5f));
		M.Set(EKind::Shadow, true); M.Go(5.f); TestEqual(TEXT("not while one is there"), M.Traffic->SinceAmbush(), 0.f); M.Snares()->Clear(); M.Ships.Reset(); M.Go(20.f); TestTrue(TEXT("and from then on"), FMath::IsNearlyEqual(M.Traffic->SinceAmbush(), 20.f, 0.5f));
		M.Set(EKind::Call, false); M.Go(5.f); TestTrue(TEXT("One who needs help is no ambush"), M.Traffic->SinceAmbush() > 20.f); M.Snares()->Clear(); M.Ships.Reset(); M.Set(EKind::Call, true); M.Go(5.f); TestEqual(TEXT("and one who does not is"), M.Traffic->SinceAmbush(), 0.f);
	}
	// Who stays to talk when she is found, and who would fight: by what she is, and what we are.
	{
		using namespace SlonkMind;
		auto Does = [](EStarshipClass Class, float Might, double Km, bool bHarm) { FMind Mind; const FNature N = NatureOf(Class, 7); Mind.Begin(N, 7); FOther O; O.Might = Might; O.RangeCm = Km * 1.0e5; Mind.Caught(O, bHarm); return TPair<EMood, bool>(Mind.GetMood(), Mind.PatienceLeft() > 0.f); };
		using R = TPair<EMood, bool>; const R Talks(EMood::Warning, false), Dares(EMood::Warning, true), Goes(EMood::Leaving, false);
		TestTrue(TEXT("A Klingon dares anybody"), Does(EStarshipClass::D7, 1.5f, 15.0, true) == Dares); TestTrue(TEXT("a Romulan the weaker"), Does(EStarshipClass::RomulanBirdOfPrey, 0.7f, 10.0, true) == Dares && Does(EStarshipClass::RomulanBirdOfPrey, 1.5f, 10.0, true) == Talks);
		TestTrue(TEXT("a raider too, or he goes"), Does(EStarshipClass::OrionPirate, 0.7f, 10.0, true) == Dares && Does(EStarshipClass::OrionPirate, 1.1f, 10.0, true) == Goes); TestTrue(TEXT("From far off they all go"), Does(EStarshipClass::D7, 1.f, 9000.0, true) == Goes && Does(EStarshipClass::OrionPirate, 0.5f, 9000.0, true) == Goes);
		TestTrue(TEXT("And with no harm meant nobody dares"), Does(EStarshipClass::D7, 1.f, 15.0, false) == Talks && Does(EStarshipClass::RomulanBirdOfPrey, 0.5f, 10.0, false) == Talks);
	}
	UStandingSubsystem::StandIn = nullptr; St->RemoveFromRoot();
	return true;
}
#endif
