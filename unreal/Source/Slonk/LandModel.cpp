#include "LandModel.h"
#include "Async/ParallelFor.h"

namespace
{
	const FRockTraits LandRockTraits[(int32)ERock::Count] = {
		{ 0.90f, 38.f, 0.00f, FLinearColor(0.52f, 0.47f, 0.45f), TEXT("granite") },
		{ 0.75f, 35.f, 0.00f, FLinearColor(0.18f, 0.18f, 0.19f), TEXT("basalt") },
		{ 0.45f, 33.f, 0.05f, FLinearColor(0.66f, 0.45f, 0.30f), TEXT("sandstone") },
		{ 0.25f, 28.f, 0.05f, FLinearColor(0.36f, 0.33f, 0.30f), TEXT("shale") },
		{ 0.55f, 36.f, 0.80f, FLinearColor(0.72f, 0.70f, 0.64f), TEXT("limestone") },
		{ 0.15f, 30.f, 1.00f, FLinearColor(0.90f, 0.89f, 0.86f), TEXT("salt") },
		{ 0.35f, 30.f, 0.20f, FLinearColor(0.78f, 0.86f, 0.93f), TEXT("water ice") },
		{ 0.30f, 32.f, 0.10f, FLinearColor(0.85f, 0.75f, 0.20f), TEXT("sulphur") },
		{ 0.85f, 36.f, 0.00f, FLinearColor(0.74f, 0.73f, 0.70f), TEXT("anorthosite") },
	};

	double LandCatmull(double A, double B, double C, double D, double T)
	{
		const double T2 = T * T, T3 = T2 * T;
		return 0.5 * ((-T3 + 2.0 * T2 - T) * A + (3.0 * T3 - 5.0 * T2 + 2.0) * B + (-3.0 * T3 + 4.0 * T2 + T) * C + (T3 - T2) * D);
	}

	/** A province noise, 0..1, of its own seed, a few hundred km across on an Earth. */
	double LandProvince(const FPlanetTerrainParams& P, const FVector& Dir, double Freq, const FVector& Salt)
	{
		return 0.5 + 0.5 * SlonkTerrain::Fbm(Dir * Freq + P.Seed * 1.7 + Salt, 3, 2.0, 0.5) * 1.6;
	}
}

FVector FLandModel::CellDir(int32 Face, int32 I, int32 J) const
{
	const double U = -1.0 + (I + 0.5) * 2.0 / N, V = -1.0 + (J + 0.5) * 2.0 / N;
	return SlonkTerrain::CubeDir(Face, U, V);
}

int32 FLandModel::CellAt(const FVector& Dir) const
{
	int32 F = 0; double U = 0.0, V = 0.0;
	SlonkTerrain::FaceUV(Dir, F, U, V);
	const int32 I = FMath::Clamp(FMath::FloorToInt32((U + 1.0) * 0.5 * N), 0, N - 1);
	const int32 J = FMath::Clamp(FMath::FloorToInt32((V + 1.0) * 0.5 * N), 0, N - 1);
	return Index(F, I, J);
}

int32 FLandModel::CellOff(int32 Face, int32 I, int32 J) const
{
	if (I >= 0 && I < N && J >= 0 && J < N) { return Index(Face, I, J); }
	// Off the face: the direction its middle would have, extended past the edge, falls on the next face.
	return CellAt(CellDir(Face, I, J));
}

double FLandModel::DeltaAt(const FVector& Dir) const
{
	if (!bAnyDelta || !IsValid()) { return 0.0; }
	int32 F = 0; double U = 0.0, V = 0.0;
	SlonkTerrain::FaceUV(Dir, F, U, V);
	const double X = (U + 1.0) * 0.5 * N - 0.5, Y = (V + 1.0) * 0.5 * N - 0.5;
	const int32 X0 = FMath::FloorToInt32(X), Y0 = FMath::FloorToInt32(Y);
	const double Tx = X - X0, Ty = Y - Y0;
	const bool bInside = X0 >= 1 && X0 + 2 < N && Y0 >= 1 && Y0 + 2 < N;
	double Rows[4];
	for (int32 b = 0; b < 4; ++b)
	{
		double C[4];
		for (int32 a = 0; a < 4; ++a)
		{
			const int32 I = X0 - 1 + a, J = Y0 - 1 + b;
			// (A tap off the face's edge is read on the next face where its direction really falls, between that face's
			// cells: the nearest cell there lies up to half a cell off, a jump at the edge.)
			C[a] = bInside || (I >= 0 && I < N && J >= 0 && J < N) ? Delta[Index(F, I, J)] : BilinearAt(CellDir(F, I, J));
		}
		Rows[b] = LandCatmull(C[0], C[1], C[2], C[3], Tx);
	}
	return LandCatmull(Rows[0], Rows[1], Rows[2], Rows[3], Ty);
}

