// Slonk - tests of what the helm holds till it is told something else: a place by another ship, and a height over the ground.
#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "SlonkHelmStage.h"
#include "../Orders.h"
#include "../PlanetBody.h"
#include "../StarshipWeaponsComponent.h"
#include "../WarpDriveComponent.h"

#if WITH_DEV_AUTOMATION_TESTS

#define SLONK_TEST_FLAGS (EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

using namespace SlonkTest;
using namespace SlonkOrders;

namespace SlonkHelmPlaceTest
{
	using EPlace = AStarshipPawn::EHelmPlace;

	/** How she stood to us, frame by frame. */
	struct FStood
	{
		double Nearest = 1.0e30, Farthest = 0.0, Nose = 0.0, Low = 1.0e9, High = -1.0e9, Up = 0.0, Round = 0.0, Course = 0.0;
	};
	static double Bears(const AStarshipPawn& Us, const AActor* A) { const FVector L = Us.GetActorTransform().InverseTransformVectorNoScale(A->GetActorLocation() - Us.GetActorLocation()); return FMath::RadiansToDegrees(FMath::Atan2(L.Y, L.X)); }
	static double Stands(const AStarshipPawn& Us, const AActor* A) { const FVector L = Us.GetActorTransform().InverseTransformVectorNoScale(A->GetActorLocation() - Us.GetActorLocation()).GetSafeNormal(); return FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(L.Z, -1.0, 1.0))); }
	static double Apart(const FVector& A, const FVector& B) { return FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(A.GetSafeNormal(), B.GetSafeNormal()), -1.0, 1.0))); }
	static bool Told(const AStarshipPawn& Us, const TCHAR* What) { for (const FBridgeLogEntry& L : Us.Systems->GetLog()) { if (L.Text.Contains(What)) { return true; } } return false; }

	/** She goes her way, and turns by so much a second (of the world's). */
	static void Goes(FHelmStage& M, AProceduralStarship* S, double TurnDeg) { if (TurnDeg != 0.0) { S->SetVelocityOf(S->Velocity.RotateAngleAxis(TurnDeg * UGameClockSubsystem::Sim(M.Us, 1.f / 24.f), FVector::UpVector)); S->SetActorRotation(S->Velocity.Rotation()); } }
	static float Settle(FHelmStage& M, AProceduralStarship* S, float Most, double TurnDeg = 0.0) { M.Seconds = 0.f; while (!M.Us->GetPlace().bThere && M.Us->GetPlace().Kind != EPlace::None && M.Seconds < Most) { Goes(M, S, TurnDeg); M.Frame(); } return M.Seconds; }
	static FStood Watch(FHelmStage& M, AProceduralStarship* S, float Seconds, double TurnDeg = 0.0)
	{
		FStood St; FVector Was = (M.Us->GetActorLocation() - S->GetActorLocation()).GetSafeNormal();
		for (float T = 0.f; T < Seconds; T += 1.f / 24.f)
		{
			Goes(M, S, TurnDeg); M.Frame(); const FVector Rel = S->GetActorLocation() - M.Us->GetActorLocation(); const double Km = Rel.Size() / 1.0e5, B = Bears(*M.Us, S);
			St.Nearest = FMath::Min(St.Nearest, Km); St.Farthest = FMath::Max(St.Farthest, Km); St.Nose = FMath::Max(St.Nose, Apart(M.Us->GetActorForwardVector(), Rel)); St.Low = FMath::Min(St.Low, B); St.High = FMath::Max(St.High, B);
			St.Up = FMath::Max(St.Up, FMath::Abs(Stands(*M.Us, S))); St.Round += Apart(Was, -Rel); Was = -Rel; if (!S->Velocity.IsNearlyZero(1.0e3)) { St.Course = FMath::Max(St.Course, Apart(M.Us->GetActorForwardVector(), S->Velocity)); }
		}
		return St;
	}
}
using namespace SlonkHelmPlaceTest;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkHelmWordsTest, "Slonk.Helm.Words", SLONK_TEST_FLAGS)
bool FSlonkHelmWordsTest::RunTest(const FString& Parameters)
{
	FHelmStage M(TEXT("SlonkHelmWords")); AStarshipPawn& Us = *M.Us; AProceduralStarship* Haul = M.Add(EStarshipClass::Freighter, TEXT("Long Haul"), FVector(40.0, 0.0, 0.0)), * Hood = M.Add(EStarshipClass::Excelsior, TEXT("USS Hood"), FVector(0.0, 60.0, 0.0));
	Us.Weapons->LockedTarget = Haul; M.Hud->GetNavObjects(true);
	struct FCase { const TCHAR* Said; const TCHAR* Id; double A, B; AActor* Of; };
	const FCase Cases[] = {
		{ TEXT("Follow her"), TEXT("helm.follow"), 0, 0, Haul }, { TEXT("Follow the Hood at ten kilometers"), TEXT("helm.follow"), 10000, 0, Hood }, { TEXT("Follow the Hood at 1,500 metres"), TEXT("helm.follow"), 1500, 0, Hood }, { TEXT("Stay on her tail"), TEXT("helm.follow"), 0, 0, Haul },
		{ TEXT("Stay on the Hood's tail"), TEXT("helm.follow"), 0, 0, Hood }, { TEXT("Stay with her"), TEXT("helm.follow"), 0, 0, Haul }, { TEXT("Stay right behind her"), TEXT("helm.follow"), 0, 0, Haul }, { TEXT("Shadow that ship from fifty kilometers"), TEXT("helm.follow"), 50000, 0, Haul }, { TEXT("Don't lose her"), TEXT("helm.follow"), 0, 0, Haul },
		{ TEXT("Go after them"), TEXT("helm.follow"), 0, 0, Haul }, { TEXT("Fall in behind the Hood"), TEXT("helm.follow"), 0, 0, Hood }, { TEXT("Follow her at two thousand five hundred meters"), TEXT("helm.follow"), 2500, 0, Haul }, { TEXT("Follow her at half a kilometer"), TEXT("helm.follow"), 500, 0, Haul },
		{ TEXT("Keep her to starboard"), TEXT("helm.keep"), 90, 0, Haul }, { TEXT("Keep the Hood to port"), TEXT("helm.keep"), -90, 0, Hood }, { TEXT("Keep her on our port side"), TEXT("helm.keep"), -90, 0, Haul }, { TEXT("Hold her off the starboard bow"), TEXT("helm.keep"), 45, 0, Haul }, { TEXT("Keep them off our port quarter"), TEXT("helm.keep"), -135, 0, Haul },
		{ TEXT("Keep her dead ahead"), TEXT("helm.keep"), 0, 0, Haul }, { TEXT("Keep her in front of us"), TEXT("helm.keep"), 0, 0, Haul }, { TEXT("Keep her behind us"), TEXT("helm.keep"), 180, 0, Haul }, { TEXT("Keep her to starboard at twenty kilometers"), TEXT("helm.keep"), 90, 20000, Haul },
		{ TEXT("Circle her"), TEXT("helm.circle"), 0, 0, Haul }, { TEXT("Circle around the Hood at five kilometres"), TEXT("helm.circle"), 5000, 0, Hood },
		{ TEXT("Match course and speed"), TEXT("helm.match"), 0, 0, Haul }, { TEXT("Match course and speed with the Hood"), TEXT("helm.match"), 0, 0, Hood }, { TEXT("Match her course and speed"), TEXT("helm.match"), 0, 0, Haul }, { TEXT("Match speed and heading"), TEXT("helm.match"), 0, 0, Haul }, { TEXT("Match the Hood's speed"), TEXT("helm.match"), 0, 0, Hood },
		{ TEXT("Come alongside"), TEXT("helm.match"), 1, 0, Haul }, { TEXT("Stay alongside the Hood"), TEXT("helm.match"), 1, 0, Hood }, { TEXT("Take us alongside her"), TEXT("helm.match"), 1, 0, Haul },
		{ TEXT("Close to five kilometers"), TEXT("helm.range"), 5000, 0, Haul }, { TEXT("Open the range to 20 kilometers"), TEXT("helm.range"), 20000, 0, Haul }, { TEXT("Stay ten kilometers off"), TEXT("helm.range"), 10000, 0, Haul }, { TEXT("Close to one kilometer"), TEXT("helm.range"), 1000, 0, Haul }, { TEXT("Hold the range at a thousand meters"), TEXT("helm.range"), 1000, 0, Haul },
		{ TEXT("Take us down to 300 meters and follow the ground"), TEXT("helm.height"), 300, 0, nullptr }, { TEXT("Down to three hundred meters"), TEXT("helm.height"), 300, 0, nullptr }, { TEXT("Climb to two kilometers"), TEXT("helm.height"), 2000, 0, nullptr }, { TEXT("Follow the ground"), TEXT("helm.height"), 0, 0, nullptr }, { TEXT("Follow the terrain at five hundred meters"), TEXT("helm.height"), 500, 0, nullptr },
		{ TEXT("Level off"), TEXT("helm.height"), 0, 0, nullptr }, { TEXT("Level off at one thousand meters"), TEXT("helm.height"), 1000, 0, nullptr }, { TEXT("Hold this altitude"), TEXT("helm.height"), 0, 0, nullptr }, { TEXT("Maintain altitude"), TEXT("helm.height"), 0, 0, nullptr }, { TEXT("Follow the canyon"), TEXT("helm.canyon"), 0, 0, nullptr }, { TEXT("Follow the canyon at 200 meters"), TEXT("helm.canyon"), 200, 0, nullptr },
		{ TEXT("Stop following her"), TEXT("helm.belay"), 0, 0, nullptr }, { TEXT("Break off pursuit"), TEXT("helm.belay"), 0, 0, nullptr },
		// And what was something else before.
		{ TEXT("Keep our nose on her"), TEXT("helm.nose"), 0, 0, Haul }, { TEXT("Keep her steady"), TEXT("helm.steady"), 0, 0, nullptr }, { TEXT("Hold this course"), TEXT("helm.steady"), 0, 0, nullptr }, { TEXT("Bring us alongside the Hood"), TEXT("course.go"), 0, 0, Hood }, { TEXT("Hold station on the Hood"), TEXT("orbit.hold"), 0, 0, Hood },
		{ TEXT("Come to starboard"), TEXT("helm.turn"), 0, 10, nullptr }, { TEXT("Down ten degrees"), TEXT("helm.turn"), -10, 0, nullptr }, { TEXT("Back us off"), TEXT("helm.reverse"), 0, 0, nullptr }, { TEXT("Go to the Hood"), TEXT("course.go"), 0, 0, Hood } };
	for (const FCase& C : Cases)
	{
		FOrder O; const bool bRead = Read(Us, C.Said, O); if (!TestTrue(*FString::Printf(TEXT("\"%s\" is made out"), C.Said), bRead)) { continue; }
		TestEqual(*FString::Printf(TEXT("\"%s\""), C.Said), O.Id.ToString(), FString(C.Id)); TestTrue(*FString::Printf(TEXT("\"%s\": %g, %g"), C.Said, O.A, O.B), FMath::IsNearlyEqual(O.A, C.A, 1.0e-6) && FMath::IsNearlyEqual(O.B, C.B, 1.0e-6)); if (C.Of) { TestTrue(*FString::Printf(TEXT("\"%s\": whom"), C.Said), O.Of == C.Of); }
	}
	for (const TCHAR* No : { TEXT("Follow the money"), TEXT("Follow me"), TEXT("Keep her happy"), TEXT("Down to earth"), TEXT("Close to kilometers"), TEXT("Follow her at ten"), TEXT("Keep our people to starboard"), TEXT("Keep her"), TEXT("Stay her"), TEXT("Tail the Long Haul") }) { FOrder O; TestFalse(*FString::Printf(TEXT("\"%s\" is no order"), No), Read(Us, No, O)); }
	// What stands on the display is read as it was meant.
	for (const FOrder& O : { FOrder(TEXT("helm.follow"), Hood, 10000.0), FOrder(TEXT("helm.follow"), Hood), FOrder(TEXT("helm.follow"), Hood, 2000000.0), FOrder(TEXT("helm.keep"), Hood, 135.0), FOrder(TEXT("helm.keep"), Hood, -45.0, 20000.0), FOrder(TEXT("helm.keep"), Hood, 0.0), FOrder(TEXT("helm.keep"), Hood, 180.0),
		FOrder(TEXT("helm.circle"), Hood, 5000.0), FOrder(TEXT("helm.match"), Hood), FOrder(TEXT("helm.match"), Hood, 1.0), FOrder(TEXT("helm.range"), Hood, 1500.0), FOrder(TEXT("helm.height"), nullptr, 300.0), FOrder(TEXT("helm.canyon"), nullptr, 200.0) })
	{
		FOrder Back; const FString Said = Say(Us, O); TestTrue(*FString::Printf(TEXT("\"%s\" is what it was"), *Said), Read(Us, Said, Back) && Back == O);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkHelmFollowTest, "Slonk.Helm.Follow", SLONK_TEST_FLAGS)
bool FSlonkHelmFollowTest::RunTest(const FString& Parameters)
{
	struct FCase { double KmS, TurnDeg; float Asked; FVector From; };
	for (const FCase& C : { FCase{ 0.0, 0.0, 1.f, FVector(40.0, 10.0, 0.0) }, FCase{ 2.0, 0.0, 1.f, FVector(-20.0, 30.0, 5.0) }, FCase{ 20.0, 0.0, 1.f, FVector(40.0, 10.0, 0.0) }, FCase{ 20.0, 0.0, 60.f, FVector(-40.0, 10.0, 0.0) }, FCase{ 20.0, 4.0, 1.f, FVector(40.0, 10.0, 0.0) }, FCase{ 20.0, 0.1, 60.f, FVector(300.0, 100.0, 0.0) }, FCase{ 0.0, 0.0, 60.f, FVector(2.0, 1.0, 0.0) } })
	{
		FHelmStage M(TEXT("SlonkHelmFollow"), C.Asked); AProceduralStarship* S = M.Add(EStarshipClass::Freighter, TEXT("Windfall"), C.From); S->SetVelocityOf(FVector(C.KmS * 1.0e5, 0.0, 0.0)); M.Hud->GetNavObjects(true);
		const FString Which = FString::Printf(TEXT("%g km/s, turning %g, x%g"), C.KmS, C.TurnDeg, C.Asked);
		if (!TestTrue(*(Which + TEXT(": given")), Hear(*M.Us, TEXT("Follow the Windfall at five kilometers")))) { continue; }
		// (One that comes from astern goes by first.)
		const float T = Settle(M, S, 60.f, C.TurnDeg); if (C.From.X < 0.0) { Watch(M, S, 40.f, C.TurnDeg); } const FStood St = Watch(M, S, 20.f, C.TurnDeg);
		AddInfo(FString::Printf(TEXT("%s: there in %.1f s; then %.2f to %.2f km off, nose %.1f degrees off at the most, x%.1f at the least"), *Which, T, St.Nearest, St.Farthest, St.Nose, M.Least));
		TestTrue(*(Which + TEXT(": there")), T < 30.f); TestTrue(*(Which + TEXT(": and she says so")), Told(*M.Us, TEXT("5 kilometres off"))); TestTrue(*(Which + TEXT(": as far off as was asked")), St.Nearest > 4.5 && St.Farthest < 5.6); TestTrue(*(Which + TEXT(": nose on her")), St.Nose < 8.0);
	}
	// Nobody said how far: near enough to see her by, and not so near as to touch.
	{
		FHelmStage M(TEXT("SlonkHelmFollowBy"), 1.f); AProceduralStarship* S = M.Add(EStarshipClass::Freighter, TEXT("Windfall"), FVector(500.0, 0.0, 0.0)); M.Us->Weapons->LockedTarget = S; M.Hud->GetNavObjects(true);
		TestTrue(TEXT("Given"), Hear(*M.Us, TEXT("Follow her"))); Settle(M, S, 60.f); const double Far = M.Km(S); TestTrue(*FString::Printf(TEXT("%.1f km"), Far), Far > 8.0 && Far < 12.0);
		TestFalse(TEXT("She is followed"), Hear(*M.Us, TEXT("Follow her"))); TestTrue(TEXT("Nearer"), Hear(*M.Us, TEXT("Close to two kilometers"))); Settle(M, S, 60.f); TestTrue(*FString::Printf(TEXT("%.2f km"), M.Km(S)), FMath::Abs(M.Km(S) - 2.0) < 0.3 && M.Us->GetPlace().Kind == EPlace::Behind);
		TestTrue(TEXT("Too near"), Hear(*M.Us, TEXT("Close to fifty meters")) && Told(*M.Us, TEXT("No nearer than this"))); const FStood St = Watch(M, S, 20.f); TestTrue(*FString::Printf(TEXT("%.2f km at the nearest, of %.2f"), St.Nearest, M.Us->PlaceClearCm(S) / 1.0e5), St.Nearest * 1.0e5 > M.Us->PlaceClearCm(S) * 0.9);
	}
	// One that comes at us is let by, and not run into.
	{
		FHelmStage M(TEXT("SlonkHelmFollowMeets"), 1.f); AProceduralStarship* S = M.Add(EStarshipClass::Freighter, TEXT("Windfall"), FVector(100.0, 0.0, 0.0)); S->SetVelocityOf(FVector(-2.0e6, 0.0, 0.0)); M.Hud->GetNavObjects(true);
		TestTrue(TEXT("Given"), Hear(*M.Us, TEXT("Follow the Windfall at five kilometers"))); const FStood St = Watch(M, S, 60.f); AddInfo(FString::Printf(TEXT("Head on: %.2f km at the nearest, then %.2f km off"), St.Nearest, M.Km(S)));
		TestTrue(*FString::Printf(TEXT("Not run into (%.2f km)"), St.Nearest), St.Nearest * 1.0e5 > M.Us->PlaceClearCm(S) * 0.7); TestTrue(*FString::Printf(TEXT("And followed (%.2f km)"), M.Km(S)), FMath::Abs(M.Km(S) - 5.0) < 0.6);
	}
	// With a world between them she waits, and goes on when it is out of the way.
	{
		FHelmStage M(TEXT("SlonkHelmFollowWorld"), 1.f); APlanetBody* World = M.World->SpawnActor<APlanetBody>(FVector(5.0e8, 0.0, 0.0), FRotator::ZeroRotator); World->RadiusKm = 1000.f; AProceduralStarship* S = M.Add(EStarshipClass::Freighter, TEXT("Windfall"), FVector(10000.0, 0.0, 0.0)); M.Hud->GetNavObjects(true);
		TestTrue(TEXT("Given"), Hear(*M.Us, TEXT("Follow the Windfall"))); const FStood St = Watch(M, S, 10.f); TestTrue(*FString::Printf(TEXT("She waits (%.0f km)"), M.Km(S)), M.Km(S) > 9900.0 && Told(*M.Us, TEXT("between us and")));
		World->SetActorLocation(FVector(5.0e8, 5.0e8, 0.0)); Settle(M, S, 60.f); TestTrue(*FString::Printf(TEXT("and goes on (%.1f km)"), M.Km(S)), M.Km(S) < 12.0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkHelmSideTest, "Slonk.Helm.Side", SLONK_TEST_FLAGS)
bool FSlonkHelmSideTest::RunTest(const FString& Parameters)
{
	// One that lies still: round her, at the distance that we had, on the side that was said, whatever she stood over or under us.
	struct FCase { const TCHAR* Side; double Want; FVector From; float Asked; double Throttle; };
	for (const FCase& C : { FCase{ TEXT("starboard"), 90.0, FVector(20.0, 0.0, 0.0), 1.f, 0.25 }, FCase{ TEXT("port"), -90.0, FVector(20.0, 5.0, 0.0), 1.f, 0.5 }, FCase{ TEXT("starboard"), 90.0, FVector(3.0, 3.0, 8.0), 1.f, 0.25 }, FCase{ TEXT("port"), -90.0, FVector(-20.0, 0.0, -10.0), 60.f, 0.25 } })
	{
		FHelmStage M(TEXT("SlonkHelmRoundHer"), C.Asked); AProceduralStarship* S = M.Add(EStarshipClass::Freighter, TEXT("Windfall"), C.From); M.Hud->GetNavObjects(true);
		const FString Which = FString::Printf(TEXT("%s, from %s, x%g"), C.Side, *C.From.ToCompactString(), C.Asked); const double Off = C.From.Size();
		if (!TestTrue(*(Which + TEXT(": given")), Hear(*M.Us, FString::Printf(TEXT("Keep the Windfall to %s"), C.Side)))) { continue; }
		// (At rest she is only turned to it.)
		Settle(M, S, 60.f); TestTrue(*(Which + TEXT(": turned to it, and lying still")), M.Us->GetPlace().bThere && FMath::Abs(Bears(*M.Us, S) - C.Want) < 8.0 && M.Us->Movement->Velocity.IsNearlyZero(1.0));
		TestTrue(TEXT("Under way"), Hear(*M.Us, FString::Printf(TEXT("Ahead %.0f percent"), C.Throttle * 100.0))); Watch(M, S, 15.f); const FStood St = Watch(M, S, 60.f);
		AddInfo(FString::Printf(TEXT("%s: %.2f to %.2f km off, bearing %.1f to %.1f, %.1f degrees over our wings at the most, %.0f degrees round, x%.1f at the least"), *Which, St.Nearest, St.Farthest, St.Low, St.High, St.Up, St.Round, M.Least));
		TestTrue(*(Which + TEXT(": on that side")), FMath::Abs(St.Low - C.Want) < 25.0 && FMath::Abs(St.High - C.Want) < 25.0); TestTrue(*(Which + TEXT(": as far off as she was")), St.Nearest > Off * 0.85 && St.Farthest < Off * 1.2);
		TestTrue(*(Which + TEXT(": level with our wings")), St.Up < 12.0); TestTrue(*(Which + TEXT(": and round her")), St.Round > 300.0); TestEqual(TEXT("The captain's speed is kept"), M.Us->GetPlace().Asked, C.Throttle, 1.0e-6);
	}
	// One that is under way: we run with her, and she is on that side of us all the way.
	for (const double TurnDeg : { 0.0, 3.0 })
	{
		for (const TCHAR* Side : { TEXT("to starboard"), TEXT("to port"), TEXT("off our port bow") })
		{
			FHelmStage M(TEXT("SlonkHelmRunning"), 1.f); AProceduralStarship* S = M.Add(EStarshipClass::Freighter, TEXT("Windfall"), FVector(15.0, 5.0, 0.0)); S->SetVelocityOf(FVector(0.0, 2.0e6, 0.0)); M.Hud->GetNavObjects(true);
			const FString Which = FString::Printf(TEXT("Under way %s, turning %g"), Side, TurnDeg); if (!TestTrue(*(Which + TEXT(": given")), Hear(*M.Us, FString::Printf(TEXT("Keep the Windfall %s at ten kilometers"), Side)))) { continue; }
			const double Want = M.Us->GetPlace().Bearing; const float T = Settle(M, S, 90.f, TurnDeg); const FStood St = Watch(M, S, 30.f, TurnDeg);
			AddInfo(FString::Printf(TEXT("%s: there in %.1f s; then %.2f to %.2f km off, bearing %.1f to %.1f, course %.1f degrees off hers at the most"), *Which, T, St.Nearest, St.Farthest, St.Low, St.High, St.Course));
			TestTrue(*(Which + TEXT(": there")), T < 60.f); TestTrue(*(Which + TEXT(": on that side")), FMath::Abs(St.Low - Want) < 15.0 && FMath::Abs(St.High - Want) < 15.0); TestTrue(*(Which + TEXT(": as far off as was asked")), St.Nearest > 9.0 && St.Farthest < 11.0);
		}
	}
	// Ordered in passing, at a quarter of full impulse: she is hundreds of kilometres past before she has turned, and comes back to it.
	{
		FHelmStage M(TEXT("SlonkHelmPasses"), 1.f); AProceduralStarship* S = M.Add(EStarshipClass::Freighter, TEXT("Windfall"), FVector(200.0, 10.0, 0.0)); M.Hud->GetNavObjects(true); M.Us->Movement->SetThrottle(0.25);
		TestTrue(TEXT("Given"), Hear(*M.Us, TEXT("Keep the Windfall to starboard at twenty kilometers"))); double Most = 0.0; M.Seconds = 0.f; while (M.Seconds < 90.f && (M.Seconds < 2.f || M.Km(S) > 25.0)) { M.Frame(); Most = FMath::Max(Most, M.Km(S)); }
		const float T = M.Seconds; Watch(M, S, 10.f); const FStood St = Watch(M, S, 30.f); AddInfo(FString::Printf(TEXT("In passing: %.0f km off at the most, back in %.1f s; then %.2f to %.2f km off, bearing %.1f to %.1f"), Most, T, St.Nearest, St.Farthest, St.Low, St.High));
		TestTrue(TEXT("Back"), T < 60.f); TestTrue(TEXT("and round her"), St.Nearest > 17.0 && St.Farthest < 24.0 && St.Low > 65.0 && St.High < 115.0);
	}
	// "Circle her", with no way on us: under way, and on the side that she is on.
	{
		FHelmStage M(TEXT("SlonkHelmCircles"), 1.f); AProceduralStarship* S = M.Add(EStarshipClass::Freighter, TEXT("Windfall"), FVector(6.0, -6.0, 0.0)); M.Hud->GetNavObjects(true);
		TestTrue(TEXT("Given"), Hear(*M.Us, TEXT("Circle the Windfall"))); Settle(M, S, 60.f); const FStood St = Watch(M, S, 30.f); TestTrue(*FString::Printf(TEXT("Round her (%.0f degrees)"), St.Round), St.Round > 150.0 && M.Us->GetPlace().Bearing < 0.0);
		// Faster is the captain's to say, and she stays where she is.
		TestTrue(TEXT("A tenth"), Hear(*M.Us, TEXT("Ahead ten percent"))); Watch(M, S, 2.f); TestTrue(TEXT("Still round her"), M.Us->GetPlace().Kind == EPlace::Side && FMath::IsNearlyEqual(M.Us->GetPlace().Asked, 0.1, 1.0e-6));
		TestTrue(TEXT("Stopped"), Hear(*M.Us, TEXT("All stop"))); TestTrue(TEXT("All stop ends it"), M.Us->GetPlace().Kind == EPlace::None && M.Us->Movement->Throttle == 0.0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkHelmWithTest, "Slonk.Helm.With", SLONK_TEST_FLAGS)
bool FSlonkHelmWithTest::RunTest(const FString& Parameters)
{
	for (const float Asked : { 1.f, 60.f })
	{
		FHelmStage M(TEXT("SlonkHelmMatch"), Asked); AProceduralStarship* S = M.Add(EStarshipClass::Freighter, TEXT("Windfall"), FVector(8.0, 6.0, 1.0)); S->SetVelocityOf(FVector(1.0e6, 1.0e6, 0.0)); M.Hud->GetNavObjects(true);
		const FVector Was = S->GetActorLocation(); TestTrue(TEXT("Given"), Hear(*M.Us, TEXT("Match course and speed with the Windfall"))); const float T = Settle(M, S, 60.f); Watch(M, S, 5.f); const FStood St = Watch(M, S, 20.f); const FVector Now = S->GetActorLocation() - M.Us->GetActorLocation();
		AddInfo(FString::Printf(TEXT("x%g: matched in %.1f s; %.2f to %.2f km off, course %.1f off hers, %.2f km from where we were by her"), Asked, T, St.Nearest, St.Farthest, St.Course, FVector::Dist(Was, Now) / 1.0e5));
		TestTrue(TEXT("Matched"), T < 40.f && Told(*M.Us, TEXT("Course and speed matched"))); TestTrue(TEXT("Where we were by her"), FVector::Dist(Was, Now) < 6.0e4); TestTrue(TEXT("On her course"), St.Course < 4.0); TestTrue(TEXT("At her speed"), FMath::Abs(M.Us->Movement->Velocity.Size() - S->Velocity.Size()) < 2.0e4);
	}
	// She goes round in a turn: we go with her, where we are by her in the world.
	{
		FHelmStage M(TEXT("SlonkHelmMatchTurn"), 1.f); AProceduralStarship* S = M.Add(EStarshipClass::Freighter, TEXT("Windfall"), FVector(8.0, 6.0, 0.0)); S->SetVelocityOf(FVector(2.0e6, 0.0, 0.0)); M.Hud->GetNavObjects(true);
		TestTrue(TEXT("Given"), Hear(*M.Us, TEXT("Match course and speed with the Windfall"))); Settle(M, S, 60.f); const FStood St = Watch(M, S, 40.f, 3.0); AddInfo(FString::Printf(TEXT("Turning: %.2f to %.2f km off, course %.1f off hers"), St.Nearest, St.Farthest, St.Course)); TestTrue(TEXT("With her in the turn"), St.Nearest > 8.5 && St.Farthest < 11.5 && St.Course < 12.0);
	}
	// Alongside: on the side that we are on, near, and as she lies. One that is at rest is come up to as well.
	for (const double KmS : { 0.0, 10.0 })
	{
		FHelmStage M(TEXT("SlonkHelmAlongside"), 1.f); AProceduralStarship* S = M.Add(EStarshipClass::Freighter, TEXT("Windfall"), FVector(20.0, 12.0, 0.0)); S->SetVelocityOf(FVector(KmS * 1.0e5, 0.0, 0.0)); M.Hud->GetNavObjects(true);
		TestTrue(TEXT("Given"), Hear(*M.Us, TEXT("Come alongside the Windfall"))); const float T = Settle(M, S, 90.f); const FStood St = Watch(M, S, 20.f); const FVector By = S->GetActorTransform().InverseTransformVectorNoScale(M.Us->GetActorLocation() - S->GetActorLocation()) / 1.0e5;
		AddInfo(FString::Printf(TEXT("Alongside at %g km/s: %.1f s, %s km by her, nose %.1f off hers"), KmS, T, *By.ToCompactString(), Apart(M.Us->GetActorForwardVector(), S->GetActorForwardVector())));
		TestTrue(TEXT("There"), T < 60.f && Told(*M.Us, TEXT("Alongside, Captain"))); TestTrue(TEXT("On her port side"), By.Y < -0.5 && By.Y > -4.0 && FMath::Abs(By.X) < 0.5 && FMath::Abs(By.Z) < 0.5); TestTrue(TEXT("As she lies"), Apart(M.Us->GetActorForwardVector(), S->GetActorForwardVector()) < 5.0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkHelmEndsTest, "Slonk.Helm.Ends", SLONK_TEST_FLAGS)
bool FSlonkHelmEndsTest::RunTest(const FString& Parameters)
{
	auto With = [this](TFunctionRef<void(FHelmStage&, AProceduralStarship*)> Then, const TCHAR* Said = TEXT("Follow the Windfall at five kilometers"))
	{
		FHelmStage M(TEXT("SlonkHelmEnds"), 1.f); AProceduralStarship* S = M.Add(EStarshipClass::Freighter, TEXT("Windfall"), FVector(8.0, 1.0, 0.0)); S->SetVelocityOf(FVector(1.0e6, 0.0, 0.0)); M.Hud->GetNavObjects(true);
		if (TestTrue(TEXT("Given"), Hear(*M.Us, Said)) && TestTrue(TEXT("Held"), Settle(M, S, 60.f) < 60.f)) { Then(M, S); }
	};
	auto None = [](const FHelmStage& M) { return M.Us->GetPlace().Kind == EPlace::None && !M.Us->IsComingAbout(); };
	With([&](FHelmStage& M, AProceduralStarship*) { TestTrue(TEXT("Belay that"), Hear(*M.Us, TEXT("Belay that")) && None(M)); const double Was = M.Us->Movement->Throttle; M.Frame(); TestTrue(TEXT("and she goes on as she goes"), M.Us->Movement->Throttle == Was && Was > 0.0); });
	With([&](FHelmStage& M, AProceduralStarship*) { Hear(*M.Us, TEXT("All stop")); for (int32 i = 0; i < 24; ++i) { M.Frame(); } TestTrue(TEXT("All stop is all stop"), None(M) && M.Us->Movement->Throttle == 0.0); });
	With([&](FHelmStage& M, AProceduralStarship*) { Hear(*M.Us, TEXT("Twenty degrees to port")); TestTrue(TEXT("Another order to the helm"), M.Us->GetPlace().Kind == EPlace::None && M.Us->IsComingAbout()); });
	With([&](FHelmStage& M, AProceduralStarship*) { M.Us->BelayComeAbout(); TestTrue(TEXT("A hand on the stick"), None(M)); });
	With([&](FHelmStage& M, AProceduralStarship* S)
	{
		Hear(*M.Us, TEXT("Ahead one half")); for (int32 i = 0; i < 6; ++i) { M.Frame(); }
		TestTrue(TEXT("The captain's speed, and our nose on her still"), M.Us->GetPlace().Kind == EPlace::None && M.Us->GetNoseOn() == S && FMath::IsNearlyEqual(M.Us->Movement->Throttle, 0.5, 1.0e-6)); TestFalse(TEXT("said once"), Told(*M.Us, TEXT("The throttle's yours")));
	});
	With([&](FHelmStage& M, AProceduralStarship* S) { M.Us->Movement->AdjustThrottle(0.1); M.Frame(); TestTrue(TEXT("A hand on the throttle"), M.Us->GetPlace().Kind == EPlace::None && M.Us->GetNoseOn() == S && Told(*M.Us, TEXT("The throttle's yours"))); });
	With([&](FHelmStage& M, AProceduralStarship* S) { M.Ships.Remove(S); S->Destroy(); M.Frame(); TestTrue(TEXT("She is gone"), None(M) && Told(*M.Us, TEXT("We've lost it"))); });
	With([&](FHelmStage& M, AProceduralStarship* S) { M.Hud->NavTarget = S; M.Us->SetAutopilot(2, 100.0, 1.f); M.Frame(); TestTrue(TEXT("The autopilot"), None(M)); }, TEXT("Match course and speed with the Windfall"));
	With([&](FHelmStage& M, AProceduralStarship* S) { S->SetActorLocation(FVector(9.0e11, 0.0, 0.0)); M.Frame(); TestTrue(TEXT("She is out of all reach"), None(M) && Told(*M.Us, TEXT("too far off to keep our place by"))); });
	With([&](FHelmStage& M, AProceduralStarship* S) { M.Hud->NavTarget = S; M.Us->SetOrbitHold(true); TestTrue(TEXT("In formation she is held, and flies no place"), M.Us->Movement->bOrbitHold && None(M)); });
	// Whoever cannot be kept a place by.
	{
		FHelmStage M(TEXT("SlonkHelmNot"), 1.f); AProceduralStarship* S = M.Add(EStarshipClass::Freighter, TEXT("Windfall"), FVector(8.0, 1.0, 0.0)), * Far = M.Add(EStarshipClass::Freighter, TEXT("Beyond"), FVector(9.0e6, 0.0, 0.0)); APlanetBody* World = M.World->SpawnActor<APlanetBody>(FVector(0.0, 5.0e9, 0.0), FRotator::ZeroRotator); World->RadiusKm = 3000.f; M.Hud->GetNavObjects(true);
		TestFalse(TEXT("Too far off"), Why(*M.Us, FOrder(TEXT("helm.follow"), Far)).IsEmpty()); TestFalse(TEXT("A world goes nowhere"), Why(*M.Us, FOrder(TEXT("helm.follow"), World)).IsEmpty()); TestTrue(TEXT("and can be kept to starboard"), Why(*M.Us, FOrder(TEXT("helm.keep"), World, 90.0)).IsEmpty()); TestTrue(TEXT("She can be followed"), Why(*M.Us, FOrder(TEXT("helm.follow"), S)).IsEmpty());
		TestFalse(TEXT("No ground here"), Why(*M.Us, FOrder(TEXT("helm.height"))).IsEmpty()); TestFalse(TEXT("By nobody"), Why(*M.Us, FOrder(TEXT("helm.follow"))).IsEmpty());
		auto Can = [&](AActor* A, const TCHAR* Id) { return About(*M.Us, A).ContainsByPredicate([Id](const FOrder& O) { return O.Is(Id); }); };
		TestTrue(TEXT("They stand in her list"), Can(S, TEXT("helm.follow")) && Can(S, TEXT("helm.circle")) && Can(S, TEXT("helm.match")) && !Can(S, TEXT("helm.belay"))); TestFalse(TEXT("and not in a world's"), Can(World, TEXT("helm.follow")) || Can(World, TEXT("helm.height")));
		Give(*M.Us, FOrder(TEXT("helm.follow"), S)); TestTrue(TEXT("Followed, there is belaying it"), Can(S, TEXT("helm.belay")) && !Can(S, TEXT("helm.follow")));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkHelmHeightTest, "Slonk.Helm.Height", SLONK_TEST_FLAGS)
bool FSlonkHelmHeightTest::RunTest(const FString& Parameters)
{
	FHelmStage M(TEXT("SlonkHelmHeight"), 60.f); AStarshipPawn& Us = *M.Us; UStarshipMovementComponent& Move = *Us.Movement; APlanetBody* World = M.World->SpawnActor<APlanetBody>(FVector::ZeroVector, FRotator::ZeroRotator); World->RadiusKm = 3000.f;
	auto Up = [&] { return (Us.GetActorLocation() - World->GetActorLocation()).GetSafeNormal(); }; auto Nose = [&] { return 90.0 - Apart(Us.GetActorForwardVector(), Up()); }; auto Lean = [&] { return 90.0 - Apart(Us.GetActorRightVector(), Up()); };
	Us.SetActorLocationAndRotation(FVector(0.0, 0.0, 3.0e8 + 2.0e6), FRotator(-20.0, 0.0, 15.0)); for (int32 i = 0; i < 12; ++i) { M.Frame(); } Move.SetThrottle(0.01);
	TestTrue(*FString::Printf(TEXT("Over the ground (%.1f km)"), Move.AltitudeAGLCm / 1.0e5), Move.AltitudeAGLCm > 1.5e6);
	if (!TestTrue(TEXT("Given"), Hear(Us, TEXT("Take us down to 300 meters and follow the ground")))) { return false; }
	TestTrue(TEXT("Down, she says"), Told(Us, TEXT("Aye, down to 300 metres"))); M.Seconds = 0.f; double Least = 1.0e30, Fastest = 0.0, Was = Move.AltitudeAGLCm; bool bJump = false;
	while (!Us.IsAtHeight() && M.Seconds < 120.f) { M.Frame(); Least = FMath::Min(Least, Move.AltitudeAGLCm); bJump |= FMath::Abs(Move.AltitudeAGLCm - Was) > 0.25 * Was + 1.0e3; Was = Move.AltitudeAGLCm; }
	const float T = M.Seconds; for (int32 i = 0; i < 24 * 20; ++i) { M.Frame(); Least = FMath::Min(Least, Move.AltitudeAGLCm); }
	AddInfo(FString::Printf(TEXT("20 km down to 300 m in %.1f s, %.0f m at the lowest, %.0f m now; nose %.2f, lean %.2f; %.0f m/s"), T, Least / 100.0, Move.AltitudeAGLCm / 100.0, Nose(), Lean(), Move.Velocity.Size() / 100.0));
	TestTrue(TEXT("There in good time"), T < 90.f); TestFalse(TEXT("With no jump on the way"), bJump); TestTrue(TEXT("No lower"), Least > 2.7e4); TestTrue(TEXT("And there"), FMath::Abs(Move.AltitudeAGLCm - 3.0e4) < 1.0e3); TestTrue(TEXT("On an even keel"), FMath::Abs(Nose()) < 1.0 && FMath::Abs(Lean()) < 1.0); TestTrue(TEXT("At the captain's speed"), FMath::IsNearlyEqual(Move.Throttle, 0.01, 1.0e-6));
	// A turn is on the level; and all stop stops her where she is, as high as she is.
	const FVector Ahead = Us.GetActorForwardVector(); Hear(Us, TEXT("Thirty degrees to port")); M.Seconds = 0.f; while (Us.IsComingAbout() && M.Seconds < 30.f) { M.Frame(); } for (int32 i = 0; i < 48; ++i) { M.Frame(); }
	TestTrue(*FString::Printf(TEXT("Turned (%.1f degrees), and level (%.2f)"), Apart(Ahead, Us.GetActorForwardVector()), Nose()), FMath::Abs(Apart(Ahead, Us.GetActorForwardVector()) - 30.0) < 3.0 && FMath::Abs(Nose()) < 1.0 && Us.IsAtHeight());
	Hear(Us, TEXT("Ahead ten percent")); TestTrue(TEXT("Her speed is the captain's"), Us.IsAtHeight() && FMath::IsNearlyEqual(Move.Throttle, 0.1, 1.0e-6)); Hear(Us, TEXT("All stop")); for (int32 i = 0; i < 48; ++i) { M.Frame(); } TestTrue(TEXT("Stopped, and as high"), Us.IsAtHeight() && FMath::Abs(Move.AltitudeAGLCm - 3.0e4) < 1.0e3 && Move.Velocity.Size() < 1.0e3);
	// Up again; and a nose put up is a height let go.
	TestTrue(TEXT("Climb"), Hear(Us, TEXT("Climb to one kilometer"))); M.Seconds = 0.f; while (!Us.IsAtHeight() && M.Seconds < 60.f) { M.Frame(); } TestTrue(*FString::Printf(TEXT("A kilometre (%.0f m)"), Move.AltitudeAGLCm / 100.0), FMath::Abs(Move.AltitudeAGLCm - 1.0e5) < 4.0e3);
	TestTrue(TEXT("Nose up"), Hear(Us, TEXT("Twenty degrees up")) && !Us.KeepsHeight() && !Move.bTerrainFollow);
	TestTrue(TEXT("Level off"), Hear(Us, TEXT("Level off"))); for (int32 i = 0; i < 24 * 8; ++i) { M.Frame(); } TestTrue(*FString::Printf(TEXT("Level (%.2f), as high as she was (%.0f m)"), Nose(), Move.AltitudeAGLCm / 100.0), FMath::Abs(Nose()) < 1.0 && Us.IsAtHeight() && Move.AltitudeAGLCm > 9.0e4);
	TestTrue(TEXT("Belayed"), Hear(Us, TEXT("Belay that")) && !Us.KeepsHeight() && !Move.bTerrainFollow);
	TestTrue(TEXT("As low as she goes"), Hear(Us, TEXT("Down to five meters")) && Told(Us, TEXT("as low as she'll go"))); TestFalse(TEXT("There is no canyon"), Hear(Us, TEXT("Follow the canyon")));
	// The captain's hand on the lifters, on the way there, has the height.
	Hear(Us, TEXT("Climb to two kilometers")); M.Frame(); Us.HandOnHelm(FVector::ZeroVector, 1.f, false); TestFalse(TEXT("A hand on the lifters"), Us.KeepsHeight() || Us.IsDebugVertical());
	return true;
}

#undef SLONK_TEST_FLAGS
#endif
