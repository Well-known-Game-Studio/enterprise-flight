// (Any change in this file that moves a world's land must raise SlonkTerrain::FieldVersion in PlanetTerrain.h: the worn land
// models kept on the disk are made for the field as it is.)

#include "PlanetTerrain.h"
#include "AlpineTerrain.h"
#include "WorldGenome.h"
#include "IcePlumes.h"
#include "LandModel.h"
#include "SurfaceGeology.h"
#include "LandDetail.h"
#include "HAL/IConsoleManager.h"

namespace
{
	// ---- lattice gradient noise in doubles ----
	// Float noise breaks down long before the metre scale on a 6,000 km sphere (a unit direction times a frequency
	// of a million has ulps of a tenth), so the lattice is addressed with 64-bit integers and the fractions are
	// doubles. The hash is a plain integer mix; it only has to be uncorrelated, not fast to invert.
	FORCEINLINE uint64 Mix(uint64 X)
	{
		X ^= X >> 33; X *= 0xff51afd7ed558ccdULL; X ^= X >> 33; X *= 0xc4ceb9fe1a85ec53ULL; X ^= X >> 33;
		return X;
	}
	FORCEINLINE uint32 Hash3(int64 X, int64 Y, int64 Z)
	{
		return (uint32)Mix((uint64)X * 0x9E3779B97F4A7C15ULL ^ Mix((uint64)Y * 0xC2B2AE3D27D4EB4FULL ^ Mix((uint64)Z * 0x165667B19E3779F9ULL)));
	}
	FORCEINLINE double Grad(uint32 H, double X, double Y, double Z)
	{
		// Perlin's twelve edge gradients, picked by the low bits.
		switch (H & 15)
		{
		case 0: case 12: return X + Y;
		case 1: case 13: return -X + Y;
		case 2: return X - Y;
		case 3: return -X - Y;
		case 4: return X + Z;
		case 5: return -X + Z;
		case 6: return X - Z;
		case 7: return -X - Z;
		case 8: return Y + Z;
		case 9: case 14: return -Y + Z;
		case 10: return Y - Z;
		default: return -Y - Z;
		}
	}
	FORCEINLINE double Fade(double T) { return T * T * T * (T * (T * 6.0 - 15.0) + 10.0); }

	double Perlin(double X, double Y, double Z)
	{
		const double FX = FMath::Floor(X), FY = FMath::Floor(Y), FZ = FMath::Floor(Z);
		const int64 IX = (int64)FX, IY = (int64)FY, IZ = (int64)FZ;
		const double x = X - FX, y = Y - FY, z = Z - FZ;
		const double u = Fade(x), v = Fade(y), w = Fade(z);
		const double A = Grad(Hash3(IX, IY, IZ), x, y, z), B = Grad(Hash3(IX + 1, IY, IZ), x - 1, y, z);
		const double C = Grad(Hash3(IX, IY + 1, IZ), x, y - 1, z), D = Grad(Hash3(IX + 1, IY + 1, IZ), x - 1, y - 1, z);
		const double E = Grad(Hash3(IX, IY, IZ + 1), x, y, z - 1), F = Grad(Hash3(IX + 1, IY, IZ + 1), x - 1, y, z - 1);
		const double G = Grad(Hash3(IX, IY + 1, IZ + 1), x, y - 1, z - 1), H = Grad(Hash3(IX + 1, IY + 1, IZ + 1), x - 1, y - 1, z - 1);
		const double L0 = FMath::Lerp(FMath::Lerp(A, B, u), FMath::Lerp(C, D, u), v);
		const double L1 = FMath::Lerp(FMath::Lerp(E, F, u), FMath::Lerp(G, H, u), v);
		// Scaled so the output fills about -1..1.
		return FMath::Lerp(L0, L1, w) * 1.15;
	}
	FORCEINLINE double Perlin(const FVector& P) { return Perlin(P.X, P.Y, P.Z); }

	/** The gradient Grad() takes the dot product with. */
	FORCEINLINE FVector GradVec(uint32 H)
	{
		switch (H & 15)
		{
		case 0: case 12: return FVector(1.0, 1.0, 0.0);
		case 1: case 13: return FVector(-1.0, 1.0, 0.0);
		case 2: return FVector(1.0, -1.0, 0.0);
		case 3: return FVector(-1.0, -1.0, 0.0);
		case 4: return FVector(1.0, 0.0, 1.0);
		case 5: return FVector(-1.0, 0.0, 1.0);
		case 6: return FVector(1.0, 0.0, -1.0);
		case 7: return FVector(-1.0, 0.0, -1.0);
		case 8: return FVector(0.0, 1.0, 1.0);
		case 9: case 14: return FVector(0.0, -1.0, 1.0);
		case 10: return FVector(0.0, 1.0, -1.0);
		default: return FVector(0.0, -1.0, -1.0);
		}
	}
	FORCEINLINE double FadeD(double T) { return 30.0 * T * T * (T * (T - 2.0) + 1.0); }

	/** Perlin() with its analytic gradient (the same field: the corner gradients interpolated, plus the fade's slope
	 *  across each axis's corner differences), for the erosion the mountains take from their own slope. */
	double PerlinD(const FVector& Pt, FVector& OutGrad)
	{
		const double FX = FMath::Floor(Pt.X), FY = FMath::Floor(Pt.Y), FZ = FMath::Floor(Pt.Z);
		const int64 IX = (int64)FX, IY = (int64)FY, IZ = (int64)FZ;
		const double x = Pt.X - FX, y = Pt.Y - FY, z = Pt.Z - FZ;
		const double u = Fade(x), v = Fade(y), w = Fade(z);
		const double du = FadeD(x), dv = FadeD(y), dw = FadeD(z);
		const FVector ga = GradVec(Hash3(IX, IY, IZ)), gb = GradVec(Hash3(IX + 1, IY, IZ));
		const FVector gc = GradVec(Hash3(IX, IY + 1, IZ)), gd = GradVec(Hash3(IX + 1, IY + 1, IZ));
		const FVector ge = GradVec(Hash3(IX, IY, IZ + 1)), gf = GradVec(Hash3(IX + 1, IY, IZ + 1));
		const FVector gg = GradVec(Hash3(IX, IY + 1, IZ + 1)), gh = GradVec(Hash3(IX + 1, IY + 1, IZ + 1));
		const double A = FVector::DotProduct(ga, FVector(x, y, z)), B = FVector::DotProduct(gb, FVector(x - 1.0, y, z));
		const double C = FVector::DotProduct(gc, FVector(x, y - 1.0, z)), D = FVector::DotProduct(gd, FVector(x - 1.0, y - 1.0, z));
		const double E = FVector::DotProduct(ge, FVector(x, y, z - 1.0)), F = FVector::DotProduct(gf, FVector(x - 1.0, y, z - 1.0));
		const double G = FVector::DotProduct(gg, FVector(x, y - 1.0, z - 1.0)), H = FVector::DotProduct(gh, FVector(x - 1.0, y - 1.0, z - 1.0));
		const double k1 = B - A, k2 = C - A, k3 = E - A, k4 = A - B - C + D, k5 = A - C - E + G, k6 = A - B - E + F, k7 = -A + B + C - D + E - F - G + H;
		const double N = A + k1 * u + k2 * v + k3 * w + k4 * u * v + k5 * v * w + k6 * w * u + k7 * u * v * w;
		FVector Gr = ga + (gb - ga) * u + (gc - ga) * v + (ge - ga) * w + (ga - gb - gc + gd) * (u * v) + (ga - gc - ge + gg) * (v * w)
			+ (ga - gb - ge + gf) * (w * u) + (gb + gc + ge + gh - ga - gd - gf - gg) * (u * v * w);
		Gr.X += du * (k1 + k4 * v + k6 * w + k7 * v * w);
		Gr.Y += dv * (k2 + k4 * u + k5 * w + k7 * u * w);
		Gr.Z += dw * (k3 + k5 * v + k6 * u + k7 * u * v);
		OutGrad = Gr * 1.15;
		return N * 1.15;
	}

	/** Fractal sum; Octaves already limited by the caller. Output roughly -1..1. */
	double FbmN(const FVector& P, int32 Octaves, double Lacunarity, double Gain)
	{
		double Sum = 0.0, Amp = 1.0, Norm = 0.0;
		FVector Q = P;
		for (int32 i = 0; i < Octaves; ++i)
		{
			Sum += Amp * Perlin(Q);
			Norm += Amp;
			Amp *= Gain;
			Q *= Lacunarity;
			// Decorrelate the octaves so the lattice lines never line up.
			Q += FVector(17.31, 9.17, 23.71);
		}
		return Norm > 0.0 ? Sum / Norm : 0.0;
	}

	/** FbmN() with its gradient in P's units, for distances to its level sets: the value is the same field. */
	double FbmND(const FVector& P, int32 Octaves, double Lacunarity, double Gain, FVector& OutGrad)
	{
		double Sum = 0.0, Amp = 1.0, Norm = 0.0, Freq = 1.0;
		FVector Q = P, Gr(0.0, 0.0, 0.0);
		for (int32 i = 0; i < Octaves; ++i)
		{
			FVector G;
			Sum += Amp * PerlinD(Q, G);
			Gr += G * (Amp * Freq);
			Norm += Amp;
			Amp *= Gain;
			Freq *= Lacunarity;
			Q *= Lacunarity;
			Q += FVector(17.31, 9.17, 23.71);
		}
		OutGrad = Norm > 0.0 ? Gr / Norm : FVector(0.0, 0.0, 0.0);
		return Norm > 0.0 ? Sum / Norm : 0.0;
	}

	/** Noise for ridges: Perlin is zero at every lattice point, so ridges folded from |Perlin| run along the lattice
	 *  diagonals. Adding a second Perlin at an incommensurate scale frees the zero set. Output about -1..1. */
	FORCEINLINE double RidgeBase(const FVector& Q)
	{
		return (Perlin(Q) + 0.6 * Perlin(FVector(Q.Y * 0.613 + 3.17, Q.Z * 0.587 - 7.9, Q.X * 0.641 + 1.3))) / 1.25;
	}

	/** Musgrave ridged multifractal, 0..1 with sharp ridges at 1. */
	double Ridged(const FVector& P, int32 Octaves, double Lacunarity = 2.1, double Gain = 0.5, double Sharp = 1.0)
	{
		double Sum = 0.0, Amp = 0.5, Weight = 1.0, Norm = 0.0;
		FVector Q = P;
		for (int32 i = 0; i < Octaves; ++i)
		{
			double S = 1.0 - FMath::Abs(RidgeBase(Q));
			S = FMath::Pow(FMath::Max(S, 0.0), 1.0 + Sharp);
			S *= Weight;
			Weight = FMath::Clamp(S * 2.0, 0.0, 1.0);
			Sum += S * Amp;
			Norm += Amp;
			Amp *= Gain;
			Q *= Lacunarity;
			Q += FVector(5.13, 31.7, 11.9);
		}
		return Norm > 0.0 ? FMath::Clamp(Sum / Norm, 0.0, 1.0) : 0.0;
	}

	/** How strongly the ranges' slope damps their finer ridges (ErodedRidged()): halved where the coarser ground
	 *  climbs at 1/sqrt(2.56), about 32 degrees, as the slope is estimated (it runs low by about a third: it leaves
	 *  out how the weights and the domain warp steepen it). Weaker left the flanks as rough as the crests; stronger
	 *  smooths the ranges into domes. */
	constexpr double MountainErode = 2.56;

	/** The average share of its amplitude a ridged octave adds after the first, (1 - |n|)^(1 + Sharp) under the
	 *  weight the octave before it leaves: what ErodedRidged() counts for the octaves a coarse level of detail leaves
	 *  out. Found by matching the coarse levels to the fine over the ranges of worlds of 600, 3,390 and 6,371 km:
	 *  at 0.6 the 20 km and 2 km levels stand within a tenth of a percent of the relief of the 200 m one, where
	 *  counting only the evaluated octaves left them 1 to 7% above it. */
	constexpr double MeanRidgeShare = 0.6;

	/** RidgeBase() with its gradient. */
	FORCEINLINE double RidgeBaseD(const FVector& Q, FVector& OutGrad)
	{
		FVector G1, G2;
		const double N1 = PerlinD(Q, G1);
		const double N2 = PerlinD(FVector(Q.Y * 0.613 + 3.17, Q.Z * 0.587 - 7.9, Q.X * 0.641 + 1.3), G2);
		// The second field's axes are the first's permuted and scaled: its gradient comes back through the same map.
		OutGrad = (G1 + FVector(G2.Z * 0.641, G2.X * 0.613, G2.Y * 0.587) * 0.6) / 1.25;
		return (N1 + 0.6 * N2) / 1.25;
	}

	/**
	 * A ridged multifractal that erodes. Each octave is damped by the slope the coarser octaves have already built
	 * across the ground, so the finer ridges fade on the steep flanks and gather on the crests and the gentler
	 * ground: sharp crest lines, smooth spurs running down from them, open valleys between, as frost and water leave a
	 * real range, where plain ridged noise is equally rough everywhere (after Quilez's eroded fbm). The slope is a sum
	 * of each octave's squared slope rather than of the gradients themselves: a ridge's gradient flips across its
	 * crest, and a summed vector would carry that jump into the damping as a crease line. Up is the radial direction,
	 * so only the slope across the ground counts. SlopeScale turns a slope in the noise's own units into rise over
	 * run on the ground (the height of the output's 1 over the length of the first octave's unit), so Erode means the
	 * same steepness on every world: an octave is halved where the ground under it climbs at 1/sqrt(Erode).
	 * Octaves is what this level of detail evaluates, MaxOctaves the whole stack: the octaves left out still count,
	 * at what one adds on average (MeanRidgeShare of its amplitude, under the weight carried down and the damping of
	 * a slope that goes on growing at the rate the evaluated octaves built it), so a coarse level stands where the
	 * fine ones average. Counting only the evaluated octaves' amplitudes, it stood higher: the fine octaves, damped
	 * on the flanks, add less than their share. 0..1, ridges at 1; Erode 0 is Ridged() over the whole stack.
	 */
	double ErodedRidged(const FVector& P, const FVector& Up, int32 Octaves, int32 MaxOctaves, double Lacunarity, double Gain, double Sharp, double SlopeScale, double Erode,
		double Widen = 1.0, int32 WideOctaves = 0)
	{
		// The amplitudes' sum over the whole stack: the output's scale whatever this level of detail evaluates. (Kept from
		// the last call on this thread with the same stack: worked out afresh, its fourteen powers were a good share of a
		// range's sample, which reads this five times.)
		static thread_local double LastGain = -1.0, LastNorm = 0.0;
		static thread_local int32 LastMax = -1;
		if (Gain != LastGain || MaxOctaves != LastMax)
		{
			LastNorm = 0.0;
			for (int32 i = 0; i < MaxOctaves; ++i) { LastNorm += 0.5 * FMath::Pow(Gain, (double)i); }
			LastGain = Gain; LastMax = MaxOctaves;
		}
		const double Norm = LastNorm;
		if (Norm <= 0.0) { return 0.0; }
		// The octaves left out, at what they add on average, from where the evaluated ones leave the sums.
		auto Finish = [&](double Sum, double Weight, double SlopeSq, double Amp, int32 Evaluated)
		{
			const double SlopeSqPer = Evaluated > 0 ? SlopeSq / Evaluated : 0.0;
			for (int32 i = Evaluated; i < MaxOctaves; ++i)
			{
				const double S = MeanRidgeShare * Weight;
				Sum += S * Amp / (1.0 + Erode * SlopeSq);
				SlopeSq += SlopeSqPer;
				Weight = FMath::Clamp(S * 2.0, 0.0, 1.0);
				Amp *= Gain;
			}
			return FMath::Clamp(Sum / Norm, 0.0, 1.0);
		};
		double Sum = 0.0, Amp = 0.5, Weight = 1.0, Freq = 1.0, SlopeSq = 0.0;
		FVector Q = P;
		const int32 Evaluated = FMath::Clamp(Octaves, 0, MaxOctaves);
		for (int32 i = 0; i < Evaluated; ++i)
		{
			FVector G;
			// (The coarsest so many Widen times wider: FMountainTune::Widen.)
			const bool bWide = i < WideOctaves && Widen != 1.0;
			const double N = RidgeBaseD(bWide ? Q / Widen : Q, G);
			if (bWide) { G /= Widen; }
			const double S0 = FMath::Max(1.0 - FMath::Abs(N), 0.0);
			const double SP = FMath::Pow(S0, Sharp);
			const double S = S0 * SP * Weight;
			Sum += S * Amp / (1.0 + Erode * SlopeSq);
			// This octave's slope on the ground, d/dQ (1 - |n|)^(1 + Sharp) as weighted and as it reaches the output
			// (over the amplitudes' sum), for the octaves after it.
			FVector D = G * ((1.0 + Sharp) * SP * Weight * Amp * Freq / Norm * SlopeScale);
			D -= Up * FVector::DotProduct(D, Up);
			SlopeSq += D.SizeSquared();
			Weight = FMath::Clamp(S * 2.0, 0.0, 1.0);
			Amp *= Gain;
			Freq *= Lacunarity;
			Q *= Lacunarity;
			Q += FVector(5.13, 31.7, 11.9);
		}
		return Finish(Sum, Weight, SlopeSq, Amp, Evaluated);
	}

	FORCEINLINE double SmoothStep(double Lo, double Hi, double V)
	{
		const double T = FMath::Clamp((V - Lo) / (Hi - Lo), 0.0, 1.0);
		return T * T * (3.0 - 2.0 * T);
	}

	// Dry sandstone weathers into isolated towers. Fade into the existing
	// continuous beds on wetter worlds, where slope also controls habitat.
	FORCEINLINE double DryRock(const FPlanetTerrainParams& P)
	{
		return 1. - SmoothStep(0.12, 0.42, P.Moisture);
	}

	/** Octaves whose wavelength stays above MinWavelength, given the wavelength of the first one. */
	/** One octave of the erosion filter (after Rune Skovbo Johansen's "Fast and Gorgeous Erosion Filter", written from its
	 *  description): about the sixteen jittered points nearest (in units of the octave's wavelength), stripes one
	 *  wavelength apart running the way Down (unit), each patch's phase set by its point, weighted by a soft kernel about
	 *  it; the weighted cosine (the gullies at -1, the ridges between at +1) and sine, normalised so they keep their
	 *  strength where patches out of step would cancel (their length doubled, to at most one). */
	void GullyOctave(const FVector2D& Pt, const FVector2D& Down, int64 Seed, double& OutCos, double& OutSin)
	{
		const FVector2D Across(-Down.Y, Down.X);
		const int64 Ix = FMath::FloorToInt64(Pt.X), Iy = FMath::FloorToInt64(Pt.Y);
		double Cw = 0.0, Sw = 0.0, Wt = 0.0;
		for (int32 j = -1; j <= 2; ++j)
		{
			for (int32 i = -1; i <= 2; ++i)
			{
				const uint32 H = Hash3(Ix + i, Iy + j, Seed);
				const FVector2D Fp((double)(Ix + i) + 0.25 + 0.5 * ((H & 0xFFFF) / 65535.0), (double)(Iy + j) + 0.25 + 0.5 * ((H >> 16) / 65535.0));
				const FVector2D Dp = Pt - Fp;
				const double W = FMath::Exp(-2.0 * Dp.SizeSquared());
				const double T = 2.0 * UE_DOUBLE_PI * FVector2D::DotProduct(Dp, Across);
				Cw += W * FMath::Cos(T); Sw += W * FMath::Sin(T); Wt += W;
			}
		}
		const double C = Cw / FMath::Max(Wt, 1.0e-12), S = Sw / FMath::Max(Wt, 1.0e-12);
		const double L = FMath::Sqrt(C * C + S * S);
		const double K = L > 1.0e-9 ? FMath::Min(2.0 * L, 1.0) / L : 0.0;
		OutCos = C * K; OutSin = S * K;
	}

	/** GullyOctave() laid in space rather than on a plane, so it runs on over the sphere without a seam: about the points
	 *  jittered in the 27 cells nearest (in units of the octave's wavelength; each kept to the middle half of its cell),
	 *  stripes one wavelength apart running the way Down (unit, across the ground), each patch's phase set by its point,
	 *  weighted by a kernel that is 0 past 1.25 (so a point leaves the sum smoothly before its cell leaves the 27); the
	 *  weighted cosine (the gullies at -1, the ridges between at +1) and sine, normalised as GullyOctave's but smoothly
	 *  (over the larger of their length and a half, eased: the hard larger of the two left a crease where they cross), and
	 *  fading out where the points about it give out (over their weight and a twentieth: over their weight alone, the last
	 *  point to leave held the stripes at their full depth until it was gone). */
	void GullyOctave3(const FVector& Pt, const FVector& Across, int64 Seed, double& OutCos, double& OutSin)
	{
		const int64 Ix = FMath::FloorToInt64(Pt.X), Iy = FMath::FloorToInt64(Pt.Y), Iz = FMath::FloorToInt64(Pt.Z);
		// (The nearest a cell's point can be along each axis, squared, its point kept to the middle half of its cell: a cell
		// whose point is never within the kernel is passed by before its hash is read.)
		auto Near2 = [](double F, double D0[3])
		{
			const double In = FMath::Max3(0.25 - F, F - 0.75, 0.0);
			D0[0] = FMath::Square(F + 0.25); D0[1] = In * In; D0[2] = FMath::Square(1.25 - F);
		};
		double Nx[3], Ny[3], Nz[3];
		Near2(Pt.X - (double)Ix, Nx); Near2(Pt.Y - (double)Iy, Ny); Near2(Pt.Z - (double)Iz, Nz);
		double Cw = 0.0, Sw = 0.0, Wt = 0.0;
		for (int32 k = -1; k <= 1; ++k)
		{
			for (int32 j = -1; j <= 1; ++j)
			{
				for (int32 i = -1; i <= 1; ++i)
				{
					if (Nx[i + 1] + Ny[j + 1] + Nz[k + 1] > 1.5625 + 1.0e-6) { continue; }
					const uint32 H = Hash3(Ix + i, Iy + j, (Iz + k) * 92821 + Seed);
					const uint32 H2 = H * 2654435761u + 0x9E3779B9u;
					const FVector Fp((double)(Ix + i) + 0.25 + 0.5 * ((H & 0xFFFF) / 65535.0), (double)(Iy + j) + 0.25 + 0.5 * ((H >> 16) / 65535.0),
						(double)(Iz + k) + 0.25 + 0.5 * (((H2 >> 8) & 0xFFFF) / 65535.0));
					const FVector Dp = Pt - Fp;
					const double Q = 1.0 - Dp.SizeSquared() / 1.5625;
					if (Q <= 0.0) { continue; }
					const double W = Q * Q * Q;
					const double T = 2.0 * UE_DOUBLE_PI * FVector::DotProduct(Dp, Across);
					Cw += W * FMath::Cos(T); Sw += W * FMath::Sin(T); Wt += W;
				}
			}
		}
		const double C = Cw / (Wt + 0.05), S = Sw / (Wt + 0.05);
		const double L = FMath::Sqrt(C * C + S * S);
		const double K = 2.0 / (L + 0.5 + FMath::Sqrt(FMath::Square(L - 0.5) + 0.01));
		OutCos = C * K; OutSin = S * K;
	}

	/** The ranges' erosion filter (FMountainTune), written from Rune Skovbo Johansen's description: Octaves of gullies from
	 *  Lambda0 (cm) down, each half the last's wavelength and Gain of its depth (the first Depth0, cm), each running down
	 *  the slope the land leans by (Lean: its gradient across the ground, cm over cm) and the coarser octaves leave, fading
	 *  where those crest or bottom out and where the ground is level; none finer than the sample asks. At Base (in the
	 *  octaves' cells, as P.Seed * 2.3 is the ranges') with a seed Salt each. The gullies' sum, cm: under 0 in them, over
	 *  between them. */
	double GullyFilter(const FVector& Dir, double R, const FVector& Lean, double Depth0, double Lambda0, int32 Octaves, double MinWavelengthCm,
		const FMountainTune& MTn, const FVector& Base, int64 Salt)
	{
		double Amp = Depth0, Lambda = Lambda0;
		const double Wall0 = Depth0 * 2.0 * UE_DOUBLE_PI / Lambda;
		const double LeanLen = Lean.Size();
		double Mask = SmoothStep(0.0, MTn.Fade * Wall0, LeanLen);
		const FVector Any = FVector::CrossProduct(Dir, FMath::Abs(Dir.Z) < 0.9 ? FVector::ZAxisVector : FVector::XAxisVector).GetSafeNormal();
		FVector Grad = (LeanLen > 1.0e-15 ? Lean / LeanLen : Any) * (MTn.Steer * Wall0);
		double Sum = 0.0;
		for (int32 o = 0; o < Octaves; ++o)
		{
			const double Keep = 1.0 - SmoothStep(0.5 * Lambda, Lambda, MinWavelengthCm);
			if (Keep <= 0.0) { break; }
			const double GradLen = Grad.Size();
			const double WallO = Amp * 2.0 * UE_DOUBLE_PI / Lambda;
			const double Weight = Keep * Mask * SmoothStep(0.0, MTn.Settle * WallO, GradLen);
			// (None of it here, nor of any finer: their mask is this one's and less.)
			if (Weight <= 1.0e-6) { break; }
			const FVector Down = -Grad / GradLen;
			const FVector Across = FVector::CrossProduct(Dir, Down);
			double Cg, Sg;
			GullyOctave3(Dir * (R / Lambda) + Base + FVector(1.7 * o, 3.1 * o, 0.9 * o), Across, Salt * (o + 1), Cg, Sg);
			Sum += Amp * Weight * Cg;
			// (The slope it lays, by which way it leans (eased through the crest and the bottom, or the finer would step
			// there), for the finer to run down.)
			Grad -= Across * (Sg / FMath::Sqrt(Sg * Sg + 0.04) * Weight * WallO * MTn.Branch);
			// (Each finer octave fading where this one crests or bottoms out: its depth there eased, as |Cg| has a crease
			// at 0 that the finer octaves' depth would carry as a crease line in the land.)
			Mask = (1.0 - FMath::Pow(1.0 - Mask, 1.5)) * FMath::Max(1.0 - (FMath::Sqrt(Cg * Cg + 0.0025) - 0.05), 0.0);
			Amp *= MTn.Gain; Lambda *= 0.5;
		}
		return Sum;
	}

	/** How far apart a rugged world's own gullies begin (FPlanetTerrainParams::Rugged), cm. */
	constexpr double RuggedFirstCm = 6.0e4;
	/** And each finer set's depth over the last's. */
	constexpr double RuggedGain = 0.45;
	/** Over how much of the land about the slope they run down is read, cm. */
	constexpr double RuggedOverCm = 8.0e4;

	FORCEINLINE int32 OctavesFor(double FirstWavelengthCm, double MinWavelengthCm, int32 MaxOctaves, double Lacunarity = 2.0)
	{
		if (MinWavelengthCm <= 0.0 || FirstWavelengthCm <= MinWavelengthCm)
		{
			return MinWavelengthCm <= 0.0 ? MaxOctaves : 1;
		}
		const int32 N = 1 + (int32)FMath::CeilToDouble(FMath::Loge(FirstWavelengthCm / MinWavelengthCm) / FMath::Loge(Lacunarity));
		return FMath::Clamp(N, 1, MaxOctaves);
	}

	/** Worley-style crater field: the nearest feature point in the 27 cells around P, each with a hashed radius. */
	struct FCraterHit { double Dist = 1e9; double Radius = 0.0; double Depth = 0.0; /** What the gate was held against, 0..1. */ double Gate = 0.0; };
	FCraterHit NearestCrater(const FVector& P, double Gate)
	{
		FCraterHit Best;
		const int64 IX = (int64)FMath::Floor(P.X), IY = (int64)FMath::Floor(P.Y), IZ = (int64)FMath::Floor(P.Z);
		for (int64 dz = -1; dz <= 1; ++dz)
		for (int64 dy = -1; dy <= 1; ++dy)
		for (int64 dx = -1; dx <= 1; ++dx)
		{
			const int64 CX = IX + dx, CY = IY + dy, CZ = IZ + dz;
			const uint32 H = Hash3(CX * 3 + 1, CY * 7 + 2, CZ * 11 + 3);
			// Only some cells hold a crater; the gate thins the field.
			if (((H >> 24) & 255) / 255.0 > Gate) { continue; }
			const FVector Centre((double)CX + ((H & 255) / 255.0), (double)CY + (((H >> 8) & 255) / 255.0), (double)CZ + (((H >> 16) & 255) / 255.0));
			const double D = (P - Centre).Size();
			const double R = 0.18 + 0.27 * (Hash3(CX, CY + 5, CZ) & 255) / 255.0;
			if (D - R < Best.Dist - Best.Radius)
			{
				Best.Dist = D; Best.Radius = R; Best.Depth = 0.6 + 0.4 * ((Hash3(CX + 9, CY, CZ) & 255) / 255.0);
				Best.Gate = ((H >> 24) & 255) / 255.0;
			}
		}
		return Best;
	}
	/** The highlands no water has cut: blunt massifs and swells, their crests rounded off (a ridge's crease eased over
	 *  Round of the noise) and hardly any roughness on them, as what strikes the ground and its slow creep leave them.
	 *  0..1, on the lattice ErodedRidged() is read on, so a world's ranges stand where they stood. */
	double BluntRange(const FVector& P, int32 Octaves)
	{
		constexpr double Round = 0.22, Gain = 0.42;
		double Sum = 0.0, Amp = 1.0, Norm = 0.0;
		FVector Q = P;
		for (int32 i = 0; i < 5; ++i)
		{
			Norm += Amp;
			// (An octave the sample is too coarse for counts at what it adds on the mean.)
			if (i < Octaves)
			{
				const double N = RidgeBase(Q);
				Sum += Amp * FMath::Max(1.0 - (FMath::Sqrt(N * N + Round * Round) - Round) * 1.25, 0.0);
			}
			else { Sum += Amp * 0.72; }
			Amp *= Gain; Q *= 2.1; Q += FVector(5.13, 31.7, 11.9);
		}
		const double T = Sum / Norm;
		return T * T;
	}

