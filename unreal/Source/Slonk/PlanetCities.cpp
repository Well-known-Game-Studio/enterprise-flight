#include "PlanetCities.h"
#include "Misc/ScopeRWLock.h"
#include "LandDetail.h"

namespace
{
	// The terrain shader's hash, cell by cell, so the towns stand under their own lights.
	uint32 CellHash(const FIntVector& C, uint32 Salt)
	{
		uint32 H = (uint32)(C.X & 4095) * 73856093u ^ (uint32)(C.Y & 4095) * 19349663u ^ (uint32)(C.Z & 4095) * 83492791u ^ Salt;
		H = (H ^ (H >> 13)) * 0x5bd1e995u; H ^= H >> 15;
		return H;
	}
	constexpr double LevelCm[3] = { 2560000.0, 640000.0, 160000.0 };
	constexpr uint32 LevelKeep[3] = { 3u, 3u, 3u };			// of four cells carry a point
	uint32 LevelSalt(int32 Level) { return 0x9e3779b9u + (uint32)Level * 0x85ebca6bu; }
	FVector Jitter(uint32 H) { return FVector((H & 0x3ffu) / 1023.0, ((H >> 10) & 0x3ffu) / 1023.0, ((H >> 20) & 0x3ffu) / 1023.0); }

	// How far from a point of each level the weight it gives begins to fall, and is 0 (WeightOf): cells, squared.
	constexpr float WeightFrom[3] = { 0.05f, 0.02f, 0.03f }, WeightTo[3] = { 0.7f, 0.5f, 0.3f };

	/**
	 * Squared distance (cell units) from a point to the nearest present point of a level, or the distance from which none
	 * counts (WeightTo) where none is nearer, as the shader measures it: among its cell and the 26 about it, which hold every
	 * point within a cell of it. (Among its cell and those on the upper side of it alone, a point just over the lower side
	 * was missed: a settlement's light ended in a straight line there, and two in five of the towns' points strong enough
	 * for a town were thought too weak.) A cell no part of which is nearer than the best so far is passed over, the point's
	 * own looked in first: about a third of them are looked in.
	 */
	double NearestSq(const FVector& LocalCm, int32 Level)
	{
		const double Cell = LevelCm[Level];
		const FVector Q = LocalCm / Cell - FVector(0.5, 0.5, 0.5);
		const FVector Fl(FMath::Floor(Q.X), FMath::Floor(Q.Y), FMath::Floor(Q.Z));
		const FVector Fr = Q - Fl;
		// How near the cells either side of its own come to it along each axis, squared.
		const FVector Below = Fr * Fr, Above = (FVector::OneVector - Fr) * (FVector::OneVector - Fr);
		constexpr int32 Order[3] = { 0, -1, 1 };
		double Best = WeightTo[Level];
		for (const int32 Oz : Order)
		{
			const double Nz = Oz < 0 ? Below.Z : Oz > 0 ? Above.Z : 0.0;
			if (Nz >= Best) { continue; }
			for (const int32 Oy : Order)
			{
				const double Ny = Nz + (Oy < 0 ? Below.Y : Oy > 0 ? Above.Y : 0.0);
				if (Ny >= Best) { continue; }
				for (const int32 Ox : Order)
				{
					if (Ny + (Ox < 0 ? Below.X : Ox > 0 ? Above.X : 0.0) >= Best) { continue; }
					const uint32 H = CellHash(FIntVector((int32)Fl.X + Ox, (int32)Fl.Y + Oy, (int32)Fl.Z + Oz), LevelSalt(Level));
					if ((H >> 30) >= LevelKeep[Level]) { continue; }
					Best = FMath::Min(Best, (FVector(Ox, Oy, Oz) + Jitter(H) - Fr).SizeSquared());
				}
			}
		}
		return Best;
	}
	/** The settlements' weight at a planet-local point: of the regions, the belts their lights gather along (level 0), and of
	 *  the clusters in them (level 1), 1 at a point of the level and falling to 0 some three quarters of a cell from it. */
	float WeightOf(const FVector& LocalCm, int32 Level) { return 1.f - FMath::SmoothStep(WeightFrom[Level], WeightTo[Level], (float)NearestSq(LocalCm, Level)); }
	float RegionAt(const FVector& LocalCm) { return WeightOf(LocalCm, 0); }
	float ClusterAt(const FVector& LocalCm) { return WeightOf(LocalCm, 1); }
	float Hash01(uint32 H) { return (H & 0xffffu) / 65535.f; }
	uint32 Mix(uint32 A, uint32 B) { uint32 H = A ^ (B + 0x9e3779b9u + (A << 6) + (A >> 2)); H = (H ^ (H >> 13)) * 0x5bd1e995u; return H ^ (H >> 15); }

	/**
	 * The present points of a level near a planet-local point (within two cells each way), as WalkLevel keeps them:
	 * only those near the surface are anyone's. In cell units, offset by half a cell (the space NearestSq works in).
	 */
	template <typename FVisit>
	void PointsAround(const FVector& LocalCm, double R, int32 Level, FVisit&& Visit)
	{
		const double Cell = LevelCm[Level];
		const FVector Q = LocalCm / Cell - FVector(0.5, 0.5, 0.5);
		const FIntVector Fl((int32)FMath::Floor(Q.X), (int32)FMath::Floor(Q.Y), (int32)FMath::Floor(Q.Z));
		for (int32 Dz = -2; Dz <= 2; ++Dz)
		for (int32 Dy = -2; Dy <= 2; ++Dy)
		for (int32 Dx = -2; Dx <= 2; ++Dx)
		{
			const FIntVector C(Fl.X + Dx, Fl.Y + Dy, Fl.Z + Dz);
			const uint32 H = CellHash(C, LevelSalt(Level));
			if ((H >> 30) >= LevelKeep[Level]) { continue; }
			const FVector Pt = FVector(C) + Jitter(H);
			if (FMath::Abs(((Pt + FVector(0.5, 0.5, 0.5)) * Cell).Size() - R) > Cell * 0.9) { continue; }
			Visit(Pt, H, Q);
		}
	}

	/**
	 * Whether a planet-local point lies in the Voronoi cell of the level's point with this seed, at least MarginCm
	 * inside it: no other point of the level is nearer, by that margin. A town that keeps its buildings to its own
	 * cell cannot build on a neighbour's, and stands where the terrain material, which paves the nearest point's grid,
	 * paves its own.
	 */
	bool InOwnCell(const FVector& LocalCm, double R, int32 Level, uint32 Seed, double MarginCm)
	{
		FVector Own = FVector::ZeroVector, Q = FVector::ZeroVector;
		bool bOwn = false;
		TArray<FVector, TInlineAllocator<128>> Others;
		PointsAround(LocalCm, R, Level, [&](const FVector& Pt, uint32 H, const FVector& InQ)
		{
			Q = InQ;
			if (H == Seed) { Own = Pt; bOwn = true; } else { Others.Add(Pt); }
		});
		if (!bOwn) { return false; }
		const double M = MarginCm / LevelCm[Level];
		const double DOwn = FVector::DistSquared(Q, Own);
		for (const FVector& B : Others)
		{
			// How far it is from the bisector between the two, on the own point's side.
			const double L = FVector::Dist(Own, B);
			if (L < 1e-9 || (FVector::DistSquared(Q, B) - DOwn) / (2.0 * L) < M) { return false; }
		}
		return true;
	}

	/** The ground a town may build on: its point's cell (a city's among the cluster points, a town's among the town
	 *  points). Within half the way to its nearest neighbour it is the town's own without asking. */
	struct FOwnGround
	{
		const FPlanetTerrainParams& P;
		int32 Level;
		uint32 Seed;
		FVector PointCm = FVector::ZeroVector;
		double SafeCm = 0.0;
		FOwnGround(const FPlanetTerrainParams& InP, const FTownSite& Town) : P(InP), Level(Town.bCity ? 1 : 2), Seed(Town.Seed)
		{
			const double Cell = LevelCm[Level];
			bool bFound = false;
			// The town's point (a cliff town's site is off it, on its wall), then its nearest neighbour.
			PointsAround(Town.LocalCm, P.RadiusCm, Level, [&](const FVector& Pt, uint32 H, const FVector&) { if (H == Seed) { PointCm = (Pt + FVector(0.5, 0.5, 0.5)) * Cell; bFound = true; } });
			if (!bFound) { return; }
			double Nearest = 1.0e30;
			PointsAround(PointCm, P.RadiusCm, Level, [&](const FVector& Pt, uint32 H, const FVector&) { if (H != Seed) { Nearest = FMath::Min(Nearest, FVector::Dist((Pt + FVector(0.5, 0.5, 0.5)) * Cell, PointCm)); } });
			SafeCm = Nearest < 1.0e29 ? Nearest * 0.5 : 0.0;
		}
		/** A building HalfCm across (from its centre to its farthest corner) at Dir, five metres clear of the edge. */
		bool Owns(const FVector& Dir, double HalfCm) const
		{
			const FVector X = Dir * P.RadiusCm;
			if (FVector::Dist(X, PointCm) + HalfCm + 500.0 < SafeCm) { return true; }
			return InOwnCell(X, P.RadiusCm, Level, Seed, HalfCm + 500.0);
		}
	};

	/** Present points of one Worley level within reach of a planet-local point, walking the cells along the sphere. */
	struct FPoint { FVector LocalCm; uint32 Seed; double DistSq; };
	void WalkLevel(int32 Level, double R, const FVector& CentreLocalCm, double ReachCm, TArray<FPoint>& Out)
	{
		const double Cell = LevelCm[Level];
		const FVector CDir = CentreLocalCm.GetSafeNormal();
		int32 Axis = 0; if (FMath::Abs(CDir.Y) > FMath::Abs(CDir[Axis])) { Axis = 1; } if (FMath::Abs(CDir.Z) > FMath::Abs(CDir[Axis])) { Axis = 2; }
		const int32 A1 = (Axis + 1) % 3, A2 = (Axis + 2) % 3;
		const double Sign = CDir[Axis] >= 0.0 ? 1.0 : -1.0;
		const int32 N = FMath::CeilToInt(ReachCm / Cell) + 1;
		const int32 C1 = (int32)FMath::Floor(CentreLocalCm[A1] / Cell - 0.5), C2 = (int32)FMath::Floor(CentreLocalCm[A2] / Cell - 0.5);
		for (int32 j = -N; j <= N; ++j)
		for (int32 i = -N; i <= N; ++i)
		{
			const double X1 = (C1 + i + 1.0) * Cell, X2 = (C2 + j + 1.0) * Cell;
			const double Rho2 = X1 * X1 + X2 * X2;
			if (Rho2 >= R * R) { continue; }
			const double Sa = Sign * FMath::Sqrt(R * R - Rho2);
			const int32 Ca = (int32)FMath::Floor(Sa / Cell - 1.0);
			// Five cells about where the surface crosses the column: where the surface leans across it (toward 45 degrees from
			// the axis) it spans more than three, and the points near it in the others were missed.
			for (int32 k = -2; k <= 2; ++k)
			{
				FIntVector C; C[Axis] = Ca + k; C[A1] = C1 + i; C[A2] = C2 + j;
				const uint32 H = CellHash(C, LevelSalt(Level));
				if ((H >> 30) >= LevelKeep[Level]) { continue; }
				const FVector Pt = (FVector(C) + Jitter(H) + FVector(0.5, 0.5, 0.5)) * Cell;
				if (FMath::Abs(Pt.Size() - R) > Cell * 0.9) { continue; }
				const double DistSq = FVector::DistSquared(Pt, CentreLocalCm);
				if (DistSq > ReachCm * ReachCm) { continue; }
				Out.Add({ Pt, H, DistSq });
			}
		}
	}
	/** The shader's land gating at a point: dry-shod, wet enough for the people (a desert people needs no wet ground),
	 *  low, level, and not a strange world's own geology (crystal, spires, a pan: no one founds a town on it). Returns
	 *  the slope penalty factor, or -1 to reject. */
	float LandFactor(const FPlanetTerrainParams& P, const FCivilization& Civ, const FVector& Dir, int32& NWater, int32& NDry, int32& NHigh, int32& NSteep)
	{
		SlonkLand::FWaitForDetailTiles Wait;
		const FPlanetTerrainSample S = SlonkTerrain::SampleStructure(P, Dir);
		if (S.bWater) { ++NWater; return -1.f; }
		if (S.Wet < Civ.WetMin) { ++NDry; return -1.f; }
		if (S.HeightCm > 200000.0 || S.Canyon > 0.3f || S.Geo > 0.1f) { ++NHigh; return -1.f; }
		const double R = P.RadiusCm;
		const FVector East = FVector::CrossProduct(FVector::ZAxisVector, Dir).GetSafeNormal();
		const FVector North = FVector::CrossProduct(Dir, East);
		const double Step = 20000.0;
		const double HE = SlonkTerrain::SampleStructure(P, (Dir * R + East * Step).GetSafeNormal()).HeightCm;
		const double HN = SlonkTerrain::SampleStructure(P, (Dir * R + North * Step).GetSafeNormal()).HeightCm;
		const double Slope = FMath::Sqrt(FMath::Square(HE - S.HeightCm) + FMath::Square(HN - S.HeightCm)) / Step;
		if (Slope > 0.25) { ++NSteep; return -1.f; }
		return 1.f - (float)FMath::Clamp(Slope / 0.25, 0.0, 0.6);
	}

	/** A direction this many cm along the ground from Dir, along a tangent. */
	FORCEINLINE FVector Along(const FPlanetTerrainParams& P, const FVector& Dir, const FVector& Tangent, double Cm)
	{
		return (Dir * P.RadiusCm + Tangent * Cm).GetSafeNormal();
	}

	/**
	 * The best cliff within SearchCm of Dir and in the cell of the level's point with this seed (so two towns never
	 * take the same wall): a scarp's or a canyon's wall (the sample's Wall) that drops at least 80 m over 300 m across
	 * it, the biggest drop of a grid of samples. OutFace is the way it faces: the level direction downhill, out from
	 * the rock. False where there is none.
	 */
	bool SearchCliff(const FPlanetTerrainParams& P, const FVector& Dir, double SearchCm, int32 Level, uint32 Seed, FVector& OutDir, FVector& OutFace)
	{
		// Walls are only where the tablelands are (their scarps, their canyons): none elsewhere to look for.
		if (SlonkTerrain::SampleStructure(P, Dir, 2.0e5).Table < 0.05f) { return false; }
		const FVector East = FVector::CrossProduct(FMath::Abs(Dir.Z) < 0.9 ? FVector::ZAxisVector : FVector::XAxisVector, Dir).GetSafeNormal();
		const FVector North = FVector::CrossProduct(Dir, East);
		// A grid over the search, the four most wall-like of it measured; a town's run along its wall is 600 m at
		// most, so a wall less than 200 m inside the cell is left to the neighbour's.
		TArray<TPair<float, FVector>> Walls;
		for (int32 j = -3; j <= 3; ++j)
		{
			for (int32 i = -3; i <= 3; ++i)
			{
				const FVector D = (Dir * P.RadiusCm + East * (i * SearchCm / 3.0) + North * (j * SearchCm / 3.0)).GetSafeNormal();
				if (!InOwnCell(D * P.RadiusCm, P.RadiusCm, Level, Seed, 20000.0)) { continue; }
				const FPlanetTerrainSample S = SlonkTerrain::SampleStructure(P, D, 2.0e4);
				if (!S.bWater && S.Wall >= 0.5f) { Walls.Add({ S.Wall, D }); }
			}
		}
		Walls.Sort([](const TPair<float, FVector>& A, const TPair<float, FVector>& B) { return A.Key > B.Key; });
		double BestDrop = 8000.0;
		bool bFound = false;
		for (int32 w = 0; w < FMath::Min(Walls.Num(), 4); ++w)
		{
			const FVector D = Walls[w].Value;
			// The way down: the gradient from samples 150 m off along two tangents.
			const FVector E = FVector::CrossProduct(FMath::Abs(D.Z) < 0.9 ? FVector::ZAxisVector : FVector::XAxisVector, D).GetSafeNormal();
			const FVector Nn = FVector::CrossProduct(D, E);
			const double Ge = SlonkTerrain::SampleStructure(P, Along(P, D, E, 15000.0), 2.0e4).HeightCm - SlonkTerrain::SampleStructure(P, Along(P, D, E, -15000.0), 2.0e4).HeightCm;
			const double Gn = SlonkTerrain::SampleStructure(P, Along(P, D, Nn, 15000.0), 2.0e4).HeightCm - SlonkTerrain::SampleStructure(P, Along(P, D, Nn, -15000.0), 2.0e4).HeightCm;
			const FVector Down = -(E * Ge + Nn * Gn);
			if (Down.IsNearlyZero()) { continue; }
			const FVector Face = Down.GetSafeNormal();
			const double Drop = SlonkTerrain::SampleStructure(P, Along(P, D, Face, -15000.0), 2.0e4).HeightCm - SlonkTerrain::SampleStructure(P, Along(P, D, Face, 15000.0), 2.0e4).HeightCm;
			if (Drop > BestDrop) { BestDrop = Drop; OutDir = D; OutFace = Face; bFound = true; }
		}
		return bFound;
	}

	/** The cliffs found, by world and point: the walls do not move, and the same points are asked about again and
	 *  again (every terrain chunk's rock keep-out, every rebuild of the towns round the view, the goto search). */
	struct FCliffHit { bool bFound = false; FVector Dir = FVector::ZeroVector, Face = FVector::ZeroVector; };
	FRWLock GCliffLock;
	TMap<uint64, FCliffHit> GCliffs;
	uint32 ParamsHash(const FPlanetTerrainParams& P)
	{
		uint32 H = GetTypeHash(P.Seed);
		for (const double X : { P.RadiusCm, P.ReliefCm, P.OceanDepthCm, P.CanyonDepthCm, P.CanyonWidthCm, P.SnowlineCm }) { H = HashCombineFast(H, GetTypeHash(X)); }
		for (const float X : { P.SeaLevel, P.ContinentScale, P.Mountains, P.MountainHeight, P.Canyons, P.Strata, P.Craters, P.CraterScale, P.Maria, P.Lineae, P.IceCapStart, P.Moisture }) { H = HashCombineFast(H, GetTypeHash(X)); }
		// The cache keys on the whole of the field's parameters, a climate of its own among them; the home worlds' hash
		// (Classic, which reads none of the climate's fields) stays as it was.
		if (P.Climate != EClimateModel::Classic)
		{
			H = HashCombineFast(H, GetTypeHash((uint8)P.Climate));
			H = HashCombineFast(H, GetTypeHash(P.ClimateAxis));
			for (const float X : { P.WarmthN, P.DayN, P.TermN, P.NightN, P.NightWidth }) { H = HashCombineFast(H, GetTypeHash(X)); }
		}
		// (And how a world without rain is worn, the others' hash as it was.)
		if (P.PolarSeas > 0.f || P.Dunes > 0.f || P.Rugged > 0.f) { for (const float X : { P.PolarSeas, P.Dunes, P.Rugged }) { H = HashCombineFast(H, GetTypeHash(X)); } }
		if (!P.bRained) { H = HashCombineFast(H, 1u); for (const float X : { (float)P.CraterMinCm, P.CraterDepth, P.Volcanic }) { H = HashCombineFast(H, GetTypeHash(X)); } }
		return HashCombineFast(H, (P.bLava ? 2u : 0u) + (P.bAirless ? 1u : 0u));
	}
	bool FindCliff(const FPlanetTerrainParams& P, const FVector& Dir, double SearchCm, int32 Level, uint32 Seed, FVector& OutDir, FVector& OutFace)
	{
		const uint64 Key = ((uint64)ParamsHash(P) << 32) | HashCombineFast(Seed, (uint32)Level * 0x9e3779b9u + (uint32)(SearchCm / 1000.0));
		FCliffHit Hit;
		bool bCached = false;
		{
			FReadScopeLock Lock(GCliffLock);
			if (const FCliffHit* Found = GCliffs.Find(Key)) { Hit = *Found; bCached = true; }
		}
		if (!bCached)
		{
			Hit.bFound = SearchCliff(P, Dir, SearchCm, Level, Seed, Hit.Dir, Hit.Face);
			FWriteScopeLock Lock(GCliffLock);
			if (GCliffs.Num() > 100000) { GCliffs.Reset(); }
			GCliffs.Add(Key, Hit);
		}
		OutDir = Hit.Dir; OutFace = Hit.Face;
		return Hit.bFound;
	}

