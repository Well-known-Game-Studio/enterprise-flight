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
#include "RiverMargins.h"
#include "Async/ParallelFor.h"
#include "Algo/BinarySearch.h"
#include "Algo/Sort.h"

namespace
{
	/** A river's width and depth, cm, by its flow (m3/s): hydraulic geometry, w = 3 Q^0.5 m and d = 0.35 Q^0.4 m. */
	FORCEINLINE double LandRiverWidthCm(double Q) { return 300.0 * FMath::Sqrt(Q); }
	FORCEINLINE double LandRiverDepthCm(double Q) { return 35.0 * FMath::Pow(Q, 0.4); }
	/** How far a river's floodplain reaches to a side of its middle, cm: eight widths and 200 m. */
	FORCEINLINE double LandFloodplainCm(double WidthCm) { return 8.0 * WidthCm + 2.0e4; }
	/** How far a river's flat floor reaches to a side of its middle: SlonkLand::ValleyFloorCm. */
	FORCEINLINE double LandValleyFloorCm(double WidthCm, double Fall, double Hardness, double RiseCm)
	{
		return SlonkLand::ValleyFloorCm(WidthCm, Fall, (float)Hardness, RiseCm);
	}
	/** A hinge rounded over r to either side of its knee: 0 under -r, u over r, and a parabola between, its slope running
	 *  smoothly from 0 to 1 (a valley's wall rising from its floor without a hard edge). */
	FORCEINLINE double LandHinge(double U, double R) { return U <= -R ? 0.0 : (U >= R ? U : FMath::Square(U + R) / (4.0 * R)); }
	/** The steepest a river's water runs (rise over run): steeper, it falls (RiverFalls). */
	constexpr double LandWaterSteepest = 0.49;
	/** The steepest a valley's side is eased to where the hills stand over its river (rise over run). */
	constexpr double LandValleySlope = SlonkLand::ValleySlope;
	/** How far from its course a river's valley reaches, in cells (FLandModel::ValleyCellCm's): whole to the first, faded out
	 *  by the second. */
	constexpr double LandValleyFull = 0.3, LandValleyEnd = 0.45;
	/** The cell a world's rivers and deltas are sized for, cm: its own, or where those are finer FErosionSettings::CellsFor's. */
	double LandSizedCellCm(double RadiusCm, int32 N) { return RadiusCm * UE_DOUBLE_PI / (2.0 * FMath::Clamp(N, 1, FErosionSettings::CellsFor)); }
	/** The cell a river of a discharge (m3/s) has its valley's reach by, cm: its own cell, and on finer cells than CellsFor's as
	 *  much wider as holds its floodplain and a kilometre and a half of its sides, up to those. */
	double LandValleyCellCm(double RadiusCm, int32 N, double Q)
	{
		const double CellCm = RadiusCm * UE_DOUBLE_PI / (2.0 * FMath::Max(N, 1));
		if (N <= FErosionSettings::CellsFor) { return CellCm; }
		return FMath::Clamp((1.3 * LandFloodplainCm(LandRiverWidthCm(Q)) + 1.5e5) / LandValleyFull, CellCm, LandSizedCellCm(RadiusCm, N));
	}
	/** A river's fall over a scarp: where the land along its course drops 10 m and more, and 1 in 7 and more, between two
	 *  stations of the carve. */
	constexpr double LandFallMinCm = 1000.0, LandFallSlope = 0.15;
	/** The steepest a fall's ramp on down the rest of its piece runs (with the disk's steps allowed for, under the water's
	 *  LandWaterSteepest), where it runs over more than LandFallRampShortT of its reach: a shorter one, under the water's. */
	constexpr double LandFallRampSteepest = 0.45, LandFallRampShortT = 1.0 / 64.0;
	/** A fall's bit for one over a lake's lip (RiverFalls). */
	constexpr uint32 LandFallLipBit = 1u << 11;

	/** The furthest a delta reaches out from where its river meets the sea, cm: 12 km on a world the Earth's size, as much
	 *  the less on a smaller (a reach on its sediment: the half disc it would build on a sea floor 20 m down). And the
	 *  most half the side of a delta's square may be: a cell and a half (LandSizedCellCm's). */
	double LandDeltaMaxCm(double RadiusCm, int32 N) { return FMath::Min(1.2e6 * RadiusCm / 6.371e8, 0.6 * LandSizedCellCm(RadiusCm, N)); }
	double LandDeltaHalfMaxCm(double RadiusCm, int32 N) { return 1.5 * LandSizedCellCm(RadiusCm, N); }
	/** The plane tangent at a direction, east and north, as a river mouth's outlet is kept in. */
	void LandFrame(const FVector& P, FVector& OutE1, FVector& OutE2)
	{
		OutE1 = FVector::CrossProduct(FMath::Abs(P.Z) < 0.99 ? FVector::ZAxisVector : FVector::XAxisVector, P).GetSafeNormal();
		OutE2 = FVector::CrossProduct(P, OutE1).GetSafeNormal();
	}
	/** WaterNear's bits. */
	constexpr uint8 LandNearBit = 1, LandRiverBit = 2, LandLakeBit = 4, LandMouthBit = 8, LandEstuaryBit = 16;
	/** And on cells finer than CellsFor's: a river whose valley reaches past half a cell, so into the cells two from its own;
	 *  and a cell within two of a river, for the samples so coarse that a river is drawn from there (RiverS). */
	constexpr uint8 LandWideBit = 32, LandFarBit = 64;

	/** A delta's shape's bytes (FLandModel::DeltaShapes): a head of LandShapeHead bytes (its cells a side; its channels; how
	 *  far its built land reaches from its middle, in 16ths of a cell; its plain's height at its apex, cm; its apex's
	 *  distance in from the sea, in 16ths of a cell; its banks, cm; two spare; its bytes in all, uint32; four spare), which of its cells are
	 *  land (built or there before) and which it built, a bit a cell (LandShapeFields makes the rest from them); then its
	 *  channels: each a head of LandChannelHead bytes (its points, with the one before its first; whether it is its river's
	 *  own run on; its widths at its ends, in 10 cm; its depth, cm) and its points (int16 along and across from the middle,
	 *  in 256ths of a cell, and its water's level there, uint16 cm). */
	constexpr int32 LandShapeHead = 20, LandChannelHead = 8, LandPointBytes = 6, LandMaxChannels = 16, LandMaxPoints = 24;
	/** How many cells in from its square's edges a delta builds no land and its channels stop: room for its front to fall
	 *  away to the sea's floor inside its square (LandFrontShare). */
	constexpr int32 LandShapeMargin = 9;
	FORCEINLINE uint16 LandGet16(const uint8* B) { return (uint16)(B[0] | (B[1] << 8)); }
	FORCEINLINE void LandPut16(TArray<uint8>& B, int32 V) { const uint16 U = (uint16)V; B.Add((uint8)(U & 0xFF)); B.Add((uint8)(U >> 8)); }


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

	/** A delta to grow: where (its middle and axes, as DeltaFrame has them), how large its square (half its side; its cells
	 *  a side), its river there (width and depth; its course's end in the plane and a point of it before that; its level
	 *  at the end), its plain's height at its apex and its banks, its sediment (cm3; 0: none, its channel only run on to
	 *  the sea) and how calm the sea is (0.15 open to waves, 1 sheltered). */
	struct FLandGrowIn
	{
		FVector O = FVector::ZeroVector, Ex = FVector::ZeroVector, Ey = FVector::ZeroVector;
		double RadiusCm = 0.0, HalfCm = 0.0;
		int32 G = 0;
		double Wd = 0.0, Dp = 0.0, ApexCm = 0.0, BankCm = 0.0, Volume = 0.0, Calm = 1.0;
		FVector2D End = FVector2D::ZeroVector, Before = FVector2D::ZeroVector;
		double EndLevelCm = 0.0;
		uint32 Seed = 0;
	};

	/** Distances over a square of cells to the nearest one a mask sets (in cells, middle to middle; 1e9 with none): two
	 *  passes of a chamfer. */
	void LandChamfer(int32 G, const TArray<uint8>& Src, TArray<float>& D)
	{
		D.Init(1.0e9f, G * G);
		for (int32 k = 0; k < G * G; ++k) { if (Src[k]) { D[k] = 0.f; } }
		constexpr float A = 1.f, B = 1.41421356f;
		for (int32 j = 0; j < G; ++j)
		{
			for (int32 i = 0; i < G; ++i)
			{
				float& V = D[j * G + i];
				if (i > 0) { V = FMath::Min(V, D[j * G + i - 1] + A); }
				if (j > 0)
				{
					V = FMath::Min(V, D[(j - 1) * G + i] + A);
					if (i > 0) { V = FMath::Min(V, D[(j - 1) * G + i - 1] + B); }
					if (i < G - 1) { V = FMath::Min(V, D[(j - 1) * G + i + 1] + B); }
				}
			}
		}
		for (int32 j = G - 1; j >= 0; --j)
		{
			for (int32 i = G - 1; i >= 0; --i)
			{
				float& V = D[j * G + i];
				if (i < G - 1) { V = FMath::Min(V, D[j * G + i + 1] + A); }
				if (j < G - 1)
				{
					V = FMath::Min(V, D[(j + 1) * G + i] + A);
					if (i < G - 1) { V = FMath::Min(V, D[(j + 1) * G + i + 1] + B); }
					if (i > 0) { V = FMath::Min(V, D[(j + 1) * G + i - 1] + B); }
				}
			}
		}
	}

	/** A shape's mask's bytes, a bit a cell. */
	FORCEINLINE int32 LandMaskBytes(int32 G) { return (G * G + 7) / 8; }

	// Derive the small distributaries once, when the mouth index is built.
	// Work in cell units, starting at exact parent knots. A route has to
	// cross newly deposited land and exit into open water. Reject routes
	// into the old shore or too close to an existing outlet.
	void LandDistributaries(const uint8* S, double CellCm, const TArray<uint8>& Built,
		const TArray<float>& Sd, int32 Seed, TArray<uint8>& Fields)
	{
		const int32 G = S[0], CountAt = Fields.Add(0);
		if (!S[1] || !LandGet16(S + 2) || CellCm <= 0.) { return; }
		const uint8* Ch = S + LandShapeHead + 2 * LandMaskBytes(G);
		const uint8* Channels[LandMaxChannels];
		for (int32 C = 0; C < S[1]; ++C)
		{
			Channels[C] = Ch;
			Ch += LandChannelHead + Ch[0] * LandPointBytes;
		}
		auto Point = [](const uint8* Curve, int32 K)
		{
			const uint8* P = Curve + LandChannelHead + K * LandPointBytes;
			return FVector2D((int16)LandGet16(P), (int16)LandGet16(P + 2)) / 256.;
		};
		auto Cell = [G](FVector2D P)
		{
			const int32 X = FMath::FloorToInt32(P.X + G * 0.5), Y = FMath::FloorToInt32(P.Y + G * 0.5);
			return X >= 0 && X < G && Y >= 0 && Y < G ? X + G * Y : -1;
		};
		TArray<FVector2D, TInlineAllocator<LandMaxChannels>> Tips;
		for (int32 C = 0; C < S[1]; ++C) { Tips.Add(Point(Channels[C], Channels[C][0] - 1)); }
		struct FSpan { FVector2D A, B; };
		TArray<FSpan, TInlineAllocator<64>> Spans;
		TArray<FVector2D, TInlineAllocator<6>> Forks;
		for (int32 C = 0; C < S[1]; ++C)
		{
			for (int32 I = 2; I < Channels[C][0]; ++I)
			{
				Spans.Add({ Point(Channels[C], I - 1), Point(Channels[C], I) });
			}
		}
		FRandomStream Rand(Seed);
		const int32 Limit = FMath::Min(6, LandMaxChannels - (int32)S[1]);
		for (int32 Try = 0; Try < 10 && Fields[CountAt] < Limit; ++Try)
		{
			for (int32 C = 0; C < S[1] && Fields[CountAt] < Limit; ++C)
			{
				const uint8* Parent = Channels[C];
				const int32 N = Parent[0];
				if (N < 4 || LandGet16(Parent + 2) < 180) { continue; }
				const int32 K = Rand.RandRange(1, N - 2);
				const FVector2D Start = Point(Parent, K);
				const int32 Root = Cell(Start);
				if (Root < 0 || !Built[Root] || Sd[Root] < 1.f) { continue; }
				const FVector2D Axis = (Point(Parent, K + 1) - Point(Parent, K - 1)).GetSafeNormal();
				const double Side = (Try + C) % 2 ? -1. : 1.;
				const FVector2D Out(-Axis.Y * Side, Axis.X * Side);
				const double Turn = Rand.FRandRange(0.48f, 1.05f), Phase = Rand.FRandRange(-1.9f, 1.9f);
				const double Width = LandGet16(Parent + 2) * Rand.FRandRange(0.46f, 0.76f);
				FVector2D Path[LandMaxPoints];
				Path[0] = Start - Axis * 0.6;
				Path[1] = Start;
				if (Axis.IsNearlyZero() || Forks.ContainsByPredicate([&](FVector2D P) { return (P - Start).SizeSquared() < 2.25; })) { continue; }
				// Carry momentum out of the parent, turning gradually toward
				// the nearest coast. A seeded bend is strongest on the plain.
				FVector2D Heading = Axis;
				int32 End = 0;
				for (int32 I = 2; I < LandMaxPoints - 3; ++I)
				{
					const FVector2D Prev = Path[I - 1];
					const int32 At = Cell(Prev);
					if (At < G || At >= G * (G - 1) || At % G == 0 || At % G == G - 1) { break; }
					const FVector2D Coast(Sd[At - 1] - Sd[At + 1], Sd[At - G] - Sd[At + G]);
					const double Bend = 0.96 * FMath::Sin(0.73 * I + Phase) + 0.33 * FMath::Sin(1.43 * I - Phase);
					const double Exit = 1. - FMath::SmoothStep(0., 2.5, (double)Sd[At]);
					const FVector2D Target = Axis + Out * (Turn + (1. - 0.80 * Exit) * Bend) + Coast * (0.17 + 0.35 * Exit);
					Heading = (0.43 * Heading + 0.57 * Target.GetSafeNormal()).GetSafeNormal();
					if (FVector2D::DotProduct(Heading, Axis) < 0.05) { break; }
					Path[I] = Prev + Heading * 0.94;
					const int32 Index = Cell(Path[I]);
					if (Index < 0 || (Sd[Index] > 0.f && !Built[Index])) { break; }
					if (Sd[Index] < -1.5f) { End = I; break; }
				}
				if (End < 6) { continue; }
				const double Separation = FMath::Max(2.2, 30. * Width / CellCm);
				if (Tips.ContainsByPredicate([&](const FVector2D& Tip) { return (Tip - Path[End]).SizeSquared() < Separation * Separation; })) { continue; }
				bool bCrossing = false;
				for (int32 I = 2; I <= End && !bCrossing; ++I)
				{
					bCrossing = Spans.ContainsByPredicate([&](const FSpan& Span)
					{
						return SlonkMargins::Crosses(Span.A, Span.B, Path[I - 1], Path[I]);
					});
				}
				if (bCrossing) { continue; }
				Forks.Add(Start);
				for (int32 I = 2; I <= End; ++I) { Spans.Add({ Path[I - 1], Path[I] }); }
				Tips.Add(Path[End]);
				// Another delta can overlap this one's offshore mask. Extend through
				// open cells, as the saved outlets do, without cutting the old coast.
				const int32 Mouth = End;
				const FVector2D Way = (Path[End] - Path[End - 1]).GetSafeNormal();
				double Run = 0.;
				for (double D = 0.5; D < G; D += 0.5)
				{
					const FVector2D Next = Path[Mouth] + Way * D;
					const int32 Index = Cell(Next);
					if (Index < 0 || Sd[Index] > -0.5f) { break; }
					Run = D;
				}
				if (Run >= 2.5)
				{
					for (const double D : { 1., 2., Run }) { Path[++End] = Path[Mouth] + Way * D; }
				}
				++Fields[CountAt];
				Fields.Add(static_cast<uint8>(End + 1));
				Fields.Add(2); // derived outlet, not a trunk or another braid
				LandPut16(Fields, FMath::RoundToInt32(Width));
				LandPut16(Fields, FMath::RoundToInt32(Width * 0.76));
				LandPut16(Fields, FMath::Max(1, FMath::RoundToInt32(0.62 * LandGet16(Parent + 6))));
				const double Level = LandGet16(Parent + LandChannelHead + K * LandPointBytes + 4);
				for (int32 I = 0; I <= End; ++I)
				{
					LandPut16(Fields, FMath::RoundToInt32(Path[I].X * 256.));
					LandPut16(Fields, FMath::RoundToInt32(Path[I].Y * 256.));
					LandPut16(Fields, FMath::RoundToInt32(Level * (1. - FMath::SmoothStep(1., Mouth - 2., (double)I))));
				}
			}
		}
	}

	// Build mouth bars once on the same grid used to blend the delta
	// front into the sea. Keep the source mask unchanged for routing.
	bool LandMouthBars(const uint8* S, const uint8* Extra, double CellWidth,
		const TArray<float>& Sd, const TArray<float>& Db, TArray<uint8>& IsLand, TArray<uint8>& Built)
	{
		const int32 G = S[0];
		if (!LandGet16(S + 2) || !S[1] || CellWidth <= 0.) { return false; }
		const uint8* Q = S + LandShapeHead + 2 * LandMaskBytes(G);
		TArray<float> Bars;
		Bars.SetNumZeroed(G * G);
		for (int32 C = 0; C < S[1] + Extra[0]; ++C)
		{
			if (C == S[1]) { Q = Extra + 1; }
			const uint8* Curve = Q;
			Q += LandChannelHead + Curve[0] * LandPointBytes;
			const double Load = FMath::Clamp(LandGet16(Curve + 4) * 10. / CellWidth, 0.12, 1.);
			auto Point = [Curve, G](int32 K)
			{
				const uint8* P = Curve + LandChannelHead + K * LandPointBytes;
				return FVector2D((int16)LandGet16(P), (int16)LandGet16(P + 2)) / 256. + FVector2D(G * 0.5 - 0.5);
			};
			auto Index = [G](FVector2D P)
			{
				const int32 X = FMath::RoundToInt32(P.X), Y = FMath::RoundToInt32(P.Y);
				return X >= 0 && X < G && Y >= 0 && Y < G ? X + G * Y : -1;
			};
			for (int32 K = 2; K < Curve[0]; ++K)
			{
				const FVector2D A = Point(K - 1), B = Point(K);
				const int32 From = Index(A), To = Index(B);
				if (From < 0 || To < 0 || Sd[From] < 0.f || Sd[To] >= 0.f || Db[From] > 1.f) { continue; }
				const FVector2D Centre = FMath::Lerp(A, B, Sd[From] / (Sd[From] - Sd[To]));
				const FVector2D Axis = (B - A).GetSafeNormal(), Right(-Axis.Y, Axis.X);
				const double Drift = FMath::Sin(A.X * 1.7 + A.Y * 0.58);
				const int32 I = FMath::RoundToInt32(Centre.X), J = FMath::RoundToInt32(Centre.Y);
				for (int32 Y = FMath::Max(0, J - 6); Y <= FMath::Min(G - 1, J + 6); ++Y)
				{
					for (int32 X = FMath::Max(0, I - 6); X <= FMath::Min(G - 1, I + 6); ++X)
					{
						const int32 Id = X + Y * G;
						if (Sd[Id] > 0.f) { continue; }
						const FVector2D Offset = FVector2D(X, Y) - Centre;
						const double Bar = SlonkMargins::Deposit(FVector2D::DotProduct(Offset, Axis),
							FVector2D::DotProduct(Offset, Right), Load, Drift);
						Bars[Id] = FMath::Max(Bars[Id], (float)Bar);
					}
				}
				break;
			}
		}
		// A local offset to the distance field would steepen the seabed
		// at the seaward edge of each lobe. Extend the masks and let the
		// same distance transform grade the new shoreline into the shelf.
		bool bChanged = false;
		for (int32 I = 0; I < Bars.Num(); ++I)
		{
			if (Bars[I] <= 0.f || Sd[I] + Bars[I] < 0.15f || Db[I] > Bars[I] + 0.5f) { continue; }
			IsLand[I] = Built[I] = 1;
			bChanged = true;
		}
		return bChanged;
	}

	/** Each cell's distance in to the sea (the land, built or there before; out at sea, from the land, negative), in cells,
	 *  in 8ths of one and within 16; and the share of it the delta built, out from what it built over three cells, in
	 *  255ths: from which cells are land and which it built (the carve and MarkMouths alike). */
	void LandShapeFields(int32 G, const TArray<uint8>& IsLand, const TArray<uint8>& Built, TArray<float>& Sd, TArray<float>& Bs, TArray<float>* OutToBuilt = nullptr)
	{
		const int32 GG = G * G;
		TArray<uint8> IsSea;
		IsSea.SetNumUninitialized(GG);
		for (int32 k = 0; k < GG; ++k) { IsSea[k] = IsLand[k] ? 0 : 1; }
		TArray<float> ToWater, ToLand, ToBuilt;
		LandChamfer(G, IsSea, ToWater);
		LandChamfer(G, IsLand, ToLand);
		LandChamfer(G, Built, ToBuilt);
		Sd.SetNumUninitialized(GG);
		Bs.SetNumUninitialized(GG);
		for (int32 k = 0; k < GG; ++k)
		{
			Sd[k] = IsLand[k] ? FMath::Min(ToWater[k] - 0.5f, 15.875f) : FMath::Max(0.5f - ToLand[k], -15.875f);
			Sd[k] = FMath::RoundToFloat(Sd[k] * 8.f) / 8.f;
			Bs[k] = Built[k] ? 1.f : (float)(1.0 - FMath::SmoothStep(0.5, 3.0, (double)ToBuilt[k]));
			Bs[k] = FMath::RoundToFloat(Bs[k] * 255.f) / 255.f;
		}
		if (OutToBuilt)
		{
			OutToBuilt->SetNumUninitialized(GG);
			for (int32 k = 0; k < GG; ++k) { (*OutToBuilt)[k] = FMath::RoundToFloat(FMath::Min(ToBuilt[k], 15.9375f) * 16.f) / 16.f; }
		}
	}
	/** A delta's share built from how far a place lies from what it built (in cells; as LandShapeFields has it), and its
	 *  front's: whole out to three cells, fading out to nine, so the front falls on past the built land to meet the sea's
	 *  floor rather than stopping over it. */
	FORCEINLINE double LandBuiltShare(double D) { return 1.0 - FMath::SmoothStep(0.5, 3.0, D); }
	FORCEINLINE double LandFrontShare(double D) { return 1.0 - FMath::SmoothStep(3.0, 9.0, D); }
	/** A shape's two masks (land, built) read out, a byte a cell. */
	void LandShapeMasks(const uint8* S, TArray<uint8>& IsLand, TArray<uint8>& Built)
	{
		const int32 G = S[0], GG = G * G, MB = LandMaskBytes(G);
		IsLand.SetNumUninitialized(GG);
		Built.SetNumUninitialized(GG);
		for (int32 k = 0; k < GG; ++k)
		{
			IsLand[k] = (S[LandShapeHead + (k >> 3)] >> (k & 7)) & 1;
			Built[k] = (S[LandShapeHead + MB + (k >> 3)] >> (k & 7)) & 1;
		}
	}

