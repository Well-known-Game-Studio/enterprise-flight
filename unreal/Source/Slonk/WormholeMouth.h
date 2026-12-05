// Slonk - a wormhole's mouths in the world (stage 1 of docs/research/wormholes.md: the mouth seen from outside). A pair of
// AWormholeMouth actors, A and B, each a lens sphere (M_Wormhole, as the black hole's is drawn) that bends the light round
// it by the wormhole's shape (Wormhole.h, its tables in two small float textures) and shows, within the disc of the
// throat, the other mouth's sky:
//   - this side's light, bent, is looked up on the screen where it comes from (the scene behind: the star sphere,
//     the sprites, planets), and off the screen in the star sphere's own field;
//   - the far side's sky is drawn here: the faint star field as it is from there (the same within FarSameSkyLy of
//     here, a field of its own beyond: a mouth across the galaxy shows other stars), and the stars, nebulae and
//     planets as the distant-star sprites would draw them from the far mouth (UDistantStarsComponent::DescribeSky),
//     the brightest MaxBright of them.
// The lens is placed for the camera as the black hole's is: shrunk toward it, the same angles, when the mouth is too far
// to draw where it is; the picture is computed from the camera's true place, in throat radii, so the shrinking changes
// nothing. The two mouths are joined as FWormholeGlue joins them (a straight run along the line from A to B).
// Nothing can go through yet (stage 4), nor see from inside a mouth (stage 3).

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Wormhole.h"
#include "DistantStarsComponent.h"
#include "WormholeMouth.generated.h"

class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class UTexture2D;
class UDistantStarsComponent;

UCLASS()
class SLONK_API AWormholeMouth : public AActor
{
	GENERATED_BODY()

public:
	AWormholeMouth();
	virtual void Tick(float DeltaSeconds) override;

	/** A pair: mouth A at AWorld and B at BWorld (world cm; B may be light-years off), a throat RhoCm in radius, the
	 *  shape in throat radii. Joined for a straight run from A to B. */
	static void SpawnPair(UWorld* World, const FVector& AWorld, const FVector& BWorld, double RhoCm, const FWormholeMetric& Shape, AWormholeMouth*& OutA, AWormholeMouth*& OutB);
	/** Every wormhole mouth in the world let go. */
	static int32 RemoveAll(UWorld* World);

	/** The shape (in throat radii), the throat's radius (cm), and which mouth of the pair this is. */
	FWormholeMetric Shape;
	double RhoCm = 5.0e6;
	bool bIsA = true;
	TWeakObjectPtr<AWormholeMouth> Twin;
	/** How the mouths are joined (in A's terms: a direction n out of A is AToB(n) out of B). */
	FWormholeGlue Glue;

	/** The lens's radius in throat radii: beyond it the bending is left out (it fades to nothing toward the rim). */
	UPROPERTY(EditAnywhere, Category = "Wormhole") float LensRadiusRho = 60.f;
	/** The far side's faint star field is this side's while the mouths are within this many light-years, its own
	 *  beyond (the faint stars are the far background, the same from anywhere near). */
	UPROPERTY(EditAnywhere, Category = "Wormhole") double FarSameSkyLy = 1000.0;
	/** How often the far side's bright things are found again (s). */
	UPROPERTY(EditAnywhere, Category = "Wormhole") float BrightInterval = 0.5f;
	/** The lab's two test skies instead of the real ones (`wormhole sky test`), for comparing a frame with the lab's
	 *  picture of the same view (Lab.Wormhole.Pose). */
	bool bTestSky = false;

	static constexpr int32 MaxBright = 64;

	/** A direction about this mouth (world axes) as the same direction about the twin: the far side's sky is looked up
	 *  there. */
	FVector ToTwin(const FVector& N) const { return bIsA ? Glue.AToB(N) : Glue.BToA(N); }
	/** The far side's star field seed: 0 (this side's) within FarSameSkyLy, else one of the far mouth's own. */
	float FarSeed() const;
	/** The far side's bright things as last found, brightest first (for the debug readout and the tests). */
	const TArray<FDistantLook>& GetFarLooks() const { return FarLooks; }
	/** The camera's place about this mouth in throat radii (world axes), as the lens was last drawn for. */
	FVector GetRelCam() const { return RelCam; }

	/** Writes the camera's view of this mouth (its place in throat radii, its axes, its field of view, the shape and
	 *  the gluing) for Lab.Wormhole.Pose to draw the same view from the tables. */
	bool ExportPose(const FString& Path) const;
	/** One line about this mouth: shape, size, where the twin is, the camera's distance. */
	FString Describe() const;

	/** The tables' textures' texel coordinate of a value, as M_Wormhole's lookups compute it (for the tests: the
	 *  shader's arithmetic, here). */
	static double TexU(double U, int32 N) { return (FMath::Clamp(U, 0.0, 1.0) * (N - 1) + 0.5) / N; }

private:
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Lens;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> LensMID;
	UPROPERTY() TObjectPtr<UTexture2D> GHTex;
	UPROPERTY() TObjectPtr<UTexture2D> FTex;
	UPROPERTY() TObjectPtr<UTexture2D> BrightTex;
	float MeshUnitRadius = 1.f;
	TSharedPtr<FWormholeTables> Tables;
	TArray<FDistantLook> FarLooks;
	float BrightTimer = 0.f;
	FVector RelCam = FVector::ZeroVector;

	void MakeTables();
	void FindBright(UDistantStarsComponent* Sky);
	UDistantStarsComponent* PlayerSky() const;
};