	/** One building: its kind, footprint (W across, D deep, cm), height (cm, above Sink), facing. */
	void Place(TArray<FTownBuilding>* OutByKind, EBuildingKind Kind, const FVector& Dir, const FVector& Facing, double R, double BaseCm, double W, double D, double Hgt, double Sink)
	{
		const FVector Fx = (Facing - Dir * FVector::DotProduct(Facing, Dir)).GetSafeNormal();
		const FQuat Rot = FRotationMatrix::MakeFromZX(Dir, Fx.IsNearlyZero() ? FVector::CrossProduct(Dir, FVector::ZAxisVector).GetSafeNormal() : Fx).ToQuat();
		const FVector Loc = Dir * (R + BaseCm - Sink + (Hgt + Sink) * 0.5);
		// (Its number by its direction, to a few centimetres: a building's and its footing's are one.)
		const FIntVector At(FMath::RoundToInt32(Dir.X * 1.0e8), FMath::RoundToInt32(Dir.Y * 1.0e8), FMath::RoundToInt32(Dir.Z * 1.0e8));
		OutByKind[(int32)Kind].Emplace(Rot, Loc, FVector(W / 100.0, D / 100.0, (Hgt + Sink) / 100.0), (float)(Sink / 100.0), Hash01(Mix(Mix((uint32)At.X, (uint32)At.Y), (uint32)At.Z)));
	}

	/**
	 * One building on open ground at a sample, its foot below the ground at its low side as well as at its centre: by
	 * the slope there its far corner lies half its diagonal times the slope lower. Under a metre that goes into its
	 * sink; more, and a built people raise it on a footing of masonry (bFooting), an early or a grown one sinks it the
	 * deeper (a hut dug into the slope, a pod grown from it). LowCm: the lowest ground under it where that was read (StandsOn),
	 * and it goes down to that too.
	 */
	void PlaceOnGround(TArray<FTownBuilding>* OutByKind, EBuildingKind Kind, const FVector& Dir, const FVector& Facing, double R, const FPlanetTerrainSample& S, double LowCm, double W, double D, double Hgt, double Sink, bool bFooting)
	{
		const double Drop = FMath::Max(0.5 * FMath::Sqrt(W * W + D * D) * S.Slope * 1.2, S.HeightCm - LowCm);
		if (bFooting && Drop > 100.0)
		{
			Place(OutByKind, EBuildingKind::Footing, Dir, Facing, R, S.HeightCm, W, D, 20.0, Drop + Sink);
			Place(OutByKind, Kind, Dir, Facing, R, S.HeightCm, W, D, Hgt, 20.0);
			return;
		}
		Place(OutByKind, Kind, Dir, Facing, R, S.HeightCm, W, D, Hgt, Sink + Drop);
	}

	/** The footprints a town has laid out, to keep its buildings out of each other: rectangles in the town's plane
	 *  (cm, along its frame's axes), hashed by 25 m cells. */
	struct FLots
	{
		struct FFoot { FVector2D C, X; double Hw, Hd; };
		/** Whether a lot could be taken: asked before the ground under the whole of it is read, which costs far more. */
		bool Free(const FVector2D& C, const FVector2D& Facing, double W, double D, double Gap = 150.0) { return Take(C, Facing, W, D, Gap, true); }
		TArray<FFoot> Feet;
		TMap<FIntPoint, TArray<int32, TInlineAllocator<4>>> Cells;
		static constexpr double CellCm = 2500.0;
		/** The two rectangles come within Gap of each other (separating axes). */
		static bool Near(const FFoot& A, const FFoot& B, double Gap)
		{
			const FVector2D D = B.C - A.C;
			const FVector2D Ay(-A.X.Y, A.X.X), By(-B.X.Y, B.X.X);
			for (const FVector2D& L : { A.X, Ay, B.X, By })
			{
				const double Ra = A.Hw * FMath::Abs(FVector2D::DotProduct(A.X, L)) + A.Hd * FMath::Abs(FVector2D::DotProduct(Ay, L));
				const double Rb = B.Hw * FMath::Abs(FVector2D::DotProduct(B.X, L)) + B.Hd * FMath::Abs(FVector2D::DotProduct(By, L));
				if (FMath::Abs(FVector2D::DotProduct(D, L)) >= Ra + Rb + Gap) { return false; }
			}
			return true;
		}
		/** Takes a lot, W along Facing and D across it, centred at C, if nothing laid out yet comes within Gap of it; or only says
		 *  whether it could (bAsk). */
		bool Take(const FVector2D& C, const FVector2D& Facing, double W, double D, double Gap = 150.0, bool bAsk = false)
		{
			FFoot F{ C, Facing.GetSafeNormal(), W * 0.5, D * 0.5 };
			if (F.X.IsNearlyZero()) { F.X = FVector2D(1.0, 0.0); }
			const double Rad = FMath::Sqrt(F.Hw * F.Hw + F.Hd * F.Hd) + Gap;
			const int32 X0 = FMath::FloorToInt((C.X - Rad) / CellCm), X1 = FMath::FloorToInt((C.X + Rad) / CellCm);
			const int32 Y0 = FMath::FloorToInt((C.Y - Rad) / CellCm), Y1 = FMath::FloorToInt((C.Y + Rad) / CellCm);
			for (int32 Y = Y0; Y <= Y1; ++Y)
			for (int32 X = X0; X <= X1; ++X)
			{
				if (const TArray<int32, TInlineAllocator<4>>* L = Cells.Find(FIntPoint(X, Y)))
				{
					for (const int32 i : *L) { if (Near(Feet[i], F, Gap)) { return false; } }
				}
			}
			if (bAsk) { return true; }
			const int32 Id = Feet.Add(F);
			for (int32 Y = Y0; Y <= Y1; ++Y)
			for (int32 X = X0; X <= X1; ++X) { Cells.FindOrAdd(FIntPoint(X, Y)).Add(Id); }
			return true;
		}
	};

	/** Ground a building can stand on: dry, not a wall, not steep. */
	bool Buildable(const FPlanetTerrainSample& S) { return !S.bWater && S.Wall <= 0.3f && S.Slope <= 0.5f && S.Geo <= 0.1f; }
	/** From a building's centre to its farthest corner. */
	double HalfDiag(double W, double D) { return 0.5 * FMath::Sqrt(W * W + D * D); }
	/**
	 * Whether the ground under the whole of a building will take it, W along Facing and D across, and the lowest of that ground
	 * (OutLowCm). Read only where the ground may stand in ledges and crags (SlonkTerrain::FLedgeTune): on rock, and on any slope the
	 * regional shelves cross (LedgeReliefCm), with little rock in it or none, and where badlands' gullies are
	 * cut into it, level or not (one building in five on a desert's badlands had a corner over a gully). There the slope at its middle
	 * says nothing of its corners, which hung up to 7 m over the foot of a ledge, by a lot whose middle lay level as by any other.
	 * Its corners and the middles of its sides are read, and points between them under a lot of 15 m and more, and it does not
	 * stand where any lies further under its middle, or over it, than on the steepest hillside it is built on: across a cliff, or
	 * buried under one. Anywhere else the slope is the ground's, and says how far down its corners are (PlaceOnGround).
	 * (Hill: the hillside at its middle. Where that is too gentle for ledges under the whole of the lot, which its corners alone show,
	 * and no gullies are cut, no more is read: on land shaped by its water one lot in five on rock on an Earth-like world and three on a desert, on land that is not four in five. And the slope the
	 * rest are read by is had from the points themselves. Each point sampled whole, four times the work, for every lot on rock, a city
	 * by the ranges took twelve times as long to lay out, and stood there up to 50 s after one came.)
	 */
	bool StandsOn(const FPlanetTerrainParams& P, const FVector& Dir, const FVector& Facing, const FPlanetTerrainSample& S, const SlonkTerrain::FHillside& Hill, double W, double D, double& OutLowCm)
	{
		OutLowCm = S.HeightCm;
		if (S.Rock < 0.25f && S.Badland <= 0.f && S.Geo <= 0.f && SlonkTerrain::LedgeReliefCm(P, S) <= 0.0) { return true; }
		const FVector X = (Facing - Dir * FVector::DotProduct(Facing, Dir)).GetSafeNormal(), Y = FVector::CrossProduct(Dir, X);
		const double Diag = HalfDiag(W, D), Most = 0.6 * Diag;
		const int32 Half = FMath::Max(W, D) < 1500.0 ? 1 : 2, Num = 2 * Half + 1;
		const double StepX = 0.5 * W / Half, StepY = 0.5 * D / Half;
		FVector At[25];
		FPlanetTerrainSample G[25];
		double H[25];
		const auto Read = [&](int32 i, int32 j)
		{
			const int32 k = j * Num + i;
			const FVector Off = X * (StepX * (i - Half)) + Y * (StepY * (j - Half));
			At[k] = (Dir + Off / P.RadiusCm).GetSafeNormal();
			G[k] = SlonkTerrain::SampleStructure(P, At[k], 100.0);
			H[k] = G[k].HeightCm;
			return Off;
		};
		// The corners: how far the hillside bends away from its slope at the middle, and so how steep it may be anywhere under the lot.
		double Bend = 0.0;
		for (const int32 j : { 0, 2 * Half })
		{
			for (const int32 i : { 0, 2 * Half })
			{
				const FVector Off = Read(i, j);
				const double Rise = H[j * Num + i] - Hill.HeightCm;
				Bend = FMath::Max(Bend, FMath::Abs(Rise - FVector::DotProduct(Hill.Slope, Off)) / Diag);
				OutLowCm = FMath::Min(OutLowCm, S.HeightCm + Rise);
			}
		}
		// Check the whole footprint wherever regional shelves can start (0.13).
		// Badland gullies and alien columns can also stand on level ground.
		if (Hill.Slope.Size() + 4.0 * Bend < 0.13 && S.Badland <= 0.f && S.Geo <= 0.f) { return true; }
		for (int32 j = 0; j < Num; ++j)
		{
			for (int32 i = 0; i < Num; ++i)
			{
				if (i == Half && j == Half) { H[j * Num + i] = Hill.HeightCm; }
				else if (i % (2 * Half) != 0 || j % (2 * Half) != 0) { Read(i, j); }
			}
		}
		// The hillside's slope at each, by the points either side of it, or at the lot's edge the two on from it.
		const auto SlopeAlong = [&H, Num](int32 k, int32 i, int32 Next, double Step)
		{
			return i == 0 ? (4.0 * H[k + Next] - 3.0 * H[k] - H[k + 2 * Next]) / (2.0 * Step)
				: i == Num - 1 ? (3.0 * H[k] - 4.0 * H[k - Next] + H[k - 2 * Next]) / (2.0 * Step) : (H[k + Next] - H[k - Next]) / (2.0 * Step);
		};
		OutLowCm = S.HeightCm;
		for (int32 j = 0; j < Num; ++j)
		{
			for (int32 i = 0; i < Num; ++i)
			{
				if (i == Half && j == Half) { continue; }
				const int32 k = j * Num + i;
				const double Dx = SlopeAlong(k, i, 1, StepX), Dy = SlopeAlong(k, j, Num, StepY);
				SlonkTerrain::Refine(P, At[k], FMath::Sqrt(Dx * Dx + Dy * Dy), 100.0, G[k], X * Dx + Y * Dy);
				if (FMath::Abs(G[k].HeightCm - S.HeightCm) > Most) { return false; }
				OutLowCm = FMath::Min(OutLowCm, G[k].HeightCm);
			}
		}
		// Its corners again as the ground is drawn there, each by its own slope: the lot's points all lie to one side of a corner, and
		// where a ledge falls away under it the slope they give had its foot up to 5 m over the ground, once in 90,000 lots on such rock.
		// (The points between them as well, wherever the ground is uneven, took a city twice as long to lay out, for seven lots in 153,000.)
		for (const int32 k : { 0, 2 * Half, 2 * Half * Num, Num * Num - 1 })
		{
			const double Corner = SlonkTerrain::Sample(P, At[k], 100.0).HeightCm;
			if (FMath::Abs(Corner - S.HeightCm) > Most) { return false; }
			OutLowCm = FMath::Min(OutLowCm, Corner);
		}
		return true;
	}

}

float SlonkCities::SettleWeightAt(const FVector& LocalCm, int32 Level) { return WeightOf(LocalCm, Level); }

// Radii: a city at a cluster point grows with the region weight there; a town at a town point with region x cluster.
// Towns inside a city's radius are the city's own blocks and are not built again (overlapping grids made a carpet).
double SlonkCities::CityRadiusCm(float Region) { return LevelCm[1] * (0.25 + 0.2 * Region); }
double SlonkCities::TownRadiusCm(float Strength) { return LevelCm[2] * (0.2 + 0.3 * Strength); }

void SlonkCities::EnumerateTowns(const FPlanetTerrainParams& P, const FCivilization& Civ, const FVector& CentreLocalCm, double ReachCm, TArray<FTownSite>& Out, int32 MaxTowns)
{
	// (Its sites are judged on the land as it is drawn and built on, its fine tiles made or waited for, so they come out the
	// same for the towns and for the scatter keeping out of them alike: judged on the land without them, towns were founded on
	// what the land shaped by its water (LandShape.h) has as hillsides. A search over a wide country, which would make tiles by
	// the hundred, asks under a FNoDetailTiles, and again about what it finds without one.)
	const double R = P.RadiusCm;
	int32 NWater = 0, NDry = 0, NHigh = 0, NSteep = 0, NCliff = 0;
	// A point the people do not live at (their density thins the field, as the terrain material's SettleDensity does),
	// one they build into a cliff near it (their liking for cliffs, where one is in its cell), or one on open land the
	// shader would light. A people who lay a street grid try the open land first and turn to a cliff only where it
	// will not do, so the grid the terrain paves at a point always has its town; the others, whose ground is not paved,
	// go to the cliff first.
	auto Site = [&](const FVector& LocalCm, uint32 Seed, int32 Level, double RadiusCm, float Strength, bool bCity, FTownSite& T) -> bool
	{
		if (Hash01(Mix(Seed, 0xD5u)) > Civ.Density) { return false; }
		const FVector Dir = LocalCm.GetSafeNormal();
		T.Seed = Seed; T.bCity = bCity;
		const bool bLikesCliff = Hash01(Mix(Seed, 0xC1u)) < Civ.CliffAffinity;
		auto Cliff = [&]() -> bool
		{
			// (The tablelands' walls are the field's, whose land no tile shapes.)
			SlonkLand::FNoDetailTiles NoTiles;
			FVector CDir, Face;
			if (!FindCliff(P, Dir, FMath::Max(RadiusCm, 80000.0), Level, Seed, CDir, Face)) { return false; }
			// Along the wall, not round a centre: a few hundred metres of ledges either side.
			T.Dir = CDir; T.LocalCm = CDir * R; T.Face = Face; T.bCliff = true;
			T.RadiusCm = FMath::Clamp(RadiusCm * 0.6, 12000.0, 60000.0);
			T.Strength = Strength;
			++NCliff;
			return true;
		};
		if (bLikesCliff && Civ.StreetGrid <= 0.f && Cliff()) { return true; }
		const float Land = LandFactor(P, Civ, Dir, NWater, NDry, NHigh, NSteep);
		if (Land < 0.f) { return bLikesCliff && Civ.StreetGrid > 0.f && Cliff(); }
		T.Dir = Dir; T.LocalCm = Dir * R; T.RadiusCm = RadiusCm; T.Strength = Strength * Land; T.bCliff = false; T.Face = FVector::ZeroVector;
		return true;
	};
	// Cities first: the cluster points, by distance. Each claims its ground whether its people live there or not, on
	// it or moved to a cliff: the terrain paves a city's grid there or nothing, never a town's (it lights a town's point there all the same).
	TArray<FPoint> Clusters; WalkLevel(1, R, CentreLocalCm, ReachCm + LevelCm[1], Clusters);
	Clusters.Sort([](const FPoint& A, const FPoint& B) { return A.DistSq < B.DistSq; });
	TArray<FTownSite> Cities;
	struct FClaim { FVector LocalCm; double RadiusCm; };
	TArray<FClaim> Claims;
	for (const FPoint& C : Clusters)
	{
		const float Region = RegionAt(C.LocalCm);
		if (Region < 0.35f) { continue; }
		// On the surface, as the shader measures a city's reach across the ground (the point itself may lie off it).
		Claims.Add({ C.LocalCm.GetSafeNormal() * R, CityRadiusCm(Region) });
		FTownSite T;
		if (!Site(C.LocalCm, C.Seed, 1, CityRadiusCm(Region), FMath::Min(1.f, 0.5f + Region * 0.6f), true, T)) { continue; }
		Cities.Add(T);
	}
	// Then the towns, skipping any inside a city's ground.
	TArray<FPoint> Towns; WalkLevel(2, R, CentreLocalCm, ReachCm, Towns);
	Towns.Sort([](const FPoint& A, const FPoint& B) { return A.DistSq < B.DistSq; });
	for (const FTownSite& C : Cities) { if (C.LocalCm.SizeSquared() > 0.0 && FVector::DistSquared(C.LocalCm, CentreLocalCm) <= ReachCm * ReachCm && Out.Num() < MaxTowns) { Out.Add(C); } }
	for (const FPoint& Tp : Towns)
	{
		if (Out.Num() >= MaxTowns) { break; }
		const float Strength = RegionAt(Tp.LocalCm) * ClusterAt(Tp.LocalCm);
		if (Strength < 0.3f) { continue; }
		bool bInCity = false;
		const FVector OnGround = Tp.LocalCm.GetSafeNormal() * R;
		for (const FClaim& C : Claims)
		{
			if (FVector::DistSquared(C.LocalCm, OnGround) < FMath::Square(C.RadiusCm + TownRadiusCm(Strength) + 30000.0)) { bInCity = true; break; }
		}
		if (bInCity) { continue; }
		FTownSite T;
		if (!Site(Tp.LocalCm, Tp.Seed, 2, TownRadiusCm(Strength), Strength * 0.6f, false, T)) { continue; }
		// A town or a city moved to a cliff is somewhere else than its point: it keeps clear of the other's run along
		// its wall (300 m across it either way) or its streets.
		bool bClash = false;
		for (const FTownSite& C : Cities)
		{
			if ((T.bCliff || C.bCliff) && FVector::DistSquared(C.LocalCm, T.LocalCm) < FMath::Square(C.RadiusCm + T.RadiusCm + 30000.0)) { bClash = true; break; }
		}
		if (bClash) { continue; }
		Out.Add(T);
	}
	UE_LOG(LogTemp, Verbose, TEXT("EnumerateTowns: %d cities, %d sites within %.0f km (cliff %d; water %d, dry %d, high %d, steep %d)"), Cities.Num(), Out.Num(), ReachCm / 1e5, NCliff, NWater, NDry, NHigh, NSteep);
}

namespace
{
	/** The town's frame on the ground: up, and the grid's two axes at a bearing from the seed. */
	struct FTownFrame
	{
		FVector Up, GX, GY;
		explicit FTownFrame(const FTownSite& Town)
		{
			Up = Town.Dir;
			FVector East = FVector::CrossProduct(FVector::ZAxisVector, Up).GetSafeNormal();
			if (East.IsNearlyZero()) { East = FVector::XAxisVector; }
			const FVector North = FVector::CrossProduct(Up, East).GetSafeNormal();
			const float Angle = Hash01(Mix(Town.Seed, 11u)) * PI;
			GX = East * FMath::Cos(Angle) + North * FMath::Sin(Angle);
			GY = FVector::CrossProduct(Up, GX);
		}
	};

	/** Where the fire fell on a gone people's town, as the ground is told it too (Shaders/Streets.ush's SlonkBlast): cm in the town's plane. */
	struct FBlast
	{
		bool bHit = false;
		FVector2D Heart = FVector2D::ZeroVector;
		double RadiusCm = 1.0;
		explicit FBlast(const FTownSite& Town)
		{
			const double A = 2.0 * PI * Hash01(Mix(Town.Seed, 0xE1u));
			Heart = FVector2D(FMath::Cos(A), FMath::Sin(A)) * (Town.RadiusCm * (0.08 + 0.2 * Hash01(Mix(Town.Seed, 0xE2u))));
			RadiusCm = Town.RadiusCm * (0.13 + 0.12 * Hash01(Mix(Town.Seed, 0xE3u)));
			bHit = Town.bCity || Hash01(Mix(Town.Seed, 0xE4u)) < 0.5f;
		}
		double At(const FVector2D& C) const { return bHit ? (C - Heart).Size() / RadiusCm : 1.0e9; }
		/** The same of the nearest part of a footprint: about C, half its width HalfW along Way (a unit vector) and half its depth HalfD across it. */
		double AtNearest(const FVector2D& C, const FVector2D& Way, double HalfW, double HalfD) const
		{
			const FVector2D To = Heart - C;
			const FVector2D Off(FMath::Max(FMath::Abs(FVector2D::DotProduct(To, Way)) - HalfW, 0.0), FMath::Max(FMath::Abs(FVector2D::CrossProduct(Way, To)) - HalfD, 0.0));
			return bHit ? Off.Size() / RadiusCm : 1.0e9;
		}
	};

