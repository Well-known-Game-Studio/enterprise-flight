// Slonk - the lakes and rivers a world's worn land model holds, read onto the land wherever it is sampled
// (LandModel.h, FLandModel::WaterAt).
//
// The model's cells are tens of km across; its water is laid out finer than them. A lake fills its hollow to its one
// level wherever the field's ground lies under it, as far as the land under its level is joined to its water (its shore,
// flooded over the land at eight points to a cell's edge), so its shores follow the land's own contours and it fills the
// hollows beside its cells the land holds it in; a rim is raised only where its shore's points give out over lower ground,
// so its water thins to a shore there. A river runs from each of its cells to the cell it drains to
// along a smooth curve through their middles, its width, depth, level and the meanders it winds in where it runs flat
// all carried smoothly along its main stem from one cell's to the next, so it runs on unbroken through each cell's
// middle. The land about it is held to its valley: a floodplain at its level (exactly: the valley's sides rise from its
// edge at a valley's slope, a V through uplands rather than a slot), fading out by half a cell from it; its channel is
// cut into the floor; it meets a lake at the lake's level and the sea at the sea's, its floodplain falling to the coast as
// the land does. All of it is a function of direction, the same on every chunk and every worker, continuous wherever the
// land is; far from any water it costs a lookup.

#include "LandModel.h"
#include "Async/ParallelFor.h"
#include "Algo/BinarySearch.h"

namespace
{
	/** A river's width and depth, cm, by its flow (m3/s): hydraulic geometry, w = 3 Q^0.5 m and d = 0.35 Q^0.4 m. */
	FORCEINLINE double LandRiverWidthCm(double Q) { return 300.0 * FMath::Sqrt(Q); }
	FORCEINLINE double LandRiverDepthCm(double Q) { return 35.0 * FMath::Pow(Q, 0.4); }
	/** How far a river's floodplain reaches to a side of its middle, cm: eight widths and 200 m. */
	FORCEINLINE double LandFloodplainCm(double WidthCm) { return 8.0 * WidthCm + 2.0e4; }
	/** The steepest a valley's side is eased to where the hills stand over its river (rise over run). */
	constexpr double LandValleySlope = 0.35;
	/** How far from its course a river's valley reaches, in cells: whole to the first, faded out by the second. */
	constexpr double LandValleyFull = 0.3, LandValleyEnd = 0.45;
	/** A river's fall over a scarp: where the land along its course drops 10 m and more, and 1 in 7 and more, between two
	 *  stations of the carve. */
	constexpr double LandFallMinCm = 1000.0, LandFallSlope = 0.15;
	/** A fall's bit for one over a lake's lip (RiverFalls). */
	constexpr uint32 LandFallLipBit = 1u << 11;
	/** The furthest a delta reaches from its apex, cm: 12 km on a world the Earth's size, as much the less on a smaller; and
	 *  no further than WaterAt looks for its mouth, four cells about the sample (its apex within a cell of the mouth's own,
	 *  the sample's cell within half one). And how many cells about it that is (from two). */
	double LandDeltaMaxCm(double RadiusCm, int32 N)
	{
		const double CellCm = RadiusCm * UE_DOUBLE_PI / (2.0 * FMath::Max(N, 1));
		return FMath::Min(1.2e6 * RadiusCm / 6.371e8, (4.0 - 1.5) / 1.6 * CellCm);
	}
	int32 LandDeltaRings(double RadiusCm, int32 N)
	{
		const double CellCm = RadiusCm * UE_DOUBLE_PI / (2.0 * FMath::Max(N, 1));
		return FMath::Clamp(FMath::CeilToInt32(0.5 + 1.6 * LandDeltaMaxCm(RadiusCm, N) / CellCm - 1.0e-9), 2, 4);
	}
	/** WaterNear's bits. */
	constexpr uint8 LandNearBit = 1, LandRiverBit = 2, LandLakeBit = 4, LandMouthBit = 8;

	FVector2D LandCatmull2(const FVector2D& A, const FVector2D& B, const FVector2D& C, const FVector2D& D, double T)
	{
		const double T2 = T * T, T3 = T2 * T;
		return 0.5 * ((-T3 + 2.0 * T2 - T) * A + (3.0 * T3 - 5.0 * T2 + 2.0) * B + (-3.0 * T3 + 4.0 * T2 + T) * C + (T3 - T2) * D);
	}

	/** A smooth minimum of two heights, rounding the crease where they meet over K (0: the plain minimum; never under the
	 *  minimum by more than K/4, and exactly the minimum where they are K or more apart). */
	FORCEINLINE double LandSoftMin(double A, double B, double K)
	{
		if (K <= 0.0) { return FMath::Min(A, B); }
		const double H = FMath::Max(K - FMath::Abs(A - B), 0.0) / K;
		return FMath::Min(A, B) - H * H * K * 0.25;
	}
}

int32 FLandModel::Neighbour(int32 C, int32 K) const
{
	const int32 NN = N * N, F = C / NN, R = C - F * NN, J = R / N, I = R - J * N;
	return CellOff(F, I + NbDI[K], J + NbDJ[K]);
}

double FLandModel::DischargeM3s(int32 C) const
{
	if (!Flow.IsValidIndex(C) || N <= 0) { return 0.0; }
	// (0.8 m of rain a year, 2.5e-8 m a second, over a cell.)
	const double CellM = RadiusCm / 100.0 * UE_DOUBLE_PI / (2.0 * N);
	return Flow[C] * CellM * CellM * 2.5e-8;
}

bool FLandModel::IsRiver(int32 C) const
{
	const int32 R = DownOf(C);
	if (R < 0 || !Lake.IsValidIndex(R) || DischargeM3s(C) < RiverStartM3s) { return false; }
	// (Under a lake its water is the lake's; a lake's outlet carries its river on from the shore.)
	return Lake[C] < 100.f || Lake[R] < 100.f;
}

int32 FLandModel::UpOf(int32 C) const
{
	if (UpK.IsValidIndex(C)) { return UpK[C] < 8 ? Neighbour(C, UpK[C]) : -1; }
	int32 Up = -1;
	float UpFlow = -1.f;
	for (int32 K = 0; K < 8; ++K)
	{
		const int32 Nb = Neighbour(C, K);
		if (Flow[Nb] > UpFlow && DownOf(Nb) == C) { Up = Nb; UpFlow = Flow[Nb]; }
	}
	return Up;
}

FVector FLandModel::RiverPoint(int32 C, double T) const
{
	const int32 R = DownOf(C);
	auto DirOf = [this](int32 X) { const int32 NN = N * N, Fc = X / NN, Rr = X - Fc * NN; return CellDir(Fc, Rr % N, Rr / N); };
	if (R < 0) { return DirOf(C); }
	const int32 Up = UpOf(C), RR = DownOf(R);
	const FVector Pc = DirOf(C), Pr = DirOf(R);
	const FVector Pu = Up >= 0 ? DirOf(Up) : Pc * 2.0 - Pr;
	const FVector Prr = RR >= 0 ? DirOf(RR) : Pr * 2.0 - Pc;
	const double T2 = T * T, T3 = T2 * T;
	return (0.5 * ((-T3 + 2.0 * T2 - T) * Pu + (3.0 * T3 - 5.0 * T2 + 2.0) * Pc + (-3.0 * T3 + 4.0 * T2 + T) * Pr + (T3 - T2) * Prr)).GetSafeNormal();
}

void FLandModel::UpdateWater()
{
	WaterNear.Reset();
	UpK.Reset();
	RiverBits.Reset();
	RiverRank.Reset();
	NumRiverCells = 0;
	const int32 NC = Delta.Num();
	if (!IsValid() || Down.Num() != NC || Surface.Num() != NC || Flow.Num() != NC || Lake.Num() != NC)
	{
		RiverKnots.Reset(); RiverFalls.Reset(); MouthCells.Reset(); MouthRecords.Reset(); ShoreBits.Reset(); ShoreMasks.Reset(); ShoreLevels.Reset(); ShoreRank.Reset();
		ShoreBits2.Reset(); ShoreMasks2.Reset(); ShoreLevels2.Reset(); ShoreRank2.Reset();
		return;
	}
	// Each lake at one level: its spill's, the lowest its water stands at over its cells (the flood tilts a lake a
	// centimetre a ring toward where it spills; the water's surface is flat).
	{
		TArray<int32> Stack, Members;
		TArray<uint8> Done;
		Done.SetNumZeroed(NC);
		for (int32 C = 0; C < NC; ++C)
		{
			if (Done[C] || Lake[C] < 100.f) { continue; }
			Members.Reset();
			Stack.Reset();
			Stack.Add(C);
			Done[C] = 1;
			float Level = Surface[C];
			while (Stack.Num() > 0)
			{
				const int32 X = Stack.Pop(EAllowShrinking::No);
				Members.Add(X);
				Level = FMath::Min(Level, Surface[X]);
				for (int32 K = 0; K < 8; ++K)
				{
					const int32 Nb = Neighbour(X, K);
					if (!Done[Nb] && Lake[Nb] >= 100.f) { Done[Nb] = 1; Stack.Add(Nb); }
				}
			}
			for (const int32 X : Members) { Surface[X] = Level; }
		}
	}
	// The main stem each cell's water comes down: its largest inflow.
	UpK.SetNumUninitialized(NC);
	for (int32 C = 0; C < NC; ++C) { UpK[C] = 255; }
	{
		TArray<float> UpFlow;
		UpFlow.SetNumUninitialized(NC);
		for (int32 C = 0; C < NC; ++C) { UpFlow[C] = -1.f; }
		for (int32 C = 0; C < NC; ++C)
		{
			const int32 R = DownOf(C);
			if (R < 0 || Flow[C] <= UpFlow[R]) { continue; }
			// (Which of R's neighbours C is, as R counts them.)
			for (int32 K = 0; K < 8; ++K)
			{
				if (Neighbour(R, K) == C) { UpK[R] = (uint8)K; UpFlow[R] = Flow[C]; break; }
			}
		}
	}
	WaterNear.SetNumZeroed(NC);
	for (int32 C = 0; C < NC; ++C)
	{
		const bool bRiver = IsRiver(C), bLake = Lake[C] >= 100.f;
		if (!bRiver && !bLake) { continue; }
		WaterNear[C] |= LandNearBit | (bRiver ? LandRiverBit : 0) | (bLake ? LandLakeBit : 0);
		for (int32 K = 0; K < 8; ++K) { WaterNear[Neighbour(C, K)] |= LandNearBit; }
	}
	// The river cells, a bit each, and how many come before each word: a river cell's record is found by its rank.
	RiverBits.SetNumZeroed((NC + 63) / 64);
	RiverRank.SetNumUninitialized(RiverBits.Num());
	for (int32 Wd = 0; Wd < RiverBits.Num(); ++Wd)
	{
		RiverRank[Wd] = NumRiverCells;
		uint64 Bits = 0;
		for (int32 b = 0; b < 64 && Wd * 64 + b < NC; ++b) { Bits |= (WaterNear[Wd * 64 + b] & LandRiverBit) ? (1ull << b) : 0ull; }
		RiverBits[Wd] = Bits;
		NumRiverCells += FMath::CountBits64(Bits);
	}
	if (RiverKnots.Num() != NumRiverCells) { RiverKnots.Reset(); }
	if (RiverFalls.Num() != RiverKnots.Num()) { RiverFalls.Reset(); }
	MarkMouths();
	// The lakes' shores (LakeShores), kept where there is a record for each cell their bits mark; each such cell, and the
	// cells beside it, near water.
	ShoreRank.Reset();
	if (ShoreBits.Num() == RiverBits.Num() && ShoreMasks.Num() == ShoreLevels.Num() && ShoreMasks.Num() > 0)
	{
		ShoreRank.SetNumUninitialized(ShoreBits.Num());
		int32 Count = 0;
		for (int32 Wd = 0; Wd < ShoreBits.Num(); ++Wd) { ShoreRank[Wd] = Count; Count += FMath::CountBits64(ShoreBits[Wd]); }
		if (Count != ShoreMasks.Num()) { ShoreRank.Reset(); }
	}
	ShoreRank2.Reset();
	if (ShoreRank.Num() > 0 && ShoreBits2.Num() == ShoreBits.Num() && ShoreMasks2.Num() == ShoreLevels2.Num() && ShoreMasks2.Num() > 0)
	{
		ShoreRank2.SetNumUninitialized(ShoreBits2.Num());
		int32 Count = 0;
		for (int32 Wd = 0; Wd < ShoreBits2.Num(); ++Wd) { ShoreRank2[Wd] = Count; Count += FMath::CountBits64(ShoreBits2[Wd]); }
		// (A second record only where there is a first.)
		for (int32 Wd = 0; Wd < ShoreBits2.Num() && Count == ShoreMasks2.Num(); ++Wd) { if (ShoreBits2[Wd] & ~ShoreBits[Wd]) { Count = -1; } }
		if (Count != ShoreMasks2.Num()) { ShoreRank2.Reset(); }
	}
	if (ShoreRank2.Num() == 0) { ShoreBits2.Reset(); ShoreMasks2.Reset(); ShoreLevels2.Reset(); }
	if (ShoreRank.Num() == 0) { ShoreBits.Reset(); ShoreMasks.Reset(); ShoreLevels.Reset(); return; }
	for (int32 C = 0; C < NC; ++C)
	{
		if (!(ShoreBits[C >> 6] & (1ull << (C & 63)))) { continue; }
		WaterNear[C] |= LandNearBit;
		for (int32 K = 0; K < 8; ++K) { WaterNear[Neighbour(C, K)] |= LandNearBit; }
	}
}

int32 FLandModel::ShoreIndex(int32 C) const
{
	if (ShoreRank.Num() == 0 || C < 0 || (C >> 6) >= ShoreBits.Num()) { return -1; }
	const uint64 Word = ShoreBits[C >> 6], Bit = 1ull << (C & 63);
	return (Word & Bit) ? ShoreRank[C >> 6] + FMath::CountBits64(Word & (Bit - 1)) : -1;
}

int32 FLandModel::ShoreIndex2(int32 C) const
{
	if (ShoreRank2.Num() == 0 || C < 0 || (C >> 6) >= ShoreBits2.Num()) { return -1; }
	const uint64 Word = ShoreBits2[C >> 6], Bit = 1ull << (C & 63);
	return (Word & Bit) ? ShoreRank2[C >> 6] + FMath::CountBits64(Word & (Bit - 1)) : -1;
}

bool FLandModel::ShoreWet(int32 C, int32 Pt, float* OutLevelCm) const
{
	const int32 R = ShoreIndex(C);
	if (R < 0) { return false; }
	if ((ShoreMasks[R] >> Pt) & 1ull) { if (OutLevelCm) { *OutLevelCm = ShoreLevels[R]; } return true; }
	const int32 R2 = ShoreIndex2(C);
	if (R2 >= 0 && ((ShoreMasks2[R2] >> Pt) & 1ull)) { if (OutLevelCm) { *OutLevelCm = ShoreLevels2[R2]; } return true; }
	return false;
}

