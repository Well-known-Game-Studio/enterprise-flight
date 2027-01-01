#include "ShipSystemsComponent.h"
#include "CrewRoster.h"

namespace
{
	using EBus = EShipSystem;
	constexpr EBus NoneAssigned = EBus::Count;
	constexpr float ReserveSeconds = 30.f;
	constexpr float RechargeSeconds = 120.f;

	float DonorFloor(EBus Bus)
	{
		return Bus==EBus::LifeSupport ? .75f : .5f;
	}
}

// The local regulator still limits damaged hardware. Both the tie
// and battery connect downstream of the selected distribution line.
float UShipSystemsComponent::FeedCapacity(EShipSystem System) const
{
	if (System>=NoneAssigned) { return 0.f; }
	const auto& Pair=Conduits(System);
	return FMath::Min(Pair.Health[Pair.Active],2.f*GetSystem(System).Integrity);
}

FString UShipSystemsComponent::CheckTransfer(EShipSystem From, EShipSystem To) const
{
	if (From>=NoneAssigned || To>=NoneAssigned || From==To) { return TEXT("Choose two different systems, Captain."); }
	if (GetSystem(To).Integrity<=0.f) { return TEXT("Repair the receiving system first, Captain."); }
	if (Local[int32(From)]<=DonorFloor(From)) { return TEXT("That source has no power to spare, Captain."); }
	return {};
}

FString UShipSystemsComponent::CheckDivert(EShipSystem To) const
{
	return To<NoneAssigned && GetSystem(To).Integrity<=0.f ? FString(TEXT("Repair that system first, Captain.")) : FString();
}

/** "Transfer power to phasers" is the transfer that was asked for, whether one system pays for it or all of them. */
void UShipSystemsComponent::CreditTransfer(EShipSystem To, float Before)
{
	if (bCrewModel && Roster.IsValid() && Pushed != To && GetSystem(To).Power > Before + .001f)
	{
		Roster->NoteAdviceAction(ECrewAdvice::Transfer, To);
	}
}

bool UShipSystemsComponent::TransferPower(EShipSystem From, EShipSystem To)
{
	if (!CheckTransfer(From,To).IsEmpty()) { return false; }
	const float BeforeTransfer = GetSystem(To).Power;
	FeedFrom=From;
	FeedTo=To;
	UpdatePower(0.f);
	CreditTransfer(To,BeforeTransfer);
	ReportPower(To, BeforeTransfer, FString::Printf(TEXT("Transferring power from %s to %s. Receiving %.0f percent."),
		*SystemName(From).ToLower(),*SystemName(To).ToLower(),100.f*GetSystem(To).Power));
	return true;
}

FString UShipSystemsComponent::CheckReserve(EShipSystem To) const
{
	if (To>=NoneAssigned || GetSystem(To).Integrity<=0.f) { return TEXT("That system needs repairs first, Captain."); }
	if (Battery<=0.f) { return TEXT("The emergency battery is empty, Captain."); }
	if (To==Auxiliary) { return TEXT("Already on emergency power, Captain."); }
	if (1.5f-GetSystem(To).Power+(Pushed==To ? AddedPower : 0.f)<.001f) { return TEXT("Already at maximum power, Captain."); }
	return {};
}

bool UShipSystemsComponent::UseReserve(EShipSystem To)
{
	if (!CheckReserve(To).IsEmpty()) { return false; }
	const float Before = GetSystem(To).Power;
	Auxiliary=To;
	UpdatePower(0.f);
	ReportPower(To, Before, FString::Printf(TEXT("Emergency power to %s. %.0f seconds at full draw."),
		*SystemName(To).ToLower(),Battery*ReserveSeconds));
	return true;
}

void UShipSystemsComponent::SecureReserve()
{
	Auxiliary=NoneAssigned;
	UpdatePower(0.f);
	Report(EStation::Engineering,TEXT("Emergency battery disconnected."));
}

void UShipSystemsComponent::UpdatePower(float Seconds)
{
	if (Jumper!=NoneAssigned)
	{
		const auto& Pair=Conduits(Jumper);
		if (Pair.Health[Pair.Active]>=.5f || GetSystem(Jumper).Integrity<=0.f)
		{
			Report(EStation::Engineering,SystemName(Jumper)+TEXT(" bypass removed. ")+
				(Pair.Health[Pair.Active]>=.5f ? TEXT("Local feed restored.") : TEXT("Equipment offline.")));
			Jumper=NoneAssigned;
		}
	}
	SupplyGrid();
	UpdateBasePower(Seconds);
	DrawExtra();
}

