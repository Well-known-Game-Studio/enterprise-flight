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
	/** The near cube's size (texels a face), how often it is caught again (s), and within how many lens radii of the
	 *  mouth the camera must be for it to be caught at all. */
	UPROPERTY(EditAnywhere, Category = "Wormhole") int32 NearCubeSize = 1024;
	UPROPERTY(EditAnywhere, Category = "Wormhole") float NearCaptureInterval = 1.f;
	UPROPERTY(EditAnywhere, Category = "Wormhole") float NearCaptureLensRadii = 3.f;
	/** The far staging area's cube size and how often it is caught again (s). */
	UPROPERTY(EditAnywhere, Category = "Wormhole") int32 FarCubeSize = 1024;
	UPROPERTY(EditAnywhere, Category = "Wormhole") float FarCaptureInterval = 2.f;
	/** The worlds set out in the far staging area, as of the last catch. */
	int32 GetStagedCount() const { return Staged.Num(); }
	/** Debug (`wormhole near cube|sky|both`): this side's bent light from the near cube alone, the sky alone, or both. */
	int32 NearDebug = 0;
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
	/** The view from inside (stage 3, `wormhole ride`): the camera taken to proper distance L along the wormhole (+ on mouth
	 *  A's side, - on B's), its own direction about the mouth kept as it was, drawn by M_PP_Wormhole over the whole screen
	 *  but the ship; eased from FromL to ToL over Seconds (0: at once). Nothing moves: the view alone rides. */
	void StartRide(double FromL, double ToL, double Seconds);
	void StopRide();
	bool IsRiding() const { return bRiding; }
	/** Whether the view from inside can be drawn (M_PP_Wormhole was found). */
	bool CanRide() const { return PPMID != nullptr && InsideView != nullptr; }
	double GetRideL() const { return RideL; }

	/** One line about this mouth: shape, size, where the twin is, the camera's distance. */
	FString Describe() const;

	/** The tables' textures' texel coordinate of a value, as M_Wormhole's lookups compute it (for the tests: the
	 *  shader's arithmetic, here). */
	static double TexU(double U, int32 N) { return (FMath::Clamp(U, 0.0, 1.0) * (N - 1) + 0.5) / N; }

private:
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Lens;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> LensMID;
	/** The view from inside: M_PP_Wormhole, weighted in while riding. */
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> PPMID;
	UPROPERTY() TObjectPtr<class UPostProcessComponent> InsideView;
	bool bRiding = false;
	double RideL = 0.0, RideFrom = 0.0, RideTo = 0.0, RideSeconds = 0.0, RideAge = 0.0;
	FVector RideRadial = FVector::ZAxisVector;
	/** A parameter both materials share (the lens and the view from inside), set on both. */
	void SetScalarAll(FName Name, float Value);
	void SetVectorAll(FName Name, const FLinearColor& Value);
	void SetTextureAll(FName Name, class UTexture* Value);
	UPROPERTY() TObjectPtr<UTexture2D> GHTex;
	UPROPERTY() TObjectPtr<UTexture2D> FTex;
	UPROPERTY() TObjectPtr<UTexture2D> BrightTex;
	/** This side's bright things (the sprites as the player sees them about this mouth), for light bent in from off the
	 *  screen, and the bodies about it caught in a cube (the ship, its star sphere and its sprites left out: the lens draws
	 *  the sky and the bright things itself, sharp). */
	UPROPERTY() TObjectPtr<UTexture2D> NearBrightTex;
	UPROPERTY() TObjectPtr<class USceneCaptureComponentCube> NearCapture;
	UPROPERTY() TObjectPtr<class UTextureRenderTargetCube> NearCube;
	/** The far side's staging area: the worlds about the other mouth (within the render horizon, where the sprites leave
	 *  them to their meshes), set out about this mouth as far off as they are from that one, in their own meshes and
	 *  materials, seen only by FarCapture and lit only by StageLight (lighting channel 2) from their own star; the cube
	 *  it catches is the far side's sky's worlds, the far stars and the Milky Way being drawn by the lens itself. */
	UPROPERTY() TObjectPtr<class USceneCaptureComponentCube> FarCapture;
	UPROPERTY() TObjectPtr<class UTextureRenderTargetCube> FarCube;
	UPROPERTY() TObjectPtr<class UDirectionalLightComponent> StageLight;
	/** How far the camera is from this mouth (cm) while it is near enough for its far stage to be caught, else -1: of two
	 *  mouths both near enough (each pair's stage shares lighting channel 2, and a directional light reaches everything on
	 *  it), only the nearer's stage is caught and lit. */
	double StageCamCm = -1.0;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> StageParts;
	TArray<TWeakObjectPtr<class APlanetBody>> Staged;
	float MeshUnitRadius = 1.f;
	TSharedPtr<FWormholeTables> Tables;
	TArray<FDistantLook> FarLooks;
	TArray<FDistantLook> NearLooks;
	float BrightTimer = 0.f;
	float NearCaptureTimer = 0.f;
	float FarCaptureTimer = 0.f;
	FVector RelCam = FVector::ZeroVector;

	void MakeTables();
	void FindBright(UDistantStarsComponent* Sky);
	/** Packs bright things into a list texture as M_Wormhole reads them (three texels each); how many. */
	int32 PackBright(TArray<FDistantLook>& Looks, UTexture2D* Tex, const UDistantStarsComponent* Sky) const;
	/** The near cube: made when the camera first comes near, caught again every NearCaptureInterval while it is. */
	void UpdateNearCapture(float DeltaSeconds, double CamRadii);
	/** The staging area: its worlds found again, set out and caught every FarCaptureInterval while the camera is near. */
	void UpdateFarStage(float DeltaSeconds, double CamRadii);
	/** Sets out one world's far look (surface, clouds, atmosphere) about the stage, as it lies from the other mouth. */
	void StageWorld(const class APlanetBody* World, const FVector& TwinLoc, const FVector& Stage);
	UDistantStarsComponent* PlayerSky() const;
};
