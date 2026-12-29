// Slonk - automation tests for what falls from the clouds over the player (Precipitation.h): rain, drizzle, sleet and
// snow of the world's own solvent and ash, worked out from the sky over the place, its temperature and the world, and
// what NS_Precip is given to draw it. Under "Slonk.Weather.Precip"; tools/run_tests.sh runs them headless.

#include "Misc/AutomationTest.h"
#include "../Precipitation.h"

#if WITH_DEV_AUTOMATION_TESTS

#ifndef SLONK_TEST_FLAGS
#define SLONK_TEST_FLAGS (EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
#endif

namespace SlonkPrecipTestHelpers
{
	/** A temperate place on an Earth under a sky of the given cover, cloud type and depth. */
	SlonkPrecip::FPrecipInput EarthUnder(float Cover, float Sheet, float Masses, float Cells = 0.5f, double TempN = 0.15)
	{
		SlonkPrecip::FPrecipInput In;
		In.Sky.Cover = Cover;
		In.Sky.Sheet = Sheet;
		In.Sky.Masses = Masses;
		In.Sky.Cells = Cells;
		In.TempN = TempN;
		In.Seed = 1234u;
		In.Dir = FVector(0.6, 0.3, 0.74).GetSafeNormal();
		In.CloudWindCmS = FVector(1200.0, 300.0, 0.0);
		return In;
	}
	/** The share of a patch about 200 km across (a grid of places) under a shower's cell at a time. */
	float ShareRaining(const FVector& Middle, double RadiusCm, const FVector& Wind, double Time, uint32 Seed, float Share)
	{
		const FVector Z = Middle.GetSafeNormal();
		const FVector X = FVector::CrossProduct(FVector::ZAxisVector, Z).GetSafeNormal();
		const FVector Y = FVector::CrossProduct(Z, X);
		int32 Wet = 0, All = 0;
		for (int32 i = -20; i <= 20; ++i)
		{
			for (int32 j = -20; j <= 20; ++j)
			{
				const FVector D = (Z * RadiusCm + (X * i + Y * j) * 5.0e5).GetSafeNormal();
				Wet += SlonkPrecip::ShowerAt(D, RadiusCm, Wind, Time, Seed, Share) > 0.5f ? 1 : 0;
				++All;
			}
		}
		return (float)Wet / (float)All;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkPrecipSkiesTest, "Slonk.Weather.Precip.Skies", SLONK_TEST_FLAGS)
bool FSlonkPrecipSkiesTest::RunTest(const FString& Parameters)
{
	using namespace SlonkPrecip;
	using namespace SlonkPrecipTestHelpers;
	// A broken sky lets nothing fall from sheet cloud, nor from heaped cloud in drier air (its masses low), however
	// cellular; and a clear sky nothing at all.
	bool bClearDry = true;
	for (float Sheet : { 0.f, 1.f })
	{
		for (float Masses : { 0.3f, 1.f })
		{
			for (float Cells : { 0.f, 1.f })
			{
				for (double T = 0.0; T < 7200.0; T += 600.0)
				{
					FPrecipInput In = EarthUnder(0.7f, Sheet, Masses, Cells);
					In.TimeSec = T;
					if (Sheet > 0.5f || Masses < 0.5f) { bClearDry &= !PrecipFor(In).Falls(); }
					FPrecipInput Clear = EarthUnder(0.f, Sheet, Masses, Cells);
					Clear.TimeSec = T;
					bClearDry &= !PrecipFor(Clear).Falls();
				}
			}
		}
	}
	TestTrue(TEXT("nothing falls from a clear sky, nor from a broken one of sheet cloud or of heaps in drier air"), bClearDry);
	// A broken heaped sky in a deep moist mass showers now and then: less often and less than one nearly all cloud.
	{
		double Broken = 0.0, Full = 0.0;
		int32 BrokenWet = 0, FullWet = 0;
		for (double T = 0.0; T < 8.0 * 3600.0; T += 300.0)
		{
			FPrecipInput In = EarthUnder(0.7f, 0.f, 1.f, 0.8f);
			In.TimeSec = T;
			const FPrecip P = PrecipFor(In);
			Broken += P.MmPerHour; BrokenWet += P.Falls() ? 1 : 0;
			FPrecipInput InF = EarthUnder(0.97f, 0.f, 1.f, 0.8f);
			InF.TimeSec = T;
			const FPrecip PF = PrecipFor(InF);
			Full += PF.MmPerHour; FullWet += PF.Falls() ? 1 : 0;
		}
		AddInfo(FString::Printf(TEXT("heaps in a deep moist mass over eight hours: seven tenths cloud wet %d times, %.1f mm; nearly all cloud wet %d times, %.1f mm"), BrokenWet, Broken / 12.0, FullWet, Full / 12.0));
		// (Bounds the cells' share scaled by the cover meets and the share alone does not: unscaled, the broken sky was
		// wet nearly as often, 88 times to 89, with half the rain.)
		TestTrue(TEXT("a broken heaped sky in a deep moist mass showers now and then, less often and less than one nearly all cloud"), BrokenWet > 0 && BrokenWet * 4 < FullWet * 3 && Broken < 0.35 * Full);
	}

	// A thin deck of sheet cloud drizzles: fine drops, slow, a fraction of a mm an hour.
	const FPrecip Drizzle = PrecipFor(EarthUnder(1.f, 1.f, 0.5f));
	AddInfo(FString::Printf(TEXT("thin deck: %s"), *Describe(Drizzle)));
	TestTrue(TEXT("a thin deck drizzles"), Drizzle.Regime == ERegime::Drizzle);
	TestTrue(TEXT("under half a mm an hour"), Drizzle.MmPerHour > 0.05f && Drizzle.MmPerHour < 0.5f);
	TestTrue(TEXT("of drops a third of a mm falling about a metre a second"), FMath::IsNearlyEqual(Drizzle.DropMm, 0.3f, 0.01f) && Drizzle.DropFallMS > 0.8f && Drizzle.DropFallMS < 1.6f);

	// The thick heart of a deck rains steadily: drops of a millimetre or so at 3 to 5 m/s.
	const FPrecip Steady = PrecipFor(EarthUnder(1.f, 1.f, 1.f));
	AddInfo(FString::Printf(TEXT("thick deck: %s"), *Describe(Steady)));
	TestTrue(TEXT("a thick deck rains steadily"), Steady.Regime == ERegime::Steady);
	TestTrue(TEXT("3 to 5 mm an hour"), Steady.MmPerHour > 3.f && Steady.MmPerHour < 5.f);
	TestTrue(TEXT("drops about a millimetre at 3.5 to 5 m/s"), Steady.DropMm > 0.9f && Steady.DropMm < 1.4f && Steady.DropFallMS > 3.5f && Steady.DropFallMS < 5.f);
	TestEqual(TEXT("warm rain is not frozen"), Steady.Frozen, 0.f);

	// Heaped cloud over nearly all the sky showers, somewhere and sometime: in cells that come and go.
	float Most = 0.f;
	int32 Showering = 0, Looks = 0;
	for (double T = 0.0; T < 4.0 * 3600.0; T += 300.0)
	{
		FPrecipInput In = EarthUnder(0.97f, 0.f, 0.8f, 0.8f);
		In.TimeSec = T;
		const FPrecip P = PrecipFor(In);
		Most = FMath::Max(Most, P.MmPerHour);
		Showering += P.Falls() ? 1 : 0;
		++Looks;
		if (P.Falls()) { TestTrue(TEXT("and it is showers"), P.Regime == ERegime::Showers); }
	}
	AddInfo(FString::Printf(TEXT("heaped cloud: showers in %d of %d looks over four hours, at most %.1f mm/h"), Showering, Looks, Most));
	TestTrue(TEXT("showers come and go at a place over four hours"), Showering > 0 && Showering < Looks);
	TestTrue(TEXT("a shower's heart rains 4 to 12 mm an hour"), Most > 4.f && Most < 12.f);

	// A thunderstorm's cells pour.
	float Pour = 0.f;
	for (double T = 0.0; T < 4.0 * 3600.0; T += 300.0)
	{
		FPrecipInput In = EarthUnder(1.f, 0.f, 1.f, 0.8f);
		In.Sky.Kind = EStormKind::Thunder;
		In.Sky.Storm = 1.f;
		In.TimeSec = T;
		const FPrecip P = PrecipFor(In);
		if (P.MmPerHour > Pour) { Pour = P.MmPerHour; TestTrue(TEXT("a storm's heaviest is a downpour"), P.Regime == ERegime::Downpour); }
		TestTrue(TEXT("rain falls under the storm's anvil between its cells"), P.MmPerHour >= 2.f);
		TestTrue(TEXT("and the wind near the ground gusts harder than the clouds' share alone"), P.WindCmS.Size() > 0.2 * In.CloudWindCmS.Size() * 1.5);
	}
	AddInfo(FString::Printf(TEXT("thunderstorm: at most %.1f mm/h"), Pour));
	TestTrue(TEXT("a thunderstorm pours 20 mm an hour and more in its cells"), Pour > 20.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkPrecipFrozenTest, "Slonk.Weather.Precip.Frozen", SLONK_TEST_FLAGS)
bool FSlonkPrecipFrozenTest::RunTest(const FString& Parameters)
{
	using namespace SlonkPrecip;
	using namespace SlonkPrecipTestHelpers;
	// Water's range is 100 K: 0.01 of it is a degree.
	const FPrecip Snow = PrecipFor(EarthUnder(1.f, 1.f, 1.f, 0.5f, -0.05));
	const FPrecip Sleet = PrecipFor(EarthUnder(1.f, 1.f, 1.f, 0.5f, 0.012));
	const FPrecip Rain = PrecipFor(EarthUnder(1.f, 1.f, 1.f, 0.5f, 0.05));
	AddInfo(FString::Printf(TEXT("-5 C: %s; 1.2 C: %s; 5 C: %s"), *Describe(Snow), *Describe(Sleet), *Describe(Rain)));
	TestEqual(TEXT("5 degrees under freezing it snows"), Snow.Frozen, 1.f);
	TestTrue(TEXT("a little over freezing, sleet"), Sleet.Frozen > 0.2f && Sleet.Frozen < 0.8f);
	TestEqual(TEXT("5 degrees over, rain"), Rain.Frozen, 0.f);
	TestTrue(TEXT("snowflakes drift down at about a metre a second"), Snow.FlakeFallMS > 0.8f && Snow.FlakeFallMS < 1.3f);
	TestTrue(TEXT("sleet's pellets fall faster"), Sleet.FlakeFallMS > Snow.FlakeFallMS * 1.5f);
	TestTrue(TEXT("flakes near freezing are bigger clumps than in the cold"), PrecipFor(EarthUnder(1.f, 1.f, 1.f, 0.5f, -0.003)).FlakeMm > PrecipFor(EarthUnder(1.f, 1.f, 1.f, 0.5f, -0.2)).FlakeMm);
	TestEqual(TEXT("as much falls frozen as liquid"), Snow.MmPerHour, Rain.MmPerHour);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkPrecipWorldsTest, "Slonk.Weather.Precip.Worlds", SLONK_TEST_FLAGS)
bool FSlonkPrecipWorldsTest::RunTest(const FString& Parameters)
{
	using namespace SlonkPrecip;
	using namespace SlonkPrecipTestHelpers;
	const FPrecip Earth = PrecipFor(EarthUnder(1.f, 1.f, 1.f));
	// Methane under a seventh of an Earth's gravity (a Titan's): the drops hold together larger and fall slowly.
	FPrecipInput Titan = EarthUnder(1.f, 1.f, 1.f);
	Titan.Solvent = ESolvent::Methane;
	Titan.GravityCmS2 = 135.0;
	const FPrecip Methane = PrecipFor(Titan);
	AddInfo(FString::Printf(TEXT("Earth: %s; methane at 0.14 g: %s"), *Describe(Earth), *Describe(Methane)));
	TestTrue(TEXT("methane rain falls on a light world"), Methane.MmPerHour > 0.f);
	TestTrue(TEXT("in bigger drops"), Methane.DropMm > Earth.DropMm * 1.5f);
	TestTrue(TEXT("falling at a metre or two a second"), Methane.DropFallMS > 1.f && Methane.DropFallMS < 2.5f);
	TestTrue(TEXT("tinted warm"), Methane.DropColor.R > Methane.DropColor.B);
	// Sulphuric acid's drops are yellow, and heavy.
	FPrecipInput AcidIn = EarthUnder(1.f, 1.f, 1.f);
	AcidIn.Solvent = ESolvent::Acid;
	const FPrecip Acid = PrecipFor(AcidIn);
	TestTrue(TEXT("acid rain is yellow"), Acid.DropColor.B < Acid.DropColor.R * 0.7f);
	TestTrue(TEXT("and falls faster than water"), Acid.DropFallMS > Earth.DropFallMS);
	// No sea to rain from, molten rock, or no climate (a Venus's, a Mars's): nothing falls.
	for (ESolvent S : { ESolvent::None, ESolvent::Magma })
	{
		FPrecipInput In = EarthUnder(1.f, 1.f, 1.f);
		In.Solvent = S;
		TestFalse(FString::Printf(TEXT("no rain of %s"), SlonkGenome::SolventName(S)), PrecipFor(In).Falls());
	}
	FPrecipInput NoClimate = EarthUnder(1.f, 1.f, 1.f);
	NoClimate.bClimate = false;
	TestFalse(TEXT("none on a world without a climate"), PrecipFor(NoClimate).Falls());
	// Air near boiling dries the rain aloft.
	const FPrecip Hot = PrecipFor(EarthUnder(1.f, 1.f, 1.f, 0.5f, 0.95));
	AddInfo(FString::Printf(TEXT("near boiling: %s"), *Describe(Hot)));
	TestFalse(TEXT("rain dries before it reaches ground near boiling"), Hot.Falls());
	TestEqual(TEXT("and is virga"), Hot.Virga, 1.f);
	// A lava world's ash storm drops ash, grey, though no rain falls there.
	FPrecipInput Lava = EarthUnder(0.5f, 0.f, 0.5f);
	Lava.Solvent = ESolvent::Magma;
	Lava.bClimate = false;
	Lava.Sky.Kind = EStormKind::Ash;
	Lava.Sky.Storm = 0.8f;
	const FPrecip Ash = PrecipFor(Lava);
	AddInfo(FString::Printf(TEXT("under an ash plume: %s"), *Describe(Ash)));
	TestTrue(TEXT("ash falls under an ash storm"), Ash.Ash > 0.5f && Ash.MmPerHour == 0.f);
	TestTrue(TEXT("grey and dark"), Ash.FlakeColor.R < 0.3f && Ash.FlakeMm > 0.f && Ash.FlakeFallMS > 0.f);
	// A dust storm lets nothing fall, but its wind blows harder.
	FPrecipInput DustIn = EarthUnder(1.f, 1.f, 1.f);
	DustIn.Solvent = ESolvent::None;
	DustIn.Sky.Kind = EStormKind::Dust;
	DustIn.Sky.Storm = 1.f;
	const FPrecip Dust = PrecipFor(DustIn);
	TestFalse(TEXT("nothing falls in a dust storm"), Dust.Falls());
	TestTrue(TEXT("and its wind gusts"), Dust.WindCmS.Size() > Earth.WindCmS.Size() * 1.5);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkPrecipShowersTest, "Slonk.Weather.Precip.Showers", SLONK_TEST_FLAGS)
bool FSlonkPrecipShowersTest::RunTest(const FString& Parameters)
{
	using namespace SlonkPrecip;
	using namespace SlonkPrecipTestHelpers;
	const FVector Middle = FVector(0.5, -0.4, 0.77).GetSafeNormal();
	const double R = 6.371e8;
	const FVector Wind(900.0, -400.0, 0.0);
	// The more of the ground the cells may cover, the more they do.
	float Before = -1.f;
	for (float Share : { 0.1f, 0.5f, 0.9f })
	{
		float Mean = 0.f;
		for (int32 k = 0; k < 6; ++k) { Mean += ShareRaining(Middle, R, Wind, 1000.0 + k * 1700.0, 99u, Share) / 6.f; }
		AddInfo(FString::Printf(TEXT("share %.1f: %.0f%% of the ground under a cell"), Share, Mean * 100.f));
		TestTrue(FString::Printf(TEXT("a share of %.1f puts more ground under the cells than the one before"), Share), Mean > Before);
		Before = Mean;
		if (Share == 0.5f) { TestTrue(TEXT("a middling share, a tenth to a half of the ground"), Mean > 0.1f && Mean < 0.5f); }
	}
	// At a place, the field never jumps: from one second to the next it changes by less than three hundredths, so a
	// shower comes on and goes off over half a minute or more (a 10 m/s wind carries a cell's edge over a place).
	float Worst = 0.f, Low = 1.f, High = 0.f;
	float Last = ShowerAt(Middle, R, Wind, 0.0, 7u, 0.6f);
	for (double T = 1.0; T <= 2.0 * 3600.0; T += 1.0)
	{
		const float Now = ShowerAt(Middle, R, Wind, T, 7u, 0.6f);
		Worst = FMath::Max(Worst, FMath::Abs(Now - Last));
		Low = FMath::Min(Low, Now);
		High = FMath::Max(High, Now);
		Last = Now;
	}
	AddInfo(FString::Printf(TEXT("over two hours at a place: from %.2f to %.2f, at most %.4f in a second"), Low, High, Worst));
	TestTrue(TEXT("the showers change by under three hundredths in a second"), Worst < 0.03f);
	TestTrue(TEXT("and at a place over two hours a shower comes and goes"), Low < 0.1f && High > 0.6f);
	// Another world's showers are elsewhere.
	TestTrue(TEXT("each world its own showers"), ShareRaining(Middle, R, Wind, 5000.0, 1u, 0.5f) != ShareRaining(Middle, R, Wind, 5000.0, 2u, 0.5f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkPrecipHeightTest, "Slonk.Weather.Precip.Height", SLONK_TEST_FLAGS)
bool FSlonkPrecipHeightTest::RunTest(const FString& Parameters)
{
	// What falls is drawn under the clouds, and among them only where they are all about the camera (FallsAt).
	using namespace SlonkPrecip;
	const double Base = 2.0, Top = 8.0;
	FSkyOver Heaps, Sheet, Storm;
	Heaps.Cover = 1.f; Heaps.Sheet = 0.45f;
	Sheet.Cover = 1.f; Sheet.Sheet = 1.f;
	Storm = Heaps; Storm.Storm = 1.f; Storm.Kind = EStormKind::Thunder;
	for (const FSkyOver& Sky : { Heaps, Sheet, Storm })
	{
		TestEqual(TEXT("all of it at the ground"), FallsAt(0.0, Base, Top, Sky), 1.0);
		TestEqual(TEXT("and well under the clouds"), FallsAt(Base - 1.0, Base, Top, Sky), 1.0);
		TestEqual(TEXT("none over their tops"), FallsAt(Top, Base, Top, Sky), 0.0);
		bool bFalls = true;
		for (double H = 0.0; H < Top + 1.0; H += 0.05) { bFalls &= FallsAt(H + 0.05, Base, Top, Sky) <= FallsAt(H, Base, Top, Sky); }
		TestTrue(TEXT("never more of it higher up"), bFalls);
	}
	TestEqual(TEXT("none in the clear air between heaps"), FallsAt(3.0, Base, Top, Heaps), 0.0);
	TestEqual(TEXT("all of it in a whole sheet"), FallsAt(3.0, Base, Top, Sheet), 1.0);
	TestEqual(TEXT("and in a thunderstorm"), FallsAt(3.0, Base, Top, Storm), 1.0);
	FSkyOver Torn = Sheet;
	Torn.Cover = 0.8f;
	TestEqual(TEXT("not in a sheet with gaps in it"), FallsAt(3.0, Base, Top, Torn), 0.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkPrecipFxTest, "Slonk.Weather.Precip.Fx", SLONK_TEST_FLAGS)
bool FSlonkPrecipFxTest::RunTest(const FString& Parameters)
{
	using namespace SlonkPrecip;
	using namespace SlonkPrecipTestHelpers;
	FPrecipView View;
	View.CamVelWorldCmS = FVector(20000.0, 0.0, 0.0);
	const FPrecip Steady = PrecipFor(EarthUnder(1.f, 1.f, 1.f));
	const FPrecipFx F = FxFor(Steady, View);
	AddInfo(FString::Printf(TEXT("steady rain: %.0f drops a second living %.1f s (%.0f out), falling %.0f cm/s"), F.RainRate, F.RainLife, F.RainRate * F.RainLife, F.RainFall));
	TestTrue(TEXT("rain is drawn as drops, not flakes"), F.RainRate > 0.f && F.FlakeRate == 0.f);
	TestEqual(TEXT("each drop living a second and a half"), F.RainLife, DropLifeSec);
	TestTrue(TEXT("in a ball 25 m about the camera, none nearer than 2.5 m"), F.Radius == FxRadiusCm && F.Inner == FxInnerCm && F.Inner < F.Radius);
	const float Out = F.RainRate * F.RainLife;
	TestTrue(TEXT("a steady rain of 4 mm/h draws two fifths of the most (the square root of 4 over 25)"), FMath::IsNearlyEqual(Out, 0.4f * MaxDrops, 0.01f * MaxDrops));
	TestTrue(TEXT("the ball leads the camera no further than half its radius"), FMath::IsNearlyEqual(F.Lead.Size(), 0.5 * FxRadiusCm, 1.0));
	FPrecipView Riding = View;
	Riding.CarryWorldCmS = View.CamVelWorldCmS;
	TestTrue(TEXT("and not at all for a camera that rides the turning ground"), FxFor(Steady, Riding).Lead.IsNearlyZero());
	// A downpour draws more, but no more than the most.
	FPrecip Pour = Steady;
	Pour.MmPerHour = 200.f;
	const FPrecipFx FP = FxFor(Pour, View);
	TestTrue(TEXT("a downpour draws more drops"), FP.RainRate > F.RainRate);
	TestTrue(TEXT("no more than the most"), FP.RainRate * FP.RainLife <= MaxDrops + 1.f);
	// Snow is drawn as flakes, each living longer than a drop; a heavy snowfall draws the most of them.
	const FPrecipFx FS = FxFor(PrecipFor(EarthUnder(1.f, 1.f, 1.f, 0.5f, -0.05)), View);
	TestTrue(TEXT("snow is drawn as flakes"), FS.FlakeRate > 0.f && FS.RainRate == 0.f);
	TestTrue(TEXT("living longer than a drop"), FS.FlakeLife > F.RainLife);
	TestTrue(TEXT("4 mm/h of snow draws the most flakes"), FMath::IsNearlyEqual(FS.FlakeRate * FS.FlakeLife, (float)MaxFlakes, 1.f));
	// Under a deck the sun's share of its light is gone; at night none is drawn.
	FPrecipView Dark = View;
	Dark.Shade = 1.0;
	TestTrue(TEXT("drops dimmer under a deck, to two fifths"), FMath::IsNearlyEqual(FxFor(Steady, Dark).RainColor.R, F.RainColor.R * 0.4f, 1e-4f));
	const FPrecip Snow = PrecipFor(EarthUnder(1.f, 1.f, 1.f, 0.5f, -0.05));
	TestTrue(TEXT("and flakes too"), FMath::IsNearlyEqual(FxFor(Snow, Dark).FlakeColor.R, FxFor(Snow, View).FlakeColor.R * 0.4f, 1e-4f));
	Dark.Night = 1.0;
	TestFalse(TEXT("none drawn at night"), FxFor(Steady, Dark).Falls());
	// None drawn for a density of 0; nothing falling draws nothing.
	FPrecipView None = View;
	None.Density = 0.0;
	TestFalse(TEXT("none drawn at a density of 0"), FxFor(Steady, None).Falls());
	TestFalse(TEXT("nothing falling, nothing drawn"), FxFor(FPrecip(), View).Falls());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkPrecipWetnessTest, "Slonk.Weather.Precip.Wetness", SLONK_TEST_FLAGS)
bool FSlonkPrecipWetnessTest::RunTest(const FString& Parameters)
{
	using namespace SlonkPrecip;
	FPrecip Rain;
	Rain.MmPerHour = 4.f;
	FPrecip Down;
	Down.MmPerHour = 30.f;
	FPrecip Drizzle;
	Drizzle.MmPerHour = 0.3f;
	FPrecip Snow;
	Snow.MmPerHour = 2.f;
	Snow.Frozen = 1.f;
	const FPrecip None;
	// Wetted: a downpour soaks the dry ground within minutes, a steady rain within half an hour, a drizzle more slowly.
	auto After = [](float W, const FPrecip& P, double TempN, double Shade, double Sec)
	{
		for (double T = 0.0; T < Sec; T += 1.0) { W = StepWetness(W, P, TempN, Shade, 1.0); }
		return W;
	};
	TestTrue(TEXT("a downpour soaks the ground in a few minutes"), After(0.f, Down, 0.3, 1.0, 300.0) > 0.95f && After(0.f, Down, 0.3, 1.0, 30.0) < 0.5f);
	TestTrue(TEXT("a steady rain in half an hour"), After(0.f, Rain, 0.3, 1.0, 1800.0) > 0.95f && After(0.f, Rain, 0.3, 1.0, 300.0) < 0.5f);
	TestTrue(TEXT("a drizzle more slowly"), After(0.f, Drizzle, 0.3, 1.0, 1800.0) < After(0.f, Rain, 0.3, 1.0, 1800.0));
	TestTrue(TEXT("snow does not wet it"), After(0.f, Snow, -0.05, 1.0, 1800.0) == 0.f);
	// Dried once it stops: over hours in mild air, quicker in heat and sun, slower under a deck and frozen.
	const float Mild = After(1.f, None, 0.3, 0.0, 3600.0);
	TestTrue(FString::Printf(TEXT("half dry or so an hour after the rain in mild sun (%.2f)"), Mild), Mild > 0.3f && Mild < 0.8f);
	TestTrue(TEXT("dry in hot air sooner"), After(1.f, None, 0.7, 0.0, 3600.0) < Mild);
	TestTrue(TEXT("slower under a deck"), After(1.f, None, 0.3, 1.0, 3600.0) > Mild);
	TestTrue(TEXT("much slower frozen"), After(1.f, None, -0.1, 0.0, 3600.0) > 0.9f);
	TestTrue(TEXT("dry after a day"), After(1.f, None, 0.3, 0.0, 86400.0) < 0.01f);
	// The same however the time is cut.
	TestTrue(TEXT("the same in one step as in many"), FMath::IsNearlyEqual(StepWetness(0.f, Rain, 0.3, 1.0, 600.0), After(0.f, Rain, 0.3, 1.0, 600.0), 1.0e-3f));
	// Arriving somewhere: soaked under rain, dry without, snow none.
	TestTrue(TEXT("found soaked under rain, dry without"), WetnessFor(Rain) == 1.f && WetnessFor(None) == 0.f && WetnessFor(Snow) == 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkPrecipGiantTest, "Slonk.Weather.Precip.Giant", SLONK_TEST_FLAGS)
bool FSlonkPrecipGiantTest::RunTest(const FString& Parameters)
{
	using namespace SlonkPrecip;
	// A Jupiter's gravity; the decks' depths as GiantDecks.ush lays them out (0 the water clouds' bases, 1 the anvils).
	const double G = 2479.0;
	const FVector Wind(3000.0, 0.0, 0.0);
	// A zone's top deck 0.62 high, a belt's 0.3, a deep belt's 0.15, a thunderstorm's tower 0.85.
	const FPrecip OverTops = GiantPrecipFor(0.9f, 0.62f, true, 0.f, G, Wind);
	const FPrecip UnderZone = GiantPrecipFor(0.48f, 0.62f, true, 0.f, G, Wind);
	const FPrecip BeltGap = GiantPrecipFor(0.48f, 0.3f, false, 0.f, G, Wind);
	const FPrecip OverDeepBelt = GiantPrecipFor(0.3f, 0.15f, false, 0.f, G, Wind);
	const FPrecip UnderBelt = GiantPrecipFor(0.22f, 0.3f, false, 0.f, G, Wind);
	const FPrecip UnderZoneMid = GiantPrecipFor(0.22f, 0.62f, true, 0.f, G, Wind);
	const FPrecip Deep = GiantPrecipFor(0.08f, 0.3f, false, 0.f, G, Wind);
	const FPrecip StormLow = GiantPrecipFor(0.2f, 0.85f, false, 1.f, G, Wind);
	const FPrecip StormHigh = GiantPrecipFor(0.55f, 0.85f, false, 1.f, G, Wind);
	AddInfo(FString::Printf(TEXT("under a zone's deck: %s; under the belts' deck: %s; in the water clouds: %s; a storm low: %s, high: %s"),
		*Describe(UnderZone), *Describe(UnderBelt), *Describe(Deep), *Describe(StormLow), *Describe(StormHigh)));
	TestFalse(TEXT("nothing falls over the decks' tops"), OverTops.Falls());
	TestTrue(TEXT("ammonia snow falls under a zone's top deck"), UnderZone.Falls() && UnderZone.Frozen == 1.f);
	TestFalse(TEXT("but not at that height in a belt, where there is no deck over it"), BeltGap.Falls());
	TestFalse(TEXT("nor over a deep belt's low tops"), OverDeepBelt.Falls());
	TestTrue(TEXT("a belt's deck snows under it"), UnderBelt.Falls() && UnderBelt.Frozen == 1.f);
	TestTrue(TEXT("and the belts' deck under a zone's snows under it too"), UnderZoneMid.Falls() && UnderZoneMid.Frozen == 1.f);
	TestTrue(TEXT("water rains under the water clouds' tops"), Deep.Falls() && Deep.Frozen == 0.f && Deep.DropMm > 0.f);
	TestTrue(TEXT("a thunderstorm pours low in its tower"), StormLow.MmPerHour > 20.f && StormLow.Regime == ERegime::Downpour);
	TestTrue(TEXT("and hails high in it, falling fast"), StormHigh.Frozen == 1.f && StormHigh.FlakeFallMS > UnderZone.FlakeFallMS * 3.f);
	TestTrue(TEXT("its gusts blow harder than the calm decks' air"), StormLow.WindCmS.Size() > Deep.WindCmS.Size());
	return true;
}

#endif
