// Slonk - procedurally built starships and space stations: a seed picks the proportions, the hull is generated with
// GeometryScript at BeginPlay, ships patrol around a home point, everything is a nav target and can be shot.

#pragma once

#include "CoreMinimal.h"
#include "HullHit.h"
#include "ShipSectors.h"
#include "GameFramework/Actor.h"
#include "FarBody.h"
#include "RunningLightsComponent.h"
#include "Spacedock.h"
#include "SpaceVessel.generated.h"

enum class EShipDeed : uint8;
class AStarshipPawn;
class UDynamicMeshComponent;
class UInstancedStaticMeshComponent;
class UDynamicMesh;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UShieldComponent;

/** What a ship is about, as far as another ship could see it: her own business, coming for somebody, her weapons coming up, or
 *  firing them. */
enum class EVesselPosture : uint8 { Passive, Closing, Charging, Firing };

UCLASS(Abstract)
class SLONK_API ASpaceVessel : public AActor, public IFarBody
{
	GENERATED_BODY()

public:
	FSlonkHullHit LastPenetration;
	SlonkSectors::FLayout Sectors;
	void RefreshSectorPower(bool bRebuilt = false);
	bool IsRegenerating() const;
	void ApplyYardRepair(float HullFraction);
	bool IsUnderRepair() const { return RepairDisplay>0.f; }
	/** What is left of her thrust. With both engines gone she still has her manoeuvring thrusters. */
	float DriveOutput() const;
	/** One of her engines, at least, still runs: without that there is no going to warp. */
	bool HasDrive() const { return Sectors.Output(SlonkSectors::ESystem::Drive) > 0.f; }
	float BeamOutput() const { return Sectors.Output(SlonkSectors::ESystem::Beam); }
	float LauncherOutput() const { return Sectors.Output(SlonkSectors::ESystem::Launcher); }
	ASpaceVessel();

	// IFarBody
	virtual void SetBeyondHorizon(bool bBeyond) override;
	virtual bool IsBeyondHorizon() const override { return bBeyondHorizon; }
	/** Hidden for the horizon, or for a reason of the subclass's own (a run out of the system): the two never undo each other. */
	void ApplyHidden();
	virtual void SetMainVisible(bool bVisible);
	virtual bool WantsHidden() const { return false; }

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual void PreRegisterAllComponents() override;
	/** She stands by the player's ship over a world, and is carried round with it as that ship is (none: she is not). */
	void KeepBy(class AStarshipPawn* With, const AActor* Over);
	/** Moved in one jump (an arrival, a recall, a stride of warp): whether it is past the render horizon settled now, not
	 *  at the next half-second check, or it is drawn for that long where the GPU's coordinates cannot hold its place. */
	void PlaceNow(const FVector& Location);
	virtual float TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Vessel")
	FString VesselName;

	/** She answers anybody who asks with her name, so she is on every list from the first. One that does not has to be found by
	 *  the sensors, made out, and known by a scan or from close by (ContactWatch.h). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Vessel")
	bool bDeclares = true;
	/** She is one of the things that are on no chart (Readings.h), and theirs to tell of: nobody's ship to the watch, nor anybody's loss. */
	bool bReading = false;
	virtual bool Declares() const { return bDeclares; }
	virtual EVesselPosture GetPosture() const { return EVesselPosture::Passive; }
	/** An enemy of everybody's, whatever she is doing. */
	virtual bool IsSwornFoe() const { return false; }
	/** She has fired on the Enterprise and hit her; and it was we who fired first. (Both till it is settled.) */
	bool bHasHitUs = false, bWeBegan = false;
	/** She has struck her colours, and is at whoever's mercy it is. */
	virtual bool HasYielded() const { return false; }
	/** There is nobody aboard, and nothing running: no window is lit, no drive and no lamp. */
	virtual bool IsDark() const { return false; }
	/** She has struck to somebody since the trouble began, whatever has come of it: she is there still, was let go, or was fired on all the same. */
	virtual bool HadStruck() const { return HasYielded(); }
	/** What the end of her is to our crew: an enemy destroyed, a friend lost, or a stranger; and by our hand or not. */
	struct FCrewExperience LossExperience(bool bOurs) const;
	/** And what her people will call it, if it was us. */
	EShipDeed LossDeed() const;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Vessel")
	int32 Seed = 0;