	/** A point of the ground (a unit direction) in a town's plane, cm from its site, as the ground measures it. */
	FVector2D InPlane(const FTownFrame& F, double R, const FVector& Dir)
	{
		const FVector Rel = (Dir - F.Up) * R;
		return FVector2D(FVector::DotProduct(Rel, F.GX), FVector::DotProduct(Rel, F.GY));
	}

	/**
	 * What a gone people's town comes to, from what it was when it stood: nothing on the glass, stumps and heaps about it with here and there a tower's frame, husks and
	 * bare frames leaning from it further out, and at the edge (and in a town no fire fell on, which burned all the same) most of
	 * what there was, its windows out. Nobody planted a tree since, nor lit a fire. Body: their size to ours, and their storeys'.
	 */
	void Burn(const FPlanetTerrainParams& P, const FTownSite& Town, double Body, TArray<FTownBuilding>* OutByKind)
	{
		using K = EBuildingKind;
		const FTownFrame F(Town);
		const FBlast Fire(Town);
		const double Tower = 22.0 * Body;
		TArray<FTownBuilding> Left[(int32)K::Count];
		for (int32 k = 0; k < (int32)K::Count; ++k)
		{
			const K Kind = (K)k;
			if (Kind == K::Tree || Kind == K::Fire) { OutByKind[k].Reset(); continue; }
			for (const FTownBuilding& B : OutByKind[k])
			{
				const FVector Up = B.GetLocation().GetSafeNormal();
				const FVector2D C = InPlane(F, P.RadiusCm, Up);
				const double Q = Fire.At(C);
				const FVector Size = B.GetScale3D();
				const FVector Along = B.GetRotation().GetAxisX();
				if (Fire.AtNearest(C, FVector2D(FVector::DotProduct(Along, F.GX), FVector::DotProduct(Along, F.GY)).GetSafeNormal(), 50.0 * Size.X, 50.0 * Size.Y) < 0.8) { continue; }
				// (A building's and its footing's number are one, and so are their footprints and what becomes of them.)
				const uint32 H = Mix((uint32)FMath::RoundToInt32(B.Seed * 65535.f), 0xB1u);
				auto Roll = [H](uint32 Salt) { return (double)Hash01(Mix(H, Salt)); };
				const double Fate = Roll(1u);
				if (Q < 1.05 && Fate > 0.25) { continue; }
				if (Kind == K::Footing || Kind == K::Pad) { Left[k].Add(B); continue; }
				const double Tall = Size.Z - B.SinkM;
				const bool bDugIn = Kind == K::Mound || Kind == K::Well || Kind == K::Lantern;
				// Its fate, and how much of its height is left.
				K To = Kind;
				double Share = 1.0;
				if (Q < 1.8)
				{
					// (A tower's frame may stand where its floors and walls went.)
					if (Tall > Tower && Roll(6u) < 0.6) { To = K::Frame; Share = 0.2 + 0.45 * Roll(2u); }
					else { To = Fate < 0.7 ? K::Stump : K::Rubble; Share = 0.12 + 0.2 * Roll(2u); }
				}
				else if (bDugIn) {}
				else if (Q < 3.0)
				{
					if (Fate < 0.25) { To = K::Rubble; }
					else if (Fate < 0.5 || Tall < 9.0 * Body) { To = K::Stump; Share = 0.3 + 0.3 * Roll(2u); }
					else { To = Tall > Tower && Fate < 0.8 ? K::Frame : K::Husk; Share = 0.5 + 0.4 * Roll(2u); }
				}
				else if (Fate < 0.12) { To = K::Rubble; }
				else if (Fate < 0.32) { To = K::Husk; Share = 0.65 + 0.3 * Roll(2u); }
				else if (Fate < 0.46 && Tall > Tower) { To = K::Frame; Share = 0.7 + 0.28 * Roll(2u); }
				// (A husk has five floors: what is left of a house has no room for them, and is its walls.)
				if (To == K::Husk && Tall * Share < 12.0 * Body) { To = K::Stump; }
				double W = Size.X, D = Size.Y, Hgt = Tall * Share;
				// (Nor a frame for its seven, under so much.)
				if (To == K::Frame) { Hgt = FMath::Max(Hgt, FMath::Min(Tall, 17.0 * Body)); }
				else if (To == K::Stump) { Hgt = FMath::Clamp(Hgt, 2.0 * Body, (5.0 + 9.0 * Roll(3u)) * Body); }
				else if (To == K::Rubble) { Hgt = FMath::Clamp(0.1 * Tall, 1.2 * Body, 9.0 * Body) * (0.7 + 0.6 * Roll(3u)); }
				// What stood on a round or a six-sided plan, or was wider above than below, leaves something square within it.
				if (To != Kind && (SlonkBuildings::Sides(Kind) != 4 || Kind == K::Round || Kind == K::Dome || Kind == K::Spire || Kind == K::Needle || (k >= (int32)K::Stack && k <= (int32)K::Stalk)))
				{
					W *= 0.7; D *= 0.7;
				}
				// It leans from the fire: the tall ones a few degrees, a heap or a stump not at all.
				FQuat Rot = B.GetRotation();
				if (To != Kind && Roll(4u) < 0.5) { Rot = FQuat(Up, PI) * Rot; }
				double Lean = To == K::Stump || To == K::Rubble || bDugIn || Q > 6.0 ? 0.0 : FMath::DegreesToRadians(7.0) * Roll(5u) * FMath::Clamp((6.0 - Q) / 4.0, 0.0, 1.0);
				// (No further over than leaves the middle of it above its own foot.)
				Lean = FMath::Min(Lean, 0.5 * FMath::Min(W, D) / FMath::Max(Hgt, 1.0));
				// (A heap lies on the ground, no deeper than its slope asks: a building's metre and a half would bury it.)
				double Sink = To == K::Rubble && B.SinkM > 1.4f ? B.SinkM - 1.3 : B.SinkM;
				FVector Ground = B.GetLocation() - Up * ((0.5 * Size.Z - B.SinkM) * 100.0);
				if (Lean > 0.002)
				{
					const FVector2D Way = (C - Fire.Heart).GetSafeNormal();
					const FVector Over = FVector::CrossProduct(Up, F.GX * Way.X + F.GY * Way.Y).GetSafeNormal();
					Rot = FQuat(Over, Lean) * Rot;
					// Its near side lifts as it goes over: so much the deeper.
					Sink += 0.5 * FMath::Sqrt(W * W + D * D) * FMath::Sin(Lean);
				}
				const FVector Axis = Rot.GetAxisZ();
				Left[(int32)To].Emplace(Rot, Ground + Axis * ((0.5 * (Hgt + Sink) - Sink) * 100.0), FVector(W, D, Hgt + Sink), (float)Sink, B.Seed);
			}
		}
		for (int32 k = 0; k < (int32)K::Count; ++k) { OutByKind[k] = MoveTemp(Left[k]); }
	}

	/**
	 * The two nearest settlement points of a level to a point on the sea-level sphere (Dir), as the terrain material
	 * finds them: among its cell and the 26 about it, only points within nine tenths of a cell of the
	 * surface (WalkLevel's, measured along the point's up), in the material's order. How many of the two it found.
	 */
	int32 NearestPoints(const FVector& Dir, double R, int32 Level, FVector& OutA, uint32& OutHA, FVector& OutB, uint32& OutHB)
	{
		const double Cell = LevelCm[Level];
		const FVector X = Dir * R;
		const FVector Q = X / Cell - FVector(0.5, 0.5, 0.5);
		const FVector Fl(FMath::Floor(Q.X), FMath::Floor(Q.Y), FMath::Floor(Q.Z));
		const FIntVector Base((int32)Fl.X - 1, (int32)Fl.Y - 1, (int32)Fl.Z - 1);
		double D1 = 1.0e30, D2 = 1.0e30;
		int32 N = 0;
		for (int32 i = 0; i < 27; ++i)
		{
			const FIntVector C = Base + FIntVector(i % 3, (i / 3) % 3, i / 9);
			const uint32 H = CellHash(C, LevelSalt(Level));
			if ((H >> 30) >= LevelKeep[Level]) { continue; }
			const FVector Pt = (FVector(C) + Jitter(H) + FVector(0.5, 0.5, 0.5)) * Cell;
			if (FMath::Abs(FVector::DotProduct(Pt - X, Dir)) > Cell * 0.9) { continue; }
			const double Dd = (FVector(C) + Jitter(H) - Q).SizeSquared();
			++N;
			if (Dd < D1) { OutB = OutA; OutHB = OutHA; D2 = D1; OutA = Pt; OutHA = H; D1 = Dd; }
			else if (Dd < D2) { OutB = Pt; OutHB = H; D2 = Dd; }
		}
		return FMath::Min(N, 2);
	}
	/** The present points of a level near the surface round a point on the sea-level sphere, as the material's search
	 *  takes them: its cell and the 26 about it, in its order, only points within nine tenths of a cell of the surface
	 *  along the point's up. Every point within a cell of it is among them (of those within a cell across the ground, all
	 *  but one in a hundred and fifty, off the surface as well). (Taken about the cell corner nearest it, a cell too far on
	 *  from the upper half of each, one in eight of those across the ground was missed, and its clearing ended in a
	 *  straight line.) */
	template <typename FVisit>
	void SurfacePointsAround(const FVector& Dir, double R, int32 Level, FVisit&& Visit)
	{
		const double Cell = LevelCm[Level];
		const FVector X = Dir * R;
		const FVector Q = X / Cell - FVector(0.5, 0.5, 0.5);
		const FVector Fl(FMath::Floor(Q.X), FMath::Floor(Q.Y), FMath::Floor(Q.Z));
		const FIntVector Base((int32)Fl.X - 1, (int32)Fl.Y - 1, (int32)Fl.Z - 1);
		for (int32 i = 0; i < 27; ++i)
		{
			const FIntVector C = Base + FIntVector(i % 3, (i / 3) % 3, i / 9);
			const uint32 H = CellHash(C, LevelSalt(Level));
			if ((H >> 30) >= LevelKeep[Level]) { continue; }
			const FVector Pt = (FVector(C) + Jitter(H) + FVector(0.5, 0.5, 0.5)) * Cell;
			if (FMath::Abs(FVector::DotProduct(Pt - X, Dir)) > Cell * 0.9) { continue; }
			Visit(Pt, H);
		}
	}
	/** Value noise on a lattice in a town's own frame, as the material's SlonkValue2: smooth, 0..1, a hash a corner. */
	double Value2(double Qx, double Qy, uint32 H)
	{
		const double Fx = FMath::Floor(Qx), Fy = FMath::Floor(Qy);
		double Ux = Qx - Fx, Uy = Qy - Fy;
		Ux = Ux * Ux * (3.0 - 2.0 * Ux); Uy = Uy * Uy * (3.0 - 2.0 * Uy);
		const int32 Ix = (int32)Fx, Iy = (int32)Fy;
		auto Corner = [H](int32 X, int32 Y) { return (double)Hash01(Mix(Mix(H, (uint32)X), (uint32)Y)); };
		return FMath::Lerp(FMath::Lerp(Corner(Ix, Iy), Corner(Ix + 1, Iy), Ux), FMath::Lerp(Corner(Ix, Iy + 1), Corner(Ix + 1, Iy + 1), Ux), Uy);
	}
	/** Parks and the ground not built on yet in a settlement of some size, at a point in its frame (cm from its heart
	 *  along its grid's axes), as the material's SlonkParkOf: patches a few hundred metres across where its people left
	 *  the forest standing, none at its very heart, few in the middle and more toward the edge; a village has none.
	 *  0 built on, 1 forest. */
	double ParkOf(double Lx, double Ly, double RadiusCm, uint32 H)
	{
		const double Size = FMath::SmoothStep(45000.0, 120000.0, RadiusCm);
		if (Size <= 0.0) { return 0.0; }
		const double D = FMath::Sqrt(Lx * Lx + Ly * Ly) / (RadiusCm * 1.05 + 2500.0);
		const double N = 0.65 * Value2(Lx / 30000.0, Ly / 30000.0, Mix(H, 61u)) + 0.35 * Value2(Lx / 12000.0, Ly / 12000.0, Mix(H, 62u));
		const double T = 0.66 + 0.3 * (1.0 - FMath::SmoothStep(0.0, 0.2, D)) - 0.28 * FMath::SmoothStep(0.55, 1.0, D);
		return Size * FMath::SmoothStep(T, T + 0.12, N);
	}
	/** A town's parks to its builders: whether a footprint (W along Facing, D across, centred at C in the town's frame)
	 *  keeps out of them with a margin (no corner, edge's middle or centre where a park is a third begun), so the trees
	 *  the scatter lets stand well inside a park (SlonkCities::ParkAt) never stand in a building. */
	struct FParks
	{
		double RadiusCm = 0.0;
		uint32 Seed = 0;
		bool bAny = false;
		explicit FParks(const FTownSite& Town) : RadiusCm(Town.RadiusCm), Seed(Town.Seed), bAny(!Town.bCliff && Town.RadiusCm > 45000.0) {}
		bool Clear(const FVector2D& C, const FVector2D& Facing, double W, double D) const
		{
			if (!bAny) { return true; }
			const FVector2D X = Facing.GetSafeNormal(), Y(-X.Y, X.X);
			for (int32 j = -1; j <= 1; ++j)
			for (int32 i = -1; i <= 1; ++i)
			{
				const FVector2D Q = C + X * (i * W * 0.5) + Y * (j * D * 0.5);
				if (ParkOf(Q.X, Q.Y, RadiusCm, Seed) > 0.3) { return false; }
			}
			return true;
		}
	};
	/** One settlement's clearing at a point (Rel: the point less the settlement's point; Up: the settlement's up), as the
	 *  material's SlonkClearingOf: its own ground out to its radius, then its fields, out to a forest's edge wandering
	 *  between 1.08 and 1.88 times that by a noise of its seed; never past CapCm (a cell of its level). Its parks and
	 *  unbuilt ground keep their forest about its heart, less toward its rim and none past it. */
	double ClearingOf(const FVector& Rel, const FVector& Up, double RadiusCm, uint32 H, double CapCm)
	{
		const FVector Rt = Rel - Up * FVector::DotProduct(Rel, Up);
		const double D = Rt.Size();
		const double Rb = RadiusCm * 1.05 + 2500.0;
		if (D >= FMath::Min(Rb * 1.9, CapCm)) { return 0.0; }
		FVector E = FVector::CrossProduct(FVector::ZAxisVector, Up);
		E = E.SizeSquared() > 1e-12 ? E.GetUnsafeNormal() : FVector::XAxisVector;
		const FVector N = FVector::CrossProduct(Up, E);
		// (The grid's axes, as the builder lays them: FTownFrame.)
		const float Angle = Hash01(Mix(H, 11u)) * PI;
		const FVector GX = E * FMath::Cos(Angle) + N * FMath::Sin(Angle), GY = FVector::CrossProduct(Up, GX);
		const double Lx = FVector::DotProduct(Rt, GX), Ly = FVector::DotProduct(Rt, GY);
		const double W = 0.7 * Value2(Lx / (1.3 * Rb), Ly / (1.3 * Rb), Mix(H, 51u)) + 0.3 * Value2(Lx / (0.4 * Rb), Ly / (0.4 * Rb), Mix(H, 52u));
		const double Edge = FMath::Min(Rb * (1.08 + 0.8 * FMath::Clamp((W - 0.2) / 0.6, 0.0, 1.0)), CapCm);
		const double Park = ParkOf(Lx, Ly, RadiusCm, H) * (1.0 - FMath::SmoothStep(0.55, 0.9, D / Rb));
		return (1.0 - FMath::SmoothStep(0.5 * (Rb + Edge), Edge, D)) * (1.0 - Park);
	}
	bool LikesCliffOf(const FCivilization& Civ, uint32 H) { return Hash01(Mix(H, 0xC1u)) < Civ.CliffAffinity; }
	bool KeptOf(const FCivilization& Civ, uint32 H) { return Hash01(Mix(H, 0xD5u)) <= Civ.Density; }

	/**
	 * What the terrain material paints a point (on the sea-level sphere) as, as it chooses (terrain_material.py's
	 * settlement block, mirrored): a city's ground, where the nearest cluster point has a city's weight and the point
	 * is within its radius (lived at or not: no road crosses it); else a town's, where the nearest town point has a
	 * town's weight, no city has claimed it and the point is within its radius; and the road between its two nearest
	 * town points. "Nearest" is the material's (NearestPoints); weights, radii and claims are taken
	 * at the points, as EnumerateTowns takes them, so the material's settlements are the ones built.
	 */
	struct FPaint
	{
		bool bSite = false, bCityGround = false, bKept = false;
		FTownSite Site;
		bool bRoad = false;
		FVector A = FVector::ZeroVector, B = FVector::ZeroVector;
		uint32 HA = 0, HB = 0;
		double RoadCutCm = 0.0;
		bool SameSite(const FPaint& O) const { return bSite == O.bSite && (!bSite || (Site.Seed == O.Site.Seed && Site.bCity == O.Site.bCity)); }
		bool SameRoad(const FPaint& O) const { return bRoad == O.bRoad && (!bRoad || ((HA == O.HA && HB == O.HB) || (HA == O.HB && HB == O.HA))); }
	};
	FPaint PaintAt(const FPlanetTerrainParams& P, const FCivilization& Civ, const FVector& Dir)
	{
		FPaint S;
		const double R = P.RadiusCm;
		const FVector X = Dir * R;
		FVector Cp = FVector::ZeroVector, Cq = FVector::ZeroVector; uint32 HC = 0, HCq = 0;
		const bool bHasC = NearestPoints(Dir, R, 1, Cp, HC, Cq, HCq) >= 1;
		const float RegionC = bHasC ? RegionAt(Cp) : 0.f;
		const bool bClaim = bHasC && RegionC >= 0.35f;
		const double CityR = SlonkCities::CityRadiusCm(RegionC);
		const FVector CpOn = Cp.GetSafeNormal() * R;
		if (bClaim && FVector::Dist(X, CpOn) < CityR * 1.05)
		{
			S.bSite = true; S.bCityGround = true; S.bKept = KeptOf(Civ, HC);
			S.Site.Seed = HC; S.Site.bCity = true; S.Site.Dir = Cp.GetSafeNormal(); S.Site.LocalCm = CpOn; S.Site.RadiusCm = CityR;
			return S;
		}
		// The two nearest town points, in the material's order.
		FVector A = FVector::ZeroVector, B = FVector::ZeroVector; uint32 HA = 0, HB = 0;
		const int32 NT = NearestPoints(Dir, R, 2, A, HA, B, HB);
		if (NT < 1) { return S; }
		// (A point too weak for a town as good as none: the road by it is cut as short as by the least.)
		const float WeightA = RegionAt(A) * ClusterAt(A), StrengthA = WeightA >= 0.3f ? WeightA : 0.f;
		const double TownR = SlonkCities::TownRadiusCm(StrengthA);
		const FVector AOn = A.GetSafeNormal() * R;
		const bool bClaimed = bClaim && FVector::Dist(AOn, CpOn) < CityR + TownR + 30000.0;
		if (StrengthA >= 0.3f && !bClaimed && FVector::Dist(X, AOn) < TownR * 1.05)
		{
			S.bSite = true; S.bKept = KeptOf(Civ, HA);
			S.Site.Seed = HA; S.Site.bCity = false; S.Site.Dir = A.GetSafeNormal(); S.Site.LocalCm = AOn; S.Site.RadiusCm = TownR;
		}
		const bool bGrid = Civ.Ways() == EWayStyle::Grid;
		if (NT >= 2 && KeptOf(Civ, HA) && KeptOf(Civ, HB) && RegionAt(X) * ClusterAt(X) > 0.08f && (bGrid || (!LikesCliffOf(Civ, HA) && !LikesCliffOf(Civ, HB))))
		{
			S.bRoad = true; S.A = A; S.B = B; S.HA = HA; S.HB = HB; S.RoadCutCm = TownR;
		}
		return S;
	}

