// Slonk - the main valleys of a world's land (LandValleys.h).

#include "LandValleys.h"
#include "LandModel.h"

namespace
{
	FORCEINLINE uint32 ValleyHash(int32 C, uint32 Salt)
	{
		uint32 H = (uint32)C * 0x8DA6B343u ^ Salt * 0xCB1AB31Fu;
		H ^= H >> 15; H *= 0x2C1B3C6Du; H ^= H >> 12; H *= 0x297A2D39u; H ^= H >> 15;
		return H;
	}
	/** -1 to 1. */
	FORCEINLINE double ValleyRand(int32 C, uint32 Salt) { return (ValleyHash(C, Salt) & 0xFFFFF) / 524287.5 - 1.0; }
}

FLandValleys::FLandValleys(const FPlanetTerrainParams& InWorld)
	: World(InWorld)
{
	World.Detail.Reset();
	World.bSmallValleys = false;
	Cell = World.RadiusCm * UE_DOUBLE_PI / (2.0 * FMath::Max(World.Land.IsValid() ? World.Land->N : 1, 1));
}

FLandValleys::FNode FLandValleys::Make(int32 C, bool& bOutDown) const
{
	const FLandModel& M = *World.Land;
	const int32 N = M.N, NN = N * N, F = C / NN, R = C - F * NN, I = R % N, J = R / N;
	bOutDown = false;
	FNode Nd;
	Nd.Dir = M.CellDir(F, I, J);
	// (A lake's outlet's river runs on from its shore: the river's, as the model has it.)
	if (M.Lake[C] >= 100.f) { Nd.Kind = M.IsRiver(C) ? EKind::River : EKind::Lake; Nd.LevelCm = Nd.MeanCm = M.Surface[C]; return Nd; }
	// (The cell's ground at 4 x 4 places, a quarter of a cell apart and each moved about in its own quarter: no finer than
	// the ranges' own ridges.)
	constexpr int32 Np = 4;
	double H[Np * Np], Sum = 0.0;
	FVector D[Np * Np];
	int32 Wet = 0;
	for (int32 k = 0; k < Np * Np; ++k)
	{
		const double Di = ((k % Np) + 0.5 + 0.35 * ValleyRand(C, 11 + k)) / Np, Dj = ((k / Np) + 0.5 + 0.35 * ValleyRand(C, 41 + k)) / Np;
		D[k] = SlonkTerrain::CubeDir(F, -1.0 + (I + Di) * 2.0 / N, -1.0 + (J + Dj) * 2.0 / N);
		H[k] = SlonkTerrain::SampleStructureHeightCm(World, D[k], 2.0e5);
		if (H[k] <= 0.0) { ++Wet; }
		Sum += FMath::Max(H[k], 0.0);
	}
	Nd.MeanCm = Sum / (Np * Np);
	const int32 Rc = M.DownOf(C);
	if (Wet == Np * Np) { Nd.Kind = EKind::Sea; Nd.LevelCm = 0.0; return Nd; }
	Nd.bByWater = Wet > 0 || M.WaterNear[C] != 0;
	// (Where its water runs nowhere: into the sea there; or, on a world without one, it dries up on its lowest ground.)
	if (Rc < 0)
	{
		Nd.Kind = Wet > 0 ? EKind::Sea : EKind::Lake;
		if (Wet == 0) { Nd.LevelCm = H[0]; for (const double V : H) { Nd.LevelCm = FMath::Min(Nd.LevelCm, V); } }
		return Nd;
	}
	if (M.IsRiver(C)) { Nd.Kind = EKind::River; Nd.LevelCm = FMath::Max((double)M.Surface[C], 0.0); return Nd; }
	// (Its valley on the way its water comes and goes, smoothed over the two cells up it and the two down, and over from there
	// toward the third lowest of them over the sea. The cells' water runs on in eighths of a turn; led through a low place in
	// each, seven tenths of the way to it from the cell's middle, every valley swung from side to side once a cell, and a range
	// seen from above was scored with worms.)
	int32 Ord[Np * Np], Num = 0;
	for (int32 k = 0; k < Np * Np; ++k) { if (H[k] > 0.0) { Ord[Num++] = k; } }
	Algo::Sort(MakeArrayView(Ord, Num), [&H](int32 A, int32 B) { return H[A] < H[B] || (H[A] == H[B] && A < B); });
	const int32 K = Ord[FMath::Min(2, Num - 1)];
	auto Middle = [&](int32 X) { const int32 Fx = X / NN, Rx = X - Fx * NN; return M.CellDir(Fx, Rx % N, Rx / N); };
	const FVector Mid = Nd.Dir;
	const int32 Up1 = M.UpOf(C), Up2 = Up1 >= 0 ? M.UpOf(Up1) : -1, Down2 = M.DownOf(Rc);
	const FVector Dn = Middle(Rc), Dn2 = Down2 >= 0 ? Middle(Down2) : Dn * 2.0 - Mid;
	// (At its head, as if it had come straight down to here.)
	const FVector Uq = Up1 >= 0 ? Middle(Up1) : Mid * 2.0 - Dn, Uq2 = Up2 >= 0 ? Middle(Up2) : Uq * 2.0 - Mid;
	const FVector On = (Uq2 + Uq * 4.0 + Mid * 6.0 + Dn * 4.0 + Dn2) / 16.0;
	Nd.Dir = (On + (D[K] - Mid) * 0.3).GetSafeNormal();
	Nd.LevelCm = H[K];
	// (Where that lies in a lake, on a floodplain or in the sea, its valley is that water's, at its level. As a valley of its own
	// at the level of the ground about, the ones running into it came out on the shore hundreds of metres over the water.)
	if (Nd.bByWater)
	{
		const FPlanetTerrainSample S = SlonkTerrain::SampleStructureGround(World, Nd.Dir, 2.0e4);
		if (SlonkLand::IsHeldGround(S))
		{
			Nd.Kind = S.HeightCm <= 0.0 ? EKind::Sea : EKind::Lake;
			Nd.LevelCm = SlonkLand::HeldLevelCm(S);
			return Nd;
		}
	}
	bOutDown = true;
	return Nd;
}