	/** Shared by a native station and its visitors. Zero preserves legacy visitor geometry. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Vessel")
	int32 CivilizationSeed = 0;

	/** Overall length (ships) or diameter (stations) in cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Vessel")
	float SizeCm = 30000.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Vessel")
	float MaxHealth = 400.f;

	UPROPERTY(BlueprintReadOnly, Category = "Vessel")
	float Health = 400.f;

	/** What her shields will take while they are up, before the hull does (0: she has none to speak of). They come back of themselves
	 *  when nothing has struck for a while. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Vessel")
	float MaxShields = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "Vessel")
	float Shields = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "Vessel")
	bool bShieldsUp = false;
	/** A blow, as it comes to her: shields first, then the hull. */
	void TakeHit(float Applied, const struct FDamageEvent& DamageEvent, AActor* DamageCauser);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Vessel")
	FLinearColor HullColor = FLinearColor(0.62f, 0.64f, 0.68f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Vessel")
	FLinearColor GlowColor = FLinearColor(0.35f, 0.6f, 1.0f);

	/** Extra hull material slots (1, 2, ...): the same hull material in these colours, for parts a builder stamps
	 *  with a material ID (the cube's olive panels, copper pipes and blue-grey steel). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Vessel")
	TArray<FLinearColor> HullAccentColors;

	/** Hull material finish. Starfleet plating is fairly smooth and a little metallic; the Borg cube is rough dark metal. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Vessel")
	float HullRoughness = 0.45f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Vessel")
	float HullMetallic = 0.25f;

	/** Dielectric specular (UE's 0..1 scale). Zero on the cube: with the sun this bright even a broad highlight lifts a black hull to grey. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Vessel")
	float HullSpecular = 0.5f;

	/** Colour of the second glow mesh: impulse vents, torpedo tubes, docking-bay doors (the warm lights). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Vessel")
	FLinearColor WarmGlowColor = FLinearColor(1.0f, 0.22f, 0.07f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Vessel|Materials") TSoftObjectPtr<UMaterialInterface> HullMaterial;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Vessel|Materials") TSoftObjectPtr<UMaterialInterface> GlowMaterial;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<UDynamicMeshComponent> Hull;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<UDynamicMeshComponent> Glow;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<UDynamicMeshComponent> GlowWarm;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<UShieldComponent> Shield;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<URunningLightsComponent> RunningLights;

	/** Held by a tractor beam: the AI stops moving itself. */
	UFUNCTION(BlueprintCallable, Category = "Vessel")
	void SetTractored(bool bHeld) { bTractored = bHeld; }

	UFUNCTION(BlueprintPure, Category = "Vessel")
	bool IsTractored() const { return bTractored; }

	UFUNCTION(BlueprintPure, Category = "Vessel")
	bool IsDying() const { return bDying; }

	/** Seconds of secondary explosions before the hull lets go. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Vessel")
	float DeathSeconds = 1.6f;

	/** Velocity the wreck carries into its debris (set by moving subclasses). */
	FVector WreckVelocity = FVector::ZeroVector;

	UFUNCTION(BlueprintPure, Category = "Vessel")
	FString GetDisplayName() const { return VesselName.IsEmpty() ? GetActorNameOrLabel() : VesselName; }

	/** Radius of a sphere enclosing the vessel (cm). */
	UFUNCTION(BlueprintPure, Category = "Vessel")
	float GetBoundingRadiusCm() const { return FMath::Max(SizeCm * 0.6f, MeshRadiusCm); }
	/** How far along a way (of length 1) the eye meets the box that her hull is built in; -1 when it goes by her, or begins within it. */
	double MeetsHull(const FVector& From, const FVector& Way) const;

	/** Build (or rebuild) the meshes from Seed. Game worlds only. */
	UFUNCTION(BlueprintCallable, CallInEditor, Category = "Vessel")
	void Rebuild();

private:
	float MeshRadiusCm = 0.f;

protected:
	virtual void QueueBuild();
	/** The builder supplies a complete normal overlay on every mesh. */
	bool bSuppliesNormals = false;
	virtual void BuildMeshes(UDynamicMesh* HullMesh, UDynamicMesh* GlowMesh, FRandomStream& Rng) {}
	void ApplyMaterials();
	void PutOut();

	/** Filled by BuildMeshes (local positions); handed to RunningLights when the hull is done. */
	TArray<FRunningLight> PendingLights;
	TArray<FHullFloodlight> PendingFloods;

	/** Reserve clearance for moving parts outside the static mesh, during OnMeshesBuilt. */
	void IncludeMovingExtent(float RadiusCm) { MeshRadiusCm=FMath::Max(MeshRadiusCm,RadiusCm); }

	/** Called at the end of Rebuild once the meshes and materials are in place. */
	virtual void OnMeshesBuilt() {}

	// Shared visual transition only. Ships own combat, sensor and warp decisions.
	bool PrepareCloak();
	void ApplyCloak();
	void ReleaseCloakVisuals();
	float CloakPhase = 0.f;
	float RevealWeight = 0.f;
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> CloakHullMIDs;
	UPROPERTY(Transient) TObjectPtr<UDynamicMeshComponent> CloakField;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> CloakFieldMID;

	/** Where the vessel appears to be; the horizon test uses this (a warping ship's images are not at its true position). */
	virtual FVector GetVisualLocation() const { return GetActorLocation(); }

	/** Floating-origin helpers: positions kept across rebases live in universe space. */
	FVector ToUniverse(const FVector& World) const;
	FVector ToWorld(const FVector& Universe) const;

	/** Emissive strength of the glow parts (dish, bussards, nacelle grilles, windows). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Vessel")
	float GlowIntensity = 150.f;

	/** Window zones for M_Hull, set by BuildMeshes (local space). Radius 0 = no saucer windows; MaxY 0 = no hull windows. */
	FVector WindowSaucerCenter = FVector::ZeroVector;
	float WindowSaucerRadius = 0.f;
	float WindowSaucerThickness = 1.f;
	float WindowHullMaxY = 0.f;
	float WindowHullMaxZ = 0.f;
	float WindowHullMinZ = -1.0e9f;
	float WindowHullMinX = -1.0e9f;
	float WindowHullMaxX = 1.0e9f;
	float WindowPitch = 600.f;
	float WindowDeck = 400.f;
	/** Two annulus zones about the vessel's own axis (centre z, major radius, half width, half height; width 0 = off):
	 *  a wheel's ring, or with major radius 0 a vertical cylinder such as a station's shaft or pod cluster. */
	FVector4 WindowRingA = FVector4(0.0, 0.0, 0.0, 0.0);
	FVector4 WindowRingB = FVector4(0.0, 0.0, 0.0, 0.0);
	/** Pane size as a fraction of the pitch and the deck (a ship's are small; a station's are wider and taller). */
	float WindowPaneW = 0.2f;
	float WindowPaneH = 0.12f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Vessel")
	float WindowGlow = 25.f;
	/** Fraction of windows lit at any moment (each is on or off; the pattern re-rolls slowly over time). */
	float WindowOnFraction = 0.45f;
	void ApplyWindowParams(UMaterialInstanceDynamic* MID) const;

	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> HullMID;
	UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> AccentMIDs;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> GlowMID;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> WarmMID;
	/** The warm glow mesh being built; valid only while BuildMeshes runs. */
	UDynamicMesh* WarmMesh = nullptr;
	/** Share of the loading bar this vessel's build takes (a cube is several ships' worth). */
	float LoadWeight = 1.f;
	bool bBuilt = false;
	bool bBeyondHorizon = false;
	bool bTractored = false;
	bool bDying = false;
	bool bCoreFailure = false;
	FVector LastHullHit = FVector::ZeroVector;
	bool bHasHullHit = false;
	float CascadeTime = 0.f;
	TWeakObjectPtr<AActor> LastDamageCauser;
	float DeathTimer = 0.f;
	float DeathFlashTimer = 0.f;
	FRandomStream DeathRng;
	void BeginDying();
	void TickDying(float DeltaTime);
	/** She was hit by By (whoever fired it), for so much. */
	virtual void OnStruck(float Applied, AActor* By) {}
	struct FSecondary
	{
		int32 Index;
		FVector Impact;
		float Age=0.f;
	};
	TArray<FSecondary> Secondaries;
	void TickSecondaries(float Seconds);
	float RepairDisplay=0.f;
	uint64 LastSectorPower = 0;
	float SinceStruck = 1000.f;
	float HorizonTimer = 0.f;

private:
	TWeakObjectPtr<class AStarshipPawn> KeptBy;
	TWeakObjectPtr<const AActor> KeptOver;
	void TakenRound(const AActor& World, const FQuat& Turn);
};

UENUM(BlueprintType)
enum class EShipWarpPhase : uint8
{
	None,
	/** Spooling up: in the show-style view the hull stretches before it goes. */
	Spooling,
	/** Between the departure and arrival points at superluminal speed. */
	Travelling,
	/** Just dropped out: the show-style view relaxes the stretch. */
	Arriving,
	/** Back to patrolling, but light from the trip is still arriving: the relativistic view keeps drawing images. */
	Afterimages,
};

/** Which design a procedural ship follows. Auto lets the seed pick. */
UENUM(BlueprintType)
enum class EStarshipClass : uint8
{
	Auto,
	/** The 2270s refit cruiser: round saucer on a short neck over a cigar engineering hull, swept pylons to two tall flat nacelles. */
	Constitution,
	/** The light cruiser: a big saucer with a flat aft section, nacelles slung underneath, a roll bar with a torpedo pod over the back. */
	Miranda,
	/** The big explorer: oval saucer, long leaning neck, long engineering hull with a flared tail, slender nacelles level with the hull. */
	Excelsior,
	Freighter,
	Visitor,
	D7,
	Ktinga,
	KtingaFlagship,
	RomulanBirdOfPrey,
	RomulanStormwing,
	Dderidex,
	RomulanScout,
	RomulanEscort,
	RomulanHeavyWarbird,
	OrionPirate,
	OrionMerchant,
	OrionInterceptor,
	AndorianEscort,
	AndorianCruiser,
	AndorianPatrol,
	VulcanSurvey,
	VulcanCruiser,
	VulcanLaunch,
	TellariteCruiser,
	TellariteFreighter,
	TellariteTug,
};

/** Saucer, neck, engineering hull, pylons and nacelles after one of the film-era Starfleet classes. Patrols around
 *  HomeLocation and now and then warps to another station. */
UCLASS()
class SLONK_API AProceduralStarship : public ASpaceVessel
{
	GENERATED_BODY()

public:
	AProceduralStarship();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual FVector GetVisualLocation() const override;
	/** (Klingons, Romulans and Orions tell nobody who they are.) */
	virtual bool Declares() const override;
	virtual EVesselPosture GetPosture() const override;
	virtual bool HasYielded() const override;
	virtual bool IsDark() const override { return Aboard == 0; }
	virtual bool HadStruck() const override;