	/** From a point to the edge of the road the material paints between a pair (FPaint's), cm, below 0 on it: straight
	 *  for a grid-building people, an S-curve for a grown one, winding for the early ages, out of the town at the end
	 *  nearest the point (short of that, the distance to where it begins: a bound everywhere). */
	double RoadCurveCm(const FVector& Dir, const FPaint& S, EWayStyle Style, double R)
	{
		const FVector X = Dir * R;
		const FVector Ap = (X - S.A) - Dir * FVector::DotProduct(X - S.A, Dir);
		const FVector Ab = (S.B - S.A) - Dir * FVector::DotProduct(S.B - S.A, Dir);
		const double L2 = FMath::Max(Ab.SizeSquared(), 1.0), L = FMath::Sqrt(L2);
		const double T = FMath::Clamp(FVector::DotProduct(Ap, Ab) / L2, 0.0, 1.0);
		const FVector Perp = FVector::CrossProduct(Dir, Ab).GetSafeNormal();
		const double Sgn = (Mix(S.HA ^ S.HB, 0x70u) & 1u) ? 1.0 : -1.0;
		const double St = FMath::Sin(2.0 * PI * T);
		double Off = 0.0, HW = 450.0;
		switch (Style)
		{
		case EWayStyle::Grown: Off = 0.12 * St; HW = 300.0; break;
		case EWayStyle::Paths: Off = 0.06 * St + 0.03 * FMath::Sin(6.0 * PI * T); HW = 75.0; break;
		case EWayStyle::Lanes: Off = 0.05 * St + 0.025 * FMath::Sin(4.0 * PI * T); HW = 200.0; break;
		default: break;
		}
		const double Alongs = FVector::DotProduct(Ap, Ab) / L, Lat = FVector::DotProduct(Ap, Perp);
		const double Curve = FVector2D(Alongs - T * L, Lat - Sgn * Off * L).Size() - HW;
		return T * L < S.RoadCutCm ? FMath::Max(Curve, S.RoadCutCm - T * L) : Curve;
	}

	struct FWays;
	double PaintedClearance(const FPlanetTerrainParams& P, const FCivilization& Civ, const FPaint& S, const FVector& Dir);

	/** How much faster than the distance any way's clearance can change (the grown ways' lobes and spirals, the roads'
	 *  curves): a clearance of C at a point puts the way at least C / WayLip from it. */
	constexpr double WayLip = 1.4;

	/**
	 * A town's ways, as the terrain material paints them (terrain_material.py's SlonkTownWays and SlonkRoad mirror
	 * this, number for number): a grown town's ring ways between its rings of pods and the spiral spokes out from its
	 * plaza; a village's lanes, or a hamlet's paths, wandering out from its heart; and the roads to the neighbouring
	 * settlements, out of the towns at their ends. A town's own ways are laid only where the material paints them:
	 * not at a point the people would sooner have built into a cliff (the material cannot tell whether they found
	 * one). A grid town's streets are the gaps between its lots, and it has none of these but the roads.
	 */
	struct FWays
	{
		const FPlanetTerrainParams& P;
		const FCivilization& Civ;
		EWayStyle Style;
		FTownFrame F;
		FVector Centre;
		bool bCity;
		double RadiusCm;
		bool bTownWays = false;
		uint32 Seed;
		// A grown town's: ring spacing, the lobes the rings wander by, the first ring of pods (inside it the plaza), the
		// last, the ways' half-width, and its spokes (how many, where, how they turn).
		double Ring = 1.0, Lobes = 0.0, K0 = 1.0, Rings = 1.0, GrownHW = 250.0, NS = 3.0, Phi0 = 0.0, Tw = 0.55;
		// A village's or a hamlet's: how far its lanes run, from how near its heart, how they wander, their half-width.
		double VR = 0.0, R0 = 0.0, LW = 0.0, Lam = 1.0, LaneHW = 0.0;
		int32 NL = 0;
		double LanePhi[5] = {}, LanePsi[5] = {};

		FWays(const FPlanetTerrainParams& InP, const FCivilization& InCiv, const FTownSite& Town)
			: P(InP), Civ(InCiv), Style(InCiv.Ways()), F(Town), Centre(Town.LocalCm), bCity(Town.bCity), RadiusCm(Town.RadiusCm), Seed(Town.Seed)
		{
			const uint32 S = Town.Seed;
			bTownWays = Style != EWayStyle::Grid && !Town.bCliff && !LikesCliff(S);
			if (Style == EWayStyle::Grown)
			{
				Ring = 3200.0 + 1200.0 * Hash01(Mix(S, 17u));
				Lobes = Hash01(Mix(S, 0x50u)) * 2.0 * PI;
				K0 = bCity ? 2.0 : 1.0;
				Rings = FMath::Max(K0, FMath::FloorToDouble(RadiusCm / Ring));
				GrownHW = bCity ? 350.0 : 250.0;
				NS = 3.0 + (double)(Mix(S, 0x52u) % 3u);
				Phi0 = Hash01(Mix(S, 0x53u)) * 2.0 * PI;
				Tw = Hash01(Mix(S, 0x54u)) < 0.5f ? -0.55 : 0.55;
			}
			else if (Style == EWayStyle::Lanes || Style == EWayStyle::Paths)
			{
				const bool bStone = Style == EWayStyle::Paths;
				VR = FMath::Min(RadiusCm, bStone ? 18000.0 : 40000.0);
				R0 = bStone ? 500.0 : 1200.0;
				NL = bStone ? 2 + (int32)(Mix(S, 0x60u) % 2u) : 3 + (int32)(Mix(S, 0x60u) % 3u);
				const double P0 = Hash01(Mix(S, 0x61u)) * 2.0 * PI;
				LW = bStone ? 300.0 : 600.0; Lam = bStone ? 1800.0 : 2600.0; LaneHW = bStone ? 75.0 : 175.0;
				for (int32 l = 0; l < NL; ++l)
				{
					const uint32 Hl = Mix(S, 0x62u + (uint32)l);
					LanePhi[l] = P0 + 2.0 * PI * l / NL + (Hash01(Hl) - 0.5) * 1.8849556 / NL;
					LanePsi[l] = Hash01(Mix(Hl, 5u)) * 2.0 * PI;
				}
			}
		}
		bool LikesCliff(uint32 H) const { return LikesCliffOf(Civ, H); }
		/** A point's place in the town's plane (cm along its frame's axes), and back. */
		FVector2D Planar(const FVector& Dir) const { const FVector Off = Dir * P.RadiusCm - Centre; return FVector2D(FVector::DotProduct(Off, F.GX), FVector::DotProduct(Off, F.GY)); }
		FVector DirOf(const FVector2D& XY) const { return (Centre + F.GX * XY.X + F.GY * XY.Y).GetSafeNormal(); }
		/** A grown town's plaza, inside its first ring way, is clear of the ways to this radius however its lobes turn. */
		double PlazaCm() const { return (K0 - 0.5) * Ring * 0.82 - GrownHW; }

		/**
		 * From a point of the town's plane to the edge of its nearest own way, cm (below 0 on it): within a factor of
		 * WayLip of the distance, and never more than it, so a value is a bound everywhere (a plaza's, a hamlet's heart,
		 * the country beyond its last way or a lane's far side included, where the material paints nothing).
		 */
		double TownClearance(const FVector2D& XY) const
		{
			if (!bTownWays) { return 1.0e9; }
			const double R = XY.Size(), A = FMath::Atan2(XY.Y, XY.X);
			if (Style == EWayStyle::Grown)
			{
				// Ring ways halfway between the rings of pods (the same lobed shape scaled ring by ring), and spokes that
				// turn as they go, at a fixed angle to the radius (logarithmic spirals) between the first ring way and the
				// last: inside the plaza and beyond the last, the nearest way is that ring way.
				const double W = 1.0 + 0.18 * FMath::Sin(3.0 * A + Lobes);
				const double Rho = R / (Ring * W);
				const double Inner = K0 - 0.5;
				const double Kk = FMath::Clamp(FMath::RoundToDouble(Rho - 0.5), K0 - 1.0, Rings);
				const double RingClr = FMath::Abs(Rho - (Kk + 0.5)) * Ring * W - GrownHW;
				if (Rho < Inner || Rho > Rings + 0.5) { return RingClr; }
				const double Sector = 2.0 * PI / NS;
				const double D0 = A - Phi0 - Tw * FMath::Loge(Rho / Inner);
				const double Dl = D0 - Sector * FMath::RoundToDouble(D0 / Sector);
				return FMath::Min(RingClr, R * FMath::Abs(Dl) / FMath::Sqrt(1.0 + Tw * Tw) - GrownHW);
			}
			// Lanes out from the heart, each wandering to either side of its line (straight at first). Inside the heart
			// and beyond the village none: the nearest is where one starts or ends; on a lane's far side, the heart.
			if (R < R0) { return R0 - R; }
			if (R > VR) { return R - VR; }
			const double Ramp = FMath::SmoothStep(0.0, 3000.0, R);
			double Best = 1.0e9;
			for (int32 l = 0; l < NL; ++l)
			{
				double Da = A - LanePhi[l];
				Da -= 2.0 * PI * FMath::RoundToDouble(Da / (2.0 * PI));
				if (FMath::Abs(Da) > 0.5 * PI) { Best = FMath::Min(Best, FMath::Max(R0, R - LW) - LaneHW); continue; }
				const double Lat = LW * FMath::Sin(R / Lam + LanePsi[l]) * Ramp;
				Best = FMath::Min(Best, FMath::Abs(R * FMath::Sin(Da) - Lat) - LaneHW);
			}
			return Best;
		}

		/** A village's nearest lane at a point of its plane: how far (as TownClearance), and the way out from it to the
		 *  point. False away from the lanes. */
		bool NearestLane(const FVector2D& XY, double& OutClearance, FVector2D& OutAway) const
		{
			if (!bTownWays || (Style != EWayStyle::Lanes && Style != EWayStyle::Paths)) { return false; }
			const double R = XY.Size(), A = FMath::Atan2(XY.Y, XY.X);
			if (R < R0 || R > VR) { return false; }
			const double Ramp = FMath::SmoothStep(0.0, 3000.0, R);
			const double U = FMath::Clamp(R / 3000.0, 0.0, 1.0), DRamp = 6.0 * U * (1.0 - U) / 3000.0;
			OutClearance = 1.0e9;
			for (int32 l = 0; l < NL; ++l)
			{
				double Da = A - LanePhi[l];
				Da -= 2.0 * PI * FMath::RoundToDouble(Da / (2.0 * PI));
				if (FMath::Abs(Da) > 0.5 * PI) { continue; }
				const double Lat = LW * FMath::Sin(R / Lam + LanePsi[l]) * Ramp;
				const double Side = R * FMath::Sin(Da) - Lat;
				if (FMath::Abs(Side) - LaneHW >= OutClearance) { continue; }
				OutClearance = FMath::Abs(Side) - LaneHW;
				// The lane runs out along its own line (not the point's bearing), turned by its wander's slope (the ramp's
				// included); out from it is square to that, on the point's side.
				const FVector2D Along2(FMath::Cos(LanePhi[l]), FMath::Sin(LanePhi[l])), Across2(-Along2.Y, Along2.X);
				const double Slope = LW * (FMath::Cos(R / Lam + LanePsi[l]) / Lam * Ramp + FMath::Sin(R / Lam + LanePsi[l]) * DRamp);
				const FVector2D T = (Along2 + Across2 * Slope).GetSafeNormal();
				OutAway = FVector2D(-T.Y, T.X) * (Side >= 0.0 ? 1.0 : -1.0);
			}
			return OutClearance < 1.0e8;
		}

		/**
		 * Whether a footprint in the town's plane (its centre, its X axis, W along it and D across) keeps Margin clear of
		 * every way the material paints over it: this town's own, another settlement's where the material gives the
		 * ground to that one, and the roads. Where the material paints the same settlement and the same road at its
		 * centre and corners, the clearance there is one smooth bound and the centre's settles it when it is far enough
		 * (WayLip); otherwise, or near, every 1.5 m over it, so with a 1.5 m margin no part of it is on a way.
		 */
		bool Clear(const FVector2D& C, const FVector2D& X, double W, double D, double Margin = 150.0) const
		{
			const FVector2D Xn = X.GetSafeNormal(), Yn(-Xn.Y, Xn.X);
			const int32 Nx = FMath::Max(1, FMath::CeilToInt(W / 150.0)), Ny = FMath::Max(1, FMath::CeilToInt(D / 150.0));
			auto At = [&](int32 i, int32 j) { return DirOf(C + Xn * ((i / (double)Nx - 0.5) * W) + Yn * ((j / (double)Ny - 0.5) * D)); };
			const FPaint P0 = PaintAt(P, Civ, DirOf(C));
			bool bSame = true;
			// A city's own ground is a disc round its point with no road on it: corners inside it need no asking.
			const bool bOwnCity = P0.bCityGround && bCity && P0.Site.Seed == Seed;
			for (const FIntPoint Cn : { FIntPoint(0, 0), FIntPoint(Nx, 0), FIntPoint(0, Ny), FIntPoint(Nx, Ny) })
			{
				if (bOwnCity && FVector::Dist(At(Cn.X, Cn.Y) * P.RadiusCm, Centre) < RadiusCm * 1.05 - 100.0) { continue; }
				const FPaint Pc = PaintAt(P, Civ, At(Cn.X, Cn.Y));
				bSame = bSame && Pc.SameSite(P0) && Pc.SameRoad(P0);
			}
			if (bSame)
			{
				// One settlement's ways and one road over all of it: their clearance, the settlement's ways built once.
				TOptional<FWays> Site;
				if (P0.bSite && P0.bKept && Style != EWayStyle::Grid) { Site.Emplace(P, Civ, P0.Site); }
				auto Clr = [&](const FVector& Dq)
				{
					double Cq = Site.IsSet() ? Site->TownClearance(Site->Planar(Dq)) : 1.0e9;
					if (P0.bRoad) { Cq = FMath::Min(Cq, RoadCurveCm(Dq, P0, Style, P.RadiusCm)); }
					return Cq;
				};
				if (Clr(DirOf(C)) >= WayLip * HalfDiag(W, D) + Margin) { return true; }
				for (int32 i = 0; i <= Nx; ++i) { for (int32 j = 0; j <= Ny; ++j) { if (Clr(At(i, j)) < Margin) { return false; } } }
				return true;
			}
			for (int32 i = 0; i <= Nx; ++i)
			{
				for (int32 j = 0; j <= Ny; ++j)
				{
					const FVector Dq = At(i, j);
					if (PaintedClearance(P, Civ, PaintAt(P, Civ, Dq), Dq) < Margin) { return false; }
				}
			}
			return true;
		}
	};

	double PaintedClearance(const FPlanetTerrainParams& P, const FCivilization& Civ, const FPaint& S, const FVector& Dir)
	{
		double C = 1.0e9;
		if (S.bSite && S.bKept && Civ.Ways() != EWayStyle::Grid)
		{
			const FWays W(P, Civ, S.Site);
			C = W.TownClearance(W.Planar(Dir));
		}
		if (S.bRoad) { C = FMath::Min(C, RoadCurveCm(Dir, S, Civ.Ways(), P.RadiusCm)); }
		return C;
	}

	/**
	 * The plan of a grid town, as the terrain material paves it (Shaders/Streets.ush, number for number): lots of a pitch each
	 * way, two by two in blocks. Every fifth column and seventh row of lots is an avenue, the town's heart where the first two
	 * cross, and a street runs midway between one avenue and the next (between the second and third column from it, and the
	 * second and third row; the third and fourth row stand back to back). So every lot is at a corner, a street or an avenue
	 * along one side of it and one of its ends.
	 */
	struct FGridPlan
	{
		/** From a street's middle, and from an avenue's edge (half a pitch from its own middle), to where the lots begin, cm. */
		static constexpr double StreetHalfCm = 650.0, AvenueEdgeCm = 300.0;
		/** What two lots back to back keep from the line between them. */
		static constexpr double BackCm = 100.0;
		double Pitch;
		explicit FGridPlan(uint32 Seed) : Pitch(3600.0 + 1400.0 * Hash01(Mix(Seed, 17u))) {}		// 36 to 50 m lots
		struct FLot
		{
			/** The lot in the town's plane, cm. */
			FVector2D Min, Max;
			/** Which end of it, along the plane's X and its Y, is on a street: -1 or 1. */
			double StreetX, StreetY;
		};
		/** A lot's ground, or false where its column or its row is an avenue. */
		bool Lot(int32 Gx, int32 Gy, FLot& Out) const
		{
			const int32 Cx = ((Gx % 5) + 5) % 5, Cy = ((Gy % 7) + 7) % 7;
			if (Cx == 0 || Cy == 0) { return false; }
			// (The columns 1 2 | 3 4 and the rows 1 2 | 3 4 | 5 6 between avenues: an odd one has its street before it.)
			const double X0 = Cx == 1 ? AvenueEdgeCm : (Cx == 3 ? StreetHalfCm : BackCm), X1 = Cx == 4 ? AvenueEdgeCm : (Cx == 2 ? StreetHalfCm : BackCm);
			const double Y0 = Cy == 1 ? AvenueEdgeCm : (Cy % 2 == 1 ? StreetHalfCm : BackCm), Y1 = Cy == 6 ? AvenueEdgeCm : (Cy % 2 == 0 ? StreetHalfCm : BackCm);
			Out.Min = FVector2D((Gx - 0.5) * Pitch + X0, (Gy - 0.5) * Pitch + Y0);
			Out.Max = FVector2D((Gx + 0.5) * Pitch - X1, (Gy + 0.5) * Pitch - Y1);
			Out.StreetX = Cx % 2 == 1 ? -1.0 : 1.0;
			Out.StreetY = Cy % 2 == 1 ? -1.0 : 1.0;
			return true;
		}
		/** How far along an avenue's middle a place V is from the middle of the nearest street that crosses it, or of the nearest avenue
		 *  less an avenue's half; those that cross it have Lots lots from one avenue to the next. */
		double StreetAcrossCm(double V, double Lots) const
		{
			const double Turn = Lots * Pitch, A = FMath::Abs(V - Turn * FMath::RoundToDouble(V / Turn));
			return FMath::Min(A - 0.5 * Pitch, FMath::Abs(A - 2.5 * Pitch));
		}
		/** How far a place in the town's plane is off its streets and avenues, their pavements with them, cm: under 0 on one. */
		double OffStreetCm(double X, double Y) const { const FVector2D Off = OffStreetsCm(X, Y); return FMath::Min(Off.X, Off.Y); }
		/** The same of those that run each way. */
		FVector2D OffStreetsCm(double X, double Y) const
		{
			const auto Off = [this](double V, double Lots)
			{
				const double Turn = Lots * Pitch, A = FMath::Abs(V - Turn * FMath::RoundToDouble(V / Turn));
				return FMath::Min(A - (0.5 * Pitch + AvenueEdgeCm), FMath::Abs(A - 2.5 * Pitch) - StreetHalfCm);
			};
			// (Seven rows to an avenue leave its third and fourth back to back: its streets run by the second and third, and the
			// fourth and fifth, each two and a half from the avenue its side.)
			return FVector2D(Off(X, 5.0), Off(Y, 7.0));
		}
	};

	/** What a plan's OffStreetCm says just inside a park: less than anywhere in a street. */
	constexpr double ParkCm = -1000.0;

