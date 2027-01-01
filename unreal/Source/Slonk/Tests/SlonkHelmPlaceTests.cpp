// Slonk - tests of what the helm holds till it is told something else: a place by another ship, and a height over the ground.
#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "SlonkHelmStage.h"
#include "../BorgCube.h"
#include "../Orders.h"
#include "../PhotonTorpedo.h"
#include "../PlanetBody.h"
#include "../StarshipWeaponsComponent.h"
#include "../WarpDriveComponent.h"
#include "Components/BoxComponent.h"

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
	static int32 Times(const AStarshipPawn& Us, const TCHAR* What) { int32 N = 0; for (const FBridgeLogEntry& L : Us.Systems->GetLog()) { N += L.Text.Contains(What); } return N; }
	static bool Told(const AStarshipPawn& Us, const TCHAR* What) { for (const FBridgeLogEntry& L : Us.Systems->GetLog()) { if (L.Text.Contains(What)) { return true; } } return false; }

	/** She goes her way, and turns by so much a second (of the world's). */
	static void Goes(FHelmStage& M, AProceduralStarship* S, double TurnDeg) { if (TurnDeg != 0.0) { S->SetVelocityOf(S->Velocity.RotateAngleAxis(TurnDeg * UGameClockSubsystem::Sim(M.Us, 1.f / 24.f), FVector::UpVector)); S->SetActorRotation(S->Velocity.Rotation()); } }
	/** How near they came on the way from there to here (kilometres): from one frame to the next she may be past and through. */
	static double Passed(const FVector& Then, const FVector& Now) { return FMath::PointDistToSegment(FVector::ZeroVector, Then, Now) / 1.0e5; }
	static FVector Off(const FHelmStage& M, const AActor* A) { return A->GetActorLocation() - M.Us->GetActorLocation(); }
	static float Settle(FHelmStage& M, AProceduralStarship* S, float Most, double TurnDeg = 0.0) { M.Seconds = 0.f; while (!M.Us->GetPlace().bThere && M.Us->GetPlace().Kind != EPlace::None && M.Seconds < Most) { Goes(M, S, TurnDeg); M.Frame(); } return M.Seconds; }
	static FStood Watch(FHelmStage& M, AProceduralStarship* S, float Seconds, double TurnDeg = 0.0)
	{
		FStood St; FVector Was = (M.Us->GetActorLocation() - S->GetActorLocation()).GetSafeNormal(), Then = S->GetActorLocation() - M.Us->GetActorLocation();
		for (float T = 0.f; T < Seconds; T += 1.f / 24.f)
		{
			Goes(M, S, TurnDeg); M.Frame(); const FVector Rel = S->GetActorLocation() - M.Us->GetActorLocation(); const double Km = Rel.Size() / 1.0e5, B = Bears(*M.Us, S);
			St.Nearest = FMath::Min(St.Nearest, Passed(Then, Rel)); Then = Rel; St.Farthest = FMath::Max(St.Farthest, Km); St.Nose = FMath::Max(St.Nose, Apart(M.Us->GetActorForwardVector(), Rel)); St.Low = FMath::Min(St.Low, B); St.High = FMath::Max(St.High, B);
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
		{ TEXT("Level off"), TEXT("helm.height"), -1, 0, nullptr }, { TEXT("Level off at one thousand meters"), TEXT("helm.height"), 1000, 0, nullptr }, { TEXT("Hold this altitude"), TEXT("helm.height"), -1, 0, nullptr }, { TEXT("Maintain altitude"), TEXT("helm.height"), -1, 0, nullptr }, { TEXT("Follow the canyon"), TEXT("helm.canyon"), 0, 0, nullptr }, { TEXT("Follow the canyon at 200 meters"), TEXT("helm.canyon"), 200, 0, nullptr },
		{ TEXT("Stop following her"), TEXT("helm.belay"), 0, 1, nullptr }, { TEXT("Break off pursuit"), TEXT("helm.belay"), 0, 1, nullptr },
		{ TEXT("Follow her, ahead full"), TEXT("helm.follow"), 0, 0, Haul }, { TEXT("Go after her at best speed"), TEXT("helm.follow"), 0, 0, Haul }, { TEXT("Stay close to her"), TEXT("helm.follow"), 0, 0, Haul }, { TEXT("Get behind her"), TEXT("helm.follow"), 0, 0, Haul }, { TEXT("Follow the Hood at 10km"), TEXT("helm.follow"), 10000, 0, Hood },
		{ TEXT("Follow her at 500 m"), TEXT("helm.follow"), 500, 0, Haul }, { TEXT("Follow her at 1.5km"), TEXT("helm.follow"), 1500, 0, Haul }, { TEXT("Follow her at two and a half kilometres"), TEXT("helm.follow"), 2500, 0, Haul }, { TEXT("Close to point five kilometers"), TEXT("helm.range"), 500, 0, Haul },
		{ TEXT("Close to five kilometers from the Hood"), TEXT("helm.range"), 5000, 0, Hood }, { TEXT("Back her off to ten kilometers"), TEXT("helm.range"), 10000, 0, Haul }, { TEXT("Back off ten kilometers"), TEXT("helm.range"), 10000, 0, Haul }, { TEXT("Stand off at ten kilometers"), TEXT("helm.range"), 10000, 0, Haul }, { TEXT("Hold at ten kilometers"), TEXT("helm.range"), 10000, 0, Haul },
		{ TEXT("Stay with that contact"), TEXT("helm.follow"), 0, 0, Haul }, { TEXT("Don't lose that contact"), TEXT("helm.follow"), 0, 0, Haul }, { TEXT("Stay behind it"), TEXT("helm.follow"), 0, 0, Haul }, { TEXT("Keep it behind us"), TEXT("helm.keep"), 180, 0, Haul }, { TEXT("Keep it ahead of us"), TEXT("helm.keep"), 0, 0, Haul }, { TEXT("Keep it ahead of us please"), TEXT("helm.keep"), 0, 0, Haul }, { TEXT("Keep it behind us now"), TEXT("helm.keep"), 180, 0, Haul },
		// And what was something else before.
		{ TEXT("Back her off"), TEXT("helm.reverse"), 0, 0, nullptr },
		{ TEXT("Keep our nose on her"), TEXT("helm.nose"), 0, 0, Haul }, { TEXT("Keep her steady"), TEXT("helm.steady"), 0, 0, nullptr }, { TEXT("Hold this course"), TEXT("helm.steady"), 0, 0, nullptr }, { TEXT("Bring us alongside the Hood"), TEXT("course.go"), 0, 0, Hood }, { TEXT("Hold station on the Hood"), TEXT("orbit.hold"), 0, 0, Hood },
		{ TEXT("Come to starboard"), TEXT("helm.turn"), 0, 10, nullptr }, { TEXT("Down ten degrees"), TEXT("helm.turn"), -10, 0, nullptr }, { TEXT("Back us off"), TEXT("helm.reverse"), 0, 0, nullptr }, { TEXT("Go to the Hood"), TEXT("course.go"), 0, 0, Hood } };
	for (const FCase& C : Cases)
	{
		FOrder O; const bool bRead = Read(Us, C.Said, O); if (!TestTrue(*FString::Printf(TEXT("\"%s\" is made out"), C.Said), bRead)) { continue; }
		TestEqual(*FString::Printf(TEXT("\"%s\""), C.Said), O.Id.ToString(), FString(C.Id)); TestTrue(*FString::Printf(TEXT("\"%s\": %g, %g"), C.Said, O.A, O.B), FMath::IsNearlyEqual(O.A, C.A, 1.0e-6) && FMath::IsNearlyEqual(O.B, C.B, 1.0e-6)); if (C.Of) { TestTrue(*FString::Printf(TEXT("\"%s\": whom"), C.Said), O.Of == C.Of); }
	}
	for (const TCHAR* No : { TEXT("Follow the money"), TEXT("Follow me"), TEXT("Keep her happy"), TEXT("Down to earth"), TEXT("Close to kilometers"), TEXT("Follow her at ten"), TEXT("Keep our people to starboard"), TEXT("Keep her"), TEXT("Stay her"), TEXT("Tail the Long Haul"), TEXT("Stay on target"), TEXT("Stay on it"), TEXT("Don't lose it"), TEXT("Put that right"), TEXT("Put that behind us"), TEXT("Stay on station"), TEXT("Follow her at ten m of rope") }) { FOrder O; TestFalse(*FString::Printf(TEXT("\"%s\" is no order"), No), Read(Us, No, O)); }
	// What is no name is not said to be one that nobody knows.
	for (const TCHAR* No : { TEXT("Stay on course"), TEXT("Follow me"), TEXT("Keep our shields up"), TEXT("Keep your distance") }) { TArray<FOrder> O; FString Answer; ReadAll(Us, No, O, &Answer); TestFalse(*FString::Printf(TEXT("\"%s\": %s"), No, *Answer), Answer.Contains(TEXT("know of no"))); }
	{ TArray<FOrder> O; FString Answer; ReadAll(Us, TEXT("Follow the Potemkin"), O, &Answer); TestTrue(TEXT("The Potemkin is"), Answer.Contains(TEXT("know of no"))); Answer.Reset(); ReadAll(Us, TEXT("Stay behind the Potemkin"), O, &Answer); TestTrue(TEXT("and to stay behind"), Answer.Contains(TEXT("know of no"))); for (const TCHAR* Said : { TEXT("Put the past behind us"), TEXT("Stay behind cover") }) { Answer.Reset(); ReadAll(Us, Said, O, &Answer); TestFalse(*FString::Printf(TEXT("\"%s\" is about nobody"), Said), Answer.Contains(TEXT("know of no"))); } }
	// "Her" is, for the helm, by whom we keep our place, whoever we are locked on; and with nobody of whom it may be meant one is asked.
	{
		AProceduralStarship* Other = M.Add(EStarshipClass::Freighter, TEXT("Other Haul"), FVector(-50.0, 0.0, 0.0)); M.Hud->GetNavObjects(true); FOrder O; FString Answer; TArray<FOrder> All;
		auto Of = [&](const TCHAR* Said) -> AActor* { FOrder R; return Read(Us, Said, R) ? R.Of.Get() : nullptr; };
		TestTrue(TEXT("Following the Hood"), Hear(Us, TEXT("Follow the Hood")));
		for (const bool bLocked : { true, false })
		{
			Us.Weapons->LockedTarget = bLocked ? Haul : nullptr; const TCHAR* const When = bLocked ? TEXT("locked on another") : TEXT("locked on nobody");
			for (const TCHAR* Said : { TEXT("Keep her to starboard"), TEXT("Circle her"), TEXT("Stay alongside her"), TEXT("Stay ten kilometers from her"), TEXT("Stay ten kilometers off"), TEXT("Match her course and speed"), TEXT("Close to five kilometers") }) { TestTrue(*FString::Printf(TEXT("\"%s\", %s"), Said, When), Of(Said) == Hood); }
			// (High in orbit it is how near still, and low over the ground how high.)
			for (const double Up : { 3.0e7, 2.0e5 }) { Us.Movement->AltitudeAGLCm = Up; TestTrue(*FString::Printf(TEXT("Come to ten kilometres, %.0f km up"), Up / 1.0e5), Read(Us, TEXT("Come to ten kilometers"), O) && O.Is(Up > 1.0e7 ? TEXT("helm.range") : TEXT("helm.height"))); } Us.Movement->AltitudeAGLCm = -1.0;
			TestTrue(TEXT("Stop following her"), Read(Us, TEXT("Stop following her"), O) && O.Is(TEXT("helm.belay"))); TestTrue(TEXT("Come to ten kilometres is how near"), Read(Us, TEXT("Come to ten kilometers"), O) && O.Is(TEXT("helm.range")) && O.Of == Hood);
		}
		Us.Weapons->LockedTarget = Haul; TestTrue(TEXT("To follow her is of the other"), Of(TEXT("Follow her")) == Haul); Us.Weapons->LockedTarget = nullptr; Hear(Us, TEXT("Belay that"));
		for (const TCHAR* Said : { TEXT("Come alongside"), TEXT("Match course and speed"), TEXT("Close to five kilometers") }) { Answer.Reset(); TestTrue(*FString::Printf(TEXT("\"%s\", of two: which"), Said), !ReadAll(Us, Said, All, &Answer) && Answer.Contains(TEXT("Which of them"))); }
		M.Ships.Remove(Other); Other->Destroy(); Us.Weapons->LockedTarget = Haul; M.Hud->GetNavObjects(true);
	}
	// What stands on the display is read as it was meant.
	for (const FOrder& O : { FOrder(TEXT("helm.follow"), Hood, 10000.0), FOrder(TEXT("helm.follow"), Hood), FOrder(TEXT("helm.follow"), Hood, 2000000.0), FOrder(TEXT("helm.keep"), Hood, 135.0), FOrder(TEXT("helm.keep"), Hood, -45.0, 20000.0), FOrder(TEXT("helm.keep"), Hood, 0.0), FOrder(TEXT("helm.keep"), Hood, 180.0),
		FOrder(TEXT("helm.circle"), Hood, 5000.0), FOrder(TEXT("helm.match"), Hood), FOrder(TEXT("helm.match"), Hood, 1.0), FOrder(TEXT("helm.range"), Hood, 1500.0), FOrder(TEXT("helm.height"), nullptr, 300.0), FOrder(TEXT("helm.height"), nullptr, -1.0), FOrder(TEXT("helm.canyon"), nullptr, 200.0), FOrder(TEXT("helm.belay")), FOrder(TEXT("helm.belay"), nullptr, 0.0, 1.0) })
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
		AddInfo(FString::Printf(TEXT("%s: there in %.1f s; then %.2f to %.2f km off, nose %.1f degrees off at the most, x%.0f at the most (%s)"), *Which, T, St.Nearest, St.Farthest, St.Nose, M.Fastest, *M.Clock->HoldReason()));
		TestTrue(*(Which + TEXT(": at the clock that was asked")), C.KmS > 0.0 || M.Fastest > 0.9f * C.Asked); TestTrue(*(Which + TEXT(": there")), T < (C.From.X < 0.0 ? 40.f : 30.f)); TestTrue(*(Which + TEXT(": and she says so")), Told(*M.Us, TEXT("5 kilometres off"))); TestTrue(*(Which + TEXT(": as far off as was asked")), St.Nearest > 4.5 && St.Farthest < 5.6); TestTrue(*(Which + TEXT(": nose on her")), St.Nose < 8.0);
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
	// One that is astern of us, and nearer than she is to be: we turn to her, and do not back into her.
	for (const FVector& From : { FVector(-10.0, 0.0, 0.0), FVector(-10.0, 1.0, 0.0), FVector(0.0, 8.0, 1.0) })
	{
		FHelmStage M(TEXT("SlonkHelmFollowAstern"), 1.f); AProceduralStarship* S = M.Add(EStarshipClass::Freighter, TEXT("Windfall"), From); M.Hud->GetNavObjects(true); const FString Which = FString::Printf(TEXT("From %s"), *From.ToCompactString());
		TestTrue(TEXT("Given"), Hear(*M.Us, TEXT("Follow the Windfall at fifty kilometers"))); double Least = M.Km(S); M.Seconds = 0.f; while (!M.Us->GetPlace().bThere && M.Seconds < 60.f) { const FVector Then = Off(M, S); M.Frame(); Least = FMath::Min(Least, Passed(Then, Off(M, S))); }
		TestTrue(*FString::Printf(TEXT("%s: never nearer (%.2f km)"), *Which, Least), Least > From.Size() * 0.95); TestTrue(*FString::Printf(TEXT("%s: and there (%.1f km after %.0f s)"), *Which, M.Km(S), M.Seconds), FMath::Abs(M.Km(S) - 50.0) < 3.0 && M.Seconds < 40.f);
	}
	// One that fights us as we go: we do not drive each other on.
	for (const TCHAR* Said : { TEXT("Follow her at five kilometers"), TEXT("Keep her to starboard at five kilometers"), TEXT("Match course and speed") })
	{
		FHelmStage M(TEXT("SlonkHelmFights"), 1.f); AProceduralStarship* S = M.Add(EStarshipClass::D7, TEXT("Klingon"), FVector(12.0, 3.0, 0.0)); M.Hud->GetNavObjects(true); M.Ships.Reset(); M.Us->Weapons->LockedTarget = S; M.Hit(S, 20.f); double Fastest = 0.0, Farthest = 0.0, OfHers = 0.0; int32 Runs = 0;
		TestTrue(Said, Hear(*M.Us, Said)); for (int32 i = 0; i < 24 * 90; ++i) { S->Tick(1.f / 24.f); M.Frame(); Fastest = FMath::Max(Fastest, M.Us->Movement->Velocity.Size() / 1.0e5); Farthest = FMath::Max(Farthest, M.Km(S)); if (S->Conduct->FliesBy(M.Us)) { ++Runs; OfHers = FMath::Max(OfHers, M.Us->PlaceWay(S).Size()); } }
		AddInfo(FString::Printf(TEXT("\"%s\", and she is at us: %.1f km/s at the most, %.1f km/s at the end; %.0f km off at the most, %.1f at the end"), Said, Fastest, M.Us->Movement->Velocity.Size() / 1.0e5, Farthest, M.Km(S)));
		const bool bMatch = FCString::Strstr(Said, TEXT("Match")) != nullptr; TestTrue(TEXT("She is at us, and we keep our place"), S->Conduct->GetFoe() == M.Us && (M.Us->GetPlace().Kind != EPlace::None) == !bMatch && !Told(*M.Us, TEXT("The throttle's yours")));
		TestTrue(*FString::Printf(TEXT("Coming at us (%d frames) she has no way of her own that we would go along with"), Runs), Runs > 24 && OfHers == 0.0);
		if (bMatch) { TestTrue(TEXT("One that is at us has no course to match"), Told(*M.Us, TEXT("no course to match")) && Why(*M.Us, FOrder(TEXT("helm.match"), S)).Contains(TEXT("no course to match"))); } TestTrue(TEXT("No faster and faster"), M.Us->Movement->Velocity.Size() < 2.0e6);
	}
	// A torpedo that we run into bursts on us, and does not stop us.
	for (const bool bBursts : { true, false })
	{
		FHelmStage M(TEXT("SlonkHelmTorpedo"), 1.f); M.Us->Movement->SetThrottle(0.1); for (int32 i = 0; i < 24 * 3; ++i) { M.Frame(); } const double Was = M.Us->Movement->Velocity.Size();
		APhotonTorpedo* T = M.World->SpawnActor<APhotonTorpedo>(M.Us->GetActorLocation() + M.Us->GetActorForwardVector() * (M.Us->Movement->HullExtentCm.X + Was * 0.1), FRotator::ZeroRotator); if (bBursts) { T->DispatchBeginPlay(); }
		for (int32 i = 0; i < 12; ++i) { M.Frame(); } const FString Which = bBursts ? TEXT("One that bursts") : TEXT("One that does not"); TestTrue(*(Which + TEXT(": met")), bBursts ? !IsValid(T) : IsValid(T) && M.Us->CollisionBox->GetMoveIgnoreActors().Contains(T));
		TestTrue(*FString::Printf(TEXT("%s: she goes on (%.0f m/s of %.0f)"), *Which, M.Us->Movement->Velocity.Size() / 100.0, Was / 100.0), Was > 1.0e5 && M.Us->Movement->Velocity.Size() > Was * 0.95 && M.Us->Movement->Throttle == 0.1);
	}
	// Her way led by a station: we wait, and do not follow through it.
	{
		FHelmStage M(TEXT("SlonkHelmStation"), 1.f); ASpaceStation* Dock = M.World->SpawnActor<ASpaceStation>(FVector(3.0e6, 0.0, 0.0), FRotator::ZeroRotator); AProceduralStarship* S = M.Add(EStarshipClass::Freighter, TEXT("Windfall"), FVector(60.0, 0.0, 0.0)); M.Hud->GetNavObjects(true); double Least = 1.0e9;
		TestTrue(TEXT("Given"), Hear(*M.Us, TEXT("Follow the Windfall at five kilometers"))); for (int32 i = 0; i < 24 * 15; ++i) { M.Frame(); Least = FMath::Min(Least, FVector::Dist(Dock->GetActorLocation(), M.Us->GetActorLocation())); }
		TestTrue(*FString::Printf(TEXT("Not into the station (%.1f km, and she is %.1f km across)"), Least / 1.0e5, Dock->SizeCm / 1.0e5), Least > Dock->GetBoundingRadiusCm() && M.Us->GetPlace().bWaits && Told(*M.Us, TEXT("between us and")));
	}
	// What is behind her is not between us: a world, and at every speed of the clock; nor a station that we lie close by.
	for (const float Asked : { 1.f, 60.f }) { for (const TCHAR* Said : { TEXT("Follow the Windfall at five kilometers"), TEXT("Keep the Windfall to starboard at five kilometers"), TEXT("Come alongside the Windfall") })
	{
		FHelmStage M(TEXT("SlonkHelmBeyond"), Asked); APlanetBody* World = M.World->SpawnActor<APlanetBody>(FVector(8.0e8, 0.0, 0.0), FRotator::ZeroRotator); World->RadiusKm = 2000.f; AProceduralStarship* S = M.Add(EStarshipClass::Freighter, TEXT("Windfall"), FVector(5000.0, 0.0, 0.0)); M.Hud->GetNavObjects(true); const FString Which = FString::Printf(TEXT("\"%s\", x%g, a world behind her"), Said, Asked);
		TestTrue(*(Which + TEXT(": given")), Hear(*M.Us, Said)); const float T = Settle(M, S, 90.f); AddInfo(FString::Printf(TEXT("%s: there in %.1f s, %.2f km off"), *Which, T, M.Km(S))); TestTrue(*(Which + TEXT(": gone to")), T < 90.f && M.Km(S) < 6.0 && !Told(*M.Us, TEXT("between us")) && !Told(*M.Us, TEXT("in the way")));
	} }
	{
		FHelmStage M(TEXT("SlonkHelmBeside"), 1.f); ASpaceStation* Dock = M.World->SpawnActor<ASpaceStation>(FVector(1.0e7, 0.0, 0.0), FRotator::ZeroRotator); const double Close = (Dock->GetBoundingRadiusCm() * 1.1 + M.Us->Movement->HullExtentCm.X) * 0.9; Dock->SetActorLocation(FVector(-Close, 0.0, 0.0));
		AProceduralStarship* S = M.Add(EStarshipClass::Freighter, TEXT("Windfall"), FVector(-2.0, 8.0, 0.0)); M.Hud->GetNavObjects(true); TestTrue(TEXT("Given"), Hear(*M.Us, TEXT("Follow the Windfall at three kilometers"))); const float T = Settle(M, S, 60.f);
		TestTrue(*FString::Printf(TEXT("From beside a station (%.1f km) she goes (%.1f s, %.2f km)"), Close / 1.0e5, T, M.Km(S)), T < 60.f && FMath::Abs(M.Km(S) - 3.0) < 0.4 && !Told(*M.Us, TEXT("between us")));
	}
	// In company with her, and our way leads into a station that hers does not: we stop before it.
	for (const TCHAR* Said : { TEXT("Match course and speed with the Windfall"), TEXT("Keep the Windfall to starboard at five kilometers"), TEXT("Come alongside the Windfall"), TEXT("Follow the Windfall at five kilometers") })
	{
		FHelmStage M(TEXT("SlonkHelmPastStation"), 1.f); ASpaceStation* Dock = M.World->SpawnActor<ASpaceStation>(FVector(0.0, 0.0, 9.0e8), FRotator::ZeroRotator); AProceduralStarship* S = M.Add(EStarshipClass::Freighter, TEXT("Windfall"), FVector(10.0, 8.0, 0.0)); S->SetVelocityOf(FVector(2.0e6, 0.0, 0.0)); M.Hud->GetNavObjects(true);
		TestTrue(Said, Hear(*M.Us, Said)); Settle(M, S, 60.f); Watch(M, S, 5.f); TestTrue(*FString::Printf(TEXT("\"%s\": there, and under way with her"), Said), M.Us->GetPlace().bThere && M.Us->Movement->Velocity.Size() > 1.9e6);
		Dock->SetActorLocation(M.Us->GetActorLocation() + M.Us->Movement->Velocity * 10.0); double Least = 1.0e9; for (int32 i = 0; i < 24 * 15; ++i) { M.Frame(); Least = FMath::Min(Least, FVector::Dist(Dock->GetActorLocation(), M.Us->GetActorLocation())); }
		AddInfo(FString::Printf(TEXT("\"%s\", and a station before us: %.1f km from it at the least"), Said, Least / 1.0e5)); TestTrue(*FString::Printf(TEXT("\"%s\": not into the station (%.2f km)"), Said, Least / 1.0e5), Least > Dock->GetBoundingRadiusCm() && Told(*M.Us, TEXT("between us and")));
	}
	// Going round one that lies close by a station, or that goes round it: not into it either.
	for (const FVector& Lies : { FVector(0.0, 2.5, 0.0), FVector(2.5, 2.5, 0.0) }) { for (const double Off : { 2.5, 4.0 })
	{
		FHelmStage M(TEXT("SlonkHelmRoundStation"), 1.f); AProceduralStarship* S = M.Add(EStarshipClass::Freighter, TEXT("Windfall"), Lies); ASpaceStation* Dock = M.World->SpawnActor<ASpaceStation>(S->GetActorLocation() + FVector(0.0, Off * 1.0e5, 0.0), FRotator::ZeroRotator); M.Hud->GetNavObjects(true); M.Us->Movement->SetThrottle(0.03); double Least = 1.0e9;
		TestTrue(TEXT("Given"), Hear(*M.Us, TEXT("Circle the Windfall at two and a half kilometers"))); for (int32 i = 0; i < 24 * 60; ++i) { M.Frame(); Least = FMath::Min(Least, FVector::Dist(Dock->GetActorLocation(), M.Us->GetActorLocation())); }
		AddInfo(FString::Printf(TEXT("Round one %.1f km from a station, from %s: %.2f km from its middle at the least (%.2f is as near as we go)"), Off, *Lies.ToCompactString(), Least / 1.0e5, (Dock->GetBoundingRadiusCm() * 1.1 + M.Us->Movement->HullExtentCm.X) / 1.0e5));
		TestTrue(TEXT("Not into the station, and it is said"), Least > Dock->SizeCm * 0.5 + M.Us->Movement->HullExtentCm.X && Told(*M.Us, TEXT("no going round")));
	} }
	for (const double Off : { 2.6, 3.0 })
	{
		FHelmStage M(TEXT("SlonkHelmRoundIt"), 1.f); ASpaceStation* Dock = M.World->SpawnActor<ASpaceStation>(FVector(1.0e6, 0.0, 0.0), FRotator::ZeroRotator); AProceduralStarship* S = M.Add(EStarshipClass::Freighter, TEXT("Windfall"), FVector(10.0, -Off, 0.0)); M.Hud->GetNavObjects(true); M.Ships.Reset(); double Least = 1.0e9;
		TestTrue(TEXT("Given"), Hear(*M.Us, TEXT("Follow the Windfall at three kilometers"))); for (int32 i = 0; i < 24 * 90; ++i) { const double A = 0.12 * i / 24.0; const FVector Out(FMath::Sin(A), -FMath::Cos(A), 0.0); S->SetActorLocation(Dock->GetActorLocation() + Out * Off * 1.0e5); S->SetVelocityOf(FVector(FMath::Cos(A), FMath::Sin(A), 0.0) * 0.12 * Off * 1.0e5); M.Frame(); Least = FMath::Min(Least, FVector::Dist(Dock->GetActorLocation(), M.Us->GetActorLocation())); }
		AddInfo(FString::Printf(TEXT("Behind one that goes round a station at %.1f km: %.2f km from its middle at the least, said %d times"), Off, Least / 1.0e5, Times(*M.Us, TEXT("is between us")))); TestTrue(TEXT("After her, and not only where she was"), Least < 6.0e5); TestTrue(TEXT("Not into the station after her"), Least > Dock->SizeCm * 0.5 + M.Us->Movement->HullExtentCm.X);
	}
	// What is in the way is said once, and not every time that it comes and goes at the edge of a station's sphere, or of a world.
	for (const double Clock : { 1.0, 10.0 }) { for (const double Out : { 3.0, 4.0, 8.0 })
	{
		FHelmStage M(TEXT("SlonkHelmSaidOnce"), Clock); ASpaceStation* Dock = M.World->SpawnActor<ASpaceStation>(FVector(1.5e6, 0.0, 0.0), FRotator::ZeroRotator); AProceduralStarship* S = M.Add(EStarshipClass::Freighter, TEXT("Windfall"), FVector(15.0, -Out, 0.0)); M.Hud->GetNavObjects(true); M.Ships.Reset(); double A = 0.0; const double Rate = 2.0 / Out;
		TestTrue(TEXT("Given"), Hear(*M.Us, TEXT("Follow the Windfall at three kilometers"))); for (int32 i = 0; i < 24 * 120; ++i) { A += Rate / Clock * UGameClockSubsystem::Sim(M.Us, 1.f / 24.f); S->SetActorLocation(Dock->GetActorLocation() + FVector(FMath::Sin(A), -FMath::Cos(A), 0.0) * Out * 1.0e5); S->SetVelocityOf(FVector(FMath::Cos(A), FMath::Sin(A), 0.0) * Rate / Clock * Out * 1.0e5); M.Frame(); }
		const int32 N = Times(*M.Us, TEXT("is between us")); AddInfo(FString::Printf(TEXT("A patrol round a station at %.0f km, x%.0f: said %d times in 120 s"), Out, Clock, N)); TestTrue(*FString::Printf(TEXT("Not said over and over (%d times)"), N), N <= 7);
	} }
	for (const double Up : { 30.0, 60.0 })
	{
		FHelmStage M(TEXT("SlonkHelmSaidOnceWorld"), 1.f); APlanetBody* World = M.World->SpawnActor<APlanetBody>(FVector(0.0, 0.0, -1.0e8), FRotator::ZeroRotator); World->RadiusKm = 1000.f; World->SetActorLocation(FVector(0.0, 0.0, -World->GetRadiusCm() - Up * 1.0e5)); AProceduralStarship* S = M.Add(EStarshipClass::Freighter, TEXT("Windfall"), FVector(50.0, 0.0, 0.0)); M.Hud->GetNavObjects(true);
		TestTrue(TEXT("Given"), Hear(*M.Us, TEXT("Keep the Windfall to starboard at one hundred kilometers"))); Watch(M, S, 120.f); const int32 N = Times(*M.Us, TEXT("is between us")) + Times(*M.Us, TEXT("no going round")); AddInfo(FString::Printf(TEXT("%.0f km over a world: said %d times in 120 s, %.1f km off"), Up, N, M.Km(S))); TestTrue(*FString::Printf(TEXT("Nor over a world (%d times)"), N), N <= 7);
	}
	// One that lies in the body of a station, and our place well clear of it: gone to. And from close by a station she goes to anybody whom it does not stand before.
	for (const TCHAR* Said : { TEXT("Follow the Windfall at ten kilometers"), TEXT("Keep the Windfall to starboard at ten kilometers") })
	{
		FHelmStage M(TEXT("SlonkHelmInStation"), 1.f); ASpaceStation* Dock = M.World->SpawnActor<ASpaceStation>(FVector(1.0e7, 0.0, 0.0), FRotator::ZeroRotator); AProceduralStarship* S = M.Add(EStarshipClass::Freighter, TEXT("Windfall"), FVector(100.0, 1.0, 0.0)); M.Hud->GetNavObjects(true); TestTrue(TEXT("Given"), Hear(*M.Us, Said));
		const float T = Settle(M, S, 90.f); const FStood St = Watch(M, S, 20.f); AddInfo(FString::Printf(TEXT("\"%s\", one that lies in a station: there in %.1f s, %.2f to %.2f km off, %.2f km from its middle"), Said, T, St.Nearest, St.Farthest, FVector::Dist(Dock->GetActorLocation(), M.Us->GetActorLocation()) / 1.0e5));
		TestTrue(*FString::Printf(TEXT("\"%s\", one that lies in a station: there"), Said), T < 90.f && St.Nearest > 9.0 && St.Farthest < 11.0);
	}
	for (const double Deg : { 52.0, 60.0, 72.0 })
	{
		FHelmStage M(TEXT("SlonkHelmByStation"), 1.f); ASpaceStation* Dock = M.World->SpawnActor<ASpaceStation>(FVector(FMath::Cos(FMath::DegreesToRadians(Deg)), FMath::Sin(FMath::DegreesToRadians(Deg)), 0.0) * 2.74e5, FRotator::ZeroRotator); AProceduralStarship* S = M.Add(EStarshipClass::Freighter, TEXT("Windfall"), FVector(20.0, 0.0, 0.0)); M.Hud->GetNavObjects(true); TestTrue(TEXT("Given"), Hear(*M.Us, TEXT("Follow the Windfall at five kilometers")));
		double Least = 1.0e9; for (M.Seconds = 0.f; !M.Us->GetPlace().bThere && M.Seconds < 60.f; ) { M.Frame(); Least = FMath::Min(Least, FVector::Dist(Dock->GetActorLocation(), M.Us->GetActorLocation())); }
		AddInfo(FString::Printf(TEXT("From close by a station, %.0f degrees off our way: there in %.1f s, %.2f km from its middle at the least"), Deg, M.Seconds, Least / 1.0e5)); TestTrue(*FString::Printf(TEXT("From close by a station, %.0f degrees off our way: there, and not into it"), Deg), M.Seconds < 60.f && Least > Dock->SizeCm * 0.5 + M.Us->Movement->HullExtentCm.X);
	}
	// Holding for a station she holds, and does not creep up to it, however fast the clock goes meanwhile.
	struct FCreep { float Asked; double At; FVector Lies; double Off; };
	for (const FCreep& C : { FCreep{ 600.f, 9.0, FVector(12.0, 8.0, 0.0), 6.0 }, FCreep{ 60.f, 9.0, FVector(12.0, 8.0, 0.0), 6.0 }, FCreep{ 60.f, 4.8, FVector(7.0, 6.0, 0.0), 4.2 } })
	{
		FHelmStage M(TEXT("SlonkHelmCreep"), C.Asked); ASpaceStation* Dock = M.World->SpawnActor<ASpaceStation>(FVector(C.At * 1.0e5, 0.0, 0.0), FRotator::ZeroRotator); AProceduralStarship* S = M.Add(EStarshipClass::Freighter, TEXT("Windfall"), C.Lies); M.Hud->GetNavObjects(true);
		AStarshipPawn::FHelmPlace P; P.Kind = EPlace::With; P.bHers = true; P.RangeCm = C.Off * 1.0e5; M.Us->KeepPlace(S, P); double Least = 1.0e9; for (int32 i = 0; i < 24 * 90; ++i) { M.Frame(); Least = FMath::Min(Least, FVector::Dist(Dock->GetActorLocation(), M.Us->GetActorLocation())); }
		AddInfo(FString::Printf(TEXT("Holding for a station at %.1f km, x%.0f: %.2f km from its middle at the least, x%.0f at the most"), C.At, C.Asked, Least / 1.0e5, M.Fastest)); TestTrue(*FString::Printf(TEXT("She holds, and does not creep up to it (%.2f km of %.1f)"), Least / 1.0e5, C.At), Least > (C.At - 0.6) * 1.0e5 && Told(*M.Us, TEXT("is between us")) && M.Fastest > 0.9f * C.Asked);
	}
	// Nor do the thrusters carry her into it, by one that hardly goes.
	for (const double Ms : { 15.0, 30.0, 60.0, 90.0, 110.0 })
	{
		FHelmStage M(TEXT("SlonkHelmDrifts"), 1.f); ASpaceStation* Dock = M.World->SpawnActor<ASpaceStation>(FVector(5.0e5, 3.0e4, 0.0), FRotator::ZeroRotator); AProceduralStarship* S = M.Add(EStarshipClass::Freighter, TEXT("Windfall"), FVector(0.0, -3.0, 0.0)); S->SetVelocityOf(FVector(Ms * 100.0, 0.0, 0.0)); M.Hud->GetNavObjects(true); double Least = 1.0e9;
		TestTrue(TEXT("Given"), Hear(*M.Us, TEXT("Match course and speed with the Windfall"))); for (int32 i = 0; i < 24 * (Ms < 20.0 ? 300 : 150); ++i) { M.Frame(); Least = FMath::Min(Least, FVector::Dist(Dock->GetActorLocation(), M.Us->GetActorLocation())); }
		AddInfo(FString::Printf(TEXT("With one at %.0f m/s past a station: %.2f km from its middle at the least"), Ms, Least / 1.0e5)); TestTrue(*FString::Printf(TEXT("Not into the station by the thrusters, and it is said (%.0f m/s, %.2f km)"), Ms, Least / 1.0e5), Least > Dock->SizeCm * 0.5 + M.Us->Movement->HullExtentCm.X && Told(*M.Us, TEXT("is between us")));
	}
	// A Spacedock is more than a ball: from close by its shaft she does not go through that.
	{
		FHelmStage M(TEXT("SlonkHelmShaft"), 1.f); const double D = 5.5e5, Down = 0.62 * D, Aside = 3.0e5; ASpaceStation* Dock = M.World->SpawnActor<ASpaceStation>(FVector(Aside, 2.0e4, Down), FRotator::ZeroRotator); Dock->Style = EStationStyle::Spacedock; Dock->SizeCm = D; Dock->Rebuild();
		AProceduralStarship* S = M.Add(EStarshipClass::Freighter, TEXT("Windfall"), FVector(20.0, 0.0, 0.0)); M.Hud->GetNavObjects(true); TestTrue(TEXT("Not in harbour"), !Dock->InHarbour(FVector::ZeroVector)); TestTrue(TEXT("Given"), Hear(*M.Us, TEXT("Follow the Windfall at five kilometers"))); double Least = 1.0e9;
		for (int32 i = 0; i < 24 * 40; ++i) { M.Frame(); const FVector At = M.Us->GetActorLocation() - Dock->GetActorLocation(); Least = FMath::Min(Least, FMath::PointDistToSegment(At, FVector(0.0, 0.0, -0.73 * D), FVector(0.0, 0.0, 0.73 * D))); }
		AddInfo(FString::Printf(TEXT("By the shaft of a Spacedock (%.2f km in radius, %.2f from its middle): %.2f km from the shaft at the least"), Dock->GetBoundingRadiusCm() / 1.0e5, FVector::Dist(Dock->GetActorLocation(), FVector::ZeroVector) / 1.0e5, Least / 1.0e5)); TestTrue(*FString::Printf(TEXT("Not through the shaft (%.2f km)"), Least / 1.0e5), Least > 1.0e5 && Told(*M.Us, TEXT("is between us")));
	}
	// Both of us close in by the same station, and nearer to each other than was asked: she makes room, and does not stand there for a hair's breadth.
	for (int32 k = 0; k < 6; ++k)
	{
		const double A = 0.35 * k, R = 1.8e5 + 5.0e3 * k; const FVector Us(FMath::Cos(A) * R, FMath::Sin(A) * R, 1.0e4 * k), Her(FMath::Cos(A + 0.55) * R, FMath::Sin(A + 0.55) * R, 0.0);
		FHelmStage M(TEXT("SlonkHelmBothIn"), 1.f); M.World->SpawnActor<ASpaceStation>(-Us, FRotator::ZeroRotator); AProceduralStarship* S = M.Add(EStarshipClass::Freighter, TEXT("Windfall"), (Her - Us) / 1.0e5); M.Us->Weapons->LockedTarget = S; M.Hud->GetNavObjects(true); TestTrue(TEXT("Given"), Hear(*M.Us, TEXT("Follow her at three kilometers")));
		const float T = Settle(M, S, 60.f); AddInfo(FString::Printf(TEXT("Both close in by a station, %.2f km apart: there in %.1f s, %.2f km off"), FVector::Dist(Us, Her) / 1.0e5, T, M.Km(S))); TestTrue(*FString::Printf(TEXT("Not held for ever by a hair's breadth (%.2f km)"), M.Km(S)), T < 60.f);
	}
	// A cube comes at us and nowhere else: that is no way that we would go with it.
	{
		FHelmStage M(TEXT("SlonkHelmPlaceCube"), 1.f); ABorgCube* Cube = M.World->SpawnActor<ABorgCube>(FVector(1.0e7, 0.0, 0.0), FRotator::ZeroRotator); Cube->GetRootComponent()->ComponentVelocity = FVector(-1.2e6, 0.0, 0.0); TestTrue(TEXT("A cube has no way of its own by us"), M.Us->PlaceWay(Cube).IsZero());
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
		AddInfo(FString::Printf(TEXT("%s: %.2f to %.2f km off, bearing %.1f to %.1f, %.1f degrees over our wings at the most, %.0f degrees round, x%.0f at the most (%s)"), *Which, St.Nearest, St.Farthest, St.Low, St.High, St.Up, St.Round, M.Fastest, *M.Clock->HoldReason()));
		TestTrue(*(Which + TEXT(": on that side")), FMath::Abs(St.Low - C.Want) < 25.0 && FMath::Abs(St.High - C.Want) < 25.0); TestTrue(*(Which + TEXT(": as far off as she was")), St.Nearest > Off * 0.85 && St.Farthest < Off * 1.2);
		TestTrue(*(Which + TEXT(": level with our wings")), St.Up < 12.0); TestTrue(*(Which + TEXT(": and round her")), St.Round > 300.0); TestEqual(TEXT("The captain's speed is kept"), M.Us->GetPlace().Asked, C.Throttle, 1.0e-6);
	}
	// At rest, and a distance named: she gets under way for it, and says so; and is there, and no nearer on the way.
	struct FNamed { const TCHAR* Said; FVector From; double Km, Want; };
	for (const FNamed& C : { FNamed{ TEXT("Keep the Windfall to starboard at five kilometers"), FVector(20.0, 2.0, 0.0), 5.0, 90.0 }, FNamed{ TEXT("Keep the Windfall to port at twenty kilometers"), FVector(6.0, 0.0, 0.0), 20.0, -90.0 }, FNamed{ TEXT("Keep the Windfall off our port bow at ten kilometers"), FVector(30.0, 5.0, 0.0), 10.0, -90.0 },
		FNamed{ TEXT("Keep the Windfall dead ahead at ten kilometers"), FVector(-30.0, 5.0, 0.0), 10.0, 0.0 }, FNamed{ TEXT("Keep the Windfall dead ahead at ten kilometers"), FVector(-3.0, 0.0, 0.0), 10.0, 0.0 }, FNamed{ TEXT("Keep the Windfall astern at ten kilometers"), FVector(4.0, 1.0, 0.0), 10.0, 180.0 }, FNamed{ TEXT("Circle the Windfall"), FVector(8.0, 0.0, 0.0), 8.0, 90.0 }, FNamed{ TEXT("Circle the Windfall at five kilometers"), FVector(8.0, -1.0, 0.0), 5.0, -90.0 } })
	{
		FHelmStage M(TEXT("SlonkHelmNamed"), 1.f); AProceduralStarship* S = M.Add(EStarshipClass::Freighter, TEXT("Windfall"), C.From); M.Hud->GetNavObjects(true); const FString Which = FString::Printf(TEXT("\"%s\" from %s"), C.Said, *C.From.ToCompactString());
		if (!TestTrue(*(Which + TEXT(": given")), Hear(*M.Us, C.Said))) { continue; } TestTrue(*(Which + TEXT(": that it takes some way is said")), Told(*M.Us, TEXT("getting under way")));
		double Least = M.Km(S), Most = Least; M.Seconds = 0.f; while (M.Seconds < 60.f && !M.Us->GetPlace().bThere) { M.Frame(); Least = FMath::Min(Least, M.Km(S)); Most = FMath::Max(Most, M.Km(S)); } const float T = M.Seconds; const FStood In = Watch(M, S, 6.f), St = Watch(M, S, 20.f); Least = FMath::Min3(Least, In.Nearest, St.Nearest);
		AddInfo(FString::Printf(TEXT("%s: there in %.1f s, %.2f km at the nearest and %.2f at the farthest on the way; then %.2f to %.2f km off, and bearing %.1f to %.1f; after that %.2f to %.2f, and %.1f to %.1f"), *Which, T, Least, Most, In.Nearest, In.Farthest, In.Low, In.High, St.Nearest, St.Farthest, St.Low, St.High));
		TestTrue(*(Which + TEXT(": there")), T < 45.f); TestTrue(*(Which + TEXT(": as far off as was asked")), In.Nearest > C.Km * 0.85 && In.Farthest < C.Km * 1.15 && St.Nearest > C.Km * 0.93 && St.Farthest < C.Km * 1.07); TestTrue(*(Which + TEXT(": with no run past her")), Most < FMath::Max(C.From.Size(), C.Km) * 1.3); TestTrue(*(Which + TEXT(": and not into her")), Least * 1.0e5 > FMath::Min(M.Us->PlaceClearCm(S) * 0.9, C.From.Size() * 0.9e5));
		if (C.Want == 180.0) { TestTrue(*(Which + TEXT(": astern")), FMath::Abs(Bears(*M.Us, S)) > 170.0); } else { TestTrue(*(Which + TEXT(": on that side")), FMath::Abs(In.Low - C.Want) < 25.0 && FMath::Abs(In.High - C.Want) < 25.0 && FMath::Abs(St.Low - C.Want) < 6.0 && FMath::Abs(St.High - C.Want) < 6.0); }
	}
	// After following one that lies still she lies still: what the helm had on the throttle for the last of it is not the captain's.
	for (const float Asked : { 1.f, 60.f })
	{
		FHelmStage M(TEXT("SlonkHelmStill"), Asked); AProceduralStarship* S = M.Add(EStarshipClass::Excelsior, TEXT("Windfall"), FVector(20.0, 12.0, 0.0)); M.Hud->GetNavObjects(true); TestTrue(TEXT("Followed"), Hear(*M.Us, TEXT("Follow the Windfall at three kilometers"))); Settle(M, S, 60.f); Watch(M, S, 8.f);
		TestTrue(TEXT("At rest"), M.Us->Movement->Throttle == 0.0); TestTrue(TEXT("Given"), Hear(*M.Us, TEXT("Keep the Windfall to starboard"))); const FStood St = Watch(M, S, 30.f); TestTrue(*FString::Printf(TEXT("x%g: she lies where she lay (%.2f to %.2f km)"), Asked, St.Nearest, St.Farthest), St.Nearest > 2.8 && St.Farthest < 3.2 && M.Us->Movement->Throttle == 0.0);
	}
	// With way on us astern: nobody is backed into, and a distance that was named is come to from there as well.
	struct FBack { const TCHAR* Said; FVector From; double Km, Throttle; };
	for (const FBack& C : { FBack{ TEXT("Keep the Windfall dead astern at ten kilometers"), FVector(1000.0, 0.0, 0.0), 10.0, -0.25 }, FBack{ TEXT("Keep the Windfall dead astern at ten kilometers"), FVector(-20.0, 1.0, 0.0), 10.0, -0.04 }, FBack{ TEXT("Keep the Windfall dead ahead at ten kilometers"), FVector(3.0, 0.0, 0.0), 10.0, -0.25 }, FBack{ TEXT("Keep the Windfall dead astern"), FVector(-20.0, 0.0, 0.0), 0.0, -0.04 }, FBack{ TEXT("Keep the Windfall off the starboard quarter"), FVector(-9.0, 9.0, 0.0), 0.0, -0.04 } })
	{
		FHelmStage M(TEXT("SlonkHelmReverse"), 1.f); AProceduralStarship* S = M.Add(EStarshipClass::Freighter, TEXT("Windfall"), C.From); M.Hud->GetNavObjects(true); const FString Which = FString::Printf(TEXT("Going astern, \"%s\" from %s"), C.Said, *C.From.ToCompactString()); const double Clear = M.Us->PlaceClearCm(S) / 1.0e5;
		M.Us->Movement->SetThrottle(C.Throttle); TestTrue(*(Which + TEXT(": given")), Hear(*M.Us, C.Said)); const FStood Way = Watch(M, S, 40.f), St = Watch(M, S, 10.f); AddInfo(FString::Printf(TEXT("%s: %.2f km at the nearest (%.2f is clear), then %.2f to %.2f"), *Which, FMath::Min(Way.Nearest, St.Nearest), Clear, St.Nearest, St.Farthest));
		TestTrue(*(Which + TEXT(": not into her")), FMath::Min(Way.Nearest, St.Nearest) > FMath::Min(Clear * 0.9, C.From.Size() * 0.9)); if (C.Km > 0.0) { TestTrue(*(Which + TEXT(": as far off as was asked")), St.Nearest > C.Km * 0.93 && St.Farthest < C.Km * 1.07); } else { TestTrue(*(Which + TEXT(": and near her, and no further")), St.Farthest < 2.0); }
	}
	// With way on us ahead: to have her astern we turn first, and do not go at her while we do; and to have her ahead we do not run on from her.
	for (const bool bAstern : { true, false })
	{
		FHelmStage M(TEXT("SlonkHelmTurnsFirst"), 1.f); AProceduralStarship* S = M.Add(EStarshipClass::Freighter, TEXT("Windfall"), FVector(bAstern ? 20.0 : -20.0, 0.0, 0.0)); M.Hud->GetNavObjects(true); M.Us->Movement->SetThrottle(0.05);
		TestTrue(TEXT("Given"), Hear(*M.Us, bAstern ? TEXT("Keep the Windfall dead astern") : TEXT("Keep the Windfall dead ahead"))); double Set = -1.0, Least = 1.0e9, Most = 0.0;
		for (int32 i = 0; i < 24 * 15; ++i) { M.Frame(); if (Set < 0.0 && M.Us->Movement->Throttle != 0.05) { Set = M.Km(S); } if (Set > 0.0 && FMath::Abs(FMath::Abs(Bears(*M.Us, S)) - (bAstern ? 180.0 : 0.0)) > 60.0) { Least = FMath::Min(Least, M.Km(S)); Most = FMath::Max(Most, M.Km(S)); } }
		AddInfo(FString::Printf(TEXT("Turning first, to have her %s: %.2f km when the helm has her, %.2f to %.2f till she has turned"), bAstern ? TEXT("astern") : TEXT("ahead"), Set, Least, Most)); TestTrue(bAstern ? TEXT("Not at her while she turns") : TEXT("Not on from her while she turns"), Set > 0.0 && Least > Set - 1.0 && Most < Set + 1.0);
	}
	// A world that her way round leads into, and that is not between us: she stops before it, and it is said.
	{
		FHelmStage M(TEXT("SlonkHelmRoundIntoIt"), 1.f); AProceduralStarship* S = M.Add(EStarshipClass::Freighter, TEXT("Windfall"), FVector(0.0, 5.0, 0.0)); APlanetBody* World = M.World->SpawnActor<APlanetBody>(FVector(0.0, 2.0e8 + 8.5e5, 0.0), FRotator::ZeroRotator); World->RadiusKm = 2000.f; M.Hud->GetNavObjects(true); M.Us->Movement->SetThrottle(0.05); double Least = 1.0e9;
		TestTrue(TEXT("Given"), Hear(*M.Us, TEXT("Circle the Windfall at five kilometers"))); for (int32 i = 0; i < 24 * 40; ++i) { M.Frame(); Least = FMath::Min(Least, FVector::Dist(World->GetActorLocation(), M.Us->GetActorLocation()) / 1.0e5 - 2000.0); }
		AddInfo(FString::Printf(TEXT("Round her and into a world: %.2f km over it at the least"), Least)); TestTrue(TEXT("Not into it"), Least > 0.2 && Least < 6.0 && Told(*M.Us, TEXT("no going round")) && M.Us->GetPlace().Kind == EPlace::None && M.Us->Movement->Throttle == 0.0);
	}
	// She runs, and we are to run with her; and then she stops, a good way off yet. The distance that was named is come to all the same.
	{
		FHelmStage M(TEXT("SlonkHelmRunsAndStops"), 1.f); AProceduralStarship* S = M.Add(EStarshipClass::Freighter, TEXT("Windfall"), FVector(100.0, 0.0, 0.0)); S->SetVelocityOf(FVector(0.0, 2.0e6, 0.0)); M.Hud->GetNavObjects(true); TestTrue(TEXT("Given"), Hear(*M.Us, TEXT("Keep the Windfall to starboard at five kilometers")) && M.Us->GetPlace().bGoes && !Told(*M.Us, TEXT("getting under way")));
		M.Seconds = 0.f; while (!M.Us->GetPlace().bThere && M.Seconds < 90.f) { if (M.Km(S) < 60.0) { S->SetVelocityOf(FVector::ZeroVector); } M.Frame(); } const float T = M.Seconds; Watch(M, S, 6.f); const FStood St = Watch(M, S, 15.f);
		AddInfo(FString::Printf(TEXT("She runs, and stops: there in %.1f s; then %.2f to %.2f km off"), T, St.Nearest, St.Farthest)); TestTrue(TEXT("She ran, and stopped: there"), T < 90.f && St.Nearest > 4.5 && St.Farthest < 5.6);
	}
	// She is under way, and slow for how far off she is; and may stop before we are there. We come to the distance that was named.
	for (const bool bStops : { false, true })
	{
		FHelmStage M(TEXT("SlonkHelmSlow"), 1.f); AProceduralStarship* S = M.Add(EStarshipClass::Freighter, TEXT("Windfall"), FVector(500.0, 0.0, 0.0)); S->SetVelocityOf(FVector(0.0, 2.0e6, 0.0)); M.Hud->GetNavObjects(true); TestTrue(TEXT("Given"), Hear(*M.Us, TEXT("Keep the Windfall to starboard at five kilometers")) && Told(*M.Us, TEXT("getting under way")));
		M.Seconds = 0.f; while (!M.Us->GetPlace().bThere && M.Seconds < 90.f) { if (bStops && M.Km(S) < 40.0) { S->SetVelocityOf(FVector::ZeroVector); } M.Frame(); } const float T = M.Seconds; Watch(M, S, 6.f); const FStood St = Watch(M, S, 15.f);
		AddInfo(FString::Printf(TEXT("Slow for how far off she is%s: there in %.1f s; then %.2f to %.2f km off, bearing %.1f to %.1f"), bStops ? TEXT(", and she stops") : TEXT(""), T, St.Nearest, St.Farthest, St.Low, St.High)); TestTrue(bStops ? TEXT("She stops: there") : TEXT("There"), T < 90.f && St.Nearest > 4.5 && St.Farthest < 5.6 && St.Low > 75.0 && St.High < 105.0);
	}
	// The captain's hand on the throttle has it: all stop is not undone by the helm.
	{
		FHelmStage M(TEXT("SlonkHelmHand"), 1.f); AProceduralStarship* S = M.Add(EStarshipClass::Freighter, TEXT("Windfall"), FVector(0.0, 50.0, 0.0)); M.Hud->GetNavObjects(true); Hear(*M.Us, TEXT("Keep the Windfall to starboard at five kilometers")); for (int32 i = 0; i < 24; ++i) { M.Frame(); }
		TestTrue(TEXT("Under way"), M.Us->Movement->Throttle > 0.0); M.Us->Movement->SetThrottle(0.0); for (int32 i = 0; i < 72; ++i) { M.Frame(); } TestTrue(TEXT("Stopped by hand she lies still"), M.Us->Movement->Throttle == 0.0 && M.Us->GetPlace().Kind == EPlace::Side); TestTrue(TEXT("Nose on her, while she is kept to starboard"), Why(*M.Us, FOrder(TEXT("helm.nose"), S)).IsEmpty());
	}
	// By a world it is over its ground that the distance is, and it is come to.
	{
		FHelmStage M(TEXT("SlonkHelmWorldFlown"), 1.f); APlanetBody* World = M.World->SpawnActor<APlanetBody>(FVector(5.8e8, 0.0, 0.0), FRotator::ZeroRotator); World->RadiusKm = 3000.f; M.Hud->GetNavObjects(true); auto Up = [&] { return FVector::Dist(World->GetActorLocation(), M.Us->GetActorLocation()) / 1.0e5 - 3000.0; };
		TestTrue(TEXT("Given"), Give(*M.Us, FOrder(TEXT("helm.keep"), World, 90.0, 2000000.0)) && Told(*M.Us, TEXT("getting under way"))); M.Seconds = 0.f; while (!M.Us->GetPlace().bThere && M.Seconds < 120.f) { M.Frame(); } const float T = M.Seconds; double Low = 1.0e9, High = 0.0; for (int32 i = 0; i < 24 * 20; ++i) { M.Frame(); Low = FMath::Min(Low, Up()); High = FMath::Max(High, Up()); }
		AddInfo(FString::Printf(TEXT("By a world: there in %.1f s; then %.0f to %.0f km up, bearing %.1f"), T, Low, High, Bears(*M.Us, World))); TestTrue(TEXT("There, and as far off as was asked"), T < 120.f && Low > 1800.0 && High < 2200.0 && FMath::Abs(Bears(*M.Us, World) - 90.0) < 12.0);
	}
	// Low over it, with our nose at it: near the ground she goes no faster than she can there, and is round before she is down.
	{
		FHelmStage M(TEXT("SlonkHelmWorldLow"), 1.f); APlanetBody* World = M.World->SpawnActor<APlanetBody>(FVector(3.15e8, 0.0, 0.0), FRotator::ZeroRotator); World->RadiusKm = 3000.f; M.Hud->GetNavObjects(true); auto Up = [&] { return FVector::Dist(World->GetActorLocation(), M.Us->GetActorLocation()) / 1.0e5 - 3000.0; };
		TestTrue(TEXT("Given"), Give(*M.Us, FOrder(TEXT("helm.keep"), World, 90.0, 2000000.0))); M.Seconds = 0.f; double Low = 1.0e9; while (!M.Us->GetPlace().bThere && M.Seconds < 120.f) { M.Frame(); Low = FMath::Min(Low, Up()); }
		AddInfo(FString::Printf(TEXT("Low by a world, nose at it: %.0f km up at the lowest, there in %.1f s"), Low, M.Seconds)); TestTrue(TEXT("Low by a world: not down to it, and there"), Low > 50.0 && M.Seconds < 120.f);
	}
	// At rest, and near enough to where she is to be: that is there.
	for (const double Km : { 2.7, 3.3 })
	{
		FHelmStage M(TEXT("SlonkHelmNearEnough"), 1.f); AProceduralStarship* S = M.Add(EStarshipClass::Freighter, TEXT("Windfall"), FVector(0.0, Km, 0.0)); M.Hud->GetNavObjects(true); TestTrue(TEXT("Given"), Hear(*M.Us, TEXT("Keep the Windfall to starboard at three kilometers"))); const float T = Settle(M, S, 60.f);
		AddInfo(FString::Printf(TEXT("At rest %.1f km off, and three asked: there in %.1f s, %.2f km off"), Km, T, M.Km(S))); TestTrue(TEXT("Near enough at rest is there"), T < 60.f && FMath::Abs(M.Km(S) - 3.0) < 0.4);
	}
	// That we go round her no faster than we can is said to a captain who asked for more, and not to one who asked for nothing.
	for (const bool bAsks : { false, true })
	{
		FHelmStage M(TEXT("SlonkHelmMost"), 1.f); AProceduralStarship* S = M.Add(EStarshipClass::Freighter, TEXT("Windfall"), FVector(3.0, 0.0, 0.0)); M.Hud->GetNavObjects(true);
		TestTrue(TEXT("Given"), Hear(*M.Us, bAsks ? TEXT("Keep the Windfall to port at six kilometers, ahead half") : TEXT("Keep the Windfall to port at six kilometers"))); Settle(M, S, 60.f);
		TestTrue(TEXT("Round her"), M.Us->GetPlace().bThere && M.Us->Movement->Velocity.Size() > 1.0e4); TestEqual(bAsks ? TEXT("More was asked for") : TEXT("Nothing was asked for"), M.Us->GetPlace().bMost, bAsks);
	}
	// A speed in the same breath does not end it, when she is under way either.
	{
		FHelmStage M(TEXT("SlonkHelmOneBreath"), 1.f); AProceduralStarship* S = M.Add(EStarshipClass::Freighter, TEXT("Windfall"), FVector(5.0, 20.0, 0.0)); S->SetVelocityOf(FVector(2.0e6, 0.0, 0.0)); M.Hud->GetNavObjects(true);
		TestTrue(TEXT("Given"), Hear(*M.Us, TEXT("Keep the Windfall to starboard, ahead half"))); for (int32 i = 0; i < 24 * 3; ++i) { M.Frame(); } TestTrue(TEXT("A place and a speed in one breath: both"), M.Us->GetPlace().Kind == EPlace::Side && M.Us->GetPlace().bRuns && !Told(*M.Us, TEXT("not keeping our place")));
	}
	// At a fast clock she is under way sooner than she seems; and what is slow to us is still a way round.
	{
		FHelmStage M(TEXT("SlonkHelmFastSaid"), 60.f); AProceduralStarship* S = M.Add(EStarshipClass::Freighter, TEXT("Windfall"), FVector(300.0, 0.0, 0.0)); for (int32 i = 0; i < 24 * 10; ++i) { M.Frame(); } TestTrue(*FString::Printf(TEXT("The clock is fast (x%.0f, %s)"), M.Clock->GetScale(), *M.Clock->HoldReason()), M.Clock->GetScale() > 50.f); S->SetVelocityOf(FVector(0.0, 2.0e5, 0.0)); M.Hud->GetNavObjects(true);
		TestTrue(TEXT("One that is run with is said to be"), Hear(*M.Us, TEXT("Keep the Windfall to starboard at five kilometers")) && M.Us->GetPlace().bGoes && !Told(*M.Us, TEXT("getting under way"))); M.Frame(); M.Frame(); TestTrue(TEXT("and is"), M.Us->GetPlace().bRuns);
	}
	{
		FHelmStage M(TEXT("SlonkHelmFastRound"), 600.f); AProceduralStarship* S = M.Add(EStarshipClass::Freighter, TEXT("Windfall"), FVector(20.0, 0.0, 0.0)); M.Hud->GetNavObjects(true); TestTrue(TEXT("Given"), Hear(*M.Us, TEXT("Keep the Windfall to starboard at three kilometers"))); const float T = Settle(M, S, 90.f);
		AddInfo(FString::Printf(TEXT("At x%.0f (%s), x%.0f at the most: there in %.1f s, %.2f km off"), M.Clock->GetScale(), *M.Clock->HoldReason(), M.Fastest, T, M.Km(S))); TestTrue(TEXT("At a fast clock she comes to it as well"), T < 90.f && FMath::Abs(M.Km(S) - 3.0) < 0.4);
	}
	// Under way at a fast clock she is come to and kept by, and it does not swing to and fro: our nose is as slow as it is by the captain's watch, whatever the ship's clock does.
	struct FFast { const TCHAR* Said; double KmS, Km, Off; float Asked, Clock; };
	for (const FFast& C : { FFast{ TEXT("Match course and speed with the Windfall"), 5.0, 124.0, 124.0, 60.f, 30.f }, FFast{ TEXT("Match course and speed with the Windfall"), 5.0, 37.0, 37.0, 60.f, 10.f }, FFast{ TEXT("Keep the Windfall to starboard at three hundred kilometers"), 20.0, 200.0, 300.0, 60.f, 20.f }, FFast{ TEXT("Match course and speed with the Windfall"), 5.0, 1500.0, 1500.0, 600.f, 300.f },
		FFast{ TEXT("Follow the Windfall at three hundred kilometers"), 20.0, 200.0, 300.0, 60.f, 20.f }, FFast{ TEXT("Keep the Windfall to starboard at ten kilometers"), 0.06, 12.0, 10.0, 60.f, 50.f }, FFast{ TEXT("Match course and speed with the Windfall"), 0.06, 12.0, 12.0, 60.f, 50.f } })
	{
		FHelmStage M(TEXT("SlonkHelmFastBy"), C.Asked); AProceduralStarship* S = M.Add(EStarshipClass::Freighter, TEXT("Windfall"), FVector(C.Km, 0.0, 0.0)); S->SetVelocityOf(FVector(0.0, C.KmS * 1.0e5, 0.0)); M.Hud->GetNavObjects(true);
		const FString Which = FString::Printf(TEXT("\"%s\", %g km/s, x%g"), C.Said, C.KmS, C.Asked); if (!TestTrue(*(Which + TEXT(": given")), Hear(*M.Us, C.Said))) { continue; }
		const float T = Settle(M, S, 60.f); Watch(M, S, 10.f); M.Fastest = 0.f; const FStood St = Watch(M, S, 30.f); AddInfo(FString::Printf(TEXT("%s: there in %.1f s, then %.1f to %.1f km off, x%.0f (%s)"), *Which, T, St.Nearest, St.Farthest, M.Fastest, *M.Clock->HoldReason()));
		TestTrue(*(Which + TEXT(": there")), T < 60.f); TestTrue(*(Which + TEXT(": and kept by")), St.Nearest > 0.93 * C.Off && St.Farthest < 1.07 * C.Off); TestTrue(*(Which + TEXT(": at a fast clock")), M.Fastest > C.Clock);
	}
	// At rest, and as far off as was asked: our bow only comes round till she bears as she was to bear.
	for (const double Km : { 2.7, 3.0, 3.3 }) { for (const bool bBow : { true, false })
	{
		FHelmStage M(TEXT("SlonkHelmRestBears"), 1.f); AProceduralStarship* S = M.Add(EStarshipClass::Freighter, TEXT("Windfall"), FVector(Km, 0.0, 0.0)); M.Hud->GetNavObjects(true); TestTrue(TEXT("Given"), Hear(*M.Us, bBow ? TEXT("Keep the Windfall off the starboard bow at three kilometers") : TEXT("Keep the Windfall to starboard at three kilometers")));
		Settle(M, S, 60.f); Watch(M, S, 5.f); const double B = Bears(*M.Us, S), Want = bBow ? 45.0 : 90.0; AddInfo(FString::Printf(TEXT("At rest %.1f km off: she bears %.1f, and was to bear %.0f"), Km, B, Want)); TestTrue(*FString::Printf(TEXT("At rest she bears as was asked (%.1f, and not %.0f)"), B, Want), FMath::Abs(B - Want) < 6.0);
	} }
	// We lie still, and she drifts away: she is stayed with, though nobody said how far off.
	for (const double Ms : { 90.0, 150.0, 5000.0 })
	{
		const double Km = Ms > 1000.0 ? 100.0 : 3.0; FHelmStage M(TEXT("SlonkHelmDriftsOff"), 1.f); AProceduralStarship* S = M.Add(EStarshipClass::Freighter, TEXT("Windfall"), FVector(Km, 0.0, 0.0)); S->SetVelocityOf(FVector(Ms * 100.0, 0.0, 0.0)); M.Hud->GetNavObjects(true); TestTrue(TEXT("Given"), Hear(*M.Us, TEXT("Keep the Windfall to starboard"))); Watch(M, S, 60.f); const FStood St = Watch(M, S, 40.f);
		AddInfo(FString::Printf(TEXT("At rest %.0f km off, and she goes away at %.0f m/s: after a minute %.2f to %.2f km off"), Km, Ms, St.Nearest, St.Farthest)); TestTrue(*FString::Printf(TEXT("One that drifts off is stayed with (%.0f m/s, %.2f km)"), Ms, St.Farthest), St.Farthest < 1.35 * Km);
	}
	// But when it is the captain who has moved us, by hand, it is there that we stay.
	for (const bool bLifts : { false, true })
	{
		FHelmStage M(TEXT("SlonkHelmMovedByHand"), 1.f); AProceduralStarship* S = M.Add(EStarshipClass::Freighter, TEXT("Windfall"), FVector(0.0, 3.0, 0.0)); M.Hud->GetNavObjects(true); TestTrue(TEXT("Given"), Hear(*M.Us, TEXT("Keep the Windfall to starboard"))); Watch(M, S, 3.f);
		for (int32 i = 0; i < 24 * 4; ++i) { M.Us->HandOnHelm(FVector::ZeroVector, bLifts ? 1.f : 0.f, !bLifts); if (bLifts) { M.Us->Movement->SetVerticalInput(0.0008f); } else { M.Us->Movement->SetThrusterInput(FVector(0.0, -1.0, 0.0)); } M.Frame(); } M.Us->Movement->SetVerticalInput(0.f); M.Us->Movement->SetThrusterInput(FVector::ZeroVector);
		const double Km = M.Km(S); const FStood St = Watch(M, S, 20.f); AddInfo(FString::Printf(TEXT("Moved by hand with the %s to %.2f km: then %.2f to %.2f km off"), bLifts ? TEXT("lifters") : TEXT("thrusters"), Km, St.Nearest, St.Farthest));
		TestTrue(*FString::Printf(TEXT("Moved by hand she stays there (%.2f km, %.2f to %.2f)"), Km, St.Nearest, St.Farthest), Km > 3.3 && St.Nearest > Km - 0.05 && St.Farthest < Km + 0.4 && M.Us->GetPlace().Kind == EPlace::Side && FMath::IsNearlyZero(M.Us->GetPlace().Asked, 0.01));
	}
	// By a world it is over its ground that the distance is.
	{
		FHelmStage M(TEXT("SlonkHelmWorld"), 1.f); APlanetBody* World = M.World->SpawnActor<APlanetBody>(FVector(9.0e8, 0.0, 0.0), FRotator::ZeroRotator); World->RadiusKm = 3000.f; M.Hud->GetNavObjects(true); const double Radius = World->GetRadiusCm();
		TestTrue(TEXT("Given"), Give(*M.Us, FOrder(TEXT("helm.keep"), World, 90.0, 2000000.0))); TestTrue(TEXT("and said"), Told(*M.Us, TEXT("2,000 kilometres off"))); TestEqual(TEXT("From its middle"), M.Us->GetPlace().RangeCm, Radius + 2.0e8, 1.0e3); TestTrue(TEXT("Nearer or farther"), Why(*M.Us, FOrder(TEXT("helm.range"), World, 1500000.0)).IsEmpty());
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
		TestTrue(TEXT("There"), T < 60.f && Told(*M.Us, TEXT("Alongside, Captain"))); TestTrue(TEXT("On her port side"), By.Y < -0.4 && By.Y > -1.6 && FMath::Abs(By.X) < 0.5 && FMath::Abs(By.Z) < 0.5); TestTrue(TEXT("As she lies"), Apart(M.Us->GetActorForwardVector(), S->GetActorForwardVector()) < 5.0);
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
	With([&](FHelmStage& M, AProceduralStarship*) { M.Us->Movement->SetThrottle(0.0); M.Us->Movement->OnCollision.Broadcast(FHitResult()); M.Frame(); TestTrue(TEXT("Run into something: no hand of the captain's"), None(M) && M.Us->Movement->Throttle == 0.0 && Told(*M.Us, TEXT("not keeping our place by")) && !Told(*M.Us, TEXT("The throttle's yours"))); });
	With([&](FHelmStage& M, AProceduralStarship*) { M.Us->Movement->bLanded = true; M.Us->HelmForTest(1.f / 24.f); TestTrue(TEXT("Landed"), None(M)); });
	With([&](FHelmStage& M, AProceduralStarship* S)
	{
		auto Waits = [&] { for (const FTickPrerequisite& P : M.Us->PrimaryActorTick.GetPrerequisites()) { if (P.PrerequisiteTickFunction == &S->PrimaryActorTick) { return true; } } return false; };
		TestTrue(TEXT("We look where she is when she has moved"), Waits()); S->Conduct->Join(SlonkAid::EOrder::WithUs, 0); TestFalse(TEXT("and in company she moves after us"), Waits());
	});
	With([&](FHelmStage& M, AProceduralStarship* S) { S->Conduct->Join(SlonkAid::EOrder::WithUs, 0); M.Frame(); TestTrue(TEXT("She has come to fly with us"), None(M) && Told(*M.Us, TEXT("keeping her place by us now"))); });
	With([&](FHelmStage& M, AProceduralStarship* S)
	{
		const FOrder Full(TEXT("helm.impulse"), nullptr, 1.0); Give(*M.Us, Full); TestTrue(TEXT("The captain's speed, and it is said what ends with it"), M.Us->GetPlace().Kind == EPlace::None && Told(*M.Us, TEXT("how near we come is yours to say")));
	});
	With([&](FHelmStage& M, AProceduralStarship*) { Hear(*M.Us, TEXT("Ahead one half")); TestTrue(TEXT("Matched no more, and said"), None(M) && Told(*M.Us, TEXT("We're not keeping our place by her any more"))); }, TEXT("Match course and speed with the Windfall"));
	With([&](FHelmStage& M, AProceduralStarship*) { FString No = Why(*M.Us, FOrder(TEXT("helm.follow"), M.Ships[0])); TestTrue(*No, No.Contains(TEXT("We're on her"))); Hear(*M.Us, TEXT("Close to two kilometers")); M.Frame(); No = Why(*M.Us, FOrder(TEXT("helm.follow"), M.Ships[0])); TestTrue(*No, No.Contains(TEXT("on our way"))); });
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
	// A height that was ordered is the height for whatever is followed at it; and "hold this altitude" is of the one she has.
	Hear(Us, TEXT("Climb to three kilometers")); for (int32 i = 0; i < 12; ++i) { M.Frame(); } Hear(Us, TEXT("Follow the ground")); TestEqual(TEXT("Three kilometres still"), Us.GetHeightCm(), 3.0e5, 1.0); Hear(Us, TEXT("Hold this altitude")); TestTrue(*FString::Printf(TEXT("As high as she is (%.0f m)"), Us.GetHeightCm() / 100.0), Us.GetHeightCm() < 2.5e5 && FMath::IsNearlyEqual(Us.GetHeightCm(), Move.AltitudeAGLCm, 1.0));
	// "Hold at" is how high, low over the ground, whoever is near.
	{ FOrder O; M.Add(EStarshipClass::Freighter, TEXT("Windfall"), (Us.GetActorLocation() + FVector(0.0, 0.0, 5.0e6)) / 1.0e5); M.Hud->GetNavObjects(true); TestTrue(TEXT("Hold at 500 metres"), Read(Us, TEXT("Hold at five hundred meters"), O) && O.Is(TEXT("helm.height")) && O.A == 500.0); }
	// All stop, on the way down: as high as she is then.
	Hear(Us, TEXT("Climb to eight kilometers")); M.Seconds = 0.f; while (!Us.IsAtHeight() && M.Seconds < 90.f) { M.Frame(); } Hear(Us, TEXT("Down to three hundred meters")); for (int32 i = 0; i < 48; ++i) { M.Frame(); } const double Now = Move.AltitudeAGLCm; Hear(Us, TEXT("All stop")); for (int32 i = 0; i < 24 * 5; ++i) { M.Frame(); }
	TestTrue(*FString::Printf(TEXT("All stop is all stop (%.0f m, and she had %.0f)"), Move.AltitudeAGLCm / 100.0, Now / 100.0), Now > 1.0e5 && Now < 7.9e5 && Us.IsAtHeight() && FMath::Abs(Move.AltitudeAGLCm - Now) < Now * 0.1);
	// Nobody in the chair: no hand on the stick, though there was one a moment ago.
	{ const FVector Head = Us.GetActorForwardVector(); Us.HandOnHelm(FVector(0.0, 1.0, 0.0), 0.f, false); for (int32 i = 0; i < 48; ++i) { M.Frame(); } TestTrue(*FString::Printf(TEXT("She goes on as she went (%.1f degrees)"), Apart(Head, Us.GetActorForwardVector())), Apart(Head, Us.GetActorForwardVector()) < 5.0); }
	// From high up she comes down to one, and follows none up there.
	{
		FHelmStage H(TEXT("SlonkHelmHigh"), 60.f); APlanetBody* W = H.World->SpawnActor<APlanetBody>(FVector::ZeroVector, FRotator::ZeroRotator); W->RadiusKm = 3000.f; H.Us->SetActorLocation(FVector(0.0, 0.0, 3.0e8 + 2.0e7)); for (int32 i = 0; i < 6; ++i) { H.Frame(); }
		TestTrue(TEXT("Too high to follow the ground"), Why(*H.Us, FOrder(TEXT("helm.height"))).Contains(TEXT("Give me a height"))); TestTrue(TEXT("Down"), Hear(*H.Us, TEXT("Take us down to eight hundred meters and follow the ground"))); H.Seconds = 0.f; while (!H.Us->IsAtHeight() && H.Seconds < 240.f) { H.Frame(); }
		AddInfo(FString::Printf(TEXT("200 km down to 800 m in %.0f s"), H.Seconds)); TestTrue(TEXT("There"), H.Us->IsAtHeight() && FMath::Abs(H.Us->Movement->AltitudeAGLCm - 8.0e4) < 4.0e3 && H.Seconds < 200.f);
		H.Us->SetActorLocation(FVector(0.0, 0.0, 3.0e8 + 9.0e7)); H.Us->LeaveHeight(); H.Frame(); H.Frame(); TestTrue(TEXT("From 900 km the course is laid otherwise"), Why(*H.Us, FOrder(TEXT("helm.height"), nullptr, 800.0)).Contains(TEXT("Bring us under")));
	}
	// The captain's hand on the lifters, on the way there, has the height.
	Hear(Us, TEXT("Climb to two kilometers")); M.Frame(); Us.HandOnHelm(FVector::ZeroVector, 1.f, false); TestFalse(TEXT("A hand on the lifters"), Us.KeepsHeight() || Us.IsDebugVertical());
	return true;
}

#undef SLONK_TEST_FLAGS
#endif
