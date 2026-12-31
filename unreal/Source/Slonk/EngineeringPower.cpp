#include "ShipSystemsComponent.h"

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

// The primary conduit has redundant capacity until half the local hardware
// is gone. The tie and battery enter downstream of that restriction.
// Neither restores integrity or allows dead equipment to work.
float UShipSystemsComponent::FeedCapacity(EShipSystem System) const
{
	return System<NoneAssigned ? FMath::Min(1.f,2.f*GetSystem(System).Integrity) : 0.f;
}

FString UShipSystemsComponent::CheckTransfer(EShipSystem From, EShipSystem To) const
{
	if (From>=NoneAssigned || To>=NoneAssigned || From==To) { return TEXT("Choose two different systems, Captain."); }
	if (FeedCapacity(To)<=0.f) { return TEXT("Repair the receiving system first, Captain."); }
	if (FeedCapacity(From)<=DonorFloor(From)) { return TEXT("That source has no power to spare, Captain."); }
	return {};
}

bool UShipSystemsComponent::TransferPower(EShipSystem From, EShipSystem To)
{
	if (!CheckTransfer(From,To).IsEmpty()) { return false; }
	FeedFrom=From;
	FeedTo=To;
	UpdatePower(0.f);
	Report(EStation::Engineering,FString::Printf(TEXT("Transferring power from %s to %s. Receiving %.0f percent."),
		*SystemName(From).ToLower(),*SystemName(To).ToLower(),100.f*GetSystem(To).Power));
	return true;
}

FString UShipSystemsComponent::CheckReserve(EShipSystem To) const
{
	if (To>=NoneAssigned || FeedCapacity(To)<=0.f) { return TEXT("That system needs repairs first, Captain."); }
	if (Battery<=0.f) { return TEXT("The emergency battery is empty, Captain."); }
	if (To==Auxiliary) { return TEXT("Already on emergency power, Captain."); }
	if (1.5f-GetSystem(To).Power<.001f) { return TEXT("Already at maximum power, Captain."); }
	return {};
}

bool UShipSystemsComponent::UseReserve(EShipSystem To)
{
	if (!CheckReserve(To).IsEmpty()) { return false; }
	Auxiliary=To;
	UpdatePower(0.f);
	Report(EStation::Engineering, FString::Printf(TEXT("Emergency power to %s. %.0f seconds at full draw."),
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
	for (int32 I=0; I<Systems.Num(); ++I) { Systems[I].Power=FeedCapacity(EBus(I)); }
	if (FeedTo!=NoneAssigned)
	{
		auto& Load=Systems[int32(FeedTo)];
		if (Load.Power<=0.f || (FeedFrom!=NoneAssigned && FeedCapacity(FeedFrom)<=DonorFloor(FeedFrom)))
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
	Report(EStation::Engineering,FString::Printf(TEXT("Team two to %s."),*SystemName(System).ToLower()));
}