	/**
	 * The plan of a honeycomb town (ETownFigure::Hex; Streets.ush, number for number): six-sided blocks, two of their sides along the
	 * plane's X, a street along each. One block in seven is a park, so that every other has one park beside it, and the town's heart
	 * is the first of them.
	 */
	struct FHexPlan
	{
		/** Half the way from one block's middle to the next's, and the block's own from its middle to its sides. */
		double Half, Side;
		explicit FHexPlan(uint32 Seed) : Half(1.15 * FGridPlan(Seed).Pitch), Side(Half - FGridPlan::StreetHalfCm) {}
		static bool IsPark(int32 A, int32 B) { return (((A + 3 * B) % 7) + 7) % 7 == 0; }
		FVector2D Middle(int32 A, int32 B) const { return FVector2D(1.5 * 1.1547005 * Half * A, 2.0 * Half * (B + 0.5 * A)); }
		/** The block a place is in. */
		FIntPoint BlockAt(const FVector2D& L) const
		{
			const double Rx = 3.0 * 1.1547005 * Half, Ry = 2.0 * Half;
			const FVector2D C1(Rx * FMath::RoundToDouble(L.X / Rx), Ry * FMath::RoundToDouble(L.Y / Ry));
			const FVector2D C2(0.5 * Rx + Rx * FMath::RoundToDouble((L.X - 0.5 * Rx) / Rx), Half + Ry * FMath::RoundToDouble((L.Y - Half) / Ry));
			const FVector2D C = (L - C1).SizeSquared() <= (L - C2).SizeSquared() ? C1 : C2;
			const int32 A = FMath::RoundToInt32(C.X / (0.5 * Rx));
			return FIntPoint(A, FMath::RoundToInt32(C.Y / Ry - 0.5 * A));
		}
		/** How far off its streets, their pavements with them, a place is, cm; under 0 on one. In a park, as far again under -10 m. */
		double OffStreetCm(const FVector2D& L) const
		{
			const FIntPoint G = BlockAt(L);
			const FVector2D D = L - Middle(G.X, G.Y);
			const double Out = FMath::Max3(FMath::Abs(D.Y), FMath::Abs(0.8660254 * D.X + 0.5 * D.Y), FMath::Abs(0.8660254 * D.X - 0.5 * D.Y));
			return Side < Out || !IsPark(G.X, G.Y) ? Side - Out : ParkCm - (Side - Out);
		}
	};

	/**
	 * The plan of a town in rings (ETownFigure::Rings; Streets.ush, number for number): a street round the heart at every Step, and
	 * from one to the next as many streets out from it as keep the blocks between them of a size. Inside the first is the heart's
	 * own square, and every fourth ring of blocks is a park.
	 */
	struct FRingPlan
	{
		double Step;
		explicit FRingPlan(uint32 Seed) : Step(2.0 * FGridPlan(Seed).Pitch) {}
		static bool IsPark(int32 K) { return K < 1 || K % 4 == 3; }
		/** How many streets run out from the ring street K to the next. */
		static int32 Spokes(int32 K) { return 6 << FMath::Min((int32)FMath::FloorLog2((uint32)FMath::Max(K, 1)), 4); }
		/** The same of a place as FHexPlan's. */
		double OffStreetCm(const FVector2D& L) const
		{
			const double Rl = L.Size();
			const int32 K = FMath::FloorToInt32(Rl / Step);
			const double Ring = FMath::Abs(Rl - Step * FMath::Max(1.0, FMath::RoundToDouble(Rl / Step)));
			if (K < 1) { return Ring < FGridPlan::StreetHalfCm ? Ring - FGridPlan::StreetHalfCm : ParkCm - (Ring - FGridPlan::StreetHalfCm); }
			const double Sector = 2.0 * PI / Spokes(K), A = FMath::Atan2(L.Y, L.X);
			const double Off = FMath::Min(Ring, Rl * FMath::Abs(FMath::Sin(A - Sector * FMath::RoundToDouble(A / Sector)))) - FGridPlan::StreetHalfCm;
			return Off < 0.0 || !IsPark(K) ? Off : ParkCm - Off;
		}
	};

	/** A piece of a town's ground to build on, in the town's plane, cm. */
	struct FCityLot
	{
		/** Its middle, the way out of it to its street, the way along that street, and the way to another, at its end, where it has one. */
		FVector2D Mid, Front, Along, Other = FVector2D::ZeroVector;
		/** How long it is along its street and how deep it runs in from it. Of a whole six-sided block, from its middle to its sides. */
		double Wide = 0.0, Deep = 0.0;
		uint32 H = 0;
		bool bBlock = false;
		/** The highest that may stand on it. */
		double MostCm = 1.0e9;
	};

	/** A honeycomb town's lots: a whole block to a tall building (or to what is dug in or hung, which want the room), six along its
	 *  sides elsewhere, each on the street it faces. HighAt says how high it builds at a place. */
	void HexLots(const FHexPlan& Comb, const FTownSite& Town, const FCivilization& Civ, double TownCm, TFunctionRef<double(const FVector2D&, uint32, double&)> HighAt, TArray<FCityLot>& Out)
	{
		const int32 Reach = FMath::CeilToInt32(TownCm / (1.5 * Comb.Half)) + 1;
		const double Side = Comb.Side - 60.0;
		for (int32 a = -Reach; a <= Reach; ++a) for (int32 b = -Reach; b <= Reach; ++b)
		{
			const FVector2D C = Comb.Middle(a, b);
			if (FHexPlan::IsPark(a, b) || C.SizeSquared() > TownCm * TownCm) { continue; }
			const uint32 H = Mix(Town.Seed, (uint32)(a + 4096) * 65537u + (uint32)(b + 4096));
			auto Facing = [](int32 s) { const double A = (s + 0.5) * PI / 3.0; return FVector2D(FMath::Cos(A), FMath::Sin(A)); };
			double Core = 0.0;
			const double Hgt = HighAt(C, H, Core);
			if (Hgt >= 2400.0 || (Hgt >= 1100.0 && (Civ.Massing != EMassing::Plain || Hash01(Mix(H, 22u)) < 0.45f)))
			{
				FCityLot& L = Out.AddDefaulted_GetRef();
				L.Mid = C; L.Front = Facing((int32)(Mix(H, 21u) % 6u)); L.Along = FVector2D(-L.Front.Y, L.Front.X); L.Wide = L.Deep = Side; L.H = H; L.bBlock = true;
				continue;
			}
			// Along a side as far as the next side's leave room for at the back, and a gap between them (FLots keeps 150 cm).
			const double Deep = 0.44 * Side, Wide = 1.1547005 * (Side - Deep) - 220.0;
			for (int32 s = 0; s < 6; ++s)
			{
				FCityLot& L = Out.AddDefaulted_GetRef();
				L.Front = Facing(s); L.Along = FVector2D(-L.Front.Y, L.Front.X); L.Mid = C + L.Front * (Side - 0.5 * Deep);
				L.Wide = Wide; L.Deep = Deep; L.H = Mix(H, 0x30u + (uint32)s); L.MostCm = 2.2 * Deep;
			}
		}
		Out.Sort([](const FCityLot& A, const FCityLot& B) { const double Da = A.Mid.SizeSquared(), Db = B.Mid.SizeSquared(); return Da != Db ? Da < Db : A.H < B.H; });
	}

	/** The lots of a town in rings: two deep between one ring street and the next, those of the inner row facing the heart. */
	void RingLots(const FRingPlan& Round, double Pitch, const FTownSite& Town, double TownCm, TArray<FCityLot>& Out)
	{
		const double Street = FGridPlan::StreetHalfCm + 30.0;
		for (int32 k = 1; k * Round.Step < TownCm; ++k)
		{
			if (FRingPlan::IsPark(k)) { continue; }
			const double R0 = k * Round.Step + Street, R1 = (k + 1) * Round.Step - Street, Rb = (k + 0.5) * Round.Step;
			const int32 Num = FRingPlan::Spokes(k);
			for (int32 Row = 0; Row < 2; ++Row)
			{
				// What the streets either side leave of the sector, by its narrowest.
				const double Least = Row == 0 ? R0 : Rb + FGridPlan::BackCm, Off = FMath::Asin(Street / Least), Arc = 2.0 * PI / Num - 2.0 * Off;
				const int32 N = FMath::Max(1, FMath::RoundToInt32(Arc * (Row == 0 ? 0.5 * (R0 + Rb) : 0.5 * (Rb + R1)) / Pitch));
				const double Half = Least * FMath::Tan(0.5 * Arc / N) - 80.0;
				if (Half < 500.0) { continue; }
				// Its front square to the way out from the heart: its corners within the ring streets, before and behind.
				const double In = Row == 0 ? R0 : Least, OutR = Row == 0 ? Rb - FGridPlan::BackCm : R1;
				const double Deep = FMath::Sqrt(OutR * OutR - Half * Half) - In;
				if (Deep < 800.0) { continue; }
				for (int32 n = 0; n < Num * N; ++n)
				{
					const double A = 2.0 * PI * (n / N) / Num + Off + Arc * (n % N + 0.5) / N;
					const FVector2D Way(FMath::Cos(A), FMath::Sin(A));
					FCityLot& L = Out.AddDefaulted_GetRef();
					L.Front = Row == 0 ? -Way : Way; L.Along = FVector2D(-L.Front.Y, L.Front.X); L.Mid = Way * (In + 0.5 * Deep);
					L.Wide = 2.0 * Half; L.Deep = Deep; L.H = Mix(Town.Seed, (uint32)(2 * k + Row) * 7919u + (uint32)n);
				}
			}
		}
		Out.Sort([](const FCityLot& A, const FCityLot& B) { const double Da = A.Mid.SizeSquared(), Db = B.Mid.SizeSquared(); return Da != Db ? Da < Db : A.H < B.H; });
	}

	/** What a people of a massing of its own puts on a lot Hgt high (EMassing), or any people on a six-sided block to itself. Build
	 *  is the town's: a kind, where its middle is, its front, how wide, deep and high it is. */
	void BuildStrange(const FCivilization& Civ, const FCityLot& L, double Hgt, TFunctionRef<bool(EBuildingKind, const FVector2D&, const FVector2D&, double, double, double)> Build)
	{
		using K = EBuildingKind;
		const uint32 H = L.H;
		auto Roll = [H](uint32 Salt) { return (double)Hash01(Mix(H, Salt)); };
		const double Pick = Roll(19u);
		// The greatest square, round and rectangle the lot holds; on a six-sided block, within its sides.
		const double S = L.bBlock ? 1.44 * L.Deep : FMath::Min(L.Wide, L.Deep), Sr = L.bBlock ? 1.98 * L.Deep : S;
		const double Wide = L.bBlock ? S : L.Wide, Deep = L.bBlock ? S : L.Deep;
		if (Civ.Massing == EMassing::Plain)
		{
			const bool bTower = Hgt >= 4000.0 && Pick < 0.7;
			const double Share = Hgt >= 4000.0 && !bTower ? 0.62 : 1.0;
			Build(bTower ? K::HexTower : K::HexBlock, L.Mid, L.Front, 2.0 * 1.1547005 * L.Deep * Share, 2.0 * L.Deep * Share, Hgt);
			return;
		}
		// Small ones: two along the street and, where the lot is deep enough, one behind them.
		auto Few = [&](K Kind, double Least, double More, double Flat, double Low, double Rise)
		{
			for (int32 k = 0; k < 3; ++k)
			{
				auto Of = [H, k](uint32 Salt) { return (double)Hash01(Mix(Mix(H, 0x90u + (uint32)k), Salt)); };
				if (Of(1u) < 0.14) { continue; }
				const double W = FMath::Min(Least + More * Of(3u), 0.5 * Wide - 200.0), D = W * Flat, Up = Low + Rise * Of(5u);
				const double Back = k < 2 ? 250.0 + 250.0 * Of(7u) : Deep - D - 150.0;
				if (k == 2 && Deep < 2.0 * D + 900.0) { continue; }
				const double U = k < 2 ? (k == 0 ? -0.25 : 0.25) * Wide + 120.0 * (Of(6u) - 0.5) : 0.4 * Wide * (Of(6u) - 0.5);
				Build(Kind, L.Mid + L.Front * (0.5 * Deep - Back - 0.5 * D) + L.Along * U, L.Front, W, D, Up);
			}
		};
		const bool bLow = Hgt < 1100.0 && !L.bBlock, bTall = Hgt >= 4000.0;
		switch (Civ.Massing)
		{
		case EMassing::Stacked:
			if (bLow) { Few(K::Perch, 1000.0, 450.0, 0.92, 720.0, 200.0); }
			else if (!bTall)
			{
				if (Pick < 0.55) { Build(K::Stack, L.Mid, L.Front, Wide, Deep, FMath::Max3(Hgt, 1900.0, 0.45 * S)); }
				else if (Pick < 0.75) { Build(K::Flare, L.Mid, L.Front, S * 0.95, S * 0.85, FMath::Max3(Hgt, 1600.0, 0.55 * S)); }
				else { Build(K::Discs, L.Mid, L.Front, Sr * 0.9, Sr * 0.9, FMath::Max3(Hgt, 3000.0, 0.7 * Sr)); }
			}
			else if (Pick < 0.4) { Build(K::Stack, L.Mid, L.Front, S, S, Hgt); }
			else if (Pick < 0.75) { const double Across = FMath::Min(Sr, FMath::Max(2800.0, 0.6 * Hgt)); Build(K::Discs, L.Mid, L.Front, Across, Across, Hgt); }
			else { const double Across = FMath::Min(S, FMath::Max(2600.0, 0.55 * Hgt)); Build(K::Flare, L.Mid, L.Front, Across, Across * 0.9, Hgt); }
			return;
		case EMassing::Hanging:
			if (bLow) { Few(K::Stalk, 1050.0, 350.0, 1.0, 1250.0, 500.0); }
			else if (!bTall)
			{
				if (Pick < 0.66) { Build(K::Gantry, L.Mid, L.Front, Wide, 0.85 * Deep, FMath::Max3(1.2 * Hgt, 2800.0, 0.75 * Wide)); }
				else { Build(K::Stalk, L.Mid, L.Front, 0.8 * S, 0.8 * S, FMath::Max3(1.2 * Hgt, 2200.0, 1.1 * S)); }
			}
			else if (Pick < 0.7) { Build(K::Gantry, L.Mid, L.Front, S, 0.85 * S, 1.1 * Hgt); }
			else if (Pick < 0.86) { Build(K::Stalk, L.Mid, L.Front, FMath::Min(S, 3600.0), FMath::Min(S, 3600.0), 1.2 * Hgt); }
			else { Build(K::Needle, L.Mid, L.Front, FMath::Min(S, 2600.0), FMath::Min(S, 2600.0), FMath::Max(Hgt * 1.3, 9000.0)); }
			return;
		default:
			// Dug in: nothing of it rises far over the ground but the lanterns that light what lies under them.
			if (bLow) { Few(K::Mound, 1350.0, 450.0, 0.95, 460.0, 120.0); }
			else if (!bTall)
			{
				if (Pick < 0.5) { Build(K::Well, L.Mid, L.Front, Sr, Sr, 850.0 + 500.0 * Roll(8u)); }
				else if (Pick < 0.82) { Build(K::Mound, L.Mid, L.Front, Sr, 0.95 * Sr, FMath::Clamp(0.26 * Sr, 750.0, 1500.0)); }
				else { Build(K::Lantern, L.Mid, L.Front, Sr, Sr, FMath::Max(1.1 * Hgt, 0.7 * Sr)); }
			}
			else if (Pick < 0.75) { Build(K::Lantern, L.Mid, L.Front, Sr, Sr, FMath::Clamp(0.65 * Hgt, 3000.0, 11000.0)); }
			else { Build(K::Well, L.Mid, L.Front, Sr, Sr, 1200.0 + 600.0 * Roll(8u)); }
			return;
		}
	}

