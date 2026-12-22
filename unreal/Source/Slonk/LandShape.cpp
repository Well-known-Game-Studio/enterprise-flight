// Slonk - the land shaped by its water between the main valleys (LandShape.h).
//
// The steady state of the stream power law, worked out from the outlets up on a jittered triangulation, is written from
// the description in Cordonnier, Braun, Cani, Benes, Galin, Peytavie and Guérin, "Large Scale Terrain Generation from
// Tectonic Uplift and Fluvial Erosion" (2016). A valley's ground at a time, run on past its divides, and the lowest of
// the surfaces kept: ours.

#include "LandShape.h"
#include "Async/ParallelFor.h"
#include "LandDetail.h"
#include "LandModel.h"

namespace
{
	constexpr int32 ShapeDI[8] = { 1, -1, 0, 0, 1, 1, -1, -1 };
	constexpr int32 ShapeDJ[8] = { 0, 0, 1, -1, 1, -1, 1, -1 };
	/** How far each node lies about its cell's middle (SlonkLand::DetailNode). */
	constexpr double ShapeGraph = 0.8;
	/** Blocks of the lattice's and the grid's points, a side. */
	constexpr int32 CoarseB = 32, FineB = 32;
	constexpr double ShapeFar = 1.0e30;
	constexpr int32 NoOwner = MIN_int32;
	/** How far past a ground the lattice must be had for what is read about it: the land's height smoothed over 12 km, its relief
	 *  over 6 km more, and the climb from the water about it. */
	constexpr double LatticePastCm = 3.0e6;

	FORCEINLINE uint64 ShapeKey(int32 Face, int32 X, int32 Y) { return ((uint64)(uint32)Face << 58) | ((uint64)((uint32)(X + (1 << 28)) & 0x1FFFFFFFu) << 29) | (uint64)((uint32)(Y + (1 << 28)) & 0x1FFFFFFFu); }
	FORCEINLINE int32 ShapeDiv(int32 A, int32 B) { return A >= 0 ? A / B : -((-A + B - 1) / B); }

	FORCEINLINE uint32 ShapeHash(int32 I, int32 J, uint32 Salt)
	{
		uint32 H = (uint32)I * 0x8DA6B343u ^ (uint32)J * 0xD8163841u ^ Salt * 0xCB1AB31Fu;
		H ^= H >> 15; H *= 0x2C1B3C6Du; H ^= H >> 12; H *= 0x297A2D39u; H ^= H >> 15;
		return H;
	}

	struct FShapeQ { double V; int32 K; };
	struct FShapeLess { FORCEINLINE bool operator()(const FShapeQ& A, const FShapeQ& B) const { return A.V < B.V || (A.V == B.V && A.K < B.K); } };
	struct FShapeMore { FORCEINLINE bool operator()(const FShapeQ& A, const FShapeQ& B) const { return A.V > B.V || (A.V == B.V && A.K < B.K); } };

	/** A rectangle's values smoothed as by a bell of so many cells: three box passes each way, its edges held on past it. In
	 *  whole sixteenths of a centimetre, so each comes to the same whatever rectangle about it it is worked out in (as far in
	 *  from its edges as the passes reach): summed along in floating point, two rectangles' came out a hair apart. */
	void ShapeBlur(TArray<double>& A, int32 W, int32 H, double Sigma)
	{
		const int32 R = FMath::Max(1, FMath::RoundToInt32(Sigma)), D = 2 * R + 1;
		TArray<int64> V, T;
		V.SetNumUninitialized(A.Num()); T.SetNumUninitialized(A.Num());
		for (int32 k = 0; k < A.Num(); ++k) { V[k] = FMath::RoundToInt64(A[k] * 16.0); }
		for (int32 p = 0; p < 3; ++p)
		{
			for (int32 j = 0; j < H; ++j)
			{
				const int64* S = &V[j * W];
				int64 Sum = 0;
				for (int32 i = -R; i <= R; ++i) { Sum += S[FMath::Clamp(i, 0, W - 1)]; }
				for (int32 i = 0; i < W; ++i) { T[j * W + i] = Sum; Sum += S[FMath::Min(i + R + 1, W - 1)] - S[FMath::Max(i - R, 0)]; }
			}
			for (int32 i = 0; i < W; ++i)
			{
				int64 Sum = 0;
				for (int32 j = -R; j <= R; ++j) { Sum += T[FMath::Clamp(j, 0, H - 1) * W + i]; }
				for (int32 j = 0; j < H; ++j) { V[j * W + i] = Sum / ((int64)D * D); Sum += T[FMath::Min(j + R + 1, H - 1) * W + i] - T[FMath::Max(j - R, 0) * W + i]; }
			}
		}
		for (int32 k = 0; k < A.Num(); ++k) { A[k] = V[k] / 16.0; }
	}

	/** Twice summed over R cells each way, along the rows then down the columns (T: room for it). */
	void ShapeBox(TArray<double>& A, TArray<double>& T, int32 W, int32 H, int32 R)
	{
		for (int32 p = 0; p < 2; ++p)
		{
			for (int32 j = 0; j < H; ++j)
			{
				double Sum = 0.0;
				for (int32 i = 0; i < FMath::Min(R, W); ++i) { Sum += A[j * W + i]; }
				for (int32 i = 0; i < W; ++i)
				{
					if (i + R < W) { Sum += A[j * W + i + R]; }
					if (i - R - 1 >= 0) { Sum -= A[j * W + i - R - 1]; }
					T[j * W + i] = Sum;
				}
			}
			for (int32 i = 0; i < W; ++i)
			{
				double Sum = 0.0;
				for (int32 j = 0; j < FMath::Min(R, H); ++j) { Sum += T[j * W + i]; }
				for (int32 j = 0; j < H; ++j)
				{
					if (j + R < H) { Sum += T[(j + R) * W + i]; }
					if (j - R - 1 >= 0) { Sum -= T[(j - R - 1) * W + i]; }
					A[j * W + i] = Sum;
				}
			}
		}
	}

	/** The level a place held by the model's water stands at: its ground, or its water's over it, or beside it. */
	/** Whether it is water whose bed stays the model's: a lake, the sea, a river of the field's own. Not a river of the model's:
	 *  its valley and its channel are cut into the shaped land (FLandModel::WaterAt), which lies at its level under it; left out,
	 *  the land as it was came back over a wide river's cells, and stood in its gorge. */
	FORCEINLINE bool IsBed(const FPlanetTerrainSample& S) { return (S.bWater && !S.bModelRiver) || S.HeightCm <= 0.0; }
	FORCEINLINE double HeldLevelCm(const FPlanetTerrainSample& S) { return FMath::Max3(S.HeightCm, S.bWater ? S.WaterCm : S.ShoreCm, 0.0); }
	/** Whether the model's water holds a place: water, or ground beside it as low as its floodplain or its shore. (Held alone
	 *  marks a lake's whole shore, the hillsides over it too: they stood smooth, as the model has them, with a scarp round each
	 *  where the land about was shaped.) */
	FORCEINLINE bool IsHeld(const FPlanetTerrainSample& S) { return S.bWater || S.HeightCm <= 0.0 || (S.Held > 0.5f && S.HeightCm - S.ShoreCm < 1000.0); }
}

