// Slonk - the land lab: a world's land as its rock, its wear and its water make it, looked at without the game. One world
// (the land tests' Earth, at the game's grid) is made and worn as the game makes it, and its places of interest are
// picked out of the model: its greatest deltas and some more, its greatest river mouths and some more, falls, lakes and
// their lips, rivers' meetings, great rivers on the flats. Each is sampled off the field at full detail about it, as the game meshes
// it, and drawn twice: as a map from above (the land lit by the sun, contoured, its water by its depth) and as a view
// across it from a little above (a ray cast over a wider square of the same samples, lit and shadowed by a sun, the
// water reflecting the sky, hazed with distance, the world curving away). A card of the world's rivers and lakes against
// the Earth's is written beside them. A run's pictures go to Saved/LandLab/latest, the run before's to prev, so every
// change has its before and after. Under "Lab.Land." (not "Slonk.": it writes pictures, and is run on its own:
// tools/run_tests.sh Lab.Land).

#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Async/ParallelFor.h"
#include "ImageUtils.h"
#include "../LandDetail.h"
#include "../LandValleys.h"
#include "../LandModel.h"
#include "../PlanetTerrain.h"
#include "../TerrainScatter.h"
#include "../WorldGenome.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace SlonkLandLab
{
	/** Saved/LandLab/world.txt's words (none without it): "desert", "winds", "quick", "only=<word>", and the params' and
	 *  the wear's settings as "<name>=<value>". */
	TArray<FString> LabWorldWords()
	{
		FString World;
		FFileHelper::LoadFileToString(World, *(FPaths::ProjectSavedDir() / TEXT("LandLab") / TEXT("world.txt")));
		TArray<FString> Words;
		World.ParseIntoArrayWS(Words);
		return Words;
	}

	/** A world.txt setting's value ("<name>=<value>"), or none. */
	bool LabWorldSetting(const TArray<FString>& Words, const TCHAR* Name, FString& OutValue)
	{
		for (const FString& Wd : Words)
		{
			FString K, V;
			if (Wd.Split(TEXT("="), &K, &V) && K == Name) { OutValue = V; return true; }
		}
		return false;
	}

	/** The land tests' Earth (SlonkLandTests.cpp's LandTestEarth), with water; or, with "desert" in Saved/LandLab/world.txt,
	 *  their desert (LandTestKind's), with water, for its closed basins. With "winds" there too, an Earth's winds (three
	 *  cells, turning the positive way) bring its rain (SlonkLand::MakeRain). */
	FPlanetTerrainParams LabEarth()
	{
		FPlanetTerrainParams P;
		P.Seed = FVector(3.1, 7.7, 1.3);
		P.RadiusCm = 6.371e8;
		P.ReliefCm = SlonkTerrain::ReliefForRadius(0.0016, P.RadiusCm);
		P.OceanDepthCm = SlonkTerrain::ReliefForRadius(0.0008, P.RadiusCm);
		P.Mountains = 0.6f; P.Moisture = 0.55f; P.SnowlineCm = 5.0e5;
		P.Crust = (uint8)ECrust::Continental;
		P.Solvent = (uint8)ESolvent::Water;
		// (Its words as the card's heading reads them, whole: "desert", "winds".)
		const TArray<FString> Words = LabWorldWords();
		if (Words.Contains(TEXT("desert")))
		{
			P.ReliefCm = SlonkTerrain::ReliefForRadius(0.002, P.RadiusCm);
			P.SeaLevel = 0.05f; P.ContinentScale = 2.2f; P.Craters = 0.45f; P.CraterScale = 1.3f; P.Maria = 0.2f; P.IceCapStart = 0.92f;
			P.Mountains = 0.5f; P.Canyons = 0.9f; P.Strata = 0.9f; P.Moisture = 0.05f; P.SnowlineCm = 6.5e5;
			P.CanyonDepthCm = SlonkTerrain::ScaleWithWorld(2.0e5, P.RadiusCm); P.CanyonWidthCm = SlonkTerrain::ScaleWithWorld(1.8e6, P.RadiusCm);
		}
		if (Words.Contains(TEXT("winds"))) { P.WindCells = 3; P.WindSense = 1.f; P.bRainWinds = true; }
		// (Any of its params as asked: "canyons=0", "mountains=0.3", "moisture=0.2", "seed=4".)
		FString V;
		if (LabWorldSetting(Words, TEXT("canyons"), V)) { P.Canyons = FCString::Atof(*V); }
		if (LabWorldSetting(Words, TEXT("mountains"), V)) { P.Mountains = FCString::Atof(*V); }
		if (LabWorldSetting(Words, TEXT("moisture"), V)) { P.Moisture = FCString::Atof(*V); }
		if (LabWorldSetting(Words, TEXT("seed"), V)) { const double F = FCString::Atod(*V); P.Seed = FVector(3.1 + F, 7.7 - 0.37 * F, 1.3 + 0.61 * F); }
		return P;
	}

	/** Which world LabEarth makes, for the card's heading: the Earth or the desert, and whether winds bring its rain. */
	FString LabWorldName()
	{
		const TArray<FString> Words = LabWorldWords();
		return FString(Words.Contains(TEXT("desert")) ? TEXT("the land tests' desert") : TEXT("the land tests' Earth"))
			+ (Words.Contains(TEXT("winds")) ? TEXT(", its rain from its winds") : TEXT(""));
	}

	/** A place to look at: about a direction, a square so wide, looked at from a little above along a way across it. */
	struct FPlace
	{
		FString Name, Caption;
		FVector Dir = FVector::ZAxisVector;
		double ExtentCm = 1.0e6;
		FVector Look = FVector::ZeroVector;	// the way the view looks, on the sphere at Dir (zero: from the sun's side)
		double ElevDeg = 30.0;
		int32 Shape = -1;	// a mouth's shape to draw as the carve grew it (its index in MouthCells), or none
		bool bStraight = false;	// drawn with every river's course the cubic through its cells' middles, unbent
		bool bDry = false;	// drawn without the land model's water (the field's own, and the land as worn)
		bool bNoShapes = false;	// drawn without the rivers' mouths' shapes (no delta, no river run on)
		bool bTile = false;	// drawn with the land eroded finer than the model's cells over its view (LandDetail.h), in place of the small valleys
		TMap<FString, double> TileOpts;	// the tile's settings asked for (cut, creep, passes, area, power, floor)
		bool bFilter = false;	// drawn with the small valleys' erosion filter set as FilterOpts asks (FGullyTune)
		bool bGameTile = false;	// drawn with the game's tiles of land eroded finer than the model's cells (FLandDetailTiles)
		TMap<FString, double> FilterOpts;
		bool bMtn = false;	// drawn with the mountains as Mtn asks (FMountainTune: mfloor, mfilter, mfirst (over the ridges' wavelength), mamp, moct, msteer, mfade, mgain, msettle, mbranch; the valleys' walls' mwamp, mwfirst, mwoct; the snow's msnow)
		FMountainTune Mtn;
	};

	/** Whether a focus word's key is the mountains' (FMountainTune) rather than a tile's or a filter's. */
	bool IsMountainKey(const FString& K)
	{
		return K == TEXT("mfloor") || K == TEXT("mfilter") || K == TEXT("mfirst") || K == TEXT("mamp") || K == TEXT("moct") || K == TEXT("msteer") || K == TEXT("mfade") || K == TEXT("mgain") || K == TEXT("msettle") || K == TEXT("mbranch")
			|| K == TEXT("mwamp") || K == TEXT("mwfirst") || K == TEXT("mwoct") || K == TEXT("msnow");
	}

	void SavePng(const TArray<FColor>& Px, int32 W, int32 H, const FString& Path);

	/** A mouth's shape as the carve grew it, drawn over the place's map (north up, as wide): the sea as its cells saw it
	 *  (blue, the deeper the darker), the land (tan), what it built (green), out of its square grey; its channels (dark, as
	 *  wide as they are, the river's own run on darker), its middle (red) and its course's end (orange). */
	void WriteShape(const FLandDeltaShape& Sh, const FVector& Centre, double ExtentCm, double RadiusCm, const FString& Path)
	{
		constexpr int32 S = 512;
		const FVector Cn = Centre.GetSafeNormal();
		const FVector E1 = FVector::CrossProduct(FMath::Abs(Cn.Z) < 0.99 ? FVector::ZAxisVector : FVector::XAxisVector, Cn).GetSafeNormal();
		const FVector E2 = FVector::CrossProduct(Cn, E1).GetSafeNormal();
		const double Half = 0.5 * ExtentCm, Ds = ExtentCm / S;
		TArray<FColor> Px;
		Px.SetNumUninitialized(S * S);
		for (int32 j = 0; j < S; ++j)
		{
			for (int32 i = 0; i < S; ++i)
			{
				const FVector D = (Cn + (E1 * (-Half + (i + 0.5) * Ds) + E2 * (-Half + (j + 0.5) * Ds)) / RadiusCm).GetSafeNormal();
				const FVector2D L = Sh.Local(D, RadiusCm);
				FLinearColor C(0.5f, 0.5f, 0.5f);
				if (FMath::Abs(L.X) <= Sh.HalfCm && FMath::Abs(L.Y) <= Sh.HalfCm)
				{
					const double Sd = Sh.SdAt(L), B = Sh.BuiltAt(L);
					C = Sd < 0.0 ? FMath::Lerp(FLinearColor(0.35f, 0.6f, 0.85f), FLinearColor(0.05f, 0.15f, 0.4f), (float)FMath::Clamp(-Sd / (8.0 * Sh.CellCm), 0.0, 1.0))
						: FLinearColor(0.82f, 0.74f, 0.58f);
					C = FMath::Lerp(C, FLinearColor(0.35f, 0.6f, 0.25f), (float)FMath::Clamp(B, 0.0, 1.0) * (Sd >= 0.0 ? 1.f : 0.5f));
				}
				Px[(S - 1 - j) * S + i] = C.ToFColor(true);
			}
		}
		auto Dot = [&](const FVector2D& L, double Rcm, FColor Col)
		{
			const FVector D = Sh.Where(L, RadiusCm) - Cn;
			const double Pi = (FVector::DotProduct(D, E1) * RadiusCm + Half) / Ds, Pj = (FVector::DotProduct(D, E2) * RadiusCm + Half) / Ds;
			const double R = FMath::Max(Rcm / Ds, 1.0);
			for (int32 j = FMath::FloorToInt32(Pj - R); j <= FMath::CeilToInt32(Pj + R); ++j)
			{
				for (int32 i = FMath::FloorToInt32(Pi - R); i <= FMath::CeilToInt32(Pi + R); ++i)
				{
					if (i < 0 || j < 0 || i >= S || j >= S || FMath::Square(i + 0.5 - Pi) + FMath::Square(j + 0.5 - Pj) > R * R) { continue; }
					Px[(S - 1 - j) * S + i] = Col;
				}
			}
		};
		for (const FLandDeltaShape::FChannel& Ch : Sh.Channels)
		{
			const FColor Col = Ch.bTrunk ? FColor(10, 20, 60) : FColor(30, 60, 140);
			for (int32 q = 1; q + 1 < Ch.P.Num(); ++q)
			{
				const int32 Ns = FMath::Max(FMath::CeilToInt32((Ch.P[q + 1] - Ch.P[q]).Size() / (0.5 * Ds)), 1);
				for (int32 st = 0; st <= Ns; ++st) { Dot(FMath::Lerp(Ch.P[q], Ch.P[q + 1], (double)st / Ns), 0.5 * FMath::Lerp(Ch.W0, Ch.W1, 0.5), Col); }
			}
		}
		Dot(FVector2D::ZeroVector, 4.0 * Ds, FColor(220, 30, 30));
		if (Sh.Channels.Num() > 0 && Sh.Channels[0].P.Num() > 1) { Dot(Sh.Channels[0].P[1], 3.0 * Ds, FColor(255, 150, 0)); }
		SavePng(Px, S, S, Path);
	}

	/** The field sampled on a square about a direction: S x S samples Ds apart, in the plane tangent there (E1 east, E2
	 *  north), the sample at (i, j) at (-Half + (i + 0.5) Ds, -Half + (j + 0.5) Ds). */
	struct FGrid
	{
		int32 S = 0;
		double Ds = 0.0, Half = 0.0, RadiusCm = 1.0;
		FVector C, E1, E2;
		TArray<float> Ground, Top, River, Rock, Wet, Ice, Salt;
		/** How likely a tree and a clump of reeds are to stand there, as the scatter reckons them (SlonkScatter::PlantsOfSample). */
		TArray<float> Trees, Reeds;
		/** And how likely a mangrove is among the trees, how salt the water beside is, and how much is a beach's sand. */
		TArray<float> Mangroves, Brackish, Beach;
		TArray<uint8> Water;
	};

	FGrid SampleGrid(const FPlanetTerrainParams& P, const FVector& Centre, double ExtentCm, int32 S)
	{
		FGrid G;
		G.S = S; G.Half = 0.5 * ExtentCm; G.Ds = ExtentCm / S; G.RadiusCm = P.RadiusCm;
		G.C = Centre.GetSafeNormal();
		G.E1 = FVector::CrossProduct(FMath::Abs(G.C.Z) < 0.99 ? FVector::ZAxisVector : FVector::XAxisVector, G.C).GetSafeNormal();
		G.E2 = FVector::CrossProduct(G.C, G.E1).GetSafeNormal();
		const int32 Num = S * S;
		G.Ground.SetNumUninitialized(Num); G.Top.SetNumUninitialized(Num); G.River.SetNumUninitialized(Num);
		G.Rock.SetNumUninitialized(Num); G.Wet.SetNumUninitialized(Num); G.Ice.SetNumUninitialized(Num); G.Salt.SetNumUninitialized(Num); G.Water.SetNumUninitialized(Num);
		G.Trees.SetNumUninitialized(Num); G.Reeds.SetNumUninitialized(Num); G.Mangroves.SetNumUninitialized(Num); G.Brackish.SetNumUninitialized(Num); G.Beach.SetNumUninitialized(Num);
		ParallelFor(S, [&](int32 j)
		{
			for (int32 i = 0; i < S; ++i)
			{
				const double X = -G.Half + (i + 0.5) * G.Ds, Y = -G.Half + (j + 0.5) * G.Ds;
				const FVector D = (G.C + (G.E1 * X + G.E2 * Y) / P.RadiusCm).GetSafeNormal();
				const FPlanetTerrainSample Sm = SlonkTerrain::Sample(P, D, G.Ds);
				const int32 k = j * S + i;
				G.Ground[k] = (float)Sm.GroundCm;
				G.Top[k] = (float)(Sm.bWater ? FMath::Max(Sm.WaterCm, Sm.GroundCm) : Sm.HeightCm);
				G.Water[k] = Sm.bWater ? 1 : 0;
				G.River[k] = Sm.River; G.Rock[k] = Sm.Rock; G.Wet[k] = Sm.Wet; G.Ice[k] = Sm.Ice; G.Salt[k] = Sm.Salt;
				double Tr = 0.0, Re = 0.0, Mg = 0.0, Bc = 0.0;
				SlonkScatter::PlantsOfSample(P, D, Sm, Tr, Re, &Mg, &Bc);
				G.Trees[k] = (float)Tr; G.Reeds[k] = (float)Re; G.Mangroves[k] = (float)Mg; G.Brackish[k] = Sm.Brackish; G.Beach[k] = (float)Bc;
			}
		});
		return G;
	}

	/** A grid's value at a place in its plane, bilinearly, clamped to its square. */
	float At(const FGrid& G, const TArray<float>& A, double X, double Y)
	{
		const double Fx = FMath::Clamp((X + G.Half) / G.Ds - 0.5, 0.0, G.S - 1.001), Fy = FMath::Clamp((Y + G.Half) / G.Ds - 0.5, 0.0, G.S - 1.001);
		const int32 I = (int32)Fx, J = (int32)Fy;
		const double U = Fx - I, V = Fy - J;
		const int32 K = J * G.S + I;
		return (float)FMath::Lerp(FMath::Lerp((double)A[K], (double)A[K + 1], U), FMath::Lerp((double)A[K + G.S], (double)A[K + G.S + 1], U), V);
	}

	/** The colour of the ground or the water at a sample (linear); the snow off the steep, as the terrain material lays it
	 *  (its share times 1 - saturate(3 (1 - N.up))). */
	FVector3f Albedo(const FGrid& G, int32 K)
	{
		if (G.Water[K])
		{
			const double Depth = FMath::Max((double)G.Top[K] - (double)G.Ground[K], 0.0) / 100.0;
			const float Deep = (float)(1.0 - FMath::Exp(-Depth / 12.0));
			return FMath::Lerp(FVector3f(0.10f, 0.30f, 0.32f), FVector3f(0.01f, 0.06f, 0.14f), Deep);
		}
		const float H = G.Top[K] / 100.f;
		FVector3f C = FMath::Lerp(FVector3f(0.50f, 0.42f, 0.28f), FVector3f(0.16f, 0.28f, 0.09f), FMath::Clamp(G.Wet[K], 0.f, 1.f));
		C = FMath::Lerp(C, FVector3f(0.68f, 0.60f, 0.43f), 1.0f - FMath::SmoothStep(0.5f, 3.0f, H));	// (sand by the sea, under 0.5 m, fading out by 3 m)
		C = FMath::Lerp(C, FVector3f(0.38f, 0.36f, 0.33f), FMath::Clamp(G.Rock[K], 0.f, 1.f));
		C = FMath::Lerp(C, FVector3f(0.86f, 0.85f, 0.81f), FMath::Clamp(G.Salt[K], 0.f, 1.f));	// (a salt crust)
		const int32 I = K % G.S, J = K / G.S;
		auto T = [&G](int32 Ii, int32 Jj) { return (double)G.Top[FMath::Clamp(Jj, 0, G.S - 1) * G.S + FMath::Clamp(Ii, 0, G.S - 1)]; };
		const double Dx = (T(I + 1, J) - T(I - 1, J)) / (2.0 * G.Ds), Dy = (T(I, J + 1) - T(I, J - 1)) / (2.0 * G.Ds);
		const float Slope = (float)(1.0 - 1.0 / FMath::Sqrt(1.0 + Dx * Dx + Dy * Dy));
		C = FMath::Lerp(C, FVector3f(0.86f, 0.88f, 0.92f), FMath::Clamp(G.Ice[K], 0.f, 1.f) * (1.f - FMath::Clamp(Slope * 3.f, 0.f, 1.f)));
		return C;
	}

	/** The upward normal of the top of the ground or water at a sample, from its neighbours. */
	FVector Normal(const FGrid& G, int32 I, int32 J)
	{
		auto T = [&G](int32 Ii, int32 Jj) { return (double)G.Top[FMath::Clamp(Jj, 0, G.S - 1) * G.S + FMath::Clamp(Ii, 0, G.S - 1)]; };
		const double Dx = (T(I + 1, J) - T(I - 1, J)) / (2.0 * G.Ds), Dy = (T(I, J + 1) - T(I, J - 1)) / (2.0 * G.Ds);
		return FVector(-Dx, -Dy, 1.0).GetSafeNormal();
	}

	FColor ToSrgb(const FVector3f& C)
	{
		auto Q = [](float V) { return (uint8)FMath::Clamp(FMath::RoundToInt32(255.f * FMath::Pow(FMath::Clamp(V, 0.f, 1.f), 1.f / 2.2f)), 0, 255); };
		return FColor(Q(C.X), Q(C.Y), Q(C.Z), 255);
	}

	void SavePng(const TArray<FColor>& Px, int32 W, int32 H, const FString& Path)
	{
		TArray64<uint8> Png;
		FImageUtils::PNGCompressImageArray(W, H, TArrayView64<const FColor>(Px.GetData(), Px.Num()), Png);
		FFileHelper::SaveArrayToFile(Png, *Path);
	}

	/** The map: from above, north up, lit from the north-west, contoured (the step by the relief), with a scale bar. */
	void WriteMap(const FGrid& G, const FString& Path)
	{
		const int32 S = G.S;
		float Lo = TNumericLimits<float>::Max(), Hi = -TNumericLimits<float>::Max();
		for (int32 K = 0; K < S * S; ++K) { if (!G.Water[K]) { Lo = FMath::Min(Lo, G.Top[K]); Hi = FMath::Max(Hi, G.Top[K]); } }
		const double Relief = Hi > Lo ? (Hi - Lo) / 100.0 : 0.0;
		const double Step = 100.0 * (Relief < 20.0 ? 1.0 : Relief < 100.0 ? 5.0 : Relief < 500.0 ? 20.0 : 100.0);
		const FVector Sun = FVector(-0.5, 0.5, 0.707).GetSafeNormal();
		TArray<FColor> Px;
		Px.SetNumUninitialized(S * S);
		ParallelFor(S, [&](int32 j)
		{
			for (int32 i = 0; i < S; ++i)
			{
				const int32 K = j * S + i;
				const double Shade = FMath::Max(FVector::DotProduct(Normal(G, i, j), Sun), 0.0);
				FVector3f C = Albedo(G, K) * (float)(G.Water[K] ? 0.85 + 0.15 * Shade : 0.3 + 0.9 * Shade);
				if (!G.Water[K] && i + 1 < S && j + 1 < S)
				{
					const int64 B = (int64)FMath::FloorToDouble(G.Top[K] / Step);
					if ((!G.Water[K + 1] && (int64)FMath::FloorToDouble(G.Top[K + 1] / Step) != B) || (!G.Water[K + S] && (int64)FMath::FloorToDouble(G.Top[K + S] / Step) != B)) { C *= 0.72f; }
				}
				// (North up: the grid's last row at the picture's top.)
				Px[(S - 1 - j) * S + i] = ToSrgb(C);
			}
		});
		// A scale bar: a round length about a fifth of the square, along the foot.
		const double Want = 2.0 * G.Half / 5.0;
		double Bar = 1.0e4;
		for (const double L : { 1.0e4, 2.0e4, 5.0e4, 1.0e5, 2.0e5, 5.0e5, 1.0e6, 2.0e6, 5.0e6, 1.0e7 }) { if (L <= Want) { Bar = L; } }
		const int32 Len = FMath::RoundToInt32(Bar / G.Ds);
		for (int32 y = S - 14; y < S - 8; ++y)
		{
			for (int32 x = 10; x < 10 + Len && x < S; ++x) { Px[y * S + x] = (y == S - 14 || y == S - 9) ? FColor::Black : FColor::White; }
		}
		SavePng(Px, S, S, Path);
	}

	/** Where the snow lies over a place, as the terrain material shows it (its share off the steep): white on the ground's
	 *  shade, dark, so the snow's pattern reads plainly. North up, as the map. */
	void WriteSnow(const FGrid& G, const FString& Path)
	{
		const int32 S = G.S;
		const FVector Sun = FVector(-0.5, 0.5, 0.707).GetSafeNormal();
		TArray<FColor> Px;
		Px.SetNumUninitialized(S * S);
		ParallelFor(S, [&](int32 j)
		{
			for (int32 i = 0; i < S; ++i)
			{
				const int32 K = j * S + i;
				const FVector Nm = Normal(G, i, j);
				const float Shade = (float)FMath::Max(FVector::DotProduct(Nm, Sun), 0.0);
				FVector3f C(0.05f, 0.10f, 0.22f);
				if (!G.Water[K])
				{
					const float Slope = (float)(1.0 - Nm.Z);
					const float Snow = FMath::Clamp(G.Ice[K], 0.f, 1.f) * (1.f - FMath::Clamp(Slope * 3.f, 0.f, 1.f));
					C = FMath::Lerp(FVector3f(0.16f, 0.13f, 0.10f) * (0.4f + 0.6f * Shade), FVector3f(0.95f, 0.96f, 1.0f) * (0.6f + 0.4f * Shade), Snow);
				}
				Px[(S - 1 - j) * S + i] = ToSrgb(C);
			}
		});
		SavePng(Px, S, S, Path);
	}

	/** What grows over a place, as the scatter would stand it on a living world (its life 1): the ground's colour as the map
	 *  has it, the trees' canopy dark green by how likely a tree is there (as the terrain material paints the forest from
	 *  afar), the mangroves among them a darker teal, the reeds a pale straw green by how likely a clump is (the salt marsh's
	 *  a greyer red), a beach's sand pale, and where the ground is salt the salt scrub's grey green. North up, lit as the
	 *  map. */
	/** The rain the winds bring over a place's map (FLandModel::RainAt; north up, shaded as the map is): the land from tan
	 *  (a fifth of the land's median) through pale (the median) to green (twice it), the water dark. */
	void WriteRain(const FGrid& G, const FLandModel& M, const FString& Path)
	{
		const int32 S = G.S;
		const FVector Sun = FVector(-0.5, 0.5, 0.707).GetSafeNormal();
		TArray<FColor> Px;
		Px.SetNumUninitialized(S * S);
		ParallelFor(S, [&](int32 j)
		{
			for (int32 i = 0; i < S; ++i)
			{
				const int32 K = j * S + i;
				const FVector D = (G.C + (G.E1 * (-G.Half + (i + 0.5) * G.Ds) + G.E2 * (-G.Half + (j + 0.5) * G.Ds)) / G.RadiusCm).GetSafeNormal();
				const double R = M.RainAt(D);
				const FLinearColor Parched(0.72f, 0.55f, 0.32f), Mid(0.9f, 0.88f, 0.8f), Lush(0.12f, 0.5f, 0.2f);
				FLinearColor C = R < 1.0 ? FMath::Lerp(Parched, Mid, (float)FMath::Clamp((R - 0.2) / 0.8, 0.0, 1.0)) : FMath::Lerp(Mid, Lush, (float)FMath::Clamp(R - 1.0, 0.0, 1.0));
				const double Shade = FMath::Max(FVector::DotProduct(Normal(G, i, j), Sun), 0.0);
				C = G.Water[K] ? FLinearColor(0.05f, 0.1f, 0.22f) : C * (float)(0.45 + 0.75 * Shade);
				Px[(S - 1 - j) * S + i] = C.ToFColor(true);
			}
		});
		SavePng(Px, S, S, Path);
	}

	void WritePlants(const FGrid& G, const FString& Path)
	{
		const int32 S = G.S;
		const FVector Sun = FVector(-0.5, 0.5, 0.707).GetSafeNormal();
		TArray<FColor> Px;
		Px.SetNumUninitialized(S * S);
		ParallelFor(S, [&](int32 j)
		{
			for (int32 i = 0; i < S; ++i)
			{
				const int32 K = j * S + i;
				const double Shade = FMath::Max(FVector::DotProduct(Normal(G, i, j), Sun), 0.0);
				FVector3f C = Albedo(G, K);
				if (!G.Water[K])
				{
					// (A beach pale sand; the trees dark green, the mangroves among them a darker teal; the reeds straw, the salt
					// marsh's a greyer red.)
					C = FMath::Lerp(C, FVector3f(0.72f, 0.64f, 0.46f), FMath::Clamp(G.Beach[K], 0.f, 1.f));
					// (The salt scrub's grey green half over the ground where it is salt, off its crust.)
					C = FMath::Lerp(C, FVector3f(0.34f, 0.37f, 0.32f), 0.5f * FMath::SmoothStep(0.1f, 0.5f, G.Brackish[K]) * (1.f - FMath::SmoothStep(0.2f, 0.6f, G.Salt[K])));
					const float Mg = G.Trees[K] > 0.f ? FMath::Clamp(G.Mangroves[K] / G.Trees[K], 0.f, 1.f) : 0.f;
					C = FMath::Lerp(C, FMath::Lerp(FVector3f(0.05f, 0.11f, 0.035f), FVector3f(0.02f, 0.08f, 0.07f), Mg), FMath::Clamp(G.Trees[K] * 1.25f, 0.f, 1.f));
					const float Salty = FMath::SmoothStep(0.05f, 0.3f, G.Brackish[K]);
					C = FMath::Lerp(C, FMath::Lerp(FVector3f(0.50f, 0.50f, 0.20f), FVector3f(0.40f, 0.26f, 0.22f), Salty), FMath::Clamp(G.Reeds[K] * 1.2f, 0.f, 1.f));
				}
				C *= (float)(G.Water[K] ? 0.85 + 0.15 * Shade : 0.3 + 0.9 * Shade);
				Px[(S - 1 - j) * S + i] = ToSrgb(C);
			}
		});
		SavePng(Px, S, S, Path);
	}

	/** The view: a ray cast from a little above over the grid's top, the world curving away under it; lit by a sun from
	 *  behind and to one side of the view, shadowed, the water reflecting the sky with a glint of the sun, hazed. */
	void WriteView(const FGrid& G, const FVector2D& Look, double ElevDeg, double DistCm, const FString& Path, int32 W, int32 H)
	{
		const double Curve = 1.0 / (2.0 * G.RadiusCm);
		auto TopAt = [&G, Curve](double X, double Y) { return (double)At(G, G.Top, X, Y) - (X * X + Y * Y) * Curve; };
		float MaxTop = -TNumericLimits<float>::Max();
		for (const float T : G.Top) { MaxTop = FMath::Max(MaxTop, T); }
		const FVector Target(0.0, 0.0, TopAt(0.0, 0.0));
		const FVector2D L2 = Look.GetSafeNormal();
		const double El = FMath::DegreesToRadians(ElevDeg);
		const FVector Fwd = FVector(L2.X * FMath::Cos(El), L2.Y * FMath::Cos(El), -FMath::Sin(El)).GetSafeNormal();
		const FVector Cam = Target - Fwd * DistCm;
		const FVector Right = FVector::CrossProduct(Fwd, FVector::ZAxisVector).GetSafeNormal();
		const FVector Up = FVector::CrossProduct(Right, Fwd);
		// (The sun behind the view and to its left, 28 degrees up: low enough for the land's shape to read.)
		const double SunAz = FMath::Atan2(L2.Y, L2.X) + FMath::DegreesToRadians(150.0), SunEl = FMath::DegreesToRadians(28.0);
		const FVector Sun(FMath::Cos(SunEl) * FMath::Cos(SunAz), FMath::Cos(SunEl) * FMath::Sin(SunAz), FMath::Sin(SunEl));
		const double TanHalf = FMath::Tan(FMath::DegreesToRadians(30.0));
		const FVector3f Zenith(0.22f, 0.42f, 0.78f), Horizon(0.62f, 0.72f, 0.86f);
		auto SkyAt = [&](const FVector& D) { return FMath::Lerp(Horizon, Zenith, (float)FMath::Clamp(D.Z * 3.0, 0.0, 1.0)); };
		const double Haze = 8.0 * G.Half;
		TArray<FColor> Px;
		Px.SetNumUninitialized(W * H);
		ParallelFor(H, [&](int32 y)
		{
			for (int32 x = 0; x < W; ++x)
			{
				const double U = (2.0 * (x + 0.5) / W - 1.0) * TanHalf, V = (1.0 - 2.0 * (y + 0.5) / H) * TanHalf * H / W;
				const FVector D = (Fwd + Right * U + Up * V).GetSafeNormal();
				FVector3f Col = SkyAt(D);
				// March over the square from where the ray comes into it to where it leaves, more coarsely high over the
				// ground; a hit found to a hundredth of a step.
				double TIn = 0.0, TOut = 1.0e30;
				for (int32 Ax = 0; Ax < 2; ++Ax)
				{
					const double O = Ax == 0 ? Cam.X : Cam.Y, Dd = Ax == 0 ? D.X : D.Y;
					if (FMath::Abs(Dd) < 1.0e-12) { if (FMath::Abs(O) > G.Half) { TOut = -1.0; } continue; }
					double A = (-G.Half - O) / Dd, B = (G.Half - O) / Dd;
					if (A > B) { Swap(A, B); }
					TIn = FMath::Max(TIn, A); TOut = FMath::Min(TOut, B);
				}
				double Tm = TIn, Prev = TIn;
				bool bHit = false;
				for (int32 Steps = 0; Steps < 8000 && Tm < TOut; ++Steps)
				{
					const FVector Pt = Cam + D * Tm;
					if (Pt.Z > MaxTop + 100.0 && D.Z >= 0.0) { break; }
					const double Gap = Pt.Z - TopAt(Pt.X, Pt.Y);
					if (Gap < 0.0)
					{
						double A = Prev, B = Tm;
						for (int32 k = 0; k < 7; ++k) { const double Mid = 0.5 * (A + B); const FVector Pm = Cam + D * Mid; if (Pm.Z - TopAt(Pm.X, Pm.Y) < 0.0) { B = Mid; } else { A = Mid; } }
						Tm = B; bHit = true; break;
					}
					Prev = Tm;
					Tm += FMath::Clamp(0.3 * Gap, 0.5 * G.Ds, 16.0 * G.Ds);
				}
				if (bHit)
				{
					const FVector Pt = Cam + D * Tm;
					const int32 I = FMath::Clamp((int32)((Pt.X + G.Half) / G.Ds), 0, G.S - 1), J = FMath::Clamp((int32)((Pt.Y + G.Half) / G.Ds), 0, G.S - 1);
					const int32 K = J * G.S + I;
					const FVector N = Normal(G, I, J);
					// (In the sun's light, or in the shadow of the ground between.)
					double Lit = 1.0;
					{
						FVector Q = Pt + N * 50.0;
						for (int32 s = 0; s < 160; ++s)
						{
							Q += Sun * (1.5 * G.Ds);
							if (FMath::Abs(Q.X) > G.Half || FMath::Abs(Q.Y) > G.Half || Q.Z > MaxTop + 100.0) { break; }
							if (Q.Z < TopAt(Q.X, Q.Y)) { Lit = 0.0; break; }
						}
					}
					const FVector3f A = Albedo(G, K);
					if (G.Water[K])
					{
						const FVector Wn = FVector::ZAxisVector;
						const double CosV = FMath::Clamp(-FVector::DotProduct(D, Wn), 0.0, 1.0);
						const float Fres = (float)(0.02 + 0.98 * FMath::Pow(1.0 - CosV, 5.0));
						const FVector R = D - 2.0 * FVector::DotProduct(D, Wn) * Wn;
						const float Glint = (float)(FMath::Pow(FMath::Max(FVector::DotProduct(R, Sun), 0.0), 300.0) * 3.0 * Lit);
						Col = FMath::Lerp(A * (float)(0.35 + 0.65 * Lit * FMath::Max(Sun.Z, 0.0)), SkyAt(R), Fres) + FVector3f(Glint);
					}
					else
					{
						const double Diff = FMath::Max(FVector::DotProduct(N, Sun), 0.0) * Lit;
						Col = A * (FVector3f(0.30f, 0.34f, 0.42f) + FVector3f(1.05f, 1.0f, 0.92f) * (float)Diff);
					}
					const float Fog = (float)(0.6 * (1.0 - FMath::Exp(-Tm / Haze)));
					Col = FMath::Lerp(Col, Horizon, Fog);
				}
				Px[y * W + x] = ToSrgb(Col);
			}
		});
		SavePng(Px, W, H, Path);
	}

	/** Least squares slope of Y on X. */
	double Slope(const TArray<double>& Xs, const TArray<double>& Ys)
	{
		const int32 N = FMath::Min(Xs.Num(), Ys.Num());
		if (N < 3) { return 0.0; }
		double Mx = 0.0, My = 0.0;
		for (int32 i = 0; i < N; ++i) { Mx += Xs[i]; My += Ys[i]; }
		Mx /= N; My /= N;
		double Sxy = 0.0, Sxx = 0.0;
		for (int32 i = 0; i < N; ++i) { Sxy += (Xs[i] - Mx) * (Ys[i] - My); Sxx += (Xs[i] - Mx) * (Xs[i] - Mx); }
		return Sxx > 0.0 ? Sxy / Sxx : 0.0;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkLandLabAtlas, "Lab.Land.Atlas", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FSlonkLandLabAtlas::RunTest(const FString& Parameters)
{
	using namespace SlonkLandLab;
	const double T0 = FPlatformTime::Seconds();
	const FPlanetTerrainParams P = LabEarth();
	// (The model's cells along a face, as world.txt asks: "n=512"; else the game's.)
	const TArray<FString> WorldWords = LabWorldWords();
	int32 FaceN = SlonkLand::GameCells;
	{
		FString V;
		if (LabWorldSetting(WorldWords, TEXT("n"), V)) { FaceN = FMath::Clamp(FCString::Atoi(*V), 64, 1024); }
	}
	// (The ranges as world.txt asks, for the model and what is drawn alike (FMountainTune): "floor=0.24" (the finest ridges
	// over the first ridges' wavelength), "first=0.12" (the gullies' first), "widen=1.6 wideocts=3" (the coarsest ridges).)
	const FMountainTune AtlasTuneWas = SlonkTerrain::GMountainTune;
	ON_SCOPE_EXIT { SlonkTerrain::GMountainTune = AtlasTuneWas; };
	// (Falls sheer or as ramps, floors by rock or by steepness alone, the land below a fall sheer or as steep as its rock
	// stands, as world.txt asks: "sheer=0", "plains=0", "cliffs=0".)
	const bool SheerWas = SlonkLand::GSheerFalls, PlainsWas = SlonkLand::GPlainsByRock, CliffsWas = SlonkLand::GFallCliffs;
	ON_SCOPE_EXIT { SlonkLand::GSheerFalls = SheerWas; SlonkLand::GPlainsByRock = PlainsWas; SlonkLand::GFallCliffs = CliffsWas; };
	{
		FString V;
		if (LabWorldSetting(WorldWords, TEXT("sheer"), V)) { SlonkLand::GSheerFalls = FCString::Atoi(*V) != 0; }
		if (LabWorldSetting(WorldWords, TEXT("plains"), V)) { SlonkLand::GPlainsByRock = FCString::Atoi(*V) != 0; }
		if (LabWorldSetting(WorldWords, TEXT("cliffs"), V)) { SlonkLand::GFallCliffs = FCString::Atoi(*V) != 0; }
	}
	{
		FString V;
		if (LabWorldSetting(WorldWords, TEXT("floor"), V)) { SlonkTerrain::GMountainTune.Floor = FCString::Atof(*V); }
		if (LabWorldSetting(WorldWords, TEXT("first"), V)) { SlonkTerrain::GMountainTune.First = FCString::Atof(*V); }
		if (LabWorldSetting(WorldWords, TEXT("widen"), V)) { SlonkTerrain::GMountainTune.Widen = FCString::Atof(*V); }
		if (LabWorldSetting(WorldWords, TEXT("wideocts"), V)) { SlonkTerrain::GMountainTune.WideOctaves = FCString::Atoi(*V); }
	}
	const int32 N = FaceN, NC = 6 * N * N;
	const double CellCm = P.RadiusCm * UE_DOUBLE_PI / (2.0 * N);
	TSharedRef<FLandModel, ESPMode::ThreadSafe> M = SlonkLand::Build(P, N);
	// (The wear's settings as world.txt asks: "passes=40", "rate=0.012", "creep=0.004", "outlet=6", "outcells=1", "beds=1".)
	FErosionSettings Wear = FErosionSettings::For(N);
	{
		FString V;
		if (LabWorldSetting(WorldWords, TEXT("passes"), V)) { Wear.Passes = FCString::Atoi(*V); }
		if (LabWorldSetting(WorldWords, TEXT("rate"), V)) { Wear.Rate = FCString::Atof(*V); }
		if (LabWorldSetting(WorldWords, TEXT("creep"), V)) { Wear.Creep = FCString::Atof(*V); }
		if (LabWorldSetting(WorldWords, TEXT("outlet"), V)) { Wear.OutletWear = FCString::Atof(*V); }
		if (LabWorldSetting(WorldWords, TEXT("outcells"), V)) { Wear.OutletCells = FCString::Atoi(*V); }
		if (LabWorldSetting(WorldWords, TEXT("beds"), V)) { Wear.bLakeBeds = FCString::Atoi(*V) != 0; }
		if (LabWorldSetting(WorldWords, TEXT("start"), V)) { Wear.ChannelStart = FCString::Atof(*V); }
		if (LabWorldSetting(WorldWords, TEXT("cut"), V)) { Wear.MaxCut = FCString::Atof(*V); }
		if (LabWorldSetting(WorldWords, TEXT("gorges"), V)) { Wear.bGorges = FCString::Atoi(*V) != 0; }
		if (LabWorldSetting(WorldWords, TEXT("pools"), V)) { Wear.bFallPools = FCString::Atoi(*V) != 0; }
		UE_LOG(LogTemp, Display, TEXT("LAB wear: passes %d, rate %.4f, creep %.4f"), Wear.Passes, Wear.Rate, Wear.Creep);
	}
	SlonkLand::Erode(*M, P, Wear);
	const double T1 = FPlatformTime::Seconds();
	FPlanetTerrainParams Wet = P; Wet.Land = M;
	// (The same land without its water, for what the water built.)
	TSharedRef<FLandModel, ESPMode::ThreadSafe> Bare = MakeShared<FLandModel, ESPMode::ThreadSafe>(*M);
	Bare->WaterNear.Reset();
	FPlanetTerrainParams Dry = P; Dry.Land = Bare;

	// The run before's pictures kept as the before.
	// ("quick": no places drawn, the card alone, to Saved/LandLab/quick, latest and prev left as they are. "only=<word>":
	// only the places whose names have it drawn, over latest's own, which stays the run before's for the others; each one
	// drawn moves latest's pictures of it to prev first, so it is set beside the run just before it and the others beside
	// theirs, and its index and pages are written as index_only.txt, index_only.html and compare_only.html, of the places
	// drawn alone, leaving the full run's whole.)
	const bool bQuick = WorldWords.Contains(TEXT("quick"));
	FString OnlyWord;
	LabWorldSetting(WorldWords, TEXT("only"), OnlyWord);
	const FString Root = FPaths::ProjectSavedDir() / TEXT("LandLab"), Out = Root / (bQuick ? TEXT("quick") : TEXT("latest")), Prev = Root / TEXT("prev");
	IFileManager& Fm = IFileManager::Get();
	if (Fm.DirectoryExists(*Out) && !bQuick && OnlyWord.IsEmpty())
	{
		Fm.DeleteDirectory(*Prev, false, true);
		Fm.Move(*Prev, *Out, true, true);
	}
	Fm.MakeDirectory(*Out, true);

	// ---- the rain the winds bring, over the whole world (longitude across from the +X axis, north up): the sea dark, the
	// land from tan (a fifth of its mean) through pale (its mean) to green (twice it), shaded by its slope to the west ----
	FString RainCard;
	if (M->HasRain())
	{
		constexpr int32 RW = 1024, RH = 512;
		TArray<FColor> Px;
		Px.SetNumUninitialized(RW * RH);
		TArray<TPair<double, double>> OnLand;	// (each the rain and the point's share of the sphere)
		auto DirAt = [](double U, double V) { const double Lon = U * UE_DOUBLE_TWO_PI, Lat = (0.5 - V) * UE_DOUBLE_PI; return FVector(FMath::Cos(Lat) * FMath::Cos(Lon), FMath::Cos(Lat) * FMath::Sin(Lon), FMath::Sin(Lat)); };
		auto GroundAt = [&](const FVector& D) { return M->Ground0.Num() == NC ? (double)M->Ground0[M->CellAt(D)] + M->DeltaAt(D, CellCm) : 0.0; };
		for (int32 y = 0; y < RH; ++y)
		{
			for (int32 x = 0; x < RW; ++x)
			{
				const FVector D = DirAt((x + 0.5) / RW, (y + 0.5) / RH);
				const double H = GroundAt(D);
				FLinearColor C(0.05f, 0.1f, 0.22f);
				if (H > 0.0)
				{
					const double R = M->RainAt(D);
					OnLand.Emplace(R, FMath::Sqrt(FMath::Max(1.0 - D.Z * D.Z, 0.0)));
					const FLinearColor Parched(0.72f, 0.55f, 0.32f), Mid(0.9f, 0.88f, 0.8f), Lush(0.12f, 0.5f, 0.2f);
					C = R < 1.0 ? FMath::Lerp(Parched, Mid, (float)FMath::Clamp((R - 0.2) / 0.8, 0.0, 1.0)) : FMath::Lerp(Mid, Lush, (float)FMath::Clamp(R - 1.0, 0.0, 1.0));
					const double Hw = GroundAt(DirAt((x - 0.5) / RW, (y + 0.5) / RH));
					const double Shade = FMath::Clamp(1.0 + (H - Hw) / 1.5e5, 0.6, 1.25);
					C = C * (float)Shade;
				}
				Px[y * RW + x] = C.ToFColor(true);
			}
		}
		SavePng(Px, RW, RH, Out / TEXT("rain_world.png"));
		OnLand.Sort([](const TPair<double, double>& A, const TPair<double, double>& B) { return A.Key < B.Key; });
		double Wsum = 0.0, Under = 0.0, Over = 0.0;
		for (const TPair<double, double>& R : OnLand) { Wsum += R.Value; Under += R.Key < 0.5 ? R.Value : 0.0; Over += R.Key > 1.5 ? R.Value : 0.0; }
		auto Q = [&](double F) { double Acc = 0.0; for (const TPair<double, double>& R : OnLand) { Acc += R.Value; if (Acc >= F * Wsum) { return R.Key; } } return 0.0; };
		RainCard = FString::Printf(TEXT("rain the winds bring the land, against the field's own: %.2f / %.2f / %.2f / %.2f / %.2f (1st / 10th / 50th / 90th / 99th centile), %.1f%% under half, %.1f%% over one and a half (rain_world.png)\n"),
			Q(0.01), Q(0.1), Q(0.5), Q(0.9), Q(0.99), 100.0 * Under / FMath::Max(Wsum, 1e-9), 100.0 * Over / FMath::Max(Wsum, 1e-9));
	}

	auto Scatter = [NC](int64 K) { return (int32)((K * 1000003LL) % NC); };
	auto Tangent = [](const FVector& At, const FVector& Way) { return (Way - At * FVector::DotProduct(Way, At)).GetSafeNormal(1.0e-30); };
	TArray<FPlace> Places;

	// ---- deltas: the four reaching furthest, and four more scattered over the world; and two rivers run on across the land
	// to the sea where their courses end short of it ----
	{
		TArray<int32> Ord, Runs;
		TArray<double> ReachOf;
		ReachOf.SetNumZeroed(M->MouthCells.Num());
		for (int32 i = 0; i < M->MouthCells.Num(); ++i)
		{
			FLandDeltaShape Sh;
			if (!M->DeltaShape(i, Sh)) { continue; }
			ReachOf[i] = Sh.ReachCm;
			// (Out of the polar snow, where the sea may be ice.)
			if (FMath::Abs(Sh.O.Z) > 0.75) { continue; }
			(Sh.ReachCm > 0.0 ? Ord : Runs).Add(i);
		}
		Ord.Sort([&](int32 A, int32 B) { return ReachOf[A] > ReachOf[B] || (ReachOf[A] == ReachOf[B] && A < B); });
		Runs.Sort([&](int32 A, int32 B) { return M->DischargeM3s(M->MouthCells[A]) > M->DischargeM3s(M->MouthCells[B]) || (M->DischargeM3s(M->MouthCells[A]) == M->DischargeM3s(M->MouthCells[B]) && A < B); });
		TArray<int32> Pick;
		for (int32 k = 0; k < FMath::Min(4, Ord.Num()); ++k) { Pick.Add(Ord[k]); }
		for (int32 k = 1; k <= 4 && Ord.Num() > 8; ++k) { Pick.AddUnique(Ord[(k * Ord.Num()) / 5]); }
		for (int32 k = 0; k < FMath::Min(2, Runs.Num()); ++k) { Pick.Add(Runs[k]); }
		for (const int32 i : Pick)
		{
			const int32 C = M->MouthCells[i];
			FLandDeltaShape Sh;
			M->DeltaShape(i, Sh);
			const bool bRun = Sh.ReachCm <= 0.0;
			FPlace Pl;
			Pl.Name = bRun ? FString::Printf(TEXT("runon_%d"), C) : FString::Printf(TEXT("delta_%d"), C);
			Pl.Caption = bRun ? FString::Printf(TEXT("a river run on to the sea, %.0f m3/s, %d channel(s)"), M->DischargeM3s(C), Sh.Channels.Num())
				: FString::Printf(TEXT("delta, %.1f km reach, %.0f m3/s, %d channels"), Sh.ReachCm / 1.0e5, M->DischargeM3s(C), Sh.Channels.Num());
			if (bRun)
			{
				// (Over its channel, its course's end to the sea.)
				FVector2D Lo(0.0, 0.0), Hi(0.0, 0.0);
				for (const FLandDeltaShape::FChannel& Ch : Sh.Channels) { for (const FVector2D& Q : Ch.P) { Lo = FVector2D(FMath::Min(Lo.X, Q.X), FMath::Min(Lo.Y, Q.Y)); Hi = FVector2D(FMath::Max(Hi.X, Q.X), FMath::Max(Hi.Y, Q.Y)); } }
				Pl.Dir = Sh.Where(0.5 * (Lo + Hi), P.RadiusCm);
				Pl.ExtentCm = FMath::Max(1.3 * FMath::Max(Hi.X - Lo.X, Hi.Y - Lo.Y), 6.0e5);
			}
			else
			{
				Pl.Dir = Sh.Where(FVector2D(0.35 * Sh.ReachCm, 0.0), P.RadiusCm);
				Pl.ExtentCm = FMath::Max(2.6 * Sh.ReachCm, 6.0e5);
			}
			Pl.Look = -Sh.Ex;	// (from the sea, looking up the river)
			Pl.ElevDeg = 28.0;
			Pl.Shape = i;
			Places.Add(Pl);
		}
	}
	// ---- estuaries: the three widest at their mouths, and three scattered ----
	{
		auto WmOf = [&](int32 i) { return ((M->MouthRecords[i] >> 16) & 0x3FFF) * 1.0e3; };
		TArray<int32> Es;
		for (int32 i = 0; i < M->MouthCells.Num(); ++i)
		{
			const uint32 Rc = M->MouthRecords[i];
			if (((Rc >> 30) & 3) != 2) { continue; }
			if (FMath::Abs(M->RiverPoint(M->MouthCells[i], ((Rc >> 8) & 0xFF) / 255.0).Z) > 0.75) { continue; }
			Es.Add(i);
		}
		Es.Sort([&](int32 A, int32 B) { return WmOf(A) > WmOf(B) || (WmOf(A) == WmOf(B) && A < B); });
		TArray<int32> Pick;
		for (int32 k = 0; k < FMath::Min(3, Es.Num()); ++k) { Pick.Add(Es[k]); }
		for (int32 k = 1; k <= 3 && Es.Num() > 12; ++k) { Pick.AddUnique(Es[(k * Es.Num()) / 4]); }
		for (const int32 i : Pick)
		{
			const int32 C = M->MouthCells[i];
			const uint32 Rc = M->MouthRecords[i];
			const double Tc = ((Rc >> 8) & 0xFF) / 255.0, Lc = (Rc & 0xFF) * 2.5e4;
			const FVector At = M->RiverPoint(C, Tc);
			const FVector Way = Tangent(At, M->RiverPoint(C, FMath::Min(Tc + 0.02, 1.0)) - M->RiverPoint(C, FMath::Max(Tc - 0.02, 0.0)));
			FPlace Pl;
			Pl.Name = FString::Printf(TEXT("estuary_%d"), C);
			Pl.Caption = FString::Printf(TEXT("estuary, its mouth %.1f km wide, its funnel %.0f km, %.0f m3/s"), WmOf(i) / 1.0e5, Lc / 1.0e5, M->DischargeM3s(C));
			// (Over its funnel's wider part, from a little out to sea.)
			Pl.Dir = M->RiverPoint(C, FMath::Max(Tc - 0.4 * Lc / FMath::Max(M->RiverReachCm(C), 1.0), 0.0));
			Pl.ExtentCm = FMath::Clamp(2.5 * Lc, 8.0e5, 3.0e6);
			Pl.Look = Tangent(Pl.Dir, -Way + FVector::CrossProduct(At, Way) * 0.6);	// (from the sea and a little aside, looking up the river)
			Pl.ElevDeg = 28.0;
			Places.Add(Pl);
		}
	}
	// ---- landscapes, picked by their relief (the land without its water: the highest less the lowest of the cell's middle
	// and eight places half a cell about it, over 60,000 cells scattered over the world): the three steepest mountains;
	// hills (at the 70th and 85th centiles of relief); a high plateau (the flattest land 1.5 km and more up); two lowland
	// plains (under 300 m, at the 5th and 15th centiles); and a wide region, 150 km across, over the steepest mountains.
	// Each at least three cells from the others, out of the polar snow. ----
	{
		struct FRel { int32 C; double H, Rel; };
		TArray<FRel> Rs;
		Rs.Reserve(60000);
		for (int64 K = 0; K < 60000; ++K)
		{
			const int32 C = Scatter(K * 7 + 3);
			const FVector D = M->CellDir(C / (N * N), C % N, (C % (N * N)) / N);
			if (FMath::Abs(D.Z) > 0.75) { continue; }
			const double H0 = SlonkTerrain::SampleStructure(Dry, D, 2.0e5).HeightCm;
			if (H0 < 1.0e3) { continue; }
			const FVector E1 = FVector::CrossProduct(FMath::Abs(D.Z) < 0.99 ? FVector::ZAxisVector : FVector::XAxisVector, D).GetSafeNormal(), E2 = FVector::CrossProduct(D, E1);
			double Lo = H0, Hi = H0;
			for (int32 b = 0; b < 8; ++b)
			{
				const double Th = b * UE_DOUBLE_PI / 4.0;
				const double Hb = SlonkTerrain::SampleStructure(Dry, (D + (E1 * FMath::Cos(Th) + E2 * FMath::Sin(Th)) * (0.5 * CellCm / P.RadiusCm)).GetSafeNormal(), 2.0e5).HeightCm;
				Lo = FMath::Min(Lo, Hb); Hi = FMath::Max(Hi, Hb);
			}
			Rs.Add({ C, H0, Hi - Lo });
		}
		Rs.Sort([](const FRel& A, const FRel& B) { return A.Rel > B.Rel || (A.Rel == B.Rel && A.C < B.C); });
		TArray<FVector> Taken;
		auto Far = [&](int32 C) { const FVector D = M->CellDir(C / (N * N), C % N, (C % (N * N)) / N); for (const FVector& T : Taken) { if (FVector::DotProduct(D, T) > FMath::Cos(3.0 * CellCm / P.RadiusCm)) { return false; } } return true; };
		auto AddLand = [&](const FRel& Rr, const TCHAR* Kind, double ExtentCm)
		{
			const FVector D = M->CellDir(Rr.C / (N * N), Rr.C % N, (Rr.C % (N * N)) / N);
			Taken.Add(D);
			FPlace Pl;
			Pl.Name = FString::Printf(TEXT("%s_%d"), Kind, Rr.C);
			Pl.Caption = FString::Printf(TEXT("%s: %.0f m up, %.0f m of relief over a cell"), Kind, Rr.H / 100.0, Rr.Rel / 100.0);
			Pl.Dir = D; Pl.ExtentCm = ExtentCm;
			Pl.ElevDeg = 32.0;
			Places.Add(Pl);
		};
		int32 Got = 0;
		for (int32 k = 0; k < Rs.Num() && Got < 3; ++k) { if (Far(Rs[k].C)) { AddLand(Rs[k], TEXT("mountains"), 3.0e6); ++Got; } }
		// (Ranges about their snowline, out of the polar caps, where the snow lies by the gullies and the sun: the most relief
		// first, the cell's middle within a band under the line to two over it.)
		Got = 0;
		for (int32 k = 0; k < Rs.Num() && Got < 2; ++k)
		{
			const FVector D = M->CellDir(Rs[k].C / (N * N), Rs[k].C % N, (Rs[k].C % (N * N)) / N);
			const double Line = SlonkTerrain::SnowlineCm(P, D), Band = SlonkTerrain::SnowBandCm(Line);
			if (FMath::Abs(D.Z) < P.IceCapStart - 0.1f && Rs[k].H > Line - Band && Rs[k].H < Line + 2.0 * Band && Far(Rs[k].C)) { AddLand(Rs[k], TEXT("snow"), 3.0e6); ++Got; }
		}
		for (const double Cq : { 0.30, 0.15 })
		{
			for (int32 k = FMath::FloorToInt32(Cq * Rs.Num()); k < Rs.Num(); ++k) { if (Far(Rs[k].C)) { AddLand(Rs[k], TEXT("hills"), 3.0e6); break; } }
		}
		// (Closed basins (FLandModel::LakeKind): the deepest of a salt pan's, and a salt lake's shore (a cell of it beside dry
		// land, the deepest such), two of each, 20 km across.)
		if (M->LakeKind.Num() == NC)
		{
			for (const uint8 Kind : { (uint8)2, (uint8)1 })
			{
				TArray<FRel> Ks;
				for (int32 C = 0; C < NC; ++C)
				{
					if (M->LakeKind[C] != Kind) { continue; }
					bool bShore = false;
					const int32 Fc = C / (N * N), Rr = C - Fc * N * N;
					for (int32 dj = -1; dj <= 1; ++dj) { for (int32 di = -1; di <= 1; ++di) { const int32 X = M->CellOff(Fc, Rr % N + di, Rr / N + dj); bShore |= X >= 0 && M->Lake[X] < 100.f; } }
					if (Kind == 2 ? M->DownOf(C) < 0 : bShore) { Ks.Add({ C, (double)M->Surface[C], (double)M->Lake[C] }); }
				}
				Ks.Sort([](const FRel& A, const FRel& B) { return A.Rel > B.Rel || (A.Rel == B.Rel && A.C < B.C); });
				int32 GotK = 0;
				for (int32 k = 0; k < Ks.Num() && GotK < 2; ++k) { if (Far(Ks[k].C)) { AddLand(Ks[k], Kind == 2 ? TEXT("pan") : TEXT("saltlake"), 2.0e6); ++GotK; } }
			}
		}
		{
			int32 Best = -1;
			for (int32 k = Rs.Num() - 1; k >= 0 && Best < 0; --k) { if (Rs[k].H >= 1.5e5 && Far(Rs[k].C)) { Best = k; } }
			if (Best >= 0) { AddLand(Rs[Best], TEXT("plateau"), 3.0e6); }
		}
		{
			TArray<FRel> Low;
			for (const FRel& Rr : Rs) { if (Rr.H < 3.0e4) { Low.Add(Rr); } }
			for (const double Cq : { 0.95, 0.85 })
			{
				for (int32 k = FMath::FloorToInt32(Cq * Low.Num()); k < Low.Num(); ++k) { if (Far(Low[k].C)) { AddLand(Low[k], TEXT("plain"), 3.0e6); break; } }
			}
		}
		if (Rs.Num() > 0)
		{
			FPlace Pl;
			const int32 C = Rs[0].C;
			Pl.Name = FString::Printf(TEXT("region_%d"), C);
			Pl.Caption = FString::Printf(TEXT("the region about the steepest mountains, 150 km across"));
			Pl.Dir = M->CellDir(C / (N * N), C % N, (C % (N * N)) / N); Pl.ExtentCm = 1.5e7;
			Pl.ElevDeg = 35.0;
			Places.Add(Pl);
		}
	}
	// ---- the deepest rain shadow, where the winds bring rain (world.txt's "winds"): of the crests 1.5 km up and more where
	// the wind blows (a fifth of a jet's), the one whose land 120 km up the wind is wettest against the land as far down
	// it, looked at from the windward side; none where the lee is the wetter (a band of the circulation's, not a shadow) ----
	if (M->HasRain() && M->Ground0.Num() == NC)
	{
		double BestRatio = 0.0;
		FVector BestAt = FVector::ZeroVector, BestWet = FVector::ZeroVector, BestDry = FVector::ZeroVector;
		const double Arm = 1.2e7 / P.RadiusCm;
		for (int32 C = 0; C < NC; C += 7)
		{
			if (M->Ground0[C] < 1.5e5) { continue; }
			const FVector At = M->CellDir(C / (N * N), C % N, (C % (N * N)) / N);
			const FVector Wind = SlonkLand::RainWindAt(P, At);
			if (Wind.Size() < 0.2) { continue; }
			const FVector Way = Wind.GetSafeNormal();
			const FVector A = (At - Way * Arm).GetSafeNormal(), B = (At + Way * Arm).GetSafeNormal();
			const double Ha = M->Ground0[M->CellAt(A)], Hb = M->Ground0[M->CellAt(B)];
			// (Both feet land, and well under the crest: a range between them.)
			if (Ha <= 0.0 || Hb <= 0.0 || M->Ground0[C] - FMath::Max(Ha, Hb) < 1.0e5) { continue; }
			const double Ra = M->RainAt(A), Rb = M->RainAt(B);
			if (Ra <= Rb) { continue; }
			const double Ratio = Ra / FMath::Max(Rb, 0.05);
			if (Ratio > BestRatio) { BestRatio = Ratio; BestAt = At; BestWet = A; BestDry = B; }
		}
		if (BestRatio > 0.0)
		{
			FPlace Pl;
			Pl.Name = TEXT("rainshadow");
			Pl.Caption = FString::Printf(TEXT("a rain shadow: %.2f of the median rain on the windward side, %.2f in the lee, 240 km apart across a crest %.0f m up"),
				M->RainAt(BestWet), M->RainAt(BestDry), M->Ground0[M->CellAt(BestAt)] / 100.0);
			Pl.Dir = BestAt; Pl.ExtentCm = 3.6e7;
			Pl.Look = Tangent(BestAt, BestDry - BestWet);	// (from the wet side, across the crest to the dry)
			Pl.ElevDeg = 35.0;
			Places.Add(Pl);
		}
	}
	// ---- streams joining great rivers (500 m3/s and more): the three greatest streams, and three scattered ----
	{
		TArray<int32> Js;
		for (int32 C = 0; C < NC; ++C)
		{
			if (!M->IsRiver(C) || M->Lake[C] >= 100.f || M->DischargeM3s(C) < 50.0) { continue; }
			const int32 R = M->DownOf(C);
			if (R < 0 || !M->IsRiver(R) || M->Lake[R] >= 100.f || M->UpOf(R) == C || M->DischargeM3s(R) < 500.0 || M->DownOf(R) < 0) { continue; }
			if (FMath::Abs(M->RiverPoint(C, 1.0).Z) > 0.75) { continue; }
			Js.Add(C);
		}
		Js.Sort([&](int32 A, int32 B) { return M->DischargeM3s(A) > M->DischargeM3s(B) || (M->DischargeM3s(A) == M->DischargeM3s(B) && A < B); });
		TArray<int32> Pick;
		for (int32 k = 0; k < FMath::Min(3, Js.Num()); ++k) { Pick.Add(Js[k]); }
		for (int32 k = 1; k <= 3 && Js.Num() > 12; ++k) { Pick.AddUnique(Js[(k * Js.Num()) / 4]); }
		for (const int32 C : Pick)
		{
			const int32 R = M->DownOf(C);
			const FVector At = M->RiverPoint(C, 1.0);
			const double Plain = 8.0 * 300.0 * FMath::Sqrt(M->DischargeM3s(R)) + 2.0e4;	// (its floodplain to a side: eight widths and 200 m)
			FPlace Pl;
			Pl.Name = FString::Printf(TEXT("join_%d"), C);
			Pl.Caption = FString::Printf(TEXT("a stream of %.0f m3/s joining a river of %.0f m3/s"), M->DischargeM3s(C), M->DischargeM3s(R));
			// (About the join, from down the great river looking up it.)
			Pl.Dir = At; Pl.ExtentCm = FMath::Max(5.0 * Plain, 6.0e5);
			Pl.Look = -Tangent(At, M->RiverPoint(R, 0.05) - At);
			Pl.ElevDeg = 28.0;
			Places.Add(Pl);
		}
	}
	// ---- river mouths into the sea: the three greatest, and three scattered ----
	{
		TArray<int32> Ms;
		for (int32 C = 0; C < NC; ++C)
		{
			if (!M->IsRiver(C) || M->Lake[C] >= 100.f) { continue; }
			const int32 R = M->DownOf(C);
			if (M->DownOf(R) < 0 && M->Surface[R] <= 0.f && M->Lake[R] < 100.f && M->DischargeM3s(C) >= 200.0) { Ms.Add(C); }
		}
		Ms.Sort([&](int32 A, int32 B) { return M->DischargeM3s(A) > M->DischargeM3s(B); });
		TArray<int32> Pick;
		for (int32 k = 0; k < FMath::Min(3, Ms.Num()); ++k) { Pick.Add(k); }
		for (int32 k = 1; k <= 3 && Ms.Num() > 12; ++k) { Pick.AddUnique((k * Ms.Num()) / 4); }
		for (const int32 k : Pick)
		{
			const int32 C = Ms[k];
			// (About where its course first runs over the sea, the land without its water.)
			double Tc = 1.0;
			for (int32 q = 0; q <= 64; ++q) { if (SlonkTerrain::SampleStructure(Dry, M->RiverPoint(C, q / 64.0), 0.0).HeightCm < 0.0) { Tc = q / 64.0; break; } }
			const FVector At = M->RiverPoint(C, Tc);
			const FVector Way = Tangent(At, M->RiverPoint(C, FMath::Min(Tc + 0.02, 1.0)) - M->RiverPoint(C, FMath::Max(Tc - 0.02, 0.0)));
			FPlace Pl;
			Pl.Name = FString::Printf(TEXT("mouth_%d"), C);
			Pl.Caption = FString::Printf(TEXT("a river into the sea, %.0f m3/s"), M->DischargeM3s(C));
			Pl.Dir = At; Pl.ExtentCm = 1.2e6;
			Pl.Look = Tangent(At, -Way + FVector::CrossProduct(At, Way) * 0.6);	// (from the sea and a little aside, looking up the river)
			Pl.ElevDeg = 28.0;
			Places.Add(Pl);
		}
	}
	// ---- falls: the two highest, and two scattered ----
	{
		struct FFall { int32 C; double Tf, H; };
		TArray<FFall> Fs;
		for (int32 C = 0; C < NC; ++C)
		{
			const uint32 Fl = M->RiverFall(C);
			if (Fl == 0) { continue; }
			const int32 R = M->DownOf(C);
			const double Tf = ((((Fl >> 8) & 7) + (Fl & 0xFF) / 256.0)) / 8.0, Hw = 2.0 * M->RiverFallHalfT(C);
			const double H = M->RiverLevelAt(C, R, FMath::Max(Tf - Hw, 0.0)) - M->RiverLevelAt(C, R, FMath::Min(Tf + Hw, 1.0));
			if (H >= 3000.0) { Fs.Add({ C, Tf, H }); }
		}
		Fs.Sort([](const FFall& A, const FFall& B) { return A.H > B.H; });
		TArray<int32> Pick;
		for (int32 k = 0; k < FMath::Min(2, Fs.Num()); ++k) { Pick.Add(k); }
		for (int32 k = 1; k <= 2 && Fs.Num() > 6; ++k) { Pick.AddUnique((k * Fs.Num()) / 3); }
		for (const int32 k : Pick)
		{
			const FFall& Fa = Fs[k];
			const FVector At = M->RiverPoint(Fa.C, Fa.Tf);
			FPlace Pl;
			Pl.Name = FString::Printf(TEXT("fall_%d"), Fa.C);
			Pl.Caption = FString::Printf(TEXT("fall, %.0f m, %.0f m3/s"), Fa.H / 100.0, M->DischargeM3s(Fa.C));
			Pl.Dir = At; Pl.ExtentCm = 3.0e5;
			Pl.Look = -Tangent(At, M->RiverPoint(Fa.C, FMath::Min(Fa.Tf + 0.01, 1.0)) - At);	// (from downstream, looking up)
			Pl.ElevDeg = 18.0;
			Places.Add(Pl);
		}
	}
	// ---- lakes: the two greatest and one scattered, and the lip each runs out over ----
	{
		TArray<int32> Comp;
		Comp.Init(-1, NC);
		TArray<TArray<int32>> Lakes;
		for (int32 C = 0; C < NC; ++C)
		{
			if (Comp[C] >= 0 || M->Lake[C] < 100.f) { continue; }
			TArray<int32> Cells, Stack;
			Stack.Add(C); Comp[C] = Lakes.Num();
			while (Stack.Num() > 0)
			{
				const int32 X = Stack.Pop(EAllowShrinking::No);
				Cells.Add(X);
				for (int32 K = 0; K < 8; ++K) { const int32 Nb = M->Neighbour(X, K); if (Comp[Nb] < 0 && M->Lake[Nb] >= 100.f) { Comp[Nb] = Lakes.Num(); Stack.Add(Nb); } }
			}
			Lakes.Add(MoveTemp(Cells));
		}
		TArray<int32> Ord;
		for (int32 i = 0; i < Lakes.Num(); ++i) { if (Lakes[i].Num() >= 3) { Ord.Add(i); } }
		Ord.Sort([&](int32 A, int32 B) { return Lakes[A].Num() > Lakes[B].Num(); });
		TArray<int32> Pick;
		for (int32 k = 0; k < FMath::Min(2, Ord.Num()); ++k) { Pick.Add(Ord[k]); }
		if (Ord.Num() > 10) { Pick.AddUnique(Ord[Ord.Num() / 4]); }
		for (const int32 i : Pick)
		{
			FVector Sum = FVector::ZeroVector;
			int32 Lip = -1;
			for (const int32 X : Lakes[i])
			{
				Sum += M->CellDir(X / (N * N), X % N, (X % (N * N)) / N);
				const int32 R = M->DownOf(X);
				if (R >= 0 && M->Lake[R] < 100.f && M->IsRiver(X)) { Lip = X; }
			}
			FPlace Pl;
			Pl.Name = FString::Printf(TEXT("lake_%d"), Lakes[i][0]);
			Pl.Caption = FString::Printf(TEXT("lake, %d cells, its level %.0f m"), Lakes[i].Num(), M->Surface[Lakes[i][0]] / 100.0);
			Pl.Dir = Sum.GetSafeNormal();
			Pl.ExtentCm = FMath::Clamp(2.5 * FMath::Sqrt((double)Lakes[i].Num()) * CellCm, 2.0e6, 1.2e7);
			Pl.ElevDeg = 35.0;
			Places.Add(Pl);
			// (Its shore up close: between a cell of it beside dry land, the middle one of those in cell order, and that land.)
			{
				TArray<TPair<int32, int32>> Edge;
				for (const int32 X : Lakes[i])
				{
					for (int32 K = 0; K < 4; ++K)
					{
						const int32 Y = M->Neighbour(X, K);
						if (M->Lake[Y] < 5.f && M->Surface[Y] > 0.f && !M->IsRiver(Y)) { Edge.Add({ X, Y }); break; }
					}
				}
				if (Edge.Num() > 0)
				{
					const TPair<int32, int32> E = Edge[Edge.Num() / 2];
					const FVector Dx = M->CellDir(E.Key / (N * N), E.Key % N, (E.Key % (N * N)) / N), Dy = M->CellDir(E.Value / (N * N), E.Value % N, (E.Value % (N * N)) / N);
					FPlace Sp;
					Sp.Name = FString::Printf(TEXT("shore_%d"), E.Key);
					Sp.Caption = FString::Printf(TEXT("a lake's shore up close, %d cells, its level %.0f m"), Lakes[i].Num(), M->Surface[E.Key] / 100.0);
					Sp.Dir = (Dx + Dy).GetSafeNormal();
					Sp.ExtentCm = 1.2e6;
					Sp.ElevDeg = 30.0;
					Places.Add(Sp);
				}
			}
			if (Lip >= 0)
			{
				const FVector At = M->RiverPoint(Lip, 0.3);
				FPlace Lp;
				Lp.Name = FString::Printf(TEXT("lip_%d"), Lip);
				Lp.Caption = FString::Printf(TEXT("a lake's outflow over its lip, %.0f m3/s"), M->DischargeM3s(Lip));
				Lp.Dir = At; Lp.ExtentCm = 6.0e5;
				Lp.Look = Tangent(At, M->RiverPoint(Lip, 0.35) - At);
				Lp.ElevDeg = 25.0;
				Places.Add(Lp);
			}
		}
	}
	// ---- where great rivers meet: two ----
	{
		TArray<int32> Js;
		for (int32 R = 0; R < NC; ++R)
		{
			if (!M->IsRiver(R)) { continue; }
			int32 Big = 0;
			for (int32 K = 0; K < 8; ++K) { const int32 Nb = M->Neighbour(R, K); Big += M->DownOf(Nb) == R && M->IsRiver(Nb) && M->DischargeM3s(Nb) >= 400.0 ? 1 : 0; }
			if (Big >= 2) { Js.Add(R); }
		}
		Js.Sort([&](int32 A, int32 B) { return M->DischargeM3s(A) > M->DischargeM3s(B); });
		for (int32 k = 0; k < FMath::Min(2, Js.Num()); ++k)
		{
			const int32 R = Js[k * FMath::Max(Js.Num() / 2, 1) % Js.Num()];
			FPlace Pl;
			Pl.Name = FString::Printf(TEXT("meet_%d"), R);
			Pl.Caption = FString::Printf(TEXT("rivers meeting, %.0f m3/s on"), M->DischargeM3s(R));
			Pl.Dir = M->CellDir(R / (N * N), R % N, (R % (N * N)) / N); Pl.ExtentCm = 1.0e6;
			Pl.ElevDeg = 35.0;
			Places.Add(Pl);
		}
	}
	// ---- great rivers on the flats: three scattered ----
	{
		int32 Found = 0;
		for (int64 Kc = 0; Kc < NC && Found < 3; ++Kc)
		{
			const int32 C = Scatter(Kc + 17);
			if (!M->IsRiver(C) || M->DischargeM3s(C) < 1000.0 || M->Lake[C] >= 100.f) { continue; }
			const int32 R = M->DownOf(C);
			if (M->Lake[R] >= 100.f || M->DownOf(R) < 0) { continue; }
			if ((M->Surface[C] - M->Surface[R]) / CellCm > 2.0e-4) { continue; }
			++Found;
			const FVector At = M->RiverPoint(C, 0.5);
			FPlace Pl;
			Pl.Name = FString::Printf(TEXT("flats_%d"), C);
			Pl.Caption = FString::Printf(TEXT("a great river on the flats, %.0f m3/s"), M->DischargeM3s(C));
			Pl.Dir = At; Pl.ExtentCm = 1.2e6;
			{
				const FVector Way = Tangent(At, M->RiverPoint(C, 0.55) - At);
				Pl.Look = Tangent(At, Way + FVector::CrossProduct(At, Way) * 0.9);	// (across the river at an angle, its course reading)
			}
			Pl.ElevDeg = 32.0;
			Places.Add(Pl);
		}
	}

	// ---- gorges: where a river must cut deepest through the land as drawn on its way (the worlds lab's "a river's way through
	// land over it"), two cut 300 to 800 m, two over 1500 m, scattered; from 40,000 river cells at the most, as a world with
	// its ranges spaced wide may have none so deep ----
	{
		FPlanetTerrainParams DryNs = Dry; DryNs.bSmallValleys = false;
		int32 Found[2] = { 0, 0 }, Looked = 0;
		for (int64 Kc = 0; Kc < NC && (Found[0] < 2 || Found[1] < 2) && Looked < 40000; ++Kc)
		{
			const int32 C = Scatter(Kc + 29);
			if (!M->IsRiver(C) || M->Lake[C] >= 100.f) { continue; }
			++Looked;
			const int32 R = M->DownOf(C);
			double Over = 0.0, AtT = 0.5;
			for (int32 k = 0; k <= 16; ++k)
			{
				const double O = SlonkTerrain::SampleStructureHeightCm(DryNs, M->RiverPoint(C, k / 16.0), 0.0) - M->RiverLevelAt(C, R, k / 16.0);
				if (O > Over) { Over = O; AtT = k / 16.0; }
			}
			const int32 Band = Over >= 3.0e4 && Over <= 8.0e4 ? 0 : (Over >= 1.5e5 ? 1 : -1);
			if (Band < 0 || Found[Band] >= 2) { continue; }
			++Found[Band];
			const FVector At = M->RiverPoint(C, AtT);
			FPlace Pl;
			Pl.Name = FString::Printf(TEXT("gorge_%d"), C);
			Pl.Caption = FString::Printf(TEXT("a river through land %.0f m over it, %.0f m3/s"), Over / 100.0, M->DischargeM3s(C));
			Pl.Dir = At; Pl.ExtentCm = 1.5e6;
			{
				const FVector Way = Tangent(At, M->RiverPoint(C, FMath::Min(AtT + 0.05, 1.0)) - M->RiverPoint(C, FMath::Max(AtT - 0.05, 0.0)));
				Pl.Look = Tangent(At, Way + FVector::CrossProduct(At, Way) * 0.6);	// (along the river at an angle, into the cut)
			}
			Pl.ElevDeg = 35.0;
			Places.Add(Pl);
		}
	}

	// ---- places asked for (Saved/LandLab/focus.txt, a line each: a name, then cell:<index> or dir:x,y,z, then how many km
	// across), drawn first ----
	{
		FString Focus;
		if (FFileHelper::LoadFileToString(Focus, *(FPaths::ProjectSavedDir() / TEXT("LandLab") / TEXT("focus.txt"))))
		{
			TArray<FString> Lines;
			Focus.ParseIntoArrayLines(Lines);
			TArray<FPlace> Asked;
			for (const FString& Ln : Lines)
			{
				TArray<FString> W;
				Ln.ParseIntoArrayWS(W);
				if (W.Num() < 3 || W[0].StartsWith(TEXT("#"))) { continue; }
				FPlace Pl;
				Pl.Name = TEXT("focus_") + W[0];
				Pl.ExtentCm = FCString::Atod(*W[2]) * 1.0e5;
				if (W[1].StartsWith(TEXT("cell:")))
				{
					const int32 C = FCString::Atoi(*W[1].Mid(5));
					if (C < 0 || C >= NC) { continue; }
					Pl.Dir = M->CellDir(C / (N * N), C % N, (C % (N * N)) / N);
				}
				else if (W[1].StartsWith(TEXT("dir:")))
				{
					TArray<FString> X;
					W[1].Mid(4).ParseIntoArray(X, TEXT(","));
					if (X.Num() != 3) { continue; }
					Pl.Dir = FVector(FCString::Atod(*X[0]), FCString::Atod(*X[1]), FCString::Atod(*X[2])).GetSafeNormal();
				}
				else { continue; }
				// (With "probe" after it: the river cells within two cells, logged.)
				if (W.Num() > 3 && W[3] == TEXT("probe"))
				{
					const FVector E1 = FVector::CrossProduct(FMath::Abs(Pl.Dir.Z) < 0.99 ? FVector::ZAxisVector : FVector::XAxisVector, Pl.Dir).GetSafeNormal(), E2 = FVector::CrossProduct(Pl.Dir, E1);
					auto Km = [&](const FVector& D) { return FString::Printf(TEXT("(%.1f, %.1f) km"), FVector::DotProduct(D - Pl.Dir, E1) * P.RadiusCm / 1.0e5, FVector::DotProduct(D - Pl.Dir, E2) * P.RadiusCm / 1.0e5); };
					for (int32 i2 = 0; i2 < M->MouthCells.Num(); ++i2)
					{
						FLandDeltaShape S2;
						if (!M->DeltaShape(i2, S2)) { continue; }
						const FVector2D L2 = S2.Local(Pl.Dir, P.RadiusCm);
						if (FMath::Abs(L2.X) > S2.HalfCm + 2.0e6 || FMath::Abs(L2.Y) > S2.HalfCm + 2.0e6 || FVector::DotProduct(Pl.Dir, S2.O) < 0.0) { continue; }
						UE_LOG(LogTemp, Display, TEXT("LAB-PROBE shape of mouth %d: middle at %s, half %.1f km, reach %.1f km, %d channels"), M->MouthCells[i2], *Km(S2.O), S2.HalfCm / 1.0e5, S2.ReachCm / 1.0e5, S2.Channels.Num());
						for (int32 c = 0; c < S2.Channels.Num(); ++c)
						{
							FString Pts;
							for (const FVector2D& Q : S2.Channels[c].P) { Pts += Km(S2.Where(Q, P.RadiusCm)) + TEXT(" "); }
							UE_LOG(LogTemp, Display, TEXT("LAB-PROBE   channel %d (%s, %.0f m wide): %s"), c, S2.Channels[c].bTrunk ? TEXT("its river's") : TEXT("an arm"), S2.Channels[c].W0 / 100.0, *Pts);
						}
					}
					// (And the land and its water along four lines across the place, every 2 km.)
					for (const double Yk : { -6.0, -3.0, 3.0, 6.0 })
					{
						FString Row;
						for (double Xk = -14.0; Xk <= 14.01; Xk += 2.0)
						{
							const FVector D = (Pl.Dir + (E1 * Xk + E2 * Yk) * (1.0e5 / P.RadiusCm)).GetSafeNormal();
							const double G0 = SlonkTerrain::SampleStructure(Dry, D, 0.0).HeightCm;
							const FLandWater Lw = M->WaterAt(D, 5000.0, G0);
							const FPlanetTerrainSample Sm = SlonkTerrain::SampleStructure(Wet, D, 5000.0);
							Row += FString::Printf(TEXT(" [%.0f: %.0f>%.0f b%.2f f%.2f w%.2f]"), Xk, G0, Lw.GroundCm, Lw.Banks, Lw.Fan, Sm.Wet);
						}
						UE_LOG(LogTemp, Display, TEXT("LAB-PROBE line y %.0f km:%s"), Yk, *Row);
					}
					// (And, with "line:x0,y0,x1,y1,n" after it, n samples along that line, in km from the place's middle: the land
					// without its water > with the model's water > as drawn, all cm.)
					for (int32 w = 4; w < W.Num(); ++w)
					{
						if (!W[w].StartsWith(TEXT("line:"))) { continue; }
						TArray<FString> X;
						W[w].Mid(5).ParseIntoArray(X, TEXT(","));
						if (X.Num() != 5) { continue; }
						const double X0 = FCString::Atod(*X[0]), Y0 = FCString::Atod(*X[1]), X1 = FCString::Atod(*X[2]), Y1 = FCString::Atod(*X[3]);
						const int32 Ns = FMath::Clamp(FCString::Atoi(*X[4]), 2, 400);
						FString Row;
						for (int32 q = 0; q < Ns; ++q)
						{
							const double U = q / (Ns - 1.0), Xk = FMath::Lerp(X0, X1, U), Yk = FMath::Lerp(Y0, Y1, U);
							const FVector D = (Pl.Dir + (E1 * Xk + E2 * Yk) * (1.0e5 / P.RadiusCm)).GetSafeNormal();
							const double G0 = SlonkTerrain::SampleStructure(Dry, D, 0.0).HeightCm;
							const FLandWater Lw = M->WaterAt(D, 2000.0, G0);
							const double Drawn = SlonkTerrain::SampleStructure(Wet, D, 2000.0).HeightCm;
							Row += FString::Printf(TEXT(" [%.2f,%.2f: %.0f>%.0f>%.0f b%.2f%s s%.1f]"), Xk, Yk, G0, Lw.GroundCm, Drawn, Lw.Banks, Lw.bWater ? *FString::Printf(TEXT(" w%.0f"), Lw.LevelCm) : TEXT(""), FMath::Clamp(Lw.RiverS, -99.f, 99.f));
						}
						UE_LOG(LogTemp, Display, TEXT("LAB-PROBE %s:%s"), *W[w], *Row);
					}
					// (And the place's own cell's water on down, and up its main stem: each cell's level, land, lake and bed.)
					{
						auto Chain = [&](const TCHAR* Way, int32 From, bool bDown)
						{
							FString Row;
							for (int32 X = From, k = 0; X >= 0 && k < 24; ++k, X = bDown ? M->DownOf(X) : M->UpOf(X))
							{
								double Bc = 0.0;
								const double Bw = M->BedAt(M->CellDir(X / (N * N), X % N, (X % (N * N)) / N), Bc);
								Row += FString::Printf(TEXT(" [%d: level %.0f, land %.0f, lake %.0f, bed %.1f, %.0f m3/s]"), X, M->Surface[X] / 100.f, (M->Ground0[X] + M->Delta[X]) / 100.f, M->Lake[X] / 100.f, Bw, M->DischargeM3s(X));
							}
							UE_LOG(LogTemp, Display, TEXT("LAB-PROBE %s:%s"), Way, *Row);
						};
						const int32 C0 = M->CellAt(Pl.Dir);
						Chain(TEXT("down"), C0, true);
						Chain(TEXT("up"), C0, false);
					}
					for (int32 C = 0; C < NC; ++C)
					{
						const FVector Dc = M->CellDir(C / (N * N), C % N, (C % (N * N)) / N);
						if (FVector::DotProduct(Dc, Pl.Dir) < FMath::Cos(2.2 * CellCm / P.RadiusCm) || !M->IsRiver(C)) { continue; }
						const int32 R = M->DownOf(C);
						double BedCm = 0.0;
						const double BedW = M->BedAt(Dc, BedCm);
						UE_LOG(LogTemp, Display, TEXT("LAB-PROBE %d at %s -> %d at %s: %.0f m3/s, lake %.0f cm, level %.0f -> %.0f cm, land %.0f cm, bed %.2f at %.0f cm, bend %08x, mouth %d, up %d, mid %s, gorge %.0f / %.0f m, rock %d"),
							C, *Km(Dc), R, R >= 0 ? *Km(M->CellDir(R / (N * N), R % N, (R % (N * N)) / N)) : TEXT("-"), M->DischargeM3s(C), M->Lake[C], M->Surface[C], R >= 0 ? M->Surface[R] : 0.f,
							M->Ground0[C] + M->Delta[C], BedW, BedCm, M->RiverBend(C), M->MouthIndex(C), M->UpOf(C), *Km(M->RiverPoint(C, 0.5)),
							M->RiverGorgeOverCm(C, 0.0, true) / 100.0, M->RiverGorgeOverCm(C, 0.0, false) / 100.0, M->Rock.IsValidIndex(C) ? (int32)M->Rock[C] : -1);
						// (And across its reach halfway along, every 200 m out to 3 km, its right first (Wy is its left): the land without its
						// water, and as drawn.)
						{
							const FVector Mid = M->RiverPoint(C, 0.5);
							const FVector Wy = FVector::CrossProduct(Mid, M->RiverPoint(C, 0.51) - Mid).GetSafeNormal(1.0e-30);
							const double Lv = M->RiverLevelAt(C, R, 0.5);
							FString Row;
							for (int32 k = -30; k <= 30; k += 2)
							{
								const FVector D = (Mid + Wy * (k * 1.0e4 / P.RadiusCm)).GetSafeNormal();
								Row += FString::Printf(TEXT(" %.0f:%.0f/%.0f"), k * 0.1, (SlonkTerrain::SampleStructure(Dry, D, 0.0).HeightCm - Lv) / 100.0, (SlonkTerrain::SampleStructure(Wet, D, 0.0).HeightCm - Lv) / 100.0);
							}
							UE_LOG(LogTemp, Display, TEXT("LAB-PROBE   across %d halfway (km: dry/drawn m over its level %.0f m, right first):%s"), C, Lv / 100.0, *Row);
						}
					}
				}
				// (With "edge" after it: the land's fine tiles about it as the water test's check of floodplains' outer edges reads
				// them, 31 x 31 points every 20 m: each one steeper than 0.65 with the tiles where the land without them is under
				// 0.3 and the water's cap a fiftieth of itself and more, and the row and column through the steepest.)
				if (W.Num() > 3 && W[3] == TEXT("edge"))
				{
					SlonkLand::FWaitForDetailTiles WaitTiles;
					FPlanetTerrainParams WetB = Wet; WetB.bSmallValleys = false;
					FPlanetTerrainParams WetT = WetB; WetT.bSmallValleys = true;
					WetT.Detail = MakeShared<FLandDetailTiles, ESPMode::ThreadSafe>(WetT);
					const FVector E1 = FVector::CrossProduct(FMath::Abs(Pl.Dir.Z) < 0.99 ? FVector::ZAxisVector : FVector::XAxisVector, Pl.Dir).GetSafeNormal(), E2 = FVector::CrossProduct(Pl.Dir, E1);
					constexpr int32 Ng = 31;
					TArray<double> Ht, Hb, Hd; TArray<FLandWater> Lw;
					Ht.SetNum(Ng * Ng); Hb.SetNum(Ng * Ng); Hd.SetNum(Ng * Ng); Lw.SetNum(Ng * Ng);
					for (int32 k = 0; k < Ng * Ng; ++k)
					{
						const FVector Dg = (Pl.Dir + (E1 * ((k % Ng - 15) * 2.0e3) + E2 * ((k / Ng - 15) * 2.0e3)) / P.RadiusCm).GetSafeNormal();
						Ht[k] = SlonkTerrain::SampleStructure(WetT, Dg, 4.0e3).HeightCm;
						Hb[k] = SlonkTerrain::SampleStructure(WetB, Dg, 4.0e3).HeightCm;
						Hd[k] = SlonkTerrain::SampleStructure(Dry, Dg, 0.0).HeightCm;
						Lw[k] = M->WaterAt(Dg, 0.0, Hd[k]);
					}
					int32 Kmax = -1, InCap = 0; double Smax = 0.0, CapMost = 0.0;
					for (int32 j = 1; j < Ng - 1; ++j)
					{
						for (int32 i = 1; i < Ng - 1; ++i)
						{
							const int32 k = j * Ng + i;
							const double St = FMath::Sqrt(FMath::Square(Ht[k + 1] - Ht[k - 1]) + FMath::Square(Ht[k + Ng] - Ht[k - Ng])) / 4.0e3;
							const double Sb = FMath::Sqrt(FMath::Square(Hb[k + 1] - Hb[k - 1]) + FMath::Square(Hb[k + Ng] - Hb[k - Ng])) / 4.0e3;
							if (Sb > 0.3 || Lw[k].ShoreW < 0.02f) { continue; }
							++InCap; CapMost = FMath::Max(CapMost, St);
							if (St <= 0.65) { continue; }
							if (St > Smax) { Smax = St; Kmax = k; }
							UE_LOG(LogTemp, Display, TEXT("LAB-EDGE %s steep at (%d, %d): tiles %.2f, without %.2f; cap %.2f, banks %.2f, s%.1f; tiles %.1f, without %.1f, dry %.1f, shore %.1f m"),
								*W[0], i - 15, j - 15, St, Sb, Lw[k].ShoreW, Lw[k].Banks, FMath::Clamp(Lw[k].RiverS, -99.f, 99.f), Ht[k] / 100.0, Hb[k] / 100.0, Hd[k] / 100.0, Lw[k].ShoreCm / 100.0);
						}
					}
					UE_LOG(LogTemp, Display, TEXT("LAB-EDGE %s: %d points under the cap on gentle land, the steepest %.2f; at the middle tiles %.1f, without %.1f, dry %.1f m, cap %.2f, banks %.2f"),
						*W[0], InCap, CapMost, Ht[Ng * 15 + 15] / 100.0, Hb[Ng * 15 + 15] / 100.0, Hd[Ng * 15 + 15] / 100.0, Lw[Ng * 15 + 15].ShoreW, Lw[Ng * 15 + 15].Banks);
					if (Kmax < 0 && InCap > 0) { Kmax = Ng * 15 + 15; }
					if (Kmax >= 0)
					{
						for (const bool bRow : { true, false })
						{
							FString Row;
							for (int32 q = 0; q < Ng; ++q)
							{
								const int32 k = bRow ? (Kmax / Ng) * Ng + q : q * Ng + Kmax % Ng;
								Row += FString::Printf(TEXT(" [%d: %.1f/%.1f/%.1f c%.2f b%.2f s%.1f]"), q - 15, Ht[k] / 100.0, Hb[k] / 100.0, Hd[k] / 100.0, Lw[k].ShoreW, Lw[k].Banks, FMath::Clamp(Lw[k].RiverS, -99.f, 99.f));
							}
							UE_LOG(LogTemp, Display, TEXT("LAB-EDGE %s %s through the steepest (tiles/without/dry m, cap, banks, s):%s"), *W[0], bRow ? TEXT("row") : TEXT("column"), *Row);
						}
					}
				}
				// (With "dump" after it: the place's square written out for a bench outside the engine, every 100 m, or "cell:<m>":
				// Saved/LandLab/dumps/<name>.bin, four int32 (1, the cells a side, how many layers, 0) and a double (a cell, cm), then
				// the layers, floats row by row from the south-west: the land without its small valleys and gullies, as the game draws it
				// (tiles and all), how far it is held (water, a floodplain, a lake, the sea), how much of it is a range, its water; where
				// the main valleys run (FLandValleys: 1 a valley's, 2 a river's) and their floors' levels, the level the land comes to, and the
				// cell each valley is of and the one it drains to.)
				if (W.Contains(TEXT("dump")))
				{
					SlonkLand::FWaitForDetailTiles WaitTiles;
					FPlanetTerrainParams WetB = Wet; WetB.bSmallValleys = false; WetB.Detail.Reset();
					FPlanetTerrainParams WetT = Wet; WetT.bSmallValleys = true;
					// (Shaped by its water as the game's is; "shaped:0" the land as before.)
					WetT.Detail = MakeShared<FLandDetailTiles, ESPMode::ThreadSafe>(WetT, 64, W.Contains(TEXT("shaped:0")) ? FLandDetailTiles::EKind::Detail : FLandDetailTiles::EKind::Shaped);
					double Cm = 1.0e4;
					for (const FString& Wd : W) { if (Wd.StartsWith(TEXT("cell:")) && Wd != W[1]) { Cm = FMath::Max(FCString::Atod(*Wd.Mid(5)), 5.0) * 100.0; } }
					const int32 Sd = FMath::Clamp(FMath::RoundToInt32(Pl.ExtentCm / Cm), 16, 4096);
					const FVector E1 = FVector::CrossProduct(FMath::Abs(Pl.Dir.Z) < 0.99 ? FVector::ZAxisVector : FVector::XAxisVector, Pl.Dir).GetSafeNormal(), E2 = FVector::CrossProduct(Pl.Dir, E1);
					TArray<float> Layers[10];
					const FLandValleys Valleys(Wet);
					for (TArray<float>& La : Layers) { La.SetNumUninitialized(Sd * Sd); }
					ParallelFor(Sd, [&](int32 j)
					{
						for (int32 i = 0; i < Sd; ++i)
						{
							const int32 k = j * Sd + i;
							const FVector D = (Pl.Dir + (E1 * ((i + 0.5 - 0.5 * Sd) * Cm) + E2 * ((j + 0.5 - 0.5 * Sd) * Cm)) / P.RadiusCm).GetSafeNormal();
							const FPlanetTerrainSample Sb = SlonkTerrain::SampleStructure(WetB, D, 2.0 * Cm);
							const FPlanetTerrainSample St = SlonkTerrain::SampleStructure(WetT, D, Cm);
							Layers[0][k] = (float)Sb.HeightCm; Layers[1][k] = (float)St.HeightCm;
							Layers[5][k] = 0.f; Layers[6][k] = 0.f; Layers[8][k] = -1.f; Layers[9][k] = -1.f; Layers[7][k] = (float)Valleys.WantedCm(D);
							Layers[2][k] = Sb.bWater || Sb.HeightCm <= 0.0 ? 1.f : Sb.Held; Layers[3][k] = Sb.Mountain; Layers[4][k] = St.bWater ? 1.f : 0.f;
						}
					});
					{
						// (Each cell's within the square and two cells of it.)
						const double Reach = 0.5 * UE_DOUBLE_SQRT_2 * Sd * Cm + 2.0 * Valleys.CellCm();
						auto Mark = [&](const FVector& At, float Kind, double Level, int32 C)
						{
							const FVector T = At / FMath::Max(FVector::DotProduct(At, Pl.Dir), 0.1) - Pl.Dir;
							const int32 i = FMath::FloorToInt32(FVector::DotProduct(T, E1) * P.RadiusCm / Cm + 0.5 * Sd), j = FMath::FloorToInt32(FVector::DotProduct(T, E2) * P.RadiusCm / Cm + 0.5 * Sd);
							if (i < 0 || j < 0 || i >= Sd || j >= Sd) { return; }
							const int32 k = j * Sd + i;
							if (Layers[5][k] == 0.f || Level < Layers[6][k]) { Layers[5][k] = Kind; Layers[6][k] = (float)Level; Layers[8][k] = (float)C; Layers[9][k] = (float)M->DownOf(C); }
						};
						int32 Nv = 0, Nr = 0;
						for (int32 C = 0; C < NC; ++C)
						{
							const FVector Dc = M->CellDir(C / (N * N), C % N, (C % (N * N)) / N);
							if (FVector::DotProduct(Dc, Pl.Dir) < FMath::Cos(Reach / P.RadiusCm)) { continue; }
							if (Valleys.NodeOf(C).Kind == FLandValleys::EKind::River)
							{
								const int32 Ns = FMath::CeilToInt32(2.5 * M->RiverReachCm(C) / Cm), R = M->DownOf(C);
								for (int32 s = 0; s <= Ns; ++s) { Mark(M->RiverPoint(C, (double)s / Ns), 2.f, FMath::Max(M->RiverLevelAt(C, R, (double)s / Ns), 0.0), C); }
								++Nr;
								continue;
							}
							const FLandValleys::FCourse Cr = Valleys.CourseOf(C);
							if (!Cr.bHas) { continue; }
							const int32 Ns = FMath::CeilToInt32(2.5 * Cr.ReachCm / Cm);
							for (int32 s = 0; s <= Ns; ++s) { Mark(Cr.At(Cr.EndT * s / Ns), 1.f, Cr.LevelCm(Cr.EndT * s / Ns), C); }
							++Nv;
						}
						UE_LOG(LogTemp, Display, TEXT("LAB-DUMP %s: %d valleys' reaches and %d rivers'"), *W[0], Nv, Nr);
					}
					TArray64<uint8> Bytes;
					const int32 Head[4] = { 1, Sd, 10, 0 };
					Bytes.Append((const uint8*)Head, sizeof(Head)); Bytes.Append((const uint8*)&Cm, sizeof(Cm));
					for (const TArray<float>& La : Layers) { Bytes.Append((const uint8*)La.GetData(), (int64)La.Num() * sizeof(float)); }
					FFileHelper::SaveArrayToFile(Bytes, *(Root / TEXT("dumps") / (W[0] + TEXT(".bin"))));
					UE_LOG(LogTemp, Display, TEXT("LAB-DUMP %s: %d x %d cells of %.0f m"), *W[0], Sd, Sd, Cm / 100.0);
				}
				Pl.Caption = FString::Printf(TEXT("asked for: %s"), *Ln);
				Pl.ElevDeg = 30.0;
				// (With mfloor=, mfilter= and the like, the mountains drawn as FMountainTune asks, in every copy of the place: from
				// the world's own, as world.txt has it.)
				Pl.Mtn = SlonkTerrain::GMountainTune;
				for (const FString& Wd : W)
				{
					FString Kk, Vv;
					if (!Wd.Split(TEXT("="), &Kk, &Vv) || !IsMountainKey(Kk)) { continue; }
					const double V = FCString::Atod(*Vv);
					Pl.bMtn = true;
					Pl.Name += TEXT("_") + Kk + Vv;
					if (Kk == TEXT("mfloor")) { Pl.Mtn.Floor = V; } else if (Kk == TEXT("mfilter")) { Pl.Mtn.bFilter = V > 0.0; }
					else if (Kk == TEXT("mfirst")) { Pl.Mtn.First = V; } else if (Kk == TEXT("mamp")) { Pl.Mtn.Amp = V; }
					else if (Kk == TEXT("moct")) { Pl.Mtn.Octaves = (int32)V; } else if (Kk == TEXT("msteer")) { Pl.Mtn.Steer = V; }
					else if (Kk == TEXT("mfade")) { Pl.Mtn.Fade = V; } else if (Kk == TEXT("mgain")) { Pl.Mtn.Gain = V; }
					else if (Kk == TEXT("msettle")) { Pl.Mtn.Settle = V; } else if (Kk == TEXT("mbranch")) { Pl.Mtn.Branch = V; }
					else if (Kk == TEXT("mwamp")) { Pl.Mtn.WallAmp = V; } else if (Kk == TEXT("mwfirst")) { Pl.Mtn.WallFirst = V; }
					else if (Kk == TEXT("mwoct")) { Pl.Mtn.WallOctaves = (int32)V; } else if (Kk == TEXT("msnow")) { Pl.Mtn.SnowLie = V; }
				}
				// (The probes along lines, with the place's own mountains' settings, as it is drawn.)
				{
					const FMountainTune PlaceWas = SlonkTerrain::GMountainTune;
					if (Pl.bMtn) { SlonkTerrain::GMountainTune = Pl.Mtn; }
					// (With "gline:x0,y0,x1,y1,n" words: along each line (km about the place), the land with the ranges' gullies and
					// without, and the ranges' slope (across, along the line's frame), logged.)
					for (const FString& Wg : W)
					{
						if (!Wg.StartsWith(TEXT("gline:"))) { continue; }
						TArray<FString> X;
						Wg.Mid(6).ParseIntoArray(X, TEXT(","));
						if (X.Num() != 5) { continue; }
						const FVector Eg1 = FVector::CrossProduct(FMath::Abs(Pl.Dir.Z) < 0.99 ? FVector::ZAxisVector : FVector::XAxisVector, Pl.Dir).GetSafeNormal(), Eg2 = FVector::CrossProduct(Pl.Dir, Eg1);
						const int32 Ns = FMath::Clamp(FCString::Atoi(*X[4]), 2, 400);
						FString Row;
						for (int32 q = 0; q < Ns; ++q)
						{
							const double U = q / (Ns - 1.0), Xk = FMath::Lerp(FCString::Atod(*X[0]), FCString::Atod(*X[2]), U), Yk = FMath::Lerp(FCString::Atod(*X[1]), FCString::Atod(*X[3]), U);
							const FVector D = (Pl.Dir + (Eg1 * Xk + Eg2 * Yk) * (1.0e5 / P.RadiusCm)).GetSafeNormal();
							const FPlanetTerrainSample On = SlonkTerrain::SampleStructure(Wet, D, 2000.0);
							const FMountainTune Was = SlonkTerrain::GMountainTune;
							SlonkTerrain::GMountainTune.bFilter = false;
							const FPlanetTerrainSample Off = SlonkTerrain::SampleStructure(Wet, D, 2000.0);
							SlonkTerrain::GMountainTune = Was;
							const FVector Sl = (FVector)On.MountainSlope;
							Row += FString::Printf(TEXT(" [%.2f: %.1f/%.1f g(%.3f,%.3f) m%.3f h%.2f%s]"), U, On.HeightCm / 100.0, Off.HeightCm / 100.0, FVector::DotProduct(Sl, Eg1), FVector::DotProduct(Sl, Eg2), On.Mountain, On.Held, On.bWater ? TEXT(" w") : TEXT(""));
						}
						UE_LOG(LogTemp, Display, TEXT("LAB-GLINE %s:%s"), *Wg, *Row);
					}
					// (With "sline:x0,y0,x1,y1,n" words: along each line, the land's height, its snowline and band, and its snow with
					// where it lies by the gullies and the sun and without (FMountainTune::SnowLie), logged.)
					for (const FString& Ws : W)
					{
						if (!Ws.StartsWith(TEXT("sline:"))) { continue; }
						TArray<FString> X;
						Ws.Mid(6).ParseIntoArray(X, TEXT(","));
						if (X.Num() != 5) { continue; }
						const FVector Es1 = FVector::CrossProduct(FMath::Abs(Pl.Dir.Z) < 0.99 ? FVector::ZAxisVector : FVector::XAxisVector, Pl.Dir).GetSafeNormal(), Es2 = FVector::CrossProduct(Pl.Dir, Es1);
						const int32 Ns = FMath::Clamp(FCString::Atoi(*X[4]), 2, 400);
						FString Row;
						for (int32 q = 0; q < Ns; ++q)
						{
							const double U = q / (Ns - 1.0), Xk = FMath::Lerp(FCString::Atod(*X[0]), FCString::Atod(*X[2]), U), Yk = FMath::Lerp(FCString::Atod(*X[1]), FCString::Atod(*X[3]), U);
							const FVector D = (Pl.Dir + (Es1 * Xk + Es2 * Yk) * (1.0e5 / P.RadiusCm)).GetSafeNormal();
							const FPlanetTerrainSample On = SlonkTerrain::SampleStructure(Wet, D, 2000.0);
							const FMountainTune Was = SlonkTerrain::GMountainTune;
							SlonkTerrain::GMountainTune.SnowLie = 0.0;
							const FPlanetTerrainSample Off = SlonkTerrain::SampleStructure(Wet, D, 2000.0);
							SlonkTerrain::GMountainTune = Was;
							const double Line = SlonkTerrain::SnowlineCm(Wet, D);
							Row += FString::Printf(TEXT(" [%.2f: %.0f m, line %.0f band %.0f, ice %.2f/%.2f%s]"), U, On.HeightCm / 100.0, Line / 100.0, SlonkTerrain::SnowBandCm(Line) / 100.0, On.Ice, Off.Ice, On.bWater ? TEXT(" w") : TEXT(""));
						}
						UE_LOG(LogTemp, Display, TEXT("LAB-SLINE %s:%s"), *Ws, *Row);
					}
					SlonkTerrain::GMountainTune = PlaceWas;
				}
				// (With "mtn" after it, the place drawn only so.)
				if (W.Contains(TEXT("mtn")) && !W.Contains(TEXT("tile")))
				{
					Asked.Add(Pl);
					continue;
				}
				// (With "filter" after it, the place drawn only so, its erosion filter set by the key=value words after it:
				// amp, first, octaves, steer, bias, fade, hills, stretch.)
				if (W.Contains(TEXT("filter")))
				{
					Pl.bFilter = true;
					for (const FString& Wd : W) { FString Kk, Vv; if (Wd.Split(TEXT("="), &Kk, &Vv)) { Pl.FilterOpts.Add(Kk, FCString::Atod(*Vv)); Pl.Name += TEXT("_") + Kk + Vv; } }
					Asked.Add(Pl);
					continue;
				}
				// (With "gametile" after it, the place drawn only so, with the game's own tiles.)
				if (W.Contains(TEXT("gametile")))
				{
					Pl.bGameTile = true;
					Pl.Name += TEXT("_gametile");
					Asked.Add(Pl);
					continue;
				}
				// (With "only" after it, the place alone, without the others beside it; or, with "tile", its tile alone.)
				const bool bOnly = W.Contains(TEXT("only"));
				if (!(bOnly && W.Contains(TEXT("tile")))) { Asked.Add(Pl); }
				// (And beside it, the rivers unbent, as they were before their bends.)
				FPlace Pu = Pl;
				Pu.Name += TEXT("_unbent");
				Pu.Caption += TEXT(", the rivers unbent");
				Pu.bStraight = true;
				if (!bOnly) { Asked.Add(Pu); }
				// (And without the land model's water: what water is left is the field's own.)
				FPlace Pd2 = Pl;
				Pd2.Name += TEXT("_nowater");
				Pd2.Caption += TEXT(", without the land model's water");
				Pd2.bDry = true;
				if (!bOnly) { Asked.Add(Pd2); }
				// (And with "tile" after it, the land eroded finer than the model's cells, a tile over its view.)
				if (W.Contains(TEXT("tile")))
				{
					FPlace Pt = Pl;
					Pt.Name += TEXT("_tile");
					Pt.Caption += TEXT(", the land eroded finer than the model's cells");
					Pt.bTile = true;
					for (const FString& Wd : W) { FString Kk, Vv; if (Wd.Split(TEXT("="), &Kk, &Vv) && !IsMountainKey(Kk)) { Pt.TileOpts.Add(Kk, FCString::Atod(*Vv)); Pt.Name += TEXT("_") + Kk + Vv; } }
					Asked.Add(Pt);
				}
				FPlace Pn = Pl;
				Pn.Name += TEXT("_noshapes");
				Pn.Caption += TEXT(", without the mouths' shapes");
				Pn.bNoShapes = true;
				if (!bOnly) { Asked.Add(Pn); }
			}
			Places.Insert(Asked, 0);
		}
	}

	// (The same land without its mouths' shapes, for the places asked for beside it.)
	TSharedRef<FLandModel, ESPMode::ThreadSafe> NoShapes = MakeShared<FLandModel, ESPMode::ThreadSafe>(*M);
	for (uint32& Rec : NoShapes->MouthRecords) { Rec = 0; }
	for (int32& Sh : NoShapes->MouthShapes) { Sh = -1; }
	NoShapes->UpdateWater();
	FPlanetTerrainParams Bare2 = P; Bare2.Land = NoShapes;
	// (The same land with every river's course unbent, for the places asked for beside it.)
	TSharedRef<FLandModel, ESPMode::ThreadSafe> Unbent = MakeShared<FLandModel, ESPMode::ThreadSafe>(*M);
	Unbent->RiverBends.Reset();
	FPlanetTerrainParams Straight = P; Straight.Land = Unbent;

	// (The land as drawn without the small valleys, for the eroded tiles: their base.)
	FPlanetTerrainParams Plain = Wet; Plain.bSmallValleys = false;
	// (The world with the game's tiles of its land eroded finer than the model's cells, made as the places need them,
	// the lab waiting for them on the game thread.)
	FPlanetTerrainParams WetT = Wet;
	// (The land shaped by its water, as the game's; world.txt's "shaped=0", as before.)
	FString ShapedWord;
	const bool bLabShaped = !LabWorldSetting(WorldWords, TEXT("shaped"), ShapedWord) || ShapedWord != TEXT("0");
	WetT.Detail = MakeShared<FLandDetailTiles, ESPMode::ThreadSafe>(Wet, 64, bLabShaped ? FLandDetailTiles::EKind::Shaped : FLandDetailTiles::EKind::Detail);
	SlonkLand::FWaitForDetailTiles WaitTiles;
	// A tile of the land eroded finer than the model's cells (LandDetail.h) over a square (Extent across, in the frame
	// SampleGrid draws it in), at 100 m, grown by a quarter to each side for the water coming in from outside: its base
	// the land as drawn without the small valleys, read every 400 m and eased between; held where a model river's
	// floodplain, a lake or the sea is; its roughness up to 40 to 120 m as the small valleys' depth (a slow noise for how
	// hilly), less by the sea; and what the water made of it less the base, its detail.
	struct FTileDetail { int32 S = 0, Mg = 0; double Cell = 1.0e4, Core = 0.0, Lo = 0.0, Hi = 0.0, Graph = 0.0, Smooth = 0.0; FVector C, E1, E2; TArray<float> Detail; };
	auto MakeTile = [&](const FVector& Centre, double Extent, const TMap<FString, double>& Opts)
	{
		auto Opt = [&Opts](const TCHAR* K, double Dflt) { const double* V = Opts.Find(K); return V ? *V : Dflt; };
		FTileDetail T;
		T.C = Centre.GetSafeNormal();
		T.E1 = FVector::CrossProduct(FMath::Abs(T.C.Z) < 0.99 ? FVector::ZAxisVector : FVector::XAxisVector, T.C).GetSafeNormal();
		T.E2 = FVector::CrossProduct(T.C, T.E1).GetSafeNormal();
		const int32 Sc = FMath::CeilToInt32(Extent / T.Cell);
		T.Mg = Sc / 4; T.S = Sc + 2 * T.Mg; T.Core = Sc * T.Cell;
		// (Its base read every Step cells: 4 (400 m) unless "base=" asks finer.)
		const int32 Step = FMath::Clamp((int32)Opt(TEXT("base"), 4.0), 1, 8);
		const int32 S = T.S, Sb = S / Step + 2;
		auto DirAt = [&](double X, double Y) { return (T.C + (T.E1 * X + T.E2 * Y) / P.RadiusCm).GetSafeNormal(); };
		auto XOf = [&](double i) { return (i + 0.5 - S * 0.5) * T.Cell; };
		TArray<float> Bc, Hc, Mc;
		Bc.SetNumUninitialized(Sb * Sb); Hc.SetNumUninitialized(Sb * Sb); Mc.SetNumUninitialized(Sb * Sb);
		ParallelFor(Sb, [&](int32 j)
		{
			for (int32 i = 0; i < Sb; ++i)
			{
				const FVector D = DirAt(XOf(i * (double)Step - 0.5), XOf(j * (double)Step - 0.5));
				const FPlanetTerrainSample Sm = SlonkTerrain::SampleStructure(Plain, D, 2.0e4);
				const FLandWater Lw = M->WaterAt(D, 2.0e4, SlonkTerrain::SampleStructure(Dry, D, 2.0e4).HeightCm);
				Bc[j * Sb + i] = (float)Sm.HeightCm;
				Hc[j * Sb + i] = Sm.bWater || Sm.HeightCm <= 0.0 || Lw.Banks > 0.5f || Lw.Lake > 0.05f ? 1.f : 0.f;
				Mc[j * Sb + i] = Sm.Mountain;
			}
		});
		FLandDetailIn In;
		In.S = S; In.CellCm = T.Cell;
		In.Base.SetNumUninitialized(S * S); In.Rough.SetNumUninitialized(S * S); In.Held.SetNumUninitialized(S * S); In.Floor.SetNumUninitialized(S * S);
		In.Passes = (int32)Opt(TEXT("passes"), 100); In.Cut = Opt(TEXT("cut"), 0.02); In.Creep = Opt(TEXT("creep"), 0.005);
		In.ChannelArea = Opt(TEXT("area"), 3.0); In.AreaPower = Opt(TEXT("power"), 0.5); In.Jitter = Opt(TEXT("jitter"), 0.0);
		In.Graph = Opt(TEXT("graph"), 0.0); In.HoldArea = Opt(TEXT("hold"), 0.0);
		In.Steady = (int32)Opt(TEXT("steady"), 0.0); In.SteadyCreep = (int32)Opt(TEXT("screep"), 0.0); T.Graph = In.Graph; T.Smooth = Opt(TEXT("smooth"), 0.0);
		const double FloorShare = Opt(TEXT("floor"), 0.5);
		// (With "uplift=u": the land raised by u of its roughness's depth a pass from a roughness of a fiftieth of it, and
		// what the water made scaled back to that depth at its most.)
		const double Upl0 = Opt(TEXT("uplift"), 0.0);
		// (With "mup=s": on the mountains, the land raised so fast against the cut that a lone cell stands s over the one it
		// drains to, a cell's side away (rise over run), in full where the range is a third of its most; "smax=" the
		// steepest any stands so; "over=1" the land kept over the base; "raw=1" its detail in cm as the water left it.)
		const double Mup = Opt(TEXT("mup"), 0.0);
		const bool bRaw = Opt(TEXT("raw"), 0.0) > 0.0;
		In.SlopeMax = Opt(TEXT("smax"), 0.0);
		In.bOverBase = Opt(TEXT("over"), 0.0) > 0.0;
		const double Upl = Upl0 > 0.0 || Mup > 0.0 ? FMath::Max(Upl0, 1.0e-6) : 0.0;
		if (Upl > 0.0) { In.Uplift.SetNumUninitialized(S * S); }
		TArray<float> AmpOf;
		AmpOf.SetNumUninitialized(S * S);
		for (int32 j = 0; j < S; ++j)
		{
			for (int32 i = 0; i < S; ++i)
			{
				const double U = (i + 0.5) / Step, V = (j + 0.5) / Step;
				const int32 I0 = FMath::Clamp(FMath::FloorToInt32(U), 0, Sb - 2), J0 = FMath::Clamp(FMath::FloorToInt32(V), 0, Sb - 2);
				const double Fx = FMath::Clamp(U - I0, 0.0, 1.0), Fy = FMath::Clamp(V - J0, 0.0, 1.0);
				auto Bil = [&](const TArray<float>& A) { return FMath::Lerp(FMath::Lerp((double)A[J0 * Sb + I0], (double)A[J0 * Sb + I0 + 1], Fx), FMath::Lerp((double)A[(J0 + 1) * Sb + I0], (double)A[(J0 + 1) * Sb + I0 + 1], Fx), Fy); };
				const int32 k = j * S + i;
				const double B = Bil(Bc);
				In.Base[k] = (float)B;
				In.Held[k] = Bil(Hc) > 0.5 ? 1 : 0;
				const FVector D = DirAt(XOf(i), XOf(j));
				const double Hilly = FMath::SmoothStep(-0.3, 0.5, SlonkTerrain::Noise3(D * (P.RadiusCm / 4.0e6) + P.Seed * 1.7 + FVector(4.1, 7.7, 2.3)));
				double Rn = 0.0, Amp = 1.0, Lam = 3.0e5, Norm = 0.0;
				for (int32 o = 0; o < 5; ++o) { Rn += Amp * SlonkTerrain::Noise3(D * (P.RadiusCm / Lam) + FVector(2.1 * o, 6.3, 3.7 * o) + P.Seed * 3.1); Norm += Amp; Amp *= 0.55; Lam *= 0.5; }
				const double RoughAmp = (4000.0 + 8000.0 * Hilly) * FMath::SmoothStep(0.0, 2.0e4, B);
				In.Rough[k] = (float)(RoughAmp * FMath::Clamp(0.5 + Rn / Norm, 0.0, 1.0) * (Upl > 0.0 ? 0.02 : 1.0));
				In.Floor[k] = (float)(B - FloorShare * RoughAmp);
				AmpOf[k] = (float)RoughAmp;
				const double Ms = FMath::Clamp(Bil(Mc) / 0.3, 0.0, 1.0);
				if (Upl > 0.0) { In.Uplift[k] = (float)(Upl0 * RoughAmp * (1.0 - Ms) + Mup * Ms * In.Cut * T.Cell); }
			}
		}
		if (Upl > 0.0) { In.Floor.Reset(); }
		TArray<float> Hout;
		SlonkLand::ErodeDetail(In, Hout);
		T.Detail.SetNumUninitialized(S * S);
		T.Lo = 1.0e30; T.Hi = -1.0e30;
		double Most = 0.0;
		if (Upl > 0.0 && !bRaw) { for (int32 k = 0; k < S * S; ++k) { if (AmpOf[k] > 100.f) { Most = FMath::Max(Most, (double)(Hout[k] - In.Base[k]) / AmpOf[k]); } } }
		for (int32 k = 0; k < S * S; ++k)
		{
			T.Detail[k] = Upl > 0.0 && Most > 0.0 ? (float)((Hout[k] - In.Base[k]) / Most) : Hout[k] - In.Base[k];
			T.Lo = FMath::Min(T.Lo, (double)T.Detail[k]); T.Hi = FMath::Max(T.Hi, (double)T.Detail[k]);
		}
		return T;
	};
	// (A grid drawn over the tile's frame, its land raised or lowered by the tile's detail there, but its water: between the
	// four nodes about it, bilinearly; on a jittered graph, across the triangle of nodes it lies in; or, with "smooth=s", a
	// soft sum of the nodes within two cells, each weighed by how near it is (a Gaussian s cells wide).)
	auto DetailAt = [&](const FTileDetail& T, double U, double V)
	{
		auto Hd = [&](int32 I, int32 J) { return (double)T.Detail[FMath::Clamp(J, 0, T.S - 1) * T.S + FMath::Clamp(I, 0, T.S - 1)]; };
		const int32 Iu = FMath::FloorToInt32(U), Jv = FMath::FloorToInt32(V);
		if (T.Smooth > 0.0)
		{
			double Sw = 0.0, Sh = 0.0;
			for (int32 J = Jv - 2; J <= Jv + 3; ++J) { for (int32 I = Iu - 2; I <= Iu + 3; ++I)
			{
				const double Wn = FMath::Exp(-FVector2D::DistSquared(FVector2D(U, V), SlonkLand::DetailNode(I, J, T.Graph)) / (2.0 * T.Smooth * T.Smooth));
				Sw += Wn; Sh += Wn * Hd(I, J);
			} }
			return Sw > 0.0 ? Sh / Sw : Hd(Iu, Jv);
		}
		if (T.Graph > 0.0)
		{
			const FVector2D Q(U, V);
			for (const int32 Dq : { 0, -1, 1 }) { for (const int32 Dr : { 0, -1, 1 })
			{
				const int32 Qi = Iu + Dq, Qj = Jv + Dr;
				const FVector2D A = SlonkLand::DetailNode(Qi, Qj, T.Graph), B = SlonkLand::DetailNode(Qi + 1, Qj, T.Graph), C = SlonkLand::DetailNode(Qi, Qj + 1, T.Graph), D = SlonkLand::DetailNode(Qi + 1, Qj + 1, T.Graph);
				const bool bUp = SlonkLand::DetailDiagonalUp(Qi, Qj, T.Graph);
				// (Its two triangles: split A-D, then ABD and ADC; split B-C, then ABC and BDC.)
				const FVector2D Tri[2][3] = { { A, B, bUp ? D : C }, { bUp ? A : B, bUp ? D : D, C } };
				const FIntPoint Ix[2][3] = { { FIntPoint(Qi, Qj), FIntPoint(Qi + 1, Qj), bUp ? FIntPoint(Qi + 1, Qj + 1) : FIntPoint(Qi, Qj + 1) }, { bUp ? FIntPoint(Qi, Qj) : FIntPoint(Qi + 1, Qj), FIntPoint(Qi + 1, Qj + 1), FIntPoint(Qi, Qj + 1) } };
				for (int32 t = 0; t < 2; ++t)
				{
					const FVector2D& P0 = Tri[t][0]; const FVector2D& P1 = Tri[t][1]; const FVector2D& P2 = Tri[t][2];
					const double Den = (P1.Y - P2.Y) * (P0.X - P2.X) + (P2.X - P1.X) * (P0.Y - P2.Y);
					if (FMath::Abs(Den) < 1.0e-12) { continue; }
					const double L0 = ((P1.Y - P2.Y) * (Q.X - P2.X) + (P2.X - P1.X) * (Q.Y - P2.Y)) / Den;
					const double L1 = ((P2.Y - P0.Y) * (Q.X - P2.X) + (P0.X - P2.X) * (Q.Y - P2.Y)) / Den;
					const double L2 = 1.0 - L0 - L1;
					if (L0 < -1.0e-9 || L1 < -1.0e-9 || L2 < -1.0e-9) { continue; }
					return L0 * Hd(Ix[t][0].X, Ix[t][0].Y) + L1 * Hd(Ix[t][1].X, Ix[t][1].Y) + L2 * Hd(Ix[t][2].X, Ix[t][2].Y);
				}
			} }
		}
		const int32 I0 = FMath::Clamp(Iu, 0, T.S - 2), J0 = FMath::Clamp(Jv, 0, T.S - 2);
		const double Fx = FMath::Clamp(U - I0, 0.0, 1.0), Fy = FMath::Clamp(V - J0, 0.0, 1.0);
		return FMath::Lerp(FMath::Lerp(Hd(I0, J0), Hd(I0 + 1, J0), Fx), FMath::Lerp(Hd(I0, J0 + 1), Hd(I0 + 1, J0 + 1), Fx), Fy);
	};
	auto AddTile = [&](FGrid& G, const FTileDetail& T)
	{
		ParallelFor(G.S, [&](int32 j)
		{
			for (int32 i = 0; i < G.S; ++i)
			{
				const int32 k = j * G.S + i;
				if (G.Water[k]) { continue; }
				const double X = -G.Half + (i + 0.5) * G.Ds, Y = -G.Half + (j + 0.5) * G.Ds;
				const double D = DetailAt(T, X / T.Cell + T.S * 0.5 - 0.5, Y / T.Cell + T.S * 0.5 - 0.5);
				G.Ground[k] += (float)D; G.Top[k] += (float)D;
			}
		});
	};

	// ---- each place drawn: its map, and its view from a little above (over a square twice as wide) ----
	FString Index = FString::Printf(TEXT("Land lab: %s, %d x %d x 6 cells, worn in %.1f s\n"), *LabWorldName(), N, N, T1 - T0);
	for (int32 k = 0; k < Places.Num() && !bQuick; ++k)
	{
		const FPlace& Pl = Places[k];
		if (!OnlyWord.IsEmpty() && !Pl.Name.Contains(OnlyWord)) { continue; }
		const FString Stem = FString::Printf(TEXT("%02d_%s"), k, *Pl.Name);
		if (!OnlyWord.IsEmpty())
		{
			TArray<FString> Kept;
			Fm.FindFiles(Kept, *(Out / (Stem + TEXT("_*.png"))), true, false);
			for (const FString& Was : Kept) { Fm.MakeDirectory(*Prev, true); Fm.Move(*(Prev / Was), *(Out / Was), true, true); }
		}
		const FPlanetTerrainParams& Pg = Pl.bGameTile ? WetT : Pl.bTile ? Plain : (Pl.bNoShapes ? Bare2 : Pl.bDry ? Dry : Pl.bStraight ? Straight : Wet);
		if (Pl.bGameTile)
		{
			// (The raw detail of the tile it lies in, over its land not held: its centiles, for the scale it is read at.)
			int32 Fc = 0, Tx = 0, Ty = 0;
			WetT.Detail->TileOf(Pl.Dir, Fc, Tx, Ty);
			const FLandDetailTiles::FTileView Tv = WetT.Detail->MakeTileForCheck(Fc, Tx, Ty);
			TArray<float> Pos;
			double Mean = 0.0;
			for (const float D : Tv.Detail) { if (FMath::Abs(D) > 0.5f) { Pos.Add(D); Mean += D; } }
			Pos.Sort();
			auto Cent = [&](double Q) { return Pos.Num() ? Pos[FMath::Clamp((int32)(Q * Pos.Num()), 0, Pos.Num() - 1)] : 0.f; };
			UE_LOG(LogTemp, Display, TEXT("LAB-GAMETILE %s: tile %d (%d, %d) made in %.2f s; %d of %d cells moved; raw detail %.0f / %.0f / %.0f / %.0f / %.0f cm (10th / 50th / 90th / 99th / most), mean %.0f"),
				*Pl.Name, Fc, Tx, Ty, Tv.Seconds, Pos.Num(), Tv.Detail.Num(), Cent(0.1), Cent(0.5), Cent(0.9), Cent(0.99), Tv.Hi, Pos.Num() ? Mean / Pos.Num() : 0.0);
			// (Its steepest ground with the tiles, every 20 m over its middle, against the land without its small valleys:
			// how steep, and what the water there is doing, for the places steeper than the ground's material keeps soil on.)
			{
				SlonkLand::FWaitForDetailTiles WaitSteep;
				FPlanetTerrainParams NoValleys = Wet;
				NoValleys.bSmallValleys = false;
				const FVector E1 = FVector::CrossProduct(FMath::Abs(Pl.Dir.Z) < 0.99 ? FVector::ZAxisVector : FVector::XAxisVector, Pl.Dir).GetSafeNormal(), E2 = FVector::CrossProduct(Pl.Dir, E1);
				const int32 Ng = 241;
				const double StepCm = 2000.0, Half = 0.5 * (Ng - 1) * StepCm;
				TArray<double> Ht, Hb;
				Ht.SetNumUninitialized(Ng * Ng); Hb.SetNumUninitialized(Ng * Ng);
				auto DirAtG = [&](int32 i, int32 j) { return (Pl.Dir + (E1 * (i * StepCm - Half) + E2 * (j * StepCm - Half)) / P.RadiusCm).GetSafeNormal(); };
				ParallelFor(Ng, [&](int32 j)
				{
					for (int32 i = 0; i < Ng; ++i)
					{
						const FVector D = DirAtG(i, j);
						Ht[j * Ng + i] = SlonkTerrain::SampleStructure(WetT, D, 2.0 * StepCm).HeightCm;
						Hb[j * Ng + i] = SlonkTerrain::SampleStructure(NoValleys, D, 2.0 * StepCm).HeightCm;
					}
				});
				struct FSteep { double S, Sb; int32 i, j; };
				TArray<FSteep> Steep;
				int32 Over45 = 0, Over33 = 0, Base45 = 0;
				for (int32 j = 1; j < Ng - 1; ++j)
				{
					for (int32 i = 1; i < Ng - 1; ++i)
					{
						const int32 kq = j * Ng + i;
						const double S = FMath::Sqrt(FMath::Square(Ht[kq + 1] - Ht[kq - 1]) + FMath::Square(Ht[kq + Ng] - Ht[kq - Ng])) / (2.0 * StepCm);
						const double Sb = FMath::Sqrt(FMath::Square(Hb[kq + 1] - Hb[kq - 1]) + FMath::Square(Hb[kq + Ng] - Hb[kq - Ng])) / (2.0 * StepCm);
						Over45 += S > 1.0 ? 1 : 0; Over33 += S > 0.65 ? 1 : 0; Base45 += Sb > 1.0 ? 1 : 0;
						if (S > 0.65) { Steep.Add({ S, Sb, i, j }); }
					}
				}
				Steep.Sort([](const FSteep& A, const FSteep& B) { return A.S > B.S; });
				UE_LOG(LogTemp, Display, TEXT("LAB-STEEP %s: of %d points every 20 m, %d steeper than 33 degrees and %d than 45 with the tiles; %d steeper than 45 without small valleys"), *Pl.Name, (Ng - 2) * (Ng - 2), Over33, Over45, Base45);
				// (Each 300 m or more from those reported before it, against those alone.)
				TArray<int32, TInlineAllocator<8>> Shown;
				for (int32 s = 0; s < Steep.Num() && Shown.Num() < 8; ++s)
				{
					const FSteep& St = Steep[s];
					bool bNear = false;
					for (const int32 t : Shown) { bNear |= FMath::Abs(Steep[t].i - St.i) + FMath::Abs(Steep[t].j - St.j) < 15; }
					if (bNear) { continue; }
					Shown.Add(s);
					const FVector D = DirAtG(St.i, St.j);
					const FPlanetTerrainSample Sm = SlonkTerrain::SampleStructure(WetT, D, 2.0 * StepCm);
					const double G0 = SlonkTerrain::SampleStructure(Dry, D, 0.0).HeightCm;
					const FLandWater Lw = M->WaterAt(D, 2.0 * StepCm, G0);
					double Cv = 0.0;
					const double Td = WetT.Detail->At(D, 2.0 * StepCm, Cv);
					FString Line;
					for (int32 d = -6; d <= 6; ++d)
					{
						const int32 ii = FMath::Clamp(St.i + d, 0, Ng - 1);
						Line += FString::Printf(TEXT(" %.0f/%.0f"), Ht[St.j * Ng + ii] / 100.0, Hb[St.j * Ng + ii] / 100.0);
					}
					UE_LOG(LogTemp, Display, TEXT("LAB-STEEP   at (%.2f, %.2f) km: slope %.2f (%.2f without small valleys), drawn %.0f m over %.0f without; banks %.2f, shore %.2f (level %.0f m), held %.2f, tiles %.3f (cover %.2f), river %.1f; across x every 20 m (m, with/without):%s"),
						(St.i * StepCm - Half) / 1.0e5, (St.j * StepCm - Half) / 1.0e5, St.S, St.Sb, Ht[St.j * Ng + St.i] / 100.0, Hb[St.j * Ng + St.i] / 100.0, Lw.Banks, Lw.ShoreW, Lw.ShoreCm / 100.0, Sm.Held, Td, Cv, Lw.RiverS, *Line);
				}
			}
		}
		const FGullyTune TuneWas = SlonkTerrain::GGullyTune;
		if (Pl.bFilter)
		{
			FGullyTune& Tn = SlonkTerrain::GGullyTune;
			Tn.bFilter = true;
			for (const TPair<FString, double>& O : Pl.FilterOpts)
			{
				if (O.Key == TEXT("amp")) { Tn.Amp = O.Value; } else if (O.Key == TEXT("first")) { Tn.First = O.Value * 100.0; }
				else if (O.Key == TEXT("octaves")) { Tn.Octaves = (int32)O.Value; } else if (O.Key == TEXT("steer")) { Tn.Steer = O.Value; }
				else if (O.Key == TEXT("bias")) { Tn.Bias = O.Value; } else if (O.Key == TEXT("fade")) { Tn.Fade = O.Value; }
				else if (O.Key == TEXT("hills")) { Tn.Hills = O.Value; } else if (O.Key == TEXT("stretch")) { Tn.Stretch = O.Value; }
			}
		}
		const FMountainTune MtnWas = SlonkTerrain::GMountainTune;
		if (Pl.bMtn) { SlonkTerrain::GMountainTune = Pl.Mtn; }
		const double T0g = FPlatformTime::Seconds();
		FGrid Map = SampleGrid(Pg, Pl.Dir, Pl.ExtentCm, 512);
		FGrid Wide = SampleGrid(Pg, Pl.Dir, 2.0 * Pl.ExtentCm, 640);
		if (Pl.bMtn) { UE_LOG(LogTemp, Display, TEXT("LAB-MTN %s: drawn in %.2f s"), *Pl.Name, FPlatformTime::Seconds() - T0g); }
		SlonkTerrain::GGullyTune = TuneWas;
		if (Pl.bTile)
		{
			const double T0t = FPlatformTime::Seconds();
			const double* TileKm = Pl.TileOpts.Find(TEXT("km"));
			FTileDetail Td = MakeTile(Pl.Dir, TileKm ? *TileKm * 1.0e5 : 2.0 * Pl.ExtentCm, Pl.TileOpts);
			AddTile(Map, Td); AddTile(Wide, Td);
			UE_LOG(LogTemp, Display, TEXT("LAB-TILE %s: %d cells a side at %.0f m, eroded in %.2f s; its detail %.1f / %.1f m (least / most)"), *Pl.Name, Td.S, Td.Cell / 100.0, FPlatformTime::Seconds() - T0t, Td.Lo / 100.0, Td.Hi / 100.0);
		}
		// (On the mountains, the ranges' slope as worked out with them against their height's own change as far to either side
		// as they read it (a quarter of the ridges' floor): how far apart the two point, at the 50th, 90th and 99th centile of
		// the places on land 300 m up where the range climbs 1 in 20 or more, and the share of the steeper's length the two
		// differ by there.)
		if (Pl.bMtn || Pl.Name.Contains(TEXT("mountains")))
		{
			const FVector E1 = FVector::CrossProduct(FMath::Abs(Pl.Dir.Z) < 0.99 ? FVector::ZAxisVector : FVector::XAxisVector, Pl.Dir).GetSafeNormal(), E2 = FVector::CrossProduct(Pl.Dir, E1);
			TArray<double> Ang, Len;
			const double Eps = 0.25 * SlonkTerrain::GMountainTune.Floor * P.RadiusCm / FMath::Max((double)P.ContinentScale, 0.1) / 40.0;
			for (int32 q = 0; q < 1600; ++q)
			{
				const double Xq = ((q % 40) / 39.0 - 0.5) * Pl.ExtentCm, Yq = ((q / 40) / 39.0 - 0.5) * Pl.ExtentCm;
				const FVector D = (Pl.Dir + (E1 * Xq + E2 * Yq) / P.RadiusCm).GetSafeNormal();
				const FPlanetTerrainSample Sm = SlonkTerrain::SampleStructure(Pg, D, 2.0e4);
				const FVector A = (FVector)Sm.MountainSlope;
				const FVector Ta = FVector::CrossProduct(FMath::Abs(D.Z) < 0.99 ? FVector::ZAxisVector : FVector::XAxisVector, D).GetSafeNormal(), Tb = FVector::CrossProduct(D, Ta);
				auto Hm = [&](const FVector& Dd) { return (double)SlonkTerrain::SampleStructure(Pg, Dd.GetSafeNormal(), 2.0e4).Mountain * 0.65 * P.ReliefCm; };
				const FVector Fd = Ta * ((Hm(D + Ta * (Eps / P.RadiusCm)) - Hm(D - Ta * (Eps / P.RadiusCm))) / (2.0 * Eps)) + Tb * ((Hm(D + Tb * (Eps / P.RadiusCm)) - Hm(D - Tb * (Eps / P.RadiusCm))) / (2.0 * Eps));
				if (Fd.Size() < 0.05 || A.IsNearlyZero() || Sm.bWater || Sm.HeightCm < 3.0e4) { continue; }
				Ang.Add(FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(A.GetSafeNormal(), Fd.GetSafeNormal()), -1.0, 1.0))));
				Len.Add(FMath::Abs(A.Size() - Fd.Size()) / FMath::Max(A.Size(), Fd.Size()));
			}
			Ang.Sort(); Len.Sort();
			auto Ct = [](const TArray<double>& V, double Qn) { return V.Num() ? V[FMath::Clamp((int32)(Qn * V.Num()), 0, V.Num() - 1)] : 0.0; };
			UE_LOG(LogTemp, Display, TEXT("LAB-MTNSLOPE %s: %d places; the two ways apart %.1f / %.1f / %.1f deg, their lengths %.2f / %.2f / %.2f apart (50th / 90th / 99th)"),
				*Pl.Name, Ang.Num(), Ct(Ang, 0.5), Ct(Ang, 0.9), Ct(Ang, 0.99), Ct(Len, 0.5), Ct(Len, 0.9), Ct(Len, 0.99));
			// (And along 40 lines across it at 10 m, the most the land turns between steps (its second difference, m), with the
			// gullies and without: a step in them is a sharp turn there that the land without them has not.)
			TArray<double> Turn, TurnOff;
			double WorstTurn = 0.0, WorstX = 0.0, WorstY = 0.0;
			const FMountainTune Was = SlonkTerrain::GMountainTune;
			for (int32 Pass = 0; Pass < 2; ++Pass)
			{
				SlonkTerrain::GMountainTune.bFilter = Pass == 0 ? Was.bFilter : false;
				TArray<double>& Into = Pass == 0 ? Turn : TurnOff;
				for (int32 Li = 0; Li < 40; ++Li)
				{
					const double Yq = (Li / 39.0 - 0.5) * Pl.ExtentCm;
					double Hp = 0.0, Hpp = 0.0;
					int32 Run = 0;
					for (int32 q = 0; q < 300; ++q)
					{
						const double Xq = (q / 299.0 - 0.5) * FMath::Min(Pl.ExtentCm, 3.0e5);
						const FPlanetTerrainSample Sm = SlonkTerrain::SampleStructure(Pg, (Pl.Dir + (E1 * Xq + E2 * Yq) / P.RadiusCm).GetSafeNormal(), 2000.0);
						// (Over land 100 m up only, three in a row.)
						if (Sm.bWater || Sm.HeightCm <= 1.0e4) { Run = 0; continue; }
						const double Hq = Sm.HeightCm;
						if (++Run >= 3)
						{
							const double Tq = FMath::Abs(Hq - 2.0 * Hp + Hpp) / 100.0;
							Into.Add(Tq);
							if (Pass == 0 && Tq > WorstTurn) { WorstTurn = Tq; WorstX = Xq / 1.0e5; WorstY = Yq / 1.0e5; }
						}
						Hpp = Hp; Hp = Hq;
					}
				}
			}
			SlonkTerrain::GMountainTune = Was;
			Turn.Sort(); TurnOff.Sort();
			UE_LOG(LogTemp, Display, TEXT("LAB-MTNTURN %s: the land's turn between 10 m steps, m: %.2f / %.2f / %.2f / %.2f with the gullies (the most at %.2f, %.2f km), %.2f / %.2f / %.2f / %.2f without (50th / 99th / 99.9th / most)"),
				*Pl.Name, Ct(Turn, 0.5), Ct(Turn, 0.99), Ct(Turn, 0.999), Turn.Num() ? Turn.Last() : 0.0, WorstX, WorstY, Ct(TurnOff, 0.5), Ct(TurnOff, 0.99), Ct(TurnOff, 0.999), TurnOff.Num() ? TurnOff.Last() : 0.0);
		}
		SlonkTerrain::GMountainTune = MtnWas;
		// (On the mountains, and the places drawn as the lab asks, how steep the land on its map is, in degrees: its median,
		// and the shares steeper than 30, 45 and 60, over the land out of the water, at the map's own spacing.)
		if (Pl.bMtn || Pl.bTile || Pl.Name.Contains(TEXT("mountains")))
		{
			TArray<double> Deg;
			for (int32 j = 1; j < Map.S - 1; ++j)
			{
				for (int32 i = 1; i < Map.S - 1; ++i)
				{
					const int32 kq = j * Map.S + i;
					if (Map.Water[kq]) { continue; }
					const double Gx = (Map.Ground[kq + 1] - Map.Ground[kq - 1]) / (2.0 * Map.Ds), Gy = (Map.Ground[kq + Map.S] - Map.Ground[kq - Map.S]) / (2.0 * Map.Ds);
					Deg.Add(FMath::RadiansToDegrees(FMath::Atan(FMath::Sqrt(Gx * Gx + Gy * Gy))));
				}
			}
			Deg.Sort();
			auto Share = [&](double A) { int32 Nq = 0; for (const double Dg : Deg) { Nq += Dg > A ? 1 : 0; } return Deg.Num() ? 100.0 * Nq / Deg.Num() : 0.0; };
			float Lo = 1.0e30f, Hi = -1.0e30f;
			for (int32 kq = 0; kq < Map.S * Map.S; ++kq) { if (!Map.Water[kq]) { Lo = FMath::Min(Lo, Map.Ground[kq]); Hi = FMath::Max(Hi, Map.Ground[kq]); } }
			UE_LOG(LogTemp, Display, TEXT("LAB-SLOPE %s: every %.0f m, median %.1f deg, %.1f%% over 30, %.1f%% over 45, %.2f%% over 60; land %.0f to %.0f m"),
				*Pl.Name, Map.Ds / 100.0, Deg.Num() ? Deg[Deg.Num() / 2] : 0.0, Share(30.0), Share(45.0), Share(60.0), Lo / 100.0, Hi / 100.0);
		}
		WriteMap(Map, Out / (Stem + TEXT("_map.png")));
		if (Pl.bMtn || Pl.Name.Contains(TEXT("snow")) || Pl.Name.Contains(TEXT("mountains"))) { WriteSnow(Map, Out / (Stem + TEXT("_snow.png"))); }
		WritePlants(Map, Out / (Stem + TEXT("_plants.png")));
		if (M->HasRain()) { WriteRain(Map, *M, Out / (Stem + TEXT("_rain.png"))); }
		FVector2D Look(FVector::DotProduct(Pl.Look, Wide.E1), FVector::DotProduct(Pl.Look, Wide.E2));
		if (Look.IsNearlyZero()) { Look = FVector2D(0.6, 0.8); }
		WriteView(Wide, Look, Pl.ElevDeg, 0.6 * Pl.ExtentCm, Out / (Stem + TEXT("_view.png")), 1280, 720);
		FLandDeltaShape Sh;
		if (Pl.Shape >= 0 && M->DeltaShape(Pl.Shape, Sh)) { WriteShape(Sh, Pl.Dir, Pl.ExtentCm, P.RadiusCm, Out / (Stem + TEXT("_shape.png"))); }
		Index += FString::Printf(TEXT("%s: %s; %.1f km across; dir:%.6f,%.6f,%.6f\n"), *Stem, *Pl.Caption, Pl.ExtentCm / 1.0e5, Pl.Dir.X, Pl.Dir.Y, Pl.Dir.Z);
	}
	UE_LOG(LogTemp, Display, TEXT("LAB-GAMETILE tiles: %d held, %d made in %.1f s all told"), WetT.Detail->NumTiles(), WetT.Detail->NumMade(), WetT.Detail->MadeSeconds());
	const double T2 = FPlatformTime::Seconds();

	// ---- the card: the world's rivers and lakes against the Earth's ----
	FString Card;
	{
		// (The order the water runs in, every cell after all that drain to it; each river cell's drainage in cells and its
		// longest course to there.)
		TArray<int32> Order, Ins;
		Ins.SetNumZeroed(NC);
		for (int32 C = 0; C < NC; ++C) { const int32 R = M->DownOf(C); if (R >= 0) { ++Ins[R]; } }
		for (int32 C = 0; C < NC; ++C) { if (Ins[C] == 0) { Order.Add(C); } }
		for (int32 h = 0; h < Order.Num(); ++h) { const int32 R = M->DownOf(Order[h]); if (R >= 0 && --Ins[R] == 0) { Order.Add(R); } }
		TArray<double> Area, Length;
		Area.Init(1.0, NC); Length.Init(0.0, NC);
		TArray<int32> Strahler, Tops;
		Strahler.Init(0, NC); Tops.Init(0, NC);
		for (const int32 C : Order)
		{
			const int32 R = M->DownOf(C);
			if (M->IsRiver(C) && Strahler[C] == 0) { Strahler[C] = 1; }
			if (R < 0) { continue; }
			// (Through a lake: its cells on the way from where a river comes in to its outlet carry the river's order on, as
			// the Earth's are counted, a lake no end to a stream; counted as ends, each lake set its outlet's order back to 1.)
			const auto Net = [&M](int32 X) { return M->IsRiver(X) || (M->Lake[X] >= 100.f && M->DischargeM3s(X) >= M->RiverStartM3s); };
			Area[R] += Area[C];
			const double Step = FMath::Acos(FMath::Clamp(FVector::DotProduct(M->CellDir(C / (N * N), C % N, (C % (N * N)) / N), M->CellDir(R / (N * N), R % N, (R % (N * N)) / N)), -1.0, 1.0)) * P.RadiusCm;
			Length[R] = FMath::Max(Length[R], Length[C] + Step);
			if (Net(C) && Net(R))
			{
				if (Strahler[C] > Tops[R]) { Tops[R] = Strahler[C]; Strahler[R] = Strahler[C]; }
				else if (Strahler[C] == Tops[R] && Strahler[C] > 0) { Strahler[R] = Strahler[C] + 1; }
			}
		}
		// Hack's law: a river's longest course against the land it drains, L ~ A^h (the Earth's h 0.5 to 0.6).
		TArray<double> LogA, LogL;
		for (int32 C = 0; C < NC; ++C) { if (M->IsRiver(C) && Area[C] >= 30.0 && Length[C] > 0.0) { LogA.Add(FMath::Loge(Area[C] * CellCm * CellCm / 1.0e10)); LogL.Add(FMath::Loge(Length[C] / 1.0e5)); } }
		const double Hack = Slope(LogA, LogL);
		// Horton's ratio: how many streams of each order to the next (the Earth's 3 to 5), counting each stream where it
		// ends (runs into a greater one, or the sea; a lake it runs on through).
		TArray<int32> Streams;
		Streams.Init(0, 16);
		const auto NetC = [&M](int32 X) { return M->IsRiver(X) || (M->Lake[X] >= 100.f && M->DischargeM3s(X) >= M->RiverStartM3s); };
		for (int32 C = 0; C < NC; ++C)
		{
			if (!NetC(C)) { continue; }
			const int32 R = M->DownOf(C);
			const bool bEnds = R < 0 || !NetC(R) || Strahler[R] != Strahler[C];
			if (bEnds) { ++Streams[FMath::Clamp(Strahler[C], 0, 15)]; }
		}
		double RbSum = 0.0; int32 RbN = 0; FString RbS;
		for (int32 w = 1; w < 15; ++w)
		{
			if (Streams[w] > 0) { RbS += FString::Printf(TEXT(" %d"), Streams[w]); }
			if (Streams[w] >= 5 && Streams[w + 1] >= 1) { RbSum += (double)Streams[w] / Streams[w + 1]; ++RbN; }
		}
		// The lakes' sizes: how many as large as so many cells and more, N(>A) ~ A^-b (the Earth's b about 1).
		TArray<int32> Sizes;
		TArray<double> OneCellDepthM;
		{
			TArray<uint8> Seen;
			Seen.SetNumZeroed(NC);
			for (int32 C = 0; C < NC; ++C)
			{
				if (Seen[C] || M->Lake[C] < 100.f) { continue; }
				int32 Count = 0;
				TArray<int32> Stack;
				Stack.Add(C); Seen[C] = 1;
				while (Stack.Num() > 0)
				{
					const int32 X = Stack.Pop(EAllowShrinking::No);
					++Count;
					for (int32 K = 0; K < 8; ++K) { const int32 Nb = M->Neighbour(X, K); if (!Seen[Nb] && M->Lake[Nb] >= 100.f) { Seen[Nb] = 1; Stack.Add(Nb); } }
				}
				Sizes.Add(Count);
				if (Count == 1) { OneCellDepthM.Add(M->Lake[C] * 0.01); }
			}
		}
		Sizes.Sort([](int32 A, int32 B) { return A > B; });
		// How much of the land the lakes cover, by kind (the Earth's lakes some 2 to 4% of its land), and how many there are
		// of ten cells and more and of a hundred.
		int32 LandCells = 0, LakeCells[3] = { 0, 0, 0 };
		for (int32 C = 0; C < NC; ++C)
		{
			if (M->DownOf(C) < 0 && M->Surface.IsValidIndex(C) && M->Surface[C] <= 0.f) { continue; }
			++LandCells;
			if (M->Lake[C] >= 100.f) { ++LakeCells[M->LakeKind.IsValidIndex(C) ? FMath::Min((int32)M->LakeKind[C], 2) : 0]; }
		}
		int32 Of10 = 0, Of100 = 0;
		OneCellDepthM.Sort();
		for (const int32 Sz : Sizes) { Of10 += Sz >= 10 ? 1 : 0; Of100 += Sz >= 100 ? 1 : 0; }
		TArray<double> LogS, LogN;
		for (int32 i = 0; i < Sizes.Num(); ++i) { if (Sizes[i] >= 2) { LogS.Add(FMath::Loge((double)Sizes[i])); LogN.Add(FMath::Loge((double)(i + 1))); } }
		const double LakeB = -Slope(LogS, LogN);
		// River mouths: how each river meets its coast (its way where its course first runs over the sea, the land without
		// its water) against square to the coast there (from the land toward the sea: of 32 bearings 1.5 km out, those over
		// the sea less those over the land): the Earth's rivers meet their coasts about square on; past 60 degrees, a river
		// running along its coast. And how many run out to an outlet of their own (MouthOutlets).
		int32 Outlets = 0;
		for (const uint32 O : M->MouthOutlets) { Outlets += O != 0 ? 1 : 0; }
		// The rest: their own middle over the sea, or no coast near (how far the sea lies, of 32 bearings out to 4 cells).
		int32 AtSea = 0, NoCoast = 0, DryDeltas = 0;
		TArray<double> SeaKm;
		for (int32 i = 0; i < M->MouthCells.Num(); ++i)
		{
			const int32 C = M->MouthCells[i];
			if (M->MouthOutlets[i] != 0) { continue; }
			const FVector Pc = M->CellDir(C / (N * N), C % N, (C % (N * N)) / N);
			if (SlonkTerrain::SampleStructure(Dry, Pc, 0.0).HeightCm < 0.0) { ++AtSea; continue; }
			++NoCoast;
			const FVector E1 = FVector::CrossProduct(FMath::Abs(Pc.Z) < 0.99 ? FVector::ZAxisVector : FVector::XAxisVector, Pc).GetSafeNormal(), E2 = FVector::CrossProduct(Pc, E1);
			double Near = -1.0;
			for (double Dc = 1.0e5; Dc <= 4.0 * CellCm && Near < 0.0; Dc += 1.0e5)
			{
				for (int32 b = 0; b < 32 && Near < 0.0; ++b)
				{
					const double Th = b * UE_DOUBLE_PI / 16.0;
					if (SlonkTerrain::SampleStructure(Dry, (Pc + (E1 * FMath::Cos(Th) + E2 * FMath::Sin(Th)) * (Dc / P.RadiusCm)).GetSafeNormal(), 0.0).HeightCm < 0.0) { Near = Dc / 1.0e5; }
				}
			}
			SeaKm.Add(Near);
		}
		SeaKm.Sort();
		int32 NoSea = 0;
		for (const double K : SeaKm) { NoSea += K < 0.0 ? 1 : 0; }
		auto MouthAngles = [&](const FLandModel& L)
		{
			TArray<double> Angles;
			int32 MouthsSeen = 0;
			for (int32 C = 0; C < NC; ++C)
			{
				if (!L.IsRiver(C) || L.Lake[C] >= 100.f || L.DischargeM3s(C) < 100.0) { continue; }
				const int32 R = L.DownOf(C);
				if (!(L.DownOf(R) < 0 && L.Surface[R] <= 0.f && L.Lake[R] < 100.f)) { continue; }
				if ((++MouthsSeen) % 8 != 0) { continue; }
				double Tc = -1.0;
				for (int32 k = 0; k <= 64 && Tc < 0.0; ++k) { if (SlonkTerrain::SampleStructure(Dry, L.RiverPoint(C, k / 64.0), 0.0).HeightCm < 0.0) { Tc = k / 64.0; } }
				if (Tc < 0.0) { continue; }
				const FVector Kp = L.RiverPoint(C, Tc);
				const FVector Way = Tangent(Kp, L.RiverPoint(C, FMath::Min(Tc + 0.02, 1.0)) - L.RiverPoint(C, FMath::Max(Tc - 0.02, 0.0)));
				const FVector E1 = FVector::CrossProduct(FMath::Abs(Kp.Z) < 0.99 ? FVector::ZAxisVector : FVector::XAxisVector, Kp).GetSafeNormal(), E2 = FVector::CrossProduct(Kp, E1);
				FVector Square = FVector::ZeroVector;
				for (int32 b = 0; b < 32; ++b)
				{
					const double Th = b * UE_DOUBLE_PI / 16.0;
					const FVector Hd = E1 * FMath::Cos(Th) + E2 * FMath::Sin(Th);
					Square += Hd * (SlonkTerrain::SampleStructure(Dry, (Kp + Hd * (1.5e5 / P.RadiusCm)).GetSafeNormal(), 0.0).HeightCm < 0.0 ? 1.0 : -1.0);
				}
				if (Way.IsNearlyZero() || Square.IsNearlyZero()) { continue; }
				Angles.Add(FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(Way, Square.GetSafeNormal()), -1.0, 1.0))));
			}
			Angles.Sort();
			return Angles;
		};
		TArray<double> Angles = MouthAngles(*M);
		FLandModel Grid = *M;
		for (uint32& O : Grid.MouthOutlets) { O = 0; }
		TArray<double> GridAngles = MouthAngles(Grid);
		int32 GridAlong = 0;
		for (const double A : GridAngles) { GridAlong += A > 60.0 ? 1 : 0; }
		int32 Along = 0;
		for (const double A : Angles) { Along += A > 60.0 ? 1 : 0; }
		// Deltas: whether each river runs out across the land it built, against the way the land it built lies from its
		// course's end (out across it: within 45 degrees; a river crossing its delta's foot: past 60); how far they reach,
		// and how many channels each has; and the shapes none of whose channels reach the sea.
		TArray<double> DeltaAngles, DeltaReach, DeltaChannels;
		int32 NDeltas = 0, NRuns = 0;
		for (int32 i = 0; i < M->MouthCells.Num(); ++i)
		{
			FLandDeltaShape Sh;
			if (!M->DeltaShape(i, Sh)) { continue; }
			bool bSea = false;
			for (const FLandDeltaShape::FChannel& Ch : Sh.Channels) { bSea |= Ch.P.Num() > 0 && SlonkTerrain::SampleStructure(Dry, Sh.Where(Ch.P.Last(), P.RadiusCm), 0.0).HeightCm < 0.0; }
			DryDeltas += bSea ? 0 : 1;
			if (Sh.ReachCm <= 0.0) { ++NRuns; continue; }
			++NDeltas;
			DeltaReach.Add(Sh.ReachCm / 1.0e5);
			DeltaChannels.Add(Sh.Channels.Num());
			if (Sh.Channels.Num() == 0 || Sh.Channels[0].P.Num() < 2) { continue; }
			const FVector2D End = Sh.Channels[0].P[1];
			const FVector2D Exit = (Sh.Channels[0].P.Num() > 2 ? Sh.Channels[0].P[2] - End : End - Sh.Channels[0].P[0]).GetSafeNormal();
			FVector2D Built = FVector2D::ZeroVector;
			for (int32 k = 0; k < Sh.G * Sh.G; ++k)
			{
				if (Sh.Built[k] < 0.99f) { continue; }
				const FVector2D Mid(-Sh.HalfCm + (k % Sh.G + 0.5) * Sh.CellCm, -Sh.HalfCm + (k / Sh.G + 0.5) * Sh.CellCm);
				Built += Mid - End;
			}
			if (Built.IsNearlyZero() || Exit.IsNearlyZero()) { continue; }
			DeltaAngles.Add(FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector2D::DotProduct(Built.GetSafeNormal(), Exit), -1.0, 1.0))));
		}
		DeltaReach.Sort();
		DeltaChannels.Sort();
		DeltaAngles.Sort();
		int32 Across = 0;
		for (const double A : DeltaAngles) { Across += A > 60.0 ? 1 : 0; }
		auto Med = [](const TArray<double>& V) { return V.Num() ? V[V.Num() / 2] : 0.0; };
		// Rivers' winding: along three reaches down each main stem (its course as RiverPoint has it, 32 places a reach),
		// its length over the way straight across from end to end; the Earth's rivers 1.1 to 1.5 at this scale, a mountain
		// stream about 1.1; under 1.03, dead straight. And the same with every course unbent.
		auto Sinuosity = [&](const FLandModel& L, TArray<double>& Out)
		{
			for (int64 Kc = 0; Kc < NC && Out.Num() < 4000; Kc += 97)
			{
				const int32 C0 = (int32)((Kc * 1000003LL) % NC);
				if (!L.IsRiver(C0) || L.Lake[C0] >= 100.f) { continue; }
				double Len = 0.0;
				FVector Prev = L.RiverPoint(C0, 0.0), First = Prev;
				int32 C = C0, Reaches = 0;
				for (; Reaches < 3 && C >= 0 && L.IsRiver(C) && L.Lake[C] < 100.f && L.DownOf(C) >= 0; ++Reaches)
				{
					for (int32 q = 1; q <= 32; ++q) { const FVector Pt = L.RiverPoint(C, q / 32.0); Len += (Pt - Prev).Size(); Prev = Pt; }
					const int32 R = L.DownOf(C);
					if (L.UpOf(R) != C) { ++Reaches; break; }
					C = R;
				}
				if (Reaches < 3) { continue; }
				const double Chord = (Prev - First).Size();
				if (Chord > 0.0) { Out.Add(Len / Chord); }
			}
			Out.Sort();
		};
		TArray<double> Sin, SinUnbent;
		Sinuosity(*M, Sin);
		{
			FLandModel Flat = *M;
			Flat.RiverBends.Reset();
			Sinuosity(Flat, SinUnbent);
		}
		auto Under = [](const TArray<double>& V, double X) { int32 K = 0; for (const double A : V) { K += A < X ? 1 : 0; } return K; };
		// Estuaries: the rivers bringing too little to build a delta that meet the sea in a funnel; how wide their mouths are and
		// how far up their funnels reach (where the width has fallen to a third of the way to the river's own).
		TArray<double> EstW, EstL;
		for (int32 i = 0; i < M->MouthCells.Num(); ++i)
		{
			const uint32 Rc = M->MouthRecords[i];
			if (((Rc >> 30) & 3) != 2) { continue; }
			EstW.Add(((Rc >> 16) & 0x3FFF) * 1.0e3 / 1.0e5);
			EstL.Add((Rc & 0xFF) * 2.5e4 / 1.0e5);
		}
		EstW.Sort();
		EstL.Sort();
		Card += FString::Printf(TEXT("rivers: %d cells; Hack's law L ~ A^%.2f (the Earth's 0.5 to 0.6)\n"), M->NumRiverCells, Hack);
		Card += FString::Printf(TEXT("streams by order:%s; Horton's ratio %.2f (the Earth's 3 to 5)\n"), *RbS, RbN ? RbSum / RbN : 0.0);
		Card += FString::Printf(TEXT("lakes: %d; their sizes N(>A) ~ A^-%.2f (the Earth's about 1); %d of 10 cells and more, %d of 100 (a cell %.0f km2); %d of one cell, %.0f / %.0f m deep (median / 90th centile)\n"), Sizes.Num(), LakeB, Of10, Of100, CellCm * CellCm / 1.0e10,
			OneCellDepthM.Num(), OneCellDepthM.Num() ? OneCellDepthM[OneCellDepthM.Num() / 2] : 0.0, OneCellDepthM.Num() ? OneCellDepthM[OneCellDepthM.Num() * 9 / 10] : 0.0);
		Card += FString::Printf(TEXT("lakes over the land: %.1f%% open, %.1f%% salt lakes, %.1f%% salt pans (the Earth's lakes some 2 to 4%%); the beds of lakes the wear let out %.1f%%\n"),
			100.0 * LakeCells[0] / FMath::Max(LandCells, 1), 100.0 * LakeCells[1] / FMath::Max(LandCells, 1), 100.0 * LakeCells[2] / FMath::Max(LandCells, 1), 100.0 * M->BedLevels.Num() / FMath::Max(LandCells, 1));
		Card += FString::Printf(TEXT("rivers' winding over three reaches: %.3f / %.3f (median / 90th centile), %d of %d under 1.03 (dead straight); unbent, %.3f / %.3f and %d (the Earth's 1.1 to 1.5)\n"),
			Med(Sin), Sin.Num() ? Sin[FMath::FloorToInt32(0.9 * (Sin.Num() - 1))] : 0.0, Under(Sin, 1.03), Sin.Num(), Med(SinUnbent), SinUnbent.Num() ? SinUnbent[FMath::FloorToInt32(0.9 * (SinUnbent.Num() - 1))] : 0.0, Under(SinUnbent, 1.03));
		Card += FString::Printf(TEXT("river mouths: %d of %d running out to an outlet of their own; of %d looked at, each meeting its coast %.0f degrees off square to it (the median), %d past 60 (running along it); through the cells' middles, %.0f degrees and %d\n"),
			Outlets, M->MouthCells.Num(), Angles.Num(), Med(Angles), Along, Med(GridAngles), GridAlong);
		Card += FString::Printf(TEXT("mouths without an outlet: %d with their own middle over the sea, %d with no coast near (the sea %.0f km off, the median; %d with none within 4 cells)\n"),
			AtSea, NoCoast, SeaKm.Num() ? SeaKm[SeaKm.Num() / 2] : 0.0, NoSea);
		Card += FString::Printf(TEXT("deltas: %d, reaching %.1f / %.1f / %.1f km from where their rivers meet the coast (median / 90th centile / most), with %.0f / %.0f channels (median / most); %d rivers run on across the land to the sea; %d shapes none of whose channels reach the sea; of %d deltas looked at, the river leaving its course's end %.0f degrees off the way the land it built lies from there (the median), %d past 60 (crossing their delta)\n"),
			NDeltas, DeltaReach.Num() ? DeltaReach[DeltaReach.Num() / 2] : 0.0, DeltaReach.Num() ? DeltaReach[FMath::FloorToInt32(0.9 * (DeltaReach.Num() - 1))] : 0.0, DeltaReach.Num() ? DeltaReach.Last() : 0.0,
			DeltaChannels.Num() ? DeltaChannels[DeltaChannels.Num() / 2] : 0.0, DeltaChannels.Num() ? DeltaChannels.Last() : 0.0, NRuns, DryDeltas, DeltaAngles.Num(), Med(DeltaAngles), Across);
		// The land as the game draws it (the field and the model, with its fine detail), at 20,000 places scattered over it
		// out of the polar snow: how high (its centiles and its mean; the Earth's land stands 840 m on the mean), how steep at
		// 90 m (from the places 90 m east and north of each), and its relief over 10 km (the highest less the lowest ground of
		// 25 places over a 10 km square, read at 500 m, at every tenth place).
		TArray<double> LandH, LandSlope, LandRel;
		double SumH = 0.0;
		// (Spread evenly over the sphere, as a Fibonacci lattice of 400,000 points taken in a scattered order: the cells are
		// smaller toward a face's corners, and taking them evenly by index weighed those corners' land over the rest.)
		constexpr int64 NFib = 400000;
		for (int64 K = 0; K < NFib && LandH.Num() < 20000; ++K)
		{
			const int64 Kf = (K * 1000003LL) % NFib;
			const double Zf = 1.0 - 2.0 * (Kf + 0.5) / NFib, Rf = FMath::Sqrt(FMath::Max(0.0, 1.0 - Zf * Zf)), Phf = Kf * 2.399963229728653;
			const FVector D(Rf * FMath::Cos(Phf), Rf * FMath::Sin(Phf), Zf);
			if (FMath::Abs(D.Z) > 0.75) { continue; }
			const FVector E1 = FVector::CrossProduct(FMath::Abs(D.Z) < 0.99 ? FVector::ZAxisVector : FVector::XAxisVector, D).GetSafeNormal(), E2 = FVector::CrossProduct(D, E1);
			const FPlanetTerrainSample S0 = SlonkTerrain::Sample(Wet, D, 9000.0);
			if (S0.bWater || S0.HeightCm <= 0.0) { continue; }
			const double Hx = SlonkTerrain::Sample(Wet, (D + E1 * (9000.0 / P.RadiusCm)).GetSafeNormal(), 9000.0).HeightCm;
			const double Hy = SlonkTerrain::Sample(Wet, (D + E2 * (9000.0 / P.RadiusCm)).GetSafeNormal(), 9000.0).HeightCm;
			LandH.Add(S0.HeightCm / 100.0);
			SumH += S0.HeightCm / 100.0;
			LandSlope.Add(FMath::RadiansToDegrees(FMath::Atan(FMath::Sqrt(FMath::Square(Hx - S0.HeightCm) + FMath::Square(Hy - S0.HeightCm)) / 9000.0)));
			if (LandH.Num() % 10 == 0)
			{
				double Lo = 1.0e30, Hi = -1.0e30;
				for (int32 a = -2; a <= 2; ++a)
				{
					for (int32 b2 = -2; b2 <= 2; ++b2)
					{
						const double Hq = SlonkTerrain::Sample(Wet, (D + (E1 * a + E2 * b2) * (2.5e5 / P.RadiusCm)).GetSafeNormal(), 5.0e4).HeightCm;
						Lo = FMath::Min(Lo, Hq); Hi = FMath::Max(Hi, Hq);
					}
				}
				LandRel.Add((Hi - Lo) / 100.0);
			}
		}
		LandH.Sort(); LandSlope.Sort(); LandRel.Sort();
		auto PctL = [](const TArray<double>& V, double F) { return V.Num() ? V[FMath::Clamp(FMath::FloorToInt32(F * (V.Num() - 1)), 0, V.Num() - 1)] : 0.0; };
		auto Over = [](const TArray<double>& V, double X) { int32 K2 = 0; for (const double A : V) { K2 += A > X ? 1 : 0; } return V.Num() ? 100.0 * K2 / V.Num() : 0.0; };
		Card += FString::Printf(TEXT("land as drawn, at %d places: heights %.0f / %.0f / %.0f / %.0f m (10th / 50th / 90th / 99th centile), %.0f m on the mean (the Earth's 840 m); slopes at 90 m %.1f degrees (median), %.1f%% over 15 and %.1f%% over 30; relief over 10 km %.0f / %.0f m (median / 90th centile)\n"),
			LandH.Num(), PctL(LandH, 0.1), PctL(LandH, 0.5), PctL(LandH, 0.9), PctL(LandH, 0.99), LandH.Num() ? SumH / LandH.Num() : 0.0,
			PctL(LandSlope, 0.5), Over(LandSlope, 15.0), Over(LandSlope, 30.0), PctL(LandRel, 0.5), PctL(LandRel, 0.9));
		Card += FString::Printf(TEXT("estuaries: %d, their mouths %.1f / %.1f / %.1f km wide (median / 90th centile / most), their funnels %.0f / %.0f km long (median / most)\n"),
			EstW.Num(), Med(EstW), EstW.Num() ? EstW[FMath::FloorToInt32(0.9 * (EstW.Num() - 1))] : 0.0, EstW.Num() ? EstW.Last() : 0.0, Med(EstL), EstL.Num() ? EstL.Last() : 0.0);
	}
	const double T3 = FPlatformTime::Seconds();
	Card += RainCard;
	Index += Card;
	Index += FString::Printf(TEXT("drawn in %.1f s, the card in %.1f s\n"), T2 - T1, T3 - T2);
	const FString Only = OnlyWord.IsEmpty() ? FString() : FString(TEXT("_only"));
	FFileHelper::SaveStringToFile(Index, *(Out / (TEXT("index") + Only + TEXT(".txt"))));
	// Pages to look at it all: this run's places, each map beside its view; and each beside the run before's.
	{
		FString Html = TEXT("<!doctype html><meta charset=utf-8><title>Land lab</title><style>body{font:14px sans-serif;background:#111;color:#ddd;margin:16px}img{width:49%;vertical-align:top}h3{margin:18px 0 6px}pre{color:#9c9}</style>");
		FString Cmp = Html + TEXT("<h2>Land lab: the run before (left) and this one (right)</h2>");
		Html += TEXT("<h2>Land lab</h2><pre>") + Card + TEXT("</pre>");
		for (int32 k = 0; k < Places.Num(); ++k)
		{
			if (!OnlyWord.IsEmpty() && !Places[k].Name.Contains(OnlyWord)) { continue; }
			const FString Stem = FString::Printf(TEXT("%02d_%s"), k, *Places[k].Name);
			Html += FString::Printf(TEXT("<h3>%s: %s</h3><img src=\"%s_map.png\"> <img src=\"%s_view.png\">"), *Stem, *Places[k].Caption, *Stem, *Stem);
			Cmp += FString::Printf(TEXT("<h3>%s: %s</h3><img src=\"../prev/%s_view.png\"> <img src=\"%s_view.png\"><br><img src=\"../prev/%s_map.png\"> <img src=\"%s_map.png\">"), *Stem, *Places[k].Caption, *Stem, *Stem, *Stem, *Stem);
		}
		FFileHelper::SaveStringToFile(Html, *(Out / (TEXT("index") + Only + TEXT(".html"))));
		FFileHelper::SaveStringToFile(Cmp, *(Out / (TEXT("compare") + Only + TEXT(".html"))));
	}
	AddInfo(FString::Printf(TEXT("land lab: %d places drawn to %s in %.1f s (the world worn in %.1f s)"), Places.Num(), *Out, T2 - T1, T1 - T0));
	TArray<FString> Lines;
	Card.ParseIntoArrayLines(Lines);
	for (const FString& Ln : Lines) { AddInfo(Ln); }
	TestTrue(TEXT("the land lab drew its places"), Places.Num() > 5);
	return true;
}

#endif