	/** One crater's shape at R of its radius out from its middle, cm about the ground it struck: Dcm across, Fresh 0..1
	 *  how little it has been worn since (by what struck after it, and by creep: a worn one is shallow and its rim is
	 *  round), SimpleCm the width past which a world's gravity brings a crater's walls down. A small one is a bowl, a
	 *  fifth as deep as it is wide; a greater one shallower for its width, its floor flat and its walls slumped in
	 *  terraces, with a peak in the middle, and from about eight times SimpleCm a ring of them (Pike 1977's shapes, for
	 *  the Moon). Its rim falls away outside into what it threw out, to nothing at CraterReach. */
	constexpr double CraterReach = 1.9;
	/** The width past which a world's gravity brings a crater's walls down, cm. (Gravity goes about with a world's radius: the Moon's
	 *  craters slump from some 15 km across, a Mars's from 8.) */
	double SimpleCraterCm(double RadiusCm) { return 1.5e6 * 1.737e8 / FMath::Max(RadiusCm, 1.0e7); }
	double CraterShape(double R, double Dcm, double Fresh, double SimpleCm, double DepthBy, double Uneven)
	{
		if (R >= CraterReach) { return 0.0; }
		const double X = Dcm / SimpleCm, Cx = SmoothStep(0.8, 2.0, X);
		// How deep under its rim, how high its rim over the ground, how much of it is floor.
		const double Deep = 0.2 * Dcm * (X <= 1.0 ? 1.0 : FMath::Pow(X, -0.7)) * DepthBy * (0.12 + 0.88 * Fresh);
		const double Rim = 0.04 * Dcm * (X <= 1.0 ? 1.0 : FMath::Pow(X, -0.6)) * DepthBy * (0.25 + 0.75 * Fresh);
		const double Floor = FMath::Lerp(0.08 + 0.25 * (1.0 - Fresh), FMath::Min(0.36 * FMath::Pow(FMath::Max(X, 1.0), 0.25), 0.8), Cx);
		const double T = FMath::Max((R - Floor) / (1.0 - Floor), 0.0);
		// The wall: as a bowl's; slumped, steep under the rim and in steps below it.
		double Wall = FMath::Pow(T, 1.8);
		if (Cx > 0.0 && T < 1.0) { Wall += Cx * (0.3 + 0.7 * Fresh) * 0.05 * FMath::Sin(T * 9.0 + 7.0 * Uneven) * SmoothStep(-0.35, 0.25, Uneven) * SmoothStep(0.05, 0.4, T) * (1.0 - SmoothStep(0.7, 1.0, T)); }
		const double In = Rim - Deep + Deep * Wall;
		// What it threw out: a third power's fall, brought to nothing at its reach.
		const double Rr = FMath::Max(R, 0.7);
		const double Out = Rim * (1.0 / (Rr * Rr * Rr)) * (1.0 - SmoothStep(1.3, CraterReach, R));
		// Where they meet, the rim's crest, rounded the more it is worn.
		const double K = (0.5 + 1.8 * (1.0 - Fresh)) * Rim + 1.0e-6;
		const double Dl = FMath::Max(K - FMath::Abs(In - Out), 0.0) / K;
		double H = FMath::Min(In, Out) - Dl * Dl * K * 0.25;
		if (Cx > 0.0)
		{
			const double Ring = SmoothStep(6.0, 12.0, X), At = 0.5 * Floor * Ring;
			const double Off = (R - At) / FMath::Lerp(0.16, 0.10, Ring);
			H += Cx * (0.12 + 0.88 * Fresh) * Deep * FMath::Lerp(0.42, 0.22, Ring) * FMath::Exp(-Off * Off) * FMath::Max(1.0 + 1.6 * Uneven, 0.0);
		}
		return H;
	}

	/** What StrewnNear() found about the last place it was asked of for each size, on this thread: the points of the cells about the
	 *  cell the place lay in. Samples come in rows, a fifth of a cell apart at the most, so nearly all of them find it as it was;
	 *  what it holds goes by the cell alone, so an answer is the same whichever place was asked of before. */
	struct FStrewn
	{
		struct FPoint { FVector At; uint32 Hash; };
		int64 Cell[3] = { 0, 0, 0 }, Salt = 0;
		FVector Off = FVector::ZeroVector;
		double Rq = 0.0;
		int32 Span = 0;
		TArray<FPoint, TInlineAllocator<27>> Points;
	};
	constexpr int32 StrewnSlots = 32;
	thread_local FStrewn GStrewn[StrewnSlots];

	/** How a world whose liquid gathers at its poles (FPlanetTerrainParams::PolarSeas) stands by latitude, in the base field's units: low
	 *  at the poles, the south's half as low as the north's, and a little high about the equator. */
	double PolarLie(double Z) { return 0.11 * (1.0 - SmoothStep(0.4, 0.82, FMath::Abs(Z))) - (Z >= 0.0 ? 0.15 : 0.08) * SmoothStep(0.76, 0.95, FMath::Abs(Z)); }
	/** And how much of its rain falls there, 0..1: a tenth at the equator, whole past 60 degrees. */
	double PolarRain(double Z) { return 0.1 + 0.9 * SmoothStep(0.4, 0.86, FMath::Abs(Z)); }

	/** Dunes (FPlanetTerrainParams::Dunes) at Dir, cm: long ridges of sand along the parallels, as the winds about an equator lay them,
	 *  some 2.5 km apart, a kilometre and a half wide and a hundred metres high, bending round what stands in their way and here and
	 *  there running together. Bare 0..1, how much of the ground there sand may lie on; OutSand 0..1, how much does. As far as a sample
	 *  of MinWavelengthCm has them; past that their mean, so the ground keeps its height. */
	double DunesAt(const FPlanetTerrainParams& P, const FVector& Dir, double MinWavelengthCm, double Bare, double& OutSand)
	{
		OutSand = 0.0;
		if (P.Dunes * Bare <= 0.0 || FMath::Abs(Dir.Z) > 0.71) { return 0.0; }
		const double R = P.RadiusCm;
		// (To some 30 degrees either side, here less and there more, and nowhere past 45, where the check above ends it.)
		const double Belt = (double)P.Dunes * Bare * (1.0 - SmoothStep(0.36, 0.56, FMath::Abs(Dir.Z) + 0.3 * FMath::Max(FbmN(Dir * 4.0 + P.Seed * 0.6, 3, 2.0, 0.5), -0.5)));
		if (Belt <= 0.0) { return 0.0; }
		// (The sand seas: some hundreds of kilometres across, their edges drawn out along the wind.)
		const FVector Along(Dir.X * R / 6.0e7, Dir.Y * R / 6.0e7, Dir.Z * R / 2.2e7);
		const double Sea = SmoothStep(-0.12, 0.1, FbmN(Along + P.Seed * 0.9, OctavesFor(2.2e7, MinWavelengthCm, 5), 2.0, 0.5)) * Belt;
		if (Sea <= 0.0) { return 0.0; }
		constexpr double Apart = 2.6e5;
		// (Along the wind they change over tens of kilometres, across it over one or two of themselves: where one falls behind another
		// they join, in a fork.)
		const FVector Fork(Dir.X * R / 2.6e6, Dir.Y * R / 2.6e6, Dir.Z * R / 6.5e5);
		const double Bend = 2.4 * FbmN(Dir * (R / 9.0e6) + P.Seed * 1.3, 2, 2.0, 0.5) + 0.95 * Perlin(Fork + P.Seed * 2.1);
		const double Phase = Dir.Z * R / Apart + Bend, Off = Phase - FMath::FloorToDouble(Phase) - 0.5;
		const double Tall = (7.0e3 + 5.0e3 * Perlin(Fork * 0.45 + P.Seed * 3.3)) * SmoothStep(0.0, 0.6, Sea);
		const double Wide = 0.24 + 0.1 * SmoothStep(0.2, 1.0, Sea);
		// (Steeper on the lee side, which is now one and now the other, by the seasons' winds.)
		const double X = FMath::Min(FMath::Abs(Off + 0.03) / Wide, 1.0);
		const double Ridge = FMath::Square(1.0 - X * X) * (1.0 + 0.25 * (1.0 - X));
		const double Show = 1.0 - SmoothStep(0.12 * Apart, 0.42 * Apart, MinWavelengthCm);
		// (On their backs, waves of the same sand a tenth their size.)
		const double Small = MinWavelengthCm < 1.5e4 && X < 1.0 ? 5.0e2 * Ridge * (1.0 - FMath::Abs(Perlin(FVector(Dir.X * R / 6.0e4, Dir.Y * R / 6.0e4, Dir.Z * R / 1.6e4) + P.Seed * 4.7)) * 2.0) * (1.0 - SmoothStep(5.0e3, 1.5e4, MinWavelengthCm)) : 0.0;
		const double Mean = 1.17 * Wide;
		OutSand = SmoothStep(0.05, 0.5, Sea) * FMath::Lerp(0.35 + 1.3 * Wide, 0.25 + 0.75 * SmoothStep(0.0, 0.25, Ridge), Show);
		return Tall * FMath::Lerp(Mean, Ridge, Show) + Small;
	}

	/** The features of one size strewn over a ball's surface: each cell of a lattice about it may hold one (Many of them do, by a
	 *  hash of the cell and Salt), at a hashed point of the cell, brought straight out onto the surface, so each is whole and not a
	 *  slice of a ball. Rq the ball's radius in cells, Off the lattice's shift, Slot which of GStrewn's is this size's. Visit is
	 *  given, for every one whose middle lies within Reach (cells) of Dir, the way from there to Dir, how far, its hash, and that as
	 *  a share of 1 (under Many). */
	template <typename FVisit>
	void StrewnNear(const FVector& Dir, double Rq, const FVector& Off, double Reach, double Many, int64 Salt, int32 Slot, FVisit&& Visit)
	{
		const FVector Q = Dir * Rq + Off;
		const int64 I[3] = { (int64)FMath::Floor(Q.X), (int64)FMath::Floor(Q.Y), (int64)FMath::Floor(Q.Z) };
		// (How far off, across the ground, the lattice's own point may lie: up to half a cell over the surface or under it, and spread
		// as much wider as it lies further out. Past a cell, on a ball a few cells across, the cells two off are looked at too.)
		const double Side2 = FMath::Square(Reach * (1.0 + 0.5 / FMath::Max(Rq, 0.5)));
		const int32 Span = Side2 + 0.25 > 1.0 ? 2 : 1;
		FStrewn& S = GStrewn[Slot];
		if (S.Cell[0] != I[0] || S.Cell[1] != I[1] || S.Cell[2] != I[2] || S.Salt != Salt || S.Rq != Rq || S.Off != Off || S.Span != Span)
		{
			S.Cell[0] = I[0]; S.Cell[1] = I[1]; S.Cell[2] = I[2]; S.Salt = Salt; S.Rq = Rq; S.Off = Off; S.Span = Span;
			S.Points.Reset();
			const double Lo2 = FMath::Square(FMath::Max(Rq - 0.5, 0.0)), Hi2 = FMath::Square(Rq + 0.5);
			for (int32 dz = -Span; dz <= Span; ++dz)
			for (int32 dy = -Span; dy <= Span; ++dy)
			for (int32 dx = -Span; dx <= Span; ++dx)
			{
				const uint32 H = Hash3((I[0] + dx) * 3 + 1, (I[1] + dy) * 7 + 2, (I[2] + dz) * 11 + Salt);
				const FVector In(((H >> 8) & 255) / 255.0, ((H >> 16) & 255) / 255.0, ((H >> 24) & 255) / 255.0);
				// (Those within half a cell of the surface.)
				const double C2 = FVector((double)(I[0] + dx) - Off.X + In.X, (double)(I[1] + dy) - Off.Y + In.Y, (double)(I[2] + dz) - Off.Z + In.Z).SizeSquared();
				if (C2 >= Lo2 && C2 < Hi2) { S.Points.Add(FStrewn::FPoint{ FVector(dx + In.X, dy + In.Y, dz + In.Z), H }); }
			}
		}
		const FVector In(Q.X - (double)I[0], Q.Y - (double)I[1], Q.Z - (double)I[2]);
		for (const FStrewn::FPoint& P : S.Points)
		{
			const FVector To = P.At - In;
			const double To2 = To.SizeSquared(), Rise = FVector::DotProduct(To, Dir);
			const double Own = (P.Hash & 255) / 256.0;
			if (To2 - Rise * Rise > Side2 || Own >= Many) { continue; }
			// (Brought out onto the surface: More is how much further from the ball's middle it is than the place, squared.)
			const double More = 2.0 * Rq * Rise + To2, Out = FMath::Sqrt(Rq * Rq + More), By = Rq / Out;
			const FVector At = Dir * (By * More / (Out + Rq)) - To * By;
			const double D2 = At.SizeSquared();
			if (D2 < Reach * Reach) { Visit(At, FMath::Sqrt(D2), P.Hash, Own); }
		}
	}

	/** What has struck a world no rain wears (not FPlanetTerrainParams::bRained), at Dir: craters of every size from half
	 *  the world's radius down, those half as wide four times as many (as they are counted on old ground), each whole and
	 *  where it fell whatever sample asks. As far as a sample of MinWavelengthCm has them, less what one of LessWavelengthCm
	 *  has (0: nothing): the structure's, whose finest is RefineStartCm, and the refinement's, the rest. Young, 0..1: how much of
	 *  the ground there is a plain poured after the most of it fell (the maria), which has few but the small, whose number
	 *  comes back in no time. */
	struct FImpacts { double Cm = 0.0; /** 0..1: the bright rock of a young one and what it threw about it. */ double Bright = 0.0; };
	FImpacts ImpactsAt(const FPlanetTerrainParams& P, const FVector& Dir, double MinWavelengthCm, double LessWavelengthCm, double Young)
	{
		FImpacts Hit;
		const double R = P.RadiusCm;
		const double SimpleCm = SimpleCraterCm(R);
		constexpr double Largest = 0.39, Step = 2.5, Smallest = Largest / Step;
		const auto Shown = [](double Dcm, double Wl) { return Wl <= 0.0 ? 1.0 : 1.0 - SmoothStep(0.22 * Dcm, 0.5 * Dcm, Wl); };
		double CellCm = 0.5 * R / (2.0 * Largest) / FMath::Max((double)P.CraterScale, 0.1);
		static_assert(StrewnSlots >= 28);
		for (int32 s = 0; s < 20; ++s, CellCm /= Step)
		{
			const double BigCm = 2.0 * Largest * CellCm;
			if (BigCm < 200.0 || BigCm <= P.CraterMinCm || 0.5 * BigCm <= MinWavelengthCm) { break; }
			if (LessWavelengthCm > 0.0 && 0.22 * BigCm / Step >= LessWavelengthCm) { continue; }
			const double Many = 0.92 * FMath::Lerp((double)P.Craters, (double)P.Craters * (1.0 - 0.94 * SmoothStep(2.0e4, 4.0e5, BigCm)), Young) * SmoothStep(P.CraterMinCm, Step * P.CraterMinCm + 1.0, BigCm);
			if (Many <= 0.0) { continue; }
			const FVector Off = P.Seed * 0.31 + FVector(s * 7.3 + 0.17, s * 2.1 + 0.41, s * 5.7 + 0.29);
			StrewnNear(Dir, R / CellCm, Off, CraterReach * Largest, Many, 3 + s * 1009, s, [&](const FVector& At, double Dist, uint32 H, double Own)
			{
				const uint32 H2 = H * 2654435761u + 0x9E3779B9u, H3 = (H2 ^ (H2 >> 15)) * 2246822519u;
				const double Rad = Smallest / FMath::Sqrt(1.0 - ((H2 >> 8) & 1023) / 1023.0 * (1.0 - 1.0 / (Step * Step)));
				if (Dist >= CraterReach * Rad) { return; }
				const double Dcm = 2.0 * Rad * CellCm;
				const double Show = (Shown(Dcm, MinWavelengthCm) - (LessWavelengthCm > 0.0 ? Shown(Dcm, LessWavelengthCm) : 0.0)) * SmoothStep(0.0, 0.08, Many - Own);
				if (Show <= 0.0) { return; }
				// (Its rim no circle: pushed in and out by a twentieth or so, more the greater it is; what it threw out ends at its reach
				// all round, or it was cut off there.)
				const double Uneven = Perlin(At * (1.6 / Rad) + FVector((H3 & 255) * 0.37, ((H3 >> 8) & 255) * 0.41, s * 3.3));
				const double Rn = Dist / (Rad * (1.0 + (Dcm > SimpleCm ? 0.09 : 0.05) * Uneven * (1.0 - SmoothStep(1.2, CraterReach, Dist / Rad))));
				const double Fr = ((H3 >> 16) & 1023) / 1023.0, Fresh = Fr * Fr;
				Hit.Cm += CraterShape(Rn, Dcm, Fresh, SimpleCm, (double)P.CraterDepth, Uneven) * Show;
				if (Fresh > 0.7) { Hit.Bright = FMath::Max(Hit.Bright, (Fresh - 0.7) / 0.3 * Show * (Rn < 1.0 ? 1.0 : 1.0 - SmoothStep(1.0, CraterReach, Rn))); }
			});
		}
		return Hit;
	}
	/** What lava has built on a world no rain wears (FPlanetTerrainParams::Volcanic), at Dir, cm: shields a hundred
	 *  kilometres and more across and a few degrees steep, with a sunk crater at the top; smaller and steeper cones, down to a few
	 *  hundred metres; and the plains between them of flows, each with a front some tens of metres high, lapped one over
	 *  another. As far as a sample of MinWavelengthCm has them, less what one of LessWavelengthCm has (0: nothing). OutBare: 0..1,
	 *  the sunk craters' walls. */
	double LavaAt(const FPlanetTerrainParams& P, const FVector& Dir, double MinWavelengthCm, double LessWavelengthCm, double& OutBare)
	{
		const double R = P.RadiusCm;
		double Sum = 0.0;
		constexpr double Largest = 0.66, Step = 2.5, Smallest = Largest / Step, LobesReach = 1.3;
		const auto Shown = [](double Dcm, double Wl) { return Wl <= 0.0 ? 1.0 : 1.0 - SmoothStep(0.05 * Dcm, 0.25 * Dcm, Wl); };
		double CellCm = 0.16 * FMath::Min(R, 4.0e8) / Largest;
		const double Fields = SmoothStep(0.12, 0.5, FbmN(Dir * 9.0 + P.Seed * 0.7, 3, 2.0, 0.5));
		for (int32 s = 0; s < 8; ++s, CellCm /= Step)
		{
			const double BigCm = 2.0 * Largest * CellCm;
			if (BigCm < 3.0e4 || 0.25 * BigCm <= MinWavelengthCm) { break; }
			if (LessWavelengthCm > 0.0 && 0.05 * BigCm / Step >= LessWavelengthCm) { continue; }
			// (The great ones about the world by themselves; the small in fields, some hundreds of kilometres across.)
			const double Many = P.Volcanic * (s < 2 ? 0.34 : s == 2 ? 0.16 : 0.03 + 0.24 * Fields);
			if (Many <= 0.0) { continue; }
			const FVector Off = P.Seed * 0.43 + FVector(s * 5.9 + 0.37, s * 3.7 + 0.71, s * 8.3 + 0.13);
			StrewnNear(Dir, R / CellCm, Off, LobesReach * Largest, Many, 1 + s * 2003, 20 + s, [&](const FVector& At, double Dist, uint32 H, double Own)
			{
				const uint32 H2 = H * 2654435761u + 0x9E3779B9u, H3 = (H2 ^ (H2 >> 15)) * 2246822519u;
				const double Rad = Smallest / FMath::Sqrt(1.0 - ((H2 >> 8) & 1023) / 1023.0 * (1.0 - 1.0 / (Step * Step)));
				const double Dcm = 2.0 * Rad * CellCm;
				// (Each lower the nearer its field is to having too few for it: there and not there by the field alone, one that lay
				// across its edge was cut through.)
				const double Show = (Shown(Dcm, MinWavelengthCm) - (LessWavelengthCm > 0.0 ? Shown(Dcm, LessWavelengthCm) : 0.0)) * SmoothStep(0.0, 0.05, Many - Own);
				if (Show <= 0.0) { return; }
				// (Its foot runs out in lobes, as its flows did; and its flank is of their tongues, which wander and part as they come
				// down.)
				// (By a noise of its own place, or all of a size had one outline.)
				const FVector Way = Dist > 1.0e-9 ? At / Dist : FVector::ZAxisVector, Out = At / Rad + FVector((H2 & 255) * 0.73, ((H >> 8) & 255) * 0.61, ((H >> 16) & 255) * 0.67);
				const double Lobes = FMath::Clamp(Perlin(Out * 1.7 + Off) * 0.65 + Perlin(Way * 3.1 + Out * 2.3 + Off * 1.7) * 0.35, -1.0, 1.0);
				const double r = Dist / (Rad * (1.0 + (LobesReach - 1.0) * Lobes * FMath::Min(Dist / Rad, 1.0)));
				if (r >= 1.0) { return; }
				// (A great one's a shield, 2 to 5 degrees steep; a cone of a few hundred metres 20 or so.)
				const double Steep = FMath::Lerp(0.36, 0.05, SmoothStep(4.8, 6.6, FMath::Loge(FMath::Max(Dcm, 1.0)) / 2.302585)) * (0.7 + 0.6 * ((H3 & 255) / 255.0));
				// (And no taller than its world holds up: 22 km on a Mars, as its tallest is, and the less the greater the world.)
				const double Most = 2.2e6 * 3.39e8 / FMath::Max(R, 1.0e7);
				const double Tall = Steep * 0.5 * Dcm / FMath::Sqrt(1.0 + FMath::Square(Steep * 0.5 * Dcm / Most));
				const double Pit = 0.07 + 0.13 * ((H3 >> 8) & 255) / 255.0;
				// (Its flank concave, running out onto the plain at the foot, its summit sunk in with a flat floor.)
				const auto Flank = [Tall](double Up) { return Tall * 1.12 * Up * Up / (Up + 0.12) * (0.45 + 0.55 * Up); };
				const double Fl = 1.0 - r, Tongues = 1.16 - 2.0 * FMath::Sqrt(FMath::Square(Perlin(Way * 9.0 + Out * 4.0 + Off * 0.9)) + 0.006);
				double Z = Flank(Fl);
				Z += Tall * 0.012 * Tongues * SmoothStep(0.1, 0.4, r) * SmoothStep(0.0, 0.35, Fl);
				const double In = 1.0 - SmoothStep(Pit * 0.75, Pit, r + 0.02 * Lobes);
				const double Floor = Flank(1.0 - Pit) - Tall * (0.06 + 0.12 * ((H3 >> 16) & 255) / 255.0);
				Z = FMath::Lerp(Z, FMath::Min(Z, Floor), In);
				Sum += Z * Show;
				OutBare = FMath::Max(OutBare, 4.0 * In * (1.0 - In) * Show);
			});
		}
		// The flows: each set the level ground between contours of a noise, with a front down to the one under it.
		const double Lam[3] = { 6.0e6, 1.1e6, 2.0e5 }, Thick[3] = { 6000.0, 2500.0, 900.0 };
		for (int32 i = 0; i < 3; ++i)
		{
			const double Sh = (MinWavelengthCm <= 0.0 ? 1.0 : 1.0 - SmoothStep(0.04 * Lam[i], 0.2 * Lam[i], MinWavelengthCm)) - (LessWavelengthCm > 0.0 ? 1.0 - SmoothStep(0.04 * Lam[i], 0.2 * Lam[i], LessWavelengthCm) : 0.0);
			if (Sh <= 0.0) { continue; }
			FVector G;
			// (The place itself carried to and fro a little first: a noise's own contours run along its lattice, and the flows had square corners. Three times as far, it folds over, and they are drawn out in combs.)
			const FVector At = Dir * (R / Lam[i]) + P.Seed * 1.9 + FVector(i * 11.0, 3.0, 7.0);
			const FVector Carried(Perlin(At * 1.27 + FVector(5.3, 0.0, 0.0)), Perlin(At * 1.27 + FVector(0.0, 8.1, 0.0)), Perlin(At * 1.27 + FVector(0.0, 0.0, 2.9)));
			const double N = FbmND(At + Carried * 0.18, OctavesFor(Lam[i], MinWavelengthCm, 6), 2.0, 0.55, G) * 3.5;
			const double Fr = N - FMath::FloorToDouble(N);
			// (Its front as steep all along it, some 15 degrees, however far apart two of them are: by the noise's own steps, it was a
			// bank here and nothing there, and the plains were strewn with worms.)
			const double Wide = FMath::Clamp(6.0 * Thick[i] / Lam[i] * 3.5 * (G - Dir * FVector::DotProduct(G, Dir)).Size(), 0.02, 0.5);
			// (Level, and then its front: the same at both ends of a step, and 0 on the mean.)
			Sum += (SmoothStep(1.0 - Wide, 1.0, Fr) - Fr + 0.5 - 0.5 * Wide) * Thick[i] * P.Volcanic * Sh;
		}
		return Sum;
	}
	/** Hollows at Dir, cm under the ground about them, where a world's rain gathers at its poles (FPlanetTerrainParams::PolarSeas): what
	 *  falls there dissolves the ground, and leaves pits with steep sides and level floors, their edges in lobes where several have grown
	 *  together, some 5 to 60 km across and 50 to 200 m deep. Its lakes stand in them. */
	double PitsAt(const FPlanetTerrainParams& P, const FVector& Dir, double MinWavelengthCm)
	{
		const double Wet = P.PolarSeas * SmoothStep(0.7, 0.84, FMath::Abs(Dir.Z));
		if (Wet <= 0.0) { return 0.0; }
		constexpr double Largest = 0.36, Lobed = 1.35;
		constexpr double Cells[3] = { 8.5e6, 3.6e6, 1.6e6 }, Share[3] = { 0.34, 0.36, 0.3 };
		static_assert(StrewnSlots >= 31);
		double Low = 0.0;
		for (int32 s = 0; s < 3; ++s)
		{
			if (0.7 * Largest * Cells[s] <= MinWavelengthCm) { break; }
			const double Many = Share[s] * Wet;
			const FVector Off = P.Seed * 0.57 + FVector(s * 6.1 + 0.23, s * 4.3 + 0.61, s * 7.7 + 0.47);
			StrewnNear(Dir, P.RadiusCm / Cells[s], Off, Lobed * Largest, Many, 7 + s * 3001, 28 + s, [&](const FVector& At, double Dist, uint32 H, double Own)
			{
				const uint32 H2 = H * 2654435761u + 0x9E3779B9u;
				const double Size = ((H2 >> 8) & 1023) / 1023.0, Rad = Largest * (0.45 + 0.55 * Size * Size);
				// (Each by a noise of its own place, or all of a size had one outline.)
				const FVector Out = At / Rad + FVector((H2 & 255) * 0.73, ((H >> 8) & 255) * 0.61, ((H >> 16) & 255) * 0.67);
				const double Lobes = FMath::Clamp(Perlin(Out * 1.5 + Off) * 0.8 + Perlin(Out * 3.7 + Off * 1.9) * 0.35, -1.0, 1.0);
				const double Rn = Dist / (Rad * (1.0 + (Lobed - 1.0) * Lobes * FMath::Min(Dist / Rad, 1.0)));
				if (Rn >= 1.0) { return; }
				const double Show = SmoothStep(0.0, 0.06, Many - Own) * (1.0 - SmoothStep(0.2 * Rad * Cells[s], 0.8 * Rad * Cells[s], MinWavelengthCm));
				Low = FMath::Max(Low, (5.0e3 + 1.5e4 * ((H2 >> 20) & 255) / 255.0) * (1.0 - SmoothStep(0.74, 1.0, Rn)) * Show);
			});
		}
		return Low;
	}
	/** How high the boulders of a field stand at P, 0..1: round-topped, on NearestCrater()'s feature points, the tallest there
	 *  where some overlap. Gate, how many of them there are, changes along the ground: each grows out of it as the gate
	 *  passes its own, and is not there whole or not at all, or one that lay across the line was cut through, with a sheer
	 *  side as tall as itself. */
	double Boulders(const FVector& P, double Gate)
	{
		double Best = 0.0;
		const int64 IX = (int64)FMath::Floor(P.X), IY = (int64)FMath::Floor(P.Y), IZ = (int64)FMath::Floor(P.Z);
		for (int64 dz = -1; dz <= 1; ++dz)
		for (int64 dy = -1; dy <= 1; ++dy)
		for (int64 dx = -1; dx <= 1; ++dx)
		{
			const int64 CX = IX + dx, CY = IY + dy, CZ = IZ + dz;
			const uint32 H = Hash3(CX * 3 + 1, CY * 7 + 2, CZ * 11 + 3);
			const double Own = ((H >> 24) & 255) / 255.0;
			if (Own >= Gate) { continue; }
			const FVector Centre((double)CX + ((H & 255) / 255.0), (double)CY + (((H >> 8) & 255) / 255.0), (double)CZ + (((H >> 16) & 255) / 255.0));
			const double R = 0.18 + 0.27 * (Hash3(CX, CY + 5, CZ) & 255) / 255.0, R2 = (P - Centre).SizeSquared() / (R * R);
			if (R2 >= 1.0) { continue; }
			const double Depth = 0.6 + 0.4 * ((Hash3(CX + 9, CY, CZ) & 255) / 255.0);
			Best = FMath::Max(Best, FMath::Pow(1.0 - R2, 0.6) * Depth * SmoothStep(0.0, 0.02, Gate - Own));
		}
		return Best;
	}
	/** The cell of a jittered lattice P lies in, by its nearest feature point (one a cell): the cell's hash, how
	 *  much nearer P is to that point than to the next nearest (0 on the wall between two cells), and, if asked for,
	 *  P's place from that point in cells. */
	uint32 NearestCell(const FVector& P, double& OutEdge, FVector* OutFromPoint = nullptr)
	{
		const int64 IX = (int64)FMath::Floor(P.X), IY = (int64)FMath::Floor(P.Y), IZ = (int64)FMath::Floor(P.Z);
		double D1 = 1e30, D2 = 1e30;
		uint32 Best = 0;
		for (int64 dz = -1; dz <= 1; ++dz)
		for (int64 dy = -1; dy <= 1; ++dy)
		for (int64 dx = -1; dx <= 1; ++dx)
		{
			const int64 CX = IX + dx, CY = IY + dy, CZ = IZ + dz;
			const uint32 H = Hash3(CX * 5 + 3, CY * 13 + 1, CZ * 17 + 7);
			const FVector Centre((double)CX + ((H & 255) / 255.0), (double)CY + (((H >> 8) & 255) / 255.0), (double)CZ + (((H >> 16) & 255) / 255.0));
			const double D = (P - Centre).SizeSquared();
			if (D < D1) { D2 = D1; D1 = D; Best = H; if (OutFromPoint) { *OutFromPoint = P - Centre; } }
			else if (D < D2) { D2 = D; }
		}
		OutEdge = FMath::Sqrt(D2) - FMath::Sqrt(D1);
		return Best;
	}
	/** Signed height of the crater profile at the hit: bowl (negative) with a raised rim, in units of the radius. */
	double CraterProfile(const FCraterHit& C)
	{
		if (C.Dist >= C.Radius * 1.6) { return 0.0; }
		const double r = C.Dist / C.Radius;
		if (r < 1.0)
		{
			// Parabolic bowl rising to the rim.
			return (r * r - 1.0) * 0.5 * C.Depth + 0.14 * SmoothStep(0.55, 1.0, r);
		}
		// Rim falling off outside, with ejecta tail.
		return 0.14 * (1.0 - SmoothStep(1.0, 1.6, r));
	}