	/**
	 * Grows a delta out from where its river meets the sea as its sediment builds it (a reduced model of how deltas grow),
	 * on a square of cells of the land without its water, into Out (LandShapeHead's layout):
	 *  - its river's channel runs on from its course's end, two and a half of its widths a step, winding a little: out into
	 *    the sea; or, where its course ends short of it, on down across the land toward where the sea is nearest, never
	 *    more than two metres up over its water;
	 *  - where it runs through the sea, or land lower than its plain, it builds land about itself (its levees), and the sea
	 *    about its mouth beside land fills in after it (the wider where the sea is open to waves, which spread what it brings
	 *    along the coast);
	 *  - so far out past its last parting, a bar at its mouth parts it in two, each with a share of its water and as much
	 *    narrower (fewer where the waves are stronger); and every so often its longest arm is let go of and a new one breaks
	 *    out of a channel further up, toward the nearer open water (an avulsion), so the delta builds lobe by lobe;
	 *  - until its sediment is spent, each cell it builds costing its plain's height over the bed there (deep water costs
	 *    the more). Where the sea is open to waves, its front is smoothed after, as they spread it along the coast.
	 * Then each cell's distance in to the sea (the land, built or there before) and the share of it the delta built, out
	 * from what it built over three cells; and its channels' water: falling along each from where it parts (its river's own
	 * from its course's end), no higher than its plain less its banks where it built land, the land less them off it, and
	 * at the sea's out at sea. Deterministic: the same delta for the same mouth.
	 */
	void LandGrowDelta(const FLandGrowIn& In, const TFunctionRef<double(const FVector&)>& SeaAt, TArray<uint8>& Out)
	{
		const int32 G = In.G, GG = G * G;
		const double Hs = In.HalfCm, H = 2.0 * Hs / G;
		uint32 Rs = In.Seed * 2654435761u + 0x9E3779B9u;
		if (Rs == 0) { Rs = 1; }
		auto Rng = [&Rs]() { Rs ^= Rs << 13; Rs ^= Rs >> 17; Rs ^= Rs << 5; return (double)(Rs & 0xFFFFFF) / 16777216.0; };
		auto Where = [&](const FVector2D& L) { return (In.O + (In.Ex * L.X + In.Ey * L.Y) / In.RadiusCm).GetSafeNormal(); };
		auto Mid = [&](int32 k) { return FVector2D(-Hs + (k % G + 0.5) * H, -Hs + (k / G + 0.5) * H); };
		auto CellOf = [&](const FVector2D& L)
		{
			const int32 I = FMath::FloorToInt32((L.X + Hs) / H), J = FMath::FloorToInt32((L.Y + Hs) / H);
			return I >= 0 && I < G && J >= 0 && J < G ? J * G + I : -1;
		};
		auto Inner = [&](int32 k) { const int32 I = k % G, J = k / G; return I >= LandShapeMargin && J >= LandShapeMargin && I < G - LandShapeMargin && J < G - LandShapeMargin; };
		TArray<float> Bed;
		Bed.SetNumUninitialized(GG);
		for (int32 k = 0; k < GG; ++k) { Bed[k] = (float)SeaAt(Where(Mid(k))); }
		TArray<uint8> Built, Chan;
		Built.SetNumZeroed(GG);
		Chan.SetNumZeroed(GG);
		// (What a cell costs to build: its plain's height, about, over its bed.)
		const double T0 = FMath::Clamp(0.5 * (50.0 + In.ApexCm), 50.0, 300.0);
		double V = In.Volume;
		int32 NumBuilt = 0;
		// (How far each cell lies from the sea as it was, in cells; and none built where its square holds next to no sea: the
		// sea there is finer than its cells.)
		TArray<uint8> Sea0;
		Sea0.SetNumZeroed(GG);
		int32 NumSea = 0;
		for (int32 k = 0; k < GG; ++k) { Sea0[k] = Bed[k] < 0.f ? 1 : 0; NumSea += Sea0[k]; }
		if (NumSea < FMath::Max(GG / 30, 8)) { V = 0.0; }
		// (Its sea, each cell's: the water joined to it at sides or corners, and whether that is open, a twelfth of the
		// square, or a fortieth reaching its edge; a delta is built only into open water, not a pool among the land.)
		TArray<int32> SeaOf;
		SeaOf.Init(-1, GG);
		TArray<uint8> OpenSea;
		{
			TArray<int32> Stack;
			for (int32 k = 0; k < GG; ++k)
			{
				if (!Sea0[k] || SeaOf[k] >= 0) { continue; }
				const int32 Id = OpenSea.Num();
				int32 Cells = 0;
				bool bEdge = false;
				Stack.Reset();
				Stack.Add(k);
				SeaOf[k] = Id;
				while (Stack.Num() > 0)
				{
					const int32 X = Stack.Pop(EAllowShrinking::No);
					++Cells;
					const int32 I = X % G, J = X / G;
					bEdge |= I == 0 || J == 0 || I == G - 1 || J == G - 1;
					for (int32 Kn = 0; Kn < 8; ++Kn)
					{
						const int32 Ii = I + FLandModel::NbDI[Kn], Jj = J + FLandModel::NbDJ[Kn];
						if (Ii < 0 || Jj < 0 || Ii >= G || Jj >= G) { continue; }
						const int32 Nk = Jj * G + Ii;
						if (Sea0[Nk] && SeaOf[Nk] < 0) { SeaOf[Nk] = Id; Stack.Add(Nk); }
					}
				}
				OpenSea.Add(Cells >= GG / 12 || (bEdge && Cells >= GG / 40) ? 1 : 0);
			}
		}
		// (The open sea as it was, and how far each cell lies from it, in cells.)
		TArray<uint8> Open0;
		Open0.SetNumZeroed(GG);
		int32 NumOpen = 0;
		for (int32 k = 0; k < GG; ++k) { Open0[k] = Sea0[k] && OpenSea[SeaOf[k]] ? 1 : 0; NumOpen += Open0[k]; }
		TArray<float> ToSea0;
		LandChamfer(G, Open0, ToSea0);
		auto Land = [&](int32 k) { return Built[k] != 0 || Bed[k] >= 0.f; };
		// (It builds out into the open sea, and over land lower than its plain only at that coast's edge: never into a pool.)
		auto Fillable = [&](int32 k) { return !Built[k] && Inner(k) && (Open0[k] || (Bed[k] >= 0.f && Bed[k] < T0 && ToSea0[k] <= 2.5f)); };
		auto Fill = [&](int32 k)
		{
			if (k < 0 || V <= 0.0 || !Fillable(k)) { return; }
			Built[k] = 1; ++NumBuilt;
			V -= FMath::Max(T0 - (double)Bed[k], 20.0) * H * H;
		};
		auto FillDisc = [&](const FVector2D& P, double R)
		{
			const int32 I0 = FMath::FloorToInt32((P.X - R + Hs) / H), I1 = FMath::FloorToInt32((P.X + R + Hs) / H);
			const int32 J0 = FMath::FloorToInt32((P.Y - R + Hs) / H), J1 = FMath::FloorToInt32((P.Y + R + Hs) / H);
			const int32 Kp = CellOf(P);
			for (int32 J = FMath::Max(J0, 0); J <= FMath::Min(J1, G - 1); ++J)
			{
				for (int32 I = FMath::Max(I0, 0); I <= FMath::Min(I1, G - 1); ++I)
				{
					const int32 k = J * G + I;
					if ((Mid(k) - P).SizeSquared() <= R * R || k == Kp) { Fill(k); }
				}
			}
		};
		// (How far each cell is from the open sea, in cells, for the way down to it: remade as the land grows. Not from a
		// pool among the land, which no arm makes for.)
		TArray<uint8> SeaMask;
		SeaMask.SetNumZeroed(GG);
		TArray<float> ToSea;
		auto RemakeToSea = [&]() { for (int32 k = 0; k < GG; ++k) { SeaMask[k] = !Land(k) && SeaOf[k] >= 0 && OpenSea[SeaOf[k]] ? 1 : 0; } LandChamfer(G, SeaMask, ToSea); };
		RemakeToSea();
		auto ToSeaAt = [&](const FVector2D& P) { const int32 k = CellOf(P); return k >= 0 ? (double)ToSea[k] : 1.0e9; };

		struct FCh { TArray<FVector2D> P; TArray<double> Lv; double W = 0.0, Dp = 0.0; int32 Parent = -1, ParentAt = 0; bool bTrunk = false, bLeft = false, bOutlet = false; };
		struct FTip { FVector2D P = FVector2D::ZeroVector, Dir = FVector2D(1.0, 0.0), Base = FVector2D(1.0, 0.0); double W = 0.0, Share = 1.0, Len = 0.0, Path = 0.0, Turn = 0.0, Lb = 0.0, Level = 0.0; int32 Ch = 0; bool bAlive = true; };
		TArray<FCh> Chs;
		TArray<FTip> Tips;
		const double Wmin = FMath::Max(0.15 * In.Wd, 3000.0);
		const double Calm = FMath::Clamp(In.Calm, 0.0, 1.0);
		const int32 MaxTips = 2 + FMath::RoundToInt32(5.0 * Calm);
		const double Edge = Hs - LandShapeMargin * H;
		auto BarLength = [&](double W) { return (6.0 + 8.0 * Rng()) * FMath::Max(W, 0.5 * H) * (1.0 + 1.5 * (1.0 - Calm)); };
		auto Step = [&](double W) { return FMath::Clamp(2.5 * W, 0.7 * H, 2.0 * H); };
		auto Rot = [](const FVector2D& D, double A) { const double Cs = FMath::Cos(A), Sn = FMath::Sin(A); return FVector2D(D.X * Cs - D.Y * Sn, D.X * Sn + D.Y * Cs); };
		auto Mark = [&](const FVector2D& A, const FVector2D& B, int32 Ch)
		{
			const int32 Ns = FMath::Max(FMath::CeilToInt32((B - A).Size() / (0.5 * H)), 1);
			for (int32 s = 0; s <= Ns; ++s) { const int32 k = CellOf(FMath::Lerp(A, B, (double)s / Ns)); if (k >= 0 && Chan[k] == 0) { Chan[k] = (uint8)(Ch + 1); } }
		};
		auto Levee = [&](double W) { return 0.5 * W + FMath::Max(1.5 * W, 0.6 * H); };
		{
			FCh T;
			T.P = { In.Before, In.End }; T.Lv = { In.EndLevelCm, In.EndLevelCm }; T.W = In.Wd; T.Dp = In.Dp; T.bTrunk = true;
			Chs.Add(MoveTemp(T));
			FTip Tp;
			Tp.P = In.End; Tp.Dir = (In.End - In.Before).GetSafeNormal(); Tp.W = In.Wd; Tp.Lb = BarLength(In.Wd); Tp.Level = In.EndLevelCm;
			if (Tp.Dir.IsNearlyZero()) { Tp.Dir = FVector2D(1.0, 0.0); }
			Tp.Base = Tp.Dir;
			Tips.Add(Tp);
			// (Its levees along its course's last stretch, from the coast out.)
			if (V > 0.0) { for (int32 s = 0; s <= 8; ++s) { FillDisc(FMath::Lerp(FVector2D::ZeroVector, In.End, s / 8.0), Levee(In.Wd)); } }
		}
		{
			const int32 Ke = CellOf(In.End);
			if (Ke >= 0 && Sea0[Ke] && !OpenSea[SeaOf[Ke]]) { V = 0.0; }
		}
		// Where it sets out on the land, its way down to the sea, or to a pool among the land nearer (where it ends, as into
		// a lake, building nothing): the lowest way there (of every way out, the one whose highest land is lowest, and of
		// those the least far, as a flood from the water finds it, as a lake's), its points
		// about a step apart, its water no higher than the land less its banks on the way. (Far by a smooth noise over the
		// cells, 1 to 4 a cell: over level land the shortest way would run along the cells' rows and diagonals, straight
		// as a ruler; so it winds as a stream over a plain does.)
		{
			const int32 K0 = CellOf(In.End);
			if (K0 >= 0 && Bed[K0] >= 0.f && NumSea > 0)
			{
				TArray<float> Key, Far;
				Key.Init(TNumericLimits<float>::Max(), GG);
				Far.SetNumUninitialized(GG);
				for (int32 k = 0; k < GG; ++k) { Far[k] = (float)(1.0 + 1.5 * (1.0 + SlonkTerrain::Noise3(Where(Mid(k)) * (In.RadiusCm / (4.0 * H)) + FVector(7.3, 2.9, 5.1)))); }
				TArray<int32> From;
				From.Init(-1, GG);
				struct FQ { float V; int32 K; };
				auto Less = [](const FQ& A, const FQ& B) { return A.V < B.V || (A.V == B.V && A.K < B.K); };
				TArray<FQ> Heap;
				for (int32 k = 0; k < GG; ++k) { if (Sea0[k]) { Key[k] = 0.f; Heap.HeapPush(FQ{ 0.f, k }, Less); } }
				while (Heap.Num() > 0)
				{
					FQ It;
					Heap.HeapPop(It, Less, EAllowShrinking::No);
					if (It.V > Key[It.K]) { continue; }
					if (It.K == K0) { break; }
					const int32 I = It.K % G, J = It.K / G;
					for (int32 Kn = 0; Kn < 8; ++Kn)
					{
						const int32 Ii = I + FLandModel::NbDI[Kn], Jj = J + FLandModel::NbDJ[Kn];
						if (Ii < 0 || Jj < 0 || Ii >= G || Jj >= G) { continue; }
						const int32 Nk = Jj * G + Ii;
						const float Vn = FMath::Max(It.V, Bed[Nk]) + (Kn < 4 ? 1.f : 1.41f) * 0.5f * (Far[It.K] + Far[Nk]);
						if (Vn < Key[Nk]) { Key[Nk] = Vn; From[Nk] = It.K; Heap.HeapPush(FQ{ Vn, Nk }, Less); }
					}
				}
				TArray<int32> Way;
				for (int32 k = K0; k >= 0 && Way.Num() <= GG; k = From[k]) { Way.Add(k); if (Sea0[k]) { break; } }
				// (None over a ridge 30 m and more over its water: its river would not cut a gorge there.)
				float Highest = 0.f;
				for (const int32 k : Way) { Highest = FMath::Max(Highest, Bed[k]); }
				if (Way.Num() > 1 && Sea0[Way.Last()] && Highest <= In.EndLevelCm + 3000.0)
				{
					FTip& Tp = Tips[0];
					FCh& T = Chs[0];
					const int32 Every = FMath::Max(FMath::RoundToInt32(Step(In.Wd) / H), 1);
					double Level = In.EndLevelCm;
					// (No higher than the lowest land about each cell of its way less its banks: the land is finer than them.)
					auto Lowest = [&](int32 k)
					{
						float Lo = Bed[k];
						const int32 I = k % G, J = k / G;
						for (int32 Kn = 0; Kn < 8; ++Kn) { const int32 Ii = I + FLandModel::NbDI[Kn], Jj = J + FLandModel::NbDJ[Kn]; if (Ii >= 0 && Jj >= 0 && Ii < G && Jj < G) { Lo = FMath::Min(Lo, Bed[Jj * G + Ii]); } }
						return (double)Lo;
					};
					for (int32 w = 1; w < Way.Num(); ++w)
					{
						Level = FMath::Min(Level, FMath::Max(Lowest(Way[w]) - 60.0, 0.0));
						if (w % Every != 0 && w != Way.Num() - 1) { continue; }
						const FVector2D Pw = Mid(Way[w]);
						Mark(T.P.Last(), Pw, 0);
						T.P.Add(Pw); T.Lv.Add(Sea0[Way[w]] ? 0.0 : Level);
					}
					Tp.P = T.P.Last();
					Tp.Dir = (T.P.Last() - T.P[T.P.Num() - 2]).GetSafeNormal();
					if (Tp.Dir.IsNearlyZero()) { Tp.Dir = FVector2D(1.0, 0.0); }
					Tp.Base = Tp.Dir;
					Tp.Level = 0.0;
					Tp.Path = Way.Num() * H;
					// (Into a pool among the land, it ends there, as a river into a lake does; it builds a delta only into the
					// open sea.)
					if (!Open0[Way.Last()]) { V = 0.0; }
					if (V <= 0.0) { Tp.bAlive = false; }
				}
			}
		}
		auto AddChild = [&](int32 ParentCh, int32 At, FVector2D From, FVector2D P, FVector2D Dir, double Share, double W, double Level, double Path)
		{
			FCh Nc;
			Nc.P = { From, P }; Nc.Lv = { Level, Level }; Nc.W = W; Nc.Parent = ParentCh; Nc.ParentAt = At;
			Nc.Dp = Chs[ParentCh].Dp * FMath::Pow(W / FMath::Max(Chs[ParentCh].W, 1.0), 0.8);
			const int32 Ci = Chs.Add(MoveTemp(Nc));
			FTip Tp;
			Tp.P = P; Tp.Dir = Dir; Tp.Base = Dir; Tp.W = W; Tp.Share = Share; Tp.Lb = BarLength(W); Tp.Level = Level; Tp.Ch = Ci; Tp.Path = Path;
			Tips.Add(Tp);
		};
		// (A new arm breaking out of a channel up from the front, toward the nearer open water to one side of it.)
		auto Avulse = [&](double Share, double Path)
		{
			if (Chs.Num() >= LandMaxChannels) { return false; }
			double Wsum = 0.0;
			for (const FCh& Ch : Chs) { Wsum += Ch.P.Num() > 2 ? Ch.W : 0.0; }
			if (Wsum <= 0.0) { return false; }
			double Pick = Rng() * Wsum;
			int32 Ci = 0;
			for (; Ci < Chs.Num() - 1; ++Ci) { const double Wc = Chs[Ci].P.Num() > 2 ? Chs[Ci].W : 0.0; if (Pick < Wc) { break; } Pick -= Wc; }
			if (Chs[Ci].P.Num() <= 2) { return false; }
			const int32 Np = Chs[Ci].P.Num();
			// (Where it runs over what the delta built: of its first three fifths there, one at random.)
			TArray<int32, TInlineAllocator<LandMaxPoints * 4>> OnBuilt;
			for (int32 q = 1; q < Np - 1; ++q) { const int32 K = CellOf(Chs[Ci].P[q]); if (K >= 0 && Built[K]) { OnBuilt.Add(q); } }
			if (OnBuilt.Num() == 0) { return false; }
			const int32 Q = OnBuilt[FMath::Clamp(FMath::FloorToInt32(Rng() * 0.6 * OnBuilt.Num()), 0, OnBuilt.Num() - 1)];
			const FVector2D P = Chs[Ci].P[Q], From = Chs[Ci].P[Q - 1], Dir = (P - From).GetSafeNormal();
			if (Dir.IsNearlyZero()) { return false; }
			const double A = 0.5 + 0.4 * Rng();
			const FVector2D L = Rot(Dir, A), R = Rot(Dir, -A);
			const double DL = ToSeaAt(P + L * (4.0 * H)), DR = ToSeaAt(P + R * (4.0 * H));
			const double W = FMath::Max(In.Wd * FMath::Sqrt(Share), Wmin);
			AddChild(Ci, Q, From, P, DL <= DR ? L : R, Share, W, Chs[Ci].Lv[Q], Path);
			return true;
		};
		const int32 MaxIt = 6 * GG + 400;
		const int32 Na = 10 + FMath::RoundToInt32(20.0 * Calm);
		for (int32 It = 0; It < MaxIt; ++It)
		{
			if (It % 32 == 31) { RemakeToSea(); }
			double ShareSum = 0.0;
			int32 NumAlive = 0;
			for (const FTip& T : Tips) { if (T.bAlive) { ShareSum += T.Share; ++NumAlive; } }
			if (NumAlive == 0)
			{
				if (V > 0.0 && Avulse(0.5, 0.0)) { continue; }
				break;
			}
			// (A tip, by its share of the water.)
			double Pick = Rng() * ShareSum;
			int32 Ti = -1;
			for (int32 t = 0; t < Tips.Num(); ++t) { if (!Tips[t].bAlive) { continue; } Ti = t; if (Pick < Tips[t].Share) { break; } Pick -= Tips[t].Share; }
			FTip T = Tips[Ti];
			const double D = Step(T.W);
			const int32 Kt = CellOf(T.P);
			T.Turn = 0.85 * T.Turn + 0.15 * (2.0 * Rng() - 1.0) * ((Kt >= 0 && Bed[Kt] >= 0.f && !Built[Kt]) ? 0.2 : 0.5);
			const double BedHere = Kt >= 0 ? (double)Bed[Kt] : 0.0, SeaHere = Kt >= 0 ? (double)ToSea[Kt] : 0.0;
			// Its way on: of five, the straightest, out into the sea, down toward it over the land, and not into another arm.
			double Best = -1.0e30;
			FVector2D BestDir = T.Dir;
			for (const double A : { -0.6, -0.3, 0.0, 0.3, 0.6 })
			{
				const FVector2D Dc = Rot(T.Dir, A + T.Turn);
				// (Never turning back on itself: within 70 degrees of the way it set out, except down across the land to the sea.)
				const bool bOnLand = Kt >= 0 && Bed[Kt] >= 0.f && !Built[Kt];
				if (!bOnLand && FVector2D::DotProduct(Dc, T.Base) < 0.34) { continue; }
				const FVector2D Pn = T.P + Dc * D;
				if (FMath::Abs(Pn.X) > Edge || FMath::Abs(Pn.Y) > Edge) { continue; }
				const int32 K = CellOf(Pn);
				if (K < 0) { continue; }
				// (Its arms keep to what it built and the sea: only its river's own channel crosses the land, to the sea.)
				if (T.Ch != 0 && Land(K) && !Built[K]) { continue; }
				double S = -0.8 * FMath::Abs(A) + 0.15 * (Rng() - 0.5);
				if (!Land(K)) { S += V > 0.0 ? 0.6 : 2.0; }
				else if (V > 0.0 && !Built[K] && !bOnLand) { S -= 3.0; }
				else
				{
					if (!Built[K])
					{
						// (Down the land, and not up over a rise of ten metres a step: its valley is cut down to its water.)
						S -= 0.3 * ((double)Bed[K] - BedHere) / 100.0;
						if (Bed[K] > BedHere + 1000.0) { S -= 4.0; }
						if (V > 0.0 && Bed[K] > T0 + 300.0) { S -= 1.0; }
					}
					S -= 1.5 * ((double)ToSea[K] - SeaHere);
				}
				const int32 Other = (int32)Chan[K] - 1;
				if (Other >= 0 && Other != T.Ch && Other != Chs[T.Ch].Parent) { S -= 2.5; }
				if (S > Best) { Best = S; BestDir = Dc; }
			}
			if (Best < -3.5) { Tips[Ti].bAlive = false; continue; }
			const FVector2D Pn = T.P + BestDir * D;
			const int32 Kn = CellOf(Pn);
			Mark(T.P, Pn, T.Ch);
			T.Dir = BestDir;
			if (!Land(Kn)) { T.Level = 0.0; }
			else if (!Built[Kn]) { T.Level = FMath::Min(T.Level, FMath::Max((double)Bed[Kn] - 60.0, 0.0)); }
			T.P = Pn; T.Len += D; T.Path += D;
			Chs[T.Ch].P.Add(Pn);
			Chs[T.Ch].Lv.Add(T.Level);
			// The land it builds: its levees, and the sea about its mouth beside land.
			if (V > 0.0)
			{
				if (!Land(Kn) || Built[Kn] || Bed[Kn] < T0) { FillDisc(Pn, Levee(T.W)); }
				// (Each fill: from a place about its mouth in toward it, the first sea beside land on the way; so the land grows
				// out from its levees and the shore about its mouth, lobe-like.)
				const int32 Nf = 3 + FMath::RoundToInt32(5.0 * (1.0 - Calm));
				const double Rf = FMath::Max(5.0 * T.W, 2.5 * H) * (1.0 + (1.0 - Calm));
				for (int32 f = 0; f < Nf && V > 0.0; ++f)
				{
					const double Ang = 2.0 * UE_DOUBLE_PI * Rng(), Rr = Rf * FMath::Sqrt(Rng());
					const FVector2D From = Pn + FVector2D(FMath::Cos(Ang), FMath::Sin(Ang)) * Rr;
					const int32 Ns = FMath::Max(FMath::CeilToInt32(Rr / (0.5 * H)), 1);
					for (int32 st = 0; st <= Ns; ++st)
					{
						const int32 K = CellOf(FMath::Lerp(From, Pn, (double)st / Ns));
						if (K < 0 || !Inner(K) || Land(K)) { continue; }
						if (Land(K - 1) || Land(K + 1) || Land(K - G) || Land(K + G)) { if (Fillable(K)) { Fill(K); } break; }
					}
				}
			}
			// (Out at sea with its sediment spent, or with none: its channel ends at the front.)
			if (!Land(Kn) && V <= 0.0) { T.bAlive = false; }
			// A bar at its mouth: it parts in two.
			const int32 Ahead = CellOf(Pn + T.Dir * D);
			if (T.bAlive && V > 0.0 && T.Len >= T.Lb && NumAlive < MaxTips && Chs.Num() + 2 <= LandMaxChannels && 0.6 * T.W >= Wmin && Ahead >= 0 && !Land(Ahead))
			{
				T.bAlive = false;
				Tips[Ti] = T;
				const int32 Pi = T.Ch, At = Chs[Pi].P.Num() - 1;
				const FVector2D From = Chs[Pi].P[At - 1];
				const double A = 0.3 + 0.3 * Rng(), F = 0.35 + 0.3 * Rng();
				AddChild(Pi, At, From, Pn, Rot(T.Dir, A), T.Share * F, T.W * FMath::Sqrt(F), T.Level, T.Path);
				AddChild(Pi, At, From, Pn, Rot(T.Dir, -A), T.Share * (1.0 - F), T.W * FMath::Sqrt(1.0 - F), T.Level, T.Path);
				continue;
			}
			Tips[Ti] = T;
			// Now and then its longest arm let go of, and a new one breaking out further up.
			if (V > 0.0 && It % Na == Na - 1 && Rng() < 0.5 && Chs.Num() < LandMaxChannels)
			{
				int32 Longest = -1;
				for (int32 t = 0; t < Tips.Num(); ++t) { if (Tips[t].bAlive && (Longest < 0 || Tips[t].Path > Tips[Longest].Path)) { Longest = t; } }
				const int32 Kl = Longest >= 0 ? CellOf(Tips[Longest].P) : -1;
				if (Longest >= 0 && Kl >= 0 && (Built[Kl] || !Land(Kl)))
				{
					const double Share = Tips[Longest].Share, Path = 0.5 * Tips[Longest].Path;
					Tips[Longest].bAlive = false;
					if (!Avulse(Share, Path)) { Tips[Longest].bAlive = true; }
					else { Chs[Tips[Longest].Ch].bLeft = true; }
				}
			}
		}
		// Its front smoothed, the more where the sea is open to waves, as they spread what it built along the coast: the sea
		// filled in beside what it built where land is all about it (five of its eight neighbours and more; not a pool
		// elsewhere in its square), and a spit of what it built cut back where it is thin (two and fewer), but not along its
		// channels.
		const int32 Smooth = 1 + FMath::FloorToInt32(3.0 * (1.0 - Calm));
		TArray<uint8> Next;
		for (int32 s = 0; s < Smooth && NumBuilt > 0; ++s)
		{
			Next = Built;
			for (int32 k = 0; k < GG; ++k)
			{
				if (!Inner(k)) { continue; }
				int32 Around = 0, ByBuilt = 0;
				for (int32 Kn = 0; Kn < 8; ++Kn) { const int32 Nk = k + FLandModel::NbDI[Kn] + G * FLandModel::NbDJ[Kn]; Around += Land(Nk) ? 1 : 0; ByBuilt += Built[Nk]; }
				if (!Land(k) && Fillable(k) && Around >= 5 && ByBuilt > 0) { Next[k] = 1; }
				else if (Built[k] && Around <= 2 && Chan[k] == 0) { Next[k] = 0; }
			}
			NumBuilt = 0;
			for (int32 k = 0; k < GG; ++k) { Built[k] = Next[k]; NumBuilt += Built[k]; }
		}
		// Each cell's distance in to the sea, and the share of it the delta built.
		TArray<uint8> IsLand;
		IsLand.SetNumUninitialized(GG);
		for (int32 k = 0; k < GG; ++k) { IsLand[k] = Land(k) ? 1 : 0; }
		TArray<float> Sd, Bs;
		LandShapeFields(G, IsLand, Built, Sd, Bs);
		auto Bilin = [&](const TArray<float>& F, const FVector2D& L)
		{
			const double X = (L.X + Hs) / H - 0.5, Y = (L.Y + Hs) / H - 0.5;
			const int32 I = FMath::Clamp(FMath::FloorToInt32(X), 0, G - 2), J = FMath::Clamp(FMath::FloorToInt32(Y), 0, G - 2);
			const double Fx = FMath::Clamp(X - I, 0.0, 1.0), Fy = FMath::Clamp(Y - J, 0.0, 1.0);
			return FMath::Lerp(FMath::Lerp((double)F[J * G + I], (double)F[J * G + I + 1], Fx), FMath::Lerp((double)F[(J + 1) * G + I], (double)F[(J + 1) * G + I + 1], Fx), Fy);
		};
		// Which channels it keeps, and how far: from the newest back, a channel is kept whole if it runs out to the sea (its
		// end over the sea, or carried on the way it ends until it lies a cell out at sea, the shore drawn finer than the
		// cells lying up to half one further out than they have it: half a cell a step, out to eight cells, over no hill),
		// and is not one let go of; else as far as the last place a kept arm parts from it; else not at all, as an arm that
		// cannot reach the sea fills in. Its river's own channel is kept as far as it got.
		TArray<uint8> Kept;
		Kept.SetNumZeroed(Chs.Num());
		TArray<int32> ChildTo;
		ChildTo.Init(-1, Chs.Num());
		auto ReachesSea = [&](FCh& Ch)
		{
			const FVector2D Way = (Ch.P.Last() - Ch.P[Ch.P.Num() - 2]).GetSafeNormal();
			if (Bilin(Sd, Ch.P.Last()) < -1.0) { return true; }
			if (Way.IsNearlyZero()) { return false; }
			TArray<FVector2D, TInlineAllocator<16>> More;
			for (int32 st = 1; st <= 16; ++st)
			{
				const FVector2D Pt = Ch.P.Last() + Way * (0.5 * H * st);
				const int32 K = CellOf(Pt);
				if (K < 0 || (!Built[K] && Bed[K] > T0 + 300.0)) { return false; }
				More.Add(Pt);
				if (Bilin(Sd, Pt) < -1.0)
				{
					for (const FVector2D& Q : More) { Ch.P.Add(Q); Ch.Lv.Add(0.0); }
					return true;
				}
			}
			return false;
		};
		for (int32 c = Chs.Num() - 1; c >= 0; --c)
		{
			FCh& Ch = Chs[c];
			if (Ch.P.Num() < 2) { continue; }
			int32 To = -1;
			if (!Ch.bLeft && ChildTo[c] < Ch.P.Num() - 1 && ReachesSea(Ch)) { To = Ch.P.Num() - 1; Ch.bOutlet = true; }
			else if (ChildTo[c] >= 0) { To = ChildTo[c]; }
			else if (c == 0) { To = Ch.P.Num() - 1; }
			if (To < 0) { continue; }
			Kept[c] = 1;
			Ch.P.SetNum(To + 1);
			Ch.Lv.SetNum(To + 1);
			if (Ch.Parent >= 0) { ChildTo[Ch.Parent] = FMath::Max(ChildTo[Ch.Parent], Ch.ParentAt); }
		}
		// (Its plain: from half a metre at the sea to its apex's height as far in as its course's end.)
		const double SdApex = FMath::Max(Bilin(Sd, In.End) * H, H);
		auto Plain = [&](double SdCm) { return 50.0 + (In.ApexCm - 50.0) * FMath::Clamp(SdCm / SdApex, 0.0, 1.0); };
		for (int32 c = 0; c < Chs.Num(); ++c)
		{
			if (!Kept[c] || Chs[c].P.Num() < 2) { continue; }
			FCh& Ch = Chs[c];
			double L = c == 0 ? In.EndLevelCm : Chs[Ch.Parent].Lv[Ch.ParentAt];
			for (int32 q = 1; q < Ch.P.Num(); ++q)
			{
				const double SdP = Bilin(Sd, Ch.P[q]) * H, Bp = Bilin(Bs, Ch.P[q]);
				const double Cap = SdP < 0.0 ? 0.0 : Bp >= 0.5 ? FMath::Max(Plain(SdP) - In.BankCm, 0.0) : FMath::Max(Bilin(Bed, Ch.P[q]) - In.BankCm, 0.0);
				L = FMath::Min(L, Cap);
				Ch.Lv[q] = L;
			}
			Ch.Lv[0] = Ch.Lv[1];
		}
		// (Each channel to so many points at the most, evenly along it.)
		for (FCh& Ch : Chs)
		{
			const int32 Nr = Ch.P.Num() - 1;
			if (Nr < 2) { continue; }
			// (One that runs out to the sea keeps three for its run on.)
			const int32 Nn = LandMaxPoints - 1 - (Ch.bOutlet ? 3 : 0);
			if (Nr <= Nn) { continue; }
			TArray<double> Acc;
			Acc.Add(0.0);
			for (int32 q = 2; q < Ch.P.Num(); ++q) { Acc.Add(Acc.Last() + (Ch.P[q] - Ch.P[q - 1]).Size()); }
			TArray<FVector2D> P2 = { Ch.P[0] };
			TArray<double> L2 = { Ch.Lv[0] };
			int32 Seg = 0;
			for (int32 n = 0; n < Nn; ++n)
			{
				const double S = Acc.Last() * n / (Nn - 1);
				while (Seg < Acc.Num() - 2 && Acc[Seg + 1] < S) { ++Seg; }
				const double F = Acc[Seg + 1] > Acc[Seg] ? FMath::Clamp((S - Acc[Seg]) / (Acc[Seg + 1] - Acc[Seg]), 0.0, 1.0) : 0.0;
				P2.Add(FMath::Lerp(Ch.P[Seg + 1], Ch.P[Seg + 2], F));
				L2.Add(FMath::Min(FMath::Lerp(Ch.Lv[Seg + 1], Ch.Lv[Seg + 2], F), L2.Last()));
			}
			Ch.P = MoveTemp(P2);
			Ch.Lv = MoveTemp(L2);
		}
		// (Each channel that runs out to the sea runs on, straight, through its own sea to a cell and a half from its square's
		// edge, or to the land beyond: a neighbour's delta grown apart from this one may have built land over this sea, and
		// the channel then runs on across that land to the water. Over the sea itself a channel cuts nothing. Three points:
		// a cell on, two, and its end.)
		for (FCh& Ch : Chs)
		{
			if (!Ch.bOutlet || Ch.P.Num() < 2 || Ch.P.Num() > LandMaxPoints - 3) { continue; }
			const FVector2D Way = (Ch.P.Last() - Ch.P[Ch.P.Num() - 2]).GetSafeNormal();
			if (Way.IsNearlyZero()) { continue; }
			const double RunEdge = Hs - 1.5 * H;
			double Run = 0.0;
			for (double D = 0.5 * H; D <= 2.0 * Hs; D += 0.5 * H)
			{
				const FVector2D Pt = Ch.P.Last() + Way * D;
				if (FMath::Abs(Pt.X) > RunEdge || FMath::Abs(Pt.Y) > RunEdge || Bilin(Sd, Pt) > -0.5) { break; }
				Run = D;
			}
			if (Run < 2.5 * H) { continue; }
			const FVector2D End = Ch.P.Last();
			for (const double D : { H, 2.0 * H, Run }) { Ch.P.Add(End + Way * D); Ch.Lv.Add(0.0); }
		}
		double Reach = 0.0;
		for (int32 k = 0; k < GG; ++k) { if (Built[k]) { Reach = FMath::Max(Reach, Mid(k).Size() + 0.5 * H); } }
		TArray<const FCh*> Keep;
		for (int32 c = 0; c < Chs.Num(); ++c) { if (Kept[c] && Chs[c].P.Num() >= 3) { Keep.Add(&Chs[c]); } }
		Out.Reset();
		Out.Add((uint8)G);
		Out.Add((uint8)Keep.Num());
		LandPut16(Out, FMath::Clamp(FMath::RoundToInt32(Reach / H * 16.0), 0, 65535));
		LandPut16(Out, FMath::Clamp(FMath::RoundToInt32(In.ApexCm), 0, 65535));
		LandPut16(Out, FMath::Clamp(FMath::RoundToInt32(SdApex / H * 16.0), 1, 65535));
		LandPut16(Out, FMath::Clamp(FMath::RoundToInt32(In.BankCm), 0, 65535));
		Out.AddZeroed(LandShapeHead - 10);
		const int32 MB = LandMaskBytes(G);
		const int32 At0 = Out.Num();
		Out.AddZeroed(2 * MB);
		for (int32 k = 0; k < GG; ++k)
		{
			if (IsLand[k]) { Out[At0 + (k >> 3)] |= (uint8)(1 << (k & 7)); }
			if (Built[k]) { Out[At0 + MB + (k >> 3)] |= (uint8)(1 << (k & 7)); }
		}
		for (const FCh* Ch : Keep)
		{
			Out.Add((uint8)Ch->P.Num());
			Out.Add(Ch->bTrunk ? 1 : 0);
			LandPut16(Out, FMath::Clamp(FMath::RoundToInt32(Ch->W / 10.0), 1, 65535));
			LandPut16(Out, FMath::Clamp(FMath::RoundToInt32(Ch->W * (Ch->bTrunk ? 1.0 : 0.85) / 10.0), 1, 65535));
			LandPut16(Out, FMath::Clamp(FMath::RoundToInt32(Ch->Dp), 1, 65535));
			for (int32 q = 0; q < Ch->P.Num(); ++q)
			{
				LandPut16(Out, FMath::Clamp(FMath::RoundToInt32(Ch->P[q].X / H * 256.0), -32767, 32767));
				LandPut16(Out, FMath::Clamp(FMath::RoundToInt32(Ch->P[q].Y / H * 256.0), -32767, 32767));
				LandPut16(Out, FMath::Clamp(FMath::RoundToInt32(Ch->Lv[q]), 0, 65535));
			}
		}
		const uint32 Size = (uint32)Out.Num();
		FMemory::Memcpy(Out.GetData() + 12, &Size, sizeof(Size));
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
	// (On to where its reach runs, its mouth's outlet or the next cell's middle, and on from there: straight on past an
	// outlet or the sea's cell, else where the next cell's own reach runs.)
	const int32 Up = UpOf(C), RR = DownOf(R);
	const FVector Pc = DirOf(C), Pr = NextPoint(C);
	const FVector Pu = Up >= 0 ? DirOf(Up) : Pc * 2.0 - Pr;
	const FVector Prr = RR >= 0 && Pr == DirOf(R) ? NextPoint(R) : Pr * 2.0 - Pc;
	auto Cubic = [&](double U)
	{
		const double U2 = U * U, U3 = U2 * U;
		return 0.5 * ((-U3 + 2.0 * U2 - U) * Pu + (3.0 * U3 - 5.0 * U2 + 2.0) * Pc + (-3.0 * U3 + 4.0 * U2 + U) * Pr + (U3 - U2) * Prr);
	};
	FVector At = Cubic(T).GetSafeNormal();
	// (Bent to its left by its bend, square to its way there.)
	const uint32 Bend = RiverBend(C);
	if (Bend != 0 && T > 0.0 && T < 1.0)
	{
		const FVector Way = Cubic(FMath::Min(T + 0.005, 1.0)) - Cubic(FMath::Max(T - 0.005, 0.0));
		const FVector Left = FVector::CrossProduct(At, Way).GetSafeNormal(1.0e-30);
		At = (At + Left * (BendOffset(Bend, T) * RiverReachCm(C) / RadiusCm)).GetSafeNormal();
	}
	// (A stream into a greater river: over to that river's channel along the last of its reach, a half at the most.)
	if (T > 0.5)
	{
		const FVector Shift = JoinShift(C);
		if (!Shift.IsZero()) { At = (At + Shift * JoinRamp(T, JoinSpan(C, Shift))).GetSafeNormal(); }
	}
	return At;
}

double FLandModel::JoinSpan(int32 C, const FVector& Shift) const
{
	if (Shift.IsZero()) { return 0.0; }
	return FMath::Clamp(FMath::CeilToDouble(32.0 * Shift.Size() * RadiusCm / RiverReachCm(C)), 1.0, 4.0) / 8.0;
}

double FLandModel::JoinWindCm(int32 C) const
{
	const int32 R = DownOf(C);
	if (R < 0 || RiverWinds.Num() == 0 || RiverWinds.Num() != NumRiverCells || UpOf(R) == C || Lake[R] >= 100.f || Lake[C] >= 100.f) { return 0.0; }
	const uint64 Word = RiverBits[R >> 6], Bit = 1ull << (R & 63);
	return (Word & Bit) ? RiverWinds[RiverRank[R >> 6] + FMath::CountBits64(Word & (Bit - 1))] : 0.0;
}

FVector FLandModel::JoinShift(int32 C) const
{
	const double Wind = JoinWindCm(C);
	if (Wind == 0.0) { return FVector::ZeroVector; }
	const int32 R = DownOf(C), NN = N * N, Fr = R / NN, Rr = R - Fr * NN;
	const FVector Mid = CellDir(Fr, Rr % N, Rr / N);
	// (Square to its way through the cell's middle, which the reach into it shares: where the two reaches' channels meet.)
	return FVector::CrossProduct(Mid, RiverPoint(R, 0.01) - Mid).GetSafeNormal(1.0e-30) * (Wind / RadiusCm);
}

void FLandModel::UpdateWinds(TFunctionRef<uint32(int32)> FallWordOf)
{
	RiverWinds.Reset();
	const int32 NC = Delta.Num();
	if (WaterNear.Num() != NC || NumRiverCells == 0) { return; }
	// (As WaterAt has a stream joining a river (FReach::bTrib), not a main stem running on, nor into a lake; nor a lake's
	// outflow, whose course the carve reads for the lake's lip as it lets the lake down.)
	TArray<int32> Streams, Rivers;
	TBitArray<> Joined(false, NC);
	for (int32 C = 0; C < NC; ++C)
	{
		if (!(WaterNear[C] & LandRiverBit) || Lake[C] >= 100.f) { continue; }
		const int32 R = DownOf(C);
		if (R < 0 || DownOf(R) < 0 || UpOf(R) == C || !(WaterNear[R] & LandRiverBit) || Lake[R] >= 100.f) { continue; }
		Streams.Add(C);
		if (!Joined[R]) { Joined[R] = true; Rivers.Add(R); }
	}
	RiverWinds.SetNumZeroed(NumRiverCells);
	ParallelFor(TEXT("LandWinds"), Rivers.Num(), 256, [&](int32 i)
	{
		const int32 R = Rivers[i];
		// (Its reach's flow, width and fall at its start, as WaterAt reads them there: its own cell's. As much less as its
		// channel is straightened there already for its mouth's shape or in its estuary's funnel, as WaterAt has it.)
		const int32 Rn = DownOf(R), OwnI = MouthIndex(R);
		const double Wd = LandRiverWidthCm(DischargeM3s(R)), Reach = RiverReachCm(R);
		const double Fall = FMath::Max((double)Surface[R] - (double)Surface[Rn], 0.0) / Reach;
		double Straight = 1.0;
		if (OwnI >= 0 && MouthShapes.IsValidIndex(OwnI) && MouthShapes[OwnI] >= 0 && MouthTrunkT.IsValidIndex(OwnI)) { Straight = SlonkLand::MouthEndFade(MouthTrunkT[OwnI], Wd, Reach, 0.0); }
		uint32 Rec = 0;
		Straight *= SlonkLand::InFunnelFade(EstuaryAt(R, 0.0, Reach, DownOf(Rn) >= 0 ? RiverReachCm(Rn) : 0.0, Rec));
		RiverWinds[RiverRank[R >> 6] + FMath::CountBits64(RiverBits[R >> 6] & ((1ull << (R & 63)) - 1))] = (float)(RiverMeanderCm(R, 0.0, Wd, Fall, FallWordOf(R)) * Straight);
	}, EParallelForFlags::BackgroundPriority);
	// (A stream's valley, about its end off the cell's middle, past the cells beside its own: looked for from two cells off,
	// as a wide valley's is (UpdateWater). On cells no finer than CellsFor's it is all but faded out there.)
	if (N <= FErosionSettings::CellsFor) { return; }
	const double Half = 0.5 * RadiusCm * UE_DOUBLE_PI / (2.0 * N);
	for (const int32 C : Streams)
	{
		if ((WaterNear[C] & LandWideBit) || LandValleyEnd * ValleyCellCm(C) + FMath::Abs(JoinWindCm(C)) <= Half) { continue; }
		WaterNear[C] |= LandWideBit;
		const int32 NN = N * N, Fc = C / NN, Rr = C - Fc * NN, I = Rr % N, J = Rr / N;
		for (int32 Dj = -2; Dj <= 2; ++Dj) { for (int32 Di = -2; Di <= 2; ++Di) { WaterNear[CellOff(Fc, I + Di, J + Dj)] |= LandNearBit | LandFarBit; } }
	}
}

void FLandModel::UpdateWater(bool bLevelLakes)
{
	WaterNear.Reset();
	UpK.Reset();
	RiverBits.Reset();
	RiverRank.Reset();
	RiverStems.Reset();
	RiverRises.Reset();
	RiverWinds.Reset();
	NumRiverCells = 0;
	const int32 NC = Delta.Num();
	if (!IsValid() || Down.Num() != NC || Surface.Num() != NC || Flow.Num() != NC || Lake.Num() != NC)
	{
		RiverKnots.Reset(); RiverFalls.Reset(); RiverBends.Reset(); RiverGorges.Reset(); MouthCells.Reset(); MouthRecords.Reset(); MouthOutlets.Reset(); MouthShapes.Reset(); DeltaShapes.Reset(); DeltaFields.Reset(); MouthFields.Reset(); MouthFrames.Reset(); MouthTrunkT.Reset(); MouthChannelBoxes.Reset(); MouthNearCell.Reset(); MouthNearIndex.Reset(); ShoreBits.Reset(); ShoreMasks.Reset(); ShoreLevels.Reset(); ShoreRank.Reset();
		ShoreBits2.Reset(); ShoreMasks2.Reset(); ShoreLevels2.Reset(); ShoreRank2.Reset();
		return;
	}
	// Each lake at one level: its spill's, the lowest its water stands at over its cells (the flood tilts a lake a
	// centimetre a ring toward where it spills; the water's surface is flat).
	if (bLevelLakes)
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
			// (A closed lake apart from an open one beside it, or another closed one: each its own basin's.)
			const bool bKinds = LakeKind.Num() == NC;
			while (Stack.Num() > 0)
			{
				const int32 X = Stack.Pop(EAllowShrinking::No);
				Members.Add(X);
				Level = FMath::Min(Level, Surface[X]);
				for (int32 K = 0; K < 8; ++K)
				{
					const int32 Nb = Neighbour(X, K);
					if (!Done[Nb] && Lake[Nb] >= 100.f && (!bKinds || LakeKind[Nb] == LakeKind[X])) { Done[Nb] = 1; Stack.Add(Nb); }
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
	// Each river cell's stem: the last cell of the river it runs down as the main stem (the first down it whose next is not a
	// river, or takes another as its main stem), hashed. Each cell is walked down from once, stopping at a cell already known.
	RiverStems.SetNumZeroed(NumRiverCells);
	{
		auto RankOf = [this](int32 X) { const uint64 Word = RiverBits[X >> 6], Bit = 1ull << (X & 63); return (Word & Bit) ? RiverRank[X >> 6] + FMath::CountBits64(Word & (Bit - 1)) : -1; };
		TArray<int32> End;
		End.Init(-1, NumRiverCells);
		TArray<int32> Path;
		for (int32 C = 0; C < NC; ++C)
		{
			const int32 I = RankOf(C);
			if (I < 0 || End[I] >= 0) { continue; }
			Path.Reset();
			int32 X = C, Xi = I, Last = C;
			while (true)
			{
				Path.Add(Xi);
				const int32 R = DownOf(X);
				const int32 Ri = R >= 0 ? RankOf(R) : -1;
				if (Ri < 0 || UpOf(R) != X || Path.Num() > NumRiverCells) { Last = X; break; }
				if (End[Ri] >= 0) { Last = End[Ri]; break; }
				X = R; Xi = Ri;
			}
			for (const int32 Pi : Path) { End[Pi] = Last; }
		}
		for (int32 I = 0; I < NumRiverCells; ++I) { RiverStems[I] = (uint16)FMath::Max<uint32>(((uint32)End[I] * 2654435761u) >> 16, 1u); }
	}
	UpdateRises();
	if (RiverKnots.Num() != NumRiverCells) { RiverKnots.Reset(); }
	if (RiverFalls.Num() != RiverKnots.Num()) { RiverFalls.Reset(); }
	if (RiverBends.Num() != NumRiverCells) { RiverBends.Reset(); }
	if (N > FErosionSettings::CellsFor)
	{
		const double Half = 0.5 * RadiusCm * UE_DOUBLE_PI / (2.0 * N);
		for (int32 C = 0; C < NC; ++C)
		{
			if (!(WaterNear[C] & LandRiverBit)) { continue; }
			const bool bWide = LandValleyEnd * ValleyCellCm(C) > Half;
			if (bWide) { WaterNear[C] |= LandWideBit; }
			const int32 NN = N * N, Fc = C / NN, Rr = C - Fc * NN, I = Rr % N, J = Rr / N;
			for (int32 Dj = -2; Dj <= 2; ++Dj) { for (int32 Di = -2; Di <= 2; ++Di) { WaterNear[CellOff(Fc, I + Di, J + Dj)] |= LandFarBit | (bWide ? LandNearBit : 0); } }
		}
	}
	MarkMouths();
	UpdateWinds();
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

bool FLandModel::ShoreWet(int32 C, int32 Pt, float* OutLevelCm, uint8* OutKind) const
{
	const int32 R = ShoreIndex(C);
	if (R < 0) { return false; }
	if ((ShoreMasks[R] >> Pt) & 1ull)
	{
		if (OutLevelCm) { *OutLevelCm = ShoreLevels[R]; }
		if (OutKind) { *OutKind = ShoreKinds.IsValidIndex(R) ? ShoreKinds[R] : 0; }
		return true;
	}
	const int32 R2 = ShoreIndex2(C);
	if (R2 >= 0 && ((ShoreMasks2[R2] >> Pt) & 1ull))
	{
		if (OutLevelCm) { *OutLevelCm = ShoreLevels2[R2]; }
		if (OutKind) { *OutKind = ShoreKinds2.IsValidIndex(R2) ? ShoreKinds2[R2] : 0; }
		return true;
	}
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
		return B + (A - B) * FallPieceLevel(Hi, Hi - Hf, Lo, U, Uf, FallHalfT, HfCm, ReachCm);
	}
	return B + (A - B) * FMath::Lerp(Hi, Lo, U);
}

double FLandModel::FallPieceLevel(double Top, double Under, double Bot, double U, double Uf, double FallHalfT, double HfCm, double ReachCm)
{
	double W = FMath::Max(FallHalfT * 8.0, 1.0e-4);
	if (ReachCm > 0.0 && HfCm < 1000.0) { W = FMath::Max(W, HfCm / 0.3 * 0.5 * 8.0 / ReachCm); }
	// (One 10 m and more high, sheer: over a face a quarter as long as it is high, 8 m at the least, and no longer than
	// its water's width.)
	else if (ReachCm > 0.0 && SlonkLand::GSheerFalls) { W = FMath::Max(FMath::Min(W, 0.5 * FMath::Max(0.25 * HfCm, 800.0) * 8.0 / ReachCm), 1.0e-4); }
	const double Ramp = FMath::Lerp(Under, Bot, FMath::Clamp((U - Uf) / FMath::Max(1.0 - Uf, 1.0e-6), 0.0, 1.0));
	return FMath::Lerp(Top, Ramp, FMath::SmoothStep(FMath::Max(Uf - 2.0 * W, 0.0), Uf, U));
}

uint32 FLandModel::RiverBend(int32 C) const
{
	if (RiverBends.Num() == 0 || RiverBends.Num() != NumRiverCells || C < 0 || (C >> 6) >= RiverBits.Num()) { return 0; }
	const uint64 Word = RiverBits[C >> 6], Bit = 1ull << (C & 63);
	return (Word & Bit) ? RiverBends[RiverRank[C >> 6] + FMath::CountBits64(Word & (Bit - 1))] : 0;
}

uint16 FLandModel::RiverStem(int32 C) const
{
	if (RiverStems.Num() != NumRiverCells || C < 0 || (C >> 6) >= RiverBits.Num()) { return 0; }
	const uint64 Word = RiverBits[C >> 6], Bit = 1ull << (C & 63);
	return (Word & Bit) ? RiverStems[RiverRank[C >> 6] + FMath::CountBits64(Word & (Bit - 1))] : 0;
}

double FLandModel::BendOffset(uint32 Bend, double T)
{
	// (Each way a half wave or more along it, times one: nothing at either end, nor any change in its way there.)
	if (Bend == 0 || T <= 0.0 || T >= 1.0) { return 0.0; }
	// (sin (k+1)x from sin x and cos x, the one before and the one before that; none of it within the first and last
	// 15% of the reach, fading in to 35%, so a river comes into the cell's middle where streams meet as its cubic has it.)
	const double Ends = FMath::SmoothStep(0.15, 0.35, T) * FMath::SmoothStep(0.15, 0.35, 1.0 - T);
	if (Ends <= 0.0) { return 0.0; }
	const double S = FMath::Sin(UE_DOUBLE_PI * T), Cs = FMath::Cos(UE_DOUBLE_PI * T);
	double Prev = 0.0, Sk = S, Off = 0.0;
	for (int32 k = 0; k < 4; ++k)
	{
		Off += (int8)((Bend >> (8 * k)) & 0xFF) / 127.0 * BendMax[k] * Sk;
		const double Next = 2.0 * Cs * Sk - Prev;
		Prev = Sk; Sk = Next;
	}
	return S * Off * Ends;
}

uint32 FLandModel::RiverFall(int32 C) const
{
	if (RiverFalls.Num() == 0 || RiverFalls.Num() != RiverKnots.Num() || C < 0 || (C >> 6) >= RiverBits.Num()) { return 0; }
	const uint64 Word = RiverBits[C >> 6], Bit = 1ull << (C & 63);
	return (Word & Bit) ? RiverFalls[RiverRank[C >> 6] + FMath::CountBits64(Word & (Bit - 1))] : 0;
}

double FLandModel::RiverGorgeOverCm(int32 C, double T, bool bLeft) const
{
	auto Of = [this, bLeft](int32 X) -> double
	{
		if (RiverGorges.Num() == 0 || RiverGorges.Num() != RiverKnots.Num() || X < 0 || (X >> 6) >= RiverBits.Num()) { return -1.0; }
		const uint64 Word = RiverBits[X >> 6], Bit = 1ull << (X & 63);
		if (!(Word & Bit)) { return -1.0; }
		const uint16 G = RiverGorges[RiverRank[X >> 6] + FMath::CountBits64(Word & (Bit - 1))];
		return (bLeft ? G & 0xFF : G >> 8) * 1000.0;
	};
	const double A = Of(C);
	if (A < 0.0) { return 0.0; }
	const double B = Of(DownOf(C));
	return B < 0.0 ? A : FMath::Lerp(A, B, FMath::Clamp(T, 0.0, 1.0));
}

void FLandModel::MarkMouths()
{
	// The rivers' mouths, each a river cell's, and their shapes, each whole (all let go of if any is not); then each shape's
	// cells, those whose middle lies inside its square or within a cell of it: near water and near a mouth, and listed with
	// it, so WaterAt finds it from any of them.
	const int32 NC = Delta.Num(), NM = MouthCells.Num();
	MouthNearCell.Reset();
	MouthNearIndex.Reset();
	bool bOk = MouthRecords.Num() == NM && MouthOutlets.Num() == NM && MouthShapes.Num() == NM && RiverKnots.Num() > 0 && WaterNear.Num() == NC;
	for (int32 i = 0; bOk && i < NM; ++i)
	{
		const int32 C = MouthCells[i];
		const uint32 Kind = (MouthRecords[i] >> 30) & 3;
		bOk = C >= 0 && C < NC && (i == 0 || MouthCells[i - 1] < C) && (WaterNear[C] & LandRiverBit) && Kind <= 2 && (Kind == 1) == (MouthShapes[i] >= 0)
			&& (Kind != 2 || ((MouthRecords[i] & 0xFF) > 0 && ((MouthRecords[i] >> 16) & 0x3FFF) > 0));
		if (!bOk || MouthShapes[i] < 0) { continue; }
		const int64 At = MouthShapes[i];
		// (Its square no more than two cells to a half side, of the cells deltas are sized for: LandDeltaHalfMaxCm.)
		bOk = At + LandShapeHead <= DeltaShapes.Num() && ((MouthRecords[i] >> 16) & 0x3FFF) > 0 && ((MouthRecords[i] >> 16) & 0x3FFF) * 5000.0 <= 2.0 * LandSizedCellCm(RadiusCm, N);
		if (!bOk) { continue; }
		const uint8* S = DeltaShapes.GetData() + At;
		uint32 Size = 0;
		FMemory::Memcpy(&Size, S + 12, sizeof(Size));
		const int32 Gs = S[0];
		bOk = Gs >= 8 && Gs <= 64 && At + Size <= DeltaShapes.Num() && Size >= (uint32)(LandShapeHead + 2 * LandMaskBytes(Gs)) && S[1] <= LandMaxChannels;
		int64 Q = At + LandShapeHead + 2 * LandMaskBytes(Gs);
		for (int32 c = 0; bOk && c < S[1]; ++c)
		{
			bOk = Q + LandChannelHead <= At + Size && DeltaShapes[Q] >= 3 && DeltaShapes[Q] <= LandMaxPoints;
			if (bOk) { Q += LandChannelHead + (int64)DeltaShapes[Q] * LandPointBytes; }
		}
		bOk = bOk && Q == At + Size;
	}
	DeltaFields.Reset();
	MouthFields.Reset();
	MouthFrames.Reset();
	MouthTrunkT.Reset();
	MouthChannelBoxes.Reset();
	if (!bOk) { MouthCells.Reset(); MouthRecords.Reset(); MouthOutlets.Reset(); MouthShapes.Reset(); DeltaShapes.Reset(); return; }
	// Each shape's fields, from its masks (LandShapeFields): over the cells about what it built (a cell past the furthest
	// its front reaches, nine cells out; elsewhere it built nothing), the first column and row of them, how many, and
	// each one's distance in to the sea (int8, in 8ths of a cell) and how far it lies from what it built (uint8, in 16ths
	// of a cell, to 16).
	MouthFields.Init(-1, NM);
	MouthFrames.Init(FVector::ZeroVector, 3 * NM);
	MouthTrunkT.Init(1.0, NM);
	MouthChannelBoxes.Init(0.f, 4 * NM);
	{
		TArray<uint8> IsLand, Built;
		TArray<float> Sd, Bs, Db;
		TArray<uint8> Branches;
		for (int32 i = 0; i < NM; ++i)
		{
			if (MouthShapes[i] < 0) { continue; }
			const uint8* S = DeltaShapes.GetData() + MouthShapes[i];
			const int32 Gs = S[0];
			LandShapeMasks(S, IsLand, Built);
			LandShapeFields(Gs, IsLand, Built, Sd, Bs, &Db);
			const double CellWidth = ((MouthRecords[i] >> 16) & 0x3FFF) * 1.e4 / Gs;
			Branches.Reset();
			LandDistributaries(S, CellWidth, Built, Sd, MouthCells[i], Branches);
			if (LandMouthBars(S, Branches.GetData(), CellWidth, Sd, Db, IsLand, Built))
			{
				LandShapeFields(Gs, IsLand, Built, Sd, Bs, &Db);
			}
			int32 Ci0 = Gs, Cj0 = Gs, Ci1 = -1, Cj1 = -1;
			for (int32 k = 0; k < Gs * Gs; ++k) { if (Db[k] < 9.0f) { Ci0 = FMath::Min(Ci0, k % Gs); Ci1 = FMath::Max(Ci1, k % Gs); Cj0 = FMath::Min(Cj0, k / Gs); Cj1 = FMath::Max(Cj1, k / Gs); } }
			int32 Cw = 0, Chh = 0;
			if (Ci1 >= 0)
			{
				Ci0 = FMath::Max(Ci0 - 1, 0); Cj0 = FMath::Max(Cj0 - 1, 0); Ci1 = FMath::Min(Ci1 + 1, Gs - 1); Cj1 = FMath::Min(Cj1 + 1, Gs - 1);
				Cw = Ci1 - Ci0 + 1; Chh = Cj1 - Cj0 + 1;
			}
			else { Ci0 = 0; Cj0 = 0; }
			MouthFields[i] = DeltaFields.Num();
			DeltaFields.Add((uint8)Ci0); DeltaFields.Add((uint8)Cj0); DeltaFields.Add((uint8)Cw); DeltaFields.Add((uint8)Chh);
			for (int32 j = Cj0; j < Cj0 + Chh; ++j) { for (int32 c = Ci0; c < Ci0 + Cw; ++c) { DeltaFields.Add((uint8)(int8)FMath::Clamp(FMath::RoundToInt32(Sd[j * Gs + c] * 8.f), -127, 127)); } }
			for (int32 j = Cj0; j < Cj0 + Chh; ++j) { for (int32 c = Ci0; c < Ci0 + Cw; ++c) { DeltaFields.Add((uint8)FMath::Clamp(FMath::RoundToInt32(Db[j * Gs + c] * 16.f), 0, 255)); } }
			DeltaFields.Append(Branches);
		}
	}
	const double CellCm = RadiusCm * UE_DOUBLE_PI / (2.0 * N);
	auto DirOf = [this](int32 X) { const int32 NN = N * N, Fc = X / NN, Rr = X - Fc * NN; return CellDir(Fc, Rr % N, Rr / N); };
	// (An estuary's reaches: its mouth's, and the main stem's above it, which its funnel may reach up.)
	for (int32 i = 0; i < NM; ++i)
	{
		if (((MouthRecords[i] >> 30) & 3) != 2) { continue; }
		WaterNear[MouthCells[i]] |= LandEstuaryBit;
		const int32 Up = UpOf(MouthCells[i]);
		if (Up >= 0 && (WaterNear[Up] & LandRiverBit)) { WaterNear[Up] |= LandEstuaryBit; }
	}
	TArray<TPair<int32, int32>> Near;
	TArray<int32> Stack;
	TSet<int32> Seen;
	for (int32 i = 0; i < NM; ++i)
	{
		if (MouthShapes[i] < 0) { continue; }
		FVector O, Ex, Ey;
		DeltaFrame(MouthCells[i], MouthRecords[i], O, Ex, Ey);
		MouthFrames[3 * i] = O; MouthFrames[3 * i + 1] = Ex; MouthFrames[3 * i + 2] = Ey;
		MouthTrunkT[i] = TrunkT(MouthCells[i], MouthRecords[i]);
		{
			// (Its channels' points' box, out by the widest one's floodplain, a kilometre and a fifth of a cell.)
			const uint8* S = DeltaShapes.GetData() + MouthShapes[i];
			const int32 Gs = S[0];
			const double H = 2.0 * ((MouthRecords[i] >> 16) & 0x3FFF) * 5000.0 / Gs;
			double Lo0 = 1.0e30, Lo1 = 1.0e30, Hi0 = -1.0e30, Hi1 = -1.0e30, Wm = 0.0;
			const uint8* Q = S + LandShapeHead + 2 * LandMaskBytes(Gs);
			const uint8* Field = DeltaFields.GetData() + MouthFields[i];
			const uint8* Extra = Field + 4 + 2 * Field[2] * Field[3];
			for (int32 c = 0; c < S[1] + Extra[0]; ++c)
			{
				if (c == S[1]) { Q = Extra + 1; }
				const int32 Np = Q[0];
				Wm = FMath::Max(Wm, FMath::Max(LandGet16(Q + 2), LandGet16(Q + 4)) * 10.0);
				for (int32 q = 1; q < Np; ++q)
				{
					const uint8* Pt = Q + LandChannelHead + q * LandPointBytes;
					const double X = (int16)LandGet16(Pt) * (H / 256.0), Y = (int16)LandGet16(Pt + 2) * (H / 256.0);
					Lo0 = FMath::Min(Lo0, X); Lo1 = FMath::Min(Lo1, Y); Hi0 = FMath::Max(Hi0, X); Hi1 = FMath::Max(Hi1, Y);
				}
				Q += LandChannelHead + Np * LandPointBytes;
			}
			const double Mg = LandFloodplainCm(Wm) + 1.0e5 + 0.2 * H;
			MouthChannelBoxes[4 * i] = (float)(Lo0 - Mg); MouthChannelBoxes[4 * i + 1] = (float)(Lo1 - Mg);
			MouthChannelBoxes[4 * i + 2] = (float)(Hi0 + Mg); MouthChannelBoxes[4 * i + 3] = (float)(Hi1 + Mg);
		}
		const double Reach = ((MouthRecords[i] >> 16) & 0x3FFF) * 5000.0 + CellCm;
		auto Inside = [&](int32 X)
		{
			const FVector D = DirOf(X) - O;
			return FMath::Abs(FVector::DotProduct(D, Ex)) * RadiusCm <= Reach && FMath::Abs(FVector::DotProduct(D, Ey)) * RadiusCm <= Reach && FVector::DotProduct(DirOf(X), O) > 0.0;
		};
		const int32 Start = CellAt(O);
		Stack.Reset();
		Seen.Reset();
		Stack.Add(Start);
		Seen.Add(Start);
		while (Stack.Num() > 0)
		{
			const int32 X = Stack.Pop(EAllowShrinking::No);
			if (X != Start && !Inside(X)) { continue; }
			Near.Add(TPair<int32, int32>(X, i));
			WaterNear[X] |= LandNearBit | LandMouthBit;
			for (int32 K = 0; K < 8; ++K)
			{
				const int32 Nb = Neighbour(X, K);
				if (!Seen.Contains(Nb)) { Seen.Add(Nb); Stack.Add(Nb); }
			}
		}
	}
	Near.Sort([](const TPair<int32, int32>& A, const TPair<int32, int32>& B) { return A.Key < B.Key || (A.Key == B.Key && A.Value < B.Value); });
	MouthNearCell.Reserve(Near.Num());
	MouthNearIndex.Reserve(Near.Num());
	for (const TPair<int32, int32>& Pr : Near) { MouthNearCell.Add(Pr.Key); MouthNearIndex.Add(Pr.Value); }
}

int32 FLandModel::MouthIndex(int32 C) const
{
	if (MouthCells.Num() == 0) { return -1; }
	const int32 I = Algo::LowerBound(MouthCells, C);
	return I < MouthCells.Num() && MouthCells[I] == C ? I : -1;
}

void FLandModel::DeltaFrame(int32 C, uint32 Record, FVector& OutO, FVector& OutEx, FVector& OutEy) const
{
	const double Tc = ((Record >> 8) & 0xFF) / 255.0;
	OutO = RiverPoint(C, Tc);
	FVector Way = RiverPoint(C, FMath::Min(Tc + 0.01, 1.0)) - RiverPoint(C, FMath::Max(Tc - 0.01, 0.0));
	Way = (Way - OutO * FVector::DotProduct(Way, OutO)).GetSafeNormal(1.0e-30);
	if (Way.IsNearlyZero()) { LandFrame(OutO, OutEx, OutEy); return; }
	OutEx = Way;
	OutEy = FVector::CrossProduct(OutO, Way).GetSafeNormal();
}

bool FLandModel::DeltaMiddle(int32 I, FVector& OutAt, double& OutReachCm) const
{
	if (!MouthFields.IsValidIndex(I) || MouthFields[I] < 0 || MouthFrames.Num() != 3 * MouthCells.Num() || !MouthShapes.IsValidIndex(I) || MouthShapes[I] < 0) { return false; }
	const uint8* S = DeltaShapes.GetData() + MouthShapes[I];
	const uint8* Fd = DeltaFields.GetData() + MouthFields[I];
	const int32 Gs = S[0], Ci0 = Fd[0], Cj0 = Fd[1], Cw = Fd[2], Chh = Fd[3];
	const double Hs = ((MouthRecords[I] >> 16) & 0x3FFF) * 5000.0, H = 2.0 * Hs / Gs;
	OutReachCm = LandGet16(S + 2) * H / 16.0;
	FVector2D Sum = FVector2D::ZeroVector;
	double Wt = 0.0;
	for (int32 j = 0; j < Chh; ++j)
	{
		for (int32 i = 0; i < Cw; ++i)
		{
			if (Fd[4 + Cw * Chh + j * Cw + i] == 0) { Sum += FVector2D(-Hs + (Ci0 + i + 0.5) * H, -Hs + (Cj0 + j + 0.5) * H); Wt += 1.0; }
		}
	}
	if (Wt <= 0.0 || OutReachCm <= 0.0) { return false; }
	const FVector2D L = Sum / Wt;
	OutAt = (MouthFrames[3 * I] + (MouthFrames[3 * I + 1] * L.X + MouthFrames[3 * I + 2] * L.Y) / RadiusCm).GetSafeNormal();
	return true;
}

double FLandModel::TrunkT(int32 C, uint32 Record) const
{
	const int32 Tq = (Record >> 8) & 0xFF;
	return Tq >= 255 ? 1.0 : FMath::Min(Tq / 255.0 + 6.0e4 / FMath::Max(RiverReachCm(C), 1.0), 1.0);
}

bool FLandModel::DeltaShape(int32 I, FLandDeltaShape& Out) const
{
	if (!MouthShapes.IsValidIndex(I) || MouthShapes[I] < 0 || !MouthRecords.IsValidIndex(I) || !MouthCells.IsValidIndex(I)) { return false; }
	const uint8* S = DeltaShapes.GetData() + MouthShapes[I];
	const uint32 Rec = MouthRecords[I];
	if (MouthFrames.Num() == 3 * MouthCells.Num()) { Out.O = MouthFrames[3 * I]; Out.Ex = MouthFrames[3 * I + 1]; Out.Ey = MouthFrames[3 * I + 2]; }
	else { DeltaFrame(MouthCells[I], Rec, Out.O, Out.Ex, Out.Ey); }
	const int32 Gs = S[0], GG = Gs * Gs;
	Out.G = Gs;
	Out.HalfCm = ((Rec >> 16) & 0x3FFF) * 5000.0;
	Out.CellCm = 2.0 * Out.HalfCm / Gs;
	Out.ReachCm = LandGet16(S + 2) * Out.CellCm / 16.0;
	Out.ApexCm = LandGet16(S + 4);
	Out.ApexSdCm = LandGet16(S + 6) * Out.CellCm / 16.0;
	Out.BankCm = LandGet16(S + 8);
	{
		TArray<uint8> IsLand, Built;
		TArray<float> Sd;
		LandShapeMasks(S, IsLand, Built);
		LandShapeFields(Gs, IsLand, Built, Sd, Out.Built);
		Out.SdCm.SetNumUninitialized(GG);
		for (int32 k = 0; k < GG; ++k) { Out.SdCm[k] = (float)(Sd[k] * Out.CellCm); }
	}
	Out.Channels.Reset();
	const uint8* Q = S + LandShapeHead + 2 * LandMaskBytes(Gs);
	for (int32 c = 0; c < S[1]; ++c)
	{
		FLandDeltaShape::FChannel& Ch = Out.Channels.AddDefaulted_GetRef();
		const int32 Np = Q[0];
		Ch.bTrunk = (Q[1] & 1) != 0;
		Ch.W0 = LandGet16(Q + 2) * 10.0; Ch.W1 = LandGet16(Q + 4) * 10.0; Ch.DepthCm = LandGet16(Q + 6);
		for (int32 q = 0; q < Np; ++q)
		{
			const uint8* Pt = Q + LandChannelHead + q * LandPointBytes;
			Ch.P.Add(FVector2D((int16)LandGet16(Pt), (int16)LandGet16(Pt + 2)) * (Out.CellCm / 256.0));
			Ch.LevelCm.Add(LandGet16(Pt + 4));
		}
		Q += LandChannelHead + Np * LandPointBytes;
	}
	return true;
}

namespace
{
	double LandShapeBilinear(const FLandDeltaShape& S, const TArray<float>& F, const FVector2D& L)
	{
		if (S.G < 2 || F.Num() != S.G * S.G) { return 0.0; }
		const double X = (L.X + S.HalfCm) / S.CellCm - 0.5, Y = (L.Y + S.HalfCm) / S.CellCm - 0.5;
		const int32 I = FMath::Clamp(FMath::FloorToInt32(X), 0, S.G - 2), J = FMath::Clamp(FMath::FloorToInt32(Y), 0, S.G - 2);
		const double Fx = FMath::Clamp(X - I, 0.0, 1.0), Fy = FMath::Clamp(Y - J, 0.0, 1.0);
		return FMath::Lerp(FMath::Lerp((double)F[J * S.G + I], (double)F[J * S.G + I + 1], Fx), FMath::Lerp((double)F[(J + 1) * S.G + I], (double)F[(J + 1) * S.G + I + 1], Fx), Fy);
	}
}

double FLandDeltaShape::SdAt(const FVector2D& L) const { return LandShapeBilinear(*this, SdCm, L); }
double FLandDeltaShape::BuiltAt(const FVector2D& L) const { return LandShapeBilinear(*this, Built, L); }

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
	return FMath::Max(FMath::Acos(FMath::Clamp(FVector::DotProduct(DirOf(C), NextPoint(C)), -1.0, 1.0)) * RadiusCm, 1.0);
}

FVector FLandModel::NextPoint(int32 C) const
{
	auto DirOf = [this](int32 X) { const int32 NN = N * N, Fc = X / NN, Rr = X - Fc * NN; return CellDir(Fc, Rr % N, Rr / N); };
	const int32 R = DownOf(C);
	if (R < 0) { return DirOf(C); }
	if (MouthCells.Num() > 0 && MouthOutlets.Num() == MouthCells.Num())
	{
		const int32 I = Algo::LowerBound(MouthCells, C);
		if (I < MouthCells.Num() && MouthCells[I] == C && MouthOutlets[I] != 0)
		{
			const FVector Pc = DirOf(C);
			FVector E1, E2;
			LandFrame(Pc, E1, E2);
			const double X = (int16)(MouthOutlets[I] & 0xFFFF) * 2500.0, Y = (int16)(MouthOutlets[I] >> 16) * 2500.0;
			return (Pc + (E1 * X + E2 * Y) / RadiusCm).GetSafeNormal();
		}
	}
	return DirOf(R);
}

double FLandModel::RiverFallHalfT(int32 C) const
{
	const double Reach = RiverReachCm(C);
	return Reach > 0.0 ? FMath::Max(0.5 * LandRiverWidthCm(DischargeM3s(C)), 1000.0) / Reach : 0.0;
}

double FLandModel::ValleyCellCm(int32 C) const
{
	const double Own = LandValleyCellCm(RadiusCm, N, DischargeM3s(C));
	uint64 Record = 0;
	// (A fill's side that needs more than its own cell's reach (the carve): marked so in its slope's last bit.)
	return N > FErosionSettings::CellsFor && RiverRecord(C, Record) && ((Record >> 56) & 1) ? LandSizedCellCm(RadiusCm, N) : Own;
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

namespace
{
	/** Whether a grid's point (N to a face's edge) lies past the face's corner on both ways, where three faces meet and there is
	 *  none: another stands in for it from each face (FLandModel::CellOff), so what is read by it steps there. */
	FORCEINLINE bool LandPastCorner(int32 I, int32 J, int32 N) { return (I < 0 || I >= N) && (J < 0 || J >= N); }
	/** One of the four points about a place's weight (A, B: which; X0, Y0: the first; Tx, Ty: how far on from it), with a third of what
	 *  one past the face's corner would have had: the same from any of the three faces (as DrainageAbout weighs them). */
	FORCEINLINE double LandCornerWeight(int32 A, int32 B, int32 X0, int32 Y0, double Tx, double Ty, int32 N)
	{
		double Wt = (A ? Tx : 1.0 - Tx) * (B ? Ty : 1.0 - Ty);
		if ((X0 < 0 || X0 + 1 >= N) && (Y0 < 0 || Y0 + 1 >= N)) { Wt += (X0 < 0 ? 1.0 - Tx : Tx) * (Y0 < 0 ? 1.0 - Ty : Ty) / 3.0; }
		return Wt;
	}
}

double FLandModel::LakeMaskAt(const FVector& DirIn, double* OutLevelCm, double* OutSeaShare, double* OutPanShare, double* OutSaltLakeShare) const
{
	double Mask = 0.0, Level = 0.0, Best = -1.0, Sea = 0.0, Pan = 0.0, SaltLake = 0.0;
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
				if (LandPastCorner(X0 + a, Y0 + b, N)) { continue; }
				const int32 C = CellOff(F, X0 + a, Y0 + b);
				const double Wt = LandCornerWeight(a, b, X0, Y0, Tx, Ty, N);
				// (The sea's cells: none drain on, at the sea's level.)
				Sea += Down[C] == 255 && Surface[C] <= 0.f ? Wt : 0.0;
				if (bShores || !(WaterNear[C] & LandLakeBit)) { continue; }
				Mask += Wt;
				const uint8 Kind = LakeKind.IsValidIndex(C) ? LakeKind[C] : 0;
				Pan += Kind == 2 ? Wt : 0.0; SaltLake += Kind == 1 ? Wt : 0.0;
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
					if (LandPastCorner(Xs0 + a, Ys0 + b, N * S)) { continue; }
					int32 C = -1, Si = 0, Sj = 0;
					ShorePoint(F, Xs0 + a, Ys0 + b, C, Si, Sj);
					float Lv = 0.f;
					uint8 Kind = 0;
					if (!ShoreWet(C, Sj * S + Si, &Lv, &Kind)) { continue; }
					const double Wt = LandCornerWeight(a, b, Xs0, Ys0, Txs, Tys, N * S);
					Mask += Wt;
					Pan += Kind == 2 ? Wt : 0.0; SaltLake += Kind == 1 ? Wt : 0.0;
					if (Wt > Best) { Best = Wt; Level = Lv; }
				}
			}
		}
	}
	if (OutLevelCm) { *OutLevelCm = Level; }
	if (OutSeaShare) { *OutSeaShare = Sea; }
	if (OutPanShare) { *OutPanShare = Pan; }
	if (OutSaltLakeShare) { *OutSaltLakeShare = SaltLake; }
	return Mask;
}