/** A block of the lattice's points: the land's height there without its small valleys, and whether it is water or held. */
struct FLandGrounds::FCoarseBlock
{
	float H[CoarseB * CoarseB];
	/** How much of a mountain range's it is (FPlanetTerrainSample::Mountain), in 255ths. */
	uint8 Range[CoarseB * CoarseB];
	/** 0, or as a block of the grid's cells has it (FFineBlock::Floor): 2 held ground, 3 water. */
	uint8 Held[CoarseB * CoarseB];
};

/** A block of the grid's cells: which are floors (water, floodplains, the main valleys'), their levels, and whose valley
 *  runs there (-1: none's). */
struct FLandGrounds::FFineBlock
{
	float Level[FineB * FineB];
	int32 Line[FineB * FineB];
	/** 0: ground; 1: a main valley's floor, the ground to come down to it; 2: ground the model's water holds, 3: its water. */
	uint8 Floor[FineB * FineB];
};

struct FLandGrounds::FLattice
{
	int32 X0 = 0, Y0 = 0, W = 0, H = 0;	// (in lattice steps)
	TArray<double> Wanted, Relief;
	/** Whose ground each point is: a cell of the model's (its valley's or its river's), or -2 less a cell's where it is that
	 *  of the water lying in the cell. */
	TArray<int32> Owner;
	/** The points each one's ground lies over, from the least across and up to the most. */
	TMap<int32, FIntRect> Lies;
	/** The point nearest a cell of the grid. */
	FORCEINLINE int32 At(int32 X, int32 Y, int32 Step) const
	{
		return FMath::Clamp(ShapeDiv(Y + Step / 2, Step) - Y0, 0, H - 1) * W + FMath::Clamp(ShapeDiv(X + Step / 2, Step) - X0, 0, W - 1);
	}
	double Read(const TArray<double>& A, double X, double Y, int32 Step) const
	{
		const double Fx = FMath::Clamp(X / Step - X0, 0.0, W - 1.0), Fy = FMath::Clamp(Y / Step - Y0, 0.0, H - 1.0);
		const int32 I = FMath::Min((int32)Fx, W - 2), J = FMath::Min((int32)Fy, H - 2), K = J * W + I;
		return FMath::Lerp(FMath::Lerp(A[K], A[K + 1], Fx - I), FMath::Lerp(A[K + W], A[K + W + 1], Fx - I), Fy - J);
	}
};

struct FLandGrounds::FGround
{
	/** The cells it lies over, and its surface there, cm (with how much higher it counts past its divides): ShapeFar where it
	 *  has none. */
	int32 X0 = 0, Y0 = 0, W = 0, H = 0;
	TArray<float> Top;
};

/** Blocks kept by their places, each made once by whichever thread comes to it first (the others wait for it: making one waits
 *  on no other's making but a finer block's on its lattice's), the least lately used let go past Most. */
template <typename T>
struct FLandGrounds::TBlocks
{
	struct FSlot
	{
		TSharedPtr<const T, ESPMode::ThreadSafe> Block;
		FEventRef Done{ EEventMode::ManualReset };
		std::atomic<bool> bReady{ false };
		std::atomic<uint64> LastUse{ 0 };
	};
	FRWLock Lock;
	TMap<uint64, TSharedPtr<FSlot, ESPMode::ThreadSafe>> Slots;
	std::atomic<uint64> Clock{ 0 };

	TSharedPtr<const T, ESPMode::ThreadSafe> Get(uint64 Key, int32 Most, TFunctionRef<TSharedPtr<const T, ESPMode::ThreadSafe>()> Make)
	{
		TSharedPtr<FSlot, ESPMode::ThreadSafe> S;
		bool bMine = false;
		{
			FReadScopeLock Rd(Lock);
			if (const TSharedPtr<FSlot, ESPMode::ThreadSafe>* Had = Slots.Find(Key)) { S = *Had; }
		}
		if (!S.IsValid())
		{
			FWriteScopeLock Wr(Lock);
			if (const TSharedPtr<FSlot, ESPMode::ThreadSafe>* Had = Slots.Find(Key)) { S = *Had; }
			else { S = MakeShared<FSlot, ESPMode::ThreadSafe>(); Slots.Add(Key, S); bMine = true; }
		}
		S->LastUse.store(++Clock, std::memory_order_relaxed);
		if (!bMine)
		{
			if (!S->bReady.load()) { S->Done->Wait(); }
			return S->Block;
		}
		S->Block = Make();
		S->bReady.store(true);
		S->Done->Trigger();
		FWriteScopeLock Wr(Lock);
		if (Slots.Num() > Most + Most / 4)
		{
			TArray<TPair<uint64, uint64>> Ages;
			for (const TPair<uint64, TSharedPtr<FSlot, ESPMode::ThreadSafe>>& It : Slots) { if (It.Value->bReady.load()) { Ages.Emplace(It.Value->LastUse.load(), It.Key); } }
			Ages.Sort([](const TPair<uint64, uint64>& A, const TPair<uint64, uint64>& B) { return A.Key < B.Key; });
			for (int32 i = 0; i < Ages.Num() - Most; ++i) { Slots.Remove(Ages[i].Value); }
		}
		return S->Block;
	}
};

FLandGrounds::FLandGrounds(const FPlanetTerrainParams& InWorld, double InCellCm, const TSharedPtr<const FLandValleys, ESPMode::ThreadSafe>& Shared)
	: ValleysPtr(Shared.IsValid() ? Shared : MakeShared<FLandValleys, ESPMode::ThreadSafe>(InWorld)), Valleys(*ValleysPtr), World(Valleys.GetWorld()), CellCm(InCellCm)
{
	// (On coarse cells the creep, over a cell's side squared, would round whole hills away.)
	if (CellCm > 2.0e4) { Tune.CreepTimes = 1; Tune.Creep = 0.06; }
	if (CellCm > 1.0e5) { Tune.Over = 1.12; }
	Coarse = MakeUnique<TBlocks<FCoarseBlock>>();
	Fine = MakeUnique<TBlocks<FFineBlock>>();
	Grounds = MakeUnique<TBlocks<FGround>>();
	NodeU = (CellCm / FMath::Max(World.RadiusCm, 1.0)) / (UE_DOUBLE_PI * 0.25);
	Step = FMath::Clamp(FMath::RoundToInt32(4.0e4 / CellCm), 1, 8);
	for (int32 F = 0; F < 6; ++F)
	{
		// (CubeDir(F, 1, 0) is the middle plus the U way, over the root of two.)
		FaceC[F] = SlonkTerrain::CubeDir(F, 0.0, 0.0);
		FaceU[F] = SlonkTerrain::CubeDir(F, 1.0, 0.0) * UE_DOUBLE_SQRT_2 - FaceC[F];
		FaceV[F] = SlonkTerrain::CubeDir(F, 0.0, 1.0) * UE_DOUBLE_SQRT_2 - FaceC[F];
	}
}

FLandGrounds::~FLandGrounds() = default;

bool FLandGrounds::GridOf(int32 Face, const FVector& Dir, double& OutX, double& OutY) const
{
	const double Xc = FVector::DotProduct(Dir, FaceC[Face]);
	if (Xc <= 0.05) { return false; }
	OutX = (FMath::Atan(FVector::DotProduct(Dir, FaceU[Face]) / Xc) * 4.0 / UE_DOUBLE_PI + 1.0) / NodeU - 0.5;
	OutY = (FMath::Atan(FVector::DotProduct(Dir, FaceV[Face]) / Xc) * 4.0 / UE_DOUBLE_PI + 1.0) / NodeU - 0.5;
	return true;
}

