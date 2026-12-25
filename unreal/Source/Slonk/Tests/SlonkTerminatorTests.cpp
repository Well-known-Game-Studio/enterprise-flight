// Slonk - automation tests for a world's terminator colour (Terminator.ush; its CPU twin SlonkWeather::TerminatorT and
// TerminatorAir): the Chapman function against the air mass summed along the ray, the noon colour kept, the night dark
// past the ground's (or a deck's body's) shadow, the light falling and reddening steadily toward the terminator, and each
// kind of world's colour there. Under "Slonk.Clouds.Terminator."; tools/run_tests.sh runs them headless.

#include "Misc/AutomationTest.h"
#include "../PlanetWeather.h"

#if WITH_DEV_AUTOMATION_TESTS

#ifndef SLONK_TEST_FLAGS
#define SLONK_TEST_FLAGS (EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
#endif

namespace SlonkTerminatorTestHelpers
{
	using SlonkWeather::ETerminatorKind;
	/** Each kind of world's air over its tops as its style has it (radius, the tops and the clouds' depth, the air's
	 *  scale height, its deck, an Earth's ozone). */
	struct FTermWorld { const TCHAR* Name; ETerminatorKind Kind; double R, Top, Thick, Hs; float Deck; bool bO3; };
	const FTermWorld TermWorlds[] = {
		{ TEXT("an Earth"), ETerminatorKind::Earthlike, 6371.0, 9.5, 7.5, 8.5, 0.f, true },
		{ TEXT("an ocean world"), ETerminatorKind::Earthlike, 6800.0, 8.0, 6.0, 9.0, 0.f, true },
		{ TEXT("a lava world"), ETerminatorKind::Lava, 7000.0, 8.5, 6.0, 11.0, 0.f, false },
		{ TEXT("a Venus"), ETerminatorKind::Venus, 6052.0, 70.0, 22.0, 16.0, 1.f, false },
		{ TEXT("a Mars"), ETerminatorKind::Mars, 3390.0, 23.0, 10.0, 11.0, 0.f, false },
		{ TEXT("a hazy moon"), ETerminatorKind::HazyMoon, 2575.0, 120.0, 60.0, 40.0, 1.f, false },
	};
	SlonkWeather::FTerminatorAir AirOf(const FTermWorld& W) { return SlonkWeather::TerminatorAir(W.Kind, W.R, W.Top, W.Thick, W.Hs, W.Deck, 1.f, W.bO3); }
	SlonkWeather::FTerminatorAir AirOfKind(ETerminatorKind K)
	{
		for (const FTermWorld& W : TermWorlds) { if (W.Kind == K) { return AirOf(W); } }
		return SlonkWeather::FTerminatorAir();
	}
	/** The air mass along a ray from radius X (in scale heights) at cosine Mu, summed in small steps out to 40 scale
	 *  heights up. */
	double AirMassSum(double X, double Mu)
	{
		double Sum = 0.0;
		const double Ds = 0.002;
		for (double S = Ds * 0.5; S < 4000.0; S += Ds)
		{
			const double R = FMath::Sqrt(X * X + S * S + 2.0 * X * S * Mu);
			const double H = R - X;
			if (H > 40.0) { break; }
			Sum += FMath::Exp(-H) * Ds;
		}
		return Sum;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkTerminatorChapmanTest, "Slonk.Clouds.Terminator.Chapman", SLONK_TEST_FLAGS)
bool FSlonkTerminatorChapmanTest::RunTest(const FString& Parameters)
{
	// The Chapman function (SlonkWeather::Chapman, Terminator.ush's) within 3% of the air mass summed along the ray, for a
	// hazy moon's haze (x 41) to an Earth's air (x 750) and more, from an overhead sun to one a little under the horizon.
	using namespace SlonkTerminatorTestHelpers;
	double Worst = 0.0;
	for (const double X : { 41.0, 300.0, 750.0, 1600.0 })
	{
		for (const double Mu : { 1.0, 0.5, 0.2, 0.05, 0.0, -0.02, -0.05 })
		{
			const double Sum = AirMassSum(X, Mu), Ch = SlonkWeather::Chapman(X, Mu);
			Worst = FMath::Max(Worst, FMath::Abs(Ch / Sum - 1.0));
		}
	}
	AddInfo(FString::Printf(TEXT("the Chapman function within %.2f%% of the summed air mass"), Worst * 100.0));
	TestTrue(TEXT("within 3% of the air mass summed along the ray"), Worst < 0.03);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkTerminatorShapeTest, "Slonk.Clouds.Terminator.Shape", SLONK_TEST_FLAGS)
bool FSlonkTerminatorShapeTest::RunTest(const FString& Parameters)
{
	// On every kind of world: its noon colour kept (1 under an overhead sun), never brighter; dark past the floor's shadow;
	// falling steadily and without a step as the sun goes down (through the switch at the horizon and the shadow's edge).
	using namespace SlonkTerminatorTestHelpers;
	bool bNoon = true, bNever = true, bNight = true, bMonotone = true;
	float Step = 0.f;
	for (const FTermWorld& W : TermWorlds)
	{
		const SlonkWeather::FTerminatorAir A = AirOf(W);
		const double R = A.R.X;
		const FVector Noon = SlonkWeather::TerminatorT(R, 1.0, A);
		bNoon &= Noon.Equals(FVector(1.0), 1.0e-4);
		const double MuB = -FMath::Sqrt(FMath::Max((R - A.R.Y) * (R + A.R.Y), 0.0)) / R;
		bNight &= SlonkWeather::TerminatorT(R, MuB - A.H.Z - 1.0e-3, A).IsNearlyZero(1.0e-6)
			&& SlonkWeather::TerminatorT(R, -0.15, A).GetMax() < 1.0e-3;
		FVector Prev = Noon;
		for (double Mu = 1.0; Mu >= -0.3; Mu -= 0.001)
		{
			const FVector T = SlonkWeather::TerminatorT(R, Mu, A);
			bNever &= T.GetMax() <= 1.0 + 1.0e-6;
			bMonotone &= T.X <= Prev.X + 1.0e-6 && T.Y <= Prev.Y + 1.0e-6 && T.Z <= Prev.Z + 1.0e-6;
			Step = FMath::Max(Step, (float)(Prev - T).GetAbsMax());
			Prev = T;
		}
	}
	AddInfo(FString::Printf(TEXT("the largest step in a thousandth of the sun's cosine %.3f"), Step));
	TestTrue(TEXT("the noon colour kept"), bNoon);
	TestTrue(TEXT("never brighter than noon"), bNever);
	TestTrue(TEXT("dark past the floor's shadow"), bNight);
	TestTrue(TEXT("falling steadily without a step"), bMonotone && Step < 0.03f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkTerminatorColoursTest, "Slonk.Clouds.Terminator.Colours", SLONK_TEST_FLAGS)
bool FSlonkTerminatorColoursTest::RunTest(const FString& Parameters)
{
	// Each kind's colour at its terminator: an Earth's tops orange-red at the horizon (and still near white with the sun a
	// few degrees up), lit some way into the night; a Venus's a softer tan-orange, its deck's body shading it soon after;
	// a Mars's near grey down to the horizon, its dust taking the colours nearly alike, its twilight long; a hazy moon's red-brown; a lava world's deep red.
	using namespace SlonkTerminatorTestHelpers;
	const auto Log = [this](const TCHAR* N, const SlonkWeather::FTerminatorAir& A, double Mu)
	{
		const FVector T = SlonkWeather::TerminatorT(A.R.X, Mu, A);
		AddInfo(FString::Printf(TEXT("%s at a sun's cosine %.2f: (%.3f, %.3f, %.3f)"), N, Mu, T.X, T.Y, T.Z));
		return T;
	};
	const SlonkWeather::FTerminatorAir Earth = AirOfKind(ETerminatorKind::Earthlike), Venus = AirOfKind(ETerminatorKind::Venus);
	const SlonkWeather::FTerminatorAir Mars = AirOfKind(ETerminatorKind::Mars), Hazy = AirOfKind(ETerminatorKind::HazyMoon), Lava = AirOfKind(ETerminatorKind::Lava);
	const FVector E0 = Log(TEXT("an Earth"), Earth, 0.0), E1 = Log(TEXT("an Earth"), Earth, 0.1), Ed = Log(TEXT("an Earth"), Earth, -0.02);
	const FVector V0 = Log(TEXT("a Venus"), Venus, 0.0);
	const FVector H5 = Log(TEXT("a hazy moon"), Hazy, 0.05), L0 = Log(TEXT("a lava world"), Lava, 0.0);
	TestTrue(TEXT("an Earth's tops orange-red at the horizon, near white a few degrees up, lit into the night"),
		E0.Y / E0.X > 0.6 && E0.Y / E0.X < 0.9 && E0.Z / E0.X > 0.15 && E0.Z / E0.X < 0.35 && E1.Z / E1.X > 0.8 && Ed.GetMax() > 0.1);
	TestTrue(TEXT("a Venus's a softer tan-orange"), V0.Y / V0.X > 0.6 && V0.Y / V0.X < 0.85 && V0.Z / V0.X > 0.25 && V0.Z / V0.X < 0.5);
	double MarsSpread = 0.0;
	for (double Mu = 0.0; Mu <= 0.3; Mu += 0.01)
	{
		const FVector T = SlonkWeather::TerminatorT(Mars.R.X, Mu, Mars);
		if (T.GetMin() > 1.0e-3) { MarsSpread = FMath::Max(MarsSpread, T.GetMax() / T.GetMin()); }
	}
	AddInfo(FString::Printf(TEXT("a Mars's colours within %.3f of each other down to the horizon"), MarsSpread));
	TestTrue(TEXT("a Mars's grey, its twilight long"), MarsSpread > 0.0 && MarsSpread < 1.15 && SlonkWeather::TerminatorT(Mars.R.X, -0.06, Mars).GetMax() > 0.1);
	TestTrue(TEXT("a hazy moon's red-brown, a lava world's deep red"), H5.Z / H5.X < 0.3 && L0.Z / FMath::Max(L0.X, 1.0e-6) < 0.1);
	return true;
}

#endif
