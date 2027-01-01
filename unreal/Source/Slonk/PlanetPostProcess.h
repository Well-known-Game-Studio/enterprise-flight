// Fog and lightning materials shared by all planets in one game world.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PlanetPostProcess.generated.h"

class UMaterialInterface;
struct FStreamableHandle;

UCLASS()
class SLONK_API UPlanetPostProcess : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	enum class EPass : uint8 { Fog, CloudFlash, GiantFlash, Count };
	/** Pending passes retry next frame. Only a missing asset is a permanent failure. */
	static UMaterialInterface* Ready(UWorld* World, EPass Pass, bool& bMissing);

	/** Queue missing shader jobs without waiting. Call on the game thread before using a cloud layer or drawing its maps. */
	static bool Prepare(UMaterialInterface& Mat, UWorld* World);

private:
	void Loaded();
	TSharedPtr<FStreamableHandle> Request;
	bool bLoaded = false;
};
