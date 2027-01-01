// Slonk - the land eroded finer than the land model's cells, a tile at a time (LandDetail.h).
//
// Each pass: the water finds its way out of the tile from every cell (a priority flood from where it may leave: a
// model river's floodplain, a lake, the sea or the tile's edge, so a hollow fills to its lowest lip and drains over it
// rather than holding the water); each cell drains to its steepest neighbour down that filled land; the water gathers
// down those ways (each cell's area the cells that drain through it); each cell cuts toward the one it drains to as its
// area allows (the stream power law, done implicitly from the outlets up, so it is steady at any pace); and the
// hillsides creep, rounding the ridges. Where the land is held, nothing moves.
//
// The cells are the nodes of a graph. On the plain grid, each joins its eight neighbours. With Graph above nothing, each
// node is moved about its cell's middle at random and each square of four split by its shorter diagonal, so each joins
// its four sides and two or so of its corners, the triangles of jittered points: the ways the water may take then run
// in every direction rather than the grid's eight (after Cordonnier, Braun, Cani, Benes, Galin, Peytavie and Guérin,
// "Large Scale Terrain Generation from Tectonic Uplift and Fluvial Erosion", 2016, written from its description).

#include "LandDetail.h"
#include "GlacierTransport.h"
#include "TerrainBudget.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "WorldGenome.h"
#include "LandModel.h"
#include "LandShape.h"
#include "Async/ParallelFor.h"
#include "Tasks/Task.h"
#include "HAL/IConsoleManager.h"

// How many tiles are kept (FLandDetailTiles::MaxTiles by default): a view by a face's edge wants both faces' tiles about it.
static TAutoConsoleVariable<int32> CVarLandMaxDetailTiles(TEXT("slonk.Land.MaxDetailTiles"), FLandDetailTiles::MaxTiles,
	TEXT("How many of the land's fine tiles are kept, the least lately used let go past it"));
// Which samples read them (FLandDetailTiles::FullUnderGap): by the terrain's levels, or as before (for comparing).
static TAutoConsoleVariable<int32> CVarLandTileLevels(TEXT("slonk.Land.TileLevels"), 1,
	TEXT("The land's fine tiles read in full by the 20 km chunks and finer and not at all by the 39 km ones (1, the default), or in part by those by a cube face's edges too (0, as before). Chunks built after a change take it."));

namespace
{
	constexpr int32 DetailDI[8] = { 1, -1, 0, 0, 1, 1, -1, -1 };
	constexpr int32 DetailDJ[8] = { 0, 0, 1, -1, 1, -1, 1, -1 };

	FORCEINLINE uint32 DetailHash(int32 I, int32 J, uint32 Salt)
	{
		uint32 H = (uint32)I * 0x8DA6B343u ^ (uint32)J * 0xD8163841u ^ Salt * 0xCB1AB31Fu;
		H ^= H >> 15; H *= 0x2C1B3C6Du; H ^= H >> 12; H *= 0x297A2D39u; H ^= H >> 15;
		return H;
	}
}

FVector2D SlonkLand::DetailNode(int32 I, int32 J, double Graph, uint32 Salt)
{
	if (Graph <= 0.0) { return FVector2D(I, J); }
	const uint32 H = DetailHash(I, J, 0x51A7u + Salt * 0x9E3779B9u);
	return FVector2D(I + Graph * ((H & 0xFFFF) / 65535.0 - 0.5), J + Graph * ((H >> 16) / 65535.0 - 0.5));
}

bool SlonkLand::DetailDiagonalUp(int32 I, int32 J, double Graph, uint32 Salt)
{
	// (The square whose lowest corner is (I, J): true where it is split from (I, J) to (I + 1, J + 1).)
	const double A = FVector2D::DistSquared(DetailNode(I, J, Graph, Salt), DetailNode(I + 1, J + 1, Graph, Salt));
	const double B = FVector2D::DistSquared(DetailNode(I + 1, J, Graph, Salt), DetailNode(I, J + 1, Graph, Salt));
	return A <= B;
}