FLandValleys::FNode FLandValleys::NodeOf(int32 C) const
{
	{
		FReadScopeLock Rd(Lock);
		if (const FNode* Nd = Nodes.Find(C)) { return *Nd; }
	}
	// (Down its valleys to the first one known, or to water; then back up, each no lower than the one it runs into and a
	// little over it: a metre a kilometre. And no higher than water grades its bed to: up from that one by a stream's own
	// fall, the gentler the more it drains, as a river climbs gently into a range and leaves its peaks standing a kilometre
	// and two over it. Held to the land's lowest ground alone, the valleys of a high range lay a few hundred metres under it,
	// and it was a plateau scored with small ridges.)
	const FLandModel& M = *World.Land;
	TArray<TPair<int32, FNode>, TInlineAllocator<64>> Way;
	FNode Below;
	bool bBelow = false;
	for (int32 X = C; X >= 0 && Way.Num() < 4096; X = M.DownOf(X))
	{
		{
			FReadScopeLock Rd(Lock);
			if (const FNode* Nd = Nodes.Find(X)) { Below = *Nd; bBelow = true; break; }
		}
		bool bDown = false;
		const FNode Nd = Make(X, bDown);
		Way.Emplace(X, Nd);
		if (!bDown) { break; }
	}
	// (Another thread worked it out meanwhile.)
	if (Way.Num() == 0) { return Below; }
	for (int32 k = Way.Num() - 1; k >= 0; --k)
	{
		FNode& Nd = Way[k].Value;
		if (bBelow && Nd.Kind == EKind::Valley)
		{
			const double Reach = FVector::Dist(Nd.Dir, Below.Dir) * World.RadiusCm;
			const double Graded = Below.LevelCm + BedFall(Way[k].Key) * Reach;
			Nd.LevelCm = FMath::Min(Nd.LevelCm, FMath::Max(Graded, Nd.MeanCm - DeepestCm));
			Nd.LevelCm = FMath::Max3(Nd.LevelCm, Below.LevelCm + 1.0e-3 * Reach, LeastByWater(Way[k].Key, Nd.Dir));
			Nd.MeanCm = FMath::Max(Nd.MeanCm, Nd.LevelCm + 500.0);
		}
		Below = Nd;
		bBelow = true;
	}
	FWriteScopeLock Wr(Lock);
	// (Some 70 B each, the same made again: all let go together where a long flight has gone past so many.)
	if (Nodes.Num() >= 150000) { Nodes.Reset(); }
	for (const TPair<int32, FNode>& W : Way) { Nodes.Add(W.Key, W.Value); }
	return Way[0].Value;
}