	/** Her captain. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<class UShipConductComponent> Conduct;
	/** She is where she is for the sake of something else (a mission's ship): she minds nobody till she is fired on, and does not move
	 *  from there. */
	bool bStays = false;
	/** How many are aboard, if that is settled (nobody, in a derelict); otherwise it goes by what she is. */
	int32 Aboard = -1;
	/** She lies with everything turned off that can be: seen from close by, and otherwise by who looks for her. */
	bool bDark = false;
	void SetDark(bool bNow) { if (bDark != bNow) { bDark = bNow; ApplyHidden(); } }
	/** Under her cloak from the first, as if she had always been there. Whether she is. */
	bool BeginCloaked();
	bool bCloakedUnbuilt = false;
	/** She is only passing by, and will be gone again before the hour is out. */
	bool bPassing = false;
	/** What she can take, by her class: done as she comes into the world, unless whoever made her has said otherwise. */
	void FitOut();
	/** Off at warp, that way: to another station of the system if it has one, or out into the dark. */
	void GoFrom(const FVector& Way);
	/** For her captain: where a place is whatever the origin does, and the way that she has on her. */
	FVector UniverseOf(const FVector& World) const { return ToUniverse(World); }
	FVector WorldOf(const FVector& Universe) const { return ToWorld(Universe); }
	void SetVelocityOf(const FVector& V);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ship")
	EStarshipClass ShipClass = EStarshipClass::Auto;