void UShipSystemsComponent::UpdateBasePower(float Seconds)
{
	if (FeedTo!=NoneAssigned)
	{
		auto& Load=Systems[int32(FeedTo)];
		if (Load.Integrity<=0.f || (FeedFrom!=NoneAssigned && Local[int32(FeedFrom)]<=DonorFloor(FeedFrom)))
		{
			FeedTo=FeedFrom=NoneAssigned;
			Report(EStation::Engineering,TEXT("Power transfer interrupted. Returning to local feeds."));
		}
		else
		{
			// A general diversion shares the cost. An explicit transfer
			// never borrows from a third system to cover a shortfall.
			const float Share=FeedFrom==NoneAssigned ? .5f/(Systems.Num()-1) : .5f;
			for (int32 I=0; I<Systems.Num(); ++I)
			{
				const EBus Bus=EBus(I);
				if (Bus==FeedTo || (FeedFrom!=NoneAssigned && FeedFrom!=Bus)) { continue; }
				const float Amount=FMath::Clamp(Systems[I].Power-DonorFloor(Bus),0.f,Share);
				Systems[I].Power-=Amount;
				Load.Power+=Amount;
			}
			Load.Power=FMath::Min(1.5f,Load.Power);
		}
	}
	if (Auxiliary==NoneAssigned)
	{
		if (Battery<1.f && !IsUnderFire()) { Battery=FMath::Min(1.f,Battery+Seconds/RechargeSeconds); }
		return;
	}
	auto& Load=Systems[int32(Auxiliary)];
	const float Boost=FMath::Clamp(1.5f-Load.Power,0.f,.5f);
	if (Boost<.001f || Load.Integrity<=0.f)
	{
		Auxiliary=NoneAssigned;
		Report(EStation::Engineering,TEXT("Emergency feed secured. The load can no longer take power."));
		return;
	}
	Battery=FMath::Max(0.f,Battery-Seconds*(Boost/.5f)/ReserveSeconds);
	if (Battery<=0.f)
	{
		Auxiliary=NoneAssigned;
		Report(EStation::Engineering,TEXT("Emergency battery depleted. Back on ship's power."));
		return;
	}
	Load.Power+=Boost;
}

FString UShipSystemsComponent::PowerReport() const
{
	FString Route=TEXT("Local feeds");
	if (FeedTo!=NoneAssigned)
	{
		const FString Source=FeedFrom==NoneAssigned ? FString(TEXT("Shared")) : SystemName(FeedFrom);
		Route=FString::Printf(TEXT("%s to %s, receiving %.0f percent"),*Source,*SystemName(FeedTo),100.f*GetSystem(FeedTo).Power);
	}
	if (Jumper!=NoneAssigned)
	{
		const FString Cable=FString::Printf(TEXT("%s bypass, receiving %.0f percent"),*SystemName(Jumper),100.f*GetSystem(Jumper).Power);
		Route=FeedTo==NoneAssigned ? Cable : Route+TEXT(". ")+Cable;
	}
	const FString Load=Auxiliary==NoneAssigned ? FString() : TEXT(" on ")+SystemName(Auxiliary);
	return FString::Printf(TEXT("%s. Battery %.0f percent%s."),*Route,100.f*Battery,*Load);
}

int32 UShipSystemsComponent::WorkingTeam(EShipSystem System) const
{
	if (System==NoneAssigned) { return 0; }
	return System==Working[0] ? 1 : System==Working[1] ? 2 : 0;
}

void UShipSystemsComponent::SetSecondPriority(EShipSystem System)
{
	if (System>=NoneAssigned) { return; }
	if (System==RepairPriority) { RepairPriority=TeamTwo; }
	TeamTwo=System;
	AssignTeams();
	if (bCrewModel && Roster.IsValid() && Working[1]==System) { Roster->NoteAdviceAction(ECrewAdvice::Repair, System); }
	if (Working[1]==System) { Report(EStation::Engineering, TEXT("Team two. ")+TeamStatus(2)); }
	else { Report(EStation::Engineering, SystemName(System)+TEXT(" ready. Team two will prioritize any new damage there.")); }
}

