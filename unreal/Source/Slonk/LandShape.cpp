// Slonk - the land shaped by its water between the main valleys (LandShape.h).
//
// The steady state of the stream power law, worked out from the outlets up on a jittered triangulation, is written from
// the description in Cordonnier, Braun, Cani, Benes, Galin, Peytavie and Guérin, "Large Scale Terrain Generation from
// Tectonic Uplift and Fluvial Erosion" (2016). A valley's ground at a time, run on past its divides, and the lowest of
// the surfaces kept: ours.

#include "LandShape.h"
#include "AlpineTerrain.h"
#include "Async/ParallelFor.h"
#include "HAL/IConsoleManager.h"
#include "LandDetail.h"
#include "LandModel.h"

// How much is kept of what the land's tiles are made from, its lattices, blocks and valleys' grounds: as much as a view wants. What
// is let go is made again, the same, when it is wanted.
static TAutoConsoleVariable<int32> CVarLandKeep(TEXT("slonk.Land.Keep"), 1,
	TEXT("How many times over what the land's tiles are made from is kept (1: as much as one view wants; the tests, which look at many places at once, keep more)"));

namespace
{
	int32 ShapeKeep() { return FMath::Clamp(CVarLandKeep.GetValueOnAnyThread(), 1, 64); }

	constexpr int32 ShapeDI[8] = { 1, -1, 0, 0, 1, 1, -1, -1 };
	constexpr int32 ShapeDJ[8] = { 0, 0, 1, -1, 1, -1, 1, -1 };
	/** Which of four ways each of those lies, either end of it: along the grid, up it, and to its two corners; and those ways. */
	constexpr int32 ShapeWay[8] = { 0, 0, 1, 1, 2, 3, 3, 2 };
	constexpr double ShapeWayU[4] = { 1.0, 0.0, 1.0, 1.0 }, ShapeWayV[4] = { 0.0, 1.0, 1.0, -1.0 };
	/** How far each node lies about its cell's middle (SlonkLand::DetailNode). */
	constexpr double ShapeGraph = 0.8;
	/** Blocks of the lattice's and the grid's points, a side. */
	constexpr int32 CoarseB = 32, FineB = 32;
	constexpr double ShapeFar = 1.0e30;
	constexpr int32 NoOwner = MIN_int32;
	/** How far past a ground the lattice must be had for what is read about it: the land's height smoothed over 12 km, its relief
	 *  over 6 km more, and the climb from the water about it. */
	constexpr double LatticePastCm = 3.0e6;
	/** How far into a lake its points' ways to its shore are followed, cm: what is further in is all its middle. */
	constexpr double LakeFarCm = 6.0e5;
	/** How far under its level a lake stands in the valleys that run on under it, at their mouths, cm. */
	constexpr double LakeMouthCm = 500.0;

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
	/** The first of what is in it by TLess, each time: four to a branch, half as deep as a heap of two and quicker by as much.
	 *  No two entries are alike to TLess, so they come out in one order whatever the heap's shape. */
	template <typename TLess>
	struct TShapeHeap
	{
		TArray<FShapeQ> A;
		FORCEINLINE int32 Num() const { return A.Num(); }
		void Reset() { A.Reset(); }
		void Reserve(int32 N) { A.Reserve(N); }
		void Add(const FShapeQ& Q) { A.Add(Q); }
		void Heapify() { if (A.Num() > 1) { for (int32 i = (A.Num() - 2) / 4; i >= 0; --i) { Down(i, A[i]); } } }
		void Push(const FShapeQ& Q)
		{
			int32 i = A.AddUninitialized();
			FShapeQ* D = A.GetData();
			while (i > 0)
			{
				const int32 Up = (i - 1) >> 2;
				if (!TLess()(Q, D[Up])) { break; }
				D[i] = D[Up]; i = Up;
			}
			D[i] = Q;
		}
		FShapeQ Pop()
		{
			const FShapeQ First = A[0], Last = A.Last();
			A.SetNumUninitialized(A.Num() - 1, EAllowShrinking::No);
			if (A.Num() > 0) { Down(0, Last); }
			return First;
		}
	private:
		void Down(int32 i, const FShapeQ Q)
		{
			FShapeQ* D = A.GetData();
			const int32 N = A.Num();
			for (;;)
			{
				const int32 C = 4 * i + 1;
				if (C >= N) { break; }
				int32 B = C;
				for (int32 c = C + 1; c < FMath::Min(C + 4, N); ++c) { if (TLess()(D[c], D[B])) { B = c; } }
				if (!TLess()(D[B], Q)) { break; }
				D[i] = D[B]; i = B;
			}
			D[i] = Q;
		}
	};

	/** A rectangle's values smoothed as by a bell of so many cells: three box passes each way, its edges held on past it. In
	 *  whole sixteenths of a centimetre, so each comes to the same whatever rectangle about it it is worked out in (as far in
	 *  from its edges as the passes reach): summed along in floating point, two rectangles' came out a hair apart. */
	void ShapeBlur(TArray<double>& A, int32 W, int32 H, double Sigma)
	{
		const int32 R = FMath::Max(1, FMath::RoundToInt32(Sigma)), D = 2 * R + 1;
		// (Divided as doubles and cut to whole: exact, where the sums stay under 2^53, and they are under 2^40.)
		const double Square = (double)D * D;
		TArray<int64> V, T;
		V.SetNumUninitialized(A.Num()); T.SetNumUninitialized(A.Num());
		constexpr int32 Strip = 64;
		auto Strips = [](int32 Num, TFunctionRef<void(int32, int32)> Do)
		{
			ParallelFor(TEXT("LandBlur"), FMath::DivideAndRoundUp(Num, Strip), 1, [&](int32 b) { Do(b * Strip, FMath::Min((b + 1) * Strip, Num)); }, EParallelForFlags::BackgroundPriority);
		};
		for (int32 k = 0; k < A.Num(); ++k) { V[k] = FMath::RoundToInt64(A[k] * 16.0); }
		for (int32 p = 0; p < 3; ++p)
		{
			Strips(H, [&](int32 J0, int32 J1)
			{
				for (int32 j = J0; j < J1; ++j)
				{
					const int64* S = &V[j * W];
					int64 Sum = 0;
					for (int32 i = -R; i <= R; ++i) { Sum += S[FMath::Clamp(i, 0, W - 1)]; }
					for (int32 i = 0; i < W; ++i) { T[j * W + i] = Sum; Sum += S[FMath::Min(i + R + 1, W - 1)] - S[FMath::Max(i - R, 0)]; }
				}
			});
			// (Down the columns a strip of them at a time, along the rows as they lie in memory.)
			Strips(W, [&](int32 I0, int32 I1)
			{
				int64 Sum[Strip] = { 0 };
				for (int32 j = -R; j <= R; ++j) { const int64* Row = &T[FMath::Clamp(j, 0, H - 1) * W]; for (int32 i = I0; i < I1; ++i) { Sum[i - I0] += Row[i]; } }
				for (int32 j = 0; j < H; ++j)
				{
					const int64* In = &T[FMath::Min(j + R + 1, H - 1) * W];
					const int64* Gone = &T[FMath::Max(j - R, 0) * W];
					int64* To = &V[j * W];
					for (int32 i = I0; i < I1; ++i) { To[i] = (int64)((double)Sum[i - I0] / Square); Sum[i - I0] += In[i] - Gone[i]; }
				}
			});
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
			// (All the columns together, along the rows as they lie in memory: each adds up in the order it would alone.)
			TArray<double, TInlineAllocator<512>> Sums;
			Sums.SetNumZeroed(W);
			double* Sum = Sums.GetData();
			for (int32 j = 0; j < FMath::Min(R, H); ++j) { const double* Row = &T[j * W]; for (int32 i = 0; i < W; ++i) { Sum[i] += Row[i]; } }
			for (int32 j = 0; j < H; ++j)
			{
				if (j + R < H) { const double* Row = &T[(j + R) * W]; for (int32 i = 0; i < W; ++i) { Sum[i] += Row[i]; } }
				if (j - R - 1 >= 0) { const double* Row = &T[(j - R - 1) * W]; for (int32 i = 0; i < W; ++i) { Sum[i] -= Row[i]; } }
				FMemory::Memcpy(&A[j * W], Sum, W * sizeof(double));
			}
		}
	}

	/** Whether it is water whose bed stays the model's: a lake, the sea, a river of the field's own. Not a river of the model's:
	 *  its valley and its channel are cut into the shaped land (FLandModel::WaterAt), which lies at its level under it; left out,
	 *  the land as it was came back over a wide river's cells, and stood in its gorge. */
	FORCEINLINE bool IsBed(const FPlanetTerrainSample& S) { return (S.bWater && !S.bModelRiver) || S.HeightCm <= 0.0; }
	using SlonkLand::HeldLevelCm;
	FORCEINLINE bool IsHeld(const FPlanetTerrainSample& S) { return SlonkLand::IsHeldGround(S); }
}

/** A block of the lattice's points: the land's height there without its small valleys, and whether it is water or held. */
struct FLandGrounds::FCoarseBlock
{
	float H[CoarseB * CoarseB];
	/** How much of a mountain range's it is (FPlanetTerrainSample::Mountain), in 255ths. */
	uint8 Range[CoarseB * CoarseB];
	/** 0, or as a block of the grid's cells has it (FFineBlock::Floor): 2 held ground, 3 water. */
	uint8 Held[CoarseB * CoarseB];
	/** Whether that is a lake's own water. */
	uint8 Lake[CoarseB * CoarseB];
};

/** A block of the grid's cells: which are floors (water, floodplains, the main valleys'), their levels, and whose valley
 *  runs there (-1: none's). */
struct FLandGrounds::FFineBlock
{
	float Level[FineB * FineB];
	/** (Under a lake: whose valley would run on there, were it dry.) */
	int32 Line[FineB * FineB];
	/** 0: ground; 1: a main valley's floor, the ground to come down to it; 2: ground the model's water holds, 3: its water. */
	uint8 Floor[FineB * FineB];
	/** How far the nearest main valley's line runs from a cell's middle by the ground, in cells' sides, within two cells or so of it
	 *  (FarOff: none does; a river's does not count). On the finest grid alone. */
	static constexpr float FarOff = 100.f;
	float Off[FineB * FineB];
	/** Whether that is a lake's own water. */
	uint8 Lake[FineB * FineB];
};