void FLandModel::UpdateBeds()
{
	BedRank.Reset();
	if (BedBits.Num() != (Delta.Num() + 63) / 64 || BedBits.Num() == 0) { BedBits.Reset(); BedLevels.Reset(); return; }
	BedRank.SetNumUninitialized(BedBits.Num());
	int32 Count = 0;
	for (int32 Wd = 0; Wd < BedBits.Num(); ++Wd) { BedRank[Wd] = Count; Count += FMath::CountBits64(BedBits[Wd]); }
	if (Count != BedLevels.Num() || Count == 0) { BedBits.Reset(); BedLevels.Reset(); BedRank.Reset(); }
}

double FLandModel::BedAt(const FVector& DirIn, double& OutLevelCm) const
{
	OutLevelCm = 0.0;
	if (BedRank.Num() == 0 || !IsValid()) { return 0.0; }
	int32 F = 0; double U = 0.0, V = 0.0;
	SlonkTerrain::FaceUV(DirIn.GetSafeNormal(), F, U, V);
	const double X = (U + 1.0) * 0.5 * N - 0.5, Y = (V + 1.0) * 0.5 * N - 0.5;
	const int32 X0 = FMath::FloorToInt32(X), Y0 = FMath::FloorToInt32(Y);
	const double Tx = X - X0, Ty = Y - Y0;
	double W = 0.0, Level = 0.0;
	for (int32 b = 0; b < 2; ++b)
	{
		for (int32 a = 0; a < 2; ++a)
		{
			if (LandPastCorner(X0 + a, Y0 + b, N)) { continue; }
			const int32 C = CellOff(F, X0 + a, Y0 + b);
			if (C < 0) { continue; }
			const uint64 Word = BedBits[C >> 6], Bit = 1ull << (C & 63);
			if (!(Word & Bit)) { continue; }
			const double Wt = LandCornerWeight(a, b, X0, Y0, Tx, Ty, N);
			W += Wt;
			Level += Wt * BedLevels[BedRank[C >> 6] + FMath::CountBits64(Word & (Bit - 1))];
		}
	}
	if (W <= 0.0) { return 0.0; }
	OutLevelCm = Level / W;
	return W;
}

namespace
{
	/**
	 * Every shore point (FLandModel::ShoreSub to a cell's edge) within so many steps of a direction, a step being a point's width at
	 * the middle of a face: its cell, its place in it, and how far off it lies, in steps, across the ground. Of whichever of the
	 * cube's faces it is on: each is asked for its own points, by where the direction lies on it or past its edge. (Counted in the
	 * steps of the face the direction is on, and those past its edge found by the nearest to where its own would be, a point three
	 * steps off from one face was four from the next: their grids meet at up to 60 degrees. What a lake holds of a cut near it was
	 * then another share either side of the edge, and the ground there a dead straight wall of 30 to 60 m.)
	 * bWanted(Steps): whether one so far off is of any use yet; asked before it is looked up, for a tenth of a step nearer than it
	 * may turn out to be, so what is visited is still to be compared.
	 */
	template <typename FWanted, typename FVisit>
	void LandShoreWithin(const FLandModel& M, const FVector& Dir, double Steps, FWanted&& bWanted, FVisit&& Visit)
	{
		constexpr int32 S = FLandModel::ShoreSub;
		const int32 NS = M.N * S;
		const double Step = UE_DOUBLE_HALF_PI / NS;
		for (int32 F = 0; F < 6; ++F)
		{
			// Where it lies on this face, or past its edge, by the face's axes (SlonkTerrain::CubeDir's).
			double Z = 0.0, A = 0.0, B = 0.0;
			switch (F)
			{
			case 0: Z = Dir.X; A = Dir.Y; B = Dir.Z; break;
			case 1: Z = -Dir.X; A = -Dir.Y; B = Dir.Z; break;
			case 2: Z = Dir.Y; A = -Dir.X; B = Dir.Z; break;
			case 3: Z = -Dir.Y; A = Dir.X; B = Dir.Z; break;
			case 4: Z = Dir.Z; A = Dir.Y; B = -Dir.X; break;
			default: Z = -Dir.Z; A = Dir.Y; B = Dir.X; break;
			}
			// (Within reach of the face at all: past 45 degrees by no more than that, its width there and half again.)
			const double Past = 1.0 + 4.0 * Steps * Step;
			if (Z <= 0.0 || FMath::Abs(A) > Past * Z || FMath::Abs(B) > Past * Z) { continue; }
			const double Ta = A / Z, Tb = B / Z;
			const double X = (FMath::Atan(Ta) / UE_DOUBLE_HALF_PI + 0.5) * NS - 0.5, Y = (FMath::Atan(Tb) / UE_DOUBLE_HALF_PI + 0.5) * NS - 0.5;
			// (A little further by a step's length there than asked, for it is taken where the direction is; then each by where it lies.)
			const SlonkTerrain::FFaceStep At1(Ta, Tb);
			const double Reach = Steps + 0.1, Ra = At1.ReachU(Reach), Rb = At1.ReachV(Reach);
			const int32 I0 = FMath::Max(FMath::CeilToInt32(X - Ra), 0), I1 = FMath::Min(FMath::FloorToInt32(X + Ra), NS - 1);
			const int32 J0 = FMath::Max(FMath::CeilToInt32(Y - Rb), 0), J1 = FMath::Min(FMath::FloorToInt32(Y + Rb), NS - 1);
			for (int32 J = J0; J <= J1; ++J)
			{
				for (int32 I = I0; I <= I1; ++I)
				{
					const double Near = At1.Length(I - X, J - Y);
					if (Near > Reach || !bWanted(FMath::Max(Near - 0.1, 0.0))) { continue; }
					const int32 C = M.Index(F, I / S, J / S), Pt = (J % S) * S + I % S;
					if (!M.ShoreWet(C, Pt)) { continue; }
					const FVector At = SlonkTerrain::CubeDir(F, -1.0 + (I + 0.5) * 2.0 / NS, -1.0 + (J + 0.5) * 2.0 / NS);
					const double Off = FVector::Dist(At, Dir) / Step;
					if (Off < Steps) { Visit(C, Pt, Off); }
				}
			}
		}
	}
	/** Whether a shore runs through any of the nine cells about a place in a face's grid, by a test of a cell's records: asked first,
	 *  for most of the land has none near. */
	template <typename FTest>
	bool LandShoreAbout(const FLandModel& M, int32 F, int32 Xc, int32 Yc, FTest&& Test)
	{
		for (int32 dj = -1; dj <= 1; ++dj)
		{
			for (int32 di = -1; di <= 1; ++di)
			{
				const int32 C = M.CellOff(F, Xc + di, Yc + dj);
				if (C >= 0 && Test(M.ShoreIndex(C), M.ShoreIndex2(C))) { return true; }
			}
		}
		return false;
	}
}

