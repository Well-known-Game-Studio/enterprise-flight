// Crew travel uses the hull's compartment map and the same clock as repairs.
#include "ShipSystemsComponent.h"

namespace
{
	using ELoad = EShipSystem;
	constexpr float BypassRating = .5f;
	constexpr float FlushDrop = .35f;
	constexpr int32 FlushCapacity = FGridCondition{}.Coolant;
}

void UShipSystemsComponent::DispatchTeams()
{
	if (Working[0]==ELoad::Count && Working[1]==ELoad::Count)
	{
		Parties[0].Destination.Reset();
		Parties[1].Destination.Reset();
		return;
	}
	// BeginPlay owns the compartment map. Dispatch must never enable
	// localized hits on a ship that was running without that map.
	if (Compartments.IsEmpty()) { return; }
	for (int32 I=0; I<2; ++I)
	{
		const ELoad Load=Working[I];
		auto& Party=Parties[I];
		if (Load==ELoad::Count) { Party.Destination.Reset(); continue; }
		bool bSameTask=false;
		const FCompartment* Site=nullptr;
		const TCHAR* Home=I==0 ? TEXT("Main engineering") : TEXT("Phaser control");
		const TCHAR* Default=Load==ELoad::Sensors ? TEXT("Sensor bay") : TEXT("Main engineering");
		for (const auto& Bay : Compartments)
		{
			if (!Party.Started && Bay.Name==Home) { Party.Position=Bay.Center; }
			if (Bay.System!=Load) { continue; }
			bSameTask |= Bay.Name==Party.Destination;
			// Use the worst damaged compartment, including individual warp nacelles.
			if (!Site || Bay.Damage>Site->Damage ||
				(Bay.Damage==Site->Damage && Bay.Name==Default)) { Site=&Bay; }
		}
		Party.Started=true;
		// Compartment damage is also a fading display value. Its decay must
		// not recall a crew from the nacelle to the default warp work site.
		// Nor does a crew at work walk out on it because another space of the
		// same system is struck: what they mend is the system's, wherever they stand.
		if (!Site || Party.Destination==Site->Name || (bSameTask && (Site->Damage<=0.f || Party.Remaining<=0.f))) { continue; }
		Party.Destination=Site->Name;
		Party.Goal=Site->Center;
		const FVector Leg=Party.Goal-Party.Position;
		// Approximate a corridor run at 3 m/s and a lift ride at 6 m/s.
		// Crew who change decks also wait for a car.
		const double Rise=FMath::Abs(Leg.Z);
		Party.Remaining=float(Leg.Size2D()/300.0+Rise/600.0+(Rise>300.0 ? 2.0 : 0.0));
	}
}

float UShipSystemsComponent::MoveTeam(int32 Slot,float Seconds)
{
	auto& Party=Parties[Slot];
	if (Working[Slot]==ELoad::Count) { return 0.f; }
	if (Party.Remaining<=0.f) { return Seconds; }
	const float Step=FMath::Min(Seconds,Party.Remaining);
	Party.Position+= (Party.Goal-Party.Position)*double(Step/Party.Remaining);
	Party.Remaining-=Step;
	if (Party.Remaining<=0.f)
	{
		Party.Position=Party.Goal;
		Report(EStation::Engineering,FString::Printf(TEXT("Team %d at %s. Starting repairs."),Slot+1,*Party.Destination));
	}
	return Seconds-Step;
}

float UShipSystemsComponent::TeamETA(int32 Team) const
{
	return Team>=1 && Team<=2 && Working[Team-1]!=ELoad::Count ? Parties[Team-1].Remaining : 0.f;
}

FString UShipSystemsComponent::TeamStatus(int32 Team) const
{
	if (Team<1 || Team>2 || Working[Team-1]==ELoad::Count) { return TEXT("Available"); }
	const auto& Party=Parties[Team-1];
	const FString Where=Party.Destination.IsEmpty() ? SystemName(Working[Team-1]) : Party.Destination;
	if (Party.Remaining<=0.f) { return Where+TEXT("  /  Repairing"); }
	return FString::Printf(TEXT("%s  /  ETA %ds"),*Where,FMath::CeilToInt(Party.Remaining));
}

FString UShipSystemsComponent::CheckBypass(EShipSystem System) const
{
	if (System>=ELoad::Count) { return TEXT("Which system, Captain?"); }
	if (Jumper!=ELoad::Count) { return TEXT("Disconnect the existing bypass first."); }
	if (GetSystem(System).Integrity<=0.f) { return TEXT("Equipment offline. Send a team first."); }
	const auto& Pair=Conduits(System);
	if (Pair.Health[Pair.BestSide()]>=BypassRating) { return TEXT("Use the better conduit. A bypass cannot improve on it."); }
	if (TrunkRating(Pair.Active)<=0.f || ReactorRating()<=0.f) { return TEXT("No supply on this trunk. Try the battery."); }
	if (FeedCapacity(System)>=2.f*GetSystem(System).Integrity) { return TEXT("Equipment damage limits this feed. Send a team."); }
	return {};
}

bool UShipSystemsComponent::FitBypass(EShipSystem System)
{
	if (!CheckBypass(System).IsEmpty()) { return false; }
	const float Before=GetSystem(System).Power;
	Jumper=System;
	UpdatePower(0.f);
	if (GetSystem(System).Power>Before+.05f)
	{
		FCommandDecision Restored;
		Restored.Load=System;
		Restored.Result=EShipOrderResult::Bypass;
		Restored.bUnderFire=IsUnderFire();
		RecordDecision(Restored);
	}
	Report(EStation::Engineering,FString::Printf(TEXT("%s bypass connected. Receiving %.0f percent. Keep the repair team on it."),
		*SystemName(System),GetSystem(System).Power*100.f));
	return true;
}