double FLandModel::BilinearAt(const FVector& Dir) const
{
	int32 F = 0; double U = 0.0, V = 0.0;
	SlonkTerrain::FaceUV(Dir, F, U, V);
	const double X = FMath::Clamp((U + 1.0) * 0.5 * N - 0.5, 0.0, (double)(N - 1)), Y = FMath::Clamp((V + 1.0) * 0.5 * N - 0.5, 0.0, (double)(N - 1));
	const int32 X0 = FMath::Min(FMath::FloorToInt32(X), N - 2), Y0 = FMath::Min(FMath::FloorToInt32(Y), N - 2);
	const double Tx = X - X0, Ty = Y - Y0;
	const double A = FMath::Lerp((double)Delta[Index(F, X0, Y0)], (double)Delta[Index(F, X0 + 1, Y0)], Tx);
	const double B = FMath::Lerp((double)Delta[Index(F, X0, Y0 + 1)], (double)Delta[Index(F, X0 + 1, Y0 + 1)], Tx);
	return FMath::Lerp(A, B, Ty);
}

ERock FLandModel::RockAt(const FVector& Dir) const
{
	return IsValid() ? (ERock)Rock[CellAt(Dir)] : ERock::Granite;
}

void FLandModel::SetDelta(TFunctionRef<float(const FVector&)> Fn)
{
	bAnyDelta = false;
	for (int32 F = 0; F < 6; ++F)
	{
		for (int32 J = 0; J < N; ++J)
		{
			for (int32 I = 0; I < N; ++I)
			{
				const float D = Fn(CellDir(F, I, J));
				Delta[Index(F, I, J)] = D;
				bAnyDelta |= D != 0.f;
			}
		}
	}
}

const FRockTraits& SlonkLand::Traits(ERock R)
{
	return LandRockTraits[FMath::Clamp((int32)R, 0, (int32)ERock::Count - 1)];
}

const TCHAR* SlonkLand::CrustName(ECrust C)
{
	switch (C)
	{
	case ECrust::Basaltic: return TEXT("basaltic");
	case ECrust::Volcanic: return TEXT("volcanic");
	case ECrust::Icy: return TEXT("icy");
	case ECrust::Lunar: return TEXT("lunar");
	default: return TEXT("continental");
	}
}

