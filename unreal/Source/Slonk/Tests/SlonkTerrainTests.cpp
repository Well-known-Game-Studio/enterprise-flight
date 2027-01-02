// Slonk - automation tests for the rocks and plants on the ground (TerrainScatter.h), built the way a chunk build
// builds them, without a world. Under "Slonk.Terrain."; tools/run_tests.sh runs them headless.

#include "Misc/AutomationTest.h"
#include "HAL/IConsoleManager.h"
#include "../PlanetTerrain.h"
#include "../ScatterSpot.h"
#include "../SurfaceGeology.h"
#include "../PlanetTerrainComponent.h"
#include "../PlanetCities.h"
#include "../TerrainScatter.h"
#include "../PlanetInstancesComponent.h"
#include "../PlantMeshes.h"
#include "../PlanetBody.h"
#include "../WorldGenome.h"
#include "../ScienceScannerComponent.h"
#include "../LandModel.h"
#include "../LandDetail.h"
#include "Engine/StaticMesh.h"
#include "StaticMeshResources.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Async/ParallelFor.h"

#if WITH_DEV_AUTOMATION_TESTS

#ifndef SLONK_TEST_FLAGS
#define SLONK_TEST_FLAGS (EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
#endif

namespace
{
	/** An Earth-sized world with ranges, canyons and strata. */
	FPlanetTerrainParams RockWorld()
	{
		FPlanetTerrainParams P;
		P.Seed = FVector(3.1, 7.7, 1.3);
		P.Canyons = 0.6f;
		P.Strata = 0.6f;
		P.Mountains = 0.7f;
		// Its 38 km of relief would put most of the land under an Earth's 5 km snowline; at half the relief the snow
		// keeps to the heights, as the rocks these tests look for were placed under.
		P.SnowlineCm = 0.5 * P.ReliefCm;
		return P;
	}

	/** Directions spread evenly over the globe. */
	FVector Fibonacci(int32 i, int32 N)
	{
		const double Z = 1.0 - 2.0 * (i + 0.5) / N;
		const double Rr = FMath::Sqrt(FMath::Max(1.0 - Z * Z, 0.0));
		const double A = i * UE_DOUBLE_PI * (3.0 - FMath::Sqrt(5.0));
		return FVector(Rr * FMath::Cos(A), Rr * FMath::Sin(A), Z);
	}

	/** Dry rocky slopes, best first: where the talus, and the boulders on it, lie. */
	TArray<FVector> RockySpots(const FPlanetTerrainParams& P, int32 Count)
	{
		struct FSpot { FVector Dir; double Score; };
		TArray<FSpot> Spots;
		const int32 N = 3000;
		for (int32 i = 0; i < N; ++i)
		{
			const FVector Dir = Fibonacci(i, N);
			const FPlanetTerrainSample S = SlonkTerrain::Sample(P, Dir, 200.0);
			if (S.bWater || S.Ice > 0.1f || S.Slope < 0.22f || S.Slope > 0.6f) { continue; }
			Spots.Add({ Dir, (double)S.Rock + (1.0 - S.Wet) * 0.3 });
		}
		Spots.Sort([](const FSpot& A, const FSpot& B) { return A.Score > B.Score; });
		TArray<FVector> Out;
		for (int32 i = 0; i < Spots.Num() && Out.Num() < Count; ++i) { Out.Add(Spots[i].Dir); }
		return Out;
	}

	/** The coarsest depth whose chunks carry a class that rides on chunks up to EdgeCm across. */
	int32 DepthFor(const FPlanetTerrainParams& P, double EdgeCm)
	{
		return FMath::CeilToInt32(FMath::Log2(P.RadiusCm * UE_DOUBLE_HALF_PI / EdgeCm));
	}
	/** The coarsest depth whose chunks carry boulders (their class rides on chunks to 260 m). */
	int32 BoulderDepth(const FPlanetTerrainParams& P) { return DepthFor(P, 26000.0); }

	struct FRocks
	{
		TArray<FTransform> Xf[SlonkScatter::NumMeshes];
		TArray<double> Drawn[SlonkScatter::NumMeshes];
		FVector Origin = FVector::ZeroVector;
		int32 Num() const { int32 N = 0; for (const TArray<FTransform>& T : Xf) { N += T.Num(); } return N; }
		int32 NumPlants() const { int32 N = 0; for (int32 M = SlonkScatter::FirstPlant; M < SlonkScatter::FirstLandmark; ++M) { N += Xf[M].Num(); } return N; }
	};
	/** A chunk's scatter at the terrain's default grid (64 steps a side), or at another the component allows. */
	FRocks Build(const FPlanetTerrainParams& P, const FScatterSettings& S, int32 Face, int32 Depth, int64 X, int64 Y, int32 Steps = 64)
	{
		FRocks R;
		UPlanetTerrainComponent::BuildChunkScatterForTest(P, S, Face, Depth, X, Y, Steps, R.Xf, R.Drawn, &R.Origin);
		return R;
	}

	/** Living settings: grass, bushes and forest as on an Earth-like world. */
	FScatterSettings Living()
	{
		FScatterSettings S;
		S.Life = 1.f;
		return S;
	}