struct FLandGrounds::FLattice
{
	int32 X0 = 0, Y0 = 0, W = 0, H = 0;	// (in lattice steps)
	/** The height the land comes to, and its relief about, cm: whole sixteenths of one, which a float holds up to 10 km. */
	TArray<float> Wanted, Relief;
	/** How far a lake's point lies in from its shore, cm (0 on land), and how far in its bed is shaped as land about there. */
	TArray<float> InLake, Band;
	/** Whether any of it is a lake whose bed is shaped. */
	bool bLakes = false;
	/** Whose ground each point is: a cell of the model's (its valley's or its river's), or -2 less a cell's where it is that
	 *  of the water lying in the cell. */
	TArray<int32> Owner;
	/** The points each one's ground lies over, from the least across and up to the most. */
	TMap<int32, FIntRect> Lies;
	/** The point nearest a cell of the grid. */
	FORCEINLINE int32 At(int32 X, int32 Y, int32 GridStep) const
	{
		return FMath::Clamp(ShapeDiv(Y + GridStep / 2, GridStep) - Y0, 0, H - 1) * W + FMath::Clamp(ShapeDiv(X + GridStep / 2, GridStep) - X0, 0, W - 1);
	}
	double Read(const TArray<float>& A, double X, double Y, int32 GridStep) const
	{
		const double Fx = FMath::Clamp(X / GridStep - X0, 0.0, W - 1.0), Fy = FMath::Clamp(Y / GridStep - Y0, 0.0, H - 1.0);
		const int32 I = FMath::Min((int32)Fx, W - 2), J = FMath::Min((int32)Fy, H - 2), K = J * W + I;
		return FMath::Lerp(FMath::Lerp((double)A[K], (double)A[K + 1], Fx - I), FMath::Lerp((double)A[K + W], (double)A[K + W + 1], Fx - I), Fy - J);
	}
	/** How deep a lake's bed lies so far in from its shore, where it is shaped as far as Far in and the land about has such relief. */
	static double LakeDepth(const FLandShapeTune& GridTune, double Relief, double In, double Far) { return GridTune.LakeDeep * Relief * FMath::Min(In / FMath::Max(Far, 1.0), 1.0); }
	/** What a cell of a lake is to the land about it (bLine: a valley runs on there under it), and how deep under the lake's level. */
	enum class EBed : uint8 { /** Its bed near its shore, shaped as land is. */ Shaped, /** A valley's floor, drowned. */ Valley, /** Further in: the model's own, the land's way out. */ Deep };
	EBed BedAt(int32 X, int32 Y, int32 GridStep, const FLandShapeTune& GridTune, bool bLine, double& OutDepth) const
	{
		OutDepth = 0.0;
		if (!bLakes) { return EBed::Deep; }
		const double In = Read(InLake, X, Y, GridStep), Far = Read(Band, X, Y, GridStep);
		OutDepth = LakeDepth(GridTune, Read(Relief, X, Y, GridStep), In, Far);
		if (In >= Far) { return EBed::Deep; }
		if (!bLine) { return EBed::Shaped; }
		OutDepth += LakeMouthCm;
		return EBed::Valley;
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
		if ([&]() { FReadScopeLock Rd(Lock); return Slots.Num(); }() > Most + Most / 4) { Keep(Most); }
		return S->Block;
	}

	/** Lets go the least lately used of those made, past so many. */
	void Keep(int32 Most)
	{
		FWriteScopeLock Wr(Lock);
		if (Slots.Num() > Most)
		{
			TArray<TPair<uint64, uint64>> Ages;
			for (const TPair<uint64, TSharedPtr<FSlot, ESPMode::ThreadSafe>>& It : Slots) { if (It.Value->bReady.load()) { Ages.Emplace(It.Value->LastUse.load(), It.Key); } }
			Ages.Sort([](const TPair<uint64, uint64>& A, const TPair<uint64, uint64>& B) { return A.Key < B.Key; });
			for (int32 i = 0; i < Ages.Num() - Most; ++i) { Slots.Remove(Ages[i].Value); }
		}
	}
};

