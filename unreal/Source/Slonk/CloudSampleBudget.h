#pragma once

#include "CoreMinimal.h"

// Adapt the expensive, low-altitude part of the cloud ray only. The ordinary
// high-altitude scale, giant planets and shadow/capture rays are independent.
struct FCloudSampleBudget
{
	float AverageMs = 0.f;
	float Scale = 1.f;
	float Pressure = 0.f;

	void Update(float GpuMs, float DeltaSeconds, float TargetMs)
	{
		if (TargetMs <= 0.f) { *this = {}; return; }
		// Ignore missing GPU timings and single multi-second stalls. A bounded
		// time step prevents one delayed observation from dropping every tier.
		if (!FMath::IsFinite(GpuMs) || GpuMs <= 0.f || GpuMs > 500.f || DeltaSeconds <= 0.f) { return; }
		const float Dt = FMath::Min(DeltaSeconds, 0.1f);
		AverageMs = AverageMs > 0.f ? FMath::Lerp(AverageMs, GpuMs, 1.f - FMath::Exp(-Dt / 0.45f)) : GpuMs;
		// Only use the lighter tier for sustained GPU overload. Ignore
		// isolated late frames and recover gradually to avoid flickering.
		if (AverageMs > 2.2f * TargetMs) { Pressure = FMath::Min(1.f, Pressure + 0.65f * Dt); }
		else if (AverageMs < 1.65f * TargetMs) { Pressure = FMath::Max(0.f, Pressure - 0.40f * Dt); }
		if (AverageMs > TargetMs * 1.12f) { Scale = FMath::Max(0.4f, Scale - 0.8f * Dt); }
		else if (AverageMs < TargetMs * 0.85f) { Scale = FMath::Min(1.f, Scale + 0.22f * Dt); }
	}

	float Samples(float Wanted, float Risk) const
	{
		const float Tier = FMath::RoundToFloat(Pressure * 4.f) * 0.25f;
		const float Floor = FMath::Lerp(0.4f - 0.1f * Tier, 0.5f - 0.16f * Tier, FMath::Clamp(Risk, 0.f, 1.f));
		const float Factor = FMath::Max(Floor, FMath::RoundToFloat(Scale * 10.f) * 0.1f - 0.10f * Tier);
		return FMath::Max(FMath::Min(Wanted, 1.25f - 0.25f * Tier), Wanted * Factor);
	}
	// Stationary views accumulate history well. Spend less on them only
	// under sustained overload. Restore the full motion floor at speed.
	float ViewSamples(float Wanted, float Among, float Fast) const
	{
		const float Tier = FMath::RoundToFloat(Pressure * 4.f) * 0.25f;
		const float Motion = FMath::Clamp(Fast, 0.f, 1.f);
		const float Budget = Samples(Wanted, FMath::Max(Among, Motion));
		return FMath::Max(FMath::Min(Wanted, 0.6f), Budget * (1.f - 0.4f * Tier * (1.f - Motion)));
	}
};
