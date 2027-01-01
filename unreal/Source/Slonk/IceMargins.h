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

	// A fractured crown over a narrower waterline. Each facet gets a flat
	// normal and a normalized height for the blue ice at its submerged foot.
	template<typename FEmit>
	void Berg(const FVector& Up, FRandomStream& Stream, double SpanCm, FEmit Emit)
	{
		const int32 Sides = Stream.RandRange(6, 10);
		const double Radius = SpanCm * (0.034 + 0.097 * FMath::Square(Stream.FRand()));
		const double Height = Radius * Stream.FRandRange(0.19f, 0.62f);
		const double Width = Stream.FRandRange(0.48f, 0.91f);
		const FVector East = FVector::CrossProduct(Up, FVector::XAxisVector).GetSafeNormal().RotateAngleAxis(Stream.FRand() * 360.0, Up);
		const FVector North = FVector::CrossProduct(Up, East);
		const double Tilt = Stream.FRandRange(-0.36f, 0.36f);
		FVector Foot[10], Rim[10], Cap[10];
		for (int32 K = 0; K < Sides; ++K)
		{
			const double A = (K + Stream.FRandRange(-0.22f, 0.22f)) * (2.0 * UE_DOUBLE_PI / Sides);
			const FVector Side = (East * FMath::Cos(A) + North * (Width * FMath::Sin(A))) * Radius * Stream.FRandRange(0.73f, 1.06f);
			const double Top = Height * (0.85 + Tilt * FMath::Cos(A) + Stream.FRandRange(-0.12f, 0.12f));
			Foot[K] = Side * 1.06 - Up * FMath::Max(900.0, Height * 0.45);
			Rim[K] = Side + Up * Top * Stream.FRandRange(0.4f, 0.82f);
			Cap[K] = Side * Stream.FRandRange(0.64f, 0.91f) + Up * Top;
		}
		// Unreal's geometric normal uses (C - A) cross (B - A).
		auto Face = [&](const FVector& A, const FVector& B, const FVector& C)
		{
			Emit(A, C, B, Height);
		};
		for (int32 K = 0; K < Sides; ++K)
		{
			const int32 Next = (K + 1) % Sides;
			Face(Foot[K], Foot[Next], Rim[K]);
			Face(Rim[K], Foot[Next], Rim[Next]);
			Face(Rim[K], Rim[Next], Cap[K]);
			Face(Cap[K], Rim[Next], Cap[Next]);
			Face(Cap[K], Cap[Next], Up * Height);
		}
	}
}