	/**
	 * Mesas and buttes: the caprock an escarpment leaves standing as it retreats. X is in cells of the field, and
	 * each cell of a jittered lattice may hold an island with a hashed size and toughness. Retreat is how far the
	 * scarp has gone past (0 at its foot, 1 at the edge of the zone it leaves islands in): an island stands while its
	 * toughness (skewed low, so only a few stand far out) times Reach beats Retreat, and over the last stretch it
	 * shrinks and sinks to nothing together, so the islands thin out and dwindle away from the scarp instead of being
	 * cut off along a line. Wig roughens the outline (cells). Returns 0..1 of the caprock's height: a flat top, a sheer
	 * cliff of the hard cap down to under half, then a concave apron of the soft beds beneath. OutSide is 1 on the
	 * cliff, falling down the apron to 0 at its foot; where the tallest island changes it blends from one to the
	 * other, so a flank never turns into a top at a line.
	 */
	double Outlier(const FVector& X, const FVector& Up, double Retreat, double Reach, double Fill, double Wig, double& OutSide, double Layered = 0.)
	{
		double Best = 0.0;
		OutSide = 0.0;
		const int64 IX = (int64)FMath::Floor(X.X), IY = (int64)FMath::Floor(X.Y), IZ = (int64)FMath::Floor(X.Z);
		for (int64 dz = -1; dz <= 1; ++dz)
		for (int64 dy = -1; dy <= 1; ++dy)
		for (int64 dx = -1; dx <= 1; ++dx)
		{
			const int64 CX = IX + dx, CY = IY + dy, CZ = IZ + dz;
			const uint32 H = Hash3(CX * 5 + 7, CY * 13 + 1, CZ * 3 + 11);
			// Only Fill of the cells hold one, so the islands do not stand in rows.
			if (((H >> 24) & 255) / 255.0 > Fill) { continue; }
			const FVector Centre((double)CX + (H & 255) / 255.0, (double)CY + ((H >> 8) & 255) / 255.0, (double)CZ + ((H >> 16) & 255) / 255.0);
			const FVector Dv = X - Centre;
			// None reaches more than 0.61 of a cell from its centre, drawn out at most twice: most cells end here.
			if (Dv.Size() * 0.5 + Wig >= 0.61) { continue; }
			const uint32 H2 = Hash3(CX + 3, CY + 17, CZ + 5);
			const double Tough = FMath::Pow((H2 & 1023) / 1023.0, 1.5);
			const double Live = SmoothStep(0.0, 0.15, Tough * Reach - Retreat);
			if (Live <= 0.0) { continue; }
			const double Rad = (0.12 + 0.22 * ((H2 >> 10) & 255) / 255.0) * FMath::Sqrt(Live);
			// Drawn out along a hashed axis, up to twice as long as wide, as the joints the cliffs retreat along leave
			// them, and lobed by Wig.
			const uint32 H3 = Hash3(CX + 11, CY + 2, CZ + 23);
			const FVector Axis = FVector((H3 & 255) / 127.5 - 1.0, ((H3 >> 8) & 255) / 127.5 - 1.0, ((H3 >> 16) & 255) / 127.5 - 1.0).GetSafeNormal();
			const double Stretch = 1.0 + ((H3 >> 24) & 255) / 255.0;
			const double Along = FVector::DotProduct(Dv, Axis) / Stretch;
			const double D = FMath::Sqrt((Dv - Axis * (Along * Stretch)).SizeSquared() + Along * Along) + Wig;
			const double CliffW = 0.035, Apron = 0.08 + 0.45 * Rad;
			double Hgt, Side;
			if (D <= Rad) { Hgt = 1.0; Side = 0.0; }
			else if (D < Rad + CliffW) { const double T = (D - Rad) / CliffW; Hgt = 1.0 - 0.55 * T; Side = SmoothStep(0.0, 0.3, T); }
			else if (D < Rad + CliffW + Apron) { const double T = (D - Rad - CliffW) / Apron; Hgt = 0.45 * (1.0 - T) * (1.0 - T); Side = 1.0 - T; }
			else { continue; }
			// Some have lost their top beds as well, the more the farther out: they stand lower, a few of them spires.
			const double Worn = ((H3 >> 4) & 255) / 255.0;
			if (Layered > 0.)
			{
				// Use the cell's axes, never the camera or the chunk frame. A cut
				// follows the same seam from the plateau to a neighbouring tile.
				const FVector Cross = FVector::CrossProduct(Axis, FMath::Abs(Axis.Z) > 0.85 ?
					FVector::YAxisVector : FVector::ZAxisVector).GetSafeNormal();
				const FVector Local(Along, FVector::DotProduct(Dv, Cross),
					FVector::DotProduct(Dv, FVector::CrossProduct(Axis, Cross)));
				const double Wear = SmoothStep(-0.12, 1.12, 0.75 * Worn + 0.25 * (1. - Tough) - 4. * Wig);
				const double Cut = SlonkSurface::MesaRetreat(Local, Rad, Wear);
				const double Facet = SlonkSurface::MesaFacet(Local, Rad, D, Rad + CliffW + Apron, Wear);
				const double Limit = 0.55 * (CliffW + Apron);
				const double Loss = Cut / (1. + Cut / Limit);
				// Wider shoulders in weak rock. Fade the cut towards the foot so
				// debris fills the cleft instead of engraving it into the plain.
				const double Exposed = 1. - SmoothStep(Rad, Rad + CliffW + Apron, D);
				double WornSide;
				const double Foot = Rad + CliffW + Apron;
				const FVector Flat = Dv - Up * FVector::DotProduct(Up, Dv);
				const FVector Slice(FVector::DotProduct(Flat, Axis) / Stretch, FVector::DotProduct(Flat, Cross),
					FVector::DotProduct(Flat, FVector::CrossProduct(Axis, Cross)));
				const double Slot = SlonkSurface::CrownCut(Slice, Rad, D, Foot, Tough);
				const double Block = SlonkSurface::BlockDistance(Local, Rad, D, Foot, Wear)
					+ 0.46 * Exposed * Loss + 0.95 * Facet + Slot;
				const double Wall = SlonkSurface::MesaFlank(Block, Rad, 0.67 * Wear, WornSide);
				// Broken ledges stop at the joint instead of ringing the
				// whole tower. Keep the height continuous at the two contacts.
				const double Contact = 0.38 + 0.31 * Tough;
				const double Bench = SmoothStep(0.05, 0.63, Wear + 0.25 * Worn - 0.52 * Tough);
				const double Shelved = Contact * SmoothStep(0., Contact, Wall)
					+ (1. - Contact) * SmoothStep(Contact, 1., Wall);
				// Collapse unsupported tips while leaving a broader, flatter
				// crown on the larger remnants.
				const double Crown = SmoothStep(0.54, 0.94, Wall);
				const double Mass = FMath::Lerp(Wall, Shelved, 0.72 * Bench);
				const double Lost = SlonkSurface::CapLoss(Slice, Rad, H2);
				const double Shoulder = 1. - Lost * SmoothStep(0.21, 0.93, Wall);
				const double WornHeight = Shoulder * FMath::Lerp(Mass, Crown, 0.28 * Wall) * (1. - (0.10 + 0.22 * Wear) * (1. - SmoothStep(0.05, 0.20, Rad)));
				Hgt = FMath::Lerp(Hgt, WornHeight, Layered);
				Side = FMath::Lerp(Side, WornSide, Layered);
			}
			Hgt *= Live * (1.0 - 0.45 * Worn * Worn * FMath::Clamp(0.3 + Retreat, 0.0, 1.0));
			if (Hgt > Best) { OutSide = FMath::Lerp(OutSide, Side, SmoothStep(0.0, 0.05, Hgt - Best)); Best = Hgt; }
		}
		return Best;
	}

	/** The scarp's own profile across its foot (D in widths of the scarp, 0 at the rim, 1 at the foot): the same
	 *  sheer cliff of the cap then concave apron as the islands', 1 on the plateau and 0 below. */
	FORCEINLINE double ScarpProfile(double D, double& OutSide)
	{
		if (D <= 0.0) { OutSide = 0.0; return 1.0; }
		if (D < 0.12) { OutSide = SmoothStep(0.0, 0.04, D); return 1.0 - 0.55 * D / 0.12; }
		if (D < 1.0) { const double T = (D - 0.12) / 0.88; OutSide = 1.0 - T; return 0.45 * (1.0 - T) * (1.0 - T); }
		OutSide = 0.0;
		return 0.0;
	}
}

namespace SlonkTerrain
{
	FGullyTune GGullyTune;
	FMountainTune GMountainTune;
	FLedgeTune GLedgeTune;
	/** The mountains' settings this thread's samples read in place of GMountainTune's (FMountainTuneHere): none. */
	static thread_local const FMountainTune* GMountainTuneHere = nullptr;
	FMountainTuneHere::FMountainTuneHere(const FMountainTune& Tune) : Was(GMountainTuneHere), Mine(Tune) { GMountainTuneHere = &Mine; }
	FMountainTuneHere::~FMountainTuneHere() { GMountainTuneHere = Was; }
	/** And the ledges' (FLedgeTuneHere). */
	static thread_local const FLedgeTune* GLedgeTuneHere = nullptr;
	FLedgeTuneHere::FLedgeTuneHere(const FLedgeTune& Tune) : Was(GLedgeTuneHere), Mine(Tune) { GLedgeTuneHere = &Mine; }
	FLedgeTuneHere::~FLedgeTuneHere() { GLedgeTuneHere = Was; }

	/** Whether the ranges are worn into gullies (FMountainTune), for comparing: set before a world is drawn (the chunks
	 *  made already keep theirs). */
	static int32 GMountainGullies = 1;
	static FAutoConsoleVariableRef CVarMountainGullies(TEXT("slonk.Terrain.Gullies"), GMountainGullies,
		TEXT("1: the mountain ranges worn into gullies running down their slopes (the default); 0: their ridges alone, with nothing finer on them."), ECVF_Default);

	static TAutoConsoleVariable<float> CVarMountainOutcrops(TEXT("slonk.Terrain.Outcrops"), 1.f,
		TEXT("Rock ribs and exposed faces on alpine terrain. Set before terrain creation. 0 disables, 1 is normal."));

	double SnowlineCm(const FPlanetTerrainParams& P, const FVector& Dir)
	{
		return SnowlineCm(P, Dir, P.SnowlineCm);
	}

	/** Where the snow lies by the world's own climate alone. */
	static double ClimateSnowlineCm(const FPlanetTerrainParams& P, const FVector& Dir, double EquatorCm);

	double SnowlineCm(const FPlanetTerrainParams& P, const FVector& Dir, double EquatorCm)
	{
		// (Under an air as thick as a Titan's the poles are hardly colder than the equator: their seas are liquid.)
		if (P.PolarSeas > 0.f)
		{
			// (A world with a share of it lies as far between that and its own climate's.)
			const double Even = EquatorCm * (1.0 - 0.4 * Dir.Z * Dir.Z / FMath::Max(Dir.SizeSquared(), 1e-12));
			return P.PolarSeas >= 1.f ? Even : FMath::Lerp(ClimateSnowlineCm(P, Dir, EquatorCm), Even, (double)P.PolarSeas);
		}
		return ClimateSnowlineCm(P, Dir, EquatorCm);
	}

	static double ClimateSnowlineCm(const FPlanetTerrainParams& P, const FVector& Dir, double EquatorCm)
	{
		if (P.Climate == EClimateModel::Classic)
		{
			const double Cos2 = FMath::Max(1.0 - Dir.Z * Dir.Z / FMath::Max(Dir.SizeSquared(), 1e-12), 0.0);
			return EquatorCm * FMath::Pow(Cos2, 0.75);
		}
		if (P.Climate == EClimateModel::Spin)
		{
			// The latitude's fall as on the home worlds, and the whole of it raised or lowered by the world's warmth.
			const double Cos2 = FMath::Max(1.0 - Dir.Z * Dir.Z / FMath::Max(Dir.SizeSquared(), 1e-12), 0.0);
			return EquatorCm * FMath::Pow(Cos2, 0.75) + (double)P.WarmthN / LapseNPerCm;
		}
		// Locked: the sea's temperature by the star's height in the sky. On the day side it climbs from the terminator's
		// to the substellar point's with the cosine; on the far side it falls from the terminator's to the night's over
		// the first NightWidth of the cosine, and lies there over the cap. The snowline stands where the air above that
		// sea has cooled to freezing, and below the sea where the sea's own surface is colder.
		const double Mu = FVector::DotProduct(Dir, P.ClimateAxis) / FMath::Max(Dir.Size(), 1e-6);
		const double TermN = P.TermN, DayN = P.DayN, NightN = P.NightN;
		const double SeaN = Mu >= 0.0 ? TermN + (DayN - TermN) * Mu : FMath::Max(TermN + (TermN - NightN) * Mu / FMath::Max((double)P.NightWidth, 1e-3), NightN);
		return SeaN / LapseNPerCm;
	}

	double SeaTempN(const FPlanetTerrainParams& P, const FVector& Dir)
	{
		return LapseNPerCm * SnowlineCm(P, Dir);
	}

	double TemperatureN(const FPlanetTerrainParams& P, const FVector& Dir, double HeightCm)
	{
		return LapseNPerCm * (SnowlineCm(P, Dir) - FMath::Max(HeightCm, 0.0));
	}

	double ClimateColdness(const FPlanetTerrainParams& P, const FVector& Dir)
	{
		if (P.Climate != EClimateModel::Locked) { return FMath::Abs(Dir.Z); }
		return FMath::Abs(FVector::DotProduct(Dir, P.ClimateAxis) / FMath::Max(Dir.Size(), 1e-6));
	}

	double SnowBandCm(double LineCm)
	{
		return FMath::Max(LineCm * 0.06, 2000.0);
	}

	double ScaleWithWorld(double AtEarthSizeCm, double RadiusCm)
	{
		constexpr double EarthCm = 6.371e8;
		return AtEarthSizeCm * FMath::Sqrt(FMath::Max(RadiusCm, 1.0) / EarthCm);
	}

	double ReliefForRadius(double FractionAtEarthSize, double RadiusCm)
	{
		return FMath::Max(ScaleWithWorld(FractionAtEarthSize * 6.371e8, RadiusCm), 1.0);
	}

	double Noise3(const FVector& P) { return Perlin(P); }
	double Fbm(const FVector& P, int32 Octaves, double Lacunarity, double Gain) { return FbmN(P, Octaves, Lacunarity, Gain); }

	FVector CubeDir(int32 Face, double U, double V)
	{
		// Tangent warp: plain cube projection squeezes the corners of a face to half size.
		const double S = FMath::Tan(U * UE_DOUBLE_PI * 0.25);
		const double T = FMath::Tan(V * UE_DOUBLE_PI * 0.25);
		FVector D;
		switch (Face)
		{
		case 0: D = FVector(1.0, S, T); break;
		case 1: D = FVector(-1.0, -S, T); break;
		case 2: D = FVector(-S, 1.0, T); break;
		case 3: D = FVector(S, -1.0, T); break;
		case 4: D = FVector(-T, S, 1.0); break;
		default: D = FVector(T, S, -1.0); break;
		}
		return D.GetSafeNormal();
	}

	bool FaceUV(const FVector& Dir, int32& OutFace, double& OutU, double& OutV)
	{
		const FVector A = Dir.GetAbs();
		double S, T;
		if (A.X >= A.Y && A.X >= A.Z)
		{
			if (A.X <= 0.0) { return false; }
			OutFace = Dir.X > 0.0 ? 0 : 1;
			S = Dir.Y / Dir.X; T = Dir.X > 0.0 ? Dir.Z / Dir.X : -Dir.Z / Dir.X;
		}
		else if (A.Y >= A.Z)
		{
			OutFace = Dir.Y > 0.0 ? 2 : 3;
			S = -Dir.X / Dir.Y; T = Dir.Y > 0.0 ? Dir.Z / Dir.Y : -Dir.Z / Dir.Y;
		}
		else
		{
			OutFace = Dir.Z > 0.0 ? 4 : 5;
			T = -Dir.X / Dir.Z; S = Dir.Z > 0.0 ? Dir.Y / Dir.Z : -Dir.Y / Dir.Z;
		}
		OutU = FMath::Atan(S) * 4.0 / UE_DOUBLE_PI;
		OutV = FMath::Atan(T) * 4.0 / UE_DOUBLE_PI;
		// The mapping is checked rather than trusted: a sign slip here would put feet on the wrong chunk.
		return FVector::DotProduct(CubeDir(OutFace, OutU, OutV), Dir.GetSafeNormal()) > 0.999999;
	}

	bool IsSharpSample(const FPlanetTerrainSample& S, bool bSand)
	{
		// (bSand: its Linea is a dune's sand, smooth from one crest to the next, and not a crack.)
		// (Edges, not presences: the water's reach over a valley (Held, ShoreCm, Bank, Marsh) and a canyon's floor (Canyon, CutCm)
		// are smooth there, where their edges are: the water itself, a model river's channel and banks within six of its
		// half-widths (a node 5 m off sees the narrowest, tens of metres wide), the walls.)
		// (And where held ground gives way to the valley's side: the floodplain's edge, a crease in the land.)
		return S.bWater || FMath::Abs(S.RiverS) < 6.f || (S.Held > 0.02f && S.Held < 0.98f) || S.River > 0.f || S.Salt > 0.f || S.Laid > 0.f
			|| S.Wall > 0.f || S.Badland > 0.f || (S.Linea > 0.f && !bSand) || S.Geo > 0.f;
	}

	FPlanetTerrainSample BlendSamples(const FPlanetTerrainSample* const* Samples, const double* Weights, int32 Num)
	{
		FPlanetTerrainSample Out;
		if (Num <= 0) { return Out; }
		int32 Heaviest = 0;
		for (int32 n = 1; n < Num; ++n) { if (Weights[n] > Weights[Heaviest]) { Heaviest = n; } }
		Out = *Samples[Heaviest];
		double H = 0.0, G = 0.0, Wc = 0.0, Sh = 0.0, Rs = 0.0;
		double F[27] = {};
		float Lo[27], Hi[27];
		for (int32 f = 0; f < 27; ++f) { Lo[f] = TNumericLimits<float>::Max(); Hi[f] = TNumericLimits<float>::Lowest(); }
		float RsLo = TNumericLimits<float>::Max(), RsHi = TNumericLimits<float>::Lowest();
		FVector Ms = FVector::ZeroVector;
		for (int32 n = 0; n < Num; ++n)
		{
			const FPlanetTerrainSample& S = *Samples[n];
			const double Wt = Weights[n];
			H += Wt * S.HeightCm; G += Wt * S.GroundCm; Wc += Wt * S.WaterCm; Sh += Wt * S.ShoreCm;
			const float V[27] = { S.River, S.Rock, S.Wet, S.Canyon, S.Wall, S.Laid, S.CutCm, S.Table, S.Ice, S.Crater, S.Linea, S.Slope, S.Stratum, S.Badland,
				S.Geo, S.Held, S.Salt, S.Bank, S.Marsh, S.Sheltered, S.Brackish, S.Mountain, S.Lie, S.ShoreW, S.LowerCm, S.Glacier, S.IceFlow };
			for (int32 f = 0; f < 27; ++f) { F[f] += Wt * V[f]; Lo[f] = FMath::Min(Lo[f], V[f]); Hi[f] = FMath::Max(Hi[f], V[f]); }
			Rs += Wt * S.RiverS; RsLo = FMath::Min(RsLo, S.RiverS); RsHi = FMath::Max(RsHi, S.RiverS);
			Ms += Wt * FVector(S.MountainSlope);
		}
		Out.HeightCm = H; Out.GroundCm = G; Out.WaterCm = Wc; Out.ShoreCm = Sh;
		// (The fields, unlike the heights, kept within what the points about them have: the curve's outer weights are below
		// nought, and a mask laid between one point that has it and three that have none would fall under 0, or past 1 the
		// other way.)
		float* const Dst[27] = { &Out.River, &Out.Rock, &Out.Wet, &Out.Canyon, &Out.Wall, &Out.Laid, &Out.CutCm, &Out.Table, &Out.Ice, &Out.Crater, &Out.Linea,
			&Out.Slope, &Out.Stratum, &Out.Badland, &Out.Geo, &Out.Held, &Out.Salt, &Out.Bank, &Out.Marsh, &Out.Sheltered, &Out.Brackish, &Out.Mountain, &Out.Lie, &Out.ShoreW, &Out.LowerCm, &Out.Glacier, &Out.IceFlow };
		for (int32 f = 0; f < 27; ++f) { *Dst[f] = FMath::Clamp((float)F[f], Lo[f], Hi[f]); }
		// (How far across the nearest river laid between too, which the material reads between the vertices: where every point
		// has one near (the same one: the caller lays only points whose stems agree), all on the same side of it, and kept
		// within theirs. Else the heaviest point's: laid across its channel, the river would be drawn where none is.)
		if (RsHi < 1.0e4f && (RsLo > 0.f || RsHi < 0.f)) { Out.RiverS = FMath::Clamp((float)Rs, RsLo, RsHi); }
		Out.MountainSlope = FVector3f(Ms);
		return Out;
	}