void FLandModel::ShorePoint(int32 Face, int32 Gx, int32 Gy, int32& OutCell, int32& OutI, int32& OutJ) const
{
	constexpr int32 S = ShoreSub;
	const int32 NS = N * S;
	if (Gx >= 0 && Gx < NS && Gy >= 0 && Gy < NS)
	{
		OutCell = Index(Face, Gx / S, Gy / S);
		OutI = Gx % S;
		OutJ = Gy % S;
		return;
	}
	// Off the face: the direction the point would have, past the edge, falls on the next face (its points there lie close
	// to where this face's would: the faces' grids are equal-angle).
	const FVector D = SlonkTerrain::CubeDir(Face, -1.0 + (Gx + 0.5) * 2.0 / NS, -1.0 + (Gy + 0.5) * 2.0 / NS);
	int32 F2 = 0;
	double U = 0.0, V = 0.0;
	SlonkTerrain::FaceUV(D, F2, U, V);
	const int32 G2x = FMath::Clamp(FMath::FloorToInt32((U + 1.0) * 0.5 * NS), 0, NS - 1);
	const int32 G2y = FMath::Clamp(FMath::FloorToInt32((V + 1.0) * 0.5 * NS), 0, NS - 1);
	OutCell = Index(F2, G2x / S, G2y / S);
	OutI = G2x % S;
	OutJ = G2y % S;
}

bool FLandModel::RiverRecord(int32 C, uint64& OutRecord) const
{
	if (RiverKnots.Num() == 0 || C < 0 || (C >> 6) >= RiverBits.Num()) { return false; }
	const uint64 Word = RiverBits[C >> 6], Bit = 1ull << (C & 63);
	if (!(Word & Bit)) { return false; }
	OutRecord = RiverKnots[RiverRank[C >> 6] + FMath::CountBits64(Word & (Bit - 1))];
	return true;
}

double FLandModel::RecordLevel(uint64 Record, double A, double B, double T, uint32 Fall, double FallHalfT, double ReachCm)
{
	const double X = FMath::Clamp(T, 0.0, 1.0) * 8.0;
	const int32 I = FMath::Min(FMath::FloorToInt32(X), 7);
	// (The share of its fall still to come at each eighth: all of it at its own cell, none at the next.)
	auto Share = [Record](int32 K) { return K <= 0 ? 1.0 : (K >= 8 ? 0.0 : (double)((Record >> (8 * (K - 1))) & 0xFF) / 255.0); };
	const double U = X - I, Hi = Share(I), Lo = Share(I + 1);
	// (The piece it falls in: at its upper knot's level to just above the fall, falling so far over its water's width (20 m
	// at the least; one under 10 m high spread out to 1 in 3 on the whole, down rapids), done at its place, where the land
	// drops away, and on down from there to its lower knot.)
	if (Fall != 0 && (int32)((Fall >> 8) & 7) == I)
	{
		const double Uf = (Fall & 0xFF) / 256.0, Hf = ((Fall >> 16) & 0xFF) / 255.0 * (Hi - Lo), HfCm = Hf * (A - B);
		double W = FMath::Max(FallHalfT * 8.0, 1.0e-4);
		if (ReachCm > 0.0 && HfCm < 1000.0) { W = FMath::Max(W, HfCm / 0.3 * 0.5 * 8.0 / ReachCm); }
		const double Ramp = FMath::Lerp(Hi - Hf, Lo, FMath::Clamp((U - Uf) / FMath::Max(1.0 - Uf, 1.0e-6), 0.0, 1.0));
		return B + (A - B) * FMath::Lerp(Hi, Ramp, FMath::SmoothStep(FMath::Max(Uf - 2.0 * W, 0.0), Uf, U));
	}
	return B + (A - B) * FMath::Lerp(Hi, Lo, U);
}

uint32 FLandModel::RiverFall(int32 C) const
{
	if (RiverFalls.Num() == 0 || RiverFalls.Num() != RiverKnots.Num() || C < 0 || (C >> 6) >= RiverBits.Num()) { return 0; }
	const uint64 Word = RiverBits[C >> 6], Bit = 1ull << (C & 63);
	return (Word & Bit) ? RiverFalls[RiverRank[C >> 6] + FMath::CountBits64(Word & (Bit - 1))] : 0;
}

void FLandModel::MarkMouths()
{
	// The rivers' mouths that build land out into the sea, each a river cell's (all let go of if any is not); each, and the
	// cells about it as far as its lobe may reach (LandDeltaRings), near water and near a mouth.
	const int32 NC = Delta.Num();
	bool bMouthsOk = MouthCells.Num() == MouthRecords.Num() && RiverKnots.Num() > 0 && WaterNear.Num() == NC;
	for (int32 i = 0; bMouthsOk && i < MouthCells.Num(); ++i)
	{
		const int32 C = MouthCells[i];
		bMouthsOk = C >= 0 && C < NC && (i == 0 || MouthCells[i - 1] < C) && (WaterNear[C] & LandRiverBit) && ((MouthRecords[i] >> 30) & 3) == 1;
	}
	if (!bMouthsOk) { MouthCells.Reset(); MouthRecords.Reset(); return; }
	const int32 Rings = LandDeltaRings(RadiusCm, N);
	TArray<int32> Ring, Next;
	for (const int32 C : MouthCells)
	{
		Ring.Reset(); Ring.Add(C);
		WaterNear[C] |= LandNearBit | LandMouthBit;
		for (int32 k = 0; k < Rings; ++k)
		{
			Next.Reset();
			for (const int32 X : Ring)
			{
				for (int32 K = 0; K < 8; ++K)
				{
					const int32 Nb = Neighbour(X, K);
					WaterNear[Nb] |= LandNearBit | LandMouthBit;
					Next.Add(Nb);
				}
			}
			Swap(Ring, Next);
		}
	}
}

uint32 FLandModel::MouthOf(int32 C) const
{
	if (MouthCells.Num() == 0 || MouthCells.Num() != MouthRecords.Num()) { return 0; }
	const int32 I = Algo::LowerBound(MouthCells, C);
	return I < MouthCells.Num() && MouthCells[I] == C ? MouthRecords[I] : 0;
}

double FLandModel::RiverReachCm(int32 C) const
{
	const int32 R = DownOf(C);
	if (R < 0) { return 0.0; }
	auto DirOf = [this](int32 X) { const int32 NN = N * N, Fc = X / NN, Rr = X - Fc * NN; return CellDir(Fc, Rr % N, Rr / N); };
	return FMath::Max(FMath::Acos(FMath::Clamp(FVector::DotProduct(DirOf(C), DirOf(R)), -1.0, 1.0)) * RadiusCm, 1.0);
}

double FLandModel::RiverFallHalfT(int32 C) const
{
	const double Reach = RiverReachCm(C);
	return Reach > 0.0 ? FMath::Max(0.5 * LandRiverWidthCm(DischargeM3s(C)), 1000.0) / Reach : 0.0;
}

double FLandModel::RecordFillSlope(uint64 Record)
{
	const uint64 S = (Record >> 56) & 0xFF;
	return S ? (double)S / 720.0 : LandValleySlope;
}

double FLandModel::RiverLevelAt(int32 C, int32 R, double T) const
{
	const double A = Surface[C], B = Surface[R];
	uint64 Record = 0;
	if (A <= B || !RiverRecord(C, Record)) { return FMath::Lerp(A, B, FMath::Clamp(T, 0.0, 1.0)); }
	const uint32 Fall = RiverFall(C);
	return Fall ? RecordLevel(Record, A, B, T, Fall, RiverFallHalfT(C), RiverReachCm(C)) : RecordLevel(Record, A, B, T);
}

bool FLandModel::RiverHeld(int32 C) const
{
	uint64 Record = 0;
	return RiverRecord(C, Record) && ((Record >> 56) & 0xFF) != 0;
}

double FLandModel::LakeMaskAt(const FVector& DirIn, double* OutLevelCm, double* OutSeaShare) const
{
	double Mask = 0.0, Level = 0.0, Best = -1.0, Sea = 0.0;
	if (WaterNear.Num() == Delta.Num() && Surface.Num() == Delta.Num() && Down.Num() == Delta.Num() && IsValid())
	{
		int32 F = 0; double U = 0.0, V = 0.0;
		SlonkTerrain::FaceUV(DirIn.GetSafeNormal(), F, U, V);
		const double X = (U + 1.0) * 0.5 * N - 0.5, Y = (V + 1.0) * 0.5 * N - 0.5;
		const int32 X0 = FMath::FloorToInt32(X), Y0 = FMath::FloorToInt32(Y);
		const double Tx = X - X0, Ty = Y - Y0;
		const bool bShores = ShoreRank.Num() > 0;
		for (int32 b = 0; b < 2; ++b)
		{
			for (int32 a = 0; a < 2; ++a)
			{
				const int32 C = CellOff(F, X0 + a, Y0 + b);
				const double Wt = (a ? Tx : 1.0 - Tx) * (b ? Ty : 1.0 - Ty);
				// (The sea's cells: none drain on, at the sea's level.)
				Sea += Down[C] == 255 && Surface[C] <= 0.f ? Wt : 0.0;
				if (bShores || !(WaterNear[C] & LandLakeBit)) { continue; }
				Mask += Wt;
				if (Wt > Best) { Best = Wt; Level = Surface[C]; }
			}
		}
		// With shores: the four of their points about it (ShoreSub to a cell's edge), each its cell's record's bit, at the
		// level of the lake whose shore it is.
		if (bShores)
		{
			constexpr int32 S = ShoreSub;
			const double Xs = (X + 0.5) * S - 0.5, Ys = (Y + 0.5) * S - 0.5;
			const int32 Xs0 = FMath::FloorToInt32(Xs), Ys0 = FMath::FloorToInt32(Ys);
			const double Txs = Xs - Xs0, Tys = Ys - Ys0;
			for (int32 b = 0; b < 2; ++b)
			{
				for (int32 a = 0; a < 2; ++a)
				{
					int32 C = -1, Si = 0, Sj = 0;
					ShorePoint(F, Xs0 + a, Ys0 + b, C, Si, Sj);
					float Lv = 0.f;
					if (!ShoreWet(C, Sj * S + Si, &Lv)) { continue; }
					const double Wt = (a ? Txs : 1.0 - Txs) * (b ? Tys : 1.0 - Tys);
					Mask += Wt;
					if (Wt > Best) { Best = Wt; Level = Lv; }
				}
			}
		}
	}
	if (OutLevelCm) { *OutLevelCm = Level; }
	if (OutSeaShare) { *OutSeaShare = Sea; }
	return Mask;
}

