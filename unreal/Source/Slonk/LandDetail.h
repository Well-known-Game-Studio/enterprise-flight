// Slonk - the land eroded finer than the land model's cells, a tile at a time (LandDetail.cpp).
//
// A square tile of the land cut by the water that falls on it, every stream finding its way down to the model's
// rivers, the sea or the tile's edge, so the small valleys branch as real ones do. A tile is worked out from the land as drawn without its small valleys (the base) and a roughness the water
// starts on; what the water made of it, less the base, is the tile's detail.

#pragma once

#include "CoreMinimal.h"

/** What a tile is eroded from. */
struct FLandDetailIn
{
	/** Cells a side, and each one's side, cm. */
	int32 S = 0;
	double CellCm = 1.0e4;
	/** S*S, row by row, cm: the land as drawn there without its small valleys. */
	TArray<float> Base;
	/** S*S, cm: the roughness the water starts on, added to the base (0 where the land is held). */
	TArray<float> Rough;
	/** S*S, cm: the least the water may cut each cell to (empty: no floor), so it carves valleys into the land without
	 *  planing the whole tile down to its outlets. */
	TArray<float> Floor;
	/** S*S: 1 where the land is held as it is (a model river's floodplain, a lake, the sea): water runs out there, and
	 *  nothing is cut. The tile's edge is open too. */
	TArray<uint8> Held;
	/** How long the water works (passes), how fast it cuts (per pass, over the root of the area a cell drains in cells),
	 *  and how fast the hillsides creep (per pass, over a cell's side squared). */
	int32 Passes = 60;
	double Cut = 0.01;
	double Creep = 0.05;
	/** The area a cell must drain (cells) before its water cuts a channel; under it, only the creep. And the power of the
	 *  area the cut goes as. */
	double ChannelArea = 1.0;
	double AreaPower = 0.5;
	/** S*S, cm a pass: how fast the land rises against the water where it is not held (empty: none). Raised so, from a
	 *  roughness of a few metres, the water cuts it toward a steady state whose valleys branch as real ones do. */
	TArray<float> Uplift;
	/** 0..1: how much each pass's way down is chosen at random among the lower neighbours (each one's fall weighted by up
	 *  to 1 + this), so the channels do not keep to the grid's eight ways. 0: the flood's ways alone. */
	double Jitter = 0.0;
	/** 0..1: how far each node is moved about its cell's middle at random, in cells, the squares then split by their
	 *  shorter diagonals so the ways down run every way (DetailNode). 0: the plain grid, each cell joined to its eight. */
	double Graph = 0.0;
	/** The area (cells) past which a stream keeps to the base rather than rising with the land about it, as the land's own
	 *  streams (0: none, the tile's edge and its held land the only base it has). */
	double HoldArea = 0.0;
	/** With uplift: 0 to work the land pass by pass; else how many times the land the water would leave at last is worked
	 *  out at once (each cell over the one it drains to by uplift over cut, as far as it is, over its area to the power;
	 *  the ways down found afresh each time), and how many creep passes follow each. */
	int32 Steady = 0;
	int32 SteadyCreep = 0;
};

namespace SlonkLand
{
	/** Erodes a tile: OutHeight (S*S, cm) the land the water left. Deterministic. */
	SLONK_API void ErodeDetail(const FLandDetailIn& In, TArray<float>& OutHeight);
	/** Where the node of cell (I, J) lies, in cells (its middle at (I, J)), on a graph so jittered (FLandDetailIn::Graph). */
	SLONK_API FVector2D DetailNode(int32 I, int32 J, double Graph);
	/** Whether the square whose lowest corner is cell (I, J) is split from (I, J) to (I + 1, J + 1), rather than across. */
	SLONK_API bool DetailDiagonalUp(int32 I, int32 J, double Graph);
}
