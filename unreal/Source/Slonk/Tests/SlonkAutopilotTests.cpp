// Slonk - automation tests for the glide's plan (UStarshipMovementComponent::PlanGlidePath): over ground given place by place,
// the hull never under its floor nor in the ground, out of a canyon before its wall, over a narrow ridge by its clearance,
// down beside a cliff at its end, and over rolling ground, from where it starts to where it is told to end.
// And of the cruise's (PlanCruise): through every point with no corner, the slower the nearer something is, never through a world.
// Under "Slonk.Autopilot."; tools/run_tests.sh runs them headless.

#include "Misc/AutomationTest.h"
#include "SlonkMeeting.h"
#include "SlonkHelmStage.h"
#include "../BorgCube.h"
#include "../FleetCompany.h"
#include "../GameClock.h"
#include "../PlanetBody.h"
#include "../Sentry.h"
#include "../SpaceTarget.h"
#include "../SpaceVessel.h"
#include "../StarshipHUD.h"
#include "../StarshipMovementComponent.h"
#include "../StarshipPawn.h"
#include "Components/SphereComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"

#if WITH_DEV_AUTOMATION_TESTS

#ifndef SLONK_TEST_FLAGS
#define SLONK_TEST_FLAGS (EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
#endif

namespace SlonkAutopilotTestHelpers
{
	/** An Earth's radius, cm, and the starship's half extents. */
	constexpr double ApRadius = 6.371e8;
	const FVector ApHull(15250.0, 7100.0, 3600.0);
	constexpr double ApClearance = 3000.0;

	/** The margin the hull's underside keeps over the ground (UStarshipMovementComponent::KeelMarginCm with these). */
	const double ApMargin = FMath::Max(ApClearance - ApHull.Z, 100.0);

	/** The highest ground under the hull at a distance along a plan (cm), from its places (Keel: under the keel; Wide: across
	 *  the hull's width), on their straight pieces, from its tail to its nose; narrowing to the keel within a hull's length or
	 *  two of either end, where the hull turns to its start's or end's heading (as PlanGlidePath lays it). */
	double ApGroundAt(const TArray<double>& Keel, const TArray<double>& Wide, double Run, double X)
	{
		const int32 N = Wide.Num() - 1;
		const double Fp = FMath::SmoothStep(0.0, 2.0 * ApHull.X, FMath::Min(X, Run - X));
		auto At = [&](const TArray<double>& A, double Xs)
		{
			const double F = FMath::Clamp(Xs / Run, 0.0, 1.0) * N;
			const int32 I = FMath::Clamp((int32)F, 0, N - 1);
			return FMath::Lerp(A[I], A[I + 1], F - I);
		};
		double G = At(Keel, X);
		for (const double Dx : { -ApHull.X * Fp, 0.0, ApHull.X * Fp }) { G = FMath::Max(G, FMath::Lerp(At(Keel, X + Dx), At(Wide, X + Dx), Fp)); }
		return G;
	}