void SlonkLand::ErodeDetail(const FLandDetailIn& In, TArray<float>& OutHeight)
{
	const int32 S = In.S, NN = S * S;
	OutHeight.SetNumUninitialized(NN);
	if (S < 3 || In.Base.Num() != NN || In.Rough.Num() != NN || In.Held.Num() != NN) { for (int32 k = 0; k < FMath::Min(NN, In.Base.Num()); ++k) { OutHeight[k] = In.Base[k]; } return; }
	TArray<double> H;
	H.SetNumUninitialized(NN);
	for (int32 k = 0; k < NN; ++k) { H[k] = (double)In.Base[k] + (In.Held[k] ? 0.0 : (double)In.Rough[k]); }
	auto IsEdge = [S](int32 k) { const int32 I = k % S, J = k / S; return I == 0 || J == 0 || I == S - 1 || J == S - 1; };
	// (Each node's neighbours, and how far each is, in cells: the eight, or on the jittered graph its triangles' corners.)
	const bool bGraph = In.Graph > 0.0;
	TArray<uint8> Links;
	TArray<float> Dist;
	Links.SetNumUninitialized(NN);
	Dist.SetNumUninitialized(NN * 8);
	TArray<double> Su, Tv;
	Su.SetNumUninitialized(S); Tv.SetNumUninitialized(S);
	for (int32 i = 0; i < S; ++i)
	{
		Su[i] = In.NodeU > 0.0 ? FMath::Tan((-1.0 + (In.X0 + i + 0.5) * In.NodeU) * UE_DOUBLE_PI * 0.25) : 0.0;
		Tv[i] = In.NodeU > 0.0 ? FMath::Tan((-1.0 + (In.Y0 + i + 0.5) * In.NodeU) * UE_DOUBLE_PI * 0.25) : 0.0;
	}
	{
		TArray<uint8> Up;
		Up.SetNumUninitialized(NN);
		for (int32 k = 0; k < NN; ++k) { Up[k] = bGraph ? (SlonkLand::DetailDiagonalUp(In.X0 + k % S, In.Y0 + k / S, In.Graph, In.Salt) ? 1 : 0) : 1; }
		for (int32 k = 0; k < NN; ++k)
		{
			const int32 I = k % S, J = k / S;
			const FVector2D Pk = SlonkLand::DetailNode(In.X0 + I, In.Y0 + J, In.Graph, In.Salt);
			const SlonkTerrain::FFaceStep Ground(Su[I], Tv[J]);
			uint8 L = 0;
			for (int32 n = 0; n < 8; ++n)
			{
				const int32 Ii = I + DetailDI[n], Jj = J + DetailDJ[n];
				if (Ii < 0 || Jj < 0 || Ii >= S || Jj >= S) { continue; }
				if (bGraph && n >= 4)
				{
					// (A corner is joined only where the square between them is split along it.)
					const int32 Qi = FMath::Min(I, Ii), Qj = FMath::Min(J, Jj);
					const bool bRising = (Ii - I) == (Jj - J);
					if (Up[Qj * S + Qi] != (bRising ? 1 : 0)) { continue; }
				}
				L |= (uint8)(1u << n);
				const FVector2D To = SlonkLand::DetailNode(In.X0 + Ii, In.Y0 + Jj, In.Graph, In.Salt) - Pk;
				Dist[k * 8 + n] = (float)Ground.Length(To.X, To.Y);
			}
			Links[k] = L;
		}
	}
	TArray<int32> Rec, Stack;
	TArray<double> Fill, Area;
	TArray<uint8> Seen;
	Rec.SetNumUninitialized(NN); Fill.SetNumUninitialized(NN); Area.SetNumUninitialized(NN); Seen.SetNumUninitialized(NN);
	Stack.Reserve(NN);
	struct FQ { double V; int32 K; };
	auto Less = [](const FQ& A, const FQ& B) { return A.V < B.V || (A.V == B.V && A.K < B.K); };
	TArray<FQ> Heap;
	Heap.Reserve(NN);
	TArray<double> Next;
	Next.SetNumUninitialized(NN);
	const bool bFloor = In.Floor.Num() == NN;
	// (A cell already under its floor, as the roughness may leave it, stays where it is.)
	TArray<double> Start = H;
	auto HPrev = [&Start](int32 k) { return Start[k]; };
	const bool bUplift = In.Uplift.Num() == NN;
	// (Or, with Steady, the land the water would leave at last worked out at once, each cell over the one it drains to by
	// as much as its uplift asks against its cut, the ways down found afresh on it each time.)
	const bool bSteady = In.Steady > 0 && bUplift;
	const bool bRoot = In.AreaPower == 0.5;
	for (int32 Pass = 0; Pass < (bSteady ? In.Steady : In.Passes); ++Pass)
	{
		if (bUplift && !bSteady) { for (int32 k = 0; k < NN; ++k) { if (!In.Held[k] && !IsEdge(k)) { H[k] += In.Uplift[k]; } } }
		// (Its ways out: the flood from the outlets, each cell reached from the lowest it can be; a hollow's cells at its
		// lip's level and a hair more each step, so they still run toward it.)
		FMemory::Memzero(Seen.GetData(), NN);
		Stack.Reset();
		Heap.Reset();
		for (int32 k = 0; k < NN; ++k)
		{
			Rec[k] = -1;
			if (In.Held[k] || IsEdge(k)) { Fill[k] = H[k]; Seen[k] = 1; Heap.HeapPush(FQ{ H[k], k }, Less); }
		}
		while (Heap.Num() > 0)
		{
			FQ It;
			Heap.HeapPop(It, Less, EAllowShrinking::No);
			Stack.Add(It.K);
			const int32 I = It.K % S, J = It.K / S;
			for (int32 n = 0; n < 8; ++n)
			{
				if (!(Links[It.K] & (1u << n))) { continue; }
				const int32 Nk = (J + DetailDJ[n]) * S + I + DetailDI[n];
				if (Seen[Nk]) { continue; }
				Seen[Nk] = 1;
				Rec[Nk] = It.K;
				Fill[Nk] = FMath::Max(H[Nk], Fill[It.K] + 1.0e-3);
				Heap.HeapPush(FQ{ Fill[Nk], Nk }, Less);
			}
		}
		// (Each cell's way down: on the jittered graph, or where asked at random, the steepest of its neighbours down the
		// filled land (each one's fall weighted by up to 1 + Jitter afresh each pass, so over the passes the water does not
		// keep to one way); the filled land falls strictly toward the outlets, so the ways never loop, and the flood, which
		// takes the cells low to high by it, has each after the one it drains to.)
		if (bGraph || In.Jitter > 0.0)
		{
			for (int32 k = 0; k < NN; ++k)
			{
				if (In.Held[k] || IsEdge(k)) { continue; }
				const int32 I = k % S, J = k / S;
				double Best = 0.0;
				int32 Br = -1;
				for (int32 n = 0; n < 8; ++n)
				{
					if (!(Links[k] & (1u << n))) { continue; }
					const int32 Nk = (J + DetailDJ[n]) * S + I + DetailDI[n];
					const double Drop = (Fill[k] - Fill[Nk]) / Dist[k * 8 + n];
					if (Drop <= 0.0) { continue; }
					double W = Drop;
					if (In.Jitter > 0.0)
					{
						const uint32 Hs = DetailHash(k, Pass, 0x1234u + n);
						W *= 1.0 + In.Jitter * ((Hs >> 8) & 0xFFFF) / 65535.0;
					}
					if (W > Best) { Best = W; Br = Nk; }
				}
				if (Br >= 0) { Rec[k] = Br; }
			}
		}
		// (The area each drains, in cells: from the last reached, the highest, down.)
		for (int32 k = 0; k < NN; ++k) { Area[k] = 1.0; }
		for (int32 s = Stack.Num() - 1; s >= 0; --s) { const int32 k = Stack[s]; if (Rec[k] >= 0) { Area[Rec[k]] += Area[k]; } }
		// (The cut, implicitly from the outlets up: each cell toward the one it drains to, never under it. A stream that
		// drains HoldArea or more keeps to the base, as the land's own streams do, so the tile does not rise as one dome
		// from its edges but in hills between them.)
		for (const int32 k : Stack)
		{
			const int32 R = Rec[k];
			if (R < 0 || In.Held[k]) { continue; }
			if (In.HoldArea > 0.0 && Area[k] >= In.HoldArea) { H[k] = FMath::Min(H[k], (double)In.Base[k]); continue; }
			if (!bSteady && (H[k] <= H[R] || Area[k] < In.ChannelArea)) { continue; }
			double Far = 1.0;
			for (int32 n = 0; n < 8; ++n) { if ((Links[k] & (1u << n)) && (k / S + DetailDJ[n]) * S + k % S + DetailDI[n] == R) { Far = Dist[k * 8 + n]; break; } }
			if (bSteady)
			{
				// (Where the cut takes away as much as the uplift brings: its fall to the one it drains to, uplift over cut,
				// as far as it is, over its area to the power.)
				double Rise = In.Uplift[k] / FMath::Max(In.Cut, 1.0e-9) * Far / (bRoot ? FMath::Sqrt(Area[k]) : FMath::Pow(Area[k], In.AreaPower));
				if (In.SlopeMax > 0.0) { Rise = FMath::Min(Rise, In.SlopeMax * Far * In.CellCm); }
				H[k] = H[R] + Rise;
				// (Never under the base where asked: where the land falls more steeply than the water's own slope, it
				// stays as it was, rather than the water cutting into it.)
				if (In.bOverBase) { H[k] = FMath::Max(H[k], (double)In.Base[k]); }
				continue;
			}
			const double F = In.Cut * FMath::Pow(Area[k], In.AreaPower) / Far;
			H[k] = FMath::Max((H[k] + F * H[R]) / (1.0 + F), H[R]);
			if (bFloor) { H[k] = FMath::Max(H[k], FMath::Min((double)In.Floor[k], HPrev(k))); }
		}
		// (The creep: each cell toward the mean of its four sides, but where held and on the edge; worked out at once,
		// SteadyCreep times.)
		for (int32 c = 0; c < (bSteady ? In.SteadyCreep : 1); ++c)
		{
			for (int32 k = 0; k < NN; ++k)
			{
				if (In.Held[k] || IsEdge(k)) { Next[k] = H[k]; continue; }
				const double Lap = H[k - 1] + H[k + 1] + H[k - S] + H[k + S] - 4.0 * H[k];
				Next[k] = H[k] + In.Creep * Lap;
				// (Nor under what the cut keeps it over: its floor, and with the steady state the base where asked.)
				if (bFloor) { Next[k] = FMath::Max(Next[k], FMath::Min((double)In.Floor[k], HPrev(k))); }
				if (bSteady && In.bOverBase) { Next[k] = FMath::Max(Next[k], (double)In.Base[k]); }
			}
			Swap(H, Next);
		}
	}
	for (int32 k = 0; k < NN; ++k) { OutHeight[k] = (float)H[k]; }
}

