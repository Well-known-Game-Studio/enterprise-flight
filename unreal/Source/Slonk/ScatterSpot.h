// Slonk - what the scatter reads of a spot on a chunk's drawn ground, and the hashed draws it places things by: the
// helpers the rocks and plants are placed with (TerrainScatter.cpp), kept here for whatever else is placed on the
// chunks' ground or by their lattices. A cell's hash gives its draws, the chunk's fields interpolated on the drawn
// triangle give the ground a piece stands on, and the climate, the forest and the colour of the living ground there
// follow from those, every one a pure function of the planet and the chunk.

#pragma once

#include "CoreMinimal.h"
#include "PlanetTerrain.h"
#include "TerrainScatter.h"

namespace SlonkScatter
{
	FORCEINLINE uint64 Mix64(uint64 X)
	{
		X ^= X >> 33; X *= 0xff51afd7ed558ccdULL; X ^= X >> 33; X *= 0xc4ceb9fe1a85ec53ULL; X ^= X >> 33;
		return X;
	}
	FORCEINLINE uint64 CellHash(int32 Face, int32 Level, int64 GX, int64 GY, uint64 Salt)
	{
		return Mix64(Mix64(Mix64((uint64)GX * 0x9E3779B97F4A7C15ULL ^ Salt) ^ (uint64)GY * 0xC2B2AE3D27D4EB4FULL) ^ (((uint64)Face << 8) | (uint64)Level));
	}
	/** Successive unit values in [0, 1) from one cell's hash, sixteen bits at a time, remixed when they run out. */
	struct FDraw
	{
		uint64 H;
		int32 Used = 0;
		explicit FDraw(uint64 InH) : H(InH) {}
		double Next()
		{
			if (Used == 4) { H = Mix64(H + 0x9E3779B97F4A7C15ULL); Used = 0; }
			const double V = (double)((H >> (16 * Used)) & 0xffffu) / 65536.0;
			++Used;
			return V;
		}
	};
	FORCEINLINE double SmoothStep(double Lo, double Hi, double V)
	{
		const double T = FMath::Clamp((V - Lo) / (Hi - Lo), 0.0, 1.0);
		return T * T * (3.0 - 2.0 * T);
	}

	/** What a point of the chunk stands on: the chunk's fields there, bilinear, and its place on the drawn mesh. */
	struct FSpot
	{
		double Shelf = 0., Scree = 0., Runoff = 0.;
		double Slope = 0, Rock = 0, Wet = 0, Ice = 0, Canyon = 0, Wall = 0, Crater = 0, Table = 0, River = 0, HeightCm = 0, Stratum = 0;
		/** A strange world's own geology there (FPlanetTerrainSample::Geo): nothing grows on it. */
		double Geo = 0;
		/** A salt crust there (FPlanetTerrainSample::Salt): a pan's floor is bare, no rock lies on it. */
		double Salt = 0;
		/** By the land model's water (FPlanetTerrainSample): the band of woods along a river's banks, where reeds stand, and
		 *  how much the land model holds the ground as its water left it (a floodplain, a lake's shore). */
		double Bank = 0, Marsh = 0, Held = 0;
		/** How it lies in the land about it (FPlanetTerrainSample::Lie), and how far apart the points it is read between are, cm
		 *  (0: a place read by itself). */
		double Lie = 0, CellCm = 0;
		/** By the land model's coasts: how sheltered from the sea's waves, and how salt the water beside it is
		 *  (FPlanetTerrainSample::Sheltered, Brackish); and how much of it is a beach's sand (BeachShare: set by the callers
		 *  that know the drawn ground's slope, 0 else). */
		double Sheltered = 0, Brackish = 0, Beach = 0;
		/** The sample's Linea: a crack's stain on an icy crust, a dune's sand on a world with dunes. */
		double Linea = 0;
		/** The share of what would grow there that does: all of it off the geology (exactly 1 where there is none), none
		 *  where the ground is the geology's, as the material draws it (terrain_material.py's geo). */
		double Grows() const { const double T = FMath::Clamp((Geo - 0.1) / 0.4, 0.0, 1.0); return 1.0 - T * T * (3.0 - 2.0 * T); }
		/** On the drawn triangle, chunk-relative; the triangle's normal; the radial up and unit direction there. */
		FVector Pt, Nt, Up;
		/** The refinement's regimes from the structure's slope (the same at every level of the quadtree). */
		double Cliff = 0, Talus = 0, Flat = 0, Rocky = 0, WallFoot = 0, Gorge = 0;
		/** The drawn triangle's three grid vertices and the point's weights on them, as the rasteriser interpolates. */
		int32 Vk[3] = { 0, 0, 0 };
		double Vw[3] = { 0.0, 0.0, 0.0 };
	};

