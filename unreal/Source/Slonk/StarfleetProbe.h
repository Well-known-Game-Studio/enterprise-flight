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

class URcsThrusterComponent;

/** Instrument package. Motion and mission results belong to the caller. */
UCLASS(Blueprintable)
class SLONK_API AStarfleetProbe : public ASpaceVessel
{
	GENERATED_BODY()
public:
	AStarfleetProbe();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Probe", meta=(ExposeOnSpawn=true))
	EProbeMission Mission=EProbeMission::Reconnaissance;

	/** Fold or unfold the survey arrays over time. */
	UFUNCTION(BlueprintCallable, Category="Probe")
	void DeployArrays(bool bExtend);

	/** Immediate pose for inspection and sequencing. */
	UFUNCTION(BlueprintCallable, Category="Probe")
	void SetArrayPhase(float Phase);

	UFUNCTION(BlueprintCallable, Category="Probe")
	void SetEnginePower(float Power);

	virtual void Tick(float DeltaSeconds) override;
	virtual void SetMainVisible(bool bVisible) override;

	static AStarfleetProbe* SpawnProbe(UWorld* World,const FTransform& Pose,EProbeMission Type,int32 DesignSeed);
	static float LengthCm(EProbeMission Type);

protected:
	virtual void BuildMeshes(UDynamicMesh* HullMesh,UDynamicMesh* GlowMesh,FRandomStream& Rng) override;
	virtual void OnMeshesBuilt() override;

private:
	void PoseArrays();
	UPROPERTY(Transient) TArray<TObjectPtr<UDynamicMeshComponent>> Leaves;
	UPROPERTY(VisibleAnywhere, Category="Probe") TObjectPtr<URcsThrusterComponent> Engines;
	UPROPERTY(EditAnywhere, Category="Probe", meta=(ClampMin="0.1")) float DeploymentSeconds=2.f;
	float ArrayPhase=1.f;
	float ArrayTarget=1.f;
	float EnginePower=0.f;
};
