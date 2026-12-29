// Slonk - automation tests for the sky from space: the star dome the ship carries draws a world's air over its stars, and
// which world's air the engine's one atmosphere is.
// Under "Slonk.Sky."; tools/run_tests.sh runs them headless.

#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "../DistantStarsComponent.h"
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

// At warp, and through a wormhole, the stars, nebulae and worlds are drawn from a list by their bearing (BrightSky.ush): laid out as the
// shader reads it, the brightest of them, each over what is behind it, and as wide as the thing itself is seen.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkSkyListTest, "Slonk.Sky.List", SLONK_TEST_FLAGS)
bool FSlonkSkyListTest::RunTest(const FString& Parameters)
{
	using DS = UDistantStarsComponent;
	const double Plane = 4.0e11;
	auto Ball = [Plane](double Radius, double Dist, double Glow)
	{
		FDistantLook L;
		L.Dist = Dist;
		L.Width = 2.0 * DS::LimbTan(Radius, Dist) * Glow * Plane;
		L.DiscFraction = (float)(1.0 / Glow);
		L.DiscFill = 1.f;
		L.DiscIntensity = 1.f;
		L.Solid = 1.f;
		return L;
	};
	// A star, a giant before it and its moon behind it, given in no order; and a crowd of faint stars far off, more than are drawn.
	TArray<FDistantLook> List;
	FDistantLook Giant = Ball(7.0e9, 5.0e10, 1.3), Moon = Ball(2.0e8, 9.0e10, 1.3), Star = Ball(6.96e10, 1.5e11, 4.5);
	Giant.SunDir = Moon.SunDir = FVector::RightVector;
	Star.DiscIntensity = 60.f;
	Star.NearCorona = 1.5f;
	for (int32 i = 0; i < 80; ++i) { FDistantLook Far = Ball(6.96e10, 1.0e17 + i * 1.0e15, 4.5); Far.DiscIntensity = 0.1f; List.Add(Far); if (i == 40) { List.Append({ Giant, Moon, Star }); } }
	TArray<FLinearColor> Px;
	DS::LayOutLooks(List, Plane, Px);
	TestEqual(TEXT("no more than are drawn"), List.Num(), DS::MaxLooks);
	TestEqual(TEXT("a row of them for each texel"), Px.Num(), DS::MaxLooks * DS::LookTexels);
	bool bFarFirst = true;
	for (int32 i = 1; i < List.Num(); ++i) { bFarFirst &= List[i].Dist <= List[i - 1].Dist; }
	TestTrue(TEXT("the furthest first"), bFarFirst);
	const int32 Last = DS::MaxLooks - 1;
	TestEqual(TEXT("the giant over all"), List[Last].Dist, Giant.Dist);
	TestEqual(TEXT("its moon behind it"), List[Last - 1].Dist, Moon.Dist);
	TestEqual(TEXT("and the star behind them"), List[Last - 2].Dist, Star.Dist);
	// From two solar radii off, a star's edge is 27.6 degrees from its middle; by its radius over its distance it was drawn at 24.9.
	TestEqual(TEXT("a near star as wide as it is seen"), (double)Px[Last - 2].A, FMath::Asin(6.96e10 / 1.5e11), 1.0e-5);
	TestEqual(TEXT("its corona with it"), Px[5 * DS::MaxLooks + Last - 2].R, 1.5f, 1.0e-5f);
	TestTrue(TEXT("a world has its star's bearing, a star none"), Px[4 * DS::MaxLooks + Last].G == 1.f && Px[4 * DS::MaxLooks + Last - 2].G == 0.f);
	TestTrue(TEXT("a ball one is all but in is no wider than half the sky"), FMath::Atan(DS::LimbTan(1.0, 0.5)) < UE_DOUBLE_HALF_PI);

	// And the shader reads that many, and draws the rays the glow planes do.
	FString Sky, Glow;
	FFileHelper::LoadFileToString(Sky, *FPaths::Combine(FPaths::ProjectDir(), TEXT("Shaders/BrightSky.ush")));
	FFileHelper::LoadFileToString(Glow, *FPaths::Combine(FPaths::ProjectDir(), TEXT("../tools/planet_materials/star_glow_material.py")));
	Sky.ReplaceInline(TEXT("\r"), TEXT(""));   // (as a checkout with Windows' line ends has it)
	TestTrue(TEXT("the shader reads as many"), Sky.Contains(FString::Printf(TEXT("#define SLONK_LOOKS %d\n"), DS::MaxLooks), ESearchCase::CaseSensitive));
	TestTrue(TEXT("of as many texels"), Sky.Contains(FString::Printf(TEXT("#define SLONK_LOOK_TEXELS %d\n"), DS::LookTexels), ESearchCase::CaseSensitive));
	TestTrue(TEXT("its rays as many and as slow as the glow planes'"), Sky.Contains(TEXT("x, Time, 9.0, 0.15, 0.0)"), ESearchCase::CaseSensitive) && Glow.Contains(TEXT("(\"RayCount\", 9.0), (\"RaySpeed\", 0.15), (\"RayStrength\", 0.5)"), ESearchCase::CaseSensitive));
	TestEqual(TEXT("and as bright"), FDistantLook().Rays, 0.5f);
	TestTrue(TEXT("a corona as bright as theirs"), Glow.Contains(TEXT("(\"NearGain\", 3.0)"), ESearchCase::CaseSensitive) && Glow.Contains(TEXT("gain * 0.9 * corona * fadeOut"), ESearchCase::CaseSensitive));
	return true;
}

#endif
