// Slonk - automation tests for the glide's plan (UStarshipMovementComponent::PlanGlidePath): over ground given place by place,
// the hull never under its floor nor in the ground, out of a canyon before its wall, over a narrow ridge by its clearance,
// down beside a cliff at its end, and over rolling ground, from where it starts to where it is told to end.
// Under "Slonk.Autopilot."; tools/run_tests.sh runs them headless.

#include "Misc/AutomationTest.h"
#include "../StarshipMovementComponent.h"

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

#endif