	/** How much of the ground is a beach's sand, 0..1, as the terrain material lays it (terrain_material.py's beach, which
	 *  this mirrors): the lowest ground over the sea (all of it to 30 cm, none past 80: the land's coasts rise so gently that
	 *  this is a strip some 25 to 300 m wide, 80 on the median, where ground under 3 m ran on 400 m), as gentle as a beach
	 *  lies (its drawn slope, one less the cosine, under 0.012, about 9 degrees; none past 0.04, 16), not a mountain's rock,
	 *  behind an open coast (none where the land model has the shore sheltered from the waves: an estuary's funnel, a
	 *  delta). Nothing grows on it. */
	inline double BeachShare(double HeightCm, double VertexSlope, double Rock, double Sheltered)
	{
		if (HeightCm <= 0.0 || HeightCm >= 80.0) { return 0.0; }
		return (1.0 - SmoothStep(30.0, 80.0, HeightCm)) * (1.0 - SmoothStep(0.012, 0.04, VertexSlope)) * (1.0 - SmoothStep(0.35, 0.8, Rock))
			* (1.0 - FMath::Clamp(Sheltered, 0.0, 1.0));
	}

	/** How much of a settlement's clearing (SlonkCities::ClearingAt) a place is cut for, 0..1, as the terrain material cuts it:
	 *  all of it on any ground a town may be founded on (SlonkCities' LandFactor: a slope of 1 in 4 at the most, 0.03 as drawn,
	 *  one less the cosine, and 2 km up), none on a steep slope (past 0.07, about 2 in 5) nor over 2.4 km up, where the point
	 *  a clearing goes by has no town: people clear the gentle ground and leave the steep to its woods. (Where there is a town,
	 *  its own steep ground is bare as its gentle is: TreeCover leaves the canopy off it, as no tree stands there.) */
	inline double ClearedFor(double VertexSlope, double HeightCm)
	{
		return (1.0 - SmoothStep(0.03, 0.07, VertexSlope)) * (1.0 - SmoothStep(2.0e5, 2.4e5, HeightCm));
	}

	/** How much of a world's rock colour its loose rocks have: the terrain material's own shade of it, between that of the faces they
	 *  come off and of the debris they lie in (terrain_material.py's rockLum), which darkens a pale rock to what rock is and leaves a dark
	 *  one, or a crust of ice, as it is. */
	inline float RockShade(const FLinearColor& Mountain)
	{
		const float Lum = FMath::Max(0.3f * Mountain.R + 0.59f * Mountain.G + 0.11f * Mountain.B, 0.02f);
		return FMath::Lerp(FMath::Min(0.29f / Lum, 0.85f), 0.85f, (float)SmoothStep(0.6, 0.7, Lum));
	}

	/** The grass's colour on a slope, over a meadow's: duller, as the material has the ground under it (terrain_material.py's soil). */
	inline FLinearColor GrassOnSlope(double VertexSlope, double Wet, double Life)
	{
		return FMath::Lerp(FLinearColor::White, FLinearColor(0.74f, 0.7f, 0.72f), (float)(FMath::Clamp(Life * 3.0, 0.0, 1.0) * SmoothStep(0.006, 0.05, VertexSlope) * FMath::Clamp(Wet * 1.5, 0.0, 1.0)));
	}

	struct FChunkFrame
	{
		const SlonkScatter::FChunkGrid& G;
		double U0, V0, U1, V1, Wd;
		explicit FChunkFrame(const SlonkScatter::FChunkGrid& InG) : G(InG)
		{
			const double Cells = (double)((int64)1 << G.Depth);
			Wd = 2.0 / Cells;
			U0 = -1.0 + Wd * (double)G.X; V0 = -1.0 + Wd * (double)G.Y;
			U1 = U0 + Wd; V1 = V0 + Wd;
		}
		bool Inside(double U, double V) const { return U >= U0 && U < U1 && V >= V0 && V < V1; }
		int32 Index(int32 i, int32 j) const { return (j + G.Margin) * G.W + (i + G.Margin); }