// ---- a world's tiles ----

namespace
{
	/** How deep the samples on this thread may go: above 0, they make no tiles (SlonkLand::FNoDetailTiles). */
	thread_local int32 GNoDetailTiles = 0;
	thread_local int32 GWaitForDetailTiles = 0;
	/** How many threads stand waiting for a tile another makes. */
	std::atomic<int32> GThreadsWaiting = 0;
	/** Above 0: the samples on this thread read only the tiles already made (SlonkLand::FReadyDetailTiles). */
	thread_local int32 GReadyDetailTiles = 0;
	std::atomic<uint64> GDetailSerial{ 1 };

	/** The last few tiles this thread read, so most samples find theirs without the lock. Weak: a tile let go (past
	 *  MaxTiles, or with its world's set) goes, whichever threads read it last. */
	struct FDetailRecent { uint64 Serial = 0, Key = 0; TWeakPtr<FLandDetailTiles::FSlot, ESPMode::ThreadSafe> Slot; };
	thread_local FDetailRecent GDetailRecent[4];
	thread_local int32 GDetailRecentNext = 0;

	/** The raw detail (cm over the base) a tile's ridges come to, about (the 99th centile over the land it moves, on a
	 *  plain and a plateau alike): its detail is read over it, so its valleys' floors stay at the base, where its streams
	 *  meet the model's rivers, and its ridges come to about 1. */
	constexpr double DetailScaleCm = 4700.0;

	FORCEINLINE uint64 DetailKey(int32 Face, int32 TX, int32 TY)
	{
		return ((uint64)(uint32)Face << 58) | ((uint64)((uint32)(TX + (1 << 28)) & 0x1FFFFFFFu) << 29) | (uint64)((uint32)(TY + (1 << 28)) & 0x1FFFFFFFu);
	}
}

struct FLandDetailTiles::FTile
{
	int32 Face = 0, S = 0, X0 = 0, Y0 = 0;
	uint32 Salt = 0;
	/** Each level's detail: level k averages 2^k by 2^k cells, (S + 2^k - 1) / 2^k a side; in sixteenths of a thousandth
	 *  or so (Q: 0 to 4, never under 0), half the room of floats, so the tiles a wide view reads are kept at once. */
	static constexpr double Q = 1.0 / 16384.0;
	TArray<uint16> L[Levels];
	/** Shaped: how much of each is ground, not water, 0..255, at each level. */
	TArray<uint8> G[Levels];
	TArray<uint8> SnowSupply;
	double SupplyAt(double X, double Y) const
	{
		if (SnowSupply.IsEmpty()) { return 0.; }
		const double U = FMath::Clamp(X - X0, 0., S - 1.), V = FMath::Clamp(Y - Y0, 0., S - 1.);
		const int32 I = FMath::Min(FMath::FloorToInt32(U), S - 2), J = FMath::Min(FMath::FloorToInt32(V), S - 2);
		const uint8* A = SnowSupply.GetData() + J * S + I;
		return FMath::Lerp(FMath::Lerp((double)A[0], (double)A[1], U - I),
			FMath::Lerp((double)A[S], (double)A[S + 1], U - I), V - J) / 255.;
	}
	int32 SL[Levels] = { 0 };

	static uint16 Quantize(double V) { return (uint16)FMath::Clamp(FMath::RoundToInt32(V / Q), 0, 65535); }
	/** What a kept value stands for: Low and so many Units (a detail: 0 and Q; a height, cm: its least, and a share of its
	 *  range). */
	double Low = 0.0, Unit = Q;
	double At0(int32 I, int32 J) const { return Low + Unit * L[0][FMath::Clamp(J - Y0, 0, S - 1) * S + FMath::Clamp(I - X0, 0, S - 1)]; }

	/** At (X, Y) on the face's grid (cell (i, j)'s middle at (i, j)), level Lv. */
	double SampleLevel(double X, double Y, int32 Lv) const
	{
		if (Lv == 0)
		{
			// (A Catmull-Rom cubic through the nodes about it, so the land is smooth where its 100 m triangles would show as
			// facets, yet keeps its valleys' floors and its ridges where the water left them: the water ran over the jittered
			// nodes; drawn, each stands at its cell's middle, at most 40 m off.)
			const int32 Iu = FMath::FloorToInt32(X), Jv = FMath::FloorToInt32(Y);
			const double Fx = X - Iu, Fy = Y - Jv;
			auto Basis = [](double T, double Out[4])
			{
				const double T2 = T * T, T3 = T2 * T;
				Out[0] = 0.5 * (-T3 + 2.0 * T2 - T); Out[1] = 0.5 * (3.0 * T3 - 5.0 * T2 + 2.0); Out[2] = 0.5 * (-3.0 * T3 + 4.0 * T2 + T); Out[3] = 0.5 * (T3 - T2);
			};
			double Bx[4], By[4];
			Basis(Fx, Bx); Basis(Fy, By);
			double Sum = 0.0;
			for (int32 b = 0; b < 4; ++b)
			{
				double Row = 0.0;
				for (int32 a = 0; a < 4; ++a) { Row += Bx[a] * At0(Iu - 1 + a, Jv - 1 + b); }
				Sum += By[b] * Row;
			}
			// (Never under the land as drawn without it, as a cubic would dip where the land turns sharply up from a valley's
			// floor.)
			return FMath::Max(Sum, Low);
		}
		// (A coarser level: its blocks' averages, each at its block's middle, eased between.)
		const int32 Bk = 1 << Lv, Sk = SL[Lv];
		const double Fx = (X - X0 - (Bk - 1) * 0.5) / Bk, Fy = (Y - Y0 - (Bk - 1) * 0.5) / Bk;
		const int32 I0 = FMath::Clamp(FMath::FloorToInt32(Fx), 0, Sk - 2), J0 = FMath::Clamp(FMath::FloorToInt32(Fy), 0, Sk - 2);
		const double Ax = FMath::Clamp(Fx - I0, 0.0, 1.0), Ay = FMath::Clamp(Fy - J0, 0.0, 1.0);
		const TArray<uint16>& A = L[Lv];
		return Low + Unit * FMath::Lerp(FMath::Lerp((double)A[J0 * Sk + I0], (double)A[J0 * Sk + I0 + 1], Ax), FMath::Lerp((double)A[(J0 + 1) * Sk + I0], (double)A[(J0 + 1) * Sk + I0 + 1], Ax), Ay);
	}

