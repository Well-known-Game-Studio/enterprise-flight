// The same order looks different from the bridge and from the machinery spaces.
#include "CrewRoster.h"
#include "Missions.h"
#include "StarshipPawn.h"
#include "StarshipHUD.h"
#include "Engine/GameInstance.h"

namespace
{
	using ERuling = EShipOrderResult;
	using EDept = ECrewDepartment;

	EDept ResponsibleFor(EShipSystem Load)
	{
		switch (Load)
		{
		case EShipSystem::Warp:
		case EShipSystem::Impulse: return EDept::Helm;
		case EShipSystem::Sensors: return EDept::Science;
		case EShipSystem::LifeSupport: return EDept::Medical;
		default: return EDept::Tactical;
		}
	}

	FString OrderDescription(const FCommandDecision& D)
	{
		const FString Name=UShipSystemsComponent::SystemName(D.Load);
		if (D.Result==ERuling::Bypass) { return Name+TEXT(" on emergency bypass"); }
		const TCHAR* Action=TEXT("secured");
		switch (D.Result)
		{
		case ERuling::Flushed: Action=TEXT("coolant flushed"); break;
		case ERuling::ThermalStop: Action=TEXT("thermal cutoff"); break;
		case ERuling::SupplyLost: Action=TEXT("feed lost"); break;
		case ERuling::Trip: Action=TEXT("breaker tripped"); break;
		default: break;
		}
		const TCHAR* Situation=D.bRescue ? TEXT(" on rescue duty") : D.bUnderFire ? TEXT(" under fire") : TEXT("");
		return FString::Printf(TEXT("%s overdrive%s, %s at %.0f%% heat"),*Name,Situation,Action,100.f*D.Heat);
	}

	struct FJudgment
	{
		float Trust;
		float Stress;
		const TCHAR* Why;
	};