	/** The class actually built (resolved from the seed when ShipClass is Auto). */
	UFUNCTION(BlueprintPure, Category = "Ship")
	EStarshipClass GetBuiltClass() const;

	// Local engine axes, authored alongside the actual seeded nacelle geometry.
	struct FDriveZone
	{
		FVector A, B;
		double Radius;
		TArray<FIntPoint> Structure = {};
		FVector Root = FVector::ZeroVector;
	};
	int32 LostDrive = INDEX_NONE;
	void ShedEngine();
	FVector CoreLocation() const;
	bool IsSeveredFace(int32 Face) const;
	bool HasContainmentFailure() const { return bCoreFailure; }

	/** Explicit catastrophic loss of containment for scripted failures. */
	UFUNCTION(BlueprintCallable, Category="Ship|Damage")
	void FailContainment();
	TArray<FDriveZone> DriveZones;

	/** Run a complete local launch, circuit and recovery from the deployed pose. */
	UFUNCTION(BlueprintCallable, Category = "Ship|Vulcan")
	bool StartVulcanSortie();

	/** Direct cinematic control. Stops automatic playback and poses the cradle and drive. */
	UFUNCTION(BlueprintCallable, Category = "Ship|Vulcan")
	void SetVulcanSortiePhase(float Phase);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ship|Vulcan", meta = (ClampMin = "1"))
	float VulcanSortieSeconds=30.f;