		/** False over water, where a cell's corner is water. */
		bool SpotAt(double U, double V, FSpot& S) const
		{
			const double Fu = (U - U0) / Wd * G.Steps, Fv = (V - V0) / Wd * G.Steps;
			const int32 i = FMath::Clamp((int32)Fu, 0, G.Steps - 1), j = FMath::Clamp((int32)Fv, 0, G.Steps - 1);
			const double fx = FMath::Clamp(Fu - i, 0.0, 1.0), fy = FMath::Clamp(Fv - j, 0.0, 1.0);
			const int32 kA = Index(i, j), kB = Index(i + 1, j), kC = Index(i, j + 1), kD = Index(i + 1, j + 1);
			const FPlanetTerrainSample& SA = G.Samples[kA]; const FPlanetTerrainSample& SB = G.Samples[kB];
			const FPlanetTerrainSample& SC = G.Samples[kC]; const FPlanetTerrainSample& SD = G.Samples[kD];
			if (SA.bWater || SB.bWater || SC.bWater || SD.bWater) { return false; }
			auto Bi = [&](double a, double b, double c, double d) { return FMath::Lerp(FMath::Lerp(a, b, fx), FMath::Lerp(c, d, fx), fy); };
			S.Shelf = Bi(SA.Shelf, SB.Shelf, SC.Shelf, SD.Shelf);
			S.Scree = Bi(SA.Scree, SB.Scree, SC.Scree, SD.Scree);
			S.Runoff = Bi(SA.Runoff, SB.Runoff, SC.Runoff, SD.Runoff);
			S.Slope = Bi(SA.Slope, SB.Slope, SC.Slope, SD.Slope);
			S.Rock = Bi(SA.Rock, SB.Rock, SC.Rock, SD.Rock);
			S.Wet = Bi(SA.Wet, SB.Wet, SC.Wet, SD.Wet);
			S.Ice = Bi(SA.Ice, SB.Ice, SC.Ice, SD.Ice);
			S.Canyon = Bi(SA.Canyon, SB.Canyon, SC.Canyon, SD.Canyon);
			S.Wall = Bi(SA.Wall, SB.Wall, SC.Wall, SD.Wall);
			S.Crater = Bi(SA.Crater, SB.Crater, SC.Crater, SD.Crater);
			S.Table = Bi(SA.Table, SB.Table, SC.Table, SD.Table);
			S.River = Bi(SA.River, SB.River, SC.River, SD.River);
			S.HeightCm = Bi(SA.HeightCm, SB.HeightCm, SC.HeightCm, SD.HeightCm);
			S.Geo = Bi(SA.Geo, SB.Geo, SC.Geo, SD.Geo);
			S.Bank = Bi(SA.Bank, SB.Bank, SC.Bank, SD.Bank);
			S.Marsh = Bi(SA.Marsh, SB.Marsh, SC.Marsh, SD.Marsh);
			S.Held = Bi(SA.Held, SB.Held, SC.Held, SD.Held);
			S.Lie = Bi(SA.Lie, SB.Lie, SC.Lie, SD.Lie);
			// (The level's, not the chunk's own, which is up to 1.4 times narrower by a face's edges: by its own, two chunks of a level
			// side by side read patches of the woods down to different sizes, and parted along their edge.)
			S.CellCm = 0.5 * UE_DOUBLE_PI * G.Origin.Size() / ((double)((int64)1 << G.Depth) * G.Steps);
			S.Sheltered = Bi(SA.Sheltered, SB.Sheltered, SC.Sheltered, SD.Sheltered);
			S.Brackish = Bi(SA.Brackish, SB.Brackish, SC.Brackish, SD.Brackish);
			S.Linea = Bi(SA.Linea, SB.Linea, SC.Linea, SD.Linea);
			S.Stratum = FMath::Max(FMath::Max(SA.Stratum, SB.Stratum), FMath::Max(SC.Stratum, SD.Stratum));
			// On the drawn triangle: the cell's two triangles split along the (i+1, j)-(i, j+1) diagonal, as built.
			FVector Pa, Pb, Pc;
			if (fx + fy <= 1.0)
			{
				Pa = G.Pos[kA]; Pb = G.Pos[kB]; Pc = G.Pos[kC];
				S.Vk[0] = kA; S.Vk[1] = kB; S.Vk[2] = kC;
				S.Vw[0] = 1.0 - fx - fy; S.Vw[1] = fx; S.Vw[2] = fy;
			}
			else
			{
				Pa = G.Pos[kD]; Pb = G.Pos[kC]; Pc = G.Pos[kB];
				S.Vk[0] = kD; S.Vk[1] = kC; S.Vk[2] = kB;
				S.Vw[0] = fx + fy - 1.0; S.Vw[1] = 1.0 - fx; S.Vw[2] = 1.0 - fy;
			}
			// (The salt crust as the material draws it, across the triangle (UV5.x): bilinear, a spot on a triangle whose
			// corners are all crust read some ground bare, and a rock stood on the crust.)
			S.Salt = S.Vw[0] * G.Samples[S.Vk[0]].Salt + S.Vw[1] * G.Samples[S.Vk[1]].Salt + S.Vw[2] * G.Samples[S.Vk[2]].Salt;
			// (And the wetness, the banks and the marsh the plants are read from, so the quad's fourth corner grows nothing on
			// a crusted triangle.)
			auto Tri = [&](auto Field) { return S.Vw[0] * Field(G.Samples[S.Vk[0]]) + S.Vw[1] * Field(G.Samples[S.Vk[1]]) + S.Vw[2] * Field(G.Samples[S.Vk[2]]); };
			S.Wet = Tri([](const FPlanetTerrainSample& X) { return (double)X.Wet; });
			S.Bank = Tri([](const FPlanetTerrainSample& X) { return (double)X.Bank; });
			S.Marsh = Tri([](const FPlanetTerrainSample& X) { return (double)X.Marsh; });
			S.Pt = Pa * S.Vw[0] + Pb * S.Vw[1] + Pc * S.Vw[2];
			S.Up = (G.Origin + S.Pt).GetSafeNormal();
			S.Nt = FVector::CrossProduct(Pb - Pa, Pc - Pa).GetSafeNormal();
			if (FVector::DotProduct(S.Nt, S.Up) < 0.0) { S.Nt = -S.Nt; }
			if (S.Nt.IsNearlyZero()) { S.Nt = S.Up; }
			S.Cliff = SmoothStep(0.7, 1.3, S.Slope);
			S.Talus = SmoothStep(0.18, 0.5, S.Slope) * (1.0 - S.Cliff);
			S.Flat = 1.0 - SmoothStep(0.12, 0.4, S.Slope);
			S.Rocky = SmoothStep(0.35, 0.8, S.Rock) * (1.0 - S.Cliff);
			S.WallFoot = SmoothStep(0.05, 0.3, S.Wall) * (1.0 - S.Cliff);
			S.Gorge = S.Canyon * (1.0 - SmoothStep(0.03, 0.2, S.Slope));
			return true;
		}

