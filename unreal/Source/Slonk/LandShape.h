// Slonk - the land shaped by its water between the main valleys (LandShape.cpp).
//
// Each main valley (LandValleys.h) has its ground: the land that climbs from its floor to the divides about it. It is
// worked out alone, from its floor up, to the land its water would leave at last: every place falling to the one it
// drains to as steeply as its uplift asks and the water it carries allows (the stream power law's steady state), no
// steeper than hillsides stand, its uplift such that the land comes to the height the world has there on the whole. It
// is worked out some way past its divides too, into its neighbours' ground; and the land is the lowest of the surfaces
// that reach a place, so two valleys' sides meet in a ridge where they cross.
//
// A ground reads nothing of its neighbours', and what it reads of the world comes to the same from any square about it, so
// it comes out the same to the bit whichever tile asks for it: the tiles meet without a seam. (Worked out a tile at a time instead, what differed at a
// tile's edge spread through it and grew with every pass, however wide its margin.) The bench it was found on:
// tools/land_bench.

#pragma once

#include "CoreMinimal.h"
#include "HAL/Event.h"
#include "LandValleys.h"
#include "Misc/ScopeRWLock.h"
#include "PlanetTerrain.h"
#include <atomic>

/** How the land is shaped (LandShape.cpp; the bench tries others). Lengths in cm. */
struct FLandShapeTune
{
	/** How many passes a ground takes, the ways down found afresh each time. */
	int32 Passes = 16;
	/** The steepest a hillside stands (rise over run: 40 degrees), and the power of the area drained its fall goes as. */
	double SlopeMax = 0.84;
	double AreaPower = 0.45;
	/** The area (km2) added to what each place drains: hillsides begin to gather into channels at about this. */
	double HeadKm2 = 0.04;
	/** The hillsides' creep a pass, over a cell's side squared, and how many times a pass. */
	double Creep = 0.12;
	int32 CreepTimes = 2;
	/** The land's height as it is, smoothed so far, is what a ground comes to on the mean over so much of it; by the water
	 *  it climbs no faster than this toward it, unless the land there does of itself. */
	double WantedSigma = 4.0e5;
	double MatchSigma = 2.5e5;
	double Climb = 0.15;
	/** The least the land stands over its valleys' floors, on the mean. */
	double Least = 1500.0;
	/** And in a mountain range, over the world's relief, by how much of the land is a range's there (0 to about 0.7): on an
	 *  Earth some 700 m in a range's heart. */
	double RangeRelief = 0.12;
	/** By how much more than it is to stand a ground is raised over its floor: on the coarsest grid, where the lowest of two
	 *  neighbours over the cell or two they share takes the more off the ridge between them (measured against the next grid's
	 *  land, Slonk.Land.Shape: some 70 m in a range, by its relief). */
	double Over = 1.0;
	/** Every point of the land about read, as finely as any is, none laid between (the checks', against which the quicker way is held). */
	bool bReadAll = false;
	/** How far in from its shore a lake's bed is shaped as the land about it is, its valleys' lower ends drowned and its ribs
	 *  running out into the water as headlands (0: not at all, the lake ending at the land model's smooth outline); no further
	 *  than this share of the way to the lake's middle; and by how much that wanders along a shore, in doublings, over what way,
	 *  cm: the same all round, every lake had headlands of one length, like a comb's teeth. */
	double LakeBand = 2.4e5;
	double LakeShare = 0.45;
	double LakeWander = 3.5;
	double LakeWanderCm = 4.0e5;
	/** How deep the bed lies where that ends, over the land's relief about; and how high the ribs stand over it, over how high
	 *  the land comes to over the lake there: well under how far the bed falls, or the whole of it stands out of the water as a
	 *  shelf, and a small lake is lost to it. */
	double LakeDeep = 2.6;
	double LakeRibs = 0.9;
	/** What drains so much of the land (km2) and more is a valley there, whose floor lies on the bed: a lake's long arms; less
	 *  climbs out of the water as it does on land, and leaves a cove. */
	double LakeStreamKm2 = 3.0;
	/** How far past its divides a ground is worked out, and how much higher it counts there, a cm for each cm past. */
	double Past = 1.4e5;
	double PastRise = 0.25;
};

/** A world's grounds, each made on the first tile that needs it and kept while it is used. Any thread may ask. */
class SLONK_API FLandGrounds
{
public:
	/** World: its land model had. CellCm: the grid's cells' side: 100 m by the view, coarser for land seen from far off. Shared:
	 *  the world's main valleys, where another grid's grounds are had from them too (none: its own). */
	FLandGrounds(const FPlanetTerrainParams& World, double CellCm, const TSharedPtr<const FLandValleys, ESPMode::ThreadSafe>& Shared = nullptr);
	~FLandGrounds();

	/** The land on a square of a face's grid, S x S cells from (X0, Y0), cm; and, 0 or 1, whether each is ground (0: water,
	 *  whose bed stays as the land model has it; its height is its water's level). Returns how many grounds it is of. */
	int32 Shape(int32 Face, int32 X0, int32 Y0, int32 S, TArray<float>& OutH, TArray<uint8>& OutShaped) const;

	/** Asked every so often: lets go of most of what squares are made from, some 200 MB a world after an arrival, once none has
	 *  been asked for in five seconds. (Let go between one and the next, it was made again for each.) */
	void Rest() const;

