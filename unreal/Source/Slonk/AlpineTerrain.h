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

	// Long, dipping belts of resistant rock broken up by a cross fold.
	// Planet coordinates keep strike continuous across tiles and cube faces.
	// Filter out the narrow limbs before the coarsest grid undersamples them.
	inline double Resistance(const FVector& PositionKm, const FVector& Seed, double CellKm)
	{
		const FVector Q = PositionKm + Seed * 13.7;
		const double Along = FVector::DotProduct(Q, FVector(0.83, -0.41, 0.38));
		const double Across = FVector::DotProduct(Q, FVector(0.32, 0.91, 0.26));
		const double Fold = 0.48 * Along + 1.34 * FMath::Sin(0.21 * Across) + 0.48 * FMath::Sin(0.39 * Q.Z);
		const double Limb = 1.0 - FMath::Abs(FMath::Sin(Fold));
		const double Joint = 1.0 - FMath::Abs(FMath::Sin(1.37 * Across - 0.42 * Fold));
		const double Detail = 1.0 - FMath::SmoothStep(0.35, 1.4, CellKm);
		return Limb * Limb * (0.82 + 0.18 * Detail * Joint) + 0.12 * Detail * Joint - 0.25;
	}
}