	/** Moist lowlands, level enough for the meadows and the woods, wettest first. */
	TArray<FVector> GreenSpots(const FPlanetTerrainParams& P, int32 Count)
	{
		struct FSpot { FVector Dir; double Score; };
		TArray<FSpot> Spots;
		const int32 N = 3000;
		for (int32 i = 0; i < N; ++i)
		{
			const FVector Dir = Fibonacci(i, N);
			const FPlanetTerrainSample S = SlonkTerrain::Sample(P, Dir, 200.0);
			if (S.bWater || S.Ice > 0.05f || S.Slope > 0.2f || S.HeightCm > 2.0e5 || S.Rock > 0.3f || FMath::Abs(Dir.Z) > 0.6) { continue; }
			Spots.Add({ Dir, (double)S.Wet });
		}
		Spots.Sort([](const FSpot& A, const FSpot& B) { return A.Score > B.Score; });
		TArray<FVector> Out;
		for (int32 i = 0; i < Spots.Num() && Out.Num() < Count; ++i) { Out.Add(Spots[i].Dir); }
		return Out;
	}
	constexpr int32 TreeMeshes[2] = { SlonkScatter::PlantMesh(EPlant::Broadleaf), SlonkScatter::PlantMesh(EPlant::Conifer) };
	/** Boulders only: wider than any stone. */
	int32 CountBoulders(const FRocks& R)
	{
		int32 N = 0;
		for (const TArray<FTransform>& T : R.Xf) { for (const FTransform& X : T) { N += X.GetScale3D().X >= 1.19 ? 1 : 0; } }
		return N;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkTerrainRocksNestTest, "Slonk.Terrain.RocksNest", SLONK_TEST_FLAGS)
bool FSlonkTerrainRocksNestTest::RunTest(const FString& Parameters)
{
	// A chunk and its four children find the same boulders, of the same kind and size, in the same place: the rock
	// stays put when the quadtree refines under it, only settling onto the finer mesh.
	const FPlanetTerrainParams P = RockWorld();
	const FScatterSettings S;
	const int32 D = BoulderDepth(P);
	int32 Tried = 0;
	for (const FVector& Dir : RockySpots(P, 8))
	{
		int32 Face; int64 X, Y;
		if (!UPlanetTerrainComponent::ChunkAt(Dir, D, Face, X, Y)) { continue; }
		const FRocks Parent = Build(P, S, Face, D, X, Y);
		if (CountBoulders(Parent) < 10) { continue; }
		++Tried;
		FRocks Kids[4];
		for (int32 c = 0; c < 4; ++c) { Kids[c] = Build(P, S, Face, D + 1, X * 2 + (c & 1), Y * 2 + (c >> 1)); }
		int32 Boulders = 0, Matched = 0;
		for (int32 K = 0; K < SlonkScatter::NumMeshes; ++K)
		{
			for (const FTransform& A : Parent.Xf[K])
			{
				if (A.GetScale3D().X < 1.19) { continue; }
				++Boulders;
				const FVector Ua = A.GetLocation().GetSafeNormal();
				bool bFound = false;
				for (const FRocks& Kid : Kids)
				{
					for (const FTransform& B : Kid.Xf[K])
					{
						// Across the ground, within half its width; the same size to a tenth (the rock field it is
						// sized by is read off the finer grid).
						const double Apart = FMath::Acos(FMath::Clamp(FVector::DotProduct(Ua, B.GetLocation().GetSafeNormal()), -1.0, 1.0)) * P.RadiusCm;
						if (Apart < A.GetScale3D().X * 50.0 && FMath::Abs(B.GetScale3D().X / A.GetScale3D().X - 1.0) < 0.1) { bFound = true; break; }
					}
					if (bFound) { break; }
				}
				Matched += bFound ? 1 : 0;
			}
		}
		const double Fraction = (double)Matched / FMath::Max(Boulders, 1);
		AddInfo(FString::Printf(TEXT("depth %d chunk f%d (%lld, %lld): %d boulders, %d found again on the children (%.0f%%)"), D, Face, X, Y, Boulders, Matched, Fraction * 100.0));
		TestTrue(TEXT("nearly every boulder is found again on the finer chunks"), Fraction >= 0.85);
		if (Tried >= 2) { break; }
	}
	TestTrue(TEXT("found a rocky chunk with boulders to compare"), Tried > 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkTerrainRocksGroundedTest, "Slonk.Terrain.RocksGrounded", SLONK_TEST_FLAGS)
bool FSlonkTerrainRocksGroundedTest::RunTest(const FString& Parameters)
{
	// Every rock sits on the drawn ground, a little buried, never over water; the finest chunks carry pebbles; and
	// the same chunk always carries the same rocks.
	const FPlanetTerrainParams P = RockWorld();
	const FScatterSettings S;
	const TArray<FVector> Spots = RockySpots(P, 3);
	if (!TestTrue(TEXT("found rocky ground"), Spots.Num() > 0)) { return true; }
	const int32 Leaf = FMath::CeilToInt32(FMath::Log2(P.RadiusCm * UE_DOUBLE_HALF_PI / 1700.0));
	int32 Checked = 0, Floating = 0, Sunk = 0, Wet = 0, Pebbles = 0;
	for (const FVector& Dir : Spots)
	{
		for (const int32 D : { BoulderDepth(P) + 1, Leaf })
		{
			int32 Face; int64 X, Y;
			if (!UPlanetTerrainComponent::ChunkAt(Dir, D, Face, X, Y)) { continue; }
			const FRocks R = Build(P, S, Face, D, X, Y);
			const FRocks Again = Build(P, S, Face, D, X, Y);
			for (int32 K = 0; K < SlonkScatter::NumMeshes; ++K)
			{
				TestEqual(TEXT("the same chunk carries the same rocks"), Again.Xf[K].Num(), R.Xf[K].Num());
				for (int32 i = 0; i < R.Xf[K].Num() && i < Again.Xf[K].Num(); ++i)
				{
					if (!R.Xf[K][i].Equals(Again.Xf[K][i], 0.0)) { AddError(TEXT("a rock moved between two builds of one chunk")); break; }
				}
				for (int32 i = 0; i < R.Xf[K].Num(); ++i)
				{
					const FTransform& T = R.Xf[K][i];
					const FVector Sc = T.GetScale3D() * SlonkGroundRocks::UnitCm;
					const double Above = T.GetLocation().Size() - P.RadiusCm - R.Drawn[K][i];
					// The centre stands between a tenth of its height below the drawn surface and half above it, with
					// half a metre's grace for the slope under a tipped rock.
					if (Above > Sc.Z * 0.5 + 50.0) { ++Floating; }
					if (Above < -Sc.Z * 0.6 - 50.0) { ++Sunk; }
					if (SlonkTerrain::Sample(P, T.GetLocation().GetSafeNormal(), 400.0).bWater) { ++Wet; }
					if (Sc.X < 25.0) { ++Pebbles; }
					++Checked;
				}
			}
		}
	}
	AddInfo(FString::Printf(TEXT("%d rocks: %d floating, %d sunk, %d in water, %d pebbles"), Checked, Floating, Sunk, Wet, Pebbles));
	TestTrue(TEXT("rocks were placed"), Checked > 50);
	TestEqual(TEXT("no rock floats over the drawn ground"), Floating, 0);
	TestEqual(TEXT("no rock is buried out of sight"), Sunk, 0);
	TestTrue(TEXT("hardly any rock over water (the field at 4 m against the chunk's grid)"), Wet <= Checked / 100);
	TestTrue(TEXT("the finest chunks carry pebbles"), Pebbles > 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkTerrainRocksTownsTest, "Slonk.Terrain.RocksTowns", SLONK_TEST_FLAGS)
bool FSlonkTerrainRocksTownsTest::RunTest(const FString& Parameters)
{
	// On a world with settlements the rocks keep off the streets and lots: none inside a town's radius.
	const FPlanetTerrainParams P = RockWorld();
	FScatterSettings S;
	S.bCities = true;
	S.Density = 4.f;		// plenty of candidates, so an empty town means the rule held
	FTownSite Town;
	bool bFound = false;
	for (int32 i = 0; i < 400 && !bFound; ++i)
	{
		const FVector Dir = Fibonacci(i, 400);
		if (SlonkTerrain::SampleStructure(P, Dir).bWater) { continue; }
		TArray<FTownSite> Towns;
		SlonkCities::EnumerateTowns(P, SlonkCivs::Colonists(), Dir * P.RadiusCm, 3.0e7, Towns, 8);
		for (const FTownSite& T : Towns) { if (!T.bCity) { Town = T; bFound = true; break; } }
	}
	if (!bFound) { AddWarning(TEXT("no town on the test world; the keep-out rule went unchecked")); return true; }
	auto InTown = [&](const FRocks& R)
	{
		int32 Inside = 0;
		for (const TArray<FTransform>& T : R.Xf)
		{
			for (const FTransform& Xf : T) { Inside += FVector::Dist(Xf.GetLocation().GetSafeNormal() * P.RadiusCm, Town.LocalCm) < Town.RadiusCm ? 1 : 0; }
		}
		return Inside;
	};
	FScatterSettings Wild = S;
	Wild.bCities = false;
	int32 WithRule = 0, WithoutRule = 0;
	// A chunk of boulders and stones, and one of the finest, where the pebbles are thick on level ground.
	for (const int32 D : { BoulderDepth(P) + 2, FMath::CeilToInt32(FMath::Log2(P.RadiusCm * UE_DOUBLE_HALF_PI / 1700.0)) })
	{
		int32 Face; int64 X, Y;
		if (!TestTrue(TEXT("the town's chunk"), UPlanetTerrainComponent::ChunkAt(Town.Dir, D, Face, X, Y))) { continue; }
		WithRule += InTown(Build(P, S, Face, D, X, Y));
		WithoutRule += InTown(Build(P, Wild, Face, D, X, Y));
	}
	AddInfo(FString::Printf(TEXT("town of radius %.0f m: %d rocks inside it, %d without the rule"), Town.RadiusCm / 100.0, WithRule, WithoutRule));
	TestTrue(TEXT("the same ground would carry rocks without the rule"), WithoutRule > 0);
	TestEqual(TEXT("no rocks inside the town"), WithRule, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkTerrainPlantsLifeTest, "Slonk.Terrain.PlantsLife", SLONK_TEST_FLAGS)
bool FSlonkTerrainPlantsLifeTest::RunTest(const FString& Parameters)
{
	// The same moist lowland chunks grow grass, bushes and trees on a living world, and nothing on a dead one or one
	// without air.
	const FPlanetTerrainParams P = RockWorld();
	FPlanetTerrainParams Airless = P;
	Airless.bAirless = true;
	FScatterSettings Dead;
	const TArray<FVector> Spots = GreenSpots(P, 4);
	if (!TestTrue(TEXT("found moist lowland"), Spots.Num() > 0)) { return true; }
	int32 Grown = 0, OnDead = 0, OnAirless = 0, Grass = 0, Shrubs = 0, Trees = 0;
	for (const FVector& Dir : Spots)
	{
		// A tree chunk, a bush chunk and a grass chunk over the spot.
		for (const int32 D : { DepthFor(P, 31000.0), DepthFor(P, 8000.0), DepthFor(P, 1700.0) })
		{
			int32 Face; int64 X, Y;
			if (!UPlanetTerrainComponent::ChunkAt(Dir, D, Face, X, Y)) { continue; }
			const FRocks R = Build(P, Living(), Face, D, X, Y);
			Grown += R.NumPlants();
			Grass += R.Xf[SlonkScatter::PlantMesh(EPlant::Grass)].Num();
			Shrubs += R.Xf[SlonkScatter::PlantMesh(EPlant::Shrub)].Num();
			for (const int32 T : TreeMeshes) { Trees += R.Xf[T].Num(); }
			OnDead += Build(P, Dead, Face, D, X, Y).NumPlants();
			OnAirless += Build(Airless, Living(), Face, D, X, Y).NumPlants();
		}
	}
	AddInfo(FString::Printf(TEXT("%d plants on a living world (%d grass, %d bushes, %d trees); %d with no life, %d without air"), Grown, Grass, Shrubs, Trees, OnDead, OnAirless));
	TestTrue(TEXT("grass grows on the moist lowland"), Grass > 0);
	TestTrue(TEXT("bushes grow there"), Shrubs > 0);
	TestTrue(TEXT("and trees"), Trees > 0);
	TestEqual(TEXT("nothing grows on a dead world"), OnDead, 0);
	TestEqual(TEXT("nothing grows without air"), OnAirless, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkTerrainTreesNestTest, "Slonk.Terrain.TreesNest", SLONK_TEST_FLAGS)
bool FSlonkTerrainTreesNestTest::RunTest(const FString& Parameters)
{
	// A tree a coarse chunk carries is carried again by its four children, of the same kind and size, in the same
	// place, and stands in the drawn ground: its foot below the surface, its trunk not lost in it.
	const FPlanetTerrainParams P = RockWorld();
	const int32 D = DepthFor(P, 31000.0);
	int32 Tried = 0, Trees = 0, Matched = 0, Floating = 0, Sunk = 0;
	for (const FVector& Dir : GreenSpots(P, 12))
	{
		int32 Face; int64 X, Y;
		if (!UPlanetTerrainComponent::ChunkAt(Dir, D, Face, X, Y)) { continue; }
		const FRocks Parent = Build(P, Living(), Face, D, X, Y);
		if (Parent.Xf[TreeMeshes[0]].Num() + Parent.Xf[TreeMeshes[1]].Num() < 10) { continue; }
		++Tried;
		FRocks Kids[4];
		for (int32 c = 0; c < 4; ++c) { Kids[c] = Build(P, Living(), Face, D + 1, X * 2 + (c & 1), Y * 2 + (c >> 1)); }
		for (const int32 M : TreeMeshes)
		{
			for (int32 i = 0; i < Parent.Xf[M].Num(); ++i)
			{
				const FTransform& A = Parent.Xf[M][i];
				++Trees;
				const double Foot = A.GetLocation().Size() - P.RadiusCm - Parent.Drawn[M][i];
				if (Foot > 0.0) { ++Floating; }
				if (Foot < -A.GetScale3D().Z * 100.0 * 0.15 - 100.0) { ++Sunk; }
				const FVector Ua = A.GetLocation().GetSafeNormal();
				bool bFound = false;
				for (const FRocks& Kid : Kids)
				{
					for (const FTransform& B : Kid.Xf[M])
					{
						const double Apart = FMath::Acos(FMath::Clamp(FVector::DotProduct(Ua, B.GetLocation().GetSafeNormal()), -1.0, 1.0)) * P.RadiusCm;
						if (Apart < 50.0 && FMath::Abs(B.GetScale3D().Z / A.GetScale3D().Z - 1.0) < 0.1) { bFound = true; break; }
					}
					if (bFound) { break; }
				}
				Matched += bFound ? 1 : 0;
			}
		}
		if (Tried >= 3) { break; }
	}
	AddInfo(FString::Printf(TEXT("%d trees on %d chunks: %d found again on the children, %d standing clear of the ground, %d sunk"), Trees, Tried, Matched, Floating, Sunk));
	TestTrue(TEXT("found wooded chunks"), Tried > 0);
	TestTrue(TEXT("nearly every tree is found again on the finer chunks"), Matched >= Trees * 0.85);
	TestEqual(TEXT("no tree's foot stands clear of the drawn ground"), Floating, 0);
	TestEqual(TEXT("no tree is sunk past its foot"), Sunk, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkTerrainShrubsOnDotsTest, "Slonk.Terrain.ShrubsOnDots", SLONK_TEST_FLAGS)
bool FSlonkTerrainShrubsOnDotsTest::RunTest(const FString& Parameters)
{
	// Every bush stands on a scrub dot the terrain material paints: in a cell the shader's hash gives a dot, at the
	// dot's centre, about as wide as the dot. And on the coarsest grid the terrain allows (8 steps a side, vertices ten
	// metres apart, the dots' cells under five) the chunk finds about as many as on the default one: every dot the
	// drawn ground passes through, not only those in a cell that happens to hold a vertex.
	const FPlanetTerrainParams P = RockWorld();
	const int32 D = DepthFor(P, 8000.0);
	const int32 M = SlonkScatter::PlantMesh(EPlant::Shrub);
	int32 Shrubs = 0, OffDot = 0, WrongSize = 0, Fine = 0, Coarse = 0;
	for (const FVector& Dir : GreenSpots(P, 6))
	{
		int32 Face; int64 X, Y;
		if (!UPlanetTerrainComponent::ChunkAt(Dir, D, Face, X, Y)) { continue; }
		for (const int32 Steps : { 64, 8 })
		{
			const FRocks R = Build(P, Living(), Face, D, X, Y, Steps);
			const FVector OriginNoise = SlonkScatter::ToNoiseSpace(R.Origin);
			(Steps == 64 ? Fine : Coarse) += R.Xf[M].Num();
			for (const FTransform& T : R.Xf[M])
			{
				++Shrubs;
				// The point of the ground the bush stands on (its foot, raised back out of the ground by the 4% of its
				// height it is sunk), in the material's noise space as the chunk hands it to the shader.
				const FVector Ground = T.GetLocation() + T.GetRotation().GetAxisZ() * (T.GetScale3D().Z * SlonkPlants::UnitCm * 0.04);
				const FVector Foot = OriginNoise + (Ground - R.Origin);
				FVector Centre; double Radius;
				if (!SlonkScatter::ScrubDotAt(Foot, Centre, Radius)) { ++OffDot; continue; }
				// Across the ground from the dot's centre: the centre lies above or below the surface, never beside it.
				const FVector Up = T.GetLocation().GetSafeNormal();
				const FVector Off = Foot - Centre;
				if ((Off - Up * FVector::DotProduct(Off, Up)).Size() > 25.0) { ++OffDot; }
				const double Wide = T.GetScale3D().X * 110.0;
				if (Wide < Radius * 1.8 || Wide > Radius * 2.4) { ++WrongSize; }
			}
		}
	}
	AddInfo(FString::Printf(TEXT("%d bushes (%d on the 64-step grids, %d on the 8-step): %d off their dot, %d not the dot's size"), Shrubs, Fine, Coarse, OffDot, WrongSize));
	TestTrue(TEXT("bushes were placed"), Fine > 10);
	TestEqual(TEXT("every bush stands on a painted dot's centre"), OffDot, 0);
	TestEqual(TEXT("every bush is as wide as its dot"), WrongSize, 0);
	// The two grids draw slightly different ground, so a few dots fall in or out; a missed cell would lose most.
	TestTrue(TEXT("a coarse grid finds about as many bushes as the default one"), Coarse >= Fine * 0.75 && Coarse <= Fine * 1.25);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkTerrainShrubsAcrossWrapTest, "Slonk.Terrain.ShrubsAcrossWrap", SLONK_TEST_FLAGS)
bool FSlonkTerrainShrubsAcrossWrapTest::RunTest(const FString& Parameters)
{
	// The material's noise space is each chunk's origin modulo NoisePeriodCm plus the vertex, so where a wrap plane of
	// that period runs between a chunk and its children their noise spaces are a period apart. The scrub dots, and so
	// the bushes, must come out the same in both: a bush a chunk carries is carried again by the children that refine
	// it, at the same place, wrap or no wrap.
	const FPlanetTerrainParams P = RockWorld();
	const int32 D = DepthFor(P, 8000.0);
	const int32 M = SlonkScatter::PlantMesh(EPlant::Shrub);
	const double Period = SlonkScatter::NoisePeriodCm;
	int32 Tried = 0, Bushes = 0, Matched = 0;
	for (const FVector& Spot : GreenSpots(P, 40))
	{
		// To the nearest wrap plane across the ground: along an axis the ground does not face, a few kilometres at most.
		const FVector G = Spot * P.RadiusCm;
		int32 Axis = -1; double Best = 1e30;
		for (int32 a = 0; a < 3; ++a)
		{
			if (FMath::Abs(Spot[a]) > 0.8) { continue; }
			const double To = FMath::RoundToDouble(G[a] / Period) * Period - G[a];
			if (FMath::Abs(To) < Best) { Best = FMath::Abs(To); Axis = a; }
		}
		if (Axis < 0) { continue; }
		FVector Moved = G;
		Moved[Axis] += FMath::RoundToDouble(G[Axis] / Period) * Period - G[Axis];
		int32 Face; int64 X, Y;
		if (!UPlanetTerrainComponent::ChunkAt(Moved.GetSafeNormal(), D, Face, X, Y)) { continue; }
		const FRocks Parent = Build(P, Living(), Face, D, X, Y);
		if (Parent.Xf[M].Num() < 10) { continue; }
		FRocks Kids[4];
		bool bStraddles = false;
		for (int32 c = 0; c < 4; ++c)
		{
			Kids[c] = Build(P, Living(), Face, D + 1, X * 2 + (c & 1), Y * 2 + (c >> 1));
			for (int32 a = 0; a < 3; ++a) { bStraddles |= FMath::FloorToDouble(Kids[c].Origin[a] / Period) != FMath::FloorToDouble(Parent.Origin[a] / Period); }
		}
		if (!bStraddles) { continue; }
		++Tried;
		for (const FTransform& A : Parent.Xf[M])
		{
			++Bushes;
			bool bFound = false;
			for (const FRocks& Kid : Kids)
			{
				for (const FTransform& B : Kid.Xf[M]) { if (FVector::Dist(A.GetLocation(), B.GetLocation()) < 30.0) { bFound = true; break; } }
				if (bFound) { break; }
			}
			Matched += bFound ? 1 : 0;
		}
		if (Tried >= 4) { break; }
	}
	AddInfo(FString::Printf(TEXT("%d chunks with a wrap plane between them and their children: %d bushes, %d found again on the children"), Tried, Bushes, Matched));
	if (!TestTrue(TEXT("found chunks across a wrap plane"), Tried > 0)) { return true; }
	// The finer ground moves a few bushes out of their dot's cell, or into another's; a lattice shifted by the wrap
	// would lose every bush on the children across the plane.
	TestTrue(TEXT("nearly every bush is found again across the wrap"), Matched >= Bushes * 0.8);
	return true;
}

namespace
{
	/** An Earth-like world of a given radius, its relief and ocean depth by SlonkTerrain::ReliefForRadius, as
	 *  APlanetBody::MakeTerrainParams gives them. */
	FPlanetTerrainParams EarthLike(double RadiusKm)
	{
		FPlanetTerrainParams P = RockWorld();
		P.RadiusCm = RadiusKm * 1.0e5;
		P.ReliefCm = SlonkTerrain::ReliefForRadius(0.0016, P.RadiusCm);
		P.OceanDepthCm = SlonkTerrain::ReliefForRadius(0.0008, P.RadiusCm);
		P.Mountains = 0.6f;
		P.Moisture = 0.55f;
		P.CanyonDepthCm = SlonkTerrain::ScaleWithWorld(1.6e5, P.RadiusCm);
		P.CanyonWidthCm = SlonkTerrain::ScaleWithWorld(1.6e6, P.RadiusCm);
		P.SnowlineCm = 5.0e5;
		return P;
	}

	/** A desert world of a given radius, its canyon country as APlanetBody::MakeTerrainParams gives a Desert one. */
	FPlanetTerrainParams DesertLike(double RadiusKm)
	{
		FPlanetTerrainParams P = EarthLike(RadiusKm);
		P.ReliefCm = SlonkTerrain::ReliefForRadius(0.002, P.RadiusCm);
		// The style's: dry basins for a sea, broad continents, some craters and maria, a cap at 0.92 (or none).
		P.SeaLevel = 0.05f; P.ContinentScale = 2.2f;
		P.Craters = 0.45f; P.CraterScale = 1.3f; P.Maria = 0.2f; P.IceCapStart = 0.92f;
		P.Mountains = 0.5f; P.Canyons = 0.9f; P.Strata = 0.9f; P.Moisture = 0.05f;
		P.CanyonDepthCm = SlonkTerrain::ScaleWithWorld(2.0e5, P.RadiusCm);
		P.CanyonWidthCm = SlonkTerrain::ScaleWithWorld(1.8e6, P.RadiusCm);
		P.SnowlineCm = 6.5e5;
		return P;
	}

	/** The other kinds of world, as APlanetBody::MakeTerrainParams gives them: an ocean, an ice world, a lava world, a Mars
	 *  and a moon, so every branch of the field (the polar caps, the lava seas, no air, no rain) is held by the golden hashes. */
	FPlanetTerrainParams OceanLike()
	{
		FPlanetTerrainParams P = EarthLike(6800.0);
		P.SeaLevel = 0.7f; P.Mountains = 0.4f; P.Canyons = 0.3f; P.Strata = 0.3f; P.Moisture = 0.8f;
		P.CanyonDepthCm = SlonkTerrain::ScaleWithWorld(1.2e5, P.RadiusCm);
		P.CanyonWidthCm = SlonkTerrain::ScaleWithWorld(1.2e6, P.RadiusCm);
		P.SnowlineCm = 4.6e5; P.IceCapStart = 0.75f;
		return P;
	}
	FPlanetTerrainParams IceLike()
	{
		FPlanetTerrainParams P = EarthLike(5000.0);
		P.Seed = FVector(41.3, 2.9, 66.1);
		P.SeaLevel = 0.4f; P.Mountains = 0.35f; P.Canyons = 0.2f; P.Strata = 0.3f; P.Moisture = 0.5f; P.IceCapStart = 0.5f;
		P.CanyonDepthCm = SlonkTerrain::ScaleWithWorld(1.0e5, P.RadiusCm);
		P.CanyonWidthCm = SlonkTerrain::ScaleWithWorld(1.2e6, P.RadiusCm);
		P.SnowlineCm = 1.0e5;
		return P;
	}
	FPlanetTerrainParams LavaLike()
	{
		FPlanetTerrainParams P = EarthLike(7000.0);
		P.Seed = FVector(12.7, 88.2, 5.5);
		P.SeaLevel = 0.25f; P.Mountains = 0.5f; P.Canyons = 0.3f; P.Strata = 0.3f; P.Moisture = 0.f; P.bLava = true; P.IceCapStart = 2.f;
		P.Craters = 0.05f; P.CraterScale = 1.2f; P.CraterMinCm = 5.0e4; P.bRained = false; P.Canyons = 0.f; P.Volcanic = 1.f;
		P.CanyonDepthCm = SlonkTerrain::ScaleWithWorld(1.5e5, P.RadiusCm);
		P.CanyonWidthCm = SlonkTerrain::ScaleWithWorld(1.4e6, P.RadiusCm);
		P.SnowlineCm = 0.0;
		return P;
	}
	FPlanetTerrainParams MarsLike()
	{
		FPlanetTerrainParams P = EarthLike(3390.0);
		P.Seed = FVector(70.1, 33.3, 19.9);
		P.ReliefCm = SlonkTerrain::ReliefForRadius(0.006, P.RadiusCm);
		P.SeaLevel = 0.3f; P.Mountains = 0.7f; P.Canyons = 1.f; P.Strata = 0.8f; P.Moisture = 0.f; P.bAirless = true; P.IceCapStart = 0.86f;
		P.Craters = 0.5f; P.Maria = 0.3f; P.OceanDepthCm = P.ReliefCm;
		P.bRained = false; P.MountainHeight = 0.55f; P.CraterMinCm = 3.0e3; P.CraterDepth = 0.7f; P.Volcanic = 0.25f;
		P.CanyonDepthCm = SlonkTerrain::ScaleWithWorld(8.3e5, P.RadiusCm);
		P.CanyonWidthCm = SlonkTerrain::ScaleWithWorld(2.7e7, P.RadiusCm);
		P.SnowlineCm = 0.0;
		return P;
	}

	FPlanetTerrainParams MoonLike()
	{
		FPlanetTerrainParams P = EarthLike(1737.0);
		P.Seed = FVector(23.4, 51.9, 77.2);
		P.ReliefCm = 0.01 * P.RadiusCm; P.OceanDepthCm = P.ReliefCm;
		P.SeaLevel = -0.3f; P.ContinentScale = 3.2f; P.Mountains = 0.3f; P.MountainHeight = 0.3f; P.Canyons = 0.f; P.Strata = 0.2f; P.Moisture = 0.f; P.bAirless = true; P.IceCapStart = 2.f;
		P.Craters = 1.f; P.Maria = 0.8f; P.SnowlineCm = 0.0; P.bRained = false;
		return P;
	}

	/** Historical sample fields, in turn, into a CRC (not the struct's bytes: its padding is not the field's). */
	uint32 CrcSample(const FPlanetTerrainSample& S, uint32 Crc)
	{
		const double D[4] = { S.HeightCm, S.GroundCm, S.WaterCm, S.ShoreCm };
		const float F[34] = { S.River, S.Rock, S.Wet, S.Canyon, S.Wall, S.Laid, S.CutCm, S.Table, S.Ice, S.Crater, S.Linea, S.Slope, S.Stratum, S.Badland, S.Geo, S.ShoreW, S.LowerCm, S.Held,
			S.Salt, S.Bank, S.Marsh, S.Sheltered, S.Brackish, S.RiverS, (float)S.RiverStem, S.bWater ? 1.f : 0.f, S.bModelRiver ? 1.f : 0.f, S.bLakeWater ? 1.f : 0.f, S.bLakeShore ? 1.f : 0.f,
			S.Mountain, S.Lie, S.MountainSlope.X, S.MountainSlope.Y, S.MountainSlope.Z };
		Crc = FCrc::MemCrc32(D, sizeof(D), Crc);
		return FCrc::MemCrc32(F, sizeof(F), Crc);
	}

	/** The CRC of every field of the samples over N directions spread over the globe, at one level of detail. */
	uint32 CrcField(const FPlanetTerrainParams& P, int32 N, double MinWavelengthCm, const SlonkTerrain::FLedgeTune& Tune)
	{
		TArray<FPlanetTerrainSample> Samples;
		Samples.SetNum(N);
		ParallelFor(N, [&](int32 i)
		{
			// Ledge settings are thread-local, including in the worker pool.
			const SlonkTerrain::FLedgeTuneHere WorkerTune(Tune);
			Samples[i] = SlonkTerrain::Sample(P, Fibonacci(i, N), MinWavelengthCm);
		});
		uint32 Crc = 0;
		for (const FPlanetTerrainSample& S : Samples) { Crc = CrcSample(S, Crc); }
		return Crc;
	}

	/** The chunks the golden hashes build: forest, scrub and meadow chunks over an Earth's green lowlands, a boulder
	 *  chunk on its rocky slopes, one on its high latitudes, and a desert's rock and scrub. Each with the world and the
	 *  settings it is built under. */
	struct FGoldenChunk { FPlanetTerrainParams P; FScatterSettings S; int32 Face; int32 Depth; int64 X, Y; };
	TArray<FGoldenChunk> GoldenChunks()
	{
		TArray<FGoldenChunk> Out;
		const FPlanetTerrainParams Earth = EarthLike(6371.0), Desert = DesertLike(6371.0);
		FScatterSettings Scrub; Scrub.Life = 0.2f;
		auto Add = [&Out](const FPlanetTerrainParams& P, const FScatterSettings& S, const FVector& Dir, int32 Depth)
		{
			FGoldenChunk C{ P, S, 0, Depth, 0, 0 };
			if (UPlanetTerrainComponent::ChunkAt(Dir.GetSafeNormal(), Depth, C.Face, C.X, C.Y)) { Out.Add(C); }
		};
		const TArray<FVector> Green = GreenSpots(Earth, 3);
		for (int32 i = 0; i < Green.Num(); ++i) { Add(Earth, Living(), Green[i], DepthFor(Earth, i == 2 ? 1700.0 : 31000.0)); }
		if (Green.Num() > 0) { Add(Earth, Living(), Green[0], DepthFor(Earth, 8000.0)); }
		const TArray<FVector> Rocky = RockySpots(Earth, 1);
		if (Rocky.Num() > 0) { Add(Earth, Living(), Rocky[0], BoulderDepth(Earth)); }
		Add(Earth, Living(), FVector(0.31, 0.52, 0.79), DepthFor(Earth, 31000.0));
		const TArray<FVector> Dry = RockySpots(Desert, 1);
		if (Dry.Num() > 0) { Add(Desert, Scrub, Dry[0], BoulderDepth(Desert)); Add(Desert, Scrub, Dry[0], DepthFor(Desert, 8000.0)); }
		return Out;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkTerrainRockMixTest, "Slonk.Terrain.RocksMix", SLONK_TEST_FLAGS)
bool FSlonkTerrainRockMixTest::RunTest(const FString& Parameters)
{
	// Count real chunk instances, including each mesh's independently cut variants.
	for (const ECrust Crust : { ECrust::Lunar, ECrust::Volcanic, ECrust::Icy })
	{
		const bool bFlood = Crust == ECrust::Icy;
		FPlanetTerrainParams P = MoonLike();
		P.Crust = (uint8)Crust;
		if (Crust != ECrust::Lunar) { P.Craters = 0.f; }
		if (Crust == ECrust::Volcanic) { P.Volcanic = 1.f; }
		if (bFlood)
		{
			P.bAirless = false; P.bRained = true; P.Cobbles = 0.9f;
			P.Solvent = (uint8)ESolvent::Methane;
		}
		int32 Counts[SlonkGroundRocks::NumKinds] = {};
		int32 Total = 0, Variants[SlonkGroundRocks::Variants] = {};
		const int32 Depth = DepthFor(P, 1200.);
		for (int32 I = 0; I < 16; ++I)
		{
			int32 Face; int64 X, Y;
			if (!UPlanetTerrainComponent::ChunkAt(Fibonacci(I, 16), Depth, Face, X, Y)) { continue; }
			const FRocks R = Build(P, FScatterSettings(), Face, Depth, X, Y);
			for (int32 K = 0; K < SlonkGroundRocks::NumMeshes; ++K)
			{
				const int32 N = R.Xf[K].Num();
				Counts[SlonkGroundRocks::Profile(K)] += N;
				Variants[K / SlonkGroundRocks::NumKinds] += N;
				Total += N;
			}
		}
		const int32 Rolled = Counts[(int32)EGroundRock::Rounded] + Counts[(int32)EGroundRock::Shingle];
		const int32 Lava = Counts[(int32)EGroundRock::Clinker];
		AddInfo(FString::Printf(TEXT("Crust %s: %d pieces, %d rolled, %d clinker"), SlonkLand::CrustName(Crust), Total, Rolled, Lava));
		TestTrue(TEXT("Enough deposited fragments"), Total > 30);
		for (int32 N : Variants) { TestTrue(TEXT("All three fracture variants appear"), N > 0); }
		TestTrue(TEXT("Clinker restricted to flows"), Crust == ECrust::Volcanic ? Lava > Total / 4 : Lava == 0);
		TestTrue(TEXT("Only transported pieces are rounded"), bFlood ? Rolled > Total / 8 : Rolled == 0);
		if (Crust == ECrust::Lunar)
		{
			TestTrue(TEXT("Impact ejecta without shelves"), Counts[(int32)EGroundRock::Splinter] > 0 && Counts[(int32)EGroundRock::Shelf] == 0);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkTerrainRocksCliffTest, "Slonk.Terrain.RocksCliff", SLONK_TEST_FLAGS)
bool FSlonkTerrainRocksCliffTest::RunTest(const FString& Parameters)
{
	int32 Errors = 0;
	for (const double Hard : { 0., 0.35, 0.68, 1. })
	for (const double Worn : { 0., 0.55, 1. })
	{
		double Last = SlonkSurface::BeddedRise(0., Hard, Worn);
		Errors += Last != 0.;
		for (int32 I = 1; I <= 512; ++I)
		{
			const double H = SlonkSurface::BeddedRise(I / 512., Hard, Worn);
			Errors += !FMath::IsFinite(H) || H < Last || H - Last > 0.01;
			Last = H;
		}
		Errors += Last != 1.;
	}
	TestEqual(TEXT("Bed contacts meet without steps or reversals"), Errors, 0);
	TestTrue(TEXT("A broken lip grades back towards a ramp"),
		SlonkSurface::BeddedRise(0.45, 1., 1.) > SlonkSurface::BeddedRise(0.45, 1., 0.));
	FPlanetTerrainParams P = DesertLike(6371.);
	FPlanetTerrainSample Ground;
	Ground.HeightCm = 210000.;
	Ground.Wall = 1.f;
	Ground.Table = 1.f;
	Ground.Wet = 0.75f;
	auto Read = [&](FVector D, bool bOn)
	{
		SlonkTerrain::FLedgeTune Tune;
		Tune.Formations = bOn ? 1. : 0.;
		SlonkTerrain::FLedgeTuneHere Here(Tune);
		FPlanetTerrainSample A = Ground;
		const FVector E = FVector::CrossProduct(D, FVector::ZAxisVector).GetSafeNormal();
		SlonkTerrain::Refine(P, D, 3.2, 100., A, E * 3.2);
		return A;
	};
	double Low = 0., High = 0., Wet = 0.;
	int32 Protected = 0;
	for (int32 I = 0; I < 256; ++I)
	{
		const FVector D = Fibonacci(I, 256);
		P.bRained = false;
		const FPlanetTerrainSample A = Read(D, true);
		const double Delta = A.HeightCm - Read(D, false).HeightCm;
		Low = FMath::Min(Low, Delta);
		High = FMath::Max(High, Delta);
		Protected += A.Runoff != 0.f;
		P.bRained = true;
		Wet += Read(D, true).Runoff;
		Ground.Salt = 1.f;
		Protected += Read(D, true).HeightCm != Read(D, false).HeightCm;
		Ground.Salt = 0.f;
	}
	TestTrue(TEXT("Scarps include both recesses and projecting blocks"), Low < -100. && High > 100.);
	TestTrue(TEXT("Liquid cuts even the steep walls"), Wet > 1.);
	TestEqual(TEXT("No cuts without rain or new breaks through salt"), Protected, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkTerrainJointTest, "Slonk.Terrain.RocksJoints", SLONK_TEST_FLAGS)
bool FSlonkTerrainJointTest::RunTest(const FString& Parameters)
{
	// Compare opposite sides of a joint at the same original radius.
	double Most = 0., Mean = 0.;
	int32 Invalid = 0;
	for (int32 I = 0; I < 256; ++I)
	{
		const FVector D = Fibonacci(I, 256);
		const double A = SlonkSurface::MesaRetreat(D * 0.22, 0.22, 0.75);
		const double B = SlonkSurface::MesaRetreat(-D * 0.22, 0.22, 0.75);
		Invalid += !FMath::IsFinite(A) || A < 0. || A != SlonkSurface::MesaRetreat(D * 0.22, 0.22, 0.75);
		Most = FMath::Max(Most, FMath::Abs(A - B));
		Mean += FMath::Abs(A - B) / 256.;
	}
	TestTrue(TEXT("Cuts vary between the sheltered and exposed sides"), Most > 0.05 && Mean > 0.012);
	TestEqual(TEXT("Retreat is deterministic and never grows the footprint"), Invalid, 0);
	TestEqual(TEXT("No cut on a vanished outcrop"), SlonkSurface::MesaRetreat(FVector::ZeroVector, 0., 1.), 0.);

	FVector P[9];
	for (int32 J = -1; J <= 1; ++J)
	{
		for (int32 I = -1; I <= 1; ++I) { P[4 + J * 3 + I] = FVector(I, J, 4 * I + 3 * J); }
	}
	const FVector Expected = FVector(-4., -3., 1.).GetSafeNormal();
	auto Normal = [&](double W) { return SlonkSurface::CliffNormal(P + 4, 3, FVector::ZAxisVector, W); };
	TestTrue(TEXT("Filtered normals reproduce a tilted face"), Normal(1.).Equals(Expected));
	// Put a one-cell alternating error in the perpendicular direction.
	for (FVector& V : P) { V.Z += V.X * (V.Y == 0. ? 2. : -2.); }
	TestTrue(TEXT("Reject grid-aligned striping without flattening the face"), Normal(1.).Equals(Expected) && !Normal(0.).Equals(Expected));

	SlonkScatter::FChunkGrid Grid;
	FVector Dirs[9] = {};
	FPlanetTerrainSample Samples[9];
	Dirs[4] = FVector::ZAxisVector;
	Grid.W = 3;
	Grid.Dirs = Dirs;
	Grid.Pos = P;
	Grid.Samples = Samples;
	const SlonkScatter::FChunkFrame Frame(Grid);
	for (const float Wall : {0.f, 0.29f, 1.f})
	{
		Samples[4].Wall = Wall;
		const FVector Drawn = Normal(FMath::SmoothStep(0.04, 0.54, (double)Wall));
		TestTrue(TEXT("Scatter reads the slope drawn on the cliff"), FMath::Abs(Frame.VertexSlope(4) - (1. - Drawn.Z)) < 1.e-9);
	}
	Samples[4].bWater = true;
	TestEqual(TEXT("The water surface is level for scatter too"), Frame.VertexSlope(4), 0.);
	for (const double Strength : {0.01, 0.25, 0.5, 1.})
	{
		TestEqual(TEXT("Cap fades to zero inside the plateau"), SlonkSurface::CapExposure(-0.38 * Strength, Strength), 0.);
		TestTrue(TEXT("The lip meets the face continuously"), SlonkSurface::CapExposure(-1.e-8, Strength) > 0.999999);
		TestEqual(TEXT("The face is exposed"), SlonkSurface::CapExposure(0., Strength), 1.);
	}
	TestEqual(TEXT("No band behind a wet rim"), SlonkSurface::CapExposure(-1.e-8, 0.), 0.);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkTerrainExposureTest, "Slonk.Terrain.RocksExposure", SLONK_TEST_FLAGS)
bool FSlonkTerrainExposureTest::RunTest(const FString& Parameters)
{
	int32 Invalid = 0, Shoulders = 0;
	for (uint32 I = 0; I < 128; ++I)
	{
		const uint32 Cell = I * 2654435761u;
		const FVector Axis = Fibonacci(I, 128);
		const double A = SlonkSurface::CapLoss(Axis, 1., Cell);
		const double B = SlonkSurface::CapLoss(-Axis, 1., Cell);
		Shoulders += FMath::Abs(A - B) > 0.12;
		Invalid += !FMath::IsFinite(A) || A < 0. || A > 0.5;
		const double Rib = I / 63.5 - 1.;
		double Last = 1.;
		for (int32 K = 0; K <= 200; ++K)
		{
			const double CosAngle = K / 200.;
			const double Cut = SlonkSurface::TributaryExposure(CosAngle, Rib, 1.);
			Invalid += !FMath::IsFinite(Cut) || Cut < 0. || Cut > Last + 1.e-10 || Last - Cut > 0.04;
			Invalid += SlonkSurface::TributaryExposure(CosAngle, Rib, 0.) != 1. - FMath::SmoothStep(0.45, 0.85, CosAngle);
			Last = Cut;
		}
		Invalid += Last != 0.;
	}
	TestTrue(TEXT("Uneven crowns coexist with intact ones"), Shoulders > 15 && Shoulders < 100);
	TestTrue(TEXT("A recess and a spur differ at the same wall angle"),
		SlonkSurface::TributaryExposure(0.65, 0.3, 1.) - SlonkSurface::TributaryExposure(0.65, -0.3, 1.) > 0.45);
	TestEqual(TEXT("Bounded cap loss and smooth wall ending at the original ground"), Invalid, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkTerrainBlockTest, "Slonk.Terrain.RocksBlocks", SLONK_TEST_FLAGS)
bool FSlonkTerrainBlockTest::RunTest(const FString& Parameters)
{
	constexpr double R = 0.23, Foot = R + 0.115 + 0.45 * R;
	int32 Open = 0, Invalid = 0, Broad = 0, Narrow = 0;
	for (int32 I = 0; I < 512; ++I)
	{
		const FVector Dir = Fibonacci(I, 512);
		double Last = 0.;
		for (int32 K = 0; K <= 20; ++K)
		{
			const double Run = R * K / 20.;
			const double Cut = SlonkSurface::CrownCut(Dir * Run, R, Run, Foot, 0.44);
			Invalid += !FMath::IsFinite(Cut) || Cut + 1.e-10 < Last || (K <= 4 && Cut > 0.);
			Last = Cut;
		}
		Open += Last > 0.01;
		const double D = SlonkSurface::BlockDistance(Dir * R, R, R, Foot, 0.46);
		Broad += D < R * 0.95;
		Narrow += D > R * 1.05;
		Invalid += SlonkSurface::BlockDistance(Dir * Foot, R, Foot, Foot, 0.46) != Foot;
		Invalid += SlonkSurface::CrownCut(Dir * R, R, Foot, Foot, 0.44) != 0.;
	}
	TestTrue(TEXT("Clefts open outward and leave intact faces"), Open > 10 && Open < 256);
	TestTrue(TEXT("The plane cuts and broad shoulders both affect the silhouette"), Broad > 15 && Narrow > 15);
	TestEqual(TEXT("No inward cut returns to the crest or crosses the foot"), Invalid, 0);
	TestEqual(TEXT("Crossing wash breaches the saddle"), SlonkSurface::ValleyBench(0., 0., 0.4), 0.);
	TestEqual(TEXT("An intact bed stands between washes"), SlonkSurface::ValleyBench(0., 0.4, 0.4), 1.);
	TestEqual(TEXT("The bench runs out beyond the ridge"), SlonkSurface::ValleyBench(0.5, 0.4, 0.4), 0.);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkTerrainMesaValleyTest, "Slonk.Terrain.RocksValley", SLONK_TEST_FLAGS)
bool FSlonkTerrainMesaValleyTest::RunTest(const FString& Parameters)
{
	int32 Slots = 0, Solid = 0, Invalid = 0;
	for (int32 I = 0; I < 512; ++I)
	{
		const FVector D = Fibonacci(I, 512);
		const double Cut = SlonkSurface::MesaCleft(D * 0.2, 0.2, 0.2, 0.405, 0.44);
		Slots += Cut > 0.012;
		Solid += Cut == 0.;
		Invalid += !FMath::IsFinite(Cut) || Cut < 0. || Cut > 0.0721;
		Invalid += SlonkSurface::MesaCleft(D * 0.405, 0.2, 0.405, 0.405, 0.44) != 0.;
	}
	TestTrue(TEXT("Deep slots leave substantial intact faces"), Slots > 10 && Solid > 256);
	TestEqual(TEXT("Slots stop above the apron"), Invalid, 0);

	// A 1.6 scale glass facade reaches 28 m either side of its centre,
	// which can jitter 12.8 m along the ledge. Check both ends and faces.
	for (double Sign : { -1., 1. })
	{
		TestEqual(TEXT("Corner of a projecting building remains clear"),
			SlonkSurface::CliffClearanceCm(Sign * 104080., 32500., 100000.), 0.);
		TestEqual(TEXT("Valley below a long town can carry loose rock"),
			SlonkSurface::CliffClearanceCm(0., Sign * 50000., 100000.), 14800.);
	}

	const FPlanetTerrainParams P = DesertLike(6371.);
	FPlanetTerrainParams Bare = P;
	Bare.bSmallValleys = false;
	int32 Visited = 0, Changed = 0, Buried = 0;
	for (int32 I = 0; I < 40000 && Visited < 64; ++I)
	{
		const FVector D = Fibonacci(I, 40000);
		const FPlanetTerrainSample A = SlonkTerrain::SampleStructure(Bare, D, 20000.);
		if (A.bWater || A.Badland < 0.25f || A.Wall > 0.06f) { continue; }
		const FPlanetTerrainSample B = SlonkTerrain::SampleStructure(P, D, 20000.);
		++Visited;
		Changed += FMath::Abs(A.HeightCm - B.HeightCm) > 500.;
		Buried += A.Badland - B.Badland > 0.08f;
		Invalid += !FMath::IsFinite(B.HeightCm) || B.bWater;
	}
	AddInfo(FString::Printf(TEXT("%d dry valley samples, %d moved over five metres, %d with buried rills"), Visited, Changed, Buried));
	TestTrue(TEXT("Relief and sediment remain at 200 m detail"), Changed > 0 && Buried > 0);
	TestEqual(TEXT("Dry floors remain above water"), Invalid, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkTerrainFacetsTest, "Slonk.Terrain.RocksFacets", SLONK_TEST_FLAGS)
bool FSlonkTerrainFacetsTest::RunTest(const FString& Parameters)
{
	int32 Changed = 0, Intact = 0, Invalid = 0;
	for (int32 I = 0; I < 256; ++I)
	{
		const FVector D = Fibonacci(I, 256);
		const double Cut = SlonkSurface::MesaFacet(D * 0.2, 0.2, 0.2, 0.405, 0.6);
		Changed += Cut > 0.02;
		Intact += Cut == 0.;
		Invalid += !FMath::IsFinite(Cut) || Cut < 0. || Cut > 0.1;
		Invalid += SlonkSurface::MesaFacet(D * 0.405, 0.2, 0.405, 0.405, 0.6) != 0.;
	}
	TestTrue(TEXT("Fractures truncate some faces and spare others"), Changed > 32 && Intact > 0);
	TestEqual(TEXT("Faces stay within the original apron"), Invalid, 0);
	for (const double Band : { 0., 0.5, 1. })
	{
		double Last = 0.;
		for (int32 I = 0; I <= 180; ++I)
		{
			const double Large = SlonkSurface::RubbleReturn(I * 100., Band, true, false);
			const double Small = SlonkSurface::RubbleReturn(I * 100., Band, false, true);
			Invalid += Large < Last || Large > Small || Large - Last > 0.02 || (I == 0 && Small != 0.);
			Last = Large;
		}
		Invalid += Last != 1.;
	}
	TestEqual(TEXT("Clearing fades continuously, with gravel returning before blocks"), Invalid, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkTerrainRockfallTest, "Slonk.Terrain.RocksFoot", SLONK_TEST_FLAGS)
bool FSlonkTerrainRockfallTest::RunTest(const FString& Parameters)
{
	const FPlanetTerrainParams P = DesertLike(6371.);
	FPlanetTerrainSample Ground;
	Ground.HeightCm = 210000.;
	Ground.Wall = 0.4f;
	Ground.Slope = 0.08f;
	int32 Stable = 0, Loaded = 0, Bare = 0, Protected = 0, Quieter = 0;
	for (int32 I = 0; I < 512; ++I)
	{
		const FVector D = Fibonacci(I, 512);
		auto Read = [&](double Wave, bool bOn, const FVector& At)
		{
			SlonkTerrain::FLedgeTune Tune;
			Tune.Formations = bOn ? 1. : 0.;
			SlonkTerrain::FLedgeTuneHere Here(Tune);
			FPlanetTerrainSample A = Ground;
			SlonkTerrain::Refine(P, At, Ground.Slope, Wave, A);
			return A;
		};
		const FPlanetTerrainSample A = Read(25., true, D);
		Stable += A.Scree == Read(100., true, D).Scree;
		const double Rise = A.HeightCm - Read(25., false, D).HeightCm;
		Loaded += A.Scree > 0.65f && Rise > 100.;
		Bare += A.Scree < 0.22f && Rise < 25.;
		Ground.Wall = 0.f;
		Ground.Badland = 1.f;
		// Measure roughness over a ten-metre span independently of any
		// broad change in elevation or tilt of the valley floor.
		const FVector E = FVector::CrossProduct(D, FVector::ZAxisVector).GetSafeNormal() * (500. / P.RadiusCm);
		auto Roughness = [&](bool bOn)
		{
			return FMath::Abs(Read(25., bOn, (D - E).GetSafeNormal()).HeightCm
				+ Read(25., bOn, (D + E).GetSafeNormal()).HeightCm - 2. * Read(25., bOn, D).HeightCm);
		};
		Quieter += Roughness(true) < Roughness(false);
		Ground.Bank = 1.f;
		Protected += Read(25., true, D).HeightCm == Read(25., false, D).HeightCm;
		Ground.Bank = Ground.Badland = 0.f;
		Ground.Wall = 0.4f;
	}
	AddInfo(FString::Printf(TEXT("512 toes: %d loaded, %d bare, %d quieter wash samples"), Loaded, Bare, Quieter));
	TestTrue(TEXT("Rockfall raises pockets at the toe and leaves gaps"), Loaded > 40 && Bare > 40);
	TestEqual(TEXT("The debris mask holds between close levels"), Stable, 512);
	TestTrue(TEXT("Washes reduce short-range roughness across most of the plain"), Quieter > 256);
	TestEqual(TEXT("Banks keep their existing profile"), Protected, 512);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkTerrainMesaTest, "Slonk.Terrain.RocksMesa", SLONK_TEST_FLAGS)
bool FSlonkTerrainMesaTest::RunTest(const FString& Parameters)
{
	int32 Invalid = 0;
	double SlopeJump = 0.;
	for (double Radius : { 0.001, 0.035, 0.12, 0.24, 0.34 })
	{
		for (int32 K = 0; K <= 16; ++K)
		{
			const double Wear = K / 16.;
			double Side = 0.;
			auto Read = [&](double D) { return SlonkSurface::MesaFlank(D, Radius, Wear, Side); };
			double Last = Read(0.);
			const double Foot = Radius + 0.115 + 0.45 * Radius;
			for (int32 I = 1; I <= 512; ++I)
			{
				const double H = Read(Foot * I / 512.);
				Invalid += !FMath::IsFinite(H) || H < 0. || H > Last || Side < 0. || Side > 1.;
				Last = H;
			}
			Invalid += Last != 0. || Read(0.) != 1.;
			const double Toe = Radius + 0.047 + 0.008 * Wear;
			for (double D : { Radius - FMath::Min(Radius * 0.42, 0.012 + 0.055 * Wear), Toe, Foot })
			{
				const double Delta = 1.e-6;
				const double H = Read(D);
				const double Left = (H - Read(D - Delta)) / Delta;
				const double Right = (Read(D + Delta) - H) / Delta;
				SlopeJump = FMath::Max(SlopeJump, FMath::Abs(Right - Left));
			}
		}
	}
	// The continuous rim can recede past the original edge into the plateau.
	for (double Crest : { -0.365, -0.055 })
	{
		for (double Toe : { 0.21, 0.33 })
		{
			double Last = 1., Flank = 0.;
			for (int32 I = -400; I <= 1000; ++I)
			{
				const double H = SlonkSurface::CliffProfile(I / 1000., Crest, Toe, 1., 0.39, Flank);
				Invalid += !FMath::IsFinite(H) || H > Last || H < 0. || Flank < 0. || Flank > 1.;
				Last = H;
			}
			Invalid += Last != 0.;
		}
	}
	TestEqual(TEXT("Mesa walls descend continuously from the cap to the existing apron footprint"), Invalid, 0);
	TestTrue(TEXT("Crown, toe and apron have matching tangents"), SlopeJump < 0.005);
	double Side = 0.;
	const double Hard = SlonkSurface::MesaFlank(0.24, 0.24, 0., Side);
	TestTrue(TEXT("Softer rock loses more of the crown"), SlonkSurface::MesaFlank(0.24, 0.24, 1., Side) < Hard - 0.1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkTerrainFormationTest, "Slonk.Terrain.RocksFormations", SLONK_TEST_FLAGS)
bool FSlonkTerrainFormationTest::RunTest(const FString& Parameters)
{
	FPlanetTerrainParams P = EarthLike(6371.);
	FPlanetTerrainSample Ground;
	Ground.HeightCm = 200000.; Ground.Table = 1.f; Ground.Rock = 0.75f; Ground.Wet = 0.84f;
	auto Read = [&](const FVector& D, const FVector& Uphill, double Wave, bool bOn = true)
	{
		SlonkTerrain::FLedgeTune Tune;
		Tune.Formations = bOn ? 1. : 0.;
		SlonkTerrain::FLedgeTuneHere Here(Tune);
		FPlanetTerrainSample A = Ground;
		SlonkTerrain::Refine(P, D, 0.44, Wave, A, Uphill);
		return A;
	};
	int32 Lips = 0, Aprons = 0, Channels = 0, Turned = 0, Errors = 0;
	double Peak = 0.;
	for (int32 I = 0; I < 512; ++I)
	{
		const FVector D = Fibonacci(I, 512);
		const FVector E = FVector::CrossProduct(D, FVector::ZAxisVector).GetSafeNormal() * 0.44;
		const FPlanetTerrainSample A = Read(D, E, 25.);
		const FPlanetTerrainSample B = Read(D, E, 100.);
		Peak = FMath::Max(Peak, FMath::Abs(A.HeightCm - Read(D, E, 25., false).HeightCm));
		Lips += A.Shelf > 0.1f;
		Aprons += A.Scree > 0.1f;
		Channels += A.Runoff > 0.12f;
		Turned += FMath::Abs(A.Runoff - Read(D, FVector::CrossProduct(D, E), 25.).Runoff) > 0.1f;
		Errors += A.Shelf != B.Shelf || A.Scree != B.Scree || A.Runoff != B.Runoff;
		P.bRained = false;
		Errors += Read(D, E, 25.).Runoff != 0.f;
		P.bRained = true;
		Ground.Ice = 1.f;
		Errors += Read(D, E, 25.).HeightCm != Read(D, E, 25., false).HeightCm;
		Ground.Ice = 0.f;
		Errors += Read(D, E, 10000.).HeightCm != Read(D, E, 10000., false).HeightCm;
	}
	AddInfo(FString::Printf(TEXT("512 rock samples, %d lips, %d aprons, %d channels, maximum relief %.1f cm"), Lips, Aprons, Channels, Peak));
	TestTrue(TEXT("Shelves expose lips and collect scree below"), Lips > 20 && Aprons > 20 && Peak > 300.);
	TestTrue(TEXT("Runoff follows the terrain gradient"), Channels > 20 && Turned > 20);
	TestEqual(TEXT("Stable placement at close levels, no runoff without rain, no uplift on ice or at distance"), Errors, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkTerrainRockHistoryTest, "Slonk.Terrain.RocksHistory", SLONK_TEST_FLAGS)
bool FSlonkTerrainRockHistoryTest::RunTest(const FString& Parameters)
{
	using namespace SlonkSurface;
	FPlanetTerrainParams P = EarthLike(6371.);
	FPlanetTerrainSample T;
	T.HeightCm = 20000.; T.Wet = 0.87f; T.Slope = 0.05f;
	const FVector U = FVector(3., 5., 7.).GetSafeNormal();
	auto Model = MakeShared<FLandModel, ESPMode::ThreadSafe>();
	Model->N = 4;
	Model->Rock.Init((uint8)ERock::Limestone, 96);
	Model->Delta.Init(0.f, 96);
	P.Land = Model;
	const FSite Upland = Site(P, U, T);
	T.Bank = 0.91f;
	const FSite Bank = Site(P, U, T);
	TestTrue(TEXT("A river bank rounds stones beyond the damp upland"), Bank.Abrasion > Upland.Abrasion + 0.65);
	TestTrue(TEXT("Wet limestone dissolves"), Bank.Dissolved > 0.6);
	T.Slope = 1.5f;
	TestTrue(TEXT("Loose cobbles do not collect on a cliff"), Site(P, U, T).Abrasion < 0.01);
	T.Slope = 0.05f; T.Bank = 0.f;
	Model->Delta.Init(2000.f, 96);
	Model->UpdateMips();
	const FSite Fill = Site(P, U, T);
	Model->Delta.Init(-2000.f, 96);
	Model->UpdateMips();
	const FSite Cut = Site(P, U, T);
	TestTrue(TEXT("Cut and fill diverge even at the same slope"), Fill.Deposit > 0.9 && Cut.Exposure > 0.9 && Fill.Abrasion > Cut.Abrasion);
	Model->Rock.Init((uint8)ERock::Granite, 96);
	TestTrue(TEXT("Resistant granite survives the same rain"), Site(P, U, T).Dissolved < 0.01);
	P.Land.Reset();
	P.bRained = false; P.bAirless = true; P.Crust = (uint8)ECrust::Lunar;
	T.Bank = 1.f;
	const FSite Moon = Site(P, U, T);
	TestTrue(TEXT("No rain or beds on impact ground"), Moon.Abrasion == 0. && Moon.Bedding == 0. && Moon.Finish() == EFinish::Impact);
	P.Crust = (uint8)ECrust::Icy;
	TestTrue(TEXT("Fractured ice on an icy plain"), Site(P, U, T).Finish() == EFinish::Ice);
	P.Crust = (uint8)ECrust::Volcanic;
	TestTrue(TEXT("Fresh flows suppress sedimentary beds"), Site(P, U, T).Finish() == EFinish::Lava);
	P = MarsLike();
	P.Crust = (uint8)ECrust::Basaltic;
	T.Bank = 0.f; T.Table = 1.f;
	TestTrue(TEXT("Exposed sedimentary plateau on a basaltic planet"), Site(P, U, T).Finish() == EFinish::Bedded);
	// Compare the same field with and without the new ribs and across the
	// fine end of the LOD range. Bedrock cannot lift water or salt pans.
	auto Height = [&](FVector D, double Strength, double Wave, bool bSalt)
	{
		SlonkTerrain::FLedgeTune Tune;
		Tune.SurfaceRelief = Strength;
		SlonkTerrain::FLedgeTuneHere Here(Tune);
		FPlanetTerrainSample A = T;
		A.Salt = bSalt ? 1.f : 0.f;
		SlonkTerrain::Refine(P, D, 0.5, Wave, A);
		return A.HeightCm;
	};
	double Peak = 0.;
	for (int32 I = 0; I < 64; ++I)
	{
		const FVector D = Fibonacci(I, 64);
		Peak = FMath::Max(Peak, Height(D, 1., 25., false) - Height(D, 0., 25., false));
		TestEqual(TEXT("No added relief at coarse LOD"), Height(D, 1., 900., false), Height(D, 0., 900., false));
		TestEqual(TEXT("Salt crust stays level"), Height(D, 1., 25., true), Height(D, 0., 25., true));
	}
	TestTrue(TEXT("Walking-scale relief contributes to terrain"), Peak > 12. && Peak < 180.);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkTerrainDebrisTest, "Slonk.Terrain.RocksDebris", SLONK_TEST_FLAGS)
bool FSlonkTerrainDebrisTest::RunTest(const FString& Parameters)
{
	const FPlanetTerrainParams P = MarsLike();
	FScatterSettings S;
	int32 Large = 0, Chips = 0, Wedges = 0, Flakes = 0;
	for (int32 I = 0; I < 12; ++I)
	{
		const FVector Dir = Fibonacci(I, 12);
		for (const double Limit : { 26000., 1150. })
		{
			const int32 Depth = DepthFor(P, Limit);
			int32 Face; int64 X, Y;
			if (!UPlanetTerrainComponent::ChunkAt(Dir, Depth, Face, X, Y)) { continue; }
			const FRocks R = Build(P, S, Face, Depth, X, Y);
			for (int32 K = 0; K < SlonkGroundRocks::NumMeshes; ++K)
			{
				const EGroundRock Kind = (EGroundRock)SlonkGroundRocks::Profile(K);
				if (Kind == EGroundRock::Wedge) { Wedges += R.Xf[K].Num(); }
				if (Kind == EGroundRock::Flake) { Flakes += R.Xf[K].Num(); }
				for (const FTransform& T : R.Xf[K])
				{
					const double Width = T.GetScale3D().X;
					if (Width > 4. && (Kind == EGroundRock::Fin || Kind == EGroundRock::Shelf)) { ++Large; }
					if (Width < 0.06) { ++Chips; }
					if (T.ContainsNaN() || T.GetScale3D().GetMin() <= 0.) { AddError(TEXT("Invalid debris transform")); return false; }
				}
			}
			if (I == 3)
			{
				const uint32 Hash = UPlanetTerrainComponent::ChunkBuildCrcForTest(P, S, Face, Depth, X, Y);
				TestEqual(TEXT("Debris rebuild has identical transforms and material data"),
					UPlanetTerrainComponent::ChunkBuildCrcForTest(P, S, Face, Depth, X, Y), Hash);
				FScatterSettings Plain = S;
				Plain.bDebris = false;
				TestTrue(TEXT("Debris affects the generated chunk"), UPlanetTerrainComponent::ChunkBuildCrcForTest(P, Plain, Face, Depth, X, Y) != Hash);
			}
		}
	}
	AddInfo(FString::Printf(TEXT("Large outcrops %d, chips %d, wedges %d, flakes %d"), Large, Chips, Wedges, Flakes));
	TestTrue(TEXT("Dry ground includes both outcrops and gravel"), Large > 0 && Chips > 0);
	TestTrue(TEXT("Distinct fracture shapes"), Wedges > 0 && Flakes > 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkTerrainClimateNeutralTest, "Slonk.Terrain.ClimateNeutral", SLONK_TEST_FLAGS)
bool FSlonkTerrainClimateNeutralTest::RunTest(const FString& Parameters)
{
	// A world with no climate of its own (strangeness 0: the home system, the charted neighbours) is the world it always
	// was, bit for bit: every field of the samples of seven kinds of world at three levels of detail, and everything a
	// chunk build makes (the drawn ground, its attributes, the forest's cover, the rocks and plants), against hashes taken
	// before the climate axis was added (taken again when the ranges were worn into gullies, 2026-12-03, and when the gullies
	// were eased in over the ranges' fringe and the snow lay by them as they show, 2026-12-05; the desert's again when its snow
	// came to need the air's moisture, 2026-12-16, a cold dry world frosted and not white: it was 0x1da027ac, 0x432da15f,
	// 0x0af11a45, and its chunks 6 and 7 0x1b0323ad, 0x0dc62e22; and the two finer levels of all six, with chunks 4 to 7, when
	// the ranges came to be the same land for the rivers as for the eye, 2026-12-17, with none of their ridges finer than their
	// floor anywhere; and all of them, with chunks 4 to 7, when the ranges' coarsest ridges came to be spaced wider,
	// 2026-12-18, FMountainTune::Widen, so the rivers find their way between them; and the finest level of all six, with chunks
	// 4, 6 and 7, when the ranges' steep rock came to stand in ledges and crags, 2026-12-24, SlonkTerrain::FLedgeTune: with none
	// (Amount 0) the fields are what they were, 0xeed410a0, 0x9ebdbbe4, 0x3243cf96, 0x08d4e80e, 0xf858558c, 0xda3dfdf9; the
	// chunks were 0xe7435ea7, 0xa4f278e2 and 0x30ec93c6, and have the new boulders with ledges or without. And chunks 4 to 7
	// the same day, when a chunk came to measure its slope by the ground's own distances, not as if its grid were square, and to
	// show detail as fine as its level's cells and not its own: they were 0x1dd67f95, 0x46d6409e, 0xf7c75118 and 0x3bbe3268. And
	// all the fields' then too, with nothing in them changed, when the hash came to take in every field of a sample, where it
	// had left out nineteen: by those it had they are still 0x7a8943bf, 0x272c94b2, 0x38c0f14d, 0xf895fae4, 0x2c090e5e,
	// 0xd99900ae, 0xe63d76ba, 0x50335ed5, 0x0c790c61, 0xf1a3141b, 0xc860ca1f, 0xa42a1086, 0x4d6d974d, 0xe5e67cbb, 0xeca29ff8,
	// 0x5a0cb4c2, 0xf0178c00 and 0x8e5d3d06). The lava world's and the Mars's were taken again, and a moon's first, when worlds no
	// rain has worn came to have craters and lava for an Earth's ranges, 2026-12-25 (FPlanetTerrainParams::bRained): they were
	// 0xf7310906, 0x932085ff, 0x3c5c07a5, 0x30671102, 0xb687326d and 0x37931af2. The other four worlds' stayed as they were. And those
	// two again the same day, when each volcano came to have an outline of its own, where all of a size had one: with the one they are
	// still 0x1af2e5f1, 0x85f970ed, 0x6e304d5e, 0x81f18fbe, 0x7d445800 and 0x09b884c7.
	// The historical reference covers the pre-outcrop terrain. Apple Silicon
	// uses its own bit-exact reference, captured from the R166 sampler and
	// independently verified with the optional detail switched off.
	IConsoleVariable* Ribs = IConsoleManager::Get().FindConsoleVariable(TEXT("slonk.Terrain.Outcrops"));
	if (!TestNotNull(TEXT("Outcrop control"), Ribs)) { return false; }
	// The historical field hashes predate the near-surface ribs.
	SlonkTerrain::FLedgeTune Historical = SlonkTerrain::GLedgeTune;
	Historical.SurfaceRelief = 0.;
	Historical.Formations = 0.;
	const SlonkTerrain::FLedgeTuneHere ScopedHistorical(Historical);
	const float OriginalStrength = Ribs->GetFloat();
	Ribs->SetWithCurrentPriority(0.f);
	struct FWorld { const TCHAR* Name; FPlanetTerrainParams P; uint32 Golden[3]; uint32 Detailed[2] = {}; };
#if PLATFORM_MAC && PLATFORM_CPU_ARM_FAMILY
	const FWorld Worlds[] = {
		{ TEXT("Earth-like"), EarthLike(6371.0), { 0x49a8df3au, 0x3639fa99u, 0x8f72dfe9u }, { 0x40095007u, 0x07d8b636u } },
		{ TEXT("desert"), DesertLike(6371.0), { 0xb69543d7u, 0xab6a5e72u, 0xb6a093fcu } },
		{ TEXT("ocean"), OceanLike(), { 0x0b5bfa3du, 0x71a84944u, 0xcefeb11cu }, { 0xd5f111beu, 0x928b0ee1u } },
		{ TEXT("ice"), IceLike(), { 0xf4a6ddd8u, 0xdceed622u, 0xae78bb98u }, { 0xddd6874au, 0xc5ead201u } },
		{ TEXT("lava"), LavaLike(), { 0x826090c4u, 0xb27c9754u, 0x54f01016u } },
		{ TEXT("Mars"), MarsLike(), { 0xe1fd2586u, 0xe96afce6u, 0x5175e197u } },
		{ TEXT("moon"), MoonLike(), { 0x15b4b0fbu, 0xad627b91u, 0xe8e69883u } },
	};
#else
	const FWorld Worlds[] = {
		{ TEXT("Earth-like"), EarthLike(6371.0), { 0x643ba3e7u, 0xeffecf50u, 0xc3d75364u } },
		{ TEXT("desert"), DesertLike(6371.0), { 0x7f2f330au, 0x54c1b04bu, 0x12d8b5e3u } },
		{ TEXT("ocean"), OceanLike(), { 0xcf633a6au, 0x148b500eu, 0xe0349d07u } },
		{ TEXT("ice"), IceLike(), { 0xb7923e2eu, 0xf9a6c72eu, 0x1440d8e5u } },
		{ TEXT("lava"), LavaLike(), { 0xfe417923u, 0x207c81b2u, 0x5b734588u } },
		{ TEXT("Mars"), MarsLike(), { 0x97cde6ffu, 0xda87f78bu, 0xb5b33353u } },
		{ TEXT("moon"), MoonLike(), { 0x7b81b441u, 0x12531cc1u, 0x2d845d08u } },
	};
#endif
	const double Levels[3] = { 0.0, 2.0e4, 2.0e6 };
	for (const FWorld& W : Worlds)
	{
		for (int32 L = 0; L < 3; ++L)
		{
			const uint32 Crc = CrcField(W.P, 4096, Levels[L], Historical);
			AddInfo(FString::Printf(TEXT("%s at %.0f cm: 0x%08xu"), W.Name, Levels[L], Crc));
			TestEqual(FString::Printf(TEXT("the %s world's field at %.0f cm is as it was"), W.Name, Levels[L]), Crc, W.Golden[L]);
		}
	}
	// (The desert's scrub chunk, 5, taken again when the plants came to read their ground's wetness across the drawn
	// triangle, as its salt is, 2026-12-06. The deep ones, 2, 3, 4, 6 and 7 (cells of 2.4 m and less), taken again when their
	// structure came to be laid between the points of a lattice 5 m apart where it is smooth, 2026-12-07
	// (slonk.Terrain.StructureSpacing; at 0 they build as they did: 0x820c2b4b, 0xcde25a2e, 0x5a5258c1, 0xd8248107,
	// 0xe824d8e1). And 4 again the same day, when the fields laid between those points were kept within the points' own (it
	// was 0xf370e94b). And all eight the same day again, when each rock and plant came to carry an eleventh float, the
	// longest edge of a chunk that carries it (SlonkScatter::CarriedEdge), for its fade in: with that float left out of the
	// hash they built as before, at both spacings; at 0 the deep ones are now 0x3f4ff1df, 0x50a97840, 0xf9e7a5cc, 0x484fe704
	// and 0x8ca78ccc. And the six with plants, 0 to 5, when the woods came to stand in patches of every size, by the rain and
	// how the ground lies, 2026-12-22: they were 0xc695d4b5, 0x6cc22305, 0xd577c1da, 0x9c142997, 0x6edf3334 and 0x7716d697. And
	// all but 1 when the loose rocks and the grass on slopes took the ground's new colours, 2026-12-23 (SlonkScatter::RockShade,
	// GrassOnSlope; with those two left out they build as they did: 0x23f50b0c, 0xe4be5dd2, 0x4d5f94e9, 0xf0d6bf79, 0x38620f02,
	// 0x110f8c25, 0xecd235b3).)
#if PLATFORM_MAC && PLATFORM_CPU_ARM_FAMILY
	const uint32 GoldenChunks_[] = { 0x541efc89u, 0x2cac5173u, 0xc561f882u, 0xecf46308u, 0x24d2a291u, 0xe12fc9b9u, 0xb43cce8cu, 0x727fd0dfu };
#else
	const uint32 GoldenChunks_[] = { 0x74916790u, 0xadc9d66au, 0xbf3e59fau, 0xe3d47ee5u, 0xc511438du, 0x53728c55u, 0xd09596bdu, 0xa7269e05u };
#endif
	// These historical hashes include the original four rock classes.
	TArray<FGoldenChunk> Chunks = GoldenChunks();
	for (FGoldenChunk& C : Chunks) { C.S.bDebris = false; }
	TestEqual(TEXT("the golden chunks"), Chunks.Num(), (int32)UE_ARRAY_COUNT(GoldenChunks_));
	for (int32 i = 0; i < Chunks.Num() && i < (int32)UE_ARRAY_COUNT(GoldenChunks_); ++i)
	{
		const FGoldenChunk& C = Chunks[i];
		const uint32 Crc = UPlanetTerrainComponent::ChunkBuildCrcForTest(C.P, C.S, C.Face, C.Depth, C.X, C.Y);
		AddInfo(FString::Printf(TEXT("chunk %d (f%d d%d %lld, %lld): 0x%08xu"), i, C.Face, C.Depth, C.X, C.Y, Crc));
		TestEqual(FString::Printf(TEXT("chunk %d builds as it did"), i), Crc, GoldenChunks_[i]);
	}
#if PLATFORM_MAC && PLATFORM_CPU_ARM_FAMILY
	// Also pin the new default. Only the two finer bands on wet worlds
	// and the rocky chunk selected by the search change on this platform.
	Ribs->SetWithCurrentPriority(1.f);
	for (const FWorld& W : Worlds)
	{
		for (int32 L = 0; L < 3; ++L)
		{
			const uint32 Expected = L < 2 && W.Detailed[L] != 0 ? W.Detailed[L] : W.Golden[L];
			TestEqual(FString::Printf(TEXT("%s with outcrops at %.0f cm"), W.Name, Levels[L]), CrcField(W.P, 4096, Levels[L], Historical), Expected);
		}
	}
	TArray<FGoldenChunk> WithRibs = GoldenChunks();
	for (FGoldenChunk& C : WithRibs) { C.S.bDebris = false; }
	TestEqual(TEXT("the detailed chunks"), WithRibs.Num(), (int32)UE_ARRAY_COUNT(GoldenChunks_));
	for (int32 I = 0; I < WithRibs.Num() && I < (int32)UE_ARRAY_COUNT(GoldenChunks_); ++I)
	{
		const FGoldenChunk& C = WithRibs[I];
		const uint32 Crc = UPlanetTerrainComponent::ChunkBuildCrcForTest(C.P, C.S, C.Face, C.Depth, C.X, C.Y);
		TestEqual(FString::Printf(TEXT("chunk %d with outcrops"), I), Crc, I == 4 ? 0x2823ae32u : GoldenChunks_[I]);
	}
#endif
	Ribs->SetWithCurrentPriority(OriginalStrength);
	// The snowline is the old formula's, bit for bit, at any length of direction, and so is the latitude the searches
	// steer by.
	FRandomStream R(1234);
	int32 Off = 0, ColdOff = 0;
	for (int32 i = 0; i < 10000; ++i)
	{
		const FVector Dir = R.GetUnitVector() * FMath::Pow(10.0, R.FRandRange(-3.0, 9.0));
		FPlanetTerrainParams P = EarthLike(6371.0);
		P.SnowlineCm = R.FRandRange(0.0, 8.0e5);
		const double Cos2 = FMath::Max(1.0 - Dir.Z * Dir.Z / FMath::Max(Dir.SizeSquared(), 1e-12), 0.0);
		const double Old = P.SnowlineCm * FMath::Pow(Cos2, 0.75);
		Off += SlonkTerrain::SnowlineCm(P, Dir) == Old ? 0 : 1;
		ColdOff += SlonkTerrain::ClimateColdness(P, Dir) == FMath::Abs(Dir.Z) ? 0 : 1;
	}
	TestEqual(TEXT("the snowline is the old formula's, bit for bit"), Off, 0);
	TestEqual(TEXT("the searches' coldness is the old latitude, bit for bit"), ColdOff, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkTerrainWoodsFarAndNearTest, "Slonk.Terrain.WoodsFarAndNear", SLONK_TEST_FLAGS)
bool FSlonkTerrainWoodsFarAndNearTest::RunTest(const FString& Parameters)
{
	// Where the woods stand, as each level of chunks reads it (SlonkScatter::ForestAt, by how far apart its points are), over
	// dry country and wet: the same share of the ground from any distance, no level far off the one finer (so none shows
	// where it meets the next), and the finest levels the same to the bit as a spot read alone.
	// (On worlds of three sizes: where its levels fall against the patches' widths goes by a world's size.)
	constexpr int32 Num = 20000;
	int32 Fine = 0;
	for (const double Km : { 6371.0, 4700.0, 2900.0 })
	for (const double Wet : { 0.3, 0.66, 0.95 })
	{
		const FPlanetTerrainParams P = EarthLike(Km);
		TArray<double> Last;
		double Near = 0.0, WorstShare = 0.0, WorstStep = 0.0;
		FString Row;
		for (int32 Depth = 20; Depth >= 3; --Depth)
		{
			FRandomStream R(77);
			TArray<double> Now;
			double Sum = 0.0, Step = 0.0;
			for (int32 i = 0; i < Num; ++i)
			{
				SlonkScatter::FSpot Sp;
				Sp.Up = R.GetUnitVector();
				Sp.Wet = Wet;
				const double Alone = Depth == 20 ? SlonkScatter::ForestAt(P, Sp) : 0.0;
				Sp.CellCm = 0.5 * UE_DOUBLE_PI * P.RadiusCm / ((double)((int64)1 << Depth) * 64.0);
				Now.Add(SlonkScatter::ForestAt(P, Sp));
				Fine += Depth == 20 && Now.Last() != Alone ? 1 : 0;
				Sum += Now.Last();
				if (Last.Num() > 0) { Step += FMath::Square(Now.Last() - Last[i]); }
			}
			Sum /= Num; Step = FMath::Sqrt(Step / Num);
			if (Depth == 20) { Near = Sum; }
			WorstShare = FMath::Max(WorstShare, FMath::Abs(Sum - Near));
			WorstStep = FMath::Max(WorstStep, Step);
			if (Depth <= 13) { Row += FString::Printf(TEXT(" %d: %.3f (%.3f)"), Depth, Sum, Step); }
			Last = MoveTemp(Now);
		}
		AddInfo(FString::Printf(TEXT("%.0f km, where it is wet by %.2f: woods on %.3f of the ground; by level (and how far off the finer one, rms):%s"), Km, Wet, Near, *Row));
		TestTrue(TEXT("as much of the ground wooded from any distance, to 3 parts in 100"), WorstShare < 0.03);
		TestTrue(TEXT("no level far off the one finer: 0.2 of a wood's whole cover at the most, rms"), WorstStep < 0.2);
	}
	TestEqual(TEXT("the finest chunks read what a spot alone does"), Fine, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkTerrainLedgesTest, "Slonk.Terrain.Ledges", SLONK_TEST_FLAGS)
bool FSlonkTerrainLedgesTest::RunTest(const FString& Parameters)
{
	// The ledges and crags of a range's steep rock (SlonkTerrain::FLedgeTune): the ground steeper than without them, by its own
	// heights; on the mean where it was; no jumps in it; what trees and boulders read of it the same at every level; each level
	// of chunks near the next, and no hole between two chunks a level apart that a skirt does not cover; and none on a moon.
	// (On the field's own ranges, whose land no water has shaped. By lakes and rivers, on land it has: Slonk.Land.Lakes.)
	SlonkTerrain::FLedgeTune With, None;
	With.Amount = 1.0;
	None.Amount = 0.0;
	const FPlanetTerrainParams P = EarthLike(6371.0);
	const auto Read = [&](const FPlanetTerrainParams& W, const FVector& D, double Wl, bool bWith)
	{
		const SlonkTerrain::FLedgeTuneHere Here(bWith ? With : None);
		return SlonkTerrain::Sample(W, D, Wl);
	};
	/** Steep rock: on a hillside a range's land can have, rock, and no canyon's wall. */
	const auto Steep = [&](const FPlanetTerrainParams& W, int32 Num, int32 Seed)
	{
		TArray<FVector> Out;
		FRandomStream R(Seed);
		for (int32 Round = 0; Round < 60 && Out.Num() < Num; ++Round)
		{
			TArray<FVector> D;
			for (int32 i = 0; i < 40000; ++i) { D.Add(R.GetUnitVector()); }
			TArray<uint8> Ok;
			Ok.SetNumZeroed(D.Num());
			ParallelFor(D.Num(), [&](int32 i)
			{
				const FPlanetTerrainSample A = SlonkTerrain::SampleStructure(W, D[i], 2.0e5);
				if (A.bWater || A.Mountain < 0.2f || A.HeightCm < 2.0e4) { return; }
				const FPlanetTerrainSample B = Read(W, D[i], 100.0, false);
				Ok[i] = B.Slope > 0.35f && B.Slope < 0.9f && B.Rock > 0.5f && B.Wall <= 0.f;
			});
			for (int32 i = 0; i < D.Num() && Out.Num() < Num; ++i) { if (Ok[i]) { Out.Add(D[i]); } }
		}
		return Out;
	};
	const auto Beside = [](const FVector& D, double Cm, double R, bool bOther)
	{
		const FVector E1 = FVector::CrossProduct(D, FMath::Abs(D.Z) < 0.9 ? FVector::ZAxisVector : FVector::XAxisVector).GetSafeNormal(), E2 = FVector::CrossProduct(D, E1);
		return (D + (bOther ? E2 : E1) * (Cm / R)).GetSafeNormal();
	};
	const TArray<FVector> At = Steep(P, 12000, 4242);
	if (!TestTrue(TEXT("steep rock to look at"), At.Num() >= 8000)) { return false; }
	// ---- no jumps: along lines over that ground, wherever two places a quarter of a metre apart stand further apart than the
	// hillside takes them, what lies between is halved down to a hundredth of a millimetre. A cliff comes down with it, a jump
	// does not (each bed was moved by a mean of its own, and where two met a wall one cell wide stood along the hillside, its top
	// a saw's teeth). ----
	for (int32 On = 0; On < 2; ++On)
	{
		constexpr int32 Lines = 400;
		TArray<double> Jump;
		TArray<int32> Steps;
		Jump.SetNumZeroed(Lines);
		Steps.SetNumZeroed(Lines);
		ParallelFor(Lines, [&](int32 q)
		{
			const auto H = [&](double Cm) { return (double)Read(P, Beside(At[q], Cm, P.RadiusCm, q % 2 != 0), 50.0, On != 0).HeightCm; };
			double Was = H(0.0);
			for (int32 i = 1; i <= 240; ++i)
			{
				const double Now = H(i * 25.0);
				if (FMath::Abs(Now - Was) > 20.0)
				{
					++Steps[q];
					double Lo = (i - 1) * 25.0, Hi = i * 25.0, HLo = Was, HHi = Now;
					while (Hi - Lo > 0.001)
					{
						const double Mid = 0.5 * (Lo + Hi), HMid = H(Mid);
						if (FMath::Abs(HMid - HLo) > FMath::Abs(HHi - HMid)) { Hi = Mid; HHi = HMid; }
						else { Lo = Mid; HLo = HMid; }
					}
					Jump[q] = FMath::Max(Jump[q], FMath::Abs(HHi - HLo));
				}
				Was = Now;
			}
		});
		double Most = 0.0;
		int32 Looked = 0, Jumps = 0;
		for (int32 q = 0; q < Lines; ++q) { Most = FMath::Max(Most, Jump[q]); Looked += Steps[q]; Jumps += Jump[q] > 2.0 ? 1 : 0; }
		AddInfo(FString::Printf(TEXT("%s: %d lines of 60 m: %d steep steps looked into, a jump on %d of the lines, the most %.2f cm within a hundredth of a millimetre"), On ? TEXT("with ledges") : TEXT("without"), Lines, Looked, Jumps, Most));
		TestTrue(TEXT("the ground has no jumps"), Jumps == 0 && Looked >= 100);
	}
	// ---- how steep it stands, by its own heights a metre apart; its height on the mean; and from level to level ----
	{
		constexpr double Wl[7] = { 50.0, 100.0, 200.0, 400.0, 800.0, 1600.0, 3200.0 };
		struct FAt { double H[2][7] = {}; double Rise[2] = {}; float Slope[7] = {}; };
		TArray<FAt> Seen;
		Seen.SetNum(At.Num());
		ParallelFor(At.Num(), [&](int32 i)
		{
			FAt& A = Seen[i];
			for (int32 On = 0; On < 2; ++On)
			{
				for (int32 L = 0; L < 7; ++L) { const FPlanetTerrainSample S = Read(P, At[i], Wl[L], On != 0); A.H[On][L] = S.HeightCm; if (On) { A.Slope[L] = S.Slope; } }
				const double Hx = Read(P, Beside(At[i], 100.0, P.RadiusCm, false), Wl[0], On != 0).HeightCm, Hy = Read(P, Beside(At[i], 100.0, P.RadiusCm, true), Wl[0], On != 0).HeightCm;
				A.Rise[On] = FMath::Sqrt(FMath::Square(Hx - A.H[On][0]) + FMath::Square(Hy - A.H[On][0])) / 100.0;
			}
		});
		double Over45[2] = {}, Over60[2] = {}, Mean = 0.0;
		int32 Turned = 0;
		for (const FAt& A : Seen)
		{
			for (int32 On = 0; On < 2; ++On) { Over45[On] += (A.Rise[On] > 1.0 ? 100.0 : 0.0) / Seen.Num(); Over60[On] += (A.Rise[On] > 1.73 ? 100.0 : 0.0) / Seen.Num(); }
			Mean += (A.H[1][0] - A.H[0][0]) / Seen.Num();
			for (int32 L = 1; L < 7; ++L) { Turned += FMath::Abs(A.Slope[L] - A.Slope[0]) > 0.1f ? 1 : 0; }
		}
		AddInfo(FString::Printf(TEXT("%d places on steep rock: by heights a metre apart %.1f%% steeper than 45 degrees (%.1f%% without), %.1f%% than 60 (%.1f%%); the ground moved by %.0f cm on the mean; the slope read of it changed with the level at %d"),
			Seen.Num(), Over45[1], Over45[0], Over60[1], Over60[0], Mean, Turned));
		TestTrue(TEXT("more of the steep rock in cliffs than without"), Over45[1] >= Over45[0] + 3.0 && Over60[1] >= Over60[0] + 2.0);
		// (On this world, which FLedgeTune::Stands was fitted to. On most others it rises, by up to 1.6 m.)
		TestTrue(TEXT("the ground on the mean where it was, to 40 cm"), FMath::Abs(Mean) <= 40.0);
		// (But at a place in a thousand, where the structure itself is not quite the same height at two levels, by a cliff's edge.)
		TestTrue(TEXT("its slope as trees and boulders read it the same at every level"), Turned * 1000 <= 6 * Seen.Num());
		// (A chunk splits 1.6 of its edges off, a hundred of its cells: half a cell there is some five pixels of a 1920-wide view.)
		FString Row;
		for (int32 L = 0; L < 6; ++L)
		{
			TArray<double> D;
			for (const FAt& A : Seen) { D.Add(FMath::Abs(A.H[1][L + 1] - A.H[1][L])); }
			D.Sort();
			const double At95 = D[D.Num() * 95 / 100], Cell = 0.5 * Wl[L + 1];
			Row += FString::Printf(TEXT(" %.2f>%.2f m: %.0f cm"), 0.5 * Cell / 100.0, Cell / 100.0, At95);
			TestTrue(FString::Printf(TEXT("from cells of %.2f m to ones of %.2f m it moves by half a cell or less at 95 places in 100 (%.2f m)"), Cell / 100.0, 0.5 * Cell / 100.0, At95 / 100.0), At95 <= 0.5 * Cell);
		}
		AddInfo(FString::Printf(TEXT("from cells to ones twice as wide, moved at the 95th place of 100:%s"), *Row));
	}
	// ---- what is drawn: a chunk against the one beside it, along the edge they share, on any of its four sides. Wherever one
	// stands over the other it is by no more than its skirt hangs: no hole. And two of the same level stand as high as each other
	// there, over an edge between two of the cube's faces too, where their rows and columns run different ways (each read the
	// slope as if its grid were square and evenly spaced, by a different amount off on each, and where the slope says whether the
	// rock stands in ledges a straight wall of up to 28 m stood along the edge). ----
	constexpr int32 Steps = 64;
	{
		// Steep rock right by the faces' edges, on them all.
		TArray<FVector> ByFaces;
		{
			FRandomStream R(91);
			for (int32 Round = 0; Round < 40 && ByFaces.Num() < 150; ++Round)
			{
				TArray<FVector> D;
				for (int32 i = 0; i < 20000; ++i)
				{
					const int32 F = R.RandRange(0, 5), Side = R.RandRange(0, 3);
					const double T = R.FRandRange(-1.f, 1.f), In = 1.0 - 1.0e-7;
					D.Add(SlonkTerrain::CubeDir(F, Side == 0 ? -In : Side == 1 ? In : T, Side == 2 ? -In : Side == 3 ? In : T));
				}
				TArray<uint8> Ok;
				Ok.SetNumZeroed(D.Num());
				ParallelFor(D.Num(), [&](int32 i)
				{
					const FPlanetTerrainSample A = SlonkTerrain::SampleStructure(P, D[i], 2.0e5);
					if (A.bWater || A.Mountain < 0.2f || A.HeightCm < 2.0e4) { return; }
					const FPlanetTerrainSample B = Read(P, D[i], 100.0, false);
					Ok[i] = B.Slope > 0.35f && B.Slope < 0.9f && B.Rock > 0.5f && B.Wall <= 0.f;
				});
				for (int32 i = 0; i < D.Num() && ByFaces.Num() < 150; ++i) { if (Ok[i]) { ByFaces.Add(D[i]); } }
			}
		}
		TestTrue(TEXT("steep rock by the cube's faces' edges to look at"), ByFaces.Num() >= 100);
		struct FTally { int32 Edges = 0, Holes = 0, TooTall = 0; double Past = 0.0, Tallest = 0.0; };
		// [with ledges][the same level or a level coarser beside it][within a face or over its edge]
		FTally Seen[2][2][2];
		FCriticalSection Lock;
		for (const double CellCm : { 30.0, 60.0, 120.0, 240.0, 480.0, 960.0, 1950.0 })
		{
			const int32 Dp = DepthFor(P, CellCm * Steps);
			ParallelFor(80, [&](int32 q)
			{
				int32 Fc = 0;
				int64 X = 0, Y = 0;
				if (!UPlanetTerrainComponent::ChunkAt(q < 40 ? At[q * 7] : ByFaces[(q - 40) % ByFaces.Num()], Dp, Fc, X, Y)) { return; }
				const double Wd = 2.0 / (double)((int64)1 << Dp), U0 = -1.0 + Wd * X, V0 = -1.0 + Wd * Y;
				for (int32 On = 0; On < 2; ++On)
				{
					const SlonkTerrain::FLedgeTuneHere Here(On ? With : None);
					TArray<float> A;
					double SkirtA = 0.0;
					UPlanetTerrainComponent::BuildChunkHeightsForTest(P, Fc, Dp, X, Y, Steps, A, -1, -1.0, &SkirtA);
					for (int32 Side = 0; Side < 4; ++Side)
					{
						for (int32 Up = 0; Up < 2; ++Up)
						{
							// (The chunk across this side: read a hundredth of a chunk past it, on whichever face that is.)
							int32 Fb = 0;
							int64 Xb = 0, Yb = 0;
							const FVector Across = SlonkTerrain::CubeDir(Fc, U0 + Wd * (Side == 0 ? -0.01 : Side == 1 ? 1.01 : 0.4), V0 + Wd * (Side == 2 ? -0.01 : Side == 3 ? 1.01 : 0.4));
							if (!UPlanetTerrainComponent::ChunkAt(Across, Dp - Up, Fb, Xb, Yb) || (Fb == Fc && Xb == X >> Up && Yb == Y >> Up)) { continue; }
							TArray<float> B;
							double SkirtB = 0.0;
							UPlanetTerrainComponent::BuildChunkHeightsForTest(P, Fb, Dp - Up, Xb, Yb, Steps, B, -1, -1.0, &SkirtB);
							if (A.Num() == 0 || B.Num() == 0) { continue; }
							double Past = -1.0e9, Tallest = 0.0;
							for (int32 k = 0; k <= Steps; ++k)
							{
								const int32 I = Side == 0 ? 0 : Side == 1 ? Steps : k, J = Side == 2 ? 0 : Side == 3 ? Steps : k;
								// (A ten-thousandth of a cell over the edge, and in from its ends, so it is read on the other chunk.)
								const double E = 1.0e-4 * Wd / Steps, Ends = k == 0 ? E : k == Steps ? -E : 0.0;
								const FVector D = SlonkTerrain::CubeDir(Fc, U0 + Wd * I / Steps + (Side == 0 ? -E : Side == 1 ? E : Ends), V0 + Wd * J / Steps + (Side == 2 ? -E : Side == 3 ? E : Ends));
								const double Ha = A[J * (Steps + 1) + I], Hb = UPlanetTerrainComponent::ChunkHeightAtForTest(B, Steps, Dp - Up, Xb, Yb, D);
								Past = FMath::Max(Past, Ha > Hb ? Ha - Hb - SkirtA : Hb - Ha - SkirtB);
								Tallest = FMath::Max(Tallest, FMath::Abs(Ha - Hb));
							}
							FScopeLock Hold(&Lock);
							FTally& T = Seen[On][Up][Fb != Fc ? 1 : 0];
							++T.Edges; T.Holes += Past > 0.0 ? 1 : 0; T.TooTall += Tallest > FMath::Max(100.0, CellCm / 6.0) ? 1 : 0;
							T.Past = FMath::Max(T.Past, Past); T.Tallest = FMath::Max(T.Tallest, Tallest);
						}
					}
				}
			});
		}
		for (int32 Up = 0; Up < 2; ++Up)
		{
			for (int32 Over = 0; Over < 2; ++Over)
			{
				const FTally& T = Seen[1][Up][Over];
				const FTally& N = Seen[0][Up][Over];
				const FString What = FString::Printf(TEXT("chunks %s, %s"), Up ? TEXT("a level apart") : TEXT("of the same level"), Over ? TEXT("over an edge between two faces") : TEXT("within a face"));
				AddInfo(FString::Printf(TEXT("%s, on steep rock: %d edges, a hole past the skirts at %d (%d without ledges), %.0f cm at the most (%.0f); the tallest step between them %.0f cm (%.0f), over a metre and a sixth of a cell at %d (%d)"),
					*What, T.Edges, T.Holes, N.Holes, T.Past, N.Past, T.Tallest, N.Tallest, T.TooTall, N.TooTall));
				TestTrue(FString::Printf(TEXT("%s: enough of them"), *What), T.Edges >= 100);
				TestEqual(FString::Printf(TEXT("%s: no hole between them"), *What), T.Holes + N.Holes, 0);
				// (Over a face's edge the slope is read from points a step to either side of it, on two grids: the same to the first
				// order alone. A sixth of a cell is under two pixels from as near as such a chunk is drawn.)
				if (Up == 0) { TestTrue(FString::Printf(TEXT("%s: as high as each other"), *What), T.TooTall + N.TooTall == 0); }
			}
		}
	}
	// ---- and the drawn ground is the field's own, which buildings, fauna and the ship's clearance are read from: at the drawn
	// points themselves, on steep rock all over the faces ----
	for (const double CellCm : { 30.0, 480.0, 1950.0 })
	{
		const int32 Dp = DepthFor(P, CellCm * Steps);
		const double Wl = P.RadiusCm * UE_DOUBLE_PI / ((double)((int64)1 << Dp) * Steps);
		TArray<double> Off[2];
		FCriticalSection Lock;
		ParallelFor(60, [&](int32 q)
		{
			int32 Fc = 0;
			int64 X = 0, Y = 0;
			if (!UPlanetTerrainComponent::ChunkAt(At[q * 11 + 5], Dp, Fc, X, Y)) { return; }
			const double Wd = 2.0 / (double)((int64)1 << Dp);
			for (int32 On = 0; On < 2; ++On)
			{
				TArray<float> A;
				{
					const SlonkTerrain::FLedgeTuneHere Here(On ? With : None);
					UPlanetTerrainComponent::BuildChunkHeightsForTest(P, Fc, Dp, X, Y, Steps, A);
				}
				TArray<double> Mine;
				for (int32 J = 0; J <= Steps && A.Num() > 0; J += 4)
				{
					for (int32 I = 0; I <= Steps; I += 4)
					{
						const FPlanetTerrainSample S = Read(P, SlonkTerrain::CubeDir(Fc, -1.0 + Wd * (X + (double)I / Steps), -1.0 + Wd * (Y + (double)J / Steps)), Wl, On != 0);
						if (!S.bWater) { Mine.Add(FMath::Abs(S.HeightCm - A[J * (Steps + 1) + I])); }
					}
				}
				FScopeLock Hold(&Lock);
				Off[On].Append(Mine);
			}
		});
		for (TArray<double>& O : Off) { O.Sort(); }
		if (!TestTrue(TEXT("drawn points to read"), Off[1].Num() > 10000)) { continue; }
		const auto Part = [](const TArray<double>& O, double Of) { return O[FMath::Min((int32)(Of * O.Num()), O.Num() - 1)]; };
		AddInfo(FString::Printf(TEXT("cells of %.1f m: %d drawn points against the field there: %.0f cm off at the 95th place of 100, %.0f at the 99th, %.0f at the most (without ledges %.0f, %.0f, %.0f)"),
			Wl / 200.0, Off[1].Num(), Part(Off[1], 0.95), Part(Off[1], 0.99), Off[1].Last(), Part(Off[0], 0.95), Part(Off[0], 0.99), Off[0].Last()));
		TestTrue(TEXT("the drawn ground is the field's, to half a metre at 99 places in 100"), Part(Off[1], 0.99) <= 50.0);
	}
	// ---- none where the rock was never laid in beds: a moon's ----
	{
		FPlanetTerrainParams Moon;
		Moon.RadiusCm = 1.737e8; Moon.Seed = FVector(3.1, 7.7, 1.3); Moon.bAirless = true; Moon.Moisture = 0.f;
		Moon.Mountains = 0.3f; Moon.MountainHeight = 0.3f; Moon.Canyons = 0.f; Moon.Strata = 0.2f; Moon.ReliefCm = 0.008 * Moon.RadiusCm; Moon.Craters = 1.f;
		int32 Off = 0;
		for (int32 i = 0; i < 4000; ++i)
		{
			const FVector D = Fibonacci(i, 4000);
			Off += Read(Moon, D, 100.0, true).HeightCm == Read(Moon, D, 100.0, false).HeightCm ? 0 : 1;
		}
		TestEqual(TEXT("no ledges on a moon"), Off, 0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkTerrainScatterCarriedEdgeTest, "Slonk.Terrain.ScatterCarriedEdge", SLONK_TEST_FLAGS)
bool FSlonkTerrainScatterCarriedEdgeTest::RunTest(const FString& Parameters)
{
	// Each rock and plant carries the longest edge of a chunk that carries it (SlonkScatter::CarriedEdge), which the
	// materials fade it in by as its chunk is first drawn: only where the chunk drawn there before was longer, and so had
	// none of it. For the golden chunks, each built with its parent and its parent's parent: every piece a chunk has is
	// one it carries by its own edge; none a coarser chunk has is taken as new to it (it would blink out and fade back in
	// as that chunk splits); and of those taken as carried on, how many the coarser one has (the others differ by what
	// the coarser ground under them says, and come in at once, as every piece did before).
	int32 Pieces = 0, NotOwn = 0, NewButThere = 0, Carried = 0, CarriedThere = 0, New = 0;
	for (const FGoldenChunk& C : GoldenChunks())
	{
		TArray<FTransform> Xf[4][SlonkScatter::NumMeshes];
		TArray<double> Drawn[4][SlonkScatter::NumMeshes];
		TArray<float> Cu[4][SlonkScatter::NumMeshes];
		double Edge[4] = {};
		for (int32 Up = 0; Up < 3 && C.Depth - Up >= 0; ++Up)
		{
			UPlanetTerrainComponent::BuildChunkScatterForTest(C.P, C.S, C.Face, C.Depth - Up, C.X >> Up, C.Y >> Up, 64, Xf[Up], Drawn[Up], nullptr, nullptr, nullptr, nullptr, &Cu[Up], &Edge[Up]);
		}
		const double R = C.P.RadiusCm;
		for (int32 Up = 0; Up < 3; ++Up)
		{
			for (int32 K = 0; K < SlonkScatter::NumMeshes; ++K)
			{
				for (int32 i = 0; i < Xf[Up][K].Num(); ++i)
				{
					const double Carries = Cu[Up][K][i * SlonkScatter::NumCustomFloats + SlonkScatter::CarriedEdge];
					++Pieces;
					NotOwn += Carries < Edge[Up] ? 1 : 0;
				}
			}
		}
		// The child's pieces against each coarser chunk's (the same candidate stands at the same direction on every level).
		for (int32 Up = 1; Up < 3; ++Up)
		{
			for (int32 K = 0; K < SlonkScatter::NumMeshes; ++K)
			{
				TArray<FVector> There;
				for (const FTransform& T : Xf[Up][K]) { There.Add(T.GetLocation().GetSafeNormal()); }
				for (int32 i = 0; i < Xf[0][K].Num(); ++i)
				{
					const FVector Dir = Xf[0][K][i].GetLocation().GetSafeNormal();
					bool bThere = false;
					for (const FVector& D : There) { if ((D - Dir).Size() * R < 1.0) { bThere = true; break; } }
					const double Carries = Cu[0][K][i * SlonkScatter::NumCustomFloats + SlonkScatter::CarriedEdge];
					if ((float)Edge[Up] > (float)Carries) { ++New; NewButThere += bThere ? 1 : 0; }
					else { ++Carried; CarriedThere += bThere ? 1 : 0; }
				}
			}
		}
	}
	AddInfo(FString::Printf(TEXT("%d pieces on the golden chunks and their parents and grandparents, %d not carried by their own chunk's edge; of the chunks' own against the coarser two: %d taken as new (%d of them there), %d as carried on (%d there, %.1f%%)"),
		Pieces, NotOwn, New, NewButThere, Carried, CarriedThere, Carried > 0 ? 100.0 * CarriedThere / Carried : 0.0));
	TestTrue(TEXT("pieces to follow, new and carried on"), Pieces > 1000 && New > 100 && Carried > 100);
	TestEqual(TEXT("every piece a chunk has is one its edge carries"), NotOwn, 0);
	TestEqual(TEXT("none a coarser chunk has is taken as new"), NewButThere, 0);
	return true;
}

namespace
{
	/** An Earth-like world held to its star along +X: under the star the hottest a roll gives (2.8 times the Earth-like
	 *  equator's heat), its terminator 0.6 of it, its far side 0.4 of the liquid range below freezing. */
	FPlanetTerrainParams LockedEarth(const FVector& Axis = FVector::XAxisVector)
	{
		FPlanetTerrainParams P = EarthLike(6371.0);
		const double T0 = SlonkTerrain::LapseNPerCm * P.SnowlineCm;
		P.Climate = EClimateModel::Locked;
		P.ClimateAxis = Axis.GetSafeNormal();
		P.DayN = (float)(T0 * 2.8);
		P.TermN = (float)(T0 * 0.6);
		P.NightN = -0.4f;
		P.IceCapStart = 2.f;
		return P;
	}
	/** An Earth-like world that spins, a little warmer than an Earth. */
	FPlanetTerrainParams SpinningEarth(float WarmthN = 0.06f)
	{
		FPlanetTerrainParams P = EarthLike(6371.0);
		P.Climate = EClimateModel::Spin;
		P.WarmthN = WarmthN;
		return P;
	}

	/** Level land whose cosine to the climate's axis lies in [MuLo, MuHi], wettest first, for the forest. */
	TArray<FVector> LockedGreenSpots(const FPlanetTerrainParams& P, int32 Count, double MuLo, double MuHi)
	{
		struct FSpot { FVector Dir; double Score; };
		TArray<FSpot> Spots;
		const int32 N = 20000;
		for (int32 i = 0; i < N; ++i)
		{
			const FVector Dir = Fibonacci(i, N);
			const double Mu = FVector::DotProduct(Dir, P.ClimateAxis);
			if (Mu < MuLo || Mu > MuHi) { continue; }
			const FPlanetTerrainSample S = SlonkTerrain::Sample(P, Dir, 200.0);
			if (S.bWater || S.Slope > 0.2f || S.HeightCm > 2.0e5 || S.Rock > 0.3f) { continue; }
			Spots.Add({ Dir, (double)S.Wet - S.Ice });
		}
		Spots.Sort([](const FSpot& A, const FSpot& B) { return A.Score > B.Score; });
		TArray<FVector> Out;
		for (int32 i = 0; i < Spots.Num() && Out.Num() < Count; ++i) { Out.Add(Spots[i].Dir); }
		return Out;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkTerrainLockedProfileTest, "Slonk.Terrain.LockedProfile", SLONK_TEST_FLAGS)
bool FSlonkTerrainLockedProfileTest::RunTest(const FString& Parameters)
{
	// A locked world's sea-level temperature, pinned where it is defined: DayN under the star, TermN on the terminator,
	// a straight run between them on the day side; on the night side it falls to NightN over the first NightWidth of
	// the cosine and stays there to the far pole. Then the coolest locked temperate world the genome rolls (not the
	// hottest, which the Climate.Locked fixture takes), its climate laid on its terrain by SlonkGenome::ApplyClimate:
	// its ground still bakes toward the star, nothing on its day side freezes, and the scanner calls it baked. That
	// holds for a temperate world's 5 km snowline: the genome scales a locked world's heat by its archetype's own, so an
	// ocean world's coolest roll is only hot, a desert's day side runs past boiling and an ice world's is never hot,
	// which is reported here, not held.
	const FPlanetTerrainParams P = LockedEarth();
	const double D = P.DayN, T = P.TermN, N = P.NightN, W = P.NightWidth;
	struct FPin { double Mu, Want; const TCHAR* Where; };
	const FPin Pins[] = {
		{ 1.0, D, TEXT("under the star") }, { 0.5, T + 0.5 * (D - T), TEXT("half way up the day side") }, { 0.0, T, TEXT("on the terminator") },
		{ -0.5 * W, T - 0.5 * (T - N), TEXT("half way into the night's fall") }, { -W, N, TEXT("where the night's fall ends") }, { -1.0, N, TEXT("at the far pole") } };
	for (const FPin& Pin : Pins)
	{
		const FVector Dir(Pin.Mu, FMath::Sqrt(FMath::Max(0.0, 1.0 - Pin.Mu * Pin.Mu)), 0.0);
		TestNearlyEqual(FString::Printf(TEXT("sea-level temperature %s"), Pin.Where), SlonkTerrain::SeaTempN(P, Dir), Pin.Want, 1.0e-5);
	}

	// The coolest and the hottest under the star of many strange temperate worlds close in to their stars.
	FWorldGenome Coolest, Hottest;
	int32 Locks = 0;
	for (uint32 i = 1; i <= 2000; ++i)
	{
		const FWorldGenome G = SlonkGenome::Roll(EPlanetArchetype::Terrestrial, 1.f, 2246822519u * i + 7u, 1.f);
		if (!G.bTidallyLocked) { continue; }
		if (Locks == 0 || G.DayHeat < Coolest.DayHeat) { Coolest = G; }
		if (Locks == 0 || G.DayHeat > Hottest.DayHeat) { Hottest = G; }
		++Locks;
	}
	auto LockedAs = [](const FWorldGenome& G, EPlanetArchetype Kind, FPlanetTerrainParams Q)
	{
		// A locked world has no polar caps (APlanetBody::ResolveStyleFromArchetype).
		Q.IceCapStart = 2.f;
		SlonkGenome::ApplyClimate(G, Kind, FVector::XAxisVector, Q);
		return Q;
	};
	auto Says = [](const FPlanetTerrainParams& Q)
	{
		TArray<FString> Words;
		UScienceScannerComponent::ClimateSurfaceFacts(Q, Words);
		return Words.Contains(TEXT("a baked day side")) ? TEXT("baked") : Words.Contains(TEXT("a hot day side")) ? TEXT("hot") : TEXT("neither hot nor baked");
	};
	const FPlanetTerrainParams Cool = LockedAs(Coolest, EPlanetArchetype::Terrestrial, EarthLike(6371.0));
	TestTrue(TEXT("strange temperate worlds close in lock"), Locks > 1000);
	TestTrue(TEXT("the coolest roll's climate is laid about its star"), Cool.Climate == EClimateModel::Locked && Cool.ClimateAxis == FVector::XAxisVector);
	struct FKind { const TCHAR* Name; EPlanetArchetype Kind; FPlanetTerrainParams Q; };
	for (const FKind& K : { FKind{ TEXT("temperate"), EPlanetArchetype::Terrestrial, EarthLike(6371.0) }, FKind{ TEXT("ocean"), EPlanetArchetype::Ocean, OceanLike() },
		FKind{ TEXT("desert"), EPlanetArchetype::Desert, DesertLike(6371.0) }, FKind{ TEXT("ice"), EPlanetArchetype::Ice, IceLike() } })
	{
		const FPlanetTerrainParams Lo = LockedAs(Coolest, K.Kind, K.Q), Hi = LockedAs(Hottest, K.Kind, K.Q);
		AddInfo(FString::Printf(TEXT("A locked %s world (%.1f km snowline): day side %.3f to %.3f of the liquid range, the scanner says %s to %s"),
			K.Name, K.Q.SnowlineCm / 1.0e5, Lo.DayN, Hi.DayN, Says(Lo), Says(Hi)));
	}
	double WetHigh = 0.0, WetMid = 0.0; int32 NHigh = 0, NMid = 0, IcyDay = 0;
	for (int32 i = 0; i < 8192; ++i)
	{
		const FVector Dir = Fibonacci(i, 8192);
		const double Mu = FVector::DotProduct(Dir, Cool.ClimateAxis);
		if (Mu < 0.1) { continue; }
		const FPlanetTerrainSample S = SlonkTerrain::Sample(Cool, Dir, 2000.0);
		if (S.bWater || S.HeightCm > 5.0e4 || S.Canyon > 0.1f || S.River > 0.05f) { continue; }
		IcyDay += (Mu > 0.2 && S.Ice > 0.05f) ? 1 : 0;
		if (Mu > 0.8) { WetHigh += S.Wet; ++NHigh; }
		else if (Mu < 0.3) { WetMid += S.Wet; ++NMid; }
	}
	AddInfo(FString::Printf(TEXT("Coolest of %d locked temperate rolls (x%.3f): day side %.3f of the liquid range; lowland wet %.2f under the star (%d samples), %.2f near the terminator (%d); %d icy samples on the day side"),
		Locks, Coolest.DayHeat, Cool.DayN, NHigh ? WetHigh / NHigh : 0.0, NHigh, NMid ? WetMid / NMid : 0.0, NMid, IcyDay));
	TestTrue(TEXT("found lowland on both parts of the day side"), NHigh > 20 && NMid > 20);
	TestTrue(TEXT("the coolest locked temperate world's ground bakes toward the star"), NHigh > 0 && NMid > 0 && WetHigh / NHigh < 0.75 * (WetMid / NMid));
	TestEqual(TEXT("nothing on the coolest locked temperate world's day side freezes"), IcyDay, 0);
	TestEqual(TEXT("the scanner calls the coolest locked temperate world's day side baked"), FString(Says(Cool)), FString(TEXT("baked")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkTerrainSnowlineIsFreezingTest, "Slonk.Terrain.SnowlineIsFreezing", SLONK_TEST_FLAGS)
bool FSlonkTerrainSnowlineIsFreezingTest::RunTest(const FString& Parameters)
{
	// On a world with a climate of its own the snowline is the freezing isotherm of the temperature the plants read
	// (SlonkTerrain::TemperatureN), and the ground's field reads the same one: a spinning world's warmth warms it by
	// WarmthN everywhere, at every height, over its strangeness-0 twin; the same north and south; the field dries the
	// ground by the temperature TemperatureN gives at the ground's own height (none of the twin's wet taken below half
	// the liquid range, all of it past 0.85, some between), on a locked world and on a spinning one hot enough to dry;
	// and the snow lies above the snowline and not below.
	FRandomStream R(77);
	int32 Unwarmed = 0, Asym = 0, Tried = 0;
	for (const FPlanetTerrainParams& P : { SpinningEarth(0.06f), SpinningEarth(-0.1f) })
	{
		FPlanetTerrainParams Twin = P;
		Twin.Climate = EClimateModel::Classic;
		Twin.WarmthN = 0.f;
		for (int32 i = 0; i < 5000; ++i)
		{
			const FVector Dir = R.GetUnitVector();
			const double H = R.FRandRange(-2.0e5, 1.0e6);
			++Tried;
			if (FMath::Abs(SlonkTerrain::TemperatureN(P, Dir, H) - SlonkTerrain::TemperatureN(Twin, Dir, H) - P.WarmthN) > 1e-9) { ++Unwarmed; }
			if (SlonkTerrain::SnowlineCm(P, FVector(Dir.X, Dir.Y, -Dir.Z)) != SlonkTerrain::SnowlineCm(P, Dir)) { ++Asym; }
		}
	}
	TestEqual(TEXT("a spinning world's warmth warms it by WarmthN everywhere, at every height"), Unwarmed, 0);
	TestEqual(TEXT("a spinning world's climate is the same north and south"), Asym, 0);
	// The drying, with no canyons, so no river's banks are wetted after it.
	int32 Kept = 0, KeptOff = 0, Baked = 0, BakedOff = 0, Drying = 0, DryingOff = 0;
	for (FPlanetTerrainParams P : { LockedEarth(), SpinningEarth(0.3f) })
	{
		P.Canyons = 0.f;
		FPlanetTerrainParams Twin = P;
		Twin.Climate = EClimateModel::Classic;
		const int32 N = 8000;
		for (int32 i = 0; i < N; ++i)
		{
			const FVector Dir = Fibonacci(i, N);
			const FPlanetTerrainSample S = SlonkTerrain::SampleStructure(P, Dir, 2.0e4);
			if (S.bWater) { continue; }
			const FPlanetTerrainSample T = SlonkTerrain::SampleStructure(Twin, Dir, 2.0e4);
			const double TN = SlonkTerrain::TemperatureN(P, Dir, S.HeightCm);
			if (TN < 0.5 - 1e-9) { ++Kept; KeptOff += S.Wet == T.Wet ? 0 : 1; }
			else if (TN > 0.85 + 1e-9) { ++Baked; BakedOff += S.Wet == 0.f ? 0 : 1; }
			else if (TN > 0.55 && TN < 0.8 && T.Wet > 0.01f) { ++Drying; DryingOff += S.Wet > 0.f && S.Wet < T.Wet ? 0 : 1; }
		}
	}
	AddInfo(FString::Printf(TEXT("land by its temperature: %d under half the liquid range (%d not the twin's wet), %d past 0.85 (%d not dry), %d drying between (%d not)"),
		Kept, KeptOff, Baked, BakedOff, Drying, DryingOff));
	TestTrue(TEXT("there is land at every temperature"), Kept > 100 && Baked > 20 && Drying > 20);
	TestEqual(TEXT("ground under half the liquid range keeps its wet"), KeptOff, 0);
	TestEqual(TEXT("ground past 0.85 of it is baked dry"), BakedOff, 0);
	TestEqual(TEXT("ground between dries partly"), DryingOff, 0);
	// The snow on the ground follows it, away from the spinning world's polar caps (out past the two bands either way that
	// where it lies on the land as drawn moves it).
	int32 Above = 0, AboveBare = 0, Below = 0, BelowSnowy = 0;
	for (const FPlanetTerrainParams& P : { SpinningEarth(0.06f), LockedEarth() })
	{
		const int32 N = 8000;
		for (int32 i = 0; i < N; ++i)
		{
			const FVector Dir = Fibonacci(i, N);
			if (P.Climate == EClimateModel::Spin && FMath::Abs(Dir.Z) > P.IceCapStart - 0.1f) { continue; }
			const FPlanetTerrainSample S = SlonkTerrain::SampleStructure(P, Dir, 2.0e4);
			if (S.bWater) { continue; }
			const double Line = SlonkTerrain::SnowlineCm(P, Dir);
			const double Band = SlonkTerrain::SnowBandCm(Line);
			if (S.HeightCm > Line + 4.5 * Band) { ++Above; AboveBare += S.Ice < 0.95f ? 1 : 0; }
			else if (S.HeightCm < Line - 3.2 * Band) { ++Below; BelowSnowy += S.Ice > 0.01f ? 1 : 0; }
		}
	}
	AddInfo(FString::Printf(TEXT("%d direction checks; %d land samples well above the freezing isotherm (%d bare), %d below it (%d snowy)"), Tried, Above, AboveBare, Below, BelowSnowy));
	TestTrue(TEXT("some ground stands above it"), Above >= 5);
	TestEqual(TEXT("ground well above it is snow"), AboveBare, 0);
	TestEqual(TEXT("ground below it is not"), BelowSnowy, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkTerrainClimateLockedTest, "Slonk.Terrain.Climate.Locked", SLONK_TEST_FLAGS)
bool FSlonkTerrainClimateLockedTest::RunTest(const FString& Parameters)
{
	// A world the tides hold, along +X with an Earth's numbers: the lowlands under the star baked dry, away from the
	// rivers that keep their banks green, and bare of snow; everything colder than freezing at the sea's surface ice,
	// the sea too; a temperate ring along the terminator with open lowlands, its forest in colour and in trees, conifers
	// on its cold side and broadleaves on its warm one; and no tree where the air is frozen or past three quarters of the
	// liquid range.
	const FPlanetTerrainParams P = LockedEarth();
	FPlanetTerrainParams Twin = P;
	Twin.Climate = EClimateModel::Classic;
	Twin.IceCapStart = EarthLike(6371.0).IceCapStart;
	const int32 N = 20000;
	int32 HotLow = 0, HotWetBad = 0, HotLand = 0, HotIce = 0, Frozen = 0, FrozenOpen = 0, RingLow = 0, RingIcy = 0;
	double WorstRatio = 0.0, LeastFrozenIce = 1.0;
	for (int32 i = 0; i < N; ++i)
	{
		const FVector Dir = Fibonacci(i, N);
		const double Mu = FVector::DotProduct(Dir, P.ClimateAxis);
		const FPlanetTerrainSample S = SlonkTerrain::SampleStructure(P, Dir, 2.0e4);
		if (Mu > 0.8 && !S.bWater)
		{
			++HotLand;
			HotIce += S.Ice > 0.f ? 1 : 0;
			const FPlanetTerrainSample T = SlonkTerrain::SampleStructure(Twin, Dir, 2.0e4);
			// Lowland, off the canyon floors where a river's banks are wetted after the heat is laid on.
			if (S.HeightCm < 5.0e4 && S.Canyon < 0.02f && T.Wet > 0.1f)
			{
				++HotLow;
				const double Ratio = S.Wet / T.Wet;
				WorstRatio = FMath::Max(WorstRatio, Ratio);
				HotWetBad += Ratio < 0.3 ? 0 : 1;
			}
		}
		if (SlonkTerrain::SeaTempN(P, Dir) < -0.02)
		{
			++Frozen;
			LeastFrozenIce = FMath::Min(LeastFrozenIce, (double)S.Ice);
			FrozenOpen += S.Ice > 0.95f ? 0 : 1;
		}
		if (FMath::Abs(Mu) < 0.1 && (S.bWater || S.HeightCm < 3.0e4))
		{
			++RingLow;
			RingIcy += S.Ice < 0.2f ? 0 : 1;
		}
	}
	AddInfo(FString::Printf(TEXT("under the star: %d land samples (%d icy), %d lowland, wet at most %.2f of the spinning twin's (%d at 0.3 or more)"), HotLand, HotIce, HotLow, WorstRatio, HotWetBad));
	AddInfo(FString::Printf(TEXT("%d samples below freezing at the sea's surface, %d not ice (the least %.2f); %d ring lowland and sea samples, %d icy"), Frozen, FrozenOpen, LeastFrozenIce, RingLow, RingIcy));
	TestTrue(TEXT("there is land under the star to look at"), HotLow > 20);
	TestEqual(TEXT("the lowlands under the star are baked dry"), HotWetBad, 0);
	TestEqual(TEXT("and bare of snow"), HotIce, 0);
	TestTrue(TEXT("there is a far side below freezing"), Frozen > 1000);
	TestEqual(TEXT("everything below freezing at the sea's surface is ice, land and sea"), FrozenOpen, 0);
	TestTrue(TEXT("the ring has lowlands and seas"), RingLow > 100);
	TestEqual(TEXT("the ring's lowlands and seas are open"), RingIcy, 0);
	// (And held to its star with dry air: its land below freezing frosted rather than snowed over, as little falls there,
	// but its sea's ice the cold's alone, whole however dry the air.)
	{
		FPlanetTerrainParams DryP = P; DryP.Moisture = 0.05f;
		int32 DrySea = 0, DrySeaOpen = 0;
		for (int32 i = 0; i < N; ++i)
		{
			const FVector Dir = Fibonacci(i, N);
			if (SlonkTerrain::SeaTempN(DryP, Dir) >= -0.02) { continue; }
			const FPlanetTerrainSample S = SlonkTerrain::SampleStructure(DryP, Dir, 2.0e4);
			if (!S.bWater) { continue; }
			++DrySea;
			DrySeaOpen += S.Ice > 0.95f ? 0 : 1;
		}
		AddInfo(FString::Printf(TEXT("with dry air: %d sea samples below freezing, %d not ice"), DrySea, DrySeaOpen));
		TestTrue(TEXT("with dry air, its frozen sea is still ice"), DrySea > 100 && DrySeaOpen == 0);
		// (Spinning, its water's ice is painted nowhere on the water, only where it runs out over the land of the triangles
		// about it: so it is the land's, its frost, or each cold dry shore has a white rim and each river through frosted
		// land a string of white beads. Cold, so its high latitudes freeze; no polar caps (IceCapStart 2): all its ice is snow.)
		FPlanetTerrainParams SpinP = DryP; SpinP.Climate = EClimateModel::Spin; SpinP.WarmthN = -0.3f;
		int32 SpinCold = 0, SpinWhite = 0;
		for (int32 i = 0; i < N; ++i)
		{
			const FVector Dir = Fibonacci(i, N);
			if (SlonkTerrain::SeaTempN(SpinP, Dir) >= -0.02) { continue; }
			const FPlanetTerrainSample S = SlonkTerrain::SampleStructure(SpinP, Dir, 2.0e4);
			if (!S.bWater) { continue; }
			++SpinCold;
			SpinWhite += S.Ice > 0.5f ? 1 : 0;
		}
		AddInfo(FString::Printf(TEXT("spinning with dry air: %d water samples below freezing, %d white"), SpinCold, SpinWhite));
		TestTrue(TEXT("spinning with dry air, its cold water frosted as its shores are, not white"), SpinCold > 100 && SpinWhite == 0);
	}

	// The forest: on the ring, and across the day side up to where the heat stops it.
	const int32 D = DepthFor(P, 31000.0);
	int32 RingChunks = 0, CoverOn = 0, Broadleaves = 0, Conifers = 0, Trees = 0, OutOfRange = 0;
	double ColdestTree = 1.0, HottestTree = 0.0;
	auto Grow = [&](const FVector& Dir, bool bRing)
	{
		int32 Face; int64 X, Y;
		if (!UPlanetTerrainComponent::ChunkAt(Dir, D, Face, X, Y)) { return; }
		FRocks Rk;
		TArray<float> Cover;
		UPlanetTerrainComponent::BuildChunkScatterForTest(P, Living(), Face, D, X, Y, 64, Rk.Xf, Rk.Drawn, &Rk.Origin, &Cover);
		if (bRing)
		{
			++RingChunks;
			float Most = 0.f;
			for (const float C : Cover) { Most = FMath::Max(Most, C); }
			CoverOn += Most > 0.f ? 1 : 0;
			Broadleaves += Rk.Xf[TreeMeshes[0]].Num();
			Conifers += Rk.Xf[TreeMeshes[1]].Num();
		}
		for (const int32 M : TreeMeshes)
		{
			for (int32 i = 0; i < Rk.Xf[M].Num(); ++i)
			{
				const double TN = SlonkTerrain::TemperatureN(P, Rk.Xf[M][i].GetLocation().GetSafeNormal(), Rk.Drawn[M][i]);
				++Trees;
				ColdestTree = FMath::Min(ColdestTree, TN);
				HottestTree = FMath::Max(HottestTree, TN);
				// A few metres of grace either side: the tree's spot is read off the chunk's grid, its height here off its triangles.
				OutOfRange += TN >= -0.005 && TN < 0.755 ? 0 : 1;
			}
		}
	};
	// The ring's cold side and warm side, and the day side toward the heat's limit.
	for (const FVector& Dir : LockedGreenSpots(P, 3, -0.1, -0.02)) { Grow(Dir, true); }
	for (const FVector& Dir : LockedGreenSpots(P, 3, 0.02, 0.1)) { Grow(Dir, true); }
	for (const FVector& Dir : LockedGreenSpots(P, 4, 0.3, 0.75)) { Grow(Dir, false); }
	for (const FVector& Dir : LockedGreenSpots(P, 2, 0.75, 1.0)) { Grow(Dir, false); }
	for (const FVector& Dir : LockedGreenSpots(P, 2, -0.3, -0.12)) { Grow(Dir, false); }
	AddInfo(FString::Printf(TEXT("%d ring chunks, %d with forest cover: %d broadleaves, %d conifers; %d trees in all, from %.3f to %.3f of the liquid range (%d out of 0..0.75)"),
		RingChunks, CoverOn, Broadleaves, Conifers, Trees, ColdestTree, HottestTree, OutOfRange));
	TestTrue(TEXT("found the ring's lowlands"), RingChunks >= 4);
	TestTrue(TEXT("the ring's forest is in the ground's colour"), CoverOn > 0);
	TestTrue(TEXT("the ring grows broadleaves"), Broadleaves > 0);
	TestTrue(TEXT("and conifers"), Conifers > 0);
	TestEqual(TEXT("no tree stands where the air is frozen or past three quarters of the liquid range"), OutOfRange, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkTerrainClimateLandmarksTest, "Slonk.Terrain.Climate.Landmarks", SLONK_TEST_FLAGS)
bool FSlonkTerrainClimateLandmarksTest::RunTest(const FString& Parameters)
{
	// `ship terrain goto substellar|ring|nightcap` finds a locked world's own landmarks whatever the sun's direction
	// (they are where the star stands, not where it lights): dry ground near the point under the star, the ring's land
	// on the sunlit edge of the terminator, the middle of the far side; and a world that spins has none of them.
	const FPlanetTerrainParams P = LockedEarth(FVector(0.3, -0.9, 0.3));
	UPlanetTerrainComponent* T = NewObject<UPlanetTerrainComponent>();
	T->Configure(P, nullptr);
	const FVector Sun = P.ClimateAxis;
	FVector Dir; double H = 0.0;
	if (TestTrue(TEXT("the substellar point is found"), T->FindFeature(TEXT("substellar"), FVector::ZeroVector, Dir, H, Sun)))
	{
		const FPlanetTerrainSample S = SlonkTerrain::Sample(P, Dir, 1.0e4);
		AddInfo(FString::Printf(TEXT("substellar: the star %.1f deg from the zenith, ground %.0f m, wet %.2f"), FMath::RadiansToDegrees(FMath::Acos(FVector::DotProduct(Dir, Sun))), H / 100.0, S.Wet));
		TestTrue(TEXT("the substellar ground is near the point under the star"), FVector::DotProduct(Dir, Sun) > 0.9);
		TestFalse(TEXT("and is land"), S.bWater);
	}
	if (TestTrue(TEXT("the ring is found, with the sun given"), T->FindFeature(TEXT("ring"), FVector::ZeroVector, Dir, H, Sun)))
	{
		const double Mu = FVector::DotProduct(Dir, Sun);
		AddInfo(FString::Printf(TEXT("ring: the star %.2f deg up, ground %.0f m, sea-level temperature %.3f of the liquid range"), FMath::RadiansToDegrees(FMath::Asin(Mu)), H / 100.0, SlonkTerrain::SeaTempN(P, Dir)));
		TestTrue(TEXT("the ring lies on the terminator's sunlit edge"), Mu > 0.0 && Mu < 0.08);
		TestTrue(TEXT("on unfrozen ground"), SlonkTerrain::SeaTempN(P, Dir) > 0.0);
	}
	if (TestTrue(TEXT("the night cap is found, the search turned to the night"), T->FindFeature(TEXT("nightcap"), -Sun, Dir, H, -Sun)))
	{
		AddInfo(FString::Printf(TEXT("nightcap: the star %.1f deg below the horizon, ice %.2f"), FMath::RadiansToDegrees(-FMath::Asin(FVector::DotProduct(Dir, Sun))), SlonkTerrain::Sample(P, Dir, 1.0e4).Ice));
		TestTrue(TEXT("the night cap is the far side's middle"), FVector::DotProduct(Dir, Sun) < -0.95);
	}
	T->Configure(SpinningEarth(), nullptr);
	TestFalse(TEXT("a spinning world has no substellar point to find"), T->FindFeature(TEXT("substellar"), FVector::ZeroVector, Dir, H, Sun));
	T->Configure(EarthLike(6371.0), nullptr);
	TestFalse(TEXT("nor a home world a ring"), T->FindFeature(TEXT("ring"), FVector::ZeroVector, Dir, H, Sun));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkTerrainClimateMaterialTest, "Slonk.Terrain.Climate.Material", SLONK_TEST_FLAGS)
bool FSlonkTerrainClimateMaterialTest::RunTest(const FString& Parameters)
{
	// Check the authored parameter interface on every specialization. SeaIce
	// distinguishes ice-free water, drifting pack and a locked solid cap.
	UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, SlonkSurface::Full);
	if (!TestNotNull(TEXT("the terrain material loads"), Mat)) { return true; }
	FPlanetTerrainParams IceFree = EarthLike(6371.0);
	IceFree.IceCapStart = 1.2f;
	struct FWorld { const TCHAR* Name; FPlanetTerrainParams P; float SeaIce; };
	for (const FWorld& W : { FWorld{ TEXT("ice-free"), IceFree, 0.f }, FWorld{ TEXT("home"), EarthLike(6371.0), 0.5f },
		FWorld{ TEXT("spinning"), SpinningEarth(-0.1f), 0.5f }, FWorld{ TEXT("locked"), LockedEarth(), 1.f } })
	{
		UPlanetTerrainComponent* T = NewObject<UPlanetTerrainComponent>();
		T->Configure(W.P, Mat);
		T->SetVectorParameter(TEXT("OceanColor"), FLinearColor::Blue);
		T->SetScalarParameter(TEXT("SkyBehind"), 0.23f);
		for (const TCHAR* Field : { TEXT("MID"), TEXT("DryMID"), TEXT("WaterMID"), TEXT("FarMID") })
		{
			const FString Label = FString::Printf(TEXT("%s %s"), W.Name, Field);
			const FObjectProperty* Prop = FindFProperty<FObjectProperty>(UPlanetTerrainComponent::StaticClass(), Field);
			if (!TestNotNull(Label + TEXT(" property"), Prop)) { continue; }
			const UMaterialInstanceDynamic* Instance = Cast<UMaterialInstanceDynamic>(Prop->GetObjectPropertyValue_InContainer(T));
			if (!TestNotNull(Label + TEXT(" instance"), Instance)) { continue; }
			TArray<FMaterialParameterInfo> Scalars, Vectors;
			TArray<FGuid> Ids;
			Instance->Parent->GetAllScalarParameterInfo(Scalars, Ids);
			Instance->Parent->GetAllVectorParameterInfo(Vectors, Ids);
			float SeaIce = -1.f, Sky = -1.f;
			FLinearColor Ocean = FLinearColor::Black;
			for (const FScalarParameterValue& Value : Instance->ScalarParameterValues)
			{
				TestTrue(Label + TEXT(" scalar ") + Value.ParameterInfo.Name.ToString(), Scalars.Contains(Value.ParameterInfo));
				if (Value.ParameterInfo.Name == TEXT("SeaIce")) { SeaIce = Value.ParameterValue; }
				if (Value.ParameterInfo.Name == TEXT("SkyBehind")) { Sky = Value.ParameterValue; }
			}
			for (const FVectorParameterValue& Value : Instance->VectorParameterValues)
			{
				TestTrue(Label + TEXT(" vector ") + Value.ParameterInfo.Name.ToString(), Vectors.Contains(Value.ParameterInfo));
				if (Value.ParameterInfo.Name == TEXT("OceanColor")) { Ocean = Value.ParameterValue; }
			}
			TestEqual(Label + TEXT(" sea ice"), SeaIce, W.SeaIce);
			TestEqual(Label + TEXT(" sky update"), Sky, 0.23f);
			TestTrue(Label + TEXT(" ocean update"), Ocean.Equals(FLinearColor::Blue));
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkTerrainClimateAxisTest, "Slonk.Terrain.Climate.Axis", SLONK_TEST_FLAGS)
bool FSlonkTerrainClimateAxisTest::RunTest(const FString& Parameters)
{
	// A locked world's climate is laid about its axis alone: turning the axis and the direction together leaves the
	// snowline and the coldness the searches steer by where they were (to a billionth of their size).
	FRandomStream R(4242);
	int32 Off = 0;
	double Worst = 0.0;
	for (int32 i = 0; i < 10000; ++i)
	{
		const FQuat Q = FQuat(R.GetUnitVector(), R.FRandRange(0.0, UE_DOUBLE_TWO_PI));
		const FVector Axis = R.GetUnitVector();
		const FPlanetTerrainParams A = LockedEarth(Axis), B = LockedEarth(Q.RotateVector(Axis));
		const FVector Dir = R.GetUnitVector() * R.FRandRange(0.5, 2.0);
		const double La = SlonkTerrain::SnowlineCm(A, Dir), Lb = SlonkTerrain::SnowlineCm(B, Q.RotateVector(Dir));
		const double Err = FMath::Abs(La - Lb) / FMath::Max(FMath::Abs(La), 1.0);
		Worst = FMath::Max(Worst, Err);
		Off += Err <= 1e-9 && FMath::Abs(SlonkTerrain::ClimateColdness(A, Dir) - SlonkTerrain::ClimateColdness(B, Q.RotateVector(Dir))) <= 1e-9 ? 0 : 1;
	}
	AddInfo(FString::Printf(TEXT("worst snowline change with the axis turned: %.2e of its size"), Worst));
	TestEqual(TEXT("turning the axis and the direction together changes nothing"), Off, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkTerrainClimateDeterministicTest, "Slonk.Terrain.Climate.Deterministic", SLONK_TEST_FLAGS)
bool FSlonkTerrainClimateDeterministicTest::RunTest(const FString& Parameters)
{
	// A world with a climate of its own samples and builds the same on any thread as on one, bit for bit: the samples of
	// a locked and a spinning world in a parallel loop against a serial one, and their chunks built side by side.
	int32 SampleOff = 0, ChunkOff = 0, Chunks = 0;
	for (const FPlanetTerrainParams& P : { LockedEarth(), SpinningEarth(-0.08f) })
	{
		const int32 N = 4096;
		TArray<FPlanetTerrainSample> Par;
		Par.SetNum(N);
		ParallelFor(N, [&](int32 i) { Par[i] = SlonkTerrain::Sample(P, Fibonacci(i, N), 0.0); });
		for (int32 i = 0; i < N; ++i) { SampleOff += CrcSample(SlonkTerrain::Sample(P, Fibonacci(i, N), 0.0), 0) == CrcSample(Par[i], 0) ? 0 : 1; }
		struct FChunk { int32 Face, Depth; int64 X, Y; };
		TArray<FChunk> List;
		const TArray<FVector> Spots = P.Climate == EClimateModel::Locked ? LockedGreenSpots(P, 4, -0.1, 0.6) : GreenSpots(P, 4);
		for (int32 i = 0; i < Spots.Num(); ++i)
		{
			FChunk C; C.Depth = DepthFor(P, i % 2 ? 8000.0 : 31000.0);
			if (UPlanetTerrainComponent::ChunkAt(Spots[i], C.Depth, C.Face, C.X, C.Y)) { List.Add(C); }
		}
		TArray<uint32> Crcs;
		Crcs.SetNumZeroed(List.Num());
		ParallelFor(List.Num(), [&](int32 i) { Crcs[i] = UPlanetTerrainComponent::ChunkBuildCrcForTest(P, Living(), List[i].Face, List[i].Depth, List[i].X, List[i].Y); });
		for (int32 i = 0; i < List.Num(); ++i)
		{
			++Chunks;
			ChunkOff += UPlanetTerrainComponent::ChunkBuildCrcForTest(P, Living(), List[i].Face, List[i].Depth, List[i].X, List[i].Y) == Crcs[i] ? 0 : 1;
		}
	}
	AddInfo(FString::Printf(TEXT("8192 samples and %d chunks: %d samples and %d chunks differ between threads"), Chunks, SampleOff, ChunkOff));
	TestTrue(TEXT("chunks were built"), Chunks >= 6);
	TestEqual(TEXT("the samples are the same on any thread"), SampleOff, 0);
	TestEqual(TEXT("and the chunks"), ChunkOff, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkTerrainClimatePerfTest, "Slonk.Terrain.Climate.Perf", SLONK_TEST_FLAGS)
bool FSlonkTerrainClimatePerfTest::RunTest(const FString& Parameters)
{
	// What a locked world's climate costs a sample over the home worlds' (the plan is under 2%): 100,000 samples at the
	// structure's finest level, where the biome is the largest share of the work, timed in turn on one thread, the best
	// of two. Reported, not held to: a timing on a shared machine is no pass or fail.
	const FPlanetTerrainParams Locked = LockedEarth();
	FPlanetTerrainParams Classic = Locked;
	Classic.Climate = EClimateModel::Classic;
	const int32 N = 100000;
	double Sink = 0.0;
	auto Time = [&](const FPlanetTerrainParams& P)
	{
		const double T0 = FPlatformTime::Seconds();
		for (int32 i = 0; i < N; ++i) { Sink += SlonkTerrain::Sample(P, Fibonacci(i, N), 2.0e4).Ice; }
		return FPlatformTime::Seconds() - T0;
	};
	double BestClassic = 1e30, BestLocked = 1e30;
	for (int32 k = 0; k < 2; ++k) { BestClassic = FMath::Min(BestClassic, Time(Classic)); BestLocked = FMath::Min(BestLocked, Time(Locked)); }
	AddInfo(FString::Printf(TEXT("100,000 samples: Classic %.3f s, Locked %.3f s (%+.1f%%; checksum %.0f)"), BestClassic, BestLocked, (BestLocked / BestClassic - 1.0) * 100.0, Sink));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkTerrainMountainsReliefTest, "Slonk.Terrain.MountainsRelief", SLONK_TEST_FLAGS)
bool FSlonkTerrainMountainsReliefTest::RunTest(const FString& Parameters)
{
	// Smaller worlds hold up more relief for their size: an Earth keeps its 10 km, a world a tenth its size gets
	// 3 km rather than 1, a Mars-size one at Mars's 0.6% 28 km. And a range's core climbs toward the relief: the
	// world's tallest ground is in its mountains at about seven tenths of the relief (before Mountains became
	// coverage alone, under half), on a small world and an Earth-size one. The highest of a coarse pass is climbed
	// to its summit, the coarse points being further apart than the ridges.
	TestTrue(TEXT("an Earth-size world keeps 10 km"), FMath::IsNearlyEqual(SlonkTerrain::ReliefForRadius(0.0016, 6.371e8) / 1e5, 10.19, 0.05));
	TestTrue(TEXT("a world a tenth the size gets about 3 km"), FMath::IsNearlyEqual(SlonkTerrain::ReliefForRadius(0.0016, 6.371e7) / 1e5, 3.22, 0.05));
	TestTrue(TEXT("a Mars-size world at 0.6% gets about 28 km"), FMath::IsNearlyEqual(SlonkTerrain::ReliefForRadius(0.006, 3.39e8) / 1e5, 27.9, 0.3));
	for (const double Km : { 600.0, 6371.0 })
	{
		const FPlanetTerrainParams P = EarthLike(Km);
		FVector Top(0.0, 0.0, 1.0);
		double Best = -1e30;
		const int32 N = 20000;
		for (int32 i = 0; i < N; ++i)
		{
			const FVector Dir = Fibonacci(i, N);
			const double Hc = SlonkTerrain::SampleStructure(P, Dir, 2.0e5).HeightCm;
			if (Hc > Best) { Best = Hc; Top = Dir; }
		}
		Best = SlonkTerrain::SampleStructure(P, Top, 2.0e4).HeightCm;
		const FVector E = FVector::CrossProduct(FMath::Abs(Top.Z) < 0.9 ? FVector::ZAxisVector : FVector::XAxisVector, Top).GetSafeNormal();
		const FVector Nn = FVector::CrossProduct(Top, E);
		for (double StepCm = 2.0e6; StepCm >= 2.0e4; )
		{
			bool bMoved = false;
			for (int32 k = 0; k < 8; ++k)
			{
				const double A = k * UE_DOUBLE_PI / 4.0;
				const FVector D = (Top * P.RadiusCm + (E * FMath::Cos(A) + Nn * FMath::Sin(A)) * StepCm).GetSafeNormal();
				const double Hd = SlonkTerrain::SampleStructure(P, D, 2.0e4).HeightCm;
				if (Hd > Best) { Best = Hd; Top = D; bMoved = true; }
			}
			if (!bMoved) { StepCm *= 0.5; }
		}
		const float TopRock = SlonkTerrain::SampleStructure(P, Top, 2.0e4).Rock;
		AddInfo(FString::Printf(TEXT("R %.0f km: relief %.2f km, tallest ground %.2f km (%.0f%%), rock there %.2f"), Km, P.ReliefCm / 1e5, Best / 1e5, Best / P.ReliefCm * 100.0, TopRock));
		TestTrue(FString::Printf(TEXT("the tallest ground of the %.0f km world reaches 55%% of its relief"), Km), Best >= P.ReliefCm * 0.55);
		TestTrue(FString::Printf(TEXT("and is in its mountains (bare rock), on the %.0f km world"), Km), TopRock > 0.5f);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkTerrainMountainGulliesTest, "Slonk.Terrain.MountainGullies", SLONK_TEST_FLAGS)
bool FSlonkTerrainMountainGulliesTest::RunTest(const FString& Parameters)
{
	// The ranges worn into gullies (FMountainTune), on an Earth's ranges at 40 places where a range is two thirds of
	// itself or more: the slope they are steered by is the range's (against its height's own change as far to either side
	// as they read it, a quarter of the ridges' floor: at most 5 degrees apart at the median, 15 at the 90th centile, where
	// it climbs 1 in 20 or more); they are there (at
	// half the places and more, 20 m and more off the land without them); the ranges' ground stands as a high range's
	// (its median slope over 60 m between 15 and 35 degrees, under 2% of it over 60); and along eight lines across each
	// place at 10 m, the land turns between steps (its second difference) by 6 m and less at the 99.9th centile and 25 m at
	// the most: they had stood up in knife-edges and cliffs hundreds of metres high where their way down turned at once.
	const FPlanetTerrainParams P = EarthLike(6371.0);
	const FMountainTune Was = SlonkTerrain::GMountainTune;
	TArray<FVector> Places;
	for (int32 i = 0; i < 40000 && Places.Num() < 40; ++i)
	{
		const FVector D = Fibonacci(i * 7919 % 40000, 40000);
		const FPlanetTerrainSample S = SlonkTerrain::SampleStructure(P, D, 2.0e4);
		if (!S.bWater && S.Mountain > 0.45f && S.HeightCm > 5.0e4) { Places.Add(D); }
	}
	TArray<double> Ang, Deg, Turn, TurnOff;
	int32 Moved = 0;
	for (const FVector& C : Places)
	{
		const FVector E1 = FVector::CrossProduct(FMath::Abs(C.Z) < 0.9 ? FVector::ZAxisVector : FVector::XAxisVector, C).GetSafeNormal(), E2 = FVector::CrossProduct(C, E1);
		auto At = [&](double X, double Y) { return (C + (E1 * X + E2 * Y) / P.RadiusCm).GetSafeNormal(); };
		// (The way it is steered against the range's own change.)
		{
			const FPlanetTerrainSample S = SlonkTerrain::SampleStructure(P, C, 2.0e4);
			auto Hm = [&](const FVector& D) { return (double)SlonkTerrain::SampleStructure(P, D, 2.0e4).Mountain * 0.65 * P.ReliefCm; };
			const double Hs = 0.25 * Was.Floor * P.RadiusCm / FMath::Max((double)P.ContinentScale, 0.1) / 40.0;
			const FVector Fd = E1 * ((Hm(At(Hs, 0.0)) - Hm(At(-Hs, 0.0))) / (2.0 * Hs)) + E2 * ((Hm(At(0.0, Hs)) - Hm(At(0.0, -Hs))) / (2.0 * Hs));
			const FVector A = (FVector)S.MountainSlope;
			if (Fd.Size() > 0.05 && !A.IsNearlyZero()) { Ang.Add(FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(A.GetSafeNormal(), Fd.GetSafeNormal()), -1.0, 1.0)))); }
		}
		// (Its slopes, over a square 6 km across every 60 m.)
		for (int32 j = 1; j < 100; j += 2)
		{
			for (int32 i = 1; i < 100; i += 2)
			{
				const double X = (i - 50) * 6000.0, Y = (j - 50) * 6000.0;
				const double H = SlonkTerrain::SampleStructure(P, At(X, Y), 1.2e4).HeightCm;
				const double Hx = SlonkTerrain::SampleStructure(P, At(X + 6000.0, Y), 1.2e4).HeightCm, Hy = SlonkTerrain::SampleStructure(P, At(X, Y + 6000.0), 1.2e4).HeightCm;
				if (H > 0.0) { Deg.Add(FMath::RadiansToDegrees(FMath::Atan(FMath::Sqrt(FMath::Square(Hx - H) + FMath::Square(Hy - H)) / 6000.0))); }
			}
		}
		// (Along eight lines 3 km long at 10 m, 750 m apart, with the gullies and without.)
		for (int32 Pass = 0; Pass < 2; ++Pass)
		{
			SlonkTerrain::GMountainTune.bFilter = Pass == 0 ? Was.bFilter : false;
			TArray<double>& Into = Pass == 0 ? Turn : TurnOff;
			for (int32 Li = 0; Li < 8; ++Li)
			{
				double Hp = 0.0, Hpp = 0.0;
				int32 Run = 0;
				for (int32 q = 0; q < 300; ++q)
				{
					const FPlanetTerrainSample S = SlonkTerrain::SampleStructure(P, At((q - 150) * 1000.0, (Li - 3.5) * 7.5e4), 2000.0);
					if (S.bWater || S.HeightCm <= 1.0e4) { Run = 0; continue; }
					if (++Run >= 3) { Into.Add(FMath::Abs(S.HeightCm - 2.0 * Hp + Hpp) / 100.0); }
					Hpp = Hp; Hp = S.HeightCm;
				}
			}
		}
		SlonkTerrain::GMountainTune = Was;
		FMountainTune Off = Was; Off.bFilter = false;
		SlonkTerrain::GMountainTune = Off;
		const double Without = SlonkTerrain::SampleStructure(P, C, 2.0e4).HeightCm;
		SlonkTerrain::GMountainTune = Was;
		Moved += FMath::Abs(SlonkTerrain::SampleStructure(P, C, 2.0e4).HeightCm - Without) > 2000.0 ? 1 : 0;
	}
	SlonkTerrain::GMountainTune = Was;
	// (What they cost a sample on the ranges, at 20 m: 20,000 samples about the places on one thread, the best of two, with
	// them and without. Reported, not held to.)
	double Sink = 0.0, BestOn = 1.0e30, BestOff = 1.0e30;
	for (int32 k = 0; k < 4; ++k)
	{
		SlonkTerrain::GMountainTune.bFilter = k % 2 == 0 ? Was.bFilter : false;
		const double T0 = FPlatformTime::Seconds();
		for (int32 i = 0; i < 20000; ++i)
		{
			const FVector& C = Places[i % Places.Num()];
			const FVector E1 = FVector::CrossProduct(FMath::Abs(C.Z) < 0.9 ? FVector::ZAxisVector : FVector::XAxisVector, C).GetSafeNormal();
			Sink += SlonkTerrain::Sample(P, (C + E1 * ((i / Places.Num()) * 1000.0 / P.RadiusCm)).GetSafeNormal(), 2000.0).HeightCm;
		}
		(k % 2 == 0 ? BestOn : BestOff) = FMath::Min(k % 2 == 0 ? BestOn : BestOff, FPlatformTime::Seconds() - T0);
	}
	SlonkTerrain::GMountainTune = Was;
	AddInfo(FString::Printf(TEXT("20,000 samples on the ranges: %.3f s with the gullies, %.3f s without (%+.0f%%; checksum %.0f)"), BestOn, BestOff, (BestOn / FMath::Max(BestOff, 1.0e-9) - 1.0) * 100.0, Sink));
	Ang.Sort(); Deg.Sort(); Turn.Sort(); TurnOff.Sort();
	auto Ct = [](const TArray<double>& V, double Q) { return V.Num() ? V[FMath::Clamp((int32)(Q * V.Num()), 0, V.Num() - 1)] : 0.0; };
	int32 Over60 = 0;
	for (const double Dg : Deg) { Over60 += Dg > 60.0 ? 1 : 0; }
	const double Share60 = Deg.Num() ? (double)Over60 / Deg.Num() : 1.0;
	AddInfo(FString::Printf(TEXT("%d places: steered %.1f / %.1f degrees off the range's own way down (median / 90th, of %d); %d moved 20 m and more; slopes %.1f degrees at the median, %.2f%% over 60; the land's turn between 10 m steps %.2f / %.2f m with the gullies, %.2f / %.2f without (99.9th / most)"),
		Places.Num(), Ct(Ang, 0.5), Ct(Ang, 0.9), Ang.Num(), Moved, Ct(Deg, 0.5), Share60 * 100.0, Ct(Turn, 0.999), Turn.Num() ? Turn.Last() : 0.0, Ct(TurnOff, 0.999), TurnOff.Num() ? TurnOff.Last() : 0.0));
	TestTrue(TEXT("forty places on the ranges"), Places.Num() == 40);
	TestTrue(TEXT("the gullies steered down the range"), Ang.Num() >= 20 && Ct(Ang, 0.5) < 5.0 && Ct(Ang, 0.9) < 15.0);
	TestTrue(TEXT("the gullies there"), Moved >= Places.Num() / 2);
	TestTrue(TEXT("a high range's slopes"), Ct(Deg, 0.5) > 15.0 && Ct(Deg, 0.5) < 35.0 && Share60 < 0.02);
	// (Held to metres, not to the ranges without their gullies: those are their first ridges alone, smooth, where they were
	// every ridge down to metres. 4.07 and 18.32 m, the same land either way.)
	TestTrue(TEXT("no knife-edge or cliff on them"), Turn.Num() > 1000 && Ct(Turn, 0.999) <= 6.0 && Turn.Last() <= 25.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkTerrainSnowLiesTest, "Slonk.Terrain.SnowLies", SLONK_TEST_FLAGS)
bool FSlonkTerrainSnowLiesTest::RunTest(const FString& Parameters)
{
	// Where the snow lies on the ranges about their snowline: deeper in the gullies than on the ribs between them (where the
	// gullies take the land down 20 m and more against where they raise it as much, where by height alone they would have less), longer
	// on the faces turned from the sun than on those turned to it where the range leans 1 in 5 and more (a tenth more), as
	// much snow on the whole as by height alone (within 0.05 of cover: it moves the snow, it does not add it), no seam where
	// the sun's side changes at the equator, and the land as the land model reads it (without the small valleys and the
	// gullies) with the snow as it was: by its height and the snowline alone.
	const FPlanetTerrainParams P = EarthLike(6371.0);
	FPlanetTerrainParams Bare = P; Bare.bSmallValleys = false;
	const FMountainTune Was = SlonkTerrain::GMountainTune;
	FMountainTune Off = Was; Off.bFilter = false;
	double GullySnow = 0.0, RibSnow = 0.0, GullyPlain = 0.0, RibPlain = 0.0, ShadeSnow = 0.0, SunSnow = 0.0, SnowOn = 0.0, SnowPlain = 0.0;
	int32 SnowSeen = 0;
	FMountainTune Plain = Was; Plain.SnowLie = 0.0;
	int32 Gullies = 0, Ribs = 0, Shaded = 0, Sunny = 0, Places = 0, BareOff = 0, BareSeen = 0;
	for (int32 i = 0; i < 60000 && Places < 60; ++i)
	{
		const FVector C = Fibonacci(i * 7919 % 60000, 60000);
		const FPlanetTerrainSample S = SlonkTerrain::SampleStructure(P, C, 2.0e4);
		const double Line = SlonkTerrain::SnowlineCm(P, C), Band = SlonkTerrain::SnowBandCm(Line);
		if (S.bWater || S.Mountain < 0.3f || FMath::Abs(C.Z) > 0.6 || S.HeightCm < Line - 2.0 * Band || S.HeightCm > Line + 3.0 * Band) { continue; }
		++Places;
		// (The first few, for the lab's focus places.)
		if (Places <= 4) { UE_LOG(LogTemp, Display, TEXT("SNOW-PLACE dir:%.6f,%.6f,%.6f: %.0f m, the snowline %.0f m"), C.X, C.Y, C.Z, S.HeightCm / 100.0, Line / 100.0); }
		const FVector E1 = FVector::CrossProduct(FMath::Abs(C.Z) < 0.9 ? FVector::ZAxisVector : FVector::XAxisVector, C).GetSafeNormal(), E2 = FVector::CrossProduct(C, E1);
		const FVector Pole = (FVector(0.0, 0.0, C.Z >= 0.0 ? 1.0 : -1.0) - C * C.Z * (C.Z >= 0.0 ? 1.0 : -1.0)).GetSafeNormal();
		for (int32 q = 0; q < 400; ++q)
		{
			const FVector D = (C + (E1 * ((q % 20 - 9.5) * 1.5e4) + E2 * ((q / 20 - 9.5) * 1.5e4)) / P.RadiusCm).GetSafeNormal();
			SlonkTerrain::GMountainTune = Was;
			const FPlanetTerrainSample A = SlonkTerrain::SampleStructure(P, D, 2.0e4);
			SlonkTerrain::GMountainTune = Off;
			const FPlanetTerrainSample B = SlonkTerrain::SampleStructure(P, D, 2.0e4);
			SlonkTerrain::GMountainTune = Was;
			if (A.bWater || B.bWater) { continue; }
			const double Dh = A.HeightCm - B.HeightCm;
			// (The same with the snow by height alone: what the way it lies adds or takes away on the whole.)
			SlonkTerrain::GMountainTune = Plain;
			const double ByHeight = SlonkTerrain::SampleStructure(P, D, 2.0e4).Ice;
			SnowPlain += ByHeight;
			SlonkTerrain::GMountainTune = Was;
			SnowOn += A.Ice; ++SnowSeen;
			if (Dh < -2000.0) { GullySnow += A.Ice; GullyPlain += ByHeight; ++Gullies; } else if (Dh > 2000.0) { RibSnow += A.Ice; RibPlain += ByHeight; ++Ribs; }
			const FVector G = (FVector)A.MountainSlope;
			if (G.Size() > 0.2)
			{
				const double Facing = FVector::DotProduct(-G.GetSafeNormal(), Pole);
				if (Facing > 0.7) { ShadeSnow += A.Ice; ++Shaded; } else if (Facing < -0.7) { SunSnow += A.Ice; ++Sunny; }
			}
			// (The land as the model reads it: its snow by height and line alone.)
			if (q % 10 == 0)
			{
				const FPlanetTerrainSample M = SlonkTerrain::SampleStructure(Bare, D, 2.0e4);
				const double L = SlonkTerrain::SnowlineCm(Bare, D), Bd = SlonkTerrain::SnowBandCm(L);
				const double Expect = FMath::SmoothStep(L - Bd, L + 2.0 * Bd, FMath::Max(M.HeightCm, 0.0));
				++BareSeen; BareOff += !M.bWater && FMath::Abs(M.Ice - Expect) > 1.0e-3 ? 1 : 0;
			}
		}
	}
	SlonkTerrain::GMountainTune = Was;
	const double Gm = GullySnow / FMath::Max(Gullies, 1), Rm = RibSnow / FMath::Max(Ribs, 1), Gp = GullyPlain / FMath::Max(Gullies, 1), Rp = RibPlain / FMath::Max(Ribs, 1), Sm = ShadeSnow / FMath::Max(Shaded, 1), Um = SunSnow / FMath::Max(Sunny, 1);
	AddInfo(FString::Printf(TEXT("%d places about the snowline on the ranges: snow %.2f in the gullies (%d), %.2f on the ribs (%d), by height alone %.2f and %.2f; %.2f on the faces turned from the sun (%d), %.2f on those turned to it (%d); %d of %d samples of the land as the model reads it off its height's snow; %.3f of snow on the mean where it lies so, %.3f by height alone"),
		Places, Gm, Gullies, Rm, Ribs, Gp, Rp, Sm, Shaded, Um, Sunny, BareOff, BareSeen, SnowOn / FMath::Max(SnowSeen, 1), SnowPlain / FMath::Max(SnowSeen, 1)));
	TestTrue(TEXT("places about the snowline on the ranges"), Places >= 30 && Gullies > 500 && Ribs > 500 && Shaded > 200 && Sunny > 200);
	TestTrue(TEXT("more snow in the gullies than on the ribs, which by height alone would have more"), Gm >= Rm + 0.05 && Gm - Rm >= Gp - Rp + 0.1);
	TestTrue(TEXT("more snow on the faces turned from the sun"), Sm >= Um + 0.1);
	TestTrue(TEXT("as much snow on the whole as by height alone"), FMath::Abs(SnowOn - SnowPlain) < 0.05 * FMath::Max(SnowSeen, 1));
	// (Across the equator, where the side the noon sun stands on changes: on the same Earth with its snowline at 1.5 km, so
	// its ranges there carry snow, the snow at 20,000 places along the equator on the ranges, a hair either side of it (about
	// 1.3 m apart), within 0.05 of cover of each other: at full strength either side, the way it lies by the sun flipped there
	// in a straight seam.)
	{
		FPlanetTerrainParams Low = P; Low.SnowlineCm = 1.5e5;
		double Jump = 0.0;
		int32 Pairs = 0;
		for (int32 i = 0; i < 20000; ++i)
		{
			const double Lon = UE_DOUBLE_TWO_PI * i / 20000.0;
			const FVector A = FVector(FMath::Cos(Lon), FMath::Sin(Lon), 1.0e-7).GetSafeNormal(), B = FVector(FMath::Cos(Lon), FMath::Sin(Lon), -1.0e-7).GetSafeNormal();
			const FPlanetTerrainSample Sa = SlonkTerrain::SampleStructure(Low, A, 2.0e4), Sb = SlonkTerrain::SampleStructure(Low, B, 2.0e4);
			if (Sa.bWater || Sb.bWater || Sa.Mountain < 0.1f || FMath::Max(Sa.Ice, Sb.Ice) < 0.02f) { continue; }
			++Pairs;
			Jump = FMath::Max(Jump, (double)FMath::Abs(Sa.Ice - Sb.Ice));
		}
		AddInfo(FString::Printf(TEXT("across the equator: %d snowy places on the ranges, the snow either side of it %.3f apart at the most"), Pairs, Jump));
		TestTrue(TEXT("no seam in the snow along the equator"), Pairs > 20 && Jump < 0.05);
	}
	// (Where the gullies give out at the ranges' edge: out from places on the ranges' fringe on four bearings, 250 m at a
	// time, to where the land with the gullies first stands as without them, halved down to under a millimetre; there,
	// with the snowline put at the land's height, the snow either side within 0.01 of cover. Read as a share of their
	// depth, the snow lay by gullies a centimetre deep as by gullies 200 m deep, and stopped at once where they ended. From
	// 240,000 places over the world: 60,000 found 23, then 16 when the ranges' coarsest ridges came to be spaced wider.)
	{
		double Seam = 0.0, SeamPlain = 0.0, LandStep = 0.0;
		int32 Edges = 0;
		for (int32 i = 0; i < 240000 && Edges < 40; ++i)
		{
			const FVector C = Fibonacci(i * 7919 % 240000, 240000);
			const FPlanetTerrainSample S = SlonkTerrain::SampleStructure(P, C, 2.0e4);
			if (S.bWater || S.Mountain < 0.02f || S.Mountain > 0.3f || FMath::Abs(C.Z) > 0.6) { continue; }
			const FVector E1 = FVector::CrossProduct(FMath::Abs(C.Z) < 0.9 ? FVector::ZAxisVector : FVector::XAxisVector, C).GetSafeNormal(), E2 = FVector::CrossProduct(C, E1);
			for (int32 Bb = 0; Bb < 4 && Edges < 40; ++Bb)
			{
				const FVector Way = Bb == 0 ? E1 : Bb == 1 ? E2 : Bb == 2 ? -E1 : -E2;
				auto At = [&](double Cm) { return (C + Way * (Cm / P.RadiusCm)).GetSafeNormal(); };
				auto Height = [&](const FVector& D, const FMountainTune& T) { SlonkTerrain::GMountainTune = T; const FPlanetTerrainSample Sm = SlonkTerrain::SampleStructure(P, D, 1.0); SlonkTerrain::GMountainTune = Was; return Sm; };
				auto Gullied = [&](const FVector& D) { return FMath::Abs(Height(D, Was).HeightCm - Height(D, Off).HeightCm) > 1.0e-6; };
				double Lo = 0.0, Hi = -1.0;
				for (int32 Step = 1; Step <= 120; ++Step)
				{
					if (!Gullied(At(Step * 2.5e4))) { Hi = Step * 2.5e4; break; }
					Lo = Step * 2.5e4;
				}
				if (Hi < 0.0 || !Gullied(At(Lo))) { continue; }
				for (int32 It = 0; It < 30 && Hi - Lo > 0.05; ++It) { const double Mid = 0.5 * (Lo + Hi); (Gullied(At(Mid)) ? Lo : Hi) = Mid; }
				const FPlanetTerrainSample A = Height(At(Lo), Was), B = Height(At(Hi), Was);
				if (A.bWater || B.bWater || A.HeightCm < 1.0e4) { continue; }
				// (The snowline at the land's height there: the snow's band in the middle of its fall.)
				FPlanetTerrainParams Pl = P;
				Pl.SnowlineCm = A.HeightCm / FMath::Pow(FMath::Max(1.0 - FMath::Square(At(Lo).Z), 1.0e-6), 0.75);
				SlonkTerrain::GMountainTune = Was;
				const double Ja = FMath::Abs(SlonkTerrain::SampleStructure(Pl, At(Lo), 1.0).Ice - SlonkTerrain::SampleStructure(Pl, At(Hi), 1.0).Ice);
				SlonkTerrain::GMountainTune = Plain;
				const double Jp = FMath::Abs(SlonkTerrain::SampleStructure(Pl, At(Lo), 1.0).Ice - SlonkTerrain::SampleStructure(Pl, At(Hi), 1.0).Ice);
				SlonkTerrain::GMountainTune = Was;
				++Edges; Seam = FMath::Max(Seam, Ja); SeamPlain = FMath::Max(SeamPlain, Jp); LandStep = FMath::Max(LandStep, FMath::Abs(A.HeightCm - B.HeightCm));
			}
		}
		SlonkTerrain::GMountainTune = Was;
		AddInfo(FString::Printf(TEXT("where the gullies give out at the ranges' edge: %d places, the land either side %.3f m apart at the most, the snow %.4f (%.4f by height alone)"), Edges, LandStep / 100.0, Seam, SeamPlain));
		TestTrue(TEXT("no step in the land where the gullies give out"), Edges >= 20 && LandStep < 5.0);
		TestTrue(TEXT("no seam in the snow where the gullies give out"), Edges >= 20 && Seam < 0.01);
	}
	// (Down the levels of detail: at 40 places about the snowline on the ranges, the snow where it lies so less the snow by
	// height alone, from samples 200 m coarse to 200 km, each level 2% coarser than the last: no level's more than 0.06 of
	// cover from the last's (the patches fade out from 300 m to 600 m, the faces' lean and the gullies by the ranges'
	// ridges, each over a doubling: at a tenth a step the gullies' first octave moved it 0.2, smoothly), and at 200 km, all
	// of them faded, none at all.)
	{
		double WorstStep = 0.0, WorstCoarse = 0.0;
		int32 Seen = 0;
		for (int32 i = 0; i < 60000 && Seen < 40; ++i)
		{
			const FVector C = Fibonacci(i * 7919 % 60000, 60000);
			const FPlanetTerrainSample S = SlonkTerrain::SampleStructure(P, C, 2.0e4);
			const double Line = SlonkTerrain::SnowlineCm(P, C), Band = SlonkTerrain::SnowBandCm(Line);
			if (S.bWater || S.Mountain < 0.3f || FMath::Abs(C.Z) > 0.6 || S.HeightCm < Line - Band || S.HeightCm > Line + 2.0 * Band) { continue; }
			++Seen;
			double Last = 0.0;
			bool bFirst = true;
			for (double Mw = 2.0e4; Mw <= 2.0e7 * 1.0001; Mw *= 1.02)
			{
				SlonkTerrain::GMountainTune = Was;
				const double IceOn = SlonkTerrain::SampleStructure(P, C, Mw).Ice;
				SlonkTerrain::GMountainTune = Plain;
				const double IceOff = SlonkTerrain::SampleStructure(P, C, Mw).Ice;
				SlonkTerrain::GMountainTune = Was;
				const double Dl = IceOn - IceOff;
				if (!bFirst) { WorstStep = FMath::Max(WorstStep, FMath::Abs(Dl - Last)); }
				bFirst = false; Last = Dl;
				if (Mw >= 2.0e7 * 0.98) { WorstCoarse = FMath::Max(WorstCoarse, FMath::Abs(Dl)); }
			}
		}
		SlonkTerrain::GMountainTune = Was;
		AddInfo(FString::Printf(TEXT("down the levels of detail at %d places about the snowline: the snow where it lies so less by height alone moves %.4f of cover at most from one level to the next (2%% coarser), %.6f at 200 km"), Seen, WorstStep, WorstCoarse));
		TestTrue(TEXT("the snow's lie fades out smoothly down the levels of detail, to none"), Seen >= 30 && WorstStep < 0.06 && WorstCoarse < 1.0e-6);
	}
	TestEqual(TEXT("the land as the model reads it keeps its snow by height alone"), BareOff, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkTerrainMountainsLevelsTest, "Slonk.Terrain.MountainsLevels", SLONK_TEST_FLAGS)
bool FSlonkTerrainMountainsLevelsTest::RunTest(const FString& Parameters)
{
	// A coarse level of detail stands where the fine ones average, in the mountains too: the octaves it leaves out
	// count at what they add on average. Counting only the octaves it evaluates, the eroded ranges stood hundreds of
	// metres higher on the coarse chunks (about a kilometre on a Mars-size world), and the ground dropped as the
	// chunks split on the way down.
	for (const double Km : { 600.0, 3390.0, 6371.0 })
	{
		FPlanetTerrainParams P = EarthLike(Km);
		P.Mountains = 0.8f;
		if (Km == 3390.0)
		{
			// A Mars: its 0.6% relief, no sea.
			P.ReliefCm = SlonkTerrain::ReliefForRadius(0.006, P.RadiusCm);
			P.bAirless = true;
			P.Moisture = 0.f;
		}
		double SumCoarse = 0.0, SumFine = 0.0;
		int32 Count = 0;
		const int32 N = 6000;
		for (int32 i = 0; i < N; ++i)
		{
			const FVector Dir = Fibonacci(i, N);
			const FPlanetTerrainSample Fine = SlonkTerrain::SampleStructure(P, Dir, 2.0e4);
			if (Fine.Rock < 0.5f || Fine.bWater) { continue; }
			SumFine += Fine.HeightCm;
			SumCoarse += SlonkTerrain::SampleStructure(P, Dir, 2.0e6).HeightCm;
			++Count;
		}
		const double Drift = Count > 0 ? (SumCoarse - SumFine) / Count : 0.0;
		AddInfo(FString::Printf(TEXT("R %.0f km: %d mountain samples, the 20 km level %+.0f m from the 200 m one on average (relief %.1f km)"), Km, Count, Drift / 100.0, P.ReliefCm / 1e5));
		TestTrue(FString::Printf(TEXT("the %.0f km world has mountains to measure"), Km), Count > 100);
		TestTrue(FString::Printf(TEXT("the coarse level of the %.0f km world's ranges is within 2%% of the relief of the fine"), Km), FMath::Abs(Drift) < 0.02 * P.ReliefCm);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkTerrainSnowlineTest, "Slonk.Terrain.Snowline", SLONK_TEST_FLAGS)
bool FSlonkTerrainSnowlineTest::RunTest(const FString& Parameters)
{
	// Snow lies above the snowline for the latitude and not below it (away from the polar caps; out past the two bands
	// either way that where it lies on the land as drawn moves it, Slonk.Terrain.SnowLies), and the forest stops under
	// it: on high ground trees grow up toward the treeline, about three quarters of the snowline, and none stands above
	// it.
	const FPlanetTerrainParams P = EarthLike(6371.0);
	int32 Above = 0, AboveBare = 0, Below = 0, BelowSnowy = 0;
	struct FHigh { double Alpine; FVector Dir; };
	TArray<FHigh> High;
	const int32 N = 8000;
	for (int32 i = 0; i < N; ++i)
	{
		const FVector Dir = Fibonacci(i, N);
		if (FMath::Abs(Dir.Z) > P.IceCapStart - 0.1f) { continue; }
		const FPlanetTerrainSample S = SlonkTerrain::SampleStructure(P, Dir, 2.0e4);
		if (S.bWater) { continue; }
		const double Line = SlonkTerrain::SnowlineCm(P, Dir);
		const double Band = SlonkTerrain::SnowBandCm(Line);
		if (S.HeightCm > Line + 4.5 * Band) { ++Above; AboveBare += S.Ice < 0.95f ? 1 : 0; }
		else if (S.HeightCm < Line - 3.2 * Band) { ++Below; BelowSnowy += S.Ice > 0.01f ? 1 : 0; }
		// Forest country climbing toward the treeline (from 0.65 of the snowline), the highest of it first below.
		if (S.HeightCm > Line * 0.45 && S.HeightCm < Line * 0.75 && S.Wet > 0.4f) { High.Add({ S.HeightCm / Line, Dir }); }
	}
	High.Sort([](const FHigh& A, const FHigh& B) { return A.Alpine > B.Alpine; });
	High.SetNum(FMath::Min(High.Num(), 10));
	AddInfo(FString::Printf(TEXT("%d samples well above the snowline (%d bare), %d below it (%d snowy)"), Above, AboveBare, Below, BelowSnowy));
	TestTrue(TEXT("some ground stands above the snowline"), Above >= 5);
	TestEqual(TEXT("ground well above the snowline is snow"), AboveBare, 0);
	TestEqual(TEXT("ground below it is not"), BelowSnowy, 0);
	// The treeline.
	const int32 D = DepthFor(P, 31000.0);
	int32 Trees = 0, OverLine = 0;
	double Highest = 0.0;
	for (const FHigh& Hi : High)
	{
		int32 Face; int64 X, Y;
		if (!UPlanetTerrainComponent::ChunkAt(Hi.Dir, D, Face, X, Y)) { continue; }
		const FRocks R = Build(P, Living(), Face, D, X, Y);
		for (const int32 M : TreeMeshes)
		{
			for (int32 i = 0; i < R.Xf[M].Num(); ++i)
			{
				const double Alpine = R.Drawn[M][i] / FMath::Max(SlonkTerrain::SnowlineCm(P, R.Xf[M][i].GetLocation().GetSafeNormal()), 1.0);
				++Trees;
				Highest = FMath::Max(Highest, Alpine);
				OverLine += Alpine > 0.92 ? 1 : 0;
			}
		}
	}
	AddInfo(FString::Printf(TEXT("%d trees on %d high chunks: the highest at %.0f%% of the snowline, %d above the treeline"), Trees, High.Num(), Highest * 100.0, OverLine));
	TestTrue(TEXT("trees grow on the high ground"), Trees > 0);
	TestTrue(TEXT("up toward the treeline"), Highest > 0.6);
	TestEqual(TEXT("none stands above the treeline"), OverLine, 0);
	return true;
}


IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkTerrainCanyonsBySizeTest, "Slonk.Terrain.CanyonsBySize", SLONK_TEST_FLAGS)
bool FSlonkTerrainCanyonsBySizeTest::RunTest(const FString& Parameters)
{
	// A world's canyons go with its relief, as the square root of its size: the Grand Canyon's 1.6 km on an Earth is
	// half a kilometre on a world a tenth the size, not 160 m. They are cut that deep, on a small world and an
	// Earth-size one. And they are as wide as they say, rim to rim (the narrowest chord through a floor point, over
	// eighteen directions): the line's width comes from the distance to it, not from how fast its noise climbs, which
	// once made them twice their nominal width (the continents' own warp still stretches them by up to about half
	// locally, so it is the median of the main canyon's floors that is held to it).
	TestTrue(TEXT("an Earth-size world's canyon is 1.6 km deep"), FMath::IsNearlyEqual(SlonkTerrain::ScaleWithWorld(1.6e5, 6.371e8) / 1e5, 1.6, 0.01));
	TestTrue(TEXT("a world a tenth the size, half a kilometre"), FMath::IsNearlyEqual(SlonkTerrain::ScaleWithWorld(1.6e5, 6.371e7) / 1e5, 0.506, 0.01));
	for (const double Km : { 600.0, 6371.0 })
	{
		const FPlanetTerrainParams P = DesertLike(Km);
		double Deepest = 0.0;
		TArray<FVector> Floor;
		const int32 N = 20000;
		for (int32 i = 0; i < N; ++i)
		{
			const FVector Dir = Fibonacci(i, N);
			const FPlanetTerrainSample S = SlonkTerrain::SampleStructure(P, Dir, 2.0e4);
			if (S.bWater) { continue; }
			Deepest = FMath::Max(Deepest, (double)S.CutCm);
			// The main canyon's floor (a side canyon's is under 0.8 of the depth).
			if (S.Canyon >= 0.85f && Floor.Num() < 25) { Floor.Add(Dir); }
		}
		TArray<double> Widths;
		for (const FVector& Dc : Floor)
		{
			const float C0 = SlonkTerrain::SampleStructure(P, Dc, 2.0e4).Canyon;
			const FVector E = FVector::CrossProduct(FMath::Abs(Dc.Z) < 0.9 ? FVector::ZAxisVector : FVector::XAxisVector, Dc).GetSafeNormal();
			const FVector Nn = FVector::CrossProduct(Dc, E);
			double Narrowest = 1e30;
			for (int32 a = 0; a < 18; ++a)
			{
				const double A = a * UE_DOUBLE_PI / 18.0;
				const FVector T = E * FMath::Cos(A) + Nn * FMath::Sin(A);
				double Chord = 0.0;
				for (const double Side : { -1.0, 1.0 })
				{
					double Rim = 3.0 * P.CanyonWidthCm;
					for (double D = 0.0; D < 3.0 * P.CanyonWidthCm; D += P.CanyonWidthCm / 40.0)
					{
						if (SlonkTerrain::SampleStructure(P, (Dc * P.RadiusCm + T * (Side * D)).GetSafeNormal(), 2.0e4).Canyon < 0.05f * C0) { Rim = D; break; }
					}
					Chord += Rim;
				}
				Narrowest = FMath::Min(Narrowest, Chord);
			}
			Widths.Add(Narrowest);
		}
		Widths.Sort();
		const double Width = Widths.Num() > 0 ? Widths[Widths.Num() / 2] : 0.0;
		AddInfo(FString::Printf(TEXT("R %.0f km: canyons %.2f km deep, %.1f km wide; deepest cut %.2f km; %d floor points, the median %.1f km rim to rim"),
			Km, P.CanyonDepthCm / 1e5, P.CanyonWidthCm / 1e5, Deepest / 1e5, Floor.Num(), Width / 1e5));
		TestTrue(FString::Printf(TEXT("the %.0f km world's canyons are cut most of their depth"), Km), Deepest >= 0.7 * P.CanyonDepthCm);
		TestTrue(FString::Printf(TEXT("the %.0f km world has canyon floors to measure"), Km), Floor.Num() >= 10);
		TestTrue(FString::Printf(TEXT("and they are about as wide as they say on the %.0f km world"), Km), Width > 0.75 * P.CanyonWidthCm && Width < 1.3 * P.CanyonWidthCm);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkTerrainEscarpmentTest, "Slonk.Terrain.Escarpment", SLONK_TEST_FLAGS)
bool FSlonkTerrainEscarpmentTest::RunTest(const FString& Parameters)
{
	// The plateaus end in cliffs, not ramps: the scarps and the islands' flanks away from the canyons climb at 35
	// degrees or more over a couple of hundred metres (the old edge rose two and a half kilometres over a hundred
	// and more, a slope of a fiftieth). And the cap stands before the scarp as islands: around the first dozen
	// scarps, bare caprock tops (rock 0.6, no wall, no canyon, on tableland) standing over the ground 3 km away
	// on at least seven sides of eight, by 100 m or more, and 3 km apart.
	const FPlanetTerrainParams P = DesertLike(6371.0);
	TArray<FVector> Flanks;
	const int32 N = 40000;
	for (int32 i = 0; i < N; ++i)
	{
		const FVector Dir = Fibonacci(i, N);
		const FPlanetTerrainSample S = SlonkTerrain::SampleStructure(P, Dir, 2.0e4);
		if (S.bWater || S.Canyon > 0.02f) { continue; }
		if (S.Wall > 0.6f && Flanks.Num() < 40) { Flanks.Add(Dir); }
	}
	TArray<FVector> Tops;
	for (int32 f = 0; f < FMath::Min(Flanks.Num(), 12); ++f)
	{
		const FVector Fc = Flanks[f];
		const FVector E = FVector::CrossProduct(FMath::Abs(Fc.Z) < 0.9 ? FVector::ZAxisVector : FVector::XAxisVector, Fc).GetSafeNormal();
		const FVector Nn = FVector::CrossProduct(Fc, E);
		for (int32 j = -15; j <= 15; ++j)
		{
			for (int32 i = -15; i <= 15; ++i)
			{
				const FVector D = (Fc * P.RadiusCm + E * (i * 4.0e4) + Nn * (j * 4.0e4)).GetSafeNormal();
				const FPlanetTerrainSample S = SlonkTerrain::SampleStructure(P, D, 2.0e4);
				if (S.bWater || S.Table < 0.3f || S.Wall > 0.02f || S.Canyon > 0.02f || !FMath::IsNearlyEqual(S.Rock, 0.6f, 0.05f)) { continue; }
				bool bNear = false;
				for (const FVector& Tp : Tops) { if (FVector::DistSquared(Tp, D) * P.RadiusCm * P.RadiusCm < FMath::Square(3.0e5)) { bNear = true; break; } }
				if (bNear) { continue; }
				const FVector E2 = FVector::CrossProduct(FMath::Abs(D.Z) < 0.9 ? FVector::ZAxisVector : FVector::XAxisVector, D).GetSafeNormal();
				const FVector N2 = FVector::CrossProduct(D, E2);
				int32 Lower = 0;
				for (int32 a = 0; a < 8; ++a)
				{
					const double A = a * UE_DOUBLE_PI / 4.0;
					const FVector Dr = (D * P.RadiusCm + (E2 * FMath::Cos(A) + N2 * FMath::Sin(A)) * 3.0e5).GetSafeNormal();
					Lower += SlonkTerrain::SampleStructure(P, Dr, 2.0e4).HeightCm < S.HeightCm - 1.0e4 ? 1 : 0;
				}
				if (Lower >= 7) { Tops.Add(D); }
			}
		}
	}
	int32 Steep = 0;
	for (const FVector& Dc : Flanks)
	{
		const FVector E = FVector::CrossProduct(FMath::Abs(Dc.Z) < 0.9 ? FVector::ZAxisVector : FVector::XAxisVector, Dc).GetSafeNormal();
		const FVector Nn = FVector::CrossProduct(Dc, E);
		double Steepest = 0.0;
		for (int32 a = 0; a < 8; ++a)
		{
			const double A = a * UE_DOUBLE_PI / 8.0;
			const FVector T = (E * FMath::Cos(A) + Nn * FMath::Sin(A)) * 1.0e4;
			const double H0 = SlonkTerrain::SampleStructure(P, (Dc * P.RadiusCm - T).GetSafeNormal(), 2.0e4).HeightCm;
			const double H1 = SlonkTerrain::SampleStructure(P, (Dc * P.RadiusCm + T).GetSafeNormal(), 2.0e4).HeightCm;
			Steepest = FMath::Max(Steepest, FMath::Abs(H1 - H0) / 2.0e4);
		}
		Steep += Steepest >= 0.7 ? 1 : 0;
	}
	AddInfo(FString::Printf(TEXT("%d scarp and island flanks, %d of them at 35 degrees or more; %d islands of caprock standing clear around the first dozen"), Flanks.Num(), Steep, Tops.Num()));
	TestTrue(TEXT("the plateaus have scarps"), Flanks.Num() >= 20);
	TestTrue(TEXT("most of them cliffs"), Steep * 2 >= Flanks.Num());
	TestTrue(TEXT("with islands of the cap before them"), Tops.Num() >= 3);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkTerrainBadlandsTest, "Slonk.Terrain.Badlands", SLONK_TEST_FLAGS)
bool FSlonkTerrainBadlandsTest::RunTest(const FString& Parameters)
{
	// Below the scarps of a dry world the soft beds are badlands, cut into gullies metres deep; a world without air
	// has none, rain having made them.
	FPlanetTerrainParams Airless = DesertLike(6371.0);
	Airless.bAirless = true;
	const FPlanetTerrainParams P = DesertLike(6371.0);
	TArray<FVector> Bad;
	int32 OnAirless = 0;
	const int32 N = 40000;
	for (int32 i = 0; i < N; ++i)
	{
		const FVector Dir = Fibonacci(i, N);
		const FPlanetTerrainSample S = SlonkTerrain::SampleStructure(P, Dir, 2.0e4);
		if (!S.bWater && S.Badland > 0.6f && Bad.Num() < 12) { Bad.Add(Dir); }
		OnAirless += SlonkTerrain::SampleStructure(Airless, Dir, 2.0e4).Badland > 0.f ? 1 : 0;
	}
	// The relief of the ground along 200 m of each, at full detail, less its straight trend.
	int32 Gullied = 0;
	for (const FVector& Dc : Bad)
	{
		const FVector E = FVector::CrossProduct(FMath::Abs(Dc.Z) < 0.9 ? FVector::ZAxisVector : FVector::XAxisVector, Dc).GetSafeNormal();
		TArray<double> H;
		for (int32 k = 0; k <= 40; ++k) { H.Add(SlonkTerrain::Sample(P, (Dc * P.RadiusCm + E * ((k - 20) * 500.0)).GetSafeNormal(), 50.0).HeightCm); }
		double Lo = 1e30, Hi = -1e30;
		for (int32 k = 0; k <= 40; ++k) { const double R = H[k] - FMath::Lerp(H[0], H[40], k / 40.0); Lo = FMath::Min(Lo, R); Hi = FMath::Max(Hi, R); }
		Gullied += Hi - Lo >= 800.0 ? 1 : 0;
	}
	AddInfo(FString::Printf(TEXT("%d badland samples checked, %d with gullies 8 m deep or more across 200 m; %d badland samples without air"), Bad.Num(), Gullied, OnAirless));
	TestTrue(TEXT("a dry world has badlands"), Bad.Num() >= 5);
	TestTrue(TEXT("cut into gullies"), Gullied * 3 >= Bad.Num() * 2);
	TestEqual(TEXT("a world without air has none"), OnAirless, 0);
	return true;
}


IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkTerrainFindLandformsTest, "Slonk.Terrain.FindLandforms", SLONK_TEST_FLAGS)
bool FSlonkTerrainFindLandformsTest::RunTest(const FString& Parameters)
{
	// `ship terrain goto` finds what it is asked for and says so only when it has: a scarp (a wall with no canyon cut
	// under it), badlands, and a canyon's rim (a wall with a cut, not a scarp's); and no badlands on a world without
	// air. And each search finishes: on the flat top of a scarp's wall or of the badlands' mask the hill-climb once
	// stepped east and west for ever, each step "improving" the latitude term by a rounding error.
	const FPlanetTerrainParams P = DesertLike(6371.0);
	UPlanetTerrainComponent* T = NewObject<UPlanetTerrainComponent>();
	T->Configure(P, nullptr);
	auto Find = [&](const TCHAR* Kind, FVector& Dir) -> bool
	{
		double H = 0.0;
		const double T0 = FPlatformTime::Seconds();
		const bool bFound = T->FindFeature(Kind, FVector::ZeroVector, Dir, H);
		const double Secs = FPlatformTime::Seconds() - T0;
		AddInfo(FString::Printf(TEXT("%s: %s in %.2f s"), Kind, bFound ? TEXT("found") : TEXT("not found"), Secs));
		TestTrue(FString::Printf(TEXT("the %s search finishes promptly"), Kind), Secs < 30.0);
		return bFound;
	};
	FVector Dir;
	if (Find(TEXT("mesa"), Dir))
	{
		const FPlanetTerrainSample S = SlonkTerrain::Sample(P, Dir, 1.0e4);
		AddInfo(FString::Printf(TEXT("  mesa: wall %.2f, canyon cut %.0f m"), S.Wall, S.CutCm / 100.0));
		TestTrue(TEXT("the scarp found is a wall"), S.Wall >= 0.1f);
		TestTrue(TEXT("and not a canyon's"), S.CutCm <= 0.01 * P.CanyonDepthCm);
	}
	else { AddError(TEXT("a desert world has scarps to find")); }
	if (Find(TEXT("badlands"), Dir))
	{
		const FPlanetTerrainSample S = SlonkTerrain::Sample(P, Dir, 1.0e4);
		AddInfo(FString::Printf(TEXT("  badlands: %.2f"), S.Badland));
		TestTrue(TEXT("the badlands found are badlands"), S.Badland >= 0.5f);
	}
	else { AddError(TEXT("a desert world has badlands to find")); }
	if (Find(TEXT("rim"), Dir))
	{
		const FPlanetTerrainSample S = SlonkTerrain::Sample(P, Dir, 1.0e4);
		AddInfo(FString::Printf(TEXT("  rim: wall %.2f, canyon cut %.0f m"), S.Wall, S.CutCm / 100.0));
		TestTrue(TEXT("the rim found is a canyon's"), S.CutCm > 0.01 * P.CanyonDepthCm);
	}
	else { AddError(TEXT("a desert world has canyon rims to find")); }
	FPlanetTerrainParams Airless = P;
	Airless.bAirless = true;
	T->Configure(Airless, nullptr);
	TestFalse(TEXT("a world without air has no badlands to find"), Find(TEXT("badlands"), Dir));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkPlanetInstancesPackingTest, "Slonk.Terrain.PlanetInstancesPacking", SLONK_TEST_FLAGS)
bool FSlonkPlanetInstancesPackingTest::RunTest(const FString& Parameters)
{
	// The GPU-only rocks and plants reach the writer shader (PlanetInstanceWriter.usf) as three float4 rows of a 3x4 and
	// their custom data: the rows must put every point where its transform does, and the custom data go in order.
	UPlanetInstancesComponent* C = NewObject<UPlanetInstancesComponent>();
	C->SetNumCustomDataFloats(SlonkScatter::NumCustomFloats);
	const TArray<FTransform> Xf = {
		FTransform(FRotator(12.0, 47.0, -31.0), FVector(1234.5, -678.0, 90.25), FVector(2.0, 0.5, 3.25)),
		FTransform(FRotator(-80.0, 170.0, 5.0), FVector(-50000.0, 25000.0, 12.0), FVector(11.0)) };
	TArray<float> Custom;
	for (int32 i = 0; i < Xf.Num() * SlonkScatter::NumCustomFloats; ++i) { Custom.Add((float)i * 0.5f + 1.f); }
	C->SetPieces(Xf, Custom);
	const int32 Custom4 = (SlonkScatter::NumCustomFloats + 3) / 4;
	const int32 Stride = 3 + Custom4;
	const TConstArrayView<FVector4f> P = C->GetPacked();
	TestEqual(TEXT("instances"), C->GetInstanceCount(), Xf.Num());
	TestEqual(TEXT("float4s, three rows and the custom data a piece"), P.Num(), Xf.Num() * Stride);
	if (P.Num() != Xf.Num() * Stride) { return true; }
	const FVector Points[] = { FVector::ZeroVector, FVector(100.0, 0.0, 0.0), FVector(-37.0, 250.0, 19.0) };
	double Worst = 0.0;
	bool bCustomInOrder = true;
	for (int32 i = 0; i < Xf.Num(); ++i)
	{
		const FVector4f R0 = P[i * Stride], R1 = P[i * Stride + 1], R2 = P[i * Stride + 2];
		for (const FVector& Q : Points)
		{
			// As the shader multiplies: the point as a row vector, the rows the basis, the w's the translation.
			const FVector Got(Q.X * R0.X + Q.Y * R1.X + Q.Z * R2.X + R0.W, Q.X * R0.Y + Q.Y * R1.Y + Q.Z * R2.Y + R1.W, Q.X * R0.Z + Q.Y * R1.Z + Q.Z * R2.Z + R2.W);
			Worst = FMath::Max(Worst, FVector::Dist(Got, Xf[i].TransformPosition(Q)));
		}
		for (int32 f = 0; f < Custom4 * 4; ++f)
		{
			const float Want = f < SlonkScatter::NumCustomFloats ? Custom[i * SlonkScatter::NumCustomFloats + f] : 0.f;
			bCustomInOrder &= P[i * Stride + 3 + f / 4][f % 4] == Want;
		}
	}
	AddInfo(FString::Printf(TEXT("worst point off its transform's place: %.4f cm"), Worst));
	TestTrue(TEXT("the rows put every point where its transform does"), Worst < 0.05);
	TestTrue(TEXT("the custom data in order, the last float4 padded with zeros"), bCustomInOrder);
	// Every corner of every instance's mesh box (with no mesh, 50 cm each way), turned and scaled as the instance is.
	const FBox Box = C->CalcBounds(FTransform::Identity).GetBox().ExpandBy(0.01);
	bool bHoldsAll = true;
	for (const FTransform& T : Xf)
	{
		for (int32 k = 0; k < 8; ++k) { bHoldsAll &= Box.IsInside(T.TransformPosition(FVector(k & 1 ? 50.0 : -50.0, k & 2 ? 50.0 : -50.0, k & 4 ? 50.0 : -50.0))); }
	}
	TestTrue(TEXT("the set's box holds every instance whole"), bHoldsAll);
	// The radius the renderer narrows the set's LODs by is its largest instance's, scaled, not the unit mesh's: at
	// least the farthest corner of the biggest instance's box from that instance's middle.
	double Corner = 0.0;
	for (const FTransform& T : Xf)
	{
		for (int32 k = 0; k < 8; ++k) { Corner = FMath::Max(Corner, FVector::Dist(T.TransformPosition(FVector(k & 1 ? 50.0 : -50.0, k & 2 ? 50.0 : -50.0, k & 4 ? 50.0 : -50.0)), T.GetLocation())); }
	}
	AddInfo(FString::Printf(TEXT("largest instance radius %.1f cm, farthest corner %.1f cm"), C->GetMaxInstanceRadius(), Corner));
	TestTrue(TEXT("the set's LOD radius is its largest instance's, scaled"), C->GetMaxInstanceRadius() >= Corner && C->GetMaxInstanceRadius() < Corner * 2.0);
	C->ClearPieces();
	TestEqual(TEXT("cleared"), C->GetInstanceCount(), 0);
	TestEqual(TEXT("nothing left to send"), C->GetPacked().Num(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkPlantFarCrownsTest, "Slonk.Terrain.PlantFarCrowns", SLONK_TEST_FLAGS)
bool FSlonkPlantFarCrownsTest::RunTest(const FString& Parameters)
{
	// The forest's far levels are hundreds of thousands of trees a pixel or two across, drawn as each tree's far crown:
	// a handful of triangles, one solid shape wound outward and shaded as it faces (its faces lit from outside), as big
	// as the tree's own crown and no bigger. The tree meshes carry it as a fourth LOD; grass and bushes have none.
	// The bark and the cards show the side their normals point to (the foliage material is two-sided, so a part wound
	// the other way still draws, its faces seen from behind), so the near trees and their far crowns are made alike; a
	// grass blade's front is its side toward the sky (its normal leans up and out across a blade leaning outward, so no
	// side of it agrees: the side seen from above is the one lit by it).
	for (const EPlant Kind : { EPlant::Broadleaf, EPlant::Conifer, EPlant::Grass, EPlant::Shrub })
	{
		int32 Tris = 0; double Volume = 0.0, Facing = 0.0; FBox Box, Near;
		const bool bHas = SlonkPlants::FarCrownStats(Kind, Tris, Volume, Facing, Box, Near);
		const bool bTree = Kind == EPlant::Broadleaf || Kind == EPlant::Conifer;
		const FString Name = Kind == EPlant::Broadleaf ? TEXT("broadleaf") : Kind == EPlant::Conifer ? TEXT("conifer") : Kind == EPlant::Grass ? TEXT("grass") : TEXT("shrub");
		TestEqual(FString::Printf(TEXT("%s has a far crown only if a tree"), *Name), bHas, bTree);
		for (int32 Lod = 0; Lod < 3; ++Lod)
		{
			double BarkOut = 0.0, LeafOut = 0.0, LeafUp = 0.0;
			SlonkPlants::FacingShares(Kind, Lod, BarkOut, LeafOut, LeafUp);
			AddInfo(FString::Printf(TEXT("%s LOD%d: %.2f of bark faces and %.2f of foliage faces show their normals' side, %.2f of foliage faces look up"), *Name, Lod, BarkOut, LeafOut, LeafUp));
			TestTrue(FString::Printf(TEXT("%s LOD%d's bark is wound outward"), *Name, Lod), BarkOut >= 0.99);
			if (Kind == EPlant::Grass) { TestTrue(FString::Printf(TEXT("grass LOD%d's blades face the sky"), Lod), LeafUp >= 0.99); }
			else { TestTrue(FString::Printf(TEXT("%s LOD%d's cards face where their normals point"), *Name, Lod), LeafOut >= 0.9); }
		}
		// The meshes as the game draws them: a tree's fourth LOD is its far crown, from a screen size under its third's.
		if (UStaticMesh* M = SlonkPlants::GetMesh(Kind))
		{
			TestEqual(FString::Printf(TEXT("%s's LODs"), *Name), M->GetNumLODs(), bTree ? 4 : 3);
			const FStaticMeshRenderData* RD = M->GetRenderData();
			if (bTree && RD && RD->LODResources.Num() == 4)
			{
				TestEqual(FString::Printf(TEXT("%s's LOD3 is its far crown"), *Name), (int32)RD->LODResources[3].GetNumTriangles(), Tris);
				TestTrue(FString::Printf(TEXT("%s goes to its far crown from a screen size under its LOD2's, and one the engine tells from none"), *Name),
					RD->ScreenSize[3].Default < RD->ScreenSize[2].Default && RD->ScreenSize[3].Default >= 1.f / 1024.f);
			}
		}
		if (!bHas) { continue; }
		AddInfo(FString::Printf(TEXT("%s far crown: %d triangles, %.3f unit volume, worst facing %.2f, box %s against the tree's %s"), *Name, Tris, Volume, Facing, *Box.ToString(), *Near.ToString()));
		TestTrue(FString::Printf(TEXT("%s's far crown is a handful of triangles"), *Name), Tris > 0 && Tris <= 12);
		TestTrue(FString::Printf(TEXT("%s's far crown is wound outward"), *Name), Volume > 0.02);
		TestTrue(FString::Printf(TEXT("%s's far crown is shaded as it faces"), *Name), Facing > 0.0);
		TestTrue(FString::Printf(TEXT("%s's far crown is within the tree"), *Name), Near.ExpandBy(3.0).IsInside(Box));
		TestTrue(FString::Printf(TEXT("%s's far crown is most of the tree's height and width"), *Name), Box.GetSize().Z > 0.5 * Near.GetSize().Z && Box.GetSize().X > 0.5 * Near.GetSize().X);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkHorizonReachTest, "Slonk.Terrain.HorizonReach", SLONK_TEST_FLAGS)
bool FSlonkHorizonReachTest::RunTest(const FString& Parameters)
{
	// Each ground detail step reaches further than the one before, and Horizon carries the trees past
	// SlonkScatter::HorizonTreeReachCm on worlds of every size (their chunk edges halve from the face's, so a far level
	// lands between half and all of its limit), but not twice past it: the levels it takes are the ones the world needs.
	// The largest chunk carrying anything only grows with the steps, so a rebuild at the wider of two covers both.
	FScatterSettings S;
	S.FadeEdges = 3.0;
	for (const double RadiusKm : { 1000.0, 2500.0, 3700.0, 5707.0, 6371.0, 6746.0, 7804.0, 9500.0 })
	{
		const double FaceEdge = SlonkScatter::FaceEdgeCm(RadiusKm * 1e5);
		double Was = 0.0, WasEdge = 0.0;
		for (int32 Step = 0; Step <= SlonkScatter::HorizonStep; ++Step)
		{
			S.MaxFarLevels = Step;
			const double Reach = SlonkScatter::TreeReachCm(S, FaceEdge);
			const int32 Levels = SlonkScatter::TreeFarLevels(S, FaceEdge);
			const double MaxEdge = SlonkScatter::MaxChunkEdgeCm(S, FaceEdge);
			TestTrue(FString::Printf(TEXT("R %.0f km: step %d reaches further than the one before"), RadiusKm, Step), Reach > Was);
			TestTrue(FString::Printf(TEXT("R %.0f km: step %d's scatter rides chunks no smaller than the step before's"), RadiusKm, Step), MaxEdge >= WasEdge);
			if (Step == SlonkScatter::HorizonStep)
			{
				AddInfo(FString::Printf(TEXT("R %.0f km: Horizon's trees reach %.1f km on %d far levels (Farthest's %.1f km)"), RadiusKm, Reach / 1e5, Levels, Was / 1e5));
				TestTrue(FString::Printf(TEXT("R %.0f km: Horizon's trees reach past %.0f km, and not twice past it"), RadiusKm, SlonkScatter::HorizonTreeReachCm / 1e5),
					Reach >= SlonkScatter::HorizonTreeReachCm && Reach < SlonkScatter::HorizonTreeReachCm * 2.0);
			}
			else { TestEqual(FString::Printf(TEXT("R %.0f km: step %d takes that many far levels"), RadiusKm, Step), Levels, Step); }
			Was = Reach;
			WasEdge = MaxEdge;
		}
	}

	// Every chunk of a world takes the same far levels. On a 9,500 km world Horizon's trees take five, so the chunks
	// six levels above the trees' own (the depth whose chunks run 10-15 km) carry none, even towards a face's edges,
	// where a chunk's own edge runs to 0.7 of its depth's share of the face's and would on its own have asked for a
	// sixth; their children, five levels above, carry the forest.
	FPlanetTerrainParams P = RockWorld();
	P.RadiusCm = 9.5e8;
	FScatterSettings H = Living();
	H.FadeEdges = 3.0;
	H.MaxFarLevels = SlonkScatter::HorizonStep;
	TestEqual(TEXT("a 9,500 km world's trees take five far levels on Horizon"), SlonkScatter::TreeFarLevels(H, SlonkScatter::FaceEdgeCm(P.RadiusCm)), 5);
	const int32 D = DepthFor(P, 31000.0 * 32.0) - 1;
	const double Cells = (double)((int64)1 << D);
	int32 Tried = 0, OnCoarse = 0, OnKids = 0;
	TSet<FIntVector> Seen;
	for (const FVector& Dir : GreenSpots(P, 400))
	{
		int32 Face; int64 X, Y;
		if (!UPlanetTerrainComponent::ChunkAt(Dir, D, Face, X, Y)) { continue; }
		// Towards the face's edge across the chunk's rows, where its edge runs short.
		if (FMath::Abs(-1.0 + 2.0 * (Y + 0.5) / Cells) < 0.7 || Seen.Contains(FIntVector(Face, (int32)X, (int32)Y))) { continue; }
		Seen.Add(FIntVector(Face, (int32)X, (int32)Y));
		int32 Kf; int64 Kx, Ky;
		if (!UPlanetTerrainComponent::ChunkAt(Dir, D + 1, Kf, Kx, Ky)) { continue; }
		const FRocks Kid = Build(P, H, Kf, D + 1, Kx, Ky);
		const int32 KidTrees = Kid.Xf[TreeMeshes[0]].Num() + Kid.Xf[TreeMeshes[1]].Num();
		if (KidTrees == 0) { continue; }
		const FRocks Coarse = Build(P, H, Face, D, X, Y);
		++Tried;
		OnKids += KidTrees;
		OnCoarse += Coarse.Xf[TreeMeshes[0]].Num() + Coarse.Xf[TreeMeshes[1]].Num();
		if (Tried >= 4) { break; }
	}
	AddInfo(FString::Printf(TEXT("9,500 km world, Horizon: %d wooded chunks near a face's edge at depth %d; their children carry %d trees, the chunks themselves %d"), Tried, D, OnKids, OnCoarse));
	TestTrue(TEXT("found wooded chunks near a face's edge"), Tried >= 2);
	TestEqual(TEXT("a chunk six levels above the trees' own carries none on a world whose trees take five"), OnCoarse, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkTerrainStructureLatticeTest, "Slonk.Terrain.StructureLattice", SLONK_TEST_FLAGS)
bool FSlonkTerrainStructureLatticeTest::RunTest(const FString& Parameters)
{
	// On the deep levels the structure (its detail stopping at 200 m but for the water and the field's sharp profiles) is
	// taken on a lattice no more than 5 m apart and laid between the vertices where every point the weights reach is smooth
	// (slonk.Terrain.StructureSpacing 5); else, and everywhere at 0, at every vertex. On an Earth's green and rocky ground, a
	// desert's, Mars's and an ice world's, and an Earth's with its land model by its rivers and over its valleys' held ground,
	// at the levels of 2.4 m, 0.6 m and 0.15 m cells: the drawn ground moves by under half a centimetre on the whole and some
	// centimetres at the most (taken 2026-12-07: 0.4 cm rms at the most, on an ice world; 18.5 cm at one point, on a floodplain
	// 80 cm over its river, on the 2.4 m cells, where the lattice is widest), and two chunks side by side meet as exactly along
	// their shared edge as they did, those where a chunk's own cells would take another stride too; and the build is quicker
	// (a warning if not, timed once).
	struct FCase { const TCHAR* Name; FPlanetTerrainParams P; TArray<FVector> Spots; };
	const FPlanetTerrainParams Earth = EarthLike(6371.0), Desert = DesertLike(6371.0), Mars = MarsLike(), Ice = IceLike();
	TArray<FCase> Cases;
	Cases.Add({ TEXT("an Earth's green ground"), Earth, GreenSpots(Earth, 2) });
	Cases.Add({ TEXT("an Earth's rocky ground"), Earth, RockySpots(Earth, 2) });
	Cases.Add({ TEXT("a desert's"), Desert, RockySpots(Desert, 2) });
	Cases.Add({ TEXT("Mars's"), Mars, RockySpots(Mars, 2) });
	Cases.Add({ TEXT("an ice world's"), Ice, RockySpots(Ice, 2) });
	// An Earth with its land model's rivers and lakes (a small one, worn) and its fine tiles: by its rivers' channels, where
	// the vertices nearest them are sampled and those further off laid between, and over the ground their valleys hold.
	{
		FPlanetTerrainParams Wet = Earth;
		Wet.Solvent = (uint8)ESolvent::Water;
		TSharedRef<FLandModel, ESPMode::ThreadSafe> M = SlonkLand::Build(Wet, 128);
		SlonkLand::Erode(*M, Wet);
		Wet.Land = M;
		Wet.Detail = MakeShared<FLandDetailTiles, ESPMode::ThreadSafe>(Wet);
		TArray<FVector> ByRivers, Held;
		const int32 N = 20000;
		// (A search over the globe reads none of the fine tiles, made or not: else it asks for thousands.)
		SlonkLand::FNoDetailTiles NoTiles;
		for (int32 i = 0; i < N && (ByRivers.Num() < 3 || Held.Num() < 2); ++i)
		{
			const FVector Dir = Fibonacci(i, N);
			const FPlanetTerrainSample S = SlonkTerrain::SampleStructure(Wet, Dir, 30.0);
			if (S.bWater) { continue; }
			if (FMath::Abs(S.RiverS) > 3.f && FMath::Abs(S.RiverS) < 12.f && ByRivers.Num() < 3) { ByRivers.Add(Dir); }
			else if (S.Held > 0.3f && FMath::Abs(S.RiverS) > 50.f && Held.Num() < 2) { Held.Add(Dir); }
		}
		TestTrue(TEXT("a land model's rivers and their valleys to look at"), ByRivers.Num() >= 2 && Held.Num() >= 1);
		Cases.Add({ TEXT("by a land model's rivers"), Wet, ByRivers });
		Cases.Add({ TEXT("over its valleys' held ground"), Wet, Held });
	}
	// And a Titan's: its dunes, whose sand is no sharp thing, and its rugged hills, cut by gullies down to some 75 m apart.
	{
		FPlanetTerrainParams Titan = APlanetBody::ParamsForCheck(EPlanetArchetype::Moon, 2575.0, 1, INDEX_NONE, true);
		TSharedRef<FLandModel, ESPMode::ThreadSafe> M = SlonkLand::Build(Titan, 256);
		SlonkLand::Erode(*M, Titan);
		Titan.Land = M;
		Titan.Detail = MakeShared<FLandDetailTiles, ESPMode::ThreadSafe>(Titan, 64, FLandDetailTiles::EKind::Shaped);
		TArray<FVector> Sand, Hills;
		SlonkLand::FNoDetailTiles NoTiles;
		for (int32 i = 0; i < 20000 && (Sand.Num() < 2 || Hills.Num() < 2); ++i)
		{
			const FVector Dir = Fibonacci((int32)(((int64)i * 7919LL) % 20000), 20000);
			const FPlanetTerrainSample S = SlonkTerrain::SampleStructure(Titan, Dir, 30.0);
			if (S.bWater || S.Held > 0.f || FMath::Abs(Dir.Z) > 0.6) { continue; }
			if (S.Linea > 0.6f && Sand.Num() < 2) { Sand.Add(Dir); }
			else if (S.Mountain > 0.25f * Titan.MountainHeight && S.Table < 0.02f && Hills.Num() < 2) { Hills.Add(Dir); }
		}
		TestTrue(TEXT("a Titan's dunes and hills to look at"), Sand.Num() == 2 && Hills.Num() == 2);
		Cases.Add({ TEXT("a Titan's dunes"), Titan, Sand });
		Cases.Add({ TEXT("a Titan's rugged hills"), Titan, Hills });
	}
	const int32 Steps = 64, GW = Steps + 1;
	const double CellsCm[3] = { 240.0, 60.0, 15.0 };
	double WorstMax = 0.0, WorstRms = 0.0, ExactSec = 0.0, LatticeSec = 0.0;
	int32 Chunks = 0, SeamPoints = 0, SeamOff = 0, SeamOffExact = 0, SeamFar = 0, SeamFarExact = 0;
	double SeamWorst = 0.0, SeamWorstExact = 0.0;
	// (Two heights stored as floats, further apart than the float's own last place at that height: a step of 0.125 cm 14 km up,
	// 0.004 cm at 300 m. Two chunks' own sums of the same point may round to the next float either way.)
	auto FartherThanAFloat = [](float A, float B) { return FMath::Abs((double)A - (double)B) > 1.01 * FLT_EPSILON * FMath::Max(FMath::Abs((double)A), FMath::Abs((double)B)); };
	for (const FCase& C : Cases)
	{
		double MaxMove = 0.0, SumSq = 0.0; int32 Count = 0;
		int32 Marks[18] = {}; int32 Looked = 0;
		FString Worst;
		for (const FVector& Dir : C.Spots)
		{
			for (const double CellCm : CellsCm)
			{
				const int32 D = DepthFor(C.P, CellCm * Steps);
				int32 Face; int64 X, Y;
				if (!UPlanetTerrainComponent::ChunkAt(Dir, D, Face, X, Y)) { continue; }
				TArray<float> Exact, Lattice, Next;
				// (Built once first, so the fine tiles it waits on are made before either is timed.)
				UPlanetTerrainComponent::BuildChunkHeightsForTest(C.P, Face, D, X, Y, Steps, Exact, -1, 0.0);
				double T0 = FPlatformTime::Seconds();
				UPlanetTerrainComponent::BuildChunkHeightsForTest(C.P, Face, D, X, Y, Steps, Exact, -1, 0.0);
				double T1 = FPlatformTime::Seconds();
				UPlanetTerrainComponent::BuildChunkHeightsForTest(C.P, Face, D, X, Y, Steps, Lattice, -1, 500.0);
				double T2 = FPlatformTime::Seconds();
				ExactSec += T1 - T0; LatticeSec += T2 - T1;
				// (A dune's sand is no sharp thing: hardly a point of its chunks sampled for itself. Were it, the ground would not move at
				// all, and nothing here but the time would say so.)
				if (FCString::Strstr(C.Name, TEXT("dunes")))
				{
					int32 Own = 0;
					TArray<float> Again;
					UPlanetTerrainComponent::BuildChunkHeightsForTest(C.P, Face, D, X, Y, Steps, Again, -1, 500.0, nullptr, &Own);
					TestTrue(FString::Printf(TEXT("%s, depth %d: laid between the lattice's points (%d of %d sampled for themselves)"), C.Name, D, Own, GW * GW), Own < GW * GW / 20);
				}
				if (Exact.Num() != GW * GW || Lattice.Num() != GW * GW) { AddError(TEXT("a chunk without its heights")); continue; }
				++Chunks;
				for (int32 k = 0; k < GW * GW; ++k)
				{
					const double M = FMath::Abs((double)Lattice[k] - (double)Exact[k]);
					if (M > MaxMove)
					{
						const double Cells = (double)((int64)1 << D);
						const FVector Dk = SlonkTerrain::CubeDir(Face, -1.0 + 2.0 * (X + (k % GW) / (double)Steps) / Cells, -1.0 + 2.0 * (Y + (k / GW) / (double)Steps) / Cells);
						const FPlanetTerrainSample Sk = SlonkTerrain::SampleStructure(C.P, Dk, 2.0 * CellCm);
						Worst = FString::Printf(TEXT("d%d vertex (%d, %d): %.1f against %.1f cm; there held %.3f, river s %.1f, shore %.1f m, bank %.3f, marsh %.3f, slope %.3f, rock %.3f, canyon %.3f, table %.3f, crater %.3f"),
							D, k % GW, k / GW, (double)Lattice[k], (double)Exact[k], Sk.Held, Sk.RiverS, Sk.ShoreCm / 100.0, Sk.Bank, Sk.Marsh, Sk.Slope, Sk.Rock, Sk.Canyon, Sk.Table, Sk.Crater);
					}
					MaxMove = FMath::Max(MaxMove, M); SumSq += M * M; ++Count;
				}
				// The chunk beside it on its face, at its edge: its first column is this one's last.
				if (X + 1 < ((int64)1 << D))
				{
					UPlanetTerrainComponent::BuildChunkHeightsForTest(C.P, Face, D, X + 1, Y, Steps, Next, -1, 500.0);
					TArray<float> NextExact;
					UPlanetTerrainComponent::BuildChunkHeightsForTest(C.P, Face, D, X + 1, Y, Steps, NextExact, -1, 0.0);
					if (Next.Num() == GW * GW && NextExact.Num() == GW * GW)
					{
						for (int32 j = 0; j <= Steps; ++j)
						{
							++SeamPoints; SeamOff += Lattice[j * GW + Steps] == Next[j * GW] ? 0 : 1; SeamOffExact += Exact[j * GW + Steps] == NextExact[j * GW] ? 0 : 1;
							SeamWorst = FMath::Max(SeamWorst, (double)FMath::Abs(Lattice[j * GW + Steps] - Next[j * GW])); SeamWorstExact = FMath::Max(SeamWorstExact, (double)FMath::Abs(Exact[j * GW + Steps] - NextExact[j * GW]));
							const bool bFar = FartherThanAFloat(Lattice[j * GW + Steps], Next[j * GW]), bFarExact = FartherThanAFloat(Exact[j * GW + Steps], NextExact[j * GW]);
							SeamFar += bFar ? 1 : 0; SeamFarExact += bFarExact ? 1 : 0;
							if (bFar || bFarExact)
							{
								AddInfo(FString::Printf(TEXT("%s: d%d (%d, %lld, %lld) row %d apart along the edge: on the lattice %.3f cm, at every vertex %.3f cm"), C.Name, D, Face, X, Y, j,
									(double)Lattice[j * GW + Steps] - (double)Next[j * GW], (double)Exact[j * GW + Steps] - (double)NextExact[j * GW]));
							}
						}
					}
				}
				// (Which of a sample's marks keep the lattice off here: a 9 by 9 look over the chunk.)
				for (int32 b = 0; b <= 8; ++b) for (int32 a = 0; a <= 8; ++a)
				{
					const double Cells = (double)((int64)1 << D);
					const FVector Dd = SlonkTerrain::CubeDir(Face, -1.0 + 2.0 * (X + a / 8.0) / Cells, -1.0 + 2.0 * (Y + b / 8.0) / Cells);
					const FPlanetTerrainSample S = SlonkTerrain::SampleStructure(C.P, Dd, 2.0 * CellCm);
					const bool Fl[18] = { S.bWater, S.bModelRiver, S.River > 0.f, S.Bank > 0.f, S.Held > 0.f, S.Laid > 0.f, S.Salt > 0.f, S.Marsh > 0.f, S.Sheltered > 0.f, S.ShoreCm != 0.0, S.Canyon > 0.f, S.Wall > 0.f, S.CutCm != 0.f, S.Table > 0.f, S.Badland > 0.f, S.Crater > 0.f, S.Linea > 0.f, S.Geo > 0.f };
					for (int32 f = 0; f < 18; ++f) { Marks[f] += Fl[f] ? 1 : 0; }
					++Looked;
				}
			}
		}
		const double Rms = Count > 0 ? FMath::Sqrt(SumSq / Count) : 0.0;
		AddInfo(FString::Printf(TEXT("%s: %d points, the ground moved by at most %.1f cm (rms %.2f cm); the most at %s"), C.Name, Count, MaxMove, Rms, *Worst));
		{
			const TCHAR* Names[18] = { TEXT("water"), TEXT("model river"), TEXT("river"), TEXT("bank"), TEXT("held"), TEXT("laid"), TEXT("salt"), TEXT("marsh"), TEXT("sheltered"), TEXT("shore"), TEXT("canyon"), TEXT("wall"), TEXT("cut"), TEXT("table"), TEXT("badland"), TEXT("crater"), TEXT("linea"), TEXT("geo") };
			FString Line;
			for (int32 f = 0; f < 18; ++f) { if (Marks[f] > 0) { Line += FString::Printf(TEXT(" %s %d"), Names[f], Marks[f]); } }
			AddInfo(FString::Printf(TEXT("%s: of %d samples looked at, marked:%s"), C.Name, Looked, *Line));
		}
		WorstMax = FMath::Max(WorstMax, MaxMove); WorstRms = FMath::Max(WorstRms, Rms);
	}
	AddInfo(FString::Printf(TEXT("%d chunks: built in %.2f s at every vertex, %.2f s on the lattice (%.1f times as quick); %d of %d points along their shared edges off"),
		Chunks, ExactSec, LatticeSec, ExactSec / FMath::Max(LatticeSec, 1e-6), SeamOff, SeamPoints));
	AddInfo(FString::Printf(TEXT("along the shared edges: on the lattice %d off (by %.3f cm at the most), %d further than a float's last place; at every vertex %d off (by %.3f cm), %d further"),
		SeamOff, SeamWorst, SeamFar, SeamOffExact, SeamWorstExact, SeamFarExact));
	TestTrue(TEXT("chunks to compare"), Chunks >= 20);
	TestTrue(FString::Printf(TEXT("the ground moves by some centimetres at the most (%.1f cm)"), WorstMax), WorstMax <= 25.0);
	TestTrue(FString::Printf(TEXT("and under half a centimetre on the whole (rms %.2f cm)"), WorstRms), WorstRms <= 0.5);
	TestTrue(TEXT("two chunks side by side meet along their shared edge as they do with every vertex sampled (to a float's last place)"), SeamPoints > 0 && SeamFar <= SeamFarExact);
	// (Timed once on a shared machine: a slow run is said, not failed.)
	if (LatticeSec >= ExactSec) { AddWarning(FString::Printf(TEXT("the build on the lattice was no quicker this time (%.2f s against %.2f s)"), LatticeSec, ExactSec)); }

	// Every chunk of a level takes one lattice and one slope step. A chunk's own cells span 1.41 times over a face, so a stride or
	// a step taken from them would change between two neighbours somewhere on a level: on Mars's 16th (1.3 m cells), where a
	// chunk's cells come under 125 cm a fifth of the way from a face's middle to its edge (and both change there: the lattice
	// from 2 cells to 4, the slope from 5 m to 10 m). Their shared edge was read two ways: up to 14 cm apart, with every vertex
	// sampled too (2026-12-07). The chunks either side of that line meet to a float's last place, both ways.
	{
		const int32 D = 16;
		const int64 Cells = (int64)1 << D;
		auto OwnCellCm = [&](int64 Y)
		{
			// (As BuildChunk measures a chunk's cells: along its middle row, from its first vertex; at the face's middle column.)
			const double V = -1.0 + 2.0 * (Y + 0.5) / Cells;
			const FVector A = SlonkTerrain::CubeDir(0, 0.0, V), B = SlonkTerrain::CubeDir(0, 2.0 / ((double)Cells * Steps), V);
			return FMath::Atan2(FVector::CrossProduct(A, B).Size(), FVector::DotProduct(A, B)) * Mars.RadiusCm;
		};
		auto OwnStride = [&](int64 Y) { int32 S = 1; while (S < 16 && S * 2 * OwnCellCm(Y) <= 500.0) { S *= 2; } return S; };
		int64 Lo = Cells / 2, Hi = Cells - 1;
		const int32 S0 = OwnStride(Lo);
		const bool bLine = OwnStride(Hi) != S0;
		TestTrue(TEXT("a line on Mars's 16th level where a chunk's own cells would take another stride"), bLine);
		if (bLine)
		{
			while (Hi - Lo > 1) { const int64 Mid = (Lo + Hi) / 2; (OwnStride(Mid) == S0 ? Lo : Hi) = Mid; }
			int32 Points = 0, Off = 0, OffExact = 0, Far = 0, FarExact = 0; double Most = 0.0, MostExact = 0.0;
			for (int64 X = Cells / 2; X < Cells / 2 + 8; ++X)
			{
				TArray<float> Below, Above, BelowExact, AboveExact;
				UPlanetTerrainComponent::BuildChunkHeightsForTest(Mars, 0, D, X, Lo, Steps, Below, -1, 500.0);
				UPlanetTerrainComponent::BuildChunkHeightsForTest(Mars, 0, D, X, Hi, Steps, Above, -1, 500.0);
				UPlanetTerrainComponent::BuildChunkHeightsForTest(Mars, 0, D, X, Lo, Steps, BelowExact, -1, 0.0);
				UPlanetTerrainComponent::BuildChunkHeightsForTest(Mars, 0, D, X, Hi, Steps, AboveExact, -1, 0.0);
				if (Below.Num() != GW * GW || Above.Num() != GW * GW || BelowExact.Num() != GW * GW || AboveExact.Num() != GW * GW) { AddError(TEXT("a chunk without its heights")); continue; }
				// (The lower chunk's last row is the upper one's first.)
				for (int32 i = 0; i <= Steps; ++i)
				{
					const double Gap = FMath::Abs((double)Below[Steps * GW + i] - (double)Above[i]), GapExact = FMath::Abs((double)BelowExact[Steps * GW + i] - (double)AboveExact[i]);
					++Points; Off += Gap > 0.0 ? 1 : 0; OffExact += GapExact > 0.0 ? 1 : 0;
					Far += FartherThanAFloat(Below[Steps * GW + i], Above[i]) ? 1 : 0; FarExact += FartherThanAFloat(BelowExact[Steps * GW + i], AboveExact[i]) ? 1 : 0;
					Most = FMath::Max(Most, Gap); MostExact = FMath::Max(MostExact, GapExact);
				}
			}
			AddInfo(FString::Printf(TEXT("Mars, depth %d, rows %lld and %lld (their own cells %.1f and %.1f cm, by which strides %d and %d): along their shared edge %d of %d points off on the lattice (by %.3f cm at the most, %d further than a float's last place), %d at every vertex (%.3f cm, %d further)"),
				D, Lo, Hi, OwnCellCm(Lo), OwnCellCm(Hi), OwnStride(Lo), OwnStride(Hi), Off, Points, Most, Far, OffExact, MostExact, FarExact));
			TestTrue(TEXT("the chunks either side of it meet to a float's last place, on the lattice and with every vertex sampled"), Points > 0 && Far == 0 && FarExact == 0);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkTerrainWaterEdgeTest, "Slonk.Terrain.WaterEdge", SLONK_TEST_FLAGS)
bool FSlonkTerrainWaterEdgeTest::RunTest(const FString& Parameters)
{
	// The sea's edge as it is drawn (where the depth its mesh's points carry, UV7.y, crosses zero between them) lies where the ground
	// itself goes under, on a gentle beach too, whose points beside the edge stand a few centimetres up or down. Taken as a metre
	// at the least, they put it half way between every two points, wet and dry: a saw along every beach, by day, and by night in
	// the plankton's glow. On an Earth's coasts, in chunks with cells of some ten metres. And the sea's bed falls away from the shore:
	// never more than three times as deep as the field has it unworn, and hardly deeper than that in its first metre (worn all at
	// once, it lay tens and hundreds of metres down a step from the beach).
	const TSharedRef<FLandModel, ESPMode::ThreadSafe> Land = SlonkLand::Build(EarthLike(6371.0), 128);
	SlonkLand::Erode(*Land, EarthLike(6371.0));
	FPlanetTerrainParams P = EarthLike(6371.0);
	P.Land = Land;
	const int32 Steps = 64, GW = Steps + 1;
	const int32 D = DepthFor(P, 6.4e4);
	const double Spacing = 1000.0;
	auto Over = [&](const FVector& U) { return SlonkTerrain::Sample(P, U.GetSafeNormal(), Spacing).HeightCm; };
	const FPlanetTerrainParams Unworn = EarthLike(6371.0);
	FRandomStream R(7);
	int32 Coasts = 0, Gentle = 0, Halves = 0, Tries = 0, Beds = 0, TooDeep = 0, Astray = 0;
	double Off = 0.0, OffIfHalf = 0.0;
	TArray<FVector> Dirs;
	TArray<FVector3f> Water;
	while (Coasts < 24 && ++Tries < 4000)
	{
		// A coast: a point on land and one in the sea some 60 km off, and between them where the ground goes under.
		FVector A = R.VRand(), B = (A + R.VRand() * 0.01).GetSafeNormal();
		if ((Over(A) > 0.0) == (Over(B) > 0.0)) { continue; }
		if (Over(A) < 0.0) { Swap(A, B); }
		for (int32 k = 0; k < 24; ++k) { const FVector M = (A + B).GetSafeNormal(); if (Over(M) > 0.0) { A = M; } else { B = M; } }
		int32 Face; int64 X, Y;
		if (!UPlanetTerrainComponent::ChunkAt(A, D, Face, X, Y)) { continue; }
		UPlanetTerrainComponent::BuildChunkWaterForTest(P, Face, D, X, Y, Steps, Dirs, Water);
		if (Dirs.Num() != GW * GW) { AddError(TEXT("a chunk without its points")); continue; }
		++Coasts;
		const FVector Out = (B - FVector::DotProduct(A, B) * A).GetSafeNormal();
		for (const double M : { 1.0, 5.0, 20.0, 100.0, 500.0, 2000.0 })
		{
			const FVector U = (B + Out * (M * 100.0 / P.RadiusCm)).GetSafeNormal();
			const double Bed = Over(U), Field = SlonkTerrain::Sample(Unworn, U, Spacing).HeightCm;
			if (Bed >= 0.0 || Field >= 0.0) { continue; }
			++Beds;
			TooDeep += Bed < 3.0 * Field - 1.0 || (Field > -100.0 && Bed < 1.4 * Field - 1.0) ? 1 : 0;
		}
		for (int32 j = 0; j < GW; ++j)
		{
			for (int32 i = 0; i < Steps; ++i)
			{
				const int32 K = j * GW + i;
				const float Da = Water[K].Y, Db = Water[K + 1].Y;
				// The sea's edge between the two, no river's or lake's by it.
				if ((Da > 0.f) == (Db > 0.f) || Water[K].Z > 0.f || Water[K + 1].Z > 0.f || Water[Da > 0.f ? K : K + 1].X < 0.5f) { continue; }
				double Dry = Da > 0.f ? 1.0 : 0.0, Wet = 1.0 - Dry;
				const double Hd = Over(Da > 0.f ? Dirs[K + 1] : Dirs[K]), Hw = Over(Da > 0.f ? Dirs[K] : Dirs[K + 1]);
				if (Hd < 0.0 || Hw > 0.0) { ++Astray; continue; }
				if (Hd - Hw > 100.0) { continue; }
				for (int32 k = 0; k < 12; ++k) { const double M = 0.5 * (Dry + Wet); if (Over(FMath::Lerp(Dirs[K], Dirs[K + 1], M)) > 0.0) { Dry = M; } else { Wet = M; } }
				const double Drawn = Da / (Da - Db), Is = 0.5 * (Dry + Wet);
				++Gentle;
				Halves += FMath::Abs(Drawn - 0.5) < 0.002 ? 1 : 0;
				Off += FMath::Abs(Drawn - Is);
				OffIfHalf += FMath::Abs(0.5 - Is);
			}
		}
	}
	Off /= FMath::Max(Gentle, 1); OffIfHalf /= FMath::Max(Gentle, 1);
	AddInfo(FString::Printf(TEXT("%d coasts (depth %d), the edge crossed between two points under a metre apart in height at %d places: drawn half way at %d, off the ground's own by %.3f of a cell (%.3f if always half way); %d where the mesh has land for sea; the bed deeper than it may be at %d of %d places off them"),
		Coasts, D, Gentle, Halves, Off, OffIfHalf, Astray, TooDeep, Beds));
	TestTrue(TEXT("gentle beaches to look at"), Coasts >= 12 && Gentle > 300);
	TestTrue(TEXT("the edge is not half way between the points"), Halves < Gentle / 20);
	TestTrue(TEXT("it lies where the ground goes under"), Off < 0.05 && Off < OffIfHalf / 4.0);
	TestTrue(TEXT("the mesh has land and sea where the ground has"), Astray < Gentle / 50);
	TestTrue(TEXT("the sea's bed falls away from the shore"), Beds > 60 && TooDeep == 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkTerrainCoarseSlopeTest, "Slonk.Terrain.CoarseSlope", SLONK_TEST_FLAGS)
bool FSlonkTerrainCoarseSlopeTest::RunTest(const FString& Parameters)
{
	// The coarsest refining chunks (cells at least 8 of the refinement's slope steps wide: 76 m on an Earth, chunks of 5 km)
	// take their slope over their own cell (slonk.Terrain.CoarseSlope 8) rather than over the one step every finer level
	// takes it over (0), which made such a build four times as long. On an Earth's rocky slopes, where the slope sets the
	// refinement's kind and so its height, the ground it draws moves by no more than the refinement's first octaves can (a
	// few metres, under a pixel at the 5 to 15 km it is seen from: a pixel of a 1920-wide, 90-degree view is 5 to 16 m there);
	// and where it gives way to the next finer level, its four children, the step between the two levels at their shared
	// points (0.2 m at the most by the one step, taken 2026-12-06: 4 m by its own cell, 0.2 m rms) stays under a pixel too.
	const FPlanetTerrainParams P = EarthLike(6371.0);
	const int32 D = DepthFor(P, 5.0e5);
	const int32 Steps = 64, GW = Steps + 1;
	const TArray<FVector> Spots = RockySpots(P, 6);
	TestTrue(TEXT("rocky slopes to look at"), Spots.Num() >= 4);
	double MaxMove = 0.0, SumSq = 0.0;
	int32 Count = 0;
	double StepMax[2] = { 0.0, 0.0 }, StepSq[2] = { 0.0, 0.0 };
	int32 StepCount = 0;
	for (const FVector& Dir : Spots)
	{
		int32 Face; int64 X, Y;
		if (!UPlanetTerrainComponent::ChunkAt(Dir, D, Face, X, Y)) { continue; }
		TArray<float> Coarse, Exact;
		UPlanetTerrainComponent::BuildChunkHeightsForTest(P, Face, D, X, Y, Steps, Coarse, 8);
		UPlanetTerrainComponent::BuildChunkHeightsForTest(P, Face, D, X, Y, Steps, Exact, 0);
		if (Coarse.Num() != GW * GW || Exact.Num() != GW * GW) { AddError(TEXT("a chunk without its heights")); continue; }
		for (int32 k = 0; k < GW * GW; ++k)
		{
			const double M = FMath::Abs((double)Coarse[k] - (double)Exact[k]);
			MaxMove = FMath::Max(MaxMove, M); SumSq += M * M; ++Count;
		}
		// Its four children (cells of 38 m, four steps: the one step), at the points they share with it.
		for (int32 c = 0; c < 4; ++c)
		{
			const int32 Cx = c & 1, Cy = c >> 1;
			TArray<float> Child;
			UPlanetTerrainComponent::BuildChunkHeightsForTest(P, Face, D + 1, X * 2 + Cx, Y * 2 + Cy, Steps, Child, 8);
			if (Child.Num() != GW * GW) { AddError(TEXT("a child without its heights")); continue; }
			for (int32 j = 0; j <= Steps; j += 2)
			{
				for (int32 i = 0; i <= Steps; i += 2)
				{
					const int32 Pk = (32 * Cy + j / 2) * GW + (32 * Cx + i / 2);
					const double Hc = Child[j * GW + i];
					const double Sc = FMath::Abs((double)Coarse[Pk] - Hc), Se = FMath::Abs((double)Exact[Pk] - Hc);
					StepMax[0] = FMath::Max(StepMax[0], Sc); StepMax[1] = FMath::Max(StepMax[1], Se);
					StepSq[0] += Sc * Sc; StepSq[1] += Se * Se; ++StepCount;
				}
			}
		}
	}
	const double Rms = Count > 0 ? FMath::Sqrt(SumSq / Count) : 0.0;
	const double StepRms[2] = { StepCount > 0 ? FMath::Sqrt(StepSq[0] / StepCount) : 0.0, StepCount > 0 ? FMath::Sqrt(StepSq[1] / StepCount) : 0.0 };
	AddInfo(FString::Printf(TEXT("depth %d, %d points: the ground moved by at most %.2f m (rms %.2f m); to the children, at most %.2f m (rms %.2f m) by its own cell against %.2f m (rms %.2f m) by the one step"),
		D, Count, MaxMove / 100.0, Rms / 100.0, StepMax[0] / 100.0, StepRms[0] / 100.0, StepMax[1] / 100.0, StepRms[1] / 100.0));
	TestTrue(TEXT("the switch takes effect at that level"), MaxMove > 1.0);
	TestTrue(FString::Printf(TEXT("the ground moves no more than the refinement's first octaves, under a pixel (%.2f m)"), MaxMove / 100.0), MaxMove <= 500.0);
	TestTrue(FString::Printf(TEXT("and little on the whole (rms %.2f m)"), Rms / 100.0), Rms <= 50.0);
	TestTrue(FString::Printf(TEXT("the step to the children under a pixel at its worst (%.2f m, %.2f m by the one step)"), StepMax[0] / 100.0, StepMax[1] / 100.0), StepMax[0] <= 500.0);
	TestTrue(FString::Printf(TEXT("and little on the whole (rms %.2f m, %.2f m by the one step)"), StepRms[0] / 100.0, StepRms[1] / 100.0), StepRms[0] <= 50.0);
	return true;
}

#endif