FLandWater FLandModel::WaterAt(const FVector& DirIn, double MinWavelengthCm, double GroundCm) const
{
	FLandWater W;
	W.GroundCm = GroundCm;
	if (!HasWater()) { return W; }
	const FVector Dir = DirIn.GetSafeNormal();
	int32 F = 0; double U = 0.0, V = 0.0;
	SlonkTerrain::FaceUV(Dir, F, U, V);
	const double X = (U + 1.0) * 0.5 * N - 0.5, Y = (V + 1.0) * 0.5 * N - 0.5;
	const int32 Ic = FMath::RoundToInt32(X), Jc = FMath::RoundToInt32(Y);
	if (!(WaterNear[CellOff(F, Ic, Jc)] & LandNearBit)) { return W; }
	const double CellCm = RadiusCm * UE_DOUBLE_PI / (2.0 * N);

	// ---- lakes: the points of a lake's shore among the four about it, at their lake's one level ----
	double LakeLevel = 0.0, SeaShare = 0.0;
	const double LakeMask = LakeMaskAt(Dir, &LakeLevel, &SeaShare);
	// (Its water stands where its points' share passes LakeEdge, a twentieth, over land under its level; its rivers' valleys
	// stop filling from three tenths to eight tenths.)
	const double InLake = FMath::SmoothStep(0.3, 0.8, LakeMask);
	const double Lakeward = FMath::SmoothStep(LakeEdge, 0.45, LakeMask);
	// The lake's rim: ground the field sinks under its level (land, or the field's sea there) is raised to just over it
	// where its water may first stand (its points' share at LakeEdge), and less both ways: out to nothing where its points
	// give out, and in under its water to 0.45, so the water thins to a shore there rather than standing over a drop to
	// lower ground.
	double G = GroundCm;
	if (LakeMask > 0.0 && G < LakeLevel + 100.0)
	{
		const double Rim = FMath::SmoothStep(0.0, LakeEdge, LakeMask) * (1.0 - Lakeward);
		G = FMath::Lerp(G, FMath::Max(G, LakeLevel + 100.0), Rim);
	}
	W.RimCm = G - GroundCm;
	// (The land itself, its rim raised, before any river's valley: a lake's water stands only where it lies under the
	// lake's level, so a valley cut under the level near its shore is the river's, not the lake's.)
	const double GLake = G;

	// ---- rivers, over land: from the river cells about it, each along its curve to the cell it drains to ----
	double Bed = TNumericLimits<double>::Max(), RiverLevel = 0.0, LevelSum = 0.0, LevelWt = 0.0, Valley = 0.0, ShoreLevel = 0.0, ShoreWt = 0.0;
	bool bChannel = false;
	// (The plane about it: a cell's middle, as a point on it, the sample at its origin.)
	const FVector E1 = FVector::CrossProduct(Dir, FMath::Abs(Dir.Z) < 0.9 ? FVector::ZAxisVector : FVector::XAxisVector).GetSafeNormal();
	const FVector E2 = FVector::CrossProduct(Dir, E1);
	auto Flat = [&](int32 C)
	{
		const int32 NN = N * N, Fc = C / NN, Rr = C - Fc * NN;
		const FVector D = CellDir(Fc, Rr % N, Rr / N) - Dir;
		return FVector2D(FVector::DotProduct(D, E1), FVector::DotProduct(D, E2)) * RadiusCm;
	};
	const double Asked = FMath::Max(MinWavelengthCm, 0.0);

	// ---- deltas: the land a river's sediment builds out into the sea where it meets it (MouthRecords) ----
	// Its lobe, a fan of low land from its apex (where its course begins to part, at or a little up from the coast) out past
	// the coast as far as its record says, wandering in lobes at its edge and spreading wide along the coast to either side:
	// its plain falls with distance from the apex, from its river's floodplain there to half a metre over the sea as far out
	// as its reach, and from wherever its edge is on a bearing its front falls away under the sea, ever more steeply, to the
	// sea's own floor. The land is raised to it, never lowered: what stands higher is left. The river runs on across it to
	// the sea (the river's own reach, carried on past the cell it drains to), and its distributaries part from it there.
	struct FFan { int32 C; double Ta, Rd, Lod, Lw, Target, PlainH, Pre, Share, Bank; FVector2D Apex; };
	FFan Fans[4]; int32 NumFans = 0;
	double FanShare = 0.0, FanRaise = 0.0;
	auto Hash01 = [](uint32 A, uint32 B)
	{
		uint32 H = A * 2654435761u ^ (B * 2246822519u + 0x9E3779B9u);
		H ^= H >> 15; H *= 2246822519u; H ^= H >> 13; H *= 3266489917u; H ^= H >> 16;
		return (double)(H & 0xFFFFFF) / 16777216.0;
	};
	// (A delta's distributaries, the same wherever it is read: more for a greater river, one to five; each parts from the
	// river somewhere in the first two fifths of its reach past the apex, and turns out from it to one side or the other by
	// a fifth to half a right angle.)
	auto Distributaries = [&](int32 C, double Q, double Rd, double (&Part)[5], double (&Turn)[5])
	{
		const int32 NExtra = FMath::Clamp(FMath::FloorToInt32(FMath::Log2(FMath::Max(Q, 1.0) / 100.0)), 1, 5);
		for (int32 k = 0; k < NExtra; ++k)
		{
			Part[k] = Rd * (0.05 + 0.35 * Hash01((uint32)C, 11u + k));
			const double Sign = ((k + (Hash01((uint32)C, 21u) < 0.5 ? 0 : 1)) % 2) == 0 ? 1.0 : -1.0;
			Turn[k] = Sign * (0.3 + 0.45 * Hash01((uint32)C, 1u + k));
		}
		return NExtra;
	};
	if (WaterNear[CellOff(F, Ic, Jc)] & LandMouthBit)
	{
		const int32 Rings = LandDeltaRings(RadiusCm, N);
		int32 FanSeen[81]; int32 NumFanSeen = 0;
		for (int32 Dj = -Rings; Dj <= Rings && NumFans < 4; ++Dj)
		{
			for (int32 Di = -Rings; Di <= Rings && NumFans < 4; ++Di)
			{
				const int32 C = CellOff(F, Ic + Di, Jc + Dj);
				if (!(WaterNear[C] & LandRiverBit)) { continue; }
				bool bDup = false;
				for (int32 s = 0; s < NumFanSeen; ++s) { bDup |= FanSeen[s] == C; }
				if (bDup) { continue; }
				FanSeen[NumFanSeen++] = C;
				const uint32 Rec = MouthOf(C);
				if (((Rec >> 30) & 3) != 1) { continue; }
				const double Ta = (Rec & 0xFF) / 255.0, Tc = ((Rec >> 8) & 0xFF) / 255.0, Rd = ((Rec >> 16) & 0x3FFF) * 5000.0;
				const double Lod = 1.0 - FMath::SmoothStep(0.5 * Rd, Rd, Asked);
				if (Lod <= 0.0) { continue; }
				const int32 R = DownOf(C), Up = UpOf(C), RR = DownOf(R);
				const FVector2D Pc = Flat(C), Pr = Flat(R);
				const FVector2D Pu = Up >= 0 ? Flat(Up) : Pc * 2.0 - Pr;
				const FVector2D Prr = RR >= 0 ? Flat(RR) : Pr * 2.0 - Pc;
				const FVector2D Apex = LandCatmull2(Pu, Pc, Pr, Prr, Ta);
				const FVector2D Ax = (LandCatmull2(Pu, Pc, Pr, Prr, FMath::Min(Tc + 0.01, 1.0)) - LandCatmull2(Pu, Pc, Pr, Prr, FMath::Max(Tc - 0.01, 0.0))).GetSafeNormal();
				const FVector2D FromApex = -Apex;
				const double Rr0 = FromApex.Size();
				if (Rr0 > 1.6 * Rd || Ax.IsNearlyZero()) { continue; }
				// (Where it lies about the apex: how far, and how far round from the way the river meets the sea.)
				const double Th = FMath::Atan2(Ax.X * FromApex.Y - Ax.Y * FromApex.X, Ax.X * FromApex.X + Ax.Y * FromApex.Y);
				const double Hc = Hash01((uint32)C, 0u);
				const double Q = DischargeM3s(C), Dp = LandRiverDepthCm(Q);
				double Part[5], Turn[5];
				const int32 NExtra = Distributaries(C, Q, Rd, Part, Turn);
				// (Its edge: out furthest where the river and each distributary reach it, each building its own lobe, and drawn
				// back between them, wandering; spreading along the coast to either side, to nothing behind the apex.)
				double Front = FMath::Exp(-FMath::Square(Th / 0.2));
				for (int32 k = 0; k < NExtra; ++k)
				{
					const double Out = FMath::Atan2(FMath::Tan(Turn[k]) * FMath::Max(Rd - Part[k], 0.0), Rd);
					Front = FMath::Max(Front, FMath::Exp(-FMath::Square((Th - Out) / 0.2)));
				}
				const double Lobe = FMath::Pow(FMath::Max(FMath::Cos(0.9 * Th), 0.0), 0.35);
				const double Rb = Rd * Lobe * (0.8 + 0.25 * Front + 0.12 * SlonkTerrain::Noise3(FVector(3.0 * Th, 7.7 * Hc, 1.3)) + 0.06 * SlonkTerrain::Noise3(FVector(9.0 * Th, 3.3 * Hc, 4.1)));
				const double Bank = 0.3 * Dp + 30.0;
				const double Happex = FMath::Max(RiverLevelAt(C, R, Ta) + Bank, 50.0);
				// (The plain with distance from the apex; at its edge on this bearing, and the front falling from there.)
				const double PlainH = 50.0 + (Happex - 50.0) * FMath::Max(1.0 - Rr0 / Rd, 0.0);
				const double EdgeH = 50.0 + (Happex - 50.0) * FMath::Max(1.0 - Rb / Rd, 0.0);
				const double Xf = FMath::Max(Rr0 - Rb, 0.0);
				const double Target = Rr0 < Rb ? PlainH : EdgeH - 0.03 * Xf - 0.5 * Xf * Xf / Rd;
				// (Out to where it gives way to the sea's floor, faded well before the reach the lobe is looked for at.)
				const double Reach = Lod * (1.0 - FMath::SmoothStep(1.3 * Rd, 1.6 * Rd, Rr0));
				const double Pre = G;
				const double Raise = FMath::Max(Target - G, 0.0) * Reach;
				G += Raise;
				FanRaise += Raise;
				const double Lw = Rr0 < Rb ? FMath::Max(PlainH - Bank, 0.0) : 0.0;
				const double Share = Reach * (1.0 - FMath::SmoothStep(Rb, Rb + 4.0 * Bank / 0.03 + 1000.0, Rr0));
				FanShare = FMath::Max(FanShare, Share);
				ShoreLevel += Lw * Share; ShoreWt += Share;
				Fans[NumFans++] = { C, Ta, Rd, Lod, Lw, Target, PlainH, Pre, Share, Bank, Apex };
			}
		}
	}
	Valley = FMath::Max(Valley, FanShare);
	W.Fan = (float)FanShare;

	if (GroundCm >= 0.0 || (NumFans > 0 && G >= 0.0))
	{
		// How steeply a river runs from a cell on to the next (rise over run), for its meanders.
		auto FallOf = [&](int32 C, int32 R) { return FMath::Max((double)Surface[C] - (double)Surface[R], 0.0) / FMath::Max((Flat(R) - Flat(C)).Size(), 1.0); };
		// Each river near it: where it lies across the river's course, and the river there.
		// (Across: from its channel, which winds; Off: from its course, which does not: its valley follows its course, and its
		// floodplain is wide enough to hold the channel's winding.)
		struct FReach { double Across, Off, Level, Wd, Dp, Fade, Coast, FillS, Beyond, LevelHi, LevelLo; };
		FReach Reaches[9]; int32 NumReaches = 0;
		int32 Seen[9]; int32 NumSeen = 0;
		for (int32 Dj = -1; Dj <= 1; ++Dj)
		{
			for (int32 Di = -1; Di <= 1; ++Di)
			{
				const int32 C = CellOff(F, Ic + Di, Jc + Dj);
				if (!(WaterNear[C] & LandRiverBit)) { continue; }
				bool bDup = false;
				for (int32 s = 0; s < NumSeen; ++s) { bDup |= Seen[s] == C; }
				if (bDup) { continue; }
				Seen[NumSeen++] = C;
				const int32 R = DownOf(C);
				// The cell it comes from (its main stem's, the largest inflow) and the one it goes on to; and whether it is the
				// main stem on into R (its width and fall then run on into R's own reach's, so the river runs on unbroken).
				const int32 Up = UpOf(C), RR = DownOf(R);
				const bool bStem = RR >= 0 && UpOf(R) == C && (WaterNear[R] & LandRiverBit);
				const FVector2D Pc = Flat(C), Pr = Flat(R);
				const FVector2D Pu = Up >= 0 ? Flat(Up) : Pc * 2.0 - Pr;
				const FVector2D Prr = RR >= 0 ? Flat(RR) : Pr * 2.0 - Pc;
				// (Whether it builds a delta here: its course then runs on past the cell it drains to, straight on the way it
				// came, out to its lobe's edge, so its channel reaches the sea across the plain rather than ending in it.)
				int32 FanK = -1;
				for (int32 k = 0; k < NumFans; ++k) { if (Fans[k].C == C) { FanK = k; } }
				const double ReachLen = FMath::Max((Pr - Pc).Size(), 1.0);
				double Ext = 0.0;
				FVector2D EndWay = (Pr - Pc).GetSafeNormal();
				// (Only where its way on points out across the lobe, from the apex.)
				if (FanK >= 0)
				{
					EndWay = (Pr - LandCatmull2(Pu, Pc, Pr, Prr, 0.97)).GetSafeNormal();
					const FVector2D Outward = (Pr - Fans[FanK].Apex).GetSafeNormal();
					if (FVector2D::DotProduct(EndWay, Outward) > 0.7) { Ext = FMath::Max(1.3 * Fans[FanK].Rd - (Pr - Fans[FanK].Apex).Size(), 0.0); }
				}
				// The nearest point of its curve (eight pieces of a cubic through them; and for its delta's channels, four
				// straight on past its end), the sample at the plane's origin; and how far past either end of it it lies, along
				// it there (0 beside it). Where along it it lies, smoothly: the nearest point of a curve of straight pieces jumps
				// across the inside of a bend, and the level, flow and fall read there would step; so each piece about as near as
				// the nearest counts toward it (out to 0.15 of its distance and 20 m further than the nearest's), the nearest most.
				struct FNear { double T, Dist, Beyond; FVector2D P, Tan; };
				auto NearestOn = [&](int32 NSeg)
				{
					FNear Nr{ 0.0, 0.0, 0.0, Pc, Pr - Pc };
					double BestD2 = TNumericLimits<double>::Max();
					double SegD2[12], SegT[12];
					FVector2D Prev = Pc;
					for (int32 s = 1; s <= NSeg; ++s)
					{
						const FVector2D Pt = s <= 8 ? LandCatmull2(Pu, Pc, Pr, Prr, s / 8.0) : Pr + EndWay * (Ext * (s - 8) / 4.0);
						const FVector2D Seg = Pt - Prev;
						const double L2 = FMath::Max(Seg.SizeSquared(), 1.0);
						if (s == 1) { Nr.Beyond = FMath::Max(Nr.Beyond, FVector2D::DotProduct(Prev, Seg) / FMath::Sqrt(L2)); }
						if (s == NSeg) { Nr.Beyond = FMath::Max(Nr.Beyond, -FVector2D::DotProduct(Pt, Seg) / FMath::Sqrt(L2)); }
						const double Uu = FMath::Clamp(-FVector2D::DotProduct(Prev, Seg) / L2, 0.0, 1.0);
						const FVector2D Q = Prev + Seg * Uu;
						const double D2 = Q.SizeSquared();
						SegD2[s - 1] = D2;
						SegT[s - 1] = s <= 8 ? (s - 1 + Uu) / 8.0 : 1.0 + Ext * (s - 9 + Uu) / 4.0 / ReachLen;
						if (D2 < BestD2) { BestD2 = D2; Nr.P = Q; Nr.Tan = Seg; }
						Prev = Pt;
					}
					Nr.Dist = FMath::Sqrt(BestD2);
					const double Tau = 0.15 * Nr.Dist + 2000.0, Inv = 0.5 / (Tau * (2.0 * Nr.Dist + Tau));
					double TW = 0.0, TT = 0.0;
					for (int32 s = 0; s < NSeg; ++s)
					{
						const double Xs = (SegD2[s] - BestD2) * Inv;
						const double Ws = FMath::Square(FMath::Max(1.0 - Xs * Xs, 0.0));
						TW += Ws; TT += Ws * SegT[s];
					}
					Nr.T = TT / TW;
					return Nr;
				};
				const FNear Near = NearestOn(8);
				const double Dist = Near.Dist, Beyond = Near.Beyond, T = Near.T;
				const FVector2D BestP = Near.P, BestTan = Near.Tan;
				// (Past its end, where it builds a delta, at its end's level, flow and fall.)
				const double Tl = FMath::Min(T, 1.0);
				// Its flow, width and depth there, on from this cell's to the next's along a main stem.
				const double Qm3 = FMath::Lerp(DischargeM3s(C), bStem ? DischargeM3s(R) : DischargeM3s(C), Tl);
				const double Wd = LandRiverWidthCm(Qm3), Dp = LandRiverDepthCm(Qm3);
				// Its meanders, where it runs flat: a wander about its curve of up to two widths and two fifths, eleven widths
				// long, on a longer swing of up to three widths, forty widths long (the noise rarely past seven tenths of its
				// range: some four widths at the most, well inside its floodplain, eight widths and 200 m to either side).
				const double Fall = FMath::Lerp(FallOf(C, R), bStem ? FallOf(R, RR) : FallOf(C, R), Tl);
				const double Flatness = 1.0 - FMath::SmoothStep(2.0e-4, 2.0e-3, Fall);
				const double Wander = 2.4 * Wd * Flatness, Swing = 3.0 * Wd * Flatness;
				if (Dist > LandValleyEnd * CellCm + Wander + Swing + 1.5 * Wd + (FanK >= 0 ? 1.3 * Fans[FanK].Rd : 0.0)) { continue; }
				// (Read at fixed widths a factor of root two apart and blended between the two about its own: a noise scaled
				// by the width itself, which changes along the river, would slide under it thousands of wavelengths out from
				// the noise's origin, winding it every hundred metres instead of every eleven widths.)
				const double Class = 2.0 * FMath::Log2(FMath::Max(Wd, 100.0) / 1000.0);
				const int32 K0 = FMath::FloorToInt32(Class);
				const double Fk = Class - K0;
				const double Norm = FMath::Sqrt((1.0 - Fk) * (1.0 - Fk) + Fk * Fk);
				auto MeanderOf = [&](const FVector2D& OnP)
				{
					const FVector OnCurve = (Dir + (E1 * OnP.X + E2 * OnP.Y) / RadiusCm).GetSafeNormal();
					auto MeanderAt = [&](int32 K)
					{
						const double ClassWd = 1000.0 * FMath::Pow(2.0, 0.5 * K);
						return SlonkTerrain::Noise3(OnCurve * (RadiusCm / (11.0 * ClassWd)) + FVector(5.1 + 17.3 * K, 9.7 + 4.1 * K, 3.3 + 9.9 * K));
					};
					auto SwingAt = [&](int32 K)
					{
						const double ClassWd = 1000.0 * FMath::Pow(2.0, 0.5 * K);
						return SlonkTerrain::Noise3(OnCurve * (RadiusCm / (40.0 * ClassWd)) + FVector(2.3 + 7.9 * K, 6.1 + 13.7 * K, 8.8 + 3.1 * K));
					};
					return (Wander * ((1.0 - Fk) * MeanderAt(K0) + Fk * MeanderAt(K0 + 1)) + Swing * ((1.0 - Fk) * SwingAt(K0) + Fk * SwingAt(K0 + 1))) / Norm;
				};
				const double Meander = MeanderOf(BestP);
				const double Side = BestTan.X * -BestP.Y - BestTan.Y * -BestP.X;
				// Its level: its cells', falling along it in the eight pieces its record keeps under the land it crosses (or
				// straight); by a lake, the lake's as it nears it, coming in or going out; into the sea, no higher than the land
				// about its mouth stands, so it comes down to the sea's as the land does.
				uint64 Record = 0;
				const bool bHasRecord = RiverRecord(C, Record), bRecord = bHasRecord && Surface[C] > Surface[R];
				const uint32 RecFall = bRecord ? RiverFall(C) : 0u;
				const double RecHalfT = RecFall ? RiverFallHalfT(C) : 0.0, RecReach = RecFall ? RiverReachCm(C) : 0.0;
				double Level = bRecord ? RecordLevel(Record, Surface[C], Surface[R], Tl, RecFall, RecHalfT, RecReach) : FMath::Lerp((double)Surface[C], (double)Surface[R], Tl);
				// (By a lake, the river's own level: the carve has it at the lake's where its course is in the lake's water, and
				// held to it where it passes beside.)
				// (Beside a fall, the levels just above and below it: out past its channel its valley's floor is cut down to
				// the one and filled up to the other, each coming back to the river's own over twice its floodplain's width, or
				// five times the fall's height (no steeper than a valley's side), away from the line across the valley through
				// the fall (straight, as a bend would crowd the course's own measure on its inside); and the land between is left
				// as it is. So the land's own scarp stands across the valley where the land has it, and only about its channel
				// does the floor step with the river. Above the fall the river is at the upper level and below it under the
				// lower, so each comes in on its own side.)
				double OverHi = 0.0, UnderLo = 0.0;
				if (const uint32 Fl = RecFall)
				{
					const double ReachC = RecReach, HalfT = RecHalfT;
					const double Tf = (((Fl >> 8) & 7) + (Fl & 0xFF) / 256.0) / 8.0, Hw = 2.0 * HalfT;
					const double Above = RecordLevel(Record, Surface[C], Surface[R], Tf - Hw, Fl, HalfT, ReachC);
					const double Below = RecordLevel(Record, Surface[C], Surface[R], Tf + Hw, Fl, HalfT, ReachC);
					const double S = FMath::Max(2.0 * LandFloodplainCm(LandRiverWidthCm(DischargeM3s(C))), 5.0 * (Above - Below));
					const FVector2D FallP = LandCatmull2(Pu, Pc, Pr, Prr, Tf);
					const FVector2D FallWay = (LandCatmull2(Pu, Pc, Pr, Prr, FMath::Min(Tf + 1.0e-3, 1.0)) - LandCatmull2(Pu, Pc, Pr, Prr, FMath::Max(Tf - 1.0e-3, 0.0))).GetSafeNormal();
					const double Along = FVector2D::DotProduct(-FallP, FallWay);
					OverHi = FMath::Max(Above - Level, 0.0) * (1.0 - FMath::SmoothStep(0.0, S, Along));
					UnderLo = FMath::Max(Level - Below, 0.0) * (1.0 - FMath::SmoothStep(0.0, S, -Along));
				}
				const bool bMouth = RR < 0 && Surface[R] <= 0.f;
				// (The land about its mouth as a delta has built it.)
				const double Coast = FMath::Max(GroundCm + FanRaise, 0.0);
				if (bMouth) { Level = FMath::Min(Level, Coast); }
				// (Past its delta's apex, across the plain its sediment built, no higher than the plain less its banks.)
				if (FanK >= 0) { Level = FMath::Lerp(Level, FMath::Min(Level, Fans[FanK].Lw), FMath::SmoothStep(Fans[FanK].Ta, Fans[FanK].Ta + 0.02, T) * Fans[FanK].Lod); }
				const double SignedAcross = (Side >= 0.0 ? Dist : -Dist) - Meander;
				// Its delta's distributaries: each parts from the river's own channel where it does, turning out from it, ever
				// further, to its own side, and winding as the river does; half the river's width and three fifths its depth,
				// at the plain's level less its banks, with banks of their own up to the plain; coming in from nothing where it
				// parts, and giving out to the plain, not to a groove, where the land it was built over stands higher, or where
				// it is too fine to be seen.
				if (FanK >= 0)
				{
					const FFan& Fn = Fans[FanK];
					// (Read along its course carried on past its end, straight on the way it came, out to its lobe's edge.)
					const FNear Far = NearestOn(Ext > 0.0 ? 12 : 8);
					const double SignedFar = (Far.Tan.X * -Far.P.Y - Far.Tan.Y * -Far.P.X >= 0.0 ? Far.Dist : -Far.Dist) - MeanderOf(Far.P);
					const double Past = (Far.T - Fn.Ta) * ReachLen;
					// The river itself run on past the cell it drains to, across the plain to the sea, with banks up to the plain.
					// (Each of its channels cut no deeper than it fades to, into the ground that is there, so one that gives out
					// where the land stands over the plain leaves that land as it is.)
					const double LodMain = (1.0 - FMath::SmoothStep(Wd, 2.0 * Wd, Asked)) * Fn.Lod;
					const double OnPlain = 1.0 - FMath::SmoothStep(Fn.PlainH + 100.0, Fn.PlainH + 300.0, Fn.Pre);
					const double Ground = G;
					if (Far.T > 0.98 && LodMain > 0.0)
					{
						const double Ratio = FMath::Abs(SignedFar) / (0.5 * Wd);
						const double Kbm = 20.0 * FMath::Max(Fn.Target - Fn.Lw, 100.0) / (0.5 * Wd);
						if (Ratio < 1.0 + Kbm)
						{
							const double Deep = LodMain * Fn.Share * OnPlain * FMath::SmoothStep(0.98, 1.0, Far.T);
							const double Prof = Ratio < 1.0 ? Fn.Lw - Dp * (1.0 - Ratio * Ratio) : Fn.Lw + (Fn.Target - Fn.Lw) * FMath::SmoothStep(1.0, 1.0 + Kbm, Ratio);
							Bed = FMath::Min(Bed, Ground - FMath::Max(Ground - Prof, 0.0) * Deep);
							if (Ratio < 1.0)
							{
								W.River = FMath::Max(W.River, (float)((1.0 - Ratio) * Deep));
								// (Its water wherever its bed is cut at all, weighing in as it comes in: no dry groove.)
								if (LodMain > 0.5 && Deep > 0.0) { const double Wl = FMath::Square(1.0 - Ratio) * Deep; LevelSum += Wl * Fn.Lw; LevelWt += Wl; bChannel = true; }
							}
						}
					}
					double Part[5], Turn[5];
					const int32 NExtra = Distributaries(C, DischargeM3s(C), Fn.Rd, Part, Turn);
					const double We = FMath::Max(0.5 * Wd, 2000.0), De = 0.6 * Dp, Hc = Hash01((uint32)C, 0u);
					const double LodCh = (1.0 - FMath::SmoothStep(We, 2.0 * We, Asked)) * Fn.Lod;
					const double Kb = 20.0 * Fn.Bank / (0.5 * We);
					for (int32 k = 0; k < NExtra && LodCh > 0.0; ++k)
					{
						const double Ds = Past - Part[k];
						if (Ds <= 0.0) { continue; }
						const double Off = FMath::Tan(Turn[k]) * Ds * FMath::SmoothStep(0.0, 0.3 * Fn.Rd, Ds);
						const double Wig = We * (1.6 * SlonkTerrain::Noise3(FVector(Past / (11.0 * We), 3.1 + k, 5.7 * Hc)) + 1.2 * SlonkTerrain::Noise3(FVector(Past / (40.0 * We), 8.3 + k, 2.9 * Hc))) * FMath::SmoothStep(0.0, 8.0 * We, Ds);
						const double Ratio = FMath::Abs(SignedFar - Off - Wig) / (0.5 * We);
						if (Ratio >= 1.0 + Kb) { continue; }
						const double Deep = LodCh * OnPlain * FMath::SmoothStep(0.0, 4.0 * We, Ds);
						const double Prof = Ratio < 1.0 ? Fn.Lw - De * (1.0 - Ratio * Ratio) : Fn.Lw + (Fn.Target - Fn.Lw) * FMath::SmoothStep(1.0, 1.0 + Kb, Ratio);
						Bed = FMath::Min(Bed, Ground - FMath::Max(Ground - Prof, 0.0) * Deep);
						if (Ratio < 1.0)
						{
							W.River = FMath::Max(W.River, (float)((1.0 - Ratio) * Deep));
							if (LodCh > 0.5 && Deep > 0.0) { const double Wl = FMath::Square(1.0 - Ratio) * Deep; LevelSum += Wl * Fn.Lw; LevelWt += Wl; bChannel = true; }
						}
					}
				}
				Reaches[NumReaches++] = { FMath::Abs(SignedAcross), Dist, Level, Wd, Dp,
					1.0 - FMath::SmoothStep(LandValleyFull * CellCm, LandValleyEnd * CellCm, Dist), bMouth ? Coast : -1.0,
					bHasRecord ? RecordFillSlope(Record) : LandValleySlope, Beyond, Level + OverHi, Level - UnderLo };
			}
		}
		// Each river's valley the land is held to: its floodplain at its level and the valley's sides rising and falling from
		// the floodplain's edge at the valley's slope, the land cut down where it stands over that and filled where it lies
		// under it (where the river's water must stand over the land, by a lake, the fill's side is as gentle as its record
		// says, sized to meet the land well inside its valley; and a fill fades out as the land falls to the sea), and left as
		// it is beyond (exactly: the crease where a side meets the land is rounded only as much as half the side's own rise,
		// so a floodplain is never lifted). It fades out with distance from the river by half a cell;
		// coarse samples leave a valley finer than them as it was; inside a lake a valley only cuts. Where
		// valleys overlap, each one's change counts as much as it is and as near as its river is: the nearest river's valley
		// wins, one valley alone has its way exactly, and the land runs on smoothly however the rivers lie about it.
		const double G0 = G;
		double Pull = 0.0, PullWt = 0.0;
		for (int32 r = 0; r < NumReaches; ++r)
		{
			const FReach& Rc = Reaches[r];
			const double Plain = LandFloodplainCm(Rc.Wd);
			// (At a mouth its banks fall to nothing where the land about it falls to the sea; at a lake, as it nears the lake.)
			const double Bank = (0.3 * Rc.Dp + 30.0) * (Rc.Coast >= 0.0 ? FMath::SmoothStep(0.0, 4.0 * (0.3 * Rc.Dp + 30.0), Rc.Coast) : 1.0) * (1.0 - Lakeward);
			// (On a delta's plain, no river's floodplain lower than the plain, or than its front where it falls into the sea:
			// each valley there cuts only its channel into it, rising from the channel's edge to the plain as its banks would,
			// by each delta's own share there.)
			const double Floor0 = Rc.Level + Bank * FMath::SmoothStep(0.5 * Rc.Wd, 0.5 * Rc.Wd + 20.0 * FMath::Max(Bank, 1.0), Rc.Across);
			double Floor = Floor0;
			for (int32 k = 0; k < NumFans; ++k)
			{
				const double Up = FMath::Max(Fans[k].Target - Rc.Level, 0.0);
				const double Hold = Rc.Level + Up * FMath::SmoothStep(0.5 * Rc.Wd, 0.5 * Rc.Wd + 20.0 * FMath::Max(Up, 100.0), Rc.Across);
				Floor = FMath::Max(Floor, FMath::Lerp(Floor0, FMath::Max(Floor0, Hold), Fans[k].Share));
			}
			// (Beside a fall, out past its channel: cut down to the floor above it and filled up to the one below it.)
			const double PastChannel = FMath::SmoothStep(Rc.Wd, 3.0 * Rc.Wd, Rc.Across);
			const double FloorHi = Floor + (Rc.LevelHi - Rc.Level) * PastChannel, FloorLo = Floor - (Rc.Level - Rc.LevelLo) * PastChannel;
			// (A gentle fill's side is its own reach's: it falls gently out across its course, and past either end of the
			// course at the valley's own slope, so it does not spread over the next reach's valley.)
			const double Perp = FMath::Sqrt(FMath::Max(Rc.Off * Rc.Off - Rc.Beyond * Rc.Beyond, 0.0));
			const double Rise = LandValleySlope * FMath::Max(Rc.Off - Plain, 0.0);
			const double RiseF = Rc.FillS * FMath::Max(Perp - Plain, 0.0) + LandValleySlope * Rc.Beyond;
			const double K = FMath::Min(0.2 * Plain, 0.5 * Rise), KF = FMath::Min(0.2 * Plain, 0.5 * RiseF);
			// (Inside a lake its valley only cuts: it fills nothing, which would raise the lake's bed over its water. Where the land falls to the sea, a fill fades over half its own height above it: the river's
			// valley stops at the sea, and a floodplain held up to its edge would stand there as a cliff.)
			const double Cut = LandSoftMin(G0, FloorHi + Rise, K);
			const double Filled = -LandSoftMin(-Cut, -(FloorLo - RiseF), KF);
			// (Only a fill's sides past its floodplain fade so, as the sea's cells come to share the place with the land's,
			// over a few kilometres to the coast: under its channel and its floodplain it stands, or its water would stand
			// over the faded ground.)
			const double Coast = FMath::Lerp(1.0, 1.0 - FMath::SmoothStep(0.2, 0.5, SeaShare), FMath::SmoothStep(Plain, 2.0 * Plain, Rc.Off));
			const double Held = FMath::Lerp(Cut + (Filled - Cut) * Coast, Cut, InLake);
			// (A valley as wide as it reaches here: its floodplain and its sides out to the land about it.)
			const double Reach = Plain + (G0 > FloorHi ? (G0 - FloorHi) / LandValleySlope : FMath::Max(FloorLo - G0, 0.0) / Rc.FillS);
			const double Wt = (1.0 - FMath::SmoothStep(2.0 * Reach, 4.0 * Reach, Asked)) * Rc.Fade;
			const double Change = (Held - G0) * Wt;
			// (How near, in its own floodplain's widths: inside its floodplain a river's valley is all but its alone.)
			const double Near = Rc.Off / Plain;
			// (Beside a fall, land its valley leaves as it is still has its say, as much as the river's own floor would have
			// changed it: or a valley further off would have its way there.)
			double Keep = 0.0;
			if (FloorHi != Floor || FloorLo != Floor)
			{
				const double CutP = LandSoftMin(G0, Floor + Rise, K);
				const double FilledP = -LandSoftMin(-CutP, -(Floor - RiseF), KF);
				Keep = FMath::Abs(FMath::Lerp(CutP + (FilledP - CutP) * Coast, CutP, InLake) - G0) * Wt;
			}
			const double Say = FMath::Max(FMath::Abs(Change), Keep) / (0.01 + Near * Near * Near * Near);
			Pull += Change * Say; PullWt += Say;
			const double OnPlain = (1.0 - FMath::SmoothStep(Plain, 2.0 * Plain, Rc.Off)) * Wt * (1.0 - InLake);
			Valley = FMath::Max(Valley, OnPlain);
			ShoreLevel += Rc.Level * OnPlain; ShoreWt += OnPlain;
			// Its channel, cut into the floor: a parabola to its depth across its width, its water at its level. Not cut
			// where the sample is coarser than the river.
			const double LodChannel = (1.0 - FMath::SmoothStep(Rc.Wd, 2.0 * Rc.Wd, Asked)) * Rc.Fade;
			const double Ratio = Rc.Across / (0.5 * Rc.Wd);
			if (LodChannel > 0.0 && Ratio < 1.0 && InLake < 0.5)
			{
				Bed = FMath::Min(Bed, Rc.Level - Rc.Dp * (1.0 - Ratio * Ratio) * LodChannel);
				W.River = FMath::Max(W.River, (float)((1.0 - Ratio) * LodChannel));
				// (Where channels overlap, their water's levels blend, by how near each one's middle it is: one channel alone
				// keeps its own, and a stream falling into a river ramps down to it rather than standing as a wall.)
				if (LodChannel > 0.5) { const double Wl = FMath::Square(1.0 - Ratio); LevelSum += Wl * Rc.Level; LevelWt += Wl; bChannel = true; }
			}
		}
		if (PullWt > 0.0) { G = G0 + Pull / PullWt; }
		if (LevelWt > 0.0) { RiverLevel = LevelSum / LevelWt; }
	}
	if (Bed < TNumericLimits<double>::Max()) { G = FMath::Min(G, Bed); }
	W.GroundCm = G;
	W.Banks = (float)Valley;
	if (bChannel && G < RiverLevel) { W.bWater = true; W.LevelCm = RiverLevel; }
	// The lake over it all where the ground lies under its level.
	W.Lake = (float)LakeMask;
	// (Where a river comes into it, its water stands at the river's level, which comes down to the lake's as it nears it.)
	if (LakeMask > LakeEdge && G < LakeLevel && GLake < LakeLevel) { W.LevelCm = W.bWater ? FMath::Max(W.LevelCm, LakeLevel) : LakeLevel; W.bWater = true; }
	// The level of the water beside it, where it is land on a lake's shore or a river's floodplain: the refinement's fine
	// detail thins out toward it, as it does toward the sea's.
	// (The lake's level comes in over the band where its cells give out, so the detail does not change at a line there;
	// and where a floodplain lies by the lake as well, the higher of the two waters' levels, so neither has a dry hollow
	// under it at its edge.)
	if (!W.bWater)
	{
		const double PlainLevel = ShoreWt > 0.0 ? ShoreLevel / ShoreWt : W.ShoreCm;
		if (LakeMask > 0.0)
		{
			const double ByLake = FMath::Lerp(PlainLevel, LakeLevel, FMath::SmoothStep(0.0, LakeEdge, LakeMask));
			W.ShoreCm = ShoreWt > 0.0 ? FMath::Max(ByLake, PlainLevel) : ByLake;
		}
		else if (ShoreWt > 0.0) { W.ShoreCm = PlainLevel; }
	}
	return W;
}

