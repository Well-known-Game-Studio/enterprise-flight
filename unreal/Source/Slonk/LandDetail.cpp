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

FVector2D SlonkLand::DetailNode(int32 I, int32 J, double Graph)
{
	if (Graph <= 0.0) { return FVector2D(I, J); }
	const uint32 H = DetailHash(I, J, 0x51A7u);
	return FVector2D(I + Graph * ((H & 0xFFFF) / 65535.0 - 0.5), J + Graph * ((H >> 16) / 65535.0 - 0.5));
}

bool SlonkLand::DetailDiagonalUp(int32 I, int32 J, double Graph)
{
	// (The square whose lowest corner is (I, J): true where it is split from (I, J) to (I + 1, J + 1).)
	const double A = FVector2D::DistSquared(DetailNode(I, J, Graph), DetailNode(I + 1, J + 1, Graph));
	const double B = FVector2D::DistSquared(DetailNode(I + 1, J, Graph), DetailNode(I, J + 1, Graph));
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
	{
		TArray<uint8> Up;
		Up.SetNumUninitialized(NN);
		for (int32 k = 0; k < NN; ++k) { Up[k] = bGraph ? (SlonkLand::DetailDiagonalUp(k % S, k / S, In.Graph) ? 1 : 0) : 1; }
		for (int32 k = 0; k < NN; ++k)
		{
			const int32 I = k % S, J = k / S;
			const FVector2D Pk = SlonkLand::DetailNode(I, J, In.Graph);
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
				Dist[k * 8 + n] = (float)FVector2D::Distance(Pk, SlonkLand::DetailNode(Ii, Jj, In.Graph));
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
		// keep to one way); the filled land falls strictly toward the outlets, so the ways never loop, and the cells taken
		// low to high by it come each after the one it drains to.)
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
			Stack.Sort([&Fill](int32 A, int32 B) { return Fill[A] < Fill[B] || (Fill[A] == Fill[B] && A < B); });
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
				H[k] = H[R] + In.Uplift[k] / FMath::Max(In.Cut, 1.0e-9) * Far / FMath::Pow(Area[k], In.AreaPower);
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
			}
			Swap(H, Next);
		}
	}
	for (int32 k = 0; k < NN; ++k) { OutHeight[k] = (float)H[k]; }
}