	/** Each coarser level from the one before, two by two. */
	void MakeLevels()
	{
		for (int32 Lv = 1; Lv < Levels; ++Lv)
		{
			const int32 Sp = SL[Lv - 1], Sk = (Sp + 1) / 2;
			SL[Lv] = Sk;
			L[Lv].SetNumUninitialized(Sk * Sk);
			for (int32 j = 0; j < Sk; ++j)
			{
				for (int32 i = 0; i < Sk; ++i)
				{
					double Sum = 0.0; int32 Nn = 0;
					for (int32 b = 0; b < 2; ++b) { for (int32 a = 0; a < 2; ++a) { const int32 Ii = 2 * i + a, Jj = 2 * j + b; if (Ii < Sp && Jj < Sp) { Sum += L[Lv - 1][Jj * Sp + Ii]; ++Nn; } } }
					L[Lv][j * Sk + i] = (uint16)FMath::RoundToInt32(Sum / FMath::Max(Nn, 1));
				}
			}
			if (G[0].Num() == 0) { continue; }
			G[Lv].SetNumUninitialized(Sk * Sk);
			for (int32 k = 0; k < Sk * Sk; ++k)
			{
				const int32 I0 = 2 * (k % Sk), J0 = 2 * (k / Sk), I1 = FMath::Min(I0 + 1, Sp - 1), J1 = FMath::Min(J0 + 1, Sp - 1);
				G[Lv][k] = (uint8)((G[Lv - 1][J0 * Sp + I0] + G[Lv - 1][J0 * Sp + I1] + G[Lv - 1][J1 * Sp + I0] + G[Lv - 1][J1 * Sp + I1] + 2) / 4);
			}
		}
	}
	/** How much of the land at (X, Y) is ground, not water, 0..1, between the cells of the level nearest Level. */
	double Ground(double X, double Y, double Level) const
	{
		const int32 Lv = FMath::Clamp(FMath::RoundToInt32(Level), 0, Levels - 1);
		if (G[Lv].Num() == 0) { return 1.0; }
		const int32 Bk = 1 << Lv, Sk = SL[Lv];
		const double Fx = (X - X0 - (Bk - 1) * 0.5) / Bk, Fy = (Y - Y0 - (Bk - 1) * 0.5) / Bk;
		const int32 I0 = FMath::Clamp(FMath::FloorToInt32(Fx), 0, Sk - 2), J0 = FMath::Clamp(FMath::FloorToInt32(Fy), 0, Sk - 2);
		const double Ax = FMath::Clamp(Fx - I0, 0.0, 1.0), Ay = FMath::Clamp(Fy - J0, 0.0, 1.0);
		const uint8* A = &G[Lv][J0 * Sk + I0];
		return FMath::Lerp(FMath::Lerp((double)A[0], (double)A[1], Ax), FMath::Lerp((double)A[Sk], (double)A[Sk + 1], Ax), Ay) / 255.0;
	}

	double Sample(double X, double Y, double Level) const
	{
		const int32 Lv = FMath::Clamp(FMath::FloorToInt32(Level), 0, Levels - 1);
		const double F = Level - Lv;
		const double V = SampleLevel(X, Y, Lv);
		return F > 1.0e-6 && Lv + 1 < Levels ? FMath::Lerp(V, SampleLevel(X, Y, Lv + 1), F) : V;
	}
};

struct FLandDetailTiles::FSlot
{
	TSharedPtr<FTile, ESPMode::ThreadSafe> Tile;
	FEventRef Done{ EEventMode::ManualReset };
	std::atomic<bool> bReady{ false };
	/** The pool task making it, where one was asked to (set before the slot is put out): what waits for it waits on the
	 *  task, which takes it on itself if it has not started, so a pool thread never waits on a task queued behind it. */
	UE::Tasks::FTask Task;
	/** When it was last read (the CPU's cycles), written at most every hundredth of a second, so the threads reading it
	 *  together do not fight over it. */
	std::atomic<uint64> LastUse{ 0 };
};

namespace
{
	FORCEINLINE void Touch(FLandDetailTiles::FSlot& S)
	{
		static const uint64 Every = (uint64)(0.01 / FPlatformTime::GetSecondsPerCycle64());
		const uint64 Now = FPlatformTime::Cycles64();
		if (Now - S.LastUse.load(std::memory_order_relaxed) > Every) { S.LastUse.store(Now, std::memory_order_relaxed); }
	}
}

SlonkLand::FNoDetailTiles::FNoDetailTiles() { ++GNoDetailTiles; }
SlonkLand::FNoDetailTiles::~FNoDetailTiles() { --GNoDetailTiles; }
int32 SlonkLand::NumWaitingForDetailTiles() { return GThreadsWaiting.load(); }
SlonkLand::FWaitForDetailTiles::FWaitForDetailTiles() { ++GWaitForDetailTiles; }
SlonkLand::FWaitForDetailTiles::~FWaitForDetailTiles() { --GWaitForDetailTiles; }
SlonkLand::FDrawnDetailTiles::FDrawnDetailTiles() : Held(GNoDetailTiles) { GNoDetailTiles = 0; ++GWaitForDetailTiles; }
SlonkLand::FDrawnDetailTiles::~FDrawnDetailTiles() { GNoDetailTiles = Held; --GWaitForDetailTiles; }
SlonkLand::FReadyDetailTiles::FReadyDetailTiles() { ++GReadyDetailTiles; }
SlonkLand::FReadyDetailTiles::~FReadyDetailTiles() { --GReadyDetailTiles; }

FLandDetailTiles::FLandDetailTiles(const FPlanetTerrainParams& InWorld, int32 ChunkSteps, EKind InKind, int32 InGrid, const TSharedPtr<const FLandValleys, ESPMode::ThreadSafe>& Shared)
	: World(InWorld), Kind(InKind == EKind::Shaped && CanShape(InWorld) ? EKind::Shaped : EKind::Detail), Grid(InGrid), Cell(CellCm * (double)(1 << (2 * InGrid)))
{
	World.Detail.Reset();
	World.bSmallValleys = false;
	NodeU = (Cell / FMath::Max(World.RadiusCm, 1.0)) / (UE_DOUBLE_PI * 0.25);
	// The bounds between two of its terrain's levels: the widest cells of depth d are Widest0 / 2^d, its samples ask for 2 of
	// them (1.41 and up, when each chunk asked by its own) and the next level's for 1; the gap taken is the one whose middle (1.19 of them) is nearest an Earth's.
	{
		const double Widest0 = FMath::Max(World.RadiusCm, 1.0) * UE_DOUBLE_PI * 0.5 / FMath::Max(ChunkSteps, 1);
		WidestAskCm = 2.0 * Widest0;
		const double Depth = FMath::RoundToDouble(FMath::Log2(Widest0 * 1.19 / GapNearCm));
		const double Widest = Widest0 / FMath::Pow(2.0, Depth);
		FullUnder = Widest * FullUnderGap * Out();
		NoneOver = Widest * NoneOverGap * Out();
	}
	for (int32 F = 0; F < 6; ++F)
	{
		// (CubeDir(F, 1, 0) is the middle plus the U way, over the root of two.)
		FaceC[F] = SlonkTerrain::CubeDir(F, 0.0, 0.0);
		FaceU[F] = SlonkTerrain::CubeDir(F, 1.0, 0.0) * UE_DOUBLE_SQRT_2 - FaceC[F];
		FaceV[F] = SlonkTerrain::CubeDir(F, 0.0, 1.0) * UE_DOUBLE_SQRT_2 - FaceC[F];
	}
	Serial = GDetailSerial.fetch_add(1);
	if (Kind == EKind::Shaped)
	{
		Grounds = MakeUnique<FLandGrounds>(World, Cell, Shared);
		if (Grid + 1 < Grids) { Coarser = MakeShareable(new FLandDetailTiles(InWorld, ChunkSteps, Kind, Grid + 1, Grounds->GetValleys())); }
	}
}

FLandDetailTiles::~FLandDetailTiles() = default;

bool FLandDetailTiles::CanShape(const FPlanetTerrainParams& InWorld)
{
	if (!InWorld.Land.IsValid() || !InWorld.Land->HasWater()) { return false; }
	// (On cells under 1.8 km, a world of less than some 1,200 km's radius, the main valleys lie as close as the coarsest grid's own
	// cells: it is all valley floor, and one tile of it asks for more valleys than are kept.)
	const double ModelCm = InWorld.RadiusCm * UE_DOUBLE_PI / (2.0 * FMath::Max(InWorld.Land->N, 1));
	return ModelCm >= 1.8e5 && ModelCm <= 3.2e6;
}