double FLandValleys::LeastByWater(int32 C, const FVector& Dir) const
{
	const FLandModel& M = *World.Land;
	double Least = -1.0e30;
	for (int32 K = 0; K < 8; ++K)
	{
		const int32 X = M.Neighbour(C, K);
		const int32 NN = M.N * M.N, F = X / NN, Rr = X - F * NN;
		if (M.IsRiver(X))
		{
			const int32 R = M.DownOf(X);
			for (int32 q = 0; q <= 4; ++q) { Least = FMath::Max(Least, M.RiverLevelAt(X, R, 0.25 * q) - 0.25 * FVector::Dist(M.RiverPoint(X, 0.25 * q), Dir) * World.RadiusCm); }
		}
		// (A lake's outlet's too: its river's and the lake's both.)
		if (M.Lake[X] >= 100.f)
		{
			Least = FMath::Max(Least, (double)M.Surface[X] - 0.25 * FMath::Max(FVector::Dist(M.CellDir(F, Rr % M.N, Rr / M.N), Dir) * World.RadiusCm - 0.5 * Cell, 0.0));
		}
	}
	return Least;
}

double FLandValleys::BedFall(int32 C) const
{
	// (Rise over run: 4 in 100 where 100 km2 drain, by the area to the -0.45, half again as steep on the hardest rock and
	// two thirds as steep on the softest.)
	const FLandModel& M = *World.Land;
	const double Km2 = FMath::Max((double)M.Flow[C], 0.25) * FMath::Square(Cell / 1.0e5);
	return 0.04 * FMath::Pow(Km2 / 100.0, -0.45) * FMath::Lerp(0.67, 1.5, FMath::Clamp((double)SlonkLand::Traits((ERock)M.Rock[C]).Hardness, 0.0, 1.0));
}

FVector FLandValleys::FCourse::At(double T) const
{
	const double T2 = T * T, T3 = T2 * T;
	const FVector A = 0.5 * ((-T3 + 2.0 * T2 - T) * P[0] + (3.0 * T3 - 5.0 * T2 + 2.0) * P[1] + (-3.0 * T3 + 4.0 * T2 + T) * P[2] + (T3 - T2) * P[3]);
	const FVector Way = P[2] - P[1];
	const FVector Left = FVector::CrossProduct(A, Way);	// (as long as the reach, on the unit sphere)
	const double B = Bend[0] * FMath::Sin(UE_DOUBLE_PI * T) + Bend[1] * FMath::Sin(2.0 * UE_DOUBLE_PI * T) + Bend[2] * FMath::Sin(3.0 * UE_DOUBLE_PI * T);
	return (A + Left * B).GetSafeNormal();
}

double FLandValleys::FCourse::LevelCm(double T) const
{
	const double X = FMath::Clamp(1.0 - T / FMath::Max(MeetT, 1.0e-3), 0.0, 1.0);
	return Level1 + (Level0 - Level1) * FMath::Pow(X, 1.3);
}

FLandValleys::FCourse FLandValleys::CourseOf(int32 C) const
{
	{
		FReadScopeLock Rd(CourseLock);
		if (const FCourse* Cr = Courses.Find(C)) { return *Cr; }
	}
	const FCourse Cr = MakeCourse(C);
	FWriteScopeLock Wr(CourseLock);
	// (Some 200 B each, the same made again: all let go together where a long flight has gone past so many.)
	if (Courses.Num() >= 100000) { Courses.Reset(); }
	Courses.Add(C, Cr);
	return Cr;
}