double FLandModel::ClosedBasinNearAt(const FVector& DirIn, double GroundCm, double& OutLevelCm) const
{
	OutLevelCm = 0.0;
	// (Each basin about by the salt it leaves here: its nearness, and how far over its level the ground is.)
	double BestSalt = -1.0;
	auto Consider = [&](double W, double LevelCm, double& InOutBest)
	{
		const double Salt = W * BasinSaltOver(GroundCm - LevelCm);
		if (W > 0.0 && (Salt > BestSalt || (Salt == BestSalt && W > InOutBest))) { BestSalt = Salt; InOutBest = W; OutLevelCm = LevelCm; }
	};
	if (WaterNear.Num() != Delta.Num() || Surface.Num() != Delta.Num() || !IsValid()) { return 0.0; }
	int32 F = 0; double U = 0.0, V = 0.0;
	SlonkTerrain::FaceUV(DirIn.GetSafeNormal(), F, U, V);
	const double X = (U + 1.0) * 0.5 * N - 0.5, Y = (V + 1.0) * 0.5 * N - 0.5;
	const int32 Xc = FMath::RoundToInt32(X), Yc = FMath::RoundToInt32(Y);
	double Best = 0.0;
	if (ShoreRank.Num() == 0)
	{
		// (Without shores: the closed lakes' cells about it, fading out within the nine looked at, a cell and a half from a
		// lake cell's middle, so the ground's salt never ends at the edge of the window, nor past where WaterAt looks at all.)
		for (int32 dj = -1; dj <= 1; ++dj) for (int32 di = -1; di <= 1; ++di)
		{
			const int32 C = CellOff(F, Xc + di, Yc + dj);
			if (C < 0 || !LakeKind.IsValidIndex(C) || LakeKind[C] == 0) { continue; }
			const double W = 1.0 - FMath::SmoothStep(0.5, 1.5, FMath::Sqrt(FMath::Square(Xc + di - X) + FMath::Square(Yc + dj - Y)));
			Consider(W, Surface[C], Best);
		}
		return Best;
	}
	// (Quick: whether a closed lake's shore runs through any of the nine cells about it.)
	const auto Closed = [this](int32 R, int32 R2) { return (R >= 0 && ShoreKinds.IsValidIndex(R) && ShoreKinds[R] > 0) || (R2 >= 0 && ShoreKinds2.IsValidIndex(R2) && ShoreKinds2[R2] > 0); };
	if (!LandShoreAbout(*this, F, Xc, Yc, Closed)) { return 0.0; }
	// (Its shore's points under a closed lake's water within three steps.)
	LandShoreWithin(*this, DirIn.GetSafeNormal(), 3.0, [](double) { return true; }, [&](int32 C, int32 Pt, double Off)
	{
		float Lv = 0.f;
		uint8 Kind = 0;
		if (ShoreWet(C, Pt, &Lv, &Kind) && Kind != 0) { Consider(1.0 - FMath::SmoothStep(1.0, 3.0, Off), Lv, Best); }
	});
	return Best;
}

namespace
{
	/** Each lake's water near a direction, as FLandModel::LakeNearAt reads it: for each of its shore's wet points within three
	 *  steps, its nearness (whole within one, none past three) and its lake's level; without shores, each lake cell within a
	 *  cell and a half (whole within half a cell: the nine about it are all that are read). */
	template <typename FSkip, typename FVisit>
	void LandLakesNear(const FLandModel& M, const FVector& DirIn, FSkip&& Skip, FVisit&& Visit)
	{
		if (M.WaterNear.Num() != M.Delta.Num() || M.Surface.Num() != M.Delta.Num() || !M.IsValid()) { return; }
		const int32 N = M.N;
		int32 F = 0; double U = 0.0, V = 0.0;
		SlonkTerrain::FaceUV(DirIn.GetSafeNormal(), F, U, V);
		const double X = (U + 1.0) * 0.5 * N - 0.5, Y = (V + 1.0) * 0.5 * N - 0.5;
		const int32 Xc = FMath::RoundToInt32(X), Yc = FMath::RoundToInt32(Y);
		if (M.ShoreRank.Num() == 0)
		{
			for (int32 dj = -1; dj <= 1; ++dj) for (int32 di = -1; di <= 1; ++di)
			{
				const int32 C = M.CellOff(F, Xc + di, Yc + dj);
				if (C < 0 || !(M.WaterNear[C] & LandLakeBit)) { continue; }
				const double W = 1.0 - FMath::SmoothStep(0.5, 1.5, FMath::Sqrt(FMath::Square(Xc + di - X) + FMath::Square(Yc + dj - Y)));
				if (W > 0.0 && !Skip(W)) { Visit(W, (double)M.Surface[C]); }
			}
			return;
		}
		// (Quick: whether a lake's shore runs through any of the nine cells about it.)
		if (!LandShoreAbout(M, F, Xc, Yc, [](int32 R, int32 R2) { return R >= 0 || R2 >= 0; })) { return; }
		const auto Nearness = [](double Off) { return 1.0 - FMath::SmoothStep(1.0, 3.0, Off); };
		LandShoreWithin(M, DirIn.GetSafeNormal(), 3.0, [&](double Off) { return !Skip(Nearness(Off)); }, [&](int32 C, int32 Pt, double Off)
		{
			float Lv = 0.f;
			if (M.ShoreWet(C, Pt, &Lv)) { Visit(Nearness(Off), (double)Lv); }
		});
	}
}

double FLandModel::LakeNearAt(const FVector& DirIn, double& OutLevelCm) const
{
	OutLevelCm = 0.0;
	double Best = 0.0;
	LandLakesNear(*this, DirIn, [&](double W) { return W <= Best; }, [&](double W, double Lv) { if (W > Best) { Best = W; OutLevelCm = Lv; } });
	return Best;
}

double FLandModel::LakeHeldCut(const FVector& DirIn, double GroundCm, double CutCm) const
{
	if (CutCm >= 0.0) { return CutCm; }
	// (Each lake near pulls the cut up to its own limit by how near it is, and the strongest pull holds: by one lake's level
	// alone, the nearest's, the limit flipped where two lakes at different levels came equally near, a step of tens of metres.
	// A point whose pull could not pass the strongest yet, the whole cut by its nearness, is not looked up.)
	double Pull = 0.0;
	LandLakesNear(*this, DirIn, [&](double W) { return -W * CutCm <= Pull; }, [&](double W, double Lv) { Pull = FMath::Max(Pull, W * (FMath::Max(CutCm, -0.5 * FMath::Abs(GroundCm - Lv)) - CutCm)); });
	return CutCm + Pull;
}

double FLandModel::LakeLowerCm(const FVector& DirIn, double GroundCm, double LowerCm) const
{
	LandLakesNear(*this, DirIn, [&](double W) { return (1.0 - W) * FLandWater::FreeCm >= LowerCm; }, [&](double W, double Lv)
	{
		const double Over = GroundCm - Lv;
		LowerCm = FMath::Min(LowerCm, 0.5 * FMath::Max3(Over, -Over - FLandWater::BelowCm, 0.0) + (1.0 - W) * FLandWater::FreeCm);
	});
	return LowerCm;
}

int32 FLandModel::DrainageAbout(const FVector& DirIn, FVector OutMid[4], FVector OutWay[4], double OutWeight[4]) const
{
	if (!IsValid() || Down.Num() != 6 * N * N) { return 0; }
	const FVector Dir = DirIn.GetSafeNormal();
	int32 F = 0; double U = 0.0, V = 0.0;
	SlonkTerrain::FaceUV(Dir, F, U, V);
	const double X = (U + 1.0) * 0.5 * N - 0.5, Y = (V + 1.0) * 0.5 * N - 0.5;
	const int32 I0 = FMath::FloorToInt32(X), J0 = FMath::FloorToInt32(Y);
	const double Fx = X - I0, Fy = Y - J0;
	auto DirOfCell = [this](int32 C) { const int32 NN = N * N, Fc = C / NN, Rr = C - Fc * NN; return CellDir(Fc, Rr % N, Rr / N); };
	// (Where three faces meet, the cell past the face's corner on both ways is none: CellOff stands one of the two side
	// cells in for it, a different one from each face, so the frames' weights changed from one face to the next. Its weight
	// goes to the other three alike, which comes to the same from either face along the edges they share, and to none of
	// it where it fades out, at the corner cell's middle lines.)
	auto Off = [this](int32 K) { return K < 0 || K >= N; };
	double Spare = 0.0;
	for (int32 Dj = 0; Dj <= 1; ++Dj) { for (int32 Di = 0; Di <= 1; ++Di) { if (Off(I0 + Di) && Off(J0 + Dj)) { Spare = (Di ? Fx : 1.0 - Fx) * (Dj ? Fy : 1.0 - Fy); } } }
	int32 Count = 0;
	for (int32 Dj = 0; Dj <= 1; ++Dj)
	{
		for (int32 Di = 0; Di <= 1; ++Di)
		{
			if (Off(I0 + Di) && Off(J0 + Dj)) { continue; }
			const int32 C = CellOff(F, I0 + Di, J0 + Dj);
			const FVector Mid = DirOfCell(C);
			const int32 R = DownOf(C);
			FVector Way = FVector::ZeroVector;
			if (R >= 0) { Way = DirOfCell(R) - Mid; Way = (Way - Mid * FVector::DotProduct(Way, Mid)).GetSafeNormal(1.0e-30); }
			OutMid[Count] = Mid; OutWay[Count] = Way;
			OutWeight[Count] = (Di ? Fx : 1.0 - Fx) * (Dj ? Fy : 1.0 - Fy) + Spare / 3.0;
			++Count;
		}
	}
	return Count;
}