namespace
{
	const TCHAR* FeedSide(int32 Side) { return Side==0 ? TEXT("port") : TEXT("starboard"); }
	/** How long the chief leaves a dead line to the captain before seeing to it unasked. */
	constexpr float BreakerPatience = 4.f;
	/** A line with less than this left in it is as good as cut. */
	constexpr float DeadBelow = .1f;
}

void UShipSystemsComponent::RestoreConduits(TConstArrayView<float> Values, uint8 Starboard, uint8 ByChief)
{
	// Older saves have no line data. RestoreDamage already initialized normal routing.
	if (Values.Num()!=2*Systems.Num()) { return; }
	for (int32 I=0; I<Systems.Num(); ++I)
	{
		auto& Pair=Lines[I];
		for (int32 Side=0; Side<2; ++Side)
		{
			const float Value=Values[2*I+Side];
			Pair.Health[Side]=FMath::IsFinite(Value) ? FMath::Clamp(Value,0.f,1.f) : 0.f;
			LineTold[I][Side]=DamageStep(Pair.Health[Side]);
		}
		Pair.Active=(Starboard>>I)&1;
	}
	Moved=ByChief;
	AssignTeams();
	UpdatePower(0.f);
}

void UShipSystemsComponent::DamageConduit(EShipSystem System, int32 Side, float Loss)
{
	if (System>=NoneAssigned || Side<0 || Side>1 || !FMath::IsFinite(Loss) || Loss<=0.f) { return; }
	auto& Pair=Lines[int32(System)];
	float& Line=Pair.Health[Side];
	Line=FMath::Max(0.f,Line-Loss);
	AssignTeams();
	UpdatePower(0.f);
	// Announce threshold crossings, not every pulse in a phaser volley.
	int32& Told=LineTold[int32(System)][Side];
	if (const int32 Step=DamageStep(Line); Step>Told)
	{
		Told=Step;
		// (With both lines failing, what to do about this system: not about whichever the chief worries over most.)
		const FString Remedy=Pair.Health[Pair.BestSide()]<.5f ? AdviceOn(System) : FString();
		const FString Advice=!Remedy.IsEmpty() ? Remedy :
			Pair.Active!=Side ? TEXT("Standby line.") :
			Pair.BestSide()!=Side ? FString::Printf(TEXT("Switch to %s."),FeedSide(1-Side)) :
			Line>0.f ? TEXT("In service.") : System==Jumper ? TEXT("Both lines severed. The bypass is carrying it.") : TEXT("Both lines severed.");
		Report(EStation::Engineering,FString::Printf(TEXT("%s %s conduit at %.0f percent. %s"),
			*SystemName(System),FeedSide(Side),Line*100.f,*Advice),FLinearColor(1.f,.57f,.3f),
			Pair.Health[0]<=0.f && Pair.Health[1]<=0.f && System!=Jumper ? EReportGrade::Urgent : EReportGrade::Warning);
	}
}

float UShipSystemsComponent::RepairConduits(int32 Index, float Work)
{
	auto& Pair=Lines[Index];
	float Left=Work;
	for (int32 Pass=0; Pass<2 && Left>0.f; ++Pass)
	{
		const int32 Side=Pass==0 ? Pair.Active : 1-Pair.Active;
		float& Line=Pair.Health[Side];
		if (Line>=1.f) { continue; }
		const float Used=FMath::Min(Left,1.f-Line);
		Line+=Used;
		Left-=Used;
		LineTold[Index][Side]=FMath::Min(LineTold[Index][Side],DamageStep(Line-.1f));
		if (Line>=1.f)
		{
			Report(EStation::Engineering,FString::Printf(TEXT("%s %s conduit repaired."),*SystemName(EBus(Index)),FeedSide(Side)));
		}
	}
	return Work-Left;
}