FLandValleys::FCourse FLandValleys::MakeCourse(int32 C) const
{
	FCourse Cr;
	const FNode A = NodeOf(C);
	if (A.Kind != EKind::Valley && A.Kind != EKind::Lake) { return Cr; }
	const FLandModel& M = *World.Land;
	const int32 R = M.DownOf(C), Up = M.UpOf(C), RR = R >= 0 ? M.DownOf(R) : -1;
	if (R < 0) { return Cr; }
	const FNode B = NodeOf(R);
	Cr.P[1] = A.Dir; Cr.P[2] = B.Dir;
	const FNode U = Up >= 0 ? NodeOf(Up) : FNode();
	Cr.P[0] = Up >= 0 && (U.Kind == EKind::Valley || A.Kind == EKind::Lake) ? U.Dir : A.Dir * 2.0 - B.Dir;
	Cr.P[3] = RR >= 0 ? NodeOf(RR).Dir : B.Dir * 2.0 - A.Dir;
	Cr.Bend[0] = 0.06 * ValleyRand(C, 71); Cr.Bend[1] = 0.06 * ValleyRand(C, 72); Cr.Bend[2] = 0.04 * ValleyRand(C, 73);
	Cr.ReachCm = FVector::Dist(A.Dir, B.Dir) * World.RadiusCm;
	// (Under a lake, or on a river's floodplain, where no valley of its own shows: only how it would run on under a lake.)
	if (A.Kind == EKind::Lake) { Cr.DrownFrom = 0.0; Cr.DrownT = 1.0; Cr.bUnder = true; return Cr; }
	Cr.Level0 = A.LevelCm; Cr.Level1 = FMath::Min(B.LevelCm, A.LevelCm);
	Cr.bHas = true;
	// (Where it comes to water, or its floodplain, the next one's or any it meets on the way there: at that water's level, and it
	// ends there. Looked for sixteen times along it, then between the last dry place and the first that is not.)
	if (B.Kind != EKind::Valley || A.bByWater || B.bByWater)
	{
		auto MeetsAt = [&](double T, double& OutLevel)
		{
			const FPlanetTerrainSample S = SlonkTerrain::SampleStructureGround(World, Cr.At(T), 2.0e4);
			if (!SlonkLand::IsHeldGround(S)) { return false; }
			OutLevel = SlonkLand::HeldLevelCm(S);
			return true;
		};
		auto InLakeAt = [&](double T)
		{
			const FPlanetTerrainSample S = SlonkTerrain::SampleStructureGround(World, Cr.At(T), 2.0e4);
			return S.bLakeWater;
		};
		for (int32 k = 1; k < 16; ++k)
		{
			double Level = 0.0;
			if (!MeetsAt(k / 16.0, Level)) { continue; }
			double Dry = (k - 1) / 16.0, Wet = k / 16.0;
			for (int32 h = 0; h < 3; ++h) { const double T = 0.5 * (Dry + Wet); (MeetsAt(T, Level) ? Wet : Dry) = T; }
			Cr.MeetT = Cr.EndT = Cr.DrownT = Wet;
			Cr.Level1 = FMath::Min(Level, Cr.Level0);
			for (int32 q = k; q <= 16 && InLakeAt(q / 16.0); ++q) { Cr.DrownT = q / 16.0; }
			Cr.DrownFrom = Wet;
			Cr.bUnder = Cr.DrownT > Wet;
			break;
		}
	}
	return Cr;
}

double FLandValleys::WantedCm(const FVector& Dir) const
{
	const FLandModel& M = *World.Land;
	int32 F = 0;
	double U = 0.0, V = 0.0;
	SlonkTerrain::FaceUV(Dir, F, U, V);
	const int32 I0 = FMath::FloorToInt32((U + 1.0) * 0.5 * M.N), J0 = FMath::FloorToInt32((V + 1.0) * 0.5 * M.N);
	double Sum = 0.0, W = 0.0;
	TArray<int32, TInlineAllocator<32>> Had;
	for (int32 Dj = -2; Dj <= 2; ++Dj)
	{
		for (int32 Di = -2; Di <= 2; ++Di)
		{
			const int32 C = M.CellOff(F, I0 + Di, J0 + Dj);
			const int32 NN = M.N * M.N, Fc = C / NN, R = C - Fc * NN;
			// (Two cells across: none past there, so a cell leaves the sum smoothly. Once each, where three faces meet.)
			const double X2 = 1.0 - (Dir - M.CellDir(Fc, R % M.N, R / M.N)).SizeSquared() * FMath::Square(World.RadiusCm / (2.0 * Cell));
			if (X2 <= 0.0 || Had.Contains(C)) { continue; }
			Had.Add(C);
			const double Wc = X2 * X2 * X2;
			Sum += Wc * NodeOf(C).MeanCm; W += Wc;
		}
	}
	return W > 0.0 ? Sum / W : 0.0;
}