	/** SampleStructure's work, or with bHeightOnly only as far as the ground's height (HeightCm, GroundCm): what lies on it
	 *  (its water's level, what grows, the snow, the rock) left out, for the many callers that read the height alone. */
	static FPlanetTerrainSample SampleStructureImpl(const FPlanetTerrainParams& P, const FVector& Dir, double MinWavelengthCm, bool bHeightOnly, bool bGroundOnly = false)
	{
		FPlanetTerrainSample Out;
		// The structure stops at the refinement's first wavelength whatever the caller asks for.
		// (The wavelength asked kept for the land model's rivers, which are cut narrower than the structure's own detail.)
		const double AskedWavelengthCm = MinWavelengthCm;
		MinWavelengthCm = FMath::Max(MinWavelengthCm, RefineStartCm);
		const double R = P.RadiusCm;
		const double CS = FMath::Max((double)P.ContinentScale, 0.1);
		// Wavelength of one noise cell of the base field.
		const double Lambda0 = R / CS;

		const FVector Q = Dir * CS + P.Seed;
		// Domain warp so the coastlines meander instead of looking like blobs.
		const FVector QW = Q + FVector(FbmN(Q * 0.45 + FVector(7.1, 0.0, 0.0), 3, 2.0, 0.5),
			FbmN(Q * 0.45 + FVector(0.0, 3.3, 0.0), 3, 2.0, 0.5),
			FbmN(Q * 0.45 + FVector(0.0, 0.0, 11.7), 3, 2.0, 0.5)) * 0.55;

		// ---- continents ----
		const double Lie = P.PolarSeas > 0.f ? P.PolarSeas * PolarLie(Dir.Z) : 0.0;
		const double C = FbmN(QW, OctavesFor(Lambda0, MinWavelengthCm, 7, 2.2), 2.2, 0.5) * 0.5 + 0.5 + Lie;
		const double Sea = P.bAirless ? -10.0 : (double)P.SeaLevel;
		const double Land = P.bAirless ? 1.0 : SmoothStep(Sea - 0.015, Sea + 0.015, C);
		// Base elevation of the land 0..1: plains at the coast, highlands inland.
		const double HN = P.bAirless ? FMath::Clamp(C, 0.0, 1.0) : FMath::Clamp((C - Sea) / FMath::Max(1.0 - Sea, 0.05), 0.0, 1.0);
		const double Base = FMath::Pow(HN, 1.3);

		// ---- mountain ranges ----
		// Mountains sets how much of the land the ranges cover, not how tall they stand (MountainHeight does that): a
		// range's core climbs toward the relief, its highest peaks the world's tallest ground at about seven tenths of
		// it, and its foothills fall away over the mask's edge. Below 0.2 the ranges fade out altogether.
		const double MtnField = FbmN(Q * 1.7 + FVector(31.0, 0.0, 0.0), 3, 2.0, 0.5) * 0.5 + 0.5;
		const double MtnLo = 0.62 - 0.25 * FMath::Clamp((double)P.Mountains, 0.0, 1.0);
		const double MtnMask = SmoothStep(MtnLo, MtnLo + 0.2, MtnField) * Land * SmoothStep(0.0, 0.2, (double)P.Mountains) * FMath::Clamp((double)P.MountainHeight, 0.0, 1.0);
		double Mtn = 0.0;
		// (How the ranges are worn (FMountainTune): their ridges no finer than its floor, the same for what is drawn and for
		// what the land model and its rivers are fitted to, with that land's slope across the ground, for the gullies that take
		// the finer ridges' place once the rivers' valleys are cut (below). Read with every ridge, as the model's copies
		// were, the rivers were cut through ridges nobody sees, and lakes stood behind them.)
		const FMountainTune& MTn = GMountainTuneHere ? *GMountainTuneHere : GMountainTune;
		const double RangeRidgeCm = Lambda0 / 40.0;
		const bool bGullies = MTn.bFilter && MTn.Octaves > 0 && GMountainGullies != 0;
		const double MtnFloorCm = FMath::Max(MinWavelengthCm, MTn.Floor * RangeRidgeCm);
		FVector RangeGrad = FVector::ZeroVector;
		// (Where the land is in a gully, -1 on the ribs between them to 1 at a gully's bottom, from the ranges' and their valleys'
		// walls' gullies, for the snow to lie by.)
		double Hollow = 0.0;
		// (The ranges, and the tablelands below, are not worked out where they are under a thousandth, for time. Where no rain has
		// roughened the ground, that thousandth stood as a step of some metres all round them: from nothing there.)
		const double Least = P.bRained && P.PolarSeas <= 0.f ? 0.001 : 0.0;
		if (MtnMask > Least)
		{
			// Ridges every ~50 km on an Earth (base wavelength Lambda0/40), fourteen octaves at gain 0.5 (at 0.6 the
			// fine octaves drowned the ranges' own shape in an even roughness; at 0.5 the crest lines join into a
			// network round basins and valleys). The range mask above sets where. Eroded: the finer ridges fade on
			// the steep flanks the coarser ones build, so the crests stay sharp, the spurs below them run smooth and
			// the valleys between open out. (Away from the rivers, the gullies below wear the ranges finer than a quarter of
			// the first ridges in their place: the finer ridges left the ranges wrinkled every way, as a noise is, with no way
			// down.)
			// The range's height per unit of the ridge noise over the length of its first octave's unit: its slope.
			const double SlopeScale = 0.65 * MtnMask * P.ReliefCm / RangeRidgeCm;
			// (Only where the gullies are laid: not on the copies the land model, its carve and its floods read, which leave
			// them out; the range's slope only where the first of them is fine enough for the sample to have.)
			const bool bLaid = bGullies && P.bSmallValleys && P.bRained;
			if (!P.bRained) { Mtn = BluntRange(QW * 40.0 / 1.6 + FVector(3.0, 71.0, 0.0), OctavesFor(RangeRidgeCm * 1.6, MtnFloorCm, 5, 2.1)); }
			else
			Mtn = FMath::Pow(ErodedRidged(QW * 40.0 + FVector(3.0, 71.0, 0.0), Dir, OctavesFor(RangeRidgeCm, MtnFloorCm, 14, 2.1), 14, 2.1, 0.5, 0.9, SlopeScale, MountainErode, MTn.Widen, MTn.WideOctaves), 1.3);
			if (bLaid && MinWavelengthCm < MTn.First * RangeRidgeCm)
			{
				// (The range's slope, cm over cm across the ground, as the gullies are steered by: its height, MtnMask Mtn 0.65 of
				// the relief, a quarter of its floor to either side along two ways across the ground, so the slope eases through
				// the creases along the ridges' crests rather than turning at once (a turn there turned the gullies with it, and
				// their land stepped hundreds of metres along every crest, in arcs and loops); the coast's share of the mask with
				// it only where the range runs down to the sea (the continents' field, seven octaves): a range rising from the sea
				// takes its fall to it so. Worked out, the change of each ridge's damping by the slope of those over it (the
				// noise's curvature) left a range's way down tens of degrees out in places.)
				const double MaskBy = SmoothStep(0.0, 0.2, (double)P.Mountains) * FMath::Clamp((double)P.MountainHeight, 0.0, 1.0);
				const bool bCoast = Land < 0.9999 && !P.bAirless;
				const int32 RangeOct = OctavesFor(RangeRidgeCm, MtnFloorCm, 14, 2.1);
				auto RangeAt = [&](const FVector& Qd)
				{
					const FVector Qwd = Qd + FVector(FbmN(Qd * 0.45 + FVector(7.1, 0.0, 0.0), 3, 2.0, 0.5), FbmN(Qd * 0.45 + FVector(0.0, 3.3, 0.0), 3, 2.0, 0.5), FbmN(Qd * 0.45 + FVector(0.0, 0.0, 11.7), 3, 2.0, 0.5)) * 0.55;
					const double Ld = bCoast ? SmoothStep(Sea - 0.015, Sea + 0.015, FbmN(Qwd, OctavesFor(Lambda0, MinWavelengthCm, 7, 2.2), 2.2, 0.5) * 0.5 + 0.5 + Lie) : Land;
					const double Md = SmoothStep(MtnLo, MtnLo + 0.2, FbmN(Qd * 1.7 + FVector(31.0, 0.0, 0.0), 3, 2.0, 0.5) * 0.5 + 0.5) * Ld * MaskBy;
					if (!P.bRained) { return Md * BluntRange(Qwd * 40.0 / 1.6 + FVector(3.0, 71.0, 0.0), OctavesFor(RangeRidgeCm * 1.6, MtnFloorCm, 5, 2.1)); }
					return Md * FMath::Pow(ErodedRidged(Qwd * 40.0 + FVector(3.0, 71.0, 0.0), Dir, RangeOct, 14, 2.1, 0.5, 0.9, 0.65 * Md * P.ReliefCm / RangeRidgeCm, MountainErode, MTn.Widen, MTn.WideOctaves), 1.3);
				};
				const FVector T1 = FVector::CrossProduct(Dir, FMath::Abs(Dir.Z) < 0.9 ? FVector::ZAxisVector : FVector::XAxisVector).GetSafeNormal(), T2 = FVector::CrossProduct(Dir, T1);
				const double StepCm = 0.25 * MtnFloorCm, StepQ = StepCm * CS / R;
				// (Both sides: from here alone, over as far, it eased through the creases half as much; over twice as far, half a
				// ridge's wavelength, it left the way down tens of degrees out.)
				RangeGrad = (T1 * (RangeAt(Q + T1 * StepQ) - RangeAt(Q - T1 * StepQ)) + T2 * (RangeAt(Q + T2 * StepQ) - RangeAt(Q - T2 * StepQ))) * (0.65 * P.ReliefCm / (2.0 * StepCm));
			}
		}

		// ---- maria ----
		const double Maria = MariaAt(P, Dir);

		// Height in units of the relief (1 would be the relief itself; the tallest peaks stand at about 0.7).
		double H = Base * 0.35 + MtnMask * Mtn * 0.65;
		H *= (1.0 - 0.88 * Maria);
		Out.Mountain = (float)(MtnMask * Mtn);
		Out.MountainSlope = (FVector3f)RangeGrad;

		// ---- canyons: valley lines where a noise field crosses zero, cut into uplifted tablelands ----
		double Carve = 0.0, Wall = 0.0, River = 0.0, Banks = 0.0, BadZone = 0.0;
		FVector GTable;
		const double TableField = FbmND(Q * 1.1 + FVector(0.0, 23.0, 0.0), 3, 2.0, 0.5, GTable) * 0.5 + 0.5;
		// Canyons sets how much of the land is tableland (threshold), never the depth of the cut.
		const double TableLo = 0.68 - 0.2 * FMath::Clamp((double)P.Canyons, 0.0, 1.0);
		const double Tableland = SmoothStep(TableLo, TableLo + 0.1, TableField) * SmoothStep(0.08, 0.25, HN) * (1.0 - SmoothStep(0.15, 0.6, MtnMask * Mtn * 3.0)) * Land;
		const double CanyonZone = P.Canyons > 0.f ? Tableland : 0.0;
		// The mesas, buttes and the canyon floor's temples are islands in cells a third and a tenth of a canyon's width
		// (on an Earth-size world, 5.6 and 1.8 km).
		const double WidthCm = FMath::Max(P.CanyonWidthCm, 1.0);
		const double MesaCellCm = FMath::Max(0.35 * WidthCm, 2.0e5), ButteCellCm = FMath::Max(0.11 * WidthCm, 8.0e4);

		// ---- the escarpment: the plateau ends in a cliff, with mesas and buttes before it ----
		// The top three fifths of the uplift are a hard caprock over soft beds. Past the plateau's edge the cap has
		// been stripped back to a scarp, a sheer cliff over a talus apron whose line wanders and is scalloped, and in
		// front of it, over two canyon widths, the cap survives only as mesas and then buttes, fewer and smaller the
		// farther out: the Colorado Plateau's cliffs with Monument Valley before them. The distance to the edge comes
		// from the field's own gradient, so the scarp is as sharp wherever the field climbs slowly or fast.
		// Both the rim and the canyon already shape the individual beds below.
		// Fade out the old fixed-height staircase as those profiles take over.
		const FLedgeTune& RimTune = GLedgeTuneHere ? *GLedgeTuneHere : GLedgeTune;
		const FLinearColor RimCrust = SlonkSurface::Regime(P);
		const double Aridity = DryRock(P);
		const double Bedded = P.Canyons > 0.f ? FMath::Clamp(RimTune.Amount * RimTune.Formations, 0., 1.)
			* SmoothStep(0.2, 0.65, P.Strata) * (1. - RimCrust.R) * (1. - RimCrust.G) * (1. - RimCrust.B) : 0.;
		const double Layered = Bedded * Aridity;
		double Cap = 1.0, CapSide = 0.0, CapTop = 0.0, Foreland = 0.;
		if (P.Canyons > 0.f && Tableland > Least)
		{
			const double TablePerCm = 0.5 * 1.1 * CS * (GTable - Dir * FVector::DotProduct(GTable, Dir)).Size() / R;
			const double ScarpCm = 0.12 * WidthCm, RetreatCm = 2.0 * WidthCm;
			// The distance from the unwiggled rim. The wiggles below move it by at most 1.2 retreats and 0.6 of the
			// scarp's width (each noise kept under 1.2), the notches by 0.15 of a retreat: well inside the plateau the
			// cap is whole and well out in the foreland nothing is left, and neither needs the noises at all.
			const double Beyond0 = (TableLo + 0.07 - TableField) / FMath::Max(TablePerCm, 1e-15);
			if (Beyond0 < -(1.35 * RetreatCm + 1.0 * ScarpCm)) { Cap = 1.0; }
			else if (Beyond0 > 2.2 * RetreatCm + 1.6 * ScarpCm) { Cap = 0.0; }
			else
			{
				// The line wanders by half a retreat's width every few of them, is scalloped into bays and promontories a
				// retreat across, and crenellated finer again, so it never runs straight for long.
				// Use a broad rib for the load-bearing part of a layered cliff.
				// Fine crenellations alone can isolate a finger as tall as the plateau.
				const double RibCm = (0.6 + 0.57 * Layered) * ScarpCm;
				const double EdgeWigCm = RetreatCm * 0.5 * FbmN(QW * (Lambda0 / (2.5 * RetreatCm)) + FVector(13.0, 5.0, 71.0), OctavesFor(2.5 * RetreatCm, MinWavelengthCm, 3), 2.0, 0.5)
					+ RetreatCm * 0.3 * FbmN(QW * (Lambda0 / RetreatCm) + FVector(3.0, 37.0, 19.0), OctavesFor(RetreatCm, MinWavelengthCm, 3), 2.0, 0.5)
					+ RetreatCm * 0.06 * FbmN(QW * (Lambda0 / (0.2 * RetreatCm)) + FVector(41.0, 9.0, 2.0), OctavesFor(0.2 * RetreatCm, MinWavelengthCm, 3), 2.0, 0.55)
					+ ScarpCm * (0.5 - 0.15 * Layered) * FbmN(QW * (Lambda0 / RibCm) + FVector(7.0, 61.0, 23.0),
						OctavesFor(RibCm, MinWavelengthCm, 4), 2.0, 0.55 - 0.24 * Layered);
				// Re-entrants: where the gullies run off the plateau they have cut back into it, narrow notches a few
				// kilometres deep along the zero lines of a noise a quarter of a retreat across.
				const double Gully = FbmN(QW * (Lambda0 / (0.25 * RetreatCm)) + FVector(17.0, 3.0, 59.0), OctavesFor(0.25 * RetreatCm, MinWavelengthCm, 2), 2.0, 0.5);
				// Round the narrow head of a cut and let it open into a broader cove.
				const double Slot = FMath::Pow(FMath::Max(1.0 - FMath::Abs(Gully) * 2.0, 0.0), 3.0);
				const double Cove = 0.79 * (1. - SmoothStep(0., 0.34, FMath::Abs(Gully)));
				const double NotchCm = RetreatCm * 0.15 * FMath::Lerp(Slot, Cove, Layered);
				// How far out from the rim, cm (negative on the plateau).
				const double Beyond = Beyond0 + EdgeWigCm + NotchCm;
				const double Rim = Beyond / ScarpCm;
				if (Beyond > 0. || (Layered > 0. && Rim > -0.38))
				{
					Cap = ScarpProfile(Rim, CapSide);
					// A narrow spur can be part of the continuous rim. Widen the
					// upper slope here too, before taking the union with the islands.
					// Closely spaced joints retreat farther into the cap than intact
					// beds. The loose apron still terminates at the old foot.
					if (Layered > 0. && Rim < 1.)
					{
						const FVector BedPos = Dir * (R / ScarpCm) + P.Seed * 2.82;
						const double Strength = SmoothStep(-0.36, 0.32, Fbm(BedPos * 1.8, 3));
						const double Joint = Fbm(BedPos * 4.7 + FVector(11., 23., 7.), 2);
						const double Cleft = (1. - SmoothStep(0.012, 0.19, FMath::Abs(Joint))) * (1. - 0.63 * Strength);
						// A weak seam erodes at the exposed rim. Keep it shallow
						// behind the lip, where it would otherwise drill into the top.
						const double Crest = -0.035 - 0.095 * (1. - Strength) - 0.06 * Cleft;
						// A buttress projects furthest at its foot. Cutting back the
						// crest and pushing out the toe are independent of the bed above.
						const double Rib = SmoothStep(-0.24, 0.35, Joint + 0.32 * Strength);
						const double Toe = 0.235 + 0.09 * (1. - Strength) + 0.115 * Rib;
						const double Fill = 0.28 + 0.11 * Strength;
						double ApronSide;
						// Continue the same fracture down through the resistant beds,
						// narrowing toward the top and filling out at the toe.
						const double Recess = Cleft * (1. - SmoothStep(0.18, 0.86, Rim))
							* SmoothStep(-0.38, -0.05, Rim);
						// Displace the middle of the cliff even where a hard bed has
						// resisted the cut at its lip. Keep the join to the plain fixed.
						const double Face = SmoothStep(-0.37, -0.03, Rim) * (1. - SmoothStep(0.32, 0.99, Rim));
						const double Break = (0.055 * (0.45 - Rib) + 0.045 * Cleft) * Face
							* (1. - SmoothStep(0.04 * ScarpCm, 0.21 * ScarpCm, MinWavelengthCm));
						const double WornCap = SlonkSurface::CliffProfile(Rim + 0.083 * Recess + Break, Crest, Toe, 1., Fill, ApronSide);
						Cap = FMath::Lerp(Cap, WornCap, Layered);
						CapSide = FMath::Lerp(CapSide, ApronSide, Layered);
					}
					const double Retreat = (Beyond - ScarpCm) / RetreatCm;
					if (Retreat < 1.0)
					{
						// Mesas nearer the scarp, buttes out to the zone's edge; each once the mesh can carry it.
						double Side = 0.0;
						if (MinWavelengthCm < MesaCellCm * 0.5)
						{
							// The outline lobed by a noise a third of the cell across, a tenth of a cell deep.
							const double Wig = 0.1 * FbmN(Dir * (R / (0.3 * MesaCellCm)) + P.Seed * 1.3, OctavesFor(0.3 * MesaCellCm, MinWavelengthCm, 3), 2.0, 0.5);
							// Faded in over the octave of detail they appear at, so a chunk that splits does not raise them whole.
							const double M = Outlier(Dir * (R / MesaCellCm) + P.Seed * 1.7, Dir, Retreat, 0.7, 0.45, Wig, Side, Layered) * SmoothStep(0.5 * MesaCellCm, 0.25 * MesaCellCm, MinWavelengthCm);
							if (M > Cap) { CapSide = FMath::Lerp(CapSide, Side, SmoothStep(0.0, 0.05, M - Cap)); Cap = M; }
						}
						if (MinWavelengthCm < ButteCellCm * 0.5)
						{
							const double Wig = 0.14 * FbmN(Dir * (R / (0.3 * ButteCellCm)) + P.Seed * 2.9, OctavesFor(0.3 * ButteCellCm, MinWavelengthCm, 3), 2.0, 0.5);
							const double B = Outlier(Dir * (R / ButteCellCm) + P.Seed * 2.3, Dir, Retreat, 1.0, 0.25, Wig, Side, Layered) * SmoothStep(0.5 * ButteCellCm, 0.25 * ButteCellCm, MinWavelengthCm);
							if (B > Cap) { CapSide = FMath::Lerp(CapSide, Side, SmoothStep(0.0, 0.05, B - Cap)); Cap = B; }
						}
					}
					// A kilometre-high butte can rise several metres per horizontal
					// metre. Shape the whole cap here, before measuring its slope.
					// These broad benches survive when the finer beds are filtered out.
					if (Cap > 0. && Cap < 1. && Bedded > 0.)
					{
						const double Bedding = Fbm(Dir * (R / MesaCellCm * 1.8) + P.Seed * 3.75, 3);
						const double Split = Fbm(Dir * (R / ButteCellCm * 3.4) + P.Seed * 7.1, 3);
						// Two scales of retreat. Joints persist across the face,
						// but recesses widen where adjacent beds have broken away.
						const double JointCm = FMath::Max(42000., 0.12 * ButteCellCm);
						const FVector BlockPos = Dir * (R / JointCm) + P.Seed * 1.28;
						const double Joints = Fbm(BlockPos, 3);
						const double Alcove = SmoothStep(0.03, 0.46, -Split + 0.62 * Joints);
						double MoistCap = Cap;
						if (Aridity < 1.)
						{
							const double Level = Cap + (0.24 * Bedding + 0.27 * Split + 0.12 * Joints
								- 0.15 * Alcove) * Cap * (1. - Cap);
							// Weights sum to one, keeping the top and foot fixed. The
							// soft lower beds retreat further than the hard crown.
							const double Profile = 0.12 * SmoothStep(0.035, 0.14, Level)
								+ 0.18 * SmoothStep(0.21, 0.31, Level)
								+ 0.15 * SmoothStep(0.36, 0.46, Level)
								+ 0.32 * SmoothStep(0.51, 0.69, Level)
								+ 0.23 * SmoothStep(0.81, 0.98, Level);
							const double Exposure = SmoothStep(-0.34, 0.29, Bedding + 0.8 * Split);
							MoistCap = FMath::Lerp(Cap, Profile, Bedded * (0.39 + 0.49 * Exposure) * (1. - 0.65 * Alcove));
						}
						if (Aridity > 0.)
						{
							// Keep the crest and base fixed. The maximum displacement migrates
							// down the face as a cleft widens into a fan of fallen material.
							const double Fan = SmoothStep(0.04, 0.39, Joints - 0.43 * Split);
							const double Offset = 0.34 * Bedding + 0.36 * Split + 0.14 * Joints
								- 0.33 * Alcove + 0.32 * Fan * (1. - Cap);
							const double Level = Cap + FMath::Clamp(Offset, -0.86, 0.86) * Cap * (1. - Cap);
							// Let a resistant bed pinch out across an alcove. Broader contacts
							// reduce alternating dark and light ribs on the steepest faces.
							const double SplitAt = 0.63 + 0.09 * Split;
							const double Parting = SmoothStep(-0.18, 0.34, Bedding - Split + 0.4 * Joints);
							const double Upper = FMath::Lerp(SmoothStep(0.49, 0.98, Level),
								0.57 * SmoothStep(0.47, SplitAt, Level) + 0.43 * SmoothStep(SplitAt + 0.075, 0.99, Level), Parting);
							const double Lower = 0.12 * SmoothStep(0.015, 0.16, Level)
								+ 0.18 * SmoothStep(0.17, 0.34, Level) + 0.15 * SmoothStep(0.32, 0.49, Level);
							const double Profile = FMath::Lerp(Lower, 0.45 * SmoothStep(0., 0.49, Level), Parting)
								+ 0.55 * Upper;
							const double Exposure = SmoothStep(-0.34, 0.29, Bedding + 0.8 * Split);
							Cap = FMath::Lerp(Cap, Profile, Bedded * (0.32 + 0.43 * Exposure) * (1. - 0.65 * Alcove));
							// Soften shallow enclosed hollows, retaining the deeper slots.
							Cap += Bedded * 0.82 * (1. - Cap) * SmoothStep(0.69, 0.96, Cap);
						}
						if (Aridity < 1.) { Cap = FMath::Lerp(MoistCap, Cap, Aridity); }
					}
					// The islands' tops are the bare caprock.
					CapTop = SmoothStep(0.9, 1.0, Cap) * (Rim < 0. ? SmoothStep(-0.38, 0., Rim) * Layered : 1.);
					// The soft beds bared under the cap near the scarp: badlands, where it is dry enough (the biome below).
					// Both weighed by the tableland, as the wall is, so they fade with it instead of ending at its contour.
					const double Province = SmoothStep(0.05, 0.3, Tableland);
					CapTop *= Province;
					Foreland = (1. - SmoothStep(0.44, 1., Retreat)) * Province;
					BadZone = (1.0 - SmoothStep(0.05, 0.3, Retreat)) * (1.0 - Cap) * Province;
				}
			}
		}
		// The plateau rises a quarter of the relief (2.3 km on an Earth) so a canyon has something to cut into; the
		// cap is its top three fifths, the soft beds' two fifths stay under the scarp and its islands.
		H += Tableland * 0.25 * FMath::Max(P.Canyons, 0.3f) * (0.4 + 0.6 * Cap);
		if (CanyonZone > Least)
		{
			const double F = 5.0; // one valley line per ~400 km on an Earth-size world
			const double CellCm = Lambda0 / F;
			// The canyon's width in the trunk field's units. |n| < HalfWidth is inside, with n measured as the
			// distance to the line at the rate the noise climbs on average, 1.5 per unit.
			const double Wn = WidthCm / CellCm;
			const double HalfWidth = Wn * 0.5 * 1.5;
			const FVector Q1 = QW * F + FVector(57.0, 0.0, 0.0);
			// Incised meanders: where a slow field says the river wandered across a plain before the plateau rose
			// under it, the line loops every few widths, about a width to either side (seldom on a world that never
			// had rivers). Two octaves of a warp of the field's domain, its Jacobian carried along so the distance
			// below stays true and the canyon keeps its width round the bends.
			const double MeanderAmt = SmoothStep(0.4, 0.6, FbmN(QW * F * 2.0 + FVector(7.0, 41.0, 3.0), 2, 2.0, 0.5) * 0.5 + 0.5) * (P.bAirless ? 0.3 : 1.0);
			FVector G1;
			double N1;
			if (MeanderAmt > 0.0)
			{
				const double K1 = 1.0 / (5.0 * Wn), K2 = 1.0 / (2.0 * Wn);
				const double A1 = 1.4 * Wn * MeanderAmt, A2 = 0.45 * Wn * MeanderAmt;
				FVector Gx1, Gy1, Gz1, Gx2, Gy2, Gz2, Gn;
				const FVector Warp = FVector(PerlinD(Q1 * K1 + FVector(3.1, 0.0, 0.0), Gx1), PerlinD(Q1 * K1 + FVector(0.0, 7.7, 0.0), Gy1), PerlinD(Q1 * K1 + FVector(0.0, 0.0, 5.3), Gz1)) * A1
					+ FVector(PerlinD(Q1 * K2 + FVector(1.9, 4.4, 0.0), Gx2), PerlinD(Q1 * K2 + FVector(8.8, 0.0, 2.6), Gy2), PerlinD(Q1 * K2 + FVector(0.0, 6.1, 9.9), Gz2)) * A2;
				N1 = PerlinD(Q1 + Warp, Gn);
				// d/dQ1 of n(Q1 + Warp(Q1)): Gn plus each of Gn's components times that component of the warp's slope.
				G1 = Gn + (Gx1 * Gn.X + Gy1 * Gn.Y + Gz1 * Gn.Z) * (A1 * K1) + (Gx2 * Gn.X + Gy2 * Gn.Y + Gz2 * Gn.Z) * (A2 * K2);
			}
			else
			{
				N1 = PerlinD(Q1, G1);
			}
			// The distance to the line, from the value over the gradient across the ground. (The continents' own warp,
			// QW, is left out of the gradient: it stretches the width locally by up to about half, a variety of its own.)
			const double Line = N1 / FMath::Max((G1 - Dir * FVector::DotProduct(G1, Dir)).Size(), 0.25) * 1.5;
			// The width wanders along the canyon: narrows, and broad reaches where the walls stand back.
			const double WidthMod = 0.7 + 0.6 * SmoothStep(0.25, 0.75, FbmN(QW * F * 4.0 + FVector(0.0, 13.0, 29.0), 2, 2.0, 0.5) * 0.5 + 0.5);
			// Rough the line with finer noise so the walls are not glass smooth.
			const double Wig = FbmN(QW * F * 9.0 + FVector(3.0, 5.0, 7.0), OctavesFor(CellCm / 9.0, MinWavelengthCm, 5), 2.0, 0.5);
			// Finer wiggle (about 8 km down to 500 m) so the cliff lines are scalloped and gullied, not ruled.
			const double Wig2 = FbmN(QW * F * 48.0 + FVector(11.0, 2.0, 9.0), OctavesFor(CellCm / 48.0, MinWavelengthCm, 5), 2.0, 0.55);
			// And finer again (2 km down), so the floor edge and the side canyons wander by hundreds of metres.
			const double Wig3 = FbmN(QW * F * 200.0 + FVector(5.0, 23.0, 1.0), OctavesFor(CellCm / 200.0, MinWavelengthCm, 4), 2.0, 0.5);
			const double V0 = FMath::Abs(Line / WidthMod + 0.18 * HalfWidth * Wig + 0.3 * HalfWidth * Wig2 + 0.08 * HalfWidth * Wig3);
			// Fluting: noise from 200 m down to the cell moves the wall line in and out, so the cliffs stand in
			// buttresses and alcoves instead of ruled faces. It is keyed to the coarse position across the wall as
			// well as along it, so each stratum weathers to its own pattern.
			const double T0 = FMath::Clamp((V0 - HalfWidth * 0.65) / (HalfWidth * 0.35), 0.0, 1.0);
			const double F3 = CellCm / (RefineStartCm * 2.0);
			const double Flute = FbmN(QW * F * F3 + FVector(T0 * 0.8, 0.0, 13.0), OctavesFor(RefineStartCm * 2.0, MinWavelengthCm, 10), 2.0, 0.58);
			// About fifteen metres at the 400 m wavelength on an Earth-size canyon, a metre at 3 m.
			const double V = FMath::Abs(V0 + 0.0045 * HalfWidth * Flute * (0.3 + T0));
			// Main canyon: flat floor, then the wall climbs through the outer third of the half-width as a
			// staircase of benches and cliffs (the strata), each bench a little narrower than the last so the
			// profile opens upward like a real cut.
			// The wall profile is a stack of eight strata of hashed thickness; hard layers stand as cliffs,
			// soft ones slump into scree slopes, and a slow noise along the canyon shifts the whole stack so the
			// benches wander rather than run level for a hundred kilometres.
			const double Shift = 0.1 * FbmN(QW * F * 20.0 + FVector(29.0, 7.0, 3.0), 3, 2.0, 0.5);
			const double T = FMath::Clamp((V - HalfWidth * 0.65) / (HalfWidth * 0.35) + Shift, 0.0, 1.0);
			// Two slow noises along the canyon (about 3 km and 1.5 km on an Earth); each stratum takes its own
			// mix of them as a lateral shift, so the benches vary in width independently instead of running as
			// parallel ledges.
			const double Sh1 = FbmN(QW * F * 120.0 + FVector(2.0, 61.0, 17.0), OctavesFor(CellCm / 120.0, MinWavelengthCm, 3), 2.0, 0.5);
			const double Sh2 = FbmN(QW * F * 250.0 + FVector(43.0, 3.0, 29.0), OctavesFor(CellCm / 250.0, MinWavelengthCm, 3), 2.0, 0.5);
			const FLedgeTune& CanyonTune = GLedgeTuneHere ? *GLedgeTuneHere : GLedgeTune;
			const FLinearColor Crust = SlonkSurface::Regime(P);
			const double Beds = CanyonTune.Amount * CanyonTune.Formations * SmoothStep(0.2, 0.6, P.Strata)
				* (1. - Crust.R) * (1. - Crust.G) * (1. - Crust.B);
			auto StairAt = [&](double Tt, float& StratumOut) -> double
			{
				const int32 Layers = 8;
				double Thick[8], Total = 0.0;
				for (int32 L = 0; L < Layers; ++L) { Thick[L] = 0.5 + ((Hash3(L * 7 + 1, 13, (int64)(P.Seed.X * 10.0)) & 255) / 255.0) * 1.2; Total += Thick[L]; }
				// Redistribute the horizontal run of each bed, keeping the original
				// vertical thickness. Shared boundaries avoid a jump when two
				// independently shifted strata would overlap or leave a gap.
				if (Beds > 0.)
				{
					if (Tt <= 0.) { StratumOut = 0.f; return 0.; }
					if (Tt >= 1.) { StratumOut = 0.999f; return 1.; }
					double Span[8], Sum = 0.;
					const double Bend = 4. * Tt * (1. - Tt);
					// Alternate projecting ribs and recesses along the same wall.
					// Bend pins the river floor and the rim at their original heights.
					const double OffsetCm = FMath::Clamp(0.041 * WidthCm, 35000., 115000.);
					const double Show = Layered * (1. - SmoothStep(0.16 * OffsetCm, OffsetCm, MinWavelengthCm));
					double Recess = 0.;
					if (Show > 0.)
					{
						const FVector Face = Dir * (R / OffsetCm) + P.Seed * 3.2;
						const double Joint = Perlin(Face) + 0.21 * Perlin(Face * 2.7 + FVector(7., 1., 32.));
						const double Rib = SmoothStep(0.03, 0.38, FMath::Abs(Joint + 0.17 * Sh2));
						Recess = Show * (0.026 * (Rib - 0.54) + 0.018 * Joint);
					}
					const double Retreat = FMath::Clamp(Tt + Beds * Bend * (0.039 * Sh2 + 0.026 * Flute + Recess), 0., 1.);
					for (int32 L = 0; L < Layers; ++L)
					{
						const uint32 Hs = Hash3(5 * L + 7, 43, 63);
						const double Offset = ((Hs & 255) / 127.5 - 1.) * Sh1 + (((Hs >> 8) & 255) / 127.5 - 1.) * Sh2;
						Span[L] = Thick[L] * (1. + Beds * FMath::Clamp(1.48 * Offset, -0.65, 0.85));
						Sum += Span[L];
					}
					double From = 0., Below = 0.;
					for (int32 L = 0; L < Layers; ++L)
					{
						if (Retreat * Sum <= From + Span[L] || L == Layers - 1)
						{
							const double Fr = FMath::Clamp((Retreat * Sum - From) / Span[L], 0., 1.);
							const double Hard = StratumHardness(P, (float)L / Layers);
							const double Break = SmoothStep(-0.18, 0.34, Flute + 0.47 * Sh2 + 0.22 * Sh1);
							const double Rise = SlonkSurface::BeddedRise(Fr, Hard * P.Strata, Break);
							StratumOut = (float)((L + Fr) / Layers);
							return (Below + Thick[L] * Rise) / Total;
						}
						Below += Thick[L];
						From += Span[L];
					}
				}
				double Acc = 0.0, Y = 0.0;
				for (int32 L = 0; L < Layers; ++L)
				{
					const double Th = Thick[L] / Total;
					const double Hard = StratumHardness(P, (float)L / Layers);
					const double A = ((Hash3(L * 5 + 3, 41, 7) & 255) / 127.5 - 1.0), B = ((Hash3(L * 11 + 5, 53, 9) & 255) / 127.5 - 1.0);
					// The shift fades out at the floor and at the rim: left on at the rim it uncut the top bed short of it
					// and so lowered the whole plateau by a patchy fraction of the depth, far from any canyon.
					const double Tl = Tt + 0.06 * (A * Sh1 + B * Sh2) * SmoothStep(0.0, 0.1, Tt) * (1.0 - SmoothStep(0.9, 1.0, Tt));
					if (Tl >= Acc + Th) { Y += Th; Acc += Th; continue; }
					if (Tl > Acc)
					{
						const double Fr = (Tl - Acc) / Th;
						// Hard layer: bench then sheer cliff. Soft layer: an even slope.
						Y += Th * FMath::Lerp(Fr, FMath::Pow(Fr, 1.0 + 8.0 * P.Strata), Hard);
						StratumOut = (float)((L + Fr) / Layers);
					}
					else { StratumOut = (float)((double)L / Layers); }
					break;
				}
				return FMath::Clamp(Y, 0.0, 1.0);
			};
			float StratumMain = 0.f, StratumTrib = 0.f;
			const double Stair = StairAt(T, StratumMain);
			Out.Stratum = StratumMain;
			double Main = 1.0 - (P.Strata > 0.f ? Stair * 0.85 + T * 0.15 : SmoothStep(0.0, 1.0, T));
			// Temples: mesas standing on the floor of the broad reaches, the walls' last remnants as they retreat,
			// thickest by the walls and gone before the gorge, their tops a fifth of the depth under the rim.
			if (MinWavelengthCm < MesaCellCm * 0.5)
			{
				const double Retreat = (HalfWidth * 0.62 - V) / (HalfWidth * 0.4);
				if (Retreat > -0.25 && Retreat < 1.0)
				{
					double Side = 0.0;
					// Faded in at the wall's foot (cut off there, a temple ended in a step down the lower wall) and over
					// the octave of detail it appears at.
					const double Erosion = Aridity * FMath::Clamp(Beds, 0., 1.);
					const double TempleOffset = Erosion * 0.085 * FbmN(Dir * (R / (0.3 * MesaCellCm)) + P.Seed * 2.4,
						OctavesFor(0.3 * MesaCellCm, MinWavelengthCm, 3), 2., 0.5);
					const double Temple = Outlier(Dir * (R / MesaCellCm) + P.Seed * 3.9, Dir, FMath::Max(Retreat, 0.0), 0.9, 0.5, TempleOffset, Side, Erosion)
						* SmoothStep(-0.25, 0.0, Retreat) * SmoothStep(0.5 * MesaCellCm, 0.25 * MesaCellCm, MinWavelengthCm);
					const double Raised = 1.0 - 0.8 * Temple;
					// The bed on a temple's flank is the one the canyon's wall shows at that height.
					if (Raised < Main) { Main = Raised; Out.Stratum = (float)FMath::Clamp(1.0 - Main, 0.0, 0.999); }
				}
			}
			// Inner gorge: a narrow slot down the middle of the floor, a quarter of the depth again.
			const double Gorge = (1.0 - SmoothStep(HalfWidth * 0.08, HalfWidth * 0.2, V)) * 0.25;
			// Side canyons: a second line set, one about every three fifths of a width along the trunk on any world,
			// three twentieths of its width at the mouth and four fifths of its depth, cut into the walls and the
			// plateau beside the canyon. Each reaches a little past the rim, up to three quarters of a width,
			// narrowing to two fifths and its floor climbing toward its head, where it ends in an amphitheatre. Its
			// distance is measured as the trunk's is, so each keeps its width. Lines that run along the canyon
			// rather than into it are held back by the angle between the two fields' gradients across the ground
			// (the trunk's through its meanders); kept short, what is left of them stays on the walls.
			double Trib = 0.0;
			{
				const double Spacing = 0.6 * Wn;
				// How far each reaches into the plateau varies along the trunk, so the heads do not line up.
				const double ReachEnd = HalfWidth * (1.3 + 1.2 * (FbmN(QW * F * 30.0 + FVector(0.0, 0.0, 41.0), 2, 2.0, 0.5) * 0.5 + 0.5));
				const double Reach = 1.0 - SmoothStep(ReachEnd, ReachEnd + HalfWidth * 0.3, V0);
				if (Reach > 0.0)
				{
					FVector G2;
					const double N2 = PerlinD(Q1 * (1.0 / Spacing) + FVector(0.0, 91.0, 0.0), G2);
					const FVector G1t = G1 - Dir * FVector::DotProduct(G1, Dir), G2t = G2 - Dir * FVector::DotProduct(G2, Dir);
					const double G1n = G1t.Size(), G2n = G2t.Size();
					const double CosAng = FMath::Abs(FVector::DotProduct(G1t, G2t)) / (G1n * G2n + 1e-12);
					// Where the side canyon dies out against the trunk the angle
					// alone can leave a kilometre-long planar cliff, even at T2=0.
					// Break up that face without moving the wet channel network.
					const double RibCm = FMath::Clamp(0.019 * WidthCm, 18000., 63000.);
					const double Strength = Layered * (1. - SmoothStep(0.08, 0.2, P.Moisture))
						* (1. - SmoothStep(0.20 * RibCm, RibCm, MinWavelengthCm));
					double Rib = 0.;
					if (Strength > 0. && CosAng > 0.21 && CosAng < 0.99)
					{
						const FVector Joint = Dir * (R / RibCm) + P.Seed * 6.24;
						Rib = Perlin(Joint) + 0.29 * Perlin(Joint * 2.63 + FVector(19., 7., 4.));
					}
					const double Across = SlonkSurface::TributaryExposure(CosAng, Rib, Strength);
					const double Head = SmoothStep(HalfWidth * 0.9, ReachEnd, V0);
					// Half-width in the side field's units, at the trunk's rate of 1.5 per unit.
					const double HWt = 0.19 * (1.0 - 0.6 * Head);
					const double Lt = N2 / FMath::Max(G2n, 0.25) * 1.5;
					const double V2 = FMath::Abs(Lt + 0.5 * HWt * Wig2 + 0.3 * HWt * Wig3 + 0.0045 * HWt * Flute * 0.6);
					const double T2 = FMath::Clamp((V2 - HWt * 0.5) / (HWt * 0.5) + Shift, 0.0, 1.0);
					const double StairT = StairAt(T2, StratumTrib);
					const double Profile = 1.0 - (P.Strata > 0.f ? StairT * 0.85 + T2 * 0.15 : SmoothStep(0.0, 1.0, T2));
					Trib = Profile * 0.8 * (1.0 - 0.6 * Head) * Reach * Across;
					if (Trib > Main) { Out.Stratum = StratumTrib; }
				}
			}
			// Depth varies along the canyon so it opens and narrows.
			const double Along = 0.75 + 0.25 * (FbmN(QW * 3.0 + FVector(19.0, 0.0, 0.0), 3, 2.0, 0.5) * 0.5 + 0.5);
			Carve = (FMath::Max(Main, Trib) + Gorge) * CanyonZone * Along;
			// The river: down the middle of the inner gorge with a meander of its own, 140 m wide on an Earth-size
			// canyon, with a strip of wetter ground along its banks. Dry worlds and airless ones have none.
			if (!P.bAirless && P.Moisture > 0.2f)
			{
				// Bends every couple of kilometres on an Earth-size gorge, swinging a few hundred metres.
				const double Meander = FbmN(QW * F * 150.0 + FVector(0.0, 0.0, 77.0), OctavesFor(CellCm / 150.0, MinWavelengthCm, 4), 2.0, 0.55);
				const double Vr = FMath::Abs(V + 0.07 * HalfWidth * Meander);
				const double GorgeFloor = 1.0 - SmoothStep(HalfWidth * 0.05, HalfWidth * 0.09, V);
				River = (1.0 - SmoothStep(HalfWidth * 0.02, HalfWidth * 0.03, Vr)) * GorgeFloor * CanyonZone;
				Banks = (1.0 - SmoothStep(HalfWidth * 0.03, HalfWidth * 0.08, Vr)) * GorgeFloor * CanyonZone;
			}
			// The wall band: everything between the rim and the floor.
			Wall = SmoothStep(0.02, 0.12, Carve) * (1.0 - SmoothStep(0.88, 0.98, Carve));
		}
		// The scarp's and the islands' flanks are wall too. The bed
		// at each height is the one a canyon's wall shows there, counting down from the top of the cap as the
		// canyon's count down from its rim.
		const double ScarpWall = CapSide * SmoothStep(0.05, 0.3, Tableland);
		if (ScarpWall > Wall)
		{
			Wall = ScarpWall;
			const double CapCm = Tableland * 0.25 * FMath::Max(P.Canyons, 0.3f) * 0.6 * P.ReliefCm;
			Out.Stratum = (float)FMath::Clamp(1.0 - (1.0 - Cap) * CapCm / FMath::Max(P.CanyonDepthCm, 1.0), 0.0, 0.999);
		}
		const double CanyonUnits = P.CanyonDepthCm / FMath::Max(P.ReliefCm, 1.0);
		// Never cut below sea level: keep a twentieth of the plateau height under the floor.
		const double Cut = FMath::Min(Carve * CanyonUnits, H * 0.95);
		H -= Cut;
		// River bed nine metres under the gorge floor; the water stands three metres under it.
		const double RiverBedCm = 900.0, RiverSurfaceCm = 300.0;
		H -= River * RiverBedCm / FMath::Max(P.ReliefCm, 1.0);

		// ---- strata: terraces on the canyon walls and steep rock ----
		// (From nothing where no rain has roughened the ground, as the ranges and the tablelands: a hundredth of a Mars's strata is some metres.)
		if (P.Strata > 0.f && Wall > 10.0 * Least)
		{
			const double Step = CanyonUnits / 6.0;
			if (Step > 1e-9)
			{
				// Each stratum: a bench, then a cliff. Strata sets how sheer the cliff is.
				const double K = FMath::Floor(H / Step);
				const double Frac = H / Step - K;
				const double Shaped = FMath::Pow(Frac, 2.0 + 6.0 * P.Strata);
				const double Terraced = (K + Shaped) * Step;
				H = FMath::Lerp(H, Terraced, 0.85 * FMath::Min(Wall, 1.0) * (1. - Layered));
			}
		}

		// ---- craters ----
		// (StampH: of them, those too small for the land model's cells to have, for the land shaped by its water, below.)
		double CraterShade = 0.0, StampH = 0.0;
		// (And the cracks an icy moon's plumes come out of, whose ground has kept none.)
		const SlonkPlumes::FCut Tide = SlonkPlumes::CutAt(P, Dir, MinWavelengthCm);
		H += Tide.Cm / FMath::Max(P.ReliefCm, 1.0);
		// (Before them, the hollows its rain has eaten in the low ground about its poles.)
		if (P.PolarSeas > 0.f) { H -= PitsAt(P, Dir, MinWavelengthCm) * (1.0 - SmoothStep(0.04, 0.2, MtnMask * Mtn)) * (1.0 - SmoothStep(0.05, 0.3, Tableland)) / FMath::Max(P.ReliefCm, 1.0); }
		if (P.Volcanic > 0.f && !P.bRained)
		{
			double Bare = 0.0;
			H += LavaAt(P, Dir, MinWavelengthCm, 0.0, Bare) / FMath::Max(P.ReliefCm, 1.0);
		}
		if (P.Craters > 0.f && !P.bRained)
		{
			const FImpacts Hit = ImpactsAt(P, Dir, MinWavelengthCm, 0.0, FMath::Min(Maria * 1.25, 1.0));
			H += Hit.Cm * (1.0 - Tide.Young) / FMath::Max(P.ReliefCm, 1.0);
			CraterShade = Hit.Bright * (1.0 - Tide.Young);
		}
		else if (P.Craters > 0.f)
		{
			const FVector QC = Dir * P.CraterScale + P.Seed * 0.31;
			// Six scales: on a moon the first is 400 km basins, the last 1 km bowls that only the near chunks carry.
			const double Scales[6] = { 1.5, 5.0, 15.0, 45.0, 135.0, 405.0 };
			const double Gates[6] = { 0.78, 0.62, 0.55, 0.5, 0.45, 0.42 };
			const double Amps[6] = { 0.5, 0.25, 0.12, 0.06, 0.03, 0.015 };
			double CraterH = 0.0;
			for (int32 i = 0; i < 6; ++i)
			{
				const double CellCm = R / (P.CraterScale * Scales[i]);
				if (MinWavelengthCm > 0.0 && CellCm * 0.3 < MinWavelengthCm) { break; }
				const FCraterHit Hit = NearestCrater(QC * Scales[i] + FVector(i * 7.3, i * 2.1, i * 5.7), Gates[i]);
				const double Prof = CraterProfile(Hit);
				CraterH += Prof * Amps[i] * (1.0 - 0.7 * Maria);
				if (P.Land.IsValid() && P.Land->N > 0) { StampH += Prof * Amps[i] * (1.0 - 0.7 * Maria) * (1.0 - SmoothStep(1.0, 4.0, CellCm / (0.5 * UE_DOUBLE_PI * R / P.Land->N))); }
				CraterShade = FMath::Max(CraterShade, FMath::Abs(Prof) * 2.0);
			}
			H += CraterH * 0.35 * P.Craters;
		}

		// ---- lineae: the long cracks of an icy crust, a trough between a pair of ridges, stained inside ----
		double Linea = 0.0;
		if (P.Lineae > 0.f)
		{
			// Three line sets at 3, 8 and 20 cycles round the globe (1,500, 600 and 250 km apart on a Europa), bands
			// 10, 6 and 3 km wide with ridges along their edges and a trough down the middle, bent by the domain
			// warp and a finer wiggle so none runs straight. The band stays a small fraction of its noise cell, or
			// the lines merge into a stain over everything.
			// A zero set covers a strip about twice the band width per noise cell, so even narrow bands cover a lot;
			// a slow gate keeps whole regions clear, as Europa's lineae crowd some provinces and skip others.
			const double Scales[3] = { 3.0, 8.0, 20.0 };
			const double Bands[3] = { 6.0e5, 3.0e5, 1.5e5 };
			const double RidgeCm[3] = { 1.5e4, 8.0e3, 4.0e3 };
			const double Gate = SmoothStep(0.42, 0.58, FbmN(QW * 1.7 + FVector(3.0, 47.0, 5.0), 2, 2.0, 0.5) * 0.5 + 0.5);
			for (int32 i = 0; i < 3 && Gate > 0.001; ++i)
			{
				// The mask is computed at every wavelength (a line is long even if it is narrow, and the feature
				// search samples coarsely); only the ridges wait for a mesh fine enough to carry them.
				const double BandCm = Bands[i];
				const double CellCm = Lambda0 / Scales[i];
				// Half the band in noise units: the noise climbs about 1.5 per cell off its zero line.
				const double W = 0.5 * BandCm / CellCm * 1.5;
				// The noise is squashed along one axis per set (from the seed), so its zero set runs as long arcs
				// across the globe along that axis instead of closing into loops a cell across.
				const FVector Ax = FVector(FMath::Sin(P.Seed.X * 0.37 + i * 2.1), FMath::Cos(P.Seed.Y * 0.53 + i * 1.3), FMath::Sin(P.Seed.Z * 0.29 + i * 0.7)).GetSafeNormal();
				const FVector Qs = QW - Ax * (FVector::DotProduct(QW, Ax) * 0.8);
				const double Wig = FbmN(QW * Scales[i] * 7.0 + FVector(23.0 + i * 9.0, 4.0, 61.0), OctavesFor(CellCm / 7.0, MinWavelengthCm, 4), 2.0, 0.5);
				const double V = FMath::Abs(Perlin(Qs * Scales[i] + FVector(31.0 * i, 0.0, 17.0 + i)) + 0.3 * W * Wig);
				const double T = FMath::Clamp(V / W, 0.0, 1.0);
				const double Ridge = SmoothStep(0.45, 0.7, T) * (1.0 - SmoothStep(0.8, 1.0, T));
				const double Trough = 1.0 - SmoothStep(0.0, 0.45, T);
				if (MinWavelengthCm <= BandCm) { H += (Ridge * RidgeCm[i] - Trough * RidgeCm[i] * 0.35) / FMath::Max(P.ReliefCm, 1.0) * P.Lineae * Gate * (1.0 - Tide.Young); }
				Linea = FMath::Max(Linea, (1.0 - SmoothStep(0.75, 1.0, T)) * Gate);
			}
		}

		// ---- hills: the last of the structure, from a few kilometres down to the refinement floor ----
		{
			const double DetailLambda = Lambda0 / 60.0;
			const int32 Oct = OctavesFor(DetailLambda, MinWavelengthCm, 8, 2.0);
			const double Rocky = FMath::Clamp(MtnMask * Mtn * 2.0 + Wall * 0.8 + Carve * 0.5 + (P.bAirless ? 0.3 : 0.0), 0.0, 1.0);
			// Rock keeps its roughness down the octaves, plains smooth out.
			const double D = FbmN(QW * 60.0 + FVector(0.0, 0.0, 41.0), Oct, 2.0, !P.bRained ? 0.42 : 0.5 + 0.12 * Rocky);
			// The gorge floor around the river stays level so the water does not climb the hills.
			const double HillAmp = (!P.bRained ? 0.012 * (1.0 - 0.7 * Maria) : 0.01 + 0.02 * Rocky) * (0.3 + 0.7 * Land) * (1.0 - Banks);
			H += D * HillAmp;
			// (On the ranges, none finer than the ridges' floor either: the gullies take their place.)
			if (P.bRained && MtnFloorCm > MinWavelengthCm && MtnMask * Mtn > 0.05)
			{
				const double Dc = FbmN(QW * 60.0 + FVector(0.0, 0.0, 41.0), OctavesFor(DetailLambda, MtnFloorCm, 8, 2.0), 2.0, 0.5 + 0.12 * Rocky);
				H -= (D - Dc) * HillAmp * SmoothStep(0.05, 0.3, MtnMask * Mtn);
			}
		}

		// ---- ocean floor ----
		double HeightCm;
		if (!P.bAirless && C < Sea + 0.015)
		{
			const double Shelf = SmoothStep(Sea + 0.015, Sea - 0.06, C);
			const double Floor = -P.OceanDepthCm * (0.08 + 0.92 * Shelf);
			const double LandCm = H * P.ReliefCm;
			// Blend the coast so the beach runs smoothly into the shelf.
			HeightCm = FMath::Lerp(Floor, LandCm, Land);
		}
		else
		{
			HeightCm = H * P.ReliefCm;
		}
		const double FieldCm = HeightCm;
		// What the world's water, ice and time have done to it, where it has a land model (LandModel.h), as smooth as the
		// sample is (a far chunk reads the cells' averages): before the sea and the biome are read off the height, so a
		// shallow raised above the sea is land, and the land worn keeps to its side of the coast.
		if (P.Land.IsValid() && P.Land->bAnyDelta)
		{
			// (Land the field puts above the sea is never worn below it, between the model's cells as at them: a cell's cut is
			// its whole cell's, and where within it the coast falls is the field's.)
			// (And the sea's bed off it never below three times the depth the field has there, as deep as the field at the shore itself
			// and three times that from four metres down, so it falls away from the shore as the land came to it: a low coast's cells
			// are worn down by tens and hundreds of metres, and by all of that at once the bed lay as deep right at the water's edge, a
			// cliff under the sea along most coasts, with no shallows over it and no surf.)
			const double Worn = HeightCm + P.Land->DeltaAt(Dir, MinWavelengthCm);
			HeightCm = P.bAirless ? Worn : FMath::Max(Worn, HeightCm >= 0.0 ? FMath::Min(HeightCm, 50.0) : HeightCm * (1.0 + 2.0 * SmoothStep(0.0, 400.0, -HeightCm)));
		}
		// The bed of a lake the wear let out (FLandModel::BedAt): what its rivers brought it while it stood buries the field's
		// finer hills under a plain at its level, as far as the bed lies (fading over a cell about its edge), and no gullies
		// or small valleys are cut in it; its river crosses that plain, not the hills of the bowl under it.
		double BedW = 0.0;
		if (P.Land.IsValid() && P.Land->BedRank.Num() > 0 && HeightCm > 0.0 && !P.bAirless)
		{
			double BedCm = 0.0;
			BedW = P.Land->BedAt(Dir, BedCm);
			if (BedW > 0.0) { HeightCm = FMath::Lerp(HeightCm, FMath::Max(BedCm, 0.0), BedW); }
		}
		// ---- the ranges' gullies: an erosion filter (after Rune Skovbo Johansen's, written from its description), each octave of
		// gullies running down the slope the range and the coarser octaves leave, fading where those crest or bottom out and
		// where the ground is level, in place of the ranges' finer ridges. Their depth a share of the relief by how much of
		// the land is a range; none on the field's own canyon floors; eased in over the field's first 100 m above the sea
		// (its own height, before the land model's change, so a change raises the land by itself everywhere); never under the
		// sea, nor by a lake more than half the land's height over it. Before the land model's valleys are cut, which shape what the gullies leave into their floodplains and walls
		// as they do any land (laid after them, the gullies stood up hundreds of metres at a narrow floodplain's edge, where
		// they faded in over a few tens of metres). Not where the small valleys are left out (FPlanetTerrainParams::
		// bSmallValleys): the carve fits the rivers to the land as the model has it, its copy without them. ----
		// (Nor where the land is shaped by its water (LandShape.h), which lays the ranges' own valleys. How much of it is had, how
		// much of that is ground rather than the model's water, and its height: none on the tablelands, whose canyons and
		// scarps the field cuts. Where a world is much cratered, those of its craters too small for the land model to have are struck
		// into it as into any land (a watery world's few, worn, its shaping wears away): left as the field has it, the land in each
		// stood hundreds of metres off the land about it, in a ring.)
		// (SoilOn: how far soil can lie on it, below: the same where a sample is too coarse to read that land, or it is not made, or
		// the far ranges stood bare and turned green at a line some 500 km off; and up to the water, not by how much of it is
		// ground there, or a rim of bare rock a cell wide stood round every lake in a rainy range.)
		double SnowDelivery = 0.;
		double Shaped = 0.0, ShapedGround = 0.0, ShapedCm = 0.0, SoilOn = 0.0;
		if (P.bSmallValleys && P.Detail.IsValid() && P.Detail->IsShaped() && HeightCm > 0.0 && !P.bAirless)
		{
			const double Free = 1.0 - SmoothStep(0.0, 0.3, Tableland);
			if (Free > 0.0)
			{
				ShapedCm = P.Detail->HeightAt(Dir, AskedWavelengthCm, Shaped, ShapedGround, 0., &SnowDelivery);
				SoilOn = Free * SmoothStep(0.0, 1000.0, HeightCm);
				Shaped *= Free;
			}
		}
		if (bGullies && P.bSmallValleys && P.bRained && MtnMask > 0.001 && HeightCm > 0.0 && Shaped < 0.9999)
		{
			const double Fade = (1.0 - FMath::Clamp(Banks, 0.0, 1.0)) * SmoothStep(0.0, 1.0e4, FieldCm) * (1.0 - BedW) * (1.0 - Shaped);
			const double Depth0 = MTn.Amp * MtnMask * 0.65 * P.ReliefCm * (1.0 - 0.88 * Maria) * Fade;
			if (Depth0 > 1.0)
			{
				// (The way the land falls: the range's. The valleys' walls, which the valleys leave as planes, have their own
				// below.)
				const double Sum = GullyFilter(Dir, R, RangeGrad, Depth0, MTn.First * RangeRidgeCm, MTn.Octaves, MinWavelengthCm, MTn, P.Seed * 2.3, 7919);
				// (Eased in over the ranges' fringe from where they start: at once, the land stood a few metres up or down
				// where the range's share came to a thousandth.)
				const double EaseIn = SmoothStep(0.001, 0.03, MtnMask);
				// (Where the snow lies by them: as deep in them as they are, a share of their depth, and as they show: out to
				// nothing as they fade, at the ranges' edge and on the plains, so the snow has no seam where they end.)
				Hollow = FMath::Clamp(-Sum / Depth0, -1.0, 1.0) * SmoothStep(1.0, 2000.0, Depth0) * EaseIn;
				double Change = Sum * EaseIn;
				// (By a lake of the land model's, no more than half the land's height over its water: cut under it, the lake
				// stood in the gullies by its shore, its arms hundreds of metres deep where the model has it dry. And under its
				// level no more than half its depth there: let go at once, the gullies cut their whole depth where the land came
				// down past the level, a cliff of a hundred metres and more along the lake's edge. Let go over three of its
				// shore's points out from its water (FLandModel::LakeHeldCut), not at the edge of its mask, some tens of metres
				// past its last point: there the gullies came in at their whole depth, a hundred metres and more under the lake's
				// level, beyond a smooth shelf where the land lay just over it. Their ridges as they are: standing up through its
				// level they make its shore, its headlands and islands and the bays between; held to half their height from the
				// level, every lake was a smooth blob.)
				if (Change < 0.0 && P.Land.IsValid() && P.Land->HasWater()) { Change = P.Land->LakeHeldCut(Dir, HeightCm, Change); }
				HeightCm = FMath::Max(HeightCm + Change, FMath::Min(HeightCm, 50.0));
			}
		}
		// ---- the land shaped by its water, in place of what the field has there, but where the model's own water holds the land
		// (a lake's bed is the field's). Before that water is laid: its rivers' valleys are cut into it and its lakes stand
		// against it as they would any land, so it meets their floodplains and shores without a step (laid over them after, its
		// cells' heights a hundred metres apart met a floodplain's edge up to 30 m off). ----
		const double UnshapedCm = HeightCm;
		double Settled = 0.0;
		if (Shaped > 0.0 && ShapedGround > 0.0)
		{
			// (Eased in over the first ten metres above the sea: its cells beside the shore stand partway to the land's height where
			// the coast runs between them, and it came in there at once, a step along every steep coast.)
			const double Take = Shaped * ShapedGround * SmoothStep(0.0, 1000.0, HeightCm);
			// (By a lake never under its level, as the ranges' gullies are not: the land here dips where the model's did not, and where
			// a valley ran under a lake's level within its reach, the lake raised a rim along it to hold its water, a wall.)
			const double StampCm = StampH * 0.35 * P.Craters * P.ReliefCm * SmoothStep(0.15, 0.4, (double)P.Craters);
			double Change = (FMath::Max(ShapedCm + StampCm, FMath::Min(HeightCm, 50.0)) - HeightCm) * Take;
			Settled = Take;
			// (On a rugged world, gullies finer than the tiles' cells down its hillsides, by the ranges' own filter: from some 600 m apart,
			// the steeper the hillside the deeper, and none where it is level.)
			if (P.Rugged > 0.f && AskedWavelengthCm < RuggedFirstCm)
			{
				// (Down the hillside as a whole, the land smoothed over some hundreds of metres: by the slope from one cell to the next, which
				// turns right round within some metres on a sharp rib, they stood up there in knife-edges metres high.)
				constexpr double Off = 2.0e4;
				const FVector East = FVector::CrossProduct(Dir, FMath::Abs(Dir.Z) < 0.9 ? FVector::ZAxisVector : FVector::XAxisVector).GetSafeNormal(), North = FVector::CrossProduct(Dir, East);
				double Cv0 = 0.0, CvE = 0.0, CvN = 0.0, Gd = 0.0;
				const double H0 = P.Detail->HeightAt(Dir, AskedWavelengthCm, Cv0, Gd, RuggedOverCm);
				const double He = P.Detail->HeightAt((Dir + East * (Off / R)).GetSafeNormal(), AskedWavelengthCm, CvE, Gd, RuggedOverCm), Hn = P.Detail->HeightAt((Dir + North * (Off / R)).GetSafeNormal(), AskedWavelengthCm, CvN, Gd, RuggedOverCm);
				const FVector Lean = (East * (He - H0) + North * (Hn - H0)) / Off;
				const double Steep = Lean.Size(), Deep = 0.1 * RuggedFirstCm * FMath::Min((double)P.Rugged, 1.0) * Steep * Steep / (Steep * Steep + 0.04) * Take * (Cv0 > 0.99 && CvE > 0.99 && CvN > 0.99 ? 1.0 : 0.0);
				if (Deep > 0.01)
				{
					// (Down to some 75 m apart, finer than the rest of the structure goes, each set a little gentler than the last. And, as the
					// ranges' gullies, none under the sea's level: they stood in it.)
					FMountainTune Fine = MTn;
					// (And their turns eased where the slope they run down passes through nothing, as it does on a rib and on a valley's floor.)
					Fine.Gain = RuggedGain; Fine.Settle = 1.0; Fine.Branch = 0.1; Fine.Fade = 0.6;
					Change += GullyFilter(Dir, R, Lean, Deep, RuggedFirstCm, 4, FMath::Max(AskedWavelengthCm, 4.0e3), Fine, P.Seed * 3.7 + FVector(2.9, 8.3, 4.1), 9973);
					Change = FMath::Max(Change, FMath::Min(HeightCm, 50.0) - HeightCm);
				}
			}
			if (Change < 0.0 && P.Land.IsValid() && P.Land->HasWater()) { Change = P.Land->LakeHeldCut(Dir, HeightCm, Change); }
			HeightCm += Change;
			// Only the runtime detail tiles receive ice. The cached erosion
			// field has no detail tiles. Height-only probes need the same top.
			const bool bIce = P.bRained && !P.bAirless && !P.bLava && P.SnowlineCm > 0. &&
				P.Solvent == static_cast<uint8>(ESolvent::Water) && HeightCm > 4.e4 && AskedWavelengthCm < 8.e4;
			double Cv = 0.0, Gd = 0.0;
			const double About = (!bHeightOnly || bIce) ? P.Detail->HeightAt(Dir, AskedWavelengthCm, Cv, Gd, 8.0e4) : 0.;
			double SideCover = 0.;
			const double Side = ((!bHeightOnly && !bGroundOnly) || (bIce && Cv > 0.99 && About > ShapedCm))
				? P.Detail->HeightAt(Dir, AskedWavelengthCm, SideCover, Gd, 1.6e5) : 0.;
			if (bIce && Cv > 0.99 && About > ShapedCm)
			{
				const double Free = Take * (1. - BedW) * (1. - FMath::Clamp(Banks, 0., 1.)) *
					(1. - SmoothStep(0., 0.12, (double)River)) * (1. - SmoothStep(2.e4, 8.e4, AskedWavelengthCm));
				const double Trough = SlonkAlpine::ConfinementCm(About - ShapedCm,
					FMath::Lerp(About, Side, FMath::Clamp(SideCover, 0., 1.)) - ShapedCm);
				const double IceCm = Free * SlonkAlpine::MovingIceCm(Trough, HeightCm, SnowlineCm(P, Dir), P.Moisture, SnowDelivery);
				HeightCm += IceCm;
				Out.Glacier = (float)SmoothStep(120., 5300., IceCm);
				Out.IceFlow = (float)SnowDelivery;
			}
			if (!bHeightOnly)
			{
				if (Cv > 0.0) { Hollow = FMath::Lerp(Hollow, FMath::Clamp((About - ShapedCm) / 6000.0, -1.0, 1.0), Take); }
				// (And how it lies in its hillside and in its valley, for the woods: against the land 1.6 km about it and, off the next
				// grid, 6.4 km, 100 m and 300 m under or over them the most that counts.)
				if (!bGroundOnly)
				{
					double Lies = 0.0;
					if (SideCover > 0.0) { Lies += 0.5 * FMath::Clamp((Side - ShapedCm) / 1.0e4, -1.0, 1.0); }
					if (const FLandDetailTiles* Wider = P.Detail->GetCoarser())
					{
						const double Valley = Wider->HeightAt(Dir, AskedWavelengthCm, Cv, Gd, 6.4e5);
						if (Cv > 0.0) { Lies += 0.7 * FMath::Clamp((Valley - ShapedCm) / 3.0e4, -1.0, 1.0); }
					}
					Out.Lie = (float)(FMath::Clamp(Lies, -1.0, 1.0) * Take);
				}
			}
		}
		// Two scales of jointed rock break up smooth alpine slopes. Sampling
		// the warped field in planet space keeps ribs continuous across cube
		// edges. The drainage model samples bSmallValleys=false. Here both
		// collision queries and mesh samples see the same change before river
		// channels and lake levels are applied.
		// Resolved drainage owns the height. Extra noise over it can dam
		// small channels and cut abrupt steps where floodplains begin.
		// Derive the exposed rock and wind scour from the solved relief.
		const double Alpine = Settled * SmoothStep(0.08, 0.33, MtnMask * Mtn)
			* SmoothStep(0.08, 0.42, static_cast<double>(P.Moisture)) * SmoothStep(0.35, 0.80, HeightCm / FMath::Max(P.SnowlineCm, 2.e5));
		const double Crest = Alpine * SmoothStep(0.15, 1.0, -Hollow);
		double Exposure = Crest;
		if (Shaped < 1.0 && P.bSmallValleys && P.bRained && bGullies && !P.bAirless && !P.bLava &&
			MtnMask * Mtn > 0.09 && HeightCm > 6.0e4 && MinWavelengthCm < 1.35e5)
		{
			const double Strength = FMath::Clamp((double)CVarMountainOutcrops.GetValueOnAnyThread(), 0.0, 1.0);
			const double Free = (1.0 - FMath::Clamp(Banks, 0.0, 1.0)) * (1.0 - BedW)
				* (1.0 - SmoothStep(0.0, 0.15, (double)River)) * (1.0 - SmoothStep(0.0, 0.2, Tableland));
			// Dry crater rims already carry relief. Fade in where enough
			// moisture is available for alpine weathering.
			const double Amount = (1.0 - Shaped) * Strength * Free * SmoothStep(0.06, 0.3, static_cast<double>(P.Moisture)) * SmoothStep(0.09, 0.40, MtnMask * Mtn)
				* SmoothStep(6.0e4, 1.5e5, HeightCm) * SmoothStep(0.0, 3.0e5, P.ReliefCm);
			if (Amount > 0)
			{
				const FVector Joint = Dir * (R / 1.35e5) + P.Seed * 5.7;
				const double Warp = Noise3(Joint * 0.38 + FVector(3.7, 0.8, 7.1));
				const FVector Fold = Joint + FVector(0.73, -0.54, 0.29) * Warp;
				const double Wide = 1.0 - SmoothStep(3.0e4, 1.35e5, MinWavelengthCm);
				const double Fine = 1.0 - SmoothStep(2.0e4, 5.0e4, MinWavelengthCm);
				// Round the cusp at a joint so interpolation on the five-metre
				// structure lattice follows the crest at ground level.
				auto JointProfile = [](double N)
				{
					const double X = FMath::Abs(N);
					constexpr double Width = 0.04;
					return X < Width ? 0.5 * (X * X / Width + Width) : X;
				};
				const double Rib = JointProfile(Noise3(Fold));
				const double Jointing = Fine > 0 ? JointProfile(Noise3(Fold * 2.7 + FVector(0.8, 3.5, 4.4))) : 0.0;
				// Tight crests and wider aprons. Center each band so the mean
				// height moves little as a coarser chunk refines.
				const double Relief = Wide * 9500.0 * (0.22 - Rib) + Fine * 3300.0 * (0.22 - Jointing);
				double Delta = Amount * Relief;
				if (Delta < 0 && P.Land.IsValid() && P.Land->HasWater()) { Delta = P.Land->LakeHeldCut(Dir, HeightCm, Delta); }
				HeightCm += Delta;
				Exposure = FMath::Max(Crest, Amount * Wide * (1.0 - SmoothStep(0.06, 0.38, Rib)));
			}
		}
		// Its lakes and rivers, where the model holds them (FLandModel::WaterAt), as fine as the sample asked: the valleys
		// eased to their floodplains, the channels cut, and the water's level where it stands.
		FLandWater LandWater;
		double Laid = 0.0, Soaked = Banks;
		if (P.Land.IsValid() && P.Land->HasWater() && !P.bAirless)
		{
			const double Before = HeightCm;
			LandWater = P.Land->WaterAt(Dir, AskedWavelengthCm, HeightCm, Settled);
			HeightCm = LandWater.GroundCm;
			Out.Glacier *= 1.f - FMath::Clamp(FMath::Max(LandWater.Banks, LandWater.Lake), 0.f, 1.f);
			// (A delta's plain is its river's sediment, as deep as it raised the ground: over the sea, or a low coast, the
			// field's rock and walls there are buried under it. The land shaped to it lies at its plain already: over the field's.)
			Laid = (double)LandWater.Fan * SmoothStep(0.0, 200.0, HeightCm - UnshapedCm);
			// (What is drawn on it, from far off, by its floodplains as they show from there.)
			const bool bFromFar = !bGroundOnly && LandWater.BanksSeen != LandWater.Banks;
			Soaked = FMath::Max(Banks, (double)(bFromFar ? LandWater.BanksSeen : LandWater.Banks));
			Banks = FMath::Max(Banks, (double)LandWater.Banks);
			// (The gullies' hollows gone where the valleys' floodplains lie over them, for the snow as for the land.)
			Hollow *= 1.0 - FMath::Clamp((double)LandWater.Banks, 0.0, 1.0);
			// (A lake's shore: the low ground by it. Over all the land model has under it, on the headlands that stand in it now (the
			// land shaped on under it, LandShape.h), its old smooth outline came back as a line in the woods.)
			const double OverLake = bGroundOnly || LandWater.bWater ? 0.0 : Settled * SmoothStep(500.0, 1500.0, HeightCm - LandWater.ShoreCm);
			Out.Held = (float)FMath::Max(FMath::Max((double)(bFromFar ? LandWater.BanksSeen : LandWater.Banks), bFromFar ? 0.0 : (double)LandWater.ShoreW * (LandWater.Lake > 0.f ? 1.0 - OverLake : 1.0)),
				SmoothStep(0.0, 0.05, (double)LandWater.Lake) * (1.0 - OverLake));
			Out.bLakeWater = LandWater.bWater && LandWater.bLake;
			Out.bLakeShore = LandWater.Lake > 0.f && LandWater.Banks <= 0.5f && !LandWater.bPan;
			Out.Salt = LandWater.Salt;
			// (In a valley of the model's rivers, or a lake's, the field's own canyon river gives way: its water stands a fixed
			// height over a bed the model has reshaped, and would float over the fill. Over the model's first say there (a river's
			// banks' weight to three tenths, a lake's outer half to its edge, the land moved half a metre to two), so its water
			// comes down onto its bed as it narrows, not ending in a wall as high as it is deep.)
			const double Give = FMath::Max3(SmoothStep(0.0, 0.3, (double)LandWater.Banks), SmoothStep(0.5 * FLandModel::LakeEdge, (double)FLandModel::LakeEdge, (double)LandWater.Lake),
				SmoothStep(50.0, 200.0, FMath::Abs(HeightCm - Before)));
			River *= 1.0 - Give;
			// ---- the valleys' walls: where a river's valley cuts into a range, its walls (the valley's planes, which leave
			// little of the gullies laid before it) worn by gullies of their own running down to the rivers, by the same
			// filter: steered by the way up the walls out from the rivers (WaterAt's, easing round a bend's inside and fading
			// where the ways out from two reaches meet), as deep as a share of the wall's height there, so they die out at the
			// valley's floor and at the wall's top; from 1 km down on an Earth. Before, a valley cut deep into a range was
			// two flat planes, gullied only where the land's own gullies dipped under them. ----
			// (They come in with the wall's height from nothing, so with no step where it starts; none on a floodplain, which
			// another reach beside it may give a wall's rise, by its share as the small valleys go; and beside the water no
			// more than half the land's height over it, so a wall the water's level was read dry by is not cut under it.)
			if (bGullies && P.bSmallValleys && MTn.WallOctaves > 0 && LandWater.WallCm > 0.f && MtnMask > 0.001 && Shaped < 0.9999)
			{
				// (And none where the ways up from two reaches disagree, over a divide or round a bend's inside: the way the gullies
				// run swings round there within tens of metres, and the pattern swung with it stood up in knife-edges 15 to 20 m
				// high. The way up is a single reach's slope, 0.35, where they agree, and shorter as they part.)
				const double WallAgree = SmoothStep(0.15, 0.3, (double)LandWater.WallAway.Size());
				const double WallDepth = MTn.WallAmp * (double)LandWater.WallCm * WallAgree * SmoothStep(0.0, 0.3, MtnMask) * (1.0 - FMath::Clamp((double)LandWater.Banks, 0.0, 1.0)) * (1.0 - Shaped);
				double WallHollow = 0.0;
				if (WallDepth > 1.0e-3)
				{
					double WallSum = GullyFilter(Dir, R, (FVector)LandWater.WallAway, WallDepth, MTn.WallFirst * RangeRidgeCm, MTn.WallOctaves, MinWavelengthCm, MTn,
						P.Seed * 2.9 + FVector(5.3, 1.1, 7.7), 6151);
					if (WallSum < 0.0 && LandWater.ShoreCm > 0.0)
					{
						WallSum = FMath::Lerp(WallSum, FMath::Max(WallSum, -0.5 * FMath::Max(HeightCm - LandWater.ShoreCm, 0.0)), FMath::Clamp((double)LandWater.ShoreW, 0.0, 1.0));
					}
					// (And by a lake as far out as it holds the ranges' own gullies: the level beside it (ShoreCm) ends some tens of
					// metres past its water, and past that a river's wall was cut under the lake's level.)
					if (WallSum < 0.0) { WallSum = P.Land->LakeHeldCut(Dir, HeightCm, WallSum); }
					HeightCm += WallSum;
					WallHollow = FMath::Clamp(-WallSum / WallDepth, -1.0, 1.0) * SmoothStep(0.0, 2000.0, WallDepth);
				}
				// (On a wall the valley cut the land's own gullies away: its own, as it stands higher, as they show (none
				// where they fade out).)
				Hollow = FMath::Lerp(Hollow, WallHollow, SmoothStep(0.0, 1.0e4, (double)LandWater.WallCm));
			}
		}
		// ---- small valleys: the land between the model's rivers cut into low hills and the branching valleys of the streams
		// too small for it: where the world has them, its land eroded finer than the model's cells (LandDetail.h: tiles
		// worn by the water to the land it would leave at last), else the field's own warped valleys, from 3 km down to the
		// structure's floor (each octave fading out as the sample grows coarser than it); some 40 to 120 m deep, the deeper
		// where a slow noise makes the country hillier; none by the sea (they deepen over the first 200 m up), on the
		// mountains (rough enough already), on a river's floodplain or in a lake, and by the water no more than half the
		// land's height over it, nor under the sea. Only where the model holds its water: the carve fits the rivers to the
		// land without these, or each river would sink into every small valley its course crosses. ----
		if (P.bSmallValleys && P.Land.IsValid() && P.Land->HasWater() && !P.bAirless && HeightCm > 0.0)
		{
			const double Hilly = SmoothStep(-0.3, 0.5, Noise3(Dir * (R / 4.0e6) + P.Seed * 1.7 + FVector(4.1, 7.7, 2.3)));
			double Depth = (4000.0 + 8000.0 * Hilly) * SmoothStep(0.0, 2.0e4, HeightCm) * (1.0 - SmoothStep(0.05, 0.3, MtnMask * Mtn))
				* (1.0 - FMath::Clamp(Banks, 0.0, 1.0)) * (1.0 - SmoothStep(0.0, 0.05, (double)LandWater.Lake)) * (1.0 - BedW) * (1.0 - Shaped);
			// (By the water, no more than half the land's height over it: blended out by how much the water is beside it, so the
			// valleys do not deepen at a line where it stops being so. Blended, not divided by it: the cap over that share grew
			// tenfold over the last tenth of it, about a floodplain's outer edge, and the hills stood up there as a scarp.)
			if (LandWater.ShoreCm > 0.0) { Depth = FMath::Lerp(Depth, FMath::Min(Depth, 0.5 * FMath::Max(HeightCm - LandWater.ShoreCm, 0.0)), FMath::Clamp((double)LandWater.ShoreW, 0.0, 1.0)); }
			// (And as far out from a lake as it holds the ranges' gullies.)
			if (Depth > 1.0) { Depth = -P.Land->LakeHeldCut(Dir, HeightCm, -Depth); }
			if (Depth > 1.0)
			{
				// (Read in the frames of the four cells about it, each lying along the way its water runs, the noise three
				// times longer that way than across it, so the valleys run down toward the rivers; blended by how near each
				// cell's middle is, so they bend from cell to cell. Each warped by a slower noise, so they wind and branch.
				// Or, where the lab asks for it (FGullyTune::bFilter), an erosion filter: two octaves of rounded valleys from
				// 3 km, twice as long the way the water runs as across it, and over them gullies from 800 m down, each octave
				// half the last and half as deep, each one's stripes running down the slope it is laid on (the hills' own,
				// leant toward the cell's way down, and the coarser gullies' walls), each fading where the coarser ones crest
				// or bottom out and where the slope it runs down vanishes. On the plains it makes scratches, not branching
				// valleys; kept for the mountains to try.)
				// (Where the world has its land eroded finer than the model's cells (LandDetail.h), as much of them as its tiles
				// give, the rest these.)
				double TileSum = 0.0, Cover = 0.0;
				if (P.Detail.IsValid() && !P.Detail->IsShaped()) { TileSum = P.Detail->At(Dir, AskedWavelengthCm, Cover); }
				FVector Mids[4], Ways[4];
				double Wts[4];
				const int32 NumC = Cover < 0.9999 ? P.Land->DrainageAbout(Dir, Mids, Ways, Wts) : 0;
				double Sum = 0.0, W2 = 0.0;
				for (int32 c = 0; c < NumC; ++c)
				{
					if (Wts[c] <= 0.0) { continue; }
					W2 += Wts[c] * Wts[c];
					const bool bWay = !Ways[c].IsNearlyZero();
					const FVector Along = bWay ? Ways[c] : FVector::CrossProduct(FMath::Abs(Mids[c].Z) < 0.99 ? FVector::ZAxisVector : FVector::XAxisVector, Mids[c]).GetSafeNormal();
					const FVector Across = FVector::CrossProduct(Mids[c], Along).GetSafeNormal();
					const FVector Off = (Dir - Mids[c]) * R;
					const FVector2D Pc(FVector::DotProduct(Off, Across), FVector::DotProduct(Off, Along));
					const FGullyTune& Tn = GGullyTune;
					if (!Tn.bFilter)
					{
						const double A = Pc.X, B = Pc.Y / (bWay ? 3.0 : 1.0);
						double Cs = 0.0, Amp = 1.0, Lambda = 3.0e5;
						for (int32 o = 0; o < 4; ++o)
						{
							const double Keep = 1.0 - SmoothStep(0.5 * Lambda, Lambda, MinWavelengthCm);
							// (None of it, nor of any finer: their noise is not read.)
							if (Keep <= 0.0) { break; }
							const FVector Pl = FVector(A / Lambda, B / Lambda, 0.37 * o) + Mids[c] * 1.0e3 + P.Seed * 3.1;
							const FVector Wq = Pl * 0.35;
							const FVector Pw = Pl + FVector(Noise3(Wq + FVector(1.3, 0.0, 0.0)), Noise3(Wq + FVector(0.0, 5.9, 0.0)), 0.0) * 0.6;
							const double N = Noise3(Pw);
							// (|N| rounded at its bottom, its mean about 0.3 over the noise.)
							Cs += Amp * Keep * (FMath::Sqrt(N * N + 0.0064) - 0.08 - 0.3);
							Amp *= 0.55; Lambda *= 0.53;
						}
						Sum += Wts[c] * Cs;
						continue;
					}
					const double Stretch = bWay ? Tn.Stretch : 1.0;
					const int64 CellSeed = ((int64)(Mids[c].X * 1.0e6) * 73856093LL) ^ ((int64)(Mids[c].Y * 1.0e6) * 19349663LL) ^ ((int64)(Mids[c].Z * 1.0e6) * 83492791LL);
					const FVector Shift = Mids[c] * 1.0e3 + P.Seed * 3.1;
					// (The hills' slope, uphill, in their depths over distance.)
					FVector2D HillGrad(0.0, 0.0);
					double Hc = 0.0, Amp = Tn.Hills, Lambda = 3.0e5;
					for (int32 o = 0; o < 2; ++o)
					{
						const double Keep = 1.0 - SmoothStep(0.5 * Lambda, Lambda, MinWavelengthCm);
						FVector Gn;
						const double N = PerlinD(FVector(Pc.X / Lambda, Pc.Y / (Lambda * Stretch), 0.37 * o) + Shift, Gn);
						const double Rn = FMath::Sqrt(N * N + 0.0064);
						Hc += Amp * Keep * (Rn - 0.08 - 0.3);
						HillGrad += FVector2D(Gn.X / Lambda, Gn.Y / (Lambda * Stretch)) * (Amp * Keep * (N / Rn));
						Amp *= 0.55; Lambda *= 0.53;
					}
					// (The way the first gullies run: down the hills, leant toward the cell's way down; fading where the
					// hills are flat, at their tops and in their hollows, where no way is down.)
					constexpr double HillSlope = 7.0e-6;
					const FVector2D Lean = HillGrad + FVector2D(0.0, bWay ? -Tn.Bias * HillSlope : 0.0);
					const double LeanLen = Lean.Size();
					double Mask = SmoothStep(0.0, Tn.Fade * HillSlope, LeanLen);
					Amp = Tn.Amp; Lambda = Tn.First;
					FVector2D Grad = (LeanLen > 1.0e-15 ? Lean / LeanLen : FVector2D(0.0, -1.0)) * (Tn.Steer * Amp * 2.0 * UE_DOUBLE_PI / Lambda);
					for (int32 o = 0; o < Tn.Octaves; ++o)
					{
						const double Keep = 1.0 - SmoothStep(0.5 * Lambda, Lambda, MinWavelengthCm);
						if (Keep <= 0.0) { break; }
						const double GradLen = Grad.Size();
						const FVector2D Down = GradLen > 1.0e-15 ? -Grad / GradLen : FVector2D(0.0, 1.0);
						double Cg, Sg;
						GullyOctave(Pc / Lambda, Down, CellSeed + o * 7919, Cg, Sg);
						const double Weight = Amp * Keep * Mask * SmoothStep(0.0, 0.5 * Amp * 2.0 * UE_DOUBLE_PI / Lambda, GradLen);
						Hc += Weight * Cg;
						// (The slope it lays, by which way it leans (eased through the crest and the bottom, or the finer would step
						// there), for the finer to run down.)
						Grad += FVector2D(Down.Y, -Down.X) * (Sg / FMath::Sqrt(Sg * Sg + 0.04) * Weight * 2.0 * UE_DOUBLE_PI / Lambda);
						Mask = (1.0 - FMath::Pow(1.0 - Mask, 1.5)) * (1.0 - FMath::Abs(Cg));
						Amp *= 0.5; Lambda *= 0.5;
					}
					Sum += Wts[c] * Hc;
				}
				// (The four blended keep the one's strength between the cells' middles, not half of it there.)
				const double Lift = P.Detail.IsValid() ? FLandDetailTiles::MeanDetail : 0.0;
				const double Dissect = Depth * (TileSum + (1.0 - Cover) * ((W2 > 0.0 ? Sum / FMath::Sqrt(W2) : 0.0) + Lift));
				HeightCm = FMath::Max(HeightCm + Dissect, FMath::Min(HeightCm, 50.0));
			}
		}
		// On the dry foreland, leave broad interfluves and aprons of fines
		// between the mesa feet. These forms must survive farther away than
		// the 200 m refinement. Keep the drainage model and shore profiles intact.
		double Alluvium = 0.;
		if (Layered > 0. && P.bRained && !P.bAirless && P.bSmallValleys && Foreland > 0.
			&& P.Moisture < 0.42f && !LandWater.bWater && HeightCm > 0.)
		{
			const double Open = Layered
				* (1. - SmoothStep(0.04, 0.56, Cap)) * (1. - SmoothStep(0., 0.18, Carve))
				* (1. - SmoothStep(0., 0.16, FMath::Max3(Banks, BedW, (double)LandWater.Fan)))
				* (1. - SmoothStep(0., 0.05, LandWater.Lake)) * (1. - SmoothStep(0., 0.38, LandWater.ShoreW))
				* (1. - Shaped) * (1. - Out.Salt) * SmoothStep(0., 2.e4, HeightCm);
			// Keep the regional beds visible beyond the local sediment belt.
			// Both masks vanish at the cap, so the high rims keep their shape.
			const double ReachCm = 1.65 * MesaCellCm;
			if (Open > 0. && MinWavelengthCm < ReachCm)
			{
				const FVector Bed = Dir * (R / ReachCm) + P.Seed * 4.17;
				const double Broad = 1. - SmoothStep(0.23 * ReachCm, ReachCm, MinWavelengthCm);
				const double Fine = 1. - SmoothStep(0.04 * ReachCm, 0.26 * ReachCm, MinWavelengthCm);
				const double Fold = Perlin(Bed + FVector(6., 19., 2.));
				const double Tributary = Perlin(Bed * 2.17 + FVector(23., 0., 11.));
				// A long fold has short offsets and fractured shoulders.
				// Lose the offsets in the distance before they become stair steps.
				const double Fray = Fbm(Bed * 4.31 + FVector(4., 1., 9.), 3);
				const double Strike = Fold + Fine * (0.36 * Fray + 0.095 * Tributary);
				const double Wear = Perlin(Bed * 0.83 + FVector(2., 17., 43.));
				const double Bench = SlonkSurface::ValleyBench(Strike, Tributary + Fine * 0.14 * Fray, Wear);
				const double Rock = SmoothStep(-0.15, 0.48, Wear - 0.38 * Tributary + 0.65 * Fine * Fray);
				const double Lift = 0.13 * (1. + Fold) + (0.23 + 0.31 * Rock) * Bench
					+ 0.23 * (1. - SmoothStep(0., 0.5, FMath::Abs(Strike))) * Rock;
				HeightCm += FMath::Min(0.029 * ReachCm, 0.024 * P.ReliefCm)
					* Open * Foreland * Broad * Lift;
			}
			const double Floor = Open * BadZone;
			const double BasinCm = FMath::Clamp(WidthCm * 0.18, 105000., 390000.);
			if (Floor > 0. && MinWavelengthCm < BasinCm)
			{
				const FVector Plain = Dir * (R / BasinCm) + P.Seed * 6.81;
				const double Coarse = Floor * (1. - SmoothStep(0.4 * BasinCm, BasinCm, MinWavelengthCm));
				const double Fine = 1. - SmoothStep(0.055 * BasinCm, 0.24 * BasinCm, MinWavelengthCm);
				const double Sweep = Perlin(Plain + FVector(4., 1., 7.));
				const double Branch = Perlin(Plain * 2.8 + FVector(17., 3., 6.));
				const double Trunk = FMath::Abs(Sweep + 0.19 * Fine * Branch);
				const double Divide = SmoothStep(0.04, 0.46, Trunk);
				const double Spur = SmoothStep(0.02, 0.42, FMath::Abs(Branch + 0.43 * Sweep));
				const double Fan = SmoothStep(-0.26, 0.32, Perlin(Plain * 1.35 + FVector(5., 19., 23.)));
				Alluvium = Coarse * (1. - Divide) * (0.37 + 0.63 * Fan);
				const double Rise = Coarse * (Divide * (0.58 + 0.42 * Fan) - 0.29
					+ Fine * (0.16 + 0.41 * Divide) * (Spur - 0.53));
				const double Delta = FMath::Min(0.036 * BasinCm, 0.012 * P.ReliefCm) * Rise;
				const double Limited = FMath::Max(Delta, -0.35 * HeightCm);
				HeightCm += Limited < 0. && P.Land.IsValid() && P.Land->HasWater()
					? P.Land->LakeHeldCut(Dir, HeightCm, Limited) : Limited;
			}
		}
		// ---- dunes: over whatever dry, low, level ground there is about the equator, and none by its water. (Not on the copies the land
		// model reads, as the ranges' gullies are not: no river goes by a dune.) ----
		double Sand = 0.0;
		if (P.Dunes > 0.f && P.bSmallValleys && !P.bAirless && HeightCm > 0.0)
		{
			const double Bare = (1.0 - SmoothStep(0.03, 0.22, MtnMask * Mtn)) * (1.0 - SmoothStep(0.05, 0.35, Tableland)) * (1.0 - FMath::Clamp(Banks, 0.0, 1.0)) * (1.0 - SmoothStep(0.0, 0.05, (double)LandWater.Lake)) * (1.0 - BedW)
				* (1.0 - SmoothStep(0.0, 0.6, (double)LandWater.ShoreW)) * SmoothStep(0.0, 5.0e3, HeightCm);
			HeightCm += DunesAt(P, Dir, MinWavelengthCm, Bare, Sand);
		}
		Out.GroundCm = HeightCm;
		Out.bWater = !P.bAirless && HeightCm < 0.0;
		// (No beach where there is no sea: as if the shore were sheltered from it, or a line of sand lay where the ground passes 0.)
		if (P.bAirless) { Out.Sheltered = 1.f; }
		Out.HeightCm = HeightCm;
		if (bHeightOnly) { return Out; }
		Out.WaterCm = 0.0;
		Out.River = (float)River;
		if (River > 1.0 / 3.0 && HeightCm > 0.0)
		{
			// Bed below the water line: the surface sits a fixed distance under the undisturbed floor.
			Out.bWater = true;
			Out.WaterCm = HeightCm + River * RiverBedCm - RiverSurfaceCm;
		}
		if (LandWater.bWater)
		{
			Out.bModelRiver = LandWater.bRiverOnly && !Out.bWater;
			Out.bWater = true;
			Out.WaterCm = LandWater.LevelCm;
			Out.River = FMath::Max(Out.River, LandWater.River);
		}
		else if (!Out.bWater)
		{
			Out.ShoreCm = LandWater.ShoreCm; Out.ShoreW = FMath::Clamp(LandWater.ShoreW, 0.f, 1.f);
			Out.LowerCm = (float)LandWater.LowerCm;
		}
		Out.Table = (float)FMath::Clamp(Tableland, 0.0, 1.0);
		if (bGroundOnly) { return Out; }
		Out.RiverS = LandWater.RiverS;
		Out.RiverStem = LandWater.RiverStem;
		// ---- by the water: what grows there takes its kind from the water beside it (SlonkScatter). Woods in a band along a
		// river's banks, as wide as the river and 10 m more (15 to 80 m), fading out over as much again; reeds along a gently
		// running river's edge (2.5 m and a sixth of its width, to 20 m, fading out over as much again), on the low ground by
		// a fresh lake (to 0.6 m over its water, gone by 2 m), and over a delta's low plain by the sea (to 1 m, gone by 3 m);
		// thinning over a salt crust's edge, none on its whole. The band and the fringe wander from half to half again as wide
		// over a few hundred metres, and the fringe gives out in places, so neither runs along its river like a hedge.
		// By the coasts: an estuary's funnel is sheltered from the sea's waves out from its water as far as its width (FLandWater::
		// EstShelter, EstSalt), its water salt by how near its mouth, and its low flats (to 0.8 m over the sea, gone by 2 m) the
		// marsh's; a delta's plain is sheltered (wholly where a third of it is the delta's), its front by the sea (to 0.6 m,
		// gone by 1.5 m) salt; and the ground round a closed basin is salt, where its salt scrub grows. ----
		// (Where any of them reaches: a river's edge is read only where its channel shows (WaterAt), and an estuary's salt and
		// shelter fade in further out than that, so they are let in by their own.)
		if (!Out.bWater && (LandWater.EdgeCm < 1.0e6f || LandWater.FreshShore > 0.f || LandWater.Fan > 0.f || LandWater.EstSalt > 0.f || LandWater.EstShelter > 0.f || LandWater.BasinNear > 0.f))
		{
			const double Edge = LandWater.EdgeCm, Wd = LandWater.EdgeWdCm;
			const double Wander = Noise3(Dir * (R / 3.0e4) + P.Seed * 2.9 + FVector(6.1, 1.3, 8.7)), Patches = Noise3(Dir * (R / 1.2e4) + P.Seed * 4.3 + FVector(3.7, 9.1, 0.5));
			const double Band = FMath::Clamp(1.2 * Wd + 1000.0, 1500.0, 8000.0) * (1.0 + 0.5 * Wander);
			const double Fringe = FMath::Clamp(250.0 + Wd / 6.0, 250.0, 2000.0) * (1.0 + 0.5 * Patches);
			// (From far off, on points kilometres apart, as much fainter as they are narrower than the ground between: whole at each
			// point that fell on a river's edge, its reeds were a row of pale spots from orbit.)
			const double LevelAsk = P.Land->LevelAskCm(AskedWavelengthCm);
			auto Shown = [&](double WideCm) { return LevelAsk > FLandModel::SeenFromCm ? FMath::Min(WideCm / (0.5 * LevelAsk), 1.0) : 1.0; };
			double Marsh = (1.0 - SmoothStep(Fringe, 2.0 * Fringe, Edge)) * (double)LandWater.EdgeGentle * SmoothStep(-0.45, -0.15, Patches) * Shown(3.0 * Fringe);
			if (LandWater.FreshShore > 0.f) { Marsh = FMath::Max(Marsh, (double)LandWater.FreshShore * (1.0 - SmoothStep(60.0, 200.0, HeightCm - LandWater.ShoreCm))); }
			double Brackish = (double)LandWater.EstSalt, Sheltered = FMath::Max(SmoothStep(0.0, 0.3, (double)LandWater.Fan), (double)LandWater.EstShelter);
			// (The heights the coasts' marsh and its salt reach to wander by up to a metre over a few hundred metres, so on the
			// low flats by a delta or an estuary, which rise as gently as the land model's cells, they give out raggedly rather
			// than at a straight line across them.)
			const double Ragged = (Sheltered > 0.0 || LandWater.EstSalt > 0.f) ? 70.0 * Noise3(Dir * (R / 2.5e4) + P.Seed * 5.7 + FVector(2.2, 7.7, 1.1)) + 35.0 * Noise3(Dir * (R / 6.0e3) + P.Seed * 6.1 + FVector(9.4, 0.6, 3.8)) : 0.0;
			const double Hc = HeightCm + Ragged;
			Marsh = FMath::Max(Marsh, (double)LandWater.Fan * (1.0 - SmoothStep(100.0, 300.0, Hc)));
			if (Brackish > 0.0) { Marsh = FMath::Max(Marsh, SmoothStep(0.0, 0.3, Brackish) * (1.0 - SmoothStep(80.0, 200.0, Hc))); }
			Brackish = FMath::Max(Brackish, (double)LandWater.Fan * (1.0 - SmoothStep(60.0, 150.0, Hc)));
			// (And round a closed basin, its salt ground, where its salt scrub grows: near its water (FLandWater::BasinNear) on the
			// ground to 4 m over its level, easing out by 12 m.)
			// (Of the basins about, the one whose salt reaches furthest up the ground as drawn: WaterAt's choice was by its
			// ground before the rivers cut it, and a cut could bring the ground within another's reach.)
			if (LandWater.BasinNear > 0.f && P.Land.IsValid())
			{
				double BasinLevel = 0.0;
				const double Near = P.Land->ClosedBasinNearAt(Dir, HeightCm, BasinLevel);
				Brackish = FMath::Max(Brackish, Near * FLandModel::BasinSaltOver(HeightCm - BasinLevel));
			}
			const double Bare = 1.0 - SmoothStep(0.2, 0.6, (double)Out.Salt);
			Out.Bank = (float)((1.0 - SmoothStep(Band, 2.0 * Band, Edge)) * Bare * Shown(3.0 * Band));
			Out.Marsh = (float)(Marsh * Bare);
			Out.Sheltered = (float)FMath::Clamp(Sheltered, 0.0, 1.0);
			Out.Brackish = (float)FMath::Clamp(Brackish, 0.0, 1.0);
		}
		// (The water as sheltered as its shore, so what draws the land does not blend an open shore's sand in from it; and as salt,
		// so it draws an estuary's turning to the sea's. In a delta only where its channel is wide, some 200 to 500 m and more:
		// its narrow arms keep their river's.)
		else if (Out.bWater && (LandWater.Fan > 0.f || LandWater.EstShelter > 0.f || LandWater.EstSalt > 0.f))
		{
			Out.Sheltered = (float)FMath::Clamp(FMath::Max(SmoothStep(0.0, 0.3, (double)LandWater.Fan), (double)LandWater.EstShelter), 0.0, 1.0);
			Out.Brackish = (float)FMath::Clamp(FMath::Max((double)LandWater.EstSalt, (double)LandWater.Fan * SmoothStep(2.0e4, 5.0e4, (double)LandWater.EdgeWdCm)), 0.0, 1.0);
		}

		// ---- biome ----
		const double Hr = FMath::Clamp(HeightCm / FMath::Max(P.ReliefCm, 1.0), 0.0, 1.0);
		const double WetField = FbmN(Q * 2.5 + FVector(43.0, 0.0, 0.0), 3, 2.0, 0.5) * 0.5 + 0.5;
		double Wet = FMath::Clamp(P.Moisture * 1.4 * (0.5 + WetField) - Hr * 0.6, 0.0, 1.0);
		Wet *= RainShareAt(P, Dir);
		// (Moved about by the world's winds where its land model has them: wetter on windward coasts and slopes, drier in
		// a range's lee and far inland. As the model wore its land with: after a climate's own heat has dried it, before the
		// rivers' banks are wetted.)
		auto Rained = [&]() { if (P.Land.IsValid() && P.Land->HasRain()) { Wet = FMath::Clamp(Wet * P.Land->RainAt(Dir), 0.0, 1.0); } };
		// (How much snow the air brings: where it is dry, cold leaves frost and patches, not a cover, the snowline standing
		// far higher over a dry land than a wet one. By the land's moisture about it before its height dries it (a range's
		// tops stay white where the air about them is wet) and the rain its winds bring; a fifth or so of the cover at the
		// driest, the polar caps aside. Not on a locked world's still water (all but the model's rivers, as the mesh tells
		// it): its seas' and lakes' ice is painted over the water (the terrain material's SeaIce), the cold's alone as its
		// frozen far side is, however dry its air. Elsewhere the
		// water's ice is drawn only where it runs out over the land of the triangles about it, so it is the land's: by the
		// cold alone, each cold dry shore had a white rim and each river through frosted land a string of white beads.)
		double SnowFall = 1.0;
		if (!Out.bWater || P.Climate != EClimateModel::Locked || Out.bModelRiver)
		{
			double Region = P.Moisture * 1.4 * (0.5 + WetField);
			if (P.Land.IsValid() && P.Land->HasRain()) { Region *= P.Land->RainAt(Dir); }
			SnowFall = 0.15 + 0.85 * SmoothStep(0.03, 0.25, Region);
		}
		double Polar, Snow;
		// ---- where the snow lies: deeper in the gullies and couloirs, blown off the ribs between them, longer on the faces
		// turned from the sun, and giving out raggedly; as the height it is measured at moved by a share of its band (a
		// gully's bottom as if a band and a half higher, a face square to the pole as if seven tenths of a band higher on the
		// ranges' slopes (a whole band left the sunny faces of a range bare where its shaded ones were white), patches some
		// 600 m across up to three fifths of a band either way), two bands at the most. Only on the land as drawn (where the gullies
		// are: the land model and its carve read the snow as before), each part fading with what it is read from as the sample
		// grows coarser. ----
		auto SnowLieCm = [&](double Band)
		{
			// (Not on the water: the sea's ice and a lake's by the cold alone, as before.)
			if (!P.bSmallValleys || MTn.SnowLie <= 0.0 || Out.bWater) { return 0.0; }
			double Shift = Band * (1.5 * Hollow + 0.40 * Alpine * FMath::Max(Hollow, 0.0) - 0.75 * Crest);
			const double Lean = RangeGrad.Size();
			if (Lean > 1.0e-6)
			{
				// (The way away from the sun at noon across the ground, as long as it leans off the vertical: the nearer pole, faded out
				// over the tropics, where the noon sun stands high and the side it stands on changes at the equator (at full
				// strength either side of it, the snow had a straight seam along it); on a locked world away from its star, coming to
				// nothing under the star and at the middle of its far side.)
				const FVector Away = P.Climate == EClimateModel::Locked ? -P.ClimateAxis : FVector(0.0, 0.0, Dir.Z >= 0.0 ? 1.0 : -1.0);
				FVector Shade = Away - Dir * FVector::DotProduct(Away, Dir);
				if (P.Climate != EClimateModel::Locked) { Shade *= SmoothStep(0.0, 0.3, FMath::Abs(Dir.Z)); }
				const double Facing = FVector::DotProduct(-RangeGrad / Lean, Shade);
				Shift += 0.7 * Band * Facing * SmoothStep(0.05, 0.3, Lean) * (1.0 - SmoothStep(0.5 * MTn.First * RangeRidgeCm, MTn.First * RangeRidgeCm, MinWavelengthCm));
			}
			Shift += 0.6 * Band * Noise3(Dir * (R / 6.0e4) + P.Seed * 3.1 + FVector(2.9, 6.3, 4.4)) * (1.0 - SmoothStep(3.0e4, 6.0e4, MinWavelengthCm));
			return FMath::Clamp(Shift, -2.0 * Band, 2.0 * Band) * MTn.SnowLie;
		};
		if (P.Climate == EClimateModel::Classic)
		{
			Rained();
			Wet = FMath::Max(Wet, Soaked * 0.8);
			if (P.bAirless) { Wet = 0.0; }
			const double Lat = FMath::Abs(Dir.Z);
			Polar = SmoothStep(P.IceCapStart - 0.06, P.IceCapStart + 0.04, Lat);
			// Snow above the snowline for the latitude, a few hundred metres of patchy cover below it to deep snow above.
			const double Line = SnowlineCm(P, Dir);
			const double Band = SnowBandCm(Line);
			Snow = P.bAirless || P.bLava || P.SnowlineCm <= 0.0 ? 0.0 : SmoothStep(Line - Band, Line + 2.0 * Band, HeightCm + SnowLieCm(Band)) * SnowFall;
		}
		else
		{
			// A climate of its own: the heat bakes the ground dry where the air runs past half the solvent's liquid
			// range (before the rivers' banks are wetted, so a river through a baked land is still an oasis), and the
			// snow is measured from the surface the air meets, so where even the sea's surface lies below the freezing
			// isotherm the sea is ice.
			const double Line = SnowlineCm(P, Dir);
			const double Hs = FMath::Max(HeightCm, 0.0);
			const double TN = LapseNPerCm * (Line - Hs);
			Wet *= 1.0 - SmoothStep(0.5, 0.85, TN);
			Rained();
			Wet = FMath::Max(Wet, Soaked * 0.8);
			if (P.bAirless) { Wet = 0.0; }
			// A locked world has no poles to its cold: its cap is the far side's, from the snowline alone.
			Polar = P.Climate == EClimateModel::Spin ? SmoothStep(P.IceCapStart - 0.06, P.IceCapStart + 0.04, FMath::Abs(Dir.Z)) : 0.0;
			const double Band = SnowBandCm(Line);
			Snow = P.bAirless || P.bLava || P.SnowlineCm <= 0.0 ? 0.0 : SmoothStep(Line - Band, Line + 2.0 * Band, Hs + SnowLieCm(Band)) * SnowFall;
		}
		if (Out.bWater) { Out.Glacier = 0.f; }
		Out.Ice = (float)FMath::Clamp(FMath::Max3(Polar, Snow, (double)Out.Glacier) * (P.bLava ? 0.0 : 1.0), 0.0, 1.0);
		// (Where the land is shaped by its water, a range is not all rock: soil holds on its slopes and in its valleys as far as it
		// rains there and up to where the woods give out, and leaves its ribs and crests bare: all of them in drier country, the
		// sharpest alone where it rains the most (hills there are green over their tops). How steep the ground is as drawn, the
		// material sees for itself.)
		double Soil = 0.0;
		if (SoilOn > 0.0 && P.Moisture > 0.f && !P.bLava)
		{
			const double Line = FMath::Max(SnowlineCm(P, Dir, P.SnowlineCm > 0.0 ? P.SnowlineCm : FMath::Max(P.ReliefCm, 1.0)), 1.0);
			const double Rainy = SmoothStep(0.5, 0.85, Wet);
			Soil = SoilOn * SmoothStep(0.25, 0.6, Wet) * (1.0 - SmoothStep(0.45, 0.8, HeightCm / Line)) * SmoothStep(-0.75 - Rainy, 0.05 - 0.7 * Rainy, (double)Out.Lie);
		}
		// (Where no rain ever carried it off, a range lies under what has been broken from it: bare on its steep walls alone, which
		// the material sees for itself.)
		Out.Rock = (float)(FMath::Clamp(FMath::Max(MtnMask * Mtn * (P.bRained ? 2.5 : 0.6) * (1.0 - 0.9 * Soil) + Wall + CraterShade * 0.5, CapTop * 0.6), 0.0, 1.0) * (1.0 - Laid));
		if (Exposure > 0 && !Out.bWater)
		{
			const float BareRib = (float)(Exposure * (1.0 - Soil) * (1.0 - FMath::Clamp((double)Out.Held, 0.0, 1.0)));
			Out.Rock = FMath::Lerp(Out.Rock, 1.f, BareRib * 0.75f);
			// Ribs break through partial cover near the snowline. Leave the
			// continuous snowpack above it and permanent polar ice intact.
			const float Patchy = 1.f - FMath::SmoothStep(0.55f, 0.95f, Out.Ice);
			Out.Ice = FMath::Max((float)Polar, Out.Ice * (1.f - 0.46f * BareRib * Patchy));
		}
		// (Nothing grows on a salt crust: less as it thickens, and none where it is whole (99 parts in 100 and more), as its
		// edge fades in.)
		Out.Wet = (float)(Wet * (1.0 - FMath::Clamp((double)Out.Salt / 0.99, 0.0, 1.0)));
		Out.Canyon = (float)(FMath::Clamp(Carve, 0.0, 1.0) * (1.0 - Laid));
		Out.Laid = (float)Laid;
		Out.Wall = (float)(FMath::Clamp(Wall, 0.0, 1.0) * (1.0 - Laid));
		Out.CutCm = (float)(Cut * P.ReliefCm);
		Out.Crater = (float)FMath::Clamp(CraterShade, 0.0, 1.0);
		// (Where its rock may stand in ledges, they are held by the lakes near too: the level beside a lake's water (ShoreCm) gives out
		// some tens of metres past it, and past that a ledge lay 20 m under the lake.)
		if (Out.Rock > 0.2f && P.Strata > 0.2f && !Out.bWater && P.Land.IsValid() && P.Land->HasWater() && !P.bAirless) { Out.LowerCm = (float)P.Land->LakeLowerCm(Dir, HeightCm, Out.LowerCm); }
		Out.Linea = (float)FMath::Clamp(FMath::Max3(Linea * P.Lineae * (1.0 - Tide.Young), Sand, Tide.Crack), 0.0, 1.0);
		// Badlands where the soft beds are bared and too dry for anything to hold them, in patches; the refinement
		// cuts them into gullies. Rain makes them, so a world without air has none.
		if (BadZone > 0.001 && !P.bAirless && P.bRained)
		{
			const double Patch = SmoothStep(0.35, 0.55, FbmN(Dir * (R / (1.5 * WidthCm)) + P.Seed * 0.7, 3, 2.0, 0.5) * 0.5 + 0.5);
			// Cover the fine rills and exposed rock where the wider wash
			// slows and deposits sediment. Leave ridges strongly dissected.
			Out.Badland = (float)FMath::Clamp(BadZone * (1.0 - SmoothStep(0.3, 0.6, Wet)) * Patch * (1. - 0.71 * Alluvium), 0.0, 1.0);
			Out.Rock *= (float)(1. - 0.68 * Alluvium);
		}
		// ---- a strange world's own geology: where it takes the ground ----
		if (P.Geology != EGeology::None && !Out.bWater)
		{
			// In provinces some hundreds of kilometres across, a tenth of the land at half its strength to a third at all
			// of it; and within one, on the ground of its kind: crystals at any height, a pan on level lowland that is
			// dry or frozen, terraces on moist ground and most of all down the slopes of the ranges (where there is a
			// slope for them to step; on the level they are a mosaic of pools), spires on the drier ground and thickest
			// on tableland, glass on the plains. The dry ground is the world's own drier ground as much as dry by any measure (a wet world's
			// pans and stone forests stand among its woods, as the Earth's do). Never in a canyon or along a river, and
			// fading out at the coast.
			const double Strong = FMath::Clamp((double)P.GeoStrength, 0.0, 1.0);
			const double Province = SmoothStep(0.65 - 0.13 * Strong, 0.71 - 0.13 * Strong, FbmN(Q * 3.1 + FVector(13.0, 57.0, 29.0), 3, 2.0, 0.5) * 0.5 + 0.5);
			const double Hills = FMath::Clamp(MtnMask * Mtn * 3.0, 0.0, 1.0);
			const double Open = (1.0 - FMath::Clamp(Carve, 0.0, 1.0)) * (1.0 - FMath::Clamp(Wall * 2.0, 0.0, 1.0)) * (1.0 - FMath::Clamp(Banks, 0.0, 1.0)) * Land;
			const double Icy = (double)Out.Ice;
			const double Drier = FMath::Min(Wet, WetField);
			double Where = 0.0;
			switch (P.Geology)
			{
			case EGeology::Crystals: Where = (1.0 - 0.5 * Wet) * (1.0 - Icy); break;
			case EGeology::Polygons: Where = (1.0 - Hills) * (1.0 - SmoothStep(0.2, 0.5, Hr)) * FMath::Max(1.0 - SmoothStep(0.4, 0.6, Drier), Icy); break;
			case EGeology::Terraces: Where = SmoothStep(0.1, 0.3, Wet) * (1.0 - Icy) * (0.4 + 0.6 * SmoothStep(0.05, 0.3, Hills)); break;
			case EGeology::Spires: Where = (1.0 - SmoothStep(0.5, 0.75, Drier)) * (1.0 - Icy) * (0.6 + 0.4 * FMath::Max(Tableland, FMath::Clamp(BadZone, 0.0, 1.0))); break;
			default: Where = (1.0 - Hills) * (1.0 - 0.6 * SmoothStep(0.5, 0.8, Drier)) * (1.0 - Icy); break;
			}
			Out.Geo = (float)FMath::Clamp(Province * Where * Open * 1.25, 0.0, 1.0);
		}
		return Out;
	}

