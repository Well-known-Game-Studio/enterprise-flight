// Slonk - what falls from the clouds about the camera on the world it is close to: rain, drizzle, sleet, snow or ash
// (Precipitation.h works out what, NS_Precip draws it). APlanetBody makes one with its terrain and updates it each frame
// the world is looked at from close by.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Precipitation.h"
#include "PrecipComponent.generated.h"

class APlanetBody;
class APlayerController;
class UNiagaraComponent;
class UNiagaraSystem;

UCLASS()
class SLONK_API UPlanetPrecipComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UPlanetPrecipComponent();

	/**
	 * What falls over the camera, drawn about it, each frame the world is looked at from close by (APlanetBody::TickView).
	 * The sky over the camera, the air's temperature there and the wind are read again every half second (PrecipFor),
	 * whatever is drawn (the fog's veil is drawn from them: UPlanetFogComponent); the camera's way and the ground's every
	 * frame. Nothing is drawn while the player is sheltered (aboard, or on the bridge), above the clouds' tops, at night,
	 * without the system or with slonk.Weather.Precip 0: what is already out falls on and fades.
	 */
	void UpdateView(const APlayerController* PC, const FVector& ViewLocationWorld);
	/** Nothing more drawn (the world no longer looked at from close by): what is out falls on and fades. */
	void Suspend();
	/** The terrain's material was made anew (UPlanetTerrainComponent::Configure): give it the ground's wetness and
	 *  the rain on its water again. */
	void TerrainRemade();

	/** What falls over the camera, as last read, and the sky it was read from. */
	const SlonkPrecip::FPrecip& GetPrecip() const { return Precip; }
	const SlonkPrecip::FSkyOver& GetSky() const { return Sky; }
	/** How wet the ground about the camera is (0 dry, 1 soaked), as the terrain draws it (StepWetness, or as
	 *  slonk.Weather.WetForce has it). */
	float GetWetness() const { return WetDrawn; }
	/** Lines for the readout (ship weather here): the sky over the camera, its temperature, what falls, what is drawn. */
	FString Describe() const;

	/** What falls at a place is worked out from (PrecipFor), read from the world: the sky over it, the air's temperature
	 *  at its height, the world's liquid and gravity, the wind at the clouds over it. */
	static SlonkPrecip::FPrecipInput InputAt(const APlanetBody& Planet, const FVector& WorldPos);

private:
	bool EnsureSystem();
	/** Lets what is out fall on and fade; draws no more. */
	void Stop();

	UPROPERTY(Transient)
	TObjectPtr<UNiagaraSystem> System;
	UPROPERTY(Transient)
	TObjectPtr<UNiagaraComponent> Fx;
	bool bMissing = false;

	SlonkPrecip::FSkyOver Sky;
	SlonkPrecip::FPrecip Precip;
	SlonkPrecip::FPrecipFx Drawn;
	/** The air's temperature over the camera (a share of the solvent's liquid range) and what kept anything from being
	 *  drawn, for the readout. */
	double TempN = 0.0;
	/** What reaches the ground under the camera, and the air's temperature there: what wets and dries the ground and
	 *  rings its water (the camera may be a few km up, in air that freezes what is rain by the ground). */
	SlonkPrecip::FPrecip GroundPrecip;
	double GroundTempN = 0.0;
	const TCHAR* Why = TEXT("not looked at yet");
	/** When the sky was last read (the world's seconds), and what was read with it: the wind near the ground in the
	 *  world's axes, how much of the sun the clouds keep off, how deep in the night it is, how far under the clouds'
	 *  tops the camera is (1 under, 0 over). */
	double ReadAt = -1.0e9;
	FVector WindWorldCmS = FVector::ZeroVector;
	double Shade = 0.0;
	double Night = 0.0;
	double UnderTops = 1.0;
	/** The camera's velocity through the world, smoothed, from where it was the frame before. */
	FVector LastView = FVector::ZeroVector;
	FVector CamVel = FVector::ZeroVector;
	bool bHaveView = false;
	/** How wet the ground about the camera is, and what the terrain was last given (-1: give it again). */
	float Wetness = 0.f;
	/** Among a giant's decks: how deep in them the camera is (0..1), and the column over it (GiantColumnAt). */
	float GiantS = 0.f;
	float GiantTop = 0.f;
	float GiantInner = 0.f;
	bool bGiantZone = false;
	float WetShown = -1.f, WetDrawn = 0.f;
	/** The rain reaching the ground that the terrain was last given for its rings (mm an hour; -1: give it again). */
	float RainShown = -1.f;
};