bool FLandDetailTiles::IsFor(const FPlanetTerrainParams& InWorld) const
{
	FPlanetTerrainParams W = InWorld;
	W.Detail.Reset();
	W.bSmallValleys = false;
	return W == World;
}

int32 FLandDetailTiles::NumTiles() const { FReadScopeLock R(Lock); return Slots.Num(); }
int32 FLandDetailTiles::NumMade() const { return Made.load(); }
double FLandDetailTiles::MadeSeconds() const { return MadeMicros.load() * 1.0e-6; }

void FLandDetailTiles::TileOf(const FVector& Dir, int32& OutFace, int32& OutTX, int32& OutTY) const
{
	double U = 0.0, V = 0.0;
	OutFace = 0;
	SlonkTerrain::FaceUV(Dir, OutFace, U, V);
	OutTX = FMath::FloorToInt32(((U + 1.0) / NodeU - 0.5) / Core);
	OutTY = FMath::FloorToInt32(((V + 1.0) / NodeU - 0.5) / Core);
}

TSharedPtr<FLandDetailTiles::FTile, ESPMode::ThreadSafe> FLandDetailTiles::MakeShaped(int32 Face, int32 TX, int32 TY) const
{
	const double T0 = FPlatformTime::Seconds();
	// (Its core, and the band its neighbours blend over, a node to spare: they meet there alike, but by a face's edge.)
	const int32 Sc = Core + 2 * Band + 4;
	TSharedPtr<FTile, ESPMode::ThreadSafe> T = MakeShared<FTile, ESPMode::ThreadSafe>();
	T->Face = Face; T->S = Sc; T->X0 = TX * Core - Band - 2; T->Y0 = TY * Core - Band - 2; T->Salt = (uint32)Face + 1;
	TArray<float> H;
	TArray<uint8> Shaped;
	int32 Num;
	{
		TRACE_CPUPROFILER_EVENT_SCOPE(Slonk_TerrainShape);
		Num = Grounds->Shape(Face, T->X0, T->Y0, Sc, H, Shaped);
	}
	const double T1 = FPlatformTime::Seconds();
	ShapeMicros.fetch_add((int64)((T1 - T0) * 1.e6));
	float Lo = H[0], Hi = H[0];
	for (const float V : H) { Lo = FMath::Min(Lo, V); Hi = FMath::Max(Hi, V); }
	static_assert(SlonkAlpine::FlowSteps + 2 < Band);
	if (Grid == 0 && Hi > 4.e4f && World.bRained && World.SnowlineCm > 0. && !World.bAirless && !World.bLava &&
		World.Solvent == static_cast<uint8>(ESolvent::Water) && World.Moisture > 0.12)
	{
		TRACE_CPUPROFILER_EVENT_SCOPE(Slonk_TerrainSnow);
		TArray<float> Snow;
		Snow.SetNumZeroed(Sc * Sc);
		bool bSnow = false;
		for (int32 K = 0; K < H.Num(); ++K)
		{
			if (!Shaped[K] || H[K] <= 40000.f) { continue; }
			const FVector D = SlonkTerrain::CubeDir(Face, (T->X0 + K % Sc + 0.5) * NodeU - 1., (T->Y0 + K / Sc + 0.5) * NodeU - 1.);
			Snow[K] = (float)FMath::SmoothStep(-6000., 18000., H[K] - SlonkTerrain::SnowlineCm(World, D));
			bSnow |= Snow[K] > 0.f;
		}
		if (bSnow) { SlonkAlpine::RouteSnow(Sc, H, Shaped, MoveTemp(Snow), T->SnowSupply); }
		SnowMicros.fetch_add((int64)((FPlatformTime::Seconds() - T1) * 1.e6));
	}
	T->Low = Lo; T->Unit = FMath::Max(((double)Hi - (double)Lo) / 65535.0, 1.0e-6);
	T->L[0].SetNumUninitialized(Sc * Sc); T->SL[0] = Sc;
	for (int32 k = 0; k < Sc * Sc; ++k) { T->L[0][k] = (uint16)FMath::Clamp(FMath::RoundToInt32(((double)H[k] - T->Low) / T->Unit), 0, 65535); }
	T->G[0].SetNumUninitialized(Sc * Sc);
	for (int32 k = 0; k < Sc * Sc; ++k) { T->G[0][k] = Shaped[k] ? 255 : 0; }
	T->MakeLevels();
	const int32 Count = Made.fetch_add(1) + 1;
	MadeMicros.fetch_add((int64)((FPlatformTime::Seconds() - T0) * 1.0e6));
	if (Count % 8 == 1)
	{
		// Worker wall times overlap, including any waits on shared work.
		UE_LOG(LogTemp, Log, TEXT("Land work %.0fm tiles=%d prefetch=%d shape=%.3fs snow=%.3fs queued=%.3fs waited=%.3fs"),
			Cell / 100., Count, Speculative.load(), ShapeMicros.load() * 1.e-6, SnowMicros.load() * 1.e-6,
			QueueMicros.load() * 1.e-6, WaitMicros.load() * 1.e-6);
		UE_LOG(LogTemp, Log, TEXT("Land shaped, cells of %.0f m: tile %d (%d, %d) of %d valleys' grounds in %.2f s; %d tiles so far, in %.1f s all told, of %d grounds, in %.1f s"),
			Cell / 100.0, Face, TX, TY, Num, FPlatformTime::Seconds() - T0, Count, MadeSeconds(), Grounds->NumMade(), Grounds->MadeSeconds());
	}
	return T;
}

