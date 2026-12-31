#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "SlonkHelmStage.h"
#include "../Orders.h"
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
	Y.DevSetIntegrity(E::Warp,.2f);
	Y.DevSetIntegrity(E::Impulse,.2f);
	Y.DevSetIntegrity(E::Sensors,.2f);
	SlonkOrders::Hear(*M.Us,TEXT("Send repair team one to sensors and send repair team two to warp drive"));
	TestTrue(TEXT("a report in the same frame sees both jobs"),Y.WorkingTeam(E::Sensors)==1 && Y.WorkingTeam(E::Warp)==2);
	Y.TickComponent(1.f,LEVELTICK_All,nullptr);
	TestTrue(TEXT("teams have different jobs"),Y.WorkingTeam(E::Sensors)==1 && Y.WorkingTeam(E::Warp)==2 && !Y.WorkingTeam(E::Impulse));
	TestTrue(TEXT("assignment affects progress"),Y.GetSystem(E::Sensors).Integrity>Y.GetSystem(E::Warp).Integrity &&
		Y.GetSystem(E::Warp).Integrity>Y.GetSystem(E::Impulse).Integrity && Y.GetStores().SpareParts<1.f);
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
#endif
