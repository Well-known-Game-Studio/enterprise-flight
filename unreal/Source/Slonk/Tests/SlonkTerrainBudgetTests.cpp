#include "Misc/AutomationTest.h"
#include "../TerrainBudget.h"
#include "../PlanetTerrain.h"
#include "HAL/IConsoleManager.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkTerrainBudgetTest, "Slonk.Terrain.Streaming.Budget",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FSlonkTerrainBudgetTest::RunTest(const FString& Parameters)
{
	using namespace SlonkTerrainBudget;
	TestEqual(TEXT("Camera tile comes first"), TileScore(0., 0.), 0.);
	TestTrue(TEXT("Prefer forward tiles"), TileScore(100., 10.) < TileScore(100., -10.));
	TestTrue(TEXT("Keep close rear tiles"), TileScore(100., -10.) < TileScore(400., 20.));
	TestTrue(TEXT("Limit speculation under pressure"), AheadRadiusCm(1., 0., 1) < AheadRadiusCm(1., 0., 4));
	TestTrue(TEXT("Prefetch farther during approach"), AheadRadiusCm(1., 5.e6, 4) > AheadRadiusCm(1., 0., 4));
	FState State;
	State.Observe(1.0, 7.e8, false, 0);
	auto Normal = Limits(State, 8, 6, 320, 2, true);
	TestEqual(TEXT("Normal workers"), Normal.Builds, 8);
	TestEqual(TEXT("Normal uploads"), Normal.Uploads, 6);
	State.Observe(1.1, 7.e8 - 5000, false, 1);
	auto Descent = Limits(State, 8, 6, 320, 2, true);
	TestTrue(TEXT("Reduce speculative work in descent"), Descent.Parked < 320 && Descent.TilePrefetch < 4);
	State.ObserveUploads(7.0, 2);
	State.Observe(1.2, 7.e8 - 5000, true, 8);
	auto Busy = Limits(State, 8, 6, 320, 2, true);
	TestTrue(TEXT("Throttle under pressure"), Busy.Builds < Descent.Builds && Busy.Parked < Descent.Parked);
	TestEqual(TEXT("Progress even with costly uploads"), Busy.Uploads, 1);
	auto Small = Limits(State, 1, 1, 0, 2, true);
	TestTrue(TEXT("Respect configured limits"), Small.Builds == 1 && Small.Uploads == 1 && Small.Parked == 0);
	auto Fixed = Limits(State, 8, 6, 320, 2, false);
	TestTrue(TEXT("Fixed budgets"), Fixed.Builds == 8 && Fixed.Uploads == 6 && Fixed.Parked == 320 && !Fixed.bTrim);
	State.Observe(3, 7.e8, false, 0);
	TestTrue(TEXT("Pressure has hysteresis"), Limits(State, 8, 6, 320, 2, true).bTrim);
	for (int32 I = 0; I < 24; ++I) { State.ObserveUploads(0.5, 4); }
	State.Observe(6, 7.e8, false, 0);
	auto Settled = Limits(State, 8, 6, 320, 2, true);
	TestTrue(TEXT("Settled budgets recover"), Settled.Builds == 8 && Settled.Uploads == 6 && Settled.Parked == 320);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkTerrainOutcropTest, "Slonk.Terrain.Streaming.Outcrops",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FSlonkTerrainOutcropTest::RunTest(const FString& Parameters)
{
	IConsoleVariable* Strength = IConsoleManager::Get().FindConsoleVariable(TEXT("slonk.Terrain.Outcrops"));
	if (!TestNotNull(TEXT("Outcrop control"), Strength)) { return false; }
	FPlanetTerrainParams P;
	P.Mountains = 1.f;
	P.SeaLevel = 0.18f;
	P.ReliefCm = 1.0e6;
	const float Original = Strength->GetFloat();
	constexpr int32 Count = 1024;
	TArray<double> OriginalHeights, OriginalModel, OriginalFar;
	auto Direction = [](int32 I)
	{
		const double Z = 1.0 - 2.0 * (I + 0.5) / Count;
		const double R = FMath::Sqrt(1.0 - Z * Z);
		return FVector(R * FMath::Cos(I * 2.39996323), R * FMath::Sin(I * 2.39996323), Z);
	};
	FPlanetTerrainParams Model = P;
	Model.bSmallValleys = false;
	Strength->SetWithCurrentPriority(0.f);
	for (int32 I = 0; I < Count; ++I)
	{
		const FVector D = Direction(I);
		OriginalHeights.Add(SlonkTerrain::SampleStructureHeightCm(P, D));
		OriginalModel.Add(SlonkTerrain::SampleStructureHeightCm(Model, D));
		OriginalFar.Add(SlonkTerrain::SampleStructureHeightCm(P, D, 200000.0));
	}
	Strength->SetWithCurrentPriority(1.f);
	int32 Changed = 0, Errors = 0;
	double Peak = 0;
	for (int32 I = 0; I < Count; ++I)
	{
		const FVector D = Direction(I);
		const FPlanetTerrainSample Sample = SlonkTerrain::SampleStructure(P, D);
		const double Delta = FMath::Abs(Sample.HeightCm - OriginalHeights[I]);
		if (Delta > 1.0) { ++Changed; }
		Peak = FMath::Max(Peak, Delta);
		if (!FMath::IsNearlyEqual(SlonkTerrain::SampleStructureHeightCm(P, D), Sample.HeightCm, 1.e-5) ||
			SlonkTerrain::SampleStructureHeightCm(Model, D) != OriginalModel[I] ||
			SlonkTerrain::SampleStructureHeightCm(P, D, 200000.0) != OriginalFar[I] ||
			((Sample.bWater || OriginalHeights[I] <= 60000.0) && Delta > 1.e-5)) { ++Errors; }
	}
	Strength->SetWithCurrentPriority(Original);
	AddInfo(FString::Printf(TEXT("Outcrops changed %d of %d samples, max %.2f m"), Changed, Count, Peak / 100));
	TestTrue(TEXT("Changes high mountain shapes"), Changed > 0 && Peak > 100);
	TestEqual(TEXT("Height queries agree, water, lowland, orbital and drainage samples preserved"), Errors, 0);
	return true;
}
#endif