	FJudgment Judge(const FCrewMember& M,const FCommandDecision& D)
	{
		const float Courage=M.Facet(ECrewFacet::Courage)*.01f;
		const float Duty=M.Facet(ECrewFacet::Discipline)*.01f;
		const float Empathy=M.Facet(ECrewFacet::Empathy)*.01f;
		const float Nerve=M.Facet(ECrewFacet::Resolve)*.01f;
		const float Practice=FMath::Clamp(.004f*M.Skill(UCrewRosterSubsystem::SkillOf(M.Department))+
			.06f*M.Service.Engagements+.02f*M.Service.Missions+(M.HasTrait(TEXT("Veteran")) ? .25f : 0.f),0.f,1.f);
		const float Daring=Courage+.25f*M.Facet(ECrewFacet::Ambition)*.01f+(M.HasTrait(TEXT("ThrillSeeker")) ? .35f : 0.f);
		const bool Engineer=M.Department==EDept::Engineering;
		const bool Demand=D.bUnderFire || D.bRescue;
		// Remembered outcomes fade with the same memories that affect mood.
		float Recall=0.f;
		for (const auto& Memory : M.Memories)
		{
			if (Memory.Command==TEXT("Overdrive")) { Recall+=Memory.Weight; }
		}
		Recall=FMath::Clamp(Recall,-.2f,.2f);
		const float Strain=FMath::Clamp(1.35f-.4f*Nerve-.35f*Practice-.25f*Courage+.45f*M.Stress-.2f*M.Trust-Recall,.35f,2.f);
		if (D.Result==ERuling::Bypass)
		{
			return { .012f+.022f*Duty+(Engineer ? .014f : 0.f), -.024f-.03f*M.Stress,
				Engineer ? TEXT("The bypass bought us time to work on the damaged lines.") :
				M.Stress>.5f ? TEXT("Getting power back gave me room to breathe.") :
				TEXT("We could hold the watch while the repair team got there.") };
		}
		if (D.Result==ERuling::Trip)
		{
			const bool Warned=D.Heat>=.6f && D.Seconds>0.f;
			return { -.042f-.042f*Duty-(Warned ? .04f : 0.f)+(Demand ? .025f : 0.f)+.09f*Recall,
				.12f*Strain, Recall<-.05f ? TEXT("Losing that feed brought back the last scare.") :
				Warned ? TEXT("The grid was hot when we lost the feed.") :
				Demand ? TEXT("I understood the risk. Losing a feed still shook me.") :
				TEXT("We damaged the grid for a burst we could have done without.") };
		}
		if (D.Result==ERuling::SupplyLost)
		{
			return { Demand ? 0.f : -.02f*Duty,.055f*Strain,TEXT("The supply failed while we were pushing the system.") };
		}
		const bool Automatic=D.Result==ERuling::ThermalStop;
		const float Excess=FMath::Clamp((D.Heat-.6f)/.4f,0.f,1.f);
		const float Risk=.25f+.75f*D.Heat;
		// Experience steadies a watch but also makes a veteran wary of sustained overload.
		float Opinion=.055f*(Daring-Duty)-.012f-.022f*M.Stress+.016f*M.Trust+.14f*Recall;
		// Previous missions inform a close call but cannot erase a major casualty.
		Opinion += .012f * M.Captain.Pattern;
		if (D.bRescue) { Opinion+=.045f+.045f*Empathy; }
		else if (D.bUnderFire) { Opinion+=.025f+.025f*Practice; }
		if (Engineer) { Opinion-=.014f*Risk; }
		if (D.Result==ERuling::Flushed && D.Heat>=.6f) { Opinion+=.018f*Duty; }
		Opinion-=Excess*(.024f+.032f*Practice+.026f*Duty)+(Automatic ? .02f : 0.f);
		const TCHAR* Why;
		if (Opinion<-.006f)
		{
			Why=Recall<-.04f ? TEXT("After the last scare, I wanted us to cut power sooner.") :
				Automatic ? TEXT("We left it to the thermal cutoff. I wanted an order to stop.") :
				M.Stress>.6f ? TEXT("I was still on edge when the order came through.") :
				Engineer ? TEXT("From engineering, the extra load looked too costly.") :
				Practice>.6f ? TEXT("I've seen what that load can do to a ship.") :
				TEXT("I would have kept the safety limits in place.");
		}
		else if (Opinion>.006f)
		{
			Why=D.bRescue ? TEXT("People needed us. I was glad we took the risk.") :
				D.bUnderFire ? TEXT("Under fire, those extra seconds of power mattered.") :
				D.Result==ERuling::Flushed ? TEXT("The captain cooled the grid before we lost a feed.") :
				M.Trust>.5f ? TEXT("I trusted the captain to call it off in time.") :
				TEXT("I liked the captain's nerve. The burst was worth it.");
		}
		else { Why=TEXT("I can see why we did it. I still have my doubts."); }
		return { Opinion, (.012f+.055f*D.Heat+(Automatic ? .04f : 0.f))*Strain, Why };
	}

