// Slonk - photon torpedo projectile.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PhotonTorpedo.generated.h"

class USphereComponent;
class UStaticMeshComponent;
class UPointLightComponent;
class UProjectileMovementComponent;
class UNiagaraComponent;
class UNiagaraSystem;

UCLASS()
class SLONK_API APhotonTorpedo : public AActor
{
	GENERATED_BODY()

public:
	APhotonTorpedo();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaTime) override;

	/** Torpedoes in flight anywhere (anyone's): they fly in real seconds, so the clock holds x1 while any is out. */
	static int32 NumInFlight() { return InFlight; }
	static void NoneInFlightForTest() { InFlight = 0; }

	/**
	 * Launch along the tube's direction. The torpedo runs straight for StraightRunSeconds, then turns toward the
	 * homing target, or failing that toward AimDirection (a heading, so it survives a floating-origin shift).
	 */
	UFUNCTION(BlueprintCallable, Category = "Starship|Weapons")
	void Launch(const FVector& Direction, double InheritedSpeed, AActor* HomingTarget, const FVector& AimDirection);
	void SetLocalAim(const FVector& Local) { SeekOffset = Local; }
	const AActor* GetSeekTarget() const { return SeekTarget.Get(); }
	FVector GetWay() const;
	/** It has lost whom it was after, and goes on as it goes. */
	void LoseHer(const FVector& Toward = FVector::ZeroVector) { SeekTarget.Reset(); SeekDirection = Toward.GetSafeNormal(); bSeeking = !SeekDirection.IsZero(); }
	/** (Each is tried to be shaken off once.) */
	bool bTried = false;

	/** Direct strikes follow the flight path. Other victims of the same explosion use the radial direction. */
	bool StruckDirectly(const AActor* Victim) const { return Victim && Victim == DirectVictim.Get(); }

	/** Seconds the torpedo flies straight out of the tube before it starts to turn. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Torpedo")
	float StraightRunSeconds = 0.6f;

	/** How fast it can turn once it is seeking (deg/s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Torpedo")
	float TurnRateDegPerSecond = 150.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Torpedo")
	double Speed = 60000.0;

	/** The most it makes, after a target that is far off or runs from it (cm/s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Torpedo")
	double TopSpeed = 200000.0;

	/** How far off a target that lies still may be when one is sent after it (cm), with something to spare. */
	static constexpr double ReachCm = 5.0e6;

	/** Seconds till one that is launched at LaunchSpeed comes up with a target, which is To from here, Skin from its middle to its
	 *  surface, and keeps on at Velocity (cm, cm/s); -1 if it would burn out first. */
	double SecondsTo(const FVector& To, double Skin, const FVector& Velocity, double AtLaunch) const;
	/** Where to steer, at this speed, to meet what is To from here and goes at Velocity; straight at it, if there is no meeting it. */
	static FVector Lead(const FVector& To, const FVector& Velocity, double AtSpeed);
	/** It is over between them: whatever By has in flight after Target goes dead. How many there were. */
	static int32 StandDown(const AActor& By, const AActor& Target);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Torpedo")
	float LifeSeconds = 40.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Torpedo")
	float Damage = 60.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Torpedo")
	float DamageRadius = 6000.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Torpedo")
	float ExplosionRadius = 5000.f;


	/** Visual radius of the glowing casing (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Torpedo")
	float VisualRadius = 220.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Torpedo")
	FLinearColor GlowColor = FLinearColor(1.f, 0.25f, 0.05f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Torpedo")
	TSoftObjectPtr<UMaterialInterface> GlowMaterial;

	/** Optional Niagara trail; nothing is spawned if unset. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Torpedo")
	TSoftObjectPtr<UNiagaraSystem> TrailSystem;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USphereComponent> Collision;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> Casing;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> Halo;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UPointLightComponent> Light;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UProjectileMovementComponent> Movement;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UNiagaraComponent> Trail;

protected:
	UFUNCTION()
	void OnHit(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit);

	void Detonate(const FVector& Location, AActor* DirectHit);
public:
	/** Tests: here and now. */
	void BurstForTest() { Detonate(GetActorLocation(), nullptr); }

private:
	float Age = 0.f;
	bool bDetonated = false;
	TWeakObjectPtr<AActor> DirectVictim;
	static int32 InFlight;
	TWeakObjectPtr<AActor> SeekTarget;
	FVector SeekOffset = FVector::ZeroVector;
	FVector SeekDirection = FVector::ZeroVector;
	bool bSeeking = false;
	double LaunchSpeed = 0.0;
	/** The speed it wants with so far to go, after something that makes TargetSpeed. */
	double PaceFor(double AtLaunch, double DistanceCm, double TargetSpeed) const;
	/** The target as seen from here, a frame ago; and the way she is going. */
	FVector LastRel = FVector::ZeroVector;
	bool bHaveRel = false;
	FVector TargetVelocity = FVector::ZeroVector;
	/** Whether it has gone through her, or come up against her, since the last frame: she moves as well as it does, and by more than her length. */
	bool Met(AActor& Target, float DeltaTime);
};