TSharedPtr<FLandDetailTiles::FTile, ESPMode::ThreadSafe> FLandDetailTiles::Make(int32 Face, int32 TX, int32 TY) const
{
	if (Kind == EKind::Shaped) { return MakeShaped(Face, TX, TY); }
	const double T0 = FPlatformTime::Seconds();
	const int32 S = Core + 2 * Margin;
	const int32 X0 = TX * Core - Margin, Y0 = TY * Core - Margin;
	FLandDetailIn In;
	In.S = S; In.CellCm = CellCm;
	In.Base.SetNumUninitialized(S * S); In.Rough.SetNumUninitialized(S * S); In.Held.SetNumUninitialized(S * S); In.Uplift.SetNumUninitialized(S * S);
	// (The land as drawn without its small valleys at each node's cell, whether it is held (the sea, a lake, a model
	// river's floodplain), and a roughness of a metre or so for the water to start on.)
	const double R = World.RadiusCm;
	ParallelFor(S, [&](int32 j)
	{
		for (int32 i = 0; i < S; ++i)
		{
			const int32 k = j * S + i;
			const FVector D = SlonkTerrain::CubeDir(Face, -1.0 + (X0 + i + 0.5) * NodeU, -1.0 + (Y0 + j + 0.5) * NodeU);
			const FPlanetTerrainSample Sm = SlonkTerrain::SampleStructure(World, D, 2.0e4);
			const bool bHeld = Sm.bWater || Sm.HeightCm <= 0.0 || Sm.Held > 0.5f;
			double Rn = 0.0, Amp = 1.0, Lam = 3.0e5, Norm = 0.0;
			for (int32 o = 0; o < 5; ++o) { Rn += Amp * SlonkTerrain::Noise3(D * (R / Lam) + FVector(2.1 * o, 6.3, 3.7 * o) + World.Seed * 3.1); Norm += Amp; Amp *= 0.55; Lam *= 0.5; }
			In.Base[k] = (float)Sm.HeightCm;
			In.Held[k] = bHeld ? 1 : 0;
			In.Rough[k] = bHeld ? 0.f : (float)(150.0 * FMath::Clamp(0.5 + Rn / Norm, 0.0, 1.0));
			In.Uplift[k] = bHeld ? 0.f : 1000.f;
		}
	});
	const double T1 = FPlatformTime::Seconds();
	// (The water's work: on the jittered graph, to the land it would leave at last, streams over a square kilometre kept
	// to the base.)
	In.Cut = 0.8; In.Creep = 0.1; In.ChannelArea = 1.0; In.AreaPower = 0.5;
	In.Graph = 0.8; In.X0 = X0; In.Y0 = Y0; In.Salt = (uint32)Face + 1;
	In.NodeU = NodeU;
	In.HoldArea = 1.0e6 / FMath::Square(CellCm / 100.0);
	In.Steady = 10; In.SteadyCreep = 0; In.bOverBase = true;
	TArray<float> Hout;
	SlonkLand::ErodeDetail(In, Hout);
	// (Eased down to nothing over the 600 m nearest the held land (a floodplain, a lake, the sea), so the hills between
	// the small valleys come down to the water gently rather than standing over its edge, where the land the model wore
	// already rises: each cell's distance to the nearest held one, by two sweeps from cell to cell, each step as long as
	// the ground has it.)
	{
		TArray<float> Far;
		Far.SetNumUninitialized(S * S);
		for (int32 k = 0; k < S * S; ++k) { Far[k] = In.Held[k] ? 0.f : 1.0e6f; }
		TArray<double> Su, Tv;
		Su.SetNumUninitialized(S); Tv.SetNumUninitialized(S);
		for (int32 i = 0; i < S; ++i) { Su[i] = FMath::Tan((-1.0 + (X0 + i + 0.5) * NodeU) * UE_DOUBLE_PI * 0.25); Tv[i] = FMath::Tan((-1.0 + (Y0 + i + 0.5) * NodeU) * UE_DOUBLE_PI * 0.25); }
		auto Sweep = [&](int32 i, int32 j, int32 Way)
		{
			// (Way 1: from those before it along both; -1: from those after it.)
			const SlonkTerrain::FFaceStep Ground(Su[i], Tv[j]);
			const auto Relax = [&](int32 Di, int32 Dj)
			{
				const int32 Ii = i + Di, Jj = j + Dj;
				if (Ii < 0 || Jj < 0 || Ii >= S || Jj >= S) { return; }
				float& Mine = Far[j * S + i];
				Mine = FMath::Min(Mine, Far[Jj * S + Ii] + (float)Ground.Length(Di, Dj));
			};
			Relax(-Way, 0); Relax(0, -Way); Relax(-Way, -Way); Relax(Way, -Way);
		};
		for (int32 j = 0; j < S; ++j) { for (int32 i = 0; i < S; ++i) { Sweep(i, j, 1); } }
		for (int32 j = S - 1; j >= 0; --j) { for (int32 i = S - 1; i >= 0; --i) { Sweep(i, j, -1); } }
		const float Taper = (float)(6.0e4 / CellCm);
		for (int32 k = 0; k < S * S; ++k) { Hout[k] = In.Base[k] + (Hout[k] - In.Base[k]) * FMath::SmoothStep(0.f, Taper, Far[k]); }
	}
	// (Kept over the core and the band about it, a node to spare.)
	TSharedPtr<FTile, ESPMode::ThreadSafe> T = MakeShared<FTile, ESPMode::ThreadSafe>();
	const int32 C0 = Margin - Band - 2, Sc = Core + 2 * Band + 4;
	T->Face = Face; T->S = Sc; T->X0 = X0 + C0; T->Y0 = Y0 + C0; T->Salt = In.Salt;
	T->L[0].SetNumUninitialized(Sc * Sc); T->SL[0] = Sc;
	for (int32 j = 0; j < Sc; ++j)
	{
		for (int32 i = 0; i < Sc; ++i)
		{
			const int32 k = (j + C0) * S + i + C0;
			T->L[0][j * Sc + i] = FTile::Quantize((Hout[k] - In.Base[k]) / DetailScaleCm);
		}
	}
	T->MakeLevels();
	const int32 Count = Made.fetch_add(1) + 1;
	MadeMicros.fetch_add((int64)((FPlatformTime::Seconds() - T0) * 1.0e6));
	if (Count % 8 == 1) { UE_LOG(LogTemp, Log, TEXT("Land detail: tile %d (%d, %d) made in %.2f s (its land read in %.2f s); %d made so far, in %.1f s all told"), Face, TX, TY, FPlatformTime::Seconds() - T0, T1 - T0, Count, MadeSeconds()); }
	return T;
}

TSharedPtr<FLandDetailTiles::FTile, ESPMode::ThreadSafe> FLandDetailTiles::Find(int32 Face, int32 TX, int32 TY, bool bMay) const
{
	const uint64 Key = DetailKey(Face, TX, TY);
	for (FDetailRecent& Rc : GDetailRecent)
	{
		if (Rc.Serial != Serial || Rc.Key != Key) { continue; }
		if (const TSharedPtr<FSlot, ESPMode::ThreadSafe> Held = Rc.Slot.Pin())
		{
			Touch(*Held);
			return Held->Tile;
		}
	}
	TSharedPtr<FSlot, ESPMode::ThreadSafe> Slot;
	{
		FReadScopeLock Rd(Lock);
		if (const TSharedPtr<FSlot, ESPMode::ThreadSafe>* Found = Slots.Find(Key)) { Slot = *Found; }
	}
	auto Keep = [&](const TSharedPtr<FTile, ESPMode::ThreadSafe>& T)
	{
		Touch(*Slot);
		FDetailRecent& Rc = GDetailRecent[GDetailRecentNext];
		GDetailRecentNext = (GDetailRecentNext + 1) % 4;
		Rc.Serial = Serial; Rc.Key = Key; Rc.Slot = Slot;
		return T;
	};
	if (Slot.IsValid() && Slot->bReady.load()) { return Keep(Slot->Tile); }
	if (!bMay) { return nullptr; }
	const bool bGame = IsInGameThread() && GWaitForDetailTiles == 0;
	if (!Slot.IsValid())
	{
		// (Not yet asked for: this thread takes it on, or, on the game thread, a pool thread does.)
		bool bMine = false;
		{
			FWriteScopeLock Wr(Lock);
			if (const TSharedPtr<FSlot, ESPMode::ThreadSafe>* Found = Slots.Find(Key)) { Slot = *Found; }
			else
			{
				Slot = MakeShared<FSlot, ESPMode::ThreadSafe>();
				if (bGame)
				{
					TSharedRef<const FLandDetailTiles, ESPMode::ThreadSafe> Self = AsShared();
					const TSharedPtr<FSlot, ESPMode::ThreadSafe> Asked = Slot;
					Slot->Task = UE::Tasks::Launch(TEXT("SlonkLandDetailTile"), [Self, Asked, Face, TX, TY]() { Self->Fill(Asked, Face, TX, TY); }, UE::Tasks::ETaskPriority::BackgroundNormal);
				}
				Slots.Add(Key, Slot);
				bMine = true;
			}
		}
		if (bMine)
		{
			if (bGame) { return nullptr; }
			Fill(Slot, Face, TX, TY);
			return Keep(Slot->Tile);
		}
	}
	if (bGame) { return nullptr; }
	// (Another is making it: wait for it. A pool task asked to make it is waited on as a task, so this thread takes it on
	// itself if it has not started; a thread making it on its own is already at it.)
	const double WaitStart = FPlatformTime::Seconds();
	GThreadsWaiting.fetch_add(1);
	if (Slot->Task.IsValid()) { Slot->Task.Wait(); }
	Slot->Done->Wait();
	GThreadsWaiting.fetch_sub(1);
	WaitMicros.fetch_add((int64)((FPlatformTime::Seconds() - WaitStart) * 1.e6));
	return Keep(Slot->Tile);
}