	// What a witness is prepared to say on the open circuit is distinct from
	// a private recommendation. Both describe the same completed order.
	void DescribeDecision(FCrewReaction& View, const FCrewMember& M, const FCommandDecision& D, float Opinion)
	{
		const FString System = UShipSystemsComponent::SystemName(D.Load);
		View.Subject = D.Load;
		View.Advice = ECrewAdvice::Heat;
		View.bEngineering = M.Department == EDept::Engineering;
		View.Exchange.Reset();
		View.FollowUp.Reset();
		if (D.Result == ERuling::Bypass)
		{
			View.Advice = ECrewAdvice::Repair;
			View.WatchLine = System + TEXT(" picked up power on the bypass. That bought us time.");
			View.Recommendation = TEXT("Send a repair team to the damaged line while the bypass holds. A jumper only carries half the load.");
		}
		else if (D.Result == ERuling::Trip || D.Result == ERuling::SupplyLost)
		{
			View.Advice = ECrewAdvice::CheckFeeds;
			View.WatchLine = System + (D.Result == ERuling::Trip ? TEXT(" tripped. We need to check the other feed.") :
				TEXT(" lost power during the burst. I'd check the supply first."));
			View.Recommendation = D.bUnderFire ? TEXT("Before the next engagement, check both feeds. Ask for an engineering casualty report first.") :
				TEXT("Before another burst, ask for an engineering casualty report. I'd want both feeds checked.");
		}
		else if (D.Result == ERuling::ThermalStop)
		{
			View.WatchLine = System + TEXT(" ran right up to the cutoff. That left us no margin.");
			View.Recommendation = TEXT("Give someone the cutoff call before we start. At sixty percent heat I want to hear the order to stop.");
		}
		else if (D.Result == ERuling::Flushed)
		{
			View.Advice = ECrewAdvice::CheckCoolant;
			View.WatchLine = System + TEXT(" came off overdrive. We spent a coolant charge.");
			View.Recommendation = TEXT("Ask for cooling system status before another run. I'd save a charge for an emergency.");
		}
		else if (D.Heat >= .6f)
		{
			View.WatchLine = System + TEXT(" passed the heat warning before we backed off.");
			View.Recommendation = TEXT("I'd end the next burst at the heat warning. Give the grid time to cool before we try again.");
		}
		else if (Opinion < -.006f)
		{
			// Nobody asks for the transfer that we had all along.
			View.Advice = View.bEngineering && M.Stress <= .6f && !D.bFed ? ECrewAdvice::Transfer : ECrewAdvice::CheckPower;
			View.WatchLine = System + (View.Advice == ECrewAdvice::Transfer ? TEXT(" came off overdrive safely. I'd try a transfer first next time.") :
				TEXT(" came off overdrive safely. I'd check our reserves first next time."));
			View.Recommendation = M.Stress > .6f ? TEXT("Give the watch a moment to settle. Let us check the power report before we run again.") :
				View.bEngineering && D.bFed ? TEXT("We had a transfer running already. Ask me for a power report before we go past the limits again.") :
				View.bEngineering ? TEXT("Let me check the spare capacity first. We may be able to transfer power and leave the limits in place.") :
				TEXT("Tell us what we stand to gain before the next burst. I'd start by checking the power report.");
		}
		else if (Opinion > .006f)
		{
			View.WatchLine = System + TEXT(" got a short boost. We were clear of the heat warning.");
			View.Recommendation = D.bRescue ? TEXT("On the next rescue, plan a short burst and stop by the heat warning.") :
				TEXT("I'd use a short burst again if we need it. Have engineering call the heat while we work.");
		}
		else
		{
			View.WatchLine = System + TEXT(" stayed below the heat warning on that run.");
			View.Recommendation = TEXT("I'd like a clear stopping point before the next burst. Let the watch know when to call it off.");
		}
	}

	// One actual exchange per decision. Prefer an existing bond or another
	// member of the same watch. Keep both voices as they were at the time.
	void RecordExchange(FCrewMember& Lead, TArray<FCrewMember>& Crew)
	{
		FCrewMember* Peer = nullptr;
		float Best = -1.f;
		for (auto& Candidate : Crew)
		{
			if (&Candidate == &Lead || Candidate.Reaction.Sequence != Lead.Reaction.Sequence ||
				Candidate.Activity != ECrewActivity::OnWatch) { continue; }
			const auto* Link = Lead.Relationships.FindByPredicate([&](const FCrewRelationship& B) { return B.Other == Candidate.Id; });
			const bool Disagree = Lead.Reaction.TrustChange * Candidate.Reaction.TrustChange < 0.f;
			const float Score = (Link ? 1.f + FMath::Abs(Link->Affinity) : 0.f) + (Disagree ? 2.f : 0.f) +
				(Candidate.Department == Lead.Department ? .5f : 0.f) + .005f * Candidate.Facet(ECrewFacet::Sociability);
			if (Score > Best) { Peer = &Candidate; Best = Score; }
		}
		if (!Peer) { return; }
		const auto& Other = Peer->Reaction;
		const bool Disagree = Other.TrustChange * Lead.Reaction.TrustChange < 0.f;
		const FString Response = Disagree ? (Other.TrustChange > 0.f ?
			TEXT("I see the risk. From my station the extra power was worth it.") :
			TEXT("I saw the extra power too. I still think we could have managed without it.")) :
			Other.StressChange < 0.f ? TEXT("We felt it here too. It gave us room to work.") :
			Other.TrustChange < -.005f ? TEXT("I'd like us to agree on a fallback before we do that again.") :
			TEXT("Next time, call out the load and I'll watch it from here.");
		Lead.Reaction.Exchange = FString::Printf(TEXT("%s  /  %s"), *Peer->Styled(), *Response);
	}
}