ERock SlonkLand::RockAt(const FPlanetTerrainParams& P, const FVector& Dir, const FPlanetTerrainSample& S)
{
	const double Relief = FMath::Max(P.ReliefCm, 1.0);
	const double H = S.HeightCm / Relief;
	// Provinces of the world's own, three noises a few hundred km across on an Earth (and their own for each).
	const double A = LandProvince(P, Dir, 6.0, FVector(17.3, 4.1, 9.9));
	const double B = LandProvince(P, Dir, 11.0, FVector(3.7, 21.5, 8.2));
	const bool bSeaFloor = S.HeightCm < -0.1 * P.OceanDepthCm;
	switch ((ECrust)P.Crust)
	{
	case ECrust::Basaltic:
		// Basalt plains and volcanoes; layered sediments on its plateaus and in its low basins; salt in a few.
		if (S.Table > 0.5f || S.Wall > 0.3f) { return ERock::Sandstone; }
		if (H < 0.08 && A > 0.62) { return B > 0.7 ? ERock::Salt : ERock::Shale; }
		return ERock::Basalt;
	case ECrust::Volcanic:
		// Fresh basalt; sulphur crusting the low ground round its molten seas and in fields of its own.
		if (H < 0.05 || A > 0.7) { return ERock::Sulphur; }
		return ERock::Basalt;
	case ECrust::Icy:
		// Water ice for bedrock; the rock beneath it showing through in the ranges' cores.
		if (S.Rock > 0.65f && B > 0.5) { return ERock::Granite; }
		return ERock::Ice;
	case ECrust::Lunar:
		// Pale highlands, dark maria in the low basins.
		return H < 0.12 && A > 0.35 ? ERock::Basalt : ERock::Anorthosite;
	default:
		break;
	}
	// Continental: basalt under the deep sea; granite in the ranges' cores and the old shields; sandstone on the plateaus
	// and down the canyons' walls (shale in their soft beds); limestone on warm shallow coasts, shale on cool ones; salt
	// in the dry low basins; basalt traps in provinces of their own.
	if (bSeaFloor) { return ERock::Basalt; }
	// (The traps first: a flood basalt lies over whatever was there, the Deccan's over the old shield.)
	if (A > 0.72 && S.Rock < 0.55f) { return ERock::Basalt; }
	if (S.Rock > 0.55f) { return A > 0.8 ? ERock::Basalt : ERock::Granite; }
	if (S.Table > 0.5f || S.Wall > 0.3f) { return FMath::Frac(S.Stratum * 4.f) > 0.65f ? ERock::Shale : ERock::Sandstone; }
	if (H < 0.06)
	{
		if (S.Wet < 0.15f && !S.bWater && B > 0.55) { return ERock::Salt; }
		return SlonkTerrain::SeaTempN(P, Dir) > 0.22 && A > 0.35 ? ERock::Limestone : ERock::Shale;
	}
	if (B > 0.6) { return ERock::Sandstone; }
	if (B < 0.3) { return ERock::Limestone; }
	return A < 0.4 ? ERock::Granite : ERock::Shale;
}

TSharedRef<FLandModel, ESPMode::ThreadSafe> SlonkLand::Build(const FPlanetTerrainParams& P, int32 N)
{
	TSharedRef<FLandModel, ESPMode::ThreadSafe> M = MakeShared<FLandModel, ESPMode::ThreadSafe>();
	FLandModel& L = M.Get();
	L.N = FMath::Max(N, 4);
	L.Delta.SetNumZeroed(6 * L.N * L.N);
	L.Rock.SetNumZeroed(6 * L.N * L.N);
	L.Ground0.SetNumZeroed(6 * L.N * L.N);
	// Each cell's structure read at the cell's own size, so nothing finer than it aliases into its rock.
	const double CellCm = P.RadiusCm * UE_DOUBLE_PI / (2.0 * L.N);
	ParallelFor(6 * L.N, [&L, &P, CellCm](int32 Row)
	{
		const int32 F = Row / L.N, J = Row % L.N;
		for (int32 I = 0; I < L.N; ++I)
		{
			const FVector D = L.CellDir(F, I, J);
			const FPlanetTerrainSample S = SlonkTerrain::SampleStructure(P, D, CellCm);
			L.Rock[L.Index(F, I, J)] = (uint8)SlonkLand::RockAt(P, D, S);
			L.Ground0[L.Index(F, I, J)] = (float)S.HeightCm;
		}
	}, EParallelForFlags::BackgroundPriority);
	L.bAnyDelta = false;
	return M;
}

void SlonkLand::RockShares(const FPlanetTerrainParams& P, int32 Samples, float OutShares[(int32)ERock::Count])
{
	for (int32 r = 0; r < (int32)ERock::Count; ++r) { OutShares[r] = 0.f; }
	const int32 Ns = FMath::Max(Samples, 16);
	const double CellCm = P.RadiusCm * 0.05;
	int32 Land = 0;
	for (int32 i = 0; i < Ns; ++i)
	{
		const double Z = 1.0 - 2.0 * (i + 0.5) / Ns;
		const double Rxy = FMath::Sqrt(FMath::Max(0.0, 1.0 - Z * Z));
		const double Phi = i * 2.399963229728653;
		const FVector D(Rxy * FMath::Cos(Phi), Rxy * FMath::Sin(Phi), Z);
		const FPlanetTerrainSample S = SlonkTerrain::SampleStructure(P, D, CellCm);
		if (!P.bAirless && S.HeightCm < 0.0) { continue; }
		OutShares[(int32)RockAt(P, D, S)] += 1.f;
		++Land;
	}
	for (int32 r = 0; r < (int32)ERock::Count; ++r) { OutShares[r] /= FMath::Max(Land, 1); }
}
