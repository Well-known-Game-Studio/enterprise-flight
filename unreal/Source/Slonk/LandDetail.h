// Slonk - the land eroded finer than the land model's cells, a tile at a time (LandDetail.cpp).
//
// A square tile of the land cut by the water that falls on it, every stream finding its way down to the model's
// rivers, the sea or the tile's edge, so the small valleys branch as real ones do. A tile is worked out from the land as
// drawn without its small valleys (the base) and a roughness the water starts on; what the water made of it, less the
// base, is the tile's detail.
//
// FLandDetailTiles holds a world's: tiles 24 km square on each face of the terrain's cube-sphere, each eroded over 36 km
// on the first sample that needs it and kept while it is used, the neighbours blended where they meet. The terrain reads
// it for its small valleys (SlonkTerrain::SampleStructure).

#pragma once

#include "CoreMinimal.h"
#include "HAL/Event.h"
#include "Misc/ScopeRWLock.h"
#include "PlanetTerrain.h"
#include <atomic>

class FLandGrounds;
class FLandValleys;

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
	/** Where the tile's first cell lies on the grid its nodes are jittered on, and that grid's own salt, so tiles that
	 *  overlap share their nodes. */
	int32 X0 = 0, Y0 = 0;
	uint32 Salt = 0;
	/** A cell's side on its face, of the face's -1..1, for how far its nodes are from one another across the ground: each by where it
	 *  lies itself (SlonkTerrain::FFaceStep), so tiles that overlap have it alike. 0: a square grid, as at a face's middle. */
	double NodeU = 0.0;
	/** The area (cells) past which a stream keeps to the base rather than rising with the land about it, as the land's own
	 *  streams (0: none, the tile's edge and its held land the only base it has). */
	double HoldArea = 0.0;
	/** With uplift: 0 to work the land pass by pass; else how many times the land the water would leave at last is worked
	 *  out at once (each cell over the one it drains to by uplift over cut, as far as it is, over its area to the power;
	 *  the ways down found afresh each time), and how many creep passes follow each. */
	int32 Steady = 0;
	int32 SteadyCreep = 0;
	/** With Steady: the land kept no lower than the base, so where the base falls more steeply than the water's own slope
	 *  it stays as it is rather than being cut into. */
	bool bOverBase = false;
	/** With Steady: the steepest the land may stand over the cell it drains to (rise over run; 0: no limit), as a
	 *  mountain's hillsides stand no steeper than the rock and scree hold, however fast the land rises. */
	double SlopeMax = 0.0;
};

namespace SlonkLand
{
	/** Erodes a tile: OutHeight (S*S, cm) the land the water left. Deterministic. */
	SLONK_API void ErodeDetail(const FLandDetailIn& In, TArray<float>& OutHeight);
	/** Where the node of cell (I, J) lies, in cells (its middle at (I, J)), on a graph so jittered (FLandDetailIn::Graph)
	 *  under that salt. */
	SLONK_API FVector2D DetailNode(int32 I, int32 J, double Graph, uint32 Salt = 0);
	/** Whether the square whose lowest corner is cell (I, J) is split from (I, J) to (I + 1, J + 1), rather than across. */
	SLONK_API bool DetailDiagonalUp(int32 I, int32 J, double Graph, uint32 Salt = 0);
}

/**
 * A world's land eroded finer than its model's cells, in tiles on each face of the cube-sphere (SlonkTerrain::CubeDir):
 * each 24 km square (Core cells of 100 m), eroded over a square 6 km wider each way (Margin) so the water coming in
 * from outside it is had, on a jittered graph (each node moved about its cell's middle at random, the same for every
 * tile it falls in), to the land the water would leave at last (uplift against cut, the streams draining more than a
 * square kilometre kept to the base). Its detail runs from 0 in the valleys of those streams, by the model's rivers and
 * the sea, to about 1 on the ridges between them; the terrain scales it by its small valleys' depth there.
 *
 * Made on the first sample that needs it, on that thread (never the game thread, which takes the tiles already made and
 * asks for the rest), and kept while it is used (the least lately used let go past MaxTiles). Two tiles blend where they
 * meet, over 2 km, and the faces over 2 km about their edges; each tile also keeps its detail averaged over 200, 400,
 * 800 and 1600 m, for the coarser samples. Shared, by every chunk built while the world's land is the one it was made
 * for.
 */
