// Slonk - automation tests for the cover's cascade (unreal/Shaders/CloudCover.ush; PlanetWeather.h's FCoverCascade and
// its CPU twin): the normal CDF it runs on, the shell's and the clouds in depth's covers folding to the CPU's mean, the
// field the cover is held as, and a world kept at the shell's own mean cover while its cover spreads between clear and
// whole. Under "Slonk.Clouds.Cover."; tools/run_tests.sh runs them headless.

#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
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
	/** The GPU's cover at a place for the detail's unit draw zD at a middling wind (CloudCover.ush's SlonkCoverAt, written
	 *  out again), and the cloud map's field for it (SlonkCoverField). */
	float GpuCover(float Masses, float Cells, float Type, float Storm, float Deck, float ZD, const SlonkWeather::FCoverCascade& C, float* OutField = nullptr, float* OutRaw = nullptr)
	{
		const float Psi = FMath::Max(FMath::Max(FMath::SmoothStep(0.35f, 0.75f, Type), FMath::Clamp(Deck, 0.f, 1.f)), C.StormSheet * FMath::SmoothStep(0.1f, 0.6f, Storm));
		const float Sig = FMath::Max(FMath::Lerp(C.HeapSpread, C.SheetSpread, Psi), 0.005f), KD = FMath::Lerp(C.HeapDetail, C.SheetDetail, Psi);
		const float Clr = 1.f - C.Coverage;
		const float Field0 = FMath::SmoothStep(Clr - 0.25f, Clr + 0.1f, Masses) * 0.75f + FMath::SmoothStep(Clr - 0.1f, Clr + 0.1f, Cells) * 0.25f + Deck * 0.35f;
		const float Dm = 0.6f * C.M1 + 0.4f * C.M2;
		const float DRaw = Dm + C.DetailSpread * (1.f - 0.34f * 0.5f) * ZD;
		const float S = Field0 + 3.15f * (Dm - 0.45f) + 3.15f * KD * (DRaw - Dm) - C.Bias;
		const float Raw = FMath::Clamp((SlonkWeather::Phi(S / Sig) - 0.01f) / 0.98f, 0.f, 1.f);
		// (A deck world's whole.)
		const float Cv = FMath::Lerp(Raw, 1.f, FMath::SmoothStep(0.8f, 1.f, Deck));
		if (OutRaw) { *OutRaw = Raw; }
		if (OutField)
		{
			const float E = 0.5f - FMath::Sin(FMath::Asin(FMath::Clamp(1.f - 2.f * Cv, -1.f, 1.f)) / 3.f) + C.Kappa * FMath::Max(S - 2.326f * Sig, 0.f) / 0.21f;
			*OutField = 0.43f + 0.21f * E;
		}
		return Cv;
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
	// The shell draws the detail and folds the columns into each place's share (Phi(S / sigma)); over the detail's draws
	// that share's mean is the CPU's (Phi(S0 / sqrt(sigma^2 + sD^2))): so the shell, the clouds in depth and what reads
	// the cover on the CPU (the ground's shade, the rain, the organisation) agree on each place's mean, heaped or sheet.
	using namespace SlonkCloudCoverTestHelpers;
	SlonkWeather::FCoverCascade C;
	C.bOn = true;
	C.Coverage = 0.5f;
	FRandomStream R(77);
	double Worst = 0.0;
	for (int32 Case = 0; Case < 60; ++Case)
	{
		const float M = R.FRandRange(0.2f, 0.8f), G = R.FRandRange(0.2f, 0.8f), Ty = R.FRand(), St = R.FRand() < 0.3f ? R.FRand() : 0.f;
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
	// The cloud map's field (CloudCover.ush's SlonkCoverField), read back the old way (smoothstep(0, 1, (field - 0.43) /
	// 0.21)), is its cover itself short of a whole cover, and past it grows as the field does; the CPU's field (what the
	// organisation reads) is that field averaged over the detail; and neither falls as the masses rise, so a deck stands
	// the higher the further its field is past filling its columns.
	using namespace SlonkCloudCoverTestHelpers;
	SlonkWeather::FCoverCascade C;
	C.bOn = true;
	FRandomStream R(31);
	double Worst = 0.0, WorstMean = 0.0;
	int32 Falls = 0;
	for (int32 I = 0; I <= 100; ++I)
	{
		for (const float Ty : { 0.f, 0.5f, 1.f })
		{
			const float M = I / 100.f;
			for (const float Z : { -1.5f, 0.f, 1.5f })
			{
				float F = 0.f;
				const float Cv = GpuCover(M, 0.5f, Ty, 0.f, 0.f, Z, C, &F);
				if (Cv < 0.99f) { Worst = FMath::Max(Worst, (double)FMath::Abs(FMath::SmoothStep(0.f, 1.f, (F - 0.43f) / 0.21f) - Cv)); }
			}
			// (The mean over the detail by many draws.)
			double Mean = 0.0;
			const int32 N = 20000;
			for (int32 K = 0; K < N; ++K)
			{
				const double U1 = FMath::Max(R.FRand(), 1.0e-7f), U2 = R.FRand();
				float F = 0.f;
				GpuCover(M, 0.5f, Ty, 0.f, 0.f, (float)(FMath::Sqrt(-2.0 * FMath::Loge(U1)) * FMath::Cos(UE_DOUBLE_TWO_PI * U2)), C, &F);
				Mean += F;
			}
			Mean /= N;
			const float Cpu = SlonkWeather::CloudCoverFieldOf(M, 0.5f, Ty, 0.f, 0.f, C);
			WorstMean = FMath::Max(WorstMean, FMath::Abs(Mean - Cpu));
			Falls += SlonkWeather::CloudCoverFieldOf(FMath::Min(M + 0.01f, 1.f), 0.5f, Ty, 0.f, 0.f, C) < Cpu - 1.0e-5f ? 1 : 0;
		}
	}
	AddInfo(FString::Printf(TEXT("the cloud map's field read back off its cover by %.2e at the worst; the CPU's field off its mean over the detail by %.4f"), Worst, WorstMean));
	TestTrue(TEXT("the cloud map's field holds its cover"), Worst < 1.0e-3);
	TestTrue(TEXT("the CPU's field is the cloud map's averaged over the detail"), WorstMean < 0.01);
	TestEqual(TEXT("the field never falls as the masses rise"), Falls, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkCloudCoverMeanTest, "Slonk.Clouds.Cover.Mean", SLONK_TEST_FLAGS)
bool FSlonkCloudCoverMeanTest::RunTest(const FString& Parameters)
{
	// Turned on, the cascade keeps a world's mean cover where the shell's own way had it (its bias set over the map:
	// CoverBiasFor), at three coverages, over the shell's pixels (each texel under eight draws of its detail, through its
	// crossfade); more of
	// them are partly cloudy (neither under 5% nor over 95%) than the shell's own way's, which is clear or whole nearly
	// everywhere; and its clear sky stays: where the shell's own way is clear, the cascade leaves most of it nearly clear
	// (under 5%). (Logged over heaped cloud's columns' spreads about the default, the knob between crisp edges and gaps
	// and partial fields.)
	using namespace SlonkCloudCoverTestHelpers;
	const int32 W = 256, H = 128;
	TArray<FColor> Map;
	CoverMapForTest(Map, W, H, FVector(3.1, 7.7, 1.3));
	bool bAll = true;
	const float Default = SlonkWeather::FCoverCascade().HeapSpread;
	for (const float Spread : { 0.06f, 0.12f, 0.18f, 0.25f })
	{
		for (const float Cov : { 0.3f, 0.5f, 0.7f })
		{
			SlonkWeather::FCoverCascade C;
			C.bOn = true;
			C.HeapSpread = Spread;
			C.Coverage = Cov;
			C.Bias = SlonkWeather::CoverBiasFor(Map, W, H, Cov, 0.f, C);
			double Old = 0.0, New = 0.0, Wsum = 0.0, OldPart = 0.0, NewPart = 0.0, Gap = 0.0, GapKept = 0.0;
			// (Per pixel of the shell: each texel under eight draws of its detail, the octiles of its spread, at four points
			// of the detail's crossfade, whose 0.45 centring raised the old way's detail midway.)
			static const float ZD[8] = { -1.534f, -0.887f, -0.489f, -0.157f, 0.157f, 0.489f, 0.887f, 1.534f };
			static const float WX[4] = { 0.0694318f, 0.330009f, 0.669991f, 0.930568f };
			static const float WW[4] = { 0.173927f, 0.326073f, 0.326073f, 0.173927f };
			for (int32 Row = 0; Row < H; ++Row)
			{
				for (int32 Col = 0; Col < W; ++Col)
				{
					const FColor& Px = Map[Row * W + Col];
					const float M = Px.R / 255.f, G = Px.G / 255.f, Ty = Px.B / 255.f, St = Px.A / 255.f;
					const float F0 = SlonkWeather::ShellFieldOf(M, G, Cov, 0.f);
					for (int32 J = 0; J < 4; ++J)
					for (const float Z : ZD)
					{
						const double Wt = FMath::Cos((0.5 - (Row + 0.5) / H) * UE_DOUBLE_PI) * WW[J] / 8.0;
						// (The shell's own way: its field and its detail stretched and clipped, through its edge of cloud.)
						const float Mean = 0.45f + 0.0514f / FMath::Sqrt(WX[J] * WX[J] + (1.f - WX[J]) * (1.f - WX[J]));
						const float Detail = FMath::Clamp((Mean + 0.073f * Z - 0.45f) * 3.5f + 0.5f, 0.f, 1.f);
						const float O = FMath::SmoothStep(0.43f, 0.64f, F0 + (Detail - 0.5f) * 0.9f);
						const float Nw = GpuCover(M, G, Ty, St, 0.f, Z, C);
						Old += Wt * O; New += Wt * Nw; Wsum += Wt;
						OldPart += O > 0.05f && O < 0.95f ? Wt : 0.0;
						NewPart += Nw > 0.05f && Nw < 0.95f ? Wt : 0.0;
						if (O <= 0.f) { Gap += Wt; GapKept += Nw < 0.05f ? Wt : 0.0; }
					}
				}
			}
			const double Kept = Gap > 0.0 ? GapKept / Gap : 1.0;
			Old /= Wsum; New /= Wsum; OldPart /= Wsum; NewPart /= Wsum; Gap /= Wsum;
			AddInfo(FString::Printf(TEXT("heaped spread %.2f, coverage %.1f: bias %.3f, mean cover %.3f (the shell's own way %.3f), partly cloudy %.0f%% of the shell's pixels (before %.0f%%); of the old clear sky (%.0f%%) %.0f%% left nearly clear"),
				Spread, Cov, C.Bias, New, Old, 100.0 * NewPart, 100.0 * OldPart, 100.0 * Gap, 100.0 * Kept));
			if (Spread == Default) { bAll &= FMath::Abs(New - Old) < 0.01 && NewPart > OldPart && Kept > 0.8; }
		}
	}
	TestTrue(TEXT("the world keeps its mean cover, spread between clear and whole, its large gaps left clear"), bAll);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkCloudCoverDeckTest, "Slonk.Clouds.Cover.Deck", SLONK_TEST_FLAGS)
bool FSlonkCloudCoverDeckTest::RunTest(const FString& Parameters)
{
	// A deck world's deck (its style's deck 1: a Venus's, a hazy moon's) is whole wherever its map and its detail stand: at
	// its coverages of 0.9 to 1, its bias set as a world's is, every texel and every draw of the detail from -4 to 4 of
	// its spread whole as the GPU draws it, the CPU's mean whole and the cloud map's field past the shell's edge (0.64), over
	// the map's masses, cells and types swept from 0 to 1 too. (Logged: the share its detail's dips cleared before, the
	// holes to the ground from orbit.) A world without a deck (0.5) is as it was.
	using namespace SlonkCloudCoverTestHelpers;
	const int32 W = 256, H = 128;
	TArray<FColor> Map;
	CoverMapForTest(Map, W, H, FVector(5.3, 2.9, 8.1));
	bool bWhole = true, bCpu = true, bField = true, bSweep = true, bOthers = true;
	for (const float Cov : { 0.9f, 0.95f, 1.f })
	{
		SlonkWeather::FCoverCascade C;
		C.bOn = true;
		C.Coverage = Cov;
		C.Bias = SlonkWeather::CoverBiasFor(Map, W, H, Cov, 1.f, C);
		int32 N = 0, Cleared = 0;
		for (int32 I = 0; I < Map.Num(); I += 7)
		{
			const FColor& P = Map[I];
			const float M = P.R / 255.f, G = P.G / 255.f, Ty = P.B / 255.f, St = P.A / 255.f;
			for (int32 Z = -4; Z <= 4; ++Z)
			{
				float Raw = 1.f;
				bWhole &= GpuCover(M, G, Ty, St, 1.f, (float)Z, C, nullptr, &Raw) == 1.f;
				++N; Cleared += Raw < 0.5f ? 1 : 0;
			}
			for (const float Wind : { 0.f, 0.5f, 1.f })
			{
				bCpu &= SlonkWeather::CloudCoverOf(M, G, Ty, St, 1.f, C, Wind) == 1.f;
				bField &= SlonkWeather::CloudCoverFieldOf(M, G, Ty, St, 1.f, C, Wind) >= 0.64f;
			}
		}
		for (int32 A = 0; A <= 10; ++A) { for (int32 B = 0; B <= 10; ++B) { for (const float Ty : { 0.f, 0.5f, 1.f })
		{
			bSweep &= GpuCover(A * 0.1f, B * 0.1f, Ty, 0.f, 1.f, -3.f, C) == 1.f && SlonkWeather::CloudCoverOf(A * 0.1f, B * 0.1f, Ty, 0.f, 1.f, C) == 1.f;
			float Raw = 0.f;
			const float Half = GpuCover(A * 0.1f, B * 0.1f, Ty, 0.f, 0.5f, -1.f, C, nullptr, &Raw);
			bOthers &= Half == Raw;
		} } }
		AddInfo(FString::Printf(TEXT("coverage %.2f, the bias %.3f: %.2f%% of the deck's draws would have been under half cloud, holes to the ground"), Cov, C.Bias, 100.0 * Cleared / FMath::Max(N, 1)));
	}
	TestTrue(TEXT("a deck world's deck whole as the GPU draws it, every texel and every draw of its detail"), bWhole);
	TestTrue(TEXT("its CPU mean whole"), bCpu);
	TestTrue(TEXT("its cloud map's field past the shell's edge"), bField);
	TestTrue(TEXT("whole over the map's masses, cells and types swept"), bSweep);
	TestTrue(TEXT("a world without a deck as it was"), bOthers);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkCloudCoverHidesTest, "Slonk.Clouds.Cover.Hides", SLONK_TEST_FLAGS)
bool FSlonkCloudCoverHidesTest::RunTest(const FString& Parameters)
{
	// From space a cloud hides what is under it as far as it is thick (SlonkWeather::CloudHides, as the shell draws it),
	// and the clouds in depth, seen from 200 km up, are thinned until they hide as much (HighThin): a heap's column and a
	// sheet's, their shapes and heights as WorldClouds.ush has them on an Earth (6 km of cloud, its puffs' tile 20, four optical depths a km),
	// summed through their height. From in the air (under 20 km) they are as they were, and between the two they thin
	// without a turn; a deck world's deck is whole. (That is the CPU's twins and the shapes written out again here; that
	// the shaders have the same is looked for in their text.)
	bool bRises = true, bAgree = true, bAir = true, bEven = true, bDeck = true;
	const float Full = 4.f, DepthKm = 6.f;
	float Worst = 0.f;
	// (A heap whole, and as cleft between its billows as its finer puffs' middle has it, 1 - smoothstep(0.2, 0.65, 0.5).)
	const float MidCleft = 1.f - FMath::SmoothStep(0.2f, 0.65f, 0.5f);
	for (int32 Kind = 0; Kind < 3; ++Kind)
	{
		const bool bSheet = Kind == 2;
		const float Ty = bSheet ? 1.f : 0.f, Cleft = Kind == 1 ? MidCleft : 0.f;
		float Last = 0.f;
		for (int32 I = 0; I <= 50; ++I)
		{
			const float E = 0.05f + 0.1f * I;
			const float Hides = SlonkWeather::CloudHides(E, Ty, 0.f);
			bRises &= Hides >= Last && Hides >= 0.15f && Hides <= 1.f;
			Last = Hides;
			const float Most = bSheet ? 0.3f + 0.5f * FMath::Clamp(E - 0.6f, 0.f, 1.f) : 0.18f + 0.82f * FMath::Clamp(0.25f + 0.6f * E, 0.f, 1.f);
			const float C = FMath::SmoothStep(0.f, 1.f, E), Rise = SlonkWeather::HeapRise(1.f, 0.5f);
			const float TopKm = DepthKm * SlonkWeather::HeapMost(Most, C, 20.f / DepthKm, 0.f) * (bSheet ? SlonkWeather::SheetRise(Rise, C) : Rise) * (1.f - 0.35f * Cleft);
			const float Weak = bSheet ? FMath::Lerp(0.25f, 1.f, FMath::SmoothStep(0.3f, 1.f, E)) : 1.f;
			// (The puffs at their middle, 0.5: SlonkDeckShape at 0.725, SlonkHeapShape at a lump of 0.5.)
			double Tau = 0.0;
			const int32 N = 400;
			for (int32 J = 0; J < N; ++J)
			{
				const float U = (J + 0.5f) / N;
				const float Hump = bSheet ? FMath::Clamp(U / 0.3f, 0.f, 1.f) * FMath::Clamp((1.f - U) / 0.4f, 0.f, 1.f)
					: FMath::Clamp(U / 0.05f, 0.f, 1.f) * (1.f - FMath::Square(FMath::Clamp((U - 0.35f) / 0.65f, 0.f, 1.f)));
				const float Ku = bSheet ? 0.5f : 0.5f * (0.5f + 0.5f * U);
				Tau += FMath::Clamp((Hump - Ku * (bSheet ? 0.275f : 0.5f + 0.3f * Cleft)) / (1.f - Ku), 0.f, 1.f) * Weak * Full * TopKm / N;
			}
			const float TauFull = Full * 0.75f * TopKm * Weak;
			const float Drawn = 1.f - (float)FMath::Exp(-Tau * SlonkWeather::HighThin(200.f, E, Ty, 0.f, TauFull));
			Worst = FMath::Max(Worst, FMath::Abs(Drawn - Hides));
			bAgree &= FMath::Abs(Drawn - Hides) < 0.03f;
			bAir &= SlonkWeather::HighThin(0.f, E, Ty, 0.f, TauFull) == 1.f && SlonkWeather::HighThin(20.f, E, Ty, 0.f, TauFull) == 1.f;
			float Prev = 1.f;
			for (int32 K = 0; K <= 50; ++K)
			{
				const float T = SlonkWeather::HighThin(10.f * K, E, Ty, 0.f, TauFull);
				bEven &= T <= Prev + 1.0e-6f && T > 0.f;
				Prev = T;
			}
			bDeck &= SlonkWeather::CloudHides(E, Ty, 1.f) == 1.f && SlonkWeather::HighThin(400.f, E, Ty, 1.f, TauFull) == 1.f;
		}
	}
	AddInfo(FString::Printf(TEXT("the clouds in depth hide within %.3f of what the shell does, from a cloud's edge to deep in a mass"), Worst));
	TestTrue(TEXT("a cloud hides more the deeper in it, from a thin edge to all"), bRises);
	TestTrue(TEXT("a heap's and a sheet's column, as thinned from 200 km up, hide as much as the shell's cloud"), bAgree);
	TestTrue(TEXT("they are as they were from in the air"), bAir);
	TestTrue(TEXT("they thin evenly on the way up, never thicker"), bEven);
	TestTrue(TEXT("a deck world's deck is whole"), bDeck);
	FString Cover, Clouds;
	FFileHelper::LoadFileToString(Cover, *FPaths::Combine(FPaths::ProjectDir(), TEXT("Shaders/CloudCover.ush")));
	FFileHelper::LoadFileToString(Clouds, *FPaths::Combine(FPaths::ProjectDir(), TEXT("Shaders/WorldClouds.ush")));
	TestTrue(TEXT("the shaders' hiding is the CPU's"), Cover.Contains(TEXT("float thin = lerp(0.35, 0.18, smoothstep(0.35, 0.75, ty));"))
		&& Cover.Contains(TEXT("lerp(thin, 1.0, smoothstep(0.1, 5.0, e))")) && Cover.Contains(TEXT("return lerp(h, 1.0, smoothstep(0.8, 1.0, Deck));")));
	TestTrue(TEXT("the shader's heaps are cleft as these are"), Clouds.Contains(TEXT("cleft = (1.0 - smoothstep(0.2, 0.65, n.y)) * (1.0 - farW) * Tune.y;"))
		&& Clouds.Contains(TEXT("SlonkHeapShape(s, 0.0, hCu * (1.0 - 0.35 * cleft), saturate(lump - 0.3 * cleft), 0.5);")) && Clouds.Contains(TEXT("lerp(hCu * (1.0 - 0.35 * cleft), hSh * (1.0 - 0.35 * cleftS) * weak / scThin, ty)")));
	TestTrue(TEXT("the shaders' heaps stand as high as the CPU's"), Clouds.Contains(TEXT("return 0.05 + 0.3 * Up * Up * (3.0 - 2.0 * Up) + 0.65 * sqrt(Past);"))
		&& Clouds.Contains(TEXT("return lerp(Rise, 1.0, smoothstep(0.5, 0.9, c));"))
		&& Clouds.Contains(TEXT("float Held = Tile * 0.25 * (c + 0.15) / max(1.15 - c, 0.05) * lerp(1.0, 8.0, wE);")) && Clouds.Contains(TEXT("return Most * Held / pow(pow(Most, 4.0) + pow(Held, 4.0), 0.25);")));
	TestTrue(TEXT("the shaders' thinning is the CPU's"), Clouds.Contains(TEXT("smoothstep(20.0, 200.0, CamKm) * (1.0 - OnDeck)"))
		&& Clouds.Contains(TEXT("return pow(clamp(-log(1.0 - hides) / max(TauFull, 1.0e-3), 1.0e-3, 1.0), highW);")));
	TestTrue(TEXT("the shaders' columns are measured as they are drawn: a weak sheet's density, a closed cell's thinner and denser deck"),
		Clouds.Contains(TEXT("4.0e-3 * Density * 0.75 * lerp(hCu, hSh * weak / scThin, ty) * (Zt - Zb) * 0.01")) && Clouds.Contains(TEXT("full * (Rt - Rb) * 0.01")));
	return true;
}

#endif
