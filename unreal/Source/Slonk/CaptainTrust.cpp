// A private recommendation becomes evidence only through a later, relevant action.
#include "CrewRoster.h"

FString FCaptainBond::Request() const
{
	const FString Name = UShipSystemsComponent::SystemName(Load).ToLower();
	switch (Pending)
	{
	case ECrewAdvice::Transfer: return TEXT("Transfer power to ") + Name + TEXT(" before another burst.");
	case ECrewAdvice::Heat: return TEXT("Stop the next ") + Name + TEXT(" burst by 60% heat.");
	case ECrewAdvice::CheckFeeds: return TEXT("Ask for an engineering casualty report before boosting ") + Name + TEXT(".");
	case ECrewAdvice::CheckCoolant: return TEXT("Check coolant before boosting ") + Name + TEXT(" again.");
	case ECrewAdvice::CheckPower: return TEXT("Ask for a power report before boosting ") + Name + TEXT(" again.");
	case ECrewAdvice::Repair: return TEXT("Dispatch a team to repair ") + Name + TEXT(".");
	default: return {};
	}
}

FString FCaptainBond::Outlook() const
{
	if (Pattern >= .45f) { return TEXT("When I bring a concern to the captain, I know it'll get a hearing."); }
	if (Pattern <= -.45f) { return TEXT("I've raised this before. Next time I'll ask for a clear decision before we start."); }
	if (Followed && PassedOver) { return TEXT("Sometimes the captain takes my advice. I'm still learning when to press the point."); }
	if (Followed) { return TEXT("The captain put my advice into practice. I'll speak up again."); }
	if (PassedOver) { return TEXT("We went ahead anyway. I'd like to know why."); }
	return Pending == ECrewAdvice::None ? TEXT("No advice reviewed yet.") : TEXT("The captain heard me. We'll see what happens next.");
}

void UCrewRosterSubsystem::AssessAdvice(FCrewMember& M, bool bFollowed, const FString& Reason)
{
	auto& Bond = M.Captain;
	const float Before = M.Trust;
	const double Now = GetCaptainHours();
	const float Discipline = M.Facet(ECrewFacet::Discipline) * .01f;
	const bool Held = Now - (bFollowed ? Bond.LastCredit : Bond.LastBlame) < .25;
	// Count every resolution, but repeated checks cannot buy more trust or mission influence. Advice that is
	// passed over again costs no more trust either, though it is remembered at the next checkpoint.
	if (bFollowed) { ++Bond.Followed; }
	else { ++Bond.PassedOver; }
	if (!Held || !bFollowed) { Bond.PeriodEvidence += bFollowed ? 1 : -1; }
	if (!Held)
	{
		const float Delta = bFollowed ? .012f + .008f * Discipline : -.016f - .012f * Discipline;
		M.Trust = FMath::Clamp(Before + Delta, -1.f, 1.f);
		(bFollowed ? Bond.LastCredit : Bond.LastBlame) = Now;
	}
	const FString System = UShipSystemsComponent::SystemName(Bond.Load);
	Bond.LastResult = FString::Printf(TEXT("%s   /   %s   /   Trust %+.1f. %s"), *System,
		bFollowed ? (Held ? TEXT("Followed (recent credit held)") : TEXT("Followed")) : Held ? TEXT("Passed over again") : TEXT("Passed over"),
		100.f * (M.Trust - Before), *Reason);
	Bond.Pending = ECrewAdvice::None;
	Record(M, ECrewEventKind::Moment, Bond.LastResult);
	RequestSave();
}

void UCrewRosterSubsystem::NoteAdviceAction(ECrewAdvice Action, EShipSystem System)
{
	if (Action == ECrewAdvice::None || Action == ECrewAdvice::Heat) { return; }
	const bool Targeted = Action == ECrewAdvice::Transfer || Action == ECrewAdvice::Repair;
	for (auto& M : Roster)
	{
		const auto& Bond = M.Captain;
		if (Bond.Pending != Action || !M.IsFit()) { continue; }
		// For a report, System is the already running burst, too late to count as a preflight check.
		if (Targeted ? System != Bond.Load : System == Bond.Load) { continue; }
		const TCHAR* Reason = TEXT("The captain asked for the power report.");
		switch (Action)
		{
		case ECrewAdvice::Transfer: Reason = TEXT("The transfer delivered extra power."); break;
		case ECrewAdvice::Repair: Reason = TEXT("A repair team was assigned to the line."); break;
		case ECrewAdvice::CheckFeeds: Reason = TEXT("The captain checked both feeds."); break;
		case ECrewAdvice::CheckCoolant: Reason = TEXT("The captain checked the coolant supply."); break;
		default: break;
		}
		AssessAdvice(M, true, Reason);
	}
}

