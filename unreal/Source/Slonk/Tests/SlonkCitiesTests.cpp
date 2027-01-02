// Slonk - automation tests for the peoples of the worlds (Civilization.h) and the settlements they build
// (PlanetCities.h, BuildingMeshes.h), without a world. Under "Slonk.Cities."; tools/run_tests.sh runs them headless.

#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Async/ParallelFor.h"
#include "Engine/StaticMesh.h"
#include "../Civilization.h"
#include "../PlanetBody.h"
#include "../PlanetCities.h"
#include "../ScatterSpot.h"
#include "../PlanetTerrain.h"
#include "../BuildingMeshes.h"
#include "../TownInstancesComponent.h"
#include "Engine/World.h"

#if WITH_DEV_AUTOMATION_TESTS

#ifndef SLONK_TEST_FLAGS
#define SLONK_TEST_FLAGS (EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
#endif

namespace
{
	FVector Fib(int32 i, int32 N)
	{
		const double Z = 1.0 - 2.0 * (i + 0.5) / N;
		const double Rr = FMath::Sqrt(FMath::Max(1.0 - Z * Z, 0.0));
		const double A = i * UE_DOUBLE_PI * (3.0 - FMath::Sqrt(5.0));
		return FVector(Rr * FMath::Cos(A), Rr * FMath::Sin(A), Z);
	}

	/** SlonkCities' roll of a point against a people's liking for cliffs: under it, a point they would sooner have
	 *  built into a cliff, where no ways of its own are laid. */
	float CliffRoll(uint32 Seed)
	{
		uint32 H = Seed ^ (0xC1u + 0x9e3779b9u + (Seed << 6) + (Seed >> 2));
		H = (H ^ (H >> 13)) * 0x5bd1e995u; H ^= H >> 15;
		return (H & 0xffffu) / 65535.f;
	}

	/** An Earth-like world and a desert one, as APlanetBody::MakeTerrainParams gives them. */
	FPlanetTerrainParams Earthish()
	{
		FPlanetTerrainParams P;
		P.Seed = FVector(3.1, 7.7, 1.3);
		P.RadiusCm = 6.371e8;
		P.ReliefCm = SlonkTerrain::ReliefForRadius(0.0016, P.RadiusCm);
		P.OceanDepthCm = SlonkTerrain::ReliefForRadius(0.0008, P.RadiusCm);
		P.Mountains = 0.6f; P.Canyons = 0.5f; P.Strata = 0.6f; P.Moisture = 0.55f;
		P.CanyonDepthCm = SlonkTerrain::ScaleWithWorld(1.6e5, P.RadiusCm);
		P.CanyonWidthCm = SlonkTerrain::ScaleWithWorld(1.6e6, P.RadiusCm);
		return P;
	}
	FPlanetTerrainParams Deserty()
	{
		FPlanetTerrainParams P = Earthish();
		P.ReliefCm = SlonkTerrain::ReliefForRadius(0.002, P.RadiusCm);
		P.SeaLevel = 0.05f; P.ContinentScale = 2.2f;
		P.Craters = 0.45f; P.CraterScale = 1.3f; P.Maria = 0.2f; P.IceCapStart = 0.92f;
		P.Mountains = 0.5f; P.Canyons = 0.9f; P.Strata = 0.9f; P.Moisture = 0.05f;
		P.CanyonDepthCm = SlonkTerrain::ScaleWithWorld(2.0e5, P.RadiusCm);
		P.CanyonWidthCm = SlonkTerrain::ScaleWithWorld(1.8e6, P.RadiusCm);
		P.SnowlineCm = 6.5e5;
		return P;
	}

	/** The first town of the kind asked for (on a cliff or on open ground) that a people builds near a run of
	 *  points over the globe. */
	bool FindTown(const FPlanetTerrainParams& P, const FCivilization& Civ, bool bCliff, FTownSite& Out, int32 Tries = 300)
	{
		for (int32 i = 0; i < Tries; ++i)
		{
			const FVector Dir = Fib(i * 7 + 3, Tries * 7);
			if (SlonkTerrain::SampleStructure(P, Dir, 2.0e5).bWater) { continue; }
			TArray<FTownSite> Towns;
			SlonkCities::EnumerateTowns(P, Civ, Dir * P.RadiusCm, 2.0e6, Towns, 12);
			for (const FTownSite& T : Towns) { if (T.bCliff == bCliff) { Out = T; return true; } }
		}
		return false;
	}

	/** The kinds a town's buildings come in. */
	TSet<EBuildingKind> KindsOf(const TArray<FTownBuilding>* ByKind)
	{
		TSet<EBuildingKind> K;
		for (int32 i = 0; i < (int32)EBuildingKind::Count; ++i) { if (ByKind[i].Num() > 0) { K.Add((EBuildingKind)i); } }
		return K;
	}
	/** The ground's shader (Streets.ush), its numbers written alike whether they are marked as floats (6.0f, as Metal wants some) or not. */
	FString StreetsShader()
	{
		FString Text, Out;
		FFileHelper::LoadFileToString(Text, *FPaths::Combine(FPaths::ProjectDir(), TEXT("Shaders/Streets.ush")));
		for (int32 i = 0; i < Text.Len(); ++i)
		{
			const bool bMark = Text[i] == TEXT('f') && i > 1 && (FChar::IsDigit(Text[i - 1]) || Text[i - 1] == TEXT('.')) && !(i + 1 < Text.Len() && (FChar::IsAlnum(Text[i + 1]) || Text[i + 1] == TEXT('_')));
			if (!bMark) { Out.AppendChar(Text[i]); }
		}
		return Out;
	}

	FString KindList(const TSet<EBuildingKind>& K)
	{
		TArray<FString> S;
		for (EBuildingKind Kind : K) { S.Add(SlonkBuildings::KindName(Kind)); }
		S.Sort();
		return FString::Join(S, TEXT(", "));
	}

