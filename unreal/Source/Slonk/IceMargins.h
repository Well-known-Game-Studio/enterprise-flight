#pragma once

#include "PlanetTerrain.h"
#include "WorldGenome.h"

namespace SlonkIce
{
	inline bool OpenPack(const FPlanetTerrainParams& P)
	{
		return !P.bBareSphere && !P.bLava && !P.bAirless && P.Climate != EClimateModel::Locked &&
			P.Solvent == static_cast<uint8>(ESolvent::Water) && P.IceCapStart < 1.06f;
	}

	inline bool Offshore(const FPlanetTerrainSample& S)
	{
		return S.bWater && !S.bLakeWater && !S.bModelRiver && S.WaterCm == 0.0 &&
			S.HeightCm < -12000.0 && S.Ice > 0.32f && FMath::Abs(S.RiverS) > 2.f;
	}

	// All levels enumerate the same face lattice. Each centre belongs to
	// exactly one half-open chunk, even when the chunk is smaller than a berg.
	template<typename FVisit>
	void VisitCells(const FPlanetTerrainParams& P, int32 Face, int32 Depth, int64 X, int64 Y, FVisit Visit)
	{
		if (!OpenPack(P)) { return; }
		const int32 Exponent = FMath::Clamp(FMath::RoundToInt32(FMath::Log2(P.RadiusCm * UE_DOUBLE_PI * 0.5 / 1.3e5)), 0, 26);
		if (Depth < Exponent - 4) { return; }
		const double Count = static_cast<double>(1LL << Exponent);
		const double Span = Count / static_cast<double>(1LL << Depth);
		const int32 X1 = FMath::CeilToInt32((X + 1) * Span), Y1 = FMath::CeilToInt32((Y + 1) * Span);
		const uint32 Salt = HashCombineFast(GetTypeHash(P.Seed), GetTypeHash(Face));
		for (int32 J = FMath::FloorToInt32(Y * Span); J < Y1; ++J)
		{
			for (int32 I = FMath::FloorToInt32(X * Span); I < X1; ++I)
			{
				FRandomStream Stream(static_cast<int32>(HashCombineFast(Salt, HashCombineFast(GetTypeHash(I), GetTypeHash(J)))));
				if (Stream.FRand() > 0.37f) { continue; }
				const double U = I + Stream.FRandRange(0.22f, 0.78f), V = J + Stream.FRandRange(0.22f, 0.78f);
				if (U < X * Span || U >= (X + 1) * Span || V < Y * Span || V >= (Y + 1) * Span) { continue; }
				const FVector D = SlonkTerrain::CubeDir(Face, U * (2.0 / Count) - 1.0, V * (2.0 / Count) - 1.0);
				if (FMath::Abs(D.Z) < P.IceCapStart - 0.06) { continue; }
				Visit(D, Stream, P.RadiusCm * UE_DOUBLE_PI * 0.5 / Count);
			}
		}
	}