void SlonkLand::CarveRivers(FLandModel& M, const FPlanetTerrainParams& P)
{
	M.RiverKnots.Reset();
	M.RiverFalls.Reset();
	M.MouthCells.Reset();
	M.MouthRecords.Reset();
	if (!M.HasWater() || M.NumRiverCells == 0 || P.bAirless || M.RiverBits.Num() == 0) { return; }
	const int32 N = M.N, NC = 6 * N * N;
	const double CellCm = M.RadiusCm * UE_DOUBLE_PI / (2.0 * N);
	constexpr double LakeEdge = FLandModel::LakeEdge;
	constexpr float NoLand = 1.0e30f;

	// The land as the wear left it, without its water (the field and the model's change alone: a model without WaterNear
	// is not read for water), as WaterAt's ground is at the full detail; the sea counts as its level.
	TSharedRef<FLandModel, ESPMode::ThreadSafe> Worn = MakeShared<FLandModel, ESPMode::ThreadSafe>();
	Worn->N = M.N; Worn->Delta = M.Delta; Worn->Rock = M.Rock; Worn->Mips = M.Mips;
	Worn->DeltaStep = M.DeltaStep; Worn->RadiusCm = M.RadiusCm; Worn->bAnyDelta = M.bAnyDelta;
	FPlanetTerrainParams Pd = P;
	Pd.Land = Worn;
	auto DryAt = [&Pd](const FVector& D) { return FMath::Max(SlonkTerrain::SampleStructure(Pd, D, 0.0).HeightCm, 0.0); };
	auto DirOf = [&M, N](int32 X) { const int32 NN = N * N, Fc = X / NN, Rr = X - Fc * NN; return M.CellDir(Fc, Rr % N, Rr / N); };
	auto IsRiverCell = [&M](int32 X) { return X >= 0 && (M.RiverBits[X >> 6] & (1ull << (X & 63))) != 0; };
	auto IsLakeCell = [&M](int32 X) { return X >= 0 && M.Lake[X] >= 100.f; };

	// ---- each river cell's reach to the cell it drains to: its stations, about every 500 m (eight to a piece) ----
	TArray<int32> Cells, Slot, First, Num;
	Cells.Reserve(M.NumRiverCells);
	Slot.Init(-1, NC);
	for (int32 C = 0; C < NC; ++C) { if (IsRiverCell(C)) { Slot[C] = Cells.Num(); Cells.Add(C); } }
	const int32 NR = Cells.Num();
	First.SetNumUninitialized(NR + 1);
	Num.SetNumUninitialized(NR);
	TArray<double> Length;
	Length.SetNumUninitialized(NR);
	First[0] = 0;
	for (int32 i = 0; i < NR; ++i)
	{
		const int32 C = Cells[i], R = M.DownOf(C);
		Length[i] = FMath::Acos(FMath::Clamp(FVector::DotProduct(DirOf(C), DirOf(R)), -1.0, 1.0)) * M.RadiusCm;
		Num[i] = 8 * FMath::Clamp(FMath::CeilToInt32(Length[i] / 4.0e5), 1, 64);
		First[i + 1] = First[i] + Num[i] + 1;
	}
	// The least land at each station (along its course, and on even stations across its floodplain to its edges; none in
	// a lake's water, which the lake governs), and whether the station lies in a lake's water. And for each reach the
	// highest lake whose water its course or floodplain passes into, and the last station where it does: the river is
	// held at that lake's level until past it (a river carved under a lake beside it would have the lake's water stand
	// over its valley as a wall).
	TArray<float> Land, Course;
	TArray<uint8> InLake;
	TArray<double> HoldLevel, SideLevel;
	TArray<int32> HoldLast, SideLast;
	Land.SetNumUninitialized(First[NR]);
	Course.SetNumUninitialized(First[NR]);
	InLake.SetNumZeroed(First[NR]);
	HoldLevel.Init(-1.0, NR);
	HoldLast.Init(-1, NR);
	SideLevel.Init(-1.0, NR);
	SideLast.Init(-1, NR);
	// (And the highest lake each of its eight pieces passes in or beside: each is held only at the levels of the lakes it
	// passes at and after it, not one upstream it has left behind.)
	TArray<double> HoldPiece, SidePiece;
	HoldPiece.Init(-1.0, NR * 8);
	SidePiece.Init(-1.0, NR * 8);
	// (And the level of the lowest lake whose water its course is in, in each of its eight pieces: the river no higher there.)
	TArray<double> InCap;
	InCap.Init(TNumericLimits<double>::Max(), NR * 8);
	auto PlainOf = [&M](int32 C)
	{
		const int32 R = M.DownOf(C), RR = M.DownOf(R);
		const bool bStem = RR >= 0 && M.UpOf(R) == C && M.IsRiver(R);
		return LandFloodplainCm(LandRiverWidthCm(FMath::Max(M.DischargeM3s(C), bStem ? M.DischargeM3s(R) : 0.0)));
	};
	auto SideOf = [&M](int32 C, double T, const FVector& Mid)
	{
		return FVector::CrossProduct(Mid, M.RiverPoint(C, T < 0.5 ? T + 0.01 : T - 0.01) - Mid).GetSafeNormal(1.0e-30);
	};
	ParallelFor(NR, [&](int32 i)
	{
		const int32 C = Cells[i], n = Num[i];
		const double Plain = PlainOf(C);
		for (int32 j = 0; j <= n; ++j)
		{
			const double T = (double)j / n;
			const FVector Mid = M.RiverPoint(C, T);
			// (In a lake's water: where its water may stand, over land under its level; its shore over it is land.)
			double LakeLv = 0.0;
			const double Here = DryAt(Mid);
			const bool bIn = M.LakeMaskAt(Mid, &LakeLv) > LakeEdge && Here < LakeLv;
			const int32 Piece = FMath::Min(j / FMath::Max(n / 8, 1), 7);
			if (bIn) { HoldLevel[i] = FMath::Max(HoldLevel[i], LakeLv); HoldLast[i] = j; HoldPiece[i * 8 + Piece] = FMath::Max(HoldPiece[i * 8 + Piece], LakeLv); }
			if (bIn) { double& Cp = InCap[i * 8 + FMath::Min(j / FMath::Max(n / 8, 1), 7)]; Cp = FMath::Min(Cp, LakeLv); }
			// (A station in a lake's water stands for land at the lake's level: a river crossing it is brought down to it, and
			// the cells it runs on to with it.)
			double Lo = bIn ? LakeLv : Here;
			if (j % 2 == 0)
			{
				const FVector Side = SideOf(C, T, Mid);
				for (const double Fr : { -1.0, -0.5, 0.5, 1.0 })
				{
					const FVector Ds = (Mid + Side * (Fr * Plain / M.RadiusCm)).GetSafeNormal();
					double SideLv = 0.0;
					const double There = DryAt(Ds);
					if (M.LakeMaskAt(Ds, &SideLv) <= LakeEdge || There >= SideLv) { Lo = FMath::Min(Lo, There); }
					else { SideLevel[i] = FMath::Max(SideLevel[i], SideLv); SideLast[i] = j; SidePiece[i * 8 + Piece] = FMath::Max(SidePiece[i * 8 + Piece], SideLv); }
				}
			}
			Land[First[i] + j] = (float)FMath::Min(Lo, (double)NoLand);
			Course[First[i] + j] = bIn ? NoLand : (float)Here;
			InLake[First[i] + j] = bIn ? 1 : 0;
		}
	}, EParallelForFlags::BackgroundPriority);

	// ---- the order the water runs in: every cell after all that drain to it (Down falls strictly, so it has no loop) ----
	TArray<int32> Order, InDeg;
	InDeg.SetNumZeroed(NC);
	for (int32 C = 0; C < NC; ++C) { const int32 R = M.DownOf(C); if (R >= 0) { ++InDeg[R]; } }
	Order.Reserve(NC);
	for (int32 C = 0; C < NC; ++C) { if (InDeg[C] == 0) { Order.Add(C); } }
	for (int32 h = 0; h < Order.Num(); ++h)
	{
		const int32 R = M.DownOf(Order[h]);
		if (R >= 0 && --InDeg[R] == 0) { Order.Add(R); }
	}
	InDeg.Empty();

	// ---- the levels at the cells' middles ----
	// A lake's outlet spills to a cell held at its lake's level, never lowered: every lake's, a small one's too whose outflow
	// is no river yet. But no higher than that cell's own, nor than the least land its outflow crosses past the lake's water:
	// a lake's lip may lie between its cells, the land falling away past it, and its river with it.
	TArray<double> Node;
	Node.SetNumUninitialized(NC);
	for (int32 C = 0; C < NC; ++C) { Node[C] = M.Surface[C]; }
	auto LeastLand = [&](int32 i)
	{
		float Lo = NoLand;
		for (int32 j = First[i]; j < First[i + 1]; ++j) { Lo = FMath::Min(Lo, Land[j]); }
		return (double)Lo;
	};
	// (A lake cell carrying no river to it holds it only where none of the lake's rivers reaches it: the river's is the way
	// its water runs out.)
	TMap<int32, double> Spills;
	for (int32 Pass = 0; Pass < 2; ++Pass)
	{
		TSet<int32> ByRiver;
		for (const TPair<int32, double>& Sp : Spills) { ByRiver.Add(Sp.Key); }
		for (int32 C = 0; C < NC; ++C)
		{
			if (!IsLakeCell(C) || IsRiverCell(C) != (Pass == 0)) { continue; }
			const int32 R = M.DownOf(C);
			if (!IsRiverCell(R) || IsLakeCell(R) || (Pass == 1 && ByRiver.Contains(R))) { continue; }
			const double Past = IsRiverCell(C) ? LeastLand(Slot[C]) : (double)NoLand;
			double& S = Spills.FindOrAdd(R, -1.0);
			S = FMath::Max(S, FMath::Min(FMath::Min((double)M.Surface[C], (double)M.Surface[R]), Past));
		}
	}
	auto SpillOf = [&Spills](int32 X) { const double* S = Spills.Find(X); return S ? *S : -1.0; };
	// (A reach is held too where only its floodplain passes into a lake's water: its valley would be cut under the lake's
	// water. But not a lake's outflow, nor the reach on from the cell a lake spills to: past its lip it falls away, and a
	// lake's water stands only over the land itself under its level, so its valley cut by the lip is the river's.)
	for (int32 i = 0; i < NR; ++i)
	{
		if (SideLast[i] < 0 || IsLakeCell(Cells[i]) || SpillOf(Cells[i]) >= 0) { continue; }
		HoldLevel[i] = FMath::Max(HoldLevel[i], SideLevel[i]);
		HoldLast[i] = FMath::Max(HoldLast[i], SideLast[i]);
		for (int32 p = 0; p < 8; ++p) { HoldPiece[i * 8 + p] = FMath::Max(HoldPiece[i * 8 + p], SidePiece[i * 8 + p]); }
	}
	auto IsFree = [&](int32 X) { return IsRiverCell(X) && !IsLakeCell(X); };
	auto LevelOf = [&](int32 X) { return IsFree(X) ? Node[X] : (double)M.Surface[X]; };
	// From the sources down: each cell no higher than the least land on any reach that runs into it (each reach's own land
	// carried down with it: a river that crosses a dip is lowered into it, and stays down until the land falls below it).
	for (const int32 C : Order)
	{
		if (!IsRiverCell(C)) { continue; }
		const int32 R = M.DownOf(C);
		const double Arrive = FMath::Min(IsLakeCell(C) ? (double)M.Surface[C] : Node[C], LeastLand(Slot[C]));
		if (IsFree(R)) { Node[R] = FMath::Min(Node[R], Arrive); }
	}
	// From the sea up: no cell lower than what it runs into (a lake, the cell a lake spills to, the sea), so none runs uphill.
	for (int32 h = Order.Num() - 1; h >= 0; --h)
	{
		const int32 C = Order[h];
		if (!IsFree(C)) { continue; }
		Node[C] = FMath::Max(FMath::Max(Node[C], LevelOf(M.DownOf(C))), FMath::Max(FMath::Max(SpillOf(C), 0.0), FMath::Min(HoldLevel[Slot[C]], (double)M.Surface[C])));
	}
	TArray<double> NodeB;
	NodeB.SetNumUninitialized(NR);
	for (int32 i = 0; i < NR; ++i) { NodeB[i] = Node[Cells[i]]; }

	// ---- each reach's fall: the highest eight straight pieces under the least land seen since it set out, from the sea up
	// (a cell lowered by its own reach's fit is fitted to by the reaches into it after) ----
	TArray<double> Fit;
	Fit.SetNumUninitialized(NR * 9);
	TArray<uint32> Falls;
	Falls.SetNumZeroed(NR);
	// (And the level each fall drops to, where its ramp down the rest of its piece begins.)
	TArray<double> FallTop;
	FallTop.SetNumZeroed(NR);
	TArray<double> Run;
	for (int32 h = Order.Num() - 1; h >= 0; --h)
	{
		const int32 C = Order[h];
		if (!IsRiverCell(C)) { continue; }
		const int32 i = Slot[C], R = M.DownOf(C), n = Num[i], Seg = n / 8;
		const bool bLakeC = IsLakeCell(C);
		const double A = bLakeC ? (double)M.Surface[C] : Node[C], B = LevelOf(R);
		const double NodeBR = IsFree(R) ? NodeB[Slot[R]] : (double)M.Surface[R];
		const double L = FMath::Max(Length[i], 1.0);
		// (No piece steeper than twice the reach's own fall, or 1 in 25.)
		const double Smax = FMath::Max(2.0 * (NodeB[i] - NodeBR) / L, 0.04);
		double F[9];
		F[8] = B;
		if (bLakeC && B >= A - 1.0)
		{
			// Out of a lake: at the lake's level all the way to the cell it spills to.
			for (int32 k = 0; k < 8; ++k) { F[k] = A; }
		}
		else
		{
			// (Each knot held at the highest lake its reach passes from there on: a station's lake holds the piece it is in
			// and the knot past it.)
			double HoldAt[8];
			{
				double Run2 = -1.0;
				for (int32 k = 7; k >= 0; --k)
				{
					Run2 = FMath::Max(Run2, HoldPiece[i * 8 + k]);
					HoldAt[k] = Run2;
				}
				for (int32 k = 7; k >= 1; --k) { HoldAt[k] = FMath::Max(HoldAt[k], HoldPiece[i * 8 + k - 1]); }
			}
			// (Where in its piece a fall is, on the disk's 256th steps, rounded down so no station past it comes before it: the
			// fit's ramp past it is fitted from there.)
			auto UfOf = [Seg](double At, int32 Fk) { return FMath::Clamp(FMath::FloorToInt32((At - Fk * Seg) / Seg * 256.0 + 1.0e-9), 1, 255) / 256.0; };
			// The fit, held at the lakes' levels to the knot HoldKk, and with a fall in piece FallK just past station FallJ:
			// over that piece the river runs at its upper knot's level to the fall (no higher than the least land above it),
			// falls there as far as keeps it under the land past it (OutH), and runs on down from there to its lower knot.
			auto FitWith = [&](int32 HoldKk, int32 FallK, int32 FallJ, double FallAtJ, double (&Fo)[9], double& OutH)
			{
				OutH = 0.0;
				Fo[8] = B;
				Run.SetNumUninitialized(n + 1);
				double Least = A;
				for (int32 j = 0; j <= n; ++j)
				{
					if (HoldKk < 0 || j > HoldKk * Seg)
					{
						const float Lj = Land[First[i] + j];
						if (Lj < NoLand) { Least = FMath::Min(Least, (double)Lj); }
					}
					Run[j] = FMath::Max(Least, B);
				}
				for (int32 k = 7; k >= 0; --k)
				{
					if (k <= HoldKk) { Fo[k] = FMath::Max(HoldAt[k] >= 0.0 ? FMath::Min(FMath::Max(HoldAt[k], B), A) : Fo[k + 1], Fo[k + 1]); continue; }
					if (k == FallK) { Fo[k] = FMath::Clamp(Run[FMath::Clamp(FallJ, k * Seg, n)], Fo[k + 1], FMath::Max(A, Fo[k + 1])); continue; }
					double Hi = Run[k * Seg];
					for (int32 j = k * Seg + 1; j < (k + 1) * Seg; ++j)
					{
						const double U = (double)(j - k * Seg) / Seg;
						Hi = FMath::Min(Hi, (Run[j] - Fo[k + 1] * U) / (1.0 - U));
					}
					Fo[k] = FMath::Clamp(Hi, Fo[k + 1], Fo[k + 1] + Smax * L / 8.0);
				}
				// (A lake's level, and the level a lake spills at, are never lowered.)
				if (bLakeC || SpillOf(C) >= 0.0) { Fo[0] = A; }
				// (The last piece no steeper than the reach as a whole: the cell it runs into is met as its other reaches meet
				// it; a stream joining a river that is not its own main stem comes in at its level over its last eighth, as a
				// stream graded to the river it joins does, rather than falling into its channel; and then each piece above it
				// no steeper than the most again, the reach brought down further where it must; its fall's piece as it is.)
				if (HoldKk < 7)
				{
					const bool bJoins = IsFree(R) && M.UpOf(R) != C;
					if (FallK != 7) { Fo[7] = FMath::Min(Fo[7], bJoins ? Fo[8] : Fo[8] + (Fo[0] - Fo[8]) / 8.0); }
					for (int32 k = 6; k > HoldKk; --k) { if (k != FallK) { Fo[k] = FMath::Min(Fo[k], Fo[k + 1] + Smax * L / 8.0); } }
					if (!(bLakeC || SpillOf(C) >= 0.0) && FallK != 0) { Fo[0] = FMath::Min(Fo[0], Fo[1] + Smax * L / 8.0); }
				}
				// (Where its course is in a lake's water, from the start of the piece it is in on: at that lake's level, never
				// over it; and the pieces above the first it so comes down in no steeper than the most again, the reach brought
				// down further where it must. Its own cell's level, a lake's or the one a lake spills to, as it is.)
				int32 CapFrom = -1;
				// (A piece's start no higher than the lowest lake its course has been in by the end of that piece.)
				double Cap = InCap[i * 8];
				for (int32 k = 1; k <= 7; ++k)
				{
					Cap = FMath::Min(Cap, InCap[i * 8 + k]);
					const double Lv = FMath::Max(Cap, B);
					if (Fo[k] > Lv + 1.0) { Fo[k] = Lv; if (CapFrom < 0) { CapFrom = k; } }
				}
				if (CapFrom > 0)
				{
					for (int32 k = CapFrom - 1; k >= 1; --k) { if (k != FallK) { Fo[k] = FMath::Min(Fo[k], Fo[k + 1] + Smax * L / 8.0); } }
					if (!bLakeC && SpillOf(C) < 0.0 && FallK != 0) { Fo[0] = FMath::Min(Fo[0], Fo[1] + Smax * L / 8.0); }
				}
				for (int32 k = 1; k <= 8; ++k) { Fo[k] = FMath::Min(Fo[k], Fo[k - 1]); }
				if (FallK >= 0)
				{
					const double Uf = UfOf(FallAtJ, FallK), Top = Fo[FallK], Bot = Fo[FallK + 1];
					double Hf = 0.0;
					for (int32 j = FallJ + 1; j <= (FallK + 1) * Seg && j <= n; ++j)
					{
						const double Wr = FMath::Clamp(((double)(j - FallK * Seg) / Seg - Uf) / FMath::Max(1.0 - Uf, 1.0e-6), 0.0, 1.0);
						if (Wr < 1.0) { Hf = FMath::Max(Hf, Top - (Run[j] - Bot * Wr) / (1.0 - Wr)); }
					}
					OutH = FMath::Clamp(Hf, 0.0, Top - Bot);
				}
			};
			// (Out of a lake to lower ground, or past one beside it: at the lake's level to the first piece's end past its
			// last station in or beside the lake's water.)
			const int32 HoldCeil = HoldLast[i] >= 0 ? FMath::Min((HoldLast[i] + Seg - 1) / Seg, 7) : -1;
			int32 HoldK = HoldCeil, FallK = -1, FallJ = -1;
			double FallH = 0.0, FallAtJ = 0.0;
			bool bFallLip = false;
			FitWith(HoldCeil, -1, -1, 0.0, F, FallH);
			// (Where, between two stations, a fall's water leaves its upper level: at the first place along its course, read
			// at sixteenths of the way, out of a lake's water where the land lies a metre and more under that level.)
			auto FallPlace = [&](int32 J0, int32 J1, double Level)
			{
				for (int32 s2 = 1; s2 <= 16 * (J1 - J0); ++s2)
				{
					const FVector D = M.RiverPoint(C, (J0 + s2 / 16.0) / n);
					double Lv = 0.0;
					const double H = DryAt(D);
					if (M.LakeMaskAt(D, &Lv) > LakeEdge && H < Lv) { continue; }
					if (H < Level - 100.0) { return J0 + (s2 - 0.5) / 16.0; }
				}
				return J0 + 0.5;
			};
			// (A fall no higher than the land falls across it: how far its water drops from its water's width (20 m at the
			// least) above it to as far below it, against the highest land along its course before it and the lowest past it,
			// out a 32nd of its reach; with the knots' and the share's steps on the disk allowed for (its window read as the
			// height rounded up on the disk draws it). A fall the land has, not one the carve makes. And far enough from its
			// reach's ends, past it and, over a scarp, before it, for the valley beside it to come back to the river's floor
			// within its own reach, as WaterAt brings it back: over twice its floodplain's width, or five times the fall's
			// height, straight from the line across the valley through it, with a tenth to spare.)
			const double HalfT = M.RiverFallHalfT(C);
			const double Plain2 = 2.0 * LandFloodplainCm(LandRiverWidthCm(M.DischargeM3s(C)));
			auto FallFits = [&](const double (&G)[9], int32 Fk, double At, double H, bool bLip)
			{
				const double Uf = UfOf(At, Fk);
				double W = FMath::Max(HalfT * 8.0, 1.0e-4);
				if (H + (G[Fk] - G[Fk + 1]) / 255.0 < LandFallMinCm) { W = FMath::Max(W, H / 0.3 * 0.5 * 8.0 / L); }
				auto LevelAt = [&](double T)
				{
					const double X = FMath::Clamp(T, 0.0, 1.0) * 8.0;
					const int32 I = FMath::Min(FMath::FloorToInt32(X), 7);
					const double U = X - I, Hi = G[I], Lo = G[I + 1];
					if (I != Fk) { return FMath::Lerp(Hi, Lo, U); }
					const double Ramp = FMath::Lerp(Hi - H, Lo, FMath::Clamp((U - Uf) / FMath::Max(1.0 - Uf, 1.0e-6), 0.0, 1.0));
					return FMath::Lerp(Hi, Ramp, FMath::SmoothStep(FMath::Max(Uf - 2.0 * W, 0.0), Uf, U));
				};
				const double Tf = (Fk + Uf) / 8.0, Hw = 2.0 * HalfT;
				const double Drop = LevelAt(Tf - Hw) - LevelAt(Tf + Hw), Slack = 2.0 * (A - B) / 255.0 + 100.0;
				const double Room = 1.1 * FMath::Max(Plain2, 5.0 * (Drop + Slack));
				const FVector FallD = M.RiverPoint(C, Tf);
				const FVector Way = (M.RiverPoint(C, FMath::Min(Tf + 1.0e-3, 1.0)) - M.RiverPoint(C, FMath::Max(Tf - 1.0e-3, 0.0))).GetSafeNormal(1.0e-30);
				if (FVector::DotProduct(M.RiverPoint(C, 1.0) - FallD, Way) * M.RadiusCm < Room) { return false; }
				if (!bLip && FVector::DotProduct(FallD - M.RiverPoint(C, 0.0), Way) * M.RadiusCm < Room) { return false; }
				if (Drop + Slack < LandFallMinCm) { return true; }
				double Before = -1.0e30, After = 1.0e30;
				for (int32 k = 0; k <= 16; ++k)
				{
					const double T = FMath::Clamp(Tf - 1.0 / 32.0 + k / 256.0, 0.0, 1.0), Hd = DryAt(M.RiverPoint(C, T));
					if (T < Tf) { Before = FMath::Max(Before, Hd); } else { After = FMath::Min(After, Hd); }
				}
				return Drop + Slack <= Before - After + LandFallMinCm;
			};
			// (How high a fall that fits: deeper than it must be, where the land has room, so its ramp on down the rest of its
			// piece is no steeper than the reach's steepest piece may be: a pool and a gorge below it rather than a floodplain
			// as steep as rapids. And none whose ramp still runs steeper than 1 in 2 (but for the steps on the disk) over a
			// 64th of the reach and more, as no other piece does. -1: none fits.)
			auto FallHeight = [&](const double (&G)[9], int32 Fk, double At, double HMin, bool bLip)
			{
				const double Uf = UfOf(At, Fk), RampT = (1.0 - Uf) / 8.0 - 2.0 * HalfT;
				const double Gentle = G[Fk] - G[Fk + 1] - Smax * (1.0 - Uf) * L / 8.0;
				const double Deep = FMath::Clamp(Gentle, HMin, G[Fk] - G[Fk + 1]);
				auto RampOk = [&](double H) { return RampT <= 1.0 / 64.0 || G[Fk] - H - G[Fk + 1] <= 0.45 * (1.0 - Uf) * L / 8.0; };
				if (Deep > HMin + 100.0 && RampOk(Deep) && FallFits(G, Fk, At, Deep, bLip)) { return Deep; }
				return RampOk(HMin) && FallFits(G, Fk, At, HMin, bLip) ? HMin : -1.0;
			};
			// Out of a lake: held at its level only to where its water gives out, and on from there down past its lip, falling
			// there as far as the land past it falls away (if at all), but no further than the land does just past the lip
			// and 10 m (where it falls away only further on, held to the piece's end and falling there, as any reach).
			if (bLakeC && HoldLast[i] >= 0 && HoldLast[i] < n)
			{
				const int32 Pk = FMath::Min(HoldLast[i] / Seg, 7);
				const double At = FMath::Min(FallPlace(HoldLast[i], FMath::Min(HoldLast[i] + 2, n), A), (double)(Pk + 1) * Seg - 0.5 / 16.0);
				double G[9], Hg = 0.0, Past = A;
				FitWith(Pk, Pk, HoldLast[i], At, G, Hg);
				for (int32 j = HoldLast[i] + 1; j <= FMath::Min(HoldLast[i] + 2, n); ++j) { const float Lj = Land[First[i] + j]; if (Lj < NoLand) { Past = FMath::Min(Past, (double)Lj); } }
				const double Hf = Hg <= A - Past + LandFallMinCm ? FallHeight(G, Pk, At, Hg, true) : -1.0;
				if (Hf >= 0.0) { FMemory::Memcpy(F, G, sizeof(F)); HoldK = Pk; FallK = Pk; FallJ = HoldLast[i]; FallH = Hf; FallAtJ = At; bFallLip = true; }
			}
			// Elsewhere, where the land along its course drops between two stations 10 m and more, 1 in 7 and more, and three
			// times as steeply as about it (a scarp): falling there, if that keeps it 10 m and more higher over the scarp than
			// cut down into the land above it to a grade, and falls 10 m and more; past any piece held at a lake's level, and
			// not in its last piece, where it meets the cell it runs into.
			if (FallK < 0)
			{
				double Best = 0.0;
				int32 Bj = -1;
				auto CourseAt = [&](int32 j) { return j >= 0 && j <= n ? Course[First[i] + j] : NoLand; };
				for (int32 j = HoldK >= 0 ? (HoldK + 1) * Seg : 0; j < n && j / Seg <= 6; ++j)
				{
					const float Ha = CourseAt(j), Hb = CourseAt(j + 1);
					if (Ha >= NoLand || Hb >= NoLand) { continue; }
					const double D = Ha - Hb;
					if (D < FMath::Max(LandFallMinCm, LandFallSlope * L / n) || D <= Best) { continue; }
					double Grade = 0.0; int32 Ng = 0;
					for (int32 g = j - 4; g <= j + 5; ++g)
					{
						if (g == j) { continue; }
						const float Ga = CourseAt(g), Gb = CourseAt(g + 1);
						if (Ga < NoLand && Gb < NoLand) { Grade += FMath::Abs(Ga - Gb); ++Ng; }
					}
					if (Ng > 0 && D < 3.0 * Grade / Ng) { continue; }
					Best = D; Bj = j;
				}
				if (Bj >= 0)
				{
					double G[9], Hg = 0.0;
					FitWith(HoldK, Bj / Seg, Bj, Bj + 0.5, G, Hg);
					const double At = FallPlace(Bj, Bj + 1, G[Bj / Seg]);
					FitWith(HoldK, Bj / Seg, Bj, At, G, Hg);
					// (And no higher than the land drops there, and 10 m: a fall the land has.)
					const double Hf = Hg >= LandFallMinCm && Hg <= Best + LandFallMinCm && G[Bj / Seg] >= F[Bj / Seg] + LandFallMinCm ? FallHeight(G, Bj / Seg, At, Hg, false) : -1.0;
					if (Hf >= 0.0) { FMemory::Memcpy(F, G, sizeof(F)); FallK = Bj / Seg; FallJ = Bj; FallH = Hf; FallAtJ = At; }
				}
			}
			if (FallK >= 0)
			{
				Falls[i] = (uint32)FMath::RoundToInt32(UfOf(FallAtJ, FallK) * 256.0) | ((uint32)FallK << 8) | (bFallLip ? LandFallLipBit : 0u);
				FallTop[i] = F[FallK] - FallH;
			}
		}
		if (!bLakeC && SpillOf(C) < 0.0) { Node[C] = F[0]; }
		for (int32 k = 0; k <= 8; ++k) { Fit[i * 9 + k] = F[k]; }
	}

	// ---- kept: each free river cell's level lowered to its node's (on the disk's quarter-metre steps), and each reach's
	// eight pieces as shares of its fall, never above the fit and never rising ----
	for (const int32 C : Cells)
	{
		if (IsFree(C)) { M.Surface[C] = (float)FMath::Min((double)M.Surface[C], 25.0 * FMath::FloorToDouble(Node[C] / 25.0 + 1.0e-6)); }
	}
	TArray<uint64> Records;
	Records.SetNumZeroed(NR);
	for (int32 i = 0; i < NR; ++i)
	{
		const int32 C = Cells[i], R = M.DownOf(C);
		const double Aq = M.Surface[C], Bq = M.Surface[R];
		uint64 Rec = 0;
		if (Aq > Bq)
		{
			int32 Prev = 255;
			for (int32 k = 1; k <= 7; ++k)
			{
				const int32 Q = FMath::Clamp(FMath::FloorToInt32(255.0 * (Fit[i * 9 + k] - Bq) / (Aq - Bq)), 0, Prev);
				Rec |= (uint64)Q << (8 * (k - 1));
				Prev = Q;
			}
		}
		Records[i] = Rec;
		// (A fall's height as a share of its piece's drop on the disk's steps, rounded up: its ramp past it begins no higher
		// than the fit's, so no higher over the land past it. Kept wherever its piece falls at all, as rapids where the steps
		// leave it under 10 m: its piece's knots are the fall's, and without it the piece would stand over the land past it.)
		if (Falls[i] != 0)
		{
			const int32 Fk = (Falls[i] >> 8) & 7;
			const double Top = Fk == 0 ? 255.0 : (double)((Rec >> (8 * (Fk - 1))) & 0xFF), Bot = Fk == 7 ? 0.0 : (double)((Rec >> (8 * Fk)) & 0xFF);
			const double Drop = (Aq - Bq) * (Top - Bot) / 255.0, TopCm = Bq + (Aq - Bq) * Top / 255.0;
			const int32 Hs = Drop > 1.0 ? FMath::Clamp(FMath::CeilToInt32(255.0 * (TopCm - FallTop[i]) / Drop - 1.0e-9), 0, 255) : 0;
			Falls[i] |= (uint32)Hs << 16;
			if (!(Aq > Bq) || Drop < 1.0) { Falls[i] = 0; }
		}
	}

	// ---- where a reach's water still stands over the land it crosses (held at a lake's level), the side of the fill
	// under it: as gentle as reaches the land within its valley's full width ----
	ParallelFor(NR, [&](int32 i)
	{
		const int32 C = Cells[i], R = M.DownOf(C), n = Num[i];
		const double Aq = M.Surface[C], Bq = M.Surface[R];
		const double HalfT = M.RiverFallHalfT(C);
		auto LevelAtT = [&](double T) { return Aq > Bq ? FLandModel::RecordLevel(Records[i], Aq, Bq, T, Falls[i], HalfT, Length[i]) : Aq; };
		double Res = 0.0;
		for (int32 j = 0; j <= n; ++j)
		{
			const float Lj = Land[First[i] + j];
			if (Lj < NoLand) { Res = FMath::Max(Res, LevelAtT((double)j / n) - Lj); }
		}
		if (Res <= 100.0) { return; }
		const double Plain = PlainOf(C);
		const double Wf = FMath::Max(0.3 * CellCm - Plain, 0.1 * CellCm);
		// (As far down as the land at its course and its floodplain's edges lies under it, or the land as far again out
		// does anywhere along it: so the side meets the land within the valley's full width, and never runs on into where
		// the valley fades out, steepening there.)
		TArray<double, TInlineAllocator<64>> Far;
		for (int32 j = 0; j <= n; j += 2)
		{
			if (InLake[First[i] + j]) { continue; }
			const double T = (double)j / n;
			const FVector Mid = M.RiverPoint(C, T);
			const FVector Side = SideOf(C, T, Mid);
			for (const double Fr : { -1.0, 1.0 })
			{
				const FVector Ds = (Mid + Side * (Fr * (Plain + Wf) / M.RadiusCm)).GetSafeNormal();
				if (M.LakeMaskAt(Ds) <= LakeEdge) { Far.Add(LevelAtT(T) - DryAt(Ds)); }
			}
		}
		double Deficit = Res;
		for (const double Fd : Far) { Deficit = FMath::Max(Deficit, Fd); }
		// (The fill starts from the floodplain, its bank over the river's level.)
		Deficit += 0.3 * LandRiverDepthCm(M.DischargeM3s(C)) + 30.0;
		const double S = FMath::Clamp(Deficit / Wf, 0.05, 0.35);
		Records[i] |= (uint64)FMath::Clamp(FMath::RoundToInt32(720.0 * S), 36, 252) << 56;
	}, EParallelForFlags::BackgroundPriority);
	M.RiverKnots = MoveTemp(Records);
	// (No falls at all are kept as none, as the disk reads them.)
	bool bAnyFall = false;
	for (const uint32 Fl : Falls) { bAnyFall |= Fl != 0; }
	if (!bAnyFall) { Falls.Reset(); }
	M.RiverFalls = MoveTemp(Falls);
	M.UpdateWater();

	// ---- where each river meets the sea: how far the sediment it brings has built a delta out into it ----
	M.MouthCells.Reset();
	M.MouthRecords.Reset();
	{
		// (The sediment each river brings: what the wear took from the land it drains, gathered down the rivers, and let
		// fall in each lake it runs into, which keeps it.)
		// (In the order the water runs in, every cell after all that drain to it.)
		TArray<double> Load;
		Load.SetNumZeroed(NC);
		for (const int32 C : Order)
		{
			Load[C] += FMath::Max(-(double)M.Delta[C], 0.0);
			const int32 R = M.DownOf(C);
			if (R >= 0 && M.Lake[R] < 100.f) { Load[R] += Load[C]; }
		}
		// (Its mouths: a river running from the land into a cell of the sea.)
		TArray<int32> Mouths;
		TArray<double> Loads;
		for (int32 C = 0; C < NC; ++C)
		{
			if (!M.IsRiver(C) || M.Lake[C] >= 100.f) { continue; }
			const int32 R = M.DownOf(C);
			if (M.DownOf(R) >= 0 || M.Surface[R] > 0.f || M.Lake[R] >= 100.f || Load[C] <= 0.0) { continue; }
			Mouths.Add(C);
			Loads.Add(Load[C]);
		}
		// A delta's reach from its apex: as the sediment its river brings against the most the world's rivers bring (their
		// 95th centile's, out to 12 km on a world the Earth's size, as much the less on a smaller, and no further than its
		// cells let WaterAt find it, LandDeltaMaxCm), to the power 0.6; less where the sea it builds into is deep (half its
		// reach out from the coast: by the root of 20 m over 20 m and that depth); and less where that sea is open to waves
		// (of sixteen bearings from where it meets the coast, those with the sea all the way out 20, 50 and 100 km, the
		// sea takes the more of what it brings). None under ten of its river's widths, or a kilometre: there the sea takes
		// what it brings. (Each mouth apart, the world's mouths at once, kept in cell order.)
		double LoadRef = 0.0;
		{
			TArray<double> Sorted = Loads;
			Sorted.Sort();
			if (Sorted.Num() > 0) { LoadRef = Sorted[FMath::FloorToInt32(0.95 * (Sorted.Num() - 1))]; }
		}
		const double Rmax = LandDeltaMaxCm(M.RadiusCm, N);
		auto SeaAt = [&](const FVector& D) { return SlonkTerrain::SampleStructure(Pd, D, 0.0).HeightCm; };
		TArray<uint32> Recs;
		Recs.SetNumZeroed(Mouths.Num());
		if (LoadRef > 0.0)
		{
			ParallelFor(Mouths.Num(), [&](int32 i)
			{
				const int32 C = Mouths[i], R = M.DownOf(C);
				// (Where its course meets the coast: the first 256th of its reach over the sea, the land without its water,
				// found by 32nds and then within the one.)
				// (Its cell's own middle may lie over the sea at the full detail, its mouth's coast there.)
				int32 K32 = -1;
				for (int32 k = 0; k <= 32 && K32 < 0; ++k) { if (SeaAt(M.RiverPoint(C, k / 32.0)) < 0.0) { K32 = k; } }
				if (K32 < 0) { return; }
				int32 Kc = 8 * K32;
				for (int32 k = 8 * (K32 - 1) + 1; k < 8 * K32 && K32 > 0; ++k) { if (SeaAt(M.RiverPoint(C, k / 256.0)) < 0.0) { Kc = k; break; } }
				const double Tc = Kc / 256.0;
				const FVector Kp = M.RiverPoint(C, Tc);
				FVector Way = M.RiverPoint(C, FMath::Min(Tc + 0.01, 1.0)) - M.RiverPoint(C, FMath::Max(Tc - 0.01, 0.0));
				Way = (Way - Kp * FVector::DotProduct(Way, Kp)).GetSafeNormal(1.0e-30);
				const FVector Across = FVector::CrossProduct(Kp, Way).GetSafeNormal();
				int32 Open = 0;
				for (int32 b = 0; b < 16; ++b)
				{
					const double A = b * UE_DOUBLE_PI / 8.0;
					const FVector Hd = Way * FMath::Cos(A) + Across * FMath::Sin(A);
					bool bOpen = true;
					for (const double Km : { 20.0, 50.0, 100.0 }) { bOpen = bOpen && SeaAt((Kp + Hd * (Km * 1.0e5 / M.RadiusCm)).GetSafeNormal()) < 0.0; }
					Open += bOpen ? 1 : 0;
				}
				const double Calm = FMath::Clamp(1.0 - 1.4 * Open / 16.0, 0.15, 1.0);
				const double R0 = Rmax * FMath::Pow(FMath::Clamp(Loads[i] / LoadRef, 0.0, 1.0), 0.6) * Calm;
				double Rd = R0;
				for (int32 It = 0; It < 2; ++It)
				{
					const double Depth = FMath::Max(-SeaAt((Kp + Way * (0.5 * Rd / M.RadiusCm)).GetSafeNormal()), 0.0);
					Rd = R0 * FMath::Sqrt(2000.0 / (2000.0 + Depth));
				}
				const double Q = M.DischargeM3s(C);
				if (Rd < FMath::Max(10.0 * LandRiverWidthCm(Q), 1.0e5)) { return; }
				// Its apex: a third of its reach up its course from the coast, but where its water stands no higher over the sea
				// than half a metre and 20 cm a kilometre of its reach; none where its water meets the coast higher than that
				// (falling to the sea down a cliff, it builds nothing at its top).
				const double Most = 50.0 + 2.0e-4 * Rd;
				if (M.RiverLevelAt(C, R, Tc) > Most) { return; }
				double Ta = FMath::Max(Tc - 0.35 * Rd / M.RiverReachCm(C), 0.0);
				while (Ta < Tc && M.RiverLevelAt(C, R, Ta) > Most) { Ta += 1.0 / 256.0; }
				Ta = FMath::Min(Ta, Tc);
				Recs[i] = (uint32)FMath::RoundToInt32(Ta * 255.0) | ((uint32)FMath::RoundToInt32(Tc * 255.0) << 8)
					| ((uint32)FMath::Clamp(FMath::RoundToInt32(Rd / 5000.0), 1, 0x3FFF) << 16) | (1u << 30);
			}, EParallelForFlags::BackgroundPriority);
		}
		for (int32 i = 0; i < Mouths.Num(); ++i)
		{
			if (Recs[i] != 0) { M.MouthCells.Add(Mouths[i]); M.MouthRecords.Add(Recs[i]); }
		}
	}
	M.MarkMouths();
}