	/** Checks what every plan must: it starts where the ship is and ends where told, or as much higher as the hull needs to be
	 *  out of the ground there; its places' way never under their floor; and every point of its path (but where it starts, if
	 *  the ship starts lower) with the hull's underside its margin over the highest ground under the hull. */
	void ApCheckPlan(FAutomationTestBase& T, const TCHAR* Name, const TArray<double>& Keel, const TArray<double>& Wide, double Run, double R0, double R1, const UStarshipMovementComponent::FGlidePlan& P)
	{
		T.TestTrue(FString::Printf(TEXT("%s: a path"), Name), P.X.Num() >= Keel.Num() && P.Way.Num() == Keel.Num());
		if (P.X.Num() < 2) { return; }
		T.TestEqual(FString::Printf(TEXT("%s: starts where the ship is"), Name), P.R[0], R0, 1.0);
		const double R1e = FMath::Max(R1, ApGroundAt(Keel, Wide, Run, Run) + ApHull.Z + ApMargin);
		T.TestEqual(FString::Printf(TEXT("%s: ends where it is told, or where the hull clears the ground"), Name), P.R.Last(), R1e, 1.0);
		T.TestEqual(FString::Printf(TEXT("%s: ends at the end's distance"), Name), P.X.Last(), Run, 1.0);
		int32 Under = 0, Back = 0;
		for (int32 i = 0; i < P.Way.Num(); ++i) { Under += P.Way[i] < P.Floor[i] - 1.0 ? 1 : 0; }
		T.TestEqual(FString::Printf(TEXT("%s: the way never under its floor"), Name), Under, 0);
		double LeastOver = TNumericLimits<double>::Max();
		const bool bStartsUnder = R0 - ApGroundAt(Keel, Wide, Run, 0.0) < ApHull.Z + ApMargin;
		for (int32 k = bStartsUnder ? 1 : 0; k < P.X.Num(); ++k)
		{
			LeastOver = FMath::Min(LeastOver, P.R[k] - ApGroundAt(Keel, Wide, Run, P.X[k]));
			if (k > 0) { Back += P.X[k] < P.X[k - 1] - 1.0 || P.S[k] < P.S[k - 1] ? 1 : 0; }
			// (And along each straight piece of it, not only at its ends: ground rising steeply between two places can stand
			// over a piece's middle while both its ends clear it.)
			if (k > (bStartsUnder ? 1 : 0))
			{
				for (int32 f = 1; f < 8; ++f)
				{
					const double X = FMath::Lerp(P.X[k - 1], P.X[k], f / 8.0), Rr = FMath::Lerp(P.R[k - 1], P.R[k], f / 8.0);
					LeastOver = FMath::Min(LeastOver, Rr - ApGroundAt(Keel, Wide, Run, X));
				}
			}
		}
		const double Need = ApHull.Z + ApMargin;
		T.TestEqual(FString::Printf(TEXT("%s: the path runs on, never back"), Name), Back, 0);
		T.AddInfo(FString::Printf(TEXT("%s: at least %.0f m over the ground under it (%.0f m needed), %d points, %.2f km of path"), Name, LeastOver / 100.0, Need / 100.0, P.X.Num(), P.S.Last() / 1.0e5));
		T.TestTrue(FString::Printf(TEXT("%s: over the ground under it all the way (%.0f m, %.0f m needed)"), Name, LeastOver / 100.0, Need / 100.0), LeastOver >= Need - 1.0);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkAutopilotGlidePlanTest, "Slonk.Autopilot.GlidePlan", SLONK_TEST_FLAGS)
bool FSlonkAutopilotGlidePlanTest::RunTest(const FString& Parameters)
{
	using namespace SlonkAutopilotTestHelpers;
	using FPlan = UStarshipMovementComponent::FGlidePlan;
	const int32 N = 600;
	const double Run = 3.0e6;   // 30 km, a place every 50 m
	auto At = [&](int32 i) { return Run * i / N; };

	// Out of a canyon: the ship 200 m over its floor, a wall 1 km high 1.5 km off, tableland on to the far side's descent. The
	// hero's glide flew through such a wall: its ends eased toward the start's height over the first sixteenth whatever stood
	// there. Now it climbs before it reaches the wall.
	{
		TArray<double> Keel, Wide;
		for (int32 i = 0; i <= N; ++i)
		{
			const double X = At(i);
			const double H = X < 1.5e5 ? 0.0 : X < 1.7e5 ? 1.0e5 * (X - 1.5e5) / 2.0e4 : X < 2.5e6 ? 1.0e5 : 1.0e5 * FMath::Max(0.0, 1.0 - (X - 2.5e6) / 3.0e5);
			Keel.Add(ApRadius + H); Wide.Add(ApRadius + H);
		}
		const double R0 = ApRadius + 2.0e4, R1 = ApRadius + 2.0e4;
		FPlan P;
		UStarshipMovementComponent::PlanGlidePath(Keel, Wide, Run, R0, R1, ApHull, ApClearance, P);
		ApCheckPlan(*this, TEXT("out of a canyon"), Keel, Wide, Run, R0, R1, P);
		// (The keel clear of the wall's top by the glide's clearance when the nose reaches it, and climbing over the canyon's
		// floor well before: at the wall's foot, a hull's half length short of it, already over half the wall's height.)
		const int32 Top = FMath::RoundToInt32(N * (1.7e5 - ApHull.X) / Run), Foot = FMath::RoundToInt32(N * (1.5e5 - ApHull.X) / Run);
		TestTrue(TEXT("out of a canyon: over the wall's top when the nose reaches it"), P.Way.IsValidIndex(Top) && P.Way[Top] - ApHull.Z >= ApRadius + 1.0e5 + 9000.0 - 1.0);
		TestTrue(TEXT("out of a canyon: climbing before the wall"), P.Way.IsValidIndex(Foot) && P.Way[Foot] - ApHull.Z >= ApRadius + 0.5e5);
		// (Away from the ends, no steeper than a glide climbs.)
		double Steepest = 0.0;
		for (int32 i = N / 4; i < 3 * N / 4; ++i) { Steepest = FMath::Max(Steepest, FMath::Abs(P.Way[i + 1] - P.Way[i]) / (Run / N)); }
		TestTrue(FString::Printf(TEXT("out of a canyon: no steeper than 0.3 away from the ends (%.3f)"), Steepest), Steepest <= 0.31);
	}

	// A narrow ridge in the middle of a plain, one place wide and 300 m high: cleared by the clearance, and the hull's length
	// either side of it too (its nose and tail are over it before and after its middle is).
	{
		TArray<double> Keel, Wide;
		for (int32 i = 0; i <= N; ++i) { const double H = i == N / 2 ? 3.0e4 : 0.0; Keel.Add(ApRadius + H); Wide.Add(ApRadius + H); }
		const double R0 = ApRadius + 2.0e4, R1 = ApRadius + 2.0e4;
		FPlan P;
		UStarshipMovementComponent::PlanGlidePath(Keel, Wide, Run, R0, R1, ApHull, ApClearance, P);
		ApCheckPlan(*this, TEXT("a narrow ridge"), Keel, Wide, Run, R0, R1, P);
		const int32 Ahead = FMath::FloorToInt32(ApHull.X / (Run / N));
		TestTrue(TEXT("a narrow ridge: the keel clears it by the glide's clearance"), P.Way[N / 2] - ApHull.Z >= ApRadius + 3.0e4 + 9000.0 - 1.0);
		TestTrue(TEXT("a narrow ridge: the nose clears it a hull's half length before"), P.Way[N / 2 - Ahead] - ApHull.Z >= ApRadius + 3.0e4 + 9000.0 - 1.0);
	}

	// Ending 60 m over the ground beside a cliff 300 m high that stands to the side of the last few hundred metres along the way
	// (in the width of the hull laid along it, not under its keel): there the hull is turning to the end's own heading, so the
	// plan takes the keel and comes down to where it is told, not first over the cliff's top and then straight down (StartGlide
	// raises the end where the hull in that heading would be in the ground, and the check as it flies holds the hull, as it
	// lies each tick, out of it).
	{
		TArray<double> Keel, Wide;
		for (int32 i = 0; i <= N; ++i) { Keel.Add(ApRadius); Wide.Add(ApRadius + (At(i) > Run - 4.0e4 ? 3.0e4 : 0.0)); }
		const double R0 = ApRadius + 2.0e4, R1 = ApRadius + 6000.0;
		FPlan P;
		UStarshipMovementComponent::PlanGlidePath(Keel, Wide, Run, R0, R1, ApHull, ApClearance, P);
		ApCheckPlan(*this, TEXT("beside a cliff"), Keel, Wide, Run, R0, R1, P);
		TestTrue(FString::Printf(TEXT("beside a cliff: its last place no more than 150 m over where it ends (%.0f m)"), (P.Way[N] - R1) / 100.0), P.Way[N] - R1 <= 1.5e4);
	}

	// Rolling ground, hills to 600 m: the hull over its floor everywhere, from a low start to a high end.
	{
		FRandomStream Rng(77);
		TArray<double> Keel, Wide;
		const double Ph[3] = { Rng.FRandRange(0.0, 6.0), Rng.FRandRange(0.0, 6.0), Rng.FRandRange(0.0, 6.0) };
		for (int32 i = 0; i <= N; ++i)
		{
			const double X = At(i) / 1.0e5;
			const double H = FMath::Max(0.0, 2.0e4 * FMath::Sin(X * 0.7 + Ph[0]) + 2.5e4 * FMath::Sin(X * 0.23 + Ph[1]) + 1.5e4 * FMath::Sin(X * 2.1 + Ph[2]) + 2.0e4);
			Keel.Add(ApRadius + H); Wide.Add(ApRadius + H + 3000.0 * (1.0 + FMath::Sin(X * 5.0)));
		}
		const double R0 = Keel[0] + 1.0e4, R1 = Keel[N] + 3.0e4;
		FPlan P;
		UStarshipMovementComponent::PlanGlidePath(Keel, Wide, Run, R0, R1, ApHull, ApClearance, P);
		ApCheckPlan(*this, TEXT("rolling ground"), Keel, Wide, Run, R0, R1, P);
	}

	// The same over a glide as long as the hero's, 140 km, its places capped at 2,049 (68 m apart): the floor of the piece
	// before the end reaches the cliff beside it, but the end is the end's own: it still ends 60 m over the ground under it.
	{
		const int32 Nl = 2048;
		const double RunL = 1.4e7;
		TArray<double> Keel, Wide;
		for (int32 i = 0; i <= Nl; ++i) { Keel.Add(ApRadius); Wide.Add(ApRadius + (RunL * i / Nl > RunL - 4.0e4 ? 3.0e4 : 0.0)); }
		const double R0 = ApRadius + 2.0e4, R1 = ApRadius + 6000.0;
		FPlan P;
		UStarshipMovementComponent::PlanGlidePath(Keel, Wide, RunL, R0, R1, ApHull, ApClearance, P);
		ApCheckPlan(*this, TEXT("beside a cliff, 140 km"), Keel, Wide, RunL, R0, R1, P);
		TestEqual(TEXT("beside a cliff, 140 km: ends where it is told"), P.EndR, R1, 1.0);
	}

	// A wall 1 km high rising over the first 50 m, from a start 200 m over the ground at its foot: the first straight piece of the
	// way, between the start and the first place past the wall's foot, ran through the wall while both its ends cleared it.
	// Now the start's own floor covers the piece out to that place, and the ship climbs before it moves off.
	{
		TArray<double> Keel, Wide;
		for (int32 i = 0; i <= N; ++i) { const double X = At(i); const double H = X <= 0.0 ? 0.0 : X < 5000.0 ? 1.0e5 * X / 5000.0 : 1.0e5; Keel.Add(ApRadius + H); Wide.Add(ApRadius + H); }
		const double R0 = ApRadius + 2.0e4, R1 = ApRadius + 1.2e5;
		FPlan P;
		UStarshipMovementComponent::PlanGlidePath(Keel, Wide, Run, R0, R1, ApHull, ApClearance, P);
		ApCheckPlan(*this, TEXT("a wall at the start"), Keel, Wide, Run, R0, R1, P);
		TestTrue(TEXT("a wall at the start: up first"), P.X.Num() > 2 && P.X[1] < 1.0 && P.R[1] >= ApRadius + 1.0e5 + ApHull.Z);
	}

	// Starting under the least clearance (a ship 10 m over the ground): straight up to it before it moves off.
	{
		TArray<double> Keel, Wide;
		for (int32 i = 0; i <= N; ++i) { Keel.Add(ApRadius); Wide.Add(ApRadius); }
		const double R0 = ApRadius + 1000.0, R1 = ApRadius + 2.0e4;
		FPlan P;
		UStarshipMovementComponent::PlanGlidePath(Keel, Wide, Run, R0, R1, ApHull, ApClearance, P);
		TestTrue(TEXT("low start: up first"), P.X.Num() > 2 && P.X[1] < 1.0 && P.R[1] > R0);
		TestEqual(TEXT("low start: starts where the ship is"), P.R[0], R0, 1.0);
	}
	return true;
}

// Out of warp and in to the standoff on impulse: from anywhere the drive may let go, by itself or by the autopilot's hand, at up to
// the speed of light, at 24 frames a second and at 60, and whether the ship moves by the drive's speed of the frame or of the one
// before (the two run in no set order), in open space or held by the governor to a third of the way to a world's surface a second,
// it never goes past it, never needs more than its engines to stop, and does not set off again. (The drive's way down and the
// governor's hold written out again here, as UWarpDriveComponent and the movement have them.)
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkAutopilotOutOfWarpTest, "Slonk.Autopilot.OutOfWarp", SLONK_TEST_FLAGS)
bool FSlonkAutopilotOutOfWarpTest::RunTest(const FString& Parameters)
{
	using FMove = UStarshipMovementComponent;
	const double C = 2.998e10, Accel = 9.4e8, Full = 7.4948e9, Drop = 1.2, Ease = 0.5;
	double Least = TNumericLimits<double>::Max(), Again = 0.0, Slowest = 1.0, Longest = 0.0;
	int32 Flown = 0;
	for (const double Rate : { 24.0, 60.0 })
	{
		const double Dt = 1.0 / Rate;
		for (const int32 Late : { 0, 1 })
		{
			for (const double From : { 0.2, 0.35, 0.45, 0.6, 0.7, 0.85 })
			{
				// (How far under the standoff the surface is, light-seconds; the last as good as no world at all.)
				for (const double Under : { 0.02, 0.1, 0.3, 0.6, 1.0, 1.0e6 })
				{
					for (const double Entry : { 0.25, 0.5, 1.0 })
					{
						double Left = From * C;
						const auto Hold = [=](double L) { return (L + Under * C) / 3.0; };
						const double Out = FMove::SpeedOutOfWarp(Left, Entry * C, Hold(Left), Drop, Dt, Accel, Full, Ease);
						const int32 Frames = FMath::RoundToInt32(Drop * Rate);
						// (Let go of too late to stop on the drop alone, whatever the throttle: it is asked to do no better than shut it.)
						double Shut = Left;
						for (int32 i = 1 - Late; i <= Frames; ++i)
						{
							const double Down = 1.0 - FMath::Pow(1.0 - (double)i / Frames, 3.0);
							Shut -= Dt * FMath::Min(FMath::Lerp(Entry * C, 0.0, Down), Hold(Shut));
							Left -= Dt * FMath::Min(FMath::Lerp(Entry * C, Out, Down), Hold(Left));
						}
						if (Shut <= 0.0) { TestTrue(TEXT("shut where it is too late"), Out < 0.02 * Full); continue; }
						++Flown;
						Least = FMath::Min(Least, Left);
						// (Under way as it comes out, where the autopilot lets go by its own hand: not at a crawl.)
						if (From >= 0.45) { Slowest = FMath::Min(Slowest, Out / FMath::Max(FMove::ApproachSpeed(Left, Accel, Full, Ease), 1.0)); }
						double V = FMath::Min(Out, Hold(Left)), T = 0.0;
						for (; Left > 1.0e5 && T < 120.0; T += Dt)
						{
							V = FMath::Min(V + FMath::Clamp(FMove::ApproachSpeed(Left, Accel, Full, Ease) - V, -Accel * Dt, Accel * Dt), Hold(Left));
							Again = FMath::Max(Again, (V - Out) / Full);
							Left -= V * Dt;
							Least = FMath::Min(Least, Left);
						}
						Longest = FMath::Max(Longest, T);
					}
				}
			}
		}
	}
	TestTrue(TEXT("most of them flown"), Flown > 300);
	AddInfo(FString::Printf(TEXT("Out of warp: at %.2f of the approach's speed at the least, faster again by %.3f of full impulse at the most, %.1f km short at the least, %.1f s at the most"), Slowest, Again, Least / 1.0e5, Longest));
	TestTrue(TEXT("never past the standoff"), Least >= 0.0);
	TestTrue(TEXT("under way as the drive lets go"), Slowest > 0.8);
	TestTrue(TEXT("never setting off again"), Again < 0.1);
	TestTrue(TEXT("and there within half a minute"), Longest < 30.0);
	TestEqual(TEXT("with nothing left, at rest"), FMove::SpeedOutOfWarp(0.0, C, C, Drop, 0.0, Accel, Full, Ease), 0.0, 1.0e4);
	return true;
}