	/** Fold the Vulcan cruiser drive into the horizontal plane, or return to vertical. */
	UFUNCTION(BlueprintCallable, Category = "Ship|Vulcan")
	void SetVulcanDriveStowed(bool bStowed) { bStowVulcanDrive=bStowed; }

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ship|Vulcan", meta = (ClampMin = "0.1"))
	float VulcanDriveSeconds=4.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ship|Vulcan")
	bool bStowVulcanDrive=false;

	/** Normalized travel for cinematic scrubbing. */
	UFUNCTION(BlueprintCallable, Category = "Ship|Vulcan")
	void SetVulcanDrivePhase(float Phase);

	/** Reversible visual transition. Sensor contacts and collision remain active. */
	UFUNCTION(BlueprintCallable, Category = "Ship|Cloak")
	bool SetCloaked(bool bEnabled);

	UFUNCTION(BlueprintPure, Category = "Ship|Cloak")
	float GetCloakPhase() const { return CloakPhase; }

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ship|Cloak", meta = (ClampMin = "0.1"))
	float CloakSeconds = 3.f;

	/** A sustained weapons lock can trigger a defensive cloak on a Romulan patrol. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ship|Cloak")
	bool bAutoEvade = true;

	/** Opt in to the two-ship counterattack by assigning both ships the same non-empty name. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ship|Cloak")
	FName AmbushPair;

	void SweepReturn(AActor* Observer);
	bool HasSweepReturn(const AActor* Observer) const { return EchoTime>0.f && EchoObserver.Get()==Observer; }

	UFUNCTION(BlueprintPure, Category = "Ship|Cloak")
	bool IsCloakActive() const { return bCloakRequested || CloakPhase > 0.f; }

	/** Jump to warp towards a world-space destination; the ship patrols there afterwards. */
	UFUNCTION(BlueprintCallable, Category = "Ship|Warp")
	void WarpTo(const FVector& DestinationWorld);