namespace
{
	constexpr int32 LandSub = FLandModel::ShoreSub, LandSub2 = LandSub * LandSub;
	/** The most cells past its own a lake's flood reads (a long arm of its water up a valley, or low land it runs out over):
	 *  past that it reads no further, and its water stops there. */
	constexpr int32 LandShoreMaxCells = 4096;
	constexpr float LandUnder = -1.0e30f;

	/** Each lake (its cells joined at sides or corners): which lake each cell is (-1: none), and each one's cells (in cell
	 *  order) and level. */
	void LandLakes(const FLandModel& M, TArray<int32>& Comp, TArray<TArray<int32>>& Cells, TArray<double>& Level)
	{
		const int32 NC = M.Delta.Num();
		Comp.Init(-1, NC);
		Cells.Reset();
		Level.Reset();
		TArray<int32> Stack;
		for (int32 C = 0; C < NC; ++C)
		{
			if (Comp[C] >= 0 || M.Lake[C] < 100.f) { continue; }
			const int32 Id = Cells.Num();
			TArray<int32>& Own = Cells.AddDefaulted_GetRef();
			Level.Add(M.Surface[C]);
			Stack.Reset();
			Stack.Add(C);
			Comp[C] = Id;
			while (Stack.Num() > 0)
			{
				const int32 X = Stack.Pop(EAllowShrinking::No);
				Own.Add(X);
				for (int32 K = 0; K < 8; ++K)
				{
					const int32 Nb = M.Neighbour(X, K);
					if (Comp[Nb] < 0 && M.Lake[Nb] >= 100.f) { Comp[Nb] = Id; Stack.Add(Nb); }
				}
			}
			// (In cell order: the same each time, whatever order the flood found them in.)
			Own.Sort();
		}
	}

