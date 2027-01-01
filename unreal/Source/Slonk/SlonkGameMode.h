// Slonk - game mode for the starship sandbox.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "StarSystem.h"
#include "CloudSampleBudget.h"
#include "SlonkGameMode.generated.h"

/**
 * Game mode for flying the starship around. Sets the starship pawn / controller / HUD as defaults,
 * disables world-bounds kills (space is big), and optionally spawns a shell of target asteroids
 * so there is something to shoot at while testing.
 */
UCLASS()
class SLONK_API ASlonkGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ASlonkGameMode();

	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	virtual void StartPlay() override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaTime) override;

	/**
	 * Keep the level's directional light pointing from the nearest star (actor tagged "Star") through the player.
	 * A single directional light cannot be right everywhere in a system, but it is right where the player is.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slonk|Lighting")
	bool bTrackStarLighting = true;
	/** Sunlight falls off with distance from the star. The level's light intensity is taken as the sunlight of a
	 *  Sun-sized star at SunlightReferenceAU; from there it falls as (reference / distance)^SunlightFalloffExponent
	 *  (scaled by the star's radius squared; 2 is the physical inverse square, 1 keeps the outer giants well lit)
	 *  but never drops below SunlightFloorFraction while within SunlightFloorToAU, and the floor fades to black by
	 *  SunlightDarkAU, so the outer planets stay readable and the space between stars is dark. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slonk|Lighting")
	float SunlightReferenceAU = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slonk|Lighting")
	float SunlightFalloffExponent = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slonk|Lighting")
	float SunlightFloorFraction = 0.25f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slonk|Lighting")
	float SunlightFloorToAU = 100.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slonk|Lighting")
	float SunlightDarkAU = 1000.f;
	float BaseSunlightLux = -1.f;
	/** The sunlight a star gives at a place, as the level's sun light is set from the nearest star: its brightness (lux;
	 *  negative until the level's light has been read) and its colour (warmed or cooled with the star, kept bright). */
	float SunlightLuxAt(const class AStarBody* Star, const FVector& Here) const;
	static FLinearColor SunlightColorOf(const class AStarBody* Star);
	/** The sun light set again now, its star found again (after a jump across the galaxy, not a second later). */
	void RelightNow();

	/** Keeps the ship near the origin and shifts the universe around it (real-scale systems). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Slonk|Scale")
	TObjectPtr<class UFloatingOriginComponent> FloatingOrigin;

	/** Convenience: the floating origin of the current world's game mode, if any. */
	static UFloatingOriginComponent* FindFloatingOrigin(const UWorld* World);

	/** Park the world's single Sky Atmosphere on the planet whose air looks the deepest (true Rayleigh/Mie, works from inside). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slonk|Atmosphere")
	bool bUseSkyAtmosphere = true;

	/** The volumetric atmosphere is the world's whose air looks the deepest from the camera (AirWidth), while it is within
	 *  this many radii or its air looks at least SkyAtmosphereMinWidth deep; the others, and any further off, keep the
	 *  shell. (An Earth's rim is under half a pixel wide at 40: at 14, as it was, it was a pixel, and went out at once on
	 *  the way off.) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slonk|Atmosphere")
	float SkyAtmosphereRadii = 40.f;

	/** Radians: some half a pixel of a picture 1920 wide. A hazy moon's air is a seventh of its radius deep, and shows from
	 *  hundreds of its radii. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slonk|Atmosphere")
	float SkyAtmosphereMinWidth = 0.0004f;

	/** How deep a world's air looks from DistKm off its centre, radians: AirKm over the distance, and over any other
	 *  world's (1 more) from within it. (By the distance in radii instead, a giant's hazy moon lost its thick rim to the
	 *  giant some 6 to 9 of its own radii off, twenty pixels of it at once. By the air's share of the view, its length
	 *  too, it lost it as soon to a small giant. The giant itself looks much the same with either.) */
	static double AirWidth(double DistKm, double RadiusKm, double AirKm);

	/** Sky / aerial-perspective brightness multiplier. The sun is only tens of lux in this scene (not 100k), so the physically scaled sky needs a boost to read. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slonk|Atmosphere")
	float SkyLuminanceBoost = 1.5f;

	/** Sky light intensity while a planet's atmosphere is active (the capture is switched off in deep space). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slonk|Atmosphere")
	float SkyLightIntensityNearPlanet = 0.5f;

	/** Sky light intensity under a world's unbroken cloud deck (Venus, a hazy moon). The deck stops the sun's direct
	 *  light, so the ground is lit by the deck alone: its capture, taken where the camera is, sees the deck's base over
	 *  it, and at 1 gives the ground the deck's own light (E = pi L); a little more for the dark air under the horizon
	 *  in its lower half. (2 was set against a capture left over the deck, which lit the ground near black: 2% of the
	 *  deck's brightness on Meozaleth I.) Only a deck style at full coverage reaches it; broken skies keep
	 *  SkyLightIntensityNearPlanet. Deep under the deck, dimmed and reddened by its deep air (SlonkFog::DeckAirLight). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slonk|Atmosphere")
	float SkyLightIntensityOvercast = 1.2f;

	/** Volumetric clouds on the atmosphere planet, replacing its cloud shell while the view is within VolumetricCloudRangeKm of the surface. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slonk|Atmosphere")
	bool bUseVolumetricClouds = true;

	/** Altitude (km) up to which the ray-marched layer is at full density; beyond it the layer thins as the cloud
	 *  shell comes in over the next VolumetricCloudFadeKm. In km, not radii: the renderer stops tracing the layer
	 *  from about 2,000 km out whatever the world's size, and the look holds to 1,500. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slonk|Atmosphere")
	float VolumetricCloudRangeKm = 900.f;

	/** Whether the sun's shadow maps shade the cloud layer (the terrain's and the ship's shadows on the clouds). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slonk|Atmosphere")
	bool bShadowsOnClouds = true;
	/** In a deck world's deck, from 0.6 optical depths of it over the camera, the light casts no shadows on the clouds
	 *  (APlanetBody::DeckOpticalDepthAbove). */
	bool bSunHiddenInDeck = false;

	/** Width of the hand-over band above VolumetricCloudRangeKm, km. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slonk|Atmosphere")
	float VolumetricCloudFadeKm = 600.f;

	/** Cloud layer bottom and thickness, km (Earth: cumulus from 1.5 km, tops by 6). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slonk|Atmosphere")
	float CloudLayerBottomKm = 1.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slonk|Atmosphere")
	float CloudLayerHeightKm = 5.f;

	/** Debugging: cloud material parameters forced every tick, "Name=1.5;Other=0,1,0,0" (one value a scalar, four a vector). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slonk|Clouds")
	FString CloudParamOverrides;

	/** How dark the clouds' shadows fall on the ground (0 none, 1 full). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slonk|Atmosphere")
	float CloudShadowStrength = 1.f;

	/** The sun light's dynamic shadow distance is raised to at least this (cm). The level's light shipped with the
	 *  200 m default, and the virtual shadow maps drop any caster further than that from the camera, which is
	 *  where a chase camera keeps a 300 m starship: no ship shadow ever fell on a planet. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slonk|Lighting")
	float SunShadowDistanceCm = 5.0e6f;

	/** ...but while the player is on foot the range drops to this (cm). The Mac build has no virtual shadow maps
	 *  (they need Nanite), so the sun's shadows are cascaded shadow maps spread over the whole range: at 50 km the
	 *  nearest cascade is 800 m wide and a person leaves no shadow at all. Over 400 m the first cascade is 6 m wide
	 *  and the figure's shadow falls crisp on the hull; the ship around them is still inside the range. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slonk|Lighting")
	float OnFootShadowDistanceCm = 4.0e4f;

	/** On foot, this many far shadow cascades carry the sun's shadows from OnFootShadowDistanceCm out to
	 *  SunShadowDistanceCm, cast only by parts flagged for them (the craft, the terrain), so the ship beside a
	 *  person on a planet and the hills beyond still shadow the ground. 0 aboard. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slonk|Lighting")
	int32 OnFootFarCascades = 2;

	/** Flying the shuttle the near range is this (cm), with the far cascades beyond: over the ship's 50 km the
	 *  nearest cascade was 800 m wide and a 7 m shuttle left no shadow on the ground until she had landed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slonk|Lighting")
	float ShuttleShadowDistanceCm = 4.0e5f;

	/** Place an icy moon with lineae and a hazy moon around every ringed giant on the first tick, named after it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slonk|Testing")
	bool bSpawnShowcaseMoons = true;
	bool bShowcaseMoonsSpawned = false;
	void SpawnShowcaseMoons();
	/** The moons and the nebula for these giants (the passes above run over every giant at the start). */
	void SpawnShowcaseMoonsFor(const TArray<class APlanetBody*>& Giants);
	void SpawnNebulaeFor(const TArray<class APlanetBody*>& Giants);
	/** A system revealed after the start passes gets what they would have given it: a first visit looks like a return. */
	void DressSystem(class AStarSystem* System);

	/** Neighbouring star systems generated at play start, each at its real-sky bearing and distance. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slonk|Systems")
	bool bSpawnStarSystems = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slonk|Systems")
	FString HomeSystemName = TEXT("Sol");
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slonk|Systems")
	TArray<FStarSystemSpec> StarSystems;
	void SpawnStarSystems();
	/** A Jovian gas giant for the home system (the level's own giant is the ice giant Caerulea), at this orbit and bearing. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slonk|Systems") bool bSpawnHomeGiant = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slonk|Systems") float HomeGiantOrbitAu = 9.5f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slonk|Systems") float HomeGiantBearingDeg = -60.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slonk|Systems") float HomeGiantRadiusKm = 69000.f;
	void SpawnHomeGiant(class AStarSystem* Home);
	bool bStarSystemsSpawned = false;
	float AdoptTimer = 0.f;

	/** Place a nebula out beyond each ringed giant on the first tick, named after it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slonk|Testing")
	bool bSpawnNebulae = true;
	void SpawnNebulae();

	/** Spawn a ring of target asteroids around the origin at BeginPlay. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slonk|Testing")
	bool bSpawnTestTargets = true;

	/** The captain's ship begins moored in the nearest Spacedock, and not where the level has its start. (-SlonkStart=open and
	 *  -SlonkStart=dock say which on the command line; a script of commands, which has its own places to go to, begins in the open.) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slonk|Start")
	bool bStartInDock = true;
	static void BeginInDock(class AStarshipPawn& Ship);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slonk|Testing", meta = (EditCondition = "bSpawnTestTargets"))
	int32 NumTestTargets = 32;

	/** Minimum distance from the origin for test targets (cm). 20 km by default. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slonk|Testing", meta = (EditCondition = "bSpawnTestTargets"))
	double TestTargetMinDistance = 2000000.0;

	/** Maximum distance from the origin for test targets (cm). 80 km by default. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slonk|Testing", meta = (EditCondition = "bSpawnTestTargets"))
	double TestTargetMaxDistance = 8000000.0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slonk|Testing", meta = (EditCondition = "bSpawnTestTargets"))
	int32 TestTargetSeed = 1701;

private:
	void DisableWorldBoundsChecks();
	void UpdateStarLighting();
	void SetSkyCaptureActive(bool bActive);
	void ApplySkyLightIntensity(float Intensity);
	/** The sky light's colour (white, but deep under a deck world's deck, its deep air's: SlonkFog::DeckAirLight). */
	void ApplySkyLightColor(const FLinearColor& Color);
	bool bSkyCaptureActive = false;
	bool bSkyCaptureInitialised = false;
	void UpdateSkyAtmosphere();

	TWeakObjectPtr<AActor> CachedStar;
	float StarSearchTimer = 0.f;

	UPROPERTY() TObjectPtr<AActor> AtmosphereHolder;
	UPROPERTY() TObjectPtr<class USkyAtmosphereComponent> SkyAtmosphere;
	/** The sky atmosphere's own haze colour and absorption, as placed, for worlds whose haze is untinted. */
	FLinearColor MieScatteringDefault = FLinearColor::White;
	FLinearColor MieAbsorptionDefault = FLinearColor::White;
	float MieAbsorptionScaleDefault = 0.000444f;
	bool bMieDefaultsKept = false;
	UPROPERTY() TObjectPtr<class UVolumetricCloudComponent> VolumetricCloud;
	UPROPERTY() TObjectPtr<class UMaterialInstanceDynamic> CloudMID;
	TWeakObjectPtr<class APlanetBody> CloudStyledPlanet;
	FCloudSampleBudget CloudBudget;
	float CloudViewSamples = 0.6f;
	/** How fast the view is going through its world's clouds, 0..1 (slonk.Clouds.FastSamples), by eighths; once a frame. */
	float FastThroughClouds(const FVector& ViewLoc);
	float CloudViewFast = 0.f;
	FVector CloudViewAt = FVector::ZeroVector;
	TWeakObjectPtr<class APlanetBody> CloudViewOf;
	/** The layer's ReflectionViewSampleCountScale as last set (the sky light's capture of the clouds: the engine's 1 but in a deck). */
	float CloudCaptureSamples = 1.f;
	/** Which of our own materials the layer was last laid out for (a giant's decks, a world's clouds: their own spans;
	 *  none the engine's), and the sun's cloud shadow map's reach it was last given, km. */
	TWeakObjectPtr<class UMaterialInterface> CloudStyledOurs;
	float CloudShadowExtentSet = 150.f;
	/** How far the layer marches a view ray inside it, as it was last set, km (a giant's decks: further the higher). */
	float CloudTraceSet = -1.f;
	/** How far the layer is let down under its clouds' base now, km (APlanetBody::WorldCloudsDropKm). */
	float CloudDropSet = 0.f;
	/** The cloud shadow map's samples (CloudShadowRaySampleCountScale) with the layer as it stands, and set for how far it is
	 *  let down now. */
	static constexpr float CloudShadowSamples = 0.5f;
	void ApplyCloudShadowSamples();
	/** Inside a deck world's deck (APlanetBody::DeckSightKm), the renderer's r.VolumetricCloud.DistanceToSampleMaxCount
	 *  brought in to nothing by Inside, so every ray takes the whole count of samples and none a whole number that changes
	 *  with its length; put back to what it was with Inside 0, and as play ends (the variable is the process's, and
	 *  outlives the play session in the editor). */
	void ApplyDeckSightCount(float Inside);

	/** How the renderer brings its clouds, drawn at a part of the picture's resolution, up to it
	 *  (r.VolumetricRenderTarget.UpsamplingMode): over a world from HeightKm up. Its own way leaves out the clouds round
	 *  anything near the camera once they are a thousand km and more off, a blocky rim of bare sea about the ship; from
	 *  high up its smooth one is used, below it its own again (HeightKm 0: its own). Left alone where it was set by hand. */
	void ApplyCloudUpsampling(double HeightKm);
	/** Among a giant's decks (Inside, 0..1), r.SkyAtmosphere.AerialPerspectiveLUT.Depth out to the face's horizon (HorizonKm
	 *  from the camera), so the face past the decks is hazed as the sky over it; as it was elsewhere. */
	void ApplyGiantHazeDepth(float Inside, double HorizonKm);
	/** The sun's light function (APlanetBody::GetCloudShadowLF, or none), on every directional light, set only when it
	 *  changes; and how much of the cloud shadow map's shadow is shown this frame (1 low down, 0 from 250 km up), which
	 *  the light function makes up. */
	void ApplyCloudShadowLF(UMaterialInterface* LightFunction);
	float CloudShadowFadeNow = 1.f;
	bool bCloudShadowLFOn = false;
	/** The light's scale for what it scatters in clouds, as last set (our own clouds on an Earth: brighter). */
	float CloudLumScaleSet = 1.f;
	/** Among a giant's decks, how much of the sun's cloud shadow the camera takes, eased (negative: none yet), and over
	 *  which giant. */
	float GiantShadowEased = -1.f;
	TWeakObjectPtr<class APlanetBody> GiantShadowPlanet;
	/** The weather's textures bound on the engine's cloud material, as last set; the material's own, bound in their place
	 *  where the world has none or the sky is another's (setting none keeps what an instance holds: the last world's maps
	 *  were kept from being freed after it dropped them). */
	TWeakObjectPtr<class UTexture> CloudWeatherSet;
	TWeakObjectPtr<class UTexture> CloudDriftSet;
	TWeakObjectPtr<class UTexture> CloudGroundSet;
	UPROPERTY(Transient) TObjectPtr<class UTexture> CloudPatternDefault;
	UPROPERTY(Transient) TObjectPtr<class UTexture> CloudDriftDefault;
	UPROPERTY(Transient) TObjectPtr<class UTexture> CloudGroundDefault;
	/** Binds the weather's textures on the engine's cloud material, each changed only (a null, the material's own). */
	void SetCloudWeatherTextures(class UTexture* Weather, class UTexture* Drift, class UTexture* Ground);
	UPROPERTY() TObjectPtr<class APlanetBody> AtmospherePlanet;
	void SpawnTestTargets();
};
