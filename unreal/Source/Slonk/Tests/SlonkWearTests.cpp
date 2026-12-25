// What has worn a world without rain (not FPlanetTerrainParams::bRained): impacts and lava, and not water.
#include "Misc/AutomationTest.h"
#include "Async/ParallelFor.h"
#include <atomic>
#include "../PlanetTerrain.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace SlonkWearTest
{
	/** The worlds without rain, as APlanetBody::MakeTerrainParams sets them, at a size of each's own. */
	FPlanetTerrainParams World(const TCHAR* Kind)
	{
		FPlanetTerrainParams P;
		const FString K(Kind);
		P.Seed = FVector(37.1, 61.7, 12.9);
		P.SnowlineCm = 0.0; P.Moisture = 0.f; P.IceCapStart = 2.f; P.bRained = false;
		if (K.EndsWith(TEXT("moon")))
		{
			P.RadiusCm = 1.737e8; P.bAirless = true; P.Mountains = 0.3f; P.MountainHeight = 0.3f; P.Canyons = 0.f; P.Strata = 0.2f; P.ContinentScale = 3.2f; P.OceanDepthCm = 1.0;
			P.Craters = 1.f; P.Maria = 0.8f; P.ReliefCm = 0.010 * P.RadiusCm;
			if (K == TEXT("icy moon")) { P.Craters = 0.4f; P.CraterScale = 0.85f; P.Maria = 0.6f; P.ReliefCm = 0.005 * P.RadiusCm; P.CraterDepth = 0.45f; }
			if (K == TEXT("lava moon")) { P.Craters = 0.f; P.Maria = 0.f; P.ReliefCm = 0.012 * P.RadiusCm; P.Volcanic = 1.f; }
		}
		else if (K == TEXT("mars"))
		{
			P.RadiusCm = 3.39e8; P.bAirless = true; P.Mountains = 0.7f; P.MountainHeight = 0.55f; P.Canyons = 1.f; P.Strata = 0.8f; P.ContinentScale = 2.6f;
			P.CanyonDepthCm = SlonkTerrain::ScaleWithWorld(8.3e5, P.RadiusCm); P.CanyonWidthCm = SlonkTerrain::ScaleWithWorld(2.7e7, P.RadiusCm);
			P.Craters = 0.55f; P.CraterScale = 1.4f; P.Maria = 0.25f; P.ReliefCm = SlonkTerrain::ReliefForRadius(0.006, P.RadiusCm);
			P.CraterMinCm = 3.0e3; P.CraterDepth = 0.7f; P.Volcanic = 0.25f;
		}
		else if (K == TEXT("venus"))
		{
			P.RadiusCm = 6.052e8; P.bAirless = true; P.Mountains = 0.5f; P.Canyons = 0.3f; P.Strata = 0.3f; P.ContinentScale = 3.f;
			P.CanyonDepthCm = SlonkTerrain::ScaleWithWorld(1.5e5, P.RadiusCm); P.CanyonWidthCm = SlonkTerrain::ScaleWithWorld(1.6e6, P.RadiusCm);
			P.Craters = 0.03f; P.CraterMinCm = 3.0e5; P.Volcanic = 0.8f; P.ReliefCm = SlonkTerrain::ReliefForRadius(0.002, P.RadiusCm);
		}
		return P;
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
	// ---- a moon's highlands: no water has ever run there, so nothing on them runs down their slopes: they are as rough down them as
	// across. With an Earth's ranges and gullies, as they had, they were furrowed ----
	const FPlanetTerrainParams Moon = World(TEXT("rocky moon"));
	{
		constexpr int32 S = 160, Num = 24;
		for (const TCHAR* Kind : { TEXT("rocky moon"), TEXT("icy moon"), TEXT("mars"), TEXT("venus") })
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
	const auto Bowls = [this](const TCHAR* Kind, double Dcm, double& OutDeepest)
	{
		// (What they add alone: the same world with and without; a point every tenth of the width looked for.)
		const FPlanetTerrainParams P = World(Kind);
		FPlanetTerrainParams None = P;
		None.Craters = 0.f;
		constexpr int32 S = 200;
		const double Cm = Dcm / 10.0;
		int32 Num = 0;
		OutDeepest = 0.0;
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
					Num += Depth > 0.03 ? 1 : 0;
					OutDeepest = FMath::Max(OutDeepest, Depth);
				}
			}
		}
		AddInfo(FString::Printf(TEXT("%s: craters some %.0f m across, in four squares of %.1f km: %d with a rim all round over 3 in 100 of that high, the deepest %.2f of it"), Kind, Dcm / 100.0, S * Cm / 1.0e5, Num, OutDeepest));
		return Num;
	};
	double Deepest = 0.0;
	for (const double Dcm : { 3.0e3, 3.0e4, 3.0e5, 3.0e6 })
	{
		const int32 Num = Bowls(TEXT("rocky moon"), Dcm, Deepest);
		TestTrue(FString::Printf(TEXT("a moon has craters some %.0f m across, and none a pit"), Dcm / 100.0), Num >= 8 && Deepest > 0.08 && Deepest < 0.5);
	}
	TestTrue(TEXT("a Mars has craters some 300 m across"), Bowls(TEXT("mars"), 3.0e4, Deepest) >= 8);
	TestEqual(TEXT("and none some 5 m across"), Bowls(TEXT("mars"), 5.0e2, Deepest), 0);
	TestEqual(TEXT("a Venus none some 500 m across"), Bowls(TEXT("venus"), 5.0e4, Deepest), 0);
	// ---- and no cliff that nothing made: where a range, a tableland, a crater's skirts or a volcano's foot begin, they begin from
	// nothing (they came in at a thousandth of their height, or were cut off at the edge of what is looked at: up to 580 m sheer at a
	// volcano's foot, 10 m all round a moon's highlands) ----
	for (const TCHAR* Kind : { TEXT("rocky moon"), TEXT("icy moon"), TEXT("lava moon"), TEXT("mars"), TEXT("venus") })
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
	for (const TCHAR* Kind : { TEXT("rocky moon"), TEXT("icy moon"), TEXT("lava moon"), TEXT("mars"), TEXT("venus") })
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
