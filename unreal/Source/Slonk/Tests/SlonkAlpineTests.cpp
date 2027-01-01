#include "Misc/AutomationTest.h"
#include "../AlpineTerrain.h"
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
	const double Wet = Strength(55000., 0.6);
	TestTrue(TEXT("Steep headwaters"), FallFactor(0.02, Wet) > 1.15);
	TestTrue(TEXT("Gentle main stem"), FallFactor(10., Wet) < 0.94);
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
	for (int32 I = 0; I < 25; ++I) { Budget.Update(140.f, 0.1f, 33.f); }
	TestEqual(TEXT("Stationary lower bound"), Budget.Samples(3.f, 0.f), 1.25f);
	TestEqual(TEXT("Motion protection"), Budget.Samples(7.f, 1.f), 3.5f);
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
