#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "SlonkHelmStage.h"
#include "../Orders.h"
#include "../WarpDriveComponent.h"
#include "../StarshipWeaponsComponent.h"
#include "../Fleet.h"
#include "Kismet/GameplayStatics.h"
#include "../HullScarComponent.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkEngineeringPowerTest,"Slonk.Engineering.Power",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FSlonkEngineeringPowerTest::RunTest(const FString&)
{
	using namespace SlonkOrders;
	using E = EShipSystem;
	SlonkTest::FHelmStage M(TEXT("SlonkPower"),1.f);
	auto& Y=*M.Us->Systems;
	Y.RepairPerSecond=0.f;
	auto Power=[&](E Bus) { return Y.GetSystem(Bus).Power; };
	auto Command=[&](const TCHAR* Words)
	{
		FOrder Order;
		return Read(*M.Us,Words,Order) && Give(*M.Us,Order,false);
	};
	for (int32 A=0; A<int32(E::Count); ++A)
	{
		for (int32 B=0; B<int32(E::Count); ++B)
		{
			FOrder O(TEXT("power.route"),nullptr,A,B), Back;
			TestTrue(TEXT("both systems survive round trip"),Read(*M.Us,Say(*M.Us,O),Back) && Back==O);
			TestEqual(TEXT("only distinct buses"),Why(*M.Us,O).IsEmpty(),A!=B);
			if (A==B) { continue; }
			TestTrue(TEXT("manual transfer"),Give(*M.Us,O,false));
			float Sum=0.f;
			for (int32 I=0; I<int32(E::Count); ++I)
			{
				Sum+=Power(E(I));
				if (I!=A && I!=B) { TestEqual(TEXT("third system unchanged"),Power(E(I)),1.f); }
			}
			TestEqual(TEXT("no free power"),Sum,float(E::Count));
			TestTrue(TEXT("life support floor"),Power(E::LifeSupport)>=.75f);
		}
	}
	TestTrue(TEXT("weapons alias draws from phasers"),Command(TEXT("Divert power from weapons to shields")) &&
		Y.Donor()==E::Phasers && Power(E::Phasers)==.5f && Power(E::Shields)==1.5f);
	Y.BalancePower();
	Y.DevSetIntegrity(E::Shields,.2f);
	TestTrue(TEXT("local feed damaged"),FMath::IsNearlyEqual(Power(E::Shields),.4f));
	TestTrue(TEXT("named source"),Command(TEXT("Transfer power from phasers to shields")));
	TestTrue(TEXT("bypass"),FMath::IsNearlyEqual(Power(E::Shields),.9f) && Power(E::Phasers)==.5f);
	TestFalse(TEXT("no self transfer"),Command(TEXT("Transfer power from shields to shields")));
	TestTrue(TEXT("invalid order preserves route"),Y.Donor()==E::Phasers);
	Y.DevSetIntegrity(E::Phasers,.1f);
	TestTrue(TEXT("loss of donor drops tie"),Y.Donor()==E::Count && FMath::IsNearlyEqual(Power(E::Shields),.4f));
	TestFalse(TEXT("refuse insufficient source"),Command(TEXT("Transfer power from phasers to shields")));
	TestTrue(TEXT("battery engages"),Command(TEXT("Emergency power to shields")));
	// Sim clamps long frames. Advance the same clock as the game.
	auto Advance=[&](int32 Seconds)
	{
		for (int32 I=0; I<Seconds*20; ++I) { Y.TickComponent(.05f,LEVELTICK_All,nullptr); }
	};
	Advance(15);
	TestTrue(TEXT("half discharge"),FMath::IsNearlyEqual(Y.ReserveCharge(),.5f,1.e-4f) && FMath::IsNearlyEqual(Power(E::Shields),.9f));
	FHullDamage Save;
	UHullScarComponent::Capture(M.Us,Save);
	SlonkTest::FMeeting Reload(TEXT("SlonkRecharge"));
	UHullScarComponent::Restore(Reload.Us,Save);
	TestTrue(TEXT("charge survives, live routing does not"),FMath::IsNearlyEqual(Reload.Us->Systems->ReserveCharge(),.5f,1.e-4f) &&
		Reload.Us->Systems->EmergencyLoad()==E::Count);
	// An empty battery begins recharging on the next quiet frame.
	for (int32 I=0; I<320 && Y.EmergencyLoad()!=E::Count; ++I) { Y.TickComponent(.05f,LEVELTICK_All,nullptr); }
	TestTrue(TEXT("empty battery disconnects"),Y.EmergencyLoad()==E::Count && Y.ReserveCharge()==0.f);
	TestFalse(TEXT("empty battery cannot engage"),Command(TEXT("Auxiliary power to shields")));
	Advance(60);
	TestTrue(TEXT("quiet recharge"),FMath::IsNearlyEqual(Y.ReserveCharge(),.5f,1.e-4f));
	const float QuietCharge=Y.ReserveCharge();
	Y.MarkHit(FVector::ZeroVector,0,false);
	Advance(1);
	TestEqual(TEXT("no recharge under fire"),Y.ReserveCharge(),QuietCharge);
	TestTrue(TEXT("named route with emergency boost"),Command(TEXT("Reroute power to shields from sensors")) &&
		Command(TEXT("Emergency power to shields")) && FMath::IsNearlyEqual(Power(E::Shields),1.4f));
	Y.DevSetIntegrity(E::Shields,.5f);
	TestTrue(TEXT("local recovery disconnects unneeded battery"),Y.EmergencyLoad()==E::Count && Power(E::Shields)==1.5f);
	TestFalse(TEXT("cannot attach at maximum"),Command(TEXT("Emergency power to shields")));
	Y.DevSetIntegrity(E::Shields,0.f);
	TestFalse(TEXT("no resurrection by battery"),Command(TEXT("Emergency power to shields")));
	TestFalse(TEXT("no resurrection by feed"),Command(TEXT("Transfer power from sensors to shields")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkTeamsTest,"Slonk.Engineering.Teams",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FSlonkTeamsTest::RunTest(const FString&)
{
	using E=EShipSystem;
	SlonkTest::FHelmStage M(TEXT("SlonkTeams"),1.f);
	auto& Y=*M.Us->Systems;
	Y.BuildCompartments();
	Y.DevSetIntegrity(E::Warp,.2f);
	Y.DevSetIntegrity(E::Impulse,.2f);
	Y.DevSetIntegrity(E::Sensors,.2f);
	SlonkOrders::Hear(*M.Us,TEXT("Send repair team one to sensors and send repair team two to warp drive"));
	TestTrue(TEXT("a report in the same frame sees both jobs"),Y.WorkingTeam(E::Sensors)==1 && Y.WorkingTeam(E::Warp)==2);
	Y.TickComponent(1.f,LEVELTICK_All,nullptr);
	TestTrue(TEXT("teams have different jobs"),Y.WorkingTeam(E::Sensors)==1 && Y.WorkingTeam(E::Warp)==2 && !Y.WorkingTeam(E::Impulse));
	TestTrue(TEXT("travelling teams do not repair remotely"),Y.TeamETA(1)>0.f && Y.TeamETA(2)>0.f &&
		!Y.GetSystem(E::Sensors).bRepairing && Y.GetSystem(E::Sensors).Integrity==.2f && Y.GetStores().SpareParts==1.f);
	SlonkOrders::Hear(*M.Us,TEXT("Repair report"));
	TestTrue(TEXT("reports ETA while en route"),Y.GetLog().Last().Text.Contains(TEXT("ETA")));
	for (int32 I=0; I<1200 && (Y.TeamETA(1)>0.f || Y.TeamETA(2)>0.f); ++I) { Y.TickComponent(.05f,LEVELTICK_All,nullptr); }
	const float Sensors=Y.GetSystem(E::Sensors).Integrity, Warp=Y.GetSystem(E::Warp).Integrity;
	for (int32 I=0; I<40; ++I) { Y.TickComponent(.05f,LEVELTICK_All,nullptr); }
	TestTrue(TEXT("rates after arrival"),Y.GetSystem(E::Sensors).Integrity-Sensors>Y.GetSystem(E::Warp).Integrity-Warp &&
		Y.GetSystem(E::Warp).Integrity>Warp && Y.GetSystem(E::Impulse).Integrity==.2f && Y.GetStores().SpareParts<1.f);
	Y.SetRepairPriority(E::Warp);
	TestTrue(TEXT("reassignment swaps teams"),Y.SecondPriority()==E::Sensors);
	Y.DevSetIntegrity(E::Warp,1.f);
	Y.TickComponent(1.f,LEVELTICK_All,nullptr);
	TestTrue(TEXT("idle team aids remaining system"),Y.WorkingTeam(E::Impulse)==1 && Y.WorkingTeam(E::Sensors)==2);
	SlonkOrders::Hear(*M.Us,TEXT("Automatic repairs"));
	TestTrue(TEXT("chief takes both teams"),Y.GetRepairPriority()==E::Count && Y.SecondPriority()==E::Count);
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkConduitTest,"Slonk.Engineering.Conduits",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FSlonkConduitTest::RunTest(const FString&)
{
	using namespace SlonkOrders;
	using E=EShipSystem;
	SlonkTest::FHelmStage M(TEXT("SlonkConduits"),1.f);
	auto& Y=*M.Us->Systems;
	Y.BuildCompartments();
	auto Command=[&](const TCHAR* Words)
	{
		FOrder O;
		return Read(*M.Us,Words,O) && Give(*M.Us,O,false);
	};
	for (int32 I=0; I<int32(E::Count); ++I)
	{
		for (const TCHAR* Id : {TEXT("power.port"),TEXT("power.starboard")})
		{
			FOrder O(Id,nullptr,I), Back;
			TestTrue(TEXT("side and load survive round trip"),Read(*M.Us,Say(*M.Us,O),Back) && Back==O);
		}
	}
	auto Power=[&]() { return Y.GetSystem(E::Shields).Power; };
	Y.DamageConduit(E::Shields,0,1.f);
	TestTrue(TEXT("severed line, sound machinery"),Power()==0.f && Y.GetSystem(E::Shields).Integrity==1.f &&
		Y.Effectiveness(E::Shields)==0.f && Y.WorkingTeam(E::Shields)!=0);
	TestTrue(TEXT("reroute by voice"),Command(TEXT("Switch shields to starboard")) && Power()==1.f);
	TestFalse(TEXT("refuse cut line"),Command(TEXT("Switch shields to port")));
	TestTrue(TEXT("keep working route"),Power()==1.f && Y.Conduits(E::Shields).Active==1);
	Y.DamageConduit(E::Shields,1,1.f);
	TestTrue(TEXT("downstream tie bypasses two breaks"),Command(TEXT("Transfer power from phasers to shields")) && Power()==.5f);
	TestTrue(TEXT("independent emergency injection"),Command(TEXT("Emergency power to shields")) && Power()==1.f);
	Y.DamageConduit(E::Phasers,1,1.f);
	TestTrue(TEXT("broken donor opens tie only"),Power()==.5f && Y.Donor()==E::Count);
	Y.DamageConduit(E::Warp,1,.8f);
	Y.DamageConduit(E::Sensors,1,.4f);
	TestTrue(TEXT("reroute together"),Command(TEXT("Reroute power around damaged conduits")) &&
		Y.Conduits(E::Warp).Active==0 && Y.Conduits(E::Sensors).Active==0 && Y.Conduits(E::Phasers).Active==0);
	TestTrue(TEXT("isolated load still on battery"),Power()==.5f && Y.EmergencyLoad()==E::Shields);
	TestTrue(TEXT("casualties"),Command(TEXT("Conduit report")) && Y.GetLog().Last().Text.Contains(TEXT("Shields")));
	auto* Save=NewObject<USlonkFleetSaveGame>();
	UHullScarComponent::Capture(M.Us,Save->FlagshipDamage);
	TArray<uint8> Bytes;
	if (!TestTrue(TEXT("serialize fleet"),UGameplayStatics::SaveGameToMemory(Save,Bytes))) { return false; }
	auto* Loaded=Cast<USlonkFleetSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes));
	if (!TestNotNull(TEXT("reload fleet"),Loaded)) { return false; }
	SlonkTest::FMeeting Reload(TEXT("SlonkConduitsAgain"));
	UHullScarComponent::Restore(Reload.Us,Loaded->FlagshipDamage);
	auto& Copy=*Reload.Us->Systems;
	TestEqual(TEXT("isolated shields without battery"),Copy.GetSystem(E::Shields).Power,0.f);
	TestTrue(TEXT("emergency feed disconnected"),Copy.EmergencyLoad()==E::Count);
	for (int32 I=0; I<int32(E::Count); ++I)
	{
		const auto& Source=Y.Conduits(E(I));
		const auto& Restored=Copy.Conduits(E(I));
		TestEqual(TEXT("saved breaker"),Restored.Active,Source.Active);
		TestTrue(TEXT("port health unchanged"),Restored.Health[0]==Source.Health[0]);
		TestTrue(TEXT("starboard health unchanged"),Restored.Health[1]==Source.Health[1]);
	}
	Copy.RestoreDamage(false,{});
	Copy.RestoreConduits({},0);
	TestTrue(TEXT("old save defaults to both lines intact"),Copy.Conduits(E::Shields).Worst()==1.f &&
		Copy.Conduits(E::Warp).Active==1);
	TestTrue(TEXT("dispatch to line by voice"),Command(TEXT("Repair shield conduits")) && Y.WorkingTeam(E::Shields)==1);
	Y.RepairPerSecond=1.f;
	for (int32 I=0; I<1200 && Y.TeamETA(1)>0.f; ++I) { Y.TickComponent(.05f,LEVELTICK_All,nullptr); }
	Y.TickComponent(.05f,LEVELTICK_All,nullptr);
	TestTrue(TEXT("crew repairs selected line first, consumes parts"),Y.Conduits(E::Shields).Health[1]>0.f &&
		Y.Conduits(E::Shields).Health[0]==0.f && Y.GetStores().SpareParts<1.f);
	for (int32 I=0; I<60; ++I) { Y.TickComponent(.05f,LEVELTICK_All,nullptr); }
	TestTrue(TEXT("standby line repaired too"),Y.Conduits(E::Shields).Worst()==1.f && !Y.WorkingTeam(E::Shields));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkConduitHitTest,"Slonk.Engineering.ConduitHit",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FSlonkConduitHitTest::RunTest(const FString&)
{
	using E=EShipSystem;
	SlonkTest::FMeeting M(TEXT("SlonkLineHit"));
	auto& Y=*M.Us->Systems;
	Y.BuildCompartments();
	for (const auto& K : Y.GetCompartments())
	{
		if (K.System!=E::Warp || K.Center.Y>=0.) { continue; }
		Y.OnHitAt(10.f,0.f,K.Center,FVector::ZeroVector);
		TestTrue(TEXT("absorbed hit never crosses shields"),Y.Conduits(E::Warp).Worst()==1.f);
		Y.OnHitAt(10.f,10.f,K.Center,FVector::ZeroVector);
		TestTrue(TEXT("port nacelle hit damages port feed"),Y.Conduits(E::Warp).Health[0]<1.f &&
			Y.Conduits(E::Warp).Health[1]==1.f && Y.GetSystem(E::Warp).Power==1.f);
		FVector Other=K.Center;
		Other.Y=-Other.Y;
		Y.OnHitAt(10.f,10.f,Other,FVector::ZeroVector);
		TestTrue(TEXT("opposite strike reaches live feed"),Y.Conduits(E::Warp).Health[1]<1.f && Y.GetSystem(E::Warp).Power<1.f);
		return true;
	}
	AddError(TEXT("No port nacelle on the refit map"));
	return false;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkGridLimitsTest,"Slonk.Engineering.SharedGrid",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FSlonkGridLimitsTest::RunTest(const FString&)
{
	using E=EShipSystem;
	SlonkTest::FHelmStage M(TEXT("SlonkGrid"),1.f);
	auto& Y=*M.Us->Systems;
	Y.RepairPerSecond=0.f;
	TestEqual(TEXT("nominal demand"),Y.Output(),7.f);
	// Close five loads onto the port trunk. Protect breathing air and share the reduction.
	Y.SwitchConduit(E::Warp,0);
	TestTrue(TEXT("port rated limit"),FMath::IsNearlyEqual(Y.TrunkDraw(0),Y.TrunkRating(0),1.e-4f));
	TestTrue(TEXT("local shedding"),Y.GetSystem(E::Shields).Power<1.f && Y.GetSystem(E::Phasers).Power==1.f &&
		Y.GetSystem(E::LifeSupport).Power>=.75f);
	FGridCondition Damaged;
	Damaged.Reactor=.45f;
	Damaged.Port=.6f;
	Y.RestoreGrid(Damaged);
	TestTrue(TEXT("capacity conservation"),Y.Output()<=Y.ReactorRating()+.0001f && Y.TrunkDraw(0)<=Y.TrunkRating(0)+.0001f);
	TestTrue(TEXT("protected air under both constraints"),Y.GetSystem(E::LifeSupport).Power>=.75f);
	float Total=0.f;
	for (int32 I=0; I<int32(E::Count); ++I) { Total+=Y.GetSystem(E(I)).Power; }
	TestTrue(TEXT("accounted draw"),FMath::IsNearlyEqual(Total,Y.Output(),.0001f));
	for (int32 I=0; I<60; ++I) { Y.TickComponent(.1f,LEVELTICK_All,nullptr); }
	TestTrue(TEXT("ordinary brownout cannot cause overdrive faults"),Y.GridState().Heat==0.f && Y.GridState().Reactor==.45f);
	Damaged.Reactor=0.f;
	Y.RestoreGrid(Damaged);
	TestTrue(TEXT("loss of generation"),Y.Output()==0.f && !Y.BeginOverdrive(E::Shields,1.f));
	TestTrue(TEXT("battery downstream"),Y.UseReserve(E::LifeSupport) && Y.GetSystem(E::LifeSupport).Power==.5f && Y.Output()==0.f);
	Y.RestoreDamage(false,{});
	Y.BuildCompartments();
	for (const auto& Bay : Y.GetCompartments())
	{
		if (Bay.Name!=TEXT("Reactor")) { continue; }
		Y.OnHitAt(20.f,0.f,Bay.Center,FVector::ZeroVector);
		TestEqual(TEXT("shields stop reactor damage"),Y.GridState().Reactor,1.f);
		Y.OnHitAt(20.f,20.f,Bay.Center,FVector::ZeroVector);
		TestTrue(TEXT("penetration derates reactor and local trunk"),Y.GridState().Reactor<1.f && Y.GridState().Port<1.f);
		return true;
	}
	AddError(TEXT("missing reactor"));
	return false;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkOverdriveTest,"Slonk.Engineering.Overdrive",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FSlonkOverdriveTest::RunTest(const FString&)
{
	using E=EShipSystem;
	using namespace SlonkOrders;
	SlonkTest::FHelmStage M(TEXT("SlonkOverdrive"),1.f);
	auto& Y=*M.Us->Systems;
	Y.RepairPerSecond=0.f;
	auto Tick=[&](float Dt) { Y.TickComponent(Dt,LEVELTICK_All,nullptr); };
	Tick(0.f);
	const float Normal=M.Us->MaxShieldStrength;
	TestTrue(TEXT("opt in"),Y.BeginOverdrive(E::Shields,1.f));
	TestTrue(TEXT("rated power exceeded"),Y.Output()>Y.ReactorRating() && Y.TrunkDraw(0)>Y.TrunkRating(0));
	TestFalse(TEXT("no reset or stacking"),Y.BeginOverdrive(E::Phasers,1.f));
	TestTrue(TEXT("explicit start carries increased voice scrutiny"),IsGrave(FOrder(TEXT("power.push"))) && !IsGrave(FOrder(TEXT("power.safe"))));
	const float Chance=Y.TripChance();
	TestTrue(TEXT("bounded forecast"),Chance>.1f && Chance<.6f);
	Tick(.05f);
	TestTrue(TEXT("real grid output rises"),M.Us->MaxShieldStrength>Normal*1.4f);
	for (int32 I=1; I<300; ++I) { Tick(.05f); }
	TestTrue(TEXT("thermal shutdown"),Y.PushedSystem()==E::Count && Y.GridState().Heat>.99f &&
		M.Us->MaxShieldStrength==Normal && !Y.BeginOverdrive(E::Shields,1.f));
	for (int32 I=0; I<410; ++I) { Tick(.1f); }
	auto* Drive=M.Us->WarpDrive.Get();
	const double Cruise=Drive->GetWarpSpeedForFactor(6.f);
	TestTrue(TEXT("cooled"),Y.BeginOverdrive(E::Warp,1.f));
	Tick(.02f);
	TestTrue(TEXT("cruise and inverse respond"),Drive->GetWarpSpeedForFactor(6.f)>1.29*Cruise &&
		FMath::IsNearlyEqual(Drive->GetFactorForSpeed(Drive->GetWarpSpeedForFactor(6.f)),6.,.001));
	Hear(*M.Us,TEXT("End overdrive"));
	Tick(.02f);
	TestTrue(TEXT("end restores travel speed"),Drive->GetWarpSpeedForFactor(6.f)==Cruise && Y.PushedSystem()==E::Count);
	auto* Friend=M.Add(EStarshipClass::Miranda,TEXT("Visitor"),FVector(4000.,0.,0.));
	auto Reach=[&]() { return UShipConductComponent::InHail(*M.Us).Contains(Friend->Conduct.Get()); };
	TestFalse(TEXT("outside normal hail"),Reach());
	Hear(*M.Us,TEXT("Overdrive communications"));
	TestTrue(TEXT("voice extends hailing range"),Y.PushedSystem()==E::Sensors && Reach());
	Hear(*M.Us,TEXT("Restore safe limits"));
	TestFalse(TEXT("range restored"),Reach());
	const float Beam=M.Us->Weapons->PhaserDamagePerSecond;
	Y.BeginOverdrive(E::Phasers,1.f);
	Tick(.05f);
	TestTrue(TEXT("phaser output"),M.Us->Weapons->PhaserDamagePerSecond>Beam*1.4f);
	Y.BalancePower();
	TestTrue(TEXT("balance cancels override"),Y.PushedSystem()==E::Count);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkGridTripTest,"Slonk.Engineering.GridTrip",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FSlonkGridTripTest::RunTest(const FString&)
{
	using E=EShipSystem;
	SlonkTest::FHelmStage M(TEXT("SlonkGridTrip"),1.f);
	auto& Y=*M.Us->Systems;
	Y.RepairPerSecond=0.f;
	// Both time steps should land on the same side of the integrated failure threshold.
	for (float Dt : {.05f,.25f})
	{
		for (float Offset : {-.005f,.005f})
		{
			Y.RestoreDamage(false,{});
			Y.BeginOverdrive(E::Shields,1.f);
			const float Roll=Y.TripChance()+Offset;
			Y.StopOverdrive();
			Y.BeginOverdrive(E::Shields,Roll);
			for (int32 I=0; I<FMath::RoundToInt(15.f/Dt); ++I) { Y.TickComponent(Dt,LEVELTICK_All,nullptr); }
			TestEqual(TEXT("integrated risk independent of frame rate"),Y.GridState().Reactor<1.f,Offset<0.f);
		}
	}
	Y.RestoreDamage(false,{});
	Y.BeginOverdrive(E::Phasers,0.f);
	Y.TickComponent(.05f,LEVELTICK_All,nullptr);
	TestTrue(TEXT("isolate line, transfer to backup"),Y.Conduits(E::Phasers).Health[1]==0.f && Y.Conduits(E::Phasers).Active==0);
	TestTrue(TEXT("cascade constrained"),Y.GridState().Starboard<1.f && Y.GridState().Reactor<1.f &&
		Y.GetSystem(E::Shields).Power<1.f && Y.PushedSystem()==E::Count && Y.Output()<=Y.ReactorRating()+.001f);
	FHullDamage Save;
	UHullScarComponent::Capture(M.Us,Save);
	SlonkTest::FMeeting Reload(TEXT("SlonkGridTripSave"));
	UHullScarComponent::Restore(Reload.Us,Save);
	auto& Z=*Reload.Us->Systems;
	TestTrue(TEXT("restart cannot clear heat or damage"),Z.GridState().Heat==1.f && Z.GridState().Starboard==Y.GridState().Starboard &&
		Z.GridState().Reactor==Y.GridState().Reactor && !Z.BeginOverdrive(E::Warp,1.f));
	Y.RepairPerSecond=1.f;
	Y.TickComponent(.1f,LEVELTICK_All,nullptr);
	TestTrue(TEXT("grid repairs draw on stores"),Y.GridState().Reactor>Z.GridState().Reactor && Y.GetStores().SpareParts<1.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkDispatchTest,"Slonk.Engineering.Dispatch",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FSlonkDispatchTest::RunTest(const FString&)
{
	using E=EShipSystem;
	SlonkTest::FHelmStage M(TEXT("Dispatch"),1.f);
	auto& Y=*M.Us->Systems;
	Y.BuildCompartments();
	Y.DevSetIntegrity(E::Sensors,.1f);
	Y.SetRepairPriority(E::Sensors);
	const float Start=Y.TeamETA(1);
	for (int32 I=0; I<100; ++I) { Y.TickComponent(.05f,LEVELTICK_All,nullptr); }
	Y.SetRepairPriority(E::Sensors);
	TestTrue(TEXT("repeating an order preserves progress"),Start>20.f && FMath::IsNearlyEqual(Y.TeamETA(1),Start-5.f,.005f));
	Y.DevSetIntegrity(E::Warp,.2f);
	Y.SetRepairPriority(E::Warp);
	TestTrue(TEXT("recall starts partway along original route"),Y.TeamETA(1)>1.f && Y.TeamETA(1)<Start);
	Y.RestoreDamage(false,{});
	for (auto& Bay : Y.MutableCompartments()) { if (Bay.Name==TEXT("Port nacelle")) { Bay.Damage=.8f; } }
	Y.DevSetIntegrity(E::Warp,.25f);
	Y.SetRepairPriority(E::Warp);
	TestTrue(TEXT("actual damaged space determines route"),Y.TeamStatus(1).Contains(TEXT("Port nacelle")) && Y.TeamETA(1)>Start);
	// Arrived and at work, they are not marched off because the other nacelle is struck harder.
	for (int32 I=0; I<4000 && Y.TeamETA(1)>0.f; ++I) { Y.TickComponent(.05f,LEVELTICK_All,nullptr); }
	for (auto& Bay : Y.MutableCompartments()) { if (Bay.Name==TEXT("Starboard nacelle")) { Bay.Damage=1.f; } }
	Y.TickComponent(.05f,LEVELTICK_All,nullptr);
	TestTrue(TEXT("a crew at work stays at it"),Y.TeamETA(1)==0.f && Y.TeamStatus(1).Contains(TEXT("Port nacelle")));
	// Both crews are out on the chief's own choice when the air fails: the lesser job waits.
	Y.RestoreDamage(false,{});
	Y.DevSetIntegrity(E::Phasers,.3f);
	Y.DevSetIntegrity(E::Sensors,.6f);
	Y.TickComponent(.05f,LEVELTICK_All,nullptr);
	TestTrue(TEXT("both are out"),Y.WorkingTeam(E::Phasers)==1 && Y.WorkingTeam(E::Sensors)==2);
	Y.DevSetIntegrity(E::LifeSupport,.2f);
	Y.TickComponent(.05f,LEVELTICK_All,nullptr);
	TestTrue(TEXT("the air interrupts the lesser job"),Y.WorkingTeam(E::Phasers)==1 && Y.WorkingTeam(E::LifeSupport)==2);
	Y.RestoreDamage(false,{});
	Y.DevSetIntegrity(E::Phasers,.3f);
	Y.DevSetIntegrity(E::Sensors,.6f);
	Y.SetRepairPriority(E::Phasers);
	Y.SetSecondPriority(E::Sensors);
	Y.DevSetIntegrity(E::LifeSupport,.2f);
	Y.TickComponent(.05f,LEVELTICK_All,nullptr);
	TestTrue(TEXT("the captain's orders stand"),Y.WorkingTeam(E::Phasers)==1 && Y.WorkingTeam(E::Sensors)==2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkBypassTest,"Slonk.Engineering.EmergencyBypass",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FSlonkBypassTest::RunTest(const FString&)
{
	using E=EShipSystem;
	SlonkTest::FHelmStage M(TEXT("Bypass"),1.f);
	auto& Y=*M.Us->Systems;
	Y.BuildCompartments();
	Y.DamageConduit(E::Shields,0,1.f);
	TestTrue(TEXT("recommend intact alternate first"),!Y.FitBypass(E::Shields) && Y.EngineeringAdvice().Contains(TEXT("starboard")));
	Y.DamageConduit(E::Shields,1,1.f);
	TestTrue(TEXT("recommend bypass"),Y.EngineeringAdvice().Contains(TEXT("bypass")));
	const float Before=Y.Output();
	SlonkOrders::Hear(*M.Us,TEXT("Emergency bypass to shields"));
	TestTrue(TEXT("trunk carries bypass even with both branches out"),Y.BypassLoad()==E::Shields &&
		Y.Output()==Before+.5f && Y.GetSystem(E::Shields).Power==.5f && Y.Conduits(E::Shields).Worst()==0.f);
	TestTrue(TEXT("report identifies temporary supply"),Y.PowerReport().Contains(TEXT("Shields bypass")) &&
		!Y.PowerReport().Contains(TEXT("Local feeds")));
	TestFalse(TEXT("no overdrive on the jumper"),Y.BeginOverdrive(E::Shields,1.f));
	Y.DamageConduit(E::Sensors,0,1.f);
	Y.DamageConduit(E::Sensors,1,1.f);
	TestTrue(TEXT("the advice is about what was hit"),Y.GetLog().Last().Text.Contains(TEXT("Sensors")) && Y.GetLog().Last().Text.Contains(TEXT("emergency power to sensors")));
	TestFalse(TEXT("one portable cable"),Y.FitBypass(E::Sensors));
	Y.UseReserve(E::LifeSupport);
	Y.DamageConduit(E::Warp,0,1.f);
	Y.DamageConduit(E::Warp,1,1.f);
	TestTrue(TEXT("the battery stays on the air, and a dead line is not in service"),Y.GetLog().Last().Text.Contains(TEXT("Both lines severed")) &&
		Y.GetLog().Last().Grade==EReportGrade::Urgent && Y.GetLog().Last(1).Grade==EReportGrade::Warning &&
		!Y.EngineeringAdvice().Contains(TEXT("emergency power")));
	Y.SecureReserve();
	SlonkOrders::Hear(*M.Us,TEXT("Disconnect bypass"));
	TestTrue(TEXT("disconnect restores cut"),Y.GetSystem(E::Shields).Power==0.f);
	TestFalse(TEXT("no cable, nothing to disconnect"),SlonkOrders::Why(*M.Us,SlonkOrders::FOrder(TEXT("power.unhook"))).IsEmpty());
	Y.FitBypass(E::Shields);
	Y.RepairPerSecond=1.f;
	for (int32 I=0; I<1200 && Y.BypassLoad()==E::Shields; ++I) { Y.TickComponent(.05f,LEVELTICK_All,nullptr); }
	TestTrue(TEXT("automatic removal when repaired"),Y.BypassLoad()==E::Count && Y.GetSystem(E::Shields).Power>=.5f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkAdviceTest,"Slonk.Engineering.BlackoutAdvice",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FSlonkAdviceTest::RunTest(const FString&)
{
	using E=EShipSystem;
	SlonkTest::FHelmStage M(TEXT("GridAdvice"),1.f);
	auto& Y=*M.Us->Systems;
	FGridCondition Blackout;
	Blackout.Port=0.f;
	Y.RestoreGrid(Blackout);
	TestTrue(TEXT("healthy branch on dead trunk"),Y.EngineeringAdvice().Contains(TEXT("Switch life support to starboard")));
	Y.DamageConduit(E::LifeSupport,0,1.f);
	Blackout.Reactor=0.f;
	Y.RestoreGrid(Blackout);
	TestTrue(TEXT("no generation needs the battery"),Y.EngineeringAdvice().Contains(TEXT("emergency power to life support")));
	Y.UseReserve(E::LifeSupport);
	TestTrue(TEXT("preserve the live battery feed"),Y.EngineeringAdvice().Contains(TEXT("Keep life support")));
	{
		// Enough for every system to get by on, and the battery on the air: it is not offered to another.
		FGridCondition Weak;
		Weak.Reactor=.8f;
		Y.RestoreDamage(false,{});
		Y.RestoreGrid(Weak);
		TestTrue(TEXT("the battery is offered"),Y.EngineeringAdvice().Contains(TEXT("Use the battery")));
		Y.UseReserve(E::LifeSupport);
		TestTrue(TEXT("unless the air is on it"),Y.EngineeringAdvice().Contains(TEXT("Reactor at capacity")) && !Y.EngineeringAdvice().Contains(TEXT("battery")));
	}
	Y.RestoreDamage(false,{},0.f);
	Y.RestoreGrid(Blackout);
	TestTrue(TEXT("exhausted reserve"),Y.EngineeringAdvice().Contains(TEXT("battery empty")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkCoolantTest,"Slonk.Engineering.Coolant",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FSlonkCoolantTest::RunTest(const FString&)
{
	using E=EShipSystem;
	SlonkTest::FHelmStage M(TEXT("Coolant"),1.f);
	auto& Y=*M.Us->Systems;
	TestFalse(TEXT("no waste on cold grid"),Y.FlushCoolant());
	Y.BeginOverdrive(E::Warp,1.f);
	const int32 Initial=Y.GetLogRevision();
	for (int32 I=0; I<200; ++I) { Y.TickComponent(.05f,LEVELTICK_All,nullptr); }
	TestTrue(TEXT("one warning per burst"),Y.GetLogRevision()==Initial+1 && Y.GetLog().Last().Text.Contains(TEXT("End overdrive")));
	const float Hot=Y.GridState().Heat;
	SlonkOrders::Hear(*M.Us,TEXT("Flush coolant"));
	TestTrue(TEXT("voice flush stops override"),Y.GridState().Coolant==3 && Y.PushedSystem()==E::Count &&
		FMath::IsNearlyEqual(Y.GridState().Heat,Hot-.35f));
	auto* Save=NewObject<USlonkFleetSaveGame>();
	UHullScarComponent::Capture(M.Us,Save->FlagshipDamage);
	TArray<uint8> Bytes;
	if (!TestTrue(TEXT("serialize"),UGameplayStatics::SaveGameToMemory(Save,Bytes))) { return false; }
	auto* ReadBack=Cast<USlonkFleetSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes));
	if (!TestNotNull(TEXT("load"),ReadBack)) { return false; }
	Y.RestoreDamage(false,{});
	UHullScarComponent::Restore(M.Us,ReadBack->FlagshipDamage);
	TestEqual(TEXT("coolant persists"),Y.GridState().Coolant,3);
	for (int32 I=0; I<3; ++I)
	{
		Y.BeginOverdrive(E::Phasers,1.f);
		Y.TickComponent(3.f,LEVELTICK_All,nullptr);
		TestTrue(TEXT("one charge per burst"),Y.FlushCoolant());
	}
	Y.BeginOverdrive(E::Impulse,1.f);
	Y.TickComponent(3.f,LEVELTICK_All,nullptr);
	TestTrue(TEXT("empty flush does not silently cancel"),!Y.FlushCoolant() && Y.PushedSystem()==E::Impulse);
	return true;
}

// A ship under a beam, frame by frame, whose captain never touches the board.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkUntendedTest,"Slonk.Engineering.Untended",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FSlonkUntendedTest::RunTest(const FString&)
{
	using E=EShipSystem;
	// Into the torpedo bay, engineering from either beam, and the shield generators.
	for (const float Bearing : {18.f,93.f,273.f,288.f})
	{
		SlonkTest::FHelmStage M(*FString::Printf(TEXT("SlonkUntended%.0f"),Bearing),1.f);
		FMath::RandInit(41);
		auto& Us=*M.Us;
		auto& Y=*Us.Systems;
		Y.BuildCompartments();
		Y.SetAlert(EAlertState::Yellow);
		const FVector From=FRotator(Bearing==273.f ? -12.f : Bearing==288.f ? 12.f : 0.f,Bearing,0.f).Vector();
		const FVector Half(Us.GetShipLengthCm()*.5f,Us.ShipWidthMeters*50.f,Us.ShipHeightMeters*50.f);
		const double Out=FMath::Min3(Half.X/FMath::Max(FMath::Abs(From.X),1.e-6),Half.Y/FMath::Max(FMath::Abs(From.Y),1.e-6),Half.Z/FMath::Max(FMath::Abs(From.Z),1.e-6));
		FHitResult Hit;
		Hit.ImpactPoint=Hit.Location=Us.GetActorTransform().TransformPosition(From*Out);
		const FVector Way=-Us.GetActorTransform().TransformVectorNoScale(From);
		const int32 Had=Y.GetLogRevision();
		constexpr float Dt=1.f/60.f;
		int32 Frame=0;
		for (; Frame<60*60 && Us.HullIntegrity>40.f; ++Frame)
		{
			for (float& Side : Us.ShieldFacing) { Side=0.f; }
			if (FMath::Fmod(Frame*Dt,4.6f)<1.6f) { Us.TakeHit(20.f*Dt,FPointDamageEvent(20.f*Dt,Hit,Way,nullptr),nullptr); }
			Y.TickComponent(Dt,LEVELTICK_All,nullptr);
		}
		int32 Dark=0;
		for (int32 I=0; I<int32(E::Count); ++I) { Dark+=Y.GetSystem(E(I)).Power<.1f; }
		const int32 Said=Y.GetLogRevision()-Had;
		AddInfo(FString::Printf(TEXT("%.0f: hull %.0f after %.0f s, %d reports, reactor %.2f, trunks %.2f and %.2f, life support %.2f"),Bearing,Us.HullIntegrity,
			Frame*Dt,Said,Y.GridState().Reactor,Y.GridState().Port,Y.GridState().Starboard,Y.GetSystem(E::LifeSupport).Power));
		TestTrue(TEXT("the beam came through"),Us.HullIntegrity<=40.f && Y.GridState().Port+Y.GridState().Starboard<1.9f);
		TestTrue(TEXT("she is hurt, and nothing aboard is dark for long"),Dark==0 && Y.GetSystem(E::LifeSupport).Power>.5f);
		TestTrue(TEXT("the trunk on the side struck still carries about half"),FMath::Min(Y.GridState().Port,Y.GridState().Starboard)>.45f);
		TestTrue(TEXT("what is worse is told once"),Said>0 && Said<=12);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkBreakerWatchTest,"Slonk.Engineering.DeadLines",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FSlonkBreakerWatchTest::RunTest(const FString&)
{
	using E=EShipSystem;
	auto Run=[](UShipSystemsComponent& Y,float Seconds)
	{
		for (float T=0.f; T<Seconds; T+=.1f) { Y.TickComponent(.1f,LEVELTICK_All,nullptr); }
	};
	{
		SlonkTest::FHelmStage M(TEXT("SlonkDeadLine"),1.f);
		auto& Y=*M.Us->Systems;
		Y.RepairPerSecond=0.f;
		Y.DamageConduit(E::Shields,0,1.f);
		Run(Y,3.f);
		TestTrue(TEXT("the captain has a moment to choose"),Y.Conduits(E::Shields).Active==0 && Y.GetSystem(E::Shields).Power==0.f);
		Run(Y,2.f);
		TestTrue(TEXT("then the chief throws the breaker"),Y.Conduits(E::Shields).Active==1 && Y.GetSystem(E::Shields).Power>.8f);
		Y.DamageConduit(E::Impulse,0,.7f);
		Run(Y,6.f);
		TestEqual(TEXT("a damaged line is still the captain's to judge"),Y.Conduits(E::Impulse).Active,0);
		Y.DamageConduit(E::Phasers,0,.7f);
		Y.DamageConduit(E::Phasers,1,1.f);
		Run(Y,6.f);
		TestEqual(TEXT("nor is a load moved to a line hardly better"),Y.Conduits(E::Phasers).Active,1);
		// Mended by a hair and cut again, over and over: the same line is not lost twice.
		const int32 Had=Y.GetLogRevision();
		Y.RepairPerSecond=.008f;
		for (int32 I=0; I<120; ++I)
		{
			Y.TickComponent(1.f/60.f,LEVELTICK_All,nullptr);
			Y.DamageConduit(E::Phasers,1,.01f);
		}
		TestTrue(TEXT("one line, one report"),Y.GetLogRevision()-Had<=1);
	}
	{
		// Moved for the damage's sake, a load goes home when its line is whole: over a save too. Where the captain put
		// it, it stays.
		SlonkTest::FHelmStage M(TEXT("SlonkHomeLine"),1.f), N(TEXT("SlonkHomeSaved"),1.f);
		auto& Y=*M.Us->Systems;
		Y.RepairPerSecond=0.f;
		Y.DamageConduit(E::Warp,1,1.f);
		Run(Y,5.f);
		TestTrue(TEXT("five loads crowd one trunk"),Y.Conduits(E::Warp).Active==0 && Y.GetSystem(E::Warp).Power<.9f);
		FHullDamage Kept;
		UHullScarComponent::Capture(M.Us,Kept);
		UHullScarComponent::Restore(N.Us,Kept);
		for (auto* Ship : {M.Us,N.Us})
		{
			auto& Z=*Ship->Systems;
			Z.RepairPerSecond=1.f;
			Run(Z,10.f);
			TestTrue(TEXT("mended, it goes home and all is as it was"),Z.Conduits(E::Warp).Active==1 && Z.GetSystem(E::Warp).Power==1.f && Z.GetSystem(E::Shields).Power==1.f);
			Z.SwitchConduit(E::Warp,0);
			Run(Z,10.f);
			TestEqual(TEXT("the captain's choice stays"),Z.Conduits(E::Warp).Active,0);
		}
		Y.RepairPerSecond=0.f;
		Y.DamageConduit(E::Sensors,0,.95f);
		TestTrue(TEXT("no switch from a good line to one all but cut"),!Y.CheckConduit(E::Sensors,0).IsEmpty());
		UHullScarComponent::Capture(M.Us,Kept);
		UHullScarComponent::Restore(N.Us,Kept);
		const int32 Had=N.Us->Systems->GetLogRevision();
		N.Us->Systems->DamageConduit(E::Sensors,0,.01f);
		TestEqual(TEXT("what was told before the save is not told again"),N.Us->Systems->GetLogRevision(),Had);
	}
	{
		// A cut line does not empty the shields at a stroke.
		SlonkTest::FHelmStage M(TEXT("SlonkShieldDrain"),1.f);
		auto& Y=*M.Us->Systems;
		Y.RepairPerSecond=0.f;
		Run(Y,.5f);
		for (int32 I=0; I<4; ++I) { M.Us->ShieldFacing[I]=M.Us->ShieldFacingMax[I]; }
		const float Whole=M.Us->ShieldFacing[1];
		Y.DamageConduit(E::Shields,0,1.f);
		Run(Y,1.f);
		{
			// (And after a load.)
			SlonkTest::FHelmStage N(TEXT("SlonkShieldLoaded"),1.f);
			FHullDamage Kept;
			UHullScarComponent::Capture(M.Us,Kept);
			UHullScarComponent::Restore(N.Us,Kept);
			N.Us->Systems->TickComponent(.05f,LEVELTICK_All,nullptr);
			TestTrue(TEXT("nor of a ship loaded so"),N.Us->MaxShieldStrength>.9f*Whole);
		}
		TestTrue(TEXT("most of the charge is there to be saved"),M.Us->ShieldFacing[1]>.8f*Whole && M.Us->ShieldFacing[1]<.95f*Whole);
		Run(Y,4.f);
		TestTrue(TEXT("the chief saves half of it"),M.Us->ShieldFacing[1]>.5f*Whole && M.Us->MaxShieldStrength>.8f*Whole);
		Y.DamageConduit(E::Shields,1,1.f);
		Run(Y,11.f);
		TestTrue(TEXT("with no line at all it goes"),M.Us->ShieldFacing[1]<.1f*Whole);
		Y.RestoreDamage(false,{});
		Run(Y,.5f);
		Y.DevSetIntegrity(E::Shields,.6f);
		Y.TickComponent(.01f,LEVELTICK_All,nullptr);
		TestTrue(TEXT("what is broken in the generators is gone at once"),M.Us->MaxShieldStrength<.65f*Whole);
	}
	{
		// Two standby lines are cut, a system in service is hurt, and the line that carries the air is cut: the
		// standby lines wait.
		SlonkTest::FHelmStage M(TEXT("SlonkAirFirst"),1.f);
		auto& Y=*M.Us->Systems;
		const int32 Air=Y.Conduits(E::LifeSupport).Active;
		Y.DevSetIntegrity(E::Warp,.4f);
		Y.DamageConduit(E::Shields,1-Y.Conduits(E::Shields).Active,1.f);
		Y.DamageConduit(E::Phasers,1-Y.Conduits(E::Phasers).Active,1.f);
		Y.DevSetIntegrity(E::Sensors,.8f);
		Y.DamageConduit(E::LifeSupport,Air,1.f);
		TestTrue(TEXT("the air before all, then what is in service"),Y.WorkingTeam(E::LifeSupport)!=0 && Y.WorkingTeam(E::Warp)!=0);
		// More power to a dead system is refused in so many words, from whatever panel it is asked.
		Y.DevSetIntegrity(E::Torpedoes,0.f);
		const int32 Had=Y.GetLogRevision();
		Y.DivertPower(E::Torpedoes);
		TestTrue(TEXT("one answer, and it is no"),Y.GetLogRevision()==Had+1 && Y.Recipient()==E::Count && Y.GetLog().Last().Text.Contains(TEXT("Repair")));
		using namespace SlonkOrders;
		TestTrue(TEXT("nothing to stop"),!Why(*M.Us,FOrder(TEXT("power.safe"))).IsEmpty() && !Why(*M.Us,FOrder(TEXT("power.secure"))).IsEmpty());
		TestTrue(TEXT("and something"),Y.UseReserve(E::Sensors) && Why(*M.Us,FOrder(TEXT("power.secure"))).IsEmpty());
	}
	return true;
}
#endif
