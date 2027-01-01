// Slonk - checks of the land shaped by its water between the main valleys (LandValleys.h, LandShape.h).

#include "Misc/AutomationTest.h"
#include "Async/ParallelFor.h"
#include "../LandDetail.h"
#include "../LandModel.h"
#include "../LandShape.h"
#include "../PlanetCities.h"
#include "../PlanetTerrainComponent.h"
#include "../LandValleys.h"
#include "../PlanetTerrain.h"
#include "../ScatterSpot.h"
#include "../TerrainScatter.h"
#include "../WorldGenome.h"
#include "SideBySide.h"
#include <atomic>

#if WITH_DEV_AUTOMATION_TESTS

namespace SlonkLandShapeTestHelpers
{
	/** An Earth a quarter of its size: with 256 cells a face they are the size the game's are on an Earth, a world of the same
	 *  country worn in a sixteenth of the time. With a few old craters, as the game's Earth-like worlds have. */
	FPlanetTerrainParams SmallEarth()
	{
		FPlanetTerrainParams P;
		P.Seed = FVector(3.1, 7.7, 1.3);
		P.RadiusCm = 6.371e8 / 4.0;
		P.ReliefCm = SlonkTerrain::ReliefForRadius(0.0016, P.RadiusCm) * 1.6;
		P.OceanDepthCm = SlonkTerrain::ReliefForRadius(0.0008, P.RadiusCm);
		P.ContinentScale = 1.5f;
		P.Mountains = 0.6f; P.Canyons = 0.5f; P.Moisture = 0.55f; P.SnowlineCm = 5.0e5; P.Craters = 0.1f;
		P.Crust = (uint8)ECrust::Continental;
		P.Solvent = (uint8)ESolvent::Water;
		return P;
	}