FLandWater FLandModel::WaterAt(const FVector& DirIn, double MinWavelengthCm, double GroundCm, double Settled) const
{
	FLandWater W;
	W.GroundCm = GroundCm;
	if (!HasWater()) { return W; }
	const FVector Dir = DirIn.GetSafeNormal();
	int32 F = 0; double U = 0.0, V = 0.0;
	SlonkTerrain::FaceUV(Dir, F, U, V);
	const double X = (U + 1.0) * 0.5 * N - 0.5, Y = (V + 1.0) * 0.5 * N - 0.5;
	const int32 Ic = FMath::RoundToInt32(X), Jc = FMath::RoundToInt32(Y);
	// (On cells finer than CellsFor's a river is drawn on a coarse mesh from as far as on those, two cells off.)
	const double CellCm = RadiusCm * UE_DOUBLE_PI / (2.0 * N), SizedCellCm = LandSizedCellCm(RadiusCm, N);
	const bool bFar = N > FErosionSettings::CellsFor && MinWavelengthCm > 0.1 * CellCm;
	if (!(WaterNear[CellOff(F, Ic, Jc)] & (bFar ? LandNearBit | LandFarBit : LandNearBit))) { return W; }

	// ---- lakes: the points of a lake's shore among the four about it, at their lake's one level ----
	double LakeLevel = 0.0, SeaShare = 0.0, PanShare = 0.0, SaltLakeShare = 0.0;
	const double LakeMask = LakeMaskAt(Dir, &LakeLevel, &SeaShare, &PanShare, &SaltLakeShare);
	// (Of the lake here, how much is a salt pan's: a closed basin's that keeps little water, its floor a flat crust.)
	const double PanW = LakeMask > 0.0 ? FMath::Clamp(PanShare / LakeMask, 0.0, 1.0) : 0.0;
	// (How much of it is a fresh lake's shore, for what grows by the water: a closed basin's water is salt.)
	if (LakeMask > 0.0) { W.FreshShore = (float)(FMath::SmoothStep(0.0, LakeEdge, LakeMask) * FMath::Clamp(1.0 - (PanShare + SaltLakeShare) / LakeMask, 0.0, 1.0)); }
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
	// A salt pan: where its water would stand, a flat crust at its level (what its wet years leave), dry; its rim as a
	// lake's. A salt lake: the dry ground just over its water (up to 8 m) crusted where its shore's points reach.
	// (Only where the ground lies at the pan's level: land the drawn detail stands up over it inside its outline, which the
	// model's own land is flooded over, stays as it is.)
	// (The pan's crust alone, apart from a salt lake's crusted rim: rivers give out on the one, and run on over the other
	// into their lake.)
	double PanCrust = 0.0, PanOutline = 0.0, PanOver = 0.0, SaltRim = 0.0;
	if (PanW > 0.0)
	{
		const double Over = G - LakeLevel;
		PanOver = Over;
		G = FMath::Lerp(G, FMath::Max(G, LakeLevel), FMath::SmoothStep(0.0, LakeEdge, LakeMask) * PanW);
		PanOutline = FMath::SmoothStep(0.5 * LakeEdge, 2.0 * LakeEdge, LakeMask) * PanW;
		PanCrust = PanOutline * (1.0 - FMath::SmoothStep(0.0, 300.0, Over));
	}
	if (SaltLakeShare > 0.0 && G >= LakeLevel)
	{
		SaltRim = FMath::SmoothStep(0.0, LakeEdge, SaltLakeShare) * (1.0 - FMath::SmoothStep(0.0, 800.0, G - LakeLevel));
	}
	// (Round a closed basin: how near its water (a salt lake's or a salt pan's, within three of its shore's points, some 3.5 km
	// on an Earth), and its level, for how salt its ground is (SlonkTerrain's, by the ground as it is drawn). Its lake's
	// mask, which gives out at its outline, said nothing of the ground just past its crust.)
	{
		double ClosedLevel = 0.0;
		const double ClosedNear = ClosedBasinNearAt(Dir, G, ClosedLevel);
		if (ClosedNear > 0.0) { W.BasinNear = (float)ClosedNear; W.BasinLevelCm = ClosedLevel; }
	}
	// (The land itself, its rim raised, before any river's valley: a lake's water stands only where it lies under the
	// lake's level, so a valley cut under the level near its shore is the river's, not the lake's.)
	const double GLake = G;

	// ---- rivers, over land: from the river cells about it, each along its curve to the cell it drains to ----
	double Bed = TNumericLimits<double>::Max(), RiverLevel = 0.0, LevelSum = 0.0, LevelWt = 0.0, Valley = 0.0, ShoreLevel = 0.0, ShoreWt = 0.0;
	bool bChannel = false;
	// (The plane about it: a cell's middle, as a point on it, the sample at its origin.)
	const FVector E1 = FVector::CrossProduct(Dir, FMath::Abs(Dir.Z) < 0.9 ? FVector::ZAxisVector : FVector::XAxisVector).GetSafeNormal();
	const FVector E2 = FVector::CrossProduct(Dir, E1);
	auto FlatDir = [&](const FVector& At)
	{
		const FVector D = At - Dir;
		return FVector2D(FVector::DotProduct(D, E1), FVector::DotProduct(D, E2)) * RadiusCm;
	};
	auto Flat = [&](int32 C)
	{
		const int32 NN = N * N, Fc = C / NN, Rr = C - Fc * NN;
		return FlatDir(CellDir(Fc, Rr % N, Rr / N));
	};
	// (Where a river cell's reach runs to, and on from there, as RiverPoint has them: its mouth's outlet, or the next
	// cell's middle; straight on past an outlet or the sea's cell, else where the next cell's own reach runs.)
	auto FlatNext = [&](int32 C) { return FlatDir(NextPoint(C)); };
	auto FlatOnFrom = [&](int32 C, int32 R, const FVector2D& Pc, const FVector2D& Pr)
	{
		const int32 RR = DownOf(R);
		return RR >= 0 && Pr == Flat(R) ? FlatNext(R) : Pr * 2.0 - Pc;
	};
	const double Asked = FMath::Max(MinWavelengthCm, 0.0);
	double PlainSeen = 0.0;
	const double LevelAsk = LevelAskCm(Asked);
	const bool bSeenFar = LevelAsk > SeenFromCm;

	// ---- deltas: the land a river's sediment built out into the sea where it meets it, as the carve grew it (each mouth's
	// shape, DeltaShapes) ----
	// Its plain, over the cells it built and out from them (its share there): rising from half a metre over the sea at its
	// shore to its apex's height as far in as its course's end; its front falling away under the sea from its shore, ever
	// more steeply, to the sea's own floor. The land is raised to it, never lowered: what stands higher is left. Its shore,
	// finer than its cells, winds with a noise. Its channels (its river's own run on, and the arms parting from it) are cut
	// into it with the rivers below; where a river's course ends short of the sea, its shape is its channel alone, run on
	// across the land to it.
	struct FFan { int32 C; double Ta, Ts, Lod, Lw, Target, Share, H, ApexH, Hs, SdApex, Bank; bool bBuilt; const uint8* Ch; int32 NumCh; FVector O3, Ex3, Ey3; FVector2D Lp; const uint8* Fd; };
	constexpr int32 MaxFans = 8;
	FFan Fans[MaxFans]; int32 NumFans = 0;
	double FanShare = 0.0, FanRaise = 0.0;
	const int32 Cs = CellOff(F, Ic, Jc);
	if ((WaterNear[Cs] & LandMouthBit) && MouthNearCell.Num() > 0)
	{
		for (int32 q = Algo::LowerBound(MouthNearCell, Cs); q < MouthNearCell.Num() && MouthNearCell[q] == Cs && NumFans < MaxFans; ++q)
		{
			const int32 I = MouthNearIndex[q], C = MouthCells[I];
			const uint32 Rec = MouthRecords[I];
			const uint8* S = DeltaShapes.GetData() + MouthShapes[I];
			const uint8* Fd = DeltaFields.GetData() + MouthFields[I];
			const int32 Gs = S[0], Ci0 = Fd[0], Cj0 = Fd[1], Cw = Fd[2], Chh = Fd[3];
			const double Hs = ((Rec >> 16) & 0x3FFF) * 5000.0, H = 2.0 * Hs / Gs;
			const double Reach = LandGet16(S + 2) * H / 16.0, ApexH = LandGet16(S + 4), SdApex = FMath::Max(LandGet16(S + 6) * H / 16.0, 1.0), Bank = LandGet16(S + 8);
			const FVector O3 = MouthFrames[3 * I], Ex3 = MouthFrames[3 * I + 1], Ey3 = MouthFrames[3 * I + 2];
			const FVector Dv = Dir - O3;
			const FVector2D Lp(FVector::DotProduct(Dv, Ex3) * RadiusCm, FVector::DotProduct(Dv, Ey3) * RadiusCm);
			if (FMath::Abs(Lp.X) > Hs + H || FMath::Abs(Lp.Y) > Hs + H || FVector::DotProduct(Dir, O3) <= 0.0) { continue; }
			// (Counted only where its fields or its channels' valleys reach: a shape whose square alone holds the sample
			// takes no place among the few a sample reads.)
			{
				const double Gx0 = (Lp.X + Hs) / H - 0.5 - Fd[0], Gy0 = (Lp.Y + Hs) / H - 0.5 - Fd[1];
				const bool bInFields = Fd[2] >= 2 && Fd[3] >= 2 && Gx0 >= 0.0 && Gy0 >= 0.0 && Gx0 <= Fd[2] - 1.0 && Gy0 <= Fd[3] - 1.0;
				const float* Bx = MouthChannelBoxes.GetData() + 4 * I;
				const bool bInChannels = S[1] > 0 && Lp.X >= Bx[0] && Lp.Y >= Bx[1] && Lp.X <= Bx[2] && Lp.Y <= Bx[3];
				if (!bInFields && !bInChannels) { continue; }
			}
			const bool bBuilt = Reach > 0.0;
			const double Lod = bBuilt ? 1.0 - FMath::SmoothStep(0.5 * Reach, Reach, Asked) : 0.0;
			double Lw = 1.0e9, Target = -1.0e30, Share = 0.0;
			// (Bilinear over the cells it keeps, which end a cell past the last it built any share of: outside them, it
			// built nothing.)
			const double Gx = (Lp.X + Hs) / H - 0.5 - Ci0, Gy = (Lp.Y + Hs) / H - 0.5 - Cj0;
			if (Lod > 0.0 && Cw >= 2 && Chh >= 2 && Gx >= 0.0 && Gy >= 0.0 && Gx <= Cw - 1.0 && Gy <= Chh - 1.0)
			{
				const int32 I0 = FMath::Clamp(FMath::FloorToInt32(Gx), 0, Cw - 2), J0 = FMath::Clamp(FMath::FloorToInt32(Gy), 0, Chh - 2);
				const double Fx = FMath::Clamp(Gx - I0, 0.0, 1.0), Fy = FMath::Clamp(Gy - J0, 0.0, 1.0);
				const int8* Sd8 = (const int8*)(Fd + 4);
				const uint8* D8 = Fd + 4 + Cw * Chh;
				const int32 K00 = J0 * Cw + I0, K10 = K00 + 1, K01 = K00 + Cw, K11 = K01 + 1;
				double Sd = FMath::Lerp(FMath::Lerp((double)Sd8[K00], (double)Sd8[K10], Fx), FMath::Lerp((double)Sd8[K01], (double)Sd8[K11], Fx), Fy) * H / 8.0;
				const double Db = FMath::Lerp(FMath::Lerp((double)D8[K00], (double)D8[K10], Fx), FMath::Lerp((double)D8[K01], (double)D8[K11], Fx), Fy) / 16.0;
				const double Bs = LandBuiltShare(Db), Wf = LandFrontShare(Db), Gp = FMath::SmoothStep(0.0, 0.15, Bs);
				// (Its shore finer than its cells, winding: each of two noises where the sample is finer than it, fading out
				// with its share built.)
				const double Fine = 1.0 - FMath::SmoothStep(0.25 * H, H, Asked), Finer = 1.0 - FMath::SmoothStep(0.08 * H, 0.3 * H, Asked);
				if (Fine > 0.0 && Gp > 0.0)
				{
					Sd += Gp * H * (0.68 * Fine * SlonkTerrain::Noise3(Dir * (RadiusCm / (0.9 * H)) + FVector(3.7, 1.9, 8.3)) + (Finer > 0.0 ? 0.26 * Finer * SlonkTerrain::Noise3(Dir * (RadiusCm / (0.3 * H)) + FVector(6.1, 4.4, 2.2)) : 0.0));
				}
				// (Where its share of what it built fades, its shore as if further out, by up to three cells: its front falls
				// away there as it does out from its shore, whatever the depth under it, rather than its plain sinking in a
				// blend with the floor of a deep sea.)
				Sd -= (1.0 - Bs) * 3.0 * H;
				const double Plain = 50.0 + (ApexH - 50.0) * FMath::Clamp(Sd / SdApex, 0.0, 1.0);
				const double Xf = FMath::Max(-Sd, 0.0);
				// (Its front: out from its shore falling 1 in 33, ever more steeply out to 25% (a steep delta's foreset, some 14
				// degrees) a fifth and a little more of its reach out, and on at that.)
				const double Rf = FMath::Max(Reach, 1.0e5), X1 = 0.22 * Rf;
				Target = Sd >= 0.0 ? Plain : Xf <= X1 ? 50.0 - 0.03 * Xf - 0.5 * Xf * Xf / Rf : 50.0 - 0.03 * X1 - 0.5 * X1 * X1 / Rf - 0.25 * (Xf - X1);
				// (Its plain where it built; its front out past that, falling on to meet the sea's floor as its share of the front
				// fades, from three cells off what it built to eight, rather than stopping over a deep sea as a cliff.)
				// (And toward its square's edges: the front may run on to them, where its fields end.)
				const double ToEdge = Hs - FMath::Max(FMath::Abs(Lp.X), FMath::Abs(Lp.Y));
				const double Raise = FMath::Max(Target - G, 0.0) * FMath::Max(Gp, Wf * FMath::SmoothStep(0.0, H, Xf) * FMath::SmoothStep(0.0, 4.0 * H, ToEdge)) * Lod;
				G += Raise;
				FanRaise += Raise;
				Lw = Sd >= 0.0 ? FMath::Max(Plain - Bank, 0.0) : 0.0;
				Share = Gp * Lod * (1.0 - FMath::SmoothStep(0.0, 4.0 * Bank / 0.03 + 1000.0, Xf));
				FanShare = FMath::Max(FanShare, Share);
				ShoreLevel += Lw * Share; ShoreWt += Share;
			}
			Fans[NumFans++] = { C, (Rec & 0xFF) / 255.0, MouthTrunkT[I], Lod, Lw, Target, Share, H, ApexH, Hs, SdApex, Bank, bBuilt, S + LandShapeHead + 2 * LandMaskBytes(Gs), (int32)S[1], O3, Ex3, Ey3, Lp, Fd };
		}
	}
	Valley = FMath::Max(Valley, FanShare);
	W.Fan = (float)FanShare;
	// (A delta's plain less its banks at a point of the plane, and how much of what it built is there: for its river's level
	// along its course, read on the course, not at the sample beside it.)
	auto FanPlainAt = [&](const FFan& Fn, const FVector2D& At, double& OutLw)
	{
		OutLw = 1.0e9;
		const FVector D = (Dir + (E1 * At.X + E2 * At.Y) / RadiusCm).GetSafeNormal() - Fn.O3;
		const int32 Ci0 = Fn.Fd[0], Cj0 = Fn.Fd[1], Cw = Fn.Fd[2], Chh = Fn.Fd[3];
		const double Gx = (FVector::DotProduct(D, Fn.Ex3) * RadiusCm + Fn.Hs) / Fn.H - 0.5 - Ci0, Gy = (FVector::DotProduct(D, Fn.Ey3) * RadiusCm + Fn.Hs) / Fn.H - 0.5 - Cj0;
		if (Fn.Lod <= 0.0 || Cw < 2 || Chh < 2 || Gx < 0.0 || Gy < 0.0 || Gx > Cw - 1.0 || Gy > Chh - 1.0) { return 0.0; }
		const int32 I0 = FMath::Clamp(FMath::FloorToInt32(Gx), 0, Cw - 2), J0 = FMath::Clamp(FMath::FloorToInt32(Gy), 0, Chh - 2);
		const double Fx = FMath::Clamp(Gx - I0, 0.0, 1.0), Fy = FMath::Clamp(Gy - J0, 0.0, 1.0);
		const int8* Sd8 = (const int8*)(Fn.Fd + 4);
		const uint8* D8 = Fn.Fd + 4 + Cw * Chh;
		const int32 K00 = J0 * Cw + I0, K10 = K00 + 1, K01 = K00 + Cw, K11 = K01 + 1;
		const double Bs = LandBuiltShare(FMath::Lerp(FMath::Lerp((double)D8[K00], (double)D8[K10], Fx), FMath::Lerp((double)D8[K01], (double)D8[K11], Fx), Fy) / 16.0);
		const double Sd = FMath::Lerp(FMath::Lerp((double)Sd8[K00], (double)Sd8[K10], Fx), FMath::Lerp((double)Sd8[K01], (double)Sd8[K11], Fx), Fy) * Fn.H / 8.0 - (1.0 - Bs) * 3.0 * Fn.H;
		OutLw = Sd >= 0.0 ? FMath::Max(50.0 + (Fn.ApexH - 50.0) * FMath::Clamp(Sd / Fn.SdApex, 0.0, 1.0) - Fn.Bank, 0.0) : 0.0;
		return FMath::SmoothStep(0.0, 0.15, Bs) * Fn.Lod;
	};

	// Follow only estuary reaches into shallow sea. No inland floodplain
	// may fill the sea floor, and lakes and closed basins stay independent.
	const bool bShelf = GroundCm < 0.0 && G < 0.0 && G > -3500.0 && LakeMask <= 0.0 && Asked < 2.e5;
	if (GroundCm >= 0.0 || (NumFans > 0 && G >= 0.0) || bShelf)
	{
		// How steeply a river runs from a cell on to the next (rise over run), for its meanders.
		auto FallOf = [&](int32 C, int32 R) { return FMath::Max((double)Surface[C] - (double)Surface[R], 0.0) / FMath::Max((FlatNext(C) - Flat(C)).Size(), 1.0); };
		// Each river near it: where it lies across the river's course, and the river there.
		// (Across: from its channel, which winds; Off: from its course, which does not: its valley follows its course, and its
		// floodplain is wide enough to hold the channel's winding.)
		struct FReach { double Across, Off, Level, Wd, Dp, Fade, Coast, FillS, Beyond, LevelHi, LevelLo, ChanFade = 1.0; bool bSoftCut = false; double PlainCm = 0.0, CoastW = 1.0, Signed = 1.0e12; uint16 Stem = 0; FVector2D Away = FVector2D::ZeroVector; double Gentle = 1.0, Est = 0.0; bool bTrib = false; double Drawn = 1.0;
			/** In a gorge: how far its channel winds off its course here, how much its walls follow that (fading out about its
			 *  cells' middles, where streams join it at its course), and how hard its rock is (-1 off a river's own reach: none). */
			double Wind = 0.0, Follow = 0.0, GorgeLeft = 0.0, GorgeRight = 0.0, WdRiver = 0.0; float Hard = -1.f;
			/** Below a fall: its plunge pool, how far the sample is from its middle in its radii (over 1 outside it), its radius
			 *  and how much deeper than the channel it is dug at its middle. */
			double PoolR = 1.0e9, PoolRp = 0.0, PoolDeep = 0.0;
			double Bend = 0.0; };
		// (The rivers' cells about it, one ring, or two on a grid finer than the wear's (25 cells), and the channels of deltas
		// and estuaries near it after them: room for as many of those as a ring leaves on the wear's own grid, 23.)
		constexpr int32 MaxReaches = 48;
		FReach Reaches[MaxReaches]; int32 NumReaches = 0;
		int32 Seen[25]; int32 NumSeen = 0;
		const int32 Rings = N > FErosionSettings::CellsFor ? 2 : 1;
		for (int32 Dj = -Rings; Dj <= Rings; ++Dj)
		{
			for (int32 Di = -Rings; Di <= Rings; ++Di)
			{
				const int32 C = CellOff(F, Ic + Di, Jc + Dj);
				if (!(WaterNear[C] & LandRiverBit)) { continue; }
				if (bShelf && !(WaterNear[C] & LandEstuaryBit)) { continue; }
				if (FMath::Max(FMath::Abs(Di), FMath::Abs(Dj)) > 1 && !bFar && !(WaterNear[C] & LandWideBit)) { continue; }
				// (How far its valley reaches, by its cell; and from how far it may be drawn.)
				const double ValleyCm = ValleyCellCm(C), EndCm = LandValleyEnd * (bFar ? SizedCellCm : ValleyCm);
				bool bDup = false;
				for (int32 s = 0; s < NumSeen; ++s) { bDup |= Seen[s] == C; }
				if (bDup) { continue; }
				Seen[NumSeen++] = C;
				const int32 R = DownOf(C);
				// The cell it comes from (its main stem's, the largest inflow) and the one it goes on to; and whether it is the
				// main stem on into R (its width and fall then run on into R's own reach's, so the river runs on unbroken).
				const int32 Up = UpOf(C), RR = DownOf(R);
				const bool bStem = RR >= 0 && UpOf(R) == C && (WaterNear[R] & LandRiverBit);
				const FVector2D Pc = Flat(C), Pr = FlatNext(C);
				const FVector2D Pu = Up >= 0 ? Flat(Up) : Pc * 2.0 - Pr;
				const FVector2D Prr = FlatOnFrom(C, R, Pc, Pr);
				// (A stream joining a greater river ends over at that river's channel (JoinShift), its course coming over to it
				// along the last of its reach (JoinSpan).)
				const double JoinWind = JoinWindCm(C);
				// (Passed over at once where its whole course lies further off than its valley could reach, as it is below for less
				// once its nearest point is found, which is most of a reach's cost: its course keeps within a little of the straight
				// line between its cells' middles. A cubic Hermite strays from its chord by no more than 4/27 of how far its two
				// tangents differ from the chord (t(1-t)^2 and t^2(1-t) at their most), and its bend by no more than its amplitudes;
				// its curve's straight pieces lie within the same. How far its valley reaches: as far as below at the most, its
				// meanders and width at the widest its flow reaches. Not where it is an estuary, whose funnel widens past that.)
				if (bSkipFarReaches && !(WaterNear[C] & LandEstuaryBit))
				{
					const FVector2D Chord = Pr - Pc;
					const double L2 = Chord.SizeSquared();
					const double Uc = L2 > 0.0 ? FMath::Clamp(-FVector2D::DotProduct(Pc, Chord) / L2, 0.0, 1.0) : 0.0;
					const double ChordDist = (Pc + Chord * Uc).Size();
					const uint32 BendBits = RiverBend(C);
					double BendAmp = 0.0;
					for (int32 k = 0; k < 4; ++k) { BendAmp += FMath::Abs((double)(int8)((BendBits >> (8 * k)) & 0xFF)) / 127.0 * BendMax[k]; }
					const double Stray = 4.0 / 27.0 * (((Pr - Pu) * 0.5 - Chord).Size() + ((Prr - Pc) * 0.5 - Chord).Size()) + BendAmp * Chord.Size() + FMath::Abs(JoinWind);
					const double WidestCm = LandRiverWidthCm(FMath::Max(DischargeM3s(C), R >= 0 ? DischargeM3s(R) : 0.0));
					if ((ChordDist - Stray) * (1.0 - 1.0e-6) - 100.0 > EndCm + (2.4 + 3.0 + 1.5) * WidestCm) { continue; }
				}
				// (Whether it has a shape at its mouth, a delta built there or its channel run on to the sea: its course's end
				// then meets its shape's first channel, straight.)
				// (Read from its own mouth, not from the shapes the sample counts about it, which leave off where their land and
				// channels end: else its course and its channel's end would change there, inside its square.)
				int32 FanK = -1;
				for (int32 k = 0; k < NumFans; ++k) { if (Fans[k].C == C) { FanK = k; } }
				const int32 OwnI = MouthIndex(C);
				const bool bOwnShape = OwnI >= 0 && MouthShapes.IsValidIndex(OwnI) && MouthShapes[OwnI] >= 0 && MouthTrunkT.IsValidIndex(OwnI);
				const FVector JoinS = JoinWind != 0.0 ? JoinShift(C) : FVector::ZeroVector;
				const FVector2D JoinV = JoinS.IsZero() ? FVector2D::ZeroVector : FlatDir((NextPoint(C) + JoinS).GetSafeNormal()) - Pr;
				const double JoinT = JoinSpan(C, JoinS);
				// Its course: the cubic through them, bent to its left by its bend (RiverPoint's, in the plane), and a stream
				// joining a greater river over to where it ends.
				const uint32 Bend = RiverBend(C);
				const double ChordLen = (Pr - Pc).Size();
				auto CourseAt = [&](double Tt)
				{
					FVector2D At = LandCatmull2(Pu, Pc, Pr, Prr, Tt) + JoinV * JoinRamp(Tt, JoinT);
					if (Bend == 0 || Tt <= 0.0 || Tt >= 1.0) { return At; }
					const FVector2D Way = (LandCatmull2(Pu, Pc, Pr, Prr, FMath::Min(Tt + 0.005, 1.0)) - LandCatmull2(Pu, Pc, Pr, Prr, FMath::Max(Tt - 0.005, 0.0))).GetSafeNormal();
					return At + FVector2D(-Way.Y, Way.X) * (BendOffset(Bend, Tt) * ChordLen);
				};
				// The nearest point of its course (eight straight pieces of the cubic, or where it bends or meets its delta 32,
				// finer about the nearest), the sample at the plane's origin; and
				// how far past either end of it it lies, along
				// it there (0 beside it). Where along it it lies, smoothly: the nearest point of a curve of straight pieces jumps
				// across the inside of a bend, and the level, flow and fall read there would step; so each piece about as near as
				// the nearest counts toward it (out to 0.15 of its distance and 20 m further than the nearest's), the nearest most.
				// And the way from it to the sample, as smoothly: each piece's way out to the sample by the same counts, so the
				// way eases round where the nearest piece jumps across a bend's inside (shortening there, as the two sides' ways
				// meet), rather than turning at once.
				// (And, past an end, its last piece's way there, and its curve's there, which the reach it meets there shares.)
				struct FNear { double T, Dist, Beyond; FVector2D P, Tan, Away, EndWay = FVector2D::ZeroVector, EndCurve = FVector2D::ZeroVector; bool bStart = false; };
				auto NearestOn = [&](int32 NSeg)
				{
					FNear Nr{ 0.0, 0.0, 0.0, Pc, Pr - Pc, FVector2D::ZeroVector };
					double BestD2 = TNumericLimits<double>::Max();
					double SegD2[32], SegT[32], BeyondStart = 0.0, BeyondEnd = 0.0;
					FVector2D SegQ[32];
					FVector2D Pts[33];
					for (int32 s = 0; s <= NSeg; ++s) { Pts[s] = CourseAt((double)s / NSeg); }
					FVector2D Prev = Pc;
					for (int32 s = 1; s <= NSeg; ++s)
					{
						const FVector2D Pt = Pts[s];
						const FVector2D Seg = Pt - Prev;
						const double L2 = FMath::Max(Seg.SizeSquared(), 1.0);
						if (s == 1) { BeyondStart = FVector2D::DotProduct(Prev, Seg) / FMath::Sqrt(L2); }
						if (s == NSeg) { BeyondEnd = -FVector2D::DotProduct(Pt, Seg) / FMath::Sqrt(L2); }
						const double Uu = FMath::Clamp(-FVector2D::DotProduct(Prev, Seg) / L2, 0.0, 1.0);
						const FVector2D Q = Prev + Seg * Uu;
						const double D2 = Q.SizeSquared();
						SegD2[s - 1] = D2;
						SegT[s - 1] = (s - 1 + Uu) / NSeg;
						SegQ[s - 1] = Q;
						if (D2 < BestD2) { BestD2 = D2; Nr.P = Q; Nr.Tan = Seg; }
						Prev = Pt;
					}
					Nr.Dist = FMath::Sqrt(BestD2);
					const double Tau = 0.15 * Nr.Dist + 2000.0, Inv = 0.5 / (Tau * (2.0 * Nr.Dist + Tau));
					double TW = 0.0, TT = 0.0;
					FVector2D TA = FVector2D::ZeroVector;
					for (int32 s = 0; s < NSeg; ++s)
					{
						const double Xs = (SegD2[s] - BestD2) * Inv;
						const double Ws = FMath::Square(FMath::Max(1.0 - Xs * Xs, 0.0));
						TW += Ws; TT += Ws * SegT[s];
						if (Ws > 0.0 && SegD2[s] > 1.0) { TA -= SegQ[s] * (Ws / FMath::Sqrt(SegD2[s])); }
					}
					Nr.T = TT / TW;
					Nr.Away = TA / TW;
					// (Finer about the nearest piece, where it bends or meets its delta: twelve pieces over the three about it,
					// on the course itself, so its channel lies on it on a tight bend and meets its delta's where that begins.)
					if (NSeg >= 32)
					{
						int32 Sb = 0;
						for (int32 s = 1; s < NSeg; ++s) { if (SegD2[s] < SegD2[Sb]) { Sb = s; } }
						const double Ta0 = FMath::Max((Sb - 1.0) / NSeg, 0.0), Tb0 = FMath::Min((Sb + 2.0) / NSeg, 1.0);
						FVector2D Pv = CourseAt(Ta0);
						for (int32 r = 1; r <= 12; ++r)
						{
							const FVector2D Pt = CourseAt(FMath::Lerp(Ta0, Tb0, r / 12.0));
							const FVector2D Seg = Pt - Pv;
							const double L2 = FMath::Max(Seg.SizeSquared(), 1.0);
							const FVector2D Q = Pv + Seg * FMath::Clamp(-FVector2D::DotProduct(Pv, Seg) / L2, 0.0, 1.0);
							if (Q.SizeSquared() < BestD2) { BestD2 = Q.SizeSquared(); Nr.P = Q; Nr.Tan = Seg; }
							Pv = Pt;
						}
						Nr.Dist = FMath::Sqrt(BestD2);
					}
					// (Past an end only where that end is the nearest point of the course, fading as another part of it comes as
					// near: a bent course's first or last piece may point round so that the line across it through its end
					// runs on through its own floodplain far from that end.)
					const double TauE = 0.15 * Nr.Dist + 2000.0;
					BeyondStart *= 1.0 - FMath::SmoothStep(0.0, TauE, Pts[0].Size() - Nr.Dist);
					BeyondEnd *= 1.0 - FMath::SmoothStep(0.0, TauE, Pts[NSeg].Size() - Nr.Dist);
					Nr.Beyond = FMath::Max3(0.0, BeyondStart, BeyondEnd);
					Nr.bStart = BeyondStart > BeyondEnd;
					Nr.EndWay = Nr.bStart ? Pts[1] - Pts[0] : Pts[NSeg] - Pts[NSeg - 1];
					Nr.EndCurve = Nr.bStart ? Pr - Pu : Prr - Pc;
					return Nr;
				};
				const FNear Near = NearestOn(CoursePieces(Bend, bOwnShape));
				const double Dist = Near.Dist, Beyond = Near.Beyond, T = Near.T;
				const FVector2D BestP = Near.P, BestTan = Near.Tan;
				const double Tl = FMath::Min(T, 1.0);
				// Its flow, width and depth there, on from this cell's to the next's along a main stem.
				const double Qm3 = FMath::Lerp(DischargeM3s(C), bStem ? DischargeM3s(R) : DischargeM3s(C), Tl);
				const double WdRiver = LandRiverWidthCm(Qm3), DpRiver = LandRiverDepthCm(Qm3);
				// Its estuary, where it has one (its mouth's reach, or the main stem's above it): how far up it from the coast,
				// and the funnel there: its width falling off from its mouth's to the river's own as the e-th power of that
				// over its length, out to three of them; a third deeper at its mouth; its water down to the sea's over the
				// funnel's wider part; and no meanders in it.
				double Wd = WdRiver, Dp = DpRiver;
				uint32 ERec = 0;
				const double Est = EstuaryAt(C, T, ChordLen, (WaterNear[C] & LandEstuaryBit) ? (FlatNext(R) - Flat(R)).Size() : 0.0, ERec);
				if (ERec != 0)
				{
					Wd = WdRiver + FMath::Max(((ERec >> 16) & 0x3FFF) * 1.0e3 - WdRiver, 0.0) * Est;
					Dp = DpRiver * (1.0 + 0.33 * Est);
				}
				if (bShelf)
				{
					const FVector2D Axis = BestTan.GetSafeNormal();
					const double PlumeRun = Near.bStart ? 0. : Beyond;
					const double Drift = FMath::Min(PlumeRun * 0.30, Wd * 0.74);
					const double Cross = FMath::Abs(BestP.X * Axis.Y - BestP.Y * Axis.X + ((C & 1) ? Drift : -Drift));
					const double Flood = SlonkMargins::Mouth(Cross, Wd * 1.52 + 0.36 * PlumeRun, -G, Est)
						* (1. - FMath::SmoothStep(Wd, 4. * Wd, Beyond)) * (1.0 - FMath::SmoothStep(5.e4, 2.e5, Asked));
					if (Flood > 0.)
					{
						W.EstShelter = FMath::Max(W.EstShelter, static_cast<float>(Flood));
						W.EstSalt = FMath::Max(W.EstSalt, static_cast<float>(0.83 * Flood));
						G = FMath::Min(G, -Dp * Flood * (1. - FMath::SmoothStep(0., 1.5 * Wd, PlumeRun)));
					}
					continue;
				}
				// (Where it begins, out of land no river or lake comes down to it from: narrowing to a tenth of its width up the
				// first two fifths of its reach, so it comes out of the land as headwaters do rather than at its full width at
				// once; its valley as it would be.)
				const double WdFull = Wd;
				if ((Up < 0 || !(WaterNear[Up] & (LandRiverBit | LandLakeBit))) && !(WaterNear[C] & LandLakeBit))
				{
					const double Taper = FMath::Lerp(0.1, 1.0, FMath::SmoothStep(0.0, 0.4, T));
					Wd *= Taper;
					Dp *= FMath::Sqrt(Taper);
				}
				// (Its rock's hardness and how high it runs over its base level: its reach's, toward the next river reach's, so
				// its floor and walls do not step where it passes from one cell's to the next.)
				const float HardHere = RiverHardness(C, Tl);
				const double RiseHere = RiverRiseCm(C, Tl);
				// Its meanders, where it runs flat: a wander about its curve of up to two widths and two fifths, eleven widths
				// long, on a longer swing of up to three widths, forty widths long (the noise rarely past seven tenths of its
				// range: some four widths at the most, well inside its floodplain, eight widths and 200 m to either side). As
				// much less as its rock and its youth leave it less of a floodplain (SlonkLand::PlainShare): a river held between
				// hard walls, or still cutting down, winds no wider than its floor.
				const double Fall = FMath::Lerp(FallOf(C, R), bStem ? FallOf(R, RR) : FallOf(C, R), Tl);
				const double Flatness = SlonkLand::MeanderFlatness(Fall, HardHere, RiseHere);
				// (Where its shape's channel takes it on: coming straight to there over its last ten widths, and ending there.)
				const double Ts = bOwnShape ? MouthTrunkT[OwnI] : 2.0;
				const double EndFade = bOwnShape ? SlonkLand::MouthEndFade(Ts, WdRiver, ChordLen, Tl) : 1.0;
				// (A stream running into another, not on as its main stem, comes straight to it over its last ten widths, so it
				// meets the river it joins where its course ends, at that river's channel (JoinShift); and no river winds within a twentieth of its reach of a fall,
				// fading in to three twentieths, so the fall's slot and the valley beside it lie along its course.)
				const double ReachHere = FMath::Max(ChordLen, 1.0);
				const double JoinFade = bStem || RR < 0 ? 1.0 : 1.0 - FMath::SmoothStep(1.0 - FMath::Clamp(10.0 * WdRiver / ReachHere, 0.05, 0.4), 1.0, Tl);
				double NearFall = 1.0;
				if (const uint32 Fl0 = RiverFall(C)) { NearFall = FMath::SmoothStep(0.05, 0.15, FMath::Abs(Tl - (((Fl0 >> 8) & 7) + (Fl0 & 0xFF) / 256.0) / 8.0)); }
				const double InFunnel = SlonkLand::InFunnelFade(Est);
				const double Share = Flatness * EndFade * JoinFade * NearFall * InFunnel;
				const double Wander = 2.4 * WdRiver * Share, Swing = 3.0 * WdRiver * Share;
				if (Dist > EndCm + Wander + Swing + 1.5 * Wd) { continue; }
				auto MeanderOf = [&](const FVector2D& OnP)
				{
					return SlonkLand::RiverMeanderCm((Dir + (E1 * OnP.X + E2 * OnP.Y) / RadiusCm).GetSafeNormal(), RadiusCm, WdRiver, Share);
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
				double OverHi = 0.0, UnderLo = 0.0, PoolR = 1.0e9, PoolRp = 0.0, PoolDeep = 0.0;
				if (const uint32 Fl = RecFall)
				{
					const double ReachC = RecReach, HalfT = RecHalfT;
					const double Tf = (((Fl >> 8) & 7) + (Fl & 0xFF) / 256.0) / 8.0, Hw = 2.0 * HalfT;
					const double Above = RecordLevel(Record, Surface[C], Surface[R], Tf - Hw, Fl, HalfT, ReachC);
					const double Below = RecordLevel(Record, Surface[C], Surface[R], Tf + Hw, Fl, HalfT, ReachC);
					const double S = FMath::Max(2.0 * LandFloodplainCm(LandRiverWidthCm(DischargeM3s(C))), 5.0 * (Above - Below));
					const FVector2D FallP = CourseAt(Tf);
					const FVector2D FallWay = (CourseAt(FMath::Min(Tf + 1.0e-3, 1.0)) - CourseAt(FMath::Max(Tf - 1.0e-3, 0.0))).GetSafeNormal();
					const double Along = FVector2D::DotProduct(-FallP, FallWay);
					OverHi = FMath::Max(Above - Level, 0.0) * (1.0 - FMath::SmoothStep(0.0, S, Along));
					UnderLo = FMath::Max(Level - Below, 0.0) * (1.0 - FMath::SmoothStep(0.0, S, -Along));
					// (At its foot, where it falls 10 m and more (rapids dig none), the pool its water has dug where it plunges:
					// round, as wide as its channel and as much again as two fifths of its height, 10 to 60 m to a side, and
					// deeper than its channel by half its height, 3 to 30 m; from the foot on down, about its channel where it
					// winds; its water the river's own below the fall.)
					const double Hf = Above - Below;
					if (bFallPools && Hf >= 1000.0)
					{
						const double Rp = 0.5 * Wd + FMath::Clamp(0.4 * Hf, 1000.0, 6000.0);
						const FVector2D Left(-FallWay.Y, FallWay.X);
						PoolRp = Rp;
						PoolDeep = FMath::Clamp(0.5 * Hf, 300.0, 3000.0);
						PoolR = (FallP + FallWay * Rp + Left * MeanderOf(FallP)).Size() / Rp;
					}
				}
				const bool bMouth = RR < 0 && Surface[R] <= 0.f;
				// (The reach into a mouth's cell: its banks fall as the mouth's do over its last two fifths, so its floodplain
				// meets the mouth's where they join, rather than standing over it and stopping there in a step across the
				// plain.)
				const bool bIntoMouth = !bMouth && RR >= 0 && DownOf(RR) < 0 && Surface[RR] <= 0.f;
				const double CoastW = bMouth ? 1.0 : bIntoMouth ? FMath::SmoothStep(0.6, 1.0, Tl) : 0.0;
				// (The land about its mouth as a delta has built it.)
				const double Coast = FMath::Max(GroundCm + FanRaise, 0.0);
				if (bMouth) { Level = FMath::Min(Level, Coast); }
				// (In its estuary's funnel, its water down to the sea's as it widens.)
				if (Est > 0.0) { Level *= 1.0 - FMath::SmoothStep(0.15, 0.6, Est); }
				// (Past its delta's apex, across the plain its sediment built, no higher than the plain less its banks.)
				// (Read on its course, by the share of it built there: none off what the delta built.)
				if (FanK >= 0 && Fans[FanK].bBuilt)
				{
					double LwCourse = 1.0e9;
					const double Gate = FanPlainAt(Fans[FanK], BestP, LwCourse);
					if (Gate > 0.0) { Level = FMath::Lerp(Level, FMath::Min(Level, LwCourse), FMath::SmoothStep(Fans[FanK].Ta, Fans[FanK].Ta + 0.02, T) * Gate); }
				}
				const double SignedAcross = (Side >= 0.0 ? Dist : -Dist) - Meander;
				// (How far from its channel: beside its course, from where its channel winds there; past either end of its course,
				// from where its channel ends, the course's end wound off as its channel is there. Not from that end less the
				// winding, which would draw its channel on round the end in a ring as far out as it winds. But round the outside of
				// a turn, as far as its curve's own way through the cell's middle, off which its last straight piece lies: the
				// reach it meets there comes round to the same, so the river runs on unbroken between them.)
				const double Lat = (Side >= 0.0 ? 1.0 : -1.0) * FMath::Sqrt(FMath::Max(Dist * Dist - Beyond * Beyond, 0.0));
				const double Turn = Beyond > 0.0 ? FMath::Atan2(Near.EndWay.X * Near.EndCurve.Y - Near.EndWay.Y * Near.EndCurve.X, FVector2D::DotProduct(Near.EndWay, Near.EndCurve)) : 0.0;
				const double ChanAcross = SlonkLand::ChannelAcrossCm(Beyond, Lat, Meander, Near.bStart ? Turn : -Turn);
				// (Past where its shape's first channel takes it on, its own channel ends; its valley runs on as it would.)
				Reaches[NumReaches++] = { ChanAcross, Dist, Level, Wd, Dp,
					1.0 - FMath::SmoothStep(LandValleyFull * ValleyCm, LandValleyEnd * ValleyCm, Dist), CoastW > 0.0 ? Coast : -1.0,
					bHasRecord ? RecordFillSlope(Record) : LandValleySlope, Beyond, Level + OverHi, Level - UnderLo, Ts < 1.0 ? 1.0 - FMath::SmoothStep(Ts, Ts + 0.004, T) : 1.0, false,
					LandValleyFloorCm(WdRiver, Fall, HardHere, RiseHere) + 0.6 * (WdFull - WdRiver), CoastW };
				Reaches[NumReaches - 1].Drawn = 1.0 - FMath::SmoothStep(LandValleyFull * SizedCellCm, LandValleyEnd * SizedCellCm, Dist);
				Reaches[NumReaches - 1].Signed = SignedAcross;
				Reaches[NumReaches - 1].Stem = RiverStem(C);
				Reaches[NumReaches - 1].Away = Near.Away;
				Reaches[NumReaches - 1].Gentle = 1.0 - FMath::SmoothStep(2.0e-4, 2.0e-3, Fall);
				Reaches[NumReaches - 1].Est = Est;
				Reaches[NumReaches - 1].Bend = Meander / FMath::Max(WdRiver, 1.);
				Reaches[NumReaches - 1].PoolR = PoolR; Reaches[NumReaches - 1].PoolRp = PoolRp; Reaches[NumReaches - 1].PoolDeep = PoolDeep;
				Reaches[NumReaches - 1].bTrib = RR >= 0 && UpOf(R) != C && (WaterNear[R] & LandRiverBit) && Lake[R] < 100.f;
				// (In a gorge its walls follow its channel's winding, as a river cut down through the land carries its meanders
				// down with it; not within ten widths of either end, where the reach it meets there and the streams joining it (at
				// its channel, JoinShift) come in, so each meets its floor.)
				{
					const double Tn = FMath::Clamp(10.0 * WdRiver / ReachHere, 0.05, 0.4);
					Reaches[NumReaches - 1].Wind = FMath::Abs(Meander);
					Reaches[NumReaches - 1].WdRiver = WdRiver;
					Reaches[NumReaches - 1].Follow = FMath::SmoothStep(0.0, Tn, Tl) * FMath::SmoothStep(0.0, Tn, 1.0 - Tl);
					// (How far the land beside it stands over it: its reach's, toward the next river reach's, so it does not step
					// where it passes from one cell's to the next.)
					Reaches[NumReaches - 1].Hard = HardHere;
					Reaches[NumReaches - 1].GorgeLeft = RiverGorgeOverCm(C, Tl, true);
					Reaches[NumReaches - 1].GorgeRight = RiverGorgeOverCm(C, Tl, false);
				}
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
		// Each delta's channels: its river's own run on from its course's end, and the arms parting from it (each a smooth
		// curve through its points), each a river of its own here, with its valley: its water's level along it (falling from
		// where it parts), its width and depth; on its delta's plain its valley is held up to the plain (so only its channel
		// and its banks are cut), and across the land, where a river's course ends short of the sea, it cuts its valley down
		// to the sea as a river's does. (Passed over at once where it is far: its points' box in its own plane, out by its
		// floodplain and a kilometre.)
		for (int32 k = 0; !bShelf && k < NumFans && NumReaches < MaxReaches; ++k)
		{
			const FFan& Fn = Fans[k];
			const uint8* Q = Fn.Ch;
			const uint8* Extra = Fn.Fd + 4 + 2 * Fn.Fd[2] * Fn.Fd[3];
			for (int32 c = 0; c < Fn.NumCh + Extra[0] && NumReaches < MaxReaches; ++c)
			{
				if (c == Fn.NumCh) { Q = Extra + 1; }
				const bool bOutletArm = c >= Fn.NumCh;
				const int32 Np = FMath::Min((int32)Q[0], LandMaxPoints);
				const double W0 = LandGet16(Q + 2) * 10.0, W1 = LandGet16(Q + 4) * 10.0, De = LandGet16(Q + 6);
				const bool bTrunk = (Q[1] & 1) != 0;
				const uint8* Pts = Q + LandChannelHead;
				Q += LandChannelHead + Q[0] * LandPointBytes;
				// An unresolved arm can take the nearest-stem slot away from
				// the trunk, leaving only isolated wet vertices to draw it.
				const double ArmDetail = bOutletArm ? SlonkMargins::ArmDetail(Asked, W0) : 1.;
				const double Coverage = bOutletArm ? SlonkMargins::OutletCoverage(Asked, W0) : 1.;
				if (Coverage <= 0.) { continue; }
				auto LocalOf = [&](int32 q) { return FVector2D((int16)LandGet16(Pts + q * LandPointBytes), (int16)LandGet16(Pts + q * LandPointBytes + 2)) * (Fn.H / 256.0); };
				FVector2D Lo(1.0e30, 1.0e30), Hi(-1.0e30, -1.0e30);
				for (int32 q = 1; q < Np; ++q) { const FVector2D L = LocalOf(q); Lo = FVector2D(FMath::Min(Lo.X, L.X), FMath::Min(Lo.Y, L.Y)); Hi = FVector2D(FMath::Max(Hi.X, L.X), FMath::Max(Hi.Y, L.Y)); }
				const double Margin = LandFloodplainCm(FMath::Max(W0, W1)) + 1.0e5 + 0.2 * Fn.H;
				if (Fn.Lp.X < Lo.X - Margin || Fn.Lp.X > Hi.X + Margin || Fn.Lp.Y < Lo.Y - Margin || Fn.Lp.Y > Hi.Y + Margin) { continue; }
				FVector2D Pf[LandMaxPoints];
				double Lv[LandMaxPoints];
				for (int32 q = 0; q < Np; ++q)
				{
					const FVector2D L = LocalOf(q);
					Pf[q] = FlatDir((Fn.O3 + (Fn.Ex3 * L.X + Fn.Ey3 * L.Y) / RadiusCm).GetSafeNormal());
					Lv[q] = LandGet16(Pts + q * LandPointBytes + 4);
				}
				// (The nearest point of its curve, three straight pieces to each span between its points: how far, how far
				// along, its water's level there, and how far past either end it lies.)
				double BestD2 = TNumericLimits<double>::Max(), BestS = 0.0, BestLv = 0.0, Acc = 0.0, BeyondStart = 0.0, BeyondEnd = 0.0;
				FVector2D Prev = Pf[1], BestQ = Pf[1], BestSeg(1.0, 0.0);
				for (int32 q = 1; q < Np - 1; ++q)
				{
					const FVector2D A = Pf[q - 1], B = Pf[q], Cc = Pf[q + 1], Dd = q + 2 < Np ? Pf[q + 2] : Pf[q + 1] * 2.0 - Pf[q];
					for (int32 s = 1; s <= 3; ++s)
					{
						const FVector2D Pt = LandCatmull2(A, B, Cc, Dd, s / 3.0);
						const FVector2D Seg = Pt - Prev;
						const double L2 = FMath::Max(Seg.SizeSquared(), 1.0), Len = FMath::Sqrt(L2);
						if (q == 1 && s == 1) { BeyondStart = FVector2D::DotProduct(Prev, Seg) / Len; }
						if (q == Np - 2 && s == 3) { BeyondEnd = -FVector2D::DotProduct(Pt, Seg) / Len; }
						const double Us = FMath::Clamp(-FVector2D::DotProduct(Prev, Seg) / L2, 0.0, 1.0);
						const double D2 = (Prev + Seg * Us).SizeSquared();
						if (D2 < BestD2) { BestD2 = D2; BestS = Acc + Us * Len; BestLv = FMath::Lerp(Lv[q], Lv[q + 1], (s - 1 + Us) / 3.0); BestQ = Prev + Seg * Us; BestSeg = Seg; }
						Acc += Len;
						Prev = Pt;
					}
				}
				if (BestD2 == TNumericLimits<double>::Max()) { continue; }
				const double Dist = FMath::Sqrt(BestD2);
				// (Past an end only where that end is the nearest point of its curve, as for a river's course.)
				const double TauE = 0.15 * Dist + 2000.0;
				const double Beyond = FMath::Max3(0.0, BeyondStart * (1.0 - FMath::SmoothStep(0.0, TauE, Pf[1].Size() - Dist)), BeyondEnd * (1.0 - FMath::SmoothStep(0.0, TauE, Pf[Np - 1].Size() - Dist)));
				const double Fraction = FMath::Clamp(BestS / FMath::Max(Acc, 1.0), 0.0, 1.0);
				// A narrow throat, then a flared outlet as the levees subside.
				const double We = FMath::Lerp(W0, W1, Fraction) * (1.0 + (Fn.bBuilt ? 0.77 * FMath::SmoothStep(0.43, 0.94, Fraction) : 0.0));
				// (Its water no higher than the land about it: down to the sea's where its land comes down to the sea.)
				BestLv = FMath::Min(BestLv, FMath::Max(GroundCm + FanRaise, 0.0));
				// (Its valley filling the land no more than 2 m under its water: the land its level was read from is coarser. An
				// arm's valley cuts its delta's plain, not the hills beside it: it gives out where the land stands 3 to 10 m over
				// the plain. Its river's own, where it runs on across the land to the sea, cuts its way there, but no hill 30 to
				// 60 m over its water: its way was found over no ridge so high, so the land so high is beside it.)
				// Near a shared shoreline use the higher deposited surface for
				// an outlet. Its own fan may already be below the sea here.
				double PlainTop = Fn.Target > -1.0e29 ? Fn.Target : Fn.ApexH;
				if (bOutletArm)
				{
					for (int32 FanIndex = 0; FanIndex < NumFans; ++FanIndex)
					{
						if (Fans[FanIndex].Share > 0.) { PlainTop = FMath::Max(PlainTop, Fans[FanIndex].Target); }
					}
				}
				const double OverPlain = bTrunk ? 0.0 : G - FMath::Max(PlainTop, 50.0);
				const double FanWeight = (bOutletArm ? Fn.Lod : 1.) * (1.0 - FMath::SmoothStep(300.0, 1000.0, OverPlain)) * (1.0 - FMath::SmoothStep(3000.0, 6000.0, G - BestLv));
				const double Keep = FanWeight * ArmDetail;
				const double ValleyCm = ValleyCellCm(Fn.C);
				Reaches[NumReaches++] = { Dist, Dist, BestLv, We, De, (1.0 - FMath::SmoothStep(LandValleyFull * ValleyCm, LandValleyEnd * ValleyCm, Dist)) * Keep,
					FMath::Max(GroundCm + FanRaise, 0.0), LandValleySlope, Beyond, BestLv, BestLv - 200.0, 1.0, true, LandFloodplainCm(We) };
				Reaches[NumReaches - 1].Drawn = (1.0 - FMath::SmoothStep(LandValleyFull * SizedCellCm, LandValleyEnd * SizedCellCm, Dist)) * FanWeight * Coverage;
				// (Which side of it, as for a river's course; its stem its own.)
				Reaches[NumReaches - 1].Signed = BestSeg.X * -BestQ.Y - BestSeg.Y * -BestQ.X >= 0.0 ? Dist : -Dist;
				Reaches[NumReaches - 1].Stem = (uint16)FMath::Max<uint32>((((uint32)Fn.C * 31u + (uint32)c + 7u) * 2654435761u) >> 16, 1u);
				FReach& Course = Reaches[NumReaches - 1];
				if (Fn.bBuilt && Beyond <= 0. && Dist < 5. * We)
				{
					const double Shift = SlonkMargins::MigrationCm(BestS, Acc, We, Course.Stem, bOutletArm)
						* (1. - FMath::SmoothStep(2. * We, 5. * We, Dist));
					Course.Signed -= Shift;
					Course.Across = FMath::Abs(Course.Signed);
					Course.Bend = Shift / FMath::Max(0.28 * We, 1.);
				}
				// Cut a second thread around a bar only on a long, built fan.
				// Share the parent water level and keep the cached outlet intact.
				if (Fn.NumCh + Extra[0] == 1 && Fn.bBuilt && Acc > 22. * We && Beyond < 1. && NumReaches < MaxReaches && Dist < 5. * We)
				{
					const FReach& Main = Reaches[NumReaches - 1];
					const double Sign = (Main.Stem & 1) ? -1. : 1.;
					const double Offset = SlonkMargins::BraidOffset(Fraction, Acc, We);
					const double Open = FMath::SmoothStep(0.12, 0.5, Offset / FMath::Max(We, 1.)) * Fn.Share
						* SlonkMargins::ArmDetail(Asked, We * 0.58);
					if (Open > 0.)
					{
						FReach& Arm = Reaches[NumReaches++];
						Arm = Main;
						Arm.Signed -= Sign * Offset;
						Arm.Off = Arm.Across = FMath::Abs(Arm.Signed);
						Arm.Wd *= 0.58;
						Arm.Dp *= 0.63;
						Arm.Stem = static_cast<uint16>((Main.Stem ^ 0x4000u) | 1u);
						Arm.ChanFade *= Open;
						Arm.Fade *= Open * (1. - FMath::SmoothStep(We, 1.4 * We, Arm.Across));
					}
				}
			}
		}
		const double G0 = G;
		double Pull = 0.0, PullWt = 0.0, RiverBest = TNumericLimits<double>::Max(), WallRise = 0.0, EdgeBest = (double)W.EdgeCm;
		FVector2D WallAway = FVector2D::ZeroVector;
		// (The streams joining greater rivers here: each one's valley cut, its walls' rise and their way up.)
		double TribCuts[MaxReaches], TribRises[MaxReaches]; FVector2D TribAways[MaxReaches]; int32 NumTrib = 0;
		// (The rivers within some hundreds of metres past their floodplains: their levels, and how near.)
		double NearLevel[MaxReaches], NearBy[MaxReaches]; int32 NumNear = 0;
		const double FloorWander = SlonkLand::FloorWander(Dir, RadiusCm);
		for (int32 r = 0; r < NumReaches; ++r)
		{
			const FReach& Rc = Reaches[r];
			SlonkMargins::FBank Profile;
			double BarCrest = 0.77, BarHeight = 1.;
			// Keep the original hydraulic width for gorge walls, falls and
			// overbank grades. Bank texture varies at 110 m scale, so it
			// cannot control the whole cross section of a very wide river.
			double BaseWidth = Rc.Wd;
			if (Rc.Est > 0. && Rc.Across < 3. * Rc.Wd)
			{
				// Shifting shoals on opposite banks break up the straight tidal funnel.
				const double Tide = FMath::SmoothStep(0.3, 0.99, Rc.Est);
				const double Shoal = SlonkTerrain::Noise3(Dir * (RadiusCm / 2.7e4) + FVector(1.3, 6.4, 8.6));
				const double Edge = 1. - FMath::SmoothStep(1.4 * Rc.Wd, 3. * Rc.Wd, Rc.Across);
				BaseWidth *= 1. + Edge * Tide * (0.6 + 0.54 * Shoal * (1. - FMath::SmoothStep(8.e3, 4.e4, Asked)));
			}
			if (Rc.Across < 3. * BaseWidth && BaseWidth > 600. && Rc.PoolRp <= 0. && Lakeward < 1.)
			{
				// Sample in physical planet coordinates so adjacent reaches
				// and cube faces see the same bank deposits.
				const double Weight = FMath::SmoothStep(600., 2400., BaseWidth) * (1. - Lakeward)
					* (1. - FMath::SmoothStep(11000., 24000., BaseWidth))
					* (1. - FMath::SmoothStep(0., 100., Rc.LevelHi - Rc.Level))
					* (1. - FMath::SmoothStep(BaseWidth, 3. * BaseWidth, Rc.Across))
					* (1. - FMath::SmoothStep(0.65, 1.85, Asked / BaseWidth)) * (0.25 + 0.75 * Rc.Gentle);
				if (Weight > 0.)
				{
					const double Drift = SlonkTerrain::Noise3(Dir * (RadiusCm / 4.1e4) + FVector(3.5, 2.7, 7.2));
					const double Gravel = SlonkTerrain::Noise3(Dir * (RadiusCm / 1.1e4) + FVector(7.4, 2.6, 3.1));
					Profile = SlonkMargins::Bank(Rc.Signed, BaseWidth, Rc.Bend + 2.2 * Drift, 1.9 * Drift + Gravel, Weight);
					BarCrest += 0.18 * FMath::Clamp(Gravel + Drift, -1., 1.);
					BarHeight = FMath::SmoothStep(-0.46, 0.31, Gravel + 0.37 * Drift);
				}
			}
			const double ChannelWidth = BaseWidth * Profile.Width;
			// (Its flat floor: eight widths and 200 m to a side where it runs gently, narrowing as it steepens, an estuary's out
			// past its funnel; its edge wandering in and out by up to a sixth or so, slowly over kilometres and less over
			// hundreds of metres, so it does not run as straight as its course.)
			// (In a gorge, where the land beside stands well over its water, narrower and its walls steeper: its floor about its
			// channel where its walls follow its winding, and about its course, holding its channel, where they do not; out
			// of one, as it was. By how far the land on this side of its reach stands over it as a whole (RiverGorges), not the
			// land at the sample: so a knoll on its floor does not narrow the floor about itself and stand as a mesa. Its
			// sides apart, as a river hugs a bluff on the one and runs by its floodplain on the other.)
			// (Past either end of its course, the two sides' by how far to either side of its line run on it lies, so that line
			// is no edge between them; and sized by the river's own width, as the carve sizes it, not its channel's narrowing
			// where it begins, though never narrower than an estuary's funnel.)
			double Plain = Rc.PlainCm * FloorWander, Slope = LandValleySlope;
			const double Lean = SlonkLand::GorgeLean(Rc.Signed, Rc.Off, Rc.Beyond);
			const double Gz = Rc.Hard >= 0.f && bGorges ? SlonkLand::GorgeShape(Plain, FMath::Max(Rc.Wd, Rc.WdRiver), FMath::Lerp(Rc.GorgeRight, Rc.GorgeLeft, Lean), Rc.Hard, Plain, Slope, (1.0 - Rc.Follow) * Rc.Wind) : 0.0;
			const double Off = FMath::Lerp(Rc.Off, Rc.Across, Rc.Follow * Gz);
			// (At a mouth its banks fall to nothing where the land about it falls to the sea, and so over the end of the reach into
			// it; at a lake, as it nears the lake.)
			const double Bank = (0.3 * Rc.Dp + 30.0) * (Rc.Coast >= 0.0 ? FMath::Lerp(1.0, FMath::SmoothStep(0.0, 4.0 * (0.3 * Rc.Dp + 30.0), Rc.Coast), Rc.CoastW) : 1.0) * (1.0 - Lakeward);
			// (On a delta's plain, no river's floodplain lower than the plain, or than its front where it falls into the sea:
			// each valley there cuts only its channel into it, rising from the channel's edge to the plain as its banks would,
			// by each delta's own share there.)
			const double BankStart = 0.5 * ChannelWidth;
			const double BankEnd = BankStart + 20.0 * FMath::Min(Profile.Run, 1.) * FMath::Max(Bank, 1.);
			const double BankRise = FMath::SmoothStep(BankStart, BankEnd, Rc.Across);
			// A shallow inside shelf grades into a raised point bar. Leave
			// the thalweg and the outer bank at their hydraulic levels.
			const double BarRun = Rc.Across / FMath::Max(ChannelWidth, 1.);
			const double DepositCm = Profile.Bar * BarHeight * FMath::Min(0.65 * Bank, 148.)
				* FMath::SmoothStep(0.5, BarCrest, BarRun) * (1. - FMath::SmoothStep(BarCrest, BarCrest + 0.86, BarRun));
			const double Floor0 = Rc.Level + Bank * FMath::Lerp(BankRise, BankRise * BankRise, Profile.Bar) + DepositCm;
			double Floor = Floor0;
			for (int32 k = 0; k < NumFans; ++k)
			{
				const double Up = FMath::Max(Fans[k].Target - Rc.Level, 0.0);
				const double Hold = Rc.Level + Up * FMath::SmoothStep(BankStart, BankStart + 20.0 * FMath::Max(Up, 100.0), Rc.Across);
				Floor = FMath::Max(Floor, FMath::Lerp(Floor0, FMath::Max(Floor0, Hold), Fans[k].Share));
			}
			// (Beside a fall, out past its channel: cut down to the floor above it and filled up to the one below it.)
			const double PastChannel = FMath::SmoothStep(Rc.Wd, 3.0 * Rc.Wd, Rc.Across);
			// (No valley here fills ground under the sea: none is read where the ground, raised by any delta, lies under it.)
			const double FloorHi = Floor + (Rc.LevelHi - Rc.Level) * PastChannel;
			const double FloorLo = Floor - (Rc.Level - Rc.LevelLo) * PastChannel;
			// (A gentle fill's side is its own reach's: it falls gently out across its course, and past either end of the
			// course at the valley's own slope, so it does not spread over the next reach's valley.)
			const double Perp = FMath::Sqrt(FMath::Max(Rc.Off * Rc.Off - Rc.Beyond * Rc.Beyond, 0.0));
			// (Its walls rise from its floor rounded over a fifth of its width to either side of its edge, 15 to 300 m, not
			// from a hard edge; a gorge's steeper walls over as much further as they are steeper, so its slope turns no faster.)
			const double Foot = FMath::Clamp(0.2 * Plain, 1500.0 * Slope / LandValleySlope, 3.0e4);
			const double Rise = Slope * LandHinge(Off - Plain, Foot);
			const double RiseF = Rc.FillS * LandHinge(Perp - Plain, Foot) + LandValleySlope * Rc.Beyond;
			const double K = FMath::Min(0.2 * Plain, 0.5 * Rise), KF = FMath::Min(0.2 * Plain, 0.5 * RiseF);
			// (Inside a lake its valley only cuts: it fills nothing, which would raise the lake's bed over its water. Where the land falls to the sea, a fill fades over half its own height above it: the river's
			// valley stops at the sea, and a floodplain held up to its edge would stand there as a cliff.)
			const double Cut = LandSoftMin(G0, FloorHi + Rise, K);
			const double Filled = -LandSoftMin(-Cut, -(FloorLo - RiseF), KF);
			// (Only a fill's sides past its floodplain fade so, as the sea's cells come to share the place with the land's,
			// over a few kilometres to the coast: under its channel and its floodplain it stands, or its water would stand
			// over the faded ground.)
			const double Coast = FMath::Lerp(1.0, 1.0 - FMath::SmoothStep(0.2, 0.5, SeaShare), FMath::SmoothStep(Plain, 2.0 * Plain, Off));
			const double Held = FMath::Lerp(Cut + (Filled - Cut) * Coast, Cut, InLake);
			// (A valley as wide as it reaches here: its floodplain and its sides out to the land about it.)
			const double Reach = Plain + (G0 > FloorHi ? (G0 - FloorHi) / Slope : FMath::Max(FloorLo - G0, 0.0) / Rc.FillS);
			const double Wt = (1.0 - FMath::SmoothStep(2.0 * Reach, 4.0 * Reach, Asked)) * Rc.Fade;
			const double Change = (Held - G0) * Wt;
			// (A stream's valley where it joins a greater river: as deep as its own, where the greater one's side stands over it.)
			if (Rc.bTrib && Change < 0.0) { TribCuts[NumTrib] = G0 + Change; TribRises[NumTrib] = Rise; TribAways[NumTrib] = Rc.Away; ++NumTrib; }
			// (How near, in its own floodplain's widths: inside its floodplain a river's valley is all but its alone.)
			const double Near = Off / Plain;
			// (Beside a fall, land its valley leaves as it is still has its say, as much as the river's own floor would have
			// changed it: or a valley further off would have its way there.)
			double Keep = 0.0;
			if (FloorHi != Floor || FloorLo != Floor)
			{
				const double CutP = LandSoftMin(G0, Floor + Rise, K);
				const double FilledP = -LandSoftMin(-CutP, -(Floor - RiseF), KF);
				Keep = FMath::Abs(FMath::Lerp(CutP + (FilledP - CutP) * Coast, CutP, InLake) - G0) * Wt;
			}
			// (On ground laid to it already, as much as if it moved it 100 m, out to where its floodplain's say ends.)
			if (Settled > 0.0) { Keep = FMath::Max(Keep, 1.0e4 * Settled * (1.0 - FMath::SmoothStep(1.0, 2.0, Near)) * Wt); }
			const double Say = FMath::Max(FMath::Abs(Change), Keep) / (0.01 + Near * Near * Near * Near);
			Pull += Change * Say; PullWt += Say;
			WallRise += Rise * Say; WallAway += Rc.Away * Say;
			const double OnPlain = (1.0 - FMath::SmoothStep(Plain, 2.0 * Plain, Off)) * Wt * (1.0 - InLake);
			Valley = FMath::Max(Valley, OnPlain);
			if (bSeenFar)
			{
				const double Over = FMath::Max(Plain, 0.6 * LevelAsk);
				PlainSeen = FMath::Max(PlainSeen, Plain / Over * (1.0 - FMath::SmoothStep(Over, 2.0 * Over, Off)) * Rc.Fade * (1.0 - InLake));
			}
			ShoreLevel += Rc.Level * OnPlain; ShoreWt += OnPlain;
			if (const double By = (1.0 - FMath::SmoothStep(Plain + 2.5e4, Plain + 6.0e4, Off)) * Wt * (1.0 - InLake); By > 0.0) { NearLevel[NumNear] = Rc.Level; NearBy[NumNear++] = By; }
			// Its channel, cut into the floor: a parabola to its depth across its width, its water at its level. Not cut
			// where the sample is coarser than the river.
			const double LodChannel = (1.0 - FMath::SmoothStep(BaseWidth, 2.0 * BaseWidth, Asked)) * Rc.Fade * Rc.ChanFade;
			// (Below a fall, its pool too: water out to its rim, dug deepest at its middle.)
			const double RatioCh = Rc.Across / (0.5 * ChannelWidth), Ratio = FMath::Min(RatioCh, Rc.PoolR);
			const double Deep = FMath::Max(Rc.Dp * (1.0 - FMath::Square(FMath::Min(RatioCh, 1.0))) * (1. - 0.78 * Profile.Bar * FMath::SmoothStep(0.15, 0.85, RatioCh)), (Rc.Dp + Rc.PoolDeep) * (1.0 - FMath::Square(FMath::Min(Rc.PoolR, 1.0))));
			// (Below a fall, where the land beside it is left standing at the level above (the scarp it falls over), its walls
			// down to its water no steeper than its rock stands, 1.5 rise a run for the softest to 4 for the hardest, from its
			// channel's banks or its pool's rim: the cliff it has cut back into wraps round its pool and the gorge below, not a
			// slot as deep as the fall with sheer sides. Not where the sample is coarser than the cut, as its channel is not.)
			if (const double Lift = Rc.LevelHi - Rc.Level; Lift > 100.0 && InLake < 0.5 && SlonkLand::GFallCliffs)
			{
				const double ToEdge = Rc.PoolRp > 0.0 ? FMath::Min(Rc.Across - 0.5 * Rc.Wd, (Rc.PoolR - 1.0) * Rc.PoolRp) : Rc.Across - 0.5 * Rc.Wd;
				const double Stand = FMath::Lerp(1.5, 4.0, FMath::Clamp(((Rc.Hard >= 0.f ? Rc.Hard : 0.5f) - 0.25) / 0.65, 0.0, 1.0));
				const double SlotW = FMath::Max(Rc.PoolRp, 0.5 * Rc.Wd) + Lift / Stand;
				const double LodSlot = (1.0 - FMath::SmoothStep(SlotW, 2.0 * SlotW, Asked)) * Rc.Fade;
				if (LodSlot > 0.0) { Bed = FMath::Min(Bed, Rc.Level + Stand * FMath::Max(ToEdge, 0.0) + (1.0 - LodSlot) * 1.0e6); }
			}
			// (Nor on a salt pan's crust: a river running out onto one gives out at its rim.)
			if (LodChannel > 0.0 && Ratio < 1.0 && InLake < 0.5 && PanCrust < 0.5)
			{
				// (A delta's channel, faded where it gives out, cuts as far toward its bed as it has faded, from the ground there:
				// not to its water, which would leave a dry slot.)
				if (Rc.bSoftCut) { Bed = FMath::Min(Bed, G0 - FMath::Max(G0 - (Rc.Level - Deep), 0.0) * LodChannel); }
				else { Bed = FMath::Min(Bed, Rc.Level - Deep * LodChannel); }
				W.River = FMath::Max(W.River, (float)((1.0 - Ratio) * LodChannel));
				// (Where channels overlap, their water's levels blend, by how near each one's middle it is: one channel alone
				// keeps its own, and a stream falling into a river ramps down to it rather than standing as a wall.)
				if (LodChannel > 0.5) { const double Wl = FMath::Square(1.0 - Ratio); LevelSum += Wl * Rc.Level; LevelWt += Wl; bChannel = true; }
			}
			// Its channel as what draws the land sees it, however coarse the sample: the nearest, in its half-widths, of those
			// near enough (within a sample and a half of its banks, so a triangle it crosses has it at every corner); none in a
			// lake, whose water is its own, nor where its channel gives out. Past either end of its course, how far from where
			// its channel ends there, unsigned (the side changes across the line its course would run on there, which would
			// draw the river on past its end), under a stem of its own (so a triangle there is drawn from whether its corners
			// are in the water); and the reach it runs on into, beside it there, counts before it.
			const bool bPast = Rc.Beyond > 1.0;
			// (In a fall's pool, as far in as it is from the pool's middle in its radii, where that is nearer.)
			double Sh = (bPast ? Rc.Across : Rc.Signed) / (0.5 * FMath::Max(ChannelWidth, 1.0));
			if (!bPast && Rc.PoolR < FMath::Abs(Sh)) { Sh = Sh >= 0.0 ? Rc.PoolR : -Rc.PoolR; }
			const double Rank = FMath::Abs(Sh) + (bPast ? 0.5 : 0.0);
			const double EdgeOff = Rc.PoolRp > 0.0 ? FMath::Min(Rc.Across - 0.5 * ChannelWidth, (Rc.PoolR - 1.0) * Rc.PoolRp) : Rc.Across - 0.5 * ChannelWidth;
			if (Rc.Drawn * Rc.ChanFade > 0.5 && InLake < 0.5 && PanCrust < 0.5 && EdgeOff < 1.5 * Asked + 2000.0 && Rank < RiverBest)
			{
				RiverBest = Rank;
				W.RiverS = (float)Sh;
				W.RiverStem = bPast ? (uint16)((Rc.Stem ^ 0x8000u) | 1u) : Rc.Stem;
			}
			// How far from its channel's edge, for what grows by the water: the nearest channel that is there (not given
			// out), its width and how gently it runs; past either end of its course, from where its channel ends there.
			if (Rc.Fade * Rc.ChanFade > 0.5)
			{
				const double Edge = FMath::Max(Rc.Across - 0.5 * ChannelWidth, 0.0);
				if (Edge < EdgeBest)
				{
					EdgeBest = Edge;
					W.EdgeCm = (float)Edge;
					W.EdgeWdCm = (float)ChannelWidth;
					W.EdgeGentle = (float)Rc.Gentle;
				}
			}
			// And by an estuary, how salt its water beside and how sheltered from the sea's waves: of the channels near enough,
			// the most, each its share of its estuary's funnel (1 at its mouth) as far out as its width (200 m to 2 km), easing
			// out by twice that, and as its valley fades; the shelter reaching on, whole until that easing is down to three tenths.
			// (The nearest channel's alone changed at a line where two were as near, a tributary's or the reach above's beside
			// the funnel's.)
			if (Rc.Est > 0.0)
			{
				const double Edge = FMath::Max(Rc.Across - 0.5 * ChannelWidth, 0.0), Dd = FMath::Clamp(ChannelWidth, 2.0e4, 2.0e5);
				const double ByIt = (1.0 - FMath::SmoothStep(Dd, 2.0 * Dd, Edge)) * FMath::SmoothStep(0.3, 0.7, Rc.Fade * Rc.ChanFade);
				W.EstSalt = FMath::Max(W.EstSalt, (float)(Rc.Est * ByIt));
				W.EstShelter = FMath::Max(W.EstShelter, (float)(FMath::SmoothStep(0.0, 0.2, Rc.Est) * FMath::SmoothStep(0.0, 0.3, ByIt)));
			}
		}
		if (PullWt > 0.0)
		{
			G = G0 + Pull / PullWt;
			double Rise = WallRise / PullWt;
			FVector2D A = WallAway * (LandValleySlope / PullWt);
			// (A stream joining a greater river keeps its own valley where it cuts deeper than the blend, which in a deep valley
			// gives its walls up to the greater river's side a few of the stream's floodplains out: a slot with walls as steep
			// as a cliff. Lowered toward it by how far under the blend it lies, eased in over 10 m so the ground's slope there
			// is always a share of the two walls' (never steeper than either, nor under the stream's own valley; where the
			// greater valley stands well over it, its own walls 5 m over its cut); and its walls' height and way up with it,
			// eased in over 100 m, so what wears them turns no faster than the ground does: the streams' within 10 m of the
			// deepest, by how near, so where two streams' valleys meet their ways up cancel as at any divide. Fading out over
			// the band where a lake's points begin, over the first 10 m where the valleys fill, and over the first 10 m of the
			// stream's own cut: at its valley's rim, or where its say fades, its cut comes to nothing, and the blend's fill
			// over it was lowered by a few decimetres up to there and not past it.)
			if (NumTrib > 0 && PullWt > 0.0)
			{
				constexpr double Ease = 1000.0, EaseWay = 1.0e4;
				double TribCut = TNumericLimits<double>::Max();
				for (int32 t = 0; t < NumTrib; ++t) { TribCut = FMath::Min(TribCut, TribCuts[t]); }
				const double Gate = (1.0 - FMath::SmoothStep(0.0, LakeEdge, LakeMask)) * (1.0 - FMath::SmoothStep(0.0, Ease, Pull / PullWt));
				if (TribCut < G && Gate > 0.0)
				{
					double Wsum = 0.0, TribRise = 0.0;
					FVector2D TribAway = FVector2D::ZeroVector;
					for (int32 t = 0; t < NumTrib; ++t)
					{
						const double Wt = FMath::Square(FMath::Max(1.0 - (TribCuts[t] - TribCut) / Ease, 0.0));
						Wsum += Wt; TribRise += Wt * TribRises[t]; TribAway += TribAways[t] * Wt;
					}
					TribRise /= Wsum; TribAway /= Wsum;
					const double Xe = (G - TribCut) / Ease;
					const double Lower = Xe >= 1.0 ? (G - TribCut) - 0.5 * Ease : Ease * Xe * Xe * Xe * (1.0 - 0.5 * Xe);
					const double Deep = FMath::SmoothStep(0.0, Ease, G0 - TribCut);
					const double Own = FMath::SmoothStep(0.0, EaseWay, G - TribCut) * Gate * Deep;
					G -= Lower * Gate * Deep;
					Rise = FMath::Lerp(Rise, TribRise, Own);
					A = FMath::Lerp(A, TribAway * LandValleySlope, Own);
				}
			}
			// (Its walls, where it cut the land, by the reaches' say as their heights: the less of how high over its floor
			// and how far under the land, eased, for what wears them (SlonkTerrain's gullies); the way up them out from the
			// rivers as long as their slope.)
			const double Cut = G0 - G;
			if (Cut > 0.0 && Rise > 0.0 && InLake < 1.0)
			{
				W.WallCm = (float)(Rise * Cut / (Rise + Cut) * (1.0 - InLake));
				W.WallAway = (FVector3f)(E1 * A.X + E2 * A.Y);
			}
		}
		if (LevelWt > 0.0) { RiverLevel = LevelSum / LevelWt; }
		for (int32 n = 0; n < NumNear; ++n)
		{
			const double Over = FMath::Min(G, Bed) - NearLevel[n];
			W.LowerCm = FMath::Min(W.LowerCm, 0.5 * FMath::Max3(Over, -Over - FLandWater::BelowCm, 0.0) + (1.0 - NearBy[n]) * FLandWater::FreeCm);
		}
	}
	if (Bed < TNumericLimits<double>::Max()) { G = FMath::Min(G, Bed); }
	W.GroundCm = G;
	// (A pan's crust where the ground lay at its level and lies there still, whole to a metre over it: a river's
	// floodplain coming out onto it stands over the level, and crusted as the ground under it was, it lay white a metre and
	// more over the pan; a river's channel cut down through ground over it is the river's.)
	W.Salt = (float)FMath::Max(PanOutline * (1.0 - FMath::SmoothStep(0.0, 300.0, FMath::Max(PanOver, G - LakeLevel - 100.0))), SaltRim);
	W.Banks = (float)Valley;
	W.BanksSeen = bSeenFar ? (float)PlainSeen : W.Banks;
	if (bChannel && G < RiverLevel) { W.bWater = true; W.LevelCm = RiverLevel; W.bRiverOnly = true; }
	// The lake over it all where the ground lies under its level.
	W.Lake = (float)LakeMask;
	W.bPan = LakeMask > 0.0 && PanW >= 0.5;
	// (Where a river comes into it, its water stands at the river's level, which comes down to the lake's as it nears it. But
	// none in its shallows (the land under it within 10 m of its level: pits by its shore) over a river's floodplain lower
	// than the lake: its water would run out into that river, past its lip, and stands only beyond the valley's wall.)
	const bool bUnderPlain = Valley > 0.5 && ShoreWt > 0.0 && ShoreLevel / ShoreWt < LakeLevel - 100.0 && GLake > LakeLevel - 1000.0;
	if (LakeMask > LakeEdge && G < LakeLevel && GLake < LakeLevel && PanW < 0.5 && !bUnderPlain) { W.LevelCm = W.bWater ? FMath::Max(W.LevelCm, LakeLevel) : LakeLevel; W.bWater = true; W.bRiverOnly = false; W.bLake = true; }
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
			W.ShoreW = (float)FMath::Max(FMath::Min(ShoreWt, 1.0), FMath::SmoothStep(0.0, LakeEdge, LakeMask));
		}
		else if (ShoreWt > 0.0) { W.ShoreCm = PlainLevel; W.ShoreW = (float)FMath::Min(ShoreWt, 1.0); }
	}
	return W;
}

void SlonkLand::CarveRivers(FLandModel& M, const FPlanetTerrainParams& P)
{
	M.RefitPasses = 0; M.RefitUnsettled = 0;
	M.RefitFallsDeepened = M.RefitFallsMoved = M.RefitFallsUnmoved = M.RefitFallsAsTheyWere = M.RefitFallsRampOver = 0;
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
	if (!M.HasWater() || M.NumRiverCells == 0 || P.bAirless || M.RiverBits.Num() == 0) { return; }
	const int32 N = M.N, NC = 6 * N * N;
	const double CellCm = M.RadiusCm * UE_DOUBLE_PI / (2.0 * N);
	constexpr double LakeEdge = FLandModel::LakeEdge;
	constexpr float NoLand = 1.0e30f;

	// The land as the wear left it, without its water (the field and the model's change alone: a model without WaterNear
	// is not read for water), as WaterAt's ground is at the full detail; the sea counts as its level.
	TSharedRef<FLandModel, ESPMode::ThreadSafe> Worn = MakeShared<FLandModel, ESPMode::ThreadSafe>();
	Worn->N = M.N; Worn->Delta = M.Delta; Worn->Rock = M.Rock; Worn->Mips = M.Mips; Worn->BedBits = M.BedBits; Worn->BedLevels = M.BedLevels; Worn->BedRank = M.BedRank;
	Worn->DeltaStep = M.DeltaStep; Worn->RadiusCm = M.RadiusCm; Worn->bAnyDelta = M.bAnyDelta;
	FPlanetTerrainParams Pd = P;
	Pd.Land = Worn;
	// (Without the small valleys and the ranges' gullies, which are let out about the rivers.)
	Pd.bSmallValleys = false;
	auto DryAt = [&Pd](const FVector& D) { return FMath::Max(SlonkTerrain::SampleStructureHeightCm(Pd, D, 0.0), 0.0); };
	// (The land by a lake as WaterAt draws it: under the lake's level, where its water may first stand, raised to just over
	// it (its rim), and less both ways. A river is not cut under a lake's level by land its rim stands over.)
	auto RimmedAt = [](double H, double Mask, double LakeLv)
	{
		if (Mask <= 0.0 || H >= LakeLv + 100.0) { return H; }
		const double Rim = FMath::SmoothStep(0.0, LakeEdge, Mask) * (1.0 - FMath::SmoothStep(LakeEdge, 0.45, Mask));
		return FMath::Lerp(H, FMath::Max(H, LakeLv + 100.0), Rim);
	};
	auto DirOf = [&M, N](int32 X) { const int32 NN = N * N, Fc = X / NN, Rr = X - Fc * NN; return M.CellDir(Fc, Rr % N, Rr / N); };
	auto IsRiverCell = [&M](int32 X) { return X >= 0 && (M.RiverBits[X >> 6] & (1ull << (X & 63))) != 0; };
	auto IsLakeCell = [&M](int32 X) { return X >= 0 && M.Lake[X] >= 100.f; };

	// ---- where each river runs out to the sea: its outlet ----
	// A river into a cell of the sea leaves its own cell for the nearest coast the land without its water has, not the sea
	// cell's middle the cells' grid drains it to (which may lie along the coast, the river running beside it): of sixteen
	// bearings within a right angle and a ninth of the way to that cell, the one with the coast nearest, the land on the
	// way lowest (a metre of it as 20 m further) and the sea beyond it most open (out to 30 km, a kilometre of it as 250 m
	// nearer); its outlet just past the coast there, 600 m out. A cell whose own middle is over the sea keeps the grid's.
	{
		auto SeaAt = [&Pd](const FVector& D) { return SlonkTerrain::SampleStructureHeightCm(Pd, D, 0.0); };
		TArray<int32> Ms;
		for (int32 C = 0; C < NC; ++C)
		{
			if (!IsRiverCell(C) || IsLakeCell(C)) { continue; }
			const int32 R = M.DownOf(C);
			if (R >= 0 && M.DownOf(R) < 0 && M.Surface[R] <= 0.f && !IsLakeCell(R)) { Ms.Add(C); }
		}
		TArray<uint32> Outs;
		Outs.SetNumZeroed(Ms.Num());
		ParallelFor(Ms.Num(), [&](int32 i)
		{
			const int32 C = Ms[i];
			const FVector Pc = DirOf(C), Pr = DirOf(M.DownOf(C));
			if (SeaAt(Pc) < 0.0) { return; }
			FVector E1, E2;
			LandFrame(Pc, E1, E2);
			const FVector ToR = (Pr - Pc * FVector::DotProduct(Pr, Pc)).GetSafeNormal(1.0e-30);
			double Best = TNumericLimits<double>::Max();
			FVector Out = FVector::ZeroVector;
			for (int32 b = 0; b < 16; ++b)
			{
				const double Th = b * UE_DOUBLE_PI / 8.0;
				const FVector Hd = E1 * FMath::Cos(Th) + E2 * FMath::Sin(Th);
				if (FVector::DotProduct(Hd, ToR) < -0.17) { continue; }
				double Coast = -1.0, High = 0.0;
				for (double Dc = 5.0e4; Dc <= 1.2 * CellCm; Dc += 5.0e4)
				{
					const double H = SeaAt((Pc + Hd * (Dc / M.RadiusCm)).GetSafeNormal());
					if (H < 0.0) { Coast = Dc; break; }
					High = FMath::Max(High, H);
				}
				if (Coast < 0.0) { continue; }
				double Open = 0.0;
				for (double Dk = 2.0e5; Dk <= 3.0e6; Dk += 2.0e5)
				{
					if (SeaAt((Pc + Hd * ((Coast + Dk) / M.RadiusCm)).GetSafeNormal()) >= 0.0) { break; }
					Open = Dk;
				}
				const double Score = Coast + 20.0 * High - 0.25 * Open;
				if (Score < Best) { Best = Score; Out = Pc + Hd * ((Coast + 6.0e4) / M.RadiusCm); }
			}
			if (Out.IsNearlyZero()) { return; }
			Out = Out.GetSafeNormal();
			const double X = FVector::DotProduct(Out - Pc, E1) * M.RadiusCm / 2500.0, Y = FVector::DotProduct(Out - Pc, E2) * M.RadiusCm / 2500.0;
			const uint32 Xq = (uint16)(int16)FMath::Clamp(FMath::RoundToInt32(X), -32767, 32767), Yq = (uint16)(int16)FMath::Clamp(FMath::RoundToInt32(Y), -32767, 32767);
			Outs[i] = Xq | (Yq << 16);
		}, EParallelForFlags::BackgroundPriority);
		M.MouthCells = Ms;
		M.MouthRecords.SetNumZeroed(Ms.Num());
		M.MouthOutlets = MoveTemp(Outs);
		M.MouthShapes.Init(-1, Ms.Num());
	}

	// ---- each river's bend between its cell's middle and where its reach runs to: its course down the land's own valleys
	// between them, not a cubic straight across what lies between ----
	// Of its four ways (one to four half waves along it, each to five amounts either side, out to BendMax's of its reach;
	// found a way at a time, the longest first), the bend whose course crosses the lowest land without its water (at
	// sixteen places along it), against a bend of its own either way each, to seven tenths of its most (a hash of its
	// cell): each 127th off that costs 8 cm for the longest way, less for the shorter as they bend less, so a whole amount
	// is taken only for land some 10 m lower on the way, and on the flats it winds as its own. No bend takes it further
	// than 45% of the way to the nearest other river's course there (each of theirs as the cubic has it, out to two cells
	// about it), so no two rivers bend into each other; and none into, out of or in a lake.
	{
		TArray<int32> Rc;
		Rc.Reserve(M.NumRiverCells);
		for (int32 C = 0; C < NC; ++C) { if (IsRiverCell(C)) { Rc.Add(C); } }
		TArray<uint32> Bends;
		Bends.SetNumZeroed(Rc.Num());
		ParallelFor(Rc.Num(), [&](int32 i)
		{
			const int32 C = Rc[i], R = M.DownOf(C);
			if (R < 0 || IsLakeCell(C) || IsLakeCell(R) || (M.UpOf(C) >= 0 && IsLakeCell(M.UpOf(C)))) { return; }
			const int32 Up = M.UpOf(C), RR = M.DownOf(R);
			const FVector Pc = DirOf(C), Pr = M.NextPoint(C);
			const FVector Pu = Up >= 0 ? DirOf(Up) : Pc * 2.0 - Pr;
			const FVector Prr = RR >= 0 && Pr == DirOf(R) ? M.NextPoint(R) : Pr * 2.0 - Pc;
			auto Cubic = [&](double U)
			{
				const double U2 = U * U, U3 = U2 * U;
				return 0.5 * ((-U3 + 2.0 * U2 - U) * Pu + (3.0 * U3 - 5.0 * U2 + 2.0) * Pc + (-3.0 * U3 + 4.0 * U2 + U) * Pr + (U3 - U2) * Prr);
			};
			const double L = FMath::Max(FMath::Acos(FMath::Clamp(FVector::DotProduct(Pc, Pr), -1.0, 1.0)) * M.RadiusCm, 1.0);
			FVector At[16], Left[16];
			double Ts[16];
			for (int32 k = 0; k < 16; ++k)
			{
				Ts[k] = (k + 0.5) / 16.0;
				At[k] = Cubic(Ts[k]).GetSafeNormal();
				Left[k] = FVector::CrossProduct(At[k], Cubic(FMath::Min(Ts[k] + 0.005, 1.0)) - Cubic(FMath::Max(Ts[k] - 0.005, 0.0))).GetSafeNormal(1.0e-30);
			}
			// (The other rivers' courses about it, as points along each cubic: every river cell within two cells but this one.)
			TArray<FVector, TInlineAllocator<1024>> Others;
			{
				const int32 NN = N * N, Fc = C / NN, Rr = C - Fc * NN, Ci = Rr % N, Cj = Rr / N;
				for (int32 Dj = -2; Dj <= 2; ++Dj)
				{
					for (int32 Di = -2; Di <= 2; ++Di)
					{
						// (Across a face's edge too.)
						const int32 X = M.CellOff(Fc, Ci + Di, Cj + Dj);
						if (X == C || !IsRiverCell(X) || M.DownOf(X) < 0) { continue; }
						const int32 Xr = M.DownOf(X), Xu = M.UpOf(X), Xrr = M.DownOf(Xr);
						const FVector Qc = DirOf(X), Qr = M.NextPoint(X);
						const FVector Qu = Xu >= 0 ? DirOf(Xu) : Qc * 2.0 - Qr;
						const FVector Qrr = Xrr >= 0 && Qr == DirOf(Xr) ? M.NextPoint(Xr) : Qr * 2.0 - Qc;
						for (int32 q = 1; q < 32; ++q)
						{
							const double U = q / 32.0, U2 = U * U, U3 = U2 * U;
							Others.Add((0.5 * ((-U3 + 2.0 * U2 - U) * Qu + (3.0 * U3 - 5.0 * U2 + 2.0) * Qc + (-3.0 * U3 + 4.0 * U2 + U) * Qr + (U3 - U2) * Qrr)).GetSafeNormal());
						}
					}
				}
			}
			// (None where its course as the cubic has it drops over a scarp, 10 m at 1 in 7 between places 400 m and so apart:
			// it falls there, and its valley beside its fall is kept as the fall's.)
			{
				const int32 Np = FMath::Clamp(FMath::CeilToInt32(L / 4.0e4), 8, 96);
				double Prev = DryAt(Pc);
				for (int32 q = 1; q <= Np; ++q)
				{
					const double Hq = DryAt(Cubic((double)q / Np).GetSafeNormal());
					if (Prev - Hq >= 1.0e3 && (Prev - Hq) >= (L / Np) / 7.0) { return; }
					Prev = Hq;
				}
			}
			// (How far it may bend at each place: 45% of the way to the nearest of them.)
			double Room[16];
			for (int32 k = 0; k < 16; ++k)
			{
				double Near = TNumericLimits<double>::Max();
				for (const FVector& O : Others) { Near = FMath::Min(Near, (O - At[k]).SizeSquared()); }
				Room[k] = 0.45 * FMath::Sqrt(Near) * M.RadiusCm;
			}
			int32 Own[4], Q[4];
			for (int32 w = 0; w < 4; ++w)
			{
				uint32 Hc = ((uint32)C * 2654435761u) ^ (0x68E31DA4u + 0x9E3779B9u * (uint32)w);
				Hc ^= Hc >> 15; Hc *= 2246822519u; Hc ^= Hc >> 13;
				Own[w] = (int32)(Hc % 181u) - 90;
				Q[w] = Own[w];
			}
			auto BendOf = [](const int32 (&Qs)[4]) { uint32 B = 0; for (int32 w = 0; w < 4; ++w) { B |= (uint32)(uint8)(int8)Qs[w] << (8 * w); } return B; };
			auto Cost = [&](const int32 (&Qs)[4])
			{
				const uint32 Bd = BendOf(Qs);
				double Sum = 0.0;
				for (int32 k = 0; k < 16; ++k)
				{
					const double Off = FLandModel::BendOffset(Bd, Ts[k]) * L;
					if (FMath::Abs(Off) > Room[k]) { return TNumericLimits<double>::Max(); }
					Sum += DryAt((At[k] + Left[k] * (Off / M.RadiusCm)).GetSafeNormal());
				}
				double Off = 0.0;
				for (int32 w = 0; w < 4; ++w) { Off += FMath::Abs(Qs[w] - Own[w]) * FLandModel::BendMax[w] / FLandModel::BendMax[0]; }
				return Sum / 16.0 + 8.0 * Off;
			};
			double Best = Cost(Q);
			if (Best == TNumericLimits<double>::Max()) { for (int32 w = 0; w < 4; ++w) { Q[w] = 0; } Best = Cost(Q); }
			for (int32 w = 0; w < 4; ++w)
			{
				const int32 Was = Q[w];
				int32 Pick = Was;
				for (const int32 A : { -127, -64, 0, 64, 127 })
				{
					Q[w] = A;
					const double Cc = Cost(Q);
					if (Cc < Best) { Best = Cc; Pick = A; }
				}
				Q[w] = Pick;
			}
			// (Nor a bend that takes it over a scarp its cubic does not cross.)
			{
				const uint32 Bd = BendOf(Q);
				const int32 Np = FMath::Clamp(FMath::CeilToInt32(L / 4.0e4), 8, 96);
				double Prev = DryAt(Pc);
				for (int32 q = 1; q <= Np; ++q)
				{
					const double T = (double)q / Np;
					const FVector Base = Cubic(T).GetSafeNormal();
					const FVector Lq = FVector::CrossProduct(Base, Cubic(FMath::Min(T + 0.005, 1.0)) - Cubic(FMath::Max(T - 0.005, 0.0))).GetSafeNormal(1.0e-30);
					const double Hq = DryAt((Base + Lq * (FLandModel::BendOffset(Bd, T) * L / M.RadiusCm)).GetSafeNormal());
					if (Prev - Hq >= 1.0e3 && (Prev - Hq) >= (L / Np) / 7.0) { return; }
					Prev = Hq;
				}
			}
			Bends[i] = BendOf(Q);
		}, EParallelForFlags::BackgroundPriority);
		M.RiverBends = MoveTemp(Bends);
	}

	// ---- each river cell's reach to where it runs (the cell it drains to, or its outlet): its stations, about every
	// 500 m (eight to a piece) ----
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
		const int32 C = Cells[i];
		Length[i] = FMath::Acos(FMath::Clamp(FVector::DotProduct(DirOf(C), M.NextPoint(C)), -1.0, 1.0)) * M.RadiusCm;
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
	// (Across its whole floodplain, however narrow WaterAt draws its floor where it runs steeply: the least land beside a
	// river is looked for as widely as before.)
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
	// (Its left, as WaterAt has it (FLandModel::RiverGorges): across its way downstream, wherever along it, where SideOf's
	// way is only a side, the one or the other.)
	auto LeftOf = [&M](int32 C, double T, const FVector& Mid)
	{
		return FVector::CrossProduct(Mid, M.RiverPoint(C, FMath::Min(T + 0.01, 1.0)) - M.RiverPoint(C, FMath::Max(T - 0.01, 0.0))).GetSafeNormal(1.0e-30);
	};
	// (How far the land beside a reach stands over its water at LevelOf on its left and right (FLandModel::RiverGorges):
	// out where a floodplain would end (a soft rock's, low over its base, from its own fall), at a tenth, three tenths and so on along it, the
	// second least of those five on each side: a gorge's wall where the land stands high nearly all along it, not where a
	// knoll stands, nor a reach falling from a high plain to a low one over a scarp. And on both sides no less than the land
	// its course itself runs through stands over it (the middle of those five): a reach cutting across a spur or a range,
	// the land falling away beside it, runs through it in a gorge as deep.)
	auto GorgeOverOf = [&](int32 C, const TFunctionRef<double(double)>& LevelOf)
	{
		const int32 R = M.DownOf(C);
		const double W = LandRiverWidthCm(M.DischargeM3s(C));
		const double Fall = R >= 0 ? FMath::Max((double)M.Surface[C] - (double)M.Surface[R], 0.0) / FMath::Max(M.RiverReachCm(C), 1.0) : 0.0;
		const double Out = LandValleyFloorCm(W, Fall, 0.25, 0.0) + 0.5 * W;
		double Over[2][5], Along[5];
		for (int32 k = 0; k < 5; ++k)
		{
			const double T = 0.1 + 0.2 * k;
			const FVector Mid = M.RiverPoint(C, T);
			const FVector Side = LeftOf(C, T, Mid);
			const double Lv = LevelOf(T);
			for (int32 s = 0; s < 2; ++s) { Over[s][k] = FMath::Max(DryAt((Mid + Side * ((s == 0 ? 1.0 : -1.0) * Out / M.RadiusCm)).GetSafeNormal()) - Lv, 0.0); }
			Along[k] = FMath::Max(DryAt(Mid) - Lv, 0.0);
		}
		Algo::Sort(Over[0]); Algo::Sort(Over[1]); Algo::Sort(Along);
		return FVector2D(FMath::Max(Over[0][1], Along[2]), FMath::Max(Over[1][1], Along[2]));
	};

	ParallelFor(NR, [&](int32 i)
	{
		const int32 C = Cells[i], n = Num[i];
		const double Plain = PlainOf(C);
		for (int32 j = 0; j <= n; ++j)
		{
			const double T = (double)j / n;
			const FVector Mid = M.RiverPoint(C, T);
			// (In a lake's water: where its water may stand, over land under its level; its shore over it is land, raised as
			// WaterAt raises its rim.)
			double LakeLv = 0.0;
			const double MaskHere = M.LakeMaskAt(Mid, &LakeLv);
			const double Here0 = DryAt(Mid);
			const bool bIn = MaskHere > LakeEdge && Here0 < LakeLv;
			const double Here = bIn ? Here0 : RimmedAt(Here0, MaskHere, LakeLv);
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
					const double MaskThere = M.LakeMaskAt(Ds, &SideLv);
					const double There = DryAt(Ds);
					if (MaskThere <= LakeEdge || There >= SideLv) { Lo = FMath::Min(Lo, RimmedAt(There, MaskThere, SideLv)); }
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
	// (No cell's water over what runs into it: two lakes meeting at a corner stand at the lower one's level as one
	// (UpdateWater), and the cell the higher spilled to was left over it, the river out of it running uphill.)
	for (const int32 C : Order)
	{
		const int32 R = M.DownOf(C);
		if (R >= 0 && !IsLakeCell(R) && M.Surface[R] > M.Surface[C]) { M.Surface[R] = M.Surface[C]; }
	}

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

	// ---- where a stream runs into a greater river's valley: the land it is fitted under there is that valley's floor ----
	// The greater river cuts its valley down to its floodplain (its level and its bank), far under the land that stood
	// there; a stream that joins it, fitted under the land alone, would stand over that floor in its own valley, held up
	// as a ridge across it. So each station of a stream's reach into a cell another river runs on through, as far as it
	// lies in that river's valley (its reach into the cell and on from it), stands for land no higher than the floor
	// there, less the stream's own bank (its floodplain meets the river's), and the valley's side out past the floor (at
	// the valley's slope); never under the cell's own level, where it joins. (The river's level there taken as the most it
	// may be: on its reach into the cell, no higher than the least land it has seen since it set out (as its fit will
	// have it) nor than its node, or its node's own where a lake holds it; on from the cell, the cell's own: so the stream
	// is never fitted under the river's water. Its floodplain as WaterAt has it, widening along its reach into the cell
	// with its flow.) The land along its course is lowered the same, so a fall where it drops into the valley is measured
	// to the valley's floor as its water is. The bare land is kept for the fills' sides below.
	TArray<float> BareLand = Land;
	ParallelFor(NR, [&](int32 i)
	{
		const int32 C = Cells[i], R = M.DownOf(C);
		if (IsLakeCell(C) || !IsFree(R) || M.UpOf(R) == C) { return; }
		const int32 Up = M.UpOf(R), RR = M.DownOf(R);
		struct FMainPt { FVector P; double Level, Plain, Bank; };
		TArray<FMainPt, TInlineAllocator<66>> Main;
		// (A reach's fall over the chord between its cell's middle and where it runs, from the levels the cells are fitted
		// to (WaterAt reads the carved levels, not those the carve began from); and its flow and fall along it as WaterAt
		// has them: toward the next reach's where it is that reach's main stem, so its floor widens as WaterAt's does.)
		auto FallOfReach = [&](int32 X) { const int32 Y = M.DownOf(X); return Y < 0 ? 0.0 : FMath::Max(LevelOf(X) - LevelOf(Y), 0.0) / FMath::Max(FMath::Acos(FMath::Clamp(FVector::DotProduct(DirOf(X), M.NextPoint(X)), -1.0, 1.0)) * M.RadiusCm, 1.0); };
		auto Add = [&](int32 X, double T, double Lv)
		{
			const int32 Y = M.DownOf(X);
			const bool bStemX = Y >= 0 && M.DownOf(Y) >= 0 && M.UpOf(Y) == X && M.IsRiver(Y);
			const double Qx = FMath::Lerp(M.DischargeM3s(X), bStemX ? M.DischargeM3s(Y) : M.DischargeM3s(X), T);
			const double Fx = FMath::Lerp(FallOfReach(X), bStemX ? FallOfReach(Y) : FallOfReach(X), T);
			Main.Add({ M.RiverPoint(X, T), Lv, LandValleyFloorCm(LandRiverWidthCm(Qx), Fx, M.RiverHardness(X, T), M.RiverRiseCm(X, T)), 0.3 * LandRiverDepthCm(Qx) + 30.0 });
		};
		// (Up's reach is R's main stem, which this pass never lowers: its land is read as it stands.)
		if (Up >= 0 && IsRiverCell(Up))
		{
			const int32 iu = Slot[Up], nu = Num[iu];
			const bool bHeld = IsLakeCell(Up) || HoldLast[iu] >= 0;
			double Least = LevelOf(Up);
			int32 ju = 0;
			for (int32 s = 0; s <= 32; ++s)
			{
				const double T = s / 32.0;
				const int32 Upto = FMath::Min(FMath::RoundToInt32(T * nu), nu);
				for (; ju <= Upto; ++ju) { Least = FMath::Min(Least, (double)BareLand[First[iu] + ju]); }
				Add(Up, T, bHeld ? LevelOf(Up) : FMath::Max(Least, Node[R]));
			}
		}
		if (RR >= 0) { for (int32 s = 0; s <= 32; ++s) { Add(R, s / 32.0, Node[R]); } }
		if (Main.Num() == 0) { return; }
		const double BankS = 0.3 * LandRiverDepthCm(M.DischargeM3s(C)) + 30.0;
		const int32 n = Num[i];
		for (int32 j = n; j >= 0; --j)
		{
			const FVector P = M.RiverPoint(C, (double)j / n);
			double Floor = TNumericLimits<double>::Max(), Nearest = TNumericLimits<double>::Max();
			// (Its floor wandering about its rule as WaterAt's does: the falls are found from this land, and the refit keeps
			// each where it is unless it stands out on the floor, only bringing its foot and what is past it down.)
			const double Fw = SlonkLand::FloorWander(P, M.RadiusCm);
			for (const FMainPt& Mp : Main)
			{
				const double D = FMath::Acos(FMath::Clamp(FVector::DotProduct(P, Mp.P), -1.0, 1.0)) * M.RadiusCm;
				Nearest = FMath::Min(Nearest, D - Mp.Plain * Fw);
				Floor = FMath::Min(Floor, Mp.Level + Mp.Bank - BankS + LandValleySlope * FMath::Max(D - Mp.Plain * Fw, 0.0));
			}
			// (Past its valley's floor by a few kilometres it is no longer in it: the stream's own land governs.)
			if (Nearest > 3.0e5) { break; }
			float& Ld = Land[First[i] + j];
			Ld = (float)FMath::Min((double)Ld, FMath::Max(Floor, Node[R]));
			float& Cd = Course[First[i] + j];
			if (Cd < NoLand) { Cd = (float)FMath::Min((double)Cd, FMath::Max(Floor, Node[R])); }
		}
	}, EParallelForFlags::BackgroundPriority);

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
		// (No piece steeper than twice the reach's own fall, or 1 in 25; nor, falling as steeply as that down a cliff, than
		// LandWaterSteepest: steeper water falls.)
		const double Smax = FMath::Clamp(2.0 * (NodeB[i] - NodeBR) / L, 0.04, LandWaterSteepest);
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
					// (Over as many eighths as the river's floodplain is wide, where that is more than one, to half its reach.)
					if (bJoins && FallK != 7)
					{
						const int32 Np = FMath::Clamp(FMath::CeilToInt32(LandFloodplainCm(LandRiverWidthCm(M.DischargeM3s(R))) / (L / 8.0)), 1, 4);
						// (Past a lake it is held at, down to it no steeper than the most.)
						for (int32 k = 6; k >= 8 - Np && k > HoldKk && k != FallK; --k)
						{
							const double Held = HoldKk >= 0 ? Fo[HoldKk] - (k - HoldKk) * Smax * L / 8.0 : Fo[8];
							Fo[k] = FMath::Min(Fo[k], FMath::Max(Fo[8], Held));
						}
					}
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
					// (And as far as leaves the rest of its piece, from the fall to the piece's end, no steeper than
					// LandWaterSteepest: a short reach's piece has no station past its fall to say so.)
					Hf = FMath::Max(Hf, Top - Bot - LandWaterSteepest * (1.0 - Uf) * L / 8.0);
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
				auto RampOk = [&](double H) { return RampT <= LandFallRampShortT || G[Fk] - H - G[Fk + 1] <= LandFallRampSteepest * (1.0 - Uf) * L / 8.0; };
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
	// (Each river's height over its base level from the levels as kept, as WaterAt reads it: the floors the streams are
	// refitted under are as wide as it draws them.)
	M.UpdateRises();

	// ---- each river's record as it is kept (its knots on the disk's 255ths of its fall) and its fall, if it keeps one, with
	// how far it falls: from the levels as fitted ----
	auto RecordOf = [&](int32 i, uint32& FallOut) -> uint64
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
		FallOut = 0;
		// (A fall's height as a share of its piece's drop on the disk's steps, rounded up: its ramp past it begins no higher
		// than the fit's, so no higher over the land past it. Kept wherever its piece falls at all, as rapids where the steps
		// leave it under 10 m: its piece's knots are the fall's, and without it the piece would stand over the land past it.)
		if (Falls[i] != 0 && Aq > Bq)
		{
			const int32 Fk = (Falls[i] >> 8) & 7;
			const double Top = Fk == 0 ? 255.0 : (double)((Rec >> (8 * (Fk - 1))) & 0xFF), Bot = Fk == 7 ? 0.0 : (double)((Rec >> (8 * Fk)) & 0xFF);
			const double Drop = (Aq - Bq) * (Top - Bot) / 255.0, TopCm = Bq + (Aq - Bq) * Top / 255.0;
			if (Drop >= 1.0)
			{
				const int32 Hs = FMath::Clamp(FMath::CeilToInt32(255.0 * (TopCm - FallTop[i]) / Drop - 1.0e-9), 0, 255);
				FallOut = Falls[i] | ((uint32)Hs << 16);
			}
		}
		return Rec;
	};

	// ---- a stream into a greater river fitted again under that river's floor as fitted: the pass before the fit reads the
	// river's level, and how wide its floor is (by its fall), from the levels the fit began from, and a stream's last reach
	// crossing the floor at a slant, over more of its eighths than the floor is wide (on 1024 cells, a reach half as long),
	// stood metres over the floor by its outer edge. Now from the levels as fitted, and the floor as WaterAt draws it, read
	// every 50 m or so along the stream (its stations, up to 500 m apart, let a piece run straight over the floor's edge,
	// where the valley's side rises from it 1 in 3): each place in the river's valley no higher than the floor there less
	// the stream's own bank, and the valley's side out past it, never under the cell's own level where it joins; each piece
	// past the knots a lake holds brought down under that, then those above no steeper than the most again, and none steeper
	// than that below the knots it keeps (its own cell's, a lake's), which stand as they are: so where the floor lies
	// further under them than the most lets it come down, over it by what it must (never over its fit). A river's level as
	// its record draws it (not as WaterAt brings it down about a mouth: in an estuary's funnel, on a delta's plain, to the
	// land there): by the record its knots as fitted at the pass's start make, and one with a fall by its record as kept.
	// A reach with a fall of its own keeps its fall where it is and its top, and all above it: the rest of its piece, from
	// the fall's foot, and the pieces past it brought down as any other's, its fall the taller (a fall at the floor's edge
	// stood its foot over the floor, ramping down across it, where the pass before read a narrower floor). Again for the
	// streams whose river was itself so brought down, from its new levels, until none is (eight times at the most). ----
	// (A fall the records will not keep, its reach not falling or its piece's drop on the disk's steps under a centimetre,
	// let go now: that reach is drawn as any other, so fitted again as any other. A reach whose fall is kept: its record
	// read as drawn, again as it is fitted again.)
	struct FKeptFall { uint64 Rec; uint32 Fall; double HalfT, ReachCm; };
	TMap<int32, FKeptFall> KeptFalls;
	for (int32 i = 0; i < NR; ++i)
	{
		if (Falls[i] == 0) { continue; }
		uint32 Fall = 0;
		const uint64 Rec = RecordOf(i, Fall);
		if (Fall == 0) { Falls[i] = 0; continue; }
		KeptFalls.Add(i, { Rec, Fall, M.RiverFallHalfT(Cells[i]), M.RiverReachCm(Cells[i]) });
	}
	// (Where each stream ends, from the levels and the falls as kept: the course it is refitted along is the one drawn, but
	// where the river it joins turns out to run into an estuary or a delta's channel, or the refit moves that river's fall
	// near its start.)
	M.UpdateWinds([&](int32 X) { const FKeptFall* Kf = Slot[X] >= 0 ? KeptFalls.Find(Slot[X]) : nullptr; return Kf ? Kf->Fall : 0u; });
	TArray<uint8> Moved;
	Moved.Init(1, NR);
	auto FittedAt = [&](int32 X, double T)
	{
		const int32 Ix = Slot[X];
		const double Aq = M.Surface[X], Bq = M.Surface[M.DownOf(X)];
		if (const FKeptFall* Kf = KeptFalls.Find(Ix))
		{
			return FLandModel::RecordLevel(Kf->Rec, Aq, Bq, T, Kf->Fall, Kf->HalfT, Kf->ReachCm);
		}
		// (As the record its knots as fitted at the pass's start make holds it, on the disk's 255ths of its fall between its
		// cells' levels, and straight from the one to the other where it does not fall: the level WaterAt begins from,
		// before it brings the water down about a mouth, in an estuary's funnel, on a delta's plain and to the land there.)
		if (!(Aq > Bq)) { return FMath::Lerp(Aq, Bq, FMath::Clamp(T, 0.0, 1.0)); }
		uint32 NoFall = 0;
		return FLandModel::RecordLevel(RecordOf(Ix, NoFall), Aq, Bq, T);
	};
	// (How far the land beside each reach stands over its water as fitted, for the gorges of the rivers the streams join, on
	// the 10 m steps RiverGorges keeps: again each pass for each river the last pass moved.)
	TArray<FVector2D> GorgeFit;
	auto FitGorges = [&](bool bAll)
	{
		if (!M.bGorges) { return; }
		GorgeFit.SetNumZeroed(NR);
		ParallelFor(NR, [&](int32 i)
		{
			if (!bAll && !Moved[i]) { return; }
			const int32 C = Cells[i];
			const FVector2D Ov = GorgeOverOf(C, [&](double T) { return FittedAt(C, T); });
			GorgeFit[i] = FVector2D(FMath::Clamp(FMath::RoundToDouble(Ov.X / 1000.0), 0.0, 255.0), FMath::Clamp(FMath::RoundToDouble(Ov.Y / 1000.0), 0.0, 255.0)) * 1000.0;
		}, EParallelForFlags::BackgroundPriority);
	};
	FitGorges(true);
	// (How the refit's falls fared, summed over its passes, each reach once a pass: deepened and moved back to the floor's edge;
	// and as the last look at each reach left it: 1 its fall left out on the floor (no room at its edge, the floor at its
	// piece's top knot, or moved and put back with its reach), 2 the reach left as it was, the fall wanting room or ramp, 4 its
	// water from the fall's own place on left standing a metre and more over the floor, its foot held up for the room or the
	// floor in its piece dipping under its lower knot.)
	FThreadSafeCounter FallsDeepened, FallsMoved;
	TArray<uint8> FallFared; FallFared.SetNumZeroed(NR);
	for (int32 Pass = 0; Pass < 8; ++Pass)
	{
		M.RefitPasses = Pass + 1;
		if (Pass > 0) { FitGorges(false); }
		TArray<double> Refit = Fit, RefitFoot = FallTop;
		TArray<uint32> RefitFalls = Falls;
		auto FallFitted = [&](int32 X)
		{
			const int32 Y = M.DownOf(X);
			return Y < 0 ? 0.0 : FMath::Max((double)M.Surface[X] - (double)M.Surface[Y], 0.0) / FMath::Max(Length[Slot[X]], 1.0);
		};
		ParallelFor(NR, [&](int32 i)
		{
			const int32 C = Cells[i], R = M.DownOf(C);
			if (IsLakeCell(C) || R < 0 || !IsFree(R) || M.UpOf(R) == C) { return; }
			const int32 Up = M.UpOf(R), RR = M.DownOf(R);
			// (Again where the river it joins, the reach above it or the one below moved: R's gorge is read toward RR's.)
			if (!Moved[Slot[R]] && !(Up >= 0 && IsRiverCell(Up) && Moved[Slot[Up]]) && !(RR >= 0 && IsRiverCell(RR) && Slot[RR] >= 0 && Moved[Slot[RR]]) && Pass > 0) { return; }
			struct FMainPt { FVector P, Chan; double Level, Plain, Bank, Wd; FVector2D Over; FVector Left; float Hard; double Hold, Follow, Meander; FVector Out; };
			TArray<FMainPt, TInlineAllocator<66>> Main;
			auto Add = [&](int32 X, double T)
			{
				const int32 Y = M.DownOf(X);
				const bool bStemX = Y >= 0 && M.DownOf(Y) >= 0 && M.UpOf(Y) == X && M.IsRiver(Y) && IsRiverCell(Y);
				const double Qx = FMath::Lerp(M.DischargeM3s(X), bStemX ? M.DischargeM3s(Y) : M.DischargeM3s(X), T);
				const double Fx = FMath::Lerp(FallFitted(X), bStemX ? FallFitted(Y) : FallFitted(X), T);
				// (Its gorge as WaterAt reads it: its reach's, toward the next river reach's.)
				const bool bOnY = Y >= 0 && IsRiverCell(Y) && Slot[Y] >= 0;
				const FVector2D Ov = GorgeFit.Num() ? FMath::Lerp(GorgeFit[Slot[X]], GorgeFit[bOnY ? Slot[Y] : Slot[X]], T) : FVector2D::ZeroVector;
				const FVector Px = M.RiverPoint(X, T);
				const float Hx = M.RiverHardness(X, T);
				// (Its channel winding off its course as WaterAt winds it, and its floor about it: in a gorge, following it along
				// its reach and holding it about its cells' middles.)
				const double Wx = LandRiverWidthCm(Qx);
				const FKeptFall* Kfx = KeptFalls.Find(Slot[X]);
				double Follow = 0.0;
				const double Meander = M.RiverMeanderCm(X, T, Wx, Fx, Kfx ? Kfx->Fall : 0u, &Follow);
				const FVector Left = LeftOf(X, T, Px);
				// (At either end of its reach, its way on past it, as WaterAt runs its course on: from its first or last piece.)
				const double Piece = 1.0 / M.RiverCoursePieces(X);
				const FVector Out = T <= 0.0 ? (Px - M.RiverPoint(X, Piece)).GetSafeNormal(1.0e-30) : T >= 1.0 ? (Px - M.RiverPoint(X, 1.0 - Piece)).GetSafeNormal(1.0e-30) : FVector::ZeroVector;
				Main.Add({ Px, (Px + Left * (Meander / M.RadiusCm)).GetSafeNormal(), FittedAt(X, T), LandValleyFloorCm(Wx, Fx, Hx, M.RiverRiseCm(X, T)), 0.3 * LandRiverDepthCm(Qx) + 30.0, Wx, Ov, Left, Hx,
					(1.0 - Follow) * FMath::Abs(Meander), Follow, Meander, Out });
			};
			// (Each reach MainPer points along it, in turn.)
			constexpr int32 MainPer = 33;
			if (Up >= 0 && IsRiverCell(Up)) { for (int32 s = 0; s < MainPer; ++s) { Add(Up, s / (MainPer - 1.0)); } }
			if (RR >= 0) { for (int32 s = 0; s < MainPer; ++s) { Add(R, s / (MainPer - 1.0)); } }
			if (Main.Num() == 0) { return; }
			const double BankS = 0.3 * LandRiverDepthCm(M.DischargeM3s(C)) + 30.0;
			const double L = FMath::Max(Length[i], 1.0);
			const int32 Seg = Num[i] / 8, Per = FMath::Clamp(FMath::CeilToInt32(L / 8.0 / 5.0e3), 4, 64), Np = 8 * Per;
			double* Fo = &Refit[i * 9];
			TArray<double, TInlineAllocator<257>> Cap;
			Cap.Init(TNumericLimits<double>::Max(), Np + 1);
			bool bIn = false;
			for (int32 m = Np; m >= 0; --m)
			{
				const FVector P = M.RiverPoint(C, (double)m / Np);
				double Floor = TNumericLimits<double>::Max(), Nearest = TNumericLimits<double>::Max();
				// (Its floor and walls as WaterAt draws them there: wandering about the rule as WaterAt's do, and in a gorge, where
				// the land beside the river stands well over it, narrower and steeper, so a stream coming down its wall is not held
				// at its level across the floor it would have.)
				const double Fw = SlonkLand::FloorWander(P, M.RadiusCm);
				// (How near each reach comes, MainPer points apart: past one's end only where that end is its nearest point.)
				TArray<double, TInlineAllocator<2>> Dn;
				Dn.Init(TNumericLimits<double>::Max(), (Main.Num() + MainPer - 1) / MainPer);
				for (int32 q = 0; q < Main.Num(); ++q)
				{
					const double Dq = (P - Main[q].P).Size() * M.RadiusCm;
					Dn[q / MainPer] = FMath::Min(Dn[q / MainPer], Dq);
					Nearest = FMath::Min(Nearest, Dq - Main[q].Plain * Fw);
				}
				if (Nearest > 3.0e5) { break; }
				for (int32 q = 0; q < Main.Num(); ++q)
				{
					const FMainPt& Mp = Main[q];
					// (The chord for the arc: the two differ by a part in a billion over a few kilometres.)
					double D = (P - Mp.P).Size() * M.RadiusCm;
					double Plain = Mp.Plain * Fw, Slope = LandValleySlope;
					if (M.bGorges)
					{
						// (Its side as WaterAt signs it, by its course with its channel's winding off it taken away; past either end of
						// its reach the two sides' blended, as far as that end is its nearest point.)
						double Beyond = 0.0;
						if (!Mp.Out.IsZero())
						{
							Beyond = FMath::Max(FVector::DotProduct(P - Mp.P, Mp.Out), 0.0) * M.RadiusCm * (1.0 - FMath::SmoothStep(0.0, 0.15 * Dn[q / MainPer] + 2000.0, D - Dn[q / MainPer]));
						}
						const double Signed = (FVector::DotProduct(P - Mp.P, Mp.Left) >= 0.0 ? D : -D) - Mp.Meander;
						const double Lean = SlonkLand::GorgeLean(Signed, D, Beyond);
						const double Gz = SlonkLand::GorgeShape(Plain, Mp.Wd, FMath::Lerp(Mp.Over.Y, Mp.Over.X, Lean), Mp.Hard, Plain, Slope, Mp.Hold);
						D = FMath::Lerp(D, (P - Mp.Chan).Size() * M.RadiusCm, Mp.Follow * Gz);
					}
					Floor = FMath::Min(Floor, Mp.Level + Mp.Bank - BankS + Slope * FMath::Max(D - Plain, 0.0));
				}
				Cap[m] = FMath::Max(Floor, Fo[8]);
				bIn = true;
			}
			if (!bIn || Seg < 1) { return; }
			const int32 HoldKk = HoldLast[i] >= 0 ? FMath::Min((HoldLast[i] + Seg - 1) / Seg, 7) : -1;
			// (Its fall's piece's knots, and all above them, as they are.)
			const int32 FallK = Falls[i] != 0 ? (int32)((Falls[i] >> 8) & 7) : -1;
			const int32 Keep = FMath::Max(HoldKk, FallK);
			bool bLowered = false;
			for (int32 k = 7; k > Keep && k >= 1; --k)
			{
				double Hi = Fo[k];
				for (int32 m = k * Per; m < (k + 1) * Per; ++m)
				{
					const double U = (double)(m - k * Per) / Per;
					Hi = FMath::Min(Hi, (Cap[m] - Fo[k + 1] * U) / (1.0 - U));
				}
				const double Was = Fo[k];
				Fo[k] = FMath::Max(FMath::Min(Fo[k], Hi), Fo[k + 1]);
				bLowered |= Fo[k] < Was;
			}
			const double NodeBR = IsFree(R) ? NodeB[Slot[R]] : (double)M.Surface[R];
			const double Smax = FMath::Clamp(2.0 * (NodeB[i] - NodeBR) / L, 0.04, LandWaterSteepest);
			for (int32 k = 6; k > Keep && k >= 1; --k) { Fo[k] = FMath::Min(Fo[k], Fo[k + 1] + Smax * L / 8.0); }
			// (None steeper than the most below the knots it keeps, past its fall's own piece, which falls.)
			for (int32 k = FMath::Max3(HoldKk + 1, FallK >= 0 ? FallK + 2 : 0, 1); k <= 7; ++k) { Fo[k] = FMath::Min(FMath::Max(Fo[k], Fo[k - 1] - Smax * L / 8.0), Fit[i * 9 + k]); }
			// (Its fall's foot: the rest of its piece, ramping from there to the piece's lower knot, under the floor too, and no
			// steeper than the fit lets a fall's ramp run: LandFallRampSteepest, or where the ramp runs over LandFallRampShortT
			// of its reach and less, the water's LandWaterSteepest. The fall the taller; not over its top, nor under its piece's
			// lower knot, nor its foot ever over where the fit left it. And a fall the narrower floor read before set out on the
			// floor, its top standing a metre and more over it before it there, back up its piece to where it first would, as high
			// as it was. Where it has no room there it stays where it was; where the floor reaches its piece's top knot, which the
			// refit keeps, it goes to its piece's first place; either way it is left out on the floor, and counted so. Each with
			// the room the fit leaves a fall (FallFits): the valley beside it back to the river's floor within its reach, over
			// twice its floodplain or five times its drop, a tenth to spare, past it and, over a scarp, before it; the fall only
			// as tall as that lets, and where its ramp would run too steep, this reach as it was. Its foot read against the floor
			// from its own place on, where it falls to; and its ramp left standing a metre and more over the floor there and past
			// it counted, held up for its room or by the floor dipping under its piece's lower knot.)
			if (FallK > HoldKk)
			{
				const double Top = Fo[FallK], Bot = Fo[FallK + 1];
				const bool bLip = (RefitFalls[i] & LandFallLipBit) != 0;
				const double HalfT = M.RiverFallHalfT(C);
				const double Plain2 = 2.0 * LandFloodplainCm(LandRiverWidthCm(M.DischargeM3s(C)));
				const double Slack = 2.0 * (Fo[0] - Fo[8]) / 255.0 + 100.0;
				auto RoomFor = [&](double UfX, double FootX)
				{
					const double H = Top - FootX;
					double W = FMath::Max(HalfT * 8.0, 1.0e-4);
					if (H + (Top - Bot) / 255.0 < LandFallMinCm) { W = FMath::Max(W, H / 0.3 * 0.5 * 8.0 / L); }
					auto LevelAt = [&](double T)
					{
						const double X = FMath::Clamp(T, 0.0, 1.0) * 8.0;
						const int32 I = FMath::Min(FMath::FloorToInt32(X), 7);
						const double U = X - I;
						if (I != FallK) { return FMath::Lerp(Fo[I], Fo[I + 1], U); }
						const double Ramp = FMath::Lerp(FootX, Bot, FMath::Clamp((U - UfX) / FMath::Max(1.0 - UfX, 1.0e-6), 0.0, 1.0));
						return FMath::Lerp(Top, Ramp, FMath::SmoothStep(FMath::Max(UfX - 2.0 * W, 0.0), UfX, U));
					};
					const double Tf = (FallK + UfX) / 8.0, Hw = 2.0 * HalfT;
					const double Room = 1.1 * FMath::Max(Plain2, 5.0 * (LevelAt(Tf - Hw) - LevelAt(Tf + Hw) + Slack));
					const FVector FallD = M.RiverPoint(C, Tf);
					const FVector Way = (M.RiverPoint(C, FMath::Min(Tf + 1.0e-3, 1.0)) - M.RiverPoint(C, FMath::Max(Tf - 1.0e-3, 0.0))).GetSafeNormal(1.0e-30);
					if (FVector::DotProduct(M.RiverPoint(C, 1.0) - FallD, Way) * M.RadiusCm < Room) { return false; }
					return bLip || FVector::DotProduct(FallD - M.RiverPoint(C, 0.0), Way) * M.RadiusCm >= Room;
				};
				bool bMovedHere = false, bUnmovedHere = false;
				FallFared[i] = 0;
				auto AsItWas = [&]()
				{
					for (int32 k = 0; k <= 8; ++k) { Fo[k] = Fit[i * 9 + k]; }
					RefitFalls[i] = Falls[i]; RefitFoot[i] = FallTop[i];
					FallFared[i] = 2 | (bUnmovedHere || bMovedHere ? 1 : 0);
				};
				double Uf = (RefitFalls[i] & 0xFF) / 256.0;
				for (int32 m = FallK * Per; m < (FallK + 1) * Per; ++m)
				{
					const double U = (double)(m - FallK * Per) / Per;
					if (U >= Uf) { break; }
					if (Top > Cap[m] + 100.0)
					{
						bUnmovedHere = m == FallK * Per;
						const uint32 Byte = (uint32)FMath::Clamp(FMath::FloorToInt32(U * 256.0), 1, 255);
						if (Byte / 256.0 >= Uf) { break; }
						if (RoomFor(Byte / 256.0, RefitFoot[i])) { RefitFalls[i] = (RefitFalls[i] & ~0xFFu) | Byte; Uf = Byte / 256.0; bLowered = true; bMovedHere = !bUnmovedHere; }
						else { bUnmovedHere = true; }
						break;
					}
				}
				const double RampT = (1.0 - Uf) / 8.0 - 2.0 * HalfT;
				const double RampHi = Bot + (RampT <= LandFallRampShortT ? LandWaterSteepest : LandFallRampSteepest) * (1.0 - Uf) * L / 8.0;
				double Hi = FMath::Min(RefitFoot[i], RampHi);
				for (int32 m = FallK * Per; m < (FallK + 1) * Per; ++m)
				{
					const double U = (double)(m - FallK * Per) / Per;
					if (U < Uf) { continue; }
					const double Wr = (U - Uf) / FMath::Max(1.0 - Uf, 1.0e-6);
					Hi = FMath::Min(Hi, (Cap[m] - Bot * Wr) / (1.0 - Wr));
				}
				double Foot = FMath::Clamp(Hi, Bot, Top);
				if ((bLowered || Foot != RefitFoot[i]) && !RoomFor(Uf, Foot))
				{
					if (!RoomFor(Uf, Top)) { AsItWas(); return; }
					double FootLo = Foot, FootHi = Top;
					for (int32 b = 0; b < 16; ++b) { const double Half = 0.5 * (FootLo + FootHi); (RoomFor(Uf, Half) ? FootHi : FootLo) = Half; }
					// (Never higher than the fit left it: its ramp would stand over the land the fit kept it under.)
					if (FootHi > RampHi + 1.0 || FootHi > RefitFoot[i] + 1.0) { AsItWas(); return; }
					Foot = FMath::Min(FootHi, RefitFoot[i]);
				}
				for (int32 m = FallK * Per; m < (FallK + 1) * Per; ++m)
				{
					const double U = (double)(m - FallK * Per) / Per;
					if (U < Uf) { continue; }
					if (FMath::Lerp(Foot, Bot, (U - Uf) / FMath::Max(1.0 - Uf, 1.0e-6)) > Cap[m] + 100.0) { FallFared[i] |= 4; break; }
				}
				if (Foot < RefitFoot[i]) { FallsDeepened.Increment(); }
				if (bMovedHere) { FallsMoved.Increment(); }
				if (bUnmovedHere) { FallFared[i] |= 1; }
				bLowered |= Foot != RefitFoot[i];
				RefitFoot[i] = Foot;
			}
			if (!bLowered) { for (int32 k = 0; k <= 8; ++k) { Fo[k] = Fit[i * 9 + k]; } return; }
		}, EParallelForFlags::BackgroundPriority);
		int32 NumMoved = 0;
		for (int32 i = 0; i < NR; ++i)
		{
			Moved[i] = RefitFoot[i] != FallTop[i] || RefitFalls[i] != Falls[i] ? 1 : 0;
			for (int32 k = 0; k <= 8 && !Moved[i]; ++k) { if (Refit[i * 9 + k] != Fit[i * 9 + k]) { Moved[i] = 1; } }
			NumMoved += Moved[i];
		}
		Fit = MoveTemp(Refit);
		FallTop = MoveTemp(RefitFoot);
		Falls = MoveTemp(RefitFalls);
		// (The falls moved, their records as they will now be kept.)
		for (TPair<int32, FKeptFall>& Kf : KeptFalls)
		{
			if (!Moved[Kf.Key]) { continue; }
			uint32 Fall = 0;
			const uint64 Rec = RecordOf(Kf.Key, Fall);
			if (Fall != 0) { Kf.Value.Rec = Rec; Kf.Value.Fall = Fall; }
		}
		M.RefitUnsettled = NumMoved;
		if (NumMoved == 0) { break; }
	}
	if (M.RefitUnsettled > 0) { UE_LOG(LogTemp, Warning, TEXT("Land: the streams into greater rivers not settled under their floors after %d passes (%d still moved)"), M.RefitPasses, M.RefitUnsettled); }
	M.RefitFallsDeepened = FallsDeepened.GetValue(); M.RefitFallsMoved = FallsMoved.GetValue();
	for (const uint8 F : FallFared)
	{
		M.RefitFallsUnmoved += (F & 1) ? 1 : 0; M.RefitFallsAsTheyWere += (F & 2) ? 1 : 0; M.RefitFallsRampOver += (F & 4) ? 1 : 0;
	}
	UE_LOG(LogTemp, Display, TEXT("Land: the refit's falls over its passes: %d times deepened, %d moved back to a floor's edge; at the last, %d left out on a floor (no room at its edge, the floor at its top knot, or put back), %d reaches left as they were (no room or ramp for the fall), %d with the water from the fall on over a floor"),
		M.RefitFallsDeepened, M.RefitFallsMoved, M.RefitFallsUnmoved, M.RefitFallsAsTheyWere, M.RefitFallsRampOver);
	TArray<uint64> Records;
	Records.SetNumZeroed(NR);
	for (int32 i = 0; i < NR; ++i)
	{
		uint32 Fall = 0;
		Records[i] = RecordOf(i, Fall);
		Falls[i] = Fall;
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
			const float Lj = BareLand[First[i] + j];
			if (Lj < NoLand) { Res = FMath::Max(Res, LevelAtT((double)j / n) - Lj); }
		}
		if (Res <= 100.0) { return; }
		const double Plain = PlainOf(C);
		// (As far down as the land at its course and its floodplain's edges lies under it, or the land as far again out
		// does anywhere along it: so the side meets the land within the valley's full width, and never runs on into where
		// the valley fades out, steepening there.)
		auto SlopeBy = [&](double ValleyCm)
		{
			const double Wf = FMath::Max(LandValleyFull * ValleyCm - Plain, 0.1 * ValleyCm);
			double Deficit = Res;
			for (int32 j = 0; j <= n; j += 2)
			{
				if (InLake[First[i] + j]) { continue; }
				const double T = (double)j / n;
				const FVector Mid = M.RiverPoint(C, T);
				const FVector Side = SideOf(C, T, Mid);
				for (const double Fr : { -1.0, 1.0 })
				{
					const FVector Ds = (Mid + Side * (Fr * (Plain + Wf) / M.RadiusCm)).GetSafeNormal();
					if (M.LakeMaskAt(Ds) <= LakeEdge) { Deficit = FMath::Max(Deficit, LevelAtT(T) - DryAt(Ds)); }
				}
			}
			// (The fill starts from the floodplain, its bank over the river's level.)
			Deficit += 0.3 * LandRiverDepthCm(M.DischargeM3s(C)) + 30.0;
			return FMath::Clamp(Deficit / Wf, 0.05, 0.35);
		};
		// (On cells finer than CellsFor's, where a side within its own valley's reach falls 1 in 10 and more, the valley and its
		// side reach as far as on those (FLandModel::ValleyCellCm), marked in the slope's last bit.)
		double S = SlopeBy(LandValleyCellCm(M.RadiusCm, N, M.DischargeM3s(C)));
		const bool bFine = N > FErosionSettings::CellsFor, bWide = bFine && S > 0.1;
		if (bWide) { S = SlopeBy(LandSizedCellCm(M.RadiusCm, N)); }
		const int32 Kept = FMath::Clamp(FMath::RoundToInt32(720.0 * S), 36, 252);
		Records[i] |= (uint64)(bFine ? (Kept & ~1) | (bWide ? 1 : 0) : Kept) << 56;
	}, EParallelForFlags::BackgroundPriority);
	M.RiverKnots = MoveTemp(Records);
	// (No falls at all are kept as none, as the disk reads them.)
	bool bAnyFall = false;
	for (const uint32 Fl : Falls) { bAnyFall |= Fl != 0; }
	if (!bAnyFall) { Falls.Reset(); }
	M.RiverFalls = MoveTemp(Falls);
	M.UpdateWater();

	// ---- how far the land beside each reach stands over its water as kept (FLandModel::RiverGorges) ----
	{
		TArray<uint16> Gorges;
		if (M.bGorges)
		{
			Gorges.SetNumZeroed(NR);
			ParallelFor(NR, [&](int32 i)
			{
				const int32 C = Cells[i], R = M.DownOf(C);
				const FVector2D Ov = GorgeOverOf(C, [&](double T) { return M.RiverLevelAt(C, R, T); });
				Gorges[i] = (uint16)(FMath::Clamp(FMath::RoundToInt32(Ov.X / 1000.0), 0, 255) | (FMath::Clamp(FMath::RoundToInt32(Ov.Y / 1000.0), 0, 255) << 8));
			}, EParallelForFlags::BackgroundPriority);
			bool bAny = false;
			for (const uint16 G : Gorges) { bAny |= G != 0; }
			if (!bAny) { Gorges.Reset(); }
		}
		M.RiverGorges = MoveTemp(Gorges);
	}

	// ---- where each river meets the sea: the delta the sediment it brings grows out into it; or, where its course ends short
	// of the sea, its channel run on across the land to it, and its delta there (each mouth's record and shape, beside its
	// outlet) ----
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
		const int32 NMo = M.MouthCells.Num();
		double LoadRef = 0.0;
		{
			TArray<double> Sorted;
			for (const int32 C : M.MouthCells) { if (Load[C] > 0.0) { Sorted.Add(Load[C]); } }
			Sorted.Sort();
			if (Sorted.Num() > 0) { LoadRef = Sorted[FMath::FloorToInt32(0.95 * (Sorted.Num() - 1))]; }
		}
		// A delta's reach on its sediment: as the sediment its river brings against the most the world's rivers bring (their
		// 95th centile's, out to 12 km on a world the Earth's size, as much the less on a smaller: LandDeltaMaxCm), to the
		// power 0.6, and less where that sea is open to waves (of sixteen bearings from where it meets the coast, those with
		// the sea all the way out 20, 50 and 100 km: the sea takes the more of what it brings); its sediment, what would build
		// a half disc that far out over a sea floor 20 m down. Where the sea it builds into is deep (half its reach out from
		// the coast), it reaches the less (by the root of 20 m over 20 m and that depth). None under ten of its river's
		// widths, or a kilometre: there the sea takes what it brings; nor where its water meets the coast higher than half a
		// metre and 20 cm a kilometre of that reach (falling to the sea down a cliff, it builds nothing at its top). Its
		// apex, where its plain begins: a third of that reach up its course from the coast, but where its water stands no
		// higher than that over the sea.
		const double Rmax = LandDeltaMaxCm(M.RadiusCm, N), HalfMax = LandDeltaHalfMaxCm(M.RadiusCm, N);
		auto SeaAt = [&](const FVector& D) { return SlonkTerrain::SampleStructureHeightCm(Pd, D, 0.0); };
		TArray<uint32> Recs;
		Recs.SetNumZeroed(NMo);
		TArray<TArray<uint8>> Shapes;
		Shapes.SetNum(NMo);
		ParallelFor(NMo, [&](int32 i)
		{
			const int32 C = M.MouthCells[i], R = M.DownOf(C);
			const double Q = M.DischargeM3s(C), Wd = LandRiverWidthCm(Q), Dp = LandRiverDepthCm(Q), Bank = 0.3 * Dp + 30.0;
			// (Where its course meets the coast: the first 256th of its reach over the sea, the land without its water,
			// found by 32nds and then within the one; its cell's own middle may lie over the sea at the full detail.)
			int32 K32 = -1;
			for (int32 k = 0; k <= 32 && K32 < 0; ++k) { if (SeaAt(M.RiverPoint(C, k / 32.0)) < 0.0) { K32 = k; } }
			double Tc = -1.0;
			if (K32 >= 0)
			{
				int32 Kc = 8 * K32;
				for (int32 k = 8 * (K32 - 1) + 1; k < 8 * K32 && K32 > 0; ++k) { if (SeaAt(M.RiverPoint(C, k / 256.0)) < 0.0) { Kc = k; break; } }
				Tc = Kc / 256.0;
			}
			// (Where it meets the sea: there; or, where its course ends short of it, the nearest sea from its end, of 32
			// bearings, as far as its square may reach.)
			const FVector End = M.RiverPoint(C, 1.0);
			FVector Kp = Tc >= 0.0 ? M.RiverPoint(C, Tc) : End, Way = FVector::ZeroVector;
			double ToSea = 0.0;
			if (Tc >= 0.0)
			{
				Way = M.RiverPoint(C, FMath::Min(Tc + 0.01, 1.0)) - M.RiverPoint(C, FMath::Max(Tc - 0.01, 0.0));
			}
			else
			{
				FVector E1, E2;
				LandFrame(End, E1, E2);
				for (double Dc = 5.0e4; Dc <= HalfMax - 3.0e5 && ToSea <= 0.0; Dc += 5.0e4)
				{
					for (int32 b = 0; b < 32; ++b)
					{
						const double Th = b * UE_DOUBLE_PI / 16.0;
						const FVector Hd = E1 * FMath::Cos(Th) + E2 * FMath::Sin(Th);
						const FVector At = (End + Hd * (Dc / M.RadiusCm)).GetSafeNormal();
						if (SeaAt(At) < 0.0) { ToSea = Dc; Kp = At; Way = Hd; break; }
					}
				}
				if (ToSea <= 0.0) { return; }
			}
			Way = (Way - Kp * FVector::DotProduct(Way, Kp)).GetSafeNormal(1.0e-30);
			const FVector Across = FVector::CrossProduct(Kp, Way).GetSafeNormal();
			double R0 = 0.0, Rd = 0.0, Calm = 1.0, Ta = 1.0;
			if (!Way.IsNearlyZero())
			{
				int32 Open = 0;
				for (int32 b = 0; b < 16; ++b)
				{
					const double A = b * UE_DOUBLE_PI / 8.0;
					const FVector Hd = Way * FMath::Cos(A) + Across * FMath::Sin(A);
					bool bOpen = true;
					for (const double Km : { 20.0, 50.0, 100.0 }) { bOpen = bOpen && SeaAt((Kp + Hd * (Km * 1.0e5 / M.RadiusCm)).GetSafeNormal()) < 0.0; }
					Open += bOpen ? 1 : 0;
				}
				Calm = FMath::Clamp(1.0 - 1.4 * Open / 16.0, 0.15, 1.0);
			}
			if (LoadRef > 0.0 && Load[C] > 0.0 && !Way.IsNearlyZero())
			{
				R0 = Rmax * FMath::Pow(FMath::Clamp(Load[C] / LoadRef, 0.0, 1.0), 0.6) * Calm;
				Rd = R0;
				for (int32 It = 0; It < 2; ++It)
				{
					const double Depth = FMath::Max(-SeaAt((Kp + Way * (0.5 * Rd / M.RadiusCm)).GetSafeNormal()), 0.0);
					Rd = R0 * FMath::Sqrt(2000.0 / (2000.0 + Depth));
				}
				const double Most = 50.0 + 2.0e-4 * Rd;
				if (Rd < FMath::Max(10.0 * Wd, 1.0e5) || (Tc >= 0.0 && M.RiverLevelAt(C, R, Tc) > Most)) { R0 = 0.0; Rd = 0.0; }
				else if (Tc >= 0.0)
				{
					Ta = FMath::Max(Tc - 0.35 * Rd / M.RiverReachCm(C), 0.0);
					while (Ta < Tc && M.RiverLevelAt(C, R, Ta) > Most) { Ta += 1.0 / 256.0; }
					Ta = FMath::Min(Ta, Tc);
				}
			}
			// A river that reaches the sea itself and brings too little to build there: nothing to grow. A great one of them
			// (200 m3/s and more), all but level by the sea, meets the sea in an estuary instead: its last reaches widening to
			// the sea as the tides and waves keep its mouth open, its width there three of its own and up to six more as open
			// as the sea is (to a quarter of a cell), the funnel's width falling off upstream over five of those widths (two
			// kilometres to six tenths of a cell, and no more than a third of the way up its mouth's reach and the main
			// stem's above it, where WaterAt reads it: it fades out by three of them); kept as its record (kind 2: the
			// funnel's length in 250 m, where its course meets the coast, its mouth's width in 10 m), with no shape.
			if (R0 <= 0.0 && Tc >= 0.0)
			{
				if (Q >= 200.0 && !Way.IsNearlyZero())
				{
					const double Wm = FMath::Min(Wd * (3.0 + 6.0 * (1.0 - Calm)), 0.25 * CellCm);
					// (Along its course as WaterAt measures it there: by the chord of each reach, its mouth's to the coast.)
					auto ChordOf = [&](int32 X) { return FMath::Acos(FMath::Clamp(FVector::DotProduct(M.RiverPoint(X, 0.0), M.RiverPoint(X, 1.0)), -1.0, 1.0)) * M.RadiusCm; };
					const int32 Up = M.UpOf(C);
					const bool bUp = Up >= 0 && M.IsRiver(Up) && M.Lake[Up] < 100.f && M.DownOf(Up) == C;
					const double ChordC = ChordOf(C), ToCoast = Tc * ChordC, ChordUp = bUp ? ChordOf(Up) : 0.0;
					const double Lc = FMath::Min(FMath::Clamp(5.0 * Wm, 2.0e5, 0.6 * CellCm), (ToCoast + ChordUp) / 3.1);
					// (Only a river all but level by the sea, its water twice the funnel's length up from the coast no more
					// than 3 m over the sea's: the tide reaches up it. A river falling steeply to the sea has none.)
					const double Up2 = 2.0 * Lc;
					const double HeadLevel = Up2 <= ToCoast ? M.RiverLevelAt(C, R, Tc - Up2 / FMath::Max(ChordC, 1.0))
						: (bUp ? M.RiverLevelAt(Up, C, FMath::Clamp(1.0 - (Up2 - ToCoast) / FMath::Max(ChordUp, 1.0), 0.0, 1.0)) : M.RiverLevelAt(C, R, 0.0));
					if (HeadLevel > 300.0 || Lc < 2.5e4) { return; }
					Recs[i] = (uint32)FMath::Clamp(FMath::RoundToInt32(Lc / 2.5e4), 1, 255) | ((uint32)FMath::RoundToInt32(Tc * 255.0) << 8)
						| ((uint32)FMath::Clamp(FMath::RoundToInt32(Wm / 1.0e3), 1, 0x3FFF) << 16) | (2u << 30);
				}
				return;
			}
			// Its square: about where its course meets the coast (or ends), as wide as its delta may reach out from there with
			// room for its front past it (LandShapeMargin), or out to the sea and that past it; 64 cells a side on an
			// Earth-sized world (some 100 m to a kilometre each: a channel's step and its levees no narrower than a cell),
			// fewer only for a square under 2.6 km.
			// (Its delta grows only inside the square less LandShapeMargin's cells to each side, 18 of 64 across: from where it
			// sets out, the coast or the sea its course is run on to, room inside that for its reach half again and more
			// (2.1 of it and 1.6 km, the square's half side, from the coast), or 2.2 km.)
			const double Inside = 1.0 - 2.0 * LandShapeMargin / 64.0;
			double Hs = Tc >= 0.0 ? 2.1 * Rd + 1.6e5 : (ToSea + FMath::Max(Inside * (2.1 * Rd + 1.6e5), 2.2e5)) / Inside;
			Hs = FMath::Min(Hs, HalfMax);
			const int32 HsQ = FMath::Clamp(FMath::CeilToInt32(Hs / 5000.0), 1, 0x3FFF);
			Hs = HsQ * 5000.0;
			const uint32 Rec = (uint32)FMath::RoundToInt32(Ta * 255.0) | ((uint32)(Tc >= 0.0 ? FMath::RoundToInt32(Tc * 255.0) : 255) << 8) | ((uint32)HsQ << 16) | (1u << 30);
			FLandGrowIn In;
			M.DeltaFrame(C, Rec, In.O, In.Ex, In.Ey);
			In.RadiusCm = M.RadiusCm; In.HalfCm = Hs;
			In.G = FMath::Clamp(FMath::CeilToInt32(2.0 * Hs / 8000.0), 16, 64);
			In.Wd = Wd; In.Dp = Dp; In.BankCm = Bank;
			In.Volume = R0 > 0.0 ? 0.5 * UE_DOUBLE_PI * R0 * R0 * 2000.0 : 0.0;
			In.Calm = Calm;
			// (Its plain's height at its apex: its river's floodplain there; where its course ends short of the sea, as high
			// as its water may meet the coast.)
			In.ApexCm = FMath::Max((Tc >= 0.0 ? M.RiverLevelAt(C, R, Ta) : 50.0 + 2.0e-4 * Rd) + Bank, 50.0);
			auto LocalOf = [&](const FVector& D) { const FVector V = D - In.O; return FVector2D(FVector::DotProduct(V, In.Ex), FVector::DotProduct(V, In.Ey)) * M.RadiusCm; };
			// (Its first channel from where it takes its river on: 600 m past the coast, or its course's end.)
			const double Ts = M.TrunkT(C, Rec);
			In.End = LocalOf(M.RiverPoint(C, Ts));
			In.Before = LocalOf(M.RiverPoint(C, Ts - FMath::Clamp(FMath::Max(2.0 * Wd, 2.0e4) / FMath::Max(M.RiverReachCm(C), 1.0), 0.01, 0.1)));
			In.EndLevelCm = M.RiverLevelAt(C, R, Ts);
			In.Seed = (uint32)C * 2246822519u + 0x5bd1e995u;
			LandGrowDelta(In, SeaAt, Shapes[i]);
			Recs[i] = Rec;
		}, EParallelForFlags::BackgroundPriority);
		M.MouthShapes.Init(-1, NMo);
		M.DeltaShapes.Reset();
		for (int32 i = 0; i < NMo; ++i)
		{
			if (((Recs[i] >> 30) & 3) == 2) { M.MouthRecords[i] = Recs[i]; continue; }
			if (Recs[i] == 0 || Shapes[i].Num() == 0) { M.MouthRecords[i] = 0; continue; }
			M.MouthRecords[i] = Recs[i];
			M.MouthShapes[i] = M.DeltaShapes.Num();
			M.DeltaShapes.Append(Shapes[i]);
		}
	}
	// (All made again from what is kept, as a model read back from the disk makes it: the winds of the rivers now known to run
	// into an estuary or a delta's channel, and the cells near water, marked by those winds.)
	M.UpdateWater(false);
}

