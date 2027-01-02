// Slonk - automation tests for each world's rock and its stored land model (LandModel.h): the model's cells over the
// cube-sphere and across its faces' edges, its change read back smooth and without a step where the faces meet (even
// a change with detail at the cells' own scale), smoothed for a far sample, the field it is added to left exactly as it
// was by a model with no change, where each crust puts its rocks on worlds of each kind, and the land worn by each
// world's water and ice. Under "Slonk.Land."; tools/run_tests.sh runs them headless.

#include "Misc/AutomationTest.h"
#include "Algo/BinarySearch.h"
#include "Async/Async.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeLock.h"
#include "../LandModel.h"
#include "../LandDetail.h"
#include "../PlanetBody.h"
#include "../PlanetTerrain.h"
#include "../TerrainScatter.h"
#include "../WorldGenome.h"
#include "SideBySide.h"
#include "Misc/ScopeExit.h"
#include "HAL/IConsoleManager.h"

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
	/** The wear with lakes' ways out worn faster and the beds they leave, which worlds are not made with by default. */
	FErosionSettings LandTestDraining()
	{
		FErosionSettings S;
		S.OutletWear = 6.f; S.OutletCells = 1; S.bLakeBeds = true;
		return S;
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkLandTurnsTest, "Slonk.Land.Turns", SLONK_TEST_FLAGS)
bool FSlonkLandTurnsTest::RunTest(const FString& Parameters)
{
	// Two reaches of a river meeting at a cell's middle at any turn, its channel winding up to four widths off either side of
	// its course there (SlonkLand::ChannelAcrossCm): the one's last straight piece comes in along In, the other's first goes
	// out along Out, and the way through the middle they share lies a third of the way round from the one to the other. Round
	// the outside of the turn the channel's middle runs unbroken from where the one ends to where the other begins, through
	// where a stream joining it there ends; and it is not drawn on round the rest of the circle.
	constexpr double Wd = 1.0e4;
	double WorstOff = 0.0, NearestRest = TNumericLimits<double>::Max(), WorstCaps = 0.0;
	int32 Outside = 0, Places = 0;
	for (int32 TurnDeg = -120; TurnDeg <= 120; TurnDeg += 10)
	{
		for (const double Widths : { -4.0, -2.0, -0.5, 0.5, 2.0, 4.0 })
		{
			const double Turn = FMath::DegreesToRadians((double)TurnDeg), Wind = Widths * Wd;
			auto WayAt = [](double A) { return FVector2D(FMath::Cos(A), FMath::Sin(A)); };
			auto LeftOf = [](const FVector2D& V) { return FVector2D(-V.Y, V.X); };
			auto Cross = [](const FVector2D& A, const FVector2D& B) { return A.X * B.Y - A.Y * B.X; };
			const FVector2D In = WayAt(0.0), Out = WayAt(Turn);
			auto Across = [&](const FVector2D& X, bool bRound)
			{
				const double Bi = FMath::Max(FVector2D::DotProduct(X, In), 0.0), Bo = FMath::Max(-FVector2D::DotProduct(X, Out), 0.0);
				return FMath::Min(SlonkLand::ChannelAcrossCm(Bi, Cross(In, X), Wind, bRound ? -Turn / 3.0 : 0.0), SlonkLand::ChannelAcrossCm(Bo, Cross(Out, X), Wind, bRound ? -2.0 * Turn / 3.0 : 0.0));
			};
			// (The far side of the circle from the channel, which a ring would run through.)
			NearestRest = FMath::Min(NearestRest, Across(LeftOf(WayAt(Turn / 3.0)) * -Wind, true) / FMath::Abs(Wind));
			if (Turn * Wind >= 0.0) { continue; }
			++Outside;
			for (int32 k = 0; k <= 60; ++k)
			{
				const FVector2D X = LeftOf(WayAt(Turn * k / 60.0)) * Wind;
				++Places;
				WorstOff = FMath::Max(WorstOff, Across(X, true));
				WorstCaps = FMath::Max(WorstCaps, Across(X, false));
			}
		}
	}
	AddInfo(FString::Printf(TEXT("%d turns to the outside of which a river winds, %d places round them: the most %.3f m off its channel's middle (its reaches' channels ending where their own pieces do, %.0f m, its width 100 m); the far side of the circle %.2f of the winding and more from it"),
		Outside, Places, WorstOff / 100.0, WorstCaps / 100.0, NearestRest));
	TestTrue(TEXT("a river's channel unbroken round the outside of any turn where its reaches meet"), Outside == 72 && WorstOff < 1.0 && WorstCaps > 0.5 * Wd);
	TestTrue(TEXT("and not drawn on round the rest of it"), NearestRest > 0.9);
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
	// (The ranges' rock ribs stand out the more the higher the ground is, so a change of the height changes them a little: how
	// far that goes is looked at first, and the rest without them, where what the field reads is the change and nothing else.)
	IConsoleVariable* const Ribs = IConsoleManager::Get().FindConsoleVariable(TEXT("slonk.Terrain.Outcrops"));
	if (!TestNotNull(TEXT("the ribs' setting"), Ribs)) { return false; }
	const float RibsWere = Ribs->GetFloat();
	Ribs->SetWithCurrentPriority(1.f);
	int32 RibsOff = 0, RibsElsewhere = 0;
	double RibsMost = 0.0;
	for (int32 i = 0; i < 3000; ++i)
	{
		const FVector D = LandTestDir(i, 3000);
		const FPlanetTerrainSample A = SlonkTerrain::SampleStructure(P, D, 2.0e4);
		const double By = FMath::Abs(SlonkTerrain::SampleStructureHeightCm(R, D, 2.0e4) - A.HeightCm - 500.0);
		if (By <= 1.0e-3) { continue; }
		++RibsOff; RibsElsewhere += A.Mountain > 0.05f ? 0 : 1;
		RibsMost = FMath::Max(RibsMost, By);
	}
	AddInfo(FString::Printf(TEXT("with the ranges' ribs %d of 3000 places are not raised just 5 m by a change of 5 m, %.0f cm off at the most; %d of them not in a range"), RibsOff, RibsMost, RibsElsewhere));
	TestTrue(TEXT("the ribs stand out a little more where the land is raised 5 m, by under half a metre and in the ranges alone"), RibsOff > 0 && RibsMost < 50.0 && RibsElsewhere == 0);
	Ribs->SetWithCurrentPriority(0.f);
	ON_SCOPE_EXIT { Ribs->SetWithCurrentPriority(RibsWere); };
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
	// rivers and lakes are Slonk.Land.Water's). Worn with its lakes draining, so some leave beds; as worlds are made, none.
	bool bNoBeds = true;
	for (const uint64 Wd : M->BedBits) { bNoBeds &= Wd == 0; }
	TestTrue(TEXT("no lakes' beds unless asked for"), bNoBeds);
	// (As worlds are made: no beds, the field lowered by the cell's change at the cells' middles, and no land between the
	// cells worn under the sea.)
	{
		TSharedRef<FLandModel, ESPMode::ThreadSafe> Bare = MakeShared<FLandModel, ESPMode::ThreadSafe>(*M);
		Bare->WaterNear.Reset();
		FPlanetTerrainParams Made = P; Made.Land = Bare;
		double OffMade = 0.0; int32 CheckedMade = 0, ShoreMade = 0, FloodedMade = 0;
		for (int32 i = 0; i < 400; ++i)
		{
			const int32 C = (i * 7919) % NC;
			if (M->Ground0[C] < 0.f) { continue; }
			const FVector D = M->CellDir(C / (N * N), C % N, (C % (N * N)) / N);
			OffMade = FMath::Max(OffMade, FMath::Abs(SlonkTerrain::SampleStructure(Made, D, 2.0e4).HeightCm - (SlonkTerrain::SampleStructure(P, D, 2.0e4).HeightCm + M->Delta[C])));
			++CheckedMade;
		}
		for (int32 i = 0; i < 20000; ++i)
		{
			const FVector D = LandTestDir(i, 20000);
			const double A = SlonkTerrain::SampleStructure(P, D, 2.0e4).HeightCm;
			if (A < 0.0) { continue; }
			ShoreMade += A < 2.0e4 ? 1 : 0;
			FloodedMade += SlonkTerrain::SampleStructure(Made, D, 2.0e4).bWater ? 1 : 0;
		}
		AddInfo(FString::Printf(TEXT("the field over the land worn as worlds are made: at %d cells' middles within %.1f m of the cell's change; of %d places of low land, %d worn under the sea"),
			CheckedMade, OffMade / 100.0, ShoreMade, FloodedMade));
		TestTrue(TEXT("the field reads the land worn as worlds are made"), CheckedMade > 100 && OffMade < 5.0e3);
		TestTrue(TEXT("and no land worn as worlds are made under the sea between the cells"), ShoreMade > 100 && FloodedMade == 0);
	}
	M = SlonkLand::Build(P, N);
	SlonkLand::Erode(*M, P, LandTestDraining());
	TSharedRef<FLandModel, ESPMode::ThreadSafe> LandOnly = MakeShared<FLandModel, ESPMode::ThreadSafe>(*M);
	LandOnly->WaterNear.Reset();
	FPlanetTerrainParams Worn = P; Worn.Land = LandOnly;
	// (Read without the ranges' gullies, which are laid over the worn land, and with them. A bed lies where the worn land
	// stands over the sea before its gullies are cut: not told by the land with them, which a gully may take under it.)
	FPlanetTerrainParams PBare = P, WornBare = Worn; PBare.bSmallValleys = false; WornBare.bSmallValleys = false;
	double Off = 0.0, OffGullies = 0.0; int32 Checked = 0;
	auto Compare = [&](const FVector& D, double DeltaCm)
	{
		double BedCm = 0.0;
		const double BedW = LandOnly->BedAt(D, BedCm);
		const double FieldBare = SlonkTerrain::SampleStructure(PBare, D, 2.0e4).HeightCm;
		const bool bBed = BedW > 0.0 && FieldBare + DeltaCm > 0.0;
		// (Land over the sea is cut no lower than just over it by the gullies laid over the worn land either: where the wear
		// took the land down near the sea, a gully's whole depth would take it under.)
		auto OffOf = [&](const FPlanetTerrainParams& Before, const FPlanetTerrainParams& After)
		{
			const double A0 = SlonkTerrain::SampleStructure(Before, D, 2.0e4).HeightCm + DeltaCm;
			const double A = FieldBare > 0.0 ? FMath::Max(A0, FMath::Min(FieldBare + DeltaCm, 50.0)) : A0;
			return FMath::Abs(SlonkTerrain::SampleStructure(After, D, 2.0e4).HeightCm - (bBed ? FMath::Lerp(A, FMath::Max(BedCm, 0.0), BedW) : A));
		};
		Off = FMath::Max(Off, OffOf(PBare, WornBare));
		OffGullies = FMath::Max(OffGullies, OffOf(P, Worn));
	};
	for (int32 i = 0; i < 400; ++i)
	{
		const int32 C = (i * 7919) % NC;
		if (M->Ground0[C] < 0.f) { continue; }
		const FVector D = M->CellDir(C / (N * N), C % N, (C % (N * N)) / N);
		// (On the bed of a lake the wear let out, the field's finer hills buried under its plain, as far as the bed lies.)
		Compare(D, M->Delta[C]);
		++Checked;
	}
	// (And at the middles of the lakes' beds themselves, up to 200 of them over the world: a share of the land too small for
	// the cells above to meet often.)
	int32 BedChecked = 0, BedCells = 0;
	for (const uint64 Wd : LandOnly->BedBits) { BedCells += FMath::CountBits64(Wd); }
	for (int64 K = 0; K < NC && BedChecked < 200; ++K)
	{
		const int32 C = (int32)((K * 7919) % NC);
		if (!(LandOnly->BedBits.IsValidIndex(C >> 6) && (LandOnly->BedBits[C >> 6] & (1ull << (C & 63)))) || M->Ground0[C] < 0.f) { continue; }
		const FVector D = M->CellDir(C / (N * N), C % N, (C % (N * N)) / N);
		Compare(D, M->Delta[C]);
		++BedChecked;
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
	AddInfo(FString::Printf(TEXT("the field over the worn land: at %d cells' middles and %d of the lakes' beds' (of %d) within %.1f m of the cell's change (%.1f m with the ranges' gullies); of %d places of low land, %d worn under the sea"),
		Checked, BedChecked, BedCells, Off / 100.0, OffGullies / 100.0, Shore, Flooded));
	TestTrue(TEXT("the field reads the worn land"), Checked > 100 && BedChecked >= 50 && Off < 2.0e3 && OffGullies < 5.0e3);
	TestTrue(TEXT("and no land worn under the sea between the cells"), Shore > 100 && Flooded == 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkLandBasinsTest, "Slonk.Land.Basins", SLONK_TEST_FLAGS)
bool FSlonkLandBasinsTest::RunTest(const FString& Parameters)
{
	// Closed basins (FErosionSettings::bCloseBasins): a lake the air takes more from than its water brings keeps no outlet.
	// On the land tests' Earth and on a desert, worn at 256 a face: the desert has closed basins, and of its lakes a larger
	// share closed than the Earth's; every closed lake has a sink among its cells, and the water of each cell the model
	// holds closed drains to a sink of its kind on the land (none of it runs on to the sea); and a salt pan's floor stands dry and flat at its level (within a metre, at its cells' middles where its crust is
	// whole) and nothing grows on it (no wetness); and the desert's ground just past its pans' crusts (under 4 m over their
	// level) is salt, where their salt scrub grows (the median a half and more).
	using namespace SlonkLandTestHelpers;
	struct FCase { const TCHAR* Name; FPlanetTerrainParams P; };
	FPlanetTerrainParams Earth = LandTestEarth(); Earth.Solvent = (uint8)ESolvent::Water;
	FPlanetTerrainParams Desert = LandTestKind(EPlanetArchetype::Desert); Desert.Solvent = (uint8)ESolvent::Water;
	const FCase Cases[] = { { TEXT("Earth"), Earth }, { TEXT("desert"), Desert } };
	double Share[2] = { 0.0, 0.0 };
	int32 Closed[2] = { 0, 0 };
	SlonkTests::SideBySide(2, [&](int32 w)
	{
		const FPlanetTerrainParams& P = Cases[w].P;
		const int32 N = 256, NN = N * N, NC = 6 * NN;
		TSharedRef<FLandModel, ESPMode::ThreadSafe> M = SlonkLand::Build(P, N);
		SlonkLand::Erode(*M, P);
		FPlanetTerrainParams Wet = P; Wet.Land = M;
		// (The lakes: cells a metre and more under the water, joined at one level over any of it (a neck shallower than a metre
		// does not part one water into two); all of them first.)
		TArray<int32> Id; Id.Init(-1, NC);
		TArray<TArray<int32>> LakeCells;
		TArray<uint8> LakeKinds;
		auto CellD = [&](int32 C) { const int32 Fc = C / NN, Rr = C - Fc * NN; return M->CellDir(Fc, Rr % N, Rr / N); };
		for (int32 C = 0; C < NC; ++C)
		{
			if (Id[C] >= 0 || M->Lake[C] < 100.f || M->Surface[C] <= 0.f) { continue; }
			const int32 L = LakeCells.Num();
			TArray<int32>& Cells = LakeCells.AddDefaulted_GetRef();
			Cells.Add(C); Id[C] = L;
			uint8 Kind = M->LakeKind.IsValidIndex(C) ? M->LakeKind[C] : 0;
			for (int32 k = 0; k < Cells.Num(); ++k)
			{
				const int32 F0 = Cells[k] / NN, R0 = Cells[k] - F0 * NN, I0 = R0 % N, J0 = R0 / N;
				for (int32 dj = -1; dj <= 1; ++dj) for (int32 di = -1; di <= 1; ++di)
				{
					const int32 X = M->CellOff(F0, I0 + di, J0 + dj);
					if (X < 0 || Id[X] >= 0 || M->Lake[X] < 5.f || M->Surface[X] <= 0.f || FMath::Abs(M->Surface[X] - M->Surface[C]) > 50.f) { continue; }
					Id[X] = L; Cells.Add(X);
					Kind = FMath::Max(Kind, M->LakeKind.IsValidIndex(X) ? M->LakeKind[X] : (uint8)0);
				}
			}
			LakeKinds.Add(Kind);
		}
		const int32 Lakes = LakeCells.Num();
		int32 Salty = 0, Pans = 0, OutRuns = 0, PanSeen = 0, PanOff = 0, PanWet = 0;
		TArray<double> RingSalt;
		for (int32 L = 0; L < Lakes; ++L)
		{
			const uint8 Kind = LakeKinds[L];
			if (Kind == 0) { continue; }
			const TArray<int32>& Cells = LakeCells[L];
			Salty += Kind == 1 ? 1 : 0; Pans += Kind == 2 ? 1 : 0;
			// (Its water's way from each of its cells the model holds closed: to a sink on the land, never to the sea; and a sink
			// of its own among its cells.)
			bool bSink = false;
			for (const int32 X : Cells)
			{
				bSink |= M->DownOf(X) < 0;
				if (!M->LakeKind.IsValidIndex(X) || M->LakeKind[X] == 0) { continue; }
				int32 Y = X;
				for (int32 Steps = 0; Steps < NC && M->DownOf(Y) >= 0; ++Steps) { Y = M->DownOf(Y); }
				const bool bOut = !(M->DownOf(Y) < 0 && M->Surface[Y] > 0.f && M->LakeKind[Y] == M->LakeKind[X]);
				if (bOut && OutRuns < 6) { UE_LOG(LogTemp, Display, TEXT("BASIN-OUT %s cell %d (kind %d, surface %.1f m) runs to %d (surface %.1f m, kind %d)"), Cases[w].Name, X, M->LakeKind[X], M->Surface[X] / 100.f, Y, M->Surface[Y] / 100.f, M->LakeKind[Y]); }
				OutRuns += bOut ? 1 : 0;
			}
			OutRuns += bSink ? 0 : 1;
			if (Kind == 2)
			{
				for (const int32 X : Cells)
				{
					const FPlanetTerrainSample S = SlonkTerrain::SampleStructure(Wet, CellD(X), 0.0);
					if (S.Salt < 0.99f) { continue; }
					++PanSeen;
					// (Its crust stays whole where what is laid over it raises it by up to a metre, and gives out from there to 4 m
					// (FLandModel::WaterAt): 0.99 of it is still there 18 cm over the metre.)
					constexpr double PanCm = 118.0;
					if ((S.bWater || FMath::Abs(S.HeightCm - M->Surface[X]) > PanCm) && PanOff < 8) { UE_LOG(LogTemp, Display, TEXT("PAN-OFF cell %d: water %d (model river %d, river %.2f, level %.1f m), height %.1f m against its level %.1f m (lake %.1f m), salt %.2f, held %.2f"), X, S.bWater ? 1 : 0, S.bModelRiver ? 1 : 0, S.River, S.WaterCm / 100.0, S.HeightCm / 100.0, M->Surface[X] / 100.f, M->Lake[X] / 100.f, S.Salt, S.Held); }
					PanOff += S.bWater || FMath::Abs(S.HeightCm - M->Surface[X]) > PanCm ? 1 : 0;
					// (Its wetness taken to nothing there.)
					if (S.Wet > 0.f && PanWet < 8)
					{
						int32 Rivers = 0, Open = 0;
						for (int32 K = 0; K < 8; ++K) { const int32 Nb = M->Neighbour(X, K); Rivers += M->IsRiver(Nb) ? 1 : 0; Open += M->Lake[Nb] >= 5.f && M->LakeKind.IsValidIndex(Nb) && M->LakeKind[Nb] == 0 ? 1 : 0; }
						UE_LOG(LogTemp, Display, TEXT("PAN-WET cell %d: wet %.6f, river %.2f (model river %d), salt %.4f, held %.2f, height %.1f m against its level %.1f m (lake %.1f m, kind %d); %d river cells and %d open lake cells beside it; %d cells in its pan"),
							X, S.Wet, S.River, S.bModelRiver ? 1 : 0, S.Salt, S.Held, S.HeightCm / 100.0, M->Surface[X] / 100.f, M->Lake[X] / 100.f, M->LakeKind[X], Rivers, Open, Cells.Num());
					}
					PanWet += S.Wet > 0.f ? 1 : 0;
				}
				// (The ground just past its crust: out from each of its cells along eight bearings, every 800 m, the first three
				// places on land off its crust, under 4 m over its level: salt, where its salt scrub grows.)
				const double CellCm = P.RadiusCm * UE_DOUBLE_PI / (2.0 * N);
				for (int32 q = 0; q < Cells.Num() && q < 4; ++q)
				{
					const FVector Cd = CellD(Cells[q]);
					const FVector E1 = FVector::CrossProduct(Cd, FMath::Abs(Cd.Z) < 0.9 ? FVector::ZAxisVector : FVector::XAxisVector).GetSafeNormal(), E2 = FVector::CrossProduct(Cd, E1);
					for (int32 a = 0; a < 8; ++a)
					{
						const FVector Way = E1 * FMath::Cos(UE_DOUBLE_TWO_PI * a / 8.0) + E2 * FMath::Sin(UE_DOUBLE_TWO_PI * a / 8.0);
						int32 Got = 0;
						for (double s = 0.0; s <= 2.0 * CellCm && Got < 3; s += 8.0e4)
						{
							const FPlanetTerrainSample S = SlonkTerrain::SampleStructure(Wet, (Cd + Way * (s / P.RadiusCm)).GetSafeNormal(), 0.0);
							if (S.bWater || S.Salt > 0.2f) { if (Got > 0) { break; } continue; }
							if (S.HeightCm > M->Surface[Cells[q]] + 400.0) { break; }
							RingSalt.Add(S.Brackish);
							++Got;
						}
					}
				}
			}
		}
		Closed[w] = Salty + Pans;
		Share[w] = Lakes > 0 ? (double)(Salty + Pans) / Lakes : 0.0;
		AddInfo(FString::Printf(TEXT("%s: %d lakes, %d closed (%d salt lakes, %d pans); %d closed lakes' cells draining out of them; %d of %d pans' whole crust off their level or wet, %d growing"),
			Cases[w].Name, Lakes, Salty + Pans, Salty, Pans, OutRuns, PanOff, PanSeen, PanWet));
		TestEqual(FString::Printf(TEXT("the %s's closed lakes keep their water"), Cases[w].Name), OutRuns, 0);
		TestEqual(FString::Printf(TEXT("the %s's pans dry and flat at their level"), Cases[w].Name), PanOff, 0);
		TestEqual(FString::Printf(TEXT("nothing grows on the %s's pans"), Cases[w].Name), PanWet, 0);
		RingSalt.Sort();
		if (RingSalt.Num() > 0)
		{
			AddInfo(FString::Printf(TEXT("%s: the ground just past its pans' crusts salt %.2f (the median of %d places), %.2f at the lowest tenth"), Cases[w].Name, RingSalt[RingSalt.Num() / 2], RingSalt.Num(), RingSalt[RingSalt.Num() / 10]));
		}
		if (w == 1)
		{
			TestTrue(TEXT("the desert has salt pans"), Pans > 0);
			TestTrue(TEXT("the desert's pans seen"), PanSeen > 0);
			// (Outside any guard: a scan that finds no ground past the crusts fails, rather than skipping its check.)
			TestTrue(TEXT("the ground just past the desert's pans' crusts salt, where their salt scrub grows"), RingSalt.Num() >= 20 && RingSalt[RingSalt.Num() / 2] >= 0.5);
		}
	});
	TestTrue(TEXT("the desert has closed basins"), Closed[1] >= 3);
	TestTrue(TEXT("more of the desert's lakes closed than of the Earth's"), Share[1] > Share[0]);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkLandByTheWaterTest, "Slonk.Land.ByTheWater", SLONK_TEST_FLAGS)
bool FSlonkLandByTheWaterTest::RunTest(const FString& Parameters)
{
	// What grows by the land model's water (FPlanetTerrainSample::Bank and Marsh, which the scatter stands its woods and
	// reeds by), on the land tests' desert and Earth, worn at 256 a face. Across their rivers (lines across them, every 2 m
	// to 600 m out either side, the distance from the water as drawn): through dry country woods stand along the banks (the
	// chance of a tree 5 to 15 m from the water, the median, at least 0.3, and three times what it is 380 to 420 m out);
	// reeds stand at a gently running river's edge (it and the reach after it 1 in 5000 and less: the median within 3 m of
	// its water over 0.2) and none at a steeply running one's (both 1 in 300 and more: under one in twenty such places with
	// any); reeds cover the low plains of the Earth's deltas (the median over 0.3, at their middles, under a metre high);
	// and over both worlds' land none stand away from the water (250 m and more from a river's edge, off a fresh lake's
	// shore and a delta's plain), nor on a salt crust. Up the lakes' shores away from the rivers and deltas: reeds stand at
	// a fresh lake's low shore (within 3 m of its water and under 60 cm over it, the median over 0.2), none (but one place
	// in twenty) more than 2 m above it, and none by a salt lake or pan.
	using namespace SlonkLandTestHelpers;
	FPlanetTerrainParams Earth = LandTestEarth(); Earth.Solvent = (uint8)ESolvent::Water;
	FPlanetTerrainParams Desert = LandTestKind(EPlanetArchetype::Desert); Desert.Solvent = (uint8)ESolvent::Water;
	const int32 N = 256, NN = N * N, NC = 6 * NN;
	struct FTold
	{
		TArray<double> InBand, OutThere, ReedsGentle, ReedsSteep, ReedsDelta, ReedsLake;
		int32 Away = 0, AwayGrowing = 0, Salted = 0, SaltGrowing = 0, DryLines = 0, Lines = 0;
		int32 LakeLines = 0, HighShore = 0, HighGrowing = 0, SaltShore = 0, SaltShoreGrowing = 0;
		void Add(const FTold& O)
		{
			for (const auto Field : { &FTold::InBand, &FTold::OutThere, &FTold::ReedsGentle, &FTold::ReedsSteep, &FTold::ReedsDelta, &FTold::ReedsLake }) { (this->*Field).Append(O.*Field); }
			for (const auto Field : { &FTold::Away, &FTold::AwayGrowing, &FTold::Salted, &FTold::SaltGrowing, &FTold::DryLines, &FTold::Lines, &FTold::LakeLines, &FTold::HighShore,
				&FTold::HighGrowing, &FTold::SaltShore, &FTold::SaltShoreGrowing }) { this->*Field += O.*Field; }
		}
	};
	// (The two worlds side by side, what each has told apart and then added up.)
	FTold Of[2];
	SlonkTests::SideBySide(2, [&](int32 w)
	{
		FTold& Told = Of[w];
		const FPlanetTerrainParams& P0 = w == 0 ? Desert : Earth;
		TSharedRef<FLandModel, ESPMode::ThreadSafe> M = SlonkLand::Build(P0, N);
		SlonkLand::Erode(*M, P0);
		FPlanetTerrainParams P = P0; P.Land = M;
		FPlanetTerrainParams Dry = P0; Dry.bSmallValleys = false;
		const double R = P.RadiusCm;
		// ---- across the rivers ----
		for (int32 C = 0, WorldLines = 0; C < NC && WorldLines < 300; C += 37)
		{
			if (!M->IsRiver(C) || M->Lake[C] >= 5.f || M->DischargeM3s(C) < 20.0) { continue; }
			const int32 Rn = M->DownOf(C);
			if (Rn < 0 || M->Surface[Rn] <= 0.f || M->Lake[Rn] >= 5.f) { continue; }
			// (How steeply it runs, as the model reads it half way along: from its own fall to the next reach's, so gentle where
			// both run 1 in 5000 and less, steep where both run 1 in 300 and more.)
			const int32 Rr = M->DownOf(Rn);
			const double Fall0 = FMath::Max(M->Surface[C] - M->Surface[Rn], 0.f) / FMath::Max(M->RiverReachCm(C), 1.0);
			const double Fall1 = Rr >= 0 && M->Surface[Rr] > 0.f ? FMath::Max(M->Surface[Rn] - M->Surface[Rr], 0.f) / FMath::Max(M->RiverReachCm(Rn), 1.0) : Fall0;
			const double Gentlest = FMath::Max(Fall0, Fall1), Steepest = FMath::Min(Fall0, Fall1);
			const FVector Mid = M->RiverPoint(C, 0.5);
			const FVector Way = (M->RiverPoint(C, 0.55) - M->RiverPoint(C, 0.45)).GetSafeNormal();
			const FVector Across = FVector::CrossProduct(Mid, Way).GetSafeNormal();
			if (Across.IsNearlyZero()) { continue; }
			// (Every 2 m to 600 m out either side.)
			constexpr int32 Half = 300;
			constexpr double StepM = 2.0;
			TArray<FPlanetTerrainSample> Line;
			TArray<FVector> Dirs;
			for (int32 k = -Half; k <= Half; ++k)
			{
				const FVector D = (Mid + Across * (k * StepM * 100.0 / R)).GetSafeNormal();
				Dirs.Add(D);
				Line.Add(SlonkTerrain::Sample(P, D, 300.0));
			}
			// (The water as drawn, along the line: each land sample's distance from the nearest water sample, in steps.)
			const int32 Num = Line.Num();
			TArray<int32> Near; Near.Init(1 << 20, Num);
			for (int32 k = 0, Last = -(1 << 20); k < Num; ++k) { if (Line[k].bWater) { Last = k; } Near[k] = FMath::Min(Near[k], k - Last); }
			for (int32 k = Num - 1, Last = 1 << 21; k >= 0; --k) { if (Line[k].bWater) { Last = k; } Near[k] = FMath::Min(Near[k], Last - k); }
			if (Near[Half] > 100) { continue; }
			++WorldLines; ++Told.Lines;
			// (Through dry country, for the woods: the field's own wetness 400 m out to either side under a third.)
			const bool bDry = Line[Half + 200].Wet <= 0.33f || Line[Half - 200].Wet <= 0.33f;
			Told.DryLines += bDry ? 1 : 0;
			for (int32 k = 0; k < Num; ++k)
			{
				if (Line[k].bWater) { continue; }
				const double DistM = Near[k] * StepM;
				if (DistM > 15.0 && DistM < 380.0) { continue; }
				double Tr = 0.0, Re = 0.0;
				SlonkScatter::PlantsOfSample(P, Dirs[k], Line[k], Tr, Re);
				if (bDry && DistM >= 5.0 && DistM <= 15.0) { Told.InBand.Add(Tr); }
				if (bDry && DistM >= 380.0 && DistM <= 420.0 && Line[k].Wet <= 0.4f) { Told.OutThere.Add(Tr); }
				if (DistM <= 3.0 && Gentlest <= 2.0e-4) { Told.ReedsGentle.Add(Re); }
				if (DistM <= 3.0 && Steepest >= 1.0 / 300.0) { Told.ReedsSteep.Add(Re); }
			}
		}
		// ---- the deltas' low plains ----
		for (int32 i = 0; w == 1 && i < M->MouthCells.Num(); ++i)
		{
			FVector At; double Rd = 0.0;
			if (!M->DeltaMiddle(i, At, Rd)) { continue; }
			const FPlanetTerrainSample Sm = SlonkTerrain::Sample(P, At, 300.0);
			if (Sm.bWater || Sm.HeightCm > 100.0 || Sm.Ice > 0.2f) { continue; }
			double Tr = 0.0, Re = 0.0;
			SlonkScatter::PlantsOfSample(P, At, Sm, Tr, Re);
			Told.ReedsDelta.Add(Re);
		}
		// ---- the lakes' shores, away from the rivers and the deltas: out from lake cells on four bearings to the water's edge
		// as drawn (20 m at a time, then a metre), then 40 m on up the shore a metre at a time ----
		for (int32 C = 0, WorldLakes = 0; C < NC && WorldLakes < 2000; C += 2)
		{
			if (M->Lake[C] < 100.f || M->Surface[C] <= 0.f) { continue; }
			const uint8 Kind = M->LakeKind.IsValidIndex(C) ? M->LakeKind[C] : 0;
			const int32 Fc = C / NN, Rr = C - Fc * NN;
			const FVector D0 = M->CellDir(Fc, Rr % N, Rr / N);
			if (!SlonkTerrain::Sample(P, D0, 300.0).bWater) { continue; }
			++WorldLakes;
			const FVector E1 = FVector::CrossProduct(FMath::Abs(D0.Z) < 0.9 ? FVector::ZAxisVector : FVector::XAxisVector, D0).GetSafeNormal(), E2 = FVector::CrossProduct(D0, E1);
			for (int32 Bb = 0; Bb < 4; ++Bb)
			{
				const FVector Way = Bb == 0 ? E1 : Bb == 1 ? E2 : Bb == 2 ? -E1 : -E2;
				auto At = [&](double Cm) { return (D0 + Way * (Cm / R)).GetSafeNormal(); };
				double Edge = -1.0;
				for (int32 k = 1; k <= 150; ++k)
				{
					if (SlonkTerrain::Sample(P, At(k * 2000.0), 300.0).bWater) { continue; }
					for (int32 f = 1; f <= 20; ++f) { if (!SlonkTerrain::Sample(P, At((k - 1) * 2000.0 + f * 100.0), 300.0).bWater) { Edge = (k - 1) * 2000.0 + f * 100.0; break; } }
					break;
				}
				if (Edge < 0.0) { continue; }
				const FLandWater Le = M->WaterAt(At(Edge), 300.0, SlonkTerrain::SampleStructure(Dry, At(Edge), 0.0).HeightCm);
				if (Le.EdgeCm < 2.5e4f || Le.Fan > 0.f || Le.ShoreCm <= 0.0) { continue; }
				++Told.LakeLines;
				for (int32 q = 0; q <= 40; ++q)
				{
					const FVector D = At(Edge + q * 100.0);
					const FPlanetTerrainSample Sm = SlonkTerrain::Sample(P, D, 300.0);
					if (Sm.bWater) { continue; }
					const FLandWater Lw = M->WaterAt(D, 300.0, SlonkTerrain::SampleStructure(Dry, D, 0.0).HeightCm);
					if (Lw.EdgeCm < 2.5e4f || Lw.Fan > 0.f) { continue; }
					double Tr = 0.0, Re = 0.0;
					SlonkScatter::PlantsOfSample(P, D, Sm, Tr, Re);
					const double Rise = Sm.HeightCm - Le.ShoreCm;
					if (Kind != 0) { ++Told.SaltShore; Told.SaltShoreGrowing += Re > 0.0 || Sm.Marsh > 0.f ? 1 : 0; }
					else if (q <= 3 && Rise < 60.0 && Sm.Ice < 0.2f) { Told.ReedsLake.Add(Re); }
					else if (Rise > 200.0) { ++Told.HighShore; Told.HighGrowing += Sm.Marsh > 0.f ? 1 : 0; }
				}
			}
		}
		// ---- away from the water, and on a salt crust ----
		FRandomStream Rng(9011 + w);
		for (int32 s = 0; s < 6000; ++s)
		{
			const FVector D = Rng.GetUnitVector();
			const FPlanetTerrainSample Sm = SlonkTerrain::Sample(P, D, 300.0);
			if (Sm.bWater || Sm.HeightCm <= 0.0) { continue; }
			const FLandWater Lw = M->WaterAt(D, 300.0, SlonkTerrain::SampleStructure(Dry, D, 0.0).HeightCm);
			if (Lw.EdgeCm > 2.5e4f && Lw.FreshShore <= 0.f && Lw.Fan <= 0.f)
			{
				++Told.Away;
				Told.AwayGrowing += Sm.Bank > 0.f || Sm.Marsh > 0.f ? 1 : 0;
			}
		}
		for (int32 C = 0; C < NC; C += 3)
		{
			if (!M->LakeKind.IsValidIndex(C) || M->LakeKind[C] != 2) { continue; }
			const int32 Fc = C / NN, Rr = C - Fc * NN;
			const FPlanetTerrainSample Sm = SlonkTerrain::Sample(P, M->CellDir(Fc, Rr % N, Rr / N), 300.0);
			if (Sm.Salt < 0.6f) { continue; }
			++Told.Salted;
			Told.SaltGrowing += Sm.Bank > 0.f || Sm.Marsh > 0.f ? 1 : 0;
		}
	});
	FTold All = MoveTemp(Of[0]);
	All.Add(Of[1]);
	auto Median = [](TArray<double> A) { if (A.Num() == 0) { return -1.0; } A.Sort(); return A[A.Num() / 2]; };
	auto ShareOver = [](const TArray<double>& A, double V) { int32 K = 0; for (const double X : A) { K += X > V ? 1 : 0; } return A.Num() ? (double)K / A.Num() : 1.0; };
	const double Band = Median(All.InBand), Out = Median(All.OutThere), Gentle = Median(All.ReedsGentle), Steep = ShareOver(All.ReedsSteep, 0.05), Delta = Median(All.ReedsDelta);
	AddInfo(FString::Printf(TEXT("%d lines across rivers, %d through dry country: the chance of a tree 5-15 m from the water %.2f (%d places), 380-420 m out %.2f (%d); reeds within 3 m of a gentle river's water %.2f (%d), a steep one's with any %.0f%% (%d); on the Earth's deltas' low plains %.2f (%d)"),
		All.Lines, All.DryLines, Band, All.InBand.Num(), Out, All.OutThere.Num(), Gentle, All.ReedsGentle.Num(), Steep * 100.0, All.ReedsSteep.Num(), Delta, All.ReedsDelta.Num()));
	AddInfo(FString::Printf(TEXT("away from the water, %d of %d places with woods or reeds by it; on the salt pans' crust, %d of %d"), All.AwayGrowing, All.Away, All.SaltGrowing, All.Salted));
	AddInfo(FString::Printf(TEXT("%d lines up the lakes' shores away from the rivers and deltas: reeds within 3 m of a fresh lake's water, under 60 cm over it, %.2f (median of %d; %.0f%% with any); over 2 m above it, %d of %d places with reeds; by a salt lake or pan, %d of %d"),
		All.LakeLines, Median(All.ReedsLake), All.ReedsLake.Num(), ShareOver(All.ReedsLake, 0.0) * 100.0, All.HighGrowing, All.HighShore, All.SaltShoreGrowing, All.SaltShore));
	TestTrue(TEXT("enough places looked at"), All.DryLines >= 40 && All.InBand.Num() >= 100 && All.OutThere.Num() >= 100 && All.ReedsGentle.Num() >= 20 && All.ReedsSteep.Num() >= 20 && All.ReedsDelta.Num() >= 5 && All.Away >= 1000 && All.Salted >= 20);
	TestTrue(TEXT("woods along the banks of a river through dry country"), Band >= 0.3 && Band >= 3.0 * Out);
	TestTrue(TEXT("reeds at a gently running river's edge"), Gentle > 0.2);
	TestTrue(TEXT("none at a steeply running one's"), Steep < 0.05);
	TestTrue(TEXT("reeds over the deltas' low plains"), Delta > 0.3);
	TestEqual(TEXT("none away from the water"), All.AwayGrowing, 0);
	TestEqual(TEXT("none on a salt crust"), All.SaltGrowing, 0);
	TestTrue(TEXT("enough lakes' shores looked at"), All.ReedsLake.Num() >= 30 && All.HighShore >= 50 && All.SaltShore >= 50);
	TestTrue(TEXT("reeds at a fresh lake's low shore"), Median(All.ReedsLake) > 0.2);
	TestTrue(TEXT("none on a lake's shore over 2 m above it"), All.HighGrowing * 20 <= All.HighShore);
	TestEqual(TEXT("none by a salt lake or pan"), All.SaltShoreGrowing, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkLandCoastsTest, "Slonk.Land.Coasts", SLONK_TEST_FLAGS)
bool FSlonkLandCoastsTest::RunTest(const FString& Parameters)
{
	// What lies and grows by the coasts (FPlanetTerrainSample::Sheltered, Brackish; SlonkScatter::BeachShare,
	// MangroveDensity), on the land tests' Earth worn at 256 a face. About its estuaries (rings about each funnel out to
	// twice its mouth's width), on the low flats (under 0.8 m) where the water beside is a third salt and more: the marsh's
	// ground (its median a half and more), no beach (sheltered from the waves), mangroves in the tropics (within 15 degrees
	// of the equator, their median chance a third and more) and none out of them (past 35 degrees). Along open coasts
	// (lines from coastal cells' middles to their seas', every 25 m, to the water), a beach on a fifth and more of the ground
	// under 1.5 m. On a beach nothing grows; and on a world without a land model nothing is sheltered or salt.
	using namespace SlonkLandTestHelpers;
	FPlanetTerrainParams P0 = LandTestEarth(); P0.Solvent = (uint8)ESolvent::Water;
	const int32 N = 256, NN = N * N, NC = 6 * NN;
	TSharedRef<FLandModel, ESPMode::ThreadSafe> M = SlonkLand::Build(P0, N);
	SlonkLand::Erode(*M, P0);
	FPlanetTerrainParams P = P0; P.Land = M;
	const double R = P.RadiusCm, CellCm = R * UE_DOUBLE_PI / (2.0 * N);
	auto CellD = [&](int32 C) { return M->CellDir(C / NN, C % N, (C % NN) / N); };
	TArray<double> FlatMarsh, TropicMangroves, ColdMangroves, OpenBeach;
	double FlatBeach = 0.0;
	int32 Estuaries = 0, OnBeach = 0, BeachGrowing = 0;
	auto Look = [&](const FVector& D, double& OutTrees, double& OutReeds, double& OutMangroves, double& OutBeach, FPlanetTerrainSample& OutS)
	{
		OutS = SlonkTerrain::Sample(P, D, 300.0);
		SlonkScatter::PlantsOfSample(P, D, OutS, OutTrees, OutReeds, &OutMangroves, &OutBeach);
		if (!OutS.bWater && OutBeach >= 0.95) { ++OnBeach; BeachGrowing += OutTrees > 0.05 || OutReeds > 0.05 || OutMangroves > 0.05 ? 1 : 0; }
	};
	// ---- about the estuaries ----
	for (int32 i = 0; i < M->MouthCells.Num(); ++i)
	{
		const uint32 Rec = M->MouthRecords[i];
		if (((Rec >> 30) & 3) != 2) { continue; }
		const int32 C = M->MouthCells[i];
		const double Wm = ((Rec >> 16) & 0x3FFF) * 1.0e3, Tc = ((Rec >> 8) & 0xFF) / 255.0, Lc = (Rec & 0xFF) * 2.5e4;
		const FVector At = M->RiverPoint(C, FMath::Max(Tc - Lc / FMath::Max(M->RiverReachCm(C), 1.0), 0.0));
		++Estuaries;
		const double Lat = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(At.Z, -1.0, 1.0)));
		const FVector E1 = FVector::CrossProduct(At, FMath::Abs(At.Z) < 0.9 ? FVector::ZAxisVector : FVector::XAxisVector).GetSafeNormal(), E2 = FVector::CrossProduct(At, E1);
		for (int32 r = 1; r <= 6; ++r)
		{
			for (int32 a = 0; a < 24; ++a)
			{
				const double Ang = UE_DOUBLE_TWO_PI * a / 24.0;
				const FVector D = (At + (E1 * FMath::Cos(Ang) + E2 * FMath::Sin(Ang)) * (r / 6.0 * 2.0 * Wm / R)).GetSafeNormal();
				double Tr, Re, Mg, Bc; FPlanetTerrainSample S;
				Look(D, Tr, Re, Mg, Bc, S);
				if (S.bWater || S.HeightCm > 80.0 || S.Brackish < 0.33f || S.Ice > 0.2f) { continue; }
				FlatMarsh.Add(S.Marsh);
				FlatBeach = FMath::Max(FlatBeach, Bc);
				if (FMath::Abs(Lat) < 15.0) { TropicMangroves.Add(Mg); }
				if (FMath::Abs(Lat) > 35.0) { ColdMangroves.Add(Mg); }
			}
		}
	}
	// ---- along the open coasts ----
	int32 Lines = 0;
	for (int32 C = 0; C < NC && Lines < 400; C += 7)
	{
		if (M->Surface[C] <= 0.f || M->Lake[C] >= 5.f) { continue; }
		int32 Sea = -1;
		for (int32 k = 0; k < 8 && Sea < 0; ++k) { const int32 X = M->Neighbour(C, k); if (X >= 0 && M->Surface[X] <= 0.f) { Sea = X; } }
		if (Sea < 0) { continue; }
		const FVector A = CellD(C), Way = (CellD(Sea) - A).GetSafeNormal();
		if (FMath::Abs(A.Z) > 0.8) { continue; }
		++Lines;
		for (double s = 0.0; s <= 1.5 * CellCm; s += 2500.0)
		{
			const FVector D = (A + Way * (s / R)).GetSafeNormal();
			double Tr, Re, Mg, Bc; FPlanetTerrainSample S;
			Look(D, Tr, Re, Mg, Bc, S);
			if (S.bWater) { break; }
			if (S.HeightCm <= 0.0 || S.HeightCm > 150.0 || S.Sheltered > 0.f || S.Ice > 0.2f) { continue; }
			OpenBeach.Add(Bc);
		}
	}
	// ---- without a land model ----
	int32 FieldPlaces = 0, FieldCoast = 0;
	{
		FRandomStream Rng(5051);
		for (int32 s = 0; s < 3000; ++s)
		{
			const FPlanetTerrainSample S = SlonkTerrain::Sample(P0, Rng.GetUnitVector(), 300.0);
			++FieldPlaces;
			FieldCoast += S.Sheltered != 0.f || S.Brackish != 0.f || S.Bank != 0.f || S.Marsh != 0.f ? 1 : 0;
		}
	}
	auto Median = [](TArray<double> A) { if (A.Num() == 0) { return -1.0; } A.Sort(); return A[A.Num() / 2]; };
	auto ShareOver = [](const TArray<double>& A, double V) { int32 K = 0; for (const double X : A) { K += X > V ? 1 : 0; } return A.Num() ? (double)K / A.Num() : 0.0; };
	const double Marsh = Median(FlatMarsh), Tropic = Median(TropicMangroves), ColdMost = ColdMangroves.Num() ? FMath::Max(ColdMangroves) : 0.0, Open = ShareOver(OpenBeach, 0.5);
	AddInfo(FString::Printf(TEXT("%d estuaries: on their salt low flats the marsh's ground %.2f (the median of %d places), a beach at most %.2f; mangroves in the tropics %.2f (%d), out of them at most %.2f (%d)"),
		Estuaries, Marsh, FlatMarsh.Num(), FlatBeach, Tropic, TropicMangroves.Num(), ColdMost, ColdMangroves.Num()));
	AddInfo(FString::Printf(TEXT("%d lines to open coasts: a beach on %.0f%% of %d places under 1.5 m; on a beach, %d of %d places with anything growing; without a land model, %d of %d places by its water"),
		Lines, Open * 100.0, OpenBeach.Num(), BeachGrowing, OnBeach, FieldCoast, FieldPlaces));
	TestTrue(TEXT("enough places looked at"), Estuaries >= 5 && FlatMarsh.Num() >= 50 && TropicMangroves.Num() >= 10 && ColdMangroves.Num() >= 10 && OpenBeach.Num() >= 100 && OnBeach >= 20);
	TestTrue(TEXT("the marsh on an estuary's salt low flats, and no beach there"), Marsh >= 0.5 && FlatBeach < 0.05);
	TestTrue(TEXT("mangroves there in the tropics"), Tropic >= 0.33);
	TestTrue(TEXT("and none out of them"), ColdMost < 0.01);
	TestTrue(TEXT("a beach along open coasts"), Open >= 0.2);
	TestEqual(TEXT("nothing growing on a beach"), BeachGrowing, 0);
	TestEqual(TEXT("nothing by the water on a world without a land model"), FieldCoast, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkLandRainShadowsTest, "Slonk.Land.RainShadows", SLONK_TEST_FLAGS)
bool FSlonkLandRainShadowsTest::RunTest(const FString& Parameters)
{
	// The rain the winds bring (SlonkLand::MakeRain), on the land tests' Earth given an Earth's winds (three cells, turning
	// the positive way), its model built at 256 a face: the land's median rain the field's own; across a range, the foot
	// 150 km into the wind wetter than the foot as far in its lee, nearly always; the subtropics' sinking air drier than
	// the convergence zone's and the storm tracks' rising air; the wetness the model is built with and the land is drawn
	// with the field's times the rain; and none without winds. On a world held to its star, the land under the star
	// wetter than about its terminator.
	using namespace SlonkLandTestHelpers;
	FPlanetTerrainParams P = LandTestEarth();
	P.Solvent = (uint8)ESolvent::Water;
	P.WindCells = 3; P.WindSense = 1.f; P.bRainWinds = true;
	const int32 N = 256;
	TSharedRef<FLandModel, ESPMode::ThreadSafe> M = SlonkLand::Build(P, N);
	FLandModel NoRain = *M;
	NoRain.Rain.Reset();
	TestTrue(TEXT("a world with winds has its rain"), M->HasRain());
	// The places: a Fibonacci sphere's, each on the land as built, each by its share of the sphere (all alike).
	constexpr int32 Num = 40000;
	auto Fib = [](int32 i) { const double Z = 1.0 - 2.0 * (i + 0.5) / Num, R = FMath::Sqrt(FMath::Max(0.0, 1.0 - Z * Z)), Ph = i * 2.399963229728653; return FVector(R * FMath::Cos(Ph), R * FMath::Sin(Ph), Z); };
	auto Land = [&M](const FVector& D) { return (double)M->Ground0[M->CellAt(D)]; };
	auto Median = [](TArray<double> V) { V.Sort(); return V.Num() ? V[V.Num() / 2] : 0.0; };
	TArray<double> OnLand, Tropics, Subtropics, Tracks;
	for (int32 i = 0; i < Num; ++i)
	{
		const FVector D = Fib(i);
		if (Land(D) <= 0.0) { continue; }
		const double R = M->RainAt(D), Lat = FMath::RadiansToDegrees(FMath::Asin(FMath::Abs(D.Z)));
		OnLand.Add(R);
		if (Lat < 6.0) { Tropics.Add(R); }
		else if (Lat > 18.0 && Lat < 32.0) { Subtropics.Add(R); }
		else if (Lat > 50.0 && Lat < 62.0) { Tracks.Add(R); }
	}
	const double Med = Median(OnLand);
	AddInfo(FString::Printf(TEXT("the land's rain against the field's at %d places: %.2f on the median; %.2f in the convergence zone (under 6 degrees), %.2f in the subtropics (18 to 32), %.2f in the storm tracks (50 to 62)"),
		OnLand.Num(), Med, Median(Tropics), Median(Subtropics), Median(Tracks)));
	TestTrue(TEXT("the land's median rain the field's own"), FMath::Abs(Med - 1.0) < 0.06);
	TestTrue(TEXT("the subtropics drier than the convergence zone and the storm tracks"), Subtropics.Num() > 100 && Median(Subtropics) < 0.8 * FMath::Min(Median(Tropics), Median(Tracks)));
	// Across ranges: crests 1.5 km up and more where the wind blows (a fifth of a jet's), with land 150 km either way along
	// it a kilometre and more under the crest, and the land 60 km either way across it a kilometre up and more (a range
	// across the wind, not a peak the air goes round).
	const double Arm = 1.5e7 / P.RadiusCm;
	TArray<double> Ratios;
	int32 Wetter = 0;
	for (int32 i = 0; i < Num; ++i)
	{
		const FVector D = Fib(i);
		const double Hc = Land(D);
		if (Hc < 1.5e5) { continue; }
		const FVector Wind = SlonkLand::RainWindAt(P, D);
		if (Wind.Size() < 0.2) { continue; }
		const FVector Way = Wind.GetSafeNormal();
		const FVector Up = (D - Way * Arm).GetSafeNormal(), Lee = (D + Way * Arm).GetSafeNormal();
		const double Hu = Land(Up), Hl = Land(Lee);
		if (Hu <= 0.0 || Hl <= 0.0 || Hc - FMath::Max(Hu, Hl) < 1.0e5) { continue; }
		const FVector Across = FVector::CrossProduct(D, Way);
		if (Land((D + Across * 0.4 * Arm).GetSafeNormal()) < 1.0e5 || Land((D - Across * 0.4 * Arm).GetSafeNormal()) < 1.0e5) { continue; }
		const double Ru = M->RainAt(Up), Rl = M->RainAt(Lee);
		Ratios.Add(Ru / FMath::Max(Rl, 0.01));
		Wetter += Ru > Rl ? 1 : 0;
	}
	const double ShareWetter = Ratios.Num() ? (double)Wetter / Ratios.Num() : 0.0;
	AddInfo(FString::Printf(TEXT("across %d ranges: the windward foot's rain over the lee's %.2f on the median, the windward wetter at %.0f%%"), Ratios.Num(), Median(Ratios), 100.0 * ShareWetter));
	TestTrue(TEXT("a range's windward foot wetter than its lee, nearly always"), Ratios.Num() >= 50 && Median(Ratios) > 1.4 && ShareWetter > 0.8);
	// The wetness: the model's the field's times the rain, and the land's as drawn too (with the model, against the same
	// model without its rain, where neither is held at 0 or 1).
	int32 Checked = 0, Off = 0, DrawnChecked = 0, DrawnOff = 0;
	FPlanetTerrainParams With = P; With.Land = M;
	FPlanetTerrainParams Without = P; Without.Land = MakeShared<FLandModel, ESPMode::ThreadSafe>(MoveTemp(NoRain));
	const double CellCm = P.RadiusCm * UE_DOUBLE_PI / (2.0 * N);
	for (int32 i = 0; i < Num; i += 13)
	{
		const FVector D = Fib(i);
		const int32 C = M->CellAt(D);
		if (M->Ground0[C] <= 0.0) { continue; }
		const FVector Cd = M->CellDir(C / (N * N), C % N, (C % (N * N)) / N);
		FPlanetTerrainParams Pf = P; Pf.bSmallValleys = false;
		const double Field = SlonkTerrain::SampleStructure(Pf, Cd, CellCm).Wet;
		const double Want = FMath::Clamp(Field * M->RainAt(Cd), 0.0, 1.0);
		++Checked; Off += FMath::Abs(M->Wet[C] - Want) > 1e-4 ? 1 : 0;
		const double A = SlonkTerrain::Sample(With, D, 1.0e4).Wet, B = SlonkTerrain::Sample(Without, D, 1.0e4).Wet;
		if (B < 0.02 || B > 0.98 || A < 0.02 || A > 0.98) { continue; }
		++DrawnChecked; DrawnOff += FMath::Abs(A - B * M->RainAt(D)) > 2e-3 ? 1 : 0;
	}
	AddInfo(FString::Printf(TEXT("the model's wetness the field's times the rain at %d of %d cells; the land as drawn at %d of %d places"), Checked - Off, Checked, DrawnChecked - DrawnOff, DrawnChecked));
	TestTrue(TEXT("the wetness the model is built with and the land is drawn with, the field's times the rain"), Checked > 500 && Off == 0 && DrawnChecked > 300 && DrawnOff == 0);
	// None without winds, nor on an airless world.
	FPlanetTerrainParams Still = P; Still.WindCells = 0;
	FPlanetTerrainParams Airless = P; Airless.bAirless = true;
	TSharedRef<FLandModel, ESPMode::ThreadSafe> Ms = SlonkLand::Build(Still, 64), Ma = SlonkLand::Build(Airless, 64);
	TestTrue(TEXT("no rain from winds on a world that lays out none, nor an airless one"), !Ms->HasRain() && !Ma->HasRain() && Ms->RainAt(FVector::XAxisVector) == 1.0);
	// Held to its star (along +X): the land within 35 degrees of it wetter than the land 80 to 100 degrees off it.
	FPlanetTerrainParams Locked = LandTestEarth();
	Locked.Climate = EClimateModel::Locked; Locked.ClimateAxis = FVector::XAxisVector; Locked.bRainWinds = true;
	TSharedRef<FLandModel, ESPMode::ThreadSafe> Ml = SlonkLand::Build(Locked, 128);
	// (Its land as drawn too: its heat under its star dries it before its rain is laid on, as the model's was. On a copy with
	// a hot day side (the sea 0.9 of the solvent's liquid range under its star, 0.3 at the terminator), so the heat dries
	// part of the land and not all: the order shows where the rain would have taken the ground past wholly wet before the
	// heat dried it (its share of the field's wetness and the rain over 1), which laid on first would have been held at 1.)
	{
		FPlanetTerrainParams Hot = Locked; Hot.DayN = 0.9f; Hot.TermN = 0.3f; Hot.NightN = -0.4f;
		TSharedRef<FLandModel, ESPMode::ThreadSafe> Mh = SlonkLand::Build(Hot, 128);
		FLandModel NoRainL = *Mh;
		NoRainL.Rain.Empty();
		FPlanetTerrainParams WithL = Hot; WithL.Land = Mh;
		FPlanetTerrainParams WithoutL = Hot; WithoutL.Land = MakeShared<FLandModel, ESPMode::ThreadSafe>(MoveTemp(NoRainL));
		int32 LChecked = 0, LOff = 0, LDried = 0, LOrder = 0;
		for (int32 i = 0; i < Num; i += 7)
		{
			const FVector D = Fib(i);
			if (Mh->Ground0[Mh->CellAt(D)] <= 0.0) { continue; }
			const FPlanetTerrainSample Sa = SlonkTerrain::Sample(WithL, D, 1.0e4), Sb = SlonkTerrain::Sample(WithoutL, D, 1.0e4);
			const double A = Sa.Wet, B = Sb.Wet, Rn = Mh->RainAt(D);
			if (B < 0.02 || B > 0.98 || A < 0.02 || A > 0.98 || Sa.Bank > 0.f) { continue; }
			++LChecked; LOff += FMath::Abs(A - B * Rn) > 2e-3 ? 1 : 0;
			// (How much its heat dried it, as the terrain reads it.)
			const double Dried = 1.0 - FMath::SmoothStep(0.5, 0.85, SlonkTerrain::TemperatureN(Hot, D, FMath::Max(Sb.HeightCm, 0.0)));
			if (Dried > 0.05 && Dried < 0.95) { ++LDried; LOrder += B / Dried * Rn > 1.02 ? 1 : 0; }
		}
		AddInfo(FString::Printf(TEXT("held to its star, hot under it: the land as drawn the field's times the rain at %d of %d places; %d of them part dried by its heat, %d where the rain laid on first would have been held at wholly wet"), LChecked - LOff, LChecked, LDried, LOrder));
		TestTrue(TEXT("a locked world's land drawn with its rain laid on after its heat dried it"), LChecked > 100 && LOff == 0 && LDried >= 50 && LOrder >= 10);
	}
	TArray<double> Under, Terminator;
	for (int32 i = 0; i < Num; ++i)
	{
		const FVector D = Fib(i);
		if (Ml->Ground0[Ml->CellAt(D)] <= 0.0) { continue; }
		const double Th = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(D.X, -1.0, 1.0)));
		if (Th < 35.0) { Under.Add(Ml->RainAt(D)); }
		else if (Th > 80.0 && Th < 100.0) { Terminator.Add(Ml->RainAt(D)); }
	}
	AddInfo(FString::Printf(TEXT("held to its star: %.2f under it (within 35 degrees, %d places), %.2f about its terminator (%d)"), Median(Under), Under.Num(), Median(Terminator), Terminator.Num()));
	TestTrue(TEXT("a locked world's land under its star wetter than about its terminator"), Ml->HasRain() && Under.Num() > 100 && Terminator.Num() > 100 && Median(Under) > 1.3 * Median(Terminator));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkLandCacheTest, "Slonk.Land.Cache", SLONK_TEST_FLAGS)
bool FSlonkLandCacheTest::RunTest(const FString& Parameters)
{
	// A world's worn model (on the game's grid, 6 x 1024 x 1024 on an Earth; its lakes draining so the beds they leave are
	// kept too, and as the game makes it, without), packed for the disk and read back: the same model bit for bit, in a few MB. Its fingerprint the same for the same world (with its model attached or not) and
	// another for another world, solvent, winds or grid; bytes of another fingerprint, cut short or broken not read. And the
	// disk: a model kept and read back, the longest unvisited let go of past the size kept.
	using namespace SlonkLandTestHelpers;
	FPlanetTerrainParams P = LandTestEarth();
	P.Solvent = (uint8)ESolvent::Water;
	// (With an Earth's winds, so its rain is kept too.)
	P.WindCells = 3; P.WindSense = 1.f; P.bRainWinds = true;
	const int32 N = SlonkLand::GameCells;
	// (And with its lakes draining, so the beds they leave are kept too.)
	const FErosionSettings Draining = LandTestDraining();
	const uint64 Fp = SlonkLand::Fingerprint(P, N, Draining);
	SlonkTests::FAsides Aside;
	// (As the game makes it, worn meanwhile.)
	Aside([&]()
	{
		TSharedRef<FLandModel, ESPMode::ThreadSafe> Md = SlonkLand::Build(P, N);
		SlonkLand::Erode(*Md, P);
		const uint64 Fd = SlonkLand::Fingerprint(P, N);
		TArray<uint8> Bd;
		SlonkLand::Pack(*Md, Fd, Bd);
		FLandModel Rd;
		bool bNoBeds = true;
		for (const uint64 Wd : Md->BedBits) { bNoBeds &= Wd == 0; }
		const bool bSameMade = SlonkLand::Unpack(Bd, Fd, Rd) && Rd.N == Md->N && Rd.Delta == Md->Delta && Rd.Flow == Md->Flow && Rd.Lake == Md->Lake && Rd.Rock == Md->Rock
			&& Rd.Mips.Num() == Md->Mips.Num() && Rd.bAnyDelta == Md->bAnyDelta && Rd.DeltaStep == Md->DeltaStep && Rd.Down == Md->Down && Rd.Surface == Md->Surface && Rd.WaterNear == Md->WaterNear && Md->RiverWinds.Num() > 0 && Rd.RiverWinds == Md->RiverWinds && Rd.HasWater()
			&& Md->RiverKnots.Num() > 0 && Rd.RiverKnots == Md->RiverKnots && Rd.NumRiverCells == Md->NumRiverCells && Rd.RiverFalls == Md->RiverFalls && Rd.RiverBends == Md->RiverBends && Md->MouthCells.Num() > 0 && Rd.MouthCells == Md->MouthCells
			&& Md->ShoreMasks.Num() > 0 && Rd.ShoreBits == Md->ShoreBits && Rd.ShoreMasks == Md->ShoreMasks && Rd.ShoreLevels == Md->ShoreLevels && Rd.ShoreKinds == Md->ShoreKinds
			&& Rd.ShoreBits2 == Md->ShoreBits2 && Rd.ShoreMasks2 == Md->ShoreMasks2 && Rd.ShoreLevels2 == Md->ShoreLevels2 && Rd.ShoreKinds2 == Md->ShoreKinds2 && Md->HasRain() && Rd.Rain == Md->Rain
			&& bNoBeds && Rd.BedLevels.Num() == 0 && Rd.BedRank.Num() == 0;
		AddInfo(FString::Printf(TEXT("as the game makes it: packed to %.2f MB, read back %s"), Bd.Num() / 1048576.0, bSameMade ? TEXT("the same") : TEXT("NOT the same")));
		TestTrue(TEXT("a model made as the game makes it, with no beds, packed and read back the same"), bSameMade && Fd != Fp);
	});
	const double T0 = FPlatformTime::Seconds();
	TSharedRef<FLandModel, ESPMode::ThreadSafe> M = SlonkLand::Build(P, N);
	SlonkLand::Erode(*M, P, Draining);
	const double T1 = FPlatformTime::Seconds();
	TArray<uint8> Bytes;
	SlonkLand::Pack(*M, Fp, Bytes);
	const double T2 = FPlatformTime::Seconds();
	FLandModel R;
	const bool bRead = SlonkLand::Unpack(Bytes, Fp, R);
	const double T3 = FPlatformTime::Seconds();
	// (Falls the model has, and read back the same.)
	int32 Falls = 0;
	for (const uint32 Fl : M->RiverFalls) { Falls += Fl != 0 ? 1 : 0; }
	const bool bSame = bRead && R.N == M->N && R.Delta == M->Delta && R.Flow == M->Flow && R.Lake == M->Lake && R.Rock == M->Rock
		&& R.Mips.Num() == M->Mips.Num() && R.bAnyDelta == M->bAnyDelta && R.RadiusCm == M->RadiusCm && R.DeltaStep == M->DeltaStep
		&& R.Down == M->Down && R.Surface == M->Surface && R.WaterNear == M->WaterNear && M->RiverWinds.Num() > 0 && R.RiverWinds == M->RiverWinds && R.HasWater()
		&& M->RiverKnots.Num() > 0 && R.RiverKnots == M->RiverKnots && R.NumRiverCells == M->NumRiverCells && Falls > 0 && R.RiverFalls == M->RiverFalls && M->RiverBends.Num() > 0 && R.RiverBends == M->RiverBends && M->RiverGorges.Num() > 0 && R.RiverGorges == M->RiverGorges && M->MouthCells.Num() > 0 && R.MouthCells == M->MouthCells && R.MouthRecords == M->MouthRecords && R.MouthOutlets == M->MouthOutlets && R.MouthShapes == M->MouthShapes && R.DeltaShapes == M->DeltaShapes && M->DeltaShapes.Num() > 0 && R.DeltaFields == M->DeltaFields && R.MouthNearCell == M->MouthNearCell && R.MouthNearIndex == M->MouthNearIndex && R.MouthFrames == M->MouthFrames
		&& M->ShoreMasks.Num() > 0 && R.ShoreBits == M->ShoreBits && R.ShoreMasks == M->ShoreMasks && R.ShoreLevels == M->ShoreLevels
		&& M->ShoreMasks2.Num() > 0 && R.ShoreBits2 == M->ShoreBits2 && R.ShoreMasks2 == M->ShoreMasks2 && R.ShoreLevels2 == M->ShoreLevels2
		&& R.ShoreKinds == M->ShoreKinds && R.ShoreKinds2 == M->ShoreKinds2 && M->BedLevels.Num() > 0 && R.BedBits == M->BedBits && R.BedLevels == M->BedLevels && R.BedRank == M->BedRank && M->HasRain() && R.Rain == M->Rain;
	const double Held = (double)M->Delta.Num() * (4 + 1 + 4 + 4 + 1 + 4) + 16.0 * M->RiverKnots.Num() + 16.0 * M->MouthCells.Num() + M->DeltaShapes.Num() + 8.0 * M->ShoreBits.Num() + 12.0 * M->ShoreMasks.Num() + 8.0 * M->ShoreBits2.Num() + 12.0 * M->ShoreMasks2.Num() + M->Rain.Num();
	AddInfo(FString::Printf(TEXT("a world's model (6 x %d x %d) worn in %.1f s; packed in %.2f s to %.2f MB, %.1f%% of the %.1f MB it holds; read back in %.2f s, %s"),
		N, N, T1 - T0, T2 - T1, Bytes.Num() / 1048576.0, 100.0 * Bytes.Num() / Held, Held / 1048576.0, T3 - T2, bSame ? TEXT("the same bit for bit") : TEXT("NOT the same")));
	// (A few MB: under 8 for 512 cells a face, four times as many cells four times as many.)
	TestTrue(TEXT("a model packed and read back the same, in a few MB"), bSame && Bytes.Num() < 8.0 * 1048576 * FMath::Square(N / 512.0));
	// Secondary outlets are reconstructed from the persisted delta mask.
	int32 Derived = 0;
	for (const int32 Start : R.MouthFields)
	{
		if (Start < 0) { continue; }
		const uint8* Field = R.DeltaFields.GetData() + Start;
		const uint8* Count = Field + 4 + 2 * Field[2] * Field[3];
		Derived += *Count;
		const uint8* Ch = Count + 1;
		for (int32 I = 0; I < *Count; ++I)
		{
			const int32 Np = Ch[0];
			bool bDownhill = Np >= 3 && Np <= 24 && Ch[1] == 2;
			int32 Previous = 65535;
			for (int32 K = 1; K < Np; ++K)
			{
				const uint8* Level = Ch + 8 + K * 6 + 4;
				const int32 Here = Level[0] | (Level[1] << 8);
				bDownhill &= Here <= Previous;
				Previous = Here;
			}
			TestTrue(TEXT("New distributary descends to sea level"), bDownhill && Previous == 0);
			Ch += 8 + Np * 6;
		}
	}
	TestTrue(TEXT("The cached test world has secondary outlets"), Derived > 0);
	AddInfo(FString::Printf(TEXT("Rebuilt %d secondary outlets on the cached world"), Derived));
	// The fingerprint: of what makes the model.
	FPlanetTerrainParams Other = P; Other.Seed += FVector(1.0, 0.0, 0.0);
	FPlanetTerrainParams Meth = P; Meth.Solvent = (uint8)ESolvent::Methane;
	FPlanetTerrainParams Still = P; Still.WindCells = 0;
	FPlanetTerrainParams Worn = P; Worn.Land = M;
	TestTrue(TEXT("the same world, the same fingerprint, its model attached or not"), SlonkLand::Fingerprint(P, N, Draining) == Fp && SlonkLand::Fingerprint(Worn, N, Draining) == Fp);
	TestTrue(TEXT("another world, solvent, winds, grid or wear, another"), SlonkLand::Fingerprint(Other, N, Draining) != Fp && SlonkLand::Fingerprint(Meth, N, Draining) != Fp && SlonkLand::Fingerprint(Still, N, Draining) != Fp
		&& SlonkLand::Fingerprint(P, 256, Draining) != Fp && SlonkLand::Fingerprint(P, N) != Fp);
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
	// (And a model whose rivers' records are one short of its rivers, one whose shores' records are one short of the cells
	// its shores mark, and one kept by the version before: refused by its version, and by its hash, which is seeded with it;
	// and never looked for, the fingerprint holding the version too.)
	TArray<uint8> ShortRecords, ShortShores, ShortSeconds, OldVersion = Bytes;
	{
		FLandModel Fewer = *M;
		Fewer.RiverKnots.Pop();
		SlonkLand::Pack(Fewer, Fp, ShortRecords);
		FLandModel FewerShores = *M;
		FewerShores.ShoreMasks.Pop(); FewerShores.ShoreLevels.Pop();
		SlonkLand::Pack(FewerShores, Fp, ShortShores);
		FLandModel FewerSeconds = *M;
		FewerSeconds.ShoreMasks2.Pop(); FewerSeconds.ShoreLevels2.Pop();
		SlonkLand::Pack(FewerSeconds, Fp, ShortSeconds);
		const uint32 Before = 17;
		FMemory::Memcpy(OldVersion.GetData() + 4, &Before, sizeof(Before));
	}
	FLandModel X;
	AddExpectedMessagePlain(TEXT("Failed to uncompress memory"), ELogVerbosity::Error, EAutomationExpectedMessageFlags::Contains, -1);
	TestFalse(TEXT("bytes of another fingerprint not read"), SlonkLand::Unpack(Bytes, Fp + 1, X));
	TestFalse(TEXT("bytes cut short not read"), SlonkLand::Unpack(Cut, Fp, X));
	TestFalse(TEXT("broken bytes not read"), SlonkLand::Unpack(Bad, Fp, X));
	TestFalse(TEXT("cells whose hash is broken not read"), SlonkLand::Unpack(BadHash, Fp, X));
	TestFalse(TEXT("cells to be read at another step not read"), SlonkLand::Unpack(BadStep, Fp, X) || SlonkLand::Unpack(NanStep, Fp, X));
	TestFalse(TEXT("rivers' or shores' records that do not match its rivers or shores not read, nor a model of the version before"),
		ShortRecords.Num() == 0 || ShortShores.Num() == 0 || ShortSeconds.Num() == 0 || SlonkLand::Unpack(ShortRecords, Fp, X) || SlonkLand::Unpack(ShortShores, Fp, X)
		|| SlonkLand::Unpack(ShortSeconds, Fp, X) || SlonkLand::Unpack(OldVersion, Fp, X));
	TestTrue(TEXT("and the bytes as kept read"), SlonkLand::Unpack(Bytes, Fp, X));
	// The disk, in a folder of the test's own: three small models kept a minute apart, the first then visited (read
	// back), and a fourth kept past the size kept for three: the longest unvisited (the second) goes, the visited first
	// stays.
	// (Not in the automation's own: that is emptied by whichever other editor begins its tests meanwhile, tools/run_tests.py.)
	const FString Dir = FPaths::Combine(FPlatformProcess::UserTempDir(), FString::Printf(TEXT("SlonkLandCacheTest_%u"), FPlatformProcess::GetCurrentProcessId()));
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

/** The fewest crossings of a lake's level by land the gullies cut a metre and more, within a step of its shore's points, the
 *  check of cliffs where a range comes down to a lake must look at on Slonk.Land.Water's world (there 140, of some 5500
 *  crossings in all: where they are held, or their ridges stand, they do not cut). */
constexpr int32 LakeCliffCrossingsLeast = 70;

/** The checks of a world's rivers and lakes on its land (Slonk.Land.Water), on any world worn any way: asked of a test, they
 *  pass or fail it; asked of none (Lab.Land.Worlds, several worlds at once), they are kept, with how many of the places
 *  each looks at are at fault, how badly, and where the worst is. */

struct FLandWaterCheck
{
	/** One kind of fault: the places looked at, those at fault, the steps (or whatever it counts) at them, the worst and where. */
	struct FKind { FString What; int32 Places = 0, Bad = 0, Steps = 0, DeepPlaces = 0, DeepBad = 0; double WorstCm = 0.0; FVector At = FVector::ZeroVector; int32 Cell = -1; };
	FAutomationTestBase* Test = nullptr;
	/** How many times as many places to look at as the test does. */
	int32 More = 1;
	/** The model's cells along a face (the game's), and whether only the rivers' routes are looked at (the lab's, quick). */
	int32 FaceN = SlonkLand::GameCells;
	bool bRoutesOnly = false;
	TArray<FKind> Kinds;
	TArray<FString> Infos, Failed;
	/** The cells whose rivers cut 200 m and more under the land on their way (the lab's; empty in the test). */
	TArray<uint8> DeepCut;

	bool Run(const FPlanetTerrainParams& P, const FErosionSettings& Worn);

private:
	FCriticalSection Keep;
	void AddInfo(const FString& Line) { FScopeLock Lock(&Keep); if (Test) { Test->AddInfo(Line); } else { Infos.Add(Line); } }
	void TestTrue(const TCHAR* What, bool bIs) { FScopeLock Lock(&Keep); if (Test) { Test->TestTrue(What, bIs); } else if (!bIs) { Failed.Add(What); } }
	void TestEqual(const TCHAR* What, int32 Is, int32 Want) { FScopeLock Lock(&Keep); if (Test) { Test->TestEqual(What, Is, Want); } else if (Is != Want) { Failed.Add(What); } }
	/** A place looked at: how many faults there, and the worst of them. */
	void Place(const TCHAR* What, int32 Cell, const FVector& At, int32 Steps, double WorstCm)
	{
		FScopeLock Lock(&Keep);
		FKind* K = Kinds.FindByPredicate([What](const FKind& k) { return k.What == What; });
		if (!K) { K = &Kinds.AddDefaulted_GetRef(); K->What = What; }
		const bool bDeep = DeepCut.IsValidIndex(Cell) && DeepCut[Cell];
		++K->Places; K->DeepPlaces += bDeep ? 1 : 0;
		if (Steps <= 0) { return; }
		++K->Bad; K->Steps += Steps; K->DeepBad += bDeep ? 1 : 0;
		if (K->Cell < 0 || WorstCm > K->WorstCm) { K->WorstCm = WorstCm; K->At = At; K->Cell = Cell; }
	}
};

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkLandWaterTest, "Slonk.Land.Water", SLONK_TEST_FLAGS)
bool FSlonkLandWaterTest::RunTest(const FString& Parameters)
{
	FPlanetTerrainParams P = SlonkLandTestHelpers::LandTestEarth();
	P.Solvent = (uint8)ESolvent::Water;
	FLandWaterCheck Check;
	Check.Test = this;
	return Check.Run(P, FErosionSettings::For(Check.FaceN));
}

bool FLandWaterCheck::Run(const FPlanetTerrainParams& P, const FErosionSettings& Worn)
{
	// The lakes and rivers on a worn Earth-like world's land (on the game's own grid, worn as the game wears it: a
	// coarser one hides faults the game shows): its rivers brought down onto the land they cross the same way each time,
	// never rising, and none of them standing over the land (but by a lake, where the land is filled up under them
	// gently); each lake under water at its one level; each great river wet across its course, about as wide as its flow
	// makes it, its water between its cells' levels, its floodplain at its level (no slot, no causeway), its channel
	// running on unbroken through each cell's middle; no step in the land or the water anywhere near a river (across it
	// out to where its valley ends, about its bends, where rivers meet, out of a lake) that the land without its water
	// does not have; its mouth meeting the sea and its inflow a lake without a step; none of a river cut where the sample
	// is coarser than it; the land far from any water as the wear left it; and what a sample by a river costs.
	using namespace SlonkLandTestHelpers;
	const int32 N = FaceN, NC = 6 * N * N;
	const double CellCm = P.RadiusCm * UE_DOUBLE_PI / (2.0 * N);
	TSharedRef<FLandModel, ESPMode::ThreadSafe> M = SlonkLand::Build(P, N);
	// Worn with its rivers falling straight from cell to cell, then brought down onto the land (twice: the same each time).
	FErosionSettings Straight = Worn;
	Straight.bCarveRivers = false;
	// (And the same land worn with its lakes as the model's cells see them, not let down to the land's own sills: how
	// much of their water the sills let go. Only the test asks it: a second wear, meanwhile.)
	TSharedRef<FLandModel, ESPMode::ThreadSafe> Unlowered = Test ? SlonkLand::Build(P, N) : M;
	SlonkTests::FAsides Meanwhile;
	if (Test)
	{
		Meanwhile([&]()
		{
			FErosionSettings AsSeen = Straight;
			AsSeen.bLowerLakes = false;
			SlonkLand::Erode(*Unlowered, P, AsSeen);
		});
	}
	SlonkLand::Erode(*M, P, Straight);
	const TArray<float> Surface0 = M->Surface;
	double CarveS = 0.0;
	bool bSameCarve = false;
	{
		FLandModel Again = *M;
		// (The same each time: the test's own question, once over.)
		if (Test) { Meanwhile([&]() { SlonkLand::CarveRivers(Again, P); }); }
		const double Tc = FPlatformTime::Seconds();
		SlonkLand::CarveRivers(*M, P);
		CarveS = FPlatformTime::Seconds() - Tc;
		Meanwhile.Wait();
		if (!Test) { Again = *M; }
		bSameCarve = Again.Surface == M->Surface && Again.RiverKnots == M->RiverKnots && Again.RiverFalls == M->RiverFalls && Again.RiverBends == M->RiverBends && Again.RiverGorges == M->RiverGorges && Again.MouthCells == M->MouthCells && Again.MouthRecords == M->MouthRecords && Again.MouthOutlets == M->MouthOutlets && Again.MouthShapes == M->MouthShapes && Again.DeltaShapes == M->DeltaShapes && M->RiverKnots.Num() == M->NumRiverCells;
	}
	FPlanetTerrainParams Wet = P; Wet.Land = M;
	Wet.bSmallValleys = false;
	int32 LakeCells0 = 0, LakeCells1 = 0, Lakes0 = 0, Lakes1 = 0; double Water0 = 0.0, Water1 = 0.0;
	if (Test)
	{
		auto CountLakes = [NC](const FLandModel& L, int32& Cells, int32& Lakes, double& Water)
		{
			TArray<uint8> Done;
			Done.SetNumZeroed(NC);
			TArray<int32> Stack;
			for (int32 C = 0; C < NC; ++C)
			{
				if (L.Lake[C] < 100.f) { continue; }
				++Cells; Water += L.Lake[C] / 100.0;
				if (Done[C]) { continue; }
				++Lakes;
				Stack.Reset(); Stack.Add(C); Done[C] = 1;
				while (Stack.Num() > 0)
				{
					const int32 X = Stack.Pop(EAllowShrinking::No);
					for (int32 K = 0; K < 8; ++K) { const int32 Nb = L.Neighbour(X, K); if (!Done[Nb] && L.Lake[Nb] >= 100.f) { Done[Nb] = 1; Stack.Add(Nb); } }
				}
			}
		};
		CountLakes(*Unlowered, LakeCells0, Lakes0, Water0);
		CountLakes(*M, LakeCells1, Lakes1, Water1);
	}
	AddInfo(FString::Printf(TEXT("the lakes let down to the land's own sills: %d lakes of %d cells as the model's cells see them, %d of %d cells let down (%.0f%% of the cells, %.0f%% of the water kept)"),
		Lakes0, LakeCells0, Lakes1, LakeCells1, 100.0 * LakeCells1 / FMath::Max(LakeCells0, 1), 100.0 * Water1 / FMath::Max(Water0, 1.0)));
	{
		// (The lakes now: how many, and how much of the land is under them, and of which kind.)
		int32 Cells = 0, Lakes = 0, ByKind[3] = { 0, 0, 0 };
		TArray<uint8> Done;
		Done.SetNumZeroed(NC);
		TArray<int32> Stack;
		for (int32 C = 0; C < NC; ++C)
		{
			if (M->Lake[C] < 100.f) { continue; }
			++Cells;
			if (Done[C]) { continue; }
			++Lakes;
			ByKind[M->LakeKind.Num() == NC ? FMath::Min<int32>(M->LakeKind[C], 2) : 0] += 1;
			Stack.Reset(); Stack.Add(C); Done[C] = 1;
			while (Stack.Num() > 0)
			{
				const int32 X = Stack.Pop(EAllowShrinking::No);
				for (int32 K = 0; K < 8; ++K) { const int32 Nb = M->Neighbour(X, K); if (!Done[Nb] && M->Lake[Nb] >= 100.f) { Done[Nb] = 1; Stack.Add(Nb); } }
			}
		}
		AddInfo(FString::Printf(TEXT("the lakes as worn: %d (%d open, %d salt, %d pans) over %d cells (%.2f%% of them); in letting them down, %d times a higher lake let out under its lip by a lower one's way out, %d lower lakes held over that; %d closed lakes over their lips opened, %d balanced again under them"),
			Lakes, ByKind[0], ByKind[1], ByKind[2], Cells, 100.0 * Cells / NC, M->LakesLetOut, M->LakesHeld, M->ClosedOpened, M->ClosedKept));
	}
	// The same worn land without its water.
	TSharedRef<FLandModel, ESPMode::ThreadSafe> Bare = MakeShared<FLandModel, ESPMode::ThreadSafe>(*M);
	Bare->WaterNear.Reset();
	FPlanetTerrainParams Dry = P; Dry.Land = Bare;
	// (These checks are of how the model's rivers and lakes meet the land: without the small valleys the field cuts between
	// them, which have their own check below.)
	Dry.bSmallValleys = false;
	auto Top = [](const FPlanetTerrainSample& S) { return S.bWater ? S.WaterCm : S.HeightCm; };
	auto DirOf = [&M, N](int32 C) { return M->CellDir(C / (N * N), C % N, (C % (N * N)) / N); };
	// (A river's width, depth and bank, as the field makes them: 3 m x sqrt(Q), 0.35 m x Q^0.4, 0.3 depths and 30 cm.)
	auto WidthOf = [](double Q) { return 300.0 * FMath::Sqrt(Q); };
	auto DepthOf = [](double Q) { return 35.0 * FMath::Pow(Q, 0.4); };
	// (A river's flat floor to a side, as WaterAt and the carve have it: by its flow, fall, rock and height over its base
	// level, at T along a cell's reach (SlonkLand::ValleyFloorCm); and how steeply a cell's reach runs, over the chord to
	// where it runs.)
	auto FloorOf = [&](double Q, double Fall, int32 C, double T) { return SlonkLand::ValleyFloorCm(300.0 * FMath::Sqrt(Q), Fall, M->RiverHardness(C, T), M->RiverRiseCm(C, T)); };
	// (Where a river runs in a gorge (SlonkLand::GorgeShape): how much of one at T along a cell's reach, by how far the land
	// beside it stands over it (FLandModel::RiverGorgeOverCm), and the floor's half-width there for a floor of Plain where
	// the land is low. Its
	// floodplain is checked only out of one: in one its floor narrows and its walls steepen, which have their own checks.)
	// (Side: 1 its left, -1 its right, 0 whichever is the more a gorge's.)
	auto GorgeAt = [&](int32 C, double T, double Q, double PlainCm, double* OutPlain, int32 Side = 0)
	{
		double Pl = PlainCm, Sl = 0.0;
		if (!M->bGorges) { if (OutPlain) { *OutPlain = PlainCm; } return 0.0; }
		// (Its reach's, as WaterAt reads it: how far the land beside stands over it and how hard its rock is, toward the next
		// river reach's.)
		const double Over = Side > 0 ? M->RiverGorgeOverCm(C, T, true) : Side < 0 ? M->RiverGorgeOverCm(C, T, false) : FMath::Max(M->RiverGorgeOverCm(C, T, true), M->RiverGorgeOverCm(C, T, false));
		const double Gz = SlonkLand::GorgeShape(PlainCm, 300.0 * FMath::Sqrt(Q), Over, M->RiverHardness(C, T), Pl, Sl);
		if (OutPlain) { *OutPlain = Pl; }
		return Gz;
	};

	auto Pct = [](TArray<double> V, double Q) { if (V.Num() == 0) { return 0.0; } V.Sort(); return V[FMath::Clamp(FMath::FloorToInt32(Q * (V.Num() - 1)), 0, V.Num() - 1)]; };
	auto TopAt0 = [&](const FPlanetTerrainParams& Pp, const FVector& D) { return Top(SlonkTerrain::SampleStructure(Pp, D, 0.0)); };
	// (Across a river's course: a step along it of tens of metres is a vector under GetSafeNormal's own floor, so its own.)
	auto Across = [](const FVector& Mid, const FVector& Ahead) { return FVector::CrossProduct(Mid, (Ahead - Mid).GetSafeNormal(1.0e-30)).GetSafeNormal(); };
	auto ReachOf = [&](int32 C) { return M->RiverReachCm(C); };
	auto FallAt = [&](int32 C) { const int32 R = M->DownOf(C); return R < 0 ? 0.0 : FMath::Max((double)M->Surface[C] - (double)M->Surface[R], 0.0) / FMath::Max(FMath::Acos(FMath::Clamp(FVector::DotProduct(M->RiverPoint(C, 0.0), M->RiverPoint(C, 1.0)), -1.0, 1.0)) * P.RadiusCm, 1.0); };
	// (A great river's floor as WaterAt draws it about a run of its points (65 a reach; their cells, flows and floors Cs, Qs,
	// Pls): in a gorge, about its channel where its walls follow its winding and wide enough to hold its channel about its
	// cells' middles (FLandModel::RiverMeanderCm), its sides blended past its reaches' ends as far as an end is a reach's
	// nearest point (SlonkLand::GorgeLean), its floor wandering about its rule (SlonkLand::FloorWander). Whether a point lies
	// past it: past every point's floor, as the carve's refit reads it.)
	struct FFloorRun { TArray<FVector> Chan, Left, Out; TArray<double> Follow, Hold, OverL, OverR, Meander; TArray<float> Hard; };
	auto MakeFloorRun = [&](const TArray<FVector>& Run, const TArray<int32>& Cs, const TArray<double>& Qs)
	{
		FFloorRun Fr;
		for (int32 k = 0; k < Run.Num(); ++k)
		{
			const int32 X = Cs[k], Y = M->DownOf(X);
			const double T = (k % 65) / 64.0;
			const bool bStemX = Y >= 0 && M->DownOf(Y) >= 0 && M->UpOf(Y) == X && M->IsRiver(Y);
			const double Fx = FMath::Lerp(FallAt(X), bStemX ? FallAt(Y) : FallAt(X), T);
			double Follow = 0.0;
			const double Meander = M->RiverMeanderCm(X, T, 300.0 * FMath::Sqrt(Qs[k]), Fx, M->RiverFall(X), &Follow);
			const FVector Way = k % 65 == 64 ? Run[k] - Run[k - 1] : Run[k + 1] - Run[k];
			const FVector Left = FVector::CrossProduct(Run[k], Way).GetSafeNormal(1.0e-30);
			Fr.Chan.Add((Run[k] + Left * (Meander / P.RadiusCm)).GetSafeNormal()); Fr.Left.Add(Left);
			Fr.Follow.Add(Follow); Fr.Hold.Add((1.0 - Follow) * FMath::Abs(Meander)); Fr.Meander.Add(Meander);
			Fr.OverL.Add(M->RiverGorgeOverCm(X, T, true)); Fr.OverR.Add(M->RiverGorgeOverCm(X, T, false)); Fr.Hard.Add(M->RiverHardness(X, T));
			// (Past its ends, its way on from its first or last piece, as WaterAt reads its course: 64 points' worth over its pieces.)
			const int32 Pc = 64 / M->RiverCoursePieces(X);
			Fr.Out.Add(k % 65 == 0 ? (Run[k] - Run[k + Pc]).GetSafeNormal(1.0e-30) : k % 65 == 64 ? (Run[k] - Run[k - Pc]).GetSafeNormal(1.0e-30) : FVector::ZeroVector);
		}
		return Fr;
	};
	// (Each of a run's points' floor about a point At, as WaterAt draws it: how far At lies off it, the floor's half-width, and
	// the slope its side rises from it at (SlonkLand::ValleySlope, a gorge's steeper); Each's false stops it.)
	auto RunFloors = [&](const TArray<FVector>& Run, const FFloorRun& Fr, const TArray<double>& Qs, const TArray<double>& Pls, const FVector& At,
		TFunctionRef<bool(int32 K, double Off, double PlainG, double Slope)> Each)
	{
		TArray<double, TInlineAllocator<4>> Dn;
		Dn.Init(TNumericLimits<double>::Max(), (Run.Num() + 64) / 65);
		for (int32 k = 0; k < Run.Num(); ++k) { Dn[k / 65] = FMath::Min(Dn[k / 65], FMath::Acos(FMath::Clamp(FVector::DotProduct(At, Run[k]), -1.0, 1.0)) * P.RadiusCm); }
		const double Fw = SlonkLand::FloorWander(At, P.RadiusCm);
		for (int32 k = 0; k < Run.Num(); ++k)
		{
			const double D = FMath::Acos(FMath::Clamp(FVector::DotProduct(At, Run[k]), -1.0, 1.0)) * P.RadiusCm;
			double PlainG = Pls[k] * Fw, Sl = SlonkLand::ValleySlope, Off = D;
			if (M->bGorges)
			{
				const double Beyond = Fr.Out[k].IsZero() ? 0.0 : FMath::Max(FVector::DotProduct(At - Run[k], Fr.Out[k]), 0.0) * P.RadiusCm * (1.0 - FMath::SmoothStep(0.0, 0.15 * Dn[k / 65] + 2000.0, D - Dn[k / 65]));
				const double Signed = (FVector::DotProduct(At - Run[k], Fr.Left[k]) >= 0.0 ? D : -D) - Fr.Meander[k];
				const double Lean = SlonkLand::GorgeLean(Signed, D, Beyond);
				const double Gz = SlonkLand::GorgeShape(Pls[k] * Fw, 300.0 * FMath::Sqrt(Qs[k]), FMath::Lerp(Fr.OverR[k], Fr.OverL[k], Lean), Fr.Hard[k], PlainG, Sl, Fr.Hold[k]);
				Off = FMath::Lerp(D, FMath::Acos(FMath::Clamp(FVector::DotProduct(At, Fr.Chan[k]), -1.0, 1.0)) * P.RadiusCm, Fr.Follow[k] * Gz);
			}
			if (!Each(k, Off, PlainG, Sl)) { return; }
		}
	};
	auto PastFloor = [&](const TArray<FVector>& Run, const FFloorRun& Fr, const TArray<double>& Qs, const TArray<double>& Pls, const FVector& At)
	{
		bool bPast = true;
		RunFloors(Run, Fr, Qs, Pls, At, [&](int32, double Off, double PlainG, double) { if (Off <= PlainG) { bPast = false; } return bPast; });
		return bPast;
	};
	// (A greater river's course about where a stream joins it at R, into it and on from it (UpOf(R)'s reach and R's), 65
	// points a reach, with its level, floodplain, bank and flow, and the cell each lies on: its flow and fall along a reach as
	// WaterAt has them, toward the next reach's where it is that reach's main stem, so its floor widens as the drawn one does.)
	struct FMainRun { TArray<FVector> P; TArray<double> Level, Plain, Bank, Q; TArray<int32> Cell; };
	auto MainRunAt = [&](int32 R)
	{
		FMainRun Mr;
		for (const TPair<int32, int32>& Xy : { TPair<int32, int32>(M->UpOf(R), R), TPair<int32, int32>(R, M->DownOf(R)) })
		{
			const int32 X = Xy.Key, Y = Xy.Value;
			const bool bStemX = M->DownOf(Y) >= 0 && M->UpOf(Y) == X && M->IsRiver(Y);
			for (int32 s = 0; s <= 64; ++s)
			{
				const double Tq = s / 64.0;
				const double Qx = FMath::Lerp(M->DischargeM3s(X), bStemX ? M->DischargeM3s(Y) : M->DischargeM3s(X), Tq);
				const double Fx = FMath::Lerp(FallAt(X), bStemX ? FallAt(Y) : FallAt(X), Tq);
				Mr.P.Add(M->RiverPoint(X, Tq)); Mr.Level.Add(M->RiverLevelAt(X, Y, Tq));
				Mr.Plain.Add(FloorOf(Qx, Fx, X, Tq)); Mr.Bank.Add(0.3 * DepthOf(Qx) + 30.0); Mr.Q.Add(Qx); Mr.Cell.Add(X);
			}
		}
		return Mr;
	};
	// (The ground of a greater river's valley about its run, as WaterAt draws it, at At: its floor at its level and bank, its
	// sides rising from the floor's edge at their slope; the least over the run.)
	auto ValleyGroundAt = [&](const FMainRun& Mr, const FFloorRun& Fr, const FVector& At)
	{
		double Ground = TNumericLimits<double>::Max();
		RunFloors(Mr.P, Fr, Mr.Q, Mr.Plain, At, [&](int32 K, double Off, double PlainG, double Slope) { Ground = FMath::Min(Ground, Mr.Level[K] + Mr.Bank[K] + Slope * FMath::Max(Off - PlainG, 0.0)); return true; });
		return Ground;
	};
	// (The checks that look at the first so many cells take them scattered over the whole world, not one strip of a face:
	// 1000003 is coprime to the cells' count.)
	auto Scatter = [NC](int64 K) { return (int32)((K * 1000003LL) % NC); };

	// ---- what a sample by a river costs, against one there without its water: before the other checks begin, whose threads
	// would be at the same memory (twenty rounds of 600 samples each way, taken in turn, and each way's best round: a stall in
	// one round does not count; and where it looks too dear it is measured for longer, up to fifteen times as long, for the other
	// editors of a full run can have the memory for all of the twenty: what is dear by itself stays so) ----
	double NearT = 1.0e9, FarT = 1.0e9;
	{
		TArray<FVector> Pts;
		for (int64 Kc = 0; Kc < NC && Pts.Num() < 600; ++Kc) { const int32 C = Scatter(Kc); if (M->IsRiver(C)) { Pts.Add(M->RiverPoint(C, 0.5)); } }
		for (int32 Round = 0; Round < 20 || (Round < 300 && NearT > 3.0 * FarT); ++Round)
		{
			for (int32 Way = 0; Way < 2; ++Way)
			{
				const double T0 = FPlatformTime::Seconds();
				for (const FVector& Pt : Pts) { SlonkTerrain::SampleStructure(Way == 0 ? Wet : Dry, Pt, 100.0); }
				const double Each = (FPlatformTime::Seconds() - T0) / FMath::Max(Pts.Num(), 1);
				(Way == 0 ? NearT : FarT) = FMath::Min(Way == 0 ? NearT : FarT, Each);
			}
		}
	}
	// ---- and what one of the land's fine tiles costs (FLandDetailTiles), before they begin as well: seven made one after another on
	// land away from water, the middle one's time ----
	if (!bRoutesOnly)
	{
		SlonkLand::FWaitForDetailTiles WaitTiles;
		FPlanetTerrainParams WetT = Wet; WetT.bSmallValleys = true;
		const FLandDetailTiles Tl(WetT);
		TArray<double> Took;
		for (int64 Kc = 0; Kc < NC && Took.Num() < 7; ++Kc)
		{
			const int32 C = Scatter(Kc * 37 + 11);
			const FVector D = M->CellDir(C / (N * N), C % N, (C % (N * N)) / N);
			const FPlanetTerrainSample A = SlonkTerrain::SampleStructure(Wet, D, 0.0);
			if (A.bWater || A.HeightCm < 3.0e4) { continue; }
			int32 F = 0, Tx = 0, Ty = 0;
			Tl.TileOf(D, F, Tx, Ty);
			const double T0 = FPlatformTime::Seconds();
			Tl.MakeTileForCheck(F, Tx, Ty);
			Took.Add(FPlatformTime::Seconds() - T0);
		}
		Took.Sort();
		const double Middle = Took.Num() > 0 ? Took[Took.Num() / 2] : 1.0e9;
		AddInfo(FString::Printf(TEXT("one of the land's fine tiles made in %.2f s (the middle one of %d; the slowest %.2f)"), Middle, Took.Num(), Took.Num() > 0 ? Took.Last() : 0.0));
		TestTrue(TEXT("the land's fine tiles made in under a second and a half each"), Took.Num() == 7 && Middle < 1.5);
	}
	// (The checks below only read the land, so they run side by side, a thread each, all done by the end. Those that turn the
	// ranges' gullies off do it on their own thread alone (SlonkTerrain::FMountainTuneHere), the others drawn with them meanwhile.)
	SlonkTests::FAsides Aside;

	// ---- where the rivers run (the lab's alone): how often one must cut through land well over it on its way, which a river
	// whose course the land gives it never does, and the land under lakes ----
	if (!Test)
	{
		TArray<TPair<double, FVector>> Through;
		Through.Init(TPair<double, FVector>(-1.0, FVector::ZeroVector), NC);
		ParallelFor(NC, [&](int32 C)
		{
			if (!M->IsRiver(C) || M->Lake[C] >= 100.f) { return; }
			const int32 R = M->DownOf(C);
			Through[C] = TPair<double, FVector>(0.0, DirOf(C));
			for (int32 k = 0; k <= 16; ++k)
			{
				const FVector D = M->RiverPoint(C, k / 16.0);
				const double Over = SlonkTerrain::SampleStructureHeightCm(Dry, D, 0.0) - M->RiverLevelAt(C, R, k / 16.0);
				if (Over > Through[C].Key) { Through[C] = TPair<double, FVector>(Over, D); }
			}
		});
		for (int32 C = 0; C < NC; ++C)
		{
			if (M->Surface[C] > 0.f || M->DownOf(C) >= 0) { Place(TEXT("land under a lake"), C, DirOf(C), M->Lake[C] >= 100.f ? 1 : 0, M->Lake[C]); }
			if (Through[C].Key < 0.0) { continue; }
			Place(TEXT("a river's way through land 50 m over it"), C, Through[C].Value, Through[C].Key >= 5.0e3 ? 1 : 0, Through[C].Key);
			Place(TEXT("a river's way through land 200 m over it"), C, Through[C].Value, Through[C].Key >= 2.0e4 ? 1 : 0, Through[C].Key);
		}
		// (What land the deep ones go through: in a range, in the field's canyon country, and whether the land already stood so
		// far over the river at the cells' own points, or only between them, where the model does not see.)
		for (int32 C = 0; C < NC; ++C)
		{
			if (Through[C].Key < 0.0) { continue; }
			const bool bCut = Through[C].Key >= 2.0e4;
			const FPlanetTerrainSample S = bCut ? SlonkTerrain::SampleStructure(Dry, Through[C].Value, 0.0) : FPlanetTerrainSample();
			const int32 R = M->DownOf(C);
			const double EndOver = bCut ? FMath::Max(SlonkTerrain::SampleStructureHeightCm(Dry, M->RiverPoint(C, 0.0), 0.0) - M->Surface[C], SlonkTerrain::SampleStructureHeightCm(Dry, M->RiverPoint(C, 1.0), 0.0) - M->Surface[R]) : 0.0;
			Place(TEXT("... cut 200 m: in a range"), C, Through[C].Value, bCut && S.Mountain > 0.05f ? 1 : 0, Through[C].Key);
			Place(TEXT("... cut 200 m: at the cells' own points too"), C, Through[C].Value, bCut && EndOver >= 2.0e4 ? 1 : 0, Through[C].Key);
			Place(TEXT("... cut 200 m: beside a lake"), C, Through[C].Value, bCut && (M->Lake[R] >= 100.f || (M->UpOf(C) >= 0 && M->Lake[M->UpOf(C)] >= 100.f)) ? 1 : 0, Through[C].Key);
			Place(TEXT("... cut 200 m: a stream under 50 m3/s"), C, Through[C].Value, bCut && M->DischargeM3s(C) < 50.0 ? 1 : 0, Through[C].Key);
			Place(TEXT("... a stream under 50 m3/s"), C, Through[C].Value, M->DischargeM3s(C) < 50.0 ? 1 : 0, 0.0);
			Place(TEXT("a river's way through land 500 m over it"), C, Through[C].Value, Through[C].Key >= 5.0e4 ? 1 : 0, Through[C].Key);
			Place(TEXT("a river's way through land 1000 m over it"), C, Through[C].Value, Through[C].Key >= 1.0e5 ? 1 : 0, Through[C].Key);
		}
		if (bRoutesOnly) { return true; }
		// (And those cells marked, so each fault tells how often it comes where a river cuts deep.)
		DeepCut.SetNumZeroed(NC);
		for (int32 C = 0; C < NC; ++C) { DeepCut[C] = Through[C].Key >= 2.0e4 ? 1 : 0; }
	}
	// ---- the carve: how far the rivers came down, how far down the rivers they stay down, and which still stand over the
	// land (held by a lake); and never rising: each cell no higher than the one before, each reach falling all the way from
	// its cell's level to the next's, a lake's outlet spilling at its level ----
	Aside([&]()
	{
		TMap<int32, TPair<bool, double>> Looked;
		// (Those with a station past six eighths of their reach in or beside a lake's water: the carve holds them at the lake's
		// level right to their last piece.)
		TSet<int32> HeldToEnd;
		auto Look = [&](int32 X) -> TPair<bool, double>
		{
			if (const TPair<bool, double>* B = Looked.Find(X)) { return *B; }
			double Least = 1.0e30;
			// (As the carve looks: about every 500 m along its course, across its floodplain on every other station, the
			// floodplain as wide as its flow or the next cell's, on its main stem, makes it; the land's own ground, under any
			// of the field's canyon water.)
			bool bIn = false, bLate = false;
			const int32 Rx = M->DownOf(X);
			const bool bStemX = M->DownOf(Rx) >= 0 && M->UpOf(Rx) == X && M->IsRiver(Rx);
			const double Plain = 8.0 * WidthOf(FMath::Max(M->DischargeM3s(X), bStemX ? M->DischargeM3s(Rx) : 0.0)) + 2.0e4;
			const int32 Ns = 8 * FMath::Clamp(FMath::CeilToInt32(ReachOf(X) / 4.0e5), 1, 64);
			for (int32 k = 0; k <= Ns; ++k)
			{
				const double Tk = (double)k / Ns;
				const FVector D = M->RiverPoint(X, Tk);
				double Lv = 0.0;
				const double Hd = FMath::Max(SlonkTerrain::SampleStructure(Dry, D, 0.0).HeightCm, 0.0);
				if (M->LakeMaskAt(D, &Lv) > FLandModel::LakeEdge && Hd < Lv) { bIn = true; bLate |= 8 * k > 6 * Ns; Least = FMath::Min(Least, Lv); } else { Least = FMath::Min(Least, Hd); }
				if (k % 2 == 0)
				{
					const FVector Wy = FVector::CrossProduct(D, M->RiverPoint(X, Tk < 0.5 ? Tk + 0.01 : Tk - 0.01) - D).GetSafeNormal(1.0e-30);
					for (const double Fr : { -1.0, -0.5, 0.5, 1.0 })
					{
						const FVector Ds = (D + Wy * (Fr * Plain / P.RadiusCm)).GetSafeNormal();
						double Sv = 0.0;
						const double Hs = FMath::Max(SlonkTerrain::SampleStructure(Dry, Ds, 0.0).HeightCm, 0.0);
						if (M->LakeMaskAt(Ds, &Sv) > FLandModel::LakeEdge && Hs < Sv) { bIn = true; bLate |= 8 * k > 6 * Ns; } else { Least = FMath::Min(Least, Hs); }
					}
				}
			}
			if (bLate) { HeldToEnd.Add(X); }
			return Looked.Add(X, TPair<bool, double>(bIn, Least));
		};
		auto PassesLake = [&](int32 X) { return Look(X).Key; };
		auto IsSpill = [&](int32 X) { for (int32 K = 0; K < 8; ++K) { const int32 Nb = M->Neighbour(X, K); if (M->DownOf(Nb) == X && M->Lake[Nb] >= 100.f) { return true; } } return false; };
		TArray<double> Lowered, LoweredGreat, Gorges, Steepest;
		int32 HeldHigh = 0;
		int32 Rivers0 = 0, Held = 0, HeldInto = 0, HeldOut = 0, HeldOther = 0, Rising = 0, Ends = 0, SpillsLow = 0, LastSteep = 0, TooSteep = 0, SpillSteep = 0;
		for (int32 C = 0; C < NC; ++C)
		{
			if (!M->IsRiver(C)) { continue; }
			++Rivers0;
			const int32 R = M->DownOf(C);
			const double Dn = (Surface0[C] - M->Surface[C]) / 100.0;
			Lowered.Add(Dn);
			if (M->DischargeM3s(C) >= 500.0) { LoweredGreat.Add(Dn); }
			if (M->RiverHeld(C))
			{
				++Held; (M->Lake[R] >= 100.f ? HeldInto : (M->Lake[C] >= 100.f ? HeldOut : HeldOther)) += 1;
				uint64 Rec = 0;
				HeldHigh += M->RiverRecord(C, Rec) && FLandModel::RecordFillSlope(Rec) > 0.2 ? 1 : 0;
			}
			// (A gorge: from a cell brought down 50 m or more, below one that was not, the cells on down brought down 10 m or more.)
			const int32 Up = M->UpOf(C);
			if (Dn >= 50.0 && !(Up >= 0 && Surface0[Up] - M->Surface[Up] >= 5.0e3))
			{
				int32 Run = 0;
				for (int32 X = R; X >= 0 && M->IsRiver(X) && Surface0[X] - M->Surface[X] >= 1.0e3 && Run < 1000; X = M->DownOf(X)) { ++Run; }
				Gorges.Add(Run);
			}
			const int32 Rising0 = Rising;
			double Rise = FMath::Max((double)M->Surface[R] - (double)M->Surface[C], 0.0);
			Rising += M->Surface[R] > M->Surface[C] ? 1 : 0;
			double Prev = M->RiverLevelAt(C, R, 0.0);
			Ends += FMath::Abs(Prev - M->Surface[C]) > 0.01 || FMath::Abs(M->RiverLevelAt(C, R, 1.0) - M->Surface[R]) > 0.01 ? 1 : 0;
			for (int32 k = 1; k <= 64; ++k) { const double Lv = M->RiverLevelAt(C, R, k / 64.0); Rising += Lv > Prev + 0.01 ? 1 : 0; Rise = FMath::Max(Rise, Lv - Prev); Prev = Lv; }
			Place(TEXT("a river rising"), C, M->RiverPoint(C, 0.5), Rising - Rising0, Rise);
			// (The cell a lake spills to: at its level, or no higher than its own, or, past the lake's lip, the least land its
			// outflow crosses past its water, as the carve reads it; never lower, but for the disk's quarter-metre steps and the
			// carve's own reading of the land, a metre.)
			if (M->Lake[C] >= 100.f && M->Lake[R] < 100.f) { SpillsLow += M->Surface[R] < FMath::Min(FMath::Min((double)M->Surface[C], (double)Surface0[R]), Look(C).Value) - 100.0 ? 1 : 0; }
			// (Its steepest piece, and its last no steeper than the reach as a whole.)
			const double Eighth = ReachOf(C) / 8.0;
			// (A fall's own piece: the fall itself is counted with the falls, and its ramp on down from the fall's foot to the
			// piece's end here, where it runs on a 64th of the reach and more.)
			double Most = 0.0;
			const uint32 FallOf = M->RiverFall(C);
			for (int32 k = 0; k < 8; ++k) { if (!(FallOf != 0 && ((FallOf >> 8) & 7) == k)) { Most = FMath::Max(Most, (M->RiverLevelAt(C, R, k / 8.0) - M->RiverLevelAt(C, R, (k + 1) / 8.0)) / Eighth); } }
			if (FallOf != 0)
			{
				const int32 Fk = (FallOf >> 8) & 7;
				const double Foot = (Fk + (FallOf & 0xFF) / 256.0) / 8.0 + 2.0 * M->RiverFallHalfT(C), End = (Fk + 1) / 8.0;
				if (End - Foot > 1.0 / 64.0) { Most = FMath::Max(Most, (M->RiverLevelAt(C, R, Foot) - M->RiverLevelAt(C, R, End)) / ((End - Foot) * 8.0 * Eighth)); }
			}
			Steepest.Add(Most);
			// (A cell a lake spills to is held at the lake's level, and where the lake stands over the land its first piece
			// falls as far as it must: counted apart, as the lakes' own fault.)
			bool bSpill = false;
			for (int32 K = 0; K < 8; ++K) { const int32 Nb = M->Neighbour(C, K); bSpill |= M->DownOf(Nb) == C && M->Lake[Nb] >= 100.f; }
			if (Most > 0.5 && !bSpill) { bSpill = PassesLake(C); }
			(bSpill ? SpillSteep : TooSteep) += Most > 0.5 ? 1 : 0;
			Place(bSpill ? TEXT("a lake's way out steeper than 1 in 2") : TEXT("a reach steeper than 1 in 2"), C, M->RiverPoint(C, 0.5), Most > 0.5 ? 1 : 0, Most * 100.0);
			// (A reach held at a lake's level right to its last piece falls in it as a spill's does from its first.)
			if (M->Lake[C] < 100.f && M->RiverLevelAt(C, R, 7.0 / 8.0) - M->Surface[R] > (M->Surface[C] - M->Surface[R]) / 8.0 + 50.0) { Look(C); (HeldToEnd.Contains(C) ? SpillSteep : LastSteep) += 1; }
		}
		int32 Over01 = 0;
		for (const double S : Steepest) { Over01 += S > 0.1 ? 1 : 0; }
		AddInfo(FString::Printf(TEXT("the rivers brought down onto the land in %.1f s, the same both times: %s; %d river cells, come down %.0f / %.0f / %.0f m at the median / 90th / 99th centile and %.0f m at most (great rivers %.0f / %.0f / %.0f / %.0f m); gorges from %d heads run on %.0f / %.0f cells and %.0f at most; %d reaches held over the land (%d into a lake, %d out of one, %d others)"),
			CarveS, bSameCarve ? TEXT("yes") : TEXT("NO"), Rivers0, Pct(Lowered, 0.5), Pct(Lowered, 0.9), Pct(Lowered, 0.99), Pct(Lowered, 1.0),
			Pct(LoweredGreat, 0.5), Pct(LoweredGreat, 0.9), Pct(LoweredGreat, 0.99), Pct(LoweredGreat, 1.0), Gorges.Num(), Pct(Gorges, 0.5), Pct(Gorges, 0.9), Pct(Gorges, 1.0),
			Held, HeldInto, HeldOut, HeldOther));
		AddInfo(FString::Printf(TEXT("rising: %d places, %d reaches off their cells' levels at their ends, %d lakes' spills lowered; the steepest piece of each reach %.3f / %.3f / %.3f and %.3f at most (%d over 0.1; over 0.5, %d and %d falling from a lake's spill), %d last pieces steeper than their reach"),
			Rising, Ends, SpillsLow, Pct(Steepest, 0.5), Pct(Steepest, 0.9), Pct(Steepest, 0.99), Pct(Steepest, 1.0), Over01, TooSteep, SpillSteep, LastSteep));
		TestTrue(TEXT("the rivers brought down onto the land the same way each time"), bSameCarve && CarveS > 0.0);
		// The rivers' falls, 10 m and more high: how many, over lakes' lips and over scarps, how high; and each against the
		// land without its water along its course to either side of it, out a 32nd of its reach (the highest before it, the
		// lowest past it): a fall the land has, not one the carve made. (The carve holds each fall to this measure along its
		// course before the disk's rounding, and its refit then brings a fall's foot down under a greater river's valley it
		// stands at; this reads it again as the model keeps it, so it guards that rounding and the carve's own readings.)
		{
			int32 Lips = 0, Scarps = 0, Unearned = 0;
			TArray<double> Heights;
			double WorstUnearned = 0.0;
			for (int32 C = 0; C < NC; ++C)
			{
				const uint32 Fl = M->RiverFall(C);
				if (Fl == 0) { continue; }
				const int32 R = M->DownOf(C), Fk = (Fl >> 8) & 7;
				const double Tf = (Fk + (Fl & 0xFF) / 256.0) / 8.0, Hw = 2.0 * M->RiverFallHalfT(C);
				const double Drop = M->RiverLevelAt(C, R, FMath::Max(Tf - Hw, 0.0)) - M->RiverLevelAt(C, R, FMath::Min(Tf + Hw, 1.0));
				if (Drop < 1.0e3) { continue; }
				Heights.Add(Drop / 100.0);
				((Fl & (1u << 11)) ? Lips : Scarps) += 1;
				// (Past it, its floodplain's edges too: the looser reading, as the carve holds each fall to its course's alone. And
				// a scarp's fall out of no lake, which the carve's refit fits, where it hangs over the valley of a greater river it
				// joins (that valley as WaterAt draws it coming under its water's top within the rest of its piece and the next,
				// whose knot the refit brings its foot down with, or a 32nd past it if further), that valley, its floor and its sides,
				// read on down its course to the join: a hanging valley's fall is no higher than the valley it hangs over is deep,
				// which is the greater river's carve, not its own, and its foot may lie in the plunge gorge it leaves cut below it
				// as it wears back, its piece's straight ramp from there coming down under that valley's side to its floor. A fall
				// away from such a valley, and a lake's over its lip, is read against its own land alone.)
				double Before = -1.0e30, After = 1.0e30;
				const double Plain = 8.0 * WidthOf(M->DischargeM3s(C)) + 2.0e4;
				const bool bInto = (Fl & (1u << 11)) == 0 && M->Lake[C] < 100.f && R >= 0 && M->IsRiver(R) && M->Lake[R] < 100.f && M->UpOf(R) != C
					&& M->UpOf(R) >= 0 && M->DownOf(R) >= 0;
				FMainRun Mr;
				FFloorRun MrFloor;
				double AtFall = TNumericLimits<double>::Max(), ToJoin = TNumericLimits<double>::Max();
				if (bInto)
				{
					Mr = MainRunAt(R); MrFloor = MakeFloorRun(Mr.P, Mr.Cell, Mr.Q);
					const double Near = FMath::Min(FMath::Max((Fk + 2) / 8.0, Tf + 1.0 / 32.0), 1.0);
					for (int32 k = 0; Tf + k / 256.0 < 1.0; k += Tf + k / 256.0 < Near ? 1 : 4)
					{
						const double T = Tf + k / 256.0;
						ToJoin = FMath::Min(ToJoin, ValleyGroundAt(Mr, MrFloor, M->RiverPoint(C, T)));
						if (T <= Near) { AtFall = ToJoin; }
					}
					ToJoin = FMath::Min(ToJoin, ValleyGroundAt(Mr, MrFloor, M->RiverPoint(C, 1.0)));
					if (Near >= 1.0) { AtFall = ToJoin; }
				}
				for (int32 k = 0; k <= 16; ++k)
				{
					const double T = FMath::Clamp(Tf - 1.0 / 32.0 + k / 256.0, 0.0, 1.0);
					const FVector Mid = M->RiverPoint(C, T);
					const double H = FMath::Max(SlonkTerrain::SampleStructure(Dry, Mid, 0.0).HeightCm, 0.0);
					if (T < Tf) { Before = FMath::Max(Before, H); continue; }
					After = FMath::Min(After, H);
					const FVector Wy = Across(Mid, M->RiverPoint(C, FMath::Min(T + 0.01, 1.0)));
					for (const double Fr : { -1.0, 1.0 }) { After = FMath::Min(After, FMath::Max(SlonkTerrain::SampleStructure(Dry, (Mid + Wy * (Fr * Plain / P.RadiusCm)).GetSafeNormal(), 0.0).HeightCm, 0.0)); }
				}
				if (AtFall < M->RiverLevelAt(C, R, FMath::Max(Tf - Hw, 0.0))) { After = FMath::Min(After, ToJoin); }
				const double Over = Drop - (Before - After);
				Unearned += Over > 1.0e3 ? 1 : 0;
				Place(TEXT("a fall further than its land falls"), C, M->RiverPoint(C, Tf), Over > 1.0e3 ? 1 : 0, FMath::Max(Over, 0.0));
				WorstUnearned = FMath::Max(WorstUnearned, Over);
			}
			AddInfo(FString::Printf(TEXT("%d falls 10 m and more high, %d over lakes' lips and %d over scarps, %.0f / %.0f / %.0f m at the median / 90th centile / most; %d falling 10 m and more further than the land does across them, along the course or at its floodplain's edges past it (the most %.0f m)"),
				Lips + Scarps, Lips, Scarps, Pct(Heights, 0.5), Pct(Heights, 0.9), Pct(Heights, 1.0), Unearned, WorstUnearned / 100.0));
			// (Over a lake's lip as well, where any falls 10 m: none does on the game's grid, which lets its lakes down to their
			// lips, as on 512 cells a few do.)
			TestTrue(TEXT("rivers falling over scarps and lakes' lips, as far as the land falls there"), Lips + Scarps > 50 && Unearned <= FMath::Max(5, (Lips + Scarps) / 50));
		}
		// (Why a reach is held over the land, found apart from the carve: a lake at either end of it, or a lake's water its
		// course or floodplain passes into, or a cell a lake spills to; or, down the river from it while the water stays
		// over the least land of its own reach, one of those. A held reach none of these explains is a fault.)
		int32 Unexplained = 0, HeldN0 = 0;
		for (int32 C = 0; C < NC; ++C)
		{
			if (!M->IsRiver(C) || !M->RiverHeld(C)) { continue; }
			++HeldN0;
			const int32 R = M->DownOf(C);
			bool bWhy = M->Lake[C] >= 100.f || M->Lake[R] >= 100.f || IsSpill(C) || PassesLake(C);
			if (!bWhy)
			{
				const double Least = Look(C).Value;
				for (int32 X = R, Steps = 0; !bWhy && X >= 0 && Steps < 512 && M->Surface[X] > Least - 100.0; X = M->DownOf(X), ++Steps)
				{
					bWhy = M->Lake[X] >= 100.f || IsSpill(X) || (M->IsRiver(X) && PassesLake(X));
				}
			}
			Unexplained += bWhy ? 0 : 1;
		}
		AddInfo(FString::Printf(TEXT("of %d reaches held over the land, %d with no lake to hold them, %d held a kilometre and more over it (their fill's side steeper than 1 in 5)"), HeldN0, Unexplained, HeldHigh));
		// (How far the rivers run under the land without their water at their course, halfway down each reach, where they cut
		// through what their course crosses (reported): by a lake as the model's cells see it, and elsewhere.)
		{
			TArray<double> UnderLake, UnderRest;
			for (int32 C = 0; C < NC; ++C)
			{
				if (!M->IsRiver(C)) { continue; }
				const int32 Rd = M->DownOf(C);
				const double Under = (FMath::Max(TopAt0(Dry, M->RiverPoint(C, 0.5)), 0.0) - M->RiverLevelAt(C, Rd, 0.5)) / 100.0;
				bool bByLake = Unlowered->Lake[C] >= 100.f;
				for (int32 K = 0; K < 8 && !bByLake; ++K) { bByLake = Unlowered->Lake[M->Neighbour(C, K)] >= 100.f; }
				(bByLake ? UnderLake : UnderRest).Add(Under);
			}
			AddInfo(FString::Printf(TEXT("the rivers under the land at their course halfway down their reach: in or beside a lake as the model's cells see it, %.0f / %.0f / %.0f m at the median / 99th centile / most (%d cells); elsewhere %.0f / %.0f / %.0f m"),
				Pct(UnderLake, 0.5), Pct(UnderLake, 0.99), Pct(UnderLake, 1.0), UnderLake.Num(), Pct(UnderRest, 0.5), Pct(UnderRest, 0.99), Pct(UnderRest, 1.0)));
		}
		TestTrue(TEXT("a river held over the land only by a lake, and few far over it"), Unexplained == 0 && Held <= Rivers0 / 7 && HeldHigh <= FMath::Max(40, Held / 50));
		TestTrue(TEXT("no river rising anywhere, each reach meeting its cells' levels, each lake spilling at its level or past its lip"), Rising == 0 && Ends == 0 && SpillsLow == 0);
		TestTrue(TEXT("no water steeper than 1 in 2, and no reach's last piece steeper than the reach"), TooSteep == 0 && LastSteep == 0);
	});

	// ---- the lakes: at each lake cell's middle, water at the lake's level where it is deep (a shallow one over hills finer
	// than its cells is a lake among islands); and anywhere over a deep lake's cell, its water at its lake's one level ----
	Aside([&]()
	{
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
	});

	// ---- the great rivers (500 m3/s and more, between two land cells), across each one's course halfway down its reach:
	// wet, as wide as its flow, its water between its cells' levels; its floodplain (to seven tenths of its width, past three
	// river widths) at its level and its bank, not over it; and its channel running on through its cell's middle (its
	// middle across, 10 m before the cell's middle on the reach coming in and 10 m after on the reach going out, within
	// 0.2 of a width: its middle is found to a twentieth of one, and the channel winds at up to about 35 degrees to its course), winding as it goes ----
	Aside([&]()
	{
		// (What is told of them. Perched: how many stand with their level over the land without its water there by 50 m and more,
		// apart from those a lake holds over the land; and how much of the floodplains is filled up 25 m and more.)
		struct FTold
		{
			int32 Rivers = 0, Crossed = 0, Uphill = 0, OffLevel = 0, CoarseCut = 0, Measured = 0, PlainSamples = 0, PlainOff = 0, Nodes = 0, Jogs = 0, Drawn = 0, Misdrawn = 0, MisByStep[2] = { 0, 0 }, MisStem = 0, MisSide = 0, MisNone = 0;
			int32 GorgeMids = 0, GorgeSlots = 0, Perched50 = 0, Perched100 = 0, Free = 0, HeldPerched50 = 0, HeldN = 0, PlainFill = 0, PlainFree = 0;
			double WidthRatio = 0.0, WanderSum = 0.0, WorstGorgeSlot = 0.0, WorstJog = 0.0, WorstPerch = 0.0, WorstHeld = 0.0;
			/** Each cell's middle a river runs through: the jog of its channel there and how far it lies off its course, in widths. */
			TArray<TPair<double, double>> Through;
			void Add(const FTold& O)
			{
				for (const auto Field : { &FTold::Rivers, &FTold::Crossed, &FTold::Uphill, &FTold::OffLevel, &FTold::CoarseCut, &FTold::Measured, &FTold::PlainSamples, &FTold::PlainOff,
					&FTold::Drawn, &FTold::Misdrawn, &FTold::MisStem, &FTold::MisSide, &FTold::MisNone, &FTold::GorgeMids, &FTold::GorgeSlots, &FTold::Perched50, &FTold::Perched100,
					&FTold::Free, &FTold::HeldPerched50, &FTold::HeldN, &FTold::PlainFill, &FTold::PlainFree }) { this->*Field += O.*Field; }
				for (int32 i = 0; i < 2; ++i) { MisByStep[i] += O.MisByStep[i]; }
				WidthRatio += O.WidthRatio;
				for (const auto Field : { &FTold::WorstGorgeSlot, &FTold::WorstPerch, &FTold::WorstHeld }) { this->*Field = FMath::Max(this->*Field, O.*Field); }
				// (The first four hundred of these, as they come.)
				for (const TPair<double, double>& At : O.Through)
				{
					if (Nodes >= 400) { break; }
					++Nodes;
					WorstJog = FMath::Max(WorstJog, At.Key);
					Jogs += At.Key > 0.2 ? 1 : 0;
					WanderSum += At.Value;
				}
			}
		};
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
		// (Two hundred parts of the world, several at once, each part's own told apart and added up in their order.)
		constexpr int32 Parts = 200;
		TArray<FTold> Of;
		Of.SetNum(Parts);
		SlonkTests::SideBySide(Parts, [&](int32 Part)
		{
			FTold& Told = Of[Part];
			for (int32 C = (int32)((int64)NC * Part / Parts); C < (int32)((int64)NC * (Part + 1) / Parts); ++C)
			{
				if (!M->IsRiver(C) || M->DischargeM3s(C) < 500.0) { continue; }
				const int32 R = M->DownOf(C);
				if (M->Lake[C] >= 100.f || M->Lake[R] >= 100.f || M->DownOf(R) < 0) { continue; }
				bool bByLake = false;
				for (int32 K = 0; K < 8; ++K) { bByLake |= M->Lake[M->Neighbour(C, K)] >= 100.f || M->Lake[M->Neighbour(R, K)] >= 100.f; }
				++Told.Rivers;
				Told.Uphill += M->Surface[R] <= M->Surface[C] ? 0 : 1;
				const bool bStem = M->DownOf(R) >= 0 && M->UpOf(R) == C && M->IsRiver(R);
				const double Q = FMath::Lerp(M->DischargeM3s(C), bStem ? M->DischargeM3s(R) : M->DischargeM3s(C), 0.5);
				const double Wd = WidthOf(Q), Plain = FloorOf(Q, bStem ? 0.5 * (FallAt(C) + FallAt(R)) : FallAt(C), C, 0.5), Bank = 0.3 * DepthOf(Q) + 30.0;
				const double LevelMid = M->RiverLevelAt(C, R, 0.5);
				const FVector Mid = M->RiverPoint(C, 0.5);
				const FVector Way = Across(Mid, M->RiverPoint(C, 0.55));
				const bool bHeld = M->RiverHeld(C);
				if (M->LakeMaskAt(Mid) <= FLandModel::LakeEdge)
				{
					const double Perch = LevelMid - Top(SlonkTerrain::SampleStructure(Dry, Mid, 0.0));
					if (bHeld) { ++Told.HeldN; Told.HeldPerched50 += Perch >= 5.0e3 ? 1 : 0; Told.WorstHeld = FMath::Max(Told.WorstHeld, Perch); }
					else { ++Told.Free; Told.Perched50 += Perch >= 5.0e3 ? 1 : 0; Told.Perched100 += Perch >= 1.0e4 ? 1 : 0; Told.WorstPerch = FMath::Max(Told.WorstPerch, Perch); }
				}
				int32 WetRun = 0, CoarseWet = 0, CoarseDry = 0;
				for (int32 k = 0; k <= 80; ++k)
				{
					const FVector D = (Mid + Way * ((-3.0 + 6.0 * k / 80.0) * Wd / P.RadiusCm)).GetSafeNormal();
					const FPlanetTerrainSample S = SlonkTerrain::SampleStructure(Wet, D, 0.0);
					if (S.bWater && S.WaterCm > 0.0)
					{
						++WetRun;
						// (The field's own canyon rivers are water of their own, and a lake's water across it the lake's.)
						double OnLake = 0.0;
						const bool bLakeWater = M->LakeMaskAt(D, &OnLake) > FLandModel::LakeEdge && FMath::Abs(S.WaterCm - OnLake) < 1.0 && OnLake <= M->Surface[C] + 30.0;
						Told.OffLevel += !bByLake && !bLakeWater && S.Canyon < 0.05f && (S.WaterCm < M->Surface[R] - 30.0 || S.WaterCm > M->Surface[C] + 30.0) ? 1 : 0;
					}
					const FPlanetTerrainSample Cw = SlonkTerrain::SampleStructure(Wet, D, 4.0 * Wd), Cd = SlonkTerrain::SampleStructure(Dry, D, 4.0 * Wd);
					CoarseWet += Cw.bWater && Cw.River > 0.01f ? 1 : 0;
					CoarseDry += Cd.bWater && Cd.River > 0.01f ? 1 : 0;
				}
				if (WetRun > 0) { ++Told.Crossed; Told.WidthRatio += WetRun * (6.0 / 80.0); ++Told.Measured; }
				// (Not on the main stem's reach into an estuary's mouth (mouths' own reaches are passed over above): there the
				// channel is as wide as the funnel, many of the river's own widths, and shows coarser.)
				const int32 IEst = M->MouthIndex(R);
				const bool bFunnel = M->UpOf(R) == C && IEst >= 0 && ((M->MouthRecords[IEst] >> 30) & 3) == 2;
				Told.CoarseCut += !bFunnel && CoarseWet > CoarseDry ? 1 : 0;
				// Drawn however coarse the mesh (FPlanetTerrainSample::RiverS): two points a coarse mesh's step apart, one on either
				// side of it, read the one river, one on each side, and the line between them crosses it where its water is, as near
				// as straight pieces a step long can follow its course: a twentieth of the step and how far the course strays from
				// its chord over a step about there (its bends' sagitta: on 1024 cells, bends half as long as on 512, some hundreds
				// of metres over 8 km).
				const double MidWet = bByLake ? 1.0e30 : WetMiddle(Mid, Way, Wd);
				if (MidWet < 1.0e29)
				{
					// (The course about there, from the reach above along its main stem to the one below: points and how far along.)
					TArray<FVector, TInlineAllocator<100>> Course;
					const int32 UpC = M->UpOf(C);
					if (UpC >= 0 && M->IsRiver(UpC) && M->DownOf(UpC) == C) { for (int32 s = 0; s < 32; ++s) { Course.Add(M->RiverPoint(UpC, s / 32.0)); } }
					const int32 MidAt = Course.Num() + 16;
					for (int32 s = 0; s < 32; ++s) { Course.Add(M->RiverPoint(C, s / 32.0)); }
					if (M->DownOf(R) >= 0) { for (int32 s = 0; s <= 32; ++s) { Course.Add(M->RiverPoint(R, s / 32.0)); } }
					else { Course.Add(M->RiverPoint(C, 1.0)); }
					TArray<double, TInlineAllocator<100>> Along;
					Along.Add(0.0);
					for (int32 s = 1; s < Course.Num(); ++s) { Along.Add(Along[s - 1] + FMath::Acos(FMath::Clamp(FVector::DotProduct(Course[s - 1], Course[s]), -1.0, 1.0)) * P.RadiusCm); }
					auto CourseAt = [&](double Al)
					{
						const int32 s = FMath::Clamp(Algo::LowerBound(Along, Al), 1, Along.Num() - 1);
						const double U = FMath::Clamp((Al - Along[s - 1]) / FMath::Max(Along[s] - Along[s - 1], 1.0), 0.0, 1.0);
						return FMath::Lerp(Course[s - 1], Course[s], U).GetSafeNormal();
					};
					auto Sagitta = [&](double StepCm)
					{
						const FVector Pa = CourseAt(Along[MidAt] - 0.5 * StepCm), Pb = CourseAt(Along[MidAt] + 0.5 * StepCm);
						const FVector Chord = (Pb - Pa).GetSafeNormal();
						const FVector Off = (Course[MidAt] - Pa) - Chord * FVector::DotProduct(Course[MidAt] - Pa, Chord);
						return Off.Size() * P.RadiusCm;
					};
					for (const double StepCm : { 2.0e5, 8.0e5 })
					{
						const double Xa = MidWet - 0.37 * StepCm, Xb = MidWet + 0.63 * StepCm;
						const FPlanetTerrainSample A = SlonkTerrain::SampleStructure(Wet, (Mid + Way * (Xa / P.RadiusCm)).GetSafeNormal(), StepCm);
						const FPlanetTerrainSample B = SlonkTerrain::SampleStructure(Wet, (Mid + Way * (Xb / P.RadiusCm)).GetSafeNormal(), StepCm);
						const bool bOne = A.RiverStem != 0 && A.RiverStem == B.RiverStem && A.RiverS * B.RiverS < 0.f;
						const double X0 = bOne ? Xa + (Xb - Xa) * A.RiverS / (A.RiverS - B.RiverS) : 1.0e30;
						++Told.Drawn;
						const bool bMis = !bOne || FMath::Abs(X0 - MidWet) > 0.5 * Wd + 0.05 * StepCm + Sagitta(StepCm);
						Told.Misdrawn += bMis ? 1 : 0;
						Told.MisByStep[StepCm > 5.0e5 ? 1 : 0] += bMis ? 1 : 0;
						Told.MisStem += bMis && !(A.RiverStem != 0 && A.RiverStem == B.RiverStem) ? 1 : 0;
						Told.MisSide += bMis && A.RiverStem != 0 && A.RiverStem == B.RiverStem && A.RiverS * B.RiverS >= 0.f ? 1 : 0;
						Told.MisNone += bMis && (A.RiverStem == 0 || B.RiverStem == 0) ? 1 : 0;
					}
				}
				// Its floodplain (where it has one past its channel and banks: not in a V-shaped valley, where its floor is narrower
				// than three of its widths).
				if (!bByLake && 0.6 * Plain > 3.0 * Wd)
				{
					for (int32 k = 0; k <= 40; ++k)
					{
						const double S = (k < 20 ? -1.0 : 1.0) * (3.0 * Wd + (0.6 * Plain - 3.0 * Wd) * (k % 20) / 19.0);
						const FVector Dp = (Mid + Way * (S / P.RadiusCm)).GetSafeNormal();
						const FPlanetTerrainSample Sm = SlonkTerrain::SampleStructure(Wet, Dp, 0.0);
						if (Sm.bWater || Sm.Canyon > 0.05f || GorgeAt(C, 0.5, Q, Plain, nullptr) > 0.05) { continue; }
						++Told.PlainSamples;
						Told.PlainOff += FMath::Abs(Sm.HeightCm - (LevelMid + Bank)) > 200.0 + 0.2 * FMath::Abs(M->Surface[C] - M->Surface[R]) ? 1 : 0;
						if (!bHeld) { ++Told.PlainFree; Told.PlainFill += Sm.HeightCm - SlonkTerrain::SampleStructure(Dry, Dp, 0.0).HeightCm > 2.5e3 ? 1 : 0; }
					}
				}
				// In a gorge (the land beside standing well over it halfway down its reach), its channel inside its floor: the ground
				// a tenth of a width (2 m at the least) out past its water on either side no more than 5 m over its level and bank,
				// its walls rising from its banks, not a wall it cut into. (Not on a reach with a fall, whose walls below it stand as
				// steeply as its rock does, with a check of their own.)
				if (!bByLake && M->RiverFall(C) == 0 && GorgeAt(C, 0.5, Q, Plain, nullptr) >= 0.5)
				{
					bool Wets[241];
					for (int32 k = 0; k <= 240; ++k)
					{
						const FPlanetTerrainSample Sm = SlonkTerrain::SampleStructure(Wet, (Mid + Way * ((-6.0 + 12.0 * k / 240.0) * Wd / P.RadiusCm)).GetSafeNormal(), 0.0);
						Wets[k] = Sm.bWater && Sm.River > 0.01f;
					}
					int32 Best = -1;
					for (int32 d = 0; d <= 120 && Best < 0; ++d) { Best = Wets[120 - d] ? 120 - d : (Wets[120 + d] ? 120 + d : -1); }
					if (Best >= 0)
					{
						int32 Lo = Best, Hi = Best;
						while (Lo > 0 && Wets[Lo - 1]) { --Lo; }
						while (Hi < 240 && Wets[Hi + 1]) { ++Hi; }
						++Told.GorgeMids;
						double Worst = 0.0;
						const double Past = FMath::Max(0.1 * Wd, 200.0) + 0.05 * Wd;
						for (const double Sx : { (-6.0 + 12.0 * Lo / 240.0) * Wd - Past, (-6.0 + 12.0 * Hi / 240.0) * Wd + Past })
						{
							const FPlanetTerrainSample Sm = SlonkTerrain::SampleStructure(Wet, (Mid + Way * (Sx / P.RadiusCm)).GetSafeNormal(), 0.0);
							if (!Sm.bWater) { Worst = FMath::Max(Worst, Sm.HeightCm - (LevelMid + Bank)); }
						}
						Told.GorgeSlots += Worst > 500.0 ? 1 : 0;
						Told.WorstGorgeSlot = FMath::Max(Told.WorstGorgeSlot, Worst);
						Place(TEXT("a channel cut into a gorge's wall"), C, Mid, Worst > 500.0 ? 1 : 0, Worst);
					}
				}
				// Through its cell's middle, on its main stem.
				const int32 Up = M->UpOf(C);
				// (A cell with one river coming in: where streams join at a cell's middle their channels lie across the line.)
				int32 Joining = 0;
				for (int32 K = 0; K < 8; ++K) { const int32 Nb = M->Neighbour(C, K); Joining += M->DownOf(Nb) == C && M->IsRiver(Nb) ? 1 : 0; }
				if (Up >= 0 && M->IsRiver(Up) && Joining == 1 && !bByLake && Told.Through.Num() < 400 && C % 7 == 0)
				{
					const double ReachCm = FMath::Acos(FMath::Clamp(FVector::DotProduct(DirOf(C), DirOf(R)), -1.0, 1.0)) * P.RadiusCm;
					const double Dt = 10.0e2 / FMath::Max(ReachCm, 1.0);
					const FVector In = M->RiverPoint(Up, 1.0 - Dt), Out = M->RiverPoint(C, Dt);
					const FVector WayIn = Across(In, M->RiverPoint(Up, 1.0 - 0.5 * Dt)), WayOut = Across(Out, M->RiverPoint(C, 1.5 * Dt));
					const double WdNode = WidthOf(M->DischargeM3s(C));
					const double MidIn = WetMiddle(In, WayIn, WdNode), MidOut = WetMiddle(Out, WayOut, WdNode);
					if (MidIn < 1.0e29 && MidOut < 1.0e29)
					{
						Told.Through.Emplace(FMath::Abs(MidIn - MidOut * FVector::DotProduct(WayIn, WayOut)) / WdNode, FMath::Abs(MidIn) / WdNode);
					}
				}
			}
		});
		FTold All;
		for (const FTold& Told : Of) { All.Add(Told); }
		All.WidthRatio /= FMath::Max(All.Measured, 1);
		AddInfo(FString::Printf(TEXT("%d great rivers: %d wet across their course, %.2f of their flow's width wide on the mean; %d running uphill, %d samples off their level; %d of %d samples of their floodplains off their level and bank; through %d cells' middles %d jogs of 0.2 of a width or more over 20 m (the worst %.2f of a width; their channels %.2f of a width off their course there on the mean); %d cut coarser than they are; of %d pairs of points 2 and 8 km apart across them, %d not crossing them where their water is"),
			All.Rivers, All.Crossed, All.WidthRatio, All.Uphill, All.OffLevel, All.PlainOff, All.PlainSamples, All.Nodes, All.Jogs, All.WorstJog, All.WanderSum / FMath::Max(All.Nodes, 1), All.CoarseCut, All.Drawn, All.Misdrawn));
		AddInfo(FString::Printf(TEXT("of %d great rivers not held by a lake %d stand 50 m and more over the land without their water halfway down their reach, %d 100 m and more (the most %.0f m); %d of %d samples of their floodplains filled 25 m and more; of %d held, %d stand 50 m and more over it (the most %.0f m)"),
			All.Free, All.Perched50, All.Perched100, All.WorstPerch / 100.0, All.PlainFill, All.PlainFree, All.HeldN, All.HeldPerched50, All.WorstHeld / 100.0));
		AddInfo(FString::Printf(TEXT("great rivers in gorges halfway down their reach: %d, %d with ground a tenth of a width past their water 5 m and more over their level and bank (the most %.1f m)"), All.GorgeMids, All.GorgeSlots, All.WorstGorgeSlot / 100.0));
		// (Over eight worlds: 547 to 843 in gorges a world, none with its channel cut into a wall, the most 3.6 m.)
		// (Not with the gorges off: the lab's arms "gorges=0".)
		if (M->bGorges) { TestTrue(TEXT("great rivers in gorges, their channels inside their floors, not cut into their walls"), All.GorgeMids > 100 && All.GorgeSlots <= All.GorgeMids / 200); }
		TestTrue(TEXT("no great river standing over the land, but where a lake holds it"), All.Free > 1000 && All.Perched50 == 0 && All.WorstPerch <= 2.5e3 && All.HeldPerched50 <= FMath::Max(10, All.HeldN / 5));
		TestTrue(TEXT("no floodplain filled up under its river, but where a lake holds it"), All.PlainFree > 1000 && All.PlainFill <= All.PlainFree / 200);
		TestTrue(TEXT("each great river wet across its course"), All.Rivers > 50 && All.Crossed >= All.Rivers * 0.95);
		AddInfo(FString::Printf(TEXT("drawn from points a coarse mesh's step apart: of %d pairs each 2 and 8 km apart, %d and %d not crossing a river where its water is (%d reading two rivers, %d of them none on one side; %d one river on one side only)"), All.Drawn / 2, All.MisByStep[0], All.MisByStep[1], All.MisStem, All.MisNone, All.MisSide));
		// (8 km apart, a course bending over the 4 km to either side is not straight, nor are its tributaries far: such a mesh is
		// hundreds of kilometres off, where a river is under a pixel.)
		TestTrue(TEXT("each great river drawn where its water is from points a coarse mesh's step apart across it"), All.Drawn > 100 && All.MisByStep[0] <= All.Drawn / 200 && All.MisByStep[1] <= All.Drawn / 16);
		TestTrue(TEXT("about as wide as its flow makes it"), All.WidthRatio > 0.6 && All.WidthRatio < 1.6);
		TestTrue(TEXT("its water between its cells' levels, its level falling all the way"), All.Uphill == 0 && All.OffLevel == 0);
		TestTrue(TEXT("its floodplain at its level and its bank, not over it"), All.PlainSamples > 1000 && All.PlainOff <= All.PlainSamples / 50);
		TestTrue(TEXT("its channel running on unbroken through each cell's middle, winding as it goes"), All.Nodes > 50 && All.Jogs == 0 && All.WanderSum / FMath::Max(All.Nodes, 1) > 0.05);
		TestEqual(TEXT("no river cut where the sample is coarser than it"), All.CoarseCut, 0);
	});

	// A line's samples, and its steps: a change between neighbours more than the land's own and the valley's slope over the
	// gap allow, and 2.5 m more. Where the land is cut (both samples at or under the land without its water) a canyon's wall
	// may be steep and smooth: there it is a step only as a jump (its change past the land's own more than twice that of
	// the changes beside it that go the same way, and a metre) or steeper than 45 degrees past the land's own. A fill, or
	// the water, has no such leave. Each sample may be marked with a class, its steps counted apart; Smooth is the most a
	// cut's smooth wall was let pass by.
	struct FStepLine
	{
		TArray<double> W, D;
		TArray<int32> Cls;
		void Add(double Wv, double Dv, int32 Cl = 0) { W.Add(Wv); D.Add(Dv); Cls.Add(Cl); }
		void Reset() { W.Reset(); D.Reset(); Cls.Reset(); }
		int32 Count(double Gap, double& Worst, int32 Only = -1, double* Smooth = nullptr) const
		{
			int32 Found = 0;
			auto Past = [this](int32 j) { return FMath::Max(FMath::Abs(W[j] - W[j - 1]) - FMath::Abs(D[j] - D[j - 1]), 0.0); };
			for (int32 i = 1; i < W.Num(); ++i)
			{
				if (Only >= 0 && Cls[i] != Only) { continue; }
				const double Dw = FMath::Abs(W[i] - W[i - 1]), Dd = FMath::Abs(D[i] - D[i - 1]);
				const double Excess = Dw - FMath::Max(Dd, 0.36 * Gap);
				if (Excess <= 250.0) { continue; }
				const bool bCut = W[i] <= D[i] + 250.0 && W[i - 1] <= D[i - 1] + 250.0;
				bool bStep = true;
				if (bCut)
				{
					const double Way = W[i] - W[i - 1];
					double Side = 0.0;
					if (i >= 2 && (W[i - 1] - W[i - 2]) * Way > 0.0) { Side = FMath::Max(Side, Past(i - 1)); }
					if (i + 1 < W.Num() && (W[i + 1] - W[i]) * Way > 0.0) { Side = FMath::Max(Side, Past(i + 1)); }
					bStep = Dw - Dd > 2.0 * Side + 100.0 || Dw > Gap + Dd;
				}
				if (bStep) { ++Found; Worst = FMath::Max(Worst, Excess); }
				else if (Smooth) { *Smooth = FMath::Max(*Smooth, Excess); }
			}
			return Found;
		}
	};

	// ---- no step near a river that the land without its water does not have: lines across its course at its cell's
	// middle and halfway down its reach, out half a cell to each side (past where its valley fades out), at 10 m (a step as
	// FStepLine finds them) ----
	Aside([&]()
	{
		int32 Lines = 0, Steps = 0; double WorstStep = 0.0, SmoothLines = 0.0;
		for (int64 Kc = 0; Kc < NC && Lines < 240 * More; ++Kc)
		{
			const int32 C = Scatter(Kc);
			if (!M->IsRiver(C) || M->DischargeM3s(C) < 100.0) { continue; }
			const int32 R = M->DownOf(C);
			if (M->Lake[C] >= 100.f || M->Lake[R] >= 100.f || M->DownOf(R) < 0) { continue; }
			for (const double T : { 0.0, 0.5 })
			{
				++Lines;
				const FVector Mid = M->RiverPoint(C, T);
				const FVector Way = Across(Mid, M->RiverPoint(C, T + 0.02));
				const int32 Half = FMath::CeilToInt32(0.5 * CellCm / 1.0e3);
				FStepLine Ln;
				for (int32 k = -Half; k <= Half; ++k)
				{
					const FVector D = (Mid + Way * (k * 1.0e3 / P.RadiusCm)).GetSafeNormal();
					Ln.Add(Top(SlonkTerrain::SampleStructure(Wet, D, 0.0)), Top(SlonkTerrain::SampleStructure(Dry, D, 0.0)));
				}
				double Here = 0.0;
				const int32 Found = Ln.Count(1.0e3, Here, -1, &SmoothLines);
				Steps += Found; WorstStep = FMath::Max(WorstStep, Here);
				Place(TEXT("a step across a river's valley"), C, Mid, Found, Here);
			}
		}
		AddInfo(FString::Printf(TEXT("%d lines across rivers out half a cell, at 10 m: %d steps the land without its water has not (the worst %.1f m over its own and the valley's slope); a cut's smooth wall let pass by %.1f m at most"), Lines, Steps, WorstStep / 100.0, SmoothLines / 100.0));
		TestTrue(TEXT("no step near a river the land itself has not"), Lines > 100 && Steps == 0);
	});

	// ---- no ramp across a floodplain where a great river's reaches meet that the land without its water has not: a ring
	// about each cell's middle on its main stem, half its floodplain out (on both reaches' floodplains, which should meet
	// there at one level), at 25 m, each 100 m of it changing no more than the land's own and 2 m. Those into a mouth's cell
	// (where the mouth's banks fall with the land to the sea) and inland ones, apart from confluences, lakes, falls and
	// deltas; any water, river and canyon on the ring left out, and the banks beside water. (Made for the reach into a mouth
	// that kept its banks to the node while the mouth's fell with the land: 54 of 150 rings into mouths had a ramp then, 11
	// since. A bent reach's fill falling away past its end along a line through its own floodplain was too rare on this
	// world for these to see; the lab found it.) ----
	Aside([&]()
	{
		int32 Rings[2] = { 0, 0 }, RingRamps[2] = { 0, 0 }, Windows[2] = { 0, 0 }, Ramps[2] = { 0, 0 };
		double WorstRamp[2] = { 0.0, 0.0 };
		for (int64 Kc = 0; Kc < NC && (Rings[0] < 150 * More || Rings[1] < 150 * More); ++Kc)
		{
			const int32 C = Scatter(Kc);
			if (!M->IsRiver(C) || M->DischargeM3s(C) < 500.0 || M->Lake[C] >= 100.f) { continue; }
			const int32 R = M->DownOf(C);
			if (R < 0 || M->Lake[R] >= 100.f || M->UpOf(R) != C || !M->IsRiver(R)) { continue; }
			const int32 RR = M->DownOf(R);
			if (RR < 0) { continue; }
			const bool bIntoMouth = M->DownOf(RR) < 0 && M->Surface[RR] <= 0.f;
			const int32 Kind = bIntoMouth ? 1 : 0;
			if (Rings[Kind] >= 150 * More || (!bIntoMouth && M->DownOf(RR) < 0)) { continue; }
			bool bSkip = M->RiverFall(C) != 0 || M->RiverFall(R) != 0;
			for (int32 K = 0; K < 8 && !bSkip; ++K)
			{
				const int32 Nc = M->Neighbour(R, K), Nu = M->Neighbour(C, K);
				bSkip |= M->Lake[Nc] >= 100.f || M->Lake[Nu] >= 100.f || (Nc != C && M->DownOf(Nc) == R && M->IsRiver(Nc));
			}
			const int32 Im = M->MouthIndex(R);
			bSkip |= Im >= 0 && ((M->MouthRecords[Im] >> 30) & 3) == 1;
			if (bSkip) { continue; }
			++Rings[Kind];
			const FVector Node = M->RiverPoint(C, 1.0);
			const double Rr = 0.45 * FMath::Min(FloorOf(M->DischargeM3s(C), FallAt(C), C, 1.0), FloorOf(M->DischargeM3s(R), FallAt(R), R, 0.0));
			const FVector E1 = FVector::CrossProduct(FMath::Abs(Node.Z) < 0.99 ? FVector::ZAxisVector : FVector::XAxisVector, Node).GetSafeNormal(), E2 = FVector::CrossProduct(Node, E1);
			const int32 Ns = FMath::CeilToInt32(2.0 * UE_DOUBLE_PI * Rr / 2500.0);
			TArray<double> Wv, Dv;
			TArray<bool> Ok;
			for (int32 k = 0; k < Ns; ++k)
			{
				const double Th = 2.0 * UE_DOUBLE_PI * k / Ns;
				const FVector D = (Node + (E1 * FMath::Cos(Th) + E2 * FMath::Sin(Th)) * (Rr / P.RadiusCm)).GetSafeNormal();
				const FPlanetTerrainSample Sw = SlonkTerrain::SampleStructure(Wet, D, 0.0), Sd = SlonkTerrain::SampleStructure(Dry, D, 0.0);
				Wv.Add(Sw.HeightCm); Dv.Add(Sd.HeightCm);
				Ok.Add(!Sw.bWater && Sw.River < 0.01f && Sw.Canyon < 0.05f && !Sd.bWater && Sd.Canyon < 0.05f && GorgeAt(R, 0.0, M->DischargeM3s(R), 2.0 * Rr / 0.9, nullptr) <= 0.05);
			}
			// (Nor the banks beside any water: rising 1 in 20 from its edge to the river's bank's height.)
			{
				const int32 Dil = FMath::CeilToInt32(20.0 * (0.3 * DepthOf(M->DischargeM3s(R)) + 30.0) / 2500.0) + 1;
				TArray<bool> Near0 = Ok;
				for (int32 k = 0; k < Ns; ++k) { if (!Near0[k]) { for (int32 d = -Dil; d <= Dil; ++d) { Ok[(k + d + Ns) % Ns] = false; } } }
			}
			bool bRamp = false; double Here = 0.0;
			// (A ring with too little land on it to read, in an estuary's funnel or by the sea, counts for nothing.)
			int32 RingWindows = 0;
			for (int32 k = 0; k + 4 < Ns; ++k) { RingWindows += Ok[k] && Ok[k + 1] && Ok[k + 2] && Ok[k + 3] && Ok[k + 4] ? 1 : 0; }
			if (RingWindows < 8) { --Rings[Kind]; continue; }
			for (int32 k = 0; k + 4 < Ns; ++k)
			{
				if (!(Ok[k] && Ok[k + 1] && Ok[k + 2] && Ok[k + 3] && Ok[k + 4])) { continue; }
				++Windows[Kind];
				const double Excess = FMath::Abs(Wv[k + 4] - Wv[k]) - FMath::Abs(Dv[k + 4] - Dv[k]);
				if (Excess > 200.0) { ++Ramps[Kind]; bRamp = true; Here = FMath::Max(Here, Excess); }
			}
			RingRamps[Kind] += bRamp ? 1 : 0; WorstRamp[Kind] = FMath::Max(WorstRamp[Kind], Here);
			Place(bIntoMouth ? TEXT("a ramp where a great river's reaches meet by its mouth") : TEXT("a ramp where a great river's reaches meet"), C, Node, bRamp ? 1 : 0, Here);
		}
		// (And across the bent courses of the greatest (5,000 m3/s and more): lines across each one's course at five places
		// down its reach, out to seven tenths of its floodplain to either side (short of where its valley's sides round into
		// it), at 25 m, the same way.)
		int32 BentLines = 0, BentRamps = 0, BentWindows = 0, BentRampWindows = 0;
		double WorstBent = 0.0;
		for (int64 Kc = 0; Kc < NC && BentLines < 1000 * More; ++Kc)
		{
			const int32 C = Scatter(Kc);
			if (!M->IsRiver(C) || M->DischargeM3s(C) < 5000.0 || M->Lake[C] >= 100.f || M->RiverBend(C) == 0 || M->RiverFall(C) != 0) { continue; }
			const int32 R = M->DownOf(C);
			if (R < 0 || M->Lake[R] >= 100.f || M->DownOf(R) < 0) { continue; }
			bool bSkip = false;
			for (int32 K = 0; K < 8 && !bSkip; ++K) { bSkip |= M->Lake[M->Neighbour(C, K)] >= 100.f || M->Lake[M->Neighbour(R, K)] >= 100.f; }
			const int32 Im = M->MouthIndex(C);
			bSkip |= Im >= 0 && ((M->MouthRecords[Im] >> 30) & 3) == 1;
			if (bSkip) { continue; }
			const int32 Dil = FMath::CeilToInt32(20.0 * (0.3 * DepthOf(M->DischargeM3s(C)) + 30.0) / 2500.0) + 1;
			const bool bStemC = M->UpOf(R) == C && M->IsRiver(R);
			for (const double T : { 0.15, 0.3, 0.5, 0.7, 0.85 })
			{
				// (Its floor there as WaterAt has it: its fall toward the next reach's along its main stem, its floor narrowing
				// where that runs steeper.)
				const double Pl = FloorOf(M->DischargeM3s(C), FMath::Lerp(FallAt(C), bStemC ? FallAt(R) : FallAt(C), T), C, T);
				++BentLines;
				const FVector Mid = M->RiverPoint(C, T);
				const FVector Way = Across(Mid, M->RiverPoint(C, T + 0.01));
				const int32 Half = FMath::CeilToInt32(0.6 * Pl / 2500.0), Ns = 2 * Half + 1;
				TArray<double> Wv, Dv;
				TArray<bool> Ok;
				for (int32 k = -Half; k <= Half; ++k)
				{
					const FVector D = (Mid + Way * (k * 2500.0 / P.RadiusCm)).GetSafeNormal();
					const FPlanetTerrainSample Sw = SlonkTerrain::SampleStructure(Wet, D, 0.0), Sd = SlonkTerrain::SampleStructure(Dry, D, 0.0);
					Wv.Add(Sw.HeightCm); Dv.Add(Sd.HeightCm);
					Ok.Add(!Sw.bWater && Sw.River < 0.01f && Sw.Canyon < 0.05f && !Sd.bWater && Sd.Canyon < 0.05f && GorgeAt(C, T, M->DischargeM3s(C), Pl, nullptr) <= 0.05);
				}
				TArray<bool> Near0 = Ok;
				for (int32 k = 0; k < Ns; ++k) { if (!Near0[k]) { for (int32 d = FMath::Max(k - Dil, 0); d <= FMath::Min(k + Dil, Ns - 1); ++d) { Ok[d] = false; } } }
				bool bRamp = false; double Here = 0.0;
				for (int32 k = 0; k + 4 < Ns; ++k)
				{
					if (!(Ok[k] && Ok[k + 1] && Ok[k + 2] && Ok[k + 3] && Ok[k + 4])) { continue; }
					++BentWindows;
					const double Excess = FMath::Abs(Wv[k + 4] - Wv[k]) - FMath::Abs(Dv[k + 4] - Dv[k]);
					if (Excess > 200.0) { ++BentRampWindows; bRamp = true; Here = FMath::Max(Here, Excess); }
				}
				BentRamps += bRamp ? 1 : 0; WorstBent = FMath::Max(WorstBent, Here);
				Place(TEXT("a ramp across a great bent river's floodplain"), C, Mid, bRamp ? 1 : 0, Here);
			}
		}
		AddInfo(FString::Printf(TEXT("rings about great rivers' nodes, half their floodplain out, at 25 m: into a mouth's cell, %d of %d rings with a ramp the land without its water has not (%d of %d stretches of 100 m changing 2 m past the land's own; the worst %.1f m); inland, %d of %d (%d of %d; the worst %.1f m); lines across the greatest bent rivers' floodplains, %d of %d (%d of %d; the worst %.1f m)"),
			RingRamps[1], Rings[1], Ramps[1], Windows[1], WorstRamp[1] / 100.0, RingRamps[0], Rings[0], Ramps[0], Windows[0], WorstRamp[0] / 100.0, BentRamps, BentLines, BentRampWindows, BentWindows, WorstBent / 100.0));
		TestTrue(TEXT("no ramp across a floodplain where a great river's reaches meet, or beside a bent one, the land itself has not"),
			Rings[0] > 50 && Rings[1] > 50 && BentLines > 200 && RingRamps[0] <= Rings[0] / 30 && RingRamps[1] <= Rings[1] / 10 && BentRamps <= BentLines / 30);
	});

	// ---- the small valleys the field cuts between the model's rivers: at 3,000 places on land scattered over the world, the
	// land with them against without: there (5 m and more off at half the places away from water and mountains), with no
	// cliff (the slope over 10 m no more than 1 in 1 past the land's own), none on a river's floodplain, and none cutting
	// under the water beside it (the ranges' gullies left out, checked apart below) ----
	Aside([&]()
	{
		FPlanetTerrainParams WetV = Wet; WetV.bSmallValleys = true;
		FMountainTune NoGullies = SlonkTerrain::GMountainTune; NoGullies.bFilter = false;
		const SlonkTerrain::FMountainTuneHere GulliesOff(NoGullies);
		int32 Places = 0, Away = 0, Cut5 = 0, Steep = 0, OnPlain = 0, PlainCut = 0, ByWater = 0, UnderWater = 0;
		for (int64 Kc = 0; Kc < NC && Places < 3000; ++Kc)
		{
			const int32 C = Scatter(Kc * 11 + 29);
			const FVector D = M->CellDir(C / (N * N), C % N, (C % (N * N)) / N);
			if (FMath::Abs(D.Z) > 0.75) { continue; }
			const FPlanetTerrainSample A = SlonkTerrain::SampleStructure(Wet, D, 0.0), B = SlonkTerrain::SampleStructure(WetV, D, 0.0);
			if (A.bWater || A.HeightCm <= 0.0) { continue; }
			++Places;
			const FLandWater Lw = M->WaterAt(D, 0.0, SlonkTerrain::SampleStructure(Dry, D, 0.0).HeightCm);
			const double Diff = FMath::Abs(B.HeightCm - A.HeightCm);
			if (Lw.Banks < 0.01f && Lw.Lake < 0.01f && A.Rock < 0.3f && A.HeightCm > 2.0e4) { ++Away; Cut5 += Diff > 500.0 ? 1 : 0; }
			if (Lw.Banks > 0.99f) { ++OnPlain; PlainCut += Diff > 1.0 ? 1 : 0; Place(TEXT("a small valley cut on a floodplain"), C, D, Diff > 1.0 ? 1 : 0, Diff); }
			if (Lw.ShoreCm > 0.0 && A.HeightCm > Lw.ShoreCm)
			{
				const bool bUnder = B.HeightCm < Lw.ShoreCm - 1.0;
				++ByWater; UnderWater += bUnder ? 1 : 0;
				Place(TEXT("a small valley cut under the water beside it"), C, D, bUnder ? 1 : 0, Lw.ShoreCm - B.HeightCm);
			}
			// (Its slope over 10 m east and north, past the land's own there; not on the ranges, whose gullies are steep by
			// design and checked apart.)
			if (A.Mountain > 0.02f) { continue; }
			const FVector E1 = FVector::CrossProduct(FMath::Abs(D.Z) < 0.99 ? FVector::ZAxisVector : FVector::XAxisVector, D).GetSafeNormal(), E2 = FVector::CrossProduct(D, E1);
			for (const FVector& Ed : { E1, E2 })
			{
				const FVector D2 = (D + Ed * (1.0e3 / P.RadiusCm)).GetSafeNormal();
				const double Sa = FMath::Abs(SlonkTerrain::SampleStructure(Wet, D2, 0.0).HeightCm - A.HeightCm), Sb = FMath::Abs(SlonkTerrain::SampleStructure(WetV, D2, 0.0).HeightCm - B.HeightCm);
				Steep += Sb - Sa > 1.0e3 ? 1 : 0;
			}
		}
		AddInfo(FString::Printf(TEXT("the small valleys, at %d places on land: of %d away from water and mountains, %d changed 5 m and more; %d slopes over 10 m steeper than 1 in 1 past the land's own; of %d on a river's floodplain, %d changed; of %d beside water, %d cut under it"),
			Places, Away, Cut5, Steep, OnPlain, PlainCut, ByWater, UnderWater));
		TestTrue(TEXT("the small valleys cut between the rivers, gently, none on a floodplain or under the water beside it"), Places > 2000 && Away > 300 && Cut5 >= Away / 2 && Steep == 0 && OnPlain > 20 && PlainCut == 0 && UnderWater == 0);
	});

	// ---- the small valleys' drainage frames (FLandModel::DrainageAbout) across the cube's edges by its corners: on either side
	// of an edge, a hair apart, within two cells of its ends, each cell weighed alike (by a hundredth at the most): where
	// three faces meet, which side cell stood in for the one past the corner changed with the face ----
	Aside([&]()
	{
		int32 Pairs = 0, Off = 0;
		double Worst = 0.0;
		const double Cell = 2.0 / N;
		// (On each face's four edges, near both ends, a ten-millionth of the face either side of it: the outer one past the
		// edge, so on the face beyond.)
		for (int32 Fc = 0; Fc < 6; ++Fc)
		{
			for (int32 Ed = 0; Ed < 4; ++Ed)
			{
				for (int32 s = -20; s <= 20; ++s)
				{
					if (s == 0) { continue; }
					const double Along = FMath::Sign((double)s) * (1.0 - FMath::Abs(s) * 0.1 * Cell);
					const double Sg = Ed & 1 ? 1.0 : -1.0;
					FVector Mids[2][4], Ways[2][4]; double Wts[2][4]; int32 Num[2];
					for (int32 Side = 0; Side < 2; ++Side)
					{
						const double Out = Sg * (Side ? 1.0 + 1.0e-7 : 1.0 - 1.0e-7);
						const FVector D = Ed < 2 ? SlonkTerrain::CubeDir(Fc, Out, Along) : SlonkTerrain::CubeDir(Fc, Along, Out);
						Num[Side] = M->DrainageAbout(D, Mids[Side], Ways[Side], Wts[Side]);
					}
					if (Num[0] == 0 || Num[1] == 0) { continue; }
					++Pairs;
					double Most = 0.0;
					for (int32 Side = 0; Side < 2; ++Side)
					{
						for (int32 i = 0; i < Num[Side]; ++i)
						{
							// (Each cell's weight from this side against the same cell's from the other, none where it has none.)
							double Mine = 0.0, Theirs = 0.0;
							for (int32 j = 0; j < Num[Side]; ++j) { Mine += Mids[Side][j].Equals(Mids[Side][i], 1.0e-9) ? Wts[Side][j] : 0.0; }
							for (int32 j = 0; j < Num[1 - Side]; ++j) { Theirs += Mids[1 - Side][j].Equals(Mids[Side][i], 1.0e-9) ? Wts[1 - Side][j] : 0.0; }
							Most = FMath::Max(Most, FMath::Abs(Mine - Theirs));
						}
					}
					Off += Most > 0.01 ? 1 : 0;
					Worst = FMath::Max(Worst, Most);
				}
			}
		}
		AddInfo(FString::Printf(TEXT("the small valleys' drainage frames across the cube's edges by its corners: %d of %d pairs of places a hair either side weigh a cell differently by a hundredth and more (the most %.3f)"), Off, Pairs, Worst));
		TestTrue(TEXT("the small valleys' drainage frames the same from either face by a corner"), Pairs > 900 && Off == 0);
	});

	// ---- the ranges' gullies (FMountainTune) by the model's water: at 6,000 places on the ranges, and on to 18,000 while
	// fewer than 40 of them lie on a river's floodplain (fewer do since a river's floor narrows on hard rock and high over its
	// base level, as in the ranges), the land with them against without (the small valleys with it both ways): none moving a
	// river's floodplain 1 m or more, nor cutting 1 m or more under the water beside the land (a river's, a lake's): the
	// valleys, cut after them, shape them into their floors ----
	Aside([&]()
	{
		FPlanetTerrainParams WetV = Wet; WetV.bSmallValleys = true;
		FMountainTune NoGullies = SlonkTerrain::GMountainTune; NoGullies.bFilter = false;
		int32 Places = 0, OnPlain = 0, PlainMoved = 0, ByWater = 0, UnderWater = 0;
		double PlainMost = 0.0, UnderMost = 0.0;
		for (int64 Kc = 0; Kc < NC * 4 && (Places < 6000 || (OnPlain < 40 && Places < 18000)); ++Kc)
		{
			const int32 C = Scatter(Kc * 13 + 7);
			const FVector D = M->CellDir(C / (N * N), C % N, (C % (N * N)) / N);
			if (FMath::Abs(D.Z) > 0.75) { continue; }
			// (Dry land picked by the land without them, so a bank they cut under the water is counted, not passed over.)
			FPlanetTerrainSample B;
			{
				const SlonkTerrain::FMountainTuneHere GulliesOff(NoGullies);
				B = SlonkTerrain::SampleStructure(WetV, D, 0.0);
			}
			if (B.bWater || B.HeightCm <= 0.0 || B.Mountain < 0.05f) { continue; }
			const FPlanetTerrainSample A = SlonkTerrain::SampleStructure(WetV, D, 0.0);
			++Places;
			const FLandWater Lw = M->WaterAt(D, 0.0, SlonkTerrain::SampleStructure(Dry, D, 0.0).HeightCm);
			if (Lw.Banks > 0.99f) { ++OnPlain; const double Dm = FMath::Abs(A.HeightCm - B.HeightCm); PlainMost = FMath::Max(PlainMost, Dm); PlainMoved += Dm > 100.0 ? 1 : 0; Place(TEXT("a range's gully on a floodplain"), C, D, Dm > 100.0 ? 1 : 0, Dm); }
			if (Lw.ShoreCm > 0.0 && B.HeightCm > Lw.ShoreCm)
			{
				++ByWater; const double Du = Lw.ShoreCm - A.HeightCm; UnderMost = FMath::Max(UnderMost, Du); UnderWater += Du > 100.0 ? 1 : 0;
				Place(TEXT("a range's gully cut under the water beside it"), C, D, Du > 100.0 ? 1 : 0, Du);
				if (Du > 100.0) { UE_LOG(LogTemp, Display, TEXT("GULLY-UNDER at dir:%.6f,%.6f,%.6f: %.1f m under the water beside it (%.0f m; lake %.2f, shore %.2f, banks %.2f); with the gullies %s at %.0f m (water %.0f m), without %.0f m"),
					D.X, D.Y, D.Z, Du / 100.0, Lw.ShoreCm / 100.0, Lw.Lake, Lw.ShoreW, Lw.Banks, A.bWater ? TEXT("water") : TEXT("dry"), A.HeightCm / 100.0, A.WaterCm / 100.0, B.HeightCm / 100.0); }
			}
		}
		AddInfo(FString::Printf(TEXT("the ranges' gullies, at %d places on the ranges: of %d on a river's floodplain, %d moved 1 m and more (the most %.2f m); of %d beside water, %d cut 1 m and more under it (the most %.1f m)"),
			Places, OnPlain, PlainMoved, PlainMost / 100.0, ByWater, UnderWater, UnderMost / 100.0));
		TestTrue(TEXT("the ranges' gullies leave the rivers' floodplains as they were and cut under no water beside them"), Places > 2000 && OnPlain > 20 && ByWater > 50 && PlainMoved == 0 && UnderWater == 0);
	});

	// ---- the walls of the rivers' valleys in the ranges worn by gullies of their own (FMountainTune::WallOctaves), which
	// the valleys left as planes: at places on a wall 100 m and more high, along a line 2 km across the wall at 10 m (the
	// way it runs, square to its way up), the land rises and falls about its trend half again as much with them as
	// without at the median, and twice as much at most places that were all but planes (under 5 m); and along a line 1 km
	// down the wall at 10 m, it turns between steps no sharper with them than without but for a margin (at the 99.9th
	// centile within half again and 1 m, at the most within half again and 5 m) ----
	// (The test's alone: of the gullies' own make, on any land.)
	if (Test)
	{
		Aside([&]()
		{
			FPlanetTerrainParams WetV = Wet; WetV.bSmallValleys = true;
			const FMountainTune MtnWas = SlonkTerrain::GMountainTune;
			const FMountainTune NoWalls = [&MtnWas]() { FMountainTune T = MtnWas; T.WallOctaves = 0; return T; }();
			TArray<double> SpreadOn, SpreadOff, TurnOn, TurnOff, MovedWall;
			int32 Walls = 0, Planes = 0, PlanesWorn = 0;
			// (And places where the way up the walls turns back on itself (over the divide to the next valley, round a bend's
			// inside), where the gullies' way turns fastest and the ways from two reaches may cancel: their own lines.)
			struct FMeet { FVector D; double WallCm; double Way; };
			TArray<FMeet> Meets;
			// (Places out from the river cells on the ranges, a kilometre and a half to six kilometres, on eight bearings: the first on
			// a wall 100 m and more high, whose way up is clear, for each cell.)
			int32 RiverCells = 0, Over100 = 0, Over300 = 0;
			float Highest = 0.f;
			for (int64 Kc = 0; Kc < NC * 4 && Walls < 120; ++Kc)
			{
				const int32 C = Scatter(Kc * 17 + 3);
				if (!M->IsRiver(C)) { continue; }
				const FVector D0 = M->CellDir(C / (N * N), C % N, (C % (N * N)) / N);
				if (FMath::Abs(D0.Z) > 0.75 || SlonkTerrain::SampleStructure(Dry, D0, 2.0e4).Mountain < 0.05f) { continue; }
				++RiverCells;
				const FVector F1 = FVector::CrossProduct(FMath::Abs(D0.Z) < 0.9 ? FVector::ZAxisVector : FVector::XAxisVector, D0).GetSafeNormal(), F2 = FVector::CrossProduct(D0, F1);
				FVector D = D0;
				FLandWater Lw;
				bool bFound = false;
				for (int32 Ring = 1; Ring <= 4 && !bFound; ++Ring)
				{
					for (int32 Bb = 0; Bb < 8 && !bFound; ++Bb)
					{
						const double Th = Bb * UE_DOUBLE_PI / 4.0;
						const FVector Dt = (D0 + (F1 * FMath::Cos(Th) + F2 * FMath::Sin(Th)) * (Ring * 1.5e5 / P.RadiusCm)).GetSafeNormal();
						const FLandWater L = M->WaterAt(Dt, 0.0, SlonkTerrain::SampleStructure(Dry, Dt, 0.0).HeightCm);
						Highest = FMath::Max(Highest, L.WallCm);
						Over100 += L.WallCm >= 1.0e4f ? 1 : 0; Over300 += L.WallCm >= 3.0e4f ? 1 : 0;
						const FVector UpT = (FVector)L.WallAway - Dt * FVector::DotProduct((FVector)L.WallAway, Dt);
						if (L.WallCm >= 1.0e4f && UpT.Size() >= 0.2 && !SlonkTerrain::SampleStructure(WetV, Dt, 0.0).bWater) { D = Dt; Lw = L; bFound = true; }
					}
				}
				if (!bFound) { continue; }
				const FVector Up = ((FVector)Lw.WallAway - D * FVector::DotProduct((FVector)Lw.WallAway, D));
				++Walls;
				const FVector Dn = -Up.GetSafeNormal(), Along = FVector::CrossProduct(D, Dn);
				auto At = [&](const FVector& Way, double Cm) { return (D + Way * (Cm / P.RadiusCm)).GetSafeNormal(); };
				double Spread[2] = { 0.0, 0.0 };
				for (int32 Pass = 0; Pass < 2; ++Pass)
				{
					const SlonkTerrain::FMountainTuneHere WallsHere(Pass == 0 ? MtnWas : NoWalls);
					// (Across: its spread about the straight line through it, least squares.)
					double Sx = 0.0, Sy = 0.0, Sxx = 0.0, Sxy = 0.0, Syy = 0.0; int32 Nn = 0;
					for (int32 q = -100; q <= 100; ++q)
					{
						const FPlanetTerrainSample S = SlonkTerrain::SampleStructure(WetV, At(Along, q * 1000.0), 1000.0);
						if (S.bWater) { continue; }
						const double X = q * 10.0, Y = S.HeightCm / 100.0;
						Sx += X; Sy += Y; Sxx += X * X; Sxy += X * Y; Syy += Y * Y; ++Nn;
					}
					if (Nn > 100)
					{
						const double Mx = Sx / Nn, My = Sy / Nn, Vx = Sxx / Nn - Mx * Mx, Cxy = Sxy / Nn - Mx * My, Vy = Syy / Nn - My * My;
						Spread[Pass] = FMath::Sqrt(FMath::Max(Vy - (Vx > 0.0 ? Cxy * Cxy / Vx : 0.0), 0.0));
					}
					// (Down: its turn between steps.)
					double Hp = 0.0, Hpp = 0.0; int32 Run = 0;
					for (int32 q = -50; q <= 50; ++q)
					{
						const FPlanetTerrainSample S = SlonkTerrain::SampleStructure(WetV, At(Dn, q * 1000.0), 1000.0);
						if (S.bWater) { Run = 0; continue; }
						if (++Run >= 3) { (Pass == 0 ? TurnOn : TurnOff).Add(FMath::Abs(S.HeightCm - 2.0 * Hp + Hpp) / 100.0); }
						Hpp = Hp; Hp = S.HeightCm;
					}
				}
				SpreadOn.Add(Spread[0]); SpreadOff.Add(Spread[1]);
				{
					const double Hon = SlonkTerrain::SampleStructure(WetV, D, 1000.0).HeightCm;
					const SlonkTerrain::FMountainTuneHere WallsHere(NoWalls);
					const double Hoff = SlonkTerrain::SampleStructure(WetV, D, 1000.0).HeightCm;
					MovedWall.Add(FMath::Abs(Hon - Hoff) / (MtnWas.WallAmp * Lw.WallCm));
				}
				// (The first few, for the lab's focus places.)
				if (Walls <= 6) { UE_LOG(LogTemp, Display, TEXT("WALL-PLACE dir:%.6f,%.6f,%.6f: a wall of %.0f m, spread %.1f m with its gullies, %.1f m without"), D.X, D.Y, D.Z, Lw.WallCm / 100.0, Spread[0], Spread[1]); }
				if (Spread[1] < 5.0) { ++Planes; PlanesWorn += Spread[0] >= 2.0 * Spread[1] ? 1 : 0; }
			}
			// (Where they meet: out from the river cells on the ranges on eight bearings, 250 m at a time to 6 km, where the way
			// up turns back between two steps, halved down to a few centimetres; dry.)
			for (int64 Kc = 0; Kc < NC * 4 && Meets.Num() < 60; ++Kc)
			{
				const int32 C = Scatter(Kc * 23 + 5);
				if (!M->IsRiver(C)) { continue; }
				const FVector D0 = M->CellDir(C / (N * N), C % N, (C % (N * N)) / N);
				if (FMath::Abs(D0.Z) > 0.75 || SlonkTerrain::SampleStructure(Dry, D0, 2.0e4).Mountain < 0.05f) { continue; }
				const FVector F1 = FVector::CrossProduct(FMath::Abs(D0.Z) < 0.9 ? FVector::ZAxisVector : FVector::XAxisVector, D0).GetSafeNormal(), F2 = FVector::CrossProduct(D0, F1);
				auto WayUp = [&](const FVector& Dt, float& WallCm)
				{
					const FLandWater L = M->WaterAt(Dt, 0.0, SlonkTerrain::SampleStructure(Dry, Dt, 0.0).HeightCm);
					WallCm = L.WallCm;
					return (FVector)L.WallAway - Dt * FVector::DotProduct((FVector)L.WallAway, Dt);
				};
				for (int32 Bb = 0; Bb < 8 && Meets.Num() < 60; ++Bb)
				{
					const double Th = Bb * UE_DOUBLE_PI / 4.0;
					const FVector Way = F1 * FMath::Cos(Th) + F2 * FMath::Sin(Th);
					auto At = [&](double Cm) { return (D0 + Way * (Cm / P.RadiusCm)).GetSafeNormal(); };
					float Wc = 0.f;
					FVector Prev = WayUp(At(2.5e4), Wc);
					for (int32 Step = 2; Step <= 24; ++Step)
					{
						const FVector Here = WayUp(At(Step * 2.5e4), Wc);
						if (Prev.Size() > 0.05 && Here.Size() > 0.05 && FVector::DotProduct(Prev, Here) < 0.0)
						{
							double Lo = (Step - 1) * 2.5e4, Hi = Step * 2.5e4;
							for (int32 It = 0; It < 14; ++It)
							{
								const double Mid = 0.5 * (Lo + Hi);
								(FVector::DotProduct(WayUp(At(Mid), Wc), Prev) > 0.0 ? Lo : Hi) = Mid;
							}
							const FVector Dm = At(0.5 * (Lo + Hi));
							const FVector Um = WayUp(Dm, Wc);
							if (!SlonkTerrain::SampleStructure(WetV, Dm, 0.0).bWater) { Meets.Add({ Dm, (double)Wc, Um.Size() }); }
							break;
						}
						Prev = Here;
					}
				}
			}
			// (There, the wall's height, how far the gullies move the land where the ways all but cancel (the way up under 0.15,
			// against a reach's 0.35), and its turn between 10 m steps along two lines 1 km across it, with them and without.)
			TArray<double> MovedMeet, MeetWall, MeetOn, MeetOff;
			int32 Cancel = 0;
			for (const FMeet& Mt : Meets)
			{
				const FVector D = Mt.D;
				const FVector F1 = FVector::CrossProduct(FMath::Abs(D.Z) < 0.9 ? FVector::ZAxisVector : FVector::XAxisVector, D).GetSafeNormal(), F2 = FVector::CrossProduct(D, F1);
				double H[2] = { 0.0, 0.0 };
				for (int32 Pass = 0; Pass < 2; ++Pass)
				{
					const SlonkTerrain::FMountainTuneHere WallsHere(Pass == 0 ? MtnWas : NoWalls);
					H[Pass] = SlonkTerrain::SampleStructure(WetV, D, 1000.0).HeightCm;
					for (const FVector& Way : { F1, F2 })
					{
						double Hp = 0.0, Hpp = 0.0; int32 Run = 0;
						for (int32 q = -50; q <= 50; ++q)
						{
							const FPlanetTerrainSample S = SlonkTerrain::SampleStructure(WetV, (D + Way * (q * 1000.0 / P.RadiusCm)).GetSafeNormal(), 1000.0);
							if (S.bWater) { Run = 0; continue; }
							if (++Run >= 3) { (Pass == 0 ? MeetOn : MeetOff).Add(FMath::Abs(S.HeightCm - 2.0 * Hp + Hpp) / 100.0); }
							Hpp = Hp; Hp = S.HeightCm;
						}
					}
				}
				MeetWall.Add(Mt.WallCm / 100.0);
				if (Mt.Way < 0.15) { ++Cancel; MovedMeet.Add(FMath::Abs(H[0] - H[1]) / 100.0); }
			}
			MovedWall.Sort(); MovedMeet.Sort(); MeetWall.Sort(); MeetOn.Sort(); MeetOff.Sort();
			SpreadOn.Sort(); SpreadOff.Sort(); TurnOn.Sort(); TurnOff.Sort();
			auto Ct = [](const TArray<double>& V, double Q) { return V.Num() ? V[FMath::Clamp((int32)(Q * V.Num()), 0, V.Num() - 1)] : 0.0; };
			AddInfo(FString::Printf(TEXT("the valleys' walls in the ranges: about %d river cells, %d places out from them on a wall 100 m and more high (%d of 300 m and more, the highest %.0f m)"), RiverCells, Over100, Over300, Highest / 100.0));
			AddInfo(FString::Printf(TEXT("the valleys' walls in the ranges, at %d places on a wall 100 m and more high: across them the land's spread about its trend %.1f m with their gullies, %.1f m without (median); %d of %d all but planes without them (under 5 m) twice as rough with them; down them its turn between 10 m steps %.2f / %.2f m with them, %.2f / %.2f without (99.9th / most)"),
				Walls, Ct(SpreadOn, 0.5), Ct(SpreadOff, 0.5), PlanesWorn, Planes, Ct(TurnOn, 0.999), TurnOn.Num() ? TurnOn.Last() : 0.0, Ct(TurnOff, 0.999), TurnOff.Num() ? TurnOff.Last() : 0.0));
			TestTrue(TEXT("walls on the ranges found"), Walls >= 40);
			TestTrue(TEXT("the valleys' walls worn by their own gullies"), Ct(SpreadOn, 0.5) >= 1.5 * Ct(SpreadOff, 0.5) && PlanesWorn * 4 >= Planes * 3);
			TestTrue(TEXT("no knife-edge down the walls"), TurnOn.Num() > 1000 && (TurnOn.Num() ? TurnOn.Last() : 0.0) <= 1.5 * (TurnOff.Num() ? TurnOff.Last() : 0.0) + 5.0 && Ct(TurnOn, 0.999) <= 1.5 * Ct(TurnOff, 0.999) + 1.0);
			AddInfo(FString::Printf(TEXT("where the way up the walls turns back, at %d places: the wall %.1f / %.1f m high (median / most; the gullies %.0f%% of its height on the walls, median); at the %d where the ways all but cancel the gullies move the land %.2f / %.2f m (median / most: the way up read here from the land's ground without them, the terrain's from its own); and it turns between 10 m steps across them %.2f / %.2f m with them, %.2f / %.2f without (99.9th / most)"),
				Meets.Num(), Ct(MeetWall, 0.5), MeetWall.Num() ? MeetWall.Last() : 0.0, 100.0 * MtnWas.WallAmp * Ct(MovedWall, 0.5), Cancel, Ct(MovedMeet, 0.5), MovedMeet.Num() ? MovedMeet.Last() : 0.0,
				Ct(MeetOn, 0.999), MeetOn.Num() ? MeetOn.Last() : 0.0, Ct(MeetOff, 0.999), MeetOff.Num() ? MeetOff.Last() : 0.0));
			TestTrue(TEXT("places where the way up the walls turns back found"), Meets.Num() >= 30);
			TestTrue(TEXT("the walls' gullies all but gone where the ways up them cancel"), Cancel >= 10 && Ct(MovedMeet, 0.5) <= 0.5);
			TestTrue(TEXT("no knife-edge where the way up the walls turns back"), MeetOn.Num() > 500 && MeetOn.Last() <= 1.5 * MeetOff.Last() + 5.0 && Ct(MeetOn, 0.999) <= 1.5 * Ct(MeetOff, 0.999) + 1.0);
		});
	}

	// ---- the land eroded finer than the model's cells, in tiles (FLandDetailTiles): a tile made twice the same; no step where
	// two tiles meet or two faces do, more than the land's own steepest steps in the middle of a tile (lines across the
	// edges at 10 m, against lines as long across the middles); the two tiles that meet agreeing over the band they are
	// blended in; the small valleys they make following the same rules as the field's own (none steeper than 1 in 1 past
	// the land's own over 10 m, none on a floodplain, none under the water beside them, most places away from the water
	// moved); and a search that may make none making none ----
	Aside([&]()
	{
		SlonkLand::FWaitForDetailTiles WaitTiles;
		FPlanetTerrainParams WetT = Wet; WetT.bSmallValleys = true;
		WetT.Detail = MakeShared<FLandDetailTiles, ESPMode::ThreadSafe>(WetT);
		const FLandDetailTiles& Tl = *WetT.Detail;
		const double NodeU = (FLandDetailTiles::CellCm / P.RadiusCm) / (UE_DOUBLE_PI * 0.25);
		auto DirAt = [&](int32 F, double X, double Y) { return SlonkTerrain::CubeDir(F, -1.0 + (X + 0.5) * NodeU, -1.0 + (Y + 0.5) * NodeU); };
		auto DetailAt = [&](const FVector& D) { double Cv = 0.0; return Tl.At(D, 0.0, Cv); };
		// (Places on land away from water, a few tiles apart.)
		TArray<FIntVector> Tiles;
		TArray<FVector> TileDirs;
		for (int64 Kc = 0; Kc < NC && Tiles.Num() < 4; ++Kc)
		{
			const int32 C = Scatter(Kc * 37 + 11);
			const FVector D = M->CellDir(C / (N * N), C % N, (C % (N * N)) / N);
			if (FMath::Abs(D.Z) > 0.7) { continue; }
			const FPlanetTerrainSample A = SlonkTerrain::SampleStructure(Wet, D, 0.0);
			if (A.bWater || A.HeightCm < 3.0e4 || A.Rock > 0.3f) { continue; }
			int32 F = 0, Tx = 0, Ty = 0;
			Tl.TileOf(D, F, Tx, Ty);
			if (Tiles.Contains(FIntVector(F, Tx, Ty))) { continue; }
			Tiles.Add(FIntVector(F, Tx, Ty)); TileDirs.Add(D);
		}
		// (A tile made twice: the same.)
		const FLandDetailTiles::FTileView Va = Tl.MakeTileForCheck(Tiles[0].X, Tiles[0].Y, Tiles[0].Z), Vb = Tl.MakeTileForCheck(Tiles[0].X, Tiles[0].Y, Tiles[0].Z);
		const bool bSameTile = Va.Detail == Vb.Detail && Va.S > 0;
		// (Lines across the edges between each tile and the next along both ways, and across their middles, 6 km at 10 m:
		// the most the detail's slope turns from one step to the next, which a step in it shows as a spike and a steep
		// valley's wall does not.)
		double SeamStep = 0.0, MidStep = 0.0;
		auto LineStep = [&](int32 F, double X0, double Y0, double Dx, double Dy)
		{
			double V0 = DetailAt(DirAt(F, X0, Y0)), V1 = DetailAt(DirAt(F, X0 + Dx * 0.1, Y0 + Dy * 0.1)), Most = 0.0;
			for (int32 q = 2; q <= 600; ++q)
			{
				const double V2 = DetailAt(DirAt(F, X0 + Dx * q * 0.1, Y0 + Dy * q * 0.1));
				Most = FMath::Max(Most, FMath::Abs(V2 - 2.0 * V1 + V0));
				V0 = V1; V1 = V2;
			}
			return Most;
		};
		for (const FIntVector& T : Tiles)
		{
			const double Xe = (T.Y + 1) * FLandDetailTiles::Core, Ye = (T.Z + 1) * FLandDetailTiles::Core;
			for (int32 k = 0; k < 12; ++k)
			{
				const double Along = FLandDetailTiles::Core * (0.1 + 0.8 * k / 11.0);
				SeamStep = FMath::Max(SeamStep, LineStep(T.X, Xe - 30.0, T.Z * FLandDetailTiles::Core + Along, 1.0, 0.0));
				SeamStep = FMath::Max(SeamStep, LineStep(T.X, T.Y * FLandDetailTiles::Core + Along, Ye - 30.0, 0.0, 1.0));
				MidStep = FMath::Max(MidStep, LineStep(T.X, Xe - FLandDetailTiles::Core / 2 - 30.0, T.Z * FLandDetailTiles::Core + Along, 1.0, 0.0));
				MidStep = FMath::Max(MidStep, LineStep(T.X, T.Y * FLandDetailTiles::Core + Along, Ye - FLandDetailTiles::Core / 2 - 30.0, 0.0, 1.0));
			}
		}
		// (And across a face's edge, on land: lines across the edge of the face a land cell by it lies on.)
		double FaceStep = 0.0;
		int32 FaceLines = 0;
		for (int32 j = 8; j < N - 8 && FaceLines < 12; j += 7)
		{
			const FVector D = M->CellDir(0, 0, j);
			const FPlanetTerrainSample A = SlonkTerrain::SampleStructure(Wet, D, 0.0);
			if (A.bWater || A.HeightCm < 3.0e4 || A.Rock > 0.3f) { continue; }
			int32 F = 0; double U = 0.0, V = 0.0;
			SlonkTerrain::FaceUV(D, F, U, V);
			const double Y = (V + 1.0) / NodeU - 0.5, Xedge = (FMath::Sign(U) > 0 ? 2.0 : 0.0) / NodeU - 0.5;
			FaceStep = FMath::Max(FaceStep, LineStep(F, Xedge - 30.0, Y, 1.0, 0.0));
			++FaceLines;
		}
		// (Two tiles that meet, over the band they blend in: how far apart they read.)
		double BandOff = 0.0, BandMost = 0.0; int32 BandN = 0;
		{
			const FIntVector& T = Tiles[0];
			const FLandDetailTiles::FTileView Vn = Tl.MakeTileForCheck(T.X, T.Y + 1, T.Z);
			const int32 Xe = (T.Y + 1) * FLandDetailTiles::Core;
			for (int32 y = T.Z * FLandDetailTiles::Core; y < (T.Z + 1) * FLandDetailTiles::Core; ++y)
			{
				for (int32 x = Xe - FLandDetailTiles::Band; x < Xe + FLandDetailTiles::Band; ++x)
				{
					const int32 Ia = x - Va.X0, Ja = y - Va.Y0, Ib = x - Vn.X0, Jb = y - Vn.Y0;
					if (Ia < 0 || Ja < 0 || Ia >= Va.S || Ja >= Va.S || Ib < 0 || Jb < 0 || Ib >= Vn.S || Jb >= Vn.S) { continue; }
					const double Off = FMath::Abs(Va.Detail[Ja * Va.S + Ia] - Vn.Detail[Jb * Vn.S + Ib]);
					BandOff += Off; BandMost = FMath::Max(BandMost, Off); ++BandN;
				}
			}
			BandOff /= FMath::Max(BandN, 1);
		}
		// (The small valleys they make, at 300 places in each tile, against the land without any: in those and in two more on
		// a great river, so floodplains, their outer edges and the water beside them are among the places wherever the four
		// fall. On a floodplain its floor, where the land holds them all off: from its edge they come in as the land rises
		// from it, a hundredth of their depth where it holds 0.99 of them off, a few centimetres from the floor's edge.)
		TArray<FIntVector> ValleyTiles = Tiles;
		for (int64 Kc = 0; Kc < NC && ValleyTiles.Num() < Tiles.Num() + 2; ++Kc)
		{
			const int32 C = Scatter(Kc * 41 + 3);
			if (!M->IsRiver(C) || M->Lake[C] >= 100.f || M->DischargeM3s(C) < 500.0 || M->DownOf(C) < 0) { continue; }
			const FVector D = M->RiverPoint(C, 0.5);
			if (FMath::Abs(D.Z) > 0.7 || SlonkTerrain::SampleStructure(Dry, D, 0.0).Rock > 0.3f) { continue; }
			int32 F = 0, Tx = 0, Ty = 0;
			Tl.TileOf(D, F, Tx, Ty);
			ValleyTiles.AddUnique(FIntVector(F, Tx, Ty));
		}
		int32 Places = 0, Away = 0, Moved = 0, Steep = 0, OnPlain = 0, PlainCut = 0, ByWater = 0, UnderWater = 0;
		TArray<FVector> Edges;
		for (const FIntVector& T : ValleyTiles)
		{
			int32 EdgesHere = 0;
			for (int32 q = 0; q < 300; ++q)
			{
				const double X = T.Y * FLandDetailTiles::Core + FLandDetailTiles::Core * Scatter(q * 7 + 1) / (double)NC, Y = T.Z * FLandDetailTiles::Core + FLandDetailTiles::Core * Scatter(q * 13 + 5) / (double)NC;
				const FVector D = DirAt(T.X, X, Y);
				const FPlanetTerrainSample A = SlonkTerrain::SampleStructure(Wet, D, 0.0), B = SlonkTerrain::SampleStructure(WetT, D, 0.0);
				if (A.bWater || A.HeightCm <= 0.0) { continue; }
				++Places;
				const FLandWater Lw = M->WaterAt(D, 0.0, SlonkTerrain::SampleStructure(Dry, D, 0.0).HeightCm);
				const double Diff = FMath::Abs(B.HeightCm - A.HeightCm);
				if (Lw.Banks < 0.01f && Lw.Lake < 0.01f && A.Rock < 0.3f && A.HeightCm > 2.0e4) { ++Away; Moved += Diff > 500.0 ? 1 : 0; }
				if (Lw.Banks >= 1.f) { ++OnPlain; PlainCut += Diff > 1.0 ? 1 : 0; }
				if (Lw.ShoreCm > 0.0 && A.HeightCm > Lw.ShoreCm) { ++ByWater; UnderWater += B.HeightCm < Lw.ShoreCm - 1.0 ? 1 : 0; }
				if (Lw.ShoreW > 0.02f && Lw.ShoreW < 0.5f && A.Rock < 0.3f && EdgesHere < 4) { Edges.Add(D); ++EdgesHere; }
				const FVector E1 = FVector::CrossProduct(FMath::Abs(D.Z) < 0.99 ? FVector::ZAxisVector : FVector::XAxisVector, D).GetSafeNormal(), E2 = FVector::CrossProduct(D, E1);
				for (const FVector& Ed : { E1, E2 })
				{
					const FVector D2 = (D + Ed * (1.0e3 / P.RadiusCm)).GetSafeNormal();
					const double Sa = FMath::Abs(SlonkTerrain::SampleStructure(Wet, D2, 0.0).HeightCm - A.HeightCm), Sb = FMath::Abs(SlonkTerrain::SampleStructure(WetT, D2, 0.0).HeightCm - B.HeightCm);
					Steep += Sb - Sa > 1.0e3 ? 1 : 0;
				}
			}
		}
		// (About floodplains' outer edges, where the cap by the water gives out: every 20 m over 600 m about each, no ground
		// steeper than 33 degrees with the tiles where it is under 17 degrees without small valleys. Over the cap's last
		// tenth there it grew tenfold once, and the hills stood up as a scarp. Where the cap is a fiftieth of itself and
		// more: past that it moves the ground no more than a fiftieth of the valleys' depth, two metres, and the hills there
		// are the tiles' own: held, where the land without them is under 17 degrees, to no ground steeper than 1 in 1 over
		// 40 m.)
		int32 EdgePoints = 0, EdgeSteep = 0;
		double EdgeMost = 0.0, PastMost = 0.0;
		for (const FVector& D : Edges)
		{
			const FVector E1 = FVector::CrossProduct(FMath::Abs(D.Z) < 0.99 ? FVector::ZAxisVector : FVector::XAxisVector, D).GetSafeNormal(), E2 = FVector::CrossProduct(D, E1);
			constexpr int32 Ng = 31;
			double Ht[Ng * Ng], Hb[Ng * Ng];
			float Sw[Ng * Ng];
			for (int32 j = 0; j < Ng; ++j)
			{
				for (int32 i = 0; i < Ng; ++i)
				{
					const FVector Dg = (D + (E1 * ((i - 15) * 2.0e3) + E2 * ((j - 15) * 2.0e3)) / P.RadiusCm).GetSafeNormal();
					Ht[j * Ng + i] = SlonkTerrain::SampleStructure(WetT, Dg, 4.0e3).HeightCm;
					Hb[j * Ng + i] = SlonkTerrain::SampleStructure(Wet, Dg, 4.0e3).HeightCm;
					Sw[j * Ng + i] = M->WaterAt(Dg, 0.0, SlonkTerrain::SampleStructure(Dry, Dg, 0.0).HeightCm).ShoreW;
				}
			}
			int32 Found = 0; double Here = 0.0;
			for (int32 j = 1; j < Ng - 1; ++j)
			{
				for (int32 i = 1; i < Ng - 1; ++i)
				{
					const int32 k = j * Ng + i;
					const double St = FMath::Sqrt(FMath::Square(Ht[k + 1] - Ht[k - 1]) + FMath::Square(Ht[k + Ng] - Ht[k - Ng])) / 4.0e3;
					const double Sb = FMath::Sqrt(FMath::Square(Hb[k + 1] - Hb[k - 1]) + FMath::Square(Hb[k + Ng] - Hb[k - Ng])) / 4.0e3;
					if (Sb > 0.3) { continue; }
					if (Sw[k] < 0.02f) { PastMost = FMath::Max(PastMost, St); continue; }
					++EdgePoints;
					Found += St > 0.65 ? 1 : 0;
					Here = FMath::Max(Here, St);
				}
			}
			EdgeSteep += Found; EdgeMost = FMath::Max(EdgeMost, Here);
			Place(TEXT("a scarp at a floodplain's outer edge (its slope, %)"), M->CellAt(D), D, Found, Here * 1.0e4);
		}
		// (A search that may read none, in a tile not yet made and in one made: none made, none read, the field's own small
		// valleys there, so what it finds is the same whichever are made.)
		bool bNoneMade = false;
		{
			const int32 Before = Tl.NumMade();
			const FIntVector& T = Tiles[0];
			const FVector D = DirAt(T.X, (T.Y + 5) * FLandDetailTiles::Core + 0.5 * FLandDetailTiles::Core, (T.Z + 5) * FLandDetailTiles::Core + 0.5 * FLandDetailTiles::Core);
			const FVector DMade = DirAt(T.X, T.Y * FLandDetailTiles::Core + 0.5 * FLandDetailTiles::Core, T.Z * FLandDetailTiles::Core + 0.5 * FLandDetailTiles::Core);
			double CvMade = 0.0;
			{
				SlonkLand::FWaitForDetailTiles Wait;
				Tl.At(DMade, 0.0, CvMade);
			}
			SlonkLand::FNoDetailTiles NoTiles;
			double Cv = 1.0, CvMadeNo = 1.0;
			Tl.At(D, 0.0, Cv);
			Tl.At(DMade, 0.0, CvMadeNo);
			SlonkTerrain::SampleStructure(WetT, D, 0.0);
			bNoneMade = Tl.NumMade() == Before && Cv == 0.0 && CvMade > 0.99 && CvMadeNo == 0.0;
		}
		AddInfo(FString::Printf(TEXT("the land's fine tiles: %d made in %.1f s (%.2f s each); one made twice %s; the most the detail's slope turns between steps of 10 m across their edges %.4f, across a face's %.4f (%d lines), across their middles %.4f; two tiles over the band they blend in off by %.3f on the mean, %.3f at the most; their small valleys at %d places on land: of %d away from water and mountains, %d moved 5 m and more; %d slopes over 10 m steeper than 1 in 1 past the land's own; of %d on a river's floodplain's floor, %d changed; of %d beside water, %d cut under it; about %d floodplains' outer edges, of %d points every 20 m where their cap is a fiftieth of itself and more %d steeper than 33 degrees (the steepest %.2f; the hills past them %.2f); a search that may read none made and read %s"),
			Tl.NumMade(), Tl.MadeSeconds(), Tl.MadeSeconds() / FMath::Max(Tl.NumMade(), 1), bSameTile ? TEXT("the same") : TEXT("otherwise"), SeamStep, FaceStep, FaceLines, MidStep, BandOff, BandMost,
			Places, Away, Moved, Steep, OnPlain, PlainCut, ByWater, UnderWater, Edges.Num(), EdgePoints, EdgeSteep, EdgeMost, PastMost, bNoneMade ? TEXT("none") : TEXT("some")));
		TestTrue(TEXT("the land's fine tiles made the same each time"), bSameTile);
		TestTrue(TEXT("no step in the land's fine tiles where two tiles meet or two faces do, more than across a tile's middle"), Tiles.Num() == 4 && FaceLines >= 6 && SeamStep <= 2.0 * MidStep + 0.002 && FaceStep <= 2.0 * MidStep + 0.002);
		TestTrue(TEXT("the small valleys of the land's fine tiles cut between the rivers, gently, none on a floodplain or under the water beside it"), Places > 800 && Away > 200 && Moved >= Away / 2 && Steep == 0 && OnPlain > 20 && PlainCut == 0 && UnderWater == 0);
		TestTrue(TEXT("no scarp in the land's fine tiles about a floodplain's outer edge"), Edges.Num() >= 3 && EdgePoints > 1500 && EdgeSteep == 0 && PastMost < 1.0);
		TestTrue(TEXT("a search that may read none of the land's fine tiles makes none and reads none, made or not"), bNoneMade);
	});

	// ---- no crease across a valley that the land without its water has not: lines across rivers (100 m3/s and more, no
	// fall on their reach) halfway down it, out to twice their floodplain to either side at 10 m, past their channel and
	// banks: where the ground's slope turns by a quarter (rise over run) and more between neighbouring steps of 10 m, more
	// than the bare land's does there (a floor meeting its wall at a hard edge, a stamped valley) ----
	Aside([&]()
	{
		int32 CLines = 0, CSteps = 0, Creases = 0, CreasedLines = 0, EdgeLines = 0;
		double WorstCrease = 0.0;
		for (int64 Kc = 0; Kc < NC && CLines < 300; ++Kc)
		{
			const int32 C = Scatter(Kc * 3 + 17);
			if (!M->IsRiver(C) || M->DischargeM3s(C) < 100.0 || M->Lake[C] >= 100.f || M->RiverFall(C) != 0) { continue; }
			const int32 R = M->DownOf(C);
			if (R < 0 || M->Lake[R] >= 100.f || M->DownOf(R) < 0) { continue; }
			bool bLakeBy = false;
			for (int32 K = 0; K < 8; ++K) { bLakeBy |= M->Lake[M->Neighbour(C, K)] >= 100.f; }
			if (bLakeBy) { continue; }
			++CLines;
			// (Its flow and fall halfway down as WaterAt has them; clear of its channel, its banks' ramp, and its meanders
			// where it runs flat enough to meander (some four widths and a half at the most), and 10 m: a steep river's V
			// valley has its floor's edge within a hundred metres of its course.)
			const bool bStemC = M->DownOf(R) >= 0 && M->UpOf(R) == C && M->IsRiver(R);
			const double Q = FMath::Lerp(M->DischargeM3s(C), bStemC ? M->DischargeM3s(R) : M->DischargeM3s(C), 0.5);
			const double FallC = FMath::Lerp(FallAt(C), bStemC ? FallAt(R) : FallAt(C), 0.5);
			const double Wd = WidthOf(Q), Pl = 8.0 * Wd + 2.0e4, Bk = 0.3 * DepthOf(Q) + 30.0;
			const double Clear = 0.5 * Wd + 20.0 * Bk + 4.5 * Wd * (1.0 - FMath::SmoothStep(2.0e-4, 2.0e-3, FallC)) + 1.0e3;
			const double Edge = FloorOf(Q, FallC, C, 0.5);
			const FVector Mid = M->RiverPoint(C, 0.5);
			const FVector Way = Across(Mid, M->RiverPoint(C, 0.55));
			const int32 Half = FMath::CeilToInt32(2.0 * Pl / 1.0e3);
			TArray<double> Wv, Dv;
			TArray<bool> Ok;
			for (int32 k = -Half; k <= Half; ++k)
			{
				const FVector D = (Mid + Way * (k * 1.0e3 / P.RadiusCm)).GetSafeNormal();
				const FPlanetTerrainSample Sw = SlonkTerrain::SampleStructure(Wet, D, 0.0), Sd = SlonkTerrain::SampleStructure(Dry, D, 0.0);
				Wv.Add(Sw.HeightCm); Dv.Add(Sd.HeightCm);
				Ok.Add(!Sw.bWater && Sw.River < 0.01f && Sw.Canyon < 0.05f && FMath::Abs(k * 1.0e3) > Clear);
			}
			// (Whether it looks at its floor's edge: the steps within 30 m of it on one side or the other all counted.)
			bool bEdge = false;
			for (const double Sd : { -1.0, 1.0 })
			{
				bool bAll = true;
				for (int32 k = FMath::RoundToInt32(Sd * Edge / 1.0e3) - 3; k <= FMath::RoundToInt32(Sd * Edge / 1.0e3) + 3; ++k) { const int32 Ix = k + Half; bAll &= Ix >= 1 && Ix + 1 < Ok.Num() && Ok[Ix - 1] && Ok[Ix] && Ok[Ix + 1]; }
				bEdge |= bAll;
			}
			EdgeLines += bEdge ? 1 : 0;
			bool bAny = false;
			for (int32 k = 1; k + 1 < Wv.Num(); ++k)
			{
				if (!(Ok[k - 1] && Ok[k] && Ok[k + 1])) { continue; }
				++CSteps;
				const double Turn = FMath::Abs((Wv[k + 1] - Wv[k]) - (Wv[k] - Wv[k - 1])) / 1.0e3, DryTurn = FMath::Abs((Dv[k + 1] - Dv[k]) - (Dv[k] - Dv[k - 1])) / 1.0e3;
				if (Turn - DryTurn > 0.25) { ++Creases; bAny = true; WorstCrease = FMath::Max(WorstCrease, Turn - DryTurn); }
			}
			CreasedLines += bAny ? 1 : 0;
		}
		AddInfo(FString::Printf(TEXT("%d lines across rivers out to twice their floodplain, at 10 m, %d of them seeing their floor's edge: %d of them with a crease the land without its water has not (%d of %d places where the slope turns by a quarter and more past the land's own; the most %.2f)"),
			CLines, EdgeLines, CreasedLines, Creases, CSteps, WorstCrease));
		TestTrue(TEXT("no valley's floor meeting its walls at a hard edge, a crease the land itself has not"), CLines > 100 && CSteps > 10000 && EdgeLines >= CLines / 2 && CreasedLines <= CLines / 50);
	});

	// ---- streams into a great river (500 m3/s and more) across its valley's floor: up each one's course from where it
	// joins, every 100 m while it lies in the great river's floodplain, its water no more than 2 m over that floodplain (the
	// great river's level at its nearest point, and its bank), or it stands on a ridge over the valley's floor (not where a
	// lake or a fall is about the join: those have their own rules); and nowhere more than a metre under the water it joins,
	// falls and a lake upstream of the join or not. ----
	Aside([&]()
	{
		int32 Joins = 0, JoinSteps = 0, JoinOver = 0, JoinsPerched = 0, UnderJoins = 0, UnderSteps = 0, Under = 0;
		// (And streams with a fall of their own into a great river clear of lakes and of its falls, apart: a fall stands at its
		// floor's edge, not out on it, and comes down onto it, so its water is no higher over its floor than a stream's without
		// one.)
		int32 FallJoins = 0, FallSteps = 0, FallOver = 0, FallsPerched = 0;
		double WorstFall = 0.0;
		double WorstUnder = 0.0;
		double WorstJoin = 0.0;
		int32 UnderJoinsHit = 0;
		// (The joins with falls, rarer, looked for on over the whole world after the rest have their 400.)
		for (int64 Kc = 0; Kc < NC && (Joins < 400 * More || FallJoins < 100 * More); ++Kc)
		{
			const bool bMain = Joins < 400 * More;
			const int32 C = Scatter(Kc);
			if (!M->IsRiver(C) || M->Lake[C] >= 100.f) { continue; }
			if (!bMain && M->RiverFall(C) == 0) { continue; }
			const int32 R = M->DownOf(C);
			if (R < 0 || !M->IsRiver(R) || M->Lake[R] >= 100.f || M->UpOf(R) == C || M->DischargeM3s(R) < 500.0) { continue; }
			const int32 Up = M->UpOf(R), RR = M->DownOf(R);
			if (Up < 0 || RR < 0) { continue; }
			bool bLakeBy = false;
			for (int32 K = 0; K < 8; ++K) { bLakeBy |= M->Lake[M->Neighbour(R, K)] >= 100.f || M->Lake[M->Neighbour(C, K)] >= 100.f; }
			// (Over it: only joins clear of lakes and falls. Under it: any, the great river falling or out of a lake upstream.)
			const bool bClear = !bLakeBy && M->Lake[Up] < 100.f && M->RiverFall(C) == 0 && M->RiverFall(Up) == 0 && M->RiverFall(R) == 0;
			const bool bFallJoin = !bLakeBy && M->Lake[Up] < 100.f && M->RiverFall(C) != 0 && M->RiverFall(Up) == 0 && M->RiverFall(R) == 0 && FallJoins < 100 * More;
			if (!bMain && !bFallJoin) { continue; }
			// (The great river's course about the join, into it and on from it, with its level, floodplain and bank.)
			const FMainRun Mr = MainRunAt(R);
			const TArray<FVector>& Mp = Mr.P;
			const TArray<double>& Ml = Mr.Level, & Mpl = Mr.Plain, & Mb = Mr.Bank, & Mq = Mr.Q;
			const TArray<int32>& Mc = Mr.Cell;
			Joins += bClear ? 1 : 0;
			FallJoins += bFallJoin ? 1 : 0;
			UnderJoins += bMain ? 1 : 0;
			const double JoinLevel = M->RiverLevelAt(R, RR, 0.0);
			bool bAny = false, bUnder = false; double HereOver = 0.0, HereUnder = 0.0;
			const FFloorRun Fr = MakeFloorRun(Mp, Mc, Mq);
			const double Lr = FMath::Max(ReachOf(C), 1.0);
			for (double T = 1.0; T >= 0.0; T -= 1.0e4 / Lr)
			{
				const FVector P0 = M->RiverPoint(C, T);
				double Best = 1.0e30;
				int32 Kb = 0;
				for (int32 k = 0; k < Mp.Num(); ++k) { const double D = FMath::Acos(FMath::Clamp(FVector::DotProduct(P0, Mp[k]), -1.0, 1.0)) * P.RadiusCm; if (D < Best) { Best = D; Kb = k; } }
				// (Its floor where the land stands well over the great river: a gorge's, narrower.)
				if (PastFloor(Mp, Fr, Mq, Mpl, P0)) { break; }
				const FPlanetTerrainSample Sj = SlonkTerrain::SampleStructure(Wet, P0, 0.0);
				if (!Sj.bWater || Sj.River < 0.02f) { continue; }
				// (Under the water it runs into, at the join. Not against the great river beside it: a stream may come down to
				// the join's level while still beside the river, which stands higher there on its own way down.)
				const double Down = JoinLevel - Sj.WaterCm;
				if (bMain)
				{
					++UnderSteps;
					if (Down > 100.0) { ++Under; bUnder = true; HereUnder = FMath::Max(HereUnder, Down); }
				}
				if (!bClear && !bFallJoin) { continue; }
				++(bClear ? JoinSteps : FallSteps);
				const double Over = Sj.WaterCm - (Ml[Kb] + Mb[Kb]);
				if (Over > 200.0) { ++(bClear ? JoinOver : FallOver); bAny = true; HereOver = FMath::Max(HereOver, Over); }
			}
			if (bClear) { WorstJoin = FMath::Max(WorstJoin, HereOver); }
			if (bFallJoin) { WorstFall = FMath::Max(WorstFall, HereOver); }
			WorstUnder = FMath::Max(WorstUnder, HereUnder);
			if (bClear) { Place(TEXT("a stream standing over a great river's floodplain"), C, M->RiverPoint(C, 1.0), bAny ? 1 : 0, HereOver); }
			if (bFallJoin) { Place(TEXT("a stream with a fall standing over a great river's floodplain"), C, M->RiverPoint(C, 1.0), bAny ? 1 : 0, HereOver); FallsPerched += bAny ? 1 : 0; }
			if (bMain) { Place(TEXT("a stream under the river it joins"), C, M->RiverPoint(C, 1.0), bUnder ? 1 : 0, HereUnder); }
			JoinsPerched += bClear && bAny ? 1 : 0;
			UnderJoinsHit += bUnder ? 1 : 0;
		}
		AddInfo(FString::Printf(TEXT("streams into great rivers across their floodplains: %d joins, %d of them with water standing 2 m and more over the great river's floodplain (%d of %d places every 100 m; the most %.1f m); of %d joins with falls and lakes about them too, %d with water a metre and more under the water it joins (%d of %d places; the most %.1f m); the carve's fitting them again under the floors as fitted %s in %d passes (%d streams still moved in the last)"),
			Joins, JoinsPerched, JoinOver, JoinSteps, WorstJoin / 100.0, UnderJoins, UnderJoinsHit, Under, UnderSteps, WorstUnder / 100.0,
			M->RefitPasses == 0 ? TEXT("not run") : (M->RefitUnsettled == 0 ? TEXT("settled") : TEXT("NOT settled")), M->RefitPasses, M->RefitUnsettled));
		AddInfo(FString::Printf(TEXT("streams with a fall of their own into great rivers: %d joins, %d of them with water standing 2 m and more over the great river's floodplain (%d of %d places every 100 m; the most %.1f m)"),
			FallJoins, FallsPerched, FallOver, FallSteps, WorstFall / 100.0));
		TestTrue(TEXT("a stream with a fall into a great river falls to its valley's floor, not standing over it below"), FallJoins > 5 && FallSteps > 50 && FallsPerched <= FallJoins / 50);
		TestTrue(TEXT("a stream into a great river comes down to its valley's floor, not on a ridge over it, nor under the river's water"),
			Joins > 50 && JoinSteps > 200 && JoinsPerched <= Joins / 50 && UnderJoinsHit == 0);
		TestTrue(TEXT("the carve's fitting the streams into greater rivers again under their floors settled"), M->RefitPasses > 0 && M->RefitUnsettled == 0);
		AddInfo(FString::Printf(TEXT("the refit's falls over its passes: %d times deepened, %d moved back off a floor to its edge; at the last, %d left out on a floor (no room at its edge, the floor at its top knot, or put back), %d reaches left as they were for want of room or ramp, %d with the water from the fall's own place on over a floor"),
			M->RefitFallsDeepened, M->RefitFallsMoved, M->RefitFallsUnmoved, M->RefitFallsAsTheyWere, M->RefitFallsRampOver));
		TestTrue(TEXT("the carve's refit leaves no fall out on a greater river's floor, nor its ramp over it, nor a reach with one as it was"),
			M->RefitFallsUnmoved == 0 && M->RefitFallsAsTheyWere == 0 && M->RefitFallsRampOver == 0);
	});

	// ---- a river's channel where its reaches meet and where a stream joins it, as drawn (rivers clear of lakes, falls,
	// estuaries and mouths' shapes): at a cell's middle on a main stem that winds there two widths and more off its course,
	// no channel's water out on its floor a width and more from where the channel runs (as a channel drawn on round the end
	// of each reach's course, as far out as it winds there, would be); and a stream joining a river (of 100 m3/s and
	// more), along its channel's middle over the last half of its reach and on to the river's channel's middle: its water
	// (its channel's or a lake's) not stopping short of the river's channel (as where it ended at the cell's middle, short of
	// a river winding off it), nor running on past it once in it (as where the river winds toward it) ----
	Aside([&]()
	{
		auto FallOfReach = [&](int32 X) { const int32 Y = M->DownOf(X); return Y < 0 ? 0.0 : FMath::Max((double)M->Surface[X] - (double)M->Surface[Y], 0.0) / FMath::Max(ReachOf(X), 1.0); };
		// (WaterNear's estuary bit, LandWater.cpp's LandEstuaryBit.)
		constexpr uint8 EstuaryBit = 16;
		auto Clear = [&](int32 X)
		{
			if (X < 0 || !M->IsRiver(X) || M->Lake[X] >= 100.f || M->RiverFall(X) != 0 || (M->WaterNear[X] & EstuaryBit)) { return false; }
			const int32 I = M->MouthIndex(X);
			return !(I >= 0 && M->MouthShapes.IsValidIndex(I) && M->MouthShapes[I] >= 0);
		};
		// (The middle of a reach's channel at T, as WaterAt winds it off the reach's course: its flow, width and fall on
		// toward the next reach's where it is that reach's main stem.)
		auto ChannelAt = [&](int32 X, double T)
		{
			const int32 Y = M->DownOf(X), YY = Y >= 0 ? M->DownOf(Y) : -1;
			const bool bStemX = YY >= 0 && M->UpOf(Y) == X && M->IsRiver(Y);
			const double Q = FMath::Lerp(M->DischargeM3s(X), bStemX ? M->DischargeM3s(Y) : M->DischargeM3s(X), T);
			const double Fall = FMath::Lerp(FallOfReach(X), bStemX ? FallOfReach(Y) : FallOfReach(X), T);
			const FVector Pt = M->RiverPoint(X, T);
			const FVector Left = Across(M->RiverPoint(X, FMath::Max(T - 0.002, 0.0)), M->RiverPoint(X, FMath::Min(T + 0.002, 1.0)));
			return (Pt + Left * (M->RiverMeanderCm(X, T, WidthOf(Q), Fall, M->RiverFall(X)) / P.RadiusCm)).GetSafeNormal();
		};
		// (A stream's channel's middle at T, as WaterAt draws it: wound off the straight pieces its course is drawn as (its
		// meanders' noise read there, which a curved course's own points stand tens of metres off), by its flatness, and
		// straightened over its last ten widths, as a stream joining a river is.)
		auto StreamAt = [&](int32 X, double T)
		{
			const int32 Np = M->RiverCoursePieces(X);
			const int32 Sg = FMath::Min(FMath::FloorToInt32(T * Np), Np - 1);
			const FVector A = M->RiverPoint(X, (double)Sg / Np), B = M->RiverPoint(X, (Sg + 1.0) / Np);
			const FVector Q = FMath::Lerp(A, B, T * Np - Sg).GetSafeNormal();
			const double Wd = WidthOf(M->DischargeM3s(X)), L = FMath::Max(ReachOf(X), 1.0);
			const double Tn = FMath::Clamp(10.0 * Wd / L, 0.05, 0.4);
			const double Share = SlonkLand::MeanderFlatness(FallOfReach(X), M->RiverHardness(X, T), M->RiverRiseCm(X, T)) * (1.0 - FMath::SmoothStep(1.0 - Tn, 1.0, T));
			return (Q + Across(A, B) * (SlonkLand::RiverMeanderCm(Q, P.RadiusCm, Wd, Share) / P.RadiusCm)).GetSafeNormal();
		};
		auto InChannel = [&](const FVector& D) { const FPlanetTerrainSample S = SlonkTerrain::SampleStructure(Wet, D, 0.0); return S.bWater && S.River >= 0.02f; };
		// (In water: a river's channel, or a lake's or the sea's water it runs into on its way.)
		auto InWater = [&](const FVector& D) { const FPlanetTerrainSample S = SlonkTerrain::SampleStructure(Wet, D, 0.0); return S.bWater && (S.River >= 0.02f || !S.bModelRiver); };
		auto Cm = [&](const FVector& A, const FVector& B) { return FMath::Acos(FMath::Clamp(FVector::DotProduct(A, B), -1.0, 1.0)) * P.RadiusCm; };
		// (The river's channel's middle about a cell's middle: the last quarter of the reach into it, the first of the reach
		// on from it, 6 m apart or so.)
		auto MainLine = [&](int32 R, TArray<FVector>& Line)
		{
			Line.Reset();
			const int32 Up = M->UpOf(R);
			for (int32 k = 0; k <= 400; ++k) { Line.Add(ChannelAt(Up, 0.75 + 0.25 * k / 400.0)); }
			for (int32 k = 1; k <= 400; ++k) { Line.Add(ChannelAt(R, 0.25 * k / 400.0)); }
		};
		auto Nearest = [&](const TArray<FVector>& Line, const FVector& D, FVector* OutAt = nullptr)
		{
			double Best = TNumericLimits<double>::Max();
			for (const FVector& Q : Line) { const double Dq = Cm(D, Q); if (Dq < Best) { Best = Dq; if (OutAt) { *OutAt = Q; } } }
			return Best;
		};
		// (Where a main stem's reach C runs on into R's: from where the one ends to where the next begins, each wound off square
		// to its own last or first straight piece; and how far round from the one to the other there is no channel's water, on
		// each way out from the cell's middle between them: as far out as it winds, or, where it cuts the turn's inside, nearer
		// or further; or, bOuter, just inside its outer bank, 0.42 of its width out from its middle.)
		struct FTurnEnds { FVector Mid, E0, E1; double Wm, Wind, WdR, ApartCm; TFunction<double(bool)> Dry; };
		auto TurnAt = [&](int32 C, int32 R)
		{
			FTurnEnds E;
			E.Mid = M->RiverPoint(R, 0.0); E.WdR = WidthOf(M->DischargeM3s(R));
			E.Wm = M->RiverMeanderCm(R, 0.0, E.WdR, FallOfReach(R), 0u) / P.RadiusCm; E.Wind = FMath::Abs(E.Wm) * P.RadiusCm;
			E.E0 = Across(M->RiverPoint(C, 1.0 - 1.0 / M->RiverCoursePieces(C)), E.Mid) * E.Wm; E.E1 = Across(E.Mid, M->RiverPoint(R, 1.0 / M->RiverCoursePieces(R))) * E.Wm;
			E.ApartCm = (E.E1 - E.E0).Size() * P.RadiusCm;
			E.Dry = [E, &InChannel](bool bOuter)
			{
				const int32 Na = FMath::Clamp(FMath::CeilToInt32(E.ApartCm / 500.0), 4, 1000);
				const double Step = 0.125 * E.WdR / FMath::Max(E.Wind, 1.0);
				double Run = 0.0, Most = 0.0;
				for (int32 k = 0; k <= Na; ++k)
				{
					const FVector Ray = FMath::Lerp(E.E0, E.E1, (double)k / Na).GetSafeNormal(1.0e-30) * FMath::Abs(E.Wm);
					bool bWet = InChannel((E.Mid + Ray * (bOuter ? 1.0 + 0.42 * E.WdR / FMath::Max(E.Wind, 1.0) : 1.0)).GetSafeNormal());
					for (double Fr = 0.5; Fr <= 2.5 && !bWet && !bOuter; Fr += Step) { bWet = InChannel((E.Mid + Ray * Fr).GetSafeNormal()); }
					Run = bWet ? 0.0 : Run + E.ApartCm / Na;
					Most = FMath::Max(Most, Run);
				}
				return Most;
			};
			return E;
		};
		int32 Nodes = 0, Rings = 0, Parted = 0, Joins = 0, Broken = 0, Past = 0, BrokenOn = 0;
		double WorstRing = 0.0, WorstParted = 0.0, WorstGap = 0.0, WorstPast = 0.0;
		// (Of all the world's, those winding out to the outside of a turn so sharp that the two ends stand 0.55 of the river's
		// width and more apart, clear of lakes' shores: few, and the ones where the river would be drawn in at its outer bank,
		// or parted, were its channel not carried round from the one end to the other.)
		int32 Turns = 0, TurnsParted = 0; double WorstTurn = 0.0;
		for (int32 C = 0; C < NC && Turns < 200 * More; ++C)
		{
			if (!Clear(C)) { continue; }
			const int32 R = M->DownOf(C);
			if (!Clear(R) || M->DownOf(R) < 0 || M->UpOf(R) != C) { continue; }
			const FTurnEnds E = TurnAt(C, R);
			if (E.ApartCm < 0.55 * E.WdR || FVector::DotProduct(FVector::CrossProduct(E.E0, E.E1), E.Mid) * E.Wm > 0.0 || M->LakeMaskAt(E.Mid) > 0.0) { continue; }
			++Turns;
			const double Dry0 = E.Dry(true);
			const bool bApart = Dry0 > 1000.0;
			TurnsParted += bApart ? 1 : 0;
			WorstTurn = FMath::Max(WorstTurn, Dry0);
			Place(TEXT("a river drawn in round the outside of a sharp turn"), R, E.Mid, bApart ? 1 : 0, Dry0);
		}
		TArray<FVector> Line;
		for (int64 Kc = 0; Kc < NC && (Nodes < 300 * More || Joins < 300 * More); ++Kc)
		{
			const int32 C = Scatter(Kc);
			if (!Clear(C)) { continue; }
			const int32 R = M->DownOf(C);
			if (!Clear(R) || M->DownOf(R) < 0) { continue; }
			const int32 Up = M->UpOf(R);
			if (!Clear(Up) || M->DownOf(Up) != R) { continue; }
			const double WdR = WidthOf(M->DischargeM3s(R));
			if (Up == C && Nodes < 300 * More)
			{
				// (Where the main stem runs on: the half of the circle about the cell's middle, as far out as its channel winds
				// there, that faces where its channel is; a channel drawn round a reach's end runs round it.)
				const FVector Mid = M->RiverPoint(R, 0.0), Chan = ChannelAt(R, 0.0);
				const double Wind = Cm(Mid, Chan);
				if (Wind < 2.0 * WdR) { continue; }
				++Nodes;
				MainLine(R, Line);
				// (Differences of points a few hundred metres apart: under GetSafeNormal's own tolerance.)
				const FVector Out = (Chan - Mid).GetSafeNormal(1.0e-30);
				const FVector Way = (M->RiverPoint(R, 0.01) - M->RiverPoint(C, 0.99)).GetSafeNormal(1.0e-30);
				// (Not where another river coming into the cell runs by: its own channel, over its last half.)
				TArray<FVector> Others;
				double WdOthers = 0.0;
				for (int32 K = 0; K < 8; ++K)
				{
					const int32 Nb = M->Neighbour(R, K);
					if (Nb == C || M->DownOf(Nb) != R || !M->IsRiver(Nb)) { continue; }
					WdOthers = FMath::Max(WdOthers, WidthOf(M->DischargeM3s(Nb)));
					for (int32 k = 0; k <= 400; ++k) { Others.Add(StreamAt(Nb, 0.5 + 0.5 * k / 400.0)); }
				}
				// (Round the half circle every 5 degrees: water there a width and more off the river's own line, and off any
				// other stream's as it is drawn, over 15 degrees and more of it.)
				int32 Hits = 0; double Here = 0.0;
				for (int32 Deg = -85; Deg <= 85; Deg += 5)
				{
					const double A = FMath::DegreesToRadians((double)Deg);
					const FVector D = (Mid + (Out * FMath::Cos(A) + Way * FMath::Sin(A)) * (Wind / P.RadiusCm)).GetSafeNormal();
					const double Off = Nearest(Line, D);
					if (Off > WdR && InChannel(D) && (Others.Num() == 0 || Nearest(Others, D) > 0.5 * WdOthers + 3000.0)) { ++Hits; Here = FMath::Max(Here, Off); }
				}
				const bool bRing = Hits >= 3;
				if (!bRing) { Here = 0.0; }
				Rings += bRing ? 1 : 0;
				WorstRing = FMath::Max(WorstRing, Here);
				Place(TEXT("a river's channel drawn on round the end of a reach"), R, Mid, bRing ? 1 : 0, Here);
				// (And its water unbroken across the turn there.)
				const double DryMost = TurnAt(C, R).Dry(false);
				const bool bParted = DryMost > 1000.0;
				Parted += bParted ? 1 : 0;
				WorstParted = FMath::Max(WorstParted, DryMost);
				Place(TEXT("a river's water broken where its reaches meet"), R, Mid, bParted ? 1 : 0, DryMost);
			}
			else if (Up != C && Joins < 300 * More && M->DischargeM3s(R) >= 100.0)
			{
				// (A stream joining: along its channel's middle from halfway along its reach (as far back as it comes over to the
				// river's channel from, JoinSpan) to its end, then on to the nearest of the river's, every 10 m or so; the longest
				// run out of water.)
				++Joins;
				MainLine(R, Line);
				TArray<FVector> Walk;
				const double Lc = FMath::Max(ReachOf(C), 1.0);
				const int32 Ns = FMath::Clamp(FMath::CeilToInt32(Lc / 2.0 / 1000.0), 8, 1600);
				for (int32 k = 0; k <= Ns; ++k) { Walk.Add(StreamAt(C, 0.5 + 0.5 * k / Ns)); }
				FVector Into = Walk.Last();
				const double Gap = Nearest(Line, Walk.Last(), &Into);
				const int32 Ng = FMath::CeilToInt32(Gap / 1000.0);
				for (int32 k = 1; k <= Ng; ++k) { Walk.Add(FMath::Lerp(Walk.Last(), Into, 1.0 / (Ng - k + 1)).GetSafeNormal()); }
				// (Out of water over more than its own width, or 30 m: not a sample's edge.)
				const double WdC = WidthOf(M->DischargeM3s(C)), Allow = FMath::Max(WdC, 3000.0);
				// (The run out of water that ends where the walk does, at the river's channel: its water stopping short of
				// it; any other: its water broken on its way. And how far it runs on past the river's channel, once in it.)
				double Run = 0.0, Broken0 = 0.0, PastIt = 0.0;
				bool bInIt = false;
				for (int32 k = 0; k < Walk.Num(); ++k)
				{
					if (k <= Ns)
					{
						const double ToIt = Nearest(Line, Walk[k]);
						bInIt |= ToIt < 0.5 * WdR;
						if (bInIt) { PastIt = FMath::Max(PastIt, ToIt - 0.5 * WdR - 0.5 * WdC); }
					}
					if (InWater(Walk[k])) { Broken0 = FMath::Max(Broken0, Run); Run = 0.0; continue; }
					Run += k > 0 ? Cm(Walk[k - 1], Walk[k]) : 0.0;
				}
				const double Short = Run;
				const bool bShort = Short > Allow, bPast = PastIt > Allow, bBrokenOn = Broken0 > Allow;
				Broken += bShort ? 1 : 0;
				Past += bPast ? 1 : 0;
				BrokenOn += bBrokenOn ? 1 : 0;
				WorstGap = FMath::Max(WorstGap, Short);
				WorstPast = FMath::Max(WorstPast, PastIt);
				Place(TEXT("a stream's water stopping short of the river it joins"), C, M->RiverPoint(C, 1.0), bShort ? 1 : 0, Short);
				Place(TEXT("a stream running on past the channel of the river it joins"), C, M->RiverPoint(C, 1.0), bPast ? 1 : 0, PastIt);
				Place(TEXT("a stream's water broken on its last half"), C, M->RiverPoint(C, 1.0), bBrokenOn ? 1 : 0, Broken0);
			}
		}
		// (And a stream joining a river that runs into an estuary or a delta's channel, by its mouth, no fall on it: where the
		// stream's course ends, in the river's own channel, as it is drawn across the river's course 30 m on from there.)
		int32 ByMouths = 0, OffMouths = 0, MouthWinds = 0; double WorstMouth = 0.0;
		for (int32 C = 0; C < NC; ++C)
		{
			if (!M->IsRiver(C) || M->Lake[C] >= 100.f) { continue; }
			const int32 R = M->DownOf(C);
			if (R < 0 || M->DownOf(R) < 0 || M->UpOf(R) == C || !M->IsRiver(R) || M->Lake[R] >= 100.f || M->RiverFall(R) != 0 || M->DischargeM3s(R) < 100.0) { continue; }
			const int32 I = M->MouthIndex(R);
			if (!(M->WaterNear[R] & EstuaryBit) && !(I >= 0 && M->MouthShapes.IsValidIndex(I) && M->MouthShapes[I] >= 0)) { continue; }
			const double WdR = WidthOf(M->DischargeM3s(R)), Tn = 3.0e3 / FMath::Max(ReachOf(R), 1.0);
			const FVector Mid = M->RiverPoint(R, 0.0), On = M->RiverPoint(R, Tn), Left = Across(Mid, On);
			double Lo = 1.0e30, Hi = -1.0e30;
			for (int32 k = -64; k <= 64; ++k)
			{
				const double Off = k * 0.1 * WdR;
				const FVector D = (On + Left * (Off / P.RadiusCm)).GetSafeNormal();
				const FLandWater Lw = M->WaterAt(D, 0.0, SlonkTerrain::SampleStructure(Dry, D, 0.0).HeightCm);
				if (Lw.RiverStem == M->RiverStem(R) && FMath::Abs(Lw.RiverS) < 1.0f) { Lo = FMath::Min(Lo, Off); Hi = FMath::Max(Hi, Off); }
			}
			if (Lo > Hi) { continue; }
			++ByMouths;
			MouthWinds += FMath::Abs(Lo + Hi) > WdR ? 1 : 0;
			const double End = FVector::DotProduct(M->RiverPoint(C, 1.0) - Mid, Left) * P.RadiusCm, Out = FMath::Max3(Lo - 0.1 * WdR - End, End - Hi - 0.1 * WdR, 0.0);
			OffMouths += Out > 0.0 ? 1 : 0;
			WorstMouth = FMath::Max(WorstMouth, Out);
			Place(TEXT("a stream ending off the channel of a river by its mouth"), C, M->RiverPoint(C, 1.0), Out > 0.0 ? 1 : 0, Out);
		}
		AddInfo(FString::Printf(TEXT("streams joining rivers of 100 m3/s and more by their mouths, into an estuary or a delta's channel: %d, %d where the river winds half its width and more off its course, %d ending off its channel (the most %.0f m)"),
			ByMouths, MouthWinds, OffMouths, WorstMouth / 100.0));
		TestTrue(TEXT("a stream joining a river by its mouth ends in the river's channel"), ByMouths > 20 && MouthWinds > 5 && OffMouths <= ByMouths / 50);
		AddInfo(FString::Printf(TEXT("channels where rivers' reaches meet: %d cells' middles where a main stem winds two widths and more off its course, %d with its channel's water drawn on round the end of a reach a width and more from where it runs (the most %.0f m off), %d with it broken across the turn there (the longest gap %.0f m); of %d turns so sharp that its reaches' channels end 0.55 of its width and more apart round the outside, %d with it drawn in at its outer bank there (the longest %.0f m); %d streams joining rivers of 100 m3/s and more, %d of them with their water stopping short of the river's channel (the longest gap %.0f m), %d running on past it (the most %.0f m), and %d with their water broken further up their last half (by lakes' and rivers' own rules, not the join's)"),
			Nodes, Rings, WorstRing / 100.0, Parted, WorstParted / 100.0, Turns, TurnsParted, WorstTurn / 100.0, Joins, Broken, WorstGap / 100.0, Past, WorstPast / 100.0, BrokenOn));
		TestTrue(TEXT("a river's channel ends with each reach's, not drawn on round its end, nor broken where the next begins; a stream runs on in water into the channel of the river it joins, and no further"),
			Nodes > 20 && Joins > 50 && Rings == 0 && Parted == 0 && Turns >= 3 && TurnsParted == 0 && Broken <= Joins / 100 && Past <= Joins / 100 && BrokenOn <= Joins / 20);
	});

	// ---- streams into a river about its mouth, where WaterAt brings the river's water down under the level its record
	// holds (in an estuary's funnel, on a delta's plain, to the land at its mouth): up each one's course from where it joins,
	// every 50 m while it lies on the river's floor (its floodplain, out past an estuary's funnel as wide as it may be, and
	// a gorge's narrower), its water as drawn against the river's as drawn at its nearest point (its water, or on its
	// floodplain the level beside it) and its bank. (Measured: the lab's, for now.) ----
	Aside([&]()
	{
		int32 Joins = 0, Steps = 0, Over1 = 0, Over2 = 0, JoinsOver = 0;
		double Worst = 0.0, WorstDown = 0.0;
		for (int32 C = 0; C < NC; ++C)
		{
			if (!M->IsRiver(C) || M->Lake[C] >= 100.f) { continue; }
			const int32 R = M->DownOf(C);
			if (R < 0 || !M->IsRiver(R) || M->Lake[R] >= 100.f || M->UpOf(R) == C) { continue; }
			// (By a mouth: the mouth's own cell, or the main stem's just above it.)
			const int32 Rd = M->DownOf(R);
			const int32 Mo = M->MouthOf(R) != 0 ? R : (Rd >= 0 && M->UpOf(Rd) == R && M->MouthOf(Rd) != 0 ? Rd : -1);
			if (Mo < 0) { continue; }
			TArray<FVector> Mp;
			TArray<double> Ml, Mb, Mpl, Mq;
			TArray<int32> Mc;
			const int32 UpR = M->UpOf(R);
			const uint32 MoRec = M->MouthOf(Mo);
			const double Funnel = ((MoRec >> 30) & 3) == 2 ? ((MoRec >> 16) & 0x3FFF) * 1.0e3 : 0.0;
			for (const int32 X : { UpR, R, Mo == R ? -1 : Mo })
			{
				const int32 Y = X >= 0 ? M->DownOf(X) : -1;
				if (X < 0 || Y < 0 || !M->IsRiver(X)) { continue; }
				const double Qx = M->DischargeM3s(X);
				for (int32 s = 0; s <= 64; ++s)
				{
					Mp.Add(M->RiverPoint(X, s / 64.0)); Ml.Add(M->RiverLevelAt(X, Y, s / 64.0)); Mb.Add(0.3 * DepthOf(Qx) + 30.0);
					Mpl.Add(FloorOf(Qx, FallAt(X), X, s / 64.0) + 0.6 * FMath::Max(Funnel - WidthOf(Qx), 0.0)); Mq.Add(Qx); Mc.Add(X);
				}
			}
			if (Mp.Num() == 0) { continue; }
			++Joins;
			TMap<int32, double> Drawn;
			auto DrawnAt = [&](int32 k)
			{
				if (const double* Was = Drawn.Find(k)) { return *Was; }
				const FLandWater Lw = M->WaterAt(Mp[k], 0.0, SlonkTerrain::SampleStructure(Dry, Mp[k], 0.0).HeightCm);
				const double L = Lw.bWater ? Lw.LevelCm : (Lw.ShoreW > 0.5f ? Lw.ShoreCm : TNumericLimits<double>::Max());
				Drawn.Add(k, L);
				return L;
			};
			bool bAny = false; double HereOver = 0.0;
			const FFloorRun Fr = MakeFloorRun(Mp, Mc, Mq);
			const double Lr = FMath::Max(ReachOf(C), 1.0);
			for (double T = 1.0; T >= 0.0; T -= 5.0e3 / Lr)
			{
				const FVector P0 = M->RiverPoint(C, T);
				double Best = 1.0e30; int32 Kb = 0;
				for (int32 k = 0; k < Mp.Num(); ++k) { const double D = FMath::Acos(FMath::Clamp(FVector::DotProduct(P0, Mp[k]), -1.0, 1.0)) * P.RadiusCm; if (D < Best) { Best = D; Kb = k; } }
				if (PastFloor(Mp, Fr, Mq, Mpl, P0)) { break; }
				const FLandWater Sw = M->WaterAt(P0, 0.0, SlonkTerrain::SampleStructure(Dry, P0, 0.0).HeightCm);
				if (!Sw.bWater || Sw.River < 0.02f) { continue; }
				const double Main = DrawnAt(Kb);
				if (Main == TNumericLimits<double>::Max()) { continue; }
				++Steps;
				WorstDown = FMath::Max(WorstDown, Ml[Kb] - Main);
				const double Over = Sw.LevelCm - (Main + Mb[Kb]);
				Over1 += Over > 100.0 ? 1 : 0;
				if (Over > 200.0) { ++Over2; bAny = true; HereOver = FMath::Max(HereOver, Over); }
			}
			JoinsOver += bAny ? 1 : 0;
			Worst = FMath::Max(Worst, HereOver);
			Place(TEXT("a stream standing over the water it joins by a mouth"), C, M->RiverPoint(C, 1.0), bAny ? 1 : 0, HereOver);
		}
		AddInfo(FString::Printf(TEXT("streams into rivers about their mouths: %d joins, %d with water 2 m and more over the water they join as drawn and its bank (%d of %d places every 50 m on its floor; %d a metre and more over; the most %.1f m); the mouths' water drawn under their records' by %.1f m at the most"),
			Joins, JoinsOver, Over2, Steps, Over1, Worst / 100.0, WorstDown / 100.0));
	});

	// ---- beside a fall, no wall across its valley the land without its water has not: lines along its valley, half its
	// floodplain's width, its width and twice it out to either side, from twice that width above the fall to as far past it,
	// at 10 m (its own channel's water and the sample past it aside). The valley's floor steps with the river only about its
	// channel; out over its floodplain and sides the land's own scarp stands where the land has it. ----
	Aside([&]()
	{
		int32 FallLines = 0, FallSteps = 0; double WorstFallStep = 0.0;
		for (int64 Kc = 0; Kc < NC && FallLines < 720 * More; ++Kc)
		{
			const int32 C = Scatter(Kc);
			const uint32 Fl = M->RiverFall(C);
			if (Fl == 0) { continue; }
			const int32 R = M->DownOf(C), Fk = (Fl >> 8) & 7;
			const double Tf = (Fk + (Fl & 0xFF) / 256.0) / 8.0, Hw = 2.0 * M->RiverFallHalfT(C);
			if (M->RiverLevelAt(C, R, FMath::Max(Tf - Hw, 0.0)) - M->RiverLevelAt(C, R, FMath::Min(Tf + Hw, 1.0)) < 1.0e3) { continue; }
			const double Plain = 8.0 * WidthOf(M->DischargeM3s(C)) + 2.0e4;
			const FVector Mid = M->RiverPoint(C, Tf);
			const FVector Wy = Across(Mid, M->RiverPoint(C, FMath::Min(Tf + 0.002, 1.0)));
			const FVector Along = FVector::CrossProduct(Wy, Mid).GetSafeNormal();
			const int32 Half = FMath::CeilToInt32(2.0 * Plain / 1.0e3);
			for (const double Off : { -2.0, -1.0, -0.5, 0.5, 1.0, 2.0 })
			{
				++FallLines;
				FStepLine Ln;
				bool bWasWater = false;
				for (int32 k = -Half; k <= Half; ++k)
				{
					const FVector D = (Mid + (Along * (k * 1.0e3) + Wy * (Off * Plain)) / P.RadiusCm).GetSafeNormal();
					const FPlanetTerrainSample Sw = SlonkTerrain::SampleStructure(Wet, D, 0.0);
					Ln.Add(Top(Sw), Top(SlonkTerrain::SampleStructure(Dry, D, 0.0)), Sw.bWater || bWasWater ? 1 : 0);
					bWasWater = Sw.bWater;
				}
				double Here = 0.0;
				const int32 Found = Ln.Count(1.0e3, Here, 0);
				FallSteps += Found; WorstFallStep = FMath::Max(WorstFallStep, Here);
				Place(TEXT("a wall beside a fall"), C, Mid, Found, Here);
			}
		}
		AddInfo(FString::Printf(TEXT("%d lines along the valleys beside falls, out to twice their floodplain's width, at 10 m: %d steps the land without its water has not (the worst %.1f m over its own and the valley's slope)"), FallLines, FallSteps, WorstFallStep / 100.0));
		TestTrue(TEXT("no wall across a valley beside a fall the land itself has not"), FallLines > 100 && FallSteps <= FallLines / 100);
	});

	// (Whether a lake's outflow runs on into another lake below it before its water comes down to the least land it crosses:
	// the lake below then holds it up over that land, rightly, the dip between them being that lake's own.)
	auto LakeBelow = [&](const FLandModel& L, int32 C, double Least)
	{
		for (int32 X = L.DownOf(C), Steps = 0; X >= 0 && Steps < 512 && L.Surface[X] > Least - 100.0; X = L.DownOf(X), ++Steps)
		{
			if (L.Lake[X] >= 100.f) { return true; }
			// (Or into the cell another lake spills to, which holds it up at that lake's level the same.)
			for (int32 K = 0; K < 8; ++K)
			{
				const int32 Nb = L.Neighbour(X, K);
				if (L.Lake[Nb] >= 100.f && L.DownOf(Nb) == X && Nb != C && !(L.Lake[C] >= 100.f && FMath::Abs(L.Surface[Nb] - L.Surface[C]) < 1.f)) { return true; }
			}
		}
		return false;
	};
	// (How steeply a reach falls over its first or its last eighth: a river falling 1 in 20 and more there runs down rapids
	// or over a fall, where it meets another river or leaves a lake; its steps are counted apart, for the falls to come.)
	auto PieceFall = [&](int32 C, bool bLast)
	{
		const int32 R = M->DownOf(C);
		const double A = M->RiverLevelAt(C, R, bLast ? 7.0 / 8.0 : 0.0), B = M->RiverLevelAt(C, R, bLast ? 1.0 : 1.0 / 8.0);
		return (A - B) / FMath::Max(ReachOf(C) / 8.0, 1.0);
	};
	auto TopAt = [&](const FPlanetTerrainParams& Pp, const FVector& D) { return Top(SlonkTerrain::SampleStructure(Pp, D, 0.0)); };

	// ---- along every seventh river's reach (50 m3/s and more, not by a lake, not held), at 33 places: its water no higher
	// than the land without its water there (between the carve's own stations too) ----
	Aside([&]()
	{
		int32 Places = 0, Over25 = 0; double Worst = 0.0;
		for (int32 C = 0; C < NC; C += 7)
		{
			if (!M->IsRiver(C) || M->RiverHeld(C)) { continue; }
			const int32 R = M->DownOf(C);
			if (M->Lake[C] >= 100.f || M->Lake[R] >= 100.f) { continue; }
			int32 Here25 = 0; double Here = 0.0; FVector HereAt = M->RiverPoint(C, 0.5);
			for (int32 k = 0; k <= 32; ++k)
			{
				const FVector D = M->RiverPoint(C, k / 32.0);
				if (M->LakeMaskAt(D) > FLandModel::LakeEdge) { continue; }
				++Places;
				const double Over = M->RiverLevelAt(C, R, k / 32.0) - FMath::Max(TopAt(Dry, D), 0.0);
				Here25 += Over >= 2.5e3 ? 1 : 0;
				if (Over > Here) { Here = Over; HereAt = D; }
			}
			Over25 += Here25; Worst = FMath::Max(Worst, Here);
			Place(TEXT("a river 25 m and more over its land"), C, HereAt, Here25, Here);
		}
		AddInfo(FString::Printf(TEXT("along the rivers not held by a lake, at %d places: %d with the water 25 m and more over the land without it (the most %.1f m)"), Places, Over25, Worst / 100.0));
		TestTrue(TEXT("no river's water standing over the land along its reach"), Places > 10000 && Over25 <= Places / 200 && Worst <= 1.5e4);
	});

	// ---- no causeway: across rivers (240 not held; 120 a lake holds over the land, halfway down their reach; and 120 held
	// into or out of a lake, a 32nd of their reach past where the lake's water ends along their course), out to 0.45 of
	// a cell at 20 m: past the floodplain, where the land is filled 5 m and more over itself at both ends of 200 m, the
	// fill's side no steeper than 1 in 5 but at 2% of such places, and nowhere steeper than the valley's own 0.35 (in each
	// case, nor than the land without its water is there itself); and how many such fills stand 100 m and more over the
	// land ----
	Aside([&]()
	{
		int32 FreeLines = 0, HeldLines = 0, LakeLines = 0, Windows = 0, Over20 = 0, Over36 = 0, Tall = 0; double Steepest = 0.0;
		int32 HighWindows = 0, HighOver20 = 0, RimWindows = 0, RimSteep = 0, RimCliffs = 0;
		TArray<double> Ws, Ds;
		for (int64 Kc = 0; Kc < NC && (FreeLines < 240 * More || HeldLines < 120 * More || LakeLines < 120 * More); ++Kc)
		{
			const int32 C = Scatter(Kc);
			if (!M->IsRiver(C) || M->DischargeM3s(C) < 100.0) { continue; }
			const int32 R = M->DownOf(C);
			if (M->DownOf(R) < 0) { continue; }
			const bool bHeld = M->RiverHeld(C), bByLake = M->Lake[C] >= 100.f || M->Lake[R] >= 100.f;
			if (bByLake && !bHeld) { continue; }
			int32& Count = bByLake ? LakeLines : (bHeld ? HeldLines : FreeLines);
			if (Count >= (bByLake || bHeld ? 120 : 240) * More) { continue; }
			double Tl = 0.5;
			if (bByLake)
			{
				const bool bOut = M->Lake[C] >= 100.f;
				Tl = -1.0;
				for (int32 k = 0; k <= 32 && Tl < 0.0; ++k)
				{
					const double T = bOut ? k / 32.0 : 1.0 - k / 32.0;
					if (M->LakeMaskAt(M->RiverPoint(C, T)) <= FLandModel::LakeEdge) { Tl = FMath::Clamp(T + (bOut ? 1.0 : -1.0) / 32.0, 1.0 / 32.0, 0.95); }
				}
				if (Tl < 0.0) { continue; }
			}
			const FVector Mid = M->RiverPoint(C, Tl);
			if (M->LakeMaskAt(Mid) > FLandModel::LakeEdge) { continue; }
			++Count;
			const double Plain = 8.0 * WidthOf(M->DischargeM3s(C)) + 2.0e4;
			const FVector Way = Across(Mid, M->RiverPoint(C, Tl + 0.02));
			const int32 Half = FMath::CeilToInt32(0.45 * CellCm / 2.0e3);
			Ws.SetNumUninitialized(2 * Half + 1); Ds.SetNumUninitialized(2 * Half + 1);
			for (int32 k = -Half; k <= Half; ++k)
			{
				const FVector D = (Mid + Way * (k * 2.0e3 / P.RadiusCm)).GetSafeNormal();
				Ws[k + Half] = TopAt(Wet, D); Ds[k + Half] = TopAt(Dry, D);
			}
			const int32 Before = Over20 + Over36; double Here = 0.0;
			for (int32 k = -Half; k + 10 <= Half; ++k)
			{
				const int32 a = k + Half, b = k + 10 + Half;
				// (Both ends past the floodplain, on one side of the river.)
				if (!(k * 2.0e3 > Plain || (k + 10) * 2.0e3 < -Plain)) { continue; }
				if (Ws[a] - Ds[a] < 500.0 || Ws[b] - Ds[b] < 500.0) { continue; }
				// (Steeper than a fill's side, and than the land without its water is there itself.)
				const double Slope = FMath::Abs(Ws[b] - Ws[a]) / 2.0e4, Own = FMath::Abs(Ds[b] - Ds[a]) / 2.0e4;
				// (A lake's rim, raised to its level, is the lake's, not the river's: counted apart.)
				const FVector Da = (Mid + Way * (k * 2.0e3 / P.RadiusCm)).GetSafeNormal(), Db = (Mid + Way * ((k + 10) * 2.0e3 / P.RadiusCm)).GetSafeNormal();
				if (M->LakeMaskAt(Da) > 0.0 || M->LakeMaskAt(Db) > 0.0) { ++RimWindows; RimSteep += Slope > FMath::Max(0.36, Own + 0.02) ? 1 : 0; RimCliffs += Slope > 0.36 && Slope <= Own + 0.02 ? 1 : 0; continue; }
				Over36 += Slope > FMath::Max(0.36, Own + 0.02) ? 1 : 0;
				Steepest = FMath::Max(Steepest, Slope - Own);
				Here = FMath::Max(Here, Slope - Own);
				Tall += FMath::Max(Ws[a] - Ds[a], Ws[b] - Ds[b]) >= 1.0e4 ? 1 : 0;
				// (Where a lake holds its river a kilometre and more over the land, its record's own side is steeper than 1 in
				// 5: counted apart.)
				uint64 Rec = 0;
				if (bHeld && M->RiverRecord(C, Rec) && FLandModel::RecordFillSlope(Rec) > 0.2) { ++HighWindows; HighOver20 += Slope > 0.2 ? 1 : 0; continue; }
				++Windows;
				Over20 += Slope > FMath::Max(0.2, Own + 0.02) ? 1 : 0;
			}
			Place(TEXT("a causeway under a river (its side's slope, %)"), C, Mid, Over20 + Over36 - Before, Here * 1.0e4);
		}
		AddInfo(FString::Printf(TEXT("%d lines across rivers, %d across rivers held over the land and %d across rivers held into or out of a lake: %d fills 5 m and more past the floodplain, %d with a side steeper than 1 in 5; %d more under rivers a lake holds a kilometre and more over the land, %d of them steeper than 1 in 5; %d of all steeper than 0.36 and the land's own (the most %.2f steeper than the land's own); %d standing 100 m and more over the land; and %d on a lake's rim, %d of them steeper than 0.36 and the land's own (its rim's), %d as steep as the land's own cliffs"),
			FreeLines, HeldLines, LakeLines, Windows, Over20, HighWindows, HighOver20, Over36, Steepest, Tall, RimWindows, RimSteep, RimCliffs));
		TestTrue(TEXT("no causeway under a river"), FreeLines > 100 && HeldLines > 50 && LakeLines > 50 && Over20 <= FMath::Max(2, Windows / 50) && Over36 == 0);
		TestTrue(TEXT("few lakes' rims by a river steeper than the land's own"), RimSteep <= FMath::Max(20, RimWindows / 50));
	});

	// ---- about the sharp bends (60 cells where a river of 100 m3/s and more turns 90 degrees or more, not by a lake), on
	// circles 0.1, 0.2 and 0.3 of a cell about the cell's middle at 20 m: no step the land without its water has not ----
	Aside([&]()
	{
		int32 Bends = 0, BendSteps = 0; double Worst = 0.0, SmoothBends = 0.0;
		for (int64 Kc = 0; Kc < NC && Bends < 60 * More; ++Kc)
		{
			const int32 C = Scatter(Kc);
			if (!M->IsRiver(C) || M->DischargeM3s(C) < 100.0) { continue; }
			const int32 R = M->DownOf(C), Up = M->UpOf(C);
			if (Up < 0 || !M->IsRiver(Up) || M->DownOf(R) < 0) { continue; }
			bool bByLake = M->Lake[C] >= 100.f || M->Lake[R] >= 100.f || M->Lake[Up] >= 100.f;
			for (int32 K = 0; K < 8; ++K) { bByLake |= M->Lake[M->Neighbour(C, K)] >= 100.f; }
			if (bByLake) { continue; }
			const FVector In = (DirOf(C) - DirOf(Up)).GetSafeNormal(1.0e-30), Out = (DirOf(R) - DirOf(C)).GetSafeNormal(1.0e-30);
			if (FVector::DotProduct(In, Out) > 0.01) { continue; }
			++Bends;
			const FVector Ctr = DirOf(C);
			const FVector E1 = FVector::CrossProduct(Ctr, FMath::Abs(Ctr.Z) < 0.9 ? FVector::ZAxisVector : FVector::XAxisVector).GetSafeNormal();
			const FVector E2 = FVector::CrossProduct(Ctr, E1);
			int32 Found = 0; double Here = 0.0;
			for (const double Rad : { 0.1, 0.2, 0.3 })
			{
				const double RadCm = Rad * CellCm;
				const int32 Steps360 = FMath::CeilToInt32(2.0 * UE_DOUBLE_PI * RadCm / 2.0e3);
				FStepLine Ln;
				for (int32 k = 0; k <= Steps360; ++k)
				{
					const double Ang = 2.0 * UE_DOUBLE_PI * k / Steps360;
					const FVector D = (Ctr + (E1 * FMath::Cos(Ang) + E2 * FMath::Sin(Ang)) * (RadCm / P.RadiusCm)).GetSafeNormal();
					Ln.Add(TopAt(Wet, D), TopAt(Dry, D));
				}
				Found += Ln.Count(2.0 * UE_DOUBLE_PI * RadCm / Steps360, Here, -1, &SmoothBends);
			}
			BendSteps += Found; Worst = FMath::Max(Worst, Here);
			Place(TEXT("a step about a sharp bend"), C, Ctr, Found, Here);
		}
		AddInfo(FString::Printf(TEXT("about %d sharp bends, on circles at 20 m: %d steps the land without its water has not (the worst %.1f m over its own and the valley's slope); a cut's smooth wall let pass by %.1f m at most"), Bends, BendSteps, Worst / 100.0, SmoothBends / 100.0));
		TestTrue(TEXT("no step about a river's bends"), Bends > 20 && BendSteps == 0);
	});

	// ---- where rivers meet (80 cells of 500 m3/s and more with two rivers or more coming in, not by a lake): along each
	// river coming in, from nine tenths of its reach on through the cell's middle to a tenth of the way down the next, at
	// 10 m, down its middle and half the joined river's width to each side: no step ----
	Aside([&]()
	{
		int32 Joins = 0, JoinSteps = 0, FallJoins = 0, FallSteps = 0; double Worst = 0.0;
		for (int64 Kc = 0; Kc < NC && Joins < 80 * More; ++Kc)
		{
			const int32 X = Scatter(Kc);
			if (!M->IsRiver(X) || M->DischargeM3s(X) < 500.0 || M->Lake[X] >= 100.f) { continue; }
			const int32 Rx = M->DownOf(X);
			if (Rx < 0 || M->DownOf(Rx) < 0 || M->Lake[Rx] >= 100.f) { continue; }
			int32 Ins[8], NumIn = 0;
			bool bByLake = false;
			for (int32 K = 0; K < 8; ++K)
			{
				const int32 Nb = M->Neighbour(X, K);
				bByLake |= M->Lake[Nb] >= 100.f;
				if (M->DownOf(Nb) == X && M->IsRiver(Nb)) { Ins[NumIn++] = Nb; }
			}
			if (NumIn < 2 || bByLake) { continue; }
			bool bFalls = false;
			for (int32 a = 0; a < NumIn; ++a) { bFalls |= PieceFall(Ins[a], true) > 0.05; }
			(bFalls ? FallJoins : Joins) += 1;
			const double WdX = WidthOf(M->DischargeM3s(X));
			int32 Found = 0; double Here = 0.0;
			for (int32 a = 0; a < NumIn; ++a)
			{
				const int32 U = Ins[a];
				const double Lu = ReachOf(U), Lx = ReachOf(X);
				// (A stream ending over at the river's channel, off its course (FLandModel::JoinShift): its line on down that
				// channel, as it winds off the river's course.)
				const bool bOff = FMath::Acos(FMath::Clamp(FVector::DotProduct(M->RiverPoint(U, 1.0), M->NextPoint(U)), -1.0, 1.0)) * P.RadiusCm > 100.0;
				for (const double Off : { 0.0, -0.5, 0.5 })
				{
					// (Down each reach's own part; across the cell's middle only down the middle, where the two reaches' sides
					// turn apart.)
					FStepLine Ln;
					for (int32 Part = 0; Part < 2; ++Part)
					{
						const int32 Rc = Part == 0 ? U : X;
						const double Lr = Part == 0 ? Lu : Lx;
						const int32 Count = FMath::CeilToInt32(0.1 * Lr / 1.0e3);
						if (Off != 0.0 && Part == 1) { Found += Ln.Count(1.0e3, Here); Ln.Reset(); }
						for (int32 k = 0; k <= Count; ++k)
						{
							const double T = Part == 0 ? 0.9 + 0.1 * k / Count : 0.1 * k / Count;
							const FVector Pt = M->RiverPoint(Rc, T);
							const FVector Wy = T < 0.99 ? Across(Pt, M->RiverPoint(Rc, T + 0.01)) : Across(M->RiverPoint(Rc, T - 0.01), Pt);
							double Wind = 0.0;
							if (bOff && Off == 0.0 && Part == 1)
							{
								const bool bStemX = M->DownOf(Rx) >= 0 && M->UpOf(Rx) == X && M->IsRiver(Rx);
								Wind = M->RiverMeanderCm(X, T, WidthOf(FMath::Lerp(M->DischargeM3s(X), M->DischargeM3s(bStemX ? Rx : X), T)), FMath::Lerp(FallAt(X), FallAt(bStemX ? Rx : X), T), M->RiverFall(X));
							}
							const FVector D = (Pt + Wy * ((Off * WdX + Wind) / P.RadiusCm)).GetSafeNormal();
							Ln.Add(TopAt(Wet, D), TopAt(Dry, D));
						}
					}
					Found += Ln.Count(1.0e3, Here);
				}
			}
			(bFalls ? FallSteps : JoinSteps) += Found;
			if (!bFalls) { Worst = FMath::Max(Worst, Here); }
			Place(bFalls ? TEXT("a step where a stream falls into a river") : TEXT("a step where rivers meet"), X, M->RiverPoint(X, 0.0), Found, Here);
		}
		AddInfo(FString::Printf(TEXT("%d places where rivers meet: %d steps the land without its water has not (the worst %.1f m); and %d where a stream falls 1 in 20 and more into a river, with %d steps"), Joins, JoinSteps, Worst / 100.0, FallJoins, FallSteps));
		// (But for two lines at one confluence, where a main stem's last reach comes in over the floodplain of the stream it
		// meets, 5.5 m: the junction's valleys' own blend, for step 3b; no more, nor worse.)
		TestTrue(TEXT("rivers meeting without a step"), Joins > 20 && JoinSteps <= 2 && Worst <= 6.0e2);
	});

	// (A reach that falls 10 m and more, over a scarp, on its way in or out of a lake: its steps about its fall counted apart, a fall's own.)
	auto FallAbout = [&](int32 C, double& OutTf, double& OutSpan)
	{
		const uint32 Fl = M->RiverFall(C);
		if (Fl == 0) { return false; }
		const int32 R = M->DownOf(C), Fk = (Fl >> 8) & 7;
		OutTf = (Fk + (Fl & 0xFF) / 256.0) / 8.0;
		const double Hw = 2.0 * M->RiverFallHalfT(C);
		OutSpan = 4.0 * Hw;
		return M->RiverLevelAt(C, R, FMath::Max(OutTf - Hw, 0.0)) - M->RiverLevelAt(C, R, FMath::Min(OutTf + Hw, 1.0)) >= 1.0e3;
	};

	// ---- out of a lake (150 outlets): from where the lake's cells' share falls to six tenths, on through the cell it spills
	// to and a quarter of the way down its reach, at 20 m, down the middle and a width to each side: no step ----
	Aside([&]()
	{
		int32 Outlets = 0, OutSteps = 0, Perched = 0, PerchedSteps = 0, Falls = 0, FallSteps = 0, HeldBelow = 0; double Worst = 0.0;
		for (int64 Kc = 0; Kc < NC && Outlets + Perched + Falls < 300 * More; ++Kc)
		{
			const int32 C = Scatter(Kc);
			if (!M->IsRiver(C) || M->Lake[C] < 100.f) { continue; }
			const int32 R = M->DownOf(C);
			if (M->Lake[R] >= 100.f || !M->IsRiver(R)) { continue; }
			const double Wd = WidthOf(M->DischargeM3s(C)), Lc = ReachOf(C), Lr = ReachOf(R);
			double T0 = 0.0;
			for (int32 k = 0; k <= 100; ++k) { if (M->LakeMaskAt(M->RiverPoint(C, k / 100.0)) <= 0.6) { T0 = k / 100.0; break; } }
			// (Where its water gives out along its course, at 128ths: a lake let down to its lip ends on land at its level there.
			// One standing 10 m and more over the land there stands over a dam: the lake's own fault, counted apart.)
			double At = -1.0, Least = 1.0e30;
			for (int32 k = 0; k <= 128; ++k)
			{
				const FVector D = M->RiverPoint(C, k / 128.0);
				if (M->LakeMaskAt(D) > FLandModel::LakeEdge) { continue; }
				const double Hd = FMath::Max(TopAt(Dry, D), 0.0);
				if (At < 0.0) { At = Hd; }
				Least = FMath::Min(Least, Hd);
			}
			const bool bBelow = At >= 0.0 && At < M->Surface[C] - 1.0e3 && LakeBelow(*M, C, At);
			const bool bPerched = !bBelow && At >= 0.0 && At < M->Surface[C] - 1.0e3;
			HeldBelow += bBelow ? 1 : 0;
			if (bBelow) { continue; }
			// (And one falling past its lip, the land under its level 10 m and more on to the cell it spills to, or 1 in 20 and
			// more from that cell, down rapids or over a fall: its outflow past its water, or the first eighth of the spill's
			// reach, counted apart; all the rest of it as any outlet's.)
			const bool bLipFall = !bPerched && Least < M->Surface[C] - 1.0e3;
			const bool bFalls = !bPerched && (bLipFall || PieceFall(R, false) > 0.05);
			(bPerched ? Perched : (bFalls ? Falls : Outlets)) += 1;
			int32 Found = 0; double Here = 0.0;
			for (const double Off : { 0.0, -1.0, 1.0 })
			{
				FStepLine Ln;
				auto Tally = [&]()
				{
					double Spare = 0.0;
					Found += Ln.Count(2.0e3, Here, 0);
					FallSteps += Ln.Count(2.0e3, Spare, 1);
					PerchedSteps += Ln.Count(2.0e3, Spare, 2);
					Ln.Reset();
				};
				for (int32 Part = 0; Part < 2; ++Part)
				{
					const int32 Rc = Part == 0 ? C : R;
					const double Ta = Part == 0 ? T0 : 0.0, Tb = Part == 0 ? 1.0 : 0.25, Lr2 = Part == 0 ? Lc : Lr;
					const int32 Count = FMath::Max(FMath::CeilToInt32((Tb - Ta) * Lr2 / 2.0e3), 1);
					if (Off != 0.0 && Part == 1) { Tally(); }
					for (int32 k = 0; k <= Count; ++k)
					{
						const double T = Ta + (Tb - Ta) * k / Count;
						const FVector Pt = M->RiverPoint(Rc, T);
						const FVector Wy = T < 0.99 ? Across(Pt, M->RiverPoint(Rc, T + 0.01)) : Across(M->RiverPoint(Rc, T - 0.01), Pt);
						const FVector D = (Pt + Wy * (Off * Wd / P.RadiusCm)).GetSafeNormal();
						double Tf = 0.0, Span = 0.0;
						const bool bAtFall = FallAbout(Rc, Tf, Span) && FMath::Abs(T - Tf) <= Span;
						Ln.Add(TopAt(Wet, D), TopAt(Dry, D), bPerched ? 2 : ((bFalls && ((Part == 0 && bLipFall) || (Part == 1 && T <= 0.125))) || bAtFall ? 1 : 0));
					}
				}
				Tally();
			}
			OutSteps += Found; Worst = FMath::Max(Worst, Here);
			Place(TEXT("a step out of a lake"), R, M->RiverPoint(R, 0.0), Found, Here);
			Place(TEXT("a lake 10 m and more over its outflow's land"), C, M->RiverPoint(C, 1.0), bPerched ? 1 : 0, M->Surface[C] - At);
		}
		AddInfo(FString::Printf(TEXT("%d rivers out of lakes: %d steps the land without its water has not (the worst %.1f m); and %d falling past their lake's lip, or 1 in 20 and more from where it spills, with %d steps; and %d out of lakes standing 10 m and more over the land where their water gives out, with %d steps; and %d into a lake below, which holds them over that land"),
			Outlets, OutSteps, Worst / 100.0, Falls, FallSteps, Perched, PerchedSteps, HeldBelow));
		// (At most one in a hundred of them with a step: over eight worlds about one in 250 has, in this model's cells, and in
		// the cells before the ranges were read as they are drawn (Lab.Land.Worlds); whether this world's few places hold one
		// is chance; and none over 20 m.)
		TestTrue(TEXT("a river leaving its lake without a step, few lakes over their outflow's land, few steps where one falls"),
			Outlets > 20 && OutSteps <= Outlets / 100 && Worst <= 2.0e3 && Perched <= (Outlets + Perched + Falls) / 10 && FallSteps <= FMath::Max(Falls, 10));
	});

	// ---- mouths and inflows: along the last half of each reach into the sea, or into a lake, at 20 m, down its middle and a
	// width to each side: no step the land without its water has not (its level reaching the sea's at the coast, the lake's at
	// the shore). (Those where the river stands 100 m and more over the land without its water, held by a lake, are also
	// counted apart.) ----
	Aside([&]()
	{
		int32 Mouths = 0, Inflows = 0, MouthSteps = 0, InflowSteps = 0, Embanked = 0, FallIns = 0, FallInSteps = 0; double WorstMouth = 0.0, WorstInflow = 0.0;
		for (int64 Kc = 0; Kc < NC; ++Kc)
		{
			const int32 C = Scatter(Kc);
			if (!M->IsRiver(C) || M->Lake[C] >= 100.f) { continue; }
			const int32 R = M->DownOf(C);
			const bool bMouth = M->DownOf(R) < 0 && M->Surface[R] <= 0.f, bInflow = M->Lake[R] >= 100.f;
			if (!(bMouth && Mouths < 150 * More) && !(bInflow && Inflows < 150 * More)) { continue; }
			(bMouth ? Mouths : Inflows) += 1;
			const double ReachCm = FMath::Acos(FMath::Clamp(FVector::DotProduct(DirOf(C), DirOf(R)), -1.0, 1.0)) * P.RadiusCm;
			const int32 Num = FMath::CeilToInt32(0.5 * ReachCm / 2.0e3);
			const double Wd = WidthOf(M->DischargeM3s(C));
			double Tf = 0.0, Span = 0.0;
			const bool bFall = FallAbout(C, Tf, Span);
			FallIns += bFall ? 1 : 0;
			int32 Found = 0; double HereWorst = 0.0;
			for (const double Off : { 0.0, -1.0, 1.0 })
			{
				FStepLine Ln;
				bool bWasOver = false;
				for (int32 k = 0; k <= Num; ++k)
				{
					const double T = 0.5 + 0.5 * k / Num;
					const FVector Mid = M->RiverPoint(C, FMath::Min(T, 0.999));
					const FVector D = (Mid + Across(Mid, M->RiverPoint(C, FMath::Min(T + 0.01, 1.0))) * (Off * Wd / P.RadiusCm)).GetSafeNormal();
					const double Here = Top(SlonkTerrain::SampleStructure(Wet, D, 0.0)), HereDry = Top(SlonkTerrain::SampleStructure(Dry, D, 0.0));
					const bool bOver = Here - HereDry > 1.0e4;
					Ln.Add(Here, HereDry, bFall && FMath::Abs(T - Tf) <= Span ? 2 : (bOver && bWasOver ? 1 : 0));
					bWasOver = bOver;
				}
				double Spare = 0.0;
				FallInSteps += Ln.Count(2.0e3, Spare, 2);
				const int32 Over = Ln.Count(2.0e3, HereWorst, 1);
				Found += Ln.Count(2.0e3, HereWorst, 0) + Over;
				Embanked += Over;
			}
			(bMouth ? MouthSteps : InflowSteps) += Found;
			(bMouth ? WorstMouth : WorstInflow) = FMath::Max(bMouth ? WorstMouth : WorstInflow, HereWorst);
			Place(bMouth ? TEXT("a step at a river's mouth") : TEXT("a step into a lake"), C, M->RiverPoint(C, 0.9), Found, HereWorst);
		}
		AddInfo(FString::Printf(TEXT("%d mouths into the sea: %d steps the land without its water has not (the worst %.1f m over its own and the valley's slope); %d inflows into lakes: %d steps (the worst %.1f m), %d of the steps where the river stands 100 m and more over the land; %d of them falling on the way in, with %d steps at their falls"),
			Mouths, MouthSteps, WorstMouth / 100.0, Inflows, InflowSteps, WorstInflow / 100.0, Embanked, FallIns, FallInSteps));
		TestTrue(TEXT("a river meets the sea and a lake without a step"), Mouths > 20 && Inflows > 20 && MouthSteps == 0 && InflowSteps == 0);
	});

	// ---- deltas: where a river meets the sea, the land its sediment grew out into it (each mouth's shape): where it built,
	// land (or its own channels' water) over the sea, its plain a quarter metre and more over it, never raised a metre over
	// the plain at its apex (or a neighbour's reaching over it) where it stands over both the land without its water and the
	// same rivers without their deltas (a hill is left as it is); its channels' water on it; along an arc across it at half
	// its reach, at 1 km, no step the land without its water has not where it built (a river's valley in the hills beside
	// it is the land's); every shape's channels reaching the sea (where its river's course ends short of it, its channel
	// run on across the land); and walking down each one's first channel from where it takes its river on, its water across
	// it all the way (over its plain: not across land 5 m over its apex, where it is a valley cut down to the sea), with no
	// bank across it sheer (a metre and more in 10 m that the land without its water has not) ----
	Aside([&]()
	{
		TSharedRef<FLandModel, ESPMode::ThreadSafe> NoFan = MakeShared<FLandModel, ESPMode::ThreadSafe>(*M);
		// (Each river's course as it is, to its outlet; none of its shapes grown.)
		for (uint32& Rec : NoFan->MouthRecords) { Rec = 0; }
		for (int32& Sh : NoFan->MouthShapes) { Sh = -1; }
		NoFan->UpdateWater();
		FPlanetTerrainParams Unbuilt = P; Unbuilt.Land = NoFan;
		TArray<double> FanReach;
		int32 Outlets = 0, Blocked = 0, FrontSteps = 0, FrontSteep = 0, FrontCliffs = 0;
		double WorstFront = 0.0;
		int32 NDeltas = 0, NRuns = 0, NoSea = 0, FanSamples = 0, Drowned = 0, Raised = 0, AtSea = 0, ChannelSamples = 0, OnChannels = 0, Arcs = 0, ArcSteps = 0, Walked = 0, WalkSteps = 0, Gaps = 0, Sheer = 0;
		double WorstSheer = 0.0, WorstArc = 0.0, WorstRaise = 0.0;
		int32 Seen = 0;
		for (int32 i = 0; i < M->MouthCells.Num(); ++i)
		{
			FLandDeltaShape Sh;
			if (!M->DeltaShape(i, Sh)) { continue; }
			++Seen;
			bool bSea = false;
			for (const FLandDeltaShape::FChannel& Ch : Sh.Channels) { bSea |= Ch.P.Num() > 1 && SlonkTerrain::SampleStructure(Dry, Sh.Where(Ch.P.Last(), P.RadiusCm), 0.0).HeightCm < 0.0; }
			NoSea += bSea ? 0 : 1;
			if (Sh.ReachCm <= 0.0) { ++NRuns; }
			else
			{
				++NDeltas;
				FanReach.Add(Sh.ReachCm / 1.0e5);
				// (Where it built, well in from its shore: a dozen of its cells, spread over them.)
				TArray<int32> In;
				for (int32 k = 0; k < Sh.G * Sh.G; ++k) { if (Sh.Built[k] >= 0.99f && Sh.SdCm[k] >= Sh.CellCm) { In.Add(k); } }
				for (int32 n = 0; n < FMath::Min(In.Num(), 12); ++n)
				{
					const int32 k = In[(n * In.Num()) / FMath::Min(In.Num(), 12)];
					const FVector D = Sh.Where(FVector2D(-Sh.HalfCm + (k % Sh.G + 0.5) * Sh.CellCm, -Sh.HalfCm + (k / Sh.G + 0.5) * Sh.CellCm), P.RadiusCm);
					const FPlanetTerrainSample Sw = SlonkTerrain::SampleStructure(Wet, D, 0.0), Su = SlonkTerrain::SampleStructure(Unbuilt, D, 0.0);
					++FanSamples;
					// (Under the sea, or under any water that is no channel's: a plain the sea stands over, however shallow, is
					// drowned too.)
					Drowned += (Sw.HeightCm < -50.0 || Sw.bWater) && Sw.River < 0.02f ? 1 : 0;
					double Over = Sw.HeightCm - FMath::Max(FMath::Max(Su.HeightCm, SlonkTerrain::SampleStructure(Dry, D, 0.0).HeightCm), Sh.ApexCm);
					// (Where a neighbour's delta reaches over it too, the higher of their plains.)
					for (int32 i2 = 0; Over > 100.0 && i2 < M->MouthCells.Num(); ++i2)
					{
						FLandDeltaShape S2;
						if (i2 == i || !M->DeltaShape(i2, S2) || S2.ReachCm <= 0.0) { continue; }
						const FVector2D L2 = S2.Local(D, P.RadiusCm);
						if (FMath::Abs(L2.X) <= S2.HalfCm && FMath::Abs(L2.Y) <= S2.HalfCm && FVector::DotProduct(D, S2.O) > 0.0 && S2.BuiltAt(L2) > 0.0) { Over = FMath::Min(Over, Sw.HeightCm - S2.ApexCm); }
					}
					Raised += Over > 100.0 ? 1 : 0;
					WorstRaise = FMath::Max(WorstRaise, Over);
					AtSea += !Sw.bWater && Sw.HeightCm < 25.0 ? 1 : 0;
				}
				// (Its channels' water, at their points over what it built.)
				for (const FLandDeltaShape::FChannel& Ch : Sh.Channels)
				{
					for (int32 q = 1; q < Ch.P.Num() - 1; ++q)
					{
						if (Sh.BuiltAt(Ch.P[q]) < 0.99 || Sh.SdAt(Ch.P[q]) < Sh.CellCm) { continue; }
						const FPlanetTerrainSample Sw = SlonkTerrain::SampleStructure(Wet, Sh.Where(Ch.P[q], P.RadiusCm), 0.0);
						++ChannelSamples;
						OnChannels += Sw.bWater && Sw.River > 0.3f ? 1 : 0;
					}
				}
				// (An arc across it at half its reach, 3 km of it about the way its river runs out, at 10 m: for one in twelve.)
				if (NDeltas % 12 == 0)
				{
					++Arcs;
					FStepLine Ln;
					const double Rr = 0.5 * Sh.ReachCm, Span = FMath::Min(3.0e5 / FMath::Max(Rr, 1.0), 2.0);
					const int32 Ns = FMath::Max(FMath::CeilToInt32(Span * Rr / 1.0e3), 4);
					for (int32 k = 0; k <= Ns; ++k)
					{
						const double Th = Span * (-0.5 + (double)k / Ns);
						const FVector2D L = FVector2D(FMath::Cos(Th), FMath::Sin(Th)) * Rr;
						const FVector D = Sh.Where(L, P.RadiusCm);
						// (Where it built: a river's valley in the hills beside it is the land's.)
						Ln.Add(Top(SlonkTerrain::SampleStructure(Wet, D, 0.0)), Top(SlonkTerrain::SampleStructure(Dry, D, 0.0)), Sh.BuiltAt(L) > 0.0 ? 0 : 1);
					}
					ArcSteps += Ln.Count(1.0e3, WorstArc, 0);
					// (Its front: out from half its reach on eight bearings to its reach and past where its front fades out (nine
// of its cells and a kilometre, or 3 km), at 50 m, the sea's floor
					// falling no more than 10 m in a step more than the floor without it does: its front meets the floor, not a
					// cliff over it.)
					for (int32 b = 0; b < 8; ++b)
					{
						const double Th = (b - 3.5) * 0.25;
						const FVector2D Way2(FMath::Cos(Th), FMath::Sin(Th));
						double PrevW = 0.0, PrevD = 0.0;
						bool bFirst = true;
						for (double R2 = 0.5 * Sh.ReachCm; R2 <= Sh.ReachCm + FMath::Max(3.0e5, 9.0 * Sh.CellCm + 1.0e5); R2 += 5.0e3)
						{
							const FVector D = Sh.Where(Way2 * R2, P.RadiusCm);
							const double Wg = SlonkTerrain::SampleStructure(Wet, D, 0.0).GroundCm, Dg = SlonkTerrain::SampleStructure(Dry, D, 0.0).GroundCm;
							if (!bFirst && Wg < 0.0)
							{
								++FrontSteps;
								const double Excess = FMath::Abs(Wg - PrevW) - FMath::Abs(Dg - PrevD);
								if (Excess > 1.0e3) { ++FrontSteep; }
								if (Excess > 2.5e3) { ++FrontCliffs; }
								WorstFront = FMath::Max(WorstFront, Excess);
							}
							PrevW = Wg; PrevD = Dg; bFirst = false;
						}
					}
				}
			}
			// (A walk, every 100 m, for two hundred of them scattered over the shapes: down its river's own course from five of
			// its cells above where its first channel takes it on, across where the cells it keeps end; on down that channel;
			// and down each of its arms.)
			if (Sh.Channels.Num() > 0 && Sh.Channels[0].bTrunk && Seen % FMath::Max(M->MouthCells.Num() / 400, 1) == 0 && Walked < 200)
			{
				++Walked;
				const int32 C = M->MouthCells[i];
				// (Across it at one place: its water there, and no sheer bank; false once out at the sea, its land given out.)
				auto CrossAt = [&](const FVector& Mid, const FVector& Cross, double Wd)
				{
					const int32 Na = FMath::Max(FMath::CeilToInt32(4.0 * Wd / 1.0e3), 2);
					bool bWater = false, bLand = false;
					double Prev = 0.0, PrevDry = 0.0;
					for (int32 a = -Na; a <= Na; ++a)
					{
						// (Across it, 10 m apart.)
						const FVector Da = (Mid + Cross * (double)a).GetSafeNormal();
						const FPlanetTerrainSample Sa = SlonkTerrain::SampleStructure(Wet, Da, 0.0);
						bWater |= Sa.bWater && Sa.River > 0.3f;
						bLand |= !Sa.bWater;
						const double Here = Top(Sa), HereDry = Top(SlonkTerrain::SampleStructure(Dry, Da, 0.0));
						const double Excess = FMath::Abs(Here - Prev) - FMath::Abs(HereDry - PrevDry);
						if (a > -Na && Excess > 100.0) { ++Sheer; WorstSheer = FMath::Max(WorstSheer, Excess); }
						Prev = Here; PrevDry = HereDry;
					}
					if (!bLand) { return false; }
					++WalkSteps;
					Gaps += bWater ? 0 : 1;
					return true;
				};
				// (Across land standing 5 m and more over its plain's apex, a river's valley cut down to the sea, not its delta:
				// passed over.)
				auto High = [&](const FVector& Mid) { return Top(SlonkTerrain::SampleStructure(Dry, Mid, 0.0)) > Sh.ApexCm + 500.0; };
				{
					const double Ts = M->TrunkT(C, M->MouthRecords[i]), Reach = FMath::Max(ReachOf(C), 1.0);
					const double Wd = WidthOf(M->DischargeM3s(C));
					for (double Tw = FMath::Max(Ts - 5.0 * Sh.CellCm / Reach, 0.0); Tw < Ts; Tw += 1.0e4 / Reach)
					{
						const FVector Mid = M->RiverPoint(C, Tw);
						FVector Way = M->RiverPoint(C, FMath::Min(Tw + 0.002, 1.0)) - M->RiverPoint(C, FMath::Max(Tw - 0.002, 0.0));
						Way = (Way - Mid * FVector::DotProduct(Way, Mid)).GetSafeNormal(1.0e-30);
						if (High(Mid) || Way.IsNearlyZero()) { continue; }
						if (!CrossAt(Mid, FVector::CrossProduct(Mid, Way).GetSafeNormal() * (1.0e3 / P.RadiusCm), Wd)) { break; }
					}
				}
				for (const FLandDeltaShape::FChannel& Ch : Sh.Channels)
				{
					const double Wd = FMath::Max(0.5 * (Ch.W0 + Ch.W1), 1.0e3);
					bool bOut = false;
					// (Its outlet: along its curve from its last point on its shape's land to its end, every 20 m, and on the way
					// it ends out to 2 km, the sea before any dry land (40 m of it) that is no channel's water: no strip of what it
					// or a neighbour built between it and the sea.)
					// (Not where it parts: an end another channel begins at is no outlet, the water running on down that one.)
					bool bParts = false;
					for (const FLandDeltaShape::FChannel& Other : Sh.Channels) { bParts |= &Other != &Ch && Other.P.Num() > 1 && (Other.P[1] - Ch.P.Last()).Size() < 100.0; }
					// (And only one its shape has run out to the sea: one ending on the land, a river run on that does not reach it,
					// is counted with those.)
					if (Ch.P.Num() >= 3 && !bParts && Sh.SdAt(Ch.P.Last()) < 0.0)
					{
						++Outlets;
						// (Its curve as WaterAt reads it: through its points from the second, each span a Catmull-Rom.)
						const int32 Np = Ch.P.Num();
						auto CurveAt = [&](int32 q, double t)
						{
							const FVector2D A = Ch.P[q - 1], B = Ch.P[q], Cc = Ch.P[q + 1], Dd = q + 2 < Np ? Ch.P[q + 2] : Ch.P[q + 1] * 2.0 - Ch.P[q];
							return 0.5 * (B * 2.0 + (Cc - A) * t + (A * 2.0 - B * 5.0 + Cc * 4.0 - Dd) * (t * t) + (B * 3.0 - A - Cc * 3.0 + Dd) * (t * t * t));
						};
						TArray<FVector2D> Path;
						int32 Q0 = Np - 2;
						while (Q0 > 1 && Sh.SdAt(Ch.P[Q0]) < 0.0) { --Q0; }
						for (int32 q = Q0; q + 1 < Np; ++q)
						{
							const int32 Ns = FMath::Max(FMath::CeilToInt32((Ch.P[q + 1] - Ch.P[q]).Size() / 2.0e3), 1);
							for (int32 k = 0; k < Ns; ++k) { Path.Add(CurveAt(q, (double)k / Ns)); }
						}
						const FVector2D Way2 = (Ch.P.Last() - Ch.P[Np - 2]).GetSafeNormal();
						for (int32 k = 0; k <= 100; ++k) { Path.Add(Ch.P.Last() + Way2 * (k * 2.0e3)); }
						int32 DryRun = 0;
						for (const FVector2D& Pp : Path)
						{
							const FPlanetTerrainSample So = SlonkTerrain::SampleStructure(Wet, Sh.Where(Pp, P.RadiusCm), 0.0);
							// (The sea, or a pool: water that is no channel's, over the shape's own sea; its own channel's water, walked
							// on through.)
							if (So.bWater && So.River < 0.02f && So.HeightCm < 0.0 && Sh.SdAt(Pp) < 0.0) { break; }
							DryRun = So.bWater ? 0 : DryRun + 1;
							if (DryRun >= 2)
							{
								++Blocked;
								break;
							}
						}
					}
					for (int32 q = 1; q + 1 < Ch.P.Num() && !bOut; ++q)
					{
						const double Len = (Ch.P[q + 1] - Ch.P[q]).Size();
						for (double Dm = 0.0; Dm < Len; Dm += 1.0e4)
						{
							const FVector2D L = FMath::Lerp(Ch.P[q], Ch.P[q + 1], Dm / FMath::Max(Len, 1.0));
							const FVector Mid = Sh.Where(L, P.RadiusCm);
							const FVector2D Way2 = (Ch.P[q + 1] - Ch.P[q]).GetSafeNormal();
							const FVector Cross = Sh.Where(L + FVector2D(-Way2.Y, Way2.X) * 1.0e3, P.RadiusCm) - Mid;
							if (SlonkTerrain::SampleStructure(Wet, Mid, 0.0).HeightCm < -100.0 && Sh.SdAt(L) < 0.0) { bOut = true; break; }
							if (High(Mid)) { continue; }
							if (!CrossAt(Mid, Cross, Wd)) { bOut = true; break; }
						}
					}
				}
			}
		}
		FanReach.Sort();
		AddInfo(FString::Printf(TEXT("%d shapes at the rivers' mouths: %d deltas, reaching %.1f / %.1f / %.1f km at the median / 90th centile / most, and %d rivers run on across the land to the sea; %d whose channels reach no sea; where they built, %d of %d places under the sea, %d off the water under a quarter metre over it, %d raised a metre and more over their apex's plain (the most %.1f m); %d of %d points of their channels on water; %d arcs across them at half their reach (3 km of each at 10 m): %d steps the land without its water has not (the worst %.1f m); walking %d of them from their river's course on down their channels, %d of %d steps with no channel's water across, %d banks sheer (the most %.1f m in 10 m over the land's own)"),
			Seen, NDeltas, Pct(FanReach, 0.5), Pct(FanReach, 0.9), Pct(FanReach, 1.0), NRuns, NoSea, Drowned, FanSamples, AtSea, Raised, WorstRaise / 100.0, OnChannels, ChannelSamples, Arcs, ArcSteps, WorstArc / 100.0, Walked, Gaps, WalkSteps, Sheer, WorstSheer / 100.0));
		TestTrue(TEXT("rivers building deltas into the sea: land over it, never raised over their plain, no step across them, their channels on water"),
			NDeltas > 10 && Drowned <= FanSamples / 50 && AtSea <= FanSamples / 20 && Raised == 0 && ArcSteps <= Arcs / 20 && OnChannels >= ChannelSamples * 3 / 4);
		AddInfo(FString::Printf(TEXT("of %d of their channels' ends, %d with dry land between them and the sea; out across their fronts, of %d steps of 50 m, %d where the sea's floor falls 10 m and more more than it does without them and %d 25 m and more (the most %.1f m)"), Outlets, Blocked, FrontSteps, FrontSteep, FrontCliffs, WorstFront / 100.0));
		// (A steep delta's foreset falls a fifth to a half as far as it goes out; the steps here 25 m and more in 50 m over the
		// floor's own are where its front fades out over a deep sea, few; none a wall.)
		TestTrue(TEXT("each delta's front meeting the sea's floor, not a cliff over it"), FrontSteps > 1000 && FrontCliffs <= FrontSteps / 200 && WorstFront <= 7.0e3);
		// (The few still shut off from the sea run into a neighbour's delta, grown apart from their own, at their square's
		// edge: two deltas built into one bay.)
		TestTrue(TEXT("every river's shape at its mouth reaching the sea, its channels open to it"), Seen > 10 && NoSea <= Seen / 50 && Outlets > 100 && Blocked <= Outlets / 20);
		TestTrue(TEXT("a river building a delta runs on to the sea across it, its banks never sheer"), Walked > 20 && WalkSteps > 0 && Gaps <= WalkSteps / 10 && Sheer <= WalkSteps / 20);
	});

	// ---- estuaries: where a great river brings too little to build a delta, its last reaches widening to the sea: across
	// its funnel a fifth, three fifths and six fifths of its length up from the coast (on its mouth's reach, or the main
	// stem's above it), its water about as wide as the funnel there (four tenths to twice), down to the sea's level near
	// its mouth; and no bank across it sheer (a metre and more in 10 m that the land without its water has not) ----
	Aside([&]()
	{
		int32 NEst = 0, ELines = 0, ENarrow = 0, EWide = 0, EHigh = 0, ESheer = 0, ESteps = 0, ECut = 0;
		TArray<double> MouthKm;
		for (int32 i = 0; i < M->MouthCells.Num(); ++i)
		{
			const uint32 Rec = M->MouthRecords[i];
			if (((Rec >> 30) & 3) != 2) { continue; }
			++NEst;
			const double Lc = (Rec & 0xFF) * 2.5e4, Wm = ((Rec >> 16) & 0x3FFF) * 1.0e3, Tc = ((Rec >> 8) & 0xFF) / 255.0;
			MouthKm.Add(Wm / 1.0e5);
			// (Its funnel fading out, at three of its lengths, within its mouth's reach and the main stem's above it, the
			// reaches that read it: else it would stop short where the next reach up begins.)
			{
				auto ChordOf = [&](int32 X) { return FMath::Acos(FMath::Clamp(FVector::DotProduct(M->RiverPoint(X, 0.0), M->RiverPoint(X, 1.0)), -1.0, 1.0)) * P.RadiusCm; };
				const int32 C0 = M->MouthCells[i], Up0 = M->UpOf(C0);
				const bool bUp0 = Up0 >= 0 && M->IsRiver(Up0) && M->Lake[Up0] < 100.f && M->DownOf(Up0) == C0;
				ECut += 3.0 * Lc > Tc * ChordOf(C0) + (bUp0 ? ChordOf(Up0) : 0.0) + 3.0 * 2.5e4 ? 1 : 0;
			}
			if (NEst % 4 != 0 || ELines >= 600) { continue; }
			const int32 C = M->MouthCells[i], Up = M->UpOf(C);
			const double Wr = WidthOf(M->DischargeM3s(C)), Lr = ReachOf(C);
			for (const double F : { 0.2, 0.6, 1.2 })
			{
				// (Where up its course: on its mouth's reach while it reaches that far, else on the main stem's above.)
				const double U = F * Lc;
				FVector Mid;
				FVector Way;
				if (U <= Tc * Lr) { const double T = Tc - U / Lr; Mid = M->RiverPoint(C, T); Way = M->RiverPoint(C, FMath::Min(T + 0.01, 1.0)) - M->RiverPoint(C, FMath::Max(T - 0.01, 0.0)); }
				else if (Up >= 0 && M->IsRiver(Up) && M->Lake[Up] < 100.f)
				{
					const double T = 1.0 - (U - Tc * Lr) / FMath::Max(ReachOf(Up), 1.0);
					if (T < 0.05) { continue; }
					Mid = M->RiverPoint(Up, T); Way = M->RiverPoint(Up, FMath::Min(T + 0.01, 1.0)) - M->RiverPoint(Up, FMath::Max(T - 0.01, 0.0));
				}
				else { continue; }
				Way = (Way - Mid * FVector::DotProduct(Way, Mid)).GetSafeNormal(1.0e-30);
				if (Way.IsNearlyZero() || SlonkTerrain::SampleStructure(Dry, Mid, 0.0).HeightCm > 3.0e3) { continue; }
				const FVector Cross = FVector::CrossProduct(Mid, Way).GetSafeNormal();
				const double Wf = Wr + FMath::Max(Wm - Wr, 0.0) * FMath::Exp(-F);
				++ELines;
				// (Across it at 10 m, twice the funnel's width each way.)
				const int32 Na = FMath::Min(FMath::CeilToInt32(2.0 * Wf / 1.0e3), 2000);
				int32 WetRun = 0;
				double Prev = 0.0, PrevDry = 0.0, MidLevel = 0.0;
				for (int32 a = -Na; a <= Na; ++a)
				{
					const FVector Da = (Mid + Cross * (a * 1.0e3 / P.RadiusCm)).GetSafeNormal();
					const FPlanetTerrainSample Sa = SlonkTerrain::SampleStructure(Wet, Da, 0.0);
					WetRun += Sa.bWater ? 1 : 0;
					if (a == 0) { MidLevel = Sa.bWater ? Sa.WaterCm : 1.0e9; }
					const double Here = Top(Sa), HereDry = Top(SlonkTerrain::SampleStructure(Dry, Da, 0.0));
					if (a > -Na) { ++ESteps; ESheer += FMath::Abs(Here - Prev) - FMath::Abs(HereDry - PrevDry) > 100.0 ? 1 : 0; }
					Prev = Here; PrevDry = HereDry;
				}
				const double WetCm = WetRun * 1.0e3;
				ENarrow += WetCm < 0.4 * Wf ? 1 : 0;
				EWide += WetCm > 2.0 * Wf + 2.0e4 ? 1 : 0;
				EHigh += F < 1.0 && FMath::Abs(MidLevel) > 150.0 ? 1 : 0;
			}
		}
		MouthKm.Sort();
		AddInfo(FString::Printf(TEXT("%d estuaries, their mouths %.1f / %.1f / %.1f km wide at the median / 90th centile / most; %d lines across their funnels: %d narrower than four tenths of the funnel, %d wider than twice it, %d near their mouths with their water off the sea's level by 1.5 m and more; %d of %d steps across them sheer; %d funnels reaching on past the reaches that read them"),
			NEst, Pct(MouthKm, 0.5), Pct(MouthKm, 0.9), Pct(MouthKm, 1.0), ELines, ENarrow, EWide, EHigh, ESheer, ESteps, ECut));
		TestTrue(TEXT("great rivers bringing little meeting the sea in estuaries, as wide as their funnels, at the sea's level, no bank sheer"),
			NEst > 50 && ELines > 50 && ENarrow <= ELines / 10 && EWide <= ELines / 10 && EHigh <= ELines / 20 && ESheer <= ESteps / 100 && ECut == 0);
	});

	// ---- far from any water, the land as the wear left it ----
	Aside([&]()
	{
		int32 Far = 0, Moved = 0;
		for (int32 i = 0; i < 4000; ++i)
		{
			const FVector D = LandTestDir(i, 4000);
			if (M->WaterNear[M->CellAt(D)] != 0) { continue; }
			++Far;
			const FPlanetTerrainSample A = SlonkTerrain::SampleStructure(Wet, D, 0.0), B = SlonkTerrain::SampleStructure(Dry, D, 0.0);
			Moved += A.HeightCm != B.HeightCm || A.bWater != B.bWater ? 1 : 0;
		}
		AddInfo(FString::Printf(TEXT("%d places far from any water: %d moved; a sample by a river %.1f us, the same without its water %.1f us"), Far, Moved, NearT * 1e6, FarT * 1e6));
		TestTrue(TEXT("the land far from any water as the wear left it"), Far > 500 && Moved == 0);
		// (Loose: a sample by a river is to cost a few array reads more, not many times as much.)
		TestTrue(TEXT("a sample by a river not many times the cost of one without"), NearT <= 3.0 * FarT);
	});

	// ---- the lakes' own levels against the land without its water: where its outflow leaves its water (the first place
	// along its course past it, at 128ths of its reach), how far the land there lies under its level (a lake let down to its
	// lip ends on land at its level there); and about its shore, where its water gives out beside land under its level (a
	// rim raised there to hold it: the rules' own, not the land's). Both against the lakes as the model's cells see them,
	// not let down ----
	Aside([&]()
	{
		// (The land without its water is the same under both: letting the lakes down changes no land.)
		auto Measure = [&](const FLandModel& L, TArray<double>& Sills, TArray<double>& Rims, TArray<double>* Free)
		{
			for (int32 C = 0; C < NC; ++C)
			{
				if (L.Lake[C] < 100.f) { continue; }
				const int32 R = L.DownOf(C);
				if (L.IsRiver(C) && R >= 0 && L.Lake[R] < 100.f)
				{
					double At = -1.0;
					for (int32 k = 0; k <= 128 && At < 0.0; ++k)
					{
						const FVector D = L.RiverPoint(C, k / 128.0);
						if (L.LakeMaskAt(D) <= FLandModel::LakeEdge) { At = FMath::Max(TopAt(Dry, D), 0.0); }
					}
					if (At >= 0.0)
					{
						Sills.Add((L.Surface[C] - At) / 100.0);
						if (Free && !LakeBelow(L, C, At)) { Free->Add((L.Surface[C] - At) / 100.0); }
					}
				}
			}
			// (Each point of its shore its water reaches, beside one it does not: the land at that one, without its water, under
			// its level by how much. Over the land's own shore it is not: the water gives out where the land rises over it.)
			constexpr int32 S = FLandModel::ShoreSub;
			TArray<int32> Shore;
			for (int32 X = 0; X < NC; ++X) { if (L.ShoreIndex(X) >= 0) { Shore.Add(X); } }
			TArray<TArray<double>> Each;
			Each.SetNum(Shore.Num());
			ParallelFor(Shore.Num(), [&](int32 i)
			{
				const int32 X = Shore[i], NN = N * N, F = X / NN, Rr = X - F * NN;
				for (int32 Pt = 0; Pt < S * S; ++Pt)
				{
					float Lv = 0.f;
					if (!L.ShoreWet(X, Pt, &Lv)) { continue; }
					const double Level = Lv;
					double Most = 0.0;
					for (int32 K = 0; K < 8; ++K)
					{
						const int32 Gx = (Rr % N) * S + Pt % S + FLandModel::NbDI[K], Gy = (Rr / N) * S + Pt / S + FLandModel::NbDJ[K];
						int32 Xn = -1, Si = 0, Sj = 0;
						L.ShorePoint(F, Gx, Gy, Xn, Si, Sj);
						if (L.ShoreWet(Xn, Sj * S + Si)) { continue; }
						const int32 NNn = N * N, Fn = Xn / NNn, Rn2 = Xn - Fn * NNn;
						const FVector D = SlonkTerrain::CubeDir(Fn, -1.0 + (Rn2 % N + (Si + 0.5) / S) * 2.0 / N, -1.0 + (Rn2 / N + (Sj + 0.5) / S) * 2.0 / N);
						const double Under = Level - FMath::Max(SlonkTerrain::SampleStructure(Dry, D, 0.0).HeightCm, 0.0);
						Most = FMath::Max(Most, Under);
					}
					if (Most > 0.0) { Each[i].Add(Most / 100.0); }
				}
			});
			for (int32 i = 0; i < Each.Num(); ++i)
			{
				Rims.Append(Each[i]);
				const double Most = Each[i].Num() > 0 ? FMath::Max(Each[i]) : 0.0;
				if (Free) { Place(TEXT("a lake's shore with land 10 m and more under it beside"), Shore[i], DirOf(Shore[i]), Most >= 10.0 ? 1 : 0, Most * 100.0); }
			}
		};
		TArray<double> Sills, Rims, Sills0, Rims0, FreeSills;
		Measure(*M, Sills, Rims, &FreeSills);
		if (Test) { Measure(*Unlowered, Sills0, Rims0, nullptr); }
		auto Count = [](const TArray<double>& V, double Over) { int32 n = 0; for (const double x : V) { n += x >= Over ? 1 : 0; } return n; };
		AddInfo(FString::Printf(TEXT("the lakes over the land: %d outflows leave their lake's water on land under its level by 10 / 100 / 300 m and more at %d / %d / %d (the most %.0f m), against %d / %d / %d of %d as the model's cells see them (of those not running into a lake below, %d / %d / %d of %d); at %d points of their shores beside land their water does not reach under their level, 10 / 100 / 300 m and more under it at %d / %d / %d (the most %.0f m), against %d / %d / %d of %d"),
			Sills.Num(), Count(Sills, 10.0), Count(Sills, 100.0), Count(Sills, 300.0), Pct(Sills, 1.0), Count(Sills0, 10.0), Count(Sills0, 100.0), Count(Sills0, 300.0), Sills0.Num(),
			Count(FreeSills, 10.0), Count(FreeSills, 100.0), Count(FreeSills, 300.0), FreeSills.Num(), Rims.Num(), Count(Rims, 10.0), Count(Rims, 100.0), Count(Rims, 300.0), Pct(Rims, 1.0), Count(Rims0, 10.0), Count(Rims0, 100.0), Count(Rims0, 300.0), Rims0.Num()));
		// (Worn as worlds of CellsFor's cells are, with no outlets worn faster: many over their lips as the model's cells see
		// them, few left. Worn faster (a lab's) or harder (from twice CellsFor's cells on, FErosionSettings::For, the game's
		// own), the wear lets lakes down to their lips itself and leaves few for the letting down: then against all the
		// outflows, a five hundredth, but those at least halved.)
		const FErosionSettings Base;
		const bool bLetsDown = (Worn.OutletWear > 1.f && Worn.OutletCells > 0) || Worn.Passes * Worn.Rate > 2.f * Base.Passes * Base.Rate;
		const int32 Few = bLetsDown ? FMath::Max(Sills.Num() / 500, 1) : 0;
		TestTrue(TEXT("the lakes let down to the land's own lips: few outflows leaving their lake's water over land well under it"),
			Sills0.Num() > 1000 && Count(Sills0, 100.0) > (bLetsDown ? 2 * FMath::Max(Count(Sills, 100.0), 1) - 1 : 100) && Count(FreeSills, 100.0) <= FMath::Max(Count(Sills0, 100.0) / 20, Few)
			&& Count(FreeSills, 300.0) <= FMath::Max(1, Count(Sills0, 300.0) / 20) && Count(Sills, 100.0) <= FMath::Max(Count(Sills0, 100.0) / 4, Few) && Water1 < Water0 && LakeCells1 > LakeCells0 * 4 / 5);
		TestTrue(TEXT("few lakes' waters giving out over land far under them"), Count(Rims, 100.0) <= FMath::Min(200, Count(Rims0, 100.0) / 4));
	});
	// ---- the lakes' shores in the ranges: two lines of 3 km, 20 m a step, over the cells their water reaches there: no cliff
	// the gullies cut (the land with them no higher than without at either end) where the land, with them or without them,
	// comes down past the level of a lake within a step of its shore's points (FLandModel::LakeNearAt) that the land without
	// them has not (reported out to two steps, where they come back in: a gully's wall there crossing a lake's level
	// kilometres off; and where their ridges stand up through the level, the land's own islands and headlands); and how much
	// dry land beside a lake (within a step, off its water) they bring under its level from over it (reported) ----
	Aside([&]()
	{
		// (Wet's land is without the gullies: theirs is drawn with them.)
		const FPlanetTerrainParams& Plain = Wet;
		FPlanetTerrainParams Gullied = Wet;
		Gullied.bSmallValleys = true;
		TArray<int32> Shore;
		for (int64 K = 0; K < NC && Shore.Num() < 6000; ++K) { const int32 X = Scatter(K); if (M->ShoreIndex(X) >= 0 && SlonkTerrain::SampleStructure(Dry, DirOf(X), 0.0).Mountain > 0.05f) { Shore.Add(X); } }
		TArray<double> Worst;
		TArray<int32> Cliffs, Pits, Off, Raised, Crossed;
		Worst.SetNumZeroed(Shore.Num()); Cliffs.SetNumZeroed(Shore.Num()); Pits.SetNumZeroed(Shore.Num()); Off.SetNumZeroed(Shore.Num()); Raised.SetNumZeroed(Shore.Num()); Crossed.SetNumZeroed(Shore.Num());
		ParallelFor(Shore.Num(), [&](int32 i)
		{
			const FVector Mid = DirOf(Shore[i]), E1 = FVector::CrossProduct(FMath::Abs(Mid.Z) < 0.9 ? FVector::ZAxisVector : FVector::XAxisVector, Mid).GetSafeNormal(), E2 = FVector::CrossProduct(Mid, E1);
			for (const FVector& Way : { E1, E2 })
			{
				double Was = 0.0, WasPlain = 0.0;
				for (int32 j = -75; j <= 75; ++j)
				{
					const FVector D = (Mid + Way * (j * 2000.0 / P.RadiusCm)).GetSafeNormal();
					double Lv = 0.0;
					const double Near = M->LakeNearAt(D, Lv);
					const double H = SlonkTerrain::SampleStructure(Gullied, D, 0.0).HeightCm, Hp = SlonkTerrain::SampleStructure(Plain, D, 0.0).HeightCm;
					Pits[i] += Near >= 1.0 && M->LakeMaskAt(D) <= FLandModel::LakeEdge && Hp > Lv + 100.0 && H < Lv - 500.0 ? 1 : 0;
					if (j > -75 && Near >= 0.5 && ((H - Lv) * (Was - Lv) <= 0.0 || (Hp - Lv) * (WasPlain - Lv) <= 0.0))
					{
						const double Over = FMath::Abs(H - Was) - FMath::Abs(Hp - WasPlain);
						const bool bCut = H <= Hp + 100.0 && Was <= WasPlain + 100.0;
						Crossed[i] += Near >= 1.0 && bCut && (Hp - H > 100.0 || WasPlain - Was > 100.0) ? 1 : 0;
						if (Near < 1.0) { Off[i] += Over > 2.0e3 ? 1 : 0; }
						else if (!bCut) { Raised[i] += Over > 2.0e3 ? 1 : 0; }
						else { Worst[i] = FMath::Max(Worst[i], Over); Cliffs[i] += Over > 2.0e3 ? 1 : 0; }
					}
					Was = H; WasPlain = Hp;
				}
			}
		});
		int32 Found = 0, PitPts = 0, Further = 0, Ridges = 0, Crossings = 0; double Most = 0.0;
		for (int32 i = 0; i < Shore.Num(); ++i) { Found += Cliffs[i]; PitPts += Pits[i]; Further += Off[i]; Ridges += Raised[i]; Crossings += Crossed[i]; Most = FMath::Max(Most, Worst[i]); Place(TEXT("a cliff where a range comes down to a lake"), Shore[i], DirOf(Shore[i]), Cliffs[i], Worst[i]); }
		AddInfo(FString::Printf(TEXT("%d cells of lakes' shores in the ranges, %d crossings of a lake's level within a step of its shore's points where the gullies cut a metre and more: %d cliffs of 20 m and more in 20 m at a lake's level the gullies cut that the land without them has not within a step of its shore's points (the worst %.1f m), %d more out to two steps, %d where their ridges stand up through it; %d points of dry land beside a lake (of %d) the gullies bring 5 m and more under its level from over it"),
			Shore.Num(), Crossings, Found, Most / 100.0, Further, Ridges, PitPts, Shore.Num() * 302));
		// (Of crossings looked at where the gullies cut, not cells: most of a lake's cells are under its water, their lines far
		// from its shore. On the test's own world only: another may have few lakes in its ranges.)
		TestTrue(TEXT("no cliff where a range comes down to a lake"), Found == 0);
		if (Test) { TestTrue(TEXT("the check of cliffs where a range comes down to a lake looks at enough places the gullies cut"), Crossings >= LakeCliffCrossingsLeast); }
	});
	// ---- the lakes' shores on the land finer than their cells (reported): the cells their water reaches, their own and those
	// beside them, and the lakes the land holds no water in at all ----
	Aside([&]()
	{
		int32 Own = 0, Beside = 0, Lakes = 0, NoWater = 0;
		TArray<uint8> Seen;
		Seen.SetNumZeroed(NC);
		TArray<int32> Stack;
		for (int32 C = 0; C < NC; ++C)
		{
			const int32 R = M->ShoreIndex(C);
			if (R >= 0) { (M->Lake[C] >= 100.f ? Own : Beside) += 1; }
			if (Seen[C] || M->Lake[C] < 100.f) { continue; }
			++Lakes;
			bool bAny = false;
			Stack.Reset(); Stack.Add(C); Seen[C] = 1;
			while (Stack.Num() > 0)
			{
				const int32 X = Stack.Pop(EAllowShrinking::No);
				bAny |= M->ShoreIndex(X) >= 0;
				for (int32 K = 0; K < 8; ++K) { const int32 Nb = M->Neighbour(X, K); if (!Seen[Nb] && M->Lake[Nb] >= 100.f) { Seen[Nb] = 1; Stack.Add(Nb); } }
			}
			NoWater += bAny ? 0 : 1;
		}
		// (And where two lakes' waters meet, point by point, at levels a quarter metre and more apart: a step in the water.)
		int32 Meet = 0;
		constexpr int32 S = FLandModel::ShoreSub;
		for (int32 X = 0; X < NC; ++X)
		{
			if (M->ShoreIndex(X) < 0) { continue; }
			const int32 F = X / (N * N), Rr = X - F * N * N;
			for (int32 Pt = 0; Pt < S * S; ++Pt)
			{
				float Lx = 0.f;
				if (!M->ShoreWet(X, Pt, &Lx)) { continue; }
				for (int32 K = 0; K < 8; ++K)
				{
					int32 Xn = -1, Si = 0, Sj = 0;
					M->ShorePoint(F, (Rr % N) * S + Pt % S + FLandModel::NbDI[K], (Rr / N) * S + Pt / S + FLandModel::NbDJ[K], Xn, Si, Sj);
					float Ln = 0.f;
					if (M->ShoreWet(Xn, Sj * S + Si, &Ln) && Ln < Lx - 25.f) { ++Meet; break; }
				}
			}
		}
		AddInfo(FString::Printf(TEXT("the lakes' shores: %d cells of their own and %d beside them their water reaches (%d reached by two lakes' waters); %d of %d lakes with no water on the land finer than their cells; %d points where a lake's water meets a lower one's"), Own, Beside, M->ShoreMasks2.Num(), NoWater, Lakes, Meet));
		TestTrue(TEXT("the lakes' shores on the land finer than their cells"), Own > 1000 && Beside > 100 && NoWater <= Lakes / 20);
	});
	Aside.Wait();
	return true;
}

// The land's faults over several worlds at once, and how often each comes (a lab run, not the suite's: "Automation RunTests
// Lab.Land.Worlds"): Slonk.Land.Water's checks on the land tests' Earth by other seeds, at several times the places, for
// every way of wearing them asked for. One world says little: its few places pass or fail by what they happen to land on.
// Saved/LandLab/worlds.txt holds a line for each way: its name, then any of "worlds=0,1,2,0w" (seeds as world.txt's "seed=",
// "w" with an Earth's winds), "more=10" (times the test's places), and the wear's settings as world.txt has them. Written to
// Saved/LandLab/worlds/<name>.txt and .csv (for tools/land_worlds.py).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkLandWorldsLab, "Lab.Land.Worlds", SLONK_TEST_FLAGS)
bool FSlonkLandWorldsLab::RunTest(const FString& Parameters)
{
	using namespace SlonkLandTestHelpers;
	const FString Lab = FPaths::ProjectSavedDir() / TEXT("LandLab");
	TArray<FString> Lines;
	FFileHelper::LoadFileToStringArray(Lines, *(Lab / TEXT("worlds.txt")));
	if (Lines.Num() == 0) { Lines.Add(TEXT("default")); }
	// (The ranges' settings are the whole process's: an arm's own while it runs, put back after it.)
	const FMountainTune TuneWas = SlonkTerrain::GMountainTune;
	ON_SCOPE_EXIT { SlonkTerrain::GMountainTune = TuneWas; };
	const bool SheerWas = SlonkLand::GSheerFalls, PlainsWas = SlonkLand::GPlainsByRock, CliffsWas = SlonkLand::GFallCliffs;
	ON_SCOPE_EXIT { SlonkLand::GSheerFalls = SheerWas; SlonkLand::GPlainsByRock = PlainsWas; SlonkLand::GFallCliffs = CliffsWas; };
	for (const FString& Line : Lines)
	{
		TArray<FString> Words;
		Line.ParseIntoArrayWS(Words);
		if (Words.Num() == 0 || Words[0].StartsWith(TEXT("#"))) { continue; }
		const FString Name = Words[0];
		SlonkTerrain::GMountainTune = TuneWas;
		SlonkLand::GSheerFalls = SheerWas; SlonkLand::GPlainsByRock = PlainsWas; SlonkLand::GFallCliffs = CliffsWas;
		TArray<FString> Worlds = { TEXT("0"), TEXT("1"), TEXT("2"), TEXT("3"), TEXT("4"), TEXT("5"), TEXT("0w"), TEXT("1w") };
		int32 More = 10, FaceN = SlonkLand::GameCells;
		// (The cells first: they say how the rest are worn but where the line does.)
		for (const FString& Word : Words) { if (Word.StartsWith(TEXT("n="))) { FaceN = FMath::Clamp(FCString::Atoi(*Word.Mid(2)), 64, 1024); } }
		FErosionSettings Wear = FErosionSettings::For(FaceN);
		bool bRoutes = false;
		double Canyons = -1.0, Mountains = -1.0;
		for (int32 i = 1; i < Words.Num(); ++i)
		{
			FString K, V;
			if (!Words[i].Split(TEXT("="), &K, &V)) { AddError(FString::Printf(TEXT("%s: \"%s\" is no setting"), *Name, *Words[i])); return false; }
			if (K == TEXT("worlds")) { V.ParseIntoArray(Worlds, TEXT(",")); }
			else if (K == TEXT("more")) { More = FMath::Max(FCString::Atoi(*V), 1); }
			else if (K == TEXT("passes")) { Wear.Passes = FCString::Atoi(*V); }
			else if (K == TEXT("rate")) { Wear.Rate = FCString::Atof(*V); }
			else if (K == TEXT("creep")) { Wear.Creep = FCString::Atof(*V); }
			else if (K == TEXT("outlet")) { Wear.OutletWear = FCString::Atof(*V); }
			else if (K == TEXT("outcells")) { Wear.OutletCells = FCString::Atoi(*V); }
			else if (K == TEXT("beds")) { Wear.bLakeBeds = FCString::Atoi(*V) != 0; }
			else if (K == TEXT("hold")) { Wear.bHoldHigherLakes = FCString::Atoi(*V) != 0; }
			else if (K == TEXT("closedlip")) { Wear.bClosedUnderFineLips = FCString::Atoi(*V) != 0; }
			else if (K == TEXT("gorges")) { Wear.bGorges = FCString::Atoi(*V) != 0; }
			else if (K == TEXT("pools")) { Wear.bFallPools = FCString::Atoi(*V) != 0; }
			else if (K == TEXT("cut")) { Wear.MaxCut = FCString::Atof(*V); }
			else if (K == TEXT("start")) { Wear.ChannelStart = FCString::Atof(*V); }
			else if (K == TEXT("canyons")) { Canyons = FCString::Atod(*V); }
			else if (K == TEXT("mountains")) { Mountains = FCString::Atod(*V); }
			else if (K == TEXT("n")) {}
			else if (K == TEXT("routes")) { bRoutes = FCString::Atoi(*V) != 0; }
			else if (K == TEXT("mfloor")) { SlonkTerrain::GMountainTune.Floor = FCString::Atof(*V); }
			else if (K == TEXT("mfirst")) { SlonkTerrain::GMountainTune.First = FCString::Atof(*V); }
			else if (K == TEXT("widen")) { SlonkTerrain::GMountainTune.Widen = FCString::Atof(*V); }
			else if (K == TEXT("sheer")) { SlonkLand::GSheerFalls = FCString::Atoi(*V) != 0; }
			else if (K == TEXT("plains")) { SlonkLand::GPlainsByRock = FCString::Atoi(*V) != 0; }
			else if (K == TEXT("cliffs")) { SlonkLand::GFallCliffs = FCString::Atoi(*V) != 0; }
			else if (K == TEXT("wideocts")) { SlonkTerrain::GMountainTune.WideOctaves = FCString::Atoi(*V); }
			else { AddError(FString::Printf(TEXT("%s: \"%s\" is no setting"), *Name, *Words[i])); return false; }
		}
		const double T0 = FPlatformTime::Seconds();
		TArray<TUniquePtr<FLandWaterCheck>> Checks;
		for (int32 w = 0; w < Worlds.Num(); ++w) { Checks.Add(MakeUnique<FLandWaterCheck>()); }
		TArray<TFuture<void>> Running;
		for (int32 w = 0; w < Worlds.Num(); ++w)
		{
			// (A world named d<seed> is the land tests' desert, with its closed basins and pans.)
			const bool bDesert = Worlds[w].StartsWith(TEXT("d"));
			FPlanetTerrainParams P = bDesert ? LandTestKind(EPlanetArchetype::Desert) : LandTestEarth();
			P.Solvent = (uint8)ESolvent::Water;
			const double Sd = FCString::Atod(*Worlds[w].Mid(bDesert ? 1 : 0));
			P.Seed = FVector(3.1 + Sd, 7.7 - 0.37 * Sd, 1.3 + 0.61 * Sd);
			if (Canyons >= 0.0) { P.Canyons = (float)Canyons; }
			if (Mountains >= 0.0) { P.Mountains = (float)Mountains; }
			if (Worlds[w].EndsWith(TEXT("w"))) { P.WindCells = 3; P.WindSense = 1.f; P.bRainWinds = true; }
			Checks[w]->More = More; Checks[w]->FaceN = FaceN; Checks[w]->bRoutesOnly = bRoutes;
			Running.Add(AsyncThread([&Checks, w, P, Wear]() { Checks[w]->Run(P, Wear); }, 32 * 1024 * 1024));
		}
		for (TFuture<void>& R : Running) { R.Wait(); }
		// Each kind of fault: how many of the places looked at have it, by world, and the worst.
		TArray<FString> Kinds;
		for (const TUniquePtr<FLandWaterCheck>& C : Checks) { for (const FLandWaterCheck::FKind& K : C->Kinds) { Kinds.AddUnique(K.What); } }
		Kinds.Sort();
		FString Csv = TEXT("world,fault,places,at fault,steps,worst m,cell,x,y,z,deep places,deep at fault\n"), Card = FString::Printf(TEXT("%s: %s\n%d times the test's places; %.0f s\n\n"), *Name, *Line, More, FPlatformTime::Seconds() - T0);
		for (const FString& What : Kinds)
		{
			int32 Places = 0, Bad = 0; FString By; const FLandWaterCheck::FKind* Worst = nullptr; int32 WorstWorld = 0;
			for (int32 w = 0; w < Worlds.Num(); ++w)
			{
				const FLandWaterCheck::FKind* K = Checks[w]->Kinds.FindByPredicate([&What](const FLandWaterCheck::FKind& k) { return k.What == What; });
				By += FString::Printf(TEXT(" %s:%d"), *Worlds[w], K ? K->Bad : 0);
				if (!K) { continue; }
				Places += K->Places; Bad += K->Bad;
				if (K->Bad > 0 && (!Worst || K->WorstCm > Worst->WorstCm)) { Worst = K; WorstWorld = w; }
				Csv += FString::Printf(TEXT("%s,\"%s\",%d,%d,%d,%.2f,%d,%.6f,%.6f,%.6f,%d,%d\n"), *Worlds[w], *What, K->Places, K->Bad, K->Steps, K->WorstCm / 100.0, K->Cell, K->At.X, K->At.Y, K->At.Z, K->DeepPlaces, K->DeepBad);
			}
			Card += FString::Printf(TEXT("%-60s %6d of %8d (%.3f%%)%s%s\n"), *What, Bad, Places, 100.0 * Bad / FMath::Max(Places, 1), *By,
				Worst ? *FString::Printf(TEXT("; the worst %.1f, world %s cell %d dir:%.6f,%.6f,%.6f"), Worst->WorstCm / 100.0, *Worlds[WorstWorld], Worst->Cell, Worst->At.X, Worst->At.Y, Worst->At.Z) : TEXT(""));
		}
		for (int32 w = 0; w < Worlds.Num(); ++w)
		{
			Card += FString::Printf(TEXT("\nworld %s: %d of the test's checks would fail%s\n"), *Worlds[w], Checks[w]->Failed.Num(), More > 1 ? TEXT(" (some hold a count a test's few places keep to)") : TEXT(""));
			for (const FString& F : Checks[w]->Failed) { Card += TEXT("  - ") + F + TEXT("\n"); }
			for (const FString& I : Checks[w]->Infos) { Card += TEXT("    ") + I + TEXT("\n"); }
		}
		FFileHelper::SaveStringToFile(Card, *(Lab / TEXT("worlds") / Name + TEXT(".txt")));
		FFileHelper::SaveStringToFile(Csv, *(Lab / TEXT("worlds") / Name + TEXT(".csv")));
		AddInfo(FString::Printf(TEXT("%s: %d worlds in %.0f s"), *Name, Worlds.Num(), FPlatformTime::Seconds() - T0));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkLandWaterSkipTest, "Slonk.Land.WaterSkip", SLONK_TEST_FLAGS)
bool FSlonkLandWaterSkipTest::RunTest(const FString& Parameters)
{
	// FLandModel::WaterAt passes over a river's reach whose course lies further off than its valley could reach before it
	// finds the nearest point of the course (the most of a reach's cost), by a bound on how far the course strays from its
	// chord: the water it gives is the same, field for field and bit for bit, as when it found the point first and passed
	// the reach over then. About every river cell of the land tests' Earth (over it and out to a cell and a half about it,
	// at three levels of detail) and over the whole world.
	using namespace SlonkLandTestHelpers;
	FPlanetTerrainParams P0 = LandTestEarth(); P0.Solvent = (uint8)ESolvent::Water;
	const int32 N = 256, NN = N * N;
	TSharedRef<FLandModel, ESPMode::ThreadSafe> M = SlonkLand::Build(P0, N);
	SlonkLand::Erode(*M, P0);
	const double R = P0.RadiusCm, CellCm = R * UE_DOUBLE_PI / (2.0 * N);
	FRandomStream Rng(4242);
	TArray<FVector> Dirs;
	for (int32 C = 0; C < M->WaterNear.Num() && Dirs.Num() < 60000; ++C)
	{
		if (!M->IsRiver(C) || Rng.FRand() > 0.25f) { continue; }
		const FVector At = M->CellDir(C / NN, C % N, (C % NN) / N);
		const FVector E1 = FVector::CrossProduct(At, FMath::Abs(At.Z) < 0.9 ? FVector::ZAxisVector : FVector::XAxisVector).GetSafeNormal(), E2 = FVector::CrossProduct(At, E1);
		for (int32 k = 0; k < 6; ++k) { Dirs.Add((At + (E1 * Rng.FRandRange(-1.5, 1.5) + E2 * Rng.FRandRange(-1.5, 1.5)) * (CellCm / R)).GetSafeNormal()); }
	}
	for (int32 k = 0; k < 20000; ++k) { Dirs.Add(Rng.GetUnitVector()); }
	const double Asks[3] = { 300.0, 5000.0, 1.0e5 };
	struct FPair { FLandWater A, B; };
	TArray<FPair> Pairs;
	Pairs.SetNum(Dirs.Num() * 3);
	auto Read = [&](bool bSkip)
	{
		M->bSkipFarReaches = bSkip;
		ParallelFor(Dirs.Num(), [&](int32 i)
		{
			const double Ground = SlonkTerrain::SampleStructure(P0, Dirs[i], 2.0e4).HeightCm;
			for (int32 a = 0; a < 3; ++a) { (bSkip ? Pairs[3 * i + a].A : Pairs[3 * i + a].B) = M->WaterAt(Dirs[i], Asks[a], Ground); }
		});
	};
	const double T0 = FPlatformTime::Seconds();
	Read(true);
	const double T1 = FPlatformTime::Seconds();
	Read(false);
	const double T2 = FPlatformTime::Seconds();
	int32 Differ = 0, InRiver = 0;
	FString First;
	for (int32 i = 0; i < Pairs.Num(); ++i)
	{
		const FLandWater& A = Pairs[i].A; const FLandWater& B = Pairs[i].B;
		const bool bSame = A.GroundCm == B.GroundCm && A.bWater == B.bWater && A.LevelCm == B.LevelCm && A.River == B.River && A.Banks == B.Banks && A.Lake == B.Lake
			&& A.Fan == B.Fan && A.ShoreCm == B.ShoreCm && A.ShoreW == B.ShoreW && A.LowerCm == B.LowerCm && A.RimCm == B.RimCm && A.RiverS == B.RiverS && A.RiverStem == B.RiverStem
			&& A.bRiverOnly == B.bRiverOnly && A.Salt == B.Salt && A.WallCm == B.WallCm && A.WallAway == B.WallAway && A.EdgeCm == B.EdgeCm && A.EdgeWdCm == B.EdgeWdCm
			&& A.EdgeGentle == B.EdgeGentle && A.EstSalt == B.EstSalt && A.EstShelter == B.EstShelter && A.BasinNear == B.BasinNear && A.BasinLevelCm == B.BasinLevelCm
			&& A.FreshShore == B.FreshShore;
		InRiver += A.Banks > 0.f || A.River > 0.f ? 1 : 0;
		if (!bSame && Differ++ == 0) { First = FString::Printf(TEXT("dir %s at %.0f cm: ground %.3f / %.3f, banks %.4f / %.4f, river s %.4f / %.4f"), *Dirs[i / 3].ToString(), Asks[i % 3], A.GroundCm, B.GroundCm, A.Banks, B.Banks, A.RiverS, B.RiverS); }
	}
	AddInfo(FString::Printf(TEXT("%d reads (%d by a river's banks): %.2f s passing far reaches over first, %.2f s finding their nearest points first"), Pairs.Num(), InRiver, T1 - T0, T2 - T1));
	TestTrue(TEXT("reads by rivers to compare"), InRiver > 1000);
	TestEqual(FString::Printf(TEXT("the water the same either way (%s)"), *First), Differ, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkLandDetailTileLevelsTest, "Slonk.Land.DetailTileLevels", SLONK_TEST_FLAGS)
bool FSlonkLandDetailTileLevelsTest::RunTest(const FString& Parameters)
{
	// The land's fine tiles are read in full by every sample of one of the terrain's levels and those finer, and by none of the
	// next coarser one's, on a world of any size (FLandDetailTiles::FullUnderGap). A level's samples ask for twice its chunks'
	// cells, which span 1.41 times over a cube face, so the bounds must fall in the gap between two levels' asks: a level read
	// in part, by its chunks near a face's edges, made three times the tiles on arriving there. On an Earth the bounds are where
	// they were set, between the 20 km chunks and the 39 km ones.
	const int32 Steps = 64;
	for (const double Km : { 1500.0, 3389.5, 4500.0, 5100.0, 6371.0, 8000.0, 9500.0, 12000.0 })
	{
		FPlanetTerrainParams P;
		P.RadiusCm = Km * 1.0e5;
		const FLandDetailTiles T(P, Steps);
		const double Full = T.FullUnderCm(), None = T.NoneOverCm();
		int32 InPart = 0, FirstFull = -1;
		FString Line;
		for (int32 D = 2; D <= 20; ++D)
		{
			// (The chunks' cells as BuildChunk measures them, along a chunk's middle row from its first vertex, over the face: its
			// middle column and rows, and its edges.)
			const int64 Cells = (int64)1 << D;
			const double Du = 2.0 / ((double)Cells * Steps);
			double Lo = TNumericLimits<double>::Max(), Hi = 0.0;
			for (int32 a = 0; a <= 32; ++a)
			{
				for (int32 b = 0; b <= 32; ++b)
				{
					const int64 X = FMath::Min<int64>(Cells - 1, (int64)a * Cells / 32), Y = FMath::Min<int64>(Cells - 1, (int64)b * Cells / 32);
					const double U0 = -1.0 + 2.0 * X / Cells, Vm = -1.0 + 2.0 * (Y + 0.5) / Cells;
					const FVector A = SlonkTerrain::CubeDir(0, U0, Vm), B = SlonkTerrain::CubeDir(0, U0 + Du, Vm);
					const double Cell = FMath::Atan2(FVector::CrossProduct(A, B).Size(), FVector::DotProduct(A, B)) * P.RadiusCm;
					Lo = FMath::Min(Lo, Cell); Hi = FMath::Max(Hi, Cell);
				}
			}
			const double AskLo = 2.0 * Lo, AskHi = 2.0 * Hi;
			if (AskHi > Full && AskLo < None)
			{
				++InPart;
				Line += FString::Printf(TEXT(" depth %d asks %.0f to %.0f m;"), D, AskLo / 100.0, AskHi / 100.0);
			}
			if (FirstFull < 0 && AskHi <= Full) { FirstFull = D; }
		}
		AddInfo(FString::Printf(TEXT("a %.0f km world: in full under %.0f m (depth %d and finer), none past %.0f m"), Km, Full / 100.0, FirstFull, None / 100.0));
		TestEqual(FString::Printf(TEXT("a %.0f km world: no level read in part%s"), Km, *Line), InPart, 0);
		if (Km == 6371.0)
		{
			TestTrue(FString::Printf(TEXT("on an Earth, between the 20 km chunks and the 39 km ones (%.0f to %.0f m, depth %d)"), Full / 100.0, None / 100.0, FirstFull),
				FirstFull == 9 && FMath::Abs(Full - 6.2e4) < 500.0 && FMath::Abs(None - 8.5e4) < 500.0);
		}
	}
	return true;
}

#endif