void FLandGrounds::CellsAbout(int32 Face, int32 X0, int32 Y0, int32 X1, int32 Y1, double MarginCm, TArray<int32>& Out) const
{
	// (The model's cells lie on the same faces' warped grid: so many of this grid's to one of them.)
	const FLandModel& M = *World.Land;
	const double Per = 2.0 / (M.N * NodeU), Mc = MarginCm / CellCm;
	const int32 I0 = FMath::FloorToInt32((X0 - Mc) / Per), I1 = FMath::FloorToInt32((X1 + Mc) / Per);
	const int32 J0 = FMath::FloorToInt32((Y0 - Mc) / Per), J1 = FMath::FloorToInt32((Y1 + Mc) / Per);
	TSet<int32> Had;
	for (int32 J = J0; J <= J1; ++J)
	{
		for (int32 I = I0; I <= I1; ++I)
		{
			const int32 C = M.CellOff(Face, I, J);
			bool bHad = false;
			Had.Add(C, &bHad);
			if (!bHad) { Out.Add(C); }
		}
	}
}

FLandValleys::FCourse FLandGrounds::Course(int32 C) const
{
	{
		FReadScopeLock Rd(CourseLock);
		if (const FLandValleys::FCourse* Cr = Courses.Find(C)) { return *Cr; }
	}
	const FLandValleys::FCourse Cr = Valleys.CourseOf(C);
	FWriteScopeLock Wr(CourseLock);
	// (Some 200 B each, the same made again: all let go together where a long flight has gone past so many.)
	if (Courses.Num() >= 100000) { Courses.Reset(); }
	Courses.Add(C, Cr);
	return Cr;
}

TSharedPtr<const FLandGrounds::FCoarseBlock, ESPMode::ThreadSafe> FLandGrounds::CoarseBlock(int32 Face, int32 Bx, int32 By) const
{
	// (6 KB each.)
	return Coarse->Get(ShapeKey(Face, Bx, By), 5000, [&]() { return MakeCoarseBlock(Face, Bx, By); });
}

TSharedPtr<const FLandGrounds::FFineBlock, ESPMode::ThreadSafe> FLandGrounds::FineBlock(int32 Face, int32 Bx, int32 By) const
{
	// (9 KB each.)
	return Fine->Get(ShapeKey(Face, Bx, By), 5000, [&]() { return MakeFineBlock(Face, Bx, By); });
}

TSharedPtr<const FLandGrounds::FCoarseBlock, ESPMode::ThreadSafe> FLandGrounds::MakeCoarseBlock(int32 Face, int32 Bx, int32 By) const
{
	TSharedPtr<FCoarseBlock, ESPMode::ThreadSafe> B = MakeShared<FCoarseBlock, ESPMode::ThreadSafe>();
	for (int32 k = 0; k < CoarseB * CoarseB; ++k)
	{
		const FPlanetTerrainSample S = SlonkTerrain::SampleStructureGround(World, DirAt(Face, (Bx * CoarseB + k % CoarseB) * Step, (By * CoarseB + k / CoarseB) * Step), 2.0e4);
		B->Held[k] = !IsHeld(S) ? 0 : IsBed(S) ? 3 : 2;
		B->H[k] = (float)(IsHeld(S) ? HeldLevelCm(S) : S.HeightCm);
		B->Range[k] = (uint8)FMath::Clamp(FMath::RoundToInt32(255.f * S.Mountain), 0, 255);
	}
	return B;
}

TSharedPtr<const FLandGrounds::FFineBlock, ESPMode::ThreadSafe> FLandGrounds::MakeFineBlock(int32 Face, int32 Bx, int32 By) const
{
	TSharedPtr<FFineBlock, ESPMode::ThreadSafe> B = MakeShared<FFineBlock, ESPMode::ThreadSafe>();
	const FLandModel& M = *World.Land;
	const int32 X0 = Bx * FineB, Y0 = By * FineB;
	for (int32 k = 0; k < FineB * FineB; ++k) { B->Level[k] = 0.f; B->Line[k] = -1; B->Floor[k] = 0; }
	// (Each main valley that runs through it, and each river, the lowest where two do.)
	TArray<int32> Cells;
	CellsAbout(Face, X0, Y0, X0 + FineB, Y0 + FineB, 1.6 * Valleys.CellCm(), Cells);
	uint8 Near[FineB * FineB] = { 0 };
	const int32 NearC = FMath::Max(FMath::CeilToInt32(6.0e4 / CellCm), 1);
	for (const int32 C : Cells)
	{
		const bool bRiver = Valleys.NodeOf(C).Kind == FLandValleys::EKind::River;
		const FLandValleys::FCourse Cr = bRiver ? FLandValleys::FCourse() : Course(C);
		if (!bRiver && !Cr.bHas) { continue; }
		const int32 R = M.DownOf(C), Ns = FMath::Max(FMath::CeilToInt32(2.5 * (bRiver ? M.RiverReachCm(C) : Cr.ReachCm) / CellCm), 2);
		for (int32 s = 0; s <= Ns; ++s)
		{
			const double T = (double)s / Ns;
			double X = 0.0, Y = 0.0;
			if (!GridOf(Face, bRiver ? M.RiverPoint(C, T) : Cr.At(T), X, Y)) { continue; }
			const int32 I = FMath::RoundToInt32(X) - X0, J = FMath::RoundToInt32(Y) - Y0;
			if (bRiver && I >= -NearC && J >= -NearC && I < FineB + NearC && J < FineB + NearC)
			{
				for (int32 b = FMath::Max(J - NearC, 0); b <= FMath::Min(J + NearC, FineB - 1); ++b)
				{
					for (int32 a = FMath::Max(I - NearC, 0); a <= FMath::Min(I + NearC, FineB - 1); ++a) { Near[b * FineB + a] = 1; }
				}
			}
			if (I < 0 || J < 0 || I >= FineB || J >= FineB) { continue; }
			const float Lv = (float)FMath::Max(bRiver ? M.RiverLevelAt(C, R, T) : Cr.LevelCm(T), 0.0);
			const int32 k = J * FineB + I;
			if (B->Line[k] < 0 || Lv < B->Level[k]) { B->Line[k] = C; B->Level[k] = Lv; B->Floor[k] = 1; }
		}
	}
	// (Where the lattice's points are the grid's own cells, they have the water already.)
	if (Step == 1)
	{
		static_assert(CoarseB == FineB, "the lattice's blocks are the grid's where a step is a cell");
		const TSharedPtr<const FCoarseBlock, ESPMode::ThreadSafe> L = CoarseBlock(Face, Bx, By);
		for (int32 k = 0; k < FineB * FineB; ++k) { if (L->Held[k]) { B->Floor[k] = L->Held[k]; B->Level[k] = L->H[k]; } }
		return B;
	}
	// (And where the water and its floodplains lie, read off the land where there may be any: by a river's course, and where
	// a point of the lattice about it is water or held.)
	for (int32 k = 0; k < FineB * FineB; ++k)
	{
		const int32 X = X0 + k % FineB, Y = Y0 + k / FineB, Lx = ShapeDiv(X, Step), Ly = ShapeDiv(Y, Step);
		bool bLook = Near[k] != 0;
		for (int32 q = 0; q < 4 && !bLook; ++q)
		{
			const int32 Px = Lx + (q & 1), Py = Ly + (q >> 1), Cx = ShapeDiv(Px, CoarseB), Cy = ShapeDiv(Py, CoarseB);
			bLook = CoarseBlock(Face, Cx, Cy)->Held[(Py - Cy * CoarseB) * CoarseB + Px - Cx * CoarseB] != 0;
		}
		if (!bLook) { continue; }
		const FPlanetTerrainSample S = SlonkTerrain::SampleStructureGround(World, DirAt(Face, X, Y), 2.0e4);
		if (IsHeld(S)) { B->Floor[k] = IsBed(S) ? 3 : 2; B->Level[k] = (float)HeldLevelCm(S); }
	}
	return B;
}

