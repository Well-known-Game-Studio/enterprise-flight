#pragma once

#include "CoreMinimal.h"

// Adapt the expensive, low-altitude part of the cloud ray only. The ordinary
// high-altitude scale, giant planets and shadow/capture rays are independent.
struct FCloudSampleBudget
{
	float AverageMs = 0.f;
	float Scale = 1.f;

	void Update(float GpuMs, float DeltaSeconds, float TargetMs)
	{
		if (TargetMs <= 0.f) { *this = {}; return; }
		// Ignore missing GPU timings and single multi-second stalls. A bounded
		// time step prevents one delayed observation from dropping every tier.
		if (!FMath::IsFinite(GpuMs) || GpuMs <= 0.f || GpuMs > 500.f || DeltaSeconds <= 0.f) { return; }
		const float Dt = FMath::Min(DeltaSeconds, 0.1f);
		AverageMs = AverageMs > 0.f ? FMath::Lerp(AverageMs, GpuMs, 1.f - FMath::Exp(-Dt / 0.45f)) : GpuMs;
		if (AverageMs > TargetMs * 1.12f) { Scale = FMath::Max(0.4f, Scale - 0.8f * Dt); }
		else if (AverageMs < TargetMs * 0.85f) { Scale = FMath::Min(1.f, Scale + 0.22f * Dt); }
	}

	float Samples(float Wanted, float Risk) const
	{
		const float Floor = FMath::Lerp(0.4f, 0.5f, FMath::Clamp(Risk, 0.f, 1.f));
		const float Factor = FMath::Max(Floor, FMath::RoundToFloat(Scale * 10.f) * 0.1f);
		return FMath::Max(FMath::Min(Wanted, 1.25f), Wanted * Factor);
	}
};