	// Index each ring once. Smoothing around the ring softens the cut
	// faces while the closely spaced lip and cap preserve their edges.
	template<typename FPoint, typename FTriangle>
	void Berg(const FVector& Up, FRandomStream& Stream, double SpanCm, FPoint Point, FTriangle Triangle)
	{
		// Tabular shelves, tilted wedges and high broken pinnacles. All
		// rings share fracture directions so adjacent facets meet exactly.
		const int32 Type = Stream.RandRange(0, 2);
		constexpr int32 Sides = 28, Rings = 7;
		const double Radius = SpanCm * (0.041 + 0.11 * FMath::Square(Stream.FRand()));
		const double Height = Radius * (Type == 0 ? Stream.FRandRange(0.12f, 0.26f) :
			Type == 1 ? Stream.FRandRange(0.27f, 0.55f) : Stream.FRandRange(0.48f, 0.83f));
		const double Width = Stream.FRandRange(0.32f, 0.86f);
		const FVector Axis = FMath::Abs(Up.X) > 0.95 ? FVector::YAxisVector : FVector::XAxisVector;
		const FVector East = FVector::CrossProduct(Up, Axis).GetSafeNormal().RotateAngleAxis(Stream.FRand() * 360.0, Up);
		const FVector North = FVector::CrossProduct(Up, East);
		// Radial cuts through a calved slab. Keep the same planes through
		// all rings. A cleft and two offset shoulders break up the skyline.
		const double Split = Stream.FRandRange(-0.55f, 0.55f);
		const double Shear = Stream.FRandRange(-0.32f, 0.32f);
		const double Heel = Stream.FRandRange(0.04f, 0.19f);
		FVector Pos[Rings][Sides];
		for (int32 K = 0; K < Sides; ++K)
		{
			const double A = (K + Stream.FRandRange(-0.13f, 0.13f)) * (2.0 * UE_DOUBLE_PI / Sides);
			const double X = FMath::Cos(A), Y = FMath::Sin(A);
			const double Cut = FMath::Max3(FMath::Abs(X), FMath::Abs(Y), 0.67 * FMath::Abs(X - Y));
			const double Break = 1. - FMath::SmoothStep(0.02, 0.31, FMath::Abs(X - Split));
			const double Scale = Stream.FRandRange(0.92f, 1.04f) * (1. - 0.20 * Break) / Cut;
			const FVector Side = (East * (X + Shear * Y) + North * (Width * Y)) * Radius * Scale;
			const double Crest = Type == 0 ? 0.94 + Heel * X : Type == 1 ? 0.75 + 0.54 * X :
				0.94 + 0.28 * X - 0.58 * Break + 0.15 * FMath::Sin(4. * A + Split);
			// Keep the fourth and fifth rings in order even on the low side of a wedge.
			const double Top = Height * FMath::Max(0.22, Crest + Stream.FRandRange(-0.08f, 0.08f));
			Pos[0][K] = Side * 1.09 - Up * FMath::Max(900., Height * 0.52);
			Pos[1][K] = Side * 0.97 + Up * (Height * 0.044);
			Pos[2][K] = Side * 1.04 + Up * (Height * 0.115);
			Pos[3][K] = Side * Stream.FRandRange(0.95f, 1.02f) + Up * (Top * 0.54 + Height * 0.055);
			Pos[4][K] = Side * Stream.FRandRange(0.89f, 0.96f) + Up * (Top * 0.84);
			Pos[5][K] = Side * (Type == 0 ? 0.83 : 0.69) + Up * Top;
			Pos[6][K] = Side * 0.38 + Up * (Type == 2 ? Top * 1.12 : 0.54 * Top + 0.46 * Height);
		}
		const FVector Summit = Up * (Type == 2 ? Height * 0.71 : Height);
		int32 Index[Rings][Sides];
		for (int32 J = 0; J < Rings; ++J)
		{
			for (int32 K = 0; K < Sides; ++K)
			{
				const FVector Around = Pos[J][(K + 1) % Sides] - Pos[J][(K + Sides - 1) % Sides];
				const FVector Rise = (J + 1 < Rings ? Pos[J + 1][K] : Summit) - Pos[FMath::Max(J - 1, 0)][K];
				const FVector Normal = FVector::CrossProduct(Around, Rise).GetSafeNormal();
				Index[J][K] = Point(Pos[J][K], Normal, Height);
			}
		}
		const int32 TopIndex = Point(Summit, Up, Height);
		// Unreal's geometric normal uses (C - A) cross (B - A).
		for (int32 K = 0; K < Sides; ++K)
		{
			const int32 Next = (K + 1) % Sides;
			for (int32 J = 1; J < Rings; ++J)
			{
				Triangle(Index[J-1][K], Index[J][K], Index[J-1][Next]);
				Triangle(Index[J][K], Index[J][Next], Index[J-1][Next]);
			}
			Triangle(Index[Rings-1][K], TopIndex, Index[Rings-1][Next]);
		}
	}
}
