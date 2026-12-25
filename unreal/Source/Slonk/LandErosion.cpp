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
	M.RefitPasses = 0; M.RefitUnsettled = 0;
	M.RefitFallsDeepened = M.RefitFallsMoved = M.RefitFallsUnmoved = M.RefitFallsAsTheyWere = M.RefitFallsRampOver = 0;
	M.RiverKnots.Reset();
	M.RiverFalls.Reset();
	M.RiverBends.Reset();
	M.RiverGorges.Reset();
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
	M.BedBits.Reset(); M.BedLevels.Reset(); M.BedRank.Reset();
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
	// (The settings in cells, for cells of this model's size: land goes as their area, and so does how far a slope creeps in
	// a pass, which is a diffusion's.)
	const float Finer = FMath::Square((float)N / FErosionSettings::CellsFor);
	const float ChannelStart = Set.ChannelStart * Finer, Creep = FMath::Min(Set.Creep * Finer, 0.05f);
	// (And a lake's way out, and how a drained lake's bed falls, as its length.)
	const int32 OutletCells = Set.OutletCells * FMath::Max(N / FErosionSettings::CellsFor, 1);
	const float BedFall = Set.BedFall * FErosionSettings::CellsFor / N;
	// (What a lake's surface gives the air at a cell, in the rain's units: a share of the rain's unit everywhere, and up to
	// two units more by how warm it is (its temperature over three tenths of the solvent's liquid range) and how dry (the
	// rain its cell gathers). Read as the land stood when first asked.)
	TArray<float> Evap;
	Evap.Init(-1.f, NC);
	auto EvapOf = [&](int32 C)
	{
		if (Evap[C] < 0.f)
		{
			const int32 Fc = C / NN, Rr = C - Fc * NN;
			const double Warm = FMath::Clamp(SlonkTerrain::TemperatureN(P, M.CellDir(Fc, Rr % N, Rr / N), FMath::Max((double)H[C] * 100.0, 0.0)) / 0.3, 0.0, 1.0);
			// (Where the liquid gathers at the poles, the equator's air takes all that runs together there: no lake stands within some 40
			// degrees of it, whatever its rivers bring, and its basins are dry pans. A world with a share of it, hardly any more than its own.)
			const double Lat = M.CellDir(Fc, Rr % N, Rr / N).Z, Dry = P.PolarSeas > 0.f ? 1.0 + 1000.0 * FMath::Square(FMath::Square((double)P.PolarSeas)) * (1.0 - FMath::SmoothStep(0.55, 0.75, FMath::Abs(Lat))) : 1.0;
			Evap[C] = 0.15f + 2.f * (float)(Warm * Dry) * (1.f - FMath::Clamp(Rain[C] - 0.15f, 0.f, 1.f));
		}
		return Evap[C];
	};
	// (A lake's way out, worn faster: each cell's factor and which are raised this pass; and the lakes as the land first
	// held them, whose beds are laid when the wear is done.)
	TArray<float> Wear;
	TArray<int32> Worn, LakeOf, Stack;
	TArray<uint8> WasLake;
	TArray<float> WasLevel;
	const bool bOutlets = Set.OutletWear > 1.f && OutletCells > 0;
	if (bOutlets) { Wear.Init(1.f, NC); }
	for (int32 Pass = 0; Pass < FMath::Max(Set.Passes, 1); ++Pass)
	{
		// The water's way: over the land with its hollows filled, each cell to its steepest lower neighbour. (Found again
		// every pass: found every fourth, the lakes' ways out wore back a step in four passes rather than in one, and twice as
		// much of the land was left under lakes.)
		EroFlood(M, H, Sea, Seeds, Filled, Order);
		EroDrain(M, Sea, Filled, Order, Rain, Rec, RecDiag, Q);
		auto IsLake = [&](int32 C) { return !Sea[C] && Filled[C] > H[C] + 1.f; };
		if (Pass == 0 && Set.bLakeBeds) { WasLake.SetNumUninitialized(NC); for (int32 C = 0; C < NC; ++C) { WasLake[C] = IsLake(C) ? 1 : 0; } WasLevel = Filled; }
		// Each lake that runs out at all wears its way out faster than a river elsewhere would (OutletWear), the OutletCells
		// cells from its lip on down: its whole river runs over its lip, in floods as well (a lake's outburst can
		// cut in days what its river would in ages), and a rim of the land's bowls gives way. Graded as any river's channel
		// is, from the sea up: its lip comes down as far as the land falls past it, a bowl among a range's ridges, whose way
		// out runs down the range's flank, draining, and a basin whose river leaves over a plain keeping its lake. A lake the
		// air takes more from than what runs into it (a closed basin's) never spills over its lip: nothing wears it.
		if (bOutlets)
		{
			for (const int32 C : Worn) { Wear[C] = 1.f; }
			Worn.Reset();
			LakeOf.Init(-1, NC);
			int32 Lakes = 0;
			for (const int32 C0 : Order)
			{
				if (!IsLake(C0) || LakeOf[C0] >= 0) { continue; }
				const int32 Id = Lakes++;
				LakeOf[C0] = Id;
				Stack.Reset(); Stack.Add(C0);
				float Efull = 0.f, Qout = -1.f;
				int32 Out = -1;
				for (int32 k = 0; k < Stack.Num(); ++k)
				{
					const int32 X = Stack[k];
					Efull += EvapOf(X);
					int32 Nb[8];
					EroNeighbours(M, X, Nb);
					for (int32 Kk = 0; Kk < 8; ++Kk)
					{
						const int32 Y = Nb[Kk];
						if (Sea[Y] || LakeOf[Y] >= 0 || Filled[Y] - H[Y] <= 0.05f || FMath::Abs(Filled[Y] - Filled[X]) > 0.5f) { continue; }
						LakeOf[Y] = Id; Stack.Add(Y);
					}
				}
				// (Its way out: the cell of it that most of its water leaves by, and where that runs.)
				for (const int32 X : Stack) { const int32 R = Rec[X]; if (R != X && LakeOf[R] != Id && Q[X] > Qout) { Qout = Q[X]; Out = R; } }
				if (Out < 0 || (Set.bCloseBasins && Qout < Efull)) { continue; }
				for (int32 Y = Out, n = 0; n < OutletCells && !Sea[Y] && !IsLake(Y); ++n)
				{
					Wear[Y] = Set.OutletWear; Worn.Add(Y);
					if (Rec[Y] == Y) { break; }
					Y = Rec[Y];
				}
			}
		}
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
			const float Fc = K[C] * (bOutlets ? Wear[C] : 1.f) * FMath::Sqrt(Q[C]) / Dist * FMath::SmoothStep(ChannelStart * 0.5f, ChannelStart * 2.f, Q[C]);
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
			const float Cr = Creep * (Glacier[C] ? 3.f : 1.f);
			Next[C] = FMath::Max(H[C] + Cr * (Mean - H[C]), Low[C]);
		}, EParallelForFlags::BackgroundPriority);
		Swap(H, Next);
	}
	// The water's way over the land as the wear left it (the last pass's flood was made before its own cutting, which
	// would read every cut as a lake): its hollows' lakes and its rivers' flow.
	EroFlood(M, H, Sea, Seeds, Filled, Order);
	EroDrain(M, Sea, Filled, Order, Rain, Rec, RecDiag, Q);
	// ---- the beds of the lakes the wear let out: what their rivers brought them while they stood is left, a plain at the
	// level they stood at as they drained, falling gently (BedFall a cell) to where their water ran out, rather than the
	// bowl of the field's land under it. Over the cells that stood a metre and more under a lake when the wear began and
	// stand under none now, raised from where each runs out (its lower land beside it) up across it, never lowered and never
	// over the level its lake stood at then; then the water's way again over them. Kept with the model (Beds), so what
	// draws the land buries its finer hills under them. ----
	M.BedBits.Reset(); M.BedLevels.Reset(); M.BedRank.Reset();
	if (Set.bLakeBeds && WasLake.Num() == NC && WasLevel.Num() == NC)
	{
		TArray<uint8> Bed, Way;
		Bed.SetNumZeroed(NC);
		Way.SetNumZeroed(NC);
		int32 NumBed = 0;
		for (int32 C = 0; C < NC; ++C) { if (WasLake[C] && !Sea[C] && Filled[C] - H[C] <= 1.f) { Bed[C] = 1; ++NumBed; } }
		// (Not where a lake still standing runs out across it, all the way down: its way out kept as the wear left it, the
		// land it crosses no bed, or the plain built up there would stand across its way out and hold it higher.)
		for (int32 C = 0; C < NC; ++C)
		{
			if (Sea[C] || Filled[C] - H[C] <= 1.f) { continue; }
			for (int32 X = Rec[C]; X != C && !Sea[X] && !Way[X]; X = Rec[X])
			{
				Way[X] = 1;
				if (Bed[X]) { Bed[X] = 0; --NumBed; }
				if (Rec[X] == X) { break; }
			}
		}
		if (NumBed > 0)
		{
			// (Each bed cell's ceiling: the level its lake stood at when the wear began.)
			auto Ceil = [&](int32 C) { return FMath::Max(WasLevel[C], H[C]); };
			TArray<FEroItem> Heap;
			TArray<float> Plain, Depth0;
			Plain.Init(TNumericLimits<float>::Max(), NC);
			Depth0.SetNumUninitialized(NC);
			for (int32 C = 0; C < NC; ++C) { Depth0[C] = Filled[C] - H[C]; }
			for (int32 C = 0; C < NC; ++C)
			{
				if (!Bed[C]) { continue; }
				int32 Nb[8];
				EroNeighbours(M, C, Nb);
				for (int32 Kk = 0; Kk < 8; ++Kk)
				{
					const int32 Y = Nb[Kk];
					if (Bed[Y]) { continue; }
					// (A neighbour as low as it too: the wear grades a let-out floor dead level to its worn lip, and the plain
					// rises from there.)
					const float From = Sea[Y] ? 0.f : Filled[Y];
					if (From <= H[C] + 0.01f && From + BedFall < Plain[C]) { Plain[C] = FMath::Min(FMath::Max(From + BedFall, H[C]), Ceil(C)); }
				}
				if (Plain[C] < TNumericLimits<float>::Max()) { Heap.HeapPush(FEroItem{ Plain[C], C }); }
			}
			while (Heap.Num() > 0)
			{
				FEroItem It;
				Heap.HeapPop(It, EAllowShrinking::No);
				if (It.H > Plain[It.C]) { continue; }
				int32 Nb[8];
				EroNeighbours(M, It.C, Nb);
				for (int32 Kk = 0; Kk < 8; ++Kk)
				{
					const int32 Y = Nb[Kk];
					if (!Bed[Y]) { continue; }
					const float V = FMath::Min(FMath::Max(It.H + BedFall * (Kk < 4 ? 1.f : Diag), H[Y]), Ceil(Y));
					if (V < Plain[Y]) { Plain[Y] = V; Heap.HeapPush(FEroItem{ V, Y }); }
				}
			}
			for (int32 C = 0; C < NC; ++C)
			{
				if (!Bed[C]) { continue; }
				if (Plain[C] == TNumericLimits<float>::Max()) { Bed[C] = 0; continue; }
				H[C] = FMath::Max(H[C], Plain[C]);
			}
			EroFlood(M, H, Sea, Seeds, Filled, Order);
			// (And what the plain would hold water in, a river coming into it lower than it or a hollow between beds, filled
			// to its brim as the bed is: the river comes down onto the plain over what it laid, rather than standing in a
			// pond behind it. Not on a lake's way out.)
			for (int32 C = 0; C < NC; ++C)
			{
				if (Sea[C] || Way[C] || Filled[C] - H[C] <= FMath::Max(Depth0[C], 0.f) + 0.05f) { continue; }
				H[C] = Filled[C];
				Bed[C] = 1;
			}
			M.BedBits.SetNumZeroed((NC + 63) / 64);
			for (int32 C = 0; C < NC; ++C)
			{
				if (!Bed[C]) { continue; }
				M.BedBits[C >> 6] |= 1ull << (C & 63);
				M.BedLevels.Add(H[C] * 100.f);
			}
			M.UpdateBeds();
			EroFlood(M, H, Sea, Seeds, Filled, Order);
			EroDrain(M, Sea, Filled, Order, Rain, Rec, RecDiag, Q);
		}
	}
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
	// further (a lake let down lets down those that stood against it, one after another: nearly all come down at once, the
	// last few in some ten rounds). Then each one's shore on that land (LakeShores).
	constexpr int32 LowerRounds = 32;
	FLandShorePoints ShorePoints;
	TArray<float> Notched = H;
	/** Notches each lake's way out that stands over its lip, and whether any notch is deeper; the cells of the closed ones
	 *  over theirs. (Where none can come down further but through where a higher lake spills, through there: that lake runs
	 *  out lower than its own lip, or drains away if the notch is under its floor, neither of which shows as a fault; one
	 *  left over its lip stands behind a rim the land has not.) */
	M.bGorges = Set.bGorges;
	M.bFallPools = Set.bFallPools;
	FLakeSillsWays Ways;
	Ways.bHoldHigher = Set.bHoldHigherLakes;
	M.LakesLetOut = M.LakesHeld = M.ClosedOpened = M.ClosedKept = 0;
	auto Lower = [&](TArray<int32>* OutClosed, TArray<float>* OutClosedLipCm = nullptr)
	{
		bool bDeeper = false;
		for (const bool bThrough : { false, true })
		{
			TArray<float> Notch;
			Notch.Init(TNumericLimits<float>::Max(), NC);
			if (OutClosed) { OutClosed->Reset(); }
			FLakeSillsReport Report;
			const int32 Over = SlonkLand::LakeSills(M, P, Notch, ShorePoints, OutClosed, bThrough, &Ways, &Report);
			if (OutClosedLipCm) { *OutClosedLipCm = MoveTemp(Report.ClosedLipCm); }
			if (Over == 0) { break; }
			for (int32 C = 0; C < NC; ++C) { if (Notch[C] < Notched[C]) { Notched[C] = Notch[C]; bDeeper = true; } }
			// (Counted for the pass whose notches are kept: one that deepens none lets no lake out, and the pass through the
			// spills after it would count its lakes again.)
			if (bDeeper) { M.LakesLetOut += Report.LetOut; M.LakesHeld += Report.Held; }
			if (bDeeper || (OutClosed && OutClosed->Num() > 0)) { break; }
		}
		return bDeeper;
	};
	if (Set.bLowerLakes)
	{
		for (int32 Round = 0; Round < LowerRounds && Lower(nullptr); ++Round)
		{
			EroFlood(M, Notched, Sea, Seeds, Filled, Order);
			EroDrain(M, Sea, Filled, Order, Rain, Rec, RecDiag, Q);
			KeepWater();
			M.UpdateWater();
		}
	}
	// ---- closed basins: a lake the air takes more from than its water brings has no outlet. What flows in (its catchment's
	// rain, Q at its way out, its own surface's rain with it) against what its surface gives the air: a share of the rain's
	// unit everywhere, and up to two units more by how warm it is (its temperature over three tenths of the solvent's
	// liquid range) and how dry (the rain its cell gathers). Where the lake brims over, what flows in makes up more than its
	// surface could give the air; where it does not, its water stands where the two balance: its deepest cells first, as
	// many as what flows in will keep. Kept water a twentieth of its cells' and over 2 m deep, it is a salt lake at that
	// level; less, or what flows in too little to keep three tenths of its deepest cell wet (a hollow a single cell holds,
	// most of them in a desert, would otherwise have stood as a lake in its bottom however little reached it), a salt pan,
	// a flat crust at the level twice that inflow would keep (its wet years'). Its deepest cell
	// is then a sink in the flood at that level, as the sea is: its basin drains into it and none of its water runs on, so
	// a lake downstream that it fed may close in turn (in rounds, up to six). ----
	M.LakeKind.Reset();
	if (Set.bCloseBasins)
	{
		// (What the air takes, read again on the land as worn.)
		Evap.Init(-1.f, NC);
		/** A closed lake: its deepest cell, the level and kind its water keeps, what flowed in when it was last balanced, and
		 *  its basin as it was when it closed (its cells from the deepest, and its lip), which it is balanced over again as
		 *  what flows in falls: its water since stands lower, and over the cells it covers now, under a lip at its own
		 *  level, the same inflow read a lower level and a smaller share of the basin, a salt lake read as a pan. */
		struct FSink { int32 C; float Level; uint8 Kind; float Qin; TArray<int32> Basin; float Lip; };
		TArray<FSink> Sinks;
		TArray<int32> LakeId;
		// (The water's way again, each closed lake's deepest cell a sink at its level.)
		auto FloodSunk = [&]()
		{
			TArray<uint8> Sunk = Sea;
			TArray<float> Hs = Notched;
			TArray<int32> Seeds2 = Seeds;
			for (const FSink& Sk : Sinks) { Sunk[Sk.C] = 1; Hs[Sk.C] = Sk.Level; Seeds2.Add(Sk.C); }
			EroFlood(M, Hs, Sunk, Seeds2, Filled, Order);
			EroDrain(M, Sunk, Filled, Order, Rain, Rec, RecDiag, Q);
		};
		/** A closed lake's water in its basin (its cells from the deepest) under a lip, by what flows in: where what flows in
		 *  and what its surface gives the air balance (a salt lake), or a pan at the level twice that would keep; false where
		 *  the basin is too shallow under the lip to hold either. */
		auto Balance = [&](const TArray<int32>& Basin, float Lip, float Qin, FSink& Sk)
		{
			auto LevelFor = [&](float Want, int32& OutCells)
			{
				float Cum = 0.f;
				for (int32 i = 0; i < Basin.Num(); ++i)
				{
					const float E = EvapOf(Basin[i]);
					if (Cum + E >= Want)
					{
						OutCells = i + 1;
						const float Next = i + 1 < Basin.Num() ? H[Basin[i + 1]] : Lip;
						return FMath::Min(FMath::Lerp(H[Basin[i]], Next, FMath::Clamp((Want - Cum) / FMath::Max(E, 1.0e-6f), 0.f, 1.f)), Lip);
					}
					Cum += E;
				}
				OutCells = Basin.Num();
				return Lip;
			};
			int32 Keq = 0, Khi = 0;
			const float Leq = LevelFor(Qin, Keq), Lhi = LevelFor(2.f * Qin, Khi);
			const float Bottom = H[Basin[0]];
			if (Keq * 20 >= Basin.Num() && Leq - Bottom >= 2.f && Qin >= 0.3f * EvapOf(Basin[0])) { Sk.Level = Leq; Sk.Kind = 1; }
			else { Sk.Level = FMath::Max(Lhi, Bottom + 1.5f); Sk.Kind = 2; }
			// (A metre over its deepest cell at least, as a lake's cells are, where the basin has it.)
			if (Sk.Level <= Bottom + 1.f) { Sk.Level = Bottom + 1.f; Sk.Kind = 2; }
			// (Under its lip, last: half a metre, or where the basin is shallower than a metre and a half what the flood's tilt
			// needs across it (a centimetre a ring) and 5 cm more; at its lip, the flood's tilt ran its edge out over it. A
			// basin too shallow for a pan a metre deep under that is left open, as a lake's cells are a metre deep: closed
			// under a metre, it was no lake's, and drew neither water nor crust. A sink closed before keeps its basin and
			// lip, so this holds for it again.)
			const float Tilt = 0.01f * (FMath::Sqrt((float)Basin.Num()) + 1.f) + 0.05f;
			Sk.Level = FMath::Min(Sk.Level, Lip - FMath::Min(0.5f, FMath::Max(Lip - Bottom - 1.f, Tilt)));
			return Sk.Level >= Bottom + 1.f;
		};
		for (int32 Round = 0; Round < 6; ++Round)
		{
			// (The lakes now: cells a metre and more under the water, joined to their neighbours at the same level over any of
			// it, so a neck shallower than a metre does not part one water into two.)
			LakeId.Init(-1, NC);
			TArray<TArray<int32>> Lakes;
			for (int32 C = 0; C < NC; ++C)
			{
				if (Sea[C] || LakeId[C] >= 0 || Filled[C] - H[C] <= 1.f) { continue; }
				const int32 Id = Lakes.Num();
				TArray<int32>& Cells = Lakes.AddDefaulted_GetRef();
				LakeId[C] = Id; Cells.Add(C);
				for (int32 k = 0; k < Cells.Num(); ++k)
				{
					int32 Nb[8];
					EroNeighbours(M, Cells[k], Nb);
					for (int32 Kk = 0; Kk < 8; ++Kk)
					{
						const int32 X = Nb[Kk];
						if (Sea[X] || LakeId[X] >= 0 || Filled[X] - H[X] <= 0.05f || FMath::Abs(Filled[X] - Filled[Cells[k]]) > 0.5f) { continue; }
						LakeId[X] = Id; Cells.Add(X);
					}
				}
			}
			bool bNew = false;
			// (Each lake's sink, if it closed in a round before: found by its deepest cell's lake.)
			TArray<int32> SinkOf;
			SinkOf.Init(INDEX_NONE, Lakes.Num());
			for (int32 S = 0; S < Sinks.Num(); ++S) { const int32 Id = LakeId[Sinks[S].C]; if (Id >= 0 && SinkOf[Id] == INDEX_NONE) { SinkOf[Id] = S; } }
			for (int32 Id = 0; Id < Lakes.Num(); ++Id)
			{
				TArray<int32>& Cells = Lakes[Id];
				// (A lake closed in a round before is balanced again: a lake upstream that closed with it, or since, no longer
				// feeds it, and what flows in can only have fallen.)
				const int32 SinkAt = SinkOf[Id];
				// What flows in: all the lake gives on, the flow at each of its cells draining out of it (or into its sink), so
				// branches that leave it by different ways all count. (Its lip: the lowest of its surface, its way out's side; the
				// flood tilts it up a centimetre a ring inward.)
				float Qin = 0.f, Efull = 0.f, Top = TNumericLimits<float>::Max();
				for (const int32 C : Cells)
				{
					const int32 R = Rec[C];
					if (R == C || LakeId[R] != Id) { Qin += Q[C]; }
					Efull += EvapOf(C);
					Top = FMath::Min(Top, Filled[C]);
				}
				if (SinkAt == INDEX_NONE && Qin >= Efull) { continue; }
				if (SinkAt != INDEX_NONE && Qin >= Sinks[SinkAt].Qin * 0.999f) { continue; }
				// (Its basin's cells from the deepest, and its lip: as it closed, for a lake closed before; the level what flows
				// in keeps, and twice that.)
				if (SinkAt == INDEX_NONE) { Cells.Sort([&H](int32 A, int32 B) { return H[A] < H[B] || (H[A] == H[B] && A < B); }); }
				const TArray<int32>& Basin = SinkAt != INDEX_NONE ? Sinks[SinkAt].Basin : Cells;
				const float Lip = SinkAt != INDEX_NONE ? Sinks[SinkAt].Lip : Top;
				FSink Sk;
				Sk.C = Basin[0];
				if (!Balance(Basin, Lip, Qin, Sk)) { continue; }
				Sk.Qin = Qin;
				Sk.Lip = Lip;
				if (SinkAt != INDEX_NONE) { Sk.C = Sinks[SinkAt].C; Sk.Basin = MoveTemp(Sinks[SinkAt].Basin); Sinks[SinkAt] = MoveTemp(Sk); }
				else { Sk.Basin = Cells; Sinks.Add(MoveTemp(Sk)); }
				bNew = true;
			}
			if (!bNew) { break; }
			FloodSunk();
		}
		// (Those waters kept, each closed lake's cells their kind.)
		auto KeepClosed = [&]()
		{
			KeepWater();
			// (Each closed lake's cells: those whose water reaches its sink through its own water, at its level all the way
			// (under water, and within half a metre of the last), its kind. By where the water goes rather than by level: an
			// open lake beside a closed one at much the same level brims over a lip into another; nor an open lake upstream,
			// whose river runs on into one.)
			M.LakeKind.Init(0, NC);
			TArray<uint8> SinkKind;
			SinkKind.SetNumZeroed(NC);
			for (const FSink& Sk : Sinks) { SinkKind[Sk.C] = Sk.Kind; }
			TArray<int32> Term;
			Term.Init(-2, NC);
			TArray<int32> Chain;
			auto InWater = [&](int32 X) { return !Sea[X] && M.Lake[X] >= 5.f; };
			for (int32 C = 0; C < NC; ++C)
			{
				if (!InWater(C) || M.Lake[C] < 100.f) { continue; }
				Chain.Reset();
				int32 Y = C, End = -1;
				for (;;)
				{
					if (Term[Y] != -2) { End = Term[Y]; break; }
					Chain.Add(Y);
					const int32 Dn = M.DownOf(Y);
					if (Dn < 0) { End = Y; break; }
					if (!InWater(Dn) || FMath::Abs(M.Surface[Dn] - M.Surface[Y]) > 50.f || Chain.Num() > NC) { End = -1; break; }
					Y = Dn;
				}
				for (const int32 X : Chain) { Term[X] = End; }
				M.LakeKind[C] = End >= 0 ? SinkKind[End] : 0;
			}
			if (Sinks.Num() == 0) { M.LakeKind.Reset(); }
			// (Then each lake at one level, a closed lake apart from an open one beside it (FLandModel::UpdateWater): read
			// before, an open lake beside a pan came down to the pan's level, and its water ran on into the pan's.)
			M.UpdateWater();
		};
		if (Sinks.Num() > 0)
		{
			KeepClosed();
			// (A closed lake let down leaves a lake that stood against its water standing over the land between them: each let
			// down to its lip again, as before. A closed one over its own lip is not closed, its water running out there before
			// the air takes it all: it is opened, and let down as the others are.)
			for (int32 Round = 0; Round < LowerRounds && Set.bLowerLakes; ++Round)
			{
				TArray<int32> Over;
				TArray<float> OverLipCm;
				if (!Lower(&Over, &OverLipCm) && Over.Num() == 0) { break; }
				// (The sink each such lake's water runs to is opened: a neck under a metre deep parts a closed lake into two lakes
				// for the let-down, the sink in one of them only. Not every sink whose basin holds such water: a basin may hold
				// another closed lake's hollow, and that one was opened with it.)
				// (Or, under bClosedUnderFineLips, balanced again under the lowest lip of the water over it: its basin's cells
				// under that lip giving the air more than flows in, it stays closed there, and opens only where what flows in
				// would brim over it.)
				TMap<int32, float> Opened;
				for (int32 k = 0; k < Over.Num(); ++k)
				{
					int32 Y = Over[k];
					for (int32 St = 0; St < NC && M.DownOf(Y) >= 0; ++St) { Y = M.DownOf(Y); }
					const float LipM = OverLipCm.IsValidIndex(k) ? OverLipCm[k] / 100.f : -TNumericLimits<float>::Max();
					if (float* Was = Opened.Find(Y)) { *Was = FMath::Min(*Was, LipM); } else { Opened.Add(Y, LipM); }
				}
				int32 KeptNow = 0;
				Sinks.RemoveAll([&](FSink& Sk)
				{
					const float* LipM = Opened.Find(Sk.C);
					if (!LipM) { return false; }
					if (Set.bClosedUnderFineLips && *LipM > -1.0e30f)
					{
						const float Lip = FMath::Min(Sk.Lip, *LipM);
						float Under = 0.f;
						for (const int32 X : Sk.Basin) { Under += H[X] < Lip ? EvapOf(X) : 0.f; }
						FSink Again = Sk;
						if (Sk.Qin < Under && Balance(Sk.Basin, Lip, Sk.Qin, Again) && Again.Level < Sk.Level)
						{
							Sk.Level = Again.Level; Sk.Kind = Again.Kind; Sk.Lip = Lip;
							++KeptNow;
							return false;
						}
					}
					++M.ClosedOpened;
					return true;
				});
				M.ClosedKept += KeptNow;
				FloodSunk();
				KeepClosed();
			}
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