	/** To warp to somebody who may be a long way on by the time she is there: she comes out at the place that Where gives for it then, and
	 *  is kept at it till her helm has her. Where says no when there is no meeting them, and she comes out where they were. */
	void WarpToMeet(TFunction<bool(FVector&)> Where);
	bool IsMeeting() const { return (bool)Meet; }
	/** Where she is to be just now, if she is still being kept there. */
	bool TakeMeet(FVector& Out) { if (Meet && !Meet(Out)) { Meet = nullptr; } return (bool)Meet; }
	void EndMeet() { Meet = nullptr; }

	/** Pick another station in the system and warp there. Returns false when there is nowhere to go. */
	UFUNCTION(BlueprintCallable, Category = "Ship|Warp")
	bool WarpToRandomStation();

	UFUNCTION(BlueprintPure, Category = "Ship|Warp")
	bool IsInWarp() const { return WarpPhase == EShipWarpPhase::Spooling || WarpPhase == EShipWarpPhase::Travelling; }

	UFUNCTION(BlueprintPure, Category = "Ship|Warp")
	EShipWarpPhase GetWarpPhase() const { return WarpPhase; }

	/** Cut whatever she is doing (a warp in progress included) and put her at Loc, patrolling about it. */
	void RecallTo(const FVector& Loc, double Patrol);
	/** Out of the system on a long run: hidden, unticked, back at home when it returns. */
	void SetAway(bool bAway);
	bool IsAway() const { return bAwayRun; }
	/** Ships warp between stations on their own; off for a ship that should stay put. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ship|Warp")
	bool bCanWarp = true;

	/** Seconds of patrol between warp trips (random in this range). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ship|Warp")
	float WarpIntervalMin = 50.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ship|Warp")
	float WarpIntervalMax = 150.f;

	/** The factor her legs are flown at (the stock curve): a trip takes the time the distance says, in the world's
	 *  seconds, the same law the fleet's records and the player's drive use. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ship|Warp")
	float CruiseWarpFactor = 7.f;

	/** Seconds the show-style stretch takes going in and coming out. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ship|Warp")
	float StretchSeconds = 0.6f;

	/** Centre of the patrol volume (world). Set by the spawner; defaults to the spawn point. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ship")
	FVector HomeLocation = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ship")
	double PatrolRadiusCm = 3.0e7;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ship")
	double CruiseSpeed = 2.0e6;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ship")
	double Acceleration = 4.0e5;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ship")
	float TurnRate = 0.6f;

	UPROPERTY(BlueprintReadOnly, Category = "Ship")
	FVector Velocity = FVector::ZeroVector;

protected:
	virtual void BuildMeshes(UDynamicMesh* HullMesh, UDynamicMesh* GlowMesh, FRandomStream& Rng) override;
	virtual void OnMeshesBuilt() override;
	virtual void OnStruck(float Applied, AActor* By) override;

private:
	TArray<FIntPoint> WarbirdTrim;
	bool bDistantWarbird=false;
	void UpdateWarbirdDetail();
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> WarbirdFlares;
	UPROPERTY(Transient) TObjectPtr<UDynamicMeshComponent> VulcanRotor;
	UPROPERTY(Transient) TObjectPtr<UDynamicMeshComponent> VulcanLiner;
	UPROPERTY(Transient) TObjectPtr<UDynamicMeshComponent> LaunchHull;
	UPROPERTY(Transient) TObjectPtr<UDynamicMeshComponent> LaunchGlow;
	UPROPERTY(Transient) TObjectPtr<UDynamicMeshComponent> LaunchWindows;
	bool bPlayingSortie=false;
	float SortiePhase=0.f;
	void ApplySortiePose();
	float VulcanDrivePhase=0.f;
	void PickWaypoint();
	bool bAwayRun = false;
	virtual bool WantsHidden() const override { return bAwayRun; }
	/** Patrol centre and current waypoint in universe space (they survive floating-origin rebases). */
	FVector HomeUniverse = FVector::ZeroVector;
	FVector WaypointUniverse = FVector::ZeroVector;
	bool bHasWaypoint = false;
	bool bHomeSet = false;
	/** Converts HomeLocation (world space when given) to universe space once; harmless to call again. */
	void EnsureHome();
	FRandomStream NavRng;

