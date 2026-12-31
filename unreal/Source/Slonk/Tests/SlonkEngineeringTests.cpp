#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "SlonkHelmStage.h"
#include "../Orders.h"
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
#endif