		/** The slope the chunk build writes into a vertex for the material: from its normal by central differences
		 *  over the grid (the margin covers the edges), not from any one triangle's face. */
		double VertexSlope(int32 k) const
		{
			const FVector& D = G.Dirs[k];
			FVector N = FVector::CrossProduct(G.Pos[k + 1] - G.Pos[k - 1], G.Pos[k + G.W] - G.Pos[k - G.W]).GetSafeNormal();
			if (FVector::DotProduct(N, D) < 0.0) { N = -N; }
			if (N.IsNearlyZero()) { N = D; }
			return FMath::Clamp(1.0 - FVector::DotProduct(N, D), 0.0, 1.0);
		}

		/** The terrain material's scrub zone at a spot (terrain_material.py): level, moist, low ground, from the vertex
		 *  attributes it reads (slope, wet, height over the relief), interpolated across the drawn triangle as the
		 *  pixel sees them, so a bush goes where the material draws its dot as strongly as it draws it; none on a beach. And
		 *  the salt scrub's, whatever the rain, where the ground or the water beside is salt (its brackishness, a tenth to a
		 *  half: round a closed basin, by an estuary), off a salt crust, on a world with life (SaltLife: its life and the
		 *  density setting, as the material's TreeLife, times three, to 1). */
		double ScrubZoneAt(const FPlanetTerrainParams& P, const FSpot& S, double SaltLife = 0.0) const
		{
			double Slope = 0.0, Wet = 0.0, Hn = 0.0, Brackish = 0.0, Salt = 0.0;
			for (int32 c = 0; c < 3; ++c)
			{
				const int32 k = S.Vk[c];
				const double H = G.Samples[k].HeightCm;
				Slope += S.Vw[c] * VertexSlope(k);
				Wet += S.Vw[c] * G.Samples[k].Wet;
				Hn += S.Vw[c] * H / FMath::Max(H >= 0.0 ? P.ReliefCm : P.OceanDepthCm, 1.0);
				Brackish += S.Vw[c] * G.Samples[k].Brackish;
				Salt += S.Vw[c] * G.Samples[k].Salt;
			}
			const double Steep = FMath::Clamp(Slope * 7.0 - 0.15, 0.0, 1.0);
			const double Salty = SaltLife > 0.0 && Brackish > 0.0 ? 0.9 * SmoothStep(0.1, 0.5, Brackish) * (1.0 - SmoothStep(0.2, 0.6, Salt)) * FMath::Clamp(SaltLife, 0.0, 1.0) : 0.0;
			return (1.0 - Steep) * FMath::Max(FMath::Clamp(Wet * 1.6 + 0.15, 0.0, 1.0), Salty) * (1.0 - FMath::Clamp(Hn * P.ReliefCm / 350000.0, 0.0, 1.0)) * (1.0 - BeachAt(S));
		}