	/** The grid towns of the industrial, modern and starfaring built peoples: blocks between streets, as the terrain
	 *  material paves them (FGridPlan). */
	void BuildGridTown(const FPlanetTerrainParams& P, const FCivilization& Civ, const FTownSite& Town, TArray<FTownBuilding>* OutByKind, int32 MaxBuildings, int32 MaxTrees)
	{
		using K = EBuildingKind;
		const double R = P.RadiusCm;
		const FTownFrame F(Town);
		const FOwnGround Own(P, Town);
		FLots Lots;
		// Keeps off the ways the terrain paints over its ground, and out of its parks.
		const FWays Ways(P, Civ, Town);
		const FParks Parks(Town);
		const FGridPlan Plan(Town.Seed);
		const double Pitch = Plan.Pitch;
		// A people greater than us have our city magnified, as the ground under it is (Streets.ush): all that follows is of our size,
		// a town of so many of our lots across, and each thing is made theirs as it is put on the ground.
		const double Body = SlonkCities::PlanScale(Civ), TownCm = Town.RadiusCm / Body;
		const int32 Half = FMath::CeilToInt(TownCm / Pitch);
		const bool bIndustrial = Civ.Age == ETechAge::Industrial, bStarfaring = Civ.Age == ETechAge::Starfaring;
		int32 Count = 0;
		// The figure of its streets.
		const FHexPlan Comb(Town.Seed);
		const FRingPlan Round(Town.Seed);
		const bool bHex = Civ.Figure == ETownFigure::Hex, bRings = Civ.Figure == ETownFigure::Rings, bSquare = !bHex && !bRings;
		// (In a honeycomb's first park as much of it as lies within its sides.)
		const double PadCm = (bHex ? FMath::Min(9000.0, 1.44 * Comb.Side) : 9000.0) * Body;
		// A strong town has a landing pad at its heart: a 90 m slab half a metre proud of the highest ground under it, for a ship
		// must have the whole of it clear (on a footing where the ground falls away), the lots around it left clear. Not before the
		// modern age.
		const bool bPad = Town.bCity && Civ.Age >= ETechAge::Modern;
		if (bPad)
		{
			SlonkTerrain::FHillside Hill;
			FPlanetTerrainSample S0 = SlonkTerrain::Sample(P, F.Up, 400.0, Hill);
			double Low = 0.0;
			if (!S0.bWater && Own.Owns(F.Up, HalfDiag(PadCm, PadCm)) && Ways.Clear(FVector2D::ZeroVector, FVector2D(1.0, 0.0), PadCm, PadCm)
				&& Parks.Clear(FVector2D::ZeroVector, FVector2D(1.0, 0.0), PadCm, PadCm) && StandsOn(P, F.Up, F.GX, S0, Hill, PadCm, PadCm, Low))
			{
				const FVector Across = FVector::CrossProduct(F.Up, F.GX);
				for (int32 i = 0; i < 49; ++i)
				{
					const FVector Off = (F.GX * (i % 7 - 3) + Across * (i / 7 - 3)) * (PadCm / 6.0);
					const double H = SlonkTerrain::Sample(P, (F.Up + Off / R).GetSafeNormal(), 400.0).HeightCm;
					Low = FMath::Min(Low, H); S0.HeightCm = FMath::Max((double)S0.HeightCm, H);
				}
				PlaceOnGround(OutByKind, K::Pad, F.Up, F.GX, R, S0, Low, PadCm, PadCm, 50.0, 150.0, true);
				Lots.Take(FVector2D::ZeroVector, FVector2D(1.0, 0.0), PadCm / Body, PadCm / Body);
				++Count;
			}
		}
		// How high it builds: its towers stand about its heart and, in a city, about a lesser centre or two of its own away from it.
		struct FCentre { FVector2D At; double Reach, Peak; };
		TArray<FCentre, TInlineAllocator<3>> Centres;
		const double Tall = bIndustrial ? 0.16 : (bStarfaring ? 1.25 : 1.0);
		Centres.Add({ FVector2D::ZeroVector, TownCm * (Town.bCity ? 0.2 : 0.16), Tall * (Town.bCity ? 6000.0 + 16000.0 * Town.Strength : 1200.0 + 4000.0 * Town.Strength) });
		for (uint32 i = 0; Town.bCity && i < 1u + Mix(Town.Seed, 0x71u) % 2u; ++i)
		{
			const double A = 2.0 * PI * Hash01(Mix(Town.Seed, 0x72u + i)), D = TownCm * (0.42 + 0.2 * Hash01(Mix(Town.Seed, 0x75u + i)));
			Centres.Add({ FVector2D(FMath::Cos(A), FMath::Sin(A)) * D, TownCm * 0.09, Centres[0].Peak * (0.3 + 0.25 * Hash01(Mix(Town.Seed, 0x78u + i))) });
		}
		/**
		 * One building in the town's plane, its front (the mesh's -Y) facing Front (the way out to its street): kept in the town's
		 * own cell, clear of its neighbours, off the ways the material paints over it and out of its parks (the cheapest tests
		 * first), on dry, level ground: a town at a scarp's or a canyon's rim ends at the edge rather than standing on stilts
		 * down the face.
		 */
		auto Build = [&](K Kind, const FVector2D& PlanC, const FVector2D& Front, double PlanW, double PlanD, double PlanHgt) -> bool
		{
			if (Count >= MaxBuildings) { return false; }
			const FVector2D X2(-Front.Y, Front.X), C2 = PlanC * Body;
			const double W = PlanW * Body, D = PlanD * Body;
			// (A great people's towers are as many of their storeys high as ours are of ours, up to some 450 m, and little over it.)
			const double Hgt = FMath::Min(PlanHgt * Body, FMath::Max(PlanHgt, 45000.0 + 0.2 * (PlanHgt * Body - 45000.0)));
			if (!Ways.Clear(C2, X2, W, D) || !Parks.Clear(C2, X2, W, D)) { return false; }
			const FVector Dir = Ways.DirOf(C2), Facing = F.GX * X2.X + F.GY * X2.Y;
			// (A round or a six-sided one leaves the corners of its rectangle to its neighbours; its street keeps them apart.)
			const double Own1 = SlonkBuildings::Sides(Kind) == 4 ? 1.0 : 0.74;
			SlonkTerrain::FHillside Hill;
			const FPlanetTerrainSample S = SlonkTerrain::Sample(P, Dir, 400.0, Hill);
			double Low = 0.0;
			if (!Buildable(S) || !Own.Owns(Dir, HalfDiag(W, D)) || !Lots.Free(PlanC, X2, PlanW * Own1, PlanD * Own1) || !StandsOn(P, Dir, Facing, S, Hill, W, D, Low) || !Lots.Take(PlanC, X2, PlanW * Own1, PlanD * Own1)) { return false; }
			// (What is round, six-sided or dug in, or stands on a mast, goes down into a slope: the corners of a footing would stand out
			// round it, and those of one under a whole six-sided block across the street.)
			PlaceOnGround(OutByKind, Kind, Dir, Facing, R, S, Low, W, D, Hgt, 150.0, SlonkBuildings::Sides(Kind) == 4 && Kind != K::Stalk);
			++Count;
			return true;
		};
		// Its lots from the heart out: where there are more than may be built, those at the edge go without.
		TArray<FIntPoint> Order;
		for (int32 gy = -Half; gy <= Half; ++gy)
		{
			for (int32 gx = -Half; gx <= Half; ++gx) { if ((double)(gx * gx + gy * gy) * Pitch * Pitch <= TownCm * TownCm) { Order.Add(FIntPoint(gx, gy)); } }
		}
		Order.Sort([](const FIntPoint& A, const FIntPoint& B)
		{
			const int32 Da = A.X * A.X + A.Y * A.Y, Db = B.X * B.X + B.Y * B.Y;
			return Da != Db ? Da < Db : (A.Y != B.Y ? A.Y < B.Y : A.X < B.X);
		});
		// How near its centres a place is, 0..1 (OutCore), and how high it builds there: storeys enough for the middle of a town, towers
		// at its heart, a few of them half as high again as the rest; houses toward the edge.
		auto HighAt = [&](const FVector2D& Mid, uint32 H, double& OutCore) -> double
		{
			auto Roll = [H](uint32 Salt) { return (double)Hash01(Mix(H, Salt)); };
			const double D2 = Mid.SizeSquared() / FMath::Max(TownCm * TownCm, 1.0);
			double Core = 0.0, Peak = 0.0;
			for (const FCentre& C : Centres) { const double Near = FMath::Exp(-(Mid - C.At).SizeSquared() / FMath::Square(C.Reach)); Core = FMath::Max(Core, Near); Peak = FMath::Max(Peak, Near * C.Peak); }
			const double Middle = FMath::Square(FMath::Max(1.0 - D2, 0.0)) * FMath::Clamp(0.45 + Town.Strength, 0.0, 1.0);
			const double Hgt = (550.0 + (bIndustrial ? 900.0 : 1300.0) * Middle * Middle) * (0.6 + 0.8 * Roll(13u)) + Peak * (0.25 + 0.75 * FMath::Square(Roll(14u)) + (Roll(15u) < 0.12 ? 0.45 : 0.0));
			OutCore = Core;
			return bIndustrial ? FMath::Min(Hgt, 3500.0) : Hgt;		// no steel frames yet, nor lifts
		};
		TArray<FCityLot> Plots;
		if (bSquare)
		{
			Plots.Reserve(Order.Num());
			for (const FIntPoint& G : Order)
			{
				FGridPlan::FLot Lot;
				if (!Plan.Lot(G.X, G.Y, Lot)) { continue; }
				if (bPad && FMath::Abs(G.X) * Pitch < 7000.0 && FMath::Abs(G.Y) * Pitch < 7000.0) { continue; }
				FCityLot& Plot = Plots.AddDefaulted_GetRef();
				Plot.H = Mix(Town.Seed, (uint32)(G.X + 4096) * 65537u + (uint32)(G.Y + 4096));
				Plot.Mid = (Lot.Min + Lot.Max) * 0.5;
				const FVector2D Size = Lot.Max - Lot.Min;
				// It fronts on the street at its side or at its end: Along runs with that street, Deep in from it.
				const bool bSide = Hash01(Mix(Plot.H, 21u)) < 0.5f;
				Plot.Front = bSide ? FVector2D(Lot.StreetX, 0.0) : FVector2D(0.0, Lot.StreetY);
				Plot.Other = bSide ? FVector2D(0.0, Lot.StreetY) : FVector2D(Lot.StreetX, 0.0);
				Plot.Along = FVector2D(FMath::Abs(Plot.Front.Y), FMath::Abs(Plot.Front.X));
				Plot.Wide = bSide ? Size.Y : Size.X; Plot.Deep = bSide ? Size.X : Size.Y;
			}
		}
		else if (bHex) { HexLots(Comb, Town, Civ, TownCm, HighAt, Plots); }
		else { RingLots(Round, Pitch, Town, TownCm, Plots); }
		for (const FCityLot& Plot : Plots)
		{
			if (Count >= MaxBuildings) { break; }
			const uint32 H = Plot.H;
			auto Roll = [H](uint32 Salt) { return (double)Hash01(Mix(H, Salt)); };
			const FVector2D Mid = Plot.Mid, Front = Plot.Front, Along = Plot.Along;
			const double D2 = Mid.SizeSquared() / FMath::Max(TownCm * TownCm, 1.0);
			double Core = 0.0;
			const double Hgt = FMath::Min(HighAt(Mid, H, Core), Plot.MostCm);
			// Full in the middle, thinning toward the edge.
			if (Hash01(H) > FMath::Lerp(FMath::Min(1.0, 0.45 + Town.Strength) * (1.0 - D2 * D2), 1.0, Core)) { continue; }
			const double Wide = Plot.Wide, Deep = Plot.Deep;
			if (Civ.Massing != EMassing::Plain || Plot.bBlock) { BuildStrange(Civ, Plot, Hgt, Build); continue; }
			const FVector2D Kerb = Mid + Front * (0.5 * Deep);
			auto At = [&](double U, double Back, double D) { return Kerb + Along * U - Front * (Back + 0.5 * D); };
			const double Pick = Roll(19u);

			if (Hgt < 1100.0)
			{
				if (bStarfaring)
				{
					// Domes and low houses in their gardens, round ones and ones of two wings. (Storeys stepped back under gardens
					// are five: under some twenty metres in all, none of them is one a door fits in.)
					const double S = FMath::Min(Wide, Deep) * (0.5 + 0.3 * Roll(7u));
					if (Pick < 0.4) { Build(K::Dome, Mid, Front, S, S, S * (0.36 + 0.14 * Roll(8u))); }
					else if (Pick < 0.75) { Build(K::LBlock, At(0.0, 300.0, S), Front, FMath::Min(Wide, S * 1.3), S, 700.0 + 400.0 * Roll(8u)); }
					else { Build(K::Round, Mid, Front, S * 0.7, S * 0.7, 600.0 + 500.0 * Roll(8u)); }
					continue;
				}
				if (Pick < (bIndustrial ? 0.6 : 0.35))
				{
					// A row of houses along the street, its gardens behind; in an industrial town, another behind those.
					const double D = 1000.0 + 200.0 * Roll(9u), Up = 820.0 + 260.0 * Roll(8u);
					Build(K::Terrace, At(0.0, bIndustrial ? 50.0 : 300.0, D), Front, Wide - 100.0, D, Up);
					if (bIndustrial && Deep > 2.0 * D + 900.0) { Build(K::Terrace, Mid - Front * (0.5 * Deep - 0.5 * D), -Front, Wide - 100.0, D, Up); }
					continue;
				}
				if (Pick < 0.93)
				{
					// Houses on plots of their own: two on the street, and one behind them on the other street.
					for (int32 k = 0; k < 3; ++k)
					{
						auto Of = [H, k](uint32 Salt) { return (double)Hash01(Mix(Mix(H, 0x90u + (uint32)k), Salt)); };
						if (Of(1u) < 0.12) { continue; }
						const K Kind = Of(2u) < 0.36 ? K::House : (Of(2u) < 0.7 ? K::Gable : K::Hip);
						const double W = 950.0 + 380.0 * Of(3u), D = 860.0 + 260.0 * Of(4u), Up = 640.0 + 320.0 * Of(5u);
						if (k < 2) { Build(Kind, At((k == 0 ? -0.25 : 0.25) * Wide + 160.0 * (Of(6u) - 0.5), 350.0 + 250.0 * Of(7u), D), Front, FMath::Min(W, 0.5 * Wide - 260.0), D, Up); continue; }
						const FVector2D Other = Plot.Other;
						if (Deep < 3000.0 || Other.IsZero()) { continue; }
						Build(Kind, Mid - Front * (0.5 * Deep - 0.5 * W - 100.0) + Other * (0.5 * Wide - 350.0 - 0.5 * D), Other, W, D, Up);
					}
					continue;
				}
				// A shop, a school, a hall.
				Build(bIndustrial && Pick > 0.96 ? K::Works : K::Block, At(0.0, 100.0, 0.55 * Deep), Front, 0.8 * Wide, 0.55 * Deep, 500.0 + 500.0 * Roll(8u));
				continue;
			}
			if (Hgt < 4000.0)
			{
				if (bIndustrial && Pick < 0.2) { Build(K::Works, Mid, Front, Wide, Deep, FMath::Clamp(Hgt, 1600.0, 2600.0)); continue; }
				if (bStarfaring)
				{
					const double S = FMath::Min(Wide, Deep);
					if (Pick < 0.34) { Build(K::Garden, Mid, Front, Wide, Deep, FMath::Max(Hgt, 2000.0 + 400.0 * Roll(8u))); }
					else if (Pick < 0.5) { Build(K::Round, Mid, Front, S * 0.85, S * 0.85, Hgt); }
					else if (Pick < 0.64) { Build(K::Dome, Mid, Front, S, S, FMath::Min(Hgt, 0.6 * S)); }
					else if (Pick < 0.78) { Build(K::Court, Mid, Front, Wide, Deep, Hgt); }
					else if (Pick < 0.9) { Build(K::LBlock, Mid, Front, Wide, Deep, Hgt); }
					else { Build(K::Block, Mid, Front, Wide, Deep, Hgt); }
					continue;
				}
				if (Pick < 0.56)
				{
					// Shoulder to shoulder along the street, two or three to the lot, no two of a height, and as often as not more behind.
					const int32 N = Wide > 3300.0 ? 3 : 2;
					double U = -0.5 * Wide;
					for (int32 k = 0; k < N; ++k)
					{
						auto Of = [H, k](uint32 Salt) { return (double)Hash01(Mix(Mix(H, 0xA0u + (uint32)k), Salt)); };
						const double Left = 0.5 * Wide - U, W = k == N - 1 ? Left : Left / (N - k) * (0.82 + 0.36 * Of(1u));
						const double D = Deep * (0.42 + 0.14 * Of(2u));
						Build(K::Block, At(U + 0.5 * W, 0.0, D), Front, W - 160.0, D, Hgt * (0.7 + 0.5 * Of(3u)));
						U += W;
					}
					if (Roll(23u) < 0.5) { Build(K::Block, Mid - Front * (0.5 * Deep - 0.14 * Deep), -Front, Wide * (0.5 + 0.4 * Roll(24u)), 0.28 * Deep, FMath::Min(Hgt, 900.0)); }
					continue;
				}
				// (A lot too small for wings has a plain block.)
				Build(FMath::Min(Wide, Deep) < 2400.0 ? K::Block : Pick < 0.7 ? K::Court : (Pick < 0.82 ? K::LBlock : (Pick < 0.92 && !bIndustrial && Hgt > 2500.0 ? K::Slab : K::Block)), Mid, Front, Wide, Deep, Hgt);
				continue;
			}
			// Towers.
			const double S = FMath::Min(FMath::Min(Wide, Deep), FMath::Max(2200.0, Hgt * 0.55));
			if (bStarfaring)
			{
				if (Pick < 0.3) { Build(K::Spire, Mid, Front, S, S, Hgt * 1.25); }
				else if (Pick < 0.55) { Build(K::Twist, Mid, Front, S, S, Hgt); }
				else if (Pick < 0.63) { Build(K::Needle, Mid, Front, FMath::Min(S, 2600.0), FMath::Min(S, 2600.0), FMath::Max(Hgt * 1.3, 9000.0)); }
				else if (Pick < 0.76) { Build(K::Round, Mid, Front, S * 0.8, S * 0.8, Hgt); }
				else if (Pick < 0.88) { Build(K::Podium, Mid, Front, Wide, Deep, Hgt); }
				else { Build(K::Tower, Mid, Front, S, S, Hgt); }
				continue;
			}
			if (Pick < 0.24) { Build(K::Tower, Mid, Front, S, S, Hgt); }
			else if (Pick < 0.52) { Build(K::Podium, Mid, Front, Wide, Deep, Hgt); }
			else if (Pick < 0.7) { Build(K::Stepped, Mid, Front, S, S, Hgt); }
			else if (Pick < 0.78) { Build(K::Round, Mid, Front, S * 0.8, S * 0.8, Hgt); }
			else if (Pick < 0.92) { Build(K::Slab, Mid, Front, Wide, Deep, FMath::Min(Hgt, 9000.0)); }
			else { Build(K::Block, Mid, Front, S * 0.8, S * 0.8, Hgt); }
		}
		if (MaxTrees <= 0) { return; }

		// Its trees, when all it builds stands: a row down the green of each avenue, but at its crossings, and in what is left of
		// its lots, most toward its edge. The places for them are found first, as far as the town's own plan tells, and planted in
		// an order of chance: where there are more than may be had they are thinned alike from its heart to its edge.
		TArray<TPair<FVector2D, uint32>> Spots;
		const FVector2D X2(1.0, 0.0);
		auto Spot = [&](const FVector2D& C2, uint32 H) { if (Ways.Clear(C2 * Body, X2, 200.0, 200.0) && Parks.Clear(C2 * Body, X2, 200.0, 200.0)) { Spots.Add({ C2, H }); } };
		// (The trees are the world's, of one size whoever plants them: a greater people's lots and avenues take more.)
		const int32 AvenueTrees = FMath::Max(1, FMath::RoundToInt32(Pitch * Body / 1500.0));
		const uint32 LotTrees = (uint32)FMath::RoundToInt32(3.0 * Body * Body);
		if (!bSquare)
		{
			// A park has one to every three hundred square metres or so, and what is left of the other blocks a few.
			auto Sow = [&](const FVector2D& Min, const FVector2D& Max, double PerTreeCm2, uint32 H, TFunctionRef<FVector2D(double, double)> At)
			{
				const int32 Num = FMath::Min(FMath::RoundToInt32((Max - Min).X * (Max - Min).Y * Body * Body / PerTreeCm2), 400);
				for (int32 k = 0; k < Num; ++k)
				{
					const uint32 Hk = Mix(H, 0x40u + (uint32)k);
					const FVector2D C2 = At(FMath::Lerp(Min.X, Max.X, (double)Hash01(Mix(Hk, 6u))), FMath::Lerp(Min.Y, Max.Y, (double)Hash01(Mix(Hk, 7u))));
					if (bPad && C2.SizeSquared() < FMath::Square(0.75 * PadCm / Body)) { continue; }
					const double Off = bHex ? Comb.OffStreetCm(C2) : Round.OffStreetCm(C2);
					if (Off > ParkCm - 150.0 && Off < 150.0) { continue; }		// in a street, or over the edge of one
					if (Lots.Free(C2, X2, 300.0, 300.0)) { Spot(C2, Hk); }
				}
			};
			if (bHex)
			{
				const int32 Reach = FMath::CeilToInt32(TownCm / (1.5 * Comb.Half)) + 1;
				for (int32 a = -Reach; a <= Reach; ++a) for (int32 b = -Reach; b <= Reach; ++b)
				{
					const FVector2D C = Comb.Middle(a, b);
					if (C.SizeSquared() > TownCm * TownCm) { continue; }
					const FVector2D In(0.8 * Comb.Side, 0.8 * Comb.Side);
					Sow(-In, In, FHexPlan::IsPark(a, b) ? 3.0e6 : 1.2e7, Mix(Town.Seed ^ 0x7e335u, (uint32)(a + 4096) * 65537u + (uint32)(b + 4096)), [&C](double X, double Y) { return C + FVector2D(X, Y); });
				}
			}
			else
			{
				for (int32 k = 1; k * Round.Step < TownCm; ++k)
				{
					const int32 Num = FRingPlan::Spokes(k);
					const double R0 = k * Round.Step + 900.0, R1 = (k + 1) * Round.Step - 900.0, Arc = 2.0 * PI / Num, Off = 900.0 / R0;
					for (int32 n = 0; n < Num; ++n)
					{
						// (As much ground as the sector has: its angle by its middle radius.)
						const double Rm = 0.5 * (R0 + R1);
						Sow(FVector2D(R0, Rm * (n * Arc + Off)), FVector2D(R1, Rm * ((n + 1) * Arc - Off)), FRingPlan::IsPark(k) ? 3.0e6 : 1.2e7, Mix(Town.Seed ^ 0x7e335u, (uint32)k * 977u + (uint32)n),
							[Rm](double Rr, double A) { return FVector2D(FMath::Cos(A / Rm), FMath::Sin(A / Rm)) * Rr; });
					}
				}
			}
			Order.Reset();
		}
		for (const FIntPoint& G : Order)
		{
			const uint32 H = Mix(Town.Seed ^ 0x7e335u, (uint32)(G.X + 4096) * 65537u + (uint32)(G.Y + 4096));
			const FVector2D At = FVector2D(G.X, G.Y) * Pitch;
			const double D2 = At.SizeSquared() / FMath::Max(TownCm * TownCm, 1.0);
			FGridPlan::FLot Lot;
			if (Plan.Lot(G.X, G.Y, Lot))
			{
				for (uint32 k = 0; k < LotTrees; ++k)
				{
					const uint32 Hk = Mix(H, 0x10u + k);
					if (Hash01(Mix(Hk, 5u)) > 0.15 + 0.5 * D2) { continue; }
					const FVector2D C2(FMath::Lerp(Lot.Min.X + 150.0, Lot.Max.X - 150.0, (double)Hash01(Mix(Hk, 6u))), FMath::Lerp(Lot.Min.Y + 150.0, Lot.Max.Y - 150.0, (double)Hash01(Mix(Hk, 7u))));
					if (Lots.Free(C2, X2, 260.0, 260.0)) { Spot(C2, Hk); }
				}
				continue;
			}
			// An avenue's own lot: the row runs on along it, and none stands where two avenues cross, nor in a street's way over it.
			const bool bX = ((G.X % 5) + 5) % 5 == 0, bY = ((G.Y % 7) + 7) % 7 == 0;
			if (bX == bY || (bPad && At.SizeSquared() < FMath::Square(9000.0)) || Hash01(Mix(H, 8u)) < 0.6 * D2) { continue; }
			for (int32 k = 0; k < AvenueTrees; ++k)
			{
				const FVector2D C2 = At + (bX ? FVector2D(0.0, 1.0) : FVector2D(1.0, 0.0)) * (((k + 0.5) / AvenueTrees - 0.5) * Pitch);
				if (Plan.StreetAcrossCm(bX ? C2.Y : C2.X, bX ? 7.0 : 5.0) > 1150.0) { Spot(C2, Mix(H, 0x20u + (uint32)k)); }
			}
		}
		Spots.Sort([](const TPair<FVector2D, uint32>& A, const TPair<FVector2D, uint32>& B)
		{
			const uint32 Ha = Mix(A.Value, 9u), Hb = Mix(B.Value, 9u);
			return Ha != Hb ? Ha < Hb : (A.Key.Y != B.Key.Y ? A.Key.Y < B.Key.Y : A.Key.X < B.Key.X);
		});
		int32 Trees = 0;
		for (const TPair<FVector2D, uint32>& At : Spots)
		{
			const uint32 H = At.Value;
			if (Trees >= MaxTrees) { break; }
			const FVector Dir = Ways.DirOf(At.Key * Body);
			const FPlanetTerrainSample S = SlonkTerrain::Sample(P, Dir, 400.0);
			if (!Buildable(S) || S.Slope > 0.35f || S.Ice > 0.3f || S.Wet < 0.22f || !Own.Owns(Dir, 300.0)) { continue; }
			const double Yaw = 2.0 * PI * Hash01(Mix(H, 1u)), W = 480.0 + 380.0 * Hash01(Mix(H, 2u));
			Place(OutByKind, K::Tree, Dir, F.GX * FMath::Cos(Yaw) + F.GY * FMath::Sin(Yaw), R, S.HeightCm, W, W * (0.85 + 0.3 * Hash01(Mix(H, 3u))), W * (1.15 + 0.4 * Hash01(Mix(H, 4u))), 30.0);
			++Trees;
		}
	}

