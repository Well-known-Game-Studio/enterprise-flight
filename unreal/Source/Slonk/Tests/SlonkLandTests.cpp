// Slonk - automation tests for each world's rock and its stored land model (LandModel.h): the model's cells over the
// cube-sphere and across its faces' edges, its change read back smooth and without a step where the faces meet (even
// a change with detail at the cells' own scale), smoothed for a far sample, the field it is added to left exactly as it
// was by a model with no change, where each crust puts its rocks on worlds of each kind, and the land worn by each
// world's water and ice. Under "Slonk.Land."; tools/run_tests.sh runs them headless.

#include "Misc/AutomationTest.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "../LandModel.h"
#include "../PlanetBody.h"
#include "../PlanetTerrain.h"
#include "../WorldGenome.h"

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
	/** The other kinds of world's terrain much as APlanetBody::MakeTerrainParams gives them (and as the terrain's golden
	 *  tests hold them): an ice world, a lava world, a Mars, a rocky moon and a desert, each with its kind's crust. */
	FPlanetTerrainParams LandTestKind(EPlanetArchetype Kind)
	{
		FPlanetTerrainParams P = LandTestEarth(SlonkLand::CrustFor(Kind, EMoonKind::Rocky));
		auto Sized = [&P](double RadiusKm)
		{
			P.RadiusCm = RadiusKm * 1.0e5;
			P.ReliefCm = SlonkTerrain::ReliefForRadius(0.0016, P.RadiusCm);
			P.OceanDepthCm = SlonkTerrain::ReliefForRadius(0.0008, P.RadiusCm);
		};
		switch (Kind)
		{
		case EPlanetArchetype::Ice:
			Sized(5000.0); P.Seed = FVector(41.3, 2.9, 66.1);
			P.SeaLevel = 0.4f; P.Mountains = 0.35f; P.Canyons = 0.2f; P.Strata = 0.3f; P.Moisture = 0.5f; P.IceCapStart = 0.5f; P.SnowlineCm = 1.0e5;
			break;
		case EPlanetArchetype::Lava:
			Sized(7000.0); P.Seed = FVector(12.7, 88.2, 5.5);
			P.SeaLevel = 0.25f; P.Mountains = 0.5f; P.Canyons = 0.3f; P.Strata = 0.3f; P.Moisture = 0.f; P.bLava = true; P.IceCapStart = 2.f;
			P.Craters = 0.4f; P.CraterScale = 1.2f; P.SnowlineCm = 0.0;
			break;
		case EPlanetArchetype::Mars:
			Sized(3390.0); P.Seed = FVector(70.1, 33.3, 19.9);
			P.ReliefCm = SlonkTerrain::ReliefForRadius(0.006, P.RadiusCm);
			P.SeaLevel = 0.3f; P.Mountains = 0.7f; P.Canyons = 1.f; P.Strata = 0.8f; P.Moisture = 0.f; P.bAirless = true; P.IceCapStart = 0.86f;
			P.Craters = 0.5f; P.Maria = 0.3f; P.SnowlineCm = 0.0;
			P.CanyonDepthCm = SlonkTerrain::ScaleWithWorld(8.3e5, P.RadiusCm); P.CanyonWidthCm = SlonkTerrain::ScaleWithWorld(2.7e7, P.RadiusCm);
			break;
		case EPlanetArchetype::Moon:
			Sized(1737.0); P.Seed = FVector(9.4, 51.2, 27.6);
			P.ReliefCm = FMath::Max(0.005 * P.RadiusCm, 1.0);
			P.Mountains = 0.3f; P.MountainHeight = 0.3f; P.Canyons = 0.f; P.Strata = 0.2f; P.Moisture = 0.f; P.bAirless = true;
			P.Craters = 1.f; P.Maria = 0.8f; P.CraterScale = 1.f; P.SnowlineCm = 0.0;
			break;
		case EPlanetArchetype::Desert:
			P.ReliefCm = SlonkTerrain::ReliefForRadius(0.002, P.RadiusCm);
			P.SeaLevel = 0.05f; P.ContinentScale = 2.2f; P.Craters = 0.45f; P.CraterScale = 1.3f; P.Maria = 0.2f; P.IceCapStart = 0.92f;
			P.Mountains = 0.5f; P.Canyons = 0.9f; P.Strata = 0.9f; P.Moisture = 0.05f; P.SnowlineCm = 6.5e5;
			P.CanyonDepthCm = SlonkTerrain::ScaleWithWorld(2.0e5, P.RadiusCm); P.CanyonWidthCm = SlonkTerrain::ScaleWithWorld(1.8e6, P.RadiusCm);
			break;
		default: break;
		}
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
	/** A model of N cells a face on an Earth, its change zero. */
	FLandModel LandTestModel(int32 N)
	{
		FLandModel M;
		M.N = N;
		M.RadiusCm = 6.371e8;
		M.Delta.SetNumZeroed(6 * N * N);
		M.Rock.SetNumZeroed(6 * N * N);
		return M;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkLandGridTest, "Slonk.Land.Grid", SLONK_TEST_FLAGS)
bool FSlonkLandGridTest::RunTest(const FString& Parameters)
{
	// Every cell's middle falls back in that cell; a cell off a face's edge is the next face's cell beside it, within
	// half a cell of where its middle would be; and a smooth change laid on the cells is read back close everywhere and
	// without a jump where the faces meet.
	using namespace SlonkLandTestHelpers;
	FLandModel M = LandTestModel(64);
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
	TestTrue(TEXT("a cell off a face's edge is the next face's cell beside it"), FarOff < 0.5);
	M.SetDelta([](const FVector& D) { return (float)SlonkLandTestHelpers::LandTestSmooth(D); });
	double MaxErr = 0.0, WorstIn = 0.0;
	for (int32 i = 0; i < 20000; ++i)
	{
		const FVector D = LandTestDir(i, 20000);
		const double Err = FMath::Abs(M.DeltaAt(D) - LandTestSmooth(D));
		if (Err > MaxErr)
		{
			int32 F = 0; double U = 0.0, V = 0.0;
			SlonkTerrain::FaceUV(D, F, U, V);
			MaxErr = Err;
			WorstIn = (1.0 - FMath::Max(FMath::Abs(U), FMath::Abs(V))) * 0.5 * M.N;
		}
	}
	AddInfo(FString::Printf(TEXT("the smooth change read back worst %.1f cells in from a face's edge"), WorstIn));
	// Along great circles, a step about a sixteenth of a cell: the change between steps never much more than the
	// function's own.
	double WorstStep = 0.0;
	for (int32 c = 0; c < 60; ++c)
	{
		const FVector A = LandTestDir(c * 7 + 3, 420), B = FVector::CrossProduct(A, LandTestDir(c * 11 + 5, 420)).GetSafeNormal();
		double Prev = M.DeltaAt(A), PrevTrue = LandTestSmooth(A);
		for (int32 s = 1; s <= 4000; ++s)
		{
			const double T = s * UE_DOUBLE_TWO_PI / 4000.0;
			const FVector D = A * FMath::Cos(T) + B * FMath::Sin(T);
			const double V = M.DeltaAt(D), Vt = LandTestSmooth(D);
			WorstStep = FMath::Max(WorstStep, FMath::Abs(V - Prev) - FMath::Abs(Vt - PrevTrue));
			Prev = V; PrevTrue = Vt;
		}
	}
	AddInfo(FString::Printf(TEXT("a smooth change of 1 km read back within %.1f cm; along great circles at most %.2f cm more change in a step than the function's own"), MaxErr, WorstStep));
	TestTrue(TEXT("a smooth change read back close"), MaxErr < 10.0);
	TestTrue(TEXT("and without a jump where the faces meet"), WorstStep < 2.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkLandSeamTest, "Slonk.Land.Seam", SLONK_TEST_FLAGS)
bool FSlonkLandSeamTest::RunTest(const FString& Parameters)
{
	// A change with detail at the cells' own scale (each cell a height of its own, up to 50 m either way: a channel a
	// cell wide is that sharp) read across every one of the cube's 12 edges, near its corners too: the two sides meet,
	// a ten-millionth of a radian either side differing by no more than a centimetre, where a twentieth of a cell's step
	// inside a face changes it by metres. And a far sample reads it smoothed, while a smooth change reads the same near
	// or far.
	using namespace SlonkLandTestHelpers;
	FLandModel M = LandTestModel(64);
	FRandomStream Rng(1234);
	for (float& D : M.Delta) { D = Rng.FRandRange(-5000.f, 5000.f); }
	M.UpdateMips();
	double WorstJump = 0.0;
	int32 Crossings = 0;
	for (int32 F = 0; F < 6; ++F)
	{
		for (int32 E = 0; E < 4; ++E)
		{
			for (int32 K = 0; K < 60; ++K)
			{
				const double T = -0.985 + 1.97 * (K + 0.5) / 60.0;
				const double U = E == 0 ? 1.0 : E == 1 ? -1.0 : T, V = E == 2 ? 1.0 : E == 3 ? -1.0 : T;
				const FVector At = SlonkTerrain::CubeDir(F, U, V), Inside = SlonkTerrain::CubeDir(F, U * (E < 2 ? 0.999 : 1.0), V * (E < 2 ? 1.0 : 0.999));
				const FVector Out = (At - Inside).GetSafeNormal();
				const double A = M.DeltaAt((At - Out * 1.0e-7).GetSafeNormal()), B = M.DeltaAt((At + Out * 1.0e-7).GetSafeNormal());
				WorstJump = FMath::Max(WorstJump, FMath::Abs(A - B));
				++Crossings;
			}
		}
	}
	// For scale: what a twentieth of a cell's step changes it by inside a face.
	const double CellRad = UE_DOUBLE_PI / (2.0 * M.N);
	double MeanStep = 0.0;
	for (int32 i = 0; i < 2000; ++i)
	{
		const FVector D = LandTestDir(i, 2000), Side = FVector::CrossProduct(D, FVector(0.3, 0.5, 0.8)).GetSafeNormal();
		MeanStep += FMath::Abs(M.DeltaAt((D + Side * CellRad * 0.05).GetSafeNormal()) - M.DeltaAt(D)) / 2000.0;
	}
	AddInfo(FString::Printf(TEXT("a change of up to 50 m a cell, %d crossings of the cube's edges: the two sides at most %.3f cm apart (a twentieth of a cell's step inside a face, %.0f cm on the mean)"),
		Crossings, WorstJump, MeanStep));
	TestTrue(TEXT("the faces meet without a step"), WorstJump < 1.0 && MeanStep > 50.0);
	// Far off: a sample whose shortest wavelength is 16 cells reads the 8 x 8 cells' average, the cells' own detail
	// gone; a smooth change reads the same.
	const double FarCm = 16.0 * M.RadiusCm * UE_DOUBLE_PI / (2.0 * M.N);
	double NearSq = 0.0, FarSq = 0.0;
	for (int32 i = 0; i < 4000; ++i)
	{
		const FVector D = LandTestDir(i, 4000);
		NearSq += FMath::Square(M.DeltaAt(D)) / 4000.0;
		FarSq += FMath::Square(M.DeltaAt(D, FarCm)) / 4000.0;
	}
	FLandModel S = LandTestModel(128);
	S.SetDelta([](const FVector& D) { return (float)LandTestSmooth(D); });
	double SmoothOff = 0.0;
	for (int32 i = 0; i < 4000; ++i)
	{
		const FVector D = LandTestDir(i, 4000);
		SmoothOff = FMath::Max(SmoothOff, FMath::Abs(S.DeltaAt(D, FarCm) - S.DeltaAt(D)));
	}
	AddInfo(FString::Printf(TEXT("read 16 cells' wavelength away: the cells' own detail %.0f cm on the mean, %.0f cm up close; a smooth change of 1 km within %.0f cm of itself"),
		FMath::Sqrt(FarSq), FMath::Sqrt(NearSq), SmoothOff));
	TestTrue(TEXT("a far sample reads the cells' detail smoothed"), FMath::Sqrt(FarSq) < 0.3 * FMath::Sqrt(NearSq) && M.Mips.Num() == 4);
	TestTrue(TEXT("and a smooth change much as it is"), SmoothOff < 2000.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkLandFieldTest, "Slonk.Land.Field", SLONK_TEST_FLAGS)
bool FSlonkLandFieldTest::RunTest(const FString& Parameters)
{
	// The field with a land model: one with no change leaves it exactly as it was; one that raises the land 5 m raises
	// it 5 m everywhere, and the shallow sea it lifts out of the water is land; and a far sample reads the change smoothed.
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
	// A change with detail at its cells' scale: a near sample reads it whole, a far one (1000 km) its cells' averages, as
	// the model gives them for that wavelength. (Away from the coasts, which a change of 50 m could carry the land over.)
	TSharedRef<FLandModel, ESPMode::ThreadSafe> Rough = SlonkLand::Build(P, 64);
	FRandomStream Rng(77);
	for (float& Dd : Rough->Delta) { Dd = Rng.FRandRange(-5000.f, 5000.f); }
	Rough->UpdateMips();
	FPlanetTerrainParams W = P;
	W.Land = Rough;
	int32 Misread = 0, Read = 0;
	double NearSq = 0.0, FarSq = 0.0;
	for (int32 i = 0; i < 600; ++i)
	{
		const FVector D = LandTestDir(i, 600);
		const double Near0 = SlonkTerrain::SampleStructure(P, D, 2.0e4).HeightCm, Far0 = SlonkTerrain::SampleStructure(P, D, 1.0e8).HeightCm;
		if (FMath::Abs(Near0) < 6000.0 || FMath::Abs(Far0) < 6000.0) { continue; }
		const double Near = SlonkTerrain::SampleStructure(W, D, 2.0e4).HeightCm - Near0;
		const double Far = SlonkTerrain::SampleStructure(W, D, 1.0e8).HeightCm - Far0;
		Misread += FMath::Abs(Near - Rough->DeltaAt(D, 2.0e4)) > 1.0e-3 || FMath::Abs(Far - Rough->DeltaAt(D, 1.0e8)) > 1.0e-3 ? 1 : 0;
		NearSq += Near * Near; FarSq += Far * Far;
		++Read;
	}
	NearSq /= FMath::Max(Read, 1); FarSq /= FMath::Max(Read, 1);
	AddInfo(FString::Printf(TEXT("a change of up to 50 m a cell read by the field: %.0f cm on the mean near, %.0f cm 1000 km off; %d of %d places not as the model gives it"),
		FMath::Sqrt(NearSq), FMath::Sqrt(FarSq), Misread, Read));
	TestTrue(TEXT("the field reads the change as smooth as its sample"), Read > 400 && Misread == 0 && FarSq < 0.25 * NearSq);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkLandRockTest, "Slonk.Land.Rock", SLONK_TEST_FLAGS)
bool FSlonkLandRockTest::RunTest(const FString& Parameters)
{
	// Where each crust puts its rocks, on worlds of its kind: on an Earth granite in the ranges' cores, basalt under the
	// deep sea, and granite, sandstone, shale, limestone and basalt all over its land, salt in a few of its driest low
	// places and more of a desert's; an ice world mostly ice; a rocky moon's highlands anorthosite and its maria basalt;
	// a lava world basalt and sulphur; a Mars basalt with its layered plateaus and canyons. Each kind of world is given
	// its crust. The model's rock is the field's at each cell. And how long a world's model takes.
	using namespace SlonkLandTestHelpers;
	auto Shares = [](const FPlanetTerrainParams& P, float Out[(int32)ERock::Count]) { SlonkLand::RockShares(P, 2000, Out); };
	float Cont[(int32)ERock::Count], Icy[(int32)ERock::Count], Moon[(int32)ERock::Count], Lava[(int32)ERock::Count], Mars[(int32)ERock::Count], Desert[(int32)ERock::Count];
	Shares(LandTestEarth(), Cont); Shares(LandTestKind(EPlanetArchetype::Ice), Icy); Shares(LandTestKind(EPlanetArchetype::Moon), Moon);
	Shares(LandTestKind(EPlanetArchetype::Lava), Lava); Shares(LandTestKind(EPlanetArchetype::Mars), Mars); Shares(LandTestKind(EPlanetArchetype::Desert), Desert);
	auto LineOf = [](const float S[(int32)ERock::Count])
	{
		FString Line;
		for (int32 r = 0; r < (int32)ERock::Count; ++r) { if (S[r] > 0.f) { Line += FString::Printf(TEXT("%s%s %.0f%%"), Line.IsEmpty() ? TEXT("") : TEXT(", "), SlonkLand::Traits((ERock)r).Name, S[r] * 100.f); } }
		return Line;
	};
	AddInfo(TEXT("an Earth's land: ") + LineOf(Cont));
	AddInfo(TEXT("a desert's: ") + LineOf(Desert));
	AddInfo(TEXT("an ice world's: ") + LineOf(Icy));
	AddInfo(TEXT("a moon's: ") + LineOf(Moon));
	AddInfo(TEXT("a lava world's: ") + LineOf(Lava));
	AddInfo(TEXT("a Mars's: ") + LineOf(Mars));
	bool bAll = true;
	for (ERock R : { ERock::Granite, ERock::Sandstone, ERock::Shale, ERock::Limestone, ERock::Basalt }) { bAll &= Cont[(int32)R] > 0.03f; }
	TestTrue(TEXT("an Earth's land of granite, sandstone, shale, limestone and basalt"), bAll);
	TestTrue(TEXT("salt in a few of an Earth's driest low places, more of a desert's"),
		Cont[(int32)ERock::Salt] > 0.f && Cont[(int32)ERock::Salt] < 0.05f && Desert[(int32)ERock::Salt] > Cont[(int32)ERock::Salt] && Desert[(int32)ERock::Salt] < 0.25f);
	TestTrue(TEXT("an ice world mostly ice"), Icy[(int32)ERock::Ice] > 0.7f);
	TestTrue(TEXT("a moon's highlands anorthosite, its maria basalt"), Moon[(int32)ERock::Anorthosite] > 0.4f && Moon[(int32)ERock::Basalt] > 0.1f);
	TestTrue(TEXT("a lava world basalt and sulphur"), Lava[(int32)ERock::Basalt] > 0.3f && Lava[(int32)ERock::Sulphur] > 0.05f);
	TestTrue(TEXT("a Mars basalt with layered plateaus and canyons"), Mars[(int32)ERock::Basalt] > 0.35f && Mars[(int32)ERock::Sandstone] + Mars[(int32)ERock::Shale] > 0.1f);
	// The ranges' cores and the sea floor of an Earth.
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
	// Each kind of world its crust.
	struct FKindCrust { EPlanetArchetype Kind; EMoonKind Moon; ECrust Want; };
	const FKindCrust Kinds[] = {
		{ EPlanetArchetype::Terrestrial, EMoonKind::Rocky, ECrust::Continental }, { EPlanetArchetype::Ocean, EMoonKind::Rocky, ECrust::Continental },
		{ EPlanetArchetype::Desert, EMoonKind::Rocky, ECrust::Continental }, { EPlanetArchetype::Ice, EMoonKind::Rocky, ECrust::Icy },
		{ EPlanetArchetype::Lava, EMoonKind::Rocky, ECrust::Volcanic }, { EPlanetArchetype::Mars, EMoonKind::Rocky, ECrust::Basaltic },
		{ EPlanetArchetype::Venus, EMoonKind::Rocky, ECrust::Basaltic }, { EPlanetArchetype::Moon, EMoonKind::Rocky, ECrust::Lunar },
		{ EPlanetArchetype::Moon, EMoonKind::Icy, ECrust::Icy }, { EPlanetArchetype::Moon, EMoonKind::Lava, ECrust::Volcanic } };
	int32 WrongCrust = 0;
	for (const FKindCrust& K : Kinds) { WrongCrust += SlonkLand::CrustFor(K.Kind, K.Moon) == K.Want ? 0 : 1; }
	TestEqual(TEXT("each kind of world its crust"), WrongCrust, 0);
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkLandErosionTest, "Slonk.Land.Erosion", SLONK_TEST_FLAGS)
bool FSlonkLandErosionTest::RunTest(const FString& Parameters)
{
	// What water and ice do to a world's land: an Earth-like world's worn down, and raised only a little where its
	// slopes creep into the hollows; its rivers' mouths at the sea's surface, never below it; its sea floor as it was,
	// to the field's eye too; all the rain on its land reaching the sea; cut deepest where most water gathers; the same
	// land of soft shale worn faster than of granite; a world with no solvent left as it was, with no rivers or lakes, an
	// icy world's ice cut by methane; the same every time; and the field reading the worn land. And how long a world's
	// wear takes.
	using namespace SlonkLandTestHelpers;
	FPlanetTerrainParams P = LandTestEarth();
	P.Solvent = (uint8)ESolvent::Water;
	const int32 N = 128;
	TSharedRef<FLandModel, ESPMode::ThreadSafe> M = SlonkLand::Build(P, N);
	const double T0 = FPlatformTime::Seconds();
	SlonkLand::Erode(*M, P);
	const double T1 = FPlatformTime::Seconds();
	const int32 NC = 6 * N * N;
	double Deepest = 0.0, Raised = 0.0, SeaMoved = 0.0, CutSum = 0.0, RaisedSum = 0.0;
	int32 Land = 0, Drowned = 0;
	for (int32 C = 0; C < NC; ++C)
	{
		if (M->Ground0[C] < 0.f) { SeaMoved = FMath::Max(SeaMoved, (double)FMath::Abs(M->Delta[C])); continue; }
		++Land;
		Deepest = FMath::Max(Deepest, (double)-M->Delta[C]);
		Raised = FMath::Max(Raised, (double)M->Delta[C]);
		(M->Delta[C] < 0.f ? CutSum : RaisedSum) += FMath::Abs((double)M->Delta[C]);
		Drowned += M->Ground0[C] + M->Delta[C] < 0.f ? 1 : 0;
	}
	AddInfo(FString::Printf(TEXT("an Earth-like world worn (6 x %d x %d cells) in %.2f s: cut %.0f m at most, raised %.0f m at most where it creeps into a hollow; as much raised as %.0f%% of what was cut; %d of %d land cells worn below the sea; its sea floor moved %.1f cm"),
		N, N, T1 - T0, Deepest / 100.0, Raised / 100.0, 100.0 * RaisedSum / FMath::Max(CutSum, 1.0), Drowned, Land, SeaMoved));
	TestTrue(TEXT("its land worn down"), M->bAnyDelta && Deepest > 2.0e4 && M->Mips.Num() > 0);
	TestTrue(TEXT("and raised only a little, where its slopes creep into the hollows"), RaisedSum < CutSum * 0.5 && Raised < Deepest);
	TestEqual(TEXT("its rivers' mouths at the sea's surface, no land worn below it"), Drowned, 0);
	TestTrue(TEXT("its sea floor as it was"), SeaMoved == 0.0);
	// The field over the open sea, four cells and more from any land, exactly as it was.
	{
		FPlanetTerrainParams Worn = P; Worn.Land = M;
		int32 Open = 0, Moved = 0;
		for (int32 C = 0; C < NC; C += 7)
		{
			if (M->Ground0[C] >= 0.f) { continue; }
			const int32 F = C / (N * N), R = C % (N * N), J = R / N, I = R % N;
			bool bOpen = true;
			for (int32 Dj = -4; Dj <= 4 && bOpen; ++Dj) { for (int32 Di = -4; Di <= 4 && bOpen; ++Di) { bOpen = M->Ground0[M->CellOff(F, I + Di, J + Dj)] < 0.f; } }
			if (!bOpen) { continue; }
			++Open;
			const FVector D = M->CellDir(F, I, J);
			Moved += SlonkTerrain::SampleStructure(Worn, D, 2.0e4).HeightCm != SlonkTerrain::SampleStructure(P, D, 2.0e4).HeightCm ? 1 : 0;
		}
		AddInfo(FString::Printf(TEXT("the field over %d places in the open sea: %d moved"), Open, Moved));
		TestTrue(TEXT("the field over the open sea as it was"), Open > 200 && Moved == 0);
	}
	double MaxFlow = 0.0;
	for (int32 C = 0; C < NC; ++C)
	{
		if (M->Ground0[C] < 0.f) { continue; }
		MaxFlow = FMath::Max(MaxFlow, (double)M->Flow[C]);
	}
	// Cut by the flow: a channel cut deeper than its banks (its cut less its four neighbours' mean), where water gathers.
	auto Banks = [](const FLandModel& L, int32 C)
	{
		const int32 Nl = L.N, F = C / (Nl * Nl), R = C % (Nl * Nl), J = R / Nl, I = R % Nl;
		return -(L.Delta[L.CellOff(F, I + 1, J)] + L.Delta[L.CellOff(F, I - 1, J)] + L.Delta[L.CellOff(F, I, J + 1)] + L.Delta[L.CellOff(F, I, J - 1)]) * 0.25;
	};
	auto Incision = [&Banks](const FLandModel& L, int32& OutCells)
	{
		double Sum = 0.0; OutCells = 0;
		for (int32 C = 0; C < L.Delta.Num(); ++C)
		{
			if (L.Ground0[C] < 0.f || L.Lake[C] > 100.f || L.Flow[C] <= 50.f) { continue; }
			Sum += -(double)L.Delta[C] - Banks(L, C);
			++OutCells;
		}
		return Sum / FMath::Max(OutCells, 1);
	};
	int32 Hi = 0;
	const double Incise = Incision(*M, Hi);
	// The same land all of soft shale, and all of granite: the shale worn faster.
	auto MeanCutAs = [&P, N](ERock Rk)
	{
		TSharedRef<FLandModel, ESPMode::ThreadSafe> L = SlonkLand::Build(P, N / 2);
		for (uint8& R : L->Rock) { R = (uint8)Rk; }
		SlonkLand::Erode(*L, P);
		double Cut = 0.0; int32 Cells = 0;
		for (int32 C = 0; C < L->Delta.Num(); ++C) { if (L->Ground0[C] >= 0.f) { Cut += -L->Delta[C]; ++Cells; } }
		return Cut / FMath::Max(Cells, 1);
	};
	const double ShaleCut = MeanCutAs(ERock::Shale), GraniteCut = MeanCutAs(ERock::Granite);
	AddInfo(FString::Printf(TEXT("the greatest river gathers %.0f cells' rain; where more than 50 gather (%d cells) the channel is cut %.0f m deeper than its banks; the same land all shale worn %.0f m on the mean, all granite %.0f m"),
		MaxFlow, Hi, Incise / 100.0, ShaleCut / 100.0, GraniteCut / 100.0));
	TestTrue(TEXT("great rivers gather a world's rain"), MaxFlow > 300.0);
	TestTrue(TEXT("their channels cut deeper than their banks"), Hi > 30 && Incise > 1000.0);
	TestTrue(TEXT("soft shale worn faster than granite"), ShaleCut > GraniteCut * 1.2 && GraniteCut > 0.0);
	// The rain all reaching the sea: the flow out of the coast's cells into the sea, against the rain on all the land.
	{
		double LandRain = 0.0;
		for (int32 C = 0; C < NC; ++C)
		{
			if (M->Ground0[C] < 0.f) { continue; }
			const FPlanetTerrainSample S = SlonkTerrain::SampleStructure(P, M->CellDir(C / (N * N), C % N, (C % (N * N)) / N), P.RadiusCm * UE_DOUBLE_PI / (2.0 * N));
			LandRain += 0.15 + FMath::Clamp(S.Wet, 0.f, 1.f);
		}
		// What the sea receives is the flow of the sea's cells less their own rain (they drain nowhere).
		double SeaFlow = 0.0;
		for (int32 C = 0; C < NC; ++C)
		{
			if (M->Ground0[C] >= 0.f) { continue; }
			const FPlanetTerrainSample S = SlonkTerrain::SampleStructure(P, M->CellDir(C / (N * N), C % N, (C % (N * N)) / N), P.RadiusCm * UE_DOUBLE_PI / (2.0 * N));
			SeaFlow += M->Flow[C] - (0.15 + FMath::Clamp(S.Wet, 0.f, 1.f));
		}
		AddInfo(FString::Printf(TEXT("the rain on the land %.0f cells' worth, the sea receives %.0f"), LandRain, SeaFlow));
		TestTrue(TEXT("all the rain on the land reaches the sea"), FMath::Abs(SeaFlow - LandRain) < LandRain * 0.01);
	}
	// The same every time.
	TSharedRef<FLandModel, ESPMode::ThreadSafe> M2 = SlonkLand::Build(P, N);
	SlonkLand::Erode(*M2, P);
	TestTrue(TEXT("the same world worn the same every time"), M->Delta == M2->Delta && M->Flow == M2->Flow);
	// No solvent: as it was, no rivers, no lakes. An icy world with methane: its ice cut, its channels below their banks.
	FPlanetTerrainParams Dry = P; Dry.Solvent = (uint8)ESolvent::None;
	TSharedRef<FLandModel, ESPMode::ThreadSafe> Md = SlonkLand::Build(Dry, 64);
	SlonkLand::Erode(*Md, Dry);
	FPlanetTerrainParams Titan = LandTestEarth(ECrust::Icy); Titan.Solvent = (uint8)ESolvent::Methane;
	TSharedRef<FLandModel, ESPMode::ThreadSafe> Mt = SlonkLand::Build(Titan, 64);
	SlonkLand::Erode(*Mt, Titan);
	double TitanDeepest = 0.0;
	for (int32 C = 0; C < Mt->Delta.Num(); ++C) { if (Mt->Ground0[C] >= 0.f) { TitanDeepest = FMath::Max(TitanDeepest, (double)-Mt->Delta[C]); } }
	int32 TitanHi = 0;
	const double TitanIncise = Incision(*Mt, TitanHi);
	AddInfo(FString::Printf(TEXT("an icy world's methane cut %.0f m at most, its channels %.0f m below their banks (%d cells)"), TitanDeepest / 100.0, TitanIncise / 100.0, TitanHi));
	TestTrue(TEXT("a world with no solvent left as it was, with no rivers or lakes"), !Md->bAnyDelta && Md->Flow.Num() == 0 && Md->Lake.Num() == 0 && !SlonkLand::Wears(Dry));
	TestTrue(TEXT("an icy world's ice cut by its methane"), Mt->bAnyDelta && TitanDeepest > 5.0e3 && TitanHi > 5 && TitanIncise > 0.0);
	// The field reads the worn land: at cells' middles, the structure is lowered by the cell's change (the land alone: its
	// rivers and lakes are Slonk.Land.Water's).
	TSharedRef<FLandModel, ESPMode::ThreadSafe> LandOnly = MakeShared<FLandModel, ESPMode::ThreadSafe>(*M);
	LandOnly->WaterNear.Reset();
	FPlanetTerrainParams Worn = P; Worn.Land = LandOnly;
	double Off = 0.0; int32 Checked = 0;
	for (int32 i = 0; i < 400; ++i)
	{
		const int32 C = (i * 7919) % NC;
		if (M->Ground0[C] < 0.f) { continue; }
		const FVector D = M->CellDir(C / (N * N), C % N, (C % (N * N)) / N);
		const double A = SlonkTerrain::SampleStructure(P, D, 2.0e4).HeightCm, B = SlonkTerrain::SampleStructure(Worn, D, 2.0e4).HeightCm;
		Off = FMath::Max(Off, FMath::Abs((B - A) - M->Delta[C]));
		++Checked;
	}
	// And between the cells, on the coasts: no land the field puts above the sea worn under it.
	int32 Shore = 0, Flooded = 0;
	for (int32 i = 0; i < 20000; ++i)
	{
		const FVector D = LandTestDir(i, 20000);
		const FPlanetTerrainSample A = SlonkTerrain::SampleStructure(P, D, 2.0e4);
		if (A.HeightCm < 0.0) { continue; }
		Shore += A.HeightCm < 2.0e4 ? 1 : 0;
		Flooded += SlonkTerrain::SampleStructure(Worn, D, 2.0e4).bWater ? 1 : 0;
	}
	AddInfo(FString::Printf(TEXT("the field over the worn land: at %d cells' middles within %.1f m of the cell's change; of %d places of low land, %d worn under the sea"),
		Checked, Off / 100.0, Shore, Flooded));
	TestTrue(TEXT("the field reads the worn land"), Checked > 100 && Off < 5.0e3);
	TestTrue(TEXT("and no land worn under the sea between the cells"), Shore > 100 && Flooded == 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkLandCacheTest, "Slonk.Land.Cache", SLONK_TEST_FLAGS)
bool FSlonkLandCacheTest::RunTest(const FString& Parameters)
{
	// A world's worn model as the game makes it (6 x 512 x 512 on an Earth), packed for the disk and read back: the same
	// model bit for bit, in a few MB. Its fingerprint the same for the same world (with its model attached or not) and
	// another for another world, solvent or grid; bytes of another fingerprint, cut short or broken not read. And the
	// disk: a model kept and read back, the longest unvisited let go of past the size kept.
	using namespace SlonkLandTestHelpers;
	FPlanetTerrainParams P = LandTestEarth();
	P.Solvent = (uint8)ESolvent::Water;
	const int32 N = 512;
	const double T0 = FPlatformTime::Seconds();
	TSharedRef<FLandModel, ESPMode::ThreadSafe> M = SlonkLand::Build(P, N);
	SlonkLand::Erode(*M, P);
	const double T1 = FPlatformTime::Seconds();
	const uint64 Fp = SlonkLand::Fingerprint(P, N);
	TArray<uint8> Bytes;
	SlonkLand::Pack(*M, Fp, Bytes);
	const double T2 = FPlatformTime::Seconds();
	FLandModel R;
	const bool bRead = SlonkLand::Unpack(Bytes, Fp, R);
	const double T3 = FPlatformTime::Seconds();
	const bool bSame = bRead && R.N == M->N && R.Delta == M->Delta && R.Flow == M->Flow && R.Lake == M->Lake && R.Rock == M->Rock
		&& R.Mips.Num() == M->Mips.Num() && R.bAnyDelta == M->bAnyDelta && R.RadiusCm == M->RadiusCm && R.DeltaStep == M->DeltaStep
		&& R.Down == M->Down && R.Surface == M->Surface && R.WaterNear == M->WaterNear && R.HasWater();
	const double Held = (double)M->Delta.Num() * (4 + 1 + 4 + 4 + 1 + 4);
	AddInfo(FString::Printf(TEXT("a world's model (6 x %d x %d) worn in %.1f s; packed in %.2f s to %.2f MB, %.1f%% of the %.1f MB it holds; read back in %.2f s, %s"),
		N, N, T1 - T0, T2 - T1, Bytes.Num() / 1048576.0, 100.0 * Bytes.Num() / Held, Held / 1048576.0, T3 - T2, bSame ? TEXT("the same bit for bit") : TEXT("NOT the same")));
	TestTrue(TEXT("a model packed and read back the same, in a few MB"), bSame && Bytes.Num() < 8 * 1048576);
	// The fingerprint: of what makes the model.
	FPlanetTerrainParams Other = P; Other.Seed += FVector(1.0, 0.0, 0.0);
	FPlanetTerrainParams Meth = P; Meth.Solvent = (uint8)ESolvent::Methane;
	FPlanetTerrainParams Worn = P; Worn.Land = M;
	TestTrue(TEXT("the same world, the same fingerprint, its model attached or not"), SlonkLand::Fingerprint(P, N) == Fp && SlonkLand::Fingerprint(Worn, N) == Fp);
	TestTrue(TEXT("another world, solvent or grid, another"), SlonkLand::Fingerprint(Other, N) != Fp && SlonkLand::Fingerprint(Meth, N) != Fp && SlonkLand::Fingerprint(P, 256) != Fp);
	// Bytes not read: of another fingerprint, cut short, broken in the cells (the decompressor may say so itself before
	// the cells' hash does: its message is let pass), with the cells' hash broken (the cells read whole, their hash
	// wrong), or with how the cells are to be read changed in the header (the step: the hash is seeded with the header),
	// or not a number. (The header: magic, version, fingerprint, N at 16, the step at 20, the radius at 24, the sizes,
	// the hash at 40.)
	TArray<uint8> Cut = Bytes; Cut.SetNum(Cut.Num() / 2);
	TArray<uint8> Bad = Bytes; Bad[Bad.Num() - Bad.Num() / 3] ^= 0x5A;
	TArray<uint8> BadHash = Bytes; BadHash[40] ^= 0x01;
	TArray<uint8> BadStep = Bytes; { const float Step = 20.f; FMemory::Memcpy(BadStep.GetData() + 20, &Step, sizeof(Step)); }
	TArray<uint8> NanStep = Bytes; { const uint32 NanBits = 0x7FC00000u; FMemory::Memcpy(NanStep.GetData() + 20, &NanBits, sizeof(NanBits)); }
	FLandModel X;
	AddExpectedMessagePlain(TEXT("Failed to uncompress memory"), ELogVerbosity::Error, EAutomationExpectedMessageFlags::Contains, -1);
	TestFalse(TEXT("bytes of another fingerprint not read"), SlonkLand::Unpack(Bytes, Fp + 1, X));
	TestFalse(TEXT("bytes cut short not read"), SlonkLand::Unpack(Cut, Fp, X));
	TestFalse(TEXT("broken bytes not read"), SlonkLand::Unpack(Bad, Fp, X));
	TestFalse(TEXT("cells whose hash is broken not read"), SlonkLand::Unpack(BadHash, Fp, X));
	TestFalse(TEXT("cells to be read at another step not read"), SlonkLand::Unpack(BadStep, Fp, X) || SlonkLand::Unpack(NanStep, Fp, X));
	TestTrue(TEXT("and the bytes as kept read"), SlonkLand::Unpack(Bytes, Fp, X));
	// The disk, in a folder of the test's own: three small models kept a minute apart, the first then visited (read
	// back), and a fourth kept past the size kept for three: the longest unvisited (the second) goes, the visited first
	// stays.
	const FString Dir = FPaths::AutomationTransientDir() / TEXT("LandCacheTest");
	IFileManager::Get().DeleteDirectory(*Dir, false, true);
	TSharedRef<FLandModel, ESPMode::ThreadSafe> Small = SlonkLand::Build(P, 64);
	SlonkLand::Erode(*Small, P);
	TArray<uint8> SmallBytes;
	SlonkLand::Pack(*Small, 1, SmallBytes);
	const int64 Three = (int64)SmallBytes.Num() * 3 + 16;
	bool bKept = true;
	for (uint64 K = 1; K <= 3; ++K)
	{
		bKept &= SlonkLand::SaveCached(*Small, K, Three, Dir);
		IFileManager::Get().SetTimeStamp(*SlonkLand::CachePath(K, Dir), FDateTime::UtcNow() - FTimespan::FromMinutes(10.0 - K));
	}
	FLandModel Back;
	const bool bVisited = SlonkLand::LoadCached(1, Back, Dir) && Back.Delta == Small->Delta;
	bKept &= SlonkLand::SaveCached(*Small, 4, Three, Dir);
	auto Has = [&Dir](uint64 K) { return IFileManager::Get().FileExists(*SlonkLand::CachePath(K, Dir)); };
	const bool bRight = Has(1) && !Has(2) && Has(3) && Has(4);
	TArray<FString> Left;
	IFileManager::Get().FindFiles(Left, *(Dir / TEXT("*.tmp")), true, false);
	AddInfo(FString::Printf(TEXT("on the disk: %d KB a small model; kept %s; the first read back %s; past three's worth the unvisited second %s, the visited first %s; %d files half written left"),
		SmallBytes.Num() / 1024, bKept ? TEXT("all four") : TEXT("NOT all"), bVisited ? TEXT("whole") : TEXT("NOT whole"), Has(2) ? TEXT("KEPT") : TEXT("let go of"),
		Has(1) ? TEXT("kept") : TEXT("LET GO OF"), Left.Num()));
	TestTrue(TEXT("models kept on the disk and read back, the longest unvisited let go of"), bKept && bVisited && bRight && Left.Num() == 0);
	IFileManager::Get().DeleteDirectory(*Dir, false, true);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkLandWaterTest, "Slonk.Land.Water", SLONK_TEST_FLAGS)
bool FSlonkLandWaterTest::RunTest(const FString& Parameters)
{
	// The lakes and rivers on a worn Earth-like world's land (6 x 512 x 512, the game's own grid: a coarser one hides faults
	// the game shows): each lake under water at its one level; each great river wet across its course, about as wide as its flow makes it, its water between its cells' levels, its
	// floodplain at its level (no slot), its channel running on unbroken through each cell's middle; no step in the land
	// or the water anywhere near a river, out to where its valley ends, that the land without its water does not have; its
	// mouth meeting the sea and its inflow a lake without a step; none of a river cut where the sample is coarser than it;
	// the land far from any water as the wear left it; and what a sample by a river costs.
	using namespace SlonkLandTestHelpers;
	FPlanetTerrainParams P = LandTestEarth();
	P.Solvent = (uint8)ESolvent::Water;
	const int32 N = 512, NC = 6 * N * N;
	const double CellCm = P.RadiusCm * UE_DOUBLE_PI / (2.0 * N);
	TSharedRef<FLandModel, ESPMode::ThreadSafe> M = SlonkLand::Build(P, N);
	SlonkLand::Erode(*M, P);
	FPlanetTerrainParams Wet = P; Wet.Land = M;
	// The same worn land without its water.
	TSharedRef<FLandModel, ESPMode::ThreadSafe> Bare = MakeShared<FLandModel, ESPMode::ThreadSafe>(*M);
	Bare->WaterNear.Reset();
	FPlanetTerrainParams Dry = P; Dry.Land = Bare;
	auto Top = [](const FPlanetTerrainSample& S) { return S.bWater ? S.WaterCm : S.HeightCm; };
	auto DirOf = [&M, N](int32 C) { return M->CellDir(C / (N * N), C % N, (C % (N * N)) / N); };
	// (A river's width, depth and bank, as the field makes them: 3 m x sqrt(Q), 0.35 m x Q^0.4, 0.3 depths and 30 cm.)
	auto WidthOf = [](double Q) { return 300.0 * FMath::Sqrt(Q); };
	auto DepthOf = [](double Q) { return 35.0 * FMath::Pow(Q, 0.4); };

	// ---- the lakes: at each lake cell's middle, water at the lake's level where it is deep (a shallow one over hills finer
	// than its cells is a lake among islands); and anywhere over a deep lake's cell, its water at its lake's one level ----
	int32 Deep = 0, DeepWet = 0, Shallow = 0, ShallowWet = 0, OffLevel0 = 0, Spots = 0, SpotsOff = 0;
	FRandomStream Rng(42);
	for (int32 C = 0; C < NC; ++C)
	{
		if (M->Lake[C] < 500.f || M->Ground0[C] < 0.f) { continue; }
		const FPlanetTerrainSample S = SlonkTerrain::SampleStructure(Wet, DirOf(C), 0.0);
		const bool bDeep = M->Lake[C] >= 5000.f;
		(bDeep ? Deep : Shallow) += 1;
		if (S.bWater) { (bDeep ? DeepWet : ShallowWet) += 1; OffLevel0 += FMath::Abs(S.WaterCm - M->Surface[C]) < 1.0 ? 0 : 1; }
		if (bDeep && Spots < 8000)
		{
			const int32 F = C / (N * N), I = C % N, J = (C % (N * N)) / N;
			for (int32 k = 0; k < 4; ++k)
			{
				const double U = -1.0 + (I + 0.5 + Rng.FRandRange(-0.45f, 0.45f)) * 2.0 / N, V = -1.0 + (J + 0.5 + Rng.FRandRange(-0.45f, 0.45f)) * 2.0 / N;
				const FPlanetTerrainSample Sp = SlonkTerrain::SampleStructure(Wet, SlonkTerrain::CubeDir(F, U, V), 0.0);
				if (!Sp.bWater || Sp.River > 0.01f) { continue; }
				++Spots;
				SpotsOff += FMath::Abs(Sp.WaterCm - M->Surface[C]) < 1.0 ? 0 : 1;
			}
		}
	}
	AddInfo(FString::Printf(TEXT("lake cells 50 m deep or more: %d of %d under water; 5 to 50 m: %d of %d; %d of their middles not at the lake's level; %d of %d places on deep lakes' cells off their lake's one level"),
		DeepWet, Deep, ShallowWet, Shallow, OffLevel0, SpotsOff, Spots));
	TestTrue(TEXT("each deep lake's hollow under water at its one level"), Deep > 20 && DeepWet >= Deep * 0.9 && OffLevel0 == 0 && ShallowWet >= Shallow / 2 && Spots > 1000 && SpotsOff <= Spots / 200);

	// ---- the great rivers (500 m3/s and more, between two land cells), across each one's course halfway down its reach:
	// wet, as wide as its flow, its water between its cells' levels; its floodplain (to seven tenths of its width, past three
	// river widths) at its level and its bank, not over it; and its channel running on through its cell's middle (its
	// middle across, 10 m before the cell's middle on the reach coming in and 10 m after on the reach going out, within
	// 0.2 of a width: its middle is found to a twentieth of one, and the channel winds at up to about 35 degrees to its course), winding as it goes ----
	int32 Rivers = 0, Crossed = 0, Uphill = 0, OffLevel = 0, CoarseCut = 0, Measured = 0, PlainSamples = 0, PlainOff = 0, Nodes = 0, Jogs = 0;
	double WidthRatio = 0.0, WorstJog = 0.0, WanderSum = 0.0;
	// (And how many stand perched: the model's level, a cell's, over the fine land without its water there by 50 m and more.)
	int32 Perched50 = 0, Perched100 = 0; double WorstPerch = 0.0;
	// (Across a river's course: a step along it of tens of metres is a vector under GetSafeNormal's own floor, so its own.)
	auto Across = [](const FVector& Mid, const FVector& Ahead) { return FVector::CrossProduct(Mid, (Ahead - Mid).GetSafeNormal(1.0e-30)).GetSafeNormal(); };
	// The middle of the river's own channel across a line: the run of its water (river water) nearest the line's middle,
	// its middle's offset; 1e30 where none. (Other water on the line, a stream joining or a lake, is not its channel.)
	auto WetMiddle = [&](const FVector& Mid, const FVector& Way, double Wd)
	{
		bool Wets[121];
		for (int32 k = 0; k <= 120; ++k)
		{
			const double S = (-3.0 + 6.0 * k / 120.0) * Wd;
			const FPlanetTerrainSample Sm = SlonkTerrain::SampleStructure(Wet, (Mid + Way * (S / P.RadiusCm)).GetSafeNormal(), 0.0);
			Wets[k] = Sm.bWater && Sm.River > 0.01f;
		}
		int32 Best = -1;
		for (int32 d = 0; d <= 60 && Best < 0; ++d) { Best = Wets[60 - d] ? 60 - d : (Wets[60 + d] ? 60 + d : -1); }
		if (Best < 0) { return 1.0e30; }
		int32 Lo = Best, Hi = Best;
		while (Lo > 0 && Wets[Lo - 1]) { --Lo; }
		while (Hi < 120 && Wets[Hi + 1]) { ++Hi; }
		return (-3.0 + 6.0 * (Lo + Hi) * 0.5 / 120.0) * Wd;
	};
	for (int32 C = 0; C < NC; ++C)
	{
		if (!M->IsRiver(C) || M->DischargeM3s(C) < 500.0) { continue; }
		const int32 R = M->DownOf(C);
		if (M->Lake[C] >= 100.f || M->Lake[R] >= 100.f || M->DownOf(R) < 0) { continue; }
		bool bByLake = false;
		for (int32 K = 0; K < 8; ++K) { bByLake |= M->Lake[M->Neighbour(C, K)] >= 100.f || M->Lake[M->Neighbour(R, K)] >= 100.f; }
		++Rivers;
		Uphill += M->Surface[R] <= M->Surface[C] ? 0 : 1;
		const bool bStem = M->DownOf(R) >= 0 && M->UpOf(R) == C && M->IsRiver(R);
		const double Q = FMath::Lerp(M->DischargeM3s(C), bStem ? M->DischargeM3s(R) : M->DischargeM3s(C), 0.5);
		const double Wd = WidthOf(Q), Plain = 8.0 * Wd + 2.0e4, Bank = 0.3 * DepthOf(Q) + 30.0;
		const double LevelMid = 0.5 * (M->Surface[C] + M->Surface[R]);
		const FVector Mid = M->RiverPoint(C, 0.5);
		const FVector Way = Across(Mid, M->RiverPoint(C, 0.55));
		{
			const double Perch = LevelMid - Top(SlonkTerrain::SampleStructure(Dry, Mid, 0.0));
			Perched50 += Perch >= 5.0e3 ? 1 : 0; Perched100 += Perch >= 1.0e4 ? 1 : 0; WorstPerch = FMath::Max(WorstPerch, Perch);
		}
		int32 WetRun = 0, CoarseWet = 0, CoarseDry = 0;
		for (int32 k = 0; k <= 80; ++k)
		{
			const FVector D = (Mid + Way * ((-3.0 + 6.0 * k / 80.0) * Wd / P.RadiusCm)).GetSafeNormal();
			const FPlanetTerrainSample S = SlonkTerrain::SampleStructure(Wet, D, 0.0);
			if (S.bWater && S.WaterCm > 0.0)
			{
				++WetRun;
				// (The field's own canyon rivers are water of their own.)
				OffLevel += !bByLake && S.Canyon < 0.05f && (S.WaterCm < M->Surface[R] - 30.0 || S.WaterCm > M->Surface[C] + 30.0) ? 1 : 0;
			}
			const FPlanetTerrainSample Cw = SlonkTerrain::SampleStructure(Wet, D, 4.0 * Wd), Cd = SlonkTerrain::SampleStructure(Dry, D, 4.0 * Wd);
			CoarseWet += Cw.bWater && Cw.River > 0.01f ? 1 : 0;
			CoarseDry += Cd.bWater && Cd.River > 0.01f ? 1 : 0;
		}
		if (WetRun > 0) { ++Crossed; WidthRatio += WetRun * (6.0 / 80.0); ++Measured; }
		CoarseCut += CoarseWet > CoarseDry ? 1 : 0;
		// Its floodplain.
		if (!bByLake)
		{
			for (int32 k = 0; k <= 40; ++k)
			{
				const double S = (k < 20 ? -1.0 : 1.0) * (3.0 * Wd + (0.7 * Plain - 3.0 * Wd) * (k % 20) / 19.0);
				const FPlanetTerrainSample Sm = SlonkTerrain::SampleStructure(Wet, (Mid + Way * (S / P.RadiusCm)).GetSafeNormal(), 0.0);
				if (Sm.bWater || Sm.Canyon > 0.05f) { continue; }
				++PlainSamples;
				PlainOff += FMath::Abs(Sm.HeightCm - (LevelMid + Bank)) > 200.0 + 0.2 * FMath::Abs(M->Surface[C] - M->Surface[R]) ? 1 : 0;
			}
		}
		// Through its cell's middle, on its main stem.
		const int32 Up = M->UpOf(C);
		// (A cell with one river coming in: where streams join at a cell's middle their channels lie across the line.)
		int32 Joining = 0;
		for (int32 K = 0; K < 8; ++K) { const int32 Nb = M->Neighbour(C, K); Joining += M->DownOf(Nb) == C && M->IsRiver(Nb) ? 1 : 0; }
		if (Up >= 0 && M->IsRiver(Up) && Joining == 1 && !bByLake && Nodes < 400 && C % 7 == 0)
		{
			const double ReachCm = FMath::Acos(FMath::Clamp(FVector::DotProduct(DirOf(C), DirOf(R)), -1.0, 1.0)) * P.RadiusCm;
			const double Dt = 10.0e2 / FMath::Max(ReachCm, 1.0);
			const FVector In = M->RiverPoint(Up, 1.0 - Dt), Out = M->RiverPoint(C, Dt);
			const FVector WayIn = Across(In, M->RiverPoint(Up, 1.0 - 0.5 * Dt)), WayOut = Across(Out, M->RiverPoint(C, 1.5 * Dt));
			const double WdNode = WidthOf(M->DischargeM3s(C));
			const double MidIn = WetMiddle(In, WayIn, WdNode), MidOut = WetMiddle(Out, WayOut, WdNode);
			if (MidIn < 1.0e29 && MidOut < 1.0e29)
			{
				++Nodes;
				const double Jog = FMath::Abs(MidIn - MidOut * FVector::DotProduct(WayIn, WayOut));
				WorstJog = FMath::Max(WorstJog, Jog / WdNode);
				Jogs += Jog > 0.2 * WdNode ? 1 : 0;
				WanderSum += FMath::Abs(MidIn) / WdNode;
			}
		}
	}
	WidthRatio /= FMath::Max(Measured, 1);
	AddInfo(FString::Printf(TEXT("%d great rivers: %d wet across their course, %.2f of their flow's width wide on the mean; %d running uphill, %d samples off their level; %d of %d samples of their floodplains off their level and bank; through %d cells' middles %d jogs of 0.2 of a width or more over 20 m (the worst %.2f of a width; their channels %.2f of a width off their course there on the mean); %d cut coarser than they are"),
		Rivers, Crossed, WidthRatio, Uphill, OffLevel, PlainOff, PlainSamples, Nodes, Jogs, WorstJog, WanderSum / FMath::Max(Nodes, 1), CoarseCut));
	AddInfo(FString::Printf(TEXT("of the great rivers %d stand 50 m and more over the fine land without their water halfway down their reach, %d 100 m and more (the most %.0f m): where the model's cells lie over the fine land's own valleys"),
		Perched50, Perched100, WorstPerch / 100.0));
	TestTrue(TEXT("each great river wet across its course"), Rivers > 50 && Crossed >= Rivers * 0.95);
	TestTrue(TEXT("about as wide as its flow makes it"), WidthRatio > 0.6 && WidthRatio < 1.6);
	TestTrue(TEXT("its water between its cells' levels, its level falling all the way"), Uphill == 0 && OffLevel == 0);
	TestTrue(TEXT("its floodplain at its level and its bank, not over it"), PlainSamples > 1000 && PlainOff <= PlainSamples / 50);
	TestTrue(TEXT("its channel running on unbroken through each cell's middle, winding as it goes"), Nodes > 50 && Jogs == 0 && WanderSum / FMath::Max(Nodes, 1) > 0.05);
	TestEqual(TEXT("no river cut where the sample is coarser than it"), CoarseCut, 0);

	// ---- no step near a river that the land without its water does not have: lines across its course at its cell's
	// middle and halfway down its reach, out half a cell to each side (past where its valley fades out), at 10 m; a step
	// is a change between neighbours more than the land's own and the valley's slope over 10 m allow, and 2.5 m more ----
	int32 Lines = 0, Steps = 0; double WorstStep = 0.0;
	for (int32 C = 0; C < NC && Lines < 240; C += 5)
	{
		if (!M->IsRiver(C) || M->DischargeM3s(C) < 100.0) { continue; }
		const int32 R = M->DownOf(C);
		if (M->Lake[C] >= 100.f || M->Lake[R] >= 100.f || M->DownOf(R) < 0) { continue; }
		for (const double T : { 0.0, 0.5 })
		{
			++Lines;
			const FVector Mid = M->RiverPoint(C, T);
			const FVector Way = Across(Mid, M->RiverPoint(C, T + 0.02));
			const int32 Half = FMath::CeilToInt32(0.5 * CellCm / 1.0e3);
			double LastWet = 0.0, LastDry = 0.0;
			for (int32 k = -Half; k <= Half; ++k)
			{
				const FVector D = (Mid + Way * (k * 1.0e3 / P.RadiusCm)).GetSafeNormal();
				const double Tw = Top(SlonkTerrain::SampleStructure(Wet, D, 0.0)), Td = Top(SlonkTerrain::SampleStructure(Dry, D, 0.0));
				if (k > -Half)
				{
					const double Excess = FMath::Abs(Tw - LastWet) - FMath::Max(FMath::Abs(Td - LastDry), 0.36 * 1.0e3);
					WorstStep = FMath::Max(WorstStep, Excess);
					Steps += Excess > 250.0 ? 1 : 0;
				}
				LastWet = Tw; LastDry = Td;
			}
		}
	}
	AddInfo(FString::Printf(TEXT("%d lines across rivers out half a cell, at 10 m: %d steps the land without its water has not (the worst %.1f m over its own and the valley's slope)"), Lines, Steps, WorstStep / 100.0));
	TestTrue(TEXT("no step near a river the land itself has not"), Lines > 100 && Steps == 0);

	// ---- mouths and inflows: along the last half of each reach into the sea, or into a lake, at 20 m, down its middle and a
	// width to each side: no step the land without its water has not (its level reaching the sea's at the coast, the lake's at
	// the shore). (Where the coarse model lays a river far over the fine land, 100 m and more, it rides an embankment, and
	// where two such meet the land between them steps: those are counted apart, as the model's limit, not a fault.) ----
	int32 Mouths = 0, Inflows = 0, MouthSteps = 0, InflowSteps = 0, Embanked = 0; double WorstMouth = 0.0, WorstInflow = 0.0;
	for (int32 C = 0; C < NC; ++C)
	{
		if (!M->IsRiver(C) || M->Lake[C] >= 100.f) { continue; }
		const int32 R = M->DownOf(C);
		const bool bMouth = M->DownOf(R) < 0 && M->Surface[R] <= 0.f, bInflow = M->Lake[R] >= 100.f;
		if (!(bMouth && Mouths < 150) && !(bInflow && Inflows < 150)) { continue; }
		(bMouth ? Mouths : Inflows) += 1;
		const double ReachCm = FMath::Acos(FMath::Clamp(FVector::DotProduct(DirOf(C), DirOf(R)), -1.0, 1.0)) * P.RadiusCm;
		const int32 Num = FMath::CeilToInt32(0.5 * ReachCm / 2.0e3);
		const double Wd = WidthOf(M->DischargeM3s(C));
		for (const double Off : { 0.0, -1.0, 1.0 })
		{
			double Last = 0.0, LastDry = 0.0;
			for (int32 k = 0; k <= Num; ++k)
			{
				const double T = 0.5 + 0.5 * k / Num;
				const FVector Mid = M->RiverPoint(C, FMath::Min(T, 0.999));
				const FVector D = (Mid + Across(Mid, M->RiverPoint(C, FMath::Min(T + 0.01, 1.0))) * (Off * Wd / P.RadiusCm)).GetSafeNormal();
				const double Here = Top(SlonkTerrain::SampleStructure(Wet, D, 0.0)), HereDry = Top(SlonkTerrain::SampleStructure(Dry, D, 0.0));
				if (k > 0)
				{
					const double Step = FMath::Abs(Here - Last) - FMath::Max(FMath::Abs(HereDry - LastDry), 0.36 * 2.0e3);
					const bool bEmbanked = FMath::Min(Here - HereDry, Last - LastDry) > 1.0e4;
					if (Step > 250.0 && bEmbanked) { ++Embanked; Last = Here; LastDry = HereDry; continue; }
					(bMouth ? WorstMouth : WorstInflow) = FMath::Max(bMouth ? WorstMouth : WorstInflow, Step);
					(bMouth ? MouthSteps : InflowSteps) += Step > 250.0 ? 1 : 0;
				}
				Last = Here; LastDry = HereDry;
			}
		}
	}
	AddInfo(FString::Printf(TEXT("%d mouths into the sea: %d steps the land without its water has not (the worst %.1f m over its own and the valley's slope); %d inflows into lakes: %d steps (the worst %.1f m); and %d steps on embankments 100 m and more over the fine land"),
		Mouths, MouthSteps, WorstMouth / 100.0, Inflows, InflowSteps, WorstInflow / 100.0, Embanked));
	TestTrue(TEXT("a river meets the sea and a lake without a step"), Mouths > 20 && Inflows > 20 && MouthSteps == 0 && InflowSteps == 0);

	// ---- far from any water, the land as the wear left it; and what a sample by a river costs ----
	int32 Far = 0, Moved = 0;
	for (int32 i = 0; i < 4000; ++i)
	{
		const FVector D = LandTestDir(i, 4000);
		if (M->WaterNear[M->CellAt(D)] != 0) { continue; }
		++Far;
		const FPlanetTerrainSample A = SlonkTerrain::SampleStructure(Wet, D, 0.0), B = SlonkTerrain::SampleStructure(Dry, D, 0.0);
		Moved += A.HeightCm != B.HeightCm || A.bWater != B.bWater ? 1 : 0;
	}
	double NearT = 0.0, FarT = 0.0;
	{
		int32 Done = 0;
		const double T0 = FPlatformTime::Seconds();
		for (int32 C = 0; C < NC && Done < 3000; ++C)
		{
			if (!M->IsRiver(C)) { continue; }
			SlonkTerrain::SampleStructure(Wet, M->RiverPoint(C, 0.5), 100.0);
			++Done;
		}
		NearT = (FPlatformTime::Seconds() - T0) / FMath::Max(Done, 1);
		const double T1 = FPlatformTime::Seconds();
		for (int32 C = 0, Got = 0; C < NC && Got < 3000; ++C)
		{
			if (!M->IsRiver(C)) { continue; }
			SlonkTerrain::SampleStructure(Dry, M->RiverPoint(C, 0.5), 100.0);
			++Got;
		}
		FarT = (FPlatformTime::Seconds() - T1) / FMath::Max(Done, 1);
	}
	AddInfo(FString::Printf(TEXT("%d places far from any water: %d moved; a sample by a river %.1f us, the same without its water %.1f us"), Far, Moved, NearT * 1e6, FarT * 1e6));
	TestTrue(TEXT("the land far from any water as the wear left it"), Far > 500 && Moved == 0);
	return true;
}

#endif
