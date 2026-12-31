// Slonk - calling Starfleet for help: who comes, who does not and why, and what she will not do for us when she is here.
#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../FleetAid.h"
#include "../Fleet.h"

#ifndef SLONK_TEST_FLAGS
#define SLONK_TEST_FLAGS (EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
#endif

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkAidAnswers, "Slonk.Aid.Answers", SLONK_TEST_FLAGS)
bool FSlonkAidAnswers::RunTest(const FString&)
{
	using namespace SlonkAid;
	auto With = [](TFunctionRef<void(FAsked&)> Set) { FAsked A; Set(A); return Ask(A); };
	TestTrue(TEXT("Idle at her station, she keeps us company"), With([](FAsked&) {}).Answer == EAnswer::Coming);
	TestTrue(TEXT("At another star she cannot"), With([](FAsked& A) { A.bHere = false; A.bNeed = true; }).Answer == EAnswer::Far);
	TestTrue(TEXT("For company she does not leave her work"), With([](FAsked& A) { A.Task = EFleetTask::OnStation; }).Answer == EAnswer::Busy);
	TestTrue(TEXT("For a ship under fire she does"), With([](FAsked& A) { A.Task = EFleetTask::OnStation; A.bNeed = true; }).Answer == EAnswer::Coming);
	TestTrue(TEXT("but not from the sick"), With([](FAsked& A) { A.Task = EFleetTask::OnStation; A.Work = EMissionKind::Medical; A.bNeed = true; }).Answer == EAnswer::Busy);
	TestTrue(TEXT("unless she is a good friend"), With([](FAsked& A) { A.Task = EFleetTask::OnStation; A.Work = EMissionKind::Medical; A.bNeed = true; A.Relation = 0.6f; }).Answer == EAnswer::Coming);
	TestTrue(TEXT("Nor from trouble of her own, for anybody"), With([](FAsked& A) { A.Task = EFleetTask::OnStation; A.Trouble = EFleetTrouble::Hostiles; A.bNeed = true; A.Relation = 1.f; }).Answer == EAnswer::Busy);
	TestTrue(TEXT("A wreck is no help"), With([](FAsked& A) { A.Condition = 0.2f; A.bNeed = true; }).Answer == EAnswer::Hurt);
	TestTrue(TEXT("nor one with nothing to fire"), With([](FAsked& A) { A.bArmed = false; A.bNeed = true; }).Answer == EAnswer::Hurt);
	TestTrue(TEXT("nor one that would have to break off at the first hit"), With([](FAsked& A) { A.Condition = 0.4f; A.bNeed = true; }).Answer == EAnswer::Hurt);
	TestTrue(TEXT("Nor does anybody come to us against a friend"), With([](FAsked& A) { A.bWrong = true; A.bNeed = true; A.Relation = 1.f; }).Answer == EAnswer::Wrong);
	TestTrue(TEXT("One we have wronged has no time for us"), With([](FAsked& A) { A.Relation = -0.5f; }).Answer == EAnswer::Unwilling);
	const FAidReply Cold = With([](FAsked& A) { A.Relation = -1.f; A.bNeed = true; }), Warm = With([](FAsked& A) { A.Relation = 1.f; A.bNeed = true; });
	TestTrue(TEXT("but comes to a ship under fire, all the same"), Cold.Answer == EAnswer::Coming);
	TestTrue(TEXT("and takes longer over it than a friend"), Cold.ReadySeconds > Warm.ReadySeconds * 1.5f);
	for (int32 a = 0; a < (int32)EAnswer::Count; ++a)
	{
		for (int32 Pick = -2; Pick < 5; ++Pick) { TestEqual(*FString::Printf(TEXT("Answer %d has words to it"), a), Say((EAnswer)a, Pick % 2 == 0, Pick).IsEmpty(), (EAnswer)a == EAnswer::Far); }
	}
	TestTrue(TEXT("The sooner here the better"), Rank(Warm, 5.0, 1.f) < Rank(Warm, 20.0, 1.f) && Rank(Warm, 5.0, 1.f) < Rank(Cold, 5.0, 1.f));
	TestTrue(TEXT("and the sounder, of two alike"), Rank(Warm, 5.0, 1.f) < Rank(Warm, 5.0, 0.4f));
	TestTrue(TEXT("One that does not come is behind all that do"), Rank(With([](FAsked& A) { A.bHere = false; }), 0.0, 1.f) > Rank(Cold, 1.0e6, 0.3f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkAidWill, "Slonk.Aid.Will", SLONK_TEST_FLAGS)
bool FSlonkAidWill::RunTest(const FString&)
{
	using namespace SlonkAid;
	FMark Raider; Raider.bHostile = true;
	TestTrue(TEXT("Whoever is at us"), WillFire(Raider, -1.f) == EWill::Will);
	FMark Trader; TestTrue(TEXT("Not one that has done nothing"), WillFire(Trader, 1.f) == EWill::Harmless);
	FMark Friend; Friend.bFriend = true; TestTrue(TEXT("nor a friend"), WillFire(Friend, 1.f) == EWill::Friend);
	Friend.bHostile = Friend.bWeBegan = true; TestTrue(TEXT("whatever is between her and us"), WillFire(Friend, 1.f) == EWill::Friend);
	FMark Settled = Raider; Settled.bSettled = true; TestTrue(TEXT("nor one that we have made our peace with"), WillFire(Settled, 1.f) == EWill::Settled);
	FMark Struck = Raider; Struck.bBeaten = true; TestTrue(TEXT("nor one that has struck, whatever she did"), WillFire(Struck, 1.f) == EWill::Beaten);
	FMark Wronged = Raider; Wronged.bWeBegan = true;
	TestTrue(TEXT("Nor one that we began it with"), WillFire(Wronged, 0.f) == EWill::Ours);
	TestTrue(TEXT("but for a good friend"), WillFire(Wronged, 0.6f) == EWill::Will);
	for (int32 w = 0; w < (int32)EWill::Count; ++w) { TestFalse(TEXT("She says so"), SayWill((EWill)w, w).IsEmpty()); }
	for (int32 o = 0; o < (int32)EOrder::Count; ++o) { TestTrue(TEXT("Every order has its words"), !OrderText((EOrder)o).IsEmpty() && !OrderMeans((EOrder)o).IsEmpty() && !Doing((EOrder)o).IsEmpty()); }
	return true;
}

#endif
