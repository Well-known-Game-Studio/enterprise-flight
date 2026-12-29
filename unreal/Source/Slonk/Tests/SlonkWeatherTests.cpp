// Slonk - automation tests for the cover the cloud layer keeps over a place (PlanetWeather.h: read from a world's
// weather map as M_SlonkVolumetricCloud lays its coverage out), and for what it does to the animals' dust and spray,
// which light themselves and so take no cloud's shadow from the engine. Under "Slonk.Weather."; tools/run_tests.sh runs
// them headless.

#include "Misc/AutomationTest.h"
#include "../FishSplash.h"
#include "../HerdDust.h"
#include "../PlanetBody.h"
#include "../PlanetWeather.h"
#include "Materials/Material.h"

#if WITH_DEV_AUTOMATION_TESTS

#ifndef SLONK_TEST_FLAGS
#define SLONK_TEST_FLAGS (EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
#endif

namespace SlonkWeatherTestHelpers
{
	/** A small weather map, as a world's is made. */
	void WeatherMapForTest(TArray<FColor>& Out, int32 W, int32 H, const FVector& Seed)
	{
		FPlanetWeatherSpec Spec;
		Spec.Seed = Seed;
		Spec.Scale = 4.f;
		Spec.Fronts = 0.5f;
		SlonkWeather::Generate(Spec, W, H, Out);
	}
	/** The direction the generator gives a texel's middle (PlanetWeather.cpp's Generate). */
	FVector WeatherTexelDir(double Col, double Row, int32 W, int32 H)
	{
		const double Lat = (0.5 - (Row + 0.5) / H) * UE_DOUBLE_PI, Lon = ((Col + 0.5) / W - 0.5) * UE_DOUBLE_TWO_PI;
		return FVector(FMath::Cos(Lat) * FMath::Cos(Lon), FMath::Cos(Lat) * FMath::Sin(Lon), FMath::Sin(Lat));
	}
	/** The texel a direction falls in (the inverse of WeatherTexelDir). */
	void WeatherTexelOf(const FVector& Dir, int32 W, int32 H, int32& OutCol, int32& OutRow)
	{
		const FVector D = Dir.GetSafeNormal();
		const double Lat = FMath::Asin(FMath::Clamp(D.Z, -1.0, 1.0)), Lon = FMath::Atan2(D.Y, D.X);
		OutCol = FMath::Clamp(FMath::FloorToInt32((Lon / UE_DOUBLE_TWO_PI + 0.5) * W), 0, W - 1);
		OutRow = FMath::Clamp(FMath::FloorToInt32((0.5 - Lat / UE_DOUBLE_PI) * H), 0, H - 1);
	}
	/** An Earth's circulation input: its size, a 24-hour day, its air, warm seas. */
	FCirculationInput EarthAir()
	{
		FCirculationInput In;
		In.RadiusKm = 6371.0;
		In.SpinDegPerSec = 360.0 / 86400.0;
		In.ScaleHeightKm = 8.5f;
		In.bWarmSeas = true;
		return In;
	}
	/** The masses' mean over the rows between two latitudes (degrees, either hemisphere), each row weighed by the
	 *  sphere it covers. */
	double WeatherBandMean(const TArray<FColor>& Map, int32 W, int32 H, double FromDeg, double ToDeg)
	{
		double Sum = 0.0, Weight = 0.0;
		for (int32 Row = 0; Row < H; ++Row)
		{
			const double Lat = FMath::Abs((0.5 - (Row + 0.5) / H) * 180.0);
			if (Lat < FromDeg || Lat > ToDeg) { continue; }
			const double Wt = FMath::Cos(FMath::DegreesToRadians(Lat));
			for (int32 Col = 0; Col < W; ++Col) { Sum += Wt * Map[Row * W + Col].R / 255.0; Weight += Wt; }
		}
		return Weight > 0.0 ? Sum / Weight : 0.0;
	}
	/** With SLONK_DUMP_WEATHER set, the sky a map makes (its cover at an Earth's coverage, white cloud on black) to
	 *  Saved/Weather/<Name>.png, to look at. */
	void WeatherDumpCover(const TArray<FColor>& Map, int32 W, int32 H, const TCHAR* Name)
	{
		if (FPlatformMisc::GetEnvironmentVariable(TEXT("SLONK_DUMP_WEATHER")).IsEmpty()) { return; }
		TArray<FColor> Sky;
		Sky.SetNumUninitialized(Map.Num());
		for (int32 i = 0; i < Map.Num(); ++i)
		{
			const uint8 V = (uint8)FMath::RoundToInt(255.f * SlonkWeather::CoverOf(Map[i].R / 255.f, Map[i].G / 255.f, 0.45f, 0.f, 1.f));
			Sky[i] = FColor(V, V, V, 255);
		}
		SlonkWeather::SavePng(Sky, W, H, FPaths::ProjectSavedDir() / TEXT("Weather") / FString(Name) + TEXT(".png"));
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkWeatherCoverTest, "Slonk.Weather.Cover", SLONK_TEST_FLAGS)
bool FSlonkWeatherCoverTest::RunTest(const FString& Parameters)
{
	// The cover over a place, as the cloud layer's material lays it out from the weather map: none in the clear air
	// between the masses, a deck inside a mass's cells; more of it with more of the map's masses and cells there, with
	// the style's coverage, and with its deck. Before the map is in, the style's own even sky: about half covered at an
	// Earth's coverage, clear on a nearly cloudless world, a deck on a Venus. Over a whole map the mean cover rises with
	// the style's coverage and is never all or nothing.
	using namespace SlonkWeatherTestHelpers;
	TestEqual(TEXT("clear air between the masses"), SlonkWeather::CoverOf(0.f, 0.f, 0.45f, 0.f, 1.f), 0.f);
	TestEqual(TEXT("a deck inside a mass's cells"), SlonkWeather::CoverOf(1.f, 1.f, 0.45f, 0.f, 1.f), 1.f);
	int32 Falls = 0;
	for (int32 i = 0; i <= 20; ++i)
	{
		for (int32 j = 0; j <= 20; ++j)
		{
			const float M = i / 20.f, C = j / 20.f;
			const float Here = SlonkWeather::CoverOf(M, C, 0.45f, 0.2f, 1.f);
			Falls += Here < 0.f || Here > 1.f ? 1 : 0;
			Falls += SlonkWeather::CoverOf(FMath::Min(M + 0.05f, 1.f), C, 0.45f, 0.2f, 1.f) < Here ? 1 : 0;
			Falls += SlonkWeather::CoverOf(M, FMath::Min(C + 0.05f, 1.f), 0.45f, 0.2f, 1.f) < Here ? 1 : 0;
			Falls += SlonkWeather::CoverOf(M, C, 0.55f, 0.2f, 1.f) < Here ? 1 : 0;
			Falls += SlonkWeather::CoverOf(M, C, 0.45f, 0.6f, 1.f) < Here ? 1 : 0;
		}
	}
	TestEqual(TEXT("never less with more masses, cells, coverage or deck, and always a share of the sky"), Falls, 0);
	const float Earth = SlonkWeather::CoverOf(0.5f, 0.5f, 0.45f, 0.f, 0.f), Bare = SlonkWeather::CoverOf(0.5f, 0.5f, 0.1f, 0.f, 0.f), Venus = SlonkWeather::CoverOf(0.5f, 0.5f, 0.95f, 1.f, 0.f);
	AddInfo(FString::Printf(TEXT("before the map is in: %.2f of the sky at an Earth's coverage, %.2f on a nearly cloudless world, %.2f on a Venus"), Earth, Bare, Venus));
	TestTrue(TEXT("the style's own even sky before the map is in"), Earth > 0.3f && Earth < 0.7f && Bare == 0.f && Venus == 1.f);
	TestEqual(TEXT("whatever the map holds there, till it is in"), SlonkWeather::CoverOf(1.f, 0.f, 0.45f, 0.f, 0.f), Earth);

	const int32 W = 256, H = 128;
	TArray<FColor> Map;
	WeatherMapForTest(Map, W, H, FVector(3.1, 7.7, 1.3));
	double Means[3] = {};
	const float Coverages[3] = { 0.2f, 0.45f, 0.7f };
	for (int32 k = 0; k < 3; ++k)
	{
		double Sum = 0.0, Weight = 0.0;
		for (int32 Row = 0; Row < H; ++Row)
		{
			// Each row weighed by the sphere it covers.
			const double Wt = FMath::Cos((0.5 - (Row + 0.5) / H) * UE_DOUBLE_PI);
			for (int32 Col = 0; Col < W; ++Col)
			{
				const FColor& Px = Map[Row * W + Col];
				Sum += Wt * SlonkWeather::CoverOf(Px.R / 255.f, Px.G / 255.f, Coverages[k], 0.f, 1.f);
				Weight += Wt;
			}
		}
		Means[k] = Sum / Weight;
	}
	AddInfo(FString::Printf(TEXT("the mean cover over a map: %.2f at a coverage of 0.2, %.2f at 0.45, %.2f at 0.7"), Means[0], Means[1], Means[2]));
	TestTrue(TEXT("over a whole map the mean cover rises with the style's coverage, and is never all or nothing"),
		Means[0] > 0.01 && Means[0] < Means[1] && Means[1] < Means[2] && Means[2] < 0.99 && Means[1] > 0.1 && Means[1] < 0.75);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkWeatherShellCoverTest, "Slonk.Weather.ShellCover", SLONK_TEST_FLAGS)
bool FSlonkWeatherShellCoverTest::RunTest(const FString& Parameters)
{
	// The cover over a place as the cloud shell lays its clouds out, which a world's own clouds in depth follow (the
	// ground's shade and what falls on it read it once they are drawn): none in the clear air between the masses, all of
	// the sky inside a mass's cells; never less with more masses, cells, coverage or deck. Over a whole map the mean
	// cover rises with the style's coverage, never all or nothing, and at an Earth's coverage it is about the engine
	// layer's (CoverOf), so the shade and the rain do not jump as our clouds take over.
	using namespace SlonkWeatherTestHelpers;
	TestEqual(TEXT("clear air between the masses"), SlonkWeather::ShellCoverOf(0.f, 0.f, 0.45f, 0.f), 0.f);
	TestEqual(TEXT("all of the sky inside a mass's cells"), SlonkWeather::ShellCoverOf(1.f, 1.f, 0.45f, 0.f), 1.f);
	int32 Falls = 0;
	for (int32 i = 0; i <= 20; ++i)
	{
		for (int32 j = 0; j <= 20; ++j)
		{
			const float M = i / 20.f, C = j / 20.f;
			const float Here = SlonkWeather::ShellCoverOf(M, C, 0.45f, 0.2f);
			Falls += Here < 0.f || Here > 1.f ? 1 : 0;
			Falls += SlonkWeather::ShellCoverOf(FMath::Min(M + 0.05f, 1.f), C, 0.45f, 0.2f) < Here ? 1 : 0;
			Falls += SlonkWeather::ShellCoverOf(M, FMath::Min(C + 0.05f, 1.f), 0.45f, 0.2f) < Here ? 1 : 0;
			Falls += SlonkWeather::ShellCoverOf(M, C, 0.55f, 0.2f) < Here ? 1 : 0;
			Falls += SlonkWeather::ShellCoverOf(M, C, 0.45f, 0.6f) < Here ? 1 : 0;
		}
	}
	TestEqual(TEXT("never less with more masses, cells, coverage or deck, and always a share of the sky"), Falls, 0);
	const int32 W = 256, H = 128;
	TArray<FColor> Map;
	WeatherMapForTest(Map, W, H, FVector(3.1, 7.7, 1.3));
	double Means[3] = {}, Engine = 0.0;
	const float Coverages[3] = { 0.2f, 0.45f, 0.7f };
	for (int32 k = 0; k < 3; ++k)
	{
		double Sum = 0.0, SumEngine = 0.0, Weight = 0.0;
		for (int32 Row = 0; Row < H; ++Row)
		{
			const double Wt = FMath::Cos((0.5 - (Row + 0.5) / H) * UE_DOUBLE_PI);
			for (int32 Col = 0; Col < W; ++Col)
			{
				const FColor& Px = Map[Row * W + Col];
				Sum += Wt * SlonkWeather::ShellCoverOf(Px.R / 255.f, Px.G / 255.f, Coverages[k], 0.f);
				SumEngine += Wt * SlonkWeather::CoverOf(Px.R / 255.f, Px.G / 255.f, Coverages[k], 0.f, 1.f);
				Weight += Wt;
			}
		}
		Means[k] = Sum / Weight;
		if (k == 1) { Engine = SumEngine / Weight; }
	}
	AddInfo(FString::Printf(TEXT("the mean cover over a map as the shell lays it out: %.2f at a coverage of 0.2, %.2f at 0.45 (the engine layer's %.2f), %.2f at 0.7"),
		Means[0], Means[1], Engine, Means[2]));
	TestTrue(TEXT("over a whole map the mean cover rises with the style's coverage, and is never all or nothing"),
		Means[0] > 0.01 && Means[0] < Means[1] && Means[1] < Means[2] && Means[2] < 0.99);
	TestTrue(TEXT("at an Earth's coverage about the engine layer's"), FMath::Abs(Means[1] - Engine) < 0.2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkWeatherCirculationTest, "Slonk.Weather.Circulation", SLONK_TEST_FLAGS)
bool FSlonkWeatherCirculationTest::RunTest(const FString& Parameters)
{
	// How a world's air goes round, from its spin, size and air: an Earth's day gives three cells a hemisphere, about
	// six lows along each storm track and tropical cyclones over its warm seas; a slow spinner one cell from the
	// equator to the pole and no storms to wind up; a fast one five, with more and smaller lows. A world turning the
	// other way turns its storms the other way. A Jupiter's day and size give five or six jets a hemisphere, a
	// Neptune's one or two, and a giant turning faster more; a locked world's air rises under its star.
	using namespace SlonkWeatherTestHelpers;
	const FPlanetCirculation Earth = SlonkWeather::Circulate(EarthAir());
	AddInfo(FString::Printf(TEXT("an Earth: %s"), *SlonkWeather::Describe(Earth)));
	TestTrue(TEXT("an Earth: three cells, five to seven lows a track, tropical cyclones"), Earth.Cells == 3 && Earth.Cyclones >= 5 && Earth.Cyclones <= 7 && Earth.Hurricanes > 0 && Earth.SpinSense == 1.f);
	FCirculationInput Dry = EarthAir();
	Dry.bWarmSeas = false;
	TestEqual(TEXT("no tropical cyclones without warm seas"), SlonkWeather::Circulate(Dry).Hurricanes, 0);
	FCirculationInput Slow = EarthAir();
	Slow.SpinDegPerSec = 360.0 / (70.0 * 3600.0);
	const FPlanetCirculation SlowC = SlonkWeather::Circulate(Slow);
	FCirculationInput Fast = EarthAir();
	Fast.SpinDegPerSec = 360.0 / (9.0 * 3600.0);
	const FPlanetCirculation FastC = SlonkWeather::Circulate(Fast);
	AddInfo(FString::Printf(TEXT("a 70-hour day: %s; a 9-hour day: %s"), *SlonkWeather::Describe(SlowC), *SlonkWeather::Describe(FastC)));
	TestTrue(TEXT("a slow spinner: one cell, no lows, no tropical cyclones"), SlowC.Cells == 1 && SlowC.Cyclones == 0 && SlowC.Hurricanes == 0);
	TestTrue(TEXT("a fast spinner: five cells, more and smaller lows"), FastC.Cells == 5 && FastC.Cyclones > Earth.Cyclones && FastC.CycloneRadius < Earth.CycloneRadius);
	FCirculationInput Back = EarthAir();
	Back.SpinDegPerSec = -Back.SpinDegPerSec;
	const FPlanetCirculation BackC = SlonkWeather::Circulate(Back);
	TestTrue(TEXT("a cyclone turns with the world in the hemisphere its spin points into, the other way in the other"),
		SlonkWeather::StormSense(Earth, FVector(0.6, 0.0, 0.8)) == 1.f && SlonkWeather::StormSense(Earth, FVector(0.6, 0.0, -0.8)) == -1.f
		&& SlonkWeather::StormSense(BackC, FVector(0.6, 0.0, 0.8)) == -1.f && SlonkWeather::StormSense(BackC, FVector(0.6, 0.0, -0.8)) == 1.f);

	FCirculationInput Jove;
	Jove.RadiusKm = 69911.0; Jove.SpinDegPerSec = 360.0 / (9.93 * 3600.0); Jove.bGiant = true;
	FCirculationInput Nep;
	Nep.RadiusKm = 24764.0; Nep.SpinDegPerSec = 360.0 / (16.1 * 3600.0); Nep.bGiant = true; Nep.bIceGiant = true;
	FCirculationInput Quick = Jove;
	Quick.SpinDegPerSec *= 2.0;
	const FPlanetCirculation J = SlonkWeather::Circulate(Jove), N = SlonkWeather::Circulate(Nep), Q = SlonkWeather::Circulate(Quick);
	AddInfo(FString::Printf(TEXT("a Jupiter: %s; a Neptune: %s; a Jupiter turning twice as fast: %s"), *SlonkWeather::Describe(J), *SlonkWeather::Describe(N), *SlonkWeather::Describe(Q)));
	TestTrue(TEXT("a Jupiter has five or six jets a hemisphere, a Neptune one or two, a faster giant more"), J.Jets > 5.f && J.Jets < 6.2f && N.Jets >= 1.f && N.Jets < 2.2f && Q.Jets > J.Jets * 1.3f);
	TestTrue(TEXT("and no cells or storms of a rocky world's"), J.Cells == 0 && SlonkWeather::Storms(J, FVector(1.0, 2.0, 3.0)).Num() == 0);
	TestTrue(TEXT("a zonal map gets a zone and a belt a jet"), FMath::IsNearlyEqual(SlonkWeather::BandScaleForJets(5.f) * 0.45f / 4.f, 5.f, 1e-4f));

	FCirculationInput Locked = EarthAir();
	Locked.bLocked = true;
	Locked.SpinDegPerSec = 0.0;
	Locked.StarBearing = FVector(0.0, 1.0, 0.0);
	const FPlanetCirculation L = SlonkWeather::Circulate(Locked);
	TestTrue(TEXT("a locked world: its air rises under its star, and nothing winds its storms"), L.SubStellar.Equals(FVector(0.0, 1.0, 0.0)) && L.Cells == 0 && L.SpinSense == 0.f && L.IsLaidOut());
	TestFalse(TEXT("a spec left alone lays out no circulation"), FPlanetWeatherSpec().Circulation.IsLaidOut());

	// Where the air rises and sinks on an Earth: up at the equator and at 60 degrees, down at 30 and at the pole; the
	// equator's convergence zone is narrow (sinking already 10 degrees off it), the storm track broad.
	auto Rise = [&Earth](double Deg) { return SlonkWeather::RisingAt(Earth, FMath::DegreesToRadians((float)Deg)); };
	TestTrue(TEXT("up at the equator and 60 degrees, down at 30 and the pole, in either hemisphere"),
		Rise(0.0) > 0.99f && Rise(30.0) < -0.99f && Rise(60.0) > 0.99f && Rise(90.0) < -0.99f && Rise(-60.0) > 0.99f && Rise(-30.0) < -0.99f);
	TestTrue(TEXT("a narrow convergence zone, a broad storm track"), Rise(10.0) < 0.f && Rise(50.0) > 0.4f && Rise(70.0) > 0.4f);
	TestTrue(TEXT("one cell: up at the equator, down at the pole"), SlonkWeather::RisingAt(SlowC, 0.f) > 0.99f && SlonkWeather::RisingAt(SlowC, UE_HALF_PI) < -0.99f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkWeatherStormsTest, "Slonk.Weather.Storms", SLONK_TEST_FLAGS)
bool FSlonkWeatherStormsTest::RunTest(const FString& Parameters)
{
	// A storm winds the clouds up about its middle: what is at a place now was turned there from further back the way
	// the storm turns, the inner clouds furthest, so the arms trail; nothing beyond its reach moves. Its storms are
	// where the circulation puts them: the lows along the storm tracks (about 53 degrees on an Earth), the tropical
	// cyclones between 9 and 22, none of those sharing a sea; and on the map a tropical cyclone has a clear eye in a
	// dense wall, and each low gathers a mass of cloud about it.
	using namespace SlonkWeatherTestHelpers;
	const FVector C = FVector(1.0, 0.0, 1.0).GetSafeNormal();
	const FVector E1 = FVector::CrossProduct(FVector::ZAxisVector, C).GetSafeNormal();
	const FVector E2 = FVector::CrossProduct(C, E1);
	// The turn about C, the positive way: the azimuth of a direction in the frame (E1, E2) about C.
	auto Azimuth = [&](const FVector& D) { return FMath::Atan2(FVector::DotProduct(D, E2), FVector::DotProduct(D, E1)); };
	auto At = [&](double R) { return (C * FMath::Cos(R) + E1 * FMath::Sin(R)).GetSafeNormal(); };
	const float Reach = 0.3f, Wind = 2.f;
	const FVector Inner = SlonkWeather::Unwind(At(0.05), C, 1.f, Wind, Reach), Outer = SlonkWeather::Unwind(At(0.2), C, 1.f, Wind, Reach);
	AddInfo(FString::Printf(TEXT("a storm turning the positive way: the clouds 0.05 out came from %.2f radians round, 0.2 out from %.2f"), Azimuth(Inner), Azimuth(Outer)));
	TestTrue(TEXT("what is here now came from back against the storm's turn, the inner clouds from furthest"), Azimuth(Inner) < Azimuth(Outer) && Azimuth(Outer) < -0.01);
	TestTrue(TEXT("at the same distance from the middle"), FMath::IsNearlyEqual(FVector::DotProduct(Inner, C), FVector::DotProduct(At(0.05), C), 1e-5));
	TestTrue(TEXT("the other way for a storm turning the other way"), Azimuth(SlonkWeather::Unwind(At(0.05), C, -1.f, Wind, Reach)) > 0.01);
	TestTrue(TEXT("nothing moves beyond its reach, or about a storm that does not turn"), SlonkWeather::Unwind(At(0.35), C, 1.f, Wind, Reach).Equals(At(0.35)) && SlonkWeather::Unwind(At(0.05), C, 0.f, Wind, Reach).Equals(At(0.05)));
	// Its arms trail too: following a crest outward it turns back against the storm's turn.
	auto Crest = [](float R, float Sense)
	{
		float Best = -1.f, BestAz = 0.f;
		for (int32 k = 0; k < 720; ++k)
		{
			const float Az = -PI + k * PI / 360.f;
			const float A = SlonkWeather::SpiralArm(Az, R, Sense, 1, 1.4f, 0.f);
			if (A > Best) { Best = A; BestAz = Az; }
		}
		return BestAz;
	};
	const float In = Crest(0.3f, 1.f), Out = Crest(0.6f, 1.f);
	AddInfo(FString::Printf(TEXT("a low's tail turning the positive way: its crest at %.2f radians round 0.3 out, %.2f at 0.6"), In, Out));
	TestTrue(TEXT("a crest turns back against the storm's turn outward, and the other way for a storm turning the other way"), Out < In && Crest(0.6f, -1.f) > Crest(0.3f, -1.f));

	const FPlanetCirculation Earth = SlonkWeather::Circulate(EarthAir());
	const FVector Seed(4.1, 9.3, 2.2);
	const TArray<FWeatherStorm> Storms = SlonkWeather::Storms(Earth, Seed);
	int32 Lows = 0, Tropical = 0, Placed = 0, Overlap = 0;
	for (int32 i = 0; i < Storms.Num(); ++i)
	{
		const FWeatherStorm& S = Storms[i];
		// Born where the circulation breeds them (a low along its storm track, a tropical cyclone over the warm sea of the
		// tropics), and where it is now along its track: a low a little poleward of its birth, a tropical cyclone out to
		// the middle latitudes as it recurves.
		const double Lat = FMath::RadiansToDegrees(FMath::Asin(S.Centre.Z)), BornLat = FMath::RadiansToDegrees(FMath::Asin(S.Born.Z));
		(S.bTropical ? Tropical : Lows) += 1;
		Placed += S.bTropical ? (FMath::Abs(BornLat) >= 9.0 && FMath::Abs(BornLat) <= 20.0 && FMath::Abs(Lat) <= 45.0 ? 1 : 0)
			: (FMath::Abs(BornLat) > 45.0 && FMath::Abs(BornLat) < 61.0 && FMath::Abs(Lat) > 45.0 && FMath::Abs(Lat) < 65.0 ? 1 : 0);
		Placed -= S.Sense == SlonkWeather::StormSense(Earth, S.Centre) && FMath::Sign(S.Centre.Z) == FMath::Sign(S.Born.Z) ? 0 : 1;
		for (int32 j = i + 1; j < Storms.Num(); ++j)
		{
			Overlap += S.bTropical && Storms[j].bTropical && FMath::Acos(FVector::DotProduct(S.Born, Storms[j].Born)) < S.Reach + Storms[j].Reach ? 1 : 0;
		}
	}
	AddInfo(FString::Printf(TEXT("an Earth's storms: %d lows, %d tropical cyclones"), Lows, Tropical));
	TestTrue(TEXT("a storm track's lows in each hemisphere and the tropical cyclones, each born where the circulation breeds it and along its track, turning its hemisphere's way"),
		Lows == 2 * Earth.Cyclones && Tropical == Earth.Hurricanes && Placed == Storms.Num());
	TestEqual(TEXT("no two tropical cyclones born on one sea"), Overlap, 0);
	TestTrue(TEXT("the same storms from the same seed, the spec's way as the seed's"), SlonkWeather::Storms(Earth, Seed).Num() == Storms.Num()
		&& [&]() { FPlanetWeatherSpec Sp; Sp.Seed = Seed; Sp.Circulation = Earth; const TArray<FWeatherStorm> B = SlonkWeather::Storms(Sp); return B.Num() == Storms.Num() && B.Last().Centre == Storms.Last().Centre; }());

	// The map at a time when a tropical cyclone and some lows are in their prime (the weather moves: some are newborn
	// or dying at any time, and gather less).
	FPlanetWeatherSpec Spec;
	Spec.Seed = Seed;
	Spec.Fronts = 0.5f;
	Spec.Circulation = Earth;
	TArray<FWeatherStorm> Now;
	for (int32 Hour = 0; Hour < 24 * 40; Hour += 6)
	{
		Spec.Time = Hour * 3600.0;
		Now = SlonkWeather::Storms(Spec);
		int32 PrimeTropical = 0;
		for (const FWeatherStorm& S : Now) { PrimeTropical += S.bTropical && S.Strength > 0.97f ? 1 : 0; }
		if (PrimeTropical >= 1) { break; }
	}
	const int32 W = 1024, H = 512;
	TArray<FColor> Map;
	SlonkWeather::Generate(Spec, W, H, Map);
	WeatherDumpCover(Map, W, H, TEXT("test_storms"));
	int32 Eyes = 0, Walls = 0, Gathered = 0, PrimeLows = 0, PrimeTropical = 0;
	for (const FWeatherStorm& S : Now)
	{
		if (S.Strength < 0.97f) { continue; }
		(S.bTropical ? PrimeTropical : PrimeLows) += 1;
		int32 Col = 0, Row = 0;
		WeatherTexelOf(S.Centre, W, H, Col, Row);
		if (S.bTropical)
		{
			Eyes += Map[Row * W + Col].R < 40 ? 1 : 0;
			// The densest cloud on a ring a little out from the eye.
			uint8 Best = 0;
			const FVector E = FVector::CrossProduct(FVector::ZAxisVector, S.Centre).GetSafeNormal(), F = FVector::CrossProduct(S.Centre, E);
			for (int32 k = 0; k < 24; ++k)
			{
				const double A = k * UE_DOUBLE_TWO_PI / 24.0, R = S.Reach * 0.065;
				WeatherTexelOf(S.Centre * FMath::Cos(R) + (E * FMath::Cos(A) + F * FMath::Sin(A)) * FMath::Sin(R), W, H, Col, Row);
				Best = FMath::Max(Best, Map[Row * W + Col].R);
			}
			Walls += Best > 200 ? 1 : 0;
		}
		else
		{
			Gathered += Map[Row * W + Col].R > 150 ? 1 : 0;
		}
	}
	AddInfo(FString::Printf(TEXT("on the map %.0f hours in: %d of %d tropical cyclones in their prime with a clear eye, %d with a dense wall; %d of %d lows in their prime under a mass of cloud"),
		Spec.Time / 3600.0, Eyes, PrimeTropical, Walls, Gathered, PrimeLows));
	TestTrue(TEXT("every tropical cyclone in its prime has a clear eye in a dense wall"), PrimeTropical > 0 && Eyes == PrimeTropical && Walls == PrimeTropical);
	TestTrue(TEXT("nearly every low in its prime is under a mass of cloud"), PrimeLows > 2 && Gathered >= PrimeLows - 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkWeatherBandsTest, "Slonk.Weather.Bands", SLONK_TEST_FLAGS)
bool FSlonkWeatherBandsTest::RunTest(const FString& Parameters)
{
	// The map's clouds laid out by the circulation, as its masses' mean by latitude shows: on an Earth more cloud along
	// the equator and the storm tracks about 60 degrees than in the subtropical highs about 30 and over the poles; on a
	// slow spinner most along the equator, least at the poles; on a locked world a mass of cloud under its star and
	// clear air round the far side. The same spec makes the same map, and a spec with no circulation keeps the noise's
	// own even sky (as every map was made before).
	using namespace SlonkWeatherTestHelpers;
	const int32 W = 512, H = 256;
	const FVector Seed(3.1, 7.7, 1.3);
	auto Make = [&](const FPlanetCirculation& C, TArray<FColor>& Out, const TCHAR* Dump)
	{
		FPlanetWeatherSpec Spec;
		Spec.Seed = Seed;
		Spec.Fronts = 0.5f;
		Spec.Circulation = C;
		SlonkWeather::Generate(Spec, W, H, Out);
		WeatherDumpCover(Out, W, H, Dump);
	};
	TArray<FColor> Earth, Slow, Fast, Locked, Plain, Again;
	const FPlanetCirculation EarthC = SlonkWeather::Circulate(EarthAir());
	Make(EarthC, Earth, TEXT("test_earth"));
	FCirculationInput In = EarthAir();
	In.SpinDegPerSec = 360.0 / (70.0 * 3600.0);
	Make(SlonkWeather::Circulate(In), Slow, TEXT("test_slow"));
	In.SpinDegPerSec = 360.0 / (9.0 * 3600.0);
	Make(SlonkWeather::Circulate(In), Fast, TEXT("test_fast"));
	In = EarthAir();
	In.bLocked = true; In.SpinDegPerSec = 0.0; In.StarBearing = FVector(1.0, 0.0, 0.0);
	Make(SlonkWeather::Circulate(In), Locked, TEXT("test_locked"));
	Make(FPlanetCirculation(), Plain, TEXT("test_plain"));
	Make(EarthC, Again, TEXT("test_earth_again"));

	const double Eq = WeatherBandMean(Earth, W, H, 0.0, 6.0), Sub = WeatherBandMean(Earth, W, H, 24.0, 34.0), Track = WeatherBandMean(Earth, W, H, 48.0, 62.0), Pole = WeatherBandMean(Earth, W, H, 78.0, 90.0);
	AddInfo(FString::Printf(TEXT("an Earth's masses by latitude: %.3f at the equator, %.3f at 24-34 degrees, %.3f at 48-62, %.3f over the poles"), Eq, Sub, Track, Pole));
	TestTrue(TEXT("an Earth: cloud along the equator and the storm tracks, clear air in the subtropics and over the poles"), Eq > Sub + 0.05 && Track > Sub + 0.05 && Track > Pole + 0.03);
	const double SEq = WeatherBandMean(Slow, W, H, 0.0, 10.0), SMid = WeatherBandMean(Slow, W, H, 40.0, 50.0), SPole = WeatherBandMean(Slow, W, H, 75.0, 90.0);
	AddInfo(FString::Printf(TEXT("a slow spinner's: %.3f at the equator, %.3f at 40-50 degrees, %.3f over the poles"), SEq, SMid, SPole));
	TestTrue(TEXT("a slow spinner: most cloud along the equator, least over the poles"), SEq > SMid && SMid > SPole);
	double Day = 0.0, Night = 0.0; int32 ND = 0, NN = 0;
	for (int32 Row = 0; Row < H; ++Row)
	{
		for (int32 Col = 0; Col < W; ++Col)
		{
			const double X = WeatherTexelDir(Col, Row, W, H).X;
			if (X > 0.8) { Day += Locked[Row * W + Col].R; ++ND; }
			if (X < -0.5) { Night += Locked[Row * W + Col].R; ++NN; }
		}
	}
	Day /= FMath::Max(ND, 1) * 255.0; Night /= FMath::Max(NN, 1) * 255.0;
	AddInfo(FString::Printf(TEXT("a locked world's masses: %.3f under its star, %.3f round the far side"), Day, Night));
	TestTrue(TEXT("a locked world: cloud under its star, clear air round the far side"), Day > Night + 0.1);
	TestTrue(TEXT("the same spec makes the same map"), Earth == Again);
	const double PEq = WeatherBandMean(Plain, W, H, 0.0, 6.0), PSub = WeatherBandMean(Plain, W, H, 24.0, 34.0);
	TestTrue(TEXT("no circulation: no bands"), FMath::Abs(PEq - PSub) < 0.04);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkWeatherStormFieldTest, "Slonk.Weather.StormField", SLONK_TEST_FLAGS)
bool FSlonkWeatherStormFieldTest::RunTest(const FString& Parameters)
{
	// The storms in the map's alpha, of the world's kind. None anywhere on a world without; an Earth's thunderheads in
	// the cloud of the tropics and the tropical cyclones, more of them than in its clear subtropics, and only where there
	// is cloud; a dust world's storms over a share of it that grows the stormier it is, with or without cloud; an ion
	// world's brightest about the auroral latitudes; an ash world's in plumes, most of the world clear of them. Each kind
	// looks as it should: dust and ash hide the ground, an ion storm glows of itself, thunder flashes.
	using namespace SlonkWeatherTestHelpers;
	const int32 W = 512, H = 256;
	const FVector Seed(3.1, 7.7, 1.3);
	const FPlanetCirculation EarthC = SlonkWeather::Circulate(EarthAir());
	auto Make = [&](EStormKind K, float Amount, TArray<FColor>& Out, const TCHAR* Dump)
	{
		FPlanetWeatherSpec Spec;
		Spec.Seed = Seed;
		Spec.Fronts = 0.5f;
		Spec.Circulation = EarthC;
		Spec.Storms = K;
		Spec.StormAmount = Amount;
		SlonkWeather::Generate(Spec, W, H, Out);
		if (Dump && !FPlatformMisc::GetEnvironmentVariable(TEXT("SLONK_DUMP_WEATHER")).IsEmpty())
		{
			TArray<FColor> Img;
			for (const FColor& Px : Out) { Img.Add(FColor(Px.A, (uint8)(Px.R / 3), (uint8)(Px.R / 3), 255)); }
			SlonkWeather::SavePng(Img, W, H, FPaths::ProjectSavedDir() / TEXT("Weather") / FString(Dump) + TEXT(".png"));
		}
	};
	// The share of the sphere with storm over 0.3, and the mean storm over a band of latitude.
	auto Share = [&](const TArray<FColor>& M) { double S = 0.0, Wt = 0.0; for (int32 Row = 0; Row < H; ++Row) { const double c = FMath::Cos((0.5 - (Row + 0.5) / H) * UE_DOUBLE_PI); for (int32 Col = 0; Col < W; ++Col) { S += c * (M[Row * W + Col].A > 76 ? 1.0 : 0.0); Wt += c; } } return S / Wt; };
	auto Band = [&](const TArray<FColor>& M, double From, double To) { double S = 0.0; int32 Nn = 0; for (int32 Row = 0; Row < H; ++Row) { const double Lat = FMath::Abs((0.5 - (Row + 0.5) / H) * 180.0); if (Lat < From || Lat > To) { continue; } for (int32 Col = 0; Col < W; ++Col) { S += M[Row * W + Col].A / 255.0; ++Nn; } } return Nn ? S / Nn : 0.0; };
	TArray<FColor> None, Thunder, DustLo, DustHi, Ion, Ash;
	Make(EStormKind::None, 0.8f, None, nullptr);
	Make(EStormKind::Thunder, 0.7f, Thunder, TEXT("storm_thunder"));
	Make(EStormKind::Dust, 0.3f, DustLo, nullptr);
	Make(EStormKind::Dust, 0.8f, DustHi, TEXT("storm_dust"));
	Make(EStormKind::Ion, 0.7f, Ion, TEXT("storm_ion"));
	Make(EStormKind::Ash, 0.7f, Ash, TEXT("storm_ash"));
	int32 Any = 0;
	for (const FColor& Px : None) { Any += Px.A > 0 ? 1 : 0; }
	TestEqual(TEXT("no storm anywhere on a world without"), Any, 0);
	int32 Clear = 0;
	for (const FColor& Px : Thunder) { Clear += Px.A > 25 && Px.R < 100 ? 1 : 0; }
	const double TEq = Band(Thunder, 0.0, 8.0), TSub = Band(Thunder, 24.0, 34.0);
	AddInfo(FString::Printf(TEXT("thunder: %.3f along the equator, %.3f in the subtropics; %.1f%% of the sphere stormy"), TEq, TSub, 100.0 * Share(Thunder)));
	TestTrue(TEXT("thunderheads in the tropics' cloud more than in the clear subtropics"), TEq > TSub * 1.5 && TEq > 0.02);
	TestEqual(TEXT("and none in clear air"), Clear, 0);
	const FPlanetCirculation& C = EarthC;
	int32 InWalls = 0, Tropical = 0;
	for (const FWeatherStorm& S : SlonkWeather::Storms(C, Seed))
	{
		// (Those in their prime: a newborn or dying one has less of a wall.)
		if (!S.bTropical || S.Strength < 0.8f) { continue; }
		++Tropical;
		float Best = 0.f;
		const FVector E = FVector::CrossProduct(FVector::ZAxisVector, S.Centre).GetSafeNormal(), F = FVector::CrossProduct(S.Centre, E);
		for (int32 k = 0; k < 24; ++k)
		{
			const double A = k * UE_DOUBLE_TWO_PI / 24.0, R = S.Reach * 0.065;
			float St = 0.f;
			SlonkWeather::StormAt(Thunder, W, H, S.Centre * FMath::Cos(R) + (E * FMath::Cos(A) + F * FMath::Sin(A)) * FMath::Sin(R), St);
			Best = FMath::Max(Best, St);
		}
		InWalls += Best > 0.25f ? 1 : 0;
	}
	TestTrue(TEXT("thunderheads in the tropical cyclones' walls"), Tropical > 0 && InWalls >= Tropical - 1);
	const double DLo = Share(DustLo), DHi = Share(DustHi);
	AddInfo(FString::Printf(TEXT("dust over %.1f%% of a world at 0.3, %.1f%% at 0.8"), 100.0 * DLo, 100.0 * DHi));
	TestTrue(TEXT("dust storms over more of a stormier world, never all of it"), DHi > DLo + 0.03 && DLo > 0.005 && DHi < 0.7);
	const double IAur = Band(Ion, 64.0, 74.0), IMid = Band(Ion, 5.0, 25.0);
	AddInfo(FString::Printf(TEXT("ion: %.3f at the auroral latitudes, %.3f at 5-25 degrees"), IAur, IMid));
	TestTrue(TEXT("ion storms brightest about the auroral latitudes"), IAur > IMid * 1.5);
	const double AShare = Share(Ash);
	AddInfo(FString::Printf(TEXT("ash plumes over %.2f%% of the world"), 100.0 * AShare));
	TestTrue(TEXT("ash in plumes, most of the world clear of them"), AShare > 0.002 && AShare < 0.1);
	// Each plume only on its vent's side of the world (the plane of a plume once found its antipode as well).
	int32 Twins = 0, Plumes = 0;
	for (int32 Row = 0; Row < H; ++Row)
	{
		for (int32 Col = 0; Col < W; ++Col)
		{
			if (Ash[Row * W + Col].A < 76) { continue; }
			++Plumes;
			float Opp = 0.f;
			SlonkWeather::StormAt(Ash, W, H, -WeatherTexelDir(Col, Row, W, H), Opp);
			Twins += Opp > 0.3f ? 1 : 0;
		}
	}
	AddInfo(FString::Printf(TEXT("%d ash texels, %d with ash at their antipode"), Plumes, Twins));
	TestTrue(TEXT("no plume has a twin on the far side of the world"), Plumes > 0 && Twins < Plumes / 20);

	const FStormLook TL = SlonkWeather::StormLook(EStormKind::Thunder, FLinearColor(0.5f, 0.4f, 0.3f), FLinearColor(0.5f, 0.3f, 1.f));
	const FStormLook DL = SlonkWeather::StormLook(EStormKind::Dust, FLinearColor(0.5f, 0.4f, 0.3f), FLinearColor(0.5f, 0.3f, 1.f));
	const FStormLook IL = SlonkWeather::StormLook(EStormKind::Ion, FLinearColor(0.5f, 0.4f, 0.3f), FLinearColor(0.5f, 0.3f, 1.f));
	const FStormLook AL = SlonkWeather::StormLook(EStormKind::Ash, FLinearColor(0.5f, 0.4f, 0.3f), FLinearColor(0.5f, 0.3f, 1.f));
	const FStormLook NL = SlonkWeather::StormLook(EStormKind::None, FLinearColor(0.5f, 0.4f, 0.3f), FLinearColor(0.5f, 0.3f, 1.f));
	TestTrue(TEXT("dust and ash hide the ground; dust takes the land's colour, ash is dark"), DL.Cover > 0.8f && AL.Cover > 0.8f && DL.Tint.R > DL.Tint.B && AL.Tint.GetLuminance() < 0.35f);
	TestTrue(TEXT("an ion storm glows of itself in its own colour, and flashes far more often than a thunderhead"), IL.Glow.B > IL.Glow.G && IL.Glow.GetLuminance() > 0.f && TL.Glow.GetLuminance() == 0.f && IL.LightningRate > TL.LightningRate * 2.f);
	TestTrue(TEXT("thunder flashes, dust barely; nothing without storms"), TL.LightningRate > 0.f && TL.LightningBrightness > 0.f && DL.LightningRate < TL.LightningRate && NL.LightningRate == 0.f && NL.Cover == 0.f);
	// A giant's thunderstorms stand in its belts.
	FPlanetWeatherSpec Giant;
	Giant.Seed = Seed; Giant.Zonal = 1.f; Giant.BandScale = SlonkWeather::BandScaleForJets(5.5f); Giant.Storms = EStormKind::Thunder; Giant.StormAmount = 0.7f;
	TArray<FColor> GMap;
	SlonkWeather::Generate(Giant, W, H, GMap);
	double InBelts = 0.0, InZones = 0.0; int32 NB = 0, NZ = 0;
	for (const FColor& Px : GMap) { (Px.B < 128 ? InBelts : InZones) += Px.A / 255.0; (Px.B < 128 ? NB : NZ) += 1; }
	InBelts /= FMath::Max(NB, 1); InZones /= FMath::Max(NZ, 1);
	AddInfo(FString::Printf(TEXT("a giant's storms: %.3f in its belts, %.3f in its zones"), InBelts, InZones));
	TestTrue(TEXT("a giant's thunderstorms stand in its belts"), InBelts > 0.02 && InBelts > InZones * 3.0);
	EStormKind K = EStormKind::None;
	TestTrue(TEXT("each kind by its name"), SlonkWeather::StormNamed(TEXT("Ion"), K) && K == EStormKind::Ion && SlonkWeather::StormNamed(TEXT("dust"), K) && K == EStormKind::Dust && !SlonkWeather::StormNamed(TEXT("rain"), K));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkWeatherWindTest, "Slonk.Weather.Wind", SLONK_TEST_FLAGS)
bool FSlonkWeatherWindTest::RunTest(const FString& Parameters)
{
	// The wind at the clouds: on an Earth easterly trades in the tropics blowing in toward the equator, westerlies over
	// the middle latitudes, the other way round on a world turning the other way; round a storm the wind turns its way
	// and spirals in; a slow spinner's deck superrotates, a giant's jets alternate, a locked world's air flows out from
	// under its star. The flow map holds the way it blows and its speed, and cirrus somewhere but not everywhere.
	using namespace SlonkWeatherTestHelpers;
	FPlanetWeatherSpec Spec;
	Spec.Seed = FVector(3.1, 7.7, 1.3);
	Spec.Circulation = SlonkWeather::Circulate(EarthAir());
	const TArray<FWeatherStorm> NoStorms;
	auto At = [](double LatDeg, double LonDeg) { const double La = FMath::DegreesToRadians(LatDeg), Lo = FMath::DegreesToRadians(LonDeg); return FVector(FMath::Cos(La) * FMath::Cos(Lo), FMath::Cos(La) * FMath::Sin(Lo), FMath::Sin(La)); };
	auto EastOf = [](const FVector& D) { return FVector::CrossProduct(FVector::ZAxisVector, D).GetSafeNormal(); };
	auto NorthOf = [&](const FVector& D) { return FVector::CrossProduct(D, EastOf(D)); };
	const FVector Trade = At(15.0, 30.0), Mid = At(45.0, 30.0), SouthMid = At(-45.0, 30.0);
	const FVector WT = SlonkWeather::WindAt(Spec, NoStorms, Trade), WM = SlonkWeather::WindAt(Spec, NoStorms, Mid), WS = SlonkWeather::WindAt(Spec, NoStorms, SouthMid);
	AddInfo(FString::Printf(TEXT("an Earth's winds: at 15 N %.2f east %.2f north; at 45 N %.2f east; at 45 S %.2f east"),
		FVector::DotProduct(WT, EastOf(Trade)), FVector::DotProduct(WT, NorthOf(Trade)), FVector::DotProduct(WM, EastOf(Mid)), FVector::DotProduct(WS, EastOf(SouthMid))));
	TestTrue(TEXT("easterly trades blowing in toward the equator"), FVector::DotProduct(WT, EastOf(Trade)) < -0.1 && FVector::DotProduct(WT, NorthOf(Trade)) < 0.0);
	TestTrue(TEXT("westerlies over the middle latitudes of both hemispheres"), FVector::DotProduct(WM, EastOf(Mid)) > 0.5 && FVector::DotProduct(WS, EastOf(SouthMid)) > 0.5);
	TestTrue(TEXT("the wind lies along the ground"), FMath::Abs(FVector::DotProduct(WM, Mid)) < 1e-4);
	// No jump at the cells' edges (found with the wind view: the westerlies stopped dead at 60 degrees), on an Earth or a
	// fast spinner of five cells.
	FCirculationInput FastIn = EarthAir(); FastIn.SpinDegPerSec = 360.0 / (9.0 * 3600.0);
	FPlanetWeatherSpec Fast = Spec; Fast.Circulation = SlonkWeather::Circulate(FastIn);
	float WorstJump = 0.f;
	for (const FPlanetWeatherSpec* Sp : { &Spec, &Fast })
	{
		float Was = 0.f;
		for (int32 i = 0; i <= 900; ++i)
		{
			const FVector D = At(i * 0.1, 0.0);
			const float U = (float)FVector::DotProduct(SlonkWeather::WindAt(*Sp, NoStorms, D), EastOf(D));
			if (i > 0) { WorstJump = FMath::Max(WorstJump, FMath::Abs(U - Was)); }
			Was = U;
		}
	}
	AddInfo(FString::Printf(TEXT("the biggest change in the zonal wind over a tenth of a degree: %.3f"), WorstJump));
	TestTrue(TEXT("the wind runs on across the cells' edges"), WorstJump < 0.05f);
	FPlanetWeatherSpec Back = Spec;
	Back.Circulation.SpinSense = -1.f;
	TestTrue(TEXT("a world turning the other way has its westerlies the other way"), FVector::DotProduct(SlonkWeather::WindAt(Back, NoStorms, Mid), EastOf(Mid)) < -0.5);

	FWeatherStorm Low;
	Low.Centre = At(50.0, 0.0); Low.Reach = 0.3f; Low.Sense = 1.f; Low.bTropical = false;
	const FVector Near = At(50.0, 0.0) * FMath::Cos(0.1) + EastOf(At(50.0, 0.0)) * FMath::Sin(0.1);
	const FVector Wl = SlonkWeather::WindAt(Spec, { Low }, Near.GetSafeNormal());
	const FVector Round = FVector::CrossProduct(Low.Centre, Near.GetSafeNormal()).GetSafeNormal();
	const FVector Inward = -(Near.GetSafeNormal() - Low.Centre * FVector::DotProduct(Near.GetSafeNormal(), Low.Centre)).GetSafeNormal();
	AddInfo(FString::Printf(TEXT("near a low: %.2f round it its way, %.2f in toward it"), FVector::DotProduct(Wl, Round), FVector::DotProduct(Wl, Inward)));
	TestTrue(TEXT("round a storm the wind turns its way and spirals in"), FVector::DotProduct(Wl, Round) > 0.3 && FVector::DotProduct(Wl, Inward) > 0.05);

	FCirculationInput SlowIn = EarthAir(); SlowIn.SpinDegPerSec = 360.0 / (70.0 * 3600.0);
	FPlanetWeatherSpec Slow = Spec; Slow.Circulation = SlonkWeather::Circulate(SlowIn);
	TestTrue(TEXT("a slow spinner's deck superrotates"), FVector::DotProduct(SlonkWeather::WindAt(Slow, NoStorms, Trade), EastOf(Trade)) > 0.4);
	FPlanetWeatherSpec Giant; Giant.Zonal = 1.f; Giant.BandScale = SlonkWeather::BandScaleForJets(5.f); Giant.Circulation.Jets = 5.f; Giant.Circulation.SpinSense = 1.f;
	int32 Flips = 0; float Was = 0.f;
	for (int32 i = 0; i <= 90; ++i)
	{
		const float U = (float)FVector::DotProduct(SlonkWeather::WindAt(Giant, NoStorms, At(i, 0.0)), EastOf(At(i, 0.0)));
		Flips += i > 0 && FMath::Sign(U) != FMath::Sign(Was) ? 1 : 0; Was = U;
	}
	AddInfo(FString::Printf(TEXT("a giant's jets change direction %d times from the equator to a pole"), Flips));
	TestTrue(TEXT("a giant's jets alternate, prograde at the equator"), Flips >= 6 && FVector::DotProduct(SlonkWeather::WindAt(Giant, NoStorms, At(0.0, 0.0)), EastOf(At(0.0, 0.0))) > 0.5);
	FCirculationInput LockIn = EarthAir(); LockIn.bLocked = true; LockIn.SpinDegPerSec = 0.0; LockIn.StarBearing = FVector::XAxisVector;
	FPlanetWeatherSpec Locked = Spec; Locked.Circulation = SlonkWeather::Circulate(LockIn);
	const FVector Off = At(30.0, 20.0), Wo = SlonkWeather::WindAt(Locked, NoStorms, Off);
	TestTrue(TEXT("a locked world's air flows out from under its star"), FVector::DotProduct(Wo, FVector::XAxisVector) < 0.0 && Wo.Size() > 0.1);

	TArray<FColor> Map, Flow;
	const int32 W = 256, H = 128;
	SlonkWeather::Generate(Spec, W, H, Map, &Flow);
	int32 WithCirrus = 0, Mismatch = 0;
	for (int32 Row = 0; Row < H; ++Row)
	{
		for (int32 Col = 0; Col < W; ++Col)
		{
			const FColor& F = Flow[Row * W + Col];
			WithCirrus += F.A > 60 ? 1 : 0;
			// The way it blows, read back, against the wind there (where it blows at all).
			const FVector D = WeatherTexelDir(Col, Row, W, H);
			const FVector Wv = SlonkWeather::WindAt(Spec, SlonkWeather::Storms(Spec), D);
			if (Wv.Size() < 0.2) { continue; }
			const FVector Back3 = EastOf(D) * (F.R / 127.5 - 1.0) + NorthOf(D) * (F.G / 127.5 - 1.0);
			Mismatch += FVector::DotProduct(Back3.GetSafeNormal(), Wv.GetSafeNormal()) < 0.95 ? 1 : 0;
		}
	}
	AddInfo(FString::Printf(TEXT("the flow map: cirrus over %.1f%% of it; %d texels off the wind"), 100.0 * WithCirrus / (W * H), Mismatch));
	TestTrue(TEXT("the flow map holds the way the wind blows"), Mismatch < W * H / 200);
	TestTrue(TEXT("cirrus somewhere, not everywhere"), WithCirrus > W * H / 100 && WithCirrus < W * H / 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkWeatherViewsTest, "Slonk.Weather.Views", SLONK_TEST_FLAGS)
bool FSlonkWeatherViewsTest::RunTest(const FString& Parameters)
{
	// The debug views: each by its name, each an image the map's size that differs from the others; the wind's with
	// arrows on it, the circulation's red where the air rises over the equator and blue where it sinks in the
	// subtropics, and the ground's views a flat grey on a world without ground.
	using namespace SlonkWeatherTestHelpers;
	FPlanetWeatherSpec Spec;
	Spec.Seed = FVector(3.1, 7.7, 1.3);
	Spec.Circulation = SlonkWeather::Circulate(EarthAir());
	Spec.Storms = EStormKind::Thunder; Spec.StormAmount = 0.6f;
	const int32 W = 256, H = 128;
	TArray<FColor> Map, Flow;
	FWeatherDebugLayers Layers;
	SlonkWeather::Generate(Spec, W, H, Map, &Flow, &Layers);
	int32 Named = 0;
	TArray<uint32> Hashes;
	for (int32 i = 1; i < (int32)EWeatherView::Count; ++i)
	{
		EWeatherView V = EWeatherView::Off;
		Named += SlonkWeather::ViewNamed(SlonkWeather::ViewName((EWeatherView)i), V) && V == (EWeatherView)i ? 1 : 0;
		TArray<FColor> Img;
		SlonkWeather::DebugImage((EWeatherView)i, Spec.Storms, W, H, Map, Flow, Layers, 0.45f, Img);
		Hashes.Add(Img.Num() == W * H ? FCrc::MemCrc32(Img.GetData(), Img.Num() * sizeof(FColor)) : 0u);
	}
	TestEqual(TEXT("every view by its name"), Named, (int32)EWeatherView::Count - 1);
	TArray<FColor> WindImg, RiseImg, LandImg;
	SlonkWeather::DebugImage(EWeatherView::Wind, Spec.Storms, W, H, Map, Flow, Layers, 0.45f, WindImg);
	SlonkWeather::DebugImage(EWeatherView::Rise, Spec.Storms, W, H, Map, Flow, Layers, 0.45f, RiseImg);
	SlonkWeather::DebugImage(EWeatherView::Land, Spec.Storms, W, H, Map, Flow, Layers, 0.45f, LandImg);
	int32 Arrows = 0;
	for (const FColor& C : WindImg) { Arrows += C == FColor::White ? 1 : 0; }
	// Wherever the air plainly rises the view is red, wherever it plainly sinks blue (off the grid lines and coasts).
	int32 Rising = 0, Sinking = 0, Wrong = 0;
	for (int32 i = 0; i < W * H; i += 7)
	{
		const float R = Layers.Rise[i];
		const FColor& C = RiseImg[i];
		if (C.R > 200 && C.G > 200 && C.B > 200) { continue; }
		if (R > 0.6f) { ++Rising; Wrong += C.R > C.B ? 0 : 1; }
		if (R < -0.6f) { ++Sinking; Wrong += C.B > C.R ? 0 : 1; }
	}
	AddInfo(FString::Printf(TEXT("%d arrow pixels on the wind view; the rise view: %d rising and %d sinking texels looked at, %d the wrong colour"), Arrows, Rising, Sinking, Wrong));
	TestTrue(TEXT("arrows on the wind view"), Arrows > W * H / 200);
	TestTrue(TEXT("rising air red, sinking blue"), Rising > 50 && Sinking > 50 && Wrong < (Rising + Sinking) / 50);
	TestTrue(TEXT("no ground: its views a flat grey"), LandImg[70 * W + 40] == LandImg[90 * W + 100]);
	bool bDistinct = true;
	for (int32 i = 0; i < Hashes.Num(); ++i) { for (int32 j = i + 1; j < Hashes.Num(); ++j) { bDistinct &= Hashes[i] != Hashes[j] || i >= (int32)EWeatherView::Land - 1; } }
	TestTrue(TEXT("each view of the weather its own image"), bDistinct);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkWeatherGroundTest, "Slonk.Weather.Ground", SLONK_TEST_FLAGS)
bool FSlonkWeatherGroundTest::RunTest(const FString& Parameters)
{
	// The ground under the weather. A world with ground has its tropical cyclones born over its sea, and they wane as
	// they come ashore. The weather is laid out over the ground and turned onto the shell: a map made with the shell
	// turned 40 degrees from the ground has its land 40 degrees round from the unturned map's. Under sinking air the land
	// is clearer than the sea. A world without a climate (a Venus) keeps its thunder. The ground read once and given
	// makes the same map as the ground read by the map itself.
	using namespace SlonkWeatherTestHelpers;
	FPlanetTerrainParams P;
	P.Seed = FVector(3.1, 7.7, 1.3);
	P.RadiusCm = 6.371e8;
	P.ReliefCm = SlonkTerrain::ReliefForRadius(0.0016, P.RadiusCm);
	P.OceanDepthCm = SlonkTerrain::ReliefForRadius(0.0008, P.RadiusCm);
	P.Mountains = 0.6f; P.Moisture = 0.55f; P.SnowlineCm = 5.0e5;
	FPlanetWeatherSpec Spec;
	Spec.Seed = FVector(4.1, 9.3, 2.2);
	Spec.Fronts = 0.5f;
	FCirculationInput In = EarthAir();
	In.Moisture = 1.f;
	Spec.Circulation = SlonkWeather::Circulate(In);
	Spec.Storms = EStormKind::Thunder; Spec.StormAmount = 0.6f;
	Spec.bTerrain = true; Spec.Terrain = P;
	int32 AtSea = 0, Tropical = 0, Ashore = 0, Waned = 0;
	for (int32 Day = 0; Day < 30; ++Day)
	{
		Spec.Time = Day * 86400.0;
		for (const FWeatherStorm& S : SlonkWeather::Storms(Spec))
		{
			if (!S.bTropical) { continue; }
			++Tropical;
			AtSea += SlonkTerrain::SampleStructure(P, S.Born, 2.0e7).bWater ? 1 : 0;
			// Ashore in the middle of its life: weaker than its life alone would make it.
			if (S.Age > 0.25f && S.Age < 0.5f && !SlonkTerrain::SampleStructure(P, S.Centre, 2.0e7).bWater) { ++Ashore; Waned += S.Strength < 0.6f ? 1 : 0; }
		}
	}
	Spec.Time = 0.0;
	AddInfo(FString::Printf(TEXT("over 30 days, %d of %d tropical cyclones born over the sea; %d of %d ashore in their prime waned"), AtSea, Tropical, Waned, Ashore));
	TestTrue(TEXT("tropical cyclones born over the sea"), Tropical > 0 && AtSea == Tropical);
	TestTrue(TEXT("and waning ashore"), Waned == Ashore);

	const int32 W = 512, H = 256;
	TArray<FColor> Map0, Map40, Flow;
	FWeatherDebugLayers L0, L40;
	Spec.GroundYawDeg = 0.f;
	SlonkWeather::Generate(Spec, W, H, Map0, &Flow, &L0);
	Spec.GroundYawDeg = 40.f;
	SlonkWeather::Generate(Spec, W, H, Map40, nullptr, &L40);
	// (Not exactly: 40 degrees is not a whole number of the ground grid's cells, so the coasts blur a little apart.)
	int32 Same = 0, Wrong = 0, Looked = 0;
	const int32 Shift = FMath::RoundToInt32(W * 40.f / 360.f);
	for (int32 Row = 10; Row < H - 10; ++Row)
	{
		for (int32 Col = 0; Col < W; ++Col)
		{
			++Looked;
			const bool bLand = L40.Land[Row * W + Col] >= 0.5f;
			Same += bLand == (L0.Land[Row * W + (Col + Shift) % W] >= 0.5f) ? 1 : 0;
			Wrong += bLand == (L0.Land[Row * W + (Col - Shift + W) % W] >= 0.5f) ? 1 : 0;
		}
	}
	AddInfo(FString::Printf(TEXT("the shell turned 40 degrees: its land matches the unturned map's 40 degrees round on %.1f%% of it, 40 degrees the other way on %.1f%%"),
		100.0 * Same / Looked, 100.0 * Wrong / Looked));
	TestTrue(TEXT("the ground is read where it lies under the shell"), Same > Looked * 93 / 100 && Wrong < Same - Looked / 10);

	double LandM = 0.0, SeaM = 0.0; int32 NL = 0, NS = 0;
	for (int32 i = 0; i < W * H; ++i)
	{
		if (L0.Rise[i] > -0.6f) { continue; }
		(L0.Land[i] >= 0.5f ? LandM : SeaM) += Map0[i].R / 255.0;
		(L0.Land[i] >= 0.5f ? NL : NS) += 1;
	}
	LandM /= FMath::Max(NL, 1); SeaM /= FMath::Max(NS, 1);
	AddInfo(FString::Printf(TEXT("under sinking air: masses %.3f over land, %.3f over sea"), LandM, SeaM));
	TestTrue(TEXT("under sinking air the land is clearer than the sea"), NL > 100 && NS > 100 && LandM < SeaM);

	FPlanetWeatherSpec Venus = Spec;
	Venus.GroundYawDeg = 0.f;
	Venus.bClimate = false;
	P.SnowlineCm = 0.0;
	Venus.Terrain = P;
	TArray<FColor> VMap;
	FWeatherDebugLayers VL;
	SlonkWeather::Generate(Venus, W, H, VMap, nullptr, &VL);
	int32 VStorm = 0;
	for (const FColor& C : VMap) { VStorm += C.A > 25 ? 1 : 0; }
	AddInfo(FString::Printf(TEXT("a world without a climate: %d stormy texels"), VStorm));
	TestTrue(TEXT("a world without a climate keeps its thunder, and has no warmth to show"), VStorm > W * H / 500 && !VL.bClimate && VL.bGround);

	FPlanetWeatherSpec Given = Spec;
	Given.GroundYawDeg = 0.f;
	Given.Ground = MakeShared<FWeatherGround, ESPMode::ThreadSafe>(SlonkWeather::ReadGround(Given.Terrain, Given.bClimate));
	TArray<FColor> GMap, GFlow;
	SlonkWeather::Generate(Given, W, H, GMap, &GFlow);
	TestTrue(TEXT("the ground read once and given makes the same map as the ground read by the map"), GMap == Map0 && GFlow == Flow);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkWeatherSampleTest, "Slonk.Weather.Sample", SLONK_TEST_FLAGS)
bool FSlonkWeatherSampleTest::RunTest(const FString& Parameters)
{
	// The map read on the CPU as the materials' sampler reads it: at a texel's middle, in the direction the generator
	// made that texel for, the texel itself; half way to the next, the mean of the two; round the seam at 180 degrees
	// of longitude without a break; and not at all from a map of the wrong size.
	using namespace SlonkWeatherTestHelpers;
	const int32 W = 256, H = 128;
	TArray<FColor> Map;
	WeatherMapForTest(Map, W, H, FVector(5.5, 2.2, 8.8));
	double Worst = 0.0, WorstBetween = 0.0;
	int32 Read = 0;
	for (int32 i = 0; i < 400; ++i)
	{
		// Texels all over the map, the seam's columns and the polar rows among them.
		const int32 Col = i % 8 == 0 ? (i % 16 == 0 ? 0 : W - 1) : (i * 37) % W, Row = i % 10 == 0 ? (i % 20 == 0 ? 0 : H - 1) : (i * 53) % H;
		float M = 0.f, C = 0.f;
		if (!SlonkWeather::SampleAt(Map, W, H, WeatherTexelDir(Col, Row, W, H), M, C)) { continue; }
		++Read;
		const FColor& Px = Map[Row * W + Col];
		Worst = FMath::Max3(Worst, (double)FMath::Abs(M - Px.R / 255.f), (double)FMath::Abs(C - Px.G / 255.f));
		// Half way to the next texel east, across the seam for the last column.
		const FColor& East = Map[Row * W + (Col + 1) % W];
		if (SlonkWeather::SampleAt(Map, W, H, WeatherTexelDir(Col + 0.5, Row, W, H), M, C))
		{
			WorstBetween = FMath::Max3(WorstBetween, (double)FMath::Abs(M - 0.5f * (Px.R + East.R) / 255.f), (double)FMath::Abs(C - 0.5f * (Px.G + East.G) / 255.f));
		}
	}
	AddInfo(FString::Printf(TEXT("%d texels read at their middles: off by %.5f at most; half way to the next east: off the two's mean by %.5f at most"), Read, Worst, WorstBetween));
	TestEqual(TEXT("every one read"), Read, 400);
	TestTrue(TEXT("a texel's middle reads as the texel"), Worst < 0.002);
	TestTrue(TEXT("half way to the next reads as the mean of the two, round the seam too"), WorstBetween < 0.004);
	float M = 0.f, C = 0.f;
	TArray<FColor> Short;
	Short.SetNum(W * H - 1);
	TestFalse(TEXT("no reading from a map of another size, or none"), SlonkWeather::SampleAt(Short, W, H, FVector::XAxisVector, M, C) || SlonkWeather::SampleAt(TArray<FColor>(), 0, 0, FVector::XAxisVector, M, C));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkWeatherShadeTest, "Slonk.Weather.Shade", SLONK_TEST_FLAGS)
bool FSlonkWeatherShadeTest::RunTest(const FString& Parameters)
{
	// The shade over a place is read where the sun's light crosses the layer on its way down to it: straight overhead
	// with the sun at the zenith, away toward the sun the lower it stands (a layer 5 km up is crossed 5 km off with the
	// sun 45 degrees up), and the place itself for one above the layer or with no sun given. Only a deck shades all the
	// ground under it: a broken sky, where the sun comes and goes between the clouds, and a veil over four fifths of it,
	// which the sun still shines through, shade nothing as a whole (which cloud's shadow falls where is the renderer's
	// to know); a sky cloud all over but a thirtieth shades all of it, and in between more the more of it is cloud.
	const double R = 6.371e8, Layer = R + 5.0e5;
	const FVector Place(0.0, 0.0, R);
	double Up = 0.0;
	const FVector Over = SlonkWeather::SunThroughLayer(Place, FVector::ZAxisVector, Layer, Up);
	TestTrue(TEXT("straight overhead with the sun at the zenith"), Over.Equals(FVector(0.0, 0.0, Layer), 1.0) && FMath::IsNearlyEqual(Up, 1.0, 1e-9));
	const FVector Slant = SlonkWeather::SunThroughLayer(Place, FVector(1.0, 0.0, 1.0), Layer, Up);
	AddInfo(FString::Printf(TEXT("the sun 45 degrees up: its light crosses a layer 5 km up %.2f km toward it, standing %.3f high there"), Slant.X / 1.0e5, Up));
	TestTrue(TEXT("5 km toward a sun 45 degrees up, on the layer"), FMath::IsNearlyEqual(Slant.X, 5.0e5, 1.0e3) && FMath::IsNearlyEqual(Slant.Size(), Layer, 1.0) && Up > 0.70 && Up < 0.71);
	const FVector Above = SlonkWeather::SunThroughLayer(FVector(0.0, 0.0, Layer + 1.0e5), FVector(1.0, 0.0, 1.0), Layer, Up);
	TestTrue(TEXT("the place itself for one above the layer"), Above.Equals(FVector(0.0, 0.0, Layer + 1.0e5), 1e-6));
	TestTrue(TEXT("and with no sun given, the sun taken as overhead"), SlonkWeather::SunThroughLayer(Place, FVector::ZeroVector, Layer, Up).Equals(Place, 1e-6) && Up == 1.0);
	TestTrue(TEXT("no shade as a whole under a clear sky, a broken one or a veil"), SlonkWeather::DeckShade(0.f) == 0.f && SlonkWeather::DeckShade(0.54f) == 0.f && SlonkWeather::DeckShade(0.83f) == 0.f);
	TestTrue(TEXT("all of it under a deck"), SlonkWeather::DeckShade(0.97f) == 1.f && SlonkWeather::DeckShade(1.f) == 1.f && SlonkWeather::DeckShade(0.96f) > 0.9f);
	TestTrue(TEXT("and between them more the more of the sky is cloud"), SlonkWeather::DeckShade(0.9f) > 0.f && SlonkWeather::DeckShade(0.9f) < SlonkWeather::DeckShade(0.94f)
		&& SlonkWeather::DeckShade(0.94f) < 1.f && FMath::IsNearlyEqual(SlonkWeather::DeckShade(0.925f), 0.5f, 1e-3f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkWeatherSelfLitTest, "Slonk.Weather.SelfLit", SLONK_TEST_FLAGS)
bool FSlonkWeatherSelfLitTest::RunTest(const FString& Parameters)
{
	// The herds' dust and the leapers' spray light themselves, so no cloud's shadow falls on them: under cloud their
	// colour is dimmed by the sun's share of their light, as much of it as the cloud keeps. Under a clear sky they are
	// exactly as they were; under a deck the dust keeps a third of its light and the spray a little less; their opacity,
	// and everything else about them, is the same under any sky.
	SlonkFauna::FHerdDustInput In;
	In.SpeedMS = 3.4;
	In.Members = 20;
	In.Wet = 0.2;
	In.RadiusCm = 2000.0;
	In.Color = FLinearColor(0.62f, 0.52f, 0.38f, 0.45f);
	const SlonkFauna::FHerdDust Clear = SlonkFauna::HerdDustFor(In);
	In.Shade = 1.0;
	const SlonkFauna::FHerdDust Deck = SlonkFauna::HerdDustFor(In);
	In.Shade = 0.5;
	const SlonkFauna::FHerdDust Half = SlonkFauna::HerdDustFor(In);
	In.Shade = 7.0;
	const SlonkFauna::FHerdDust Over = SlonkFauna::HerdDustFor(In);
	AddInfo(FString::Printf(TEXT("the dust's red: %.3f under a clear sky, %.3f under half a sky of cloud, %.3f under a deck"), Clear.Color.R, Half.Color.R, Deck.Color.R));
	TestTrue(TEXT("the dust exactly as given under a clear sky"), Clear.Color == FLinearColor(0.62f, 0.52f, 0.38f, 0.45f) && Clear.Rate > 0.f);
	TestTrue(TEXT("a third of its light left under a deck, each channel alike"), FMath::IsNearlyEqual(Deck.Color.R, 0.62f * 0.32f, 1e-4f) && FMath::IsNearlyEqual(Deck.Color.G, 0.52f * 0.32f, 1e-4f)
		&& FMath::IsNearlyEqual(Deck.Color.B, 0.38f * 0.32f, 1e-4f));
	TestTrue(TEXT("half way between under half a sky of cloud, and no darker than a deck's however much shade is asked"),
		FMath::IsNearlyEqual(Half.Color.R, 0.5f * (Clear.Color.R + Deck.Color.R), 1e-4f) && Over.Color == Deck.Color);
	TestTrue(TEXT("its opacity, rate, size and reach the same under any sky"), Deck.Color.A == Clear.Color.A && Deck.Rate == Clear.Rate && Deck.Size == Clear.Size && Deck.Radius == Clear.Radius);

	SlonkFauna::FFishSplashInput Sp;
	Sp.SizeCm = 80.0;
	const SlonkFauna::FFishSplash Spray = SlonkFauna::FishSplashFor(Sp);
	Sp.Shade = 1.0;
	const SlonkFauna::FFishSplash Dim = SlonkFauna::FishSplashFor(Sp);
	TestTrue(TEXT("the spray the foam's own colour under a clear sky"), Spray.Color == SlonkFauna::FoamColor(Sp.Shallow, Sp.Ocean));
	TestTrue(TEXT("under a deck a little over a quarter of its light, its opacity and size the same"), FMath::IsNearlyEqual(Dim.Color.R, Spray.Color.R * 0.28f, 1e-4f)
		&& FMath::IsNearlyEqual(Dim.Color.B, Spray.Color.B * 0.28f, 1e-4f) && Dim.Color.A == Spray.Color.A && Dim.Size == Spray.Size);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkWeatherMovesTest, "Slonk.Weather.Moves", SLONK_TEST_FLAGS)
bool FSlonkWeatherMovesTest::RunTest(const FString& Parameters)
{
	// The weather moves with the game's clock. The clouds' patterns drift west in an Earth's trades and east under its
	// westerlies, a giant's band by band, not at all on a locked world (its clouds stand under its star); carried and
	// carried back is where it was, and the drift map holds the drift. Each storm lives a few days: born and dying weak,
	// strong between, carried along its track without a jump (a low east and a little poleward, thousands of km in its
	// life; a tropical cyclone west in the trades, then poleward and recurving east), the next born as the last dies.
	// The map hours on is the map before carried by the drift, more nearly than the map before as it was or carried the
	// other way; a layer of its noise born again shows no jump; still weather does not change; a map's mips are means of
	// four; and a world's map takes so long to make.
	using namespace SlonkWeatherTestHelpers;
	FPlanetWeatherSpec Spec;
	Spec.Seed = FVector(3.1, 7.7, 1.3);
	Spec.Fronts = 0.5f;
	Spec.Circulation = SlonkWeather::Circulate(EarthAir());
	const float Rate = Spec.Circulation.WindRate;
	AddInfo(FString::Printf(TEXT("an Earth's winds carry its weather %.2e radians a second at a wind of 1 (%.0f m/s); its layers of noise live %.1f days"),
		Rate, Rate * 6.371e6f, SlonkWeather::LayerLife(Spec) / 86400.0));
	TestTrue(TEXT("an Earth's jets about 30 m/s"), FMath::IsNearlyEqual(Rate * 6.371e6f, 30.f, 1.f));
	const float Trades = SlonkWeather::DriftAt(Spec, FMath::DegreesToRadians(15.f)), West = SlonkWeather::DriftAt(Spec, FMath::DegreesToRadians(45.f)),
		South = SlonkWeather::DriftAt(Spec, FMath::DegreesToRadians(-45.f));
	AddInfo(FString::Printf(TEXT("the patterns' drift: %.2f at 15 degrees, %.2f at 45, %.2f at 45 south"), Trades, West, South));
	TestTrue(TEXT("west in the trades, east under the westerlies of both hemispheres"), Trades < -0.1f && West > 0.2f && South > 0.2f);
	FPlanetWeatherSpec Giant;
	Giant.Zonal = 1.f; Giant.BandScale = SlonkWeather::BandScaleForJets(5.f); Giant.Circulation.Jets = 5.f; Giant.Circulation.SpinSense = 1.f; Giant.Circulation.WindRate = 1.4e-6f;
	int32 Flips = 0;
	for (int32 i = 1; i <= 90; ++i)
	{
		Flips += FMath::Sign(SlonkWeather::DriftAt(Giant, FMath::DegreesToRadians((float)i))) != FMath::Sign(SlonkWeather::DriftAt(Giant, FMath::DegreesToRadians(i - 1.f))) ? 1 : 0;
	}
	FCirculationInput LockIn = EarthAir(); LockIn.bLocked = true; LockIn.SpinDegPerSec = 0.0; LockIn.StarBearing = FVector::XAxisVector;
	FPlanetWeatherSpec Locked = Spec; Locked.Circulation = SlonkWeather::Circulate(LockIn);
	TestTrue(TEXT("a giant's bands drift each its own way; a locked world's clouds stand under its star"), Flips >= 6 && SlonkWeather::DriftAt(Locked, 0.3f) == 0.f && Locked.Circulation.WindRate > 0.f);
	const FVector D = FVector(0.3, 0.5, 0.6).GetSafeNormal();
	// A slow spinner's one cell under a deck: the deck superrotates, its cloud top lapping a Venus-sized world in some 4
	// to 5 days (Venus's, near 100 m/s) at its equator, about as fast in speed out to 50 degrees (a little faster in its
	// mid-latitude jet) and slowing to nothing over the poles; one cell under heaps keeps half its wind.
	{
		FCirculationInput SlowIn = EarthAir(); SlowIn.RadiusKm = 6051.0; SlowIn.SpinDegPerSec = -360.0 / (243.0 * 86400.0);
		FPlanetWeatherSpec Slow = Spec; Slow.Circulation = SlonkWeather::Circulate(SlowIn); Slow.Superrotation = 1.f;
		const auto SpeedAt = [&](const FPlanetWeatherSpec& S, float Deg)
		{
			const float Lat = FMath::DegreesToRadians(Deg);
			return SlonkWeather::DriftAt(S, Lat) * S.Circulation.WindRate * FMath::Cos(Lat) * 6.051e6;
		};
		const double Eq = SlonkWeather::DriftAt(Slow, 0.f) * Slow.Circulation.WindRate;
		const double LapDays = Eq != 0.0 ? UE_DOUBLE_TWO_PI / FMath::Abs(Eq) / 86400.0 : 1.0e9;
		const double VEq = SpeedAt(Slow, 0.f), V50 = SpeedAt(Slow, 50.f), V70 = SpeedAt(Slow, 70.f), V88 = SpeedAt(Slow, 88.f);
		FPlanetWeatherSpec Heaped = Slow; Heaped.Superrotation = 0.f;
		const double VHeaped = SpeedAt(Heaped, 0.f);
		AddInfo(FString::Printf(TEXT("a Venus's one cell: %d cell(s), its deck lapping the world in %.1f days at the equator; %.0f m/s there, %.0f at 50 degrees, %.0f at 70, %.0f at 88; under heaps %.0f m/s"),
			Slow.Circulation.Cells, LapDays, VEq, V50, V70, V88, VHeaped));
		TestTrue(TEXT("a slow spinner's deck laps it in 4 to 5 days"), Slow.Circulation.Cells == 1 && LapDays > 4.0 && LapDays < 5.0);
		TestTrue(TEXT("as fast out to 50 degrees, a little faster in its jet, slowing toward the poles"), V50 / VEq > 1.0 && V50 / VEq < 1.15 && FMath::Abs(V70) < FMath::Abs(V50) && FMath::Abs(V88) < 0.1 * FMath::Abs(VEq));
		TestTrue(TEXT("one cell under heaps keeps half its wind"), FMath::Abs(VHeaped) > 15.0 && FMath::Abs(VHeaped) < 30.0 && FMath::Sign(VHeaped) == FMath::Sign(VEq));
		// A Venus with a day and a night to fly through (its day rolled as other worlds', 9 to 71 hours): its deep air (a
		// scale height of 16 km) runs in one cell, its deck superrotating, in a day of 48 hours; in a day of 12 in cells
		// as an Earth's, its deck at their pace.
		FCirculationInput LongIn = EarthAir(); LongIn.RadiusKm = 6051.0; LongIn.ScaleHeightKm = 16.f; LongIn.bWarmSeas = false;
		FCirculationInput ShortIn = LongIn;
		LongIn.SpinDegPerSec = 360.0 / (48.0 * 3600.0);
		ShortIn.SpinDegPerSec = 360.0 / (12.0 * 3600.0);
		FPlanetWeatherSpec Long = Spec; Long.Circulation = SlonkWeather::Circulate(LongIn); Long.Superrotation = 1.f;
		FPlanetWeatherSpec Short = Spec; Short.Circulation = SlonkWeather::Circulate(ShortIn); Short.Superrotation = 1.f;
		const double VLong = SpeedAt(Long, 0.f), VShort = SpeedAt(Short, 0.f);
		AddInfo(FString::Printf(TEXT("a Venus with a 48-hour day: %d cell(s), its deck %.0f m/s at the equator; with a 12-hour day: %d cells, its deck %.0f m/s"),
			Long.Circulation.Cells, VLong, Short.Circulation.Cells, VShort));
		TestTrue(TEXT("a Venus on a 48-hour day: one cell, its deck superrotating; on a 12-hour day: cells, its deck at their pace"),
			Long.Circulation.Cells == 1 && FMath::Abs(VLong) > 80.0 && FMath::Abs(VLong) < 120.0 && Short.Circulation.Cells >= 3 && FMath::Abs(VShort) < 40.0);
	}
	const FVector There = SlonkWeather::Drifted(Spec, D, 0.05f), Back = SlonkWeather::Drifted(Spec, There, -0.05f);
	TestTrue(TEXT("carried and carried back is where it was, along its latitude"), Back.Equals(D, 1e-5) && FMath::IsNearlyEqual(There.Z, D.Z, 1e-5) && !There.Equals(D, 1e-3));
	TArray<FColor> DImg;
	SlonkWeather::DriftImage(Spec, 4, 256, DImg);
	float Worst = 0.f;
	for (int32 Row = 0; Row < 256; ++Row)
	{
		const FColor& C = DImg[Row * 4 + 2];
		const float Read = ((C.R * 256.f + C.G) / 65535.f - 0.5f) * 8.f;
		Worst = FMath::Max(Worst, FMath::Abs(Read - SlonkWeather::DriftAt(Spec, (0.5f - (Row + 0.5f) / 256.f) * PI)));
	}
	TestTrue(TEXT("the drift map holds the drift"), Worst < 1e-3f);

	// Forty days of storms, every half hour, each slot's lives followed.
	struct FLife { FVector Born = FVector::ZeroVector; FVector Last = FVector::ZeroVector; float First = 0.f, Now = 0.f, Peak = 0.f, WestMost = 0.f, Rel = 0.f; int32 Steps = 0; };
	auto LonRel = [](const FVector& A, const FVector& B) { return FMath::UnwindRadians((float)(FMath::Atan2(A.Y, A.X) - FMath::Atan2(B.Y, B.X))); };
	TArray<FLife> Lives;
	int32 Jumps = 0, Ended = 0, WeakEnds = 0, LowLives = 0, LowEast = 0, TropLives = 0, TropWest = 0, TropRecurved = 0;
	double LowKm = 0.0, LowMinKm = 1e9, LowMaxKm = 0.0;
	float StrongestTrop = 0.f;
	for (int32 Step = 0; Step <= 40 * 48; ++Step)
	{
		Spec.Time = Step * 1800.0;
		const TArray<FWeatherStorm> Now = SlonkWeather::Storms(Spec);
		Lives.SetNum(Now.Num());
		for (int32 i = 0; i < Now.Num(); ++i)
		{
			const FWeatherStorm& S = Now[i];
			FLife& L = Lives[i];
			if (L.Steps > 0 && S.Born == L.Born)
			{
				// The same life: on along its track, its strength changing smoothly.
				Jumps += FMath::Acos(FMath::Clamp(FVector::DotProduct(L.Last, S.Centre), -1.0, 1.0)) > 0.02 || FMath::Abs(S.Strength - L.Now) > 0.06f ? 1 : 0;
			}
			else
			{
				if (L.Steps > 0)
				{
					++Ended;
					WeakEnds += L.Now < 0.1f && S.Strength < 0.1f ? 1 : 0;
					// A life seen whole, from its birth.
					if (L.First < 0.1f && L.Steps > 10)
					{
						if (!S.bTropical)
						{
							++LowLives;
							const double Km = FMath::Acos(FMath::Clamp(FVector::DotProduct(L.Born, L.Last), -1.0, 1.0)) * 6371.0;
							LowKm += Km; LowMinKm = FMath::Min(LowMinKm, Km); LowMaxKm = FMath::Max(LowMaxKm, Km);
							LowEast += L.Rel > 0.f && FMath::Abs(L.Last.Z) > FMath::Abs(L.Born.Z) ? 1 : 0;
						}
						else
						{
							++TropLives;
							TropWest += L.WestMost < -0.05f ? 1 : 0;
							TropRecurved += L.Rel > L.WestMost + 0.05f && FMath::Abs(FMath::Asin(FMath::Clamp(L.Last.Z, -1.0, 1.0))) > FMath::DegreesToRadians(25.0) ? 1 : 0;
						}
					}
				}
				L = FLife();
				L.Born = S.Born;
				L.First = S.Strength;
			}
			L.Now = S.Strength;
			L.Peak = FMath::Max(L.Peak, S.Strength);
			L.Last = S.Centre;
			L.Rel = LonRel(S.Centre, S.Born);
			L.WestMost = FMath::Min(L.WestMost, L.Rel);
			++L.Steps;
			if (S.bTropical) { StrongestTrop = FMath::Max(StrongestTrop, S.Strength); }
		}
	}
	AddInfo(FString::Printf(TEXT("forty days: %d lives ended (%d weak as they died and the next was born); %d jumps; %d lows seen whole, travelling %.0f km on average (%.0f to %.0f), %d east and poleward; %d tropical cyclones seen whole, %d going west, %d recurving east past 25 degrees"),
		Ended, WeakEnds, Jumps, LowLives, LowLives ? LowKm / LowLives : 0.0, LowMinKm, LowMaxKm, LowEast, TropLives, TropWest, TropRecurved));
	TestTrue(TEXT("each storm born and dying weak, the next born as the last dies"), Ended > 20 && WeakEnds == Ended && StrongestTrop > 0.95f);
	TestEqual(TEXT("each storm carried along its track and changing its strength without a jump"), Jumps, 0);
	TestTrue(TEXT("a low carried east and a little poleward, thousands of km in its life"), LowLives > 10 && LowEast == LowLives && LowMinKm > 1500.0 && LowMaxKm < 10000.0);
	TestTrue(TEXT("a tropical cyclone west in the trades, then poleward and recurving east"), TropLives >= 3 && TropWest == TropLives && TropRecurved == TropLives);
	Spec.Time = 0.0;

	// The map moves.
	const int32 W = 1024, H = 512;
	auto Map = [&](double T, TArray<FColor>& Out) { FPlanetWeatherSpec S = Spec; S.Time = T; SlonkWeather::Generate(S, W, H, Out); };
	const double T0 = 5.0 * 86400.0 + 1234.0, Dt = 6.0 * 3600.0;
	TArray<FColor> A, B;
	Map(T0, A);
	Map(T0 + Dt, B);
	double Carried = 0.0, Opposite = 0.0, Still = 0.0; int32 Nn = 0;
	for (int32 Row = H / 12; Row < H - H / 12; Row += 2)
	{
		for (int32 Col = 0; Col < W; Col += 2)
		{
			const FVector Dir = WeatherTexelDir(Col, Row, W, H);
			const float Now = B[Row * W + Col].R / 255.f;
			float Mc = 0.f, Mo = 0.f, Cc = 0.f;
			SlonkWeather::SampleAt(A, W, H, SlonkWeather::Drifted(Spec, Dir, -Rate * (float)Dt), Mc, Cc);
			SlonkWeather::SampleAt(A, W, H, SlonkWeather::Drifted(Spec, Dir, Rate * (float)Dt), Mo, Cc);
			Carried += FMath::Abs(Now - Mc); Opposite += FMath::Abs(Now - Mo); Still += FMath::Abs(Now - A[Row * W + Col].R / 255.f);
			++Nn;
		}
	}
	Carried /= Nn; Opposite /= Nn; Still /= Nn;
	AddInfo(FString::Printf(TEXT("the masses six hours on, off the map before: %.4f carried by the drift, %.4f carried the other way, %.4f as it was"), Carried, Opposite, Still));
	TestTrue(TEXT("the map hours on is the map before carried by the drift"), Carried < Still * 0.85 && Carried < Opposite * 0.8);
	// A layer born again (its life's end, the other at its fullest), and easing back in (its weight eased up from nothing
	// between a fiftieth and a twelfth of its fullest, about a fortieth of its life on): no jump at either.
	const double Life = SlonkWeather::LayerLife(Spec);
	const double Tb = FMath::CeilToDouble(T0 / Life) * Life;
	for (const double Tj : { Tb, Tb + 0.025 * Life })
	{
		TArray<FColor> Before, After, Later;
		Map(Tj - 30.0, Before);
		Map(Tj + 30.0, After);
		Map(Tj + 30.0 + 3.0 * 3600.0, Later);
		// (A layer's rebirth would change the whole map at once; a sharp edge moving with its storm, a tropical cyclone's
		// eye, changes a texel or two in any minute.)
		double Reborn = 0.0, Hours = 0.0; int32 Biggest = 0, Moved = 0;
		for (int32 i = 0; i < W * H; ++i)
		{
			Reborn += FMath::Abs(After[i].R - Before[i].R) / 255.0;
			Hours += FMath::Abs(Later[i].R - After[i].R) / 255.0;
			Biggest = FMath::Max(Biggest, FMath::Abs((int32)After[i].R - (int32)Before[i].R));
			Moved += FMath::Abs((int32)After[i].R - (int32)Before[i].R) > 4 ? 1 : 0;
		}
		Reborn /= W * H; Hours /= W * H;
		const TCHAR* What = Tj == Tb ? TEXT("a layer born again") : TEXT("a layer easing back in");
		AddInfo(FString::Printf(TEXT("%s: the masses change %.4f a texel over that minute (at most %d of 255, %d texels by more than 4), %.4f over the three hours after"), What, Reborn, Biggest, Moved, Hours));
		TestTrue(FString::Printf(TEXT("%s shows no jump"), What), Reborn < Hours * 0.05 && Moved < W * H / 10000);
	}
	// The shell's fine detail is read from a fresh place in its volume each life: no two lives, nor a life's two phases,
	// read the same patch of it (its features are about 1 across; a seed a hair from the last's read the same detail).
	double Nearest = 1.0e9, MeanStep = 0.0;
	for (int64 c = 0; c < 200; ++c)
	{
		const FVector Ph0 = SlonkWeather::DetailSeed(c, 0), Ph1 = SlonkWeather::DetailSeed(c, 1), Next = SlonkWeather::DetailSeed(c + 1, 0);
		Nearest = FMath::Min(Nearest, FMath::Min(FVector::Dist(Ph0, Ph1), FVector::Dist(Ph0, Next)));
		MeanStep += FVector::Dist(Ph0, Next) / 200.0;
		if (Ph0.GetMin() < 0.0 || Ph0.GetMax() > 8.0) { AddError(TEXT("a detail seed outside the volume")); }
	}
	AddInfo(FString::Printf(TEXT("the detail's seeds: %.2f apart from life to life on average, the nearest two %.3f"), MeanStep, Nearest));
	TestTrue(TEXT("the detail read from a fresh place each life"), MeanStep > 2.5 && Nearest > 0.05);
	FPlanetWeatherSpec Still0 = Spec;
	Still0.Circulation.WindRate = 0.f;
	TArray<FColor> S0, S1;
	Still0.Time = 0.0; SlonkWeather::Generate(Still0, 256, 128, S0);
	Still0.Time = 1.0e6; SlonkWeather::Generate(Still0, 256, 128, S1);
	TestTrue(TEXT("still weather does not change"), S0 == S1);

	TArray<FColor> Small;
	for (int32 i = 0; i < 32; ++i) { Small.Add(FColor((uint8)(i * 8), 100, (uint8)(255 - i * 8), 255)); }
	const TSharedRef<FWeatherImage, ESPMode::ThreadSafe> Img = SlonkWeather::MakeImage(MoveTemp(Small), 8, 4);
	const FColor& Top = Img->Mips.Last()[0];
	TestTrue(TEXT("a map's mips are means of four, down to a row"), Img->Mips.Num() == 3 && Img->Mips[1].Num() == 8 && Img->Mips[2].Num() == 2 && Top.G == 100 && Img->IsValid());

	// How long a world's map takes (an Earth's 2048 by 1024, with its ground, read once beforehand as a world keeps it).
	FPlanetTerrainParams P;
	P.Seed = FVector(3.1, 7.7, 1.3);
	P.RadiusCm = 6.371e8;
	P.ReliefCm = SlonkTerrain::ReliefForRadius(0.0016, P.RadiusCm);
	P.OceanDepthCm = SlonkTerrain::ReliefForRadius(0.0008, P.RadiusCm);
	P.Mountains = 0.6f; P.Moisture = 0.55f; P.SnowlineCm = 5.0e5;
	FPlanetWeatherSpec World = Spec;
	World.Storms = EStormKind::Thunder; World.StormAmount = 0.6f;
	World.bTerrain = true; World.Terrain = P;
	const double G0 = FPlatformTime::Seconds();
	World.Ground = MakeShared<FWeatherGround, ESPMode::ThreadSafe>(SlonkWeather::ReadGround(P, true));
	const double G1 = FPlatformTime::Seconds();
	TArray<FColor> Big, BigFlow;
	World.Time = T0;
	SlonkWeather::Generate(World, 2048, 1024, Big, &BigFlow);
	const double G2 = FPlatformTime::Seconds();
	const TSharedRef<FWeatherImage, ESPMode::ThreadSafe> BigImg = SlonkWeather::MakeImage(MoveTemp(Big), 2048, 1024);
	const double G3 = FPlatformTime::Seconds();
	AddInfo(FString::Printf(TEXT("an Earth's map: its ground read in %.0f ms, the map made in %.0f ms, its mips in %.0f ms (%d of them)"), (G1 - G0) * 1000.0, (G2 - G1) * 1000.0, (G3 - G2) * 1000.0, BigImg->Mips.Num()));
	TestTrue(TEXT("a world's map made in a few seconds at most, off the game thread"), G2 - G1 < 8.0 && BigImg->Mips.Num() == 11);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkWeatherGroundHeldTest, "Slonk.Weather.GroundHeld", SLONK_TEST_FLAGS)
bool FSlonkWeatherGroundHeldTest::RunTest(const FString& Parameters)
{
	// What the ground holds in place (a range's caps, a rain shadow, a desert, a cool sea's deck) goes with the map no
	// further than where it was made. The map asked for with its ground layer is the map asked for without it; a world
	// without ground has a layer of 0.5 everywhere; the ground's share is large over part of a world and small over the
	// rest; and where it is large, the map carried on two hours with that share taken off where it came from and laid
	// back where its ground is (as the materials and CloudShadeAt read it) agrees with the map made two hours on better
	// than the map carried on alone, both where the ground holds a share and where the map carried there brought one.
	using namespace SlonkWeatherTestHelpers;
	FPlanetTerrainParams P;
	P.Seed = FVector(3.1, 7.7, 1.3);
	P.RadiusCm = 6.371e8;
	P.ReliefCm = SlonkTerrain::ReliefForRadius(0.0016, P.RadiusCm);
	P.OceanDepthCm = SlonkTerrain::ReliefForRadius(0.0008, P.RadiusCm);
	P.Mountains = 0.6f; P.Moisture = 0.55f; P.SnowlineCm = 5.0e5;
	FPlanetWeatherSpec Spec;
	Spec.Seed = FVector(4.1, 9.3, 2.2);
	Spec.Fronts = 0.5f;
	Spec.Circulation = SlonkWeather::Circulate(EarthAir());
	Spec.bTerrain = true; Spec.Terrain = P;
	Spec.Ground = MakeShared<FWeatherGround, ESPMode::ThreadSafe>(SlonkWeather::ReadGround(P, true));
	const int32 W = 1024, H = 512, GW = SlonkWeather::GroundW, GH = SlonkWeather::GroundH;
	const double T0 = 3.0 * 86400.0, T1 = T0 + 2.0 * 3600.0;
	TArray<FColor> Map, Flow, Layer, Plain, Later;
	Spec.Time = T0;
	SlonkWeather::Generate(Spec, W, H, Map, &Flow, nullptr, &Layer);
	SlonkWeather::Generate(Spec, W, H, Plain);
	TestTrue(TEXT("the map asked for with its ground layer is the map asked for without"), Map == Plain);
	TestEqual(TEXT("the ground layer its own size"), Layer.Num(), GW * GH);
	FPlanetWeatherSpec Bare = Spec;
	Bare.bTerrain = false; Bare.Ground.Reset();
	TArray<FColor> BareMap, BareLayer;
	SlonkWeather::Generate(Bare, 256, 128, BareMap, nullptr, nullptr, &BareLayer);
	int32 Off = 0;
	for (const FColor& Px : BareLayer) { Off += Px.R != 128 || Px.G != 128 || Px.B != 0 || Px.A != 153 ? 1 : 0; }
	TestTrue(TEXT("a world without ground holds nothing in place, and has no land, its warmth halfway"), BareLayer.Num() == GW * GH && Off == 0);
	// The layer's B and A are the ground's land share and warmth there (the clouds' organisation reads them; the warmth as
	// 0.2 + 0.8 of it, held from -0.25), as the ground grid has them, boxed: checked at the layer's texels' middles against
	// the grid, within what the boxing spreads.
	{
		int32 LandOff = 0, WarmOff = 0, Seen = 0;
		for (int32 Gy = 4; Gy < GH - 4; Gy += 3)
		{
			for (int32 Gx = 0; Gx < GW; Gx += 3)
			{
				const FVector Dir = WeatherTexelDir(Gx, Gy, GW, GH);
				const float L = Spec.Ground->At(Spec.Ground->Land, Dir), T = Spec.Ground->At(Spec.Ground->Warm, Dir);
				const FColor& Px = Layer[Gy * GW + Gx];
				LandOff += FMath::Abs(Px.B / 255.f - L) > 0.35f ? 1 : 0;
				WarmOff += FMath::Abs((Px.A / 255.f - 0.2f) / 0.8f - FMath::Clamp(T, -0.25f, 1.f)) > 0.15f ? 1 : 0;
				++Seen;
			}
		}
		AddInfo(FString::Printf(TEXT("the layer's land share off the ground's by over 0.35 at %d of %d texels, its warmth by over 0.15 at %d"), LandOff, Seen, WarmOff));
		TestTrue(TEXT("the layer holds the ground's land share and warmth"), Seen > 500 && LandOff < Seen / 20 && WarmOff < Seen / 20);
	}
	int32 Held = 0;
	for (const FColor& Px : Layer) { Held += FMath::Abs((int32)Px.R - 128) > 10 ? 1 : 0; }
	const double HeldShare = (double)Held / Layer.Num();
	Spec.Time = T1;
	SlonkWeather::Generate(Spec, W, H, Later);
	const float Adv = (float)(Spec.Circulation.WindRate * (T1 - T0));
	double ECarried = 0.0, ECorrected = 0.0; int32 Nn = 0;
	for (int32 Row = 8; Row < H - 8; Row += 2)
	{
		for (int32 Col = 0; Col < W; Col += 2)
		{
			const FVector Dir = WeatherTexelDir(Col, Row, W, H);
			float GHere = 0.5f, GWas = 0.5f, Unused = 0.f, MC = 0.f, CC = 0.f, MT = 0.f, CT = 0.f;
			// (Where the ground holds a share here, and where the map carried here brings one from its own ground: both
			// halves of the correction.)
			const FVector Was = SlonkWeather::Drifted(Spec, Dir, -Adv);
			SlonkWeather::SampleAt(Layer, GW, GH, Dir, GHere, Unused);
			SlonkWeather::SampleAt(Layer, GW, GH, Was, GWas, Unused);
			if (FMath::Abs(GHere - 0.5f) < 0.04f && FMath::Abs(GWas - 0.5f) < 0.04f) { continue; }
			SlonkWeather::SampleAt(Map, W, H, Was, MC, CC);
			SlonkWeather::SampleAt(Later, W, H, Dir, MT, CT);
			ECarried += FMath::Abs(MC - MT);
			ECorrected += FMath::Abs(FMath::Clamp(MC - GWas + GHere, 0.f, 1.f) - MT);
			++Nn;
		}
	}
	ECarried /= FMath::Max(Nn, 1); ECorrected /= FMath::Max(Nn, 1);
	AddInfo(FString::Printf(TEXT("the ground holds %.1f%% of the layer's texels by more than 10 of 255; there, two hours on: %.4f off the map made then carried alone, %.4f with the ground's share laid back (%d samples)"),
		100.0 * HeldShare, ECarried, ECorrected, Nn));
	TestTrue(TEXT("the ground holds a share of a world, not all of it"), HeldShare > 0.01 && HeldShare < 0.6);
	TestTrue(TEXT("what the ground holds stays over its ground as the map is carried on"), Nn > 200 && ECorrected < ECarried * 0.85);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkWeatherDeckLayersTest, "Slonk.Weather.DeckLayers", SLONK_TEST_FLAGS)
bool FSlonkWeatherDeckLayersTest::RunTest(const FString& Parameters)
{
	// A Venus's deck in layers as the clouds in depth draw it (SlonkWeather::DeckLayerShare, DeckLayerFrame: WorldClouds.ush
	// mirrors them), at a Venus's density (8 optical depths a km at full) through its 22 km from 48 km up: some 33 optical
	// depths through the column at low latitudes, the lower cloud 6 to 12 of them (Titov et al.), each layer thinner than
	// the one under it, under 1 in the haze; its top 8 km lower over the poles and its column twice as deep in the collar
	// about 75 degrees; and no step anywhere up the column.
	const float DepthKm = 22.f, Full = 8.f, Drop = 8.f / 22.f;
	const auto Column = [&](float LatDeg, double Parts[4])
	{
		float Top = 1.f, K = 1.f;
		SlonkWeather::DeckLayerFrame(FMath::Sin(FMath::DegreesToRadians(LatDeg)), Drop, 1.f, Top, K);
		const int32 N = 8800;
		const double Dz = 2.0 * DepthKm / N;
		double Tau = 0.0;
		for (int32 I = 0; I < 4; ++I) { Parts[I] = 0.0; }
		for (int32 I = 0; I < N; ++I)
		{
			const float V = (float)((I + 0.5) * Dz / (DepthKm * Top));
			const double D = Full * K * SlonkWeather::DeckLayerShare(V) * Dz;
			Tau += D;
			Parts[V < 0.14f ? 0 : V < 0.41f ? 1 : V < 1.f ? 2 : 3] += D;
		}
		return Tau;
	};
	double Eq[4], Collar[4], Pole[4];
	const double TEq = Column(10.f, Eq), TCollar = Column(75.f, Collar), TPole = Column(90.f, Pole);
	AddInfo(FString::Printf(TEXT("optical depth through the column: %.1f at low latitudes (lower cloud %.1f, middle %.1f, upper %.1f, haze %.2f), %.1f in the collar, %.1f over the pole"),
		TEq, Eq[0], Eq[1], Eq[2], Eq[3], TCollar, TPole));
	TestTrue(TEXT("some 33 optical depths through a Venus's deck"), TEq > 28.0 && TEq < 38.0);
	TestTrue(TEXT("its lower cloud 6 to 12 of them"), Eq[0] > 6.0 && Eq[0] < 12.0);
	TestTrue(TEXT("each layer thinner a km than the one under it"), SlonkWeather::DeckLayerShare(0.07f) > SlonkWeather::DeckLayerShare(0.27f)
		&& SlonkWeather::DeckLayerShare(0.27f) > SlonkWeather::DeckLayerShare(0.7f) && SlonkWeather::DeckLayerShare(0.7f) > SlonkWeather::DeckLayerShare(1.2f));
	TestTrue(TEXT("under 1 optical depth in the haze"), Eq[3] > 0.05 && Eq[3] < 1.0);
	TestTrue(TEXT("its column twice as deep in the polar collar"), TCollar > 1.85 * TEq && TCollar < 2.15 * TEq);
	float TopEq = 1.f, TopPole = 1.f, K = 1.f;
	SlonkWeather::DeckLayerFrame(0.f, Drop, 1.f, TopEq, K);
	SlonkWeather::DeckLayerFrame(1.f, Drop, 1.f, TopPole, K);
	TestTrue(TEXT("its top 8 km lower over the poles"), FMath::IsNearlyEqual((TopEq - TopPole) * DepthKm, 8.f, 0.05f));
	float Step = 0.f;
	for (int32 I = 1; I <= 2000; ++I) { Step = FMath::Max(Step, FMath::Abs(SlonkWeather::DeckLayerShare(I * 0.001f) - SlonkWeather::DeckLayerShare((I - 1) * 0.001f))); }
	TestTrue(TEXT("no step up the column"), Step < 0.02f);
	// The fall and the collar only on a Venus whose one cell reaches its poles (SlonkWeather::DeckPoles, as
	// APlanetBody::CloudDeckLayers takes them): one on a 48-hour day; not on a 12-hour day's cells, nor a hazy moon's one
	// cell, nor a locked Venus; and a deck without them level and even.
	{
		FCirculationInput LongIn; LongIn.RadiusKm = 6051.0; LongIn.ScaleHeightKm = 16.f; LongIn.SpinDegPerSec = 360.0 / (48.0 * 3600.0);
		FCirculationInput ShortIn = LongIn; ShortIn.SpinDegPerSec = 360.0 / (12.0 * 3600.0);
		FCirculationInput LockedIn = LongIn; LockedIn.bLocked = true; LockedIn.StarBearing = FVector(1.f, 0.f, 0.f);
		FPlanetWeatherSpec Long, Short, Locked;
		Long.Circulation = SlonkWeather::Circulate(LongIn);
		Short.Circulation = SlonkWeather::Circulate(ShortIn);
		Locked.Circulation = SlonkWeather::Circulate(LockedIn);
		float LDrop = 0.f, LCollar = 0.f, SDrop = 1.f, SCollar = 1.f, MDrop = 1.f, MCollar = 1.f, KDrop = 1.f, KCollar = 1.f;
		SlonkWeather::DeckPoles(true, Long, LDrop, LCollar);
		SlonkWeather::DeckPoles(true, Short, SDrop, SCollar);
		SlonkWeather::DeckPoles(false, Long, MDrop, MCollar);
		SlonkWeather::DeckPoles(true, Locked, KDrop, KCollar);
		AddInfo(FString::Printf(TEXT("a Venus on a 48-hour day (%d cell): fall %.3f, collar %.1f; on a 12-hour day (%d cells): %.3f, %.1f; a hazy moon's one cell: %.3f, %.1f; a locked Venus: %.3f, %.1f"),
			Long.Circulation.Cells, LDrop, LCollar, Short.Circulation.Cells, SDrop, SCollar, MDrop, MCollar, KDrop, KCollar));
		TestTrue(TEXT("the fall and the collar on a one-cell Venus alone"), Long.Circulation.Cells == 1 && FMath::IsNearlyEqual(LDrop, 8.f / 22.f) && LCollar == 1.f
			&& Short.Circulation.Cells >= 3 && SDrop == 0.f && SCollar == 0.f && MDrop == 0.f && MCollar == 0.f && KDrop == 0.f && KCollar == 0.f);
		float TopFlat = 0.f, KFlat = 0.f;
		SlonkWeather::DeckLayerFrame(0.97f, SDrop, SCollar, TopFlat, KFlat);
		TestTrue(TEXT("a deck without them level and even"), TopFlat == 1.f && KFlat == 1.f);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkWeatherShadeOnAirTest, "Slonk.Weather.ShadeOnAir", SLONK_TEST_FLAGS)
bool FSlonkWeatherShadeOnAirTest::RunTest(const FString& Parameters)
{
	// The clouds' shadow falls on the air for an eye under them, and on none of it for one over their tops, where the edge of
	// the renderer's map of it is in view (APlanetBody::CloudShadeOnAir).
	const APlanetBody* World = GetDefault<APlanetBody>();
	const double Base = World->Style.CloudBaseKm, Top = Base + World->Style.CloudThicknessKm;
	TestEqual(TEXT("whole at the ground"), World->CloudShadeOnAir(0.0), 1.f);
	TestEqual(TEXT("whole at the clouds' base"), World->CloudShadeOnAir(Base), 1.f);
	TestEqual(TEXT("none at their tops"), World->CloudShadeOnAir(Top), 0.f);
	TestEqual(TEXT("none over them"), World->CloudShadeOnAir(Top + 8.0), 0.f);
	bool bFalls = true;
	for (double H = 0.0; H < Top + 2.0; H += 0.1) { bFalls &= World->CloudShadeOnAir(H + 0.1) <= World->CloudShadeOnAir(H); }
	TestTrue(TEXT("less the higher she is"), bFalls);
	// (And a world without clouds has none to lose: its light is not set for it on the way up.)
	APlanetBody* Bare = NewObject<APlanetBody>(GetTransientPackage(), NAME_None, RF_Transient);
	Bare->Style.bClouds = false;
	TestEqual(TEXT("nothing to fade without clouds"), Bare->CloudShadeOnAir(Top + 8.0), 1.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkWeatherAmongTest, "Slonk.Weather.Among", SLONK_TEST_FLAGS)
bool FSlonkWeatherAmongTest::RunTest(const FString& Parameters)
{
	// In among a world's clouds the renderer's layer begins lower, at the sea under an Earth's, and no view ray is marched further than a share of the
	// way to its horizon, or those on either side of the one that touches the layer's bottom are drawn unlike, with a line
	// between (APlanetBody::WorldCloudTraceKm, WorldCloudsDropKm); under and over them as before, and eased between.
	APlanetBody* World = NewObject<APlanetBody>(GetTransientPackage(), NAME_None, RF_Transient);
	World->Style.CloudDeck = 0.f;
	const float StyleBase = World->Style.CloudBaseKm;
	for (const FVector2f& At : { FVector2f(6371.f, StyleBase), FVector2f(1500.f, StyleBase), FVector2f(3390.f, 10.f), FVector2f(3390.f, 16.f) })
	{
		const float Radius = At.X;
		World->RadiusKm = Radius;
		World->Style.CloudBaseKm = At.Y;
		float BaseF = 0.f, TopF = 0.f;
		World->WorldCloudSpanKm(BaseF, TopF);
		const double Base = BaseF, Top = TopF;
		const float Down = FMath::Min(BaseF, 5.f);
		const FString Of = FString::Printf(TEXT(" (%.0f km, from %.1f)"), Radius, At.Y);
		TestEqual(TEXT("300 km from the ground") + Of, World->WorldCloudTraceKm(0.0), 300.f);
		TestTrue(TEXT("and no less from over their tops") + Of, World->WorldCloudTraceKm(Top + 2.0) >= 300.f);
		TestEqual(TEXT("the layer as it is under them") + Of, World->WorldCloudsDropKm(Base - 0.01, true), 0.f);
		TestEqual(TEXT("and over them") + Of, World->WorldCloudsDropKm(Top + 2.1, true), 0.f);
		TestEqual(TEXT("let down from 30 m over their base") + Of, World->WorldCloudsDropKm(Base + 0.02, false), 0.f);
		TestEqual(TEXT("and no higher let go again") + Of, World->WorldCloudsDropKm(Base + 0.02, true), Down);
		TestEqual(TEXT("nor let down again just over their tops") + Of, World->WorldCloudsDropKm(Top + 2.01, false), 0.f);
		TestEqual(TEXT("where it is still down on the way up") + Of, World->WorldCloudsDropKm(Top + 2.01, true), Down);
		bool bShort = true, bDown = true, bEven = true;
		for (double H = Base + 0.03; H <= Top; H += 0.05)
		{
			// (The game mode gives the renderer a new length only when it is a twentieth off the last.)
			const double ToBottom = FMath::Sqrt(FMath::Square(Radius + H) - FMath::Square(Radius + Base - World->WorldCloudsDropKm(H, false)));
			bShort &= 1.05 * World->WorldCloudTraceKm(H) <= 0.55 * ToBottom;
			bDown &= FMath::IsNearlyEqual(World->WorldCloudsDropKm(H, false), Down);
		}
		for (double H = 0.0; H < Top + 3.0; H += 0.05) { bEven &= FMath::Abs(World->WorldCloudTraceKm(H + 0.05) - World->WorldCloudTraceKm(H)) < 25.f; }
		TestTrue(TEXT("no ray near as long as the one that touches the layer's bottom") + Of, bShort);
		TestTrue(TEXT("that bottom at the sea, or 5 km under their base where that is higher") + Of, bDown);
		TestTrue(TEXT("never by a jump") + Of, bEven);
	}
	// (Far enough to see the clouds a good way off, where 40 km cut the view short.)
	World->RadiusKm = 6371.f;
	World->Style.CloudBaseKm = StyleBase;
	TestTrue(TEXT("at an Earth's cloud base over 70 km of them are drawn"), World->WorldCloudTraceKm(World->Style.CloudBaseKm) > 70.f);
	// No deck has the one without the other.
	for (int32 Step = 0; Step <= 20; ++Step)
	{
		const float Deck = Step * 0.05f;
		World->Style.CloudDeck = Deck;
		const double In = World->Style.CloudBaseKm + 1.0, Trace = World->WorldCloudTraceKm(In);
		const bool bDown = World->WorldCloudsDropKm(In, false) > 0.f;
		const bool bShort = 1.05 * Trace <= 0.55 * FMath::Sqrt(In * (2.0 * World->RadiusKm + In));
		TestTrue(FString::Printf(TEXT("a deck of %.2f let down and its rays cut short, or neither (%.0f km)"), Deck, Trace), bDown ? bShort : Trace >= 300.0);
	}
	World->Style.CloudDeck = 1.f;
	World->bHazyMoon = true;
	World->Style.CloudBaseKm = 60.f;
	TestEqual(TEXT("a hazy moon's thin haze as the heaps, to the ground"), World->WorldCloudsDropKm(61.0, false), 60.f);
	World->bHazyMoon = false;
	World->Style.CloudBaseKm = StyleBase;
	TestEqual(TEXT("a deck world's deck as it was"), World->WorldCloudsDropKm(World->Style.CloudBaseKm + 1.0, false), 0.f);
	TestEqual(TEXT("and as far"), World->WorldCloudTraceKm(World->Style.CloudBaseKm + 1.0), 300.f);
#if WITH_EDITOR
	// The clouds' light by their own height, not by the renderer's layer's: let down, that lit their undersides by a third more.
	const UMaterial* Clouds = LoadObject<UMaterial>(nullptr, TEXT("/Game/Slonk/Materials/M_WorldClouds.M_WorldClouds"));
	TestTrue(TEXT("the clouds' material gives the sky's share of their light itself"), Clouds && Clouds->HasAmbientOcclusionConnected());
#endif
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkWeatherDeckSightTest, "Slonk.Weather.DeckSight", SLONK_TEST_FLAGS)
bool FSlonkWeatherDeckSightTest::RunTest(const FString& Parameters)
{
	// Inside a Venus's deck (48 km up, 22 km deep, 8 optical depths a km at full) the clouds need be traced only as far
	// as 8 optical depths of it (SlonkWeather::DeckSightKm): some 6 km from its lower cloud. Every view ray from there, at
	// any slant round the curve of a Venus, either falls out through the base within it or has gathered 8 by then.
	const float DepthKm = 22.f, Sigma = 8.f, BaseKm = 48.f, Rkm = 6052.f;
	const float Low = SlonkWeather::DeckSightKm(1.11f / DepthKm, DepthKm, Sigma, 8.f);
	const float Mid = SlonkWeather::DeckSightKm(0.3f, DepthKm, Sigma, 8.f);
	const float Up = SlonkWeather::DeckSightKm(0.5f, DepthKm, Sigma, 8.f);
	AddInfo(FString::Printf(TEXT("a Venus's deck's sight: %.2f km from 49.1 km up, %.2f from its middle cloud, %.2f from its upper"), Low, Mid, Up));
	TestTrue(TEXT("some 6.5 km from the lower cloud (its thinnest, at the base, 1.2 a km, sets it), 10 from the middle (the upper cloud's 0.8 a km, which a ray from it must cross), further from the upper (its column gathers 8 only where it thins into the haze)"),
		Low > 5.5f && Low < 7.5f && Mid > 9.f && Mid < 11.f && Up > Mid && Up < 25.f);
	const float Upper61 = SlonkWeather::DeckSightKm(13.f / DepthKm, DepthKm, Sigma, 8.f), Upper645 = SlonkWeather::DeckSightKm(16.5f / DepthKm, DepthKm, Sigma, 8.f);
	AddInfo(FString::Printf(TEXT("in its upper cloud, where the column over the camera is thinner than 8: %.1f km from 61 km up, %.1f from 64.5"), Upper61, Upper645));
	TestTrue(TEXT("under the base as at it (a ray from below comes into the deck there); in the upper cloud further, the further up, none from where it thins"),
		SlonkWeather::DeckSightKm(-0.5f, DepthKm, Sigma, 8.f) == SlonkWeather::DeckSightKm(0.f, DepthKm, Sigma, 8.f) && SlonkWeather::DeckSightKm(0.f, DepthKm, Sigma, 8.f) > 5.5f
		&& Upper61 > 15.f && Upper645 > Upper61 && SlonkWeather::DeckSightKm(0.92f, DepthKm, Sigma, 8.f) == 0.f && SlonkWeather::DeckSightKm(0.3f, DepthKm, 0.f, 8.f) == 0.f);
	// (And each ray from 61 km up, in the upper cloud, within that sight: 8 optical depths gathered, or out of the upper
	// cloud and through the haze's first scale depth over it.)
	{
		const double R61 = Rkm + BaseKm + 13.0;
		float WorstIn = 1.0e9f;
		int32 Through = 0;
		for (int32 Deg = -90; Deg <= 90; ++Deg)
		{
			const double E = FMath::DegreesToRadians((double)Deg), Cx = FMath::Cos(E), Sy = FMath::Sin(E);
			double Od = 0.0, Alt = 0.0;
			for (double T = 0.005; T < Upper61; T += 0.01)
			{
				Alt = FMath::Sqrt(FMath::Square(T * Cx) + FMath::Square(R61 + T * Sy)) - Rkm;
				Od += SlonkWeather::DeckLayerShare((float)((Alt - BaseKm) / DepthKm)) * Sigma * 0.01;
			}
			if (Alt >= BaseKm + 1.34 * DepthKm) { ++Through; } else { WorstIn = FMath::Min(WorstIn, (float)Od); }
		}
		AddInfo(FString::Printf(TEXT("from 61 km: %d rays through the haze within the sight; the least any other gathers, %.2f optical depths"), Through, WorstIn));
		TestTrue(TEXT("every ray from the upper cloud has gathered 8 optical depths within its sight, or climbed through the haze"), Through > 0 && WorstIn >= 7.95f);
	}
	// (Each ray marched 10 m at a time round the sphere from 49.1 km up, at every whole degree from straight down to up.)
	const double R0 = Rkm + BaseKm + 1.11;
	float Worst = 1.0e9f;
	int32 Out = 0;
	for (int32 Deg = -90; Deg <= 90; ++Deg)
	{
		const double E = FMath::DegreesToRadians((double)Deg), Cx = FMath::Cos(E), Sy = FMath::Sin(E);
		double Od = 0.0;
		bool bLeft = false;
		for (double T = 0.005; T < Low; T += 0.01)
		{
			const double Alt = FMath::Sqrt(FMath::Square(T * Cx) + FMath::Square(R0 + T * Sy)) - Rkm;
			if (Alt < BaseKm) { bLeft = true; break; }
			Od += SlonkWeather::DeckLayerShare((float)((Alt - BaseKm) / DepthKm)) * Sigma * 0.01;
		}
		if (bLeft) { ++Out; } else { Worst = FMath::Min(Worst, (float)Od); }
	}
	AddInfo(FString::Printf(TEXT("of the rays at each degree, %d fall out through the base within it; the least any other gathers, %.2f optical depths"), Out, Worst));
	TestTrue(TEXT("every ray that stays in the deck has gathered 8 optical depths within its sight"), Out > 0 && Worst >= 7.95f);
	// (And from the ground 2 km up under it, each ray from where it comes into the deck at its base: the grazing ones
	// thousands of km off.)
	const float Under = SlonkWeather::DeckSightKm(-46.f / DepthKm, DepthKm, Sigma, 8.f);
	float WorstUp = 1.0e9f;
	const double Rg = Rkm + 2.0, Rb = Rkm + BaseKm;
	for (int32 Deg = 0; Deg <= 90; ++Deg)
	{
		const double E = FMath::DegreesToRadians((double)Deg), Cx = FMath::Cos(E), Sy = FMath::Sin(E);
		// Where the ray from Rg meets the base's sphere going out.
		const double B = Rg * Sy, Tin = -B + FMath::Sqrt(B * B - (Rg * Rg - Rb * Rb));
		double Od = 0.0;
		for (double T = Tin + 0.005; T < Tin + Under; T += 0.01)
		{
			const double Alt = FMath::Sqrt(FMath::Square(T * Cx) + FMath::Square(Rg + T * Sy)) - Rkm;
			Od += SlonkWeather::DeckLayerShare((float)((Alt - BaseKm) / DepthKm)) * Sigma * 0.01;
		}
		WorstUp = FMath::Min(WorstUp, (float)Od);
	}
	AddInfo(FString::Printf(TEXT("from the ground under it: sight %.2f km from the base; the least any ray gathers within it, %.2f optical depths"), Under, WorstUp));
	TestTrue(TEXT("every ray from under the deck has gathered 8 optical depths within its sight of where it comes in"), WorstUp >= 7.95f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkWeatherDeckFaceTest, "Slonk.Weather.DeckFace", SLONK_TEST_FLAGS)
bool FSlonkWeatherDeckFaceTest::RunTest(const FString& Parameters)
{
	// A deck world's face from orbit (SlonkWeather::DeckFaceAt, DeckFace.ush's twin), its streaks at their mean: a one-cell
	// Venus's low latitudes darker than its mid-latitudes, the collar's ring about 75 degrees the brightest, the whole a
	// little darker than its colour; its Y riding the deck, the Kelvin wave lapping 1.15 times as fast; the hood's streaks
	// flattened. A Venus in cells banded, every cell's width. A hazy moon's summer hemisphere brighter than its winter's,
	// its winter pole the darkest. Nothing at strength 0.
	using namespace SlonkWeatherTestHelpers;
	const FVector Sun(1.f, 0.f, 0.f);
	const auto Lum = [](const FLinearColor& C) { return 0.2126f * C.R + 0.7152f * C.G + 0.0722f * C.B; };
	// The mean over a band of latitudes, every longitude, each weighed by its circle.
	const auto Band = [&](const FVector& Face, const FVector& Wave, const FVector& Mode, float From, float To, const FVector& SunAt = FVector(1.f, 0.f, 0.f))
	{
		double Sum = 0.0, W = 0.0;
		for (float Lat = From; Lat <= To; Lat += 1.f)
		{
			const float L = FMath::DegreesToRadians(Lat), Cw = FMath::Cos(L);
			for (int32 K = 0; K < 72; ++K)
			{
				const float Lon = K * UE_TWO_PI / 72.f;
				const FVector N(FMath::Cos(L) * FMath::Cos(Lon), FMath::Cos(L) * FMath::Sin(Lon), FMath::Sin(L));
				Sum += Cw * Lum(SlonkWeather::DeckFaceAt(N, 0.5f, 0.f, Face, Wave, Mode, SunAt)); W += Cw;
			}
		}
		return (float)(Sum / FMath::Max(W, 1.0e-9));
	};
	FCirculationInput OneIn = EarthAir(); OneIn.RadiusKm = 6051.0; OneIn.ScaleHeightKm = 16.f; OneIn.bWarmSeas = false; OneIn.SpinDegPerSec = 360.0 / (48.0 * 3600.0);
	FCirculationInput CellsIn = OneIn; CellsIn.SpinDegPerSec = 360.0 / (12.0 * 3600.0);
	FPlanetWeatherSpec One; One.Circulation = SlonkWeather::Circulate(OneIn); One.Superrotation = 1.f;
	FPlanetWeatherSpec Cells; Cells.Circulation = SlonkWeather::Circulate(CellsIn); Cells.Superrotation = 1.f;
	FVector Face, Wave, Mode;
	SlonkWeather::DeckFaceParams(true, One, 1.f, 1000.0, Sun, Face, Wave, Mode);
	const float Low = Band(Face, Wave, Mode, -25.f, 25.f), Mid = Band(Face, Wave, Mode, 50.f, 60.f), Ring = Band(Face, Wave, Mode, 70.f, 78.f), All = Band(Face, Wave, Mode, -89.f, 89.f);
	AddInfo(FString::Printf(TEXT("a one-cell Venus's face: %.3f within 25 degrees of its equator, %.3f at 50-60, %.3f at 70-78, %.3f over the sphere"), Low, Mid, Ring, All));
	TestTrue(TEXT("its low latitudes darker than its mid-latitudes, the collar's ring the brightest, the whole a little darker"), Low < 0.8f * Mid && Ring > Mid && All > 0.6f && All < 0.95f);
	// (Its waves' phases a minute apart against the deck's lap.)
	FVector Wave2, Face2, Mode2;
	SlonkWeather::DeckFaceParams(true, One, 1.f, 1060.0, Sun, Face2, Wave2, Mode2);
	const double Lap = (double)SlonkWeather::DriftAt(One, 0.f) * One.Circulation.WindRate;
	const double Kelvin = FMath::UnwindRadians(Wave2.X - Wave.X) / 60.0, Rossby = FMath::UnwindRadians(Wave2.Y - Wave.Y) / 60.0;
	AddInfo(FString::Printf(TEXT("the deck laps at %.3g rad/s, its Kelvin wave at %.3g, its Rossby wave at %.3g"), Lap, Kelvin, Rossby));
	TestTrue(TEXT("its Y rides the deck, the Kelvin wave 1.15 times as fast, the Rossby wave 0.88"), Lap != 0.0 && FMath::IsNearlyEqual(Kelvin / Lap, 1.15, 0.01) && FMath::IsNearlyEqual(Rossby / Lap, 0.88, 0.01));
	TestTrue(TEXT("the hood's streaks flattened"), SlonkWeather::DeckFaceAt(FVector(0.2f, 0.f, 0.98f), 0.5f, 0.f, Face, Wave, Mode, Sun).A < 0.5f
		&& SlonkWeather::DeckFaceAt(FVector(1.f, 0.f, 0.f), 0.5f, 0.f, Face, Wave, Mode, Sun).A == 1.f);
	FVector CFace, CWave, CMode;
	SlonkWeather::DeckFaceParams(true, Cells, 1.f, 1000.0, Sun, CFace, CWave, CMode);
	const float Step = 90.f / FMath::Max((float)CFace.Y, 1.f);
	const float Rising = Band(CFace, CWave, CMode, -3.f, 3.f), Sinking = Band(CFace, CWave, CMode, Step - 3.f, Step + 3.f);
	AddInfo(FString::Printf(TEXT("a Venus in %d cells: %.3f at its equator's rising air, %.3f at %.0f degrees"), (int32)CFace.Y, Rising, Sinking, Step));
	TestTrue(TEXT("a Venus in cells banded, its rising branches darker"), CFace.Y >= 3.0 && Rising < 0.95f * Sinking);
	FVector MFace, MWave, MMode;
	const FVector MSun(0.9f, 0.f, 0.4f);
	SlonkWeather::DeckFaceParams(false, One, 1.f, 1000.0, MSun, MFace, MWave, MMode);
	const float Summer = Band(MFace, MWave, MMode, 10.f, 40.f, MSun), Winter = Band(MFace, MWave, MMode, -40.f, -10.f, MSun), Hood = Band(MFace, MWave, MMode, -88.f, -70.f, MSun);
	AddInfo(FString::Printf(TEXT("a hazy moon: %.3f in its summer hemisphere, %.3f in its winter's, %.3f under its winter hood"), Summer, Winter, Hood));
	TestTrue(TEXT("a hazy moon's summer brighter, its winter hood the darkest"), MMode.X > 1.5 && Summer > Winter && Hood < Winter);
	// (At its equinox, the sun over its equator, its hemispheres alike: by the sun's side alone they had swapped in a frame.)
	FVector EFace, EWave, EMode;
	SlonkWeather::DeckFaceParams(false, One, 1.f, 1000.0, FVector(1.f, 0.f, 0.f), EFace, EWave, EMode);
	const float ENorth = Band(EFace, EWave, EMode, 10.f, 40.f, FVector(1.f, 0.f, 0.f)), ESouth = Band(EFace, EWave, EMode, -40.f, -10.f, FVector(1.f, 0.f, 0.f));
	// (And just off it, a sun a degree north, the seasons only begun: the hemispheres nearly alike still.)
	FVector NFace, NWave, NMode;
	const FVector NSun(1.f, 0.f, 0.0175f);
	SlonkWeather::DeckFaceParams(false, One, 1.f, 1000.0, NSun, NFace, NWave, NMode);
	const float NNorth = Band(NFace, NWave, NMode, 10.f, 40.f, NSun), NSouth = Band(NFace, NWave, NMode, -40.f, -10.f, NSun);
	AddInfo(FString::Printf(TEXT("a hazy moon a degree past its equinox: %.3f north, %.3f south"), NNorth, NSouth));
	TestTrue(TEXT("a hazy moon's seasons begun gently"), NNorth >= NSouth && NNorth - NSouth < 0.25f * (Summer - Winter));
	AddInfo(FString::Printf(TEXT("a hazy moon at its equinox: %.3f north, %.3f south"), ENorth, ESouth));
	TestTrue(TEXT("a hazy moon's hemispheres alike at its equinox"), FMath::IsNearlyEqual(ENorth, ESouth, 0.01f));
	SlonkWeather::DeckFaceParams(true, One, 0.f, 1000.0, Sun, Face, Wave, Mode);
	TestTrue(TEXT("nothing at strength 0"), SlonkWeather::DeckFaceAt(FVector(0.6f, 0.3f, 0.2f), 0.9f, 0.1f, Face, Wave, Mode, Sun).Equals(FLinearColor(1.f, 1.f, 1.f, 1.f)));
	return true;
}

#endif
