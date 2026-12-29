#include "PlanetWeather.h"
#include "LandModel.h"
#include "Async/ParallelFor.h"
#include "Engine/Texture2D.h"
#include "TextureResource.h"
#include "ImageUtils.h"
#include "Misc/FileHelper.h"
#include "UObject/Package.h"

namespace
{
	// Fractal Perlin, roughly -1..1 (the amplitude sum is divided out).
	float WeatherFbm(const FVector& P, int32 Octaves, float Lacunarity = 2.1f, float Gain = 0.5f)
	{
		float Sum = 0.f, Amp = 1.f, Norm = 0.f;
		FVector Q = P;
		for (int32 i = 0; i < Octaves; ++i)
		{
			Sum += Amp * FMath::PerlinNoise3D(Q);
			Norm += Amp;
			Amp *= Gain;
			Q = Q * Lacunarity + FVector(31.7f, 17.3f, 11.9f);
		}
		return Sum / Norm;
	}

	// Mean 0.5, standard deviation Sigma: whatever the noise flavour, the materials' coverage thresholds then mean
	// the same thing on every map.
	/** A field's mean, and the scale that gives it a spread of Sigma about 0.5 (Normalise). */
	void NormStats(const TArray<float>& F, float Sigma, float& OutMean, float& OutK)
	{
		double Mean = 0.0, Sq = 0.0;
		for (float V : F) { Mean += V; Sq += double(V) * V; }
		Mean /= F.Num();
		const double Std = FMath::Sqrt(FMath::Max(Sq / F.Num() - Mean * Mean, 1e-12));
		OutMean = (float)Mean;
		OutK = Sigma / (float)Std;
	}
	/** A field spread Sigma about 0.5, clamped to 0..1. Where Share is given, it is turned in place into how much of each
	 *  value it holds in those units (the value with it, normalised, less the value without it). */
	void Normalise(TArray<float>& F, float Sigma, TArray<float>* Share = nullptr)
	{
		float Mean = 0.f, K = 1.f;
		NormStats(F, Sigma, Mean, K);
		const bool bShare = Share && Share->Num() == F.Num();
		for (int32 I = 0; I < F.Num(); ++I)
		{
			const float V = FMath::Clamp(0.5f + (F[I] - Mean) * K, 0.f, 1.f);
			if (bShare) { (*Share)[I] = V - FMath::Clamp(0.5f + (F[I] - (*Share)[I] - Mean) * K, 0.f, 1.f); }
			F[I] = V;
		}
	}

	uint32 WeatherHash(uint32 A, uint32 B)
	{
		uint32 H = A * 0x9E3779B1u ^ (B + 0x7F4A7C15u + (A << 6) + (A >> 2));
		H = (H ^ (H >> 16)) * 0x85EBCA6Bu; H = (H ^ (H >> 13)) * 0xC2B2AE35u;
		return H ^ (H >> 16);
	}
	float WeatherUnit(uint32 H) { return (H & 0xFFFFFFu) / 16777215.f; }

	FVector WeatherDirAt(float LatRad, float LonRad)
	{
		const float C = FMath::Cos(LatRad);
		return FVector(C * FMath::Cos(LonRad), C * FMath::Sin(LonRad), FMath::Sin(LatRad));
	}

	uint32 SeedHash(const FVector& Seed, double K = 1000.0)
	{
		return WeatherHash((uint32)(int32)(Seed.X * K), WeatherHash((uint32)(int32)(Seed.Y * K), (uint32)(int32)(Seed.Z * K)));
	}

	/** The ground at a direction in the world's own frame, 0 sea to 1 land: off the grid where it has been read (smooth
	 *  across the coasts, so a storm coming ashore wanes as it goes), else off the terrain itself; 0 with no ground. */
	float LandAt(const FPlanetWeatherSpec& Spec, const FWeatherGround* G, const FVector& Dir)
	{
		if (!Spec.bTerrain) { return 0.f; }
		if (G && G->IsValid()) { return G->At(G->Land, Dir); }
		return SlonkTerrain::SampleStructure(Spec.Terrain, Dir, 2.0e7).bWater ? 0.f : 1.f;
	}

	/** A storm's strength through its life: growing to its full by Grow, waning from Fade, gone at the end. */
	float LifeShape(float Age, float Grow, float Fade)
	{
		return FMath::SmoothStep(0.f, Grow, Age) * (1.f - FMath::SmoothStep(Fade, 1.f, Age));
	}

	/** Where a storm born at (Lat0, Lon0) is Age through a life of Life seconds: its latitude Track(age) radians poleward
	 *  of where it was born (Hemi its hemisphere), its longitude carried round by the patterns' drift at the latitudes it
	 *  has passed through (a tropical cyclone west in the trades, then east as it recurves into the westerlies). */
	template <typename FTrack>
	FVector StormAlong(const FPlanetWeatherSpec& Spec, float Lat0, float Lon0, float Hemi, double Life, float Age, FTrack Track)
	{
		const float Travel = (float)(Spec.Circulation.WindRate * Life) * Age;
		const int32 Steps = 8;
		float Lon = Lon0;
		for (int32 k = 0; k < Steps; ++k)
		{
			const float S = (k + 0.5f) / Steps * Age;
			Lon += SlonkWeather::DriftAt(Spec, Lat0 + Hemi * Track(S)) * Travel / Steps;
		}
		return WeatherDirAt(Lat0 + Hemi * Track(Age), Lon);
	}

	/** One storm's place in its round of lives: Slot's lives each Life seconds long, staggered by Offset (0..1) of one,
	 *  the next born as the last dies. Out the life's number and how far through it the storm is at Time. */
	void LifeAt(double Time, double Life, double Offset, uint32& OutLife, float& OutAge)
	{
		const double Clock = Time / Life + Offset;
		const double N = FMath::FloorToDouble(Clock);
		OutLife = (uint32)(int64)N;
		OutAge = (float)FMath::Clamp(Clock - N, 0.0, 1.0);
	}

	/** The storms the circulation breeds at the spec's time, in the world's own frame: the extratropical cyclones along
	 *  each storm track of each hemisphere, spaced round it with a little jitter, and the tropical cyclones born between
	 *  9 and 20 degrees (over the sea, given the ground). Where the weather moves (the circulation's WindRate) each lives
	 *  its few days and is followed by another: a low about four days on an Earth, carried east and a little poleward; a
	 *  tropical cyclone about ten, west and poleward in the trades and recurving east into the westerlies. */
	TArray<FWeatherStorm> WeatherStorms(const FPlanetWeatherSpec& Spec, const FWeatherGround* Ground)
	{
		const FPlanetCirculation& C = Spec.Circulation;
		TArray<FWeatherStorm> Out;
		if (C.Cells <= 0) { return Out; }
		const uint32 S0 = SeedHash(Spec.Seed);
		const bool bMoves = C.WindRate > 0.f;
		const float CellDeg = 90.f / C.Cells;
		uint32 TrackN = 0;
		for (int32 Hemi = -1; Hemi <= 1; Hemi += 2)
		{
			// The storm tracks ride the rising edges between the cells, a little equatorward of them (an Earth's lows run
			// along 45 to 60 degrees, under its polar front).
			for (int32 Edge = 2; Edge < C.Cells && C.Cyclones > 0; Edge += 2, ++TrackN)
			{
				const uint32 ST = WeatherHash(S0, 100u + TrackN);
				const float TrackDeg = Edge * CellDeg * 0.88f;
				const float Phase = WeatherUnit(WeatherHash(ST, 11u)) * 2.f * PI;
				for (int32 i = 0; i < C.Cyclones; ++i)
				{
					// Each low's slot on the track has its lives staggered through the others', so the track always holds
					// lows young and old; each life is born afresh round its own share of the track.
					const uint32 Slot = WeatherHash(ST, 1000u + i);
					const double Life = bMoves ? 1.6 / C.WindRate * FMath::Lerp(0.8, 1.25, (double)WeatherUnit(WeatherHash(Slot, 1u))) : 1.0;
					uint32 N = 0; float Age = 0.45f;
					if (bMoves) { LifeAt(Spec.Time, Life, (i + 0.6 * WeatherUnit(WeatherHash(Slot, 2u))) / C.Cyclones, N, Age); }
					const uint32 Sc = WeatherHash(Slot, N * 2654435761u + 7u);
					const float Lon0 = Phase + (i + (WeatherUnit(WeatherHash(Sc, 12u)) - 0.5f) * 0.5f) * 2.f * PI / C.Cyclones;
					const float Lat0 = FMath::DegreesToRadians(Hemi * (TrackDeg + (WeatherUnit(WeatherHash(Sc, 13u)) - 0.5f) * CellDeg * 0.45f));
					FWeatherStorm St;
					St.Born = WeatherDirAt(Lat0, Lon0);
					St.Centre = bMoves ? StormAlong(Spec, Lat0, Lon0, (float)Hemi, Life, Age, [](float A) { return 0.06f * A; }) : St.Born;
					St.Age = Age;
					St.Strength = bMoves ? LifeShape(Age, 0.25f, 0.65f) : 1.f;
					const float K = St.Strength;
					St.Reach = C.CycloneRadius * FMath::Lerp(0.75f, 1.3f, WeatherUnit(WeatherHash(Sc, 14u))) * 2.f * (0.65f + 0.35f * K);
					St.Wind = FMath::Lerp(1.6f, 2.8f, WeatherUnit(WeatherHash(Sc, 15u))) * K;
					St.Sense = SlonkWeather::StormSense(C, St.Centre);
					St.Boost = FMath::Lerp(0.25f, 0.5f, WeatherUnit(WeatherHash(Sc, 16u))) * K;
					// (Its comma winds round a little as it deepens.)
					St.Phase = WeatherUnit(WeatherHash(Sc, 17u)) * 2.f * PI + St.Sense * 1.2f * Age;
					St.bTropical = false;
					Out.Add(St);
				}
			}
		}
		for (int32 j = 0; j < C.Hurricanes; ++j)
		{
			const uint32 Slot = WeatherHash(S0, 5000u + j);
			const double Life = bMoves ? 4.0 / C.WindRate * FMath::Lerp(0.8, 1.25, (double)WeatherUnit(WeatherHash(Slot, 1u))) : 1.0;
			uint32 N = 0; float Age = 0.3f;
			if (bMoves) { LifeAt(Spec.Time, Life, (j + 0.6 * WeatherUnit(WeatherHash(Slot, 2u))) / C.Hurricanes, N, Age); }
			const uint32 Sc = WeatherHash(Slot, N * 2654435761u + 7u);
			// Born over a warm sea, each slot in its own share of the world's longitudes (so two are seldom born on one
			// sea): a few tries for the sea, which feeds them.
			float Lat0 = 0.f, Lon0 = 0.f, Hemi = 1.f;
			for (int32 Try = 0; Try < 12; ++Try)
			{
				const uint32 Ht = WeatherHash(Sc, 20u + Try);
				Hemi = WeatherUnit(WeatherHash(Ht, 21u)) < 0.5f ? -1.f : 1.f;
				Lat0 = FMath::DegreesToRadians(Hemi * FMath::Lerp(9.f, 20.f, WeatherUnit(WeatherHash(Ht, 22u))));
				Lon0 = (j + 0.15f + 0.7f * WeatherUnit(WeatherHash(Ht, 23u))) * 2.f * PI / C.Hurricanes;
				if (LandAt(Spec, Ground, WeatherDirAt(Lat0, Lon0)) < 0.5f) { break; }
			}
			FWeatherStorm St;
			St.Born = WeatherDirAt(Lat0, Lon0);
			// Slowly poleward in the trades, then faster as it recurves late in its life.
			St.Centre = bMoves ? StormAlong(Spec, Lat0, Lon0, Hemi, Life, Age, [](float A) { return 0.1f * A + 0.38f * FMath::SmoothStep(0.4f, 1.f, A); }) : St.Born;
			St.Age = Age;
			// It wanes ashore, losing the sea that fed it.
			St.Strength = (bMoves ? LifeShape(Age, 0.2f, 0.55f) : 1.f) * (1.f - 0.7f * LandAt(Spec, Ground, St.Centre));
			const float K = St.Strength;
			St.Reach = C.HurricaneRadius * FMath::Lerp(0.8f, 1.25f, WeatherUnit(WeatherHash(Sc, 24u))) * 2.5f * (0.6f + 0.4f * K);
			St.Wind = FMath::Lerp(4.f, 6.f, WeatherUnit(WeatherHash(Sc, 25u))) * K;
			St.Sense = SlonkWeather::StormSense(C, St.Centre);
			St.Boost = 0.6f * K;
			St.Phase = WeatherUnit(WeatherHash(Sc, 26u)) * 2.f * PI + St.Sense * 2.f * Age;
			St.bTropical = true;
			Out.Add(St);
		}
		return Out;
	}
}

TArray<FWeatherStorm> SlonkWeather::Storms(const FPlanetCirculation& C, const FVector& Seed)
{
	FPlanetWeatherSpec Spec;
	Spec.Circulation = C;
	Spec.Seed = Seed;
	return WeatherStorms(Spec, nullptr);
}

TArray<FWeatherStorm> SlonkWeather::Storms(const FPlanetWeatherSpec& Spec)
{
	return WeatherStorms(Spec, Spec.Ground.Get());
}

float FWeatherGround::At(const TArray<float>& G, const FVector& Dd) const
{
	const double U = FMath::Atan2(Dd.Y, Dd.X) / UE_DOUBLE_TWO_PI + 0.5, V = FMath::Acos(FMath::Clamp(Dd.GetSafeNormal().Z, -1.0, 1.0)) / UE_DOUBLE_PI;
	const double X = U * W - 0.5, Y = FMath::Clamp(V * H - 0.5, 0.0, (double)(H - 1));
	const int32 X0 = FMath::FloorToInt32(X), Y0 = FMath::Min(FMath::FloorToInt32(Y), H - 2);
	const float Fx = (float)(X - X0), Fy = (float)(Y - Y0);
	auto At = [&](int32 Xi, int32 Yi) { return G[Yi * W + ((Xi % W) + W) % W]; };
	return FMath::Lerp(FMath::Lerp(At(X0, Y0), At(X0 + 1, Y0), Fx), FMath::Lerp(At(X0, Y0 + 1), At(X0 + 1, Y0 + 1), Fx), Fy);
}

FWeatherGround SlonkWeather::ReadGround(const FPlanetTerrainParams& Terrain, bool bClimate)
{
	FWeatherGround G;
	const int32 GW = FWeatherGround::W, GH = FWeatherGround::H;
	G.Land.SetNumZeroed(GW * GH); G.HeightKm.SetNumZeroed(GW * GH); G.Warm.SetNumZeroed(GW * GH);
	ParallelFor(GH, [&](int32 Row)
	{
		const float Lat = (0.5f - (Row + 0.5f) / GH) * PI;
		for (int32 Col = 0; Col < GW; ++Col)
		{
			const FVector Dg = WeatherDirAt(Lat, ((Col + 0.5f) / GW - 0.5f) * 2.f * PI);
			const FPlanetTerrainSample Sm = SlonkTerrain::SampleStructure(Terrain, Dg, 2.0e7);
			const int32 I = Row * GW + Col;
			G.Land[I] = Sm.bWater ? 0.f : 1.f;
			G.HeightKm[I] = (float)FMath::Max(Sm.HeightCm, 0.0) / 1.0e5f;
			// (A world without a climate reads as neither warm nor cold.)
			G.Warm[I] = bClimate ? (float)SlonkTerrain::TemperatureN(Terrain, Dg, FMath::Max(Sm.HeightCm, 0.0)) : 0.5f;
		}
	}, EParallelForFlags::BackgroundPriority);
	return G;
}

float SlonkWeather::DeckLayerShare(float V)
{
	// (WorldClouds.ush's SlonkDeckLayers: change the two together.) Each layer meets the next over a short blend, so the
	// shares sum to one across it. As shares of the clouds' 8 a km at a Venus's style's density: the lower cloud some 3.5 a
	// km (an optical depth of some 10 through its 3 km, inside the older tabulations' 6 to 12), the middle 2 (12 through 6
	// km), the upper 0.8 (10 through 13 km), the haze 0.03 (some 0.25): some 32 through the column. The middle's, the
	// upper's and the total are this game's choices, each layer thinner a km than the one under it (a modern total is not
	// among the research's sources).
	const auto Rise = [](float A, float B, float X) { return FMath::SmoothStep(A, B, X); };
	const float Lower = Rise(-0.02f, 0.03f, V) * (1.f - Rise(0.12f, 0.16f, V));
	const float Middle = Rise(0.12f, 0.16f, V) * (1.f - Rise(0.39f, 0.43f, V));
	const float Upper = Rise(0.39f, 0.43f, V) * (1.f - Rise(0.9f, 1.04f, V));
	const float Haze = Rise(0.9f, 1.04f, V) * FMath::Exp(-FMath::Max(V - 1.f, 0.f) / 0.3f);
	return 0.44f * Lower + 0.25f * Middle + 0.1f * Upper + 0.004f * Haze;
}

