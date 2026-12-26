// A moon with air, a Titan (APlanetBody::bHazyMoon): methane for its water, seas at its poles, dunes about its equator.
#include "Misc/AutomationTest.h"
#include "Async/ParallelFor.h"
#include <atomic>
#include "../LandDetail.h"
#include "../LandModel.h"
#include "../LandShape.h"
#include "../PlanetBody.h"
#include "../PlanetTerrain.h"
#include "../Precipitation.h"
#include "../WorldGenome.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace SlonkTitanTest
{
	FVector Fib(int32 i, int32 N)
	{
		const double Z = 1.0 - 2.0 * (i + 0.5) / N, Rxy = FMath::Sqrt(FMath::Max(0.0, 1.0 - Z * Z)), Phi = i * 2.399963229728653;
		return FVector(Rxy * FMath::Cos(Phi), Rxy * FMath::Sin(Phi), Z);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkTerrainTitanTest, "Slonk.Terrain.Titan", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FSlonkTerrainTitanTest::RunTest(const FString& Parameters)
{
	using namespace SlonkTitanTest;
	// ---- over many of them: its liquid methane, and liquid at its poles as at its equator; seas toward the poles, most in the north, and
	// none about the equator; sand about the equator and none toward the poles; its ground all but flat ----
	double SeaN = 0.0, SeaS = 0.0, SeaMid = 0.0, SandMid = 0.0, SandPole = 0.0, Tallest = 0.0, Sea = 0.0, Sand = 0.0;
	constexpr int32 Seeds = 12, Num = 30000;
	int32 Bad = 0;
	for (int32 Seed = 0; Seed < Seeds; ++Seed)
	{
		const FPlanetTerrainParams P = APlanetBody::ParamsForCheck(EPlanetArchetype::Moon, 2575.0, Seed, INDEX_NONE, true);
		if (!P.bRained || P.bAirless || P.PolarSeas <= 0.f || P.Dunes <= 0.f || P.Solvent != (uint8)ESolvent::Methane || P.Crust != (uint8)ECrust::Icy || !SlonkLand::Wears(P) || P.IceCapStart < 1.5f) { ++Bad; }
		for (const double Z : { -1.0, -0.5, 0.0, 0.5, 1.0 }) { const double T = SlonkTerrain::TemperatureN(P, FVector(FMath::Sqrt(1.0 - Z * Z), 0.0, Z), 0.0); if (T < 0.05 || T > 0.5) { ++Bad; } }
		TArray<FPlanetTerrainSample> S;
		S.SetNum(Num);
		ParallelFor(Num, [&](int32 i) { S[i] = SlonkTerrain::SampleStructure(P, Fib(i, Num), 5.0e5); });
		double W[4] = { 0.0 }, N[4] = { 0.0 }, D[2] = { 0.0 };
		for (int32 i = 0; i < Num; ++i)
		{
			const double Z = Fib(i, Num).Z;
			const int32 B = Z > 0.77 ? 0 : Z < -0.77 ? 1 : FMath::Abs(Z) < 0.5 ? 2 : 3;
			N[B] += 1.0; W[B] += S[i].bWater ? 1.0 : 0.0;
			D[0] += B == 2 ? S[i].Linea : 0.0; D[1] += B < 2 ? S[i].Linea : 0.0;
			Tallest = FMath::Max(Tallest, S[i].HeightCm);
			Sea += S[i].bWater ? 1.0 / (Num * Seeds) : 0.0; Sand += S[i].Linea / (Num * Seeds);
		}
		SeaN += W[0] / N[0] / Seeds; SeaS += W[1] / N[1] / Seeds; SeaMid += W[2] / N[2] / Seeds; SandMid += D[0] / N[2] / Seeds; SandPole += D[1] / (N[0] + N[1]) / Seeds;
	}
	AddInfo(FString::Printf(TEXT("%d Titans: %.1f%% sea, %.1f%% sand; past 50 degrees north %.0f%% sea, south %.0f%%, within 30 of the equator %.2f%%; sand there %.0f%%, past 50 degrees %.2f%%; the highest ground %.1f km"),
		Seeds, 100.0 * Sea, 100.0 * Sand, 100.0 * SeaN, 100.0 * SeaS, 100.0 * SeaMid, 100.0 * SandMid, 100.0 * SandPole, Tallest / 1.0e5));
	TestEqual(TEXT("each a Titan: its rain and seas methane, liquid at every latitude, its rock ice"), Bad, 0);
	TestTrue(TEXT("its seas toward its poles, most of them in the north, hardly any about the equator"), SeaN > 0.08 && SeaN > 1.5 * SeaS && SeaMid < 0.01 && Sea > 0.01 && Sea < 0.1);
	TestTrue(TEXT("its sand about its equator alone"), SandMid > 0.2 && SandPole < 0.002);
	TestTrue(TEXT("all but flat: no ground over 5 km"), Tallest < 5.0e5);

	// ---- its dunes: ridges along the parallels, some 1 to 4 km apart and tens of metres high at the least, and no step in them ----
	const FPlanetTerrainParams P = APlanetBody::ParamsForCheck(EPlanetArchetype::Moon, 2575.0, 1, INDEX_NONE, true);
	FPlanetTerrainParams None = P;
	None.Dunes = 0.f;
	TArray<double> Apart, High, Along;
	int32 Jumps = 0;
	for (int32 i = 0; i < 40000 && Apart.Num() < 40; ++i)
	{
		const FVector C = Fib((int32)(((int64)i * 7919LL) % 40000), 40000);
		if (FMath::Abs(C.Z) > 0.4 || SlonkTerrain::SampleStructure(P, C, 2.0e6).Linea < 0.55f) { continue; }
		const FVector East = FVector::CrossProduct(FVector::ZAxisVector, C).GetSafeNormal(), North = FVector::CrossProduct(C, East);
		constexpr int32 M = 800;
		TArray<double> H, E;
		H.SetNumUninitialized(M); E.SetNumUninitialized(M);
		ParallelFor(M, [&](int32 k)
		{
			const FVector A = (C + North * ((k - M / 2) * 5.0e3 / P.RadiusCm)).GetSafeNormal(), B = (C + East * ((k - M / 2) * 5.0e3 / P.RadiusCm)).GetSafeNormal();
			H[k] = SlonkTerrain::SampleStructureHeightCm(P, A, 2.0e4) - SlonkTerrain::SampleStructureHeightCm(None, A, 2.0e4);
			E[k] = SlonkTerrain::SampleStructureHeightCm(P, B, 2.0e4) - SlonkTerrain::SampleStructureHeightCm(None, B, 2.0e4);
		});
		double Hi = 0.0, SdN = 0.0, SdE = 0.0;
		int32 Crests = 0;
		for (int32 k = 1; k + 1 < M; ++k)
		{
			Hi = FMath::Max(Hi, H[k]);
			Crests += H[k] > 1.5e3 && H[k] >= H[k - 1] && H[k] > H[k + 1] ? 1 : 0;
			SdN += FMath::Abs(H[k + 1] - H[k]); SdE += FMath::Abs(E[k + 1] - E[k]);
			Jumps += FMath::Abs(H[k + 1] - 2.0 * H[k] + H[k - 1]) > 1.5e3 ? 1 : 0;
		}
		if (Crests < 3) { continue; }
		Apart.Add(M * 0.05 / Crests); High.Add(Hi / 100.0); Along.Add(SdN / FMath::Max(SdE, 1.0));
	}
	if (TestTrue(TEXT("dune seas to look at"), Apart.Num() >= 30))
	{
		Apart.Sort(); High.Sort(); Along.Sort();
		const int32 K = Apart.Num() / 2;
		AddInfo(FString::Printf(TEXT("its dunes at %d places: %.1f km apart (the middle one), %.0f m high, the ground rising and falling %.0f times as much across them as along; %d breaks"), Apart.Num(), Apart[K], High[K], Along[K], Jumps));
		TestTrue(TEXT("ridges 1 to 4 km apart, 50 to 200 m high, lying along the parallels"), Apart[K] > 1.0 && Apart[K] < 4.0 && High[K] > 50.0 && High[K] < 200.0 && Along[K] > 4.0);
		TestEqual(TEXT("no step in them"), Jumps, 0);
	}
	// ---- and no step anywhere in what is a Titan's own (its dunes and their belt's edge, its pits, how its land lies by latitude): along
	// lines north and south across the whole of eight of them, the ground with those settings less the ground without them ----
	{
		std::atomic<int32> Steps = 0;
		double Worst = 0.0;
		FVector WorstAt = FVector::ZeroVector;
		FCriticalSection Mutex;
		for (int32 Seed = 0; Seed < 8; ++Seed)
		{
			// (Without the tablelands, whose cliffs and beds stand in steps of their own on any world, nor its few craters, whose edges may.)
			FPlanetTerrainParams A = APlanetBody::ParamsForCheck(EPlanetArchetype::Moon, 2575.0, 40 + Seed, INDEX_NONE, true);
			A.Canyons = 0.f; A.Strata = 0.f; A.Mountains = 0.f; A.Craters = 0.f;
			constexpr int32 Lines = 24, Places = 20000;
			ParallelFor(Lines, [&](int32 l)
			{
				const double Lon = UE_DOUBLE_TWO_PI * (l + 0.37 * Seed) / Lines;
				const auto H = [&](double Lat) { return SlonkTerrain::SampleStructureHeightCm(A, FVector(FMath::Cos(Lat) * FMath::Cos(Lon), FMath::Cos(Lat) * FMath::Sin(Lon), FMath::Sin(Lat)), 4.0e4); };
				double H0 = H(-1.57), H1 = H(-1.57 + 3.14 / Places);
				for (int32 k = 2; k <= Places; ++k)
				{
					const double H2 = H(-1.57 + 3.14 * k / Places);
					// (Where the ground turns sharply over 400 m, the step in it, if there is one, is found by halving.)
					if (FMath::Abs(H2 - 2.0 * H1 + H0) > 1.5e3)
					{
						double Lo = -1.57 + 3.14 * (k - 2) / Places, Hi = -1.57 + 3.14 * k / Places, Hl = H0, Hh = H2;
						for (int32 b = 0; b < 30; ++b) { const double Mid = 0.5 * (Lo + Hi), Hm = H(Mid); if (FMath::Abs(Hm - Hl) > FMath::Abs(Hh - Hm)) { Hi = Mid; Hh = Hm; } else { Lo = Mid; Hl = Hm; } }
						if (FMath::Abs(Hh - Hl) > 100.0)
						{
							++Steps;
							FScopeLock Lock(&Mutex);
							if (FMath::Abs(Hh - Hl) > Worst) { Worst = FMath::Abs(Hh - Hl); WorstAt = FVector(A.Seed.X, Lo, Lon); }
						}
					}
					H0 = H1; H1 = H2;
				}
			});
		}
		AddInfo(FString::Printf(TEXT("steps over 1 m along 192 lines from pole to pole: %d (the greatest %.1f m; seed %.3f, latitude %.6f, longitude %.6f)"), Steps.load(), Worst / 100.0, WorstAt.X, WorstAt.Y, WorstAt.Z));
		TestEqual(TEXT("no step in the ground of eight Titans from pole to pole"), Steps.load(), 0);
	}
	// ---- and where its settings begin and end by latitude, both sides of the parallel all round it, on 200 of them: a cut along one, which
	// one world in thirty had by the dunes' belt, is seen at once so, and a line from pole to pole seldom meets it ----
	{
		std::atomic<int32> Cuts = 0;
		std::atomic<int32> Belts = 0;
		ParallelFor(200, [&](int32 Seed)
		{
			FPlanetTerrainParams A = P;
			A.Seed = FVector(SlonkTitanTest::Fib(Seed, 200) * 61.0) + FVector(3.7 * Seed, 1.3 * Seed, 0.0);
			for (const double Z : { -0.86, -0.84, -0.76, -0.72, -0.71, -0.7, -0.56, -0.4, 0.4, 0.56, 0.7, 0.71, 0.72, 0.76, 0.84, 0.86 })
			{
				const double Rxy = FMath::Sqrt(1.0 - Z * Z), Off = 1.0e-9;
				for (int32 i = 0; i < 1500; ++i)
				{
					const double Lon = UE_DOUBLE_TWO_PI * i / 1500.0;
					const auto At = [&](double Zz) { return SlonkTerrain::SampleStructure(A, FVector(Rxy * FMath::Cos(Lon), Rxy * FMath::Sin(Lon), Zz).GetSafeNormal(), 2.0e4); };
					const FPlanetTerrainSample Below = At(Z - Off), Over = At(Z + Off);
					Belts += FMath::Abs(Z) > 0.55 && Below.Linea > 0.f ? 1 : 0;
					Cuts += FMath::Abs(Over.HeightCm - Below.HeightCm) > 20.0 || FMath::Abs(Over.Linea - Below.Linea) > 0.01f ? 1 : 0;
				}
			}
		});
		AddInfo(FString::Printf(TEXT("both sides of 16 parallels on 200 Titans: %d cuts; sand past 33 degrees at %d places"), Cuts.load(), Belts.load()));
		TestTrue(TEXT("no cut along a parallel, and sand by some of them to be cut"), Cuts == 0 && Belts > 100);
	}
	// ---- the ground no higher or lower on the whole on a coarser level, dunes and all ----
	double Worst = 0.0;
	for (double Cm = 500.0; Cm < 1.0e6; Cm *= 4.0)
	{
		constexpr int32 Nm = 6000;
		TArray<double> D;
		D.SetNumUninitialized(Nm);
		ParallelFor(Nm, [&](int32 i) { const FVector X = Fib(i, Nm); D[i] = SlonkTerrain::Sample(P, X, 2.0 * Cm).HeightCm - SlonkTerrain::Sample(P, X, 4.0 * Cm).HeightCm; });
		double Mean = 0.0;
		for (const double X : D) { Mean += X / Nm; }
		Worst = FMath::Max(Worst, FMath::Abs(Mean) / Cm);
	}
	TestTrue(FString::Printf(TEXT("the ground neither rises nor sinks as it is neared (%.3f of a cell at the most)"), Worst), Worst < 0.1);
	// ---- its rain: showers under the same sky all over it, seldom about its equator and often toward its poles, and as hard where they fall ----
	{
		SlonkPrecip::FPrecipInput In;
		In.Solvent = ESolvent::Methane; In.GravityCmS2 = 237.0; In.TempN = 0.61; In.RadiusCm = P.RadiusCm; In.Seed = 7;
		In.Sky.Cover = 1.f; In.Sky.Sheet = 0.f; In.Sky.Masses = 0.56f; In.Sky.Cells = 0.56f;
		constexpr int32 NumR = 200000;
		int32 Places[2] = { 0 }, Wet[2] = { 0 };
		double Hard[2] = { 0.0 };
		for (int32 i = 0; i < NumR; ++i)
		{
			In.Dir = Fib(i, NumR); In.TimeSec = i % 40 * 900.0;
			const double Z = FMath::Abs(In.Dir.Z);
			if (Z > 0.3 && Z < 0.86) { continue; }
			In.Often = (float)FMath::Square(SlonkTerrain::RainShareAt(P, In.Dir));
			const SlonkPrecip::FPrecip F = SlonkPrecip::PrecipFor(In);
			const int32 B = Z >= 0.86 ? 1 : 0;
			++Places[B]; Wet[B] += F.MmPerHour > 0.f ? 1 : 0; Hard[B] += F.MmPerHour;
		}
		const double Mid = 100.0 * Wet[0] / Places[0], Pole = 100.0 * Wet[1] / Places[1], HardMid = Hard[0] / FMath::Max(Wet[0], 1), HardPole = Hard[1] / FMath::Max(Wet[1], 1);
		AddInfo(FString::Printf(TEXT("under one sky it rains %.2f%% of the time about the equator, %.1f mm an hour, and %.0f%% past 60 degrees, %.1f mm"), Mid, HardMid, Pole, HardPole));
		TestTrue(TEXT("showers now and then about its equator, often at its poles, as hard in both"), Mid > 0.02 && Mid < 0.1 * Pole && Pole > 5.0 && HardMid >= HardPole);
	}
	// ---- the lakes its rain leaves: toward its poles, for the equator's air dries what stands there ----
	{
		// (Cells of 8 km, twice the game's, for time: they see half its lakes, which are small. In the game's own some 1.3 to 1.9% of the land
		// past 57 degrees is under one.)
		constexpr int32 N = 512;
		FPlanetTerrainParams Q = P;
		const TSharedRef<FLandModel, ESPMode::ThreadSafe> M = SlonkLand::Build(Q, N);
		SlonkLand::Erode(*M, Q, FErosionSettings::For(1024));
		Q.Land = M;
		constexpr int32 Num2 = 400000;
		std::atomic<int32> Land[2] = { 0, 0 }, Lakes[2] = { 0, 0 }, Pans[2] = { 0, 0 };
		ParallelFor(Num2, [&](int32 i)
		{
			SlonkLand::FNoDetailTiles NoTiles;
			const FVector D = Fib(i, Num2);
			const double Z = FMath::Abs(D.Z);
			if (Z > 0.5 && Z < 0.77) { return; }
			const FPlanetTerrainSample A = SlonkTerrain::SampleStructure(Q, D, 2.0e4);
			if (A.bWater && !A.bLakeWater) { return; }
			const int32 B = Z >= 0.77 ? 1 : 0;
			++Land[B]; Lakes[B] += A.bLakeWater ? 1 : 0; Pans[B] += A.Salt > 0.5f ? 1 : 0;
		});
		const double Mid = 100.0 * Lakes[0] / FMath::Max(Land[0].load(), 1), Pole = 100.0 * Lakes[1] / FMath::Max(Land[1].load(), 1);
		AddInfo(FString::Printf(TEXT("its lakes: %.2f%% of the land within 30 degrees of the equator, %.2f%% past 50; dry basins %.2f%% and %.2f%%"), Mid, Pole, 100.0 * Pans[0] / FMath::Max(Land[0].load(), 1), 100.0 * Pans[1] / FMath::Max(Land[1].load(), 1)));
		// ---- its hills, where its rain has shaped them: rugged, their slopes often some 30 degrees and their ribs a couple of hundred metres
		// over the channels between, as Huygens saw; without the setting they are long and smooth ----
		TArray<FVector> Hills;
		for (int32 i = 0; i < 4000 && Hills.Num() < 5; ++i)
		{
			SlonkLand::FNoDetailTiles NoTiles;
			const FVector D = Fib((int32)(((int64)i * 1597LL + 11) % 4000), 4000);
			const FPlanetTerrainSample A = SlonkTerrain::SampleStructure(Q, D, 5.0e5);
			if (FMath::Abs(D.Z) < 0.6 && !A.bWater && A.Mountain > 0.25f * Q.MountainHeight && A.Table < 0.02f) { Hills.Add(D); }
		}
		double Steep[2] = { 0.0 }, HighM[2] = { 0.0 }, Sheer[2] = { 0.0 };
		for (int32 w = 0; w < 2 && TestTrue(TEXT("hills to look at"), Hills.Num() == 5); ++w)
		{
			FPlanetTerrainParams Qw = Q;
			Qw.Rugged = w == 0 ? 0.f : Q.Rugged;
			Qw.Detail = MakeShared<FLandDetailTiles, ESPMode::ThreadSafe>(Qw, 64, FLandDetailTiles::EKind::Shaped);
			TArray<double> Tall;
			int32 Looked = 0;
			for (const FVector& D : Hills)
			{
				constexpr int32 S = 336, Km = 84;
				constexpr double Cm = 1.2e3;
				const FVector E = FVector::CrossProduct(FVector::ZAxisVector, D).GetSafeNormal(), Nn = FVector::CrossProduct(D, E);
				TArray<double> H;
				H.SetNumUninitialized(S * S);
				ParallelFor(S, [&](int32 j)
				{
					SlonkLand::FWaitForDetailTiles Wait;
					for (int32 i = 0; i < S; ++i) { H[j * S + i] = SlonkTerrain::Sample(Qw, (D + (E * ((i - S / 2) * Cm) + Nn * ((j - S / 2) * Cm)) / Qw.RadiusCm).GetSafeNormal(), 2.0 * Cm).HeightCm; }
				});
				for (int32 j = 4; j < S - 4; j += 2)
				{
					for (int32 i = 4; i < S - 4; i += 2)
					{
						const double Wide = FMath::Sqrt(FMath::Square(H[j * S + i + 2] - H[j * S + i - 2]) + FMath::Square(H[(j + 2) * S + i] - H[(j - 2) * S + i])) / (4.0 * Cm);
						const double Near = FMath::Sqrt(FMath::Square(H[j * S + i + 1] - H[j * S + i]) + FMath::Square(H[(j + 1) * S + i] - H[j * S + i])) / Cm;
						++Looked; Steep[w] += Wide > 0.577 ? 1.0 : 0.0; Sheer[w] += Near > 1.73 ? 1.0 : 0.0;
					}
				}
				for (int32 j = 0; j + Km <= S; j += Km) { for (int32 i = 0; i + Km <= S; i += Km) { double Lo = 1.0e30, Hi = -1.0e30; for (int32 k = 0; k < Km * Km; ++k) { const double V = H[(j + k / Km) * S + i + k % Km]; Lo = FMath::Min(Lo, V); Hi = FMath::Max(Hi, V); } Tall.Add((Hi - Lo) / 100.0); } }
			}
			Tall.Sort();
			Steep[w] *= 100.0 / Looked; Sheer[w] *= 100.0 / Looked; HighM[w] = Tall[Tall.Num() / 2];
		}
		AddInfo(FString::Printf(TEXT("its hills: %.1f%% of their ground steeper than 30 degrees (%.1f%% if not rugged), %.0f m from the lowest to the highest within a kilometre (%.0f), %.2f%% steeper than 60 from one place to the next, 12 m on (%.2f%%)"), Steep[1], Steep[0], HighM[1], HighM[0], Sheer[1], Sheer[0]));
		TestTrue(TEXT("its hills rugged: a good share of them steeper than 30 degrees, and 150 to 450 m high within a kilometre"), Steep[1] > 6.0 && Steep[1] > 4.0 * Steep[0] && HighM[1] > 150.0 && HighM[1] < 450.0);
		TestTrue(TEXT("and no walls for it"), Sheer[1] < 0.5);
		// (Nor any of it cut under the sea, nor standing otherwise from further off: by the sea's shore, and level against level.)
		{
			FPlanetTerrainParams Qs = Q;
			Qs.Detail = MakeShared<FLandDetailTiles, ESPMode::ThreadSafe>(Qs, 64, FLandDetailTiles::EKind::Shaped);
			FPlanetTerrainParams Smooth = Q;
			Smooth.Rugged = 0.f;
			Smooth.Detail = MakeShared<FLandDetailTiles, ESPMode::ThreadSafe>(Smooth, 64, FLandDetailTiles::EKind::Shaped);
			std::atomic<int32> Drowned = 0, Shore = 0;
			TArray<FVector> Coast;
			for (int32 i = 0; i < 60000 && Coast.Num() < 60; ++i)
			{
				SlonkLand::FNoDetailTiles NoTiles;
				const FVector D = Fib((int32)(((int64)i * 7919LL) % 60000), 60000);
				const double Hc = SlonkTerrain::SampleStructure(Q, D, 5.0e5).HeightCm;
				if (Hc > 100.0 && Hc < 8.0e3 && FMath::Abs(D.Z) > 0.7) { Coast.Add(D); }
			}
			ParallelFor(Coast.Num(), [&](int32 c)
			{
				SlonkLand::FWaitForDetailTiles Wait;
				const FVector D = Coast[c], E = FVector::CrossProduct(FVector::XAxisVector, D).GetSafeNormal(), Nn = FVector::CrossProduct(D, E);
				for (int32 i = 0; i < 900; ++i)
				{
					const FVector At = (D + (E * ((i % 30 - 15) * 1.0e4) + Nn * ((i / 30 - 15) * 1.0e4)) / Q.RadiusCm).GetSafeNormal();
					if (SlonkTerrain::SampleStructureHeightCm(Smooth, At, 2.0e4) <= 1.0) { continue; }
					const double Hq = SlonkTerrain::SampleStructureHeightCm(Qs, At, 2.0e4);
					++Shore; Drowned += Hq <= 0.0 ? 1 : 0;
				}
			});
			// (What the ground moves by as its chunks split, over how high its hills are: no more, for that, than smooth ones move.)
			double Moves[2][3] = {};
			const double Wl[4] = { 5.0e3, 5.5e4, 7.0e4, 2.5e5 };
			for (int32 w = 0; w < 2; ++w)
			{
				const FPlanetTerrainParams& Pw = w == 0 ? Smooth : Qs;
				for (const FVector& D : Hills)
				{
					SlonkLand::FWaitForDetailTiles Wait;
					const FVector E = FVector::CrossProduct(FVector::ZAxisVector, D).GetSafeNormal(), Nn = FVector::CrossProduct(D, E);
					for (int32 i = 0; i < 1600; ++i)
					{
						const FVector At = (D + (E * ((i % 40 - 20) * 1.0e4) + Nn * ((i / 40 - 20) * 1.0e4)) / Q.RadiusCm).GetSafeNormal();
						double Was = SlonkTerrain::SampleStructureHeightCm(Pw, At, Wl[0]);
						for (int32 l = 0; l < 3; ++l) { const double Now = SlonkTerrain::SampleStructureHeightCm(Pw, At, Wl[l + 1]); Moves[w][l] += FMath::Square(Now - Was) / (1600.0 * Hills.Num()); Was = Now; }
					}
				}
				for (int32 l = 0; l < 3; ++l) { Moves[w][l] = FMath::Sqrt(Moves[w][l]) / 100.0; }
			}
			AddInfo(FString::Printf(TEXT("its gullies: %d of %d places by its seas cut under them; its hills move by %.0f, %.0f and %.0f m as they are asked for finer, from 2.5 km waves to 700, 550 and 50 m (smooth ones, %.0f m high for its %.0f: %.0f, %.0f and %.0f)"),
				Drowned.load(), Shore.load(), Moves[1][2], Moves[1][1], Moves[1][0], HighM[0], HighM[1], Moves[0][2], Moves[0][1], Moves[0][0]));
			TestTrue(TEXT("its gullies cut no dry ground under its seas"), Shore > 5000 && Drowned == 0);
			for (int32 l = 0; l < 3; ++l) { TestTrue(FString::Printf(TEXT("its hills move no more for their height than smooth ones, level %d"), l), Moves[1][l] / HighM[1] < 1.3 * Moves[0][l] / HighM[0]); }
		}
		// ---- the land about read by every second point, where its valleys lie too near one another for every fourth (cells of 800 m, against
		// valleys 7.9 km apart: as the game's 400 m cells stand to its Titan's 4 km): the same land, near enough, as by every point ----
		{
			TArray<double> Between;
			int64 Cells = 0, WaterOff = 0, Water = 0;
			for (const FVector& D : Hills)
			{
				int32 F = 0;
				double U = 0.0, V = 0.0;
				SlonkTerrain::FaceUV(D, F, U, V);
				const double NodeU = 8.0e4 / Q.RadiusCm / (UE_DOUBLE_PI * 0.25);
				const int32 X = FMath::FloorToInt32((U + 1.0) / NodeU - 0.5) - 80, Y = FMath::FloorToInt32((V + 1.0) / NodeU - 0.5) - 80;
				FLandGrounds A(Q, 8.0e4), B(Q, 8.0e4);
				FLandShapeTune All = B.GetTune();
				All.bReadAll = true;
				B.SetTune(All);
				TArray<float> Ha, Hb;
				TArray<uint8> Sa, Sb;
				A.Shape(F, X, Y, 160, Ha, Sa);
				B.Shape(F, X, Y, 160, Hb, Sb);
				for (int32 k = 0; k < Ha.Num(); ++k) { ++Cells; Water += Sb[k] ? 0 : 1; WaterOff += Sa[k] != Sb[k] ? 1 : 0; Between.Add(FMath::Abs((double)Ha[k] - (double)Hb[k]) / 100.0); }
			}
			Between.Sort();
			AddInfo(FString::Printf(TEXT("the land about read by every second point against every one: %.1f m apart at the middle place, %.0f m at the 95th of 100; %lld of %lld cells water in one alone (%lld water)"), Between[Between.Num() / 2], Between[Between.Num() * 95 / 100], WaterOff, Cells, Water));
			TestTrue(TEXT("the land as by every point read, near enough"), Between[Between.Num() / 2] < 5.0 && Between[Between.Num() * 95 / 100] < 60.0 && WaterOff * 1000 <= Cells);
			// (And some of it otherwise: were every point read both ways, this would hold nothing.)
			TestTrue(TEXT("and read otherwise"), Between.Last() > 0.1);
		}
		TestTrue(TEXT("its lakes toward its poles"), M->bAnyDelta && Pole > 0.4 && Mid < 0.05 * Pole);
	}
	return true;
}

#endif
