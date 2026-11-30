// Slonk - automation tests for each world's rock and its stored land model (LandModel.h): the model's cells over the
// cube-sphere and across its faces' edges, its change read back smooth, the field it is added to left exactly as it
// was by a model with no change, and where each crust puts its rocks. Under "Slonk.Land."; tools/run_tests.sh runs
// them headless.

#include "Misc/AutomationTest.h"
#include "../LandModel.h"
#include "../PlanetTerrain.h"

#if WITH_DEV_AUTOMATION_TESTS

#ifndef SLONK_TEST_FLAGS
#define SLONK_TEST_FLAGS (EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
#endif

namespace SlonkLandTestHelpers
{
	/** An Earth-like world's terrain, of a crust. */
	FPlanetTerrainParams LandTestEarth(ECrust Crust = ECrust::Continental)
	{
		FPlanetTerrainParams P;
		P.Seed = FVector(3.1, 7.7, 1.3);
		P.RadiusCm = 6.371e8;
		P.ReliefCm = SlonkTerrain::ReliefForRadius(0.0016, P.RadiusCm);
		P.OceanDepthCm = SlonkTerrain::ReliefForRadius(0.0008, P.RadiusCm);
		P.Mountains = 0.6f; P.Moisture = 0.55f; P.SnowlineCm = 5.0e5;
		P.Crust = (uint8)Crust;
		return P;
	}
	/** A spread of directions over the sphere (a Fibonacci spiral). */
	FVector LandTestDir(int32 I, int32 N)
	{
		const double Z = 1.0 - 2.0 * (I + 0.5) / N;
		const double Rxy = FMath::Sqrt(FMath::Max(0.0, 1.0 - Z * Z));
		const double Phi = I * 2.399963229728653;
		return FVector(Rxy * FMath::Cos(Phi), Rxy * FMath::Sin(Phi), Z);
	}
	double LandTestSmooth(const FVector& D) { return 1.0e5 * (0.6 * D.X + 0.3 * D.Y * D.Z + 0.2 * FMath::Sin(3.0 * D.X + 1.0 * D.Y)); }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkLandGridTest, "Slonk.Land.Grid", SLONK_TEST_FLAGS)