// On impulse to something near by, whichever way it lies: at the bridge's clock and at sixty times it, at 24 frames a second and at 90,
// she comes round to it and arrives. (The steering and the throttle written out again here, as the autopilot and the movement have them:
// she turns in real seconds, and goes in the world's.)
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkAutopilotNearByTest, "Slonk.Autopilot.NearBy", SLONK_TEST_FLAGS)
bool FSlonkAutopilotNearByTest::RunTest(const FString& Parameters)
{
	using FMove = UStarshipMovementComponent;
	const double Accel = 9.4e8, Full = 7.4948e9, Ease = 0.5, Turn = 30.0, Response = GetDefault<UStarshipMovementComponent>()->AngularResponse;
	struct FFlown { bool bThere = false; double Seconds = 0.0, Farthest = 0.0; };
	auto Fly = [&](double Km, double OffDeg, double Clock, double Rate, bool bTurning)
	{
		const double Dt = 1.0 / Rate, Stand = 1.0e6, D0 = Km * 1.0e5; FVector2D At(0.0, 0.0); const FVector2D To(D0, 0.0);
		double Nose = OffDeg, Spin = 0.0, V = 0.0, Was = -OffDeg, Runs = Clock; FFlown F;
		for (; F.Seconds < 300.0; F.Seconds += Dt)
		{
			const FVector2D Rel = To - At; const double Dist = Rel.Size(); F.Farthest = FMath::Max(F.Farthest, Dist / D0);
			if (Dist - Stand <= 1.0e5) { F.bThere = true; break; }
			const double Err = FMath::UnwindDegrees(FMath::RadiansToDegrees(FMath::Atan2(Rel.Y, Rel.X)) - Nose);
			const double Steer = FMath::Clamp(Err * 0.1 + (Err - Was) / Dt * 0.02, -1.0, 1.0); Was = Err;
			// (The clock is what was allowed it in the frame before.)
			const double Sim = Dt * Runs, May = FMove::ApproachSpeed(Dist - Stand, Accel, Full, Ease), Want = bTurning ? FMove::ImpulseLegSpeed(Dist - Stand, Dist, Err, Turn / Runs, Sim, Accel, Full, Ease) : May;
			if (bTurning) { Runs = FMath::Min(Clock, FMove::ClockToGo((Dist - Stand) / May)); }
			Spin = FMath::Lerp(Spin, Steer * Turn, 1.0 - FMath::Exp(-Response * Dt)); Nose += Spin * Dt;
			V += FMath::Clamp(Want - V, -Accel * Sim, Accel * Sim);
			const double A = FMath::DegreesToRadians(Nose); At += FVector2D(FMath::Cos(A), FMath::Sin(A)) * V * Sim;
		}
		return F;
	};
	int32 Lost = 0, Flown = 0; double Longest = 0.0, Farthest = 0.0; FString Worst;
	for (const double Clock : { 1.0, 8.0, 60.0 }) { for (const double Rate : { 24.0, 90.0 }) { for (const double Km : { 50.0, 1000.0, 9240.0, 1.0e5, 3.0e6, 1.0e8 }) { for (const double Off : { 0.0, 5.0, 28.0, 60.0, 90.0, 135.0, 180.0 })
	{
		const FFlown F = Fly(Km, Off, Clock, Rate, true); ++Flown; Farthest = FMath::Max(Farthest, F.Farthest);
		// (A hundred million kilometres at the bridge's clock is an hour: she is on her way there.)
		if (!F.bThere && Km < 1.0e8) { ++Lost; AddError(FString::Printf(TEXT("%.0f km off, %.0f degrees off the bow, clock x%.0f, %.0f frames a second: not there in five minutes"), Km, Off, Clock, Rate)); }
		if (F.bThere && Km < 1.0e8) { Longest = FMath::Max(Longest, F.Seconds); if (F.Farthest > Farthest - 1.0e-9) { Worst = FString::Printf(TEXT("%.0f km, %.0f degrees, x%.0f, %.0f a second"), Km, Off, Clock, Rate); } }
	} } } }
	AddInfo(FString::Printf(TEXT("%d flown, %d never there; the longest %.0f s, the farthest off %.1f times as far as at first (%s)"), Flown, Lost, Longest, Farthest, *Worst));
	TestTrue(TEXT("She does not go off to come back"), Farthest < 1.5); TestTrue(TEXT("and is there in good time"), Longest < 60.0);
	TestFalse(TEXT("Without a thought for the turn she would go round it for good"), Fly(9240.0, 28.0, 60.0, 24.0, false).bThere);
	// Far off, or on the bearing, it is no bound: such a leg is flown as it always was.
	TestTrue(TEXT("Far off"), FMove::TurningSpeed(1.5e13, 90.0, Turn) > Full && FMove::TurningSpeed(1.5e13, 25.0, Turn / 60.0) > Full); TestTrue(TEXT("On the bearing"), FMove::TurningSpeed(1.0e9, 0.0, Turn) > 1.0e30);
	return true;
}