	struct FFlood
	{
		/** Of the streams draining 1 km2 and more: how much of their length lies in hollows 3 m and more under the lip their
		 *  water must climb to; and how much of the land. */
		double Streams = 0.0, Land = 0.0;
		int32 NumStreams = 0;
	};
	/** How a square of land drains (S x S cells of CellCm, cm; Out: where water may leave, beside the square's edge). */
	FFlood Drain(const TArray<double>& H, const TArray<uint8>& Out, int32 S, double CellCm)
	{
		struct FQ { double V; int32 K; bool operator<(const FQ& O) const { return V < O.V || (V == O.V && K < O.K); } };
		TArray<FQ> Heap;
		TArray<double> Fill;
		TArray<int32> Rec, Order;
		TArray<uint8> Seen;
		Fill.SetNumUninitialized(S * S); Rec.Init(-1, S * S); Seen.Init(0, S * S);
		for (int32 k = 0; k < S * S; ++k)
		{
			const int32 I = k % S, J = k / S;
			if (Out[k] || I == 0 || J == 0 || I == S - 1 || J == S - 1) { Fill[k] = H[k]; Seen[k] = 1; Heap.HeapPush({ H[k], k }); }
		}
		while (Heap.Num() > 0)
		{
			FQ It;
			Heap.HeapPop(It, EAllowShrinking::No);
			Order.Add(It.K);
			const int32 I = It.K % S, J = It.K / S;
			for (int32 b = FMath::Max(J - 1, 0); b <= FMath::Min(J + 1, S - 1); ++b)
			{
				for (int32 a = FMath::Max(I - 1, 0); a <= FMath::Min(I + 1, S - 1); ++a)
				{
					const int32 k = b * S + a;
					if (Seen[k]) { continue; }
					Seen[k] = 1; Rec[k] = It.K; Fill[k] = FMath::Max(H[k], It.V + 1.0e-3);
					Heap.HeapPush({ Fill[k], k });
				}
			}
		}
		// (Each place's way down the steepest of its neighbours down the filled land.)
		for (int32 k = 0; k < S * S; ++k)
		{
			if (Rec[k] < 0) { continue; }
			const int32 I = k % S, J = k / S;
			double Best = 0.0;
			for (int32 b = J - 1; b <= J + 1; ++b)
			{
				for (int32 a = I - 1; a <= I + 1; ++a)
				{
					const int32 q = b * S + a;
					if (q == k) { continue; }
					const double D = (Fill[k] - Fill[q]) / (a != I && b != J ? UE_DOUBLE_SQRT_2 : 1.0);
					if (D > Best) { Best = D; Rec[k] = q; }
				}
			}
		}
		TArray<double> Area;
		Area.Init(1.0, S * S);
		for (int32 s = Order.Num() - 1; s >= 0; --s) { const int32 k = Order[s]; if (Rec[k] >= 0) { Area[Rec[k]] += Area[k]; } }
		FFlood F;
		int32 Land = 0, In = 0, StrIn = 0;
		for (int32 k = 0; k < S * S; ++k)
		{
			if (Rec[k] < 0) { continue; }
			const bool bIn = Fill[k] - H[k] > 300.0;
			++Land; In += bIn ? 1 : 0;
			if (Area[k] * FMath::Square(CellCm / 1.0e5) >= 1.0) { ++F.NumStreams; StrIn += bIn ? 1 : 0; }
		}
		F.Land = Land > 0 ? (double)In / Land : 0.0;
		F.Streams = F.NumStreams > 0 ? (double)StrIn / F.NumStreams : 0.0;
		return F;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkLandShapeTest, "Slonk.Land.Shape", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FSlonkLandShapeTest::RunTest(const FString& Parameters)
{
	using namespace SlonkLandShapeTestHelpers;
	const FPlanetTerrainParams P = SmallEarth();
	constexpr int32 N = 256;
	const TSharedRef<FLandModel, ESPMode::ThreadSafe> M = SlonkLand::Build(P, N);
	// (Worn as an Earth is with 1024 cells a face: its cells are as large.)
	SlonkLand::Erode(*M, P, FErosionSettings::For(1024));
	FPlanetTerrainParams W = P;
	W.Land = M;
	if (!TestTrue(TEXT("a land model with water"), M->HasWater())) { return false; }
	const int32 NC = 6 * N * N;
	auto DirOf = [&](int32 C) { return M->CellDir(C / (N * N), C % N, (C % (N * N)) / N); };

	// ---- the main valleys: every cell of land has one; each runs down to the next, never up, until it meets water ----
	const FLandValleys Valleys(W);
	int32 NumValleys = 0, Climbs = 0, Loose = 0, Outlets = 0, OutletsLost = 0;
	double Deepest = 0.0;
	for (int32 K = 0; K < 4000; ++K)
	{
		const int32 C = (int32)(((int64)K * 1000003LL) % NC);
		const FLandValleys::FNode A = Valleys.NodeOf(C);
		if (M->Lake[C] >= 100.f && M->IsRiver(C)) { ++Outlets; OutletsLost += A.Kind != FLandValleys::EKind::River ? 1 : 0; }
		if (A.Kind != FLandValleys::EKind::Valley) { continue; }
		++NumValleys;
		// (Its floor against the next one's, as each is had, not as the course between them is drawn.)
		Climbs += Valleys.NodeOf(M->DownOf(C)).LevelCm > A.LevelCm + 0.1 ? 1 : 0;
		const FLandValleys::FCourse Cr = Valleys.CourseOf(C);
		if (!Cr.bHas) { ++Loose; continue; }
		Deepest = FMath::Max(Deepest, A.MeanCm - A.LevelCm);
	}
	AddInfo(FString::Printf(TEXT("%d of 4000 cells have a main valley of their own; the deepest %.0f m under the mean of its cell"), NumValleys, Deepest / 100.0));
	TestTrue(TEXT("enough land looked at (300 valleys and more)"), NumValleys >= 300);
	TestEqual(TEXT("every valley runs on to the next"), Loose, 0);
	TestEqual(TEXT("no valley's floor lies under the one it runs into"), Climbs, 0);
	TestEqual(TEXT("every lake's outlet is its river's"), OutletsLost, 0);
	AddInfo(FString::Printf(TEXT("%d lakes' outlets among them"), Outlets));

	// ---- each comes down to the water it runs into, wherever along it that is: its floor where it first meets a lake, a
	// floodplain or the sea at that water's level, not over it (it would come out on the shore as a cliff or a dam) ----
	TArray<FVector> Mouths;
	{
		struct FMouth { double Over = 0.0; bool bMeets = false; FVector At; };
		TArray<FMouth> Met;
		Met.SetNum(20000);
		FPlanetTerrainParams Bare = W;
		Bare.bSmallValleys = false;
		ParallelFor(Met.Num(), [&](int32 K)
		{
			const int32 C = (int32)(((int64)K * 1000003LL + 17) % NC);
			const FLandValleys::FCourse Cr = Valleys.CourseOf(C);
			if (!Cr.bHas) { return; }
			for (int32 q = 1; q <= 48; ++q)
			{
				const double T = Cr.EndT * q / 48.0;
				const FPlanetTerrainSample Sm = SlonkTerrain::SampleStructure(Bare, Cr.At(T), 2.0e4);
				if (!SlonkLand::IsHeldGround(Sm)) { continue; }
				Met[K] = { Cr.LevelCm(T) - SlonkLand::HeldLevelCm(Sm), true, Cr.At(T) };
				return;
			}
		});
		int32 NumMet = 0, High = 0, Low = 0;
		double Most = 0.0;
		for (const FMouth& Mo : Met)
		{
			if (!Mo.bMeets) { continue; }
			++NumMet; High += Mo.Over > 3000.0 ? 1 : 0; Low += Mo.Over < -3000.0 ? 1 : 0;
			Most = FMath::Max(Most, Mo.Over);
			if (NumMet % 23 == 0 && Mouths.Num() < 60) { Mouths.Add(Mo.At); }
		}
		AddInfo(FString::Printf(TEXT("%d valleys looked at meet water: %d of them over 30 m above it there (the most %.0f m), %d over 30 m under it"), NumMet, High, Most / 100.0, Low));
		TestTrue(TEXT("valleys come down to the water they meet: 1 in 200 over 30 m above it at the most, or under it"), NumMet >= 1000 && High * 200 <= NumMet && Low * 200 <= NumMet);
	}

	// ---- places: the most mountainous land looked at, and some hills, away from a face's edge and out of the polar snow ----
	struct FPlace { FVector D; double Range; };
	TArray<FPlace> Found;
	for (int32 K = 0; K < 6000; ++K)
	{
		const int32 C = (int32)(((int64)K * 7919LL + 13) % NC);
		const int32 I = C % N, J = (C % (N * N)) / N;
		if (I < 12 || J < 12 || I >= N - 12 || J >= N - 12) { continue; }
		const FVector D = DirOf(C);
		if (FMath::Abs(D.Z) > 0.75) { continue; }
		const FPlanetTerrainSample S = SlonkTerrain::SampleStructure(W, D, 2.0e5);
		if (S.bWater || S.HeightCm < 2.0e4 || S.Table > 0.02f) { continue; }
		Found.Add({ D, S.Mountain });
	}
	Found.Sort([](const FPlace& A, const FPlace& B) { return A.Range > B.Range; });
	if (!TestTrue(TEXT("places to look at"), Found.Num() >= 40)) { return false; }
	const FPlace Places[6] = { Found[0], Found[Found.Num() / 40], Found[Found.Num() / 12], Found[Found.Num() / 5], Found[Found.Num() / 2], Found[Found.Num() - 1] };

	constexpr double CellCm = FLandDetailTiles::CellCm;
	const double NodeU = (CellCm / P.RadiusCm) / (UE_DOUBLE_PI * 0.25);
	constexpr int32 S = 240, Shift = 90;
	// (Whether two squares over one another, worked out by sets of their own that have made nothing else, come to the same: S a
	// side, the second moved by (Dx, Dy), on cells of Cm.)
	std::atomic<int32> Compared{ 0 }, NotFinite{ 0 };
	auto Apart = [&](const FPlanetTerrainParams& World, double Cm, int32 F, int32 X0, int32 Y0, int32 Sz, int32 Dx, int32 Dy)
	{
		TArray<float> Ha, Hb;
		TArray<uint8> Sa, Sb;
		const FLandGrounds A(World, Cm), B(World, Cm);
		A.Shape(F, X0, Y0, Sz, Ha, Sa);
		B.Shape(F, X0 + Dx, Y0 + Dy, Sz, Hb, Sb);
		double Most = 0.0;
		int32 Here = 0, Bad = 0;
		for (int32 j = FMath::Max(Dy, 0); j < FMath::Min(Sz, Sz + Dy); ++j)
		{
			for (int32 i = FMath::Max(Dx, 0); i < FMath::Min(Sz, Sz + Dx); ++i)
			{
				const float Va = Ha[j * Sz + i], Vb = Hb[(j - Dy) * Sz + i - Dx];
				++Here;
				if (!FMath::IsFinite(Va) || !FMath::IsFinite(Vb) || FMath::Abs(Va) > 1.0e7f || FMath::Abs(Vb) > 1.0e7f) { ++Bad; continue; }
				Most = FMath::Max(Most, (double)FMath::Abs(Va - Vb));
			}
		}
		Compared += Here; NotFinite += Bad;
		return Most;
	};
	double WorstApart = 0.0, WorstFar = 0.0, WorstEdge = 0.0, WorstSmall = 0.0, SteepHeld = 0.0, SteepLand = 0.0, SteepWas = 0.0;
	FString WorstRow;
	double TurnHeld = 0.0, TurnLand = 0.0, WorstPlace = 0.0;
	int32 Pairs = 0, PairsHad = 0;
	int32 HeldEdges = 0, NewSteep = 0, Beside = 0, Under = 0, UnderWas = 0;
	double SumWas = 0.0, SumNow = 0.0, WorstNow = 0.0, WorstLift = 0.0;
	FPlanetTerrainParams Old = W, New = W;
	Old.Detail = MakeShared<FLandDetailTiles, ESPMode::ThreadSafe>(W, 64, FLandDetailTiles::EKind::Detail);
	New.Detail = MakeShared<FLandDetailTiles, ESPMode::ThreadSafe>(W, 64, FLandDetailTiles::EKind::Shaped);
	// ---- towns are founded on the land they are built on: each on open ground lies on ground as level as their people ask. (Before
	// anything here waits for tiles: it is for the towns to.) ----
	TArray<FTownSite> HillTowns;
	{
		FCivilization Civ = SlonkCivs::Colonists();
		Civ.CliffAffinity = 0.f; Civ.Density = 1.f; Civ.WetMin = 0.f;
		int32 Sites = 0, Steep = 0, SteepWide = 0, SitesWide = 0;
		auto SlopeAt = [&](const FVector& D)
		{
			SlonkLand::FWaitForDetailTiles WaitHere;
			const FVector East = FVector::CrossProduct(FVector::ZAxisVector, D).GetSafeNormal(), North = FVector::CrossProduct(D, East);
			auto H = [&](const FVector& Q) { return SlonkTerrain::SampleStructure(New, Q.GetSafeNormal()).HeightCm; };
			const double H0 = H(D);
			return FMath::Sqrt(FMath::Square(H(D * P.RadiusCm + East * 20000.0) - H0) + FMath::Square(H(D * P.RadiusCm + North * 20000.0) - H0)) / 20000.0;
		};
		for (int32 K = 0; K < 400 && (Sites < 30 || SitesWide < 30); ++K)
		{
			const FVector D = DirOf((int32)(((int64)K * 15485863LL + 7) % NC));
			const FPlanetTerrainSample A = SlonkTerrain::SampleStructure(W, D, 2.0e5);
			if (A.bWater || A.HeightCm < 5.0e3 || A.HeightCm > 1.5e5 || A.Mountain < 0.05f) { continue; }
			TArray<FTownSite> Near, Wide;
			SlonkCities::EnumerateTowns(New, Civ, D * P.RadiusCm, 6.0e5, Near, 40);
			{ SlonkLand::FNoDetailTiles None; SlonkCities::EnumerateTowns(New, Civ, D * P.RadiusCm, 6.0e5, Wide, 40); }
			for (const FTownSite& T : Near) { ++Sites; Steep += SlopeAt(T.Dir) > 0.2501 ? 1 : 0; if (!HillTowns.ContainsByPredicate([&](const FTownSite& O) { return O.Seed == T.Seed; })) { HillTowns.Add(T); } }
			for (const FTownSite& T : Wide) { ++SitesWide; SteepWide += SlopeAt(T.Dir) > 0.2501 ? 1 : 0; }
		}
		AddInfo(FString::Printf(TEXT("towns in the hills: %d of %d on ground steeper than they take; judged without the fine tiles, as they were, %d of %d"), Steep, Sites, SteepWide, SitesWide));
		TestTrue(TEXT("towns founded on the land as it is drawn"), Sites >= 10 && Steep == 0);
	}
	SlonkLand::FWaitForDetailTiles Wait;
	// (The checks from here on only read the land, or tiles of it that each thread that comes to one waits for: they run side by
	// side, what they find together put together under a lock, all done before it is judged.)
	SlonkTests::FAsides Aside;
	FCriticalSection Lock;
	// ---- and no canopy is painted on a town's own ground where no tree stands, however steep it is there: none of what the
	// material's own clearing would leave of it (all, on steep ground), at the vertices or between them, but in its parks; on the
	// chunks the trees are on, as the game has them, and on ones too coarse for any. Against the same with no towns ----
	Aside([&]()
	{
		SlonkLand::FWaitForDetailTiles WaitHere;
		const double FaceEdge = SlonkScatter::FaceEdgeCm(New.RadiusCm);
		FScatterSettings Sc;
		Sc.Life = 1.f; Sc.bCities = true; Sc.MaxFarLevels = 3;
		Sc.People = SlonkCivs::Colonists();
		Sc.People.CliffAffinity = 0.f; Sc.People.Density = 1.f; Sc.People.WetMin = 0.f;
		for (const double Edge : { 1.5e5, 9.0e5 })
		{
			const int32 Depth = FMath::RoundToInt32(FMath::Log2(FaceEdge / Edge));
			const double CellCmHere = FaceEdge / (double)((int64)1 << Depth) / 64.0;
			int32 SteepOwn = 0, WoodsWere = 0, Elsewhere = 0, TreesOn = 0, Looked = 0;
			double Painted = 0.0, PaintedWere = 0.0;
			for (int32 t = 0; t < HillTowns.Num() && Looked < 24; ++t)
			{
				const FTownSite& T = HillTowns[t];
				int32 F = 0;
				int64 X = 0, Y = 0;
				if (T.bCliff || !UPlanetTerrainComponent::ChunkAt(T.Dir, Depth, F, X, Y)) { continue; }
				++Looked;
				TArray<FTransform> Xf[2][SlonkScatter::NumMeshes];
				TArray<double> Drawn[2][SlonkScatter::NumMeshes];
				TArray<float> Cover[2], Slope;
				FScatterSettings None = Sc;
				None.bCities = false;
				UPlanetTerrainComponent::BuildChunkScatterForTest(New, Sc, F, Depth, X, Y, 64, Xf[0], Drawn[0], nullptr, &Cover[0], nullptr, nullptr, nullptr, nullptr, &Slope);
				UPlanetTerrainComponent::BuildChunkScatterForTest(New, None, F, Depth, X, Y, 64, Xf[1], Drawn[1], nullptr, &Cover[1]);
				if (Cover[0].Num() != 65 * 65 || Cover[1].Num() != 65 * 65 || Slope.Num() != 65 * 65) { continue; }
				TArray<FTownSite> About;
				SlonkCities::EnumerateTowns(New, Sc.People, T.LocalCm, 2.0e5 + 2.0 * Edge, About, 256);
				auto Owned = [&](const FVector& D, double Past)
				{
					return About.ContainsByPredicate([&](const FTownSite& O) { return FVector::Dist(D * New.RadiusCm, O.LocalCm) < O.RadiusCm + 2500.0 + Past && SlonkCities::ParkAt(New, O, D) < 0.7f; });
				};
				const double Wd = 2.0 / (double)((int64)1 << Depth);
				for (int32 k = 0; k < 65 * 65; ++k)
				{
					const FVector D = SlonkTerrain::CubeDir(F, -1.0 + Wd * (X + (k % 65) / 64.0), -1.0 + Wd * (Y + (k / 65) / 64.0));
					Elsewhere += Cover[0][k] != Cover[1][k] && !Owned(D, 100.0) ? 1 : 0;
					if (!Owned(D, -100.0)) { continue; }
					SteepOwn += Slope[k] > 0.05f ? 1 : 0;
					WoodsWere += Cover[1][k] * (1.0 - SlonkScatter::ClearedFor(Slope[k], 0.0)) > 0.1 ? 1 : 0;
					// (What is left of the woods from here to the next vertex over and the next up, where that is the town's as well.)
					for (int32 n = 0; n < 2; ++n)
					{
						if (n == 0 ? k % 65 == 64 : k / 65 == 64) { continue; }
						const int32 q = k + (n == 0 ? 1 : 65);
						if (!Owned(SlonkTerrain::CubeDir(F, -1.0 + Wd * (X + (q % 65) / 64.0), -1.0 + Wd * (Y + (q / 65) / 64.0)), -100.0)) { continue; }
						for (int32 s = 0; s < 8; ++s)
						{
							const double Left = 1.0 - SlonkScatter::ClearedFor(FMath::Lerp((double)Slope[k], (double)Slope[q], s / 8.0), 0.0);
							Painted = FMath::Max(Painted, FMath::Lerp((double)Cover[0][k], (double)Cover[0][q], s / 8.0) * Left);
							PaintedWere = FMath::Max(PaintedWere, FMath::Lerp((double)Cover[1][k], (double)Cover[1][q], s / 8.0) * Left);
						}
					}
				}
				for (int32 K = 0; K < SlonkScatter::NumMeshes; ++K)
				{
					if (!SlonkScatter::IsPlant(K)) { continue; }
					for (const FTransform& Tr : Xf[0][K]) { TreesOn += Owned(Tr.GetLocation().GetSafeNormal(), -100.0) ? 1 : 0; }
				}
			}
			AddInfo(FString::Printf(TEXT("%d towns' own ground, on points %.0f m apart: %d of them steep, %d with woods but for the towns; the densest woods painted on it %.3f (%.3f with no towns); %d plants on it; %d points changed off it"),
				Looked, CellCmHere / 100.0, SteepOwn, WoodsWere, Painted, PaintedWere, TreesOn, Elsewhere));
			TestTrue(TEXT("towns' own steep ground to look at, that woods would stand on"), WoodsWere >= 50 && PaintedWere > 0.3);
			TestEqual(TEXT("no canopy painted on it, where no tree stands"), Painted, 0.0);
			TestEqual(TEXT("nor a plant on it"), TreesOn, 0);
			TestEqual(TEXT("and the woods off it as they are with no towns"), Elsewhere, 0);
		}
	});
	const double T0 = FPlatformTime::Seconds();
	const TSharedPtr<const FLandValleys, ESPMode::ThreadSafe> Shared = MakeShared<FLandValleys, ESPMode::ThreadSafe>(W);
	// ---- the same over a face's edge and by its corner, where the grid runs on past the face; and on land modelled in cells half
	// as wide, whose valleys lie nearer than what is read about them reaches ----
	Aside([&]()
	{
		SlonkLand::FWaitForDetailTiles WaitHere;
		const int32 Face0 = FMath::RoundToInt32(2.0 / NodeU);
		SlonkTests::SideBySide(12, [&](int32 k)
		{
			const int32 F = k / 2;
			const double Off = k % 2 == 0 ? Apart(W, CellCm, F, -60, Face0 / 3 + 100 * F, 120, 30, 20) : Apart(W, CellCm, F, Face0 - 70, Face0 - 60, 120, -30, 25);
			FScopeLock Hold(&Lock);
			WorstEdge = FMath::Max(WorstEdge, Off);
		});
		const TSharedRef<FLandModel, ESPMode::ThreadSafe> Ms = SlonkLand::Build(P, 2 * N);
		SlonkLand::Erode(*Ms, P, FErosionSettings::For(1024));
		FPlanetTerrainParams Ws = P;
		Ws.Land = Ms;
		SlonkTests::SideBySide(4, [&](int32 q)
		{
			int32 F = 0;
			double U = 0.0, V = 0.0;
			SlonkTerrain::FaceUV(Places[q].D, F, U, V);
			const double Off = Apart(Ws, CellCm, F, FMath::FloorToInt32((U + 1.0) / NodeU - 0.5) - 60, FMath::FloorToInt32((V + 1.0) / NodeU - 0.5) - 60, 120, 45, -30);
			FScopeLock Hold(&Lock);
			WorstSmall = FMath::Max(WorstSmall, Off);
		});
	});
	// ---- the tiles' surroundings are worked out for several of them together: a tile by the edge of such a group against a square
	// across it, which has surroundings of its own; and the land's own mark, to hold one build's against another's ----
	Aside([&]()
	{
		SlonkLand::FWaitForDetailTiles WaitHere;
		double WorstShared = 0.0;
		TArray<float> Lands[6 * FLandDetailTiles::Grids];
		SlonkTests::SideBySide(6 * FLandDetailTiles::Grids, [&](int32 n)
		{
			const int32 q = n / FLandDetailTiles::Grids, Gr = n % FLandDetailTiles::Grids;
			const double Wider = (double)(1 << (2 * Gr));
			constexpr int32 Core = FLandDetailTiles::Core, Sc = Core + 2 * FLandDetailTiles::Band + 4;
			const int32 Group = Gr == 0 ? 4 : 2;
			int32 F = 0;
			double U = 0.0, V = 0.0;
			SlonkTerrain::FaceUV(Places[q].D, F, U, V);
			const int32 Gx = FMath::FloorToInt32(((U + 1.0) / (NodeU * Wider) - 0.5) / (Group * Core)), Ty = FMath::FloorToInt32(((V + 1.0) / (NodeU * Wider) - 0.5) / Core);
			const int32 Edge = (Gx + 1) * Group * Core;
			const FLandGrounds A(W, CellCm * Wider), B(W, CellCm * Wider);
			TArray<float>& Ha = Lands[n];
			TArray<float> Hb;
			TArray<uint8> Sa, Sb;
			const int32 Ax = Edge - Core - FLandDetailTiles::Band - 2, Ay = Ty * Core - FLandDetailTiles::Band - 2, Bx = Edge - 60;
			A.Shape(F, Ax, Ay, Sc, Ha, Sa);
			B.Shape(F, Bx, Ay + 40, 120, Hb, Sb);
			double Worst = 0.0;
			for (int32 j = 0; j < 120; ++j)
			{
				for (int32 i = 0; i < 120; ++i)
				{
					const int32 Ia = Bx + i - Ax;
					if (Ia >= 0 && Ia < Sc) { Worst = FMath::Max(Worst, (double)FMath::Abs(Ha[(j + 40) * Sc + Ia] - Hb[j * 120 + i])); }
				}
			}
			FScopeLock Hold(&Lock);
			WorstShared = FMath::Max(WorstShared, Worst);
		});
		// (One after another, as they were always marked.)
		uint32 Crc = 0;
		for (const TArray<float>& H : Lands) { Crc = FCrc::MemCrc32(H.GetData(), H.Num() * sizeof(float), Crc); }
		AddInfo(FString::Printf(TEXT("tiles by the edge of a group, against squares across it: %.2f cm apart at the most; the land's mark %08x"), WorstShared, Crc));
		TestTrue(TEXT("a tile whose surroundings are shared is the same as one worked out alone"), WorstShared <= 0.0);
	});
	// ---- most of the land about a tile is read sparsely: against tiles for which every point is, the same water and floodplains,
	// and the same land but for a little ----
	for (int32 Gr = 0; Gr < FLandDetailTiles::Grids; ++Gr)
	{
		Aside([&, Gr]()
		{
			const double Wider = (double)(1 << (2 * Gr));
			int64 Cells = 0, Water = 0, WaterOff = 0, BedOff = 0;
			TArray<double> Off;
			double Quick = 0.0, Full = 0.0;
			SlonkTests::SideBySide(12, [&](int32 q)
			{
				// (The six places, and six more by the coasts and the rivers.)
				const FVector D = q < 6 ? Places[q].D : Mouths[(q - 6) * 9 % Mouths.Num()];
				int32 F = 0;
				double U = 0.0, V = 0.0;
				SlonkTerrain::FaceUV(D, F, U, V);
				const int32 X = FMath::FloorToInt32((U + 1.0) / (NodeU * Wider) - 0.5) - 80, Y = FMath::FloorToInt32((V + 1.0) / (NodeU * Wider) - 0.5) - 80;
				FLandGrounds A(W, CellCm * Wider, Shared), B(W, CellCm * Wider, Shared);
				FLandShapeTune All = B.GetTune();
				All.bReadAll = true;
				B.SetTune(All);
				TArray<float> Ha, Hb;
				TArray<uint8> Sa, Sb;
				const double T1 = FPlatformTime::Seconds();
				A.Shape(F, X, Y, 160, Ha, Sa);
				const double T2 = FPlatformTime::Seconds();
				B.Shape(F, X, Y, 160, Hb, Sb);
				const double T3 = FPlatformTime::Seconds();
				int64 Here = 0, Wet = 0, WetOff = 0, Beds = 0;
				TArray<double> Offs;
				for (int32 k = 0; k < Ha.Num(); ++k)
				{
					Beds += Sa[k] != Sb[k] ? 1 : 0;
					if (k % 7 == 0) { Offs.Add(FMath::Abs(Ha[k] - Hb[k])); }
				}
				// (The water itself with no lake's bed shaped: then what is no ground is water, and with it, what lies further in than
				// that is shaped, all of it under water.)
				FLandGrounds Aw(W, CellCm * Wider, Shared), Bw(W, CellCm * Wider, Shared);
				FLandShapeTune Tw = Aw.GetTune();
				Tw.LakeBand = 0.0;
				Aw.SetTune(Tw);
				Tw.bReadAll = true;
				Bw.SetTune(Tw);
				Aw.Shape(F, X, Y, 160, Ha, Sa);
				Bw.Shape(F, X, Y, 160, Hb, Sb);
				for (int32 k = 0; k < Ha.Num(); ++k) { ++Here; Wet += Sb[k] ? 0 : 1; WetOff += Sa[k] != Sb[k] ? 1 : 0; }
				FScopeLock Hold(&Lock);
				Quick += T2 - T1; Full += T3 - T2; Cells += Here; Water += Wet; WaterOff += WetOff; BedOff += Beds; Off.Append(Offs);
			}, 4);
			Off.Sort();
			AddInfo(FString::Printf(TEXT("cells of %.0f m, the land about read sparsely against all of it: %lld of %lld cells water in one and not the other (%lld water), %lld a lake's deep in one alone, the land %.1f m apart at the middle place and %.1f m at the 95th of 100; %.1f s against %.1f s"),
				CellCm * Wider / 100.0, WaterOff, Cells, Water, BedOff, Off[Off.Num() / 2] / 100.0, Off[Off.Num() * 95 / 100] / 100.0, Quick, Full));
			TestTrue(TEXT("the same water wherever it is read from: but at 1 cell in 2000"), WaterOff * 2000 <= Cells);
			TestTrue(TEXT("and what lakes these squares have, their beds shaped as far in: but at 1 cell in 1000"), BedOff * 1000 <= Cells);
		});
	}
	Aside([&]() { SlonkTests::SideBySide(6, [&](int32 n)
	{
		SlonkLand::FWaitForDetailTiles WaitHere;
		const FPlace& Pl = Places[n];
		// (What this place comes to, put with the others' at its end.)
		double Apart0 = 0.0, Far0 = 0.0, Lift0 = 0.0, Place0 = 0.0, Now0 = 0.0, Was0 = 0.0, SteepHeld0 = 0.0, SteepLand0 = 0.0, SteepWas0 = 0.0, TurnHeld0 = 0.0, TurnLand0 = 0.0;
		int32 Pairs0 = 0, Had0 = 0, Beside0 = 0, Under0 = 0, UnderWas0 = 0, Edges0 = 0, New0 = 0;
		FString Row0;
		int32 F = 0;
		double U = 0.0, V = 0.0;
		SlonkTerrain::FaceUV(Pl.D, F, U, V);
		const int32 X0 = FMath::FloorToInt32((U + 1.0) / NodeU - 0.5) - S / 2, Y0 = FMath::FloorToInt32((V + 1.0) / NodeU - 0.5) - S / 2;
		// ---- the same land whichever square it is asked for in: two squares over one another, each worked out by a set of its
		// own that has made nothing else ----
		Apart0 = FMath::Max(Apart0, Apart(W, CellCm, F, X0, Y0, S, Shift, -Shift / 2));
		// (And on the coarser grids, for land seen from far off.)
		for (int32 Gr = 1; Gr < FLandDetailTiles::Grids; ++Gr)
		{
			const double Wider = (double)(1 << (2 * Gr));
			Far0 = FMath::Max(Far0, Apart(W, CellCm * Wider, F, FMath::FloorToInt32((U + 1.0) / (NodeU * Wider) - 0.5) - 40, FMath::FloorToInt32((V + 1.0) / (NodeU * Wider) - 0.5) - 40, 80, 30, -15));
		}
		// ---- it drains, as the land before it did not; and it meets the water's floodplains and shores without a step ----
		TArray<double> Hn, Ho;
		TArray<uint8> Out;
		TArray<float> Held;
		Hn.SetNumUninitialized(S * S); Ho.SetNumUninitialized(S * S); Out.SetNumUninitialized(S * S); Held.SetNumUninitialized(S * S);
		auto DirAt = [&](double X, double Y) { return SlonkTerrain::CubeDir(F, -1.0 + (X0 + X + 0.5) * NodeU, -1.0 + (Y0 + Y + 0.5) * NodeU); };
		ParallelFor(S, [&](int32 j)
		{
			SlonkLand::FWaitForDetailTiles WaitHere;
			for (int32 i = 0; i < S; ++i)
			{
				const FPlanetTerrainSample A = SlonkTerrain::SampleStructure(New, DirAt(i, j), CellCm), B = SlonkTerrain::SampleStructure(Old, DirAt(i, j), CellCm);
				Hn[j * S + i] = A.HeightCm; Ho[j * S + i] = B.HeightCm; Held[j * S + i] = A.bWater ? 1.f : A.HeightCm - A.ShoreCm < 1000.0 ? A.Held : 0.f;
				Out[j * S + i] = A.HeightCm <= 0.0 || Held[j * S + i] > 0.5f ? 1 : 0;
			}
		});
		// (Each grid's land against the next one's, as a chunk that splits takes the one for the other: how they differ on the
		// mean, and at the 90th of 100 places. Over 96 km about it: the two have hills of their own, some 200 m apart at a place,
		// and over this square's 24 km there are so few that their mean went 30 m either way by chance.)
		for (int32 Gr = 0; Gr + 1 < FLandDetailTiles::Grids; ++Gr)
		{
			const FLandDetailTiles* A = Gr == 0 ? New.Detail.Get() : New.Detail->GetCoarser();
			const FLandDetailTiles* B = A->GetCoarser();
			const double Wider = 4.0, Cm = CellCm * (double)(1 << (2 * Gr));
			TArray<double> Off;
			double Mean = 0.0, Beside8 = 0.0;
			int32 NumBeside8 = 0;
			for (int32 k = 0; k < 900; ++k)
			{
				const double X = 0.5 * S + Wider * ((k % 30) + 0.5 - 15.0) * 8.0, Y = 0.5 * S + Wider * ((k / 30) + 0.5 - 15.0) * 8.0;
				double C0 = 0.0, C1 = 0.0, G0 = 0.0, G1 = 0.0;
				const double Ha = A->HeightAt(DirAt(X, Y), 2.0 * Cm, C0, G0, 8.0 * Cm), Hb = B->HeightAt(DirAt(X, Y), (Gr == 0 ? 16.0 : 8.0) * Cm, C1, G1);
				if (C0 < 0.99 || C1 < 0.99 || G0 < 0.99 || G1 < 0.99) { continue; }
				Mean += Ha - Hb; Off.Add(FMath::Abs(Ha - Hb));
				// (And against its land 5 km off, less than half a valley's width on: what a grid with its valleys elsewhere reads.)
				const double Hc = B->HeightAt(DirAt(X + 50.0, Y), (Gr == 0 ? 16.0 : 8.0) * Cm, C1, G1);
				if (C1 > 0.99 && G1 > 0.99) { Beside8 += FMath::Abs(Ha - Hc); ++NumBeside8; }
			}
			++Pairs0; Had0 += Off.Num() > 200 ? 1 : 0;
			if (Off.Num() > 200)
			{
				Off.Sort();
				Mean /= Off.Num();
				Lift0 = FMath::Max(Lift0, FMath::Abs(Mean));
				double MeanOff = 0.0;
				for (const double Apart1 : Off) { MeanOff += Apart1; }
				MeanOff /= Off.Num(); Beside8 /= FMath::Max(NumBeside8, 1);
				if (Pl.Range > 0.1) { Place0 = FMath::Max(Place0, MeanOff / FMath::Max(Beside8, 1.0)); }
				AddInfo(FString::Printf(TEXT("a range's share %.2f: the land on cells of %.0f m over the next grid's by %.0f m on the mean, apart by %.0f m at the middle place and %.0f m at the 90th of 100; on the mean apart by %.2f of what it is from that land 5 km off"), Pl.Range, Cm / 100.0, Mean / 100.0, Off[Off.Num() / 2] / 100.0, Off[Off.Num() * 9 / 10] / 100.0, MeanOff / FMath::Max(Beside8, 1.0)));
			}
		}
		const FFlood Fn = Drain(Hn, Out, S, CellCm), Fo = Drain(Ho, Out, S, CellCm);
		Now0 = Fn.Streams; Was0 = Fo.Streams;
		AddInfo(FString::Printf(TEXT("a range's share %.2f: streams of 1 km2 and more through hollows over %.1f%% of their length (%.1f%% before), %.1f%% of the land (%.1f%%)"),
			Pl.Range, 100.0 * Fn.Streams, 100.0 * Fo.Streams, 100.0 * Fn.Land, 100.0 * Fo.Land));
		// (By the held land, sea aside, the land about it no lower than it: 200 m out from it.)
		for (int32 k = 0; k < S * S; ++k)
		{
			const int32 I = k % S, J = k / S;
			if (Held[k] <= 0.5f || Hn[k] <= 0.0 || I < 2 || J < 2 || I >= S - 2 || J >= S - 2) { continue; }
			for (const int32 q : { k - 2, k + 2, k - 2 * S, k + 2 * S })
			{
				if (Held[q] > 0.5f) { continue; }
				++Beside0; Under0 += Hn[q] < Hn[k] - 1000.0 ? 1 : 0; UnderWas0 += Ho[q] < Ho[k] - 1000.0 ? 1 : 0;
			}
		}
		// (Across each edge of the held land, 10 m at a time, beside the land's own steepest.)
		for (int32 j = 2; j < S - 2; j += 3)
		{
			for (int32 i = 2; i < S - 2; ++i)
			{
				const int32 k = j * S + i;
				const bool bEdge = (Held[k] > 0.5f) != (Held[k + 1] > 0.5f);
				if (!bEdge && (i * 7 + j) % 97 != 0) { continue; }
				double Was[2] = { 0.0, 0.0 }, Fell = 0.0, Most = 0.0, MostWas = 0.0, Turn = 0.0;
				Edges0 += bEdge ? 1 : 0;
				FString Row;
				for (int32 q = 0; q <= 30; ++q)
				{
					const FVector D = DirAt(i - 1.0 + 0.1 * q, j);
					const FPlanetTerrainSample A = SlonkTerrain::SampleStructure(New, D, 2000.0);
					const double B = bEdge ? SlonkTerrain::SampleStructure(Old, D, 2000.0).GroundCm : 0.0;
					// (How its slope turns from each 10 m to the next: a step in it is a spike in that, an even mountainside is none.)
					if (q > 1) { Turn = FMath::Max(Turn, FMath::Abs(A.GroundCm - Was[0] - Fell) / 1000.0); }
					Fell = A.GroundCm - Was[0];
					if (q > 0) { Most = FMath::Max(Most, FMath::Abs(A.GroundCm - Was[0]) / 1000.0); MostWas = FMath::Max(MostWas, FMath::Abs(B - Was[1]) / 1000.0); }
					if (bEdge) { Row += FString::Printf(TEXT(" %.0f/%.0f%s"), A.GroundCm / 100.0, B / 100.0, A.bWater ? TEXT("w") : A.Held > 0.5f ? TEXT("h") : TEXT("")); }
					Was[0] = A.GroundCm; Was[1] = B;
				}
				SteepWas0 = FMath::Max(SteepWas0, MostWas);
				New0 += bEdge && Most > FMath::Max(1.0, MostWas) ? 1 : 0;
				(bEdge ? TurnHeld0 : TurnLand0) = FMath::Max(bEdge ? TurnHeld0 : TurnLand0, Turn);
				if (!bEdge) { SteepLand0 = FMath::Max(SteepLand0, Most); }
				else if (Most > SteepHeld0) { SteepHeld0 = Most; Row0 = Row; }
			}
		}
		FScopeLock Hold(&Lock);
		WorstApart = FMath::Max(WorstApart, Apart0); WorstFar = FMath::Max(WorstFar, Far0); WorstLift = FMath::Max(WorstLift, Lift0); WorstPlace = FMath::Max(WorstPlace, Place0);
		SumNow += Now0; SumWas += Was0; WorstNow = FMath::Max(WorstNow, Now0);
		SteepLand = FMath::Max(SteepLand, SteepLand0); SteepWas = FMath::Max(SteepWas, SteepWas0); TurnHeld = FMath::Max(TurnHeld, TurnHeld0); TurnLand = FMath::Max(TurnLand, TurnLand0);
		if (SteepHeld0 > SteepHeld) { SteepHeld = SteepHeld0; WorstRow = Row0; }
		Pairs += Pairs0; PairsHad += Had0; Beside += Beside0; Under += Under0; UnderWas += UnderWas0; HeldEdges += Edges0; NewSteep += New0;
	}); });
	// ---- the water laid over land that lies at its level already leaves it there: beside every stream that comes into a greater
	// river from well over it, whose plain the other's say had taken ----
	Aside([&]()
	{
		SlonkLand::FWaitForDetailTiles WaitHere;
		int32 Plains = 0, OffOnce = 0, OffNow = 0, Joins = 0;
		double MostOnce = 0.0, MostNow = 0.0;
		for (int32 C = 0; C < NC && Joins < 400; ++C)
		{
			const int32 Rr = M->DownOf(C);
			if (!M->IsRiver(C) || Rr < 0 || !M->IsRiver(Rr) || M->UpOf(Rr) == C || M->RiverLevelAt(C, Rr, 0.7) - M->RiverLevelAt(C, Rr, 1.0) < 2000.0) { continue; }
			++Joins;
			for (int32 t = 0; t < 7; ++t)
			{
				const FVector At = M->RiverPoint(C, 0.7 + 0.05 * t).GetSafeNormal(), On = M->RiverPoint(C, 0.72 + 0.05 * t).GetSafeNormal();
				const FVector Left = FVector::CrossProduct(At, On - At).GetSafeNormal();
				for (int32 q = -4; q <= 4; ++q)
				{
					const FVector D = (At + Left * (q * 5000.0 / P.RadiusCm)).GetSafeNormal();
					FPlanetTerrainParams Bare = W;
					Bare.bSmallValleys = false;
					const FPlanetTerrainSample A = SlonkTerrain::SampleStructure(Bare, D, 2000.0);
					if (A.bWater || A.Held < 0.95f || A.HeightCm - A.ShoreCm > 1000.0) { continue; }
					const double Once = FMath::Abs(M->WaterAt(D, 2000.0, A.HeightCm).GroundCm - A.HeightCm), Now = FMath::Abs(M->WaterAt(D, 2000.0, A.HeightCm, 1.0).GroundCm - A.HeightCm);
					++Plains; OffOnce += Once > 300.0 ? 1 : 0; OffNow += Now > 300.0 ? 1 : 0;
					MostOnce = FMath::Max(MostOnce, Once); MostNow = FMath::Max(MostNow, Now);
				}
			}
		}
		AddInfo(FString::Printf(TEXT("floodplains by %d streams coming down into a greater river, the water laid on them again: %d places, over 3 m off at %d and %.1f m at the most; as settled ground %d and %.1f m"), Joins, Plains, OffOnce, MostOnce / 100.0, OffNow, MostNow / 100.0));
		TestTrue(TEXT("water laid again on its own floodplain leaves it (3 m, but at 1 place in 100)"), Plains >= 100 && OffNow * 100 <= Plains);
	});
	// ---- a cratered world's craters are struck into the shaped land, not holes in it: it stands nowhere further off the tiles'
	// than the craters are deep ----
	Aside([&]()
	{
		SlonkLand::FWaitForDetailTiles WaitHere;
		FPlanetTerrainParams Wc = W;
		Wc.Craters = 0.35f;
		Wc.Detail = MakeShared<FLandDetailTiles, ESPMode::ThreadSafe>(Wc, 64, FLandDetailTiles::EKind::Shaped);
		const FVector E1 = FVector::CrossProduct(FVector::ZAxisVector, Places[2].D).GetSafeNormal(), E2 = FVector::CrossProduct(Places[2].D, E1);
		// (The same land by the same tiles, its craters too few to be struck in: what they do is the difference.)
		FPlanetTerrainParams Wn = Wc;
		Wn.Craters = 0.15f;
		int32 Looked = 0, InCraters = 0, Struck = 0;
		double Most = 0.0;
		for (int32 k = 0; k < 120 * 120; ++k)
		{
			const FVector D = (Places[2].D + (E1 * (k % 120 - 60) + E2 * (k / 120 - 60)) * (2.5e4 / P.RadiusCm)).GetSafeNormal();
			const FPlanetTerrainSample A = SlonkTerrain::SampleStructure(Wc, D, 5000.0);
			double Cv = 0.0, Gd = 0.0;
			const double T = Wc.Detail->HeightAt(D, 5000.0, Cv, Gd);
			if (A.bWater || A.Held > 0.f || A.Table > 0.f || Cv < 0.999 || Gd < 0.999 || A.HeightCm < 2000.0) { continue; }
			++Looked; InCraters += A.Crater > 0.05f ? 1 : 0;
			Most = FMath::Max(Most, FMath::Abs(A.GroundCm - T));
			Struck += FMath::Abs(A.GroundCm - SlonkTerrain::SampleStructure(Wn, D, 5000.0).GroundCm) > 500.0 ? 1 : 0;
		}
		// (Every scale's whole depth together, CraterProfile's 1 at the most.)
		const double Deep = 0.35 * 0.35 * P.ReliefCm * (0.5 + 0.25 + 0.12 + 0.06 + 0.03 + 0.015);
		AddInfo(FString::Printf(TEXT("a cratered world: %d places over 30 km, %d in craters, 5 m and more higher or lower for them at %d, the land %.0f m off its tiles' at the most (its craters together at most %.0f m deep)"), Looked, InCraters, Struck, Most / 100.0, Deep / 100.0));
		TestTrue(TEXT("craters are struck into the land"), InCraters >= 100 && Struck >= 100 && Most <= 0.5 * Deep);
	});
	// ---- and so the land as drawn, where they do: a kilometre across the shore each way, every 50 m ----
	Aside([&]()
	{
		SlonkLand::FWaitForDetailTiles WaitHere;
		int32 Cliffs = 0, CliffsWas = 0;
		double Most = 0.0;
		for (const FVector& D : Mouths)
		{
			const FVector E1 = FVector::CrossProduct(FMath::Abs(D.Z) < 0.99 ? FVector::ZAxisVector : FVector::XAxisVector, D).GetSafeNormal(), E2 = FVector::CrossProduct(D, E1);
			double Now = 0.0, Was = 0.0;
			for (int32 a = 0; a < 4; ++a)
			{
				const FVector Way = E1 * FMath::Cos(a * UE_DOUBLE_PI / 4.0) + E2 * FMath::Sin(a * UE_DOUBLE_PI / 4.0);
				double Hw[2] = { 0.0, 0.0 };
				for (int32 q = -10; q <= 10; ++q)
				{
					const FVector At = (D + Way * (q * 1.0e4 / P.RadiusCm)).GetSafeNormal();
					const double H0 = FMath::Max((double)SlonkTerrain::SampleStructure(New, At, 1.0e4).HeightCm, 0.0), H1 = FMath::Max((double)SlonkTerrain::SampleStructure(Old, At, 1.0e4).HeightCm, 0.0);
					if (q > -10) { Now = FMath::Max(Now, FMath::Abs(H0 - Hw[0]) / 1.0e4); Was = FMath::Max(Was, FMath::Abs(H1 - Hw[1]) / 1.0e4); }
					Hw[0] = H0; Hw[1] = H1;
				}
			}
			Cliffs += Now > 1.0 && Now > Was ? 1 : 0; CliffsWas += Was > 1.0 ? 1 : 0; Most = FMath::Max(Most, Now);
		}
		AddInfo(FString::Printf(TEXT("about %d valleys' mouths: steeper than 45 degrees over 100 m, and than it was, at %d (%d before), the steepest %.2f"), Mouths.Num(), Cliffs, CliffsWas, Most));
		TestTrue(TEXT("no cliffs made where valleys come out: at 1 in 20 at the most"), Mouths.Num() >= 30 && Cliffs * 20 <= Mouths.Num());
	});
	// ---- no step in the land where two tiles meet, or two faces of the cube do, on any grid: lines across them, by how sharply
	// the slope turns from one hundredth of a cell to the next, against lines across the middles of the same tiles (a step of half
	// a hundredth of a cell's side, 50 cm on the finest grid, turns it by a half there) ----
	for (int32 Gr = 0; Gr < FLandDetailTiles::Grids; ++Gr)
	{
		Aside([&, Gr]()
		{
			SlonkLand::FWaitForDetailTiles WaitHere;
			const FLandDetailTiles* T = Gr == 0 ? New.Detail.Get() : Gr == 1 ? New.Detail->GetCoarser() : New.Detail->GetCoarser()->GetCoarser();
			const double Wider = (double)(1 << (2 * Gr)), Nu = NodeU * Wider, Core = FLandDetailTiles::Core;
			auto LineTurn = [&](int32 Fc, double X, double Y, double Dx, double Dy)
			{
				double V[2] = { 0.0, 0.0 }, Most = 0.0;
				int32 Ground = 0;
				for (int32 q = 0; q <= 5000; ++q)
				{
					double Cv = 0.0, Gd = 0.0;
					const double H = T->HeightAt(SlonkTerrain::CubeDir(Fc, -1.0 + (X + 0.5 + Dx * (5.0 + 0.01 * q)) * Nu, -1.0 + (Y + 0.5 + Dy * (5.0 + 0.01 * q)) * Nu), 0.0, Cv, Gd);
					// (Ground alone: at the edge of water, whose level the tile has there and nothing draws, the slope breaks as it should.)
					Ground = Gd > 0.01 ? Ground + 1 : 0;
					if (Ground > 2) { Most = FMath::Max(Most, FMath::Abs(H - 2.0 * V[1] + V[0]) / (0.01 * CellCm * Wider)); }
					V[0] = V[1]; V[1] = H;
				}
				return Most;
			};
			double Tiles = 0.0, Middles = 0.0, Faces = 0.0;
			int32 FaceLines = 0;
			for (int32 q = 0; q < 3; ++q)
			{
				int32 Fc = 0, Tx = 0, Ty = 0;
				T->TileOf(Places[q].D, Fc, Tx, Ty);
				for (int32 k = 0; k < 8; ++k)
				{
					const double Along = Core * (0.1 + 0.8 * k / 7.0), Xe = (Tx + 1) * Core, Ye = (Ty + 1) * Core;
					Tiles = FMath::Max3(Tiles, LineTurn(Fc, Xe - 30.0, Ty * Core + Along, 1.0, 0.0), LineTurn(Fc, Tx * Core + Along, Ye - 30.0, 0.0, 1.0));
					Middles = FMath::Max3(Middles, LineTurn(Fc, Xe - 0.5 * Core - 30.0, Ty * Core + Along, 1.0, 0.0), LineTurn(Fc, Tx * Core + Along, Ye - 0.5 * Core - 30.0, 0.0, 1.0));
				}
			}
			for (int32 Fc = 0; Fc < 6; ++Fc)
			{
				for (int32 j = 6; j < N - 6 && FaceLines < 6 * (Fc + 1); j += 9)
				{
					const FPlanetTerrainSample A = SlonkTerrain::SampleStructure(W, M->CellDir(Fc, N - 1, j), 2.0e5);
					if (A.bWater || A.HeightCm < 2.0e4) { continue; }
					Faces = FMath::Max(Faces, LineTurn(Fc, 2.0 / Nu - 0.5 - 30.0, (j + 0.5) * 2.0 / N / Nu - 0.5, 1.0, 0.0));
					++FaceLines;
				}
			}
			AddInfo(FString::Printf(TEXT("cells of %.0f m: the slope turns by %.3f at the most in a hundredth of a cell where tiles meet, %.3f in their middles, %.3f across %d places on the faces' edges"), CellCm * Wider / 100.0, Tiles, Middles, Faces, FaceLines));
			TestTrue(TEXT("no step where tiles meet, nor where faces do"), FaceLines >= 6 && Tiles <= 1.5 * Middles + 0.02 && Faces <= 1.5 * Middles + 0.02);
		});
	}
	// ---- chunks built on it: two side by side have the same heights along the edge they share, at the levels each grid serves ----
	Aside([&]()
	{
		SlonkLand::FWaitForDetailTiles WaitHere;
		int32 Edges = 0, Differ = 0;
		double Most = 0.0;
		constexpr int32 Steps = 64;
		for (int32 q = 0; q < 6; ++q)
		{
			for (const int32 Dp : { 10, 7, 5, 4 })
			{
				int32 Fc = 0;
				int64 X = 0, Y = 0;
				if (!UPlanetTerrainComponent::ChunkAt(Places[q].D, Dp, Fc, X, Y) || X + 1 >= ((int64)1 << Dp)) { continue; }
				TArray<float> A, B;
				UPlanetTerrainComponent::BuildChunkHeightsForTest(New, Fc, Dp, X, Y, Steps, A);
				UPlanetTerrainComponent::BuildChunkHeightsForTest(New, Fc, Dp, X + 1, Y, Steps, B);
				if (!TestTrue(TEXT("chunks with their heights"), A.Num() == (Steps + 1) * (Steps + 1) && B.Num() == A.Num())) { continue; }
				for (int32 j = 0; j <= Steps; ++j)
				{
					const double D = FMath::Abs((double)A[j * (Steps + 1) + Steps] - (double)B[j * (Steps + 1)]);
					++Edges; Differ += D > 1.0 ? 1 : 0; Most = FMath::Max(Most, D);
				}
			}
		}
		AddInfo(FString::Printf(TEXT("chunks side by side: %d corners along the edges they share, %d over 1 cm apart, the most %.2f cm"), Edges, Differ, Most));
		// (Beside a river on the wide chunks some decimetres off here and there: its valley fades with each chunk's own cells,
		// FLandModel::WaterAt, as it did on the land before, which stood up to 11 m apart along these edges.)
		TestTrue(TEXT("chunks side by side meet: over 1 cm apart at 1 corner in 100 at the most, and nowhere by half a metre"), Edges >= 1000 && Differ * 100 <= Edges && Most < 50.0);
	});
	// ---- the woods on it: thicker in its hollows than on its ribs, and neither everywhere nor nowhere ----
	Aside([&]()
	{
		SlonkLand::FWaitForDetailTiles WaitHere;
		double Hollow = 0.0, Rib = 0.0, Woods = 0.0, HollowEven = 0.0, RibEven = 0.0, RockNear = 0.0, RockFar = 0.0;
		// (Too coarse for the last of the grids, as the 312 km chunks read it.)
		const FLandDetailTiles* Last = New.Detail.Get();
		while (Last && Last->GetCoarser()) { Last = Last->GetCoarser(); }
		const double FarCm = Last ? 1.2 * Last->NoneOverCm() : 1.0e6;
		int32 NumHollow = 0, NumRib = 0, Num = 0;
		for (int32 q = 0; q < 6; ++q)
		{
			const FVector Up = Places[q].D.GetSafeNormal();
			const FVector E = FVector::CrossProduct(FMath::Abs(Up.Z) < 0.9 ? FVector(0, 0, 1) : FVector(1, 0, 0), Up).GetSafeNormal(), Nn = FVector::CrossProduct(Up, E);
			struct FGot { bool bHad = false; double Lie = 0.0, Trees = 0.0, Even = 0.0, Near = 0.0, Far = 0.0; };
			TArray<FGot> Got;
			Got.SetNum(48 * 48);
			ParallelFor(48 * 48, [&](int32 k)
			{
				const FVector D = (Up + (E * (k % 48 - 23.5) + Nn * (k / 48 - 23.5)) * (4.0e4 / New.RadiusCm)).GetSafeNormal();
				const FPlanetTerrainSample A = SlonkTerrain::SampleStructure(New, D, 2.0e4);
				// (Below the trees' line, so the height is not what decides it.)
				if (A.bWater || A.River > 0.08f || A.HeightCm > 0.35 * New.SnowlineCm) { return; }
				double Reeds = 0.0;
				FGot& G = Got[k];
				G.bHad = true; G.Lie = A.Lie; G.Near = A.Rock; G.Far = SlonkTerrain::SampleStructure(New, D, FarCm).Rock;
				SlonkScatter::PlantsOfSample(New, D, A, G.Trees, Reeds);
				// (The same ground, were it to lie even: what its lie alone does.)
				FPlanetTerrainSample Even = A;
				Even.Lie = 0.f;
				SlonkScatter::PlantsOfSample(New, D, Even, G.Even, Reeds);
			});
			for (const FGot& G : Got)
			{
				if (!G.bHad) { continue; }
				++Num; Woods += G.Trees; RockNear += G.Near; RockFar += G.Far;
				if (G.Lie > 0.35) { ++NumHollow; Hollow += G.Trees; HollowEven += G.Even; }
				else if (G.Lie < -0.35) { ++NumRib; Rib += G.Trees; RibEven += G.Even; }
			}
		}
		Hollow /= FMath::Max(NumHollow, 1); Rib /= FMath::Max(NumRib, 1); Woods /= FMath::Max(Num, 1);
		HollowEven /= FMath::Max(NumHollow, 1); RibEven /= FMath::Max(NumRib, 1); RockNear /= FMath::Max(Num, 1); RockFar /= FMath::Max(Num, 1);
		AddInfo(FString::Printf(TEXT("the woods in its hills: %.2f of the most trees a place can have over %d places, %.2f in its hollows (%d; %.2f were they to lie even) and %.2f on its ribs (%d; %.2f); its rock %.2f, and %.2f from too far off to read its shape"), Woods, Num, Hollow, NumHollow, HollowEven, Rib, NumRib, RibEven, RockNear, RockFar));
		TestTrue(TEXT("the woods thicker in the hollows than on the ribs, by half as much again at the least"), NumHollow >= 200 && NumRib >= 200 && Hollow > 1.5 * Rib);
		TestTrue(TEXT("by how it lies, not its rock alone: more in the hollows than on the same ground lying even, fewer on the ribs"), Hollow > 1.1 * HollowEven && Rib < 0.8 * RibEven);
		TestTrue(TEXT("its soil the same from far off: its rock within a tenth of what it is near"), FMath::Abs(RockFar - RockNear) < 0.1);
		TestTrue(TEXT("and neither everywhere nor nowhere"), Woods > 0.03 && Woods < 0.7);
		// (And up to the water: on the land within 150 m of a lake's, no barer than it is read from too far off to read its shape.)
		double ShoreNear = 0.0, ShoreFar = 0.0;
		int32 NumShore = 0, Looked = 0;
		for (int32 K = 0; K < NC && NumShore < 400 && Looked < 40; ++K)
		{
			const int32 C = (int32)(((int64)K * 7919LL + 13) % NC);
			if (New.Land->Lake[C] < 100.f || SlonkTerrain::SampleStructure(W, DirOf(C), 2.0e5).Mountain < 0.1f) { continue; }
			++Looked;
			const FVector Mid = DirOf(C), E = FVector::CrossProduct(FMath::Abs(Mid.Z) < 0.9 ? FVector(0, 0, 1) : FVector(1, 0, 0), Mid).GetSafeNormal(), Nn = FVector::CrossProduct(Mid, E);
			auto At = [&](double X, double Y) { return (Mid + (E * X + Nn * Y) * (1.0 / New.RadiusCm)).GetSafeNormal(); };
			for (int32 k = 0; k < 48 * 48 && NumShore < 400; ++k)
			{
				const double X = (k % 48 - 23.5) * 3.0e4, Y = (k / 48 - 23.5) * 3.0e4;
				const FPlanetTerrainSample A = SlonkTerrain::SampleStructure(New, At(X, Y), 2.0e4);
				if (A.bWater || A.Mountain < 0.15f || A.Wet < 0.5f || A.HeightCm < 2.0e3 || A.HeightCm > 0.35 * New.SnowlineCm) { continue; }
				bool bBy = false;
				for (int32 n = 0; n < 4 && !bBy; ++n)
				{
					const FPlanetTerrainSample B = SlonkTerrain::SampleStructure(New, At(X + (n == 0 ? 1.5e4 : n == 1 ? -1.5e4 : 0.0), Y + (n == 2 ? 1.5e4 : n == 3 ? -1.5e4 : 0.0)), 2.0e4);
					bBy = B.bWater && !B.bModelRiver;
				}
				if (!bBy) { continue; }
				++NumShore; ShoreNear += A.Rock; ShoreFar += SlonkTerrain::SampleStructure(New, At(X, Y), FarCm).Rock;
			}
		}
		ShoreNear /= FMath::Max(NumShore, 1); ShoreFar /= FMath::Max(NumShore, 1);
		AddInfo(FString::Printf(TEXT("by its lakes: %d places by the water, their rock %.2f, and %.2f from far off"), NumShore, ShoreNear, ShoreFar));
		TestTrue(TEXT("its soil down to its lakes: no rim of rock round them"), NumShore >= 40 && ShoreNear < ShoreFar + 0.1);
	});
	Aside.Wait();
	AddInfo(FString::Printf(TEXT("two squares of the same land, each worked out alone: %d places, the most %.2f cm apart, %.2f cm on the coarser grids, %.2f cm over a face's edges and corners, %.2f cm on a model of cells half as wide"), Compared.load(), WorstApart, WorstFar, WorstEdge, WorstSmall));
	AddInfo(FString::Printf(TEXT("the steepest over 10 m: %.2f on the land, %.2f across %d edges of the held land (%.2f there before), %d of them over 1 and steeper than they were; the sharpest turn of the slope from one 10 m to the next %.2f on the land, %.2f across those edges; %.1f s in all"), SteepLand, SteepHeld, HeldEdges, SteepWas, NewSteep, TurnLand, TurnHeld, FPlatformTime::Seconds() - T0));
	AddInfo(FString::Printf(TEXT("land 200 m from a floodplain or a lake, 10 m and more under it: %d of %d places (%d before)"), Under, Beside, UnderWas));
	AddInfo(TEXT("across the steepest of those edges, every 10 m, m (now/before; w water, h held):") + WorstRow);
	TestEqual(TEXT("every place has a height"), NotFinite.load(), 0);
	TestTrue(TEXT("the same land to a centimetre whichever square it is worked out in"), Compared > 100000 && WorstApart <= 1.0 && WorstFar <= 1.0 && WorstEdge <= 1.0 && WorstSmall <= 1.0);
	TestTrue(TEXT("its valleys drain: under 1 in 6 of its streams' length through hollows anywhere, and under half what it was on the whole"), WorstNow < 1.0 / 6.0 && SumNow < 0.5 * SumWas);
	TestTrue(TEXT("no step where it meets the water's floodplains and shores: nowhere steeper than 1.5 over 10 m, nor its slope turning by more than 0.8 from one 10 m to the next"), HeldEdges >= 20 && SteepHeld < 1.5 && TurnHeld < 0.8);
	TestTrue(TEXT("nor more than 1 edge in 25 steeper than 1 over 10 m and than it was itself"), NewSteep * 25 <= HeldEdges);
	// ---- what is read of it: the coarser grid's where a sample is too coarse for the finest; none under a search that may make
	// none; and none, on a set that has made nothing, where only what is made is read ----
	{
		const TSharedRef<FLandDetailTiles, ESPMode::ThreadSafe> Fresh = MakeShared<FLandDetailTiles, ESPMode::ThreadSafe>(W, 64, FLandDetailTiles::EKind::Shaped);
		double Cv = 0.0, Gd = 0.0;
		{ SlonkLand::FReadyDetailTiles Ready; Fresh->HeightAt(Places[0].D, 2.0e4, Cv, Gd); }
		TestTrue(TEXT("only what is made is read where asked so"), Cv == 0.0 && Gd == 0.0);
		{ SlonkLand::FNoDetailTiles None; Fresh->HeightAt(Places[0].D, 2.0e4, Cv, Gd); }
		TestTrue(TEXT("none is made for a search over a wide country"), Cv == 0.0 && Fresh->NumMade() == 0);
		TestTrue(TEXT("what is not made is known not to be"), Fresh->MadeShare(Places[0].D, 2.0e4) == 0.0 && Fresh->MadeShare(Places[0].D, 1.5 * Fresh->NoneOverCm()) == 0.0 && Fresh->NumMade() == 0);
		const double Coarse = Fresh->HeightAt(Places[0].D, 1.5 * Fresh->NoneOverCm(), Cv, Gd);
		TestTrue(TEXT("a sample too coarse for the finest grid reads the next"), Cv > 0.999 && Fresh->NumMade() == 0 && Fresh->GetCoarser() && Fresh->GetCoarser()->NumMade() > 0);
		TestTrue(TEXT("the coarser grid had, the finest not"), Fresh->MadeShare(Places[0].D, 2.0e4) == 0.0 && Fresh->MadeShare(Places[0].D, 1.5 * Fresh->NoneOverCm()) > 0.99);
		double Close = 0.0;
		{
			// (What a wide search has found, looked at again before it is given.)
			SlonkLand::FNoDetailTiles None;
			{ SlonkLand::FDrawnDetailTiles Drawn; Close = Fresh->HeightAt(Places[0].D, 2.0e4, Cv, Gd); }
			double Cn = 0.0, Gn = 0.0;
			Fresh->HeightAt(Places[0].D, 2.0e4, Cn, Gn);
			TestTrue(TEXT("the land as drawn read within a search that reads none, and none again after"), Cv > 0.999 && Cn == 0.0);
		}
		TestTrue(TEXT("what is made is known to be"), Fresh->MadeShare(Places[0].D, 2.0e4) > 0.99);
		AddInfo(FString::Printf(TEXT("the most mountainous place: %.0f m on the finest grid, %.0f m on the next"), Close / 100.0, Coarse / 100.0));
		TestTrue(TEXT("the two of one country (within 800 m in its mountains)"), FMath::Abs(Close - Coarse) < 8.0e4);
		FPlanetTerrainParams Dry = W;
		Dry.Land.Reset();
		TestTrue(TEXT("a world without a land model's water is not shaped"), !FLandDetailTiles(Dry, 64, FLandDetailTiles::EKind::Shaped).IsShaped());
	}
	TestTrue(TEXT("land seen from far off neither rises nor sinks as it is come down to (60 m on the mean over 96 km at the most)"), PairsHad == Pairs && WorstLift <= 6000.0);
	TestTrue(TEXT("a coarser grid's ridges and valleys lie where the finer one's do: nearer its land there than its land 5 km off"), WorstPlace > 0.0 && WorstPlace < 0.6);
	TestTrue(TEXT("no river or lake left standing over the land beside it (at 1 place in 50 at the most)"), Beside >= 100 && Under * 50 <= Beside);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkLandLedgesByWaterTest, "Slonk.Land.LedgesByWater", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FSlonkLandLedgesByWaterTest::RunTest(const FString& Parameters)
{
	// The ledges of a range's steep rock (SlonkTerrain::FLedgeTune) where that stands right by a river or a lake, a gorge's walls
	// above all: they put no ground under the water nearest to it, as that is drawn, whatever the field says of the water beside it;
	// and the ground does not jump out to where they are free of it. (A river's own hold on them ended twice its floodplain's width
	// away, tens of metres in a gorge, and the foot of the wall past it lay up to 18 m under the river.)
	constexpr int32 N = 256, NC = 6 * N * N;
	SlonkLand::FWaitForDetailTiles Wait;
	FPlanetTerrainParams P;
	P.Seed = FVector(14.1, 3.63, 8.01);
	P.RadiusCm = 6.371e8 / 4.0;
	P.ReliefCm = SlonkTerrain::ReliefForRadius(0.0016, P.RadiusCm);
	P.OceanDepthCm = SlonkTerrain::ReliefForRadius(0.0008, P.RadiusCm);
	P.CanyonDepthCm = SlonkTerrain::ScaleWithWorld(1.6e5, P.RadiusCm); P.CanyonWidthCm = SlonkTerrain::ScaleWithWorld(1.6e6, P.RadiusCm);
	P.Mountains = 0.6f; P.Canyons = 0.5f; P.Strata = 0.6f; P.Moisture = 0.55f; P.SnowlineCm = 5.0e5; P.Craters = 0.05f;
	P.Crust = (uint8)ECrust::Continental; P.Solvent = (uint8)ESolvent::Water;
	P.WindCells = 3; P.WindSense = 1.f; P.bRainWinds = true;
	const TSharedRef<FLandModel, ESPMode::ThreadSafe> M = SlonkLand::Build(P, N);
	SlonkLand::Erode(*M, P, FErosionSettings::For(1024));
	P.Land = M;
	P.Detail = MakeShared<FLandDetailTiles, ESPMode::ThreadSafe>(P, 64, FLandDetailTiles::EKind::Shaped);
	SlonkTerrain::FLedgeTune With, None;
	None.Amount = 0.0;
	const auto Off = [&P](const FVector& D, double Ecm, double Ncm)
	{
		const FVector E = FVector::CrossProduct(FMath::Abs(D.Z) < 0.9 ? FVector::ZAxisVector : FVector::XAxisVector, D).GetSafeNormal(), Nn = FVector::CrossProduct(D, E);
		return (D + (E * Ecm + Nn * Ncm) / P.RadiusCm).GetSafeNormal();
	};
	const auto Read = [&P](const FVector& D, double Wl, const SlonkTerrain::FLedgeTune& Tune) { const SlonkTerrain::FLedgeTuneHere Here(Tune); return SlonkTerrain::Sample(P, D, Wl); };
	{
		// What a river lets the ledges do on ground lying under its level already (LowerCm), about every mountain river, a stream's
		// high over a gorge above all: a little under it nothing, or an old hollow by it is taken deeper; far under it what they
		// would, or the stream takes the ledges off the gorge's walls. (Few of either have ledges, and none on the squares below.)
		TArray<int32> Rivers;
		for (int32 C = 0; C < NC; ++C) { if (M->IsRiver(C) && M->Lake[C] < 100.f) { Rivers.Add(C); } }
		std::atomic<int32> Hollow{ 0 }, Taken{ 0 }, Far{ 0 }, Freed{ 0 };
		ParallelFor(Rivers.Num(), [&](int32 r)
		{
			// (On the land model's own ground: its fine tiles would be made all over the world.)
			SlonkLand::FNoDetailTiles NoTiles;
			for (int32 q = 0; q < 8; ++q)
			{
				const FVector D = M->RiverPoint(Rivers[r], (q + 0.5) / 8.0).GetSafeNormal();
				const FPlanetTerrainSample Mid = SlonkTerrain::SampleStructure(P, D, 200.0);
				if (!Mid.bWater || Mid.Mountain < 0.1f) { continue; }
				for (int32 k = 0; k < 24; ++k)
				{
					const double A = UE_DOUBLE_TWO_PI * k / 12.0, Cm = k < 12 ? 1.0e4 : 2.0e4;
					const FPlanetTerrainSample S = SlonkTerrain::SampleStructure(P, Off(D, Cm * FMath::Cos(A), Cm * FMath::Sin(A)), 200.0);
					const double Under = Mid.WaterCm - S.HeightCm;
					if (S.bWater) { continue; }
					if (Under > 500.0 && Under < 0.8 * FLandWater::BelowCm) { ++Hollow; Taken += S.LowerCm > 50.f ? 1 : 0; }
					if (Under > 1.5 * FLandWater::BelowCm) { ++Far; Freed += S.LowerCm > 500.f ? 1 : 0; }
				}
			}
		});
		AddInfo(FString::Printf(TEXT("within 200 m of %d rivers: %d places 5 to 24 m under their level, %d of them the ledges may lower; %d over 45 m under, %d of them they may"), Rivers.Num(), Hollow.load(), Taken.load(), Far.load(), Freed.load()));
		// (Another river's level, or a fall's, counts at the rest: some 12 in 100 of the first and 8 of the second.)
		TestTrue(TEXT("ground a little under a river's level is taken no deeper by the ledges"), Hollow >= 2000 && 5 * Taken < Hollow);
		TestTrue(TEXT("a stream high over a gorge does not hold the ledges off its walls"), Far >= 100 && 5 * Freed > 4 * Far);
	}
	for (int32 Kind = 0; Kind < 2; ++Kind)
	{
		const TCHAR* const By = Kind == 0 ? TEXT("rivers") : TEXT("lakes");
		// Places along some mountain rivers, and along the shores of mountain lakes, with steep rock within 160 m and not far over the water.
		TArray<FVector> Try;
		constexpr int32 Sh = FLandModel::ShoreSub;
		int32 Cells = 0;
		for (int32 K = 0; K < NC && Cells < 60; ++K)
		{
			const int32 C = (int32)(((int64)K * 7919LL + 13) % NC), F = C / (N * N), I = (C % (N * N)) % N, J = (C % (N * N)) / N;
			const auto CellAt = [&](double A, double B) { return SlonkTerrain::CubeDir(F, -1.0 + 2.0 * (I + A) / N, -1.0 + 2.0 * (J + B) / N); };
			if (Kind == 0 ? !M->IsRiver(C) || M->Lake[C] >= 100.f : !(M->ShoreWet(C, 0) != M->ShoreWet(C, Sh * Sh - 1) || M->ShoreWet(C, Sh - 1) != M->ShoreWet(C, Sh * Sh - Sh))) { continue; }
			{
				SlonkLand::FNoDetailTiles NoTiles;
				if (SlonkTerrain::SampleStructure(P, CellAt(0.5, 0.5), 1.0e5).Mountain < 0.2f) { continue; }
			}
			++Cells;
			for (int32 q = 0; q < 40 && Kind == 0; ++q) { Try.Add(M->RiverPoint(C, (q + 0.5) / 40.0).GetSafeNormal()); }
			for (int32 Pt = 0; Pt < Sh * Sh && Kind == 1; ++Pt)
			{
				const int32 X = Pt % Sh, Y = Pt / Sh;
				if (M->ShoreWet(C, Pt) && ((X > 0 && !M->ShoreWet(C, Pt - 1)) || (X < Sh - 1 && !M->ShoreWet(C, Pt + 1)) || (Y > 0 && !M->ShoreWet(C, Pt - Sh)) || (Y < Sh - 1 && !M->ShoreWet(C, Pt + Sh)))) { Try.Add(CellAt((X + 0.5) / Sh, (Y + 0.5) / Sh)); }
			}
		}
		// (And the one that was the deepest under.)
		if (Kind == 0) { Try.Add(FVector(0.00855853, 0.92029715, -0.39112647).GetSafeNormal()); }
		TArray<uint8> Ok;
		Ok.SetNumZeroed(Try.Num());
		ParallelFor(Try.Num(), [&](int32 i)
		{
			const FPlanetTerrainSample Mid = Read(Try[i], 400.0, None);
			const double Level = Mid.bWater ? Mid.WaterCm : Mid.HeightCm;
			int32 Num = 0;
			for (int32 k = 0; k < 12; ++k)
			{
				for (int32 q = 1; q <= 4; ++q)
				{
					const double A = UE_DOUBLE_TWO_PI * k / 12.0;
					const FPlanetTerrainSample S = Read(Off(Try[i], q * 4.0e3 * FMath::Cos(A), q * 4.0e3 * FMath::Sin(A)), 400.0, None);
					Num += !S.bWater && S.Slope > 0.45f && S.Rock > 0.4f && S.Wall <= 0.f && S.HeightCm - Level < 5.0e3 ? 1 : 0;
				}
			}
			Ok[i] = Num >= 3 || i == Try.Num() - 1 ? 1 : 0;
		});
		TArray<FVector> At;
		for (int32 i = Try.Num() - 1; i >= 0 && At.Num() < 120; --i) { if (Ok[i]) { At.Add(Try[i]); } }
		int32 Dry = 0, Ledged = 0, Under = 0, Squares = 0, Jumps = 0;
		double Deepest = 0.0, Jump = 0.0;
		FVector Where = FVector::ZeroVector;
		for (const FVector& D : At)
		{
			// A square of 480 m, every 6 m: each dry place by the water nearest to it, as that is drawn.
			constexpr int32 S = 80;
			constexpr double Cm = 600.0;
			TArray<FPlanetTerrainSample> Now, Was;
			Now.SetNum(S * S); Was.SetNum(S * S);
			ParallelFor(S * S, [&](int32 k)
			{
				const FVector X = Off(D, (k % S - S / 2) * Cm, (k / S - S / 2) * Cm);
				Now[k] = Read(X, 200.0, With); Was[k] = Read(X, 200.0, None);
			});
			TArray<int32> Water;
			for (int32 k = 0; k < S * S; ++k) { if (Now[k].bWater) { Water.Add(k); } }
			if (Water.Num() == 0) { continue; }
			TArray<int32> Nearest;
			Nearest.SetNumUninitialized(S * S);
			ParallelFor(S * S, [&](int32 k)
			{
				int32 Best = Water[0], BestSq = MAX_int32;
				for (const int32 w : Water)
				{
					const int32 Sq = FMath::Square(w % S - k % S) + FMath::Square(w / S - k / S);
					if (Sq < BestSq) { BestSq = Sq; Best = w; }
				}
				Nearest[k] = Best;
			});
			int32 Here = 0;
			for (int32 k = 0; k < S * S; ++k)
			{
				if (Now[k].bWater) { continue; }
				++Dry; Ledged += FMath::Abs(Now[k].HeightCm - Was[k].HeightCm) > 100.0 ? 1 : 0;
				// (A river falls along its way: by a metre and a fiftieth of how far off it is, on these points six metres apart.)
				const double Level = Now[Nearest[k]].WaterCm, Far = Cm * FMath::Sqrt(FMath::Square((double)(Nearest[k] % S - k % S)) + FMath::Square((double)(Nearest[k] / S - k / S)));
				const double Low = Level - (Kind == 0 ? 100.0 + 0.02 * Far : 30.0);
				if (Was[k].bWater || Was[k].HeightCm < Low || Now[k].HeightCm >= Low) { continue; }
				++Under; ++Here;
				if (Level - Now[k].HeightCm > Deepest) { Deepest = Level - Now[k].HeightCm; Where = Off(D, (k % S - S / 2) * Cm, (k / S - S / 2) * Cm); }
			}
			Squares += Here > 0 ? 1 : 0;
		}
		// And along a line out from each to where the ledges are free: where what they moved the ground by differs between two places ten
		// metres apart, what lies between is halved down: a cliff's difference comes down with it, a jump's does not.
		TArray<double> Most;
		Most.SetNumZeroed(At.Num() * 4);
		ParallelFor(Most.Num(), [&](int32 i)
		{
			const FVector& D = At[i / 4];
			const double A = UE_DOUBLE_TWO_PI * (i % 4 + 0.37) / 4.0;
			bool bDry = false;
			const auto Moved = [&](double Cm)
			{
				const FVector X = Off(D, Cm * FMath::Cos(A), Cm * FMath::Sin(A));
				const FPlanetTerrainSample B = Read(X, 100.0, With), Bn = Read(X, 100.0, None);
				bDry = !B.bWater && !Bn.bWater;
				return B.HeightCm - Bn.HeightCm;
			};
			double Before = Moved(0.0);
			bool bBefore = bDry;
			for (int32 j = 1; j <= 75; ++j)
			{
				const double Now = Moved(j * 1000.0);
				const bool bNow = bDry;
				if (bBefore && bNow && FMath::Abs(Now - Before) > 400.0)
				{
					double Lo = (j - 1) * 1000.0, Hi = j * 1000.0, MLo = Before, MHi = Now;
					bool bAll = true;
					while (Hi - Lo > 0.01 && bAll)
					{
						const double Mid = 0.5 * (Lo + Hi), Mm = Moved(Mid);
						bAll = bDry;
						if (FMath::Abs(Mm - MLo) > FMath::Abs(MHi - Mm)) { Hi = Mid; MHi = Mm; } else { Lo = Mid; MLo = Mm; }
					}
					if (bAll) { Most[i] = FMath::Max(Most[i], FMath::Abs(MHi - MLo)); }
				}
				Before = Now; bBefore = bNow;
			}
		});
		for (const double J : Most) { Jump = FMath::Max(Jump, J); Jumps += J > 30.0 ? 1 : 0; }
		AddInfo(FString::Printf(TEXT("steep rock by %s: %d squares of 480 m, %d dry places in them, %d moved over a metre by the ledges: %d put under the water nearest, in %d squares, %.1f m at the most (dir:%.8f,%.8f,%.8f); %d lines out from them, a jump on %d (%.1f cm at the most)"),
			By, At.Num(), Dry, Ledged, Under, Squares, Deepest / 100.0, Where.X, Where.Y, Where.Z, Most.Num(), Jumps, Jump));
		TestTrue(FString::Printf(TEXT("steep rock by %s to look at, with ledges"), By), At.Num() >= 40 && Ledged >= 20000);
		TestEqual(FString::Printf(TEXT("no ground by %s put under them by the ledges"), By), Under, 0);
		TestEqual(FString::Printf(TEXT("nor any jump by %s"), By), Jumps, 0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkLandFaceEdgesTest, "Slonk.Land.FaceEdges", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FSlonkLandFaceEdgesTest::RunTest(const FString& Parameters)
{
	// The land is the same from either side of where two of the cube's faces meet: every few hundred metres along all twelve edges,
	// the ground a fifth of a millimetre to one side of it and to the other. (Beside a lake each face counted how near its shore was
	// in steps of its own grid, so the lake held another share of the gullies' cut on either side: a dead straight wall, of 30 to
	// 60 m in the game and up to 210 m on the land seen from afar.)
	constexpr int32 N = 256, Per = 8000;
	int32 Shores = 0, AllBasins = 0;
	for (int32 World = 0; World < 2; ++World)
	{
		FPlanetTerrainParams P;
		P.Seed = World == 0 ? FVector(14.1, 3.63, 8.01) : FVector(3.1, 7.7, 1.3);
		P.RadiusCm = 6.371e8 / 4.0;
		P.ReliefCm = SlonkTerrain::ReliefForRadius(0.0016, P.RadiusCm);
		P.OceanDepthCm = SlonkTerrain::ReliefForRadius(0.0008, P.RadiusCm);
		P.CanyonDepthCm = SlonkTerrain::ScaleWithWorld(1.6e5, P.RadiusCm); P.CanyonWidthCm = SlonkTerrain::ScaleWithWorld(1.6e6, P.RadiusCm);
		P.Mountains = 0.6f; P.Canyons = 0.5f; P.Strata = 0.6f; P.Moisture = World == 0 ? 0.55f : 0.35f; P.SnowlineCm = 5.0e5; P.Craters = 0.05f;
		P.Crust = (uint8)ECrust::Continental; P.Solvent = (uint8)ESolvent::Water;
		P.WindCells = 3; P.WindSense = 1.f; P.bRainWinds = true;
		const TSharedRef<FLandModel, ESPMode::ThreadSafe> M = SlonkLand::Build(P, N);
		SlonkLand::Erode(*M, P, FErosionSettings::For(1024));
		P.Land = M;
		P.Detail = MakeShared<FLandDetailTiles, ESPMode::ThreadSafe>(P, 64, FLandDetailTiles::EKind::Shaped);
		struct FAt { double Step = 0.0, Held = 0.0, Salt = 0.0, Short = 0.0; bool bDry = false, bShore = false, bPart = false, bBasin = false; FVector Dir = FVector::ZeroVector, Other = FVector::ZeroVector; };
		TArray<FAt> At;
		At.SetNum(12 * Per);
		ParallelFor(At.Num(), [&](int32 i)
		{
			SlonkLand::FNoDetailTiles NoTiles;
			// (Along axis a, from corner to corner, where the other two are as great, a hair more of the one or of the other.)
			const int32 Edge = i / Per, a = Edge % 3, b = (a + 1) % 3, c = (a + 2) % 3;
			const auto Side = [&](double Eb, double Ec)
			{
				FVector D;
				D[a] = FMath::Tan((-1.0 + 2.0 * (i % Per + 0.5) / Per) * UE_DOUBLE_PI * 0.25);
				D[b] = ((Edge / 3) & 1 ? 1.0 : -1.0) * (1.0 + Eb); D[c] = ((Edge / 3) & 2 ? 1.0 : -1.0) * (1.0 + Ec);
				return D.GetSafeNormal();
			};
			const double Hair = 0.02 / P.RadiusCm;
			const FVector A = Side(Hair, 0.0), B = Side(0.0, Hair);
			const FPlanetTerrainSample Sa = SlonkTerrain::SampleStructure(P, A, 200.0), Sb = SlonkTerrain::SampleStructure(P, B, 200.0);
			FAt& X = At[i];
			X.Dir = A; X.Other = B;
			X.bDry = !Sa.bWater || !Sb.bWater;
			X.Step = FMath::Abs(Sa.HeightCm - Sb.HeightCm);
			X.Held = FMath::Abs(M->LakeHeldCut(A, Sa.HeightCm, -1.0e4) - M->LakeHeldCut(B, Sa.HeightCm, -1.0e4));
			double La = 0.0, Lb = 0.0;
			const double Basin = M->ClosedBasinNearAt(A, Sa.HeightCm, La);
			X.Salt = FMath::Abs(Basin - M->ClosedBasinNearAt(B, Sa.HeightCm, Lb));
			X.bBasin = Basin > 0.0 && Basin < 1.0;
			// (How near its water is, against the share of a cut at its level it holds, which is the same by another way.)
			const double Near = M->LakeNearAt(A, La);
			X.bShore = Near > 0.0 && Near < 1.0; X.bPart = Near > 0.3 && Near < 0.7;
			X.Short = X.bShore ? 1.0 + M->LakeHeldCut(A, La, -1.0e4) / 1.0e4 - Near : 0.0;
		});
		int32 Dry = 0, Steps = 0, By = 0, Held = 0, Salt = 0, Basins = 0;
		double Most = 0.0, MostHeld = 0.0, MostSalt = 0.0, MostShort = 0.0;
		FVector Where = FVector::ZeroVector;
		for (const FAt& X : At)
		{
			Dry += X.bDry ? 1 : 0; By += X.bShore ? 1 : 0; Steps += X.Step > 10.0 ? 1 : 0; Held += X.Held > 10.0 ? 1 : 0; Salt += X.Salt > 0.01 ? 1 : 0;
			if (X.Step > Most) { Most = X.Step; Where = X.Dir; }
			MostHeld = FMath::Max(MostHeld, X.Held); MostSalt = FMath::Max(MostSalt, X.Salt); MostShort = FMath::Max(MostShort, X.Short); Basins += X.bBasin ? 1 : 0;
		}
		Shores += By; AllBasins += Basins;
		// And the land with its fine tiles made, at some of those beside a lake: where its hold on them changes the fastest.
		TArray<int32> Beside;
		for (int32 i = 0; i < At.Num(); ++i) { if (At[i].bPart && At[i].bDry) { Beside.Add(i); } }
		const int32 Few = FMath::Min(Beside.Num(), 48);
		TArray<double> Drawn;
		Drawn.SetNumZeroed(Few);
		ParallelFor(Few, [&](int32 k)
		{
			SlonkLand::FWaitForDetailTiles Wait;
			const FAt& X = At[Beside[(int32)((int64)k * Beside.Num() / Few)]];
			Drawn[k] = FMath::Abs(SlonkTerrain::SampleStructure(P, X.Dir, 200.0).HeightCm - SlonkTerrain::SampleStructure(P, X.Other, 200.0).HeightCm);
		});
		double MostDrawn = 0.0;
		for (const double Z : Drawn) { MostDrawn = FMath::Max(MostDrawn, Z); }
		AddInfo(FString::Printf(TEXT("world %d: %d places along the cube's edges, %d on land, %d beside a lake: a step over 10 cm at %d, %.2f m at the most (dir:%.8f,%.8f,%.8f); a cut of 100 m held unlike at %d (%.2f m); a closed basin's nearness, of %d beside one, unlike at %d (%.3f); with its fine tiles a step of %.2f m at the most at %d of them; a lake's nearness short by %.4f at the most"),
			World, At.Num(), Dry, By, Steps, Most / 100.0, Where.X, Where.Y, Where.Z, Held, MostHeld / 100.0, Basins, Salt, MostSalt, MostDrawn / 100.0, Few, MostShort));
		TestTrue(FString::Printf(TEXT("nor any with its fine tiles made (world %d)"), World), Few >= 30 && MostDrawn <= 10.0);
		TestTrue(FString::Printf(TEXT("a lake's water is as near as what it holds says (world %d)"), World), MostShort < 1.0e-6);
		TestEqual(FString::Printf(TEXT("no step in the land where two of the cube's faces meet (world %d)"), World), Steps, 0);
		TestEqual(FString::Printf(TEXT("a lake holds as much of a cut either side of there (world %d)"), World), Held, 0);
		TestEqual(FString::Printf(TEXT("and a closed basin is as near (world %d)"), World), Salt, 0);
	}
	TestTrue(TEXT("lakes' shores there to look at, and closed basins'"), Shores >= 200 && AllBasins >= 50);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkLandFaceStepTest, "Slonk.Land.FaceStep", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FSlonkLandFaceStepTest::RunTest(const FString& Parameters)
{
	// A step on a face's grid as the ground has it (SlonkTerrain::FFaceStep), against the ground itself; the hillsides of the land
	// shaped by its water as steep by a face's edges and its corners as at its middle (counted in steps, which are shorter there, a
	// ninth of them stood over 40 degrees by a corner for a hundredth at the middle); and a lake's bed at a cube's corner, where
	// three faces meet, the same from each.
	double Off = 0.0, OffSlope = 0.0, OffReach = 0.0;
	FRandomStream R(11);
	for (int32 i = 0; i < 20000; ++i)
	{
		const double U = R.FRandRange(-1.f, 1.f), V = R.FRandRange(-1.f, 1.f), Du = R.FRandRange(-1.f, 1.f), Dv = R.FRandRange(-1.f, 1.f), Hair = 1.0e-5;
		const int32 F = i % 6;
		const SlonkTerrain::FFaceStep At(FMath::Tan(U * UE_DOUBLE_PI * 0.25), FMath::Tan(V * UE_DOUBLE_PI * 0.25));
		const auto Dir = [&](double A, double B) { return SlonkTerrain::CubeDir(F, U + A * Hair, V + B * Hair); };
		const double Unit = Hair * UE_DOUBLE_PI * 0.25;
		Off = FMath::Max(Off, FMath::Abs(FVector::Dist(Dir(-0.5 * Du, -0.5 * Dv), Dir(0.5 * Du, 0.5 * Dv)) / Unit - At.Length(Du, Dv)));
		// (A plane rising a third a step of the ground's, some way.)
		const FVector Way = FVector(R.GetUnitVector());
		const FVector D = Dir(0.0, 0.0), Up = (Way - D * FVector::DotProduct(Way, D)).GetSafeNormal();
		double X = 0.0, Y = 0.0;
		At.Slope(FVector::DotProduct(Dir(0.5, 0.0) - Dir(-0.5, 0.0), Up) / Unit / 3.0, FVector::DotProduct(Dir(0.0, 0.5) - Dir(0.0, -0.5), Up) / Unit / 3.0, X, Y);
		OffSlope = FMath::Max(OffSlope, FMath::Abs(FMath::Sqrt(X * X + Y * Y) - 1.0 / 3.0));
		// (Nothing within a distance lies further along U than its reach.)
		OffReach = FMath::Max(OffReach, FMath::Abs(Du) - At.ReachU(At.Length(Du, Dv)));
		OffReach = FMath::Max(OffReach, FMath::Abs(Dv) - At.ReachV(At.Length(Du, Dv)));
	}
	TestTrue(FString::Printf(TEXT("a step's length is the ground's (off by %.2e at the most)"), Off), Off < 1.0e-6);
	TestTrue(FString::Printf(TEXT("a slope by steps is the ground's (off by %.2e at the most)"), OffSlope), OffSlope < 1.0e-6);
	TestTrue(FString::Printf(TEXT("nothing lies past its reach (%.2e at the most)"), OffReach), OffReach < 1.0e-9);

	FPlanetTerrainParams P;
	P.Seed = FVector(14.1, 3.63, 8.01);
	P.RadiusCm = 6.371e8 / 4.0;
	P.ReliefCm = SlonkTerrain::ReliefForRadius(0.0016, P.RadiusCm);
	P.OceanDepthCm = SlonkTerrain::ReliefForRadius(0.0008, P.RadiusCm);
	P.CanyonDepthCm = SlonkTerrain::ScaleWithWorld(1.6e5, P.RadiusCm); P.CanyonWidthCm = SlonkTerrain::ScaleWithWorld(1.6e6, P.RadiusCm);
	P.Mountains = 0.6f; P.Canyons = 0.5f; P.Strata = 0.6f; P.Moisture = 0.55f; P.SnowlineCm = 5.0e5; P.Craters = 0.05f;
	P.Crust = (uint8)ECrust::Continental; P.Solvent = (uint8)ESolvent::Water;
	P.WindCells = 3; P.WindSense = 1.f; P.bRainWinds = true;
	constexpr int32 N = 256;
	const TSharedRef<FLandModel, ESPMode::ThreadSafe> M = SlonkLand::Build(P, N);
	SlonkLand::Erode(*M, P, FErosionSettings::For(1024));
	// ---- a bed's cell by each of the cube's corners, on one of the three faces, read a hair to either side of each edge that runs out from it ----
	{
		FLandModel Beds = *M;
		Beds.BedBits.SetNumZeroed((Beds.Delta.Num() + 63) / 64);
		TArray<int32> Cells;
		for (int32 q = 0; q < 8; ++q) { Cells.AddUnique(Beds.CellAt(FVector((q & 1 ? 1.0 : -1.0) * 1.0001, q & 2 ? 1.0 : -1.0, q & 4 ? 1.0 : -1.0).GetSafeNormal())); }
		Cells.Sort();
		Beds.BedLevels.Reset();
		for (const int32 C : Cells) { Beds.BedBits[C >> 6] |= 1ull << (C & 63); Beds.BedLevels.Add(1.0e5f); }
		Beds.UpdateBeds();
		double Most = 0.0;
		int32 In = 0;
		for (int32 q = 0; q < 8; ++q)
		{
			for (int32 a = 0; a < 3; ++a)
			{
				const int32 b = (a + 1) % 3, c = (a + 2) % 3;
				for (int32 i = 1; i <= 40; ++i)
				{
					// (Along axis a, down from the corner by up to a cell and a half.)
					FVector X, Y;
					X[a] = Y[a] = (q & (1 << a) ? 1.0 : -1.0) * FMath::Tan((1.0 - 3.0 * i / 40.0 / N) * UE_DOUBLE_PI * 0.25);
					X[b] = Y[b] = q & (1 << b) ? 1.0 : -1.0; X[c] = Y[c] = q & (1 << c) ? 1.0 : -1.0;
					X[b] *= 1.0 + 1.0e-10; Y[c] *= 1.0 + 1.0e-10;
					double Lx = 0.0, Ly = 0.0;
					const double Wx = Beds.BedAt(X.GetSafeNormal(), Lx), Wy = Beds.BedAt(Y.GetSafeNormal(), Ly);
					Most = FMath::Max(Most, FMath::Abs(Wx - Wy)); In += Wx > 0.0 && Wx < 1.0 ? 1 : 0;
				}
			}
		}
		AddInfo(FString::Printf(TEXT("beds by the cube's corners (%d cells): %d places partly on one, unlike either side of an edge by %.4f at the most"), Cells.Num(), In, Most));
		TestTrue(TEXT("a lake's bed at a cube's corner is the same from every face"), Cells.Num() == 8 && In >= 100 && Most < 1.0e-6);
		// (And a lake's shore, whose points lie ShoreSub to a cell's edge: those cells' all under water.)
		FLandModel Shores = *M;
		Shores.ShoreBits = Beds.BedBits;
		Shores.ShoreBits2.Reset(); Shores.ShoreMasks2.Reset(); Shores.ShoreLevels2.Reset(); Shores.ShoreKinds2.Reset(); Shores.ShoreRank2.Reset();
		Shores.ShoreMasks.Init(~0ull, Cells.Num()); Shores.ShoreLevels.Init(1.0e5f, Cells.Num()); Shores.ShoreKinds.Init(0, Cells.Num());
		Shores.ShoreRank.SetNumUninitialized(Shores.ShoreBits.Num());
		int32 Count = 0;
		for (int32 Wd = 0; Wd < Shores.ShoreBits.Num(); ++Wd) { Shores.ShoreRank[Wd] = Count; Count += FMath::CountBits64(Shores.ShoreBits[Wd]); }
		Most = 0.0; In = 0;
		for (int32 q = 0; q < 8; ++q)
		{
			for (int32 a = 0; a < 3; ++a)
			{
				const int32 b = (a + 1) % 3, c = (a + 2) % 3;
				for (int32 i = 1; i <= 40; ++i)
				{
					FVector X, Y;
					X[a] = Y[a] = (q & (1 << a) ? 1.0 : -1.0) * FMath::Tan((1.0 - 3.0 * i / 40.0 / (N * FLandModel::ShoreSub)) * UE_DOUBLE_PI * 0.25);
					X[b] = Y[b] = q & (1 << b) ? 1.0 : -1.0; X[c] = Y[c] = q & (1 << c) ? 1.0 : -1.0;
					X[b] *= 1.0 + 1.0e-10; Y[c] *= 1.0 + 1.0e-10;
					const double Wx = Shores.LakeMaskAt(X.GetSafeNormal()), Wy = Shores.LakeMaskAt(Y.GetSafeNormal());
					Most = FMath::Max(Most, FMath::Abs(Wx - Wy)); In += Wx > 0.0 && Wx < 1.0 ? 1 : 0;
				}
			}
		}
		AddInfo(FString::Printf(TEXT("shores by the cube's corners: %d places partly on one, unlike either side of an edge by %.4f at the most"), In, Most));
		TestTrue(TEXT("and a lake's shore there"), Count == 8 && In >= 100 && Most < 1.0e-6);
	}
	// ---- the hillsides ----
	P.Land = M;
	P.Detail = MakeShared<FLandDetailTiles, ESPMode::ThreadSafe>(P, 64, FLandDetailTiles::EKind::Shaped);
	double High[3] = { 0.0 }, Steep[3] = { 0.0 };
	for (int32 g = 0; g < 3; ++g)
	{
		// (0 by the middle of a face, 1 by the middle of an edge, 2 by a corner: places in the ranges, and some about each.)
		TArray<FVector> At;
		for (int32 t = 0; t < 400000 && At.Num() < 64; ++t)
		{
			double U = g == 0 ? R.FRandRange(0.f, 0.3f) : R.FRandRange(0.8f, 0.98f), V = g == 2 ? R.FRandRange(0.8f, 0.98f) : R.FRandRange(0.f, 0.3f);
			if (R.FRand() < 0.5f) { Swap(U, V); }
			const FVector D = SlonkTerrain::CubeDir(R.RandRange(0, 5), R.FRand() < 0.5f ? -U : U, R.FRand() < 0.5f ? -V : V);
			SlonkLand::FNoDetailTiles NoTiles;
			const FPlanetTerrainSample S = SlonkTerrain::SampleStructure(P, D, 2.0e4);
			if (!S.bWater && S.Mountain > 0.3f) { At.Add(D); }
		}
		TArray<double> Slopes;
		FCriticalSection Lock;
		ParallelFor(At.Num(), [&](int32 i)
		{
			SlonkLand::FWaitForDetailTiles Wait;
			FRandomStream Q(i * 31 + 5);
			TArray<double> Mine;
			const FVector E = FVector::CrossProduct(FMath::Abs(At[i].Z) < 0.9 ? FVector::ZAxisVector : FVector::XAxisVector, At[i]).GetSafeNormal(), Nn = FVector::CrossProduct(At[i], E);
			for (int32 k = 0; k < 250; ++k)
			{
				const FVector X = (At[i] + (E * Q.FRandRange(-3.0e5f, 3.0e5f) + Nn * Q.FRandRange(-3.0e5f, 3.0e5f)) / P.RadiusCm).GetSafeNormal();
				const auto H = [&](const FVector& Way) { return SlonkTerrain::SampleStructureHeightCm(P, (X + Way * (2500.0 / P.RadiusCm)).GetSafeNormal(), 200.0); };
				const FPlanetTerrainSample S = SlonkTerrain::SampleStructure(P, X, 200.0);
				if (S.bWater || S.Held > 0.f) { continue; }
				Mine.Add(FMath::Sqrt(FMath::Square(H(E) - H(-E)) + FMath::Square(H(Nn) - H(-Nn))) / 5000.0);
			}
			FScopeLock Hold(&Lock);
			Slopes.Append(Mine);
		});
		Slopes.Sort();
		if (Slopes.Num() < 5000) { AddError(TEXT("too few hillsides to look at")); return false; }
		High[g] = Slopes[(int32)(0.99 * Slopes.Num())];
		int32 Over = 0;
		for (const double X : Slopes) { Over += X > 1.0 ? 1 : 0; }
		Steep[g] = 100.0 * Over / Slopes.Num();
	}
	AddInfo(FString::Printf(TEXT("hillsides in the ranges, at a face's middle, by an edge's and by a corner: one in a hundred steeper than %.3f, %.3f and %.3f; over 45 degrees %.2f%%, %.2f%% and %.2f%%"), High[0], High[1], High[2], Steep[0], Steep[1], Steep[2]));
	// (The steepest hundredth within a fifth. It was within an eighth till the ranges' bare rock came to stand up to three quarters
	// steeper than the rest may, and a massif of hard rock steeper yet (SlonkAlpine::ScarpLimit, 2027-01-01): one of those among these 64 places by an edge makes it 13%
	// there, and on four worlds of 96 places it is 11% at the most. Counted in steps, the slopes come to 29% and 36%, and the share
	// over 45 degrees to 3% and 5%.)
	TestTrue(TEXT("hillsides stand as steep by an edge and a corner as at a face's middle"), FMath::Max(High[1], High[2]) < 1.2 * High[0] && FMath::Max(Steep[1], Steep[2]) < 0.8);
	// ---- a small world's tiles, each worked out whole: two side by side by a corner the same where they overlap (each by its own
	// middle's steps, one cell in seventeen had its valleys off by a tenth of their depth and more) ----
	{
		FPlanetTerrainParams Q = P;
		Q.Land.Reset(); Q.Detail.Reset();
		// (Cells of 1.2 km, as such a world has in the game: of ones much wider, its hollows run past a tile's margin.)
		Q.RadiusCm = 4.0e7;
		Q.ReliefCm = SlonkTerrain::ReliefForRadius(0.0016, Q.RadiusCm); Q.OceanDepthCm = SlonkTerrain::ReliefForRadius(0.0008, Q.RadiusCm);
		Q.CanyonDepthCm = SlonkTerrain::ScaleWithWorld(1.6e5, Q.RadiusCm); Q.CanyonWidthCm = SlonkTerrain::ScaleWithWorld(1.6e6, Q.RadiusCm);
		const TSharedRef<FLandModel, ESPMode::ThreadSafe> Mq = SlonkLand::Build(Q, 512);
		SlonkLand::Erode(*Mq, Q, FErosionSettings::For(1024));
		Q.Land = Mq;
		const TSharedRef<FLandDetailTiles, ESPMode::ThreadSafe> Tiles = MakeShared<FLandDetailTiles, ESPMode::ThreadSafe>(Q, 64, FLandDetailTiles::EKind::Detail);
		int32 Pairs = 0, Shared = 0, Unlike = 0;
		for (int32 t = 0; t < 4000 && Pairs < 6; ++t)
		{
			const FVector D = SlonkTerrain::CubeDir(t % 6, (R.FRand() < 0.5f ? -1.0 : 1.0) * R.FRandRange(0.85f, 0.95f), (R.FRand() < 0.5f ? -1.0 : 1.0) * R.FRandRange(0.85f, 0.95f));
			{
				SlonkLand::FNoDetailTiles NoTiles;
				const FPlanetTerrainSample S = SlonkTerrain::SampleStructure(Q, D, 2.0e4);
				if (S.bWater || S.HeightCm < 5.0e3) { continue; }
			}
			int32 F = 0, Tx = 0, Ty = 0;
			Tiles->TileOf(D, F, Tx, Ty);
			const auto A = Tiles->MakeTileForCheck(F, Tx, Ty), B = Tiles->MakeTileForCheck(F, Tx + (Tx > 0 ? -1 : 1), Ty);
			++Pairs;
			for (int32 k = 0; k < A.S * A.S; ++k)
			{
				const int32 X = A.X0 + k % A.S - B.X0, Y = A.Y0 + k / A.S - B.Y0;
				if (X < 0 || Y < 0 || X >= B.S || Y >= B.S) { continue; }
				++Shared; Unlike += FMath::Abs(A.Detail[k] - B.Detail[Y * B.S + X]) > 0.1f ? 1 : 0;
			}
		}
		AddInfo(FString::Printf(TEXT("a world of 400 km, by its cube's corners: %d pairs of tiles side by side, %d cells in both, %d of them unlike by over a tenth"), Pairs, Shared, Unlike));
		TestTrue(TEXT("a small world's tiles agree where they overlap (at 199 places in 200)"), Pairs == 6 && Shared >= 50000 && Unlike * 200 <= Shared);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkLandLakesTest, "Slonk.Land.Lakes", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FSlonkLandLakesTest::RunTest(const FString& Parameters)
{
	// Lakes on the land shaped by its water: their shores in and out by its valleys and ribs, where the land model has each a
	// smooth outline; none of their water past that outline, nor any ground by it lying under it; most of each lake left, of
	// whatever size; what runs into them and out of them joined to them still; and the salt pans flat and white.
	using namespace SlonkLandShapeTestHelpers;
	constexpr int32 N = 256, NC = 6 * N * N;
	SlonkLand::FWaitForDetailTiles Wait;
	auto Make = [](const FPlanetTerrainParams& P)
	{
		const TSharedRef<FLandModel, ESPMode::ThreadSafe> M = SlonkLand::Build(P, N);
		SlonkLand::Erode(*M, P, FErosionSettings::For(1024));
		FPlanetTerrainParams W = P;
		W.Land = M;
		return W;
	};
	auto DirOf = [](const FLandModel& M, int32 C) { return M.CellDir(C / (N * N), C % N, (C % (N * N)) / N); };
	/** A square of points about a direction, S a side and so far apart, cm, as the land model has its lakes and as the land shaped has them. */
	struct FAt { uint8 Was = 0, Now = 0; float H = 0.f, Level = 0.f; double Range = 0.0; };
	struct FSquare
	{
		FVector Up, E, Nn;
		int32 S = 0;
		double Cm = 0.0, R = 0.0;
		TArray<FAt> At;
		FVector DirAt(double I, double J) const { return (Up + (E * (I - 0.5 * S) + Nn * (J - 0.5 * S)) * (Cm / R)).GetSafeNormal(); }
		/** The largest body of water (Now or Was) in it: 1 at each of its points. */
		TArray<uint8> Main(bool bNow) const
		{
			TArray<int32> Of;
			Of.Init(-1, S * S);
			TArray<int32> Best, Q;
			for (int32 k = 0; k < S * S; ++k)
			{
				if (Of[k] >= 0 || !(bNow ? At[k].Now : At[k].Was)) { continue; }
				Q.Reset(); Q.Add(k); Of[k] = k;
				for (int32 h = 0; h < Q.Num(); ++h)
				{
					for (int32 n = 0; n < 4; ++n)
					{
						const int32 a = Q[h] % S + (n == 0) - (n == 1), b = Q[h] / S + (n == 2) - (n == 3), o = b * S + a;
						if (a >= 0 && b >= 0 && a < S && b < S && Of[o] < 0 && (bNow ? At[o].Now : At[o].Was)) { Of[o] = k; Q.Add(o); }
					}
				}
				if (Q.Num() > Best.Num()) { Best = Q; }
			}
			TArray<uint8> Out;
			Out.Init(0, S * S);
			for (const int32 k : Best) { Out[k] = 1; }
			return Out;
		}
	};
	auto Look = [](const FPlanetTerrainParams& Bare, const FPlanetTerrainParams& New, const FVector& Up, int32 S, double Cm, float Level)
	{
		FSquare Q;
		Q.Up = Up; Q.S = S; Q.Cm = Cm; Q.R = New.RadiusCm;
		Q.E = FVector::CrossProduct(FMath::Abs(Up.Z) < 0.9 ? FVector(0, 0, 1) : FVector(1, 0, 0), Up).GetSafeNormal();
		Q.Nn = FVector::CrossProduct(Up, Q.E);
		Q.At.SetNum(S * S);
		ParallelFor(S * S, [&](int32 k)
		{
			const FVector D = Q.DirAt(k % S, k / S);
			const FPlanetTerrainSample A = SlonkTerrain::SampleStructure(Bare, D, 1.0e4), B = SlonkTerrain::SampleStructure(New, D, 1.0e4);
			// (One lake's: at its level.)
			auto Of = [Level](const FPlanetTerrainSample& X) { return X.bLakeWater && (Level <= 0.f || FMath::Abs(X.WaterCm - Level) < 100.0) ? 1 : 0; };
			Q.At[k] = { (uint8)Of(A), (uint8)Of(B), (float)B.HeightCm, (float)B.WaterCm, B.Mountain };
		});
		return Q;
	};

	const FPlanetTerrainParams W = Make(SmallEarth());
	const FLandModel& M = *W.Land;
	if (!TestTrue(TEXT("a land model with water"), M.HasWater())) { return false; }
	FPlanetTerrainParams New = W, Bare = W;
	New.Detail = MakeShared<FLandDetailTiles, ESPMode::ThreadSafe>(W, 64, FLandDetailTiles::EKind::Shaped);
	Bare.bSmallValleys = false;
	// (The checks only read the land, so they run side by side.)
	SlonkTests::FAsides Aside;
	// ---- lakes of every size, whole: their cells found from one to the next ----
	Aside([&]()
	{
		struct FLake { TArray<int32> Cells; };
		TArray<FLake> All;
		TBitArray<> Had(false, NC);
		for (int32 C = 0; C < NC; ++C)
		{
			if (Had[C] || M.Lake[C] < 100.f || M.Surface[C] <= 0.f || (M.LakeKind.IsValidIndex(C) && M.LakeKind[C] == 2)) { continue; }
			FLake L;
			L.Cells.Add(C); Had[C] = true;
			for (int32 h = 0; h < L.Cells.Num(); ++h)
			{
				for (int32 K = 0; K < 8; ++K)
				{
					const int32 O = M.Neighbour(L.Cells[h], K);
					if (O >= 0 && !Had[O] && M.Lake[O] >= 100.f && FMath::Abs(M.Surface[O] - M.Surface[C]) < 50.f) { Had[O] = true; L.Cells.Add(O); }
				}
			}
			All.Add(MoveTemp(L));
		}
		constexpr int32 Sizes[5] = { 1, 2, 4, 10, 40 };
		int32 Past = 0, Under = 0, Beside = 0, Longer = 0, Hilly = 0, Num = 0, Poor = 0, Wet = 0, WetWas = 0;
		TArray<FVector> Shores;
		TArray<double> ShoreLevels;
		for (int32 z = 0; z < 4; ++z)
		{
			double Kept = 0.0, Least = 1.0, LongerBy = 0.0;
			int32 Seen = 0;
			TArray<const FLake*> Sized;
			for (int32 q = 0; q < All.Num(); ++q)
			{
				const FLake& L = All[(int32)(((int64)q * 7919LL + 13) % All.Num())];
				if (L.Cells.Num() >= Sizes[z] && L.Cells.Num() < Sizes[z + 1]) { Sized.Add(&L); }
			}
			SlonkTests::FirstOf<FSquare>(Sized.Num(), 7, [&](int32 q)
			{
				const FLake& L = *Sized[q];
				FVector Mid = FVector::ZeroVector;
				for (const int32 C : L.Cells) { Mid += DirOf(M, C); }
				Mid = Mid.GetSafeNormal();
				double Far = 0.0;
				for (const int32 C : L.Cells) { Far = FMath::Max(Far, FVector::Dist(Mid, DirOf(M, C)) * W.RadiusCm); }
				const double Half = Far + 1.0e6;
				const int32 S = 240;
				return Look(Bare, New, Mid, S, FMath::Max(2.0 * Half / S, 1.0e4), M.Surface[L.Cells[0]]);
			}, [&](int32, const FSquare& Q)
			{
				const int32 S = Q.S;
				int32 Was = 0, Now = 0, EdgeWas = 0, EdgeNow = 0;
				double Range = 0.0;
				for (int32 k = 0; k < S * S; ++k)
				{
					const FAt& A = Q.At[k];
					Was += A.Was; Now += A.Now; Past += A.Now && !A.Was ? 1 : 0;
					Range += A.Was ? A.Range : 0.0;
					for (int32 n = 0; n < 2; ++n)
					{
						if (n == 0 ? k % S == S - 1 : k / S == S - 1) { continue; }
						const FAt& O = Q.At[k + (n == 0 ? 1 : S)];
						EdgeWas += A.Was != O.Was ? 1 : 0;
						if (A.Now == O.Now) { continue; }
						++EdgeNow; ++Beside;
						const FAt& Wt = A.Now ? A : O;
						const FAt& Dry = A.Now ? O : A;
						Under += Dry.H < Wt.Level - 100.f ? 1 : 0;
						if (Beside % 3 == 0) { Shores.Add(Q.DirAt(k % S, k / S)); ShoreLevels.Add(Wt.Level); }
					}
				}
				// (One too small to be seen on such a square says nothing.)
				if (Was < 100) { return false; }
				const double Left = (double)Now / Was, By = (double)EdgeNow / FMath::Max(EdgeWas, 1);
				++Seen; ++Num; Kept += Left; Least = FMath::Min(Least, Left); LongerBy += By;
				Poor += Left < 0.6 ? 1 : 0; Wet += Now; WetWas += Was;
				if (Range / Was > 0.1) { ++Hilly; Longer += By > 1.25 ? 1 : 0; }
				return true;
			});
			AddInfo(FString::Printf(TEXT("lakes of %d to %d cells: %d looked at, %.2f of their water left on the mean, %.2f of the one that lost the most; shores %.2f times as long"), Sizes[z], Sizes[z + 1] - 1, Seen, Kept / FMath::Max(Seen, 1), Least, LongerBy / FMath::Max(Seen, 1)));
			TestTrue(FString::Printf(TEXT("lakes of %d cells and more: four fifths of their water left on the mean"), Sizes[z]), Seen == 0 || Kept >= 0.8 * Seen);
		}
		AddInfo(FString::Printf(TEXT("%d lakes in all: %d with under three fifths of their water left; %d places of water past the model's of %d; %d of %d by it under it; %d of %d among hills with shores a quarter longer"), Num, Poor, Past, Wet, Under, Beside, Longer, Hilly));
		TestTrue(TEXT("lakes to look at, some of them among hills"), Num >= 16 && Hilly >= 5);
		TestTrue(TEXT("few that lost two fifths of it and more"), Poor * 10 <= Num);
		TestTrue(TEXT("the shores of lakes among hills in and out by the land, a quarter longer and more at three in four of them"), Longer * 4 >= Hilly * 3);
		TestTrue(TEXT("none of their water past where the model has it"), Past * 1000 <= Wet);
		TestTrue(TEXT("nor ground beside it a metre and more under it"), Under * 300 <= Beside);
		// ---- and as it is drawn close to, with the crags and ledges of its steep rock (SlonkTerrain::FLedgeTune), which stand and lie
		// tens of metres off the hillside: no dry ground by a lake, or by a river near one, under its water, and no jump where the water
		// stops being beside it ----
		{
			SlonkTerrain::FLedgeTune With, None;
			None.Amount = 0.0;
			struct FTally { int32 Dry = 0, Ledged = 0, Low = 0, LowOwn = 0, Jumps = 0, Rocky = 0, Free = 0; double Deepest = 0.0, Jump = 0.0; };
			TArray<FTally> Of;
			Of.SetNum(FMath::Min(Shores.Num(), 6000));
			ParallelFor(Of.Num(), [&](int32 i)
			{
				FTally& T = Of[i];
				const int32 Shore = (int32)(((int64)i * 7919LL) % Shores.Num());
				const FVector D0 = Shores[Shore];
				const FVector E = FVector::CrossProduct(D0, FMath::Abs(D0.Z) < 0.9 ? FVector::ZAxisVector : FVector::XAxisVector).GetSafeNormal(), Nn = FVector::CrossProduct(D0, E);
				const double A = UE_DOUBLE_TWO_PI * ((i * 0.6180339887) - FMath::FloorToDouble(i * 0.6180339887));
				const auto Read = [&](double Cm, bool bWith)
				{
					const SlonkTerrain::FLedgeTuneHere Here(bWith ? With : None);
					return SlonkTerrain::Sample(New, (D0 + (E * FMath::Cos(A) + Nn * FMath::Sin(A)) * (Cm / New.RadiusCm)).GetSafeNormal(), 100.0);
				};
				double Before = 0.0;
				bool bBefore = false;
				for (int32 j = 0; j < 40; ++j)
				{
					// (Out to 400 m from the shore.)
					const double Cm = j * 1000.0;
					const FPlanetTerrainSample B = Read(Cm, true), Bn = Read(Cm, false);
					if (B.bWater || Bn.bWater) { bBefore = false; continue; }
					const double Moved = B.HeightCm - Bn.HeightCm;
					++T.Dry; T.Ledged += FMath::Abs(Moved) > 100.0 ? 1 : 0;
					if (B.ShoreCm > 0.0 && B.ShoreW > 0.5f && Bn.HeightCm >= B.ShoreCm && B.HeightCm < B.ShoreCm - 20.0) { ++T.Low; T.Deepest = FMath::Max(T.Deepest, B.ShoreCm - B.HeightCm); }
					// (And all the way out by the lake's own level, whatever the sample says of the water beside it.)
					const double Own = ShoreLevels[Shore];
					if (Bn.HeightCm >= Own && B.HeightCm < Own - 30.0) { ++T.LowOwn; T.Deepest = FMath::Max(T.Deepest, Own - B.HeightCm); }
					// (And what they may do on any rock over a lake so near as to hold it in full, whether a ledge comes there or not:
					// few do just where the shore's own say has given out.)
					// (The rock and the height the ledges go by: the land's own, before they and its fine relief are on it.)
					const FVector Here = (D0 + (E * FMath::Cos(A) + Nn * FMath::Sin(A)) * (Cm / New.RadiusCm)).GetSafeNormal();
					const FPlanetTerrainSample Own0 = SlonkTerrain::SampleStructure(New, Here, 100.0);
					double Lv = 0.0;
					if (!Own0.bWater && Own0.Rock > 0.25f && New.Land->LakeNearAt(Here, Lv) > 0.999 && Own0.HeightCm >= Lv) { ++T.Rocky; T.Free += Own0.LowerCm > Own0.HeightCm - Lv + 100.0 ? 1 : 0; }
					// (Halved down between two places that moved unlike each other: a cliff's difference comes down with it.)
					if (bBefore && FMath::Abs(Moved - Before) > 400.0)
					{
						double Lo = Cm - 1000.0, Hi = Cm, MLo = Before, MHi = Moved;
						bool bDry = true;
						while (Hi - Lo > 0.01 && bDry)
						{
							const double Mid = 0.5 * (Lo + Hi);
							const FPlanetTerrainSample C = Read(Mid, true), Cn = Read(Mid, false);
							bDry = !C.bWater && !Cn.bWater;
							const double M0 = C.HeightCm - Cn.HeightCm;
							if (FMath::Abs(M0 - MLo) > FMath::Abs(MHi - M0)) { Hi = Mid; MHi = M0; } else { Lo = Mid; MLo = M0; }
						}
						if (bDry) { T.Jump = FMath::Max(T.Jump, FMath::Abs(MHi - MLo)); T.Jumps += FMath::Abs(MHi - MLo) > 30.0 ? 1 : 0; }
					}
					Before = Moved; bBefore = true;
				}
			});
			FTally Sum;
			for (const FTally& T : Of) { Sum.Dry += T.Dry; Sum.Ledged += T.Ledged; Sum.Low += T.Low; Sum.LowOwn += T.LowOwn; Sum.Jumps += T.Jumps; Sum.Rocky += T.Rocky; Sum.Free += T.Free; Sum.Deepest = FMath::Max(Sum.Deepest, T.Deepest); Sum.Jump = FMath::Max(Sum.Jump, T.Jump); }
			AddInfo(FString::Printf(TEXT("%d places on dry ground within 400 m of a shore, %d of them moved over a metre by the ledges: %d put under the water beside them and %d under the lake's own level (%.1f m at the most), %d jumps (%.1f m at the most)"), Sum.Dry, Sum.Ledged, Sum.Low, Sum.LowOwn, Sum.Deepest / 100.0, Sum.Jumps, Sum.Jump / 100.0));
			AddInfo(FString::Printf(TEXT("rock over a lake whose shore is near: %d places, at %d of them the ledges may go down past its level"), Sum.Rocky, Sum.Free));
			TestTrue(TEXT("ledges by the shores to look at"), Sum.Ledged >= 200);
			TestTrue(TEXT("rock by a lake may be taken no lower than its level by them"), Sum.Rocky >= 2000 && Sum.Free == 0);
			TestEqual(TEXT("no dry ground put under the water beside it by them"), Sum.Low, 0);
			TestEqual(TEXT("nor under the lake's own level within 400 m of its shore"), Sum.LowOwn, 0);
			TestEqual(TEXT("nor any jump where they are held off it"), Sum.Jumps, 0);
		}
	});
	// ---- the land beside them: each valley's ground has a way out to the water, or it stands at whatever height its neighbours' run on to ----
	Aside([&]()
	{
		const TSharedPtr<const FLandValleys, ESPMode::ThreadSafe> Shared = MakeShared<FLandValleys, ESPMode::ThreadSafe>(W);
		for (int32 Gr = 0; Gr < 2; ++Gr)
		{
			const double Cm = FLandDetailTiles::CellCm * (double)(1 << (2 * Gr)), NodeU = (Cm / W.RadiusCm) / (UE_DOUBLE_PI * 0.25);
			const FLandGrounds G(W, Cm, Shared);
			TArray<int32> By;
			for (int32 K = 0; K < NC && By.Num() < 24; ++K)
			{
				const int32 C = (int32)(((int64)K * 7919LL + 13) % NC);
				if (M.Lake[C] >= 100.f && M.Surface[C] > 0.f) { By.Add(C); }
			}
			SlonkTests::SideBySide(By.Num(), [&](int32 q)
			{
				const int32 C = By[q];
				int32 F = 0;
				double U = 0.0, V = 0.0;
				SlonkTerrain::FaceUV(DirOf(M, C), F, U, V);
				TArray<float> H;
				TArray<uint8> Sh;
				G.Shape(F, FMath::FloorToInt32((U + 1.0) / NodeU - 0.5) - 80, FMath::FloorToInt32((V + 1.0) / NodeU - 0.5) - 80, 160, H, Sh);
			});
			AddInfo(FString::Printf(TEXT("the land by %d lakes, cells of %.0f m: %lld of %lld with no way out to the water"), By.Num(), Cm / 100.0, G.NumShutIn(), G.NumCells()));
			TestTrue(TEXT("the land by lakes drains: but 1 cell in 2000"), G.NumCells() > 100000 && G.NumShutIn() * 2000 <= G.NumCells());
		}
	});
	// ---- the rivers into them and out of them: from where each came to the lake, or left it, the lake's main water is as near as it was ----
	Aside([&]()
	{
		int32 Num = 0, Parted = 0, PartedWas = 0, Newly = 0;
		double Most = 0.0;
		TArray<int32> Meets;
		for (int32 K = 0; K < NC; ++K)
		{
			const int32 C = (int32)(((int64)K * 7919LL + 13) % NC), R = M.DownOf(C);
			if (R < 0 || !M.IsRiver(C) || (M.Lake[C] >= 100.f) == (M.Lake[R] >= 100.f)) { continue; }
			const int32 L = M.Lake[C] >= 100.f ? C : R;
			if (M.LakeKind.IsValidIndex(L) && M.LakeKind[L] == 2) { continue; }
			Meets.Add(C);
		}
		/** How far from there to the lake's main water, cm: as the model has it, and on the land shaped. */
		struct FMeet { double Was = 1.0e9, Now = 1.0e9; };
		SlonkTests::FirstOf<FMeet>(Meets.Num(), 48, [&](int32 q)
		{
			const int32 C = Meets[q], L = M.Lake[C] >= 100.f ? C : M.DownOf(C);
			// (Where along its course the lake's water, as the model has it, begins or ends.)
			double T = -1.0;
			for (int32 s = 1; s <= 64 && T < 0.0; ++s)
			{
				const double A = L == C ? 1.0 - (double)s / 64.0 : (double)s / 64.0;
				if (SlonkTerrain::SampleStructure(Bare, M.RiverPoint(C, A), 1.0e4).bLakeWater) { T = A; }
			}
			if (T < 0.0) { return FMeet(); }
			const FSquare Q = Look(Bare, New, M.RiverPoint(C, T), 160, 1.0e4, M.Surface[L]);
			auto Off = [&](bool bNow)
			{
				const TArray<uint8> Main = Q.Main(bNow);
				double Near = 1.0e9;
				for (int32 k = 0; k < Q.S * Q.S; ++k) { if (Main[k]) { Near = FMath::Min(Near, FMath::Sqrt(FMath::Square(k % Q.S - 0.5 * Q.S) + FMath::Square(k / Q.S - 0.5 * Q.S)) * Q.Cm); } }
				return Near;
			};
			return FMeet{ Off(false), Off(true) };
		}, [&](int32, const FMeet& Meet)
		{
			const double Was = Meet.Was, Now = Meet.Now;
			if (Was > 1.0e8) { return false; }
			++Num;
			PartedWas += Was > 3.0e4 ? 1 : 0; Parted += Now > 3.0e4 ? 1 : 0;
			if (Now > 3.0e4 && Was <= 3.0e4) { ++Newly; Most = FMath::Max(Most, Now); }
			return true;
		});
		AddInfo(FString::Printf(TEXT("%d rivers into lakes and out of them: %d over 300 m from its main water (%d as the model has it), %d of them newly, by %.0f m at the most"), Num, Parted, PartedWas, Newly, Most / 100.0));
		TestTrue(TEXT("rivers into lakes and out of them stay joined to them: but 1 in 20"), Num >= 20 && Newly * 20 <= Num);
	});
	// ---- a dry world's salt pans: as flat and as white as they are with no land shaped about them ----
	Aside([&]()
	{
		FPlanetTerrainParams P = SmallEarth();
		P.ReliefCm = SlonkTerrain::ReliefForRadius(0.002, P.RadiusCm);
		P.SeaLevel = 0.05f; P.ContinentScale = 2.2f; P.Mountains = 0.5f; P.Canyons = 0.3f; P.Moisture = 0.12f; P.Craters = 0.f;
		const FPlanetTerrainParams Dry = Make(P);
		const FLandModel& Md = *Dry.Land;
		FPlanetTerrainParams DryNew = Dry, DryBare = Dry;
		DryNew.Detail = MakeShared<FLandDetailTiles, ESPMode::ThreadSafe>(Dry, 64, FLandDetailTiles::EKind::Shaped);
		DryBare.bSmallValleys = false;
		TArray<int32> Pans;
		std::atomic<int64> Was{ 0 }, Now{ 0 };
		for (int32 K = 0; K < NC && Pans.Num() < 12; ++K)
		{
			const int32 C = (int32)(((int64)K * 7919LL + 13) % NC);
			if (Md.LakeKind.IsValidIndex(C) && Md.LakeKind[C] == 2 && Md.Surface[C] > 0.f) { Pans.Add(C); }
		}
		SlonkTests::SideBySide(Pans.Num(), [&](int32 q)
		{
			const int32 C = Pans[q];
			const FVector Up = DirOf(Md, C), E = FVector::CrossProduct(FMath::Abs(Up.Z) < 0.9 ? FVector(0, 0, 1) : FVector(1, 0, 0), Up).GetSafeNormal(), Nn = FVector::CrossProduct(Up, E);
			std::atomic<int32> A{ 0 }, B{ 0 };
			ParallelFor(96 * 96, [&](int32 k)
			{
				const FVector D = (Up + (E * (k % 96 - 48) + Nn * (k / 96 - 48)) * (1.5e4 / Dry.RadiusCm)).GetSafeNormal();
				A += SlonkTerrain::SampleStructure(DryBare, D, 1.0e4).Salt > 0.5f ? 1 : 0;
				B += SlonkTerrain::SampleStructure(DryNew, D, 1.0e4).Salt > 0.5f ? 1 : 0;
			});
			Was += A.load(); Now += B.load();
		});
		AddInfo(FString::Printf(TEXT("%d salt pans on a dry world: %.0f km2 of crust, %.0f with no land shaped about them"), Pans.Num(), Now.load() * 0.0225, Was.load() * 0.0225));
		TestTrue(TEXT("salt pans to look at"), Pans.Num() >= 4 && Was > 1000);
		TestTrue(TEXT("nine tenths of their crust and more on the land shaped"), Now * 10 >= Was * 9);
	});
	Aside.Wait();
	return true;
}

#endif