float SlonkWeather::DeckSightKm(float V, float DepthKm, float SigmaPerShare, float Depth, float* OutSigmaMin)
{
	if (OutSigmaMin) { *OutSigmaMin = 0.f; }
	if (DepthKm <= 0.f || SigmaPerShare <= 0.f || Depth <= 0.f || V >= 2.f) { return 0.f; }
	V = FMath::Max(V, 0.f);
	// The thinnest of it under V, down to the base (where a ray falling through it leaves the clouds)...
	float SigmaMin = TNumericLimits<float>::Max();
	const int32 NB = 16;
	for (int32 I = 0; I <= NB; ++I) { SigmaMin = FMath::Min(SigmaMin, DeckLayerShare(V * I / NB) * SigmaPerShare); }
	// ...and over it, up to where the column has gathered Depth: a ray that stays in the band so far gathers Depth within
	// Depth over the thinnest of it.
	const int32 N = 128;
	const float Dv = (2.f - V) / N;
	float Od = 0.f, Gather = 0.f, GatherSigma = 0.f;
	for (int32 I = 0; I < N; ++I)
	{
		const float S = DeckLayerShare(V + (I + 0.5f) * Dv) * SigmaPerShare;
		SigmaMin = FMath::Min(SigmaMin, S);
		Od += S * Dv * DepthKm;
		if (Od >= Depth)
		{
			GatherSigma = SigmaMin;
			Gather = Depth / FMath::Max(SigmaMin, 1.0e-6f);
			break;
		}
	}
	// Or, under where its upper cloud thins (0.9 of its depth), a ray either stays in the deck and gathers Depth within
	// Depth over the thinnest of it to there, or climbs out there, steeply if that is within that, and needs as much more
	// again for every km it then rises through the upper cloud's thinning and the haze's first scale depth (0.44 of the
	// deck's depth: of a Venus's haze's some 0.2 optical depths straight up, all but 0.08) over every km it climbed to get
	// out. Each bound holds by itself, so the nearer serves: in the upper cloud, where the column's own reaches into the
	// haze's thin share and runs out to thousands of km, this one; and the two meet without a step as the camera climbs.
	const float VOut = 0.9f;
	float Climb = 0.f, ClimbSigma = 0.f;
	if (V < VOut)
	{
		ClimbSigma = TNumericLimits<float>::Max();
		for (int32 I = 0; I <= NB; ++I) { ClimbSigma = FMath::Min(ClimbSigma, DeckLayerShare(VOut * I / NB) * SigmaPerShare); }
		Climb = Depth / FMath::Max(ClimbSigma, 1.0e-6f) * (1.f + 0.44f / (VOut - V));
	}
	const bool bClimb = Climb > 0.f && (Gather <= 0.f || Climb < Gather);
	if (OutSigmaMin) { *OutSigmaMin = bClimb ? ClimbSigma : GatherSigma; }
	return bClimb ? Climb : Gather;
}

void SlonkWeather::DeckLayerFrame(float Z, float Drop, float Collar, float& OutTop, float& OutK)
{
	// (WorldClouds.ush's SlonkDeckFrame: change the two together.) The collar's factor at its middle, 3.1, makes a Venus's
	// column there twice the low latitudes' with its deck sunk to 0.64 of their depth.
	const float A = FMath::Abs(FMath::Clamp(Z, -1.f, 1.f));
	OutTop = 1.f - Drop * FMath::SmoothStep(0.766f, 0.985f, A);
	const float LatDeg = FMath::RadiansToDegrees(FMath::Asin(A));
	OutK = 1.f + 2.1f * Collar * FMath::Exp(-FMath::Square((LatDeg - 75.f) / 7.f));
}

void SlonkWeather::DeckPoles(bool bVenus, const FPlanetWeatherSpec& Spec, float& OutDrop, float& OutCollar)
{
	// (Venus's own poles, as Venus Express found them, under the one cell that carries its deck to them: a hazy moon's
	// poles are another matter.)
	const FPlanetCirculation& C = Spec.Circulation;
	const bool bPoles = bVenus && Spec.Zonal <= 0.f && C.Cells == 1 && C.SubStellar.IsNearlyZero();
	OutDrop = bPoles ? 8.f / 22.f : 0.f;
	OutCollar = bPoles ? 1.f : 0.f;
}

FLinearColor SlonkWeather::DeckFaceAt(const FVector& N, float Detail, float CiDev, const FVector& Face, const FVector& Wave, const FVector& Mode, const FVector& SunC)
{
	// (DeckFace.ush's SlonkDeckFace: change the two together.)
	const float S = (float)Face.X;
	if (S <= 0.f) { return FLinearColor(1.f, 1.f, 1.f, 1.f); }
	const FVector Nn = N.GetSafeNormal();
	const float Z = (float)FMath::Clamp(Nn.Z, -1.0, 1.0);
	const float Deg = FMath::RadiansToDegrees(FMath::Asin(FMath::Abs(Z)));
	const float Lon = (float)FMath::Atan2(Nn.Y, Nn.X);
	const float Sense = Mode.Y < 0.0 ? -1.f : 1.f;
	const auto Sq = [](float X) { return X * X; };
	float U = 0.f, Keep = 1.f;
	if (FMath::Abs(Mode.X) > 1.5)
	{
		const float Summer = SunC.Z < 0.0 ? -1.f : 1.f;
		const float Season = FMath::SmoothStep(0.f, 0.1f, (float)(FMath::Abs(SunC.Z) / FMath::Max(SunC.Size(), 1.0e-6)));
		const float T = FMath::Clamp(FMath::Asin(Z) * Summer / 0.4f, -8.f, 8.f);
		U = Season * (-0.25f * FMath::Tanh(T) + 0.6f * FMath::SmoothStep(50.f, 68.f, Deg) * (Z * Summer < 0.f ? 1.f : 0.f));
	}
	else if (Face.Y > 1.5)
	{
		U = 0.4f * FMath::Cos(Deg / 90.f * (float)Face.Y * UE_PI);
	}
	else
	{
		U = 0.2f * (1.f - FMath::SmoothStep(30.f, 50.f, Deg)) - 0.45f * FMath::SmoothStep(42.f, 58.f, Deg) * (1.f - FMath::SmoothStep(80.f, 86.f, Deg))
			- 0.5f * (float)Face.Z * FMath::Exp(-Sq((Deg - 75.f) / 7.f));
		Keep = 1.f - 0.75f * FMath::SmoothStep(58.f, 66.f, Deg);
		const float Lead = Sense * 1.3f * Sq(FMath::Clamp(Deg / 45.f, 0.f, 1.4f));
		const auto Lobe = [](float X, float K, float Off) { return FMath::Pow(0.5f + 0.5f * FMath::Cos(X), K) - Off; };
		const float Stem = FMath::Exp(-Sq(Deg / 20.f)) * Lobe(Lon - (float)Wave.X, 4.f, 0.1875f);
		const float Arms = FMath::Exp(-Sq((Deg - 30.f) / 11.f)) * Lobe(Lon - (float)Wave.X - Lead, 4.f, 0.1875f);
		const float Ross = FMath::Exp(-Sq((Deg - 35.f) / 13.f)) * Lobe(Lon - (float)Wave.Y - Lead, 3.f, 0.375f);
		U += 1.2f * Stem + Arms * (0.35f + 0.65f * (float)Wave.Z) + 0.6f * Ross * (1.f - (float)Wave.Z);
		U += 2.5f * CiDev * FMath::SmoothStep(32.f, 42.f, Deg) * (1.f - FMath::SmoothStep(58.f, 64.f, Deg));
	}
	if (FMath::Abs(Mode.X) < 1.5)
	{
		const float A = 0.44f * Sense;
		const FVector Sd = FVector(SunC.X * FMath::Cos(A) - SunC.Y * FMath::Sin(A), SunC.X * FMath::Sin(A) + SunC.Y * FMath::Cos(A), SunC.Z);
		const float Mot = FMath::SmoothStep(0.42f, 0.9f, (float)FVector::DotProduct(Nn, (Sd + FVector(1.0e-6)).GetSafeNormal()));
		U -= 0.4f * Mot * (Detail - 0.5f);
	}
	U = FMath::Clamp(U, -1.f, 1.f);
	const FVector3f W(0.75f, 0.88f, 1.f);
	const auto F = [&](float Wc) { return (1.f + S * Wc * 0.12f * FMath::Max(-U, 0.f)) / (1.f + S * Wc * 2.f * FMath::Max(U, 0.f)); };
	return FLinearColor(F(W.X), F(W.Y), F(W.Z), Keep);
}

void SlonkWeather::DeckFaceParams(bool bVenus, const FPlanetWeatherSpec& Spec, float Strength, double Time, const FVector& SunC, FVector& OutFace, FVector& OutWave, FVector& OutMode)
{
	const FPlanetCirculation& C = Spec.Circulation;
	float Drop = 0.f, Collar = 0.f;
	DeckPoles(bVenus, Spec, Drop, Collar);
	const bool bOn = Strength > 0.f && Spec.Zonal <= 0.f && C.SubStellar.IsNearlyZero() && C.Cells >= 1;
	OutFace = FVector(bOn ? Strength : 0.f, FMath::Max(C.Cells, 1), Collar);
	// The deck's lap, radians a second over the ground at its equator (signed): its waves ride it, where one cell carries
	// it round.
	const double Lap = C.Cells == 1 && Spec.Superrotation > 0.f ? (double)DriftAt(Spec, 0.f) * (double)C.WindRate : 0.0;
	OutWave = FVector(FMath::Fmod(1.15 * Lap * Time + 1.3, UE_DOUBLE_TWO_PI), FMath::Fmod(0.88 * Lap * Time + 4.1, UE_DOUBLE_TWO_PI),
		0.5 + 0.5 * FMath::Cos(FMath::Abs(Lap) * Time / 9.0));
	OutMode = FVector(bVenus ? 1.0 : (SunC.Z < 0.0 ? -2.0 : 2.0), Lap < 0.0 ? -1.0 : 1.0, 0.0);
}

SlonkWeather::FTerminatorAir SlonkWeather::TerminatorAir(ETerminatorKind Kind, double RadiusKm, double TopKm, double ThickKm, double ScaleHeightKm,
	float DeckK, float HazeK, bool bOzone, double SunRadiusRad)
{
	// Each kind's air and haze over its tops at 550 nm, the haze delta-scaled (what it scatters forward it passes on):
	// an Earth's 0.097 of gas from the sea and its thin upper haze; a lava world's ash and sulphate; a Venus's some 40 mbar
	// of carbon dioxide over its tops at 70 km (scale height some 4.8 km there) and its upper haze of small droplets; a
	// Mars's 6 mbar and its dust (grey, a gentle exponent); a hazy moon's thick tholin haze (taking the blue hard).
	FTerminatorAir A;
	if (Kind == ETerminatorKind::Off) { return A; }
	const double Hs = FMath::Max(ScaleHeightKm, 0.5);
	const double Hk = FMath::Max((double)HazeK, 0.0);
	double TauG = 0.0, TauH = 0.0, Alpha = 1.4, Hg = Hs, Hh = 5.0;
	switch (Kind)
	{
	case ETerminatorKind::Earthlike:
		TauG = 0.097 * FMath::Exp(-TopKm / Hs);
		TauH = (0.03 * FMath::Exp(-TopKm / 3.0) + 0.007) * 0.535 * Hk;
		break;
	case ETerminatorKind::Lava:
		TauG = 0.097 * FMath::Exp(-TopKm / Hs);
		TauH = 0.06 * 0.712 * Hk; Alpha = 0.8; Hh = 6.0;
		break;
	case ETerminatorKind::Venus:
		Hg = 4.8 * Hs / 16.0;
		TauG = 0.0065 * FMath::Exp(-(TopKm - 70.0) / Hg);
		TauH = 0.042 * 0.482 * Hk * FMath::Exp(-(TopKm - 70.0) / 4.0); Alpha = 1.25; Hh = 4.0;
		break;
	case ETerminatorKind::Mars:
		Hg = 10.8 * Hs / 11.0;
		TauG = 0.0025 * FMath::Exp(-TopKm / Hg);
		TauH = 0.5 * 0.539 * Hk * FMath::Exp(-TopKm / Hs); Alpha = 0.4; Hh = Hs;
		break;
	case ETerminatorKind::HazyMoon:
		TauG = 0.001;
		TauH = 0.5 * 0.620 * Hk; Alpha = 2.6; Hh = 65.0 * Hs / 40.0;
		break;
	default: break;
	}
	A.Tau = FVector(TauG, TauH, Alpha);
	// (The floor's shadow eased over the sun's disc and the tops' own relief, some km up and down; a deck's the more, its
	// upper cloud and haze thin enough near its top that the light seeps past its body the longer: a sphere's hard edge
	// drew a Venus's terminator as a cut.)
	A.H = FVector(Hg, Hh, SunRadiusRad + FMath::Lerp(0.01, 0.045, FMath::Clamp((double)DeckK, 0.0, 1.0)));
	const double Floor = RadiusKm + FMath::Clamp((double)DeckK, 0.0, 1.0) * FMath::Max(TopKm - FMath::Max(0.15 * ThickKm, 1.0), 0.0);
	A.R = FVector(RadiusKm + TopKm, Floor, 0.0);
	// (An Earth's ozone, its Chappuis band, some 0.028 at 550 nm in a layer about 25 km up.)
	A.O3 = bOzone && (Kind == ETerminatorKind::Earthlike) ? FVector(0.0282, RadiusKm + 25.0, 0.0) : FVector::ZeroVector;
	A.bOn = true;
	return A;
}

double SlonkWeather::Chapman(double X, double Mu)
{
	// (Terminator.ush's SlonkChapman: change the two together.)
	const auto Up = [](double Xx, double M) { return 1.0 / (0.61 * M + 0.39 * FMath::Sqrt(M * M + 4.185 / Xx)); };
	if (Mu >= 0.0) { return Up(X, Mu); }
	const double S = FMath::Sqrt(1.0 - Mu * Mu), Xt = X * S, Dx = X * Mu * Mu / (1.0 + S);
	return 2.0 * FMath::Sqrt(1.5707963 * Xt) * (1.0 + 0.375 / Xt) * FMath::Exp(FMath::Min(Dx, 80.0)) - Up(X, -Mu);
}

FVector SlonkWeather::TerminatorT(double RKm, double Mu, const FTerminatorAir& Air)
{
	// (Terminator.ush's SlonkTerminatorT: change the two together.)
	if (!Air.bOn) { return FVector(1.0); }
	const FVector KGas(0.52, 1.0, 2.36), KO3(1.7, 1.0, 0.0);
	const double Dz = RKm - Air.R.X, Hg = FMath::Max(Air.H.X, 0.01), Hh = FMath::Max(Air.H.Y, 0.01);
	const FVector Kh(FMath::Exp(-0.162 * Air.Tau.Z), 1.0, FMath::Exp(0.2145 * Air.Tau.Z));
	FVector Tau = KGas * (Air.Tau.X * FMath::Exp(-Dz / Hg) * FMath::Max(Chapman(RKm / Hg, Mu) - Chapman(RKm / Hg, 1.0), 0.0))
		+ Kh * (Air.Tau.Y * FMath::Exp(-Dz / Hh) * FMath::Max(Chapman(RKm / Hh, Mu) - Chapman(RKm / Hh, 1.0), 0.0));
	if (Air.O3.X > 0.0 && RKm < Air.O3.Y)
	{
		const double M = Air.O3.Y / FMath::Sqrt(FMath::Max((Air.O3.Y - RKm) * (Air.O3.Y + RKm) + RKm * RKm * Mu * Mu, 1.0));
		Tau += KO3 * (Air.O3.X * FMath::Max(M - 1.0, 0.0));
	}
	const double MuB = -FMath::Sqrt(FMath::Max((RKm - Air.R.Y) * (RKm + Air.R.Y), 0.0)) / FMath::Max(RKm, 1.0);
	const double Shade = FMath::SmoothStep(MuB - Air.H.Z, MuB + Air.H.Z, Mu);
	return FVector(FMath::Exp(-FMath::Min(Tau.X, 50.0)), FMath::Exp(-FMath::Min(Tau.Y, 50.0)), FMath::Exp(-FMath::Min(Tau.Z, 50.0))) * Shade;
}

