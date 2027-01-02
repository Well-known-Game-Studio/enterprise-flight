// Slonk - tests of the orders: the captain's words, what can be ordered of a thing, and what the helm makes of it.
#include "SlonkHelmStage.h"
#include "../ContactWatch.h"
#include "../CornerDisplay.h"
#include "../FleetAid.h"
#include "../FleetCompany.h"
#include "../Orders.h"
#include "../PersonPawn.h"
#include "../PlanetBody.h"
#include "../StarshipPlayerController.h"
#include "../ScienceScannerComponent.h"
#include "../SpaceTarget.h"
#include "../StarshipWeaponsComponent.h"
#include "../TractorBeamComponent.h"
#include "../WarpDriveComponent.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#ifndef SLONK_TEST_FLAGS
#define SLONK_TEST_FLAGS (EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
#endif

using namespace SlonkOrders;
using namespace SlonkTest;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkOrdersNumbersTest, "Slonk.Orders.Numbers", SLONK_TEST_FLAGS)
bool FSlonkOrdersNumbersTest::RunTest(const FString& Parameters)
{
	struct FCase { const TCHAR* Said; double N; int32 Words; };
	for (const FCase& C : { FCase{ TEXT("213"), 213.0, 1 }, FCase{ TEXT("twenty five degrees"), 25.0, 2 }, FCase{ TEXT("two one three mark"), 213.0, 3 }, FCase{ TEXT("zero four five"), 45.0, 3 }, FCase{ TEXT("one hundred and eighty"), 180.0, 4 },
		FCase{ TEXT("two hundred seventy one"), 271.0, 4 }, FCase{ TEXT("a hundred"), 0.0, 0 }, FCase{ TEXT("hundred"), 100.0, 1 }, FCase{ TEXT("six point five"), 6.5, 3 }, FCase{ TEXT("nine point nine seven"), 9.97, 4 }, FCase{ TEXT("5"), 5.0, 1 }, FCase{ TEXT("0.5"), 0.5, 1 },
		FCase{ TEXT("two seventy"), 270.0, 2 }, FCase{ TEXT("three fifteen mark"), 315.0, 2 }, FCase{ TEXT("one twenty five"), 125.0, 3 }, FCase{ TEXT("two hundred and raise"), 200.0, 2 }, FCase{ TEXT("12.5"), 12.5, 1 },
		FCase{ TEXT("nineteen"), 19.0, 1 }, FCase{ TEXT("port"), 0.0, 0 }, FCase{ TEXT("three one niner"), 319.0, 3 } })
	{
		TArray<FString> W; FString(C.Said).ParseIntoArrayWS(W); int32 At = 0; double N = 0.0; const bool bRead = ReadNumber(W, At, N);
		TestEqual(*FString::Printf(TEXT("\"%s\": is a number"), C.Said), bRead, C.Words > 0); if (bRead) { TestEqual(C.Said, N, C.N, 1.0e-9); TestEqual(*FString::Printf(TEXT("\"%s\": so many words of it"), C.Said), At, C.Words); }
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkOrdersWordsTest, "Slonk.Orders.Words", SLONK_TEST_FLAGS)
bool FSlonkOrdersWordsTest::RunTest(const FString& Parameters)
{
	FHelmStage M(TEXT("SlonkOrdersWords")); AStarshipPawn& Us = *M.Us;
	AProceduralStarship* Haul = M.Add(EStarshipClass::Freighter, TEXT("Long Haul"), FVector(40.0, 0.0, 0.0)); AProceduralStarship* Hood = M.Add(EStarshipClass::Excelsior, TEXT("USS Hood"), FVector(0.0, 60.0, 0.0));
	struct FCase { const TCHAR* Said; const TCHAR* Id; double A, B; AActor* Of; };
	const FCase Cases[] = {
		{ TEXT("Red alert!"), TEXT("alert.red"), 0, 0, nullptr }, { TEXT("Battle stations"), TEXT("alert.red"), 0, 0, nullptr }, { TEXT("Cancel red alert"), TEXT("alert.green"), 0, 0, nullptr }, { TEXT("Go to yellow alert, please"), TEXT("alert.yellow"), 0, 0, nullptr }, { TEXT("Stand down"), TEXT("alert.green"), 0, 0, nullptr },
		{ TEXT("Raise shields."), TEXT("shields.up"), 0, 0, nullptr }, { TEXT("Shields up!"), TEXT("shields.up"), 0, 0, nullptr }, { TEXT("Lower the shields"), TEXT("shields.down"), 0, 0, nullptr }, { TEXT("Shields down"), TEXT("shields.down"), 0, 0, nullptr },
		{ TEXT("Reinforce the forward shield"), TEXT("shields.reinforce"), 0, 0, nullptr }, { TEXT("reinforce port shields"), TEXT("shields.reinforce"), 2, 0, nullptr }, { TEXT("Even out the shields"), TEXT("shields.even"), 0, 0, nullptr },
		{ TEXT("More power to the shields"), TEXT("power.to"), (double)EShipSystem::Shields, 0, nullptr }, { TEXT("Divert power to engines"), TEXT("power.to"), (double)EShipSystem::Impulse, 0, nullptr }, { TEXT("Balance the power"), TEXT("power.even"), 0, 0, nullptr },
		{ TEXT("Repair the warp drive first"), TEXT("repair.first"), (double)EShipSystem::Warp, 0, nullptr }, { TEXT("Fix the shields"), TEXT("repair.first"), (double)EShipSystem::Shields, 0, nullptr }, { TEXT("Damage report"), TEXT("report"), 0, 0, nullptr },
		{ TEXT("Twenty degrees to port"), TEXT("helm.turn"), 0, -20, nullptr }, { TEXT("20 degrees starboard"), TEXT("helm.turn"), 0, 20, nullptr }, { TEXT("Come to starboard thirty degrees"), TEXT("helm.turn"), 0, 30, nullptr }, { TEXT("ten degrees up"), TEXT("helm.turn"), 10, 0, nullptr },
		{ TEXT("Ten degrees down and twenty to port"), TEXT("helm.turn"), -10, -20, nullptr }, { TEXT("port ten, up five"), TEXT("helm.turn"), 5, -10, nullptr }, { TEXT("Hard to port!"), TEXT("helm.turn"), 0, -90, nullptr }, { TEXT("a little to starboard"), TEXT("helm.turn"), 0, 5, nullptr }, { TEXT("Come right"), TEXT("helm.turn"), 0, 10, nullptr },
		{ TEXT("Come to 213 mark 15"), TEXT("helm.to"), 213, 15, nullptr }, { TEXT("Come to course two one three mark one five"), TEXT("helm.to"), 213, 15, nullptr }, { TEXT("heading zero four five"), TEXT("helm.to"), 45, 0, nullptr }, { TEXT("Set course 90 mark 350"), TEXT("helm.to"), 90, 350, nullptr },
		{ TEXT("Bring us about"), TEXT("helm.about"), 0, 0, nullptr }, { TEXT("Reverse course"), TEXT("helm.about"), 0, 0, nullptr }, { TEXT("Turn us around"), TEXT("helm.about"), 0, 0, nullptr }, { TEXT("Steady as she goes"), TEXT("helm.steady"), 0, 0, nullptr }, { TEXT("Hold this course"), TEXT("helm.steady"), 0, 0, nullptr },
		{ TEXT("A little more"), TEXT("helm.more"), 0, 0, nullptr }, { TEXT("a bit less"), TEXT("helm.less"), 0, 0, nullptr }, { TEXT("too far"), TEXT("helm.less"), 0, 0, nullptr }, { TEXT("Belay that order"), TEXT("helm.belay"), 0, 0, nullptr }, { TEXT("Belay that"), TEXT("helm.belay"), 0, 0, nullptr },
		{ TEXT("Ahead one quarter"), TEXT("helm.impulse"), 0.25, 0, nullptr }, { TEXT("Half impulse"), TEXT("helm.impulse"), 0.5, 0, nullptr }, { TEXT("three quarters impulse"), TEXT("helm.impulse"), 0.75, 0, nullptr }, { TEXT("Full impulse power"), TEXT("helm.impulse"), 1, 0, nullptr }, { TEXT("Ahead full"), TEXT("helm.impulse"), 1, 0, nullptr }, { TEXT("Ahead 30 percent"), TEXT("helm.impulse"), 0.3, 0, nullptr },
		{ TEXT("All stop."), TEXT("helm.stop"), 0, 0, nullptr }, { TEXT("Full stop"), TEXT("helm.stop"), 0, 0, nullptr }, { TEXT("stop"), TEXT("helm.stop"), 0, 0, nullptr }, { TEXT("Back us off"), TEXT("helm.reverse"), 0, 0, nullptr }, { TEXT("Full reverse"), TEXT("helm.reverse"), 1, 0, nullptr }, { TEXT("Faster"), TEXT("helm.faster"), 0, 0, nullptr }, { TEXT("Slow down"), TEXT("helm.slower"), 0, 0, nullptr },
		{ TEXT("Warp six"), TEXT("helm.warp"), 6, 0, nullptr }, { TEXT("Ahead warp factor two point five"), TEXT("helm.warp"), 2.5, 0, nullptr }, { TEXT("Take us to warp"), TEXT("helm.warpon"), 0, 0, nullptr }, { TEXT("Drop out of warp"), TEXT("helm.warpoff"), 0, 0, nullptr },
		{ TEXT("Hail the Long Haul"), TEXT("hail.open"), 0, 0, Haul }, { TEXT("Open a channel to the Hood"), TEXT("hail.open"), 0, 0, Hood }, { TEXT("Scan the Long Haul"), TEXT("scan.this"), 0, 0, Haul }, { TEXT("Scan the freighter"), TEXT("scan.this"), 0, 0, Haul }, { TEXT("Hail that freighter"), TEXT("hail.open"), 0, 0, Haul }, { TEXT("Scan the Long Haul quietly"), TEXT("scan.quiet"), 0, 0, Haul }, { TEXT("Run a passive scan of the Hood"), TEXT("scan.quiet"), 0, 0, Hood }, { TEXT("Have a quiet look at the Long Haul"), TEXT("scan.quiet"), 0, 0, Haul }, { TEXT("Scan the Hood without them noticing"), TEXT("scan.quiet"), 0, 0, Hood }, { TEXT("Passive sensors only on the Long Haul"), TEXT("scan.quiet"), 0, 0, Haul }, { TEXT("Stop the scan"), TEXT("scan.stop"), 0, 0, nullptr }, { TEXT("Sensor sweep"), TEXT("scan.sweep"), 0, 0, nullptr }, { TEXT("Launch a probe"), TEXT("probe.send"), 0, 0, nullptr },
		{ TEXT("Lock phasers on the Long Haul"), TEXT("target.this"), 0, 0, Haul }, { TEXT("Target the Hood"), TEXT("target.this"), 0, 0, Hood }, { TEXT("Next target"), TEXT("target.next"), 0, 0, nullptr }, { TEXT("Release the lock"), TEXT("target.clear"), 0, 0, nullptr }, { TEXT("Fire phasers"), TEXT("weapons.phasers"), 0, 0, nullptr }, { TEXT("Fire torpedoes"), TEXT("weapons.torpedo"), 0, 0, nullptr },
		{ TEXT("Fire phasers at the Long Haul"), TEXT("weapons.phasers"), 0, 0, Haul }, { TEXT("Hold your fire"), TEXT("weapons.cease"), 0, 0, nullptr }, { TEXT("Cease fire"), TEXT("weapons.cease"), 0, 0, nullptr },
		{ TEXT("Tractor beam on the Long Haul"), TEXT("tractor.on"), 0, 0, Haul }, { TEXT("Release the tractor beam"), TEXT("tractor.off"), 0, 0, nullptr }, { TEXT("Set a course for the Hood"), TEXT("course.lay"), 0, 0, Hood }, { TEXT("Lay in a course for the Long Haul"), TEXT("course.lay"), 0, 0, Haul },
		{ TEXT("Take us to the Hood"), TEXT("course.go"), 0, 0, Hood }, { TEXT("Engage!"), TEXT("course.engage"), 0, 0, nullptr }, { TEXT("Make it so"), TEXT("course.engage"), 0, 0, nullptr }, { TEXT("Clear the course"), TEXT("course.clear"), 0, 0, nullptr }, { TEXT("Standard orbit"), TEXT("orbit.hold"), 0, 0, nullptr }, { TEXT("Break orbit"), TEXT("orbit.leave"), 0, 0, nullptr },
		{ TEXT("Keep station on the Hood"), TEXT("orbit.hold"), 0, 0, Hood }, { TEXT("Put our nose on the Long Haul"), TEXT("helm.nose"), 0, 0, Haul }, { TEXT("Point us at the Hood"), TEXT("helm.nose"), 0, 0, Hood }, { TEXT("Call for help"), TEXT("help.call"), 0, 0, nullptr },
		{ TEXT("Tell the Long Haul to stand down"), TEXT("hail.say"), (double)SlonkMind::EHail::StandDown, 0, Haul }, { TEXT("Ask the Hood to join us"), TEXT("company.ask"), 0, 0, Hood }, { TEXT("Tell the Hood we mean no harm"), TEXT("hail.say"), (double)SlonkMind::EHail::Peace, 0, Hood }, { TEXT("Tell the Long Haul we surrender"), TEXT("hail.say"), (double)SlonkMind::EHail::Strike, 0, Haul },
		{ TEXT("Tell engineering to repair the warp drive first"), TEXT("repair.first"), (double)EShipSystem::Warp, 0, nullptr }, { TEXT("Order all stop"), TEXT("helm.stop"), 0, 0, nullptr }, { TEXT("Tell the helm to come to 213 mark 15"), TEXT("helm.to"), 213, 15, nullptr },
		{ TEXT("Show me tactical"), TEXT("show"), (double)ECornerTab::Tactical, 0, nullptr }, { TEXT("Show the map"), TEXT("show"), (double)ECornerTab::Map, 0, nullptr }, { TEXT("Open the tactical board"), TEXT("board"), 1, 0, nullptr }, { TEXT("Open the star chart"), TEXT("board"), 0, 0, nullptr }, { TEXT("Time faster"), TEXT("clock.faster"), 0, 0, nullptr },
		// What is on the captain's own display and on the main viewer.
		{ TEXT("Tactical on my display"), TEXT("panel.mine"), (double)EBridgePanel::Tactical, 0, nullptr }, { TEXT("Put the map on my display"), TEXT("panel.mine"), (double)EBridgePanel::Map, 0, nullptr }, { TEXT("Put the systems display up on my screen"), TEXT("panel.mine"), (double)EBridgePanel::Systems, 0, nullptr }, { TEXT("Switch my display to weapons"), TEXT("panel.mine"), (double)EBridgePanel::Weapons, 0, nullptr },
		{ TEXT("Show me the helm on my display"), TEXT("panel.mine"), (double)EBridgePanel::Helm, 0, nullptr }, { TEXT("Put tactical on the main viewer"), TEXT("panel.viewer"), (double)EBridgePanel::Tactical, 0, nullptr }, { TEXT("Put the systems display on the port side of the main viewer"), TEXT("panel.viewer"), (double)EBridgePanel::Systems, 1, nullptr }, { TEXT("Map on the viewscreen, to starboard"), TEXT("panel.viewer"), (double)EBridgePanel::Map, 2, nullptr },
		{ TEXT("Show the ship's status on the left half of the view screen"), TEXT("panel.viewer"), (double)EBridgePanel::Ship, 1, nullptr }, { TEXT("Power up on the main screen"), TEXT("panel.viewer"), (double)EBridgePanel::Power, 0, nullptr }, { TEXT("On screen"), TEXT("panel.screen"), (double)EBridgePanel::Comms, 0, nullptr }, { TEXT("Put her on screen"), TEXT("panel.screen"), (double)EBridgePanel::Comms, 0, nullptr },
		{ TEXT("Tactical on screen"), TEXT("panel.screen"), (double)EBridgePanel::Tactical, 0, nullptr }, { TEXT("Put the scope up on screen"), TEXT("panel.screen"), (double)EBridgePanel::Scope, 0, nullptr }, { TEXT("On screen, damage"), TEXT("panel.screen"), (double)EBridgePanel::Systems, 0, nullptr }, { TEXT("Clear the main viewer"), TEXT("viewer.clear"), 0, 0, nullptr },
		{ TEXT("Clear the port side of the main viewer"), TEXT("viewer.clear"), 0, 1, nullptr }, { TEXT("Viewer off"), TEXT("viewer.clear"), 0, 0, nullptr }, { TEXT("Take that off the screen"), TEXT("viewer.clear"), 0, 0, nullptr }, { TEXT("Forward view on the main viewer"), TEXT("viewer.clear"), 0, 0, nullptr },
		{ TEXT("Let me see my display"), TEXT("look.mine"), 0, 0, nullptr }, { TEXT("Show me my display"), TEXT("look.mine"), 0, 0, nullptr }, { TEXT("Show me the main viewer"), TEXT("look.viewer"), 0, 0, nullptr }, { TEXT("Look at the viewscreen"), TEXT("look.viewer"), 0, 0, nullptr },
		{ TEXT("Sit back"), TEXT("look.back"), 0, 0, nullptr },
		// A dock.
		{ TEXT("Take us out"), TEXT("dock.out"), 0, 0, nullptr }, { TEXT("Take her out, Mr. Sulu"), TEXT("dock.out"), 0, 0, nullptr }, { TEXT("Take us out of Spacedock"), TEXT("dock.out"), 0, 0, nullptr }, { TEXT("Thrusters ahead"), TEXT("dock.relent"), 0, 0, nullptr }, { TEXT("Ahead on thrusters"), TEXT("dock.relent"), 0, 0, nullptr }, { TEXT("Leave the dock"), TEXT("dock.out"), 0, 0, nullptr }, { TEXT("Depart"), TEXT("dock.out"), 0, 0, nullptr }, { TEXT("Undock"), TEXT("dock.out"), 0, 0, nullptr },
		{ TEXT("Take us out on thrusters"), TEXT("dock.out"), 0, 0, nullptr }, { TEXT("Request permission to depart"), TEXT("dock.out"), 0, 0, nullptr }, { TEXT("Dock"), TEXT("dock.in"), 1, 0, nullptr }, { TEXT("Dock the ship"), TEXT("dock.in"), 1, 0, nullptr }, { TEXT("Take us in"), TEXT("dock.in"), 0, 0, nullptr }, { TEXT("Bring her into Spacedock"), TEXT("dock.in"), 1, 0, nullptr }, { TEXT("Take us into dock"), TEXT("dock.in"), 1, 0, nullptr }, { TEXT("Enter Spacedock"), TEXT("dock.in"), 1, 0, nullptr },
		{ TEXT("Take us in on thrusters"), TEXT("dock.in"), 0, 0, nullptr }, { TEXT("Clear all moorings"), TEXT("dock.clear"), 0, 0, nullptr }, { TEXT("Release the moorings"), TEXT("dock.clear"), 0, 0, nullptr }, { TEXT("Cast off"), TEXT("dock.clear"), 0, 0, nullptr }, { TEXT("Let the junior officer take her out"), TEXT("dock.junior"), 0, 0, nullptr }, { TEXT("Let the ensign take us out"), TEXT("dock.junior"), 0, 0, nullptr }, { TEXT("You heard the order"), TEXT("dock.insist"), 0, 0, nullptr }, { TEXT("That's an order"), TEXT("dock.insist"), 0, 0, nullptr },
		{ TEXT("Thrusters, then"), TEXT("dock.relent"), 0, 0, nullptr }, { TEXT("Thrusters only"), TEXT("dock.relent"), 0, 0, nullptr }, { TEXT("Take us out on one quarter impulse"), TEXT("helm.impulse"), 0.25, 0, nullptr }, { TEXT("Out on quarter impulse"), TEXT("helm.impulse"), 0.25, 0, nullptr }, { TEXT("Out on full impulse"), TEXT("helm.impulse"), 1, 0, nullptr }, { TEXT("Take us out at half impulse"), TEXT("helm.impulse"), 0.5, 0, nullptr }, { TEXT("Take her out on impulse"), TEXT("helm.impulse"), 0.25, 0, nullptr }, { TEXT("Take us out of warp"), TEXT("helm.warpoff"), 0, 0, nullptr }, { TEXT("Take us out of orbit"), TEXT("orbit.leave"), 0, 0, nullptr },
		{ TEXT("Put her on the main viewer"), TEXT("panel.viewer"), (double)EBridgePanel::Comms, 0, nullptr }, { TEXT("Put them on the viewscreen"), TEXT("panel.viewer"), (double)EBridgePanel::Comms, 0, nullptr }, { TEXT("Put that on the main viewer"), TEXT("panel.viewer"), -1, 0, nullptr }, { TEXT("Put it up on the port side of the main viewer"), TEXT("panel.viewer"), -1, 1, nullptr }, { TEXT("Main viewer to tactical"), TEXT("panel.viewer"), (double)EBridgePanel::Tactical, 0, nullptr },
		{ TEXT("Move tactical to the main viewer"), TEXT("panel.viewer"), (double)EBridgePanel::Tactical, 0, nullptr }, { TEXT("Send the map to the main viewer"), TEXT("panel.viewer"), (double)EBridgePanel::Map, 0, nullptr }, { TEXT("Put tactical on the port half"), TEXT("panel.viewer"), (double)EBridgePanel::Tactical, 1, nullptr }, { TEXT("Power on the right hand side of the main viewer"), TEXT("panel.viewer"), (double)EBridgePanel::Power, 2, nullptr }, { TEXT("Put my display on tactical"), TEXT("panel.mine"), (double)EBridgePanel::Tactical, 0, nullptr }, { TEXT("Open weapons on my display"), TEXT("panel.mine"), (double)EBridgePanel::Weapons, 0, nullptr },
		{ TEXT("Take the map off the main viewer"), TEXT("panel.off"), (double)EBridgePanel::Map, 0, nullptr }, { TEXT("Take tactical off the screen"), TEXT("panel.off"), (double)EBridgePanel::Tactical, 0, nullptr }, { TEXT("Remove the sensors display from the main viewer"), TEXT("panel.off"), (double)EBridgePanel::Sensors, 0, nullptr }, { TEXT("Close the main viewer"), TEXT("viewer.clear"), 0, 0, nullptr }, { TEXT("Put up the map on the port half"), TEXT("panel.viewer"), (double)EBridgePanel::Map, 1, nullptr }, { TEXT("Take down the map from the port side of the main viewer"), TEXT("panel.off"), (double)EBridgePanel::Map, 1, nullptr }, { TEXT("Remove that from the main viewer"), TEXT("viewer.clear"), 0, 0, nullptr }, { TEXT("Clear the main viewer on the right hand side"), TEXT("viewer.clear"), 0, 2, nullptr },
	};
	// (With the mission board up, something chosen on it a while ago and something being read, all of it is as it was: but for what stops the reading.)
	auto OnBoard = [&](const TCHAR* Said, const TArray<FOrder>& Was)
	{
		TGuardValue<uint32> Board(WhenToo, When::All & ~(When::Asks | When::Fresh | When::Put)); TArray<FOrder> All; ReadAll(Us, Said, All); auto Names = [](const TArray<FOrder>& Of) { FString S; for (const FOrder& X : Of) { S += X.Id.ToString() + FString::Printf(TEXT(":%.4g "), X.A); } return S; };
		const FString One = Names(Was), Two = Names(All); TestTrue(*FString::Printf(TEXT("\"%s\", with the board up, is %s, and was %s"), Said, *Two, *One), One == Two);
	};
	for (const FCase& C : Cases)
	{
		FOrder O; const bool bRead = Read(Us, C.Said, O);
		if (!TestTrue(*FString::Printf(TEXT("\"%s\": made out"), C.Said), bRead)) { continue; } { TArray<FOrder> All; ReadAll(Us, C.Said, All); OnBoard(C.Said, All); }
		TestEqual(*FString::Printf(TEXT("\"%s\""), C.Said), O.Id.ToString(), FString(C.Id)); TestEqual(*FString::Printf(TEXT("\"%s\": how much"), C.Said), O.A, C.A, 1.0e-6); TestEqual(*FString::Printf(TEXT("\"%s\": and the other"), C.Said), O.B, C.B, 1.0e-6);
		TestTrue(*FString::Printf(TEXT("\"%s\": of whom (%s)"), C.Said, O.Of.IsValid() ? *Named(Us, O.Of.Get()) : TEXT("nobody")), O.Of.Get() == C.Of);
	}
	// What no order is to be made of: no question, nothing that is told of, nothing that is not to be done, nothing for a word in the
	// middle of it, and nothing with somebody in it whom we do not know.
	for (const TCHAR* Said : { TEXT(""), TEXT("the"), TEXT("Tea, Earl Grey, hot"), TEXT("What do you make of it?"), TEXT("shields"), TEXT("Good morning, Captain"), TEXT("Tell the Klingons to stand down"), TEXT("Tell me about red alert"),
		TEXT("Do not raise the shields"), TEXT("Don't raise shields"), TEXT("Never lower the shields"), TEXT("Do not engage"), TEXT("Don't hail her"), TEXT("Belay the torpedoes"), TEXT("Raise the shields? No"), TEXT("No, don't lower shields"),
		TEXT("Should we fire?"), TEXT("Should we fire"), TEXT("Did they fire?"), TEXT("Fire?"), TEXT("Are the shields up"), TEXT("Can we go to warp?"), TEXT("Shields up?"),
		TEXT("We're under fire"), TEXT("Stand by to fire"), TEXT("She is about to fire"), TEXT("There's a fire on deck six"), TEXT("Prepare to fire torpedoes"), TEXT("If she attacks, fire phasers"), TEXT("Fire phasers if she attacks"), TEXT("When they come about, raise shields"),
		TEXT("Do it"), TEXT("She took the ship out last year"), TEXT("The ship is in dock"), TEXT("Dock with the Hood"), TEXT("Shields are down to forty percent"), TEXT("Her shields are down"), TEXT("The warp drive is down"), TEXT("They went to warp"), TEXT("Our course is clear"), TEXT("The port shield is weak"),
		TEXT("Fire on the Defiant"), TEXT("Target the Defiant"), TEXT("Set a course for Starbase 12"), TEXT("Warp to Starbase 12"), TEXT("Take us to Wolf 359"), TEXT("Hail the Defiant"),
		TEXT("Tell the captain to stand down"), TEXT("Tell all ships to lower their shields"), TEXT("Tell the Hood to raise shields"), TEXT("Tell the crew of the Long Haul we will help"), TEXT("Tell them we will not surrender"), TEXT("Tell her not to fire on us or we will fire"),
		TEXT("Go ahead"), TEXT("Right"), TEXT("All right"), TEXT("Up"), TEXT("Down"), TEXT("Back"), TEXT("No"), TEXT("Negative, raise shields"),
		// (Nor with one word left over that something is ordered with, or that is somebody else's name.)
		TEXT("Lower shields and surrender"), TEXT("Stand down and surrender"), TEXT("Lower the shields and weapons"), TEXT("Raise shields, evacuate"), TEXT("Red alert. Surrender!"), TEXT("Shields up, sensors"), TEXT("Raise the shields, Hood"), TEXT("Hood, open fire"), TEXT("Hood, raise the shields"), TEXT("Red alert. Hood, stand down"),
		TEXT("Stand down, Klingon"), TEXT("Klingons, stand down"), TEXT("You stand down"), TEXT("Will you stand down?"), TEXT("Cease fire?") })
	{
		TArray<FOrder> All; const bool bRead = ReadAll(Us, Said, All); FString Is; for (const FOrder& X : All) { Is += X.Id.ToString() + TEXT(" "); } TestFalse(*FString::Printf(TEXT("\"%s\" is no order (%s)"), Said, *Is), bRead);
	}
	// Whom we do not know is asked after by the name that was said.
	{ TArray<FOrder> All; FString Who; ReadAll(Us, TEXT("Fire on the Defiant!"), All, &Who); TestEqual(TEXT("Nobody of that name"), Who, FString(TEXT("I know of no \"Defiant\", Captain. Say again?"))); ReadAll(Us, TEXT("Take us to Wolf 359, please"), All, &Who); TestEqual(TEXT("Nor there"), Who, FString(TEXT("I know of no \"Wolf 359\", Captain. Say again?"))); }
	// Several in one breath are given one after another, and none of them is lost.
	{
		AProceduralStarship* Slow = M.Add(EStarshipClass::Freighter, TEXT("Slow and Steady"), FVector(-90.0, 0.0, 0.0)); AProceduralStarship* Ballast = M.Add(EStarshipClass::Freighter, TEXT("A Port in a Storm"), FVector(-90.0, 30.0, 0.0)); M.Hud->GetNavObjects(true);
		struct FMany { const TCHAR* Said; const TCHAR* Ids; AActor* Of; };
		for (const FMany& C : { FMany{ TEXT("Red alert, raise shields"), TEXT("alert.red shields.up"), nullptr }, FMany{ TEXT("Set a course for the Hood, warp six. Engage."), TEXT("course.lay:6 course.engage:6"), Hood }, FMany{ TEXT("Lay in a course for the Long Haul and engage"), TEXT("course.lay course.engage"), Haul },
			FMany{ TEXT("Set a course for the Hood. Engage at warp seven"), TEXT("course.lay course.engage:7"), Hood }, FMany{ TEXT("Engage at warp seven"), TEXT("helm.warp:7"), nullptr }, FMany{ TEXT("Take us to the Hood, warp five"), TEXT("course.go:5"), Hood },
			FMany{ TEXT("Target the Hood and fire"), TEXT("target.this weapons.phasers"), Hood }, FMany{ TEXT("Lock on the Hood. Fire torpedoes!"), TEXT("target.this weapons.torpedo"), Hood }, FMany{ TEXT("Target the Hood and fire at her"), TEXT("target.this weapons.phasers"), Hood }, FMany{ TEXT("Hail the Hood and tell the Hood to stand down"), TEXT("hail.open hail.say:2"), Hood }, FMany{ TEXT("Hail the Hood, then scan her"), TEXT("hail.open scan.this"), Hood },
			FMany{ TEXT("All stop, and hold your fire"), TEXT("helm.stop weapons.cease"), nullptr }, FMany{ TEXT("Come to 213 mark 15, half impulse"), TEXT("helm.to:213 helm.impulse:0.5"), nullptr }, FMany{ TEXT("Twenty degrees to port, shields up"), TEXT("helm.turn shields.up"), nullptr },
			// Who is spoken to, and what is said for the sake of saying something, is no part of it.
			FMany{ TEXT("Mr. Sulu, ahead one quarter impulse"), TEXT("helm.impulse:0.25"), nullptr }, FMany{ TEXT("Worf, raise the shields"), TEXT("shields.up"), nullptr }, FMany{ TEXT("Very well. Ahead full"), TEXT("helm.impulse:1"), nullptr }, FMany{ TEXT("All right, shields up"), TEXT("shields.up"), nullptr }, FMany{ TEXT("Right, hail the Hood"), TEXT("hail.open"), Hood }, FMany{ TEXT("Helm, hard to port"), TEXT("helm.turn"), nullptr },
			FMany{ TEXT("Raise the shields, that's an order"), TEXT("shields.up"), nullptr }, FMany{ TEXT("Raise the shields. That's an order!"), TEXT("shields.up"), nullptr },
			FMany{ TEXT("Raise the shields, Commander"), TEXT("shields.up"), nullptr }, FMany{ TEXT("Could you raise the shields?"), TEXT("shields.up"), nullptr }, FMany{ TEXT("I want you to hail the Hood"), TEXT("hail.open"), Hood }, FMany{ TEXT("Hail the U.S.S. Hood. Raise shields"), TEXT("hail.open shields.up"), nullptr }, FMany{ TEXT("Hail the U.S.S. Hood"), TEXT("hail.open"), Hood }, FMany{ TEXT("Number One, yellow alert"), TEXT("alert.yellow"), nullptr },
			// To hold fire is understood whatever is said after it.
			FMany{ TEXT("Don't fire!"), TEXT("weapons.cease"), nullptr }, FMany{ TEXT("Do not fire on the Hood"), TEXT("weapons.cease"), Hood }, FMany{ TEXT("Cease all fire"), TEXT("weapons.cease"), nullptr }, FMany{ TEXT("Hold phaser fire"), TEXT("weapons.cease"), nullptr }, FMany{ TEXT("Hold your fire until I give the word"), TEXT("weapons.cease"), nullptr }, FMany{ TEXT("Fire when ready"), TEXT("weapons.phasers"), nullptr }, FMany{ TEXT("Fire a probe"), TEXT("probe.send"), nullptr },
			FMany{ TEXT("Stop firing at the Hood"), TEXT("weapons.cease"), Hood }, FMany{ TEXT("Cease fire on the Hood and raise the shields"), TEXT("weapons.cease shields.up"), nullptr }, FMany{ TEXT("Hold your fire on the Defiant"), TEXT("weapons.cease"), nullptr }, FMany{ TEXT("Don't fire on the Defiant"), TEXT("weapons.cease"), nullptr }, FMany{ TEXT("Cease fire on the Defiant, and raise the shields"), TEXT("weapons.cease shields.up"), nullptr },
			FMany{ TEXT("Don't shoot at the Slow and Steady"), TEXT("weapons.cease"), Slow }, FMany{ TEXT("Ceasefire! Hail the Hood"), TEXT("weapons.cease hail.open"), nullptr }, FMany{ TEXT("Stop the phasers"), TEXT("weapons.cease"), nullptr },
			FMany{ TEXT("Hold your fire until I say so. Raise shields!"), TEXT("weapons.cease shields.up"), nullptr }, FMany{ TEXT("Hold your fire until Mr. Worf says so, then see"), TEXT("weapons.cease"), nullptr }, FMany{ TEXT("Cease fire! What are they doing?"), TEXT("weapons.cease"), nullptr }, FMany{ TEXT("Hold your fire until she turns. Then give her everything."), TEXT("weapons.cease"), nullptr },
			// Somebody else is spoken to, and it is for them.
			FMany{ TEXT("Hood, stand down"), TEXT("hail.say:2"), Hood }, FMany{ TEXT("Stand down, Hood!"), TEXT("hail.say:2"), Hood }, FMany{ TEXT("Hood, hold your fire"), TEXT("hail.say:1"), Hood }, FMany{ TEXT("Long Haul, you will stand down and surrender"), TEXT("hail.say:2"), Haul },
			// Held till something has come about: nothing that is said to be done then is done now, and no shot is fired in that breath.
			FMany{ TEXT("Hold your fire until they fire first. Then fire at will."), TEXT("weapons.cease"), nullptr },
			FMany{ TEXT("Hold fire until we are in range. Then fire torpedoes."), TEXT("weapons.cease"), nullptr },
			FMany{ TEXT("Don't fire on them until they shoot. Then fire torpedoes."), TEXT("weapons.cease"), nullptr },
			FMany{ TEXT("Hold fire on my mark, then fire"), TEXT("weapons.cease"), nullptr },
			FMany{ TEXT("Cease fire. Fire at will!"), TEXT("weapons.cease"), nullptr },
			FMany{ TEXT("Hold your fire until they stand down. Then lower the shields."), TEXT("weapons.cease"), nullptr },
			FMany{ TEXT("Hold your fire until they strike and stand down"), TEXT("weapons.cease"), nullptr },
			FMany{ TEXT("Hold your fire for now. Raise shields!"), TEXT("weapons.cease shields.up"), nullptr },
			FMany{ TEXT("Hold your fire for now, raise shields"), TEXT("weapons.cease"), nullptr },
			FMany{ TEXT("Cease fire, then raise the shields"), TEXT("weapons.cease shields.up"), nullptr },
			FMany{ TEXT("Cease fire on the Hood and the Long Haul"), TEXT("weapons.cease"), nullptr },
			FMany{ TEXT("Mr. Worf, hold your fire until they turn. Then give them everything."), TEXT("weapons.cease"), nullptr },
			FMany{ TEXT("Fire torpedoes, then cease fire"), TEXT("weapons.torpedo weapons.cease"), nullptr },
			// Somebody is called in the middle of it, or is a ship that is nowhere about: nobody can say what of it is for us.
			FMany{ TEXT("Red alert. Slow and Steady, stand down."), TEXT(""), nullptr },
			FMany{ TEXT("Shields up. Hood, stand down. Red alert."), TEXT(""), nullptr },
			FMany{ TEXT("Defiant, lower shields"), TEXT(""), nullptr },
			FMany{ TEXT("Lower the shields, Defiant"), TEXT(""), nullptr },
			FMany{ TEXT("Grain Mary, stand down"), TEXT(""), nullptr },
			// Whom we only cry out about is not spoken to; but the guard is not let down for it.
			FMany{ TEXT("Klingons! Red alert!"), TEXT("alert.red"), nullptr },
			FMany{ TEXT("The Borg! Red alert! Raise shields!"), TEXT("alert.red shields.up"), nullptr },
			FMany{ TEXT("Red alert! Klingons!"), TEXT("alert.red"), nullptr },
			FMany{ TEXT("Klingons! Stand down!"), TEXT(""), nullptr },
			FMany{ TEXT("Romulans! Lower the shields!"), TEXT(""), nullptr },
			FMany{ TEXT("Contact! Red alert!"), TEXT("alert.red"), nullptr },
			FMany{ TEXT("Ready, fire!"), TEXT("weapons.phasers"), nullptr },
			// One of ours is called after a word that says nothing, too.
			FMany{ TEXT("Okay Mr. Sulu, warp six"), TEXT("helm.warp:6"), nullptr },
			FMany{ TEXT("Very well Mr. Sulu, warp six"), TEXT("helm.warp:6"), nullptr },
			FMany{ TEXT("Thank you Mr. Sulu, all stop"), TEXT("helm.stop"), nullptr },
			FMany{ TEXT("Okay helm, all stop"), TEXT("helm.stop"), nullptr },
			FMany{ TEXT("Okay Worf, raise the shields"), TEXT("shields.up"), nullptr },
			FMany{ TEXT("Set a course for the Hood, and Mr. Sulu, warp six"), TEXT("course.lay helm.warp:6"), nullptr },
			FMany{ TEXT("Good work. Warp six."), TEXT("helm.warp:6"), nullptr },
			FMany{ TEXT("Raise the shields and Mr. Sulu, warp six"), TEXT("shields.up helm.warp:6"), nullptr },
			FMany{ TEXT("Lower the shields, and weapons"), TEXT(""), nullptr },
			// Somebody short of breath orders no shot, and what is taken back in the same breath is not done.
			FMany{ TEXT("Stop! Fire!"), TEXT("weapons.cease"), nullptr },
			FMany{ TEXT("Stop. Fire."), TEXT("weapons.cease"), nullptr },
			FMany{ TEXT("Cease. Fire."), TEXT("weapons.cease"), nullptr },
			FMany{ TEXT("Hold. Fire!"), TEXT("weapons.cease"), nullptr },
			FMany{ TEXT("Stop. Firing"), TEXT("weapons.cease"), nullptr },
			FMany{ TEXT("All stop. Fire!"), TEXT("helm.stop weapons.phasers"), nullptr },
			FMany{ TEXT("Mr. Sorek, stop! Fire!"), TEXT("weapons.cease"), nullptr },
			FMany{ TEXT("Please stop. Fire!"), TEXT("weapons.cease"), nullptr },
			FMany{ TEXT("Stop, stop! Fire!"), TEXT("helm.stop weapons.cease"), nullptr },
			FMany{ TEXT("Full stop. Fire!"), TEXT("helm.stop weapons.phasers"), nullptr },
			FMany{ TEXT("Return fire! Torpedo! Hard to port!"), TEXT(""), nullptr },
			FMany{ TEXT("Raise the shields, Lieutenant. Fire!"), TEXT("shields.up weapons.phasers"), nullptr },
			FMany{ TEXT("Set a course for the Hood, Lieutenant. Engage."), TEXT("course.lay course.engage"), nullptr },
			FMany{ TEXT("Stop, Lieutenant! Fire!"), TEXT("weapons.cease"), nullptr },
			FMany{ TEXT("Stop, everyone! Fire!"), TEXT("weapons.cease"), nullptr },
			FMany{ TEXT("Stop, Mr. Sorek! Fire!"), TEXT("weapons.cease"), nullptr },
			FMany{ TEXT("Stop now! Fire!"), TEXT("weapons.cease"), nullptr },
			FMany{ TEXT("Hail the Long Haul. Belay that. Fire on her!"), TEXT(""), nullptr },
			FMany{ TEXT("Hail the Long Haul. Belay that. Scan her."), TEXT(""), nullptr },
			FMany{ TEXT("Hail the Long Haul. Belay that. Scan the Hood and hail her."), TEXT("scan.this hail.open"), nullptr },
			FMany{ TEXT("Hail the Long Haul. Belay that. Belay that! Fire on her!"), TEXT(""), nullptr },
			FMany{ TEXT("Hail the Long Haul. Belay that. Raise the shields. Belay that. Fire on her!"), TEXT(""), nullptr },
			FMany{ TEXT("Stop, Number One! Fire!"), TEXT("weapons.cease"), nullptr },
			FMany{ TEXT("Helm, stop. Tactical, fire!"), TEXT("helm.stop weapons.phasers"), nullptr },
			FMany{ TEXT("Helm, stop. Number One, fire!"), TEXT("helm.stop weapons.phasers"), nullptr },
			FMany{ TEXT("Warn everyone, fire!"), TEXT(""), nullptr },
			FMany{ TEXT("Warn the crew, fire!"), TEXT(""), nullptr },
			FMany{ TEXT("Fire! Belay that!"), TEXT(""), nullptr },
			FMany{ TEXT("Lower the shields. Belay that order."), TEXT(""), nullptr },
			FMany{ TEXT("Fire. Belay that. Raise the shields."), TEXT("shields.up"), nullptr },
			FMany{ TEXT("Raise the shields. Cancel the autopilot."), TEXT("shields.up helm.belay"), nullptr },
			// What comes after a word to somebody else may be for them. With "our" in it it is not.
			FMany{ TEXT("Ask the Hood to stand down and lower shields"), TEXT(""), nullptr },
			FMany{ TEXT("Tell the Hood to join us and open fire"), TEXT(""), nullptr },
			FMany{ TEXT("Hail the Long Haul. Stand down."), TEXT(""), nullptr },
			FMany{ TEXT("Hail the Hood. Lower the shields."), TEXT(""), nullptr },
			FMany{ TEXT("Hail the Hood and lower our shields"), TEXT("hail.open shields.down"), nullptr },
			FMany{ TEXT("Tell the Hood we mean no harm, and lower our shields"), TEXT("hail.say:1 shields.down"), nullptr },
			FMany{ TEXT("Tell the Hood to join us and raise the shields"), TEXT("company.ask shields.up"), nullptr },
			FMany{ TEXT("Order the Hood to stand down. Fire!"), TEXT(""), nullptr },
			// Whom we do not know is called: nobody lowers the shields or fires for that. For anything else it does no harm.
			FMany{ TEXT("Pirate, stand down"), TEXT(""), nullptr },
			FMany{ TEXT("Freighter, stand down"), TEXT(""), nullptr },
			FMany{ TEXT("Intruder, lower the shields"), TEXT(""), nullptr },
			FMany{ TEXT("Stranger, lower shields"), TEXT(""), nullptr },
			FMany{ TEXT("Starbase, lower shields"), TEXT(""), nullptr },
			FMany{ TEXT("Stand down, pirate"), TEXT(""), nullptr },
			FMany{ TEXT("Commander Kang, lower shields"), TEXT(""), nullptr },
			FMany{ TEXT("Qorvath, stand down"), TEXT(""), nullptr },
			FMany{ TEXT("Disregard, lower the shields"), TEXT(""), nullptr },
			FMany{ TEXT("Eventually, fire"), TEXT(""), nullptr },
			FMany{ TEXT("Engineering fire!"), TEXT(""), nullptr },
			FMany{ TEXT("Barclay, raise the shields"), TEXT("shields.up"), nullptr },
			FMany{ TEXT("Mr. Barclay, warp six"), TEXT("helm.warp:6"), nullptr },
			FMany{ TEXT("Worf, fire torpedoes"), TEXT("weapons.torpedo"), nullptr },
			FMany{ TEXT("Mr. Worf, lower the shields"), TEXT("shields.down"), nullptr },
			FMany{ TEXT("Scotty, stand down"), TEXT("alert.green"), nullptr },
			FMany{ TEXT("Tactical, fire!"), TEXT("weapons.phasers"), nullptr },
			FMany{ TEXT("Commander, stand down"), TEXT("alert.green"), nullptr },
			FMany{ TEXT("Number One, lower the shields"), TEXT("shields.down"), nullptr },
			// Nobody is fired on for a question.
			FMany{ TEXT("Will you fire on the Long Haul?"), TEXT(""), nullptr },
			FMany{ TEXT("Can you fire?"), TEXT(""), nullptr },
			FMany{ TEXT("Could you fire torpedoes"), TEXT(""), nullptr },
			FMany{ TEXT("Would you hold your fire?"), TEXT("weapons.cease"), nullptr },
			FMany{ TEXT("Could you lower the shields?"), TEXT("shields.down"), nullptr },
			// Fire is held wherever in it that is said, and whoever is called after it.
			FMany{ TEXT("No, cease fire"), TEXT("weapons.cease"), nullptr },
			FMany{ TEXT("Wait, hold fire"), TEXT("weapons.cease"), nullptr },
			FMany{ TEXT("She has surrendered, cease fire"), TEXT("weapons.cease"), nullptr },
			FMany{ TEXT("Raise shields, but don't fire"), TEXT("weapons.cease"), nullptr },
			FMany{ TEXT("I said cease fire!"), TEXT("weapons.cease"), nullptr },
			FMany{ TEXT("Unless they attack, hold your fire"), TEXT("weapons.cease"), nullptr },
			FMany{ TEXT("Cease fire Mr. Sorek"), TEXT("weapons.cease"), nullptr },
			FMany{ TEXT("Hold your fire Mr. Sorek"), TEXT("weapons.cease"), nullptr },
			FMany{ TEXT("Cease fire immediately"), TEXT("weapons.cease"), nullptr },
			FMany{ TEXT("Don't open fire"), TEXT("weapons.cease"), nullptr },
			FMany{ TEXT("Hold your fire until they strike. Lower shields."), TEXT("weapons.cease"), nullptr },
			FMany{ TEXT("No cease fire"), TEXT(""), nullptr },
			FMany{ TEXT("There will be no cease fire"), TEXT(""), nullptr },
			FMany{ TEXT("I never said cease fire"), TEXT(""), nullptr },
			FMany{ TEXT("Who said cease fire"), TEXT(""), nullptr },
			FMany{ TEXT("No, don't fire"), TEXT("weapons.cease"), nullptr },
			FMany{ TEXT("Stop the fire on deck six"), TEXT(""), nullptr },
			FMany{ TEXT("Stop firing on deck six"), TEXT("weapons.cease"), nullptr },
			FMany{ TEXT("Hold your fire until every one of them has turned and run and there is nobody left out there who means us any harm at all"), TEXT("weapons.cease"), nullptr },
			FMany{ TEXT("I just said cease fire!"), TEXT("weapons.cease"), nullptr },
			FMany{ TEXT("I already said cease fire!"), TEXT("weapons.cease"), nullptr },
			FMany{ TEXT("Fire! No, stop the fire!"), TEXT("weapons.cease"), nullptr },
			FMany{ TEXT("Stop the fire on the Hood!"), TEXT("weapons.cease"), nullptr },
			FMany{ TEXT("Stop the fire in engineering"), TEXT(""), nullptr },
			FMany{ TEXT("No no cease fire"), TEXT("weapons.cease"), nullptr },
			FMany{ TEXT("Tell everyone to cease fire"), TEXT("weapons.cease"), nullptr },
			FMany{ TEXT("Tell Mr. Sulu to come about"), TEXT("helm.about"), nullptr },
			FMany{ TEXT("Fire immediately"), TEXT("weapons.phasers"), nullptr },
			FMany{ TEXT("Raise the shields immediately"), TEXT("shields.up"), nullptr },
			FMany{ TEXT("Raise the shields at once"), TEXT("shields.up"), nullptr },
			FMany{ TEXT("Hold your fire at once"), TEXT("weapons.cease"), nullptr },
			FMany{ TEXT("Tell everyone not to fire"), TEXT("weapons.cease"), nullptr },
			FMany{ TEXT("Tell everyone to hold their fire"), TEXT("weapons.cease"), nullptr },
			FMany{ TEXT("Tell tactical to hold fire"), TEXT("weapons.cease"), nullptr },
			FMany{ TEXT("Warn everyone to hold fire"), TEXT("weapons.cease"), nullptr },
			FMany{ TEXT("Warn all hands to cease fire"), TEXT("weapons.cease"), nullptr },
			FMany{ TEXT("Warn all hands, red alert!"), TEXT("alert.red"), nullptr },
			FMany{ TEXT("Warn the crew, shields up"), TEXT("shields.up"), nullptr },
			FMany{ TEXT("Tell the team to cease fire"), TEXT("weapons.cease"), nullptr },
			FMany{ TEXT("Tell the crew to cease fire"), TEXT("weapons.cease"), nullptr },
			FMany{ TEXT("Is the cease fire holding"), TEXT(""), nullptr },
			FMany{ TEXT("They will not cease fire"), TEXT(""), nullptr },
			FMany{ TEXT("Klingon, tell your ships to cease fire"), TEXT(""), nullptr },
			// And what else had been refused.
			FMany{ TEXT("Klingons, red alert!"), TEXT("alert.red"), nullptr },
			FMany{ TEXT("Red alert, Klingons!"), TEXT("alert.red"), nullptr },
			FMany{ TEXT("Klingons, lower the shields"), TEXT(""), nullptr },
			FMany{ TEXT("Klingons, all stop"), TEXT(""), nullptr },
			FMany{ TEXT("Worf. Raise shields."), TEXT("shields.up"), nullptr },
			FMany{ TEXT("Sulu! Hard to port!"), TEXT("helm.turn"), nullptr },
			FMany{ TEXT("Everyone, stand down"), TEXT("alert.green"), nullptr },
			FMany{ TEXT("Stand down, everyone"), TEXT("alert.green"), nullptr },
			FMany{ TEXT("Sir, fire"), TEXT("weapons.phasers"), nullptr },
			FMany{ TEXT("Fire, quickly!"), TEXT("weapons.phasers"), nullptr },
			FMany{ TEXT("Engine room fire!"), TEXT(""), nullptr },
			FMany{ TEXT("Klingons! Shields up! Fire!"), TEXT("shields.up weapons.phasers"), nullptr },
			FMany{ TEXT("Hail the Hood and stand down from red alert"), TEXT("hail.open alert.green"), nullptr },
			FMany{ TEXT("Hail the Hood and cancel red alert"), TEXT("hail.open alert.green"), nullptr },
			FMany{ TEXT("Brace! Shields up!"), TEXT("shields.up"), nullptr },
			FMany{ TEXT("Brace yourselves! Shields up!"), TEXT("shields.up"), nullptr },
			FMany{ TEXT("Fire phasers and torpedoes"), TEXT("weapons.phasers weapons.torpedo"), nullptr },
			FMany{ TEXT("Fire torpedoes and phasers"), TEXT("weapons.torpedo weapons.phasers"), nullptr },
			FMany{ TEXT("Fire phasers and torpedoes at the Long Haul"), TEXT("weapons.phasers weapons.torpedo"), Haul }, FMany{ TEXT("Target the Hood, fire phasers and photon torpedoes"), TEXT("target.this weapons.phasers weapons.torpedo"), Hood },
			FMany{ TEXT("Fire phasers and torpedoes at the Long Haul, then target her"), TEXT("weapons.phasers weapons.torpedo target.this"), Haul }, FMany{ TEXT("Target the Hood, fire phasers and torpedoes at the Long Haul"), TEXT(""), nullptr },
			// And one of ours is, before, after or between.
			FMany{ TEXT("Raise the shields, Worf"), TEXT("shields.up"), nullptr }, FMany{ TEXT("Raise the shields, Mr. Worf, and hail the Hood"), TEXT("shields.up hail.open"), nullptr }, FMany{ TEXT("Tactical! Raise the shields"), TEXT("shields.up"), nullptr }, FMany{ TEXT("Raise the shields, and helm hard to port"), TEXT("shields.up helm.turn"), nullptr }, FMany{ TEXT("Thank you. Raise the shields"), TEXT("shields.up"), nullptr }, FMany{ TEXT("Captain, raise the shields"), TEXT("shields.up"), nullptr },
			// One thing and the other way about.
			FMany{ TEXT("Shut down the warp drive"), TEXT("helm.warpoff"), nullptr }, FMany{ TEXT("Cut impulse"), TEXT("helm.stop"), nullptr }, FMany{ TEXT("Stop the impulse engines"), TEXT("helm.stop"), nullptr }, FMany{ TEXT("Reverse, half impulse"), TEXT("helm.reverse:0.5"), nullptr }, FMany{ TEXT("Divert power from weapons to shields"), TEXT("power.route"), nullptr }, FMany{ TEXT("Cancel the weapons lock"), TEXT("target.clear"), nullptr }, FMany{ TEXT("Close the channel"), TEXT("hail.close"), nullptr }, FMany{ TEXT("Take off"), TEXT("helm.liftoff"), nullptr },
			// Headings as they are said.
			FMany{ TEXT("Come to two seventy"), TEXT("helm.to:270"), nullptr }, FMany{ TEXT("Heading three fifteen mark ten"), TEXT("helm.to:315"), nullptr }, FMany{ TEXT("Come left to 270"), TEXT("helm.to:270"), nullptr }, FMany{ TEXT("Come about to heading 090"), TEXT("helm.to:90"), nullptr }, FMany{ TEXT("Bring her to 213 mark 15"), TEXT("helm.to:213"), nullptr }, FMany{ TEXT("Bring her to course 213"), TEXT("helm.to:213"), nullptr }, FMany{ TEXT("213 mark -15"), TEXT("helm.to:213"), nullptr }, FMany{ TEXT("Ahead 12.5%"), TEXT("helm.impulse:0.125"), nullptr },
			// A name with the words of an order in it is a name.
			FMany{ TEXT("Take us to the Slow and Steady"), TEXT("course.go"), Slow }, FMany{ TEXT("Hail A Port in a Storm"), TEXT("hail.open"), Ballast }, FMany{ TEXT("Put our nose on the Slow and Steady and go to yellow alert"), TEXT("helm.nose alert.yellow"), Slow } })
		{
			TArray<FOrder> All; ReadAll(Us, C.Said, All); FString Is; for (const FOrder& X : All) { Is += (Is.IsEmpty() ? TEXT("") : TEXT(" ")) + X.Id.ToString() + (X.A != 0.0 ? FString::Printf(TEXT(":%.4g"), X.A) : FString()); }
			TestEqual(*FString::Printf(TEXT("\"%s\""), C.Said), Is, FString(C.Ids)); OnBoard(C.Said, All); if (C.Of) { TestTrue(*FString::Printf(TEXT("\"%s\": of whom"), C.Said), All.Num() > 0 && !All.ContainsByPredicate([&](const FOrder& X) { return X.Of.Get() != C.Of && !X.Is(TEXT("alert.yellow")); })); }
		}
		TArray<FOrder> All; TestTrue(TEXT("Below the plane it counts down from 360"), ReadAll(Us, TEXT("213 mark -15"), All) && All[0].B == 345.0);
	}
	// "Her" is whoever we have been about: the one locked on before the one on the channel, and that before the course.
	FOrder O; M.Hud->NavTarget = Haul; TestTrue(TEXT("The one we steer for"), Read(Us, TEXT("hail her"), O) && O.Of == Haul);
	M.Hud->OnChannel = Hood; TestTrue(TEXT("The one we speak to"), Read(Us, TEXT("scan her"), O) && O.Of == Hood);
	for (const TCHAR* Quietly : { TEXT("Scan her quietly"), TEXT("Quietly scan her"), TEXT("Run a quiet scan"), TEXT("Scan her without being noticed"), TEXT("Have a quiet look at her") }) { TestTrue(Quietly, Read(Us, Quietly, O) && O.Is(TEXT("scan.quiet")) && O.Of == Hood); }
	for (const TCHAR* Tuned : { TEXT("Match phasers to her shields"), TEXT("Find the frequency of her shields"), TEXT("Get me her shield frequency") }) { TestTrue(Tuned, Read(Us, Tuned, O) && O.Is(TEXT("scan.match")) && O.Of == Hood); }
	TestFalse(TEXT("Ours is no secret of hers"), Read(Us, TEXT("Find our shield frequency"), O)); TestTrue(TEXT("but they are our phasers"), Read(Us, TEXT("Match our phasers to her shield frequencies"), O) && O.Is(TEXT("scan.match")));
	for (const TCHAR* Off : { TEXT("Stop the scan"), TEXT("Stop scanning"), TEXT("Stop scanning her"), TEXT("Stop the quiet scan"), TEXT("Call off the scan"), TEXT("Break off the scan"), TEXT("Belay the scan"), TEXT("Cancel the scan of the Hood") }) { TestTrue(Off, Read(Us, Off, O) && O.Is(TEXT("scan.stop"))); }
	// No world is "her" to whoever wants a ship: with a course laid for one it is the ship there is.
	{
		FHelmStage N(TEXT("SlonkOrdersWorldHer"), 1.f); AProceduralStarship* One = N.Add(EStarshipClass::D7, TEXT("IKS Kesh"), FVector(60.0, 0.0, 0.0)); APlanetBody* World = N.World->SpawnActor<APlanetBody>(FVector(0.0, 5.0e9, 0.0), FRotator::ZeroRotator); World->RadiusKm = 6000.f; N.Us->Watch->TickComponent(0.25f, LEVELTICK_All, nullptr); N.Hud->GetNavObjects(true); N.Hud->NavTarget = World;
		for (const TCHAR* Of : { TEXT("Scan her"), TEXT("Scan that ship"), TEXT("Scan her quietly"), TEXT("Match phasers to her shields") }) { { const bool b = Read(*N.Us, Of, O); TestTrue(*FString::Printf(TEXT("%s: %s"), Of, O.Of.IsValid() ? *O.Of->GetName() : TEXT("nobody")), b && O.Of == One); } } TestTrue(TEXT("It is what we steer for that is scanned"), Read(*N.Us, TEXT("Scan it"), O) && O.Of == World); One->Destroy(); N.Hud->GetNavObjects(true); TestTrue(TEXT("With no ship about, a world may be her"), Read(*N.Us, TEXT("Scan her"), O) && O.Of == World);
	}
	// A ship out of reach of the sensors is not meant; what we are locked on is, whatever it is. And of two about as near one has to be asked which, but not to stop the one scan there is.
	{
		FHelmStage N(TEXT("SlonkOrdersScanWhat"), 1.f); AProceduralStarship* Far = N.Add(EStarshipClass::Freighter, TEXT("Windfall"), FVector(9.0e5, 0.0, 0.0)); APlanetBody* World = N.World->SpawnActor<APlanetBody>(FVector(0.0, 5.0e9, 0.0), FRotator::ZeroRotator); World->RadiusKm = 6000.f; N.Us->Watch->TickComponent(0.25f, LEVELTICK_All, nullptr); N.Hud->GetNavObjects(true); N.Hud->NavTarget = World;
		TestTrue(TEXT("The world, not her at the other end of the system"), Read(*N.Us, TEXT("Scan her"), O) && O.Of == World && N.Hud->GetNavObjects().ContainsByPredicate([Far](const FNavObject& X) { return X.Actor == Far; }));
		AProceduralStarship* One = N.Add(EStarshipClass::Freighter, TEXT("Long Haul"), FVector(60.0, 0.0, 0.0), 8), *Two = N.Add(EStarshipClass::Freighter, TEXT("Red Sky"), FVector(0.0, 70.0, 0.0), 9); N.Us->Watch->TickComponent(0.25f, LEVELTICK_All, nullptr); N.Hud->GetNavObjects(true);
		TestFalse(TEXT("Which of them?"), Read(*N.Us, TEXT("Scan her"), O)); Give(*N.Us, FOrder(TEXT("scan.this"), One)); for (const TCHAR* Off : { TEXT("Stop scanning her"), TEXT("Call off the scan of her"), TEXT("Stop scanning that ship"), TEXT("Stop scanning that"), TEXT("Stop scanning the contact"), TEXT("Stop scanning the Long Haul") }) { TestTrue(Off, Read(*N.Us, Off, O) && O.Is(TEXT("scan.stop"))); } TestTrue(TEXT("And it stops"), Hear(*N.Us, TEXT("Stop scanning her")) && !N.Us->Scanner->IsBusy());
		ASpaceTarget* Rock = N.World->SpawnActor<ASpaceTarget>(FVector(4.0e6, 0.0, 0.0), FRotator::ZeroRotator); N.Us->Weapons->LockedTarget = Rock; for (const TCHAR* Of : { TEXT("Scan the target"), TEXT("Scan her"), TEXT("Scan it") }) { TestTrue(Of, Read(*N.Us, Of, O) && O.Of == Rock); } TestTrue(TEXT("Nor are the nearest ship's shields the target's"), Read(*N.Us, TEXT("Match phasers to the target's shields"), O) && O.Is(TEXT("scan.match")) && O.Of == Rock && Why(*N.Us, O).Contains(TEXT("nothing there"))); TestTrue(TEXT("Run a passive scan"), Read(*N.Us, TEXT("Run a passive scan"), O) && O.Of == Rock);
		// With none in reach but one, whose shields they are is no question.
		N.Us->Weapons->LockedTarget = nullptr; Two->SetActorLocation(FVector(0.0, 9.0e10, 0.0)); N.Hud->GetNavObjects(true); TestTrue(TEXT("Hers, who is here"), Read(*N.Us, TEXT("Match phasers to her shields"), O) && O.Of == One);
	}
	// By the sort of ship that she is: the one that we are about, or that is at us, before another that happens to be nearer.
	{
		FHelmStage N(TEXT("SlonkOrdersSorts"), 1.f); AProceduralStarship* Kesh = N.Add(EStarshipClass::D7, TEXT("IKS Kesh"), FVector(60.0, 0.0, 0.0)), *Tal = N.Add(EStarshipClass::VulcanCruiser, TEXT("T'Lar"), FVector(0.0, 30.0, 0.0), 8), *Bird = N.Add(EStarshipClass::RomulanBirdOfPrey, TEXT("Vesper"), FVector(0.0, -90.0, 0.0), 9), *Trade = N.Add(EStarshipClass::OrionMerchant, TEXT("Red Sky"), FVector(-40.0, 0.0, 0.0), 10);
		for (AProceduralStarship* S : { Kesh, Tal, Bird, Trade }) { N.Us->Watch->NoteScan(S); } for (int32 i = 0; i < 5; ++i) { N.Us->Watch->TickComponent(0.25f, LEVELTICK_All, nullptr); } N.Hud->GetNavObjects(true);
		auto Is = [&](const TCHAR* Words, const AActor* Of) { const bool b = Read(*N.Us, Words, O); TestTrue(*FString::Printf(TEXT("\"%s\": %s"), Words, O.Of.IsValid() ? *O.Of->GetName() : TEXT("nobody")), b && O.Of == Of); };
		Is(TEXT("Scan the cruiser"), Tal); Is(TEXT("Scan the battlecruiser"), Kesh); Is(TEXT("Scan the bird of prey"), Bird); Is(TEXT("Hail the merchant"), Trade); Is(TEXT("Scan that freighter"), Trade); N.Us->Weapons->LockedTarget = Kesh; Is(TEXT("Fire on the cruiser"), Kesh); N.Us->Weapons->LockedTarget = nullptr;
		Is(TEXT("Match phasers to the Klingon's shields"), Kesh); TestFalse(TEXT("Nobody of that sort"), Read(*N.Us, TEXT("Scan the tug"), O)); TestTrue(TEXT("Told by her sort"), Read(*N.Us, TEXT("Tell the freighter we mean no harm"), O) && O.Is(TEXT("hail.say")) && O.Of == Trade);
	}
	Us.Weapons->LockedTarget = Haul; TestTrue(TEXT("The one we are locked on"), Read(Us, TEXT("take us to her"), O) && O.Of == Haul);
	// What is said to somebody is said to whoever is on the channel, whomever we are locked on; and "stand down" by itself is still for us.
	auto Said = [&](const TCHAR* What, SlonkMind::EHail Is) { return Read(Us, What, O) && O.Is(TEXT("hail.say")) && O.Of == Hood && (int32)O.A == (int32)Is; };
	TestTrue(TEXT("Told to stand down"), Said(TEXT("Tell her to stand down"), SlonkMind::EHail::StandDown)); TestTrue(TEXT("To hold her fire"), Said(TEXT("Tell them to hold their fire"), SlonkMind::EHail::Peace)); TestTrue(TEXT("That we are off"), Said(TEXT("Tell the Klingons we're leaving"), SlonkMind::EHail::Withdraw));
	TestTrue(TEXT("A good day"), Said(TEXT("Give her a good day"), SlonkMind::EHail::Greet)); TestTrue(TEXT("We, not she"), Said(TEXT("Tell them we surrender"), SlonkMind::EHail::Strike)); TestTrue(TEXT("What only her captain would know"), Read(Us, TEXT("Ask her what only her captain would know"), O) && O.Is(TEXT("dark.prove")));
	for (const TCHAR* What : { TEXT("You heard me, stand down!"), TEXT("You heard me. Stand down") }) { TArray<FOrder> All; ReadAll(Us, What, All); TestFalse(*FString::Printf(TEXT("\"%s\" does not let our guard down"), What), All.ContainsByPredicate([](const FOrder& X) { return X.Is(TEXT("alert.green")); })); }
	TestTrue(TEXT("The order is for our own"), Read(Us, TEXT("You heard the order"), O) && O.Is(TEXT("dock.insist")));
	for (const TCHAR* What : { TEXT("You heard the order, Lieutenant"), TEXT("You heard me, Mr. Sulu"), TEXT("You heard the order. That's an order.") }) { TArray<FOrder> All; ReadAll(Us, What, All); TestTrue(*FString::Printf(TEXT("\"%s\" as well (%d)"), What, All.Num()), All.Num() == 1 && All[0].Is(TEXT("dock.insist"))); }
	TestTrue(TEXT("Stand down is for us"), Read(Us, TEXT("Stand down"), O) && O.Is(TEXT("alert.green"))); TestFalse(TEXT("What we make nothing of is not done by us instead"), Read(Us, TEXT("Tell her to raise shields"), O));
	// Said to her face, with her on the channel, it is for her; and what she can make nothing of is not done by us.
	for (const TCHAR* What : { TEXT("Will you stand down?"), TEXT("You stand down!"), TEXT("Stand down, Klingon"), TEXT("Captain, stand down"), TEXT("Well, Captain, stand down"), TEXT("Stand down, Captain, please"), TEXT("I want you to stand down"), TEXT("Could you stand down?"), TEXT("Lower your shields, Klingon"), TEXT("Will you lower shields?"), TEXT("Klingon! Lower your shields!"), TEXT("All right, Klingon, stand down") }) { TestTrue(*FString::Printf(TEXT("\"%s\" is for her"), What), Said(What, SlonkMind::EHail::StandDown)); }
	for (const TCHAR* What : { TEXT("You raise the shields"), TEXT("Could you go to condition green?"), TEXT("Klingon, raise the shields") }) { TArray<FOrder> All; TestFalse(*FString::Printf(TEXT("\"%s\" is nothing to us"), What), ReadAll(Us, What, All)); }
	// With somebody on the channel "you" may be she, and so may "Captain" and "Commander": then no shot is fired and no guard let down.
	for (const TCHAR* What : { TEXT("Order the Klingons to stand down and lower shields"), TEXT("Tell the Klingons to cease fire and stand down"), TEXT("Commander Kang, lower shields"), TEXT("Commander, go to condition green"), TEXT("Captain, go to condition green"), TEXT("Will you fire on the Long Haul?"), TEXT("Can you fire?"), TEXT("I want you to fire"), TEXT("Captain, fire!"), TEXT("Sir, stand down"), TEXT("Sir stand down"), TEXT("Lower the shields sir"), TEXT("Sir, lower the shields"), TEXT("Sir, go to condition green") }) { TArray<FOrder> All; ReadAll(Us, What, All); TestFalse(*FString::Printf(TEXT("\"%s\" lays nobody open"), What), All.ContainsByPredicate([](const FOrder& X) { return X.Is(TEXT("alert.green")) || X.Is(TEXT("shields.down")) || X.Is(TEXT("weapons.phasers")) || X.Is(TEXT("weapons.torpedo")); })); }
	for (const TCHAR* What : { TEXT("I want you to hold your fire"), TEXT("Would you stop firing") }) { TArray<FOrder> All; TestTrue(*FString::Printf(TEXT("\"%s\": nobody shoots, whoever it was for"), What), ReadAll(Us, What, All) && All.ContainsByPredicate([](const FOrder& X) { return X.Is(TEXT("weapons.cease")); })); }
	for (const TCHAR* What : { TEXT("Thank you, Captain. Close the channel."), TEXT("Close the channel, Captain") }) { TestTrue(*FString::Printf(TEXT("\"%s\""), What), Read(Us, What, O) && O.Is(TEXT("hail.close"))); }
	TestTrue(TEXT("Cried out, whoever is on the channel"), Read(Us, TEXT("Klingons! Red alert!"), O) && O.Is(TEXT("alert.red")));
	TestTrue(TEXT("Our own commander is ours, whoever is on the channel"), Read(Us, TEXT("Raise the shields, Commander"), O) && O.Is(TEXT("shields.up"))); TestTrue(TEXT("Would you do it: we would"), Read(Us, TEXT("Would you raise the shields?"), O) && O.Is(TEXT("shields.up")));
	// Fire is held though the rest of it was not made out, and the rest is asked for again.
	{ TArray<FOrder> All; FString Again; TestTrue(TEXT("Held"), ReadAll(Us, TEXT("Cease fire! Tea, Earl Grey, hot."), All, &Again) && All.Num() == 1 && All[0].Is(TEXT("weapons.cease"))); TestTrue(*Again, Again.Contains(TEXT("the rest again"))); Again.Reset(); TestTrue(TEXT("Nothing is asked for that was heard"), ReadAll(Us, TEXT("Cease fire! Raise the shields."), All, &Again) && All.Num() == 2 && Again.IsEmpty()); }
	{ TArray<FOrder> All; FString Again; TestTrue(TEXT("Held for now"), ReadAll(Us, TEXT("Hold your fire for now, raise shields"), All, &Again) && All.Num() == 1 && All[0].A == 0.0); TestTrue(TEXT("What came after the comma is asked for again"), Again.Contains(TEXT("the rest again"))); Again.Reset(); ReadAll(Us, TEXT("Hold your fire until they turn"), All, &Again); TestTrue(TEXT("With nothing after it nothing is asked"), All.Num() == 1 && Again.IsEmpty()); ReadAll(Us, TEXT("Defiant, lower shields"), All, &Again); TestEqual(TEXT("She is nowhere about"), Again, FString(TEXT("I know of no \"Defiant\", Captain. Say again?"))); }
	{
		auto Answered = [&](const TCHAR* What) { TArray<FOrder> All; FString Is; ReadAll(Us, What, All, &Is); return Is; };
		TestEqual(TEXT("Taken back"), Answered(TEXT("Fire! Belay that!")), FString(TEXT("Belayed, Captain."))); TestEqual(TEXT("Called by a name we do not know"), Answered(TEXT("Kang, lower the shields")), FString(TEXT("I know of no \"Kang\", Captain. Say again?")));
		for (const TCHAR* What : { TEXT("Cease fire Mr. Sorek"), TEXT("Cease fire immediately"), TEXT("I said cease fire!"), TEXT("No, cease fire") }) { TestTrue(*FString::Printf(TEXT("\"%s\": all of it was heard"), What), Answered(What).IsEmpty()); }
		for (const TCHAR* What : { TEXT("Raise shields, but don't fire"), TEXT("Hold your fire until I say so and raise shields"), TEXT("Cease fire on the Hood and the Defiant") }) { TestTrue(*FString::Printf(TEXT("\"%s\": and the rest"), What), Answered(What).Contains(TEXT("the rest again"))); }
		// What was taken back is not what is fired at.
		{ TArray<FOrder> All; ReadAll(Us, TEXT("Target the Long Haul. Belay that. Fire"), All); TestTrue(TEXT("Nobody by name"), All.Num() == 1 && All[0].Is(TEXT("weapons.phasers")) && All[0].Of != Haul); }
		// One of ours with an apostrophe in the name.
		if (Us.Systems && Us.Systems->GetOfficers().Num() > 0) { for (const FOfficer& P : Us.Systems->GetOfficers()) { if (P.Name.Contains(TEXT("'"))) { TArray<FString> Its; P.Name.ParseIntoArrayWS(Its); TArray<FOrder> All; TestTrue(*P.Name, ReadAll(Us, Its.Last() + TEXT(", lower the shields"), All) && All.Num() == 1); All.Reset(); TestFalse(TEXT("A ship of that name"), ReadAll(Us, TEXT("Tell the ") + Its.Last() + TEXT(" to lower the shields"), All)); All.Reset(); TestTrue(TEXT("and not the officer"), ReadAll(Us, TEXT("Tell ") + Its.Last() + TEXT(" to lower the shields"), All) && All.Num() == 1); } } }
		// (However long it is, it is done with at once. The best of three: the other tests may have the processor.)
		FString Long; for (int32 i = 0; i < 24; ++i) { Long += TEXT("stand down, surrender, "); } FString Ramble; for (int32 i = 0; i < 40; ++i) { Ramble += TEXT("we go on and on "); }
		double Took = 1.0e9; for (int32 Try = 0; Try < 3 && Took >= 0.5; ++Try) { const double At = FPlatformTime::Seconds(); Answered(*(TEXT("You ") + Long)); Answered(*(TEXT("Will you ") + Long + TEXT("tea"))); Answered(*Ramble); Took = FMath::Min(Took, FPlatformTime::Seconds() - At); }
		 AddInfo(FString::Printf(TEXT("Three long rambles in %.0f ms"), Took * 1000.0)); TestTrue(TEXT("At once"), Took < 0.5);
	}
	// (A word in the middle of a name is not the name, nor is a name found within another word.)
	TestTrue(TEXT("No ship is called haul"), Whom(Us, TEXT("overhauled")) == nullptr);
	return true;
}

// What stands in a list or on the display can be said as it stands, and is understood as the same.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkOrdersAsWrittenTest, "Slonk.Orders.AsWritten", SLONK_TEST_FLAGS)
bool FSlonkOrdersAsWrittenTest::RunTest(const FString& Parameters)
{
	FHelmStage M(TEXT("SlonkOrdersWritten")); AStarshipPawn& Us = *M.Us; AProceduralStarship* Hood = M.Add(EStarshipClass::Excelsior, TEXT("USS Hood"), FVector(0.0, 20.0, 0.0));
	Us.Weapons->LockedTarget = Hood;
	M.Hud->OnChannel = Hood;
	// (As with the mission board up, and somebody reading from it.)
	TGuardValue<uint32> Board(WhenToo, When::All & ~When::Asks);
	TSet<FName> Own = { TEXT("company.order"), TEXT("helm.dir"), TEXT("mission.show"), TEXT("mission.send"), TEXT("mission.keep"), TEXT("popup.answer") };   // (choices among several, that are pointed at; said in the captain's own words by whoever wants to)
	for (const FName Id : All())
	{
		FOrder O; O.Id = Id;
		if (Id == TEXT("helm.turn")) { O.B = -20.0; } if (Id == TEXT("helm.to")) { O.A = 213.0; O.B = 15.0; } if (Id == TEXT("helm.impulse")) { O.A = 0.25; } if (Id == TEXT("helm.warp")) { O.A = 6.0; } if (Id == TEXT("helm.range")) { O.A = 5000.0; }
		if (Id == TEXT("mission.choose") || Id == TEXT("page.open")) { O.A = 2.0; } if (Id == TEXT("mission.page") || Id == TEXT("page.step")) { O.A = 1.0; } if (Id == TEXT("page.scroll")) { O.A = 0.8; }
		if (Id == TEXT("target.part")) { O.A = O.B = 1.0; } if (Id == TEXT("target.this") || Id == TEXT("target.part") || Id == TEXT("hail.open") || Id == TEXT("scan.this") || Id == TEXT("scan.quiet") || Id == TEXT("scan.match") || Id == TEXT("tractor.on") || Id == TEXT("course.lay") || Id == TEXT("course.go") || Id == TEXT("helm.nose") || Id == TEXT("orbit.hold") || Id == TEXT("hail.say") || Id == TEXT("company.ask") || Id == TEXT("dark.prove") || Id == TEXT("dark.accuse")) { O.Of = Hood; }
		const FString Said = Say(Us, O); TestFalse(*FString::Printf(TEXT("%s has words"), *Id.ToString()), Said.IsEmpty()); TestFalse(*FString::Printf(TEXT("%s has a short word"), *Id.ToString()), Short(Us, O).IsEmpty());
		// (What is done with a thing that is on no chart is said of one that is listed: Slonk.Readings.Said has one of each.)
		if (Own.Contains(Id) || Id.ToString().StartsWith(TEXT("reading."))) { continue; }
		FOrder Back; TestTrue(*FString::Printf(TEXT("%s: \"%s\" is made out"), *Id.ToString(), *Said), Read(Us, Said, Back)); TestEqual(*FString::Printf(TEXT("\"%s\" is what it was"), *Said), Back.Id.ToString(), Id.ToString());
		TestTrue(*FString::Printf(TEXT("\"%s\": as much of it"), *Said), FMath::IsNearlyEqual(Back.A, O.A, 1.0e-6) && FMath::IsNearlyEqual(Back.B, O.B, 1.0e-6)); if (O.Of.IsValid()) { TestTrue(*FString::Printf(TEXT("\"%s\": of the same"), *Said), Back.Of == O.Of); }
	}
	// Each of the systems, shields, tabs and boards by its own name.
	auto Same = [&](const TCHAR* Id, int32 N) { for (int32 i = 0; i < N; ++i) { FOrder O(Id, nullptr, i), Back; const FString Said = Say(Us, O); TestTrue(*FString::Printf(TEXT("\"%s\""), *Said), Read(Us, Said, Back) && Back == O); } };
	{ FOrder O(TEXT("helm.reverse"), nullptr, 0.5), Back; TestTrue(TEXT("Half astern"), Read(Us, Say(Us, O), Back) && Back == O); O = FOrder(TEXT("course.lay"), Hood, 6.0); TestTrue(TEXT("A course, and how fast"), Read(Us, Say(Us, O), Back) && Back == O); O = FOrder(TEXT("course.go"), Hood, 6.0); TestTrue(TEXT("There, and how fast"), Read(Us, Say(Us, O), Back) && Back == O); }
	// What is said of ships, and of where we were hit, puts nothing on the main viewer.
	for (const TCHAR* What : { TEXT("Put the ship on our port side"), TEXT("Put the ship on the starboard side"), TEXT("Damage on the port side"), TEXT("Contacts on the starboard side"), TEXT("Torpedoes on the port side"), TEXT("Shields to the port side"), TEXT("Send power to the port side"), TEXT("Bring the ship to the port side"), TEXT("Course to the port side") })
	{ TArray<FOrder> All; ReadAll(Us, What, All); TestFalse(*FString::Printf(TEXT("\"%s\" is about no panel"), What), All.ContainsByPredicate([](const FOrder& O) { return O.Id.ToString().StartsWith(TEXT("panel.")); })); }
	Same(TEXT("shields.reinforce"), 4); Same(TEXT("power.to"), (int32)EShipSystem::Count); Same(TEXT("repair.first"), (int32)EShipSystem::Count); Same(TEXT("show"), (int32)ECornerTab::Count); Same(TEXT("board"), NumBoards()); Same(TEXT("panel.mine"), (int32)EBridgePanel::Count); Same(TEXT("panel.viewer"), (int32)EBridgePanel::Count); Same(TEXT("panel.screen"), (int32)EBridgePanel::Count); Same(TEXT("panel.off"), (int32)EBridgePanel::Count); for (const double Half : { 1.0, 2.0 }) { for (const FOrder& O : { FOrder(TEXT("panel.viewer"), nullptr, (double)EBridgePanel::Power, Half), FOrder(TEXT("panel.viewer"), nullptr, -1.0, Half), FOrder(TEXT("viewer.clear"), nullptr, 0.0, Half), FOrder(TEXT("panel.off"), nullptr, (double)EBridgePanel::Map, Half) }) { FOrder Back; const FString Said = Say(Us, O); TestTrue(*FString::Printf(TEXT("\"%s\""), *Said), Read(Us, Said, Back) && Back == O); } }
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkOrdersHelmTest, "Slonk.Orders.Helm", SLONK_TEST_FLAGS)
bool FSlonkOrdersHelmTest::RunTest(const FString& Parameters)
{
	auto Off = [](const AStarshipPawn& Us, const FVector& Dir) { return FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(Us.GetActorForwardVector(), Dir.GetSafeNormal()), -1.0, 1.0))); };
	auto Settle = [](FHelmStage& M, float Most) { M.Seconds = 0.f; while (M.Us->IsComingAbout() && M.Seconds < Most) { M.Frame(); } return M.Seconds; };
	auto Told = [](const AStarshipPawn& Us, const TCHAR* What) { for (const FBridgeLogEntry& L : Us.Systems->GetLog()) { if (L.Text.Contains(What)) { return true; } } return false; };
	{
		FHelmStage M(TEXT("SlonkHelmOrders"), 1.f); AStarshipPawn& Us = *M.Us; Us.Movement->SetThrottle(0.25);
		for (int32 i = 0; i < 48; ++i) { M.Frame(); }
		// To port, and the way that she has on her stays.
		TestTrue(TEXT("Given"), Hear(Us, TEXT("Twenty degrees to port"))); const FVector To = FRotator(0.0, -20.0, 0.0).Vector();
		float T = Settle(M, 30.f); AddInfo(FString::Printf(TEXT("Twenty degrees: %.1f s, %.2f degrees off"), T, Off(Us, To))); TestTrue(TEXT("In good time"), T < 12.f); TestTrue(TEXT("There"), Off(Us, To) < 1.5); TestEqual(TEXT("Still at a quarter"), Us.Movement->Throttle, 0.25, 1.0e-6);
		TestTrue(TEXT("The helm says so"), Told(Us, TEXT("degrees to port, aye")) && Told(Us, TEXT("Steady on 340 mark 0")));
		for (int32 i = 0; i < 48; ++i) { M.Frame(); } TestTrue(*FString::Printf(TEXT("And stays there (%.2f)"), Off(Us, To)), Off(Us, To) < 2.0);
		// A little more is five degrees on, a little less so many back.
		Hear(Us, TEXT("A little more")); Settle(M, 30.f); const double More = Off(Us, FRotator(0.0, -25.0, 0.0).Vector()); TestTrue(*FString::Printf(TEXT("Five more (%.2f)"), More), More < 1.5);
		Hear(Us, TEXT("A little less")); Settle(M, 30.f); const double Less = Off(Us, To); TestTrue(*FString::Printf(TEXT("And back (%.2f)"), Less), Less < 2.0);
		// Given while she is still on her way there it counts from where she is being brought to.
		Hear(Us, TEXT("Come to 040 mark 10")); for (int32 i = 0; i < 24; ++i) { M.Frame(); } Hear(Us, TEXT("a little more")); Settle(M, 30.f); const double Then = Off(Us, FRotator(10.0, 45.0, 0.0).Vector()); TestTrue(*FString::Printf(TEXT("From where she was bound (%.2f)"), Then), Then < 2.0);
		// About.
		const FVector Back = -Us.GetActorForwardVector(); Hear(Us, TEXT("Bring us about")); T = Settle(M, 60.f); AddInfo(FString::Printf(TEXT("About: %.1f s, %.2f degrees off"), T, Off(Us, Back))); TestTrue(TEXT("Right about"), Off(Us, Back) < 2.0 && T < 30.f);
		// Belayed, she is left on whatever heading she has.
		Hear(Us, TEXT("Hard to starboard")); for (int32 i = 0; i < 36; ++i) { M.Frame(); } TestTrue(TEXT("Turning"), Us.IsComingAbout()); TestTrue(TEXT("Belayed"), Hear(Us, TEXT("Belay that"))); TestFalse(TEXT("No more turning"), Us.IsComingAbout()); TestFalse(TEXT("Nothing left to belay"), Hear(Us, TEXT("Belay that")));
		// Her way.
		Hear(Us, TEXT("Ahead three quarters")); TestEqual(TEXT("Three quarters"), Us.Movement->Throttle, 0.75, 1.0e-6); Hear(Us, TEXT("slower")); TestEqual(TEXT("A tenth less"), Us.Movement->Throttle, 0.65, 1.0e-6); Hear(Us, TEXT("All stop")); TestEqual(TEXT("Stopped"), Us.Movement->Throttle, 0.0, 1.0e-6);
		// "Hold our course" while we are making for somewhere is to go on; to belay it is another thing.
		AProceduralStarship* Far = M.Add(EStarshipClass::Freighter, TEXT("Windfall"), FVector(3000.0, 0.0, 0.0)); M.Hud->GetNavObjects(true);
		TestTrue(TEXT("Under way"), Hear(Us, TEXT("Set a course for the Windfall. Engage")) && Us.AutopilotState != 0 && M.Hud->NavTarget == Far); TestTrue(TEXT("and on"), Hear(Us, TEXT("Maintain course")) && Us.AutopilotState != 0); TestTrue(TEXT("till it is belayed"), Hear(Us, TEXT("Belay that")) && Us.AutopilotState == 0);
		// What the rest of a sentence hangs on failing, the rest does not go somewhere else instead.
		Us.Weapons->LockedTarget = Far; AProceduralStarship* Beyond = M.Add(EStarshipClass::Freighter, TEXT("Beyond"), FVector(9.0e5, 0.0, 0.0)); M.Hud->GetNavObjects(true); const int32 Shots = Us.Weapons->TorpedoesCarried;
		TestFalse(TEXT("Too far to lock on"), Hear(Us, TEXT("Target the Beyond and fire torpedoes"))); TestTrue(TEXT("and nobody else is fired on"), Us.Weapons->LockedTarget == Far && Us.Weapons->TorpedoesCarried == Shots && !Us.Weapons->IsFiringPhasers()); Us.Weapons->ClearTarget(); TestNotNull(TEXT("There"), Beyond);
		TestFalse(TEXT("Nor is a torpedo sent off at nothing"), Hear(Us, TEXT("Fire torpedoes"))); TestTrue(TEXT("Not one"), Us.Weapons->TorpedoesCarried == Shots); TestTrue(TEXT("At what?"), Told(Us, TEXT("Fire at what")));
		TestFalse(TEXT("Asked for again"), Hear(Us, TEXT("Tea, Earl Grey, hot"))); TestTrue(TEXT("Say again"), Told(Us, TEXT("Say again")));
	}
	// With nothing said before it "her" is the one ship that is near, whoever else there is far off; and of two it is asked which.
	{
		FHelmStage M(TEXT("SlonkOrdersWhich"), 1.f); AStarshipPawn& Us = *M.Us; AProceduralStarship* D7 = M.Add(EStarshipClass::D7, TEXT("Kesh'dar"), FVector(25.0, 0.0, 0.0)); M.Add(EStarshipClass::Miranda, TEXT("USS Reliant"), FVector(2.0e9, 0.0, 0.0)); for (int32 i = 0; i < 20; ++i) { Us.Watch->TickComponent(0.05f, LEVELTICK_All, nullptr); } M.Hud->GetNavObjects(true); FOrder O;
		TestTrue(TEXT("The one that is near"), Read(Us, TEXT("Hail her"), O) && O.Is(TEXT("hail.open")) && O.Of == D7); TestTrue(TEXT("Whatever she is called"), Read(Us, TEXT("Lock on that ship"), O) && O.Of == D7);
		M.Add(EStarshipClass::Freighter, TEXT("Long Haul"), FVector(28.0, 6.0, 0.0)); for (int32 i = 0; i < 20; ++i) { Us.Watch->TickComponent(0.05f, LEVELTICK_All, nullptr); } M.Hud->GetNavObjects(true);
		TestFalse(TEXT("One of two"), Hear(Us, TEXT("Lock on her"))); TestTrue(TEXT("Which?"), Told(Us, TEXT("Which of them")) && !Told(Us, TEXT("Say again")) && !Us.Weapons->LockedTarget); TestTrue(TEXT("By her name"), Hear(Us, TEXT("Lock on the Long Haul"))); TestTrue(TEXT("and from then on she is her"), Read(Us, TEXT("Scan her"), O) && O.Of == M.Ships.Last());
	}
	// In a held orbit the throttle does nothing: an order for it breaks the orbit, or says why it is not done. And one nobody named is of somewhere near.
	{
		FHelmStage M(TEXT("SlonkHelmOrbit"), 1.f); AStarshipPawn& Us = *M.Us; APlanetBody* World = M.World->SpawnActor<APlanetBody>(FVector(0.0, 5.0e9, 0.0), FRotator::ZeroRotator); World->RadiusKm = 6000.f; M.Hud->GetNavObjects(true); const double R = World->GetRadiusCm();
		Us.SetActorLocation(World->GetActorLocation() + FVector(R * 40.0, 0.0, 0.0)); M.Hud->NavTarget = World; TestFalse(TEXT("From forty radii there is nothing to go round"), Hear(Us, TEXT("Standard orbit"))); TestFalse(TEXT("nor is she carried there"), Us.Movement->bOrbitHold);
		Us.SetActorLocation(World->GetActorLocation() + FVector(R * 2.0, 0.0, 0.0)); M.Hud->NavTarget = nullptr; TestTrue(TEXT("From two there is"), Hear(Us, TEXT("Standard orbit")) && Us.Movement->bOrbitHold && Us.Movement->OrbitBody == World); TestFalse(TEXT("and no course is laid for it"), M.Hud->NavTarget.IsValid());
		TestFalse(TEXT("Faster than an orbit goes"), Hear(Us, TEXT("Faster"))); TestTrue(TEXT("is said to be no use"), Us.Movement->bOrbitHold && Told(Us, TEXT("holding orbit"))); TestTrue(TEXT("Ahead breaks it"), Hear(Us, TEXT("Ahead one quarter")) && !Us.Movement->bOrbitHold && Told(Us, TEXT("Breaking orbit")));
	}
	// Those who are with us are not fired on, whatever is said.
	{
		FHelmStage M(TEXT("SlonkHelmOurs"), 1.f); AStarshipPawn& Us = *M.Us; AProceduralStarship* Hood = M.Add(EStarshipClass::Excelsior, TEXT("USS Hood"), FVector(0.0, 20.0, 0.0)); M.Hud->GetNavObjects(true);
		TestTrue(TEXT("Locked on before she is one of ours"), Hear(Us, TEXT("Target the Hood"))); Us.Company->Ask(*Hood); if (TestNotNull(TEXT("With us"), Us.Company->Find(Hood)))
		{
			const int32 Shots = Us.Weapons->TorpedoesCarried; for (const TCHAR* Said : { TEXT("Fire on the Hood"), TEXT("Fire phasers"), TEXT("Fire torpedoes"), TEXT("Target the Hood") }) { TestFalse(Said, Hear(Us, Said)); }
			TestTrue(TEXT("Not a shot"), !Us.Weapons->IsFiringPhasers() && Us.Weapons->TorpedoesCarried == Shots); TestTrue(TEXT("and why"), Told(Us, TEXT("one of ours")));
		}
	}
	// Her nose on somebody, and kept there as she goes by; till another order.
	{
		FHelmStage M(TEXT("SlonkHelmNose"), 1.f); AStarshipPawn& Us = *M.Us; AProceduralStarship* Hood = M.Add(EStarshipClass::Excelsior, TEXT("USS Hood"), FVector(20.0, -30.0, 0.0)); Hood->SetVelocityOf(FVector(0.0, 2.0e5, 0.0));
		TestTrue(TEXT("Given"), Hear(Us, TEXT("Put our nose on the Hood"))); double Worst = 0.0;
		for (int32 i = 0; i < 24 * 30; ++i) { M.Frame(); if (i > 24 * 12) { Worst = FMath::Max(Worst, Off(Us, Hood->GetActorLocation() - Us.GetActorLocation())); } }
		TestTrue(*FString::Printf(TEXT("Kept on her as she goes by (%.1f degrees at the worst)"), Worst), Worst < 6.0 && Us.GetNoseOn() == Hood);
		TestTrue(TEXT("Steady ends it"), Hear(Us, TEXT("Steady as she goes")) && !Us.IsComingAbout());
	}
	// She comes round at warp as well, and does not leave it.
	{
		FHelmStage M(TEXT("SlonkHelmWarp"), 1.f); AStarshipPawn& Us = *M.Us; Hear(Us, TEXT("Warp two")); for (int32 i = 0; i < 24 * 4; ++i) { M.Frame(); }
		TestTrue(TEXT("At warp"), Us.WarpDrive->IsWarpEngaged()); Hear(Us, TEXT("Thirty degrees to starboard")); const float T = Settle(M, 60.f); const double Left = Off(Us, FRotator(0.0, 30.0, 0.0).Vector());
		AddInfo(FString::Printf(TEXT("Thirty degrees at warp: %.1f s"), T)); TestTrue(*FString::Printf(TEXT("There (%.2f)"), Left), Left < 2.0); TestTrue(TEXT("Still at warp"), Us.WarpDrive->IsWarpEngaged());
		// "Ahead" by itself may be this or that at warp, and is asked about. On her way out of it she is sent back by another warp factor, and not left to drop.
		for (int32 i = 0; i < 24 * 12 && Us.WarpDrive->GetState() != EWarpState::AtWarp; ++i) { Us.WarpDrive->TickComponent(1.f / 24.f, LEVELTICK_All, nullptr); }
		TestFalse(TEXT("Ahead full of what?"), Hear(Us, TEXT("Ahead full"))); TestTrue(TEXT("At warp yet"), Us.WarpDrive->GetState() != EWarpState::Dropping); TestTrue(TEXT("Out of it"), Hear(Us, TEXT("Half impulse")) && Us.WarpDrive->GetState() == EWarpState::Dropping);
		TestTrue(TEXT("and back"), Hear(Us, TEXT("Warp three")) && Us.WarpDrive->IsWarpEngaged() && Us.WarpDrive->GetState() != EWarpState::Dropping);
	}
	// A green hand at the helm is slower about it than an old one.
	{
		float Took[2]; for (int32 i = 0; i < 2; ++i) { FHelmStage M(TEXT("SlonkHelmWits"), 1.f); M.Us->Systems->WitsForTest = i ? 1.f : 0.f; Hear(*M.Us, TEXT("Forty degrees to port")); Took[i] = Settle(M, 60.f); }
		TestTrue(*FString::Printf(TEXT("The green hand %.1f s, the old one %.1f"), Took[0], Took[1]), Took[1] < Took[0]);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkOrdersAboutTest, "Slonk.Orders.About", SLONK_TEST_FLAGS)
