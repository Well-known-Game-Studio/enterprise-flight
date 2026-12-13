// Slonk - automation tests for the cover's cascade (unreal/Shaders/CloudCover.ush; PlanetWeather.h's FCoverCascade and
// its CPU twin): the normal CDF it runs on, the shell's and the clouds in depth's covers folding to the CPU's mean, the
// field the cover is held as, and a world kept at the shell's own mean cover while its cover spreads between clear and
// whole. Under "Slonk.Clouds.Cover."; tools/run_tests.sh runs them headless.

#include "Misc/AutomationTest.h"
#include <cmath>
#include "../PlanetWeather.h"

#if WITH_DEV_AUTOMATION_TESTS

#ifndef SLONK_TEST_FLAGS
#define SLONK_TEST_FLAGS (EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
#endif

namespace SlonkCloudCoverTestHelpers
{
	/** A weather map as a world's is made (an Earth-like spread of masses, fronts and cells). */
	void CoverMapForTest(TArray<FColor>& Out, int32 W, int32 H, const FVector& Seed)
	{
		FPlanetWeatherSpec Spec;
		Spec.Seed = Seed;
		Spec.Scale = 4.f;
		Spec.Fronts = 0.5f;
		SlonkWeather::Generate(Spec, W, H, Out);
	}
	/** The GPU's cover at a place for the detail's unit draw zD (CloudCover.ush's SlonkCoverAt, written out again). */
	float GpuCover(float Masses, float Cells, float Type, float Storm, float Deck, float ZD, const SlonkWeather::FCoverCascade& C)
	{
		const float Psi = FMath::Max(FMath::Max(FMath::SmoothStep(0.35f, 0.75f, Type), FMath::Clamp(Deck, 0.f, 1.f)), C.StormSheet * FMath::SmoothStep(0.1f, 0.6f, Storm));
		const float D2 = FMath::Lerp(C.HeapDetail, C.SheetDetail, Psi), G2 = FMath::Lerp(C.HeapCells, C.SheetCells, Psi);
		const float OP2 = FMath::Max(1.f - D2 - G2, 0.02f);
		const float S = (Masses - C.Bias) / C.Spread + FMath::Sqrt(G2) * (Cells - 0.5f) / 0.17f + FMath::Sqrt(D2) * ZD;
		return FMath::Clamp((SlonkWeather::Phi(S / FMath::Sqrt(OP2)) - 0.01f) / 0.98f, 0.f, 1.f);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkCloudCoverPhiTest, "Slonk.Clouds.Cover.Phi", SLONK_TEST_FLAGS)
bool FSlonkCloudCoverPhiTest::RunTest(const FString& Parameters)
{
	// The logistic the shaders take for the normal's CDF stays within 2e-4 of it (erfc's) over the range it is read in.
	double Worst = 0.0;
	for (int32 I = -500; I <= 500; ++I)
	{
		const double X = I / 100.0;
		Worst = FMath::Max(Worst, FMath::Abs((double)SlonkWeather::Phi((float)X) - 0.5 * std::erfc(-X / UE_DOUBLE_SQRT_2)));
	}
	AddInfo(FString::Printf(TEXT("Phi off the normal's CDF by %.2e at the worst over -5..5"), Worst));
	TestTrue(TEXT("the shaders' Phi is the normal's CDF"), Worst < 2.0e-4);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkCloudCoverFoldTest, "Slonk.Clouds.Cover.Fold", SLONK_TEST_FLAGS)
bool FSlonkCloudCoverFoldTest::RunTest(const FString& Parameters)
{
	// The shell draws the detail and folds the columns into each place's share (Phi(S / aOP)); over the detail's draws
	// that share's mean is the CPU's (Phi(S0 / sqrt(aD^2 + aOP^2))): so the shell, the clouds in depth and what reads the
	// cover on the CPU (the ground's shade, the rain, the organisation) agree on each place's mean, heaped or sheet.
	using namespace SlonkCloudCoverTestHelpers;
	SlonkWeather::FCoverCascade C;
	C.bOn = true;
	FRandomStream R(77);
	double Worst = 0.0;
	for (int32 Case = 0; Case < 60; ++Case)
	{
		const float M = R.FRandRange(0.1f, 0.9f), G = R.FRandRange(0.2f, 0.8f), Ty = R.FRand(), St = R.FRand() < 0.3f ? R.FRand() : 0.f;
		double Mean = 0.0;
		const int32 N = 4000;
		for (int32 K = 0; K < N; ++K)
		{
			// (A normal draw by Box-Muller.)
			const double U1 = FMath::Max(R.FRand(), 1.0e-7f), U2 = R.FRand();
			const float ZD = (float)(FMath::Sqrt(-2.0 * FMath::Loge(U1)) * FMath::Cos(UE_DOUBLE_TWO_PI * U2));
			Mean += GpuCover(M, G, Ty, St, 0.f, ZD, C);
		}
		Mean /= N;
		Worst = FMath::Max(Worst, FMath::Abs(Mean - SlonkWeather::CloudCoverOf(M, G, Ty, St, 0.f, C)));
	}
	AddInfo(FString::Printf(TEXT("the shell's cover averaged over the detail off the CPU's mean by %.4f at the worst of 60 places"), Worst));
	TestTrue(TEXT("the shell's cover over the detail is the CPU's mean"), Worst < 0.02);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkCloudCoverFieldTest, "Slonk.Clouds.Cover.Field", SLONK_TEST_FLAGS)
bool FSlonkCloudCoverFieldTest::RunTest(const FString& Parameters)
{
	// The cover held as a field (CloudCover.ush's SlonkCoverField), read back the old way (smoothstep(0, 1, (field - 0.43)
	// / 0.21)), is the cover itself short of a whole cover; and the field never falls as the masses rise, so a deck stands
	// the higher the further its air is past filling its columns.
	SlonkWeather::FCoverCascade C;
	C.bOn = true;
	double Worst = 0.0;
	int32 Falls = 0;
	for (int32 I = 0; I <= 100; ++I)
	{
		for (const float Ty : { 0.f, 0.5f, 1.f })
		{
			const float M = I / 100.f;
			const float Cv = SlonkWeather::CloudCoverOf(M, 0.5f, Ty, 0.f, 0.f, C);
			const float F = SlonkWeather::CloudCoverFieldOf(M, 0.5f, Ty, 0.f, 0.f, C);
			if (Cv < 0.99f) { Worst = FMath::Max(Worst, (double)FMath::Abs(FMath::SmoothStep(0.f, 1.f, (F - 0.43f) / 0.21f) - Cv)); }
			Falls += SlonkWeather::CloudCoverFieldOf(FMath::Min(M + 0.01f, 1.f), 0.5f, Ty, 0.f, 0.f, C) < F - 1.0e-5f ? 1 : 0;
		}
	}
	AddInfo(FString::Printf(TEXT("the field read back off the cover by %.2e at the worst"), Worst));
	TestTrue(TEXT("the field holds the cover"), Worst < 1.0e-3);
	TestEqual(TEXT("the field never falls as the masses rise"), Falls, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkCloudCoverMeanTest, "Slonk.Clouds.Cover.Mean", SLONK_TEST_FLAGS)
bool FSlonkCloudCoverMeanTest::RunTest(const FString& Parameters)
{
	// Turned on, the cascade keeps a world's mean cover where the shell's own way had it (its bias set over the map:
	// CoverBiasFor), at three coverages; it spreads it, so more of the map is partly cloudy (neither under 5% nor over
	// 95%) than the shell's own way's, which is clear or whole nearly everywhere; and the weather's large gaps stay: where
	// the shell's own way is clear even under its detail's high tail, the cascade leaves most of it nearly clear (under
	// 5%). (Logged over the masses' spreads about the default, the knob between large gaps and partial fields.)
	using namespace SlonkCloudCoverTestHelpers;
	const int32 W = 256, H = 128;
	TArray<FColor> Map;
	CoverMapForTest(Map, W, H, FVector(3.1, 7.7, 1.3));
	bool bAll = true;
	const float Default = SlonkWeather::FCoverCascade().Spread;
	for (const float Spread : { 0.06f, 0.10f, 0.14f, 0.17f })
	{
		for (const float Cov : { 0.3f, 0.5f, 0.7f })
		{
			SlonkWeather::FCoverCascade C;
			C.bOn = true;
			C.Spread = Spread;
			C.Bias = SlonkWeather::CoverBiasFor(Map, W, H, Cov, 0.f, C);
			double Old = 0.0, New = 0.0, Wsum = 0.0, OldPart = 0.0, NewPart = 0.0, Gap = 0.0, GapKept = 0.0;
			for (int32 Row = 0; Row < H; ++Row)
			{
				const double Wt = FMath::Cos((0.5 - (Row + 0.5) / H) * UE_DOUBLE_PI);
				for (int32 Col = 0; Col < W; ++Col)
				{
					const FColor& Px = Map[Row * W + Col];
					const float O = SlonkWeather::ShellCoverMeanOf(Px.R / 255.f, Px.G / 255.f, Cov, 0.f);
					const float Nw = SlonkWeather::CloudCoverOf(Px.R / 255.f, Px.G / 255.f, Px.B / 255.f, Px.A / 255.f, 0.f, C);
					// (The old way's partial share counted at the detail's middle, as its shell is clear or whole about it.)
					const float O0 = SlonkWeather::ShellCoverOf(Px.R / 255.f, Px.G / 255.f, Cov, 0.f);
					Old += Wt * O; New += Wt * Nw; Wsum += Wt;
					OldPart += O0 > 0.05f && O0 < 0.95f ? Wt : 0.0;
					NewPart += Nw > 0.05f && Nw < 0.95f ? Wt : 0.0;
					if (O < 0.01f) { Gap += Wt; GapKept += Nw < 0.05f ? Wt : 0.0; }
				}
			}
			const double Kept = Gap > 0.0 ? GapKept / Gap : 1.0;
			Old /= Wsum; New /= Wsum; OldPart /= Wsum; NewPart /= Wsum; Gap /= Wsum;
			AddInfo(FString::Printf(TEXT("spread %.2f, coverage %.1f: bias %.3f, mean cover %.3f (the shell's own way %.3f), partly cloudy %.0f%% of the map (before %.0f%%); of the old gaps (%.0f%% of the map) %.0f%% left nearly clear"),
				Spread, Cov, C.Bias, New, Old, 100.0 * NewPart, 100.0 * OldPart, 100.0 * Gap, 100.0 * Kept));
			if (Spread == Default) { bAll &= FMath::Abs(New - Old) < 0.01 && NewPart > OldPart && Kept > 0.6; }
		}
	}
	TestTrue(TEXT("the world keeps its mean cover, spread between clear and whole, its large gaps left clear"), bAll);
	return true;
}

#endif
