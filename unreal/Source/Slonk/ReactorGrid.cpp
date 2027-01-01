// Rated operation sheds excess demand. Only an explicit captain's order
// can take the reactor or either EPS trunk above its continuous rating.
#include "ShipSystemsComponent.h"

namespace
{
	constexpr float BurstSeconds = 15.f;
	constexpr float CoolingSeconds = 40.f;
	constexpr float MaxInjection = .75f;
	constexpr float MaxOverload = 1.25f;
	constexpr int32 AirBus = int32(EShipSystem::LifeSupport);

	float Within(float Value)
	{
		return FMath::IsFinite(Value) ? FMath::Clamp(Value,0.f,1.f) : 0.f;
	}
}

void UShipSystemsComponent::RestoreGrid(const FGridCondition& Saved)
{
	Grid.Reactor=Within(Saved.Reactor);
	Grid.Port=Within(Saved.Port);
	Grid.Starboard=Within(Saved.Starboard);
	Grid.Coolant=FMath::Clamp(Saved.Coolant,0,FGridCondition{}.Coolant);
	Jumper=EShipSystem::Count;
	Grid.Heat=FMath::IsFinite(Saved.Heat) ? Within(Saved.Heat) : 1.f;
	Pushed=EShipSystem::Count;
	ReactorTold=DamageStep(Grid.Reactor);
	UpdatePower(0.f);
}

void UShipSystemsComponent::SupplyGrid()
{
	float Demand[2]={};
	for (int32 I=0; I<Systems.Num(); ++I)
	{
		Local[I]=FeedCapacity(EShipSystem(I));
		if (Jumper==EShipSystem(I))
		{
			// The temporary cable bypasses the branch, never the regulator or trunk.
			Local[I]=FMath::Min(.5f,2.f*Systems[I].Integrity);
		}
		Demand[Lines[I].Active]+=Local[I];
	}

	// Protect the first 75% of life support wherever the remaining
	// capacity and its selected line permit. Never create missing power.
	auto Limit=[&](int32 Side,float Need,float Rating)
	{
		if (Need<=Rating) { return; }
		const float Keep=Side<0 || Lines[AirBus].Active==Side ? FMath::Min3(.75f,Local[AirBus],Rating) : 0.f;
		const float Scale=(Rating-Keep)/(Need-Keep);
		for (int32 I=0; I<Systems.Num(); ++I)
		{
			if (Side>=0 && Lines[I].Active!=Side) { continue; }
			const float Held=I==AirBus ? Keep : 0.f;
			Local[I]=Held+(Local[I]-Held)*Scale;
		}
	};
	for (int32 Side=0; Side<2; ++Side) { Limit(Side,Demand[Side],TrunkRating(Side)); }
	const float Total=FMath::Min(Demand[0],TrunkRating(0))+FMath::Min(Demand[1],TrunkRating(1));
	Limit(-1,Total,ReactorRating());
	Draw[0]=Draw[1]=0.f;
	for (int32 I=0; I<Systems.Num(); ++I)
	{
		Systems[I].Power=Local[I];
		Draw[Lines[I].Active]+=Local[I];
	}
	const bool bShedding=Demand[0]+Demand[1]>Output()+.001f;
	if (bShedding && !bLimited)
	{
		Report(EStation::Engineering,TEXT("Grid at its limit. Reducing loads, life support first in priority."),FLinearColor(.75f,.9f,1.f),EReportGrade::Warning);
	}
	bLimited=bShedding;
}

float UShipSystemsComponent::PushRoom(EShipSystem System) const
{
	const int32 Side=Conduits(System).Active;
	// The extra current must physically pass through the selected branch.
	const float Path=FeedCapacity(System);
	if (Path<.5f) { return 0.f; }
	return FMath::Max(0.f,FMath::Min3(MaxInjection*Path,ReactorRating()*MaxOverload-Output(),
		TrunkRating(Side)*MaxOverload-Draw[Side]));
}

