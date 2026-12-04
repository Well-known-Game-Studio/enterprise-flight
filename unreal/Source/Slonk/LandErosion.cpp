// Slonk - what water and ice do to a world's land over a long time, worked on its stored land model (LandModel.h).
//
// Each pass: the rain gathers down the land, each cell draining to its steepest neighbour over the land with its
// hollows filled (a priority flood from the coast: a hollow fills to where it spills, and that is a lake); a channel
// cuts toward the cell it drains to as fast as its flow, its rock and the world's solvent allow (the stream power law,
// done implicitly from the sea up, so a big river grades its whole valley in a few passes and a hillside's rill hardly
// moves), down to the sea's surface at its mouth and no lower; glaciers above the snowline cut deeper and wider; and
// the slopes creep, filling the hollows and softening the banks. (At the model's cells, tens of km across, no slope
// stands steeper than any rock rests: talus and slumps are the field's refinement's, finer.) The sea floor holds: it is
// every river's base, and the sea's surface every river's mouth. What is left is the land's change (the model's Delta),
// the water gathered at each cell (Flow) and the lakes (Lake).
//
// (The worlds' worn models are kept on the disk under their fingerprint: any change to what this makes must raise
// LandCacheVersion in LandCache.cpp, or the models kept are read back as they were.)

#include "LandModel.h"
#include "WorldGenome.h"
#include "Async/ParallelFor.h"

namespace
{
	const int32* const EroDI = FLandModel::NbDI;
	const int32* const EroDJ = FLandModel::NbDJ;

	/** A cell's eight neighbours (the four sides, then the corners), across a face's edge where they run off it. */
	void EroNeighbours(const FLandModel& M, int32 C, int32 Out[8])
	{
		const int32 N = M.N, NN = N * N;
		const int32 F = C / NN, R = C - F * NN, J = R / N, I = R - J * N;
		if (I > 0 && I < N - 1 && J > 0 && J < N - 1)
		{
			for (int32 K = 0; K < 8; ++K) { Out[K] = C + EroDI[K] + EroDJ[K] * N; }
			return;
		}
		for (int32 K = 0; K < 8; ++K)
		{
			const int32 I2 = I + EroDI[K], J2 = J + EroDJ[K];
			Out[K] = I2 >= 0 && I2 < N && J2 >= 0 && J2 < N ? C + EroDI[K] + EroDJ[K] * N : M.CellOff(F, I2, J2);
		}
	}

	struct FEroItem
	{
		float H; int32 C;
		/** (A min-heap by height, ties by cell, so the flood is the same every time.) */
		bool operator<(const FEroItem& O) const { return H < O.H || (H == O.H && C < O.C); }
	};

	/**
	 * The land with its hollows filled (Barnes's priority flood with a tilt): from the coast's sea cells (Seeds; or, on a
	 * world without a sea, its lowest cell) inward, each cell no lower than the one it was reached from plus a hair, so
	 * every cell drains. The order the land's cells were reached in, lowest first, is the order the rivers are cut in.
	 * (The open sea's cells, none of them beside the land, are left as they are and out of the order: no river reaches
	 * them.)
	 */
	void EroFlood(const FLandModel& M, const TArray<float>& H, const TArray<uint8>& Sea, const TArray<int32>& Seeds, TArray<float>& Filled, TArray<int32>& Order)
	{
		const int32 NC = H.Num();
		Filled.SetNumUninitialized(NC);
		Order.Reset(NC);
		TArray<uint8> Seen;
		Seen.SetNumZeroed(NC);
		TArray<FEroItem> Heap;
		Heap.Reserve(Seeds.Num() + 4096);
		for (int32 C = 0; C < NC; ++C) { if (Sea[C]) { Filled[C] = H[C]; Seen[C] = 1; } }
		for (const int32 S : Seeds) { Heap.HeapPush(FEroItem{ H[S], S }); }
		if (Heap.Num() == 0)
		{
			int32 Lowest = 0;
			for (int32 C = 1; C < NC; ++C) { if (H[C] < H[Lowest]) { Lowest = C; } }
			Filled[Lowest] = H[Lowest]; Seen[Lowest] = 1;
			Heap.HeapPush(FEroItem{ H[Lowest], Lowest });
		}
		int32 Nb[8];
		while (Heap.Num() > 0)
		{
			FEroItem It;
			Heap.HeapPop(It, EAllowShrinking::No);
			Order.Add(It.C);
			EroNeighbours(M, It.C, Nb);
			for (int32 K = 0; K < 8; ++K)
			{
				if (Seen[Nb[K]]) { continue; }
				Seen[Nb[K]] = 1;
				// (A centimetre's tilt a cell, so a filled hollow's surface drains to its spill point.)
				Filled[Nb[K]] = FMath::Max(H[Nb[K]], It.H + 0.01f);
				Heap.HeapPush(FEroItem{ Filled[Nb[K]], Nb[K] });
			}
		}
	}

