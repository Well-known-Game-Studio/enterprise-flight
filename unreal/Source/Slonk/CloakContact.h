#pragma once

#include "SpaceVessel.h"

// The targetable tag describes physical targets. A sensor return is observer-relative.
namespace SlonkCloak
{
	enum class EContact : uint8 { Track, Trace, Lost };
	constexpr double NearCm = 5.e5;
	constexpr float BreakLock = .18f;
	constexpr float LoseBearing = .65f;

	inline EContact Classify(float Phase, double RangeSquared)
	{
		if (Phase < BreakLock) { return EContact::Track; }
		if (RangeSquared <= NearCm*NearCm) { return EContact::Trace; }
		return Phase < LoseBearing ? EContact::Trace : EContact::Lost;
	}

	inline bool CanTrack(const AActor* Target)
	{
		const auto* Ship = Cast<AProceduralStarship>(Target);
		return !Ship || (Ship->GetCloakPhase() < BreakLock && !Ship->bDark);
	}

	inline bool WeaponsFree(const AActor* Owner)
	{
		const auto* Ship = Cast<AProceduralStarship>(Owner);
		return !Ship || !Ship->IsCloakActive();
	}

	inline EContact Observe(const AActor* Target, const AActor* Observer)
	{
		const auto* Ship = Cast<AProceduralStarship>(Target);
		if (!Ship) { return EContact::Track; }
		if (Ship->IsAway() || !Observer) { return EContact::Lost; }
		if (Ship->HasSweepReturn(Observer) && !CanTrack(Ship)) { return EContact::Trace; }
		if (Ship->bDark) { return FVector::DistSquared(Ship->GetActorLocation(),Observer->GetActorLocation()) <= NearCm*NearCm ? EContact::Trace : EContact::Lost; }
		return Classify(Ship->GetCloakPhase(),FVector::DistSquared(Ship->GetActorLocation(),Observer->GetActorLocation()));
	}

	inline const TCHAR* Bearing(const AActor& Observer, const AActor& Target)
	{
		const FVector D = Observer.GetActorTransform().InverseTransformPositionNoScale(Target.GetActorLocation());
		if (FMath::Abs(D.Z)>FMath::Max(FMath::Abs(D.X),FMath::Abs(D.Y))) { return D.Z>0 ? TEXT("Above") : TEXT("Below"); }
		if (FMath::Abs(D.X)>FMath::Abs(D.Y)) { return D.X>0 ? TEXT("Ahead") : TEXT("Astern"); }
		return D.Y>0 ? TEXT("Starboard") : TEXT("Port");
	}
}
