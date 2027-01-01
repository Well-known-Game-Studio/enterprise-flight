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
		return 1.0 + Mountain * (0.25 / (1.0 + AreaKm2 * 2.5) - 0.08);
	}
}