	// ---- Warp ----
	/** One apparent image of the ship: where it is seen and how its light is shifted. */
	struct FShipImage
	{
		FVector Position = FVector::ZeroVector;
		float Doppler = 1.f;
		bool bVisible = false;
	};
	void TickWarp(float DeltaTime);
	/** The world's seconds (the game clock's), which the legs are timed in. */
	double SimNow() const;
	void BeginTravel();
	void EndTravel();
	void FinishWarp();
	void UpdateWarpVisuals();
	bool IsRelativisticView() const;
	void ComputeImages(const FVector& Observer, double Now, FShipImage Out[4]) const;
	void ApplyImage(int32 Slot, const FShipImage& Image);
	virtual void SetMainVisible(bool bVisible) override;
	void ResetCloak();
	void TickCloakAI(float DeltaTime);
	void StartAmbush(AStarshipPawn* Pilot);
	bool TickAmbush(float DeltaTime);
	void TickSweepReturn(float DeltaTime);
	float EchoTime = 0.f;
	TWeakObjectPtr<AActor> EchoObserver;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> ReturnMID;
	TWeakObjectPtr<AStarshipPawn> AmbushTarget;
	TWeakObjectPtr<class APhaserBeam> VolleyBeam;
	FVector AttackStart = FVector::ZeroVector;
	FVector AttackEnd = FVector::ZeroVector;
	FVector Outward = FVector::ZeroVector;
	float VolleyTime = 0.f;
	bool bEvading = false;
	float LockSeconds = 0.f;
	float EvadeRemaining = 0.f;
	float EvadeCooldown = 0.f;
	bool bCloakRequested = false;
	void SetMainStretch(float Stretch, float GlowBoost);
	void ResetImages();

	UPROPERTY(VisibleAnywhere, Category = "Ship|Warp") EShipWarpPhase WarpPhase = EShipWarpPhase::None;
	UPROPERTY(VisibleAnywhere, Category = "Ship|Warp") float WarpTimer = 0.f;
	float PhaseTimer = 0.f;
	FVector WarpStartUniverse = FVector::ZeroVector;
	FVector WarpEndUniverse = FVector::ZeroVector;
	TFunction<bool(FVector&)> Meet;
	FVector WarpDirection = FVector::ForwardVector;
	double WarpSpeed = 0.0;
	double WarpDepartTime = 0.0;
	double WarpArriveTime = 0.0;
	double AfterimageDeadline = 0.0;
	bool bWarpVisualsDirty = false;

	/** Extra hull/glow copies for the relativistic view: a superluminal ship can be seen in up to three places at once. */
	UPROPERTY() TArray<TObjectPtr<UDynamicMeshComponent>> EchoHulls;
	UPROPERTY() TArray<TObjectPtr<UDynamicMeshComponent>> EchoGlows;
	UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> EchoHullMIDs;
	UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> EchoGlowMIDs;
};

/** Which kind of Starfleet installation a station is built as. Auto lets the seed pick. */
UENUM(BlueprintType)
enum class EStationStyle : uint8
{
	Auto,
	/** The Earth Spacedock mushroom: a vast domed cap with docking-bay doors, a long shaft, a flared lower pod and a spire. */
	Spacedock,
	/** Deep Space Station K-7: a central hub with three domed pods on radial arms. */
	K7,
	/** The Regula I laboratory: a dome over a wide platform, a long column with lab modules and a drum at its foot. */
	Regula,
	/** A classic wheel: a hub with domed caps, a boxy ring on spokes, docking ports round the rim. */
	Ring,
	/** Paired stacks of connected research hulls. */
	Campus,
	/** Long-range communications platform with an open truss. */
	Relay,
	NativeOrbital,
	KlingonFortress,
	RomulanAerie,
	OrionExchange,
	OrionRefuge,
	OrionSalvage,
	AndorianRampart,
	AndorianForge,
	AndorianWatch,
	VulcanConsulate,
	VulcanShipyard,
	VulcanObservatory,
	TellariteFoundry,
	TellariteTerminal,
	TellariteMine,
};

/** A space station after one of the film-era installations; spins slowly. */
UCLASS()
class SLONK_API ASpaceStation : public ASpaceVessel
{
	GENERATED_BODY()

public:
	ASpaceStation();
	virtual void Tick(float DeltaTime) override;
	/** Fired on, she raises her shields and calls those of her side who are near; and says so, when it was we. */
	virtual void OnStruck(float Applied, AActor* By) override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Station")
	float SpinDegPerSec = 0.4f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Station")
	EStationStyle Style = EStationStyle::Auto;

