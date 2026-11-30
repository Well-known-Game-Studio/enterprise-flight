// Slonk - the lakes and rivers a world's worn land model holds, read onto the land wherever it is sampled
// (LandModel.h, FLandModel::WaterAt).
//
// The model's cells are tens of km across; its water is laid out finer than them. A lake fills its hollow to its one
// level wherever the field's ground lies under it, so its shores follow the land's own contours, and a rim is raised
// where its cells give out so its water thins to a shore. A river runs from each of its cells to the cell it drains to
// along a smooth curve through their middles, its width, depth, level and the meanders it winds in where it runs flat
// all carried smoothly along its main stem from one cell's to the next, so it runs on unbroken through each cell's
// middle. The land about it is held to its valley: a floodplain at its level (exactly: the valley's sides rise from its
// edge at a valley's slope, a V through uplands rather than a slot), fading out by half a cell from it; its channel is
// cut into the floor; it meets a lake at the lake's level and the sea at the sea's, its floodplain falling to the coast as
// the land does. All of it is a function of direction, the same on every chunk and every worker, continuous wherever the
// land is; far from any water it costs a lookup.

#include "LandModel.h"
#include "Async/ParallelFor.h"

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
	/** WaterNear's bits. */
	constexpr uint8 LandNearBit = 1, LandRiverBit = 2, LandLakeBit = 4;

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
	if (!IsValid() || Down.Num() != NC || Surface.Num() != NC || Flow.Num() != NC || Lake.Num() != NC) { RiverKnots.Reset(); return; }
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
}

bool FLandModel::RiverRecord(int32 C, uint64& OutRecord) const
{
	if (RiverKnots.Num() == 0 || C < 0 || (C >> 6) >= RiverBits.Num()) { return false; }
	const uint64 Word = RiverBits[C >> 6], Bit = 1ull << (C & 63);
	if (!(Word & Bit)) { return false; }
	OutRecord = RiverKnots[RiverRank[C >> 6] + FMath::CountBits64(Word & (Bit - 1))];
	return true;
}

