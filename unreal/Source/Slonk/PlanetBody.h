// Slonk - a planet / moon body with procedural surface, clouds and a star-lit atmosphere shell.
// Spawned by hand or by the PCG solar-system graph.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "FarBody.h"
#include "PlanetTerrain.h"
#include "Civilization.h"
#include "BuildingMeshes.h"
#include "WorldGenome.h"
#include "FaunaProfile.h"
#include "FloraProfile.h"
#include "LandLiquids.h"
#include "Landmarks.h"
#include "PlanetWeather.h"
#include "Aurora.h"
#include "SpaceWeather.h"
#include "Async/Future.h"
#include "PlanetBody.generated.h"

class UPlanetTerrainComponent;
class UPlanetFaunaComponent;
class UPlanetPrecipComponent;
class UPlanetFogComponent;
class UPlanetLightningComponent;
class UPlanetPlumesComponent;
class UPlanetSpringsComponent;
namespace SlonkPrecip { struct FSkyOver; }
namespace SlonkFog { struct FDeckAir; }

class UStaticMeshComponent;
class USphereComponent;
class UDynamicMeshComponent;
class UPlanetInstancesComponent;
class UMaterialInstanceDynamic;
class UTexture2D;
class UHierarchicalInstancedStaticMeshComponent;
class UDynamicMesh;

/** Every normal of a unit sphere built from a box (AppendSphereBox: the shell's, the far ground's, the aurora's and the
 *  near ground's spheres) set to its vertex's own direction, so no seam shows along the box's twelve edges. */
void SlonkSetSphereNormals(UDynamicMesh* Mesh);

UENUM(BlueprintType)
enum class EPlanetArchetype : uint8
{
	Auto        UMETA(DisplayName = "Auto (from location hash)"),
	Terrestrial,
	Ocean,
	Desert,
	Ice,
	Lava,
	GasGiant,
	Moon,
	/** Thick yellow cloud deck, no surface visible. */
	Venus,
	/** Red deserts, polar caps, thin pink sky, a little water. */
	Mars,
	/** Neptune-like: azure and violet bands, white streaks, a cold deep haze, and a light ring of comet ice. Never rolled; placed by hand. */
	IceGiant
};

UENUM(BlueprintType)
enum class EMoonKind : uint8
{
	Rocky,
	Icy,
	Lava
};

/** Everything that drives the planet look. Exposed so PCG / designers can override any field. */
USTRUCT(BlueprintType)
struct FPlanetStyle
{
	GENERATED_BODY()