void FLandGrounds::MakeLattice(int32 Face, int32 X0, int32 Y0, int32 X1, int32 Y1, FLattice& L) const
{
	const FLandModel& M = *World.Land;
	const double StepCm = Step * CellCm;
	L.X0 = ShapeDiv(X0, Step); L.Y0 = ShapeDiv(Y0, Step);
	L.W = ShapeDiv(X1, Step) + 2 - L.X0; L.H = ShapeDiv(Y1, Step) + 2 - L.Y0;
	const int32 W = L.W, H = L.H, NN = W * H;
	TArray<double> Base, Floor, Range;
	TArray<uint8> Held;
	Base.SetNumUninitialized(NN); Range.SetNumUninitialized(NN); Floor.SetNumUninitialized(NN); Held.SetNumUninitialized(NN);
	L.Owner.Init(NoOwner, NN);
	// (Its blocks and the valleys about it made ready together, on all the threads there are; then read one after another.)
	TArray<int32> Cells;
	CellsAbout(Face, X0, Y0, X1, Y1, 1.6 * Valleys.CellCm(), Cells);
	{
		const int32 Bx0 = ShapeDiv(L.X0, CoarseB), By0 = ShapeDiv(L.Y0, CoarseB), Nx = ShapeDiv(L.X0 + W - 1, CoarseB) - Bx0 + 1, Ny = ShapeDiv(L.Y0 + H - 1, CoarseB) - By0 + 1;
		ParallelFor(TEXT("LandBlocks"), Nx * Ny, 1, [&](int32 b) { CoarseBlock(Face, Bx0 + b % Nx, By0 + b / Nx); }, EParallelForFlags::BackgroundPriority);
		ParallelFor(TEXT("LandCourses"), Cells.Num(), 8, [&](int32 c) { if (Valleys.NodeOf(Cells[c]).Kind == FLandValleys::EKind::Valley) { Course(Cells[c]); } }, EParallelForFlags::BackgroundPriority);
	}
	for (int32 By = ShapeDiv(L.Y0, CoarseB); By <= ShapeDiv(L.Y0 + H - 1, CoarseB); ++By)
	{
		for (int32 Bx = ShapeDiv(L.X0, CoarseB); Bx <= ShapeDiv(L.X0 + W - 1, CoarseB); ++Bx)
		{
			const TSharedPtr<const FCoarseBlock, ESPMode::ThreadSafe> B = CoarseBlock(Face, Bx, By);
			for (int32 j = FMath::Max(By * CoarseB, L.Y0); j < FMath::Min((By + 1) * CoarseB, L.Y0 + H); ++j)
			{
				for (int32 i = FMath::Max(Bx * CoarseB, L.X0); i < FMath::Min((Bx + 1) * CoarseB, L.X0 + W); ++i)
				{
					const int32 k = (j - L.Y0) * W + i - L.X0, q = (j - By * CoarseB) * CoarseB + i - Bx * CoarseB;
					Base[k] = FMath::Max((double)B->H[q], 0.0); Range[k] = B->Range[q] / 255.0; Held[k] = B->Held[q]; Floor[k] = Held[k] ? Base[k] : ShapeFar;
				}
			}
		}
	}
	// (The main valleys' floors on it, and the rivers'.)
	for (const int32 C : Cells)
	{
		const bool bRiver = Valleys.NodeOf(C).Kind == FLandValleys::EKind::River;
		const FLandValleys::FCourse Cr = bRiver ? FLandValleys::FCourse() : Course(C);
		if (!bRiver && !Cr.bHas) { continue; }
		const int32 R = M.DownOf(C), Ns = FMath::Max(FMath::CeilToInt32(2.5 * (bRiver ? M.RiverReachCm(C) : Cr.ReachCm) / StepCm), 2);
		for (int32 s = 0; s <= Ns; ++s)
		{
			const double T = (double)s / Ns;
			double X = 0.0, Y = 0.0;
			if (!GridOf(Face, bRiver ? M.RiverPoint(C, T) : Cr.At(T), X, Y)) { continue; }
			const int32 I = FMath::RoundToInt32(X / Step) - L.X0, J = FMath::RoundToInt32(Y / Step) - L.Y0;
			if (I < 0 || J < 0 || I >= W || J >= H) { continue; }
			const int32 k = J * W + I;
			if (Held[k] && !bRiver) { continue; }
			const double Lv = FMath::Max(bRiver ? M.RiverLevelAt(C, R, T) : Cr.LevelCm(T), 0.0);
			if (L.Owner[k] == NoOwner || Lv < Floor[k]) { L.Owner[k] = C; if (!Held[k]) { Floor[k] = Lv; } }
		}
	}
	// (A floodplain's is the river's whose course lies nearest on it, out to 6 km; other water's goes by the model's cells.)
	{
		TArray<int32> Q;
		for (int32 k = 0; k < NN; ++k) { if (Held[k] && L.Owner[k] != NoOwner) { Q.Add(k); } }
		const int32 Most = FMath::CeilToInt32(6.0e5 / StepCm);
		for (int32 d = 0, From = 0; d < Most && From < Q.Num(); ++d)
		{
			const int32 To = Q.Num();
			for (int32 s = From; s < To; ++s)
			{
				const int32 I = Q[s] % W, J = Q[s] / W;
				for (int32 n = 0; n < 4; ++n)
				{
					const int32 a = I + ShapeDI[n], b = J + ShapeDJ[n];
					if (a < 0 || b < 0 || a >= W || b >= H) { continue; }
					const int32 k = b * W + a;
					if (Held[k] && L.Owner[k] == NoOwner && Base[k] > 0.0) { L.Owner[k] = L.Owner[Q[s]]; Q.Add(k); }
				}
			}
			From = To;
		}
		for (int32 k = 0; k < NN; ++k)
		{
			if (Held[k] && L.Owner[k] == NoOwner) { L.Owner[k] = -2 - M.CellAt(DirAt(Face, (L.X0 + k % W) * Step, (L.Y0 + k / W) * Step)); }
		}
	}
	// (Out from where E is had: each point from the one that reaches it lowest.)
	auto Spread = [&](TArray<double>& E, TFunctionRef<double(int32, int32, double)> Rise, TFunctionRef<void(int32, int32)> Took)
	{
		TArray<FShapeQ> Heap;
		Heap.Reserve(NN);
		for (int32 k = 0; k < NN; ++k) { if (E[k] < ShapeFar) { Heap.Add({ E[k], k }); } }
		Heap.Heapify(FShapeLess());
		while (Heap.Num() > 0)
		{
			FShapeQ It;
			Heap.HeapPop(It, FShapeLess(), EAllowShrinking::No);
			if (It.V > E[It.K]) { continue; }
			const int32 I = It.K % W, J = It.K / W;
			for (int32 n = 0; n < 8; ++n)
			{
				const int32 a = I + ShapeDI[n], b = J + ShapeDJ[n];
				if (a < 0 || b < 0 || a >= W || b >= H) { continue; }
				const int32 k = b * W + a;
				const double V = It.V + Rise(k, It.K, StepCm * (n < 4 ? 1.0 : UE_DOUBLE_SQRT_2));
				if (V < E[k]) { E[k] = V; Took(k, It.K); Heap.HeapPush({ V, k }, FShapeLess()); }
			}
		}
	};
	// ---- the height the land comes to: as it is, smoothed; in a range no less over the floors about than its peaks need to
	// stand over its valleys (where lakes high in it hold those near its top, it would else be a plateau scored with small
	// ridges); by the water climbing gently toward it ----
	TArray<double> Near = Floor;
	{
		TArray<double> D;
		D.SetNumUninitialized(NN);
		for (int32 k = 0; k < NN; ++k) { D[k] = Floor[k] < ShapeFar ? 0.0 : ShapeFar; }
		Spread(D, [](int32, int32, double Dc) { return Dc; }, [&Near](int32 To, int32 From) { Near[To] = Near[From]; });
		for (double& V : Near) { V = V < ShapeFar ? V : 0.0; }
	}
	L.Wanted = Base;
	ShapeBlur(L.Wanted, W, H, Tune.WantedSigma / StepCm);
	{
		TArray<double> E, Close = Base, Low = Near;
		ShapeBlur(Low, W, H, 2.0e5 / StepCm);
		for (double& V : Range) { V *= 1.0e4; }
		ShapeBlur(Range, W, H, 2.0e5 / StepCm);
		E.SetNumUninitialized(NN);
		for (int32 k = 0; k < NN; ++k)
		{
			L.Wanted[k] = FMath::Max(L.Wanted[k], Low[k] + Tune.RangeRelief * World.ReliefCm * FMath::Max(Range[k] * 1.0e-4 - 0.05, 0.0));
			E[k] = Held[k] ? Base[k] : ShapeFar;
		}
		Spread(E, [&](int32, int32, double D) { return Tune.Climb * D; }, [](int32, int32) {});
		ShapeBlur(Close, W, H, 6.0e4 / StepCm);
		for (int32 k = 0; k < NN; ++k) { L.Wanted[k] = FMath::Min(L.Wanted[k], FMath::Max(E[k], Close[k])); }
	}
	// ---- the land's relief about: how far that stands over the nearest floor, smoothed ----
	L.Relief.SetNumUninitialized(NN);
	for (int32 k = 0; k < NN; ++k) { L.Relief[k] = FMath::Max(L.Wanted[k] - Near[k], Tune.Least); }
	ShapeBlur(L.Relief, W, H, 2.0e5 / StepCm);
	// (Whole sixteenths of a centimetre again, so they are the same from any lattice.)
	for (int32 k = 0; k < NN; ++k) { L.Wanted[k] = FMath::RoundToDouble(L.Wanted[k] * 16.0) / 16.0; }
	// ---- whose ground is whose: the floor from which the land climbs to a place lowest, at the slope it has about, and by no
	// less than the land itself rises on the way (or the sea's ground, climbing gently, ran up over highlands with valleys of
	// their own) ----
	{
		TArray<double> E = Floor;
		Spread(E, [&](int32 To, int32 From, double D) { return FMath::Max(FMath::Clamp(L.Relief[To] / 1.5e5, 0.01, 0.8 * Tune.SlopeMax) * D, L.Wanted[To] - L.Wanted[From]); }, [&L](int32 To, int32 From) { L.Owner[To] = L.Owner[From]; });
	}
	for (int32 k = 0; k < NN; ++k)
	{
		if (L.Owner[k] == NoOwner) { continue; }
		const FIntPoint At(k % W, k / W);
		if (FIntRect* Rc = L.Lies.Find(L.Owner[k])) { Rc->Include(At); }
		else { L.Lies.Add(L.Owner[k], FIntRect(At, At)); }
	}
}

