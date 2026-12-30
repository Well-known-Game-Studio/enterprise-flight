#pragma once
#include "CoreMinimal.h"

class ASpaceVessel;
class UDynamicMesh;
struct FCivilization;
struct FRunningLight;

namespace SlonkCulture
{
	// Preserve all positive legacy keys. Negative keys address the second set.
	inline int32 FamilyIndex(int32 Key)
	{
		return Key<0 ? 3+int32((-int64(Key))%3) : Key%3;
	}

	// A common design key, independent of each individual vessel's Seed.
	int32 WorldKey(const FCivilization& People,int32 WorldSeed);
	int32 ContactKey(FName Group,const FCivilization* Local=nullptr);
	void Markers(int32 Key,int32 Seed,bool Station,const UDynamicMesh* Hull,double Size,TArray<FRunningLight>& Lights);
	void Build(ASpaceVessel& Vessel,bool Station,UDynamicMesh* Hull,UDynamicMesh* Cool,UDynamicMesh* Warm);
}