float SlonkWeather::DriftAt(const FPlanetWeatherSpec& Spec, float LatitudeRad)
{
	const FPlanetCirculation& C = Spec.Circulation;
	if (!C.SubStellar.IsNearlyZero() || (Spec.Zonal <= 0.f && C.Cells <= 0)) { return 0.f; }
	const float Lat = FMath::Clamp(LatitudeRad, -UE_HALF_PI, UE_HALF_PI);
	// The cells' wind at longitude 0, where east is +Y.
	const float U = (float)SlonkWeather::WindAt(Spec, TArray<FWeatherStorm>(), FVector(FMath::Cos(Lat), 0.f, FMath::Sin(Lat))).Y;
	// The patterns drift at half the wind.
	const float Half = 0.5f * U / FMath::Max(FMath::Cos(Lat), 0.12f);
	// But where one cell reaches from the equator to the poles and the sky is one deck (Spec.Superrotation), the deck
	// superrotates far faster than the air beneath it, as a Venus's does: its cloud top near 100 m/s from its equator to
	// some 50 degrees (94 at low latitudes, 102 in the mid-latitude jet), lapping the world in some 4.5 days, slowing to
	// nothing over the poles; its ground's air some 1 m/s. Its speed, not its angle, held across the latitudes: 2.33 times
	// the cells' wind at the equator (WindAt's 0.7 there), some 7% faster about 45 degrees, falling from 55 to 85. (The
	// rate is the deck's only: the air under it, the showers' and the gusts', keeps the cells' wind.)
	if (Spec.Zonal <= 0.f && C.Cells == 1 && Spec.Superrotation > 0.f)
	{
		const float Deg = FMath::RadiansToDegrees(FMath::Abs(Lat));
		const float Jet = 1.f + 0.08f * FMath::Exp(-FMath::Square((Deg - 45.f) / 15.f));
		const float Fall = 1.f - FMath::SmoothStep(55.f, 85.f, Deg);
		const float Pro = C.SpinSense != 0.f ? C.SpinSense : 1.f;
		const float Deck = Pro * 2.33f * 0.7f * Jet * Fall / FMath::Max(FMath::Cos(Lat), 0.12f);
		return FMath::Clamp(FMath::Lerp(Half, Deck, FMath::Clamp(Spec.Superrotation, 0.f, 1.f)), -3.5f, 3.5f);
	}
	return FMath::Clamp(Half, -3.5f, 3.5f);
}

FVector SlonkWeather::Drifted(const FPlanetWeatherSpec& Spec, const FVector& Dir, float Advect)
{
	if (Advect == 0.f) { return Dir; }
	const float Lat = FMath::Asin(FMath::Clamp((float)Dir.GetSafeNormal().Z, -1.f, 1.f));
	return FQuat(FVector::ZAxisVector, DriftAt(Spec, Lat) * Advect).RotateVector(Dir);
}

double SlonkWeather::LayerLife(const FPlanetWeatherSpec& Spec)
{
	const double R = Spec.Circulation.WindRate;
	return R > 0.0 ? (Spec.Zonal > 0.f ? 1.6 : 0.8) / R : 0.0;
}

FVector SlonkWeather::DetailSeed(int64 Cycle, int32 K)
{
	// (Mixed through the weather's own hash: the engine's GetTypeHash of a small integer is the integer itself, which left
	// each life's seed a hair from the last's, the same detail read again.)
	const uint32 H = WeatherHash(WeatherHash((uint32)(Cycle & 0xFFFFFFFF), (uint32)(Cycle >> 32) + 0x2545F491u), 0xD5u + (uint32)K);
	return FVector(WeatherUnit(WeatherHash(H, 1u)), WeatherUnit(WeatherHash(H, 2u)), WeatherUnit(WeatherHash(H, 3u))) * 8.0;
}

void SlonkWeather::DriftImage(const FPlanetWeatherSpec& Spec, int32 W, int32 H, TArray<FColor>& Out)
{
	Out.SetNumUninitialized(W * H);
	for (int32 Row = 0; Row < H; ++Row)
	{
		const float Lat = (0.5f - (Row + 0.5f) / H) * PI;
		const float E = FMath::Clamp(0.5f + DriftAt(Spec, Lat) / 8.f, 0.f, 1.f);
		const uint32 V = (uint32)FMath::RoundToInt32(E * 65535.f);
		for (int32 Col = 0; Col < W; ++Col) { Out[Row * W + Col] = FColor((uint8)(V >> 8), (uint8)(V & 0xFFu), 0, 255); }
	}
}

FVector SlonkWeather::WindAt(const FPlanetWeatherSpec& Spec, const TArray<FWeatherStorm>& StormList, const FVector& Dir)
{
	const FPlanetCirculation& C = Spec.Circulation;
	const FVector D = Dir.GetSafeNormal();
	const FVector East = FVector::CrossProduct(FVector::ZAxisVector, D).GetSafeNormal(KINDA_SMALL_NUMBER, FVector::YAxisVector);
	const FVector North = FVector::CrossProduct(D, East);
	const float Lat = FMath::Asin(FMath::Clamp((float)D.Z, -1.f, 1.f));
	const float Hemi = Lat >= 0.f ? 1.f : -1.f;
	// Prograde is the way the world turns (a world that does not turn has none: its winds are its star's).
	const float Pro = C.SpinSense != 0.f ? C.SpinSense : 1.f;
	float U = 0.f, V = 0.f;
	FVector Wind = FVector::ZeroVector;
	if (Spec.Zonal > 0.f)
	{
		// A giant's jets alternate between its zones and belts, prograde at the equator.
		const float NB = FMath::Max(Spec.BandScale * 0.45f, 4.f);
		U = FMath::Cos(Lat * NB) * 0.9f;
		Wind = East * (U * Pro);
	}
	else if (!C.SubStellar.IsNearlyZero())
	{
		// Held to its star: the air risen under it flows out over the day side to the far side.
		const FVector Away = -(C.SubStellar - D * FVector::DotProduct(D, C.SubStellar));
		Wind = Away.GetSafeNormal() * 0.6f * (1.f - FMath::Abs((float)FVector::DotProduct(D, C.SubStellar)));
	}
	else if (C.Cells == 1)
	{
		// One cell: the air aloft runs eastward and poleward (the deck itself, where it is one, superrotates over it: DriftAt).
		U = 0.7f * FMath::Cos(Lat);
		V = 0.2f * FMath::Sin(2.f * FMath::Abs(Lat));
		Wind = East * (U * Pro) + North * (V * Hemi);
	}
	else if (C.Cells > 1)
	{
		// The cells' winds: easterly trades blowing in to the equator, rising to the subtropical jet at the first cell's
		// edge; westerlies over each indirect cell; weak easterlies over the other direct cells and the pole.
		const float X = FMath::Abs(Lat) / (UE_HALF_PI / C.Cells);
		const int32 K = FMath::Min(FMath::FloorToInt32(X), C.Cells - 1);
		const float F = X - K;
		if (K == 0) { U = -0.45f * (1.f - FMath::SmoothStep(0.55f, 1.f, F)) + 0.6f * FMath::SmoothStep(0.7f, 1.f, F); V = -0.3f * FMath::Sin(PI * F); }
		// (Each runs on from the one before it at the edge between them: the first westerlies from the subtropical jet,
		// the polar easterlies out of the westerlies, so no wind jumps at a cell's edge.)
		else if (K % 2 == 1) { U = (K == 1 ? 0.6f : 0.6f * FMath::SmoothStep(0.f, 0.35f, F)) + 0.4f * FMath::Sin(PI * F); V = 0.15f * FMath::Sin(PI * F); }
		else { U = 0.6f * (1.f - FMath::SmoothStep(0.f, 0.35f, F)) - 0.3f * FMath::Sin(PI * F); V = -0.15f * FMath::Sin(PI * F); }
		Wind = East * (U * Pro) + North * (V * Hemi);
	}
	// Round each storm the wind turns its way and spirals in, strongest a little out from its middle (in a tropical
	// cyclone's wall), and the storm's own wind takes over from the cells' toward its middle.
	for (const FWeatherStorm& S : StormList)
	{
		const double Cd = FVector::DotProduct(D, S.Centre);
		const float R = (float)FMath::Acos(FMath::Clamp(Cd, -1.0, 1.0)) / FMath::Max(S.Reach, 1e-4f);
		if (R >= 1.f || S.Sense == 0.f || S.Strength <= 0.f) { continue; }
		const FVector Round = FVector::CrossProduct(S.Centre, D).GetSafeNormal() * S.Sense;
		const FVector In = -(D - S.Centre * Cd).GetSafeNormal();
		const float Peak = S.bTropical ? 0.1f : 0.35f;
		const float Prof = (R < Peak ? R / Peak : FMath::Exp(-(R - Peak) * 3.f)) * (1.f - R * R) * FMath::Min(S.Strength, 1.f);
		const float Env = (1.f - FMath::SmoothStep(0.5f, 1.f, R)) * FMath::Min(S.Strength, 1.f);
		Wind = Wind * (1.f - 0.8f * Env) + (Round * 0.94f + In * 0.34f) * (Prof * (S.bTropical ? 1.6f : 1.f));
	}
	return Wind;
}

float SlonkWeather::SpiralArm(float Azimuth, float R, float Sense, int32 Arms, float Tightness, float Phase)
{
	return 0.5f + 0.5f * FMath::Cos(Arms * (Azimuth - Phase + Sense * Tightness * FMath::Loge(FMath::Max(R, 0.01f))));
}

FPlanetCirculation SlonkWeather::Circulate(const FCirculationInput& In)
{
	FPlanetCirculation C;
	const double A = FMath::Max(In.RadiusKm, 100.0) * 1000.0;						// m
	const double Omega = FMath::Abs(FMath::DegreesToRadians(In.SpinDegPerSec));		// rad/s
	C.SpinSense = FMath::IsNearlyZero(In.SpinDegPerSec) ? 0.f : FMath::Sign((float)In.SpinDegPerSec);
	if (In.bGiant)
	{
		// The Rhines scale: eddies grow until the planet's curvature (beta = 2 Omega / a at the equator) stops them, at
		// pi sqrt(2 U / beta) = pi sqrt(U a / Omega) across; so many fit in the quarter turn from the equator to a pole.
		const double U = In.bIceGiant ? 300.0 : 100.0;
		C.Jets = Omega > 0.0 ? (float)FMath::Clamp(0.5 * FMath::Sqrt(A * Omega / U), 1.0, 12.0) : 1.f;
		C.Strength = 1.f;
		C.WindRate = (float)(U / A);
		return C;
	}
	if (In.bLocked && !In.StarBearing.IsNearlyZero())
	{
		// Held to its star the air rises under it and sinks round the far side: one great storm of cloud on the day
		// side, clear air behind (as the circulation models of tidally locked worlds give).
		C.SubStellar = In.StarBearing.GetSafeNormal();
		C.SpinSense = 0.f;
		C.Strength = 0.6f;
		C.WindRate = (float)(20.0 / A);
		return C;
	}
	// The thermal Rossby number, g H (dT/T) / (Omega a)^2: rocky worlds of Earth's density (g as the radius), the depth
	// of the overturning about 1.2 scale heights (10 km on an Earth), a sixth for the contrast from equator to pole.
	const double G = 9.81 * (A / 6.371e6);
	const double H = 1.2 * (In.ScaleHeightKm > 0.f ? In.ScaleHeightKm : 8.5f) * 1000.0;
	const double OmegaA = FMath::Max(Omega * A, 1.0e-3);
	const double Ro = G * H / 6.0 / (OmegaA * OmegaA);
	const double CellRad = FMath::Min(1.91 * FMath::Sqrt(Ro), UE_DOUBLE_HALF_PI);
	// The way to the pole shared out in cells of about that width, odd so the last is a direct cell over the cold pole.
	const double Raw = UE_DOUBLE_HALF_PI / FMath::Max(CellRad, 0.05);
	C.Cells = FMath::Clamp(2 * FMath::RoundToInt((Raw - 1.0) * 0.5) + 1, 1, 5);
	C.Strength = 0.45f;
	// Jets of about 30 m/s over the cells; one cell's winds at twice that (its deck, where it is one, superrotates faster still:
	// DriftAt, near 100 m/s).
	C.WindRate = (float)((C.Cells == 1 ? 60.0 : 30.0) / A);
	// Baroclinic lows along each storm track, as many as the deformation radius fits round it: about six on an Earth,
	// more and smaller the faster and bigger the world.
	if (C.Cells >= 3)
	{
		const double Earth = 7.2921e-5 * 6.371e6;
		C.Cyclones = FMath::Clamp(FMath::RoundToInt(6.0 * OmegaA / Earth), 3, 12);
		C.CycloneRadius = FMath::Clamp(0.16f * 6.f / C.Cyclones, 0.07f, 0.3f);
	}
	// Tropical cyclones need warm seas and the spin to wind them up (none within a few degrees of the equator, none on
	// a world turning too slowly to have more than one cell). Their size is set by the deformation radius at about 15
	// degrees, a few hundred km on an Earth: as an angle, smaller on a big world.
	if (In.bWarmSeas && C.Cells >= 3)
	{
		C.Hurricanes = FMath::RoundToInt(FMath::Lerp(1.f, 4.f, FMath::Clamp(In.Moisture, 0.f, 1.f)));
		C.HurricaneRadius = FMath::Clamp(0.07f * (float)(6.371e6 / A), 0.035f, 0.14f);
	}
	return C;
}

float SlonkWeather::BandScaleForJets(float Jets)
{
	// The masses go as sin(lat x 0.45 BandScale): that many cycles over the quarter turn from the equator to a pole
	// is 0.45 BandScale / 4, one cycle (a zone and a belt) a jet.
	return 4.f * FMath::Max(Jets, 0.5f) / 0.45f;
}

float SlonkWeather::RisingAt(const FPlanetCirculation& C, float LatitudeRad)
{
	if (C.Cells <= 0) { return 0.f; }
	// How many cells out from the equator: rising at the even edges, sinking at the odd ones.
	const float X = FMath::Abs(LatitudeRad) / (UE_HALF_PI / C.Cells);
	// The convergence zone at the equator is narrow, where the trades meet (about 8 degrees either side on an Earth);
	// the storm tracks further out are broad.
	if (X <= 1.f) { return 2.f * FMath::Exp(-FMath::Square(X / 0.3f)) - 1.f; }
	return FMath::Cos(PI * X);
}

float SlonkWeather::StormSense(const FPlanetCirculation& C, const FVector& Centre)
{
	if (C.SpinSense == 0.f || FMath::IsNearlyZero(Centre.Z)) { return 0.f; }
	return C.SpinSense * FMath::Sign((float)Centre.Z);
}

FVector SlonkWeather::Unwind(const FVector& Dir, const FVector& Centre, float Sense, float Wind, float Reach)
{
	const double R = FMath::Acos(FMath::Clamp(FVector::DotProduct(Dir, Centre), -1.0, 1.0));
	if (Sense == 0.f || R >= Reach || Reach <= 0.f) { return Dir; }
	const float T = 1.f - (float)R / Reach;
	return FQuat(Centre, -Sense * Wind * T * T).RotateVector(Dir);
}

FString SlonkWeather::Describe(const FPlanetCirculation& C)
{
	if (C.Jets > 0.f) { return FString::Printf(TEXT("%.1f jets a hemisphere"), C.Jets); }
	if (!C.SubStellar.IsNearlyZero()) { return TEXT("held to its star: the air rises under it"); }
	if (C.Cells <= 0) { return TEXT("no circulation laid out"); }
	return FString::Printf(TEXT("%d cell%s a hemisphere, %d cyclones a storm track, %d tropical cyclone%s"), C.Cells, C.Cells == 1 ? TEXT("") : TEXT("s"),
		C.Cyclones, C.Hurricanes, C.Hurricanes == 1 ? TEXT("") : TEXT("s"));
}