	/**
	 * The buildings of some towns as the tests see them, from their transforms alone: each one's centre, axes (its
	 * +Y the back), half-sizes, and foot and top (cm above the sea-level sphere), and which town it is of; hashed by
	 * 100 m cells to find the ones near each other.
	 */
	struct FBuilt
	{
		struct FB { EBuildingKind Kind; FVector C, X, Y, Up; double Hw, Hd, Foot, Top; int32 Town; };
		TArray<FB> All;
		TMap<FIntVector, TArray<int32>> Cells;
		double R = 0.0;
		explicit FBuilt(double InR) : R(InR) {}
		void Add(const TArray<FTownBuilding>* ByKind, int32 Town)
		{
			for (int32 k = 0; k < (int32)EBuildingKind::Count; ++k)
			{
				for (const FTransform& Xf : ByKind[k])
				{
					const FVector C = Xf.GetLocation(), S = Xf.GetScale3D();
					const double Mid = C.Size() - R;
					const int32 Id = All.Add({ (EBuildingKind)k, C, Xf.GetRotation().GetAxisX(), Xf.GetRotation().GetAxisY(), C.GetSafeNormal(), S.X * 50.0, S.Y * 50.0, Mid - S.Z * 50.0, Mid + S.Z * 50.0, Town });
					Cells.FindOrAdd(CellOf(C)).Add(Id);
				}
			}
		}
		/** The 100 m cell of the ground it stands on: a tower's middle may be further than that over the footing under it. */
		FIntVector CellOf(const FVector& C) const { return Cell(C.GetSafeNormal() * R); }
		static FIntVector Cell(const FVector& C) { return FIntVector(FMath::FloorToInt(C.X / 10000.0), FMath::FloorToInt(C.Y / 10000.0), FMath::FloorToInt(C.Z / 10000.0)); }
		template <typename F> void ForNear(int32 i, F&& Fn) const
		{
			const FIntVector C0 = CellOf(All[i].C);
			for (int32 Dz = -1; Dz <= 1; ++Dz) for (int32 Dy = -1; Dy <= 1; ++Dy) for (int32 Dx = -1; Dx <= 1; ++Dx)
			{
				if (const TArray<int32>* L = Cells.Find(C0 + FIntVector(Dx, Dy, Dz))) { for (const int32 j : *L) { if (j != i) { Fn(j); } } }
			}
		}
		/** A point of the plane at A, in A's footprint axes. */
		static FVector2D InPlane(const FB& A, const FVector& V) { const FVector Vp = V - A.Up * FVector::DotProduct(V, A.Up); return FVector2D(FVector::DotProduct(Vp, A.X), FVector::DotProduct(Vp, A.Y)); }
		/** Two footprints overlap by more than Slack cm (separating axes, in the plane at A). */
		static bool Overlap(const FB& A, const FB& B, double Slack)
		{
			const FVector2D D = InPlane(A, B.C - A.C), Bx = InPlane(A, B.X).GetSafeNormal(), By = InPlane(A, B.Y).GetSafeNormal();
			for (const FVector2D& L : { FVector2D(1.0, 0.0), FVector2D(0.0, 1.0), Bx, By })
			{
				const double Ra = A.Hw * FMath::Abs(L.X) + A.Hd * FMath::Abs(L.Y);
				const double Rb = B.Hw * FMath::Abs(FVector2D::DotProduct(Bx, L)) + B.Hd * FMath::Abs(FVector2D::DotProduct(By, L));
				if (FMath::Abs(FVector2D::DotProduct(D, L)) >= Ra + Rb - Slack) { return false; }
			}
			return true;
		}
		/** A standing on B: its foot at B's top and its centre over B's footprint (a house on its footing, a storey on the
		 *  one below). */
		static bool StandsOn(const FB& A, const FB& B)
		{
			if (FMath::Abs(B.Top - A.Foot) > 150.0) { return false; }
			const FVector2D D = InPlane(B, A.C - B.C);
			return FMath::Abs(D.X) <= B.Hw && FMath::Abs(D.Y) <= B.Hd;
		}
		bool OnAnother(int32 i) const
		{
			bool bOn = false;
			ForNear(i, [&](int32 j) { bOn = bOn || StandsOn(All[i], All[j]); });
			return bOn;
		}
		/** A base corner's direction: Sx, Sy -1 or 1 (Sy 1 the back). */
		FVector Corner(int32 i, double Sx, double Sy) const { const FB& B = All[i]; return (B.C + B.X * (Sx * B.Hw) + B.Y * (Sy * B.Hd)).GetSafeNormal(); }
		/** Pairs whose footprints overlap by more than half a metre at heights that overlap too (a footing and the house on
		 *  it, a storey on the one below, aside): within a town and across towns, or across towns only. */
		int32 Overlaps(bool bAcrossOnly) const
		{
			int32 N = 0;
			for (int32 i = 0; i < All.Num(); ++i)
			{
				ForNear(i, [&](int32 j)
				{
					const FB& A = All[i]; const FB& B = All[j];
					if (j < i || (bAcrossOnly && A.Town == B.Town)) { return; }
					if (A.Top < B.Foot + 150.0 || B.Top < A.Foot + 150.0) { return; }
					N += Overlap(A, B, 50.0) ? 1 : 0;
				});
			}
			return N;
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkCitiesPeoplesTest, "Slonk.Cities.Peoples", SLONK_TEST_FLAGS)
bool FSlonkCitiesPeoplesTest::RunTest(const FString& Parameters)
{
	// Who lives where. An Earth-like world the style lit keeps an electric people (industrial or later, its ground
	// aglow); one it left dark is home to a people before electricity about half the time, its ground lit only dimly
	// by their fires; a desert about two in five, mostly early and mostly cliff dwellers; the dead worlds nobody. Only
	// a modern or later people grows its buildings, and a grown or early people lays no street grid; the Federation's
	// colonists build on the open land of their grid, never into a cliff. The same seed is the same people.
	int32 LitBad = 0, DarkPeople = 0, DarkBad = 0, Desert = 0, DesertCliff = 0, Dead = 0, OrganicBad = 0, GridBad = 0;
	const int32 N = 2000;
	for (int32 i = 0; i < N; ++i)
	{
		const uint32 H = (uint32)i * 2654435761u;
		const FCivilization Lit = SlonkCivs::Natives(EPlanetArchetype::Terrestrial, H, true);
		LitBad += !Lit.bInhabited || Lit.Age < ETechAge::Industrial || Lit.GroundLights <= 0.f ? 1 : 0;
		const FCivilization Dark = SlonkCivs::Natives(EPlanetArchetype::Terrestrial, H, false);
		if (Dark.bInhabited) { ++DarkPeople; DarkBad += Dark.Age > ETechAge::Iron || Dark.GroundLights <= 0.f || Dark.GroundLights >= 2.f || Dark.StreetGrid > 0.f ? 1 : 0; }
		const FCivilization Des = SlonkCivs::Natives(EPlanetArchetype::Desert, H, false);
		if (Des.bInhabited) { ++Desert; DesertCliff += Des.CliffAffinity >= 0.5f ? 1 : 0; }
		for (const EPlanetArchetype K : { EPlanetArchetype::Lava, EPlanetArchetype::Mars, EPlanetArchetype::Moon, EPlanetArchetype::GasGiant, EPlanetArchetype::Venus })
		{
			Dead += SlonkCivs::Natives(K, H, true).bInhabited ? 1 : 0;
		}
		for (const FCivilization* C : { &Lit, &Dark, &Des })
		{
			if (!C->bInhabited) { continue; }
			OrganicBad += C->IsOrganic() && C->Age < ETechAge::Modern ? 1 : 0;
			GridBad += (C->IsOrganic() || C->Age <= ETechAge::Iron) && C->StreetGrid > 0.f ? 1 : 0;
		}
	}
	AddInfo(FString::Printf(TEXT("of %d seeds: dark Earth-like worlds with a people %d, deserts with one %d (%d of them cliff dwellers)"), N, DarkPeople, Desert, DesertCliff));
	TestEqual(TEXT("a lit Earth-like world has an electric people, its ground aglow"), LitBad, 0);
	TestTrue(TEXT("about half the dark Earth-like worlds have a people"), DarkPeople > N * 0.42 && DarkPeople < N * 0.58);
	TestEqual(TEXT("and none of them electric: lit by their fires, dimly, with no paved streets"), DarkBad, 0);
	TestTrue(TEXT("about two deserts in five have a people"), Desert > N * 0.33 && Desert < N * 0.47);
	TestTrue(TEXT("most of them cliff dwellers"), DesertCliff * 3 > Desert * 2);
	TestEqual(TEXT("the dead worlds have nobody"), Dead, 0);
	TestEqual(TEXT("only a modern or later people grows its buildings"), OrganicBad, 0);
	TestEqual(TEXT("no grid under a grown or an early people's towns"), GridBad, 0);
	TestEqual(TEXT("the colonists build into no cliff"), SlonkCivs::Colonists().CliffAffinity, 0.f);
	const FCivilization A = SlonkCivs::Natives(EPlanetArchetype::Desert, 12345u, false), B = SlonkCivs::Natives(EPlanetArchetype::Desert, 12345u, false);
	TestTrue(TEXT("the same seed is the same people"), A.bInhabited == B.bInhabited && A.Age == B.Age && A.Organic == B.Organic && A.CliffAffinity == B.CliffAffinity);
	TestFalse(TEXT("a people describes itself"), SlonkCivs::Make(ETechAge::Iron, 0.f, 0.9f, true).Describe().IsEmpty());
	return true;
}

// A people is as strange as its world and no stranger: none of it at strangeness 0, more the further out, every way of building and
// figure of town among them, their sizes on both sides of ours and within half to three times it.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkCitiesAliensTest, "Slonk.Cities.Aliens", SLONK_TEST_FLAGS)
bool FSlonkCitiesAliensTest::RunTest(const FString& Parameters)
{
	const auto Same = [](const FCivilization& A, const FCivilization& B)
	{
		return A.bInhabited == B.bInhabited && A.Age == B.Age && A.Organic == B.Organic && A.CliffAffinity == B.CliffAffinity && A.Density == B.Density && A.WetMin == B.WetMin && A.GroundLights == B.GroundLights
			&& A.StreetGrid == B.StreetGrid && A.LightColor == B.LightColor && A.ToneA == B.ToneA && A.ToneB == B.ToneB && A.WindowLit == B.WindowLit && A.WindowGlow == B.WindowGlow && A.Species == B.Species;
	};
	const auto Plain = [](const FCivilization& C) { return C.Massing == EMassing::Plain && C.Figure == ETownFigure::Square && C.BodyScale == 1.f; };
	double Before = -1.0;
	for (const float S : { 0.f, 0.3f, 0.6f, 1.f })
	{
		int32 Peoples = 0, Odd = 0, Small = 0, Great = 0, Mass[4] = {}, Fig[3] = {};
		float Lo = 9.f, Hi = 0.f;
		for (uint32 H = 1; H <= 4000; ++H)
		{
			const FCivilization Own = SlonkCivs::Natives(EPlanetArchetype::Terrestrial, H * 7919u, H % 2 == 0);
			FCivilization C = Own;
			SlonkCivs::Alienate(C, S, H * 7919u);
			if (!Same(C, Own)) { AddError(FString::Printf(TEXT("seed %u at %.1f: something but its way of building, its figure or its size changed"), H, S)); return false; }
			if (!C.bInhabited) { if (!Plain(C) || !C.Species.IsEmpty()) { AddError(TEXT("nobody, and yet strange")); return false; } continue; }
			++Peoples;
			if (C.Species.Len() < 3) { AddError(FString::Printf(TEXT("seed %u: a people without a name"), H)); return false; }
			if (C.StreetGrid <= 0.f && (C.Massing != EMassing::Plain || C.Figure != ETownFigure::Square)) { AddError(FString::Printf(TEXT("seed %u: villagers with an alien city"), H)); return false; }
			Odd += Plain(C) ? 0 : 1; ++Mass[(int32)C.Massing]; ++Fig[(int32)C.Figure];
			Small += C.BodyScale < 1.f ? 1 : 0; Great += C.BodyScale > 1.f ? 1 : 0;
			Lo = FMath::Min(Lo, C.BodyScale); Hi = FMath::Max(Hi, C.BodyScale);
			TestFalse(TEXT("a people describes itself"), C.Describe().IsEmpty());
		}
		const double Share = (double)Odd / FMath::Max(Peoples, 1);
		AddInfo(FString::Printf(TEXT("strangeness %.1f: %.0f%% of %d peoples strange; stacked %d, hanging %d, buried %d; hexagons %d, rings %d; %d smaller than us, %d greater, %.2f to %.2f times our height"),
			S, 100.0 * Share, Peoples, Mass[1], Mass[2], Mass[3], Fig[1], Fig[2], Small, Great, Lo, Hi));
		if (S == 0.f) { TestEqual(TEXT("nobody is strange at strangeness 0"), Odd, 0); }
		TestTrue(FString::Printf(TEXT("stranger further out (%.2f after %.2f)"), Share, Before), Share > Before);
		Before = Share;
		if (S == 1.f)
		{
			for (int32 k = 0; k < 4; ++k) { TestTrue(FString::Printf(TEXT("massing %d among the furthest (%d)"), k, Mass[k]), Mass[k] * 20 > Peoples); }
			for (int32 k = 0; k < 3; ++k) { TestTrue(FString::Printf(TEXT("figure %d among the furthest (%d)"), k, Fig[k]), Fig[k] * 20 > Peoples); }
			TestTrue(TEXT("no smaller than half our height, no greater than three times it"), Lo >= 0.5f && Hi <= 3.f);
			TestTrue(TEXT("and near both among four thousand"), Lo < 0.55f && Hi > 2.7f);
		}
	}
	FCivilization Settlers = SlonkCivs::Colonists();
	SlonkCivs::Alienate(Settlers, 1.f, 42u);
	TestTrue(TEXT("the Federation builds as it does at home"), Plain(Settlers) && Settlers.Species.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkCitiesShapesTest, "Slonk.Cities.Shapes", SLONK_TEST_FLAGS)
bool FSlonkCitiesShapesTest::RunTest(const FString& Parameters)
{
	// Every building shape builds, and fills the unit box the town builder scales (a metre each way, its base at
	// the bottom), so a building's size is its instance scale and it stands on its lot. Each is a closed solid with
	// every face wound outward and shaded as it faces (a positive volume; each face's normal agreeing with its
	// corners'), and has collision of its own shape (a fire none).
	for (int32 i = 0; i < (int32)EBuildingKind::Count; ++i)
	{
		const EBuildingKind K = (EBuildingKind)i;
		const TCHAR* Name = SlonkBuildings::KindName(K);
		UStaticMesh* M = SlonkBuildings::GetMesh(K);
		if (!TestNotNull(FString::Printf(TEXT("%s builds"), Name), M)) { continue; }
		const FBox B = M->GetBoundingBox();
		const FVector Ext = B.GetSize();
		double Volume = 0.0, Facing = 0.0;
		int32 Parts = 0;
		SlonkBuildings::ShapeStats(K, Volume, Facing, Parts);
		AddInfo(FString::Printf(TEXT("%s: %.0f x %.0f x %.0f cm, base at %.0f; %.2f m3, worst facing %.2f, %d collision parts"), Name, Ext.X, Ext.Y, Ext.Z, B.Min.Z, Volume, Facing, Parts));
		TestTrue(FString::Printf(TEXT("%s stays in the unit box"), Name), B.Min.X >= -50.5 && B.Max.X <= 50.5 && B.Min.Y >= -50.5 && B.Max.Y <= 50.5 && B.Min.Z >= -50.5 && B.Max.Z <= 50.5);
		TestTrue(FString::Printf(TEXT("%s stands on the box's floor and reaches most of its height"), Name), FMath::IsNearlyEqual(B.Min.Z, -50.0, 1.0) && B.Max.Z > 40.0);
		TestTrue(FString::Printf(TEXT("%s is wound outward (a positive volume, under the box's)"), Name), Volume > 0.01 && Volume <= 1.2);
		TestTrue(FString::Printf(TEXT("%s shades each face as it faces"), Name), Facing > 0.0);
		TestTrue(FString::Printf(TEXT("%s has collision of its own shape"), Name), K == EBuildingKind::Fire ? Parts == 0 : Parts > 0);
		TestTrue(FString::Printf(TEXT("%s has its walls where their windows are laid"), Name), SlonkBuildings::WorstWallSpan(K) < 0.002);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkCitiesTownsByAgeTest, "Slonk.Cities.TownsByAge", SLONK_TEST_FLAGS)
bool FSlonkCitiesTownsByAgeTest::RunTest(const FString& Parameters)
{
	// Each people builds its own: huts round their fires for the stone age; houses, a hut or two, fires and a round
	// keep for the iron age; brick, halls and works for the industrial; blocks, towers and houses for the modern;
	// spires and domes for the starfaring; pods, domes and bulb towers for a grown people. A built people's buildings
	// on a slope stand on footings. Every building stands on its ground: no corner of it hangs over the ground below
	// (sampled at each corner, not where the builder looked), unless it stands on its footing; and no two of them
	// stand in each other, in a town or across towns.
	const FPlanetTerrainParams P = Earthish();
	struct FCase { const TCHAR* Name; FCivilization Civ; TArray<EBuildingKind> Allowed; TArray<EBuildingKind> Some; };
	const TArray<FCase> Cases = {
		{ TEXT("stone"), SlonkCivs::Make(ETechAge::Stone, 0.f, 0.f, false), { EBuildingKind::Hut, EBuildingKind::Fire }, { EBuildingKind::Hut, EBuildingKind::Fire } },
		{ TEXT("iron"), SlonkCivs::Make(ETechAge::Iron, 0.f, 0.f, false), { EBuildingKind::House, EBuildingKind::Hut, EBuildingKind::RoundTower, EBuildingKind::Fire, EBuildingKind::Footing }, { EBuildingKind::House, EBuildingKind::Fire } },
		{ TEXT("industrial"), SlonkCivs::Make(ETechAge::Industrial, 0.f, 0.f, false), { EBuildingKind::Block, EBuildingKind::House, EBuildingKind::Gable, EBuildingKind::Hip, EBuildingKind::Terrace, EBuildingKind::Court, EBuildingKind::LBlock, EBuildingKind::Works, EBuildingKind::Footing }, { EBuildingKind::Works, EBuildingKind::Terrace } },
		{ TEXT("modern"), SlonkCivs::Make(ETechAge::Modern, 0.f, 0.f, false), { EBuildingKind::Block, EBuildingKind::Tower, EBuildingKind::Podium, EBuildingKind::Stepped, EBuildingKind::Round, EBuildingKind::Slab, EBuildingKind::Court, EBuildingKind::LBlock, EBuildingKind::House, EBuildingKind::Gable, EBuildingKind::Hip, EBuildingKind::Terrace, EBuildingKind::Pad, EBuildingKind::Footing }, { EBuildingKind::Block, EBuildingKind::House, EBuildingKind::Terrace } },
		{ TEXT("starfaring"), SlonkCivs::Make(ETechAge::Starfaring, 0.f, 0.f, false), { EBuildingKind::Block, EBuildingKind::Tower, EBuildingKind::Podium, EBuildingKind::Round, EBuildingKind::Court, EBuildingKind::LBlock, EBuildingKind::Spire, EBuildingKind::Twist, EBuildingKind::Needle, EBuildingKind::Garden, EBuildingKind::Dome, EBuildingKind::Pad, EBuildingKind::Footing }, { EBuildingKind::Dome, EBuildingKind::Garden } },
		{ TEXT("grown"), SlonkCivs::Make(ETechAge::Starfaring, 1.f, 0.f, false), { EBuildingKind::Pod, EBuildingKind::Dome, EBuildingKind::BulbTower }, { EBuildingKind::Pod, EBuildingKind::BulbTower } },
	};
	for (const FCase& C : Cases)
	{
		// All the towns round a few places, so the rarer kinds turn up and neighbours meet.
		TArray<FTownBuilding> ByKind[(int32)EBuildingKind::Count];
		FBuilt Built(P.RadiusCm);
		TSet<uint32> Seen;
		int32 Towns = 0;
		for (int32 i = 0; i < 120 && Towns < 10; ++i)
		{
			const FVector Dir = Fib(i * 11 + 5, 1320);
			if (SlonkTerrain::SampleStructure(P, Dir, 2.0e5).bWater) { continue; }
			TArray<FTownSite> Sites;
			SlonkCities::EnumerateTowns(P, C.Civ, Dir * P.RadiusCm, 6.0e5, Sites, 8);
			for (const FTownSite& T : Sites)
			{
				if (T.bCliff || Seen.Contains(T.Seed) || Towns >= 10) { continue; }
				Seen.Add(T.Seed);
				TArray<FTownBuilding> One[(int32)EBuildingKind::Count];
				SlonkCities::BuildTown(P, C.Civ, T, One, 2500);
				for (int32 k = 0; k < (int32)EBuildingKind::Count; ++k) { ByKind[k].Append(One[k]); }
				Built.Add(One, Towns);
				++Towns;
			}
		}
		const TSet<EBuildingKind> Kinds = KindsOf(ByKind);
		int32 Corners = 0, Hang = 0, OnFooting = 0;
		for (int32 i = 0; i < Built.All.Num(); ++i)
		{
			if (Built.OnAnother(i)) { ++OnFooting; continue; }
			for (const double Sx : { -1.0, 1.0 }) for (const double Sy : { -1.0, 1.0 })
			{
				++Corners;
				Hang += Built.All[i].Foot > SlonkTerrain::Sample(P, Built.Corner(i, Sx, Sy), 400.0).HeightCm + 150.0 ? 1 : 0;
			}
		}
		const int32 Overlaps = Built.Overlaps(false);
		AddInfo(FString::Printf(TEXT("%s: %d towns, %d buildings: %s; %d on footings; %d of %d corners hang over the ground; %d pairs stand in each other"),
			C.Name, Towns, Built.All.Num(), *KindList(Kinds), OnFooting, Hang, Corners, Overlaps));
		TestTrue(FString::Printf(TEXT("the %s people build towns"), C.Name), Built.All.Num() > 20);
		for (EBuildingKind K : Kinds) { TestTrue(FString::Printf(TEXT("the %s people build no %s"), C.Name, SlonkBuildings::KindName(K)), C.Allowed.Contains(K)); }
		for (EBuildingKind K : C.Some) { TestTrue(FString::Printf(TEXT("the %s people build %s"), C.Name, SlonkBuildings::KindName(K)), Kinds.Contains(K)); }
		TestTrue(FString::Printf(TEXT("every %s building stands on its ground (no more than one corner in a hundred hangs 1.5 m over it)"), C.Name), Hang * 100 <= Corners);
		TestEqual(FString::Printf(TEXT("no two %s buildings stand in each other"), C.Name), Overlaps, 0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkCitiesStreetsTest, "Slonk.Cities.Streets", SLONK_TEST_FLAGS)
bool FSlonkCitiesStreetsTest::RunTest(const FString& Parameters)
{
	// A grid town's buildings stand along its streets and none in them: no corner of one, nor the middle of a side, over the
	// pavement, but the landing pad's at its heart; and most of them within a garden's depth of one. In the middle of the
	// fullest city of a few (another may lie on a hillside) most of the ground five to ten metres in from a street is under one.
	// A people twice our size have the same on streets twice as wide; one of half our size, on streets of ours.
	const FPlanetTerrainParams P = Earthish();
	struct FWho { ETechAge Age; float Body; };
	for (const FWho& Who : { FWho{ ETechAge::Industrial, 1.f }, FWho{ ETechAge::Modern, 1.f }, FWho{ ETechAge::Starfaring, 1.f }, FWho{ ETechAge::Modern, 2.f }, FWho{ ETechAge::Modern, 0.5f } })
	{
		const ETechAge Age = Who.Age;
		FCivilization Civ = SlonkCivs::Make(Age, 0.f, 0.f, false);
		Civ.BodyScale = Who.Body;
		const double Scale = SlonkCities::PlanScale(Civ);
		int32 Towns = 0, All = 0, In = 0, Near = 0;
		double Worst = 0.0, Fullest = 0.0;
		uint32 Print = 0;		// of every building's kind, place and size, to the centimetre: to tell whether a change moved any
		TSet<uint32> Seen;
		for (int32 i = 0; i < 120 && Towns < 6; ++i)
		{
			const FVector Dir = Fib(i * 11 + 5, 1320);
			if (SlonkTerrain::SampleStructure(P, Dir, 2.0e5).bWater) { continue; }
			TArray<FTownSite> Sites;
			SlonkCities::EnumerateTowns(P, Civ, Dir * P.RadiusCm, 6.0e5, Sites, 4);
			for (const FTownSite& T : Sites)
			{
				if (T.bCliff || Seen.Contains(T.Seed) || Towns >= 6) { continue; }
				Seen.Add(T.Seed);
				++Towns;
				TArray<FTownBuilding> One[(int32)EBuildingKind::Count];
				SlonkCities::BuildTown(P, Civ, T, One, 2500);
				for (int32 k = 0; k < (int32)EBuildingKind::Count; ++k)
				{
					for (const FTownBuilding& B : One[k])
					{
						const FVector L = B.GetLocation(), S = B.GetScale3D() * 100.0;
						const int64 V[7] = { k, FMath::RoundToInt64(L.X), FMath::RoundToInt64(L.Y), FMath::RoundToInt64(L.Z), FMath::RoundToInt64(S.X), FMath::RoundToInt64(S.Y), FMath::RoundToInt64(S.Z) };
						Print = FCrc::MemCrc32(V, sizeof(V), Print);
					}
				}
				One[(int32)EBuildingKind::Pad].Reset();
				// (What a building stands on is under it, and may reach a little out from it.)
				One[(int32)EBuildingKind::Footing].Reset();
				FBuilt Built(P.RadiusCm);
				Built.Add(One, 0);
				for (int32 b = 0; b < Built.All.Num(); ++b)
				{
					double Least = 1.0e30;
					for (int32 k = 0; k < 9; ++k) { Least = FMath::Min(Least, SlonkCities::OffStreetCm(P, T, Built.Corner(b, k % 3 - 1.0, k / 3 - 1.0), Scale)); }
					++All;
					// (A corner is taken in the plane of the ground there, the lot in the town's: a hand's breadth between them.)
					In += Least < -15.0 ? 1 : 0;
					Near += Least < 1200.0 * Scale ? 1 : 0;
					Worst = FMath::Min(Worst, Least);
				}
				if (!T.bCity) { continue; }
				const FVector E = FVector::CrossProduct(FVector::ZAxisVector, T.Dir).GetSafeNormal(), N = FVector::CrossProduct(T.Dir, E);
				int32 Asked = 0, Under = 0;
				for (int32 k = 0; k < 1500; ++k)
				{
					// (Beyond the pad's square, and within the middle fifth.)
					const double A = 2.399963 * k, D = FMath::Lerp(11000.0 * Scale, FMath::Max(0.2 * T.RadiusCm, 14000.0 * Scale), FMath::Sqrt((k + 0.5) / 1500.0));
					const FVector At = (T.LocalCm + (E * FMath::Cos(A) + N * FMath::Sin(A)) * D).GetSafeNormal();
					const double Off = SlonkCities::OffStreetCm(P, T, At, Scale);
					if (Off < 500.0 * Scale || Off > 1000.0 * Scale) { continue; }
					++Asked;
					for (const FBuilt::FB& B : Built.All)
					{
						const FVector2D In2 = FBuilt::InPlane(B, At * P.RadiusCm - B.Up * P.RadiusCm);
						if (FMath::Abs(In2.X) < B.Hw && FMath::Abs(In2.Y) < B.Hd) { ++Under; break; }
					}
				}
				Fullest = FMath::Max(Fullest, (double)Under / FMath::Max(Asked, 1));
			}
		}
		AddInfo(FString::Printf(TEXT("%s, %.1f times our size: %d buildings in %d towns, %d in a street (%.2f m at the worst), %.0f%% within a garden of one; in the middle of the fullest city %.0f%% of the ground along them built on; print %08x"),
			Age == ETechAge::Industrial ? TEXT("industrial") : (Age == ETechAge::Modern ? TEXT("modern") : TEXT("starfaring")), Who.Body, All, Towns, In, -Worst / 100.0, 100.0 * Near / FMath::Max(All, 1), 100.0 * Fullest, Print));
		TestTrue(TEXT("towns to look at"), All > (Who.Body > 1.f ? 150 : 500));
#if PLATFORM_WINDOWS
		// Our own cities stand where they stood, building for building. (Of a change meant to move them, these are the new prints: last
		// when the ranges came to stand in crags and the slopes in shelves, 2027-01-01, which moved the ground under them and left as
		// many buildings in each.)
		if (Who.Body <= 1.f)
		{
			const uint32 Stood = Age == ETechAge::Industrial ? 0xde231326u : (Age == ETechAge::Modern ? 0xb565d021u : 0x13db9154u);
			TestTrue(FString::Printf(TEXT("no building moved (print %08x, it was %08x)"), Print, Stood), Print == Stood);
		}
#endif
		TestEqual(TEXT("no building stands in a street"), In, 0);
		TestTrue(TEXT("most stand along one"), Near * 10 > All * 6);
		TestTrue(TEXT("the middle of a city is built up along its streets"), Fullest > 0.5);
	}

	// And the ground is paved by the same plan, number for number.
	const FString Streets = StreetsShader();
	FString Ground;
	FFileHelper::LoadFileToString(Ground, *FPaths::Combine(FPaths::ProjectDir(), TEXT("../tools/planet_materials/terrain_material.py")));
	for (const TCHAR* Line : { TEXT("SLONK_ST_FRONT = 650.0;"), TEXT("Edge = 0.5 * Pitch + 300.0;"), TEXT("Turn = float2(5.0, 7.0) * Pitch;"), TEXT("C.x > 0.0 ? C.x - 2.5 * Pitch : C.x + 2.5 * Pitch"), TEXT("C.y > 0.0 ? C.y - 2.5 * Pitch : C.y + 2.5 * Pitch") })
	{
		TestTrue(FString::Printf(TEXT("the ground is paved by the builder's plan: %s"), Line), Streets.Contains(Line, ESearchCase::CaseSensitive));
	}
	TestTrue(TEXT("as much greater as the people are"), Ground.Contains(TEXT("SlonkTownStreets(TownFigure, float2(lx, ly) / TownScale, pitch, Rr / TownScale,"), ESearchCase::CaseSensitive));
	TestTrue(TEXT("on lots as wide"), Ground.Contains(TEXT("float pitch = 3600.0 + 1400.0 * SlonkU(SlonkMix(H, 17u));"), ESearchCase::CaseSensitive));

	// A road between towns is drawn on level ground its people would settle, and not on a steep slope, nor across a canyon's floor (it had
	// run from wall to wall there, from nowhere to nowhere): by the material as by the scatter, which keeps its rocks off what is drawn.
	{
		FPlanetTerrainParams Flat;
		FCivilization Folk;
		Folk.WetMin = 0.1f;
		TestEqual(TEXT("a road shows on level ground"), SlonkCities::RoadShows(Flat, Folk, 0.0, 0.5, 0.0, 0.0), 1.0, 1e-9);
		TestEqual(TEXT("not on a steep slope"), SlonkCities::RoadShows(Flat, Folk, 0.2, 0.5, 0.0, 0.0), 0.0, 1e-9);
		TestEqual(TEXT("nor across a canyon's floor"), SlonkCities::RoadShows(Flat, Folk, 0.0, 0.5, 0.0, 1.0), 0.0, 1e-9);
		TestTrue(TEXT("nor does the ground draw one there"), Ground.Contains(TEXT("* (1.0 - geoBuilt) * (1.0 - smoothstep(0.2, 0.5, canyon));"), ESearchCase::CaseSensitive));
	}
	return true;
}

// The towns of stranger peoples: each of the kinds its people build and no other, none in a street or a park, none in another by the
// shape it is of (six-sided, round, square), and none over the ground under it; whatever the figure of their streets and their size.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkCitiesStrangeTest, "Slonk.Cities.Strange", SLONK_TEST_FLAGS)
bool FSlonkCitiesStrangeTest::RunTest(const FString& Parameters)
{
	using K = EBuildingKind;
	const FPlanetTerrainParams P = Earthish();
	const TSet<K> Bare = { K::Pad, K::Footing };
	const TSet<K> Ours = { K::Block, K::Tower, K::House, K::Works, K::Slab, K::Podium, K::Stepped, K::Court, K::LBlock, K::Terrace, K::Gable, K::Hip, K::Round, K::HexBlock, K::HexTower };
	const TSet<K> Later = { K::Block, K::Tower, K::Podium, K::Round, K::Court, K::LBlock, K::Spire, K::Twist, K::Needle, K::Garden, K::Dome, K::HexBlock, K::HexTower };
	const TSet<K> Stacked = { K::Stack, K::Discs, K::Flare, K::Perch }, Hung = { K::Gantry, K::Stalk, K::Needle }, Dug = { K::Mound, K::Well, K::Lantern };
	struct FCase { ETechAge Age; EMassing Mass; ETownFigure Figure; float Body; const TSet<K>& Allowed; };
	const FCase Cases[] = {
		{ ETechAge::Modern, EMassing::Plain, ETownFigure::Hex, 1.f, Ours }, { ETechAge::Industrial, EMassing::Plain, ETownFigure::Rings, 0.6f, Ours }, { ETechAge::Starfaring, EMassing::Plain, ETownFigure::Rings, 1.5f, Later },
		{ ETechAge::Modern, EMassing::Stacked, ETownFigure::Square, 1.f, Stacked }, { ETechAge::Industrial, EMassing::Stacked, ETownFigure::Hex, 2.f, Stacked },
		{ ETechAge::Starfaring, EMassing::Hanging, ETownFigure::Hex, 1.f, Hung }, { ETechAge::Modern, EMassing::Hanging, ETownFigure::Rings, 0.5f, Hung },
		{ ETechAge::Modern, EMassing::Buried, ETownFigure::Rings, 1.f, Dug }, { ETechAge::Starfaring, EMassing::Buried, ETownFigure::Square, 3.f, Dug }, { ETechAge::Industrial, EMassing::Buried, ETownFigure::Hex, 1.3f, Dug } };
	// The outline of one on the ground: its corners, or points of its round, in shares of its half-sizes.
	auto Outline = [](K Kind)
	{
		TArray<FVector2D> O;
		const int32 Sides = SlonkBuildings::Sides(Kind);
		if (Sides == 6) { O = { { 1.0, 0.0 }, { 0.5, 1.0 }, { -0.5, 1.0 }, { -1.0, 0.0 }, { -0.5, -1.0 }, { 0.5, -1.0 } }; }
		else if (Sides == 0) { for (int32 k = 0; k < 12; ++k) { O.Add(FVector2D(FMath::Cos(PI * k / 6.0), FMath::Sin(PI * k / 6.0))); } }
		else { O = { { 1.0, 1.0 }, { -1.0, 1.0 }, { -1.0, -1.0 }, { 1.0, -1.0 } }; }
		return O;
	};
	int32 AllPads = 0;
	for (const FCase& C : Cases)
	{
		FCivilization Civ = SlonkCivs::Make(C.Age, 0.f, 0.f, false);
		Civ.Massing = C.Mass; Civ.Figure = C.Figure; Civ.BodyScale = C.Body;
		int32 Towns = 0, InStreet = 0, Hung2 = 0, Trees = 0, TreesOut = 0;
		double Worst = 0.0;
		TSet<uint32> Seen;
		TSet<K> Kinds;
		FBuilt Built(P.RadiusCm);
		TArray<FTownBuilding> ByKind[(int32)K::Count];
		for (int32 i = 0; i < 120 && Towns < 4; ++i)
		{
			const FVector Dir = Fib((i * 397 + 5) % 1320, 1320);
			if (SlonkTerrain::SampleStructure(P, Dir, 2.0e5).bWater) { continue; }
			TArray<FTownSite> Sites;
			SlonkCities::EnumerateTowns(P, Civ, Dir * P.RadiusCm, 6.0e5, Sites, 4);
			for (const FTownSite& T : Sites)
			{
				// (None grow on the ice.)
				if (T.bCliff || Seen.Contains(T.Seed) || Towns >= 4 || SlonkTerrain::Sample(P, T.Dir, 400.0).Ice > 0.f) { continue; }
				Seen.Add(T.Seed);
				TArray<FTownBuilding> One[(int32)K::Count];
				SlonkCities::BuildTown(P, Civ, T, One, 1200, 200);
				Trees += One[(int32)K::Tree].Num();
				for (const FTownBuilding& Tr : One[(int32)K::Tree])
				{
					// (Down the green of an avenue there are some in the street.)
					const FVector Up = Tr.GetLocation().GetSafeNormal();
					const double Off = SlonkCities::OffStreetCm(P, Civ, T, Up) / SlonkCities::PlanScale(Civ);
					TreesOut += FVector::Dist(Up * P.RadiusCm, T.LocalCm) > T.RadiusCm * 1.1 || (C.Figure != ETownFigure::Square && Off > -1100.0 && Off < 100.0) ? 1 : 0;
				}
				One[(int32)K::Tree].Reset();
				for (int32 k = 0; k < (int32)K::Count; ++k)
				{
					if (One[k].Num() > 0) { Kinds.Add((K)k); }
					if (k != (int32)K::Pad)
					{
						for (const FTownBuilding& B : One[k])
						{
							if (k == (int32)K::Footing && FVector::Dist(B.GetLocation().GetSafeNormal() * P.RadiusCm, T.LocalCm) < 100.0) { continue; }		// (the pad's, in its park)
							double Least = 1.0e30;
							const FVector S = B.GetScale3D() * 50.0;
							for (const FVector2D& V : Outline((K)k)) { Least = FMath::Min(Least, SlonkCities::OffStreetCm(P, Civ, T, (B.GetLocation() + B.GetRotation().GetAxisX() * (V.X * S.X) + B.GetRotation().GetAxisY() * (V.Y * S.Y)).GetSafeNormal())); }
							Least = FMath::Min(Least, SlonkCities::OffStreetCm(P, Civ, T, B.GetLocation().GetSafeNormal()));
							// (By as much as the plane of a tall one's middle stands off that of the ground: a hand's breadth.)
							InStreet += Least < -20.0 * C.Body - 10.0 ? 1 : 0; Worst = FMath::Min(Worst, Least);
						}
					}
					ByKind[k].Append(One[k]);
				}
				Built.Add(One, Towns++);
			}
		}
		// None in another: the outlines of any two near each other, by the lines square to their sides.
		int32 Into = 0;
		for (int32 i = 0; i < Built.All.Num(); ++i)
		{
			const FBuilt::FB& A = Built.All[i];
			TArray<FVector2D> Oa = Outline(A.Kind);
			for (FVector2D& V : Oa) { V *= FVector2D(A.Hw, A.Hd); }
			Built.ForNear(i, [&](int32 j)
			{
				const FBuilt::FB& B = Built.All[j];
				// (A footing is under its own, and over none else's ground.)
				if (j < i || ((A.Kind == K::Footing) != (B.Kind == K::Footing) && FVector::Dist(A.C.GetSafeNormal(), B.C.GetSafeNormal()) * P.RadiusCm < 100.0)) { return; }
				TArray<FVector2D> Ob = Outline(B.Kind);
				for (FVector2D& V : Ob) { V = FBuilt::InPlane(A, B.C - A.C) + FBuilt::InPlane(A, B.X) * (V.X * B.Hw) + FBuilt::InPlane(A, B.Y) * (V.Y * B.Hd); }
				auto Apart = [&](const TArray<FVector2D>& Of)
				{
					for (int32 e = 0; e < Of.Num(); ++e)
					{
						const FVector2D D = Of[(e + 1) % Of.Num()] - Of[e], N = FVector2D(D.Y, -D.X).GetSafeNormal();
						double A0 = 1.0e30, A1 = -1.0e30, B0 = 1.0e30, B1 = -1.0e30;
						for (const FVector2D& V : Oa) { const double S = FVector2D::DotProduct(V, N); A0 = FMath::Min(A0, S); A1 = FMath::Max(A1, S); }
						for (const FVector2D& V : Ob) { const double S = FVector2D::DotProduct(V, N); B0 = FMath::Min(B0, S); B1 = FMath::Max(B1, S); }
						if (A1 <= B0 + 50.0 || B1 <= A0 + 50.0) { return true; }
					}
					return false;
				};
				Into += Apart(Oa) || Apart(Ob) ? 0 : 1;
			});
		}
		// A landing pad has the whole of its top clear of the ground, whichever way that slopes.
		int32 Pads = 0, Buried = 0;
		for (const FBuilt::FB& B : Built.All)
		{
			if (B.Kind != K::Pad) { continue; }
			++Pads;
			double Over = -1.0e30;
			for (int32 k = 0; k < 81; ++k) { Over = FMath::Max(Over, SlonkTerrain::Sample(P, (B.C + B.X * ((k % 9 - 4) * 0.25 * B.Hw) + B.Y * ((k / 9 - 4) * 0.25 * B.Hd)).GetSafeNormal(), 400.0).HeightCm - B.Top); }
			Buried += Over > 0.0 ? 1 : 0;
		}
		// And none over the ground under its outline, but on its footing.
		for (int32 i = 0; i < Built.All.Num(); ++i)
		{
			const FBuilt::FB& B = Built.All[i];
			if (B.Kind != K::Footing && Built.OnAnother(i)) { continue; }
			double Gap = -1.0e30;
			for (const FVector2D& V : Outline(B.Kind)) { Gap = FMath::Max(Gap, B.Foot - SlonkTerrain::Sample(P, Built.Corner(i, V.X, V.Y), 400.0).HeightCm); }
			Hung2 += Gap > 60.0 ? 1 : 0;
		}
		const FString Name = FString::Printf(TEXT("%s, massing %d, figure %d, %.1f times our size"), *Civ.AgeName(), (int32)C.Mass, (int32)C.Figure, C.Body);
		AddInfo(FString::Printf(TEXT("%s: %d buildings and %d trees in %d towns (%s); %d in a street (%.2f m at the worst), %d in another, %d over their ground; %d pads, %d with ground over them"), *Name, Built.All.Num(), Trees, Towns, *KindList(Kinds), InStreet, -Worst / 100.0, Into, Hung2, Pads, Buried));
		TestTrue(Name + TEXT(": towns to look at"), Towns >= 3 && Built.All.Num() > 150);
		for (const K Kind : Kinds) { TestTrue(FString::Printf(TEXT("%s: %s is theirs"), *Name, SlonkBuildings::KindName(Kind)), C.Allowed.Contains(Kind) || Bare.Contains(Kind)); }
		if (C.Mass != EMassing::Plain) { for (const K Kind : C.Allowed) { if (Kind != K::Needle) { TestTrue(FString::Printf(TEXT("%s: %s among them"), *Name, SlonkBuildings::KindName(Kind)), Kinds.Contains(Kind)); } } }
		TestEqual(Name + TEXT(": none in a street or a park"), InStreet, 0);
		TestEqual(Name + TEXT(": none in another"), Into, 0);
		TestEqual(Name + TEXT(": no landing pad in the ground"), Buried, 0);
		AllPads += Pads;
		TestTrue(Name + TEXT(": hardly one over its ground"), Hung2 * 200 <= Built.All.Num());
		TestTrue(Name + TEXT(": trees"), Trees > 50);
		TestEqual(Name + TEXT(": every tree in the town, and off its streets"), TreesOut, 0);
	}

	TestTrue(TEXT("landing pads to look at"), AllPads >= 5);

	// And their ground is paved by the same plans, number for number.
	const FString Streets = StreetsShader();
	for (const TCHAR* Line : { TEXT("Half = 1.15 * Pitch;"), TEXT("float2(3.0 * 1.1547005 * Half, 2.0 * Half)"), TEXT("(((A + 3 * B) % 7) + 7) % 7 == 0"), TEXT("Step = 2.0 * Pitch;"), TEXT("K < 1 || K % 4 == 3"), TEXT("K < 2 ? 6.0 : (K < 4 ? 12.0 : (K < 8 ? 24.0 : (K < 16 ? 48.0 : 96.0)))") })
	{
		TestTrue(FString::Printf(TEXT("the ground is paved by the builder's plan: %s"), Line), Streets.Contains(Line, ESearchCase::CaseSensitive));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkCitiesGlassedTest, "Slonk.Cities.Glassed", SLONK_TEST_FLAGS)
bool FSlonkCitiesGlassedTest::RunTest(const FString& Parameters)
{
	using K = EBuildingKind;
	// Who is gone: nobody at strangeness 0, few further out, and only from worlds their kind could have lived on.
	double Before = -1.0;
	for (const float S : { 0.f, 0.3f, 1.f })
	{
		int32 Empty = 0, Gone = 0, Modern = 0, Strange = 0, Least = MAX_int32, Most = 0;
		for (uint32 H = 1; H <= 8000; ++H)
		{
			const FCivilization Own = SlonkCivs::Natives(EPlanetArchetype::Terrestrial, H * 7919u, false);
			FCivilization C = Own;
			SlonkCivs::Perish(C, EPlanetArchetype::Terrestrial, S, H * 7919u);
			if (Own.bInhabited) { if (C.bGlassed || !C.bInhabited || C.Species != Own.Species) { AddError(FString::Printf(TEXT("seed %u: a living people burned"), H)); return false; } continue; }
			++Empty;
			if (!C.bGlassed) { if (C.HasTowns()) { AddError(TEXT("nobody, and yet towns")); return false; } continue; }
			SlonkCivs::Alienate(C, S, H * 7919u);
			++Gone; Modern += C.Age == ETechAge::Modern ? 1 : 0; Strange += C.BuildsHow().IsEmpty() ? 0 : 1;
			Least = FMath::Min(Least, C.GoneYears); Most = FMath::Max(Most, C.GoneYears);
			if (C.bInhabited || C.bColonists || C.GroundLights > 0.f || C.WindowGlow > 0.f || !C.Species.IsEmpty() || C.StreetGrid <= 0.f || C.CliffAffinity > 0.f || C.Age < ETechAge::Modern || !C.Describe().Contains(TEXT("burned to glass")))
			{
				AddError(FString::Printf(TEXT("seed %u: not a gone people of cities: %s"), H, *C.Describe())); return false;
			}
		}
		const double Share = (double)Gone / FMath::Max(Empty, 1);
		AddInfo(FString::Printf(TEXT("strangeness %.1f: %d of %d empty worlds were somebody's (%.1f%%); %d modern, %d built strangely, %d to %d years ago"), S, Gone, Empty, 100.0 * Share, Modern, Strange, Gone > 0 ? Least : 0, Most));
		if (S == 0.f) { TestEqual(TEXT("nobody is gone at strangeness 0"), Gone, 0); }
		TestTrue(TEXT("more of them further out"), Share > Before);
		TestTrue(TEXT("and never many"), Share < 0.15);
		Before = Share;
		if (S == 1.f) { TestTrue(TEXT("some modern, some later, some of them strange"), Modern * 4 > Gone && Modern * 4 < Gone * 3 && Strange * 4 > Gone); TestTrue(TEXT("from two hundred years ago to ten thousand"), Least >= 200 && Least < 400 && Most > 6000 && Most <= 10000); }
	}
	for (const EPlanetArchetype A : { EPlanetArchetype::Moon, EPlanetArchetype::Lava, EPlanetArchetype::GasGiant, EPlanetArchetype::Venus, EPlanetArchetype::Mars })
	{
		int32 Gone = 0;
		for (uint32 H = 1; H <= 2000; ++H) { FCivilization C; SlonkCivs::Perish(C, A, 1.f, H * 7919u); Gone += C.bGlassed ? 1 : 0; }
		TestEqual(FString::Printf(TEXT("nobody lived on a world of kind %d"), (int32)A), Gone, 0);
	}

	// What the fire leaves of their towns.
	const FPlanetTerrainParams P = Earthish();
	struct FCase { ETechAge Age; EMassing Mass; ETownFigure Figure; float Body; };
	const FCase Cases[] = { { ETechAge::Modern, EMassing::Plain, ETownFigure::Square, 1.f }, { ETechAge::Starfaring, EMassing::Plain, ETownFigure::Rings, 1.f }, { ETechAge::Modern, EMassing::Stacked, ETownFigure::Hex, 3.f }, { ETechAge::Starfaring, EMassing::Hanging, ETownFigure::Square, 0.6f } };
	int32 AllTilted = 0, AllFooted = 0;
	for (const FCase& Case : Cases)
	{
		FCivilization Living = SlonkCivs::Make(Case.Age, 0.f, 0.f, false);
		Living.Massing = Case.Mass; Living.Figure = Case.Figure; Living.BodyScale = Case.Body;
		FCivilization Gone = Living;
		SlonkCivs::Glass(Gone, 2400);
		const FString Name = FString::Printf(TEXT("%s, massing %d, figure %d, %.1f times our size"), *Living.AgeName(), (int32)Case.Mass, (int32)Case.Figure, Case.Body);
		int32 Towns = 0, Stood = 0, Stands = 0, OnGlass = 0, Elsewhere = 0, Taller = 0, Over = 0, Trees = 0, Ruins[4] = {}, Whole = 0, Tilted = 0, TiltedOver = 0;
		int32 Footed = 0, Alone = 0, Bare = 0, Buried = 0, Squat = 0, Lifted = 0;
		double MostLift = -1.0e30;
		double Leans = 0.0;
		// (More of a great people's, whose towns have few buildings and most of the footings.)
		const int32 MostTowns = Case.Body > 2.f ? 12 : 3;
		TSet<uint32> Seen;
		for (int32 i = 0; i < 120 && Towns < MostTowns; ++i)
		{
			const FVector Dir = Fib((i * 397 + 5) % 1320, 1320);
			if (SlonkTerrain::SampleStructure(P, Dir, 2.0e5).bWater) { continue; }
			TArray<FTownSite> Sites, Same;
			SlonkCities::EnumerateTowns(P, Living, Dir * P.RadiusCm, 6.0e5, Sites, 4);
			SlonkCities::EnumerateTowns(P, Gone, Dir * P.RadiusCm, 6.0e5, Same, 4);
			if (!TestEqual(Name + TEXT(": ruins where they lived"), Same.Num(), Sites.Num())) { return false; }
			for (const FTownSite& T : Sites)
			{
				if (Seen.Contains(T.Seed) || Towns >= MostTowns) { continue; }
				Seen.Add(T.Seed); ++Towns;
				TArray<FTownBuilding> Was[(int32)K::Count], Is[(int32)K::Count];
				SlonkCities::BuildTown(P, Living, T, Was, SlonkCities::MostInTown);
				// (Asked for trees, and there are none; and what another town left in the arrays is not touched.)
				Is[(int32)K::Tree].Emplace(FQuat::Identity, FVector::ZeroVector, FVector::OneVector, 0.f, 0.f);
				SlonkCities::BuildTown(P, Gone, T, Is, SlonkCities::MostInTown, 300);
				Trees += Is[(int32)K::Tree].Num() - 1;
				Is[(int32)K::Tree].Reset();
				// Each of what is left is where one of theirs was: the nearest of its number (some few share theirs).
				TMultiMap<int32, TPair<FVector, double>> Before2;
				for (int32 k = 0; k < (int32)K::Count; ++k) { if ((K)k == K::Footing) { continue; } for (const FTownBuilding& B : Was[k]) { ++Stood; Before2.Add(FMath::RoundToInt32(B.Seed * 65535.f), { B.GetLocation(), B.GetScale3D().Z - B.SinkM }); } }
				for (int32 k = 0; k < (int32)K::Count; ++k)
				{
					for (const FTownBuilding& B : Is[k])
					{
						const FVector Up = B.GetLocation().GetSafeNormal();
						// (One that leans has its middle a little off its foot.)
						// No part of its footprint on the glass, not its middle alone.
						double Near = 1.0e30;
						for (int32 c = 0; c < 25; ++c) { Near = FMath::Min(Near, SlonkCities::GlassAt(P, T, B.TransformPosition(FVector(25.0 * (c % 5) - 50.0, 25.0 * (c / 5) - 50.0, -50.0)).GetSafeNormal())); }
						OnGlass += Near < 0.78 ? 1 : 0;
						if ((K)k == K::Footing) { continue; }
						++Stands;
						if (k >= (int32)K::Stump) { ++Ruins[k - (int32)K::Stump]; } else { ++Whole; }
						TArray<TPair<FVector, double>> Own;
						Before2.MultiFind(FMath::RoundToInt32(B.Seed * 65535.f), Own);
						double Off = 1.0e30, H = 0.0;
						for (const TPair<FVector, double>& O : Own)
						{
							const double To = FVector::VectorPlaneProject(O.Key - B.GetLocation(), Up).Size();
							if (To < Off) { Off = To; H = O.Value; }
						}
						const double Hgt = B.GetScale3D().Z - B.SinkM;
						// (One that leans has its middle off its foot, by half its height at seven degrees and no more.)
						Elsewhere += Off < 100.0 * (0.1 + 0.07 * Hgt) ? 0 : 1;
						Taller += Off < 1.0e29 && Hgt > H + 0.01 ? 1 : 0;
						const FVector Axis = B.GetRotation().GetAxisZ();
						Leans = FMath::Max(Leans, FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(Axis, Up), -1.0, 1.0))));
						// A heap well out of its ground (at half as much again above it as in it, over a fifth of its plan shows); a husk's five
						// floors and a frame's seven far enough apart to stand under.
						Buried += (K)k == K::Rubble && Hgt < 1.5 * B.SinkM ? 1 : 0;
						Squat += ((K)k == K::Husk && 0.155 * B.GetScale3D().Z < 1.8 * Case.Body) || ((K)k == K::Frame && 0.125 * B.GetScale3D().Z < 1.8 * Case.Body) ? 1 : 0;
						// Its foot's four corners in the ground: what is left of one, and what leans in its own shape (a square one's).
						const bool bLeans = FVector::DotProduct(Axis, Up) < FMath::Cos(FMath::DegreesToRadians(0.2));
						const bool bSquare = (K)k == K::House || (K)k == K::Block || (K)k == K::Tower;
						if (k >= (int32)K::Stump || (bLeans && bSquare))
						{
							double Gap = -1.0e30;
							for (int32 c = 0; c < 4; ++c)
							{
								const FVector Foot = B.TransformPosition(FVector(c & 1 ? 50.0 : -50.0, c & 2 ? 50.0 : -50.0, -50.0));
								Gap = FMath::Max(Gap, Foot.Size() - P.RadiusCm - SlonkTerrain::Sample(P, Foot.GetSafeNormal(), 400.0).HeightCm);
							}
							bool bFooted = false;
							for (const FTownBuilding& Fo : Is[(int32)K::Footing]) { if (FMath::Abs(Fo.Seed - B.Seed) < 1.0e-6f) { bFooted = true; break; } }
							// (A heap is flat about its foot: over the ground by a hand it would show as a plate.)
							if ((K)k == K::Rubble && !bFooted) { Lifted += Gap > 10.0 ? 1 : 0; MostLift = FMath::Max(MostLift, Gap); }
							if (k >= (int32)K::Stump) { Over += Gap > 60.0 && !bFooted ? 1 : 0; }
							else { ++Tilted; TiltedOver += Gap > 60.0 && !bFooted ? 1 : 0; }
						}
					}
				}
				// Each footing has its building still, and what stood on one has it still: by where they stand.
				TMap<int32, TArray<FVector>> OnThem, WasFooted, IsFooted;
				for (int32 k = 0; k < (int32)K::Count; ++k) { if ((K)k != K::Footing) { for (const FTownBuilding& B : Is[k]) { OnThem.FindOrAdd(FMath::RoundToInt32(B.Seed * 65535.f)).Add(B.GetLocation()); } } }
				for (const FTownBuilding& B : Was[(int32)K::Footing]) { WasFooted.FindOrAdd(FMath::RoundToInt32(B.Seed * 65535.f)).Add(B.GetLocation()); }
				for (const FTownBuilding& B : Is[(int32)K::Footing]) { IsFooted.FindOrAdd(FMath::RoundToInt32(B.Seed * 65535.f)).Add(B.GetLocation()); }
				// (Within what a tower of its height leans by; from a footing's own spot to a footing's, a hand.)
				auto Has = [](const TMap<int32, TArray<FVector>>& In, int32 Number, const FVector& At, double Cm)
				{
					const TArray<FVector>* L = In.Find(Number);
					if (!L) { return false; }
					for (const FVector& O : *L) { if (FVector::VectorPlaneProject(O - At, At.GetSafeNormal()).Size() < Cm) { return true; } }
					return false;
				};
				for (const auto& N : IsFooted) { for (const FVector& At : N.Value) { ++Footed; Bare += Has(OnThem, N.Key, At, 1500.0) ? 0 : 1; } }
				for (const auto& N : WasFooted) { for (const FVector& At : N.Value) { Alone += Has(OnThem, N.Key, At, 1500.0) && !Has(IsFooted, N.Key, At, 10.0) ? 1 : 0; } }
			}
		}
		AddInfo(FString::Printf(TEXT("%s: %d leaning in their own shape, %d of them over their ground; %d footings, %d with nothing on them, %d taken from under what stands; %d heaps in the ground and %d with a corner off it, %.0f cm at the most; %d with floors too close"), *Name, Tilted, TiltedOver, Footed, Bare, Alone, Buried, Lifted, MostLift, Squat));
		AddInfo(FString::Printf(TEXT("%s: %d of %d stand in %d towns: %d stumps, %d husks, %d frames, %d heaps, %d of their own shape; the worst leans %.1f degrees; %d over their ground"), *Name, Stands, Stood, Towns, Ruins[0], Ruins[1], Ruins[2], Ruins[3], Whole, Leans, Over));
		TestTrue(Name + TEXT(": towns to look at"), Towns >= 3 && Stood > 300);
		TestTrue(Name + TEXT(": some gone altogether, not all"), Stands < Stood && Stands * 3 > Stood);
		TestEqual(Name + TEXT(": nothing stands on the glass"), OnGlass, 0);
		TestEqual(Name + TEXT(": nothing stands where nothing stood"), Elsewhere, 0);
		TestEqual(Name + TEXT(": nothing is taller than it was"), Taller, 0);
		TestEqual(Name + TEXT(": nobody has planted a tree"), Trees, 0);
		TestTrue(Name + TEXT(": every kind of ruin"), Ruins[0] > 0 && Ruins[1] > 0 && Ruins[2] > 0 && Ruins[3] > 0 && Whole > 0);
		TestTrue(Name + TEXT(": none leans over more than seven degrees"), Leans <= 7.1);
		TestTrue(Name + TEXT(": hardly one over its ground"), Over * 200 <= Stands);
		TestTrue(Name + TEXT(": nor of those that lean in their own shape"), TiltedOver * 200 <= Tilted);
		AllTilted += Tilted; AllFooted += Footed;
		TestEqual(Name + TEXT(": no footing with nothing on it"), Bare, 0);
		TestEqual(Name + TEXT(": nothing left without its footing"), Alone, 0);
		TestTrue(Name + TEXT(": hardly a heap lost in its ground"), Buried * 20 <= Ruins[3]);
		TestTrue(Name + TEXT(": nor one off it"), Lifted * 200 <= Ruins[3]);
		TestEqual(Name + TEXT(": no floors too close to stand under"), Squat, 0);
	}
	TestTrue(TEXT("some that lean in their own shape, and some on footings, to look at"), AllTilted > 1000 && AllFooted > 10);
	// What still stands of a wall stops who walks into it.
	double Volume = 0.0, Facing = 0.0;
	int32 Parts = 0;
	SlonkBuildings::ShapeStats(K::Frame, Volume, Facing, Parts);
	TestTrue(TEXT("a frame's nine columns, seven floors and its shaft are solid"), Parts >= 17);
	for (const K Kind : { K::Stump, K::Husk })
	{
		const double Open = SlonkBuildings::OpenWall(Kind);
		AddInfo(FString::Printf(TEXT("%s: %.0f%% of its walls has nothing solid at it"), SlonkBuildings::KindName(Kind), 100.0 * Open));
		TestTrue(FString::Printf(TEXT("%s: its walls are solid, but for the slant of their broken tops"), SlonkBuildings::KindName(Kind)), Open < 0.25);
	}

	// Who settles there makes it theirs, and it is a gone people's again without them.
	{
		APlanetBody* World = NewObject<APlanetBody>(GetTransientPackage());
		FCivilization Gone = SlonkCivs::Make(ETechAge::Modern, 0.f, 0.f, false);
		SlonkCivs::Glass(Gone, 2400);
		World->SetPeople(Gone);
		TestTrue(TEXT("a gone people's world: nobody's, with towns"), World->IsGlassed() && !World->IsInhabited() && !World->HasNatives() && World->GetPeople().bGlassed && World->GetPeople().HasTowns());
		World->SetNightLights(1.f);
		TestTrue(TEXT("settled, it is the settlers'"), !World->IsGlassed() && World->IsInhabited() && !World->HasNatives() && World->GetPeople().bColonists && !World->GetPeople().bGlassed);
		World->SetNightLights(0.f);
		TestTrue(TEXT("and without them the ruins'"), World->IsGlassed() && !World->IsInhabited() && World->GetPeople().bGlassed);
		World->MarkAsGarbage();
	}

	// Every city was hit, and one town in two; where the fire fell, by the numbers the ground is burned by below; and nothing grows on
	// the glass, though its parks were there.
	int32 Hit = 0, Spared = 0, CitiesSpared = 0, Off = 0, Grown = 0, WouldHave = 0, Green = 0;
	// (The builder's numbers and the shader's, written out once more.)
	auto Number = [](uint32 Seed, uint32 Salt) { uint32 H = Seed ^ (Salt + 0x9e3779b9u + (Seed << 6) + (Seed >> 2)); H = (H ^ (H >> 13)) * 0x5bd1e995u; H ^= H >> 15; return (H & 0xffffu) / 65535.0; };
	FCivilization Dead = SlonkCivs::Make(ETechAge::Modern, 0.f, 0.f, false);
	SlonkCivs::Glass(Dead, 2400);
	const FCivilization Modern = SlonkCivs::Make(ETechAge::Modern, 0.f, 0.f, false);
	for (int32 i = 0; i < 60; ++i)
	{
		TArray<FTownSite> Sites;
		SlonkCities::EnumerateTowns(P, Modern, Fib((i * 397 + 5) % 1320, 1320) * P.RadiusCm, 6.0e5, Sites, 4);
		for (const FTownSite& T : Sites)
		{
			if (SlonkCities::GlassAt(P, T, T.Dir) < 1.0e8) { ++Hit; } else { ++Spared; CitiesSpared += T.bCity ? 1 : 0; }
			// Its heart and its radius from the outside: the nearest to it of a ring about the town's middle, and how fast it falls off.
			const FVector East = FVector::CrossProduct(FVector::ZAxisVector, T.Dir).GetSafeNormal(), North = FVector::CrossProduct(T.Dir, East);
			auto At = [&](double X, double Y) { return (T.Dir + (East * X + North * Y) / P.RadiusCm).GetSafeNormal(); };
			if (SlonkCities::GlassAt(P, T, T.Dir) < 1.0e8)
			{
				// (Of a cone 1/Radius steep about its heart, five points give both: G^2 R^2 = |X - Heart|^2.)
				const double Dc = 0.5 * T.RadiusCm;
				const double G0 = FMath::Square(SlonkCities::GlassAt(P, T, At(0.0, 0.0))), Gx = FMath::Square(SlonkCities::GlassAt(P, T, At(Dc, 0.0))), Gm = FMath::Square(SlonkCities::GlassAt(P, T, At(-Dc, 0.0)));
				const double Gn = FMath::Square(SlonkCities::GlassAt(P, T, At(0.0, Dc))), Gs = FMath::Square(SlonkCities::GlassAt(P, T, At(0.0, -Dc)));
				const double Rad = Dc / FMath::Sqrt(0.5 * (Gx + Gm) - G0), Heart = FMath::Sqrt(G0) * Rad;
				const double WantR = T.RadiusCm * (0.13 + 0.12 * Number(T.Seed, 0xE3u)), WantH = T.RadiusCm * (0.08 + 0.2 * Number(T.Seed, 0xE2u));
				const double HeartX = (Gm - Gx) * Rad * Rad / (4.0 * Dc), HeartY = (Gs - Gn) * Rad * Rad / (4.0 * Dc);
				const double Way = 2.0 * PI * Number(T.Seed, 0xE1u) + PI * Number(T.Seed, 11u);
				Off += FMath::Abs(Rad - WantR) > 0.01 * WantR || FMath::Abs(Heart - WantH) > 0.01 * WantH || FMath::Abs(HeartX - WantH * FMath::Cos(Way)) > 0.02 * WantH || FMath::Abs(HeartY - WantH * FMath::Sin(Way)) > 0.02 * WantH ? 1 : 0;
			}
			for (int32 k = 0; k < 4096; ++k)
			{
				const FVector Dir = At(T.RadiusCm * ((k % 64) / 32.0 - 0.984), T.RadiusCm * ((k / 64) / 32.0 - 0.984));
				const bool bOnGlass = SlonkCities::GlassAt(P, T, Dir) < 1.2;
				Grown += bOnGlass && SlonkCities::WildGrowsIn(P, Dead, T, Dir) ? 1 : 0;
				WouldHave += bOnGlass && SlonkCities::WildGrowsIn(P, Modern, T, Dir) ? 1 : 0;
				Green += !bOnGlass && SlonkCities::WildGrowsIn(P, Dead, T, Dir) ? 1 : 0;
			}
		}
	}
	AddInfo(FString::Printf(TEXT("the fire fell on %d towns and not on %d"), Hit, Spared));
	TestTrue(TEXT("towns the fire fell on, and some it did not"), Hit >= 6 && Spared >= 3);
	TestEqual(TEXT("no city was spared"), CitiesSpared, 0);
	TestEqual(TEXT("the fire where its numbers say, and as wide"), Off, 0);
	AddInfo(FString::Printf(TEXT("wild plants at %d places on the glass (%d if it were a living people's), and at %d off it"), Grown, WouldHave, Green));
	TestEqual(TEXT("nothing grows on the glass"), Grown, 0);
	TestTrue(TEXT("where it would have, and does off it"), WouldHave > 0 && Green > 0);

	// And the ground is burned by the same numbers.
	const FString Streets = StreetsShader();
	for (const TCHAR* Line : { TEXT("Rr * (0.08 + 0.2 * SlonkBdU(SlonkBdMix(H, 0xE2u)))"), TEXT("Rr * (0.13 + 0.12 * SlonkBdU(SlonkBdMix(H, 0xE3u)))"), TEXT("bCity || SlonkBdU(SlonkBdMix(H, 0xE4u)) < 0.5"), TEXT("6.2831853 * SlonkBdU(SlonkBdMix(H, 0xE1u))") })
	{
		TestTrue(FString::Printf(TEXT("the ground is burned where the builder burns it: %s"), Line), Streets.Contains(Line, ESearchCase::CaseSensitive));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkCitiesTreesTest, "Slonk.Cities.Trees", SLONK_TEST_FLAGS)
bool FSlonkCitiesTreesTest::RunTest(const FString& Parameters)
{
	// A town asked for its trees stands building for building as it does without them, with no more trees than were asked for:
	// each on the green down an avenue's middle or off the streets, and none with its trunk in a building.
	const FPlanetTerrainParams P = Earthish();
	const FCivilization Civ = SlonkCivs::Make(ETechAge::Modern, 0.f, 0.f, false);
	constexpr int32 Most = 1500;
	int32 Towns = 0, Trees = 0, Lawns = 0, InStreet = 0, InHouse = 0, Room = 0, Thinned = 0;
	for (int32 i = 0; i < 120 && Towns < 4; ++i)
	{
		const FVector Dir = Fib((i * 397 + 5) % 1320, 1320);
		if (SlonkTerrain::SampleStructure(P, Dir, 2.0e5).bWater) { continue; }
		TArray<FTownSite> Sites;
		SlonkCities::EnumerateTowns(P, Civ, Dir * P.RadiusCm, 6.0e5, Sites, 1);
		// (None grow on the ice.)
		if (Sites.Num() == 0 || Sites[0].bCliff || SlonkTerrain::Sample(P, Sites[0].Dir, 400.0).Ice > 0.f) { continue; }
		const FTownSite& T = Sites[0];
		++Towns;
		TArray<FTownBuilding> Bare[(int32)EBuildingKind::Count], Green[(int32)EBuildingKind::Count];
		SlonkCities::BuildTown(P, Civ, T, Bare, 2500);
		SlonkCities::BuildTown(P, Civ, T, Green, 2500, Most);
		TestEqual(TEXT("no trees but where they are asked for"), Bare[(int32)EBuildingKind::Tree].Num(), 0);
		TArray<FTownBuilding> Planted = MoveTemp(Green[(int32)EBuildingKind::Tree]);
		Green[(int32)EBuildingKind::Tree].Reset();
		TestTrue(TEXT("no more trees than asked for"), Planted.Num() <= Most);
		// Asked for fewer than there is room for, it has just as many, and as great a share of them in its outer half as with all.
		TArray<FTownBuilding> Full[(int32)EBuildingKind::Count];
		SlonkCities::BuildTown(P, Civ, T, Full, 2500, 100000);
		const auto Outer = [&](const TArray<FTownBuilding>& Of)
		{
			int32 N = 0;
			for (const FTownBuilding& B : Of) { N += FVector::Dist(B.GetLocation().GetSafeNormal() * P.RadiusCm, T.LocalCm) > 0.7 * T.RadiusCm ? 1 : 0; }
			return (double)N / FMath::Max(Of.Num(), 1);
		};
		const TArray<FTownBuilding>& Whole = Full[(int32)EBuildingKind::Tree];
		Room += Whole.Num();
		if (Whole.Num() <= Most) { TestEqual(TEXT("every tree there is room for, where that is no more than are asked for"), Planted.Num(), Whole.Num()); }
		else
		{
			++Thinned;
			TestEqual(FString::Printf(TEXT("all the trees asked for (with room for %d)"), Whole.Num()), Planted.Num(), Most);
			TestTrue(FString::Printf(TEXT("thinned alike from its heart to its edge (%.2f of them in its outer half, %.2f of all)"), Outer(Planted), Outer(Whole)), FMath::Abs(Outer(Planted) - Outer(Whole)) < 0.06);
		}
		bool bSame = true;
		for (int32 k = 0; k < (int32)EBuildingKind::Count; ++k)
		{
			bSame &= Bare[k].Num() == Green[k].Num();
			for (int32 b = 0; bSame && b < Bare[k].Num(); ++b) { bSame = Bare[k][b].Equals(Green[k][b], 0.0) && Bare[k][b].Seed == Green[k][b].Seed; }
		}
		TestTrue(TEXT("the same buildings with its trees or without"), bSame);
		TArray<FTownBuilding> OneTree[(int32)EBuildingKind::Count];
		OneTree[(int32)EBuildingKind::Tree] = Planted;
		FBuilt Built(P.RadiusCm);
		Built.Add(Green, 0);
		const int32 Houses = Built.All.Num();
		Built.Add(OneTree, 1);
		for (int32 b = Houses; b < Built.All.Num(); ++b)
		{
			const FBuilt::FB& Tree = Built.All[b];
			// (An avenue's middle is half a lot and three metres in from its lots, and its green 4.5 m to a side. One there is off
			// every street and avenue that crosses it.)
			const FVector2D Off = SlonkCities::OffStreetsCm(P, T, Tree.Up);
			++Trees;
			const double Least = FMath::Min(Off.X, Off.Y), Across = FMath::Max(Off.X, Off.Y);
			Lawns += Least > 0.0 ? 1 : 0;
			InStreet += Least <= 0.0 && (Least > 450.0 - 0.5 * SlonkCities::LotPitchCm(T.Seed) - 300.0 || Across <= 0.0) ? 1 : 0;
			Built.ForNear(b, [&](int32 j)
			{
				if (j >= Houses) { return; }
				const FBuilt::FB& H = Built.All[j];
				const FVector2D D = FBuilt::InPlane(H, Tree.C - H.C);
				InHouse += FMath::Abs(D.X) < H.Hw && FMath::Abs(D.Y) < H.Hd ? 1 : 0;
			});
		}
	}
	AddInfo(FString::Printf(TEXT("%d trees in %d towns with room for %d (%d of them thinned), %d in gardens; %d in a street, %d in a building"), Trees, Towns, Room, Thinned, Lawns, InStreet, InHouse));
	TestTrue(TEXT("towns with trees to look at"), Towns >= 3 && Trees > 200);
	TestTrue(TEXT("trees in the gardens and down the avenues"), Lawns > 20 && Trees - Lawns > 20);
	TestTrue(TEXT("a town with room for more than are asked for"), Thinned > 0);
	TestEqual(TEXT("no tree stands in a street"), InStreet, 0);
	TestEqual(TEXT("no tree stands in a building"), InHouse, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkCitiesToTheEdgeTest, "Slonk.Cities.ToTheEdge", SLONK_TEST_FLAGS)
bool FSlonkCitiesToTheEdgeTest::RunTest(const FString& Parameters)
{
	// The ground of a city is paved, lit and planted to its edge, so there must be houses there: the most the game builds in a
	// town is more than the largest has lots for. (At 7,000 the largest stopped two thirds of the way out, among lit streets.)
	const FPlanetTerrainParams P = Earthish();
	for (const ETechAge Age : { ETechAge::Industrial, ETechAge::Modern })
	{
		const FCivilization Civ = SlonkCivs::Make(Age, 0.f, 0.f, false);
		TArray<FTownSite> Cities;
		TSet<uint32> Seen;
		for (int32 i = 0; i < 200 && Cities.Num() < 12; ++i)
		{
			const FVector Dir = Fib(i * 7 + 3, 1400);
			if (SlonkTerrain::SampleStructure(P, Dir, 2.0e5).bWater) { continue; }
			TArray<FTownSite> Sites;
			SlonkCities::EnumerateTowns(P, Civ, Dir * P.RadiusCm, 3.0e6, Sites, 12);
			for (const FTownSite& T : Sites) { if (T.bCity && !T.bCliff && T.Strength > 0.7f && !Seen.Contains(T.Seed)) { Seen.Add(T.Seed); Cities.Add(T); } }
		}
		TArray<int32> Num; TArray<double> Out;
		Num.SetNumZeroed(Cities.Num()); Out.SetNumZeroed(Cities.Num());
		ParallelFor(Cities.Num(), [&](int32 c)
		{
			TArray<FTownBuilding> By[(int32)EBuildingKind::Count];
			SlonkCities::BuildTown(P, Civ, Cities[c], By, SlonkCities::MostInTown);
			// (Not counting what they stand on, which the most there may be does not.)
			By[(int32)EBuildingKind::Footing].Reset();
			for (const TArray<FTownBuilding>& K : By)
			{
				Num[c] += K.Num();
				for (const FTownBuilding& B : K) { Out[c] = FMath::Max(Out[c], FVector::Dist(B.GetLocation().GetSafeNormal() * P.RadiusCm, Cities[c].LocalCm) / Cities[c].RadiusCm); }
			}
		});
		int32 Largest = 0;
		for (int32 c = 0; c < Num.Num(); ++c) { Largest = Num[c] > Num[Largest] ? c : Largest; }
		if (!TestTrue(TEXT("cities to look at"), Num.Num() > 5)) { return false; }
		AddInfo(FString::Printf(TEXT("%s: the largest of %d cities has %d buildings of the %d it may, out to %.2f of its radius"), Age == ETechAge::Industrial ? TEXT("industrial") : TEXT("modern"), Num.Num(), Num[Largest], SlonkCities::MostInTown, Out[Largest]));
		TestTrue(TEXT("a great city is among them"), Num[Largest] > 8000);
		TestTrue(TEXT("no city runs out of buildings before it runs out of lots"), Num[Largest] < SlonkCities::MostInTown);
		TestTrue(TEXT("the largest is built to its edge"), Out[Largest] > 0.93);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkCitiesMapTest, "Slonk.Cities.Map", SLONK_TEST_FLAGS)
bool FSlonkCitiesMapTest::RunTest(const FString& Parameters)
{
	// The ground is told which towns are built by a map of their numbers: every one built is found there with its strength,
	// those whose places are taken as well, and no other is.
	TArray<TPair<uint32, float>> Towns;
	FRandomStream Rs(7);
	for (int32 i = 0; i < 300; ++i) { Towns.Add({ Rs.GetUnsignedInt(), Rs.FRand() }); }
	// (Four of one low half, the last of the map: the three after it go round to its beginning.)
	for (uint32 k = 0; k < 4u; ++k) { Towns.Add({ ((0x1234u + k) << 16) | 0xffffu, 0.25f * k }); }
	TArray<FColor> Px;
	SlonkCities::PackTowns(Towns, Px);
	TestEqual(TEXT("the map's size"), Px.Num(), SlonkCities::TownMapSide * SlonkCities::TownMapSide);
	int32 Missing = 0, Strangers = 0; float Off = 0.f;
	for (const TPair<uint32, float>& T : Towns)
	{
		float Strength = -1.f;
		if (!SlonkCities::FindTown(Px, T.Key, Strength)) { ++Missing; continue; }
		Off = FMath::Max(Off, FMath::Abs(Strength - T.Value));
	}
	for (int32 i = 0; i < 20000; ++i) { float S; Strangers += SlonkCities::FindTown(Px, Rs.GetUnsignedInt(), S) ? 1 : 0; }
	for (const TPair<uint32, float>& T : Towns) { float S; Strangers += SlonkCities::FindTown(Px, T.Key ^ 0x80000000u, S) ? 1 : 0; }
	TestEqual(TEXT("every town built is in the map"), Missing, 0);
	TestTrue(TEXT("with its strength"), Off < 0.003f);
	TestEqual(TEXT("and no town that is not"), Strangers, 0);
	TArray<FColor> None; float S;
	SlonkCities::PackTowns(TConstArrayView<TPair<uint32, float>>(), None);
	TestFalse(TEXT("none where none is built"), SlonkCities::FindTown(None, 0u, S) || SlonkCities::FindTown(None, 0xffffffffu, S));
	// And the material looks them up as they are laid.
	const FString Streets = StreetsShader();
	for (const TCHAR* Line : { TEXT("for (uint K = 0u; K < 4u; ++K)"), TEXT("const uint I = (H + K) & 0xffffu;"), TEXT("Map.Load(int3(I & 255u, I >> 8, 0))"), TEXT("if (T.a < 0.5) { return 0.0; }"), TEXT("((uint)round(T.r * 255.0) << 8) + (uint)round(T.g * 255.0) == (H >> 16)") })
	{
		TestTrue(FString::Printf(TEXT("the ground reads the map as it is laid: %s"), Line), Streets.Contains(Line, ESearchCase::CaseSensitive));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkCitiesMovesTest, "Slonk.Cities.Moves", SLONK_TEST_FLAGS)
bool FSlonkCitiesMovesTest::RunTest(const FString& Parameters)
{
	// A set of buildings goes where it is put on its world, however near that is to where it was: the towns are laid out anew
	// round the view as it moves, and the engine's own setter left them where they had been for the first 640 m.
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("SlonkCitiesMoves")); World->AddToRoot();
	AActor* Owner = World->SpawnActor<AActor>();
	USceneComponent* Root = NewObject<USceneComponent>(Owner);
	Owner->SetRootComponent(Root); Root->RegisterComponent();
	// (The planet's sphere: half a metre round, scaled to the world, and turned.)
	const FVector Scale(6.371e8 / 50.0);
	Root->SetWorldTransform(FTransform(FRotator(12.0, 71.0, 0.0), FVector(4.0e8, -2.0e8, 1.0e8), Scale));
	UTownInstancesComponent* Set = NewObject<UTownInstancesComponent>(Owner);
	Set->SetupAttachment(Root); Set->SetUsingAbsoluteScale(true); Set->RegisterComponent();
	FVector At = FVector(0.36, -0.48, 0.8) * 6.371e8;
	double Worst = 0.0;
	for (const double Step : { 0.0, 38900.0, 5000.0, 100.0, 90000.0 })
	{
		At += FVector(0.8, 0.6, 0.0) * Step;
		UTownInstancesComponent::PlaceAt(*Set, At, Scale);
		const FVector Want = Root->GetComponentLocation() + Root->GetComponentQuat().RotateVector(At);
		Worst = FMath::Max(Worst, FVector::Dist(Set->GetComponentLocation(), Want));
	}
	AddInfo(FString::Printf(TEXT("%.3f cm off at the worst"), Worst));
	TestTrue(TEXT("a set of buildings goes to within a centimetre of where it is put"), Worst < 1.0);
	TestTrue(TEXT("and keeps its own scale"), Set->GetComponentScale().Equals(FVector::OneVector, 1.0e-6));
	World->DestroyWorld(false); World->RemoveFromRoot();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkCitiesOnBadlandsTest, "Slonk.Cities.OnBadlands", SLONK_TEST_FLAGS)
bool FSlonkCitiesOnBadlandsTest::RunTest(const FString& Parameters)
{
	// A dry world's towns where the soft beds are cut into badlands: gullies tens of metres deep and a hundred apart, on ground that
	// lies level and has no rock in it by its structure. No building there with a corner in the air over one, and next to none with a
	// place between its corners.
	const FPlanetTerrainParams P = Deserty();
	const FCivilization Civ = SlonkCivs::Make(ETechAge::Modern, 0.f, 0.f, true);
	TArray<FTownSite> Sites;
	TSet<uint32> Seen;
	int32 Bad = 0;
	for (int32 i = 0; i < 60000 && Sites.Num() < 60; ++i)
	{
		const FVector Dir = Fib((int32)(((int64)i * 7919LL + 3) % 60000), 60000);
		const FPlanetTerrainSample A = SlonkTerrain::SampleStructure(P, Dir, 2.0e4);
		if (A.bWater || A.Badland < 0.2f) { continue; }
		++Bad;
		TArray<FTownSite> Near;
		SlonkCities::EnumerateTowns(P, Civ, Dir * P.RadiusCm, 4.0e5, Near, 4);
		for (const FTownSite& T : Near) { if (!T.bCliff && !Seen.Contains(T.Seed)) { Seen.Add(T.Seed); Sites.Add(T); } }
	}
	FCriticalSection Lock;
	int32 Num = 0, On = 0, Hang = 0, HangIn = 0;
	double Most = 0.0;
	ParallelFor(Sites.Num(), [&](int32 q)
	{
		TArray<FTownBuilding> One[(int32)EBuildingKind::Count];
		// (As many as the game gives a town: with fewer, lots further out take the place of those refused.)
		SlonkCities::BuildTown(P, Civ, Sites[q], One, SlonkCities::MostInTown);
		FBuilt Built(P.RadiusCm);
		Built.Add(One, 0);
		int32 Mine = 0, Hangs = 0, Between = 0;
		double Worst = 0.0;
		for (int32 i = 0; i < Built.All.Num(); ++i)
		{
			// (What stands on a footing by the footing, which goes down into the ground for it.)
			if (Built.OnAnother(i) || SlonkTerrain::SampleStructure(P, Built.All[i].Up, 100.0).Badland <= 0.02f) { continue; }
			double Low = TNumericLimits<double>::Max(), LowIn = TNumericLimits<double>::Max();
			for (int32 k = 0; k < 4; ++k) { Low = FMath::Min(Low, SlonkTerrain::Sample(P, Built.Corner(i, k & 1 ? 1.0 : -1.0, k & 2 ? 1.0 : -1.0), 50.0).HeightCm); }
			for (int32 k = 0; k < 36; ++k) { LowIn = FMath::Min(LowIn, SlonkTerrain::Sample(P, Built.Corner(i, (k % 6 - 2.5) / 3.0, (k / 6 - 2.5) / 3.0), 50.0).HeightCm); }
			++Mine;
			Hangs += Built.All[i].Foot - Low > 100.0 ? 1 : 0;
			Between += Built.All[i].Foot - LowIn > 100.0 ? 1 : 0;
			Worst = FMath::Max(Worst, Built.All[i].Foot - FMath::Min(Low, LowIn));
		}
		FScopeLock Hold(&Lock);
		Num += Built.All.Num(); On += Mine; Hang += Hangs; HangIn += Between; Most = FMath::Max(Most, Worst);
	});
	AddInfo(FString::Printf(TEXT("%d towns by badlands (%d places in them looked at), %d buildings, %d on badlands: %d with a corner over 1 m in the air and %d with a place between, %.1f m at the most"),
		Sites.Num(), Bad, Num, On, Hang, HangIn, Most / 100.0));
	TestTrue(TEXT("buildings on badlands to look at"), On >= 5000);
	TestEqual(TEXT("no corner in the air over a gully"), Hang, 0);
	// (Five in 18,158: four by the edge of a table, where the slope the lot's own points give misses a drop between them, and a gully
	// between two points of a lot 40 m across. What finds three of them costs too much, StandsOn says. Unread, they were one in five.)
	TestTrue(TEXT("nor, but for one in a thousand, any place between their corners"), HangIn * 1000 <= On);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkCitiesOnLedgesTest, "Slonk.Cities.OnLedges", SLONK_TEST_FLAGS)
bool FSlonkCitiesOnLedgesTest::RunTest(const FString& Parameters)
{
	// Where a town runs up onto a range's steep rock, which stands in ledges and crags (SlonkTerrain::FLedgeTune): no building
	// there with a corner in the air over the foot of a ledge, nor one across a cliff. (Placed by the slope at its middle alone, 217
	// of the first 40,000 on such ground here hung by a metre and more, and 56 stood across a cliff; with the corners' height by the
	// slope the lot's other points give, 2 of 181,000 and 5; and read on rock alone, 22 of 195,000 and 22, on the shelves that
	// cross slopes with less rock in them.)
	const FPlanetTerrainParams P = Earthish();
	const TPair<const TCHAR*, FCivilization> Peoples[] = {
		{ TEXT("iron"), SlonkCivs::Make(ETechAge::Iron, 0.f, 0.f, false) }, { TEXT("modern"), SlonkCivs::Make(ETechAge::Modern, 0.f, 0.f, false) }, { TEXT("grown"), SlonkCivs::Make(ETechAge::Starfaring, 1.f, 0.f, false) } };
	int32 All = 0;
	for (const TPair<const TCHAR*, FCivilization>& C : Peoples)
	{
		// The towns of the ranges' edges.
		TArray<FTownSite> Sites;
		TSet<uint32> Seen;
		for (int32 i = 0; i < 40000 && Sites.Num() < 260; ++i)
		{
			const FVector Dir = Fib((int32)(((int64)i * 7919LL + 3) % 40000), 40000);
			const FPlanetTerrainSample A = SlonkTerrain::SampleStructure(P, Dir, 2.0e5);
			if (A.bWater || A.Mountain < 0.12f) { continue; }
			TArray<FTownSite> Near;
			SlonkCities::EnumerateTowns(P, C.Value, Dir * P.RadiusCm, 1.0e6, Near, 6);
			for (const FTownSite& T : Near) { if (!T.bCliff && !Seen.Contains(T.Seed)) { Seen.Add(T.Seed); Sites.Add(T); } }
		}
		FCriticalSection Lock;
		int32 Num = 0, Ledged = 0, Hang = 0, Across = 0, HangIn = 0;
		double Most = 0.0, MostInAll = 0.0;
		FVector Where = FVector::ZeroVector;
		ParallelFor(Sites.Num(), [&](int32 q)
		{
			TArray<FTownBuilding> One[(int32)EBuildingKind::Count];
			SlonkCities::BuildTown(P, C.Value, Sites[q], One, 1500);
			FBuilt Built(P.RadiusCm);
			Built.Add(One, 0);
			int32 Mine = 0, Hangs = 0, Lies = 0, Between = 0;
			double Worst = 0.0, MostIn = 0.0;
			FVector At = FVector::ZeroVector;
			for (int32 i = 0; i < Built.All.Num(); ++i)
			{
				// (What stands on a footing by the footing, which goes down into the ground for it.)
				if (Built.OnAnother(i)) { continue; }
				double Low = TNumericLimits<double>::Max(), LowIn = TNumericLimits<double>::Max(), High = TNumericLimits<double>::Lowest();
				bool bLedged = false;
				FVector Corner[4];
				for (int32 k = 0; k < 4; ++k)
				{
					Corner[k] = Built.Corner(i, k & 1 ? 1.0 : -1.0, k & 2 ? 1.0 : -1.0);
					const FPlanetTerrainSample S = SlonkTerrain::Sample(P, Corner[k], 50.0);
					Low = FMath::Min(Low, S.HeightCm); High = FMath::Max(High, S.HeightCm);
					bLedged |= SlonkTerrain::LedgeReliefCm(P, S) > 300.0;
				}
				if (!bLedged) { continue; }
				// (And between the points the builder reads, which are at quarters of its sides at the closest.)
				for (int32 k = 0; k < 36; ++k)
				{
					const double H = SlonkTerrain::Sample(P, Built.Corner(i, (k % 6 - 2.5) / 3.0, (k / 6 - 2.5) / 3.0), 50.0).HeightCm;
					LowIn = FMath::Min(LowIn, H); High = FMath::Max(High, H);
				}
				++Mine;
				const double Up = Built.All[i].Foot - Low, Mid = SlonkTerrain::Sample(P, Built.All[i].Up, 400.0).HeightCm, Half = 0.5 * FVector::Dist(Corner[0], Corner[3]) * P.RadiusCm;
				Hangs += Up > 100.0 ? 1 : 0;
				Between += Built.All[i].Foot - LowIn > 100.0 ? 1 : 0;
				MostIn = FMath::Max(MostIn, Built.All[i].Foot - LowIn);
				Lies += FMath::Max(High - Mid, Mid - FMath::Min(Low, LowIn)) > 0.8 * Half ? 1 : 0;
				if (Up > Worst) { Worst = Up; At = Corner[0]; }
			}
			FScopeLock Hold(&Lock);
			Num += Built.All.Num(); Ledged += Mine; Hang += Hangs; Across += Lies; HangIn += Between; MostInAll = FMath::Max(MostInAll, MostIn);
			if (Worst > Most) { Most = Worst; Where = At; }
		});
		AddInfo(FString::Printf(TEXT("%s: %d towns by the ranges, %d buildings, %d on steep rock: %d with a corner over 1 m in the air, %.1f m at the most (dir:%.7f,%.7f,%.7f), %d with one between its corners (%.1f m); %d across a cliff or under one"),
			C.Key, Sites.Num(), Num, Ledged, Hang, Most / 100.0, Where.X, Where.Y, Where.Z, HangIn, MostInAll / 100.0, Across));
		TestEqual(FString::Printf(TEXT("no corner of the %s people's buildings in the air on ledges"), C.Key), Hang, 0);
		TestEqual(FString::Printf(TEXT("nor any place between their corners (%s)"), C.Key), HangIn, 0);
		TestEqual(FString::Printf(TEXT("none of them across a cliff (%s)"), C.Key), Across, 0);
		All += Ledged;
	}
	TestTrue(TEXT("buildings on steep rock to look at"), All >= 300);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkCitiesWaysTest, "Slonk.Cities.Ways", SLONK_TEST_FLAGS)
bool FSlonkCitiesWaysTest::RunTest(const FString& Parameters)
{
	// Each people's ways, as the terrain paints them (terrain_material.py mirrors SlonkCities' PaintedWayCm): a hamlet's
	// paths, a village's lanes, a grown town's ring ways and spiral spokes, and the roads between their settlements,
	// straight for a grid-building people. No part of any building stands on one: every footprint is sampled all over
	// (every metre, or every metre and a half for a grid people whose only ways are roads nine metres wide), whatever the builder
	// checked and wherever the material gives the ground to another settlement. The ways are there: in most towns a
	// share of the ground, and roads leaving most of them. And a village house near its lane fronts onto it: its front
	// (the mesh's -Y) faces down the slope of the way's clearance there, toward the lane, measured from the painted
	// ways alone.
	const FPlanetTerrainParams P = Earthish();
	struct FCase { const TCHAR* Name; FCivilization Civ; double MinShare; };
	const TArray<FCase> Cases = {
		{ TEXT("stone"), SlonkCivs::Make(ETechAge::Stone, 0.f, 0.f, false), 0.0015 },
		{ TEXT("iron"), SlonkCivs::Make(ETechAge::Iron, 0.f, 0.f, false), 0.004 },
		{ TEXT("modern"), SlonkCivs::Make(ETechAge::Modern, 0.f, 0.f, false), 0.0 },
		{ TEXT("grown"), SlonkCivs::Make(ETechAge::Starfaring, 1.f, 0.f, false), 0.06 },
	};
	for (const FCase& C : Cases)
	{
		const bool bGrid = C.Civ.Ways() == EWayStyle::Grid;
		auto Painted = [&](const FVector& At) { return SlonkCities::PaintedWayCm(P, C.Civ, At.GetSafeNormal()); };
		TArray<FTownSite> Built;
		int32 Buildings = 0, OnWay = 0, Near = 0, Fronting = 0, WithWays = 0, WaysTowns = 0, WithRoads = 0, RoadTowns = 0;
		TSet<uint32> Seen;
		// The early peoples' villages are small and cheap: twice as many of them.
		const int32 MaxTowns = C.Civ.Age <= ETechAge::Iron ? 16 : 8;
		for (int32 i = 0; i < 120 && Built.Num() < MaxTowns; ++i)
		{
			const FVector Dir = Fib(i * 11 + 5, 1320);
			if (SlonkTerrain::SampleStructure(P, Dir, 2.0e5).bWater) { continue; }
			TArray<FTownSite> Sites;
			SlonkCities::EnumerateTowns(P, C.Civ, Dir * P.RadiusCm, 6.0e5, Sites, 8);
			for (const FTownSite& T : Sites)
			{
				if (T.bCliff || Seen.Contains(T.Seed) || Built.Num() >= MaxTowns) { continue; }
				Seen.Add(T.Seed);
				Built.Add(T);
				TArray<FTownBuilding> ByKind[(int32)EBuildingKind::Count];
				SlonkCities::BuildTown(P, C.Civ, T, ByKind, 2500);
				int32 TownBuildings = 0;
				for (int32 k = 0; k < (int32)EBuildingKind::Count; ++k) { TownBuildings += ByKind[k].Num(); }
				const double Step = bGrid ? 150.0 : 100.0;
				for (int32 k = 0; k < (int32)EBuildingKind::Count; ++k)
				{
					for (const FTransform& Xf : ByKind[k])
					{
						++Buildings;
						const FVector Ctr = Xf.GetLocation().GetSafeNormal() * P.RadiusCm;
						const FVector X = Xf.GetRotation().GetAxisX(), Y = Xf.GetRotation().GetAxisY();
						const double W = Xf.GetScale3D().X * 100.0, D = Xf.GetScale3D().Y * 100.0;
						const int32 Nx = FMath::Max(1, FMath::CeilToInt(W / Step)), Ny = FMath::Max(1, FMath::CeilToInt(D / Step));
						bool bOn = false;
						for (int32 a = 0; a <= Nx && !bOn; ++a)
						{
							for (int32 b = 0; b <= Ny && !bOn; ++b) { bOn = Painted(Ctr + X * ((a / (double)Nx - 0.5) * W) + Y * ((b / (double)Ny - 0.5) * D)) < 0.0; }
						}
						OnWay += bOn ? 1 : 0;
						// A village house within a few metres of a lane: the clearance's slope at its front, from the painted
						// ways (a metre each way across the ground), against its front's direction.
						if (C.Civ.Age == ETechAge::Iron && (EBuildingKind)k == EBuildingKind::House)
						{
							const FVector Front = Ctr - Y * (D * 0.5);
							if (Painted(Front) < 500.0)
							{
								++Near;
								const FVector Up = Front.GetSafeNormal();
								const FVector E = FVector::CrossProduct(FVector::ZAxisVector, Up).GetSafeNormal(), N = FVector::CrossProduct(Up, E);
								const FVector Grad = E * (Painted(Front + E * 100.0) - Painted(Front - E * 100.0)) + N * (Painted(Front + N * 100.0) - Painted(Front - N * 100.0));
								Fronting += FVector::DotProduct(-Y, -Grad.GetSafeNormal()) > 0.82 ? 1 : 0;
							}
						}
					}
				}
				// Its own ways' share of its ground (a 4 m grid over it; a hamlet's is small whatever its point's weight,
				// a village's under 400 m), and the roads leaving it (how often a ring 30% beyond its edge goes onto one).
				const FVector Up = T.Dir;
				const FVector E = FVector::CrossProduct(FVector::ZAxisVector, Up).GetSafeNormal(), N = FVector::CrossProduct(Up, E);
				const double Rad = C.Civ.Age == ETechAge::Stone ? FMath::Min(T.RadiusCm, 18000.0) : C.Civ.Age == ETechAge::Iron ? FMath::Min(T.RadiusCm, 40000.0) : T.RadiusCm;
				// (Of the towns built: a point the walk finds but whose ground at the surface is all another's builds nothing.)
				if (C.MinShare > 0.0 && TownBuildings >= 10 && CliffRoll(T.Seed) >= C.Civ.CliffAffinity)
				{
					int32 Ground = 0, Way = 0;
					for (double u = -Rad; u <= Rad; u += 400.0)
					{
						for (double v = -Rad; v <= Rad; v += 400.0)
						{
							if (u * u + v * v > Rad * Rad) { continue; }
							++Ground;
							Way += Painted(T.LocalCm + E * u + N * v) < 0.0 ? 1 : 0;
						}
					}
					++WaysTowns;
					WithWays += Way >= Ground * C.MinShare ? 1 : 0;
					if (Way < Ground * C.MinShare)
					{
						// What the material paints there instead, to say why.
						AddInfo(FString::Printf(TEXT("  %s town %u (%d buildings, radius %.0f m) has few ways: at its centre %s"), C.Name, T.Seed, TownBuildings, T.RadiusCm / 100.0, *SlonkCities::DescribePaint(P, C.Civ, T.Dir)));
					}
				}
				{
					// (A city's ground is a disc no road crosses; a road comes up to it, as to a town's edge.)
					const double Rr = T.RadiusCm * (T.bCity ? 1.15 : 1.3);
					const int32 Steps = FMath::CeilToInt(2.0 * PI * Rr / 250.0);
					int32 Crossings = 0;
					bool bWas = false;
					for (int32 s = 0; s <= Steps; ++s)
					{
						const double A = 2.0 * PI * s / Steps;
						const bool bOnRoad = Painted(T.LocalCm + (E * FMath::Cos(A) + N * FMath::Sin(A)) * Rr) < 0.0;
						Crossings += bOnRoad && !bWas && s > 0 ? 1 : 0;
						bWas = bOnRoad;
					}
					++RoadTowns;
					WithRoads += Crossings > 0 ? 1 : 0;
				}
			}
		}
		AddInfo(FString::Printf(TEXT("%s: %d towns, %d buildings, %d on a way; %d of %d towns with ways of their own; %d of %d towns with a road leaving; %d of %d houses near a lane fronting onto it"),
			C.Name, Built.Num(), Buildings, OnWay, WithWays, WaysTowns, WithRoads, RoadTowns, Fronting, Near));
		TestTrue(FString::Printf(TEXT("the %s people build towns"), C.Name), Buildings > 20);
		TestEqual(FString::Printf(TEXT("no %s building stands on a way"), C.Name), OnWay, 0);
		if (WaysTowns > 0) { TestTrue(FString::Printf(TEXT("most %s towns have ways of their own"), C.Name), WithWays * 4 >= WaysTowns * 3); }
		// A hamlet's people live at a third of the points, so its neighbours are few; the rest have roads to most.
		TestTrue(FString::Printf(TEXT("roads leave the %s towns"), C.Name), C.Civ.Age == ETechAge::Stone ? WithRoads > 0 : WithRoads * 5 >= RoadTowns * 2);
		if (Near > 0) { TestTrue(TEXT("a village's houses front onto their lanes"), Fronting * 10 >= Near * 8); }
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkCitiesCliffTownsTest, "Slonk.Cities.CliffTowns", SLONK_TEST_FLAGS)
bool FSlonkCitiesCliffTownsTest::RunTest(const FString& Parameters)
{
	// A desert's cliff dwellers build into the walls of its scarps and canyons: at the foot of each rise, each house
	// on the ground at every corner, or on the footing carried down to the ground at its front, or on the house below
	// it (the early ages climb two and three storeys); the ground floors' backs set into the rise at both rear
	// corners. A grown people's pods hold to the rock, on the ledges and the faces (those on a face cling to it, over
	// the drop below, as they are grown to). And the towns of a stretch of
	// cliffs keep to their own walls: no two build on each other.
	const FPlanetTerrainParams P = Deserty();
	for (const bool bGrown : { false, true })
	{
		const FCivilization Civ = bGrown ? SlonkCivs::Make(ETechAge::Starfaring, 1.f, 1.f, true) : SlonkCivs::Make(ETechAge::Iron, 0.f, 1.f, true);
		const TCHAR* Who = bGrown ? TEXT("grown") : TEXT("iron-age");
		FTownSite Town;
		if (!FindTown(P, Civ, true, Town)) { AddError(FString::Printf(TEXT("the %s people built no town into a cliff"), Who)); continue; }
		TArray<FTownBuilding> ByKind[(int32)EBuildingKind::Count];
		SlonkCities::BuildTown(P, Civ, Town, ByKind, 2500);
		FBuilt Built(P.RadiusCm);
		Built.Add(ByKind, 0);
		int32 Total = 0, OnOther = 0, Corners = 0, Hang = 0, Ground = 0, IntoRock = 0;
		for (int32 i = 0; i < Built.All.Num(); ++i)
		{
			const FBuilt::FB& B = Built.All[i];
			if (B.Kind != EBuildingKind::Footing && B.Kind != EBuildingKind::Fire) { ++Total; }
			const bool bOn = Built.OnAnother(i);
			// A ground floor: on the ground or on its footing (not a storey on a house, nor the footing itself).
			bool bOnFooting = false;
			Built.ForNear(i, [&](int32 j) { bOnFooting = bOnFooting || (Built.All[j].Kind == EBuildingKind::Footing && FBuilt::StandsOn(B, Built.All[j])); });
			if (B.Kind != EBuildingKind::Footing && B.Kind != EBuildingKind::Fire && (!bOn || bOnFooting))
			{
				++Ground;
				const bool bLeft = SlonkTerrain::Sample(P, Built.Corner(i, -1.0, 1.0), 400.0).HeightCm > B.Foot + 150.0;
				const bool bRight = SlonkTerrain::Sample(P, Built.Corner(i, 1.0, 1.0), 400.0).HeightCm > B.Foot + 150.0;
				IntoRock += bLeft && bRight ? 1 : 0;
			}
			if (bOn) { ++OnOther; continue; }
			for (const double Sx : { -1.0, 1.0 }) for (const double Sy : { -1.0, 1.0 })
			{
				++Corners;
				Hang += B.Foot > SlonkTerrain::Sample(P, Built.Corner(i, Sx, Sy), 400.0).HeightCm + 150.0 ? 1 : 0;
			}
		}
		AddInfo(FString::Printf(TEXT("%s: a cliff town of %d buildings (%s): %d on a footing or a storey; %d of %d corners on the ground hang over it; %d of %d ground floors with both rear corners in the rock"),
			Who, Total, *KindList(KindsOf(ByKind)), OnOther, Hang, Corners, IntoRock, Ground));
		TestTrue(FString::Printf(TEXT("the %s cliff town has buildings"), Who), Total >= 10);
		if (!bGrown)
		{
			TestTrue(TEXT("no corner hangs over the drop (no more than one in fifty, 1.5 m)"), Hang * 50 <= Corners);
			TestTrue(TEXT("the ground floors are set into the rock behind, at both corners"), IntoRock * 10 >= Ground * 9);
			TestTrue(TEXT("their houses are adobe"), ByKind[(int32)EBuildingKind::Pueblo].Num() > 0);
		}
		else
		{
			TestTrue(TEXT("a grown people's cliff town is pods"), ByKind[(int32)EBuildingKind::Pod].Num() == Total);
			TestTrue(TEXT("held to the rock"), IntoRock * 10 >= Ground * 5);
		}

		// Every town round it, built: none in another's (two towns took the same wall before each kept to its cell).
		TArray<FTownSite> Near;
		SlonkCities::EnumerateTowns(P, Civ, Town.LocalCm, 1.5e6, Near, 60);
		FBuilt Area(P.RadiusCm);
		int32 CliffTowns = 0;
		for (int32 t = 0; t < Near.Num(); ++t)
		{
			TArray<FTownBuilding> One[(int32)EBuildingKind::Count];
			SlonkCities::BuildTown(P, Civ, Near[t], One, 2500);
			Area.Add(One, t);
			CliffTowns += Near[t].bCliff ? 1 : 0;
		}
		const int32 Across = Area.Overlaps(true);
		AddInfo(FString::Printf(TEXT("%s: %d towns within 15 km (%d in the cliffs), %d buildings; %d pairs of two towns' buildings in each other"), Who, Near.Num(), CliffTowns, Area.All.Num(), Across));
		TestTrue(FString::Printf(TEXT("the %s people build several towns into the cliffs there"), Who), CliffTowns >= 2);
		TestEqual(FString::Printf(TEXT("no %s town builds in another"), Who), Across, 0);
	}
	return true;
}

namespace
{
	/** The settlement points' hash, cell by cell: the test's own. */
	uint32 PointHash(int32 X, int32 Y, int32 Z, int32 Level)
	{
		uint32 H = (uint32)(X & 4095) * 73856093u ^ (uint32)(Y & 4095) * 19349663u ^ (uint32)(Z & 4095) * 83492791u ^ (0x9e3779b9u + (uint32)Level * 0x85ebca6bu);
		H = (H ^ (H >> 13)) * 0x5bd1e995u;
		return H ^ (H >> 15);
	}
	FVector3f PointJitter(uint32 H) { return FVector3f((H & 0x3ffu) / 1023.f, ((H >> 10) & 0x3ffu) / 1023.f, ((H >> 20) & 0x3ffu) / 1023.f); }
	/** The points of a level the material keeps about a pixel, less the pixel, in cells, and their weight at a settlement's
	 *  point: its regionP or clusterP and its SlonkWeightNear, in float. A hand copy: Slonk.Cities.Weights ties it to the
	 *  script by the CRC of the function's text and by the two lines that keep the points. */
	struct FMaterialPoints
	{
		TArray<FVector3f, TInlineAllocator<16>> Pts;
		int32 Level;
		FMaterialPoints(const FVector& PixelCm, int32 InLevel) : Level(InLevel)
		{
			const FVector Q = PixelCm / (Level == 0 ? 2560000.0 : 640000.0) - FVector(0.5, 0.5, 0.5);
			const FIntVector Fl(FMath::FloorToInt32(Q.X), FMath::FloorToInt32(Q.Y), FMath::FloorToInt32(Q.Z));
			const FVector3f Fr(Q - FVector(Fl.X, Fl.Y, Fl.Z));
			for (int32 i = 0; i < 27; ++i)
			{
				const FIntVector Off(i % 3 - 1, (i / 3) % 3 - 1, i / 9 - 1);
				const uint32 H = PointHash(Fl.X + Off.X, Fl.Y + Off.Y, Fl.Z + Off.Z, Level);
				if ((H >> 30) >= 3u) { continue; }
				const FVector3f Dp = FVector3f(Off.X, Off.Y, Off.Z) + PointJitter(H) - Fr;
				if (Dp.SizeSquared() < (Level == 0 ? 0.93f : 0.83f)) { Pts.Add(Dp); }
			}
		}
		float At(const FVector& RelCm) const
		{
			const FVector3f Rel(RelCm / (Level == 0 ? 2560000.0 : 640000.0));
			const float From = Level == 0 ? 0.05f : 0.02f, To = Level == 0 ? 0.7f : 0.5f;
			float Best = To;
			for (int32 i = 0; i < FMath::Min(Pts.Num(), 12); ++i) { Best = FMath::Min(Best, (Pts[i] + Rel).SizeSquared()); }
			return 1.f - FMath::SmoothStep(From, To, Best);
		}
	};
	/** How the ground is lit at a place on the sea-level sphere by a people of some density, before the land's own gating: the
	 *  material's settled, by the weights of the nearest point of each level and of the nearest one that is lived at. */
	double MaterialLight(const FVector& X, float Density)
	{
		double Any[3] = {}, Kept[3] = {};
		for (int32 Level = 1; Level <= 2; ++Level)
		{
			const FVector Q = X / (Level == 1 ? 640000.0 : 160000.0) - FVector(0.5, 0.5, 0.5);
			const FIntVector Fl(FMath::FloorToInt32(Q.X), FMath::FloorToInt32(Q.Y), FMath::FloorToInt32(Q.Z));
			double Near = 9.0, NearKept = 9.0;
			for (int32 k = 0; k < 27; ++k)
			{
				const FIntVector C = Fl + FIntVector(k % 3 - 1, (k / 3) % 3 - 1, k / 9 - 1);
				const uint32 H = PointHash(C.X, C.Y, C.Z, Level);
				if ((H >> 30) >= 3u) { continue; }
				const double Dd = (FVector(C.X, C.Y, C.Z) + FVector(PointJitter(H)) - Q).SizeSquared();
				Near = FMath::Min(Near, Dd);
				uint32 K = H ^ (0xD5u + 0x9e3779b9u + (H << 6) + (H >> 2));
				K = (K ^ (K >> 13)) * 0x5bd1e995u; K ^= K >> 15;
				if ((K & 0xffffu) / 65535.f <= Density) { NearKept = FMath::Min(NearKept, Dd); }
			}
			const double From = Level == 1 ? 0.02 : 0.03, To = Level == 1 ? 0.5 : 0.3;
			Any[Level] = 1.0 - FMath::SmoothStep(From, To, Near);
			Kept[Level] = 1.0 - FMath::SmoothStep(From, To, NearKept);
		}
		const double Region = SlonkCities::SettleWeightAt(X, 0);
		return Region * FMath::Max(Any[1] * Kept[2], Kept[1] * Any[2] * FMath::SmoothStep(0.25, 0.45, Region));
	}
	/** The function FMaterialPoints::At copies, as terrain_material.py has it now, each line trimmed; and the script. */
	FString MaterialSettleBlock(FString& OutScript)
	{
		if (!FFileHelper::LoadFileToString(OutScript, *FPaths::Combine(FPaths::ProjectDir(), TEXT("../tools/planet_materials/terrain_material.py")))) { return FString(); }
		TArray<FString> Lines;
		OutScript.ParseIntoArrayLines(Lines, false);
		FString Block;
		for (const FString& L : Lines)
		{
			if (Block.IsEmpty() && !L.StartsWith(TEXT("float SlonkWeightNear("))) { continue; }
			Block += L.TrimStartAndEnd() + TEXT("\n");
			if (L.StartsWith(TEXT("}"))) { return Block; }
		}
		return FString();
	}
	constexpr uint32 MaterialSettleBlockCrc = 0x417a17e6u;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkCitiesWeightsTest, "Slonk.Cities.Weights", SLONK_TEST_FLAGS)
bool FSlonkCitiesWeightsTest::RunTest(const FString& Parameters)
{
	// The settlements' weights: by the nearest point of their level wherever its cell lies about the one asked in, so they rise
	// and fall smoothly and no town's light, road or streets end in a line; and the material's the same as the builders'.
	const FPlanetTerrainParams P = Earthish();
	const double CellCm[2] = { 2560000.0, 640000.0 }, From[2] = { 0.05, 0.02 }, To[2] = { 0.7, 0.5 };
	FRandomStream Rng(4711);
	for (int32 Level = 0; Level < 2; ++Level)
	{
		const double Cell = CellCm[Level];
		int32 Wrong = 0, Counted = 0;
		double WorstStep = 0.0;
		for (int32 i = 0; i < 20000; ++i)
		{
			const FVector X = Fib(i, 20000) * (P.RadiusCm + Rng.FRandRange(-0.5f, 0.5f) * Cell);
			const FVector Q = X / Cell - FVector(0.5, 0.5, 0.5);
			const FIntVector Fl(FMath::FloorToInt32(Q.X), FMath::FloorToInt32(Q.Y), FMath::FloorToInt32(Q.Z));
			// Every point of the 125 cells about it.
			double Best = 9.0;
			for (int32 z = -2; z <= 2; ++z) { for (int32 y = -2; y <= 2; ++y) { for (int32 x = -2; x <= 2; ++x)
			{
				const uint32 H = PointHash(Fl.X + x, Fl.Y + y, Fl.Z + z, Level);
				if ((H >> 30) >= 3u) { continue; }
				const FVector Pt = FVector(Fl.X + x, Fl.Y + y, Fl.Z + z) + FVector((H & 0x3ffu) / 1023.0, ((H >> 10) & 0x3ffu) / 1023.0, ((H >> 20) & 0x3ffu) / 1023.0);
				Best = FMath::Min(Best, FVector::DistSquared(Pt, Q));
			} } }
			const float W = SlonkCities::SettleWeightAt(X, Level);
			Counted += W > 0.f ? 1 : 0;
			Wrong += FMath::Abs(W - (1.0 - FMath::SmoothStep(From[Level], To[Level], Best))) > 1.0e-4 ? 1 : 0;
		}
		// Along the ground, 10 m at a time: no faster than the weight falls away from one point (4.5 a cell at the most).
		for (int32 w = 0; w < 40; ++w)
		{
			const FVector D = Fib(w * 5 + 2, 200);
			const FVector T = FVector::CrossProduct(D, FMath::Abs(D.Z) < 0.9 ? FVector::ZAxisVector : FVector::XAxisVector).GetSafeNormal();
			float Was = SlonkCities::SettleWeightAt(D * P.RadiusCm, Level);
			for (int32 s = 1; s <= 6000; ++s)
			{
				const float Now = SlonkCities::SettleWeightAt((D * P.RadiusCm + T * (s * 1000.0)).GetSafeNormal() * P.RadiusCm, Level);
				WorstStep = FMath::Max(WorstStep, (double)FMath::Abs(Now - Was));
				Was = Now;
			}
		}
		AddInfo(FString::Printf(TEXT("level %d: %d of 20000 points in reach of one of the level's, %d weighed other than by the nearest; at the most %.4f in 10 m of ground"), Level, Counted, Wrong, WorstStep));
		TestEqual(FString::Printf(TEXT("level %d weighed by the nearest point there is"), Level), Wrong, 0);
		TestTrue(FString::Printf(TEXT("level %d: no step in the weight along the ground"), Level), WorstStep < 4.5 * 1000.0 / Cell + 1.0e-4);
	}
	// The material's, from the few points it keeps about a pixel: at every city's point near enough for its ground to reach the
	// pixel, or a town within a town's cell of it, and at every town's point within that cell, the same weight; at any
	// other's too little for one.
	{
		int32 Cities = 0, Towns = 0, Unlike = 0, Over = 0, Most = 0;
		for (int32 i = 0; i < 30000; ++i)
		{
			const FVector Up = Fib(i, 30000), X = Up * P.RadiusCm;
			const FMaterialPoints Regions(X, 0), Clusters(X, 1);
			Most = FMath::Max3(Most, Regions.Pts.Num(), Clusters.Pts.Num());
			Over += Regions.Pts.Num() > 12 || Clusters.Pts.Num() > 12 ? 1 : 0;
			for (int32 Level = 1; Level <= 2; ++Level)
			{
				const double Cell = Level == 1 ? 640000.0 : 160000.0;
				const FVector Q = X / Cell - FVector(0.5, 0.5, 0.5);
				const FIntVector Fl(FMath::FloorToInt32(Q.X), FMath::FloorToInt32(Q.Y), FMath::FloorToInt32(Q.Z));
				for (int32 k = 0; k < 27; ++k)
				{
					const FIntVector C = Fl + FIntVector(k % 3 - 1, (k / 3) % 3 - 1, k / 9 - 1);
					const uint32 H = PointHash(C.X, C.Y, C.Z, Level);
					if ((H >> 30) >= 3u) { continue; }
					const FVector Pt = (FVector(C.X, C.Y, C.Z) + FVector(PointJitter(H)) + FVector(0.5, 0.5, 0.5)) * Cell, Rel = X - Pt;
					const double Off = FVector::DotProduct(Rel, Up), Across = (Rel - Up * Off).Size();
					if (FMath::Abs(Off) > 0.9 * Cell || Across >= Cell) { continue; }
					const float Region = SlonkCities::SettleWeightAt(Pt, 0);
					if (Level == 1)
					{
						const bool bCity = Region >= 0.35f && Across < 640000.0 * (0.25 + 0.2 * Region) + 270000.0;
						Cities += bCity ? 1 : 0;
						const float Its = Regions.At(Rel);
						Unlike += bCity ? (FMath::Abs(Its - Region) > 1.0e-3f ? 1 : 0) : (Its > Region + 1.0e-3f ? 1 : 0);
						continue;
					}
					const float Strength = Region * SlonkCities::SettleWeightAt(Pt, 1), Its = Regions.At(Rel) * Clusters.At(Rel);
					Towns += Strength >= 0.3f ? 1 : 0;
					Unlike += Strength >= 0.3f ? (FMath::Abs(Its - Strength) > 1.0e-3f ? 1 : 0) : (Its > Strength + 1.0e-3f ? 1 : 0);
				}
			}
		}
		AddInfo(FString::Printf(TEXT("about 30000 pixels: %d times a city's point and %d a town's near enough to matter, %d weighed otherwise by the material; it keeps %d points about one at the most, more than it has room for at %d"), Cities, Towns, Unlike, Most, Over));
		TestTrue(TEXT("settlements about the pixels to weigh"), Cities > 10000 && Towns > 10000);
		TestEqual(TEXT("the material weighs every settlement that matters as its builders do"), Unlike, 0);
		TestEqual(TEXT("it has room for the points about any pixel"), Over, 0);
	}
	FString Script;
	const FString Block = MaterialSettleBlock(Script);
	const uint32 BlockCrc = FCrc::StrCrc32(*Block);
	AddInfo(FString::Printf(TEXT("terrain_material.py's SlonkWeightNear: %d characters, CRC 0x%08x (0x%08x when the copy was made)"), Block.Len(), BlockCrc, MaterialSettleBlockCrc));
	TestTrue(TEXT("the float copy is of the material's SlonkWeightNear as it stands"), !Block.IsEmpty() && BlockCrc == MaterialSettleBlockCrc);
	TestTrue(TEXT("and keeps the points the material does"), Script.Contains(TEXT("if (kw == 0 && dd < 0.93 && nRegionP < 12) { regionP[nRegionP] = dp; nRegionP++; }"))
		&& Script.Contains(TEXT("if (kw == 1 && dd < 0.83 && nClusterP < 12) { clusterP[nClusterP] = dp; nClusterP++; }")));
	// The towns' lights rise and fall smoothly too, however few of the points are lived at: nowhere a step along the ground, as
	// where a light was cut half way to an empty neighbour's point. (5 m at a time: it can fall by 0.022 in that at the most, and was seen to by 0.014.)
	for (const float Density : { 0.35f, 0.6f, 1.f })
	{
		double Worst = 0.0;
		int32 Lit = 0;
		for (int32 w = 0; w < 30; ++w)
		{
			const FVector D = Fib(w * 7 + 4, 210);
			const FVector T = FVector::CrossProduct(D, FMath::Abs(D.Z) < 0.9 ? FVector::ZAxisVector : FVector::XAxisVector).GetSafeNormal();
			double Was = MaterialLight(D * P.RadiusCm, Density);
			for (int32 s = 1; s <= 8000; ++s)
			{
				const double Now = MaterialLight((D * P.RadiusCm + T * (s * 500.0)).GetSafeNormal() * P.RadiusCm, Density);
				Worst = FMath::Max(Worst, FMath::Abs(Now - Was));
				Lit += Now > 0.05 ? 1 : 0;
				Was = Now;
			}
		}
		AddInfo(FString::Printf(TEXT("settled at %.2f of their points: %d of 240000 places lit, at the most %.4f more or less in 5 m of ground"), Density, Lit, Worst));
		TestTrue(FString::Printf(TEXT("no light cut off along a line, settled at %.2f"), Density), Lit > 5000 && Worst < 0.025);
	}
	TestTrue(TEXT("the lights are the material's"), Script.Contains(TEXT("float settled = lit * region * max(cluster * townK, clusterK * town * smoothstep(0.25, 0.45, region));")));
	const FString Unix = Script.Replace(TEXT("\r\n"), TEXT("\n"));
	// (Every cell's points taken, not those of one side alone, and each weight from its own.)
	for (const TCHAR* Line : {
		TEXT("\n            dmin[kw] = min(dmin[kw], dd);\n"),
		TEXT("if (SlonkU(SlonkMix(hw, 0xD5u)) <= SettleDensity) { dkept[kw] = min(dkept[kw], dd); }"),
		TEXT("region = 1.0 - smoothstep(0.05, 0.7, dmin[0]);"),
		TEXT("cluster = 1.0 - smoothstep(0.02, 0.5, dmin[1]);"),
		TEXT("town = 1.0 - smoothstep(0.03, 0.3, dmin[2]);"),
		TEXT("clusterK = 1.0 - smoothstep(0.02, 0.5, dkept[1]);"),
		TEXT("townK = 1.0 - smoothstep(0.03, 0.3, dkept[2]);"),
		TEXT("[loop] for (int iw = 0; iw < 27; iw++)\n        {\n            int3 off = int3(iw % 3, (iw / 3) % 3, iw / 9) - 1;\n            int3 cwk = (flw + off) & 4095;") })
	{
		TestTrue(FString::Printf(TEXT("the material still has: %s"), *FString(Line).TrimStartAndEnd().Left(90)), Unix.Contains(Line));
	}
	// (And the rules the clearings and the roads by a weak point share with SlonkCities, ClearingAt's and PaintAt's.)
	TestTrue(TEXT("the material lists the cities ClearingAt does"), Script.Contains(TEXT("if (nCity < 6 && length(relU) < cr + 270000.0)")));
	TestTrue(TEXT("and cuts the road by a point as PaintAt does"), Script.Contains(TEXT("townS = townS >= 0.3 ? townS : 0.0;")));
	// From far off the forest thins by the share of the ground its people clear, taken over the whole world (the material's
	// farOff): what the clearings themselves come to there.
	for (const float Density : { 0.35f, 0.6f, 0.85f, 1.f })
	{
		FCivilization Civ = SlonkCivs::Colonists();
		Civ.Density = Density;
		double Sum = 0.0;
		constexpr int32 N = 30000;
		for (int32 i = 0; i < N; ++i) { Sum += SlonkCities::ClearingAt(P, Civ, Fib(i, N)); }
		const double Said = 1.0 - FMath::Exp(-0.87 * Density);
		AddInfo(FString::Printf(TEXT("settled at %.2f of their points, the people clear %.3f of the ground; from far off the material thins its forest by %.3f"), Density, Sum / N, Said));
		TestTrue(FString::Printf(TEXT("as much forest cleared from far off as near by, settled at %.2f"), Density), FMath::Abs(Sum / N - Said) < 0.03);
	}
	TestTrue(TEXT("the material's share cleared from far off is the one tried here"), Script.Contains(TEXT("(1.0 - exp(-0.87 * SettleDensity))")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkCitiesClearingsTest, "Slonk.Cities.Clearings", SLONK_TEST_FLAGS)
bool FSlonkCitiesClearingsTest::RunTest(const FString& Parameters)
{
	// The forest's clearings round the settlements (the terrain material's, mirrored for the scatter's trees): a
	// settlement's own ground cleared but for its parks, then its fields, out to an edge that wanders in and out round it
	// rather than a circle, with none of its parks' trees over them; a city keeps some of its forest as parks and unbuilt
	// ground, and builds nothing in them.
	const FPlanetTerrainParams P = Earthish();
	const FCivilization Civ = SlonkCivs::Colonists();
	TArray<FTownSite> Sites;
	for (int32 i = 0; i < 400 && Sites.Num() < 6; ++i)
	{
		const FVector Dir = Fib(i * 11 + 5, 4400);
		if (SlonkTerrain::SampleStructure(P, Dir, 2.0e5).bWater) { continue; }
		TArray<FTownSite> Towns;
		SlonkCities::EnumerateTowns(P, Civ, Dir * P.RadiusCm, 2.0e6, Towns, 12);
		for (const FTownSite& T : Towns) { if (!T.bCliff && Sites.Num() < 6 && !Sites.ContainsByPredicate([&](const FTownSite& O) { return O.Seed == T.Seed; })) { Sites.Add(T); } }
	}
	TestTrue(TEXT("open-ground settlements found to clear round"), Sites.Num() >= 3);
	// Cut in full on any ground a town may be founded on (a slope of 1 in 4 at the most, 2 km up); none on a steep hillside, nor
	// high up, where the point it goes by has no town. (A town's own steeper ground: Slonk.Land.Shape, on hills.)
	auto Drawn = [](double Tan) { return 1.0 - 1.0 / FMath::Sqrt(1.0 + Tan * Tan); };
	TestTrue(TEXT("cleared in full wherever a town may be founded"), SlonkScatter::ClearedFor(Drawn(0.24), 1.99e5) > 0.999);
	TestTrue(TEXT("not at all on a steep hillside, nor where it is too high for one"), SlonkScatter::ClearedFor(Drawn(0.45), 1.0e4) == 0.0 && SlonkScatter::ClearedFor(0.0, 2.5e5) == 0.0);
	// No clearing cut off along a line: out from each of many settlements, past its forest's edge, no step in the clearing. (Looked for a cell too far on, one town in twelve was missed past a line half a cell off.)
	{
		int32 Towns = 0, Cut = 0, Steps = 0;
		TSet<uint32> Seen;
		for (int32 i = 0; i < 1200 && Towns < 60; ++i)
		{
			const FVector Dir = Fib(i * 7 + 3, 8400);
			if (SlonkTerrain::SampleStructure(P, Dir, 2.0e5).bWater) { continue; }
			TArray<FTownSite> Near;
			SlonkCities::EnumerateTowns(P, Civ, Dir * P.RadiusCm, 2.0e6, Near, 6);
			for (const FTownSite& T : Near)
			{
				if (Seen.Contains(T.Seed) || Towns >= 60) { continue; }
				Seen.Add(T.Seed); ++Towns;
				FVector E = FVector::CrossProduct(FVector::ZAxisVector, T.Dir).GetSafeNormal();
				if (E.IsNearlyZero()) { E = FVector::XAxisVector; }
				const FVector N = FVector::CrossProduct(T.Dir, E);
				const double Out = 2.0 * (T.RadiusCm * 1.05 + 2500.0);
				for (int32 a = 0; a < 16; ++a)
				{
					const FVector Way = E * FMath::Cos(UE_DOUBLE_TWO_PI * a / 16.0) + N * FMath::Sin(UE_DOUBLE_TWO_PI * a / 16.0);
					float Was = -1.f;
					bool bCut = false;
					for (double Rcm = 0.4 * Out; Rcm < Out; Rcm += 1000.0)
					{
						auto ClearAt = [&](double Cm) { return SlonkCities::ClearingAt(P, Civ, (T.Dir * P.RadiusCm + Way * Cm).GetSafeNormal()); };
						const float Now = ClearAt(Rcm);
						if (Was >= 0.f && FMath::Abs(Now - Was) > 0.4f)
						{
							// (A village's forest may close in within 20 m; a line is a step however near it is looked at: to 4 cm.)
							double In = Rcm - 1000.0, Past = Rcm;
							float A = Was, B = Now;
							for (int32 k = 0; k < 8; ++k)
							{
								const double Mid = 0.5 * (In + Past);
								const float M = ClearAt(Mid);
								if (FMath::Abs(M - A) > FMath::Abs(B - M)) { Past = Mid; B = M; } else { In = Mid; A = M; }
							}
							bCut |= FMath::Abs(B - A) > 0.3f;
						}
						Was = Now; ++Steps;
					}
					Cut += bCut ? 1 : 0;
				}
			}
		}
		AddInfo(FString::Printf(TEXT("%d of %d ways out of %d settlements cut across by a line (%d steps of 10 m)"), Cut, Towns * 16, Towns, Steps));
		TestTrue(TEXT("no clearing ends in a line"), Towns >= 40 && Cut == 0);
	}
	for (const FTownSite& T : Sites)
	{
		const double Rb = T.RadiusCm * 1.05 + 2500.0;
		FVector E = FVector::CrossProduct(FVector::ZAxisVector, T.Dir).GetSafeNormal();
		if (E.IsNearlyZero()) { E = FVector::XAxisVector; }
		const FVector N = FVector::CrossProduct(T.Dir, E);
		auto At = [&](double A, double Rcm) { return (T.Dir * P.RadiusCm + (E * FMath::Cos(A) + N * FMath::Sin(A)) * Rcm).GetSafeNormal(); };
		// Cleared but for its parks, at its heart and all over its own ground.
		auto Cleared = [&](const FVector& D) { return SlonkCities::ClearingAt(P, Civ, D) >= 0.99f * (1.f - SlonkCities::ParkAt(P, T, D)) - 0.01f; };
		TestTrue(FString::Printf(TEXT("%s %u: cleared at its heart, but for a park"), T.bCity ? TEXT("city") : TEXT("town"), T.Seed), Cleared(T.Dir));
		// Round it, and where the clearing falls to half, how far out, by bearing.
		double Lo = 1.0e30, Hi = 0.0;
		bool bOwnCleared = true, bRimCleared = true;
		for (int32 a = 0; a < 48; ++a)
		{
			const double A = UE_DOUBLE_TWO_PI * a / 48.0;
			bOwnCleared &= Cleared(At(A, Rb * 0.97));
			bRimCleared &= SlonkCities::ClearingAt(P, Civ, At(A, Rb * 1.02)) > 0.95f;
			double Edge = Rb * 2.0;
			for (double F = 1.0; F <= 2.0; F += 0.01)
			{
				if (SlonkCities::ClearingAt(P, Civ, At(A, Rb * F)) < 0.5f) { Edge = Rb * F; break; }
			}
			Lo = FMath::Min(Lo, Edge); Hi = FMath::Max(Hi, Edge);
		}
		AddInfo(FString::Printf(TEXT("%s %u, %.0f m across: the forest's edge %.2f to %.2f of its ground's radius"), T.bCity ? TEXT("city") : TEXT("town"), T.Seed, Rb * 2.0 / 100.0, Lo / Rb, Hi / Rb));
		TestTrue(FString::Printf(TEXT("%u: its own ground cleared but for its parks"), T.Seed), bOwnCleared);
		TestTrue(FString::Printf(TEXT("%u: its fields clear of its parks' trees all round"), T.Seed), bRimCleared);
		TestTrue(FString::Printf(TEXT("%u: the forest's edge stands outside its ground"), T.Seed), Lo > Rb);
		TestTrue(FString::Printf(TEXT("%u: the edge wanders (not a circle)"), T.Seed), Hi - Lo > Rb * 0.12);
		if (!T.bCity) { continue; }
		// A city's parks: some of its ground, not most of it, and none of its buildings in them.
		int32 InPark = 0, Samples = 0;
		for (int32 s = 0; s < 400; ++s)
		{
			const double Rf = FMath::Sqrt((s + 0.5) / 400.0) * Rb;
			InPark += SlonkCities::ParkAt(P, T, At(UE_DOUBLE_TWO_PI * s * 0.618034, Rf)) > 0.7f ? 1 : 0;
			++Samples;
		}
		TArray<FTownBuilding> ByKind[(int32)EBuildingKind::Count];
		SlonkCities::BuildTown(P, Civ, T, ByKind, 2500);
		int32 Built = 0, BuiltInPark = 0;
		for (int32 k = 0; k < (int32)EBuildingKind::Count; ++k)
		{
			for (const FTransform& B : ByKind[k]) { ++Built; BuiltInPark += SlonkCities::ParkAt(P, T, B.GetLocation().GetSafeNormal()) > 0.3f ? 1 : 0; }
		}
		AddInfo(FString::Printf(TEXT("city %u: %d%% of its ground park or unbuilt; %d buildings, %d in a park"), T.Seed, InPark * 100 / FMath::Max(Samples, 1), Built, BuiltInPark));
		TestTrue(FString::Printf(TEXT("city %u keeps some forest"), T.Seed), InPark * 25 >= Samples);
		TestTrue(FString::Printf(TEXT("city %u is mostly built"), T.Seed), InPark * 4 <= Samples * 3);
		TestEqual(FString::Printf(TEXT("city %u builds nothing in its parks"), T.Seed), BuiltInPark, 0);
	}
	return true;
}

#endif