	// A regional bed crosses multiple cliff faces. Its elevation changes slowly
	// across the landscape, interrupted by shorter breaks and runoff paths.
	// Keep its placement signals independent of the mesh's sampling interval.
	static double FormationRelief(const FPlanetTerrainParams& P, const FVector& Dir, const FVector& Gradient,
		double Slope, double Wavelength, double Amount, double LedgeHeap, FPlanetTerrainSample& S)
	{
		const double Strength = Amount * SmoothStep(0.20, 0.49, P.Strata);
		if (Strength <= 0. || Wavelength >= 9500. || P.bLava || P.Crust == (uint8)ECrust::Lunar) { return 0.; }
		const FLinearColor Regime = SlonkSurface::Regime(P);
		const double Clear = (1. - FMath::Clamp(FMath::Max3((double)S.Laid, (double)S.Held, (double)S.Geo), 0., 1.))
			* (1. - FMath::Clamp(FMath::Max3((double)S.Bank, (double)S.Salt, (double)S.Marsh), 0., 1.))
			* (1. - FMath::Clamp(FMath::Max3((double)S.Ice, (double)S.Glacier, (double)S.River), 0., 1.));
		const double Zone = Strength * Clear * (1. - Regime.B) * (1. - Regime.G) * (1. - Regime.R);
		if (Zone <= 0.) { return 0.; }
		const double Scar = FMath::Max3((double)S.Wall, (double)S.Table, (double)S.Badland);
		const double Shoulder = SmoothStep(0.13, 0.35, Slope);
		const double Bare = SmoothStep(0.10, 0.67, FMath::Max(Scar, (double)S.Rock) + 0.34 * Shoulder);
		const double Ridge = Zone * Shoulder * (0.28 + 0.72 * Bare) * (1. - SmoothStep(1.3, 2.7, Slope));
		// Loose rock also reaches the gentler toe of a tall cap.
		const double Aridity = DryRock(P);
		const double Skirt = 1. - SmoothStep(0.38, 0.95, Slope);
		double Toe = SmoothStep(0.04, 0.35, S.Wall) * Skirt;
		if (Aridity > 0. && S.Wall > 0.012f && Skirt > 0.)
		{
			// Each fall feeds a tongue of blocks, thinning out into the plain.
			// Use the same field for the low mound and both sizes of loose debris.
			const double Lobe = Fbm(Dir * (P.RadiusCm / 17800.) + P.Seed * 6.12, 3);
			const double Fan = SmoothStep(0.012, 0.27, S.Wall) * Skirt * (0.13 + 0.87 * SmoothStep(-0.24, 0.29, Lobe));
			Toe = FMath::Lerp(Toe, Fan, Aridity);
		}
		S.Scree = (float)(Zone * FMath::Max(LedgeHeap, Toe));
		// Break high scarps into offset blocks even where the slope is
		// too steep to support the regular stack of ledges.
		const double Sandstone = Zone * Scar * SmoothStep(0.35, 0.86, Slope);
		if (Ridge + Sandstone < 0.001) { return 0.; }

		const FVector Q = Dir * (P.RadiusCm / 24000.) + P.Seed * 1.89;
		const double Dip = Fbm(Q * 0.31, 3);
		const double Joint = Fbm(Q * 3.8 + FVector(5.7, 1.3, 2.6), 3);
		double Fracture = 0.;
		if (Sandstone > 0.001)
		{
			const double Break = Fbm(Q * 1.37 + FVector(11., 4., 21.), 2);
			const double Notch = 1. - SmoothStep(0.015, 0.17, FMath::Abs(Joint + 0.31 * Break));
			const double Block = SmoothStep(-0.11, 0.12, Joint - 0.38 * Break) - 0.5;
			const double Face = 640. * Block + 610. * Break - 330. * (Notch - 0.21);
			Fracture = Sandstone * Face * (1. - SmoothStep(240., 3200., Wavelength));
		}
		const double Course = 2700. + 480. * FMath::Sin(P.Seed.Y);
		const double Bed = (S.HeightCm + Dip * 4200. + Joint * 390.) / Course;
		// Smoothly vary the spacing without changing which beds meet across chunks.
		const double Phase = Bed + 0.23 * FMath::Sin(1.51 * Bed + P.Seed.Z);
		const double Index = FMath::FloorToDouble(Phase);
		const double X = Phase - Index;
		const double Hardness = 0.56 + 0.44 * FMath::Cos(Index * 4.1 + P.Seed.X);
		const double Run = SmoothStep(-0.42, 0.22, Fbm(Q * 0.82 + FVector(Index * 1.7, 17., 3.), 2));
		const double Lintel = Ridge * (0.42 + 0.58 * Hardness) * (0.14 + 0.86 * Run);
		const double Fault = SmoothStep(-0.33, 0.12, Joint);
		const double Width = 0.095 + 0.045 * (1. - Hardness);
		const double Foot = 0.5 - Width;
		const double Apron = SmoothStep(0.015, Foot, X) * (1. - SmoothStep(Foot, Foot + 0.10, X));
		const double Lip = SmoothStep(0.5, 0.5 + Width, X) * (1. - SmoothStep(0.5 + Width, 0.92, X));

		// Steer tributaries by the gradient of the larger channel. Use a
		// normalized tangent in planet space so the network crosses cube edges.
		double Cut = 0., Channel = 0.;
		if (P.bRained && !P.bAirless && SlonkLand::Wears(P))
		{
			const FVector Lean = Gradient + FVector(S.MountainSlope) * 0.28;
			const FVector Side = FVector::CrossProduct(Dir, Lean).GetSafeNormal();
			if (!Side.IsNearlyZero())
			{
				double Main, Turn, Branch, SideTurn;
				// Bend both drainage scales together, then turn the smaller
				// channels into the larger troughs. Weather only the supplied
				// side of a ridge and leave dry divides between catchments.
				const FVector Drain = Q + FVector(Dip, Joint, Dip - Joint) * 0.066;
				GullyOctave3(Drain * 2.6, Side, 13591, Main, Turn);
				const FVector Fork = (Side + FVector::CrossProduct(Side, Dir) * (0.63 * Turn)).GetSafeNormal();
				GullyOctave3(Drain * 7.4 + FVector(4., 1., 11.), Fork, 29363, Branch, SideTurn);
				const double Supply = (0.34 + 0.66 * SmoothStep(0., 0.65, S.Wet + 0.30 * S.Lie))
					* SmoothStep(0.06, 0.23, Lean.Size()) * FMath::Max(Ridge, 0.63 * Sandstone)
					* (0.42 + 0.58 * SmoothStep(-0.27, 0.31, Dip + 0.6 * Joint + S.Lie))
					* FMath::Min(1., (double)SlonkLand::SolventStrength(P, ERock::Sandstone));
				const double Trunk = SmoothStep(0.23, 0.96, -Main);
				const double Feeder = SmoothStep(0.35, 0.97, -Branch) * (1. - Trunk) * SmoothStep(-0.83, 0.24, -Main);
				Channel = Supply * (Trunk + 0.64 * Feeder);
				Cut = Supply * ((475. * Trunk - 61.) * (1. - SmoothStep(640., 5400., Wavelength))
					+ 142. * Feeder * (1. - SmoothStep(220., 1800., Wavelength)));
			}
		}
		S.Runoff = (float)Channel;
		S.Shelf = (float)(Lintel * Lip * (1. - Channel));
		S.Scree = (float)FMath::Max((double)S.Scree, Apron * Lintel * (0.67 + 0.33 * Fault));
		// Zero displacement at both ends of each course even when neighbouring
		// beds have different hardness. Broaden the riser on coarser meshes.
		// Inclined and fractured bedding can cross more than a cell
		// even on a gentle slope. Filter the lip in bed space too.
		const double Spread = SmoothStep(0.55, 0.85, P.Strata) * (1. - SmoothStep(0.08, 0.2, P.Moisture));
		const double Riser = FMath::Clamp(Wavelength * (Slope + 0.54 * Spread) / Course, Width + 0.066 * Spread, 0.49);
		const double Step = SmoothStep(0.5 - Riser, 0.5 + Riser, X) - X;
		const double Show = 1. - SmoothStep(850., 9500., Wavelength);
		const double Wall = 0.79 * Course * Lintel * Step * (1. - 0.64 * Channel);
		const double FootFill = 144. * S.Scree * (1. - Channel) * (1. - SmoothStep(320., 2200., Wavelength));
		return Show * Wall + FootFill - Cut + Fracture;
	}

