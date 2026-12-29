// Slonk - draws every star that is too far away to render as a mesh as a correctly sized glow sprite
// just inside the ship's star sphere, so the sun never disappears from across the system.

#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "DistantStarsComponent.generated.h"

class AStarBody;
class ANebula;
class APlanetBody;
class UStaticMesh;
class UStaticMeshComponent;
class UTexture2D;
class UMaterialInstanceDynamic;
class UMaterialInterface;

/** How one far thing looks from a viewpoint, as a glow sprite draws it (M_StarGlow's far look): its bearing, the sprite's
 *  width at SpriteDistance (cm), and the glow's parameters. */
struct FDistantLook
{
	FVector Dir = FVector::ForwardVector;
	double Width = 0.0;
	float DiscFraction = 0.f;
	float DiscFill = 0.f;
	float DiscIntensity = 0.f;
	float DiscLimbDarkening = 0.f;
	float Falloff = 2.f;
	float Intensity = 0.f;
	FLinearColor StarColor = FLinearColor::White;
	FLinearColor CoronaColor = FLinearColor::White;
	/** How bright its halo's rays are against its halo: a star's, and a world's as a point of light; a cloud has none. */
	float Rays = 0.5f;
	/** How far off it is, cm. */
	double Dist = 0.0;
	/** What a sky drawn from the list has a use for and the sprites have not (BrightSky.ush). How much of a body it is, hiding what
	 *  is behind it: a star's disc is; a world by its size (0 the sprite's even disc, 1 a lit globe). A world's bearing to its
	 *  star, and its globe's light where that is overhead. And the light of a star's corona at its limb from close to. */
	float Solid = 0.f;
	FVector SunDir = FVector::ZeroVector;
	FLinearColor GlobeColor = FLinearColor::Black;
	float NearCorona = 0.f;
};

/**
 * Attach to the player ship (absolute rotation, so children sit on world axes). Each tick it finds
 * every AStarBody further away than AStarBody::GlowHandStartCm and places a camera-facing
 * additive plane at SpriteDistance along the bearing to the star, scaled so the photosphere disc
 * subtends the true angular diameter (2R / D) with a glow around it that never shrinks below
 * MinAngularSize. The star itself hides its own glow past the hand-over distance.
 */
