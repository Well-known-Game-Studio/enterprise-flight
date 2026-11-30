// Slonk - what water and ice do to a world's land over a long time, worked on its stored land model (LandModel.h).
//
// Each pass: the rain gathers down the land, each cell draining to its steepest neighbour over the land with its
// hollows filled (a priority flood from the sea: a hollow fills to where it spills, and that is a lake); a channel cuts
// toward the cell it drains to as fast as its flow, its rock and the world's solvent allow (the stream power law, done
// implicitly from the sea up, so a big river grades its whole valley in a few passes and a hillside's rill hardly
// moves); glaciers above the snowline cut deeper and wider; and the slopes creep, and slump where they stand steeper
// than their rock rests. The sea floor holds: it is every river's base. What is left is the land's change (the model's
// Delta), the water gathered at each cell (Flow) and the lakes (Lake).

#include "LandModel.h"
#include "WorldGenome.h"
#include "Async/ParallelFor.h"

namespace
{
	const int32 EroDI[8] = { 1, -1, 0, 0, 1, 1, -1, -1 };
	const int32 EroDJ[8] = { 0, 0, 1, -1, 1, -1, 1, -1 };

	/** A cell's neighbour k (0..7: the four sides, then the corners), across a face's edge where it runs off. */
	int32 EroNeighbour(const FLandModel& M, int32 C, int32 K)
	{
		const int32 N = M.N, NN = N * N;
		const int32 F = C / NN, R = C % NN, J = R / N, I = R % N;
		const int32 I2 = I + EroDI[K], J2 = J + EroDJ[K];
		if (I2 >= 0 && I2 < N && J2 >= 0 && J2 < N) { return C + EroDI[K] + EroDJ[K] * N; }
		return M.CellOff(F, I2, J2);
	}

	struct FEroItem
	{
		float H; int32 C;
		/** (A min-heap by height, ties by cell, so the flood is the same every time.) */
		bool operator<(const FEroItem& O) const { return H < O.H || (H == O.H && C < O.C); }
	};

	/**
	 * The land with its hollows filled (Barnes's priority flood with a tilt): from the sea (or, on a world without one,
	 * its lowest cell) inward, each cell no lower than the one it was reached from plus a hair, so every cell drains. The
	 * order the cells were reached in, lowest first, is the order the rivers are cut in.
	 */
	void EroFlood(const FLandModel& M, const TArray<float>& H, const TArray<uint8>& Sea, TArray<float>& Filled, TArray<int32>& Order)
	{
		const int32 NC = H.Num();
		Filled.SetNumUninitialized(NC);
		Order.Reset(NC);
		TArray<uint8> Seen;
		Seen.SetNumZeroed(NC);
		TArray<FEroItem> Heap;
		Heap.Reserve(NC / 8);
		int32 Lowest = 0;
		for (int32 C = 0; C < NC; ++C)
		{
			if (H[C] < H[Lowest]) { Lowest = C; }
			if (Sea[C]) { Filled[C] = H[C]; Seen[C] = 1; Heap.HeapPush(FEroItem{ H[C], C }); }
		}
		if (Heap.Num() == 0) { Filled[Lowest] = H[Lowest]; Seen[Lowest] = 1; Heap.HeapPush(FEroItem{ H[Lowest], Lowest }); }
		while (Heap.Num() > 0)
		{
			FEroItem It;
			Heap.HeapPop(It, EAllowShrinking::No);
			Order.Add(It.C);
			for (int32 K = 0; K < 8; ++K)
			{
				const int32 Nb = EroNeighbour(M, It.C, K);
				if (Seen[Nb]) { continue; }
				Seen[Nb] = 1;
				// (A centimetre's tilt a cell, so a filled hollow's surface drains to its spill point.)
				Filled[Nb] = FMath::Max(H[Nb], It.H + 0.01f);
				Heap.HeapPush(FEroItem{ Filled[Nb], Nb });
			}
		}
	}
}

float SlonkLand::SolventStrength(const FPlanetTerrainParams& P, ERock Rock)
{
	if (P.bAirless) { return 0.f; }
	switch ((ESolvent)P.Solvent)
	{
	case ESolvent::Water: return 1.f;
	case ESolvent::Ammonia: return Rock == ERock::Ice ? 1.f : 0.7f;
	case ESolvent::Methane: return Rock == ERock::Ice ? 0.9f : 0.4f;
	case ESolvent::Acid: return 1.f + 0.5f * Traits(Rock).Solubility;
	default: return 0.f;
	}
}