		/** The slope the material reads at a spot: the vertices' (VertexSlope), across the drawn triangle. */
		double DrawnSlopeAt(const FSpot& S) const { return S.Vw[0] * VertexSlope(S.Vk[0]) + S.Vw[1] * VertexSlope(S.Vk[1]) + S.Vw[2] * VertexSlope(S.Vk[2]); }

		/** The beach's share at a spot (BeachShare), from the vertex attributes the material reads (height, slope, rock and
		 *  how sheltered the shore is), interpolated across the drawn triangle as the pixel sees them. */
		double BeachAt(const FSpot& S) const
		{
			double H = 0.0, Rock = 0.0, Sheltered = 0.0;
			for (int32 c = 0; c < 3; ++c)
			{
				const FPlanetTerrainSample& V = G.Samples[S.Vk[c]];
				H += S.Vw[c] * V.HeightCm;
				Rock += S.Vw[c] * V.Rock;
				Sheltered += S.Vw[c] * V.Sheltered;
			}
			if (H <= 0.0 || H >= 80.0) { return 0.0; }
			return BeachShare(H, DrawnSlopeAt(S), Rock, Sheltered);
		}
	};

	/** A frame for a piece standing on the ground: its up between the vertical and the ground's normal, tipped a few
	 *  degrees and turned. */
	inline FQuat StandingFrame(const FSpot& Sp, double ToGround, double TiltDeg, FDraw& D)
	{
		FVector Z = (Sp.Up * (1.0 - ToGround) + Sp.Nt * ToGround).GetSafeNormal();
		{
			const FVector Ref = FMath::Abs(Z.Z) < 0.9 ? FVector::ZAxisVector : FVector::XAxisVector;
			const FVector Ta = FVector::CrossProduct(Ref, Z).GetSafeNormal();
			const FVector Tb = FVector::CrossProduct(Z, Ta);
			const double TiltAng = FMath::DegreesToRadians(TiltDeg * D.Next());
			const double TiltDir = UE_DOUBLE_TWO_PI * D.Next();
			Z = (Z * FMath::Cos(TiltAng) + (Ta * FMath::Cos(TiltDir) + Tb * FMath::Sin(TiltDir)) * FMath::Sin(TiltAng)).GetSafeNormal();
		}
		const FVector Ref = FMath::Abs(Z.Z) < 0.9 ? FVector::ZAxisVector : FVector::XAxisVector;
		const FVector Ta = FVector::CrossProduct(Ref, Z).GetSafeNormal();
		const FVector Tb = FVector::CrossProduct(Z, Ta);
		const double Yaw = UE_DOUBLE_TWO_PI * D.Next();
		return FRotationMatrix::MakeFromZX(Z, Ta * FMath::Cos(Yaw) + Tb * FMath::Sin(Yaw)).ToQuat();
	}