double FLandModel::RecordLevel(uint64 Record, double A, double B, double T)
{
	const double X = FMath::Clamp(T, 0.0, 1.0) * 8.0;
	const int32 I = FMath::Min(FMath::FloorToInt32(X), 7);
	// (The share of its fall still to come at each eighth: all of it at its own cell, none at the next.)
	auto Share = [Record](int32 K) { return K <= 0 ? 1.0 : (K >= 8 ? 0.0 : (double)((Record >> (8 * (K - 1))) & 0xFF) / 255.0); };
	return B + (A - B) * FMath::Lerp(Share(I), Share(I + 1), X - I);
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
	return RecordLevel(Record, A, B, T);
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
		for (int32 b = 0; b < 2; ++b)
		{
			for (int32 a = 0; a < 2; ++a)
			{
				const int32 C = CellOff(F, X0 + a, Y0 + b);
				const double Wt = (a ? Tx : 1.0 - Tx) * (b ? Ty : 1.0 - Ty);
				// (The sea's cells: none drain on, at the sea's level.)
				Sea += Down[C] == 255 && Surface[C] <= 0.f ? Wt : 0.0;
				if (!(WaterNear[C] & LandLakeBit)) { continue; }
				Mask += Wt;
				if (Wt > Best) { Best = Wt; Level = Surface[C]; }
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

	// ---- lakes: the lake cells among the four about it, at their lake's one level ----
	double LakeLevel = 0.0, SeaShare = 0.0;
	const double LakeMask = LakeMaskAt(Dir, &LakeLevel, &SeaShare);
	// (Its water stands where its cells' share passes a fifth; its rivers' valleys stop filling from three tenths to eight tenths.)
	constexpr double LakeEdge = 0.2;
	const double InLake = FMath::SmoothStep(0.3, 0.8, LakeMask);
	const double Lakeward = FMath::SmoothStep(LakeEdge, 0.45, LakeMask);
	// The lake's rim: where its cells give out, ground the field sinks under its level (land, or the field's sea there)
	// is raised to just over it, up from the land outside over a fifth of a cell and down into the lake over a quarter,
	// so the water thins to a shore there rather than standing over a drop to lower ground.
	double G = GroundCm;
	if (LakeMask > 0.0 && G < LakeLevel + 100.0)
	{
		const double Rim = FMath::SmoothStep(0.0, LakeEdge, LakeMask) * (1.0 - Lakeward);
		G = FMath::Lerp(G, FMath::Max(G, LakeLevel + 100.0), Rim);
	}

	// ---- rivers, over land: from the river cells about it, each along its curve to the cell it drains to ----
	double Bed = TNumericLimits<double>::Max(), RiverLevel = 0.0, LevelSum = 0.0, LevelWt = 0.0, Valley = 0.0, ShoreLevel = 0.0, ShoreWt = 0.0;
	bool bChannel = false;
	if (GroundCm >= 0.0)
	{
		const FVector E1 = FVector::CrossProduct(Dir, FMath::Abs(Dir.Z) < 0.9 ? FVector::ZAxisVector : FVector::XAxisVector).GetSafeNormal();
		const FVector E2 = FVector::CrossProduct(Dir, E1);
		auto Flat = [&](int32 C)
		{
			const int32 NN = N * N, Fc = C / NN, Rr = C - Fc * NN;
			const FVector D = CellDir(Fc, Rr % N, Rr / N) - Dir;
			return FVector2D(FVector::DotProduct(D, E1), FVector::DotProduct(D, E2)) * RadiusCm;
		};
		// How steeply a river runs from a cell on to the next (rise over run), for its meanders.
		auto FallOf = [&](int32 C, int32 R) { return FMath::Max((double)Surface[C] - (double)Surface[R], 0.0) / FMath::Max((Flat(R) - Flat(C)).Size(), 1.0); };
		const double Asked = FMath::Max(MinWavelengthCm, 0.0);
		// Each river near it: where it lies across the river's course, and the river there.
		// (Across: from its channel, which winds; Off: from its course, which does not: its valley follows its course, and its
		// floodplain is wide enough to hold the channel's winding.)
		struct FReach { double Across, Off, Level, Wd, Dp, Fade, Coast, FillS, Beyond; };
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
				// The nearest point of its curve (eight pieces of a cubic through them), the sample at the plane's origin.
				double BestD2 = TNumericLimits<double>::Max();
				double SegD2[8], SegT[8];
				// (And how far past either end of its course it lies, along the course there: 0 beside it.)
				double Beyond = 0.0;
				FVector2D BestP = Pc, BestTan = Pr - Pc, Prev = Pc;
				for (int32 s = 1; s <= 8; ++s)
				{
					const FVector2D Pt = LandCatmull2(Pu, Pc, Pr, Prr, s / 8.0);
					const FVector2D Seg = Pt - Prev;
					const double L2 = FMath::Max(Seg.SizeSquared(), 1.0);
					if (s == 1) { Beyond = FMath::Max(Beyond, FVector2D::DotProduct(Prev, Seg) / FMath::Sqrt(L2)); }
					if (s == 8) { Beyond = FMath::Max(Beyond, -FVector2D::DotProduct(Pt, Seg) / FMath::Sqrt(L2)); }
					const double Uu = FMath::Clamp(-FVector2D::DotProduct(Prev, Seg) / L2, 0.0, 1.0);
					const FVector2D Q = Prev + Seg * Uu;
					const double D2 = Q.SizeSquared();
					SegD2[s - 1] = D2; SegT[s - 1] = (s - 1 + Uu) / 8.0;
					if (D2 < BestD2) { BestD2 = D2; BestP = Q; BestTan = Seg; }
					Prev = Pt;
				}
				const double Dist = FMath::Sqrt(BestD2);
				// Where along its course it lies, smoothly: the nearest point of a curve of straight pieces jumps across the
				// inside of a bend, and the level, flow and fall read there would step; so each piece about as near as the
				// nearest counts toward it (out to 0.15 of its distance and 20 m further than the nearest's), the nearest most.
				double T = 0.0;
				{
					const double Tau = 0.15 * Dist + 2000.0, Inv = 0.5 / (Tau * (2.0 * Dist + Tau));
					double TW = 0.0, TT = 0.0;
					for (int32 s = 0; s < 8; ++s)
					{
						const double Xs = (SegD2[s] - BestD2) * Inv;
						const double Ws = FMath::Square(FMath::Max(1.0 - Xs * Xs, 0.0));
						TW += Ws; TT += Ws * SegT[s];
					}
					T = TT / TW;
				}
				// Its flow, width and depth there, on from this cell's to the next's along a main stem.
				const double Qm3 = FMath::Lerp(DischargeM3s(C), bStem ? DischargeM3s(R) : DischargeM3s(C), T);
				const double Wd = LandRiverWidthCm(Qm3), Dp = LandRiverDepthCm(Qm3);
				// Its meanders, where it runs flat: a wander about its curve of up to a width and a fifth, eleven widths long.
				const double Fall = FMath::Lerp(FallOf(C, R), bStem ? FallOf(R, RR) : FallOf(C, R), T);
				const double Wander = 1.2 * Wd * (1.0 - FMath::SmoothStep(2.0e-4, 2.0e-3, Fall));
				if (Dist > LandValleyEnd * CellCm + Wander + 1.5 * Wd) { continue; }
				const FVector OnCurve = (Dir + (E1 * BestP.X + E2 * BestP.Y) / RadiusCm).GetSafeNormal();
				// (Read at fixed widths a factor of root two apart and blended between the two about its own: a noise scaled
				// by the width itself, which changes along the river, would slide under it thousands of wavelengths out from
				// the noise's origin, winding it every hundred metres instead of every eleven widths.)
				const double Class = 2.0 * FMath::Log2(FMath::Max(Wd, 100.0) / 1000.0);
				const int32 K0 = FMath::FloorToInt32(Class);
				const double Fk = Class - K0;
				auto MeanderAt = [&](int32 K)
				{
					const double ClassWd = 1000.0 * FMath::Pow(2.0, 0.5 * K);
					return SlonkTerrain::Noise3(OnCurve * (RadiusCm / (11.0 * ClassWd)) + FVector(5.1 + 17.3 * K, 9.7 + 4.1 * K, 3.3 + 9.9 * K));
				};
				const double Meander = Wander * ((1.0 - Fk) * MeanderAt(K0) + Fk * MeanderAt(K0 + 1)) / FMath::Sqrt((1.0 - Fk) * (1.0 - Fk) + Fk * Fk);
				const double Side = BestTan.X * -BestP.Y - BestTan.Y * -BestP.X;
				// Its level: its cells', falling along it in the eight pieces its record keeps under the land it crosses (or
				// straight); by a lake, the lake's as it nears it, coming in or going out; into the sea, no higher than the land
				// about its mouth stands, so it comes down to the sea's as the land does.
				uint64 Record = 0;
				const bool bHasRecord = RiverRecord(C, Record), bRecord = bHasRecord && Surface[C] > Surface[R];
				double Level = bRecord ? RecordLevel(Record, Surface[C], Surface[R], T) : FMath::Lerp((double)Surface[C], (double)Surface[R], T);
				if (LakeMask > 0.0) { Level = FMath::Lerp(Level, LakeLevel, Lakeward); }
				const bool bMouth = RR < 0 && Surface[R] <= 0.f;
				if (bMouth) { Level = FMath::Min(Level, FMath::Max(GroundCm, 0.0)); }
				Reaches[NumReaches++] = { FMath::Abs((Side >= 0.0 ? Dist : -Dist) - Meander), Dist, Level, Wd, Dp,
					1.0 - FMath::SmoothStep(LandValleyFull * CellCm, LandValleyEnd * CellCm, Dist), bMouth ? FMath::Max(GroundCm, 0.0) : -1.0,
					bHasRecord ? RecordFillSlope(Record) : LandValleySlope, Beyond };
			}
		}
		// Each river's valley the land is held to: its floodplain at its level and the valley's sides rising and falling from
		// the floodplain's edge at the valley's slope, the land cut down where it stands over that and filled where it lies
		// under it (where the river's water must stand over the land, by a lake, the fill's side is as gentle as its record
		// says, sized to meet the land well inside its valley; and a fill fades out as the land falls to the sea), and left as
		// it is beyond (exactly: the crease where a side meets the land is rounded only as much as half the side's own rise,
		// so a floodplain is never lifted). It fades out with distance from the river by half a cell;
		// coarse samples leave a valley finer than them as it was; inside a lake a valley only cuts, down to the lake. Where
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
			const double Floor = Rc.Level + Bank * FMath::SmoothStep(0.5 * Rc.Wd, 0.5 * Rc.Wd + 20.0 * FMath::Max(Bank, 1.0), Rc.Across);
			// (A gentle fill's side is its own reach's: it falls gently out across its course, and past either end of the
			// course at the valley's own slope, so it does not spread over the next reach's valley.)
			const double Perp = FMath::Sqrt(FMath::Max(Rc.Off * Rc.Off - Rc.Beyond * Rc.Beyond, 0.0));
			const double Rise = LandValleySlope * FMath::Max(Rc.Off - Plain, 0.0);
			const double RiseF = Rc.FillS * FMath::Max(Perp - Plain, 0.0) + LandValleySlope * Rc.Beyond;
			const double K = FMath::Min(0.2 * Plain, 0.5 * Rise), KF = FMath::Min(0.2 * Plain, 0.5 * RiseF);
			// (Inside a lake its valley only cuts, down to the lake's level: it fills nothing, which would raise the lake's bed
			// over its water. Where the land falls to the sea, a fill fades over half its own height above it: the river's
			// valley stops at the sea, and a floodplain held up to its edge would stand there as a cliff.)
			const double Cut = LandSoftMin(G0, Floor + Rise, K);
			const double Filled = -LandSoftMin(-Cut, -(Floor - RiseF), KF);
			// (Only a fill's sides past its floodplain fade so, as the sea's cells come to share the place with the land's,
			// over a few kilometres to the coast: under its channel and its floodplain it stands, or its water would stand
			// over the faded ground.)
			const double Coast = FMath::Lerp(1.0, 1.0 - FMath::SmoothStep(0.2, 0.5, SeaShare), FMath::SmoothStep(Plain, 2.0 * Plain, Rc.Off));
			const double Held = FMath::Lerp(Cut + (Filled - Cut) * Coast, Cut, InLake);
			// (A valley as wide as it reaches here: its floodplain and its sides out to the land about it.)
			const double Reach = Plain + (G0 > Floor ? (G0 - Floor) / LandValleySlope : (Floor - G0) / Rc.FillS);
			const double Wt = (1.0 - FMath::SmoothStep(2.0 * Reach, 4.0 * Reach, Asked)) * Rc.Fade;
			const double Change = (Held - G0) * Wt;
			// (How near, in its own floodplain's widths: inside its floodplain a river's valley is all but its alone.)
			const double Near = Rc.Off / Plain;
			const double Say = FMath::Abs(Change) / (0.01 + Near * Near * Near * Near);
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
	if (LakeMask > LakeEdge && G < LakeLevel) { W.LevelCm = W.bWater ? FMath::Max(W.LevelCm, LakeLevel) : LakeLevel; W.bWater = true; }
	// The level of the water beside it, where it is land on a lake's shore or a river's floodplain: the refinement's fine
	// detail thins out toward it, as it does toward the sea's.
	if (!W.bWater)
	{
		if (LakeMask > 0.1) { W.ShoreCm = LakeLevel; }
		else if (ShoreWt > 0.0) { W.ShoreCm = ShoreLevel / ShoreWt; }
	}
	return W;
}

void SlonkLand::CarveRivers(FLandModel& M, const FPlanetTerrainParams& P)
{
	M.RiverKnots.Reset();
	if (!M.HasWater() || M.NumRiverCells == 0 || P.bAirless || M.RiverBits.Num() == 0) { return; }
	const int32 N = M.N, NC = 6 * N * N;
	const double CellCm = M.RadiusCm * UE_DOUBLE_PI / (2.0 * N);
	constexpr double LakeEdge = 0.2;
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
	TArray<float> Land;
	TArray<uint8> InLake;
	TArray<double> HoldLevel;
	TArray<int32> HoldLast;
	Land.SetNumUninitialized(First[NR]);
	InLake.SetNumZeroed(First[NR]);
	HoldLevel.Init(-1.0, NR);
	HoldLast.Init(-1, NR);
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
			double LakeLv = 0.0;
			const bool bIn = M.LakeMaskAt(Mid, &LakeLv) > LakeEdge;
			if (bIn) { HoldLevel[i] = FMath::Max(HoldLevel[i], LakeLv); HoldLast[i] = j; }
			double Lo = bIn ? (double)NoLand : DryAt(Mid);
			if (j % 2 == 0)
			{
				const FVector Side = SideOf(C, T, Mid);
				for (const double Fr : { -1.0, -0.5, 0.5, 1.0 })
				{
					const FVector Ds = (Mid + Side * (Fr * Plain / M.RadiusCm)).GetSafeNormal();
					double SideLv = 0.0;
					if (M.LakeMaskAt(Ds, &SideLv) <= LakeEdge) { Lo = FMath::Min(Lo, DryAt(Ds)); }
					else { HoldLevel[i] = FMath::Max(HoldLevel[i], SideLv); HoldLast[i] = j; }
				}
			}
			Land[First[i] + j] = (float)FMath::Min(Lo, (double)NoLand);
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
	// A lake's outlet spills to a cell held at its lake's level (no higher than that cell's own), never lowered: every
	// lake's, a small one's too whose outflow is no river yet.
	TArray<double> Node;
	Node.SetNumUninitialized(NC);
	for (int32 C = 0; C < NC; ++C) { Node[C] = M.Surface[C]; }
	TMap<int32, double> Spills;
	for (int32 C = 0; C < NC; ++C)
	{
		if (!IsLakeCell(C)) { continue; }
		const int32 R = M.DownOf(C);
		if (IsRiverCell(R) && !IsLakeCell(R))
		{
			double& S = Spills.FindOrAdd(R, -1.0);
			S = FMath::Max(S, FMath::Min((double)M.Surface[C], (double)M.Surface[R]));
		}
	}
	auto SpillOf = [&Spills](int32 X) { const double* S = Spills.Find(X); return S ? *S : -1.0; };
	auto IsFree = [&](int32 X) { return IsRiverCell(X) && !IsLakeCell(X); };
	auto LevelOf = [&](int32 X) { return IsFree(X) ? Node[X] : (double)M.Surface[X]; };
	auto LeastLand = [&](int32 i)
	{
		float Lo = NoLand;
		for (int32 j = First[i]; j < First[i + 1]; ++j) { Lo = FMath::Min(Lo, Land[j]); }
		return (double)Lo;
	};
	// From the sources down: each cell no higher than the least land on any reach that runs into it (each reach's own land
	// carried down with it: a river that crosses a dip is lowered into it, and stays down until the land falls below it).
	for (const int32 C : Order)
	{
		if (!IsRiverCell(C)) { continue; }
		const int32 R = M.DownOf(C);
		const double Arrive = IsLakeCell(C) ? (double)M.Surface[C] : FMath::Min(Node[C], LeastLand(Slot[C]));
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
			// (Out of a lake to lower ground, or past one beside it: at the lake's level to the first piece's end past its
			// last station in or beside the lake's water.)
			const int32 HoldK = HoldLast[i] >= 0 ? FMath::Min((HoldLast[i] + Seg - 1) / Seg, 7) : -1;
			const double Hold = FMath::Min(FMath::Max(HoldLevel[i], B), A);
			Run.SetNumUninitialized(n + 1);
			double Least = A;
			for (int32 j = 0; j <= n; ++j)
			{
				if (HoldK < 0 || j > HoldK * Seg)
				{
					const float Lj = Land[First[i] + j];
					if (Lj < NoLand) { Least = FMath::Min(Least, (double)Lj); }
				}
				Run[j] = FMath::Max(Least, B);
			}
			for (int32 k = 7; k >= 0; --k)
			{
				if (k <= HoldK) { F[k] = FMath::Max(Hold, F[k + 1]); continue; }
				double Hi = Run[k * Seg];
				for (int32 j = k * Seg + 1; j < (k + 1) * Seg; ++j)
				{
					const double U = (double)(j - k * Seg) / Seg;
					Hi = FMath::Min(Hi, (Run[j] - F[k + 1] * U) / (1.0 - U));
				}
				F[k] = FMath::Clamp(Hi, F[k + 1], F[k + 1] + Smax * L / 8.0);
			}
			// (A lake's level, and the level a lake spills at, are never lowered.)
			if (bLakeC || SpillOf(C) >= 0.0) { F[0] = A; }
			// (The last piece no steeper than the reach as a whole: the cell it runs into is met as its other reaches meet it;
			// a stream joining a river that is not its own main stem comes in at its level over its last eighth, as a
			// stream graded to the river it joins does, rather than falling into its channel; and then each piece above it
			// no steeper than the most again, the reach brought down further where it must.)
			if (HoldK < 7)
			{
				const bool bJoins = IsFree(R) && M.UpOf(R) != C;
				F[7] = FMath::Min(F[7], bJoins ? F[8] : F[8] + (F[0] - F[8]) / 8.0);
				for (int32 k = 6; k > HoldK; --k) { F[k] = FMath::Min(F[k], F[k + 1] + Smax * L / 8.0); }
				if (!(bLakeC || SpillOf(C) >= 0.0)) { F[0] = FMath::Min(F[0], F[1] + Smax * L / 8.0); }
			}
			for (int32 k = 1; k <= 8; ++k) { F[k] = FMath::Min(F[k], F[k - 1]); }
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
	}

	// ---- where a reach's water still stands over the land it crosses (held at a lake's level), the side of the fill
	// under it: as gentle as reaches the land within its valley's full width ----
	ParallelFor(NR, [&](int32 i)
	{
		const int32 C = Cells[i], R = M.DownOf(C), n = Num[i];
		const double Aq = M.Surface[C], Bq = M.Surface[R];
		auto LevelAtT = [&](double T) { return Aq > Bq ? FLandModel::RecordLevel(Records[i], Aq, Bq, T) : Aq; };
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
	M.UpdateWater();
}

int32 SlonkLand::LakeSills(const FLandModel& M, const FPlanetTerrainParams& P, TArray<float>& InOutNotchM)
{
	const int32 N = M.N, NC = 6 * N * N;
	if (!M.HasWater() || P.bAirless || InOutNotchM.Num() != NC) { return 0; }
	constexpr double LakeEdge = 0.2;
	TSharedRef<FLandModel, ESPMode::ThreadSafe> Worn = MakeShared<FLandModel, ESPMode::ThreadSafe>();
	Worn->N = M.N; Worn->Delta = M.Delta; Worn->Rock = M.Rock; Worn->Mips = M.Mips;
	Worn->DeltaStep = M.DeltaStep; Worn->RadiusCm = M.RadiusCm; Worn->bAnyDelta = M.bAnyDelta;
	FPlanetTerrainParams Pd = P;
	Pd.Land = Worn;
	auto DryAt = [&Pd](const FVector& D) { return FMath::Max(SlonkTerrain::SampleStructure(Pd, D, 0.0).HeightCm, 0.0); };
	auto DirOf = [&M, N](int32 X) { const int32 NN = N * N, Fc = X / NN, Rr = X - Fc * NN; return M.CellDir(Fc, Rr % N, Rr / N); };

	// Each lake (its cells joined at sides or corners) and where it runs out: the cell of it, draining out of it, with the
	// most water.
	TArray<int32> Comp, Outlet;
	Comp.Init(-1, NC);
	{
		TArray<int32> Stack;
		for (int32 C = 0; C < NC; ++C)
		{
			if (Comp[C] >= 0 || M.Lake[C] < 100.f) { continue; }
			const int32 Id = Outlet.Num();
			Outlet.Add(-1);
			Stack.Reset();
			Stack.Add(C);
			Comp[C] = Id;
			while (Stack.Num() > 0)
			{
				const int32 X = Stack.Pop(EAllowShrinking::No);
				const int32 D = M.DownOf(X);
				if (D >= 0 && M.Lake[D] < 100.f && (Outlet[Id] < 0 || M.Flow[X] > M.Flow[Outlet[Id]])) { Outlet[Id] = X; }
				for (int32 K = 0; K < 8; ++K)
				{
					const int32 Nb = M.Neighbour(X, K);
					if (Comp[Nb] < 0 && M.Lake[Nb] >= 100.f) { Comp[Nb] = Id; Stack.Add(Nb); }
				}
			}
		}
	}
	// Its sill: the least land, without its water, its outflow crosses once out of the lake's water on to the cell it spills
	// to (along its course about every 500 m, and across its floodplain to its edges), the sea as its level.
	TArray<double> Sill;
	Sill.Init(-1.0, Outlet.Num());
	ParallelFor(Outlet.Num(), [&](int32 Id)
	{
		const int32 C = Outlet[Id];
		if (C < 0) { return; }
		const int32 R = M.DownOf(C);
		const double L = FMath::Acos(FMath::Clamp(FVector::DotProduct(DirOf(C), DirOf(R)), -1.0, 1.0)) * M.RadiusCm;
		const int32 n = 8 * FMath::Clamp(FMath::CeilToInt32(L / 4.0e5), 1, 64);
		const double Plain = LandFloodplainCm(LandRiverWidthCm(M.DischargeM3s(C)));
		double Least = 1.0e30;
		for (int32 j = 0; j <= n; ++j)
		{
			const double T = (double)j / n;
			const FVector Mid = M.RiverPoint(C, T);
			if (M.LakeMaskAt(Mid) > LakeEdge) { continue; }
			Least = FMath::Min(Least, DryAt(Mid));
			if (j % 2 == 0)
			{
				const FVector Side = FVector::CrossProduct(Mid, M.RiverPoint(C, T < 0.5 ? T + 0.01 : T - 0.01) - Mid).GetSafeNormal(1.0e-30);
				for (const double Fr : { -1.0, -0.5, 0.5, 1.0 })
				{
					const FVector Ds = (Mid + Side * (Fr * Plain / M.RadiusCm)).GetSafeNormal();
					if (M.LakeMaskAt(Ds) <= LakeEdge) { Least = FMath::Min(Least, DryAt(Ds)); }
				}
			}
		}
		Sill[Id] = Least < 1.0e29 ? Least : -1.0;
	}, EParallelForFlags::BackgroundPriority);
	// And its rim all round: the least land, without its water, just past where its water would end (its cells' share there
	// under a fifth, where the rim would otherwise be raised to hold it), on rings about each of its cells beside the land,
	// and the cell it lies in. A lake stands no higher than the lowest of its rim: the water would run out there.
	TArray<double> RimSill;
	TArray<int32> RimCell;
	RimSill.Init(1.0e30, Outlet.Num());
	RimCell.Init(-1, Outlet.Num());
	{
		TArray<double> LakeLevel;
		LakeLevel.Init(0.0, Outlet.Num());
		for (int32 C = 0; C < NC; ++C) { if (Comp[C] >= 0) { LakeLevel[Comp[C]] = M.Surface[C]; } }
		const double CellCm = M.RadiusCm * UE_DOUBLE_PI / (2.0 * N);
		TArray<float> RimAt;
		TArray<int32> RimAtCell;
		RimAt.Init(1.0e30f, NC);
		RimAtCell.Init(-1, NC);
		ParallelFor(NC, [&](int32 X)
		{
			if (Comp[X] < 0) { return; }
			bool bShore = false;
			for (int32 K = 0; K < 8 && !bShore; ++K) { bShore = M.Lake[M.Neighbour(X, K)] < 100.f; }
			if (!bShore) { return; }
			const double Lv = LakeLevel[Comp[X]];
			const FVector Dx = DirOf(X);
			const FVector E1 = FVector::CrossProduct(Dx, FMath::Abs(Dx.Z) < 0.9 ? FVector::ZAxisVector : FVector::XAxisVector).GetSafeNormal();
			const FVector E2 = FVector::CrossProduct(Dx, E1);
			double Least = 1.0e30;
			int32 LeastCell = -1;
			for (const double Rad : { 0.6, 0.75, 0.9 })
			{
				for (int32 a = 0; a < 16; ++a)
				{
					const double Ang = UE_DOUBLE_TWO_PI * a / 16.0;
					const FVector D = (Dx + (E1 * FMath::Cos(Ang) + E2 * FMath::Sin(Ang)) * (Rad * CellCm / M.RadiusCm)).GetSafeNormal();
					double Mlv = 0.0;
					const double Mk = M.LakeMaskAt(D, &Mlv);
					// (Just past its own water's end: another lake's rim is that lake's.)
					if (Mk <= 0.0 || Mk > LakeEdge || FMath::Abs(Mlv - Lv) > 1.0) { continue; }
					const double Dv = DryAt(D);
					if (Dv < Least) { Least = Dv; LeastCell = M.CellAt(D); }
				}
			}
			RimAt[X] = (float)FMath::Min(Least, 1.0e30);
			RimAtCell[X] = LeastCell;
		}, EParallelForFlags::BackgroundPriority);
		for (int32 X = 0; X < NC; ++X)
		{
			const int32 Id = Comp[X];
			if (Id < 0 || RimAt[X] >= 1.0e29f || RimAtCell[X] < 0 || Comp[RimAtCell[X]] == Id) { continue; }
			if (RimAt[X] < RimSill[Id]) { RimSill[Id] = RimAt[X]; RimCell[Id] = RimAtCell[X]; }
		}
	}
	// Each lake's way out: the cells from the one it spills to on down while the water there runs over its sill, and the lake
	// the way reaches, if it reaches one first.
	TArray<int32> NextLake;
	TArray<TArray<int32>> Paths;
	NextLake.Init(-1, Outlet.Num());
	Paths.SetNum(Outlet.Num());
	TArray<uint8> HasWay;
	HasWay.Init(0, Outlet.Num());
	for (int32 Id = 0; Id < Outlet.Num(); ++Id)
	{
		const int32 C = Outlet[Id];
		// (Where its rim is lower than the land its outflow crosses, its water runs out over the rim there instead: the way
		// out is breached from that cell down over the lowest cells beside it to land as low as the rim, not cut as deep as
		// the rim along its old outflow.)
		// (A lake with no way out at all, a closed basin's, runs out over its rim the same where its rim is lower than it.)
		if (RimCell[Id] >= 0 && (C < 0 || Sill[Id] < 0.0 ? RimSill[Id] < 1.0e29 : RimSill[Id] < Sill[Id] - 25.0))
		{
			// (The way that climbs least: over the cells about the rim's low point, the lowest first, out of the lake,
			// until it reaches land as low as the rim's least, another lake or the sea; taken only where it climbs no higher
			// than the lake's outflow would have to be cut, a few hundred cells at most.)
			TMap<int32, int32> From;
			TArray<TPair<float, int32>> Open;
			From.Add(RimCell[Id], -1);
			Open.HeapPush(TPair<float, int32>(M.Surface[RimCell[Id]], RimCell[Id]), [](const TPair<float, int32>& A, const TPair<float, int32>& B) { return A.Key < B.Key || (A.Key == B.Key && A.Value < B.Value); });
			int32 End = -1, Seen = 0;
			while (Open.Num() > 0 && Seen < 512)
			{
				TPair<float, int32> It;
				Open.HeapPop(It, [](const TPair<float, int32>& A, const TPair<float, int32>& B) { return A.Key < B.Key || (A.Key == B.Key && A.Value < B.Value); }, EAllowShrinking::No);
				++Seen;
				const int32 X = It.Value;
				if ((Comp[X] >= 0 && Comp[X] != Id) || M.Surface[X] <= RimSill[Id]) { End = X; break; }
				for (int32 K = 0; K < 8; ++K)
				{
					const int32 Nb = M.Neighbour(X, K);
					if (Comp[Nb] == Id || From.Contains(Nb)) { continue; }
					From.Add(Nb, X);
					Open.HeapPush(TPair<float, int32>(M.Surface[Nb], Nb), [](const TPair<float, int32>& A, const TPair<float, int32>& B) { return A.Key < B.Key || (A.Key == B.Key && A.Value < B.Value); });
				}
			}
			const double OutWay = C >= 0 && Sill[Id] >= 0.0 ? Sill[Id] : 1.0e30;
			if (End >= 0)
			{
				// (Its cells, from the rim's low point on, the highest it crosses the most the breach is cut.)
				TArray<int32> Way;
				for (int32 X = End; X >= 0; X = From[X]) { Way.Insert(X, 0); }
				double Highest = 0.0;
				for (const int32 X : Way) { if (Comp[X] < 0) { Highest = FMath::Max(Highest, (double)M.Surface[X]); } }
				if (Highest - RimSill[Id] < 2.0e4 || OutWay > 1.0e29)
				{
					Sill[Id] = RimSill[Id];
					HasWay[Id] = 1;
					for (const int32 X : Way)
					{
						if (Comp[X] >= 0 && Comp[X] != Id) { NextLake[Id] = Comp[X]; break; }
						Paths[Id].Add(X);
					}
					continue;
				}
			}
			// (Where its rim's low point leads to no lower land, a pocket of the land by the lake, the lake comes down to it all
			// the same, by its own outflow: it would not stand over it.)
			if (C >= 0 && Sill[Id] >= 0.0) { Sill[Id] = FMath::Min(Sill[Id], RimSill[Id]); }
		}
		if (C < 0 || Sill[Id] < 0.0) { continue; }
		HasWay[Id] = 1;
		for (int32 X = M.DownOf(C), Steps = 0; X >= 0 && M.Surface[X] > Sill[Id] && Steps < 4 * N; X = M.DownOf(X), ++Steps)
		{
			if (M.Lake[X] >= 100.f) { NextLake[Id] = Comp[X]; break; }
			Paths[Id].Add(X);
		}
	}
	// The level each comes down to: its sill, but not through another lake below it, and so no lower than the level that
	// one comes down to (worked out from the foot of each chain of lakes up, so a chain comes down at once); a lake with no
	// way out, or none under it, stays.
	TArray<double> Level, NewLevel;
	Level.Init(0.0, Outlet.Num());
	NewLevel.Init(-1.0, Outlet.Num());
	for (int32 C = 0; C < NC; ++C) { if (Comp[C] >= 0) { Level[Comp[C]] = M.Surface[C]; } }
	TArray<int32> Chain;
	for (int32 Id = 0; Id < Outlet.Num(); ++Id)
	{
		Chain.Reset();
		for (int32 X = Id; X >= 0 && NewLevel[X] < 0.0 && Chain.Num() <= Outlet.Num(); X = NextLake[X]) { Chain.Add(X); }
		for (int32 c = Chain.Num() - 1; c >= 0; --c)
		{
			const int32 X = Chain[c];
			double Lv = Level[X];
			if (HasWay[X] && Sill[X] >= 0.0)
			{
				const double Below = NextLake[X] >= 0 && NewLevel[NextLake[X]] >= 0.0 ? NewLevel[NextLake[X]] : (NextLake[X] >= 0 ? Level[NextLake[X]] : -1.0);
				Lv = FMath::Min(Lv, FMath::Max(Sill[X], Below));
			}
			NewLevel[X] = Lv;
		}
	}
	// Where a lake comes down a quarter metre and more, the way its water runs out notched down to its new level (for the
	// water's flood alone: the land is as it is).
	int32 Lowered = 0;
	for (int32 Id = 0; Id < Outlet.Num(); ++Id)
	{
		if (!HasWay[Id] || NewLevel[Id] > Level[Id] - 25.0) { continue; }
		++Lowered;
		const float DownM = (float)(NewLevel[Id] / 100.0);
		for (const int32 X : Paths[Id]) { if (M.Surface[X] > NewLevel[Id]) { InOutNotchM[X] = FMath::Min(InOutNotchM[X], DownM); } }
	}
	return Lowered;
}