	EStationStyle GetBuiltStyle() const;

	// Returns the assigned bay (1..3) and next world-space guidance point.
	// Zero means out of range, negative means stand clear. Side is -1 or +1 in the entrance frame.
	UFUNCTION(BlueprintPure,Category="Station")
	int32 DockingGuidance(const AActor* Ship,int32& Side,FVector& Target,bool& Alongside) const;

	/** Whether a craft is small enough for this station's berths. */
	bool FitsBerths(const class AStarshipPawn& Ship) const;
	/** Whether a place in the world is in this station's harbour (SlonkDock::InHarbour); never, for one without docks. */
	bool InHarbour(const FVector& At) const;
	/** Gives a craft a berth that is free now, as if she had come in to it: by a bay whose own vessel lies alongside, if there is one. */
	bool GiveBerth(class AStarshipPawn& Ship, int32& Port, int32& Side);
	/** She is leaving: her doors are opened, which are shut behind a ship that is moored. */
	void LetOut(const class AStarshipPawn& Ship);
	/** She was on her way out, and comes back to the berth that she has: once in every frame of it, for what has left a berth is taken to be leaving. */
	void TurnBack(const AStarshipPawn& Ship);
	/** How far an entrance's doors are open, 0 to 1. */
	double DoorsOf(int32 Port) const { return Port >= 0 && Port < SlonkDock::Ports ? Gates[Port].Aperture : 0.0; }
	/** The bay's own vessel is coming about before its doors, or about to. Nobody should be in her way then. */
	bool ServiceComesAbout(int32 Bay) const;
	/** The vessel that waits on that bay, where it is now. */
	const USceneComponent* ServiceVessel(int32 Bay) const;

protected:
	virtual void BuildMeshes(UDynamicMesh* HullMesh, UDynamicMesh* GlowMesh, FRandomStream& Rng) override;
	virtual void OnMeshesBuilt() override;

private:
	SlonkDock::FGate Gates[SlonkDock::Ports];
	UPROPERTY(Transient) TArray<TObjectPtr<UDynamicMeshComponent>> Leaves;
	UPROPERTY(Transient) TArray<TObjectPtr<UDynamicMeshComponent>> Workbees;
	double ServiceTime = 0.;
	float SinceProtest = 1000.f;
	struct FPortTraffic
	{
		SlonkDock::FLane Lane;
		TWeakObjectPtr<AStarshipPawn> Pilot;
		int PilotSide=0;
		bool WasMoored=false;
		bool Leaving=false;
		FVector Socket=FVector::ZeroVector;
	};
	FPortTraffic Traffic[SlonkDock::Ports];
	UPROPERTY(Transient) TArray<TObjectPtr<UDynamicMeshComponent>> Visitors;
	UPROPERTY(Transient) TArray<TObjectPtr<URunningLightsComponent>> VisitorLights;
	UPROPERTY(Transient) TArray<TObjectPtr<UDynamicMeshComponent>> Gangways;
	UPROPERTY(Transient) TArray<TObjectPtr<UDynamicMeshComponent>> Guides;
	void BuildTraffic();
	/** The lamps inside a Spacedock, drawn from up to eight of its diameters off. */
	UPROPERTY(Transient) TArray<TObjectPtr<class UPointLightComponent>> Lamps;
	void LightBays();
	void PositionTraffic(int Port);
};