	/** The climate a plant grows in, from the world's snowline (SlonkTerrain::SnowlineCm), so the treeline is a
	 *  height for the latitude, as on an Earth, not a fraction of the world's relief. */
	struct FClimate
	{
		/** The height over the snowline there: 0 at the sea, 1 at the snowline. The treeline is about 0.75 of it. */
		double Alpine = 0.0;
		/** How cold it is for what grows, 0 in a warm lowland: the snowline's drop toward the poles, and the height. */
		double Cold = 0.0;
		/** On a tidally locked world (FPlanetTerrainParams::Climate Locked): the air's temperature there as a share of the
		 *  solvent's liquid range (SlonkTerrain::TemperatureN), which bakes the forest out past three quarters of it
		 *  and the grass past 0.95, and leaves a tundra under the trees' cold limit. A spinning world's plants read no
		 *  temperature of their own: they follow its snowline, which its warmth moves, and the ground's wet and ice,
		 *  which its heat dries and its cold freezes in the field (a warm desert's equator dries further), so a faintly
		 *  strange world grows nearly what its strangeness-0 twin does. */
		bool bClimate = false;
		double Heat = 0.0;
	};
	inline FClimate ClimateAt(const FPlanetTerrainParams& P, const FSpot& Sp)
	{
		FClimate C;
		// A world with no snow still has a treeline: as if its snowline stood at its relief. (Given, not set on a copy of
		// the params: every spot would copy the land model's shared pointer.)
		const double EquatorCm = P.SnowlineCm > 0.0 ? P.SnowlineCm : FMath::Max(P.ReliefCm, 1.0);
		const double Line = SlonkTerrain::SnowlineCm(P, Sp.Up, EquatorCm);
		C.Alpine = FMath::Clamp(FMath::Max(Sp.HeightCm, 0.0) / FMath::Max(Line, 1.0), 0.0, 1.5);
		C.Cold = FMath::Clamp(1.0 - Line / EquatorCm + 0.5 * C.Alpine, 0.0, 1.5);
		if (P.Climate == EClimateModel::Locked)
		{
			C.bClimate = true;
			C.Heat = SlonkTerrain::TemperatureN(P, Sp.Up, Sp.HeightCm);
		}
		return C;
	}

	/** How much of the ground woods stand on, 0..1, before what the ground itself allows (TreeDensity): in patches of every size
	 *  from some nine kilometres down to two hundred metres, wider and closer the wetter the country, so that wet land is wood
	 *  with clearings and dry land open with woods in it; and by how it lies: down in the hollows and the valleys, where the
	 *  water gathers, and off the ribs and the ridges. (By one noise of 1.2 km alone it was the same blots, of one size, over
	 *  hill and valley and from one end of the world to the other.) A patch comes in as the points it is read
	 *  between come to lie closer than half its width, whole at an eighth of it, evenly by the doubling (so half of it at a level of chunks, on a world of any size) (none at all, on the widest chunks): read finer, a
	 *  far country was speckled with them, and come in at once they began along a line, where one level of chunks meets the
	 *  next. What is left out blurs the edges by as much as it moved them, so woods seen from far off are the same woods, out
	 *  of focus. */
	inline double ForestAt(const FPlanetTerrainParams& P, const FSpot& Sp)
	{
		constexpr double WidestCm = 9.0e5, Finer = 2.1, Gain = 0.62;
		constexpr int32 Most = 6;
		const FVector At = Sp.Up * (P.RadiusCm / WidestCm) + P.Seed * 3.7;
		double Patches = 0.0, Soft = 0.09;
		if (Sp.CellCm * 8.0 * FMath::Pow(Finer, Most - 1.0) <= WidestCm) { Patches = SlonkTerrain::Fbm(At, Most, Finer, Gain); }
		else
		{
			// (As Fbm sums them, an octave at a time, each with the share it has of all of them. The edge's blur goes by the spread
			// of what is left out: 0.31 an octave of the noise, times the 0.8 it counts for below, over the 0.45 of its half-width
			// that a smooth step's own spread is.)
			double All = 0.0, Left = 0.0, Amp = 1.0, Wide = WidestCm;
			FVector Q = At;
			for (int32 i = 0; i < Most; ++i)
			{
				const double In = FMath::Clamp(0.5 * FMath::Log2(Wide / (2.0 * Sp.CellCm)), 0.0, 1.0);
				if (In > 0.0) { Patches += In * Amp * SlonkTerrain::Fbm(Q, 1, Finer, Gain); }
				All += Amp; Left += Amp * Amp * (1.0 - In * In);
				Q = Q * Finer + FVector(17.31, 9.17, 23.71);
				Amp *= Gain; Wide /= Finer;
			}
			Patches /= All;
			Soft = FMath::Sqrt(Soft * Soft + 0.31 * Left / (All * All));
		}
		return SmoothStep(-Soft, Soft, 0.8 * Patches + 0.35 * Sp.Lie + 0.22 * (FMath::Clamp(Sp.Wet, 0.0, 1.0) - 0.66));
	}