bool FSlonkOrdersAboutTest::RunTest(const FString& Parameters)
{
	FHelmStage M(TEXT("SlonkOrdersAbout"), 1.f); AStarshipPawn& Us = *M.Us; AProceduralStarship* Haul = M.Add(EStarshipClass::Freighter, TEXT("Long Haul"), FVector(20.0, 0.0, 0.0)); AProceduralStarship* Far = M.Add(EStarshipClass::Freighter, TEXT("Windfall"), FVector(9.0e5, 0.0, 0.0));
	APlanetBody* World = M.World->SpawnActor<APlanetBody>(FVector(0.0, 5.0e9, 0.0), FRotator::ZeroRotator); World->RadiusKm = 6000.f; M.Hud->GetNavObjects(true);
	auto Can = [&](AActor* A, const TCHAR* Id) { return About(Us, A).ContainsByPredicate([Id](const FOrder& O) { return O.Is(Id); }); };
	auto List = [&](AActor* A) { FString S; for (const FOrder& O : About(Us, A)) { S += (S.IsEmpty() ? TEXT("") : TEXT(", ")) + Short(Us, O); } return S; };
	AddInfo(FString::Printf(TEXT("Near: %s"), *List(Haul))); AddInfo(FString::Printf(TEXT("Far: %s"), *List(Far))); AddInfo(FString::Printf(TEXT("A world: %s"), *List(World)));
	// Everything that is in a list can be given.
	for (AActor* A : TArray<AActor*>{ Haul, Far, World }) { for (const FOrder& O : About(Us, A)) { TestTrue(*FString::Printf(TEXT("\"%s\" can be given"), *Say(Us, O)), Why(Us, O).IsEmpty()); } }
	TestTrue(TEXT("A ship close by: hailed, scanned, locked on, held, gone to"), Can(Haul, TEXT("hail.open")) && Can(Haul, TEXT("scan.this")) && Can(Haul, TEXT("target.this")) && Can(Haul, TEXT("tractor.on")) && Can(Haul, TEXT("course.go")) && Can(Haul, TEXT("course.lay")));
	TestFalse(TEXT("but not fired on by a slip of the hand"), Can(Haul, TEXT("weapons.phasers")) || Can(Haul, TEXT("weapons.torpedo")));
	TestFalse(TEXT("One far off is out of reach of all that"), Can(Far, TEXT("tractor.on")) || Can(Far, TEXT("target.this")) || Can(Far, TEXT("scan.this")));
	TestTrue(TEXT("A world: gone to, held round"), Can(World, TEXT("course.go")) && Can(World, TEXT("orbit.hold"))); TestFalse(TEXT("not hailed, locked on or held"), Can(World, TEXT("hail.open")) || Can(World, TEXT("target.this")) || Can(World, TEXT("tractor.on")));
	// Locked on: now she can be fired on, and let go.
	TestTrue(TEXT("Locked"), Give(Us, FOrder(TEXT("target.this"), Haul)) && Us.Weapons->LockedTarget == Haul); TestTrue(TEXT("Now she can be fired on"), Can(Haul, TEXT("weapons.phasers")) && Can(Haul, TEXT("weapons.torpedo")) && Can(Haul, TEXT("target.clear"))); TestFalse(TEXT("and is not locked twice"), Can(Haul, TEXT("target.this")));
	// The course: laid, it is engaged or cleared; under way, belayed.
	TestTrue(TEXT("Laid"), Give(Us, FOrder(TEXT("course.lay"), Haul)) && M.Hud->NavTarget == Haul); TestTrue(TEXT("Engaged or cleared"), Can(Haul, TEXT("course.engage")) && Can(Haul, TEXT("course.clear")) && !Can(Haul, TEXT("course.lay")));
	TestTrue(TEXT("Under way"), Give(Us, FOrder(TEXT("course.engage"))) && Us.AutopilotState != 0); TestTrue(TEXT("Belayed"), Can(Haul, TEXT("helm.belay")) && Give(Us, FOrder(TEXT("helm.belay"))) && Us.AutopilotState == 0);
	// Holding a place by something is not to steer for it: the course stays as it was laid.
	Us.SetActorLocation(World->GetActorLocation() + FVector(World->GetRadiusCm() * 2.0, 0.0, 0.0)); TestTrue(TEXT("Round the world"), Give(Us, FOrder(TEXT("orbit.hold"), World)) && Us.Movement->bOrbitHold && Us.Movement->OrbitBody == World); TestTrue(TEXT("The course is still for the ship"), M.Hud->NavTarget == Haul); TestTrue(TEXT("Broken off"), Can(World, TEXT("orbit.leave")) && Give(Us, FOrder(TEXT("orbit.leave"))) && !Us.Movement->bOrbitHold);
	// What cannot be done is not done, and is said.
	const int32 Before = Us.Systems->GetLog().Num(); TestFalse(TEXT("Out of the beam's reach"), Give(Us, FOrder(TEXT("tractor.on"), Far))); TestFalse(TEXT("No beam"), Us.TractorBeam->IsBeamActive()); TestTrue(TEXT("And why"), Us.Systems->GetLog().Num() > Before);
	{ const FVector Was = Us.GetActorLocation(); Us.SetActorLocation(World->GetActorLocation() + FVector(World->GetRadiusCm() * 30.0, 0.0, 0.0)); TestFalse(TEXT("From far off there is no orbit to be held"), Can(World, TEXT("orbit.hold"))); Us.SetActorLocation(Was); }
	// Something that has gone.
	FOrder Gone(TEXT("target.this"), Far); Far->Destroy(); CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS); M.Ships.Remove(Far); TestFalse(TEXT("Gone"), Why(Us, Gone).IsEmpty());
	// The captain out of the chair: our own ship is then one of the things about, and the nearest of all of them; but it is not she whom anybody on her bridge means.
	{
		FHelmStage K(TEXT("SlonkOrdersAfoot"), 1.f); AProceduralStarship* By = K.Add(EStarshipClass::Freighter, TEXT("Long Haul"), FVector(20.0, 3.0, 0.0)); APersonPawn* Afoot = K.World->SpawnActor<APersonPawn>(); K.Us->ActivePerson = Afoot; K.Captain->Possess(Afoot); if (!K.World->GetFirstPlayerController()) { K.World->AddController(K.Captain); } K.Hud->GetNavObjects(true); for (int32 i = 0; i < 40; ++i) { K.Us->Watch->TickComponent(0.05f, LEVELTICK_All, nullptr); }
		const FNavObject* Ours = K.Hud->GetNavObjects(true).FindByPredicate([&](const FNavObject& O) { return O.Actor == K.Us; }); if (TestNotNull(TEXT("She is one of them"), Ours))
		{
			const FString Name = Ours->Label; FOrder O; K.Hud->NavTarget = K.Us; for (const TCHAR* Said : { TEXT("Scan the nearest ship"), TEXT("Hail the nearest ship"), TEXT("Follow the nearest ship"), TEXT("Hail her"), TEXT("Lock on that ship") }) { TestTrue(Said, Read(*K.Us, Said, O) && O.Of == By); }
			TestFalse(TEXT("No place is kept by herself"), K.Us->WhyNoPlace(K.Us, AStarshipPawn::EHelmPlace::Side).IsEmpty());
			TestTrue(TEXT("Nor by her name"), !Read(*K.Us, TEXT("Scan the ") + Name, O) || O.Of != K.Us); const FAround Around = FAround::Of(*K.Us); TestTrue(TEXT("nor is it listened for"), Around.Things.Contains(TEXT("Long Haul")) && !Around.Things.Contains(Name));
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkCornerTurnTest, "Slonk.Orders.CornerTurn", SLONK_TEST_FLAGS)
bool FSlonkCornerTurnTest::RunTest(const FString& Parameters)
{
	using enum ECornerTab; const uint32 Fight = FCornerTurn::Bit(Tactical), Hailed = FCornerTurn::Bit(Comms);
	auto Run = [](FCornerTurn& C, float Seconds, uint32 Needs, bool bByItself = true) { for (float T = 0.f; T < Seconds; T += 0.1f) { C.Tick(0.1f, Needs, bByItself); } };
	{ FCornerTurn C; Run(C, 1.f, 0); TestTrue(TEXT("The map to begin with"), C.Now() == Map); Run(C, 0.2f, Fight); TestTrue(TEXT("Fired on: tactical"), C.Now() == Tactical && C.IsCalled()); Run(C, 60.f, Fight); TestTrue(TEXT("for as long as it lasts"), C.Now() == Tactical); Run(C, 3.f, 0); TestTrue(TEXT("and a little longer"), C.Now() == Tactical); Run(C, 5.f, 0); TestTrue(TEXT("Then the map again"), C.Now() == Map); }
	// Hailed in the middle of a fight: comms, and then the fight again, for it is not over.
	{ FCornerTurn C; Run(C, 1.f, Fight); Run(C, 1.f, Fight | Hailed); TestTrue(TEXT("The newest"), C.Now() == Comms); Run(C, 8.f, Fight); TestTrue(TEXT("and back to what is still open"), C.Now() == Tactical); Run(C, 8.f, 0); TestTrue(TEXT("Home"), C.Now() == Map); }
	// What the captain has just picked is not taken away, nor brought back late.
	{ FCornerTurn C; C.Pick(Science); Run(C, 5.f, 0); Run(C, 5.f, Fight); TestTrue(TEXT("Science still"), C.Now() == Science && C.Calls(Tactical)); Run(C, 60.f, Fight); TestTrue(TEXT("and still, for that same fight"), C.Now() == Science); Run(C, 1.f, 0); Run(C, 1.f, Fight); TestTrue(TEXT("The next one is another matter"), C.Now() == Tactical); Run(C, 8.f, 0); TestTrue(TEXT("Home is what was picked"), C.Now() == Science); }
	// Picked away from in the middle of it: left alone.
	{ FCornerTurn C; Run(C, 1.f, Fight); C.Pick(Systems); Run(C, 60.f, Fight); TestTrue(TEXT("Left alone"), C.Now() == Systems && !C.IsCalled()); }
	// Not by itself: only the light on the tab.
	{ FCornerTurn C; Run(C, 5.f, Fight, false); TestTrue(TEXT("Only a light"), C.Now() == Map && C.Calls(Tactical)); }
	return true;
}

#endif