void SlonkWeather::Generate(const FPlanetWeatherSpec& Spec, int32 W, int32 H, TArray<FColor>& Out, TArray<FColor>* OutFlow, FWeatherDebugLayers* OutDebug,
	TArray<FColor>* OutGround)
{
	const int32 N = W * H;
	if (OutDebug)
	{
		OutDebug->Rise.SetNumZeroed(N); OutDebug->Land.SetNumZeroed(N); OutDebug->HeightKm.SetNumZeroed(N); OutDebug->Warm.SetNumZeroed(N);
		OutDebug->bRock = OutDebug->bRock && Spec.bTerrain;
		if (OutDebug->bRock) { OutDebug->Rock.SetNumZeroed(N); } else { OutDebug->Rock.Reset(); }
		OutDebug->Erosion.SetNumZeroed(N); OutDebug->Flow.SetNumZeroed(N); OutDebug->Lake.SetNumZeroed(N);
		OutDebug->bGround = Spec.bTerrain;
		OutDebug->bClimate = Spec.bTerrain && Spec.bClimate;
	}
	TArray<float> Masses, Cells, Type, StormF;
	Masses.SetNumUninitialized(N); Cells.SetNumUninitialized(N); Type.SetNumUninitialized(N); StormF.SetNumZeroed(N);
	// What the ground adds to the masses and the type here, kept apart for the ground layer (OutGround).
	TArray<float> GroundM, GroundT;
	// (And the ground itself, for the clouds' organisation: the share of land and how warm it is, 0.5 with none.)
	TArray<float> GroundLand, GroundWarm;
	if (OutGround)
	{
		GroundM.SetNumZeroed(N); GroundT.SetNumZeroed(N); GroundLand.SetNumZeroed(N);
		GroundWarm.Init(0.5f, N);
	}
	TArray<FVector2f> FlowF;
	TArray<float> Cirrus;
	FlowF.SetNumZeroed(N); Cirrus.SetNumZeroed(N);
	// The ground under the weather (land or sea, its height, how warm it is), off the grid read once for the world, or
	// read here if none was given.
	FWeatherGround Read;
	const FWeatherGround* Ground = nullptr;
	if (Spec.bTerrain)
	{
		if (Spec.Ground.IsValid() && Spec.Ground->IsValid()) { Ground = Spec.Ground.Get(); }
		else { Read = SlonkWeather::ReadGround(Spec.Terrain, Spec.bClimate); Ground = &Read; }
	}
	// The weather is laid out over the ground: each direction of the map, in the cloud shell's frame, is turned onto the
	// ground to find what weather is there now.
	const FQuat ToGround(FVector::ZAxisVector, FMath::DegreesToRadians(Spec.GroundYawDeg));
	const FVector Seed = Spec.Seed;
	const float Scale = FMath::Max(Spec.Scale, 0.5f);
	const float Fronts = FMath::Clamp(Spec.Fronts, 0.f, 1.f);
	const FPlanetCirculation& Circ = Spec.Circulation;
	const bool bLocked = !Circ.SubStellar.IsNearlyZero();
	const float CircIn = Circ.Cells > 0 || bLocked ? FMath::Clamp(Circ.Strength, 0.f, 1.f) : 0.f;
	const TArray<FWeatherStorm> Storms = WeatherStorms(Spec, Ground);
	// Each storm's reach as a cosine, and a frame about its middle to measure the way round it in (east, north).
	TArray<float> StormCos;
	TArray<FVector> StormE, StormN;
	for (const FWeatherStorm& St : Storms)
	{
		StormCos.Add(FMath::Cos(St.Reach));
		const FVector E = FVector::CrossProduct(FVector::ZAxisVector, St.Centre).GetSafeNormal();
		StormE.Add(E);
		StormN.Add(FVector::CrossProduct(St.Centre, E));
	}
	// The weather moves (the spec's time, the circulation's WindRate): the noise its clouds are drawn from is carried
	// round each latitude by the patterns' drift there (DriftAt), in two layers that each live LayerLife and are born
	// again from a fresh seed as they die, half a life apart, crossfaded so that neither's birth nor its death shows and
	// the drift's shear never runs on. The two are summed to keep the noise's spread (a mean of two independent noises
	// is flatter than either), so the thresholds on it mean the same through the crossfade. Still weather has one.
	struct FLayer { float W = 1.f; float Advect = 0.f; FVector Seed = FVector::ZeroVector; };
	FLayer Layers[2];
	int32 NumLayers = 1;
	Layers[0].Seed = Seed;
	const double Life = SlonkWeather::LayerLife(Spec);
	if (Life > 0.0)
	{
		NumLayers = 2;
		const uint32 SH = SeedHash(Seed, 977.0);
		for (int32 k = 0; k < 2; ++k)
		{
			const double Clock = Spec.Time / Life + 0.5 * k;
			const double Cycle = FMath::FloorToDouble(Clock);
			const double F = Clock - Cycle;
			// (Eased in from nothing: a layer nearly gone is left out, what it would add lost in the other, and one coming
			// back in at a fiftieth of its weight stepped the whole map by half a level.)
			const float Tri = (float)(1.0 - FMath::Abs(2.0 * F - 1.0));
			Layers[k].W = Tri * FMath::SmoothStep(0.02f, 0.08f, Tri);
			Layers[k].Advect = (float)(Circ.WindRate * F * Life);
			const uint32 Hs = WeatherHash(WeatherHash(SH, (uint32)(int64)Cycle), 77u + k);
			Layers[k].Seed = Seed + FVector(WeatherUnit(WeatherHash(Hs, 1u)), WeatherUnit(WeatherHash(Hs, 2u)), WeatherUnit(WeatherHash(Hs, 3u))) * 40.f;
		}
	}
	// (A layer nearly gone is left out: what it would add is lost in the other.)
	float WSum = 0.f, WSq = 0.f;
	for (int32 k = 0; k < NumLayers; ++k) { if (Layers[k].W > 0.f) { WSum += Layers[k].W; WSq += Layers[k].W * Layers[k].W; } }
	const float Spread = 1.f / FMath::Sqrt(FMath::Max(WSq, 1e-6f));
	const float Share = 1.f / FMath::Max(WSum, 1e-6f);
	// The drift, by latitude, looked up between its entries.
	const int32 NT = 512;
	TArray<float> DriftTab;
	DriftTab.SetNumUninitialized(NT + 1);
	for (int32 i = 0; i <= NT; ++i) { DriftTab[i] = SlonkWeather::DriftAt(Spec, (i / (float)NT - 0.5f) * PI); }
	// Where what is at Dl now was when the layer was born: carried back round its latitude.
	auto Carry = [&](const FVector& Dl, float Advect) -> FVector
	{
		if (Advect == 0.f) { return Dl; }
		const float X = (FMath::Asin(FMath::Clamp((float)Dl.Z, -1.f, 1.f)) / PI + 0.5f) * NT;
		const int32 I0 = FMath::Clamp(FMath::FloorToInt32(X), 0, NT - 1);
		const float Ang = -FMath::Lerp(DriftTab[I0], DriftTab[I0 + 1], FMath::Clamp(X - I0, 0.f, 1.f)) * Advect;
		const float Ca = FMath::Cos(Ang), Sa = FMath::Sin(Ang);
		return FVector(Dl.X * Ca - Dl.Y * Sa, Dl.X * Sa + Dl.Y * Ca, Dl.Z);
	};
	// The world's storms, of its kind (the map's alpha): how much of the places they could be they are, as a threshold on
	// the clusters' noise; and an ash world's vents, each trailing a plume downwind.
	const EStormKind Kind = Spec.StormAmount > 0.f ? Spec.Storms : EStormKind::None;
	const float Amount = FMath::Clamp(Spec.StormAmount, 0.f, 1.f);
	const float Thr = FMath::Lerp(0.7f, 0.5f, Amount);
	struct FVent { FVector At, Down, Across; float Length, Width; };
	TArray<FVent> Vents;
	if (Kind == EStormKind::Ash)
	{
		uint32 S = WeatherHash((uint32)(int32)(Seed.X * 977.0), WeatherHash((uint32)(int32)(Seed.Y * 977.0), (uint32)(int32)(Seed.Z * 977.0) + 71u));
		const int32 NV = 4 + FMath::RoundToInt(Amount * 6.f);
		for (int32 v = 0; v < NV; ++v)
		{
			const float Lat = FMath::Asin(WeatherUnit(S = WeatherHash(S, 31u)) * 1.6f - 0.8f), Lon = WeatherUnit(S = WeatherHash(S, 32u)) * 2.f * PI;
			FVent V;
			V.At = WeatherDirAt(Lat, Lon);
			const FVector E = FVector::CrossProduct(FVector::ZAxisVector, V.At).GetSafeNormal(), Nn = FVector::CrossProduct(V.At, E);
			// Carried east or west by the wind, a little off the parallel, and swinging slowly as the winds change.
			const float Swing = Life > 0.0 ? 0.3f * FMath::Sin((float)FMath::Fmod(Spec.Time / Life * 0.8, 1.0) * 2.f * PI + v * 2.4f) : 0.f;
			// (The side is drawn first: that is the order the Windows compiler gave these two when they stood in one line,
			// and the worlds seen so far were made with it.)
			const float Side = WeatherUnit(S = WeatherHash(S, 34u)) < 0.5f ? 0.f : PI;
			const float Turn = (WeatherUnit(S = WeatherHash(S, 33u)) - 0.5f) * 0.6f + Side + Swing;
			V.Down = E * FMath::Cos(Turn) + Nn * FMath::Sin(Turn);
			V.Across = FVector::CrossProduct(V.At, V.Down);
			V.Length = FMath::Lerp(0.2f, 0.5f, WeatherUnit(S = WeatherHash(S, 35u)));
			V.Width = FMath::Lerp(0.03f, 0.06f, WeatherUnit(S = WeatherHash(S, 36u)));
			Vents.Add(V);
		}
	}
	ParallelFor(H, [&](int32 Row)
	{
		const float Lat = (0.5f - (Row + 0.5f) / H) * PI;			// +90 at the top row
		const float CosLat = FMath::Cos(Lat), SinLat = FMath::Sin(Lat);
		for (int32 Col = 0; Col < W; ++Col)
		{
			const float Lon = ((Col + 0.5f) / W - 0.5f) * 2.f * PI;
			// This texel's direction on the ground (the map's own turned onto it).
			const FVector D0 = ToGround.RotateVector(FVector(CosLat * FMath::Cos(Lon), CosLat * FMath::Sin(Lon), SinLat));
			const int32 I = Row * W + Col;
			// The storms wind the weather up about their middles: the noise below is read where the clouds were before
			// they were wound (SlonkWeather::Unwind), so its masses and cells come out in arms that trail the way the
			// storm turns. Each storm also gathers cloud of its own: a cyclone a mass about its low, a tropical cyclone
			// a dense core round a clear eye; as much as it is strong.
			FVector D = D0;
			float Gathered = 0.f, Dry = 0.f, EyeClear = 0.f, Tropical = 0.f, Extra = 0.f;
			// Where the storms' own convection is: a tropical cyclone's wall and bands, a low's front.
			float Convect = 0.f, Front = 0.f;
			for (int32 s = 0; s < Storms.Num(); ++s)
			{
				const FWeatherStorm& St = Storms[s];
				// Each storm unwinds what the ones before it unwound, by where that now lies from its middle (by where
				// the texel itself lies, a storm overlapping another left a seam round its edge, flickering as it moved).
				if (FVector::DotProduct(D, St.Centre) > StormCos[s] && St.Strength > 0.f) { D = SlonkWeather::Unwind(D, St.Centre, St.Sense, St.Wind, St.Reach); }
				const double Cd = FVector::DotProduct(D0, St.Centre);
				if (Cd <= StormCos[s] || St.Strength <= 0.f) { continue; }
				const float R = (float)FMath::Acos(FMath::Clamp(Cd, -1.0, 1.0)) / St.Reach;
				const float Az = FMath::Atan2((float)FVector::DotProduct(D0, StormN[s]), (float)FVector::DotProduct(D0, StormE[s]));
				const float K = FMath::Min(St.Strength, 1.f);
				if (St.bTropical)
				{
					// A clear eye in a dense wall, the overcast about it, and the rain bands spiralling in to it: three
					// arms, tight, fading out toward the storm's edge.
					const float Eye = 1.f - FMath::SmoothStep(0.02f, 0.045f, R);
					const float Wall = FMath::Exp(-FMath::Square((R - 0.065f) / 0.03f));
					const float Core = 1.f - FMath::SmoothStep(0.14f, 0.34f, R);
					const float Arm = SlonkWeather::SpiralArm(Az, R, St.Sense, 3, 2.2f, St.Phase);
					const float Bands = FMath::SmoothStep(0.5f, 0.85f, Arm) * FMath::SmoothStep(0.12f, 0.25f, R) * (1.f - FMath::SmoothStep(0.6f, 1.f, R));
					Gathered = FMath::Max(Gathered, St.Boost * FMath::Max3(Wall, Core, 0.8f * Bands) * (1.f - Eye));
					EyeClear = FMath::Max(EyeClear, Eye * K);
					Tropical = FMath::Max(Tropical, (1.f - FMath::SmoothStep(0.3f, 1.f, R)) * K);
					Convect = FMath::Max(Convect, FMath::Max(Wall, 0.7f * Bands) * (1.f - Eye) * K);
				}
				else
				{
					// A low's comma: a head of cloud about its middle and one broad tail curling out from it (the
					// front), with the dry air wrapping in on the other side.
					const float Head = 1.f - FMath::SmoothStep(0.f, 0.4f, R);
					const float Arm = SlonkWeather::SpiralArm(Az, R, St.Sense, 1, 1.4f, St.Phase);
					const float Tail = FMath::SmoothStep(0.45f, 0.8f, Arm) * FMath::SmoothStep(0.15f, 0.35f, R) * (1.f - FMath::SmoothStep(0.7f, 1.f, R));
					Gathered = FMath::Max(Gathered, St.Boost * FMath::Max(Head, 0.9f * Tail));
					// The dry slot: the other side of the low, wrapping in under the head, is clearer. (Kept apart from the
					// cloud gathered: taken off it, the next storm's reach cut a seam through it.)
					Dry = FMath::Max(Dry, St.Boost * 0.5f * (1.f - Arm) * FMath::SmoothStep(0.15f, 0.3f, R) * (1.f - FMath::SmoothStep(0.5f, 0.8f, R)));
					Extra = FMath::Max(Extra, (1.f - FMath::SmoothStep(0.3f, 1.f, R)) * K);
					Front = FMath::Max(Front, Tail * K);
				}
			}
			if (Spec.Zonal > 0.f)
			{
				// Zones and belts: a sine of latitude at the band scale, its phase warped into festoons; eddies stretched
				// along the parallels; a few storm ovals from jittered points. Each layer's carried round by its band's jet.
				float Warp = 0.f, Eddy = 0.f, Storm = 0.f, Cn = 0.f;
				for (int32 k = 0; k < NumLayers; ++k)
				{
					const FLayer& L = Layers[k];
					if (L.W <= 0.f) { continue; }
					const FVector Dk = Carry(D, L.Advect);
					const FVector& Sd = L.Seed;
					Warp += L.W * (WeatherFbm(Dk * Scale * 1.6f + Sd, 3) * 0.35f + WeatherFbm(Dk * Scale * 0.6f + Sd * 1.7f, 2) * 0.5f);
					Eddy += L.W * WeatherFbm(FVector(Dk.X * Scale * 3.f, Dk.Y * Scale * 3.f, Dk.Z * Scale * 12.f) + Sd * 2.3f, 4);
					if (Kind != EStormKind::None)
					{
						Cn += L.W * WeatherFbm(FVector(Dk.X * Scale * 8.f, Dk.Y * Scale * 8.f, Dk.Z * Scale * 24.f) + Sd * 4.7f + FVector(9.1f, 3.3f, 6.6f), 3);
					}
					float Ov = 0.f;
					const FVector Q = Dk * 2.2f + Sd * 0.11f - FVector(0.5f, 0.5f, 0.5f);
					const FVector Fl(FMath::Floor(Q.X), FMath::Floor(Q.Y), FMath::Floor(Q.Z));
					for (int32 c = 0; c < 8; ++c)
					{
						const FVector C = Fl + FVector(c & 1, (c >> 1) & 1, (c >> 2) & 1);
						uint32 Hs = (uint32)(int32)C.X * 73856093u ^ (uint32)(int32)C.Y * 19349663u ^ (uint32)(int32)C.Z * 83492791u;
						Hs = (Hs ^ (Hs >> 13)) * 0x5bd1e995u; Hs ^= Hs >> 15;
						if ((Hs >> 29) > 1u) { continue; }					// a quarter of the cells hold a storm
						const FVector P0 = C + FVector((Hs & 0x3ffu) / 1023.f, ((Hs >> 10) & 0x3ffu) / 1023.f, ((Hs >> 20) & 0x3ffu) / 1023.f);
						FVector Dp = Q - P0; Dp.Z *= 2.5f;						// an oval, long along the parallel
						Ov = FMath::Max(Ov, 1.f - FMath::SmoothStep(0.f, 0.06f, (float)Dp.SizeSquared()));
					}
					// (An oval fades with its layer.)
					Storm += L.W * Share * Ov;
				}
				Warp *= Spread; Eddy *= Spread; Cn *= Spread;
				const float NB = FMath::Max(Spec.BandScale * 0.45f, 4.f);
				const float Band = FMath::Sin(Lat * NB + Warp);
				const float Zone = FMath::SmoothStep(-0.35f, 0.35f, Band);
				if (OutDebug) { OutDebug->Rise[I] = Band; }
				Masses[I] = (Zone - 0.5f) * 0.9f + Eddy * 0.5f + Storm * 0.7f;
				// (Its G the ovals' share alone, which the giant's face and decks draw them from: in its type, laid over as
				// zone, they could not be told from the zones, the face's own bands straying from the map's. A giant has no
				// cells for G to hold: the shell's and the engine layer's, drawn only in place of the face, lose their grain.)
				Cells[I] = FMath::Clamp(Storm, 0.f, 1.f);
				Type[I] = FMath::Lerp(Zone, 1.f, Storm);
				// A giant's thunderstorms stand in its belts (where Jupiter's lightning is seen), in clusters strung
				// along them by the eddies.
				if (Kind != EStormKind::None)
				{
					StormF[I] = (1.f - Zone) * FMath::SmoothStep(Thr - 0.08f, Thr + 0.08f, 0.5f + Cn) * FMath::Clamp(0.6f + Eddy, 0.f, 1.f);
				}
				// Its jets for the flow map (no cirrus: its bands are its own).
				const FVector Wg = SlonkWeather::WindAt(Spec, Storms, D0);
				const FVector Eg = FVector::CrossProduct(FVector::ZAxisVector, D0).GetSafeNormal(KINDA_SMALL_NUMBER, FVector::YAxisVector);
				FlowF[I] = FVector2f((float)FVector::DotProduct(Wg, Eg), (float)FVector::DotProduct(Wg, FVector::CrossProduct(D0, Eg)));
				continue;
			}
			// The noise, each layer carried round by the drift: the masses, the fronts, the cells, the cloud type, the slow
			// waver of the circulation's bands, the storms' clusters, a dust world's regional storms, an ion world's
			// sheets, the cirrus.
			float M = 0.f, Fr = 0.f, CellN = 0.f, TypeN = 0.f, WaverN = 0.f, Cn = 0.f, Dn = 0.f, Sheet = 0.f, Cn2 = 0.f;
			for (int32 k = 0; k < NumLayers; ++k)
			{
				const FLayer& L = Layers[k];
				if (L.W <= 0.f) { continue; }
				const FVector Dk = Carry(D, L.Advect);
				const FVector& Sd = L.Seed;
				// Masses: domain-warped fractal noise on the sphere, as the shell's own noise was.
				const FVector P = Dk * Scale + Sd;
				const FVector Warp(WeatherFbm(P * 1.3f + FVector(1.7f, 9.2f, 0.4f), 2), WeatherFbm(P * 1.3f + FVector(8.3f, 2.8f, 5.1f), 2), WeatherFbm(P * 1.3f + FVector(0.9f, 4.4f, 6.1f), 2));
				M += L.W * WeatherFbm(P + Warp * 0.6f, 4);
				// Fronts: the same noise stretched ten to one along the parallels, so a threshold cuts east-west bands
				// and the cyclone-scale swirls the warp puts in them.
				// D.xy, not (cos, sin) of the longitude: with the latter the field kept a full circle of variation however
				// close to the pole, so the fronts narrowed into radial wedges there. With D.xy the stretch fades out at the pole.
				const FVector Q(Dk.X * Scale * 0.45f, Dk.Y * Scale * 0.45f, Dk.Z * Scale * 3.5f);
				Fr += L.W * WeatherFbm(Q + Sd * 0.7f + Warp * 0.35f + FVector(3.3f, 1.1f, 7.7f), 3);
				// Cells: the kilometre clumps.
				CellN += L.W * WeatherFbm(Dk * Scale * Spec.CellScale + Sd * 3.1f, 3, 2.2f, 0.55f);
				// Type: broad regions of heaped cloud (0) and sheet cloud (1).
				TypeN += L.W * WeatherFbm(Dk * Scale * 1.5f + Sd * 1.9f + FVector(5.5f, 2.2f, 8.8f), 2);
				if (CircIn > 0.f && !bLocked) { WaverN += L.W * WeatherFbm(Carry(D0, L.Advect) * 2.2f + Sd * 0.53f + FVector(2.7f, 6.1f, 4.4f), 2); }
				if (Kind != EStormKind::None)
				{
					Cn += L.W * WeatherFbm(Dk * Scale * 9.f + Sd * 4.7f + FVector(9.1f, 3.3f, 6.6f), 3);
					if (Kind == EStormKind::Dust) { Dn += L.W * WeatherFbm(Dk * Scale * 0.8f + Sd * 5.3f + FVector(1.2f, 7.7f, 4.1f), 4); }
					if (Kind == EStormKind::Ion) { Sheet += L.W * WeatherFbm(FVector(Dk.X * Scale * 1.2f, Dk.Y * Scale * 1.2f, Dk.Z * Scale * 6.f) + Sd * 6.1f + FVector(4.4f, 0.7f, 2.9f), 3); }
				}
				Cn2 += L.W * WeatherFbm(Dk * Scale * 3.f + Sd * 8.1f + FVector(2.2f, 5.9f, 1.4f), 3);
			}
			M *= Spread; Fr *= Spread; CellN *= Spread; TypeN *= Spread; WaverN *= Spread; Cn *= Spread; Dn *= Spread; Sheet *= Spread; Cn2 *= Spread;
			Masses[I] = M * (1.f - 0.55f * Fronts) + Fr * (0.9f * Fronts);
			Cells[I] = CellN;
			Type[I] = TypeN;
			float Rise = 0.f, Heaped = 0.f;
			if (CircIn > 0.f)
			{
				// The circulation's bands: cloud where the air rises, clear where it sinks. The latitude is wavered by a
				// slow noise of its own so the convergence zone and the storm tracks meander rather than ruling lines.
				if (bLocked)
				{
					// Held to its star: a great mass of rising cloud under it, heaped, and clear air round the far side.
					const float Th = (float)FMath::Acos(FMath::Clamp(FVector::DotProduct(D0, Circ.SubStellar), -1.0, 1.0));
					Rise = 2.f * FMath::Exp(-FMath::Square(Th / 0.95f)) - 1.f;
					Heaped = 1.f - FMath::SmoothStep(0.4f, 1.1f, Th);
				}
				else
				{
					const float Waver = WaverN * 0.12f;
					Rise = SlonkWeather::RisingAt(Circ, Lat + Waver);
					// Heaped cloud where the trades meet (the cumulonimbus of the convergence zone), sheets along the storm
					// tracks' fronts and over the cold pole.
					Heaped = 1.f - FMath::SmoothStep(0.25f, 0.6f, FMath::Abs(Lat + Waver) / (UE_HALF_PI / Circ.Cells));
				}
				Masses[I] = Masses[I] * (1.f - 0.5f * CircIn) + Rise * 0.32f * CircIn + Gathered - Dry - EyeClear * 1.5f;
				// Heaped (0) in the tropics and a tropical cyclone's towers, sheet (1) in an extratropical low's shield.
				const float TypeTo = FMath::Clamp(0.75f - 0.6f * FMath::Max(Heaped, Tropical) + 0.25f * Extra, 0.f, 1.f);
				Type[I] = FMath::Lerp(Type[I], (TypeTo - 0.5f) * 0.6f, CircIn);
			}
			// The wind at the clouds (the flow map), and what the ground under it does to them.
			const FVector WindV = SlonkWeather::WindAt(Spec, Storms, D0);
			const float Speed = FMath::Min((float)WindV.Size(), 1.f);
			if (OutDebug) { OutDebug->Rise[I] = CircIn > 0.f ? Rise : 0.f; }
			float Land = 0.f, Warm = 0.5f;
			if (Ground)
			{
				Land = Ground->At(Ground->Land, D0);
				Warm = Ground->At(Ground->Warm, D0);
				if (OutGround) { GroundLand[I] = Land; GroundWarm[I] = Warm; }
				const float Hkm = Ground->At(Ground->HeightKm, D0);
				if (OutDebug)
				{
					OutDebug->Land[I] = Land; OutDebug->HeightKm[I] = Hkm; OutDebug->Warm[I] = Warm;
					// The rock at the texel itself (for the rock view only: a structure sample a texel), from the land's
					// structure there at the texel's size, finer than the ground grid's 150 km, as the land model reads
					// it; and the sea where that sample is, not the grid's.
					if (OutDebug->bRock)
					{
						const FPlanetTerrainSample Sr = SlonkTerrain::SampleStructure(Spec.Terrain, D0, Spec.Terrain.RadiusCm * UE_DOUBLE_TWO_PI / W);
						// (Where the land is worn, the model's rock: laid on the land as the field made it.)
						OutDebug->Rock[I] = Sr.bWater ? 255 : Spec.Terrain.Land.IsValid() ? (uint8)Spec.Terrain.Land->RockAt(D0) : (uint8)SlonkLand::RockAt(Spec.Terrain, D0, Sr);
					}
					if (const FLandModel* LM = Spec.bTerrain ? Spec.Terrain.Land.Get() : nullptr)
					{
						// (Its change as a sample of the texel's size reads it.)
						OutDebug->Erosion[I] = (float)LM->DeltaAt(D0, Spec.Terrain.RadiusCm * UE_DOUBLE_TWO_PI / W);
						OutDebug->Flow[I] = LM->FlowAt(D0);
						OutDebug->Lake[I] = LM->LakeAt(D0);
					}
				}
				// The ground a hundred-odd km upwind: air climbing a slope is lifted into cloud on its windward side, and
				// dries going down the far side (a rain shadow). High ranges wear caps of their own.
				const FVector Upwind = (D0 - WindV.GetSafeNormal() * 0.02).GetSafeNormal();
				const float Climb = Hkm - Ground->At(Ground->HeightKm, Upwind);
				float Add = 0.22f * FMath::SmoothStep(0.05f, 1.f, Climb) * Speed - 0.18f * FMath::SmoothStep(0.05f, 1.f, -Climb) * Speed
					+ 0.12f * FMath::SmoothStep(1.5f, 4.f, Hkm);
				// Under sinking air the land clears to desert, and over a cool sea it spreads a low deck of sheet cloud.
				const float Sink = FMath::Max(-Rise, 0.f) * CircIn;
				const float Cool = Spec.bClimate ? 1.f - FMath::SmoothStep(0.35f, 0.6f, Warm) : 0.f;
				Add += -0.16f * Land * Sink + 0.12f * (1.f - Land) * Sink * Cool;
				// (What the ground holds in place, for the ground layer: not what follows, which goes with its storm.)
				const float GroundAdd = Add;
				// A tropical cyclone that comes ashore loses the sea that fed it.
				Add -= 0.5f * Gathered * Tropical * Land;
				Masses[I] += Add;
				const float AddT = 0.3f * (1.f - Land) * Sink * Cool - 0.2f * Land * Warm * FMath::Max(Rise, 0.f);
				Type[I] += AddT;
				if (OutGround) { GroundM[I] = GroundAdd; GroundT[I] = AddT; }
			}
			// High cirrus: the anvils spreading from the thunderheads of the convergence zone and a tropical cyclone's
			// outflow, and long streaks along the jets, broken up by its own noise.
			{
				const float Source = FMath::Max3(0.8f * Tropical, 0.6f * FMath::Max(Rise, 0.f) * Heaped, FMath::SmoothStep(0.55f, 0.95f, Speed) * (1.f - Heaped));
				Cirrus[I] = FMath::Clamp(Source * FMath::SmoothStep(0.48f, 0.7f, 0.5f + Cn2) * (Ground ? FMath::SmoothStep(0.05f, 0.3f, Warm + 0.2f) : 1.f), 0.f, 1.f);
			}
			{
				const FVector Er = FVector::CrossProduct(FVector::ZAxisVector, D0).GetSafeNormal(KINDA_SMALL_NUMBER, FVector::YAxisVector);
				FlowF[I] = FVector2f((float)FVector::DotProduct(WindV, Er), (float)FVector::DotProduct(WindV, FVector::CrossProduct(D0, Er)));
			}
			if (Kind != EStormKind::None)
			{
				// The storms of the world's kind, in clusters a few hundred km across (the threshold on them falls as the
				// world grows stormier). Read where the clouds were before the storms wound them, so they follow the arms.
				const float CnV = 0.5f + Cn;
				const float Cluster = FMath::SmoothStep(Thr - 0.08f, Thr + 0.08f, CnV);
				float St = 0.f;
				switch (Kind)
				{
				case EStormKind::Thunder:
				{
					// Thunderheads where the air rises in the heaped cloud of the tropics (under the star on a locked world),
					// in a tropical cyclone's wall and bands, along a low's front; with no circulation, wherever it clusters.
					const float Region = CircIn > 0.f ? FMath::Max3(FMath::Max(Rise, 0.f) * Heaped, Convect, 0.8f * Front) : 0.6f;
					// Cold air holds too little to build thunderheads; warm land in rising air builds the most.
					St = Region * Cluster * (Ground ? FMath::SmoothStep(0.1f, 0.35f, Warm) * (1.f + 0.4f * Land * FMath::Max(Rise, 0.f)) : 1.f);
					break;
				}
				case EStormKind::Dust:
				{
					// Regional dust storms, a thousand km and more across, and the lows' fronts sweeping dust up; ragged
					// at their edges by the clusters.
					const float Regional = FMath::SmoothStep(Thr - 0.02f, Thr + 0.1f, 0.5f + Dn);
					St = FMath::Clamp(FMath::Max(Regional, 0.7f * Amount * Front) * (0.7f + 0.6f * (CnV - 0.5f)), 0.f, 1.f);
					break;
				}
				case EStormKind::Ion:
				{
					// Glowing sheets drawn out along the parallels, brightest in the storm tracks, and a ring of them round
					// each magnetic pole on its auroral oval (Aurora.h; none on a world with no field).
					const float SheetV = FMath::SmoothStep(Thr + 0.08f, Thr + 0.18f, 0.5f + Sheet);
					float Auroral = 0.f;
					if (Spec.OvalColat > 0.f)
					{
						const float MagColat = FMath::Acos(FMath::Min((float)FMath::Abs(FVector::DotProduct((D0 - Spec.MagOffset).GetSafeNormal(), Spec.MagAxis)), 1.f));
						Auroral = FMath::Exp(-FMath::Square((MagColat - Spec.OvalColat) / 0.12f)) * (0.4f + 0.6f * CnV);
					}
					St = FMath::Max(SheetV * (CircIn > 0.f ? 0.55f + 0.45f * FMath::Max(Rise, 0.f) : 1.f), FMath::Min(1.f, 1.2f * Amount * Auroral));
					break;
				}
				case EStormKind::Ash:
				{
					// Each vent's plume: thin over the vent, widening and thinning out downwind, broken up by the clusters.
					for (const FVent& V : Vents)
					{
						const float Along = (float)FVector::DotProduct(D0 - V.At, V.Down) / V.Length, Across = (float)FVector::DotProduct(D0 - V.At, V.Across);
						// (Only on the vent's side of the world: the plane through it would find its antipode too.)
						if (Along < -0.05f || Along > 1.f || FVector::DotProduct(D0, V.At) <= 0.0) { continue; }
						const float Wide = V.Width * (0.3f + 1.4f * FMath::Max(Along, 0.f));
						const float Plume = FMath::Exp(-FMath::Square(Across / Wide)) * (1.f - FMath::SmoothStep(0.55f, 1.f, Along)) * FMath::SmoothStep(-0.05f, 0.02f, Along);
						St = FMath::Max(St, Plume * (0.75f + 0.5f * (CnV - 0.5f)));
					}
					St = FMath::Clamp(St, 0.f, 1.f);
					break;
				}
				default: break;
				}
				StormF[I] = St;
			}
		}
	}, EParallelForFlags::BackgroundPriority);
	Normalise(Masses, Spec.Zonal > 0.f ? 0.2f : 0.17f, OutGround ? &GroundM : nullptr);
	Normalise(Cells, 0.17f);
	if (Spec.Zonal <= 0.f) { Normalise(Type, 0.2f, OutGround ? &GroundT : nullptr); }
	if (OutGround)
	{
		// The ground's share, boxed down to the ground layer's texels (each the mean of the map's texels whose middles fall
		// in it; the nearest one where the map is the smaller), as 0.5 + it.
		const int32 GW = SlonkWeather::GroundW, GH = SlonkWeather::GroundH;
		OutGround->SetNumUninitialized(GW * GH);
		ParallelFor(GH, [&](int32 Gy)
		{
			const int32 Y0 = (Gy * H) / GH, Y1 = FMath::Max(((Gy + 1) * H) / GH, Y0 + 1);
			for (int32 Gx = 0; Gx < GW; ++Gx)
			{
				const int32 X0 = (Gx * W) / GW, X1 = FMath::Max(((Gx + 1) * W) / GW, X0 + 1);
				double SM = 0.0, ST = 0.0, SL = 0.0, SW = 0.0; int32 Nn = 0;
				for (int32 Y = Y0; Y < Y1; ++Y)
				{
					for (int32 X = X0; X < X1; ++X)
					{
						const int32 J = Y * W + X;
						SM += GroundM[J]; ST += GroundT[J]; SL += GroundLand[J]; SW += GroundWarm[J]; ++Nn;
					}
				}
				auto B = [](double V) { return (uint8)FMath::Clamp(FMath::RoundToInt((0.5 + V) * 255.0), 0, 255); };
				auto U8 = [](double V) { return (uint8)FMath::Clamp(FMath::RoundToInt(V * 255.0), 0, 255); };
				// (The warmth as 0.2 + 0.8 of it, so a quarter of the way under freezing still reads: air off ice or snow.)
				(*OutGround)[Gy * GW + Gx] = FColor(B(SM / Nn), B(ST / Nn), U8(SL / Nn), U8(0.2 + 0.8 * SW / Nn));
			}
		}, EParallelForFlags::BackgroundPriority);
	}
	Out.SetNumUninitialized(N);
	for (int32 I = 0; I < N; ++I)
	{
		// Thunderheads only stand in the cloud masses; dust, ion sheets and ash are clouds of their own, and a giant's
		// storms stand deep in its belts, where its masses are least.
		const float St = Kind == EStormKind::Thunder && Spec.Zonal <= 0.f ? StormF[I] * FMath::SmoothStep(0.45f, 0.7f, Masses[I]) : StormF[I];
		Out[I] = FColor((uint8)FMath::RoundToInt(Masses[I] * 255.f), (uint8)FMath::RoundToInt(Cells[I] * 255.f), (uint8)FMath::RoundToInt(Type[I] * 255.f),
			(uint8)FMath::RoundToInt(FMath::Clamp(St, 0.f, 1.f) * 255.f));
	}
	if (OutFlow)
	{
		// The flow map: the way the wind blows (east, north, at a half), its speed (1 at 1.6, a tropical cyclone's wall),
		// the cirrus.
		OutFlow->SetNumUninitialized(N);
		for (int32 I = 0; I < N; ++I)
		{
			const FVector2f Wv = FlowF[I];
			const float Sp = FMath::Min(Wv.Size(), 1.6f) / 1.6f;
			const FVector2f Dn = Wv.Size() > 1e-4f ? Wv / Wv.Size() : FVector2f(1.f, 0.f);
			auto B = [](float V) { return (uint8)FMath::Clamp(FMath::RoundToInt(V * 255.f), 0, 255); };
			(*OutFlow)[I] = FColor(B(0.5f + 0.5f * Dn.X), B(0.5f + 0.5f * Dn.Y), B(Sp), B(Cirrus[I]));
		}
	}
}

