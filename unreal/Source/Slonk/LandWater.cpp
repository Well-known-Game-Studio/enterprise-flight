// Slonk - the lakes and rivers a world's worn land model holds, read onto the land wherever it is sampled
// (LandModel.h, FLandModel::WaterAt).
//
// The model's cells are tens of km across; its water is laid out finer than them. A lake fills its hollow to its level
// wherever the field's ground lies under it, so its shores follow the land's own contours. A river runs from each of its
// cells to the cell it drains to along a smooth curve through their middles, winding in meanders where it is flat, its
// width and depth going as its flow; the land about it is held to its valley, a floodplain just over its level with
// sides rising from it at a valley's slope (a V through uplands, not a slot), and its channel is cut into the floor. A
// lake's rim is raised where its cells give out, so its water thins to a shore. All of it is a function of direction,
// the same on every chunk and every worker; far from any water it costs a lookup.

#include "LandModel.h"
#include "Algo/Sort.h"

namespace
{
	/** A river's width and depth, cm, by its flow (m3/s): hydraulic geometry, w = 3 Q^0.5 m and d = 0.35 Q^0.4 m. */
	FORCEINLINE double LandRiverWidthCm(double Q) { return 300.0 * FMath::Sqrt(Q); }
	FORCEINLINE double LandRiverDepthCm(double Q) { return 35.0 * FMath::Pow(Q, 0.4); }
	/** How far a river's floodplain reaches to a side of its middle, cm: eight widths and 200 m. */
	FORCEINLINE double LandFloodplainCm(double WidthCm) { return 8.0 * WidthCm + 2.0e4; }
	/** The steepest a valley's side is eased to where the hills stand over its river (rise over run). */
	constexpr double LandValleySlope = 0.35;
	/** WaterNear's bits. */
	constexpr uint8 LandNearBit = 1, LandRiverBit = 2, LandLakeBit = 4;

