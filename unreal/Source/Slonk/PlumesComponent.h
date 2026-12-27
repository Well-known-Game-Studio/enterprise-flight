// Slonk - the plumes of an icy moon drawn (IcePlumes.h says where its jets stand and how they rise): a box about each jet and
// one about the veil they make together, in the moon's own frame, turning with it, each walked through by M_IcePlume. Seen from
// the ground at their feet, and from thousands of kilometres off against the dark.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "IcePlumes.h"
#include "PlumesComponent.generated.h"

class UMaterialInstanceDynamic;
class UStaticMeshComponent;
struct FPlanetTerrainParams;

UCLASS()
class SLONK_API UPlanetPlumesComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UPlanetPlumesComponent();
	/** The moon, as its land is made (without its land model: the cracks do not need it) and how hard it pulls, cm/s2; and
	 *  whether it is the one there already. */
	void SetMoon(const FPlanetTerrainParams& P, double GravityCmS2, const FString& Name);
	bool IsFor(const FVector& Seed, double RadiusCm, float Plumes) const { return MadeSeed == Seed && MadeRadiusCm == RadiusCm && MadePlumes == Plumes; }
	/** Each frame the moon is about: SunlitRadiance a sunlit cloud's radiance in the scene. */
	void UpdateView(const FVector& ViewLocationWorld, const FVector& SunDirectionWorld, float SunlitRadiance, double FovDeg);
	/** Nothing drawn. */
	void Suspend();
	/** The jets drawn, the strongest first. */
	const TArray<FIceJet>& GetJets() const { return Jets; }
	/** A line for the log and the scanner. */
	FString Describe() const;

private:
	void Drop();
	/** Makes the boxes, for the moon there is, if they are not made. */
	void MakeBoxes();

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Boxes;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> MID;
	TArray<FIceJet> Jets;
	/** The moon's land, for the ground's height at the vents. */
	TSharedPtr<FPlanetTerrainParams> Land;
	bool bMissing = false;
	/** What the boxes were made for. */
	FVector MadeSeed = FVector::ZeroVector;
	double MadeRadiusCm = 0.0;
	float MadePlumes = 0.f;
	bool bShown = false;
};