FString UShipSystemsComponent::CheckOverdrive(EShipSystem System) const
{
	if (System>=EShipSystem::Count) { return TEXT("Which system, Captain?"); }
	if (Pushed!=EShipSystem::Count) { return TEXT("End the current overdrive first, Captain."); }
	if (System==Jumper) { return TEXT("The bypass cannot carry overdrive current."); }
	if (Grid.Heat>=.8f) { return TEXT("Too hot. Wait for the grid to cool below 80 percent."); }
	if (bCrippled || PushRoom(System)<.1f) { return TEXT("Insufficient capacity. Repair or reroute the feed first."); }
	return {};
}

bool UShipSystemsComponent::BeginOverdrive(EShipSystem System,float Roll)
{
	if (!CheckOverdrive(System).IsEmpty() || !FMath::IsFinite(Roll)) { return false; }
	Burst=FCommandDecision{};
	Burst.Load=System;
	Burst.bUnderFire=IsUnderFire();
	Burst.bRescue=OnRescueCourse(System);
	Burst.bFed=FeedTo==System;
	Pushed=System;
	bWarnedHot=false;
	// One exponential hazard threshold per run. A zero/one roll also lets
	// automation cover a certain trip and a full run without flaky tests.
	ExposureLeft=-FMath::Loge(FMath::Clamp(1.f-Roll,1.e-7f,1.f));
	UpdatePower(0.f);
	Report(EStation::Engineering,LimitStatus(),FLinearColor(1.f,.6f,.22f));
	return true;
}

void UShipSystemsComponent::StopOverdrive()
{
	FinishBurst(EShipOrderResult::Secured);
	UpdatePower(0.f);
	Report(EStation::Engineering,TEXT("Overdrive off. Safety limits restored."));
}

void UShipSystemsComponent::DrawExtra()
{
	AddedPower=0.f;
	if (Pushed==EShipSystem::Count) { return; }
	auto& Load=Systems[int32(Pushed)];
	AddedPower=FMath::Min(PushRoom(Pushed),2.f-Load.Power);
	if (bCrippled || AddedPower<.1f)
	{
		AddedPower=0.f;
		FinishBurst(EShipOrderResult::SupplyLost);
		Report(EStation::Engineering,TEXT("Feed compromised. Overdrive cut out."),FLinearColor(.75f,.9f,1.f),EReportGrade::Urgent);
		return;
	}
	Load.Power+=AddedPower;
	Draw[Conduits(Pushed).Active]+=AddedPower;
}

float UShipSystemsComponent::StressRate() const
{
	const int32 Side=Conduits(Pushed).Active;
	const float Peak=FMath::Max(Output()/ReactorRating(),Draw[Side]/TrunkRating(Side));
	const float Weak=1.f-FMath::Min3(Grid.Reactor,Side==0 ? Grid.Port : Grid.Starboard,FeedCapacity(Pushed));
	return .002f + .04f*FMath::Max(0.f,Peak-1.f) + .04f*Weak;
}

float UShipSystemsComponent::Exposure(float Seconds) const
{
	// Integrate the quadratic heat term instead of making a random check
	// each frame. The displayed odds use this same integral.
	const float A=Grid.Heat;
	const float B=A+Seconds/BurstSeconds;
	return Seconds*(StressRate()+.02f*(A*A+A*B+B*B));
}

float UShipSystemsComponent::TripChance() const
{
	if (Pushed==EShipSystem::Count) { return 0.f; }
	return 1.f-FMath::Exp(-Exposure((1.f-Grid.Heat)*BurstSeconds));
}