TSharedPtr<const FLandGrounds::FGround, ESPMode::ThreadSafe> FLandGrounds::MakeGround(int32 Face, int32 Owner, const FLattice& L) const
{
	const double T0 = FPlatformTime::Seconds();
	TSharedPtr<FGround, ESPMode::ThreadSafe> G = MakeShared<FGround, ESPMode::ThreadSafe>();
	const FIntRect* Lies = L.Lies.Find(Owner);
	if (!Lies) { return G; }
	const int32 I0 = Lies->Min.X, J0 = Lies->Min.Y, I1 = Lies->Max.X, J1 = Lies->Max.Y;
	const int32 Past = FMath::Max(FMath::RoundToInt32(Tune.Past / CellCm), 2), Pad = Past + Step + 1;
	G->X0 = (L.X0 + I0) * Step - Pad; G->Y0 = (L.Y0 + J0) * Step - Pad;
	G->W = (I1 - I0) * Step + 2 * Pad + 1; G->H = (J1 - J0) * Step + 2 * Pad + 1;
	const int32 W = G->W, H = G->H, Num = W * H;
	G->Top.Init((float)ShapeFar, Num);
	// (Its cells: floors (1: ground; 2: another's floor; 3: its own); its own ground, then so many cells on past it, floors
	// aside.)
	TArray<uint8> Floor;
	TArray<float> Level;
	TArray<int32> Local, Cells;
	TArray<uint16> Beyond;
	Floor.SetNumUninitialized(Num); Level.SetNumUninitialized(Num); Local.Init(-1, Num);
	for (int32 By = ShapeDiv(G->Y0, FineB); By <= ShapeDiv(G->Y0 + H - 1, FineB); ++By)
	{
		for (int32 Bx = ShapeDiv(G->X0, FineB); Bx <= ShapeDiv(G->X0 + W - 1, FineB); ++Bx)
		{
			const TSharedPtr<const FFineBlock, ESPMode::ThreadSafe> B = FineBlock(Face, Bx, By);
			for (int32 j = FMath::Max(By * FineB, G->Y0); j < FMath::Min((By + 1) * FineB, G->Y0 + H); ++j)
			{
				for (int32 i = FMath::Max(Bx * FineB, G->X0); i < FMath::Min((Bx + 1) * FineB, G->X0 + W); ++i)
				{
					const int32 k = (j - G->Y0) * W + i - G->X0, q = (j - By * FineB) * FineB + i - Bx * FineB;
					Level[k] = B->Level[q];
					const int32 Whose = B->Line[q] >= 0 ? B->Line[q] : L.Owner[L.At(i, j, Step)];
					Floor[k] = B->Floor[q] == 0 ? 1 : Whose == Owner ? 3 : 2;
				}
			}
		}
	}
	for (int32 k = 0; k < Num; ++k)
	{
		if (Floor[k] == 1 && L.Owner[L.At(G->X0 + k % W, G->Y0 + k / W, Step)] == Owner) { Local[k] = Cells.Num(); Cells.Add(k); Beyond.Add(0); }
	}
	const int32 Own = Cells.Num();
	if (Own == 0) { return G; }
	for (int32 d = 1, From = 0; d <= Past; ++d)
	{
		const int32 To = Cells.Num();
		for (int32 s = From; s < To; ++s)
		{
			const int32 I = Cells[s] % W, J = Cells[s] / W;
			for (int32 n = 0; n < 4; ++n)
			{
				const int32 a = I + ShapeDI[n], b = J + ShapeDJ[n];
				if (a < 0 || b < 0 || a >= W || b >= H) { continue; }
				const int32 k = b * W + a;
				if (Local[k] >= 0 || Floor[k] != 1) { continue; }
				Local[k] = Cells.Num(); Cells.Add(k); Beyond.Add((uint16)d);
			}
		}
		From = To;
	}
	// ---- its graph: each cell's node moved about its middle, the squares between split by their shorter diagonals ----
	const int32 N = Cells.Num();
	const uint32 Salt = (uint32)Face + 1;
	TArray<int32> Nb;
	TArray<float> Far;
	Nb.Init(-1, N * 8); Far.Init(1.f, N * 8);
	TArray<double> Hh, Lv, Fill, Area, Ks, Tmp, Exit, ExitFar, WantOf, Got, Asked;
	for (TArray<double>* A : { &Hh, &Lv, &Fill, &Area, &Ks, &Tmp, &Exit, &ExitFar, &WantOf, &Got, &Asked }) { A->SetNumUninitialized(N); }
	for (int32 c = 0; c < N; ++c)
	{
		const int32 k = Cells[c], I = k % W, J = k / W, X = G->X0 + I, Y = G->Y0 + J;
		const FVector2D P = SlonkLand::DetailNode(X, Y, ShapeGraph, Salt);
		Exit[c] = ShapeFar; ExitFar[c] = 1.0;
		for (int32 n = 0; n < 8; ++n)
		{
			const int32 a = I + ShapeDI[n], b = J + ShapeDJ[n];
			if (a < 0 || b < 0 || a >= W || b >= H) { continue; }
			const int32 q = b * W + a;
			if (Floor[q] != 3 && Local[q] < 0) { continue; }
			// (A corner is joined only where the square between is split along it.)
			if (n >= 4 && SlonkLand::DetailDiagonalUp(FMath::Min(X, X + ShapeDI[n]), FMath::Min(Y, Y + ShapeDJ[n]), ShapeGraph, Salt) != (ShapeDI[n] == ShapeDJ[n])) { continue; }
			const double D = FVector2D::Distance(P, SlonkLand::DetailNode(X + ShapeDI[n], Y + ShapeDJ[n], ShapeGraph, Salt));
			Far[c * 8 + n] = (float)D;
			if (Floor[q] == 3) { if ((double)Level[q] < Exit[c]) { Exit[c] = Level[q]; ExitFar[c] = D; } }
			else { Nb[c * 8 + n] = Local[q]; }
		}
		WantOf[c] = L.Read(L.Wanted, X, Y, Step);
		Hh[c] = WantOf[c] + 2000.0 * ((ShapeHash(X, Y, 77 + Salt) & 0xFFFF) / 65535.0);
		// (How steeply its water falls at a square kilometre, to begin with: by the relief about.)
		Ks[c] = FMath::Clamp(L.Read(L.Relief, X, Y, Step) / 6.0e5, 1.0e-3, 2.0);
	}
	// (Smoothed over its own ground alone, and past it from there.)
	const int32 R = FMath::Max(1, FMath::RoundToInt32(Tune.MatchSigma / CellCm));
	TArray<double> Bv, Bw, Bt;
	Bt.SetNumUninitialized(Num);
	Bw.Init(0.0, Num);
	for (int32 c = 0; c < Own; ++c) { Bw[Cells[c]] = 1.0; }
	ShapeBox(Bw, Bt, W, H, R);
	auto Ease = [&](TArray<double>& V)
	{
		double Mean = 0.0;
		Bv.Init(0.0, Num);
		for (int32 c = 0; c < Own; ++c) { Bv[Cells[c]] = V[c]; Mean += V[c]; }
		Mean /= Own;
		ShapeBox(Bv, Bt, W, H, R);
		for (int32 c = 0; c < N; ++c) { const int32 k = Cells[c]; V[c] = Bw[k] > 0.5 ? Bv[k] / Bw[k] : Mean; }
	};
	// ---- its passes ----
	TArray<int32> Rec, Stack;
	TArray<uint8> Seen;
	TArray<FShapeQ> Heap;
	Rec.SetNumUninitialized(N); Seen.SetNumUninitialized(N); Stack.Reserve(N); Heap.Reserve(N);
	const double Km2 = FMath::Square(CellCm / 1.0e5), S2 = FMath::Square(Tune.SlopeMax);
	for (int32 Pass = 0; Pass < Tune.Passes; ++Pass)
	{
		// (Its ways out: the flood from its floor, a hollow filled to its lip and a hair more each step.)
		FMemory::Memzero(Seen.GetData(), N);
		Stack.Reset(); Heap.Reset();
		for (int32 c = 0; c < N; ++c)
		{
			Rec[c] = -1;
			if (Exit[c] < ShapeFar) { Fill[c] = FMath::Max(Hh[c], Exit[c] + 1.0e-3); Seen[c] = 1; Rec[c] = -2; Heap.Add({ Fill[c], c }); }
		}
		Heap.Heapify(FShapeLess());
		while (Heap.Num() > 0)
		{
			FShapeQ It;
			Heap.HeapPop(It, FShapeLess(), EAllowShrinking::No);
			Stack.Add(It.K);
			for (int32 n = 0; n < 8; ++n)
			{
				const int32 q = Nb[It.K * 8 + n];
				if (q < 0 || Seen[q]) { continue; }
				Seen[q] = 1; Rec[q] = It.K; Fill[q] = FMath::Max(Hh[q], Fill[It.K] + 1.0e-3);
				Heap.HeapPush({ Fill[q], q }, FShapeLess());
			}
		}
		// (Each place's way down, the steepest of its neighbours down the filled land; and what each drains.)
		for (const int32 c : Stack)
		{
			double Best = Exit[c] < ShapeFar ? (Fill[c] - Exit[c]) / ExitFar[c] : 0.0;
			int32 Br = Exit[c] < ShapeFar ? -2 : Rec[c];
			for (int32 n = 0; n < 8; ++n)
			{
				const int32 q = Nb[c * 8 + n];
				if (q < 0) { continue; }
				const double D = (Fill[c] - Fill[q]) / Far[c * 8 + n];
				if (D > Best) { Best = D; Br = q; }
			}
			Rec[c] = Br;
			Area[c] = 1.0;
		}
		for (int32 s = Stack.Num() - 1; s >= 0; --s) { const int32 c = Stack[s]; if (Rec[c] >= 0) { Area[Rec[c]] += Area[c]; } }
		// (From its floor up, each over the one it drains to by its fall there, easing to the steepest a hillside stands: well
		// before it, so what gathers water down a steep flank still lies gentler than the ribs beside it, and cuts into it.)
		for (const int32 c : Stack)
		{
			const int32 q = Rec[c];
			double D = ExitFar[c], Hr = Exit[c];
			Lv[c] = Exit[c];
			if (q >= 0)
			{
				Hr = Hh[q]; Lv[c] = Lv[q];
				for (int32 n = 0; n < 8; ++n) { if (Nb[c * 8 + n] == q) { D = Far[c * 8 + n]; break; } }
			}
			double Fall = Ks[c] * FMath::Pow(Area[c] * Km2 + Tune.HeadKm2, -Tune.AreaPower);
			Fall = Tune.SlopeMax * Fall / FMath::Sqrt(S2 + FMath::Square(Fall));
			Hh[c] = Hr + Fall * D * CellCm;
		}
		for (int32 t = 0; t < Tune.CreepTimes; ++t)
		{
			for (int32 c = 0; c < N; ++c)
			{
				double Sum = 0.0;
				for (int32 n = 0; n < 4; ++n) { const int32 q = Nb[c * 8 + n]; if (q >= 0) { Sum += Hh[q] - Hh[c]; } }
				Tmp[c] = Hh[c] + Tune.Creep * Sum;
			}
			Swap(Hh, Tmp);
		}
		// (Its uplift put right where it stands higher or lower than the land is to, over the floor it drains to now.)
		if (Pass < Tune.Passes - 3)
		{
			for (int32 c = 0; c < N; ++c)
			{
				if (!Seen[c]) { Lv[c] = WantOf[c]; }
				Got[c] = FMath::Max(Hh[c] - Lv[c], 0.0); Asked[c] = Tune.Over * FMath::Max(WantOf[c] - Lv[c], Tune.Least);
			}
			Ease(Got); Ease(Asked);
			for (int32 c = 0; c < N; ++c) { Ks[c] = FMath::Clamp(Ks[c] * FMath::Pow(FMath::Clamp(Asked[c] / FMath::Max(Got[c], 100.0), 0.2, 5.0), 0.7), 5.0e-4, 3.0); }
		}
	}
	for (int32 c = 0; c < N; ++c) { if (Seen[c]) { G->Top[Cells[c]] = (float)(Hh[c] + Tune.PastRise * Beyond[c] * CellCm); } }
	Made.fetch_add(1);
	MadeMicros.fetch_add((int64)((FPlatformTime::Seconds() - T0) * 1.0e6));
	return G;
}

