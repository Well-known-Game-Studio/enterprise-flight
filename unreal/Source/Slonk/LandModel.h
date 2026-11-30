// Slonk - each world's rock, and a stored model of its land.
//
// The land is one function of direction (PlanetTerrain.h), worked out wherever it is needed and storing nothing; but
// nothing in it has run downhill. A stored model lets what water, ice and time have done to it (erosion, phase 8 of
// the Alien Worlds Framework) be worked out once for the whole world and read back wherever the land is: a grid over
// the sphere's cube faces holding how much each place stands higher or lower than the field alone makes it (its
// change), read with a smooth cubic and added to the field's coarse stage (its structure). The field's own detail, its
// ranges, canyons and hills, stays as it is; the model brings what only a whole world's water can make. A model with
// no change leaves the land exactly as it was.
//
// The rock: what each world's crust is made of, from its kind (ECrust), and where each rock lies, from the land's own
// structure: a range's core is granite, a plateau sandstone over shale, a warm shallow coast limestone, the ocean floor
// basalt, a dry basin salt. Each rock has a hardness, an angle it rests at, how readily it dissolves and a colour: what
// erosion and the material will read.

#pragma once

#include "CoreMinimal.h"
#include "PlanetTerrain.h"

/** What a world's crust is made of in the main. */
enum class ECrust : uint8
{
	/** An Earth's: granite shields and ranges, sedimentary basins and plateaus, basalt ocean floors. */
	Continental,
	/** A Mars's or a Venus's: basalt plains and volcanoes, sedimentary basins and layered plateaus. */
	Basaltic,
	/** A lava world's: fresh basalt, sulphur crusts round its molten seas. */
	Volcanic,
	/** An ice world's or an icy moon's: water ice as bedrock, rock showing through in its ranges. */
	Icy,
	/** A rocky moon's: pale anorthosite highlands, dark basalt maria. */
	Lunar,
	Count
};

/** A rock. */
enum class ERock : uint8
{
	Granite,
	Basalt,
	Sandstone,
	Shale,
	Limestone,
	Salt,
	Ice,
	Sulphur,
	Anorthosite,
	Count
};

/** What a rock is like, for erosion and the material. */
struct FRockTraits
{
	/** How hard it wears, 0..1: granite 0.9, shale 0.25, salt 0.15. Erosion's rate goes as one less this. */
	float Hardness = 0.5f;
	/** The steepest its broken pieces rest at, degrees (talus, scree, slumps). */
	float ReposeDeg = 34.f;
	/** How readily a world's rain dissolves it, 0..1 (limestone 0.8, salt 1): caves, sinkholes, karst towers. */
	float Solubility = 0.f;
	/** Its colour, linear. */
	FLinearColor Colour = FLinearColor(0.5f, 0.5f, 0.5f);
	const TCHAR* Name = TEXT("rock");
};

/**
 * A world's stored land model: a grid of N by N cells on each of the six faces of the terrain's cube-sphere
 * (SlonkTerrain::CubeDir), each cell its middle's direction. What it holds, per cell:
 *  - Delta: how much higher (positive) or lower than the field's structure the land stands there, cm, after what has
 *    worn it and laid it down; read with a cubic over the cells (DeltaAt), across the faces' edges;
 *  - Rock: the rock there (ERock).
 * Shared, read-only, by every chunk built after it is made.
 */
struct SLONK_API FLandModel
{
	int32 N = 0;
	TArray<float> Delta;
	TArray<uint8> Rock;
	/** The structure's height at each cell as it was baked, cm (what erosion starts from). */
	TArray<float> Ground0;
	/** After erosion (SlonkLand::Erode): the water gathered at each cell, in cells' worth of the world's mean rain (a
	 *  river's flow), and how deep standing water lies there, cm (a lake's: the level its hollow fills to, less the
	 *  ground). Empty before. */
	TArray<float> Flow;
	TArray<float> Lake;
	/** Whether any cell's Delta is not 0: a model without leaves the field as it was, and is not read. */
	bool bAnyDelta = false;

