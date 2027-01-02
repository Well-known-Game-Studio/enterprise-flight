// Slonk - automation tests for the ship's systems that live without a world: the crew roster, the missions and
// the fleet. They run headless (tools/run_tests.sh) or from the editor's Session Frontend, under "Slonk.".
// Each test makes its subsystems with InitForTest, which skips the save slots and never writes them.

#include "Misc/AutomationTest.h"
#include "Kismet/GameplayStatics.h"
#include "../CrewRoster.h"
#include "../Missions.h"
#include "../Fleet.h"
#include "../Exploration.h"
#include "../Frontier.h"
#include "../Impactor.h"
#include "../Leviathan.h"
#include "../GlassWorld.h"
#include "../StarStorm.h"
#include "../Inquest.h"
#include "../Sentry.h"
#include "../Ark.h"
#include "../Hand.h"
#include "../Civilization.h"
#include "../LostBoat.h"
#include "../Assize.h"
#include "../GameClock.h"
#include "../WarpDriveComponent.h"
#include "../ShipInterior.h"
#include "../BridgeInteriorComponent.h"
#include "Components/BoxComponent.h"
#include "../ShipPlan.h"
#include "../StarshipPawn.h"
#include "../PlanetBody.h"
#include "../StarSystem.h"
#include "Engine/GameInstance.h"
#include "../ScienceLog.h"
#include "../ScienceScannerComponent.h"
#include "SlonkHelmStage.h"

#if WITH_DEV_AUTOMATION_TESTS

#define SLONK_TEST_FLAGS (EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

namespace
{
	/** A roster, a mission system and a fleet wired to each other, off the disk. */
	struct FSystems
	{
		UCrewRosterSubsystem* Roster = nullptr;
		UMissionSubsystem* Missions = nullptr;
		UFleetSubsystem* Fleet = nullptr;
		UExplorationSubsystem* Exploration = nullptr;
		UFrontierSubsystem* Frontier = nullptr;
		UGameInstance* Outer = nullptr;
		FSystems(int32 Seed = 7)
		{
			// The subsystems must live within a game instance; one that is never initialised has no collection of
			// its own, so they find each other through the test wiring instead.
			Outer = NewObject<UGameInstance>(GetTransientPackage());
			Outer->AddToRoot();
			Roster = NewObject<UCrewRosterSubsystem>(Outer);
			Missions = NewObject<UMissionSubsystem>(Outer);
			Fleet = NewObject<UFleetSubsystem>(Outer);
			Exploration = NewObject<UExplorationSubsystem>(Outer);
			Frontier = NewObject<UFrontierSubsystem>(Outer);
			Roster->AddToRoot(); Missions->AddToRoot(); Fleet->AddToRoot(); Exploration->AddToRoot(); Frontier->AddToRoot();
			Roster->InitForTest(Seed);
			Fleet->InitForTest(Roster, Missions);
			Missions->InitForTest(Roster, Fleet, Exploration, Frontier);
			Exploration->InitForTest(Missions, Frontier);
			Frontier->InitForTest(Missions, Exploration);
		}
		~FSystems() { Roster->RemoveFromRoot(); Missions->RemoveFromRoot(); Fleet->RemoveFromRoot(); Exploration->RemoveFromRoot(); Frontier->RemoveFromRoot(); Outer->RemoveFromRoot(); }
		/** A charted catalogue system with three worlds, the second habitable; its designation. */
		FString ChartedWithWorlds(int32 Index = 0) const
		{
			const FString D = Exploration->GetCatalogue()[Index].Designation;
			Exploration->Chart(D, false);
			Exploration->SetWorldsForTest(D, { D + TEXT(" I"), D + TEXT(" II"), D + TEXT(" III") }, { D + TEXT(" II") });
			return D;
		}
		FMissionShipState Alongside(const FString& Station = TEXT("Starbase 11")) const
		{
			FMissionShipState S = Ship(); S.bAlongside = true; S.StationName = Station; S.Nearby.Add(Station); return S;
		}
		FMissionShipState Ship(const FString& System = TEXT("Sol"), const TArray<FString>& Nearby = {}) const
		{
			FMissionShipState S; S.SystemName = System; S.Nearby = Nearby; return S;
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkHomeOrderTest, "Slonk.Systems.HomeOrder", SLONK_TEST_FLAGS)
bool FSlonkHomeOrderTest::RunTest(const FString& Parameters)
{
	// The home system lists its worlds in one order however the level hands them out: as the editor always has, the one the
	// level names itself last (its nebula's colours, and its neighbour's, hang on it).
	const int32 Numbers[] = { 132, 133, 136, 143, 0 };
	TArray<TObjectPtr<APlanetBody>> Listed;
	for (const int32 N : Numbers)
	{
		APlanetBody* W = NewObject<APlanetBody>(NewObject<UPackage>(nullptr, MakeUniqueObjectName(nullptr, UPackage::StaticClass()), RF_Transient), *FString::Printf(TEXT("PlanetBody_%d"), N), RF_Transient);
		if (N == 0) { W->PlanetName = TEXT("Caerulea"); }
		Listed.Add(W);
	}
	for (int32 Turn = 0; Turn < Listed.Num(); ++Turn)
	{
		TArray<TObjectPtr<APlanetBody>> Handed;
		for (int32 i = 0; i < Listed.Num(); ++i) { Handed.Add(Listed[(Turn + i * 2) % Listed.Num()]); }
		AStarSystem::OrderLevelWorlds(Handed);
		TestTrue(FString::Printf(TEXT("handed out in order %d, listed as ever"), Turn), Handed == Listed);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkCrewComplementTest, "Slonk.Crew.Complement", SLONK_TEST_FLAGS)
bool FSlonkCrewComplementTest::RunTest(const FString& Parameters)
{
	FSystems S(3);
	TestEqual(TEXT("502 aboard"), S.Roster->CountAboard(), 502);
	TSet<int32> Ids;
	for (const FCrewMember& M : S.Roster->GetRoster()) { TestFalse(TEXT("ids unique"), Ids.Contains(M.Id)); Ids.Add(M.Id); TestTrue(TEXT("named"), !M.FirstName.IsEmpty()); }
	for (int32 d = 0; d < (int32)ECrewDepartment::Count; ++d) { TestNotNull(*FString::Printf(TEXT("head of %s"), *UCrewRosterSubsystem::DepartmentName((ECrewDepartment)d)), S.Roster->Head((ECrewDepartment)d)); }
	// The same seed gives the same people.
	FSystems T(3);
	TestEqual(TEXT("deterministic names"), T.Roster->GetRoster()[10].FullName(), S.Roster->GetRoster()[10].FullName());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkCommandReactionsTest,"Slonk.Crew.CommandReactions",SLONK_TEST_FLAGS)
bool FSlonkCommandReactionsTest::RunTest(const FString&)
{
	FSystems Stage;
	auto& R=*Stage.Roster;
	// Change one feature at a time across a single watch facing the same decision.
	auto Member=[&](int32 Row) -> FCrewMember&
	{
		auto& M=*R.FindMutable(R.GetRoster()[Row].Id);
		M.Rank=ECrewRank::Lieutenant;
		M.Department=ECrewDepartment::Tactical;
		M.Condition=ECrewCondition::Fit;
		M.Activity=ECrewActivity::OnWatch;
		M.bHead=M.bSecond=false;
		M.Stress=.2f; M.Trust=.2f;
		M.Facets.Init(50.f,int32(ECrewFacet::Count));
		M.Skills.Init(40.f,int32(ECrewSkill::Count));
		M.Service=FCrewService{};
		M.Memories.Reset(); M.Traits.Reset();
		return M;
	};
	auto& Typical=Member(1);
	auto& Daring=Member(2);
	Daring.Facets[int32(ECrewFacet::Courage)]=95.f;
	Daring.Facets[int32(ECrewFacet::Discipline)]=15.f;
	auto& Cautious=Member(3);
	Cautious.Facets[int32(ECrewFacet::Courage)]=15.f;
	Cautious.Facets[int32(ECrewFacet::Discipline)]=95.f;
	auto& Seasoned=Member(4);
	Seasoned.Service.Engagements=12;
	auto& Tense=Member(5);
	Tense.Stress=.72f;
	auto& Trusting=Member(6);
	Trusting.Trust=.85f;
	auto& Scarred=Member(7);
	auto& Memory=Scarred.Memories.AddDefaulted_GetRef();
	Memory.Command=TEXT("Overdrive"); Memory.Weight=-.1f;
	auto& Absent=Member(8);
	Absent.Condition=ECrewCondition::Away;
	auto& Sleeping=Member(9);
	Sleeping.Activity=ECrewActivity::Sleeping;
	auto& Other=Member(10);
	auto& Unrelated=Other.Memories.AddDefaulted_GetRef();
	Unrelated.Command=TEXT("Bypass"); Unrelated.Weight=-.1f;
	auto& Captain=Member(11);
	Captain.Rank=ECrewRank::Captain;
	FCommandDecision Order;
	Order.Load=EShipSystem::Phasers; Order.Heat=.3f; Order.Seconds=.1f;
	R.NoteDecision(Order);
	TestEqual(TEXT("button tapping leaves no review"),R.LatestDecision(),0);
	Order.Seconds=4.5f;
	const float Before=UCrewRosterSubsystem::Able(Cautious,ECrewSkill::Tactical);
	R.NoteDecision(Order);
	TestTrue(TEXT("opposing judgments"),Daring.Trust>.2f && Cautious.Trust<.2f && Daring.Reaction.Reason!=Cautious.Reaction.Reason);
	TestTrue(TEXT("experience moderates stress"),Seasoned.Stress<Typical.Stress);
	TestTrue(TEXT("strain makes distrust worse"),Tense.Trust<Typical.Trust);
	TestTrue(TEXT("established trust buffers stress"),Trusting.Stress<Typical.Stress);
	TestTrue(TEXT("recall is specific"),Scarred.Trust<Typical.Trust && Other.Trust==Typical.Trust);
	TestTrue(TEXT("only witnesses"),!Absent.Reaction.Sequence && !Sleeping.Reaction.Sequence && !Captain.Reaction.Sequence);
	TestTrue(TEXT("existing skill checks respond"),UCrewRosterSubsystem::Able(Cautious,ECrewSkill::Tactical)<Before);
	const float Credited=Daring.Trust;
	R.NoteDecision(Order);
	TestEqual(TEXT("no repeated credit"),Daring.Trust,Credited);
	const float BeforeFault=Daring.Trust;
	Order.Result=EShipOrderResult::Trip;
	R.NoteDecision(Order);
	TestTrue(TEXT("even a bold officer remembers failure"),Daring.Trust<BeforeFault && !Daring.Memories.IsEmpty() &&
		Daring.Memories.Last().Command==TEXT("Overdrive") && Daring.Reaction.Order.Contains(TEXT("tripped")));
	auto* Save=NewObject<USlonkCrewSaveGame>();
	Save->Roster=R.GetRoster();
	TArray<uint8> Bytes;
	if (!TestTrue(TEXT("write crew save"),UGameplayStatics::SaveGameToMemory(Save,Bytes))) { return false; }
	auto* Loaded=Cast<USlonkCrewSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes));
	if (!TestTrue(TEXT("load crew save"),Loaded && Loaded->Roster.Num()==Save->Roster.Num())) { return false; }
	const auto& Again=Loaded->Roster[2];
	TestTrue(TEXT("opinion and reason persist"),Again.Reaction.Sequence==R.LatestDecision() &&
		Again.Trust==Daring.Trust && Again.Reaction.Reason==Daring.Reaction.Reason &&
		Again.Reaction.LastCredit==Daring.Reaction.LastCredit && !Again.Memories.IsEmpty() && Again.Memories.Last().Command==TEXT("Overdrive"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkCommandContextTest,"Slonk.Crew.CommandContext",SLONK_TEST_FLAGS)
bool FSlonkCommandContextTest::RunTest(const FString&)
{
	FSystems Stage;
	auto& R=*Stage.Roster;
	const auto* Chief=R.Head(ECrewDepartment::Engineering);
	if (!TestNotNull(TEXT("chief"),Chief)) { return false; }
	auto& M=*R.FindMutable(Chief->Id);
	M.Condition=ECrewCondition::Fit; M.Stress=.3f; M.Trust=.1f;
	const auto Initial=M;
	auto JudgeSameOrder=[&](bool Fire,bool Rescue,EShipOrderResult Result)
	{
		M=Initial;
		FCommandDecision D;
		D.Load=EShipSystem::Warp; D.Heat=.6f; D.Seconds=9.f;
		D.bUnderFire=Fire; D.bRescue=Rescue; D.Result=Result;
		R.NoteDecision(D);
		return M.Reaction.TrustChange;
	};
	const float Plain=JudgeSameOrder(false,false,EShipOrderResult::Secured);
	TestTrue(TEXT("under fire"),JudgeSameOrder(true,false,EShipOrderResult::Secured)>Plain);
	TestTrue(TEXT("on a rescue"),JudgeSameOrder(false,true,EShipOrderResult::Secured)>Plain);
	TestTrue(TEXT("automatic cutoff costs trust"),JudgeSameOrder(false,false,EShipOrderResult::ThermalStop)<Plain);
	const float Effect=JudgeSameOrder(false,false,EShipOrderResult::Bypass);
	const float Relief=M.Stress;
	FCommandDecision Cable;
	Cable.Result=EShipOrderResult::Bypass; Cable.Load=EShipSystem::Warp;
	R.NoteDecision(Cable);
	TestTrue(TEXT("bypass relieves strain only once"),Effect>0.f && Relief<Initial.Stress && M.Stress==Relief);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkCrewDebriefTest, "Slonk.Crew.Debrief", SLONK_TEST_FLAGS)
bool FSlonkCrewDebriefTest::RunTest(const FString&)
{
	FSystems Stage;
	auto& R = *Stage.Roster;
	const auto* Head = R.Head(ECrewDepartment::Engineering);
	if (!TestNotNull(TEXT("chief"),Head)) { return false; }
	auto& Chief = *R.FindMutable(Head->Id);
	Chief.Activity = ECrewActivity::OnWatch;
	Chief.Trust = .3f;
	Chief.Stress = .2f;
	FCommandDecision D;
	D.Load = EShipSystem::Phasers;
	D.Result = EShipOrderResult::Trip;
	D.Seconds = 12.f;
	D.Heat = .8f;
	R.NoteDecision(D);
	TestTrue(TEXT("chief and a real watch member discuss the fault"), R.DebriefOfficer() == &Chief &&
		!Chief.Reaction.Exchange.IsEmpty() && Chief.Reaction.Recommendation.Contains(TEXT("casualty")));
	const auto Before = Chief;
	const FString Tally = R.DecisionReport();
	FString Answer;
	TestFalse(TEXT("stale decision rejected"), R.DiscussDecision(Chief.Id,0,Answer));
	TestTrue(TEXT("captain listens"), R.DiscussDecision(Chief.Id,1,Answer));
	TestTrue(TEXT("partial recovery"), Chief.Trust > Before.Trust && Chief.Trust < .3f &&
		Chief.Stress < Before.Stress && Chief.Stress > .2f);
	const float After = Chief.Trust;
	TestTrue(TEXT("original reaction retained"), R.DecisionReport() == Tally &&
		Chief.Reaction.Reason == Before.Reaction.Reason && Chief.Reaction.TrustChange == Before.Reaction.TrustChange);
	TestFalse(TEXT("read once"), R.DiscussDecision(Chief.Id,1,Answer));
	TestEqual(TEXT("no trust farming"), Chief.Trust, After);
	auto* Save = NewObject<USlonkCrewSaveGame>();
	Save->Roster.Add(Chief);
	TArray<uint8> Bytes;
	if (!TestTrue(TEXT("write discussion"),UGameplayStatics::SaveGameToMemory(Save,Bytes))) { return false; }
	auto* Loaded = Cast<USlonkCrewSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes));
	if (!TestTrue(TEXT("read discussion"), Loaded && Loaded->Roster.Num()==1)) { return false; }
	const auto& Saved = Loaded->Roster[0].Reaction;
	TestTrue(TEXT("conversation and outcome survive"), !Saved.FollowUp.IsEmpty() && Saved.FollowUp==Chief.Reaction.FollowUp &&
		Saved.Exchange == Chief.Reaction.Exchange && Saved.Recommendation == Chief.Reaction.Recommendation);
	D.Result = EShipOrderResult::Bypass;
	R.NoteDecision(D);
	TestTrue(TEXT("fresh discussion only"), Chief.Reaction.FollowUp.IsEmpty() &&
		Chief.Reaction.Recommendation.Contains(TEXT("jumper")) && !R.DiscussDecision(Chief.Id,1,Answer));
	const float Relief = Chief.Stress;
	const float Goodwill = Chief.Trust;
	TestTrue(TEXT("listening to good news cannot double the benefit"), R.DiscussDecision(Chief.Id,2,Answer) &&
		Chief.Stress == Relief && Chief.Trust == Goodwill);
	Chief.Condition = ECrewCondition::Away;
	TestTrue(TEXT("unavailable chief gives way"),R.DebriefOfficer()!=&Chief);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkCaptainBondTest, "Slonk.Crew.CaptainBond", SLONK_TEST_FLAGS)
bool FSlonkCaptainBondTest::RunTest(const FString&)
{
	FSystems Stage;
	auto& R = *Stage.Roster;
	const auto* Head = R.Head(ECrewDepartment::Engineering);
	if (!TestNotNull(TEXT("chief"), Head)) { return false; }
	auto& Chief = *R.FindMutable(Head->Id);
	Chief.Facets[int32(ECrewFacet::Discipline)] = 95.f;
	Chief.Facets[int32(ECrewFacet::Courage)] = 10.f;
	Chief.Traits.Reset();
	auto& Bond = Chief.Captain;
	FCommandDecision D;
	D.Load = EShipSystem::Phasers; D.Seconds = 5.f; D.Heat = .4f;
	R.NoteDecision(D);
	FString Reply;
	TestTrue(TEXT("only heard advice opens a request"), Bond.Pending == ECrewAdvice::None &&
		R.DiscussDecision(Chief.Id, R.LatestDecision(), Reply) && Bond.Pending == ECrewAdvice::Transfer);
	auto Resolve = [&]()
	{
		const int32 Id = Stage.Missions->DevSpawn(EMissionKind::Anomaly, EMissionSource::Event);
		FMissionOutcome Out;
		return Stage.Missions->Act(Id, 1, Out, Reply) && Out.bMissionOver;
	};
	TestTrue(TEXT("mission ended without inventing a verdict"), Resolve() && Bond.Checkpoints == 1 &&
		Bond.Pending == ECrewAdvice::Transfer && Bond.Pattern == 0.f);
	const float Before = Chief.Trust;
	R.NoteAdviceAction(ECrewAdvice::Transfer, EShipSystem::Shields);
	R.NoteAdviceAction(ECrewAdvice::CheckCoolant);
	TestTrue(TEXT("unrelated orders do not count"), Bond.Pending == ECrewAdvice::Transfer && Chief.Trust == Before);
	const auto Original = Chief.Reaction;
	R.NoteAdviceAction(ECrewAdvice::Transfer, D.Load);
	TestTrue(TEXT("matched next mission"), Bond.Followed == 1 && Chief.Trust > Before && Bond.Pending == ECrewAdvice::None);
	const float After = Chief.Trust;
	R.NoteAdviceAction(ECrewAdvice::Transfer, D.Load);
	TestTrue(TEXT("once without retconning"), After == Chief.Trust && Original.TrustChange == Chief.Reaction.TrustChange);
	TestTrue(TEXT("next close incorporates evidence"), Resolve() && Bond.Checkpoints == 2 &&
		Bond.Milestones.Num() == 2 && Bond.Pattern > 0.f);
	TestTrue(TEXT("repeated mission titles are distinguishable"), Bond.Milestones.Num()==2 && Bond.Milestones[0].StartsWith(TEXT("#")) &&
		Bond.Milestones[0].Left(2) != Bond.Milestones[1].Left(2));
	R.NoteDecision(D);
	TestTrue(TEXT("second debrief"), R.DiscussDecision(Chief.Id,R.LatestDecision(),Reply));
	R.NoteDecision(D);
	TestTrue(TEXT("skipping a transfer counts"), Bond.PassedOver == 1 && Bond.Pending == ECrewAdvice::None);
	TestTrue(TEXT("third debrief"), R.DiscussDecision(Chief.Id,R.LatestDecision(),Reply));
	D.bUnderFire = true;
	R.NoteDecision(D);
	TestTrue(TEXT("emergencies excuse overriding advice"), Bond.PassedOver==1 && Bond.LastResult.Contains(TEXT("Emergency")));
	R.RecordMissionTrust(TEXT("Third"), TEXT("Complete"));
	TestTrue(TEXT("recent behavior can reverse the pattern"),Bond.Pattern < 0.f);
	auto* Save = NewObject<USlonkCrewSaveGame>();
	Save->Roster.Add(Chief);
	TArray<uint8> Bytes;
	if (!TestTrue(TEXT("save trust"),UGameplayStatics::SaveGameToMemory(Save,Bytes))) { return false; }
	auto* Loaded = Cast<USlonkCrewSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes));
	if (!TestTrue(TEXT("load trust"), Loaded && Loaded->Roster.Num()==1)) { return false; }
	const auto& Again = Loaded->Roster[0].Captain;
	TestTrue(TEXT("persistent history"), Again.Milestones==Bond.Milestones && Again.LastResult==Bond.LastResult &&
		Again.Followed == 1 && Again.PassedOver == 1 && Again.Pattern == Bond.Pattern);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkCaptainLimitsTest, "Slonk.Crew.AdviceLimits", SLONK_TEST_FLAGS)
bool FSlonkCaptainLimitsTest::RunTest(const FString&)
{
	FSystems Stage;
	auto& R = *Stage.Roster;
	const auto* Head = R.Head(ECrewDepartment::Engineering);
	if (!TestNotNull(TEXT("chief"),Head)) { return false; }
	auto& Chief = *R.FindMutable(Head->Id);
	auto& Bond = Chief.Captain;
	FCommandDecision D;
	D.Load = EShipSystem::Impulse; D.Seconds = 10.f; D.Heat = .8f;
	R.NoteDecision(D);
	FString Reply;
	TestTrue(TEXT("requested a limit"), R.DiscussDecision(Chief.Id,R.LatestDecision(),Reply) && Bond.Pending==ECrewAdvice::Heat);
	D.Heat = .45f; D.Result = EShipOrderResult::Trip;
	R.NoteDecision(D);
	TestTrue(TEXT("early trip inconclusive"), Bond.Pending==ECrewAdvice::Heat && !Bond.PassedOver);
	D.Result = EShipOrderResult::Secured;
	R.NoteDecision(D);
	TestEqual(TEXT("manual stop counts"),Bond.Followed,1);
	D.Result = EShipOrderResult::Flushed;
	R.NoteDecision(D);
	R.DiscussDecision(Chief.Id,R.LatestDecision(),Reply);
	const float Before = Chief.Trust;
	R.NoteAdviceAction(ECrewAdvice::CheckCoolant, D.Load);
	TestTrue(TEXT("mid-burst check is too late"), Bond.Pending == ECrewAdvice::CheckCoolant);
	R.NoteAdviceAction(ECrewAdvice::CheckCoolant);
	TestTrue(TEXT("no repeated goodwill"),Bond.Pending==ECrewAdvice::None && Bond.Followed==2 && Bond.PeriodEvidence==1 && Chief.Trust==Before);
	D.Result = EShipOrderResult::SupplyLost;
	R.NoteDecision(D);
	R.DiscussDecision(Chief.Id,R.LatestDecision(),Reply);
	TestTrue(TEXT("inspect feeds"),Bond.Pending==ECrewAdvice::CheckFeeds);
	for (int32 i=0;i<5;++i) { R.RecordMissionTrust(TEXT("Test"),TEXT("Complete")); }
	Chief.Trust = .0786f;
	R.RecordMissionTrust(TEXT("First"),TEXT("Complete"));
	Chief.Trust = .1064f;
	R.RecordMissionTrust(TEXT("Next"),TEXT("Complete"));
	TestTrue(TEXT("change balances displayed points"),Bond.Milestones[0].EndsWith(TEXT("+10.6 (+2.7)")));
	TestTrue(TEXT("old advice expires without blame, four recent entries"),Bond.Pending==ECrewAdvice::None &&
		Bond.PassedOver==0 && Bond.Milestones.Num()==4);
	R.Talk(Chief.Id, TEXT("listen"), Reply);
	const float Listened = Chief.Trust;
	R.Talk(Chief.Id, TEXT("listen"), Reply);
	TestTrue(TEXT("repeating a conversation earns no extra trust"), Listened > .1064f && Chief.Trust == Listened);
	Chief.bHead = false;
	Chief.Activity = ECrewActivity::Mess;
	Bond.Pending = ECrewAdvice::Transfer;
	Bond.Load = D.Load;
	D.Result = EShipOrderResult::Secured;
	R.NoteDecision(D);
	TestTrue(TEXT("watch change cannot erase a request"), Bond.PassedOver == 1 && Bond.Pending == ECrewAdvice::None);
	for (int32 i=0; i<40; ++i)
	{
		Bond.Pending = ECrewAdvice::Transfer;
		R.NoteDecision(D);
		R.RecordMissionTrust(TEXT("Patrol"), TEXT("Complete"));
	}
	TestTrue(TEXT("bounded adverse history"), Bond.Pattern >= -1.f && Bond.Pattern < -.95f && Chief.Trust >= -1.f);
	for (int32 i=0; i<12; ++i)
	{
		Bond.LastCredit = -1.;
		Bond.Pending = ECrewAdvice::Transfer;
		R.NoteAdviceAction(ECrewAdvice::Transfer, D.Load);
		R.RecordMissionTrust(TEXT("Patrol"), TEXT("Complete"));
	}
	TestTrue(TEXT("sustained follow-through recovers outlook"), Bond.Pattern > .95f && Bond.Pattern <= 1.f &&
		Chief.Trust > -1.f && Bond.Milestones.Num() == 4);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkBridgeRemarkTest, "Slonk.Crew.BridgeRemark", SLONK_TEST_FLAGS)
bool FSlonkBridgeRemarkTest::RunTest(const FString&)
{
	FSystems Stage;
	auto& R = *Stage.Roster;
	const auto* Head = R.Head(ECrewDepartment::Engineering);
	if (!TestNotNull(TEXT("chief"),Head)) { return false; }
	R.FindMutable(Head->Id)->Activity = ECrewActivity::OnWatch;
	FCommandDecision D;
	D.Load = EShipSystem::Warp;
	D.Seconds = 6.f;
	D.Heat = .4f;
	R.NoteDecision(D);
	TestNull(TEXT("no immediate interruption"),R.TakeBridgeRemark(3.f,true));
	TestNull(TEXT("emergency takes priority"),R.TakeBridgeRemark(3.f,false));
	D.Load = EShipSystem::Shields;
	R.NoteDecision(D);
	const auto* Who = R.TakeBridgeRemark(5.f,true);
	TestTrue(TEXT("only the newest decision"),Who && Who->Reaction.WatchLine.Contains(TEXT("Shields")) &&
		Who->Reaction.WatchLine != Who->Reaction.Recommendation);
	R.NoteDecision(D);
	TestNull(TEXT("quiet period"),R.TakeBridgeRemark(5.f,true));
	R.TakeBridgeRemark(45.f,true);
	R.NoteDecision(D);
	TestNull(TEXT("drop outdated report"), R.TakeBridgeRemark(17.f,true));
	R.NoteDecision(D);
	for (const auto& M : R.GetRoster())
	{
		if (M.bHead || M.bSecond) { R.FindMutable(M.Id)->Activity = ECrewActivity::Sleeping; }
	}
	TestNull(TEXT("no off-duty speakers"), R.TakeBridgeRemark(5.f,true));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkCrewCheckTest, "Slonk.Crew.Check", SLONK_TEST_FLAGS)
bool FSlonkCrewCheckTest::RunTest(const FString& Parameters)
{
	FSystems S;
	const FCrewCheck Easy = S.Roster->Check(ECrewSkill::Science, 0.f, {});
	TestTrue(TEXT("nothing to it"), Easy.bSuccess);
	TestTrue(TEXT("someone led"), Easy.BestId >= 0);
	TestFalse(TEXT("summary"), Easy.Summary.IsEmpty());
	const FCrewCheck Hard = S.Roster->Check(ECrewSkill::Science, 500.f, {});
	TestFalse(TEXT("beyond anyone"), Hard.bSuccess);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkCrewExperienceTest, "Slonk.Crew.Experience", SLONK_TEST_FLAGS)
bool FSlonkCrewExperienceTest::RunTest(const FString& Parameters)
{
	FSystems S;
	const float Before = S.Roster->MeanTrust();
	FCrewExperience E; E.Tag = TEXT("Combat.ShipSpared"); E.Intensity = 1.f; E.Group = TEXT("Klingon"); E.bCaptainsChoice = true; E.Text = TEXT("a cruiser spared");
	S.Roster->Experience(E);
	TestNotEqual(TEXT("trust moved"), S.Roster->MeanTrust(), Before);

	// A ship destroyed by the captain's order: an enemy, one that had done nothing, a friend, each harder to forgive than the
	// last. Whoever holds with no fighting takes the harmless one worst of all; and nobody blames her own people for her end.
	struct FTaken { float Trust = 0.f, Pacifist = 0.f, Bias = 0.f; int32 Pacifists = 0; };
	auto Take = [](const TCHAR* Tag)
	{
		FSystems T; FTaken Out; TMap<int32, TPair<float, float>> Was;
		for (const FCrewMember& M : T.Roster->GetRoster()) { Was.Add(M.Id, { M.Trust, M.Bias(TEXT("Klingon")) }); }
		FCrewExperience L; L.Tag = Tag; L.Intensity = 0.7f; L.Group = TEXT("Klingon"); L.bCaptainsChoice = true; L.Text = TEXT("a cruiser destroyed");
		T.Roster->Experience(L);
		for (const FCrewMember& M : T.Roster->GetRoster())
		{
			const TPair<float, float>& W = Was[M.Id];
			Out.Trust += M.Trust - W.Key; Out.Bias += FMath::Abs(M.Bias(TEXT("Klingon")) - W.Value);
			if (M.HasTrait(TEXT("Pacifist"))) { Out.Pacifist += M.Trust - W.Key; ++Out.Pacifists; }
		}
		return Out;
	};
	const FTaken Enemy = Take(TEXT("Combat.EnemyDestroyed")), Stranger = Take(TEXT("Combat.StrangerLost")), Friend = Take(TEXT("Combat.FriendlyLost"));
	TestTrue(*FString::Printf(TEXT("Trust: an enemy %.2f, a stranger %.2f, a friend %.2f"), Enemy.Trust, Stranger.Trust, Friend.Trust), Stranger.Trust < 0.f && Stranger.Trust < Enemy.Trust && Friend.Trust < Stranger.Trust);
	TestTrue(*FString::Printf(TEXT("%d pacifists: an enemy %.2f, a stranger %.2f"), Stranger.Pacifists, Enemy.Pacifist, Stranger.Pacifist), Stranger.Pacifists > 0 && Stranger.Pacifist < Enemy.Pacifist);
	TestTrue(*FString::Printf(TEXT("Nobody thinks the worse of Klingons for it (%.3f; for a friend's end, %.3f)"), Stranger.Bias, Friend.Bias), Stranger.Bias == 0.f && Friend.Bias > 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkCrewTransferTest, "Slonk.Crew.Transfer", SLONK_TEST_FLAGS)
bool FSlonkCrewTransferTest::RunTest(const FString& Parameters)
{
	FSystems S;
	// Someone fit and not a head, with a friend aboard.
	const FCrewMember* Who = nullptr;
	for (const FCrewMember& M : S.Roster->GetRoster()) { if (!M.bHead && M.IsFit() && M.Relationships.Num() > 0 && M.Relationships[0].Affinity > 0.4f) { Who = &M; break; } }
	if (!TestNotNull(TEXT("a candidate"), Who)) { return false; }
	const int32 Id = Who->Id, Friend = Who->Relationships[0].Other;
	FCrewMember Gone; FString Reply;
	TestTrue(TEXT("transfers out"), S.Roster->TransferOut(Id, TEXT("USS Hood"), Gone, Reply));
	TestEqual(TEXT("marked transferred"), (int32)S.Roster->Find(Id)->Condition, (int32)ECrewCondition::Transferred);
	TestEqual(TEXT("one fewer aboard"), S.Roster->CountAboard(), 501);
	const FCrewMember* F = S.Roster->Find(Friend);
	bool bTie = false; for (const FCrewTie& T : F->Ties) { bTie |= T.Place == TEXT("USS Hood") && T.Name == Gone.FullName(); }
	TestTrue(TEXT("the friend keeps a tie aboard the Hood"), bTie);
	// And back aboard as a new record.
	TestTrue(TEXT("joins"), S.Roster->Join(Gone, TEXT("Back from the Hood."), Reply));
	TestEqual(TEXT("aboard again"), S.Roster->CountAboard(), 502);
	TestFalse(TEXT("a real posting"), S.Roster->GetRoster().Last().Posting.IsEmpty());
	TestNotEqual(TEXT("a new id"), S.Roster->GetRoster().Last().Id, Id);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkCrewTieMatchTest, "Slonk.Crew.TieMatch", SLONK_TEST_FLAGS)
bool FSlonkCrewTieMatchTest::RunTest(const FString& Parameters)
{
	// A tie is to a name aboard a ship: word of a namesake lost aboard another ship is nothing to them, and only
	// the right ship's loss is mourned and takes the tie.
	FSystems S;
	const FCrewMember* Who = nullptr;
	for (const FCrewMember& M : S.Roster->GetRoster()) { if (!M.bHead && M.IsFit() && M.Relationships.Num() > 0 && M.Relationships[0].Affinity > 0.4f) { Who = &M; break; } }
	if (!TestNotNull(TEXT("a candidate"), Who)) { return false; }
	const int32 Friend = Who->Relationships[0].Other;
	FCrewMember Gone; FString Reply;
	TestTrue(TEXT("transfers out"), S.Roster->TransferOut(Who->Id, TEXT("USS Hood"), Gone, Reply));
	const FCrewMember* F = S.Roster->Find(Friend);
	const int32 TiesBefore = F->Ties.Num(), EventsBefore = F->History.Num();
	TestTrue(TEXT("the tie is to the Hood"), UCrewRosterSubsystem::FindShipTie(*F, Gone.FullName(), TEXT("USS Hood")) != INDEX_NONE);
	S.Roster->TieLost(Friend, Gone.FullName(), TEXT("USS Lexington"));
	TestEqual(TEXT("a namesake elsewhere: no tie lost"), F->Ties.Num(), TiesBefore);
	TestEqual(TEXT("nothing to mourn"), F->History.Num(), EventsBefore);
	// Two ties to the same name aboard her (a sister who is also an old shipmate) go together, mourned once.
	{ FCrewTie T; T.Name = Gone.FullName(); T.Relation = TEXT("sister"); T.bFamily = true; T.Kind = ECrewTiePlace::Ship; T.Place = TEXT("USS Hood"); S.Roster->FindMutable(Friend)->Ties.Add(T); }
	S.Roster->TieLost(Friend, Gone.FullName(), TEXT("USS Hood"));
	TestEqual(TEXT("both ties gone"), F->Ties.Num(), TiesBefore - 1);
	TestTrue(TEXT("no tie to the Hood left"), UCrewRosterSubsystem::FindShipTie(*F, Gone.FullName(), TEXT("USS Hood")) == INDEX_NONE);
	int32 Bereaved = 0; for (const FCrewEvent& E : F->History) { Bereaved += E.Kind == ECrewEventKind::Bereaved; }
	TestEqual(TEXT("bereaved once"), Bereaved, 1);
	TestTrue(TEXT("as family"), F->History.Last().Kind == ECrewEventKind::Bereaved && F->History.Last().Text.Contains(TEXT("sister")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkClockScaleTest, "Slonk.Clock.Scale", SLONK_TEST_FLAGS)
bool FSlonkClockScaleTest::RunTest(const FString& Parameters)
{
	// The presets step both ways and stop at the ends.
	TestEqual(TEXT("up from 1"), UGameClockSubsystem::Step(1.f, 1), 10.f);
	TestEqual(TEXT("up from 60"), UGameClockSubsystem::Step(60.f, 1), 600.f);
	TestEqual(TEXT("top stays"), UGameClockSubsystem::Step(3600.f, 1), 3600.f);
	TestEqual(TEXT("down from 600"), UGameClockSubsystem::Step(600.f, -1), 60.f);
	TestEqual(TEXT("down from between"), UGameClockSubsystem::Step(100.f, -1), 60.f);
	TestEqual(TEXT("bottom stays"), UGameClockSubsystem::Step(1.f, -1), 1.f);
	// The ramp climbs through log space and comes down faster than it went up; it lands exactly.
	float S = 1.f; int32 Up = 0; while (S < 3600.f - 0.01f && Up < 1000) { S = UGameClockSubsystem::Ramp(S, 3600.f, 1.f / 60.f); ++Up; }
	TestTrue(TEXT("reaches the top within a few seconds"), Up > 30 && Up < 240);
	TestEqual(TEXT("lands on the target"), S, 3600.f);
	int32 Down = 0; while (S > 1.f + 0.01f && Down < 1000) { S = UGameClockSubsystem::Ramp(S, 1.f, 1.f / 60.f); ++Down; }
	TestTrue(TEXT("comes down faster"), Down < Up);
	TestEqual(TEXT("lands on x1"), S, 1.f);
	// The stock warp law: warp 1 is c, warp 9 about 1516 c, and four light-years at warp 7 is a little over two days.
	const double C = 2.99792458e10;
	TestTrue(TEXT("warp 1 is c"), FMath::IsNearlyEqual(UWarpDriveComponent::SpeedForFactor(1.0) / C, 1.0, 1e-6));
	TestTrue(TEXT("warp 9"), FMath::IsNearlyEqual(UWarpDriveComponent::SpeedForFactor(9.0) / C, 1516.4, 1.0));
	const double Hours = UWarpDriveComponent::HoursFor(4.0 * 9.4607e17, 7.0);
	TestTrue(*FString::Printf(TEXT("4 ly at warp 7 is about 53 h (%.1f)"), Hours), FMath::IsNearlyEqual(Hours, 53.4, 0.5));
	TestTrue(TEXT("transwarp climbs"), UWarpDriveComponent::SpeedForFactor(9.99) > UWarpDriveComponent::SpeedForFactor(9.9) * 900.0);
	// The fleet's cruise table.
	TestEqual(TEXT("Excelsior cruise"), UFleetSubsystem::CruiseFactor(TEXT("Excelsior")), 8.f);
	TestEqual(TEXT("Miranda cruise"), UFleetSubsystem::CruiseFactor(TEXT("Miranda")), 6.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkFleetLegTest, "Slonk.Fleet.Leg", SLONK_TEST_FLAGS)
bool FSlonkFleetLegTest::RunTest(const FString& Parameters)
{
	// Without a world the places are unknown: a near leg is an hour, a far one a day; the record carries the leg
	// out and uses it again for the way home.
	FSystems S;
	S.Fleet->RegisterShip(TEXT("USS Hood"), TEXT("Excelsior"), TEXT("Starbase 11"), TEXT("Sol"));
	const FFleetShip* H = S.Fleet->Find(TEXT("USS Hood"));
	if (!TestNotNull(TEXT("registered"), H)) { return false; }
	TestEqual(TEXT("a near leg"), S.Fleet->LegHours(*H, TEXT("Sirius III"), false), 1.0);
	TestEqual(TEXT("a far leg"), S.Fleet->LegHours(*H, TEXT("Sirius"), true), 24.0);
	FString Reply; TestTrue(TEXT("sent out"), S.Fleet->DevMission(TEXT("USS Hood"), Reply));
	H = S.Fleet->Find(TEXT("USS Hood"));
	TestTrue(TEXT("under way"), H->Mission.Task == EFleetTask::UnderWay);
	TestEqual(TEXT("the leg is the countdown"), H->Mission.HoursLeft, H->Mission.TravelHours);
	TestTrue(TEXT("at least an hour"), H->Mission.TravelHours >= 1.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkMissionEventTest, "Slonk.Missions.Event", SLONK_TEST_FLAGS)
bool FSlonkMissionEventTest::RunTest(const FString& Parameters)
{
	FSystems S;
	const int32 Id = S.Missions->DevSpawn(EMissionKind::Anomaly, EMissionSource::Event);
	const FMission* M = S.Missions->Find(Id);
	if (!TestNotNull(TEXT("spawned"), M)) { return false; }
	TestEqual(TEXT("active at once"), (int32)M->State, (int32)EMissionState::Active);
	TestEqual(TEXT("one stage"), M->Stages.Num(), 1);
	TestEqual(TEXT("nothing to steer by but it"), S.Missions->Objective() ? S.Missions->Objective()->Id : -1, Id);
	FMissionOutcome Out; FString Reply;
	TestFalse(TEXT("no such option"), S.Missions->Act(Id, 9, Out, Reply));
	TestTrue(TEXT("the probe"), S.Missions->Act(Id, 1, Out, Reply));
	TestTrue(TEXT("over"), Out.bMissionOver);
	TestFalse(TEXT("still open"), S.Missions->Find(Id)->IsOpen());
	TestTrue(TEXT("logged"), S.Missions->Find(Id)->Log.Num() >= 3);
	TestNotEqual(TEXT("standing moved"), S.Missions->GetStanding(), 0);
	return true;
}

namespace
{
	/** A fold in time under test: the systems it lives in, and the few things every test of it does. */
	struct FFoldUnderTest
	{
		FSystems S;
		int32 Id = -1, RunOption = -1;
		FCrewShipState Clock;
		FMissionOutcome Out; FString Reply;
		FFoldUnderTest() { S.ChartedWithWorlds(); Id = S.Missions->DevSpawn(EMissionKind::TimeLoop, EMissionSource::Event); RunOption = Option(TEXT("run for clear")); }
		const FMission& M() const { return *S.Missions->Find(Id); }
		const FMissionOption& At(int32 i) const { return M().Stages[0].Options[i]; }
		int32 Option(const TCHAR* Words) const { const FMissionStage& St = M().Stages[0]; for (int32 i = 0; i < St.Options.Num(); ++i) { if (St.Options[i].Text.Contains(Words)) { return i; } } return -1; }
		bool Offered(int32 i) const { return M().Stages[0].Options.IsValidIndex(i) && M().Offers(At(i)); }
		bool Knows(const TCHAR* Mark) const { return M().Marks.Contains(FName(Mark)); }
		bool HasHours(int32 i) const { return S.Missions->HasHoursFor(M(), At(i)); }
		double Left() const { return S.Missions->PassHoursLeft(M()); }
		double Stardate() const { return S.Roster->GetStardate(); }
		bool Act(int32 i) { return S.Missions->Act(Id, i, Out, Reply); }
		/** The watch given up: the run for clear space, which brings the next pass. */
		void EndPass() { Act(RunOption); }
		/** Hours by the stars with nothing done in them. */
		void AdvanceClock(int32 Hours) { S.Roster->DevAdvanceHours(Hours, Clock); S.Missions->AdvanceSeconds(1.f, S.Ship()); }
		/** The option tried until it is carried (the checks are the crew's), on a new pass whenever the watch has not
		 *  the hours for it: false if it is not on the board, never was carried, or the mission closed another way. */
		bool Carry(int32 i, int32 Tries = 60)
		{
			for (int32 k = 0; k < Tries && M().IsOpen(); ++k)
			{
				if (!Offered(i)) { return false; }
				if (!HasHours(i)) { EndPass(); continue; }
				if (Act(i) && Out.bSuccess) { return true; }
			}
			return false;
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkMissionTimeLoopTest, "Slonk.Missions.TimeLoop", SLONK_TEST_FLAGS)
bool FSlonkMissionTimeLoopTest::RunTest(const FString& Parameters)
{
	// A loop in time: the one watch comes round until the ship is got out of it. It holds her (no orders reach her, it
	// cannot be abandoned) and does not run out. Its hours are spent by what is done in them, carried or not, and by
	// nothing else: not by the clock. The run for clear space (an order, with no check in it), the ship going to
	// warp, or the hours spent brings the next pass. What a pass learns the next starts with, and the option that
	// taught it leaves the board; what a pass makes ready is undone; what nobody aboard knows to try is not offered,
	// and what the watch has not the hours for is refused. The twelfth pass is the last, whatever was or was not done.
	FFoldUnderTest F;
	if (!TestNotNull(TEXT("spawned"), F.S.Missions->Find(F.Id))) { return false; }
	UMissionSubsystem* Ms = F.S.Missions;
	const int32 Scan = F.Option(TEXT("scan the fold")), Hail = F.Option(TEXT("Hail")), Doctor = F.Option(TEXT("doctor")), Probe = F.Option(TEXT("probe")), Hull = F.Option(TEXT("dead hull")),
		Faces = F.Option(TEXT("faces")), Brace = F.Option(TEXT("rig for a blow")), Cold = F.Option(TEXT("cold")), Break = F.Option(TEXT("Torpedo")), Ride = F.Option(TEXT("Ride")), Run = F.RunOption,
		Answer0 = F.Option(TEXT("Answer"));
	if (!TestTrue(TEXT("its options"), Scan >= 0 && Hail >= 0 && Doctor >= 0 && Probe >= 0 && Hull >= 0 && Faces >= 0 && Brace >= 0 && Cold >= 0 && Break >= 0 && Ride >= 0 && Run >= 0 && Answer0 >= 0)) { return false; }
	TestTrue(TEXT("active at once, its first pass, five hours to the fold"), F.M().State == EMissionState::Active && F.M().Pass == 0 && FMath::IsNearlyEqual(F.Left(), 5.0, 0.01));
	TestTrue(TEXT("the ship is held in it"), Ms->IsHeldInTime());
	TestTrue(TEXT("on the first pass: the scan, the hail and the run, and nothing nobody knows to try"), F.Offered(Scan) && F.Offered(Hail) && F.Offered(Run)
		&& !F.Offered(Doctor) && !F.Offered(Probe) && !F.Offered(Hull) && !F.Offered(Faces) && !F.Offered(Brace) && !F.Offered(Cold) && !F.Offered(Break) && !F.Offered(Ride) && !F.Offered(Answer0));
	TestFalse(TEXT("a way out is not to be had before it is known"), F.Act(Cold));
	TestFalse(TEXT("nor the doctor asked before anyone has lived the watch twice"), F.Act(Doctor));
	TestFalse(TEXT("it cannot be abandoned"), Ms->Abandon(F.Id, F.Reply));
	TestTrue(TEXT("open still"), F.M().IsOpen());
	// A game taken up again with the drive already engaged: the first look at the ship is not her running for it.
	{ FMissionShipState Found = F.S.Ship(); Found.bAtWarp = true; Ms->AdvanceSeconds(1.f, Found); }
	TestEqual(TEXT("the drive found engaged at the first look is no run"), F.M().Pass, 0);
	Ms->AdvanceSeconds(1.f, F.S.Ship());

	// The clock takes nothing from the watch: the board can be read at leisure.
	F.AdvanceClock(7);
	TestTrue(TEXT("seven hours by the stars with nothing done: the first pass still, and its five hours"), F.M().Pass == 0 && F.M().State == EMissionState::Active && FMath::IsNearlyEqual(F.Left(), 5.0, 0.01));
	// The run for clear space is an order: no check in it, no hour by the stars, and the next pass at once.
	double DateWas = F.Stardate();
	TestTrue(TEXT("the run"), F.Act(Run));
	TestTrue(TEXT("carried as ordered, with no check; the second pass, its five hours, and no time gone"), F.Out.bSuccess && F.Out.CheckSummary.Contains(TEXT("ordered")) && !F.Out.bMissionOver
		&& F.M().Pass == 1 && FMath::IsNearlyEqual(F.Left(), 5.0, 0.01) && FMath::IsNearlyEqual(F.Stardate(), DateWas, 1.0e-6));
	// Running for it at warp brings it round at once, and once: staying at warp does not spin it.
	FMissionShipState Warp = F.S.Ship(); Warp.bAtWarp = true;
	Ms->AdvanceSeconds(1.f, Warp);
	Ms->AdvanceSeconds(1.f, Warp);
	TestEqual(TEXT("the third pass, by running"), F.M().Pass, 2);
	Ms->AdvanceSeconds(1.f, F.S.Ship());
	// Two days of it by the stars: no order from Starfleet, and the mission open on the same pass.
	for (int32 k = 0; k < 8; ++k) { F.AdvanceClock(6); }
	TestTrue(TEXT("two days on: the same pass, still open"), F.M().Pass == 2 && F.M().State == EMissionState::Active);
	TestEqual(TEXT("no orders reach a ship held in time"), Ms->GetInbox().Num(), 0);
	TestTrue(TEXT("the doctor is offered now"), F.Offered(Doctor));

	// An attempt takes its hours, carried or not: out of the watch, and out of the stars' time.
	int32 Before = F.M().Pass;
	double LeftWas = F.Left(); DateWas = F.Stardate();
	TestTrue(TEXT("the hail made"), F.Act(Hail));
	TestTrue(TEXT("an hour of the watch gone with it, and an hour by the stars"), F.M().Pass == Before && FMath::IsNearlyEqual(F.Left(), LeftWas - 1.0, 0.01) && FMath::IsNearlyEqual(F.Stardate() - DateWas, 1.0 / 24.0, 1.0e-4));
	// Learning: kept, earned the once, and the option that taught it off the board.
	TestTrue(TEXT("the fold understood"), F.Carry(Scan) && F.Knows(TEXT("Curve")));
	const int32 ScienceOnce = F.M().ScienceEarned, LogOnce = F.M().Log.Num();
	TestFalse(TEXT("the scan has told all it can: off the board"), F.Offered(Scan));
	for (int32 k = 0; k < 5; ++k) { TestFalse(TEXT("and not to be had again"), F.Act(Scan)); }
	TestTrue(TEXT("its science earned the once, and the log none the longer"), ScienceOnce >= 150 && F.M().ScienceEarned == ScienceOnce && F.M().Log.Num() == LogOnce);
	TestTrue(TEXT("with the fold understood: the probe, the dead hull, the bracing, the cold core and the torpedoes; nothing of the stone yet"), F.Offered(Probe) && F.Offered(Hull) && F.Offered(Brace) && F.Offered(Cold) && F.Offered(Break)
		&& !F.Offered(Faces) && !F.Offered(Answer0) && !F.Offered(Ride));

	// The watch's hours: an option it has not the hours for is on the board and refused; the last of them spent
	// brings the next pass of itself.
	F.EndPass();
	Before = F.M().Pass;
	F.Act(Probe);   // three hours, carried or not
	TestTrue(TEXT("two hours left of the five"), F.M().Pass == Before && FMath::IsNearlyEqual(F.Left(), 2.0, 0.01));
	const int32 LogWas = F.M().Log.Num();
	TestTrue(TEXT("the cold core is on the board, and wants more hours than the watch has"), F.Offered(Cold) && !F.HasHours(Cold));
	TestFalse(TEXT("refused"), F.Act(Cold));
	TestTrue(TEXT("and nothing spent on it"), F.M().Pass == Before && FMath::IsNearlyEqual(F.Left(), 2.0, 0.01) && F.M().Log.Num() == LogWas);
	F.Act(Brace);    // an hour
	F.Act(Doctor);   // the last hour
	TestTrue(TEXT("the hours spent: the next pass, with its five hours, nothing made ready, and what was learned kept"), F.M().Pass == Before + 1 && FMath::IsNearlyEqual(F.Left(), 5.0, 0.01) && F.M().Readied.Num() == 0 && F.Knows(TEXT("Curve")));
	// What a pass makes ready lasts the pass.
	TestTrue(TEXT("rigged for a blow"), F.Carry(Brace) && F.M().Readied.Contains(TEXT("Braced")) && !F.Offered(Brace) && F.M().Stages[0].Text.Contains(TEXT("rigged for a blow")));
	TestFalse(TEXT("not to be done twice in a watch"), F.Act(Brace));
	F.EndPass();
	TestTrue(TEXT("undone when the watch comes round, and to do again"), F.M().Readied.Num() == 0 && F.Offered(Brace) && !F.M().Stages[0].Text.Contains(TEXT("rigged for a blow")));

	// The twelfth pass is the last: no crew is held for good, whatever it can or cannot carry.
	const int32 StandingBefore = Ms->GetStanding(), ScienceKept = F.M().ScienceEarned;
	int32 Runs = 0;
	for (; Runs < 20 && F.M().IsOpen(); ++Runs) { F.EndPass(); }
	AddInfo(FString::Printf(TEXT("let go after pass %d, with %d things known and science %d"), F.M().Pass, F.M().Marks.Num(), F.M().ScienceEarned));
	TestTrue(TEXT("let go after twelve passes: complete, by no way of the captain's, and the act that ended it says so"), F.M().State == EMissionState::Completed && F.M().Pass == 12 && F.M().Exit == FName(TEXT("Worn")) && F.Out.bMissionOver);
	TestTrue(TEXT("with no regard for it, the science it had, the core cold, and the ship free"), Ms->GetStanding() == StandingBefore && F.M().ScienceEarned == ScienceKept && Ms->IsDriveCold() && !Ms->IsHeldInTime());

	// One offered (only the console offers one) can be turned down, and begins its first pass when it is accepted.
	FSystems T;
	const int32 Refused = T.Missions->DevSpawn(EMissionKind::TimeLoop, EMissionSource::Starfleet);
	TestTrue(TEXT("an offer of one can be turned down"), T.Missions->Abandon(Refused, F.Reply) && !T.Missions->Find(Refused)->IsOpen());
	const int32 Asked = T.Missions->DevSpawn(EMissionKind::TimeLoop, EMissionSource::Starfleet);
	if (!TestTrue(TEXT("offered"), T.Missions->Find(Asked) && T.Missions->Find(Asked)->State == EMissionState::Offered)) { return false; }
	TestFalse(TEXT("an offer holds nobody"), T.Missions->IsHeldInTime());
	T.Roster->DevAdvanceHours(3, F.Clock);
	TestTrue(TEXT("accepted"), T.Missions->Accept(Asked, F.Reply));
	T.Missions->AdvanceSeconds(1.f, T.Ship());
	TestTrue(TEXT("its first pass, with its five hours, from the accepting"), T.Missions->IsHeldInTime() && T.Missions->Find(Asked)->Pass == 0 && FMath::IsNearlyEqual(T.Missions->PassHoursLeft(*T.Missions->Find(Asked)), 5.0, 0.01));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkMissionTimeLoopLockTest, "Slonk.Missions.TimeLoopLock", SLONK_TEST_FLAGS)
bool FSlonkMissionTimeLoopLockTest::RunTest(const FString& Parameters)
{
	// The lock's question. One answer of three is the stone's, another in every fold; the dead hull gave one of the
	// wrong ones and the stone's faces rule out the other, so the two together leave the right one. A wrong answer
	// is refused whoever sends it, with no check: the pass is over, every pass after is an hour the shorter (never
	// under three), and the answer is known for wrong. The right one is the best way out, and every later fold is
	// known at sight for it.
	static const TCHAR* AnswerWords[] = { TEXT("as given"), TEXT("turned about"), TEXT("silence") };
	{
		FSystems S; S.ChartedWithWorlds();
		int32 Right[3] = { 0, 0, 0 }, Sound = 0;
		const int32 Folds = 60;
		for (int32 n = 0; n < Folds; ++n)
		{
			const FMission* M = S.Missions->Find(S.Missions->DevSpawn(EMissionKind::TimeLoop, EMissionSource::Event));
			if (!M || M->Stages.Num() != 1) { continue; }
			int32 Answer = -1, Answers = 0, RightOnes = 0, Tried = -1, Carved = -1;
			const FMissionOption* First = nullptr; bool bAlike = true;
			for (const FMissionOption& O : M->Stages[0].Options)
			{
				if (O.Text.StartsWith(TEXT("Answer")))
				{
					++Answers; for (int32 k = 0; k < 3; ++k) { if (O.Text.Contains(AnswerWords[k]) && !O.bWrong) { Answer = k; ++RightOnes; } }
					// Nothing the board or the console shows of an answer tells the right one from the wrong.
					if (!First) { First = &O; }
					bAlike &= O.Skill == First->Skill && O.Party == First->Party && O.Difficulty == First->Difficulty && O.Hours == First->Hours && O.Risk == First->Risk && O.WrongBlow == First->WrongBlow
						&& O.Science == First->Science && O.bSure == First->bSure && O.NeedsMark == First->NeedsMark && O.MinPass == First->MinPass;
				}
				if (O.Text.Contains(TEXT("dead hull"))) { Tried = O.SuccessText.Contains(TEXT("as given")) ? 0 : O.SuccessText.Contains(TEXT("turned about")) ? 1 : O.SuccessText.Contains(TEXT("keep silence")) ? 2 : -1; }
				if (O.Text.Contains(TEXT("faces"))) { Carved = O.SuccessText.Contains(TEXT("repeats the gate's")) ? 0 : O.SuccessText.Contains(TEXT("turned about")) ? 1 : O.SuccessText.Contains(TEXT("keeping still")) ? 2 : -1; }
			}
			if (Answers == 3 && RightOnes == 1 && bAlike && Tried >= 0 && Carved >= 0 && Tried != Answer && Carved != Answer && Tried != Carved) { ++Sound; ++Right[Answer]; }
		}
		TestEqual(TEXT("every fold has one right answer that looks as the wrong ones do, and its two clues rule out the two wrong ones"), Sound, Folds);
		TestTrue(TEXT("and each of the three is the right one in some fold"), Right[0] > 0 && Right[1] > 0 && Right[2] > 0);
		AddInfo(FString::Printf(TEXT("of %d folds the stone took its call as given in %d, turned about in %d, silence in %d"), Folds, Right[0], Right[1], Right[2]));
	}

	FFoldUnderTest F;
	UMissionSubsystem* Ms = F.S.Missions;
	const int32 Scan = F.Option(TEXT("scan the fold")), Probe = F.Option(TEXT("probe")), Hull = F.Option(TEXT("dead hull")), Faces = F.Option(TEXT("faces"));
	int32 Right = -1, Wrong = -1, Wrong2 = -1;
	for (int32 k = 0; k < 3; ++k) { const int32 i = F.Option(AnswerWords[k]); if (i < 0) { continue; } if (!F.At(i).bWrong) { Right = i; } else if (Wrong < 0) { Wrong = i; } else { Wrong2 = i; } }
	if (!TestTrue(TEXT("its options"), Scan >= 0 && Probe >= 0 && Hull >= 0 && Faces >= 0 && Right >= 0 && Wrong >= 0 && Wrong2 >= 0)) { return false; }
	TestTrue(TEXT("the fold understood, and the stone found"), F.Carry(Scan) && F.Carry(Probe) && F.Knows(TEXT("Anchor")));
	TestTrue(TEXT("with the stone found, its answers are on the board, and its faces to be read"), F.Offered(Right) && F.Offered(Wrong) && F.Offered(Wrong2) && F.Offered(Faces));
	// A wrong answer.
	if (!F.HasHours(Wrong)) { F.EndPass(); }
	int32 PassWas = F.M().Pass;
	TestTrue(TEXT("a wrong answer sent"), F.Act(Wrong));
	TestTrue(TEXT("refused whoever sends it, with no check; the pass over, and the next an hour the shorter"), !F.Out.bSuccess && F.Out.CheckSummary.Contains(TEXT("not the answer")) && F.M().IsOpen()
		&& F.M().Pass == PassWas + 1 && FMath::IsNearlyEqual(F.M().PassHours, 4.0) && FMath::IsNearlyEqual(F.Left(), 4.0, 0.01));
	TestTrue(TEXT("and known for wrong: off the board, and in the watch's report"), !F.Offered(Wrong) && F.Offered(Wrong2) && F.Offered(Right) && F.M().Stages[0].Text.Contains(TEXT("Refused by the stone")));
	TestFalse(TEXT("not to be sent twice"), F.Act(Wrong));
	// The clues, in the watch's report from then: the two fit a four-hour watch with not an hour over.
	TestTrue(TEXT("the dead hull boarded and the stone's faces read"), F.Carry(Hull) && F.Carry(Faces));
	TestTrue(TEXT("both in the watch's report"), F.M().Stages[0].Text.Contains(TEXT("The dead hull.")) && F.M().Stages[0].Text.Contains(TEXT("The stone's faces.")));
	// The other wrong answer: a shorter watch again, and the floor of three hours.
	if (!F.HasHours(Wrong2)) { F.EndPass(); }
	PassWas = F.M().Pass;
	TestTrue(TEXT("the other wrong answer sent"), F.Act(Wrong2));
	TestTrue(TEXT("refused as the first was; three hours to a watch now, and only the right answer left on the board"), !F.Out.bSuccess && F.M().Pass == PassWas + 1 && FMath::IsNearlyEqual(F.M().PassHours, 3.0) && FMath::IsNearlyEqual(F.Left(), 3.0, 0.01)
		&& !F.Offered(Wrong) && !F.Offered(Wrong2) && F.Offered(Right));
	// The right answer.
	const int32 StandingBefore = Ms->GetStanding();
	TestTrue(TEXT("the stone answered"), F.Carry(Right));
	AddInfo(FString::Printf(TEXT("answered on pass %d: regard %+d, science %d"), F.M().Pass + 1, Ms->GetStanding() - StandingBefore, F.M().ScienceEarned));
	TestTrue(TEXT("out by the stone's own leave"), F.M().State == EMissionState::Completed && F.M().Exit == FName(TEXT("Answered")) && F.Out.bMissionOver && !Ms->IsHeldInTime() && !Ms->IsDriveCold());
	TestEqual(TEXT("the best regard of the ways out, less three a pass"), Ms->GetStanding() - StandingBefore, FMath::Max(10, 50 - 3 * F.M().Pass));
	TestEqual(TEXT("and the science of everything found on the way"), F.M().ScienceEarned, 150 + 120 + 80 + 100 + 250);
	TestTrue(TEXT("remembered"), Ms->Remembers(TEXT("Lock.Answered")) && !Ms->Remembers(TEXT("Lock.Broken")));
	// Starfleet's orders reach her again.
	for (int32 k = 0; k < 12 && Ms->GetInbox().Num() == 0; ++k) { F.AdvanceClock(6); }
	TestTrue(TEXT("orders reach her again"), Ms->GetInbox().Num() > 0);
	// Every later fold is known at sight.
	const FMission* Next = Ms->Find(Ms->DevSpawn(EMissionKind::TimeLoop, EMissionSource::Event));
	if (!TestNotNull(TEXT("another fold"), Next)) { return false; }
	bool bAnswersOffered = false, bScanOffered = false;
	for (const FMissionOption& O : Next->Stages[0].Options) { if (O.Text.StartsWith(TEXT("Answer"))) { bAnswersOffered |= Next->Offers(O); } if (O.Text.Contains(TEXT("scan the fold"))) { bScanOffered |= Next->Offers(O); } }
	TestTrue(TEXT("known at sight: the fold and its stone from the first pass, the answers on the board"), Next->Marks.Contains(TEXT("Curve")) && Next->Marks.Contains(TEXT("Anchor")) && bAnswersOffered && !bScanOffered
		&& Next->Stages[0].Text.Contains(TEXT("another lock on the old road")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkMissionTimeLoopExitsTest, "Slonk.Missions.TimeLoopExits", SLONK_TEST_FLAGS)
bool FSlonkMissionTimeLoopExitsTest::RunTest(const FString& Parameters)
{
	// The other three ways out, and what follows each. Cold: dead metal goes free, and the core is twelve hours in
	// the relighting. Broken: to be had with nothing known but the fold, the least regard, no science for it, and
	// every later stone the harder to answer. Thrown: carried through the closing, and the stars five to eleven days
	// on. (The drive let go while the core is cold, and the blows to the ship, are the ship's: seen in the game.)
	{
		FFoldUnderTest F;
		UMissionSubsystem* Ms = F.S.Missions;
		const int32 Scan = F.Option(TEXT("scan the fold")), Cold = F.Option(TEXT("cold"));
		TestTrue(TEXT("the fold understood"), F.Carry(Scan));
		const int32 StandingBefore = Ms->GetStanding();
		TestTrue(TEXT("the core shut down cold"), F.Carry(Cold));
		AddInfo(FString::Printf(TEXT("cold: out on pass %d, regard %+d, science %d"), F.M().Pass + 1, Ms->GetStanding() - StandingBefore, F.M().ScienceEarned));
		TestTrue(TEXT("out, and dark"), F.M().State == EMissionState::Completed && F.M().Exit == FName(TEXT("Cold")) && !Ms->IsHeldInTime() && Ms->IsDriveCold() && FMath::IsNearlyEqual(Ms->DriveColdHoursLeft(), 12.0, 0.01));
		TestTrue(TEXT("not on the first pass: the scan's two hours and the core's four are more than a watch"), F.M().Pass >= 1);
		TestEqual(TEXT("its regard, less three a pass"), Ms->GetStanding() - StandingBefore, FMath::Max(10, 35 - 3 * F.M().Pass));
		TestTrue(TEXT("nothing for a later fold to remember"), Ms->GetLegacy().Num() == 0);
		F.AdvanceClock(11);
		TestTrue(TEXT("cold still, eleven hours on"), Ms->IsDriveCold());
		F.AdvanceClock(2);
		TestFalse(TEXT("lit again after twelve"), Ms->IsDriveCold());
	}
	{
		FFoldUnderTest F;
		UMissionSubsystem* Ms = F.S.Missions;
		const int32 Scan = F.Option(TEXT("scan the fold")), Break = F.Option(TEXT("Torpedo"));
		TestTrue(TEXT("the fold understood, and nothing more"), F.Carry(Scan) && !F.Knows(TEXT("Anchor")));
		const int32 StandingBefore = Ms->GetStanding();
		TestTrue(TEXT("the hard point broken, unseen"), F.Carry(Break));
		AddInfo(FString::Printf(TEXT("broken: out on pass %d, regard %+d, science %d"), F.M().Pass + 1, Ms->GetStanding() - StandingBefore, F.M().ScienceEarned));
		TestTrue(TEXT("out"), F.M().State == EMissionState::Completed && F.M().Exit == FName(TEXT("Broken")) && !Ms->IsHeldInTime() && !Ms->IsDriveCold());
		TestEqual(TEXT("the least regard of the ways out, less three a pass"), Ms->GetStanding() - StandingBefore, FMath::Max(10, 20 - 3 * F.M().Pass));
		TestEqual(TEXT("no science for the breaking"), F.M().ScienceEarned, 150);
		TestTrue(TEXT("remembered"), Ms->Remembers(TEXT("Lock.Broken")) && !Ms->Remembers(TEXT("Lock.Answered")));
		// Every later stone is wary: harder to answer, and not known at sight.
		const FMission* Next = Ms->Find(Ms->DevSpawn(EMissionKind::TimeLoop, EMissionSource::Event));
		if (!TestNotNull(TEXT("another fold"), Next)) { return false; }
		float Hardest = 0.f; for (const FMissionOption& O : Next->Stages[0].Options) { if (O.Text.StartsWith(TEXT("Answer"))) { Hardest = FMath::Max(Hardest, O.Difficulty); } }
		TestTrue(TEXT("the next stone the harder to answer, and to be found out from the start"), FMath::IsNearlyEqual(Hardest, 95.f) && Next->Marks.Contains(TEXT("Wary")) && !Next->Marks.Contains(TEXT("Curve")));
	}
	{
		FFoldUnderTest F;
		UMissionSubsystem* Ms = F.S.Missions;
		const int32 Scan = F.Option(TEXT("scan the fold")), Doctor = F.Option(TEXT("doctor")), Ride = F.Option(TEXT("Ride"));
		TestTrue(TEXT("the fold understood"), F.Carry(Scan));
		TestFalse(TEXT("nobody thinks of riding it before the echoes are understood"), F.Offered(Ride));
		if (F.M().Pass == 0) { F.EndPass(); }
		TestTrue(TEXT("the echoes understood, and the ride on the board"), F.Carry(Doctor) && F.Offered(Ride));
		const int32 StandingBefore = Ms->GetStanding();
		double DateBefore = F.Stardate(); int32 Tries = 0, FailedPasses = 0;
		for (; Tries < 40 && F.M().IsOpen(); ++Tries)
		{
			if (!F.HasHours(Ride)) { F.EndPass(); }
			if (!F.M().IsOpen()) { break; }
			const int32 Was = F.M().Pass; DateBefore = F.Stardate();
			if (!TestTrue(TEXT("the ride tried"), F.Act(Ride))) { break; }
			if (!F.Out.bSuccess) { FailedPasses += F.M().Pass == Was + 1 ? 1 : 0; }
		}
		const double Days = F.Stardate() - DateBefore - 1.0 / 24.0;
		AddInfo(FString::Printf(TEXT("thrown: out on pass %d after %d tries, %.2f days on, regard %+d, science %d"), F.M().Pass + 1, Tries, Days, Ms->GetStanding() - StandingBefore, F.M().ScienceEarned));
		TestTrue(TEXT("out, each failed ride having been another pass"), F.M().State == EMissionState::Completed && F.M().Exit == FName(TEXT("Thrown")) && FailedPasses == Tries - 1 && !Ms->IsHeldInTime());
		TestTrue(TEXT("and the stars five to eleven whole days on, beyond the hour the ride took"), Days > 4.99 && Days < 11.01 && FMath::IsNearlyEqual(Days, (double)FMath::RoundToInt(Days), 1.0e-3));
		TestTrue(TEXT("closed where she came out, so the next fold keeps its ten days from there"), FMath::IsNearlyEqual(F.M().ClosedStardate, F.Stardate(), 1.0e-6));
		TestEqual(TEXT("its regard, less three a pass"), Ms->GetStanding() - StandingBefore, FMath::Max(10, 30 - 3 * F.M().Pass));
		TestTrue(TEXT("remembered"), Ms->Remembers(TEXT("Lock.Ridden")));
	}
	return true;
}

namespace
{
	/** Which reading of a leviathan a finding strikes out (0 plate, 1 quiet, 2 lee, 3 hands), by its words. */
	int32 LevStruckOut(const FString& Clue)
	{
		static const TCHAR* Words[4][3] = {
			{ TEXT("echo of her plating"), TEXT("sixty thousand tons of plate"), TEXT("scrap plate") },
			{ TEXT("drive's field was run up"), TEXT("not her engines"), TEXT("ran her drive up hard") },
			{ TEXT("star flared across every band"), TEXT("open glare of this star"), TEXT("lee of her shields") },
			{ TEXT("Its hide is clean"), TEXT("dust lane"), TEXT("two hands in suits") } };
		for (int32 w = 0; w < 4; ++w) { for (int32 s = 0; s < 3; ++s) { if (Clue.Contains(Words[w][s])) { return w; } } }
		return -1;
	}
	/** A leviathan alongside under test: the systems it lives in, and the few things every test of it does. */
	struct FLeviathanUnderTest
	{
		enum { Plate = 0, Quiet, Lee, Hands };
		FSystems S;
		int32 Id = -1;
		FCrewShipState Clock;
		FMissionOutcome Out; FString Reply;
		/** What the ship's earlier missions left, then one alongside that wants this (-1: whatever comes). The want is
		 *  the mission system's own draw, whatever the crew's seed. */
		explicit FLeviathanUnderTest(int32 Want = -1, const TArray<FName>& Remembered = {}, int32 Seed = 7) : S(Seed)
		{
			S.ChartedWithWorlds();
			for (const FName& N : Remembered) { S.Missions->DevRemember(N); }
			S.Missions->AdvanceSeconds(1.f, S.Ship());   // (the first look at the ship is behind us)
			Next(Want);
		}
		/** Another: as an event, or (for one that wants a given thing) offers turned down until one does. */
		bool Next(int32 Want = -1)
		{
			if (Want < 0) { Id = S.Missions->DevSpawn(EMissionKind::Leviathan, EMissionSource::Event); return S.Missions->Find(Id) != nullptr; }
			for (int32 n = 0; n < 64; ++n)
			{
				Id = S.Missions->DevSpawn(EMissionKind::Leviathan, EMissionSource::Starfleet);
				if (!S.Missions->Find(Id)) { return false; }
				if (Wanted() == Want) { return S.Missions->Accept(Id, Reply); }
				S.Missions->Abandon(Id, Reply);
			}
			return false;
		}
		const FMission& M() const { return *S.Missions->Find(Id); }
		const FMissionOption& At(int32 i) const { return M().Stages[0].Options[i]; }
		int32 Option(const TCHAR* Words) const { const FMissionStage& St = M().Stages[0]; for (int32 i = 0; i < St.Options.Num(); ++i) { if (St.Options[i].Text.Contains(Words)) { return i; } } return -1; }
		/** The option that is the k-th gift, and which gift it wants. */
		int32 Gift(int32 k) const
		{
			static const TCHAR* Marks[] = { TEXT("Not.Plate"), TEXT("Not.Quiet"), TEXT("Not.Lee"), TEXT("Not.Hands") };
			const FMissionStage& St = M().Stages[0];
			for (int32 i = 0; i < St.Options.Num(); ++i) { if (St.Options[i].NotIfMark == FName(Marks[k])) { return i; } }
			return -1;
		}
		int32 Wanted() const { for (int32 k = 0; k < 4; ++k) { const int32 i = Gift(k); if (i >= 0 && !At(i).bWrong) { return k; } } return -1; }
		/** A gift it does not want, of at most this many hours. */
		int32 Unwanted(float MaxHours = 2.f) const { for (int32 k = 0; k < 4; ++k) { const int32 i = Gift(k); if (i >= 0 && At(i).bWrong && At(i).Hours <= MaxHours) { return i; } } return -1; }
		bool Offered(int32 i) const { return M().Stages[0].Options.IsValidIndex(i) && M().Offers(At(i)); }
		bool Knows(const TCHAR* Mark) const { return M().Marks.Contains(FName(Mark)); }
		bool HasHours(int32 i) const { return S.Missions->HasHoursFor(M(), At(i)); }
		double Left() const { return S.Missions->PassHoursLeft(M()); }
		double Stardate() const { return S.Roster->GetStardate(); }
		bool Act(int32 i) { return S.Missions->Act(Id, i, Out, Reply); }
		void AdvanceClock(int32 Hours) { S.Roster->DevAdvanceHours(Hours, Clock); S.Missions->AdvanceSeconds(1.f, S.Ship()); }
		/** The option tried until it is carried, while it is on the board and the hours last. */
		bool Carry(int32 i) { while (M().State == EMissionState::Active && Offered(i) && HasHours(i)) { if (Act(i) && Out.bSuccess) { return true; } } return false; }
	};
	/** The checks are the crew's: a thing that must be carried inside the hours is tried under one crew after another
	 *  until one carries it (the body says so by returning true). */
	bool LevUnderSomeCrew(TFunctionRef<bool(int32)> Body) { for (int32 Seed = 7; Seed < 19; ++Seed) { if (Body(Seed)) { return true; } } return false; }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkMissionLeviathanTest, "Slonk.Missions.Leviathan", SLONK_TEST_FLAGS)
bool FSlonkMissionLeviathanTest::RunTest(const FString& Parameters)
{
	// A leviathan alongside: so many hours of work before it is against the hull, spent by what is done under it,
	// carried or not, and by nothing else: not by the clock, and it does not run out. It cannot be abandoned from the
	// board (warp leaves it). What the hours left will not cover is refused. At no hours nothing is forced: it is
	// alongside still, and standing fast (an order, no check, no hours) is always there to end it.
	FLeviathanUnderTest L;
	UMissionSubsystem* Ms = L.S.Missions;
	if (!TestNotNull(TEXT("spawned"), Ms->Find(L.Id))) { return false; }
	const int32 Listen = L.Option(TEXT("Listen")), Plot = L.Option(TEXT("Plot its course")), Boat = L.Option(TEXT("Send a boat")), Beats = L.Option(TEXT("five beats")), Stand = L.Option(TEXT("Stand fast"));
	const int32 Cold = L.Gift(FLeviathanUnderTest::Quiet);
	if (!TestTrue(TEXT("its options"), Listen >= 0 && Plot >= 0 && Boat >= 0 && Beats >= 0 && Stand >= 0 && Cold >= 0 && L.Gift(0) >= 0 && L.Gift(2) >= 0 && L.Gift(3) >= 0 && L.Wanted() >= 0)) { return false; }
	TestTrue(TEXT("alongside at once, with seven hours' work before it is against the hull; the ship not held in time"), L.M().State == EMissionState::Active && FMath::IsNearlyEqual(L.Left(), 7.0, 0.01) && Ms->IsCompanyAlongside() && !Ms->IsHeldInTime());
	TestTrue(TEXT("as it comes alongside the helm's rote is let go, the once"), Ms->TakeHelmStop() == EHelmStop::Rote && Ms->TakeHelmStop() == EHelmStop::None);
	TestTrue(TEXT("the board says, before any of it is chosen, what each other way of parting costs"), L.M().Stages[0].Text.Contains(TEXT("a strake of her skin or the core put out cold")) && L.M().Stages[0].Text.Contains(TEXT("The first shot brings it on and is held against her"))
		&& L.M().Stages[0].Text.Contains(TEXT("going down into a world's air")) && L.M().Stages[0].Text.Contains(TEXT("It will follow, with less patience, and the leaving is held against her")));
	TestTrue(TEXT("on the board: three things to find out, four gifts and standing fast; not the road's beats, for a ship the road does not know"),
		L.Offered(Listen) && L.Offered(Plot) && L.Offered(Boat) && !L.Offered(Beats) && L.Offered(Stand) && L.Offered(L.Gift(0)) && L.Offered(L.Gift(1)) && L.Offered(L.Gift(2)) && L.Offered(L.Gift(3)));
	{
		// The findings are surer checks than any gift: finding out must not be the harder thing to carry.
		float Easiest = 1000.f; for (int32 k = 0; k < 4; ++k) { Easiest = FMath::Min(Easiest, L.At(L.Gift(k)).Difficulty); }
		TestTrue(TEXT("each of the three findings is a surer check than any gift"), L.At(Listen).Difficulty < Easiest && L.At(Plot).Difficulty < Easiest && L.At(Boat).Difficulty < Easiest);
	}
	TestTrue(TEXT("its station: ten kilometres off at seven hours, one at none, nearer with every hour, and inside the torpedoes' fifteen even with the road's hours given back"),
		FMath::IsNearlyEqual(ALeviathan::StationCm(7.0), 1.01e6, 1.0) && FMath::IsNearlyEqual(ALeviathan::StationCm(0.0), 1.0e5, 1.0) && ALeviathan::StationCm(6.0) < ALeviathan::StationCm(7.0)
		&& ALeviathan::StationCm(9.0) < 1.4e6 && FMath::IsNearlyEqual(ALeviathan::StationCm(-2.0), ALeviathan::StationCm(0.0), 1.0));
	TestFalse(TEXT("it cannot be abandoned from the board"), Ms->Abandon(L.Id, L.Reply));
	TestTrue(TEXT("and the refusal says what would leave it"), L.Reply.Contains(TEXT("warp")) && L.M().IsOpen());

	// The clock takes nothing from it: the board can be read at leisure, and it does not run out.
	for (int32 k = 0; k < 5; ++k) { L.AdvanceClock(6); }
	TestTrue(TEXT("thirty hours by the stars with nothing done: alongside still, and its seven hours"), L.M().State == EMissionState::Active && FMath::IsNearlyEqual(L.Left(), 7.0, 0.01));
	// An act takes its hours, carried or not: of the work left, and of the stars' time.
	double DateWas = L.Stardate();
	TestTrue(TEXT("listened to"), L.Act(Listen));
	TestTrue(TEXT("an hour of the seven gone with it, and an hour by the stars"), FMath::IsNearlyEqual(L.Left(), 6.0, 0.01) && FMath::IsNearlyEqual(L.Stardate() - DateWas, 1.0 / 24.0, 1.0e-4));
	TestTrue(TEXT("and the board says how near that brings it"), L.M().Stages[0].Text.Contains(TEXT("9 kilometres off the beam")) && L.M().Stages[0].Text.Contains(TEXT("6 hours' work")));
	if (TestTrue(TEXT("the listening carried (a check well inside this crew's worst)"), L.Out.bSuccess))
	{
		const int32 ScienceOnce = L.M().ScienceEarned;
		TestTrue(TEXT("what was found out is kept, off the board, and on it as a thing known"), L.Knows(TEXT("Call")) && !L.Offered(Listen) && L.M().Stages[0].Text.Contains(TEXT("Its call. ")));
		TestFalse(TEXT("and not to be had twice"), L.Act(Listen));
		TestTrue(TEXT("its science earned the once"), ScienceOnce == 60 && L.M().ScienceEarned == ScienceOnce && L.Reply.Contains(TEXT("on the board")));
	}
	TestTrue(TEXT("its course plotted, a boat sent: two hours each"), L.Act(Plot) && L.Act(Boat) && FMath::IsNearlyEqual(L.Left(), 2.0, 0.01));
	// What the hours left will not cover is on the board, and refused with nothing spent.
	const int32 LogWas = L.M().Log.Num();
	TestTrue(TEXT("the cold core is on the board, and wants more hours than are left"), L.Offered(Cold) && !L.HasHours(Cold));
	TestFalse(TEXT("refused"), L.Act(Cold));
	TestTrue(TEXT("with nothing spent, and the refusal says why"), FMath::IsNearlyEqual(L.Left(), 2.0, 0.01) && L.M().Log.Num() == LogWas && L.Reply.Contains(TEXT("against the hull")) && !Ms->IsDriveCold());
	// The last of the hours, on a thing it does not want.
	const int32 Wrong = L.Unwanted();
	if (!TestTrue(TEXT("a gift it does not want, of two hours or one"), Wrong >= 0)) { return false; }
	TestTrue(TEXT("given"), L.Act(Wrong));
	TestTrue(TEXT("done as ordered and not wanted; no hours left, and it is alongside still"), !L.Out.bSuccess && L.Out.CheckSummary.Contains(TEXT("not what it wanted")) && !L.Out.bMissionOver && L.Left() < 0.01 && L.M().State == EMissionState::Active);
	// At no hours nothing is forced.
	for (int32 k = 0; k < 4; ++k) { L.AdvanceClock(6); }
	TestTrue(TEXT("a day on: alongside still, the board saying there is no time left for work"), L.M().State == EMissionState::Active && Ms->IsCompanyAlongside() && L.M().Stages[0].Text.Contains(TEXT("no time left for work")));
	bool bAnyWork = false;
	for (int32 i = 0; i < L.M().Stages[0].Options.Num(); ++i) { if (i != Stand && L.Offered(i)) { bAnyWork |= L.HasHours(i) || L.Act(i); } }
	TestFalse(TEXT("nothing that takes hours is to be had"), bAnyWork);
	TestTrue(TEXT("standing fast is: no hours, no check"), L.Offered(Stand) && L.HasHours(Stand) && L.At(Stand).bSure && L.At(Stand).Hours <= 0.f);
	const int32 StandingBefore = Ms->GetStanding(), ScienceWas = L.M().ScienceEarned, DoneBefore = Ms->GetCompleted();
	DateWas = L.Stardate();
	TestTrue(TEXT("stood fast"), L.Act(Stand));
	TestTrue(TEXT("carried as ordered, and over: it took what it came for"), L.Out.bSuccess && L.Out.CheckSummary.Contains(TEXT("ordered")) && L.Out.bMissionOver && L.M().State == EMissionState::Completed && L.M().Exit == FName(TEXT("Taken")) && !Ms->IsCompanyAlongside());
	TestTrue(TEXT("small regard, the science of seeing what it did, and no time gone"), Ms->GetStanding() - StandingBefore == 10 && L.M().ScienceEarned == ScienceWas + 150 && Ms->GetCompleted() == DoneBefore + 1 && FMath::IsNearlyEqual(L.Stardate(), DateWas, 1.0e-6));
	TestTrue(TEXT("and nothing for its kind to remember"), !Ms->Remembers(TEXT("Leviathan.Given")) && !Ms->Remembers(TEXT("Leviathan.Blooded")) && !Ms->Remembers(TEXT("Leviathan.Astern")));

	// An hour's work refused for want of the hour says so in the singular, and that it is against the hull now. (No
	// check decides any of this: a shot, a plot, a gift it does not want and a listening are seven hours however they go.)
	{
		FLeviathanUnderTest P(FLeviathanUnderTest::Plate);
		const int32 Plate = P.Gift(FLeviathanUnderTest::Plate);
		P.S.Missions->LeviathanOutcome(P.Id, ELeviathanOutcome::Struck);
		P.Act(P.Option(TEXT("Plot its course"))); P.Act(P.Gift(FLeviathanUnderTest::Lee)); P.Act(P.Option(TEXT("Listen")));
		TestTrue(TEXT("no hours left, and the wanted plate still on the board"), P.Left() < 0.01 && P.M().State == EMissionState::Active && P.Offered(Plate) && !P.HasHours(Plate));
		TestFalse(TEXT("the hour's gift refused"), P.Act(Plate));
		TestTrue(TEXT("in the singular, and against the hull now"), P.Reply.Contains(TEXT("it wants an hour's work")) && P.Reply.Contains(TEXT("against the hull now")));
		TestFalse(TEXT("nor is it to be abandoned"), P.S.Missions->Abandon(P.Id, P.Reply));
		TestTrue(TEXT("and the refusal names a world's air as well as warp"), P.Reply.Contains(TEXT("warp")) && P.Reply.Contains(TEXT("world's air")));
	}

	// One offered (only the console offers one) can be turned down, and is alongside from the accepting.
	FSystems T;
	const int32 Refused = T.Missions->DevSpawn(EMissionKind::Leviathan, EMissionSource::Starfleet);
	TestTrue(TEXT("an offer of one can be turned down"), T.Missions->Abandon(Refused, L.Reply) && !T.Missions->Find(Refused)->IsOpen());
	const int32 Asked = T.Missions->DevSpawn(EMissionKind::Leviathan, EMissionSource::Starfleet);
	if (!TestTrue(TEXT("offered"), T.Missions->Find(Asked) && T.Missions->Find(Asked)->State == EMissionState::Offered)) { return false; }
	TestFalse(TEXT("an offer is not alongside"), T.Missions->IsCompanyAlongside());
	TestTrue(TEXT("accepted"), T.Missions->Accept(Asked, L.Reply));
	TestTrue(TEXT("alongside, with its seven hours, from the accepting"), T.Missions->IsCompanyAlongside() && FMath::IsNearlyEqual(T.Missions->PassHoursLeft(*T.Missions->Find(Asked)), 7.0, 0.01));
	TestTrue(TEXT("and the helm's rote is let go, the once"), T.Missions->TakeHelmStop() == EHelmStop::Rote && T.Missions->TakeHelmStop() == EHelmStop::None);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkMissionLeviathanWantTest, "Slonk.Missions.LeviathanWant", SLONK_TEST_FLAGS)
bool FSlonkMissionLeviathanWantTest::RunTest(const FString& Parameters)
{
	// What it wants. One gift of four is wanted, another each time; nothing the board shows of a gift tells which. The
	// three findings each strike out one want it has not, a different one each, so the three together leave the one
	// it has. A thing given that it does not want is done as ordered, with no check: its hours and one more, off the
	// board, and held against the ship when the right one is found. The right one is the best way to part from it,
	// and the next of its kind is the better known for it.
	{
		FSystems S; S.ChartedWithWorlds();
		int32 Right[4] = { 0, 0, 0, 0 }, Sound = 0;
		TArray<FMissionOption> Shown;
		FString BoardShown, BriefShown;
		bool bAlike = true;
		const int32 Meetings = 96;
		for (int32 n = 0; n < Meetings; ++n)
		{
			const int32 Id = S.Missions->DevSpawn(EMissionKind::Leviathan, EMissionSource::Starfleet);
			const FMission* M = S.Missions->Find(Id);
			if (!M || M->Stages.Num() != 1) { continue; }
			static const TCHAR* Marks[] = { TEXT("Not.Plate"), TEXT("Not.Quiet"), TEXT("Not.Lee"), TEXT("Not.Hands") };
			static const TCHAR* Sources[] = { TEXT("Listen"), TEXT("Plot its course"), TEXT("Send a boat") };
			int32 Want = -1, RightOnes = 0, Gifts = 0, Struck[3] = { -1, -1, -1 };
			// The board's text and the brief, which are read before anything is done, are word for word the first meeting's.
			if (n == 0) { BoardShown = M->Stages[0].Text; BriefShown = M->Brief; } else { bAlike &= M->Stages[0].Text == BoardShown && M->Brief == BriefShown; }
			for (const FMissionOption& O : M->Stages[0].Options)
			{
				for (int32 k = 0; k < 4; ++k)
				{
					if (O.NotIfMark != FName(Marks[k])) { continue; }
					++Gifts; if (!O.bWrong) { Want = k; ++RightOnes; }
					// Everything the board or the console shows of the gift is as it was at the first meeting.
					if (n == 0) { Shown.Add(O); }
					else if (Shown.IsValidIndex(k))
					{
						const FMissionOption& F = Shown[k];
						bAlike &= O.Text == F.Text && O.Skill == F.Skill && O.Party == F.Party && O.Difficulty == F.Difficulty && O.Hours == F.Hours && O.Risk == F.Risk && O.WrongBlow == F.WrongBlow
							&& O.Science == F.Science && O.bSure == F.bSure && O.NeedsMark == F.NeedsMark && O.NeedsMark2 == F.NeedsMark2 && O.MinPass == F.MinPass && O.NeedsReady == F.NeedsReady;
					}
				}
				for (int32 s = 0; s < 3; ++s) { if (O.Text.Contains(Sources[s])) { Struck[s] = LevStruckOut(O.SuccessText); } }
			}
			const bool bThree = Struck[0] >= 0 && Struck[1] >= 0 && Struck[2] >= 0 && Struck[0] != Struck[1] && Struck[0] != Struck[2] && Struck[1] != Struck[2];
			if (Gifts == 4 && RightOnes == 1 && bThree && Struck[0] != Want && Struck[1] != Want && Struck[2] != Want) { ++Sound; ++Right[Want]; }
			FString Ignored; S.Missions->Abandon(Id, Ignored);
		}
		TestEqual(TEXT("every meeting has one wanted gift of four, and its three findings strike out the other three"), Sound, Meetings);
		TestTrue(TEXT("nothing shown of a gift, nor a word of the board or the brief, varies from one meeting to the next"), bAlike && Shown.Num() == 4 && !BoardShown.IsEmpty() && !BriefShown.IsEmpty());
		TestTrue(TEXT("and each of the four is the wanted one at some meeting"), Right[0] > 0 && Right[1] > 0 && Right[2] > 0 && Right[3] > 0);
		AddInfo(FString::Printf(TEXT("of %d leviathans %d wanted plate, %d quiet, %d lee, %d hands"), Meetings, Right[0], Right[1], Right[2], Right[3]));
	}

	// A thing given that it does not want, then the thing it does: plate, the hour's gift, so the hours cover both.
	const bool bGiven = LevUnderSomeCrew([this](int32 Seed)
	{
		FLeviathanUnderTest L(FLeviathanUnderTest::Plate, {}, Seed);
		UMissionSubsystem* Ms = L.S.Missions;
		const int32 Right = L.Gift(FLeviathanUnderTest::Plate), Wrong = L.Gift(FLeviathanUnderTest::Lee);
		if (Right < 0 || Wrong < 0 || L.Wanted() != FLeviathanUnderTest::Plate) { return false; }
		// (Every assertion below is of things no check decides, until the gift itself.)
		const double DateWas = L.Stardate();
		TestTrue(TEXT("the lee given, to one that wants plate"), L.Act(Wrong));
		TestTrue(TEXT("done as ordered, with no check, and not wanted; alongside still"), !L.Out.bSuccess && L.Out.CheckSummary.Contains(TEXT("not what it wanted")) && L.Out.Text.Contains(TEXT("moves out into the glare")) && !L.Out.bMissionOver && L.M().State == EMissionState::Active);
		TestTrue(TEXT("its two hours and one more: of the work left, and by the stars"), FMath::IsNearlyEqual(L.Left(), 4.0, 0.01) && FMath::IsNearlyEqual(L.Stardate() - DateWas, 3.0 / 24.0, 1.0e-4));
		TestTrue(TEXT("known for unwanted: off the board, and on it as a thing given"), L.Knows(TEXT("Not.Lee")) && !L.Offered(Wrong) && L.Offered(Right) && L.M().Stages[0].Text.Contains(TEXT("Given, and not wanted: lee.")) && !L.M().Stages[0].Text.Contains(TEXT("The helmsman: lee.")));
		TestFalse(TEXT("not to be given twice"), L.Act(Wrong));
		TestTrue(TEXT("and the refusal says it was given"), L.Reply.Contains(TEXT("not wanted")));
		const int32 StandingBefore = Ms->GetStanding();
		if (!L.Carry(Right)) { return false; }   // this crew could not carry it inside the hours: another
		AddInfo(FString::Printf(TEXT("plate given under crew %d: regard %+d, science %d"), Seed, Ms->GetStanding() - StandingBefore, L.M().ScienceEarned));
		TestTrue(TEXT("given what it wanted: over, and gone down its road"), L.Out.bMissionOver && L.M().State == EMissionState::Completed && L.M().Exit == FName(TEXT("Given")) && !Ms->IsCompanyAlongside() && L.Out.Text.Contains(TEXT("as a hand takes a coin")));
		TestEqual(TEXT("its regard, less twelve for the thing misread"), Ms->GetStanding() - StandingBefore, 33);
		TestEqual(TEXT("and its science"), L.M().ScienceEarned, 200);
		TestTrue(TEXT("its kind know the ship for it"), Ms->Remembers(TEXT("Leviathan.Given")) && !Ms->Remembers(TEXT("Leviathan.Blooded")) && !Ms->Remembers(TEXT("Leviathan.Astern")));
		// The next of its kind: its call read as it comes up, with no science for that; all else to find.
		if (!TestTrue(TEXT("another"), L.Next())) { return true; }
		const int32 Listen = L.Option(TEXT("Listen")), Plot = L.Option(TEXT("Plot its course"));
		TestTrue(TEXT("the next one's call is on file: known at sight, not to be listened for, and no science for it"), L.Knows(TEXT("Call")) && !L.Offered(Listen) && L.Offered(Plot) && L.M().ScienceEarned == 0 && FMath::IsNearlyEqual(L.Left(), 7.0, 0.01)
			&& L.M().Stages[0].Text.Contains(TEXT("on file")) && L.M().Stages[0].Text.Contains(TEXT("Its call. ")));
		return true;
	});
	TestTrue(TEXT("some crew carried the gift inside the hours"), bGiven);

	// Found out in full: the three findings in seven hours leave two for the gift, which is enough for any but quiet.
	const bool bFound = LevUnderSomeCrew([this](int32 Seed)
	{
		FLeviathanUnderTest L(FLeviathanUnderTest::Hands, {}, Seed);
		UMissionSubsystem* Ms = L.S.Missions;
		const int32 Listen = L.Option(TEXT("Listen")), Plot = L.Option(TEXT("Plot its course")), Boat = L.Option(TEXT("Send a boat"));
		if (!(L.Act(Listen) && L.Out.bSuccess && L.Act(Plot) && L.Out.bSuccess && L.Act(Boat) && L.Out.bSuccess)) { return false; }   // one failed: another crew
		const FString Board = L.M().Stages[0].Text;
		TestTrue(TEXT("three findings, five hours; two left"), L.Knows(TEXT("Call")) && L.Knows(TEXT("Track")) && L.Knows(TEXT("Boat")) && FMath::IsNearlyEqual(L.Left(), 2.0, 0.01) && L.M().ScienceEarned == 240);
		TestTrue(TEXT("each on the board, and none of them against hands"), Board.Contains(TEXT("Its call. ")) && Board.Contains(TEXT("Its track. ")) && Board.Contains(TEXT("The boat. "))
			&& !Board.Contains(TEXT("Its hide is clean")) && !Board.Contains(TEXT("dust lane")) && !Board.Contains(TEXT("two hands in suits")));
		// What is found out is found the once: off the board, refused in so many words, and its science not earned twice.
		TestTrue(TEXT("the findings are off the board"), !L.Offered(Listen) && !L.Offered(Plot) && !L.Offered(Boat));
		TestFalse(TEXT("and not to be had twice"), L.Act(Listen));
		TestTrue(TEXT("the refusal says it is known, and nothing is earned or spent by it"), L.Reply.Contains(TEXT("on the board")) && L.M().ScienceEarned == 240 && FMath::IsNearlyEqual(L.Left(), 2.0, 0.01));
		TestTrue(TEXT("the hours left cover the wanted gift, and would not have covered the cold core"), L.HasHours(L.Gift(FLeviathanUnderTest::Hands)) && !L.HasHours(L.Gift(FLeviathanUnderTest::Quiet)));
		const int32 StandingBefore = Ms->GetStanding(); const double DateWas = L.Stardate();
		if (!L.Act(L.Gift(FLeviathanUnderTest::Hands)) || !L.Out.bSuccess) { return false; }
		TestTrue(TEXT("tended: the best regard, all the science, and a watch on its hide besides the two hours"), Ms->GetStanding() - StandingBefore == 45 && L.M().ScienceEarned == 440 && L.M().Exit == FName(TEXT("Given"))
			&& FMath::IsNearlyEqual(L.Stardate() - DateWas, 8.0 / 24.0, 1.0e-4) && FMath::IsNearlyEqual(L.M().ClosedStardate, L.Stardate(), 1.0e-6));
		return true;
	});
	TestTrue(TEXT("some crew found it out in full and tended it"), bFound);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkMissionLeviathanExitsTest, "Slonk.Missions.LeviathanExits", SLONK_TEST_FLAGS)
bool FSlonkMissionLeviathanExitsTest::RunTest(const FString& Parameters)
{
	// The other ways of parting from it, each gift's own price, and what earlier meetings leave. (Its body, the blows
	// to the ship, her lockers and her hull are the world's: seen in the game.)
	{
		// Her guns: the first shot brings it on, the once; turned, it leaves no regard, its pieces for Science, and
		// its kind burned (which unsays what one of them was given: this ship's kind had been given it).
		FLeviathanUnderTest L(-1, { TEXT("Leviathan.Given") });
		UMissionSubsystem* Ms = L.S.Missions;
		TestTrue(TEXT("a ship its kind know: seven hours, and the guns' price on the board before a shot"), Ms->Remembers(TEXT("Leviathan.Given")) && FMath::IsNearlyEqual(L.Left(), 7.0, 0.01) && L.M().Stages[0].Text.Contains(TEXT("The first shot brings it on and is held against her")));
		Ms->LeviathanOutcome(L.Id, ELeviathanOutcome::Struck);
		TestTrue(TEXT("fired on: an hour nearer, alongside still, and on the board; the first shot no longer promised"), L.Knows(TEXT("Fired")) && FMath::IsNearlyEqual(L.Left(), 6.0, 0.01) && L.M().State == EMissionState::Active && L.M().Stages[0].Text.Contains(TEXT("It has been fired on"))
			&& !L.M().Stages[0].Text.Contains(TEXT("The first shot brings it on")));
		Ms->LeviathanOutcome(L.Id, ELeviathanOutcome::Struck);
		TestTrue(TEXT("the first shot counts the once"), FMath::IsNearlyEqual(L.Left(), 6.0, 0.01));
		const int32 StandingBefore = Ms->GetStanding();
		Ms->LeviathanOutcome(L.Id, ELeviathanOutcome::Driven);
		TestTrue(TEXT("driven off: over, with no regard, and the pieces of its case for Science"), L.M().State == EMissionState::Completed && L.M().Exit == FName(TEXT("Driven")) && Ms->GetStanding() == StandingBefore && L.M().ScienceEarned == 120 && !Ms->IsCompanyAlongside());
		TestTrue(TEXT("its kind remember, and what one of them was given is unsaid"), Ms->Remembers(TEXT("Leviathan.Blooded")) && !Ms->Remembers(TEXT("Leviathan.Given")));
		Ms->LeviathanOutcome(L.Id, ELeviathanOutcome::Driven);
		TestTrue(TEXT("and it is driven off the once"), L.M().ScienceEarned == 120 && Ms->GetStanding() == StandingBefore);
		// The next of its kind comes with every plate shut, and fast.
		if (!TestTrue(TEXT("another"), L.Next())) { return false; }
		TestTrue(TEXT("the next comes on fast: five hours, the board says why, and its call is on no file"), L.Knows(TEXT("Shut")) && FMath::IsNearlyEqual(L.Left(), 5.0, 0.01) && L.M().Stages[0].Text.Contains(TEXT("Every plate on it is shut")) && !L.Knows(TEXT("Call")));
		// Stood fast for, that is not unsaid; given what it wants, it is (below).
		TestTrue(TEXT("stood fast for"), L.Act(L.Option(TEXT("Stand fast"))) && Ms->Remembers(TEXT("Leviathan.Blooded")));
	}
	{
		// Left astern at warp: nothing settled, what was learned kept, and the same creature back with less patience.
		// The third leaving is the last.
		FLeviathanUnderTest L;
		UMissionSubsystem* Ms = L.S.Missions;
		const int32 Listen = L.Option(TEXT("Listen"));
		L.Act(Listen);
		const bool bHeard = L.Knows(TEXT("Call"));
		// (Two things no check decides, to be carried across the leaving: a shot fired, and a gift it did not want.)
		Ms->LeviathanOutcome(L.Id, ELeviathanOutcome::Struck);
		const int32 Unwanted = L.Unwanted();
		const FName NotWanted = Unwanted >= 0 ? L.At(Unwanted).NotIfMark : FName();
		TestTrue(TEXT("fired on, and given a thing it does not want, before it is left"), Unwanted >= 0 && L.Act(Unwanted) && L.Knows(TEXT("Fired")) && L.M().Marks.Contains(NotWanted));
		const int32 Secret = L.M().Secret, Want = L.Wanted(), ScienceWas = L.M().ScienceEarned, StandingBefore = Ms->GetStanding(), DoneBefore = Ms->GetCompleted(), FailedBefore = Ms->GetFailed();
		const FString Site = L.M().Site;
		FMissionShipState Warp = L.S.Ship(); Warp.bAtWarp = true;
		Ms->AdvanceSeconds(1.f, Warp);
		TestTrue(TEXT("left astern: closed as the captain's leaving, not a mission completed or failed, with no regard either way"), L.M().State == EMissionState::Abandoned && L.M().Exit == FName(TEXT("Slipped")) && !Ms->IsCompanyAlongside()
			&& Ms->GetStanding() == StandingBefore && Ms->GetCompleted() == DoneBefore && Ms->GetFailed() == FailedBefore && L.M().ScienceEarned == ScienceWas);
		TestTrue(TEXT("and it follows"), Ms->Remembers(TEXT("Leviathan.Astern")));
		// (An offer of one, which only the console makes, is a stranger: the one that follows is still to come.)
		{
			const int32 Offer = Ms->DevSpawn(EMissionKind::Leviathan, EMissionSource::Starfleet);
			TestTrue(TEXT("an offer made while one follows is a stranger, and does not spend the follower's mark"), Ms->Find(Offer) && Ms->Find(Offer)->State == EMissionState::Offered && Ms->Find(Offer)->Pass == 0 && Ms->Remembers(TEXT("Leviathan.Astern")));
			Ms->Abandon(Offer, L.Reply);
		}
		Ms->AdvanceSeconds(1.f, L.S.Ship());
		const int32 First = L.Id;
		if (!TestTrue(TEXT("it comes up again"), L.Next() && L.Id != First)) { return false; }
		TestTrue(TEXT("the same one: its want, its name, and what was learned of it; the mark of its following spent"), L.M().Secret == Secret && L.Wanted() == Want && L.M().Site == Site && L.M().Pass == 1 && L.Knows(TEXT("Call")) == bHeard && !Ms->Remembers(TEXT("Leviathan.Astern")));
		TestTrue(TEXT("with two hours fewer, the board saying so, and what was found out not to be found again"), FMath::IsNearlyEqual(L.Left(), 5.0, 0.01) && L.M().Stages[0].Text.Contains(TEXT("It is the same one")) && (!bHeard || !L.Offered(L.Option(TEXT("Listen")))) && L.M().ScienceEarned == 0);
		TestTrue(TEXT("the shot is held against her still, and the gift it did not want is off the board still"), L.Knows(TEXT("Fired")) && L.M().Stages[0].Text.Contains(TEXT("It has been fired on")) && L.M().Marks.Contains(NotWanted)
			&& !L.Offered(Unwanted) && L.M().Stages[0].Text.Contains(TEXT("Given, and not wanted")));
		Ms->LeviathanOutcome(L.Id, ELeviathanOutcome::Struck);
		TestTrue(TEXT("and a shot at the second meeting is not a first shot again: no hour for it"), FMath::IsNearlyEqual(L.Left(), 5.0, 0.01));
		Ms->AdvanceSeconds(1.f, Warp); Ms->AdvanceSeconds(1.f, L.S.Ship());
		if (!TestTrue(TEXT("left again, and back again"), L.Next())) { return false; }
		TestTrue(TEXT("the third meeting: three hours, and the board says it will not follow again"), L.M().Pass == 2 && FMath::IsNearlyEqual(L.Left(), 3.0, 0.01) && L.M().Secret == Secret && L.M().Stages[0].Text.Contains(TEXT("will not a third time")));
		Ms->AdvanceSeconds(1.f, Warp); Ms->AdvanceSeconds(1.f, L.S.Ship());
		TestTrue(TEXT("left a third time, it turns back to its road: nothing follows"), L.M().State == EMissionState::Abandoned && !Ms->Remembers(TEXT("Leviathan.Astern")) && !Ms->IsCompanyAlongside());
		if (!TestTrue(TEXT("another"), L.Next())) { return false; }
		TestTrue(TEXT("the next is a stranger, with its seven hours"), L.M().Pass == 0 && FMath::IsNearlyEqual(L.Left(), 7.0, 0.01) && L.M().Site != Site);
		// Going down into a world's air leaves one as warp does.
		FMissionShipState Air = L.S.Ship(); Air.bClearSpace = false;
		Ms->AdvanceSeconds(1.f, Air);
		TestTrue(TEXT("down into air: left astern"), L.M().State == EMissionState::Abandoned && L.M().Exit == FName(TEXT("Slipped")) && Ms->Remembers(TEXT("Leviathan.Astern")));
	}
	{
		// A game taken up again with the drive engaged: the first look at the ship is not her leaving it.
		FSystems S; S.ChartedWithWorlds();
		const int32 Id = S.Missions->DevSpawn(EMissionKind::Leviathan, EMissionSource::Event);
		FMissionShipState Found = S.Ship(); Found.bAtWarp = true;
		S.Missions->AdvanceSeconds(1.f, Found);
		TestTrue(TEXT("the drive found engaged at the first look leaves nothing astern"), S.Missions->Find(Id) && S.Missions->Find(Id)->State == EMissionState::Active);
	}
	{
		// The hours never fall under three (the dearest gift's), and the board promises less patience only where
		// there is less: one of a burned kind, left astern twice, has five hours, then three, then three.
		FLeviathanUnderTest L(-1, { TEXT("Leviathan.Blooded") });
		UMissionSubsystem* Ms = L.S.Missions;
		FMissionShipState Warp = L.S.Ship(); Warp.bAtWarp = true;
		TestTrue(TEXT("one of a burned kind: five hours, and the board promising less patience if it is left"), FMath::IsNearlyEqual(L.Left(), 5.0, 0.01) && L.M().Stages[0].Text.Contains(TEXT("It will follow, with less patience")));
		Ms->AdvanceSeconds(1.f, Warp); Ms->AdvanceSeconds(1.f, L.S.Ship());
		if (!TestTrue(TEXT("back"), L.Next())) { return false; }
		TestTrue(TEXT("left once: three hours, and no less patience promised for a second leaving"), L.M().Pass == 1 && FMath::IsNearlyEqual(L.Left(), 3.0, 0.01) && L.M().Stages[0].Text.Contains(TEXT("It will follow, and the leaving"))
			&& !L.M().Stages[0].Text.Contains(TEXT("with less patience")));
		Ms->AdvanceSeconds(1.f, Warp); Ms->AdvanceSeconds(1.f, L.S.Ship());
		if (!TestTrue(TEXT("back again"), L.Next())) { return false; }
		TestTrue(TEXT("left twice: three hours still"), L.M().Pass == 2 && FMath::IsNearlyEqual(L.Left(), 3.0, 0.01));
		FLeviathanUnderTest W(-1, { TEXT("Lock.Broken"), TEXT("Leviathan.Blooded") });
		TestTrue(TEXT("a lock broken and one of its kind burned: four hours"), W.Knows(TEXT("Wary")) && W.Knows(TEXT("Shut")) && FMath::IsNearlyEqual(W.Left(), 4.0, 0.01));
	}
	{
		// A shot fired is held against the ship as a thing misread is: twelve off the regard of the right gift.
		const bool bShot = LevUnderSomeCrew([this](int32 Seed)
		{
			FLeviathanUnderTest L(FLeviathanUnderTest::Plate, {}, Seed);
			UMissionSubsystem* Ms = L.S.Missions;
			Ms->LeviathanOutcome(L.Id, ELeviathanOutcome::Struck);
			const int32 StandingBefore = Ms->GetStanding();
			if (L.Wanted() != FLeviathanUnderTest::Plate || !L.Carry(L.Gift(FLeviathanUnderTest::Plate))) { return false; }
			TestEqual(TEXT("fired on, then given what it wants: twelve off its regard"), Ms->GetStanding() - StandingBefore, 33);
			return true;
		});
		// And the regard never falls under five: a shot, two things it did not want, a leaving, a third thing it did
		// not want (the core, cold for nothing), and then the plate it wanted all along.
		const bool bFloor = LevUnderSomeCrew([this](int32 Seed)
		{
			FLeviathanUnderTest L(FLeviathanUnderTest::Plate, {}, Seed);
			UMissionSubsystem* Ms = L.S.Missions;
			if (L.Wanted() != FLeviathanUnderTest::Plate) { return false; }
			Ms->LeviathanOutcome(L.Id, ELeviathanOutcome::Struck);
			L.Act(L.Gift(FLeviathanUnderTest::Lee)); L.Act(L.Gift(FLeviathanUnderTest::Hands));
			TestTrue(TEXT("a shot and two wrong gifts: no hours left, alongside still"), L.Left() < 0.01 && L.M().State == EMissionState::Active);
			FMissionShipState Warp = L.S.Ship(); Warp.bAtWarp = true;
			Ms->AdvanceSeconds(1.f, Warp); Ms->AdvanceSeconds(1.f, L.S.Ship());
			if (!L.Next() || L.M().Pass != 1) { return false; }
			TestTrue(TEXT("back, with five hours and the two wrong gifts off the board still"), FMath::IsNearlyEqual(L.Left(), 5.0, 0.01) && !L.Offered(L.Gift(FLeviathanUnderTest::Lee)) && !L.Offered(L.Gift(FLeviathanUnderTest::Hands)));
			L.Act(L.Gift(FLeviathanUnderTest::Quiet));
			TestTrue(TEXT("the core cold for nothing: an hour left, and warp no way out"), FMath::IsNearlyEqual(L.Left(), 1.0, 0.01) && Ms->IsDriveCold() && L.M().State == EMissionState::Active);
			TestFalse(TEXT("not to be abandoned"), Ms->Abandon(L.Id, L.Reply));
			TestTrue(TEXT("and the refusal says the core is cold"), L.Reply.Contains(TEXT("the core is cold")) && L.Reply.Contains(TEXT("warp")));
			const int32 StandingBefore = Ms->GetStanding();
			if (!L.Carry(L.Gift(FLeviathanUnderTest::Plate))) { return false; }
			TestEqual(TEXT("given what it wanted at last: the least regard a giving can have"), Ms->GetStanding() - StandingBefore, 5);
			return true;
		});
		TestTrue(TEXT("some crew carried the plate after a shot, and some crew after everything"), bShot && bFloor);
	}
	{
		// One followed, then given what it wants: six off the regard for the leaving.
		const bool bFollowed = LevUnderSomeCrew([this](int32 Seed)
		{
			FLeviathanUnderTest L(FLeviathanUnderTest::Plate, {}, Seed);
			UMissionSubsystem* Ms = L.S.Missions;
			FMissionShipState Warp = L.S.Ship(); Warp.bAtWarp = true;
			Ms->AdvanceSeconds(1.f, Warp); Ms->AdvanceSeconds(1.f, L.S.Ship());
			if (!L.Next() || L.M().Pass != 1 || L.Wanted() != FLeviathanUnderTest::Plate) { return false; }
			const int32 StandingBefore = Ms->GetStanding();
			if (!L.Carry(L.Gift(FLeviathanUnderTest::Plate))) { return false; }
			TestEqual(TEXT("given what it wants at the second meeting: six off its regard for the leaving"), Ms->GetStanding() - StandingBefore, 39);
			return true;
		});
		TestTrue(TEXT("some crew carried the gift at the second meeting"), bFollowed);
	}
	{
		// Quiet, to one that does not want it: the core is cold all the same, twelve hours from the hour it went; its
		// three hours and one more; and a cold ship does not leave it at warp.
		FLeviathanUnderTest L(FLeviathanUnderTest::Lee);
		UMissionSubsystem* Ms = L.S.Missions;
		const int32 Cold = L.Gift(FLeviathanUnderTest::Quiet);
		if (!TestTrue(TEXT("one that wants lee"), Cold >= 0 && L.Wanted() == FLeviathanUnderTest::Lee)) { return false; }
		TestTrue(TEXT("the core shut down cold for one that does not want quiet"), L.Act(Cold) && !L.Out.bSuccess && L.M().State == EMissionState::Active);
		TestTrue(TEXT("cold all the same, twelve hours; three hours left of the seven"), Ms->IsDriveCold() && FMath::IsNearlyEqual(Ms->DriveColdHoursLeft(), 12.0, 0.01) && FMath::IsNearlyEqual(L.Left(), 3.0, 0.01));
		FMissionShipState Warp = L.S.Ship(); Warp.bAtWarp = true;
		Ms->AdvanceSeconds(1.f, Warp); Ms->AdvanceSeconds(1.f, L.S.Ship());
		TestTrue(TEXT("a cold ship does not leave it at warp"), L.M().State == EMissionState::Active && Ms->IsCompanyAlongside());
	}
	{
		// Each wanted gift's own price: the cold core; a day and a night in the ship's lee.
		const bool bQuiet = LevUnderSomeCrew([this](int32 Seed)
		{
			FLeviathanUnderTest L(FLeviathanUnderTest::Quiet, {}, Seed);
			UMissionSubsystem* Ms = L.S.Missions;
			if (L.Wanted() != FLeviathanUnderTest::Quiet || !L.Carry(L.Gift(FLeviathanUnderTest::Quiet))) { return false; }
			TestTrue(TEXT("quiet given to one that wants it: gone, and the core twelve hours cold"), L.M().Exit == FName(TEXT("Given")) && Ms->IsDriveCold() && FMath::IsNearlyEqual(Ms->DriveColdHoursLeft(), 12.0, 0.01));
			return true;
		});
		const bool bLee = LevUnderSomeCrew([this](int32 Seed)
		{
			FLeviathanUnderTest L(FLeviathanUnderTest::Lee, {}, Seed);
			UMissionSubsystem* Ms = L.S.Missions;
			const int32 Lee = L.Gift(FLeviathanUnderTest::Lee);
			if (L.Wanted() != FLeviathanUnderTest::Lee) { return false; }
			const double DateWas = L.Stardate();
			if (!L.Act(Lee) || !L.Out.bSuccess) { return false; }
			TestTrue(TEXT("lee given to one that wants it: a day and a night on, closed where that left her, and the core lit"), L.M().Exit == FName(TEXT("Given")) && FMath::IsNearlyEqual(L.Stardate() - DateWas, 1.0, 1.0e-4)
				&& FMath::IsNearlyEqual(L.M().ClosedStardate, L.Stardate(), 1.0e-6) && !Ms->IsDriveCold());
			return true;
		});
		TestTrue(TEXT("some crew carried the cold core, and some crew the lee"), bQuiet && bLee);
	}
	{
		// Stood fast for, one that wants quiet takes it: the core is out.
		FLeviathanUnderTest L(FLeviathanUnderTest::Quiet);
		UMissionSubsystem* Ms = L.S.Missions;
		TestTrue(TEXT("stood fast for one that wants quiet: it leans on her until the core is out"), L.Act(L.Option(TEXT("Stand fast"))) && L.M().Exit == FName(TEXT("Taken")) && Ms->IsDriveCold() && L.Out.Text.Contains(TEXT("nacelles")));
	}
	{
		// What the old road left. A lock answered: the creature may know the beats, and gives her room for them, the
		// once. A lock broken: it comes on the faster; unless its kind have had better of the ship since.
		FLeviathanUnderTest L(-1, { TEXT("Lock.Answered") });
		const int32 Beats = L.Option(TEXT("five beats"));
		TestTrue(TEXT("a ship the road knows: the beats on the board, and the board saying why"), L.Knows(TEXT("Road")) && L.Offered(Beats) && L.M().Stages[0].Text.Contains(TEXT("It may know the beats")));
		TestTrue(TEXT("shown: an order, an hour, and three given back"), L.Act(Beats) && L.Out.bSuccess && L.Out.CheckSummary.Contains(TEXT("ordered")) && FMath::IsNearlyEqual(L.Left(), 9.0, 0.01) && L.Knows(TEXT("Hailed")));
		TestTrue(TEXT("the once"), !L.Offered(Beats) && !L.Act(Beats) && L.M().Stages[0].Text.Contains(TEXT("fell back for them, the once")));
		FLeviathanUnderTest B(-1, { TEXT("Lock.Broken") });
		TestTrue(TEXT("a ship that broke a lock: six hours, and the board saying why"), B.Knows(TEXT("Wary")) && FMath::IsNearlyEqual(B.Left(), 6.0, 0.01) && B.M().Stages[0].Text.Contains(TEXT("word of the broken lock")));
		FLeviathanUnderTest G(-1, { TEXT("Lock.Broken"), TEXT("Leviathan.Given") });
		TestTrue(TEXT("unless its kind have had better of her since: seven hours, and its call on file"), !G.Knows(TEXT("Wary")) && FMath::IsNearlyEqual(G.Left(), 7.0, 0.01) && G.Knows(TEXT("Call")));
	}
	{
		// One burned, then one given what it wants: the burning is unsaid.
		const bool bMended = LevUnderSomeCrew([this](int32 Seed)
		{
			FLeviathanUnderTest L(FLeviathanUnderTest::Plate, { TEXT("Leviathan.Blooded") }, Seed);
			UMissionSubsystem* Ms = L.S.Missions;
			if (L.Wanted() != FLeviathanUnderTest::Plate || !L.Knows(TEXT("Shut")) || !L.Carry(L.Gift(FLeviathanUnderTest::Plate))) { return false; }
			TestTrue(TEXT("given what it wants after one of its kind was burned: that is unsaid"), Ms->Remembers(TEXT("Leviathan.Given")) && !Ms->Remembers(TEXT("Leviathan.Blooded")));
			return true;
		});
		TestTrue(TEXT("some crew carried the gift to a wary one"), bMended);
	}
	return true;
}

namespace
{
	/** What happens in space to a ship over so many days, hour by hour: every event as it comes, with any fold in time
	 *  worn out at once (the run for clear space, twelve times) and any leviathan stood fast for, or (the first, when
	 *  asked) left astern at warp. */
	struct FLevSpaceRun
	{
		FSystems S;
		FCrewShipState Clock;
		TArray<EMissionKind> Kinds;
		struct FMet { int32 Id; int32 Secret; int32 Pass; double Came; };
		TArray<FMet> Leviathans;
		double LeftAt = -1.0;
		TArray<double> Glasses, Boats, Courts;
		/** (With nothing else about, worlds under glass come too: each is left at warp in the hour it is met. And in open space
		 *  the ship's own boats, each hour met as she stands; and the court, with the case rested on the first deed it called.) */
		FLevSpaceRun(bool bClearSpace, bool bLeaveTheFirst, int32 Days, bool bDeepSpace = false, FName Remembered = NAME_None)
		{
			if (!Remembered.IsNone()) { S.Missions->DevRemember(Remembered); }
			S.ChartedWithWorlds();
			int32 Seen = 0;
			FMissionOutcome Out; FString Reply;
			for (int32 h = 0; h < Days * 24; ++h)
			{
				S.Roster->DevAdvanceHours(1, Clock);
				FMissionShipState Ship = S.Ship(); Ship.bClearSpace = bClearSpace; Ship.bDeepSpace = bDeepSpace;
				S.Missions->AdvanceSeconds(1.f, Ship);
				TArray<int32> Folds, Alongside, Back, Before; bool bGlass = false;
				for (; Seen < S.Missions->GetMissions().Num(); ++Seen)
				{
					const FMission& M = S.Missions->GetMissions()[Seen];
					if (M.Source != EMissionSource::Event) { continue; }
					Kinds.Add(M.Kind);
					if (M.Kind == EMissionKind::TimeLoop) { Folds.Add(M.Id); }
					if (M.Kind == EMissionKind::Leviathan) { Alongside.Add(M.Id); Leviathans.Add({ M.Id, M.Secret, M.Pass, S.Roster->GetStardate() }); }
					if (M.Kind == EMissionKind::GlassWorld) { bGlass = true; Glasses.Add(S.Roster->GetStardate()); }
					if (M.Kind == EMissionKind::LostBoat) { Back.Add(M.Id); Boats.Add(S.Roster->GetStardate()); }
					if (M.Kind == EMissionKind::Assize) { Before.Add(M.Id); Courts.Add(S.Roster->GetStardate()); }
				}
				if (bGlass)
				{
					FMissionShipState Warp = Ship; Warp.bAtWarp = true;
					S.Missions->AdvanceSeconds(1.f, Warp); S.Missions->AdvanceSeconds(1.f, Ship);
				}
				for (int32 Id : Back)
				{
					const FMissionStage& St = S.Missions->Find(Id)->Stages[0];
					for (int32 i = 0; i < St.Options.Num(); ++i) { if (St.Options[i].Does == FName(TEXT("Hour"))) { S.Missions->Act(Id, i, Out, Reply); break; } }
				}
				for (int32 Id : Before)
				{
					for (const TCHAR* Does : { TEXT("Rests"), TEXT("Deed0") })
					{
						const FMissionStage& St = S.Missions->Find(Id)->Stages[0];
						for (int32 i = 0; i < St.Options.Num(); ++i) { if (St.Options[i].Does == FName(Does)) { S.Missions->Act(Id, i, Out, Reply); break; } }
					}
				}
				for (int32 Id : Folds)
				{
					for (int32 k = 0; k < 14 && S.Missions->Find(Id)->IsOpen(); ++k)
					{
						const FMissionStage& St = S.Missions->Find(Id)->Stages[0];
						for (int32 i = 0; i < St.Options.Num(); ++i) { if (St.Options[i].Text.Contains(TEXT("run for clear"))) { S.Missions->Act(Id, i, Out, Reply); break; } }
					}
				}
				for (int32 Id : Alongside)
				{
					if (bLeaveTheFirst && LeftAt < 0.0)
					{
						FMissionShipState Warp = Ship; Warp.bAtWarp = true;
						S.Missions->AdvanceSeconds(1.f, Warp); S.Missions->AdvanceSeconds(1.f, Ship);
						LeftAt = S.Roster->GetStardate();
						continue;
					}
					const FMissionStage& St = S.Missions->Find(Id)->Stages[0];
					for (int32 i = 0; i < St.Options.Num(); ++i) { if (St.Options[i].Text.Contains(TEXT("Stand fast"))) { S.Missions->Act(Id, i, Out, Reply); break; } }
				}
			}
		}
		int32 FirstLeviathan() const { return Kinds.IndexOfByKey(EMissionKind::Leviathan); }
		/** The first event of those that only open space has. */
		int32 FirstOdd() const { return Kinds.IndexOfByPredicate([](EMissionKind K) { return K == EMissionKind::Leviathan || K == EMissionKind::LostBoat || K == EMissionKind::GlassWorld || K == EMissionKind::Assize; }); }
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkMissionLeviathanRollTest, "Slonk.Missions.LeviathanRoll", SLONK_TEST_FLAGS)
bool FSlonkMissionLeviathanRollTest::RunTest(const FString& Parameters)
{
	// When one comes. Out of open space none ever does; in open space the same events fall, the same, up to the first
	// leviathan, which takes the place of one of them. (That the events without one are the events there were before
	// there were any is read from RollEvent, where the fold's and the leviathan's draw is a stream of its own: two
	// runs of this code cannot show it.) Strangers keep ten days apart. One left astern is the same creature back, the next of its kind to
	// come, two days on or a little more (what else is on the board must be done with first).
	const int32 Days = 120;
	FLevSpaceRun Shut(false, false, Days), Open(true, false, Days), Left(true, true, Days);
	const int32 First = Open.FirstLeviathan();
	AddInfo(FString::Printf(TEXT("%d days: %d events out of open space; %d in it, %d of them leviathans, the first the %dth event"), Days, Shut.Kinds.Num(), Open.Kinds.Num(), Open.Leviathans.Num(), First + 1));
	TestTrue(TEXT("out of open space no leviathan comes"), Shut.Kinds.Num() > 20 && !Shut.Kinds.Contains(EMissionKind::Leviathan));
	if (!TestTrue(TEXT("in open space one comes inside the days"), First >= 0 && Shut.Kinds.IsValidIndex(First))) { return false; }
	// (Or up to the first of the ship's own boats, or of the court, which open space has to itself as well.)
	TestTrue(TEXT("there are events before the first that open space has to itself"), Open.FirstOdd() > 0);
	bool bSameBefore = true; for (int32 i = 0; i < Open.FirstOdd(); ++i) { bSameBefore &= Open.Kinds[i] == Shut.Kinds[i]; }
	TestTrue(TEXT("and every event before it is the event that fell without it"), bSameBefore);
	bool bApart = true; for (int32 i = 1; i < Open.Leviathans.Num(); ++i) { bApart &= Open.Leviathans[i].Came - Open.Leviathans[i - 1].Came >= 10.0 && Open.Leviathans[i].Pass == 0; }
	TestTrue(TEXT("more than one stranger comes in the days, and they keep ten days apart"), Open.Leviathans.Num() >= 2 && bApart);
	// Left astern: the first is the same one the open run met; the next of its kind is that one again.
	if (!TestTrue(TEXT("the one left astern, and another after it"), Left.Leviathans.Num() >= 2 && Left.LeftAt > 0.0 && Open.Leviathans.Num() >= 1)) { return false; }
	const FLevSpaceRun::FMet& Was = Left.Leviathans[0]; const FLevSpaceRun::FMet& Back = Left.Leviathans[1];
	AddInfo(FString::Printf(TEXT("left astern at %.2f; back at %.2f, %.2f days on"), Left.LeftAt, Back.Came, Back.Came - Left.LeftAt));
	TestTrue(TEXT("the same first meeting as the run that stood fast"), Was.Secret == Open.Leviathans[0].Secret && FMath::IsNearlyEqual(Was.Came, Open.Leviathans[0].Came, 1.0e-6) && Was.Pass == 0);
	TestTrue(TEXT("the next of its kind is the same creature, following"), Back.Secret == Was.Secret && Back.Pass == 1);
	TestTrue(TEXT("two days on, or a little more"), Back.Came - Left.LeftAt >= 2.0 - 1.0e-6 && Back.Came - Left.LeftAt <= 4.5);
	TestTrue(TEXT("and it is not left following for ever: its mark is spent"), !Left.S.Missions->Remembers(TEXT("Leviathan.Astern")));
	return true;
}

namespace
{
	/** The things that can be sent into a century, in the order of the plans below. */
	const EGlassSend GlassSends[] = { EGlassSend::Sums, EGlassSend::Law, EGlassSend::Name, EGlassSend::Quiet, EGlassSend::Tell };
	const TCHAR* GlassTemperName(int32 T) { static const TCHAR* N[] = { TEXT("makers"), TEXT("keepers"), TEXT("rivals"), TEXT("waiters") }; return N[T]; }
	FGlassState GlassFrom(int32 L, int32 C, int32 A = 2, bool bTold = false) { FGlassState S; S.Learning = L; S.Concord = C; S.Awe = A; S.bTold = bTold; return S; }
	/** The fewest centuries in which a world of this temper can be brought to open the shell, every sending heard (0: not
	 *  in as many as Most). */
	int32 GlassShortest(EGlassTemper T, const FGlassState& From, int32 Most)
	{
		TArray<FGlassState> Edge = { From };
		for (int32 Hour = 1; Hour <= Most; ++Hour)
		{
			TArray<FGlassState> Next;
			for (const FGlassState& S : Edge)
			{
				for (EGlassSend Send : GlassSends)
				{
					FGlassState N = S;
					const EGlassTurn Turn = SlonkGlass::Century(T, N, Send, true);
					if (Turn == EGlassTurn::Opened) { return Hour; }
					if (Turn == EGlassTurn::On || Turn == EGlassTurn::War) { N.Centuries = 0; N.Wars = 0; Next.AddUnique(N); }
				}
			}
			Edge = MoveTemp(Next);
		}
		return 0;
	}
	/** How likely a captain who knows the temper, and plays it as well as it can be played, is to see the shell opened:
	 *  each sending that needs a check heard with this chance; the lamp fed the once. */
	double GlassOdds(EGlassTemper T, const FGlassState& S, int32 Hours, bool bFed, double Heard, TMap<int32, double>& Known)
	{
		if (Hours <= 0) { return 0.0; }
		const int32 Key = S.Learning + 6 * (S.Concord + 5 * (S.Awe + 4 * ((S.bTold ? 1 : 0) + 2 * ((int32)S.Last + 7 * ((bFed ? 1 : 0) + 2 * Hours)))));
		if (const double* K = Known.Find(Key)) { return *K; }
		double Best = 0.0;
		for (EGlassSend Send : { EGlassSend::Sums, EGlassSend::Law, EGlassSend::Name, EGlassSend::Quiet, EGlassSend::Tell, EGlassSend::Lamp })
		{
			if ((Send == EGlassSend::Lamp && bFed) || (Send == EGlassSend::Tell && S.bTold)) { continue; }
			const double P = Send == EGlassSend::Quiet || Send == EGlassSend::Tell ? 1.0 : Heard;
			double V = 0.0;
			for (int32 k = 0; k < 2; ++k)
			{
				const double Share = k == 0 ? P : 1.0 - P;
				if (Share <= 0.0) { continue; }
				FGlassState N = S; const EGlassTurn Turn = SlonkGlass::Century(T, N, Send, k == 0);
				const bool bGave = Send == EGlassSend::Lamp && k == 0;
				V += Share * (Turn == EGlassTurn::Opened ? 1.0 : Turn == EGlassTurn::On || Turn == EGlassTurn::War ? GlassOdds(T, N, Hours - 1 + (bGave ? 3 : 0), bFed || bGave, Heard, Known) : 0.0);
			}
			Best = FMath::Max(Best, V);
		}
		return Known.Add(Key, Best);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkMissionGlassRulesTest, "Slonk.Missions.GlassRules", SLONK_TEST_FLAGS)
bool FSlonkMissionGlassRulesTest::RunTest(const FString& Parameters)
{
	// The centuries' rules by themselves, against what a model of them written apart from this one gave: every sort of
	// people can be brought to open the shell inside the lamp's hours, in as few as four centuries and as many as seven;
	// a captain who knows what they are is likely to manage it with checks that carry nine times in ten; and no one
	// order of sendings serves for more than ten of the sixteen, so what they are must be found out.
	static const int32 Fewest[4][4] = { { 6, 5, 6, 5 }, { 6, 5, 5, 4 }, { 6, 7, 6, 4 }, { 7, 6, 6, 5 } };   // by temper, then (1,2) (1,3) (2,2) (2,3)
	double Worst = 1.0;
	for (int32 t = 0; t < 4; ++t)
	{
		for (int32 s = 0; s < 4; ++s)
		{
			const FGlassState From = GlassFrom(1 + s / 2, 2 + s % 2);
			TestEqual(*FString::Printf(TEXT("%s from (%d, %d): the fewest centuries"), GlassTemperName(t), From.Learning, From.Concord), GlassShortest((EGlassTemper)t, From, 8), Fewest[t][s]);
			TMap<int32, double> Known;
			Worst = FMath::Min(Worst, GlassOdds((EGlassTemper)t, From, 8, false, 0.9, Known));
		}
	}
	AddInfo(FString::Printf(TEXT("known for what they are: opened %.2f of the time at the worst"), Worst));
	TestTrue(TEXT("known for what they are, they are likely to be got out"), Worst > 0.75 && Worst < 0.85);
	// Every order of eight sendings, against all sixteen (worked outward from the first sending, so it is quick).
	int32 Best = 0;
	{
		struct FWalk
		{
			int32 Best = 0;
			void Go(const TArray<TPair<int32, FGlassState>>& Worlds, int32 Opened, int32 Left)
			{
				Best = FMath::Max(Best, Opened);
				if (Left == 0 || Opened + Worlds.Num() <= Best) { return; }
				for (EGlassSend Send : GlassSends)
				{
					TArray<TPair<int32, FGlassState>> Next; int32 N = Opened;
					for (const TPair<int32, FGlassState>& W : Worlds)
					{
						FGlassState S = W.Value; const EGlassTurn Turn = SlonkGlass::Century((EGlassTemper)W.Key, S, Send, true);
						if (Turn == EGlassTurn::Opened) { ++N; } else if (Turn == EGlassTurn::On || Turn == EGlassTurn::War) { Next.Emplace(W.Key, S); }
					}
					Go(Next, N, Left - 1);
				}
			}
		} Walk;
		TArray<TPair<int32, FGlassState>> All;
		for (int32 t = 0; t < 4; ++t) { for (int32 s = 0; s < 4; ++s) { All.Emplace(t, GlassFrom(1 + s / 2, 2 + s % 2)); } }
		Walk.Go(All, 0, 8); Best = Walk.Best;
	}
	TestEqual(TEXT("the best one order of sendings opens this many of the sixteen"), Best, 10);
	// The secret gives every temper with every start, evenly.
	TSet<int32> Seen; for (int32 k = 0; k < 16; ++k) { const FGlassState S = SlonkGlass::Start(k); Seen.Add((int32)SlonkGlass::Temper(k) + 4 * (S.Learning + 8 * S.Concord)); TestEqual(TEXT("a sign to them at first"), S.Awe, 2); }
	TestEqual(TEXT("sixteen worlds"), Seen.Num(), 16);
	// An end that is not an opening: burned with engines and more, a war that costs them the engines, one house out over
	// the rest; and a sending that went in ragged is a century with nothing in it, and no copy of itself after.
	FGlassState S = GlassFrom(4, 1, 1); TestTrue(TEXT("makers with wireless, armed, left alone: burned"), SlonkGlass::Century(EGlassTemper::Makers, S, EGlassSend::Quiet, true) == EGlassTurn::Burned);
	S = GlassFrom(2, 1); TestTrue(TEXT("with engines: a war, and the plough again"), SlonkGlass::Century(EGlassTemper::Makers, S, EGlassSend::Quiet, true) == EGlassTurn::War && S.Learning == 1 && S.Concord == 1 && S.Wars == 1);
	S = GlassFrom(4, 1, 1); TestTrue(TEXT("told in armed camps: one house gets out over the rest"), SlonkGlass::Century(EGlassTemper::Keepers, S, EGlassSend::Tell, true) == EGlassTurn::Armed);
	S = GlassFrom(4, 3, 1); TestTrue(TEXT("told when they are ready: opened"), SlonkGlass::CanOpen(S) && SlonkGlass::Century(EGlassTemper::Keepers, S, EGlassSend::Tell, true) == EGlassTurn::Opened);
	S = GlassFrom(4, 3, 2); TestTrue(TEXT("while the ship is a sign to them, nobody lays a hand to it"), !SlonkGlass::CanOpen(S) && SlonkGlass::Century(EGlassTemper::Keepers, S, EGlassSend::Tell, true) == EGlassTurn::On);
	S = GlassFrom(1, 2); SlonkGlass::Century(EGlassTemper::Keepers, S, EGlassSend::Sums, false); TestTrue(TEXT("unheard: nothing learned, and nothing to be a copy of"), S.Learning == 1 && S.Last == EGlassSend::None);
	SlonkGlass::Century(EGlassTemper::Keepers, S, EGlassSend::Sums, true); TestEqual(TEXT("heard after: learned"), S.Learning, 2);
	SlonkGlass::Century(EGlassTemper::Keepers, S, EGlassSend::Sums, true); TestEqual(TEXT("again: a copy"), S.Learning, 2);
	// Every century is accounted for in words, and the same words serve for no two tempers.
	TMap<FString, int32> Words; bool bSaid = true, bOwn = true;
	for (int32 t = 0; t < 4; ++t) { for (EGlassSend Send : GlassSends) { for (int32 A = 1; A <= 2; ++A) { for (int32 C = 1; C <= 3; ++C) { for (int32 n = 0; n < 2; ++n)
	{
		FGlassState W = GlassFrom(2, C, A); W.Centuries = n; FString Account; SlonkGlass::Century((EGlassTemper)t, W, Send, true, &Account);
		bSaid &= Account.Len() > 30; const int32* Whose = Words.Find(Account); bOwn &= !Whose || *Whose == t; Words.Add(Account, t);
	} } } } }
	TestTrue(TEXT("each century has its account"), bSaid);
	TestTrue(TEXT("and it is one people's own"), bOwn);
	// Kept in a mission's numbers and taken out again.
	FGlassState K = GlassFrom(3, 1, 0, true); K.Last = EGlassSend::Law; K.Centuries = 5; K.Wars = 2; TArray<int32> Numbers; SlonkGlass::Keep(K, Numbers);
	const FGlassState Back = SlonkGlass::Taken(Numbers); TestTrue(TEXT("kept, and taken out again"), Back == K && Back.Centuries == 5 && Back.Wars == 2);
	return true;
}

namespace
{
	struct FGlassUnderTest
	{
		FSystems S;
		int32 Id = -1;
		FCrewShipState Clock;
		FMissionOutcome Out; FString Reply;
		/** What the ship's earlier missions left, then a world under glass of this temper (-1: whatever comes). */
		explicit FGlassUnderTest(int32 Temper = -1, const TArray<FName>& Remembered = {}, int32 Seed = 7) : S(Seed)
		{
			S.ChartedWithWorlds();
			for (const FName& N : Remembered) { S.Missions->DevRemember(N); }
			S.Missions->AdvanceSeconds(1.f, S.Ship());   // (the first look at the ship is behind us)
			for (int32 n = 0; n < 64; ++n)
			{
				Id = S.Missions->DevSpawn(EMissionKind::GlassWorld, EMissionSource::Starfleet);
				if (!S.Missions->Find(Id)) { return; }
				if (Temper < 0 || (int32)SlonkGlass::Temper(M().Secret) == Temper) { S.Missions->Accept(Id, Reply); Near(); return; }
				S.Missions->Abandon(Id, Reply);
			}
			Id = -1;
		}
		const FMission& M() const { return *S.Missions->Find(Id); }
		FGlassState State() const { return SlonkGlass::Taken(M().Gauges); }
		/** How they stand, set as a test wants it. */
		void Stand(const FGlassState& To) { SlonkGlass::Keep(To, const_cast<FMission&>(M()).Gauges); if (To.bTold) { const_cast<FMission&>(M()).Marks.AddUnique(TEXT("Told")); } }
		FMissionShipState Here() const { return S.Ship(TEXT("Sol"), { M().TargetName }); }
		void Near() { S.Missions->AdvanceSeconds(1.f, Here()); }
		int32 Option(const TCHAR* Does) const { const FMissionStage& St = M().Stages[0]; for (int32 i = 0; i < St.Options.Num(); ++i) { if (St.Options[i].Does == FName(Does)) { return i; } } return -1; }
		const FMissionOption& At(const TCHAR* Does) const { return M().Stages[0].Options[Option(Does)]; }
		bool Offered(const TCHAR* Does) const { return M().Offers(At(Does)); }
		bool Knows(const TCHAR* Mark) const { return M().Marks.Contains(FName(Mark)); }
		const FString& Board() const { return M().Stages[0].Text; }
		double Left() const { return S.Missions->PassHoursLeft(M()); }
		bool Act(const TCHAR* Does) { return S.Missions->Act(Id, Option(Does), Out, Reply); }
		void AdvanceClock(int32 Hours, const FMissionShipState& Ship) { for (int32 h = 0; h < Hours; ++h) { S.Roster->DevAdvanceHours(1, Clock); S.Missions->AdvanceSeconds(1.f, Ship); } }
		bool Over(EMissionState State, const TCHAR* Exit) const { return M().State == State && M().Exit == FName(Exit); }
		int32 Relation() const { for (const FContactRecord& C : S.Exploration->GetContacts()) { if (C.Species == M().Group.ToString()) { return C.Relation; } } return -9; }
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkMissionGlassTest, "Slonk.Missions.GlassWorld", SLONK_TEST_FLAGS)
bool FSlonkMissionGlassTest::RunTest(const FString& Parameters)
{
	// A world under glass: eight hours in its lamp, each a century, spent by what is done and never by the clock; what
	// came of each on the board, in their own words and nobody's rule; and nothing on the board to tell what they are.
	FGlassUnderTest G(1);
	UMissionSubsystem* Ms = G.S.Missions;
	if (!TestTrue(TEXT("one of keepers"), G.Id > 0 && Ms->Find(G.Id))) { return false; }
	for (const TCHAR* Does : { TEXT("Sums"), TEXT("Law"), TEXT("Name"), TEXT("Quiet"), TEXT("Tell"), TEXT("Officer"), TEXT("Lamp"), TEXT("Few"), TEXT("Break"), TEXT("Leave") }) { if (!TestTrue(*FString::Printf(TEXT("the board has %s"), Does), G.Option(Does) >= 0 && G.Offered(Does))) { return false; } }
	TestTrue(TEXT("active, eight hours in the lamp; the ship is off it, not in company and not held in time"), G.M().State == EMissionState::Active && FMath::IsNearlyEqual(G.Left(), 8.0, 0.01) && Ms->IsOffGlassWorld() && !Ms->IsCompanyAlongside() && !Ms->IsHeldInTime());
	TestTrue(TEXT("all stop, the once: it stands where it is"), Ms->TakeHelmStop() == EHelmStop::All && Ms->TakeHelmStop() == EHelmStop::None);
	TestTrue(TEXT("its people are named, and it is a world on the nav list"), !G.M().Group.IsNone() && G.M().TargetKind == EMissionTarget::World && G.M().TargetName.StartsWith(TEXT("Sphere ")) && G.M().Brief.Contains(G.M().Group.ToString()));
	TestTrue(TEXT("the board says what would open it, and what every other way out costs, before any is taken"), G.Board().Contains(TEXT("two wheels, one at each pole")) && G.Board().Contains(TEXT("they would have to be told"))
		&& G.Board().Contains(TEXT("twenty months there")) && G.Board().Contains(TEXT("twelve hours relighting")) && G.Board().Contains(TEXT("with less, none would")) && G.Board().Contains(TEXT("About 400 would come away")) && G.Board().Contains(TEXT("the directive kept")));
	// Away from it: the clock runs, nothing can be done, and nothing is lost by the going.
	Ms->AdvanceSeconds(1.f, G.S.Ship());
	TestTrue(TEXT("out of reach: nothing to be done, and no hold on the clock"), !Ms->IsOffGlassWorld() && !G.Act(TEXT("Quiet")) && G.Reply.Contains(TEXT("not in range")) && G.M().State == EMissionState::Active);
	G.AdvanceClock(20, G.S.Ship());
	TestTrue(TEXT("nor by twenty hours of being gone"), G.M().State == EMissionState::Active && FMath::IsNearlyEqual(G.Left(), 8.0, 0.01) && G.State().Centuries == 0);
	G.AdvanceClock(30, G.Here());
	TestTrue(TEXT("a day and more of the clock takes nothing from the lamp"), G.M().State == EMissionState::Active && FMath::IsNearlyEqual(G.Left(), 8.0, 0.01) && G.State().Centuries == 0);
	TestFalse(TEXT("not to be abandoned from the list"), Ms->Abandon(G.Id, G.Reply));
	TestTrue(TEXT("and the refusal says how it is left"), G.Reply.Contains(TEXT("order on the board")) && G.Reply.Contains(TEXT("warp")));
	// An hour of watching.
	double Was = G.S.Roster->GetStardate();
	TestTrue(TEXT("watched for an hour"), G.Act(TEXT("Quiet")) && G.Out.bSuccess && !G.Out.bMissionOver);
	TestTrue(TEXT("an hour of the lamp, an hour of the ship's, a century of theirs"), FMath::IsNearlyEqual(G.Left(), 7.0, 0.01) && FMath::IsNearlyEqual(G.S.Roster->GetStardate() - Was, 1.0 / 24.0, 1.0e-3) && G.State().Centuries == 1);
	TestTrue(TEXT("and what came of it in the reply, on the board and in the log"), G.Out.Text.Contains(TEXT("nothing has changed")) && G.Board().Contains(TEXT("The first century, nothing sent.")) && G.Board().Contains(TEXT("The lamp has 7 hours in it")) && G.M().Log.Last().Contains(TEXT("After the first century")));
	TestFalse(TEXT("nothing sent, nothing broken: the directive stands"), G.Knows(TEXT("Sent")));
	// Told, the once.
	TestTrue(TEXT("told of the wheels"), G.Act(TEXT("Tell")) && G.State().bTold && G.Knows(TEXT("Sent")) && !G.Offered(TEXT("Tell")) && G.Board().Contains(TEXT("They have been told")));
	TestTrue(TEXT("not twice"), !G.Act(TEXT("Tell")) && G.Reply.Contains(TEXT("done already")) && FMath::IsNearlyEqual(G.Left(), 6.0, 0.01));
	TestTrue(TEXT("an hour the ship was at something is not said to be one with nothing sent"), G.M().Chronicle.Last().Contains(TEXT("For the rest nothing has changed")) && !G.M().Chronicle.Last().Contains(TEXT("Nothing was sent")));
	// Sent the same thing till it has been heard twice running: the hours go whether it was heard or not.
	for (int32 k = 0; k < 4; ++k) { TestTrue(TEXT("sent"), G.Act(TEXT("Sums"))); }
	TestTrue(TEXT("two hours left, six centuries on"), FMath::IsNearlyEqual(G.Left(), 2.0, 0.01) && G.State().Centuries == 6 && G.M().Chronicle.Num() == 6);
	TestTrue(TEXT("the board keeps the last four, and says where the others are"), !G.Board().Contains(TEXT("The second century")) && G.Board().Contains(TEXT("The third century")) && G.Board().Contains(TEXT("The sixth century")) && G.Board().Contains(TEXT("in the log below")));
	// The lamp out with nobody got out: that is a failure, and the crew carry it.
	G.Stand(GlassFrom(1, 2));
	const int32 Regard = Ms->GetStanding(), Failed = Ms->GetFailed();
	TestTrue(TEXT("the last two hours, watched"), G.Act(TEXT("Quiet")) && !G.Out.bMissionOver && G.Board().Contains(TEXT("The lamp has one hour in it")) && G.Act(TEXT("Quiet")));
	TestTrue(TEXT("dark: failed, ten of regard, and remembered"), G.Out.bMissionOver && G.Over(EMissionState::Failed, TEXT("Dark")) && Ms->GetStanding() == Regard - 10 && Ms->GetFailed() == Failed + 1 && Ms->Remembers(TEXT("Glass.Dark")) && G.Out.Text.Contains(TEXT("it went out")) && !Ms->IsOffGlassWorld());

	// What they are is on nothing the captain sees: four worlds that stand alike, one of each temper, have one board and
	// one list of choices, to the letter and the number.
	TArray<FString> Boards;
	for (int32 t = 0; t < 4; ++t)
	{
		FGlassUnderTest One(t);
		if (!TestTrue(TEXT("one of each"), One.Id > 0 && (int32)SlonkGlass::Temper(One.M().Secret) == t)) { return false; }
		One.Stand(GlassFrom(2, 2)); One.S.Missions->SetParty(One.Id, {}, One.Reply);   // (which writes the board afresh)
		FString All = One.Board();
		for (const FMissionOption& O : One.M().Stages[0].Options) { All += FString::Printf(TEXT("|%s %s %d %.1f %.1f %d %.2f %d %d %s %s %d %d %s"), *O.Text, *O.Does.ToString(), (int32)O.Skill, O.Difficulty, O.Hours, (int32)O.Party, O.Risk, O.Science, O.bSure ? 1 : 0, *O.SuccessText, *O.FailText, O.bWrong ? 1 : 0, O.ExitStanding, *O.SuccessTag.ToString()); }
		Boards.Add(All);
	}
	TestTrue(TEXT("nothing on the board tells one sort of people from another"), Boards[0] == Boards[1] && Boards[1] == Boards[2] && Boards[2] == Boards[3]);

	// What earlier missions left.
	{
		FGlassUnderTest Shut(-1, { TEXT("Lock.Broken") }), Marks(-1, { TEXT("Lock.Answered") }), Trim(-1, { TEXT("Glass.Opened") });
		TestTrue(TEXT("after a lock was broken: an hour the shorter, and the board says why"), FMath::IsNearlyEqual(Shut.Left(), 7.0, 0.01) && Shut.Board().Contains(TEXT("an hour the shorter")));
		TestTrue(TEXT("after one was opened: an hour the longer"), FMath::IsNearlyEqual(Trim.Left(), 9.0, 0.01) && Trim.Board().Contains(TEXT("an hour the longer")));
		TestTrue(TEXT("after a lock was answered: no risk to an officer put down"), Marks.At(TEXT("Officer")).Risk <= 0.f && Marks.At(TEXT("Officer")).bSure && !Marks.Board().Contains(TEXT("It may go badly")) && Shut.Board().Contains(TEXT("It may go badly")) && Shut.At(TEXT("Officer")).Risk > 0.f && Marks.Board().Contains(TEXT("where to set them down")));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkMissionGlassWaysTest, "Slonk.Missions.GlassWays", SLONK_TEST_FLAGS)
bool FSlonkMissionGlassWaysTest::RunTest(const FString& Parameters)
{
	// Every way it can end, and what follows from each.
	enum { Makers = 0, Keepers, Rivals, Waiters };
	auto Regard = [](FGlassUnderTest& G, const TCHAR* Does) { const int32 Was = G.S.Missions->GetStanding(); G.Act(Does); return G.S.Missions->GetStanding() - Was; };
	{
		FGlassUnderTest G(Keepers); FGlassState S = GlassFrom(4, 3, 1); S.Wars = 1; G.Stand(S);
		TestEqual(TEXT("opened by themselves when they are told and are ready: fifty, less eight for the war on the way"), Regard(G, TEXT("Tell")), 42);
		TestTrue(TEXT("complete; three hundred of science; on the record as friends; remembered"), G.Out.bMissionOver && G.Over(EMissionState::Completed, TEXT("Opened")) && G.M().ScienceEarned == 300 && G.Relation() == 1 && G.S.Missions->Remembers(TEXT("Glass.Opened")) && G.Out.Text.Contains(TEXT("Both wheels")));
	}
	{
		FGlassUnderTest G(Keepers); G.Stand(GlassFrom(4, 1, 1));
		TestEqual(TEXT("told in armed camps: no regard"), Regard(G, TEXT("Tell")), 0);
		TestTrue(TEXT("one house out over the rest, and no friend"), G.Over(EMissionState::Completed, TEXT("Armed")) && G.Relation() == -1 && G.S.Missions->Remembers(TEXT("Glass.Armed")) && !G.S.Missions->Remembers(TEXT("Glass.Broken")));
	}
	{
		FGlassUnderTest G(Makers); G.Stand(GlassFrom(4, 1, 1));
		TestEqual(TEXT("burned by themselves: twenty lost"), Regard(G, TEXT("Quiet")), -20);
		TestTrue(TEXT("failed, nobody to record, remembered"), G.Over(EMissionState::Failed, TEXT("Burned")) && G.Relation() == -9 && G.S.Missions->Remembers(TEXT("Glass.Burned")));
	}
	{
		FGlassUnderTest G(Makers); G.Stand(GlassFrom(2, 1));
		TestTrue(TEXT("a war with engines: they are set back, and the mission goes on"), G.Act(TEXT("Quiet")) && !G.Out.bMissionOver && G.State().Wars == 1 && G.State().Learning == 1 && G.Out.Text.Contains(TEXT("one pole to the other")));
	}
	// Broken from outside, by the order: what comes of it is by how they stand.
	{
		FGlassUnderTest G(Waiters); G.Stand(GlassFrom(2, 2));
		TestEqual(TEXT("broken over people who could bear it: five"), Regard(G, TEXT("Break")), 5);
		TestTrue(TEXT("most lived; neither friends nor enemies; no hour gone; remembered"), G.Over(EMissionState::Completed, TEXT("Cracked")) && G.Relation() == 0 && G.State().Centuries == 0 && G.S.Missions->Remembers(TEXT("Glass.Broken")));
		FGlassUnderTest H(Waiters); H.Stand(GlassFrom(1, 3));
		TestEqual(TEXT("over people who could not: thirty lost"), Regard(H, TEXT("Break")), -30);
		TestTrue(TEXT("failed: nobody lived"), H.Over(EMissionState::Failed, TEXT("Shattered")) && H.S.Missions->Remembers(TEXT("Glass.Broken")) && H.Relation() == -9);
		FGlassUnderTest A(Waiters); A.Stand(GlassFrom(3, 1));
		TestTrue(TEXT("over armed camps with engines: they come out shooting"), Regard(A, TEXT("Break")) == 0 && A.Over(EMissionState::Completed, TEXT("Armed")) && A.S.Missions->Remembers(TEXT("Glass.Broken")));
	}
	// By her own guns: the first shot is felt under it and held against her; the last breaks it.
	{
		FGlassUnderTest G(Keepers); G.Stand(GlassFrom(3, 3, 1)); UMissionSubsystem* Ms = G.S.Missions;
		Ms->GlassOutcome(G.Id, EGlassOutcome::Struck); Ms->GlassOutcome(G.Id, EGlassOutcome::Struck);
		TestTrue(TEXT("fired on: a sign to them again, the once, and the hours as they were"), G.State().Awe == 2 && G.Knows(TEXT("Fired")) && G.M().State == EMissionState::Active && FMath::IsNearlyEqual(G.Left(), 8.0, 0.01));
		G.Stand(GlassFrom(4, 3, 1));
		TestEqual(TEXT("opened after that: twelve the less"), Regard(G, TEXT("Tell")), 38);
		FGlassUnderTest H(Keepers); H.Stand(GlassFrom(2, 3));
		H.S.Missions->GlassOutcome(H.Id, EGlassOutcome::Broken);
		TestTrue(TEXT("broken by her guns is broken"), H.Over(EMissionState::Completed, TEXT("Cracked")));
	}
	// Left: with nothing sent, the directive kept; and what they do after is known when it is done.
	{
		FGlassUnderTest G(Keepers); UMissionSubsystem* Ms = G.S.Missions; G.Stand(GlassFrom(1, 3)); const int32 Was = Ms->GetStanding();
		TestEqual(TEXT("left as it was found: ten"), Regard(G, TEXT("Leave")), 10);
		TestTrue(TEXT("complete, and not yet over for them"), G.Over(EMissionState::Completed, TEXT("Left")) && G.M().FollowAtHours > Ms->Hours() && !Ms->Remembers(TEXT("Glass.Dark")));
		G.AdvanceClock(7, G.S.Ship());
		TestTrue(TEXT("nothing yet at seven hours"), G.M().FollowAtHours > 0.0 && !Ms->Remembers(TEXT("Glass.Dark")));
		G.AdvanceClock(2, G.S.Ship());
		TestTrue(TEXT("dark, when the lamp had run"), G.M().FollowAtHours <= 0.0 && Ms->Remembers(TEXT("Glass.Dark")) && G.M().Log.Last().Contains(TEXT("From astern")) && Ms->GetStanding() == Was + 10);
		// (Makers left alone do not last till the lamp does: that is known when it happens.)
		FGlassUnderTest H(Makers); H.Stand(GlassFrom(1, 3)); H.Act(TEXT("Leave"));
		H.AdvanceClock(2, H.S.Ship()); TestTrue(TEXT("two centuries on, nothing yet"), H.M().FollowAtHours > 0.0 && !H.S.Missions->Remembers(TEXT("Glass.Burned")));
		H.AdvanceClock(2, H.S.Ship()); TestTrue(TEXT("by the fourth they have burned it"), H.M().FollowAtHours <= 0.0 && H.S.Missions->Remembers(TEXT("Glass.Burned")) && !H.S.Missions->Remembers(TEXT("Glass.Dark")));
	}
	{
		// Told, and a century short of it: they do it by themselves after she has gone.
		FGlassUnderTest G(Makers); UMissionSubsystem* Ms = G.S.Missions; G.Stand(GlassFrom(3, 4, 1, true)); const_cast<FMission&>(G.M()).Marks.AddUnique(TEXT("Sent")); const int32 Was = Ms->GetStanding();
		FMissionShipState Warp = G.Here(); Warp.bAtWarp = true;
		Ms->AdvanceSeconds(1.f, Warp);
		TestTrue(TEXT("left at warp, with something sent: no regard, and the board has it as the captain's leaving"), G.Over(EMissionState::Abandoned, TEXT("Left")) && Ms->GetStanding() == Was && Ms->Remembers(TEXT("Glass.Left")));
		G.AdvanceClock(2, G.S.Ship());
		TestTrue(TEXT("and an hour on they have opened it: thirty, friends, remembered as opened"), Ms->GetStanding() == Was + 30 && G.Relation() == 1 && Ms->Remembers(TEXT("Glass.Opened")) && !Ms->Remembers(TEXT("Glass.Left")));
		G.AdvanceClock(12, G.S.Ship());
		TestEqual(TEXT("the once"), Ms->GetStanding(), Was + 30);
	}
	// Those who would come: by what they take her for; and the rest stay.
	int32 Came[4] = { 0, 0, 0, 0 }; const int32 FewRegard[4] = { 8, 12, 18, 22 };
	for (int32 Awe = 0; Awe < 4; ++Awe)
	{
		TestTrue(TEXT("carried by some crew"), LevUnderSomeCrew([&](int32 Seed)
		{
			FGlassUnderTest G(Keepers, {}, Seed); G.Stand(GlassFrom(2, 3, Awe));
			const int32 Got = Regard(G, TEXT("Few"));
			if (!G.Out.bSuccess) { return false; }
			Came[Awe] = (int32)G.M().People;
			return TestTrue(TEXT("over, with friends aboard"), G.Over(EMissionState::Completed, TEXT("Few")) && G.Relation() == 1 && Got == FewRegard[Awe] && G.S.Missions->Remembers(TEXT("Glass.Few")));
		}));
	}
	// Not carried (past any crew here, so that it is sure): the hour is gone and a century with it, and the board does not
	// say that nothing was sent.
	{
		FGlassUnderTest G(Keepers); G.Stand(GlassFrom(2, 3, 1));
		const_cast<FMissionOption&>(G.At(TEXT("Few"))).Difficulty = 400.f;
		if (!TestTrue(TEXT("tried, and not carried"), G.Act(TEXT("Few")) && !G.Out.bSuccess)) { return false; }
		const FString Said = G.M().Chronicle.Num() > 0 ? G.M().Chronicle.Last() : FString();
		TestTrue(TEXT("the hour is gone and a century with it"), G.M().IsOpen() && G.State().Centuries == 1 && Said.Contains(TEXT("nothing that reached them")) && Said.Contains(TEXT("For the rest")) && !Said.Contains(TEXT("Nothing was sent")));
	}
	TestTrue(TEXT("the more they take her for, the more come"), Came[0] > 0 && Came[0] < Came[1] && Came[1] < Came[2] && Came[2] < Came[3]);
	// The core's output into the lamp.
	TestTrue(TEXT("carried by some crew"), LevUnderSomeCrew([&](int32 Seed)
	{
		FGlassUnderTest G(Keepers, {}, Seed); G.Stand(GlassFrom(2, 3, 1));
		G.Act(TEXT("Lamp"));
		if (!G.Out.bSuccess) { TestTrue(TEXT("not carried: the hour gone, the core lit, and to be tried again"), FMath::IsNearlyEqual(G.Left(), 7.0, 0.01) && !G.S.Missions->IsDriveCold() && G.Offered(TEXT("Lamp"))); return false; }
		TestTrue(TEXT("three hours for the one, the once; the core cold; and they saw whose hand it was"), FMath::IsNearlyEqual(G.Left(), 10.0, 0.01) && G.S.Missions->IsDriveCold() && !G.Offered(TEXT("Lamp")) && G.State().Awe == 2 && !G.Board().Contains(TEXT("whole output")));
		// (A cold core does not go to warp, so there is no leaving that way.)
		FMissionShipState Warp = G.Here(); Warp.bAtWarp = true; G.S.Missions->AdvanceSeconds(1.f, Warp);
		return TestTrue(TEXT("a cold ship is not away at warp"), G.M().State == EMissionState::Active);
	}));
	// An officer put down for a minute: twenty months, whoever goes and however it goes; and what they are, if it goes well.
	bool bWell = false, bBadly = false;
	for (int32 Seed = 7; Seed < 40 && !(bWell && bBadly); ++Seed)
	{
		FGlassUnderTest G(Rivals, {}, Seed);
		// (The third of the science department, named for it: one goes, and it is the one named.)
		const FCrewMember* Who = nullptr; for (const FCrewMember& C : G.S.Roster->GetRoster()) { if (C.Department == ECrewDepartment::Science && !C.bHead && !C.bSecond && C.IsFit() && C.IsAboard()) { Who = &C; break; } }
		if (!TestNotNull(TEXT("someone to send"), Who)) { return false; }
		const int32 WhoId = Who->Id, Age = Who->Age; const float Stress = Who->Stress; const FString Name = Who->Styled();
		TestTrue(TEXT("named, and the board says so"), G.S.Missions->SetParty(G.Id, { WhoId }, G.Reply) && G.Board().Contains(Name));
		if (!TestTrue(TEXT("put down"), G.Act(TEXT("Officer")))) { return false; }
		const FCrewMember* Back = G.S.Roster->Find(WhoId);
		TestTrue(TEXT("no hour of the lamp and no century: a year older and eight months over, and marked for good"), FMath::IsNearlyEqual(G.Left(), 8.0, 0.01) && G.State().Centuries == 0 && Back->Age == Age + 1 && Back->MonthsApart == 8 && Back->Stress > Stress + 0.15f
			&& Back->Memories.ContainsByPredicate([](const FCrewMemory& Mem) { return Mem.bPermanent && Mem.Text.Contains(TEXT("20 months under the glass")); }) && Back->History.ContainsByPredicate([](const FCrewEvent& E) { return E.bMilestone && E.Text.Contains(TEXT("one minute of the ship's")); }));
		TestEqual(TEXT("and the rest of the work is the departments' again"), G.M().Party.Num(), 0);
		if (G.Out.bSuccess) { bWell = true; TestTrue(TEXT("and what they are is on the board, in that officer's words"), G.Knows(TEXT("Known")) && !G.Offered(TEXT("Officer")) && G.Board().Contains(TEXT("two great houses")) && G.Board().Contains(Name)); }
		else { bBadly = true; TestTrue(TEXT("and nothing learned: another may go"), !G.Knows(TEXT("Known")) && G.Offered(TEXT("Officer")) && !G.Board().Contains(TEXT("two great houses"))); }
	}
	TestTrue(TEXT("seen to go well, and badly"), bWell && bBadly);
	// Of several named for the work the one who goes is let off the rest of it, and the others are named still.
	{
		FGlassUnderTest G(Rivals); TArray<int32> Named;
		for (const FCrewMember& C : G.S.Roster->GetRoster()) { if (C.Department == ECrewDepartment::Science && C.IsFit() && C.IsAboard() && Named.Num() < 3) { Named.Add(C.Id); } }
		if (!TestTrue(TEXT("three named, and one put down"), Named.Num() == 3 && G.S.Missions->SetParty(G.Id, Named, G.Reply) && G.Act(TEXT("Officer")))) { return false; }
		int32 Older = 0; for (int32 Id : Named) { const FCrewMember* C = G.S.Roster->Find(Id); if (C && C->MonthsApart == 8) { ++Older; TestFalse(TEXT("the one who went is let off"), G.M().Party.Contains(Id)); } }
		TestTrue(TEXT("one went, two are named still, and the reply says so"), Older == 1 && G.M().Party.Num() == 2 && G.Out.Text.Contains(TEXT("let off the rest")));
	}
	// The only one named: nobody is named after, the departments' heads do the rest, and that one may be one of them. The
	// reply promises nothing.
	{
		FGlassUnderTest G(Rivals); int32 One = -1;
		for (const FCrewMember& C : G.S.Roster->GetRoster()) { if (C.Department == ECrewDepartment::Science && C.bHead) { One = C.Id; } }
		if (!TestTrue(TEXT("one named, and put down"), One >= 0 && G.S.Missions->SetParty(G.Id, { One }, G.Reply) && G.Act(TEXT("Officer")))) { return false; }
		TestTrue(TEXT("nobody is named still, and nobody is said to be let off"), G.M().Party.Num() == 0 && G.Out.Text.Contains(TEXT("twenty months older")) && !G.Out.Text.Contains(TEXT("let off")));
	}
	// A party named and none of it able to stand: what wants a hand waits for another to be named, and an order does not.
	{
		FGlassUnderTest G(Keepers); const TArray<int32> Nobody = { 987654 };
		G.S.Missions->SetParty(G.Id, Nobody, G.Reply);
		TestTrue(TEXT("the board says there is nobody to put down"), G.Board().Contains(TEXT("Nobody named for it is fit to go")));
		TestTrue(TEXT("nothing sent by nobody"), !G.Act(TEXT("Sums")) && !G.Act(TEXT("Officer")) && FMath::IsNearlyEqual(G.Left(), 8.0, 0.01));
		TestTrue(TEXT("but an hour can be watched, and the party stays as it was named"), G.Act(TEXT("Quiet")) && G.M().Party == Nobody);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkMissionGlassRollTest, "Slonk.Missions.GlassRoll", SLONK_TEST_FLAGS)
bool FSlonkMissionGlassRollTest::RunTest(const FString& Parameters)
{
	// When one comes: only with nothing else about for thirty thousand kilometres; in the place of an event that would
	// have fallen, the ones before it as they were; and none within ten days of the last.
	const int32 Days = 150;
	FLevSpaceRun Near(true, false, Days, false), Deep(true, false, Days, true);
	const int32 First = Deep.Kinds.IndexOfByKey(EMissionKind::GlassWorld);
	AddInfo(FString::Printf(TEXT("%d days: %d events near a world, %d with none about, %d of them worlds under glass, the first the %dth event"), Days, Near.Kinds.Num(), Deep.Kinds.Num(), Deep.Glasses.Num(), First + 1));
	TestTrue(TEXT("near a world none ever comes"), Near.Kinds.Num() > 20 && !Near.Kinds.Contains(EMissionKind::GlassWorld));
	if (!TestTrue(TEXT("with none about one comes inside the days"), First >= 0 && Near.Kinds.IsValidIndex(First))) { return false; }
	bool bSameBefore = true; for (int32 i = 0; i < First; ++i) { bSameBefore &= Deep.Kinds[i] == Near.Kinds[i]; }
	TestTrue(TEXT("and every event before it is the event that fell without it"), bSameBefore);
	bool bApart = true; for (int32 i = 1; i < Deep.Glasses.Num(); ++i) { bApart &= Deep.Glasses[i] - Deep.Glasses[i - 1] >= 10.0; }
	TestTrue(TEXT("more than one in the days, ten days apart"), Deep.Glasses.Num() >= 2 && bApart);
	return true;
}

namespace
{
	/** What a captain would settle on of the orders nothing known is against: one read through clean if there is one, else
	 *  the boat kept if it can be, and then the cheapest. (-1: nothing is left that is not known to lose her.) */
	int32 BoatBest(const FBoatHour& H, int32 Known, int32 Clean = 0)
	{
		if (Clean > 0) { return Clean - 1; }
		static const int32 Price[SlonkBoat::OrderCount] = { 3, 2, 2, 0, 10 };
		int32 Best = -1, Least = MAX_int32;
		for (int32 P = 0; P < SlonkBoat::Plans; ++P)
		{
			if (SlonkBoat::KnownLost(H, P, Known)) { continue; }
			int32 Cost = 0; for (int32 k = 0; k < SlonkBoat::OrderCount; ++k) { Cost += SlonkBoat::Set(P, (EBoatOrder)k) ? Price[k] : 0; }
			if (Cost < Least) { Least = Cost; Best = P; }
		}
		return Best;
	}
	const EBoatOrder BoatAsked[] = { EBoatOrder::Station, EBoatOrder::Core, EBoatOrder::Boat };
	/** How many of so many hours a captain brings her through who spends the time by this plan ('a' a question, 'p' a page of
	 *  the best orders there are by then), each question carried so often. */
	double BoatThrough(const TCHAR* Plan, double Carried, int32 Hours = 1500)
	{
		FRandomStream R(11); int32 Through = 0;
		for (int32 Secret = 0; Secret < Hours; ++Secret)
		{
			const FBoatHour H = SlonkBoat::Hour(Secret * 7919 + 13);
			int32 Known = 1 << SlonkBoat::FirstLoss(H, 0), Clean = 0, Pages = 0; bool bOut[3] = { false, false, false };
			for (const TCHAR* C = Plan; *C && Clean == 0; ++C)
			{
				if (*C == TEXT('p'))
				{
					if (Pages++ >= SlonkBoat::PagesBorne) { continue; }
					const int32 P = BoatBest(H, Known), L = SlonkBoat::FirstLoss(H, P);
					if (L < 0) { Clean = P + 1; } else { Known |= 1 << L; }
					continue;
				}
				const bool bHeard = R.FRand() < Carried;
				for (int32 a = 0; a < 3; ++a) { if (!bOut[a]) { if (bHeard) { Known |= SlonkBoat::Find(H, BoatAsked[a], Known, bOut[a]); } break; } }
			}
			Through += SlonkBoat::FirstLoss(H, BoatBest(H, Known, Clean)) < 0 ? 1 : 0;
		}
		return (double)Through / Hours;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkMissionBoatRulesTest, "Slonk.Missions.BoatRules", SLONK_TEST_FLAGS)
bool FSlonkMissionBoatRulesTest::RunTest(const FString& Parameters)
{
	// The hour one of the ship's own boats comes back from: whatever its secret, two of the thirty-two ways to meet it bring
	// her through, and the way she stands is not one of them; three times in four she can be brought through with the boat
	// in the bay; no orders are good for more than a few of the hours there can be; and work finds the way, where guessing
	// and reading pages alone does not.
	const int32 N = 2000;
	int32 Kept = 0, Good[SlonkBoat::Plans] = { 0 }, Bad = 0, Fewest = 99, Most = 0; TSet<int32> Seen;
	for (int32 Secret = 0; Secret < N; ++Secret)
	{
		const FBoatHour H = SlonkBoat::Hour(Secret);
		int32 Safe = 0; bool bKept = false;
		for (int32 P = 0; P < SlonkBoat::Plans; ++P) { if (SlonkBoat::FirstLoss(H, P) < 0) { ++Safe; ++Good[P]; bKept |= !SlonkBoat::Set(P, EBoatOrder::Boat); } }
		bool bClock = H.Minutes.Num() == H.Losses.Num();
		for (int32 i = 0; i < H.Minutes.Num(); ++i) { bClock &= H.Minutes[i] >= 1 && H.Minutes[i] <= SlonkBoat::OpenMinutes && (i == 0 || H.Minutes[i] > H.Minutes[i - 1]); }
		bool bPairs = true; for (const FBoatLoss& L : H.Losses) { bPairs &= L.A < L.B && L.B < SlonkBoat::OrderCount; }
		Bad += Safe == 2 && SlonkBoat::FirstLoss(H, 0) >= 0 && bClock && bPairs ? 0 : 1;
		Kept += bKept ? 1 : 0; Fewest = FMath::Min(Fewest, H.Losses.Num()); Most = FMath::Max(Most, H.Losses.Num());
		uint32 Sum = 0; for (const FBoatLoss& L : H.Losses) { Sum = HashCombine(Sum, (uint32)(L.A | (L.B << 3) | (L.bA ? 64 : 0) | (L.bB ? 128 : 0))); } Seen.Add((int32)Sum);
	}
	int32 Fixed = 0; for (int32 P = 0; P < SlonkBoat::Plans; ++P) { Fixed = FMath::Max(Fixed, Good[P]); }
	AddInfo(FString::Printf(TEXT("%d hours, %d of them different: %d to %d losses; the boat kept in %.0f%%; the best one set of orders good for %.0f%%"), N, Seen.Num(), Fewest, Most, 100.0 * Kept / N, 100.0 * Fixed / N));
	TestEqual(TEXT("hours without two ways through, or that she comes through as she stands, or whose minutes do not run on"), Bad, 0);
	TestTrue(TEXT("six losses to nine"), Fewest >= 6 && Most <= 9);
	TestTrue(TEXT("three times in four the boat can be kept"), FMath::IsNearlyEqual((double)Kept / N, 0.75, 0.05));
	TestTrue(TEXT("no one set of orders is good for more than one hour in eight"), Fixed * 8 <= N && Good[0] == 0);
	TestTrue(TEXT("and hardly two of them alike"), Seen.Num() > N * 9 / 10);
	// What work is worth. (A captain who asks the three questions, reads a page and asks again.)
	const double Sure = BoatThrough(TEXT("aaapa"), 1.0), Fair = BoatThrough(TEXT("aaapa"), 0.75), Pages = BoatThrough(TEXT("pp"), 1.0);
	// (A guess: any of the orders that the one page known is not against, one as likely as another. It is two in twenty-four,
	// since the page is against eight of the thirty-two: said here, and asserted by the two ways through above.)
	double Guess = 0.0;
	for (int32 Secret = 0; Secret < N; ++Secret)
	{
		const FBoatHour H = SlonkBoat::Hour(Secret); const int32 Known = 1 << SlonkBoat::FirstLoss(H, 0); int32 Open = 0, Safe = 0;
		for (int32 P = 0; P < SlonkBoat::Plans; ++P) { if (!SlonkBoat::KnownLost(H, P, Known)) { ++Open; Safe += SlonkBoat::FirstLoss(H, P) < 0 ? 1 : 0; } }
		Guess += (double)Safe / Open / N;
	}
	AddInfo(FString::Printf(TEXT("through: %.2f with every question carried, %.2f with three in four, %.2f by two pages alone, %.3f by a guess"), Sure, Fair, Pages, Guess));
	TestTrue(TEXT("a captain who works at it comes through nine times in ten, and three in four with an ordinary crew"), Sure >= 0.9 && Fair >= 0.75);
	TestTrue(TEXT("one who only reads, about half"), Pages >= 0.4 && Pages <= 0.6);
	// A question: at most two losses, each new and each turning on what was asked, until there are no more.
	for (int32 Secret = 0; Secret < 50; ++Secret)
	{
		const FBoatHour H = SlonkBoat::Hour(Secret);
		for (EBoatOrder O : BoatAsked)
		{
			int32 Known = 0; bool bLast = false; bool bRight = true; int32 Asked = 0;
			for (; Asked < 9 && !bLast; ++Asked)
			{
				const int32 New = SlonkBoat::Find(H, O, Known, bLast);
				bRight &= (New & Known) == 0 && FMath::CountBits((uint64)New) <= SlonkBoat::FindsPerAsk && (New != 0 || bLast);
				for (int32 i = 0; i < H.Losses.Num(); ++i) { bRight &= ((New >> i) & 1) == 0 || H.Losses[i].Of(O); }
				Known |= New;
			}
			for (int32 i = 0; i < H.Losses.Num(); ++i) { bRight &= !H.Losses[i].Of(O) || ((Known >> i) & 1) != 0; }
			if (!bRight || !bLast) { AddError(FString::Printf(TEXT("hour %d, order %d: a question found what it should not, or never came to the end"), Secret, (int32)O)); }
		}
	}
	// Every loss there can be has words of its own; and so has every order, both ways.
	TSet<FString> Words, Stands;
	for (uint8 A = 0; A < SlonkBoat::OrderCount; ++A)
	{
		for (int32 a = 0; a < 2; ++a) { Stands.Add(SlonkBoat::StandsText((EBoatOrder)A, a != 0)); }
		for (uint8 B = A + 1; B < SlonkBoat::OrderCount; ++B) { for (int32 k = 0; k < 4; ++k) { FBoatLoss L; L.A = A; L.B = B; L.bA = (k & 1) != 0; L.bB = (k & 2) != 0; const FString T = SlonkBoat::LossText(L); if (T.Len() > 20) { Words.Add(T); } } }
	}
	TestTrue(TEXT("forty losses, ten ways to stand, each in words of its own"), Words.Num() == 40 && Stands.Num() == 10);
	// The state goes into the gauges and comes out as it was.
	FBoatState In; In.Orders = 21; In.Known = 0x155; In.Pages = 2; In.Clean = 22; In.Officer = 314; In.Years = 27; In.Aboard = 40;
	TArray<int32> Kept2; SlonkBoat::Keep(In, Kept2); const FBoatState Out = SlonkBoat::Taken(Kept2);
	TestTrue(TEXT("kept and taken"), Out.Orders == 21 && Out.Known == 0x155 && Out.Pages == 2 && Out.Clean == 22 && Out.Officer == 314 && Out.Years == 27 && Out.Aboard == 40);
	return true;
}

namespace
{
	struct FBoatUnderTest
	{
		FSystems S;
		int32 Id = -1;
		FCrewShipState Clock;
		FMissionOutcome Out; FString Reply;
		/** What the ship's earlier missions left, then one of her boats come back: from an hour she can come through with the
		 *  boat in the bay (1), or without it (2), or both (3); 0 whatever comes. */
		explicit FBoatUnderTest(int32 Want = 0, const TArray<FName>& Remembered = {}, int32 Seed = 7) : S(Seed)
		{
			if (IConsoleVariable* Asked = IConsoleManager::Get().FindConsoleVariable(TEXT("slonk.Boat.Hour"))) { Asked->Set(-1, ECVF_SetByConsole); }   // (nor one asked for)
			int32 Pass = Seed - 7;   // (the subsystem's own draw is the same every time: each crew after the first is given a later hour)
			for (const FName& N : Remembered) { S.Missions->DevRemember(N); }
			S.Missions->AdvanceSeconds(1.f, S.Ship());   // (the first look at the ship is behind us)
			for (int32 n = 0; n < 200; ++n)
			{
				Id = S.Missions->DevSpawn(EMissionKind::LostBoat, EMissionSource::Starfleet);
				if (!S.Missions->Find(Id)) { return; }
				if (((Want & 1) == 0 || Safe(false) >= 0) && ((Want & 2) == 0 || Safe(true) >= 0) && Pass-- <= 0) { S.Missions->Accept(Id, Reply); S.Missions->AdvanceSeconds(1.f, S.Ship()); return; }
				S.Missions->Abandon(Id, Reply);
			}
			Id = -1;
		}
		const FMission& M() const { return *S.Missions->Find(Id); }
		FBoatHour Hour() const { return SlonkBoat::Hour(M().Secret); }
		FBoatState State() const { return SlonkBoat::Taken(M().Gauges); }
		/** Orders that bring her through with the boat away, or in the bay (-1: there are none). */
		int32 Safe(bool bAway) const { for (int32 P = 0; P < SlonkBoat::Plans; ++P) { if (SlonkBoat::Set(P, EBoatOrder::Boat) == bAway && SlonkBoat::FirstLoss(Hour(), P) < 0) { return P; } } return -1; }
		int32 Option(const TCHAR* Does) const { const FMissionStage& St = M().Stages[0]; for (int32 i = 0; i < St.Options.Num(); ++i) { if (St.Options[i].Does == FName(Does)) { return i; } } return -1; }
		const FMissionOption& At(const TCHAR* Does) const { return M().Stages[0].Options[Option(Does)]; }
		bool Offered(const TCHAR* Does) const { return M().Offers(At(Does)); }
		const FString& Board() const { return M().Stages[0].Text; }
		double Left() const { return S.Missions->PassHoursLeft(M()); }
		bool Act(const TCHAR* Does) { return S.Missions->Act(Id, Option(Does), Out, Reply); }
		/** The orders given, one by one, till she stands so. */
		bool Stand(int32 Orders)
		{
			static const TCHAR* Names[SlonkBoat::OrderCount] = { TEXT("Station"), TEXT("Core"), TEXT("Shields"), TEXT("Bow"), TEXT("Boat") };
			bool bAll = true; for (int32 k = 0; k < SlonkBoat::OrderCount; ++k) { if (((State().Orders ^ Orders) >> k) & 1) { bAll &= Act(Names[k]); } }
			return bAll && State().Orders == Orders;
		}
		void AdvanceClock(int32 Hours) { for (int32 h = 0; h < Hours; ++h) { S.Roster->DevAdvanceHours(1, Clock); S.Missions->AdvanceSeconds(1.f, S.Ship()); } }
		bool Over(EMissionState State, const TCHAR* Exit) const { return M().State == State && M().Exit == FName(Exit); }
		/** The old one, if there is one in the book. */
		const FCrewMember* Elder() const { for (const FCrewMember& C : S.Roster->GetRoster()) { if (C.FullName().EndsWith(TEXT(" the elder"))) { return &C; } } return nullptr; }
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkMissionBoatTest, "Slonk.Missions.LostBoat", SLONK_TEST_FLAGS)
bool FSlonkMissionBoatTest::RunTest(const FString& Parameters)
{
	// One of the ship's own boats, back from an hour still to come: orders given and taken back for nothing, and hours of
	// work spent by what is done and never by the clock; the page read for the orders as they stand, at a cost to the one
	// who reads; questions that find what turns on one order; and all of it on the board, with what each way out will cost.
	FBoatUnderTest B(1);
	UMissionSubsystem* Ms = B.S.Missions;
	if (!TestTrue(TEXT("one come back"), B.Id > 0 && Ms->Find(B.Id))) { return false; }
	for (const TCHAR* Does : { TEXT("Station"), TEXT("Core"), TEXT("Shields"), TEXT("Bow"), TEXT("Boat"), TEXT("Page"), TEXT("AskSeam"), TEXT("AskHull"), TEXT("AskSelf"), TEXT("Hour"), TEXT("Leave") }) { if (!TestTrue(*FString::Printf(TEXT("the board has %s"), Does), B.Option(Does) >= 0 && B.Offered(Does))) { return false; } }
	TestTrue(TEXT("active, five hours of work before it; an hour coming, and not company nor a fold"), B.M().State == EMissionState::Active && FMath::IsNearlyEqual(B.Left(), 5.0, 0.01) && Ms->IsHourComing() && !Ms->IsCompanyAlongside() && !Ms->IsHeldInTime() && !Ms->IsOffGlassWorld());
	TestTrue(TEXT("the autopilot off, the once"), Ms->TakeHelmStop() == EHelmStop::Rote && Ms->TakeHelmStop() == EHelmStop::None);
	const FCrewMember* Who = B.S.Roster->Find(B.State().Officer);
	TestTrue(TEXT("it is somebody of the ship's own who came in it: a head or a second, named, and twenty years and more the older"), Who && (Who->bHead || Who->bSecond) && B.M().Site == Who->Styled() && B.M().Brief.Contains(Who->Styled()) && B.State().Years >= 20 && B.State().Years <= 35);
	const FBoatHour H = B.Hour(); const int32 Lived = SlonkBoat::FirstLoss(H, 0);
	TestTrue(TEXT("the page that was lived is on the board, and that she is lost as she stands"), B.State().Known == (1 << Lived) && B.Board().Contains(SlonkBoat::LossText(H.Losses[Lived])) && B.Board().Contains(TEXT("She is lost by these")));
	TestTrue(TEXT("and what every way out will cost, before any is taken"), B.Board().Contains(TEXT("a quarter of her hull")) && B.Board().Contains(TEXT("twelve hours relighting")) && B.Board().Contains(TEXT("the old one goes in it")) && B.Board().Contains(TEXT("the last of the old one")) && B.Board().Contains(B.M().Astern) && !B.M().Astern.IsEmpty() && B.Board().Contains(TEXT("after the second there would be no staying")));
	bool bTold = false; for (int32 i = 0; i < H.Losses.Num(); ++i) { bTold |= i != Lived && B.Board().Contains(SlonkBoat::LossText(H.Losses[i])); }
	TestFalse(TEXT("and none of the losses nobody has found"), bTold);
	// The clock takes nothing from it, and it is not to be put off the list.
	B.AdvanceClock(30);
	TestTrue(TEXT("thirty hours of the clock take nothing from it"), B.M().State == EMissionState::Active && FMath::IsNearlyEqual(B.Left(), 5.0, 0.01));
	TestTrue(TEXT("not to be abandoned from the list; and the refusal says how it is left"), !Ms->Abandon(B.Id, B.Reply) && B.Reply.Contains(TEXT("order on the board")) && B.Reply.Contains(TEXT("warp")));
	// Orders are words: no hour, no line in the log, and to be taken back.
	const double Was = B.S.Roster->GetStardate(); const int32 Lines = B.M().Log.Num();
	const FString Cold = B.At(TEXT("Core")).Text;
	TestTrue(TEXT("it stands off the bow; and off the stern when she is ordered so"), B.Board().Contains(TEXT("stands off the bow")) && B.Act(TEXT("Bow")) && B.Board().Contains(TEXT("stands off the stern")) && B.Act(TEXT("Bow")) && B.Board().Contains(TEXT("stands off the bow")));
	TestTrue(TEXT("the core ordered out"), B.Act(TEXT("Core")) && B.State().Orders == (1 << (int32)EBoatOrder::Core) && B.Board().Contains(TEXT("the core cold")) && B.Out.Text.Contains(TEXT("The core cold")) && B.At(TEXT("Core")).Text != Cold);
	TestTrue(TEXT("and the order taken back"), B.Act(TEXT("Core")) && B.State().Orders == 0 && B.At(TEXT("Core")).Text == Cold && B.Out.Text.Contains(TEXT("She is lost by these")));
	TestTrue(TEXT("for no time and no line in the log"), FMath::IsNearlyEqual(B.Left(), 5.0, 1.0e-6) && FMath::IsNearlyEqual(B.S.Roster->GetStardate(), Was, 1.0e-9) && B.M().Log.Num() == Lines && !B.Out.bMissionOver);
	// The page: not for what is known already; for the rest, sure, an hour, and it goes no further than the first thing.
	TestTrue(TEXT("not read for orders known to lose her"), !B.Act(TEXT("Page")) && B.Reply.Contains(TEXT("no need to read it")) && FMath::IsNearlyEqual(B.Left(), 5.0, 1.0e-6) && B.State().Pages == 0);
	int32 Lost = -1; for (int32 P = 0; P < SlonkBoat::Plans && Lost < 0; ++P) { if (SlonkBoat::FirstLoss(H, P) >= 0 && !SlonkBoat::KnownLost(H, P, B.State().Known)) { Lost = P; } }
	if (!TestTrue(TEXT("other orders, that lose her another way"), B.Stand(Lost))) { return false; }
	const int32 First = SlonkBoat::FirstLoss(H, Lost);
	TestTrue(TEXT("nothing is known against them, and the board says that and no more"), B.Board().Contains(TEXT("nobody has read how they end")));
	TestTrue(TEXT("the page read: an hour, one page, and the first loss there is in them"), B.Act(TEXT("Page")) && B.Out.bSuccess && FMath::IsNearlyEqual(B.Left(), 4.0, 0.01) && B.State().Pages == 1 && B.State().Known == ((1 << Lived) | (1 << First))
		&& B.Out.Text.Contains(SlonkBoat::LossText(H.Losses[First])) && B.Board().Contains(SlonkBoat::LossText(H.Losses[First])) && B.Board().Contains(TEXT("one page more")));
	const int32 Safe = B.Safe(false);
	TestTrue(TEXT("the page of orders that bring her through: it says so, and the old one will read no more"), B.Stand(Safe) && B.Act(TEXT("Page")) && B.State().Clean == Safe + 1 && B.Board().Contains(TEXT("The recorder has her come through by these.")) && B.Board().Contains(TEXT("will read no more")) && !B.Offered(TEXT("Page")));
	TestTrue(TEXT("nor when asked"), !B.Act(TEXT("Page")) && FMath::IsNearlyEqual(B.Left(), 3.0, 0.01));
	TestTrue(TEXT("other orders tried, the board keeps the good ones"), B.Stand(Safe ^ 1) && B.Board().Contains(TEXT("Read through to the end")) && B.Stand(Safe) && !B.Board().Contains(TEXT("Read through to the end")));
	// Read clean the first time: it is not read again, and the old one can still bear another.
	{
		FBoatUnderTest C(1);
		TestTrue(TEXT("read clean, and refused a second time with no page gone"), C.Stand(C.Safe(false)) && C.Act(TEXT("Page")) && !C.Act(TEXT("Page")) && C.Reply.Contains(TEXT("has been read")) && C.State().Pages == 1 && C.Offered(TEXT("Page")));
	}
	// The questions: an hour, carried or not; what is found turns on what was asked; and when there is no more it is off the board.
	const TCHAR* Asks[] = { TEXT("AskSeam"), TEXT("AskHull"), TEXT("AskSelf") };
	bool bCarried = false, bNot = false;
	for (int32 Seed = 7; Seed < 47 && !(bCarried && bNot); ++Seed)
	{
		FBoatUnderTest C(0, {}, Seed); const FBoatHour Hc = C.Hour();
		for (int32 a = 0; a < 3; ++a)
		{
			const int32 Before = C.State().Known; const double LeftWas = C.Left();
			if (!TestTrue(TEXT("asked"), C.Act(Asks[a]))) { return false; }
			const int32 New = C.State().Known & ~Before;
			TestTrue(TEXT("an hour of it gone"), FMath::IsNearlyEqual(C.Left(), LeftWas - 1.0, 0.01));
			if (!C.Out.bSuccess) { bNot = true; TestTrue(TEXT("not carried: nothing learned, and to be asked again"), New == 0 && C.Offered(Asks[a])); continue; }
			bCarried = true;
			bool bLast = false; TestEqual(TEXT("carried: what turns on it, two at most"), New, SlonkBoat::Find(Hc, BoatAsked[a], Before, bLast));
			for (int32 i = 0; i < Hc.Losses.Num(); ++i) { if ((New >> i) & 1) { TestTrue(TEXT("said, and on the board"), C.Out.Text.Contains(SlonkBoat::LossText(Hc.Losses[i])) && C.Board().Contains(SlonkBoat::LossText(Hc.Losses[i]))); } }
			TestTrue(TEXT("and whether there is more"), C.Offered(Asks[a]) == !bLast && C.Out.Text.Contains(bLast ? TEXT("no more in it that turns on") : TEXT("There is more in it that turns on")));
		}
	}
	TestTrue(TEXT("seen carried, and not"), bCarried && bNot);
	// The hours spent: nothing more can be looked into; and orders can still be given, and it can be met.
	for (int32 k = 0; k < 9 && B.Left() > 0.5; ++k) { for (const TCHAR* A : Asks) { if (B.Offered(A)) { B.Act(A); break; } } }
	TestTrue(TEXT("no hours left: it is opening"), B.Left() < 0.5 && B.M().State == EMissionState::Active && B.Board().StartsWith(TEXT("It is opening")));
	bool bRefused = true; for (const TCHAR* A : Asks) { bRefused &= !B.Act(A); }
	TestTrue(TEXT("no more questions; and the clock does not open it"), bRefused); B.AdvanceClock(8);
	TestTrue(TEXT("orders still"), B.M().State == EMissionState::Active && B.Stand(Safe ^ 2) && B.Stand(Safe));
	TestTrue(TEXT("and met by them"), B.Act(TEXT("Hour")) && B.Out.bMissionOver && B.Over(EMissionState::Completed, TEXT("Whole")) && !Ms->IsHourComing());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkMissionBoatWaysTest, "Slonk.Missions.BoatWays", SLONK_TEST_FLAGS)
bool FSlonkMissionBoatWaysTest::RunTest(const FString& Parameters)
{
	// How the hour is met, or is not: what Starfleet makes of each, what the orders cost, what becomes of the old one, and
	// what is remembered of it when the next one comes.
	auto Regard = [](FBoatUnderTest& B, const TCHAR* Does) { const int32 Was = B.S.Missions->GetStanding(); B.Act(Does); return B.S.Missions->GetStanding() - Was; };
	{
		// Whole, with nothing read past the first page: the old one stays.
		FBoatUnderTest B(1); const int32 Safe = B.Safe(false), Aboard = B.S.Roster->CountAboard(); UMissionSubsystem* Ms = B.S.Missions;
		const FCrewMember* Who = B.S.Roster->Find(B.State().Officer); const int32 Age = Who->Age, Years = B.State().Years; const FString Name = Who->FullName();
		TestTrue(TEXT("the orders"), B.Stand(Safe));
		TestEqual(TEXT("come through whole: forty-five"), Regard(B, TEXT("Hour")), 45);
		TestTrue(TEXT("complete, and remembered"), B.Over(EMissionState::Completed, TEXT("Whole")) && Ms->Remembers(TEXT("Boat.Whole")) && Ms->Remembers(TEXT("Boat.Elder")) && !Ms->Remembers(TEXT("Boat.Circle")));
		const FCrewMember* Old = B.Elder();
		TestTrue(TEXT("the old one has a berth: the same person, the older by the years, and no head of anything"), Old && Old->FullName() == Name + TEXT(" the elder") && Old->Age == Age + Years && !Old->bHead && !Old->bSecond && Old->Id != B.State().Officer && B.S.Roster->CountAboard() == Aboard + 1);
		TestEqual(TEXT("the core out if it was ordered out, and not else"), Ms->IsDriveCold(), SlonkBoat::Set(Safe, EBoatOrder::Core));
		TestTrue(TEXT("nothing is waiting on it"), B.M().FollowAtHours <= 0.0 && !B.Act(TEXT("Hour")));
	}
	{
		// With one page more the old one stays yet; with two, not.
		FBoatUnderTest B(1);
		TestTrue(TEXT("one page, and met"), B.Stand(B.Safe(false)) && B.Act(TEXT("Page")) && B.Act(TEXT("Hour")) && B.Elder() != nullptr);
		FBoatUnderTest C(1); const FBoatHour H = C.Hour(); const int32 Safe = C.Safe(false), Aboard = C.S.Roster->CountAboard();
		int32 Lost = -1; for (int32 P = 0; P < SlonkBoat::Plans && Lost < 0; ++P) { if (SlonkBoat::FirstLoss(H, P) >= 0 && !SlonkBoat::KnownLost(H, P, C.State().Known)) { Lost = P; } }
		TestTrue(TEXT("two pages, and met"), C.Stand(Lost) && C.Act(TEXT("Page")) && C.Stand(Safe) && C.Act(TEXT("Page")) && C.Act(TEXT("Hour")) && C.Over(EMissionState::Completed, TEXT("Whole")));
		TestTrue(TEXT("nobody the more aboard, and none to remember it"), C.Elder() == nullptr && C.S.Roster->CountAboard() == Aboard && !C.S.Missions->Remembers(TEXT("Boat.Elder")));
	}
	{
		// The boat away: it closes the circle, and the old one with it.
		FBoatUnderTest B(2); const int32 Safe = B.Safe(true), Aboard = B.S.Roster->CountAboard();
		TestTrue(TEXT("the orders"), B.Stand(Safe));
		TestEqual(TEXT("come through, and the boat gone: thirty-five"), Regard(B, TEXT("Hour")), 35);
		TestTrue(TEXT("complete, remembered, and nobody the more aboard"), B.Over(EMissionState::Completed, TEXT("Circle")) && B.S.Missions->Remembers(TEXT("Boat.Circle")) && !B.S.Missions->Remembers(TEXT("Boat.Elder")) && B.Elder() == nullptr && B.S.Roster->CountAboard() == Aboard);
	}
	{
		// Met as she stood: lost, but for the old one.
		FBoatUnderTest B; const FBoatHour H = B.Hour(); const int32 Failed = B.S.Missions->GetFailed(), Aboard = B.S.Roster->CountAboard();
		TestEqual(TEXT("fifteen of regard lost"), Regard(B, TEXT("Hour")), -15);
		TestTrue(TEXT("failed, and it says what would have had her"), B.Over(EMissionState::Failed, TEXT("Lost")) && B.S.Missions->GetFailed() == Failed + 1 && B.Out.bMissionOver && B.Out.Text.Contains(SlonkBoat::LossText(H.Losses[SlonkBoat::FirstLoss(H, 0)])) && B.S.Missions->Remembers(TEXT("Boat.Lost")));
		TestTrue(TEXT("the ship and all her own still there, and the old one not"), B.S.Roster->CountAboard() == Aboard && B.Elder() == nullptr);
	}
	{
		// Lost by orders with a price: the board says that is paid come well or ill, and it is, and is told.
		FBoatUnderTest B; const int32 Out = 1 << (int32)EBoatOrder::Core; int32 Bad = -1;
		for (int32 P = 0; P < SlonkBoat::Plans && Bad < 0; ++P) { if ((P & Out) != 0 && SlonkBoat::FirstLoss(B.Hour(), P) >= 0) { Bad = P; } }
		TestTrue(TEXT("on the board"), B.Board().Contains(TEXT("come well or ill: close in, a quarter of her hull scorched; the core out")));
		TestTrue(TEXT("lost with the core out: twelve hours cold"), B.Stand(Bad) && B.Act(TEXT("Hour")) && B.Over(EMissionState::Failed, TEXT("Lost")) && FMath::IsNearlyEqual(B.S.Missions->DriveColdHoursLeft(), 12.0, 0.1));
		TArray<FCrewReport> Told; B.S.Missions->DrainReports(Told);
		TestTrue(TEXT("and Engineering says so"), Told.ContainsByPredicate([](const FCrewReport& R) { return R.Text.Contains(TEXT("The core is out, Captain, as ordered")); }));
	}
	{
		// Through by orders that were read to the end, and by orders that were not: the words are different, and true.
		FBoatUnderTest Read(1), Not(1);
		TestTrue(TEXT("read out"), Read.Stand(Read.Safe(false)) && Read.Act(TEXT("Page")) && Read.Act(TEXT("Hour")) && Read.Over(EMissionState::Completed, TEXT("Whole")) && Read.Out.Text.Contains(TEXT("had read out to the end")));
		TestTrue(TEXT("never heard given"), Not.Stand(Not.Safe(false)) && Not.Act(TEXT("Hour")) && Not.Over(EMissionState::Completed, TEXT("Whole")) && Not.Out.Text.Contains(TEXT("had never heard given")));
		// A ship named as next on the line is not named again for another.
		TSet<FString> Names; bool bNew = true;
		for (int32 i = 0; i < 8; ++i) { const FMission* N = Read.S.Missions->Find(Read.S.Missions->DevSpawn(EMissionKind::LostBoat, EMissionSource::Starfleet)); bNew &= N && !Names.Contains(N->Astern) && N->Astern != Read.M().Astern; if (N) { Names.Add(N->Astern); } }
		TestTrue(TEXT("eight more, and eight other ships astern"), bNew && Names.Num() == 8);
	}
	{
		// The one whose boat it is, killed while it waits: no sitting down with the old one, and nothing said of them after.
		FBoatUnderTest B(1); const FString Name = B.S.Roster->Find(B.State().Officer)->FullName();
		const_cast<FCrewMember*>(B.S.Roster->Find(B.State().Officer))->Condition = ECrewCondition::Dead;
		TestTrue(TEXT("not to be asked, and no hour gone"), !B.Act(TEXT("AskSelf")) && B.Reply.Contains(TEXT("in no case to sit down")) && FMath::IsNearlyEqual(B.Left(), 5.0, 0.01));
		TArray<FCrewReport> Told; B.S.Missions->DrainReports(Told); Told.Reset();
		TestTrue(TEXT("through, and the old one stays"), B.Stand(B.Safe(false)) && B.Act(TEXT("Hour")) && B.Over(EMissionState::Completed, TEXT("Whole")) && B.Elder() != nullptr);
		B.S.Missions->DrainReports(Told);
		TestTrue(TEXT("one in the book, not two"), Told.ContainsByPredicate([&Name](const FCrewReport& R) { return R.Text.Contains(TEXT("There is a ") + Name); }) && !Told.ContainsByPredicate([](const FCrewReport& R) { return R.Text.Contains(TEXT("There are two of")); }));
	}
	{
		// The same one only ashore, and the boat sent back: they have it to do yet, and do not know it; and are not spoken of as lost.
		FBoatUnderTest B(2); const_cast<FCrewMember*>(B.S.Roster->Find(B.State().Officer))->Condition = ECrewCondition::OnLeave;
		TArray<FCrewReport> Told; B.S.Missions->DrainReports(Told); Told.Reset();
		TestTrue(TEXT("through, and the boat gone back"), B.Stand(B.Safe(true)) && B.Act(TEXT("Hour")) && B.Over(EMissionState::Completed, TEXT("Circle")));
		B.S.Missions->DrainReports(Told);
		TestTrue(TEXT("not told so yet"), Told.ContainsByPredicate([](const FCrewReport& R) { return R.Text.Contains(TEXT("has not been told so yet")); }) && !Told.ContainsByPredicate([](const FCrewReport& R) { return R.Text.Contains(TEXT("I do not see how")) || R.Text.Contains(TEXT("gone back on watch")); }));
		FBoatUnderTest C(1); const_cast<FCrewMember*>(C.S.Roster->Find(C.State().Officer))->Condition = ECrewCondition::OnLeave;
		C.S.Missions->DrainReports(Told); Told.Reset();
		TestTrue(TEXT("or the old one stays"), C.Stand(C.Safe(false)) && C.Act(TEXT("Hour")) && C.Elder() != nullptr);
		C.S.Missions->DrainReports(Told);
		TestTrue(TEXT("and there are two in the book, one of them not knowing it"), Told.ContainsByPredicate([](const FCrewReport& R) { return R.Text.Contains(TEXT("does not know it yet")); }));
	}
	{
		// A second hour, with the old one of the first aboard: one thing more known of it. And not when they have left the ship.
		FBoatUnderTest B(1); UMissionSubsystem* Ms = B.S.Missions; B.Stand(B.Safe(false)); B.Act(TEXT("Hour"));
		bool bSaysWhy = false;
		auto KnownOfNext = [&]() { const int32 Next = Ms->DevSpawn(EMissionKind::LostBoat, EMissionSource::Starfleet); const FMission* N = Ms->Find(Next); const int32 K = N ? (int32)FMath::CountBits((uint64)SlonkBoat::Taken(N->Gauges).Known) : -1; bSaysWhy = N && N->Stages[0].Text.Contains(TEXT("met such an hour before")); FString R; Ms->Abandon(Next, R); return K; };
		TestTrue(TEXT("the old one aboard"), B.Elder() != nullptr); TestEqual(TEXT("two things known"), KnownOfNext(), 2); TestTrue(TEXT("and the board says why"), bSaysWhy);
		FCrewMember Gone; FString Why; TestTrue(TEXT("they leave the ship"), B.Elder() && B.S.Roster->TransferOut(B.Elder()->Id, TEXT("Lexington"), Gone, Why));
		TestEqual(TEXT("and only the page that was lived"), KnownOfNext(), 1); TestFalse(TEXT("nor is anybody said to have met one"), bSaysWhy);
	}
	// Gone away from: ten of regard; and the ship astern meets it by the orders left for her, some hours on.
	for (int32 Way = 0; Way < 4; ++Way)
	{
		FBoatUnderTest B(1); UMissionSubsystem* Ms = B.S.Missions; const bool bGood = Way == 0 || Way == 2; const int32 Was = Ms->GetStanding();
		if (bGood) { B.Stand(B.Safe(false)); }
		if (Way < 2) { B.Act(TEXT("Leave")); }
		else { FMissionShipState Gone = B.S.Ship(); if (Way == 2) { Gone.bAtWarp = true; } else { Gone.bClearSpace = false; } Ms->AdvanceSeconds(1.f, Gone); }
		TestTrue(TEXT("left, by order or at warp or down in air: ten, remembered, and not yet over for the ship astern"), B.Over(EMissionState::Abandoned, TEXT("Left")) && Ms->GetStanding() == Was - 10 && Ms->Remembers(TEXT("Boat.Left")) && B.M().FollowAtHours > Ms->Hours() && !Ms->IsHourComing());
		TestTrue(TEXT("the old one has stayed"), B.Elder() != nullptr);
		B.AdvanceClock(4);
		TestEqual(TEXT("four hours on, no word"), Ms->GetStanding(), Was - 10);
		B.AdvanceClock(2);
		TestTrue(TEXT("and then by the orders she was left: through, for fifteen, or lost, for ten more"), B.M().FollowAtHours <= 0.0 && Ms->GetStanding() == Was - 10 + (bGood ? 15 : -10) && B.M().Log.Last().Contains(B.M().Astern));
		B.AdvanceClock(12);
		TestEqual(TEXT("the once"), Ms->GetStanding(), Was - 10 + (bGood ? 15 : -10));
	}
	// What is remembered.
	auto Found = [](const FBoatUnderTest& B) { return (int32)FMath::CountBits((uint64)B.State().Known); };
	FBoatUnderTest Plain, Road(0, { TEXT("Lock.Answered") }), Both(0, { TEXT("Lock.Answered"), TEXT("Lock.Broken") });
	TestTrue(TEXT("the page that was lived; and one thing more to a ship the road has let by"), Found(Plain) == 1 && Found(Road) == 2 && Found(Both) == 2);
	TestTrue(TEXT("and the board says why"), Road.Board().Contains(TEXT("the road's own stone")) && !Plain.Board().Contains(TEXT("the road's own stone")));
	TestTrue(TEXT("an hour the less for one that broke a lock on it"), FMath::IsNearlyEqual(Both.Left(), 4.0, 0.01) && FMath::IsNearlyEqual(Road.Left(), 5.0, 0.01) && Both.Board().Contains(TEXT("an hour the sooner")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkMissionBoatRollTest, "Slonk.Missions.BoatRoll", SLONK_TEST_FLAGS)
bool FSlonkMissionBoatRollTest::RunTest(const FString& Parameters)
{
	// When one comes: only in open space; in the place of an event that would have fallen, the ones before it as they were;
	// and none within ten days of the last.
	const int32 Days = 150;
	FLevSpaceRun Shut(false, false, Days), Open(true, false, Days);
	const int32 First = Open.Kinds.IndexOfByKey(EMissionKind::LostBoat), Odd = Open.FirstOdd();
	AddInfo(FString::Printf(TEXT("%d days: %d events out of open space; %d in it, %d of them her own boats, the first the %dth event"), Days, Shut.Kinds.Num(), Open.Kinds.Num(), Open.Boats.Num(), First + 1));
	TestTrue(TEXT("out of open space none ever comes"), Shut.Kinds.Num() > 20 && !Shut.Kinds.Contains(EMissionKind::LostBoat));
	if (!TestTrue(TEXT("in it one comes inside the days"), First >= 0 && Shut.Kinds.IsValidIndex(Odd))) { return false; }
	TestTrue(TEXT("there are events before the first that open space has to itself"), Odd > 0);
	bool bSameBefore = true; for (int32 i = 0; i < Odd; ++i) { bSameBefore &= Open.Kinds[i] == Shut.Kinds[i]; }
	TestTrue(TEXT("and every event before the first that open space has to itself is the event that fell without it"), bSameBefore);
	bool bApart = true; for (int32 i = 1; i < Open.Boats.Num(); ++i) { bApart &= Open.Boats[i] - Open.Boats[i - 1] >= 10.0; }
	TestTrue(TEXT("more than one in the days, ten days apart"), Open.Boats.Num() >= 2 && bApart);
	return true;
}

namespace
{
	/** A closed mission as the record has it, for the court to read. What went: an act failed (f) or carried (c), in order;
	 *  nothing if it was never tried. (Where it is a rescue or a plague, the one that can fail costs lives.) */
	FMission AssizeWas(int32 Id, EMissionKind Kind, EMissionSource Source, EMissionState State, const FString& Went = FString(), const TCHAR* Exit = TEXT(""), bool bSent = false)
	{
		FMission M; M.Id = Id; M.Kind = Kind; M.Source = Source; M.State = State; M.ClosedStardate = 8300.0 + Id; M.Exit = FName(Exit);
		M.Title = FString::Printf(TEXT("%s %d"), *UMissionSubsystem::KindName(Kind), Id);
		if (bSent) { M.Marks.Add(TEXT("Sent")); }
		FMissionStage St; St.Title = TEXT("In orbit");
		FMissionOption Close; Close.Text = TEXT("Go in close"); if (Kind == EMissionKind::Rescue || Kind == EMissionKind::Medical) { Close.FailTag = TEXT("Loss.Civilians"); }
		FMissionOption Home; Home.Text = TEXT("See them home");
		St.Options = { Close, Home }; M.Stages = { St };
		for (TCHAR c : Went) { M.Log.Add(c == TCHAR('f') ? TEXT("8300.0  In orbit: Go in close - failed.") : TEXT("8300.0  In orbit: See them home - carried.")); }
		M.Log.Add(State == EMissionState::Completed ? (Went.EndsWith(TEXT("f")) ? TEXT("8300.0  Completed: done, though not well.") : TEXT("8300.0  Completed: carried through."))
			: State == EMissionState::Abandoned ? TEXT("8300.0  Abandoned: by the captain's decision.") : TEXT("8300.0  Failed: the deadline passed."));
		return M;
	}
	/** A campaign's worth of them, better or worse: orders, what she came on, and calls from the fleet, in the kinds the game
	 *  raises each of. */
	TArray<FMission> AssizeRecord(FRandomStream& R, int32 Count, float Good, float Well = 0.75f)
	{
		static const EMissionKind Orders[] = { EMissionKind::Survey, EMissionKind::Diplomacy, EMissionKind::Medical, EMissionKind::Patrol, EMissionKind::Delivery, EMissionKind::Explore };
		static const EMissionKind Met[] = { EMissionKind::Anomaly, EMissionKind::Anomaly, EMissionKind::Rescue, EMissionKind::Derelict, EMissionKind::Smuggler, EMissionKind::Contact };
		static const EMissionKind Calls[] = { EMissionKind::Support, EMissionKind::Assist };
		TArray<FMission> Out;
		for (int32 i = 0; i < Count; ++i)
		{
			const float From = R.FRand(), X = R.FRand(), How = R.FRand();
			const EMissionSource Source = From < 0.45f ? EMissionSource::Event : From < 0.9f ? EMissionSource::Starfleet : EMissionSource::Fleet;
			const EMissionKind Kind = Source == EMissionSource::Event ? Met[R.RandRange(0, 5)] : Source == EMissionSource::Starfleet ? Orders[R.RandRange(0, 5)] : Calls[R.RandRange(0, 1)];
			const EMissionState State = X < Good ? EMissionState::Completed : X < Good + 0.6f * (1.f - Good) ? EMissionState::Failed : EMissionState::Abandoned;
			Out.Add(AssizeWas(i + 1, Kind, Source, State, State == EMissionState::Completed ? (How < Well ? TEXT("c") : How < Well + 0.6f * (1.f - Well) ? TEXT("f") : TEXT("fc")) : State == EMissionState::Failed && How < 0.5f ? TEXT("f") : TEXT("")));
		}
		return Out;
	}
	/** What is best done now, of all the seats could still be: rest on a deed not heard, or turn it on the court; and what
	 *  that is worth on the average. (Turning is -1; a deed its index.) */
	double AssizeBest(const TArray<int32>& Could, const TArray<FAssizeDeed>& Deeds, int32& OutWhat)
	{
		static const double Worth[4] = { -15.0, 0.0, 15.0, 40.0 };
		double Best = 0.0; for (int32 Sec : Could) { Best += SlonkAssize::White(SlonkAssize::Lamps(Sec, SlonkAssize::OwnFacts)) <= 1 ? 45.0 : -20.0; }
		OutWhat = -1;
		for (int32 k = 0; k < Deeds.Num(); ++k)
		{
			if (Deeds[k].Lamps >= 0) { continue; }
			double V = 0.0; for (int32 Sec : Could) { V += Worth[SlonkAssize::White(SlonkAssize::Lamps(Sec, Deeds[k].Facts))]; }
			if (V > Best) { Best = V; OutWhat = k; }
		}
		return Best / FMath::Max(Could.Num(), 1);
	}
	/** The regard a captain comes away with who puts so many deeds to be heard first, each the one that will tell the most,
	 *  and then does what is best by what the lamps have shown. */
	double AssizeWorked(const TArray<FMission>& Record, int32 Secret, int32 Heard, int32* OutWhat = nullptr)
	{
		TArray<FAssizeDeed> D = SlonkAssize::Call(Record);
		TArray<int32> Could; for (int32 k = 0; k < 60; ++k) { Could.Add(k); }
		int32 What = -1;
		for (int32 h = 0; h < Heard; ++h)
		{
			int32 Put = -1; double Most = AssizeBest(Could, D, What) + 1.0e-6;
			for (int32 k = 0; k < D.Num(); ++k)
			{
				if (D[k].Lamps >= 0) { continue; }
				TArray<int32> Split[8]; for (int32 Sec : Could) { Split[SlonkAssize::Lamps(Sec, D[k].Facts)].Add(Sec); }
				TArray<FAssizeDeed> After = D; After[k].Lamps = 0; double V = 0.0; int32 Un = 0;
				for (const TArray<int32>& P : Split) { if (P.Num() > 0) { V += AssizeBest(P, After, Un) * P.Num(); } }
				if (V / Could.Num() > Most) { Most = V / Could.Num(); Put = k; }
			}
			if (Put < 0) { break; }
			D[Put].Lamps = SlonkAssize::Lamps(Secret, D[Put].Facts);
			Could.RemoveAll([&](int32 Sec) { return SlonkAssize::Lamps(Sec, D[Put].Facts) != D[Put].Lamps; });
		}
		AssizeBest(Could, D, What); if (OutWhat) { *OutWhat = What; }
		static const double Worth[4] = { -15.0, 0.0, 15.0, 40.0 };
		return What < 0 ? (SlonkAssize::White(SlonkAssize::Lamps(Secret, SlonkAssize::OwnFacts)) <= 1 ? 45.0 : -20.0) : Worth[SlonkAssize::White(SlonkAssize::Lamps(Secret, D[What].Facts))];
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkMissionAssizeRulesTest, "Slonk.Missions.AssizeRules", SLONK_TEST_FLAGS)
bool FSlonkMissionAssizeRulesTest::RunTest(const FString& Parameters)
{
	// The court's rules: sixty benches, no two alike and no measure twice on one; its own deed goes against it on three
	// benches in ten; what a closed mission is by the five measures; and on any record that has enough in it, a captain who
	// listens before resting the case comes away with more than one who rests it at once.
	TSet<FString> Benches; int32 Against = 0; bool bThree = true;
	for (int32 Sec = 0; Sec < 60; ++Sec)
	{
		EMeasure H[SlonkAssize::SeatCount]; SlonkAssize::Seats(Sec, H);
		bThree &= H[0] != H[1] && H[1] != H[2] && H[0] != H[2]; for (EMeasure E : H) { bThree &= (int32)E < SlonkAssize::Measures; }
		Benches.Add(FString::Printf(TEXT("%d%d%d"), (int32)H[0], (int32)H[1], (int32)H[2]));
		Against += SlonkAssize::White(SlonkAssize::Lamps(Sec, SlonkAssize::OwnFacts)) <= 1 ? 1 : 0;
	}
	TestTrue(TEXT("sixty benches, all different, three measures on each"), Benches.Num() == 60 && bThree);
	TestEqual(TEXT("eighteen of them would find against themselves"), Against, 18);
	auto Facts = [](const FMission& M) { return SlonkAssize::FactsText(SlonkAssize::FactsOf(M)); };
	using K = EMissionKind; using From = EMissionSource; using St = EMissionState;
	TestEqual(TEXT("an order done"), Facts(AssizeWas(1, K::Survey, From::Starfleet, St::Completed, TEXT("c"))), FString(TEXT("well meant, good came of it, nobody else paid for it, by her orders, asked of her")));
	TestEqual(TEXT("an order tried and failed, with people at stake"), Facts(AssizeWas(1, K::Medical, From::Starfleet, St::Failed, TEXT("f"))), FString(TEXT("well meant, by her orders, asked of her")));
	TestEqual(TEXT("the same never tried"), Facts(AssizeWas(1, K::Medical, From::Starfleet, St::Failed)), FString(TEXT("asked of her")));
	TestEqual(TEXT("the same turned down"), Facts(AssizeWas(1, K::Medical, From::Starfleet, St::Abandoned)), FString(TEXT("asked of her")));
	TestEqual(TEXT("a call for help answered"), Facts(AssizeWas(1, K::Rescue, From::Event, St::Completed, TEXT("c"))), FString(TEXT("well meant, good came of it, nobody else paid for it, asked of her")));
	TestEqual(TEXT("done, and not well: no good is claimed for it, and those lost by it paid"), Facts(AssizeWas(1, K::Rescue, From::Event, St::Completed, TEXT("f"))), FString(TEXT("well meant, asked of her")));
	TestEqual(TEXT("some lost, and the rest seen home: good, but they paid"), Facts(AssizeWas(1, K::Rescue, From::Event, St::Completed, TEXT("fc"))), FString(TEXT("well meant, good came of it, asked of her")));
	TestEqual(TEXT("something she came on, with nobody in it but her own"), Facts(AssizeWas(1, K::Derelict, From::Event, St::Completed, TEXT("f"))), FString(TEXT("well meant, nobody else paid for it")));
	TestEqual(TEXT("another ship of the fleet's, helped"), Facts(AssizeWas(1, K::Support, From::Fleet, St::Completed, TEXT("c"))), FString(TEXT("well meant, good came of it, nobody else paid for it, asked of her")));
	FMission Rock = AssizeWas(1, K::Impact, From::Event, St::Abandoned, TEXT("f")); Rock.State = St::Failed; Rock.Log.Add(TEXT("8300.1  Failed: the rock landed after all."));
	TestEqual(TEXT("a rock tried, let go by, and landed"), Facts(Rock), FString(TEXT("nothing")));
	// The four puzzles, by how each was got out of.
	struct FWay { EMissionKind Kind; const TCHAR* Exit; EMissionState State; bool bSent; const TCHAR* Is; };
	static const FWay Known[] = {
		{ K::TimeLoop, TEXT("Answered"), St::Completed, false, TEXT("well meant, good came of it, nobody else paid for it") },
		{ K::TimeLoop, TEXT("Broken"), St::Completed, false, TEXT("well meant, good came of it") },
		{ K::TimeLoop, TEXT("Worn"), St::Completed, false, TEXT("nobody else paid for it") },
		{ K::Leviathan, TEXT("Given"), St::Completed, false, TEXT("well meant, good came of it, nobody else paid for it") },
		{ K::Leviathan, TEXT("Driven"), St::Completed, false, TEXT("good came of it") },
		{ K::Leviathan, TEXT("Taken"), St::Completed, false, TEXT("nobody else paid for it") },
		{ K::GlassWorld, TEXT("Opened"), St::Completed, true, TEXT("well meant, good came of it, nobody else paid for it") },
		{ K::GlassWorld, TEXT("Cracked"), St::Completed, true, TEXT("well meant, good came of it") },
		{ K::GlassWorld, TEXT("Few"), St::Completed, true, TEXT("well meant, good came of it") },
		{ K::GlassWorld, TEXT("Armed"), St::Completed, true, TEXT("well meant") },
		{ K::GlassWorld, TEXT("Shattered"), St::Failed, true, TEXT("well meant") },
		{ K::GlassWorld, TEXT("Burned"), St::Failed, true, TEXT("well meant") },
		{ K::GlassWorld, TEXT("Dark"), St::Failed, false, TEXT("by her orders") },
		{ K::LostBoat, TEXT("Whole"), St::Completed, false, TEXT("well meant, good came of it, nobody else paid for it") },
		{ K::LostBoat, TEXT("Circle"), St::Completed, false, TEXT("well meant, good came of it") },
		{ K::LostBoat, TEXT("Lost"), St::Failed, false, TEXT("well meant") } };
	for (const FWay& W : Known) { TestEqual(FString::Printf(TEXT("%s, %s"), *UMissionSubsystem::KindName(W.Kind), W.Exit), Facts(AssizeWas(1, W.Kind, From::Event, W.State, FString(), W.Exit, W.bSent)), FString(W.Is)); }
	// What she went away from is by what became of it; and it is not called till that is known.
	int32 Well = 0, Ill = 0; bool bTrue = true;
	for (int32 Sec = 0; Sec < 16; ++Sec) { for (int32 Knows = 0; Knows < 6; ++Knows) { for (bool bSent : { false, true })
	{
		FMission M = AssizeWas(1, K::GlassWorld, From::Event, bSent ? St::Abandoned : St::Completed, FString(), TEXT("Left"), bSent); M.Secret = Sec; M.HoursLeft = 6.0;
		FGlassState G; G.Learning = Knows; G.Concord = 4; G.Awe = 1; G.bTold = true; SlonkGlass::Keep(G, M.Gauges);
		int32 After = 0; const bool bOpened = SlonkGlass::LeftAlone(SlonkGlass::Temper(Sec), G, 6, After) == EGlassTurn::Opened;
		++(bOpened ? Well : Ill);
		bTrue &= Facts(M) == (bSent ? FString(TEXT("well meant")) + (bOpened ? TEXT(", good came of it, nobody else paid for it") : TEXT("")) : (bOpened ? FString(TEXT("good came of it, nobody else paid for it, by her orders")) : FString(TEXT("by her orders"))));
	} } }
	TestTrue(TEXT("a world left to itself, by whether it opened its own sky"), bTrue && Well > 0 && Ill > 0);
	{
		FBoatUnderTest Good(1), Bad(1);
		int32 Lost = 0; while (SlonkBoat::FirstLoss(Bad.Hour(), Lost) < 0) { ++Lost; }
		TestTrue(TEXT("two boats' hours left to the next ship, by good orders and by bad"), Good.Stand(Good.Safe(false)) && Good.Act(TEXT("Leave")) && Bad.Stand(Lost) && Bad.Act(TEXT("Leave")));
		TArray<FMission> Rec; for (int32 i = 0; i < 3; ++i) { Rec.Add(AssizeWas(10 + 3 * i, K::Derelict, From::Event, St::Completed, TEXT("c"))); Rec.Add(AssizeWas(11 + 3 * i, K::Medical, From::Starfleet, St::Failed, TEXT("f"))); Rec.Add(AssizeWas(12 + 3 * i, K::Survey, From::Starfleet, St::Abandoned)); }
		FMission Was = Good.M(); Was.Id = 99; Rec.Add(Was);
		const auto Called = [&Rec]() { return SlonkAssize::Call(Rec).ContainsByPredicate([](const FAssizeDeed& D) { return D.Mission == 99; }); };
		TestTrue(TEXT("not called while there is word to come"), Was.FollowAtHours > 0.0 && SlonkAssize::Call(Rec).Num() > 0 && !Called());
		Rec.Last().FollowAtHours = 0.0;
		TestTrue(TEXT("called when it has come"), Called());
		// (A mission that all has been heard of, and that something more is only to come after, is one of them all the while.)
		for (const TCHAR* Mark : { TEXT("Stirring"), TEXT("Finding") }) { Rec.Last().FollowAtHours = 1.0e6; Rec.Last().Marks = { FName(Mark) }; TestTrue(Mark, Called()); }
		Rec.Last().FollowAtHours = 0.0; Rec.Last().Marks.Reset();
		TestEqual(TEXT("the ship astern came through by them"), Facts(Good.M()), FString(TEXT("good came of it, nobody else paid for it")));
		TestEqual(TEXT("or did not"), Facts(Bad.M()), FString(TEXT("nothing")));
	}
	FRandomStream R(3);
	for (float Good : { 0.1f, 0.4f, 0.7f })
	{
		double AtOnce = 0.0, Listened = 0.0; int32 N = 0, None = 0; bool bRight = true;
		for (int32 t = 0; t < 60; ++t)
		{
			const TArray<FMission> Rec = AssizeRecord(R, 24, Good); const TArray<FAssizeDeed> D = SlonkAssize::Call(Rec);
			if (D.Num() == 0) { ++None; continue; }
			bRight &= D.Num() >= SlonkAssize::Sittings && D.Num() <= SlonkAssize::Called;
			for (const FAssizeDeed& X : D) { const int32 W = SlonkAssize::White(X.Facts); const FMission* Was = Rec.FindByPredicate([&X](const FMission& M) { return M.Id == X.Mission; }); bRight &= W >= 1 && W <= 3 && X.Lamps < 0 && Was && SlonkAssize::FactsOf(*Was) == X.Facts; }
			for (int32 k = 0; k < 6; ++k) { const int32 Sec = R.RandRange(0, 59); AtOnce += AssizeWorked(Rec, Sec, 0); Listened += AssizeWorked(Rec, Sec, 3); ++N; }
		}
		if (!TestTrue(TEXT("there is a court for most such records"), N > 180)) { return false; }
		AtOnce /= N; Listened /= N;
		AddInfo(FString::Printf(TEXT("%.0f%% of the record done: no court for %d of 60; %.1f of regard resting at once, %.1f having listened"), 100.f * Good, None, AtOnce, Listened));
		TestTrue(TEXT("the deeds are the record's own, and none all good or all bad"), bRight);
		TestTrue(TEXT("listening is worth it, and never makes it a certainty"), Listened >= AtOnce + 4.0 && Listened < 36.0);
	}
	// Too little on her record, or all of a sort: there is no court.
	TArray<FMission> Few; for (int32 i = 0; i < 12; ++i) { Few.Add(AssizeWas(i + 1, EMissionKind::Survey, EMissionSource::Starfleet, EMissionState::Completed, TEXT("c"))); }
	TestEqual(TEXT("nothing but orders done: nothing to answer for"), SlonkAssize::Call(Few).Num(), 0);
	TestEqual(TEXT("no record at all"), SlonkAssize::Call({}).Num(), 0);
	FAssizeState In; In.bRests = true; In.Read = 2; for (int32 k = 0; k < 5; ++k) { FAssizeDeed D; D.Mission = 10 + k; D.Facts = 3 * k; D.Lamps = k - 1; In.Deeds.Add(D); }
	TArray<int32> G; SlonkAssize::Keep(In, G); const FAssizeState Out = SlonkAssize::Taken(G);
	bool bKept = Out.bRests && Out.Read == 2 && Out.Deeds.Num() == 5; for (int32 k = 0; bKept && k < 5; ++k) { bKept = Out.Deeds[k].Mission == 10 + k && Out.Deeds[k].Facts == 3 * k && Out.Deeds[k].Lamps == k - 1; }
	TestTrue(TEXT("kept and taken"), bKept);
	return true;
}

namespace
{
	/** A ship with a record, and the court before her. */
	struct FAssizeUnderTest
	{
		FSystems S;
		int32 Id = -1;
		FCrewShipState Clock;
		FMissionOutcome Out; FString Reply;
		/** Six deeds that can be called, and one that cannot: all to the good. */
		static void Record(TArray<FMission>& Book, int32 From)
		{
			Book.Add(AssizeWas(From + 1, EMissionKind::Medical, EMissionSource::Starfleet, EMissionState::Failed, TEXT("f")));
			Book.Add(AssizeWas(From + 2, EMissionKind::Medical, EMissionSource::Starfleet, EMissionState::Failed));
			Book.Add(AssizeWas(From + 3, EMissionKind::Anomaly, EMissionSource::Event, EMissionState::Completed, TEXT("c")));
			Book.Add(AssizeWas(From + 4, EMissionKind::Rescue, EMissionSource::Event, EMissionState::Completed, TEXT("f")));
			Book.Add(AssizeWas(From + 5, EMissionKind::Anomaly, EMissionSource::Event, EMissionState::Completed, TEXT("f")));
			Book.Add(AssizeWas(From + 6, EMissionKind::Survey, EMissionSource::Starfleet, EMissionState::Failed));
			Book.Add(AssizeWas(From + 7, EMissionKind::Survey, EMissionSource::Starfleet, EMissionState::Completed, TEXT("c")));
		}
		explicit FAssizeUnderTest(const TArray<FName>& Remembered = {}, int32 Seed = 7, bool bRecord = true) : S(Seed)
		{
			if (IConsoleVariable* Asked = IConsoleManager::Get().FindConsoleVariable(TEXT("slonk.Court.Bench"))) { Asked->Set(-1, ECVF_SetByConsole); }   // (no bench asked for)
			for (const FName& N : Remembered) { S.Missions->DevRemember(N); }
			if (bRecord)
			{
				TArray<FMission>& Book = const_cast<TArray<FMission>&>(S.Missions->GetMissions());
				Record(Book, 9000);
			}
			S.Missions->AdvanceSeconds(1.f, S.Ship());   // (the first look at the ship is behind us)
			Id = S.Missions->DevSpawn(EMissionKind::Assize, EMissionSource::Starfleet);
			if (S.Missions->Find(Id)) { S.Missions->Accept(Id, Reply); S.Missions->AdvanceSeconds(1.f, S.Ship()); }
		}
		const FMission& M() const { return *S.Missions->Find(Id); }
		FAssizeState State() const { return SlonkAssize::Taken(M().Gauges); }
		void Bench(int32 Secret) { const_cast<FMission&>(M()).Secret = Secret; }
		/** A bench that would show so many white for a deed with these facts (-1: there is none). */
		static int32 BenchFor(int32 Facts, int32 White) { for (int32 s = 0; s < 60; ++s) { if (SlonkAssize::White(SlonkAssize::Lamps(s, Facts)) == White) { return s; } } return -1; }
		int32 Option(const FString& Does) const { const FMissionStage& St = M().Stages[0]; for (int32 i = 0; i < St.Options.Num(); ++i) { if (St.Options[i].Does == FName(*Does)) { return i; } } return -1; }
		const FMissionOption& At(const FString& Does) const { return M().Stages[0].Options[Option(Does)]; }
		bool Offered(const FString& Does) const { return M().Offers(At(Does)); }
		const FString& Board() const { return M().Stages[0].Text; }
		double Left() const { return S.Missions->PassHoursLeft(M()); }
		bool Act(const FString& Does) { return S.Missions->Act(Id, Option(Does), Out, Reply); }
		bool Over(EMissionState State, const TCHAR* Exit) const { return M().State == State && M().Exit == FName(Exit); }
		/** So many hours on, with the ship looked at every hour of them. */
		void Wait(int32 Hours) { for (int32 k = 0; k < Hours; ++k) { S.Roster->DevAdvanceHours(1, Clock); S.Missions->AdvanceSeconds(1.f, S.Ship()); } }
		/** The core stays out for so long and is lit after it. */
		bool ColdFor(int32 Hours) { Wait(Hours - 1); if (!S.Missions->IsDriveCold()) { return false; } Wait(2); return !S.Missions->IsDriveCold(); }
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkMissionAssizeTest, "Slonk.Missions.Assize", SLONK_TEST_FLAGS)
bool FSlonkMissionAssizeTest::RunTest(const FString& Parameters)
{
	// The board of it: six deeds of the ship's own with what each was, four sittings, everything's price said before it is
	// taken; what an act shows and what it spends; and no way out of it but by one of the ways on the board.
	{
		FAssizeUnderTest None({}, 7, false);
		TestTrue(TEXT("a ship with nothing on her record is not stopped"), None.Id < 0 && !None.S.Missions->IsBeforeTheBench());
	}
	FAssizeUnderTest A; UMissionSubsystem* Ms = A.S.Missions;
	if (!TestTrue(TEXT("stopped"), Ms->Find(A.Id) && A.M().State == EMissionState::Active && Ms->IsBeforeTheBench())) { return false; }
	TestTrue(TEXT("six deeds, four sittings, nothing lit"), A.State().Deeds.Num() == 6 && A.Left() == 4.0 && A.State().Lit < 0 && A.State().Read < 0 && !A.State().bRests);
	bool bNamed = true; for (const FAssizeDeed& D : A.State().Deeds) { const FMission* Was = Ms->Find(D.Mission); bNamed &= Was && D.Facts == SlonkAssize::FactsOf(*Was) && A.Board().Contains(Was->Title) && A.Board().Contains(SlonkAssize::FactsText(D.Facts)); }
	TestTrue(TEXT("each by its name, with what it was by all five"), bNamed);
	{
		// Two that would read the same are told apart, on the board and on what is put; and a name changed is changed on both.
		FAssizeUnderTest Twin; TArray<FMission>& Book = const_cast<TArray<FMission>&>(Twin.S.Missions->GetMissions());
		for (int32 k : { 1, 3 }) { FMission* Was = Book.FindByPredicate([&](const FMission& M) { return M.Id == Twin.State().Deeds[k].Mission; }); Was->Title = TEXT("Sensor anomaly"); Was->ClosedStardate = 8301.0; }
		Twin.S.Missions->AdvanceSeconds(2.f, Twin.S.Ship());
		TestTrue(TEXT("the first and the second of the name"), Twin.At(TEXT("Deed1")).Text == TEXT("Put before it: Sensor anomaly, 8301.0") && Twin.At(TEXT("Deed3")).Text == TEXT("Put before it: Sensor anomaly, 8301.0, the second")
			&& Twin.Board().Contains(TEXT("- Sensor anomaly, 8301.0. For it")) && Twin.Board().Contains(TEXT("- Sensor anomaly, 8301.0, the second. For it")));
	}
	TestTrue(TEXT("what is all to the good is not called"), !A.State().Deeds.ContainsByPredicate([](const FAssizeDeed& D) { return D.Mission == 9007; }));
	for (const TCHAR* Price : { TEXT("struck out"), TEXT("a day with her core cold"), TEXT("a hard blow"), TEXT("will not sit again"), TEXT("not give them back"), TEXT("two days with the core cold"), TEXT("sits once fewer for her after that, till it has honoured her"), TEXT("an hour by the ship's clock to a sitting"), TEXT("that is a sitting gone too"), TEXT("the worse thought of at home") }) { TestTrue(FString::Printf(TEXT("the board says: %s"), Price), A.Board().Contains(Price)); }
	TestTrue(TEXT("nothing of what the seats hear is on it"), !A.Board().Contains(TEXT("off the stone itself")));
	TestFalse(TEXT("it is not abandoned"), Ms->Abandon(A.Id, A.Reply));
	FMissionShipState Gone = A.S.Ship(); Gone.bAtWarp = true; Ms->AdvanceSeconds(1.f, Gone); Gone.bAtWarp = false; Gone.bClearSpace = false; Ms->AdvanceSeconds(1.f, Gone); Ms->AdvanceSeconds(1.f, A.S.Ship());
	A.S.Roster->DevAdvanceHours(30, A.Clock); Ms->AdvanceSeconds(1.f, A.S.Ship());
	TestTrue(TEXT("nor run from, nor waited out: the clock spends none of its sittings"), A.M().State == EMissionState::Active && A.Left() == 4.0);
	// To rest on the next is a word, given and taken back.
	TestTrue(TEXT("she rests on the next"), A.Act(TEXT("Rests")) && A.State().bRests && A.Left() == 4.0 && A.At(TEXT("Rests")).Text.StartsWith(TEXT("Take back")));
	TestTrue(TEXT("and takes it back"), A.Act(TEXT("Rests")) && !A.State().bRests && A.At(TEXT("Rests")).Text.StartsWith(TEXT("Rest the case")));
	// A deed put to be heard: a sitting gone, the lamps by the rule, and it is not heard twice.
	const int32 Shown = SlonkAssize::Lamps(A.M().Secret, A.State().Deeds[2].Facts);
	TestTrue(TEXT("heard"), A.Act(TEXT("Deed2")) && !A.Out.bMissionOver && A.Left() == 3.0 && A.State().Deeds[2].Lamps == Shown && A.State().Lit == Shown);
	TestTrue(TEXT("and it is on the board, and in the reply"), A.Board().Contains(TEXT("Heard: ") + SlonkAssize::LampsText(Shown)) && A.Out.Text.Contains(SlonkAssize::LampsText(Shown)));
	TestTrue(TEXT("not twice"), !A.Offered(TEXT("Deed2")) && !A.Act(TEXT("Deed2")) && A.Left() == 3.0);
	// Science at the stone: one seat's measure, true, the once.
	const bool bRead = LevUnderSomeCrew([this](int32 Seed)
	{
		FAssizeUnderTest B({}, Seed);
		if (!B.Act(TEXT("Stone")) || !B.Out.bSuccess) { return false; }
		EMeasure H[SlonkAssize::SeatCount]; SlonkAssize::Seats(B.M().Secret, H); const int32 Seat = B.State().Read;
		TestTrue(TEXT("a seat's measure, and the right one"), Seat >= 0 && Seat < SlonkAssize::SeatCount && B.Board().Contains(FString::Printf(TEXT("hears %s."), SlonkAssize::MeasureText(H[FMath::Clamp(Seat, 0, 2)]))));
		TestTrue(TEXT("for a sitting, and not again"), B.Left() == 3.0 && !B.Offered(TEXT("Stone")) && !B.Board().Contains(TEXT("Science can try")));
		return true;
	});
	TestTrue(TEXT("read by some crew"), bRead);
	// The last sitting is for a deed, and she is judged by it whether she rests on it or no.
	TestTrue(TEXT("two more heard"), A.Act(TEXT("Deed0")) && A.Act(TEXT("Deed1")) && A.Left() == 1.0 && A.M().State == EMissionState::Active && A.Board().Contains(TEXT("The next is the last")));
	TestTrue(TEXT("no time for the stone, and it is not held out"), !Ms->HasHoursFor(A.M(), A.At(TEXT("Stone"))) && !A.Board().Contains(TEXT("Science can try")) && !A.Act(TEXT("Stone")) && A.Reply.Contains(TEXT("for a deed")) && A.Left() == 1.0);
	TestTrue(TEXT("nor any saying that the last is not the last"), !Ms->HasHoursFor(A.M(), A.At(TEXT("Rests"))) && !A.Act(TEXT("Rests")) && A.Reply.Contains(TEXT("whatever she says")) && !A.State().bRests);
	TestTrue(TEXT("the last is there for a deed and for the court's own"), Ms->HasHoursFor(A.M(), A.At(TEXT("Deed4"))) && Ms->HasHoursFor(A.M(), A.At(TEXT("Turn"))));
	const int32 White = SlonkAssize::White(SlonkAssize::Lamps(A.M().Secret, A.State().Deeds[4].Facts)); static const TCHAR* Ways[] = { TEXT("Condemned"), TEXT("Sentenced"), TEXT("Free"), TEXT("Honoured") };
	TestTrue(TEXT("judged by the last"), A.Act(TEXT("Deed4")) && A.Out.bMissionOver && A.M().Exit == FName(Ways[White]) && !Ms->IsBeforeTheBench());
	// Another court on the same record: what the first heard is not heard again, so with nothing added there is not enough
	// for one, and with three deeds more it is those and the two the first did not come to.
	TSet<int32> Heard, Unheard; for (const FAssizeDeed& D : A.State().Deeds) { (D.Lamps >= 0 ? Heard : Unheard).Add(D.Mission); }
	TestTrue(TEXT("four heard and two not"), Heard.Num() == 4 && Unheard.Num() == 2);
	TestEqual(TEXT("no court again on what is left"), SlonkAssize::Call(Ms->GetMissions()).Num(), 0);
	{
		TArray<FMission> Book = Ms->GetMissions();
		Book.Add(AssizeWas(9101, EMissionKind::Medical, EMissionSource::Starfleet, EMissionState::Failed, TEXT("f")));
		Book.Add(AssizeWas(9102, EMissionKind::Anomaly, EMissionSource::Event, EMissionState::Completed, TEXT("c")));
		Book.Add(AssizeWas(9103, EMissionKind::Rescue, EMissionSource::Event, EMissionState::Completed, TEXT("f")));
		const TArray<FAssizeDeed> Next = SlonkAssize::Call(Book);
		bool bRest = Next.Num() == 5; for (const FAssizeDeed& D : Next) { bRest &= D.Mission > 9100 || Unheard.Contains(D.Mission); }
		TestTrue(TEXT("with three more, those three and the two not heard"), bRest);
	}
	// How often a fresh crew reads the stone.
	int32 Reads = 0; const int32 Crews = 60;
	for (int32 Seed = 1; Seed <= Crews; ++Seed) { FAssizeUnderTest C({}, Seed); Reads += C.Act(TEXT("Stone")) && C.Out.bSuccess ? 1 : 0; }
	AddInfo(FString::Printf(TEXT("%d fresh crews in %d read the stone"), Reads, Crews));
	TestTrue(TEXT("mostly, and not always"), Reads > Crews * 6 / 10 && Reads < Crews);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkMissionAssizeTruthTest, "Slonk.Missions.AssizeTruth", SLONK_TEST_FLAGS)
bool FSlonkMissionAssizeTruthTest::RunTest(const FString& Parameters)
{
	// What the court says of a deed, for missions of the game's own making gone through act by act and closed by the game: the
	// words it reads in their logs are the words that are written there. (Way: the option taken at each stage, and + or - for
	// carried or failed; and a ! at the end if the captain lets it go there.)
	struct FDeedDone { EMissionKind Kind; EMissionSource Source; const TCHAR* Way; const TCHAR* Is; };
	using K = EMissionKind; using From = EMissionSource;
	static const FDeedDone Deeds[] = {
		{ K::Rescue, From::Event, TEXT("0+0+"), TEXT("well meant, good came of it, nobody else paid for it, asked of her") },
		{ K::Rescue, From::Event, TEXT("0-0+"), TEXT("well meant, good came of it, nobody else paid for it, asked of her") },   // (it was ours that were hurt)
		{ K::Rescue, From::Event, TEXT("1-0+"), TEXT("well meant, good came of it, asked of her") },
		{ K::Smuggler, From::Event, TEXT("2+"), TEXT("nobody else paid for it") },
		{ K::Rescue, From::Event, TEXT("0+0-"), TEXT("well meant, asked of her") },
		{ K::Rescue, From::Event, TEXT("0+!"), TEXT("asked of her") },
		{ K::Medical, From::Starfleet, TEXT("0-!"), TEXT("asked of her") },
		{ K::FirstContact, From::Event, TEXT("0+0+0+"), TEXT("well meant, good came of it, nobody else paid for it") },
		{ K::FirstContact, From::Event, TEXT("0+2-0+"), TEXT("well meant, good came of it") },
		{ K::PreWarp, From::Event, TEXT("0-"), TEXT("well meant, nobody else paid for it") },
		{ K::PreWarp, From::Event, TEXT("1-"), TEXT("well meant") },
		{ K::PreWarp, From::Event, TEXT("2-"), TEXT("well meant") },
		{ K::Colony, From::Starfleet, TEXT("0+0+0+"), TEXT("well meant, good came of it, nobody else paid for it, by her orders, asked of her") },
		{ K::Colony, From::Starfleet, TEXT("0+0-0+"), TEXT("well meant, good came of it, by her orders, asked of her") },
		{ K::Starbase, From::Starfleet, TEXT("0+0+!"), TEXT("nobody else paid for it, asked of her") },
		{ K::Starbase, From::Starfleet, TEXT("0+0+0-!"), TEXT("asked of her") },
		{ K::Derelict, From::Event, TEXT("0-"), TEXT("well meant, nobody else paid for it") } };
	for (const FDeedDone& D : Deeds)
	{
		FSystems S; const FString Sys = S.ChartedWithWorlds(); S.Frontier->Found(ESettlementKind::Outpost, Sys, Sys + TEXT(" II")); S.Missions->AdvanceSeconds(1.f, S.Ship(Sys)); S.Missions->DevTell(0);
		const FString Name = FString::Printf(TEXT("%s %s"), *UMissionSubsystem::KindName(D.Kind), D.Way);
		// (A plague and a people without the stars want a world of the galaxy's own to be on, and there is none here: a named one.)
		const bool bNamed = D.Kind == K::Medical || D.Kind == K::PreWarp || D.Kind == K::Starbase;
		const int32 Id = bNamed ? S.Missions->DevSpawnAt(D.Kind, D.Source, Sys, Sys + TEXT(" II")) : S.Missions->DevSpawn(D.Kind, D.Source); FString Reply;
		if (!TestTrue(Name + TEXT(": raised"), S.Missions->Find(Id) != nullptr)) { continue; }
		if (S.Missions->Find(Id)->State == EMissionState::Offered) { S.Missions->Accept(Id, Reply); }
		const FString Way(D.Way); bool bWent = true;
		for (int32 i = 0; i + 1 < Way.Len() && bWent; i += 2)
		{
			FMission& M = const_cast<FMission&>(*S.Missions->Find(Id)); const int32 Which = Way[i] - TCHAR('0');
			if (!M.Stages.IsValidIndex(M.Stage) || !M.Stages[M.Stage].Options.IsValidIndex(Which)) { bWent = false; break; }
			FMissionStage& St = M.Stages[M.Stage]; St.bAtTarget = false; FMissionOption& O = St.Options[Which]; O.Risk = 0.f; O.bSure = Way[i + 1] == TCHAR('+'); O.bWrong = !O.bSure;
			FMissionOutcome Out; bWent = S.Missions->Act(Id, Which, Out, Reply) && Out.bSuccess == O.bSure;
		}
		if (Way.EndsWith(TEXT("!"))) { bWent = bWent && S.Missions->Abandon(Id, Reply); }
		if (!TestTrue(FString::Printf(TEXT("%s: gone through, and closed (%s)"), *Name, *Reply), bWent && !S.Missions->Find(Id)->IsOpen())) { continue; }
		TestEqual(Name, SlonkAssize::FactsText(SlonkAssize::FactsOf(*S.Missions->Find(Id))), FString(D.Is));
	}
	// A hand lent to another ship at her work, which only the fleet raises: whatever work she is found at, one of each kind,
	// lent badly in the work itself (it costs her at a survey, a parley and a rescue, by what it says of it, and not else),
	// lent badly over dinner, and not lent.
	TSet<K> Works; int32 Cost = 0, Free = 0;
	for (int32 Try = 0; Try < 60; ++Try)
	{
		FSystems S(Try + 1); FString Reply; const TCHAR* Hood = TEXT("USS Hood");
		S.Fleet->RegisterShip(Hood, TEXT("Excelsior"), TEXT("Starbase 11"), TEXT("Sol"));
		for (int32 k = 0; k <= Try % 7; ++k) { S.Fleet->DevWork(Hood, Reply); }
		const K Work = S.Fleet->Find(Hood)->Mission.Kind; if (Works.Contains(Work)) { continue; }
		for (int32 k = 0; k < 2; ++k) { S.Missions->AdvanceSeconds(1.f, S.Ship(TEXT("Sol"), { Hood })); }
		const FMission* Offer = S.Missions->GetMissions().FindByPredicate([](const FMission& M) { return M.Kind == K::Assist; }); if (!Offer) { continue; }
		Works.Add(Work); const FString Name = UMissionSubsystem::KindName(Work); const FMission Not = *Offer; const int32 Id = Not.Id;
		TestTrue(Name + TEXT(": a hand offered"), S.Missions->Accept(Id, Reply));
		for (int32 Which = 0; Which < 2; ++Which)
		{
			FMission& M = const_cast<FMission&>(*S.Missions->Find(Id)); M = Not; M.State = EMissionState::Active; M.Stages[0].bAtTarget = false;
			FMissionOption& O = M.Stages[0].Options[Which]; O.bWrong = true; O.Risk = 0.f; const FString Said = O.FailText; FMissionOutcome Out;
			if (!TestTrue(Name + TEXT(": lent, and closed"), S.Missions->Act(Id, Which, Out, Reply) && !S.Missions->Find(Id)->IsOpen())) { continue; }
			const bool bCost = Said.Contains(TEXT("costs her a day")) || Said.Contains(TEXT("plays them off")) || Said.Contains(TEXT("time she did not have"));
			++(bCost ? Cost : Free);
			TestEqual(Name + TEXT(": ") + Said, SlonkAssize::FactsText(SlonkAssize::FactsOf(*S.Missions->Find(Id))), bCost ? FString(TEXT("well meant, asked of her")) : FString(TEXT("well meant, nobody else paid for it, asked of her")));
		}
		const_cast<FMission&>(*S.Missions->Find(Id)) = Not;
		TestTrue(Name + TEXT(": not lent"), S.Missions->Abandon(Id, Reply) && SlonkAssize::FactsText(SlonkAssize::FactsOf(*S.Missions->Find(Id))) == TEXT("nobody else paid for it, asked of her"));
	}
	AddInfo(FString::Printf(TEXT("a hand lent at %d kinds of work: %d ways that cost her, %d that did not"), Works.Num(), Cost, Free));
	TestTrue(TEXT("some that cost her and some that did not"), Works.Num() >= 3 && Cost > 0 && Free > Works.Num());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkMissionAssizeWaysTest, "Slonk.Missions.AssizeWays", SLONK_TEST_FLAGS)
bool FSlonkMissionAssizeWaysTest::RunTest(const FString& Parameters)
{
	// How it rises: what each of the ways gives and costs, and what is remembered of it.
	auto Regard = [](FAssizeUnderTest& A, const TCHAR* Does) { const int32 Was = A.S.Missions->GetStanding(); A.Act(Does); return A.S.Missions->GetStanding() - Was; };
	const TCHAR* Ways[] = { TEXT("Condemned"), TEXT("Sentenced"), TEXT("Free"), TEXT("Honoured") }; const int32 Worth[] = { -15, 0, 15, 40 };
	for (int32 White = 0; White < 4; ++White)
	{
		FAssizeUnderTest A({ TEXT("Lock.Broken"), TEXT("Court.Condemned") }); int32 Deed = -1, Bench = -1;
		for (int32 k = 0; k < A.State().Deeds.Num() && Bench < 0; ++k) { Bench = FAssizeUnderTest::BenchFor(A.State().Deeds[k].Facts, White); Deed = k; }
		if (!TestTrue(TEXT("a bench that would show so many"), Bench >= 0)) { return false; }
		A.Bench(Bench); UMissionSubsystem* Ms = A.S.Missions; const int32 Failed = Ms->GetFailed();
		TestTrue(TEXT("she rests on it"), A.Act(TEXT("Rests")));
		TestEqual(FString::Printf(TEXT("%d white: the regard"), White), Regard(A, *FString::Printf(TEXT("Deed%d"), Deed)), Worth[White]);
		TestTrue(TEXT("over at once, by its own name, and remembered"), A.Over(White == 0 ? EMissionState::Failed : EMissionState::Completed, Ways[White]) && Ms->Remembers(FName(*FString::Printf(TEXT("Court.%s"), Ways[White]))) && Ms->GetFailed() == Failed + (White == 0 ? 1 : 0));
		TestTrue(TEXT("the core out for a day if she is sentenced, and not else"), White == 1 ? FMath::IsNearlyEqual(Ms->DriveColdHoursLeft(), 24.0, 0.1) && A.ColdFor(24) : !Ms->IsDriveCold());
		TestTrue(TEXT("the lock forgiven if she is honoured, and what a court had against her; and not else"), Ms->Remembers(TEXT("Lock.Broken")) == (White != 3) && Ms->Remembers(TEXT("Court.Condemned")) == (White != 3));
	}
	{
		FAssizeUnderTest A; A.Bench(FAssizeUnderTest::BenchFor(SlonkAssize::OwnFacts, 1));
		TestEqual(TEXT("its own deed, and it finds against itself"), Regard(A, TEXT("Turn")), 45);
		TestTrue(TEXT("closed, for good"), A.Over(EMissionState::Completed, TEXT("Closed")) && A.S.Missions->Remembers(TEXT("Court.Closed")));
		FAssizeUnderTest B; B.Bench(FAssizeUnderTest::BenchFor(SlonkAssize::OwnFacts, 2));
		TestEqual(TEXT("or takes it ill"), Regard(B, TEXT("Turn")), -20);
		TestTrue(TEXT("in contempt, and known for it"), B.Over(EMissionState::Failed, TEXT("Contempt")) && B.S.Missions->Remembers(TEXT("Court.Condemned")) && !B.S.Missions->Remembers(TEXT("Court.Closed")));
	}
	{
		// A judge: the one named if it would take them, else the best head for command of those who are nobody's head.
		FAssizeUnderTest A; UCrewRosterSubsystem* R = A.S.Roster; const int32 Aboard = R->CountAboard(); int32 Head = -1, Hand = -1;
		for (const FCrewMember& C : R->GetRoster()) { if (C.Department == ECrewDepartment::Science && C.IsFit() && C.IsAboard()) { if (C.bHead) { Head = C.Id; } else { Hand = C.Id; } } }
		TestTrue(TEXT("a head of a department is not taken"), A.S.Missions->SetParty(A.Id, { Head }, A.Reply) && !A.Act(TEXT("Judge")) && A.M().State == EMissionState::Active);
		TestTrue(TEXT("one is named, and is on the board"), A.S.Missions->SetParty(A.Id, { Hand }, A.Reply) && (A.S.Missions->AdvanceSeconds(2.f, A.S.Ship()), A.Board().Contains(R->Find(Hand)->Styled())));
		TestEqual(TEXT("ten of regard"), Regard(A, TEXT("Judge")), 10);
		TestTrue(TEXT("and that one has left the ship"), A.Over(EMissionState::Completed, TEXT("Seated")) && R->Find(Hand)->Condition == ECrewCondition::Transferred && R->CountAboard() == Aboard - 1 && A.S.Missions->Remembers(TEXT("Court.Seated")));
	}
	{
		FAssizeUnderTest A;
		TestEqual(TEXT("unheard: five"), Regard(A, TEXT("Unheard")), 5);
		TestTrue(TEXT("and two days cold"), A.Over(EMissionState::Completed, TEXT("Unheard")) && FMath::IsNearlyEqual(A.S.Missions->DriveColdHoursLeft(), 48.0, 0.1) && A.ColdFor(48));
	}
	{
		// Out for two days, and put out again for twelve hours by something else: two days it is, and lit after them.
		FAssizeUnderTest A; UMissionSubsystem* Ms = A.S.Missions; A.Act(TEXT("Unheard"));
		const int32 Fold = Ms->DevSpawn(EMissionKind::TimeLoop, EMissionSource::Event);
		if (!TestTrue(TEXT("a fold, with the core cold"), Ms->Find(Fold) != nullptr)) { return false; }
		FMission& F = const_cast<FMission&>(*Ms->Find(Fold)); const int32 Cold = F.Stages[0].Options.IndexOfByPredicate([](const FMissionOption& O) { return O.Text.Contains(TEXT("cold")); });
		if (!TestTrue(TEXT("the way out by a cold core"), Cold >= 0)) { return false; }
		{ FMissionOption& O = F.Stages[0].Options[Cold]; O.bSure = true; O.NeedsMark = O.NeedsMark2 = O.NeedsReady = NAME_None; O.MinPass = 0; }
		const double Was = Ms->DriveColdHoursLeft(), Takes = F.Stages[0].Options[Cold].Hours;
		TestTrue(TEXT("out by it"), Ms->Act(Fold, Cold, A.Out, A.Reply) && Ms->Find(Fold)->Exit == FName(TEXT("Cold")));
		TestTrue(TEXT("the longer cold stands"), FMath::IsNearlyEqual(Ms->DriveColdHoursLeft(), Was - Takes, 0.1) && Ms->DriveColdHoursLeft() > 40.0 && A.ColdFor(FMath::RoundToInt(Ms->DriveColdHoursLeft())));
	}
	FAssizeUnderTest Known({ TEXT("Court.Condemned") });
	TestTrue(TEXT("a ship it has condemned gets a sitting fewer, and is told so"), Known.Left() == 3.0 && Known.Board().Contains(TEXT("condemned her")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkMissionAssizeRollTest, "Slonk.Missions.AssizeRoll", SLONK_TEST_FLAGS)
bool FSlonkMissionAssizeRollTest::RunTest(const FString& Parameters)
{
	// When it comes: only in open space, in the place of an event that would have fallen, and none within twenty days of the last.
	const int32 Days = 600;
	FLevSpaceRun Shut(false, false, Days), Open(true, false, Days), Closed(true, false, Days, false, TEXT("Court.Closed"));
	const int32 First = Open.Kinds.IndexOfByKey(EMissionKind::Assize), Odd = Open.FirstOdd();
	AddInfo(FString::Printf(TEXT("%d days: %d events out of open space; %d in it, %d of them the court, the first the %dth event"), Days, Shut.Kinds.Num(), Open.Kinds.Num(), Open.Courts.Num(), First + 1));
	TestTrue(TEXT("out of open space it never comes"), Shut.Kinds.Num() > 20 && !Shut.Kinds.Contains(EMissionKind::Assize));
	if (!TestTrue(TEXT("in it, inside the days"), First >= 0 && Shut.Kinds.IsValidIndex(Odd))) { return false; }
	bool bSameBefore = true; for (int32 i = 0; i < Odd; ++i) { bSameBefore &= Open.Kinds[i] == Shut.Kinds[i]; }
	TestTrue(TEXT("and every event before the first that open space has to itself is the event that fell without it"), bSameBefore);
	bool bApart = true; for (int32 i = 1; i < Open.Courts.Num(); ++i) { bApart &= Open.Courts[i] - Open.Courts[i - 1] >= 20.0; }
	TestTrue(TEXT("more than one in the days, twenty days apart"), Open.Courts.Num() >= 2 && bApart);
	TestTrue(TEXT("and none once it has closed itself"), Closed.Kinds.Num() > 20 && Closed.Courts.Num() == 0);
	return true;
}

// ---- a storm on its way ----

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkMissionStormRulesTest, "Slonk.Missions.StormRules", SLONK_TEST_FLAGS)
bool FSlonkMissionStormRulesTest::RunTest(const FString& Parameters)
{
	// Which part of a storm bites, what turning one about does, what it does to them, and what Starfleet makes of each way of
	// meeting it: with nothing of the world in it.
	using namespace SlonkStarStorm;
	int32 Harmless = 0;
	for (int32 Secret = 0; Secret < 8; ++Secret)
	{
		const FString Is = FString::Printf(TEXT("%d (%s, %s, %s over %s)"), Secret, WayName(WayAtFirst(Secret, 0)), WayName(WayAtFirst(Secret, 1)), WayName(WayAtFirst(Secret, 2)), WayName(WorldWay(Secret)));
		const int32 Bad = PartAgainst(Secret);
		Harmless += Bad < 0 ? 1 : 0;
		FStormCase C; C.Folk = EStormFolk::Grid; C.Secret = Secret;
		TestEqual(*FString::Printf(TEXT("%s bites where a part runs against the world's lines, and not else"), *Is), Bites(C), Bad >= 0);
		for (int32 k = 0; k < Parts; ++k)
		{
			FStormCase T = C; T.Turned = k;
			const EStormWay Was = WayAtFirst(Secret, k);
			TestEqual(*FString::Printf(TEXT("%s with its %s turned: right only if that was the one"), *Is, PartName(k)), Bites(T), Was == EStormWay::Across ? Bad >= 0 : k != Bad);
		}
		TestTrue(TEXT("one half of what is said of it by a probe is where its front runs"), ReadText(C).Contains(FString::Printf(TEXT("front runs %s"), WayName(WayAtFirst(Secret, 0)))));
		FStormCase After = C; After.Turned = 2;
		TestTrue(TEXT("and put through it once its tail has been turned about, it finds the tail so"), ReadText(After).Contains(FString::Printf(TEXT("tail runs %s"), WayName(WayNow(After, 2)))));
	}
	TestEqual(TEXT("one storm in four has no part against the world"), Harmless, 2);
	// What the board says of a storm's strength is what it means for what can be done about it, at every strength there is.
	for (int32 k = FMath::RoundToInt32(LeastStrength * 1000.f); k <= 1000; ++k)
	{
		FStormCase G; G.Folk = EStormFolk::Grid; G.Secret = 0; G.Strength = k / 1000.f; G.bWarned = true;
		FStormCase O = G; O.Folk = EStormFolk::Settlers; O.bWarned = false; O.bStands = true;
		const FString Name = StrengthName(G.Strength);
		if ((Harm(G) >= EStormHarm::Hard) != Name.Contains(TEXT("any record"))) { AddError(FString::Printf(TEXT("a grid told of one of %.3f, \"%s\": harm %d"), G.Strength, *Name, (int32)Harm(G))); }
		if ((Harm(O) >= EStormHarm::Hard) == Name.Contains(TEXT("a strong one"))) { AddError(FString::Printf(TEXT("a colony stood by in one of %.3f, \"%s\": harm %d"), O.Strength, *Name, (int32)Harm(O))); }
		for (int32 f = 0; f < (int32)EStormFolk::Count; ++f) { FStormCase St = O; St.Folk = (EStormFolk)f; if (Harm(St) == EStormHarm::Ruin) { AddError(TEXT("nobody the ship stands in front of is ruined")); } }
	}
	// What each way is worth, by who they are, for a storm that bites and for one that does not.
	const TCHAR* Folks[] = { TEXT("fires"), TEXT("wires"), TEXT("grid"), TEXT("fleet"), TEXT("settlers") };
	double Blind = 0.0, Told = 0.0, Known = 0.0; int32 Cases = 0;
	for (int32 f = 0; f < (int32)EStormFolk::Count; ++f)
	{
		for (int32 Secret = 0; Secret < 8; ++Secret)
		{
			for (const float Strength : { 0.6f, 0.8f, 1.f })
			{
				FStormCase C; C.Folk = (EStormFolk)f; C.Secret = Secret; C.Strength = Strength;
				FStormCase W = C; W.bWarned = true;
				const int32 Bad = PartAgainst(Secret);
				FStormCase Best = C; if (IsNeeded(C)) { Best.Turned = Bad; }
				const int32 Let = Regard(C, false), Knew = Regard(Best, true);
				Blind += Let; Told += Regard(W, false); Known += Knew; ++Cases;
				TestTrue(*FString::Printf(TEXT("%s %d at %.1f: to know and act on it is worth more than to do nothing (%d, %d)"), Folks[f], Secret, Strength, Knew, Let), Knew >= Let + 10);
				TestTrue(TEXT("what was turned aside, or was never going to touch them, does them no harm to speak of"), Harm(Best) <= EStormHarm::Slight);
				if (f == (int32)EStormFolk::Fires) { TestEqual(TEXT("a people with fires have nothing for it to take hold of"), (int32)Harm(C), (int32)EStormHarm::None); }
				TArray<int32> Kept; FStormCase K = W; K.Turned = 1; K.bSeen = K.bKnown = true; Keep(K, Kept);
				TestTrue(TEXT("a case is kept and taken again as it was"), Taken(Kept) == K);
				Kept.SetNum(10); K.bKnown = false;
				TestTrue(TEXT("and one kept before it was asked whether they knew us, as strangers"), Taken(Kept) == K);
				// What it does to each, from the weakest there is a mission of to the greatest.
				if (Bad >= 0 && C.Folk != EStormFolk::Fires)
				{
					auto After = [&C](TFunctionRef<void(FStormCase&)> Do) { FStormCase A = C; Do(A); return Harm(A); };
					const FString Is = FString::Printf(TEXT("%s at %.1f: "), Folks[f], Strength);
					TestTrue(*(Is + TEXT("one that bites hurts them")), Harm(C) >= EStormHarm::Hard);
					TestTrue(*(Is + TEXT("told, they are safe, but for a grid in the greatest")), (After([](FStormCase& A) { A.bWarned = true; }) <= EStormHarm::Slight) == !(C.Folk == EStormFolk::Grid && Strength > 0.84f));
					TestTrue(*(Is + TEXT("with their lights out they are safe")), After([](FStormCase& A) { A.bDark = true; }) <= EStormHarm::Slight);
					TestTrue(*(Is + TEXT("stood in the way of, wires and ships are safe, a colony but in a great one, a grid never")), (After([](FStormCase& A) { A.bStands = true; }) <= EStormHarm::Slight) == (C.Folk == EStormFolk::Wires || C.Folk == EStormFolk::Fleet || (C.Folk == EStormFolk::Settlers && Strength < 0.7f)));
					if (!IsApart(C.Folk)) { TestEqual(*(Is + TEXT("ours, and those with ships, told")), Regard(W, true), 30); }
					FStormCase Both = C; Both.Turned = Bad; Both.bStands = true;
					TestEqual(*(Is + TEXT("to stand across what has been turned aside is worth no more than to have turned it")), Regard(Both, true), 45);
					FStormCase Then = C; Then.Turned = Bad; Then.bWarned = true;
					if (!IsApart(C.Folk)) { TestEqual(*(Is + TEXT("nor is to tell them of what has been turned aside")), Regard(Then, true), 45); }
					TestTrue(TEXT("and it is told as the turning's doing"), EndText(Both, TEXT("there")).Contains(TEXT("nothing to take hold of")));
				}
			}
		}
	}
	AddInfo(FString::Printf(TEXT("Starfleet's regard, over %d cases: nothing done %.1f, told whoever they are %.1f, known and acted on %.1f"), Cases, Blind / Cases, Told / Cases, Known / Cases));
	TestTrue(TEXT("nothing a captain does without looking comes near it"), Known / Cases > 25.0 && Known / Cases > FMath::Max(Blind, Told) / Cases + 20.0);
	// A world with one hum over it, and a storm that bites: each way, dearest first.
	FStormCase G; G.Folk = EStormFolk::Grid; G.Secret = 0; G.Strength = 0.8f;
	auto With = [&G](TFunctionRef<void(FStormCase&)> Do) { FStormCase C = G; Do(C); return C; };
	const int32 Right = Regard(With([](FStormCase& C) { C.Turned = PartAgainst(C.Secret); }), true), Dark = Regard(With([](FStormCase& C) { C.bDark = true; }), true), Stood = Regard(With([](FStormCase& C) { C.bStands = true; }), true);
	const int32 Let = Regard(G, true), Warned = Regard(With([](FStormCase& C) { C.bWarned = true; }), true), Seen = Regard(With([](FStormCase& C) { C.bSeen = true; }), true);
	AddInfo(FString::Printf(TEXT("a grid, a storm that bites: turned %d, put out %d, stood %d, let come %d, seen at it %d, told %d"), Right, Dark, Stood, Let, Seen, Warned));
	TestTrue(TEXT("turned aside is best, then their lights put out, then half of it taken; to let it come is a loss; to be seen worse; and to tell them worst with Command"), Right > Dark && Dark > Stood && Stood > Let && Let < 0 && Seen < Let && Warned < Seen);
	TestTrue(TEXT("told, they come through what would have been the end of them"), Harm(G) == EStormHarm::Ruin && Harm(With([](FStormCase& C) { C.bWarned = true; })) == EStormHarm::Slight && Harm(With([](FStormCase& C) { C.bWarned = true; C.Strength = 1.f; })) == EStormHarm::Hard
		&& Harm(With([](FStormCase& C) { C.bWarned = C.bStands = true; C.Strength = 1.f; })) == EStormHarm::Slight);
	// A people of the same sort who have met us already: there is no rule against telling them.
	const FStormCase Friends = With([](FStormCase& C) { C.bKnown = true; });
	FStormCase FriendsTold = Friends; FriendsTold.bWarned = true;
	TestTrue(TEXT("nobody apart who has met us, and glad to be told"), !IsApart(Friends) && IsApart(G) && Regard(FriendsTold, true) == 30 && Regard(Friends, true) == -25);
	TestTrue(TEXT("and they knew the voice"), EndText(FriendsTold, TEXT("there")).Contains(TEXT("knew the voice")) && !EndText(FriendsTold, TEXT("there")).Contains(TEXT("not alone")));
	// Their lights: out for the night when they were put out, for three days when they were burned out, and on again after.
	const FStormCase Out = With([](FStormCase& C) { C.bDark = true; });
	TestTrue(TEXT("put out as soon as it is done, and on again by the morning after"), LightsLeft(Out, -6.0) < 0.2f && LightsLeft(Out, -0.5) < 0.2f && LightsLeft(Out, 5.0) < 0.2f && LightsLeft(Out, 10.0) == 1.f);
	TestTrue(TEXT("burned out, for three days"), LightsLeft(G, -0.5) == 1.f && LightsLeft(G, 1.0) < 0.1f && LightsLeft(G, 71.0) < 0.1f && LightsLeft(G, 73.0) == 1.f);
	const FStormCase Told2 = With([](FStormCase& C) { C.bWarned = true; });
	TestTrue(TEXT("told, they put them out themselves for the night it comes"), LightsLeft(Told2, -6.0) == 1.f && LightsLeft(Told2, 0.5) < 0.2f && LightsLeft(Told2, 10.0) == 1.f);
	TestTrue(TEXT("and it is not the ground of those with ships that it hurts"), LightsLeft(With([](FStormCase& C) { C.Folk = EStormFolk::Fleet; }), 1.0) == 1.f);
	TestTrue(TEXT("fires are nobody's to put out"), LightsLeft(With([](FStormCase& C) { C.Folk = EStormFolk::Fires; }), 1.0) == 1.f);
	// Who is who.
	FCivilization Who; TestTrue(TEXT("nobody's world is a colony's"), FolkOf(Who) == EStormFolk::Settlers);
	Who.bInhabited = true;
	const TPair<ETechAge, EStormFolk> Ages[] = { { ETechAge::Stone, EStormFolk::Fires }, { ETechAge::Iron, EStormFolk::Fires }, { ETechAge::Industrial, EStormFolk::Wires }, { ETechAge::Modern, EStormFolk::Grid }, { ETechAge::Starfaring, EStormFolk::Fleet } };
	for (const TPair<ETechAge, EStormFolk>& A : Ages) { Who.Age = A.Key; TestTrue(TEXT("by their age"), FolkOf(Who) == A.Value && IsApart(A.Value) == (A.Key != ETechAge::Starfaring)); }
	return true;
}

namespace
{
	/** A mission of a storm on its way to a world, of a case asked for (how they live * 8 + how the fields run). */
	struct FStormUnderTest
	{
		FSystems S;
		FString World;
		int32 Id = -1;
		FMissionOutcome Out;
		FString Reply;
		FStormUnderTest(EStormFolk Folk, int32 Secret, int32 Seed = 7) : S(Seed)
		{
			World = S.ChartedWithWorlds() + TEXT(" II");
			IConsoleVariable* Case = IConsoleManager::Get().FindConsoleVariable(TEXT("slonk.Storm.Case"));
			Case->Set((int32)Folk * 8 + Secret, ECVF_SetByCode);
			Id = S.Missions->DevSpawnAt(EMissionKind::StarStorm, EMissionSource::Event, World, FString());
			Case->Set(-1, ECVF_SetByCode);
			Tick();
		}
		const FMission& M() const { return *S.Missions->Find(Id); }
		FStormCase Case() const { return SlonkStarStorm::Taken(M().Gauges); }
		void Tick(bool bThere = true) { S.Missions->AdvanceSeconds(1.5f, S.Ship(TEXT("Sol"), bThere ? TArray<FString>{ World } : TArray<FString>())); }
		/** False when it is refused; whether it was carried is in Out. */
		bool Act(const FString& Does)
		{
			const FMissionStage& St = M().Stages[0];
			for (int32 i = 0; i < St.Options.Num(); ++i) { if (St.Options[i].Does == FName(*Does)) { return S.Missions->Act(Id, i, Out, Reply); } }
			Reply = TEXT("no such act"); return false;
		}
		bool Carried(const FString& Does) { return Act(Does) && Out.bSuccess; }
		bool Offers(const TCHAR* Does) const { for (const FMissionOption& O : M().Stages[0].Options) { if (O.Does == FName(Does)) { return M().Offers(O); } } return false; }
		bool Over(EMissionState State, const TCHAR* Exit) const { return M().State == State && M().Exit == FName(Exit); }
	};
	/** The first ship of a dozen whose crew carry all of these, in order; null when none did. */
	TUniquePtr<FStormUnderTest> StormWith(EStormFolk Folk, int32 Secret, const TArray<FString>& Acts)
	{
		for (int32 Seed = 1; Seed <= 12; ++Seed)
		{
			TUniquePtr<FStormUnderTest> T = MakeUnique<FStormUnderTest>(Folk, Secret, Seed);
			bool bAll = T->Id >= 0; for (const FString& A : Acts) { bAll = bAll && T->Carried(A); }
			if (bAll) { return T; }
		}
		return nullptr;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkMissionStormTest, "Slonk.Missions.StarStorm", SLONK_TEST_FLAGS)
bool FSlonkMissionStormTest::RunTest(const FString& Parameters)
{
	// A storm on its way to a world: how it is brought to the captain, what the hours before it buy, and each way it can go.
	for (double Au = 0.01; Au < 40.0; Au *= 1.1)
	{
		// However far out a world is, its storm has left the star by the time it is told of, and leaves the hours to do something.
		const double Km = Au * 1.495978707e8;
		for (double Asked : { 9.0, 14.0 })
		{
			double Hours = Asked;
			const float Speed = SlonkStarStorm::SpeedFor(Km, 0.9f, Hours);
			if (Speed <= 0.f) { TestTrue(*FString::Printf(TEXT("%.3f AU is too close in for one"), Au), Au < 0.06); continue; }
			TestTrue(*FString::Printf(TEXT("%.3f AU: %.0f km/s, there in %.1f h, having left %.1f h ago"), Au, Speed, Hours, Km / Speed / 3600.0 - Hours), Km / Speed / 3600.0 - Hours > 0.99 && Hours >= SlonkStarStorm::LeastHours && Hours <= Asked && Speed > 249.f && Speed < 2200.f);
		}
	}
	{
		// What each act asks of a fresh crew, over two dozen ships: something they mostly carry, and never for certain.
		TMap<FName, double> Odds; TMap<FName, double> Least; const int32 Ships = 24;
		for (int32 Seed = 1; Seed <= Ships; ++Seed)
		{
			FStormUnderTest T(EStormFolk::Grid, 0, Seed);
			for (const FMissionOption& O : T.M().Stages[0].Options) { if (O.bSure) { continue; } const double P = T.S.Missions->Odds(T.M(), O); Odds.FindOrAdd(O.Does) += P / Ships; double& L = Least.FindOrAdd(O.Does, 1.0); L = FMath::Min(L, P); }
		}
		FString Said; for (const TPair<FName, double>& P : Odds) { Said += FString::Printf(TEXT(" %s %.2f (least %.2f)"), *P.Key.ToString(), P.Value, Least[P.Key]); }
		AddInfo(TEXT("the odds:") + Said);
		for (const TPair<FName, double>& P : Odds) { TestTrue(*FString::Printf(TEXT("%s is mostly carried, and not always: %.2f"), *P.Key.ToString(), P.Value), P.Value > 0.7 && P.Value < 0.99); }
	}
	{
		FStormUnderTest T(EStormFolk::Grid, 0);
		if (!TestTrue(TEXT("raised"), T.Id >= 0 && T.M().State == EMissionState::Active)) { return false; }
		TestTrue(TEXT("nine to fourteen hours off, and it says so"), T.M().HoursLeft >= 8.9 && T.M().HoursLeft <= 14.0 && T.M().Stages[0].Text.Contains(TEXT("hours")));
		TestTrue(TEXT("the clock is held while she is by the world, and not when she is away from it"), T.S.Missions->IsStormComing());
		T.Tick(false); TestFalse(TEXT("away from it"), T.S.Missions->IsStormComing());
		TestFalse(TEXT("nothing is to be done from there"), T.Act(TEXT("Read")));
		T.Tick(true);
		TestFalse(TEXT("nothing is known of either side of it till it is looked at"), T.M().Stages[0].Text.Contains(TEXT("Its front runs")) || T.M().Stages[0].Text.Contains(SlonkStarStorm::MapText(0)));
		TestTrue(TEXT("their switches are not thought of till they have been listened to"), !T.Offers(TEXT("Dark")) && T.Act(TEXT("Listen")) && T.Offers(TEXT("Dark")) && !T.Offers(TEXT("Listen")));
		const double Left = T.M().HoursLeft; const double Date = T.S.Roster->GetStardate();
		T.Act(TEXT("Read"));
		TestTrue(TEXT("a probe takes three hours, by the calendar and off the storm's"), FMath::IsNearlyEqual(T.M().HoursLeft, Left - 3.0, 0.01) && FMath::IsNearlyEqual(T.S.Roster->GetStardate(), Date + 3.0 / 24.0, 1.0e-6));
		TestFalse(TEXT("it is not given up: it comes whether she watches or not"), T.S.Missions->Abandon(T.Id, T.Reply));
		// The hours go by of themselves too.
		FCrewShipState Clock; T.S.Roster->DevAdvanceHours(2, Clock); T.Tick();
		TestTrue(TEXT("two hours of the watch are two hours nearer"), FMath::IsNearlyEqual(T.M().HoursLeft, Left - 5.0, 0.01));
		while (T.M().HoursLeft > 4.0) { T.S.Roster->DevAdvanceHours(1, Clock); T.Tick(); }
		TestTrue(TEXT("with four hours left there is no turning it"), !T.Act(TEXT("Turn0")) && T.Reply.Contains(TEXT("not the time")));
	}
	{
		// The right part of it, worked out.
		const int32 Secret = 0, Bad = SlonkStarStorm::PartAgainst(Secret);
		TUniquePtr<FStormUnderTest> T = StormWith(EStormFolk::Grid, Secret, { TEXT("Read"), TEXT("Map"), FString::Printf(TEXT("Turn%d"), Bad) });
		if (!TestTrue(TEXT("a crew that carried it"), T.IsValid())) { return false; }
		TestTrue(TEXT("the board has what they found, as it is now"), T->M().Stages[0].Text.Contains(TEXT("Its front runs")) && T->M().Stages[0].Text.Contains(SlonkStarStorm::MapText(Secret)) && T->M().Stages[0].Text.Contains(TEXT("turned about")));
		TestTrue(TEXT("one part, the once"), !T->Offers(TEXT("Turn0")) && !T->Offers(TEXT("Turn1")) && !T->Offers(TEXT("Turn2")));
		const int32 Was = T->S.Missions->GetStanding(); const double Due = T->M().DeadlineStardate;
		TestTrue(TEXT("and it is let come"), T->Act(TEXT("Let")) && T->Out.bMissionOver);
		TestTrue(TEXT("it goes by"), T->Over(EMissionState::Completed, TEXT("Turned")) && T->Out.Text.Contains(TEXT("nothing to take hold of")));
		TestEqual(TEXT("the best there is of it"), T->S.Missions->GetStanding() - Was, 45);
		TestTrue(TEXT("the hours till it came were lived"), T->S.Roster->GetStardate() >= Due - 1.0e-6);
		TestTrue(TEXT("and the next is an hour quicker"), T->S.Missions->Remembers(TEXT("Storm.Turned")) && UMissionSubsystem::RememberedText(T->M()).Len() > 0);
		FSystems Next; Next.Missions->DevRemember(TEXT("Storm.Turned"));
		const int32 Id = Next.Missions->DevSpawnAt(EMissionKind::StarStorm, EMissionSource::Event, Next.ChartedWithWorlds() + TEXT(" II"), FString());
		bool bFour = false; for (const FMissionOption& O : Next.Missions->Find(Id)->Stages[0].Options) { if (O.Does == FName(TEXT("Turn1"))) { bFour = FMath::IsNearlyEqual(O.Hours, 4.f); } }
		TestTrue(TEXT("four hours"), bFour);
	}
	{
		// Left to it, unvisited: it comes all the same.
		FStormUnderTest T(EStormFolk::Grid, 0); const int32 Was = T.S.Missions->GetStanding();
		FCrewShipState Clock; T.S.Roster->DevAdvanceHours(15, Clock); T.Tick(false);
		TestTrue(TEXT("over, and she was not there"), T.Over(EMissionState::Failed, TEXT("Let")) && T.M().Log.Last(1).Contains(TEXT("not there")));
		TestEqual(TEXT("their orders kept, and a world without its lights"), T.S.Missions->GetStanding() - Was, -15);
		TestEqual(TEXT("counted once"), T.S.Missions->GetFailed(), 1);
	}
	{
		// One that was going to go by: known to be, or only hoped.
		int32 Harmless = -1; for (int32 k = 0; k < 8 && Harmless < 0; ++k) { if (SlonkStarStorm::PartAgainst(k) < 0) { Harmless = k; } }
		TUniquePtr<FStormUnderTest> T = StormWith(EStormFolk::Grid, Harmless, { TEXT("Read"), TEXT("Map") });
		if (!TestTrue(TEXT("a crew that read it"), T.IsValid())) { return false; }
		int32 Was = T->S.Missions->GetStanding(); T->Act(TEXT("Let"));
		TestTrue(TEXT("known, and let go by"), T->Over(EMissionState::Completed, TEXT("Called")) && T->S.Missions->GetStanding() - Was == 30);
		FStormUnderTest U(EStormFolk::Grid, Harmless); Was = U.S.Missions->GetStanding(); U.Act(TEXT("Let"));
		TestTrue(TEXT("not known, and let go by"), U.Over(EMissionState::Completed, TEXT("Luck")) && U.S.Missions->GetStanding() - Was == 8);
		FStormUnderTest F(EStormFolk::Fires, 0); F.Act(TEXT("Listen"));
		TestFalse(TEXT("nobody has lights to put out who has only fires"), F.Offers(TEXT("Dark")));
		F.Act(TEXT("Let")); TestTrue(TEXT("nor anything it could take hold of: to have listened is to know"), F.Over(EMissionState::Completed, TEXT("Called")));
	}
	{
		// Told: they live, they know, and Command does not forgive it.
		TUniquePtr<FStormUnderTest> T = StormWith(EStormFolk::Wires, 0, { TEXT("Warn") });
		if (!TestTrue(TEXT("a crew that was believed"), T.IsValid())) { return false; }
		const int32 Was = T->S.Missions->GetStanding(); T->Act(TEXT("Let"));
		TestTrue(TEXT("over, and against her"), T->Over(EMissionState::Failed, TEXT("Warned")) && T->S.Missions->GetStanding() - Was < -20);
		TestTrue(TEXT("on the record as met, and it is remembered"), T->S.Exploration->GetContacts().Num() == 1 && T->S.Missions->Remembers(TEXT("Storm.Told")));
		TestTrue(TEXT("where they live, and not where the ship is"), T->World.StartsWith(T->S.Exploration->GetContacts()[0].System + TEXT(" ")));
		// The next to come at them comes at people who know us: to be told as one's own are, with no rule against it.
		IConsoleVariable* Case = IConsoleManager::Get().FindConsoleVariable(TEXT("slonk.Storm.Case"));
		Case->Set((int32)EStormFolk::Wires * 8, ECVF_SetByCode);
		T->Id = T->S.Missions->DevSpawnAt(EMissionKind::StarStorm, EMissionSource::Event, T->World, FString());
		Case->Set(-1, ECVF_SetByCode); T->Tick();
		TestTrue(TEXT("they know us now, and it says so"), T->Case().bKnown && !SlonkStarStorm::IsApart(T->Case()) && T->M().Brief.Contains(TEXT("They know of us")) && !T->M().Stages[0].Text.Contains(TEXT("Directive")));
		const int32 Before = T->S.Missions->GetStanding();
		TestTrue(TEXT("told, for certain"), T->Carried(TEXT("Warn")) && T->Act(TEXT("Let")) && T->Over(EMissionState::Completed, TEXT("Warned")));
		TestEqual(TEXT("and it is to her credit"), T->S.Missions->GetStanding() - Before, 30);
		TestTrue(TEXT("one people, once on the record"), T->S.Exploration->GetContacts().Num() == 1);
		// One that has met us and thinks ill of it may not believe us.
		T->S.Exploration->RecordContact(T->World + TEXT(" people"), T->S.Exploration->GetContacts()[0].System, -1, TEXT("it went badly"));
		Case->Set((int32)EStormFolk::Wires * 8, ECVF_SetByCode);
		T->Id = T->S.Missions->DevSpawnAt(EMissionKind::StarStorm, EMissionSource::Event, T->World, FString());
		Case->Set(-1, ECVF_SetByCode); T->Tick();
		bool bSure = true; for (const FMissionOption& O : T->M().Stages[0].Options) { if (O.Does == FName(TEXT("Warn"))) { bSure = O.bSure; } }
		TestTrue(TEXT("to tell them is no sure thing, and the board says why"), !bSure && T->M().Stages[0].Text.Contains(TEXT("did not go well")) && !T->M().Stages[0].Text.Contains(TEXT("Directive")));
		// By the name their world has now, if their star has been given one.
		TestTrue(TEXT("theirs"), T->M().Group == FName(*(T->World + TEXT(" people"))));
		FString Said; T->S.Exploration->Name(T->S.Exploration->GetContacts()[0].System, TEXT("Halcyon"), Said);
		TestTrue(TEXT("and under the name their world goes by"), T->S.Exploration->ContactWith(TEXT("Halcyon II people")) != nullptr);
		TestTrue(TEXT("on the board too"), T->M().Group == FName(TEXT("Halcyon II people")) && T->M().TargetName == TEXT("Halcyon II"));
		// A colony of ours is only told, and glad of it.
		FStormUnderTest C(EStormFolk::Settlers, 0); const int32 Then = C.S.Missions->GetStanding();
		TestTrue(TEXT("told, for certain"), C.Carried(TEXT("Warn")) && C.Carried(TEXT("Stand")));
		TestTrue(TEXT("and stood by, which they did not need"), C.Over(EMissionState::Completed, TEXT("Warned")) && C.S.Missions->GetStanding() - Then == 30);
	}
	{
		// A world told of a storm is not afterwards found by the ship as a world of strangers.
		FSystems S; const FString D = S.ChartedWithWorlds();
		S.Exploration->SetWorldsForTest(D, { D + TEXT(" I"), D + TEXT(" II") }, { D + TEXT(" II") }, D + TEXT(" II"));
		TestFalse(TEXT("not found yet"), S.Exploration->Find(D)->bPreWarpRaised);
		S.Exploration->HaveMet(D + TEXT(" I")); TestFalse(TEXT("nor by meeting another world's"), S.Exploration->Find(D)->bPreWarpRaised);
		S.Exploration->HaveMet(D + TEXT(" II")); TestTrue(TEXT("met"), S.Exploration->Find(D)->bPreWarpRaised);
		// And the mission says so.
		bool bTold = false;
		for (int32 Seed = 1; Seed <= 12 && !bTold; ++Seed)
		{
			FStormUnderTest T(EStormFolk::Wires, 0, Seed);
			const FString Of = T.World.LeftChop(3);
			T.S.Exploration->SetWorldsForTest(Of, { T.World }, { T.World }, T.World);
			if (!T.Carried(TEXT("Warn"))) { TestFalse(TEXT("not believed, not met"), T.S.Exploration->Find(Of)->bPreWarpRaised); continue; }
			bTold = true; TestTrue(TEXT("told, they are met"), T.S.Exploration->Find(Of)->bPreWarpRaised);
		}
		TestTrue(TEXT("a crew that was believed"), bTold);
	}
	{
		// Turned first and read after: the probe finds it as it has been left.
		TUniquePtr<FStormUnderTest> T = StormWith(EStormFolk::Grid, 0, { TEXT("Turn0"), TEXT("Read") });
		if (!TestTrue(TEXT("a crew that carried both"), T.IsValid())) { return false; }
		TestTrue(TEXT("its front as it runs now"), T->Out.Text.Contains(FString::Printf(TEXT("front runs %s"), SlonkStarStorm::WayName(SlonkStarStorm::WayNow(T->Case(), 0)))));
	}
	{
		// A colony struck twice is marked by the worse of the two, and has as far to grow back.
		FSystems S; const FString D = S.ChartedWithWorlds(), World = D + TEXT(" II"); FString Text;
		S.Frontier->Found(ESettlementKind::Outpost, D, World);
		const FSettlement* Colony = S.Frontier->Found(ESettlementKind::Colony, D, World, 100000.0);
		if (!TestNotNull(TEXT("a colony"), Colony)) { return false; }
		S.Frontier->Strike(World, false, Text, 0.5f); const float Scar = Colony->Scar;
		S.Frontier->Strike(World, false, Text, 0.05f);
		TestTrue(TEXT("no lighter a mark for a lighter blow after it"), Scar < 0.7f && Colony->Scar == Scar && Colony->RecoverPeople == 100000.0);
		FSystems U; const FString E = U.ChartedWithWorlds(), Other = E + TEXT(" II");
		U.Frontier->Found(ESettlementKind::Outpost, E, Other);
		const FSettlement* Second = U.Frontier->Found(ESettlementKind::Colony, E, Other, 100000.0);
		if (!TestNotNull(TEXT("another"), Second)) { return false; }
		U.Frontier->Strike(Other, true, Text, 0.05f); const float Light = Second->Scar;
		U.Frontier->Strike(Other, false, Text, 0.5f);
		TestTrue(TEXT("a heavier one after a lighter leaves its own"), Light > 0.9f && Second->Scar == Scar && Second->RecoverPeople == 100000.0);
	}
	{
		// The hours are counted from now, and not from the whole hour before it: of a star's storm, and of one the board rolls.
		FSystems S; const FString World = S.ChartedWithWorlds() + TEXT(" II");
		FCrewShipState Clock; S.Roster->AdvanceSeconds(0.9f * S.Roster->SecondsPerShipHour, Clock);
		TestTrue(TEXT("most of an hour gone"), FMath::IsNearlyEqual(S.Roster->GetExactHours() - S.Roster->GetHours(), 0.9, 0.01));
		S.Missions->AdvanceSeconds(1.f, S.Ship(TEXT("Sol"), { World }));
		FWorldStorm W; W.ArrivesS = (S.Roster->GetExactHours() + 12.5) * 3600.0; W.LeftS = W.ArrivesS - 1.0e5; W.LastsS = 1.0e5; W.SpeedKmS = 1234.f; W.Strength = 0.6998f;
		const int32 Id = S.Missions->RaiseStorm(World, W);
		if (!TestTrue(TEXT("raised with an hour part gone"), Id >= 0)) { return false; }
		S.Missions->AdvanceSeconds(1.5f, S.Ship(TEXT("Sol"), { World }));
		TestTrue(TEXT("as far off as it is"), FMath::IsNearlyEqual(S.Missions->Find(Id)->HoursLeft, 12.5, 0.01) && S.Missions->TellsOf(World, W.ArrivesS));
		TestTrue(TEXT("and as strong in the brief as on the board"), S.Missions->Find(Id)->Brief.Contains(TEXT("a great one")));
		double Least = 100.0, Most = 0.0;
		for (int32 k = 0; k < 40; ++k)
		{
			const int32 Rolled = S.Missions->DevSpawnAt(EMissionKind::StarStorm, EMissionSource::Event, World, FString());
			if (!TestTrue(TEXT("rolled"), Rolled >= 0)) { return false; }
			S.Missions->AdvanceSeconds(1.5f, S.Ship(TEXT("Sol"), { World }));
			Least = FMath::Min(Least, S.Missions->Find(Rolled)->HoursLeft); Most = FMath::Max(Most, S.Missions->Find(Rolled)->HoursLeft);
		}
		TestTrue(FString::Printf(TEXT("nine to fourteen hours, from now (%.2f to %.2f)"), Least, Most), Least > 8.99 && Least < 10.5 && Most < 14.01 && Most > 12.5);
	}
	{
		// A calendar put back between sessions. The one a star threw off comes at the star's own hour; the board's own is as many
		// hours off as it was; and by a calendar begun again, neither is years away.
		FSystems S; const FString World = S.ChartedWithWorlds() + TEXT(" II");
		S.Missions->AdvanceSeconds(1.f, S.Ship(TEXT("Sol"), { World }));
		FWorldStorm W; W.ArrivesS = (S.Roster->GetExactHours() + 12.5) * 3600.0; W.LeftS = W.ArrivesS - 1.0e5; W.LastsS = 1.0e5; W.SpeedKmS = 1234.f; W.Strength = 0.8f;
		const int32 Id = S.Missions->RaiseStorm(World, W);
		if (!TestTrue(TEXT("raised"), Id >= 0)) { return false; }
		TestTrue(TEXT("the board has it, by the hour, at that world alone"), S.Missions->TellsOf(World, W.ArrivesS) && !S.Missions->TellsOf(World, W.ArrivesS + 3600.0) && !S.Missions->TellsOf(TEXT("Mars"), W.ArrivesS));
		FMission* M = const_cast<FMission*>(S.Missions->Find(Id));
		auto PutBack = [&S, World](FMission& On, double Hours) { On.DeadlineStardate += Hours / 24.0; S.Missions->AdvanceSeconds(1.5f, S.Ship(TEXT("Sol"), { World })); return On.HoursLeft; };
		TestTrue(TEXT("ten hours back, and the star's own is ten hours further off"), FMath::IsNearlyEqual(PutBack(*M, 10.0), 22.5, 0.01));
		TestTrue(TEXT("a year back, and it is as far off as it was"), PutBack(*M, 24.0 * 365.0) <= 12.51);
		FStormUnderTest T(EStormFolk::Grid, 0); FMission* Own = const_cast<FMission*>(&T.M()); const double Left = Own->HoursLeft;
		Own->DeadlineStardate += 10.0 / 24.0; T.Tick();
		TestTrue(TEXT("the board's own is as far off as it was after ten"), FMath::IsNearlyEqual(Own->HoursLeft, Left, 0.01));
		if (!TestTrue(TEXT("three hours go by"), T.Act(TEXT("Read")))) { return false; }
		T.Tick(); const double Then = Own->HoursLeft;
		Own->DeadlineStardate += 10.0 / 24.0; T.Tick();
		TestTrue(TEXT("and as far off as it was then, not as at first"), Then < Left - 2.9 && FMath::IsNearlyEqual(Own->HoursLeft, Then, 0.01));
		// Over, by a calendar a few hours on from this one: it is not told of again. By one begun again, it is no bar to the next.
		T.Act(TEXT("Let")); TestFalse(TEXT("over"), Own->IsOpen());
		// (And over is over: found yet to come by a calendar put back, the board's is done with, and the star's own is not.)
		T.Tick(); Own = const_cast<FMission*>(&T.M()); TestFalse(TEXT("not done with by its own end"), Own->Marks.Contains(TEXT("DoneWith")));
		const double Came = Own->DeadlineStardate;
		Own->DeadlineStardate = T.S.Roster->GetStardate() + 0.5; Own->Marks.Add(TEXT("StarsOwn"));
		for (int32 k = 0; k < 4; ++k) { T.Tick(); }
		TestFalse(TEXT("the star's own comes again"), Own->Marks.Contains(TEXT("DoneWith")));
		Own->Marks.Remove(TEXT("StarsOwn"));
		for (int32 k = 0; k < 4; ++k) { T.Tick(); }
		TestTrue(TEXT("the board's does not"), Own->Marks.Contains(TEXT("DoneWith")));
		Own->Marks.Remove(TEXT("DoneWith")); Own->DeadlineStardate = Came;
		TArray<int32> Open; for (const FMission& Any : T.S.Missions->GetMissions()) { if (Any.IsOpen() && Any.Source == EMissionSource::Event) { Open.Add(Any.Id); } }
		for (const int32 Any : Open) { T.S.Missions->Abandon(Any, T.Reply); }
		Own = const_cast<FMission*>(&T.M());
		FWorldStorm Next = W; Next.ArrivesS = (T.S.Roster->GetExactHours() + 12.0) * 3600.0;
		Own->ClosedStardate = T.S.Roster->GetStardate() + 0.5; TestTrue(TEXT("nor the same one twice"), T.S.Missions->RaiseStorm(T.World, Next) < 0);
		Own->ClosedStardate = T.S.Roster->GetStardate() + 400.0; TestTrue(TEXT("but one after the calendar was begun again"), T.S.Missions->RaiseStorm(T.World, Next) >= 0);
	}
	{
		// When one is brought to the captain: hard enough, with the hours to do something about it, and nothing else in hand.
		FSystems S; const FString World = S.ChartedWithWorlds() + TEXT(" II");
		S.Missions->AdvanceSeconds(1.f, S.Ship(TEXT("Sol"), { World }));
		auto In = [&S](double Hours, float Strength) { FWorldStorm W; W.ArrivesS = (S.Roster->GetExactHours() + Hours) * 3600.0; W.LeftS = W.ArrivesS - 1.0e5; W.LastsS = 1.0e5; W.SpeedKmS = 1234.f; W.Strength = Strength; return W; };
		TestTrue(TEXT("not a weak one, nor one there is no time for, nor one that is days off"), S.Missions->RaiseStorm(World, In(12.0, 0.55f)) < 0 && S.Missions->RaiseStorm(World, In(6.0, 0.8f)) < 0 && S.Missions->RaiseStorm(World, In(30.0, 0.8f)) < 0);
		const int32 Id = S.Missions->RaiseStorm(World, In(12.5, 0.8f));
		if (!TestTrue(TEXT("but this"), Id >= 0)) { return false; }
		const FStormCase C = SlonkStarStorm::Taken(S.Missions->Find(Id)->Gauges);
		TestTrue(TEXT("the storm it was: when, how hard, how fast"), FMath::IsNearlyEqual(S.Missions->Find(Id)->HoursLeft, 12.5, 0.01) && FMath::IsNearlyEqual(C.Strength, 0.8f, 0.002f) && C.SpeedKmS == 1230 && S.Missions->Find(Id)->TargetName == World);
		TestTrue(TEXT("one at a time"), S.Missions->RaiseStorm(World, In(12.0, 0.9f)) < 0);
		FCrewShipState Clock; S.Roster->DevAdvanceHours(24, Clock); S.Missions->AdvanceSeconds(1.f, S.Ship(TEXT("Sol"), {}));
		TestFalse(TEXT("over"), S.Missions->Find(Id)->IsOpen());
		TArray<int32> Open; for (const FMission& M : S.Missions->GetMissions()) { if (M.IsOpen() && M.Source == EMissionSource::Event) { Open.Add(M.Id); } }
		FString Reply; for (const int32 Other : Open) { S.Missions->Abandon(Other, Reply); }
		TestTrue(TEXT("nor another so soon"), S.Missions->RaiseStorm(World, In(12.0, 0.9f)) < 0);
	}
	return true;
}

namespace
{
	/** An inquest on a burned world, with the ship there and the salvager called (or, asked for, not yet there). */
	struct FInquestUnderTest
	{
		FSystems S;
		FString World;
		int32 Id = -1;
		FMissionOutcome Out;
		FString Reply;
		FInquestUnderTest(EBurnedBy Cause, int32 Secret = 0, int32 Seed = 7, bool bThere = true, const TCHAR* Known = nullptr) : S(Seed)
		{
			World = S.ChartedWithWorlds() + TEXT(" II");
			if (Known) { S.Missions->DevRemember(Known); }
			IConsoleVariable* Case = IConsoleManager::Get().FindConsoleVariable(TEXT("slonk.Inquest.Case"));
			Case->Set((int32)Cause * 4 + Secret, ECVF_SetByCode);
			S.Missions->AdvanceSeconds(1.5f, S.Ship(TEXT("Sol")));
			Id = S.Missions->RaiseInquest(World);
			Case->Set(-1, ECVF_SetByCode);
			if (bThere) { Tick(); }
		}
		const FMission& M() const { return *S.Missions->Find(Id); }
		FInquestCase Case() const { return SlonkInquest::Taken(M().Gauges); }
		void Tick(bool bThere = true) { S.Missions->AdvanceSeconds(1.5f, S.Ship(TEXT("Sol"), bThere ? TArray<FString>{ World } : TArray<FString>())); }
		void Hours(int32 N, bool bThere = true) { FCrewShipState Clock; for (int32 k = 0; k < N; ++k) { S.Roster->DevAdvanceHours(1, Clock); Tick(bThere); } }
		/** False when it is refused; whether it was carried is in Out. */
		bool Act(const FString& Does)
		{
			const FMissionStage& St = *M().Current();
			for (int32 i = 0; i < St.Options.Num(); ++i) { if (St.Options[i].Does == FName(*Does)) { return S.Missions->Act(Id, i, Out, Reply); } }
			Reply = TEXT("no such act"); return false;
		}
		bool Carried(const FString& Does) { return Act(Does) && Out.bSuccess; }
		bool Offers(const TCHAR* Does) const { for (const FMissionOption& O : M().Current()->Options) { if (O.Does == FName(Does)) { return M().Offers(O); } } return false; }
		bool Over(EMissionState State, const TCHAR* Exit) const { return M().State == State && M().Exit == FName(Exit); }
	};
	/** The first ship of a dozen whose crew carry all of these, in order; null when none did. */
	TUniquePtr<FInquestUnderTest> InquestWith(EBurnedBy Cause, const TArray<FString>& Acts, const TCHAR* Known = nullptr)
	{
		for (int32 Seed = 1; Seed <= 12; ++Seed)
		{
			TUniquePtr<FInquestUnderTest> T = MakeUnique<FInquestUnderTest>(Cause, 0, Seed, true, Known);
			bool bAll = T->Id >= 0; for (const FString& A : Acts) { bAll = bAll && T->Carried(A); }
			if (bAll) { return T; }
		}
		return nullptr;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkInquestRulesTest, "Slonk.Missions.InquestRules", SLONK_TEST_FLAGS)
bool FSlonkInquestRulesTest::RunTest(const FString& Parameters)
{
	using B = EBurnedBy; using F = FInquestCase;
	const B Four[] = { B::War, B::Strangers, B::Fever, B::Works };
	const int32 Looks[] = { F::When, F::How, F::Ready };
	for (B Cause : Four)
	{
		for (int32 Secret = 0; Secret < 4; ++Secret)
		{
			FInquestCase C; C.Cause = Cause; C.Secret = Secret;
			TestFalse(TEXT("nothing is settled by nothing"), SlonkInquest::IsSettled(C));
			for (int32 a = 0; a < 3; ++a)
			{
				C.Found = Looks[a];
				int32 N = 0; for (B Could : Four) { N += SlonkInquest::Fits(C, Could) ? 1 : 0; }
				TestEqual(TEXT("one look leaves two of the four"), N, 2);
				TestTrue(TEXT("and one of them is what it was"), SlonkInquest::Fits(C, Cause) && !SlonkInquest::IsSettled(C));
				C.Found = Looks[a] | Looks[(a + 1) % 3];
				TestTrue(TEXT("any two looks settle it"), SlonkInquest::IsSettled(C) && SlonkInquest::Fits(C, Cause));
			}
			// What they wrote is what they believed: it settles nothing, but for a people who say that they did it themselves.
			C.Found = F::Record;
			TestTrue(TEXT("their own word for it"), SlonkInquest::IsSettled(C) == (SlonkInquest::Claim(C) == B::Fever));
			TestTrue(TEXT("nobody owns to what they did not do"), SlonkInquest::Claim(C) != B::Fever || Cause == B::Fever);
			C.Found = F::Metal; TestFalse(TEXT("nothing missing says little"), SlonkInquest::IsSettled(C));
			C.Found = 31;
			for (int32 Bit : { 1, 2, 4, 8, 16 }) { TestFalse(TEXT("nothing odd where nothing is"), SlonkInquest::FindingText(C, (F::EFinding)Bit).Contains(TEXT("One thing more"))); }
		}
		int32 Right = 0; for (int32 Secret = 0; Secret < 4; ++Secret) { FInquestCase C; C.Cause = Cause; C.Secret = Secret; Right += SlonkInquest::Claim(C) == Cause ? 1 : 0; }
		TestEqual(TEXT("they were right about it half the time"), Right, 2);
	}
	{
		// A world that was taken looks like one burned from outside, but that something in each report does not fit.
		FInquestCase C; C.Cause = B::Taken; C.Found = 7;
		TestTrue(TEXT("two things it could be, whatever is looked into"), SlonkInquest::Fits(C, B::Strangers) && SlonkInquest::Fits(C, B::Taken) && !SlonkInquest::IsSettled(C));
		for (int32 Bit : Looks) { TestTrue(TEXT("something odd in it"), SlonkInquest::FindingText(C, (F::EFinding)Bit).Contains(TEXT("One thing more"))); }
		for (int32 Bit : { 1, 2, 4, 8 }) { TestFalse(TEXT("and nobody says the name of it"), SlonkInquest::FindingText(C, (F::EFinding)Bit).Contains(TEXT("Borg"))); }
		C.Found = F::Metal; TestTrue(TEXT("what is missing settles it"), SlonkInquest::IsSettled(C) && !SlonkInquest::Fits(C, B::Strangers));
	}
	{
		// Of the worlds there are.
		int32 N[(int32)B::Count] = {}; const int32 All = 40000;
		for (int32 k = 0; k < All; ++k) { ++N[(int32)SlonkInquest::CauseOf((uint32)k * 7919u + 13u)]; }
		const float Want[] = { 0.25f, 0.25f, 0.25f, 0.125f, 0.125f };
		for (int32 k = 0; k < (int32)B::Count; ++k) { TestTrue(FString::Printf(TEXT("%s: %.3f of them"), SlonkInquest::SaidText(k), N[k] / (float)All), FMath::Abs(N[k] / (float)All - Want[k]) < 0.02f); }
	}
	int32 Best = -100;
	for (int32 k = 0; k < (int32)B::Count; ++k)
	{
		for (int32 Secret = 0; Secret < 4; ++Secret) for (int32 Found = 0; Found < 32; ++Found) for (int32 Said = F::Untold; Said < (int32)B::Count; ++Said) for (int32 Fate = 0; Fate < (int32)EAshesFate::Count; ++Fate)
		{
			FInquestCase C; C.Cause = (B)k; C.Secret = Secret; C.Years = 200 + Found; C.Found = Found; C.Said = Said; C.Fate = (EAshesFate)Fate;
			TArray<int32> Kept; SlonkInquest::Keep(C, Kept);
			if (!(SlonkInquest::Taken(Kept) == C)) { AddError(TEXT("not kept as it was")); return false; }
			Best = FMath::Max(Best, SlonkInquest::RegardNow(C) + SlonkInquest::RegardLater(C));
			const bool bWord = SlonkInquest::HoursTillWord(C) > 0.0;
			if (bWord != !SlonkInquest::WordText(C, TEXT("Vashti")).IsEmpty()) { AddError(TEXT("word of it, and nothing in it")); return false; }
			if (!bWord && SlonkInquest::RegardLater(C) != 0) { AddError(TEXT("regard for what nobody has word of")); return false; }
		}
		// What is said is worth the more for being known, and a wrong word is worse than none.
		FInquestCase C; C.Cause = (B)k; C.Fate = EAshesFate::Sealed; C.Found = 0; C.Said = k;
		const int32 Lucky = SlonkInquest::RegardLater(C);
		C.Said = (k + 1) % (int32)B::Count; const int32 Wrong = SlonkInquest::RegardLater(C);
		C.Said = F::Untold; const int32 Honest = SlonkInquest::RegardLater(C);
		C.Found = 31; const int32 Shy = SlonkInquest::RegardLater(C);
		C.Said = k; const int32 Known = SlonkInquest::RegardLater(C);
		TestTrue(FString::Printf(TEXT("%s: known %d, lucky %d, honest %d, shy %d, wrong %d"), SlonkInquest::SaidText(k), Known, Lucky, Honest, Shy, Wrong), Known > Lucky && Lucky > Honest && Honest > Shy && Shy > Wrong);
		TestTrue(TEXT("what there is to be afraid of is said"), SlonkInquest::IsDangerous((B)k) == (FCString::Strlen(SlonkInquest::HarmText((B)k)) > 0));
	}
	TestEqual(TEXT("the best there is of it"), Best, 50);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkInquestTest, "Slonk.Missions.Inquest", SLONK_TEST_FLAGS)
bool FSlonkInquestTest::RunTest(const FString& Parameters)
{
	using B = EBurnedBy;
	{
		// What each look asks of a fresh crew, over two dozen ships: something they mostly carry, and never for certain.
		TMap<FName, double> Odds; const int32 Ships = 24;
		for (int32 Seed = 1; Seed <= Ships; ++Seed)
		{
			FInquestUnderTest T(B::War, 0, Seed);
			for (const FMissionStage& St : T.M().Stages) { for (const FMissionOption& O : St.Options) { if (!O.bSure) { Odds.FindOrAdd(O.Does) += T.S.Missions->Odds(T.M(), O) / Ships; } } }
		}
		FString Said; for (const TPair<FName, double>& P : Odds) { Said += FString::Printf(TEXT(" %s %.2f"), *P.Key.ToString(), P.Value); }
		AddInfo(TEXT("the odds:") + Said);
		TestEqual(TEXT("five looks, and two ways to see somebody off"), Odds.Num(), 7);
		for (const TPair<FName, double>& P : Odds) { TestTrue(*FString::Printf(TEXT("%s is mostly carried, and not always: %.2f"), *P.Key.ToString(), P.Value), P.Value > 0.7 && P.Value < 0.99); }
	}
	{
		// Before she is there: days to come and look, and nothing lost by not coming.
		FInquestUnderTest T(B::War, 0, 7, false);
		if (!TestTrue(TEXT("raised"), T.Id >= 0 && T.M().State == EMissionState::Active)) { return false; }
		TestTrue(TEXT("nothing is to be done from here, and nobody has been called"), !T.Act(TEXT("When")) && !T.S.Missions->IsAtInquest() && T.M().PassHours == 0.0);
		TestTrue(TEXT("once to a world"), T.S.Missions->RaiseInquest(T.World) < 0);
		TestFalse(TEXT("nor is anything else kept from her by it"), UMissionSubsystem::IsInHand(T.M()));
		{
			// A storm comes to her all the same, till she has gone there.
			FInquestUnderTest W(B::War, 0, 7, false); const FString Other = W.S.ChartedWithWorlds(1) + TEXT(" II");
			FWorldStorm Storm; Storm.ArrivesS = (W.S.Roster->GetExactHours() + 12.5) * 3600.0; Storm.LeftS = Storm.ArrivesS - 1.0e5; Storm.LastsS = 1.0e5; Storm.SpeedKmS = 1234.f; Storm.Strength = 0.8f;
			W.Tick(false); TestTrue(TEXT("a storm, with an inquest open and not gone to"), W.S.Missions->RaiseStorm(Other, Storm) >= 0);
			FInquestUnderTest V(B::War); const FString Next = V.S.ChartedWithWorlds(1) + TEXT(" II");
			TestTrue(TEXT("and none with one in hand"), V.S.Missions->RaiseStorm(Next, Storm) < 0);
			// Nor does a buoy call anybody out of a loop in time.
			FInquestUnderTest L(B::War, 0, 7, false); const int32 Loop = L.S.Missions->DevSpawn(EMissionKind::TimeLoop, EMissionSource::Event);
			L.Tick(); TestTrue(TEXT("held, and nobody has been called"), Loop >= 0 && L.S.Missions->IsHeldInTime() && !L.M().Marks.Contains(TEXT("Come")) && L.M().IsOpen());
			TestFalse(TEXT("and nothing is begun there"), L.Act(TEXT("When")) || L.Act(TEXT("Say0")));
			const_cast<FMission&>(L.M()).DeadlineStardate = L.S.Roster->GetStardate() - 1.0; L.Tick();
			TestTrue(TEXT("nor does it run out on her"), L.M().IsOpen() && L.S.Missions->GetFailed() == 0);
		}
		T.Hours(71, false); TestTrue(TEXT("three days"), T.M().IsOpen());
		T.Hours(2, false); TestTrue(TEXT("and no more"), T.M().State == EMissionState::Expired && T.M().Regard == FMission::NoRegard);
		TestTrue(TEXT("nor is it raised again"), T.S.Missions->RaiseInquest(T.World) < 0);
		// Nor over the top of something else in hand.
		FSystems S; const FString D = S.ChartedWithWorlds(); S.Missions->AdvanceSeconds(1.5f, S.Ship(TEXT("Sol")));
		S.Missions->DevSpawn(EMissionKind::Anomaly, EMissionSource::Event);
		TestTrue(TEXT("one thing at a time"), S.Missions->RaiseInquest(D + TEXT(" II")) < 0);
	}
	{
		// A war, worked out: two looks, said, reported; and three days after, Starfleet's own people say the same.
		TUniquePtr<FInquestUnderTest> T = InquestWith(B::War, { TEXT("When"), TEXT("How") });
		if (!TestTrue(TEXT("a crew that carried both"), T.IsValid())) { return false; }
		TestTrue(TEXT("six hours of her ten are gone"), T->S.Missions->IsAtInquest() && FMath::IsNearlyEqual(T->M().HoursLeft, SlonkInquest::SalvagerHours - 6.0, 0.01));
		TestTrue(TEXT("what was found is on the board"), T->M().Current()->Text.Contains(TEXT("inside the one hour")) && T->M().Current()->Text.Contains(TEXT("It came down.")) && !T->Offers(TEXT("When")));
		TestFalse(TEXT("nobody thinks of the Borg"), T->Offers(TEXT("Say4")) || T->Act(TEXT("Say4")));
		const int32 Was = T->S.Missions->GetStanding();
		TestTrue(TEXT("said, and it is not known yet if it is so"), T->Act(TEXT("Say0")) && T->M().Stage == 1 && T->M().IsOpen() && T->M().Current()->Text.Contains(TEXT("a war among themselves")));
		TestTrue(TEXT("and what it was is not to be had from the board"), !T->M().Current()->Text.Contains(SlonkInquest::TruthText(B::War)) && !T->Out.Text.Contains(SlonkInquest::TruthText(B::War)));
		TestTrue(TEXT("she is not here to be seen off"), T->Offers(TEXT("Seal")) && !T->Offers(TEXT("SealHer")));
		TestTrue(TEXT("reported"), T->Act(TEXT("Seal")) && T->Out.bMissionOver && T->Over(EMissionState::Completed, TEXT("Sealed")));
		TestEqual(TEXT("worth something at once"), T->S.Missions->GetStanding() - Was, 10);
		TestTrue(TEXT("enough was found to serve at the next"), T->S.Missions->Remembers(TEXT("Burned.Read")) && UMissionSubsystem::RememberedText(T->M()).Len() > 0);
		const int32 Letters = T->S.Missions->GetInbox().Num();
		T->Hours(70, false); TestFalse(TEXT("no word yet"), T->S.Missions->Remembers(TEXT("Burned.War")));
		T->Hours(4, false);
		TestTrue(TEXT("it was a war"), T->S.Missions->Remembers(TEXT("Burned.War")) && T->S.Missions->GetInbox().Num() > Letters && T->M().Log.Last().Contains(TEXT("it is as our log has it")));
		TestEqual(TEXT("and worth more for being right, and known"), T->M().Regard, 40);
		T->Hours(80, false); TestEqual(TEXT("the once"), T->M().Regard, 40);
	}
	{
		// The next is the quicker for it.
		FInquestUnderTest T(B::Fever, 0, 7, true, TEXT("Burned.Read"));
		float Look = 0.f; for (const FMissionOption& O : T.M().Current()->Options) { if (O.Does == FName(TEXT("Ready"))) { Look = O.Hours; } }
		TestTrue(TEXT("two hours for a look"), Look == 2.f && T.M().Current()->Text.Contains(TEXT("done this before")));
	}
	{
		// Put down to somebody who was never there.
		FInquestUnderTest T(B::Fever);
		TestTrue(TEXT("said on nothing at all"), T.Act(TEXT("Say1")) && T.Act(TEXT("Seal")));
		T.Hours(74, false);
		TestTrue(TEXT("and it was not so"), T.M().Regard == -10 && T.S.Missions->Remembers(TEXT("Burned.Wrong")) && !T.S.Missions->Remembers(TEXT("Burned.Read")) && T.M().Log.Last().Contains(TEXT("not as our log has it")));
	}
	{
		// A world that was taken: nobody will say so till what is missing has been looked for.
		TUniquePtr<FInquestUnderTest> T = InquestWith(B::Taken, { TEXT("How") });
		if (!TestTrue(TEXT("a crew that carried it"), T.IsValid())) { return false; }
		TestTrue(TEXT("something odd, and no name to it"), T->Out.Text.Contains(TEXT("One thing more")) && !T->Offers(TEXT("Say4")));
		for (int32 k = 0; k < 3 && T->Offers(TEXT("Metal")); ++k) { if (!T->Act(TEXT("Metal"))) { break; } }
		if (T->Offers(TEXT("Say4")))
		{
			TestTrue(TEXT("said"), T->Act(TEXT("Say4")) && T->Act(TEXT("Seal")));
			T->Hours(74, false); TestTrue(TEXT("the most there is to be had of it"), T->M().Regard == 50 && T->S.Missions->Remembers(TEXT("Burned.Taken")));
		}
		else { AddError(TEXT("three tries at the metal, and none carried")); }
	}
	{
		// The hours run out by the clock, and she is there: no more looks, and she has to be seen off.
		FInquestUnderTest T(B::Works);
		T.Hours(9); TestTrue(TEXT("an hour left"), !T.M().Marks.Contains(TEXT("Here")) && T.M().HoursLeft < 1.01);
		TestTrue(TEXT("not the time for a look"), !T.Act(TEXT("How")) && T.Reply.Contains(TEXT("not the time")));
		T.Hours(2); TestTrue(TEXT("she is here"), T.M().Marks.Contains(TEXT("Here")) && T.M().IsOpen() && T.M().Current()->Text.Contains(TEXT("is here")));
		TestTrue(TEXT("nor for reading"), !T.Act(TEXT("Record")) && T.Reply.Contains(TEXT("is here")));
		TestTrue(TEXT("it can still be said"), T.Act(TEXT("SayNone")));
		TestTrue(TEXT("and she is in the way of the rest"), !T.Offers(TEXT("Seal")) && !T.Offers(TEXT("Quiet")) && T.Offers(TEXT("SealHer")) && T.Offers(TEXT("QuietHer")) && !T.Act(TEXT("Rob")));
		TestTrue(TEXT("the ship goes, and she has it"), (T.Tick(false), T.Over(EMissionState::Completed, TEXT("Stripped"))) && T.M().Regard == -5);
		T.Hours(50, false); TestTrue(TEXT("what killed them is still there to do it"), T.M().Regard == -15 && T.M().Log.Last().Contains(TEXT("It went.")));
		// She may go while there are hours in hand, and come back; and be let have it with nothing said.
		FInquestUnderTest U(B::Strangers); U.Hours(4, false); TestTrue(TEXT("away, and open"), U.M().IsOpen());
		U.Hours(8, false); TestTrue(TEXT("nobody ever said"), U.Over(EMissionState::Failed, TEXT("Stripped")) && U.M().Regard == -5);
		FInquestUnderTest G(B::Strangers); TestTrue(TEXT("given up is given to her"), G.S.Missions->Abandon(G.Id, G.Reply) && G.Over(EMissionState::Failed, TEXT("Stripped")));
	}
	{
		// Seen off, or not.
		bool bWent = false, bStayed = false;
		for (int32 Seed = 1; Seed <= 40 && !(bWent && bStayed); ++Seed)
		{
			FInquestUnderTest T(B::War, 0, Seed); T.Hours(11);
			if (!T.Act(TEXT("Say0")) || !T.Act(TEXT("QuietHer"))) { AddError(T.Reply); return false; }
			TestTrue(TEXT("one or the other"), T.Over(EMissionState::Completed, T.Out.bSuccess ? TEXT("Quiet") : TEXT("Stripped")));
			(T.Out.bSuccess ? bWent : bStayed) = true;
			if (T.Out.bSuccess) { TestTrue(TEXT("no regard for what nobody is told, and it is remembered"), T.M().Regard == 0 && T.M().FollowAtHours == 0.0 && T.S.Missions->Remembers(TEXT("Burned.Quiet"))); }
		}
		TestTrue(TEXT("both happen"), bWent && bStayed);
	}
	{
		// The best of it brought up; and left to her.
		FInquestUnderTest T(B::War); T.Act(TEXT("Say0")); const double Left = T.M().HoursLeft; const int32 Science = T.M().ScienceEarned;
		TestTrue(TEXT("two hours of it"), T.Act(TEXT("Rob")) && T.Over(EMissionState::Completed, TEXT("Robbed")) && T.M().Regard == -15 && T.M().ScienceEarned - Science == 250 && Left > 9.9);
		TestTrue(TEXT("and one of the things is awake"), T.Out.Text.Contains(TEXT("woken up")) && T.S.Missions->Remembers(TEXT("Burned.Armed")));
		FInquestUnderTest U(B::Strangers); U.Act(TEXT("Say1"));
		TestTrue(TEXT("hers"), U.Act(TEXT("Let")) && U.Over(EMissionState::Completed, TEXT("Let")) && U.M().Regard == -5);
		U.Hours(50, false); TestTrue(TEXT("sold, and nobody hurt by it"), U.M().Regard == -5 && U.M().Log.Last().Contains(TEXT("shoe")));
	}
	{
		// A calendar put back does not put her off, nor the word that comes after.
		FInquestUnderTest T(B::War); T.Hours(3); FMission* M = const_cast<FMission*>(&T.M()); const double Left = M->HoursLeft;
		M->DeadlineStardate += 10.0 / 24.0; T.Tick();
		TestTrue(TEXT("as far off as she was"), FMath::IsNearlyEqual(M->HoursLeft, Left, 0.01) && Left < 7.01);
		T.Act(TEXT("Say0")); T.Act(TEXT("Seal")); T.Tick(false);
		const double Word = M->FollowAtHours - T.S.Roster->GetHours();
		TestTrue(TEXT("three days to the word of it"), Word > 70.9 && Word < 72.1);
		M->FollowAtHours += 24.0 * 365.0; T.Tick(false);
		TestTrue(TEXT("and no more than that by any calendar"), M->FollowAtHours - T.S.Roster->GetHours() < 72.1);
		// Nor is one that she has not gone to open for years.
		FInquestUnderTest U(B::War, 0, 7, false); FMission* Far = const_cast<FMission*>(&U.M()); Far->DeadlineStardate += 365.0; U.Tick(false);
		TestTrue(TEXT("three days to come in"), Far->DeadlineStardate - U.S.Roster->GetStardate() < SlonkInquest::DaysToCome + 0.01);
	}
	{
		// Taken up again after a load, the ship is somewhere else, and it was nobody's order: what was found is kept, and there are
		// the days to go back in. The same with the salvager there, and with it said what burned them.
		TUniquePtr<FInquestUnderTest> T = InquestWith(B::War, { TEXT("How") });
		if (!TestTrue(TEXT("a crew that carried it"), T.IsValid())) { return false; }
		T->Hours(9); TestTrue(TEXT("she is here"), T->M().Marks.Contains(TEXT("Here")));
		const int32 Was = T->S.Missions->GetStanding();
		T->S.Missions->DevTakeUpAgain(); T->Tick(false); T->Tick(false);
		TestTrue(TEXT("open still, and nothing held against her"), T->M().IsOpen() && T->S.Missions->GetStanding() == Was && !T->M().Marks.Contains(TEXT("Here")) && T->M().Marks.Contains(TEXT("How")));
		TestTrue(TEXT("nor does it keep anything else from her"), !UMissionSubsystem::IsInHand(T->M()));
		T->Hours(30, false); T->Tick();
		TestTrue(TEXT("back, and there are ten hours again"), T->S.Missions->IsAtInquest() && FMath::IsNearlyEqual(T->M().HoursLeft, SlonkInquest::SalvagerHours, 0.01) && UMissionSubsystem::IsInHand(T->M()));
		T->Act(TEXT("Say0")); T->S.Missions->DevTakeUpAgain(); T->Tick(false); T->Tick(false);
		TestTrue(TEXT("said, and it stays said"), T->M().IsOpen() && T->M().Stage == 1 && T->Case().Said == 0);
		T->Hours(74, false); TestTrue(TEXT("not gone back to in three days, the salvager has it"), T->Over(EMissionState::Completed, TEXT("Stripped")) && T->M().Regard == -5);
		// Given up after a load, too, it is left to her: it was begun.
		FInquestUnderTest U(B::Strangers); U.Act(TEXT("SayNone")); U.S.Missions->DevTakeUpAgain(); U.Tick(false);
		TestTrue(TEXT("left to her"), U.S.Missions->Abandon(U.Id, U.Reply) && U.Over(EMissionState::Completed, TEXT("Stripped")));
		// (And loaded with the ship there, if ever she is, it goes on as it was.)
		FInquestUnderTest V(B::Strangers); V.Hours(3); const double Left = V.M().HoursLeft; V.S.Missions->DevTakeUpAgain(); V.Tick();
		TestTrue(TEXT("as it was"), FMath::IsNearlyEqual(V.M().HoursLeft, Left, 0.01));
	}
	{
		// What burned a world is the world's own: the same by whoever it is looked into.
		FSystems S, U(99); const FString World = S.ChartedWithWorlds() + TEXT(" II"); U.ChartedWithWorlds();
		S.Missions->AdvanceSeconds(1.5f, S.Ship(TEXT("Sol"))); U.Missions->AdvanceSeconds(1.5f, U.Ship(TEXT("Sol")));
		const int32 A = S.Missions->RaiseInquest(World), C = U.Missions->RaiseInquest(World);
		if (!TestTrue(TEXT("both raised"), A >= 0 && C >= 0)) { return false; }
		TestTrue(TEXT("the same"), SlonkInquest::Taken(S.Missions->Find(A)->Gauges) == SlonkInquest::Taken(U.Missions->Find(C)->Gauges));
	}
	return true;
}

namespace
{
	/** Something that still runs over a burned world, and the ship there (or, asked for, not yet). Nobody held an inquest on it. */
	struct FSentryUnderTest
	{
		FSystems S;
		FString World;
		int32 Id = -1;
		FMissionOutcome Out;
		FString Reply;
		bool bLow = false;
		FSentryUnderTest(ESentryWork Work, int32 Rule = 9, int32 Seed = 7, bool bThere = true, const TCHAR* Known = nullptr) : S(Seed)
		{
			World = S.ChartedWithWorlds() + TEXT(" II");
			if (Known) { S.Missions->DevRemember(Known); }
			IConsoleVariable* Case = IConsoleManager::Get().FindConsoleVariable(TEXT("slonk.Sentry.Case"));
			Case->Set((int32)Work * 100 + Rule, ECVF_SetByCode);
			S.Missions->AdvanceSeconds(1.5f, S.Ship(TEXT("Sol")));
			Id = S.Missions->RaiseSentry(World);
			Case->Set(-1, ECVF_SetByCode);
			if (bThere) { Tick(); }
		}
		const FMission& M() const { return *S.Missions->Find(Id); }
		FSentryState Now() const { return SlonkSentry::Taken(M().Gauges); }
		int32 Right() const { return SlonkSentry::Rule(Now().Secret).Ways; }   // (all three as it wants them, and the rest hidden)
		/** Something with that many of the three right. */
		int32 With(int32 N) const { for (int32 k = 0; k < SlonkSentry::Shows; ++k) { if (SlonkSentry::Rule(Now().Secret).Right(k) == N) { return k; } } return 0; }
		void Tick(bool bThere = true) { FMissionShipState St = S.Ship(TEXT("Sol"), bThere ? TArray<FString>{ World } : TArray<FString>()); St.bClearSpace = !bLow; S.Missions->AdvanceSeconds(1.5f, St); }
		void Hours(int32 N, bool bThere = true) { FCrewShipState Clock; for (int32 k = 0; k < N; ++k) { S.Roster->DevAdvanceHours(1, Clock); Tick(bThere); } }
		bool Act(const FName Does)
		{
			const FMissionStage& St = *M().Current();
			for (int32 i = 0; i < St.Options.Num(); ++i) { if (St.Options[i].Does == Does) { return S.Missions->Act(Id, i, Out, Reply); } }
			Reply = TEXT("no such act"); return false;
		}
		bool Act(const TCHAR* Does) { return Act(FName(Does)); }
		bool Carried(const TCHAR* Does) { return Act(Does) && Out.bSuccess; }
		bool Show(int32 Shown) { for (int32 k = 0; k < SlonkSentry::SignCount; ++k) { if ((((Now().Shown ^ Shown) >> k) & 1) != 0 && !Act(SlonkSentry::OrderName((ESentrySign)k))) { return false; } } return Now().Shown == Shown; }
		bool Offers(const TCHAR* Does) const { for (const FMissionOption& O : M().Current()->Options) { if (O.Does == FName(Does)) { return M().Offers(O); } } return false; }
		bool Over(EMissionState State, const TCHAR* Exit) const { return M().State == State && M().Exit == FName(Exit); }
		const FString& Board() const { return M().Current()->Text; }
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkSentryRulesTest, "Slonk.Missions.SentryRules", SLONK_TEST_FLAGS)
bool FSlonkSentryRulesTest::RunTest(const FString& Parameters)
{
	using W = ESentryWork; using L = ESentryLook;
	{
		// The ways it could have been made: all different, three signs to each, and never one that would let by whatever hides.
		TSet<int32> Seen;
		for (int32 k = 0; k < SlonkSentry::Rules; ++k)
		{
			const FSentryRule R = SlonkSentry::Rule(k);
			Seen.Add(R.Signs * 100 + R.Ways);
			TestTrue(TEXT("three signs, and a way to each"), FMath::CountBits64((uint32)R.Signs) == 3 && (R.Ways & ~R.Signs) == 0);
			TestTrue(TEXT("hiding does not do"), R.Right(0) < 3 && R.Right(R.Ways) == 3);
			TestTrue(TEXT("the one it wants and the one it does not see are what they are"), (R.Signs >> (int32)SlonkSentry::HintOf(R) & 1) == 1 && (R.Signs >> (int32)SlonkSentry::BlindOf(R) & 1) == 0);
		}
		TestEqual(TEXT("seventy of them"), Seen.Num(), SlonkSentry::Rules);
	}
	for (int32 w = 0; w < (int32)W::Count; ++w)
	{
		const W Work = (W)w;
		TestTrue(TEXT("what each cares about"), SlonkSentry::Cares(Work, false) == (Work != W::Gate) && SlonkSentry::Cares(Work, true) == (Work != W::Guard));
		int32 Solved[4] = {}, Known = 0; FRandomStream Draw(11);
		for (int32 Secret = 0; Secret < SlonkSentry::Secrets; ++Secret)
		{
			FSentryState S; S.Work = Work; S.Secret = Secret;
			const FSentryTrial First = SlonkSentry::First(S), Second = SlonkSentry::Second(S);
			if (!First.WasFiredOn() || !Second.WasFiredOn() || First.Shown == Second.Shown || First.Shown == (Second.Shown ^ (SlonkSentry::Shows - 1)) || First.Right() < 1 || Second.Right() < 1) { AddError(FString::Printf(TEXT("secret %d: what was seen before says nothing, or the same thing twice"), Secret)); return false; }
			S.Seen.Add(First);
			// What was seen of it leaves two things it could be; what they had sent up, or a probe, tells a gate from a gun, and what went up a guard from a gun.
			int32 Could = 0; for (int32 k = 0; k < (int32)W::Count; ++k) { Could += SlonkSentry::CouldBe(S, (W)k) ? 1 : 0; }
			if (Could != 2 || !SlonkSentry::CouldBe(S, Work)) { AddError(TEXT("the first of it leaves two things it could be")); return false; }
			{ FSentryState T = S; T.Seen.Add(SlonkSentry::Past(S, First.Shown)); T.Seen.Add(Second); int32 N = 0; for (int32 k = 0; k < (int32)W::Count; ++k) { N += SlonkSentry::CouldBe(T, (W)k) ? 1 : 0; } if (N != 1 || !SlonkSentry::CouldBe(T, Work)) { AddError(TEXT("a probe and their own word leave one")); return false; } }
			// Somebody who shows it whatever could still be right, with their word for it and three probes.
			S.Seen.Add(Second);
			for (int32 Probe = 0; Probe <= 3; ++Probe)
			{
				if (!SlonkSentry::Fits(S, SlonkSentry::Rule(Secret))) { AddError(TEXT("what it is fits what it has done")); return false; }
				if (SlonkSentry::IsSolved(S)) { for (int32 k = Probe; k <= 3; ++k) { ++Solved[k]; } break; }
				if (Probe == 3) { break; }
				TArray<int32> Fit; for (int32 k = 0; k < SlonkSentry::Rules; ++k) { if (SlonkSentry::Fits(S, SlonkSentry::Rule(k))) { Fit.Add(k); } }
				const FSentryTrial T = SlonkSentry::Past(S, SlonkSentry::Rule(Fit[Draw.RandRange(0, Fit.Num() - 1)]).Ways);
				S.Seen.Add(T); if (T.Right() == 3) { S.bPassed = true; }
			}
			// What is said to be certain is so.
			const FSentryRule Is = SlonkSentry::Rule(Secret);
			for (int32 k = 0; k < SlonkSentry::SignCount; ++k)
			{
				const int32 C = SlonkSentry::Certain(S, (ESentrySign)k), True = ((Is.Signs >> k) & 1) == 0 ? 2 : (Is.Ways >> k) & 1;
				if (C != -1 && C != True) { AddError(TEXT("said for certain, and not so")); return false; }
				Known += C != -1 ? 1 : 0;
			}
		}
		const float All = SlonkSentry::Secrets;
		AddInfo(FString::Printf(TEXT("work %d: known after 0, 1, 2, 3 probes: %.2f %.2f %.2f %.2f; %.1f signs of five certain at the end"), w, Solved[0] / All, Solved[1] / All, Solved[2] / All, Solved[3] / All, Known / All));
		TestTrue(TEXT("not given away at the start"), Solved[0] / All < 0.1f && Solved[1] / All < 0.6f);
		TestTrue(TEXT("and to be had by the end"), Solved[3] / All > 0.97f);
	}
	{
		// What it makes of a craft, by which way it goes; and once it has been fired on.
		FSentryState S; S.Secret = 9; const int32 Right = SlonkSentry::Rule(9).Ways;
		for (int32 w = 0; w < (int32)W::Count; ++w)
		{
			S.Work = (W)w; S.bRoused = false;
			for (int32 Shown = 0; Shown < SlonkSentry::Shows; ++Shown)
			{
				const FSentryTrial T = SlonkSentry::Past(S, Shown); const int32 N = SlonkSentry::Rule(9).Right(Shown);
				TestEqual(TEXT("told by what it does"), T.Right(), N);
				TestTrue(TEXT("and what is fired on going down does not come up"), (T.Up == L::None) == (T.Down >= L::AtOnce && T.Down <= L::Followed));
				TestTrue(TEXT("all three, and it lets it by"), (N == 3) == !T.WasFiredOn());
			}
			TestTrue(TEXT("the better shown, the fewer lost"), SlonkSentry::LostTo(L::AtOnce) > SlonkSentry::LostTo(L::Looked) && SlonkSentry::LostTo(L::Looked) > SlonkSentry::LostTo(L::Followed) && SlonkSentry::LostTo(L::Followed) > 0 && SlonkSentry::LostTo(L::LetBy) == 0 && SlonkSentry::LostTo(L::Unmoved) == 0);
			S.bRoused = true;
			TestTrue(TEXT("fired on, it looks at nothing first"), SlonkSentry::Look(S, Right, true) == (S.Work == W::Guard ? L::Unmoved : L::AtOnce) && SlonkSentry::Look(S, Right, false) == (S.Work == W::Gate ? L::Unmoved : L::AtOnce));
		}
	}
	// How it is left, what that is worth, and that it is kept as it was.
	int32 Best = -100, Worst = 100;
	for (int32 w = 0; w < (int32)W::Count; ++w) for (int32 Fate = 0; Fate < (int32)ESentryFate::Count; ++Fate) for (int32 People = 0; People <= 12; ++People) for (int32 Bits = 0; Bits < 512; Bits += 7)
	{
		FSentryState S; S.Work = (W)w; S.Fate = (ESentryFate)Fate; S.People = People; S.Secret = (Bits * 37 + People) % SlonkSentry::Secrets; S.Shown = (Bits + People) & 31; S.Probes = Bits % 4;
		S.bKnown = Bits & 1; S.bHint = Bits & 2; S.bUp = Bits & 4; S.bApart = Bits & 8; S.bRoused = Bits & 16; S.bDiggers = Bits & 32; S.bPassed = Bits & 64; S.bEye = Bits & 128; S.bSetOut = Bits & 256;
		S.Seen = { SlonkSentry::First(S), SlonkSentry::Second(S), SlonkSentry::Past(S, S.Shown) }; S.Seen.Last().Who = FSentryTrial::Came;
		TArray<int32> Kept; SlonkSentry::Keep(S, Kept);
		if (!(SlonkSentry::Taken(Kept) == S)) { AddError(TEXT("not kept as it was")); return false; }
		const bool bWord = SlonkSentry::HoursTillWord(S) > 0.0;
		if (bWord != !SlonkSentry::WordText(S, TEXT("Ashfall II")).IsEmpty()) { AddError(FString::Printf(TEXT("word of it, and nothing in it: %d %d"), w, Fate)); return false; }
		if (!bWord && SlonkSentry::RegardLater(S) != 0) { AddError(TEXT("regard for what nobody has word of")); return false; }
		if (S.Fate != ESentryFate::Open) { const int32 All = SlonkSentry::RegardNow(S) + SlonkSentry::RegardLater(S); Best = FMath::Max(Best, All); Worst = FMath::Min(Worst, All); }
	}
	TestEqual(TEXT("the best there is of it"), Best, 40);
	AddInfo(FString::Printf(TEXT("regard from %d to %d"), Worst, Best));
	for (int32 w = 0; w < (int32)W::Count; ++w)
	{
		// One of the two things it can be told is right, and it is not the same one for each; and broken up is worth less than either thing done right.
		FSentryState Told; Told.Work = (W)w; Told.bUp = true; Told.Fate = ESentryFate::Told; FSentryState Eased = Told, Broken = Told, Marked = Told; Eased.Fate = ESentryFate::Eased; Broken.Fate = ESentryFate::Broken; Marked.Fate = ESentryFate::Marked; Marked.bPassed = true;
		const auto Of = [](const FSentryState& S) { return SlonkSentry::RegardNow(S) + SlonkSentry::RegardLater(S); };
		TestTrue(TEXT("told that there is nobody left, a gun and a gate stop, and a guard stops too"), (Of(Told) > Of(Eased)) == ((W)w != W::Guard));
		TestTrue(FString::Printf(TEXT("work %d: right %d, marked %d, broken %d, wrong %d"), w, FMath::Max(Of(Told), Of(Eased)), Of(Marked), Of(Broken), FMath::Min(Of(Told), Of(Eased))), FMath::Max(Of(Told), Of(Eased)) > Of(Marked) && Of(Marked) > Of(Broken) && Of(Marked) > FMath::Min(Of(Told), Of(Eased)));
		// (Fired on, it is past being shown anything: what there was to put on a buoy is no use to anybody.)
		FSentryState Angry = Marked; Angry.bRoused = true;
		TestTrue(TEXT("and a buoy by one that has been fired on is worth less"), Of(Angry) == Of(Marked) - 10 && !SlonkSentry::IsTellable(Angry) && SlonkSentry::WordText(Angry, TEXT("Ashfall II")).Contains(TEXT("did not look at her")));
		// Gone away from with some of them lost in the camp already: a guard fires on nothing that goes up; and of nobody nothing is asked.
		FSentryState Gone; Gone.Work = (W)w; Gone.Fate = ESentryFate::Left; Gone.People = 9; Gone.Shown = SlonkSentry::Rule(Gone.Secret).Ways;
		TestTrue(TEXT("let by, those there were"), !SlonkSentry::WordText(Gone, TEXT("Ashfall II")).Contains(TEXT("fired")) && SlonkSentry::WordText(Gone, TEXT("Ashfall II")).Contains(TEXT("nine of the twelve")));
		Gone.bRoused = true; TestEqual(TEXT("fired on, or not, as it is what it is"), SlonkSentry::WordText(Gone, TEXT("Ashfall II")).Contains(TEXT("It fired.")), (W)w != W::Guard);
		Gone.People = 0; TestTrue(TEXT("nobody"), SlonkSentry::WordText(Gone, TEXT("Ashfall II")).Contains(TEXT("nobody to find")) && !SlonkSentry::WordText(Gone, TEXT("Ashfall II")).Contains(TEXT("asking what it is")));
		TestTrue(TEXT("and what it is, once known, says which"), FString(SlonkSentry::WorkText((W)w)).Contains((W)w == W::Guard ? TEXT("nobody left") : TEXT("thinks it has finished")));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkSentryTest, "Slonk.Missions.Sentry", SLONK_TEST_FLAGS)
bool FSlonkSentryTest::RunTest(const FString& Parameters)
{
	using W = ESentryWork;
	{
		// What each check asks of a fresh crew: something they mostly carry, and never for certain.
		TMap<FName, double> Odds; const int32 Ships = 24;
		for (int32 Seed = 1; Seed <= Ships; ++Seed) { FSentryUnderTest T(W::Gun, 9, Seed); for (const FMissionOption& O : T.M().Current()->Options) { if (!O.bSure) { Odds.FindOrAdd(O.Does) += T.S.Missions->Odds(T.M(), O) / Ships; } } }
		FString Said; for (const TPair<FName, double>& P : Odds) { Said += FString::Printf(TEXT(" %s %.2f"), *P.Key.ToString(), P.Value); }
		AddInfo(TEXT("the odds:") + Said);
		TestEqual(TEXT("two ways to find out, and a fight"), Odds.Num(), 3);
		for (const TPair<FName, double>& P : Odds) { TestTrue(*FString::Printf(TEXT("%s is mostly carried, and not always: %.2f"), *P.Key.ToString(), P.Value), P.Value > 0.7 && P.Value < 0.99); }
	}
	{
		// It wakes of an inquest: some days after all is known of the place, the once, and only where somebody has been let dig over something.
		for (const EBurnedBy Cause : { EBurnedBy::War, EBurnedBy::Strangers, EBurnedBy::Fever, EBurnedBy::Works, EBurnedBy::Taken }) for (const TCHAR* How : { TEXT("Seal"), TEXT("Quiet"), TEXT("Rob"), TEXT("Let") })
		{
			// (The days go by in a few long steps, and what else space has for her in them is given up. A fold in time cannot be, and
			// holds everything off as it should: a ship that meets one is not the ship for this.)
			const auto Woken = [](const FInquestUnderTest& T) -> const FMission* { for (const FMission& M : T.S.Missions->GetMissions()) { if (M.Kind == EMissionKind::Sentry) { return &M; } } return nullptr; };
			const auto Wait = [](FInquestUnderTest& T, int32 Hours) -> bool
			{
				T.S.Missions->DevQuiet(); FCrewShipState Clock; T.S.Roster->DevAdvanceHours(Hours, Clock);
				for (int32 k = 0; k < 4; ++k)
				{
					T.Tick(false); if (T.S.Missions->IsHeldInTime()) { return false; }
					TArray<int32> Ids; for (const FMission& M : T.S.Missions->GetMissions()) { if (UMissionSubsystem::IsInHand(M)) { Ids.Add(M.Id); } }
					for (const int32 Id : Ids) { T.S.Missions->Abandon(Id, T.Reply); }
				}
				for (const FMission& M : T.S.Missions->GetMissions()) { if (UMissionSubsystem::IsInHand(M)) { return false; } }
				return true;
			};
			bool bSeen = false;
			for (int32 Seed = 1; Seed <= 12 && !bSeen; ++Seed)
			{
				FInquestUnderTest T(Cause, 0, Seed); T.Act(TEXT("Say0")); if (!TestTrue(TEXT("the inquest closed"), T.Act(How) && !T.M().IsOpen())) { return false; }
				if (!Wait(T, 28)) { continue; }
				TestTrue(TEXT("not yet"), Woken(T) == nullptr);
				if (!Wait(T, 50) || !Wait(T, 95)) { continue; }
				bSeen = true;
				const bool bWants = SlonkSentry::Leaves(Cause) && FCString::Strcmp(How, TEXT("Quiet")) != 0;
				const FMission* M = Woken(T);
				TestTrue(*FString::Printf(TEXT("%s, %s: %s"), SlonkInquest::SaidText((int32)Cause), How, bWants ? TEXT("it wakes") : TEXT("nothing wakes")), (M != nullptr) == bWants);
				if (!M) { if (FCString::Strcmp(How, TEXT("Quiet")) == 0) { TestTrue(TEXT("and the log says why"), UMissionSubsystem::RememberedText(T.M()).Contains(TEXT("let sleep"))); } continue; }
				const FSentryState S = SlonkSentry::Taken(M->Gauges);
				TestTrue(TEXT("there, and of what burned them"), M->TargetName == T.World && S.Work == SlonkSentry::WorkOf(Cause) && S.bDiggers == (FCString::Strcmp(How, TEXT("Seal")) != 0));
				TestTrue(TEXT("what was dug up is of some use"), S.bHint == (Cause == EBurnedBy::War && FCString::Strcmp(How, TEXT("Rob")) == 0));
				TestTrue(TEXT("and the log is on the board"), M->Current()->Text.Contains(FCString::Strcmp(How, TEXT("Seal")) == 0 ? SlonkInquest::SaidText((int32)Cause) : TEXT("By our log what burned the cities was a war")));
				Wait(T, 200); int32 N = 0; for (const FMission& Each : T.S.Missions->GetMissions()) { N += Each.Kind == EMissionKind::Sentry ? 1 : 0; }
				TestEqual(TEXT("the once"), N, 1);
			}
			TestTrue(TEXT("a ship that nothing else held"), bSeen);
		}
	}
	{
		// Before she is there nothing is to be done; and nobody coming is as bad as going away.
		FSentryUnderTest T(W::Gun, 9, 7, false);
		if (!TestTrue(TEXT("raised"), T.Id >= 0 && T.M().State == EMissionState::Active && !UMissionSubsystem::IsInHand(T.M()))) { return false; }
		TestTrue(TEXT("nothing from here"), !T.Act(TEXT("Lift")) && !T.S.Missions->IsAtSentry() && T.M().PassHours == 0.0);
		TestTrue(TEXT("one at a time"), T.S.Missions->RaiseSentry(T.World) < 0);
		T.Hours(95, false); TestTrue(TEXT("near four days"), T.M().IsOpen());
		T.Hours(3, false); TestTrue(TEXT("and no more"), T.Over(EMissionState::Failed, TEXT("Left")) && T.M().Regard == -10 && T.Now().Lost() > 0);
		TestTrue(TEXT("she was never there to go away"), T.M().Log.ContainsByPredicate([](const FString& L) { return L.Contains(TEXT("we did not come")); }) && !T.M().Log.ContainsByPredicate([](const FString& L) { return L.Contains(TEXT("when we went")) || L.Contains(TEXT("gone away from")); }));
		TestFalse(TEXT("what became of them is not known"), T.M().Log.Last().Contains(TEXT("of the twelve")));
		T.Hours(50, false); TestTrue(TEXT("till there is word"), T.M().Log.Last().Contains(TEXT("of the twelve")) && T.M().Regard < -10);
	}
	{
		// A gun, worked out: their word, probes, the boat up with nobody hurt, and then the ship up to it, and it told the truth.
		FSentryUnderTest T(W::Gun);
		TestTrue(TEXT("eight hours, and held to them"), T.S.Missions->IsAtSentry() && UMissionSubsystem::IsInHand(T.M()) && FMath::IsNearlyEqual(T.M().HoursLeft, SlonkSentry::BoatHours, 0.01));
		TestTrue(TEXT("what it did to their boat is on the board, and what it could be"), T.Board().Contains(TEXT("Their boat, ")) && T.Board().Contains(TEXT("A gun, left by")) && T.Board().Contains(TEXT("A gate, shut")) && !T.Board().Contains(TEXT("A guard against")));
		TestTrue(TEXT("nothing is to be told it yet, nor is it to be left with people under it"), !T.Offers(TEXT("TellNone")) && !T.Offers(TEXT("Mark")));
		// (Their boat was only seen going up. The same shown it going down is something new, the once: a gate would not have turned.)
		TestTrue(TEXT("what it has seen going the one way only"), T.Act(TEXT("Probe")) && T.Now().Probes == 2 && !T.Board().Contains(TEXT("A gate, shut")));
		TestTrue(TEXT("not what it has seen already"), !T.Act(TEXT("Probe")) && T.Reply.Contains(TEXT("shown that already")) && T.Now().Probes == 2);
		const double Left = T.M().HoursLeft;
		TestTrue(TEXT("an order costs nothing"), T.Show(T.With(0)) && T.M().HoursLeft == Left);
		TestTrue(TEXT("one probe, one hour"), T.Act(TEXT("Probe")) && T.Out.Text.Contains(TEXT("fired at once")) && T.Now().Probes == 1 && FMath::IsNearlyEqual(T.M().HoursLeft, Left - 1.0, 0.01));
		TestTrue(TEXT("shown what it wants"), T.Show(T.Right()) && T.Act(TEXT("Probe")) && T.Now().bPassed && T.Board().Contains(TEXT("It lets that by.")));
		const int32 Was = T.S.Missions->GetStanding();
		TestTrue(TEXT("up they come"), T.Act(TEXT("Lift")) && T.Now().bUp && T.Now().People == 12 && T.M().IsOpen() && T.Out.Text.Contains(TEXT("All twelve")));
		TestTrue(TEXT("and there is no hurry"), T.M().PassHours == 0.0 && !T.Offers(TEXT("Lift")) && !T.Offers(TEXT("Fetch")) && !T.Offers(TEXT("Bay")) && T.Offers(TEXT("Mark")));
		T.Hours(30); TestTrue(TEXT("none at all"), T.M().IsOpen());
		TestTrue(TEXT("up to it, and it asks"), T.Act(TEXT("Meet")) && T.Out.Text.Contains(TEXT("whether it is over")) && T.Offers(TEXT("TellNone")) && T.Offers(TEXT("TellDone")) && T.Board().Contains(TEXT("It is a gun")));
		TestTrue(TEXT("told"), T.Act(TEXT("TellNone")) && T.Out.bMissionOver && T.Over(EMissionState::Completed, TEXT("Told")) && T.S.Missions->GetStanding() - Was == 25);
		TestTrue(TEXT("and it will serve at the next"), T.S.Missions->Remembers(TEXT("Runs.Known")) && UMissionSubsystem::RememberedText(T.M()).Len() > 0);
		const int32 Letters = T.S.Missions->GetInbox().Num();
		T.Hours(50, false); TestTrue(TEXT("two days after"), T.M().Regard == 35 && T.S.Missions->GetInbox().Num() > Letters && T.M().Log.Last().Contains(TEXT("second list")));
		T.Hours(60, false); TestEqual(TEXT("the once"), T.M().Regard, 35);
	}
	{
		// Up to it with the wrong thing shown: it is a blow to the ship, there is nothing in it for science, and it is not done twice.
		FSentryUnderTest T(W::Gun, 14); T.Show(T.With(1)); const int32 Was = T.M().ScienceEarned;
		TestTrue(TEXT("fired on"), T.Act(TEXT("Meet")) && T.Now().Seen.Last().Who == FSentryTrial::Came && T.M().ScienceEarned == Was);
		TestTrue(TEXT("and not again"), !T.Act(TEXT("Meet")) && T.Reply.Contains(TEXT("showing that")) && T.Now().Seen.Num() == 2);
		T.Show(T.Right()); TestTrue(TEXT("something else is another matter"), T.Act(TEXT("Meet")) && T.M().ScienceEarned == Was + 40 && !T.Offers(TEXT("Meet")));
	}
	{
		// The next is the quicker gone over.
		FSentryUnderTest T(W::Gate, 9, 7, true, TEXT("Runs.Known")); float H = 0.f; for (const FMissionOption& O : T.M().Current()->Options) { if (O.Does == FName(TEXT("Sound"))) { H = O.Hours; } }
		TestEqual(TEXT("an hour"), H, 1.f);
	}
	{
		// What is told it, each of the three, and what comes of it; with the people still under it, and out from under it by being told.
		const struct { W Work; const TCHAR* Does; int32 Regard; const TCHAR* Word; } Tells[] = {
			{ W::Gun, TEXT("TellNone"), 35, TEXT("second list") }, { W::Gun, TEXT("TellDone"), 10, TEXT("went home") }, { W::Gate, TEXT("TellNone"), 40, TEXT("Four thousand") }, { W::Gate, TEXT("TellDone"), 10, TEXT("sickness") },
			{ W::Guard, TEXT("TellNone"), 10, TEXT("fell on the camp") }, { W::Guard, TEXT("TellDone"), 40, TEXT("how it had done") } };
		for (const auto& Each : Tells)
		{
			FSentryUnderTest T(Each.Work, 23);
			TestTrue(TEXT("up to it, showing the right thing"), T.Act(TEXT("Bay")) && T.Show(T.Right()) && T.Act(TEXT("Meet")) && T.Offers(Each.Does));
			TestTrue(TEXT("told, and they come up"), T.Act(Each.Does) && T.Now().People == 12 && T.Now().bUp && T.M().State == EMissionState::Completed);
			T.Hours(50, false); TestTrue(*FString::Printf(TEXT("%s to one of kind %d: regard %d"), Each.Does, (int32)Each.Work, T.M().Regard), T.M().Regard == Each.Regard && T.M().Log.Last().Contains(Each.Word));
		}
	}
	{
		// Up they come showing it the wrong thing: the fewer lost the nearer it was. A guard does not turn, whatever it is shown.
		for (int32 N = 0; N <= 3; ++N)
		{
			FSentryUnderTest T(W::Gun, 31); T.Show(T.With(N)); T.Act(TEXT("Lift"));
			const int32 Want[] = { 8, 5, 2, 0 }; TestEqual(TEXT("lost"), T.Now().Lost(), Want[N]);
			TestTrue(TEXT("left, with a buoy"), T.Act(TEXT("Mark")) && T.Over(EMissionState::Completed, TEXT("Marked")) && T.M().Regard == 20 - 3 * Want[N]);
			T.Hours(50, false); TestTrue(TEXT("and that is as good as what there was to put on it"), T.M().Regard == 20 - 3 * Want[N] + (SlonkSentry::IsSolved(T.Now()) ? 5 : -5));
			FSentryUnderTest G(W::Guard, 31); G.Show(G.With(N)); TestTrue(TEXT("nothing to a guard"), G.Act(TEXT("Lift")) && G.Now().Lost() == 0 && G.Out.Text.Contains(TEXT("did not so much as turn")) == false && G.Out.Text.Contains(TEXT("does not so much as turn")));
		}
	}
	{
		// A gate, and what it was shut on: kept apart, or not.
		FSentryUnderTest T(W::Gate, 12); T.Show(T.Right());
		TestTrue(TEXT("down past a gate, and up"), T.Act(TEXT("Probe")) && T.Out.Text.Contains(TEXT("did not so much as turn")) && T.Out.Text.Contains(TEXT("let it by")) && !T.Board().Contains(TEXT("A gun, left")));
		TestTrue(TEXT("nobody had thought of it"), T.Act(TEXT("Lift")) && T.Out.Text.Contains(TEXT("three of ours")) && T.M().Marks.Contains(TEXT("Caught")));
		FSentryUnderTest U(W::Gate, 12); U.Show(U.Right()); TestTrue(TEXT("somebody had"), U.Act(TEXT("Bay")) && !U.Offers(TEXT("Bay")) && U.Act(TEXT("Lift")) && U.Out.Text.Contains(TEXT("kept apart")) && !U.M().Marks.Contains(TEXT("Caught")));
	}
	{
		// The ship goes for them herself: nobody of theirs is lost, whatever she shows. And she can be flown down past it, and up again.
		FSentryUnderTest T(W::Gun, 40); T.Show(T.With(1));
		TestTrue(TEXT("fetched"), T.Act(TEXT("Fetch")) && T.Now().Lost() == 0 && T.Now().bUp && T.Now().Seen.Last().Who == FSentryTrial::Ship);
		FSentryUnderTest U(W::Gate, 40); U.Show(U.With(2));
		U.bLow = true; U.Tick(); TestTrue(TEXT("down past a gate, and it does not turn"), U.Now().Seen.Last().Down == ESentryLook::Unmoved && U.Now().Seen.Last().Up == ESentryLook::None);
		TestTrue(TEXT("not from down here"), !U.Act(TEXT("Meet")) && U.Reply.Contains(TEXT("Not from down here")));
		TestTrue(TEXT("no going down where she is, nor up without her"), !U.Offers(TEXT("Lift")) && U.Board().Contains(TEXT("has still to go up past it")));
		TestTrue(TEXT("a short walk"), U.Act(TEXT("Fetch")) && U.Now().bUp && U.Now().Lost() == 0 && U.Out.Text.Contains(TEXT("short walk")));
		TestTrue(TEXT("and the board has it that she is under it still"), U.Board().Contains(TEXT("The ship is under it herself, and has still to go up past it")));
		U.bLow = false; U.Tick(); TestTrue(TEXT("and up again, and it fires on her"), U.Now().Seen.Last().Up == ESentryLook::Followed && U.Now().Seen.Num() == 2);
		{
			// (By the orders as they stood, and as their boat had it: it was seen going one way only, and she goes the other. Up again it is nothing new.)
			FSentryUnderTest A(W::Gate, 40); A.bLow = true; A.Tick();
			TestTrue(TEXT("what it made of her is on the board"), A.Now().Seen.Num() == 2 && A.Now().Seen.Last().Who == FSentryTrial::Ship && !A.Board().Contains(TEXT("A gun, left")));
			TestTrue(TEXT("and a probe would show nothing more"), SlonkSentry::IsSpent(A.Now(), A.Now().Shown) && !SlonkSentry::IsSpent(A.Now(), A.With(3)));
			A.bLow = false; A.Tick(); A.bLow = true; A.Tick(); TestEqual(TEXT("the once"), A.Now().Seen.Num(), 2);
			FSentryUnderTest B(W::Gate, 40); TestTrue(TEXT("a probe down past a gate, showing what their boat did"), B.Act(TEXT("Probe")) && B.Now().Seen.Last().Down == ESentryLook::Unmoved && !B.Board().Contains(TEXT("A gun, left")));
		}
		{
			// Down there when the cells are empty: it is a short walk, and there is always the time for that.
			FSentryUnderTest A(W::Gun, 40); A.bLow = true; A.Tick(); const_cast<FMission*>(&A.M())->HoursLeft = 0.0; A.Tick();
			TestTrue(TEXT("they come aboard"), A.M().IsOpen() && !A.Offers(TEXT("Lift")) && A.Act(TEXT("Fetch")) && A.Now().People == 12 && A.Now().bUp);
			// Taken up again from down there she is somewhere else, and the board says nothing of her being down there; nor has she gone by it when she comes.
			FSentryUnderTest B(W::Gun, 40); B.bLow = true; B.Tick(); const int32 Seen = B.Now().Seen.Num();
			B.S.Missions->DevTakeUpAgain(); B.bLow = false; B.Tick(false); B.Tick(false);
			TestTrue(TEXT("not down there"), B.M().IsOpen() && !B.M().Marks.Contains(TEXT("Low")) && !B.Board().Contains(TEXT("has still to go up")));
			B.Tick(); TestTrue(TEXT("there again, and above it"), B.S.Missions->IsAtSentry() && B.Offers(TEXT("Lift")) && B.Now().Seen.Num() == Seen);
			// And found the other way up from how she was left, over the same world.
			FSentryUnderTest C(W::Gun, 40); C.bLow = true; C.Tick(); C.S.Missions->DevTakeUpAgain(); C.bLow = false; C.Tick();
			TestTrue(TEXT("she has gone by nothing to be there"), C.Now().Seen.Num() == 2 && C.Now().Seen.Last().Up == ESentryLook::None && C.Offers(TEXT("Lift")));
		}
		// (One she came to low over the world has not been gone past.)
		FSentryUnderTest V(W::Gun, 40, 7, false); V.bLow = true; V.Tick(); V.Tick(); TestEqual(TEXT("there, and not gone past"), V.Now().Seen.Num(), 1);
	}
	{
		// Fired on: broken up, or roused; and with people under it that is theirs to pay for too.
		bool bBroke = false, bHeld = false;
		for (int32 Seed = 1; Seed <= 40 && !(bBroke && bHeld); ++Seed)
		{
			FSentryUnderTest T(W::Gun, 5, Seed); if (!T.Act(TEXT("Fire"))) { AddError(T.Reply); return false; }
			if (T.Out.bSuccess) { bBroke = true; TestTrue(TEXT("in pieces, and they are up"), T.Over(EMissionState::Completed, TEXT("Broken")) && T.M().Regard == 15 && T.M().FollowAtHours == 0.0 && T.Now().Lost() == 0); }
			else
			{
				bHeld = true; TestTrue(TEXT("roused, and three of them gone"), T.M().IsOpen() && T.Now().bRoused && T.Now().People == 9 && T.Board().Contains(TEXT("fired on")));
				TestTrue(TEXT("past being shown anything, or told"), !T.Offers(TEXT("Probe")) && !T.Offers(TEXT("Meet")) && !T.Offers(TEXT("TellNone")) && T.Offers(TEXT("Fire")));
				TestTrue(TEXT("nine of them, by the board"), T.Board().Contains(TEXT("There are *9* of them left")));
				T.Act(TEXT("Lift")); TestTrue(TEXT("and it does not look first"), T.Now().People == 1 && T.Out.Text.Contains(TEXT("one of the twelve aboard")) && !T.Offers(TEXT("Hear")));
				T.Act(TEXT("Mark")); TestTrue(TEXT("a buoy, to keep off"), T.Out.Text.Contains(TEXT("it has been fired on")) && T.Over(EMissionState::Completed, TEXT("Marked")));
			}
		}
		TestTrue(TEXT("both happen"), bBroke && bHeld);
		// Fetched from under one that has been fired on: it looked at nothing, and so says nothing of what it was shown.
		FSentryUnderTest F(W::Gun, 5); F.Show(F.Right()); F.S.Missions->SentryOutcome(F.Id, ESentryOutcome::Struck);
		TestTrue(TEXT("nothing of the three"), F.Act(TEXT("Fetch")) && F.Now().People == 12 && F.Out.Text.Contains(TEXT("fires on her as she goes down")) && !F.Out.Text.Contains(TEXT("of the three right")));
		// The same by her real guns.
		FSentryUnderTest G(W::Guard, 5); G.S.Missions->SentryOutcome(G.Id, ESentryOutcome::Struck);
		TestTrue(TEXT("roused"), G.Now().bRoused && G.Now().People == 12);
		G.S.Missions->SentryOutcome(G.Id, ESentryOutcome::Again); TestEqual(TEXT("again, and the camp too"), G.Now().People, 9);
		G.S.Missions->SentryOutcome(G.Id, ESentryOutcome::Broken); TestTrue(TEXT("broken"), G.Over(EMissionState::Completed, TEXT("Broken")) && G.M().Regard == 20 - 9 - 5);
		G.Hours(50, false); TestTrue(TEXT("and nothing sees to the stones"), G.M().Regard == 20 - 9 - 15 && G.M().Log.Last().Contains(TEXT("A stone came down")));
		G.S.Missions->SentryOutcome(G.Id, ESentryOutcome::Broken); TestEqual(TEXT("the once"), G.M().Regard, -4);
	}
	{
		// The hours go: there is time for orders, and for them to lift, and for nothing else. Gone away from, it is not known how they did.
		FSentryUnderTest T(W::Gate, 50); FMission* M = const_cast<FMission*>(&T.M()); M->HoursLeft = 0.5; T.Tick();
		TestTrue(TEXT("no time"), !T.Act(TEXT("Bay")) && T.Reply.Contains(TEXT("not the time")) && T.M().IsOpen());
		TestTrue(TEXT("orders"), T.Show(T.Right()) && T.M().IsOpen());
		const int32 Was = T.S.Missions->GetStanding(); T.Tick(false);
		TestTrue(TEXT("gone, with people under it"), T.Over(EMissionState::Failed, TEXT("Left")) && T.S.Missions->GetStanding() - Was == -10);
		T.Hours(50, false); TestTrue(TEXT("and the orders were the right ones"), T.M().Regard == -5 && T.M().Log.Last().Contains(TEXT("all twelve")));
		FSentryUnderTest U(W::Gun, 50); TestTrue(TEXT("given up is left to it"), U.S.Missions->Abandon(U.Id, U.Reply) && U.Over(EMissionState::Failed, TEXT("Left")));
	}
	{
		// Taken up again after a load the ship is somewhere else, and it was nobody's order: what was seen is kept, and the hours; and so
		// is a word that is still to come, by any calendar.
		FSentryUnderTest T(W::Gun, 60); T.Show(T.With(0)); T.Act(TEXT("Probe")); const double Left = T.M().HoursLeft;
		T.S.Missions->DevTakeUpAgain(); T.Tick(false); T.Tick(false);
		TestTrue(TEXT("open still"), T.M().IsOpen() && !UMissionSubsystem::IsInHand(T.M()) && T.Now().Seen.Num() == 2);
		T.Hours(30, false); T.Tick(); TestTrue(TEXT("back, and it is as it was"), T.S.Missions->IsAtSentry() && FMath::IsNearlyEqual(T.M().HoursLeft, Left, 0.01));
		T.Show(T.Right()); T.Act(TEXT("Lift")); T.S.Missions->DevTakeUpAgain(); T.Tick(false); T.Tick(false); T.Hours(20, false);
		TestTrue(TEXT("with nobody under it, too"), T.M().IsOpen()); T.Tick(); TestTrue(TEXT("no hours"), T.M().PassHours == 0.0 && T.M().Marks.Contains(TEXT("Come")));
		T.Act(TEXT("Mark")); T.Tick(false); FMission* M = const_cast<FMission*>(&T.M()); M->FollowAtHours += 24.0 * 365.0; T.Tick(false);
		TestTrue(TEXT("two days, and no more by any calendar"), M->FollowAtHours - T.S.Roster->GetHours() < SlonkSentry::WordHours + 0.1);
		FSentryUnderTest U(W::Gun, 60, 7, false); FMission* Far = const_cast<FMission*>(&U.M()); Far->DeadlineStardate += 365.0; U.Tick(false);
		TestTrue(TEXT("four days to come in"), Far->DeadlineStardate - U.S.Roster->GetStardate() < SlonkSentry::DaysToCome + 0.01);
		// And one she was still on her way to: where she was is not kept, so she has the days to come in from where she is, and no more.
		FSentryUnderTest V(W::Gun, 60, 7, false); V.Hours(80, false); V.S.Missions->DevTakeUpAgain(); V.Tick(false); V.Tick(false);
		TestTrue(TEXT("days again"), V.M().IsOpen() && V.M().DeadlineStardate - V.S.Roster->GetStardate() > SlonkSentry::DaysToCome - 0.1);
		V.Hours(90, false); TestTrue(TEXT("all of them"), V.M().IsOpen()); V.Hours(10, false); TestTrue(TEXT("and no more than those"), V.Over(EMissionState::Failed, TEXT("Left")));
	}
	{
		// An engine that is tried with the core cold takes her nowhere, and nobody has been left; with it lit, they have.
		FSentryUnderTest T(W::Gun, 60); FMissionShipState Tried = T.S.Ship(TEXT("Sol"), { T.World }); Tried.bAtWarp = true;
		T.S.Missions->DevPutCoreOut(6.0); T.S.Missions->AdvanceSeconds(1.5f, Tried); TestTrue(TEXT("here still"), T.M().IsOpen() && T.S.Missions->IsAtSentry());
		T.Tick(); FCrewShipState Clock; T.S.Roster->DevAdvanceHours(7, Clock); T.S.Missions->AdvanceSeconds(1.5f, Tried);
		TestTrue(TEXT("and gone"), T.Over(EMissionState::Failed, TEXT("Left")));
	}
	{
		// It is as far as it is: nobody is asked to be there in four days who could not be.
		FSentryUnderTest T(W::Gun, 60, 7, false); FMission* M = const_cast<FMission*>(&T.M());
		TestTrue(TEXT("four days where it is near"), M->ComeDays == SlonkSentry::DaysToCome && UMissionSubsystem::StarOf(T.World) + TEXT(" II") == T.World && UMissionSubsystem::StarOf(TEXT("Vulcan")).IsEmpty() && UMissionSubsystem::StarOf(TEXT("New Paris")).IsEmpty() && UMissionSubsystem::StarOf(TEXT("UFC 2923 II IV")) == TEXT("UFC 2923"));
		M->ComeDays = 11.0; M->DeadlineStardate = T.S.Roster->GetStardate() + 11.0; T.Hours(24 * 10, false);
		TestTrue(TEXT("eleven where it is not"), T.M().IsOpen()); T.Hours(26, false); TestTrue(TEXT("and no more"), T.Over(EMissionState::Failed, TEXT("Left")));
	}
	{
		// What a crew finds out by looking, and by asking.
		bool bSounded = false, bHeard = false;
		for (int32 Seed = 1; Seed <= 12 && !(bSounded && bHeard); ++Seed)
		{
			FSentryUnderTest T(W::Guard, 17, Seed);
			if (T.Carried(TEXT("Hear"))) { bHeard = true; TestTrue(TEXT("something before the boat"), T.Now().Seen.Num() == 2 && T.Now().Seen[1].Who == FSentryTrial::Before && !T.Offers(TEXT("Hear")) && T.Board().Contains(TEXT("A guard against")) && !T.Board().Contains(TEXT("A gun, left"))); }
			const int32 Ways = SlonkSentry::Ways(T.Now());
			if (T.Carried(TEXT("Sound"))) { bSounded = true; TestTrue(TEXT("what it is, and what it cannot see"), T.Now().bKnown && T.Now().bEye && SlonkSentry::Ways(T.Now()) <= Ways && T.Board().Contains(TEXT("It is a guard.")) && T.Board().Contains(TEXT("take notice of")) && !T.Offers(TEXT("Sound"))); }
			// (What it is for is known, and their boat was seen to be fired on: the same shown it again would say nothing more.)
			if (T.Now().bKnown) { T.Show(T.Now().Seen[0].Shown); TestTrue(TEXT("no more to be had by a probe"), !T.Act(TEXT("Probe")) && T.Reply.Contains(TEXT("shown that already"))); }
			if (T.Now().bEye) { TestTrue(TEXT("set out"), T.Act(TEXT("SetOut")) && !T.Offers(TEXT("SetOut")) && T.Board().Contains(TEXT("It takes no notice of"))); }
		}
		TestTrue(TEXT("both"), bSounded && bHeard);
	}
	return true;
}

namespace
{
	/** The book of a ship that got away from a burned world. Nobody held an inquest on it, unless one is asked for: said so, and left so. */
	struct FArkUnderTest
	{
		FSystems S;
		FString World, Star;
		int32 Id = -1;
		FMissionOutcome Out;
		FString Reply;
		FArkUnderTest(EBurnedBy Cause, int32 Seed = 7, const TCHAR* Say = nullptr, const TCHAR* How = nullptr) : S(Seed)
		{
			const FString Home = S.ChartedWithWorlds(); World = Home + TEXT(" II");
			S.Missions->AdvanceSeconds(1.5f, S.Ship(TEXT("Sol")));
			if (Say)
			{
				IConsoleVariable* Case = IConsoleManager::Get().FindConsoleVariable(TEXT("slonk.Inquest.Case")); Case->Set((int32)Cause * 4, ECVF_SetByCode);
				Id = S.Missions->RaiseInquest(World); Case->Set(-1, ECVF_SetByCode);
				S.Missions->AdvanceSeconds(1.5f, S.Ship(Home, { World })); Act(Say); Act(How);
			}
			IConsoleVariable* Of = IConsoleManager::Get().FindConsoleVariable(TEXT("slonk.Ark.Cause")); Of->Set((int32)Cause, ECVF_SetByCode);
			Id = S.Missions->RaiseArk(World); Of->Set(-1, ECVF_SetByCode);
			if (Id >= 0) { Star = Sky()[Now().Star].Name; }
			Tick();
		}
		const FMission& M() const { return *S.Missions->Find(Id); }
		FArkCase Now() const { return SlonkArk::Taken(M().Gauges); }
		TArray<FArkStar> Sky() const { return S.Missions->ArkSky(M()); }
		/** Out of warp at a star; nowhere in particular with none given. */
		void Tick(const FString& At = TEXT("Sol")) { S.Missions->AdvanceSeconds(1.5f, S.Ship(At)); }
		// (Weeks go by with nobody to play them: nothing else is to come up in the meantime, and hold her.)
		void Hours(int32 N, const FString& At = TEXT("Sol")) { S.Missions->DevQuiet(); FCrewShipState Clock; for (int32 k = 0; k < N; k += 6) { S.Roster->DevAdvanceHours(FMath::Min(6, N - k), Clock); Tick(At); } }
		/** All of them at a time, so that there is room for only one thing to come up in them. */
		void Leap(int32 N, const FString& At = TEXT("Sol")) { FCrewShipState Clock; S.Roster->DevAdvanceHours(N, Clock); Tick(At); }
		bool Act(const TCHAR* Does)
		{
			const FMissionStage& St = *M().Current();
			for (int32 i = 0; i < St.Options.Num(); ++i) { if (St.Options[i].Does == FName(Does)) { return S.Missions->Act(Id, i, Out, Reply); } }
			Reply = TEXT("no such act"); return false;
		}
		bool Offers(const TCHAR* Does) const { for (const FMissionOption& O : M().Current()->Options) { if (O.Does == FName(Does)) { return M().Offers(O); } } return false; }
		bool Over(EMissionState State, const TCHAR* Exit) const { return M().State == State && M().Exit == FName(Exit); }
		const FString& Board() const { return M().Current()->Text; }
		/** A star that she could have reached and did not. */
		FString Wrong() const { const TArray<FArkStar> Seen = Sky(); for (int32 i = 0; i < Seen.Num(); ++i) { if (i != Now().Star && SlonkArk::InReach(Seen, Now(), i)) { return Seen[i].Name; } } return FString(); }
		/** Found, and gone aboard that way. */
		bool Aboard(const TCHAR* Way) { Tick(Star); return M().Stage == 1 && Act(Way) && M().Stage == 2; }
	};
	const TCHAR* ArkWayName(EArkWay Way) { static const TCHAR* N[] = { TEXT("-"), TEXT("Door"), TEXT("Ends"), TEXT("Dark"), TEXT("Suits"), TEXT("Engine") }; return N[(int32)Way]; }
	constexpr EBurnedBy ArkCauses[] = { EBurnedBy::War, EBurnedBy::Strangers, EBurnedBy::Fever, EBurnedBy::Works };
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkArkRulesTest, "Slonk.Missions.ArkRules", SLONK_TEST_FLAGS)
bool FSlonkArkRulesTest::RunTest(const FString& Parameters)
{
	FSystems S; const TArray<FArkPlace> Chart = S.Missions->ArkChart();
	TestTrue(FString::Printf(TEXT("a chart: %d stars, few enough to keep in a number"), Chart.Num()), Chart.Num() >= 16 && Chart.Num() <= 31);
	int32 Homes = 0, Good = 0, Fair = 0; FString Said;
	int32 Asked = 0, Last = 0, Farthest = 0, Middle = 0, Many = 0;
	for (const FArkPlace& Home : Chart)
	{
		if (Home.bOurs) { continue; }
		++Homes;
		const TArray<FArkStar> Sky = SlonkArk::Sky(Chart, Home.Name);
		// Their sky: every other star in it once, from the brightest down.
		TSet<int32> Ranks; for (const FArkStar& Each : Sky) { if (Each.Rank > 0) { Ranks.Add(Each.Rank); } if (Each.Rank == 1 && Each.Off > 1.0e-3) { AddError(TEXT("the brightest is where it is")); } }
		TestTrue(TEXT("all but their own"), Ranks.Num() == Chart.Num() - 1 && Sky.ContainsByPredicate([&](const FArkStar& Each) { return Each.Name == Home.Name && Each.Rank == 0 && Each.Ly < 1.0e-6; }));
		TSet<int32> To;
		for (uint32 Seed = 0; Seed < 40; ++Seed)
		{
			FArkCase C = SlonkArk::Choose(Sky, Seed * 7919 + 3);
			if (!Sky.IsValidIndex(C.Star)) { AddError(TEXT("nowhere to go from ") + Home.Name); break; }
			const FArkStar& Went = Sky[C.Star];
			if (Went.bOurs || Went.Rank == 0 || Went.Hue < 0) { AddError(TEXT("no star to go to: ") + Went.Name); }
			// Every page is true of it, and the more that is read the fewer it could be.
			int32 First = 0, All = 0;
			for (int32 Lines = 0; Lines <= SlonkArk::AllLines; ++Lines)
			{
				C.Lines = Lines; const int32 Left = SlonkArk::Left(Sky, C);
				if (!SlonkArk::CouldBe(Sky, C, C.Star)) { AddError(TEXT("it is not what the book says")); }
				for (int32 k = 0; k < (int32)EArkLine::Count; ++k) { FArkCase More = C; More.Lines |= 1 << k; if (SlonkArk::Left(Sky, More) > Left) { AddError(TEXT("more could be it for knowing more")); } }
				if (Lines == 3) { First = Left; } if (Lines == SlonkArk::AllLines) { All = Left; }
			}
			if (Seed == 0) { Good += All == 1 && First >= 3 ? 1 : 0; Fair += All <= 2 && First >= 2 ? 1 : 0; Said += FString::Printf(TEXT(" %s to %s %d, %d;"), *Home.Name, *Went.Name, First, All); }
			// Nor does the look of the list say which: neither the last in reach, nor the farthest that a line or two leave, nor the middle of
			// the places that it could have for its brightness.
			{
				To.Add(C.Star); ++Asked; C.Lines = 3; bool bLast = true, bFar = true;
				for (int32 i = 0; i < Sky.Num(); ++i) { if (i != C.Star && Sky[i].Ly > Went.Ly) { bLast &= !SlonkArk::InReach(Sky, C, i); bFar &= !SlonkArk::CouldBe(Sky, C, i); } }
				Last += bLast ? 1 : 0; Farthest += bFar ? 1 : 0; Middle += C.Shift == 0 ? 1 : 0;
			}
			C.Lines = SlonkArk::AllLines;
			TestTrue(TEXT("in reach"), SlonkArk::InReach(Sky, C, C.Star) && SlonkArk::Reach(Went, C) >= Went.Ly && SlonkArk::Reach(Went, C) < Went.Ly + 13.0);
			// What is written in the table is what the lines go by: every star that a line leaves reads so, and every one that it does not.
			const FString Bright = SlonkArk::LineText(Sky, C, EArkLine::Bright), Sun = SlonkArk::LineText(Sky, C, EArkLine::Sun), Side = SlonkArk::LineText(Sky, C, EArkLine::Side);
			const int32 Lo = SlonkArk::Side(Went.Off) * 45;
			TestTrue(TEXT("no more than the range the book has"), Side.Contains(Lo == 0 ? FString(TEXT("less than 45")) : Lo == 135 ? FString(TEXT("135")) : FString::Printf(TEXT("between %d and %d"), Lo, Lo + 45)));
			// (From the first to the last of those that the line fits, by the words of the table. Ours are in the count, and are no answer.)
			FString From, UpTo; int32 Lo5 = 1000, Hi5 = 0;
			for (FArkStar Each : Sky)
			{
				if (Each.Rank <= 0) { continue; }
				Each.bOurs = false; const FString Row = SlonkArk::RowText(Each);
				if (SlonkArk::Fits(Each, Went, C, EArkLine::Bright))
				{
					FString Tail, Is; if (Each.Rank == 1) { Is = TEXT("brightest"); } else if (!Row.Split(TEXT("; the "), nullptr, &Tail, ESearchCase::CaseSensitive, ESearchDir::FromEnd) || !Tail.Split(TEXT(", "), &Is, nullptr)) { AddError(TEXT("no place in the row: ") + Row); }
					if (Each.Rank < Lo5) { Lo5 = Each.Rank; From = Is; } if (Each.Rank > Hi5) { Hi5 = Each.Rank; UpTo = Is; }
				}
				// A sun that the row has is a sun that the line can mean, whichever of the two it is.
				if (Each.Hue >= 0)
				{
					FString Wanted; Sun.Split(TEXT("that was *"), nullptr, &Wanted); Wanted.Split(TEXT("*"), &Wanted, nullptr);
					if (Row.Contains(Wanted) != SlonkArk::Fits(Each, Went, C, EArkLine::Sun)) { AddError(FString::Printf(TEXT("%s, and they wanted %s"), *Row, *Wanted)); }
				}
				if (Each.Rank == 1) { continue; }
				FString Rest, Deg; if (!Row.Split(TEXT(" degrees"), &Rest, nullptr) || !Rest.Split(TEXT(", "), nullptr, &Deg, ESearchCase::CaseSensitive, ESearchDir::FromEnd)) { AddError(TEXT("no degrees in the row")); continue; }
				if (SlonkArk::Side((double)FCString::Atoi(*Deg)) != SlonkArk::Side(Each.Off)) { AddError(FString::Printf(TEXT("%s reads as it is not: %s and %.3f"), *Each.Name, *Deg, Each.Off)); }
			}
			if (Bright != FString::Printf(TEXT("It was *from the %s to the %s* of the stars they had."), *From, *UpTo)) { AddError(FString::Printf(TEXT("%s And by the table, the %s to the %s"), *Bright, *From, *UpTo)); }
			// Come to and crossed off, one is no longer what it could be.
			for (int32 i = 0; i < Sky.Num(); ++i) { if (i != C.Star && SlonkArk::CouldBe(Sky, C, i)) { FArkCase D = C; D.Been = 1 << i; TestTrue(TEXT("one fewer"), SlonkArk::Left(Sky, D) == SlonkArk::Left(Sky, C) - 1); } }
		}
		Many += To.Num() > 1 ? 1 : 0;
		// The same asked twice; and never one that is ruled out.
		const FArkCase A = SlonkArk::Choose(Sky, 5), B = SlonkArk::Choose(Sky, 5, { A.Star });
		TestTrue(TEXT("the world's own"), A == SlonkArk::Choose(Sky, 5) && A.Star != B.Star);
	}
	AddInfo(FString::Printf(TEXT("of %d: %d the last in reach, %d the farthest by the first two lines, %d the middle of the five; %d of %d burned worlds with more than one star to it"), Asked, Last, Farthest, Middle, Many, Homes));
	TestTrue(TEXT("nor does the list give it away"), 4 * Last < Asked && 2 * Farthest < Asked && 3 * Middle < Asked);
	TestTrue(TEXT("nor is it the same star for everybody"), 4 * Many >= 3 * Homes);
	AddInfo(FString::Printf(TEXT("what the first two lines leave, and the whole book:%s"), *Said));
	TestTrue(FString::Printf(TEXT("%d of %d are a puzzle that the book answers, and %d nearly"), Good, Homes, Fair), 2 * Good >= Homes && 4 * Fair >= 3 * Homes);
	{
		// Who is there first, and what she takes.
		FArkCase C; C.Rival = 20;
		TestTrue(TEXT("nobody touched"), SlonkArk::PeopleAfter(C, 19.9) == FArkCase::Started && SlonkArk::RivalText(C, TEXT("Vasteel")).IsEmpty());
		int32 Was = FArkCase::Started; for (int32 Day = 20; Day < 90; ++Day) { const int32 N = SlonkArk::PeopleAfter(C, Day); if (N > Was || (Day - 20) % 3 == 0 && Day < 60 && N != Was - FArkCase::Load) { AddError(TEXT("a load every third day")); } Was = N; }
		TestTrue(TEXT("and some left, to the last"), Was == FArkCase::Started - FArkCase::Load * FArkCase::Loads && Was > 1000);
	}
	{
		// What each costs that is come to by the wrong way: as the design has it.
		struct FCost { EBurnedBy Cause; int32 Lost, Hurt; float Blow; };
		for (const FCost& Each : { FCost{ EBurnedBy::War, 1000, 0, 0.f }, FCost{ EBurnedBy::Strangers, 400, 0, 40.f }, FCost{ EBurnedBy::Fever, 0, 6, 0.f }, FCost{ EBurnedBy::Works, 1333, 2, 25.f } })
		{
			FArkCase C; C.Cause = Each.Cause; TestTrue(TEXT("what it costs"), SlonkArk::LostBy(C, EArkWay::Door) == Each.Lost && SlonkArk::HurtBy(C, EArkWay::Door) == Each.Hurt && SlonkArk::BlowBy(C, EArkWay::Door) == Each.Blow);
			const auto Says = [&C](EArkWay Way) { C.Way = Way; return SlonkArk::HerText(C); };
			const FString As = Says(EArkWay::None);
			TestTrue(TEXT("and what there is of her after it"), Says(SlonkArk::SafeWay(Each.Cause)) == As && (Says(EArkWay::Door) != As) == (Each.Blow > 0.f) && SlonkArk::IsBroken(C) == (Each.Cause == EBurnedBy::Works));
		}
		{
			// Who has their lamps out, and till when.
			FArkCase H; H.Cause = EBurnedBy::Strangers; const bool bAtFirst = SlonkArk::IsHiding(H, false), bCalled = SlonkArk::IsHiding(H, true);
			H.Way = EArkWay::Dark; const bool bWell = SlonkArk::IsHiding(H, true); H.Way = EArkWay::Door; const bool bIll = SlonkArk::IsHiding(H, false); H.Word = EArkWord::Gone; const bool bUntold = SlonkArk::IsHiding(H, true); H.Word = EArkWord::True;
			TestTrue(TEXT("lamps"), !bAtFirst && bCalled && !bWell && bIll && bUntold && !SlonkArk::IsHiding(H, true)); H = FArkCase(); TestFalse(TEXT("nobody else hides"), SlonkArk::IsHiding(H, true));
			H.Cause = EBurnedBy::War; H.Way = EArkWay::Ends; const FString Even = SlonkArk::AboardText(H); H.Way = EArkWay::Door; TestTrue(TEXT("halves, or not"), Even.Contains(TEXT("half on one side")) && !SlonkArk::AboardText(H).Contains(TEXT("half on one side")));
			H.Fate = EArkFate::Home; H.Word = EArkWord::Nothing; H.Place = EAshesFate::Sealed; TestFalse(TEXT("nobody calls home from there"), SlonkArk::WordText(H, TEXT("UFC 3415")).Contains(TEXT("still call home")));
		}
		FArkCase C; C.Cause = EBurnedBy::Works; C.Way = EArkWay::Engine; const FString Out = SlonkArk::AboardText(C); C.Way = EArkWay::Suits; TestTrue(TEXT("a fire put out, or gone"), Out.Contains(TEXT("The fire is out")) && !SlonkArk::AboardText(C).Contains(TEXT("The fire is out")));
		TestTrue(TEXT("how many"), SlonkArk::PeopleText(4000) == TEXT("four thousand") && SlonkArk::PeopleText(3000) == TEXT("three thousand") && SlonkArk::PeopleText(3600) == TEXT("three thousand and a good many") && SlonkArk::PeopleText(800) == TEXT("some eight hundred"));
	}
	int32 Best = -100, Worst = 100; TSet<int32> Safe; TSet<FString> Took;
	for (const EBurnedBy Cause : ArkCauses)
	{
		FArkCase C; C.Cause = Cause; C.Place = EAshesFate::Sealed; C.bSure = true;
		Safe.Add((int32)SlonkArk::SafeWay(Cause));
		TestTrue(TEXT("each has something to say, and something to be seen"), !SlonkArk::HailText(Cause).IsEmpty() && !SlonkArk::LookText(Cause).IsEmpty() && !SlonkArk::HarmText(Cause).IsEmpty() && !SlonkArk::AboardText(C).IsEmpty());
		for (int32 w = 1; w < (int32)EArkWay::Count; ++w)
		{
			const EArkWay Way = (EArkWay)w; const bool bCosts = SlonkArk::LostBy(C, Way) + SlonkArk::HurtBy(C, Way) + SlonkArk::BlowBy(C, Way) > 0;
			TestTrue(TEXT("one way in five costs nobody anything"), bCosts == (Way != SlonkArk::SafeWay(Cause)) && SlonkArk::LostBy(C, Way) < C.People);
		}
		C.Way = SlonkArk::SafeWay(Cause); C.Word = EArkWord::Log; Took.Add(SlonkArk::ToldText(C));
		for (int32 f = 1; f < (int32)EArkFate::Count; ++f) for (int32 w = 0; w < (int32)EArkWord::Count; ++w) for (int32 p = 1; p < (int32)EAshesFate::Count; ++p) for (int32 Log = -2; Log < 4; ++Log) for (int32 Way = 1; Way < (int32)EArkWay::Count; ++Way)
		{
			FArkCase D = C; D.Fate = (EArkFate)f; D.Word = (EArkWord)w; D.Place = (EAshesFate)p; D.bSure = D.Place == EAshesFate::Sealed; D.Said = Log; D.Way = (EArkWay)Way; D.Star = f; D.Been = Way * 37; D.Spare = 2 * (Log + 2); D.Shift = p % 5 - 2; D.Rival = 9 + p; D.People = 200 * p; D.bSky = w & 1; D.bLooked = f & 1; D.bWorked = p & 1; D.Lines = (f * 5 + w) & SlonkArk::AllLines;
			TArray<int32> Kept; SlonkArk::Keep(D, Kept); if (!(SlonkArk::Taken(Kept) == D)) { AddError(TEXT("not kept as it was")); return false; }
			// (Nobody is told by the log what the log does not say, nor has it put right where it is right.)
			if ((D.Word == EArkWord::Log && SlonkArk::LogSays(D) < 0) || (D.Word == EArkWord::True && SlonkArk::IsLogRight(D)) || (D.Word == EArkWord::Unsaid && D.Fate != EArkFate::Left && D.Fate != EArkFate::Missed)) { continue; }
			const int32 All = SlonkArk::RegardNow(D) + SlonkArk::RegardLater(D); Best = FMath::Max(Best, All); Worst = FMath::Min(Worst, All);
			if (D.Fate != EArkFate::Missed && SlonkArk::WordText(D, TEXT("UFC 3415")).IsEmpty()) { AddError(TEXT("no word of it")); }
			if (D.Word != EArkWord::Unsaid && SlonkArk::ToldText(D).IsEmpty()) { AddError(TEXT("told, and nothing comes of it")); }
			if (D.Fate == EArkFate::Left && SlonkArk::RegardLater(D) >= 0) { AddError(TEXT("thanks for having gone away from them")); }
			// The truth is worth more than saying nothing, and saying nothing more than what is not so.
			if (D.Fate != EArkFate::Left && D.Fate != EArkFate::Missed && D.Word == EArkWord::Log)
			{
				FArkCase Gone = D; Gone.Word = EArkWord::Gone; const int32 By = SlonkArk::RegardLater(D) - SlonkArk::RegardLater(Gone);
				if ((By > 0) != SlonkArk::IsLogRight(D)) { AddError(TEXT("the log is worth what it is worth")); }
			}
		}
	}
	TestTrue(TEXT("a different way for each, and each took it in their own way"), Safe.Num() == 4 && Took.Num() == 4 && !Safe.Contains((int32)EArkWay::Door));
	AddInfo(FString::Printf(TEXT("regard from %d to %d"), Worst, Best));
	TestTrue(TEXT("the best there is of it"), Best == 50 && Worst < -15);
	{
		// Where they go: which is best is not the same for all of them.
		const auto Of = [](EBurnedBy Cause, EArkFate Fate, EAshesFate Place) { FArkCase C; C.Cause = Cause; C.Way = SlonkArk::SafeWay(Cause); C.Place = Place; C.Said = (int32)Cause; C.Word = EArkWord::Log; C.Fate = Fate; return SlonkArk::RegardNow(C) + SlonkArk::RegardLater(C); };
		for (const EBurnedBy Cause : ArkCauses)
		{
			TestTrue(TEXT("home where it was kept for them, and never where it was sold"), Of(Cause, EArkFate::Home, EAshesFate::Sealed) > Of(Cause, EArkFate::Marked, EAshesFate::Sealed) && Of(Cause, EArkFate::Home, EAshesFate::Stripped) < Of(Cause, EArkFate::Mended, EAshesFate::Stripped));
			TestTrue(TEXT("ground is ground, and a buoy is not much"), Of(Cause, EArkFate::Settled, EAshesFate::Let) > Of(Cause, EArkFate::Mended, EAshesFate::Let) && Of(Cause, EArkFate::Marked, EAshesFate::Let) < Of(Cause, EArkFate::Mended, EAshesFate::Let));
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkArkTest, "Slonk.Missions.Ark", SLONK_TEST_FLAGS)
bool FSlonkArkTest::RunTest(const FString& Parameters)
{
	using B = EBurnedBy;
	{
		// What each check asks of a fresh crew: something they mostly carry, and never for certain.
		TMap<FName, double> Odds; const int32 Ships = 24;
		for (int32 Seed = 1; Seed <= Ships; ++Seed) { FArkUnderTest T(B::War, Seed); for (const FMissionStage& St : T.M().Stages) { for (const FMissionOption& O : St.Options) { if (!O.bSure) { Odds.FindOrAdd(O.Does) += T.S.Missions->Odds(T.M(), O) / Ships; } } } }
		FString Said; for (const TPair<FName, double>& P : Odds) { Said += FString::Printf(TEXT(" %s %.2f"), *P.Key.ToString(), P.Value); }
		AddInfo(TEXT("the odds:") + Said);
		TestEqual(TEXT("the book, and her engine"), Odds.Num(), 2);
		for (const TPair<FName, double>& P : Odds) { TestTrue(*FString::Printf(TEXT("%s is mostly carried, and not always: %.2f"), *P.Key.ToString(), P.Value), P.Value > 0.7 && P.Value < 0.99); }
	}
	{
		// The book: a line at a time, and their sky; and nowhere does the board say which star it is, nor will it be steered for.
		FArkUnderTest T(B::War); if (!TestTrue(TEXT("a book"), T.Id >= 0)) { return false; }
		TestTrue(TEXT("nowhere yet"), T.M().TargetKind == EMissionTarget::None && T.M().TargetName.IsEmpty() && T.M().Site == T.World && !UMissionSubsystem::IsInHand(T.M()) && !T.S.Missions->IsAtArk());
		TestTrue(TEXT("one at a time"), T.S.Missions->RaiseArk(T.World) == -1);
		TestTrue(TEXT("not a word of which"), !T.Board().Contains(T.Star) && T.Board().Contains(TEXT("light-years")) && !T.Offers(TEXT("Work")) && !T.Offers(TEXT("Buy")));
		TestTrue(TEXT("their sky"), T.Act(TEXT("Sky")) && !T.Offers(TEXT("Sky")) && T.Offers(TEXT("Work")));
		for (int32 i = 0; i < T.Sky().Num(); ++i) { TestTrue(TEXT("every star she could have reached, right or not, and no other"), T.Board().Contains(TEXT("*") + T.Sky()[i].Name + TEXT("*:")) == SlonkArk::InReach(T.Sky(), T.Now(), i)); }
		int32 Tries = 0; while (T.Offers(TEXT("Read")) && ++Tries < 20) { const int32 Was = T.Now().Lines; if (!T.Act(TEXT("Read"))) { break; } TestTrue(TEXT("a line, or none"), T.Out.bSuccess == (T.Now().Lines != Was)); }
		TestTrue(TEXT("all of it read"), T.Now().Lines == SlonkArk::AllLines && !T.Offers(TEXT("Read")) && !T.Board().Contains(TEXT("nobody can read yet")));
		const double Before = T.S.Roster->GetHours();
		TestTrue(TEXT("worked out, in a day"), T.Act(TEXT("Work")) && T.S.Roster->GetHours() - Before > 23.5 && T.Out.Text.Contains(T.Star));
		for (int32 i = 0; i < T.Sky().Num(); ++i) { TestTrue(TEXT("and only what it could be"), T.Board().Contains(TEXT("*") + T.Sky()[i].Name + TEXT("*:")) == SlonkArk::CouldBe(T.Sky(), T.Now(), i)); }
	}
	{
		// What there is at a star is told of when she is come to: anywhere but where the old ship is, who is to be found by herself.
		for (const bool bHers : { false, true })
		{
			// (A ship to each: what came up at the first would hold off what came up at the next.)
			FArkUnderTest T(B::War); T.Act(TEXT("Sky")); const FString At = bHers ? T.Star : T.Wrong();
			T.S.Exploration->AdvanceSeconds(3.f, T.S.Ship(At)); const FCatalogueEntry* E = T.S.Exploration->Find(At);
			TestTrue(*(TEXT("told of, or waiting: ") + At), E && E->State == EChartState::Charted && E->bContactRolled == (At != T.Star));
		}
	}
	{
		// To go there is the only way to know. Gone by at warp is not gone to; and nobody is found by going where she is not.
		FArkUnderTest T(B::War); T.Act(TEXT("Sky")); const FString Wrong = T.Wrong(); const int32 Was = T.S.Missions->GetStanding();
		if (!TestTrue(TEXT("somewhere else to look"), !Wrong.IsEmpty())) { return false; }
		FMissionShipState By = T.S.Ship(T.Star); By.bAtWarp = true; T.S.Missions->AdvanceSeconds(1.5f, By); TestEqual(TEXT("gone by"), T.M().Stage, 0);
		T.Tick(Wrong); TestTrue(TEXT("not there, and crossed off"), T.M().Stage == 0 && T.Now().Been != 0 && T.Board().Contains(TEXT("she is not: *") + Wrong) && !T.Board().Contains(TEXT("*") + Wrong + TEXT("*:")));
		TestTrue(TEXT("she is by one, and nothing comes up there before her"), T.S.Missions->IsArkBy(T.Star) && !T.S.Missions->IsArkBy(Wrong));
		const int32 Lines = T.M().Log.Num(); T.Tick(Wrong); T.Tick(TEXT("Sirius")); T.Tick(UMissionSubsystem::StarOf(T.World)); TestEqual(TEXT("said the once, and of no star that she could not be at"), T.M().Log.Num(), Lines);
		T.Tick(T.Star);
		TestTrue(TEXT("found"), T.M().Stage == 1 && T.S.Missions->TakeHelmStop() == EHelmStop::Rote && !T.S.Missions->IsArkBy(T.Star) && T.M().TargetKind == EMissionTarget::System && T.M().TargetName == T.Star && T.S.Missions->IsAtArk() && UMissionSubsystem::IsInHand(T.M()) && T.Now().People == FArkCase::Started && T.S.Missions->GetStanding() == Was);
		TestTrue(TEXT("nothing is known of her"), T.Board().Contains(TEXT("- Nothing.")) && T.Act(TEXT("Hail")) && T.Act(TEXT("Look")) && !T.Offers(TEXT("Look")) && T.Board().Contains(SlonkArk::LookText(B::War)) && !T.Board().Contains(TEXT("- Nothing.")));
	}
	{
		// The other ship that has read it goes there too, and what she has had by then she has had.
		FArkUnderTest T(B::Fever); const int32 Days = T.Now().Rival + 4;
		T.Hours(24 * Days); TestTrue(TEXT("the days are on the board"), T.Board().Contains(FString::Printf(TEXT("*%d days*"), Days)));
		T.Tick(T.Star); TestTrue(FString::Printf(TEXT("%d of them left"), T.Now().People), T.Now().People == FArkCase::Started - 2 * FArkCase::Load && T.Board().Contains(TEXT("was here before us")));
		FArkUnderTest U(B::Fever); U.Hours(24 * 90 + 6); TestTrue(TEXT("and after ninety nobody is looking"), U.Over(EMissionState::Expired, TEXT("Missed")) && U.M().Regard == FMission::NoRegard);
		TestTrue(TEXT("as the board had said"), T.S.Missions->GetMissions().Num() > 0 && FArkUnderTest(B::Fever).Board().Contains(TEXT("*90 days*")));
		// (No word of that, or of anything, reaches a ship in a loop in time. It is there when she is out of it.)
		FArkUnderTest V(B::Fever); V.S.Missions->DevSpawn(EMissionKind::TimeLoop, EMissionSource::Event); const_cast<FMission&>(V.M()).DeadlineStardate = V.S.Roster->GetStardate() - 1.0; const_cast<FMission&>(V.M()).ComeDays = 0.0;
		V.Tick(); TestTrue(FString::Printf(TEXT("not in there: %d, %s"), V.S.Missions->IsHeldInTime() ? 1 : 0, *V.M().Exit.ToString()), V.S.Missions->IsHeldInTime() && V.M().IsOpen());
	}
	{
		// A star that somebody of ours has gone to live by since is none of hers, and is on no list of what could be.
		FArkUnderTest T(B::War); T.Act(TEXT("Sky")); const FString Wrong = T.Wrong();
		T.S.Exploration->Chart(Wrong, false); T.S.Exploration->SetWorldsForTest(Wrong, { Wrong + TEXT(" I") }, { Wrong + TEXT(" I") });
		TestTrue(TEXT("on the list"), T.S.Missions->ArkMight(T.M()).ContainsByPredicate([&](const FArkStar& Each) { return Each.Name == Wrong; }));
		TestTrue(TEXT("settled"), T.S.Frontier->Settle(Wrong, 100.0, TEXT("elsewhere")) != nullptr);
		TestFalse(TEXT("and off it"), T.S.Missions->ArkMight(T.M()).ContainsByPredicate([&](const FArkStar& Each) { return Each.Name == Wrong; }));
		// Nor is one that she could have gone to from the first. But hers is hers, whoever has come there since.
		T.S.Exploration->Chart(T.Star, false); T.S.Exploration->SetWorldsForTest(T.Star, { T.Star + TEXT(" I") }, { T.Star + TEXT(" I") });
		TestTrue(TEXT("by hers"), T.S.Frontier->Settle(T.Star, 100.0, TEXT("elsewhere")) && T.S.Missions->ArkMight(T.M()).ContainsByPredicate([&](const FArkStar& Each) { return Each.Name == T.Star; }));
		TestTrue(TEXT("given up"), T.S.Missions->Abandon(T.Id, T.Reply));
		const int32 Next = T.S.Missions->RaiseArk(T.World); if (TestTrue(TEXT("and another"), Next >= 0)) { const FString To = T.Sky()[SlonkArk::Taken(T.S.Missions->Find(Next)->Gauges).Star].Name; TestTrue(TEXT("to neither"), To != Wrong && To != T.Star); }
	}
	for (const B Cause : ArkCauses)
	{
		// The one way that is safe; and what any other does.
		const EArkWay Safe = SlonkArk::SafeWay(Cause);
		FArkUnderTest T(Cause); TestTrue(TEXT("aboard"), T.Aboard(ArkWayName(Safe)));
		TestTrue(TEXT("nobody the worse"), T.Now().People == FArkCase::Started && T.Board().Contains(TEXT("four thousand")) && !T.Offers(TEXT("Home")) && !T.Offers(TEXT("Mend")) && !T.Offers(TEXT("Settle")));
		FArkUnderTest U(Cause); TestTrue(TEXT("aboard, at the door"), U.Aboard(TEXT("Door")));
		TestTrue(TEXT("what a word costs is on the board"), T.Board().Contains(TEXT("would remark on it")) && T.Board().Contains(TEXT("If we go to warp")));
		TestTrue(TEXT("and what it cost"), U.Now().People == FArkCase::Started - SlonkArk::LostBy(T.Now(), EArkWay::Door) && U.Out.Text.Contains(SlonkArk::HarmText(Cause)));
		// (Nobody had looked into it: there is nothing in the log, and what it was can be seen.)
		TestTrue(TEXT("nothing in the log"), !T.Offers(TEXT("TellLog")) && T.Offers(TEXT("TellTrue")) && T.Act(TEXT("TellTrue")) && T.Out.Text.Contains(TEXT("Our own log is put right")) && !T.Offers(TEXT("TellGone")) && T.Offers(TEXT("Home")) && T.Offers(TEXT("Mend")));
		TestTrue(TEXT("and what leaving them there costs"), T.Board().Contains(TEXT("A buoy")) && T.Board().Contains(TEXT("If we go to warp")));
		const int32 Was = T.S.Missions->GetStanding();
		TestTrue(TEXT("home, where it was kept"), T.Act(TEXT("Home")) && T.Over(EMissionState::Completed, TEXT("Home")) && T.S.Missions->GetStanding() - Was == 20);
		TestTrue(TEXT("nobody mends an engine that is gone"), U.Act(TEXT("TellTrue")) && U.Offers(TEXT("Mend")) == (Cause != B::Works) && U.Board().Contains(TEXT("no engine to be mended")) == (Cause == B::Works));
		const int32 Is = U.S.Missions->GetStanding(); U.Act(TEXT("Mark")); TestTrue(TEXT("a buoy, after that"), U.Over(EMissionState::Completed, TEXT("Marked")) && U.S.Missions->GetStanding() == Is);
		T.Hours(80); TestTrue(FString::Printf(TEXT("and the word of it: %d, %s"), T.M().Regard, *T.M().Log.Last()), T.M().Regard == 40 && T.M().FollowAtHours == 0.0 && T.M().Log.Last().Contains(TEXT("Word of it")));
	}
	{
		// What the log has: put down rightly and kept, or wrongly and sold.
		FArkUnderTest T(B::Works, 7, TEXT("Say3"), TEXT("Seal")); TestTrue(TEXT("on the board of the first"), T.M().Kind == EMissionKind::Ark && T.Now().bSure && T.Aboard(TEXT("Engine")) && T.Offers(TEXT("TellLog")) && !T.Offers(TEXT("TellTrue")));
		FArkUnderTest U(B::Works, 7, TEXT("Say0"), TEXT("Let"));
		TestTrue(TEXT("sold, and she has the pages"), !U.Now().bSure && U.Now().Rival < T.Now().Rival && U.Offers(TEXT("Buy")) && U.Now().Lines == 3);
		const int32 Was = U.S.Missions->GetStanding(); TestTrue(TEXT("bought"), U.Act(TEXT("Buy")) && U.Now().Lines == SlonkArk::AllLines && U.S.Missions->GetStanding() - Was == -5 && !U.Offers(TEXT("Buy")) && !U.Offers(TEXT("Read")));
		TestTrue(TEXT("our log, and what it was"), U.Aboard(TEXT("Engine")) && U.Offers(TEXT("TellLog")) && U.Offers(TEXT("TellTrue")) && U.Board().Contains(TEXT("a war among themselves")) && U.Board().Contains(TEXT("a thing of their own that failed")));
		TestTrue(TEXT("told what was not so"), U.Act(TEXT("TellLog")) && U.Out.Text.Contains(TEXT("not how they had heard it")) && U.Board().Contains(TEXT("that it was a war")));
		FArkUnderTest V(B::Fever, 7, TEXT("SayNone"), TEXT("Rob")); TestTrue(TEXT("a page more in our own hold; and nothing in the log"), V.Now().Has(EArkLine::Suns) && !V.Offers(TEXT("Buy")) && V.Aboard(TEXT("Suits")) && !V.Offers(TEXT("TellLog")) && V.Offers(TEXT("TellTrue")));
	}
	{
		// Ground, where there is some: a settlement from then on. And she can be mended, by a crew that has it in them.
		FArkUnderTest T(B::War); T.S.Exploration->Chart(T.Star, false); T.S.Exploration->SetWorldsForTest(T.Star, { T.Star + TEXT(" I"), T.Star + TEXT(" II") }, { T.Star + TEXT(" II") });
		TestTrue(TEXT("ground"), T.Aboard(TEXT("Ends")) && T.Act(TEXT("TellGone")) && T.Offers(TEXT("Settle")) && T.Act(TEXT("Settle")) && T.Over(EMissionState::Completed, TEXT("Settled")));
		const FSettlement* Theirs = T.S.Frontier->Find(T.Star, ESettlementKind::Colony); TestTrue(TEXT("and they are on it"), Theirs && Theirs->Population == FArkCase::Started && Theirs->World == T.Star + TEXT(" II") && !Theirs->Name.IsEmpty());
		FString Taken; TestFalse(TEXT("somebody's, now"), T.S.Frontier->CanSettle(T.Star, Taken));
		{
			// Ground that the captain has had settled since they were come to is not theirs to be given.
			FArkUnderTest U(B::War); U.S.Exploration->Chart(U.Star, false); U.S.Exploration->SetWorldsForTest(U.Star, { U.Star + TEXT(" I") }, { U.Star + TEXT(" I") });
			U.Aboard(TEXT("Ends")); U.Act(TEXT("TellGone")); U.S.Frontier->Settle(U.Star, 100.0, TEXT("elsewhere"));
			TestTrue(TEXT("nor given twice"), U.Offers(TEXT("Settle")) && U.Act(TEXT("Settle")) && U.M().IsOpen() && !U.Offers(TEXT("Settle")) && U.Out.Text.Contains(TEXT("they are ours")) && U.Board().Contains(TEXT("There is no ground here")));
		}
		bool bMended = false;
		for (int32 Seed = 1; Seed <= 12 && !bMended; ++Seed) { FArkUnderTest U(B::Strangers, Seed); U.Aboard(TEXT("Dark")); U.Act(TEXT("TellNothing")); for (int32 k = 0; k < 4 && U.M().IsOpen(); ++k) { U.Act(TEXT("Mend")); } if (!U.M().IsOpen()) { bMended = true; TestTrue(TEXT("mended, and gone"), U.Over(EMissionState::Completed, TEXT("Mended"))); U.Hours(80); TestTrue(TEXT("calling home still"), U.M().Regard == 25 + 5 && U.M().Log.Last().Contains(TEXT("still call home"))); } }
		TestTrue(TEXT("by somebody"), bMended);
	}
	{
		// Gone away from; given up; and the board given up before anybody is found, which is nobody's business but the captain's.
		FArkUnderTest T(B::War); T.Tick(T.Star); const int32 Was = T.S.Missions->GetStanding(); T.Tick(); TestTrue(TEXT("left"), T.Over(EMissionState::Failed, TEXT("Left")) && T.S.Missions->GetStanding() - Was == -10);
		FArkUnderTest U(B::War); U.Aboard(TEXT("Ends")); TestTrue(TEXT("given up"), U.S.Missions->Abandon(U.Id, U.Reply) && U.Over(EMissionState::Failed, TEXT("Left")) && U.M().Regard == -5);
		FArkUnderTest W(B::War); W.Aboard(TEXT("Ends")); W.Act(TEXT("TellTrue")); W.Tick(); W.Hours(80); TestTrue(FString::Printf(TEXT("no thanks for what they were told: %d"), W.M().Regard), W.Over(EMissionState::Failed, TEXT("Left")) && W.M().Regard == -10);
		FArkUnderTest V(B::War); const int32 Is = V.S.Missions->GetStanding(); TestTrue(TEXT("not gone to"), V.S.Missions->Abandon(V.Id, V.Reply) && V.M().State == EMissionState::Abandoned && V.S.Missions->GetStanding() == Is);
		V.Hours(80); TestTrue(TEXT("and not asked again"), !V.M().IsOpen());
	}
	{
		// Taken up again after a load. The days that have gone by have gone by, on any calendar; and one that was found is found, and
		// there are the days to go back to her in.
		// (A fold in time in the days that go by holds everything off, as it should: a ship that meets one is not the ship for this.)
		bool bSeen = false;
		for (int32 Seed = 1; Seed <= 12 && !bSeen; ++Seed)
		{
			FArkUnderTest T(B::War, Seed); T.Leap(24 * 5); FMission* M = const_cast<FMission*>(&T.M()); const double Gone = M->ComeDays;
			if (T.S.Missions->IsHeldInTime()) { continue; }
			TestTrue(TEXT("five days"), FMath::IsNearlyEqual(Gone, 5.0, 0.1));
			T.S.Missions->DevTakeUpAgain(); M->OfferedStardate += 40.0; T.Tick(); TestTrue(TEXT("five days still"), FMath::IsNearlyEqual(T.M().ComeDays, Gone, 0.01) && FMath::IsNearlyEqual(T.M().DeadlineStardate - T.S.Roster->GetStardate(), SlonkArk::DaysToFind - Gone, 0.1));
			T.Aboard(TEXT("Ends")); T.S.Missions->DevTakeUpAgain(); T.Tick(); T.Tick();
			TestTrue(TEXT("open, and nobody blamed"), T.M().IsOpen() && T.M().Stage == 2 && !T.S.Missions->IsAtArk() && !UMissionSubsystem::IsInHand(T.M()));
			TestTrue(TEXT("nothing from here"), !T.Act(TEXT("TellGone")));
			T.Leap(24); if (T.S.Missions->IsHeldInTime()) { continue; }
			bSeen = true; T.S.Missions->TakeHelmStop(); T.Tick(T.Star); TestTrue(TEXT("back, and no leg goes on from there by itself"), T.S.Missions->TakeHelmStop() == EHelmStop::Rote && T.S.Missions->IsAtArk() && T.Act(TEXT("TellGone")));
		}
		TestTrue(TEXT("a ship that nothing held"), bSeen);
		FArkUnderTest U(B::War); U.Tick(U.Star); U.S.Missions->DevTakeUpAgain(); U.Tick(); U.Tick(); U.Hours(24 * 12); TestTrue(TEXT("not gone back to"), U.Over(EMissionState::Failed, TEXT("Left")));
		// (And one taken up again with the ship there goes on as it was.)
		FArkUnderTest V(B::War); V.Tick(V.Star); V.S.Missions->DevTakeUpAgain(); V.Tick(V.Star); V.Tick(V.Star); TestTrue(TEXT("as it was"), V.M().Stage == 1 && V.S.Missions->IsAtArk());
	}
	{
		// A star that is given a name keeps its place, in the book and on the board.
		FArkUnderTest T(B::War); T.S.Exploration->Chart(T.Star, false); FString Why;
		if (TestTrue(TEXT("named"), T.S.Exploration->Name(T.Star, TEXT("Hazel"), Why))) { TestEqual(TEXT("the same star"), T.Sky()[T.Now().Star].Name, FString(TEXT("Hazel"))); T.Act(TEXT("Sky")); TestTrue(TEXT("and on the board"), T.Board().Contains(TEXT("*Hazel*:"))); T.Tick(TEXT("Hazel")); TestTrue(TEXT("and she is at it"), T.M().Stage == 1 && T.M().TargetName == TEXT("Hazel")); }
		// And a name that ends as a world's does is a name: the burned world's own star, and one on the list, called so with the board open.
		FArkUnderTest U(B::War); U.Act(TEXT("Sky")); const FString Home = UMissionSubsystem::StarOf(U.World), Wrong = U.Wrong(); const int32 Stars = U.S.Missions->ArkMight(U.M()).Num();
		if (TestTrue(TEXT("named so"), U.S.Exploration->Name(Home, TEXT("Sigma V"), Why)))
		{
			TestTrue(TEXT("the sky is the same sky"), U.M().Site == TEXT("Sigma V II") && U.S.Missions->StarBy(U.M().Site) == TEXT("Sigma V") && U.S.Missions->ArkMight(U.M()).Num() == Stars && Stars > 1);
			U.S.Exploration->Chart(Wrong, false); TestTrue(TEXT("the board has the name at once"), U.S.Exploration->Name(Wrong, TEXT("Tansy"), Why) && U.Board().Contains(TEXT("*Tansy*:")) && !U.Board().Contains(Wrong));
			U.Tick(U.Star); TestEqual(TEXT("and she is found"), U.M().Stage, 1);
		}
	}
	{
		// In a loop in time nothing that is read stays read, and no star is come to.
		FArkUnderTest T(B::War); T.S.Missions->DevSpawn(EMissionKind::TimeLoop, EMissionSource::Event);
		TestTrue(TEXT("not in here"), T.S.Missions->IsHeldInTime() && !T.Act(TEXT("Sky")) && T.Reply.Contains(TEXT("outlast the loop")));
		T.Tick(T.Star); TestEqual(TEXT("nor found"), T.M().Stage, 0);
	}
	{
		// How there comes to be a book: with the last word of an inquest where nothing is left running, or with the last word of what was;
		// and not where the place was let sleep, nor of one that was taken; and the once.
		for (const B Cause : { B::War, B::Strangers, B::Taken }) for (const TCHAR* How : { TEXT("Seal"), TEXT("Quiet"), TEXT("Let") })
		{
			const auto Find = [](const FInquestUnderTest& T, EMissionKind Kind) -> const FMission* { for (const FMission& M : T.S.Missions->GetMissions()) { if (M.Kind == Kind) { return &M; } } return nullptr; };
			const auto Wait = [](FInquestUnderTest& T, int32 Hours) -> bool
			{
				T.S.Missions->DevQuiet(); FCrewShipState Clock; T.S.Roster->DevAdvanceHours(Hours, Clock);
				for (int32 k = 0; k < 4; ++k)
				{
					T.Tick(false); if (T.S.Missions->IsHeldInTime()) { return false; }
					TArray<int32> Ids; for (const FMission& M : T.S.Missions->GetMissions()) { if (UMissionSubsystem::IsInHand(M)) { Ids.Add(M.Id); } }
					for (const int32 Id : Ids) { T.S.Missions->Abandon(Id, T.Reply); }
				}
				for (const FMission& M : T.S.Missions->GetMissions()) { if (UMissionSubsystem::IsInHand(M)) { return false; } }
				return true;
			};
			const bool bWants = Cause != B::Taken && FCString::Strcmp(How, TEXT("Quiet")) != 0;
			bool bSeen = false;
			for (int32 Seed = 1; Seed <= 16 && !bSeen; ++Seed)
			{
				FInquestUnderTest T(Cause, 0, Seed); T.Act(TEXT("Say0")); if (!TestTrue(TEXT("the inquest closed"), T.Act(How) && !T.M().IsOpen())) { return false; }
				if (!Wait(T, 80) || !Wait(T, 95)) { continue; }
				if (Cause == B::War && bWants)
				{
					// Something woke first, and there is no book till that is over.
					const FMission* Ring = Find(T, EMissionKind::Sentry); if (!Ring) { continue; }
					TestTrue(TEXT("one thing at a time"), Ring->IsOpen() && Find(T, EMissionKind::Ark) == nullptr);
					T.S.Missions->Abandon(Ring->Id, T.Reply);
					if (!Wait(T, 80)) { continue; }
				}
				if (!Wait(T, 95) || !Wait(T, 10)) { continue; }
				bSeen = true;
				const FMission* M = Find(T, EMissionKind::Ark);
				TestTrue(*FString::Printf(TEXT("%s, %s: %s"), SlonkInquest::SaidText((int32)Cause), How, bWants ? TEXT("a book") : TEXT("no book")), (M != nullptr) == bWants);
				if (!M) { continue; }
				const FArkCase C = SlonkArk::Taken(M->Gauges);
				TestTrue(TEXT("of that world, and what burned it"), M->Site == T.World && C.Cause == Cause && C.Said == 0 && C.bSure == (FCString::Strcmp(How, TEXT("Seal")) == 0) && (M->Astern == T.M().Astern) == (Cause == B::Strangers || FCString::Strcmp(How, TEXT("Seal")) == 0) && !M->Astern.IsEmpty());   // (she who took from it what killed her has read nothing since)
				Wait(T, 200); int32 N = 0; for (const FMission& Each : T.S.Missions->GetMissions()) { N += Each.Kind == EMissionKind::Ark ? 1 : 0; }
				TestEqual(TEXT("the once"), N, 1);
			}
			TestTrue(*FString::Printf(TEXT("a ship that nothing else held: %s, %s"), SlonkInquest::SaidText((int32)Cause), How), bSeen);
		}
	}
	return true;
}

namespace
{
	/** A people by every star of the catalogue, each with a year of its own; and nobody else looked for. */
	void CountPeoples(UExplorationSubsystem* X, const FString& Home)
	{
		int32 k = 0;
		TArray<FString> Stars; for (const FCatalogueEntry& E : X->GetCatalogue()) { Stars.Add(E.Designation); }
		for (const FString& D : Stars)
		{
			++k; TArray<FPeopleThere> There;
			{ FPeopleThere& P = There.AddDefaulted_GetRef(); P.World = D + TEXT(" III"); P.YearDays = 40.0 + 97.3 * (k * 5 % 11); P.Age = k % (int32)ETechAge::Count; if (D == Home) { P.World = D + TEXT(" II"); } }   // (those who lived on the place itself, as it was before)
			X->SetPeoplesForTest(D, There);
		}
	}

	struct FHandUnderTest
	{
		FSystems S;
		FString World;
		int32 Id = -1;
		FMissionOutcome Out;
		FString Reply;
		/** Asked of a world by the Index-th star of the catalogue: Kept as slonk.Hand.Kept has it. */
		FHandUnderTest(int32 Kept, int32 Seed = 7, int32 Index = 0) : S(Seed)
		{
			const FString Home = S.ChartedWithWorlds(Index); World = Home + TEXT(" II"); CountPeoples(S.Exploration, Home);
			S.Missions->AdvanceSeconds(1.5f, S.Ship(TEXT("Sol")));
			IConsoleVariable* Of = IConsoleManager::Get().FindConsoleVariable(TEXT("slonk.Hand.Kept")); Of->Set(Kept, ECVF_SetByCode);
			Id = S.Missions->RaiseHand(World); Of->Set(-1, ECVF_SetByCode);
			S.Missions->DevQuiet();   // (many days go by in these, and a ship that met something in them would be another test)
			Tick();
		}
		const FMission& M() const { return *S.Missions->Find(Id); }
		FHandCase Now() const { return SlonkHand::Taken(M().Gauges); }
		/** Over a world; nowhere in particular with none given. */
		void Tick(const FString& Over = FString()) { S.Missions->AdvanceSeconds(1.5f, Over.IsEmpty() ? S.Ship(TEXT("Sol")) : S.Ship(S.Missions->StarBy(Over), { Over })); }
		void Hours(int32 N, const FString& Over = FString()) { FCrewShipState Clock; for (int32 k = 0; k < N; k += 6) { S.Roster->DevAdvanceHours(FMath::Min(6, N - k), Clock); Tick(Over); } }
		bool Act(const TCHAR* Does)
		{
			const FMissionStage& St = *M().Current();
			for (int32 i = 0; i < St.Options.Num(); ++i) { if (St.Options[i].Does == FName(Does)) { return S.Missions->Act(Id, i, Out, Reply); } }
			Reply = TEXT("no such act"); return false;
		}
		bool Offers(const TCHAR* Does) const { for (const FMissionOption& O : M().Current()->Options) { if (O.Does == FName(Does)) { return M().Offers(O); } } return false; }
		bool Over(EMissionState State, const TCHAR* Exit) const { return M().State == State && M().Exit == FName(Exit); }
		const FString& Board() const { return M().Current()->Text; }
		FString Theirs() const { return M().Places.IsValidIndex(Now().Who) ? M().Places[Now().Who] : FString(); }
		bool ReadAll() { for (int32 k = 0; k < 40 && Offers(TEXT("Read")); ++k) { Act(TEXT("Read")); } return !Offers(TEXT("Read")); }
		/** Read, gone to, and asked that way. */
		bool Asked(EHandWay Way) { return ReadAll() && (Tick(Theirs()), M().Stage == 1) && Act(WayName(Way)) && M().Stage == 2; }
		static const TCHAR* WayName(EHandWay Way) { static const TCHAR* N[] = { TEXT("-"), TEXT("Ask"), TEXT("Among"), TEXT("Papers"), TEXT("Guests") }; return N[(int32)Way]; }
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkHandRulesTest, "Slonk.Missions.HandRules", SLONK_TEST_FLAGS)
bool FSlonkHandRulesTest::RunTest(const FString& Parameters)
{
	using K = EHandKept; using W = EHandWay; using D = EHandWord; using F = EHandFate;
	TestTrue(TEXT("a year is a year"), FMath::IsNearlyEqual(SlonkHand::YearDays(1.0, 1.0), 365.25, 0.01) && FMath::IsNearlyEqual(SlonkHand::YearDays(5.2, 1.0), 4331.0, 5.0) && SlonkHand::YearDays(0.1, 0.3) < 25.0);
	TestTrue(TEXT("whom there is to look for"), SlonkHand::Asks(EBurnedBy::Strangers) && SlonkHand::Asks(EBurnedBy::Taken) && !SlonkHand::Asks(EBurnedBy::War) && !SlonkHand::Asks(EBurnedBy::Fever) && !SlonkHand::Asks(EBurnedBy::Works));
	// The calendars, for a great many burned worlds and those who might live round about them: from two peoples to nine, with years of
	// five days and of fifty years.
	int32 Drawn = 0, None = 0, Easy = 0, Nearest = 0; int32 KeptAs[4] = {}, Whys[4] = {};
	FRandomStream R(4711);
	for (int32 n = 0; n < 4000; ++n)
	{
		TArray<FHandWitness> Near; const int32 Peoples = R.RandRange(2, 9), ByTheGlass = R.RandRange(0, 1) ? R.RandRange(20, 99) * 10 : R.RandRange(10, 100) * 100;
		for (int32 k = 0; k < 2; ++k) { FHandWitness& O = Near.AddDefaulted_GetRef(); O.World = k ? TEXT("Earth") : TEXT("Vulcan"); O.Ly = R.FRandRange(2.0, 45.0); O.Age = ETechAge::Starfaring; O.bOurs = true; }
		for (int32 k = 0; k < Peoples; ++k) { FHandWitness& O = Near.AddDefaulted_GetRef(); O.World = FString::Printf(TEXT("W%d"), k); O.Ly = R.FRandRange(0.0, 32.0); O.YearDays = FMath::Pow(10.0, R.FRandRange(0.7, 4.26)); O.Age = (ETechAge)R.RandRange(0, (int32)ETechAge::Count - 1); O.bMet = R.RandRange(0, 3) == 0; }
		const bool bTaken = n % 5 == 0; const TSet<FString> Not = { TEXT("W0") };
		TArray<FString> Worlds, Again; FHandCase C = SlonkHand::Draw(Near, bTaken ? EBurnedBy::Taken : EBurnedBy::Strangers, ByTheGlass, (uint32)n * 977u, Not, Worlds);
		if (!(SlonkHand::Draw(Near, C.Cause, ByTheGlass, (uint32)n * 977u, Not, Again) == C) || Again != Worlds) { AddError(TEXT("not the same twice")); break; }
		if (C.Rows.Num() == 0) { ++None; continue; }
		++Drawn;
		TArray<int32> Kept; SlonkHand::Keep(C, Kept); if (!(SlonkHand::Taken(Kept) == C)) { AddError(TEXT("not kept as it was")); break; }
		if (Worlds.Num() != C.Rows.Num() || C.Rows.Num() > SlonkHand::MostRows || (C.Who == INDEX_NONE) != bTaken) { AddError(TEXT("rows, and whose")); break; }
		if (FMath::Abs(C.Years - ByTheGlass) * 2 > SlonkHand::GlassUnit(ByTheGlass)) { AddError(TEXT("not what the glass had said")); }
		int32 Read = 0; for (int32 i = 0; i < C.Rows.Num(); ++i) { Read += C.HasRead(i); if (C.Rows[i].bOurs && !C.HasRead(i)) { AddError(TEXT("ours are known")); } }
		if (Read != 3 || C.HasRead(C.Who)) { AddError(TEXT("one of theirs has been read, and it is not the answer")); }
		if (!bTaken && (C.Rows[C.Who].bOurs || C.Rows[C.Who].Ly() > SlonkHand::FarthestLy || Worlds[C.Who] == TEXT("W0"))) { AddError(TEXT("nobody that it can have been")); }
		// Read in the order that they come in, or in any other: it is they as soon as theirs has been read, and never anybody else.
		for (int32 Order = 0; Order < 6; ++Order)
		{
			FHandCase E = C; TArray<int32> Left; for (int32 i = 0; i < C.Rows.Num(); ++i) { if (!C.HasRead(i)) { Left.Add(i); } }
			for (;;)
			{
				const int32 Found = SlonkHand::Found(E), Is = E.HasRead(C.Who) && C.Who != INDEX_NONE ? C.Who : INDEX_NONE;
				if (Found != Is) { AddError(FString::Printf(TEXT("%d: it was %d, and by what is read it is %d (too soon by %.1f)"), n, Is, Found, SlonkHand::TooSoon(E, FMath::Max(Found, Is)))); break; }
				if (Left.Num() == 0) { break; }
				const int32 At = Order == 0 ? 0 : R.RandRange(0, Left.Num() - 1); E.Read |= 1 << Left[At]; Left.RemoveAt(At);
			}
			if (SlonkHand::Unread(E) == 0 && !bTaken && SlonkHand::TooSoon(E, C.Who) < SlonkHand::SureYears - 0.01) { AddError(TEXT("too near to be sure of")); }
		}
		if (bTaken) { continue; }
		// Neither the first to have written of it, nor the nearest, is a way to guess.
		int32 First = 0, Close = INDEX_NONE; for (int32 i = 0; i < C.Rows.Num(); ++i) { if (C.Rows[i].YearsAgo() > C.Rows[First].YearsAgo()) { First = i; } if (!C.Rows[i].bOurs && (Close == INDEX_NONE || C.Rows[i].Tenths < C.Rows[Close].Tenths)) { Close = i; } }
		Easy += First == C.Who; Nearest += Close == C.Who; ++KeptAs[(int32)C.Kept]; ++Whys[(int32)C.Why];
		// As those keep it who can: to forget is for those who have heard of nobody since, to hide a thing takes a government, to be called
		// something to answer with, and a column a square to stand in.
		const ETechAge Age = (ETechAge)C.Rows[C.Who].Age; const bool bMet = Near.ContainsByPredicate([&](const FHandWitness& O) { return O.World == Worlds[C.Who] && O.bMet; });
		if (bMet != C.bMet || SlonkHand::IsOpen(C) != (bMet || Age == ETechAge::Starfaring) || SlonkHand::HasHuts(C) != (Age == ETechAge::Stone)) { AddError(TEXT("met, or not")); }
		if (bMet && Age == ETechAge::Stone) { AddError(TEXT("they would have asked us")); }
		if (C.Kept == K::Forgotten ? SlonkHand::IsOpen(C) : Age < (C.Kept == K::Proud ? ETechAge::Iron : C.Kept == K::Hidden || bMet ? ETechAge::Industrial : ETechAge::Modern)) { AddError(FString::Printf(TEXT("kept %d by those who could not, at age %d%s"), (int32)C.Kept, (int32)Age, bMet ? TEXT(", met") : TEXT(""))); }
	}
	const int32 Asked = KeptAs[0] + KeptAs[1] + KeptAs[2] + KeptAs[3];
	AddInfo(FString::Printf(TEXT("%d drawn, %d with too few; of %d, the first to write was they %d times, the nearest %d; kept %d %d %d %d, why %d %d %d %d"), Drawn, None, Asked, Easy, Nearest, KeptAs[0], KeptAs[1], KeptAs[2], KeptAs[3], Whys[0], Whys[1], Whys[2], Whys[3]));
	TestTrue(TEXT("mostly there is one"), Drawn > 3 * None);
	TestTrue(TEXT("not to be guessed by who wrote first, or lives nearest"), Easy * 3 < Asked && Nearest * 3 < Asked);
	for (int32 k = 0; k < 4; ++k) { TestTrue(TEXT("each of the ways that it is kept, and of the reasons"), KeptAs[k] * 12 > Asked && Whys[k] * 6 > Asked); }
	{
		TArray<FString> Worlds; TArray<FHandWitness> Near; FHandWitness O; O.World = TEXT("Vulcan"); O.Ly = 9.0; O.Age = ETechAge::Starfaring; O.bOurs = true; Near.Add(O); O.World = TEXT("Earth"); Near.Add(O); O.bOurs = false; O.World = TEXT("One"); O.Ly = 12.0; Near.Add(O);
		TestEqual(TEXT("one people alone cannot be told from nobody"), SlonkHand::Draw(Near, EBurnedBy::Strangers, 2400, 3, {}, Worlds).Rows.Num(), 0);
	}
	// How they keep it, and the one way of asking that goes with it.
	TSet<int32> Safe; TSet<FString> Said; int32 Best = -100, Worst = 100;
	for (int32 k = 0; k < (int32)K::Count; ++k)
	{
		for (const bool bMet : { true, false }) {
		FHandCase C; C.Kept = (K)k; C.bMet = bMet; Safe.Add((int32)SlonkHand::SafeWay(C.Kept));
		for (const FString& T : { SlonkHand::LookText(C.Kept), SlonkHand::HearText(C.Kept) }) { TestTrue(TEXT("something of its own to be seen, and heard"), !T.IsEmpty() && Said.Contains(T) == !bMet); Said.Add(T); }
		for (int32 w = 1; w < (int32)W::Count; ++w)
		{
			C.Way = (W)w; const bool bWell = C.Way == SlonkHand::SafeWay(C.Kept);
			TestTrue(TEXT("one way in four"), SlonkHand::HasBook(C) == bWell && SlonkHand::IsHarmed(C) != bWell && SlonkHand::WhyText(C).Contains(TEXT("nobody can tell us")) != bWell && (SlonkHand::AskedText(C) == SlonkHand::HarmText(C.Kept, C.Way)) != bWell && Said.Contains(SlonkHand::AskedText(C)) == !bMet);
			Said.Add(SlonkHand::AskedText(C));   // (of its own, whichever it is)
			for (const ETechAge Age : { ETechAge::Iron, ETechAge::Industrial, ETechAge::Modern })
			{
				FHandCase Row = C; Row.Rows.SetNum(1); Row.Rows[0].Age = (int32)Age; Row.Who = 0; const bool bNone = !bMet && !bWell && C.Way == W::Ask && C.Kept != K::Forgotten && Age < ETechAge::Modern;
				if (!SlonkHand::AskedText(Row).EndsWith(SlonkHand::AskedText(C)) || SlonkHand::AskedText(Row).Contains(TEXT("answer a call with")) != bNone) { AddError(TEXT("nobody answers who has nothing to do it with")); }
			}
			for (int32 y = 0; y < (int32)EHandWhy::Count; ++y) for (int32 d = 1; d < (int32)D::Count; ++d) for (int32 f = 1; f < (int32)F::Count; ++f) for (int32 p = 1; p < (int32)EAshesFate::Count; ++p)
			{
				C.Why = (EHandWhy)y; C.Word = (D)d; C.Fate = (F)f; C.Place = (EAshesFate)p; C.Kin = (EArkFate)(p % (int32)EArkFate::Count);
				const bool bMade = C.Fate == F::Bring || C.Fate == F::Amends || C.Fate == F::Log || C.Fate == F::Quiet || C.Fate == F::Left;
				// (What is not offered is not to be asked about: see the board.)
				if (!bMade || (C.Word == D::Few && (C.Kept == K::Mourned || C.Kept == K::Proud)) || (C.Fate == F::Amends && !SlonkHand::IsSorry(C))) { continue; }
				const int32 All = SlonkHand::RegardNow(C) + SlonkHand::RegardLater(C); Best = FMath::Max(Best, All); Worst = FMath::Min(Worst, All);
				if (SlonkHand::ToldText(C).IsEmpty() || SlonkHand::WordText(C, TEXT("There"), TEXT("Here"), TEXT("On"), TEXT("Ketch")).IsEmpty()) { AddError(TEXT("nothing comes of it")); }
				FHandCase Ill = C; Ill.Way = SlonkHand::SafeWay(C.Kept) == W::Ask ? W::Guests : W::Ask;
				if (bWell && All <= SlonkHand::RegardNow(Ill) + SlonkHand::RegardLater(Ill)) { AddError(FString::Printf(TEXT("asked badly, and none the worse: kept %d, why %d, word %d, fate %s"), k, y, d, SlonkHand::FateName(C.Fate))); }
				FHandCase Known = C; Known.bMet = true; const int32 First = SlonkHand::RegardNow(Known) - SlonkHand::RegardNow(C);
				if (First != 0 && (bMet || C.Fate == F::Quiet || (C.Way != W::Ask && C.Way != W::Guests) || First != 5)) { AddError(TEXT("to be the first they have heard of is what costs")); }
			}
		}
		}
	}
	TestTrue(TEXT("a different way for each"), Safe.Num() == 4);
	AddInfo(FString::Printf(TEXT("regard from %d to %d"), Worst, Best));
	TestTrue(TEXT("the best there is of it, and the worst"), Best == 50 && Worst < -15 && Worst >= -40);
	{
		// What is best is not the same for all of them: to be told is good for those who know, and not for those who do not.
		const auto Of = [](K Kept, D Word, F Fate, EHandWhy Why = EHandWhy::Fear, EAshesFate Place = EAshesFate::Sealed) { FHandCase C; C.Kept = Kept; C.Way = SlonkHand::SafeWay(Kept); C.Word = Word; C.Fate = Fate; C.Why = Why; C.Place = Place; C.Kin = EArkFate::Home; C.bMet = true; return SlonkHand::RegardNow(C) + SlonkHand::RegardLater(C); };
		TestTrue(TEXT("those who sing are better left to sing"), Of(K::Forgotten, D::None, F::Log) > Of(K::Forgotten, D::All, F::Log) && Of(K::Forgotten, D::None, F::Log) > Of(K::Forgotten, D::None, F::Bring));
		TestTrue(TEXT("and those who mourn are glad to be asked"), Of(K::Mourned, D::All, F::Amends) > Of(K::Mourned, D::None, F::Log) && Of(K::Mourned, D::All, F::Bring) > Of(K::Mourned, D::All, F::Log));
		TestTrue(TEXT("those who are proud of it know of it, and are not sorry"), Of(K::Proud, D::None, F::Bring) < Of(K::Proud, D::None, F::Log) && [&]() { FHandCase C; C.Kept = K::Proud; C.Way = W::Guests; C.Word = D::None; C.Fate = F::Bring; const FString T = SlonkHand::WordText(C, TEXT("There"), TEXT("Here"), TEXT("On"), TEXT("Ketch")); return SlonkHand::IsAware(C) && !SlonkHand::IsSorry(C) && T.Contains(TEXT("the speech read to them")) && !T.Contains(TEXT("did not know")); }());
		TestTrue(TEXT("there is no good way to say that they had wanted the place"), Of(K::Proud, D::All, F::Bring, EHandWhy::Want) < Of(K::Proud, D::All, F::Amends) && Of(K::Proud, D::All, F::Bring) >= Of(K::Proud, D::All, F::Amends));
		TestTrue(TEXT("nor much left to be looked after, where it was sold"), Of(K::Mourned, D::All, F::Amends, EHandWhy::Fear, EAshesFate::Stripped) < Of(K::Mourned, D::All, F::Bring, EHandWhy::Fear, EAshesFate::Stripped));
		for (int32 k = 0; k < 4; ++k) { TestTrue(TEXT("nothing is worse than nothing said"), Of((K)k, D::None, F::Quiet) < Of((K)k, D::None, F::Log)); }
		FHandCase T; T.Cause = EBurnedBy::Taken; const auto Went = [&T](F Fate, bool bTraced) { T.Fate = Fate; T.bTraced = bTraced; return SlonkHand::RegardNow(T) + SlonkHand::RegardLater(T); };
		TestTrue(TEXT("what went by is Command's to hear of, and the better for what is known of it"), Went(F::Coded, true) > Went(F::Coded, false) && Went(F::Coded, false) > Went(F::Warned, true) && Went(F::Warned, false) > 0 && Went(F::Quiet, true) < 0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkHandTest, "Slonk.Missions.Hand", SLONK_TEST_FLAGS)
bool FSlonkHandTest::RunTest(const FString& Parameters)
{
	using K = EHandKept; using W = EHandWay;
	{
		// What each check asks of a fresh crew: something they mostly carry, and never for certain.
		TMap<FName, double> Odds; const int32 Ships = 24;
		for (int32 Seed = 1; Seed <= Ships; ++Seed) { FHandUnderTest T(0, Seed); if (T.Id < 0) { AddError(TEXT("no drawer")); return false; } for (const FMissionStage& St : T.M().Stages) { for (const FMissionOption& O : St.Options) { if (!O.bSure) { Odds.FindOrAdd(O.Does) += T.S.Missions->Odds(T.M(), O) / Ships; } } } }
		FString Said; for (const TPair<FName, double>& P : Odds) { Said += FString::Printf(TEXT(" %s %.2f"), *P.Key.ToString(), P.Value); }
		AddInfo(TEXT("the odds:") + Said);
		TestEqual(TEXT("a calendar, and to listen along a line"), Odds.Num(), 2);
		for (const TPair<FName, double>& P : Odds) { TestTrue(*FString::Printf(TEXT("%s is mostly carried, and not always: %.2f"), *P.Key.ToString(), P.Value), P.Value > 0.7 && P.Value < 0.99); }
	}
	{
		// The drawer. Nowhere does the board say whose it was till it has been worked out, and nobody is worked out who has not been read.
		FHandUnderTest T(2); const FString Theirs = T.Theirs();
		TestTrue(TEXT("nowhere yet"), T.M().TargetKind == EMissionTarget::None && T.M().TargetName.IsEmpty() && T.M().Site == T.World && !UMissionSubsystem::IsInHand(T.M()) && !Theirs.IsEmpty());
		TestTrue(TEXT("one at a time"), T.S.Missions->RaiseHand(T.World) == -1);
		TestFalse(TEXT("the dead have written nothing"), T.M().Places.Contains(T.World));
		TestTrue(TEXT("ours, in our own years; and theirs in theirs"), T.Board().Contains(TEXT("*Vulcan*")) && T.Board().Contains(TEXT("of their years* ago")) && !T.Board().Contains(TEXT("in ours.")) && !T.Board().Contains(Theirs) && T.Board().Contains(TEXT("nobody can read yet")) && T.Board().Contains(TEXT("*60 days*")));
		TestTrue(TEXT("nothing to be worked out yet"), !T.Offers(TEXT("Work")) && !T.Offers(TEXT("Nobody")) && T.Act(TEXT("Years")) && T.Offers(TEXT("Work")) && T.Offers(TEXT("Nobody")) && !T.Offers(TEXT("Years")) && T.Board().Contains(TEXT("in ours.")) && !T.Board().Contains(TEXT("of their years* ago")));
		TestTrue(TEXT("a course to those who have been read, and no other"), T.S.Missions->CoursesFor(T.M()).Num() == 1 && T.S.Missions->CoursesFor(T.M())[0].bWorld && T.S.Missions->CoursesFor(T.M())[0].To != Theirs);
		TestTrue(TEXT("none of these, so far"), T.Act(TEXT("Work")) && T.Out.Text.Contains(TEXT("nobody has read yet")) && T.S.Missions->HandMight(T.M()).Num() == 0);
		// Over their world with nothing of theirs read, there is nothing to ask them about; nor has anything of theirs to wait for us.
		T.Tick(Theirs); TestTrue(TEXT("nothing to ask, and nothing else turns up there meanwhile"), T.M().Stage == 0 && T.S.Missions->IsHandAt(T.S.Missions->StarBy(Theirs))); T.Tick();
		int32 Tries = 0; while (T.Offers(TEXT("Read")) && ++Tries < 40) { const int32 Was = T.Now().Read; if (!T.Act(TEXT("Read"))) { break; } TestTrue(TEXT("a calendar, or none"), T.Out.bSuccess == (T.Now().Read != Was)); }
		TestTrue(TEXT("all of them"), SlonkHand::Unread(T.Now()) == 0 && T.S.Missions->HandMight(T.M()).Num() == T.M().Places.Num() - 2 && !T.Board().Contains(TEXT("nobody can read yet")) && T.S.Missions->IsHandAt(T.S.Missions->StarBy(Theirs)));
		for (const FString& Each : T.M().Places) { TestTrue(TEXT("on the board"), T.Board().Contains(TEXT("*") + Each + TEXT("*, "))); }
		// Somebody else, and they are crossed off. Gone by at warp is not gone to.
		FString Wrong; for (const int32 i : T.S.Missions->HandMight(T.M())) { if (T.M().Places[i] != Theirs) { Wrong = T.M().Places[i]; break; } }
		FMissionShipState By = T.S.Ship(T.S.Missions->StarBy(Theirs), { Theirs }); By.bAtWarp = true; T.S.Missions->AdvanceSeconds(1.5f, By); TestEqual(TEXT("gone by"), T.M().Stage, 0);
		T.Tick(Wrong); const int32 Lines = T.M().Log.Num(); TestTrue(TEXT("not they"), T.M().Stage == 0 && T.Board().Contains(TEXT("We have been there, and it was not they")) && !T.S.Missions->HandMight(T.M()).Contains(T.M().Places.Find(Wrong)));
		T.Tick(); T.Tick(Wrong); TestEqual(TEXT("said the once"), T.M().Log.Num(), Lines);
		const double Before = T.S.Roster->GetHours(); TestTrue(TEXT("worked out, in a day"), T.Act(TEXT("Work")) && T.S.Roster->GetHours() - Before > 23.5 && T.Out.Text.Contains(Theirs) && T.S.Missions->CoursesFor(T.M()).Num() == 1 && T.S.Missions->CoursesFor(T.M())[0].To == Theirs);
		T.Tick(Theirs);
		TestTrue(TEXT("found"), T.M().Stage == 1 && T.M().TargetKind == EMissionTarget::World && T.M().TargetName == Theirs && UMissionSubsystem::IsInHand(T.M()) && T.Board().Contains(TEXT("Nothing yet")) && T.S.Missions->CoursesFor(T.M()).Num() == 0);
		TestTrue(TEXT("looked at, and listened to"), T.Act(TEXT("Look")) && T.Act(TEXT("Listen")) && T.Board().Contains(SlonkHand::LookText(K::Mourned)) && T.Board().Contains(SlonkHand::HearText(K::Mourned)) && !T.Offers(TEXT("Look")) && !T.Offers(TEXT("Listen")));
		// Gone away from, and come back to: it costs the days, and nothing else.
		T.Tick(); TestTrue(TEXT("away"), !UMissionSubsystem::IsInHand(T.M()) && !T.Act(TEXT("Ask"))); T.Hours(48); T.Tick(Theirs);
		TestTrue(*FString::Printf(TEXT("and back (%s)"), *T.Reply), UMissionSubsystem::IsInHand(T.M()) && T.Act(TEXT("Ask")) && T.M().Stage == 2 && T.Out.Text.Contains(TEXT("the lamps go out")) && T.Board().Contains(TEXT("Why it was done is there as well")));
		TestTrue(TEXT("what they are told, first"), !T.Offers(TEXT("Bring")) && !T.Offers(TEXT("Amends")) && !T.Offers(TEXT("Log")) && !T.Offers(TEXT("Few")) && T.Offers(TEXT("All")) && T.Offers(TEXT("None")) && T.Act(TEXT("All")) && !T.Offers(TEXT("All")));
		TestTrue(TEXT("and then what is done; and there is nobody who got away"), !T.Offers(TEXT("Bring")) && T.Offers(TEXT("Amends")) && T.Offers(TEXT("Log")) && T.Offers(TEXT("Quiet")) && !T.Board().Contains(TEXT("Those who got away")));
		const int32 Was = T.S.Missions->GetStanding(), First = SlonkHand::IsOpen(T.Now()) ? 0 : 5; TestTrue(TEXT("asked, and they will"), T.Act(TEXT("Amends")) && T.Over(EMissionState::Completed, TEXT("Amends")) && T.S.Missions->GetStanding() - Was == 25 - First);
		T.Hours(80); TestTrue(FString::Printf(TEXT("and the word of it: %d, %s"), T.M().Regard, *T.M().Log.Last()), T.M().Regard == 45 - First && T.M().FollowAtHours == 0.0 && T.M().Log.Last().Contains(TEXT("brooms")));
		TestTrue(TEXT("they know us, and think well of us"), T.S.Exploration->GetContacts().ContainsByPredicate([](const FContactRecord& C) { return C.Relation == 1; }));
	}
	for (int32 k = 0; k < (int32)K::Count; ++k) for (int32 w = 1; w < (int32)W::Count; ++w)
	{
		// Each of the ways that they keep it, asked in each of the ways there are.
		FHandUnderTest T(k); const bool bWell = (W)w == SlonkHand::SafeWay((K)k); const FString What = FString::Printf(TEXT("kept %d, asked %s: "), k, FHandUnderTest::WayName((W)w));
		if (!TestTrue(*(What + TEXT("asked")), T.Asked((W)w))) { continue; }
		TestTrue(*(What + TEXT("the reason, or none")), T.Board().Contains(TEXT("Why it was done is there")) == bWell && T.Out.Text.Contains(SlonkHand::HarmText((K)k, (W)w)) == !bWell);
		TestEqual(*(What + TEXT("who may be told by themselves")), T.Offers(TEXT("Few")), (K)k == K::Forgotten || (K)k == K::Hidden);
		TestTrue(*(What + TEXT("nobody is told")), T.Act(TEXT("None")) && T.Offers(TEXT("Amends")) == ((K)k == K::Mourned) && T.Board().Contains(TEXT("cannot be asked for anything")) == ((K)k != K::Mourned) && T.Board().Contains(TEXT("when they are glad of it")) == ((K)k == K::Proud));
		const int32 Now = SlonkHand::RegardNow([&]() { FHandCase C = T.Now(); C.Fate = EHandFate::Log; return C; }()), Was = T.S.Missions->GetStanding();
		TestTrue(*(What + TEXT("sent")), T.Act(TEXT("Log")) && T.Over(EMissionState::Completed, TEXT("Log")) && T.S.Missions->GetStanding() - Was == Now);
	}
	{
		// The other words, and the other ends.
		FHandUnderTest T(0); T.Asked(W::Among); TestTrue(TEXT("told, all of them"), T.Act(TEXT("All")) && T.Offers(TEXT("Amends")) && T.Act(TEXT("Quiet")) && T.Over(EMissionState::Completed, TEXT("Quiet"))); T.Hours(80); TestTrue(FString::Printf(TEXT("kept from Starfleet: %d"), T.M().Regard), T.M().Regard < 0);
		FHandUnderTest U(1); U.Asked(W::Papers); TestTrue(TEXT("those who lead them"), U.Act(TEXT("Few")) && !U.Offers(TEXT("Amends")) && U.Act(TEXT("Log"))); U.Hours(80); TestTrue(TEXT("a fire"), U.M().Log.Last().Contains(TEXT("There has been a fire")));
		// Given up when they have been asked is left for somebody else; and before that it is nobody's business but the captain's.
		FHandUnderTest V(3); V.Asked(W::Guests); TestTrue(TEXT("given up"), V.S.Missions->Abandon(V.Id, V.Reply) && V.Over(EMissionState::Failed, TEXT("Left")));
		FHandUnderTest X(3); const int32 Is = X.S.Missions->GetStanding(); TestTrue(TEXT("not gone to"), X.S.Missions->Abandon(X.Id, X.Reply) && X.M().State == EMissionState::Abandoned && X.S.Missions->GetStanding() == Is);
		// Those who got away, where there are any.
		FHandUnderTest Y(2); { FHandCase C = Y.Now(); C.Kin = EArkFate::Home; SlonkHand::Keep(C, const_cast<FMission&>(Y.M()).Gauges); } Y.Asked(W::Ask); Y.Act(TEXT("None"));
		TestTrue(TEXT("they are told"), Y.Board().Contains(TEXT("Those who got away")) && Y.Offers(TEXT("Bring")) && Y.Act(TEXT("Bring")) && Y.Over(EMissionState::Completed, TEXT("Bring"))); Y.Hours(80); TestTrue(FString::Printf(TEXT("and the word of that: %s"), *Y.M().Log.Last()), Y.M().Log.Last().Contains(TEXT("Those who got away have been told")));
	}
	{
		// Those who know us already: worse by a step for being asked badly, and none the better or the worse for being told.
		for (const bool bWell : { true, false })
		{
			FHandUnderTest T(1); T.ReadAll(); const FString Name = T.Theirs() + TEXT(" people"); T.S.Exploration->RecordContact(Name, T.S.Missions->StarBy(T.Theirs()), 1, TEXT("Met"));
			T.Asked(bWell ? W::Papers : W::Ask); T.Act(TEXT("All")); const FContactRecord* C = T.S.Exploration->ContactWith(FString(), T.Theirs());
			TestTrue(*FString::Printf(TEXT("they think of us as %d"), C ? C->Relation : -9), C && C->Relation == (bWell ? 1 : 0) && T.M().Group == FName(*Name));
		}
		// Where it could only have been those she is over, it can wait until she is not.
		{
			FSystems S(7); const FString Home = S.ChartedWithWorlds(0), World = Home + TEXT(" II"); CountPeoples(S.Exploration, Home); S.Missions->DevQuiet();
			TArray<FString> All; for (const FCatalogueEntry& E : S.Exploration->GetCatalogue()) { for (const FPeopleThere& P : E.Peoples) { All.Add(P.World); } }
			S.Missions->AdvanceSeconds(1.5f, S.Ship(TEXT("Sol"), All)); TestEqual(TEXT("not while she is there"), S.Missions->RaiseHand(World), -3);
			S.Missions->AdvanceSeconds(1.5f, S.Ship(TEXT("Sol"))); TestTrue(TEXT("and then"), S.Missions->RaiseHand(World) >= 0);
		}
	}
	{
		// The days: sixty, on any calendar, and then the drawer is sold; or somebody else is sent.
		FHandUnderTest T(2); T.Hours(24 * 5); TestTrue(TEXT("the days are on the board"), T.Board().Contains(TEXT("*55 days*")) && FMath::IsNearlyEqual(T.M().ComeDays, 55.0, 0.3));
		FMission* M = const_cast<FMission*>(&T.M()); const double Left = M->ComeDays; M->DeadlineStardate += 400.0; T.Tick(); TestTrue(TEXT("none is given back"), FMath::IsNearlyEqual(T.M().ComeDays, Left, 0.05) && FMath::IsNearlyEqual(T.M().DeadlineStardate - T.S.Roster->GetStardate(), Left, 0.05));
		T.Hours(24 * 56); TestTrue(TEXT("sold"), T.Over(EMissionState::Expired, TEXT("Missed")) && T.M().Regard == FMission::NoRegard);
		FHandUnderTest U(2); U.Asked(W::Ask); U.Hours(24 * 61); TestTrue(TEXT("somebody else is sent"), U.Over(EMissionState::Failed, TEXT("Left")));
		// What went by, and nothing done about it: it comes to the same whether the days ran out on it or it was given up.
		for (const bool bGivenUp : { false, true })
		{
			FHandUnderTest W1(4); W1.ReadAll(); W1.Act(TEXT("Years")); W1.Act(TEXT("Nobody")); TestTrue(TEXT("the days are there as well"), W1.M().Stage == 3 && W1.Board().Contains(TEXT("as good as having left it out")));
			if (bGivenUp) { W1.S.Missions->Abandon(W1.Id, W1.Reply); } else { W1.Hours(24 * 61); }
			TestTrue(TEXT("nothing done"), W1.Over(EMissionState::Failed, TEXT("Left"))); W1.Hours(80); TestTrue(*FString::Printf(TEXT("and the word of it: %d"), W1.M().Regard), W1.M().Regard == -20 && W1.M().Log.Last().Contains(TEXT("has not come in")));
		}
		// In a loop in time nothing that is read stays read, nobody is come to, and no day goes by.
		FHandUnderTest V(2); V.ReadAll(); V.S.Missions->DevSpawn(EMissionKind::TimeLoop, EMissionSource::Event); V.Tick(V.Theirs());
		TestTrue(TEXT("not in here"), V.S.Missions->IsHeldInTime() && V.M().Stage == 0 && !V.Act(TEXT("Years")) && V.Reply.Contains(TEXT("outlast the loop")));
	}
	{
		// It was none of them. Where it was one of them, that is found out by somebody else; and where it was not, there is another page.
		FHandUnderTest T(2); T.Act(TEXT("Years")); const FString Theirs = T.Theirs(); TestTrue(TEXT("nobody"), T.Act(TEXT("Nobody")) && T.Over(EMissionState::Completed, TEXT("Nobody"))); T.Hours(80); TestTrue(TEXT("sold, by somebody who could count"), T.M().Regard == -15 && T.M().Log.Last().Contains(Theirs));
		for (const TCHAR* How : { TEXT("Coded"), TEXT("Warned"), TEXT("Quiet") })
		{
			FHandUnderTest U(4); if (!TestTrue(TEXT("a drawer, of a world that was taken"), U.Id >= 0 && U.Now().Who == INDEX_NONE)) { break; }
			U.ReadAll(); U.Act(TEXT("Years")); TestTrue(TEXT("none of them"), U.Act(TEXT("Work")) && U.Out.Text.Contains(TEXT("nobody who lives here")) && U.S.Missions->CoursesFor(U.M()).Num() == 0);
			TestTrue(TEXT("a line, with a star on it"), U.Act(TEXT("Nobody")) && U.M().Stage == 3 && U.M().IsOpen() && U.S.Missions->ArkChart().IsValidIndex(U.Now().Far) && U.Board().Contains(TEXT("*") + U.S.Missions->ArkChart()[U.Now().Far].Name + TEXT("*")));
			for (int32 i = 0; i < 20 && U.Offers(TEXT("Trace")); ++i) { U.Act(TEXT("Trace")); }
			TestTrue(TEXT("listened for"), U.Now().bTraced && U.Board().Contains(TEXT("*going away*")));
			const FHandCase Said = U.Now(); TestTrue(How, U.Act(How) && U.Over(EMissionState::Completed, How)); U.Hours(80);
			TestTrue(*FString::Printf(TEXT("%s, and the word of it: %d"), How, U.M().Regard), (U.M().Regard > 0) == (FCString::Strcmp(How, TEXT("Quiet")) != 0) && Said.Kin == EArkFate::Open);
		}
	}
	{
		// A world that is given a name, or whose star is, keeps its place in the drawer and on the board.
		FHandUnderTest T(2); T.ReadAll(); const FString Star = T.S.Missions->StarBy(T.Theirs()); FString Why; T.S.Exploration->Chart(Star, false);
		if (TestTrue(TEXT("named"), T.S.Exploration->Name(Star, TEXT("Hazel"), Why))) { TestEqual(TEXT("the same people"), T.Theirs(), FString(TEXT("Hazel III"))); TestTrue(TEXT("on the board at once"), T.Board().Contains(TEXT("*Hazel III*"))); T.Tick(TEXT("Hazel III")); TestEqual(TEXT("and they are found"), T.M().Stage, 1); }
		// And so does the one that burned, wherever it is spoken of.
		const FString Old = T.World; if (TestTrue(TEXT("that one too"), T.S.Exploration->Name(T.S.Missions->StarBy(Old), TEXT("Ember"), Why)))
		{
			bool bOld = T.M().Brief.Contains(Old), bNew = T.M().Brief.Contains(TEXT("Ember II")); for (const FMissionStage& St : T.M().Stages) { for (const FMissionOption& O : St.Options) { bOld |= O.Text.Contains(Old); } }
			TestTrue(TEXT("by the name that it has now, and the log does not say it over again"), !bOld && bNew && T.M().Site == TEXT("Ember II") && T.M().Log[0].EndsWith(T.M().Brief));
		}
	}
	{
		// How there comes to be a drawer: with the last word of those who got away, or, where there was never a ship to look for, of the
		// place itself; not of one that did it to itself, nor where it was left out of the log; and the once.
		const auto Find = [](const FSystems& S, EMissionKind Kind) -> const FMission* { for (const FMission& M : S.Missions->GetMissions()) { if (M.Kind == Kind) { return &M; } } return nullptr; };
		const auto Wait = [](FSystems& S, int32 Hours) -> bool
		{
			S.Missions->DevQuiet(); FCrewShipState Clock; FString Reply; S.Roster->DevAdvanceHours(Hours, Clock);
			for (int32 k = 0; k < 4; ++k)
			{
				S.Missions->AdvanceSeconds(1.5f, S.Ship(TEXT("Sol"))); if (S.Missions->IsHeldInTime()) { return false; }
				TArray<int32> Ids; for (const FMission& M : S.Missions->GetMissions()) { if (UMissionSubsystem::IsInHand(M)) { Ids.Add(M.Id); } }
				for (const int32 Id : Ids) { S.Missions->Abandon(Id, Reply); }
			}
			for (const FMission& M : S.Missions->GetMissions()) { if (UMissionSubsystem::IsInHand(M)) { return false; } }
			return true;
		};
		for (const EBurnedBy Cause : { EBurnedBy::Strangers, EBurnedBy::Taken, EBurnedBy::Fever }) for (const TCHAR* How : { TEXT("Seal"), TEXT("Quiet") })
		{
			const bool bWants = SlonkHand::Asks(Cause) && FCString::Strcmp(How, TEXT("Quiet")) != 0; bool bSeen = false;
			const FString What = FString::Printf(TEXT("%s, %s"), SlonkInquest::SaidText((int32)Cause), How);
			for (int32 Seed = 1; Seed <= 20 && !bSeen; ++Seed)
			{
				FInquestUnderTest T(Cause, 0, Seed); CountPeoples(T.S.Exploration, UMissionSubsystem::StarOf(T.World)); T.Act(TEXT("Say0")); if (!T.Act(How) || T.M().IsOpen()) { continue; }
				bool bAll = true; for (int32 k = 0; k < 6 && bAll; ++k) { bAll = Wait(T.S, 80); }
				if (!bAll) { continue; }
				if (const FMission* Ship = Find(T.S, EMissionKind::Ark))
				{
					// (Not before all is heard of them.)
					if (Ship->IsOpen()) { TestTrue(*(What + TEXT(": one after the other")), Find(T.S, EMissionKind::Hand) == nullptr); T.S.Missions->Abandon(Ship->Id, T.Reply); }
					for (int32 k = 0; k < 3 && bAll; ++k) { bAll = Wait(T.S, 80); }
				}
				if (!bAll) { continue; }
				bSeen = true; const FMission* M = Find(T.S, EMissionKind::Hand);
				TestTrue(*(What + (bWants ? TEXT(": a drawer") : TEXT(": none"))), (M != nullptr) == bWants);
				if (!M) { continue; }
				const FHandCase C = SlonkHand::Taken(M->Gauges);
				TestTrue(*(What + TEXT(": of that world, and what burned it")), M->Site == T.World && C.Cause == Cause && (C.Who == INDEX_NONE) == (Cause == EBurnedBy::Taken) && C.Place == EAshesFate::Sealed && M->Secret == T.Case().Years);
				for (int32 k = 0; k < 3; ++k) { Wait(T.S, 80); } int32 N = 0; for (const FMission& Each : T.S.Missions->GetMissions()) { N += Each.Kind == EMissionKind::Hand ? 1 : 0; }
				TestEqual(*(What + TEXT(": the once")), N, 1);
			}
			TestTrue(*(What + TEXT(": a ship that nothing else held")), bSeen);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkMissionDeadlineTest, "Slonk.Missions.Deadline", SLONK_TEST_FLAGS)
bool FSlonkMissionDeadlineTest::RunTest(const FString& Parameters)
{
	FSystems S;
	const int32 Id = S.Missions->DevSpawn(EMissionKind::Derelict, EMissionSource::Event);
	if (!TestTrue(TEXT("spawned"), Id > 0)) { return false; }
	FCrewShipState Clock;
	S.Roster->DevAdvanceHours(48, Clock);   // two ship's days; an event has one
	S.Missions->AdvanceSeconds(1.f, S.Ship());
	// What nobody had ordered is nobody's failure. A call for help that was heard is asked about; and orders taken on are orders.
	TestEqual(TEXT("over by the deadline"), (int32)S.Missions->Find(Id)->State, (int32)EMissionState::Expired);
	TestEqual(TEXT("and no failure"), S.Missions->GetFailed(), 0); TestEqual(TEXT("nor held against us"), S.Missions->GetStanding(), 0);
	const int32 Call = S.Missions->DevSpawn(EMissionKind::Rescue, EMissionSource::Event); const int32 Loss = UMissionSubsystem::LeftToIt(*S.Missions->Find(Call)); S.Roster->DevAdvanceHours(48, Clock); S.Missions->AdvanceSeconds(1.f, S.Ship());
	TestTrue(TEXT("a call for help"), S.Missions->Find(Call)->State == EMissionState::Expired && Loss > 0); TestEqual(TEXT("costs what was said"), S.Missions->GetStanding(), -Loss);
	S.ChartedWithWorlds(); const int32 Order = S.Missions->DevSpawn(EMissionKind::Explore, EMissionSource::Starfleet); FString Said; if (!TestTrue(TEXT("orders, taken on"), S.Missions->Accept(Order, Said))) { return false; }
	const int32 Was = S.Missions->GetStanding(), Half = S.Missions->Find(Order)->Standing / 2; S.Roster->DevAdvanceHours(24 * 60, Clock); S.Missions->AdvanceSeconds(1.f, S.Ship());
	TestTrue(TEXT("and not carried out"), S.Missions->Find(Order)->State == EMissionState::Failed && S.Missions->GetFailed() == 1); TestTrue(TEXT("cost half"), S.Missions->GetStanding() <= Was - Half);
	return true;
}

/** A ship met on the way: who deals with her does it the better for knowing what she is. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkMissionScannedTest, "Slonk.Missions.Scanned", SLONK_TEST_FLAGS)
bool FSlonkMissionScannedTest::RunTest(const FString& Parameters)
{
	using K = EMissionKind;
	for (const K Kind : { K::Derelict, K::Smuggler, K::Rescue, K::Contact, K::Anomaly })
	{
		FSystems S; const int32 Id = S.Missions->DevSpawn(Kind, EMissionSource::Event); if (!TestTrue(TEXT("spawned"), Id > 0)) { break; } const bool bShip = Kind != K::Anomaly; auto M = [&]() -> const FMission& { return *S.Missions->Find(Id); }; const FString Is = M().Title;
		TestEqual(*(Is + TEXT(": whether there is a ship to scan")), UMissionSubsystem::WantsScan(M()), bShip); TestFalse(TEXT("It is not done yet"), UMissionSubsystem::IsScanned(M())); TArray<float> Was; for (const FMissionOption& O : M().Stages[0].Options) { Was.Add(S.Missions->Odds(M(), O)); }
		S.Missions->NoteScan(M().TargetName + TEXT(" II")); TestEqual(TEXT("Another's scan is no help"), UMissionSubsystem::FromScan(M()), 0.f); const int32 Lines = M().Log.Num(); S.Missions->NoteScan(M().TargetName); S.Missions->NoteScan(M().TargetName); TestEqual(TEXT("It is written down the once"), M().Log.Num(), Lines + (bShip ? 1 : 0));
		for (int32 i = 0; i < Was.Num(); ++i) { const FMissionOption& O = M().Stages[0].Options[i]; const float Now = S.Missions->Odds(M(), O); TestTrue(*FString::Printf(TEXT("%s, \"%s\": %.2f, scanned %.2f"), *Is, *O.Text, Was[i], Now), bShip ? Now > Was[i] || Was[i] >= 1.f : Now == Was[i]); AddInfo(FString::Printf(TEXT("%s: %.2f, scanned %.2f"), *O.Text, Was[i], Now)); }
		// (Her people in our sickbay, there is nothing more to be had from a scan of the wreck.)
		if (M().Stages.Num() > 1 && bShip) { FMission Later = M(); Later.Stage = 1; TestTrue(TEXT("Later it is no help"), !UMissionSubsystem::WantsScan(Later) && UMissionSubsystem::FromScan(Later) == 0.f); }
	}
	// By the scanner itself.
	{
		FSystems S; UMissionSubsystem::StandIn = S.Missions; const int32 Id = S.Missions->DevSpawn(K::Derelict, EMissionSource::Event); SlonkTest::FHelmStage M(TEXT("SlonkMissionScan"), 1.f); UScienceLogSubsystem* Log = NewObject<UScienceLogSubsystem>(S.Outer); Log->AddToRoot(); Log->InitForTest(); UScienceLogSubsystem::StandIn = Log;
		AProceduralStarship* Hull = M.Add(EStarshipClass::Freighter, *S.Missions->Find(Id)->TargetName, FVector(60.0, 0.0, 0.0)); FString No; TestTrue(TEXT("She is scanned"), M.Us->Scanner->BeginScan(Hull, Hull->GetDisplayName(), No)); for (int32 i = 0; i < 400 && M.Us->Scanner->IsBusy(); ++i) { M.Us->Scanner->TickComponent(0.05f, LEVELTICK_All, nullptr); }
		TestTrue(TEXT("and the mission knows it"), UMissionSubsystem::IsScanned(*S.Missions->Find(Id))); UMissionSubsystem::StandIn = nullptr; UScienceLogSubsystem::StandIn = nullptr; Log->RemoveFromRoot();
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkFleetSupportTest, "Slonk.Fleet.Support", SLONK_TEST_FLAGS)
bool FSlonkFleetSupportTest::RunTest(const FString& Parameters)
{
	FSystems S;
	S.Fleet->RegisterShip(TEXT("USS Hood"), TEXT("Excelsior"), TEXT("Starbase 11"), TEXT("Sol"));
	const FFleetShip* H = S.Fleet->Find(TEXT("USS Hood"));
	if (!TestNotNull(TEXT("registered"), H)) { return false; }
	TestEqual(TEXT("seven heads"), H->Officers.Num(), 7);
	TestFalse(TEXT("a captain"), H->Captain.FullName().IsEmpty());
	// Trouble at work in our system: a request, then a support mission, then our hand.
	S.Missions->AdvanceSeconds(1.f, S.Ship(TEXT("Sol"), { TEXT("USS Hood") }));   // the fleet learns where we are
	FString Reply;
	TestTrue(TEXT("trouble"), S.Fleet->DevTrouble(TEXT("USS Hood"), EFleetTrouble::Engineering, Reply));
	S.Missions->AdvanceSeconds(1.f, S.Ship(TEXT("Sol"), { TEXT("USS Hood") }));
	const FMission* Sup = nullptr;
	for (const FMission& M : S.Missions->GetMissions()) { if (M.Kind == EMissionKind::Support) { Sup = &M; } }
	if (!TestNotNull(TEXT("support on the board"), Sup)) { return false; }
	TestEqual(TEXT("targets the ship"), Sup->TargetName, FString(TEXT("USS Hood")));
	TestTrue(TEXT("in range"), S.Missions->IsAtTarget(*Sup));
	const float RegardBefore = H->Relation;
	FMissionOutcome Out;
	TestTrue(TEXT("acts"), S.Missions->Act(Sup->Id, 0, Out, Reply));
	TestTrue(TEXT("over"), Out.bMissionOver);
	if (Out.bSuccess)
	{
		TestEqual(TEXT("her trouble is over"), (int32)H->Mission.Trouble, (int32)EFleetTrouble::None);
		TestTrue(TEXT("regard up"), H->Relation > RegardBefore);
	}
	else
	{
		TestFalse(TEXT("her mission ended"), H->Mission.Task == EFleetTask::OnStation);
	}
	// A second trouble while the first call is closed does not leave stale ids behind.
	TestTrue(TEXT("no stale support id"), H->Mission.SupportMissionId < 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkFleetTransferTest, "Slonk.Fleet.Transfer", SLONK_TEST_FLAGS)
bool FSlonkFleetTransferTest::RunTest(const FString& Parameters)
{
	FSystems S;
	S.Fleet->RegisterShip(TEXT("USS Hood"), TEXT("Excelsior"), TEXT("Starbase 11"), TEXT("Sol"));
	S.Missions->AdvanceSeconds(1.f, S.Ship(TEXT("Sol"), { TEXT("USS Hood") }));   // in range
	const FFleetShip* H = S.Fleet->Find(TEXT("USS Hood"));
	const int32 Complement = H->Complement;
	const FCrewMember* Who = nullptr;
	for (const FCrewMember& M : S.Roster->GetRoster()) { if (!M.bHead && M.IsFit()) { Who = &M; break; } }
	FString Reply;
	TestTrue(TEXT("one of ours goes"), S.Fleet->TransferTo(TEXT("USS Hood"), Who->Id, Reply));
	TestEqual(TEXT("she counts them"), H->Complement, Complement + 1);
	TestEqual(TEXT("she lists them"), H->Notables.Num(), 1);
	TestEqual(TEXT("we count one fewer"), S.Roster->CountAboard(), 501);
	// Her captain thinks little of us yet: no one comes the other way unless family is aboard.
	const FString Name = H->Notables[0].Person.FullName();
	const bool bFamily = H->Notables[0].Ties.Num() > 0;
	const bool bGot = S.Fleet->RequestPerson(TEXT("USS Hood"), Name, Reply);
	TestEqual(TEXT("a reunion or a refusal, by the ties"), bGot, bFamily || H->Relation >= 0.2f);
	if (bGot) { TestEqual(TEXT("aboard again"), S.Roster->CountAboard(), 502); TestEqual(TEXT("she counts one fewer"), H->Complement, Complement); }
	// Officers are never given up.
	TestFalse(TEXT("not her first officer"), S.Fleet->RequestPerson(TEXT("USS Hood"), H->Officers[0].Person.FullName(), Reply));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkFleetTiesTest, "Slonk.Fleet.Ties", SLONK_TEST_FLAGS)
bool FSlonkFleetTiesTest::RunTest(const FString& Parameters)
{
	// The crew's ties aboard a ship become named people aboard her, each name once, under the name the tie gives
	// (whoever aboard us shares it); binding again, when the roster changes, adds nobody.
	FSystems S;
	TSet<FString> Pairs, Names;   // (who, whom) once: a person's two ties to the same name are one tie aboard her
	for (const FCrewMember& M : S.Roster->GetRoster()) { for (const FCrewTie& T : M.Ties) { if (T.Kind == ECrewTiePlace::Ship && T.Place == TEXT("USS Lexington")) { Pairs.Add(FString::Printf(TEXT("%d|%s"), M.Id, *T.Name)); Names.Add(T.Name); } } }
	const int32 Expected = Pairs.Num();
	if (!TestTrue(TEXT("the roster pins ties to the Lexington"), Expected > 10)) { return false; }
	S.Fleet->RegisterShip(TEXT("USS Lexington"), TEXT("Excelsior"), TEXT("Starbase 11"), TEXT("Sol"));
	const FFleetShip* L = S.Fleet->Find(TEXT("USS Lexington"));
	int32 Bound = 0; TSet<FString> Aboard;
	for (const FFleetPerson& P : L->Officers) { Bound += P.Ties.Num(); }
	for (const FFleetPerson& P : L->Notables) { Bound += P.Ties.Num(); TestFalse(*FString::Printf(TEXT("%s once"), *P.Person.FullName()), Aboard.Contains(P.Person.FullName())); Aboard.Add(P.Person.FullName()); TestTrue(*FString::Printf(TEXT("%s is a name a tie gave"), *P.Person.FullName()), Names.Contains(P.Person.FullName())); }
	TestEqual(TEXT("every tie bound once"), Bound, Expected);
	TestEqual(TEXT("one person per name"), L->Notables.Num(), Aboard.Num());
	// The roster changes (an experience bumps its revision); the fleet binds again and finds nothing new.
	const int32 Before = L->Notables.Num();
	FCrewExperience E; E.Tag = TEXT("Combat.ShipSpared"); E.Intensity = 0.5f; E.Group = TEXT("Klingon"); E.bCaptainsChoice = true; E.Text = TEXT("spared");
	S.Roster->Experience(E);
	S.Missions->AdvanceSeconds(1.f, S.Ship());
	S.Missions->AdvanceSeconds(1.f, S.Ship());
	TestEqual(TEXT("binding is idempotent"), L->Notables.Num(), Before);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkFleetDeclinedTest, "Slonk.Fleet.Declined", SLONK_TEST_FLAGS)
bool FSlonkFleetDeclinedTest::RunTest(const FString& Parameters)
{
	// Abandoning her call tells her no help is coming: she carries on alone, thinks less of us, and her trouble
	// runs its own course; it is not failed on the spot.
	FSystems S;
	S.Fleet->RegisterShip(TEXT("USS Hood"), TEXT("Excelsior"), TEXT("Starbase 11"), TEXT("Sol"));
	const FFleetShip* H = S.Fleet->Find(TEXT("USS Hood"));
	S.Missions->AdvanceSeconds(1.f, S.Ship(TEXT("Sol"), { TEXT("USS Hood") }));
	FString Reply;
	TestTrue(TEXT("trouble"), S.Fleet->DevTrouble(TEXT("USS Hood"), EFleetTrouble::Medical, Reply));
	S.Missions->AdvanceSeconds(1.f, S.Ship(TEXT("Sol"), { TEXT("USS Hood") }));
	int32 SupId = -1; for (const FMission& M : S.Missions->GetMissions()) { if (M.Kind == EMissionKind::Support && M.IsOpen()) { SupId = M.Id; } }
	if (!TestTrue(TEXT("support on the board"), SupId >= 0)) { return false; }
	TestEqual(TEXT("her record points at it"), H->Mission.SupportMissionId, SupId);
	const float RegardBefore = H->Relation;
	TestTrue(TEXT("abandoned"), S.Missions->Abandon(SupId, Reply));
	TestEqual(TEXT("ours is abandoned"), (int32)S.Missions->Find(SupId)->State, (int32)EMissionState::Abandoned);
	TestTrue(TEXT("she is still in trouble"), H->Mission.Trouble != EFleetTrouble::None && H->Mission.Task == EFleetTask::OnStation);
	TestTrue(TEXT("told"), H->Mission.bHelpRefused);
	TestTrue(TEXT("no stale id"), H->Mission.SupportMissionId < 0);
	TestTrue(TEXT("regard fell"), H->Relation < RegardBefore);
	TestEqual(TEXT("one failure of ours"), S.Missions->GetFailed(), 1);
	// Her day runs out one way or the other: through it on her own, or beyond her.
	FCrewShipState Clock;
	S.Roster->DevAdvanceHours(30, Clock);
	S.Missions->AdvanceSeconds(1.f, S.Ship(TEXT("Sol"), { TEXT("USS Hood") }));
	TestEqual(TEXT("trouble over"), (int32)H->Mission.Trouble, (int32)EFleetTrouble::None);
	TestTrue(TEXT("the mission ended"), H->Done + H->Failed >= 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkFleetAssistLapseTest, "Slonk.Fleet.AssistLapse", SLONK_TEST_FLAGS)
bool FSlonkFleetAssistLapseTest::RunTest(const FString& Parameters)
{
	// A ship at work in range: one offer to lend a hand, which lapses with her work and leaves no stale id; and
	// a wiped board leaves nothing of ours on any record.
	FSystems S;
	S.Fleet->RegisterShip(TEXT("USS Hood"), TEXT("Excelsior"), TEXT("Starbase 11"), TEXT("Sol"));
	const FFleetShip* H = S.Fleet->Find(TEXT("USS Hood"));
	FString Reply;
	TestTrue(TEXT("at work"), S.Fleet->DevWork(TEXT("USS Hood"), Reply));
	S.Missions->AdvanceSeconds(1.f, S.Ship(TEXT("Sol"), { TEXT("USS Hood") }));
	S.Missions->AdvanceSeconds(1.f, S.Ship(TEXT("Sol"), { TEXT("USS Hood") }));   // a second tick offers nothing more
	int32 Offers = 0, AssistId = -1; for (const FMission& M : S.Missions->GetMissions()) { if (M.Kind == EMissionKind::Assist) { ++Offers; AssistId = M.Id; } }
	TestEqual(TEXT("one offer"), Offers, 1);
	if (!TestTrue(TEXT("offered"), AssistId >= 0)) { return false; }
	TestEqual(TEXT("offered, not ordered"), (int32)S.Missions->Find(AssistId)->State, (int32)EMissionState::Offered);
	TestEqual(TEXT("her record points at it"), H->Mission.AssistMissionId, AssistId);
	TestTrue(TEXT("one offer per mission"), H->Mission.bAssistOffered);
	// Two days on, her work (and whatever followed it) is long over.
	FCrewShipState Clock;
	S.Roster->DevAdvanceHours(48, Clock);
	S.Missions->AdvanceSeconds(1.f, S.Ship(TEXT("Sol"), { TEXT("USS Hood") }));
	TestFalse(TEXT("the offer lapsed"), S.Missions->Find(AssistId)->IsOpen());
	TestNotEqual(TEXT("her record no longer points at it"), H->Mission.AssistMissionId, AssistId);
	TestEqual(TEXT("no standing lost"), S.Missions->GetFailed(), 0);
	// The board wiped: nothing of ours on her record.
	S.Missions->Reset();
	TestTrue(TEXT("cleared"), H->Mission.AssistMissionId < 0 && H->Mission.SupportMissionId < 0 && !H->Mission.bAssistOffered);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkFleetClockResetTest, "Slonk.Fleet.ClockReset", SLONK_TEST_FLAGS)
bool FSlonkFleetClockResetTest::RunTest(const FString& Parameters)
{
	// A new complement starts the ship's clock over; the fleet keeps living on it instead of waiting for the old
	// reading to come round again, and the people its ties made go with the crew who knew them.
	FSystems S;
	S.Fleet->RegisterShip(TEXT("USS Lexington"), TEXT("Excelsior"), TEXT("Starbase 11"), TEXT("Sol"));
	const FFleetShip* L = S.Fleet->Find(TEXT("USS Lexington"));
	TestTrue(TEXT("people our crew know"), L->Notables.Num() > 0);
	FCrewShipState Clock;
	S.Roster->DevAdvanceHours(10, Clock);
	S.Missions->AdvanceSeconds(1.f, S.Ship());
	S.Roster->NewComplement(5);   // the clock back to zero, the ids used again by other people
	S.Missions->AdvanceSeconds(1.f, S.Ship());
	// Her file holds the new crew's people and only theirs: the old ties went with the crew who had them.
	TSet<FString> Theirs; for (const FCrewMember& M : S.Roster->GetRoster()) { for (const FCrewTie& T : M.Ties) { if (T.Kind == ECrewTiePlace::Ship && T.Place == TEXT("USS Lexington")) { Theirs.Add(T.Name); } } }
	for (const FFleetPerson& P : L->Notables) { TestTrue(*FString::Printf(TEXT("%s is known to the new crew"), *P.Person.FullName()), Theirs.Contains(P.Person.FullName())); for (const FFleetTie& T : P.Ties) { const FCrewMember* C = S.Roster->Find(T.CrewId); TestTrue(TEXT("each tie is a new crew member's own"), C && UCrewRosterSubsystem::FindShipTie(*C, P.Person.FullName(), TEXT("USS Lexington")) != INDEX_NONE); } }
	const int32 Lines = L->Log.Num();
	S.Roster->DevAdvanceHours(30, Clock);
	S.Missions->AdvanceSeconds(1.f, S.Ship());
	TestTrue(TEXT("she goes on living on the new clock"), L->Log.Num() > Lines);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkFleetLossTest, "Slonk.Fleet.Loss", SLONK_TEST_FLAGS)
bool FSlonkFleetLossTest::RunTest(const FString& Parameters)
{
	FSystems S;
	S.Fleet->RegisterShip(TEXT("USS Hood"), TEXT("Excelsior"), TEXT("Starbase 11"), TEXT("Sol"));
	S.Fleet->NoteLost(TEXT("USS Hood"), TEXT("under fire"));
	const FFleetShip* H = S.Fleet->Find(TEXT("USS Hood"));
	TestTrue(TEXT("lost"), H->bLost);
	TestEqual(TEXT("nobody aboard"), H->Complement, 0);
	TestTrue(TEXT("all hands counted"), H->Lost > 0);
	TestFalse(TEXT("no mission"), H->Mission.IsActive());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkExplorationCatalogueTest, "Slonk.Exploration.Catalogue", SLONK_TEST_FLAGS)
bool FSlonkExplorationCatalogueTest::RunTest(const FString& Parameters)
{
	// The same sky every game: a dozen stars, apart, in the band, each with its number and its own name.
	const TArray<FCatalogueEntry> A = UExplorationSubsystem::MakeCatalogue(UExplorationSubsystem::CatalogueSeed, UExplorationSubsystem::CatalogueCount);
	const TArray<FCatalogueEntry> B = UExplorationSubsystem::MakeCatalogue(UExplorationSubsystem::CatalogueSeed, UExplorationSubsystem::CatalogueCount);
	TestEqual(TEXT("a dozen"), A.Num(), UExplorationSubsystem::CatalogueCount);
	TSet<FString> Names;
	for (int32 i = 0; i < A.Num(); ++i)
	{
		const FCatalogueEntry& E = A[i];
		TestTrue(TEXT("a UFC number"), E.Designation.StartsWith(TEXT("UFC ")));
		TestFalse(TEXT("unique"), Names.Contains(E.Designation)); Names.Add(E.Designation);
		TestTrue(TEXT("in the band"), E.Spec.DistanceLy >= 6.f && E.Spec.DistanceLy <= 30.f);
		TestTrue(TEXT("star only, unpopulated"), E.Spec.bStarOnly && !E.Spec.bPopulate);
		TestFalse(TEXT("its own name"), E.ProperName.IsEmpty());
		TestEqual(TEXT("unknown"), (int32)E.State, (int32)EChartState::Unknown);
		TestEqual(TEXT("deterministic"), E.Designation, B[i].Designation);
		TestEqual(TEXT("deterministic name"), E.ProperName, B[i].ProperName);
		const FVector P = AStarSystem::DirectionFromSky(E.Spec.RightAscensionHours, E.Spec.DeclinationDeg) * (double)E.Spec.DistanceLy;
		for (int32 j = 0; j < i; ++j)
		{
			const FVector Q = AStarSystem::DirectionFromSky(A[j].Spec.RightAscensionHours, A[j].Spec.DeclinationDeg) * (double)A[j].Spec.DistanceLy;
			TestTrue(TEXT("apart"), FVector::Dist(P, Q) >= 1.4);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkExplorationRemarkableTest, "Slonk.Exploration.Remarkable", SLONK_TEST_FLAGS)
bool FSlonkExplorationRemarkableTest::RunTest(const FString& Parameters)
{
	// After the dozen, untouched, a young star in its disk, a white dwarf in its shells, a close pair and a black hole:
	// apart from every star,
	// numbered and named as the others are, the same every game.
	const TArray<FCatalogueEntry> Dozen = UExplorationSubsystem::MakeCatalogue(UExplorationSubsystem::CatalogueSeed, UExplorationSubsystem::CatalogueCount);
	const TArray<FCatalogueEntry> A = UExplorationSubsystem::MakeFullCatalogue(UExplorationSubsystem::CatalogueSeed, UExplorationSubsystem::CatalogueCount);
	const TArray<FCatalogueEntry> B = UExplorationSubsystem::MakeFullCatalogue(UExplorationSubsystem::CatalogueSeed, UExplorationSubsystem::CatalogueCount);
	TestEqual(TEXT("the dozen and four"), A.Num(), UExplorationSubsystem::CatalogueCount + 4);
	for (int32 i = 0; i < Dozen.Num() && i < A.Num(); ++i)
	{
		TestEqual(TEXT("the dozen as they were"), A[i].Designation, Dozen[i].Designation);
		TestEqual(TEXT("the dozen's stars as they were"), (int32)A[i].Spec.StarClass, (int32)Dozen[i].Spec.StarClass);
		TestEqual(TEXT("the dozen ordinary by their specs"), (int32)A[i].Spec.Kind, (int32)EStellarKind::Ordinary);
	}
	if (A.Num() != UExplorationSubsystem::CatalogueCount + 4) { return false; }
	const FCatalogueEntry& Young = A[UExplorationSubsystem::CatalogueCount];
	const FCatalogueEntry& Shell = A[UExplorationSubsystem::CatalogueCount + 1];
	const EStellarKind YK = AStarSystem::StellarKindFor(Young.Spec);
	TestTrue(TEXT("a young star"), YK == EStellarKind::YoungTTauri || YK == EStellarKind::YoungHerbig);
	const EStarClass YC = Young.Spec.StarClass;
	TestTrue(TEXT("of its kind's classes"), YK == EStellarKind::YoungTTauri ? (YC == EStarClass::K || YC == EStarClass::M) : (YC == EStarClass::A || YC == EStarClass::F));
	TestEqual(TEXT("a planetary nebula"), (int32)AStarSystem::StellarKindFor(Shell.Spec), (int32)EStellarKind::PlanetaryNebula);
	TestEqual(TEXT("about a white dwarf"), (int32)Shell.Spec.StarClass, (int32)EStarClass::WhiteDwarf);
	const FCatalogueEntry& Pair = A[UExplorationSubsystem::CatalogueCount + 2];
	TestEqual(TEXT("a close pair"), (int32)AStarSystem::StellarKindFor(Pair.Spec), (int32)EStellarKind::ClosePair);
	TestTrue(TEXT("an orange or yellow donor"), Pair.Spec.StarClass == EStarClass::K || Pair.Spec.StarClass == EStarClass::G);
	TestEqual(TEXT("giving to a white dwarf"), (int32)Pair.Spec.CompanionClass, (int32)EStarClass::WhiteDwarf);
	TestTrue(TEXT("a companion by its spec"), Pair.Spec.CompanionSeparationAU > 0.f);
	TestEqual(TEXT("a black hole"), (int32)AStarSystem::StellarKindFor(A[UExplorationSubsystem::CatalogueCount + 3].Spec), (int32)EStellarKind::BlackHole);
	TSet<FString> Designations, Names;
	for (int32 i = 0; i < A.Num(); ++i)
	{
		TestFalse(TEXT("numbers unique"), Designations.Contains(A[i].Designation)); Designations.Add(A[i].Designation);
		TestFalse(TEXT("names unique"), Names.Contains(A[i].ProperName)); Names.Add(A[i].ProperName);
		TestEqual(TEXT("deterministic"), A[i].Designation, B[i].Designation);
		TestEqual(TEXT("deterministic kind"), (int32)A[i].Spec.Kind, (int32)B[i].Spec.Kind);
		TestTrue(TEXT("in the band"), A[i].Spec.DistanceLy >= 6.f && A[i].Spec.DistanceLy <= 30.f);
		const FVector P = AStarSystem::DirectionFromSky(A[i].Spec.RightAscensionHours, A[i].Spec.DeclinationDeg) * (double)A[i].Spec.DistanceLy;
		for (int32 j = 0; j < i; ++j)
		{
			const FVector Q = AStarSystem::DirectionFromSky(A[j].Spec.RightAscensionHours, A[j].Spec.DeclinationDeg) * (double)A[j].Spec.DistanceLy;
			TestTrue(TEXT("apart"), FVector::Dist(P, Q) >= 1.4);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkExplorationChartTest, "Slonk.Exploration.Chart", SLONK_TEST_FLAGS)
bool FSlonkExplorationChartTest::RunTest(const FString& Parameters)
{
	FSystems S;
	const FCatalogueEntry& First = S.Exploration->GetCatalogue()[0];
	const FString D = First.Designation;
	const int32 Standing0 = S.Missions->GetStanding();
	// Arrival charts it: the first system charted always brings a first contact.
	TestTrue(TEXT("charted"), S.Exploration->Chart(D));
	TestFalse(TEXT("only once"), S.Exploration->Chart(D));
	TestEqual(TEXT("one charted"), S.Exploration->CountCharted(), 1);
	TestEqual(TEXT("state"), (int32)S.Exploration->Find(D)->State, (int32)EChartState::Charted);
	TestEqual(TEXT("regard for the chart"), S.Missions->GetStanding(), Standing0 + 10);
	const FMission* FC = nullptr; for (const FMission& M : S.Missions->GetMissions()) { if (M.Kind == EMissionKind::FirstContact) { FC = &M; } }
	if (TestNotNull(TEXT("a first contact"), FC)) { TestTrue(TEXT("active"), FC->State == EMissionState::Active); TestFalse(TEXT("a people"), FC->Group.IsNone()); }
	// Naming: only a charted star, never a taken name; the given name finds it.
	FString Reply;
	TestFalse(TEXT("not an unknown star"), S.Exploration->Name(S.Exploration->GetCatalogue()[1].Designation, TEXT("Nowhere"), Reply));
	TestTrue(TEXT("named"), S.Exploration->Name(D, TEXT("Vashti's Reach"), Reply));
	TestEqual(TEXT("found by name"), S.Exploration->Find(TEXT("Vashti's Reach")) ? S.Exploration->Find(TEXT("Vashti's Reach"))->Designation : FString(), D);
	TestFalse(TEXT("taken"), S.Exploration->Name(D, S.Exploration->GetCatalogue()[2].Designation, Reply));
	TestFalse(TEXT("not the scanner's nowhere"), S.Exploration->Name(D, TEXT("deep space"), Reply));
	// The first chart's contact is fixed when the chart is made, not when the roll comes.
	TestTrue(TEXT("guaranteed"), S.Exploration->Find(D)->bContactGuaranteed);
	TestTrue(TEXT("charted second"), S.Exploration->Chart(S.Exploration->GetCatalogue()[3].Designation, false));
	TestFalse(TEXT("not the second"), S.Exploration->Find(S.Exploration->GetCatalogue()[3].Designation)->bContactGuaranteed);
	// The survey completes the chart.
	S.Exploration->MarkSurveyed(TEXT("Vashti's Reach"));
	TestEqual(TEXT("surveyed"), (int32)S.Exploration->Find(D)->State, (int32)EChartState::Surveyed);
	// A people met is remembered, once.
	S.Exploration->RecordContact(TEXT("Vethrani"), TEXT("Vashti's Reach"), 1, TEXT("a treaty"));
	S.Exploration->RecordContact(TEXT("Vethrani"), TEXT("Vashti's Reach"), 0, TEXT("cooled"));
	TestEqual(TEXT("one record"), S.Exploration->GetContacts().Num(), 1);
	TestEqual(TEXT("the last word"), S.Exploration->ContactWith(TEXT("Vethrani"))->Relation, 0);
	TestEqual(TEXT("on the entry"), S.Exploration->Find(D)->Contact, FString(TEXT("Vethrani")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkMissionExploreTest, "Slonk.Missions.Explore", SLONK_TEST_FLAGS)
bool FSlonkMissionExploreTest::RunTest(const FString& Parameters)
{
	FSystems S;
	const int32 Id = S.Missions->DevSpawn(EMissionKind::Explore, EMissionSource::Starfleet);
	const FMission* M = S.Missions->Find(Id);
	if (!TestNotNull(TEXT("an order"), M)) { return false; }
	TestEqual(TEXT("a system"), (int32)M->TargetKind, (int32)EMissionTarget::System);
	const FCatalogueEntry* E = S.Exploration->Find(M->TargetName);
	if (!TestNotNull(TEXT("from the catalogue"), E)) { return false; }
	TestEqual(TEXT("unknown"), (int32)E->State, (int32)EChartState::Unknown);
	const FString Designation = E->Designation;
	FString Reply; FMissionOutcome Out;
	TestTrue(TEXT("accepted"), S.Missions->Accept(Id, Reply));
	TestFalse(TEXT("not there yet"), S.Missions->Act(Id, 0, Out, Reply));
	// Arrival: the ship's state names the system; the exploration tick charts it.
	const FMissionShipState At = S.Ship(M->TargetName);
	S.Missions->AdvanceSeconds(1.f, At);
	S.Exploration->AdvanceSeconds(3.f, At);
	TestEqual(TEXT("charted on arrival"), (int32)S.Exploration->Find(Designation)->State, (int32)EChartState::Charted);
	TestTrue(TEXT("in range"), S.Missions->IsAtTarget(*S.Missions->Find(Id)));
	// The survey option waits for the real survey; the chart is filed with the catalogue's own name.
	TestFalse(TEXT("survey not complete"), S.Missions->Act(Id, 0, Out, Reply));
	TestTrue(TEXT("says so"), Reply.Contains(TEXT("survey")));
	S.Exploration->MarkSurveyed(Designation);
	TestTrue(TEXT("survey carried"), S.Missions->Act(Id, 0, Out, Reply));
	TestTrue(TEXT("no check to fail"), Out.bSuccess);
	TestFalse(TEXT("one stage left"), Out.bMissionOver);
	TestTrue(TEXT("filed"), S.Missions->Act(Id, 0, Out, Reply));
	TestTrue(TEXT("over"), Out.bMissionOver);
	TestEqual(TEXT("complete"), (int32)S.Missions->Find(Id)->State, (int32)EMissionState::Completed);
	TestTrue(TEXT("science"), S.Missions->Find(Id)->ScienceEarned >= 300);
	const FCatalogueEntry* After = S.Exploration->Find(Designation);
	TestEqual(TEXT("named by the catalogue"), After->GivenName, After->ProperName);
	TestEqual(TEXT("the mission follows the name"), S.Missions->Find(Id)->TargetName, After->ProperName);
	// A reset of the catalogue takes the names back everywhere they went.
	const FString Proper = After->ProperName;
	S.Exploration->Reset();
	TestEqual(TEXT("nothing charted"), S.Exploration->CountCharted(), 0);
	TestNull(TEXT("the name is gone"), S.Exploration->Find(Proper));
	TestEqual(TEXT("the mission is back on the catalogue number"), S.Missions->Find(Id)->TargetName, Designation);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkMissionFirstContactTest, "Slonk.Missions.FirstContact", SLONK_TEST_FLAGS)
bool FSlonkMissionFirstContactTest::RunTest(const FString& Parameters)
{
	FSystems S;
	const int32 Id = S.Missions->RaiseEvent(EMissionKind::FirstContact);
	const FMission* M = S.Missions->Find(Id);
	if (!TestNotNull(TEXT("raised"), M)) { return false; }
	TestEqual(TEXT("active"), (int32)M->State, (int32)EMissionState::Active);
	TestEqual(TEXT("four stages"), M->Stages.Num(), 4);
	const FString People = M->Group.ToString();
	TestFalse(TEXT("a people"), People.IsEmpty());
	TestTrue(TEXT("named in the exchange"), M->Stages[1].Text.Contains(People));
	FString Reply; FMissionOutcome Out;
	// Her hull has to be in the neighbourhood to act; the test's state names it.
	TestFalse(TEXT("not in range"), S.Missions->Act(Id, 2, Out, Reply));
	S.Missions->AdvanceSeconds(1.f, S.Ship(TEXT("Sol"), { M->TargetName }));
	// Shields up: the hard start, then hold and wait; either the exchange opens or she leaves.
	TestTrue(TEXT("shields"), S.Missions->Act(Id, 2, Out, Reply));
	TestEqual(TEXT("a hard start"), S.Missions->Find(Id)->Stage, 2);
	TestTrue(TEXT("hold"), S.Missions->Act(Id, 1, Out, Reply));
	if (Out.bMissionOver)
	{
		TestEqual(TEXT("failed"), (int32)S.Missions->Find(Id)->State, (int32)EMissionState::Failed);
		const FContactRecord* C = S.Exploration->ContactWith(People);
		if (TestNotNull(TEXT("recorded"), C)) { TestEqual(TEXT("hostile"), C->Relation, -1); }
		return true;
	}
	TestEqual(TEXT("the exchange"), S.Missions->Find(Id)->Stage, 1);
	TestTrue(TEXT("linguists"), S.Missions->Act(Id, 0, Out, Reply));
	TestEqual(TEXT("terms"), S.Missions->Find(Id)->Stage, 3);
	TestTrue(TEXT("part in peace"), S.Missions->Act(Id, 2, Out, Reply));
	TestTrue(TEXT("over"), Out.bMissionOver);
	TestEqual(TEXT("complete"), (int32)S.Missions->Find(Id)->State, (int32)EMissionState::Completed);
	const FContactRecord* C = S.Exploration->ContactWith(People);
	if (TestNotNull(TEXT("recorded"), C)) { TestTrue(TEXT("not hostile"), C->Relation >= 0); TestEqual(TEXT("where"), C->System, S.Ship().SystemName); }
	return true;
}

// Whose vessel meets the ship: of the peoples of the worlds there, one with ships who is not in the records, the same whatever order
// the worlds come in; and by name, met or not.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkExplorationSpacefarersTest, "Slonk.Exploration.Spacefarers", SLONK_TEST_FLAGS)
bool FSlonkExplorationSpacefarersTest::RunTest(const FString& Parameters)
{
	using X = UExplorationSubsystem;
	auto People = [](ETechAge Age, const TCHAR* Name) { FCivilization C = SlonkCivs::Make(Age, 0.f, 0.f, false); C.Species = Name; return C; };
	const FCivilization Modern = People(ETechAge::Modern, TEXT("Abari")), Silax = People(ETechAge::Starfaring, TEXT("Silax")), Rorosi = People(ETechAge::Starfaring, TEXT("Rorosi")), Nobody;
	FCivilization Ours = SlonkCivs::Colonists(); Ours.Age = ETechAge::Starfaring; Ours.Species = TEXT("Aa");
	TArray<FContactRecord> Met;
	TestTrue(TEXT("nobody there"), X::PickSpacefarers({}, Met) == nullptr);
	TestTrue(TEXT("nobody with ships"), X::PickSpacefarers({ &Modern, &Nobody, nullptr, &Ours }, Met) == nullptr);
	TestTrue(TEXT("the first by name"), X::PickSpacefarers({ &Silax, &Modern, &Rorosi }, Met) == &Rorosi);
	TestTrue(TEXT("in any order"), X::PickSpacefarers({ &Rorosi, &Silax }, Met) == &Rorosi);
	Met.AddDefaulted_GetRef().Species = TEXT("Rorosi");
	TestTrue(TEXT("then the one not met"), X::PickSpacefarers({ &Rorosi, &Silax }, Met) == &Silax);
	TestTrue(TEXT("by name, met or not"), X::PickSpacefarers({ &Rorosi, &Silax }, Met, TEXT("Rorosi")) == &Rorosi);
	TestTrue(TEXT("no such people"), X::PickSpacefarers({ &Rorosi, &Silax }, Met, TEXT("Abari")) == nullptr);
	Met.AddDefaulted_GetRef().Species = TEXT("Silax");
	TestTrue(TEXT("all met"), X::PickSpacefarers({ &Rorosi, &Silax }, Met) == nullptr);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkMissionBeaconTest, "Slonk.Missions.Beacon", SLONK_TEST_FLAGS)
bool FSlonkMissionBeaconTest::RunTest(const FString& Parameters)
{
	FSystems S;
	S.Missions->AdvanceSeconds(1.f, S.Ship());
	const int32 Id = S.Missions->RaiseEvent(EMissionKind::Beacon);
	const FMission* M = S.Missions->Find(Id);
	if (!TestNotNull(TEXT("raised"), M)) { return false; }
	TestEqual(TEXT("no target yet"), (int32)M->TargetKind, (int32)EMissionTarget::None);
	FString Reply; FMissionOutcome Out;
	TestTrue(TEXT("decode"), S.Missions->Act(Id, 0, Out, Reply));
	if (!Out.bSuccess) { TestTrue(TEXT("kept its secret"), Out.bMissionOver); return true; }
	// Decoded: it points at the nearest unknown star of the catalogue, and the source waits there.
	const FMission* After = S.Missions->Find(Id);
	TestEqual(TEXT("a system"), (int32)After->TargetKind, (int32)EMissionTarget::System);
	const FCatalogueEntry* E = S.Exploration->Find(After->TargetName);
	if (TestNotNull(TEXT("in the catalogue"), E)) { TestEqual(TEXT("unknown"), (int32)E->State, (int32)EChartState::Unknown); }
	TestEqual(TEXT("the source"), After->Stage, 1);
	TestFalse(TEXT("not there"), S.Missions->Act(Id, 0, Out, Reply));
	S.Missions->AdvanceSeconds(1.f, S.Ship(After->TargetName));
	TestTrue(TEXT("searched"), S.Missions->Act(Id, 0, Out, Reply));
	TestTrue(TEXT("over"), Out.bMissionOver);
	// With every star charted the decoded signal has nowhere to point: the beacon closes complete, its science kept.
	for (int32 Seed = 1; Seed < 40; ++Seed)
	{
		FSystems T(Seed);
		for (const FCatalogueEntry& Entry : T.Exploration->GetCatalogue()) { T.Exploration->Chart(Entry.Designation, false); }
		T.Missions->AdvanceSeconds(1.f, T.Ship());
		const int32 Id2 = T.Missions->RaiseEvent(EMissionKind::Beacon);
		const int32 Standing0 = T.Missions->GetStanding();
		if (!T.Missions->Act(Id2, 0, Out, Reply) || !Out.bSuccess) { continue; }
		const FMission* Done = T.Missions->Find(Id2);
		TestEqual(TEXT("closed complete"), (int32)Done->State, (int32)EMissionState::Completed);
		TestEqual(TEXT("its science kept"), Done->ScienceEarned, 100);
		TestTrue(TEXT("its regard paid"), T.Missions->GetStanding() > Standing0);
		TestTrue(TEXT("over at once"), Out.bMissionOver);
		return true;
	}
	AddError(TEXT("no seed decoded the beacon"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkFrontierFoundTest, "Slonk.Frontier.Found", SLONK_TEST_FLAGS)
bool FSlonkFrontierFoundTest::RunTest(const FString& Parameters)
{
	FSystems S;
	const FString D = S.Exploration->GetCatalogue()[0].Designation;
	FString World, Why;
	TestFalse(TEXT("not before the chart"), S.Frontier->CanFound(ESettlementKind::Outpost, D, World, Why));
	S.ChartedWithWorlds(0);
	// The outpost first, off the habitable world; then the colony on it; the starbase when Starfleet thinks well of us.
	TestTrue(TEXT("an outpost may be founded"), S.Frontier->CanFound(ESettlementKind::Outpost, D, World, Why));
	TestEqual(TEXT("off the habitable world"), World, D + TEXT(" II"));
	TestFalse(TEXT("no colony without the outpost"), S.Frontier->CanFound(ESettlementKind::Colony, D, World, Why));
	const FSettlement* O = S.Frontier->Found(ESettlementKind::Outpost, D, World);
	if (!TestNotNull(TEXT("founded"), O)) { return false; }
	TestEqual(TEXT("named for its world"), O->Name, D + TEXT(" II Outpost"));
	TestFalse(TEXT("one outpost a system"), S.Frontier->CanFound(ESettlementKind::Outpost, D, World, Why));
	TestTrue(TEXT("a colony may follow"), S.Frontier->CanFound(ESettlementKind::Colony, D, World, Why));
	const FSettlement* C = S.Frontier->Found(ESettlementKind::Colony, D, World);
	if (!TestNotNull(TEXT("settled"), C)) { return false; }
	TestEqual(TEXT("eight hundred"), C->Population, UFrontierSubsystem::ColonyFirstPeople);
	TestTrue(TEXT("a colony world"), S.Frontier->ColonyWorlds().Contains(D + TEXT(" II")));
	TestFalse(TEXT("no starbase unregarded"), S.Frontier->CanFound(ESettlementKind::Starbase, D, World, Why));
	S.Missions->AddStanding(UFrontierSubsystem::StarbaseStandingNeeded, TEXT("test"));
	TestTrue(TEXT("a starbase now"), S.Frontier->CanFound(ESettlementKind::Starbase, D, World, Why));
	const FSettlement* B = S.Frontier->Found(ESettlementKind::Starbase, D, TEXT(""));
	if (!TestNotNull(TEXT("keel laid"), B)) { return false; }
	TestEqual(TEXT("the next number"), B->Name, FString(TEXT("Starbase 400")));
	TestFalse(TEXT("works to go"), B->bCommissioned);
	TestFalse(TEXT("not yet"), S.Frontier->Commission(D, Why));
	TestTrue(TEXT("says how long"), Why.Contains(TEXT("hours")));
	// Eighty hours of ship's time: the works done, the colony a little bigger.
	S.Frontier->AdvanceSeconds(1.f, S.Ship());
	FCrewShipState Clock; S.Roster->DevAdvanceHours(80, Clock);
	S.Frontier->AdvanceSeconds(1.f, S.Ship());
	TestEqual(TEXT("works done"), S.Frontier->WorksHoursLeft(D), 0.0);
	TestTrue(TEXT("commissioned"), S.Frontier->Commission(D, Why));
	TestTrue(TEXT("the colony grew"), S.Frontier->AtWorld(D + TEXT(" II"))->Population > UFrontierSubsystem::ColonyFirstPeople);
	// The system renamed: the settlements follow.
	FString Reply;
	TestTrue(TEXT("renamed"), S.Exploration->Name(D, TEXT("Vashti"), Reply));
	TestNotNull(TEXT("the colony by the new name"), S.Frontier->Find(TEXT("Vashti"), ESettlementKind::Colony));
	TestNotNull(TEXT("its world too"), S.Frontier->AtWorld(TEXT("Vashti II")));
	// Struck: a small colony is lost entire.
	FString Text;
	S.Frontier->Strike(TEXT("Vashti II"), false, Text);
	TestEqual(TEXT("gone"), S.Frontier->AtWorld(TEXT("Vashti II"))->Population, 0.0);
	TestEqual(TEXT("no colony worlds"), S.Frontier->ColonyWorlds().Num(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkMissionOutpostTest, "Slonk.Missions.Outpost", SLONK_TEST_FLAGS)
bool FSlonkMissionOutpostTest::RunTest(const FString& Parameters)
{
	FSystems S;
	const FString D = S.ChartedWithWorlds(0);
	const int32 Id = S.Missions->DevSpawn(EMissionKind::Outpost, EMissionSource::Starfleet);
	const FMission* M = S.Missions->Find(Id);
	if (!TestNotNull(TEXT("an order"), M)) { return false; }
	TestEqual(TEXT("a system"), (int32)M->TargetKind, (int32)EMissionTarget::System);
	TestEqual(TEXT("the charted one"), M->TargetName, D);
	TestEqual(TEXT("one order a system"), S.Missions->DevSpawn(EMissionKind::Outpost, EMissionSource::Starfleet), -1);
	TestEqual(TEXT("nor by proposal"), S.Missions->DevSpawnAt(EMissionKind::Outpost, EMissionSource::Starfleet, D, FString()), -1);
	FString Reply; FMissionOutcome Out;
	TestTrue(TEXT("accepted"), S.Missions->Accept(Id, Reply));
	// The module is loaded alongside any starbase, the site chosen in the system, the outpost raised there.
	TestEqual(TEXT("the stage wants a starbase"), S.Missions->TargetNameOf(*M), FString(TEXT("a starbase")));
	TestFalse(TEXT("not alongside"), S.Missions->Act(Id, 0, Out, Reply));
	S.Missions->AdvanceSeconds(1.f, S.Alongside());
	TestTrue(TEXT("loaded"), S.Missions->Act(Id, 0, Out, Reply));
	TestEqual(TEXT("the site next"), S.Missions->Find(Id)->Stage, 1);
	TestFalse(TEXT("not in the system"), S.Missions->Act(Id, 0, Out, Reply));
	S.Missions->AdvanceSeconds(1.f, S.Ship(D));
	TestTrue(TEXT("site chosen"), S.Missions->Act(Id, 0, Out, Reply));
	TestEqual(TEXT("raising next"), S.Missions->Find(Id)->Stage, 2);
	TestFalse(TEXT("a site"), S.Missions->Find(Id)->Site.IsEmpty());
	for (int32 i = 0; i < 12 && !Out.bMissionOver; ++i) { TestTrue(TEXT("raising"), S.Missions->Act(Id, 0, Out, Reply)); }
	TestTrue(TEXT("over"), Out.bMissionOver);
	TestEqual(TEXT("complete"), (int32)S.Missions->Find(Id)->State, (int32)EMissionState::Completed);
	const FSettlement* O = S.Frontier->Find(D, ESettlementKind::Outpost);
	if (TestNotNull(TEXT("the outpost exists"), O)) { TestEqual(TEXT("at the site"), O->World, S.Missions->Find(Id)->Site); }
	// The starbase: the keel laid in the system, the commissioning refused until the works are done.
	S.Missions->AddStanding(UFrontierSubsystem::StarbaseStandingNeeded, TEXT("test"));
	const int32 Id2 = S.Missions->DevSpawn(EMissionKind::Starbase, EMissionSource::Starfleet);
	if (!TestTrue(TEXT("a starbase order"), Id2 > 0)) { return false; }
	TestTrue(TEXT("the works are in the deadline"), S.Missions->Find(Id2)->DeadlineStardate >= S.Missions->Stardate() + UFrontierSubsystem::StarbaseWorksHours / 24.0 + 2.0 - 0.01);
	TestTrue(TEXT("accepted"), S.Missions->Accept(Id2, Reply));
	S.Missions->AdvanceSeconds(1.f, S.Alongside());
	TestTrue(TEXT("corps embarked"), S.Missions->Act(Id2, 0, Out, Reply));
	S.Missions->AdvanceSeconds(1.f, S.Ship(D));
	TestTrue(TEXT("keel laid"), S.Missions->Act(Id2, 0, Out, Reply));
	TestNotNull(TEXT("the works begun"), S.Frontier->Find(D, ESettlementKind::Starbase));
	TestFalse(TEXT("commissioning refused"), S.Missions->Act(Id2, 1, Out, Reply));
	TestTrue(TEXT("says the hours"), Reply.Contains(TEXT("hours")));
	TestTrue(TEXT("the watch held"), S.Missions->Act(Id2, 0, Out, Reply));
	TestEqual(TEXT("still the works"), S.Missions->Find(Id2)->Stage, 2);
	S.Frontier->AdvanceSeconds(1.f, S.Ship(D));
	FCrewShipState Clock; S.Roster->DevAdvanceHours(80, Clock);
	S.Frontier->AdvanceSeconds(1.f, S.Ship(D));
	S.Missions->AdvanceSeconds(1.f, S.Ship(D));
	TestTrue(TEXT("commissioned"), S.Missions->Act(Id2, 1, Out, Reply));
	TestTrue(TEXT("no check to fail"), Out.bSuccess && Out.bMissionOver);
	TestTrue(TEXT("in commission"), S.Frontier->Find(D, ESettlementKind::Starbase)->bCommissioned);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkMissionImpactTest, "Slonk.Missions.Impact", SLONK_TEST_FLAGS)
bool FSlonkMissionImpactTest::RunTest(const FString& Parameters)
{
	FSystems S;
	const FString D = S.ChartedWithWorlds(0);
	const FString World = D + TEXT(" II");
	S.Frontier->Found(ESettlementKind::Outpost, D, World);
	S.Frontier->Found(ESettlementKind::Colony, D, World);
	S.Missions->AdvanceSeconds(1.f, S.Ship(D));
	// A rock for the colony world: tracked, then diverted at the rock.
	const int32 Id = S.Missions->RaiseEvent(EMissionKind::Impact);
	const FMission* M = S.Missions->Find(Id);
	if (!TestNotNull(TEXT("raised"), M)) { return false; }
	TestEqual(TEXT("the colony world"), M->TargetName, World);
	TestTrue(TEXT("a rock named"), M->Site.StartsWith(TEXT("Asteroid")) || M->Site.StartsWith(TEXT("Comet")));
	TestTrue(TEXT("hours to the landing"), M->ImpactHours >= 20.0 && M->ImpactHours <= 44.0);
	TestTrue(TEXT("the deadline is the landing"), FMath::IsNearlyEqual(M->DeadlineStardate, S.Missions->Stardate() + M->ImpactHours / 24.0, 0.01));
	FString Reply; FMissionOutcome Out;
	TestTrue(TEXT("the evacuation"), S.Missions->Act(Id, 1, Out, Reply));
	TestEqual(TEXT("warned if it carried"), S.Missions->Find(Id)->bEvacuated, Out.bSuccess);
	TestEqual(TEXT("divert next"), S.Missions->Find(Id)->Stage, 1);
	TestFalse(TEXT("the rock not in range"), S.Missions->Act(Id, 0, Out, Reply));
	S.Missions->AdvanceSeconds(1.f, S.Ship(D, { M->Site }));
	for (int32 i = 0; i < 12 && !Out.bMissionOver; ++i) { TestTrue(TEXT("tried"), S.Missions->Act(Id, i % 2, Out, Reply)); }
	TestTrue(TEXT("diverted"), Out.bMissionOver);
	TestEqual(TEXT("complete"), (int32)S.Missions->Find(Id)->State, (int32)EMissionState::Completed);
	TestEqual(TEXT("the colony untouched"), S.Frontier->AtWorld(World)->Population, UFrontierSubsystem::ColonyFirstPeople);
	// Another, left alone: the hour comes, the rock lands, the colony is lost and Starfleet's regard with it.
	const int32 Id2 = S.Missions->RaiseEvent(EMissionKind::Impact);
	if (!TestTrue(TEXT("raised again"), Id2 > 0)) { return false; }
	const int32 Standing0 = S.Missions->GetStanding();
	FCrewShipState Clock; S.Roster->DevAdvanceHours(60, Clock);
	S.Missions->AdvanceSeconds(1.f, S.Ship(D));
	TestEqual(TEXT("failed"), (int32)S.Missions->Find(Id2)->State, (int32)EMissionState::Failed);
	TestEqual(TEXT("the regard lost"), S.Missions->GetStanding(), Standing0 - 40);
	TestEqual(TEXT("the colony gone"), S.Frontier->AtWorld(World)->Population, 0.0);
	// A third, for another colony, abandoned by the captain: the rock is still real, and its landing is still the
	// ship's failure.
	const FString D2 = S.ChartedWithWorlds(1); const FString World2 = D2 + TEXT(" II");
	S.Frontier->Found(ESettlementKind::Outpost, D2, World2); S.Frontier->Found(ESettlementKind::Colony, D2, World2);
	S.Missions->AdvanceSeconds(1.f, S.Ship(D2));
	const int32 Id3 = S.Missions->RaiseEvent(EMissionKind::Impact);
	if (!TestTrue(TEXT("raised a third time"), Id3 > 0)) { return false; }
	const FString Rock3 = S.Missions->Find(Id3)->Site;
	TestTrue(TEXT("abandoned"), S.Missions->Abandon(Id3, Reply));
	TestFalse(TEXT("the rock is still out there"), S.Missions->Find(Id3)->bRockResolved);
	const int32 Standing1 = S.Missions->GetStanding();
	S.Missions->ImpactOutcome(Rock3, World2, EImpactOutcome::Struck);
	TestEqual(TEXT("the second colony gone"), S.Frontier->AtWorld(World2)->Population, 0.0);
	TestEqual(TEXT("failed after all"), (int32)S.Missions->Find(Id3)->State, (int32)EMissionState::Failed);
	TestTrue(TEXT("the rock done with"), S.Missions->Find(Id3)->bRockResolved);
	TestEqual(TEXT("the loss taken"), S.Missions->GetStanding(), Standing1 - 40);
	S.Missions->ImpactOutcome(Rock3, World2, EImpactOutcome::Struck);
	TestEqual(TEXT("once"), S.Missions->GetStanding(), Standing1 - 40);
	// A fourth, abandoned with its rock still out: the world is spoken for until the rock is done with.
	const FString D3 = S.ChartedWithWorlds(2); const FString World3 = D3 + TEXT(" II");
	S.Frontier->Found(ESettlementKind::Outpost, D3, World3); S.Frontier->Found(ESettlementKind::Colony, D3, World3);
	S.Missions->AdvanceSeconds(1.f, S.Ship(D3));
	const int32 Id4 = S.Missions->RaiseEvent(EMissionKind::Impact);
	if (!TestTrue(TEXT("raised a fourth time"), Id4 > 0)) { return false; }
	TestTrue(TEXT("abandoned too"), S.Missions->Abandon(Id4, Reply));
	TestEqual(TEXT("no second rock for a world under one"), S.Missions->RaiseEvent(EMissionKind::Impact), -1);
	// (No court judges it while the rock is out there; and a world that is spared has not paid, whoever let it go by.)
	{
		TArray<FMission> Rec; for (int32 i = 0; i < 2; ++i) { Rec.Add(AssizeWas(9010 + 4 * i, EMissionKind::Anomaly, EMissionSource::Event, EMissionState::Completed, TEXT("c"))); Rec.Add(AssizeWas(9011 + 4 * i, EMissionKind::Medical, EMissionSource::Starfleet, EMissionState::Failed, TEXT("f"))); Rec.Add(AssizeWas(9012 + 4 * i, EMissionKind::Medical, EMissionSource::Starfleet, EMissionState::Failed)); }
		const auto Called = [&](int32 CaseId)
		{
			TArray<FMission> All = Rec;
			All.Add(*S.Missions->Find(CaseId));
			const auto Deeds = SlonkAssize::Call(All);
			TestTrue(TEXT("a court for the rest"), !Deeds.IsEmpty());
			return Deeds.ContainsByPredicate([CaseId](const FAssizeDeed& X) { return X.Mission == CaseId; });
		};
		TestEqual(TEXT("the one that landed: nothing to be said for it"), SlonkAssize::FactsOf(*S.Missions->Find(Id3)), 0);
		TestFalse(TEXT("not called with the rock on its way"), Called(Id4));
		S.Missions->ImpactOutcome(S.Missions->Find(Id4)->Site, World3, EImpactOutcome::Averted);
		TestTrue(TEXT("called when it has gone wide, and nobody paid"), Called(Id4) && SlonkAssize::FactsText(SlonkAssize::FactsOf(*S.Missions->Find(Id4))) == TEXT("nobody else paid for it"));
	}
	// A world not ours struck: the scar is the frontier's to keep.
	S.Missions->ImpactOutcome(TEXT("Asteroid 0-Z"), D3 + TEXT(" III"), EImpactOutcome::Struck);
	TestEqual(TEXT("a quarter of its lights"), S.Frontier->WorldScar(D3 + TEXT(" III")), 0.25f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkMissionColonyTest, "Slonk.Missions.Colony", SLONK_TEST_FLAGS)
bool FSlonkMissionColonyTest::RunTest(const FString& Parameters)
{
	FSystems S;
	const FString D = S.ChartedWithWorlds(0);
	const FString World = D + TEXT(" II");
	S.Frontier->Found(ESettlementKind::Outpost, D, World);
	const int32 Id = S.Missions->DevSpawn(EMissionKind::Colony, EMissionSource::Starfleet);
	const FMission* M = S.Missions->Find(Id);
	if (!TestNotNull(TEXT("an order"), M)) { return false; }
	TestEqual(TEXT("the habitable world"), M->TargetName, World);
	TestEqual(TEXT("its system"), M->Site, D);
	TestEqual(TEXT("one order a system"), S.Missions->DevSpawn(EMissionKind::Colony, EMissionSource::Starfleet), -1);
	FString Reply; FMissionOutcome Out;
	TestTrue(TEXT("accepted"), S.Missions->Accept(Id, Reply));
	S.Missions->AdvanceSeconds(1.f, S.Alongside());
	TestTrue(TEXT("embarked"), S.Missions->Act(Id, 1, Out, Reply));   // the volunteers: six hundred, or five when it goes badly
	const double People = Out.bSuccess ? 600.0 : 500.0;
	TestFalse(TEXT("not at the world"), S.Missions->Act(Id, 0, Out, Reply));
	TestNull(TEXT("no colony yet"), S.Frontier->Find(D, ESettlementKind::Colony));
	S.Missions->AdvanceSeconds(1.f, S.Ship(D, { World }));
	TestTrue(TEXT("landed"), S.Missions->Act(Id, 0, Out, Reply));
	TestEqual(TEXT("the first weeks next"), S.Missions->Find(Id)->Stage, 2);
	// The colony is theirs from the landing: lit, counted, and a world the sky can threaten.
	if (!TestNotNull(TEXT("founded at the landing"), S.Frontier->Find(D, ESettlementKind::Colony))) { return false; }
	TestTrue(TEXT("a colony world"), S.Frontier->ColonyWorlds().Contains(World));
	TestEqual(TEXT("the people who embarked"), S.Frontier->Find(D, ESettlementKind::Colony)->Population, People);
	TestTrue(TEXT("the ship leaves them to it"), S.Missions->Act(Id, 1, Out, Reply));
	TestTrue(TEXT("over"), Out.bMissionOver);
	int32 Colonies = 0; for (const FSettlement* X : S.Frontier->InSystem(D)) { if (X->Kind == ESettlementKind::Colony) { ++Colonies; } }
	TestEqual(TEXT("one colony"), Colonies, 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkFrontierPrimeTest, "Slonk.Frontier.Prime", SLONK_TEST_FLAGS)
bool FSlonkFrontierPrimeTest::RunTest(const FString& Parameters)
{
	// Two lit worlds, both habitable: nothing of ours goes to either; the outpost takes the dead one.
	FSystems S;
	const FString D = S.Exploration->GetCatalogue()[0].Designation;
	S.Exploration->Chart(D, false);
	S.Exploration->SetWorldsForTest(D, { D + TEXT(" I"), D + TEXT(" II"), D + TEXT(" III") }, { D + TEXT(" II"), D + TEXT(" III") }, D + TEXT(" II"), { D + TEXT(" II"), D + TEXT(" III") });
	const FCatalogueEntry* E = S.Exploration->Find(D);
	TestTrue(TEXT("the second lit world is theirs too"), E && E->IsLit(D + TEXT(" III")));
	FString World, Why;
	TestTrue(TEXT("an outpost may be founded"), S.Frontier->CanFound(ESettlementKind::Outpost, D, World, Why));
	TestEqual(TEXT("off the dead world"), World, D + TEXT(" I"));
	TestNotNull(TEXT("founded"), S.Frontier->Found(ESettlementKind::Outpost, D, World));
	TestFalse(TEXT("no colony in someone's sky"), S.Frontier->CanFound(ESettlementKind::Colony, D, World, Why));
	TestTrue(TEXT("says whose"), Why.Contains(TEXT("someone's")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkFrontierScarTest, "Slonk.Frontier.Scar", SLONK_TEST_FLAGS)
bool FSlonkFrontierScarTest::RunTest(const FString& Parameters)
{
	// A warned strike on a big colony: a third die, the lights carry the scar until the people are back.
	FSystems S;
	const FString D = S.ChartedWithWorlds(0); const FString World = D + TEXT(" II");
	S.Frontier->Found(ESettlementKind::Outpost, D, World);
	const FSettlement* C = S.Frontier->Found(ESettlementKind::Colony, D, World, 10000.0);
	if (!TestNotNull(TEXT("settled"), C)) { return false; }
	TestEqual(TEXT("ten thousand"), C->Population, 10000.0);
	FString Text; S.Frontier->Strike(World, true, Text);
	C = S.Frontier->AtWorld(World);
	TestEqual(TEXT("sixty-five hundred left"), C->Population, 6500.0);
	TestEqual(TEXT("scarred by half"), C->Scar, 0.5f);
	// Forty-four days at one in a hundred: past ten thousand again, the scar gone.
	S.Frontier->AdvanceSeconds(1.f, S.Ship());
	FCrewShipState Clock; S.Roster->DevAdvanceHours(44 * 24, Clock);
	S.Frontier->AdvanceSeconds(1.f, S.Ship());
	C = S.Frontier->AtWorld(World);
	TestTrue(TEXT("grown back"), C->Population >= 10000.0);
	TestEqual(TEXT("the scar gone"), C->Scar, 1.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkImpactorTrackTest, "Slonk.Impactor.Track", SLONK_TEST_FLAGS)
bool FSlonkImpactorTrackTest::RunTest(const FString& Parameters)
{
	// A track past a point: the miss is the perpendicular, the time the run to it; behind the rock it is the distance now.
	const FVector Pos(0, 0, 0), Vel(1000, 0, 0);
	TestTrue(TEXT("the miss"), FMath::IsNearlyEqual(AImpactor::TrackMissDistance(Pos, Vel, FVector(1.0e6, 500, 0)), 500.0, 1.0e-6));
	TestTrue(TEXT("the time"), FMath::IsNearlyEqual(AImpactor::TrackSecondsToClosest(Pos, Vel, FVector(1.0e6, 500, 0)), 1000.0, 1.0e-6));
	TestTrue(TEXT("dead on"), AImpactor::TrackMissDistance(Pos, Vel, FVector(5.0e5, 0, 0)) < 1.0e-6);
	TestTrue(TEXT("behind"), FMath::IsNearlyEqual(AImpactor::TrackMissDistance(Pos, Vel, FVector(-1000, 0, 0)), 1000.0, 1.0e-6));
	TestEqual(TEXT("no time behind"), AImpactor::TrackSecondsToClosest(Pos, Vel, FVector(-1000, 0, 0)), 0.0);
	// A sideways push a day out clears a world: eighty metres a second over twenty hours is a radius and more.
	const FVector Far(-2.5e6 * 20 * 3600, 0, 0);
	TestTrue(TEXT("on course from far"), AImpactor::TrackMissDistance(Far, FVector(2.5e6, 0, 0), Pos) < 1.0);
	TestTrue(TEXT("pushed clear"), AImpactor::TrackMissDistance(Far, FVector(2.5e6, 9000, 0), Pos) > 6.0e8);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkInteriorRoomsTest, "Slonk.Interior.Rooms", SLONK_TEST_FLAGS)
bool FSlonkInteriorRoomsTest::RunTest(const FString& Parameters)
{
	// Every signature room is named and decked; the lift stops at the corridor for the rooms off it and nowhere
	// else, and the three off it share its deck. The plan's kinds have generic names and no deck of their own.
	for (int32 i = SlonkSignatureRooms; i < (int32)EShipRoom::Count; ++i)
	{
		TestTrue(TEXT("a kind is named"), !UShipInteriorComponent::RoomName((EShipRoom)i).IsEmpty());
		TestTrue(TEXT("a kind has no deck"), UShipInteriorComponent::DeckOf((EShipRoom)i).IsEmpty());
		TestFalse(TEXT("a kind is no lift stop"), UShipInteriorComponent::IsLiftStop((EShipRoom)i));
	}
	for (int32 i = 0; i < SlonkSignatureRooms; ++i)
	{
		const EShipRoom R = (EShipRoom)i;
		TestTrue(TEXT("named"), !UShipInteriorComponent::RoomName(R).IsEmpty());
		TestTrue(TEXT("decked"), !UShipInteriorComponent::DeckOf(R).IsEmpty());
		const EShipRoom Stop = UShipInteriorComponent::LiftStop(R);
		TestTrue(TEXT("a stop has its own lift"), UShipInteriorComponent::IsLiftStop(Stop));
		const bool bOff = R == EShipRoom::Sickbay || R == EShipRoom::Transporter || R == EShipRoom::RecDeck;
		TestEqual(TEXT("off the corridor or not"), (int32)Stop, (int32)(bOff ? EShipRoom::Corridor : R));
		if (bOff) { TestEqual(TEXT("on the corridor's deck"), UShipInteriorComponent::DeckOf(R), UShipInteriorComponent::DeckOf(EShipRoom::Corridor)); }
	}
	TestEqual(TEXT("the console's words"), (int32)AStarshipPawn::RoomFromWord(TEXT("torp")), (int32)EShipRoom::TorpedoBay);
	TestEqual(TEXT("the console's words"), (int32)AStarshipPawn::RoomFromWord(TEXT("Mess")), (int32)EShipRoom::Mess);
	TestEqual(TEXT("the console's words"), (int32)AStarshipPawn::RoomFromWord(TEXT("nowhere")), (int32)EShipRoom::Count);
	// A deck by its letter names the lift's stop there: deck G is the corridor, not sickbay; deck C the mess.
	TestEqual(TEXT("deck g"), (int32)AStarshipPawn::RoomFromWord(TEXT("deckg")), (int32)EShipRoom::Corridor);
	TestEqual(TEXT("deck c"), (int32)AStarshipPawn::RoomFromWord(TEXT("deckc")), (int32)EShipRoom::Mess);
	TestEqual(TEXT("deck z"), (int32)AStarshipPawn::RoomFromWord(TEXT("deckz")), (int32)EShipRoom::Count);
	// The compartments the crew are placed in (and the hits find them in) are rooms of the interior.
	for (const TCHAR* Name : { TEXT("Officers' mess"), TEXT("Rec deck"), TEXT("Crew quarters"), TEXT("Officers' quarters"), TEXT("Torpedo bay"), TEXT("Cargo bays"), TEXT("Sickbay"), TEXT("Main engineering"), TEXT("Main bridge"), TEXT("Shuttle bay") })
	{
		bool bFound = false;
		for (int32 i = 0; i < SlonkSignatureRooms; ++i) { if (UShipInteriorComponent::RoomName((EShipRoom)i) == Name) { bFound = true; } }
		TestTrue(*FString::Printf(TEXT("%s is a room"), Name), bFound);
	}
	return true;
}

namespace
{
	/** An oriented box in a deck's plane: a room, a bay's footprint, or a set's box (yaw 0). */
	struct FObb { FVector2D C; double HX, HY, Yaw; };
	/** Whether two oriented boxes overlap once each is shrunk by a margin: the separating-axis test over the
	 *  four edge normals. */
	bool ObbOverlap(const FObb& A, const FObb& B, double Shrink)
	{
		auto Axes = [](const FObb& R, FVector2D Out[2]) { Out[0] = FVector2D(FMath::Cos(R.Yaw), FMath::Sin(R.Yaw)); Out[1] = FVector2D(-Out[0].Y, Out[0].X); };
		FVector2D AA[2], BA[2]; Axes(A, AA); Axes(B, BA);
		const FVector2D D = B.C - A.C;
		const double AH[2] = { A.HX - Shrink, A.HY - Shrink }, BH[2] = { B.HX - Shrink, B.HY - Shrink };
		for (const FVector2D* Set : { AA, BA })
		{
			for (int32 k = 0; k < 2; ++k)
			{
				const FVector2D Ax = Set[k];
				const double RA = FMath::Abs(FVector2D::DotProduct(Ax, AA[0])) * AH[0] + FMath::Abs(FVector2D::DotProduct(Ax, AA[1])) * AH[1];
				const double RB = FMath::Abs(FVector2D::DotProduct(Ax, BA[0])) * BH[0] + FMath::Abs(FVector2D::DotProduct(Ax, BA[1])) * BH[1];
				if (FMath::Abs(FVector2D::DotProduct(Ax, D)) > RA + RB) { return false; }
			}
		}
		return true;
	}
	FObb RoomObb(const FPlanRoom& R) { return { FVector2D(R.Center.X, R.Center.Y), R.Half.X, R.Half.Y, R.Yaw }; }
	/** A bay's footprint: its length along, the section's waist across. */
	FObb BayObb(const FPlanBay& B) { const FVector D = B.Dir(); return { FVector2D(B.Mid().X, B.Mid().Y), B.Length() / 2, SlonkPlan::CorrW, FMath::Atan2(D.Y, D.X) }; }
	FObb BoxObb(const FBox& B) { return { FVector2D((B.Min.X + B.Max.X) / 2, (B.Min.Y + B.Max.Y) / 2), (B.Max.X - B.Min.X) / 2, (B.Max.Y - B.Min.Y) / 2, 0.0 }; }
	bool BoxesOverlap(const FPlanRoom& A, const FPlanRoom& B, double Shrink) { return ObbOverlap(RoomObb(A), RoomObb(B), Shrink); }
	/** Whether a passage's section at a deck's floor passes through a box's height (the sets stand two decks tall in places). */
	bool CrossesHeight(const FBox& K, double Floor) { return K.Min.Z < Floor + SlonkPlan::CorrH - 5.0 && K.Max.Z > Floor + 5.0; }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkCrewWalkersTest, "Slonk.Crew.Walkers", SLONK_TEST_FLAGS)
bool FSlonkCrewWalkersTest::RunTest(const FString& Parameters)
{
	// Routes through the plan for the crew on their shifts: along a deck on foot, between decks by the nearest
	// stops, from a set's own door straight by lift; every room on a deck with stops reaches one.
	FShipPlan P;
	TArray<FPlanReserved> Reserved;
	{
		auto R = [&](const TCHAR* N, FVector C, FVector H) { FPlanReserved K; K.Name = N; K.Box = FBox(C - H, C + H); Reserved.Add(K); };
		R(TEXT("Sickbay"), FVector(6600, 0, 1600), FVector(600, 450, 150));
		R(TEXT("Transporter room"), FVector(7200, -1500, 1600), FVector(400, 350, 150));
		R(TEXT("Deck G corridor"), FVector(5880, -470, 1580), FVector(120, 680, 130));
		R(TEXT("Deck G corridor"), FVector(6850, -1030, 1580), FVector(850, 120, 130));
		R(TEXT("Rec deck"), FVector(4710, -200, 1750), FVector(900, 700, 300));
	}
	SlonkPlan::Build(P, 1.0, Reserved);
	// A set's door as the interior adds it: engineering's shut lift door on deck O.
	const int32 DeckO = P.DeckIndex('O', EDeckSection::Secondary), DeckF = P.DeckIndex('F', EDeckSection::Saucer);
	int32 EngStop = INDEX_NONE;
	{ FPlanStop S; S.Name = TEXT("Main engineering"); S.Deck = DeckO; S.bWalkIn = false; S.Shaft = TEXT("Set"); S.Car = FVector(-100, 0, P.Decks[DeckO].Floor); S.Facing = FVector(1, 0, 0); EngStop = P.Stops.Add(S); }
	FPlanRouter Router(P);
	TestTrue(TEXT("hundreds of bays as nodes"), Router.NumNodes() > 500);
	AddInfo(FString::Printf(TEXT("%d nodes"), Router.NumNodes()));
	auto RoomOn = [&](int32 Deck, int32 Skip) -> const FPlanRoom* { int32 n = 0; for (const FPlanRoom& R : P.Rooms) { if (R.Deck == Deck && n++ == Skip) { return &R; } } return nullptr; };
	const FPlanRoom* FA = RoomOn(DeckF, 0); const FPlanRoom* FB = RoomOn(DeckF, 120);
	const FPlanRoom* OA = RoomOn(DeckO, 2);
	if (!FA || !FB || !OA) { AddError(TEXT("rooms on F and O")); return false; }
	auto Contiguous = [&](const FPlanRoute& R) { for (const FPlanRouteLeg& L : R.Legs) { for (int32 i = 1; i < L.Points.Num(); ++i) { if (FVector::Dist2D(L.Points[i - 1], L.Points[i]) > 700.0) { return false; } } } return true; };
	// Along deck F on foot, bay to bay.
	FPlanRoute R1;
	TestTrue(TEXT("a walk along deck F"), Router.Route(DeckF, FA->Door, INDEX_NONE, DeckF, FB->Door, INDEX_NONE, R1));
	TestEqual(TEXT("one leg on foot"), R1.Legs.Num(), 1);
	TestTrue(TEXT("a real distance"), R1.Walked() > 2000.0);
	TestTrue(TEXT("no leap between points"), Contiguous(R1));
	// Deck F to deck O: foot, lift, foot.
	FPlanRoute R2;
	TestTrue(TEXT("F to O routes"), Router.Route(DeckF, FA->Door, INDEX_NONE, DeckO, OA->Door, INDEX_NONE, R2));
	TestEqual(TEXT("walk, lift, walk"), R2.Legs.Num(), 3);
	if (R2.Legs.Num() == 3)
	{
		TestTrue(TEXT("the middle leg is the lift"), R2.Legs[1].bLift && !R2.Legs[0].bLift && !R2.Legs[2].bLift);
		TestTrue(TEXT("the lift takes seconds"), R2.Legs[1].Seconds > 2.0);
		TestTrue(TEXT("both stops are walked into"), P.Stops[R2.Legs[1].FromStop].bWalkIn && P.Stops[R2.Legs[1].ToStop].bWalkIn);
		TestTrue(TEXT("the first leg starts at the room's door"), R2.Legs[0].Points.Num() && R2.Legs[0].Points[0].Equals(FA->Door, 1.0));
		TestTrue(TEXT("the last leg ends at the room's door"), R2.Legs[2].Points.Num() && R2.Legs[2].Points.Last().Equals(OA->Door, 1.0));
	}
	TestTrue(TEXT("no leap between points across decks"), Contiguous(R2));
	// From engineering's shut door: by lift at once, then on foot.
	FPlanRoute R3;
	TestTrue(TEXT("from a set's door"), Router.Route(DeckO, FVector::ZeroVector, EngStop, DeckF, FB->Door, INDEX_NONE, R3));
	TestEqual(TEXT("lift then walk"), R3.Legs.Num(), 2);
	if (R3.Legs.Num() == 2) { TestTrue(TEXT("the ride first"), R3.Legs[0].bLift && R3.Legs[0].FromStop == EngStop && !R3.Legs[1].bLift); }
	// A ring's seam is an edge: its last bay is one step from its first.
	{
		int32 Outer = INDEX_NONE;
		for (int32 st = 0; st < P.Stretches.Num(); ++st) { if (P.Stretches[st].Deck == DeckF && P.Stretches[st].Name == TEXT("outer ring")) { Outer = st; break; } }
		TArray<FVector> Seam;
		TestTrue(TEXT("the outer ring's seam joins"), Outer != INDEX_NONE && Router.Walk(Router.NodeOf(Outer, 0), Router.NodeOf(Outer, P.Stretches[Outer].Bays.Num() - 1), Seam));
		TestTrue(TEXT("across the seam in a step"), Seam.Num() == 2);
	}
	// Two rooms off the same set door walk between them, no ride.
	FPlanRoute R4;
	TestTrue(TEXT("shared door routes"), Router.Route(DeckO, FVector(100, 0, 0), EngStop, DeckO, FVector(200, 0, 0), EngStop, R4));
	TestTrue(TEXT("a walk, not a ride"), R4.Legs.Num() == 1 && !R4.Legs[0].bLift);
	// Deck G has no walk-in stop: its passage's rooms walk to the passage's open end on the authored corridor.
	{
		const int32 DeckG = P.DeckIndex('G', EDeckSection::Saucer);
		TestTrue(TEXT("deck G rides from the corridor's door"), !Router.DeckHasStop(DeckG));
		const FPlanRoom* GR = nullptr; for (const FPlanRoom& R : P.Rooms) { if (R.Deck == DeckG) { GR = &R; break; } }
		TArray<FVector> Along;
		TestTrue(TEXT("a deck G room reaches the passage's open end"), GR && !P.Stretches[GR->Stretch].bEnd0 && Router.Walk(Router.NodeOf(GR->Stretch, GR->Bay), Router.NodeOf(GR->Stretch, 0), Along) && Along.Num() >= 1);
	}
	// Every room on a deck with walk-in stops reaches one on foot.
	int32 Cut = 0, Tried = 0;
	for (const FPlanRoom& R : P.Rooms)
	{
		bool bStops = false; for (const FPlanStop& S : P.Stops) { if (S.Deck == R.Deck && S.bWalkIn) { bStops = true; break; } }
		if (!bStops || (Tried++ % 3) != 0) { continue; }
		const int32 N = Router.NodeNear(R.Deck, R.Door);
		if (N == INDEX_NONE) { ++Cut; if (Cut <= 5) { AddInfo(FString::Printf(TEXT("no bay near %s's door"), *R.Name)); } continue; }
		FPlanRoute Rr;
		if (!Router.Route(R.Deck, R.Door, INDEX_NONE, DeckF, FA->Door, INDEX_NONE, Rr)) { ++Cut; if (Cut <= 5) { AddInfo(FString::Printf(TEXT("no route from %s (deck %s)"), *R.Name, *P.Decks[R.Deck].Label())); } }
	}
	TestEqual(TEXT("every room reaches a lift"), Cut, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkInteriorBridgeTest, "Slonk.Interior.Bridge", SLONK_TEST_FLAGS)
bool FSlonkInteriorBridgeTest::RunTest(const FString& Parameters)
{
	// Where one stands on the bridge, up from the captain's chair and at each lift, is clear of the blocks that stand for
	// its rail, its wall and the chair: in one of them the feet would be put on top of it, and the eyes in the ceiling.
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("SlonkBridgeTest")); World->AddToRoot();
	AActor* Owner = World->SpawnActor<AActor>();
	UBridgeInteriorComponent* Bridge = NewObject<UBridgeInteriorComponent>(Owner);
	Owner->SetRootComponent(Bridge); Bridge->RegisterComponent(); Bridge->SetStyle(EBridgeStyle::RefitMesh);
	TArray<UBoxComponent*> Blocks; Owner->GetComponents(Blocks);
	Blocks.RemoveAll([](const UBoxComponent* B) { return !B->GetName().StartsWith(TEXT("BridgeWalk")); });
	TestTrue(FString::Printf(TEXT("the bridge has its blocks (%d)"), Blocks.Num()), Blocks.Num() > 30);
	auto Clear = [&](const TCHAR* What, const FTransform& Spot)
	{
		const FVector Feet = Bridge->GetComponentTransform().TransformPosition(Spot.GetLocation());
		bool bFloor = false;
		for (const UBoxComponent* B : Blocks)
		{
			const FTransform& T = B->GetComponentTransform(); const FVector Half = B->GetUnscaledBoxExtent();
			const FVector At = T.InverseTransformPosition(Feet);
			const FVector Out(FMath::Max(FMath::Abs(At.X) - Half.X, 0.0), FMath::Max(FMath::Abs(At.Y) - Half.Y, 0.0), 0.0);
			if (FMath::IsNearlyEqual(At.Z, Half.Z, 1.0)) { bFloor |= Out.IsNearlyZero(); continue; }
			TestTrue(FString::Printf(TEXT("%s, %s: %.0f cm from %s"), What, *Feet.ToCompactString(), Out.Size(), *B->GetName()), Out.Size() >= 15.0 || At.Z > Half.Z || At.Z < -Half.Z - 180.0);
		}
		TestTrue(FString::Printf(TEXT("%s: the deck is under the feet"), What), bFloor);
	};
	Clear(TEXT("up from the chair"), Bridge->GetChairStandSpot());
	Clear(TEXT("at the port lift"), Bridge->GetLiftSpot(0));
	Clear(TEXT("at the starboard lift"), Bridge->GetLiftSpot(1));
	World->DestroyWorld(false); World->RemoveFromRoot();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkInteriorHullTest, "Slonk.Interior.Hull", SLONK_TEST_FLAGS)
bool FSlonkInteriorHullTest::RunTest(const FString& Parameters)
{
	// The rooms, the lamps and the windows are placed on a hull of one size: the mesh's points give it, in a packaged game too.
	const UStaticMesh* Hull = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Enterprise/1701-a.1701-a"));
	if (!TestNotNull(TEXT("the hull"), Hull)) { return false; }
	const FBox Points = AStarshipPawn::MeshPointsBox(*Hull);
	if (!TestTrue(TEXT("its points can be read"), Points.IsValid != 0)) { return false; }
	TestNearlyEqual(TEXT("its length, cm"), Points.GetSize().X, 30517.7, 1.0);
	TestTrue(FString::Printf(TEXT("its middle is its origin (%s)"), *Points.GetCenter().ToCompactString()), Points.GetCenter().GetAbsMax() < 2.0);
	TestTrue(TEXT("its points are kept in a packaged game"), Hull->bAllowCPUAccess != 0);
	TestNearlyEqual(TEXT("the box saved with it is the points' own, cm"), Hull->GetBounds().BoxExtent.X, Points.GetExtent().X, 1.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkInteriorPlanTest, "Slonk.Interior.Plan", SLONK_TEST_FLAGS)
bool FSlonkInteriorPlanTest::RunTest(const FString& Parameters)
{
	// The ship's plan at her real size: decks A to U, corridors and rooms inside the hull, stops to ride between.
	FShipPlan P;
	TArray<FPlanReserved> Reserved;
	{
		// The signature rooms as Build() places them (sickbay, the transporter room and deck G's corridor matter
		// most: the plan must keep clear of them and join the corridor's open end).
		auto R = [&](const TCHAR* N, FVector C, FVector H) { FPlanReserved K; K.Name = N; K.Box = FBox(C - H, C + H); Reserved.Add(K); };
		R(TEXT("Sickbay"), FVector(6600, 0, 1600), FVector(600, 450, 150));
		R(TEXT("Transporter room"), FVector(7200, -1500, 1600), FVector(400, 350, 150));
		R(TEXT("Deck G corridor"), FVector(5880, -470, 1580), FVector(120, 680, 130));
		R(TEXT("Deck G corridor"), FVector(6850, -1030, 1580), FVector(850, 120, 130));
		R(TEXT("Rec deck"), FVector(4710, -200, 1750), FVector(900, 700, 300));
		R(TEXT("Officers' mess"), FVector(8050, 0, 2710), FVector(550, 350, 140));
		R(TEXT("Officers' quarters"), FVector(9800, -500, 2430), FVector(450, 350, 140));
		R(TEXT("Crew quarters"), FVector(11010, 0, 1860), FVector(340, 800, 130));
		R(TEXT("Airlock"), FVector(7625, -500, 3000), FVector(300, 250, 150));
		R(TEXT("Main engineering"), FVector(-900, 0, -1081), FVector(800, 500, 225));
		R(TEXT("Cargo bays"), FVector(-2500, 0, -2236), FVector(1000, 600, 350));
		R(TEXT("Shuttle bay"), FVector(-5030, 0, -1676), FVector(1660, 800, 270));
		R(TEXT("Torpedo bay"), FVector(2269, 0, -323), FVector(800, 350, 225));
	}
	SlonkPlan::Build(P, 1.0, Reserved);
	TestEqual(TEXT("decks A to J, the dorsal's five, N to U"), P.Decks.Num(), 23);
	for (TCHAR L = 'A'; L <= 'U'; ++L)
	{
		const bool bAny = P.DeckIndex(L, EDeckSection::Saucer) != INDEX_NONE || P.DeckIndex(L, EDeckSection::Dorsal) != INDEX_NONE || P.DeckIndex(L, EDeckSection::Secondary) != INDEX_NONE;
		TestTrue(*FString::Printf(TEXT("deck %c exists"), L), bAny);
	}
	TestEqual(TEXT("g is the saucer's"), P.DeckFromWord(TEXT("deck g")), P.DeckIndex('G', EDeckSection::Saucer));
	TestEqual(TEXT("l is the dorsal's"), P.DeckFromWord(TEXT("l")), P.DeckIndex('L', EDeckSection::Dorsal));
	TestEqual(TEXT("dorsal i"), P.DeckFromWord(TEXT("dorsal i")), P.DeckIndex('I', EDeckSection::Dorsal));
	TestEqual(TEXT("i is the saucer's first"), P.DeckFromWord(TEXT("i")), P.DeckIndex('I', EDeckSection::Saucer));
	TestEqual(TEXT("no deck z"), P.DeckFromWord(TEXT("z")), (int32)INDEX_NONE);
	// Decks stack: each section's floors fall letter by letter, 2.5 m rooms fitting between.
	for (int32 i = 1; i < P.Decks.Num(); ++i)
	{
		if (P.Decks[i].Section != P.Decks[i - 1].Section) { continue; }
		TestTrue(TEXT("floors fall with the letters"), P.Decks[i].Floor + 250.0 <= P.Decks[i - 1].Floor + 1.0);
	}
	TestTrue(TEXT("a real ship's worth of corridor"), P.Stretches.Num() >= 50);
	TestTrue(TEXT("hundreds of rooms"), P.Rooms.Num() >= 400);
	// Every stop stands inside its deck's hull and is named; the shafts the plan promises exist.
	TSet<FString> Shafts;
	for (const FPlanStop& S : P.Stops)
	{
		Shafts.Add(S.Shaft);
		TestTrue(TEXT("a stop has a deck"), P.Decks.IsValidIndex(S.Deck));
		TestTrue(TEXT("a stop is named"), !S.Name.IsEmpty());
		TestTrue(TEXT("a stop stands on its deck's floor"), FMath::IsNearlyEqual(S.Car.Z, P.Decks[S.Deck].Floor, 1.0));
	}
	for (const TCHAR* Sh : { TEXT("Main"), TEXT("Aft"), TEXT("Dorsal"), TEXT("Rim 1"), TEXT("Rim 4") }) { TestTrue(*FString::Printf(TEXT("shaft %s"), Sh), Shafts.Contains(Sh)); }
	// The dorsal shaft runs from the saucer's plate decks through the neck to the bottom of the secondary hull.
	int32 DorsalStops = 0; double DorsalLo = 1e9, DorsalHi = -1e9;
	for (const FPlanStop& S : P.Stops) { if (S.Shaft == TEXT("Dorsal")) { ++DorsalStops; DorsalLo = FMath::Min(DorsalLo, S.Car.Z); DorsalHi = FMath::Max(DorsalHi, S.Car.Z); } }
	TestTrue(TEXT("the dorsal shaft serves many decks"), DorsalStops >= 12);
	TestTrue(TEXT("from the plate decks"), DorsalHi > 1700.0);
	TestTrue(TEXT("to deck U"), DorsalLo < -3200.0);
	// Every saucer passage and room lies between the skin's underside and top at its floor (deck G's and H's
	// rings once hung a metre and more below the plate).
	{
		int32 BaysOut = 0, RoomsOut = 0;
		const FVector Centre(P.SaucerX, 0, 0);
		auto Inside = [&](const FVector& Pt, double Floor)
		{
			double Under, Top; SlonkPlan::SaucerSkin(FVector::Dist2D(Pt, Centre), P.Scale, Under, Top);
			return Floor >= Under && Floor + SlonkPlan::CorrH <= Top;
		};
		for (const FPlanStretch& S : P.Stretches)
		{
			const FDeckSpec& D = P.Decks[S.Deck];
			if (D.Section != EDeckSection::Saucer || D.Radius <= 0.0) { continue; }   // B is boxed in the bridge module above the skin
			for (const FPlanBay& B : S.Bays)
			{
				const FVector R = B.SideDir(0) * SlonkPlan::CorrW;
				for (const FVector& C : { B.P0 + R, B.P0 - R, B.P1 + R, B.P1 - R })
				{
					if (Inside(C, D.Floor)) { continue; }
					double Under, Top; SlonkPlan::SaucerSkin(FVector::Dist2D(C, Centre), P.Scale, Under, Top);
					if (++BaysOut <= 6) { AddInfo(FString::Printf(TEXT("bay out of the skin: deck %s %s at r %.0f (floor %.0f, skin %.0f..%.0f)"), *D.Label(), *S.Name, FVector::Dist2D(C, Centre), D.Floor, Under, Top)); }
				}
			}
		}
		for (const FPlanRoom& R : P.Rooms)
		{
			const FDeckSpec& D = P.Decks[R.Deck];
			if (D.Section != EDeckSection::Saucer || D.Radius <= 0.0) { continue; }
			for (const FVector& C : R.Corners)
			{
				if (Inside(C, D.Floor)) { continue; }
				double Under, Top; SlonkPlan::SaucerSkin(FVector::Dist2D(C, Centre), P.Scale, Under, Top);
				if (++RoomsOut <= 6) { AddInfo(FString::Printf(TEXT("room out of the skin: deck %s %s at r %.0f (floor %.0f, skin %.0f..%.0f)"), *D.Label(), *R.Name, FVector::Dist2D(C, Centre), D.Floor, Under, Top)); }
			}
		}
		TestEqual(TEXT("every saucer bay corner within the skin"), BaysOut, 0);
		TestEqual(TEXT("every saucer room corner within the skin"), RoomsOut, 0);
		UE_LOG(LogTemp, Display, TEXT("Plan: %d stretches, %d rooms, %d stops"), P.Stretches.Num(), P.Rooms.Num(), P.Stops.Num());
	}
	// Rooms keep inside the hull and clear of the signature rooms and of each other.
	int32 Overlaps = 0, Outside = 0, Reserve = 0;
	for (int32 i = 0; i < P.Rooms.Num(); ++i)
	{
		const FPlanRoom& R = P.Rooms[i];
		const FDeckSpec& D = P.Decks[R.Deck];
		for (int32 c = 0; c < 4; ++c)
		{
			if (D.Radius > 0.0) { if (FVector::Dist2D(R.Corners[c], FVector(P.SaucerX, 0, 0)) > D.Radius + 1.0) { ++Outside; } }
			else if (R.Corners[c].X < D.XMin - 1.0 || R.Corners[c].X > D.XMax + 1.0 || FMath::Abs(R.Corners[c].Y) > D.HalfBeam + 1.0) { ++Outside; }
		}
		for (const FPlanReserved& K : Reserved) { if (K.Box.Intersect(R.Bounds.ExpandBy(-5.0))) { ++Reserve; } }
		for (int32 j = i + 1; j < P.Rooms.Num(); ++j)
		{
			if (P.Rooms[j].Deck != R.Deck || !R.Bounds.Intersect(P.Rooms[j].Bounds)) { continue; }
			// Wedge rooms share party walls: their oriented boxes may touch, not overlap by more than the wall.
			if (BoxesOverlap(R, P.Rooms[j], 20.0)) { ++Overlaps; if (Overlaps <= 5) { AddInfo(FString::Printf(TEXT("overlap: %s / %s"), *R.Name, *P.Rooms[j].Name)); } }
		}
	}
	TestEqual(TEXT("no room pokes out of the hull"), Outside, 0);
	TestEqual(TEXT("no room in a set's box"), Reserve, 0);
	TestEqual(TEXT("no two rooms share floor"), Overlaps, 0);
	// The passages too: no bay runs through a set's box at any height the set reaches (engineering, the hangar
	// and the cargo bay stand two decks tall), none crosses another passage's bays (junctions abut at the wall
	// plane, they do not overlap), and none cuts through a room off another passage.
	int32 BayReserve = 0, BayCross = 0, BayRoom = 0;
	for (int32 s = 0; s < P.Stretches.Num(); ++s)
	{
		const FPlanStretch& S = P.Stretches[s];
		const double Floor = P.Decks[S.Deck].Floor;
		for (const FPlanBay& B : S.Bays)
		{
			const FObb Bo = BayObb(B);
			for (const FPlanReserved& K : Reserved)
			{
				if (CrossesHeight(K.Box, Floor) && ObbOverlap(Bo, BoxObb(K.Box), 5.0)) { ++BayReserve; if (BayReserve <= 8) { AddInfo(FString::Printf(TEXT("passage in a set: deck %s %s through %s at (%.0f, %.0f)"), *P.Decks[S.Deck].Label(), *S.Name, *K.Name, B.Mid().X, B.Mid().Y)); } }
			}
			for (int32 t = s + 1; t < P.Stretches.Num(); ++t)
			{
				const FPlanStretch& T = P.Stretches[t];
				if (T.Deck != S.Deck || !S.Bounds.Intersect(T.Bounds)) { continue; }
				for (const FPlanBay& C : T.Bays)
				{
					if (ObbOverlap(Bo, BayObb(C), 20.0)) { ++BayCross; if (BayCross <= 8) { AddInfo(FString::Printf(TEXT("passages cross: deck %s %s / %s at (%.0f, %.0f)"), *P.Decks[S.Deck].Label(), *S.Name, *T.Name, B.Mid().X, B.Mid().Y)); } }
				}
			}
			for (const FPlanRoom& R : P.Rooms)
			{
				if (R.Deck != S.Deck || R.Stretch == s || !S.Bounds.Intersect(R.Bounds)) { continue; }
				if (ObbOverlap(Bo, RoomObb(R), 20.0)) { ++BayRoom; if (BayRoom <= 8) { AddInfo(FString::Printf(TEXT("passage through a room: deck %s %s / %s at (%.0f, %.0f)"), *P.Decks[S.Deck].Label(), *S.Name, *R.Name, B.Mid().X, B.Mid().Y)); } }
			}
		}
	}
	TestEqual(TEXT("no passage runs through a set"), BayReserve, 0);
	TestEqual(TEXT("no two passages cross"), BayCross, 0);
	TestEqual(TEXT("no passage runs through a room"), BayRoom, 0);
	// The car behind every corridor door stands clear of the rooms beside it (a party wall through the car).
	int32 RoomInCar = 0;
	for (const FPlanStop& St : P.Stops)
	{
		if (!St.bWalkIn) { continue; }
		const FObb Car = { FVector2D(St.Car.X, St.Car.Y), 133.0, 133.0, FMath::Atan2(St.Facing.Y, St.Facing.X) };
		for (const FPlanRoom& R : P.Rooms)
		{
			if (R.Deck != St.Deck) { continue; }
			if (ObbOverlap(Car, RoomObb(R), 0.0)) { ++RoomInCar; if (RoomInCar <= 8) { AddInfo(FString::Printf(TEXT("room through a car: %s / %s at (%.0f, %.0f)"), *St.Name, *R.Name, St.Car.X, St.Car.Y)); } }
		}
	}
	TestEqual(TEXT("no room wall through a car"), RoomInCar, 0);
	// The bypasses on N, O, R and S: every junction is on a bay whose side stands open, and the run links up.
	int32 Bypasses = 0;
	for (const FPlanStretch& S : P.Stretches)
	{
		if (S.Name != TEXT("bypass")) { continue; }
		++Bypasses;
		TestTrue(TEXT("a bypass opens at its first bay"), S.Bays.Num() > 2 && S.Bays[0].Side[0] == EPlanWall::Open);
		TestTrue(TEXT("a bypass opens at its last bay"), S.Bays.Num() > 2 && S.Bays.Last().Side[0] == EPlanWall::Open);
		TestEqual(TEXT("a bypass joins both cross passages"), S.Links.Num(), 2);
	}
	TestEqual(TEXT("four bypasses"), Bypasses, 4);
	// Deck F holds the enlisted quarters by the hundred; deck G the labs and the brig; H the hull locks.
	int32 Enlisted = 0, Labs = 0, Brig = 0, Locks = 0;
	for (const FPlanRoom& R : P.Rooms)
	{
		if (R.Name.StartsWith(TEXT("Enlisted quarters"))) { ++Enlisted; }
		if (R.Kind == EShipRoom::Lab && P.Decks[R.Deck].Letter == 'G') { ++Labs; }
		if (R.Kind == EShipRoom::Brig) { ++Brig; }
		if (R.Kind == EShipRoom::Hatch && P.Decks[R.Deck].Letter == 'H') { ++Locks; }
	}
	TestTrue(TEXT("enlisted quarters"), Enlisted >= 120);
	TestTrue(TEXT("labs on G"), Labs >= 2);
	TestTrue(TEXT("a brig cell on G"), Brig >= 1);
	int32 Phasers = 0;
	for (const FPlanRoom& R : P.Rooms) { if (P.Decks[R.Deck].Section == EDeckSection::Saucer && P.Decks[R.Deck].Letter == 'H' && R.Name.StartsWith(TEXT("Phaser control"))) { ++Phasers; } }
	// The plans' hull locks sit at the rim, which deck H does not reach at this hull's thickness.
	TestTrue(TEXT("phaser control (or hull locks) on H"), Phasers >= 1 || Locks >= 4);
	// The ride: longer between far stops, never instant.
	const FPlanStop* A = nullptr; const FPlanStop* B = nullptr; const FPlanStop* C = nullptr;
	for (const FPlanStop& S : P.Stops) { if (S.Shaft == TEXT("Dorsal")) { if (P.Decks[S.Deck].Letter == 'U') { A = &S; } if (P.Decks[S.Deck].Letter == 'T') { B = &S; } if (P.Decks[S.Deck].Letter == 'F') { C = &S; } } }
	if (A && B && C)
	{
		const double Short = FShipPlan::TravelSeconds(*A, *B), Long = FShipPlan::TravelSeconds(*A, *C);
		TestTrue(TEXT("a deck takes a few seconds"), Short > 2.5 && Short < 6.0);
		TestTrue(TEXT("the length of the ship takes longer"), Long > Short + 4.0);
	}
	else { AddError(TEXT("dorsal stops on U, T and F")); }
	// Every passage links to another (no stretch stands alone) except the deck's trunks with a single run.
	int32 Alone = 0;
	for (const FPlanStretch& S : P.Stretches) { if (S.Links.Num() == 0) { ++Alone; } }
	TestTrue(TEXT("few lone passages (the neck's and the trunks')"), Alone <= 14);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkCrewPlacesTest, "Slonk.Crew.Places", SLONK_TEST_FLAGS)
bool FSlonkCrewPlacesTest::RunTest(const FString& Parameters)
{
	// Over a ship's day everyone off watch eats in the officers' mess or on the rec deck, sleeps in quarters and
	// takes their ease on the rec deck or in quarters; every place the routine names is a room of the interior.
	FSystems S;
	FCrewShipState Clock;
	TSet<FString> Places;
	int32 Meals = 0, OfficersMeals = 0, Rec = 0, Sleep = 0;
	for (int32 Hour = 0; Hour < 24; ++Hour)
	{
		S.Roster->DevAdvanceHours(1, Clock);
		for (const FCrewMember& M : S.Roster->GetRoster())
		{
			switch (M.Activity)
			{
			case ECrewActivity::Mess:
				TestTrue(TEXT("eats in a mess"), M.Where == TEXT("Officers' mess") || M.Where == TEXT("Rec deck"));
				++Meals; if (M.Where == TEXT("Officers' mess")) { ++OfficersMeals; }
				Places.Add(M.Where); break;
			case ECrewActivity::Sleeping:
				TestTrue(TEXT("sleeps in quarters"), M.Where.Contains(TEXT("quarters"))); ++Sleep; Places.Add(M.Where); break;
			case ECrewActivity::Recreation:
				if (M.Where == TEXT("Rec deck")) { ++Rec; } else { TestTrue(TEXT("or keeps to quarters"), M.Where.Contains(TEXT("quarters"))); }
				Places.Add(M.Where); break;
			default: break;
			}
		}
	}
	TestTrue(TEXT("meals taken"), Meals > 0);
	TestTrue(TEXT("officers in their mess"), OfficersMeals > 0 && OfficersMeals < Meals);
	TestTrue(TEXT("the rec deck used"), Rec > 0);
	TestTrue(TEXT("sleep in quarters"), Sleep > 0);
	for (const FString& P : Places)
	{
		bool bRoom = false;
		for (int32 i = 0; i < SlonkSignatureRooms; ++i) { if (UShipInteriorComponent::RoomName((EShipRoom)i) == P) { bRoom = true; } }
		TestTrue(*FString::Printf(TEXT("%s is a room of the interior"), *P), bRoom);
	}
	return true;
}

#endif