void UShipSystemsComponent::WatchBreakers(float Seconds)
{
	// The captain may choose a line at once, or a damaged one. A dead line
	// left in service beside a sound one is the chief's to put right.
	for (int32 I=0; I<Systems.Num(); ++I)
	{
		auto& Pair=Lines[I];
		const int32 Other=1-Pair.Active;
		const float Trunk=Other==0 ? Grid.Port : Grid.Starboard;
		const uint8 Bit=uint8(1u<<I);
		// What was moved goes home when its own line is mended. Left there, it
		// would crowd the other trunk for good.
		if ((Moved & Bit) && Pair.Health[Other]>=1.f && Trunk>=.75f)
		{
			Moved&=~Bit;
			DeadLine[I]=0.f;
			Pair.Active=Other;
			UpdatePower(0.f);
			Report(EStation::Engineering,FString::Printf(TEXT("%s back on its own line, %s."),*SystemName(EBus(I)),FeedSide(Other)));
			continue;
		}
		// (The air holds on a little over a third of its power, so any line that gives that will do for it.)
		const float Enough=EBus(I)==EBus::LifeSupport ? .36f : .5f;
		const bool bDead=Pair.Health[Pair.Active]<DeadBelow && Pair.Health[Other]>=Enough && Trunk>=.25f;
		DeadLine[I]=bDead ? DeadLine[I]+Seconds : 0.f;
		if (DeadLine[I]<BreakerPatience) { continue; }
		DeadLine[I]=0.f;
		Moved^=Bit;
		Pair.Active=Other;
		UpdatePower(0.f);
		Report(EStation::Engineering,FString::Printf(TEXT("No power on the %s line. I've put %s on %s, at %.0f percent."),
			FeedSide(1-Other),*SystemName(EBus(I)).ToLower(),FeedSide(Other),Systems[I].Power*100.f));
	}
}

FString UShipSystemsComponent::CheckConduit(EShipSystem System, int32 Side) const
{
	if (System>=NoneAssigned || Side<0 || Side>1) { return TEXT("Which conduit, Captain?"); }
	const auto& Pair=Conduits(System);
	if (Pair.Health[Side]<=0.f) { return TEXT("That line is severed, Captain."); }
	if (Pair.Active==Side) { return TEXT("Already on that line, Captain."); }
	if (Pair.Health[Side]<DeadBelow && Pair.Health[Pair.Active]>=.5f) { return TEXT("That line is all but severed, Captain."); }
	return {};
}

bool UShipSystemsComponent::SwitchConduit(EShipSystem System, int32 Side)
{
	if (!CheckConduit(System,Side).IsEmpty()) { return false; }
	Lines[int32(System)].Active=Side;
	Moved&=~uint8(1u<<int32(System));
	UpdatePower(0.f);
	Report(EStation::Engineering,FString::Printf(TEXT("%s on %s. Receiving %.0f percent."),
		*SystemName(System),FeedSide(Side),GetSystem(System).Power*100.f));
	return true;
}

void UShipSystemsComponent::BypassDamage()
{
	// Change all breakers before evaluating the tie or the battery.
	TArray<FString> Changed;
	int32 Isolated=0;
	for (int32 I=0; I<Systems.Num(); ++I)
	{
		auto& Pair=Lines[I];
		const int32 Side=Pair.BestSide();
		if (Pair.Health[Side]<=0.f && EBus(I)!=Jumper) { ++Isolated; }
		if (Pair.Active==Side) { continue; }
		Pair.Active=Side;
		Moved^=uint8(1u<<I);   // (off its own line for the damage's sake, or back on it)
		Changed.Add(SystemName(EBus(I)).ToLower()+TEXT(" to ")+FeedSide(Side));
	}
	UpdatePower(0.f);
	FString Result=Changed.IsEmpty() ? FString(TEXT("No better local routes.")) :
		TEXT("Rerouted ")+FString::Join(Changed,TEXT(", "))+TEXT(".");
	if (Isolated) { Result+=FString::Printf(TEXT(" Systems without a local feed, %d."),Isolated); }
	Report(EStation::Engineering,Result);
}

FString UShipSystemsComponent::ConduitReport() const
{
	TArray<FString> Faults;
	for (int32 I=0; I<Systems.Num(); ++I)
	{
		const auto& Pair=Lines[I];
		if (Pair.Worst()>=1.f) { continue; }
		Faults.Add(FString::Printf(TEXT("%s on %s, port %.0f, starboard %.0f."),
			*SystemName(EBus(I)),FeedSide(Pair.Active),100.f*Pair.Health[0],100.f*Pair.Health[1]));
	}
	return Faults.IsEmpty() ? FString(TEXT("All fourteen conduits intact.")) : FString::Join(Faults,TEXT(" "));
}
