// Slonk - automation tests for what hangs in the air about the player (Fog.h): fog in the low ground after a clear, calm
// night, sea fog off a cool sea, the veil of rain, snow, dust and ash, worked out from the sky over the place, the time
// of day, the land about it and the world. Under "Slonk.Weather.Fog"; tools/run_tests.sh runs them headless.

#include "Misc/AutomationTest.h"
#include "../Fog.h"

#if WITH_DEV_AUTOMATION_TESTS

#ifndef SLONK_TEST_FLAGS
#define SLONK_TEST_FLAGS (EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
#endif

namespace SlonkFogTestHelpers
{
	/** A place at a latitude (degrees) on an Earth turning about z, with the sun at a declination (degrees), at an hour
	 *  angle (hours from noon, rising with time). */
	SlonkFog::FDayAt DayAtHour(double LatDeg, double DeclDeg, double Hours)
	{
		const double Lat = FMath::DegreesToRadians(LatDeg);
		const double Decl = FMath::DegreesToRadians(DeclDeg);
		// The sun fixed along x (tilted by its declination); the place turned about z by the hour: at noon it faces x.
		const FVector Sun(FMath::Cos(Decl), 0.0, FMath::Sin(Decl));
		// The ground goes round as Omega x r with Omega along +z: a place at longitude L moves toward +L, so the sun at
		// longitude 0 is ahead of a place at a negative longitude (its morning).
		const double Lon = Hours / 24.0 * UE_DOUBLE_TWO_PI;
		const FVector Up(FMath::Cos(Lat) * FMath::Cos(Lon), FMath::Cos(Lat) * FMath::Sin(Lon), FMath::Sin(Lat));
		return SlonkFog::DayAt(Up, Sun, FVector::ZAxisVector, 7.27e-5, false);
	}
	/** A clear, calm dawn in a temperate valley on an Earth: everything the night's fog wants. */
	SlonkFog::FFogInput DawnValley()
	{
		SlonkFog::FFogInput In;
		In.Sky.Cover = 0.1f;
		In.TempN = 0.12;
		In.Moisture = 0.6f;
		In.LowM = 240.0;
		In.LandShare = 1.f;
		In.Day = DayAtHour(45.0, 0.0, -5.8);
		In.WindMS = 1.0;
		In.Seed = 99u;
		In.DaySec = 86400.0;
		return In;
	}
	/** The share of a grid of places and nights some hundreds of kilometres across, over weeks, with fog of a kind (a
	 *  kilometre or less to see in it, as fog is called). */
	float ShareFoggy(SlonkFog::FFogInput In, bool bSea)
	{
		int32 Foggy = 0, All = 0;
		for (int32 Night = 0; Night < 20; ++Night)
		{
			for (int32 I = 0; I < 12; ++I)
			{
				In.Dir = FVector(FMath::Cos(I * 0.5), FMath::Sin(I * 0.5), 0.3 + 0.03 * I).GetSafeNormal();
				In.TimeSec = Night * 86400.0;
				const SlonkFog::FFog F = SlonkFog::FogFor(In);
				Foggy += (bSea ? F.Kind == SlonkFog::EFogKind::Sea : F.Kind == SlonkFog::EFogKind::Valley) && F.FogExt > 0.0039f ? 1 : 0;
				++All;
			}
		}
		return (float)Foggy / (float)All;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkFogDayTest, "Slonk.Weather.Fog.Day", SLONK_TEST_FLAGS)
bool FSlonkFogDayTest::RunTest(const FString& Parameters)
{
	using namespace SlonkFog;
	using namespace SlonkFogTestHelpers;
	// The hour angle rises with the time of day and the sun's height follows it: up at noon, down at midnight.
	{
		const FDayAt Morning = DayAtHour(45.0, 0.0, -3.0);
		const FDayAt Evening = DayAtHour(45.0, 0.0, 3.0);
		TestTrue(TEXT("the morning's hour angle is three hours before noon"), FMath::IsNearlyEqual(Morning.HourAngle / (UE_DOUBLE_TWO_PI / 24.0), -3.0, 0.01));
		TestTrue(TEXT("the evening's three hours after"), FMath::IsNearlyEqual(Evening.HourAngle / (UE_DOUBLE_TWO_PI / 24.0), 3.0, 0.01));
		TestTrue(TEXT("the sun is up at noon and down at midnight"), DayAtHour(45.0, 0.0, 0.0).SunUp > 0.6 && DayAtHour(45.0, 0.0, 12.0).SunUp < -0.6);
	}
	// At an equinox at 45 degrees: none by day or in the evening; settled by midnight; still there at dawn; gone by the
	// late morning.
	TestTrue(TEXT("no fog at noon"), NightFog(DayAtHour(45.0, 0.0, 0.0)) < 0.01f);
	TestTrue(TEXT("none at sunset"), NightFog(DayAtHour(45.0, 0.0, 6.0)) < 0.01f);
	TestTrue(TEXT("none an hour after sunset"), NightFog(DayAtHour(45.0, 0.0, 7.0)) < 0.01f);
	TestTrue(TEXT("full by midnight"), NightFog(DayAtHour(45.0, 0.0, 12.0)) > 0.99f);
	TestTrue(TEXT("full just before sunrise"), NightFog(DayAtHour(45.0, 0.0, -6.2)) > 0.99f);
	const float AfterRise = NightFog(DayAtHour(45.0, 0.0, -5.0));
	TestTrue(TEXT("thinning an hour after sunrise"), AfterRise > 0.2f && AfterRise < 0.99f);
	TestTrue(TEXT("gone three hours after sunrise"), NightFog(DayAtHour(45.0, 0.0, -3.0)) < 0.01f);
	// Smooth over the whole day, minute by minute, at the equator, at 45 degrees in summer and in winter, and at 70
	// degrees in a winter whose noon sun is low (it lingers, but never past noon) and through its polar night.
	bool bSmooth = true;
	for (const double Lat : { 0.0, 45.0, -45.0, 70.0, 80.0 })
	{
		for (const double Decl : { -23.4, 0.0, 23.4 })
		{
			float Last = NightFog(DayAtHour(Lat, Decl, -12.0));
			for (int32 M = 1; M <= 24 * 60; ++M)
			{
				const float F = NightFog(DayAtHour(Lat, Decl, -12.0 + M / 60.0));
				if (FMath::Abs(F - Last) > 0.03f)
				{
					bSmooth = false;
					AddError(FString::Printf(TEXT("the night's fog jumps %.3f to %.3f at latitude %.0f, declination %.1f, %.2f h from noon"), Last, F, Lat, Decl, -12.0 + M / 60.0));
					break;
				}
				Last = F;
			}
		}
	}
	TestTrue(TEXT("the night's fog comes and goes smoothly through the day"), bSmooth);
	TestTrue(TEXT("a low winter sun burns it off later, but by noon"), NightFog(DayAtHour(62.0, -20.0, -1.6)) > 0.05f && NightFog(DayAtHour(62.0, -20.0, 0.0)) < 0.01f);
	TestTrue(TEXT("all through a polar night"), NightFog(DayAtHour(80.0, -23.4, 0.0)) > 0.99f && NightFog(DayAtHour(80.0, -23.4, 12.0)) > 0.99f);
	TestTrue(TEXT("never through a polar day"), NightFog(DayAtHour(80.0, 23.4, 12.0)) < 0.01f && NightFog(DayAtHour(80.0, 23.4, 0.0)) < 0.01f);
	// A world with no day: by where the sun is alone.
	{
		const FDayAt Lit = DayAt(FVector::XAxisVector, FVector::XAxisVector, FVector::ZAxisVector, 0.0, true);
		const FDayAt Dark = DayAt(-FVector::XAxisVector, FVector::XAxisVector, FVector::ZAxisVector, 0.0, true);
		TestTrue(TEXT("a world held to its star has no day"), !Lit.bTurns && !Dark.bTurns);
		TestTrue(TEXT("its fog lies on the night side alone"), NightFog(Lit) < 0.01f && NightFog(Dark) > 0.99f);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkFogValleyTest, "Slonk.Weather.Fog.Valley", SLONK_TEST_FLAGS)
bool FSlonkFogValleyTest::RunTest(const FString& Parameters)
{
	using namespace SlonkFog;
	using namespace SlonkFogTestHelpers;
	// Forced: thick, over the low ground about, a soft top a few tens of metres over it.
	{
		FFogInput In = DawnValley();
		In.Force = 1;
		const FFog F = FogFor(In);
		TestTrue(TEXT("forced, it is the night's fog"), F.Kind == EFogKind::Valley);
		TestTrue(TEXT("at its thickest one sees about 200 m in it"), FMath::IsWithin(F.VisibilityM(), 150.0, 260.0));
		TestTrue(TEXT("it lies 180 m deep over the low ground"), FMath::IsNearlyEqual(F.FogTopM, 240.f + 180.f, 1.f));
		TestTrue(TEXT("its top a lid some metres across"), F.FogSoftM > 5.f && F.FogSoftM < 25.f);
		TestTrue(TEXT("water's fog is white"), F.FogColor.R > 0.9f && F.FogColor.G > 0.9f && F.FogColor.B > 0.9f);
	}
	// On some dawns and in some places, not all.
	const float Share = ShareFoggy(DawnValley(), false);
	TestTrue(FString::Printf(TEXT("fog on some clear calm dawns and not others (%.2f)"), Share), Share > 0.15f && Share < 0.8f);
	// None where any of its wants is missing.
	auto None = [this](const TCHAR* What, TFunctionRef<void(FFogInput&)> Change)
	{
		FFogInput In = DawnValley();
		Change(In);
		TestTrue(What, ShareFoggy(In, false) == 0.f);
	};
	None(TEXT("none under a deck"), [](FFogInput& In) { In.Sky.Cover = 0.95f; });
	None(TEXT("none in a wind"), [](FFogInput& In) { In.WindMS = 8.0; });
	None(TEXT("none on a desert's dry ground"), [](FFogInput& In) { In.Moisture = 0.05f; });
	None(TEXT("none in hot air"), [](FFogInput& In) { In.TempN = 0.8; });
	None(TEXT("none in deep cold"), [](FFogInput& In) { In.TempN = -0.4; });
	None(TEXT("none at noon"), [](FFogInput& In) { In.Day = DayAtHour(45.0, 0.0, 0.0); });
	None(TEXT("none out at sea"), [](FFogInput& In) { In.LandShare = 0.f; });
	None(TEXT("none without a climate"), [](FFogInput& In) { In.bClimate = false; });
	None(TEXT("none of molten rock"), [](FFogInput& In) { In.Solvent = ESolvent::Magma; });
	// Of the world's own liquid.
	{
		FFogInput In = DawnValley();
		In.Force = 1;
		In.Solvent = ESolvent::Methane;
		TestTrue(TEXT("a methane world's fog is warm-tinted"), FogFor(In).FogColor.B < FogFor(DawnValley()).FogColor.B || FogFor(In).FogColor.B < 0.9f);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkFogSeaTest, "Slonk.Weather.Fog.Sea", SLONK_TEST_FLAGS)
bool FSlonkFogSeaTest::RunTest(const FString& Parameters)
{
	using namespace SlonkFog;
	using namespace SlonkFogTestHelpers;
	FFogInput In;
	In.Sky.Cover = 0.95f;
	In.Sky.Sheet = 1.f;
	In.Sky.GroundDeck = 0.15f;
	In.TempN = 0.2;
	In.LandShare = 0.2f;
	In.WindMS = 6.0;
	In.Day = DayAtHour(35.0, 10.0, -6.6);
	In.Seed = 7u;
	{
		FFogInput Forced = In;
		Forced.Force = 2;
		const FFog F = FogFor(Forced);
		TestTrue(TEXT("forced, it is a sea fog"), F.Kind == EFogKind::Sea);
		TestTrue(TEXT("at its thickest one sees about 350 m in it"), FMath::IsWithin(F.VisibilityM(), 280.0, 450.0));
		TestTrue(TEXT("it lies 400 m deep over the sea"), FMath::IsNearlyEqual(F.FogTopM, 400.f, 1.f));
	}
	const float Share = ShareFoggy(In, true);
	TestTrue(FString::Printf(TEXT("a cool sea's coast is foggy on most mornings (%.2f)"), Share), Share > 0.5f);
	auto None = [this, &In](const TCHAR* What, TFunctionRef<void(FFogInput&)> Change)
	{
		FFogInput C = In;
		Change(C);
		TestTrue(What, ShareFoggy(C, true) == 0.f);
	};
	None(TEXT("none where the ground holds no cool sea's deck"), [](FFogInput& C) { C.Sky.GroundDeck = 0.f; });
	None(TEXT("none far inland"), [](FFogInput& C) { C.LandShare = 1.f; });
	None(TEXT("lifted by a gale"), [](FFogInput& C) { C.WindMS = 18.0; });
	None(TEXT("none on a frozen sea"), [](FFogInput& C) { C.TempN = -0.3; });
	// Thinner by day than by night.
	{
		FFogInput Night = In; Night.Day = DayAtHour(35.0, 10.0, 12.0); Night.TimeSec = 3.0e5;
		FFogInput Noon = In; Noon.Day = DayAtHour(35.0, 10.0, 0.0); Noon.TimeSec = 3.0e5;
		const FFog FN = FogFor(Night), FD = FogFor(Noon);
		TestTrue(TEXT("a sea fog is thinner at noon than at midnight"), FD.SeaShare < FN.SeaShare);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkFogVeilTest, "Slonk.Weather.Fog.Veil", SLONK_TEST_FLAGS)
bool FSlonkFogVeilTest::RunTest(const FString& Parameters)
{
	using namespace SlonkFog;
	auto See = [](float Ext) { return Ext > 0.f ? 3.912 / Ext : 1.0e9; };
	// Rain by drops of one size: an Earth's 1 mm/h of 0.9 mm drops at 3.65 m/s, 0.25 a km; a downpour's two km.
	TestTrue(TEXT("a light rain leaves about 16 km to see"), FMath::IsWithin(See(RainExt(1.f, 0.9f, 3.65f)), 12000.0, 20000.0));
	TestTrue(TEXT("a downpour leaves about two"), FMath::IsWithin(See(RainExt(25.f, 1.77f, 6.08f)), 1500.0, 2500.0));
	TestTrue(TEXT("a drizzle's small slow drops take more for their rate"), RainExt(0.3f, 0.3f, 1.05f) > RainExt(0.3f, 0.9f, 3.65f) * 2.f);
	TestTrue(TEXT("a moderate snow leaves about a kilometre"), FMath::IsWithin(See(SnowExt(1.f)), 700.0, 1500.0));
	TestTrue(TEXT("snow hides far more than rain of the same melt"), SnowExt(1.f) > RainExt(1.f, 0.9f, 3.65f) * 8.f);
	// From what falls: up to the clouds, the drops' own, sleet between rain and snow.
	SlonkFog::FFogInput In;
	In.CloudBaseM = 1800.0;
	In.Precip.MmPerHour = 4.f;
	In.Precip.DropMm = 1.2f;
	In.Precip.DropFallMS = 4.8f;
	In.Precip.Regime = SlonkPrecip::ERegime::Steady;
	const FFog Rain = FogFor(In);
	TestTrue(TEXT("a steady rain draws its veil"), Rain.Veil == EVeilKind::Rain);
	TestTrue(TEXT("up to the clouds"), FMath::IsNearlyEqual(Rain.VeilTopM, 1800.f, 1.f));
	In.Precip.Frozen = 1.f;
	const FFog Snow = FogFor(In);
	In.Precip.Frozen = 0.5f;
	const FFog Sleet = FogFor(In);
	TestTrue(TEXT("snow's veil"), Snow.Veil == EVeilKind::Snow);
	TestTrue(TEXT("sleet's between rain's and snow's"), Sleet.VeilExt > Rain.VeilExt && Sleet.VeilExt < Snow.VeilExt);
	// A world's drops of another liquid by their size and fall: methane's big slow drops hang longer in the air.
	{
		SlonkFog::FFogInput M = In;
		M.Precip.Frozen = 0.f;
		M.Precip.DropMm = 2.4f;
		M.Precip.DropFallMS = 1.6f;
		TestTrue(TEXT("big slow drops veil more than an Earth's for the rate"), FogFor(M).VeilExt > Rain.VeilExt);
	}
	// Storms' murk, on a world without a climate too.
	{
		SlonkFog::FFogInput D;
		D.bClimate = false;
		D.Sky.Kind = EStormKind::Dust;
		D.Sky.Storm = 1.f;
		D.DustColor = FLinearColor(0.8f, 0.55f, 0.35f);
		const FFog F = FogFor(D);
		TestTrue(TEXT("a dust storm's veil"), F.Veil == EVeilKind::Dust);
		TestTrue(TEXT("a few hundred metres to see in it"), FMath::IsWithin(F.VisibilityM(), 200.0, 500.0));
		TestTrue(TEXT("the colour of its dust"), F.VeilColor.R > F.VeilColor.B + 0.2f);
		D.Sky.Storm = 0.f;
		TestTrue(TEXT("none without the storm"), !FogFor(D).Hangs());
	}
	{
		SlonkFog::FFogInput A;
		A.Precip.Ash = 1.f;
		const FFog F = FogFor(A);
		TestTrue(TEXT("an ash fall's veil"), F.Veil == EVeilKind::Ash);
		TestTrue(TEXT("grey and dark"), F.VeilColor.R < 0.5f && FMath::IsNearlyEqual(F.VeilColor.R, F.VeilColor.B, 0.1f));
	}
	{
		SlonkFog::FFogInput I;
		I.Sky.Kind = EStormKind::Ion;
		I.Sky.Storm = 1.f;
		I.IonGlow = FLinearColor(0.2f, 0.1f, 0.35f);
		const FFog F = FogFor(I);
		TestTrue(TEXT("an ion storm's charged air"), F.Veil == EVeilKind::Ion);
		TestTrue(TEXT("glowing of itself"), F.Glow.B > 0.3f);
		TestTrue(TEXT("a thin haze, kilometres to see"), F.VisibilityM() > 5000.0);
	}
	// Nothing in clear, still air.
	TestTrue(TEXT("nothing hangs in a clear sky by day"), !FogFor(SlonkFog::FFogInput()).Hangs());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkFogChanceTest, "Slonk.Weather.Fog.Chance", SLONK_TEST_FLAGS)
bool FSlonkFogChanceTest::RunTest(const FString& Parameters)
{
	using namespace SlonkFog;
	// Smooth in place (a kilometre over an Earth changes it little) and time (a minute, also across a generation's turn),
	// different for the two kinds.
	const double R = 6.371e8;
	const FVector D0 = FVector(0.3, 0.8, 0.5).GetSafeNormal();
	float WorstPlace = 0.f, WorstTime = 0.f;
	int32 Differ = 0;
	for (int32 I = 0; I < 200; ++I)
	{
		const double T = I * 3600.0 * 1.7;
		const FVector D = (D0 + FVector(0.01 * I, -0.007 * I, 0.003 * I)).GetSafeNormal();
		const float C = ChanceAt(D, R, T, 86400.0, 5u, 1u);
		const FVector Near = (D * R + FVector::CrossProduct(D, FVector::ZAxisVector).GetSafeNormal() * 1.0e5).GetSafeNormal();
		WorstPlace = FMath::Max(WorstPlace, FMath::Abs(ChanceAt(Near, R, T, 86400.0, 5u, 1u) - C));
		WorstTime = FMath::Max(WorstTime, FMath::Abs(ChanceAt(D, R, T + 60.0, 86400.0, 5u, 1u) - C));
		Differ += FMath::Abs(ChanceAt(D, R, T, 86400.0, 5u, 2u) - C) > 0.2f ? 1 : 0;
	}
	// At a generation's turn exactly.
	const double Turn = 1.5 * 86400.0 * 3.0;
	WorstTime = FMath::Max(WorstTime, FMath::Abs(ChanceAt(D0, R, Turn + 1.0, 86400.0, 5u, 1u) - ChanceAt(D0, R, Turn - 1.0, 86400.0, 5u, 1u)));
	TestTrue(FString::Printf(TEXT("smooth over a kilometre (%.4f)"), WorstPlace), WorstPlace < 0.05f);
	TestTrue(FString::Printf(TEXT("smooth over a minute (%.4f)"), WorstTime), WorstTime < 0.01f);
	TestTrue(TEXT("the night's fog and the sea's lie apart"), Differ > 20);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkFogDeckAirTest, "Slonk.Weather.Fog.DeckAir", SLONK_TEST_FLAGS)
bool FSlonkFogDeckAirTest::RunTest(const FString& Parameters)
{
	// A Venus's deep air under its deck (some 8, 15 and 33 optical depths in red, green and blue from its ground up, a
	// scale height of 16 km, its deck's base at 48 km): the deck's light just under the base whole, falling the deeper and
	// the bluer the more, on its ground some 0.16, 0.09 and 0.04 of it (Venera's dim orange). The deck's base lit by the
	// sun's height as its diffuse transmission is: whole under an overhead sun, some 0.35 of it at 60 degrees from the
	// zenith and 0.14 at 75, a trace of twilight just after sunset, none at night.
	SlonkFog::FDeckAir Air;
	Air.Tau = FLinearColor(8.f, 15.f, 33.f, 1.f);
	Air.ScaleHeightM = 16000.f;
	Air.BaseM = 48000.f;
	const FLinearColor Base = SlonkFog::DeckAirLight(Air, 48000.0), Over = SlonkFog::DeckAirLight(Air, 60000.0);
	const FLinearColor Mid = SlonkFog::DeckAirLight(Air, 20000.0), Ground = SlonkFog::DeckAirLight(Air, 0.0);
	AddInfo(FString::Printf(TEXT("a Venus's deep air: the deck's light at 20 km (%.3f, %.3f, %.3f) of the base's, on the ground (%.3f, %.3f, %.3f)"),
		Mid.R, Mid.G, Mid.B, Ground.R, Ground.G, Ground.B));
	TestTrue(TEXT("whole at the base and over it"), FMath::IsNearlyEqual(Base.G, 1.f, 1.0e-4f) && FMath::IsNearlyEqual(Over.R, 1.f, 1.0e-4f));
	TestTrue(TEXT("on the ground some 0.16, 0.09 and 0.04 of it"), FMath::IsNearlyEqual(Ground.R, 0.16f, 0.02f) && FMath::IsNearlyEqual(Ground.G, 0.09f, 0.015f) && FMath::IsNearlyEqual(Ground.B, 0.045f, 0.01f));
	TestTrue(TEXT("falling the deeper, the bluer the more"), Mid.G < 1.f && Ground.G < Mid.G && Ground.B < Ground.G && Ground.G < Ground.R);
	const float Noon = SlonkFog::DeckSunShare(1.0), At60 = SlonkFog::DeckSunShare(0.5), At75 = SlonkFog::DeckSunShare(FMath::Cos(FMath::DegreesToRadians(75.0)));
	const float Dusk = SlonkFog::DeckSunShare(-0.05), Night = SlonkFog::DeckSunShare(-0.3);
	AddInfo(FString::Printf(TEXT("the deck's base lit %.2f under an overhead sun, %.2f at 60 degrees from the zenith, %.2f at 75, %.3f just after sunset, %.3f at night"), Noon, At60, At75, Dusk, Night));
	TestTrue(TEXT("the sun's height as its diffuse transmission is"), FMath::IsNearlyEqual(Noon, 1.f, 1.0e-4f) && FMath::IsNearlyEqual(At60, 0.35f, 0.01f) && FMath::IsNearlyEqual(At75, 0.14f, 0.01f));
	TestTrue(TEXT("a trace of twilight, none at night"), Dusk > 0.f && Dusk < 0.02f && Night == 0.f);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