// The same with the ship herself and not a copy of what she does: her autopilot, her movement, the clock and the mark on the display.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkAutopilotImpulseLegTest, "Slonk.Autopilot.ImpulseLeg", SLONK_TEST_FLAGS)
bool FSlonkAutopilotImpulseLegTest::RunTest(const FString& Parameters)
{
	using namespace SlonkTest;
	// A ship lying 9,000 km off, wherever she lies.
	for (const FVector& Way : { FVector(1.0, 0.0, 0.0), FVector(0.8, -0.4, 0.4), FVector(0.0, 1.0, 0.0), FVector(-1.0, 0.1, 0.0) })
	{
		FHelmStage M(TEXT("SlonkHelmNear")); AProceduralStarship* S = M.Add(EStarshipClass::Freighter, TEXT("Windfall"), Way.GetSafeNormal() * 9240.0);
		TestTrue(TEXT("Somebody has the helm"), M.Us->IsPlayerControlled());
		const float T = M.Leg(S, 10.0); AddInfo(FString::Printf(TEXT("9,240 km off, %s: %.0f s, to %.1f km"), *Way.ToCompactString(), T, M.Km(S)));
		TestTrue(TEXT("There in good time"), T > 0.f && T < 30.f); TestEqual(TEXT("where she was told to be"), M.Km(S), 10.0, 1.5);
	}
	// One that is under way, going from us: come up with all the same.
	for (const double KmS : { 25.0, 200.0 })
	{
		FHelmStage M(TEXT("SlonkHelmAfter")); AProceduralStarship* S = M.Add(EStarshipClass::Freighter, TEXT("Windfall"), FVector(5000.0, 0.0, 0.0)); S->SetVelocityOf(FVector(KmS * 1.0e5, 0.0, 0.0));
		const float T = M.Leg(S, 10.0); AddInfo(FString::Printf(TEXT("Going from us at %.0f km/s: %.0f s, to %.1f km"), KmS, T, M.Km(S)));
		TestTrue(TEXT("Come up with"), T > 0.f && T < 60.f); TestTrue(TEXT("and not from far off"), M.Km(S) < 12.0 + KmS * 0.1);
	}
	// On the far side of a world as great as Jupiter: out and round it at the clock that was asked for, and not for minutes at the bridge's.
	{
		FHelmStage M(TEXT("SlonkHelmRound")); APlanetBody* World = M.World->SpawnActor<APlanetBody>(FVector::ZeroVector, FRotator::ZeroRotator); World->RadiusKm = 70000.f; const double R = World->GetRadiusCm();
		M.Us->SetActorLocation(FVector(-1.5 * R, 0.0, 0.0)); AProceduralStarship* S = M.Add(EStarshipClass::Freighter, TEXT("Windfall"), FVector(4.0 * R / 1.0e5, 0.0, 0.0));
		const float T = M.Leg(S, 10.0, 600.f); AddInfo(FString::Printf(TEXT("Round a world of 70,000 km: %.0f s"), T)); TestTrue(TEXT("Round it in good time"), T > 0.f && T < 120.f);
	}
	// By hand: what we are making for holds the clock, and who goes with us does not.
	{
		FHelmStage M(TEXT("SlonkHelmHand")); AProceduralStarship* S = M.Add(EStarshipClass::Freighter, TEXT("Windfall"), FVector(3000.0, 0.0, 0.0)); M.Hud->NavTarget = S; M.Us->Movement->SetThrottle(0.2);
		for (int32 i = 0; i < 60; ++i) { M.Frame(); } TestTrue(*FString::Printf(TEXT("Making for her: x%.0f at the least"), M.Least), M.Least < 10.f && M.Clock->HoldReason().Contains(TEXT("Windfall")));
	}
	// (A cube too, though she is no ship of anybody's yards.)
	{
		FHelmStage M(TEXT("SlonkHelmCube")); ABorgCube* Cube = M.World->SpawnActor<ABorgCube>(FVector(3.0e8, 0.0, 0.0), FRotator::ZeroRotator); M.Hud->NavTarget = Cube; M.Us->Movement->SetThrottle(0.2);
		for (int32 i = 0; i < 60; ++i) { M.Frame(); } TestTrue(*FString::Printf(TEXT("Making for a cube: x%.0f at the least"), M.Least), M.Least < 10.f);
	}
	{
		FHelmStage M(TEXT("SlonkHelmWith")); AProceduralStarship* S = M.Add(EStarshipClass::Excelsior, TEXT("USS Hood"), FVector(0.0, 4.0, 0.0)); M.Us->Company->Ask(*S);
		for (int32 i = 0; i < 600 && !S->Conduct->IsBeside(); ++i) { M.Us->Company->TickComponent(0.05f, LEVELTICK_All, nullptr); S->Tick(0.05f); }
		TestTrue(TEXT("She is with us"), S->Conduct->IsBeside());
		M.Hud->NavTarget = S; M.Us->Movement->SetThrottle(0.2); const FVector Off(1.7e5, 1.05e5, 0.0);
		for (int32 i = 0; i < 200; ++i) { S->SetVelocityOf(FVector::ZeroVector); S->SetActorLocation(M.Us->GetActorLocation() + Off); M.Frame(); if (i == 60) { M.Least = 1.0e9f; } }
		TestTrue(*FString::Printf(TEXT("With one of ours marked and beside us: x%.0f at the least"), M.Least), M.Least > 59.f);
	}
	// Nor does one that we are in formation with, whatever way she has on her.
	{
		FHelmStage M(TEXT("SlonkHelmForm")); AProceduralStarship* S = M.Add(EStarshipClass::Freighter, TEXT("Windfall"), FVector(5.0, 0.0, 0.0)); S->SetVelocityOf(FVector(2.5e6, 0.0, 0.0));
		M.Hud->NavTarget = S; M.Us->Movement->SetOrbitHold(S, 1.0e4, TEXT("Windfall")); for (int32 i = 0; i < 200; ++i) { M.Frame(); if (i == 60) { M.Least = 1.0e9f; } }
		TestTrue(*FString::Printf(TEXT("Astern of her: x%.0f at the least, %.1f km off"), M.Least, M.Km(S)), M.Least > 59.f && M.Km(S) < 200.0);
	}
	return true;
}

