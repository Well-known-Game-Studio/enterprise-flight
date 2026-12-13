// Slonk - automation tests for the clouds' organisation's regimes as the CPU reads them (PlanetWeather.h's
// SlonkWeather::OrgRegimes, CloudOrg.ush's numbers): where closed cells, open cells and streets may form, and where
// none may. Under "Slonk.Clouds."; tools/run_tests.sh runs them headless.

#include "Misc/AutomationTest.h"
#include "../PlanetWeather.h"

#if WITH_DEV_AUTOMATION_TESTS

#ifndef SLONK_TEST_FLAGS
#define SLONK_TEST_FLAGS (EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
#endif

namespace SlonkCloudOrgTestHelpers
{
	/** The shell's field for a cover c (0..1, its smoothstep's inverse near enough: the field 0.43 to 0.64 over it). */
	float FieldForCover(float C)
	{
		// (Bisection on smoothstep(0, 1, e) = C, the field 0.43 + 0.21 e.)
		float Lo = 0.f, Hi = 1.f;
		for (int32 I = 0; I < 40; ++I)
		{
			const float Mid = 0.5f * (Lo + Hi);
			(FMath::SmoothStep(0.f, 1.f, Mid) < C ? Lo : Hi) = Mid;
		}
		return 0.43f + 0.21f * 0.5f * (Lo + Hi);
	}

	/** A marine deck over a cool sea, out of any storm, the ground known: the closed cells' place. */
	SlonkWeather::FOrgPlace CoolSeaDeck()
	{
		SlonkWeather::FOrgPlace P;
		P.Field = FieldForCover(0.95f);
		P.Type = 0.45f;
		P.WindSpeed = 0.3f;
		P.Land = 0.f;
		P.Warm = 0.1f;
		P.LandUp = 0.f;
		P.WarmUp = 0.1f;
		P.Sinks = 0.7f;
		P.LatitudeRad = FMath::DegreesToRadians(25.f);
		P.bGroundKnown = true;
		return P;
	}