	// Surface
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Surface") FLinearColor OceanColor = FLinearColor(0.05f, 0.17f, 0.35f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Surface") FLinearColor LandColor = FLinearColor(0.30f, 0.36f, 0.18f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Surface") FLinearColor LandColor2 = FLinearColor(0.55f, 0.45f, 0.28f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Surface") FLinearColor MountainColor = FLinearColor(0.55f, 0.52f, 0.50f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Surface") FLinearColor IceColor = FLinearColor(0.90f, 0.93f, 0.97f);
	/** 0 = all land, 1 = all ocean. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Surface", meta = (ClampMin = "0", ClampMax = "1")) float SeaLevel = 0.5f;
	/** Latitude (|z| of the unit normal) where polar ice begins; 2 disables caps. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Surface") float IceCapStart = 0.82f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Surface") float NoiseScale = 3.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Surface") float OceanRoughness = 0.22f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Surface") float LandRoughness = 0.9f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Surface") FLinearColor ShallowColor = FLinearColor(0.1f, 0.35f, 0.5f);
	/** Its rivers and lakes; what a crack in an icy crust, or a dune's dark sand, turns the ground's own colour by; and the crust a basin's
	 *  water leaves as it dries. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Surface") FLinearColor FreshColor = FLinearColor(0.06f, 0.16f, 0.17f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Surface") FLinearColor StainColor = FLinearColor(0.78f, 0.5f, 0.34f);
	/** 0..1: how much of its dark dust the rain washes off its high ground into its valleys' floors and over its plains, which are then its
	 *  StainColor's, and its ridges pale. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Surface") float DarkWash = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Surface") FLinearColor CrustColor = FLinearColor(0.86f, 0.85f, 0.81f);
	/** Height of the sea's swell near the camera, cm (the terrain material's own default; a methane sea lies nearly still). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Surface") float SwellCm = 120.f;
	/** Strength of the procedural normal detail. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Surface") float NormalStrength = 0.25f;
	/** Impact craters (0 none .. 1 lunar). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Surface", meta = (ClampMin = "0", ClampMax = "1")) float CraterStrength = 0.f;
	/** Smooth dark basins between cratered highlands (0 none .. 1 lunar maria). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Surface", meta = (ClampMin = "0", ClampMax = "1")) float MariaStrength = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Surface") float DetailNormalScale = 5.f;
	/** Night-side city lights on land (0 = none). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Surface") float NightLightIntensity = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Surface") FLinearColor NightLightColor = FLinearColor(1.0f, 0.8f, 0.5f);
	/** Emissive strength of the "ocean" (molten rock on lava worlds). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Surface") float LavaEmissive = 0.f;
	/** 1 = fully latitude-banded (gas giant), 0 = continents. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Surface", meta = (ClampMin = "0", ClampMax = "1")) float BandStrength = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Surface") float BandScale = 14.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Surface") float BandWarp = 0.6f;
	/** Vertex displacement of land above sea level as a fraction of the radius (heightmap relief). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Surface", meta = (ClampMin = "0", ClampMax = "0.2")) float ReliefFraction = 0.006f;
	/** Size scale of the crater fields (1 = lunar: basins up to a third of the radius); larger = smaller craters. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Surface") float CraterScale = 1.f;

	// Rings
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rings") bool bRings = false;
	/** Inner / outer edge of the ring system in planet radii. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rings") float RingInner = 1.5f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rings") float RingOuter = 2.4f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rings") FLinearColor RingColor = FLinearColor(0.85f, 0.78f, 0.65f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rings", meta = (ClampMin = "0", ClampMax = "1")) float RingOpacity = 0.9f;
	/** Offsets the ring band noise so no two ring systems match. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rings") float RingSeed = 0.f;
	/** Fine ringlet frequency multiplier. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rings") float RingDetail = 1.f;

	// Clouds
	/** 0..1 lineae on an icy moon: long double-ridged cracks in the ice, stained brown (Europa). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Surface", meta = (ClampMin = "0", ClampMax = "1")) float Lineae = 0.f;
	/** 0..1 plumes on an icy moon: jets of vapour and ice out of four great cracks about a pole (IcePlumes.h; Enceladus). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Surface", meta = (ClampMin = "0", ClampMax = "1")) float Plumes = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Clouds") bool bClouds = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Clouds", meta = (ClampMin = "0", ClampMax = "1")) float CloudCoverage = 0.45f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Clouds") float CloudScale = 4.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Clouds") FLinearColor CloudColor = FLinearColor::White;
	/** Cloud layer height as a fraction of the radius. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Clouds") float CloudHeightFraction = 0.006f;
	/** Extra spin of the cloud layer, deg/s. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Clouds") float CloudSpinDegPerSec = 0.5f;
	/** Internal evolution of the cloud shapes (noise units per second). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Clouds") float CloudDrift = 0.03f;
	/** Volumetric layer: bottom above the surface and thickness, km (Earth: cumulus from 2 km, tops by 10). 0 thickness = no volumetric layer. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Clouds") float CloudBaseKm = 2.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Clouds") float CloudThicknessKm = 8.f;
	/** Density of the volumetric layer relative to Earth cumulus (0.2 is Martian water ice, 2 is the Venus deck). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Clouds") float CloudDensity = 1.f;
	/** 0 broken cumulus, 1 a continuous deck. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Clouds", meta = (ClampMin = "0", ClampMax = "1")) float CloudDeck = 0.f;

	// Atmosphere
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Atmosphere") bool bAtmosphere = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Atmosphere") FLinearColor AtmosphereColor = FLinearColor(0.35f, 0.6f, 1.0f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Atmosphere") FLinearColor SunsetColor = FLinearColor(1.0f, 0.45f, 0.15f);
	/** Shell thickness as a fraction of the radius (how far the glow extends past the limb). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Atmosphere", meta = (ClampMin = "0", ClampMax = "0.5")) float AtmosphereDepth = 0.08f;
	/** Falloff of the limb glow with height: higher = thinner, sharper. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Atmosphere") float Falloff = 2.f;
	/** Shape of the haze over the disc: higher keeps haze near the limb. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Atmosphere") float HazePower = 4.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Atmosphere") float Intensity = 2.2f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Atmosphere", meta = (ClampMin = "0", ClampMax = "1")) float Opacity = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Atmosphere", meta = (ClampMin = "0", ClampMax = "1")) float Haze = 0.03f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Atmosphere", meta = (ClampMin = "0", ClampMax = "1")) float SunsetStrength = 0.8f;
	/** Glow left on the night side (0 = pitch black). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Atmosphere", meta = (ClampMin = "0", ClampMax = "1")) float NightFactor = 0.04f;
	/** Volumetric (Sky Atmosphere) layer: Rayleigh scale height in km. 0 = derive from AtmosphereDepth. Set per world by the archetype. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Atmosphere") float AtmosphereScaleHeightKm = 0.f;
	/** Volumetric layer top in km. 0 = a few scale heights. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Atmosphere") float AtmosphereHeightKm = 0.f;
	/** The haze's (Mie) scale height in km. 0 = a quarter of the Rayleigh scale height, the air's ordinary haze; the
	 *  genome sets a low one for a haze lying in the lowlands, denser at the ground for the same column. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Atmosphere") float HazeScaleHeightKm = 0.f;
	/** The haze's colour: white scatters every colour alike, as the air's ordinary haze does; a tint scatters its own
	 *  colour and takes up the others. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Atmosphere") FLinearColor HazeColor = FLinearColor::White;
	/** Scales the sky's Rayleigh scattering (the Sky Atmosphere, near the world): 1 as the colour gives it; the genome
	 *  sets it so a sky turned from blue is no brighter than the archetype's. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Atmosphere") float SkyScatterScale = 1.f;
	/** Scales the far atmosphere shell's sky colour: 1 as the colour gives it; the genome sets it so a sky turned from
	 *  blue glows no brighter from afar than the archetype's (the shell shows the colour itself, not its Rayleigh ratio). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Atmosphere") float SkyShellScale = 1.f;
};

/** A planet's second tick, after the camera has moved this frame (TG_PostUpdateWork): its ground chosen for the view.
 *  The world turns in its first tick (before the walker and ship it carries move with it); the view it is seen from is
 *  only known once the camera has followed them, and chunks chosen from the last frame's view were metres off it,
 *  enough to flip a chunk between levels from one frame to the next. */
USTRUCT()
struct FPlanetViewTickFunction : public FTickFunction
{
	GENERATED_BODY()
	class APlanetBody* Target = nullptr;
	virtual void ExecuteTick(float DeltaTime, ELevelTick TickType, ENamedThreads::Type CurrentThread, const FGraphEventRef& MyCompletionGraphEvent) override;
	virtual FString DiagnosticMessage() override { return TEXT("FPlanetViewTickFunction"); }
};
template<> struct TStructOpsTypeTraits<FPlanetViewTickFunction> : public TStructOpsTypeTraitsBase2<FPlanetViewTickFunction> { enum { WithCopy = false }; };

/** What a world's wear did, for its log line (APlanetBody::UpdateLandModel). */
struct FLandTook
{
	double Seconds = 0.0;
	double DeepestCm = 0.0;
	double MeanCutCm = 0.0;
	double LakeShare = 0.0;
	/** Read from the disk rather than made (and kept there, once made). */
	bool bFromDisk = false;
	bool bKept = false;
};

UCLASS()
class SLONK_API APlanetBody : public AActor, public IFarBody
{
	GENERATED_BODY()

public:
	// IFarBody
	virtual void SetBeyondHorizon(bool bBeyond) override;
	virtual bool IsBeyondHorizon() const override { return bBeyondHorizon; }

	APlanetBody();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
#if WITH_EDITOR
	virtual void PostEditMove(bool bFinished) override;
#endif
	virtual void Tick(float DeltaTime) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void PreRegisterAllComponents() override;
	/** The ground, the animals and the towns chosen for this frame's view (FPlanetViewTickFunction). */
	void TickView(float DeltaTime);
	FPlanetViewTickFunction ViewTick;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> Body;

	/** Analytic collision at the body's radius (the render spheres carry no usable collision). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USphereComponent> CollisionSphere;

	/** Dense cube-sphere used when the camera is close (built on demand with GeometryScript). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UDynamicMeshComponent> DetailBody;

	/**
	 * In game the far sphere and the cloud shell are generated cube-spheres like the detail mesh (the engine's unit
	 * sphere asset gave the material different vertex positions, so continents changed at the hand-over). Body and
	 * Clouds keep the static meshes for the editor viewport and for collision.
	 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UDynamicMeshComponent> FarBody;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UDynamicMeshComponent> CloudsMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> Clouds;

	/**
	 * Quadtree terrain for worlds with relief (game only): six cube-sphere roots split toward the camera down to
	 * metre cells, built from the height field in PlanetTerrain.h. Replaces the far/detail spheres and the clipmap
	 * patches on those worlds; gas giants keep the shader-shaded sphere.
	 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UPlanetTerrainComponent> Terrain;

	/** The animals round the camera on a world with life (PlanetFaunaComponent.h), on the terrain's frame: made with the
	 *  terrain, configured with its scatter. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UPlanetFaunaComponent> Fauna;

	/** What falls from the clouds about the camera, rain, snow or ash (PrecipComponent.h): made with the terrain. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UPlanetPrecipComponent> Precip;

	/** What hangs in the air about the camera, fog and the veil of what falls (FogComponent.h): made with the terrain. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UPlanetFogComponent> Fog;

	/** Lightning close by in a storm over the camera (LightningComponent.h): made with the terrain. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UPlanetLightningComponent> Lightning;

	/** The hot springs about the camera (SpringsComponent.h): made with the terrain. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UPlanetSpringsComponent> Springs;

	/** An icy moon's plumes (PlumesComponent.h): made with its look, on a moon that has any. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UPlanetPlumesComponent> Plumes;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> Atmosphere;

	/** The auroral ovals' glow (M_PlanetAurora): a sphere at the top of the layer they glow in, drawn from outside, on a
	 *  world that has them (game only). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UDynamicMeshComponent> AuroraMesh;

	/** Flat annulus in the equatorial plane, built on demand when the style has rings. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UDynamicMeshComponent> Rings;

	/** Radius in km. Drives the body's world scale directly (PCG feeds this through a property override). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet")
	float RadiusKm = 600.f;

	/** Rotation about the local Z axis in degrees per second. 0.0042 is a 24-hour day; the old stylised 0.3 (a
	 *  20-minute day, 30 km/s of ground speed on an Earth) is rescaled to a real day in BeginPlay. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet")
	float SpinDegPerSec = 0.0042f;

	/** Whether the world is holding its spin this frame: the player is near its surface (slonk.Planet.HoldSpin). */
	bool IsSpinHeld() const { return bSpinHeld; }

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet")
	FString PlanetName;

	/** Which preset to start from. Auto hashes the spawn location so PCG planets vary without attribute plumbing. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet")
	EPlanetArchetype Archetype = EPlanetArchetype::Auto;

	/** PCG can set this (0..1) to pick the archetype deterministically instead of hashing the location. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet", meta = (ClampMin = "0", ClampMax = "1"))
	float ArchetypeSelector = -1.f;

	/** For placed showcase moons: fix the moon kind and the haze instead of rolling them from the seed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet") bool bForceMoonKind = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet", meta = (EditCondition = "bForceMoonKind")) EMoonKind ForcedMoonKind = EMoonKind::Icy;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet") bool bForceHazy = false;
	/** Giants: the palette family (0 Jovian, 0.6 Saturnian, 0.95 Neptunian) instead of rolling it; negative rolls. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet") float PaletteFamily = -1.f;
	/** Give this world the showcase moons even without rings. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet") bool bShowcaseMoons = false;
	/** How far the world departs from the Earth-like version of its archetype (FWorldGenome), 0 to 1: 0 for the home
	 *  system and the charted neighbours, which look as they always have; the uncharted stars' worlds get theirs
	 *  from SlonkGenome::WorldStrangeness. Set before the appearance is resolved. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet", meta = (ClampMin = "0", ClampMax = "1")) float Strangeness = 0.f;
	/** The bearing of the star the world orbits, planet-local and unit, set by whatever spawns it (AStarSystem, the
	 *  spawnplanet command) before its appearance is resolved: a world spawns unrotated, and a locked one never turns,
	 *  so it is the climate's axis for good. Zero for a world placed by hand, which is never locked. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet") FVector StarBearing = FVector::ZeroVector;
	/** How hard the star's tides pull on the world, 0..1 (1 close in, 0 from 0.6 AU out): how likely a strange world is
	 *  to be held with one face to it (SlonkGenome::Roll). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet", meta = (ClampMin = "0", ClampMax = "1")) float TidalPull = 0.f;
	/** Debug: lock a strange world with a climate to its star whatever its roll (it still needs a StarBearing). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet") bool bForceTidalLock = false;
	/** For debug (ship spawnplanet ... geology <kind>): the geology a strange world has whatever its genome rolled (an
	 *  EGeology, PlanetTerrain.h); 0 leaves it the genome's. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet") uint8 ForcedGeology = 0;
	/** For debug (ship spawnplanet ... landmarks <kind|all>): the kinds of landmark that stand on the world whatever it
	 *  rolled, a bit to each ELandmark (Landmarks.h); 0 leaves it its roll. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet") uint8 ForcedLandmarks = 0;
	/** For debug (ship spawnplanet ... day <hours>): the length of the world's day whatever it rolled, hours (negative
	 *  turns it the other way); 0 leaves it its roll. A world the tides hold still does not turn whatever this says. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet") float ForcedDayHours = 0.f;
	/** For debug (ship spawnplanet ... storms <thunder|dust|ion|ash|none>): the kind of storm the world has whatever it
	 *  rolled, as 1 + EStormKind; 0 leaves it its roll. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet") uint8 ForcedStorms = 0;
	/** What the world's storms are of (rolled with its look), how stormy it is, 0..1, and the colour of its charged air
	 *  (an ion storm's). */
	EStormKind GetStormKind() const { return StormKind; }
	float GetStormAmount() const { return StormAmount; }
	/** How its storms look (SlonkWeather::StormLook), for the materials. */
	FStormLook GetStormLook() const;
	/** The share of its storms' flashes the shell shows, seen from over the world's clouds: a Venus's thunder lights its
	 *  deck from some 20 km under its top, a few tens of optical depths, so 0.15 of it comes out; 1 elsewhere. The clouds
	 *  in depth, which a camera under or in the deck sees from close by, take the flashes whole. */
	float ShellLightningShare() const;
	/** The activity of the star the world's auroras answer to (Aurora.h): its system's star's (AStarSystem::StarActivityOf,
	 *  the companion's where that is the nearer), found as its auroras are resolved; the Sun's with no system near. */
	FStarActivity StarActivity;
	/** The world's auroras (Aurora.h): its magnetic field, the wind on it from its star, where its ovals lie and their
	 *  look. Resolved with its appearance. */
	const FAuroraSpec& GetAurora() const { return Aurora; }
	/** The ovals now, at the game's time, under what storm from its star there is. */
	FAuroraNow GetAuroraNow() const;
	/** The storms from its star that are on the world or on their way to it, by the ship's calendar (SpaceWeather.h), and how
	 *  hard they blow on it now, 0 for none .. 1. A world with no field or no air has them as well: nothing there shows it. */
	void GetStorms(TArray<FWorldStorm>& Out) const;
	float GetStarStorm() const;
	/** The north magnetic pole's direction now, world space, and the dipole's centre (cm, world). */
	FVector GetMagneticAxisWorld() const;
	FVector GetMagneticCentreWorld() const;
	/** Debug (the `aurora` command): the wind on the world times this from now on (its ovals move); the world's star made
	 *  one of another activity at that distance (AU; 0 keeps its own); a substorm breaking out now (strength 0..1). */
	void SetAuroraWindScale(float Scale);
	void SetAuroraStarForDebug(const FStarActivity& Star, float OrbitAu);
	void KickSubstormForDebug(float Strength);
	/** A storm sent at it from outside its star's own flares (the aurora cme command), in place of the last so sent, and of one of
	 *  its star's that gets here in the same minute; none with no strength. */
	void SendStorm(const FWorldStorm& Storm) { SentStorm = Storm; }
	const FWorldStorm& GetSentStorm() const { return SentStorm; }
	/** The share of its people's lights that are burning, for a while (a storm on their wires, their switches opened): 1 for all of
	 *  them. Nobody has gone, and nothing of the style is changed. */
	void SetLightsLeft(float Share);
	float GetLightsLeft() const { return LightsLeft; }
	/** Whether the tides hold this world's face to its star: it does not turn, and its climate is laid about the star. */
	bool IsTidallyLocked() const { return Genome.bTidallyLocked; }

	/** When true, Style is (re)filled from the archetype on construction; set false to hand-tune Style. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet")
	bool bStyleFromArchetype = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet")
	FPlanetStyle Style;

	/**
	 * World location the style and noise seed are hashed from. Captured the first time the appearance is applied
	 * (in the editor for placed/PCG planets) and never updated: the floating origin moves the actor at runtime,
	 * and a seed taken from the moved location would re-roll the continents mid-flight.
	 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Planet")
	FVector SeedLocation = FVector::ZeroVector;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Planet")
	bool bSeedLocationSet = false;

	/** The archetype actually in use (after Auto resolution). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Planet")
	EPlanetArchetype ResolvedArchetype = EPlanetArchetype::Terrestrial;

	/** The alien layer over the archetype, rolled with the style from the location hash and Strangeness. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Planet")
	FWorldGenome Genome;
	/** The world's animals, rolled from the genome with it (SlonkFauna::Roll): the Earth's at strangeness 0. */
	SlonkFauna::FFaunaProfile FaunaProfile;
	/** Gives the animals the world as it stands: its field, its profile, its life and its living ground's colours. */
	void ConfigureFauna();
	/** The light the world's plants grow under, its star's by colour (FloraTypes.h), set by whatever spawns it (AStarSystem
	 *  from the star's class, the spawnplanet command from the nearest star's colour) before its appearance is resolved:
	 *  the Sun's yellow for a world placed by hand. */
	EStarLight StarLight = EStarLight::Yellow;
	/** What grows on the world, rolled from the genome and that light with its animals (SlonkFlora::Roll): the Earth's at
	 *  strangeness 0, whatever its star. The style's land colours wear its pigment (SlonkFlora::ApplyPigment), and the
	 *  terrain places its species. */
	FFloraProfile FloraProfile;
	/** The landmarks that stand on the world (SlonkLandmarks::Roll), rolled from the genome when the style is resolved:
	 *  none on any world near home. The terrain places them. */
	FLandmarkProfile LandmarkProfile;
	/** Debug (the `ship flora` command): gives the world the flora it would roll at another strangeness, or under another
	 *  star's light, from now on. The land colours go back to what they were before any pigment and take the new flora's,
	 *  the ground's materials near and far and the animals' palette follow, and the terrain places the new species. The
	 *  style is kept from here on, as a change of its people keeps it. Its genome stays its own: its sky, its seas and
	 *  its climate do not move. */
	void SetFloraForDebug(float AtStrangeness, EStarLight Light);
	/** The flora a world of a kind and a hash rolls at a strangeness under a light: from its own genome (Own) where the
	 *  strangeness is its own, else from the genome it would roll at that strangeness. */
	static FFloraProfile FloraRolledAt(const FWorldGenome& Own, EPlanetArchetype Kind, uint32 Hash, float AtStrangeness, EStarLight Light);
	/** Puts a style's land colours back to what they were before any flora's pigment (BareLand, BareLand2) and gives them
	 *  a flora's, as far as a world of the kind grows anything (GroundLifeOf): a flora rolled again never lays its pigment
	 *  over the last one's. */
	static void WearFloraPigment(const FFloraProfile& Flora, EPlanetArchetype Kind, const FLinearColor& BareLand, const FLinearColor& BareLand2, FPlanetStyle& S);

	/** For Moon archetypes: which kind of moon the location hash produced. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Planet")
	EMoonKind ResolvedMoonKind = EMoonKind::Rocky;
	/** Moon with a thick haze layer (Titan-like). */
	bool bHazyMoon = false;
	/** How much warmer its rain is, against where it freezes, than the ground's own liquid: with the nitrogen it takes up, a hazy moon's
	 *  methane stays liquid some 10 K under where it freezes alone, to some 11 km up. */
	double RainWarmerN() const { return bHazyMoon ? 0.42 : 0.0; }
	/** Between what heights its rain comes from, km: its clouds, but on a hazy moon the showers' own heaped clouds, far under its haze. */
	double RainBaseKm() const { return bHazyMoon ? 6.0 : (double)Style.CloudBaseKm; }
	double RainTopKm() const { return bHazyMoon ? 25.0 : (double)Style.CloudBaseKm + (double)Style.CloudThicknessKm; }

	UFUNCTION(BlueprintPure, Category = "Planet")
	bool IsMoon() const { return ResolvedArchetype == EPlanetArchetype::Moon; }
	/** Gas and ice giants: no ground; the painted sphere is a pressure level (the 10 bar deck). */
	UFUNCTION(BlueprintPure, Category = "Planet")
	bool IsGiant() const { return ResolvedArchetype == EPlanetArchetype::GasGiant || ResolvedArchetype == EPlanetArchetype::IceGiant; }
	bool HasSolidSurface() const { return !IsGiant(); }
	/** Atmospheric pressure in bar at an altitude above the deck of a giant (10 bar at the deck, a scale height per e-fold). */
	float PressureBarAt(double AltitudeCm) const;
	/** A giant's decks inside, drawn by the volumetric cloud layer while it wears its face (slonk.Giant.Decks): their
	 *  material instance, or null where the engine's cloud material is to be drawn. */
	UMaterialInterface* GetGiantDecksMaterial() const;
	/** Where a giant's decks lie over its deck's datum, km: from 7 bar to 0.3 (PressureBarAt), its water clouds' bases to
	 *  its storms' anvils. */
	void GiantDeckSpanKm(float& OutBottomKm, float& OutTopKm) const;
	/** The column of a giant's decks over a place as the decks draw it (GiantDecks.ush), without the detail only the GPU
	 *  has (the turbulence and the low warp, which move a band's edges a third of a band at most): whether it is a zone
	 *  (else a belt), how far into its band it lies (0 at an edge, 0.5 in its middle), and how high its top deck stands
	 *  (0..1 of the decks' depth, GiantDeckSpanKm), the map's ovals domes and its thunderstorms towers over it. */
	void GiantColumnAt(const FVector& WorldPos, bool& bOutZone, float& OutInner, float& OutTop) const;
	/** How much of the sun's cloud shadow map a camera at a place among a giant's decks should take, 0..1: none over the
	 *  top of the column it is in (the map keeps one slab a texel, and over a belt shadowed the ship as if under the deck
	 *  below it, and the face past the decks as if under every deck), the map's under it or under an anvil. The top is
	 *  the decks' own, as near as the CPU has it: continuous across a band's edge, with the zones' domes, the ovals, the
	 *  towers and the anvils' reach. */
	float GiantSunShadowAt(const FVector& WorldPos, double AltitudeKm) const;
	/** The seed a giant's face lays its bands' widths, tints and depths out by (its GiantSeed). */
	float GiantFaceSeed() const;
	/** How far out round the camera a giant's deck map reaches, km (where the layer's rays may run: further the higher). */
	float GiantDeckReachKm(double AltitudeKm) const;
	/** How far among a giant's decks a camera that high is: 0 well over their tops, 1 from a little over them down. */
	float GiantDeckInside(double AltitudeKm) const;
	/** How far the cloud layer marches a view ray inside a giant's decks from a camera that high, km (its
	 *  TracingMaxDistance): among them 400, so the near decks are finely stepped; over them out to where the decks thin
	 *  out to the face, so they end in that fade rather than along the line where the march stops. */
	float GiantDeckTraceKm(double AltitudeKm) const;
	/** Keep the cloud shell drawn beyond this many km from the camera while the ray-marched layer covers the near disc,
	 *  coming in over FadeKm short of it. */
	void SetLayerReachKm(float ReachKm, float FadeKm = 600.f);
	/** A world's clouds in depth with a density of our own, laid out as its cloud shell lays them out (WorldClouds.ush,
	 *  slonk.Clouds.Ours): the volumetric cloud layer's material over a world with weather and no face, or null where
	 *  the engine's cloud material is to be drawn. */
	UMaterialInterface* GetWorldCloudsMaterial() const;
	/** Logs the clouds' column puff's quantiles from the organisation map, held there by slonk.Clouds.OrgDebug 3, as
	 *  CloudOrg.ush's SLONK_PUFF_Q, and its channels' spreads (slonk.Clouds.OrgDump); false where it has no map drawn. */
	bool DumpCloudOrgQuantiles();
	/** The clouds in depth over the middle of their maps as the layer's material has them (its parameters, the maps' texels
	 *  there, the heaps' and the deck's tops and the extinction up the column): weather column. */
	FString DescribeCloudColumn();
	/** A deck world's deck in layers as the clouds in depth draw it (slonk.Clouds.DeckLayers, WorldClouds.ush's
	 *  SlonkDeckLayers): how far they are on (its style's deck from 0.8 to 1), its top's fall toward the poles (of its
	 *  depth) and its polar collar (both a Venus's, where one cell reaches its poles). */
	FLinearColor CloudDeckLayers() const;
	/** A deck world's deep air under its deck (SlonkFog::FDeckAir: its optical depth, rgb, a Venus's some 15 at 550 nm and
	 *  a hazy moon's 2, times slonk.Deck.AirTau; its scale height, its deck's base): none on any other world. Lit by the
	 *  deck's diffuse light alone, it glows under the deck, and the ground comes out of it only some kilometres up. */
	void GetDeckAir(SlonkFog::FDeckAir& Out) const;
	/** The optical depth of a deck world's clouds in depth over WorldPos, up through its layers and its haze as they are
	 *  drawn (at their churn's mean); 0 where its deck is not in layers. Deep in it the sun's own light is gone. */
	float DeckOpticalDepthAbove(const FVector& WorldPos) const;
	/** The optical depth of a deck world's clouds in depth between its base and WorldPos, straight down, as they are
	 *  drawn: 0 under the base; negative where its deck is not in layers, has a gap, or lies under the camera whole (over
	 *  its top), where none of the deep air is seen through it this way. How much of the ground and the deep air
	 *  under the deck a view from inside it still sees (UPlanetFogComponent, Fog.ush's SlonkDeckHaze). */
	float DeckOpticalDepthBelow(const FVector& WorldPos) const;
	/** Inside a deck world's whole deck, how far any view ray from WorldPos runs in it before nothing past shows
	 *  (SlonkWeather::DeckSightKm, slonk.Clouds.DeckSightDepth optical depths): the clouds need be traced no further.
	 *  Under its base too, where every ray comes into it at the base. 0 over where its column thins out, in a gap, on any
	 *  other world, or with slonk.Clouds.DeckSight 0. OutInside: how much to bring the trace's limits in by (1 to 45 km
	 *  of sight, none from 60, toward the deck's top, where its haze reaches far). OutSamples: how many samples a ray
	 *  of that length needs for each to be no more than 0.8 optical depths of the thinnest of it. */
	float DeckSightKm(const FVector& WorldPos, float* OutInside = nullptr, float* OutSamples = nullptr) const;
	/** The sun's light function over this world's clouds in depth (M_LF_CloudShadow): the sun's share past them at each
	 *  lit point, their optical depth toward the sun marched in slonk.Clouds.GroundShadowSamples samples, times
	 *  OpticalDepthScale, Strength (0..1) of it; its parameters the layer's as they are this frame. For where the
	 *  renderer's cloud shadow map does not reach, from high up. Null where there is none (no clouds in depth, Strength 0,
	 *  the material missing). */
	UMaterialInterface* GetCloudShadowLF(float Strength, float OpticalDepthScale);
	/** How far a world's own clouds in depth have come in over its sky as the weather map fades in (0 where it has none):
	 *  the cover over a place then the shell's, which they follow (CloudShadeAt, SkyOver). */
	float WorldCloudsIn() const;
	/** The cover's cascade as the shell, the clouds in depth and the CPU's readers take it (slonk.Clouds.Cover and its
	 *  CVars; its bias set for this world so it keeps the shell's own mean cover). */
	SlonkWeather::FCoverCascade CoverCascade() const;
	/** The air and haze over its cloud tops that colour its terminator (Terminator.ush; slonk.Clouds.Terminator): by its
	 *  kind, its clouds' top and depth, its air's scale height and its deck; off on a giant, an airless or cloudless world. */
	SlonkWeather::FTerminatorAir GetTerminatorAir() const;
	/** The wind's speed at the clouds (0..1, the flow map's) where the weather map was carried from (Was), as the shell
	 *  reads it: the cover's cascade's detail narrows in a strong wind. */
	float WindSpeedAt(const FVector& WasDir) const;
	/** Whether this world's clouds will be drawn in depth with our own density (its weather's maps in, its materials
	 *  there): from halfway through the map's fade-in, GetWorldCloudsMaterial; before, the engine's layer thins out. */
	bool HasWorldClouds() const;
	/** Where those clouds lie over the ground, km: from the style's cloud base to the storms' tops and the cirrus over
	 *  the style's own clouds (CloudBaseKm, CloudThicknessKm). */
	void WorldCloudSpanKm(float& OutBottomKm, float& OutTopKm) const;
	/** How much of the clouds' shadow falls on the air for an eye this high: all of it under them, none of it over the tops
	 *  of the style's clouds. The renderer's map of it reaches 150 km round the eye, and its last texels go on for ever past
	 *  its edge: from up there hundreds of km of air are in view, and a cloud on the edge laid a dark wedge up the sky. */
	float CloudShadeOnAir(double AltitudeKm) const;
	/** How far out round the camera they are drawn, km: most of the way to where the layer's top meets the horizon (the
	 *  shell beyond), all the way from close over them. */
	float WorldCloudReachKm(double AltitudeKm) const;
	/** How far among those clouds a camera that high is: 0 well over their tops, 1 from a little over them down. */
	float WorldCloudInside(double AltitudeKm) const;
	/** How far the cloud layer marches a view ray inside those clouds from a camera that high, km (its
	 *  TracingMaxDistance), as a giant's decks have it (GiantDeckTraceKm): under them 300, in among them a share of the way
	 *  to the horizon of its lowered layer's bottom (slonk.Clouds.Among), over them out to where they thin out to the shell. */
	float WorldCloudTraceKm(double AltitudeKm) const;
	/** How far a camera that high is in among a world's heaps and sheets, eased in over the km under their base: 1 from there to
	 *  halfway up the heaps and 0 from their tops, or, given OverKm, 1 to the layer's top and 0 that far over it. 0 in a deck
	 *  that is not seen through (SeenThroughWorldClouds). */
	float WorldCloudsAmong(double AltitudeKm, float OverKm = 0.f) const;
	/** How far under those clouds' base the renderer's layer is to begin for a camera that high, km: WorldCloudsLetDownKm in
	 *  among them, 0 elsewhere (bDropped: as it is now, for a ship holding the height it changes at). */
	float WorldCloudsDropKm(double AltitudeKm, bool bDropped) const;
	/** How far that is: to the sea from an Earth's low clouds, 5 km from a Mars's high ones, to the
	 *  ground from a hazy moon's haze. */
	float WorldCloudsLetDownKm() const;
	/** Whether a camera in among those clouds sees far through them: any but a Venus's whole deck. */
	bool SeenThroughWorldClouds() const;
	/** Over what distances from a camera that high the cloud shell comes in while those clouds are drawn
	 *  (SetLayerReachKm): from where they start to thin out toward the horizon to where they are gone, km. */
	void WorldCloudShellBandKm(double AltitudeKm, float& OutFromKm, float& OutToKm) const;

	/** Whether this world has settlements (lit at night, built by day). */
	bool HasCities() const;
	/** How much grows on the ground, 0..1 (TerrainScatter.h): grass, bushes and forest on an Earth-like or ocean
	 *  world, a little scrub on a desert, nothing on the dead ones. */
	float GroundLife() const;
	/** The radiance of a cloud in full sun here, as the scene's light has it: what glows by itself is measured against (the auroras, the
	 *  plumes, the steam by night). */
	float GetSunlitRadiance() const { return AuroraSunlit; }
	/** The same for a world of a kind, with air or without: nothing grows without it. */
	static float GroundLifeOf(EPlanetArchetype Kind, bool bAtmosphere);
	/** The night-side lights set from outside (a colony founded, a world struck): the style is kept from here on. A
	 *  native people whose lights are put out is gone. */
	void SetNightLights(float Intensity);
	/** Who lives here (Civilization.h), rolled with the style; on a world with no people of its own that has been lit
	 *  from outside, the Federation's colonists. */
	const FCivilization& GetPeople() const;
	/** A native people of its own (not the Federation's colonists), lit or not. */
	bool HasNatives() const { return Civ.bInhabited; }
	/** A people lived here and are gone, their cities burned to glass, and nobody has settled it since. */
	bool IsGlassed() const { return Civ.bGlassed && !IsInhabited(); }
	/** Someone lives here: a native people, whatever their lights, or whoever lights its night side. */
	bool IsInhabited() const { return Civ.bInhabited || Style.NightLightIntensity > 0.001f; }
	/** Whether the world of that display name has anyone living on it now (IsInhabited), for a chart made before it
	 *  had a people of its own: nothing of ours goes in their sky. False if there is no such world. */
	static bool IsNamedWorldInhabited(UWorld* World, const FString& Name);
	/** Who lives here from now on (the `ship people` command): their lights, their colours, their towns rebuilt. */
	void SetPeople(const FCivilization& People);
	/** Reach (km) within which towns are built around the view; 0 switches the buildings off. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet|Cities") float CityReachKm = 30.f;

	/** Display name: PlanetName if set, else the actor label. */
	UFUNCTION(BlueprintPure, Category = "Planet")
	FString GetDisplayName() const;

	/** Optional star to light the atmosphere from. If unset, the nearest actor tagged "Star" is used, else the directional light. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet")
	TObjectPtr<AActor> Star;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet|Materials") TSoftObjectPtr<UMaterialInterface> SurfaceMaterial;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet|Materials") TSoftObjectPtr<UMaterialInterface> CloudMaterial;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet|Materials") TSoftObjectPtr<UMaterialInterface> BuildingMaterial;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet|Materials") TSoftObjectPtr<UMaterialInterface> AtmosphereMaterial;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet|Materials") TSoftObjectPtr<UMaterialInterface> RingMaterial;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet|Materials") TSoftObjectPtr<UMaterialInterface> AuroraMaterial;
	/** The auroras seen from inside the top of their layer (M_PlanetAuroraSky): from the ground, or among them. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet|Materials") TSoftObjectPtr<UMaterialInterface> AuroraSkyMaterial;
	/** A giant's face (M_GiantFace, Giant.ush): its zones, belts, jets and storms on the deck, in place of SurfaceMaterial. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet|Materials") TSoftObjectPtr<UMaterialInterface> GiantFaceMaterial;
	/** A giant's decks inside (M_GiantDecks, GiantDecks.ush): the volumetric cloud layer's material while the giant wears its
	 *  face, and the two the deck map round the camera is drawn with (M_GiantDeckMap, M_GiantFlashMap). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet|Materials") TSoftObjectPtr<UMaterialInterface> GiantDecksMaterial;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet|Materials") TSoftObjectPtr<UMaterialInterface> GiantDeckMapMaterial;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet|Materials") TSoftObjectPtr<UMaterialInterface> GiantFlashMapMaterial;
	/** A world's clouds in depth (M_WorldClouds, WorldClouds.ush): the volumetric cloud layer's material over a world
	 *  with weather and no face, and the one the cloud map round the camera is drawn with (M_WorldCloudMap). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet|Materials") TSoftObjectPtr<UMaterialInterface> WorldCloudsMaterial;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet|Materials") TSoftObjectPtr<UMaterialInterface> WorldCloudMapMaterial;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet|Materials") TSoftObjectPtr<UMaterialInterface> WorldFlashMapMaterial;
	/** The clouds' organisation round the camera (M_WorldOrgMap: CloudOrg.ush), drawn with the cloud map. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet|Materials") TSoftObjectPtr<UMaterialInterface> WorldOrgMapMaterial;

	UFUNCTION(BlueprintPure, Category = "Planet")
	double GetRadiusCm() const;
	/** Its scattering air as the engine's atmosphere draws it, km: the Rayleigh scale height and the layer's depth (the
	 *  style's, or for a planet placed by hand from the depth of its far glow, which is much thicker). */
	void GetScatteringAirKm(float& OutScaleKm, float& OutDepthKm) const;

	/** Mean density by archetype, g/cc (1.3 for a gas giant, 5.5 for a rocky world). */
	UFUNCTION(BlueprintPure, Category = "Planet")
	float GetMeanDensityGcc() const;

	/** Surface gravity from the radius and the mean density, cm/s^2 (Earth is 981). */
	UFUNCTION(BlueprintPure, Category = "Planet")
	double GetSurfaceGravityCmS2() const;

	// ---- Level of detail ----

	/** Use the quadtree terrain on worlds with relief (off: the old displaced spheres and clipmap patches). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet|LOD")
	bool bUseTerrainChunks = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet|Materials") TSoftObjectPtr<UMaterialInterface> TerrainMaterial;

	UFUNCTION(BlueprintPure, Category = "Planet")
	bool HasTerrain() const { return bTerrainActive; }

	/** The frame (GFrameCounter) its terrain was last updated for the player's view, and the first of the unbroken run of
	 *  frames it has been since: whether its ground's counts (UPlanetTerrainComponent::GetDetailDebt) are the view's as it is
	 *  now (a capture's waitterrain). 0 before any. */
	uint64 GetPlayerViewFrame() const { return PlayerViewFrame; }
	uint64 GetPlayerViewSince() const { return PlayerViewSince; }

	/** Distance from the centre to the ground (land or sea surface) under a world position, cm. The body radius without terrain. */
	UFUNCTION(BlueprintPure, Category = "Planet")
	double GetSurfaceRadiusCm(const FVector& WorldPos) const;

	/** The height field parameters this planet's terrain is built from. */
	FPlanetTerrainParams MakeTerrainParams() const;
	/** What its lakes and rivers carry (LandLiquids.h), or null where that is not worked out (far off, or no water on it). */
	const TSharedPtr<const FLandLiquids, ESPMode::ThreadSafe>& GetLiquids() const { return Liquids; }
	/** How far out a world is solid whatever ground is drawn on it (CollisionSphere), cm. */
	static double SolidRadiusCm(const FPlanetTerrainParams& P);
	/** The same of a world of a kind in no level, for the checks: its look rolled for a place so many times ten thousand kilometres
	 *  along x, as spawnplanet's seeds are. MoonKind an EMoonKind, or none to roll it. */
	static FPlanetTerrainParams ParamsForCheck(EPlanetArchetype Kind, double InRadiusKm, int32 Seed, int32 MoonKind = INDEX_NONE, bool bHazy = false);

	/** Switch to the dense mesh when the camera is closer than this many radii from the centre. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet|LOD")
	float DetailMeshRadii = 10.f;

	/** Steps per cube face of the dense sphere (triangles = 12 * steps^2). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet|LOD", meta = (ClampMin = "8", ClampMax = "200"))
	int32 DetailSphereSteps = 200;

	/**
	 * Close-range terrain: nested square grid patches (a clipmap) under the camera, each level four times the
	 * extent of the one inside it, so the vertex displacement is sampled finely where the player looks. The
	 * dense sphere keeps drawing underneath, lowered beneath the outermost patch so it never pokes through.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet|LOD", meta = (ClampMin = "0", ClampMax = "4"))
	int32 PatchLevels = 3;

	/** Grid cells per side of each patch level. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet|LOD", meta = (ClampMin = "16", ClampMax = "400"))
	int32 PatchGridSteps = 160;

	/** Patches are active below this altitude (in radii). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet|LOD")
	float PatchMaxAltitudeRadii = 0.6f;

	/** Half-extent of the innermost patch as a multiple of the altitude (gnomonic units; 1 ~ 45 degrees). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet|LOD")
	float PatchExtentPerAltitude = 2.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet|LOD")
	float PatchMinHalfExtent = 0.003f;

	UFUNCTION(BlueprintPure, Category = "Planet")
	bool AreTerrainPatchesActive() const { return bPatchesActive; }

	// ---- Ring particles ----

	/** Individual ring rocks materialise in cells around the camera when it is this close (radii) to the ring plane. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet|Rings")
	float RingParticleMaxPlaneDistanceRadii = 0.25f;

	/** Edge of one ring particle cell (cm), in the middle of the three tiers of rocks (the near tier's cells are a tenth
	 *  of it, the far tier's ten times it: see UpdateRingParticles). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet|Rings")
	double RingParticleCellCm = 1.5e7;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet|Rings", meta = (ClampMin = "1", ClampMax = "8"))
	int32 RingParticleCellRange = 6;

	/** How fast the ring rocks orbit, as a multiple of the planet's spin (1 = they turn with the planet, 0 = fixed). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet|Rings")
	float RingOrbitRateScale = 1.f;

	/** Candidate rocks per cell; each is kept with the ring's local density as probability. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet|Rings", meta = (ClampMin = "0", ClampMax = "300"))
	int32 RingParticlesPerCell = 260;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet|Rings")
	float RingParticleMinRadiusCm = 10000.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet|Rings")
	float RingParticleMaxRadiusCm = 400000.f;

	/** Half-thickness of the particle sheet as a fraction of the planet radius. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet|Rings")
	float RingThicknessFraction = 0.0012f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet|Materials") TSoftObjectPtr<UMaterialInterface> RingRockMaterial;

	UFUNCTION(BlueprintPure, Category = "Planet")
	bool AreRingParticlesActive() const { return bRingParticlesActive; }

	/** Ring density (0..1) at fraction x across the ring's width; the same table the materials sample. */
	float RingDensityAt(float X) const;

	/** True while the world's Sky Atmosphere is parked on this planet (the shell atmosphere is hidden). */
	UFUNCTION(BlueprintCallable, Category = "Planet")
	void SetUsingSkyAtmosphere(bool bEnabled);
	/** How much of the cloud shell shows, 0..1: the game mode fades it out as the volumetric layer fades in. */
	void SetCloudShellFade(float Fade);
	/** 1 while this world is seen through another world's sky: its materials then add the sky's own in-scatter in
	 *  place of the renderer's aerial perspective, which stops 96 km out and left a moon a dark cut-out in the blue. */
	void SetSkyBehind(float K);

	UFUNCTION(BlueprintPure, Category = "Planet")
	bool IsUsingSkyAtmosphere() const { return bUsingSkyAtmosphere; }

	/** The world's weather map once generated, the latest made (equirectangular over the cloud shell's frame: R masses,
	 *  G cells, B type, A storm). Where its weather moves it is made again every so often for the time then. */
	UTexture2D* GetWeatherMap() const { return WeatherMap; }
	/** Its flow map, made with it (RG the way the wind blows at the clouds, B its speed, A the cirrus). */
	UTexture2D* GetWeatherFlowMap() const { return WeatherFlowMap; }
	/** The drift the materials carry the weather map on by between its makings (SlonkWeather::DriftImage), and how far
	 *  they carry it now: the radians a wind of 1 has gone since the map was made (its circulation's WindRate times the
	 *  game seconds since). 0 where the weather does not move. */
	UTexture2D* GetWeatherDriftMap() const { return WeatherDriftMap; }
	/** The share of the shown map the ground holds in place (null before the first map): laid back over its ground as
	 *  the map is carried on. */
	UTexture2D* GetWeatherGroundMap() const { return WeatherGround; }
	float GetWeatherAdvect() const;
	/** Whether the world's weather map moves: it has one asked for, and its circulation has winds to carry it. */
	bool IsWeatherMoving() const;
	/** 0..1: how far the weather map has faded in over the shell's own noise. */
	float GetWeatherStrength() const { return WeatherStrength; }
	/** How the world's air goes round (SlonkWeather::Circulate), from its spin, size and air as they stand now: the
	 *  weather map lays its clouds out by it, and a giant's painted bands take their number from its jets. */
	FPlanetCirculation GetCirculation() const;
	/** Drops the weather map so it is made again on the next look at the player's distance (debug: ship weather remake,
	 *  after slonk.Weather.Circulation is changed). */
	void RemakeWeather();
	/** The storms on the world's weather map as it is shown now (none before it is asked for), their middles in the
	 *  frame the weather is laid out in (GetWeatherFrame: the ground's). */
	TArray<FWeatherStorm> GetWeatherStorms() const;
	/** The frame the weather is laid out in, the ground's: the cloud shell's turned back by the turn the map was made
	 *  for (where the shell drifts on after, the map's weather drifts with it). */
	FTransform GetWeatherFrame() const;
	/** Shows a debug view of the world's weather over it in place of its clouds (ship weather show <layer>): the map's
	 *  layers, the wind, the circulation, the ground the weather was shaped by (SlonkWeather::DebugImage). Made off the
	 *  game thread from the map's spec; Off puts the clouds back. False if the world has no weather map yet. */
	bool SetWeatherView(EWeatherView View);
	EWeatherView GetWeatherView() const { return WeatherView; }
	/** Debug (ship weather storms <kind>): the world's storms of that kind from now on, as 1 + EStormKind (0 its roll),
	 *  rolled again and its map made again, whether or not its look is still resolved from its archetype. */
	void SetStormsForDebug(uint8 Forced);
	/** The cloud shell's frame (the body's spin plus the shell's own drift): what the weather map is laid over. */
	FTransform GetCloudFrame() const;
	/** How much of the sun's light the cloud layer keeps from all the ground about a place, 0 under a clear or a
	 *  broken sky to 1 under a deck (SlonkWeather::DeckShade): by the layer's cover (SlonkWeather::CoverOf, from the
	 *  world's weather map once it has one, its style's even sky till then) where the sun's light crosses the middle
	 *  of the layer on its way down to the place. OutCover, if asked for, is that cover itself. 0 on a world without
	 *  clouds. For what lights itself and so takes no cloud's shadow from the engine: the animals' dust and spray. */
	float CloudShadeAt(const FVector& WorldPos, const FVector& ToSunWorld, float* OutCover = nullptr) const;
	/** The clouds' organisation's regimes over a place (a direction from the planet's middle) as the weather's maps have
	 *  them now, before the view's fades (SlonkWeather::OrgRegimes: X closed cells, Y open cells, Z streets, 0..1 each;
	 *  read as the cloud map and the organisation's map read the weather's: CloudOrg.ush). Zero with no map shown, or on a
	 *  world without clouds in depth. */
	FVector OrgRegimesAt(const FVector& DirWorld) const;
	/** The sky straight over a place as the world's weather map has it there, carried on as the layer carries it (its
	 *  cover as CloudShadeAt reads it, the map's masses, cells, cloud type and storm): what falls there is worked out from
	 *  it (Precipitation.h). The style's even sky before the map is made; a clear one on a world without clouds. */
	SlonkPrecip::FSkyOver SkyOver(const FVector& WorldPos) const;
	/** The wind at the clouds over a place, cm/s: SlonkWeather::WindAt there (its storms' swirl too), at the circulation's
	 *  speed. In the frame the weather is laid out in (GetWeatherFrame), and in the world's axes. Zero before the map
	 *  is asked for, or where the weather holds still. */
	FVector CloudWindAt(const FVector& WorldPos, FVector* OutWorldCmS = nullptr) const;
	/** The game clock's seconds the weather is at (the world's own time without a clock). */
	double GetWeatherNow() const { return WeatherNow(); }

	UFUNCTION(BlueprintPure, Category = "Planet")
	bool IsDetailMeshActive() const { return bDetailActive; }

	/** Hook for PCG "Spawn Actor" post-spawn functions: re-applies everything after property overrides were copied in. */
	UFUNCTION(BlueprintCallable, CallInEditor, Category = "Planet")
	void PCGPostSpawn();

	/** Re-apply radius, style and material parameters now. */
	UFUNCTION(BlueprintCallable, CallInEditor, Category = "Planet")
	void ApplyAppearance();

	/** Direction from this planet toward the star that lights it (unit vector). */
	UFUNCTION(BlueprintPure, Category = "Planet")
	FVector GetStarDirection() const;

	static const FName StarTag;
	/** A place the player is about to be: a wormhole's far mouth while the ship goes through (through it the ship is near
	 *  there already). A world beyond the horizon within AwaitedRadii of it makes its land, its weather and its ground
	 *  for a view from there, out of sight, so they are there when the world shifts round it. Null: nothing awaited. */
	static void SetAwaitedView(const AActor* At) { AwaitedView = At; }
	static const AActor* GetAwaitedView() { return AwaitedView.Get(); }
	/** Whether this world makes its ground for the awaited view: beyond the horizon, and within AwaitedRadii of it. */
	bool MakesAwaitedView() const { FVector At; return AwaitedViewFor(At); }
	/** Whether its auroras are drawn (where it is within the horizon): built, on and not turned off. */
	bool ShowsAurora() const;
	static constexpr double AwaitedRadii = 60.0;

private:
	void ResolveStyleFromArchetype();
	FVector GetSeedLocation();
	void ApplyMaterials();
	void UpdateStarDirection();
	EPlanetArchetype PickArchetype(FRandomStream& Rng) const;

	void UpdateLOD();
	void EnsureTerrain();
	void ApplyTerrainMaterialParams();
	void BuildDetailMesh();
	void BuildFarMeshes();
	void UpdateShellVisibility();
	void UpdatePatches(const FVector& ViewLoc);
	void EnsurePatchComponents();
	void BuildPatchLevel(int32 Level, double HalfExtent);
	void SetPatchesActive(bool bActive);
	void ApplyPatchRegions();
	void BuildRings();
	void BuildRingProfile();
	void UpdateRingParticles(const FVector& ViewLoc);
	void ClearRingParticles();
	void UpdateSunDirectionParams();
	TArray<UMaterialInstanceDynamic*> SurfaceMIDs() const;
	/** A giant drawn with its own face (GiantFaceMaterial, while slonk.Giant.Face is on), and the instance its far or
	 *  detail sphere wears: the face's, else the surface's. */
	bool UsesGiantFace() const;
	UMaterialInstanceDynamic* DeckMID(bool bDetail) const;
	/** The face's parameters that change as the world turns and the weather moves (each tick), and its instances put on the
	 *  deck or taken off it as slonk.Giant.Face has it. */
	void UpdateGiantFace();
	/** A giant's face's instances and its decks' (those made), which take the same parameters. */
	TArray<UMaterialInstanceDynamic*> GiantMIDs() const;
	/** Whether the decks are drawn now (the face worn, the decks' materials there, slonk.Giant.Decks on). */
	bool UsesGiantDecks() const;
	/** The deck map round the camera drawn again, and the decks' own parameters set, while the layer is drawn over this
	 *  world (each frame, after the camera has moved). */
	void UpdateGiantDecks();

	UPROPERTY() TArray<TObjectPtr<UDynamicMeshComponent>> Patches;
	UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> PatchMIDs;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> RingMID;
	UPROPERTY() TObjectPtr<UTexture2D> RingProfileTexture;
	/** Tilted with the body; turns at RingOrbitRateScale times the body's spin so the rocks visibly orbit. */
	UPROPERTY() TObjectPtr<USceneComponent> RingFrame;
	/** The ring rocks: GPU-only instances (UPlanetInstancesComponent, as the terrain's rocks and plants), one set a
	 *  rock shape per tier (RingTiers x SlonkRocks::NumVariants, tier-major), each tier a field of cells round the camera
	 *  moved as a whole; and the primitive every frame's write of them goes through (a giant has no terrain to carry it). */
	UPROPERTY() TArray<TObjectPtr<UPlanetInstancesComponent>> RingRocks;
	UPROPERTY() TObjectPtr<UPlanetInstancesComponent> RingCarrier;
	static constexpr int32 RingTiers = 3;
	/** Each tier's centre cell as last built (max when not built). */
	FIntVector RingTierCell[RingTiers];
	int32 RingTierRocks[RingTiers] = { 0, 0, 0 };
	/** The camera in the ring frame at the last update (cm), and whether there was one: how fast it crosses the cells. */
	FVector RingLastLocal = FVector::ZeroVector;
	bool bRingLastLocal = false;
	float SpinAccumDeg = 0.f;
	/**
	 * The spin is held while the player is near the surface, if asked (slonk.Planet.HoldSpin 1, within
	 * slonk.Planet.HoldSpinAltitudeKm of sea level): everything on a world turns with it, and every terrain chunk,
	 * building, rock and plant on it moves each frame (the rocks and plants rewritten on the GPU, a few milliseconds a
	 * frame in all). Held, none moves. The clock is held at x1 there anyway, where the sun moves a third of a degree a
	 * minute; the time of day the world lost is not made up afterwards (the sky would jump), so its day runs that much
	 * behind the clock.
	 */
	bool bSpinHeld = false;
	bool ShouldHoldSpin() const;
	TArray<float> RingProfile;
	TArray<float> RingTint;
	float RingProfileSeed = -1.f;
	float RingProfileDetail = -1.f;
	bool bRingParticlesActive = false;
	bool bPatchesActive = false;
	bool bRingsBuilt = false;
	float RingsBuiltInner = 0.f;
	float RingsBuiltOuter = 0.f;
	FVector PatchCenter = FVector::ZAxisVector;
	FVector PatchEast = FVector::XAxisVector;
	FVector PatchNorth = FVector::YAxisVector;
	double PatchHalfExtent0 = 0.0;
	TArray<double> PatchHalfExtents;

	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> SurfaceMID;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> DetailSurfaceMID;
	bool bUsingSkyAtmosphere = false;
	float CloudShellFade = 1.f;
	float LayerReachKm = 1.0e9f;
	float LayerFadeKm = 600.f;
	/** How much the shell's opacity is scaled by (up to 1 / 0.85 as a world's own clouds in depth take over). */
	float CloudShellOpScale = 1.f;
	bool bTerrainActive = false;
	uint64 PlayerViewFrame = 0;
	uint64 PlayerViewSince = 0;
	float SkyBehind = 0.f;
	/** Whether the seas carry life (SlonkFauna::SeaLifeOf, set with the terrain material's parameters): a ship hovering
	 *  low stirs only a living sea's plankton. */
	bool bLivingSea = false;
	/** The style's land colours as the archetype and the genome left them, before the flora's pigment went over them
	 *  (ResolveStyleFromArchetype): a flora rolled again starts from them (SetFloraForDebug). */
	FLinearColor LandBeforeFlora = FLinearColor(0.30f, 0.36f, 0.18f);
	FLinearColor Land2BeforeFlora = FLinearColor(0.55f, 0.45f, 0.28f);
	/** Whether they have been taken yet: a world whose style was set by hand has resolved none. */
	bool bLandBeforeFloraSet = false;
	/** slonk.Fauna.Enable as the terrain material's sea life was last set by: switched, the seas are set again. */
	bool bFaunaOnApplied = true;
	/** The ship's stir last given the terrain material (ShipStir), so it is sent only as it changes, and when a craft
	 *  last gave it: a wake nobody keeps up (the craft gone, or another world under it) is cleared. */
	float ShipStirApplied = 0.f;
	double ShipWakeAt = -1.0;
	FPlanetTerrainParams TerrainParams;
	bool bDetailActive = false;
	bool bBeyondHorizon = false;
	bool bDetailBuilt = false;
	bool bFarBuilt = false;
	float LODTimer = 0.f;
	float CloudYawDeg = 0.f;
	/** The ground's cloud shadows' yaw: the shell's, except while its weather map moves and the shell holds still, when
	 *  they go on round at its pace. */
	float ShadowYawDeg = 0.f;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> CloudMID;
	UPROPERTY() TObjectPtr<UTexture2D> WeatherMap;
	UPROPERTY() TObjectPtr<UTexture2D> WeatherFlowMap;
	UPROPERTY() TObjectPtr<UTexture2D> WeatherDebugMap;
	/** The map before the one shown, which the shell fades from as a new one comes in, and its flow map. */
	UPROPERTY() TObjectPtr<UTexture2D> WeatherMapPrev;
	UPROPERTY() TObjectPtr<UTexture2D> WeatherFlowPrev;
	UPROPERTY() TObjectPtr<UTexture2D> WeatherDriftMap;
	/** The share of the map the ground holds in place (SlonkWeather::Generate's OutGround), not carried with the rest: the
	 *  shown map's and the one before's, which the shell fades from (two textures turn about), and its pixels. */
	UPROPERTY() TObjectPtr<UTexture2D> WeatherGround;
	UPROPERTY() TObjectPtr<UTexture2D> WeatherGroundPrev;
	TSharedPtr<const FWeatherImage, ESPMode::ThreadSafe> WeatherGroundImage;
	/** Textures of the maps' size that no map shows now, which the next maps are written into. */
	UPROPERTY() TArray<TObjectPtr<UTexture2D>> WeatherSpare;
	/** One instanced mesh per building shape (block, tower, house). */
	UPROPERTY() TArray<TObjectPtr<UHierarchicalInstancedStaticMeshComponent>> BuildingSets;
	/** The few hundred buildings around the view carry collision; the planet turns every tick and a body per
	 *  instance across the whole town set cost 300 ms a frame in the physics scene. A set per shape, each with its
	 *  own hulls (none for a fire, whose entry is null). */
	UPROPERTY() TArray<TObjectPtr<UHierarchicalInstancedStaticMeshComponent>> BuildingsNear;
	TArray<FTownBuilding> CityInstances[(int32)EBuildingKind::Count];
	/** The towns on open ground that are built, by their numbers with how strong each is, as the ground's material reads them
	 *  (Shaders/Streets.ush's SlonkTownBuilt): it paves the streets of those, and of no others near the view. */
	UPROPERTY(Transient) TObjectPtr<UTexture2D> TownsMap;
	void ShowTowns(TConstArrayView<TPair<uint32, float>> Paved);
	/** How far off every town there is has been built, wherever the view has moved to since they were laid out (UpdateCities). */
	float TownsNearCm() const { return CityReachKm * 100000.f * (5.f / 6.f) * 0.95f; }
	FVector CityNearCentre = FVector(1.0e30, 0.0, 0.0);
	void UpdateNearCollision(const FVector& ViewLocal, bool bForce);
public:
	/** A craft hovering within ShipStirAltitudeCm above a living sea's level stirs it (ShipStirOf): the terrain material
	 *  spreads a wake round the point on the sea under it (ShipGroundPos), the stronger the lower it hovers, on the
	 *  water alone. The player's craft calls it every frame once it has moved (its own tick, after the worlds'); null
	 *  clears the wake. */
	void UpdateShipWake(const APawn* Pawn);
	/** How hard a craft stirs the sea under it, 0 to 1, from its place relative to the world's centre (cm): 1 at the
	 *  sea-level sphere of SeaRadiusCm, falling to 0 at ShipStirAltitudeCm above it. Measured over the sea, not over
	 *  the ground under the craft, so a craft over a cliff top or high ground stirs no sea far below it; and a craft
	 *  set down (bLanded) has no downwash and stirs nothing. */
	static float ShipStirOf(const FVector& FromCentreCm, double SeaRadiusCm, bool bLanded);
	/** Give the buildings and the rocks around a world position their collision now (they normally carry it only
	 *  near the view, or round someone on the ground): for a trace at a transporter's destination far below the ship. */
	void PrepareGroundCollisionAt(const FVector& WorldPos, float Seconds = 10.f);
private:
	FVector CityPinLocal = FVector::ZeroVector;
	double CityPinUntil = -1.0;
	bool bCityPinApplied = false;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> BuildingMID;
	/** A build of the towns round a point: their buildings, in planet-local cm, and the point on the ground under the
	 *  view it was made round (the building components are placed there, see CityOriginLocal). */
	struct FCityBuild { TSet<uint32> Towns; TSet<uint32> Treed; TArray<TPair<uint32, float>> Paved; TArray<FTownBuilding> Instances[(int32)EBuildingKind::Count]; FVector Origin = FVector::ZeroVector; int32 TownCount = 0; int32 Generation = 0; };
	/**
	 * Where the building components sit, in planet-local cm: the ground under the view when the towns were last
	 * built. Their instances are kept relative to it, a few kilometres at most, rather than to the planet's centre
	 * 6e8 cm away, where a float resolves only to about 64 cm: turned with the world each frame, positions that far
	 * out shook the buildings and gave them false motion (smeared by the motion blur). CityInstances stay planet-local.
	 */
	FVector CityOriginLocal = FVector::ZeroVector;
	/** Places a building component at CityOriginLocal (its relative location is in the scaled root's units). */
	void PlaceAtCityOrigin(USceneComponent* C) const;
	/** An instance moved from planet-local cm to the building components' frame. */
	FTransform ToCityFrame(const FTransform& PlanetLocal) const { FTransform T = PlanetLocal; T.SetLocation(T.GetLocation() - CityOriginLocal); return T; }
	/** Counts the clearings of the towns (a new people, lights put out): a build started before one lands nowhere. */
	int32 CityGeneration = 0;
	/** The world's own people (nobody if not bInhabited). */
	FCivilization Civ;
	/** The building material's colours and lights for the people. */
	void ApplyBuildingParams();
	TSharedPtr<FCityBuild, ESPMode::ThreadSafe> CityPending;
	TFuture<void> CityFuture;
	TSet<uint32> CityActiveTowns;
	/** Those of them that have their trees. */
	TSet<uint32> CityTreedTowns;
	FVector CityCentreLocal = FVector(1.0e30, 0.0, 0.0);
	float CityTimer = 0.f;
	void UpdateCities(const FVector& ViewLoc, float DeltaTime);
	void ClearCities();
	/** A weather map being made on a pool thread: the spec it is made from (at the time it was asked for), and what
	 *  comes back (the map and its flow map with their mips, the ground if it was read for it). */
	struct FWeatherJob
	{
		FPlanetWeatherSpec Spec;
		TSharedPtr<FWeatherImage, ESPMode::ThreadSafe> Map;
		TSharedPtr<FWeatherImage, ESPMode::ThreadSafe> Flow;
		TSharedPtr<FWeatherImage, ESPMode::ThreadSafe> Ground;
	};
	TSharedPtr<FWeatherJob, ESPMode::ThreadSafe> WeatherJob;
	/** The map shown now: its pixels (for the cover over a place, CloudShadeAt) and the game time it was made for; the
	 *  time of the one before; how far the shell has faded from that one to this (0..1); real seconds since this came. */
	TSharedPtr<const FWeatherImage, ESPMode::ThreadSafe> WeatherImage;
	/** Its flow map's pixels (the wind: for the clouds' organisation, OrgRegimesAt). */
	TSharedPtr<const FWeatherImage, ESPMode::ThreadSafe> WeatherFlowImage;
	double WeatherMapTime = 0.0;
	double WeatherPrevTime = 0.0;
	float WeatherBlend = 1.f;
	float WeatherSinceMap = 0.f;
	/** The game clock's seconds (the world's own time without one). */
	double WeatherNow() const;
	void StartWeatherJob();
	/** The map a job made, shown: written into a spare texture, the one shown till now kept to fade from. */
	void AdoptWeatherMap(FWeatherJob& Job);
	/** The cloud shell's hold on the maps, and how far it carries them on and fades between them now. */
	void SetWeatherTextures();
	void UpdateWeatherMotion();
	EWeatherView WeatherView = EWeatherView::Off;
	/** Which view the debug task running draws, and for which of the world's maps (counted as they are asked for): a
	 *  view asked for meanwhile, or a map made again, draws again when it is done. */
	EWeatherView WeatherDebugTaskView = EWeatherView::Off;
	int32 WeatherMapGeneration = 0;
	int32 WeatherDebugTaskGeneration = -1;
	/** Lets go of the world's weather maps, every instance's hold on them (GetNoWeatherMap's texel bound in their place),
	 *  and the maps drawn from them. */
	void DropWeatherMaps();
	UTexture2D* GetNoWeatherMap();
	/** The world's hash, from its place, as its look is rolled from it. */
	uint32 StyleHash();
	TSharedPtr<TArray<FColor>, ESPMode::ThreadSafe> WeatherDebugPixels;
	TFuture<void> WeatherDebugFuture;
	TFuture<void> WeatherFuture;
	int32 WeatherW = 0;
	int32 WeatherH = 0;
	bool bWeatherRequested = false;
	float WeatherStrength = 0.f;
	/** The spec the weather map was last asked for with (its seed and circulation place its storms). */
	FPlanetWeatherSpec WeatherSpec;
	EStormKind StormKind = EStormKind::None;
	float StormAmount = 0.f;
	FLinearColor IonColor = FLinearColor(0.55f, 0.35f, 1.f);
	/** Rolls the world's storms from a stream of their own (so nothing else it rolls moves). */
	void RollStorms(EPlanetArchetype Type, uint32 Hash);
	void RequestWeatherMap(const FLinearColor& Seed);
	void PollWeatherMap(float DeltaTime);
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> AtmosphereMID;
	/** The auroras (Aurora.h): resolved with the appearance from the world's field, its star and its distance from it. */
	FAuroraSpec Aurora;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> AuroraMID;
	/** The auroras from inside (AuroraSkyMaterial): the mesh wears it while the camera is inside its sphere, which
	 *  M_PlanetAurora (drawn from outside, one-sided) would leave empty. */
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> AuroraSkyMID;
	/** A giant's face on its far and its detail spheres (GiantFaceMaterial), and whether the deck wears it now. */
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> GiantFaceMID;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> GiantFaceDetailMID;
	/** Whether the face's material was looked for and is not there (warned of once). */
	bool bGiantFaceMissing = false;
	/** What the instances read in place of a map while there is none (a giant wears its face before its map is made; the
	 *  maps are dropped far off): a texel of no storms and no ovals, the drift none. Holding a dropped map's textures, an
	 *  instance kept them from being freed. Made when first needed (GetNoWeatherMap). */
	UPROPERTY(Transient) TObjectPtr<UTexture2D> WeatherNoMap;
	bool bGiantFaceShown = false;
	/** A giant's decks inside: the layer's instance, the deck map's and the flash map's, and the maps they are drawn into. */
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> GiantDecksMID;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> GiantDeckMapMID;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> GiantFlashMapMID;
	UPROPERTY(Transient) TObjectPtr<class UTextureRenderTarget2D> GiantDeckMap;
	UPROPERTY(Transient) TObjectPtr<class UTextureRenderTarget2D> GiantFlashMap;
	/** The storms' lightning in a giant's decks drawn after the cloud renderer has rebuilt them (M_PP_GiantFlash,
	 *  slonk.Clouds.FlashPP, as the clouds in depth's): its instance, its unbound post-process, whether its material is
	 *  missing (the decks' own flashes kept then), and the frame it was last fed in (switched off when the decks are not
	 *  updated). */
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> GiantFlashPPMID;
	UPROPERTY(Transient) TObjectPtr<class UPostProcessComponent> GiantFlashPP;
	bool bGiantFlashPPMissing = false;
	uint64 GiantFlashPPFrame = 0;
	bool EnsureGiantFlashPP();
	/** The frame the deck map was last drawn on (it is drawn every slonk.Giant.DeckMapEvery frames). */
	uint64 GiantDeckMapFrame = 0;
	/** Where the deck map was last drawn about (the place under the camera, cloud frame): drawn again at once if the camera has moved far since. */
	FVector GiantDeckN0Drawn = FVector::ZeroVector;
	float GiantDeckWDrawn = 0.f;
	/** A world's clouds in depth: the layer's instance, the cloud map's, and the map it is drawn into; when and where it
	 *  was last drawn, as the deck map's; whether the materials were looked for and are not there (warned of once). */
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> WorldCloudsMID;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> WorldCloudMapMID;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> WorldFlashMapMID;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> WorldDetailMapMID;
	UPROPERTY(Transient) TObjectPtr<class UTextureRenderTarget2D> WorldCloudMap;
	UPROPERTY(Transient) TObjectPtr<class UTextureRenderTarget2D> WorldDetailMap;
	UPROPERTY(Transient) TObjectPtr<class UTextureRenderTarget2D> WorldFlashMap;
	/** The storms' lightning in the clouds in depth drawn after the cloud renderer has rebuilt them (M_PP_CloudFlash,
	 *  slonk.Clouds.FlashPP): its instance, its unbound post-process, whether its material is missing (the layer's own
	 *  flashes kept then), and the frame it was last fed in (switched off when the layer is not updated). */
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> WorldFlashPPMID;
	UPROPERTY(Transient) TObjectPtr<class UPostProcessComponent> WorldFlashPP;
	bool bWorldFlashPPMissing = false;
	uint64 WorldFlashPPFrame = 0;
	/** The sun's light function over the clouds in depth (GetCloudShadowLF): its instance, whether its material is
	 *  missing, the frame it was last asked for (the layer's parameters copied to it at the end of UpdateWorldClouds while
	 *  it is), and its own parameters (strength, samples, optical depth's scale; its floor), set again after each copy. */
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> CloudShadowLFMID;
	bool bCloudShadowLFMissing = false;
	uint64 CloudShadowLFFrame = 0;
	FLinearColor CloudShadowLFParams = FLinearColor::Black;
	float CloudShadowLFFloor = 0.3f;
	bool EnsureWorldFlashPP();
	/** The clouds' organisation's instance and map (none where its material is missing), and whether the map has been drawn
	 *  since it was made. */
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> WorldOrgMapMID;
	UPROPERTY(Transient) TObjectPtr<class UTextureRenderTarget2D> WorldOrgMap;
	bool bWorldOrgDrawn = false;
	/** The slonk.Clouds.OrgDebug the organisation map was last drawn in (slonk.Clouds.OrgDump reads the puff's quantiles
	 *  only from a map drawn in 3). */
	int32 WorldOrgDrawnDebug = 0;
	/** How far the style's cloud base was lifted over the land (the uplands' height), km: the clouds' organisation sizes its
	 *  cells from the base before it. */
	float CloudBaseLiftKm = 0.f;
	/** The cover's cascade's bias, worked out for this world from its weather map (CoverCascade), and what it was worked
	 *  out for. Mutable: worked out as the cascade is asked for. */
	mutable float CoverBiasNow = 0.535f;
	mutable bool bCoverBiasKnown = false;
	mutable TArray<float, TInlineAllocator<8>> CoverBiasKey;
	/** Whether the detail map was last drawn in slonk.Clouds.DetailDebug (one phase's raw detail). */
	bool bWorldDetailDrawnDebug = false;
	/** Whether the detail map the organisation map last copied (slonk.Clouds.OrgDebug 18) was drawn in DetailDebug. */
	bool bWorldOrgCopiedDetailDebug = false;
	uint64 WorldCloudMapFrame = 0;
	FVector WorldCloudN0Drawn = FVector::ZeroVector;
	float WorldCloudWDrawn = 0.f;
	/** The field's carrying when the maps were last drawn (the map's, and the detail's two phases'), the cloud map still to
	 *  be drawn after its detail map, the frame the flash map was drawn on, and whether it then held lightning. */
	FVector WorldCloudAdvDrawn = FVector::ZeroVector;
	/** The map's carrying (WeatherAdvect) when the cloud map was last drawn: the layer carries the maps on from there. */
	float WorldCloudMapAdv = 0.f;
	bool bWorldCloudMapPending = false;
	uint64 WorldFlashFrame = 0;
	bool bWorldFlashLit = false;
	/** A flash close by as the clouds in depth are lit by it, eased (EaseNearGlow): where (from the planet's centre), how
	 *  bright, how far its light reaches. */
	FVector NearGlowRel = FVector::ZeroVector;
	FLinearColor NearGlowEased = FLinearColor::Black;
	float NearGlowReachM = 0.f;
	void EaseNearGlow(float DeltaSeconds, FVector& OutRel, FLinearColor& OutGlow, float& OutReachM);
	bool bWorldCloudsMissing = false;
	/** Whether this world's clouds are drawn in depth with our own density (a world with weather and a flow map, not a
	 *  giant, its materials there, slonk.Clouds.Ours on). */
	bool UsesWorldClouds() const;
	/** The cloud map round the camera drawn (every few frames) and the layer's parameters set, the shell's copied over,
	 *  while the layer is drawn over this world. */
	void UpdateWorldClouds();
	bool bAuroraFromInside = false;
	/** The radiance of a sunlit cloud top under the scene's sun (ApplyMaterials), which the ovals' brightness is set by. */
	float AuroraSunlit = 7.f;
	/** Debug: a substorm kicked off at this game time, of this strength (KickSubstormForDebug); before any, -1. */
	double AuroraKickTime = -1.0;
	float AuroraKickStrength = 0.f;
	FWorldStorm SentStorm;
	float LightsLeft = 1.f;
	/** How many times as bright they are for being seen from far off (UpdateLights). */
	float LightsFar = 1.f;
	/** The glow of its people's lights on the ground, as the materials have it. */
	float GroundGlow() const { return Style.NightLightIntensity * LightsLeft * LightsFar; }
	/** The share of its towns' lamps that burn: none in a gone people's ruins. */
	float LampsLit() const { return GetPeople().bGlassed ? 0.f : LightsLeft; }
	void ShowLights();
	void UpdateLights();
	/** The folds' and the rays' phases, radians, carried on each frame in doubles (wrapped to a turn), and the debug
	 *  overrides of the star and the wind. */
	double AuroraPhase[7] = { 0.0, 1.1, 2.3, 3.1, 0.6, 1.7, 2.9 };
	bool bAuroraStarOverride = false;
	FStarActivity AuroraStarOverride;
	float AuroraOrbitOverride = 0.f;
	float AuroraWindScale = 1.f;
	/** The world's land as its water and ice have worn it (LandModel.h): made once on a pool thread when the player comes
	 *  near (UpdateLandModel), then in every terrain parameter made (MakeTerrainParams). */
	TSharedPtr<const FLandModel, ESPMode::ThreadSafe> LandModel;
	TSharedPtr<FLandModel, ESPMode::ThreadSafe> LandPending;
	/** Its land eroded finer than the model's cells (LandDetail.h), in tiles made as the chunks need them: one for the
	 *  land model it is made over, in every terrain parameter made while that is had. */
	mutable TSharedPtr<FLandDetailTiles, ESPMode::ThreadSafe> LandDetail;
	TSharedPtr<FLandTook, ESPMode::ThreadSafe> LandTook;
	/** The land the model was made for (the terrain's params without it): a model made for other land is let go of. */
	TFuture<void> LandFuture;
	FPlanetTerrainParams LandFor;
	bool bLandRequested = false;
	bool bLandHeldLogged = false;
	/** Starts the world's land model when the player is near, takes it up when it is done and the view is off the ground,
	 *  and lets it go of far off. */
	void UpdateLandModel();
	void DropLandModel();
	/** Reads a world's worn land from the disk where it is kept, if the player is near (before its first chunks). */
	void ReadLandFromDisk();
	/** What its lakes and rivers carry (LandLiquids.h), and so their colours: worked out on a pool thread for the land model it has, and
	 *  drawn by the ground's material from a texture of it. LiquidsOf: the model and the look they were asked for. */
	TSharedPtr<const FLandLiquids, ESPMode::ThreadSafe> Liquids;
	TFuture<TSharedPtr<const FLandLiquids, ESPMode::ThreadSafe>> LiquidsFuture;
	TSharedPtr<FWeatherImage, ESPMode::ThreadSafe> LiquidsImage;
	TWeakPtr<const FLandModel, ESPMode::ThreadSafe> LiquidsOf;
	FLiquidWorld LiquidsFor;
	UPROPERTY(Transient) TObjectPtr<UTexture2D> LiquidsMap;
	/** Has them worked out for the land model as it is, takes them up when they are done, and lets them go with it. */
	void UpdateLiquids();
	/** The spin its look rolled (ResolveStyleFromArchetype), which its field is worked out from whatever the spin is now. */
	float RolledSpinDegPerSec = 0.f;
	bool bSpinRolled = false;
	/** The last line logged for the auroras, so a world resolved again unchanged says nothing new. */
	FString AuroraLogLine;
	/** Works out the auroras from the world as it is now (its field from its kind, size and day; its star's wind at its
	 *  distance; its air's colours) and sizes the glow shell to the layer's top. */
	void ResolveAurora();
	/** The ovals' shell drawn or hidden, and its material set for this moment: where the ovals lie and how bright, the
	 *  substorm, the folds' phases, the poles and the sun. */
	void UpdateAurora(float DeltaTime);
	/** The land's own seed (FPlanetTerrainParams::Seed) from where the world was made. */
	static FVector FieldSeedAt(const FVector& SeedLocationCm);
	/** An icy moon's plumes, each frame it is about (PlumesComponent.h): made the first time. */
	void UpdatePlumes();

	int32 SettleTicks = 3;
	float MeshUnitRadius = 50.f;
	FVector CachedStarDirection = FVector::ForwardVector;
	static TWeakObjectPtr<const AActor> AwaitedView;
	/** Where the awaited view is, when this world is beyond the horizon and within AwaitedRadii of it. */
	bool AwaitedViewFor(FVector& OutLoc) const;
	/** A locked world's star bearing has been checked against the star its light is taken from (in a binary system the
	 *  nearest star may not be the one it was spawned round). */
	bool bLockBearingChecked = false;
	float StarSearchTimer = 0.f;
};
