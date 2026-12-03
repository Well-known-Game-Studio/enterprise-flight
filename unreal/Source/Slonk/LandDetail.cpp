// Slonk - the land eroded finer than the land model's cells, a tile at a time (LandDetail.h).
//
// Each pass: the water finds its way out of the tile from every cell (a priority flood from where it may leave: a
// model river's floodplain, a lake, the sea or the tile's edge; each cell drains to the cell it was reached from, so a
// hollow drains over its lowest lip rather than holding the water); it gathers down those ways (each cell's area the
// cells that drain through it); each cell cuts toward the one it drains to as its area allows (the stream power law,
// done implicitly from the outlets up, so it is steady at any pace: a hollow's floor keeps no lower than its lip); and
// the hillsides creep, rounding the ridges. Where the land is held, nothing moves.

#include "LandDetail.h"

namespace
{
	constexpr int32 DetailDI[8] = { 1, -1, 0, 0, 1, 1, -1, -1 };
	constexpr int32 DetailDJ[8] = { 0, 0, 1, -1, 1, -1, 1, -1 };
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
	for (int32 Pass = 0; Pass < In.Passes; ++Pass)
	{
		if (bUplift) { for (int32 k = 0; k < NN; ++k) { if (!In.Held[k] && !IsEdge(k)) { H[k] += In.Uplift[k]; } } }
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
				const int32 Ii = I + DetailDI[n], Jj = J + DetailDJ[n];
				if (Ii < 0 || Jj < 0 || Ii >= S || Jj >= S) { continue; }
				const int32 Nk = Jj * S + Ii;
				if (Seen[Nk]) { continue; }
				Seen[Nk] = 1;
				Rec[Nk] = It.K;
				Fill[Nk] = FMath::Max(H[Nk], Fill[It.K] + 1.0e-3);
				Heap.HeapPush(FQ{ Fill[Nk], Nk }, Less);
			}
		}
		// (Where a cell has lower neighbours, its way down the steepest of them, each one's fall weighted at random by up
		// to 1 + Jitter afresh each pass, so over the passes the water does not keep to the grid's eight ways; the order
		// the cells are taken in, by the flood's level and then their own height, low to high.)
		if (In.Jitter > 0.0)
		{
			for (int32 k = 0; k < NN; ++k)
			{
				if (In.Held[k] || IsEdge(k)) { continue; }
				const int32 I = k % S, J = k / S;
				double Best = 0.0;
				int32 Br = -1;
				for (int32 n = 0; n < 8; ++n)
				{
					const int32 Nk = (J + DetailDJ[n]) * S + I + DetailDI[n];
					const double Drop = (H[k] - H[Nk]) / (n < 4 ? 1.0 : UE_DOUBLE_SQRT_2);
					if (Drop <= 0.0) { continue; }
					const uint32 Hs = (uint32)(k * 2654435761u) ^ (uint32)(Pass * 40503u + n * 2246822519u);
					const double W = Drop * (1.0 + In.Jitter * ((Hs >> 8) & 0xFFFF) / 65535.0);
					if (W > Best) { Best = W; Br = Nk; }
				}
				if (Br >= 0) { Rec[k] = Br; }
			}
			Stack.Sort([&Fill, &H](int32 A, int32 B) { return Fill[A] < Fill[B] || (Fill[A] == Fill[B] && (H[A] < H[B] || (H[A] == H[B] && A < B))); });
		}
		// (The area each drains, in cells: from the last reached, the highest, down.)
		for (int32 k = 0; k < NN; ++k) { Area[k] = 1.0; }
		for (int32 s = Stack.Num() - 1; s >= 0; --s) { const int32 k = Stack[s]; if (Rec[k] >= 0) { Area[Rec[k]] += Area[k]; } }
		// (The cut, implicitly from the outlets up: each cell toward the one it drains to, never under it.)
		for (const int32 k : Stack)
		{
			const int32 R = Rec[k];
			if (R < 0 || In.Held[k]) { continue; }
			if (H[k] <= H[R] || Area[k] < In.ChannelArea) { continue; }
			const bool bDiag = (k % S != R % S) && (k / S != R / S);
			const double F = In.Cut * FMath::Pow(Area[k], In.AreaPower) / (bDiag ? UE_DOUBLE_SQRT_2 : 1.0);
			H[k] = FMath::Max((H[k] + F * H[R]) / (1.0 + F), H[R]);
			if (bFloor) { H[k] = FMath::Max(H[k], FMath::Min((double)In.Floor[k], HPrev(k))); }
		}
		// (The creep: each cell toward the mean of its four sides, but where held and on the edge.)
		for (int32 k = 0; k < NN; ++k)
		{
			if (In.Held[k] || IsEdge(k)) { Next[k] = H[k]; continue; }
			const double Lap = H[k - 1] + H[k + 1] + H[k - S] + H[k + S] - 4.0 * H[k];
			Next[k] = H[k] + In.Creep * Lap;
		}
		Swap(H, Next);
	}
	for (int32 k = 0; k < NN; ++k) { OutHeight[k] = (float)H[k]; }
}