	void Refine(const FPlanetTerrainParams& P, const FVector& Dir, double Slope, double MinWavelengthCm, FPlanetTerrainSample& S, const FVector& Gradient)
	{
		S.Shelf = S.Scree = S.Runoff = 0.f;
		S.Slope = (float)FMath::Min(Slope, 4.0);
		if (S.bWater || (MinWavelengthCm > 0.0 && MinWavelengthCm >= RefineStartCm)) { return; }
		const double R = P.RadiusCm;
		// Lattice coordinate with 200 m cells; the seed keeps it off the structure's lattices.
		const FVector Q = Dir * (R / RefineStartCm) + P.Seed * 7.3;
		// ---- ledges: a range's steep ground in beds (FLedgeTune). Each rises over its ledge, gently and the steeper the nearer it is to
		// the foot of the next, where what has fallen lies, then up that one's cliff; on the mean where the slope was, so the ground
		// does not move as a chunk splits into ones fine enough to show them. On rock alone, sooner on the ribs than in the hollows,
		// in some stretches and not in others; not on a canyon's walls, which have their own beds, nor in badlands, nor where the
		// ground is a cliff already (Mars's walls, at seventy degrees); and not on a moon (Strata 0.2), whose rock was never laid in
		// beds and is broken deep by what has struck it. ----
		double LedgeAdd = 0.0, LedgeFace = 0.0, LedgeHeap = 0.0;
		{
			const FLedgeTune& Tn = GLedgeTuneHere ? *GLedgeTuneHere : GLedgeTune;
			const double Outcrop = Tn.Amount <= 0.0 ? 0.0 : SmoothStep(0.24, 0.5, Slope - 0.1 * (double)S.Lie) * (1.0 - SmoothStep(1.2, 2.4, Slope)) * SmoothStep(0.25, 0.6, (double)S.Rock) * SmoothStep(0.2, 0.45, (double)P.Strata)
				* (1.0 - SmoothStep(0.0, 0.1, (double)S.Wall)) * (1.0 - SmoothStep(0.0, 0.1, (double)S.Badland)) * (1.0 - SmoothStep(0.0, 0.1, (double)S.Geo)) * (1.0 - (double)S.Laid);
			if (Outcrop > 1.0e-4)
			{
				// (How much of a set a mesh of this fineness shows: all of it where its shortest wavelength is an eighth of a bed's
				// thickness, so the finest levels agree where they meet, and from there less by as much as the cells grow, to none: what
				// the ground moves by as a chunk splits, and stands apart by from a coarser one beside it, goes with the cells, a few
				// pixels at every level. The crags sooner gone than the rest, so chunks of five kilometres, whose slope is their own
				// cells', have none to change by.)
				const auto Shows = [MinWavelengthCm](double Cm, double Gone) { return 1.0 - FMath::Clamp((MinWavelengthCm - 0.125 * Cm) / ((Gone - 0.125) * Cm), 0.0, 1.0); };
				const double CragShows = Shows(Tn.CragCm, 1.4), BigShows = Shows(Tn.BedCm, 1.8), FineShows = Shows(Tn.FineCm, 1.8);
				{
					// (The beds dip across the hillside, by a tenth to a third, and wave over kilometres; and their edges run in and out over
					// tens of metres, as they break along joints. Level, they drew the hill's contours round it, like rice terraces.)
					const double Dip = FbmN(Q * 0.13 + FVector(8.8, 3.1, 0.7), 2, 2.0, 0.5) * 16000.0 + FbmN(Q * 0.45 + FVector(5.7, 7.2, 1.6), 2, 2.0, 0.5) * 6000.0;
					const double Joints = FbmN(Q * 1.7 + FVector(2.4, 6.6, 9.9), 3, 2.0, 0.55) * 900.0 + FbmN(Q * 9.0 + FVector(4.1, 0.3, 5.2), 3, 2.0, 0.6) * 220.0;
					const double Where = SmoothStep(-0.25, 0.2, FbmN(Q * 0.8 + FVector(1.9, 9.3, 3.5), 3, 2.0, 0.5));
					const double At = S.HeightCm + Dip + Joints;
					double Steeper = 0.0;
					// (Lasts: how far a bed runs on before it gives out, in the lattice's cells. Show: how much of the set this mesh shows.
					// bFaces: its cliffs are ones to a tree or a boulder, and not steps to walk up.
					// Each set lies by the hillside's height, not on the ground the greater one makes of it: on a crag's cliff, eight times as
					// steep as the hillside, one laid on that had cliffs eight times as steep again, a wall one cell wide. And what its
					// cliffs are to all but the height is the same at every level, or trees and boulders changed as a chunk split.)
					const auto Bed = [&](double Cm, double Salt, double Share, double Show, double Lasts, bool bFaces)
					{
						const double Z0 = At / Cm, Z = Z0 + 0.25 * FMath::Sin(2.1 * Z0 + Salt), Thick = Cm / (1.0 + 0.525 * FMath::Cos(2.1 * Z0 + Salt));
						const double No = FMath::FloorToDouble(Z), Fr = Z - No;
						// (Hard ones and soft; and each hard here and soft there along its own length, so it stands out for some tens of
						// metres and is buried again.)
						const double Hs = FMath::Sin(No * 12.9898 + Salt) * 43758.5453, Hard = 0.2 + 0.8 * SmoothStep(0.15, 0.55, Hs - FMath::FloorToDouble(Hs));
						const double Runs = SmoothStep(-0.12, 0.08, FbmN(Q * Lasts + FVector(No * 7.13 + Salt, No * 3.71, 2.2), 2, 2.0, 0.5));
						const double Stands = Share * Hard * Runs;
						// Over its ledge, which steepens to the cliff's foot where what has fallen lies, and up its cliff, three quarters of
						// the way along it: how high above the plain hillside, for a cliff that takes Riser of the way, and how far up the
						// cliff (U). The cliff's middle is the same however wide it is: widened from its top down, for a coarser mesh, it
						// slid by metres from one level to the next. And the shape is nothing at the bed's foot and at its top, so it meets
						// the beds under and over it however much less they stand out. What puts the ground back on the mean where it was is
						// therefore the hillside's, by how much a bed stands out on the whole (FLedgeTune::Stands), and not the bed's own:
						// that changed from one to the next, and where two met the ground jumped, by metres, in a wall one cell wide with a
						// saw's teeth.
						constexpr double Middle = 0.75, Heap = 0.8, From = 0.1;
						if (Show > 0.0)
						{
							// (Its cliff no narrower than some three of the mesh's cells, or its lip came out as a saw's teeth.)
							const double Spread = FMath::Clamp(Tn.Formations, 0., 1.) * SmoothStep(0.55, 0.85, P.Strata)
								* (1. - SmoothStep(0.08, 0.2, P.Moisture));
							const double Riser = FMath::Clamp(1.5 * MinWavelengthCm * FMath::Max(Slope + 0.55 * Spread, 0.2) / Thick,
								FMath::Lerp(Tn.Riser, FMath::Max(Tn.Riser, 0.29), Spread), 0.5);
							const double Fo = FMath::Sin(UE_DOUBLE_TWO_PI * From);
							const double Mean = 0.5 - Tn.Ledge * (0.5 - Heap * Fo / UE_DOUBLE_TWO_PI) - (1.0 - Tn.Ledge) * (1.0 - Middle);
							const double Along = Fr - Heap * (FMath::Sin(UE_DOUBLE_TWO_PI * (Fr - From)) + Fo) / UE_DOUBLE_TWO_PI;
							const double Up = SmoothStep(0.0, 1.0, FMath::Clamp((Fr - Middle) / Riser + 0.5, 0.0, 1.0));
							LedgeAdd += ((Tn.Ledge * Along + (1.0 - Tn.Ledge) * Up - Fr) * Thick * Stands + Mean * Cm * Share * Tn.Stands) * Show;
						}
						if (bFaces)
						{
							// (How much steeper than the hillside its cliff is; the ledge under it, gentler, counts as the hillside: what
							// reads the slope changes the height too, and a cliff's foot is where it would have changed at once.)
							const double U = FMath::Clamp((Fr - Middle) / Tn.Riser + 0.5, 0.0, 1.0), Foot = Middle - 0.5 * Tn.Riser;
							Steeper += Stands * FMath::Max((1.0 - Tn.Ledge) * 6.0 * U * (1.0 - U) / Tn.Riser - 1.0, 0.0);
							LedgeFace = FMath::Max(LedgeFace, Stands * SmoothStep(0.05, 0.3, U) * (1.0 - SmoothStep(0.85, 1.0, U)));
							LedgeHeap = FMath::Max(LedgeHeap, Stands * SmoothStep(Foot - 0.3, Foot, Fr) * (1.0 - SmoothStep(0.0, 0.1, U)));
						}
					};
					// (The crags, where the ground is steepest and on the ribs: cliffs of thirty metres and more, seen from kilometres off.)
					const double Crags = Tn.Amount * SmoothStep(0.34, 0.6, Slope - 0.16 * (double)S.Lie) * Outcrop;
					if (Crags > 0.0) { Bed(Tn.CragCm, P.Seed.Z + 0.6, Crags, CragShows, 0.4, true); }
					Bed(Tn.BedCm, P.Seed.X, Tn.Amount * Outcrop * FMath::Max(Where, LedgeFace), BigShows, 1.6, true);
					// (The finer ones on what stands out of the greater, and hardly between.)
					if (FineShows > 0.0) { Bed(Tn.FineCm, P.Seed.Y + 1.7, 0.75 * Tn.Amount * Outcrop * FMath::Max(LedgeFace, 0.15 * Where), FineShows, 6.0, false); }
					// (As steep as it stands there for what reads the slope, and never gentler than the hillside is.)
					S.Slope = (float)FMath::Clamp(Slope * (1.0 + Steeper), 0.0, 4.0);
				}
			}
		}
		const FLedgeTune& SurfaceTune = GLedgeTuneHere ? *GLedgeTuneHere : GLedgeTune;
		LedgeAdd += FormationRelief(P, Dir, Gradient, Slope, MinWavelengthCm,
			SurfaceTune.Amount * SurfaceTune.Formations, LedgeHeap, S);

		// Three regimes of the coarse slope: cliff (over about 40 degrees), the slopes under it, the flats.
		const double Cliff = FMath::Max(SmoothStep(0.7, 1.3, Slope), LedgeFace * SmoothStep(0.7, 1.3, (double)S.Slope));
		const double Talus = SmoothStep(0.18, 0.5, Slope) * (1.0 - Cliff);
		const double Flat = 1.0 - SmoothStep(0.12, 0.4, Slope);
		// Mountain and crater rock is rock on gentler ground too.
		const double Rocky = FMath::Max(Cliff, SmoothStep(0.45, 0.9, (double)S.Rock) * SmoothStep(0.3, 0.7, Slope));
		// Erosion smooths an atmosphere's flats; airless regolith stays lumpier.
		const double Air = P.bAirless ? 1.4 : 1.0;
		double Add = 0.0;
		// Fractured rock: ridged noise from 50 m down, sharp creases, about four metres at the top octave.
		if (Rocky > 0.002)
		{
			const int32 Oct = OctavesFor(RefineStartCm / 4.0, MinWavelengthCm, 12, 2.0);
			const double Rk = Ridged(Q * 4.0 + FVector(3.7, 1.1, 9.2), Oct, 2.0, 0.62, 0.8) - 0.45;
			// (On a ledge's cliff less: its own height is no more than that.)
			Add += Rk * 450.0 * Rocky * (1.0 - 0.65 * LedgeFace) * (1. - 0.72 * S.Shelf);
		}
		// Talus and colluvium: smooth lumps from 60 m down, with boulders where the cell can show them.
		if (Talus > 0.002)
		{
			const int32 Oct = OctavesFor(RefineStartCm / 3.3, MinWavelengthCm, 10, 2.0);
			Add += FbmN(Q * 3.3 + FVector(0.0, 5.5, 2.2), Oct, 2.0, 0.5) * 320.0 * Talus * Air * (1. - 0.65 * S.Shelf);
			if (MinWavelengthCm > 0.0 && MinWavelengthCm < 800.0)
			{
				// Boulders (Boulders()): the crater field's feature points with an upturned profile, in two sizes, and only in
				// the patches a slow noise picks out so they lie in fans and trains rather than evenly.
				// (And along the foot of a ledge's cliff, whatever the patch: they came off it.)
				const double Field = FMath::Max(SmoothStep(-0.05, 0.35, FbmN(Q * 2.0 + FVector(1.0, 9.0, 4.0), 2, 2.0, 0.5)), LedgeHeap) * Talus;
				if (Field > 0.01)
				{
					Add += Boulders(Dir * (R / 2200.0) + P.Seed * 3.1, 0.12 * Field) * 450.0 * Field;
					if (MinWavelengthCm < 300.0) { Add += Boulders(Dir * (R / 600.0) + P.Seed * 5.7, 0.3 * Field) * 140.0 * Field; }
				}
			}
		}
		// Talus beneath the cliff. Keep the runnels through it open.
		if (S.Scree > 0.f && S.Wall > 0.f)
		{
			Add += DryRock(P) * 390. * S.Scree * S.Scree * (1. - S.Runoff) * (1. - Cliff)
				* SmoothStep(0., 0.18, S.Wall) * (1. - SmoothStep(800., 8600., MinWavelengthCm));
		}
		// Badlands: the soft beds cut into a dense net of gullies between knife-edged ridges, forty metres deep at a
		// hundred-metre spacing and finer down to the cell, slopes near forty degrees; about the structure's height (the
		// ridged noise averages 0.63), so a chunk does not rise or sink by the badlands' depth as it splits past 200 m.
		const double Bad = (double)S.Badland * (1.0 - Cliff);
		if (Bad > 0.002)
		{
			const int32 Oct = OctavesFor(10000.0, MinWavelengthCm, 6, 2.2);
			const double Rills = Ridged(Q * (RefineStartCm / 10000.0) + FVector(2.9, 8.1, 4.6), Oct, 2.2, 0.5, 0.7) - 0.63;
			double Relief = Rills;
			const double Weathered = DryRock(P) * FMath::Clamp(SurfaceTune.Amount * SurfaceTune.Formations, 0., 1.)
				* (1. - FMath::Max3(S.Ice, S.Glacier, S.River)) * (1. - FMath::Max3(S.Bank, S.Laid, S.Held));
			if (Weathered > 0.)
			{
				// Broad dry washes link the pockets of alluvium. Preserve sharp
				// gullies on the divides but bury most of them on the wash floor.
				const double Drain = Fbm(Q * 0.32 + FVector(7.3, 4.1, 8.2), 3);
				const double Divide = SmoothStep(0.025, 0.34, FMath::Abs(Drain));
				const double Bank = Fbm(Q * 1.1 + FVector(2.8, 5.4, 3.3), 2);
				// A narrower secondary cut crosses the bank and runs out on
				// the flat. Retain its depth even where the fine rills fade.
				const double Tributary = 1. - SmoothStep(0.015, 0.23, FMath::Abs(Bank + 0.26 * Drain));
				const double Worn = (0.145 + 0.81 * Divide) * Rills + 0.34 * (Divide - 0.5)
					+ (0.13 + 0.26 * Divide) * Bank - (0.14 + 0.14 * Divide) * (Tributary - 0.38);
				Relief = FMath::Lerp(Rills, Worn, Weathered);
			}
			Add += Relief * 4000.0 * Bad;
		}
		// Soil, sand and regolith: gentle hummocks from 200 m down to the decimetre.
		if (Flat > 0.002)
		{
			const int32 Oct = OctavesFor(RefineStartCm, MinWavelengthCm, 11, 2.0);
			const double Dry = 1.0 - 0.5 * S.Wet;
			Add += FbmN(Q + FVector(7.7, 0.0, 4.4), Oct, 2.0, 0.45) * 150.0 * Flat * Dry * Air * (1.0 - Bad);
		}
		// A strange world's own geology: what it makes of the last two hundred metres where the field marks it. A mesh
		// too coarse for a shape still carries it, lower and blunter the coarser it is (Carries), down to none where the
		// refinement itself begins: a forest of spires or a field of crystal runs on for kilometres and sharpens as it
		// is neared, instead of ending where the fine chunks do.
		const double Geo = SmoothStep(0.1, 0.5, (double)S.Geo);
		double GeoRock = 0.0;
		if (Geo > 0.002)
		{
			const bool bFull = MinWavelengthCm <= 0.0;
			// The share of a shape a mesh of this fineness carries: all of it to FullCm of wavelength, none from GoneCm.
			const auto Carries = [bFull, MinWavelengthCm](double FullCm, double GoneCm) { return bFull ? 1.0 : 1.0 - SmoothStep(FullCm, GoneCm, MinWavelengthCm); };
			switch (P.Geology)
			{
			case EGeology::Polygons:
				// A pan lies level: what the soil and the talus raised is smoothed away.
				Add *= 1.0 - 0.85 * Geo;
				break;
			case EGeology::Glass:
				Add *= 1.0 - 0.95 * Geo;
				break;
			case EGeology::Terraces:
			{
				// How much of the stepping the ground takes: none on a cliff, nor on a mesh too coarse for a tread. The
				// soil's hummocks are smoothed by the same share, so the ground is its own again where the stepping ends.
				const double Stepping = Geo * Carries(3000.0, 12000.0) * FMath::Max(1.0 - Cliff * 2.0, 0.0);
				if (Stepping > 0.0)
				{
					// The slope stepped into treads six metres one above the next: each level for three quarters of its
					// width, then the riser up to the next, with a low rim along the lip the riser comes up to, so every
					// tread is dammed into a pool. The treads lie along the contours of the ground the structure and a
					// little of the soil's hummocks make, so each is a pool's shape.
					const double Step = 600.0;
					const double Base = S.HeightCm + Add * (1.0 - 0.8 * Stepping);
					const double Lv = Base / Step, Fl = FMath::FloorToDouble(Lv), Fr = Lv - Fl;
					const double Rim = 30.0 * SmoothStep(0.86, 0.95, Fr) * (1.0 - SmoothStep(0.95, 1.0, Fr));
					const double Stepped = (Fl + SmoothStep(0.72, 0.95, Fr) + 0.335) * Step + Rim;
					Add = FMath::Lerp(Base, Stepped, Stepping) - S.HeightCm;
				}
				break;
			}
			case EGeology::Crystals:
			{
				// Columns nine metres across, each cut off level at a height of its own up to fourteen metres over or
				// under the ground's, in clumps a few hundred metres across; and prisms thirty metres through standing
				// eighteen to forty metres out of them at their middles, a cell in five of a lattice of their own where
				// the clumps are thickest: each prism's faces its cell's own walls, its top cut on a slant of its own
				// (three fifths to five quarters of that height across it).
				const double Clump = SmoothStep(-0.15, 0.25, FbmN(Q * 1.5 + FVector(5.0, 2.0, 8.0), 2, 2.0, 0.5));
				const double Columns = Carries(1800.0, 6000.0), Prisms = Carries(6000.0, 20000.0);
				if (Columns > 0.0)
				{
					double Edge = 0.0;
					const uint32 Cell = NearestCell(Dir * (R / 900.0) + P.Seed * 2.9, Edge);
					Add += (((Cell >> 24) & 255) / 255.0 - 0.5) * 2800.0 * Clump * Geo * Columns;
				}
				if (Prisms > 0.0)
				{
					double Edge = 0.0;
					FVector From;
					uint32 M = NearestCell(Dir * (R / 3000.0) + P.Seed * 4.3, Edge, &From) * 2654435761u;
					M ^= M >> 15; M *= 2246822519u; M ^= M >> 13;
					// Whether a cell holds a prism is the cell's own: by the clumps at its point, not at the sample (a prism
					// was cut off along the clumps' contours where they crossed its cell), and one that only just stands
					// stands low, so none is cut off sheer where the mark thins either.
					const double ClumpAtCell = SmoothStep(-0.15, 0.25, FbmN((Q - From * (3000.0 / RefineStartCm)) * 1.5 + FVector(5.0, 2.0, 8.0), 2, 2.0, 0.5));
					const double Stands = SmoothStep(0.0, 0.04, 0.22 * Geo * (0.3 + 0.7 * ClumpAtCell) - (M & 1023) / 1023.0);
					if (Stands > 0.0)
					{
						const double Tall = 1800.0 + 2200.0 * (((M >> 10) & 255) / 255.0);
						const FVector Lean(((M >> 18) & 15) / 7.5 - 1.0, ((M >> 22) & 15) / 7.5 - 1.0, ((M >> 26) & 15) / 7.5 - 1.0);
						const double Cut = FMath::Clamp(1.0 + 0.5 * FVector::DotProduct(From, Lean), 0.6, 1.25);
						// Sheer to within a metre of the cell's wall, where the face comes down to the columns.
						Add += Tall * Cut * FMath::Min(1.0, Edge * 12.0) * Geo * Prisms * Stands;
					}
				}
				GeoRock = Geo;
				break;
			}
			case EGeology::Spires:
			{
				// Hoodoos: a spire to a cell of forty metres where the forest is thick, each fourteen to thirty-six metres
				// through at its foot and twenty-five to fifty-five tall, steep-sided under a blunt head; and needles a
				// third the size between them. A mesh too coarse to stand a spire on (fewer than two of its cells across
				// the foot) carries it broader, to at most nine tenths of its cell, and somewhat lower for it: the same
				// spire in the same place, fat far off and slimming as it is neared.
				const double Hoodoos = Carries(8000.0, 20000.0), Needles = Carries(700.0, 1400.0);
				if (Hoodoos > 0.0)
				{
					const double CellCm = 4000.0;
					const FCraterHit Big = NearestCrater(Dir * (R / CellCm) + P.Seed * 6.1, 0.75 * Geo);
					// (No spire within reach leaves the hit's radius 0: nothing to broaden or to divide by.)
					if (Big.Radius > 0.0)
					{
						const double Broader = bFull ? 1.0 : FMath::Clamp(MinWavelengthCm * 0.5 / (Big.Radius * CellCm), 1.0, 0.9 / Big.Radius);
						if (Big.Dist < Big.Radius * Broader)
						{
							// A spire the thinning mark only just leaves standing stands low, so none is cut off sheer along
							// the forest's edge.
							const double Stands = SmoothStep(0.0, 0.08, 0.75 * Geo - Big.Gate);
							const double r = Big.Dist / (Big.Radius * Broader);
							Add += FMath::Pow(FMath::Max(1.0 - r * r * r, 0.0), 0.7) * (0.45 + 0.55 * Big.Depth) * 5500.0 * Geo * Hoodoos * Stands / (1.0 + 0.35 * (Broader - 1.0));
						}
					}
				}
				if (Needles > 0.0)
				{
					const FCraterHit Small = NearestCrater(Dir * (R / 1400.0) + P.Seed * 8.3, 0.6 * Geo);
					if (Small.Dist < Small.Radius)
					{
						const double r = Small.Dist / Small.Radius;
						Add += FMath::Pow(FMath::Max(1.0 - r * r, 0.0), 0.8) * Small.Depth * 1500.0 * Geo * Needles * SmoothStep(0.0, 0.08, 0.6 * Geo - Small.Gate);
					}
				}
				GeoRock = 0.8 * Geo;
				break;
			}
			default: break;
			}
		}
		// (The ledges stand and lie tens of metres off the hillside, where the rest is some metres: by the water, and by the sea, they
		// lower it by no more than half its height over the water, as the gullies and small valleys do, or a lake with steep
		// shores had dry hollows beside it far under its level. Eased out with how much the water is beside it (ShoreW), and by a
		// river further out than that, by its own level (LowerCm): its floodplain gives out within tens of metres in a gorge, and
		// the foot of the wall past it was taken up to 18 m under the river.)
		if (LedgeAdd < 0.0 && !P.bAirless)
		{
			LedgeAdd = FMath::Max(LedgeAdd, -FMath::Min(0.5 * FMath::Max(S.HeightCm, 0.0), (double)S.LowerCm));
			if (S.ShoreCm > 0.0) { LedgeAdd = FMath::Lerp(LedgeAdd, FMath::Max(LedgeAdd, -0.5 * FMath::Max(S.HeightCm - S.ShoreCm, 0.0)), SmoothStep(0.0, 0.3, (double)S.ShoreW)); }
		}
		Add += LedgeAdd;
		// Shallow continuous ribs beneath the loose scatter. Use planet coordinates
		// throughout and fade with the shortest wavelength supported by this chunk.
		const double Detail = SurfaceTune.SurfaceRelief * SurfaceTune.Amount * (1. - SmoothStep(65., 620., MinWavelengthCm));
		if (Detail > 0. && S.Geo < 1.f && S.Ice < 1.f)
		{
			const FLinearColor Regime = SlonkSurface::Regime(P);
			const double Mantle = (1. - S.Laid) * (1. - S.Salt) * (1. - S.Marsh) * (1. - S.Bank)
				* (1. - S.Geo) * (1. - S.Ice) * (1. - S.Held) * (1. - S.River);
			const double Bare = SmoothStep(0.04, 0.50, Slope + 0.25 * S.Rock + 0.18 * Regime.G);
			const FVector Bed = Dir * (R / 5200.) + P.Seed * 4.13;
			const double Band = SmoothStep(-0.24, 0.23, Fbm(Bed, 3));
			// Impact plains lack coherent beds. A low-strata lava field can
			// still have continuous pressure ridges in its solidified crust.
			const double Width = FMath::Max(SmoothStep(0.20, 0.47, (double)P.Strata), (double)Regime.G)
				* (1. - Regime.R) * (1. - Regime.B);
			const double Extent = Detail * Mantle * Bare * Band * Width;
			if (Extent > 0.001)
			{
				const double Joint = Fbm(Bed * 8.8 + FVector(6., 13., 2.), 3);
				const double Fault = Fbm(Bed * 2.3 + FVector(5., 2., 11.), 2);
				const double Layers = P.Strata * (1. - Regime.G) * (1. - Regime.R);
				const double Plane = (S.HeightCm + 116. * Joint + 630. * Fault) / 185.;
				const double Rib = SmoothStep(-0.29, 0.38, FMath::Sin(Plane) + 0.65 * Joint);
				const double Block = SmoothStep(-0.21, 0.16, Joint + 0.54 * Fault);
				const double Fracture = Fbm(Bed * 34.0, 2) * (1. - SmoothStep(30., 180., MinWavelengthCm));
				Add += Extent * Block * (39. + 72. * Layers * Rib + 44. * Regime.G + 28. * Fracture);
			}
		}
		if (P.Volcanic > 0.f && !P.bRained)
		{
			double Bare = 0.0;
			Add += LavaAt(P, Dir, MinWavelengthCm, RefineStartCm, Bare);
		}
		// Craters under the structure's (ImpactsAt()), down to the finest a mesh can show.
		if (P.Craters > 0.f && !P.bRained)
		{
			const FImpacts Hit = ImpactsAt(P, Dir, MinWavelengthCm, RefineStartCm, FMath::Min(MariaAt(P, Dir) * 1.25, 1.0));
			const double Old = 1.0 - SlonkPlumes::CutAt(P, Dir, TNumericLimits<double>::Max()).Young;
			Add += Hit.Cm * Old;
			S.Crater = (float)FMath::Max((double)S.Crater, Hit.Bright * Old);
		}
		// Keep the coast where it is: the refinement fades out over the first few metres above the sea, or above a lake or a
		// river beside it (ShoreCm), so no dry hollow sinks under the water's level at its edge.
		if (!P.bAirless) { Add *= SmoothStep(0.0, 600.0, S.HeightCm - S.ShoreCm); }
		S.HeightCm += Add;
		S.GroundCm += Add;
		// Expose the lip, then grade into fine debris on the apron.
		if (S.Shelf > 0.f || S.Scree > 0.f || S.Runoff > 0.f)
		{
			S.Rock = FMath::Max(S.Rock, FMath::Clamp(1.4f * S.Shelf + 0.28f * S.Scree + 0.42f * S.Runoff, 0.f, 1.f));
		}
		// (Not on a delta's plain, which buries it.)
		S.Rock = (float)FMath::Clamp(FMath::Max((double)S.Rock, (Rocky * 0.9 + Talus * 0.35) * (1.0 - S.Laid)), 0.0, 1.0);
		// Crystal and spire are bare rock, whatever ground they stand out of.
		if (GeoRock > 0.0) { S.Rock = (float)FMath::Clamp(FMath::Max((double)S.Rock, GeoRock * (1.0 - S.Laid)), 0.0, 1.0); }
	}