void UShipSystemsComponent::ReleaseBypass()
{
	Jumper=ELoad::Count;
	UpdatePower(0.f);
	Report(EStation::Engineering,TEXT("Emergency bypass disconnected."));
}

FString UShipSystemsComponent::CoolantReport() const
{
	return FString::Printf(TEXT("Heat %.0f percent. Coolant for %d of %d flushes."),100.f*Grid.Heat,Grid.Coolant,FlushCapacity);
}

FString UShipSystemsComponent::CheckFlush() const
{
	if (!Grid.Coolant) { return TEXT("Coolant depleted. We need station service."); }
	if (Grid.Heat<.1f) { return TEXT("Heat below ten percent. Save the coolant."); }
	return {};
}

bool UShipSystemsComponent::FlushCoolant()
{
	if (!CheckFlush().IsEmpty()) { return false; }
	// A flush closes the override before opening the cooling loop.
	FinishBurst(EShipOrderResult::Flushed);
	Grid.Heat=FMath::Max(0.f,Grid.Heat-FlushDrop);
	--Grid.Coolant;
	UpdatePower(0.f);
	Report(EStation::Engineering,TEXT("Limits restored. ")+CoolantReport());
	return true;
}

FString UShipSystemsComponent::AdviceOn(EShipSystem Load) const
{
	const auto& Pair=Lines[int32(Load)];
	const auto& Machine=GetSystem(Load);
	if (Machine.Power>=.5f && Machine.Integrity>=.25f) { return {}; }
	const FString Name=SystemName(Load).ToLower();
	if (Machine.Integrity<.25f) { return TEXT("Prioritize repairs to ")+Name+TEXT(". Equipment damage limits power."); }
	if ((Pair.Health[Pair.Active]<BypassRating || TrunkRating(Pair.Active)<=0.f) &&
		Pair.Health[1-Pair.Active]>=BypassRating && TrunkRating(1-Pair.Active)>0.f) { return TEXT("Switch ")+Name+(Pair.Active ? TEXT(" to port.") : TEXT(" to starboard.")); }
	if (CheckBypass(Load).IsEmpty()) { return TEXT("Fit an emergency bypass to ")+Name+TEXT(" while repairs are under way."); }
	// (The battery is never talked away from the air.)
	if (Auxiliary!=ELoad::LifeSupport && CheckReserve(Load).IsEmpty()) { return TEXT("Send emergency power to ")+Name+TEXT("."); }
	return {};
}

FString UShipSystemsComponent::EngineeringAdvice() const
{
	if (Pushed!=ELoad::Count && Grid.Heat>=.6f)
	{
		return TEXT("End overdrive now. ")+(Grid.Coolant ? FString(TEXT("Flush coolant before another burst.")) : FString(TEXT("Let the grid cool.")));
	}
	if (ReactorRating()<=0.f)
	{
		if (Battery<=0.f) { return TEXT("Reactor offline and battery empty. We need repairs or station service."); }
		if (Auxiliary==ELoad::LifeSupport) { return TEXT("Reactor offline. Keep life support on the battery while we restore power."); }
		if (GetSystem(ELoad::LifeSupport).Integrity<=0.f) { return TEXT("Reactor offline. Prioritize life support repairs."); }
		return TEXT("Reactor offline. Send emergency power to life support.");
	}
	// Check the air supply first, then the remaining equipment.
	for (int32 I=0; I<Systems.Num(); ++I)
	{
		if (const FString Advice=AdviceOn(ELoad((I+int32(ELoad::LifeSupport))%Systems.Num())); !Advice.IsEmpty()) { return Advice; }
	}
	if (bLimited)
	{
		if (Output()>=ReactorRating()-.001f)
		{
			return Battery>0.f && Auxiliary!=ELoad::LifeSupport ? TEXT("Reactor at capacity. Use the battery or transfer power to critical equipment.") :
				TEXT("Reactor at capacity. Transfer power to critical equipment.");
		}
		const int32 Busy=Draw[0]>=TrunkRating(0)-.001f ? 0 : 1;
		for (int32 I=0; I<Systems.Num(); ++I)
		{
			const auto& Pair=Lines[I];
			if (Pair.Active==Busy && Pair.Health[1-Busy]>=.99f && Pair.Health[Busy]>.5f &&
				TrunkRating(1-Busy)-Draw[1-Busy]>=1.f)
			{
				return TEXT("Reduce trunk load. Switch ")+SystemName(ELoad(I)).ToLower()+(Busy ? TEXT(" to port.") : TEXT(" to starboard."));
			}
		}
		return TEXT("Trunk at capacity. Transfer power to critical loads.");
	}
	if (Grid.Heat>=.6f) { return Grid.Coolant ? TEXT("Flush coolant for another burst, or wait to conserve stores.") : TEXT("Coolant depleted. Allow natural cooling."); }
	if (Pushed!=ELoad::Count) { return TEXT("Keep the burst short. End overdrive before heat reaches 60 percent."); }
	if (Jumper!=ELoad::Count) { return TEXT("Keep the bypass on ")+SystemName(Jumper).ToLower()+TEXT(" until the line recovers."); }
	if (Working[0]!=ELoad::Count || Working[1]!=ELoad::Count) { return TEXT("Repair teams committed. Request a repair report for arrival times."); }
	if (Grid.Reactor<.99f || Grid.Port<.99f || Grid.Starboard<.99f)
	{
		return TEXT("Grid damaged. Avoid overdrive until repairs are complete.");
	}
	return TEXT("Grid stable. Conserve coolant and leave the safety limits engaged.");
}
