#pragma once
#include "SpaceVessel.h"

namespace SlonkYards
{
	inline bool IsYard(EStationStyle S)
	{
		return S==EStationStyle::KlingonFortress || S==EStationStyle::RomulanAerie;
	}
	EStationStyle ForSpecies(const FString& Species);
	EStarshipClass Patrol(EStationStyle S, int32 Index);
	void Geometry(EStationStyle S,int32 Seed,double Diameter,UDynamicMesh* Hull,UDynamicMesh* Lights,UDynamicMesh* Windows);
	void Build(ASpaceStation& Station, UDynamicMesh* Hull, UDynamicMesh* Lights, UDynamicMesh* Windows);
	void Finish(UMaterialInstanceDynamic* Mat,EStationStyle S,float Diameter,int32 Seed,int32 Slot);
}