	const FLandShapeTune& GetTune() const { return Tune; }
	/** Before anything is made of it: the bench's and the checks'. */
	void SetTune(const FLandShapeTune& In);
	const TSharedPtr<const FLandValleys, ESPMode::ThreadSafe>& GetValleys() const { return ValleysPtr; }
	int32 NumMade() const { return Made.load(); }
	double MadeSeconds() const { return MadeMicros.load() * 1.0e-6; }
	/** The cells of the grounds made, and how many of them no way out reached: what stands there is a neighbour's ground run on past its
	 *  divides, or none, at whatever height that has. The checks' (next to none). */
	int64 NumCells() const { return CellsMade.load(); }
	int64 NumShutIn() const { return CellsShutIn.load(); }

	/** What the land is about a place, on a lattice of every so many cells of a face's grid. */
	struct FLattice;
	/** One valley's ground, worked out. */
	struct FGround;
private:
	struct FCoarseBlock;
	struct FFineBlock;
	template <typename T> struct TBlocks;
	TSharedPtr<const FCoarseBlock, ESPMode::ThreadSafe> CoarseBlock(int32 Face, int32 Bx, int32 By) const;
	TSharedPtr<const FFineBlock, ESPMode::ThreadSafe> FineBlock(int32 Face, int32 Bx, int32 By) const;
	TSharedPtr<const FCoarseBlock, ESPMode::ThreadSafe> MakeCoarseBlock(int32 Face, int32 Bx, int32 By) const;
	TSharedPtr<const FFineBlock, ESPMode::ThreadSafe> MakeFineBlock(int32 Face, int32 Bx, int32 By) const;
	FLandValleys::FCourse Course(int32 C) const;
	/** The lattice about a rectangle of a face's cells, and whose ground each of its points is. */
	void MakeLattice(int32 Face, int32 X0, int32 Y0, int32 X1, int32 Y1, FLattice& Out) const;
	TSharedPtr<const FGround, ESPMode::ThreadSafe> Ground(int32 Face, int32 Owner, const FLattice& L) const;
	TSharedPtr<const FGround, ESPMode::ThreadSafe> MakeGround(int32 Face, int32 Owner, const FLattice& L) const;

	FVector DirAt(int32 Face, double X, double Y) const { return SlonkTerrain::CubeDir(Face, -1.0 + (X + 0.5) * NodeU, -1.0 + (Y + 0.5) * NodeU); }
	/** A cell of a face's grid's tangent along either of its ways, for how long a step is there (SlonkTerrain::FFaceStep). */
	double TanAt(double X) const { return FMath::Tan(((X + 0.5) * NodeU - 1.0) * UE_DOUBLE_PI * 0.25); }
	/** How far each point of a rectangle of a face's grid lies from the next, cm by the ground, the four ways ShapeWay counts: one
	 *  set for each sixteen points a side, laid from the face's own corner so it is the same from any rectangle, and few enough
	 *  to stay at hand (each point's own, on the 400 m grid's wide lattices, made a tile take a ninth longer). They differ from one
	 *  to the next by some thousandths, by two hundredths at the most on a small world's coarsest grid. */
	struct FFar
	{
		int32 X0 = 0, Y0 = 0, Nx = 0;
		TArray<float> Cm;
		/** Point (I, J) of the rectangle's four. */
		const float* At(int32 I, int32 J) const { return &Cm[4 * ((((Y0 + J) >> 4) - (Y0 >> 4)) * Nx + ((X0 + I) >> 4) - (X0 >> 4))]; }
	};
	/** W by H points from (X0, Y0), each so many cells from the next. */
	FFar FarOver(int32 X0, int32 Y0, int32 W, int32 H, int32 Every) const;
	/** Where a direction lies on a face's grid (its cells' middles at whole numbers); false behind the face. */
	bool GridOf(int32 Face, const FVector& Dir, double& OutX, double& OutY) const;
	/** Each cell of the model's within Margin (cm) of a rectangle of a face's cells. */
	void CellsAbout(int32 Face, int32 X0, int32 Y0, int32 X1, int32 Y1, double MarginCm, TArray<int32>& Out) const;

	TSharedPtr<const FLandValleys, ESPMode::ThreadSafe> ValleysPtr;
	const FLandValleys& Valleys;
	FPlanetTerrainParams World;
	FLandShapeTune Tune;
	double CellCm = 1.0e4;
	double NodeU = 0.0;
	/** Cells to a lattice step. */
	int32 Step = 4;
	FVector FaceC[6], FaceU[6], FaceV[6];
	/** How steeply a stream's bed falls, for one that falls as its uplift at a square kilometre, by how many cells it drains; and
	 *  for as many as most ever do, worked out once. */
	double FallOf(int32 Drains) const { return FMath::Pow(Drains * FMath::Square(CellCm / 1.0e5) + Tune.HeadKm2, -Tune.AreaPower); }
	TArray<double> Falls;

	/** Lattices, each for several tiles together; and how many squares are being shaped. */
	TUniquePtr<TBlocks<FLattice>> Lattices;
	mutable std::atomic<int32> Shaping{ 0 };
	/** When the last was done (s), or 0 where nothing is held for the next that Rest would let go. */
	mutable std::atomic<double> LastShaped{ 0.0 };
	TUniquePtr<TBlocks<FCoarseBlock>> Coarse;
	TUniquePtr<TBlocks<FFineBlock>> Fine;
	TUniquePtr<TBlocks<FGround>> Grounds;
	mutable std::atomic<int32> Made{ 0 };
	mutable std::atomic<int64> MadeMicros{ 0 }, CellsMade{ 0 }, CellsShutIn{ 0 };
};