	FPlanetTerrainSample SampleStructure(const FPlanetTerrainParams& P, const FVector& Dir, double MinWavelengthCm)
	{
		return SampleStructureImpl(P, Dir, MinWavelengthCm, false);
	}

	FPlanetTerrainSample SampleStructureGround(const FPlanetTerrainParams& P, const FVector& Dir, double MinWavelengthCm) { return SampleStructureImpl(P, Dir, MinWavelengthCm, false, true); }
	double SampleStructureHeightCm(const FPlanetTerrainParams& P, const FVector& Dir, double MinWavelengthCm)
	{
		return SampleStructureImpl(P, Dir, MinWavelengthCm, true).HeightCm;
	}

	FPlanetTerrainSample Sample(const FPlanetTerrainParams& P, const FVector& Dir, double MinWavelengthCm)
	{
		FHillside Hill;
		return Sample(P, Dir, MinWavelengthCm, Hill);
	}

	FPlanetTerrainSample Sample(const FPlanetTerrainParams& P, const FVector& Dir, double MinWavelengthCm, FHillside& OutHill)
	{
		FPlanetTerrainSample S = SampleStructure(P, Dir, MinWavelengthCm);
		OutHill = FHillside{ S.HeightCm, FVector::ZeroVector };
		if (S.bWater || (MinWavelengthCm > 0.0 && MinWavelengthCm >= RefineStartCm)) { return S; }
		// Slope from structure samples SlopeStepCm apart along the tangent plane, the distance the chunks use.
		const double EpsCm = FMath::Max(MinWavelengthCm * 0.5, SlopeStepCm * 0.5);
		const FVector E = FVector::CrossProduct(FMath::Abs(Dir.Z) < 0.9 ? FVector::ZAxisVector : FVector::XAxisVector, Dir).GetSafeNormal();
		const FVector N = FVector::CrossProduct(Dir, E).GetSafeNormal();
		const double He0 = SampleStructureHeightCm(P, (Dir - E * (EpsCm / P.RadiusCm)).GetSafeNormal(), MinWavelengthCm);
		const double He1 = SampleStructureHeightCm(P, (Dir + E * (EpsCm / P.RadiusCm)).GetSafeNormal(), MinWavelengthCm);
		const double Hn0 = SampleStructureHeightCm(P, (Dir - N * (EpsCm / P.RadiusCm)).GetSafeNormal(), MinWavelengthCm);
		const double Hn1 = SampleStructureHeightCm(P, (Dir + N * (EpsCm / P.RadiusCm)).GetSafeNormal(), MinWavelengthCm);
		const double Gx = (He1 - He0) / (2.0 * EpsCm), Gy = (Hn1 - Hn0) / (2.0 * EpsCm);
		OutHill.Slope = E * Gx + N * Gy;
		Refine(P, Dir, FMath::Sqrt(Gx * Gx + Gy * Gy), MinWavelengthCm, S, OutHill.Slope);
		return S;
	}

