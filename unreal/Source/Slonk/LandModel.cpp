// Slonk - each world's rock and its stored land model (LandModel.h). (The worlds' worn models are kept on the disk:
// any change to the rock's rules or to how a model is read must raise LandCacheVersion in LandCache.cpp.)

#include "LandModel.h"
#include "PlanetBody.h"
#include "PlanetWeather.h"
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

	/** How many cells in from a face's edge its cubic is blended with the next face's (and the next face's out past it). */
	constexpr double LandSeamCells = 2.0;

	double LandCatmull(double A, double B, double C, double D, double T)
	{
		const double T2 = T * T, T3 = T2 * T;
		return 0.5 * ((-T3 + 2.0 * T2 - T) * A + (3.0 * T3 - 5.0 * T2 + 2.0) * B + (-3.0 * T3 + 4.0 * T2 + T) * C + (T3 - T2) * D);
	}

	/** A province noise of its own seed, a few hundred km across on an Earth, 0..1. */
	double LandProvince(const FPlanetTerrainParams& P, const FVector& Dir, double Freq, const FVector& Salt)
	{
		return FMath::Clamp(0.5 + 0.5 * SlonkTerrain::Fbm(Dir * Freq + P.Seed * 1.7 + Salt, 3, 2.0, 0.5) * 1.6, 0.0, 1.0);
	}

	/**
	 * A direction's (U, V) on one face of the cube-sphere (SlonkTerrain::CubeDir's inverse for that face, as FaceUV's
	 * for the face it falls on), past the face's edge where it lies off it; false where the face is turned away.
	 */
	bool LandFaceUVOn(int32 Face, const FVector& D, double& U, double& V)
	{
		double A, S, T;
		switch (Face)
		{
		case 0: A = D.X; S = D.Y; T = D.Z; break;
		case 1: A = -D.X; S = -D.Y; T = D.Z; break;
		case 2: A = D.Y; S = -D.X; T = D.Z; break;
		case 3: A = -D.Y; S = D.X; T = D.Z; break;
		case 4: A = D.Z; S = D.Y; T = -D.X; break;
		default: A = -D.Z; S = D.Y; T = D.X; break;
		}
		if (A <= 1e-6) { return false; }
		U = FMath::Atan(S / A) * 4.0 / UE_DOUBLE_PI;
		V = FMath::Atan(T / A) * 4.0 / UE_DOUBLE_PI;
		return true;
	}

	/** One level of a model's change: Delta itself, or one of its averages, Nl cells on a face's edge. */
	struct FLandLevel
	{
		const float* D = nullptr;
		int32 Nl = 0;
		int32 Index(int32 F, int32 I, int32 J) const { return (F * Nl + J) * Nl + I; }
		FVector CellDir(int32 F, int32 I, int32 J) const
		{
			return SlonkTerrain::CubeDir(F, -1.0 + (I + 0.5) * 2.0 / Nl, -1.0 + (J + 0.5) * 2.0 / Nl);
		}
	};

	/** The level's change at a direction between the four cells about it on the face it falls on (in the half cell between
	 *  that face's outer cells' middles and its edge, carried on from them in a straight line, not held at their value):
	 *  what a face's cubic reads for its taps past its own edge. */
	double LandBilinear(const FLandLevel& L, const FVector& Dir)
	{
		int32 F = 0; double U = 0.0, V = 0.0;
		SlonkTerrain::FaceUV(Dir, F, U, V);
		const int32 N = L.Nl;
		const double X = (U + 1.0) * 0.5 * N - 0.5, Y = (V + 1.0) * 0.5 * N - 0.5;
		const int32 X0 = FMath::Clamp(FMath::FloorToInt32(X), 0, N - 2), Y0 = FMath::Clamp(FMath::FloorToInt32(Y), 0, N - 2);
		const double Tx = X - X0, Ty = Y - Y0;
		const double A = FMath::Lerp((double)L.D[L.Index(F, X0, Y0)], (double)L.D[L.Index(F, X0 + 1, Y0)], Tx);
		const double B = FMath::Lerp((double)L.D[L.Index(F, X0, Y0 + 1)], (double)L.D[L.Index(F, X0 + 1, Y0 + 1)], Tx);
		return FMath::Lerp(A, B, Ty);
	}

	/** A face's cubic over its cells at (U, V) on it, which may lie a few cells past its edge: there its taps read the next
	 *  face's change where their directions fall. Smooth over the face and that far past it, by itself. */
	double LandFaceCubic(const FLandLevel& L, int32 F, double U, double V)
	{
		const int32 N = L.Nl;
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
				C[a] = bInside || (I >= 0 && I < N && J >= 0 && J < N) ? (double)L.D[L.Index(F, I, J)] : LandBilinear(L, L.CellDir(F, I, J));
			}
			Rows[b] = LandCatmull(C[0], C[1], C[2], C[3], Tx);
		}
		return LandCatmull(Rows[0], Rows[1], Rows[2], Rows[3], Ty);
	}

	/**
	 * The level's change at a direction: its face's cubic, or within LandSeamCells of a face's edge each face's that
	 * reaches it (two along an edge, three at a corner), weighted by a smoothstep of how far inside its own face the
	 * direction lies (from LandSeamCells out past its edge to as far in): a half each on the edge itself, all its own
	 * face's that far in. Each face's cubic is smooth through the band and the weights are, so the faces meet without a
	 * step.
	 */
	double LandLevelAt(const FLandLevel& L, const FVector& Dir)
	{
		int32 F = 0; double U = 0.0, V = 0.0;
		SlonkTerrain::FaceUV(Dir, F, U, V);
		const double In = (1.0 - FMath::Max(FMath::Abs(U), FMath::Abs(V))) * 0.5 * L.Nl;
		if (In >= LandSeamCells) { return LandFaceCubic(L, F, U, V); }
		double Sum = 0.0, W = 0.0;
		for (int32 Fc = 0; Fc < 6; ++Fc)
		{
			double Uf = 0.0, Vf = 0.0;
			if (!LandFaceUVOn(Fc, Dir, Uf, Vf)) { continue; }
			const double InF = (1.0 - FMath::Max(FMath::Abs(Uf), FMath::Abs(Vf))) * 0.5 * L.Nl;
			if (InF <= -LandSeamCells) { continue; }
			const double Wf = FMath::SmoothStep(-LandSeamCells, LandSeamCells, InF);
			Sum += Wf * LandFaceCubic(L, Fc, Uf, Vf);
			W += Wf;
		}
		// (The face it falls on always weighs at least a half.)
		return W > 0.0 ? Sum / W : LandFaceCubic(L, F, U, V);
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
	// Off the face: the direction its middle would have, extended past the edge, falls on the next face. (At the cube's
	// eight corners three faces meet, so a corner cell's diagonal neighbour off both edges is one of its side ones.)
	return CellAt(CellDir(Face, I, J));
}