	/** Each land cell's receiver (the steepest drop over the filled land; itself where none) and which neighbour it is (0..7,
	 *  255 for none), and the water gathered at each cell: its rain, passed down from the highest cells to the lowest. */
	void EroDrain(const FLandModel& M, const TArray<uint8>& Sea, const TArray<float>& Filled, const TArray<int32>& Order, const TArray<float>& Rain,
		TArray<int32>& Rec, TArray<uint8>& RecK, TArray<float>& Q)
	{
		const int32 NC = Sea.Num();
		const float Diag = FMath::Sqrt(2.f);
		ParallelFor(NC, [&](int32 C)
		{
			Rec[C] = C;
			RecK[C] = 255;
			if (Sea[C]) { return; }
			int32 Nb[8];
			EroNeighbours(M, C, Nb);
			float Best = 0.f;
			for (int32 K = 0; K < 8; ++K)
			{
				const float Drop = (Filled[C] - Filled[Nb[K]]) / (K < 4 ? 1.f : Diag);
				if (Drop > Best) { Best = Drop; Rec[C] = Nb[K]; RecK[C] = (uint8)K; }
			}
		}, EParallelForFlags::BackgroundPriority);
		for (int32 C = 0; C < NC; ++C) { Q[C] = Rain[C]; }
		for (int32 X = Order.Num() - 1; X >= 0; --X)
		{
			const int32 C = Order[X];
			if (Rec[C] != C) { Q[Rec[C]] += Q[C]; }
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

bool SlonkLand::Wears(const FPlanetTerrainParams& P)
{
	// (A solvent that wears any rock wears every one; glaciers need one that falls as snow, which wears too.)
	return SolventStrength(P, ERock::Granite) > 0.f;
}

void SlonkLand::Erode(FLandModel& M, const FPlanetTerrainParams& P, const FErosionSettings& Set)
{
	const int32 N = M.N, NN = N * N, NC = 6 * NN;
	if (!M.IsValid() || M.Ground0.Num() != NC) { return; }
	M.Flow.Reset();
	M.Down.Reset();
	M.Surface.Reset();
	M.WaterNear.Reset();
	M.Lake.Reset();
	M.RiverKnots.Reset();
	M.RiverFalls.Reset();
	M.RiverBends.Reset();
	M.MouthCells.Reset();
	M.MouthRecords.Reset();
	M.MouthOutlets.Reset();
	M.MouthShapes.Reset();
	M.DeltaShapes.Reset();
	M.DeltaFields.Reset();
	M.MouthFields.Reset();
	M.MouthFrames.Reset();
	M.MouthTrunkT.Reset();
	M.MouthChannelBoxes.Reset();
	M.MouthNearCell.Reset();
	M.MouthNearIndex.Reset();
	M.RiverBits.Reset();
	M.RiverRank.Reset();
	M.NumRiverCells = 0;
	if (!Wears(P))
	{
		// A world nothing wears (airless, dry, or with seas of molten rock): as it was, with no rivers and no lakes.
		FMemory::Memzero(M.Delta.GetData(), NC * sizeof(float));
		M.UpdateMips();
		return;
	}
	const double CellM = P.RadiusCm / 100.0 * UE_DOUBLE_PI / (2.0 * N);
	const double CellCm = CellM * 100.0;
	const bool bWet = M.Wet.Num() == NC;
	// What each cell starts as (m), whether it is sea, how much rain it gathers, how readily it wears, the lowest it
	// may be worn, and whether ice lies on it.
	TArray<float> H, Rain, K, Low;
	TArray<uint8> Sea, Glacier;
	H.SetNumUninitialized(NC); Rain.SetNumUninitialized(NC); K.SetNumUninitialized(NC); Low.SetNumUninitialized(NC);
	Sea.SetNumZeroed(NC); Glacier.SetNumZeroed(NC);
	const bool bSnow = P.SnowlineCm > 0.0 && P.Solvent <= (uint8)ESolvent::Methane;
	const float Floor = (float)(Set.MaxCut * P.ReliefCm * 0.01);
	// (The field as the model was built from it: without the small valleys and the ranges' gullies.)
	FPlanetTerrainParams Pf = P;
	Pf.bSmallValleys = false;
	ParallelFor(6 * N, [&](int32 Row)
	{
		const int32 F = Row / N, J = Row % N;
		for (int32 I = 0; I < N; ++I)
		{
			const int32 C = M.Index(F, I, J);
			const FVector D = M.CellDir(F, I, J);
			const float G = M.Ground0[C] * 0.01f;
			H[C] = G;
			Sea[C] = M.Ground0[C] < 0.f ? 1 : 0;
			// Rain by the field's own moisture (its wet margins and dry interiors), a little everywhere.
			const float Wet = bWet ? M.Wet[C] : SlonkTerrain::SampleStructure(Pf, D, CellCm).Wet;
			Rain[C] = 0.15f + FMath::Clamp(Wet, 0.f, 1.f);
			const ERock Rk = (ERock)M.Rock[C];
			K[C] = Set.Rate * (1.15f - SlonkLand::Traits(Rk).Hardness) * SlonkLand::SolventStrength(P, Rk);
			// Worn no lower than its share of the world's relief under where the field put it, nor below the sea's
			// surface where it stood above it: a river's mouth meets the sea at its level, not its floor.
			Low[C] = FMath::Max(G - Floor, FMath::Min(G, 0.5f));
			// Ice above the snowline cuts deeper than its rivers would, and wider.
			if (bSnow && !Sea[C] && SlonkTerrain::TemperatureN(P, D, FMath::Max((double)M.Ground0[C], 0.0)) < 0.0)
			{
				Glacier[C] = 1;
				K[C] = FMath::Max(K[C], Set.Rate * 0.6f) * 1.5f;
			}
		}
	}, EParallelForFlags::BackgroundPriority);
	// The flood starts from the coast: the sea's cells beside the land (its open water's are never reached).
	TArray<int32> Seeds;
	for (int32 C = 0; C < NC; ++C)
	{
		if (!Sea[C]) { continue; }
		int32 Nb[8];
		EroNeighbours(M, C, Nb);
		for (int32 Kk = 0; Kk < 8; ++Kk) { if (!Sea[Nb[Kk]]) { Seeds.Add(C); break; } }
	}
	// Where a river drains into the sea, it is graded to the sea's surface; elsewhere to the land it drains to.
	auto BaseOf = [&](int32 R) { return Sea[R] ? FMath::Max(H[R], 0.f) : H[R]; };
	TArray<float> Filled, Q, Next;
	TArray<int32> Order, Rec;
	TArray<uint8> RecDiag;
	Q.SetNumUninitialized(NC); Rec.SetNumUninitialized(NC); Next.SetNumUninitialized(NC); RecDiag.SetNumZeroed(NC);
	const float Diag = FMath::Sqrt(2.f);
	for (int32 Pass = 0; Pass < FMath::Max(Set.Passes, 1); ++Pass)
	{
		// The water's way: over the land with its hollows filled, each cell to its steepest lower neighbour.
		EroFlood(M, H, Sea, Seeds, Filled, Order);
		EroDrain(M, Sea, Filled, Order, Rain, Rec, RecDiag, Q);
		// Channels cut from the sea up: each toward the cell it drains to, by its flow (implicit, so it never cuts below it).
		for (int32 X = 0; X < Order.Num(); ++X)
		{
			const int32 C = Order[X], R = Rec[C];
			if (Sea[C] || R == C || K[C] <= 0.f) { continue; }
			// (Under a lake nothing cuts: the lake's water stands still over it.)
			if (Filled[C] > H[C] + 1.f) { continue; }
			const float Dist = RecDiag[C] >= 4 && RecDiag[C] < 8 ? Diag : 1.f;
			// (A channel starts only where enough water gathers, a few cells' rain: a ridge's own cell drains little and
			// keeps its height, so the valleys are cut and the ranges stand, rather than all of it lowered alike.)
			const float Fc = K[C] * FMath::Sqrt(Q[C]) / Dist * FMath::SmoothStep(Set.ChannelStart * 0.5f, Set.ChannelStart * 2.f, Q[C]);
			const float Hn = (H[C] + Fc * BaseOf(R)) / (1.f + Fc);
			H[C] = FMath::Max(FMath::Min(H[C], Hn), Low[C]);
		}
		// The slopes creep toward their neighbours' mean (the sea's as its surface), filling the hollows and softening
		// the banks; a glacier's valley three times as fast, its floor widening.
		ParallelFor(NC, [&](int32 C)
		{
			Next[C] = H[C];
			if (Sea[C] || K[C] <= 0.f) { return; }
			int32 Nb[8];
			EroNeighbours(M, C, Nb);
			float Mean = 0.f;
			for (int32 Kk = 0; Kk < 4; ++Kk) { Mean += BaseOf(Nb[Kk]) * 0.25f; }
			const float Cr = Set.Creep * (Glacier[C] ? 3.f : 1.f);
			Next[C] = FMath::Max(H[C] + Cr * (Mean - H[C]), Low[C]);
		}, EParallelForFlags::BackgroundPriority);
		Swap(H, Next);
	}
	// The water's way over the land as the wear left it (the last pass's flood was made before its own cutting, which
	// would read every cut as a lake): its hollows' lakes and its rivers' flow.
	EroFlood(M, H, Sea, Seeds, Filled, Order);
	EroDrain(M, Sea, Filled, Order, Rain, Rec, RecDiag, Q);
	M.Flow.SetNumUninitialized(NC);
	M.Lake.SetNumUninitialized(NC);
	M.Down.SetNumUninitialized(NC);
	M.Surface.SetNumUninitialized(NC);
	for (int32 C = 0; C < NC; ++C)
	{
		const float D = Sea[C] ? 0.f : H[C] * 100.f - M.Ground0[C];
		M.Delta[C] = FMath::Abs(D) > 1.f ? D : 0.f;
	}
	// Where its water goes, how much gathers, how deep it stands, and the level it stands at: the filled land's (a lake's
	// surface over its hollow; where the water's way out is notched below the land, lower than the land).
	auto KeepWater = [&]()
	{
		for (int32 C = 0; C < NC; ++C)
		{
			M.Flow[C] = Q[C];
			M.Lake[C] = Sea[C] ? 0.f : FMath::Max(Filled[C] - H[C], 0.f) * 100.f;
			M.Down[C] = RecDiag[C];
			M.Surface[C] = Sea[C] ? 0.f : FMath::Max(Filled[C], 0.f) * 100.f;
		}
		// (Kept to the steps a model is stored in, so a world's land is the same made or read back from the disk.)
		SlonkLand::Quantize(M);
	};
	KeepWater();
	M.UpdateMips();
	M.UpdateWater();
	// Its lakes let down to the lips of the land finer than its cells (LakeSills): the water flooded again over the land
	// with each lake's way out notched down to its lip, and again, until none stands over its lip, or none can come down
	// further, or eight times. Then each one's shore on that land (LakeShores).
	FLandShorePoints ShorePoints;
	if (Set.bLowerLakes)
	{
		TArray<float> Notched = H;
		for (int32 Round = 0; Round < 8; ++Round)
		{
			TArray<float> Notch;
			Notch.Init(TNumericLimits<float>::Max(), NC);
			if (SlonkLand::LakeSills(M, P, Notch, ShorePoints) == 0) { break; }
			bool bDeeper = false;
			for (int32 C = 0; C < NC; ++C) { if (Notch[C] < Notched[C]) { Notched[C] = Notch[C]; bDeeper = true; } }
			if (!bDeeper) { break; }
			EroFlood(M, Notched, Sea, Seeds, Filled, Order);
			EroDrain(M, Sea, Filled, Order, Rain, Rec, RecDiag, Q);
			KeepWater();
			M.UpdateWater();
		}
	}
	SlonkLand::LakeShores(M, P, ShorePoints);
	ShorePoints = FLandShorePoints();
	// Its rivers brought down onto the land they cross (the wear's own arrays let go of first).
	if (Set.bCarveRivers)
	{
		H.Empty(); Rain.Empty(); K.Empty(); Low.Empty(); Sea.Empty(); Glacier.Empty(); Seeds.Empty();
		Filled.Empty(); Q.Empty(); Next.Empty(); Order.Empty(); Rec.Empty(); RecDiag.Empty();
		SlonkLand::CarveRivers(M, P);
	}
}