/** From where she lies by a rock, her nose on it, to somewhere on the other side: round it, and not through it. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkAutopilotRockTest, "Slonk.Autopilot.RoundARock", SLONK_TEST_FLAGS)
bool FSlonkAutopilotRockTest::RunTest(const FString&)
{
	using namespace SlonkTest;
	for (const double Km : { 1.5, 5.0, 9.0 })
	{
		for (const double Deg : { 0.0, 20.0, 45.0, 80.0 })
		{
			FHelmStage M(TEXT("SlonkHelmRock")); const double R = Km * 1.0e5; const FString What = FString::Printf(TEXT("A rock of %.1f km, %.0f degrees off"), Km, Deg);
			const FVector At(R + 6.2e5, 0.0, 0.0), Way(FMath::Cos(FMath::DegreesToRadians(Deg)), FMath::Sin(FMath::DegreesToRadians(Deg)), 0.0);
			ASpaceTarget* Rock = M.World->SpawnActorDeferred<ASpaceTarget>(ASpaceTarget::StaticClass(), FTransform(At), nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn); Rock->Radius = (float)R; Rock->MaxHealth = Rock->Health = 2.0e4f; Rock->FinishSpawning(FTransform(At));
			AProceduralStarship* Mark = M.Add(EStarshipClass::Freighter, TEXT("Windfall"), Way * 4.9e6); M.Hud->NavTarget = Mark; M.Us->SetAutopilot(2, 5.0, 0.5f);
			double Near = TNumericLimits<double>::Max(); while (M.Us->AutopilotState == 2 && M.Seconds < 200.f) { M.Frame(); Near = FMath::Min(Near, FVector::Dist(M.Us->GetActorLocation(), At)); }
			TestTrue(*FString::Printf(TEXT("%s: she is there (%.0f s)"), *What, M.Seconds), M.Us->AutopilotState == 0 && FVector::Dist(M.Us->GetActorLocation(), Mark->GetActorLocation()) < 7.0e5);
			TestTrue(*FString::Printf(TEXT("%s: clear of it (%.2f km)"), *What, (Near - R) / 1.0e5), Near > R + 8.0e4 && M.Us->HullIntegrity == 100.f);
		}
	}
	// From wherever she lies, her nose wherever it is, to somewhere close behind it or beside it, or a long way off and a little to one side.
	FHelmStage M(TEXT("SlonkHelmRocks")); FRandomStream Roll(7); int32 Bumps = 0, Lost = 0; double Least = TNumericLimits<double>::Max(); float Longest = 0.f; FString Worst;
	ASpaceTarget* Rock = M.World->SpawnActorDeferred<ASpaceTarget>(ASpaceTarget::StaticClass(), FTransform::Identity, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn); Rock->Radius = 1.0e5f; Rock->MaxHealth = Rock->Health = 2.0e4f; Rock->FinishSpawning(FTransform::Identity);
	AProceduralStarship* Mark = M.Add(EStarshipClass::Freighter, TEXT("Windfall"), FVector(0.0, 0.0, 1.0e6)); constexpr int32 Cases = 480;
	for (int32 i = 0; i < Cases; ++i)
	{
		static const double Sizes[] = { 1.5, 2.5, 5.0, 9.0 }, Offs[] = { 2.0, 6.2, 12.0, 25.0, 40.0, 60.0, 120.0, 250.0, 500.0 }; const double Km = Sizes[i % 4], R = Km * 1.0e5, From = Offs[i < 216 ? (i / 4) % 9 : 6 + (i / 4) % 3]; const bool bClose = i < 216 && i % 3 == 0, bNose = i >= 216 || i % 2 == 0;   // (The later ones all from far off, her nose on it, and the way just past it.)
		const FVector Out = Roll.GetUnitVector(), Here = Out * (R + From * 1.0e5), Side = FVector::CrossProduct(Out, Roll.GetUnitVector()).GetSafeNormal(); const double Deg = !bClose && From > 50.0 ? FMath::RadiansToDegrees(FMath::Asin(R / (R + From * 1.0e5))) + Roll.FRandRange(0.f, 6.f) : Roll.FRandRange(0.f, bClose ? 180.f : 40.f);
		const FVector Way = -Out * FMath::Cos(FMath::DegreesToRadians(Deg)) + Side * FMath::Sin(FMath::DegreesToRadians(Deg)), There = bClose ? Way * (R + Roll.FRandRange(1.0e5f, 1.0e6f)) : Here + Way * (i % 3 == 1 ? 1.0e8 : 3.0e8); const double Stop = bClose ? 0.6 : 5.0;
		Rock->Radius = (float)R; Rock->SetActorLocation(FVector::ZeroVector); Mark->SetActorLocation(There); M.Us->SetActorLocationAndRotation(Here, (bNose ? -Out : Roll.GetUnitVector()).ToOrientationQuat()); M.Us->Movement->Velocity = FVector::ZeroVector; M.Us->Movement->SetThrottle(0.0); M.Us->HullIntegrity = 100.f;
		M.Hud->NavTarget = Mark; M.Us->SetAutopilot(2, Stop, 0.5f); M.Seconds = 0.f; double Near = TNumericLimits<double>::Max(); while (M.Us->AutopilotState == 2 && M.Seconds < 150.f) { M.Frame(); Near = FMath::Min(Near, M.Us->GetActorLocation().Size() - R); }
		const bool bBump = Near < 2.0e4 || M.Us->HullIntegrity < 100.f, bLost = M.Us->AutopilotState != 0 || FVector::Dist(M.Us->GetActorLocation(), There) > (Stop + 1.1) * 1.0e5; Bumps += bBump; Lost += bLost; Least = FMath::Min(Least, Near); Longest = FMath::Max(Longest, M.Seconds);
		if (bBump || bLost) { Worst += FString::Printf(TEXT("\n%d: a rock of %.1f km, %.1f km off, %s, %.0f degrees, %s: %.2f km from it, %.0f s, %.1f km from the mark"), i, Km, From, bNose ? TEXT("nose on") : TEXT("nose anywhere"), Deg, bClose ? TEXT("close by it") : TEXT("far off"), Near / 1.0e5, M.Seconds, FVector::Dist(M.Us->GetActorLocation(), There) / 1.0e5); }
		M.Us->SetAutopilot(0, 0.0, 0.f);
	}
	AddInfo(FString::Printf(TEXT("%d ways round a rock: no nearer than %.2f km, and there in %.0f s at the longest"), Cases, Least / 1.0e5, Longest));
	TestTrue(*FString::Printf(TEXT("Nobody runs into it, and everybody arrives (%d, %d)%s"), Bumps, Lost, *Worst), Bumps == 0 && Lost == 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkAutopilotCruiseTest, "Slonk.Autopilot.Cruise", SLONK_TEST_FLAGS)
bool FSlonkAutopilotCruiseTest::RunTest(const FString& Parameters)
{
	using namespace SlonkAutopilotTestHelpers;
	using FMark = UStarshipMovementComponent::FCruiseMark;
	using FPlan = UStarshipMovementComponent::FCruisePlan;
	// A ringed giant of 60 000 km, a cloud 150 000 km in radius beyond it, and a ship 400 000 km out on the other side.
	const double R = 6.0e9;
	TArray<FMark> Marks;
	{
		FMark& G = Marks.AddDefaulted_GetRef();
		G.RadiusCm = R; G.RingInnerCm = 1.5 * R; G.RingOuterCm = 2.4 * R; G.Name = TEXT("the giant");
		FMark& C = Marks.AddDefaulted_GetRef();
		C.At = FVector(-3.75e10, 0.0, 0.0); C.RadiusCm = 1.5e10; C.bCloud = true;
	}
	const FVector Start(4.0e10, 0.0, 4.0e9);
	const TArray<FVector> Points = { Start, FVector(1.0e10, 1.1e10, 2.0e9), FVector(-2.0e9, 1.2e10, -1.0e9), FVector(-3.75e10, 0.0, 0.0) };
	FPlan P; FString Why;
	TestTrue(TEXT("round the giant, through its ring, to the cloud"), UStarshipMovementComponent::PlanCruise(Points, FVector(-1.0, 0.0, 0.0), Marks, P, Why));
	TestTrue(TEXT("as many times as places"), P.At.Num() == P.Time.Num() && P.At.Num() > 100);
	TestTrue(TEXT("starts where the ship is"), P.At[0].Equals(Start, 1.0));
	TestTrue(TEXT("ends where it is told"), P.At.Last().Equals(Points.Last(), 1.0));
	TestEqual(TEXT("its time from 0"), P.Time[0], 0.0);
	TestEqual(TEXT("to 1"), P.Time.Last(), 1.0, 1.0e-9);
	for (int32 k = 1; k < 3; ++k)
	{
		double Best = TNumericLimits<double>::Max();
		for (const FVector& A : P.At) { Best = FMath::Min(Best, FVector::Dist(A, Points[k])); }
		TestTrue(*FString::Printf(TEXT("through point %d"), k), Best < 1.0);
	}
	bool bOn = true, bTurns = true;
	double Fastest = 0.0, Slowest = TNumericLimits<double>::Max();
	for (int32 i = 1; i < P.At.Num(); ++i)
	{
		bOn &= P.Time[i] > P.Time[i - 1];
		const FVector Leg = P.At[i] - P.At[i - 1];
		const double Pace = Leg.Size() / FMath::Max(P.Time[i] - P.Time[i - 1], 1.0e-12);
		Fastest = FMath::Max(Fastest, Pace); Slowest = FMath::Min(Slowest, Pace);
		// (No corner anywhere, at the points where one leg meets the next above all. Legs under a metre are left out: at these
		// distances a double holds a place no nearer than a tenth of a millimetre.)
		if (i > 1) { const FVector Last = P.At[i - 1] - P.At[i - 2]; if (Last.Size() > 100.0 && Leg.Size() > 100.0) { bTurns &= FVector::DotProduct(Last.GetSafeNormal(), Leg.GetSafeNormal()) > FMath::Cos(FMath::DegreesToRadians(2.0)); } }
	}
	TestTrue(TEXT("onward all the way"), bOn);
	TestTrue(TEXT("no corner on the way"), bTurns);
	TestTrue(*FString::Printf(TEXT("slower where it is near something: %.0f times"), Fastest / Slowest), Fastest > 10.0 * Slowest);
	// It leaves along its nose.
	{
		int32 i = 1; while (i < P.At.Num() - 1 && FVector::Dist(P.At[i], P.At[0]) < 1.0e5) { ++i; }
		TestTrue(TEXT("leaves along its nose"), FVector::DotProduct((P.At[i] - P.At[0]).GetSafeNormal(), FVector(-1.0, 0.0, 0.0)) > 0.999);
	}
	// Room: over the ring the way to its plane, inside the cloud a quarter of its radius, by the giant the way to its face.
	TestEqual(TEXT("over the ring"), UStarshipMovementComponent::CruiseRoom(FVector(2.0 * R, 0.0, 5.0e8), Marks), 5.0e8, 1.0);
	TestEqual(TEXT("in the cloud"), UStarshipMovementComponent::CruiseRoom(Marks[1].At, Marks), 0.25 * 1.5e10, 1.0);
	TestEqual(TEXT("over its pole"), UStarshipMovementComponent::CruiseRoom(FVector(0.0, 0.0, 1.1 * R), Marks), 0.1 * R, 1.0);
	// Not through a world, and not nowhere.
	TestFalse(TEXT("not through the giant"), UStarshipMovementComponent::PlanCruise({ Start, FVector(-2.0e10, 0.0, -2.0e9) }, FVector(-1.0, 0.0, 0.0), Marks, P, Why));
	TestTrue(TEXT("and says so"), Why.Contains(TEXT("the giant")));
	TestTrue(TEXT("and leaves no plan behind"), P.At.Num() == 0 && P.Time.Num() == 0);
	TestFalse(TEXT("not nowhere"), UStarshipMovementComponent::PlanCruise({ Start }, FVector(-1.0, 0.0, 0.0), Marks, P, Why));
	// Between two worlds half an astronomical unit apart, a small moon in the middle: not stepped over, however long the leg.
	{
		TArray<FMark> Moon; FMark& M = Moon.AddDefaulted_GetRef(); M.RadiusCm = 5.0e7; M.Name = TEXT("the moon");
		const double Half = 3.74e12;
		TestFalse(TEXT("not through a moon half way"), UStarshipMovementComponent::PlanCruise({ FVector(-Half, 0.0, 0.0), FVector(Half, 0.0, 0.0) }, FVector(1.0, 0.0, 0.0), Moon, P, Why));
		TestTrue(TEXT("and says which"), Why.Contains(TEXT("the moon")));
		// Past it, 1000 km off its middle: slow there, and laid out finely enough that it is seen going by.
		TestTrue(TEXT("past the moon"), UStarshipMovementComponent::PlanCruise({ FVector(-Half, 1.0e8, 0.0), FVector(Half, 1.0e8, 0.0) }, FVector(1.0, 0.0, 0.0), Moon, P, Why));
		int32 Close = 0; double Share = 0.0;
		for (int32 i = 1; i < P.At.Num(); ++i) { if (FVector::Dist(P.At[i], FVector::ZeroVector) < 1.0e9) { ++Close; Share += P.Time[i] - P.Time[i - 1]; } }
		AddInfo(FString::Printf(TEXT("past the moon: %d places in all, %d within 10 000 km of it, %.0f%% of the time"), P.At.Num(), Close, 100.0 * Share));
		TestTrue(TEXT("fine beside it"), Close > 20);
		TestTrue(TEXT("and slow"), Share > 0.1);
	}
	// To another star, four light years off: still only a few thousand places. And no body so small that it is stepped over,
	// though the way is cut no finer than hundreds of kilometres in the middle of thirty astronomical units.
	{
		TArray<FMark> Stars; FMark& A = Stars.AddDefaulted_GetRef(); A.RadiusCm = 7.0e10; A.Name = TEXT("the star");
		FMark& B = Stars.AddDefaulted_GetRef(); B.At = FVector(4.0e18, 0.0, 0.0); B.RadiusCm = 7.0e10; B.Name = TEXT("the other star");
		TestTrue(TEXT("to another star"), UStarshipMovementComponent::PlanCruise({ FVector(1.5e13, 0.0, 0.0), FVector(4.0e18 - 1.5e13, 0.0, 0.0) }, FVector(1.0, 0.0, 0.0), Stars, P, Why));
		TestTrue(*FString::Printf(TEXT("without a place for every tenth of an astronomical unit: %d"), P.At.Num()), P.At.Num() < 5000);
		int32 Missed = 0;
		for (int32 k = 0; k < 40; ++k)
		{
			TArray<FMark> Pebble; FMark& M = Pebble.AddDefaulted_GetRef(); M.At = FVector(2.244e14 + 1.7e6 * k, 0.0, 0.0); M.RadiusCm = 1.5e5; M.Name = TEXT("the pebble");
			Missed += UStarshipMovementComponent::PlanCruise({ FVector::ZeroVector, FVector(4.488e14, 0.0, 0.0) }, FVector(1.0, 0.0, 0.0), Pebble, P, Why) ? 1 : 0;
		}
		TestEqual(TEXT("through no pebble half way, wherever it lies between two places"), Missed, 0);
	}
	// The ground's turn: as high as it was laid however far round it is carried, and let go of out in space without a leap.
	{
		const FVector Middle(3.0e9, -1.0e9, 2.0e9);
		const FQuat Whole(FVector(0.1, 0.2, 1.0).GetSafeNormal(), 0.4);
		FQuat Turn;
		double Worst = 0.0, Leap = 0.0; FVector Last = FVector::ZeroVector;
		for (int32 k = 0; k <= 600; ++k)
		{
			const double Share = k / 600.0, Out = 1.02 + 5.0 * Share, Round = 1.5 * Share;
			const FVector Laid = Middle + ApRadius * Out * FVector(FMath::Cos(Round), FMath::Sin(Round), 0.0);
			const FVector Put = UStarshipMovementComponent::CruiseTurned(Laid, Middle, ApRadius, 1.35, Whole, Turn);
			Worst = FMath::Max(Worst, FMath::Abs(FVector::Dist(Put, Middle) - FVector::Dist(Laid, Middle)));
			if (k > 0) { Leap = FMath::Max(Leap, FVector::Dist(Put - Laid, Last) / (ApRadius * 5.0 / 600.0)); }
			Last = Put - Laid;
			if (k == 0) { TestTrue(TEXT("the whole turn low down"), Turn.Equals(Whole, 1.0e-6)); }
		}
		TestTrue(*FString::Printf(TEXT("never off its height: %.4f cm at most"), Worst), Worst < 1.0);
		TestTrue(*FString::Printf(TEXT("let go of slowly for the way flown: %.2f of it at most, for a turn of 23 degrees"), Leap), Leap < 1.5);
		TestTrue(TEXT("none left far out"), Turn.IsIdentity(1.0e-9));
	}
	// From a basin under the datum of an airless world: out of it, but no lower.
	{
		TArray<FMark> World; FMark& W = World.AddDefaulted_GetRef(); W.RadiusCm = ApRadius; W.Name = TEXT("the world");
		const FVector Low(ApRadius - 2.0e5, 0.0, 0.0);
		TestTrue(TEXT("up out of a basin"), UStarshipMovementComponent::PlanCruise({ Low, FVector(3.0 * ApRadius, 0.0, 0.0) }, FVector(1.0, 0.0, 0.0), World, P, Why));
		TestFalse(TEXT("not down through its floor"), UStarshipMovementComponent::PlanCruise({ Low, FVector(-3.0 * ApRadius, 0.0, 0.0) }, FVector(-1.0, 0.0, 0.0), World, P, Why));
	}
	// Up from a world: 60 km over an Earth's ground and out to twenty of its radii, still fine for its place near the ground.
	{
		TArray<FMark> World; FMark& W = World.AddDefaulted_GetRef(); W.RadiusCm = ApRadius; W.Name = TEXT("the world");
		const FVector Low(ApRadius + 6.0e6, 0.0, 0.0);
		TestTrue(TEXT("up from a world"), UStarshipMovementComponent::PlanCruise({ Low, FVector(20.0 * ApRadius, 8.0 * ApRadius, 0.0) }, FVector(0.3, 1.0, 0.0), World, P, Why));
		int32 Near = 0;
		for (const FVector& A : P.At) { Near += A.Size() < ApRadius + 1.2e7 ? 1 : 0; }
		TestTrue(*FString::Printf(TEXT("fine near the ground: %d places in the first 60 km up"), Near), Near > 40);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkCarriedTest, "Slonk.Autopilot.Carried", SLONK_TEST_FLAGS)
bool FSlonkCarriedTest::RunTest(const FString& Parameters)
{
	// What keeps its place by the ship near a world that turns: it is where it was off her bow for as long as she stands there,
	// though the ground has gone hundreds of kilometres round; and in an orbit, where she is not carried, neither is it.
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("SlonkCarriedTest")); World->AddToRoot();
	APlanetBody* Planet = World->SpawnActor<APlanetBody>(FVector::ZeroVector, FRotator::ZeroRotator);
	Planet->RadiusKm = 6000.f;
	AStarshipPawn* Ship = World->SpawnActor<AStarshipPawn>(FVector(6.25e8, 0.0, 0.0), FRotator::ZeroRotator);
	UStarshipMovementComponent* Move = Ship->Movement;
	AProceduralStarship* Other = World->SpawnActor<AProceduralStarship>(FVector(6.25e8, 2.0e5, 1.0e5), FRotator::ZeroRotator);
	Other->HomeLocation = Other->GetActorLocation(); Other->CruiseSpeed = 0.0; Other->PatrolRadiusCm = 0.0; Other->bCanWarp = false;
	Other->KeepBy(Ship, Planet);
	// (The world, she and the other come in a frame in any order, and some frames are long; the other is never out of her place
	// in any one of them.)
	double Slip = 0.0; int32 Frame = 0;
	const auto Turn = [&](int32 Ticks)
	{
		double Was = -1.0; Slip = 0.0;
		for (int32 k = 0; k < Ticks; ++k, ++Frame)
		{
			const auto World_ = [&]() { Planet->SetActorRotation(FQuat(FVector::UpVector, Frame % 37 == 0 ? 0.0025 : 0.0005) * Planet->GetActorQuat()); };
			const auto Her = [&]() { Move->TickComponent(0.05f, LEVELTICK_All, nullptr); };
			switch (Frame % 3) { case 0: World_(); Her(); Other->Tick(0.05f); break; case 1: Her(); World_(); Other->Tick(0.05f); break; default: Other->Tick(0.05f); Her(); World_(); break; }
			const double Now = FVector::Dist(Ship->GetActorLocation(), Other->GetActorLocation());
			if (Was >= 0.0) { Slip = FMath::Max(Slip, FMath::Abs(Now - Was)); }
			Was = Now;
		}
	};
	Turn(2);
	// (How high she is, is over the ground there, which stands so high itself.)
	TestTrue(FString::Printf(TEXT("low over it she is carried: %.2f, %.1f km up over ground of %.1f"), Move->GroundCarry, Move->AltitudeAGLCm / 1.0e5, Move->GroundHeightCm / 1.0e5), Move->GroundCarry > 0.99f && FMath::IsNearlyEqual(Move->AltitudeAGLCm + Move->GroundHeightCm, 2.5e7, 1.0e3));
	{
		const FVector From = Ship->GetActorLocation(); const double Off = FVector::Dist(From, Other->GetActorLocation());
		Turn(200);
		const double Went = FVector::Dist(From, Ship->GetActorLocation()), Now = FVector::Dist(Ship->GetActorLocation(), Other->GetActorLocation());
		TestTrue(FString::Printf(TEXT("%.0f km round, and %.3f km off her that was %.3f"), Went / 1.0e5, Now / 1.0e5, Off / 1.0e5), Went > 5.0e7 && FMath::Abs(Now - Off) < 5.0e3);
		TestTrue(FString::Printf(TEXT("never out of her place by more than %.1f m"), Slip / 100.0), Slip < 100.0);
	}
	// Part of the way up she is carried by a part of it, and so is what is with her.
	Ship->SetActorLocation(FVector(7.2e8, 0.0, 0.0)); Other->SetActorLocation(FVector(7.2e8, 2.0e5, 0.0)); Turn(2);
	{
		const double Off = FVector::Dist(Ship->GetActorLocation(), Other->GetActorLocation()); Turn(200);
		TestTrue(TEXT("by a part of it"), Move->GroundCarry > 0.1f && Move->GroundCarry < 0.9f && FMath::Abs(FVector::Dist(Ship->GetActorLocation(), Other->GetActorLocation()) - Off) < 5.0e4);
	}
	// An orbit is flown, not carried; and how high she is in it is known all the while.
	Ship->SetActorLocation(FVector(6.25e8, 0.0, 0.0)); Turn(2);
	Move->SetOrbitHold(Planet, Planet->GetRadiusCm(), TEXT("it")); Turn(2);
	{
		const FVector Was = Other->GetActorLocation(); Turn(200);
		TestTrue(TEXT("in an orbit it stays where it is"), Move->bOrbitHold && Move->GroundCarry == 0.f && FVector::Dist(Was, Other->GetActorLocation()) < 1.0);
		// Under way in it she goes round, and what is with her goes round too.
		Move->SetThrottle(0.05); while (Move->GetOrbitSpeed() > 4.0e5) { Move->SetThrottle(Move->Throttle * 0.8); } Turn(2);
		const FVector From = Ship->GetActorLocation(); const double Off = FVector::Dist(From, Other->GetActorLocation()); Turn(200);
		const double Went = FVector::Dist(From, Ship->GetActorLocation()), Now = FVector::Dist(Ship->GetActorLocation(), Other->GetActorLocation());
		TestTrue(FString::Printf(TEXT("%.1f km on, and %.3f km off her that was %.3f"), Went / 1.0e5, Now / 1.0e5, Off / 1.0e5), Went > 1.0e6 && FMath::Abs(Now - Off) < 5.0e3);
		TestTrue(FString::Printf(TEXT("nor out of her place in any frame of it by more than %.1f m"), Slip / 100.0), Slip < 100.0);
		Move->SetThrottle(0.0);
		// Let go of, it is carried as she is again, with nothing lost between the two.
		Move->Velocity = FVector::ZeroVector; Move->ClearOrbitHold();
		{ const double Before = FVector::Dist(Ship->GetActorLocation(), Other->GetActorLocation()); Move->Velocity = FVector::ZeroVector; Turn(1); const double After = FVector::Dist(Ship->GetActorLocation(), Other->GetActorLocation()); TestTrue(FString::Printf(TEXT("%.1f m between the orbit and the carrying"), (After - Before) / 100.0), FMath::Abs(After - Before) < 500.0); }
		// Just over what counts as low, the hills that go by under her do not make it one thing and the other by turns.
		Ship->SetActorLocation(FVector(6.0e8 + UStarshipMovementComponent::LowCm + 1.0e5, 0.0, 0.0)); Move->SetOrbitHold(Planet, Planet->GetRadiusCm(), TEXT("it")); Turn(1);
		bool bEver = false; double Least = 1.0e9, Most = 0.0;
		for (int32 k = 0; k < 300; ++k) { Planet->SetActorRotation(FQuat(FVector::UpVector, 0.02) * Planet->GetActorQuat()); Move->TickComponent(0.05f, LEVELTICK_All, nullptr); bEver |= Move->IsLow(); Least = FMath::Min(Least, Move->AltitudeAGLCm); Most = FMath::Max(Most, Move->AltitudeAGLCm); }
		TestTrue(FString::Printf(TEXT("%.1f to %.1f km over the ground beneath her, and never low"), Least / 1.0e5, Most / 1.0e5), !bEver && Least < UStarshipMovementComponent::LowCm && Most > Least + 1.0e5);
		Move->ClearOrbitHold(); Ship->SetActorLocation(FVector(6.0e8 + 1.9e7, 0.0, 0.0)); Turn(1); TestTrue(TEXT("and low where she is"), Move->IsLow());
		// (Low, she is so till she is well up; and well up, till she is well down.)
		const auto At = [&](double UpCm) { Ship->SetActorLocation(Planet->GetActorLocation() + FVector(6.0e8 + UpCm, 0.0, 0.0)); Move->Velocity = FVector::ZeroVector; Turn(1); return Move->IsLow(); };
		TestTrue(TEXT("still low a little higher"), At(1.97e7)); TestFalse(TEXT("and not a little higher yet"), At(2.01e7)); TestFalse(TEXT("nor a little lower again"), At(1.97e7)); TestTrue(TEXT("but lower than that"), At(1.94e7));
		// (By another world it is another matter.)
		APlanetBody* Next = World->SpawnActor<APlanetBody>(FVector(0.0, 5.0e9, 0.0), FRotator::ZeroRotator); Next->RadiusKm = 6000.f;
		// (Both of them known to her before she goes across, so that it is from the one straight to the other.)
		for (int32 k = 0; k < 30; ++k) { At(1.9e7); } TestTrue(TEXT("low over the one"), Move->IsLow());
		Ship->SetActorLocation(FVector(6.0e8 + 1.97e7, 5.0e9, 0.0)); Move->Velocity = FVector::ZeroVector; Move->TickComponent(0.05f, LEVELTICK_All, nullptr);
		TestTrue(TEXT("nor low over the next world for having been low over the last"), Move->GroundBody == Next && !Move->IsLow());
		Next->Destroy(); Ship->SetActorLocation(FVector(6.25e8, 0.0, 0.0)); Move->Velocity = FVector::ZeroVector; Turn(2);
		Move->ClearOrbitHold(); Ship->SetActorLocation(FVector(7.0e8, 0.0, 0.0)); Move->SetOrbitHold(Planet, Planet->GetRadiusCm(), TEXT("it")); Turn(2);
		TestTrue(FString::Printf(TEXT("a thousand kilometres up: %.1f over %.1f"), Move->AltitudeAGLCm / 1.0e5, Move->GroundHeightCm / 1.0e5), FMath::IsNearlyEqual(Move->AltitudeAGLCm + Move->GroundHeightCm, 1.0e8, 1.0e4));
	}
	// A glide is flown over the ground, and the ground goes round: so does what is with her, and she is low as soon as she is. It does
	// not matter which of them had been first in the frame before it, nor whether she lay still or went round in an orbit.
	for (int32 Way = 0; Way < 6; ++Way)
	{
		Move->ClearOrbitHold(); Move->ClearTerrainFollow(); Move->SetThrottle(0.0); Move->Velocity = FVector::ZeroVector;
		Ship->SetActorLocation(FVector(6.25e8, 0.0, 0.0)); if (Way >= 3) { Move->SetOrbitHold(Planet, Planet->GetRadiusCm(), TEXT("it")); }
		Turn(3); Other->SetActorLocation(Ship->GetActorLocation() + FVector(0.0, 2.0e5, 1.0e5)); Turn(3);
		while (Frame % 3 != Way % 3) { Turn(1); }
		const FString Name = FString::Printf(TEXT("glide %d"), Way);
		// (Where it stands to her, along the ground: she goes down, and hardly forward, in the first frames of a glide.)
		const auto ToHer = [&]() { return FVector::VectorPlaneProject(Planet->GetActorQuat().UnrotateVector(Other->GetActorLocation() - Ship->GetActorLocation()), Planet->GetActorQuat().UnrotateVector(Ship->GetActorLocation().GetSafeNormal())); };
		const auto OnGround = [&](const AActor* A) { return Planet->GetActorQuat().UnrotateVector(A->GetActorLocation() - Planet->GetActorLocation()); };
		const FVector From = Other->GetActorLocation(); const FVector Down = Ship->GetActorLocation().GetSafeNormal() * 6.12e8;
		Move->ClearOrbitHold(); Move->StartGlide(Planet, FTransform(Ship->GetActorQuat(), Down), 1.2e7, 10.f); TestTrue(FString::Printf(TEXT("%s: begun (%d), and not low (%.1f km up)"), *Name, Move->IsGliding() ? 1 : 0, Move->AltitudeAGLCm / 1.0e5), Move->IsGliding() && !Move->IsLow());
		const FVector Was = OnGround(Other), By = ToHer(); Turn(3); const double Off = FVector::Dist(By, ToHer());
		TestTrue(FString::Printf(TEXT("%s: %.0f m from its place as it begins"), *Name, Off / 100.0), Off < 1.0e4);
		Turn(147); TestTrue(FString::Printf(TEXT("%s: %.1f km up on the way down, and low"), *Name, Move->AltitudeAGLCm / 1.0e5), Move->IsGliding() && Move->IsLow());
		TestTrue(FString::Printf(TEXT("%s: %.0f km round, and %.3f km from the place over the ground that it had"), *Name, FVector::Dist(From, Other->GetActorLocation()) / 1.0e5, FVector::Dist(Was, OnGround(Other)) / 1.0e5), FVector::Dist(From, Other->GetActorLocation()) > 3.0e7 && FVector::Dist(Was, OnGround(Other)) < 5.0e5);   // (or the last frame's turn from it, where the world went after them)
		Turn(150); TestFalse(Name + TEXT(": and it is over"), Move->IsGliding());
	}
	// What was left running over a world keeps its place by her in the same way, and its face to her; let go of, the other does not.
	{
		Move->ClearTerrainFollow(); Move->Velocity = FVector::ZeroVector; Ship->SetActorLocation(FVector(6.25e8, 0.0, 0.0)); Turn(3); Move->Velocity = FVector::ZeroVector;
		ASentry* Ring = ASentry::Spawn(World, Ship, Planet, 1);
		if (TestNotNull(TEXT("the ring"), Ring))
		{
			const USphereComponent* Wall = Ring->FindComponentByClass<USphereComponent>();
			const auto Off = [&]() { return Ship->GetActorQuat().UnrotateVector(Ring->GetActorLocation() - Ship->GetActorLocation()); };
			const auto Faces = [&]() { return Ship->GetActorQuat().Inverse() * Wall->GetComponentQuat(); };
			const FVector OffWas = Off(); const FQuat FacesWas = Faces(); const FVector From = Ring->GetActorLocation();
			Other->KeepBy(nullptr, nullptr); const FVector Stays = Other->GetActorLocation();
			Turn(200);
			TestTrue(FString::Printf(TEXT("%.0f km round, and %.3f km out of its place"), FVector::Dist(From, Ring->GetActorLocation()) / 1.0e5, FVector::Dist(Off(), OffWas) / 1.0e5), FVector::Dist(From, Ring->GetActorLocation()) > 3.0e7 && FVector::Dist(Off(), OffWas) < 5.0e3);
			TestTrue(TEXT("and turned to her as it was"), Faces().AngularDistance(FacesWas) < 1.0e-3);
			TestTrue(TEXT("the other is let go of"), FVector::Dist(Stays, Other->GetActorLocation()) < 1.0);
			Ring->Destroy(); Turn(3);
		}
		// Up where she is not low it comes, and low it does not.
		Ship->SetActorLocation(FVector(6.0e8 + 2.01e7, 0.0, 0.0)); Turn(1); Ship->SetActorLocation(FVector(6.0e8 + 1.97e7, 0.0, 0.0)); Turn(1); Move->Velocity = FVector::ZeroVector;
		ASentry* Up = ASentry::Spawn(World, Ship, Planet, 2); TestTrue(TEXT("just up, and it comes"), !Move->IsLow() && Up != nullptr); if (Up) { Up->Destroy(); }
		Ship->SetActorLocation(FVector(6.0e8 + 1.9e7, 0.0, 0.0)); Turn(1); Move->Velocity = FVector::ZeroVector;
		TestTrue(TEXT("low, and it does not"), Move->IsLow() && ASentry::Spawn(World, Ship, Planet, 3) == nullptr);
	}
	World->RemoveFromRoot(); World->DestroyWorld(false);
	return true;
}

#endif
