#pragma once
#include "SpaceVessel.h"

namespace SlonkVulcanYards
{
	struct FCopperFinish
	{
		FLinearColor Body, Trim, Recess;
		float Roughness;
	};
	FCopperFinish FinishFor(int32 Seed);
	void Geometry(EStationStyle Style,int32 Seed,double Diameter,UDynamicMesh* Hull,UDynamicMesh* Red,UDynamicMesh* Amber);
}