	/** How warm a spot is for what grows by the sea in the tropics, 0..1: whole where the snowline stands within a tenth of
	 *  its height at the equator (to some 22 degrees of latitude at the sea on an Earth), none past a fifth (some 31). */
	inline double TropicOf(const FClimate& Clim) { return 1.0 - SmoothStep(0.1, 0.2, Clim.Cold); }
	/** How far the mangroves' climate lets them grow: the tropics, and within the trees' own limits of heat and cold on a
	 *  world with a climate of its own. */
	inline double MangroveClimate(const FClimate& Clim)
	{
		return TropicOf(Clim) * (Clim.bClimate ? (1.0 - SmoothStep(0.45, 0.75, Clim.Heat)) * SmoothStep(0.0, 0.06, Clim.Heat) : 1.0);
	}

	/** How likely a mangrove is to stand in a tree's lattice cell at a spot, before the world's life and the density setting:
	 *  thick on the marsh's ground where its water is salt (an estuary's low flats, a delta's front) in the tropics; none on
	 *  a steep bank or a beach's sand, or past the trees' own limits of heat and cold on a world with a climate of its own. */
	inline double MangroveDensity(const FSpot& Sp, const FClimate& Clim)
	{
		if (Sp.Brackish <= 0.0 || Sp.Marsh <= 0.0) { return 0.0; }
		return FMath::Clamp(Sp.Marsh, 0.0, 1.0) * SmoothStep(0.05, 0.3, Sp.Brackish) * MangroveClimate(Clim) * 0.85 * (1.0 - SmoothStep(0.25, 0.55, Sp.Slope))
			* (1.0 - FMath::Clamp(Sp.Beach, 0.0, 1.0)) * (1.0 - SmoothStep(0.2, 0.6, Sp.Ice)) * Sp.Grows();
	}

	/** How likely a tree is to stand in its lattice cell at a spot, before the world's life and the density setting:
	 *  the forest's stands where it is wet and not steep or rocky, a line of trees along a canyon's river whatever
	 *  the forest does, none above the treeline or through lying snow. By the land model's water, the stands thin by half
	 *  across a floodplain or a lake's shore away from the banks, to meadow, and woods stand in the band along a river's
	 *  banks whatever the stands or the rain (its water feeds them), behind its reeds; salt water or ground keeps the
	 *  woods back but in the tropics' marsh, where the mangroves stand (MangroveDensity), and none on a beach's
	 *  sand. The trees placed and the ground's cover (SlonkScatter::TreeCover) both read it. */
	inline double TreeDensity(const FSpot& Sp, const FClimate& Clim, double Forest)
	{
		const double SnowLying = SmoothStep(0.2, 0.6, Sp.Ice);
		// (Up a hillside to some 30 degrees thickly and none past 43, as woods climb where there is soil: the rock leaves them out.)
		double Stands = Forest * SmoothStep(0.3, 0.65, Sp.Wet) * (1.0 - SmoothStep(0.5, 0.95, Sp.Slope)) * (1.0 - 0.7 * Sp.Rocky) * 0.8;
		if (Sp.Held > 0.0 || Sp.Bank > 0.0)
		{
			const double Bank = FMath::Clamp(Sp.Bank, 0.0, 1.0);
			Stands *= 1.0 - 0.5 * FMath::Clamp(Sp.Held, 0.0, 1.0) * (1.0 - Bank);
			Stands = FMath::Max(Stands, Bank * 0.7 * (1.0 - SmoothStep(0.5, 0.9, Sp.Slope)) * (1.0 - 0.7 * Sp.Rocky));
		}
		// Salt water or ground keeps the woods back from it, but in the tropics' marsh, where the mangroves stand.
		if (Sp.Brackish > 0.0) { Stands *= 1.0 - 0.8 * FMath::Clamp(Sp.Brackish, 0.0, 1.0) * (1.0 - TropicOf(Clim) * FMath::Clamp(Sp.Marsh, 0.0, 1.0)); }
		// (None in the reeds: the woods, the stands and a gorge's line of trees alike stand behind them.)
		double D = (Stands + Sp.Gorge * Sp.Wet * 0.35)
			* (1.0 - SmoothStep(0.65, 0.9, Clim.Alpine)) * (1.0 - SnowLying) * Sp.Grows() * (1.0 - FMath::Clamp(Sp.Marsh, 0.0, 1.0));
		// None on a beach's sand.
		if (Sp.Beach > 0.0) { D *= 1.0 - FMath::Clamp(Sp.Beach, 0.0, 1.0); }
		// A climate of its own: no tree where the air runs past three quarters of the liquid range, and none in the tundra
		// just above freezing, where only the grass holds on.
		if (Clim.bClimate) { D = D * (1.0 - SmoothStep(0.45, 0.75, Clim.Heat)) * SmoothStep(0.0, 0.06, Clim.Heat); }
		// And the mangroves, a tree of their own (MangroveDensity), where they stand.
		return Sp.Brackish > 0.0 ? FMath::Max(D, MangroveDensity(Sp, Clim)) : D;
	}