	/** What a lake's flood found: its lip (+inf where it runs out nowhere under its level), the cells its way out crosses,
	 *  each cell it read and its water's points there, and the cells it read the land of itself (kept for the next). */
	struct FLandLakeFlood
	{
		double Lip = TNumericLimits<double>::Max();
		TArray<int32> Way;
		TArray<int32> Cells;
		TArray<uint64> Wet;
		TArray<int32> Read;
		TArray<float> ReadHeight;
		bool bCapped = false;
	};

	/**
	 * A lake's flood over the land without its water, at its shore's points, rising from its deep water (its own cells' points
	 * under its level), each point reached at the highest land on the lowest way to it. It reads on into each cell its water
	 * reaches, as far as the land under its level runs (an arm up a valley, or low land beside it), but not into another
	 * lake's cells (nor its way out through one a higher lake spills to: cut there, that lake would run out lower too). It runs out, at its lip,
	 * where it first reaches a point of a cell past its own whose water stands under its own level (by more than the disk's
	 * quarter-metre step), once it stands as high as both the land on its way there, that point's own, and that water; or
	 * the sea, at once; or another lake's cell, at that lake's level. Its water: the points it reaches under its lip and its
	 * level both.
	 */
	void LandFloodLake(const FLandModel& M, const FPlanetTerrainParams& Pd, const FLandShorePoints& Kept, const TArray<int32>& Comp,
		int32 Id, const TArray<int32>& Own, double LevelCm, FLandLakeFlood& Out)
	{
		const int32 N = M.N, NN = N * N;
		const float Level = (float)LevelCm;
		TMap<int32, int32> SlotOf;
		TArray<float> H;
		TArray<float> Val;
		TArray<int32> From;
		TArray<uint8> Done;
		auto AddCell = [&](int32 C)
		{
			const int32 s = Out.Cells.Num();
			Out.Cells.Add(C);
			SlotOf.Add(C, s);
			H.AddUninitialized(LandSub2);
			Val.AddUninitialized(LandSub2);
			From.AddUninitialized(LandSub2);
			Done.AddZeroed(LandSub2);
			for (int32 k = 0; k < LandSub2; ++k) { Val[s * LandSub2 + k] = TNumericLimits<float>::Max(); From[s * LandSub2 + k] = -1; }
			float* Hs = H.GetData() + s * LandSub2;
			bool bInside = Comp[C] == Id;
			for (int32 K = 0; K < 8 && bInside; ++K) { bInside = Comp[M.Neighbour(C, K)] == Id; }
			if (bInside)
			{
				// (A cell of its own with its own cells all about it: under its water at every point, not read.)
				for (int32 k = 0; k < LandSub2; ++k) { Hs[k] = LandUnder; }
			}
			else if (Kept.Slot.IsValidIndex(C) && Kept.Slot[C] >= 0)
			{
				FMemory::Memcpy(Hs, Kept.Height.GetData() + Kept.Slot[C], LandSub2 * sizeof(float));
			}
			else
			{
				const int32 F = C / NN, Rr = C - F * NN, I = Rr % N, J = Rr / N;
				for (int32 j = 0; j < LandSub; ++j)
				{
					for (int32 i = 0; i < LandSub; ++i)
					{
						const double U = -1.0 + (I + (i + 0.5) / LandSub) * 2.0 / N, V = -1.0 + (J + (j + 0.5) / LandSub) * 2.0 / N;
						Hs[j * LandSub + i] = (float)FMath::Max(SlonkTerrain::SampleStructure(Pd, SlonkTerrain::CubeDir(F, U, V), 0.0).HeightCm, 0.0);
					}
				}
				Out.Read.Add(C);
				Out.ReadHeight.Append(Hs, LandSub2);
			}
			return s;
		};
		auto IsSea = [&M](int32 C) { return M.Down[C] == 255 && M.Surface[C] <= 0.f; };
		// (A cell a higher lake spills to: its lip, which a way out cut through would let down too.)
		auto IsTheirSpill = [&](int32 C)
		{
			for (int32 K = 0; K < 8; ++K) { const int32 Y = M.Neighbour(C, K); if (Comp[Y] >= 0 && Comp[Y] != Id && M.DownOf(Y) == C && M.Surface[Y] > LevelCm + 25.0) { return true; } }
			return false;
		};
		for (const int32 C : Own) { AddCell(C); }
		struct FItem { float V; int32 Pt; };
		auto Less = [](const FItem& A, const FItem& B) { return A.V < B.V || (A.V == B.V && A.Pt < B.Pt); };
		TArray<FItem> Heap;
		for (int32 Pt = 0; Pt < Own.Num() * LandSub2; ++Pt) { if (H[Pt] < Level) { Val[Pt] = H[Pt]; Heap.HeapPush(FItem{ H[Pt], Pt }, Less); } }
		int32 Exit = -1;
		// (The lowest way out found so far: where, and at what height, the water first runs into a cell past its own whose
		// water stands under its level.)
		float Way = TNumericLimits<float>::Max();
		int32 WayFrom = -1;
		while (Heap.Num() > 0 && Exit < 0)
		{
			FItem It;
			Heap.HeapPop(It, Less, EAllowShrinking::No);
			if (Done[It.Pt]) { continue; }
			if (It.V >= Way) { Exit = WayFrom; break; }
			if (It.V >= Level) { break; }
			Done[It.Pt] = 1;
			const int32 s = It.Pt / LandSub2, L = It.Pt % LandSub2, C = Out.Cells[s];
			// (At a point of a cell past its own, its land read, whose water stands under its own level by more than the disk's
			// quarter-metre step, to which the two are each rounded: it runs out into that water, once it stands as high as both.)
			if (Comp[C] != Id && M.Surface[C] < Level - 25.0f)
			{
				const float Into = FMath::Max(It.V, M.Surface[C]);
				if (Into < Level && Into < Way) { Way = Into; WayFrom = It.Pt; }
				if (It.V >= Way) { Exit = WayFrom; break; }
			}
			const int32 F = C / NN, Rr = C - F * NN;
			for (int32 K = 0; K < 8; ++K)
			{
				int32 Cn = -1, Si = 0, Sj = 0;
				M.ShorePoint(F, (Rr % N) * LandSub + L % LandSub + FLandModel::NbDI[K], (Rr / N) * LandSub + L / LandSub + FLandModel::NbDJ[K], Cn, Si, Sj);
				// (Into the sea, or another lake's cell, which it reads no land of: at once, or at that lake's level.)
				if (IsSea(Cn) || (Comp[Cn] >= 0 && Comp[Cn] != Id && M.Surface[Cn] < Level - 25.0f))
				{
					const float Into = IsSea(Cn) ? It.V : FMath::Max(It.V, M.Surface[Cn]);
					if (Into < Level && Into < Way) { Way = Into; WayFrom = It.Pt; }
				}
				const int32* S2 = SlotOf.Find(Cn);
				int32 s2 = S2 ? *S2 : -1;
				if (s2 < 0)
				{
					if (IsSea(Cn) || Comp[Cn] >= 0) { continue; }
					if (Out.Cells.Num() >= Own.Num() + LandShoreMaxCells) { Out.bCapped = true; continue; }
					s2 = AddCell(Cn);
				}
				const int32 Q = s2 * LandSub2 + Sj * LandSub + Si;
				if (Done[Q]) { continue; }
				const float V = FMath::Max(It.V, H[Q]);
				if (V < Val[Q] && V < Level) { Val[Q] = V; From[Q] = It.Pt; Heap.HeapPush(FItem{ V, Q }, Less); }
			}
		}
		if (Exit < 0 && WayFrom >= 0 && Way < Level) { Exit = WayFrom; }
		if (Exit >= 0)
		{
			Out.Lip = FMath::Max((double)Way, 0.0);
			// (Not through a cell a higher lake spills to: cut there, that lake would run out lower too.)
			for (int32 Pt = Exit; Pt >= 0; Pt = From[Pt]) { const int32 Cw = Out.Cells[Pt / LandSub2]; if (!IsTheirSpill(Cw)) { Out.Way.AddUnique(Cw); } }
		}
		// (Its water: every point it reached under both, all of which it reached before it ran out, if it did.)
		Out.Wet.Init(0ull, Out.Cells.Num());
		const float Top = (float)FMath::Min(Out.Lip, LevelCm);
		for (int32 Pt = 0; Pt < Done.Num(); ++Pt) { if (Done[Pt] && Val[Pt] < Top) { Out.Wet[Pt / LandSub2] |= 1ull << (Pt % LandSub2); } }
	}

