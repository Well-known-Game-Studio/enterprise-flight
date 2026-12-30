#pragma once
#include "SpaceVessel.h"

namespace SlonkOrionYards
{
	void Palette(ASpaceStation& Station,EStationStyle Style);
	void Finish(UMaterialInstanceDynamic* Mat,EStationStyle Style,float Diameter,int32 Seed,int32 Slot);
	void Geometry(EStationStyle Style,int32 Seed,double Diameter,UDynamicMesh* Hull,UDynamicMesh* Lights,UDynamicMesh* Windows);
}
