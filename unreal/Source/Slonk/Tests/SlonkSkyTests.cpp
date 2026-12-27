// Slonk - automation tests for the sky from space: the star dome the ship carries draws a world's air over its stars, and
// which world's air the engine's one atmosphere is.
// Under "Slonk.Sky."; tools/run_tests.sh runs them headless.

#include "Misc/AutomationTest.h"
#include "../SlonkGameMode.h"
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

// The engine has one atmosphere, and it is the world's whose air looks the deepest from the camera. A giant's hazy moon
// (the showcase's: 2575 km, 386 km of air, six radii out from a giant of 60000 km with 324) keeps its thick rim on the way
// in to the giant until it is as thin as the giant's own, and on the way off to the side until it is under half a pixel; a
// world's own air comes first from within it; and a world alone keeps its rim until it is under half a pixel wide. (This is
// AirWidth's order and the limits' values; the pick itself is ASlonkGameMode::UpdateSkyAtmosphere's, which logs it.)
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkSkyWhoseAirTest, "Slonk.Sky.WhoseAir", SLONK_TEST_FLAGS)
bool FSlonkSkyWhoseAirTest::RunTest(const FString& Parameters)
{
	const double MoonR = 2575.0, MoonAir = 386.0, GiantR = 60000.0, GiantAir = 324.0, Apart = 6.0 * GiantR;
	const ASlonkGameMode* Mode = GetDefault<ASlonkGameMode>();
	bool bOnce = true;
	double In = 0.0, Aside = 0.0;
	for (const bool bIn : { true, false })
	{
		bool bGiantYet = false;
		for (double D = MoonR + 1.0; D < (bIn ? Apart - GiantR : 60.0 * GiantR); D *= 1.01)
		{
			const double OfMoon = ASlonkGameMode::AirWidth(D, MoonR, MoonAir);
			const bool bGiant = ASlonkGameMode::AirWidth(bIn ? Apart - D : FMath::Sqrt(Apart * Apart + D * D), GiantR, GiantAir) > OfMoon;
			if (bGiant && !bGiantYet) { (bIn ? In : Aside) = OfMoon; }
			bOnce &= bGiant || !bGiantYet;
			bGiantYet |= bGiant;
		}
	}
	AddInfo(FString::Printf(TEXT("on the way in to the giant its air takes over where the moon's looks %.5f rad deep (%.1f pixels of 1920 across 80 degrees)"),
		In, In * 960.0 / FMath::Tan(FMath::DegreesToRadians(40.0))));
	TestTrue(TEXT("the moon keeps its rim until it is some two pixels wide on the way in to the giant"), In > 0.0 && In < 0.0021);
	TestTrue(TEXT("the giant's never looks deeper on the way off to the side, or not until the moon's hardly shows"), Aside < Mode->SkyAtmosphereMinWidth);
	TestTrue(TEXT("handed over once, not back and forth"), bOnce);
	TestTrue(TEXT("a thin air one is in comes before any other's"), ASlonkGameMode::AirWidth(3400.0, 3390.0, 100.0) > ASlonkGameMode::AirWidth(MoonR + MoonAir + 1.0, MoonR, MoonAir));
	TestTrue(TEXT("an Earth's rim is under half a pixel where it is given up"), ASlonkGameMode::AirWidth(Mode->SkyAtmosphereRadii * 6371.0, 6371.0, 102.0) <= 1.01 * Mode->SkyAtmosphereMinWidth);
	TestTrue(TEXT("a hazy moon alone keeps its own far beyond that"), ASlonkGameMode::AirWidth(100.0 * MoonR, MoonR, MoonAir) > Mode->SkyAtmosphereMinWidth);
	return true;
}

#endif
