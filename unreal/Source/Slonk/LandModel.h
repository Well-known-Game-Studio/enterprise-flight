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

enum class EPlanetArchetype : uint8;
enum class EMoonKind : uint8;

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
 *    worn it and laid it down; read with a cubic over the cells (DeltaAt), blended across the faces' edges;
 *  - Rock: the rock there (ERock).
 * Shared, read-only, by every chunk built after it is made.
 */
struct SLONK_API FLandModel
{
	int32 N = 0;
	TArray<float> Delta;
	TArray<uint8> Rock;
	/** Delta averaged over 2 x 2 cells, then 4 x 4, and so on while a face's edge halves evenly down to 4 cells: what a
	 *  far, coarse chunk reads, so a change finer than its vertices never aliases into it (UpdateMips makes them). */
	TArray<TArray<float>> Mips;
	/** The world's radius, cm: a cell's size, against the shortest wavelength a sample wants (0: always the full detail). */
	double RadiusCm = 0.0;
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
	/**
	 * The land's change at a direction, cm, as a sample whose shortest wavelength is MinWavelengthCm reads it (0: the
	 * full detail): a cubic (Catmull-Rom) over the cells about it, or, where the cells are finer than half that
	 * wavelength, over their averages (Mips), eased from one level to the next. Within a few cells of a face's edge the
	 * cubic of each face that meets there is read, and they are blended by how far inside its own face the direction
	 * lies, so the faces meet without a step (one face's cubic alone would stop at its edge, where the next face's cells
	 * lie between its own).
	 */
	double DeltaAt(const FVector& Dir, double MinWavelengthCm = 0.0) const;
	/** The rock at a direction (the nearest cell's). */
	ERock RockAt(const FVector& Dir) const;
	/** Delta laid out from a function of the cell's direction (tests, and the erosion to come); remakes the Mips. */
	void SetDelta(TFunctionRef<float(const FVector&)> F);
	/** Remakes Mips and bAnyDelta from Delta, after it is changed. */
	void UpdateMips();
};

namespace SlonkLand
{
	SLONK_API const FRockTraits& Traits(ERock R);
	SLONK_API const TCHAR* CrustName(ECrust C);
	/** A world's crust by its kind (and a moon's by its moon's kind), as APlanetBody::MakeTerrainParams gives it. */
	SLONK_API ECrust CrustFor(EPlanetArchetype Archetype, EMoonKind MoonKind);
	/** The rock at a direction from the land's structure there (S, SlonkTerrain::SampleStructure) and the world's crust
	 *  (P.Crust): where its ranges, plateaus, coasts, basins and sea floors are, broken into provinces by noise of its own. */
	SLONK_API ERock RockAt(const FPlanetTerrainParams& P, const FVector& Dir, const FPlanetTerrainSample& S);
	/** A world's land model, N cells on a face's edge: its rock read from the structure at each cell (at the cell's own
	 *  scale), its change 0 everywhere. Off the game thread, in parallel. */
	SLONK_API TSharedRef<FLandModel, ESPMode::ThreadSafe> Build(const FPlanetTerrainParams& P, int32 N);
	/** The share of a world's land of each rock (sampled on a Fibonacci sphere of Samples points; the sea floor left
	 *  out), for the scanner. */
	SLONK_API void RockShares(const FPlanetTerrainParams& P, int32 Samples, float OutShares[(int32)ERock::Count]);
}
