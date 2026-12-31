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
	const double Now=GetExactHours();
	int32 Reached=0;
	for (FCrewMember& M : Roster)
	{
		if (!M.IsFit() || M.Rank==ECrewRank::Captain) { continue; }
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
		const float Change=(Credit || J.Trust<0.f) ? J.Trust*Weight : 0.f;
		M.Trust=FMath::Clamp(M.Trust+Change,-1.f,1.f);
		M.Stress=FMath::Clamp(M.Stress+J.Stress*Weight,0.f,1.f);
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
		++Reached;
	}
	if (Reached)
	{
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
		FString(TEXT("No recent engineering decisions to report."));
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