	/** A stone-age hamlet: huts in loose clusters round a fire, a longhouse or two, fires between them; an iron-age
	 *  village: houses (adobe on a desert) turned every way along lanes that wander, round a keep in a strong one and a
	 *  fire in the rest. */
	void BuildVillage(const FPlanetTerrainParams& P, const FCivilization& Civ, const FTownSite& Town, TArray<FTownBuilding>* OutByKind, int32 MaxBuildings)
	{
		const double R = P.RadiusCm;
		const FTownFrame F(Town);
		const FOwnGround Own(P, Town);
		FLots Lots;
		// Keeps off the ways the terrain paints over its ground, and out of its parks.
		const FWays Ways(P, Civ, Town);
		const FParks Parks(Town);
		const bool bStone = Civ.Age == ETechAge::Stone;
		const bool bAdobe = Civ.WetMin < 0.f;
		// Huts, houses and the room between them are of their people's own size, and so is the whole.
		const double Body = Civ.BodyScale;
		const double Pitch = Body * (bStone ? 1500.0 + 500.0 * Hash01(Mix(Town.Seed, 17u)) : 2000.0 + 600.0 * Hash01(Mix(Town.Seed, 17u)));
		// A hamlet is small whatever its point's weight.
		const double Radius = bStone ? FMath::Min(Town.RadiusCm, 18000.0 * Body) : FMath::Min(Town.RadiusCm, 40000.0 * Body);
		const int32 Half = FMath::CeilToInt(Radius / Pitch);
		int32 Count = 0;
		{
			// The heart: a round keep for a strong iron-age village, a fire for any other, lit day and night.
			SlonkTerrain::FHillside Hill;
			const FPlanetTerrainSample S0 = SlonkTerrain::Sample(P, F.Up, 400.0, Hill);
			const bool bKeep = !bStone && Town.bCity;
			const double W0 = Body * (bKeep ? 1400.0 : 250.0);
			double Low = 0.0;
			if (Buildable(S0) && Own.Owns(F.Up, HalfDiag(W0, W0)) && StandsOn(P, F.Up, F.GX, S0, Hill, W0, W0, Low))
			{
				Lots.Take(FVector2D::ZeroVector, FVector2D(1.0, 0.0), W0, W0, 300.0);
				if (bKeep) { PlaceOnGround(OutByKind, EBuildingKind::RoundTower, F.Up, F.GX, R, S0, Low, W0, W0, 2200.0 * Body, 150.0, true); }
				else { PlaceOnGround(OutByKind, EBuildingKind::Fire, F.Up, F.GX, R, S0, Low, W0, W0, 180.0 * Body, 20.0, false); }
				++Count;
			}
		}
		for (int32 gy = -Half; gy <= Half && Count < MaxBuildings; ++gy)
		for (int32 gx = -Half; gx <= Half && Count < MaxBuildings; ++gx)
		{
			const uint32 H = Mix(Town.Seed, (uint32)(gx + 4096) * 65537u + (uint32)(gy + 4096));
			// Loose: each lot wanders most of a lot from its place, so no rows show (a lot that comes too near one
			// already laid out is left empty).
			const FVector Jit((Hash01(Mix(H, 3u)) - 0.5) * 0.9 * Pitch, (Hash01(Mix(H, 5u)) - 0.5) * 0.9 * Pitch, 0.0);
			const double Dx = gx * Pitch + Jit.X, Dy = gy * Pitch + Jit.Y;
			const double D2 = (Dx * Dx + Dy * Dy) / FMath::Max(Radius * Radius, 1.0);
			if (D2 > 1.0) { continue; }
			const float Density = (bStone ? 0.45f : 0.6f) * (float)(1.0 - D2);
			if (Hash01(H) > Density) { continue; }
			const double Yaw = Hash01(Mix(H, 23u)) * 2.0 * PI;
			FVector2D C2(Dx, Dy), X2(FMath::Cos(Yaw), FMath::Sin(Yaw));
			const float Pick = Hash01(Mix(H, 19u));
			EBuildingKind Kind; double W, D, Hgt, Sink;
			bool bFooting = false;
			if (Hash01(Mix(H, 41u)) < 0.125f)
			{
				// One lot in eight is a fire between the houses: a cooking fire, a forge, a lamp at a door.
				Kind = EBuildingKind::Fire; W = D = 120.0 + 100.0 * Hash01(Mix(H, 43u)); Hgt = W * 0.8; Sink = 20.0;
			}
			else if (bStone)
			{
				// Huts 4 to 8 m across; one in eight a longhouse, drawn out to three times its width.
				const double Wd = 400.0 + 400.0 * Hash01(Mix(H, 7u));
				Kind = EBuildingKind::Hut; W = Pick < 0.12f ? Wd * 2.6 : Wd; D = Wd; Hgt = 300.0 + 250.0 * Hash01(Mix(H, 13u)); Sink = 60.0;
			}
			else
			{
				Kind = bAdobe ? EBuildingKind::Pueblo : (Pick < 0.15f ? EBuildingKind::Hut : EBuildingKind::House);
				W = 700.0 + 600.0 * Hash01(Mix(H, 7u)); D = 600.0 + 500.0 * Hash01(Mix(H, 9u)); Hgt = 450.0 + 350.0 * Hash01(Mix(H, 13u)); Sink = 100.0;
				bFooting = Kind != EBuildingKind::Hut;
			}
			W *= Body; D *= Body; Hgt *= Body;
			// Turned any way where there is no lane to face. Near one, a house fronts onto it: turned along it, its door
			// side (the mesh's -Y) toward it, set back far enough to keep its corners off it. A fire is wherever it is.
			double LaneClr = 0.0;
			FVector2D Away;
			if (Kind != EBuildingKind::Fire && Ways.NearestLane(C2, LaneClr, Away) && LaneClr < Pitch * 0.6)
			{
				X2 = FVector2D(Away.Y, -Away.X);
				const double Need = D * 0.5 + 250.0;
				if (LaneClr < Need) { C2 += Away * (Need - LaneClr); }
			}
			if (!Ways.Clear(C2, X2, W, D) || !Parks.Clear(C2, X2, W, D)) { continue; }
			const FVector Dir = Ways.DirOf(C2);
			SlonkTerrain::FHillside Hill;
			const FPlanetTerrainSample S = SlonkTerrain::Sample(P, Dir, 400.0, Hill);
			if (!Buildable(S)) { continue; }
			const FVector Facing = F.GX * X2.X + F.GY * X2.Y;
			double Low = 0.0;
			if (!Own.Owns(Dir, HalfDiag(W, D)) || !Lots.Free(C2, X2, W, D) || !StandsOn(P, Dir, Facing, S, Hill, W, D, Low) || !Lots.Take(C2, X2, W, D)) { continue; }
			PlaceOnGround(OutByKind, Kind, Dir, Facing, R, S, Low, W, D, Hgt, Sink, bFooting);
			++Count;
		}
	}

	/** A grown town: rings of pods round a plaza and its bulb towers, ring ways between them curving side by side and
	 *  spiral spokes out from the plaza (FWays), every building turned to face the heart. */
	void BuildGrownTown(const FPlanetTerrainParams& P, const FCivilization& Civ, const FTownSite& Town, TArray<FTownBuilding>* OutByKind, int32 MaxBuildings)
	{
		const double R = P.RadiusCm;
		const FTownFrame F(Town);
		const FOwnGround Own(P, Town);
		FLots Lots;
		// Keeps off the ways the terrain paints over its ground, and out of its parks.
		const FWays Ways(P, Civ, Town);
		const FParks Parks(Town);
		const double Ring = Ways.Ring;
		const int32 K0 = (int32)Ways.K0, Rings = (int32)Ways.Rings;
		const double Plaza = Ways.PlazaCm();
		// Its pods are of its people's size, as far as the ways between the rings leave room for them.
		const double Body = Civ.BodyScale, Room = 0.55 * Ring;
		int32 Count = 0;
		// The heart: a bulb tower, and in a city a cluster of them, the tallest a hundred metres and more, all on the
		// plaza inside the first ring way (a city's plaza takes in its first two rings). Laid out first, so the pods keep
		// clear of them.
		const int32 Hearts = Town.bCity ? 3 + (int32)(Hash01(Mix(Town.Seed, 29u)) * 4.f) : 1;
		for (int32 h = 0; h < Hearts && Count < MaxBuildings; ++h)
		{
			const uint32 H = Mix(Town.Seed, 0xB0u + (uint32)h);
			const double Hgt = Body * (Town.bCity ? 6000.0 + 9000.0 * Town.Strength : 2500.0) * (0.6 + 0.4 * Hash01(Mix(H, 3u)));
			// Square in plan to the lots and the ways: its corners, not its round sides, kept on the plaza.
			const double W = FMath::Min(Hgt * (0.3 + 0.1 * Hash01(Mix(H, 4u))), 2.0 * (Plaza - 300.0) / UE_SQRT_2);
			if (W < 300.0) { continue; }
			const double A = Hash01(Mix(H, 1u)) * 2.0 * PI;
			const double Rd = h == 0 ? 0.0 : FMath::Min(Ring * 0.6 * (0.5 + Hash01(Mix(H, 2u))), FMath::Max(0.0, Plaza - HalfDiag(W, W) - 300.0));
			const FVector Dir = (Town.LocalCm + (F.GX * FMath::Cos(A) + F.GY * FMath::Sin(A)) * Rd).GetSafeNormal();
			SlonkTerrain::FHillside Hill;
			const FPlanetTerrainSample S = SlonkTerrain::Sample(P, Dir, 400.0, Hill);
			double Low = 0.0;
			if (!Buildable(S)) { continue; }
			if (!Own.Owns(Dir, HalfDiag(W, W)) || !Ways.Clear(FVector2D(FMath::Cos(A), FMath::Sin(A)) * Rd, FVector2D(1.0, 0.0), W, W)
				|| !Parks.Clear(FVector2D(FMath::Cos(A), FMath::Sin(A)) * Rd, FVector2D(1.0, 0.0), W, W) || !Lots.Free(FVector2D(FMath::Cos(A), FMath::Sin(A)) * Rd, FVector2D(1.0, 0.0), W, W, 400.0)
				|| !StandsOn(P, Dir, F.GX, S, Hill, W, W, Low) || !Lots.Take(FVector2D(FMath::Cos(A), FMath::Sin(A)) * Rd, FVector2D(1.0, 0.0), W, W, 400.0)) { continue; }
			PlaceOnGround(OutByKind, EBuildingKind::BulbTower, Dir, F.GX, R, S, Low, W, W, Hgt, 200.0, false);
			++Count;
		}
		// The rings wander in and out together (one lobed shape, scaled ring by ring), so the ways between them curve
		// side by side and never cross; each pod strays a little from its ring, and none stands on a way.
		const double Lobes = Ways.Lobes;
		for (int32 k = K0; k <= Rings && Count < MaxBuildings; ++k)
		{
			const double Rk = k * Ring;
			const int32 N = FMath::Max(6, FMath::FloorToInt(2.0 * PI * Rk / (2200.0 * FMath::Clamp(Body, 0.7, FMath::Max(Room / 1700.0, 1.0)))));
			const double Phase = Hash01(Mix(Town.Seed, 0x51u + (uint32)k)) * 2.0 * PI;
			for (int32 n = 0; n < N && Count < MaxBuildings; ++n)
			{
				const uint32 H = Mix(Town.Seed, (uint32)k * 7919u + (uint32)n);
				// Sparser than a built town's lots: gardens between the pods, thinning outward.
				if (Hash01(H) > 0.45f * (1.0f - 0.5f * (float)k / Rings)) { continue; }
				const double A = Phase + 2.0 * PI * (n + 0.35 * (Hash01(Mix(H, 3u)) - 0.5)) / N;
				const double Rr = Rk * (1.0 + 0.18 * FMath::Sin(A * 3.0 + Lobes)) + Ring * 0.2 * (Hash01(Mix(H, 5u)) - 0.5);
				const FVector Out = F.GX * FMath::Cos(A) + F.GY * FMath::Sin(A);
				const FVector2D C2 = FVector2D(FMath::Cos(A), FMath::Sin(A)) * Rr;
				const float Pick = Hash01(Mix(H, 19u));
				const double Own1 = 800.0 + 900.0 * Hash01(Mix(H, 7u)), W = Body > 1.0 ? FMath::Max(Own1, FMath::Min(Own1 * Body, Room)) : Own1 * Body;
				const bool bDome = Pick < 0.18f;
				const double Wd = bDome ? W * 1.5 : W, Dd = bDome ? W * 1.5 : W * (0.8 + 0.4 * Hash01(Mix(H, 9u)));
				const double Hgt = bDome ? W * 0.6 : W * (0.7 + 0.6 * Hash01(Mix(H, 13u)));
				if (!Ways.Clear(C2, FVector2D(FMath::Cos(A), FMath::Sin(A)), Wd, Dd) || !Parks.Clear(C2, FVector2D(FMath::Cos(A), FMath::Sin(A)), Wd, Dd)) { continue; }
				const FVector Dir = (Town.LocalCm + Out * Rr).GetSafeNormal();
				SlonkTerrain::FHillside Hill;
				const FPlanetTerrainSample S = SlonkTerrain::Sample(P, Dir, 400.0, Hill);
				double Low = 0.0;
				if (!Buildable(S) || !Own.Owns(Dir, HalfDiag(Wd, Dd)) || !Lots.Free(C2, FVector2D(FMath::Cos(A), FMath::Sin(A)), Wd, Dd) || !StandsOn(P, Dir, Out, S, Hill, Wd, Dd, Low) || !Lots.Take(C2, FVector2D(FMath::Cos(A), FMath::Sin(A)), Wd, Dd)) { continue; }
				PlaceOnGround(OutByKind, bDome ? EBuildingKind::Dome : EBuildingKind::Pod, Dir, Out, R, S, Low, Wd, Dd, Hgt, 150.0, false);
				++Count;
			}
		}
	}

