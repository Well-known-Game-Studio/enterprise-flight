#pragma once
#include "SpaceVessel.h"

namespace SlonkTellariteYards
{
	// Independent of the layout stream. Dark scale collects around hot service fittings.
	inline float Wear(int32 Seed) { return FRandomStream(int32(uint32(Seed)*5u)).FRand(); }
	void Geometry(EStationStyle Style,int32 Seed,double Diameter,UDynamicMesh* Hull,UDynamicMesh* Green,UDynamicMesh* Amber);
}