	/** Every lake's flood, in parallel; the land each read kept in Points for the next. */
	void LandFloodLakes(const FLandModel& M, const FPlanetTerrainParams& P, FLandShorePoints& Points, TArray<int32>& Comp, TArray<TArray<int32>>& Own,
		TArray<double>& Level, TArray<FLandLakeFlood>& Floods)
	{
		const int32 NC = M.Delta.Num();
		LandLakes(M, Comp, Own, Level);
		if (Points.Slot.Num() != NC) { Points.Slot.Init(-1, NC); Points.Height.Reset(); }
		TSharedRef<FLandModel, ESPMode::ThreadSafe> Worn = MakeShared<FLandModel, ESPMode::ThreadSafe>();
		Worn->N = M.N; Worn->Delta = M.Delta; Worn->Rock = M.Rock; Worn->Mips = M.Mips;
		Worn->DeltaStep = M.DeltaStep; Worn->RadiusCm = M.RadiusCm; Worn->bAnyDelta = M.bAnyDelta;
		FPlanetTerrainParams Pd = P;
		Pd.Land = Worn;
		Floods.Reset();
		Floods.SetNum(Own.Num());
		ParallelFor(Own.Num(), [&](int32 Id) { LandFloodLake(M, Pd, Points, Comp, Id, Own[Id], Level[Id], Floods[Id]); }, EParallelForFlags::BackgroundPriority);
		int32 Capped = 0;
		for (FLandLakeFlood& Fl : Floods)
		{
			Capped += Fl.bCapped ? 1 : 0;
			for (int32 r = 0; r < Fl.Read.Num(); ++r)
			{
				const int32 C = Fl.Read[r];
				if (Points.Slot[C] >= 0) { continue; }
				Points.Slot[C] = Points.Height.Num();
				Points.Height.Append(Fl.ReadHeight.GetData() + r * LandSub2, LandSub2);
			}
			Fl.Read.Empty();
			Fl.ReadHeight.Empty();
		}
		if (Capped > 0) { UE_LOG(LogTemp, Verbose, TEXT("LandFloodLakes: %d lakes' floods read as far as they may"), Capped); }
	}
}