namespace
{
	/** The same run looks different to one who would have liked to have the helm, to one who goes by the book, and to one who believes in the
	 *  captain or does not. */
	FJudgment JudgeDoors(const FCrewMember& M, const FDoorRun& D)
	{
		const float Courage = M.Facet(ECrewFacet::Courage) * .01f, Duty = M.Facet(ECrewFacet::Discipline) * .01f, Nerve = M.Facet(ECrewFacet::Resolve) * .01f;
		const bool bThrill = M.HasTrait(TEXT("ThrillSeeker")), bFlew = M.Id == D.Helm;
		const float Daring = Courage + .25f * M.Facet(ECrewFacet::Ambition) * .01f + (bThrill ? .35f : 0.f);
		const FCrewRelationship* Bond = M.RelationWith(D.Helm); const float Fond = Bond ? Bond->Affinity : 0.f;
		float Recall = 0.f; for (const FCrewMemory& Its : M.Memories) { if (Its.Command == TEXT("DoorRun")) { Recall += Its.Weight; } } Recall = FMath::Clamp(Recall, -.2f, .2f);
		const float More = 1.f + .6f * FMath::Clamp((D.Share - .25f) / .75f, 0.f, 1.f), Shaken = FMath::Clamp(1.3f - .5f * Nerve - .3f * Courage + .4f * M.Stress - .2f * M.Trust, .3f, 2.f);
		const float Liked = .06f * (Daring - 1.15f * Duty) + .05f * M.Trust - .03f * M.Stress + .03f * Fond + .1f * Recall;
		if (D.Result == EDoorRun::Scraped)
		{
			const float Opinion = -(.045f + .045f * Duty) * More + .045f * FMath::Max(M.Trust, 0.f) + (bThrill ? .02f : 0.f) - (bFlew && D.bInsisted ? .025f : 0.f);
			return { Opinion, .08f * Shaken * More, bFlew ? (D.bInsisted ? TEXT("I said it was too tight, and then I was the one who hit the door.") : TEXT("I had the helm. That scrape is mine.")) :
				M.Trust > .5f ? TEXT("It was a bad moment. I still know who I'd follow.") : Duty > .65f ? TEXT("There's a rule about that door, and now there's a mark on it.") : TEXT("We hit the dock. For what?") };
		}
		if (D.Result == EDoorRun::Close)
		{
			const float Opinion = Liked - (.015f + .03f * Duty) * More + (bThrill ? .03f : 0.f) + (bFlew ? .01f : 0.f);
			return { Opinion, .045f * Shaken * More, bFlew ? TEXT("I saw the edge of that door go by. I'd like to know it was worth it.") :
				Opinion > .006f ? TEXT("My heart stopped, and then I laughed. I'd do it again.") : Fond > .35f ? TEXT("That was a lot to ask of the helm.") : TEXT("We could have counted the rivets on that door.") };
		}
		const float Opinion = Liked + (bFlew ? .02f : 0.f);
		return { Opinion, Opinion > .006f ? -.02f * (1.f + M.Trust) : .02f * Shaken * More, bFlew && Opinion > .006f ? TEXT("The captain thought I could do it. So I did.") :
			Opinion > .006f ? (Fond > .35f ? TEXT("Did you see that flying? That was one of ours at the helm.") : M.Trust > .4f ? TEXT("That's our captain. I wouldn't be on any other ship.") : TEXT("I didn't know she could be flown like that.")) :
			Opinion < -.006f ? (M.Trust < -.05f ? TEXT("Showing off, with all of us aboard.") : Duty > .65f ? TEXT("The rule is there for the day it doesn't work.") : TEXT("I'd have been happier on thrusters.")) : TEXT("It came off. I'm not sure what I think of it.") };
	}
}

void UCrewRosterSubsystem::NoteHeeded(int32 Id)
{
	FCrewMember* M = FindMutable(Id); if (!M) { return; }
	// (Once in a day, as with all that is thought better of a captain for about those doors.)
	const double Now = GetCaptainHours(); if (M->Reaction.LastDoorsCredit >= 0. && Now - M->Reaction.LastDoorsCredit < 20.) { return; }
	M->Reaction.LastDoorsCredit = Now; M->Trust = FMath::Min(M->Trust + .02f, 1.f); Record(*M, ECrewEventKind::Moment, TEXT("Spoke up about impulse inside Spacedock, and the captain listened.")); UpdateMood(*M); Dirty(); RequestSave();
}

