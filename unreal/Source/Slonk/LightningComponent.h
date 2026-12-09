// Slonk - lightning close by on the world the camera is close to (Lightning.h works out when and where): the bolt, drawn
// from the cloud's base to the ground (M_LightningBolt over cylinders, as bright as its strokes, veiled by the rain between),
// the light it throws on the land about (a point light, no shadows), and the cloud's base lit from within about each
// flash (handed to the fog's material: UPlanetFogComponent). APlanetBody makes one with its terrain and updates it each
// frame the world is looked at from close by, after its rain, whose sky it reads.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Lightning.h"
#include "LightningComponent.generated.h"

class APlanetBody;
class APlayerController;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UPointLightComponent;

UCLASS()
class SLONK_API UPlanetLightningComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UPlanetLightningComponent();

	/** The flashes about the camera now, in the storm over it (the planet's rain's sky): the latest bolt to the ground
	 *  drawn while its channel is lit, the brightest flash's light on the land, its glow on the cloud's base. Their times
	 *  run on the world's own seconds (not the game's clock: a flash lasts a fraction of a second however fast the clock
	 *  runs). None with slonk.Weather.Lightning 0. */
	void UpdateView(const APlayerController* PC, const FVector& ViewLocationWorld);
	/** Nothing drawn (the world no longer looked at from close by). */
	void Suspend();
	/** A flash now (ship weather flash): DistanceM off along the ground, Bearing radians from north, of a kind. */
	void Force(float DistanceM, float Bearing, SlonkLightning::EFlashKind Kind);

	/** The cloud's base lit from within now: about where (world), how bright there (radiance), how far it spreads (m).
	 *  False when no flash lights it. */
	bool GetGlow(FVector& OutWorld, FLinearColor& OutRadiance, float& OutReachM) const;
	/** Lines for the readout (ship weather here). */
	FString Describe() const;

private:
	void EnsureParts();
	void Hide();
	/** Where a flash's ground point is (world), the ground's height there (m over the sea) and its up. */
	FVector FlashGround(const APlanetBody& Planet, const FVector& ViewLocationWorld, const SlonkLightning::FFlash& F, double& OutGroundM, FVector& OutUp) const;

	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> Bolt;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> BoltMID;
	UPROPERTY(Transient)
	TObjectPtr<UPointLightComponent> Light;
	bool bPartsMade = false;

	/** The bolt drawn: its flash's seed (0 none), its path (m about its ground point, z up), how high it is. */
	uint32 BoltSeed = 0;
	TArray<SlonkLightning::FBoltSegment> Path;
	/** A forced flash, while it lasts. */
	SlonkLightning::FFlash Forced;
	bool bForced = false;
	/** The glow handed to the fog. */
	FVector GlowWorld = FVector::ZeroVector;
	FLinearColor GlowRadiance = FLinearColor::Black;
	float GlowReachM = 3000.f;
	/** For the readout: the storm about the camera, and the last flash seen. */
	SlonkLightning::FStormNear Near;
	SlonkLightning::FFlash LastFlash;
	double LastSeenAt = -1.0e9;
	int32 Seen = 0;
};