class SLONK_API FLandDetailTiles : public TSharedFromThis<FLandDetailTiles, ESPMode::ThreadSafe>
{
public:
	/** Cells' side, cm, and how many a tile's core, its margin and the band two tiles blend over. */
	static constexpr double CellCm = 1.0e4;
	static constexpr int32 Core = 240;
	static constexpr int32 Margin = 60;
	static constexpr int32 Band = 20;
	static constexpr int32 Levels = 5;
	/** Past its bounds the samples are coarse enough to leave it out: in full under the first, none past the second. Set
	 *  between two of the terrain's levels (slonk.Land.TileLevels 1). A chunk's samples ask for twice its level's widest cells
	 *  (along a cube face's middle lines, R pi/2 over the level's vertices across), and the next finer level's for 1 of them;
	 *  each chunk asked by its own cells once, for 1.41 to 2 of the widest: the bounds lie in the gap that left, at FullUnderGap and NoneOverGap of the widest cells of the level
	 *  whose gap is nearest an Earth's (GapNearCm). On an Earth (64 steps a chunk) every sample of the 20 km chunks (depth 9)
	 *  asks for 611 m or less and reads them in full (under 620 m), and every one of the 39 km chunks' (depth 8) for 864 m or
	 *  more and reads none (past 849 m); on a world of another size, its own levels' gap about there. Before (OldFullUnderCm
	 *  to OldNoneOverCm, slonk.Land.TileLevels 0), the 39 km chunks by a face's edges read some 40%: shown out to about 150 km
	 *  from the view, they wanted about 280 tiles on arriving there, three times the area the 20 km chunks do, for a part of
	 *  valleys finer than their cells. */
	static constexpr double FullUnderGap = 1.015;
	static constexpr double NoneOverGap = 1.39;
	static constexpr double GapNearCm = 7.26e4;
	static constexpr double OldFullUnderCm = 6.0e4;
	static constexpr double OldNoneOverCm = 1.2e5;
	/** This world's bounds, cm (above), for its terrain's chunks of ChunkSteps cells across. */
	double FullUnderCm() const { return FullUnder; }
	double NoneOverCm() const { return NoneOver; }
	/** How many are kept (slonk.Land.MaxDetailTiles): the chunks that read them reach some 60 to 75 km from the view, twice
	 *  as many tiles about it by a face's edge, where both faces' are read (with 64, a wide view let go of tiles its chunks
	 *  still needed and made them again, its chunks waiting on them; with 160, a view by a face's edge, under the old
	 *  bounds, made 313 for the 279 it wanted). Some 215 KB each. */
	static constexpr int32 MaxTiles = 320;
	/** Its mean, about, over the land it moves: what the field's own small valleys (whose mean is none) are raised by
	 *  where they stand in for it, so the land does not step where one gives way to the other. */
	static constexpr double MeanDetail = 0.45;

	/** What its tiles hold: the small valleys' detail over the land as it is, or the land itself, shaped by its water between
	 *  the world's main valleys (LandShape.h), which takes the place of the ranges' ridges and gullies and the small valleys. */
	enum class EKind : uint8 { Detail, Shaped };

	/** For a world as these params draw it (its Detail and small valleys aside), whose terrain's chunks are ChunkSteps cells
	 *  across (UPlanetTerrainComponent::GridSteps): where its levels fall, for which read the tiles. */
	explicit FLandDetailTiles(const FPlanetTerrainParams& InWorld, int32 ChunkSteps = 64, EKind InKind = EKind::Detail) : FLandDetailTiles(InWorld, ChunkSteps, InKind, 0, nullptr) {}
	bool IsShaped() const { return Kind == EKind::Shaped; }
	/** Whether a world's land can be shaped: it has a land model that holds its water, of cells fine enough (32 km at the most)
	 *  that a valley to each is a landscape, and wide enough (1.8 km at the least) that they are not all valley floor and its
	 *  grounds can be had in the room there is. Where not, tiles asked to be
	 *  shaped are the small valleys'. */
	static bool CanShape(const FPlanetTerrainParams& World);
	/** Shaped, the land is had on Grids grids, each of cells four times as wide as the one before (100 m, 400 m, 1.6 km), the
	 *  first for the terrain's 20 km chunks and finer, the next for the 39 and 78 km ones, the last for the 156 km ones: as far
	 *  off as its valleys show (the 312 km chunks' points lie 5 km apart, and are drawn from 500 km off), so a range keeps its
	 *  shape as it is come down to. All from the one set of main valleys. */
	static constexpr int32 Grids = 3;
	/** The next coarser grid's tiles (none: this is the last, or these are the small valleys'). */
	const FLandDetailTiles* GetCoarser() const { return Coarser.Get(); }
	/** Asks for the tiles about the view (at a unit direction, AltitudeCm over the sea's level), nearest first, with a bias
	 *  toward the visible side of the planet. */
	void PrefetchAbout(const FVector& Dir, double AltitudeCm, int32 MaxInFlight, const FVector& ViewForward) const;
	~FLandDetailTiles();

