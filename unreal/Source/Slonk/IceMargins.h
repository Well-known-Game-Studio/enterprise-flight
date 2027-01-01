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
		// Tabular shelves, tilted wedges and high broken pinnacles. All
		// rings share fracture directions so adjacent facets meet exactly.
		const int32 Type = Stream.RandRange(0, 2);
		const int32 Sides = Stream.RandRange(10, 16);
		const double Radius = SpanCm * (0.041 + 0.11 * FMath::Square(Stream.FRand()));
		const double Height = Radius * (Type == 0 ? Stream.FRandRange(0.14f, 0.28f) :
			Type == 1 ? Stream.FRandRange(0.34f, 0.64f) : Stream.FRandRange(0.55f, 0.92f));
		const double Width = Stream.FRandRange(0.39f, 0.94f);
		const FVector Axis = FMath::Abs(Up.X) > 0.95 ? FVector::YAxisVector : FVector::XAxisVector;
		const FVector East = FVector::CrossProduct(Up, Axis).GetSafeNormal().RotateAngleAxis(Stream.FRand() * 360.0, Up);
		const FVector North = FVector::CrossProduct(Up, East);
		const double Split = Stream.FRandRange(-0.8f, 0.8f);
		FVector Foot[16], Lip[16], Rim[16], Cap[16], Spine[16];
		for (int32 K = 0; K < Sides; ++K)
		{
			const double A = (K + Stream.FRandRange(-0.21f, 0.21f)) * (2.0 * UE_DOUBLE_PI / Sides);
			const double X = FMath::Cos(A), Y = FMath::Sin(A);
			const double Fault = FMath::Abs(FMath::Sin(2.0 * A + Split));
			const FVector Side = (East * X + North * (Width * Y)) * Radius * Stream.FRandRange(0.76f, 1.11f);
			const double Crown = Type == 0 ? 0.95 + 0.07 * X : Type == 1 ? 0.83 + 0.47 * X : 0.65 + 0.52 * Fault;
			const double Top = Height * Crown;
			Foot[K] = Side * 1.11 - Up * FMath::Max(900.0, Height * 0.45);
			Lip[K] = Side * 1.04 + Up * (Top * 0.1);
			Rim[K] = Side + Up * (Top * Stream.FRandRange(0.26f, 0.54f));
			Cap[K] = Side * (Type == 0 ? 0.93 : 0.76) + Up * (Top * (Type == 2 ? 0.62 : 0.91));
			Spine[K] = Side * (Type == 0 ? 0.62 : 0.39) + Up * Top;
		}
		// Unreal's geometric normal uses (C - A) cross (B - A).
		auto Face = [&](const FVector& A, const FVector& B, const FVector& C)
		{
			Emit(A, C, B, Height);
		};
		for (int32 K = 0; K < Sides; ++K)
		{
			const int32 Next = (K + 1) % Sides;
			auto Strip = [&](const FVector* Low, const FVector* High)
			{
				Face(Low[K], Low[Next], High[K]);
				Face(High[K], Low[Next], High[Next]);
			};
			Strip(Foot, Lip);
			Strip(Lip, Rim);
			Strip(Rim, Cap);
			Strip(Cap, Spine);
			Face(Spine[K], Spine[Next], Up * Height);
		}
	}
}
