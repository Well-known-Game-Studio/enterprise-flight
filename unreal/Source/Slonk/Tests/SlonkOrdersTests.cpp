// Slonk - tests of the orders: the captain's words, what can be ordered of a thing, and what the helm makes of it.
#include "SlonkHelmStage.h"
#include "../ContactWatch.h"
#include "../CornerDisplay.h"
#include "../FleetAid.h"
#include "../Orders.h"
#include "../PlanetBody.h"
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
		{ TEXT("All stop."), TEXT("helm.stop"), 0, 0, nullptr }, { TEXT("Full stop"), TEXT("helm.stop"), 0, 0, nullptr }, { TEXT("stop"), TEXT("helm.stop"), 0, 0, nullptr }, { TEXT("Back us off"), TEXT("helm.reverse"), 0, 0, nullptr }, { TEXT("Full reverse"), TEXT("helm.reverse"), 0, 0, nullptr }, { TEXT("Faster"), TEXT("helm.faster"), 0, 0, nullptr }, { TEXT("Slow down"), TEXT("helm.slower"), 0, 0, nullptr },
		{ TEXT("Warp six"), TEXT("helm.warp"), 6, 0, nullptr }, { TEXT("Ahead warp factor two point five"), TEXT("helm.warp"), 2.5, 0, nullptr }, { TEXT("Take us to warp"), TEXT("helm.warpon"), 0, 0, nullptr }, { TEXT("Drop out of warp"), TEXT("helm.warpoff"), 0, 0, nullptr },
		{ TEXT("Hail the Long Haul"), TEXT("hail.open"), 0, 0, Haul }, { TEXT("Open a channel to the Hood"), TEXT("hail.open"), 0, 0, Hood }, { TEXT("Scan the Long Haul"), TEXT("scan.this"), 0, 0, Haul }, { TEXT("Stop the scan"), TEXT("scan.stop"), 0, 0, nullptr }, { TEXT("Sensor sweep"), TEXT("scan.sweep"), 0, 0, nullptr }, { TEXT("Launch a probe"), TEXT("probe.send"), 0, 0, nullptr },
		{ TEXT("Lock phasers on the Long Haul"), TEXT("target.this"), 0, 0, Haul }, { TEXT("Target the Hood"), TEXT("target.this"), 0, 0, Hood }, { TEXT("Next target"), TEXT("target.next"), 0, 0, nullptr }, { TEXT("Release the lock"), TEXT("target.clear"), 0, 0, nullptr }, { TEXT("Fire phasers"), TEXT("weapons.phasers"), 0, 0, nullptr }, { TEXT("Fire torpedoes"), TEXT("weapons.torpedo"), 0, 0, nullptr },
		{ TEXT("Fire phasers at the Long Haul"), TEXT("weapons.phasers"), 0, 0, Haul }, { TEXT("Hold your fire"), TEXT("weapons.cease"), 0, 0, nullptr }, { TEXT("Cease fire"), TEXT("weapons.cease"), 0, 0, nullptr },
		{ TEXT("Tractor beam on the Long Haul"), TEXT("tractor.on"), 0, 0, Haul }, { TEXT("Release the tractor beam"), TEXT("tractor.off"), 0, 0, nullptr }, { TEXT("Set a course for the Hood"), TEXT("course.lay"), 0, 0, Hood }, { TEXT("Lay in a course for the Long Haul"), TEXT("course.lay"), 0, 0, Haul },
		{ TEXT("Take us to the Hood"), TEXT("course.go"), 0, 0, Hood }, { TEXT("Engage!"), TEXT("course.engage"), 0, 0, nullptr }, { TEXT("Make it so"), TEXT("course.engage"), 0, 0, nullptr }, { TEXT("Clear the course"), TEXT("course.clear"), 0, 0, nullptr }, { TEXT("Standard orbit"), TEXT("orbit.hold"), 0, 0, nullptr }, { TEXT("Break orbit"), TEXT("orbit.leave"), 0, 0, nullptr },
		{ TEXT("Keep station on the Hood"), TEXT("orbit.hold"), 0, 0, Hood }, { TEXT("Put our nose on the Long Haul"), TEXT("helm.nose"), 0, 0, Haul }, { TEXT("Point us at the Hood"), TEXT("helm.nose"), 0, 0, Hood }, { TEXT("Call for help"), TEXT("help.call"), 0, 0, nullptr },
		{ TEXT("Tell the Long Haul to stand down"), TEXT("hail.say"), (double)SlonkMind::EHail::StandDown, 0, Haul }, { TEXT("Ask the Hood to join us"), TEXT("company.ask"), 0, 0, Hood }, { TEXT("Tell the Hood we mean no harm"), TEXT("hail.say"), (double)SlonkMind::EHail::Peace, 0, Hood }, { TEXT("Tell the Long Haul we surrender"), TEXT("hail.say"), (double)SlonkMind::EHail::Strike, 0, Haul },
		{ TEXT("Tell engineering to repair the warp drive first"), TEXT("repair.first"), (double)EShipSystem::Warp, 0, nullptr }, { TEXT("Order all stop"), TEXT("helm.stop"), 0, 0, nullptr }, { TEXT("Tell the helm to come to 213 mark 15"), TEXT("helm.to"), 213, 15, nullptr },
		{ TEXT("Show me tactical"), TEXT("show"), (double)ECornerTab::Tactical, 0, nullptr }, { TEXT("Show the map"), TEXT("show"), (double)ECornerTab::Map, 0, nullptr }, { TEXT("Open the tactical board"), TEXT("board"), 1, 0, nullptr }, { TEXT("Open the star chart"), TEXT("board"), 0, 0, nullptr }, { TEXT("Time faster"), TEXT("clock.faster"), 0, 0, nullptr },
	};
	for (const FCase& C : Cases)
	{
		FOrder O; const bool bRead = Read(Us, C.Said, O);
		if (!TestTrue(*FString::Printf(TEXT("\"%s\": made out"), C.Said), bRead)) { continue; }
		TestEqual(*FString::Printf(TEXT("\"%s\""), C.Said), O.Id.ToString(), FString(C.Id)); TestEqual(*FString::Printf(TEXT("\"%s\": how much"), C.Said), O.A, C.A, 1.0e-6); TestEqual(*FString::Printf(TEXT("\"%s\": and the other"), C.Said), O.B, C.B, 1.0e-6);
		TestTrue(*FString::Printf(TEXT("\"%s\": of whom (%s)"), C.Said, O.Of.IsValid() ? *Named(Us, O.Of.Get()) : TEXT("nobody")), O.Of.Get() == C.Of);
	}
	// What no order is to be made of.
	for (const TCHAR* Said : { TEXT(""), TEXT("the"), TEXT("Tea, Earl Grey, hot"), TEXT("What do you make of it?"), TEXT("shields"), TEXT("Good morning, Captain"), TEXT("Tell the Klingons to stand down"), TEXT("Tell me about red alert") }) { FOrder O; TestFalse(*FString::Printf(TEXT("\"%s\" is no order"), Said), Read(Us, Said, O)); }
	// "Her" is whoever we have been about: the one locked on before the one on the channel, and that before the course.
	FOrder O; M.Hud->NavTarget = Haul; TestTrue(TEXT("The one we steer for"), Read(Us, TEXT("hail her"), O) && O.Of == Haul);
	M.Hud->OnChannel = Hood; TestTrue(TEXT("The one we speak to"), Read(Us, TEXT("scan her"), O) && O.Of == Hood);
	Us.Weapons->LockedTarget = Haul; TestTrue(TEXT("The one we are locked on"), Read(Us, TEXT("take us to her"), O) && O.Of == Haul);
	// What is said to somebody is said to whoever is on the channel, whomever we are locked on; and "stand down" by itself is still for us.
	auto Said = [&](const TCHAR* What, SlonkMind::EHail Is) { return Read(Us, What, O) && O.Is(TEXT("hail.say")) && O.Of == Hood && (int32)O.A == (int32)Is; };
	TestTrue(TEXT("Told to stand down"), Said(TEXT("Tell her to stand down"), SlonkMind::EHail::StandDown)); TestTrue(TEXT("To hold her fire"), Said(TEXT("Hail them and tell them to hold their fire"), SlonkMind::EHail::Peace)); TestTrue(TEXT("That we are off"), Said(TEXT("Tell the Klingons we're leaving"), SlonkMind::EHail::Withdraw));
	TestTrue(TEXT("A good day"), Said(TEXT("Give her a good day"), SlonkMind::EHail::Greet)); TestTrue(TEXT("We, not she"), Said(TEXT("Tell them we surrender"), SlonkMind::EHail::Strike)); TestTrue(TEXT("What only her captain would know"), Read(Us, TEXT("Ask her what only her captain would know"), O) && O.Is(TEXT("dark.prove")));
	TestTrue(TEXT("Stand down is for us"), Read(Us, TEXT("Stand down"), O) && O.Is(TEXT("alert.green"))); TestFalse(TEXT("What we make nothing of is not done by us instead"), Read(Us, TEXT("Tell her to raise shields"), O));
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
	TSet<FName> Own = { TEXT("company.order"), TEXT("dark.accuse"), TEXT("helm.dir"), TEXT("repair.auto") };   // (choices among several, that are pointed at; said in the captain's own words by whoever wants to)
	for (const FName Id : All())
	{
		FOrder O; O.Id = Id;
		if (Id == TEXT("helm.turn")) { O.B = -20.0; } if (Id == TEXT("helm.to")) { O.A = 213.0; O.B = 15.0; } if (Id == TEXT("helm.impulse")) { O.A = 0.25; } if (Id == TEXT("helm.warp")) { O.A = 6.0; }
		if (Id == TEXT("target.this") || Id == TEXT("hail.open") || Id == TEXT("scan.this") || Id == TEXT("tractor.on") || Id == TEXT("course.lay") || Id == TEXT("course.go") || Id == TEXT("helm.nose") || Id == TEXT("orbit.hold") || Id == TEXT("hail.say") || Id == TEXT("company.ask") || Id == TEXT("dark.prove")) { O.Of = Hood; }
		const FString Said = Say(Us, O); TestFalse(*FString::Printf(TEXT("%s has words"), *Id.ToString()), Said.IsEmpty()); TestFalse(*FString::Printf(TEXT("%s has a short word"), *Id.ToString()), Short(Us, O).IsEmpty());
		if (Own.Contains(Id)) { continue; }
		FOrder Back; TestTrue(*FString::Printf(TEXT("%s: \"%s\" is made out"), *Id.ToString(), *Said), Read(Us, Said, Back)); TestEqual(*FString::Printf(TEXT("\"%s\" is what it was"), *Said), Back.Id.ToString(), Id.ToString());
		TestTrue(*FString::Printf(TEXT("\"%s\": as much of it"), *Said), FMath::IsNearlyEqual(Back.A, O.A, 1.0e-6) && FMath::IsNearlyEqual(Back.B, O.B, 1.0e-6)); if (O.Of.IsValid()) { TestTrue(*FString::Printf(TEXT("\"%s\": of the same"), *Said), Back.Of == O.Of); }
	}
	// Each of the systems, shields, tabs and boards by its own name.
	auto Same = [&](const TCHAR* Id, int32 N) { for (int32 i = 0; i < N; ++i) { FOrder O(Id, nullptr, i), Back; const FString Said = Say(Us, O); TestTrue(*FString::Printf(TEXT("\"%s\""), *Said), Read(Us, Said, Back) && Back == O); } };
	Same(TEXT("shields.reinforce"), 4); Same(TEXT("power.to"), (int32)EShipSystem::Count); Same(TEXT("repair.first"), (int32)EShipSystem::Count); Same(TEXT("show"), (int32)ECornerTab::Count); Same(TEXT("board"), 12);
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
		TestFalse(TEXT("Asked for again"), Hear(Us, TEXT("Tea, Earl Grey, hot"))); TestTrue(TEXT("Say again"), Told(Us, TEXT("Say again")));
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