UCLASS(ClassGroup = (Starship), meta = (BlueprintSpawnableComponent))
class SLONK_API UDistantStarsComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	UDistantStarsComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** Distance (cm) at which the stand-in sprites are drawn. Must be inside the ship's star sphere. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Distant Stars")
	double SpriteDistance = 4.0e11;

	/**
	 * Artistic enlargement of the distant disc: the real sun is only half a degree across at 1 AU, which reads
	 * as a dot. Blended in from 1x at the mesh hand-over distance to the full value at ScaleFullDistance.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Distant Stars", meta = (ClampMin = "1", ClampMax = "10"))
	float ApparentSizeScale = 3.f;

	/** Distance (cm) at which ApparentSizeScale applies in full. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Distant Stars")
	double ScaleFullDistance = 2.0e12;

	/** Minimum width of the glow sprite as a fraction of SpriteDistance (radians, roughly). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Distant Stars")
	float MinAngularSize = 0.08f;

	/** How far the glow extends beyond the disc, in disc radii, when the disc is large enough to matter. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Distant Stars")
	float GlowRadii = 3.5f;

	/** Glow brightness multiplier on top of the star's CoronaIntensity. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Distant Stars")
	float GlowIntensityScale = 30.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Distant Stars")
	TSoftObjectPtr<UMaterialInterface> GlowMaterial;

	/** Seconds between rescans of the level for star actors. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Distant Stars")
	float RescanInterval = 1.f;

	/** Nebulae beyond the render horizon get a glow sprite too, once they subtend at least this many degrees. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Distant Stars")
	float NebulaMinAngularDeg = 0.02f;

	/** The sprite never reads smaller than this many degrees, so a distant nebula is a smudge of a few pixels and not
	 *  a dot (any more and a far cloud is drawn many times its size, and shrinks into the volume at the hand-over). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Distant Stars")
	float NebulaMinApparentDeg = 0.1f;

	/** Glow brightness of a nebula sprite relative to its Brightness. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Distant Stars")
	float NebulaGlowScale = 6.f;

	/** Planets and moons beyond the horizon: a point of light this wide at least, a lit disc at the true angular
	 *  size once that passes PlanetDiscMinDeg. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Distant Stars")
	float PlanetMinApparentDeg = 0.3f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Distant Stars")
	float PlanetDiscMinDeg = 0.06f;
	/** Brightness of a planet disc and of its point of light: kept below the bloom threshold so a far planet
	 *  reads as a crisp point, not a halo (the sun's sprite sits near 60). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Distant Stars")
	float PlanetDiscIntensity = 12.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Distant Stars")
	float PlanetPointIntensity = 6.f;
	/** A planet sprite needs (radius / distance)^2 above this: in-system worlds pass (a giant at 19 AU is 1e-12),
	 *  the planets of another star system (1e-20) do not. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Distant Stars")
	double PlanetMinApparentArea = 1.0e-13;
	/** Beyond this distance (cm, 50 AU) a star's glow dims as (FarDimStartCm / distance)^FarDimIntensityExp and
	 *  its minimum glow size shrinks, so a neighbouring sun is a bright point of its own colour, not a second
	 *  sun-sized glow. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Distant Stars")
	double FarDimStartCm = 7.5e14;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Distant Stars")
	float FarDimIntensityExp = 0.2f;

	/** The far stars, nebulae and planets as seen from Here (world cm), as the sprites draw them, in the order they
	 *  are drawn. bSole: nothing else of them is drawn from there (no star body, nebula volume or planet mesh: a
	 *  wormhole's far mouth), so none is faded for a hand-over and the near ones are kept. bSolePlanets: the same for
	 *  the planets alone (a far mouth whose worlds are staged in their own meshes, its stars and nebulae not), as bSole
	 *  where not given. Uses the last scan. */
	void DescribeSky(const FVector& Here, bool bSole, TArray<FDistantLook>& Out) const { DescribeSky(Here, bSole, bSole, Out); }
	void DescribeSky(const FVector& Here, bool bSole, bool bSolePlanets, TArray<FDistantLook>& Out) const;

	/** The most far things a material draws from a list, the brightest (BrightSky.ush's SLONK_LOOKS), and the texels it has
	 *  for each. */
	static constexpr int32 MaxLooks = 64;
	static constexpr int32 LookTexels = 6;
	/** M_StarGlow's near corona at the limb against its Intensity: its NearGain (3), 0.9, and what its streamers and holes leave on the
	 *  whole (0.28). */
	static constexpr float NearCoronaGain = 0.76f;
	/** An empty list for a material to draw the far things from by their bearing, where there is no picture of them to look
	 *  up: a wormhole's sides, the sky past the edge of the screen at warp. */
	static UTexture2D* MakeLooksTexture(const TCHAR* Name);
	/** Fills it from List, left with no more than are drawn, the brightest, and those from the furthest to the nearest, as they are
	 *  laid over each other. Their number. */
	int32 PackLooks(TArray<FDistantLook>& List, UTexture2D* Tex) const;
	/** The texels of that, a row of MaxLooks for each of the LookTexels. */
	static void LayOutLooks(TArray<FDistantLook>& List, double SpriteDistance, TArray<FLinearColor>& OutTexels);
	/** The tangent of how far off the middle the edge of a ball is seen, from Dist of its centre: that of the sine Radius / Dist, not
	 *  Radius / Dist itself, which a near one is wider than. */
	static double LimbTan(double Radius, double Dist) { return Radius / FMath::Sqrt(FMath::Max(Dist * Dist - Radius * Radius, 0.02 * Radius * Radius)); }

private:
	void Rescan();
	UStaticMeshComponent* EnsureSprite(int32 Index);
	TArray<FDistantLook> Looks;

	UPROPERTY() TObjectPtr<UStaticMesh> PlaneMesh;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Sprites;
	UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> SpriteMIDs;
	TArray<TWeakObjectPtr<AStarBody>> Stars;
	TArray<TWeakObjectPtr<ANebula>> Nebulae;
	TArray<TWeakObjectPtr<APlanetBody>> Planets;
	TWeakObjectPtr<const class UDirectionalLightComponent> Sunlight;
	float RescanTimer = 0.f;
};
