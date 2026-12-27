// Slonk - automation tests for what comes up out of the ground: a world's hot springs and geysers (HotGround.h) and an icy
// moon's plumes (IcePlumes.h), without a world. Under "Slonk.Vents."; tools/run_tests.sh runs them headless.

#include "Async/ParallelFor.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "../HotGround.h"
#include "../IcePlumes.h"
#include "../LandLiquids.h"
#include "../LandModel.h"
#include "../PlanetBody.h"
#include "../PlanetCities.h"
#include "../PlanetTerrain.h"
#include "../PlanetTerrainComponent.h"
#include "../SpringsComponent.h"
#include "../WorldGenome.h"

#if WITH_DEV_AUTOMATION_TESTS

#ifndef SLONK_TEST_FLAGS
#define SLONK_TEST_FLAGS (EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
#endif

namespace
{
	FVector VentFib(int32 i, int32 N)
	{
		const double Z = 1.0 - 2.0 * (i + 0.5) / N, Rr = FMath::Sqrt(FMath::Max(1.0 - Z * Z, 0.0)), A = i * UE_DOUBLE_PI * (3.0 - FMath::Sqrt(5.0));
		return FVector(Rr * FMath::Cos(A), Rr * FMath::Sin(A), Z);
	}
	/** The hottest dry ground of some thousands of places. */
	FVector Hottest(const FPlanetTerrainParams& P)
	{
		FVector Best = FVector::ZAxisVector;
		double Most = -1.0;
		for (int32 i = 0; i < 6000; ++i)
		{
			const FVector D = VentFib(i, 6000);
			const double H = FLandLiquids::HeatAt(P, D);
			if (H > Most && !SlonkTerrain::SampleStructure(P, D, 2.0e5).bWater) { Most = H; Best = D; }
		}
		return Best;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkVentsSpringsTest, "Slonk.Vents.Springs", SLONK_TEST_FLAGS)
bool FSlonkVentsSpringsTest::RunTest(const FString& Parameters)
{
	// Where there are any: on worlds it rains water on, over rock; none on an airless moon, a Titan, an ice or a lava world.
	const FPlanetTerrainParams Earth = APlanetBody::ParamsForCheck(EPlanetArchetype::Terrestrial, 6371.0, 1);
	TestTrue(TEXT("an Earth has hot springs"), SlonkHot::HasSprings(Earth));
	TestTrue(TEXT("a desert world has"), SlonkHot::HasSprings(APlanetBody::ParamsForCheck(EPlanetArchetype::Desert, 6000.0, 3)));
	TestFalse(TEXT("none on the Moon"), SlonkHot::HasSprings(APlanetBody::ParamsForCheck(EPlanetArchetype::Moon, 1737.0, 1, (int32)EMoonKind::Rocky)));
	TestFalse(TEXT("none on an icy moon"), SlonkHot::HasSprings(APlanetBody::ParamsForCheck(EPlanetArchetype::Moon, 800.0, 1, (int32)EMoonKind::Icy)));
	TestFalse(TEXT("none on a Titan"), SlonkHot::HasSprings(APlanetBody::ParamsForCheck(EPlanetArchetype::Moon, 2575.0, 1, INDEX_NONE, true)));
	TestFalse(TEXT("none on a lava world"), SlonkHot::HasSprings(APlanetBody::ParamsForCheck(EPlanetArchetype::Lava, 5000.0, 1)));

	const FPlanetTerrainParams& P = Earth;
	const double R = P.RadiusCm;
	const FVector Hot = Hottest(P);
	TArray<FHotBasin> Basins;
	SlonkHot::BasinsAround(P, Hot, 6.0e6, Basins);
	TestTrue(TEXT("basins about the hottest ground"), Basins.Num() >= 20);
	int32 Wet = 0, Far = 0, Disorder = 0, Cold = 0;
	for (int32 b = 0; b < Basins.Num(); ++b)
	{
		Wet += SlonkTerrain::SampleStructure(P, Basins[b].Dir, 2.0e4).bWater ? 1 : 0;
		Far += FVector::Dist(Basins[b].Dir, Hot) * R > 6.0e6 ? 1 : 0;
		Disorder += b > 0 && FVector::DistSquared(Basins[b].Dir, Hot) < FVector::DistSquared(Basins[b - 1].Dir, Hot) ? 1 : 0;
		// (Up to a kilometre and a half from the site its heat was read at: still in the same field, but for its very edge.)
		Cold += FLandLiquids::HeatAt(P, Basins[b].Dir) <= 0.0 ? 1 : 0;
	}
	TestEqual(TEXT("none in the water"), Wet, 0);
	// Nor any with water where its ground is drawn (its stain would be drawn over it): a river, or a corner of a lake.
	{
		TArray<int32> Under; Under.SetNumZeroed(Basins.Num());
		ParallelFor(Basins.Num(), [&](int32 b)
		{
			const FVector Mid = Basins[b].Dir, E = FVector::CrossProduct(FMath::Abs(Mid.Z) < 0.9 ? FVector::ZAxisVector : FVector::XAxisVector, Mid).GetSafeNormal(), N = FVector::CrossProduct(Mid, E);
			for (int32 y = -12; y <= 12; ++y)
			{
				for (int32 x = -12; x <= 12; ++x)
				{
					if (x * x + y * y > 144) { continue; }
					const FPlanetTerrainSample S = SlonkTerrain::SampleStructure(P, (Mid + (E * x + N * y) * (1.25 / 12.0 * Basins[b].RadiusCm / R)).GetSafeNormal(), 1.0e3);
					Under[b] += S.bWater || FMath::Abs(S.RiverS) < 1.f ? 1 : 0;
				}
			}
		});
		int32 Over = 0;
		for (const int32 U : Under) { Over += U > 0 ? 1 : 0; }
		TestEqual(TEXT("none with water under its stain"), Over, 0);
	}
	TestEqual(TEXT("none past the reach"), Far, 0);
	TestEqual(TEXT("nearest first"), Disorder, 0);
	TestTrue(TEXT("hardly any on cold ground"), Cold * 20 <= Basins.Num());
	// The same whichever place asks, all worked out again: about the hottest ground, and along the edges the cube's faces meet at.
	{
		TArray<FVector> Places;
		for (int32 i = 0; i < 20; ++i) { Places.Add((Hot + VentFib(i, 20) * (2.0e6 / R)).GetSafeNormal()); }
		int32 Edges = 0;
		for (int32 F = 0; F < 6; ++F)
		{
			for (int32 i = 0; i < 400; ++i)
			{
				const FVector D = SlonkTerrain::CubeDir(F, 1.0, -1.0 + (i + 0.5) / 200.0);
				if (FLandLiquids::HeatAt(P, D) > 0.6 && Edges < 12) { Places.Add(D); ++Edges; }
			}
		}
		TestTrue(TEXT("hot ground by the cube's edges"), Edges >= 4);
		int32 Missing = 0, Asked = 0;
		for (const FVector& D : Places)
		{
			SlonkHot::Forget();
			TArray<FHotBasin> Wide, Near;
			SlonkHot::BasinsAround(P, D, 3.0e6, Wide);
			for (int32 k = 0; k < 3; ++k)
			{
				const FVector From = (D + VentFib(k * 3 + 1, 11) * (1.0e6 / R)).GetSafeNormal();
				SlonkHot::Forget();
				SlonkHot::BasinsAround(P, From, 1.6e6, Near);
				for (const FHotBasin& B : Wide)
				{
					if (FVector::Dist(B.Dir, From) * R > 1.5e6) { continue; }
					++Asked;
					Missing += Near.ContainsByPredicate([&B](const FHotBasin& N) { return N.Seed == B.Seed && N.Dir == B.Dir && N.RadiusCm == B.RadiusCm && N.GroundCm == B.GroundCm && N.Acid == B.Acid; }) ? 0 : 1;
				}
			}
		}
		AddInfo(FString::Printf(TEXT("%d basins asked for again from elsewhere, %d places on the cube's edges"), Asked, Edges));
		TestTrue(TEXT("basins asked for again from elsewhere"), Asked > 100);
		TestEqual(TEXT("the same ones"), Missing, 0);
	}
	int32 Vents = 0, Kinds[(int32)EVent::Count] = {}, Overlap = 0, InWater = 0, Tilted = 0, Odd = 0, NotBare = 0, Steamless = 0, Tall = 0;
	double Greatest = 0.0, Highest = 0.0;
	for (int32 b = 0; b < FMath::Min(Basins.Num(), 40); ++b)
	{
		TArray<FHotVent> V, Again;
		SlonkHot::VentsOf(P, Basins[b], V);
		SlonkHot::VentsOf(P, Basins[b], Again);
		Odd += V.Num() != Again.Num() ? 1 : 0;
		for (int32 i = 0; i < FMath::Min(V.Num(), Again.Num()); ++i) { Odd += V[i].Dir != Again[i].Dir || V[i].Kind != Again[i].Kind || V[i].RadiusCm != Again[i].RadiusCm ? 1 : 0; }
		SlonkHot::FHotSites Sites;
		SlonkHot::SitesAround(P, nullptr, Basins[b].Dir, 1.0e5, true, Sites);
		for (int32 i = 0; i < V.Num(); ++i)
		{
			const FHotVent& X = V[i];
			++Vents; ++Kinds[(int32)X.Kind];
			Greatest = FMath::Max(Greatest, X.RadiusCm); Highest = FMath::Max(Highest, X.HeightCm);
			for (int32 j = 0; j < i; ++j) { Overlap += FVector::Dist(X.Dir, V[j].Dir) * R < X.RadiusCm + V[j].RadiusCm ? 1 : 0; }
			InWater += SlonkTerrain::Sample(P, X.Dir, 100.0).bWater ? 1 : 0;
			if (X.Kind == EVent::Pool || X.Kind == EVent::Mud)
			{
				// (How far its water would stand out of the ground from one side of it to the other, by the land it is chosen on.)
				const FVector E = FVector::CrossProduct(FMath::Abs(X.Dir.Z) < 0.9 ? FVector::ZAxisVector : FVector::XAxisVector, X.Dir).GetSafeNormal(), N = FVector::CrossProduct(X.Dir, E);
				double Lo = 1.0e30, Hi = -1.0e30;
				for (const FVector& T : { E, -E, N, -N }) { const double H = SlonkTerrain::SampleStructure(P, (X.Dir + T * (X.RadiusCm / R)).GetSafeNormal(), 2.0e3).HeightCm; Lo = FMath::Min(Lo, H); Hi = FMath::Max(Hi, H); }
				Tilted += Hi - Lo > 400.0 ? 1 : 0;
			}
			if (X.Kind == EVent::Geyser) { Odd += X.PeriodS > 1.5 * X.EruptS && X.HeightCm >= 200.0 && X.EruptS > 5.0 ? 0 : 1; }
			NotBare += Sites.Bare(X.Dir, R, true) && Sites.Bare(X.Dir, R, false) ? 0 : 1;
			const UPlanetSpringsComponent::FSteam S = UPlanetSpringsComponent::SteamOf(X);
			Steamless += (X.Kind == EVent::Geyser || X.Kind == EVent::Steam) && S.Much <= 0.0 ? 1 : 0;
			// (A geyser's water stays inside the box its steam is drawn in.)
			Tall += X.Kind == EVent::Geyser && S.TallCm < 1.1 * X.HeightCm ? 1 : 0;
		}
	}
	AddInfo(FString::Printf(TEXT("%d basins, %d vents in 40 of them: %d pools, %d geysers, %d steam, %d mud; the greatest %.0f m across, the highest %.0f m"), Basins.Num(), Vents, Kinds[0], Kinds[1], Kinds[2], Kinds[3], Greatest / 50.0, Highest / 100.0));
	TestTrue(TEXT("pools, geysers and steam vents among them"), Kinds[(int32)EVent::Pool] > 50 && Kinds[(int32)EVent::Geyser] > 10 && Kinds[(int32)EVent::Steam] > 10);
	TestEqual(TEXT("none in another"), Overlap, 0);
	TestEqual(TEXT("none in the water"), InWater, 0);
	TestEqual(TEXT("no pool on a slope"), Tilted, 0);
	TestEqual(TEXT("the same each time, each geyser resting longer than it plays"), Odd, 0);
	TestEqual(TEXT("nothing grows or lies on one"), NotBare, 0);
	TestEqual(TEXT("steam over every geyser and steam vent"), Steamless, 0);
	TestEqual(TEXT("its box as high as a geyser throws its water"), Tall, 0);
	// Bare out to a basin's edge and no further: of places round it, those by its middle all, those past one and a half times its reach
	// none but where another's ground is.
	{
		int32 In = 0, OutOf = 0, Past = 0, Tried = 0, Scant = 0;
		for (int32 b = 0; b < FMath::Min(Basins.Num(), 20); ++b)
		{
			SlonkHot::FHotSites Sites;
			SlonkHot::SitesAround(P, nullptr, Basins[b].Dir, 1.0e6, true, Sites);
			const int32 Own = Sites.Basins.IndexOfByPredicate([&](const FHotBasin& B) { return B.Seed == Basins[b].Seed; });
			TArray<FHotVent> Its;
			SlonkHot::VentsOf(P, Basins[b], Its);
			Scant += Sites.Vents.ContainsByPredicate([](const TSharedPtr<const TArray<FHotVent>, ESPMode::ThreadSafe>& V) { return V->Num() < SlonkHot::LeastVents; }) ? 1 : 0;
			if (Its.Num() < SlonkHot::LeastVents) { TestTrue(TEXT("a basin with hardly a spring is left out"), Own == INDEX_NONE); continue; }
			if (!TestTrue(TEXT("a basin is among those about it"), Own != INDEX_NONE)) { continue; }
			const FVector E = FVector::CrossProduct(FMath::Abs(Basins[b].Dir.Z) < 0.9 ? FVector::ZAxisVector : FVector::XAxisVector, Basins[b].Dir).GetSafeNormal(), N = FVector::CrossProduct(Basins[b].Dir, E);
			for (int32 a = 0; a < 16; ++a)
			{
				const FVector Way = E * FMath::Cos(a * PI / 8.0) + N * FMath::Sin(a * PI / 8.0);
				auto At = [&](double F) { return (Basins[b].Dir + Way * (F * Basins[b].RadiusCm / R)).GetSafeNormal(); };
				++Tried;
				In += Sites.Bare(At(0.3), R, true) ? 1 : 0;
				const FVector D = At(1.6);
				bool bOther = false;
				for (const FHotBasin& O : Sites.Basins) { bOther |= O.Seed != Basins[b].Seed && FVector::Dist(O.Dir, D) * R < 1.4 * O.RadiusCm; }
				if (!bOther) { ++OutOf; Past += Sites.Bare(D, R, true) ? 1 : 0; }
			}
		}
		TestEqual(TEXT("none with hardly a spring is kept"), Scant, 0);
		TestTrue(TEXT("nothing grows about a basin's middle"), Tried > 100 && In == Tried);
		TestTrue(TEXT("and it grows as ever past its edge"), OutOf > 50 && Past == 0);
	}
	// None is kept where a people have built; and theirs is the only difference they make.
	{
		const FCivilization People = SlonkCivs::Colonists();
		SlonkHot::FHotSites All, Left;
		SlonkHot::SitesAround(P, nullptr, Hot, 4.0e6, false, All);
		SlonkHot::SitesAround(P, &People, Hot, 4.0e6, false, Left);
		TArray<FTownSite> Towns;
		SlonkCities::EnumerateTowns(P, People, Hot * R, 5.0e6, Towns, 4000);
		int32 On = 0, Lost = 0;
		for (const FHotBasin& B : All.Basins)
		{
			const bool bKept = Left.Basins.ContainsByPredicate([&B](const FHotBasin& O) { return O.Seed == B.Seed; });
			const bool bTown = Towns.ContainsByPredicate([&](const FTownSite& T) { return FVector::Dist(T.LocalCm, B.Dir * R) < T.RadiusCm + B.RadiusCm; });
			const bool bNear = Towns.ContainsByPredicate([&](const FTownSite& T) { return FVector::Dist(T.LocalCm, B.Dir * R) < 1.1 * T.RadiusCm + B.RadiusCm + 1.0e4; });
			On += bKept && bTown ? 1 : 0;
			Lost += !bKept && !bNear ? 1 : 0;
		}
		AddInfo(FString::Printf(TEXT("%d basins, %d of them where nobody has built (%d towns)"), All.Basins.Num(), Left.Basins.Num(), Towns.Num()));
		TestTrue(TEXT("some built over, some not"), Left.Basins.Num() > 0 && Left.Basins.Num() < All.Basins.Num());
		TestEqual(TEXT("none left under a town"), On, 0);
		TestEqual(TEXT("and none lost but to one"), Lost, 0);
	}
	// The chunks' own plants and rocks keep off them: with the springs' ground cut out of a living world's woods, near and far.
	{
		FScatterSettings Living;
		Living.Life = 1.f; Living.bCities = false;
		// (The same land with no springs, its rain not water, to see what they keep off.)
		FPlanetTerrainParams Dry = P;
		Dry.Solvent = (uint8)ESolvent::Ammonia;
		int32 Pieces = 0, Within = 0, OnSpring = 0, Else = 0;
		for (int32 b = 0; b < FMath::Min(Basins.Num(), 40); ++b)
		{
			SlonkHot::FHotSites Sites;
			SlonkHot::SitesAround(P, nullptr, Basins[b].Dir, 3.0e5, true, Sites);
			// (At its middle, and across its edge, where what stands about it begins.)
			const FVector East = FVector::CrossProduct(FMath::Abs(Basins[b].Dir.Z) < 0.9 ? FVector::ZAxisVector : FVector::XAxisVector, Basins[b].Dir).GetSafeNormal();
			for (int32 k = 0; k < 4; ++k)
			{
				const double EdgeCm = k == 3 ? 1.24e5 : 3.1e4;
				const int32 Depth = FMath::RoundToInt32(FMath::Log2(0.5 * UE_DOUBLE_PI * R / EdgeCm));
				int32 F = 0; int64 X = 0, Y = 0;
				if (!UPlanetTerrainComponent::ChunkAt((Basins[b].Dir + East * ((k == 1 ? 0.9 : k == 2 ? -0.9 : 0.0) * Basins[b].RadiusCm / R)).GetSafeNormal(), Depth, F, X, Y)) { continue; }
				TArray<FTransform> Xf[SlonkScatter::NumMeshes];
				TArray<double> Drawn[SlonkScatter::NumMeshes];
				UPlanetTerrainComponent::BuildChunkScatterForTest(P, Living, F, Depth, X, Y, 64, Xf, Drawn);
				TArray<FTransform> XfElse[SlonkScatter::NumMeshes];
				TArray<double> DrawnElse[SlonkScatter::NumMeshes];
				UPlanetTerrainComponent::BuildChunkScatterForTest(Dry, Living, F, Depth, X, Y, 64, XfElse, DrawnElse);
				for (int32 m = 0; m < SlonkScatter::NumMeshes; ++m) { for (const FTransform& T : XfElse[m]) { Else += Sites.Bare(T.GetLocation().GetSafeNormal(), R, SlonkScatter::IsPlant(m)) ? 1 : 0; } }
				for (int32 m = 0; m < SlonkScatter::NumMeshes; ++m)
				{
					for (const FTransform& T : Xf[m])
					{
						const FVector D = T.GetLocation().GetSafeNormal();
						++Pieces;
						Within += Sites.Bare(D, R, SlonkScatter::IsPlant(m)) ? 1 : 0;
						for (const TSharedPtr<const TArray<FHotVent>, ESPMode::ThreadSafe>& List : Sites.Vents) { for (const FHotVent& V : *List) { OnSpring += FVector::Dist(V.Dir, D) * R < V.RadiusCm ? 1 : 0; } }
					}
				}
			}
		}
		AddInfo(FString::Printf(TEXT("%d plants and rocks on the chunks over 40 basins, %d of them on their ground, %d in a spring; %d on it where there are no springs"), Pieces, Within, OnSpring, Else));
		TestTrue(TEXT("plants and rocks about the basins, and some that would stand on them"), Pieces > 300 && Else > 15);
		TestEqual(TEXT("none on their ground"), Within, 0);
		TestEqual(TEXT("none in a spring"), OnSpring, 0);
	}
	// A geyser plays for as much of the time as it should, never harder than its most, and rests.
	{
		FHotVent G;
		G.Kind = EVent::Geyser; G.PeriodS = 600.0; G.EruptS = 90.0; G.HeightCm = 2000.0; G.Seed = 12345u;
		int32 On = 0, Bad = 0;
		constexpr int32 N = 60000;
		for (int32 i = 0; i < N; ++i) { const double A = SlonkHot::PlaysAt(G, i * 0.1); On += A > 0.0 ? 1 : 0; Bad += A < 0.0 || A > 1.0 ? 1 : 0; }
		TestTrue(TEXT("a geyser plays for its share of the time"), FMath::Abs((double)On / N - 0.15) < 0.01);
		TestEqual(TEXT("and never harder than its most"), Bad, 0);
		G.Kind = EVent::Pool;
		TestTrue(TEXT("a pool never plays"), SlonkHot::PlaysAt(G, 10.0) == 0.0);
	}
	// The ground's decal reaches as far as the game makes it, and its steam is as wide as its box allows for.
	FString Script, Shader;
	FFileHelper::LoadFileToString(Script, *FPaths::Combine(FPaths::ProjectDir(), TEXT("../tools/planet_materials/hot_ground_material.py")));
	FFileHelper::LoadFileToString(Shader, *FPaths::Combine(FPaths::ProjectDir(), TEXT("Shaders/Plume.ush")));
	TestTrue(TEXT("ground and water each of their own material"), Script.Contains(TEXT("build_ground(\"M_HotSpring\", True)")) && Script.Contains(TEXT("build_ground(\"M_HotGround\", False)")) && Script.Contains(TEXT("DecalLifetimeOpacity")));
	TestTrue(TEXT("the ground's material has the span the game gives its decals"), Script.Contains(TEXT("SPAN = 2.8")) && Script.Contains(TEXT("Rd * 1.3 / SPAN")));
	TestTrue(TEXT("the steam is as wide as its boxes are made for"), Shader.Contains(TEXT("return R0 + 0.23 * H;")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkVentsWaterTest, "Slonk.Vents.Water", SLONK_TEST_FLAGS)
bool FSlonkVentsWaterTest::RunTest(const FString& Parameters)
{
	// On a land with rivers: no basin's stain, and no spring's apron, over a river, however narrow, or a lake. Looked for every 12 m.
	FPlanetTerrainParams P = APlanetBody::ParamsForCheck(EPlanetArchetype::Terrestrial, 6371.0, 1);
	{
		// (The rivers come of the wear.)
		const TSharedRef<FLandModel, ESPMode::ThreadSafe> M = SlonkLand::Build(P, 256);
		SlonkLand::Erode(*M, P);
		P.Land = M;
	}
	const double R = P.RadiusCm;
	SlonkHot::Forget();
	TArray<FHotBasin> All;
	for (int32 i = 0, Fields = 0; i < 20000 && Fields < 24; ++i)
	{
		const FVector D = VentFib((i * 7919) % 20000, 20000);
		if (FLandLiquids::HeatAt(P, D) < 0.5) { continue; }
		const FPlanetTerrainSample S = SlonkTerrain::SampleStructure(P, D, 4.0e5);
		if (S.bWater || FMath::Abs(S.RiverS) >= 1.0e4f) { continue; }
		++Fields;
		TArray<FHotBasin> Here;
		SlonkHot::BasinsAround(P, D, 4.0e6, Here);
		for (const FHotBasin& B : Here) { if (!All.ContainsByPredicate([&B](const FHotBasin& O) { return O.Seed == B.Seed; })) { All.Add(B); } }
	}
	TArray<int32> Under, By, Vents, VentsUnder;
	Under.SetNumZeroed(All.Num()); By.SetNumZeroed(All.Num()); Vents.SetNumZeroed(All.Num()); VentsUnder.SetNumZeroed(All.Num());
	ParallelFor(All.Num(), [&](int32 b)
	{
		auto Wet = [&](const FVector& Mid, double Reach, double Step)
		{
			const FVector E = FVector::CrossProduct(FMath::Abs(Mid.Z) < 0.9 ? FVector::ZAxisVector : FVector::XAxisVector, Mid).GetSafeNormal(), N = FVector::CrossProduct(Mid, E);
			for (double Y = -Reach; Y <= Reach; Y += Step)
			{
				for (double X = -Reach; X <= Reach; X += Step)
				{
					if (X * X + Y * Y > Reach * Reach) { continue; }
					const FPlanetTerrainSample S = SlonkTerrain::SampleStructure(P, (Mid + (E * X + N * Y) / R).GetSafeNormal(), 1.0e3);
					if (S.bWater || FMath::Abs(S.RiverS) < 1.f) { return true; }
				}
			}
			return false;
		};
		Under[b] = Wet(All[b].Dir, 1.25 * All[b].RadiusCm, 1.2e3) ? 1 : 0;
		By[b] = FMath::Abs(SlonkTerrain::SampleStructure(P, All[b].Dir, 1.5e5).RiverS) < 1.0e4f ? 1 : 0;
		TArray<FHotVent> V;
		SlonkHot::VentsOf(P, All[b], V);
		Vents[b] = V.Num();
		for (const FHotVent& X : V)
		{
			const double Reach = 2.3 * (X.Kind == EVent::Steam ? 2.6 * X.RadiusCm + 100.0 : X.RadiusCm);
			VentsUnder[b] += Wet(X.Dir, Reach, FMath::Max(0.1 * Reach, 200.0)) ? 1 : 0;
		}
	});
	int32 SumUnder = 0, SumBy = 0, SumVents = 0, SumVentsUnder = 0;
	for (int32 b = 0; b < All.Num(); ++b) { SumUnder += Under[b]; SumBy += By[b]; SumVents += Vents[b]; SumVentsUnder += VentsUnder[b]; }
	AddInfo(FString::Printf(TEXT("%d basins with %d springs, %d of the basins within some two km of a river"), All.Num(), SumVents, SumBy));
	TestTrue(TEXT("basins, and some by rivers"), All.Num() > 100 && SumBy > 20);
	TestEqual(TEXT("no basin's stain over water"), SumUnder, 0);
	TestEqual(TEXT("no spring's apron over it"), SumVentsUnder, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkVentsPlumesTest, "Slonk.Vents.Plumes", SLONK_TEST_FLAGS)
bool FSlonkVentsPlumesTest::RunTest(const FString& Parameters)
{
	// Which moons: some of the icy ones, and nothing that is not icy and airless. (One asked for, as every ringed giant's is, always:
	// below.)
	int32 Icy = 0, With = 0, Wrong = 0;
	for (int32 Seed = 1; Seed <= 400; ++Seed)
	{
		const FPlanetTerrainParams P = APlanetBody::ParamsForCheck(EPlanetArchetype::Moon, 700.0, Seed);
		const bool bIcy = P.Crust == (uint8)ECrust::Icy && P.bAirless;
		Icy += bIcy ? 1 : 0;
		With += bIcy && P.Plumes > 0.f ? 1 : 0;
		Wrong += !bIcy && P.Plumes > 0.f ? 1 : 0;
	}
	AddInfo(FString::Printf(TEXT("%d of 400 moons icy and without air, %d of those with plumes, %d others"), Icy, With, Wrong));
	TestTrue(TEXT("some two in five icy moons have plumes"), Icy > 60 && With > 0.25 * Icy && With < 0.55 * Icy);
	TestEqual(TEXT("no other moon has"), Wrong, 0);
	TestEqual(TEXT("nor a Titan"), APlanetBody::ParamsForCheck(EPlanetArchetype::Moon, 2575.0, 1, INDEX_NONE, true).Plumes, 0.f);

	for (const double Km : { 250.0, 800.0, 1561.0 })
	{
		const FPlanetTerrainParams P = APlanetBody::ParamsForCheck(EPlanetArchetype::Moon, Km, 3, (int32)EMoonKind::Icy);
		FPlanetTerrainParams Bare = P;
		Bare.Plumes = 0.f;
		TestTrue(FString::Printf(TEXT("%.0f km: an icy moon asked for has plumes"), Km), P.Plumes > 0.f);
		const FIceCracks C = SlonkPlumes::CracksOf(P);
		TestTrue(FString::Printf(TEXT("%.0f km: its cracks lie about a pole"), Km), FMath::Abs(C.Pole.Z) > 0.98 && FMath::IsNearlyZero(FVector::DotProduct(C.Pole, C.Along), 1.0e-6));
		// Along each, a trough with ridges beside it; and nothing of them on the other side of the moon, or without plumes.
		int32 Shallow = 0, Off = 0;
		for (int32 k = 0; k < FIceCracks::Num; ++k)
		{
			for (int32 i = -6; i <= 6; ++i)
			{
				const FVector D = SlonkPlumes::OnCrack(P, C, k, i / 10.0);
				const SlonkPlumes::FCut Cut = SlonkPlumes::CutAt(P, D, 0.0);
				Shallow += Cut.Cm < -0.6 * C.DepthCm && Cut.Crack > 0.9 && Cut.Young > 0.9 ? 0 : 1;
				Off += SlonkTerrain::SampleStructure(P, D, 5.0e3).Linea > 0.9f ? 0 : 1;
			}
		}
		TestEqual(FString::Printf(TEXT("%.0f km: the cracks are cut where they lie"), Km), Shallow, 0);
		TestEqual(FString::Printf(TEXT("%.0f km: and the ground has them there"), Km), Off, 0);
		int32 Elsewhere = 0, Changed = 0;
		for (int32 i = 0; i < 2000; ++i)
		{
			const FVector D = VentFib(i, 2000);
			if (FVector::DotProduct(D, C.Pole) > C.CosReach) { continue; }
			const SlonkPlumes::FCut Cut = SlonkPlumes::CutAt(P, D, 0.0);
			Elsewhere += Cut.Cm != 0.0 || Cut.Crack != 0.0 || Cut.Young != 0.0 ? 1 : 0;
			Changed += SlonkTerrain::SampleStructure(P, D, 2.0e4).HeightCm != SlonkTerrain::SampleStructure(Bare, D, 2.0e4).HeightCm ? 1 : 0;
		}
		TestEqual(FString::Printf(TEXT("%.0f km: nothing of them far off"), Km), Elsewhere, 0);
		TestEqual(FString::Printf(TEXT("%.0f km: and the land there as it was"), Km), Changed, 0);
		TestTrue(FString::Printf(TEXT("%.0f km: a land of its own to keep"), Km), SlonkLand::Fingerprint(P, 64) != SlonkLand::Fingerprint(Bare, 64));
		// The jets stand on them, near upright, no higher than they should, the strongest first; the same each time.
		const double G = 4.0 / 3.0 * PI * 6.674e-11 * 1900.0 * Km * 1000.0 * 100.0;
		TArray<FIceJet> Jets, Again;
		SlonkPlumes::JetsOf(P, G, Jets);
		SlonkPlumes::JetsOf(P, G, Again);
		int32 Astray = 0, Leaning = 0, TooHigh = 0, Disorder = 0;
		for (int32 i = 0; i < Jets.Num(); ++i)
		{
			Astray += SlonkPlumes::CutAt(P, Jets[i].Dir, 0.0).Crack > 0.5 ? 0 : 1;
			Leaning += FVector::DotProduct(Jets[i].Dir, Jets[i].Axis) > 0.93 ? 0 : 1;
			TooHigh += Jets[i].HeightCm <= 0.8 * P.RadiusCm && Jets[i].HeightCm >= 4.0e5 ? 0 : 1;
			Disorder += i > 0 && Jets[i].Strength > Jets[i - 1].Strength ? 1 : 0;
			Disorder += Jets[i].Dir != Again[i].Dir ? 1 : 0;
		}
		AddInfo(FString::Printf(TEXT("%.0f km: %d jets, the strongest %.0f km high; cracks %.0f km long, %.1f km wide, %.0f m deep"), Km, Jets.Num(), Jets.Num() ? Jets[0].HeightCm / 1.0e5 : 0.0, C.LengthCm / 1.0e5, 2.0 * C.WidthCm / 1.0e5, C.DepthCm / 100.0));
		TestTrue(FString::Printf(TEXT("%.0f km: jets along them"), Km), Jets.Num() >= 28 && Jets.Num() <= 52);
		TestEqual(FString::Printf(TEXT("%.0f km: each on a crack"), Km), Astray, 0);
		TestEqual(FString::Printf(TEXT("%.0f km: each near upright"), Km), Leaning, 0);
		TestEqual(FString::Printf(TEXT("%.0f km: none too high or too low"), Km), TooHigh, 0);
		TestEqual(FString::Printf(TEXT("%.0f km: the strongest first, the same each time"), Km), Disorder, 0);
		SlonkPlumes::JetsOf(Bare, G, Again);
		TestEqual(FString::Printf(TEXT("%.0f km: none without plumes"), Km), Again.Num(), 0);
	}
	double Lo = 2.0, Hi = 0.0;
	for (int32 i = 0; i < 1000; ++i) { const double B = SlonkPlumes::BreathAt(i * 500.0, 1.2e5); Lo = FMath::Min(Lo, B); Hi = FMath::Max(Hi, B); }
	TestTrue(TEXT("they come and go, never quite away"), Lo > 0.35 && Lo < 0.5 && Hi <= 1.0 && Hi > 0.95);
	return true;
}

#endif
