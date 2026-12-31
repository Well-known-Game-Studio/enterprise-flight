// Local equipment on generated ships. All distances are in hull space, in cm.
#pragma once
#include "CoreMinimal.h"

class ASpaceVessel;

namespace SlonkSectors
{
	enum class ESystem : uint8 { Drive, Weapons, Shields };

	struct FSector
	{
		FName Id;
		ESystem System;
		FVector Aim;
		double Radius;
		float Integrity = 1.f;
		// Local breaker trips below minimum operating power.
		float Power() const { return Integrity < .15f ? 0.f : Integrity; }
		FString Readout() const;
	};

	struct SLONK_API FLayout
	{
		TArray<FSector> Sites;
		uint32 Revision = 0;
		void Build(const ASpaceVessel& Ship);
		int32 Strike(const FVector& Local, float Penetration, float Capacity);
		float Output(ESystem System) const;
		void Regenerate(float Seconds);
		void Repair(float Share);
		void Save(TMap<FName,float>& Out) const;
		void Restore(const TMap<FName,float>& Saved);
	private:
		bool bDistributed = false;
	};
}