void UShipSystemsComponent::TickGrid(float DeltaTime,float Sim)
{
	// Maintenance uses ship time. Heat follows the captain's clock so
	// accelerated travel doesn't consume the entire window in a frame.
	if (Grid.Reactor<1.f || Grid.Port<1.f || Grid.Starboard<1.f)
	{
		float Work=Sim*RepairPerSecond*.5f*CrewFactor()*(Stores.SpareParts>0.f ? 1.f : .25f);
		for (float* Part : {&Grid.Reactor,&Grid.Port,&Grid.Starboard})
		{
			const float Used=FMath::Min(1.f-*Part,Work);
			*Part+=Used;
			Work-=Used;
			Stores.SpareParts=FMath::Max(0.f,Stores.SpareParts-.12f*Used);
		}
		ReactorTold=FMath::Min(ReactorTold,DamageStep(Grid.Reactor-.1f));
	}
	if (Pushed==EShipSystem::Count)
	{
		Grid.Heat=FMath::Max(0.f,Grid.Heat-DeltaTime/CoolingSeconds);
		return;
	}
	if (DeltaTime<=0.f) { return; }
	const float Step=FMath::Min(DeltaTime,(1.f-Grid.Heat)*BurstSeconds);
	Burst.Seconds+=Step;
	Burst.bUnderFire |= IsUnderFire();
	ExposureLeft-=Exposure(Step);
	Grid.Heat=FMath::Min(1.f,Grid.Heat+Step/BurstSeconds);
	if (ExposureLeft<=0.f)
	{
		const EShipSystem Failed=Pushed;
		auto& Pair=Lines[int32(Failed)];
		const int32 Side=Pair.Active;
		FinishBurst(EShipOrderResult::Trip);
		Grid.Heat=1.f;
		// Isolate the failed branch. Damage propagates upstream once,
		// leaving other loads to share the derated trunk and reactor.
		Pair.Health[Side]=0.f;
		Pair.Active=Pair.BestSide();
		if (Pair.Active!=Side) { Moved^=uint8(1u<<int32(Failed)); }
		float& Trunk=Side==0 ? Grid.Port : Grid.Starboard;
		Trunk=FMath::Max(0.f,Trunk-.45f);
		Grid.Reactor=FMath::Max(0.f,Grid.Reactor-.12f);
		AssignTeams();
		Report(EStation::Engineering,FString::Printf(TEXT("%s overload! %s line isolated. %s Reactor and trunk damaged."),
			*SystemName(Failed),Side==0 ? TEXT("Port") : TEXT("Starboard"),
			Pair.Active==Side ? TEXT("No backup.") : TEXT("Backup selected.")),FLinearColor(1.f,.26f,.15f),EReportGrade::Urgent);
	}
	else if (Grid.Heat>=1.f-1.e-5f)
	{
		FinishBurst(EShipOrderResult::ThermalStop);
		Grid.Heat=1.f;
		Report(EStation::Engineering,TEXT("Thermal limit. Overdrive ended safely."));
	}
	else if (!bWarnedHot && Grid.Heat>=.6f)
	{
		bWarnedHot=true;
		Report(EStation::Engineering,EngineeringAdvice(),FLinearColor(1.f,.6f,.22f),EReportGrade::Warning);
	}
}

float UShipSystemsComponent::HailScale() const
{
	return 1.f+FMath::Max(0.f,GetSystem(EShipSystem::Sensors).Power-1.f)*GetSystem(EShipSystem::Sensors).Integrity;
}

FString UShipSystemsComponent::LimitStatus() const
{
	if (Pushed==EShipSystem::Count)
	{
		const TCHAR* State=bLimited ? TEXT("Load shedding") : Grid.Heat>=.8f ? TEXT("Cooling") : TEXT("Protected");
		return FString::Printf(TEXT("%s   /   Heat %.0f%%"),State,100.f*Grid.Heat);
	}
	const FString Name=Pushed==EShipSystem::Sensors ? FString(TEXT("Sensors / comms")) : SystemName(Pushed);
	return FString::Printf(TEXT("%s   %.1fs   /   Heat %.0f%%   /   Trip risk %.0f%%"),
		*Name,BurstSeconds*(1.f-Grid.Heat),100.f*Grid.Heat,100.f*TripChance());
}

FString UShipSystemsComponent::ReactorReport() const
{
	return FString::Printf(TEXT("Reactor %.0f%% of rating. Port %.0f%%. Starboard %.0f%%. %s"),
		100.f*Output()/FMath::Max(.001f,ReactorRating()),100.f*Draw[0]/FMath::Max(.001f,TrunkRating(0)),
		100.f*Draw[1]/FMath::Max(.001f,TrunkRating(1)),*LimitStatus());
}
