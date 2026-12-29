#pragma once

#include "SpaceVessel.h"
#include "StarfleetProbe.generated.h"

UENUM(BlueprintType)
enum class EProbeMission : uint8
{
	Reconnaissance,
	PlanetarySurvey,
	LongRangeScience
};

/** Deployed instrument package. Motion and mission results belong to the caller. */
UCLASS(Blueprintable)
class SLONK_API AStarfleetProbe : public ASpaceVessel
{
	GENERATED_BODY()
public:
	AStarfleetProbe();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Probe", meta=(ExposeOnSpawn=true))
	EProbeMission Mission=EProbeMission::Reconnaissance;

	static AStarfleetProbe* SpawnProbe(UWorld* World,const FTransform& Pose,EProbeMission Type,int32 DesignSeed);
	static float LengthCm(EProbeMission Type);

protected:
	virtual void BuildMeshes(UDynamicMesh* HullMesh,UDynamicMesh* GlowMesh,FRandomStream& Rng) override;
	virtual void OnMeshesBuilt() override;
};