void SlonkLand::Erode(FLandModel& M, const FPlanetTerrainParams& P, const FErosionSettings& Set)
{
	const int32 N = M.N, NN = N * N, NC = 6 * NN;
	if (!M.IsValid() || M.Ground0.Num() != NC) { return; }
	M.Flow.SetNumZeroed(NC);
	M.Lake.SetNumZeroed(NC);
	const double CellM = P.RadiusCm / 100.0 * UE_DOUBLE_PI / (2.0 * N);
	const double CellCm = CellM * 100.0;
	// What each cell starts as (m), whether it is sea, how much rain it gathers, how readily it wears, the slope its rock
	// rests at, and whether ice lies on it.
	TArray<float> H, Rain, K, Repose;
	TArray<uint8> Sea, Glacier;
	H.SetNumUninitialized(NC); Rain.SetNumUninitialized(NC); K.SetNumUninitialized(NC); Repose.SetNumUninitialized(NC);
	Sea.SetNumZeroed(NC); Glacier.SetNumZeroed(NC);
	const bool bSnow = P.SnowlineCm > 0.0 && !P.bAirless && P.Solvent <= (uint8)ESolvent::Methane;
	ParallelFor(6 * N, [&](int32 Row)
	{
		const int32 F = Row / N, J = Row % N;
		for (int32 I = 0; I < N; ++I)
		{
			const int32 C = M.Index(F, I, J);
			const FVector D = M.CellDir(F, I, J);
			const FPlanetTerrainSample S = SlonkTerrain::SampleStructure(P, D, CellCm);
			H[C] = M.Ground0[C] * 0.01f;
			Sea[C] = M.Ground0[C] < 0.f ? 1 : 0;
			// Rain by the field's own moisture (its wet margins and dry interiors), a little everywhere.
			Rain[C] = 0.15f + FMath::Clamp(S.Wet, 0.f, 1.f);
			const ERock Rk = (ERock)M.Rock[C];
			const FRockTraits& T = SlonkLand::Traits(Rk);
			K[C] = Set.Rate * (1.15f - T.Hardness) * SlonkLand::SolventStrength(P, Rk);
			Repose[C] = FMath::Tan(FMath::DegreesToRadians(T.ReposeDeg));
			// Ice above the snowline cuts deeper than its rivers would, and wider.
			if (bSnow && !Sea[C] && SlonkTerrain::TemperatureN(P, D, FMath::Max((double)M.Ground0[C], 0.0)) < 0.0)
			{
				Glacier[C] = 1;
				K[C] = FMath::Max(K[C], Set.Rate * 0.6f) * 1.5f;
			}
		}
	}, EParallelForFlags::BackgroundPriority);
	bool bWears = false;
	for (int32 C = 0; C < NC && !bWears; ++C) { bWears = K[C] > 0.f && !Sea[C]; }
	const float Floor = (float)(Set.MaxCut * P.ReliefCm * 0.01);
	TArray<float> Filled, Q, Next;
	TArray<int32> Order, Rec;
	TArray<uint8> RecDiag;
	Q.SetNumUninitialized(NC); Rec.SetNumUninitialized(NC); Next.SetNumUninitialized(NC); RecDiag.SetNumZeroed(NC);
	const float Diag = FMath::Sqrt(2.f);
	const int32 Passes = bWears ? FMath::Max(Set.Passes, 1) : 1;
	for (int32 Pass = 0; Pass < Passes; ++Pass)
	{
		// The water's way: over the land with its hollows filled, each cell to its steepest lower neighbour.
		EroFlood(M, H, Sea, Filled, Order);
		ParallelFor(NC, [&](int32 C)
		{
			Rec[C] = C;
			RecDiag[C] = 0;
			if (Sea[C]) { return; }
			float Best = 0.f;
			for (int32 Kk = 0; Kk < 8; ++Kk)
			{
				const int32 Nb = EroNeighbour(M, C, Kk);
				const float Drop = (Filled[C] - Filled[Nb]) / (Kk < 4 ? 1.f : Diag);
				if (Drop > Best) { Best = Drop; Rec[C] = Nb; RecDiag[C] = Kk >= 4 ? 1 : 0; }
			}
		}, EParallelForFlags::BackgroundPriority);
		// The water gathered: each cell's rain, passed down from the highest cells to the lowest.
		for (int32 C = 0; C < NC; ++C) { Q[C] = Rain[C]; }
		for (int32 X = Order.Num() - 1; X >= 0; --X)
		{
			const int32 C = Order[X];
			if (Rec[C] != C) { Q[Rec[C]] += Q[C]; }
		}
		if (!bWears) { break; }
		// Channels cut from the sea up: each toward the cell it drains to, by its flow (implicit, so it never cuts below it).
		for (int32 X = 0; X < Order.Num(); ++X)
		{
			const int32 C = Order[X], R = Rec[C];
			if (Sea[C] || R == C || K[C] <= 0.f) { continue; }
			// (Under a lake nothing cuts: the lake's water stands still over it.)
			if (Filled[C] > H[C] + 1.f) { continue; }
			const float Dist = RecDiag[C] ? Diag : 1.f;
			// (A channel starts only where enough water gathers, a few cells' rain: a ridge's own cell drains little and
			// keeps its height, so the valleys are cut and the ranges stand, rather than all of it lowered alike.)
			const float Fc = K[C] * FMath::Sqrt(Q[C]) / Dist * FMath::SmoothStep(Set.ChannelStart * 0.5f, Set.ChannelStart * 2.f, Q[C]);
			const float Hn = (H[C] + Fc * H[R]) / (1.f + Fc);
			H[C] = FMath::Max(FMath::Min(H[C], Hn), M.Ground0[C] * 0.01f - Floor);
		}
		// The slopes: creep toward their neighbours' mean, and slump where steeper than their rock rests (a glacier's
		// valley creeps three times as fast, its floor widening).
		ParallelFor(NC, [&](int32 C)
		{
			Next[C] = H[C];
			if (Sea[C]) { return; }
			float Mean = 0.f, Slump = 0.f;
			for (int32 Kk = 0; Kk < 4; ++Kk)
			{
				const int32 Nb = EroNeighbour(M, C, Kk);
				Mean += H[Nb] * 0.25f;
				const float Over = (H[C] - H[Nb]) - Repose[C] * (float)CellM;
				if (Over > 0.f) { Slump -= 0.2f * Over; }
				const float Under = (H[Nb] - H[C]) - Repose[Nb] * (float)CellM;
				if (Under > 0.f) { Slump += 0.2f * Under; }
			}
			const float Cr = Set.Creep * (Glacier[C] ? 3.f : 1.f) * (K[C] > 0.f ? 1.f : 0.f);
			Next[C] = FMath::Max(H[C] + Cr * (Mean - H[C]) + Slump, M.Ground0[C] * 0.01f - Floor);
		}, EParallelForFlags::BackgroundPriority);
		Swap(H, Next);
	}
	// The water's way over the land as the wear left it (the last pass's flood was made before its own cutting, which
	// would read every cut as a lake): its hollows' lakes and its rivers' flow.
	if (bWears)
	{
		EroFlood(M, H, Sea, Filled, Order);
		ParallelFor(NC, [&](int32 C)
		{
			Rec[C] = C;
			if (Sea[C]) { return; }
			float Best = 0.f;
			for (int32 Kk = 0; Kk < 8; ++Kk)
			{
				const int32 Nb = EroNeighbour(M, C, Kk);
				const float Drop = (Filled[C] - Filled[Nb]) / (Kk < 4 ? 1.f : Diag);
				if (Drop > Best) { Best = Drop; Rec[C] = Nb; }
			}
		}, EParallelForFlags::BackgroundPriority);
		for (int32 C = 0; C < NC; ++C) { Q[C] = Rain[C]; }
		for (int32 X = Order.Num() - 1; X >= 0; --X)
		{
			const int32 C = Order[X];
			if (Rec[C] != C) { Q[Rec[C]] += Q[C]; }
		}
	}
	M.bAnyDelta = false;
	for (int32 C = 0; C < NC; ++C)
	{
		const float D = Sea[C] ? 0.f : H[C] * 100.f - M.Ground0[C];
		M.Delta[C] = D;
		M.bAnyDelta |= FMath::Abs(D) > 1.f;
		M.Flow[C] = Q[C];
		M.Lake[C] = Sea[C] ? 0.f : FMath::Max(Filled[C] - H[C], 0.f) * 100.f;
	}
}
