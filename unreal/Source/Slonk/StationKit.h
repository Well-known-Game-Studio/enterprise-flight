#pragma once
#include "CoreMinimal.h"

class UDynamicMesh;
enum class EStationStyle : uint8;

namespace SlonkStation
{
	// Attachment points are in station space, in units of the nominal diameter.
	struct FLayout
	{
		int32 Arms, Levels, Bays;
		double Reach, Spread;
		bool bService;
	};
	FLayout Layout(EStationStyle Style, int32 Seed);
	void Build(UDynamicMesh* Hull, UDynamicMesh* Cool, UDynamicMesh* Warm,
		EStationStyle Style, int32 Seed, float Diameter);
}