bool SlonkWeather::StormAt(const TArray<FColor>& Pixels, int32 W, int32 H, const FVector& Dir, float& OutStorm)
{
	if (W < 2 || H < 2 || Pixels.Num() != W * H) { return false; }
	const FVector D = Dir.GetSafeNormal();
	const double U = FMath::Atan2(D.Y, D.X) / UE_DOUBLE_TWO_PI + 0.5;
	const double V = FMath::Acos(FMath::Clamp(D.Z, -1.0, 1.0)) / UE_DOUBLE_PI;
	const double X = U * W - 0.5, Y = FMath::Clamp(V * H - 0.5, 0.0, (double)(H - 1));
	const int32 X0 = FMath::FloorToInt32(X), Y0 = FMath::Min(FMath::FloorToInt32(Y), H - 2);
	const float Fx = (float)(X - X0), Fy = (float)(Y - Y0);
	const auto At = [&Pixels, W](int32 Xi, int32 Yi) -> const FColor& { return Pixels[Yi * W + ((Xi % W) + W) % W]; };
	const FColor& A = At(X0, Y0); const FColor& B = At(X0 + 1, Y0); const FColor& C = At(X0, Y0 + 1); const FColor& E = At(X0 + 1, Y0 + 1);
	OutStorm = FMath::Lerp(FMath::Lerp((float)A.A, (float)B.A, Fx), FMath::Lerp((float)C.A, (float)E.A, Fx), Fy) / 255.f;
	return true;
}

