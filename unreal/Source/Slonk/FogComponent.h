// Slonk - what hangs in the air about the camera on the world it is close to: fog in the low ground and off cool seas, the
// veil of what falls (Fog.h works out what, M_PP_Fog draws it over the scene). APlanetBody makes one with its terrain and
// updates it each frame the world is looked at from close by, after its rain (UPlanetPrecipComponent), whose sky it reads.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Fog.h"
#include "FogComponent.generated.h"

class APlanetBody;
class APlayerController;
class UMaterialInstanceDynamic;
class UPostProcessComponent;

UCLASS()
class SLONK_API UPlanetFogComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UPlanetFogComponent();

	/**
	 * The fog and the veil about the camera, drawn over the scene, each frame the world is looked at from close by
	 * (APlanetBody::TickView). What hangs there is worked out again every second (FogFor: the sky and what falls from the
	 * planet's rain component, the time of day, the land about the place every few seconds or kilometres) and eased
	 * toward over a few seconds; where the camera is, every frame. Drawn from beyond the bridge's windows when the player
	 * is sheltered (on the bridge, aboard), thinning out climbing away from the world (gone 40 km up); none with
	 * slonk.Weather.Fog 0 or without the material.
	 */
	void UpdateView(const APlayerController* PC, const FVector& ViewLocationWorld);
	/** Nothing drawn (the world no longer looked at from close by). */
	void Suspend();

	/** What hangs about the camera, as last worked out, and as drawn now (eased toward it). */
	const SlonkFog::FFog& GetFog() const { return Fog; }
	const SlonkFog::FFog& GetShown() const { return Shown; }
	/** Lines for the readout (ship weather here): the time of day's round, the land about, what hangs, how far one sees. */
	FString Describe() const;

	/** The land about a place: rings 3, 8 and 20 km out, eight ways each, at half a kilometre's detail. Its low ground
	 *  (m over the sea: where the night's cold air drains to; water at its level), how much of it is land, how wet its
	 *  land runs (the terrain's own moisture); where given, its high ground (as high a share of the heights). */
	static void ReadLand(const APlanetBody& Planet, const FVector& WorldPos, double& OutLowM, float& OutLand, float& OutWet, double* OutHighM = nullptr);
	/** What the fog at a place is worked out from (FogFor), read from the world: the sky over it and what falls from it
	 *  (given: the planet's rain reads them over the camera), the ground's height there (m over the sea) and its air's
	 *  temperature, the land about it (ReadLand), the time of day, the world and its storms' look. */
	static SlonkFog::FFogInput InputAt(const APlanetBody& Planet, const FVector& WorldPos, const SlonkPrecip::FSkyOver& Sky, const SlonkPrecip::FPrecip& Precip,
		double LowM, float LandShare, float Wet, double GroundM);

private:
	bool EnsureMaterial();
	void Show(bool bOn);

	UPROPERTY(Transient)
	TObjectPtr<UPostProcessComponent> Post;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> MID;
	bool bMissing = false;

	SlonkFog::FFog Fog;
	SlonkFog::FFog Shown;
	bool bShownSet = false;
	SlonkFog::FDayAt Day;
	float NightRound = 0.f;
	/** When it was last worked out (the world's seconds); the land about the place (its low ground over the sea, m, how
	 *  much of it is land) and where and when that was read (planet-local direction). */
	double ReadAt = -1.0e9;
	double LandAt = -1.0e9;
	FVector LandDir = FVector::ZeroVector;
	double LowM = 0.0;
	float LandShare = 1.f;
	float LandMoisture = 0.5f;
	double GroundM = 0.0;
	double TempN = 0.0;
	double WindMS = 0.0;
	/** What lights it, read with it: the clouds' shade over the camera, the sun's light outside the air (lux). */
	double Shade = 0.0;
	double SunLux = 0.0;
	/** The sun's light colour (the star's tint), as SunLux is read. */
	FLinearColor SunColor = FLinearColor::White;
	double Fade = 0.0;
	/** How far the wind near the ground has carried the fog's top's swells over the world (its own frame, m). */
	FVector DriftM = FVector::ZeroVector;
	/** Where the camera was the frame before (a jump shows what hangs at once). */
	FVector LastView = FVector::ZeroVector;
	bool bHaveView = false;
	const TCHAR* Why = TEXT("not looked at yet");
};