double FLandModel::DeltaAt(const FVector& Dir, double MinWavelengthCm) const
{
	if (!bAnyDelta || !IsValid()) { return 0.0; }
	// The level whose cells are half the sample's shortest wavelength (its vertices' spacing, for a chunk): finer
	// cells than that would alias into it. Eased between levels, so the change fades with distance, not in steps.
	double Level = 0.0;
	if (MinWavelengthCm > 0.0 && RadiusCm > 0.0 && Mips.Num() > 0)
	{
		const double CellCm = RadiusCm * UE_DOUBLE_PI / (2.0 * N);
		Level = FMath::Clamp(FMath::Log2(MinWavelengthCm / (2.0 * CellCm)), 0.0, (double)Mips.Num());
	}
	const int32 L0 = FMath::FloorToInt32(Level);
	const double T = Level - L0;
	auto LevelOf = [this](int32 L)
	{
		FLandLevel Lv;
		Lv.D = L == 0 ? Delta.GetData() : Mips[L - 1].GetData();
		Lv.Nl = N >> L;
		return Lv;
	};
	const double A = LandLevelAt(LevelOf(L0), Dir);
	return T > 1e-3 && L0 < Mips.Num() ? FMath::Lerp(A, LandLevelAt(LevelOf(L0 + 1), Dir), T) : A;
}

