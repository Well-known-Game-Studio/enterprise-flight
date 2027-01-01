#pragma once

#include "CoreMinimal.h"

namespace SlonkAlpine
{
	// Mountain valleys are controlled by local relief and runoff. Keep the
	// prevailing profile of dry basins, plains and submerged lake beds.
	inline double Strength(double ReliefCm, double Moisture)
	{
		return FMath::SmoothStep(12000., 50000., ReliefCm) * FMath::SmoothStep(0.08, 0.42, Moisture);
	}

	// Small catchments retain steep spurs. Drainage from several tributaries
	// grades the valley into a gentler floor. Area is in square kilometres.
	inline double FallFactor(double AreaKm2, double Mountain)
	{
		// The sharp falloff separates narrow rock spurs from the channels
		// between them. Large streams retain shallow longitudinal grades.
		return 1.0 + Mountain * (1.72 / (1.0 + AreaKm2 * 16.0) - 0.12);
	}

	inline double Exposure(double TargetCm, double SnowlineCm, double ReliefCm, double Moisture)
	{
		const double Band = FMath::SmoothStep(0.25, 0.75, TargetCm / FMath::Max(SnowlineCm, 2.e5));
		return Band * Strength(ReliefCm, Moisture);
	}

	// Intact rock can hold a steep scarp. Loose debris at the base still
	// settles at the original angle. Strike includes the exposure mask.
	inline double ScarpLimit(double BaseSlope, double Mountain, double Strike)
	{
		return BaseSlope * (1.0 + 0.75 * Mountain + 0.45 * Strike);
	}

	inline double UpliftCm(double ReliefCm, double Mountain, double Strike)
	{
		return FMath::Min(ReliefCm, 1.25e5) * (0.32 * Mountain + 0.72 * Strike);
	}

	// Broad weak saddles alternate with steep blocks along a fold.
	// Vary the cap in both the erosion solve and its final slope limiter.
	inline double Massif(const FVector& Km, const FVector& Seed)
	{
		const FVector Q = Km + 13.7 * Seed;
		const double A = FVector::DotProduct(Q, FVector(0.51, 0.23, -0.32));
		const double B = FVector::DotProduct(Q, FVector(-0.37, 0.72, 0.48));
		return 0.64 * FMath::Sin(A + 1.1 * FMath::Sin(B * 0.47)) + 0.36 * FMath::Sin(1.37 * B - 0.25 * A);
	}

	// A small depression on a broad crest traps snow, but is a poor
	// glacier bed. Give a trunk trough a wider, flatter cross section
	// where both the 800 m and 1.6 km surroundings rise above the bed.
	inline double ConfinementCm(double LocalCm, double WideCm)
	{
		const double Basin = FMath::SmoothStep(-3000., 14500., WideCm);
		const double Local = FMath::Max(0., LocalCm);
		return FMath::Min(Local * 1.75, Local * (0.15 + 0.85 * Basin) +
			0.32 * Basin * FMath::Max(0., WideCm - Local));
	}

	// Ice thickens where the floor falls away below its surroundings.
	// The fill never rises to the enclosing ridge. Taper down-valley
	// below the snowline, and leave the coast and lowlands untouched.
	inline double TongueCm(double BelowRimCm, double ElevationCm, double LineCm, double Moisture)
	{
		const double Snow = FMath::SmoothStep(-65000., 8000., ElevationCm - LineCm);
		const double Supply = Snow * FMath::SmoothStep(0.12, 0.54, Moisture) * FMath::SmoothStep(4.e4, 1.7e5, ElevationCm);
		const double Depth = FMath::Max(BelowRimCm - 1800., 0.);
		return Supply * 7200. * Depth / (Depth + 11500.);
	}

	// Concentrated flow infills the trough and carries ice below the
	// local snowline. Isolated hanging hollows keep a thinner cover.
	inline double MovingIceCm(double TroughCm, double ElevationCm, double LineCm, double Moisture, double Delivery)
	{
		const double Trunk = FMath::SmoothStep(0.10, 0.76, Delivery);
		const double Thickness = TongueCm(TroughCm, ElevationCm, LineCm - 39000. * Trunk, Moisture);
		return FMath::Min(0.88 * FMath::Max(0., TroughCm), Thickness * (0.72 + 1.22 * Trunk));
	}

	// Long, dipping belts of resistant rock broken up by a cross fold.
	// Planet coordinates keep strike continuous across tiles and cube faces.
	// Filter out the narrow limbs before the coarsest grid undersamples them.
	inline double Resistance(const FVector& PositionKm, const FVector& Seed, double CellKm)
	{
		const FVector Q = PositionKm + Seed * 13.7;
		const double Along = FVector::DotProduct(Q, FVector(0.83, -0.41, 0.38));
		const double Across = FVector::DotProduct(Q, FVector(0.32, 0.91, 0.26));
		const double Fold = 0.48 * Along + 0.65 * FMath::Sin(0.28 * Along - 0.4 * Across) + 1.34 * FMath::Sin(0.21 * Across) + 0.48 * FMath::Sin(0.39 * Q.Z);
		const double Edge = FMath::Abs(FMath::Sin(Fold));
		const double Limb = FMath::Lerp(1.0 - Edge, 1.0 - Edge * Edge, FMath::Square(FMath::Sin(0.26 * Across)) * 0.62);
		const double Joint = 1.0 - FMath::Abs(FMath::Sin(1.37 * Across - 0.42 * Fold));
		const double Detail = 1.0 - FMath::SmoothStep(0.35, 1.4, CellKm);
		return Limb * Limb * (0.82 + 0.18 * Detail * Joint) + 0.12 * Detail * Joint - 0.25;
	}
}