	/** How likely a clump of reeds is to stand in its lattice cell at a spot, before the world's life and the density
	 *  setting: where the land model's water gives them ground (Marsh: a gentle river's edge, a fresh lake's low shore, a
	 *  delta's low plain, an estuary's low flats), thick; where its water is salt they are the salt marsh's (shorter,
	 *  greyer: the scatter's), and in the tropics give way there to the mangroves; none on a steep bank or a beach's sand,
	 *  through lying snow, toward the treeline, or past the grass's own limits of heat and cold on a world with a climate of
	 *  its own. */
	inline double ReedDensity(const FSpot& Sp, const FClimate& Clim)
	{
		if (Sp.Marsh <= 0.0) { return 0.0; }
		double D = FMath::Clamp(Sp.Marsh, 0.0, 1.0) * 0.85 * (1.0 - SmoothStep(0.25, 0.55, Sp.Slope)) * (1.0 - SmoothStep(0.2, 0.6, Sp.Ice))
			* (1.0 - SmoothStep(0.6, 0.85, Clim.Alpine)) * Sp.Grows() * (1.0 - FMath::Clamp(Sp.Beach, 0.0, 1.0));
		// (Giving way to the mangroves only as far as they can grow there: on a world too hot for them the reeds stay.)
		if (Sp.Brackish > 0.0) { D *= 1.0 - SmoothStep(0.05, 0.3, Sp.Brackish) * MangroveClimate(Clim); }
		return Clim.bClimate ? D * (1.0 - SmoothStep(0.7, 0.95, Clim.Heat)) * SmoothStep(0.0, 0.06, Clim.Heat) : D;
	}

	/** How likely a strange world's giant is to stand in its lattice cell at a spot, before the world's life and the
	 *  density setting: in loose groves some kilometres across, on the wet, level ground the forests take and out over
	 *  the meadows; none on rock to speak of, above the treeline or through lying snow, nor past the trees' own limits of
	 *  heat and cold on a world with a climate of its own. */
	inline double GiantDensity(const FPlanetTerrainParams& P, const FSpot& Sp, const FClimate& Clim)
	{
		const double Groves = SmoothStep(0.05, 0.45, SlonkTerrain::Fbm(Sp.Up * (P.RadiusCm / 900000.0) + P.Seed * 5.3 + FVector(2.0, 7.0, 4.0), 2));
		const double SnowLying = SmoothStep(0.2, 0.6, Sp.Ice);
		const double D = Groves * SmoothStep(0.2, 0.5, Sp.Wet) * Sp.Flat * (1.0 - 0.8 * Sp.Rocky) * (1.0 - SnowLying) * (1.0 - SmoothStep(0.6, 0.85, Clim.Alpine)) * 0.45 * Sp.Grows()
			* (1.0 - FMath::Clamp(Sp.Beach, 0.0, 1.0));
		return Clim.bClimate ? D * (1.0 - SmoothStep(0.45, 0.75, Clim.Heat)) * SmoothStep(0.0, 0.06, Clim.Heat) : D;
	}

	/** How parched a plant is, 0 lush to 1 dry: the per-instance dryness the foliage material yellows it by. */
	inline double DrynessAt(const FSpot& Sp) { return FMath::Clamp(1.0 - Sp.Wet * 1.3, 0.0, 1.0); }

	/** The colour of the living ground where a plant stands: the material's wet colour, browned toward its dry one. */
	inline FLinearColor FoliageAt(const FScatterPalette& Pal, double Dry, double Vary)
	{
		return FMath::Lerp(Pal.Land, Pal.Land2, (float)(Dry * 0.55)) * (float)Vary;
	}
}
