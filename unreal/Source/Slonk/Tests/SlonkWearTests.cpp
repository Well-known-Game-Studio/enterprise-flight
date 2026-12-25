// What has worn a world without rain (not FPlanetTerrainParams::bRained): impacts and lava, and not water.
#include "Misc/AutomationTest.h"
#include "Async/ParallelFor.h"
#include <atomic>
#include "../PlanetBody.h"
#include "../PlanetTerrain.h"
#include "../PlanetTerrainComponent.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace SlonkWearTest
{
	/** The worlds without rain, as the game makes them (APlanetBody's own look and terrain), at a size of each's own. */
	const TCHAR* const Dry[] = { TEXT("rocky moon"), TEXT("icy moon"), TEXT("lava moon"), TEXT("mars"), TEXT("venus"), TEXT("lava world") };
	FPlanetTerrainParams World(const TCHAR* Kind, int32 Seed = 1)
	{
		const FString K(Kind);
		if (K == TEXT("rocky moon")) { return APlanetBody::ParamsForCheck(EPlanetArchetype::Moon, 1737.0, Seed, (int32)EMoonKind::Rocky); }
		if (K == TEXT("icy moon")) { return APlanetBody::ParamsForCheck(EPlanetArchetype::Moon, 1560.0, Seed, (int32)EMoonKind::Icy); }
		if (K == TEXT("lava moon")) { return APlanetBody::ParamsForCheck(EPlanetArchetype::Moon, 1820.0, Seed, (int32)EMoonKind::Lava); }
		if (K == TEXT("hazy moon")) { return APlanetBody::ParamsForCheck(EPlanetArchetype::Moon, 2575.0, Seed, (int32)EMoonKind::Rocky, true); }
		if (K == TEXT("mars")) { return APlanetBody::ParamsForCheck(EPlanetArchetype::Mars, 3390.0, Seed); }
		if (K == TEXT("venus")) { return APlanetBody::ParamsForCheck(EPlanetArchetype::Venus, 6052.0, Seed); }
		return APlanetBody::ParamsForCheck(EPlanetArchetype::Lava, 7000.0, Seed);
	}
	FVector Fib(int32 i, int32 N)
	{
		const double Z = 1.0 - 2.0 * (i + 0.5) / N, Rxy = FMath::Sqrt(FMath::Max(0.0, 1.0 - Z * Z)), Phi = i * 2.399963229728653;
		return FVector(Rxy * FMath::Cos(Phi), Rxy * FMath::Sin(Phi), Z);
	}
	/** A square of ground about a direction, S points a side and so far apart, cm: its heights by the field, both stages. */
	TArray<double> Square(const FPlanetTerrainParams& P, const FVector& At, int32 S, double Cm, double Wl)
	{
		const FVector E = FVector::CrossProduct(FMath::Abs(At.Z) < 0.9 ? FVector::ZAxisVector : FVector::XAxisVector, At).GetSafeNormal(), N = FVector::CrossProduct(At, E);
		TArray<double> H;
		H.SetNumUninitialized(S * S);
		ParallelFor(S, [&](int32 j)
		{
			for (int32 i = 0; i < S; ++i) { H[j * S + i] = SlonkTerrain::Sample(P, (At + (E * ((i - 0.5 * S) * Cm) + N * ((j - 0.5 * S) * Cm)) / P.RadiusCm).GetSafeNormal(), Wl).HeightCm; }
		});
		return H;
	}
	/** How much rougher a square is across the way it falls than down it: the mean square of how far the ground a step off to both
	 *  sides stands over or under it, across over down, the way it falls taken over nine steps each way. Water runs down a slope and
	 *  cuts furrows down it, so ground it has worn is several times rougher across; what falls from the sky knows no way down. */
	double Furrowed(const TArray<double>& H, int32 S)
	{
		constexpr int32 Wide = 9;
		// (The sums from the corner, for the means about each place.)
		TArray<double> Sum;
		Sum.SetNumZeroed((S + 1) * (S + 1));
		for (int32 j = 0; j < S; ++j) { double Row = 0.0; for (int32 i = 0; i < S; ++i) { Row += H[j * S + i] - H[0]; Sum[(j + 1) * (S + 1) + i + 1] = Sum[j * (S + 1) + i + 1] + Row; } }
		const auto Mean = [&](int32 I0, int32 J0, int32 I1, int32 J1) { return (Sum[J1 * (S + 1) + I1] - Sum[J0 * (S + 1) + I1] - Sum[J1 * (S + 1) + I0] + Sum[J0 * (S + 1) + I0]) / ((I1 - I0) * (J1 - J0)); };
		const auto At = [&](double X, double Y) { const int32 I = FMath::FloorToInt32(X), J = FMath::FloorToInt32(Y); const double Fx = X - I, Fy = Y - J; return FMath::Lerp(FMath::Lerp(H[J * S + I], H[J * S + I + 1], Fx), FMath::Lerp(H[(J + 1) * S + I], H[(J + 1) * S + I + 1], Fx), Fy); };
		double Across = 0.0, Down = 0.0;
		for (int32 j = Wide + 3; j < S - Wide - 3; ++j)
		{
			for (int32 i = Wide + 3; i < S - Wide - 3; ++i)
			{
				const FVector2D G = FVector2D(Mean(i + 1, j - Wide, i + 1 + Wide, j + 1 + Wide) - Mean(i - Wide, j - Wide, i, j + 1 + Wide), Mean(i - Wide, j + 1, i + 1 + Wide, j + 1 + Wide) - Mean(i - Wide, j - Wide, i + 1 + Wide, j)).GetSafeNormal();
				const double C = 2.0 * H[j * S + i];
				Down += FMath::Square(At(i + 2.0 * G.X, j + 2.0 * G.Y) + At(i - 2.0 * G.X, j - 2.0 * G.Y) - C);
				Across += FMath::Square(At(i - 2.0 * G.Y, j + 2.0 * G.X) + At(i + 2.0 * G.Y, j - 2.0 * G.X) - C);
			}
		}
		return Across / FMath::Max(Down, 1.0e-9);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkTerrainWearTest, "Slonk.Terrain.Wear", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FSlonkTerrainWearTest::RunTest(const FString& Parameters)
{
	using namespace SlonkWearTest;
	// ---- what the game makes of each kind of world: no rain on any of these, whatever is rolled for them, no river's canyons on a Venus
	// or a lava world, and no water's ice at the poles but on a Mars and an icy moon; an Earth's kind, and a moon with air, rained on ----
	{
		int32 Capped = 0;
		for (int32 Seed = 0; Seed < 24; ++Seed)
		{
			for (const TCHAR* Kind : Dry)
			{
				const FPlanetTerrainParams P = World(Kind, Seed);
				const FString K(Kind);
				const bool bMay = K == TEXT("mars") || K == TEXT("icy moon");
				if (P.bRained) { AddError(FString::Printf(TEXT("%s, seed %d: worn by rain"), Kind, Seed)); }
				if (!bMay && P.IceCapStart < 1.5f) { AddError(FString::Printf(TEXT("%s, seed %d: ice at its poles"), Kind, Seed)); }
				if ((K == TEXT("venus") || K == TEXT("lava world") || K.EndsWith(TEXT("moon"))) && P.Canyons > 0.f) { AddError(FString::Printf(TEXT("%s, seed %d: a river's canyons"), Kind, Seed)); }
				const double Beds = SlonkTerrain::BedsOf(P);
				if (K.EndsWith(TEXT("moon")) ? Beds > 0.001 : K == TEXT("mars") ? Beds < 1.0 : Beds > 0.3) { AddError(FString::Printf(TEXT("%s, seed %d: its rock in beds by %.2f"), Kind, Seed, Beds)); }
				if (P.bAirless ? SlonkTerrain::DeepestCm(P) <= 0.0 : APlanetBody::SolidRadiusCm(P) != P.RadiusCm) { AddError(FString::Printf(TEXT("%s, seed %d: solid from %.1f km under its radius"), Kind, Seed, (P.RadiusCm - APlanetBody::SolidRadiusCm(P)) / 1.0e5)); }
				if (P.bAirless && P.OceanDepthCm != P.ReliefCm) { AddError(FString::Printf(TEXT("%s, seed %d: its ground under 0 by another scale"), Kind, Seed)); }
				Capped += bMay && P.IceCapStart < 1.5f ? 1 : 0;
			}
			const FPlanetTerrainParams Hazy = World(TEXT("hazy moon"), Seed);
			if (!Hazy.bRained || Hazy.IceCapStart < 1.5f) { AddError(FString::Printf(TEXT("hazy moon, seed %d: rained on %d, ice from %.2f"), Seed, Hazy.bRained ? 1 : 0, Hazy.IceCapStart)); }
			for (const EPlanetArchetype Kind : { EPlanetArchetype::Terrestrial, EPlanetArchetype::Ocean, EPlanetArchetype::Desert, EPlanetArchetype::Ice })
			{
				const FPlanetTerrainParams P = APlanetBody::ParamsForCheck(Kind, 6000.0, Seed);
				if (!P.bRained || SlonkTerrain::BedsOf(P) != 1.0 || APlanetBody::SolidRadiusCm(P) != P.RadiusCm) { AddError(FString::Printf(TEXT("a world of kind %d with rain, seed %d: worn as if none fell"), (int32)Kind, Seed)); }
			}
		}
		TestTrue(TEXT("Mars and some icy moons have ice at their poles"), Capped > 24);
	}
	// ---- a moon's highlands: no water has ever run there, so nothing on them runs down their slopes: they are as rough down them as
	// across. With an Earth's ranges and gullies, as they had, they were furrowed ----
	const FPlanetTerrainParams Moon = World(TEXT("rocky moon"));
	{
		constexpr int32 S = 160, Num = 24;
		for (const TCHAR* Kind : { TEXT("rocky moon"), TEXT("icy moon"), TEXT("mars"), TEXT("venus"), TEXT("lava world") })
		{
			const FPlanetTerrainParams P = World(Kind);
			FPlanetTerrainParams Rained = P;
			Rained.bRained = true;
			TArray<FVector> High;
			for (int32 i = 0; i < 4000 && High.Num() < Num; ++i)
			{
				const FVector D = Fib((int32)(((int64)i * 1597LL + 11) % 4000), 4000);
				if (SlonkTerrain::MariaAt(P, D) <= 0.0 && SlonkTerrain::SampleStructure(P, D, 1.0e6).Mountain > 0.35f * P.MountainHeight) { High.Add(D); }
			}
			if (!TestTrue(FString::Printf(TEXT("%s: highlands to look at (%d)"), Kind, High.Num()), High.Num() == Num)) { continue; }
			FString Row;
			double Most = 0.0, MostWas = 0.0;
			for (const double Cm : { 5.0e2, 2.0e3, 8.0e3, 3.2e4, 1.28e5 })
			{
				// (The middle one of the places, so one crater's wall does not speak for all.)
				TArray<double> Now, Was;
				for (const FVector& D : High) { Now.Add(Furrowed(Square(P, D, S, Cm, 2.0 * Cm), S)); Was.Add(Furrowed(Square(Rained, D, S, Cm, 2.0 * Cm), S)); }
				Now.Sort(); Was.Sort();
				Row += FString::Printf(TEXT(" %.0f m %.2f (%.2f);"), Cm / 100.0, Now[Num / 2], Was[Num / 2]);
				Most = FMath::Max(Most, Now[Num / 2]); MostWas = FMath::Max(MostWas, Was[Num / 2]);
			}
			AddInfo(FString::Printf(TEXT("%s's highlands, how much rougher across the slope than down it (and with an Earth's ranges and gullies), by the points' distance:%s"), Kind, *Row));
			TestTrue(FString::Printf(TEXT("%s: no furrows down its slopes (at the most %.2f times rougher across)"), Kind, Most), Most < 1.3);
			TestTrue(FString::Printf(TEXT("%s: which rain's gullies would show as (%.2f times)"), Kind, MostWas), MostWas > 2.0);
		}
	}
	// ---- its craters: of every size, each a bowl as deep for its width as one is; a Mars's thin air lets nothing through that leaves
	// one under 30 m, a Venus's under 3 km ----
	const auto Bowls = [this](const TCHAR* Kind, double Dcm, double& OutDeep)
	{
		// (What they add alone: the same world with and without; a point every tenth of the width looked for.)
		const FPlanetTerrainParams P = World(Kind);
		FPlanetTerrainParams None = P;
		None.Craters = 0.f;
		constexpr int32 S = 200;
		const double Cm = Dcm / 10.0;
		TArray<double> Deep;
		for (int32 q = 0; q < 4; ++q)
		{
			FVector D = Fib(q * 37 + 5, 200);
			for (int32 t = 0; t < 200 && SlonkTerrain::MariaAt(P, D) > 0.0; ++t) { D = Fib((q * 37 + 5 + t * 13) % 200, 200); }
			TArray<double> H = Square(P, D, S, Cm, 2.0 * Cm);
			const TArray<double> Hn = Square(None, D, S, Cm, 2.0 * Cm);
			for (int32 k = 0; k < S * S; ++k) { H[k] -= Hn[k]; }
			for (int32 j = 12; j < S - 12; ++j)
			{
				for (int32 i = 12; i < S - 12; ++i)
				{
					const double C = H[j * S + i];
					bool bLow = true;
					for (int32 b = -4; b <= 4 && bLow; ++b) { for (int32 a = -4; a <= 4 && bLow; ++a) { bLow = H[(j + b) * S + i + a] >= C; } }
					if (!bLow) { continue; }
					// (Its rim about: the least of the tops along eight ways out to its width.)
					double Rim = TNumericLimits<double>::Max();
					for (int32 w = 0; w < 8; ++w)
					{
						double Top = C;
						for (int32 r = 2; r <= 10; ++r) { Top = FMath::Max(Top, H[(j + FMath::RoundToInt32(r * FMath::Sin(w * UE_DOUBLE_PI / 4.0))) * S + i + FMath::RoundToInt32(r * FMath::Cos(w * UE_DOUBLE_PI / 4.0))]); }
						Rim = FMath::Min(Rim, Top);
					}
					const double Depth = (Rim - C) / Dcm;
					if (Depth > 0.03) { Deep.Add(Depth); }
				}
			}
		}
		Deep.Sort();
		// (One in ten deeper: the deepest of all are where one lies in another.)
		OutDeep = Deep.Num() > 0 ? Deep[(int32)(0.9 * Deep.Num())] : 0.0;
		AddInfo(FString::Printf(TEXT("%s: craters some %.0f m across, in four squares of %.1f km: %d with a rim all round over 3 in 100 of that high, one in ten deeper than %.2f of it"), Kind, Dcm / 100.0, S * Cm / 1.0e5, Deep.Num(), OutDeep));
		return Deep.Num();
	};
	double Deep = 0.0;
	for (const double Dcm : { 3.0e3, 3.0e4, 3.0e5, 3.0e6 })
	{
		const int32 Num = Bowls(TEXT("rocky moon"), Dcm, Deep);
		// (A fresh one a fifth as deep as it is wide, a great one less, and most are worn.)
		TestTrue(FString::Printf(TEXT("a moon has craters some %.0f m across, as deep as they are found"), Dcm / 100.0), Num >= 8 && Deep > (Dcm > 1.0e6 ? 0.05 : 0.1) && Deep < (Dcm > 1.0e6 ? 0.12 : 0.26));
	}
	TestTrue(TEXT("a Mars has craters some 300 m across"), Bowls(TEXT("mars"), 3.0e4, Deep) >= 8);
	TestEqual(TEXT("and none some 5 m across"), Bowls(TEXT("mars"), 5.0e2, Deep), 0);
	TestEqual(TEXT("a Venus none some 500 m across"), Bowls(TEXT("venus"), 5.0e4, Deep), 0);
	// ---- a place's ground is what it is whatever was asked of before it (each thread keeps the craters about the last place): a world and
	// two near twins of it, asked of turn about at the same places, as each is by itself, the other way round ----
	{
		FPlanetTerrainParams Of[3] = { Moon, Moon, Moon };
		// (Near enough that a place lies in the same cells of their craters' lattices, and far enough that other ones lie at their surface.)
		Of[1].Seed += FVector(0.6, 0.4, 0.0);
		Of[2].CraterScale *= 1.05f;
		constexpr int32 Num = 600;
		double H[3][Num];
		const auto At = [](int32 i) { return (Fib(i / 20, Num / 20) + FVector(0.0, 0.0, 1.0e-7) * (i % 20)).GetSafeNormal(); };
		for (int32 i = 0; i < Num; ++i) { for (int32 w = 0; w < 3; ++w) { H[w][i] = SlonkTerrain::Sample(Of[w], At(i), 200.0).HeightCm; } }
		int32 Unlike = 0, Same = 0;
		for (int32 w = 0; w < 3; ++w) { for (int32 i = Num - 1; i >= 0; --i) { Unlike += SlonkTerrain::Sample(Of[w], At(i), 200.0).HeightCm != H[w][i] ? 1 : 0; Same += w > 0 && H[w][i] == H[0][i] ? 1 : 0; } }
		TestEqual(TEXT("a place's ground does not go by what was asked of before it"), Unlike, 0);
		TestTrue(FString::Printf(TEXT("the twins not the same world (%d places alike)"), Same), Same < Num);
	}
	// ---- its deepest craters lie under 0, where a sea's level would be: the ground is as low as it is, for whoever stands or flies there,
	// and nothing lies lower than the horizon is lowered by ----
	for (const double Km : { 1737.0, 1200.0, 400.0 })
	{
		const FPlanetTerrainParams P = APlanetBody::ParamsForCheck(EPlanetArchetype::Moon, Km, 2, (int32)EMoonKind::Rocky);
		constexpr int32 Num = 60000;
		TArray<double> H;
		H.SetNumUninitialized(Num);
		ParallelFor(Num, [&](int32 i) { H[i] = SlonkTerrain::SampleStructureHeightCm(P, Fib(i, Num), 1.0e5); });
		int32 Low = 0, Under = 0;
		for (int32 i = 0; i < Num; ++i) { Low = H[i] < H[Low] ? i : Low; Under += H[i] < 0.0 ? 1 : 0; }
		const double Stands = SlonkTerrain::SurfaceHeightCm(P, Fib(Low, Num));
		AddInfo(FString::Printf(TEXT("a rocky moon of %.0f km: %.1f%% of its ground under 0, the lowest %.1f km (one stands at %.1f km there), its horizon lowered by %.1f km"), Km, 100.0 * Under / Num, H[Low] / 1.0e5, Stands / 1.0e5, SlonkTerrain::LowestCm(P) / 1.0e5));
		TestTrue(FString::Printf(TEXT("a moon of %.0f km: its craters' floors under 0, and stood on there"), Km), H[Low] < -1.0e5 && FMath::Abs(Stands - H[Low]) < 5.0e4);
		TestTrue(FString::Printf(TEXT("a moon of %.0f km: the chunks there as low"), Km), FMath::Abs(UPlanetTerrainComponent::CentreHeightOf(P, Fib(Low, Num), 4.0e5) - H[Low]) < 1.0);
	}
	// (And on many of them, of every size and kind without air: what is solid of a world, and its horizon, lie under all its ground.)
	{
		double Least = 1.0;
		FString Where;
		for (int32 q = 0; q < 60; ++q)
		{
			const int32 Kind = q % 5;
			const double Km = 300.0 * FMath::Pow(9.0, (q / 5) / 11.0);
			const FPlanetTerrainParams P = Kind == 4 ? APlanetBody::ParamsForCheck(EPlanetArchetype::Mars, 1.4 * Km, q) : APlanetBody::ParamsForCheck(EPlanetArchetype::Moon, Km, q, (int32)(Kind == 1 ? EMoonKind::Icy : Kind == 3 ? EMoonKind::Lava : EMoonKind::Rocky));
			// (A great moon may have been given air, and with it a sea: no ground of its sinks under that.)
			if (!P.bAirless) { continue; }
			constexpr int32 Num = 12000;
			TArray<double> H;
			H.SetNumUninitialized(Num);
			ParallelFor(Num, [&](int32 i) { H[i] = SlonkTerrain::SampleStructureHeightCm(P, Fib(i, Num), 1.0e5); });
			double Low = 0.0;
			for (const double X : H) { Low = FMath::Min(Low, X); }
			const double Room = 1.0 + Low / FMath::Min(P.RadiusCm - APlanetBody::SolidRadiusCm(P), SlonkTerrain::LowestCm(P));
			if (Room < Least) { Least = Room; Where = FString::Printf(TEXT("kind %d, %.0f km, seed %d, %.1f km under"), Kind, P.RadiusCm / 1.0e5, q, -Low / 1.0e5); }
		}
		AddInfo(FString::Printf(TEXT("60 worlds without air: %.0f%% of the way to where they are solid left under the lowest ground of the one it is least on (%s)"), 100.0 * Least, *Where));
		TestTrue(TEXT("no ground under where its world is solid, nor near it"), Least > 0.1);
	}
	// ---- its volcanoes, on a world lava makes: no taller than its rock holds up, and their flanks of tongues, not of combs ----
	for (const TCHAR* Kind : { TEXT("lava moon"), TEXT("venus"), TEXT("lava world") })
	{
		const FPlanetTerrainParams P = World(Kind);
		FPlanetTerrainParams None = P;
		None.Volcanic = 0.f;
		constexpr int32 Num = 20000, S = 120, Want = 24;
		TArray<double> Up;
		Up.SetNumUninitialized(Num);
		ParallelFor(Num, [&](int32 i) { const FVector D = Fib(i, Num); Up[i] = SlonkTerrain::SampleStructureHeightCm(P, D, 1.0e5) - SlonkTerrain::SampleStructureHeightCm(None, D, 1.0e5); });
		double Tallest = 0.0;
		for (const double X : Up) { Tallest = FMath::Max(Tallest, X); }
		TArray<FVector> Flank;
		for (int32 i = 0; i < Num && Flank.Num() < Want; ++i) { const int32 k = (int32)(((int64)i * 7919LL + 3) % Num); if (Up[k] > 0.15 * Tallest && Up[k] < 0.6 * Tallest) { Flank.Add(Fib(k, Num)); } }
		FString Row;
		double Most = 0.0;
		for (const double Cm : { 3.2e4, 1.28e5, 5.12e5 })
		{
			TArray<double> By;
			for (const FVector& D : Flank) { By.Add(Furrowed(Square(P, D, S, Cm, 2.0 * Cm), S)); }
			By.Sort();
			if (By.Num() == 0) { break; }
			Row += FString::Printf(TEXT(" %.0f m %.2f, one in ten over %.2f;"), Cm / 100.0, By[By.Num() / 2], By[(int32)(0.9 * By.Num())]);
			Most = FMath::Max(Most, By[By.Num() / 2]);
		}
		AddInfo(FString::Printf(TEXT("%s's volcanoes: %.1f km at the tallest; %d places on their flanks, how much rougher across than down, by the points' distance:%s"), Kind, Tallest / 1.0e5, Flank.Num(), *Row));
		TestTrue(FString::Printf(TEXT("%s: volcanoes some kilometres tall, and none its world would not hold up"), Kind), Tallest > 3.0e5 && Tallest < 1.3 * 2.2e6 * 3.39e8 / P.RadiusCm);
		TestTrue(FString::Printf(TEXT("%s: their flanks not combed (%.2f)"), Kind, Most), Flank.Num() == Want && Most < 1.5);
	}
	// ---- and no cliff that nothing made: where a range, a tableland, a crater's skirts or a volcano's foot begin, they begin from
	// nothing (they came in at a thousandth of their height, or were cut off at the edge of what is looked at: up to 580 m sheer at a
	// volcano's foot, 10 m all round a moon's highlands) ----
	for (const TCHAR* Kind : Dry)
	{
		const FPlanetTerrainParams P = World(Kind);
		constexpr int32 Lines = 240, Num = 1500;
		constexpr double Cm = 3000.0;
		std::atomic<int32> Jumps{ 0 };
		FCriticalSection Lock;
		double Most = 0.0;
		FVector MostAt = FVector::ZeroVector;
		ParallelFor(Lines, [&](int32 l)
		{
			const FVector D = Fib(l, Lines), E = FVector::CrossProduct(FVector::ZAxisVector, D).GetSafeNormal();
			const auto At = [&](double X) { return (D + E * (X / P.RadiusCm)).GetSafeNormal(); };
			const auto Read = [&](double X) { return SlonkTerrain::SampleStructure(P, At(X), 2.0 * Cm); };
			TArray<double> H;
			H.SetNumUninitialized(Num + 1);
			for (int32 i = 0; i <= Num; ++i) { H[i] = Read(i * Cm).HeightCm; }
			for (int32 i = 1; i < Num; ++i)
			{
				if (FMath::Abs(H[i + 1] - 2.0 * H[i] + H[i - 1]) < 50.0) { continue; }
				// (Halved down to a hundredth of a millimetre, the half that changes the more each time.)
				double Lo = (i - 1) * Cm, Hi = Lo + 2.0 * Cm, HLo = H[i - 1], HHi = H[i + 1];
				while (Hi - Lo > 1.0e-3)
				{
					const double Mid = 0.5 * (Lo + Hi), Hm = Read(Mid).HeightCm;
					if (FMath::Abs(Hm - HLo) > FMath::Abs(HHi - Hm)) { Hi = Mid; HHi = Hm; } else { Lo = Mid; HLo = Hm; }
				}
				if (FMath::Abs(HHi - HLo) < 50.0) { continue; }
				// (A canyon's walls and its plateau's scarp stand in cliffs, as beds of rock do: in it on both sides, for where it begins
				// there is to be none.)
				const FPlanetTerrainSample A = Read(Lo), B = Read(Hi);
				if (FMath::Min(FMath::Max(A.Wall, A.Canyon), FMath::Max(B.Wall, B.Canyon)) > 0.f) { continue; }
				++Jumps;
				FScopeLock Hold(&Lock);
				if (FMath::Abs(HHi - HLo) > Most) { Most = FMath::Abs(HHi - HLo); MostAt = At(Lo); }
			}
		});
		AddInfo(FString::Printf(TEXT("%s: along %d lines of %.0f km, a jump at %d places off its canyons (%.1f m at the most, dir:%.7f,%.7f,%.7f)"), Kind, Lines, Num * Cm / 1.0e5, Jumps.load(), Most / 100.0, MostAt.X, MostAt.Y, MostAt.Z));
		TestEqual(FString::Printf(TEXT("%s: no cliff where nothing made one"), Kind), Jumps.load(), 0);
	}
	// ---- what a coarser mesh shows of all this, on every such world: the ground no higher or lower on the whole than the finer one's, so it
	// does not rise or sink as one comes nearer; and nothing on it not a number ----
	for (const TCHAR* Kind : Dry)
	{
		const FPlanetTerrainParams P = World(Kind);
		double Worst = 0.0, WorstAt = 0.0;
		bool bFinite = true;
		for (double Cm = 100.0; Cm < 3.0e6; Cm *= 4.0)
		{
			constexpr int32 Num = 4000;
			TArray<double> D;
			D.SetNumUninitialized(Num);
			ParallelFor(Num, [&](int32 i) { const FVector X = Fib(i, Num); D[i] = SlonkTerrain::Sample(P, X, 2.0 * Cm).HeightCm - SlonkTerrain::Sample(P, X, 4.0 * Cm).HeightCm; });
			double Mean = 0.0;
			for (const double X : D) { bFinite &= FMath::IsFinite(X); Mean += X / Num; }
			if (FMath::Abs(Mean) / Cm > Worst) { Worst = FMath::Abs(Mean) / Cm; WorstAt = Cm; }
		}
		AddInfo(FString::Printf(TEXT("%s: from one level to the next the ground moves by %.3f of a cell on the mean at the most (cells of %.0f m)"), Kind, Worst, WorstAt / 100.0));
		TestTrue(FString::Printf(TEXT("%s: heights are numbers"), Kind), bFinite);
		TestTrue(FString::Printf(TEXT("%s: the ground neither rises nor sinks as it is neared"), Kind), Worst < 0.1);
	}
	return true;
}

#endif