void UCrewRosterSubsystem::NoteTookHerOut(int32 Id, bool bClean)
{
	FCrewMember* M = FindMutable(Id); if (!M) { return; }
	const bool bFirst = !M->Memories.ContainsByPredicate([](const FCrewMemory& Its) { return Its.Command == TEXT("TookHerOut"); });
	// (The first time is the one that is written home about. After that it is once in a day.)
	const double Now = GetCaptainHours(); if (!bFirst && M->Reaction.LastDoorsCredit >= 0. && Now - M->Reaction.LastDoorsCredit < 20.) { return; } M->Reaction.LastDoorsCredit = Now;
	M->Trust = FMath::Min(M->Trust + (bFirst ? .08f : .015f), 1.f); if (!bClean) { M->Stress = FMath::Min(M->Stress + .04f, 1.f); }
	if (bFirst) { Grow(*M, ECrewSkill::Helm, 60.f); Record(*M, ECrewEventKind::Moment, bClean ? TEXT("Took the Enterprise out of Spacedock for the first time.") : TEXT("Took the Enterprise out of Spacedock for the first time, with a wobble at the doors."), true); }
	Remember(*M, TEXT("Took the Enterprise out of Spacedock"), bFirst ? .25f : .06f, bFirst, FName(TEXT("TookHerOut"))); UpdateMood(*M); Dirty(); RequestSave();
	UE_LOG(LogTemp, Log, TEXT("Crew: %s took her out of the dock (%s)"), *M->Styled(), bClean ? TEXT("clean") : TEXT("a wobble"));
}

void UCrewRosterSubsystem::NoteDoorRun(const FDoorRun& D)
{
	const int32 Sequence = LatestDecision() + 1; const double Now = GetCaptainHours(); int32 Reached = 0; const FCrewMember* Speaker = nullptr; float Best = -1.f;
	const FString Order = FString::Printf(TEXT("Impulse inside Spacedock, %s"), D.Result == EDoorRun::Clean ? TEXT("clear of the doors") : D.Result == EDoorRun::Close ? TEXT("close to the doors") : TEXT("a door struck"));
	for (FCrewMember& M : Roster)
	{
		if (!M.IsFit() || M.Rank == ECrewRank::Captain) { continue; }
		const bool bWatch = M.Activity == ECrewActivity::OnWatch, bFlew = M.Id == D.Helm; if (!M.bHead && !bWatch && !bFlew) { continue; }
		FCrewReaction& View = M.Reaction;
		// (Seen once it is a thing to talk about; the third time in an hour it is how we leave. Damage is damage every time.)
		if (D.Result != EDoorRun::Scraped && View.LastDoors >= 0. && Now - View.LastDoors < 1.) { continue; }
		FJudgment J = JudgeDoors(M, D); const float TrustWas = M.Trust, StressWas = M.Stress;
		if (D.Result != EDoorRun::Scraped) { View.LastDoors = Now; }
		// (And nobody is won by the same thing twice in a day.)
		const float Opinion = J.Trust; const bool bHeld = J.Trust > 0.f && View.LastDoorsCredit >= 0. && Now - View.LastDoorsCredit < 20.;
		if (bHeld) { J.Trust = 0.f; } else if (J.Trust > 0.f) { View.LastDoorsCredit = Now; }
		M.Trust = FMath::Clamp(M.Trust + J.Trust, -1.f, 1.f); M.Stress = FMath::Clamp(M.Stress + J.Stress, 0.f, 1.f);
		View.Sequence = Sequence; View.Order = Order; View.Reason = J.Why; View.TrustChange = M.Trust - TrustWas; View.StressChange = M.Stress - StressWas;
		View.Advice = ECrewAdvice::None; View.Subject = EShipSystem::Count; View.bEngineering = false; View.bCreditHeld = bHeld; View.Exchange.Reset(); View.FollowUp.Reset();
		View.WatchLine = D.Result == EDoorRun::Scraped ? (Opinion < 0.f ? TEXT("That door has our paint on it.") : TEXT("Well. They'll remember us here.")) :
			D.Result == EDoorRun::Close ? (Opinion > .006f ? TEXT("I'd like to see that again. From further away.") : TEXT("I'll start breathing again in a minute.")) :
			Opinion > .006f ? TEXT("They'll be talking about that one in the mess tonight.") : TEXT("Thrusters next time, I hope.");
		View.Recommendation = Opinion > .006f ? TEXT("Nothing to recommend, Captain. Just tell me when you mean to do it again.") : D.Result == EDoorRun::Scraped ? TEXT("Send the dockmaster a word about the door. And thrusters, the next time.") : TEXT("Keep it for the day we need it. The dock isn't the place to find out what she can do.");
		const float Impact = J.Trust - .3f * FMath::Max(0.f, View.StressChange); if (FMath::Abs(Impact) >= .008f || bFlew) { Remember(M, Order, bFlew ? (D.Result == EDoorRun::Clean ? .15f : D.Result == EDoorRun::Close ? .02f : -.18f) : Impact, false, FName(TEXT("DoorRun"))); }
		if (bFlew || FMath::Abs(J.Trust) >= .025f) { Record(M, ECrewEventKind::Moment, Order + TEXT(". ") + View.Reason); }
		UpdateMood(M); ++Reached;
		if (bWatch && !bFlew && (M.bHead || M.bSecond)) { const float Score = (M.bHead ? .5f : 0.f) + .004f * M.Facet(ECrewFacet::Sociability) + 12.f * FMath::Abs(J.Trust); if (Score > Best) { Speaker = &M; Best = Score; } }
	}
	if (!Reached) { return; }
	RemarkFrom = Speaker && RemarkCooldown <= 0.f ? Speaker->Id : INDEX_NONE; RemarkSequence = Sequence; RemarkAge = 0.f;
	Dirty(); RequestSave(); UE_LOG(LogTemp, Log, TEXT("Crew decision %d. %s"), Sequence, *DecisionReport());
}

