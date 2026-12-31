// Local equipment on generated ships. All distances are in hull space, in cm.
#pragma once
#include "CoreMinimal.h"

class ASpaceVessel;

namespace SlonkSectors
{
	enum class ESystem : uint8 { Drive, Beam, Launcher, Shields };

	struct FSector
	{
		FName Id;
		ESystem System;
		FVector Aim;
		double Radius;
		float Integrity = 1.f;
		// Feed bits identify the upstream drive converters. Only physical
		// damage persists. Supply is recomputed from the surviving converters.
		uint8 Feeds = 0;
		float Supply = 1.f;
		float LocalPower() const { return Integrity < .15f ? 0.f : Integrity; }
		float Power() const { return FMath::Min(LocalPower(),Supply); }
		bool IsStarved() const { return Supply+.005f<LocalPower(); }
		FString Readout() const;
	};

	struct SLONK_API FLayout
	{
		TArray<FSector> Sites;
		uint32 Revision = 0;
		void Build(const ASpaceVessel& Ship);
		int32 Strike(const FVector& Local, float Penetration, float Capacity);
		float Output(ESystem System) const;
		// A forward volley combines both banks. Off-axis, only the facing
		// bank bears. The returned muzzle is in ship coordinates.
		float BeamSolution(const FVector& LocalDirection, FVector& Muzzle) const;
		void RoutePower(float Seconds);
		int32 CrossfeedBank() const { return ReceivingBank; }
		int32 DonorDrive() const { return ReceivingBank==INDEX_NONE ? INDEX_NONE : 1-FailedDrive; }
		void Regenerate(float Seconds);
		void Repair(float Share);
		void Save(TMap<FName,float>& Out) const;
		void Restore(const TMap<FName,float>& Saved);
	private:
		bool bDistributed = false;
		int32 ReceivingBank = INDEX_NONE;
		int32 FailedDrive = INDEX_NONE;
		float IsolatedSeconds = 0.f;
		void Distribute(float Seconds,bool bAdvance);
	};
}