ERock FLandModel::RockAt(const FVector& Dir) const
{
	return IsValid() ? (ERock)Rock[CellAt(Dir)] : ERock::Granite;
}

void FLandModel::SetDelta(TFunctionRef<float(const FVector&)> Fn)
{
	for (int32 F = 0; F < 6; ++F)
	{
		for (int32 J = 0; J < N; ++J)
		{
			for (int32 I = 0; I < N; ++I) { Delta[Index(F, I, J)] = Fn(CellDir(F, I, J)); }
		}
	}
	UpdateMips();
}

void FLandModel::UpdateMips()
{
	bAnyDelta = false;
	for (const float D : Delta) { if (D != 0.f) { bAnyDelta = true; break; } }
	Mips.Reset();
	if (!bAnyDelta || !IsValid()) { return; }
	// Each level a 2 x 2 average of the one before, while a face's edge halves evenly and keeps 4 cells.
	const float* Src = Delta.GetData();
	for (int32 Nl = N; Nl % 2 == 0 && Nl / 2 >= 4; Nl /= 2)
	{
		const int32 Nh = Nl / 2;
		TArray<float>& Dst = Mips.AddDefaulted_GetRef();
		Dst.SetNumUninitialized(6 * Nh * Nh);
		for (int32 F = 0; F < 6; ++F)
		{
			for (int32 J = 0; J < Nh; ++J)
			{
				for (int32 I = 0; I < Nh; ++I)
				{
					const int32 S0 = (F * Nl + 2 * J) * Nl + 2 * I, S1 = S0 + Nl;
					Dst[(F * Nh + J) * Nh + I] = 0.25f * (Src[S0] + Src[S0 + 1] + Src[S1] + Src[S1 + 1]);
				}
			}
		}
		Src = Dst.GetData();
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

ECrust SlonkLand::CrustFor(EPlanetArchetype Archetype, EMoonKind MoonKind)
{
	switch (Archetype)
	{
	case EPlanetArchetype::Mars: case EPlanetArchetype::Venus: return ECrust::Basaltic;
	case EPlanetArchetype::Lava: return ECrust::Volcanic;
	case EPlanetArchetype::Ice: return ECrust::Icy;
	case EPlanetArchetype::Moon: return MoonKind == EMoonKind::Icy ? ECrust::Icy : MoonKind == EMoonKind::Lava ? ECrust::Volcanic : ECrust::Lunar;
	default: return ECrust::Continental;
	}
}

ERock SlonkLand::RockAt(const FPlanetTerrainParams& P, const FVector& Dir, const FPlanetTerrainSample& S)
{
	const double Relief = FMath::Max(P.ReliefCm, 1.0);
	const double H = S.HeightCm / Relief;
	// Provinces of the world's own, two noises a few hundred km across on an Earth.
	const double A = LandProvince(P, Dir, 6.0, FVector(17.3, 4.1, 9.9));
	const double B = LandProvince(P, Dir, 11.0, FVector(3.7, 21.5, 8.2));
	const bool bSeaFloor = S.HeightCm < -0.1 * P.OceanDepthCm;
	// A canyon's wall and a plateau's top show the bed there: shale where it is soft (the beds the field wears to an even
	// slope), sandstone where it stands as a bench and a cliff.
	const bool bSoftBed = SlonkTerrain::StratumHardness(P, S.Stratum) < 0.6;
	switch ((ECrust)P.Crust)
	{
	case ECrust::Basaltic:
		// Basalt plains and volcanoes; layered sediments on its plateaus and in its low basins; salt in a few.
		if (S.Table > 0.5f || S.Wall > 0.3f) { return bSoftBed ? ERock::Shale : ERock::Sandstone; }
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
		// Pale highlands; dark basalt on the maria the field sinks, and on the low ground where none is marked.
		return SlonkTerrain::MariaAt(P, Dir) > 0.25 * FMath::Max((double)P.Maria, 0.01) || (P.Maria <= 0.f && H < 0.12 && A > 0.35)
			? ERock::Basalt : ERock::Anorthosite;
	default:
		break;
	}
	// Continental: basalt under the deep sea; granite in the ranges' cores and the old shields; sandstone on the plateaus
	// and down the canyons' walls, shale in their soft beds; limestone on warm shallow coasts, shale on cool ones; salt
	// on the driest low ground; basalt traps in provinces of their own.
	if (bSeaFloor) { return ERock::Basalt; }
	// (The traps first: a flood basalt lies over whatever was there, the Deccan's over the old shield.)
	if (A > 0.72 && S.Rock < 0.55f) { return ERock::Basalt; }
	if (S.Rock > 0.55f) { return A > 0.8 ? ERock::Basalt : ERock::Granite; }
	if (S.Table > 0.5f || S.Wall > 0.3f) { return bSoftBed ? ERock::Shale : ERock::Sandstone; }
	// Salt where the low ground is the driest of its world (the bottom of the spread its moisture gives it), or dry
	// outright, in provinces of evaporites: a wet world's arid corners as a desert's basins.
	if (H < 0.12 && !S.bWater && B > 0.5)
	{
		const double Dryness = S.Wet / FMath::Max(1.4 * P.Moisture, 0.05);
		if (S.Wet < 0.08f || (Dryness < 0.75 && S.Wet < 0.6f)) { return ERock::Salt; }
	}
	if (H < 0.06) { return SlonkTerrain::SeaTempN(P, Dir) > 0.22 && A > 0.35 ? ERock::Limestone : ERock::Shale; }
	if (B > 0.6) { return ERock::Sandstone; }
	if (B < 0.3) { return ERock::Limestone; }
	return A < 0.4 ? ERock::Granite : ERock::Shale;
}

TSharedRef<FLandModel, ESPMode::ThreadSafe> SlonkLand::Build(const FPlanetTerrainParams& P, int32 N)
{
	TSharedRef<FLandModel, ESPMode::ThreadSafe> M = MakeShared<FLandModel, ESPMode::ThreadSafe>();
	FLandModel& L = M.Get();
	L.N = FMath::Max(N, 4);
	L.RadiusCm = P.RadiusCm;
	L.Delta.SetNumZeroed(6 * L.N * L.N);
	L.Rock.SetNumZeroed(6 * L.N * L.N);
	L.Ground0.SetNumZeroed(6 * L.N * L.N);
	L.Wet.SetNumZeroed(6 * L.N * L.N);
	// Each cell's structure read at the cell's own size, so the noise finer than it does not alias into its rock (the
	// canyons' walls and the plateaus' tops still do: their masks are worked out whole at every scale). Read without the
	// small valleys and the ranges' gullies, as the carve reads it: with them, a model whose cells are finer than the
	// ranges' ridges' floor (an Earth's at 1,024 a face) lost a ridge octave the carve's land keeps.
	const double CellCm = P.RadiusCm * UE_DOUBLE_PI / (2.0 * L.N);
	FPlanetTerrainParams Pf = P;
	Pf.bSmallValleys = false;
	ParallelFor(6 * L.N, [&L, &Pf, CellCm](int32 Row)
	{
		const int32 F = Row / L.N, J = Row % L.N;
		for (int32 I = 0; I < L.N; ++I)
		{
			const FVector D = L.CellDir(F, I, J);
			const FPlanetTerrainSample S = SlonkTerrain::SampleStructure(Pf, D, CellCm);
			L.Rock[L.Index(F, I, J)] = (uint8)SlonkLand::RockAt(Pf, D, S);
			L.Ground0[L.Index(F, I, J)] = (float)S.HeightCm;
			L.Wet[L.Index(F, I, J)] = S.Wet;
		}
	}, EParallelForFlags::BackgroundPriority);
	L.bAnyDelta = false;
	MakeRain(P, L);
	return M;
}

double FLandModel::RainAt(const FVector& Dir) const
{
	if (!HasRain()) { return 1.0; }
	const FVector D = Dir.GetSafeNormal();
	const double Lon = FMath::Atan2(D.Y, D.X), Lat = FMath::Asin(FMath::Clamp(D.Z, -1.0, 1.0));
	const double X = (Lon / UE_DOUBLE_TWO_PI + (Lon < 0.0 ? 1.0 : 0.0)) * RainW - 0.5, Y = FMath::Clamp((Lat / UE_DOUBLE_PI + 0.5) * RainH - 0.5, 0.0, RainH - 1.0);
	const int32 X0 = FMath::FloorToInt32(X), Y0 = FMath::Min(FMath::FloorToInt32(Y), RainH - 2);
	const double Tx = X - X0, Ty = Y - Y0;
	auto V = [this](int32 I, int32 J) { return (double)Rain[J * RainW + ((I % RainW) + RainW) % RainW] / RainScale; };
	return FMath::Lerp(FMath::Lerp(V(X0, Y0), V(X0 + 1, Y0), Tx), FMath::Lerp(V(X0, Y0 + 1), V(X0 + 1, Y0 + 1), Tx), Ty);
}

namespace
{
	/** Whether a world's winds bring its land's rain: a world that lays out its cells, or one held to its star, with air and
	 *  something to fall. */
	bool HasRainWinds(const FPlanetTerrainParams& P)
	{
		return P.bRainWinds && (P.WindCells > 0 || P.Climate == EClimateModel::Locked) && !P.bAirless && P.Moisture > 0.f;
	}
	/** The weather's spec of a world's circulation alone, for its winds without storms. */
	FPlanetWeatherSpec RainWindSpec(const FPlanetTerrainParams& P)
	{
		const bool bLocked = P.Climate == EClimateModel::Locked;
		FPlanetWeatherSpec Spec;
		Spec.Circulation.Cells = bLocked ? 0 : P.WindCells;
		Spec.Circulation.SpinSense = P.WindSense;
		if (bLocked) { Spec.Circulation.SubStellar = P.ClimateAxis.GetSafeNormal(); }
		return Spec;
	}
	/** The wind at the ground of that spec: on a world held to its star the weather's wind is the outflow aloft its clouds
	 *  ride; at the ground the air flows the other way, in toward the star under the rising air, and brings the rain. */
	FVector RainWindOf(const FPlanetWeatherSpec& Spec, const FVector& Dir)
	{
		static const TArray<FWeatherStorm> NoStorms;
		return SlonkWeather::WindAt(Spec, NoStorms, Dir) * (Spec.Circulation.SubStellar.IsNearlyZero() ? 1.0 : -1.0);
	}
}

FVector SlonkLand::RainWindAt(const FPlanetTerrainParams& P, const FVector& Dir)
{
	return HasRainWinds(P) ? RainWindOf(RainWindSpec(P), Dir) : FVector::ZeroVector;
}

void SlonkLand::MakeRain(const FPlanetTerrainParams& P, FLandModel& L)
{
	L.Rain.Reset();
	const bool bLocked = P.Climate == EClimateModel::Locked;
	if (!HasRainWinds(P) || L.Ground0.Num() != 6 * L.N * L.N || L.N <= 0) { return; }
	constexpr int32 W = FLandModel::RainW, H = FLandModel::RainH;
	// The prevailing wind at the ground (RainWindAt), and the circulation's cells, for where its air rises and sinks.
	const FPlanetWeatherSpec Spec = RainWindSpec(P);
	const FPlanetCirculation& Circ = Spec.Circulation;
	auto DirOf = [](double I, double J)
	{
		const double Lon = (I + 0.5) / W * UE_DOUBLE_TWO_PI, Lat = ((J + 0.5) / H - 0.5) * UE_DOUBLE_PI;
		return FVector(FMath::Cos(Lat) * FMath::Cos(Lon), FMath::Cos(Lat) * FMath::Sin(Lon), FMath::Sin(Lat));
	};
	// The land's height on the map, cm, from the nearest cell as baked (the sea's floor under 0).
	TArray<float> Hgt;
	Hgt.SetNumUninitialized(W * H);
	ParallelFor(H, [&](int32 J) { for (int32 I = 0; I < W; ++I) { Hgt[J * W + I] = L.Ground0[L.CellAt(DirOf(I, J))]; } }, EParallelForFlags::BackgroundPriority);
	auto HeightAt = [&](const FVector& D)
	{
		const double Lon = FMath::Atan2(D.Y, D.X), Lat = FMath::Asin(FMath::Clamp(D.Z, -1.0, 1.0));
		const double X = (Lon / UE_DOUBLE_TWO_PI + (Lon < 0.0 ? 1.0 : 0.0)) * W - 0.5, Y = FMath::Clamp((Lat / UE_DOUBLE_PI + 0.5) * H - 0.5, 0.0, H - 1.0);
		const int32 X0 = FMath::FloorToInt32(X), Y0 = FMath::Min(FMath::FloorToInt32(Y), H - 2);
		const double Tx = X - X0, Ty = Y - Y0;
		auto V = [&](int32 I, int32 Jj) { return (double)Hgt[Jj * W + ((I % W) + W) % W]; };
		return FMath::Lerp(FMath::Lerp(V(X0, Y0), V(X0 + 1, Y0), Tx), FMath::Lerp(V(X0, Y0 + 1), V(X0 + 1, Y0 + 1), Tx), Ty);
	};
	// Steps of the map's own spacing at the equator, 32 of them back upwind; moisture lost over land an e-fold in 6,000 km
	// (the land gives much back, as its plants breathe it out) and held under exp(-h / 3 km); the sea fills a third of what
	// is missing each step.
	constexpr int32 Steps = 32;
	const double StepRad = UE_DOUBLE_TWO_PI / W, StepKm = StepRad * L.RadiusCm / 1.0e5;
	const double Keep = FMath::Exp(-StepKm / 6000.0);
	auto Held = [](double HCm) { return FMath::Exp(-FMath::Max(HCm, 0.0) / 3.0e5); };
	// Where the circulation's air rises (the trades' meeting at the equator, the storm tracks), more of what it carries
	// falls; where it sinks (the subtropics, the cold pole, a locked world's far side), less: as the weather lays its
	// clouds out (SlonkWeather::RisingAt), from 1.6 times to 0.4.
	auto RiseAt = [&Circ, bLocked](const FVector& D)
	{
		if (bLocked)
		{
			const double Th = FMath::Acos(FMath::Clamp(FVector::DotProduct(D, Circ.SubStellar), -1.0, 1.0));
			return 2.0 * FMath::Exp(-FMath::Square(Th / 0.95)) - 1.0;
		}
		return (double)SlonkWeather::RisingAt(Circ, FMath::Asin(FMath::Clamp((float)D.Z, -1.f, 1.f)));
	};
	TArray<double> F;
	F.SetNumZeroed(W * H);
	ParallelFor(H, [&](int32 J)
	{
		FVector Path[Steps + 1];
		for (int32 I = 0; I < W; ++I)
		{
			const FVector D0 = DirOf(I, J);
			const double H0 = HeightAt(D0);
			// Five ways back upwind, the wind's own and turned up to 24 degrees either side of it at each step, their air's
			// moisture averaged: the wind wanders, as its waves and storms carry it, so the air reaching a place comes from
			// a spread of places upwind, not a line (one line drew a streak along each parallel the westerlies blew down).
			double QSum = 0.0, LiftSum = 0.0;
			for (int32 Fan = -2; Fan <= 2; ++Fan)
			{
				const double Turn = FMath::DegreesToRadians(12.0 * Fan);
				const double Ct = FMath::Cos(Turn), St = FMath::Sin(Turn);
				Path[0] = D0;
				int32 Np = 1;
				for (; Np <= Steps; ++Np)
				{
					const FVector Pv = Path[Np - 1];
					const FVector Wd = RainWindOf(Spec, Pv);
					if (Wd.SizeSquared() < 1e-12) { break; }
					const FVector Back = -Wd.GetSafeNormal();
					const FVector Way = Back * Ct + FVector::CrossProduct(Pv, Back) * St;
					Path[Np] = (Pv + Way * StepRad).GetSafeNormal();
				}
				// (Down it again from the farthest, the air's moisture carried along. Air off the sea comes in full; air from
				// farther over land than the trace reaches, as dry as some way in.)
				double Q = HeightAt(Path[Np - 1]) <= 0.0 ? 1.0 : 0.7;
				for (int32 k = Np - 2; k >= 0; --k)
				{
					const double Hk = HeightAt(Path[k]);
					if (Hk <= 0.0) { Q += (1.0 - Q) / 3.0; }
					else { Q = FMath::Min(Q * Keep, Held(Hk)); }
				}
				QSum += Q;
				// (Forced up a slope into the wind it gives up more: 1.6 times for a rise of 1.5 km over a step.)
				const double HUp = Np > 1 ? HeightAt(Path[1]) : H0;
				LiftSum += 0.6 * FMath::Clamp((H0 - HUp) / 1.5e5, 0.0, 1.0);
			}
			// (What falls goes as the moisture the air carries and as near it is to what air at the place's height can hold:
			// air come down off a range has been wrung out higher up and warms as it falls, so it rains little in the lee.)
			const double Q = QSum / 5.0, Lift = LiftSum / 5.0;
			const double Humid = FMath::Clamp(Q / Held(H0), 0.0, 1.0);
			F[J * W + I] = Q * Humid * (1.0 + Lift) * (1.0 + 0.6 * RiseAt(D0));
		}
	}, EParallelForFlags::BackgroundPriority);
	// Softened over some 80 km each way on an Earth (a step of the map at the equator, as many of its own across at every
	// latitude), so the turn from one wind to the next is a change of climate, not a line.
	{
		constexpr double Sigma = 1.0;
		TArray<double> T;
		T.SetNumUninitialized(W * H);
		ParallelFor(H, [&](int32 J)
		{
			const double CosLat = FMath::Max(FMath::Cos(((J + 0.5) / H - 0.5) * UE_DOUBLE_PI), 0.02);
			const double Sx = FMath::Min(Sigma / CosLat, W / 8.0);
			const int32 R = FMath::CeilToInt32(3.0 * Sx);
			for (int32 I = 0; I < W; ++I)
			{
				double Sum = 0.0, Ws = 0.0;
				for (int32 d = -R; d <= R; ++d) { const double Wt = FMath::Exp(-0.5 * FMath::Square(d / Sx)); Sum += F[J * W + ((I + d) % W + W) % W] * Wt; Ws += Wt; }
				T[J * W + I] = Sum / Ws;
			}
		}, EParallelForFlags::BackgroundPriority);
		const int32 R = FMath::CeilToInt32(3.0 * Sigma);
		ParallelFor(H, [&](int32 J)
		{
			for (int32 I = 0; I < W; ++I)
			{
				double Sum = 0.0, Ws = 0.0;
				for (int32 d = -R; d <= R; ++d)
				{
					const int32 Jj = J + d;
					if (Jj < 0 || Jj >= H) { continue; }
					const double Wt = FMath::Exp(-0.5 * FMath::Square(d / Sigma));
					Sum += T[Jj * W + I] * Wt; Ws += Wt;
				}
				F[J * W + I] = Sum / Ws;
			}
		}, EParallelForFlags::BackgroundPriority);
	}
	// Its median over the land made 1 (each point by its share of the sphere), so the land's typical place keeps the field's
	// rain: a few soaked coasts would carry a mean, and leave the rest drier than the field's for it.
	TArray<TPair<double, double>> OnLand;
	double Wsum = 0.0;
	for (int32 J = 0; J < H; ++J)
	{
		const double Cw = FMath::Cos(((J + 0.5) / H - 0.5) * UE_DOUBLE_PI);
		for (int32 I = 0; I < W; ++I) { if (Hgt[J * W + I] > 0.f) { OnLand.Emplace(F[J * W + I], Cw); Wsum += Cw; } }
	}
	OnLand.Sort([](const TPair<double, double>& A, const TPair<double, double>& B) { return A.Key < B.Key; });
	double Median = 1.0;
	for (double Acc = 0.0; const TPair<double, double>& Pt : OnLand)
	{
		Acc += Pt.Value;
		if (Acc >= 0.5 * Wsum) { Median = FMath::Max(Pt.Key, 1e-3); break; }
	}
	L.Rain.SetNumUninitialized(W * H);
	for (int32 k = 0; k < W * H; ++k) { L.Rain[k] = (uint8)FMath::Clamp(FMath::RoundToInt32(FMath::Clamp(F[k] / Median, 0.15, 2.5) * FLandModel::RainScale), 0, 255); }
	// And the wetness the model wears with, by it.
	if (L.Wet.Num() == L.Ground0.Num())
	{
		ParallelFor(6 * L.N, [&L](int32 Row)
		{
			const int32 Fc = Row / L.N, J = Row % L.N;
			for (int32 I = 0; I < L.N; ++I) { const int32 C = L.Index(Fc, I, J); L.Wet[C] = (float)FMath::Clamp(L.Wet[C] * L.RainAt(L.CellDir(Fc, I, J)), 0.0, 1.0); }
		}, EParallelForFlags::BackgroundPriority);
	}
}

void SlonkLand::RockShares(const FPlanetTerrainParams& P, int32 Samples, float OutShares[(int32)ERock::Count])
{
	for (int32 r = 0; r < (int32)ERock::Count; ++r) { OutShares[r] = 0.f; }
	const int32 Ns = FMath::Max(Samples, 16);
	const double CellCm = P.RadiusCm * 0.05;
	// (Read off the land as the field makes it, as a model's rock was laid: what has worn it since moves no rock.)
	FPlanetTerrainParams Bare = P;
	Bare.Land.Reset();
	Bare.bSmallValleys = false;
	int32 Land = 0;
	for (int32 i = 0; i < Ns; ++i)
	{
		const double Z = 1.0 - 2.0 * (i + 0.5) / Ns;
		const double Rxy = FMath::Sqrt(FMath::Max(0.0, 1.0 - Z * Z));
		const double Phi = i * 2.399963229728653;
		const FVector D(Rxy * FMath::Cos(Phi), Rxy * FMath::Sin(Phi), Z);
		const FPlanetTerrainSample S = SlonkTerrain::SampleStructure(Bare, D, CellCm);
		if (!P.bAirless && S.HeightCm < 0.0) { continue; }
		OutShares[(int32)RockAt(Bare, D, S)] += 1.f;
		++Land;
	}
	for (int32 r = 0; r < (int32)ERock::Count; ++r) { OutShares[r] /= FMath::Max(Land, 1); }
}
