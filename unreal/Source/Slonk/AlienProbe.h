#pragma once

#include "SpaceVessel.h"
#include "AlienProbe.generated.h"

class URcsThrusterComponent;

UENUM(BlueprintType)
enum class EAlienProbeType : uint8
{
	KlingonScout,
	KlingonSentry,
	RomulanGlider,
	RomulanWatcher,
	OrionTalon,
	OrionProspector,
	AndorianLance,
	AndorianArc,
	VulcanMeridian,
	VulcanObservatory,
	TellariteInspector,
	TellariteCorer
};

/** Visual instrument package. Its owner controls motion and mission results. */
UCLASS(Blueprintable)
class SLONK_API AAlienProbe : public ASpaceVessel
{
	GENERATED_BODY()
public:
	AAlienProbe();
	UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Probe",meta=(ExposeOnSpawn=true))
	EAlienProbeType Design=EAlienProbeType::KlingonScout;

	static AAlienProbe* SpawnProbe(UWorld* World,const FTransform& Pose,EAlienProbeType Type,int32 DesignSeed);

	UFUNCTION(BlueprintCallable,Category="Probe")
	void SetEnginePower(float Power);

	/** Romulan visual transition only. Does not change targeting or collision. */
	UFUNCTION(BlueprintCallable,Category="Probe")
	bool SetProbeCloaked(bool bEnable);

	UFUNCTION(BlueprintPure,Category="Probe")
	float GetProbeCloakPhase() const { return CloakPhase; }

	UFUNCTION(BlueprintCallable,Category="Probe")
	void DeploySensors(bool bDeploy) { bScanning=bDeploy; }

	UFUNCTION(BlueprintPure,Category="Probe")
	float GetSensorDeployment() const { return Extension; }

	/** Open or close the Talon's salvage jaws independently of its scanner. */
	UFUNCTION(BlueprintCallable,Category="Probe")
	void OpenSalvageJaws(bool bOpen) { bJawOpen=bOpen; }

	UFUNCTION(BlueprintPure,Category="Probe")
	float GetJawOpening() const { return JawPhase; }

	virtual void Tick(float DeltaSeconds) override;
	virtual void SetMainVisible(bool bVisible) override;

protected:
	virtual void BuildMeshes(UDynamicMesh* HullMesh,UDynamicMesh* GlowMesh,FRandomStream& Rng) override;
	virtual void OnMeshesBuilt() override;

private:
	UPROPERTY(VisibleAnywhere,Category="Probe") TObjectPtr<URcsThrusterComponent> Engines;
	UPROPERTY(EditAnywhere,Category="Probe",meta=(ClampMin="0.1")) float TransitionSeconds=1.05f;
	UPROPERTY(VisibleAnywhere,Category="Probe") TObjectPtr<UDynamicMeshComponent> Scanner;
	UPROPERTY(Transient) TArray<TObjectPtr<UDynamicMeshComponent>> Equipment;
	void BuildEquipment();
	void PoseEquipment();
	bool bJawOpen=false;
	float JawPhase=0.f;
	void PoseScanner();
	bool bScanning=false;
	float Extension=0.f;
	float RingTime=0.f;
	float ScanTime=0.f;
	float PowerSetting=0.f;
	bool bConceal=false;
};
