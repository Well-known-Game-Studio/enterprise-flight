// Slonk - space weather: the flares of each star, the clouds of its own stuff it throws off with the strongest, and the storms
// they are on the worlds they reach.
//
// A star flares by its kind (FStarActivity::FlaresPerDay): the Sun a few times a week, a red dwarf several times a day, an
// A star never. Most are small. The strong ones throw off an ejection, a cloud of the star's plasma out along a cone from
// one of its belts of spots, which lie either side of its equator, so it is mostly the worlds near that plane that are hit:
// about one ejection in four for a world in it. It crosses at 700 to 2900 km/s, the strongest fastest: a day or so to a world
// where the Earth is, a few hours to a red dwarf's, close in. There it crushes the world's magnetic field and peels its outer
// lines away: the auroral ovals (Aurora.h) go toward the equator, brighten, and stay so till the cloud has gone by, which
// takes the longer the further out it has had to spread.
//
// Everything here is a pure function of a star's rolls and the ship's calendar, in seconds (the crew's hours, which are
// saved: a storm forecast before the game was put down still comes when it is taken up again).

#pragma once

#include "CoreMinimal.h"

struct FStarActivity;

/** A star's flare, and the ejection it throws off, if it does. */
struct FStarFlare
{
	/** When, by the ship's calendar, seconds. */
	double TimeS = 0.0;
	/** 0 (hardly one) .. 1 (once in many years for a Sun). */
	float Strength = 0.f;
	/** Strong enough to throw off a cloud: which way its middle goes from the star (world axes, unit; the star's spin axis up),
	 *  half the cone it fills, radians, and how fast it goes. */
	bool bEjection = false;
	FVector Dir = FVector::ForwardVector;
	float HalfWidth = 0.f;
	float SpeedKmS = 0.f;
};

/** An ejection as it is for one world: when it left the star and gets there, how hard it hits, and how long it takes to go by. */
struct FWorldStorm
{
	double LeftS = 0.0;
	double ArrivesS = 0.0;
	/** 0 .. 1: the ejection's own strength, less toward the edge of its cone. */
	float Strength = 0.f;
	/** From its front till it has faded, seconds. */
	double LastsS = 0.0;
	float SpeedKmS = 0.f;

	/** How hard it blows on the world at a time, 0 .. Strength: up in its first half hour, then slowly down. */
	float At(double TimeS) const;
};

namespace SlonkSpaceWeather
{
	/** The weakest flare that throws off an ejection. */
	constexpr float EjectionFrom = 0.25f;
	/** A storm to speak of: one that takes the ovals of an Earth well down from where they lie. */
	constexpr float StormFrom = 0.35f;

	/** A star's flares between two times (the first in, the last not), in order. */
	SLONK_API void FlaresBetween(const FStarActivity& Star, double FromS, double ToS, TArray<FStarFlare>& Out);
	/** What an ejection is for a world that way from the star (unit) and that far; false when it goes by it. */
	SLONK_API bool Reaches(const FStarFlare& Flare, const FVector& FromStar, double Au, FWorldStorm& Out);
	/** The storms on a world at a time or on their way to it: every ejection that has left the star and will reach it, till it
	 *  has gone by, in the order they get there. */
	SLONK_API void StormsFor(const FStarActivity& Star, const FVector& FromStar, double Au, double TimeS, TArray<FWorldStorm>& Out);
	/** How hard those of them that are there now blow, 0 for none .. 1: the hardest of them. */
	SLONK_API float StrengthNow(const TArray<FWorldStorm>& Storms, double TimeS);
	/** The first to come of those still on their way that is at least so strong; null for none. */
	SLONK_API const FWorldStorm* NextOf(const TArray<FWorldStorm>& Storms, double TimeS, float AtLeast = StormFrom);
	/** The ship's calendar now, seconds, as the crew's hours count it; the world's own clock where there is no crew. */
	SLONK_API double Now(const UObject* WorldContext);
	/** "40 minutes", "nine hours", "three days": a time to come as somebody on the bridge would say it. */
	SLONK_API FString Say(double Seconds);
}