	/** Whether it was made for the world these params draw. */
	bool IsFor(const FPlanetTerrainParams& World) const;

	/** The detail at a unit direction (planet-local), as fine as MinWavelengthCm asks, already weighted by how much of it
	 *  is had there; OutCover that weight, 0..1: the share of the detail the tiles made give (the rest the caller's to
	 *  fill: none where the sample is too coarse for it, under a FNoDetailTiles, or where its tiles are not yet made on the
	 *  game thread, which does not wait for them). */
	double At(const FVector& Dir, double MinWavelengthCm, double& OutCover) const { double Ground = 0.0; return At(Dir, MinWavelengthCm, OutCover, Ground); }
	/** Shaped: the land's height at a unit direction, cm, as fine as MinWavelengthCm asks, from the finest grid that is read
	 *  at that and is made (the next coarser's standing in for one that is not); OutCover how much of it is had there, 0..1 (as At's; 0: none, and the height is nothing), and OutGround how much of that is ground, 0..1 (0 in
	 *  the land model's water, whose bed stays as the model has it; easing between over a cell). With
	 *  AboutCm, the mean over squares so wide of the same grid's land. OutSupply is the
	 *  finest grid's downhill snow delivery, 0..1, faded with its coverage. */
	double HeightAt(const FVector& Dir, double MinWavelengthCm, double& OutCover, double& OutGround, double AboutCm = 0.0, double* OutSupply = nullptr) const;

	/** Shaped: whether the tiles of the grid that gives the land at a unit direction, as fine as MinWavelengthCm asks, are made
	 *  there, 0..1 (1 where no grid is read at that, and for the other kind): under 1, HeightAt on the game thread stands in
	 *  with a coarser grid's land, or none. Makes none and asks for none. */
	double MadeShare(const FVector& Dir, double MinWavelengthCm) const;

	/** Asks for the tiles within RadiusCm of a unit direction (planet-local) to be made, the nearest first, on pool threads,
	 *  no more than MaxInFlight at once (it returns at once): the ground about the view, ahead of the chunks that need it. */
	void Prefetch(const FVector& Dir, double RadiusCm, int32 MaxInFlight, const FVector& ViewForward) const;

	/** How many tiles it holds now, and how many it has made, and in how long (s), all told. */
	int32 NumTiles() const;
	int32 NumMade() const;
	double MadeSeconds() const;

	/** One tile as made (for the checks and the lab): its detail (or, shaped, its height, cm) at each of its cells, S x S
	 *  from (X0, Y0) on the face's grid, Lo and Hi its least and most. */
	struct FTileView { int32 S = 0, X0 = 0, Y0 = 0; float Lo = 0.f, Hi = 0.f; double Seconds = 0.0; TArray<float> Detail; };
	FTileView MakeTileForCheck(int32 Face, int32 TX, int32 TY) const;

	/** The tile and its place on its face's grid a direction falls in. */
	void TileOf(const FVector& Dir, int32& OutFace, int32& OutTX, int32& OutTY) const;

