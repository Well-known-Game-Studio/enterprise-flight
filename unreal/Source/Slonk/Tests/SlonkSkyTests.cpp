// Slonk - automation tests for the sky from space: the star dome the ship carries draws a world's air over its stars.
// Under "Slonk.Sky."; tools/run_tests.sh runs them headless.

#include "Misc/AutomationTest.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionSkyAtmosphereViewLuminance.h"

#if WITH_DEV_AUTOMATION_TESTS

#ifndef SLONK_TEST_FLAGS
#define SLONK_TEST_FLAGS (EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
#endif

// The dome is opaque and stands behind everything, and the engine paints its atmosphere only where nothing is drawn: the
// dome has to be the sky (bIsSky) and draw the air itself, or a world seen from space has no rim. (Built again from its
// script, which did not draw it, it had none for three weeks: tools/ship_materials/stars_material.py.)
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkSkyStarDomeTest, "Slonk.Sky.StarDome", SLONK_TEST_FLAGS)
bool FSlonkSkyStarDomeTest::RunTest(const FString& Parameters)
{
	UMaterial* Stars = LoadObject<UMaterial>(nullptr, TEXT("/Game/Slonk/Materials/M_Stars.M_Stars"));
	if (!TestNotNull(TEXT("the stars' material"), Stars)) { return false; }
	TestTrue(TEXT("the star dome is the sky"), Stars->bIsSky != 0);
#if WITH_EDITOR
	TArray<UMaterialExpression*> Chain;
	Stars->GetExpressionsInPropertyChain(MP_EmissiveColor, Chain, nullptr);
	const bool bAir = Chain.ContainsByPredicate([](const UMaterialExpression* E) { return E && E->IsA<UMaterialExpressionSkyAtmosphereViewLuminance>(); });
	TestTrue(FString::Printf(TEXT("the star dome draws the air (%d nodes in what it gives out)"), Chain.Num()), bAir);
#endif
	return true;
}

#endif