int32 UCrewRosterSubsystem::LatestDecision() const
{
	int32 Last=0;
	for (const auto& M : Roster) { Last=FMath::Max(Last,M.Reaction.Sequence); }
	return Last;
}

void UCrewRosterSubsystem::NoteDecision(const FCommandDecision& D)
{
	const bool Cable=D.Result==ERuling::Bypass;
	const bool Severe=D.Result==ERuling::Trip || D.Result==ERuling::SupplyLost;
	if (D.Load>=EShipSystem::Count || (!Cable && !Severe && D.Seconds<2.f)) { return; }
	const int32 Sequence=LatestDecision()+1;
	const FString Order=OrderDescription(D);
	const double Now=GetCaptainHours();
	int32 Reached=0;
	const FCrewMember* Speaker = nullptr;
	float Best = -1.f;
	for (FCrewMember& M : Roster)
	{
		if (!M.IsFit() || M.Rank==ECrewRank::Captain) { continue; }
		// A private recommendation survives a watch change, just as it does for a transfer.
		if (!Cable) { ReviewBurst(M, D); }
		const bool Direct=M.Department==EDept::Engineering || M.Department==ResponsibleFor(D.Load) || M.Department==EDept::Command;
		const bool Watch=M.Activity==ECrewActivity::OnWatch;
		if (!M.bHead && !(Watch && (Direct || Severe))) { continue; }
		auto& View=M.Reaction;
		// Don't let a captain farm goodwill by disconnecting the same cable.
		if (Cable && Now-View.LastBypass<.25) { continue; }
		const FJudgment J=Judge(M,D);
		const float Weight=Direct ? 1.f : .55f;
		const float TrustBefore=M.Trust, StressBefore=M.Stress;
		const bool Credit=J.Trust>0.f && (Cable || Now-View.LastCredit>=.25);
		if (Cable) { View.LastBypass=Now; }
		if (Credit && !Cable) { View.LastCredit=Now; }
		float Change=(Credit || J.Trust<0.f) ? J.Trust*Weight : 0.f, Toll=J.Stress*Weight;
		// Stopped by order, and by the heat warning, a burst has gone as it should. However many of those there are
		// in a quarter of an hour, together they weigh no more on anybody than the worst of them.
		const bool Easy=(D.Result==ERuling::Secured || D.Result==ERuling::Flushed) && D.Heat<=.6f;
		if (Easy)
		{
			if (Now-View.LastEasy>=.25) { View.LastEasy=Now; View.EasyTrust=View.EasyStress=0.f; }
			if (Change<0.f) { Change=FMath::Min(0.f,Change+View.EasyTrust); View.EasyTrust-=Change; }
			Toll=FMath::Max(0.f,Toll-View.EasyStress); View.EasyStress+=Toll;
		}
		DescribeDecision(View, M, D, J.Trust);
		View.bCreditHeld = J.Trust > 0.f ? !Credit : Easy && Change > .5f*J.Trust*Weight;
		M.Trust=FMath::Clamp(M.Trust+Change,-1.f,1.f);
		M.Stress=FMath::Clamp(M.Stress+Toll,0.f,1.f);
		View.Sequence=Sequence;
		View.Order=Order;
		View.Reason=J.Why;
		View.TrustChange=M.Trust-TrustBefore;
		View.StressChange=M.Stress-StressBefore;
		const float Impact=J.Trust>0.f ? Change : Change-.3f*FMath::Max(0.f,View.StressChange);
		if (FMath::Abs(Impact)>=.01f)
		{
			Remember(M,Order,Impact,false,Cable ? FName(TEXT("Bypass")) : FName(TEXT("Overdrive")));
		}
		if (Severe || FMath::Abs(Change)>=.025f) { Record(M,ECrewEventKind::Moment,Order+TEXT(". ")+View.Reason); }
		UpdateMood(M);
		if (Watch && Direct && (M.bHead || M.bSecond) && (Cable || Severe || D.Heat >= .3f))
		{
			const float Score = (M.bHead ? 1.f : 0.f) + (View.bEngineering ? .5f : 0.f) +
				.004f * M.Facet(ECrewFacet::Sociability) + FMath::Abs(Change);
			if (Score > Best) { Speaker = &M; Best = Score; }
		}
		++Reached;
	}
	if (Reached)
	{
		RemarkFrom = Speaker && RemarkCooldown <= 0.f ? Speaker->Id : INDEX_NONE;
		RemarkSequence = Sequence;
		RemarkAge = 0.f;
		if (const auto* Lead = DebriefOfficer())
		{
			RecordExchange(*FindMutable(Lead->Id), Roster);
		}
		Dirty();
		RequestSave();
		UE_LOG(LogTemp,Log,TEXT("Crew decision %d. %s"),Sequence,*DecisionReport());
	}
}