	bool IsValid() const { return N > 0 && Delta.Num() == 6 * N * N && Rock.Num() == 6 * N * N; }
	/** A cell's index, and its middle's direction (unit, planet-local). */
	int32 Index(int32 Face, int32 I, int32 J) const { return (Face * N + J) * N + I; }
	FVector CellDir(int32 Face, int32 I, int32 J) const;
	/** The cell a direction falls in. */
	int32 CellAt(const FVector& Dir) const;
	/** The cell at (I, J) of a face, where I or J may run a few cells off its edge onto the next face: the cell there. */
	int32 CellOff(int32 Face, int32 I, int32 J) const;
	/** The land's change at a direction, cm: a cubic (Catmull-Rom) over the cells about it, across faces' edges. */
	double DeltaAt(const FVector& Dir) const;
	/** The change at a direction between the four cells about it on the face it falls on (clamped at that face's edge):
	 *  what DeltaAt's taps off a face's edge read. */
	double BilinearAt(const FVector& Dir) const;
	/** The rock at a direction (the nearest cell's). */
	ERock RockAt(const FVector& Dir) const;
	/** The water gathered there (Flow) and the standing water's depth, cm (Lake), at the nearest cell; 0 before erosion. */
	float FlowAt(const FVector& Dir) const { return IsValid() && Flow.Num() == Delta.Num() ? Flow[CellAt(Dir)] : 0.f; }
	float LakeAt(const FVector& Dir) const { return IsValid() && Lake.Num() == Delta.Num() ? Lake[CellAt(Dir)] : 0.f; }
	/** Delta laid out from a function of the cell's direction (tests, and the erosion to come). */
	void SetDelta(TFunctionRef<float(const FVector&)> F);
};

/** How a world's land is worn (SlonkLand::Erode). */
struct FErosionSettings
{
	/** Passes of the wear, and how much each cuts: a channel's fall toward the cell it drains to, per pass, as a share
	 *  of the drop, is Rate x its rock's softness x its solvent's strength x sqrt(its flow in cells). */
	int32 Passes = 40;
	float Rate = 0.012f;
	/** How fast its slopes creep (a share of the difference from its neighbours' mean, per pass), on top of slumping
	 *  wherever they stand steeper than their rock rests. */
	float Creep = 0.004f;
	/** How much water gathers before a channel starts, in cells' worth of the world's rain: above it rivers cut, below it
	 *  only the slopes creep (a ridge keeps its height). */
	float ChannelStart = 3.f;
	/** The most the wear may lower a place below where the field put it, as a share of the world's relief. */
	float MaxCut = 0.35f;
};

namespace SlonkLand
{
	SLONK_API const FRockTraits& Traits(ERock R);
	SLONK_API const TCHAR* CrustName(ECrust C);
	/** The rock at a direction from the land's structure there (S, SlonkTerrain::SampleStructure) and the world's crust
	 *  (P.Crust): where its ranges, plateaus, coasts, basins and sea floors are, broken into provinces by noise of its own. */
	SLONK_API ERock RockAt(const FPlanetTerrainParams& P, const FVector& Dir, const FPlanetTerrainSample& S);
	/** A world's land model, N cells on a face's edge: its rock read from the structure at each cell (at the cell's own
	 *  scale), its change 0 everywhere. Off the game thread, in parallel. */
	SLONK_API TSharedRef<FLandModel, ESPMode::ThreadSafe> Build(const FPlanetTerrainParams& P, int32 N);
	/** The share of a world's land of each rock (sampled on a Fibonacci sphere of Samples points; the sea floor left
	 *  out), for the scanner. */
	SLONK_API void RockShares(const FPlanetTerrainParams& P, int32 Samples, float OutShares[(int32)ERock::Count]);
	/** How hard a world's solvent wears its land, 0..1.5: water 1; ammonia and methane less (but methane cuts ice, a
	 *  Titan's bedrock, as water cuts rock); sulphuric acid more, dissolving what will; molten rock and none, 0 (a lava
	 *  world's channels are lava's, not rain's, and a dry world has only wind). Airless worlds, 0. */
	SLONK_API float SolventStrength(const FPlanetTerrainParams& P, ERock Rock);
	/** Wears a world's land model as its water would over a long time: each pass the rain gathers down the land (each
	 *  cell draining to its steepest neighbour over the land with its hollows filled, so all of it reaches the sea or a
	 *  lake), channels cut down toward where they drain as fast as their flow, rock and solvent allow (an implicit stream
	 *  power law, so a big river grades its whole valley), glaciers above the snowline cut and widen, and slopes creep and
	 *  slump to their rock's angle. The sea floor stays as it was: the rivers' base. Leaves the change in Delta and the
	 *  rivers' flow and the lakes in Flow and Lake. Off the game thread; deterministic. */
	SLONK_API void Erode(FLandModel& M, const FPlanetTerrainParams& P, const FErosionSettings& S = FErosionSettings());
}