namespace
{
	constexpr int32 LandSub = FLandModel::ShoreSub, LandSub2 = LandSub * LandSub;
	/** The most cells past its own a lake's flood reads (a long arm of its water up a valley, or low land it runs out over):
	 *  past that it reads no further, and its water stops there. (Of CellsFor's cells: as much land of finer ones.) */
	int32 LandShoreMaxCells(int32 N) { return 4096 * FMath::Max(FMath::Square(N / FErosionSettings::CellsFor), 1); }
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
		// (A closed lake apart from an open one beside it: each its own, so neither's shore takes the other's kind.)
		const bool bKinds = M.LakeKind.Num() == NC;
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
					if (Comp[Nb] < 0 && M.Lake[Nb] >= 100.f && (!bKinds || M.LakeKind[Nb] == M.LakeKind[X])) { Comp[Nb] = Id; Stack.Add(Nb); }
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
		int32 Id, const TArray<int32>& Own, double LevelCm, FLandLakeFlood& Out, bool bThroughSpills = false)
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
						Hs[j * LandSub + i] = (float)FMath::Max(SlonkTerrain::SampleStructureHeightCm(Pd, SlonkTerrain::CubeDir(F, U, V), 0.0), 0.0);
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
					if (Out.Cells.Num() >= Own.Num() + LandShoreMaxCells(N)) { Out.bCapped = true; continue; }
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
			// (Not through a cell a higher lake spills to, unless asked: cut there, that lake would run out lower too.)
			for (int32 Pt = Exit; Pt >= 0; Pt = From[Pt]) { const int32 Cw = Out.Cells[Pt / LandSub2]; if (bThroughSpills || !IsTheirSpill(Cw)) { Out.Way.AddUnique(Cw); } }
		}
		// (Its water: every point it reached under both, all of which it reached before it ran out, if it did.)
		Out.Wet.Init(0ull, Out.Cells.Num());
		const float Top = (float)FMath::Min(Out.Lip, LevelCm);
		for (int32 Pt = 0; Pt < Done.Num(); ++Pt) { if (Done[Pt] && Val[Pt] < Top) { Out.Wet[Pt / LandSub2] |= 1ull << (Pt % LandSub2); } }
	}

	/** Every lake's flood, in parallel; the land each read kept in Points for the next. */
	void LandFloodLakes(const FLandModel& M, const FPlanetTerrainParams& P, FLandShorePoints& Points, TArray<int32>& Comp, TArray<TArray<int32>>& Own,
		TArray<double>& Level, TArray<FLandLakeFlood>& Floods, bool bThroughSpills = false)
	{
		const int32 NC = M.Delta.Num();
		LandLakes(M, Comp, Own, Level);
		if (Points.Slot.Num() != NC) { Points.Slot.Init(-1, NC); Points.Height.Reset(); }
		TSharedRef<FLandModel, ESPMode::ThreadSafe> Worn = MakeShared<FLandModel, ESPMode::ThreadSafe>();
		Worn->N = M.N; Worn->Delta = M.Delta; Worn->Rock = M.Rock; Worn->Mips = M.Mips; Worn->BedBits = M.BedBits; Worn->BedLevels = M.BedLevels; Worn->BedRank = M.BedRank;
		Worn->DeltaStep = M.DeltaStep; Worn->RadiusCm = M.RadiusCm; Worn->bAnyDelta = M.bAnyDelta;
		FPlanetTerrainParams Pd = P;
		Pd.Land = Worn;
		// (Without the small valleys and the ranges' gullies, as the carve.)
		Pd.bSmallValleys = false;
		Floods.Reset();
		Floods.SetNum(Own.Num());
		ParallelFor(Own.Num(), [&](int32 Id) { LandFloodLake(M, Pd, Points, Comp, Id, Own[Id], Level[Id], Floods[Id], bThroughSpills); }, EParallelForFlags::BackgroundPriority);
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

bool SlonkLand::GSheerFalls = true;

bool SlonkLand::GPlainsByRock = true;
bool SlonkLand::GFallCliffs = false;

double SlonkLand::PlainShare(float Hardness, double RiseCm)
{
	if (!GPlainsByRock) { return 1.0; }
	const double Hard = FMath::Clamp((Hardness - 0.25) / 0.65, 0.0, 1.0);
	const double Young = FMath::SmoothStep(4.0e4, 2.5e5, RiseCm);
	return (1.0 - 0.7 * Hard) * (1.0 - 0.6 * Young);
}

int32 FLandModel::RiverCoursePieces(int32 C) const
{
	const int32 OwnI = MouthIndex(C);
	const bool bOwnShape = OwnI >= 0 && MouthShapes.IsValidIndex(OwnI) && MouthShapes[OwnI] >= 0 && MouthTrunkT.IsValidIndex(OwnI);
	return CoursePieces(RiverBend(C), bOwnShape);
}

double SlonkLand::FloorWander(const FVector& Dir, double RadiusCm)
{
	return 1.0 + 0.12 * SlonkTerrain::Noise3(Dir * (RadiusCm / 2.5e5) + FVector(5.3, 8.1, 2.7)) + 0.06 * SlonkTerrain::Noise3(Dir * (RadiusCm / 7.0e4) + FVector(1.7, 3.9, 6.2));
}

double SlonkLand::GorgeLean(double SignedCm, double OffCm, double BeyondCm)
{
	if (BeyondCm <= 0.0) { return SignedCm >= 0.0 ? 1.0 : 0.0; }
	return 0.5 + 0.5 * FMath::Sign(SignedCm) * FMath::Sqrt(FMath::Max(OffCm * OffCm - BeyondCm * BeyondCm, 0.0)) / FMath::Max(OffCm, 1.0);
}

double SlonkLand::MeanderFlatness(double Fall, float Hardness, double RiseCm)
{
	return (1.0 - FMath::SmoothStep(2.0e-4, 2.0e-3, Fall)) * PlainShare(Hardness, RiseCm);
}

double SlonkLand::RiverMeanderCm(const FVector& OnCourse, double RadiusCm, double WidthCm, double Share)
{
	if (Share <= 0.0) { return 0.0; }
	// (Read at fixed widths a factor of root two apart and blended between the two about its own: a noise scaled by the width
	// itself, which changes along the river, would slide under it thousands of wavelengths out from the noise's origin,
	// winding it every hundred metres instead of every eleven widths.)
	const double Class = 2.0 * FMath::Log2(FMath::Max(WidthCm, 100.0) / 1000.0);
	const int32 K0 = FMath::FloorToInt32(Class);
	const double Fk = Class - K0;
	const double Norm = FMath::Sqrt((1.0 - Fk) * (1.0 - Fk) + Fk * Fk);
	auto MeanderAt = [&](int32 K)
	{
		const double ClassWd = 1000.0 * FMath::Pow(2.0, 0.5 * K);
		return SlonkTerrain::Noise3(OnCourse * (RadiusCm / (11.0 * ClassWd)) + FVector(5.1 + 17.3 * K, 9.7 + 4.1 * K, 3.3 + 9.9 * K));
	};
	auto SwingAt = [&](int32 K)
	{
		const double ClassWd = 1000.0 * FMath::Pow(2.0, 0.5 * K);
		return SlonkTerrain::Noise3(OnCourse * (RadiusCm / (40.0 * ClassWd)) + FVector(2.3 + 7.9 * K, 6.1 + 13.7 * K, 8.8 + 3.1 * K));
	};
	const double Wander = 2.4 * WidthCm * Share, Swing = 3.0 * WidthCm * Share;
	return (Wander * ((1.0 - Fk) * MeanderAt(K0) + Fk * MeanderAt(K0 + 1)) + Swing * ((1.0 - Fk) * SwingAt(K0) + Fk * SwingAt(K0 + 1))) / Norm;
}

double FLandModel::RiverMeanderCm(int32 C, double T, double WidthCm, double Fall, uint32 FallWord, double* OutFollow) const
{
	const int32 R = DownOf(C), RR = R >= 0 ? DownOf(R) : -1;
	const bool bStem = RR >= 0 && UpOf(R) == C && (WaterNear[R] & LandRiverBit);
	const int32 NN = N * N, Fc = C / NN, Rr = C - Fc * NN;
	const double ReachCm = FMath::Max((NextPoint(C) - CellDir(Fc, Rr % N, Rr / N)).Size() * RadiusCm, 1.0);
	const double Tn = FMath::Clamp(10.0 * WidthCm / ReachCm, 0.05, 0.4);
	if (OutFollow) { *OutFollow = FMath::SmoothStep(0.0, Tn, T) * FMath::SmoothStep(0.0, Tn, 1.0 - T); }
	const double JoinFade = bStem || RR < 0 ? 1.0 : 1.0 - FMath::SmoothStep(1.0 - Tn, 1.0, T);
	double NearFall = 1.0;
	if (FallWord) { NearFall = FMath::SmoothStep(0.05, 0.15, FMath::Abs(T - (((FallWord >> 8) & 7) + (FallWord & 0xFF) / 256.0) / 8.0)); }
	return SlonkLand::RiverMeanderCm(RiverPoint(C, T), RadiusCm, WidthCm, SlonkLand::MeanderFlatness(Fall, RiverHardness(C, T), RiverRiseCm(C, T)) * JoinFade * NearFall);
}

double SlonkLand::ValleyFloorCm(double WidthCm, double Fall, float Hardness, double RiseCm)
{
	const double Steep = FMath::SmoothStep(5.0e-4, 5.0e-3, Fall);
	if (!GPlainsByRock) { return FMath::Lerp(LandFloodplainCm(WidthCm), 0.5 * WidthCm + FMath::Max(WidthCm, 3000.0), Steep); }
	// (At the least its banks and its width again, 30 m at the least, as a steep river's has always been: past its walls'
	// rounded foot (WaterAt's: a fifth of its floor, 15 m at the least), so its walls begin to rise at its banks, not inside
	// its channel. Its rock and its age narrow a gentle river's floor toward it, and a steep river's not further: narrower,
	// its walls would stand steeper where its valley meets another's.)
	return FMath::Lerp(0.5 * WidthCm + FMath::Max(WidthCm, 3000.0), LandFloodplainCm(WidthCm), (1.0 - Steep) * PlainShare(Hardness, RiseCm));
}

double FLandModel::EstuaryAt(int32 C, double T, double ReachCm, double NextReachCm, uint32& OutRecord) const
{
	OutRecord = 0;
	if (!(WaterNear[C] & LandEstuaryBit)) { return 0.0; }
	const int32 R = DownOf(C), RR = R >= 0 ? DownOf(R) : -1;
	double UpCoast = -1.0;
	const int32 Im = MouthIndex(C);
	if (Im >= 0 && ((MouthRecords[Im] >> 30) & 3) == 2) { OutRecord = MouthRecords[Im]; UpCoast = (((OutRecord >> 8) & 0xFF) / 255.0 - T) * ReachCm; }
	else if (R >= 0 && (RR < 0 || UpOf(R) == C))
	{
		const int32 Ir = MouthIndex(R);
		if (Ir >= 0 && ((MouthRecords[Ir] >> 30) & 3) == 2) { OutRecord = MouthRecords[Ir]; UpCoast = (1.0 - T) * ReachCm + ((OutRecord >> 8) & 0xFF) / 255.0 * NextReachCm; }
	}
	if (OutRecord == 0) { return 0.0; }
	const double Lc = (OutRecord & 0xFF) * 2.5e4, Upw = FMath::Max(UpCoast, 0.0);
	return FMath::Exp(-Upw / Lc) * (1.0 - FMath::SmoothStep(2.0 * Lc, 3.0 * Lc, Upw));
}

double SlonkLand::MouthEndFade(double TrunkT, double WidthCm, double ReachCm, double T)
{
	return 1.0 - FMath::SmoothStep(TrunkT - FMath::Clamp(10.0 * WidthCm / FMath::Max(ReachCm, 1.0), 0.05, 0.4), TrunkT, T);
}

double SlonkLand::InFunnelFade(double Estuary)
{
	return 1.0 - FMath::SmoothStep(0.05, 0.3, Estuary);
}

double SlonkLand::ChannelAcrossCm(double BeyondCm, double LatCm, double WindCm, double Turn)
{
	if (BeyondCm <= 0.0 || WindCm == 0.0) { return FMath::Sqrt(BeyondCm * BeyondCm + FMath::Square(LatCm - WindCm)); }
	const double Out = WindCm > 0.0 ? 1.0 : -1.0, Round = FMath::Clamp(Turn * Out, 0.0, UE_DOUBLE_HALF_PI);
	const double At = FMath::Clamp(FMath::Atan2(BeyondCm, LatCm * Out), 0.0, Round), Wind = FMath::Abs(WindCm);
	return FMath::Sqrt(FMath::Square(BeyondCm - Wind * FMath::Sin(At)) + FMath::Square(LatCm * Out - Wind * FMath::Cos(At)));
}

void FLandModel::UpdateRises()
{
	if (WaterNear.Num() != Delta.Num()) { RiverRises.Reset(); return; }
	// Each river cell's height over its base level: the level of the water its own at last runs out into (the sea's, or a
	// closed lake's or the world's lowest hollow's where it never reaches the sea), in 50 m steps. Each cell is walked down
	// from once, stopping at a cell already known.
	const int32 NC = Delta.Num();
	RiverRises.SetNumZeroed(NumRiverCells);
	{
		TArray<float> Base;
		Base.Init(TNumericLimits<float>::Max(), NC);
		TArray<int32> Path;
		for (int32 C = 0; C < NC; ++C)
		{
			if (!(WaterNear[C] & LandRiverBit) || Base[C] != TNumericLimits<float>::Max()) { continue; }
			Path.Reset();
			int32 X = C;
			float B = Surface[C];
			while (true)
			{
				if (Base[X] != TNumericLimits<float>::Max()) { B = Base[X]; break; }
				Path.Add(X);
				const int32 R = DownOf(X);
				if (R < 0 || Path.Num() > NC) { B = Surface[X]; break; }
				X = R;
			}
			for (const int32 Pi : Path) { Base[Pi] = B; }
		}
		for (int32 C = 0, I = 0; C < NC; ++C)
		{
			if (WaterNear[C] & LandRiverBit) { RiverRises[I++] = (uint8)FMath::Clamp(FMath::RoundToInt32(FMath::Max(Surface[C] - Base[C], 0.f) / 5000.f), 0, 255); }
		}
	}
}

double FLandModel::RiverRiseCm(int32 C, double T) const
{
	auto Of = [this](int32 X) -> double
	{
		if (RiverRises.Num() == 0 || X < 0 || (X >> 6) >= RiverBits.Num()) { return -1.0; }
		const uint64 Word = RiverBits[X >> 6], Bit = 1ull << (X & 63);
		return (Word & Bit) ? RiverRises[RiverRank[X >> 6] + FMath::CountBits64(Word & (Bit - 1))] * 5000.0 : -1.0;
	};
	const double A = Of(C);
	if (A < 0.0) { return 0.0; }
	const double B = Of(DownOf(C));
	return B < 0.0 ? A : FMath::Lerp(A, B, FMath::Clamp(T, 0.0, 1.0));
}

float FLandModel::RiverHardness(int32 C, double T) const
{
	if (Rock.Num() != Delta.Num() || C < 0 || C >= Rock.Num()) { return 0.5f; }
	const double A = SlonkLand::Traits((ERock)Rock[C]).Hardness;
	const int32 R = DownOf(C);
	const double B = R >= 0 && IsRiver(R) ? SlonkLand::Traits((ERock)Rock[R]).Hardness : A;
	return (float)FMath::Lerp(A, B, FMath::Clamp(T, 0.0, 1.0));
}

double SlonkLand::GorgeShape(double PlainCm, double WidthCm, double OverCm, float Hardness, double& OutPlainCm, double& OutSlope, double HoldCm)
{
	const double Fp = LandFloodplainCm(WidthCm);
	const double Gz = FMath::SmoothStep(0.1 * Fp, 0.4 * Fp, OverCm);
	OutSlope = FMath::Lerp(LandValleySlope, FMath::Lerp(0.45, 0.85, FMath::Clamp((Hardness - 0.25) / 0.65, 0.0, 1.0)), Gz);
	// (At the narrowest its banks and as far again as its walls' foot is rounded over (WaterAt's: 15 m at the least on a
	// valley's slope, further as they are steeper), so its walls begin to rise at its banks, not inside its channel.)
	const double Narrow = 0.5 * WidthCm + FMath::Max(0.5 * WidthCm, 1500.0 * OutSlope / LandValleySlope) + FMath::Max(HoldCm, 0.0);
	OutPlainCm = FMath::Lerp(PlainCm, FMath::Min(PlainCm, Narrow), Gz);
	return Gz;
}

int32 SlonkLand::LakeSills(const FLandModel& M, const FPlanetTerrainParams& P, TArray<float>& InOutNotchM, FLandShorePoints& Points, TArray<int32>* OutClosed, bool bThroughSpills,
	const FLakeSillsWays* Ways, FLakeSillsReport* Report)
{
	const int32 NC = M.Delta.Num();
	if (!M.HasWater() || P.bAirless || InOutNotchM.Num() != NC) { return 0; }
	TArray<int32> Comp;
	TArray<TArray<int32>> Own;
	TArray<double> Level;
	TArray<FLandLakeFlood> Floods;
	LandFloodLakes(M, P, Points, Comp, Own, Level, Floods, bThroughSpills);
	// Where a lake stands a quarter metre and more over its lip, its way out notched down to just under it (so its level, on
	// the disk's quarter-metre steps, comes down onto its lip and not over it), for the water's flood alone: the land is as it is.
	// (A cell cut so may lie beside a higher lake, which the water's coarse flood may then let out through it too, lower than
	// the land between them holds it: that lake is left lower than its lip, never over it; a lake held over its lip instead
	// would stand behind a rim.)
	// (How low each lake may stand, m: just under its lip where it stands over it, else its level.)
	auto MayStandM = [&](int32 B) { return (float)((Floods[B].Lip > Level[B] - 25.0 ? Level[B] : FMath::FloorToDouble(Floods[B].Lip / 25.0) * 25.0 - 1.0) / 100.0); };
	// (The most a cell may be notched down to for a lake at a level: what a higher lake beside it, or whose shallow water is
	// over it, may stand at; and that lake.)
	auto HeldAt = [&](int32 X, double ForLevel, int32& OutBy)
	{
		float Most = -TNumericLimits<float>::Max();
		OutBy = -1;
		for (int32 K = 0; K < 8; ++K)
		{
			const int32 B = Comp[M.Neighbour(X, K)];
			if (B >= 0 && Level[B] > ForLevel + 25.0 && MayStandM(B) > Most) { Most = MayStandM(B); OutBy = B; }
		}
		if (Comp[X] < 0 && M.Lake[X] >= 5.f && M.Surface[X] > ForLevel + 25.0 && M.Surface[X] / 100.f > Most) { Most = M.Surface[X] / 100.f; OutBy = NC; }
		return Most;
	};
	int32 Lowered = 0;
	TSet<int32> LetOut;
	for (int32 Id = 0; Id < Floods.Num(); ++Id)
	{
		if (Floods[Id].Lip > Level[Id] - 25.0) { continue; }
		++Lowered;
		const float DownM = (float)((FMath::FloorToDouble(Floods[Id].Lip / 25.0) * 25.0 - 1.0) / 100.0);
		bool bHeld = false;
		for (const int32 X : Floods[Id].Way)
		{
			int32 By = -1;
			const float Most = HeldAt(X, Level[Id], By);
			float To = DownM;
			if (By >= 0 && DownM < Most - 0.25f)
			{
				if (Ways && Ways->bHoldHigher) { To = Most; bHeld = true; }
				else if (By < NC) { LetOut.Add(By); }
			}
			InOutNotchM[X] = FMath::Min(InOutNotchM[X], To);
		}
		if (Report && bHeld) { ++Report->Held; }
		if (OutClosed && M.LakeKind.Num() == NC && M.LakeKind[Own[Id][0]] != 0)
		{
			OutClosed->Append(Own[Id]);
			if (Report) { for (int32 k = 0; k < Own[Id].Num(); ++k) { Report->ClosedLipCm.Add((float)Floods[Id].Lip); } }
		}
	}
	if (Report) { Report->LetOut += LetOut.Num(); }
	return Lowered;
}

void SlonkLand::LakeShores(FLandModel& M, const FPlanetTerrainParams& P, FLandShorePoints& Points)
{
	M.ShoreBits.Reset(); M.ShoreMasks.Reset(); M.ShoreLevels.Reset(); M.ShoreRank.Reset();
	M.ShoreBits2.Reset(); M.ShoreMasks2.Reset(); M.ShoreLevels2.Reset(); M.ShoreRank2.Reset();
	M.ShoreKinds.Reset(); M.ShoreKinds2.Reset();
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
	// (Each lake's kind, its own cells' (FLandModel::LakeKind): a closed basin's salt lake or pan.)
	struct FClaim { int32 C; uint64 Mask; float Level; bool bOwn; uint8 Kind; };
	TArray<FClaim> Claims;
	bool bAnyKind = false;
	for (int32 Id = 0; Id < Floods.Num(); ++Id)
	{
		const FLandLakeFlood& Fl = Floods[Id];
		uint8 Kind = 0;
		if (M.LakeKind.Num() == NC && Own.IsValidIndex(Id)) { for (const int32 C : Own[Id]) { Kind = FMath::Max(Kind, M.LakeKind[C]); } }
		bAnyKind |= Kind != 0;
		for (int32 s = 0; s < Fl.Cells.Num(); ++s) { if (Fl.Wet[s] != 0) { Claims.Add(FClaim{ Fl.Cells[s], Fl.Wet[s], (float)Level[Id], Comp[Fl.Cells[s]] == Id, Kind }); } }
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
		M.ShoreKinds.Add(First.Kind);
		int32 j = k + 1;
		for (; j < Claims.Num() && Claims[j].C == First.C; ++j)
		{
			const uint64 Rest = Claims[j].Mask & ~First.Mask;
			if (Rest == 0 || (M.ShoreBits2[First.C >> 6] & (1ull << (First.C & 63)))) { continue; }
			M.ShoreBits2[First.C >> 6] |= 1ull << (First.C & 63);
			M.ShoreMasks2.Add(Rest);
			M.ShoreLevels2.Add(Claims[j].Level);
			M.ShoreKinds2.Add(Claims[j].Kind);
		}
		k = j;
	}
	// (Where all a record set's lakes are open, no kinds kept for it, as one read back from the disk.)
	auto AllOpen = [](const TArray<uint8>& K) { for (const uint8 X : K) { if (X != 0) { return false; } } return true; };
	if (!bAnyKind || AllOpen(M.ShoreKinds)) { M.ShoreKinds.Reset(); }
	if (!bAnyKind || AllOpen(M.ShoreKinds2)) { M.ShoreKinds2.Reset(); }
	M.UpdateWater();
}
