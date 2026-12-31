#pragma once

#include "CoreMinimal.h"
#include "GridCondition.generated.h"

// Physical condition persists. An order to exceed ratings never resumes on load.
USTRUCT()
struct FGridCondition
{
	GENERATED_BODY()
	UPROPERTY() float Reactor = 1.f;
	UPROPERTY() float Port = 1.f;
	UPROPERTY() float Starboard = 1.f;
	UPROPERTY() float Heat = 0.f;
	UPROPERTY() int32 Coolant = 4;
};
