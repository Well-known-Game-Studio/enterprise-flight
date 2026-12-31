// Ship-local damage visuals. The damage receivers remain authoritative for shield and hull loss.
#pragma once

#include "CoreMinimal.h"
#include "Components/DecalComponent.h"
#include "GridCondition.h"
#include "HullScarComponent.generated.h"

class UMaterialInstanceDynamic;
class UDynamicMeshComponent;
class UStaticMeshComponent;

USTRUCT()
struct FHullWound
{
	GENERATED_BODY()
	UPROPERTY() FVector Local = FVector::ZeroVector;
	// Tangential incoming velocity in the projector's Y/Z plane. Zero in older saves.
	UPROPERTY() FVector2D Drift = FVector2D::ZeroVector;
	UPROPERTY() FQuat Orientation = FQuat::Identity;
	UPROPERTY() float Energy = 0.f;
	UPROPERTY() float Radius = 0.f;
	UPROPERTY() float CutLength = 0.f;
	UPROPERTY() int32 TextureSeed = 0;
	UPROPERTY() float Coverage = 1.f;
	UPROPERTY() bool bCrater = false;
};

USTRUCT()
struct FHullDamage
{
	GENERATED_BODY()
	UPROPERTY() float Integrity = 1.f;
	UPROPERTY() TArray<FHullWound> Wounds;
	UPROPERTY() TArray<float> SystemIntegrity;
	UPROPERTY() TArray<float> ConduitHealth; // port/starboard pairs in system order
	UPROPERTY() uint8 StarboardFeeds = 0;
	UPROPERTY() uint8 MovedFeeds = 0;	// (of those, and of the port ones: which are where they are only till their own line is mended)
	UPROPERTY() FGridCondition Grid;
	UPROPERTY() float ReserveCharge = 1.f;
	UPROPERTY() TMap<FName,float> SectorIntegrity;
	UPROPERTY() bool bCrippled = false;
	void RepairInYard(float Fraction);
};

namespace SlonkImpact
{
	/** First intersection of the incoming ray with the ellipsoid. The engine sphere has a local radius of 50 cm. */
	FVector ShellPoint(const FTransform& Shell, const FVector& Point, const FVector& Incoming);
	FVector BeamEnd(AActor* Target, const FVector& Point, const FVector& Incoming);
	FVector BeamFrom(const FVector& Start, AActor* Target, const FVector& Point, const FVector& Incoming);
}

/** Live visual for a ship-local wound. Only the cold repair state enters the fleet record. */
UCLASS(Transient, NotBlueprintable)
class SLONK_API UHullScarComponent : public UDecalComponent
{
	GENERATED_BODY()

public:
	static void Capture(AActor* Ship, FHullDamage& Data);
	static void Restore(AActor* Ship, const FHullDamage& Data);
	static void Strike(UPrimitiveComponent* Hull, FVector Point, FVector Incoming, float Penetration, bool bBlast, const FDamageEvent* Event = nullptr);
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	UHullScarComponent();
	virtual void OnComponentDestroyed(bool bDestroyingHierarchy) override;
	int32 GetRepairStage() const { return Stage; }

	/** Structural loss within a wound, independent of the repair stage. */
	int32 GetBreachSeverity() const { return Energy>=80.f ? 3 : Energy>=45.f ? 2 : Energy>=21.f ? 1 : 0; }
	int32 GetSpreadSteps() const { return PanelSteps; }
	bool IsVenting() const { return bDischarging; }
	static int32 DriveAt(const AActor* Ship, const FVector& Local);
	static float Thrust(const AActor* Ship);
	static void Blackout(AActor* Ship);
	/** Advance the final patch even when a small hit left integrity above the field limit. */
	static void PlateAtSea(AActor* Ship, float RepairPoints);
	bool IsBurning() const { return Flame != nullptr; }
private:
	FVector2D Drift = FVector2D::ZeroVector;
	float CutLength = 0.f;
	void SizeProjector();
	void StartFire();
	void StopFire();
	void RefreshPower();
	int32 DriveIndex() const;
	float Available = 1.f;
	float UpdateIn = 0.f;
	float BurnTime = 0.f;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Flame;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Plasma;
	void OpenVent();
	void ClearVent();
	void FitPlates();
	float WeldAge = 3.f;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> RepairMetal;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Well;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Discharge;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Gas;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Vent;
	int32 PanelSteps = 0;
	bool bDischarging = false;
	static UHullScarComponent* CreateMark(UPrimitiveComponent* Hull, const FVector& Local, const FQuat& Orientation, bool bRestore);
	void UpdateDetail();
	void BuildDetail();
	void Eject();
	void Pulse(float Scale);
	UPROPERTY(Transient) TObjectPtr<UDynamicMeshComponent> Detail;
	int32 Stage = -1;
	int32 PatternSeed = 0;
	float BuiltRadius = 0.f;
	float BurstAge = -1.f;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Finish;
	TWeakObjectPtr<UPrimitiveComponent> Surface;
	float Energy = 0.f;
	float Heat = 0.f;
	float Coverage = 1.f;
	float PreviousLoss = 0.f;
	float Radius = 0.f;
	double LastStrike = 0.;
	bool bCrater = false;
	bool bRestoreDecalBlock = false;
};