void FLandDetailTiles::Fill(const TSharedPtr<FSlot, ESPMode::ThreadSafe>& Slot, int32 Face, int32 TX, int32 TY) const
{
	Slot->Tile = Make(Face, TX, TY);
	Touch(*Slot);
	Slot->bReady.store(true);
	Slot->Done->Trigger();
	// (Past MaxTiles, the least lately used made ones let go.)
	FWriteScopeLock Wr(Lock);
	const int32 Keep = Grid == 0 ? FMath::Max(CVarLandMaxDetailTiles.GetValueOnAnyThread(), 16) : 128;
	while (Slots.Num() > Keep)
	{
		uint64 Oldest = TNumericLimits<uint64>::Max(), OldKey = 0;
		for (const TPair<uint64, TSharedPtr<FSlot, ESPMode::ThreadSafe>>& It : Slots)
		{
			if (It.Value->bReady.load() && It.Value->LastUse.load() < Oldest) { Oldest = It.Value->LastUse.load(); OldKey = It.Key; }
		}
		if (Oldest == TNumericLimits<uint64>::Max()) { break; }
		Slots.Remove(OldKey);
	}
}

void FLandDetailTiles::Prefetch(const FVector& Dir, double RadiusCm, int32 MaxInFlight, const FVector& ViewForward) const
{
	if (Prefetching.load() >= MaxInFlight || RadiusCm <= 0.0) { return; }
	// (The tiles a grid half a tile apart over the disc about it falls in, nearest first.)
	const FVector Up = Dir.GetSafeNormal();
	const FVector E1 = FVector::CrossProduct(FMath::Abs(Up.Z) < 0.99 ? FVector::ZAxisVector : FVector::XAxisVector, Up).GetSafeNormal(), E2 = FVector::CrossProduct(Up, E1);
	const FVector Forward = FVector::VectorPlaneProject(ViewForward, Up);
	const double Step = 0.5 * Core * Cell, R = FMath::Max(World.RadiusCm, 1.0);
	const int32 Nr = FMath::CeilToInt32(RadiusCm / Step);
	struct FWant { uint64 Key; int32 Face, TX, TY; double D; };
	TArray<FWant, TInlineAllocator<128>> Want;
	for (int32 j = -Nr; j <= Nr; ++j)
	{
		for (int32 i = -Nr; i <= Nr; ++i)
		{
			const double D = FMath::Sqrt((double)(i * i + j * j)) * Step;
			if (D > RadiusCm + Step) { continue; }
			int32 F = 0, Tx = 0, Ty = 0;
			const FVector Offset = E1 * (i * Step) + E2 * (j * Step);
			TileOf((Up + Offset / R).GetSafeNormal(), F, Tx, Ty);
			const double Score = SlonkTerrainBudget::TileScore(D * D, FVector::DotProduct(Offset, Forward));
			const uint64 Key = DetailKey(F, Tx, Ty);
			// A tile can span several probes. The first probe is often
			// on its far edge, even for the tile under the camera.
			if (FWant* Existing = Want.FindByPredicate([Key](const FWant& W) { return W.Key == Key; }))
			{
				Existing->D = FMath::Min(Existing->D, Score);
			}
			else { Want.Add({ Key, F, Tx, Ty, Score }); }
		}
	}
	Want.Sort([](const FWant& A, const FWant& B) { return A.D < B.D; });
	TSharedRef<const FLandDetailTiles, ESPMode::ThreadSafe> Self = AsShared();
	for (const FWant& W : Want)
	{
		if (Prefetching.load() >= MaxInFlight) { break; }
		TSharedPtr<FSlot, ESPMode::ThreadSafe> Slot;
		{
			FReadScopeLock Rd(Lock);
			if (Slots.Contains(W.Key)) { continue; }
		}
		{
			FWriteScopeLock Wr(Lock);
			if (Slots.Contains(W.Key)) { continue; }
			Slot = MakeShared<FSlot, ESPMode::ThreadSafe>();
			Prefetching.fetch_add(1);
			Slot->Task = UE::Tasks::Launch(TEXT("SlonkLandDetailPrefetch"), [Self, Slot, W, Start = FPlatformTime::Seconds()]()
			{
				Self->QueueMicros.fetch_add((int64)((FPlatformTime::Seconds() - Start) * 1.e6));
				Self->Speculative.fetch_add(1);
				Self->Fill(Slot, W.Face, W.TX, W.TY);
				Self->Prefetching.fetch_sub(1);
			}, UE::Tasks::ETaskPriority::BackgroundNormal);
			Slots.Add(W.Key, Slot);
		}
	}
}

double FLandDetailTiles::FaceAt(int32 Face, double U, double V, double Level, bool bMay, double& OutCover, double& OutGround, double* OutSupply) const
{
	// (On the face's grid of cells; each tile in full over its core, shading into its neighbour's over the band about
	// their edge.)
	const double X = (U + 1.0) / NodeU - 0.5, Y = (V + 1.0) / NodeU - 0.5;
	struct FW { int32 T; double W; };
	auto Spread = [](double Xc, FW Out[2])
	{
		const int32 T = FMath::FloorToInt32(Xc / Core);
		const double F = Xc - (double)T * Core;
		if (F < Band) { const double S = FMath::SmoothStep(0.0, 1.0, (F + Band) / (2.0 * Band)); Out[0] = { T - 1, 1.0 - S }; Out[1] = { T, S }; }
		else if (F > Core - Band) { const double S = FMath::SmoothStep(0.0, 1.0, (F - Core + Band) / (2.0 * Band)); Out[0] = { T, 1.0 - S }; Out[1] = { T + 1, S }; }
		else { Out[0] = { T, 1.0 }; Out[1] = { T + 1, 0.0 }; }
	};
	FW Wx[2], Wy[2];
	Spread(X, Wx); Spread(Y, Wy);
	double Sum = 0.0;
	OutCover = OutGround = 0.0;
	for (const FW& A : Wx)
	{
		for (const FW& B : Wy)
		{
			const double W = A.W * B.W;
			if (W <= 0.0) { continue; }
			const TSharedPtr<FTile, ESPMode::ThreadSafe> T = Find(Face, A.T, B.T, bMay);
			if (!T.IsValid()) { continue; }
			Sum += W * T->Sample(X, Y, Level);
			if (OutSupply) { *OutSupply += W * T->SupplyAt(X, Y); }
			OutCover += W;
			if (Kind == EKind::Shaped) { OutGround += W * T->Ground(X, Y, Level); }
		}
	}
	return Sum;
}

