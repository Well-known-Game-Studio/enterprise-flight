// Slonk - where the ground is hot from below, and what comes out of it: hot springs, geysers, steam vents and mud pots. They
// lie in basins, a few hundred metres to a kilometre or so across, in the fields of hot ground the lakes already take their
// sulphur from (FLandLiquids::HeatAt): on level ground low down, where there is water to boil, clear pools and geysers on
// aprons of white sinter; higher and drier, where only the steam gets up, vents and mud in ground its acid has bleached and
// yellowed. All of it follows from the world and the place, the same on every visit, and so does when each geyser plays.
#pragma once

#include "CoreMinimal.h"

struct FPlanetTerrainParams;

/** What a vent is. */
enum class EVent : uint8
{
	/** A pool of hot water, clear and still. */
	Pool,
	/** One that boils over into the air, now and then. */
	Geyser,
	/** A hole the steam blows from. */
	Steam,
	/** A pot of boiling mud. */
	Mud,
	Count
};

/** A basin of hot springs. */
struct FHotBasin
{
	/** Its middle (a unit direction, planet-local), how far out its springs lie, cm, and its ground's height, cm. */
	FVector Dir = FVector::ZAxisVector;
	double RadiusCm = 0.0;
	double GroundCm = 0.0;
	/** 0..1: how hot the ground is there; and how much of what comes up is steam and acid rather than water. */
	float Heat = 0.f;
	float Acid = 0.f;
	uint32 Seed = 0;
};

/** One spring, geyser, vent or pot. */
struct FHotVent
{
	EVent Kind = EVent::Pool;
	FVector Dir = FVector::ZAxisVector;
	/** The ground's height there, cm, and how far across its water or its mouth is from the middle, cm. */
	double GroundCm = 0.0;
	double RadiusCm = 0.0;
	/** 0..1: how hot: the hottest are clear and blue in the middle, the coolest coloured all over by what lives in them. */
	float Heat = 0.f;
	float Acid = 0.f;
	uint32 Seed = 0;
	/** A geyser's: how long from one eruption to the next and how long one lasts, s, and how high it throws its water, cm. */
	double PeriodS = 0.0;
	double EruptS = 0.0;
	double HeightCm = 0.0;
};

namespace SlonkHot
{
	/** Whether a world has any: it rains water, over rock, under air. */
	SLONK_API bool HasSprings(const FPlanetTerrainParams& P);
	/** The basins whose middles lie within a reach of a place (a unit direction), cm, nearest first. Reads the ground's
	 *  structure some ten times for each: off the game thread. */
	SLONK_API void BasinsAround(const FPlanetTerrainParams& P, const FVector& Dir, double ReachCm, TArray<FHotBasin>& Out);
	/** A basin's springs, the greatest first, none in another, in water or on ground too steep to hold one. */
	SLONK_API void VentsOf(const FPlanetTerrainParams& P, const FHotBasin& Basin, TArray<FHotVent>& Out);
	/** How hard a geyser plays at a time (the world's clock, s), 0 not at all to 1: up in a few seconds, then failing. */
	SLONK_API double PlaysAt(const FHotVent& Vent, double TimeS);
	SLONK_API const TCHAR* KindName(EVent Kind);
}