TSharedPtr<const FLandGrounds::FGround, ESPMode::ThreadSafe> FLandGrounds::Ground(int32 Face, int32 Owner, const FLattice& L) const
{
	// (Some 100 KB each on cells of 100 m, by their area on coarser: as many as a view's tiles share.)
	return Grounds->Get(((uint64)Face << 40) | (uint64)(uint32)Owner, CellCm > 1.0e5 ? 8192 : CellCm > 2.0e4 ? 2048 : 512, [&]() { return MakeGround(Face, Owner, L); });
}

int32 FLandGrounds::Shape(int32 Face, int32 X0, int32 Y0, int32 S, TArray<float>& OutH, TArray<uint8>& OutShaped) const
{
	// (Some way about it, for what is done where two sides of a divide meet, and for the valleys' own sides: as far as the side of
	// one a kilometre and a half over its neighbour's floor runs down to it, and what that leaves steeper than a slope stands.)
	const int32 Rim = FMath::CeilToInt32(4.0e5 / CellCm) + 4, W = S + 2 * Rim, Xa = X0 - Rim, Ya = Y0 - Rim, Num = W * W;
	const int32 Past = FMath::CeilToInt32(Tune.Past / CellCm) + 2 * Step, Wide = FMath::CeilToInt32((4.0 * Valleys.CellCm() + LatticePastCm) / CellCm);
	TArray<int32> Owners;
	TArray<float> Wanted, Climbs;
	// (The lattice out so far that each ground that reaches the square, and all it is worked out from, lies well within it, and
	// comes out the same from this one as from any other square's: a ground's own reach goes by the model's cells, but what
	// is read about it by its smoothings' reach, in km, however small the world's cells are.)
	FLattice L;
	{
		MakeLattice(Face, Xa - Wide, Ya - Wide, Xa + W + Wide, Ya + W + Wide, L);
		TSet<int32> Had;
		for (int32 k = 0; k < L.W * L.H; ++k)
		{
			const int32 X = (L.X0 + k % L.W) * Step, Y = (L.Y0 + k / L.W) * Step;
			if (X < Xa - Past || Y < Ya - Past || X > Xa + W + Past || Y > Ya + W + Past || L.Owner[k] == NoOwner) { continue; }
			bool bHad = false;
			Had.Add(L.Owner[k], &bHad);
			if (!bHad) { Owners.Add(L.Owner[k]); }
		}
		Wanted.SetNumUninitialized(Num);
		Climbs.SetNumUninitialized(Num);
		for (int32 k = 0; k < Num; ++k)
		{
			Wanted[k] = (float)L.Read(L.Wanted, Xa + k % W, Ya + k / W, Step);
			// (How steeply a valley's side rises from its floor at the least: by the relief about, hardly at all on a plain.)
			Climbs[k] = (float)FMath::Clamp(0.25 * L.Read(L.Relief, Xa + k % W, Ya + k / W, Step) / 1.5e5, 0.001, 0.06);
		}
	}
	TArray<TSharedPtr<const FGround, ESPMode::ThreadSafe>> Gs;
	Gs.SetNum(Owners.Num());
	ParallelFor(TEXT("LandGrounds"), Owners.Num(), CellCm > 1.0e5 ? 16 : CellCm > 2.0e4 ? 4 : 1, [&](int32 i) { Gs[i] = Ground(Face, Owners[i], L); }, EParallelForFlags::BackgroundPriority);
	// ---- the lowest of them ----
	TArray<double> Hh, Side;
	TArray<uint8> Floor;
	Hh.Init(ShapeFar, Num); Floor.Init(0, Num); Side.Init(-ShapeFar, Num);
	for (const TSharedPtr<const FGround, ESPMode::ThreadSafe>& G : Gs)
	{
		if (!G.IsValid() || G->Top.Num() == 0) { continue; }
		for (int32 j = FMath::Max(G->Y0, Ya); j < FMath::Min(G->Y0 + G->H, Ya + W); ++j)
		{
			for (int32 i = FMath::Max(G->X0, Xa); i < FMath::Min(G->X0 + G->W, Xa + W); ++i)
			{
				double& V = Hh[(j - Ya) * W + i - Xa];
				V = FMath::Min(V, (double)G->Top[(j - G->Y0) * G->W + i - G->X0]);
			}
		}
	}
	TArray<FShapeQ> Heap;
	Heap.Reserve(Num);
	for (int32 By = ShapeDiv(Ya, FineB); By <= ShapeDiv(Ya + W - 1, FineB); ++By)
	{
		for (int32 Bx = ShapeDiv(Xa, FineB); Bx <= ShapeDiv(Xa + W - 1, FineB); ++Bx)
		{
			const TSharedPtr<const FFineBlock, ESPMode::ThreadSafe> B = FineBlock(Face, Bx, By);
			for (int32 j = FMath::Max(By * FineB, Ya); j < FMath::Min((By + 1) * FineB, Ya + W); ++j)
			{
				for (int32 i = FMath::Max(Bx * FineB, Xa); i < FMath::Min((Bx + 1) * FineB, Xa + W); ++i)
				{
					const int32 k = (j - Ya) * W + i - Xa, q = (j - By * FineB) * FineB + i - Bx * FineB;
					Floor[k] = B->Floor[q];
					if (Floor[k] != 0) { Hh[k] = B->Level[q]; }
					else if (Hh[k] >= ShapeFar) { Hh[k] = Wanted[k]; }
					// (The sea's level aside: nothing lies lower than it here.)
					if (Floor[k] != 0 && Hh[k] > 0.0) { Side[k] = Hh[k]; Heap.Add({ Side[k], k }); }
				}
			}
		}
	}
	// (A valley's sides rise from its floor for 300 m, whatever lies lower past them, and only then may fall away, and so the
	// land by a river's floodplain or a lake: where a neighbour's surface runs in under it, it would else stand on a dam. The
	// rise first, from the floors a place lies within 300 m of, the one that leaves it highest; then the fall from what they
	// raise, a slope down from each: each the most of what the places about it give, so it comes to the same in whatever order
	// it is worked out. One walk of rising and then falling steps from the floors came out by which way it reached a place
	// first.)
	const double SideCm = FMath::Max(3.0e4, 1.5 * CellCm);
	{
		const int32 Rc = FMath::CeilToInt32(SideCm / CellCm);
		for (const FShapeQ& Fl : Heap)
		{
			const int32 I = Fl.K % W, J = Fl.K / W;
			for (int32 b = FMath::Max(J - Rc, 0); b <= FMath::Min(J + Rc, W - 1); ++b)
			{
				for (int32 a = FMath::Max(I - Rc, 0); a <= FMath::Min(I + Rc, W - 1); ++a)
				{
					const int32 k = b * W + a;
					if (Floor[k] != 0) { continue; }
					const double D = CellCm * FMath::Sqrt((double)(FMath::Square(a - I) + FMath::Square(b - J)));
					if (D > SideCm) { continue; }
					// (Not across another floor: the ground past that is its side, and a stream's level was carried over the river
					// it runs into, up the far bank.)
					const int32 Steps = FMath::Max(FMath::Abs(a - I), FMath::Abs(b - J));
					bool bAcross = false;
					for (int32 s = 1; s < Steps && !bAcross; ++s)
					{
						const int32 q = (J + FMath::RoundToInt32((double)s * (b - J) / Steps)) * W + I + FMath::RoundToInt32((double)s * (a - I) / Steps);
						bAcross = Floor[q] != 0 && Hh[q] < Fl.V - 100.0;
					}
					if (!bAcross) { Side[k] = FMath::Max(Side[k], Fl.V + (double)Climbs[k] * D); }
				}
			}
		}
		Heap.Reset();
		for (int32 k = 0; k < Num; ++k) { if (Side[k] > Hh[k] && Floor[k] == 0) { Heap.Add({ Side[k], k }); } }
	}
	Heap.Heapify(FShapeMore());
	while (Heap.Num() > 0)
	{
		FShapeQ It;
		Heap.HeapPop(It, FShapeMore(), EAllowShrinking::No);
		if (It.V < Side[It.K]) { continue; }
		const int32 I = It.K % W, J = It.K / W;
		for (int32 n = 0; n < 8; ++n)
		{
			const int32 a = I + ShapeDI[n], b = J + ShapeDJ[n];
			if (a < 0 || b < 0 || a >= W || b >= W) { continue; }
			const int32 k = b * W + a;
			if (Floor[k] != 0) { continue; }
			// (In whole sixteenths of a centimetre: two ways round of the same steps come to the same.)
			const double V = FMath::FloorToDouble((It.V - 0.7 * Tune.SlopeMax * CellCm * (n < 4 ? 1.0 : UE_DOUBLE_SQRT_2)) * 16.0) / 16.0;
			if (V > Side[k] && V > Hh[k]) { Side[k] = V; Heap.HeapPush({ V, k }, FShapeMore()); }
		}
	}
	for (int32 k = 0; k < Num; ++k) { if (Floor[k] == 0) { Hh[k] = FMath::Max(Hh[k], Side[k]); } }
	// ---- no side of a divide steeper than a hillside stands, and the crests eased. Half as steep at its foot by standing water:
	// over that cell it passes into the model's own shore, which lies lower (FLandDetailTiles' ground), and at a hillside's
	// slope the two together made a wall round every lake with hills by it ----
	Heap.Reset();
	for (int32 k = 0; k < Num; ++k) { Heap.Add({ Hh[k], k }); }
	Heap.Heapify(FShapeLess());
	while (Heap.Num() > 0)
	{
		FShapeQ It;
		Heap.HeapPop(It, FShapeLess(), EAllowShrinking::No);
		if (It.V > Hh[It.K]) { continue; }
		const int32 I = It.K % W, J = It.K / W;
		for (int32 n = 0; n < 8; ++n)
		{
			const int32 a = I + ShapeDI[n], b = J + ShapeDJ[n];
			if (a < 0 || b < 0 || a >= W || b >= W) { continue; }
			const int32 k = b * W + a;
			const double Most = It.V + (Floor[It.K] == 3 ? 0.5 : 1.0) * Tune.SlopeMax * CellCm * (n < 4 ? 1.0 : UE_DOUBLE_SQRT_2);
			if (Floor[k] == 0 && Hh[k] > Most) { Hh[k] = Most; Heap.HeapPush({ Most, k }, FShapeLess()); }
		}
	}
	for (int32 t = 0; t < 2; ++t)
	{
		const TArray<double> T = Hh;
		for (int32 j = 1; j < W - 1; ++j)
		{
			for (int32 i = 1; i < W - 1; ++i)
			{
				const int32 k = j * W + i;
				if (Floor[k] == 0) { Hh[k] = T[k] + Tune.Creep * (T[k - 1] + T[k + 1] + T[k - W] + T[k + W] - 4.0 * T[k]); }
			}
		}
	}
	// (On the coarser grids a valley's floor is a cell, 400 m or 1.6 km, wide, where the valley itself comes to a line: at the
	// mean of what lies in the cell, a quarter of the way up to the sides next to it. At its floor's level all across, its
	// land from far off lay up to 200 m under the same land from near by, and rose as it was come down to.)
	if (CellCm > 2.0e4)
	{
		const TArray<double> T = Hh;
		for (int32 j = 1; j < W - 1; ++j)
		{
			for (int32 i = 1; i < W - 1; ++i)
			{
				const int32 k = j * W + i;
				if (Floor[k] != 1) { continue; }
				double Sum = 0.0;
				int32 Sides = 0;
				for (int32 n = 0; n < 8; ++n) { const int32 q = k + ShapeDJ[n] * W + ShapeDI[n]; if (Floor[q] == 0) { Sum += T[q]; ++Sides; } }
				if (Sides > 0) { Hh[k] = T[k] + 0.25 * FMath::Max(Sum / Sides - T[k], 0.0); }
			}
		}
	}
	OutH.SetNumUninitialized(S * S); OutShaped.SetNumUninitialized(S * S);
	for (int32 j = 0; j < S; ++j)
	{
		for (int32 i = 0; i < S; ++i)
		{
			const int32 k = (j + Rim) * W + i + Rim;
			OutH[j * S + i] = (float)Hh[k]; OutShaped[j * S + i] = Floor[k] == 3 ? 0 : 1;
		}
	}
	return Owners.Num();
}