double FLandDetailTiles::At(const FVector& Dir, double MinWavelengthCm, double& OutCover, double& OutGround, double AboutCm, double* OutSupply) const
{
	OutCover = OutGround = 0.0;
	if (OutSupply) { *OutSupply = 0.; }
	const bool bByLevel = CVarLandTileLevels.GetValueOnAnyThread() != 0;
	const double Keep = 1.0 - FMath::SmoothStep(bByLevel || Kind == EKind::Shaped ? FullUnder : OldFullUnderCm, bByLevel || Kind == EKind::Shaped ? NoneOver : OldNoneOverCm, MinWavelengthCm);
	if (Keep <= 0.0) { return 0.0; }
	// (A search over a wide country reads none, made or not, so what it finds does not hang on which happen to be made.)
	if (GNoDetailTiles > 0) { return 0.0; }
	// (Under a FReadyDetailTiles, only those already made.)
	const bool bMay = GReadyDetailTiles == 0;
	// (As fine as the sample asks: the cells themselves at 200 m and under, then their averages over 2, 4, 8 and 16.)
	// (Shaped: as fine as the level that asks, whose chunks all ask for two of its widest cells. What asks by some cells of its own,
	// from seven tenths to the whole of those, reads the same: two chunks side by side, when each asked by its own, read the land
	// smoothed a little differently, up to 26 m apart along the edge they share.)
	double Asked = MinWavelengthCm;
	if (Kind == EKind::Shaped && MinWavelengthCm > 0.0) { Asked = WidestAskCm / FMath::Pow(2.0, FMath::FloorToDouble(FMath::Log2(WidestAskCm / MinWavelengthCm) + 0.25)); }
	const double Asks = FMath::Max(Asked / (2.0 * Cell), AboutCm / Cell);
	const double Level = Asks <= 1.0 ? 0.0 : FMath::Clamp(FMath::Log2(Asks), 0.0, (double)(Levels - 1));
	int32 F0 = 0;
	double U0 = 0.0, V0 = 0.0;
	if (!SlonkTerrain::FaceUV(Dir, F0, U0, V0)) { return 0.0; }
	const double BandU = Band * NodeU;
	if (1.0 - FMath::Max(FMath::Abs(U0), FMath::Abs(V0)) >= BandU)
	{
		double Cv = 0.0, Gd = 0.0;
		const double V = FaceAt(F0, U0, V0, Level, bMay, Cv, Gd, OutSupply);
		if (OutSupply) { *OutSupply *= Keep; }
		OutCover = Keep * Cv;
		OutGround = Keep * Gd;
		return Keep * V;
	}
	// (By a face's edge: each face it lies on or near read on its own grid, shading from one to the other over the band.)
	double Sum = 0.0, Cv = 0.0, Gd = 0.0, Wt = 0.0;
	for (int32 F = 0; F < 6; ++F)
	{
		const double Xc = FVector::DotProduct(Dir, FaceC[F]);
		if (Xc <= 1.0e-6) { continue; }
		const double U = FMath::Atan(FVector::DotProduct(Dir, FaceU[F]) / Xc) * 4.0 / UE_DOUBLE_PI;
		const double V = FMath::Atan(FVector::DotProduct(Dir, FaceV[F]) / Xc) * 4.0 / UE_DOUBLE_PI;
		const double W = FMath::SmoothStep(-BandU, BandU, 1.0 - FMath::Max(FMath::Abs(U), FMath::Abs(V)));
		if (W <= 0.0) { continue; }
		double C = 0.0, G = 0.0;
		double Supply = 0.;
		Sum += W * FaceAt(F, U, V, Level, bMay, C, G, OutSupply ? &Supply : nullptr);
		if (OutSupply) { *OutSupply += W * Supply; }
		Cv += W * C;
		Gd += W * G;
		Wt += W;
	}
	if (Wt <= 0.0) { return 0.0; }
	OutCover = Keep * Cv / Wt;
	OutGround = Keep * Gd / Wt;
	if (OutSupply) { *OutSupply *= Keep / Wt; }
	return Keep * Sum / Wt;
}

double FLandDetailTiles::HeightAt(const FVector& Dir, double MinWavelengthCm, double& OutCover, double& OutGround, double AboutCm, double* OutSupply) const
{
	double Sum = At(Dir, MinWavelengthCm, OutCover, OutGround, AboutCm, OutSupply);
	// (What this grid does not give, too coarsely asked or not made yet, the next coarser's.)
	if (OutCover < 0.9999 && Coarser.IsValid())
	{
		double Cv = 0.0, Gd = 0.0;
		const double H = Coarser->HeightAt(Dir, MinWavelengthCm, Cv, Gd, AboutCm), Rest = (1.0 - OutCover) * Cv;
		Sum += Rest * H; OutGround += Rest * Gd; OutCover += Rest;
	}
	if (OutCover <= 1.0e-6) { OutCover = OutGround = 0.0; return 0.0; }
	OutGround /= OutCover;
	return Sum / OutCover;
}

double FLandDetailTiles::MadeShare(const FVector& Dir, double MinWavelengthCm) const
{
	if (Kind != EKind::Shaped) { return 1.0; }
	for (const FLandDetailTiles* T = this; T; T = T->Coarser.Get())
	{
		const double Keep = 1.0 - FMath::SmoothStep(T->FullUnder, T->NoneOver, MinWavelengthCm);
		if (Keep <= 1.0e-3) { continue; }
		SlonkLand::FReadyDetailTiles Ready;
		double Cover = 0.0;
		T->At(Dir, MinWavelengthCm, Cover);
		return FMath::Min(Cover / Keep, 1.0);
	}
	return 1.0;
}

void FLandDetailTiles::PrefetchAbout(const FVector& Dir, double AltitudeCm, int32 MaxInFlight, const FVector& ViewForward) const
{
	// The budget covers the entire stack. Giving it to every grid in
	// turn could queue twelve concurrent erosion solves on descent.
	// Count work already running on distant grids even when the camera
	// moves out of range. Chunks can still request missing tiles directly.
	int32 Free = MaxInFlight;
	for (const FLandDetailTiles* T = this; T; T = T->GetCoarser())
	{
		Free -= T->Prefetching.load();
	}
	for (const FLandDetailTiles* T = this; T; T = T->GetCoarser())
	{
		if (Free > 0 && AltitudeCm < 1.0e7 * T->Out())
		{
			const int32 Before = T->Prefetching.load();
			T->Prefetch(Dir, SlonkTerrainBudget::AheadRadiusCm(T->Out(), AltitudeCm, MaxInFlight), Before + Free, ViewForward);
			Free -= FMath::Max(0, T->Prefetching.load() - Before);
		}
		if (T->Grounds.IsValid()) { T->Grounds->Rest(); }
	}
}

FLandDetailTiles::FTileView FLandDetailTiles::MakeTileForCheck(int32 Face, int32 TX, int32 TY) const
{
	const double T0 = FPlatformTime::Seconds();
	const TSharedPtr<FTile, ESPMode::ThreadSafe> T = Make(Face, TX, TY);
	FTileView V;
	V.S = T->S; V.X0 = T->X0; V.Y0 = T->Y0;
	V.Detail.SetNumUninitialized(T->L[0].Num());
	for (int32 k = 0; k < T->L[0].Num(); ++k) { V.Detail[k] = (float)(T->Low + T->Unit * T->L[0][k]); }
	V.Lo = 1.0e30f; V.Hi = -1.0e30f;
	for (const float D : V.Detail) { V.Lo = FMath::Min(V.Lo, D); V.Hi = FMath::Max(V.Hi, D); }
	V.Seconds = FPlatformTime::Seconds() - T0;
	return V;
}