namespace
{
	const TCHAR* const WeatherViewNames[] = { TEXT("off"), TEXT("cover"), TEXT("masses"), TEXT("cells"), TEXT("type"), TEXT("storms"), TEXT("wind"),
		TEXT("cirrus"), TEXT("rise"), TEXT("land"), TEXT("height"), TEXT("warmth"), TEXT("rock"), TEXT("erosion"), TEXT("rivers") };
	static_assert(UE_ARRAY_COUNT(WeatherViewNames) == (int32)EWeatherView::Count, "a name for each weather view");

	FLinearColor WeatherRamp(float T, std::initializer_list<FLinearColor> Stops)
	{
		const int32 N = (int32)Stops.size();
		const float X = FMath::Clamp(T, 0.f, 1.f) * (N - 1);
		const int32 I = FMath::Min(FMath::FloorToInt32(X), N - 2);
		return FMath::Lerp(Stops.begin()[I], Stops.begin()[I + 1], X - I);
	}
}

const TCHAR* SlonkWeather::ViewName(EWeatherView V)
{
	return WeatherViewNames[FMath::Clamp((int32)V, 0, (int32)EWeatherView::Count - 1)];
}

bool SlonkWeather::ViewNamed(const FString& Name, EWeatherView& Out)
{
	for (int32 i = 0; i < (int32)EWeatherView::Count; ++i)
	{
		if (Name.Equals(WeatherViewNames[i], ESearchCase::IgnoreCase)) { Out = (EWeatherView)i; return true; }
	}
	return false;
}

const TCHAR* SlonkWeather::ViewLegend(EWeatherView V)
{
	switch (V)
	{
	case EWeatherView::Cover: return TEXT("cover: the cloud the masses and cells make, white on dark (the cover's cascade's mean where slonk.Clouds.Cover is on, never on a giant; else the engine layer's cover)");
	case EWeatherView::Masses: return TEXT("masses: the weather map's continent-scale masses (red channel), dark to white");
	case EWeatherView::Cells: return TEXT("cells: the weather map's kilometre cells (green channel), dark to white");
	case EWeatherView::Type: return TEXT("type: heaped cloud orange, sheet cloud pale blue");
	case EWeatherView::Storms: return TEXT("storms: the storm field (alpha) in its kind's colour");
	case EWeatherView::Wind: return TEXT("wind: hue the way it blows (east red, north green, west cyan, south violet), brightness its speed, arrows along it");
	case EWeatherView::Cirrus: return TEXT("cirrus: the high cloud, white on dark");
	case EWeatherView::Rise: return TEXT("rise: the circulation's rising air red, sinking blue");
	case EWeatherView::Land: return TEXT("land: sea blue, land green to brown and white with height");
	case EWeatherView::Height: return TEXT("height: the ground 0 to 6 km, dark to white; sea deep blue");
	case EWeatherView::Warmth: return TEXT("warmth: blue below freezing, white at it, then yellow, orange, red (red 0.3 of the way to boiling: an Earth's equator)");
	case EWeatherView::Rock: return TEXT("rock: granite rose, basalt near black, sandstone ochre, shale brown, limestone pale teal, salt white, ice pale blue, sulphur yellow, anorthosite grey; sea dark blue, its coast green");
	case EWeatherView::Erosion: return TEXT("erosion: the land cut by its water and ice, orange to red to 500 m; land left as it was grey; sea dark blue (none before its land is worn)");
	case EWeatherView::Rivers: return TEXT("rivers: the water gathered down the worn land, dark to cyan to white the more; lakes blue; sea dark blue");
	default: return TEXT("off");
	}
}

void SlonkWeather::DebugImage(EWeatherView V, EStormKind Storms, int32 W, int32 H, const TArray<FColor>& Map, const TArray<FColor>& Flow,
	const FWeatherDebugLayers& Layers, float Coverage, TArray<FColor>& Out, float Deck, const FCoverCascade* Cascade)
{
	const bool bCascade = Cascade && Cascade->bOn;
	const int32 N = W * H;
	Out.SetNumUninitialized(N);
	const bool bFlow = Flow.Num() == N, bLayers = Layers.Rise.Num() == N, bGround = bLayers && Layers.bGround;
	const FLinearColor Dark(0.04f, 0.05f, 0.08f);
	const FLinearColor StormColour = Storms == EStormKind::Dust ? FLinearColor(0.9f, 0.65f, 0.35f) : Storms == EStormKind::Ion ? FLinearColor(0.75f, 0.4f, 1.f)
		: Storms == EStormKind::Ash ? FLinearColor(0.6f, 0.5f, 0.45f) : FLinearColor(0.7f, 0.82f, 1.f);
	ParallelFor(H, [&](int32 Row)
	{
		for (int32 Col = 0; Col < W; ++Col)
		{
			const int32 I = Row * W + Col;
			const FColor& M = Map[I];
			FLinearColor C = Dark;
			switch (V)
			{
			case EWeatherView::Cover:
				C = FMath::Lerp(Dark, FLinearColor::White, bCascade
					? CloudCoverOf(M.R / 255.f, M.G / 255.f, M.B / 255.f, M.A / 255.f, Deck, *Cascade, bFlow ? FMath::Min(Flow[I].B / 255.f * 1.6f, 1.f) : 0.5f)
					: CoverOf(M.R / 255.f, M.G / 255.f, Coverage, Deck, 1.f));
				break;
			case EWeatherView::Masses: C = FMath::Lerp(Dark, FLinearColor::White, M.R / 255.f); break;
			case EWeatherView::Cells: C = FMath::Lerp(Dark, FLinearColor::White, M.G / 255.f); break;
			case EWeatherView::Type: C = FMath::Lerp(FLinearColor(1.f, 0.55f, 0.2f), FLinearColor(0.6f, 0.8f, 1.f), M.B / 255.f); break;
			case EWeatherView::Storms: C = FMath::Lerp(Dark, StormColour, M.A / 255.f); break;
			case EWeatherView::Wind:
				if (bFlow)
				{
					const FColor& F = Flow[I];
					const float Hue = FMath::RadiansToDegrees(FMath::Atan2(F.G / 127.5f - 1.f, F.R / 127.5f - 1.f));
					C = FLinearColor(FMath::Fmod(Hue + 360.f, 360.f), 0.8f, 0.2f + 0.8f * F.B / 255.f).HSVToLinearRGB();
				}
				break;
			case EWeatherView::Cirrus: if (bFlow) { C = FMath::Lerp(Dark, FLinearColor::White, Flow[I].A / 255.f); } break;
			case EWeatherView::Rise:
				if (bLayers)
				{
					const float R = FMath::Clamp(Layers.Rise[I], -1.f, 1.f);
					C = R >= 0.f ? FMath::Lerp(FLinearColor(0.15f, 0.15f, 0.15f), FLinearColor(1.f, 0.3f, 0.15f), R) : FMath::Lerp(FLinearColor(0.15f, 0.15f, 0.15f), FLinearColor(0.15f, 0.35f, 1.f), -R);
				}
				break;
			case EWeatherView::Land:
				if (bGround)
				{
					C = Layers.Land[I] < 0.5f ? FLinearColor(0.08f, 0.22f, 0.55f)
						: WeatherRamp(Layers.HeightKm[I] / 5.f, { FLinearColor(0.25f, 0.55f, 0.2f), FLinearColor(0.55f, 0.42f, 0.25f), FLinearColor(0.95f, 0.95f, 0.95f) });
				}
				else { C = FLinearColor(0.3f, 0.3f, 0.3f); }
				break;
			case EWeatherView::Height:
				if (bGround) { C = Layers.Land[I] < 0.5f ? FLinearColor(0.03f, 0.08f, 0.25f) : FMath::Lerp(Dark, FLinearColor::White, FMath::Clamp(Layers.HeightKm[I] / 6.f, 0.f, 1.f)); }
				else { C = FLinearColor(0.3f, 0.3f, 0.3f); }
				break;
			case EWeatherView::Warmth:
				if (bGround && Layers.bClimate)
				{
					const float T = Layers.Warm[I];
					// Worlds with life run from a little below freezing to a third of the way to boiling (an Earth's poles
					// 0, its equator about 0.3): the ramp is spread over that.
					C = T < 0.f ? FMath::Lerp(FLinearColor::White, FLinearColor(0.1f, 0.25f, 1.f), FMath::Clamp(-T * 6.f, 0.f, 1.f))
						: WeatherRamp(T / 0.4f, { FLinearColor::White, FLinearColor(1.f, 0.9f, 0.35f), FLinearColor(1.f, 0.55f, 0.15f), FLinearColor(0.95f, 0.2f, 0.08f), FLinearColor(0.5f, 0.03f, 0.03f) });
				}
				else { C = FLinearColor(0.3f, 0.3f, 0.3f); }
				break;
			case EWeatherView::Rock:
				// Each rock in a colour of its own for the view (their real colours are too alike to tell apart from orbit);
				// the sea dark blue, whatever its floor, where the texel's own sample is sea.
				if (bGround && Layers.Rock.Num() == N)
				{
					static const FLinearColor RockView[(int32)ERock::Count] = {
						FLinearColor(0.85f, 0.35f, 0.45f),   // granite: rose
						FLinearColor(0.12f, 0.12f, 0.13f),   // basalt: near black
						FLinearColor(0.95f, 0.6f, 0.2f),     // sandstone: ochre
						FLinearColor(0.45f, 0.3f, 0.2f),     // shale: brown
						FLinearColor(0.55f, 0.85f, 0.8f),    // limestone: pale teal
						FLinearColor(1.f, 1.f, 1.f),         // salt: white
						FLinearColor(0.7f, 0.85f, 1.f),      // ice: pale blue
						FLinearColor(0.95f, 0.9f, 0.15f),    // sulphur: yellow
						FLinearColor(0.7f, 0.7f, 0.7f) };    // anorthosite: pale grey
					C = Layers.Rock[I] == 255 ? FLinearColor(0.03f, 0.08f, 0.3f) : RockView[FMath::Min((int32)Layers.Rock[I], (int32)ERock::Count - 1)];
				}
				else { C = FLinearColor(0.3f, 0.3f, 0.3f); }
				break;
			case EWeatherView::Erosion:
				if (bGround && Layers.Erosion.Num() == N)
				{
					const float Cut = FMath::Clamp(-Layers.Erosion[I] / 5.0e4f, 0.f, 1.f);
					C = (Layers.Rock.Num() == N ? Layers.Rock[I] == 255 : Layers.Land[I] < 0.5f) ? FLinearColor(0.03f, 0.08f, 0.3f)
						: (Cut < 0.01f ? FLinearColor(0.35f, 0.35f, 0.35f) : WeatherRamp(Cut, { FLinearColor(0.45f, 0.4f, 0.3f), FLinearColor(1.f, 0.6f, 0.1f), FLinearColor(0.9f, 0.1f, 0.05f) }));
				}
				else { C = FLinearColor(0.3f, 0.3f, 0.3f); }
				break;
			case EWeatherView::Rivers:
				if (bGround && Layers.Flow.Num() == N)
				{
					// (The flow in cells' worth of rain: one for a hillside, thousands for a great river: on a log scale.)
					const float F = FMath::Clamp(FMath::LogX(10.f, FMath::Max(Layers.Flow[I], 1.f)) / 4.f, 0.f, 1.f);
					C = (Layers.Rock.Num() == N ? Layers.Rock[I] == 255 : Layers.Land[I] < 0.5f) ? FLinearColor(0.03f, 0.08f, 0.3f)
						: Layers.Lake[I] > 100.f ? FLinearColor(0.15f, 0.45f, 1.f)
						: WeatherRamp(F, { FLinearColor(0.08f, 0.08f, 0.08f), FLinearColor(0.1f, 0.15f, 0.2f), FLinearColor(0.1f, 0.8f, 0.9f), FLinearColor(1.f, 1.f, 1.f) });
				}
				else { C = FLinearColor(0.3f, 0.3f, 0.3f); }
				break;
			default: break;
			}
			// The coastlines, where the ground is known: a texel of land beside the sea. (In the land model's views, each texel's
			// own coast in green, a colour no rock has: pale yellow would be sulphur's.)
			if (bGround)
			{
				const int32 E = Row * W + (Col + 1) % W, S = FMath::Min(Row + 1, H - 1) * W + Col;
				if (Layers.Rock.Num() == N)
				{
					const bool bSea = Layers.Rock[I] == 255;
					if (bSea != (Layers.Rock[E] == 255) || bSea != (Layers.Rock[S] == 255)) { C = FLinearColor(0.2f, 1.f, 0.3f); }
				}
				else
				{
					const bool bLand = Layers.Land[I] >= 0.5f;
					if (bLand != (Layers.Land[E] >= 0.5f) || bLand != (Layers.Land[S] >= 0.5f)) { C = V == EWeatherView::Land || V == EWeatherView::Height ? FLinearColor(0.f, 0.f, 0.f) : FLinearColor(1.f, 1.f, 0.4f); }
				}
			}
			// Latitude and longitude every 30 degrees, two texels wide on a 2k map, the equator brighter.
			const float Thick = FMath::Max(1.f, W / 1024.f);
			const float LatPx = (Row + 0.5f) - H * 0.5f, LonPx = (Col + 0.5f) - W * 0.5f;
			const float LatStep = H / 6.f, LonStep = W / 12.f;
			const bool bLat = FMath::Abs(LatPx - FMath::RoundToFloat(LatPx / LatStep) * LatStep) < Thick * 0.5f;
			const bool bLon = FMath::Abs(LonPx - FMath::RoundToFloat(LonPx / LonStep) * LonStep) < Thick * 0.5f;
			if (bLat || bLon) { C = FMath::Lerp(C, FLinearColor::White, FMath::Abs(LatPx) < Thick ? 0.75f : 0.35f); }
			// Stored linear: the map's textures are sampled as linear colour.
			Out[I] = C.ToFColor(false);
		}
	});
	// Wind arrows: on a grid kept about evenly spaced over the sphere, each drawn along the wind there (east the image's
	// +x, stretched by the latitude as the map is; north up), as long as its speed.
	if (V == EWeatherView::Wind && bFlow)
	{
		const float Step = W / 48.f;
		auto Plot = [&](float X, float Y, const FColor& C)
		{
			const int32 Xi = ((FMath::RoundToInt32(X) % W) + W) % W, Yi = FMath::Clamp(FMath::RoundToInt32(Y), 0, H - 1);
			Out[Yi * W + Xi] = C;
			Out[Yi * W + (Xi + 1) % W] = C;
		};
		auto Line = [&](float X0, float Y0, float X1, float Y1)
		{
			const int32 Nn = FMath::Max(2, FMath::CeilToInt32(FMath::Max(FMath::Abs(X1 - X0), FMath::Abs(Y1 - Y0)) * 2.f));
			for (int32 k = 0; k <= Nn; ++k) { const float T = (float)k / Nn; Plot(FMath::Lerp(X0, X1, T), FMath::Lerp(Y0, Y1, T), FColor::White); }
		};
		for (float Y = Step * 0.5f; Y < H; Y += Step)
		{
			const float Lat = (0.5f - Y / H) * PI;
			const float CosLat = FMath::Max(FMath::Cos(Lat), 0.08f);
			const float XStep = Step / CosLat;
			for (float X = XStep * 0.5f; X < W; X += XStep)
			{
				const FColor& F = Flow[FMath::Clamp((int32)Y, 0, H - 1) * W + FMath::Clamp((int32)X, 0, W - 1)];
				const float E = F.R / 127.5f - 1.f, Nn = F.G / 127.5f - 1.f, Sp = F.B / 255.f;
				if (Sp < 0.03f) { continue; }
				// (E, N) is unit on the sphere; in the map's pixels the east part is stretched by the latitude.
				const float EN = FMath::Max(FMath::Sqrt(E * E + Nn * Nn), 1e-3f);
				const FVector2f Dir(E / EN / CosLat, -Nn / EN);
				const float Len = Step * 0.85f * (0.35f + 0.65f * FMath::Min(Sp * 1.6f, 1.f));
				const FVector2f A(X - Dir.X * Len * 0.5f, Y - Dir.Y * Len * 0.5f), B(X + Dir.X * Len * 0.5f, Y + Dir.Y * Len * 0.5f);
				Line(A.X, A.Y, B.X, B.Y);
				// The head: two short strokes back from the tip.
				const FVector2f Back = -Dir.GetSafeNormal() * Len * 0.3f, Side(-Back.Y * 0.6f, Back.X * 0.6f);
				Line(B.X, B.Y, B.X + Back.X + Side.X, B.Y + Back.Y + Side.Y);
				Line(B.X, B.Y, B.X + Back.X - Side.X, B.Y + Back.Y - Side.Y);
			}
		}
	}
}

