// Slonk - procedural settlements. The terrain shader lights the night side where three nested Worley fields
// (25.6 km regions, 6.4 km clusters, 1.6 km towns) overlap on low, wet, level land. This is the same field in
// point form: the towns near a place, and the buildings that stand in each, so what glows from orbit is what you
// fly over by day. Who lives there (Civilization.h) decides which points they settle, how their towns are laid out
// and what they build: hamlets of huts, villages round a keep, grid towns, spires and domes, grown rings of pods, or
// towns built into the cliffs on the ledges of a scarp or a canyon's wall.
#pragma once

#include "CoreMinimal.h"
#include "PlanetTerrain.h"
#include "BuildingMeshes.h"
#include "Civilization.h"

struct FTownSite
{
	/** Unit direction from the planet's centre, planet-local. */
	FVector Dir = FVector::ZAxisVector;
	/** The town's point on the sea-level sphere, planet-local cm. */
	FVector LocalCm = FVector::ZeroVector;
	/** Region x cluster weight at the point, 0..1: how big the town is. */
	float Strength = 0.f;
	/** Stable id (the cell hash). */
	uint32 Seed = 0;
	/** Radius of the built-up area, cm. */
	double RadiusCm = 0.0;
	/** A city at a cluster point (towers, a pad) rather than a town at a town point. */
	bool bCity = false;
	/** Built into a cliff: Dir is on the wall, RadiusCm how far it runs along it either way, Face the way the wall
	 *  faces (level, out from the rock). */
	bool bCliff = false;
	FVector Face = FVector::ZeroVector;
};