	/** Heaped cold air over a mid-latitude sea, the wind from the pole, broken cloud: the open cells' place. */
	SlonkWeather::FOrgPlace ColdSector()
	{
		SlonkWeather::FOrgPlace P;
		P.Field = FieldForCover(0.6f);
		P.Type = 0.1f;
		P.WindSpeed = 0.5f;
		P.TowardEquator = 1.f;
		P.Land = 0.f;
		P.Warm = 0.15f;
		P.LandUp = 0.f;
		P.WarmUp = 0.15f;
		P.Sinks = 0.5f;
		P.LatitudeRad = FMath::DegreesToRadians(50.f);
		P.bGroundKnown = true;
		return P;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkCloudOrgRegimesTest, "Slonk.Clouds.OrgRegimes", SLONK_TEST_FLAGS)

bool FSlonkCloudOrgRegimesTest::RunTest(const FString& Parameters)
{
	using namespace SlonkCloudOrgTestHelpers;
	// Each regime 0..1 and none where it has no business.
	const auto InRange = [this](const FVector& R, const TCHAR* What)
	{
		TestTrue(FString::Printf(TEXT("%s: every regime in 0..1 (%s)"), What, *R.ToString()),
			R.X >= 0.0 && R.X <= 1.0 && R.Y >= 0.0 && R.Y <= 1.0 && R.Z >= 0.0 && R.Z <= 1.0);
	};

	// A cool sea's marine deck: closed cells, nothing else.
	{
		const FVector R = SlonkWeather::OrgRegimes(CoolSeaDeck());
		InRange(R, TEXT("Cool sea's deck"));
		TestTrue(FString::Printf(TEXT("A cool sea's deck has closed cells (%.3f)"), R.X), R.X > 0.95);
		TestTrue(FString::Printf(TEXT("A deck has no open cells or streets (%.3f, %.3f)"), R.Y, R.Z), R.Y < 0.05 && R.Z < 0.05);
	}
	// The same over warm water (the tropics: some 0.29 of the way from freezing to boiling): none, the deck's sinking air
	// or not (a tropical storm's bands kept their own look).
	{
		SlonkWeather::FOrgPlace P = CoolSeaDeck();
		P.Warm = P.WarmUp = 0.29f;
		const FVector R = SlonkWeather::OrgRegimes(P);
		TestTrue(FString::Printf(TEXT("No closed cells over warm water (%.3f)"), R.X), R.X < 0.01);
	}
	// Over land, or with no ground known: none.
	{
		SlonkWeather::FOrgPlace P = CoolSeaDeck();
		P.Land = 1.f;
		TestTrue(TEXT("No closed cells over land"), SlonkWeather::OrgRegimes(P).X < 0.01);
		P = CoolSeaDeck();
		P.bGroundKnown = false;
		TestTrue(TEXT("No closed cells with no ground known"), SlonkWeather::OrgRegimes(P).X < 0.01);
	}
	// In a storm: nothing at all.
	{
		SlonkWeather::FOrgPlace P = CoolSeaDeck();
		P.Storm = 0.5f;
		const FVector R1 = SlonkWeather::OrgRegimes(P);
		P = ColdSector();
		P.Storm = 0.5f;
		const FVector R2 = SlonkWeather::OrgRegimes(P);
		TestTrue(FString::Printf(TEXT("No organisation in a storm (%s, %s)"), *R1.ToString(), *R2.ToString()), R1.GetMax() < 0.01 && R2.GetMax() < 0.01);
	}
	// Heaped cold air over a mid-latitude sea: open cells; at the equator, or across a deck's full cover, none.
	{
		const FVector R = SlonkWeather::OrgRegimes(ColdSector());
		InRange(R, TEXT("Cold sector"));
		TestTrue(FString::Printf(TEXT("Cold air over a mid-latitude sea has open cells (%.3f)"), R.Y), R.Y > 0.95);
		SlonkWeather::FOrgPlace P = ColdSector();
		P.LatitudeRad = 0.f;
		TestTrue(TEXT("No open cells at the equator"), SlonkWeather::OrgRegimes(P).Y < 0.01);
		P = ColdSector();
		P.Field = FieldForCover(1.f) + 0.1f;
		TestTrue(TEXT("No open cells under a full cover (no sky for their middles)"), SlonkWeather::OrgRegimes(P).Y < 0.01);
		// (A world turning one face to its star has no latitudes' winds: fewer.)
		P = ColdSector();
		P.bLatitudes = false;
		const float Locked = SlonkWeather::OrgRegimes(P).Y;
		TestTrue(FString::Printf(TEXT("Fewer open cells on a world with no latitudes' winds (%.3f)"), Locked), Locked < 0.95f * R.Y);
		// Cold air is a gate: the same broken heaped sea with the wind from the equator and the water no warmer than the
		// air's ground upwind has none; nor with warm land upwind (a summer coast's air over a cool sea); with the
		// water a tenth of the liquid's range warmer than colder water upwind, or than colder land, all of them.
		P = ColdSector();
		P.TowardEquator = -1.f;
		TestTrue(FString::Printf(TEXT("No open cells without cold air (%.3f)"), SlonkWeather::OrgRegimes(P).Y), SlonkWeather::OrgRegimes(P).Y < 0.01);
		P.LandUp = 1.f;
		P.WarmUp = 0.6f;
		TestTrue(FString::Printf(TEXT("No open cells in warm air off a coast (%.3f)"), SlonkWeather::OrgRegimes(P).Y), SlonkWeather::OrgRegimes(P).Y < 0.01);
		// (In a light wind: that air in a stronger one makes streets too, which take a share of the open cells.)
		P.LandUp = 0.f;
		P.WarmUp = P.Warm - 0.1f;
		P.WindSpeed = 0.2f;
		TestTrue(FString::Printf(TEXT("Open cells over water warmer than the colder water upwind (%.3f)"), SlonkWeather::OrgRegimes(P).Y), SlonkWeather::OrgRegimes(P).Y > 0.95);
		P.LandUp = 1.f;
		TestTrue(FString::Printf(TEXT("Open cells in air off colder land (%.3f)"), SlonkWeather::OrgRegimes(P).Y), SlonkWeather::OrgRegimes(P).Y > 0.95);
	}
	// A strong wind fresh off a cold coast (the land upwind colder than the water): streets, and the open cells give way
	// to them; off a warm coast (a summer coast's air over a cooler sea, stable), none.
	{
		SlonkWeather::FOrgPlace P = ColdSector();
		P.WindSpeed = 0.8f;
		P.LandUp = 1.f;
		P.WarmUp = P.Warm - 0.1f;
		SlonkWeather::FOrgPlace Warm = P;
		Warm.TowardEquator = -1.f;
		Warm.WarmUp = 0.6f;
		TestTrue(FString::Printf(TEXT("No streets in a strong wind off a warm coast (%.3f)"), SlonkWeather::OrgRegimes(Warm).Z), SlonkWeather::OrgRegimes(Warm).Z < 0.01);
		const FVector R = SlonkWeather::OrgRegimes(P);
		InRange(R, TEXT("Off a cold coast"));
		TestTrue(FString::Printf(TEXT("A strong wind off a cold coast has streets (%.3f)"), R.Z), R.Z > 0.95);
		TestTrue(FString::Printf(TEXT("The open cells give way to the streets (%.3f)"), R.Y), R.Y < 0.05);
		// (Becalmed, none.)
		P.WindSpeed = 0.2f;
		TestTrue(TEXT("No streets in a light wind"), SlonkWeather::OrgRegimes(P).Z < 0.01);
	}
	// Heaps over warm sunlit land in a wind: streets; by night, none.
	{
		SlonkWeather::FOrgPlace P = ColdSector();
		P.Land = 1.f;
		P.LandUp = 1.f;
		P.Warm = P.WarmUp = 0.6f;
		P.WindSpeed = 0.8f;
		P.SunUp = 0.8f;
		const FVector R = SlonkWeather::OrgRegimes(P);
		TestTrue(FString::Printf(TEXT("Sunlit land in a wind has streets (%.3f)"), R.Z), R.Z > 0.95);
		TestTrue(TEXT("No cells over land"), R.X < 0.01 && R.Y < 0.01);
		P.SunUp = -0.2f;
		TestTrue(TEXT("No streets over land by night"), SlonkWeather::OrgRegimes(P).Z < 0.01);
	}
	return true;
}

#endif