int32 SlonkLand::LakeSills(const FLandModel& M, const FPlanetTerrainParams& P, TArray<float>& InOutNotchM, FLandShorePoints& Points)
{
	const int32 NC = M.Delta.Num();
	if (!M.HasWater() || P.bAirless || InOutNotchM.Num() != NC) { return 0; }
	TArray<int32> Comp;
	TArray<TArray<int32>> Own;
	TArray<double> Level;
	TArray<FLandLakeFlood> Floods;
	LandFloodLakes(M, P, Points, Comp, Own, Level, Floods);
	// Where a lake stands a quarter metre and more over its lip, its way out notched down to just under it (so its level, on
	// the disk's quarter-metre steps, comes down onto its lip and not over it), for the water's flood alone: the land is as it is.
	// (A cell cut so may lie beside a higher lake, which the water's coarse flood may then let out through it too, lower than
	// the land between them holds it: that lake is left lower than its lip, never over it; a lake held over its lip instead
	// would stand behind a rim.)
	int32 Lowered = 0;
	for (int32 Id = 0; Id < Floods.Num(); ++Id)
	{
		if (Floods[Id].Lip > Level[Id] - 25.0) { continue; }
		++Lowered;
		const float DownM = (float)((FMath::FloorToDouble(Floods[Id].Lip / 25.0) * 25.0 - 1.0) / 100.0);
		for (const int32 X : Floods[Id].Way) { InOutNotchM[X] = FMath::Min(InOutNotchM[X], DownM); }
	}
	return Lowered;
}

void SlonkLand::LakeShores(FLandModel& M, const FPlanetTerrainParams& P, FLandShorePoints& Points)
{
	M.ShoreBits.Reset(); M.ShoreMasks.Reset(); M.ShoreLevels.Reset(); M.ShoreRank.Reset();
	M.ShoreBits2.Reset(); M.ShoreMasks2.Reset(); M.ShoreLevels2.Reset(); M.ShoreRank2.Reset();
	const int32 NC = M.Delta.Num();
	if (!M.HasWater() || P.bAirless)
	{
		M.UpdateWater();
		return;
	}
	TArray<int32> Comp;
	TArray<TArray<int32>> Own;
	TArray<double> Level;
	TArray<FLandLakeFlood> Floods;
	LandFloodLakes(M, P, Points, Comp, Own, Level, Floods);
	// Each cell its water reaches: its points, and its lake's level. A cell two lakes' waters reach holds both: first a
	// lake's own, or the one covering more of it, then the other's points there that are not the first's (a third's let go of).
	struct FClaim { int32 C; uint64 Mask; float Level; bool bOwn; };
	TArray<FClaim> Claims;
	for (int32 Id = 0; Id < Floods.Num(); ++Id)
	{
		const FLandLakeFlood& Fl = Floods[Id];
		for (int32 s = 0; s < Fl.Cells.Num(); ++s) { if (Fl.Wet[s] != 0) { Claims.Add(FClaim{ Fl.Cells[s], Fl.Wet[s], (float)Level[Id], Comp[Fl.Cells[s]] == Id }); } }
	}
	Claims.Sort([](const FClaim& A, const FClaim& B)
	{
		if (A.C != B.C) { return A.C < B.C; }
		if (A.bOwn != B.bOwn) { return A.bOwn; }
		const int32 Na = FMath::CountBits64(A.Mask), Nb = FMath::CountBits64(B.Mask);
		return Na != Nb ? Na > Nb : A.Level < B.Level;
	});
	M.ShoreBits.SetNumZeroed((NC + 63) / 64);
	M.ShoreBits2.SetNumZeroed((NC + 63) / 64);
	for (int32 k = 0; k < Claims.Num(); )
	{
		const FClaim& First = Claims[k];
		M.ShoreBits[First.C >> 6] |= 1ull << (First.C & 63);
		M.ShoreMasks.Add(First.Mask);
		M.ShoreLevels.Add(First.Level);
		int32 j = k + 1;
		for (; j < Claims.Num() && Claims[j].C == First.C; ++j)
		{
			const uint64 Rest = Claims[j].Mask & ~First.Mask;
			if (Rest == 0 || (M.ShoreBits2[First.C >> 6] & (1ull << (First.C & 63)))) { continue; }
			M.ShoreBits2[First.C >> 6] |= 1ull << (First.C & 63);
			M.ShoreMasks2.Add(Rest);
			M.ShoreLevels2.Add(Claims[j].Level);
		}
		k = j;
	}
	M.UpdateWater();
}