FLandGrounds::FLandGrounds(const FPlanetTerrainParams& InWorld, double InCellCm, const TSharedPtr<const FLandValleys, ESPMode::ThreadSafe>& Shared)
	: ValleysPtr(Shared.IsValid() ? Shared : MakeShared<FLandValleys, ESPMode::ThreadSafe>(InWorld)), Valleys(*ValleysPtr), World(Valleys.GetWorld()), CellCm(InCellCm)
{
	// (On coarse cells the creep, over a cell's side squared, would round whole hills away. And their land, read from some 60 km
	// off and more, is let settle in fewer passes, raised by as much as it would have risen in the rest.)
	if (CellCm > 2.0e4) { Tune.CreepTimes = 1; Tune.Creep = 0.06; Tune.Passes = 9; Tune.Over = 1.03; }
	if (CellCm > 1.0e5) { Tune.Over = 1.18; }
	// (On a rugged world the gullies begin on less land, the ribs between them are hardly worn round, and the hills stand steeper.)
	if (World.Rugged > 0.f)
	{
		const double Rg = FMath::Min((double)World.Rugged, 1.0);
		Tune.HeadKm2 = FMath::Lerp(Tune.HeadKm2, 0.01, Rg);
		Tune.Creep *= 1.0 - 0.9 * Rg;
		Tune.Climb *= 1.0 + Rg;
		Tune.RangeRelief *= 1.0 + 1.4 * Rg;
	}
	SetTune(Tune);
	Lattices = MakeUnique<TBlocks<FLattice>>();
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

FLandGrounds::FFar FLandGrounds::FarOver(int32 X0, int32 Y0, int32 W, int32 H, int32 Every) const
{
	FFar Far;
	const int32 Bx = X0 >> 4, By = Y0 >> 4, Ny = ((Y0 + H - 1) >> 4) - By + 1;
	Far.X0 = X0; Far.Y0 = Y0; Far.Nx = ((X0 + W - 1) >> 4) - Bx + 1;
	Far.Cm.SetNumUninitialized(4 * Far.Nx * Ny);
	for (int32 q = 0; q < Far.Nx * Ny; ++q)
	{
		// (By the middle of the sixteen.)
		const SlonkTerrain::FFaceStep At(TanAt((16.0 * (Bx + q % Far.Nx) + 7.5) * Every), TanAt((16.0 * (By + q / Far.Nx) + 7.5) * Every));
		for (int32 w = 0; w < 4; ++w) { Far.Cm[4 * q + w] = (float)(Every * CellCm * At.Length(ShapeWayU[w], ShapeWayV[w])); }
	}
	return Far;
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
	return Valleys.CourseOf(C);
}

TSharedPtr<const FLandGrounds::FCoarseBlock, ESPMode::ThreadSafe> FLandGrounds::CoarseBlock(int32 Face, int32 Bx, int32 By) const
{
	// (6 KB each.)
	return Coarse->Get(ShapeKey(Face, Bx, By), 5000 * ShapeKeep(), [&]() { return MakeCoarseBlock(Face, Bx, By); });
}

TSharedPtr<const FLandGrounds::FFineBlock, ESPMode::ThreadSafe> FLandGrounds::FineBlock(int32 Face, int32 Bx, int32 By) const
{
	// (14 KB each.)
	return Fine->Get(ShapeKey(Face, Bx, By), 5000 * ShapeKeep(), [&]() { return MakeFineBlock(Face, Bx, By); });
}

TSharedPtr<const FLandGrounds::FCoarseBlock, ESPMode::ThreadSafe> FLandGrounds::MakeCoarseBlock(int32 Face, int32 Bx, int32 By) const
{
	TSharedPtr<FCoarseBlock, ESPMode::ThreadSafe> B = MakeShared<FCoarseBlock, ESPMode::ThreadSafe>();
	const FLandModel& M = *World.Land;
	// (Its heights are smoothed over kilometres before anything is made of them, but by the water, where each point's own is
	// kept. So every fourth is read each way, and the rest laid between where all four about them are dry land a hundred metres
	// up and more, or open sea two hundred deep or a lake's water, and none of the model's water can hold any: out of a band about each river's
	// course as wide as its floodplain and its windings may lie, of a lake's cells and those beside them, and of the
	// tablelands' canyons, whose rivers are the field's own. On the coarsest grid the sea alone: its points lie nearly as far
	// apart as the valleys, and each is read, no finer than they lie.)
	// (Every second where the valleys lie too near one another for every fourth, as a small world's do.)
	constexpr int32 MostQ = CoarseB / 2;
	const double PointCm = Step * CellCm, Finest = CellCm > 1.0e5 && !Tune.bReadAll ? PointCm : 2.0e4;
	const int32 Every = CellCm <= 1.0e5 && 4.0 * PointCm > 0.25 * Valleys.CellCm() && 2.0 * PointCm <= 0.25 * Valleys.CellCm() ? 2 : 4, Nq = CoarseB / Every;
	const bool bLand = Every * PointCm <= 0.25 * Valleys.CellCm(), bSea = Every * PointCm <= 0.8 * Valleys.CellCm();
	auto PointAt = [&](int32 I, int32 J) { return DirAt(Face, (Bx * CoarseB + I) * Step, (By * CoarseB + J) * Step); };
	FPlanetTerrainSample Q[(MostQ + 1) * (MostQ + 1)];
	/** At each of the points read first: 1 dry land, 2 open sea, 3 a lake's water, 0 none of them for certain. */
	uint8 Open[(MostQ + 1) * (MostQ + 1)] = { 0 };
	bool bByRiver[MostQ * MostQ] = { false };
	if (bSea && !Tune.bReadAll)
	{
		for (int32 q = 0; q < (Nq + 1) * (Nq + 1); ++q)
		{
			const FVector D = PointAt((q % (Nq + 1)) * Every, (q / (Nq + 1)) * Every);
			const int32 C = M.CellAt(D);
			bool bLake = M.Lake[C] > 0.f;
			for (int32 K = 0; K < 8 && !bLake; ++K) { bLake = M.Lake[M.Neighbour(C, K)] > 0.f; }
			Q[q] = SlonkTerrain::SampleStructureGround(World, D, Finest);
			if (bLake) { Open[q] = Q[q].bWater && !Q[q].bModelRiver && Q[q].HeightCm > 0.0 ? 3 : 0; }
			else if (Q[q].HeightCm < -2.0e4 && M.WaterNear[C] == 0) { Open[q] = 2; }
			else if (bLand && Q[q].HeightCm > 1.0e4 && !Q[q].bWater && Q[q].Held <= 0.f && Q[q].Table <= 0.f && Q[q].River <= 0.f) { Open[q] = 1; }
		}
	}
	if (bLand && !Tune.bReadAll)
	{
		TArray<int32> Cells;
		CellsAbout(Face, Bx * CoarseB * Step, By * CoarseB * Step, (Bx + 1) * CoarseB * Step, (By + 1) * CoarseB * Step, 1.6 * Valleys.CellCm(), Cells);
		for (const int32 C : Cells)
		{
			if (!M.IsRiver(C)) { continue; }
			// (Its floodplain eight widths and 200 m to a side, as wide again to where it lets go of the land and a third more where
			// it wanders; its windings; and half a square of these from corner to corner.)
			const int32 R = M.DownOf(C);
			const double Wd = 300.0 * FMath::Sqrt(FMath::Max(M.DischargeM3s(C), R >= 0 ? M.DischargeM3s(R) : 0.0));
			const double ReachPt = (2.7 * (8.0 * Wd + 2.0e4) + 5.0 * Wd + 5.0e4) / PointCm + 0.75 * Every;
			const int32 Ns = FMath::Max(FMath::CeilToInt32(M.RiverReachCm(C) / (0.5 * Every * PointCm)), 4);
			for (int32 s = 0; s <= Ns; ++s)
			{
				double X = 0.0, Y = 0.0;
				if (!GridOf(Face, M.RiverPoint(C, (double)s / Ns), X, Y)) { continue; }
				const SlonkTerrain::FFaceStep At(TanAt(X), TanAt(Y));
				const double Ru = At.ReachU(ReachPt), Rv = At.ReachV(ReachPt);
				X = X / Step - Bx * CoarseB; Y = Y / Step - By * CoarseB;
				for (int32 b = FMath::Max(FMath::FloorToInt32((Y - Rv) / Every), 0); b <= FMath::Min(FMath::FloorToInt32((Y + Rv) / Every), Nq - 1); ++b)
				{
					for (int32 a = FMath::Max(FMath::FloorToInt32((X - Ru) / Every), 0); a <= FMath::Min(FMath::FloorToInt32((X + Ru) / Every), Nq - 1); ++a)
					{
						if (At.Length((a + 0.5) * Every - X, (b + 0.5) * Every - Y) <= ReachPt) { bByRiver[b * Nq + a] = true; }
					}
				}
			}
		}
	}
	for (int32 k = 0; k < CoarseB * CoarseB; ++k)
	{
		const int32 I = k % CoarseB, J = k / CoarseB, q = (J / Every) * (Nq + 1) + I / Every;
		const uint8 All = Open[q] == Open[q + 1] && Open[q] == Open[q + Nq + 1] && Open[q] == Open[q + Nq + 2] ? Open[q] : 0;
		B->Lake[k] = 0;
		if (All == 2) { B->Held[k] = 3; B->H[k] = 0.f; B->Range[k] = 0; continue; }
		// (Out on a lake, its one level at all four.)
		if (All == 3 && HeldLevelCm(Q[q]) == HeldLevelCm(Q[q + 1]) && HeldLevelCm(Q[q]) == HeldLevelCm(Q[q + Nq + 1]) && HeldLevelCm(Q[q]) == HeldLevelCm(Q[q + Nq + 2]))
		{
			B->Held[k] = 3; B->Lake[k] = Q[q].bLakeWater ? 1 : 0; B->H[k] = (float)HeldLevelCm(Q[q]); B->Range[k] = (uint8)FMath::Clamp(FMath::RoundToInt32(255.f * Q[q].Mountain), 0, 255);
			continue;
		}
		if (All == 1 && !bByRiver[(J / Every) * Nq + I / Every])
		{
			const double Fx = (double)(I % Every) / Every, Fy = (double)(J % Every) / Every;
			auto Between = [&](auto FPlanetTerrainSample::* Of) { return FMath::Lerp(FMath::Lerp((double)(Q[q].*Of), (double)(Q[q + 1].*Of), Fx), FMath::Lerp((double)(Q[q + Nq + 1].*Of), (double)(Q[q + Nq + 2].*Of), Fx), Fy); };
			B->Held[k] = 0;
			B->H[k] = (float)Between(&FPlanetTerrainSample::HeightCm);
			B->Range[k] = (uint8)FMath::Clamp(FMath::RoundToInt32(255.0 * Between(&FPlanetTerrainSample::Mountain)), 0, 255);
			continue;
		}
		const FPlanetTerrainSample S = SlonkTerrain::SampleStructureGround(World, PointAt(I, J), Finest);
		B->Held[k] = !IsHeld(S) ? 0 : IsBed(S) ? 3 : 2;
		B->Lake[k] = B->Held[k] == 3 && S.bLakeWater ? 1 : 0;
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
	double Su[FineB], Tv[FineB];
	for (int32 i = 0; i < FineB; ++i) { Su[i] = TanAt(X0 + i); Tv[i] = TanAt(Y0 + i); }
	for (int32 k = 0; k < FineB * FineB; ++k) { B->Level[k] = 0.f; B->Line[k] = -1; B->Floor[k] = 0; B->Lake[k] = 0; B->Off[k] = FFineBlock::FarOff; }
	// (Each main valley that runs through it, and each river, the lowest where two do.)
	TArray<int32> Cells;
	CellsAbout(Face, X0, Y0, X0 + FineB, Y0 + FineB, 1.6 * Valleys.CellCm(), Cells);
	uint8 Near[FineB * FineB] = { 0 };
	// (And where one would run on under a lake: the lowest numbered cell's, where two would.)
	int32 Under[FineB * FineB];
	bool bUnder = false;
	for (int32& U : Under) { U = -1; }
	// (300 m wide on the finest grid, so its cells join side by side and not at their corners alone, where the ribs beside close it.)
	const int32 WideU = FMath::RoundToInt32(1.2e4 / CellCm);
	auto MarkUnder = [&](int32 I, int32 J, int32 C)
	{
		for (int32 b = FMath::Max(J - WideU, 0); b <= FMath::Min(J + WideU, FineB - 1); ++b)
		{
			for (int32 a = FMath::Max(I - WideU, 0); a <= FMath::Min(I + WideU, FineB - 1); ++a) { int32& U = Under[b * FineB + a]; U = U < 0 ? C : FMath::Min(U, C); bUnder = true; }
		}
	};
	auto Drown = [&]() { for (int32 k = 0; k < FineB * FineB && bUnder; ++k) { if (B->Lake[k] && B->Line[k] < 0) { B->Line[k] = Under[k]; } } };
	const int32 NearC = FMath::Max(FMath::CeilToInt32(6.0e4 / CellCm), 1);
	for (const int32 C : Cells)
	{
		const bool bRiver = Valleys.NodeOf(C).Kind == FLandValleys::EKind::River;
		const FLandValleys::FCourse Cr = bRiver ? FLandValleys::FCourse() : Course(C);
		if (!bRiver && !Cr.bHas && !Cr.bUnder) { continue; }
		const int32 R = M.DownOf(C), Ns = FMath::Max(FMath::CeilToInt32(2.5 * (bRiver ? M.RiverReachCm(C) : Cr.ReachCm) / CellCm), 2);
		const int32 Nd = Cr.bUnder ? FMath::CeilToInt32(2.5 * Cr.ReachCm * (Cr.DrownT - Cr.DrownFrom) / CellCm) : 0;
		for (int32 s = 0; s <= Nd && Nd > 0; ++s)
		{
			double X = 0.0, Y = 0.0;
			if (!GridOf(Face, Cr.At(FMath::Lerp(Cr.DrownFrom, Cr.DrownT, (double)s / Nd)), X, Y)) { continue; }
			MarkUnder(FMath::RoundToInt32(X) - X0, FMath::RoundToInt32(Y) - Y0, C);
		}
		if (!bRiver && !Cr.bHas) { continue; }
		double Px = 0.0, Py = 0.0;
		int32 Ps = -2;
		for (int32 s = 0; s <= Ns; ++s)
		{
			const double T = Cr.EndT * s / Ns;
			double X = 0.0, Y = 0.0;
			if (!GridOf(Face, bRiver ? M.RiverPoint(C, T) : Cr.At(T), X, Y)) { continue; }
			// (The way from the last point to this one, for how far from a cell's middle it passes.)
			const FVector2D Was(Ps == s - 1 ? Px : X, Ps == s - 1 ? Py : Y);
			Px = X; Py = Y; Ps = s;
			// (Each step is two fifths of a cell long on the mean, a cell and a half at the most, and up to seven on a river where it
			// comes over to the one it joins: from so far off the block, and what is marked about it, none of the next so many comes
			// to it.)
			const double Off = FMath::Max3(X0 - X, X - (X0 + FineB), FMath::Max(Y0 - Y, Y - (Y0 + FineB))) - (bRiver ? NearC : 0) - 2.0;
			if (const double Longest = bRiver ? 7.0 : 1.5; Off > 2.0 * Longest) { s += (int32)(Off / Longest) - 1; continue; }
			const int32 I = FMath::RoundToInt32(X) - X0, J = FMath::RoundToInt32(Y) - Y0;
			if (bRiver && I >= -NearC && J >= -NearC && I < FineB + NearC && J < FineB + NearC)
			{
				for (int32 b = FMath::Max(J - NearC, 0); b <= FMath::Min(J + NearC, FineB - 1); ++b)
				{
					for (int32 a = FMath::Max(I - NearC, 0); a <= FMath::Min(I + NearC, FineB - 1); ++a) { Near[b * FineB + a] = 1; }
				}
			}
			if (bRiver) { MarkUnder(I, J, C); }
			if (!bRiver && CellCm <= 2.0e4)
			{
				const FVector2D To(X - Was.X, Y - Was.Y);
				for (int32 b = FMath::Max(J - 2, 0); b <= FMath::Min(J + 2, FineB - 1); ++b)
				{
					for (int32 a = FMath::Max(I - 2, 0); a <= FMath::Min(I + 2, FineB - 1); ++a)
					{
						// (By the ground: near a cube's corner a step along the grid's one diagonal is not three fifths of one along the other.)
						const SlonkTerrain::FFaceStep Ground(Su[a], Tv[b]);
						const FVector2D Mid((double)(X0 + a) - Was.X, (double)(Y0 + b) - Was.Y);
						const double L2 = FMath::Square(Ground.Length(To.X, To.Y));
						const double Dot = 0.5 * (FMath::Square(Ground.Length(Mid.X, Mid.Y)) + L2 - FMath::Square(Ground.Length(Mid.X - To.X, Mid.Y - To.Y)));
						const double U = L2 > 1.0e-12 ? FMath::Clamp(Dot / L2, 0.0, 1.0) : 1.0;
						float& Off1 = B->Off[b * FineB + a];
						Off1 = FMath::Min(Off1, (float)Ground.Length(Mid.X - To.X * U, Mid.Y - To.Y * U));
					}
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
		for (int32 k = 0; k < FineB * FineB; ++k) { if (L->Held[k]) { B->Floor[k] = L->Held[k]; B->Level[k] = L->H[k]; B->Lake[k] = L->Lake[k]; } }
		Drown();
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
		if (IsHeld(S)) { B->Floor[k] = IsBed(S) ? 3 : 2; B->Level[k] = (float)HeldLevelCm(S); B->Lake[k] = B->Floor[k] == 3 && S.bLakeWater ? 1 : 0; }
	}
	Drown();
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
	TArray<uint8> Held, Lake;
	Base.SetNumUninitialized(NN); Range.SetNumUninitialized(NN); Floor.SetNumUninitialized(NN); Held.SetNumUninitialized(NN); Lake.SetNumUninitialized(NN);
	L.Owner.Init(NoOwner, NN);
	/** Whose valley would run on under a lake there: none's (-1), or a cell's. */
	TArray<int32> Under;
	Under.Init(-1, NN);
	// (Its blocks and the valleys about it made ready together, on all the threads there are; then read one after another.)
	TArray<int32> Cells;
	CellsAbout(Face, X0, Y0, X1, Y1, 1.6 * Valleys.CellCm(), Cells);
	{
		const int32 Bx0 = ShapeDiv(L.X0, CoarseB), By0 = ShapeDiv(L.Y0, CoarseB), Nx = ShapeDiv(L.X0 + W - 1, CoarseB) - Bx0 + 1, Ny = ShapeDiv(L.Y0 + H - 1, CoarseB) - By0 + 1;
		ParallelFor(TEXT("LandBlocks"), Nx * Ny, 1, [&](int32 b) { CoarseBlock(Face, Bx0 + b % Nx, By0 + b / Nx); }, EParallelForFlags::BackgroundPriority);
		ParallelFor(TEXT("LandCourses"), Cells.Num(), 8, [&](int32 c) { if (Valleys.NodeOf(Cells[c]).Kind != FLandValleys::EKind::River) { Course(Cells[c]); } }, EParallelForFlags::BackgroundPriority);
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
					Lake[k] = B->Lake[q] && Base[k] > 0.0 ? 1 : 0;
				}
			}
		}
	}
	// (The main valleys' floors on it, and the rivers': where each runs worked out together, then laid one after another.)
	{
		struct FAt { int32 K; double Level; };
		TArray<TArray<FAt>> Runs;
		TArray<TArray<int32>> Drowned;
		Runs.SetNum(Cells.Num()); Drowned.SetNum(Cells.Num());
		ParallelFor(TEXT("LandCourses"), Cells.Num(), 32, [&](int32 c)
		{
			const int32 C = Cells[c];
			const bool bRiver = Valleys.NodeOf(C).Kind == FLandValleys::EKind::River;
			const FLandValleys::FCourse Cr = bRiver ? FLandValleys::FCourse() : Course(C);
			if (!bRiver && !Cr.bHas && !Cr.bUnder) { return; }
			const int32 R = M.DownOf(C), Ns = FMath::Max(FMath::CeilToInt32(2.5 * (bRiver ? M.RiverReachCm(C) : Cr.ReachCm) / StepCm), 2);
			for (int32 s = 0; s <= Ns && (bRiver || Cr.bHas); ++s)
			{
				const double T = Cr.EndT * s / Ns;
				double X = 0.0, Y = 0.0;
				if (!GridOf(Face, bRiver ? M.RiverPoint(C, T) : Cr.At(T), X, Y)) { continue; }
				const int32 I = FMath::RoundToInt32(X / Step) - L.X0, J = FMath::RoundToInt32(Y / Step) - L.Y0;
				if (I < 0 || J < 0 || I >= W || J >= H) { continue; }
				const int32 k = J * W + I;
				if (Held[k] && !bRiver) { continue; }
				Runs[c].Add({ k, FMath::Max(bRiver ? M.RiverLevelAt(C, R, T) : Cr.LevelCm(T), 0.0) });
			}
			// (And on under a lake.)
			const int32 Nd = Cr.bUnder ? FMath::CeilToInt32(2.5 * Cr.ReachCm * (Cr.DrownT - Cr.DrownFrom) / StepCm) : 0;
			for (int32 s = 0; s <= Nd && Nd > 0; ++s)
			{
				double X = 0.0, Y = 0.0;
				if (!GridOf(Face, Cr.At(FMath::Lerp(Cr.DrownFrom, Cr.DrownT, (double)s / Nd)), X, Y)) { continue; }
				const int32 I = FMath::RoundToInt32(X / Step) - L.X0, J = FMath::RoundToInt32(Y / Step) - L.Y0;
				if (I >= 0 && J >= 0 && I < W && J < H && Lake[J * W + I]) { Drowned[c].Add(J * W + I); }
			}
		}, EParallelForFlags::BackgroundPriority);
		for (int32 c = 0; c < Cells.Num(); ++c)
		{
			for (const FAt& At : Runs[c])
			{
				if (L.Owner[At.K] == NoOwner || At.Level < Floor[At.K]) { L.Owner[At.K] = Cells[c]; if (!Held[At.K]) { Floor[At.K] = At.Level; } }
				if (Lake[At.K]) { Drowned[c].Add(At.K); }
			}
			for (const int32 K : Drowned[c]) { Under[K] = Under[K] < 0 ? Cells[c] : FMath::Min(Under[K], Cells[c]); }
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
	// (How far each point lies from the next, by the ground: along the grid, up it, and to either corner. By its own steps the
	// land by a face's edge, where they are shorter, stood up to half as steep again as what was asked of it.)
	const FFar Far = FarOver(L.X0, L.Y0, W, H, Step);
	// (Out from where E is had: each point from the one that reaches it lowest.)
	auto Spread = [&](TArray<double>& E, auto&& Rise, auto&& Took)
	{
		TShapeHeap<FShapeLess> Heap;
		Heap.Reserve(NN);
		for (int32 k = 0; k < NN; ++k) { if (E[k] < ShapeFar) { Heap.Add({ E[k], k }); } }
		Heap.Heapify();
		while (Heap.Num() > 0)
		{
			const FShapeQ It = Heap.Pop();
			if (It.V > E[It.K]) { continue; }
			const int32 I = It.K % W, J = It.K / W;
			const float* const FarHere = Far.At(I, J);
			for (int32 n = 0; n < 8; ++n)
			{
				const int32 a = I + ShapeDI[n], b = J + ShapeDJ[n];
				if (a < 0 || b < 0 || a >= W || b >= H) { continue; }
				const int32 k = b * W + a;
				const double V = It.V + Rise(k, It.K, (double)FarHere[ShapeWay[n]]);
				if (V < E[k]) { E[k] = V; Took(k, It.K); Heap.Push({ V, k }); }
			}
		}
	};
	// ---- the lakes' beds near their shores, shaped as the land about them is: how far in from its shore each of their points
	// lies, and how far in that goes, by how wide the lake is about there. What is further in is the land's way out, and the land
	// comes down to that, not to the shore; and the valleys that come to the lake run on under it ----
	L.InLake.Init(0.f, NN); L.Band.Init(0.f, NN);
	L.bLakes = false;
	if (Tune.LakeBand > 0.0)
	{
		for (int32 k = 0; k < NN && !L.bLakes; ++k) { L.bLakes = Lake[k] != 0; }
		if (L.bLakes)
		{
			// (The shore lies about halfway from the last dry point to the first that is not. Out from there over the lakes' points
			// alone: most of the land about has none.)
			TArray<double> In;
			In.Init(ShapeFar, NN);
			TShapeHeap<FShapeLess> Heap;
			auto Beside = [&](int32 k, auto&& Do)
			{
				const int32 I = k % W, J = k / W;
				const float* const FarHere = Far.At(I, J);
				for (int32 n = 0; n < 8; ++n)
				{
					const int32 a = I + ShapeDI[n], b = J + ShapeDJ[n];
					if (a >= 0 && b >= 0 && a < W && b < H) { Do(b * W + a, (double)FarHere[ShapeWay[n]]); }
				}
			};
			for (int32 k = 0; k < NN; ++k)
			{
				if (!Lake[k]) { continue; }
				Beside(k, [&](int32 q, double D) { if (!Lake[q]) { In[k] = FMath::Min(In[k], 0.5 * D); } });
				if (In[k] < ShapeFar) { Heap.Add({ In[k], k }); }
			}
			Heap.Heapify();
			while (Heap.Num() > 0)
			{
				const FShapeQ It = Heap.Pop();
				if (It.V > In[It.K]) { continue; }
				Beside(It.K, [&](int32 q, double D) { const double V = It.V + D; if (Lake[q] && V < In[q] && V <= LakeFarCm) { In[q] = V; Heap.Push({ V, q }); } });
			}
			// (How far in from its shore the lake goes about each point: the most of what the points within that reach have.)
			const int32 R = FMath::CeilToInt32(LakeFarCm / StepCm);
			TArray<float> Row;
			Row.Init(0.f, NN);
			TArray<uint8> bRow;
			bRow.Init(0, H);
			for (int32 k = 0; k < NN; ++k)
			{
				if (!Lake[k]) { continue; }
				const int32 I = k % W, J = k / W;
				const float V = (float)FMath::Min(In[k], LakeFarCm);
				L.InLake[k] = V;
				bRow[J] = 1;
				for (int32 a = FMath::Max(I - R, 0); a <= FMath::Min(I + R, W - 1); ++a) { Row[J * W + a] = FMath::Max(Row[J * W + a], V); }
			}
			for (int32 j = 0; j < H; ++j)
			{
				if (!bRow[j]) { continue; }
				const float* From = &Row[j * W];
				for (int32 b = FMath::Max(j - R, 0); b <= FMath::Min(j + R, H - 1); ++b) { float* To = &L.Band[b * W]; for (int32 i = 0; i < W; ++i) { To[i] = FMath::Max(To[i], From[i]); } }
			}
			// (And how far in its bed is shaped: further here and less there, by a slow noise: the same all round, every lake had
			// headlands of one length.)
			for (int32 k = 0; k < NN; ++k)
			{
				if (L.Band[k] <= 0.f) { continue; }
				const FVector D = DirAt(Face, (L.X0 + k % W) * Step, (L.Y0 + k / W) * Step);
				const double Wide = FMath::Pow(2.0, Tune.LakeWander * FMath::PerlinNoise3D(D * (World.RadiusCm / Tune.LakeWanderCm) + World.Seed * 2.7));
				L.Band[k] = (float)FMath::Min(Tune.LakeShare * L.Band[k], Tune.LakeBand * Wide);
			}
			for (int32 k = 0; k < NN; ++k)
			{
				if (!Lake[k] || L.InLake[k] >= L.Band[k]) { continue; }
				L.Owner[k] = Under[k] >= 0 ? Under[k] : NoOwner;
				if (Under[k] < 0) { Floor[k] = ShapeFar; }
			}
		}
	}
	// ---- the height the land comes to: as it is, smoothed; in a range no less over the floors about than its peaks need to
	// stand over its valleys (where lakes high in it hold those near its top, it would else be a plateau scored with small
	// ridges); by the water climbing gently toward it ----
	// (Three pieces of work that need nothing of one another, side by side.)
	TArray<double> Near = Floor, Low, Climb, Close = Base, Wanted = Base, Relief;
	const TFunction<void()> Pieces[3] = {
		[&]()
		{
			TArray<double> D;
			D.SetNumUninitialized(NN);
			for (int32 k = 0; k < NN; ++k) { D[k] = Floor[k] < ShapeFar ? 0.0 : ShapeFar; }
			Spread(D, [](int32, int32, double Dc) { return Dc; }, [&Near](int32 To, int32 From) { Near[To] = Near[From]; });
			for (double& V : Near) { V = V < ShapeFar ? V : 0.0; }
			Low = Near;
			ShapeBlur(Low, W, H, 2.0e5 / StepCm);
		},
		[&]()
		{
			Climb.SetNumUninitialized(NN);
			double Top = 0.0;
			for (int32 k = 0; k < NN; ++k) { Climb[k] = Held[k] && Floor[k] < ShapeFar ? Base[k] : ShapeFar; Top = FMath::Max(Top, Base[k]); }
			// (No further than up to the highest land there is: over that it holds nothing down.)
			Top += Tune.RangeRelief * World.ReliefCm + 1.0;
			Spread(Climb, [&](int32, int32 From, double D) { const double Up = Tune.Climb * D; return Climb[From] + Up > Top ? ShapeFar : Up; }, [](int32, int32) {});
		},
		[&]()
		{
			ShapeBlur(Wanted, W, H, Tune.WantedSigma / StepCm);
			for (double& V : Range) { V *= 1.0e4; }
			ShapeBlur(Range, W, H, 2.0e5 / StepCm);
			ShapeBlur(Close, W, H, 6.0e4 / StepCm);
		} };
	ParallelFor(TEXT("LandLattice"), 3, 1, [&](int32 i) { Pieces[i](); }, EParallelForFlags::BackgroundPriority);
	for (int32 k = 0; k < NN; ++k)
	{
		Wanted[k] = FMath::Max(Wanted[k], Low[k] + Tune.RangeRelief * World.ReliefCm * FMath::Max(Range[k] * 1.0e-4 - 0.05, 0.0));
		Wanted[k] = FMath::Min(Wanted[k], FMath::Max(Climb[k], Close[k]));
	}
	// ---- the land's relief about: how far that stands over the nearest floor, smoothed ----
	Relief.SetNumUninitialized(NN);
	for (int32 k = 0; k < NN; ++k) { Relief[k] = FMath::Max(Wanted[k] - Near[k], Tune.Least); }
	ShapeBlur(Relief, W, H, 2.0e5 / StepCm);
	// (Whole sixteenths of a centimetre again, so they are the same from any lattice.)
	for (int32 k = 0; k < NN; ++k) { Wanted[k] = FMath::RoundToDouble(Wanted[k] * 16.0) / 16.0; }
	// ---- and under the lakes near their shores: as far under their level as the land's ribs about are high, times so many, by how
	// far in it is ----
	if (L.bLakes)
	{
		for (int32 k = 0; k < NN; ++k)
		{
			if (!Lake[k]) { continue; }
			const double Depth = FLattice::LakeDepth(Tune, Relief[k], L.InLake[k], L.Band[k]);
			if (L.InLake[k] >= L.Band[k]) { Floor[k] = Base[k] - Depth; }
			else if (Under[k] >= 0) { Floor[k] = Base[k] - Depth - LakeMouthCm; }
		}
	}
	// ---- whose ground is whose: the floor from which the land climbs to a place lowest, at the slope it has about, and by no
	// less than the land itself rises on the way (or the sea's ground, climbing gently, ran up over highlands with valleys of
	// their own; and ashore from a lake by no less than up to its level, however deep its bed: from far under it, a lake's ground
	// ran up past the valleys that come to it) ----
	Spread(Floor, [&](int32 To, int32 From, double D)
	{
		const double Rise = FMath::Max(FMath::Clamp(Relief[To] / 1.5e5, 0.01, 0.8 * Tune.SlopeMax) * D, Wanted[To] - Wanted[From]);
		return L.bLakes && Lake[From] && !Lake[To] ? FMath::Max(Rise, Base[From] - Floor[From]) : Rise;
	}, [&L](int32 To, int32 From) { L.Owner[To] = L.Owner[From]; });
	L.Wanted.SetNumUninitialized(NN); L.Relief.SetNumUninitialized(NN);
	for (int32 k = 0; k < NN; ++k) { L.Wanted[k] = (float)Wanted[k]; L.Relief[k] = (float)Relief[k]; }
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
	// (By lakes whose beds are shaped near their shores: BedOf, 1 at each cell of such a bed; Stand, the lake's level at each of
	// its cells, and far under any land elsewhere.)
	TArray<uint8> Floor, BedOf;
	TArray<float> Level, Stand, Off;
	// (And which are the floor of a valley with no river, whose line is what its sides climb from.)
	TArray<uint8> Small;
	bool bLake = false;
	TArray<int32> Local, Cells;
	TArray<uint16> Beyond;
	Floor.SetNumUninitialized(Num); Level.SetNumUninitialized(Num); Local.Init(-1, Num); Off.SetNumUninitialized(Num); Small.SetNumUninitialized(Num);
	if (L.bLakes) { BedOf.Init(0, Num); Stand.Init(-(float)ShapeFar, Num); }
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
					Level[k] = B->Level[q]; Off[k] = B->Off[q];
					Small[k] = B->Floor[q] == 1 && B->Line[q] >= 0 && Valleys.NodeOf(B->Line[q]).Kind != FLandValleys::EKind::River ? 1 : 0;
					const int32 Whose = B->Line[q] >= 0 ? B->Line[q] : L.Owner[L.At(i, j, Step)];
					Floor[k] = B->Floor[q] == 0 ? 1 : Whose == Owner ? 3 : 2;
					if (L.bLakes && B->Lake[q] && Level[k] > 0.f)
					{
						double Depth = 0.0;
						const FLattice::EBed Bed = L.BedAt(i, j, Step, Tune, B->Line[q] >= 0, Depth);
						// (One too small to have any of its bed shaped is as it would be on a lattice with no lakes.)
						if (Bed != FLattice::EBed::Deep || Depth > 0.0)
						{
							Stand[k] = Level[k];
							Level[k] = (float)(Level[k] - Depth);
							if (Bed == FLattice::EBed::Shaped) { Floor[k] = 1; BedOf[k] = 1; }
							// (Its floors a way out for whichever ground comes down to them. As walls to all but their own's, a drowned
							// valley shut the ground past it in, and its neighbours' stood there, hundreds of metres too high.)
							else { Floor[k] = 3; }
							bLake = true;
						}
					}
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
	// (In the order they lie in on the grid, so those beside one another there lie by one another in memory: every pass goes over
	// them all several times, a cell and its neighbours at a time, and waited on memory more than it worked.)
	const int32 N = Cells.Num();
	TArray<uint8> OwnAt;
	{
		TArray<uint16> Was = MoveTemp(Beyond);
		Beyond.SetNumUninitialized(N); OwnAt.SetNumUninitialized(N);
		int32 c = 0;
		for (int32 k = 0; k < Num; ++k)
		{
			if (Local[k] < 0) { continue; }
			Beyond[c] = Was[Local[k]]; OwnAt[c] = Local[k] < Own ? 1 : 0;
			Cells[c] = k; Local[k] = c++;
		}
	}
	// ---- its graph: each cell's node moved about its middle, the squares between split by their shorter diagonals ----
	const uint32 Salt = (uint32)Face + 1;
	/** A cell's neighbours (-1: none there it is joined to), and how far each lies: a line of memory. */
	struct alignas(64) FLinks { int32 Nb[8]; float Far[8]; };
	/** A cell's height, and that of the land filled to its ways out: under Dry, not come to yet. */
	struct FHigh { double H, Fill; };
	constexpr double Dry = -1.0e29;
	TArray<FLinks, TAlignedHeapAllocator<64>> Links;
	TArray<FHigh> High;
	TArray<float> Alpine, Strike;
	Strike.Init(0.f, N);
	Alpine.SetNumUninitialized(N);
	const double CellKm2 = FMath::Square(CellCm / 1.e5);
	TArray<double> Lv, Ks, Tmp, Exit, ExitFar, WantOf, Got, Asked;
	// (By a lake: the level its water stands at where a cell's way out lies under it, and the least a cell's bed lies at, on it.)
	TArray<double> ExitStand, Bottom;
	if (bLake) { ExitStand.Init(-ShapeFar, N); Bottom.Init(-ShapeFar, N); }
	Links.SetNumUninitialized(N); High.SetNumUninitialized(N);
	for (TArray<double>* A : { &Lv, &Ks, &Tmp, &Exit, &ExitFar, &WantOf, &Got, &Asked }) { A->SetNumUninitialized(N); }
	TArray<int32> Outs;
	TArray<double> Su, Tv;
	Su.SetNumUninitialized(W); Tv.SetNumUninitialized(H);
	for (int32 i = 0; i < W; ++i) { Su[i] = TanAt(G->X0 + i); }
	for (int32 j = 0; j < H; ++j) { Tv[j] = TanAt(G->Y0 + j); }
	for (int32 c = 0; c < N; ++c)
	{
		const int32 k = Cells[c], I = k % W, J = k / W, X = G->X0 + I, Y = G->Y0 + J;
		const FVector2D P = SlonkLand::DetailNode(X, Y, ShapeGraph, Salt);
		const SlonkTerrain::FFaceStep Ground(Su[I], Tv[J]);
		FLinks& Li = Links[c];
		Exit[c] = ShapeFar; ExitFar[c] = 1.0;
		bool bByLine = false;
		for (int32 n = 0; n < 8; ++n)
		{
			Li.Nb[n] = -1; Li.Far[n] = 1.f;
			const int32 a = I + ShapeDI[n], b = J + ShapeDJ[n];
			if (a < 0 || b < 0 || a >= W || b >= H) { continue; }
			const int32 q = b * W + a;
			if (Floor[q] != 3 && Local[q] < 0) { continue; }
			// (A corner is joined only where the square between is split along it.)
			if (n >= 4 && SlonkLand::DetailDiagonalUp(FMath::Min(X, X + ShapeDI[n]), FMath::Min(Y, Y + ShapeDJ[n]), ShapeGraph, Salt) != (ShapeDI[n] == ShapeDJ[n])) { continue; }
			const FVector2D To = SlonkLand::DetailNode(X + ShapeDI[n], Y + ShapeDJ[n], ShapeGraph, Salt) - P;
			const double D = Ground.Length(To.X, To.Y);
			Li.Far[n] = (float)D;
			if (Floor[q] == 3) { if ((double)Level[q] < Exit[c]) { Exit[c] = Level[q]; ExitFar[c] = D; bByLine = Small[q] != 0; if (bLake) { ExitStand[c] = FMath::Max(Stand[q], Level[q]); } } }
			else { Li.Nb[n] = Local[q]; }
		}
		// (A main valley's side climbs from its line, which passes some way from its floor's cells' middles, not from the nearest of
		// them: by those, a valley that runs slantwise was a staircase, its sides toothed like a saw.)
		if (bByLine && Off[k] < FFineBlock::FarOff) { ExitFar[c] = FMath::Max((double)Off[k], 0.25); }
		if (Exit[c] < ShapeFar) { Outs.Add(c); }
		WantOf[c] = L.Read(L.Wanted, X, Y, Step);
		// (A lake's bed: its ribs as high over its valleys as the land comes to over the lake's level there, which leaves them standing
		// out of the water until it is as deep as they are high.)
		if (bLake && BedOf[k]) { Bottom[c] = Level[k]; WantOf[c] = Level[k] + Tune.LakeRibs * FMath::Max(WantOf[c] - Stand[k], 0.0); }
		High[c].H = WantOf[c] + 2000.0 * ((ShapeHash(X, Y, 77 + Salt) & 0xFFFF) / 65535.0);
		// (How steeply its water falls at a square kilometre, to begin with: by the relief about.)
		const double LocalRelief = L.Read(L.Relief, X, Y, Step);
		Ks[c] = FMath::Clamp(LocalRelief / 6.0e5, 1.0e-3, 2.0);
		// Exposed headwaters weather differently above the tree line.
		// Use the target surface here so the strength does not oscillate
		// with each drainage pass or depend on the current season.
		Alpine[c] = World.bRained && !(bLake && BedOf[k])
			? (float)SlonkAlpine::Exposure(WantOf[c], World.SnowlineCm, LocalRelief, World.Moisture) : 0.f;
		if (Alpine[c] > 0.f)
		{
			const FVector Normal = (FaceC[Face] + FaceU[Face] * Su[I] + FaceV[Face] * Tv[J]).GetSafeNormal();
			const FVector Km = Normal * (World.RadiusCm * 1.e-5);
			const double Rock = SlonkAlpine::Resistance(Km, World.Seed, CellCm * 1.e-5);
			const double Block = SlonkAlpine::Massif(Km, World.Seed);
			Strike[c] = (float)(Alpine[c] * (Rock + 0.39 * Block - 0.055));
			// Change the uplift target before routing water. The outlets
			// remain fixed and each pass can drain around harder strata.
			// Correct for the narrow crests lost to averaging on the 1.6 km grid.
			const double Lift = SlonkAlpine::UpliftCm(LocalRelief, Alpine[c], Strike[c]) * (CellCm > 1.e5 ? 1.15 : 1.0);
			WantOf[c] += Lift;
			High[c].H += Lift;
			Ks[c] *= 1.0 + 0.42 * Strike[c];
		}
	}
	// (Smoothed over its own ground alone, and past it from there.)
	const int32 R = FMath::Max(1, FMath::RoundToInt32(Tune.MatchSigma / CellCm));
	TArray<double> Bv, Bw, Bt;
	Bt.SetNumUninitialized(Num);
	Bw.Init(0.0, Num);
	for (int32 c = 0; c < N; ++c) { if (OwnAt[c]) { Bw[Cells[c]] = 1.0; } }
	ShapeBox(Bw, Bt, W, H, R);
	auto Ease = [&](TArray<double>& V)
	{
		double Mean = 0.0;
		Bv.Init(0.0, Num);
		for (int32 c = 0; c < N; ++c) { if (OwnAt[c]) { Bv[Cells[c]] = V[c]; Mean += V[c]; } }
		Mean /= Own;
		ShapeBox(Bv, Bt, W, H, R);
		for (int32 c = 0; c < N; ++c) { const int32 k = Cells[c]; V[c] = Bw[k] > 0.5 ? Bv[k] / Bw[k] : Mean; }
	};
	// ---- its passes ----
	/** Which way each runs down: to one of its eight neighbours, or out to a floor (-1). */
	TArray<int8> Way;
	TArray<int32> Order, Slope, Area, Into;
	TShapeHeap<FShapeLess> Heap;
	Way.SetNumUninitialized(N); Area.SetNumUninitialized(N); Into.SetNumUninitialized(N); Order.Reserve(N); Slope.Reserve(N); Heap.Reserve(N);
	for (int32 Pass = 0; Pass < Tune.Passes; ++Pass)
	{
		// (Its ways out: the flood from its floor, a hollow filled to its lip and a hair more each step. In the order of their
		// heights only where that may matter: a place with none lower beside it yet to be reached fills no hollow, and is gone on
		// from at once, up the slope over it; most are, and the flood comes to the same as with every one put in order.)
		Slope.Reset(); Heap.Reset();
		for (int32 c = 0; c < N; ++c) { High[c].Fill = 2.0 * Dry; }
		for (const int32 c : Outs) { High[c].Fill = FMath::Max(High[c].H, Exit[c] + 1.0e-3); Heap.Add({ High[c].Fill, c }); }
		Heap.Heapify();
		while (Heap.Num() > 0)
		{
			Slope.Add(Heap.Pop().K);
			while (Slope.Num() > 0)
			{
				const int32 x = Slope.Pop(EAllowShrinking::No);
				const double Lip = High[x].Fill + 1.0e-3;
				for (const int32 q : Links[x].Nb)
				{
					if (q < 0 || High[q].Fill > Dry) { continue; }
					const double Hq = High[q].H;
					bool bWaits = Hq <= Lip;
					High[q].Fill = FMath::Max(Hq, Lip);
					if (!bWaits) { for (const int32 m : Links[q].Nb) { if (m >= 0 && High[m].H <= Hq + 1.0e-3 && High[m].Fill <= Dry) { bWaits = true; break; } } }
					if (bWaits) { Heap.Push({ High[q].Fill, q }); }
					else { Slope.Add(q); }
				}
			}
		}
		// (Each place's way down, the steepest of its neighbours down the filled land; and what each drains: from the places
		// nothing runs to, down, each once all that runs to it has.)
		FMemory::Memzero(Into.GetData(), N * sizeof(int32));
		for (int32 c = 0; c < N; ++c)
		{
			Way[c] = -1; Area[c] = 1;
			const double Fc = High[c].Fill;
			if (Fc <= Dry) { continue; }
			const FLinks& Li = Links[c];
			double Best = Exit[c] < ShapeFar ? (Fc - Exit[c]) / ExitFar[c] : 0.0;
			for (int32 n = 0; n < 8; ++n)
			{
				const int32 q = Li.Nb[n];
				if (q < 0 || High[q].Fill >= Fc || High[q].Fill <= Dry) { continue; }
				const double D = (Fc - High[q].Fill) / Li.Far[n];
				if (D > Best) { Best = D; Way[c] = (int8)n; }
			}
			if (Way[c] >= 0) { ++Into[Li.Nb[Way[c]]]; }
		}
		Order.Reset();
		for (int32 c = 0; c < N; ++c)
		{
			// (Down from each as far as it is the last to come.)
			for (int32 x = c; Into[x] == 0 && High[x].Fill > Dry; )
			{
				Order.Add(x);
				Into[x] = -1;
				if (Way[x] < 0) { break; }
				const int32 q = Links[x].Nb[Way[x]];
				Area[q] += Area[x];
				--Into[q];
				x = q;
			}
		}
		// (From its floor up, each over the one it drains to by its fall there, easing to the steepest a hillside stands: well
		// before it, so what gathers water down a steep flank still lies gentler than the ribs beside it, and cuts into it.)
		for (int32 k = Order.Num() - 1; k >= 0; --k)
		{
			const int32 c = Order[k], n = Way[c];
			double D = ExitFar[c], Hr = Exit[c];
			Lv[c] = bLake ? FMath::Max(ExitStand[c], Exit[c]) : Exit[c];
			if (n >= 0) { const int32 q = Links[c].Nb[n]; Hr = High[q].H; Lv[c] = Lv[q]; D = Links[c].Far[n]; }
			double Fall = Ks[c] * (Area[c] < Falls.Num() ? Falls[Area[c]] : FallOf(Area[c]));
			// Apply throughout the erosion solve. The next pass then drains
			// through the newly cut saddles before the slope is limited.
			const double Catchment = Area[c] * CellKm2;
			Fall *= SlonkAlpine::FallFactor(Catchment, Alpine[c]);
			// Gully incision is strongest where small tributaries meet.
			// Preserve the larger valley floors and the main river network.
			const double Branch = Catchment / (0.08 + Catchment) / (1.0 + Catchment);
			Fall *= 1.0 + 0.36 * Strike[c] / (1.0 + Catchment) - 0.18 * Alpine[c] * Branch;
			const double Limit = SlonkAlpine::ScarpLimit(Tune.SlopeMax, Alpine[c], Strike[c]);
			Fall = Limit * Fall / FMath::Sqrt(FMath::Square(Limit) + FMath::Square(Fall));
			// (By a lake the land's streams come down to its level, and no lower, however deep its bed lies. On its bed the greater
			// run on at the bed (LakeStreamKm2), valleys drowned, and the ribs between stand over it, as they do on land. Climbing
			// over the bed as streams do on land, the whole of it rose out of the water, a shelf all round the lake.)
			if (bLake)
			{
				if (Bottom[c] > -1.0e29)
				{
					const double Rise = n < 0 ? 0.0 : Bottom[Links[c].Nb[n]] > -1.0e29 ? Hr - Bottom[Links[c].Nb[n]] : Hr - Lv[c];
					const double Stream = Area[c] * FMath::Square(CellCm / 1.0e5) / Tune.LakeStreamKm2;
					High[c].H = Bottom[c] + FMath::Max(Rise, 0.0) + Fall / (1.0 + Stream * Stream) * D * CellCm;
					continue;
				}
				Hr = FMath::Max(Hr, Lv[c]);
			}
			High[c].H = Hr + Fall * D * CellCm;
		}
		for (int32 t = 0; t < Tune.CreepTimes; ++t)
		{
			for (int32 c = 0; c < N; ++c)
			{
				const FLinks& Li = Links[c];
				const double Hc = High[c].H;
				double Sum = 0.0;
				for (int32 n = 0; n < 4; ++n) { if (Li.Nb[n] >= 0) { Sum += High[Li.Nb[n]].H - Hc; } }
				// Less soil creep on exposed rock. The valley floor still
				// receives sediment and the fixed outlets never move.
				const double Divide = (0.72 * Alpine[c] + 0.18 * Strike[c]) / (1.0 + Area[c] * CellKm2);
				Tmp[c] = Hc + Tune.Creep * (1.0 - Divide) * Sum;
			}
			for (int32 c = 0; c < N; ++c) { High[c].H = Tmp[c]; }
		}
		// (Its uplift put right where it stands higher or lower than the land is to, over the floor it drains to now.)
		if (Pass < Tune.Passes - 3)
		{
			for (int32 c = 0; c < N; ++c)
			{
				if (High[c].Fill <= Dry) { Lv[c] = WantOf[c]; }
				const double Foot = bLake && Bottom[c] > -1.0e29 ? Bottom[c] : Lv[c];
				Got[c] = FMath::Max(High[c].H - Foot, 0.0); Asked[c] = Tune.Over * FMath::Max(WantOf[c] - Foot, Tune.Least);
			}
			Ease(Got); Ease(Asked);
			for (int32 c = 0; c < N; ++c) { Ks[c] = FMath::Clamp(Ks[c] * FMath::Pow(FMath::Clamp(Asked[c] / FMath::Max(Got[c], 100.0), 0.2, 5.0), 0.7), 5.0e-4, 3.0); }
		}
	}
	for (int32 c = 0; c < N; ++c) { if (High[c].Fill > Dry) { G->Top[Cells[c]] = (float)(High[c].H + Tune.PastRise * Beyond[c] * CellCm); } }
	int32 ShutIn = 0;
	for (int32 c = 0; c < N; ++c) { ShutIn += OwnAt[c] && High[c].Fill <= Dry ? 1 : 0; }
	CellsMade.fetch_add(Own); CellsShutIn.fetch_add(ShutIn);
	Made.fetch_add(1);
	MadeMicros.fetch_add((int64)((FPlatformTime::Seconds() - T0) * 1.0e6));
	return G;
}

TSharedPtr<const FLandGrounds::FGround, ESPMode::ThreadSafe> FLandGrounds::Ground(int32 Face, int32 Owner, const FLattice& L) const
{
	// (Some 100 KB each on cells of 100 m, by their area on coarser: as many as a view's tiles share.)
	return Grounds->Get(((uint64)Face << 40) | (uint64)(uint32)Owner, (CellCm > 1.0e5 ? 8192 : CellCm > 2.0e4 ? 2048 : 512) * ShapeKeep(), [&]() { return MakeGround(Face, Owner, L); });
}

void FLandGrounds::SetTune(const FLandShapeTune& In)
{
	Tune = In;
	Falls.SetNumUninitialized(32768);
	for (int32 n = 0; n < Falls.Num(); ++n) { Falls[n] = FallOf(n); }
}

void FLandGrounds::Rest() const
{
	const double Last = LastShaped.load();
	if (Last <= 0.0 || Shaping.load() > 0 || FPlatformTime::Seconds() - Last < 5.0) { return; }
	LastShaped.store(0.0);
	Lattices->Keep(1); Coarse->Keep(1000); Fine->Keep(500);
	Grounds->Keep(CellCm > 1.0e5 ? 1000 : CellCm > 2.0e4 ? 300 : 64);
}

int32 FLandGrounds::Shape(int32 Face, int32 X0, int32 Y0, int32 S, TArray<float>& OutH, TArray<uint8>& OutShaped) const
{
	// (Some way about it, for what is done where two sides of a divide meet, and for the valleys' own sides: as far as the side of
	// one a kilometre and a half over its neighbour's floor runs down to it, and what that leaves steeper than a slope stands.)
	const int32 Rim = FMath::CeilToInt32(4.0e5 / CellCm) + 4, W = S + 2 * Rim, Xa = X0 - Rim, Ya = Y0 - Rim, Num = W * W;
	const int32 Past = FMath::CeilToInt32(Tune.Past / CellCm) + 2 * Step, Wide = FMath::CeilToInt32((4.0 * Valleys.CellCm() + LatticePastCm) / CellCm);
	TArray<int32> Owners;
	TArray<float> Wanted, Climbs, Rock;
	// (The lattice out so far that each ground that reaches the square, and all it is worked out from, lies well within it, and
	// comes out the same from this one as from any other square's: a ground's own reach goes by the model's cells, but what
	// is read about it by its smoothings' reach, in km, however small the world's cells are.)
	// (And most of it is that margin: one is made for so many tiles together, 4 by 4 of the finest grid's or 2 by 2 of the next (the coarsest's are wide against their margin, and have each its own),
	// for whichever of them comes first, and read by the others. A square that is not a tile of theirs has its own.)
	Shaping.fetch_add(1);
	TSharedPtr<const FLattice, ESPMode::ThreadSafe> Shared;
	{
		constexpr int32 Core = FLandDetailTiles::Core;
		const int32 Q = (CellCm > 1.0e5 ? 1 : CellCm > 2.0e4 ? 2 : 4) * Core, Pad = FLandDetailTiles::Band + 2 + Rim;
		const int32 Sx = ShapeDiv(X0 + S / 2, Q), Sy = ShapeDiv(Y0 + S / 2, Q);
		if (Xa >= Sx * Q - Pad && Ya >= Sy * Q - Pad && Xa + W <= (Sx + 1) * Q + Pad && Ya + W <= (Sy + 1) * Q + Pad)
		{
			// (Some 5 to 13 MB each.)
			Shared = Lattices->Get(ShapeKey(Face, Sx, Sy), 8 * ShapeKeep(), [&]()
			{
				TSharedPtr<FLattice, ESPMode::ThreadSafe> Made1 = MakeShared<FLattice, ESPMode::ThreadSafe>();
				MakeLattice(Face, Sx * Q - Pad - Wide, Sy * Q - Pad - Wide, (Sx + 1) * Q + Pad + Wide, (Sy + 1) * Q + Pad + Wide, *Made1);
				return TSharedPtr<const FLattice, ESPMode::ThreadSafe>(Made1);
			});
		}
		else
		{
			TSharedPtr<FLattice, ESPMode::ThreadSafe> Own = MakeShared<FLattice, ESPMode::ThreadSafe>();
			MakeLattice(Face, Xa - Wide, Ya - Wide, Xa + W + Wide, Ya + W + Wide, *Own);
			Shared = Own;
		}
	}
	const FLattice& L = *Shared;
	{
		TSet<int32> Had;
		// This lattice is shared across up to sixteen tiles. Visit only
		// the inclusive range that can contribute ground to this tile.
		const int32 XMin = FMath::Max(0, -ShapeDiv(Past - Xa, Step) - L.X0);
		const int32 YMin = FMath::Max(0, -ShapeDiv(Past - Ya, Step) - L.Y0);
		const int32 XMax = FMath::Min(L.W - 1, ShapeDiv(Xa + W + Past, Step) - L.X0);
		const int32 YMax = FMath::Min(L.H - 1, ShapeDiv(Ya + W + Past, Step) - L.Y0);
		for (int32 Y = YMin; Y <= YMax; ++Y)
		{
			for (int32 X = XMin; X <= XMax; ++X)
			{
				const int32 Owner = L.Owner[Y * L.W + X];
				if (Owner == NoOwner) { continue; }
				bool bHad = false;
				Had.Add(Owner, &bHad);
				if (!bHad) { Owners.Add(Owner); }
			}
		}
		Wanted.SetNumUninitialized(Num);
		Climbs.SetNumUninitialized(Num);
		Rock.SetNumUninitialized(Num);
		for (int32 k = 0; k < Num; ++k)
		{
			Wanted[k] = (float)L.Read(L.Wanted, Xa + k % W, Ya + k / W, Step);
			// (How steeply a valley's side rises from its floor at the least: by the relief about, hardly at all on a plain.)
			const double Relief = L.Read(L.Relief, Xa + k % W, Ya + k / W, Step);
			Climbs[k] = (float)FMath::Clamp(0.25 * Relief / 1.5e5, 0.001, 0.06);
			Rock[k] = World.bRained ? (float)SlonkAlpine::Exposure(Wanted[k], World.SnowlineCm, Relief, World.Moisture) : 0.f;
		}
	}
	TArray<TSharedPtr<const FGround, ESPMode::ThreadSafe>> Gs;
	Gs.SetNum(Owners.Num());
	ParallelFor(TEXT("LandGrounds"), Owners.Num(), CellCm > 1.0e5 ? 16 : CellCm > 2.0e4 ? 4 : 1, [&](int32 i) { Gs[i] = Ground(Face, Owners[i], L); }, EParallelForFlags::BackgroundPriority);
	// ---- the lowest of them ----
	TArray<double> Hh, Side;
	TArray<uint8> Floor;
	Hh.Init(ShapeFar, Num); Floor.Init(0, Num); Side.Init(-ShapeFar, Num);
	// (A lake's level at each of its cells, where its bed is shaped near its shore.)
	TArray<float> Stand;
	if (L.bLakes) { Stand.Init(-(float)ShapeFar, Num); }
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
	TShapeHeap<FShapeMore> Heap;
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
					double Level = B->Level[q], Else = Wanted[k];
					if (L.bLakes && B->Lake[q] && Level > 0.0)
					{
						double Depth = 0.0;
						const FLattice::EBed Bed = L.BedAt(i, j, Step, Tune, B->Line[q] >= 0, Depth);
						if (Bed != FLattice::EBed::Deep || Depth > 0.0)
						{
							Stand[k] = B->Level[q];
							Level = Else = Level - Depth;
							Floor[k] = Bed == FLattice::EBed::Shaped ? 0 : Bed == FLattice::EBed::Valley ? 1 : 3;
						}
					}
					if (Floor[k] != 0 || (L.bLakes && Stand[k] > 0.f)) { Rock[k] = 0.f; }
					if (Floor[k] != 0) { Hh[k] = Level; }
					else if (Hh[k] >= ShapeFar) { Hh[k] = Else; }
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
	// (How far each cell lies from the next, by the ground.)
	TArray<double> Su, Tv;
	Su.SetNumUninitialized(W); Tv.SetNumUninitialized(W);
	for (int32 i = 0; i < W; ++i) { Su[i] = TanAt(Xa + i); Tv[i] = TanAt(Ya + i); }
	const FFar Far = FarOver(Xa, Ya, W, W, 1);
	{
		// (And from a lake's level along its shore, on the land beside it alone: its bed goes down from there.)
		const int32 Floors = Heap.Num();
		for (int32 k = 0; k < Num && L.bLakes; ++k)
		{
			if (Stand[k] <= 0.f) { continue; }
			const int32 I = k % W, J = k / W;
			for (int32 n = 0; n < 4; ++n)
			{
				const int32 a = I + ShapeDI[n], b = J + ShapeDJ[n];
				if (a >= 0 && b >= 0 && a < W && b < W && Stand[b * W + a] <= 0.f) { Heap.Add({ Stand[k], k }); break; }
			}
		}
		for (int32 f = 0; f < Heap.Num(); ++f)
		{
			const FShapeQ& Fl = Heap.A[f];
			const bool bShore = f >= Floors;
			const int32 I = Fl.K % W, J = Fl.K / W;
			const SlonkTerrain::FFaceStep At(Su[I], Tv[J]);
			// (No cell further than its reach lies within it: a hair over three, as it is nearly everywhere, is three.)
			const int32 Ru = FMath::FloorToInt32(At.ReachU(SideCm / CellCm) + 1.0e-6), Rv = FMath::FloorToInt32(At.ReachV(SideCm / CellCm) + 1.0e-6);
			for (int32 b = FMath::Max(J - Rv, 0); b <= FMath::Min(J + Rv, W - 1); ++b)
			{
				for (int32 a = FMath::Max(I - Ru, 0); a <= FMath::Min(I + Ru, W - 1); ++a)
				{
					const int32 k = b * W + a;
					if (Floor[k] != 0 || (bShore && Stand[k] > 0.f)) { continue; }
					const double D = CellCm * At.Length(a - I, b - J);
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
	Heap.Heapify();
	while (Heap.Num() > 0)
	{
		const FShapeQ It = Heap.Pop();
		if (It.V < Side[It.K]) { continue; }
		const int32 I = It.K % W, J = It.K / W;
		const float* const FarHere = Far.At(I, J);
		for (int32 n = 0; n < 8; ++n)
		{
			const int32 a = I + ShapeDI[n], b = J + ShapeDJ[n];
			if (a < 0 || b < 0 || a >= W || b >= W) { continue; }
			const int32 k = b * W + a;
			if (Floor[k] != 0) { continue; }
			// (In whole sixteenths of a centimetre.)
			const double V = FMath::FloorToDouble((It.V - 0.7 * Tune.SlopeMax * (double)FarHere[ShapeWay[n]]) * 16.0) / 16.0;
			if (V > Side[k] && V > Hh[k]) { Side[k] = V; Heap.Push({ V, k }); }
		}
	}
	for (int32 k = 0; k < Num; ++k) { if (Floor[k] == 0) { Hh[k] = FMath::Max(Hh[k], Side[k]); } }
	// ---- no side of a divide steeper than a hillside stands, and the crests eased. Half as steep at its foot by standing water:
	// over that cell it passes into the model's own shore, which lies lower (FLandDetailTiles' ground), and at a hillside's
	// slope the two together made a wall round every lake with hills by it ----
	TShapeHeap<FShapeLess> Lowest;
	Lowest.Reserve(Num);
	for (int32 k = 0; k < Num; ++k) { Lowest.Add({ Hh[k], k }); }
	Lowest.Heapify();
	while (Lowest.Num() > 0)
	{
		const FShapeQ It = Lowest.Pop();
		if (It.V > Hh[It.K]) { continue; }
		// The lower end sets the angle. Keep the original apron where
		// rock meets a river, lake or shore, even below a steep wall.
		const int32 I = It.K % W, J = It.K / W;
		double Block = 0.0;
		if (Rock[It.K] > 0.f)
		{
			const FVector D = (FaceC[Face] + FaceU[Face] * Su[I] + FaceV[Face] * Tv[J]).GetSafeNormal();
			Block = SlonkAlpine::Massif(D * (World.RadiusCm * 1.e-5), World.Seed);
		}
		const double SlopeLimit = SlonkAlpine::ScarpLimit(Tune.SlopeMax, Rock[It.K], 1.26 * Block * Rock[It.K]);
		const float* const FarHere = Far.At(I, J);
		for (int32 n = 0; n < 8; ++n)
		{
			const int32 a = I + ShapeDI[n], b = J + ShapeDJ[n];
			if (a < 0 || b < 0 || a >= W || b >= W) { continue; }
			const int32 k = b * W + a;
			const double Most = It.V + (Floor[It.K] == 3 && !(L.bLakes && Stand[It.K] > 0.f && It.V < Stand[It.K] - 100.0) ? 0.5 : 1.0) * SlopeLimit * (double)FarHere[ShapeWay[n]];
			if (Floor[k] == 0 && Hh[k] > Most) { Hh[k] = Most; Lowest.Push({ Most, k }); }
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
				if (Floor[k] == 0) { Hh[k] = T[k] + Tune.Creep * (1.0 - 0.65 * Rock[k]) * (T[k - 1] + T[k + 1] + T[k - W] + T[k + W] - 4.0 * T[k]); }
			}
		}
	}
	// Creep and the meeting of independently solved valleys can close a
	// channel. Let sediment accumulate up to its lowest local spillway.
	// A bounded search in the immutable surface keeps overlapping tiles
	// identical. A point can depend on a pit one reach away and that pit
	// on its far bank another reach away. Leave the rest of the rim to
	// slope limiting and smoothing. Never fill mapped water or lake beds.
	if (World.bRained && CellCm <= 2.e4)
	{
		const int32 Reach = FMath::Min(14, (Rim - 8) / 2);
		TArray<int32> Seen, Basin;
		Seen.Init(INDEX_NONE, Num);
		Side = Hh;
		const auto Fixed = [&](int32 K) { return Floor[K] != 0 || (L.bLakes && Stand[K] > 0.f); };
		for (int32 J = Reach; J < W - Reach; ++J)
		{
			for (int32 I = Reach; I < W - Reach; ++I)
			{
				const int32 Start = J * W + I;
				if (Fixed(Start) || Hh[Start] <= 0.0) { continue; }
				bool bPit = true;
				for (int32 n = 0; n < 8; ++n)
				{
					const int32 q = Start + ShapeDJ[n] * W + ShapeDI[n];
					if (Hh[q] < Hh[Start] || (Hh[q] == Hh[Start] && q < Start)) { bPit = false; break; }
				}
				if (!bPit) { continue; }
				Basin.Reset();
				Lowest.Reset();
				Lowest.Push({ Hh[Start], Start });
				Seen[Start] = Start;
				while (Lowest.Num() > 0)
				{
					const FShapeQ Point = Lowest.Pop();
					const int32 K = Point.K;
					if (Fixed(K) || Point.V < Hh[Start] || FMath::Abs(I - K % W) == Reach || FMath::Abs(J - K / W) == Reach)
					{
						// Walk back from the outlet. A lower basin beyond a
						// saddle must not be raised to the upstream saddle.
						double Level = Point.V;
						for (int32 Idx = Basin.Num() - 1; Idx >= 0; --Idx)
						{
							const int32 q = Basin[Idx];
							Level = FMath::Max(Level, Hh[q]);
							Side[q] = FMath::Max(Side[q], Level);
						}
						break;
					}
					Basin.Add(K);
					for (int32 n = 0; n < 8; ++n)
					{
						const int32 q = K + ShapeDJ[n] * W + ShapeDI[n];
						if (Seen[q] == Start) { continue; }
						Seen[q] = Start;
						Lowest.Push({ Hh[q], q });
					}
				}
			}
		}
		Swap(Hh, Side);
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
				if (L.bLakes && Stand[k] > 0.f) { Hh[k] = FMath::Min(Hh[k], FMath::Max(T[k], Stand[k] - LakeMouthCm)); }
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
	LastShaped.store(FPlatformTime::Seconds());
	Shaping.fetch_sub(1);
	return Owners.Num();
}
