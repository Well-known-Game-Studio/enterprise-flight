#pragma once

#include "CoreMinimal.h"

/** Last located penetration, available even if no render component is created.
 *  Drive is INDEX_NONE outside a mapped propulsion volume. */
struct FSlonkHullHit
{
	FVector LocalPoint = FVector::ZeroVector;
	float Penetration = 0.f;
	TWeakObjectPtr<AActor> Source;
	int32 Drive = INDEX_NONE;
};