	/**
	 * A town built into a cliff (Town.bCliff): along the wall, either side of the town's point, the profile across
	 * the wall is read and on each ledge at the foot of a rise the people build against the rock behind it, the rear
	 * of each building set into the rise: adobe houses stepped back a storey and round towers for the early ages,
	 * houses and blocks for the later, a facade of glass deep in the rock for the starfaring; a grown people's pods
	 * on the ledges and on the faces between them. Rooms run together along a ledge, as a cliff palace's do; the town
	 * keeps to its point's cell.
	 */
	void BuildCliffTown(const FPlanetTerrainParams& P, const FCivilization& Civ, const FTownSite& Town, TArray<FTownBuilding>* OutByKind, int32 MaxBuildings)
	{
		const double R = P.RadiusCm;
		const FOwnGround Own(P, Town);
		const FVector Up0 = Town.Dir;
		const FVector Face0 = (Town.Face - Up0 * FVector::DotProduct(Town.Face, Up0)).GetSafeNormal();
		if (Face0.IsNearlyZero()) { return; }
		const FVector Strike0 = FVector::CrossProduct(Up0, Face0);
		const bool bEarly = Civ.Age <= ETechAge::Iron;
		const bool bGlass = Civ.Age == ETechAge::Starfaring && !Civ.IsOrganic();
		// (A ledge takes only so great a house.)
		const double Body = FMath::Clamp((double)Civ.BodyScale, 0.5, 1.6);
		const double StepCm = Body * (bEarly ? 1400.0 : Civ.IsOrganic() ? 2000.0 : bGlass ? 3200.0 : 1800.0);
		const double SpanCm = 30000.0, DtCm = 400.0;
		const int32 NT = FMath::RoundToInt(2.0 * SpanCm / DtCm);
		TArray<double> Hp; Hp.SetNum(NT + 1);
		int32 Count = 0;
		for (double Sx = -Town.RadiusCm; Sx <= Town.RadiusCm && Count < MaxBuildings; Sx += StepCm)
		{
			const uint32 Hs = Mix(Town.Seed, (uint32)FMath::RoundToInt(Sx / 100.0 + 100000.0));
			// The wall bends: the line across it at each step starts from the town's line along the strike, and the
			// profile is read from 300 m inside to 300 m out.
			const FVector Mid = Along(P, Up0, Strike0, Sx + (Hash01(Hs) - 0.5) * StepCm * 0.5);
			const FVector Face = (Face0 - Mid * FVector::DotProduct(Face0, Mid)).GetSafeNormal();
			const FVector Strike = FVector::CrossProduct(Mid, Face);
			// The ground at a point of this line: Across out from the rock, AlongWall along it.
			auto Ground = [&](double Across, double AlongWall) { return SlonkTerrain::Sample(P, (Mid * R + Face * Across + Strike * AlongWall).GetSafeNormal(), 300.0); };
			for (int32 k = 0; k <= NT; ++k) { Hp[k] = SlonkTerrain::SampleStructure(P, Along(P, Mid, Face, -SpanCm + k * DtCm), 2.0e4).HeightCm; }
			// The feet of the rises: a wall here is a stair of sheer risers, each over a concave apron of scree, the level
			// ground only beginning tens of metres out. So the people build at the foot of each riser, where the rock goes
			// up sheer behind (more than 1 in 1 over the 8 m behind, 12 m or more within 30) and the ground in front is
			// still walkable (under 1.2 here), the back of each house set into the riser and its floor carried down to
			// the apron at its front on a footing, as a cliff dweller walls up the slope under an alcove. Each foot once.
			const int32 Back = FMath::RoundToInt(3000.0 / DtCm);
			int32 LastLedge = -1000;
			int32 Ledges = 0;
			for (int32 k = Back; k < NT && Count < MaxBuildings && Ledges < 5; ++k)
			{
				const double Slope = (Hp[k - 1] - Hp[k + 1]) / (2.0 * DtCm);
				const double Rise = Hp[k - Back] - Hp[k];
				if (Slope > 1.2 || Slope < -0.3 || Rise < 1200.0 || Hp[k - 2] - Hp[k] < 800.0) { continue; }
				if (k - LastLedge < 8) { continue; }
				LastLedge = k;
				const uint32 H = Mix(Hs, (uint32)k);
				if (Hash01(H) > 0.85f) { continue; }
				++Ledges;
				const double T = -SpanCm + k * DtCm;
				// What, and how big (W along the wall, D into it).
				EBuildingKind Kind; double W, D, Hgt, Embed;
				const float Pick = Hash01(Mix(H, 19u));
				if (bEarly)
				{
					Kind = Pick < 0.15f ? EBuildingKind::RoundTower : EBuildingKind::Pueblo;
					// Rooms of two or three storeys run together along the ledge, as a cliff palace's do.
					W = Kind == EBuildingKind::RoundTower ? 600.0 + 400.0 * Hash01(Mix(H, 7u)) : 900.0 + 1000.0 * Hash01(Mix(H, 7u));
					D = Kind == EBuildingKind::RoundTower ? W : 700.0 + 500.0 * Hash01(Mix(H, 9u));
					Hgt = (Kind == EBuildingKind::RoundTower ? 1000.0 : 650.0) + 500.0 * Hash01(Mix(H, 13u));
					Embed = 0.4;
				}
				else if (Civ.IsOrganic())
				{
					Kind = EBuildingKind::Pod; W = 800.0 + 700.0 * Hash01(Mix(H, 7u)); D = W; Hgt = W * (0.8 + 0.5 * Hash01(Mix(H, 13u))); Embed = 0.4;
				}
				else if (bGlass)
				{
					Kind = EBuildingKind::Block; W = 2000.0 + 1500.0 * Hash01(Mix(H, 7u)); D = 1600.0 + 800.0 * Hash01(Mix(H, 9u)); Hgt = 900.0 + 1500.0 * Hash01(Mix(H, 13u)); Embed = 0.65;
				}
				else
				{
					Kind = Pick < 0.5f ? EBuildingKind::House : EBuildingKind::Block;
					W = 800.0 + 800.0 * Hash01(Mix(H, 7u)); D = 700.0 + 500.0 * Hash01(Mix(H, 9u)); Hgt = 600.0 + 700.0 * Hash01(Mix(H, 13u)); Embed = 0.3;
				}
				W *= Body; D *= Body; Hgt *= Body;
				// Its rear set into the riser, its floor at the riser's foot.
				const double Tc = T + D * (0.5 - Embed);
				const FVector Dir = Along(P, Mid, Face, Tc);
				const FPlanetTerrainSample Sf = Ground(T + 200.0, 0.0);
				if (Sf.bWater) { continue; }
				// Both rear corners in the rock, where the wall bends away from the line across it too: or a narrower
				// house, or none.
				auto BackInRock = [&](double Wd) { const double Ar = Tc - D * 0.5; return Ground(Ar, -Wd * 0.5).HeightCm > Sf.HeightCm + 150.0 && Ground(Ar, Wd * 0.5).HeightCm > Sf.HeightCm + 150.0; };
				if (!BackInRock(W)) { W *= 0.6; if (Kind == EBuildingKind::RoundTower || Kind == EBuildingKind::Pod) { D = W; } if (!BackInRock(W)) { continue; } }
				if (!Own.Owns(Dir, HalfDiag(W, D))) { continue; }
				// The ground under its front: the footing goes down to the lowest of it, corners and middle, so nothing
				// hangs over the drop (no deeper than the house's own depth: a steeper apron is left bare). The footing
				// is masonry of its own; the house stands on it at its floor.
				const double Af = Tc + D * 0.5;
				const double Front = FMath::Min3(Ground(Af, -W * 0.5).HeightCm, Ground(Af, W * 0.5).HeightCm, Ground(Af, 0.0).HeightCm);
				const double Footing = FMath::Max(Sf.HeightCm - Front, 0.0);
				if (Footing > D) { continue; }
				// Facing out from the rock (the mesh's rear, +Y, into it): X along the wall. A grown pod has no masonry
				// under it: it grows down to the apron.
				const bool bFooting = Footing > 50.0 && !Civ.IsOrganic();
				if (bFooting)
				{
					Place(OutByKind, EBuildingKind::Footing, Dir, Strike, R, Sf.HeightCm, W, D, 20.0, Footing + 100.0);
					++Count;
				}
				Place(OutByKind, Kind, Dir, Strike, R, Sf.HeightCm, W, D, Hgt, bFooting ? 20.0 : Footing + 100.0);
				++Count;
				// An early people's fire on the ledge in front of one house in five.
				if (bEarly && Hash01(Mix(H, 47u)) < 0.2f && Count < MaxBuildings)
				{
					const FVector FireDir = Along(P, Mid, Face, Af + 250.0);
					const FPlanetTerrainSample Sfire = SlonkTerrain::Sample(P, FireDir, 300.0);
					if (!Sfire.bWater && Sfire.HeightCm > Front - 300.0 && Own.Owns(FireDir, 120.0))
					{
						Place(OutByKind, EBuildingKind::Fire, FireDir, Strike, R, Sfire.HeightCm, 160.0, 160.0, 130.0, 20.0 + 160.0 * Sfire.Slope);
						++Count;
					}
				}
				// An early people's houses climb: a smaller storey set back on the first, against the rock, and on some
				// a third on that.
				if (bEarly && Kind == EBuildingKind::Pueblo && Hash01(Mix(H, 31u)) < 0.6f && Count < MaxBuildings)
				{
					const FVector Dir2 = Along(P, Mid, Face, Tc - D * 0.2);
					Place(OutByKind, EBuildingKind::Pueblo, Dir2, Strike, R, Sf.HeightCm + Hgt - 50.0, W * 0.75, D * 0.6, Hgt * 0.8, 50.0);
					++Count;
					if (Hash01(Mix(H, 37u)) < 0.4f && Count < MaxBuildings)
					{
						const FVector Dir3 = Along(P, Mid, Face, Tc - D * 0.35);
						Place(OutByKind, EBuildingKind::Pueblo, Dir3, Strike, R, Sf.HeightCm + Hgt * 1.8 - 100.0, W * 0.55, D * 0.35, Hgt * 0.7, 50.0);
						++Count;
					}
				}
			}
			// The grown and the glass also hold to the faces between the ledges: pods grown out of the rock, facades set
			// into it, at a few heights.
			if ((Civ.IsOrganic() || bGlass) && Count < MaxBuildings)
			{
				int32 OnFace = 0;
				for (int32 k = 2; k < NT - 2 && OnFace < 3 && Count < MaxBuildings; k += 3)
				{
					const double Slope = (Hp[k - 1] - Hp[k + 1]) / (2.0 * DtCm);
					if (Slope < 1.2) { continue; }
					const uint32 H = Mix(Hs, 0x9000u + (uint32)k);
					if (Hash01(H) > 0.3f) { continue; }
					const double T = -SpanCm + k * DtCm;
					const double W = Body * (bGlass ? 1600.0 + 1000.0 * Hash01(Mix(H, 7u)) : 1000.0 + 1200.0 * Hash01(Mix(H, 7u)));
					const double D = bGlass ? 1400.0 * Body : W;
					const double Hgt = bGlass ? Body * (800.0 + 600.0 * Hash01(Mix(H, 13u))) : W * 1.1;
					// Its centre a little out from the face at that height, the rest in the rock.
					const FVector Dir = Along(P, Mid, Face, T + D * (bGlass ? -0.25 : 0.05));
					if (!Own.Owns(Dir, HalfDiag(W, D))) { continue; }
					++OnFace;
					Place(OutByKind, bGlass ? EBuildingKind::Block : EBuildingKind::Pod, Dir, Strike, R, Hp[k] - Hgt * 0.5, W, D, Hgt, 0.0);
					++Count;
				}
			}
		}
	}
}

float SlonkCities::ParkAt(const FPlanetTerrainParams& P, const FTownSite& Town, const FVector& Dir)
{
	if (Town.bCliff) { return 0.f; }
	const FTownFrame F(Town);
	const FVector Rel = Dir * P.RadiusCm - Town.LocalCm;
	const FVector Rt = Rel - F.Up * FVector::DotProduct(Rel, F.Up);
	return (float)ParkOf(FVector::DotProduct(Rt, F.GX), FVector::DotProduct(Rt, F.GY), Town.RadiusCm, Town.Seed);
}

double SlonkCities::OffStreetCm(const FPlanetTerrainParams& P, const FTownSite& Town, const FVector& Dir, double Scale)
{
	const FVector2D Off = OffStreetsCm(P, Town, Dir, Scale);
	return FMath::Min(Off.X, Off.Y);
}

void SlonkCities::PackTowns(TConstArrayView<TPair<uint32, float>> Towns, TArray<FColor>& OutTexels)
{
	OutTexels.Init(FColor(0, 0, 0, 0), TownMapSide * TownMapSide);
	for (const TPair<uint32, float>& T : Towns)
	{
		for (uint32 k = 0; k < 4u; ++k)
		{
			FColor& At = OutTexels[(T.Key + k) & 0xffffu];
			if (At.A != 0) { continue; }
			At = FColor((uint8)(T.Key >> 24), (uint8)(T.Key >> 16), (uint8)FMath::RoundToInt32(FMath::Clamp(T.Value, 0.f, 1.f) * 255.f), 255);
			break;
		}
	}
}

bool SlonkCities::FindTown(TConstArrayView<FColor> Texels, uint32 Seed, float& OutStrength)
{
	for (uint32 k = 0; k < 4u; ++k)
	{
		const FColor& At = Texels[(Seed + k) & 0xffffu];
		if (At.A < 128) { return false; }
		if (((uint32)At.R << 8) + At.G == Seed >> 16) { OutStrength = At.B / 255.f; return true; }
	}
	return false;
}

double SlonkCities::LotPitchCm(uint32 Seed) { return FGridPlan(Seed).Pitch; }

double SlonkCities::OffStreetCm(const FPlanetTerrainParams& P, const FCivilization& Civ, const FTownSite& Town, const FVector& Dir)
{
	const double Scale = PlanScale(Civ);
	if (Civ.Figure == ETownFigure::Square) { return OffStreetCm(P, Town, Dir, Scale); }
	const FTownFrame F(Town);
	const FVector Rel = Dir * P.RadiusCm - Town.LocalCm;
	const FVector2D L = FVector2D(FVector::DotProduct(Rel, F.GX), FVector::DotProduct(Rel, F.GY)) / Scale;
	return Scale * (Civ.Figure == ETownFigure::Hex ? FHexPlan(Town.Seed).OffStreetCm(L) : FRingPlan(Town.Seed).OffStreetCm(L));
}

double SlonkCities::PlanScale(const FCivilization& Civ) { return FMath::Max((double)Civ.BodyScale, 1.0); }

FVector2D SlonkCities::OffStreetsCm(const FPlanetTerrainParams& P, const FTownSite& Town, const FVector& Dir, double Scale)
{
	const FTownFrame F(Town);
	const FVector Rel = Dir * P.RadiusCm - Town.LocalCm;
	const FVector Rt = Rel - F.Up * FVector::DotProduct(Rel, F.Up);
	return FGridPlan(Town.Seed).OffStreetsCm(FVector::DotProduct(Rt, F.GX) / Scale, FVector::DotProduct(Rt, F.GY) / Scale) * Scale;
}

float SlonkCities::ClearingAt(const FPlanetTerrainParams& P, const FCivilization& Civ, const FVector& Dir)
{
	// terrain_material.py's clearings: every point within a cell across the ground, the offsets taken as the material
	// takes them (the point less the settlement's point, off the sphere as the point lies), each settlement's up through
	// its point; the city points (lived at or not) whose ground reaches a town within a cell listed for the towns' claims, the
	// first six.
	const double R = P.RadiusCm;
	const FVector X = Dir * R;
	double Clear = 0.0;
	FVector CityU[6]; double CityR[6]; int32 NCity = 0;
	for (int32 Level = 1; Level <= 2; ++Level)
	{
		const double Cell = LevelCm[Level];
		SurfacePointsAround(Dir, R, Level, [&](const FVector& Pt, uint32 H)
		{
			const FVector Rel = X - Pt, RelU = Rel - Dir * FVector::DotProduct(Rel, Dir);
			if (RelU.SizeSquared() >= Cell * Cell) { return; }
			const float Region = RegionAt(Pt);
			const bool bKept = KeptOf(Civ, H);
			if (Level == 1)
			{
				if (Region < 0.35f) { return; }
				const double CityRad = CityRadiusCm(Region);
				if (NCity < 6 && RelU.Size() < CityRad + 270000.0) { CityU[NCity] = RelU; CityR[NCity] = CityRad; ++NCity; }
				if (bKept) { Clear = FMath::Max(Clear, ClearingOf(Rel, Pt.GetSafeNormal(), CityRad, H, Cell)); }
				return;
			}
			const float Strength = Region * ClusterAt(Pt);
			if (Strength < 0.3f || !bKept) { return; }
			const double TownR = TownRadiusCm(Strength);
			for (int32 c = 0; c < NCity; ++c) { if ((CityU[c] - RelU).Size() < CityR[c] + TownR + 30000.0) { return; } }
			Clear = FMath::Max(Clear, ClearingOf(Rel, Pt.GetSafeNormal(), TownR, H, Cell));
		});
	}
	return (float)Clear;
}

double SlonkCities::PaintedWayCm(const FPlanetTerrainParams& P, const FCivilization& Civ, const FVector& Dir)
{
	return PaintedClearance(P, Civ, PaintAt(P, Civ, Dir), Dir);
}

double SlonkCities::PaintedRoadCm(const FPlanetTerrainParams& P, const FCivilization& Civ, const FVector& Dir)
{
	const FPaint S = PaintAt(P, Civ, Dir);
	return S.bRoad ? RoadCurveCm(Dir, S, Civ.Ways(), P.RadiusCm) : 1.0e9;
}

double SlonkCities::RoadShows(const FPlanetTerrainParams& P, const FCivilization& Civ, double DrawnSlope, double Wet, double Geo, double Canyon)
{
	// terrain_material.py's road: (1 - saturate(slope * 8)) * saturate((wet - SettleWet + 0.1) * 5) * (1 - geoBuilt)
	// * (1 - smoothstep(0.2, 0.5, canyon)), SettleWet the people's WetMin (no lower than -1), geoBuilt the world's
	// geology there where it has one.
	const double SettleWet = FMath::Max((double)Civ.WetMin, -1.0);
	const double GeoBuilt = P.Geology != EGeology::None ? FMath::SmoothStep(0.02, 0.1, Geo) : 0.0;
	return (1.0 - FMath::Clamp(DrawnSlope * 8.0, 0.0, 1.0)) * FMath::Clamp((Wet - SettleWet + 0.1) * 5.0, 0.0, 1.0) * (1.0 - GeoBuilt)
		* (1.0 - FMath::SmoothStep(0.2, 0.5, Canyon));
}

bool SlonkCities::PaintedRoadWithin(const FPlanetTerrainParams& P, const FCivilization& Civ, const FVector& Dir, double Cm)
{
	// The road at a point runs between its two nearest town points, as PaintAt finds them, where both are lived at (and
	// neither one a people who do not pave would sooner build into a cliff). Its curve taken right up to its towns is
	// no further off than the road PaintAt paints, which is cut out of the town at its near end and runs nowhere a
	// city's ground is, or the settlement weight is low: so a point far off that curve is far off any road.
	FVector A, B; uint32 HA = 0, HB = 0;
	if (NearestPoints(Dir, P.RadiusCm, 2, A, HA, B, HB) < 2) { return false; }
	const EWayStyle Style = Civ.Ways();
	if (!KeptOf(Civ, HA) || !KeptOf(Civ, HB) || (Style != EWayStyle::Grid && (LikesCliffOf(Civ, HA) || LikesCliffOf(Civ, HB)))) { return false; }
	FPaint S;
	S.bRoad = true; S.A = A; S.B = B; S.HA = HA; S.HB = HB;
	if (RoadCurveCm(Dir, S, Style, P.RadiusCm) >= Cm) { return false; }
	return PaintedRoadCm(P, Civ, Dir) < Cm;
}

bool SlonkCities::RoadMayComeWithin(const FPlanetTerrainParams& P, const FCivilization& Civ, const FVector& CentreLocalCm, double ReachCm)
{
	// A road runs between the two nearest town points of a place on it, both among its cell and the 26 about it
	// (NearestPoints): each within two and a half cells of it each way, near the surface, and the two within
	// 3 sqrt(3) cells of each other. Between them it keeps within 0.15 of their distance apart of the straight line (the
	// grown S-curve's 0.12 is the most it wanders), out to its half-width (4.5 m at the most). So a road near here runs
	// between two of the town points round the reach that are lived at (and neither one a people who do not pave would
	// sooner build into a cliff), and whose line passes that close.
	const double R = P.RadiusCm, Cell = LevelCm[2];
	const FVector Up = CentreLocalCm.GetSafeNormal(), X = Up * R;
	const bool bGrid = Civ.Ways() == EWayStyle::Grid;
	// The ground's tilt across the reach: how far it moves a point's height off the surface and its offset across it.
	const double Far = ReachCm + 2.5 * UE_DOUBLE_SQRT_3 * Cell;
	const double Tilt = Far * Far / R + 1000.0;
	FVector E = FVector::CrossProduct(FVector::ZAxisVector, Up);
	E = E.SizeSquared() > 1e-12 ? E.GetUnsafeNormal() : FVector::XAxisVector;
	const FVector N = FVector::CrossProduct(Up, E);
	const FVector Q = X / Cell - FVector(0.5, 0.5, 0.5);
	const FIntVector Base(FMath::FloorToInt32(Q.X), FMath::FloorToInt32(Q.Y), FMath::FloorToInt32(Q.Z));
	const int32 Span = FMath::CeilToInt32(ReachCm / Cell) + 4;
	const double MaxApart = 3.0 * UE_DOUBLE_SQRT_3 * Cell;
	TArray<FVector2D, TInlineAllocator<128>> Pts;
	for (int32 dz = -Span; dz <= Span; ++dz)
	for (int32 dy = -Span; dy <= Span; ++dy)
	for (int32 dx = -Span; dx <= Span; ++dx)
	{
		const FIntVector C = Base + FIntVector(dx, dy, dz);
		const uint32 H = CellHash(C, LevelSalt(2));
		if ((H >> 30) >= LevelKeep[2] || !KeptOf(Civ, H) || (!bGrid && LikesCliffOf(Civ, H))) { continue; }
		const FVector Rel = (FVector(C) + Jitter(H) + FVector(0.5, 0.5, 0.5)) * Cell - X;
		if (FMath::Abs(FVector::DotProduct(Rel, Up)) > Cell * 0.9 + Tilt) { continue; }
		const FVector2D T(FVector::DotProduct(Rel, E), FVector::DotProduct(Rel, N));
		if (T.SizeSquared() > Far * Far) { continue; }
		// Against every point found before it: the first pair whose road may pass within the reach settles it.
		for (const FVector2D& O : Pts)
		{
			const FVector2D Ab = T - O;
			const double L2 = Ab.SizeSquared();
			if (L2 > MaxApart * MaxApart) { continue; }
			const double L = FMath::Sqrt(L2);
			const double U = L2 > 1.0 ? FMath::Clamp(FVector2D::DotProduct(-O, Ab) / L2, 0.0, 1.0) : 0.0;
			if ((O + Ab * U).Size() - 0.15 * L - 450.0 - Tilt <= ReachCm) { return true; }
		}
		Pts.Add(T);
	}
	return false;
}

FString SlonkCities::DescribePaint(const FPlanetTerrainParams& P, const FCivilization& Civ, const FVector& Dir)
{
	const FPaint S = PaintAt(P, Civ, Dir);
	FString Out = S.bSite ? FString::Printf(TEXT("%s %u (%s, radius %.0f m, %.0f m from it)"), S.Site.bCity ? TEXT("city") : TEXT("town"), S.Site.Seed,
		S.bKept ? TEXT("lived at") : TEXT("empty"), S.Site.RadiusCm / 100.0, FVector::Dist(Dir * P.RadiusCm, S.Site.LocalCm) / 100.0) : FString(TEXT("no settlement's ground"));
	if (S.bRoad) { Out += FString::Printf(TEXT("; road %u-%u"), S.HA, S.HB); }
	return Out + FString::Printf(TEXT("; way clearance %.0f cm"), PaintedClearance(P, Civ, S, Dir));
}

void SlonkCities::BuildTown(const FPlanetTerrainParams& P, const FCivilization& Civ, const FTownSite& Town, TArray<FTownBuilding>* OutByKind, int32 MaxBuildings, int32 MaxTrees)
{
	if (Town.bCliff) { BuildCliffTown(P, Civ, Town, OutByKind, MaxBuildings); }
	else if (Civ.IsOrganic()) { BuildGrownTown(P, Civ, Town, OutByKind, MaxBuildings); }
	else if (Civ.Age <= ETechAge::Iron) { BuildVillage(P, Civ, Town, OutByKind, MaxBuildings); }
	else if (Civ.bGlassed)
	{
		// (As it stood, in arrays of its own: the caller's may have other towns in them already.)
		TArray<FTownBuilding> Was[(int32)EBuildingKind::Count];
		BuildGridTown(P, Civ, Town, Was, MaxBuildings, 0);
		Burn(P, Town, Civ.BodyScale, Was);
		for (int32 k = 0; k < (int32)EBuildingKind::Count; ++k) { OutByKind[k].Append(MoveTemp(Was[k])); }
	}
	else { BuildGridTown(P, Civ, Town, OutByKind, MaxBuildings, MaxTrees); }
}

double SlonkCities::GlassAt(const FPlanetTerrainParams& P, const FTownSite& Town, const FVector& Dir)
{
	return FBlast(Town).At(InPlane(FTownFrame(Town), P.RadiusCm, Dir));
}

bool SlonkCities::WildGrowsIn(const FPlanetTerrainParams& P, const FCivilization& Civ, const FTownSite& Town, const FVector& Dir)
{
	// (The glass ends in tongues, a third of its radius out at the most as a rule.)
	return ParkAt(P, Town, Dir) >= 0.7f && !(Civ.bGlassed && GlassAt(P, Town, Dir) < 1.35);
}
