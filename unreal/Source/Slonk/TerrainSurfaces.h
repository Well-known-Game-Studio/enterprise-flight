#pragma once

#include "CoreMinimal.h"

namespace SlonkSurface
{
	inline constexpr const TCHAR* Full = TEXT("/Game/Slonk/Materials/M_PlanetTerrain.M_PlanetTerrain");
	inline constexpr const TCHAR* Dry = TEXT("/Game/Slonk/Materials/M_PlanetTerrainDry.M_PlanetTerrainDry");
	inline constexpr const TCHAR* Water = TEXT("/Game/Slonk/Materials/M_PlanetTerrainWater.M_PlanetTerrainWater");
	inline constexpr const TCHAR* Far = TEXT("/Game/Slonk/Materials/M_PlanetTerrainFar.M_PlanetTerrainFar");

	enum class ELayer : uint8 { Full, Dry, Water, Far };

	// Decide from the vertices actually uploaded, including the signed river
	// mask. A river can cross a triangle without touching any of its corners.
	struct FCoverage
	{
		bool bAllDry = true;
		bool bAllDeep = true;

		void Include(bool bStill, bool bRiver, double DepthCm)
		{
			bAllDry &= !bStill && !bRiver;
			bAllDeep &= bStill && !bRiver && DepthCm > 100.;
		}

		ELayer Layer(double EdgeCm) const
		{
			if (bAllDeep) { return ELayer::Water; }
			// Beyond near texture and fine noise range at normal split distance.
			if (EdgeCm >= 250000.) { return ELayer::Far; }
			return bAllDry ? ELayer::Dry : ELayer::Full;
		}
	};
}
