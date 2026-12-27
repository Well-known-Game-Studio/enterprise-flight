// Slonk - the hot springs about the camera drawn (HotGround.h says where they are and when each geyser plays): on the ground a
// decal for each pool, pot and vent and one for each basin's bleached ground (M_HotSpring, M_HotGround), and over the vents steam, and a
// geyser's water while it plays (M_Steam), each in a box of its own in the planet's frame. APlanetBody makes one with its terrain
// and updates it each frame the world is looked at from close by.
#pragma once

#include "CoreMinimal.h"
#include "Async/Future.h"
#include "Components/ActorComponent.h"
#include "HotGround.h"
#include "SpringsComponent.generated.h"

class APlayerController;
class UDecalComponent;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;

UCLASS()
class SLONK_API UPlanetSpringsComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UPlanetSpringsComponent();
	/** Each frame the world is looked at from close by. */
	void UpdateView(const APlayerController* PC, const FVector& ViewLocationWorld);
	/** Nothing drawn. */
	void Suspend();
	/** The basins about the camera, as last found, nearest first; a line for the readout. */
	int32 NumBasins() const { return Sites.Basins.Num(); }
	FString Describe() const;

	/** How big the steam over a vent stands: its box's height, its mouth's half width, cm, and how much there is, 0..1, when it does
	 *  not play. None over a pot of mud, or a pool too cool or too small to steam. */
	struct FSteam { double TallCm = 0.0; double MouthCm = 0.0; double Much = 0.0; };
	static FSteam SteamOf(const FHotVent& Vent);

private:
	struct FFound { SlonkHot::FHotSites Sites; FVector Centre = FVector::ZeroVector; uint32 On = 0; };
	bool EnsureMaterials();
	/** Lets go of everything drawn. */
	void DropDrawn();
	static void LetGo(UDecalComponent* Decal);
	/** A vent's steam no longer drawn: it thins out and is gone (FadeGoing, each frame). */
	void LetSteamGo(uint32 Vent);
	void FadeGoing();
	void Take(FFound& Found);
	void PlaceGround(const FVector& ViewLocal, int32 Most);
	void ChooseSteam(const FVector& ViewLocal, double Zoom);
	UDecalComponent* MakeDecal(const FVector& Dir, double GroundCm, double HalfCm, double DeepCm, const FLinearColor& Me, int32 Order);

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> WaterMID;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> GroundMID;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> SteamMID;
	/** By a vent's or a basin's own number (a basin's with its top bit turned). */
	UPROPERTY(Transient)
	TMap<uint32, TObjectPtr<UDecalComponent>> Grounds;
	UPROPERTY(Transient)
	TMap<uint32, TObjectPtr<UStaticMeshComponent>> Steams;
	/** The steam drawn: which vent each box is over, when it last played and since when it is drawn, s of the world's own. */
	struct FDrawn { FHotVent Vent; FSteam Steam; double Played = -1.0e9; double Since = 0.0; float Jet = 0.f; float Much = 0.f; };
	TMap<uint32, FDrawn> Drawn;
	/** The steam let go of, and what each was as it went (Since: when). */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Going;
	TArray<FDrawn> GoingAs;

	SlonkHot::FHotSites Sites;
	TFuture<TSharedPtr<FFound, ESPMode::ThreadSafe>> Finding;
	FVector FoundFor = FVector(1.0e30, 0.0, 0.0);
	/** What they were found for: the worn land (its address alone) and the people there. Asked for now, and drawn. */
	uint32 FoundOn = 0, DrawnOn = 0;
	bool bMissing = false;
	bool bGroundDone = false;
	double ChosenAt = -1.0e9;
	float Lean = 0.2f;
	FVector Downwind = FVector::XAxisVector;
};
