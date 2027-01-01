#include "../TerrainSurfaces.h"
#include "Misc/AutomationTest.h"
#include "../AlpineTerrain.h"
#include "../GlacierTransport.h"
#include "../CloudSampleBudget.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkAlpineTest, "Slonk.Terrain.Streaming.Alpine",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FSlonkAlpineTest::RunTest(const FString& Parameters)
{
	using namespace SlonkAlpine;
	TestEqual(TEXT("Dry mountains"), Strength(75000., 0.), 0.);
	TestEqual(TEXT("Wet lowlands"), Strength(5000., 1.), 0.);
	TestEqual(TEXT("Unchanged outside alpine band"), FallFactor(3., 0.), 1.);
	const FVector Point(1.7, -6.3, 5370.1), Seed(3.7, 4.5, 6.2);
	const double Belt = Resistance(Point, Seed, 0.1);
	TestTrue(TEXT("Continuous across grid boundaries"), FMath::Abs(Belt - Resistance(Point + FVector(0.00001, 0, 0), Seed, 0.1)) < 0.0001);
	TestTrue(TEXT("Different strata by seed"), FMath::Abs(Belt - Resistance(Point, Seed * 2, 0.1)) > 0.00001);
	for (int32 I = 0; I < 100; ++I)
	{
		const double Hard = Resistance(Point + FVector(I, 0, 0), Seed, 0.1);
		TestTrue(TEXT("Bounded uplift"), Hard >= -0.25 && Hard <= 0.87);
	}
	const double Wet = Strength(55000., 0.6);
	TestTrue(TEXT("A small spur stands above a tributary"), FallFactor(0.02, Wet) > 2.0 * FallFactor(0.5, Wet));
	TestEqual(TEXT("Lowlands keep their profile"), Exposure(12000., 3.e5, 80000., 0.6), 0.);
	TestEqual(TEXT("Valley floors keep the slope cap"), ScarpLimit(0.84, 0., 0.), 0.84);
	TestTrue(TEXT("Rock can stand above the debris angle"), ScarpLimit(0.84, Wet, -0.25) > 1.25);
	TestTrue(TEXT("Hard layers rise higher"), UpliftCm(80000., Wet, 0.6) > UpliftCm(80000., Wet, -0.25));
	TestEqual(TEXT("Relief is capped at extreme uplift"), UpliftCm(9.e5, Wet, 0.6), UpliftCm(1.25e5, Wet, 0.6));
	TestTrue(TEXT("Gentle main stem"), FallFactor(10., Wet) < 0.94);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkSnowTransportTest, "Slonk.Terrain.Streaming.SnowTransport",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FSlonkSnowTransportTest::RunTest(const FString& Parameters)
{
	using namespace SlonkAlpine;
	constexpr int32 Size = 32, Centre = 16;
	TArray<float> H, Snow;
	TArray<uint8> Land, Single, Joined;
	Land.Init(1, Size * Size);
	Snow.Init(0.f, Size * Size);
	for (int32 Y = 0; Y < Size; ++Y)
	{
		for (int32 X = 0; X < Size; ++X)
		{
			H.Add(500000.f + 4000.f * FMath::Abs(X - Centre) - 1200.f * Y);
		}
	}
	const int32 Head = Size * 6 + Centre;
	Snow[Head - 3] = 1.f;
	RouteSnow(Size, H, Land, Snow, Single);
	Snow[Head + 3] = 1.f;
	RouteSnow(Size, H, Land, Snow, Joined);
	const int32 Bed = Head + 6 * Size;
	TestTrue(TEXT("Tributaries reinforce each other"), Single[Bed] > 0 && Joined[Bed] > Single[Bed]);
	TestTrue(TEXT("No upstream gain"), Joined[Head - 2 * Size] == 0);
	TestTrue(TEXT("Finite travel"), Joined[Head + (FlowSteps + 2) * Size] == 0);
	for (int32 X = 0; X < Size; ++X) { Land[9 * Size + X] = 0; }
	RouteSnow(Size, H, Land, Snow, Joined);
	TestTrue(TEXT("No crossing a lake"), Joined[Bed] == 0);
	TestTrue(TEXT("Supplied ice reaches below the local terminus"),
		MovingIceCm(24000., 320000., 400000., 0.7, 1.) > MovingIceCm(24000., 320000., 400000., 0.7, 0.));
	TestEqual(TEXT("No ice on a divide"), MovingIceCm(-5., 500000., 400000., 1., 1.), 0.);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkCloudBudgetTest, "Slonk.Terrain.Streaming.CloudBudget",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FSlonkCloudBudgetTest::RunTest(const FString& Parameters)
{
	FCloudSampleBudget Budget;
	Budget.Update(0.f, 0.1f, 33.f);
	Budget.Update(9500.f, 9.5f, 33.f);
	TestEqual(TEXT("Invalid timings ignored"), Budget.AverageMs, 0.f);
	for (int32 I = 0; I < 25; ++I) { Budget.Update(50.f, 0.1f, 33.f); }
	TestEqual(TEXT("Stationary lower bound"), Budget.Samples(3.f, 0.f), 1.25f);
	TestEqual(TEXT("Motion protection"), Budget.Samples(7.f, 1.f), 3.5f);
	for (int32 I = 0; I < 30; ++I) { Budget.Update(140.f, 0.1f, 33.f); }
	TestEqual(TEXT("Steady view under pressure"), Budget.ViewSamples(3.f, 0.f, 0.f), 0.6f);
	TestEqual(TEXT("Motion retains history protection"), Budget.ViewSamples(7.f, 0.f, 1.f), Budget.Samples(7.f, 1.f));
	TestEqual(TEXT("Keep low authored counts"), Budget.ViewSamples(0.3f, 0.f, 0.f), 0.3f);
	TestEqual(TEXT("Sustained pressure"), Budget.Samples(3.f, 0.f), 1.f);
	TestTrue(TEXT("Retain extra samples during motion"), FMath::IsNearlyEqual(Budget.Samples(7.f, 1.f), 2.38f));
	TestEqual(TEXT("Respect lower authored count"), Budget.Samples(1.f, 0.f), 1.f);
	for (int32 I = 0; I < 70; ++I) { Budget.Update(15.f, 0.1f, 33.f); }
	TestEqual(TEXT("Quality recovers"), Budget.Samples(7.f, 1.f), 7.f);
	Budget.Update(140.f, 0.1f, 33.f);
	const float Prev = Budget.Scale;
	for (int32 I = 0; I < 20; ++I) { Budget.Update(33.f, 0.1f, 33.f); }
	TestTrue(TEXT("Hold inside dead band"), Budget.Scale < 1.f && Budget.Scale <= Prev);
	Budget.Update(60.f, 0.1f, 0.f);
	TestEqual(TEXT("Disabled uses authored quality"), Budget.Samples(3.f, 0.f), 3.f);
	return true;
}
#endif

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkSurfaceCoverageTest, "Slonk.Terrain.Streaming.SurfaceCoverage",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FSlonkSurfaceCoverageTest::RunTest(const FString& Parameters)
{
	using namespace SlonkSurface;
	FCoverage Land, Sea, Shelf;
	Land.Include(false, false, 0.);
	TestTrue(TEXT("Dry interior"), Land.Layer(200.) == ELayer::Dry);
	Land.Include(false, true, 0.);
	TestTrue(TEXT("Signed river keeps both layers"), Land.Layer(200.) == ELayer::Full);
	TestTrue(TEXT("Coarse river keeps analytic mask"), Land.Layer(250000.) == ELayer::Far);
	Sea.Include(true, false, 800.);
	TestTrue(TEXT("Open water"), Sea.Layer(200.) == ELayer::Water);
	Sea.Include(false, false, 0.);
	TestTrue(TEXT("Iceberg or shore"), Sea.Layer(200.) == ELayer::Full);
	Shelf.Include(true, false, 70.);
	TestTrue(TEXT("Shallows"), Shelf.Layer(200.) == ELayer::Full);
	return true;
}
#endif
