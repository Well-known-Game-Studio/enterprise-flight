// Slonk - automation tests for the auroras (Aurora.h): each world's magnetic field from what it is, each star's
// activity from its class and kind, the ovals the two make and how they change with the wind, the field and the clock,
// and an ion storm's ring laid on them. Under "Slonk.Aurora."; tools/run_tests.sh runs them headless.

#include "Misc/AutomationTest.h"
#include "../Aurora.h"
#include "../PlanetBody.h"
#include "../PlanetWeather.h"
#include "../SpaceWeather.h"
#include "../StarSystem.h"

#if WITH_DEV_AUTOMATION_TESTS

#ifndef SLONK_TEST_FLAGS
#define SLONK_TEST_FLAGS (EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
#endif

namespace SlonkAuroraTestHelpers
{
	/** A spin of a day so many hours long, degrees a second. */
	float AurTestSpin(float Hours) { return 360.f / (Hours * 3600.f); }
	/** An Earth's auroras: its field, the Sun at 1 AU. */
	FAuroraSpec AurTestEarth(float Strength = 1.f, float Wind = 1.f, float Au = 1.f)
	{
		FMagneticField F; F.Strength = Strength;
		FStarActivity S; S.Wind = Wind; S.CycleYears = 0.f; S.CycleDepth = 0.f;
		return SlonkAurora::Make(F, S, Au, EPlanetArchetype::Terrestrial, true, 0.f, FLinearColor(0.55f, 0.32f, 1.f), 8.5f, 7u);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkAuroraFieldsTest, "Slonk.Aurora.Fields", SLONK_TEST_FLAGS)

bool FSlonkAuroraFieldsTest::RunTest(const FString& Parameters)
{
	// A world's field from what it is: an Earth's about the Earth's, a little tilted; none on a Venus, a Mars, a moon, a
	// small world or a slow one; a locked world's weak; a giant's strong, an ice giant's tilted far over and off centre; a
	// strange world now and then without one (never one near home). The same world always has the same field.
	using namespace SlonkAuroraTestHelpers;
	int32 EarthsOk = 0, Strange0Lost = 0, Strange1Lost = 0, GiantsOk = 0, IceOk = 0, LockedWeak = 0;
	float SlowMax = 0.f, MidMean = 0.f, FastMean = 0.f;
	const int32 N = 200;
	for (int32 i = 0; i < N; ++i)
	{
		const uint32 Hash = 0x9E3779B9u * (uint32)(i + 1);
		const FMagneticField E = SlonkAurora::FieldFor(EPlanetArchetype::Terrestrial, 6371.f, AurTestSpin(24.f), false, 0.f, Hash);
		EarthsOk += E.Strength >= 0.55f && E.Strength <= 1.45f && E.TiltDeg() >= 2.9f && E.TiltDeg() <= 15.1f && E.Offset.IsNearlyZero() ? 1 : 0;
		Strange0Lost += E.HasField() ? 0 : 1;
		Strange1Lost += SlonkAurora::FieldFor(EPlanetArchetype::Ocean, 6371.f, AurTestSpin(24.f), false, 1.f, Hash).HasField() ? 0 : 1;
		SlowMax = FMath::Max(SlowMax, SlonkAurora::FieldFor(EPlanetArchetype::Terrestrial, 6371.f, AurTestSpin(2500.f), false, 0.f, Hash).Strength);
		MidMean += SlonkAurora::FieldFor(EPlanetArchetype::Terrestrial, 6371.f, AurTestSpin(400.f), false, 0.f, Hash).Strength / N;
		FastMean += E.Strength / N;
		LockedWeak += SlonkAurora::FieldFor(EPlanetArchetype::Terrestrial, 6371.f, 0.f, true, 0.6f, Hash).Strength < 0.65f ? 1 : 0;
		const FMagneticField G = SlonkAurora::FieldFor(EPlanetArchetype::GasGiant, 60000.f, AurTestSpin(10.f), false, 0.f, Hash);
		GiantsOk += G.Strength >= 0.69f && G.Strength <= 16.1f && G.TiltDeg() <= 12.1f ? 1 : 0;
		const FMagneticField I = SlonkAurora::FieldFor(EPlanetArchetype::IceGiant, 25000.f, AurTestSpin(16.f), false, 0.f, Hash);
		IceOk += I.TiltDeg() >= 44.9f && I.TiltDeg() <= 60.1f && I.Offset.Size() >= 0.249f && I.Offset.Size() <= 0.551f && I.Strength >= 0.3f && I.Strength <= 0.9f ? 1 : 0;
		for (EPlanetArchetype K : { EPlanetArchetype::Venus, EPlanetArchetype::Mars, EPlanetArchetype::Moon })
		{
			if (SlonkAurora::FieldFor(K, 6000.f, AurTestSpin(24.f), false, 0.f, Hash).HasField()) { AddError(FString::Printf(TEXT("a field on a world of kind %d"), (int32)K)); }
		}
		if (SlonkAurora::FieldFor(EPlanetArchetype::Terrestrial, 3000.f, AurTestSpin(24.f), false, 0.f, Hash).HasField()) { AddError(TEXT("a field on a world of 3000 km")); }
	}
	AddInfo(FString::Printf(TEXT("Earths %d/%d in range; giants %d, ice giants %d; strange worlds that lost theirs %d at 0, %d at 1; mean field %.2f at a 24-hour day, %.2f at 400 hours, at most %.3f at 2500"),
		EarthsOk, N, GiantsOk, IceOk, Strange0Lost, Strange1Lost, FastMean, MidMean, SlowMax));
	TestEqual(TEXT("every Earth's field about the Earth's, a little tilted, centred"), EarthsOk, N);
	TestEqual(TEXT("every gas giant's strong and near its spin axis"), GiantsOk, N);
	TestEqual(TEXT("every ice giant's tilted far over and set off its centre"), IceOk, N);
	TestEqual(TEXT("no world near home without one"), Strange0Lost, 0);
	TestTrue(TEXT("some strange worlds without one (a frozen core)"), Strange1Lost > N / 7 && Strange1Lost < N / 2);
	TestTrue(TEXT("none on a world with a hundred-day day"), SlowMax < 0.021f);
	TestTrue(TEXT("weaker on a slower world"), MidMean < FastMean * 0.8f && MidMean > 0.05f);
	TestEqual(TEXT("a locked world's weak"), LockedWeak, N);
	const FMagneticField A = SlonkAurora::FieldFor(EPlanetArchetype::Ocean, 6000.f, AurTestSpin(30.f), false, 0.4f, 1234u);
	const FMagneticField B = SlonkAurora::FieldFor(EPlanetArchetype::Ocean, 6000.f, AurTestSpin(30.f), false, 0.4f, 1234u);
	TestTrue(TEXT("the same world, the same field"), A.Strength == B.Strength && A.Axis == B.Axis);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkAuroraStarsTest, "Slonk.Aurora.Stars", SLONK_TEST_FLAGS)

bool FSlonkAuroraStarsTest::RunTest(const FString& Parameters)
{
	// Each star's activity from its class and kind: a G star's wind about the Sun's and its cycle about eleven years; an
	// M dwarf flaring several times a day; an A star and a white dwarf quiet; a young star's wind a hundred times the
	// Sun's; a black hole none. The cycle swings the wind and comes round.
	const FStarActivity G = SlonkAurora::ActivityFor(EStarClass::G, EStellarKind::Ordinary, 11u);
	const FStarActivity M = SlonkAurora::ActivityFor(EStarClass::M, EStellarKind::Ordinary, 11u);
	const FStarActivity A = SlonkAurora::ActivityFor(EStarClass::A, EStellarKind::Ordinary, 11u);
	const FStarActivity D = SlonkAurora::ActivityFor(EStarClass::WhiteDwarf, EStellarKind::Ordinary, 11u);
	const FStarActivity Y = SlonkAurora::ActivityFor(EStarClass::K, EStellarKind::YoungTTauri, 11u);
	const FStarActivity P = SlonkAurora::ActivityFor(EStarClass::K, EStellarKind::ClosePair, 11u);
	const FStarActivity B = SlonkAurora::ActivityFor(EStarClass::G, EStellarKind::BlackHole, 11u);
	AddInfo(FString::Printf(TEXT("winds: G %.2f (a %.1f-year cycle), M %.2f (%.1f flares a day), A %.3f, white dwarf %.4f, young %.0f, close pair %.1f, black hole %.1f"),
		G.Wind, G.CycleYears, M.Wind, M.FlaresPerDay, A.Wind, D.Wind, Y.Wind, P.Wind, B.Wind));
	TestTrue(TEXT("a G star's wind about the Sun's, its cycle about eleven years"), G.Wind >= 0.8f && G.Wind <= 1.2f && G.CycleYears >= 8.f && G.CycleYears <= 14.f);
	TestTrue(TEXT("an M dwarf flares several times a day"), M.FlaresPerDay >= 2.f);
	TestTrue(TEXT("an A star and a white dwarf quiet"), A.Wind < 0.1f && D.Wind < 0.01f && A.CycleYears == 0.f && A.FlaresPerDay == 0.f);
	TestTrue(TEXT("a young star's wind a hundred times the Sun's and more"), Y.Wind >= 80.f && Y.FlaresPerDay >= 10.f);
	TestTrue(TEXT("a close pair spun up"), P.Wind > G.Wind * 3.f);
	TestTrue(TEXT("a black hole blows none"), B.Wind == 0.f);
	const double YearS = 3.15576e7, Period = G.CycleYears * YearS;
	float Lo = 2.f, Hi = -2.f;
	for (int32 i = 0; i < 64; ++i) { const float C = G.CycleAt(Period * i / 64.0); Lo = FMath::Min(Lo, C); Hi = FMath::Max(Hi, C); }
	TestTrue(TEXT("the cycle swings from its minimum to its maximum"), Lo < -0.95f && Hi > 0.95f);
	TestTrue(TEXT("and comes round"), FMath::Abs(G.CycleAt(1.0e7) - G.CycleAt(1.0e7 + Period)) < 1.0e-3f);
	TestTrue(TEXT("the wind harder at the cycle's maximum"), G.WindAt(Period * (0.25 - G.CyclePhase)) > G.Wind * 1.2f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkAuroraOvalsTest, "Slonk.Aurora.Ovals", SLONK_TEST_FLAGS)

bool FSlonkAuroraOvalsTest::RunTest(const FString& Parameters)
{
	// The ovals an Earth's field and the Sun's wind make: the magnetopause ten radii out, the ovals about 72 degrees of
	// magnetic latitude, nearer the pole by day and wider by night. A harder wind or a weaker field pushes them toward the
	// equator: an M dwarf's close in, a young star's far more; an A star's thin wind leaves them faint, near the pole. A
	// giant's glow without any wind, a rocky world's not. Substorms every few hours, smooth, and one kicked off at will.
	// Colours from the air; the layer 90 to 400 km up on an Earth.
	using namespace SlonkAuroraTestHelpers;
	TestTrue(TEXT("the Earth's magnetopause ten radii out"), FMath::IsNearlyEqual(SlonkAurora::StandoffRadii(1.f, 1.f), 10.f, 0.01f));
	TestTrue(TEXT("its field lines from 18.4 degrees off the pole"), FMath::IsNearlyEqual(FMath::RadiansToDegrees(SlonkAurora::OvalColatitude(10.f)), 18.43f, 0.05f));
	const FAuroraSpec Earth = AurTestEarth();
	const FAuroraNow EN = SlonkAurora::At(Earth, 0.0);
	const float EarthLat = SlonkAurora::OvalLatitudeDeg(EN);
	AddInfo(FString::Printf(TEXT("Earth: ovals at %.1f degrees (day %.1f, night %.1f), half-widths %.1f and %.1f degrees, brightness %.2f, %.0f-%.0f km"), EarthLat,
		90.f - FMath::RadiansToDegrees(EN.ColatDay), 90.f - FMath::RadiansToDegrees(EN.ColatNight), FMath::RadiansToDegrees(EN.WidthDay), FMath::RadiansToDegrees(EN.WidthNight),
		EN.Brightness, Earth.BottomKm, Earth.TopKm));
	TestTrue(TEXT("an Earth's on, its ovals between 65 and 76 degrees"), Earth.bOn && EarthLat > 65.f && EarthLat < 76.f);
	TestTrue(TEXT("nearer the pole by day, wider by night"), EN.ColatNight > EN.ColatDay && EN.WidthNight > EN.WidthDay * 1.5f);
	TestTrue(TEXT("as bright as the Earth's"), FMath::IsNearlyEqual(EN.Brightness, 1.f, 0.35f));
	TestTrue(TEXT("the layer 90 to 400 km up"), FMath::IsNearlyEqual(Earth.BottomKm, 90.f, 2.f) && FMath::IsNearlyEqual(Earth.TopKm, 400.f, 2.f));
	float Last = 91.f; bool bDown = true;
	for (float Wind : { 0.1f, 1.f, 10.f, 100.f, 1000.f }) { const float L = SlonkAurora::OvalLatitudeDeg(SlonkAurora::At(AurTestEarth(1.f, Wind), 0.0)); bDown &= L < Last; Last = L; }
	TestTrue(TEXT("a harder wind pushes them toward the equator"), bDown);
	TestTrue(TEXT("and so does a weaker field"), SlonkAurora::OvalLatitudeDeg(SlonkAurora::At(AurTestEarth(0.2f), 0.0)) < EarthLat - 3.f);
	const FAuroraSpec MDwarf = AurTestEarth(1.f, 2.f, 0.12f);
	const FAuroraSpec Young = AurTestEarth(1.f, 300.f, 0.3f);
	const FAuroraSpec AStar = AurTestEarth(1.f, 0.05f, 2.6f);
	const float ML = SlonkAurora::OvalLatitudeDeg(SlonkAurora::At(MDwarf, 0.0)), YL = SlonkAurora::OvalLatitudeDeg(SlonkAurora::At(Young, 0.0)), AL = SlonkAurora::OvalLatitudeDeg(SlonkAurora::At(AStar, 0.0));
	AddInfo(FString::Printf(TEXT("an M dwarf's world: %.1f degrees, brightness %.2f; a young star's: %.1f, %.2f; an A star's: %.1f, %.2f"),
		ML, SlonkAurora::At(MDwarf, 0.0).Brightness, YL, SlonkAurora::At(Young, 0.0).Brightness, AL, SlonkAurora::At(AStar, 0.0).Brightness));
	TestTrue(TEXT("an M dwarf's world's ovals well toward the equator"), ML < EarthLat - 5.f);
	TestTrue(TEXT("a young star's further still"), YL < ML - 5.f && YL < 58.f);
	TestTrue(TEXT("an A star's faint and near the pole"), AL > EarthLat + 2.f && SlonkAurora::At(AStar, 0.0).Brightness < 0.6f);
	FMagneticField GF; GF.Strength = 10.f;
	FStarActivity None; None.Wind = 0.f; None.CycleYears = 0.f;
	TestTrue(TEXT("a gas giant's glow without any wind"), SlonkAurora::Make(GF, None, 5.f, EPlanetArchetype::GasGiant, true, 0.f, FLinearColor::White, 27.f, 1u).bOn);
	TestFalse(TEXT("a rocky world's not"), SlonkAurora::Make(GF, None, 1.f, EPlanetArchetype::Terrestrial, true, 0.f, FLinearColor::White, 8.5f, 1u).bOn);
	TestFalse(TEXT("none without a field"), SlonkAurora::Make(FMagneticField(), FStarActivity(), 1.f, EPlanetArchetype::Terrestrial, true, 0.f, FLinearColor::White, 8.5f, 1u).bOn);
	TestFalse(TEXT("none without air"), SlonkAurora::Make(GF, FStarActivity(), 1.f, EPlanetArchetype::Terrestrial, false, 0.f, FLinearColor::White, 8.5f, 1u).bOn);

	// Substorms over three days: every few hours, rising and falling smoothly.
	// (Counted once each as it passes 0.2, not again till it has faded under 0.15; and the midnight bulge the material
	// draws from the substorm's strength and spread, which must move as smoothly.)
	int32 Onsets = 0; float MaxStep = 0.f, MaxBulge = 0.f, Prev = 0.f, PrevBulge = 0.f; bool bAgeOk = true; bool bAbove = false;
	for (int32 m = 0; m < 3 * 24 * 60; ++m)
	{
		const FAuroraNow Nw = SlonkAurora::At(Earth, m * 60.0);
		const float Bulge = Nw.Substorm * (1.f - 0.5f * Nw.SubstormAge);
		if (m > 0) { MaxStep = FMath::Max(MaxStep, FMath::Abs(Nw.Substorm - Prev)); MaxBulge = FMath::Max(MaxBulge, FMath::Abs(Bulge - PrevBulge)); }
		Prev = Nw.Substorm; PrevBulge = Bulge;
		if (!bAbove && Nw.Substorm > 0.2f) { ++Onsets; bAbove = true; }
		if (Nw.Substorm < 0.15f) { bAbove = false; }
		bAgeOk &= Nw.SubstormAge >= 0.f && Nw.SubstormAge <= 1.f;
	}
	AddInfo(FString::Printf(TEXT("substorms: %d in three days, the most one moved in a minute %.3f, its midnight bulge %.3f"), Onsets, MaxStep, MaxBulge));
	TestTrue(TEXT("a substorm every three hours or so"), Onsets >= 20 && Onsets <= 28);
	// (Its onset is ten minutes long: at most about 0.15 of its strength a minute.)
	TestTrue(TEXT("each rising and falling smoothly"), MaxStep < 0.2f && MaxBulge < 0.2f && bAgeOk);
	// A substorm kicked off on a world with none of its own due (its substorms a lifetime apart).
	FAuroraSpec Calm = Earth; Calm.SubstormEvery = 1.0e9f;
	FAuroraSpec Kicked = Calm; Kicked.KickTime = 5000.0; Kicked.KickStrength = 1.f;
	TestTrue(TEXT("a substorm kicked off breaks out in minutes"), SlonkAurora::At(Kicked, 5000.0 + 900.0).Substorm > 0.65f && SlonkAurora::At(Calm, 5900.0).Substorm < 0.01f);
	TestTrue(TEXT("and swells the night side's oval and brightens it"), SlonkAurora::At(Kicked, 6200.0).WidthNight > SlonkAurora::At(Calm, 6200.0).WidthNight * 1.3f
		&& SlonkAurora::At(Kicked, 6200.0).Brightness > SlonkAurora::At(Calm, 6200.0).Brightness * 1.5f);

	// Colours: an Earth's green over red, a gas giant's pink, a strange world's its charged air's.
	TestTrue(TEXT("an Earth's main line green, its top red"), Earth.Main.G > Earth.Main.R && Earth.Main.G > Earth.Main.B && Earth.High.R > Earth.High.G);
	const FAuroraSpec Giant = SlonkAurora::Make(GF, FStarActivity(), 5.f, EPlanetArchetype::GasGiant, true, 0.f, FLinearColor::White, 27.f, 1u);
	TestTrue(TEXT("a gas giant's pink"), Giant.Main.R > Giant.Main.G && Giant.Main.B > Giant.Main.G);
	const FLinearColor Violet(0.55f, 0.32f, 1.f);
	const FAuroraSpec Strange = SlonkAurora::Make(GF, FStarActivity(), 1.f, EPlanetArchetype::Terrestrial, true, 1.f, Violet, 8.5f, 1u);
	TestTrue(TEXT("a strange world's its charged air's"), FMath::IsNearlyEqual(Strange.Main.R, Violet.R, 0.01f) && FMath::IsNearlyEqual(Strange.Main.B, Violet.B, 0.01f));
	TestTrue(TEXT("a world near home's its air's own"), AurTestEarth().Main.Equals(SlonkAurora::Make(GF, FStarActivity(), 1.f, EPlanetArchetype::Terrestrial, true, 0.f, Violet, 8.5f, 1u).Main));
	TestTrue(TEXT("described"), SlonkAurora::Describe(Earth, 0.0).Contains(TEXT("magnetopause")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkAuroraFlaresTest, "Slonk.Aurora.Flares", SLONK_TEST_FLAGS)

bool FSlonkAuroraFlaresTest::RunTest(const FString& Parameters)
{
	// Each star flares as often as its kind does, the strong ones seldom; the same star's are the same whenever they are
	// asked for; an A star has none. The strongest throw off ejections, which reach a world in the plane of its worlds about
	// one time in four and hardly ever one over its pole; a day or so on their way to a world where the Earth is, hours to a
	// red dwarf's. What is on a world and on its way to it at a time is what a look through every flare there ever was finds.
	using namespace SlonkSpaceWeather;
	const double Day = 86400.0, Year = 365.25 * Day;
	const FStarActivity G = SlonkAurora::ActivityFor(EStarClass::G, EStellarKind::Ordinary, 11u);
	const FStarActivity M = SlonkAurora::ActivityFor(EStarClass::M, EStellarKind::Ordinary, 11u);
	const FStarActivity A = SlonkAurora::ActivityFor(EStarClass::A, EStellarKind::Ordinary, 11u);
	TArray<FStarFlare> Flares, Again;
	FlaresBetween(A, 0.0, 100.0 * Year, Flares);
	TestEqual(TEXT("an A star never flares"), Flares.Num(), 0);
	FlaresBetween(FStarActivity(), 0.0, 100.0 * Year, Flares);
	TestEqual(TEXT("nor a star with nothing rolled for it"), Flares.Num(), 0);
	struct FC { const TCHAR* Name; const FStarActivity& S; double Au; double Years; };
	for (const FC& C : { FC{ TEXT("a G star"), G, 1.0, 60.0 }, FC{ TEXT("an M dwarf"), M, 0.12, 12.0 } })
	{
		const double To = C.Years * Year;
		FlaresBetween(C.S, 0.0, To, Flares);
		const double PerDay = Flares.Num() / (C.Years * 365.25);
		int32 Thrown = 0, Strong = 0, InPlane = 0, OverPole = 0; double Least = 1.0e9, Most = 0.0; bool bOrder = true;
		TArray<FWorldStorm> All;
		const FVector Way = FVector(0.6, -0.8, 0.0);
		for (int32 i = 0; i < Flares.Num(); ++i)
		{
			const FStarFlare& F = Flares[i];
			bOrder &= i == 0 || F.TimeS >= Flares[i - 1].TimeS;
			Strong += F.Strength > 0.7f;
			if (!F.bEjection) { continue; }
			++Thrown;
			FWorldStorm W;
			if (Reaches(F, FVector::UpVector, C.Au, W)) { ++OverPole; }
			if (Reaches(F, Way, C.Au, W)) { ++InPlane; All.Add(W); const double H = (W.ArrivesS - W.LeftS) / 3600.0; Least = FMath::Min(Least, H); Most = FMath::Max(Most, H); }
		}
		AddInfo(FString::Printf(TEXT("%s: %.2f flares a day (%.2f asked), 1 in %.1f strong, 1 in %.1f throws one off; %.0f%% of those reach a world in the plane, %.0f%% one over the pole; one every %.0f days, %.0f to %.0f hours on their way"),
			C.Name, PerDay, C.S.FlaresPerDay, Flares.Num() / FMath::Max(Strong, 1.0), Flares.Num() / FMath::Max(Thrown, 1.0), 100.0 * InPlane / FMath::Max(Thrown, 1), 100.0 * OverPole / FMath::Max(Thrown, 1),
			C.Years * 365.25 / FMath::Max(InPlane, 1), Least, Most));
		TestTrue(FString(C.Name) + TEXT(": as often as asked"), FMath::Abs(PerDay / FMath::Min(C.S.FlaresPerDay, 6.f) - 1.0) < 0.05 && bOrder);
		TestTrue(FString(C.Name) + TEXT(": the strong ones seldom"), Strong > 0 && Strong * 4 < Flares.Num() && Thrown > Strong && Thrown * 3 < Flares.Num() * 2);
		TestTrue(FString(C.Name) + TEXT(": about one in four reaches a world in the plane"), InPlane > Thrown * 0.15 && InPlane < Thrown * 0.4);
		TestTrue(FString(C.Name) + TEXT(": hardly any one over the pole"), OverPole * 6 < InPlane);
		TestTrue(FString(C.Name) + TEXT(": hours or days on their way"), C.Au > 0.5 ? Least > 12.0 && Most < 72.0 : Least > 1.0 && Most < 9.0);
		// The same asked for in pieces.
		int32 Count = 0; bool bSame = true;
		for (int32 k = 0; k < 97; ++k)
		{
			FlaresBetween(C.S, To * k / 97.0, To * (k + 1) / 97.0, Again);
			for (const FStarFlare& F : Again) { bSame &= Flares.IsValidIndex(Count) && Flares[Count].TimeS == F.TimeS && Flares[Count].Strength == F.Strength; ++Count; }
		}
		TestTrue(FString(C.Name) + TEXT(": the same asked for in pieces"), bSame && Count == Flares.Num());
		// What StormsFor finds at a time is all there is; and what blows goes up and down smoothly.
		int32 Missed = 0, Seen = 0; float Prev = 0.f, Step = 0.f;
		for (int32 k = 0; k < 4000; ++k)
		{
			const double T = 30.0 * Day + (To - 30.0 * Day) * k / 4000.0;
			TArray<FWorldStorm> Now; StormsFor(C.S, Way, C.Au, T, Now);
			int32 Want = 0; for (const FWorldStorm& W : All) { Want += W.LeftS < T && W.ArrivesS + W.LastsS > T; }
			Missed += Want != Now.Num(); Seen += Want;
		}
		for (int32 m = 0; m < 200 * 24 * 60; m += 2)
		{
			TArray<FWorldStorm> Now; StormsFor(C.S, Way, C.Au, 40.0 * Day + m * 60.0, Now);
			const float B = StrengthNow(Now, 40.0 * Day + m * 60.0);
			if (m > 0) { Step = FMath::Max(Step, FMath::Abs(B - Prev)); }
			Prev = B;
		}
		TestTrue(FString(C.Name) + TEXT(": none missed"), Missed == 0 && Seen > 0);
		TestTrue(FString(C.Name) + TEXT(": up and down smoothly"), Step < 0.12f);
	}
	// More of them thrown off at the cycle's maximum than at its minimum.
	int32 AtMax = 0, AtMin = 0;
	FlaresBetween(G, 0.0, 400.0 * Year, Flares);
	for (const FStarFlare& F : Flares) { if (F.bEjection) { const float C = G.CycleAt(F.TimeS); AtMax += C > 0.7f; AtMin += C < -0.7f; } }
	TestTrue(TEXT("more at the cycle's maximum"), AtMax > AtMin * 2);
	AddInfo(FString::Printf(TEXT("thrown off in 400 years near the cycle's maxima %d, near its minima %d"), AtMax, AtMin));
	TestEqual(TEXT("said as it would be said"), Say(20.0 * 60.0) + TEXT(", ") + Say(3600.0) + TEXT(", ") + Say(9.2 * 3600.0) + TEXT(", ") + Say(30.0 * 3600.0) + TEXT(", ") + Say(3.1 * Day), FString(TEXT("20 minutes, one hour, nine hours, 30 hours, three days")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkAuroraStormTest, "Slonk.Aurora.Storm", SLONK_TEST_FLAGS)

bool FSlonkAuroraStormTest::RunTest(const FString& Parameters)
{
	// A storm from its star takes an Earth's ovals toward the equator, the harder the further, and brightens them; with none
	// blowing nothing is changed; a world whose field is crushed already is left with some of it.
	using namespace SlonkAuroraTestHelpers;
	const FAuroraSpec Earth = AurTestEarth();
	const FAuroraNow Q = SlonkAurora::At(Earth, 777.0), Z = SlonkAurora::At(Earth, 777.0, 0.f);
	TestTrue(TEXT("no storm, nothing changed"), Q.ColatNight == Z.ColatNight && Q.Brightness == Z.Brightness && Q.Pressure == Z.Pressure && Z.Storm == 0.f);
	float Last = SlonkAurora::OvalLatitudeDeg(Q), LastBright = Q.Brightness; bool bDown = true, bBright = true, bSmooth = true;
	for (int32 i = 1; i <= 50; ++i)
	{
		const FAuroraNow N = SlonkAurora::At(Earth, 777.0, i / 50.f);
		const float L = SlonkAurora::OvalLatitudeDeg(N);
		bDown &= L < Last; bBright &= N.Brightness > LastBright; bSmooth &= Last - L < 2.f;
		Last = L; LastBright = N.Brightness;
	}
	const FAuroraNow Half = SlonkAurora::At(Earth, 777.0, 0.5f), Great = SlonkAurora::At(Earth, 777.0, 1.f);
	AddInfo(FString::Printf(TEXT("an Earth's ovals: quiet %.1f degrees, half a storm %.1f, the greatest %.1f (%.1f at midnight, %.1f its edge); brightness %.2f, %.2f, %.2f"), SlonkAurora::OvalLatitudeDeg(Q),
		SlonkAurora::OvalLatitudeDeg(Half), SlonkAurora::OvalLatitudeDeg(Great), 90.f - FMath::RadiansToDegrees(Great.ColatNight), 90.f - FMath::RadiansToDegrees(Great.ColatNight + Great.WidthNight),
		Q.Brightness, Half.Brightness, Great.Brightness));
	TestTrue(TEXT("the harder it blows the nearer the equator, without a jump"), bDown && bSmooth);
	TestTrue(TEXT("and the brighter"), bBright && Great.Brightness > Q.Brightness * 3.f);
	TestTrue(TEXT("the greatest takes them to about fifty degrees"), Last > 46.f && Last < 57.f);
	for (const FAuroraSpec& W : { AurTestEarth(1.f, 2.f, 0.12f), AurTestEarth(1.f, 300.f, 0.1f), AurTestEarth(0.05f, 300.f, 0.1f) })
	{
		const FAuroraNow Calm = SlonkAurora::At(W, 777.0), Blown = SlonkAurora::At(W, 777.0, 1.f);
		AddInfo(FString::Printf(TEXT("a world pressed %.0f times as hard: %.1f degrees, under a storm %.1f"), Calm.Pressure, SlonkAurora::OvalLatitudeDeg(Calm), SlonkAurora::OvalLatitudeDeg(Blown)));
		TestTrue(TEXT("a world close in: no nearer the pole for it, and not over the equator"), Blown.ColatNight >= Calm.ColatNight && (Blown.ColatNight + Blown.WidthNight * 0.5f < 0.5f * PI || Blown.Standoff >= Calm.Standoff));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkAuroraIonRingTest, "Slonk.Aurora.IonRing", SLONK_TEST_FLAGS)

bool FSlonkAuroraIonRingTest::RunTest(const FString& Parameters)
{
	// An ion storm's ring lies on the world's auroral ovals: tilted with its field, and gone on a world with none.
	const int32 W = 512, H = 256;
	auto Map = [&](const FVector& Axis, float Colat, TArray<FColor>& Out)
	{
		FPlanetWeatherSpec Spec;
		Spec.Seed = FVector(2.3, 5.9, 8.1);
		Spec.Storms = EStormKind::Ion;
		Spec.StormAmount = 0.7f;
		Spec.MagAxis = Axis;
		Spec.OvalColat = Colat;
		SlonkWeather::Generate(Spec, W, H, Out);
	};
	// The mean storm round a ring of colatitude Colat about an axis.
	auto Ring = [&](const TArray<FColor>& M, const FVector& Axis, float Colat)
	{
		const FVector E = FVector::CrossProduct(Axis, FMath::Abs(Axis.Z) < 0.9 ? FVector::ZAxisVector : FVector::XAxisVector).GetSafeNormal(), F = FVector::CrossProduct(Axis, E);
		double S = 0.0;
		for (int32 k = 0; k < 360; ++k)
		{
			const double A = k * UE_DOUBLE_TWO_PI / 360.0;
			float St = 0.f;
			const FVector Dir = Axis * FMath::Cos(Colat) + (E * FMath::Cos(A) + F * FMath::Sin(A)) * FMath::Sin(Colat);
			SlonkWeather::StormAt(M, W, H, Dir, St);
			float St2 = 0.f;
			SlonkWeather::StormAt(M, W, H, -Axis * FMath::Cos(Colat) + (E * FMath::Cos(A) + F * FMath::Sin(A)) * FMath::Sin(Colat), St2);
			S += 0.5 * (St + St2);
		}
		return S / 360.0;
	};
	const FVector Tilted = FVector(FMath::Sin(FMath::DegreesToRadians(35.f)), 0.f, FMath::Cos(FMath::DegreesToRadians(35.f)));
	TArray<FColor> Straight, Tilt, NoField;
	Map(FVector::ZAxisVector, 0.37f, Straight);
	Map(Tilted, 0.37f, Tilt);
	Map(FVector::ZAxisVector, 0.f, NoField);
	const double OnTilted = Ring(Tilt, Tilted, 0.37f), OffTilted = Ring(Tilt, FVector::ZAxisVector, 0.37f), OnStraight = Ring(Straight, FVector::ZAxisVector, 0.37f), Gone = Ring(NoField, FVector::ZAxisVector, 0.37f);
	AddInfo(FString::Printf(TEXT("the ring: %.3f on a tilted field's oval, %.3f where an upright one's would be; %.3f on an upright field's; %.3f with no field"), OnTilted, OffTilted, OnStraight, Gone));
	TestTrue(TEXT("the ring tilted with the field"), OnTilted > OffTilted * 1.4);
	TestTrue(TEXT("as strong as an upright field's"), FMath::Abs(OnTilted - OnStraight) < 0.25 * OnStraight);
	TestTrue(TEXT("gone with no field"), Gone < OnStraight * 0.6);
	return true;
}

#endif
