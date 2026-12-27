// Slonk - where the ground is hot from below, and what comes out of it: hot springs, geysers, steam vents and mud pots. They
// lie in basins, a few hundred metres to a kilometre or so across, in the fields of hot ground the lakes already take their
// sulphur from (FLandLiquids::HeatAt): on level ground low down, where there is water to boil, clear pools and geysers on
// aprons of white sinter; higher and drier, where only the steam gets up, vents and mud in ground its acid has bleached and
// yellowed. All of it follows from the world and the place, the same on every visit, and so does when each geyser plays.
#pragma once

#include "CoreMinimal.h"

struct FCivilization;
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
	/** A basin fewer of whose springs than this found level ground, by the land as it is drawn, is none: SitesAround leaves it out where it
	 *  is asked for the springs (it cannot tell where it is not). */
	constexpr int32 LeastVents = 4;
	/** Whether a world has any: it rains water, over rock, under air. */
	SLONK_API bool HasSprings(const FPlanetTerrainParams& P);
	/** The basins whose middles lie within a reach of a place (a unit direction), cm, nearest first. Reads the ground's
	 *  structure some ten times for each: off the game thread. */
	SLONK_API void BasinsAround(const FPlanetTerrainParams& P, const FVector& Dir, double ReachCm, TArray<FHotBasin>& Out);
	/** A basin's springs, the greatest first, none in another, in water or on ground too steep to hold one. */
	SLONK_API void VentsOf(const FPlanetTerrainParams& P, const FHotBasin& Basin, TArray<FHotVent>& Out);
	/** The basins about a place and their springs, kept once worked out (for the land they were worked out for): what the springs
	 *  are drawn from, and what the trees and the rocks keep off. */
	struct FHotSites
	{
		TArray<FHotBasin> Basins;
		/** Each basin's (none where they were not asked for). */
		TArray<TSharedPtr<const TArray<FHotVent>, ESPMode::ThreadSafe>> Vents;
		/** Whether nothing stands at a place on the sphere (a unit direction): no plant (bPlant) on a basin's hot ground, out to an edge
		 *  that wanders, nor anything on a spring or its apron. */
		SLONK_API bool Bare(const FVector& Up, double RadiusCm, bool bPlant) const;
	};
	/** (People: whoever lives on the world, who have built over any that lay under a town of theirs: those are left out. Null, or nobody:
	 *  none are.) */
	SLONK_API void SitesAround(const FPlanetTerrainParams& P, const FCivilization* People, const FVector& Dir, double ReachCm, bool bVents, FHotSites& Out);
	/** The basin nearest a place (a unit direction) with a vent of a kind, within 2,500 km (half the radius of a small world), and its
	 *  greatest of that kind (a geyser: its highest). False where none of the nearest sixty has one. For the debug commands: where the
	 *  kind is rare it may take some seconds, as the land about each is made to be looked at. */
	SLONK_API bool Nearest(const FPlanetTerrainParams& P, const FCivilization* People, const FVector& From, EVent Kind, FHotBasin& OutBasin, FHotVent& OutVent);
	/** Lets go of all that is kept, for the tests: it is worked out again as it is asked for. */
	SLONK_API void Forget();
	/** How hard a geyser plays at a time (the world's clock, s), 0 not at all to 1: up in a few seconds, then failing. */
	SLONK_API double PlaysAt(const FHotVent& Vent, double TimeS);
	SLONK_API const TCHAR* KindName(EVent Kind);
}