FString UCrewRosterSubsystem::DecisionReport() const
{
	const int32 Latest=LatestDecision();
	int32 Up=0, Down=0, Count=0;
	FString Order;
	for (const auto& M : Roster)
	{
		if (!Latest || M.Reaction.Sequence!=Latest || !M.IsAboard()) { continue; }
		if (Order.IsEmpty()) { Order=M.Reaction.Order; }
		if (M.Reaction.TrustChange>.005f) { ++Up; }
		if (M.Reaction.TrustChange<-.005f) { ++Down; }
		++Count;
	}
	return Count ? FString::Printf(TEXT("%s. Of %d aboard who reacted, %d gained trust and %d lost trust."),*Order,Count,Up,Down) :
		FString(TEXT("No recent orders of yours that the crew has an opinion of."));
}

const FCrewMember* UCrewRosterSubsystem::DebriefOfficer() const
{
	const int32 Last = LatestDecision();
	const FCrewMember* Best = nullptr;
	for (const auto& M : Roster)
	{
		if (!Last || !M.IsFit() || !M.Reaction.bEngineering || M.Reaction.Sequence != Last) { continue; }
		if (M.bHead) { return &M; }
		if (!Best || (M.bSecond && !Best->bSecond)) { Best = &M; }
	}
	return Best;
}