bool FSlonkLandGridTest::RunTest(const FString& Parameters)
{
	// Every cell's middle falls back in that cell; a cell off a face's edge is the next face's cell beside it, about a
	// cell's width away; and a smooth change laid on the cells is read back close everywhere and without a jump where the
	// faces meet.
	using namespace SlonkLandTestHelpers;
	FLandModel M;
	M.N = 64;
	M.Delta.SetNumZeroed(6 * M.N * M.N);
	M.Rock.SetNumZeroed(6 * M.N * M.N);
	int32 Wrong = 0;
	for (int32 F = 0; F < 6; ++F) { for (int32 J = 0; J < M.N; ++J) { for (int32 I = 0; I < M.N; ++I) { Wrong += M.CellAt(M.CellDir(F, I, J)) == M.Index(F, I, J) ? 0 : 1; } } }
	TestEqual(TEXT("each cell's middle falls in it"), Wrong, 0);
	const double CellRad = UE_DOUBLE_PI / (2.0 * M.N);
	double FarOff = 0.0;
	for (int32 F = 0; F < 6; ++F)
	{
		for (int32 K = 0; K < M.N; ++K)
		{
			const int32 Edge[4][2] = { { -1, K }, { M.N, K }, { K, -1 }, { K, M.N } };
			for (const auto& E : Edge)
			{
				const int32 C = M.CellOff(F, E[0], E[1]);
				const int32 Fc = C / (M.N * M.N), R = C % (M.N * M.N);
				const FVector Want = M.CellDir(F, E[0], E[1]), Got = M.CellDir(Fc, R % M.N, R / M.N);
				FarOff = FMath::Max(FarOff, FMath::Acos(FMath::Clamp(FVector::DotProduct(Want, Got), -1.0, 1.0)) / CellRad);
			}
		}
	}
	AddInfo(FString::Printf(TEXT("a cell off a face's edge lands at most %.2f cells from where it should"), FarOff));
	TestTrue(TEXT("a cell off a face's edge is the next face's cell beside it"), FarOff < 1.0);
	M.SetDelta([](const FVector& D) { return (float)SlonkLandTestHelpers::LandTestSmooth(D); });
	double MaxErr = 0.0;
	for (int32 i = 0; i < 20000; ++i) { const FVector D = LandTestDir(i, 20000); MaxErr = FMath::Max(MaxErr, FMath::Abs(M.DeltaAt(D) - LandTestSmooth(D))); }
	// Along great circles, a step a twentieth of a cell: the change between steps never more than the function's own.
	double WorstStep = 0.0;
	for (int32 c = 0; c < 60; ++c)
	{
		const FVector A = LandTestDir(c * 7 + 3, 420), B = FVector::CrossProduct(A, LandTestDir(c * 11 + 5, 420)).GetSafeNormal();
		double Prev = M.DeltaAt(A), PrevTrue = LandTestSmooth(A);
		for (int32 s = 1; s <= 2000; ++s)
		{
			const double T = s * UE_DOUBLE_TWO_PI / 2000.0;
			const FVector D = A * FMath::Cos(T) + B * FMath::Sin(T);
			const double V = M.DeltaAt(D), Vt = LandTestSmooth(D);
			WorstStep = FMath::Max(WorstStep, FMath::Abs(V - Prev) - FMath::Abs(Vt - PrevTrue));
			Prev = V; PrevTrue = Vt;
		}
	}
	AddInfo(FString::Printf(TEXT("a smooth change of 1 km read back within %.1f cm; along great circles at most %.2f cm more change in a step than the function's own"), MaxErr, WorstStep));
	TestTrue(TEXT("a smooth change read back close"), MaxErr < 200.0);
	TestTrue(TEXT("and without a jump where the faces meet"), WorstStep < 30.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkLandFieldTest, "Slonk.Land.Field", SLONK_TEST_FLAGS)
bool FSlonkLandFieldTest::RunTest(const FString& Parameters)
{
	// The field with a land model: one with no change leaves it exactly as it was; one that raises the land 5 m raises
	// it 5 m everywhere, and the shallow sea it lifts out of the water is land.
	using namespace SlonkLandTestHelpers;
	FPlanetTerrainParams P = LandTestEarth();
	FPlanetTerrainParams Q = P;
	Q.Land = SlonkLand::Build(P, 32);
	FPlanetTerrainParams R = P;
	TSharedRef<FLandModel, ESPMode::ThreadSafe> Raised = SlonkLand::Build(P, 32);
	Raised->SetDelta([](const FVector&) { return 500.f; });
	R.Land = Raised;
	int32 Differ = 0, Off = 0, Lifted = 0, Shallow = 0;
	for (int32 i = 0; i < 3000; ++i)
	{
		const FVector D = LandTestDir(i, 3000);
		const FPlanetTerrainSample A = SlonkTerrain::SampleStructure(P, D, 2.0e4), B = SlonkTerrain::SampleStructure(Q, D, 2.0e4), C = SlonkTerrain::SampleStructure(R, D, 2.0e4);
		Differ += A.HeightCm != B.HeightCm || A.bWater != B.bWater || A.Rock != B.Rock || A.Wet != B.Wet || A.Ice != B.Ice ? 1 : 0;
		Off += FMath::Abs(C.HeightCm - A.HeightCm - 500.0) > 1.0e-3 ? 1 : 0;
		if (A.HeightCm < 0.0 && A.HeightCm > -500.0 && A.River <= 0.f) { ++Shallow; Lifted += C.bWater ? 0 : 1; }
	}
	AddInfo(FString::Printf(TEXT("of 3000 places: %d differ with a model of no change, %d not raised 5 m by one of 5 m; %d of %d shallows lifted out of the sea"), Differ, Off, Lifted, Shallow));
	TestEqual(TEXT("a model with no change leaves the land as it was"), Differ, 0);
	TestEqual(TEXT("a change of 5 m raises the land 5 m everywhere"), Off, 0);
	TestEqual(TEXT("and lifts the shallows out of the sea"), Lifted, Shallow);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkLandRockTest, "Slonk.Land.Rock", SLONK_TEST_FLAGS)
bool FSlonkLandRockTest::RunTest(const FString& Parameters)
{
	// Where each crust puts its rocks: on a continental world granite in the ranges' cores, basalt under the deep sea,
	// and granite, sandstone, shale, limestone and basalt all over its land; an icy world mostly ice; a rocky moon's
	// highlands anorthosite and its maria basalt; a lava world basalt and sulphur; a Mars basalt with its sediments. The
	// model's rock is the field's at each cell. And how long a world's model takes.
	using namespace SlonkLandTestHelpers;
	auto Shares = [](ECrust C, float Out[(int32)ERock::Count]) { SlonkLand::RockShares(LandTestEarth(C), 2000, Out); };
	float Cont[(int32)ERock::Count], Icy[(int32)ERock::Count], Moon[(int32)ERock::Count], Lava[(int32)ERock::Count], Mars[(int32)ERock::Count];
	Shares(ECrust::Continental, Cont); Shares(ECrust::Icy, Icy); Shares(ECrust::Lunar, Moon); Shares(ECrust::Volcanic, Lava); Shares(ECrust::Basaltic, Mars);
	FString Line;
	for (int32 r = 0; r < (int32)ERock::Count; ++r) { Line += FString::Printf(TEXT("%s%s %.0f%%"), r ? TEXT(", ") : TEXT(""), SlonkLand::Traits((ERock)r).Name, Cont[r] * 100.f); }
	AddInfo(TEXT("a continental world's land: ") + Line);
	AddInfo(FString::Printf(TEXT("ice %.0f%% of an icy world; a moon %.0f%% anorthosite, %.0f%% basalt; a lava world %.0f%% basalt, %.0f%% sulphur; a Mars %.0f%% basalt"),
		Icy[(int32)ERock::Ice] * 100.f, Moon[(int32)ERock::Anorthosite] * 100.f, Moon[(int32)ERock::Basalt] * 100.f, Lava[(int32)ERock::Basalt] * 100.f, Lava[(int32)ERock::Sulphur] * 100.f, Mars[(int32)ERock::Basalt] * 100.f));
	bool bAll = true;
	for (ERock R : { ERock::Granite, ERock::Sandstone, ERock::Shale, ERock::Limestone, ERock::Basalt }) { bAll &= Cont[(int32)R] > 0.03f; }
	TestTrue(TEXT("a continental world's land of granite, sandstone, shale, limestone and basalt"), bAll);
	TestTrue(TEXT("an icy world mostly ice"), Icy[(int32)ERock::Ice] > 0.7f);
	TestTrue(TEXT("a moon's highlands anorthosite, its maria basalt"), Moon[(int32)ERock::Anorthosite] > 0.4f && Moon[(int32)ERock::Basalt] > 0.05f);
	TestTrue(TEXT("a lava world basalt and sulphur"), Lava[(int32)ERock::Basalt] > 0.3f && Lava[(int32)ERock::Sulphur] > 0.05f);
	TestTrue(TEXT("a Mars mostly basalt"), Mars[(int32)ERock::Basalt] > 0.5f);
	// The ranges' cores and the sea floor of a continental world.
	const FPlanetTerrainParams P = LandTestEarth();
	int32 Cores = 0, CoreGranite = 0, Deep = 0, DeepBasalt = 0;
	for (int32 i = 0; i < 6000; ++i)
	{
		const FVector D = LandTestDir(i, 6000);
		const FPlanetTerrainSample S = SlonkTerrain::SampleStructure(P, D, 3.0e7);
		const ERock R = SlonkLand::RockAt(P, D, S);
		if (S.Rock > 0.6f && S.HeightCm > 0.0) { ++Cores; CoreGranite += R == ERock::Granite ? 1 : 0; }
		if (S.HeightCm < -0.3 * P.OceanDepthCm) { ++Deep; DeepBasalt += R == ERock::Basalt ? 1 : 0; }
	}
	AddInfo(FString::Printf(TEXT("granite in %d of %d of the ranges' cores; basalt under %d of %d places in the deep sea"), CoreGranite, Cores, DeepBasalt, Deep));
	TestTrue(TEXT("granite in the ranges' cores"), Cores > 20 && CoreGranite >= Cores * 0.7);
	TestTrue(TEXT("basalt under the deep sea"), Deep > 100 && DeepBasalt == Deep);
	const double T0 = FPlatformTime::Seconds();
	TSharedRef<FLandModel, ESPMode::ThreadSafe> M = SlonkLand::Build(P, 256);
	const double T1 = FPlatformTime::Seconds();
	int32 Match = 0;
	for (int32 i = 0; i < 500; ++i)
	{
		const int32 F = i % 6, I = (i * 37) % M->N, J = (i * 91) % M->N;
		const FVector D = M->CellDir(F, I, J);
		Match += M->RockAt(D) == SlonkLand::RockAt(P, D, SlonkTerrain::SampleStructure(P, D, P.RadiusCm * UE_DOUBLE_PI / (2.0 * M->N))) ? 1 : 0;
	}
	AddInfo(FString::Printf(TEXT("a model of 6 x 256 x 256 cells in %.2f s (6 x 1024 x 1024 about %.0f s); its rock the field's at %d of 500 cells"), T1 - T0, (T1 - T0) * 16.0, Match));
	TestEqual(TEXT("the model's rock the field's at its cells"), Match, 500);
	TestTrue(TEXT("a model made in seconds"), T1 - T0 < 10.0 && !M->bAnyDelta);
	return true;
}

#endif