namespace SlonkCities
{
	/** The settlements' weight at a planet-local point, 0..1, of the regions (Level 0) or of the clusters in them (1), as the
	 *  terrain material weighs them (its SlonkWeightNear): a city stands at a cluster point by the regions' there, a town at
	 *  a town point by both, and the lights and the roads between go by both. For the tests. */
	SLONK_API float SettleWeightAt(const FVector& LocalCm, int32 Level);
	double CityRadiusCm(float Region);
	double TownRadiusCm(float Strength);
	/** Cities at the cluster points and towns at the town points outside them, within ReachCm of a planet-local point,
	 *  for a people: the share of points they settle (their density), and at each either a town built into a cliff
	 *  near it (as often as they like cliffs, where there is one) or one on land the shader would light: level, low,
	 *  dry-shod and wet enough for them. On the land as drawn: it waits for its fine tiles, but under a FNoDetailTiles (a wide
	 *  search's, whose finds are to be asked for again without). */
	SLONK_API void EnumerateTowns(const FPlanetTerrainParams& P, const FCivilization& Civ, const FVector& CentreLocalCm, double ReachCm, TArray<FTownSite>& Out, int32 MaxTowns = 300);
	/** A town's buildings by kind (OutByKind has EBuildingKind::Count arrays), laid out as its people build. Safe off the
	 *  game thread. MaxTrees over 0: and a grid town's trees, down the middle of its avenues and in its gardens, no more than
	 *  that (beside MaxBuildings; the buildings are the same with them or without). */
	SLONK_API void BuildTown(const FPlanetTerrainParams& P, const FCivilization& Civ, const FTownSite& Town, TArray<FTownBuilding>* OutByKind, int32 MaxBuildings = 2500, int32 MaxTrees = 0);
	/** The most buildings the game lays out in one town, what they stand on not counted: more than the largest city has lots for,
	 *  as its streets are paved and lit to its edge whether there are houses along them or not. */
	constexpr int32 MostInTown = 20000;
	/** The towns that are built, by their numbers with how strong each is, as the terrain material looks them up
	 *  (Shaders/Streets.ush's SlonkTownBuilt): TownMapSide squared texels, a town at the one its number's low half gives or, where
	 *  that is taken, one of the next three. */
	constexpr int32 TownMapSide = 256;
	SLONK_API void PackTowns(TConstArrayView<TPair<uint32, float>> Towns, TArray<FColor>& OutTexels);
	/** What the material finds in such a map for a town's number: whether it is built, and how strong it is. */
	SLONK_API bool FindTown(TConstArrayView<FColor> Texels, uint32 Seed, float& OutStrength);
	/** How far a point (a unit direction, planet-local) is from the edge of the nearest way the terrain material paints
	 *  there for a people, cm, below 0 on one: the ways of the settlement whose ground it paints the point as (a grown
	 *  town's ring ways and spiral spokes round its plaza, a village's lanes or a hamlet's paths out from its heart; a
	 *  grid town's streets are its lots' gaps) and the road between its two nearest settlement points, out of the
	 *  towns at its ends and off a city's ground. The builders keep every building off them, and the scatter its rocks
	 *  and plants; for the tests too. */
	SLONK_API double PaintedWayCm(const FPlanetTerrainParams& P, const FCivilization& Civ, const FVector& Dir);
	/** PaintedWayCm's road alone: how far a point is from the edge of the road the material paints between its two
	 *  nearest town points, cm, below 0 on it; 1e9 where it paints none. Roads run on between settlements far from any
	 *  town that is built, where a settlement's own ways are not painted. */
	SLONK_API double PaintedRoadCm(const FPlanetTerrainParams& P, const FCivilization& Civ, const FVector& Dir);
	/** Whether PaintedRoadCm is under Cm at a point: the same answer, most places ruled out at a seventh of the cost
	 *  (by the road between its two nearest town points alone, as if it ran right up to its towns). */
	SLONK_API bool PaintedRoadWithin(const FPlanetTerrainParams& P, const FCivilization& Civ, const FVector& Dir, double Cm);
	/** Whether a road the material paints may come within a reach of a planet-local point: a quick bound, true wherever
	 *  a place within ReachCm of it lies on a road (PaintedRoadCm under 0), and at some where none does. */
	SLONK_API bool RoadMayComeWithin(const FPlanetTerrainParams& P, const FCivilization& Civ, const FVector& CentreLocalCm, double ReachCm);
	/** How far the material draws a road on the ground there, 0..1, as its road fades (terrain_material.py): out on a
	 *  steep slope (the drawn ground's 1 - N.up), on ground drier than its people settle, on the world's geology, and down in
	 *  a canyon (the sample's Canyon). */
	SLONK_API double RoadShows(const FPlanetTerrainParams& P, const FCivilization& Civ, double DrawnSlope, double Wet, double Geo, double Canyon);
	/** How cleared of forest a point (a unit direction, planet-local) is round the settlements, 0..1, as the terrain
	 *  material clears its canopy colour (terrain_material.py's clearings, mirrored number for number): 1 on a
	 *  settlement's own ground, then a soft edge that wanders in and out round it by its seed. The scatter thins its
	 *  trees by it, so the trees and the ground's colour part at the same edge from any height. */
	SLONK_API float ClearingAt(const FPlanetTerrainParams& P, const FCivilization& Civ, const FVector& Dir);
	/** How much a point (a unit direction, planet-local) is a town's park or unbuilt ground, 0..1 (the material's
	 *  SlonkParkOf): patches of forest left standing in a city or a larger town, more of them toward its edge; none in a
	 *  village or a cliff town. Its builders keep every building out of a park, the scatter grows trees well inside one. */
	SLONK_API float ParkAt(const FPlanetTerrainParams& P, const FTownSite& Town, const FVector& Dir);
	/** How far a point (a unit direction, planet-local) is off a grid town's streets and avenues, their pavements with them, cm:
	 *  under 0 on one, as the terrain material paves them (Shaders/Streets.ush) and its buildings stand along them. */
	SLONK_API double OffStreetCm(const FPlanetTerrainParams& P, const FTownSite& Town, const FVector& Dir, double Scale = 1.0);
	/** A grid town's lots, cm from one to the next, by its number. */
	SLONK_API double LotPitchCm(uint32 Seed);
	/** The same whatever the figure of a people's towns (FCivilization::Figure), and as great as they are: under 0 in a street, and
	 *  in a park of a honeycomb's or of a town's in rings under -10 m, times how great they are (PlanScale). */
	SLONK_API double OffStreetCm(const FPlanetTerrainParams& P, const FCivilization& Civ, const FTownSite& Town, const FVector& Dir);
	/** How much greater than ours a people's cities are laid out, streets, lots and all: as they themselves are, where they are
	 *  greater than us (OffStreetsCm's Scale, and the ground's TownScale). A smaller people keep to blocks of our size, with more
	 *  and lower storeys in each: blocks of theirs would be four times as many as a city can have. */
	SLONK_API double PlanScale(const FCivilization& Civ);
	/** The same of the streets and avenues that run each way: X off those across the town's x, Y off those across its y. */
	SLONK_API FVector2D OffStreetsCm(const FPlanetTerrainParams& P, const FTownSite& Town, const FVector& Dir, double Scale = 1.0);
	/** Where the fire fell on a gone people's town (FCivilization::bGlassed), as the ground is melted and scorched about it
	 *  (Shaders/Streets.ush's SlonkBlast): how far a point is from the heart of it, in radii of the glass; 1e9 in a town none fell on,
	 *  which only burned (every city was hit, and one town in two). */
	SLONK_API double GlassAt(const FPlanetTerrainParams& P, const FTownSite& Town, const FVector& Dir);
	/** Whether wild plants stand at a point of a town's own ground: well inside one of its parks, which its builder keeps every
	 *  building out of (ParkAt), and not where a fire left it glass. */
	SLONK_API bool WildGrowsIn(const FPlanetTerrainParams& P, const FCivilization& Civ, const FTownSite& Town, const FVector& Dir);
	/** What the material paints a point as, in words (whose ground, lived at or not, which road), for logs and tests. */
	SLONK_API FString DescribePaint(const FPlanetTerrainParams& P, const FCivilization& Civ, const FVector& Dir);
}
