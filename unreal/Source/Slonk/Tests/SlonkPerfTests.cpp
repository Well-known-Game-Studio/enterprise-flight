// Slonk - automation tests for the benchmark flights' recorder (SlonkPerf.h): a phase keeps only what comes while it is
// open, its spread is the nearest-rank one the reports promise, and the report is written as the summarizer reads it.
// Under "Slonk.Perf."; tools/run_tests.sh runs them headless.

#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "../SlonkPerf.h"

#if WITH_DEV_AUTOMATION_TESTS

#ifndef SLONK_TEST_FLAGS
#define SLONK_TEST_FLAGS (EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
#endif

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkPerfPhasesTest, "Slonk.Perf.Phases", SLONK_TEST_FLAGS)
bool FSlonkPerfPhasesTest::RunTest(const FString& Parameters)
{
	SlonkPerf::Reset();
	// Nothing is kept outside a phase.
	SlonkPerf::Sample(TEXT("Test.Value"), 1000.0);
	TestFalse(TEXT("not recording before a phase"), SlonkPerf::IsRecording());

	SlonkPerf::BeginPhase(TEXT("First"));
	TestTrue(TEXT("recording in a phase"), SlonkPerf::IsRecording());
	for (int32 i = 100; i >= 1; --i) { SlonkPerf::Sample(TEXT("Test.Value"), (double)i); }
	SlonkPerf::Sample(TEXT("Test.Other"), 7.0);
	// A second phase closes the first.
	SlonkPerf::BeginPhase(TEXT("Second"));
	SlonkPerf::Sample(TEXT("Test.Value"), 3.0);
	SlonkPerf::EndPhase();
	TestFalse(TEXT("not recording after the last phase ends"), SlonkPerf::IsRecording());
	SlonkPerf::Sample(TEXT("Test.Value"), 1000.0);

	SlonkPerf::FSummary S;
	TestTrue(TEXT("the first phase's values"), SlonkPerf::Find(TEXT("First"), TEXT("Test.Value"), S));
	TestEqual(TEXT("its count"), S.Count, 100);
	TestEqual(TEXT("its median (nearest rank)"), S.Median, 50.0);
	TestEqual(TEXT("its 95th centile (nearest rank)"), S.P95, 95.0);
	TestEqual(TEXT("its max"), S.Max, 100.0);
	TestEqual(TEXT("its sum"), S.Sum, 5050.0);
	TestTrue(TEXT("the second phase's values"), SlonkPerf::Find(TEXT("Second"), TEXT("Test.Value"), S));
	TestEqual(TEXT("only what came in the second phase"), S.Count, 1);
	TestEqual(TEXT("its value"), S.Max, 3.0);
	TestFalse(TEXT("a key the second phase never had"), SlonkPerf::Find(TEXT("Second"), TEXT("Test.Other"), S));

	// One value, and none.
	const SlonkPerf::FSummary One = SlonkPerf::Summarize({ 4.0 });
	TestTrue(TEXT("one value is its own median, centile and max"), One.Count == 1 && One.Median == 4.0 && One.P95 == 4.0 && One.Max == 4.0);
	TestEqual(TEXT("no values"), SlonkPerf::Summarize({}).Count, 0);

	// The report: both phases, their keys, in order.
	const FString Path = FPaths::ProjectSavedDir() / TEXT("Automation/SlonkPerfTest.json");
	TestTrue(TEXT("the report is written"), SlonkPerf::WriteReport(Path));
	FString J;
	TestTrue(TEXT("the report is read back"), FFileHelper::LoadFileToString(J, *Path));
	const int32 First = J.Find(TEXT("\"name\": \"First\""));
	const int32 Second = J.Find(TEXT("\"name\": \"Second\""));
	TestTrue(TEXT("both phases, in order"), First >= 0 && Second > First);
	TestTrue(TEXT("a key's spread"), J.Contains(TEXT("\"Test.Value\": { \"count\": 100, \"sum\": 5050.0000, \"median\": 50.0000, \"p95\": 95.0000, \"max\": 100.0000 }")));
	IFileManager::Get().Delete(*Path);
	SlonkPerf::Reset();
	return true;
}

#endif
