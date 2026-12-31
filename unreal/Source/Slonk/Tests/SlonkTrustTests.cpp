// What the officers make of the captain's engineering orders over a whole watch, and their advice when it is taken as it was given.
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "SlonkHelmStage.h"
#include "../CrewRoster.h"
#include "../Orders.h"
#include "../ShipSystemsComponent.h"
#include "Engine/GameInstance.h"

namespace SlonkTrustHelpers
{
	/** A crew of our own, with a chief who thinks little of overdrive. */
	struct FTrustStage
	{
		UGameInstance* Outer = nullptr;
		UCrewRosterSubsystem* R = nullptr;
		FCrewMember* Chief = nullptr;
		FTrustStage()
		{
			Outer = NewObject<UGameInstance>(GetTransientPackage());
			Outer->AddToRoot();
			R = NewObject<UCrewRosterSubsystem>(Outer);
			R->AddToRoot();
			R->InitForTest(7);
			if (const FCrewMember* Head = R->Head(ECrewDepartment::Engineering)) { Chief = R->FindMutable(Head->Id); }
			if (!Chief) { return; }
			Chief->Condition = ECrewCondition::Fit;
			Chief->Activity = ECrewActivity::OnWatch;
			Chief->Facets.Init(50.f, int32(ECrewFacet::Count));
			Chief->Facets[int32(ECrewFacet::Discipline)] = 95.f;
			Chief->Facets[int32(ECrewFacet::Courage)] = 10.f;
			Chief->Traits.Reset();
			Chief->Memories.Reset();
			Chief->Trust = Chief->Stress = .2f;
		}
		~FTrustStage() { R->RemoveFromRoot(); Outer->RemoveFromRoot(); }
	};
	FCommandDecision Burst(EShipOrderResult Result, float Heat)
	{
		FCommandDecision D;
		D.Load = EShipSystem::Phasers;
		D.Result = Result;
		D.Heat = Heat;
		D.Seconds = 7.f;
		return D;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkSteadyBurstsTest, "Slonk.Crew.SteadyBursts",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FSlonkSteadyBurstsTest::RunTest(const FString&)
{
	using namespace SlonkTrustHelpers;
	FTrustStage Watch;
	if (!TestNotNull(TEXT("chief"), Watch.Chief)) { return false; }
	UCrewRosterSubsystem& R = *Watch.R;
	FCrewMember& Chief = *Watch.Chief;
	const FCommandDecision Safe = Burst(EShipOrderResult::Secured, .5f);
	R.NoteDecision(Safe);
	const float Trust = Chief.Trust, Stress = Chief.Stress;
	TestTrue(TEXT("a burst nobody needed costs something"), Trust < .19f && Stress > .21f && !Chief.Reaction.bCreditHeld);
	// Ten minutes of them, each stopped in time.
	for (int32 I = 0; I < 21; ++I) { R.NoteDecision(Safe); }
	AddInfo(FString::Printf(TEXT("After one: trust %.3f, stress %.3f. After 22: %.3f and %.3f"), Trust, Stress, Chief.Trust, Chief.Stress));
	TestTrue(TEXT("but not every time"), Chief.Trust > Trust - .02f && Chief.Stress < Stress + .02f && Chief.Reaction.bCreditHeld);
	TestTrue(TEXT("and each one is still talked about"), Chief.Reaction.Sequence == 22 && R.DebriefOfficer() == &Chief && !Chief.Reaction.WatchLine.IsEmpty());
	// Nor with the clock at x60, where the half minute that the grid takes to cool is half an hour aboard.
	{
		FTrustStage Fast;
		FCrewMember& Second = *Fast.Chief;
		const FCrewShipState Quiet;
		Fast.R->NoteDecision(Safe);
		const float Was = Second.Trust;
		int32 Held = 0;
		for (int32 I = 0; I < 21; ++I) { Fast.R->AdvanceSeconds(27.f * 60.f, Quiet, 27.f); Fast.R->NoteDecision(Safe); Held += Second.Reaction.bCreditHeld; }
		AddInfo(FString::Printf(TEXT("At x60: trust %.3f, then %.3f; stress %.3f; %d held; %.2f hours aboard and %.2f of the captain's"), Was, Second.Trust, Second.Stress, Held, Fast.R->GetExactHours(), Fast.R->GetCaptainHours()));
		TestTrue(TEXT("at x60"), Second.Trust > Was - .08f && Held == 21 && Fast.R->GetExactHours() > 9. && Fast.R->GetCaptainHours() < .25);
		Fast.R->AdvanceSeconds(900.f, Quiet, 900.f);
		Fast.R->NoteDecision(Safe);
		TestFalse(TEXT("till the quarter of an hour is over"), Second.Reaction.bCreditHeld);
	}
	const float Hotter = Chief.Trust;
	R.NoteDecision(Burst(EShipOrderResult::Secured, .75f));
	const float Past = Chief.Trust;
	TestTrue(TEXT("past the warning is another matter"), Past < Hotter - .03f);
	R.NoteDecision(Burst(EShipOrderResult::Secured, .75f));
	TestTrue(TEXT("each time"), Chief.Trust < Past - .03f);
	for (int32 I = 0; I < 2; ++I)
	{
		const float Was = Chief.Trust, Calm = Chief.Stress;
		R.NoteDecision(Burst(EShipOrderResult::Trip, .5f));
		TestTrue(TEXT("and so is a lost feed"), Chief.Trust < Was - .03f && Chief.Stress > Calm + .05f);
	}
	// A quarter of an hour later it is a new matter.
	Chief.Reaction.LastEasy -= .25;
	const float Later = Chief.Trust;
	R.NoteDecision(Safe);
	TestTrue(TEXT("Later it counts again"), Chief.Trust < Later - .01f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkAdviceTakenTest, "Slonk.Crew.AdviceTaken",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FSlonkAdviceTakenTest::RunTest(const FString&)
{
	using namespace SlonkTrustHelpers;
	using E = EShipSystem;
	FTrustStage Watch;
	if (!TestNotNull(TEXT("chief"), Watch.Chief)) { return false; }
	UCrewRosterSubsystem& R = *Watch.R;
	FCrewMember& Chief = *Watch.Chief;
	FCaptainBond& Bond = Chief.Captain;
	SlonkTest::FHelmStage M(TEXT("SlonkAdviceTaken"), 1.f);
	UShipSystemsComponent& Y = *M.Us->Systems;
	Y.UseRosterForTest(&R);
	auto Run = [&](float Seconds)
	{
		if (!Y.BeginOverdrive(E::Phasers, 1.f)) { return false; }
		for (float T = 0.f; T < Seconds; T += .05f) { Y.TickComponent(.05f, LEVELTICK_All, nullptr); }
		Y.StopOverdrive();
		return true;
	};
	FString Reply;
	TestTrue(TEXT("a burst"), Run(2.5f) && Chief.Reaction.Sequence == 1);
	TestTrue(TEXT("The chief would have moved power first"), R.DiscussDecision(Chief.Id, 1, Reply) && Bond.Pending == ECrewAdvice::Transfer && Bond.Request().Contains(TEXT("Transfer power to phasers")));
	// Said back as it was asked for.
	TestTrue(TEXT("Then do"), SlonkOrders::Hear(*M.Us, TEXT("Transfer power to phasers")) && Y.GetSystem(E::Phasers).Power > 1.1f);
	TestTrue(TEXT("and that was it"), Bond.Followed == 1 && Bond.PassedOver == 0 && Bond.Pending == ECrewAdvice::None);
	// With that transfer still in place nobody asks for one, and whoever did has had it.
	Bond.Pending = ECrewAdvice::Transfer;
	Bond.Load = E::Phasers;
	TestTrue(TEXT("another burst"), Run(2.5f));
	TestTrue(TEXT("The transfer was there"), Bond.Followed == 2 && Bond.PassedOver == 0 && Bond.Pending == ECrewAdvice::None);
	TestTrue(TEXT("so it is not asked for"), Chief.Reaction.Advice != ECrewAdvice::Transfer && !Chief.Reaction.Recommendation.IsEmpty());
	Y.BalancePower();
	Bond.Pending = ECrewAdvice::Transfer;
	TestTrue(TEXT("a third, without"), Run(2.5f));
	TestTrue(TEXT("is without"), Bond.PassedOver == 1);

	// Passed over again at once: it is counted, and costs no more trust.
	const float Blamed = Chief.Trust;
	const int32 Evidence = Bond.PeriodEvidence;
	Bond.Pending = ECrewAdvice::CheckPower;
	R.NoteDecision(Burst(EShipOrderResult::Secured, .1f));
	TestTrue(TEXT("again"), Bond.PassedOver == 2 && Bond.PeriodEvidence == Evidence - 1 && Chief.Trust > Blamed - .003f && Bond.LastResult.Contains(TEXT("again")));

	// A team is asked for only where there is none, and only as long as there is something to mend.
	R.NoteDecision(Burst(EShipOrderResult::Bypass, 0.f));
	Bond.Pending = ECrewAdvice::None;
	TestTrue(TEXT("in hand"), R.DiscussDecision(Chief.Id, R.LatestDecision(), Reply, true) && Bond.Pending == ECrewAdvice::None && Reply.Contains(TEXT("in hand")));
	Chief.Reaction.LastBypass = -1.;
	R.NoteDecision(Burst(EShipOrderResult::Bypass, 0.f));
	TestTrue(TEXT("not in hand"), R.DiscussDecision(Chief.Id, R.LatestDecision(), Reply) && Bond.Pending == ECrewAdvice::Repair);
	Bond.Load = E::Sensors;
	R.NoteMended(E::Warp);
	TestTrue(TEXT("Another system is not that one"), Bond.Pending == ECrewAdvice::Repair);
	Y.BuildCompartments();
	Y.DevSetIntegrity(E::Sensors, .97f);
	Y.RepairPerSecond = .05f;
	TestTrue(TEXT("There is work"), Y.NeedsRepair(E::Sensors));
	for (int32 I = 0; I < 4000 && Y.NeedsRepair(E::Sensors); ++I) { Y.TickComponent(.05f, LEVELTICK_All, nullptr); }
	TestTrue(TEXT("The chief's own team has done it, and nobody is blamed or thanked"), !Y.NeedsRepair(E::Sensors) && Bond.Pending == ECrewAdvice::None && Bond.Followed == 2 && Bond.PassedOver == 2);
	TestTrue(TEXT("Whole is in hand"), Y.RepairInHand(E::Sensors));
	Y.RepairPerSecond = 0.f;
	for (const E Hurt : { E::Warp, E::Impulse, E::Sensors }) { Y.DevSetIntegrity(Hurt, .5f); }
	Y.TickComponent(.05f, LEVELTICK_All, nullptr);
	TestEqual(TEXT("Two teams, three jobs"), int32(Y.RepairInHand(E::Warp)) + int32(Y.RepairInHand(E::Impulse)) + int32(Y.RepairInHand(E::Sensors)), 2);

	// The same talk twice over gives nothing.
	TestTrue(TEXT("listen"), R.Talk(Chief.Id, TEXT("listen"), Reply));
	Chief.Needs[int32(ECrewNeed::Recognition)] = .2f;
	TestTrue(TEXT("and again"), R.Talk(Chief.Id, TEXT("listen"), Reply) && Reply.Contains(TEXT("just spoke")));
	TestEqual(TEXT("with nothing gained"), Chief.Needs[int32(ECrewNeed::Recognition)], .2f);

	// "Officer" is somebody, for all that their trust can be shown.
	for (const TCHAR* Said : { TEXT("Officer, raise the shields"), TEXT("Raise the shields, officer"), TEXT("Engineering, raise the shields") })
	{
		SlonkOrders::FOrder Order;
		TestTrue(Said, SlonkOrders::Read(*M.Us, Said, Order) && Order.Is(TEXT("shields.up")));
	}
	SlonkOrders::FOrder Order;
	TestTrue(TEXT("Show officer trust"), SlonkOrders::Read(*M.Us, TEXT("Show officer trust"), Order) && Order.Is(TEXT("crew.history")));
	Y.UseRosterForTest(nullptr);
	return true;
}
#endif
