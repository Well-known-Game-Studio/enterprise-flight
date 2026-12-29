#pragma once
#include "CoreMinimal.h"

class ASpaceVessel;
class UDynamicMesh;
struct FCivilization;

namespace SlonkCulture
{
	// A common design key, independent of each individual vessel's Seed.
	int32 WorldKey(const FCivilization& People,int32 WorldSeed);
	int32 ContactKey(FName Group);
	void Build(ASpaceVessel& Vessel,bool Station,UDynamicMesh* Hull,UDynamicMesh* Cool,UDynamicMesh* Warm);
}