void UCrewRosterSubsystem::NoteMended(EShipSystem System)
{
	for (auto& M : Roster)
	{
		auto& Bond = M.Captain;
		if (Bond.Pending != ECrewAdvice::Repair || Bond.Load != System) { continue; }
		Bond.LastResult = UShipSystemsComponent::SystemName(System) + TEXT("   /   Repaired. No judgment on who sent the team.");
		Bond.Pending = ECrewAdvice::None;
		Dirty();
		RequestSave();
	}
}

void UCrewRosterSubsystem::ReviewBurst(FCrewMember& M, const FCommandDecision& D)
{
	auto& Bond = M.Captain;
	if (Bond.Pending == ECrewAdvice::None || Bond.Load != D.Load || Bond.Pending == ECrewAdvice::Repair) { return; }
	if (Bond.Pending == ECrewAdvice::Transfer && D.bFed)
	{
		AssessAdvice(M, true, TEXT("A transfer was in place before the burst."));
		return;
	}
	const bool Limit = Bond.Pending == ECrewAdvice::Heat;
	const bool Stopped = D.Result == EShipOrderResult::Secured || D.Result == EShipOrderResult::Flushed;
	if (Limit && D.Heat <= .6f)
	{
		// An early trip says nothing about when the captain would have stopped.
		if (Stopped) { AssessAdvice(M, true, TEXT("The captain ended the burst by the heat warning.")); }
		return;
	}
	if (D.bUnderFire || D.bRescue)
	{
		Bond.LastResult = UShipSystemsComponent::SystemName(D.Load) + TEXT("   /   Emergency override. No change for setting advice aside.");
		Bond.Pending = ECrewAdvice::None;
		RequestSave();
		Record(M, ECrewEventKind::Moment, Bond.LastResult);
		return;
	}
	AssessAdvice(M, false, Limit ? TEXT("The burst ran past the heat warning.") :
		Bond.Pending == ECrewAdvice::Transfer ? TEXT("Another burst came before a transfer.") :
		TEXT("Another burst came before the requested check."));
}

void UCrewRosterSubsystem::RecordMissionTrust(const FString& Title, const FString& Outcome)
{
	for (auto& M : Roster)
	{
		auto& Bond = M.Captain;
		if (!M.IsAboard() || M.Rank == ECrewRank::Captain ||
			(!M.bHead && !M.bSecond && Bond.Pending == ECrewAdvice::None && !Bond.Checkpoints && Bond.LastResult.IsEmpty())) { continue; }
		// Only evidence changes the outlook. A coincident mission result earns no extra reward.
		const float Signal = FMath::Clamp(float(Bond.PeriodEvidence), -1.f, 1.f);
		Bond.Pattern = .7f * Bond.Pattern + .3f * Signal;
		Bond.PeriodEvidence = 0;
		// Subtract displayed tenths so the history balances without rounding the actual trust.
		const int32 Tenths = FMath::RoundToInt(1000.f * M.Trust);
		const int32 Change = Tenths - FMath::RoundToInt(1000.f * Bond.LastTrust);
		const FString Delta = Bond.Checkpoints ? FString::Printf(TEXT(" (%+.1f)"), Change / 10.f) : FString();
		const FString Entry = FString::Printf(TEXT("%s   /   %s   /   Trust %+.1f%s"), *Title, *Outcome, Tenths / 10.f, *Delta);
		Bond.LastTrust = M.Trust;
		++Bond.Checkpoints;
		Bond.Milestones.Insert(Entry, 0);
		if (Bond.Milestones.Num() > 4) { Bond.Milestones.Pop(); }
		if (Bond.Pending != ECrewAdvice::None && Bond.Checkpoints - Bond.PendingAt >= 2)
		{
			Bond.LastResult = TEXT("Advice expired without a judgment. ") + Bond.Request();
			Bond.Pending = ECrewAdvice::None;
		}
	}
	Dirty();
	RequestSave();
}