const TCHAR* SlonkWeather::StormName(EStormKind K)
{
	switch (K)
	{
	case EStormKind::Thunder: return TEXT("thunder");
	case EStormKind::Dust: return TEXT("dust");
	case EStormKind::Ion: return TEXT("ion");
	case EStormKind::Ash: return TEXT("ash");
	default: return TEXT("none");
	}
}

bool SlonkWeather::StormNamed(const FString& Name, EStormKind& Out)
{
	for (EStormKind K : { EStormKind::None, EStormKind::Thunder, EStormKind::Dust, EStormKind::Ion, EStormKind::Ash })
	{
		if (Name.Equals(StormName(K), ESearchCase::IgnoreCase)) { Out = K; return true; }
	}
	return false;
}

FStormLook SlonkWeather::StormLook(EStormKind K, const FLinearColor& Land, const FLinearColor& Ion)
{
	FStormLook L;
	switch (K)
	{
	case EStormKind::Thunder:
		// Towering tops a little brighter than the deck about them; blue-white flashes within, every few seconds a cell.
		L.Tint = FLinearColor(1.f, 1.f, 1.f);
		L.Cover = 0.25f;
		L.LightningColor = FLinearColor(0.75f, 0.82f, 1.f);
		L.LightningRate = 0.8f;
		L.LightningBrightness = 4.f;
		break;
	case EStormKind::Dust:
	{
		// The colour of the ground it was lifted from, a little paler for being fine, and darker than cloud (dust reflects
		// about half the light a cloud does); it hides that ground; a dry flash now and then.
		const FLinearColor Dust = FMath::Lerp(Land, FLinearColor(0.85f, 0.72f, 0.55f), 0.45f);
		L.Tint = Dust * 0.85f;
		L.Cover = 0.9f;
		L.LightningColor = FLinearColor(1.f, 0.9f, 0.75f);
		L.LightningRate = 0.04f;
		L.LightningBrightness = 0.6f;
		break;
	}
	case EStormKind::Ion:
		// Charged sheets tinged with their own colour, glowing faintly of themselves (bright against the night side) and
		// crackling with discharges of that colour, far more often than a thunderhead.
		L.Tint = FMath::Lerp(FLinearColor::White, Ion, 0.45f);
		L.Cover = 0.45f;
		L.Glow = Ion * 0.35f;
		L.LightningColor = FMath::Lerp(Ion, FLinearColor::White, 0.35f);
		L.LightningRate = 2.f;
		L.LightningBrightness = 3.f;
		break;
	case EStormKind::Ash:
		// Dark grey-brown, hiding the ground under it, and shot through with the orange-white of volcanic lightning.
		L.Tint = FLinearColor(0.28f, 0.25f, 0.23f);
		L.Cover = 0.85f;
		L.LightningColor = FLinearColor(1.f, 0.8f, 0.6f);
		L.LightningRate = 1.5f;
		L.LightningBrightness = 3.f;
		break;
	default:
		break;
	}
	return L;
}

bool SlonkWeather::SampleAt(const TArray<FColor>& Pixels, int32 W, int32 H, const FVector& Dir, float& OutMasses, float& OutCells)
{
	if (W < 2 || H < 2 || Pixels.Num() != W * H) { return false; }
	const FVector D = Dir.GetSafeNormal();
	// The materials' WeatherUV: longitude round u, its seam at 180 degrees, and the colatitude down v; a texel's middle
	// at its half.
	const double U = FMath::Atan2(D.Y, D.X) / UE_DOUBLE_TWO_PI + 0.5;
	const double V = FMath::Acos(FMath::Clamp(D.Z, -1.0, 1.0)) / UE_DOUBLE_PI;
	const double X = U * W - 0.5, Y = FMath::Clamp(V * H - 0.5, 0.0, (double)(H - 1));
	const int32 X0 = FMath::FloorToInt32(X), Y0 = FMath::Min(FMath::FloorToInt32(Y), H - 2);
	const float Fx = (float)(X - X0), Fy = (float)(Y - Y0);
	// Wrapped round the seam, clamped at the poles (the texture's own addressing).
	const auto At = [&Pixels, W](int32 Xi, int32 Yi) -> const FColor& { return Pixels[Yi * W + ((Xi % W) + W) % W]; };
	const FColor& A = At(X0, Y0); const FColor& B = At(X0 + 1, Y0); const FColor& C = At(X0, Y0 + 1); const FColor& E = At(X0 + 1, Y0 + 1);
	OutMasses = FMath::Lerp(FMath::Lerp((float)A.R, (float)B.R, Fx), FMath::Lerp((float)C.R, (float)E.R, Fx), Fy) / 255.f;
	OutCells = FMath::Lerp(FMath::Lerp((float)A.G, (float)B.G, Fx), FMath::Lerp((float)C.G, (float)E.G, Fx), Fy) / 255.f;
	return true;
}

bool SlonkWeather::SampleAll(const TArray<FColor>& Pixels, int32 W, int32 H, const FVector& Dir, FLinearColor& Out)
{
	if (W < 2 || H < 2 || Pixels.Num() != W * H) { return false; }
	// As SampleAt reads the masses and the cells.
	const FVector D = Dir.GetSafeNormal();
	const double U = FMath::Atan2(D.Y, D.X) / UE_DOUBLE_TWO_PI + 0.5;
	const double V = FMath::Acos(FMath::Clamp(D.Z, -1.0, 1.0)) / UE_DOUBLE_PI;
	const double X = U * W - 0.5, Y = FMath::Clamp(V * H - 0.5, 0.0, (double)(H - 1));
	const int32 X0 = FMath::FloorToInt32(X), Y0 = FMath::Min(FMath::FloorToInt32(Y), H - 2);
	const float Fx = (float)(X - X0), Fy = (float)(Y - Y0);
	const auto At = [&Pixels, W](int32 Xi, int32 Yi) -> FLinearColor
	{
		const FColor& C = Pixels[Yi * W + ((Xi % W) + W) % W];
		return FLinearColor(C.R / 255.f, C.G / 255.f, C.B / 255.f, C.A / 255.f);
	};
	Out = FMath::Lerp(FMath::Lerp(At(X0, Y0), At(X0 + 1, Y0), Fx), FMath::Lerp(At(X0, Y0 + 1), At(X0 + 1, Y0 + 1), Fx), Fy);
	return true;
}

float SlonkWeather::CoverOf(float Masses, float Cells, float Coverage, float Deck, float WeatherIn)
{
	const float In = FMath::Clamp(WeatherIn, 0.f, 1.f);
	// The material's two smoothsteps about the style's coverage: how far inside a mass, and inside a cell.
	const float Clear = 1.f - Coverage;
	const float Mass = FMath::SmoothStep(Clear - 0.25f, Clear + 0.1f, Masses);
	const float Cell = FMath::SmoothStep(Clear - 0.1f, Clear + 0.1f, Cells);
	// Its Cloud_GlobalCoverage: the style's even bias without the map, a scattered sky's with it; then the map's push
	// (its WeatherAmp 1.4 and CellAmp 0.6).
	const float StyleBias = Coverage * 1.2f - 0.7f + Deck * 0.3f;
	const float Bias = FMath::Lerp(StyleBias, -0.25f + Deck * 0.3f, In) + ((Mass - 0.5f) * 1.4f + (Cell - 0.5f) * 0.6f) * In;
	return FMath::SmoothStep(-0.55f, 0.25f, Bias);
}

float SlonkWeather::ShellFieldOf(float Masses, float Cells, float Coverage, float Deck)
{
	const float Clear = 1.f - Coverage;
	const float Mass = FMath::SmoothStep(Clear - 0.25f, Clear + 0.1f, Masses);
	const float Cell = FMath::SmoothStep(Clear - 0.1f, Clear + 0.1f, Cells);
	return Mass * 0.75f + Cell * 0.25f + Deck * 0.35f;
}

float SlonkWeather::ShellCoverOf(float Masses, float Cells, float Coverage, float Deck)
{
	return FMath::SmoothStep(0.43f, 0.64f, ShellFieldOf(Masses, Cells, Coverage, Deck));
}

float SlonkWeather::ShellCoverMeanOf(float Masses, float Cells, float Coverage, float Deck)
{
	// Seven Gauss-Hermite points over the combined detail (0.6 and 0.4 of its octaves), its spread 0.073 (slonk.Clouds.
	// DetailDebug), and four Gauss-Legendre points over the detail's crossfade (its second phase's weight, even over a
	// phase's life): the old way summed the phases about 0.45, so the detail's mean, 0.501 in one phase, stood at
	// 0.45 + 0.051 / sqrt(w^2 + (1 - w)^2) midway, and the shell's cover with it. Stretched and taken into the field as
	// cloud_storms.py's old way does.
	static const float X[7] = { 0.f, 1.15441f, -1.15441f, 2.36676f, -2.36676f, 3.75044f, -3.75044f };
	static const float Wt[7] = { 0.457143f, 0.240123f, 0.240123f, 0.0307571f, 0.0307571f, 0.000548269f, 0.000548269f };
	static const float WX[4] = { 0.0694318f, 0.330009f, 0.669991f, 0.930568f };
	static const float WW[4] = { 0.173927f, 0.326073f, 0.326073f, 0.173927f };
	const float F0 = ShellFieldOf(Masses, Cells, Coverage, Deck);
	float C = 0.f;
	for (int32 J = 0; J < 4; ++J)
	{
		const float Mean = 0.45f + 0.0514f / FMath::Sqrt(WX[J] * WX[J] + (1.f - WX[J]) * (1.f - WX[J]));
		for (int32 I = 0; I < 7; ++I)
		{
			const float Detail = FMath::Clamp((Mean + 0.073f * X[I] - 0.45f) * 3.5f + 0.5f, 0.f, 1.f);
			C += WW[J] * Wt[I] * FMath::SmoothStep(0.43f, 0.64f, F0 + (Detail - 0.5f) * 0.9f);
		}
	}
	return C;
}

float SlonkWeather::Phi(float X)
{
	return 1.f / (1.f + FMath::Exp(-X * (1.5976f + 0.070566f * X * X)));
}

namespace
{
	/** CloudCover.ush's SlonkCoverAt at the detail's mean: what the shell draws less the bias, the columns' spread, and
	 *  theirs and the detail's together (the detail's at a middling wind). */
	void CoverLevels(float Masses, float Cells, float Type, float Storm, float Deck, float Wind, const SlonkWeather::FCoverCascade& C, float& OutS, float& OutDOP, float& OutOP)
	{
		const float Psi = FMath::Max(FMath::Max(FMath::SmoothStep(0.35f, 0.75f, Type), FMath::Clamp(Deck, 0.f, 1.f)), C.StormSheet * FMath::SmoothStep(0.1f, 0.6f, Storm));
		const float Sig = FMath::Max(FMath::Lerp(C.HeapSpread, C.SheetSpread, Psi), 0.005f);
		const float KD = FMath::Lerp(C.HeapDetail, C.SheetDetail, Psi);
		const float Clr = 1.f - C.Coverage;
		const float Field0 = FMath::SmoothStep(Clr - 0.25f, Clr + 0.1f, Masses) * 0.75f + FMath::SmoothStep(Clr - 0.1f, Clr + 0.1f, Cells) * 0.25f + Deck * 0.35f;
		const float Dm = 0.6f * C.M1 + 0.4f * C.M2;
		OutS = Field0 + 3.15f * (Dm - 0.45f) - C.Bias;
		const float SD = 3.15f * KD * C.DetailSpread * (1.f - 0.34f * FMath::Clamp(Wind, 0.f, 1.f));
		OutOP = Sig;
		OutDOP = FMath::Sqrt(Sig * Sig + SD * SD);
	}
}

