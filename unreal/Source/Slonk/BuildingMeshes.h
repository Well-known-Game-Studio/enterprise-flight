// Slonk - the building shapes: unit meshes (a 1 m box about the origin, the base at -0.5) that the town builder scales
// to each lot. Which a town uses comes from its people (Civilization.h): huts and adobe for the early ages, brick works
// for the industrial, blocks and towers for the modern, spires and domes for the starfaring, pods and bulb towers for
// a people who grow their buildings.
#pragma once

#include "CoreMinimal.h"

class UStaticMesh;

enum class EBuildingKind : uint8
{
	Block = 0,		// a flat-roofed box (and, under a metre tall, a city's landing pad)
	Tower,			// three tiers with setbacks
	House,			// a box with a pitched roof
	Hut,			// a round wall under a cone of thatch
	Pueblo,			// flat-roofed adobe, a second storey stepped back: the cliff dwellers' house
	RoundTower,		// a round tower with a wider crown: a keep, a kiva tower on a ledge
	Works,			// a low hall with a tall chimney
	Spire,			// a six-sided taper to a needle
	Dome,			// a half ellipsoid on the ground
	Pod,			// an egg, its foot flattened: grown, not built
	BulbTower,		// three bulbs on a stem, shrinking upward
	Fire,			// a hearth or campfire: a cone of flame the building material lights and flickers
	Footing,		// plain masonry under a building, down to the ground at its low side: a cliff house's, a plinth on a slope
	Pad,			// a landing pad: a bare slab, marked and lit
	Slab,			// a long thin block on a low one that fills its lot
	Podium,			// a tower standing on the corner of a broad low block
	Stepped,		// five tiers drawing in to a mast with a lamp on it
	Court,			// four wings round a courtyard
	LBlock,			// two wings and the yard between them
	Terrace,		// four houses in a row under one roof, a bay window and a chimney to each
	Gable,			// a house of two wings, each under its own ridge
	Hip,			// a house under a roof that slopes four ways, a dormer in it
	Round,			// a round tower with its machinery on the roof
	Twist,			// a square tower that turns as it climbs
	Garden,			// storeys stepped back one over the other, each roof the garden of the next
	Needle,			// a stem with a disc of rooms near its top
	Tree,			// no building: a tree of a town's avenues and gardens, tinted as its world's woods are
	// What stranger peoples build (Civilization.h's EMassing and ETownFigure).
	Stack,			// five blocks set askew one on the other
	Discs,			// broad discs of rooms on a stem, each wider than the one under it, gardens on them
	Flare,			// a six-sided tower that widens as it climbs
	Perch,			// a house: a long room across the top of a small one
	Gantry,			// a frame on four legs, three towers hung from it clear of the ground
	Stalk,			// three round cabins hung about a mast
	Mound,			// a house under a mound of turf: its front, a light on either side and a pane at the top
	Well,			// a round court of terraces behind a bank of turf
	Lantern,		// a great mound with a blade of glass standing out of it, the light of all that is under it
	HexBlock,		// a six-sided block, its front a flat side; as wide from corner to corner as it is deep times 1.155
	HexTower,		// three six-sided tiers with setbacks
	// What a fire leaves (PlanetCities' FBlast), of whatever stood there.
	Stump,			// four walls broken off low, all round
	Husk,			// a building with a corner gone, its floors open to the air
	Frame,			// a tower's columns and floors, its walls gone and its top fallen in
	Rubble,			// a heap of it
	Count
};

/** A building of a town: its transform, planet-local, for a unit mesh (its scale the building's size in metres), and what its
 *  material is told of it beside that. */
struct FTownBuilding : FTransform
{
	/** How far its foot is under the ground at its middle, metres: its ground floor begins there. */
	float SinkM = 0.f;
	/** A number of its own, 0..1, by where it stands: the same however often its town is built again. */
	float Seed = 0.f;
	FTownBuilding() = default;
	FTownBuilding(const FQuat& Rot, const FVector& Loc, const FVector& Size, float InSinkM, float InSeed) : FTransform(Rot, Loc, Size), SinkM(InSinkM), Seed(InSeed) {}
};

namespace SlonkBuildings
{
	/** The transient static mesh for a kind, built once; unit size, in three levels of detail: whole, without what stands on
	 *  its roofs, and its bare bulk. Each corner says what its surface is of and where on its wall it lies, which the
	 *  building material cuts its storeys and its windows by (Shaders/Building.ush: UV0 along the wall from its middle and
	 *  UV1 half the wall's length, each a share of the width in U and of the depth in V; UV2 the heights the wall runs
	 *  between, shares of the building's; UV3 the surface). A building's front, where its door is, is its -Y side. Its simple collision is a convex hull per part of
	 *  the shape (a box, a roof, a band of a lathe), so the crew stand on a dome's curve and walk round a spire's foot,
	 *  not on an invisible box; a fire has none. (M_Building reads the kind's index from custom data 3: the order of
	 *  EBuildingKind is the material's too.) */
	SLONK_API UStaticMesh* GetMesh(EBuildingKind Kind);
	/** How many sides the ground plan of what stranger peoples build has: 6, or 0 where it is round, 4 of anything else. */
	SLONK_API int32 Sides(EBuildingKind Kind);
	/** The kind's name, for logs and tests. */
	SLONK_API const TCHAR* KindName(EBuildingKind Kind);
	/** The kind's shape as built, for the tests: its enclosed volume (m^3 of the 1 m unit box; positive when its faces
	 *  are wound outward), the worst agreement of a face's winding with the normals at its corners (-1..1; above 0
	 *  when every face shows its outside and shades as it faces) and how many convex parts its collision has. */
	SLONK_API void ShapeStats(EBuildingKind Kind, double& OutVolume, double& OutWorstFacing, int32& OutCollisionParts);
	/** How far any corner of the kind's walls lies outside the heights its wall says it runs between, in shares of its height, for the
	 *  tests: what lies outside them has no windows. */
	SLONK_API double WorstWallSpan(EBuildingKind Kind);
	/** How much of the kind's walls, by area, has no box of its collision at it, for the tests: what the crew could walk through. */
	SLONK_API double OpenWall(EBuildingKind Kind);
}
