// Slonk - the main valleys of a world's land (LandValleys.cpp): one through every cell of its land model.
//
// The model carries a river only where some twenty of its cells drain (FLandModel::RiverStartM3s), but it knows which way
// the water of every cell runs. Here each cell of land has a valley: where it lies in the cell, the level of its floor,
// and its course on to the valley of the cell it drains to, down to a river, a lake or the sea. The land about them is
// shaped a tile at a time (LandShape.h), each tile alone: these, the same for every tile, are what makes the tiles agree.

#pragma once

#include "CoreMinimal.h"
#include "Misc/ScopeRWLock.h"
#include "PlanetTerrain.h"

namespace SlonkLand
{
	/** Whether the model's water holds a place: water, or ground beside it as low as its floodplain or its shore. (Held alone
	 *  marks a lake's whole shore, the hillsides over it too: they stood smooth, as the model has them, with a scarp round each
	 *  where the land about was shaped. And not a lake's shore at all, but its water: its bed near its shore is shaped with the
	 *  land about it, and low ground round it, held, was a trough all along it.) */
	inline bool IsHeldGround(const FPlanetTerrainSample& S) { return S.bWater || S.HeightCm <= 0.0 || (S.Held > 0.5f && !S.bLakeShore && S.HeightCm - S.ShoreCm < 1000.0); }
	/** The level such a place stands at: its ground, or its water's over it, or beside it, cm. */
	inline double HeldLevelCm(const FPlanetTerrainSample& S) { return FMath::Max3((double)S.HeightCm, (double)(S.bWater ? S.WaterCm : S.ShoreCm), 0.0); }
}

/** The main valleys of the world these params draw. Made from the model as it stands, a cell at a time as asked, and kept;
 *  any thread may ask. */
class SLONK_API FLandValleys
{
public:
	/** World: its land model had; its small valleys and tiles are left out of what is read. */
	explicit FLandValleys(const FPlanetTerrainParams& World);

	/** What a cell's valley is. */
	enum class EKind : uint8
	{
		/** A stream's too small for the model to carry. */
		Valley,
		/** One of the model's rivers'. */
		River,
		/** The cell lies under a lake, or the sea, or its valley would lie in one or on a river's floodplain: there is no valley,
		 *  only the level its neighbours' run down to. */
		Lake,
		Sea
	};
	struct FNode
	{
		/** Where it lies at the cell (unit, planet-local): a river's course's start, else on the way its water runs, over toward low ground in the cell. */
		FVector Dir = FVector::ZAxisVector;
		/** Its floor's level there, and the level the cell's land comes to on the mean, cm. */
		double LevelCm = 0.0, MeanCm = 0.0;
		EKind Kind = EKind::Valley;
		/** Whether there is water in the cell, or a river or a lake in one beside it: its valley may meet it on the way. */
		bool bByWater = false;
	};
	FNode NodeOf(int32 C) const;

	/** A valley's course from its cell (T 0) to the next one's valley (T 1), and its floor's level along it: falling the
	 *  faster the higher up it is, to the level it runs into where it meets that water or its floodplain. Nothing for a cell
	 *  that has none, or that is a river's (its course is the model's: FLandModel::RiverPoint). */
	struct FCourse
	{
		FVector P[4];
		double Bend[3] = { 0.0, 0.0, 0.0 };
		double Level0 = 0.0, Level1 = 0.0, MeetT = 1.0, ReachCm = 0.0;
		/** Where it ends: at the next one's valley, or at the water it meets on the way there. */
		double EndT = 1.0;
		/** Where it would run on under a lake's water, which stands in it there, from and to (bUnder: whether at all): on from its end;
		 *  and for a cell that lies under one, all the way to the next cell's, down to the lake's way out, so that what comes into a
		 *  lake and what leaves it stay joined to it, whatever land stands out into it between. */
		double DrownFrom = 1.0, DrownT = 1.0;
		bool bUnder = false;
		bool bHas = false;
		FVector At(double T) const;
		double LevelCm(double T) const;
	};
	FCourse CourseOf(int32 C) const;

	/** The level the land comes to about a direction, cm: its cells' means, smoothed over some two cells. */
	double WantedCm(const FVector& Dir) const;

	const FPlanetTerrainParams& GetWorld() const { return World; }
	/** A cell's side, cm, on the mean. */
	double CellCm() const { return Cell; }

private:
	FPlanetTerrainParams World;
	double Cell = 1.0;
	mutable FRWLock Lock;
	mutable TMap<int32, FNode> Nodes;
	mutable FRWLock CourseLock;
	mutable TMap<int32, FCourse> Courses;
	FCourse MakeCourse(int32 C) const;
	FNode Make(int32 C, bool& bOutDown) const;
	/** The least level a valley at a place in a cell may have by the rivers and lakes of the cells about: no further under
	 *  their water than land between falls at one in four, cm. It holds back only the deepest, some hundreds of metres under that
	 *  water: how the land comes down from a floodplain to a floor nearer its level is the shaping's (FLandGrounds). */
	double LeastByWater(int32 C, const FVector& Dir) const;
	/** How steeply a cell's stream's bed falls once its water has graded it. */
	double BedFall(int32 C) const;
	/** The deepest a valley's floor lies under the mean of its cell's land, cm. */
	static constexpr double DeepestCm = 1.2e5;
};