	FVector2D LandCatmull2(const FVector2D& A, const FVector2D& B, const FVector2D& C, const FVector2D& D, double T)
	{
		const double T2 = T * T, T3 = T2 * T;
		return 0.5 * ((-T3 + 2.0 * T2 - T) * A + (3.0 * T3 - 5.0 * T2 + 2.0) * B + (-3.0 * T3 + 4.0 * T2 + T) * C + (T3 - T2) * D);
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
	const int32 NC = Delta.Num();
	if (!IsValid() || Down.Num() != NC || Surface.Num() != NC || Flow.Num() != NC || Lake.Num() != NC) { return; }
	WaterNear.SetNumZeroed(NC);
	for (int32 C = 0; C < NC; ++C)
	{
		const bool bRiver = IsRiver(C), bLake = Lake[C] >= 100.f;
		if (!bRiver && !bLake) { continue; }
		WaterNear[C] |= LandNearBit | (bRiver ? LandRiverBit : 0) | (bLake ? LandLakeBit : 0);
		for (int32 K = 0; K < 8; ++K) { WaterNear[Neighbour(C, K)] |= LandNearBit; }
	}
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

	// ---- lakes: the lake cells among the four about it, its level the nearest one's ----
	double LakeMask = 0.0, LakeLevel = 0.0, LakeBest = -1.0;
	{
		const int32 X0 = FMath::FloorToInt32(X), Y0 = FMath::FloorToInt32(Y);
		const double Tx = X - X0, Ty = Y - Y0;
		for (int32 b = 0; b < 2; ++b)
		{
			for (int32 a = 0; a < 2; ++a)
			{
				const int32 C = CellOff(F, X0 + a, Y0 + b);
				if (!(WaterNear[C] & LandLakeBit)) { continue; }
				const double Wt = (a ? Tx : 1.0 - Tx) * (b ? Ty : 1.0 - Ty);
				LakeMask += Wt;
				if (Wt > LakeBest) { LakeBest = Wt; LakeLevel = Surface[C]; }
			}
		}
	}

	// Inside a lake its water is the lake's, wherever its bed lies (under the sea's level too, a hollow the field sinks
	// there: the lake stands over it at its own level); its rivers' valleys and channels are its bed.
	const double InLake = FMath::SmoothStep(0.2, 0.6, LakeMask);
	if (GroundCm < 0.0)
	{
		if (LakeMask > 0.5 && GroundCm < LakeLevel) { W.bWater = true; W.LevelCm = LakeLevel; W.Lake = (float)LakeMask; }
		return W;
	}

	// ---- rivers: from the river cells about it, each along its curve to the cell it drains to ----
	const FVector E1 =FVector::CrossProduct(Dir, FMath::Abs(Dir.Z) < 0.9 ? FVector::ZAxisVector : FVector::XAxisVector).GetSafeNormal();
	const FVector E2 = FVector::CrossProduct(Dir, E1);
	auto Flat = [&](int32 C)
	{
		const int32 NN = N * N, Fc = C / NN, Rr = C - Fc * NN;
		const FVector D = CellDir(Fc, Rr % N, Rr / N) - Dir;
		return FVector2D(FVector::DotProduct(D, E1), FVector::DotProduct(D, E2)) * RadiusCm;
	};
	const double Asked = FMath::Max(MinWavelengthCm, 0.0);
	// The lake's rim: where its cells give out, ground the field sinks under its level is raised to just over it, so the
	// water thins to a shore there rather than standing over a drop to lower ground beyond.
	double G = GroundCm;
	if (LakeMask > 0.0 && G < LakeLevel + 100.0)
	{
		const double Rim = FMath::SmoothStep(0.0, 0.05, LakeMask) * (1.0 - FMath::SmoothStep(0.05, 0.3, LakeMask));
		G = FMath::Lerp(G, FMath::Max(G, LakeLevel + 100.0), Rim);
	}
	// Each river near it: where it lies across the river's course, and the river there.
	struct FReach { double Across, Level, Wd, Dp; };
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
			// The cell it comes from (its main stem's, the largest inflow) and the one it goes on to.
			const int32 Up = UpOf(C), RR = DownOf(R);
			const FVector2D Pc = Flat(C), Pr = Flat(R);
			const FVector2D Pu = Up >= 0 ? Flat(Up) : Pc * 2.0 - Pr;
			const FVector2D Prr = RR >= 0 ? Flat(RR) : Pr * 2.0 - Pc;
			// The nearest point of its curve (eight pieces of a cubic through them), the sample at the plane's origin.
			double BestD2 = TNumericLimits<double>::Max(), BestT = 0.0;
			FVector2D BestP = Pc, BestTan = Pr - Pc, Prev = Pc;
			for (int32 s = 1; s <= 8; ++s)
			{
				const FVector2D Pt = LandCatmull2(Pu, Pc, Pr, Prr, s / 8.0);
				const FVector2D Seg = Pt - Prev;
				const double L2 = FMath::Max(Seg.SizeSquared(), 1.0);
				const double Uu = FMath::Clamp(-FVector2D::DotProduct(Prev, Seg) / L2, 0.0, 1.0);
				const FVector2D Q = Prev + Seg * Uu;
				const double D2 = Q.SizeSquared();
				if (D2 < BestD2) { BestD2 = D2; BestT = (s - 1 + Uu) / 8.0; BestP = Q; BestTan = Seg; }
				Prev = Pt;
			}
			const double Dist = FMath::Sqrt(BestD2);
			const double Qm3 = DischargeM3s(C);
			const double Wd = LandRiverWidthCm(Qm3), Dp = LandRiverDepthCm(Qm3), Plain = LandFloodplainCm(Wd);
			// (Its level: its cells', falling along it; by a lake, raised to the lake's as it leaves it, so the lake's water runs
			// on into its river's rather than standing over its valley.)
			double Level = FMath::Lerp((double)Surface[C], (double)Surface[R], BestT);
			if (LakeMask > 0.05) { Level = FMath::Lerp(Level, FMath::Max(Level, LakeLevel), FMath::SmoothStep(0.05, 0.3, LakeMask)); }
			// How far it reaches: its floodplain, then its valley's sides out to where they meet the land as it stands
			// (held within half a cell).
			if (Dist > FMath::Min(Plain + FMath::Abs(G - Level) / LandValleySlope, 0.45 * CellCm) + 1.5 * Wd) { continue; }
			// Its meanders, where it runs flat: a wander about its curve of up to a width and a fifth, eleven widths long.
			const double SegCm = FMath::Max((Pr - Pc).Size(), 1.0);
			const double Fall = FMath::Max((double)Surface[C] - (double)Surface[R], 0.0) / SegCm;
			const double Wander = 1.2 * Wd * (1.0 - FMath::SmoothStep(2.0e-4, 2.0e-3, Fall));
			const FVector OnCurve = (Dir + (E1 * BestP.X + E2 * BestP.Y) / RadiusCm).GetSafeNormal();
			const double Meander = Wander * SlonkTerrain::Noise3(OnCurve * (RadiusCm / (11.0 * Wd)) + FVector(5.1, 9.7, 3.3));
			const double Side = BestTan.X * -BestP.Y - BestTan.Y * -BestP.X;
			Reaches[NumReaches++] = { FMath::Abs((Side >= 0.0 ? Dist : -Dist) - Meander), Level, Wd, Dp };
		}
	}
	// Farthest first, so the nearest river has the last word: each river's valley the land is held to, its floodplain flat
	// at just over its level and its sides rising (and falling) from it at the valley's slope, so the land is cut down where
	// it stands over that and filled where it lies under it, and left as it is beyond (softly, so its sides meet the land
	// without a crease). Coarse samples leave a valley finer than them as it was; inside a lake the valleys are its bed.
	Algo::Sort(MakeArrayView(Reaches, NumReaches), [](const FReach& A, const FReach& B) { return A.Across > B.Across; });
	auto SoftMin = [](double A, double B, double K) { const double H = FMath::Max(K - FMath::Abs(A - B), 0.0) / K; return FMath::Min(A, B) - H * H * K * 0.25; };
	double Bed = TNumericLimits<double>::Max(), RiverLevel = 0.0, BestRatio = 1.0, Valley = 0.0;
	bool bChannel = false;
	for (int32 r = 0; r < NumReaches; ++r)
	{
		const FReach& Rc = Reaches[r];
		const double Plain = LandFloodplainCm(Rc.Wd), Bank = 0.3 * Rc.Dp + 30.0;
		const double Floor = Rc.Level + Bank * FMath::SmoothStep(0.5 * Rc.Wd, 0.5 * Rc.Wd + 20.0 * Bank, Rc.Across);
		const double Rise = LandValleySlope * FMath::Max(Rc.Across - Plain, 0.0);
		const double Lod = (1.0 - FMath::SmoothStep(2.0 * Plain, 4.0 * Plain, Asked)) * (1.0 - InLake);
		const double K = 0.2 * Plain;
		const double Held = -SoftMin(-SoftMin(G, Floor + Rise, K), -(Floor - Rise), K);
		G = FMath::Lerp(G, Held, Lod);
		Valley = FMath::Max(Valley, (1.0 - FMath::SmoothStep(Plain, 2.0 * Plain, Rc.Across)) * Lod);
		// Its channel, cut into the floor: a parabola to its depth across its width, its water at its level. Not cut
		// where the sample is coarser than the river.
		const double LodChannel = 1.0 - FMath::SmoothStep(Rc.Wd, 2.0 * Rc.Wd, Asked);
		const double Ratio = Rc.Across / (0.5 * Rc.Wd);
		if (LodChannel > 0.0 && Ratio < 1.0 && InLake < 0.5)
		{
			Bed = FMath::Min(Bed, Rc.Level - Rc.Dp * (1.0 - Ratio * Ratio) * LodChannel);
			W.River = FMath::Max(W.River, (float)((1.0 - Ratio) * LodChannel));
			if (Ratio < BestRatio && LodChannel > 0.5) { BestRatio = Ratio; RiverLevel = Rc.Level; bChannel = true; }
		}
	}
	if (Bed < TNumericLimits<double>::Max()) { G = FMath::Min(G, Bed); }
	W.GroundCm = G;
	W.Banks = (float)Valley;
	if (bChannel && G < RiverLevel) { W.bWater = true; W.LevelCm = RiverLevel; }
	// The lake over it all where the ground lies under its level.
	W.Lake = (float)LakeMask;
	if (LakeMask > 0.05 && G < LakeLevel) { W.bWater = true; W.LevelCm = LakeLevel; }
	return W;
}