float SlonkWeather::CloudCoverOf(float Masses, float Cells, float Type, float Storm, float Deck, const FCoverCascade& C, float Wind)
{
	// (The detail, a spread of its own, averaged out: Phi((S + sD zD) / sigma) over zD is Phi(S / sqrt(sigma^2 + sD^2)).)
	float S = 0.f, DOP = 1.f, OP = 1.f;
	CoverLevels(Masses, Cells, Type, Storm, Deck, Wind, C, S, DOP, OP);
	// (A deck world's whole, as SlonkCoverAt holds it.)
	return FMath::Lerp(FMath::Clamp((Phi(S / DOP) - 0.01f) / 0.98f, 0.f, 1.f), 1.f, FMath::SmoothStep(0.8f, 1.f, Deck));
}

float SlonkWeather::CloudHides(float E, float Ty, float Deck)
{
	const float Thin = FMath::Lerp(0.35f, 0.18f, FMath::SmoothStep(0.35f, 0.75f, Ty));
	const float H = FMath::Lerp(Thin, 1.f, FMath::SmoothStep(0.1f, 5.f, E));
	return FMath::Lerp(H, 1.f, FMath::SmoothStep(0.8f, 1.f, Deck));
}

float SlonkWeather::HeapRise(float Up, float Past)
{
	return 0.05f + 0.3f * Up * Up * (3.f - 2.f * Up) + 0.65f * FMath::Sqrt(FMath::Max(Past, 0.f));
}

float SlonkWeather::SheetRise(float Rise, float C)
{
	return FMath::Lerp(Rise, 1.f, FMath::SmoothStep(0.5f, 0.9f, C));
}

float SlonkWeather::HeapMost(float Most, float C, float Tile, float Org)
{
	const float Held = Tile * 0.25f * (C + 0.15f) / FMath::Max(1.15f - C, 0.05f) * FMath::Lerp(1.f, 8.f, Org);
	return Most * Held / FMath::Pow(FMath::Pow(Most, 4.f) + FMath::Pow(Held, 4.f), 0.25f);
}

float SlonkWeather::HighThin(float CamKm, float E, float Ty, float OnDeck, float TauFull)
{
	const float HighW = FMath::SmoothStep(20.f, 200.f, CamKm) * (1.f - OnDeck);
	const float Hides = FMath::Min(CloudHides(E, Ty, OnDeck), 0.995f);
	return FMath::Pow(FMath::Clamp(-FMath::Loge(1.f - Hides) / FMath::Max(TauFull, 1.0e-3f), 1.0e-3f, 1.f), HighW);
}

float SlonkWeather::CloudCoverFieldOf(float Masses, float Cells, float Type, float Storm, float Deck, const FCoverCascade& C, float Wind)
{
	float S = 0.f, DOP = 1.f, OP = 1.f;
	CoverLevels(Masses, Cells, Type, Storm, Deck, Wind, C, S, DOP, OP);
	// The cloud map's field (CloudCover.ush's SlonkCoverField over SlonkCoverAt) averaged over the detail, seven
	// Gauss-Hermite points of its spread: under a whole cover about the mean cover's, and past it growing as the cloud
	// map's does deep in a deck (from the columns' 99% point: taken at the mean cover's own, the CPU's field stood
	// some 1.5 to 2 under the map's there, and the organisation read a deck as shallower than it draws it).
	static const float X[7] = { 0.f, 1.15441f, -1.15441f, 2.36676f, -2.36676f, 3.75044f, -3.75044f };
	static const float Wt[7] = { 0.457143f, 0.240123f, 0.240123f, 0.0307571f, 0.0307571f, 0.000548269f, 0.000548269f };
	const float SD = FMath::Sqrt(FMath::Max(DOP * DOP - OP * OP, 0.f));
	const float Wd = FMath::SmoothStep(0.8f, 1.f, Deck);
	float E = 0.f;
	for (int32 I = 0; I < 7; ++I)
	{
		const float Si = S + SD * X[I];
		const float Ci = FMath::Lerp(FMath::Clamp((Phi(Si / OP) - 0.01f) / 0.98f, 0.f, 1.f), 1.f, Wd);
		E += Wt[I] * (0.5f - FMath::Sin(FMath::Asin(FMath::Clamp(1.f - 2.f * Ci, -1.f, 1.f)) / 3.f) + C.Kappa * FMath::Max(Si - 2.326f * OP, 0.f) / 0.21f);
	}
	return 0.43f + 0.21f * E;
}

float SlonkWeather::CoverBiasFor(const TArray<FColor>& Pixels, int32 W, int32 H, float Coverage, float Deck, const FCoverCascade& C)
{
	if (W < 2 || H < 2 || Pixels.Num() != W * H) { return C.Bias; }
	// Some 8000 texels on a grid, each weighed by its latitude's share of the ground: the old way's mean cover there (over
	// its detail and its crossfade), and what the cascade's does not depend on the bias (its field, and its spread over
	// the detail and the columns), so the search reads only Phi.
	const int32 Step = FMath::Max(1, (int32)FMath::Sqrt((double)(W * H) / 8000.0));
	struct FT { float S0, DOP, Wt; };
	TArray<FT> Tx;
	double Target = 0.0, WSum = 0.0;
	FCoverCascade Ct = C;
	Ct.Coverage = Coverage;
	Ct.Bias = 0.f;
	for (int32 Y = Step / 2; Y < H; Y += Step)
	{
		const float Wl = FMath::Cos((0.5f - (Y + 0.5f) / H) * PI);
		for (int32 X = Step / 2; X < W; X += Step)
		{
			const FColor& P = Pixels[Y * W + X];
			FT T{ 0.f, 1.f, Wl };
			float OP = 1.f;
			CoverLevels(P.R / 255.f, P.G / 255.f, P.B / 255.f, P.A / 255.f, Deck, 0.5f, Ct, T.S0, T.DOP, OP);
			Tx.Add(T);
			Target += Wl * ShellCoverMeanOf(P.R / 255.f, P.G / 255.f, Coverage, Deck);
			WSum += Wl;
		}
	}
	if (WSum <= 0.0) { return C.Bias; }
	Target /= WSum;
	// The cascade's mean cover falls as the bias rises: halved on until within a ten-thousandth.
	double Lo = -1.0, Hi = 2.5;
	for (int32 It = 0; It < 32 && Hi - Lo > 1.0e-4; ++It)
	{
		const double Mid = 0.5 * (Lo + Hi);
		double M = 0.0;
		for (const FT& T : Tx) { M += T.Wt * FMath::Clamp((Phi((T.S0 - (float)Mid) / T.DOP) - 0.01f) / 0.98f, 0.f, 1.f); }
		(M / WSum > Target ? Lo : Hi) = Mid;
	}
	return (float)(0.5 * (Lo + Hi));
}

FVector SlonkWeather::OrgRegimes(const FOrgPlace& P)
{
	// CloudOrg.ush's SlonkWorldOrgMapTexel, line for line: change the two together.
	const auto S = [](float A, float B, float X) { return FMath::SmoothStep(A, B, X); };
	const float E = (P.Field - 0.43f) / 0.21f, C = S(0.f, 1.f, E);
	const float Land = P.bGroundKnown ? P.Land : 0.f, Warm = P.bGroundKnown ? P.Warm : 0.5f;
	const float LandUp = P.bGroundKnown ? P.LandUp : 0.f, WarmUp = P.bGroundKnown ? P.WarmUp : 0.5f;
	const float Sinks = P.bGroundKnown ? S(0.52f, 0.6f, P.Sinks) : 0.f;
	const float CoolW = P.bGroundKnown ? 1.f - S(0.12f, 0.22f, P.Warm) : 0.f;
	const float CoolSea = Sinks * CoolW;
	const float Sea = 1.f - Land;
	const float Sheet = S(0.35f, 0.75f, P.Type), Heap = 1.f - Sheet;
	const float Windy = S(0.35f, 0.65f, P.WindSpeed);
	const float Calm = 1.f - S(0.05f, 0.3f, P.Storm);
	const float AbsLat = FMath::Abs(P.LatitudeRad);
	const float MidLat = P.bLatitudes ? S(0.42f, 0.68f, AbsLat) * (1.f - S(1.13f, 1.31f, AbsLat)) : 0.5f;
	const float Equatorward = P.bLatitudes ? S(-0.1f, 0.5f, P.TowardEquator) : 0.f;
	const float Colder = S(0.02f, 0.1f, Warm - WarmUp);
	const float ColdAdv = FMath::Max(Equatorward * MidLat, Colder);
	const float Heat = S(0.1f, 0.45f, P.SunUp) * S(0.03f, 0.15f, Warm);
	const float Deckish = S(0.2f, 0.4f, P.Type);
	const float Quiet = 0.6f * CoolW * (1.f - S(0.75f, 1.3f, E)) * (1.f - S(0.08f, 0.3f, P.Cirrus));
	const float RC = FMath::Min(FMath::Min(Calm, Sea), FMath::Min(FMath::Min(Deckish, S(0.55f, 0.8f, C)), FMath::Max(CoolSea, Quiet)));
	const float RS = FMath::Min(FMath::Min(Calm, Heap), FMath::Min(Windy, FMath::Min(S(0.1f, 0.25f, C), 1.f - S(0.8f, 0.95f, C))))
		* FMath::Max(Sea * Colder, Land * Heat);
	const float RO = FMath::Min(FMath::Min(FMath::Min(Calm, Sea), FMath::Min(FMath::Min(Heap, MidLat), FMath::Min(S(0.2f, 0.35f, C), 1.f - S(0.9f, 0.995f, C)))),
		S(0.15f, 0.5f, ColdAdv)) * (1.f - RS);
	return FVector(S(0.f, 0.6f, RC), S(0.f, 0.6f, RO), S(0.f, 0.6f, RS));
}

FVector SlonkWeather::SunThroughLayer(const FVector& PlaceFromCentre, const FVector& ToSun, double LayerRadiusCm, double& OutSunUp)
{
	const FVector Sun = ToSun.GetSafeNormal();
	OutSunUp = 1.0;
	if (Sun.IsNearlyZero()) { return PlaceFromCentre; }
	FVector Through = PlaceFromCentre;
	// The far root of |Place + t Sun| = LayerRadius, for a place under the shell.
	const double B = FVector::DotProduct(PlaceFromCentre, Sun), C = PlaceFromCentre.SizeSquared() - LayerRadiusCm * LayerRadiusCm;
	if (C < 0.0) { Through = PlaceFromCentre + Sun * (-B + FMath::Sqrt(B * B - C)); }
	OutSunUp = FVector::DotProduct(Through.GetSafeNormal(), Sun);
	return Through;
}

float SlonkWeather::DeckShade(float Cover)
{
	return FMath::SmoothStep(0.88f, 0.97f, Cover);
}

void SlonkWeather::SavePng(const TArray<FColor>& Pixels, int32 W, int32 H, const FString& Path)
{
	TArray64<uint8> Png;
	FImageUtils::PNGCompressImageArray(W, H, TArrayView64<const FColor>(Pixels.GetData(), Pixels.Num()), Png);
	FFileHelper::SaveArrayToFile(Png, *Path);
}

TSharedRef<FWeatherImage, ESPMode::ThreadSafe> SlonkWeather::MakeImage(TArray<FColor>&& Pixels, int32 W, int32 H)
{
	TSharedRef<FWeatherImage, ESPMode::ThreadSafe> Img = MakeShared<FWeatherImage, ESPMode::ThreadSafe>();
	Img->W = W; Img->H = H;
	if (Pixels.Num() != W * H || W < 2 || H < 2) { return Img; }
	Img->Mips.Add(MoveTemp(Pixels));
	// The mip chain by hand (a transient texture has none): the shell is a disc a few hundred pixels across from
	// far out, and an unmipped 2k map would shimmer on it.
	int32 PW = W, PH = H;
	while (PW > 1 && PH > 1)
	{
		const int32 CW = PW / 2, CH = PH / 2;
		TArray<FColor> Cur;
		Cur.SetNumUninitialized(CW * CH);
		const TArray<FColor>& Prev = Img->Mips.Last();
		for (int32 Y = 0; Y < CH; ++Y)
		{
			for (int32 X = 0; X < CW; ++X)
			{
				const FColor& A = Prev[(2 * Y) * PW + 2 * X]; const FColor& B = Prev[(2 * Y) * PW + 2 * X + 1];
				const FColor& C = Prev[(2 * Y + 1) * PW + 2 * X]; const FColor& D = Prev[(2 * Y + 1) * PW + 2 * X + 1];
				Cur[Y * CW + X] = FColor((A.R + B.R + C.R + D.R + 2) / 4, (A.G + B.G + C.G + D.G + 2) / 4, (A.B + B.B + C.B + D.B + 2) / 4, (A.A + B.A + C.A + D.A + 2) / 4);
			}
		}
		Img->Mips.Add(MoveTemp(Cur));
		PW = CW; PH = CH;
	}
	return Img;
}

UTexture2D* SlonkWeather::MakeTexture(const TArray<FColor>& Pixels, int32 W, int32 H, const FName& Name)
{
	TArray<FColor> Copy = Pixels;
	return MakeTexture(*MakeImage(MoveTemp(Copy), W, H), Name);
}

UTexture2D* SlonkWeather::MakeTexture(const FWeatherImage& Image, const FName& Name)
{
	check(IsInGameThread());
	if (!Image.IsValid()) { return nullptr; }
	// A name of its own: one made again under a live one's name would be overwritten in place, a hitch while the
	// renderer lets go of the old one.
	UTexture2D* Tex = UTexture2D::CreateTransient(Image.W, Image.H, PF_B8G8R8A8, MakeUniqueObjectName(GetTransientPackage(), UTexture2D::StaticClass(), Name));
	if (!Tex) { return nullptr; }
	Tex->SRGB = false;
	Tex->Filter = TF_Default;
	Tex->AddressX = TA_Wrap;
	Tex->AddressY = TA_Clamp;
	Tex->CompressionSettings = TC_VectorDisplacementmap;
	Tex->NeverStream = true;
#if WITH_EDITORONLY_DATA
	Tex->MipGenSettings = TMGS_NoMipmaps;
#endif
	FTexturePlatformData* PD = Tex->GetPlatformData();
	auto Fill = [](FTexture2DMipMap& Mip, const TArray<FColor>& Px)
	{
		Mip.BulkData.Lock(LOCK_READ_WRITE);
		void* Data = Mip.BulkData.Realloc(Px.Num() * sizeof(FColor));
		FMemory::Memcpy(Data, Px.GetData(), Px.Num() * sizeof(FColor));
		Mip.BulkData.Unlock();
	};
	Fill(PD->Mips[0], Image.Mips[0]);
	int32 MW = Image.W, MH = Image.H;
	for (int32 m = 1; m < Image.Mips.Num(); ++m)
	{
		MW = FMath::Max(MW / 2, 1); MH = FMath::Max(MH / 2, 1);
		FTexture2DMipMap* Mip = new FTexture2DMipMap(MW, MH, 1);
		Fill(*Mip, Image.Mips[m]);
		PD->Mips.Add(Mip);
	}
	Tex->UpdateResource();
	return Tex;
}

bool SlonkWeather::UpdateTexture(UTexture2D* Tex, const TSharedRef<const FWeatherImage, ESPMode::ThreadSafe>& Image)
{
	check(IsInGameThread());
	if (!Tex || !Image->IsValid() || !Tex->GetResource() || Tex->GetSizeX() != Image->W || Tex->GetSizeY() != Image->H || Tex->GetNumMips() != Image->Mips.Num()) { return false; }
	int32 MW = Image->W, MH = Image->H;
	for (int32 m = 0; m < Image->Mips.Num(); ++m)
	{
		// The region and the pixels are held till the render thread has copied them (the image by the cleanup's own hold).
		FUpdateTextureRegion2D* Region = new FUpdateTextureRegion2D(0, 0, 0, 0, (uint32)MW, (uint32)MH);
		TSharedRef<const FWeatherImage, ESPMode::ThreadSafe> Hold = Image;
		Tex->UpdateTextureRegions(m, 1, Region, (uint32)MW * sizeof(FColor), sizeof(FColor), (uint8*)Image->Mips[m].GetData(),
			[Hold](uint8*, const FUpdateTextureRegion2D* R) { delete R; });
		MW = FMath::Max(MW / 2, 1); MH = FMath::Max(MH / 2, 1);
	}
	return true;
}