	struct FTile;
	struct FSlot;
private:
	TSharedPtr<FTile, ESPMode::ThreadSafe> Find(int32 Face, int32 TX, int32 TY, bool bMay) const;
	TSharedPtr<FTile, ESPMode::ThreadSafe> Make(int32 Face, int32 TX, int32 TY) const;
	TSharedPtr<FTile, ESPMode::ThreadSafe> MakeShaped(int32 Face, int32 TX, int32 TY) const;
	/** Makes a slot's tile and puts it out for the samples waiting on it, letting the least lately used go past MaxTiles. */
	void Fill(const TSharedPtr<FSlot, ESPMode::ThreadSafe>& Slot, int32 Face, int32 TX, int32 TY) const;
	double At(const FVector& Dir, double MinWavelengthCm, double& OutCover, double& OutGround, double AboutCm = 0.0, double* OutSupply = nullptr) const;
	double FaceAt(int32 Face, double U, double V, double Level, bool bMay, double& OutCover, double& OutGround, double* OutSupply) const;

	FLandDetailTiles(const FPlanetTerrainParams& World, int32 ChunkSteps, EKind Kind, int32 Grid, const TSharedPtr<const FLandValleys, ESPMode::ThreadSafe>& Shared);
	FPlanetTerrainParams World;
	EKind Kind = EKind::Detail;
	/** Which grid it is (0: the finest) and its cells' side, cm. */
	int32 Grid = 0;
	/** How many times wider the widest chunks that read it are than the finest grid's. */
	double Out() const { return Grid == 0 ? 1.0 : Grid == 1 ? 4.0 : 8.0; }
	double Cell = CellCm;
	/** What the widest chunk there is asks for: two of its cells, cm. */
	double WidestAskCm = 1.0;
	TSharedPtr<FLandDetailTiles, ESPMode::ThreadSafe> Coarser;
	/** Shaped: the world's valleys' grounds, which its tiles are set together from. */
	TUniquePtr<FLandGrounds> Grounds;
	/** One cell's side in a face's U (and V). */
	double NodeU = 0.0;
	/** The bounds by the terrain's levels (FullUnderCm()), cm. */
	double FullUnder = 0.0, NoneOver = 0.0;
	/** Each face's middle and its U and V ways (CubeDir(F, U, V) is the middle plus tan(U pi/4) and tan(V pi/4) of them). */
	FVector FaceC[6], FaceU[6], FaceV[6];
	uint64 Serial = 0;
	mutable FRWLock Lock;
	mutable TMap<uint64, TSharedPtr<FSlot, ESPMode::ThreadSafe>> Slots;
	mutable std::atomic<int32> Made{ 0 };
	mutable std::atomic<int64> MadeMicros{ 0 };
	mutable std::atomic<int64> ShapeMicros{ 0 }, SnowMicros{ 0 }, QueueMicros{ 0 }, WaitMicros{ 0 };
	mutable std::atomic<int32> Speculative{ 0 };
	mutable std::atomic<int32> Prefetching{ 0 };
};

namespace SlonkLand
{
	/** How many threads stand waiting just now for a tile that another is making (or, where a worker had not begun it, make it
	 *  themselves): chunk builds that hold a slot and are not at their own work. */
	SLONK_API int32 NumWaitingForDetailTiles();
	/** While one of these stands on a thread, the samples it takes read no tiles, made or not, all the detail left to the
	 *  caller's (a search over a wide country, which would make hundreds; and which, reading those made, would find one
	 *  thing or another as they happened to be made). */
	struct SLONK_API FNoDetailTiles
	{
		FNoDetailTiles();
		~FNoDetailTiles();
	};
	/** While one of these stands on the game thread, its samples wait for the tiles they need as a pool thread's do,
	 *  rather than asking for them and going without (the lab's and the checks'). */
	struct SLONK_API FWaitForDetailTiles
	{
		FWaitForDetailTiles();
		~FWaitForDetailTiles();
	};
	/** While one of these stands on a thread, its samples read the land as it is drawn, its tiles made or waited for, whatever
	 *  FNoDetailTiles stands about it: what a wide search has found, looked at again before it is given. */
	struct SLONK_API FDrawnDetailTiles
	{
		FDrawnDetailTiles();
		~FDrawnDetailTiles();
	private:
		int32 Held = 0;
	};
	/** While one of these stands on a thread, its samples read the tiles already made and neither make nor wait for any:
	 *  where one is not made, the mean lift stands in (a glide's plan, which the game thread waits for). */
	struct SLONK_API FReadyDetailTiles
	{
		FReadyDetailTiles();
		~FReadyDetailTiles();
	};
}