	double SurfaceHeightCm(const FPlanetTerrainParams& P, const FVector& Dir)
	{
		const FPlanetTerrainSample S = Sample(P, Dir, 0.0);
		// (Over water, the water's: a lake's or a river's level, the sea's 0.)
		return S.bWater ? FMath::Max(S.WaterCm, 0.0) : OverSeaCm(P, S.HeightCm);
	}

	double DeepestCm(const FPlanetTerrainParams& P)
	{
		if (!P.bAirless || P.bBareSphere) { return 0.0; }
		// (Its hills and the small craters of a moon with air go a little under it.)
		double Deep = 0.35 * P.ReliefCm;
		// (Its greatest crater's floor, which is the deepest, and four fifths as much again for those one within another: on a small moon
		// far more than its relief.)
		if (!P.bRained && P.Craters > 0.f)
		{
			const double Dcm = 0.5 * P.RadiusCm / FMath::Max((double)P.CraterScale, 0.1), X = Dcm / SimpleCraterCm(P.RadiusCm);
			Deep = FMath::Max(Deep, 1.8 * 0.2 * Dcm * (X <= 1.0 ? 1.0 : FMath::Pow(X, -0.7)) * P.CraterDepth);
		}
		return FMath::Min(Deep, 0.2 * P.RadiusCm);
	}
	double LowestCm(const FPlanetTerrainParams& P) { return FMath::Min(FMath::Max(1.5 * P.ReliefCm, DeepestCm(P)), 0.2 * P.RadiusCm); }
	double RainShareAt(const FPlanetTerrainParams& P, const FVector& Dir) { return P.PolarSeas > 0.f ? FMath::Lerp(1.0, PolarRain(Dir.Z / FMath::Max(Dir.Size(), 1e-9)), (double)P.PolarSeas) : 1.0; }
	double BedsOf(const FPlanetTerrainParams& P)
	{
		const double Laid = SmoothStep(0.2, 0.6, (double)P.Strata);
		return P.bRained ? FMath::Lerp(1.0, Laid, FMath::Clamp((double)P.PolarSeas, 0.0, 1.0)) : Laid;
	}

	double GeologyReliefCm(const FPlanetTerrainParams& P, float Geo)
	{
		// As Refine shapes them: a prism of fifty metres on a column fourteen over the ground; a hoodoo of fifty-five
		// with a needle of fifteen on its shoulder; a riser of six and its rim.
		double TallCm = 0.0;
		switch (P.Geology)
		{
		case EGeology::Crystals: TallCm = 6400.0; break;
		case EGeology::Spires: TallCm = 7000.0; break;
		case EGeology::Terraces: TallCm = 650.0; break;
		default: return 0.0;
		}
		return TallCm * SmoothStep(0.1, 0.5, (double)Geo);
	}

	double LedgeReliefCm(const FPlanetTerrainParams& P, const FPlanetTerrainSample& S)
	{
		// (By the slope as Refine leaves it, never gentler than the hillside's: every place that has any, and some that have none.
		// Account separately for local shelves on less rocky ground.)
		const FLedgeTune& Tn = GLedgeTuneHere ? *GLedgeTuneHere : GLedgeTune;
		if (Tn.Amount <= 0.0 || S.bWater) { return 0.0; }
		const double Original = 3000.0 * Tn.Amount * SmoothStep(0.1, 0.3, (double)S.Slope) * SmoothStep(0.25, 0.4, (double)S.Rock) * SmoothStep(0.2, 0.3, (double)P.Strata);
		// Regional beds also cross shoulders with little exposed rock.
		return Original + 2100. * Tn.Amount * Tn.Formations * SmoothStep(0.1, 0.3, S.Slope) * SmoothStep(0.2, 0.4, P.Strata);
	}

	double MariaAt(const FPlanetTerrainParams& P, const FVector& Dir)
	{
		if (P.Maria <= 0.f) { return 0.0; }
		const FVector Q = Dir * FMath::Max((double)P.ContinentScale, 0.1) + P.Seed;
		return SmoothStep(0.55, 0.7, FbmN(Q * 1.3 + FVector(17.0, 0.0, 0.0), 3, 2.0, 0.5) * 0.5 + 0.5) * P.Maria;
	}

	double StratumHardness(const FPlanetTerrainParams& P, float Stratum)
	{
		// (StairAt's: eight beds, each a hardness of its own from the world's seed.)
		const int32 L = FMath::Clamp(FMath::FloorToInt32(Stratum * 8.f), 0, 7);
		return 0.35 + ((Hash3(L * 3 + 2, 29, (int64)(P.Seed.Y * 10.0)) & 255) / 255.0) * 0.65;
	}
}