const FCrewMember* UCrewRosterSubsystem::TakeBridgeRemark(float Seconds, bool bQuiet)
{
	RemarkCooldown = FMath::Max(0.f, RemarkCooldown - Seconds);
	if (RemarkFrom == INDEX_NONE) { return nullptr; }
	RemarkAge += Seconds;
	if (RemarkAge > 16.f) { RemarkFrom = INDEX_NONE; return nullptr; }
	if (RemarkAge < 4.f || !bQuiet) { return nullptr; }
	const auto* M = Find(RemarkFrom);
	RemarkFrom = INDEX_NONE;
	if (!M || !M->IsFit() || M->Activity != ECrewActivity::OnWatch || M->Reaction.Sequence != RemarkSequence) { return nullptr; }
	RemarkCooldown = 45.f;
	return M;
}

bool UCrewRosterSubsystem::DiscussDecision(int32 Id, int32 Sequence, FString& Reply, bool bRepairInHand)
{
	auto* M = FindMutable(Id);
	if (!M || !M->IsFit() || !Sequence || Sequence != LatestDecision() || M->Reaction.Sequence != Sequence)
	{
		Reply = TEXT("Check the latest crew reactions and choose someone available.");
		return false;
	}
	auto& View = M->Reaction;
	if (!View.FollowUp.IsEmpty()) { Reply = TEXT("You've already heard this account."); return false; }
	// Relieve part of this incident's cost only. Preserve the original tally.
	const float Relief = FMath::Min(M->Stress, .5f * FMath::Max(0.f, View.StressChange));
	const float Recovery = FMath::Min(1.f - M->Trust, .25f * FMath::Max(0.f, -View.TrustChange));
	M->Stress -= Relief;
	M->Trust += Recovery;
	View.FollowUp = FString::Printf(TEXT("Heard out   /   Trust %+.1f   /   Stress %+.1f"),
		100.f * Recovery, Relief > 0.f ? -100.f * Relief : 0.f);
	if (View.Advice == ECrewAdvice::Repair && bRepairInHand) { View.FollowUp += TEXT("   /   Repair in hand"); }
	else if (View.Advice != ECrewAdvice::None)
	{
		auto& Bond = M->Captain;
		Bond.Pending = View.Advice;
		Bond.Load = View.Subject;
		Bond.PendingAt = Bond.Checkpoints;
	}
	Reply = View.FollowUp;
	Record(*M, ECrewEventKind::Moment, TEXT("The captain listened after the order. ") + View.Order + TEXT(". ") + View.FollowUp);
	UpdateMood(*M);
	Dirty();
	RequestSave();
	return true;
}

bool UShipSystemsComponent::OnRescueCourse(EShipSystem Load) const
{
	if (Load==EShipSystem::Phasers || Load==EShipSystem::Torpedoes) { return false; }
	auto* S=Ship();
	auto* GI=S ? S->GetGameInstance() : nullptr;
	const auto* Missions=GI ? GI->GetSubsystem<UMissionSubsystem>() : nullptr;
	if (!Missions) { return false; }
	for (const FMission& Task : Missions->GetMissions())
	{
		if (Task.State!=EMissionState::Active || Task.Kind!=EMissionKind::Rescue ||
			Missions->TargetKindOf(Task)==EMissionTarget::None) { continue; }
		if (Missions->IsAtTarget(Task)) { return true; }
		if ((Load==EShipSystem::Warp || Load==EShipSystem::Impulse) && S->AutopilotState!=0)
		{
			FNavObject Dest;
			auto* HUD=S->PlayerHUD();
			if (HUD && HUD->GetNavTargetInfo(Dest) && !Dest.Label.IsEmpty() && Dest.Label==Missions->TargetNameOf(Task)) { return true; }
		}
	}
	return false;
}

void UShipSystemsComponent::RecordDecision(const FCommandDecision& Decision)
{
	if (bCrewModel && Roster.IsValid()) { Roster->NoteDecision(Decision); }
}

void UShipSystemsComponent::FinishBurst(EShipOrderResult Result)
{
	if (Pushed==EShipSystem::Count) { return; }
	Pushed=EShipSystem::Count;
	Burst.Result=Result;
	Burst.Heat=Grid.Heat;
	Burst.bUnderFire |= IsUnderFire();
	RecordDecision(Burst);
}
