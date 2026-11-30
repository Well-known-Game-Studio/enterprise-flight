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
	const int32 NC = Delta.Num();
	if (!IsValid() || Down.Num() != NC || Surface.Num() != NC || Flow.Num() != NC || Lake.Num() != NC) { return; }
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
	double Bed = TNumericLimits<double>::Max(), RiverLevel = 0.0, BestRatio = 1.0, Valley = 0.0, ShoreLevel = 0.0, ShoreWt = 0.0;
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
		struct FReach { double Across, Off, Level, Wd, Dp, Fade, Coast; };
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
				// Its flow, width and depth there, on from this cell's to the next's along a main stem.
				const double Qm3 = FMath::Lerp(DischargeM3s(C), bStem ? DischargeM3s(R) : DischargeM3s(C), BestT);
				const double Wd = LandRiverWidthCm(Qm3), Dp = LandRiverDepthCm(Qm3);
				// Its meanders, where it runs flat: a wander about its curve of up to a width and a fifth, eleven widths long.
				const double Fall = FMath::Lerp(FallOf(C, R), bStem ? FallOf(R, RR) : FallOf(C, R), BestT);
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
				// Its level: its cells', falling along it; by a lake, the lake's as it nears it, coming in or going out; into the
				// sea, no higher than the land about its mouth stands, so it comes down to the sea's as the land does.
				double Level = FMath::Lerp((double)Surface[C], (double)Surface[R], BestT);
				if (LakeMask > 0.0) { Level = FMath::Lerp(Level, LakeLevel, Lakeward); }
				const bool bMouth = RR < 0 && Surface[R] <= 0.f;
				if (bMouth) { Level = FMath::Min(Level, FMath::Max(GroundCm, 0.0)); }
				Reaches[NumReaches++] = { FMath::Abs((Side >= 0.0 ? Dist : -Dist) - Meander), Dist, Level, Wd, Dp,
					1.0 - FMath::SmoothStep(LandValleyFull * CellCm, LandValleyEnd * CellCm, Dist), bMouth ? FMath::Max(GroundCm, 0.0) : -1.0 };
			}
		}
		// Each river's valley the land is held to: its floodplain at its level and the valley's sides rising and falling from
		// the floodplain's edge at the valley's slope, the land cut down where it stands over that and filled where it lies
		// under it, and left as it is beyond (exactly: the crease where a side meets the land is rounded only as much as half
		// the side's own rise, so a floodplain is never lifted). It fades out with distance from the river by half a cell;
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
			const double Rise = LandValleySlope * FMath::Max(Rc.Off - Plain, 0.0);
			const double K = FMath::Min(0.2 * Plain, 0.5 * Rise);
			// (Inside a lake its valley only cuts, down to the lake's level: it fills nothing, which would raise the lake's bed
			// over its water.)
			const double Cut = LandSoftMin(G0, Floor + Rise, K);
			const double Held = FMath::Lerp(-LandSoftMin(-Cut, -(Floor - Rise), K), Cut, InLake);
			// (A valley as wide as it reaches here: its floodplain and its sides out to the land about it.)
			const double Reach = Plain + FMath::Abs(G0 - Floor) / LandValleySlope;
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
				if (Ratio < BestRatio && LodChannel > 0.5) { BestRatio = Ratio; RiverLevel = Rc.Level; bChannel = true; }
			}
		}
		if (PullWt > 0.0) { G = G0 + Pull / PullWt; }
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
