#pragma once
#include "SpaceVessel.h"

namespace SlonkYards
{
	inline bool IsOrionYard(EStationStyle S)
	{
		return S==EStationStyle::OrionExchange || S==EStationStyle::OrionRefuge || S==EStationStyle::OrionSalvage;
	}
	inline bool IsAndorianYard(EStationStyle S)
	{
		return S==EStationStyle::AndorianRampart || S==EStationStyle::AndorianForge || S==EStationStyle::AndorianWatch;
	}
	inline bool IsVulcanYard(EStationStyle S)
	{
		return S==EStationStyle::VulcanConsulate || S==EStationStyle::VulcanShipyard || S==EStationStyle::VulcanObservatory;
	}
	inline bool IsTellariteYard(EStationStyle S)
	{
		return S==EStationStyle::TellariteFoundry || S==EStationStyle::TellariteTerminal || S==EStationStyle::TellariteMine;
	}
	inline bool IsYard(EStationStyle S)
	{
		return S==EStationStyle::KlingonFortress || S==EStationStyle::RomulanAerie || IsOrionYard(S) || IsAndorianYard(S) || IsVulcanYard(S) || IsTellariteYard(S);
	}
	EStationStyle ForSpecies(const FString& Species,int32 Seed=0);
	const TCHAR* YardName(EStationStyle S);
	EStarshipClass Patrol(EStationStyle S, int32 Index, int32 StationSeed=0);
	void Geometry(EStationStyle S,int32 Seed,double Diameter,UDynamicMesh* Hull,UDynamicMesh* Lights,UDynamicMesh* Windows);
	void Build(ASpaceStation& Station, UDynamicMesh* Hull, UDynamicMesh* Lights, UDynamicMesh* Windows);
	void Finish(UMaterialInstanceDynamic* Mat,EStationStyle S,float Diameter,int32 Seed,int32 Slot);
}
