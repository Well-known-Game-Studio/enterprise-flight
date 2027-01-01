// Slonk - the player's starship: hull, flight model, warp drive, weapons, cameras and effects.

#pragma once

#include "CoreMinimal.h"
#include "GunAim.h"
#include "BridgeDisplays.h"
#include "HullHit.h"
#include "GameFramework/Pawn.h"
#include "StarshipPawn.generated.h"

class UBoxComponent;
class UStaticMeshComponent;
class USpringArmComponent;
class UCameraComponent;
class UPointLightComponent;
class UPostProcessComponent;
class UMaterialInstanceDynamic;
class UStarshipMovementComponent;
class UWarpDriveComponent;
class UStarshipWeaponsComponent;
class UWarpStreaksComponent;
class UBridgeInteriorComponent;
class UShipInteriorComponent;
class UCrewWalkersComponent;
class UBayDoorsComponent;
struct FShipRoom;
enum class EShipRoom : uint8;
class APersonPawn;
class UWarpViewComponent;
class UDistantStarsComponent;
class UShieldComponent;
class UTractorBeamComponent;
class URunningLightsComponent;
class URcsThrusterComponent;

UENUM(BlueprintType)
enum class EWarpVisualMode : uint8
{
	/** Star streaks plus radial streaking of everything you fly past. */
	Classic,
	/** Relativistic: aberration bunches the view forward, blue shift ahead, red shift behind, contraction along the travel axis. */
	Relativistic
};

UENUM(BlueprintType)
enum class EStarshipCameraMode : uint8
{
	Chase,
	Bridge,
	Cinematic,
	/** Fixed views in the ship's own frame, at the cinematic distance scaled by the chase zoom. */
	Front,
	Port,
	Starboard,
	Top,
	Bottom,
	/** Astern of the fantail at the shuttlebay door's height, looking forward: the clamshell doors and the bay inside. */
	Stern,
	/** The shuttle's launch and dock, filmed: fixed shots in the mothership's bay and astern of its door, cut as she passes the door. Only a shuttle can hold it; the ship falls back to Chase. */
	Bay
};

/** A running / engine light on the hull, positioned relative to the ship root (cm). */
USTRUCT(BlueprintType)
struct FStarshipLightSpec
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Light")
	FName Name;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Light")
	FVector Offset = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Light")
	FLinearColor Color = FLinearColor::White;

	/** Candelas. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Light")
	float Intensity = 20000.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Light")
	float AttenuationRadius = 12000.f;

	/** Scaled by the warp glow multiplier (nacelles, deflector) ... */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Light")
	bool bWarpLight = true;

	/** ... or by the impulse throttle (impulse exhausts). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Light")
	bool bImpulseLight = false;
};

class AShuttlecraftPawn;
class UScienceScannerComponent;
class UContactWatchComponent;
class UFleetCompanyComponent;
class USnareComponent;
class UShipSystemsComponent;

UCLASS()
class SLONK_API AStarshipPawn : public APawn
{
	GENERATED_BODY()

public:
	FSlonkHullHit LastPenetration;
	AStarshipPawn();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual float TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;

	// ---- Autopilot to the HUD's nav target ----
	/** 0 off, 1 warp (holds the heading, sets the factor so the time to target stays AutopilotSeconds, drops out at
	 *  the standoff and eases in on impulse), 2 impulse (eases in to the standoff). Read by the capture scripts. */
	UPROPERTY(BlueprintReadOnly, Category = "Autopilot") int32 AutopilotState = 0;
	/** Distance to the nav target this frame, km (-1 without one). */
	UPROPERTY(BlueprintReadOnly, Category = "Autopilot") float NavDistanceKm = -1.f;
	void SetAutopilot(int32 Mode, double StandoffKm, float Seconds);
	/** So fast a warp leg is to go from here on, however long it takes: the rest of it is planned anew. */
	void SetAutopilotCruise(float Factor) { AutopilotCruiseFactor = Factor; AutopilotScale0 = 0.f; }
	/** A frame of the clock's holds and of the autopilot, for tests that fly her themselves. */
	void HelmForTest(float DeltaTime);
	void CamerasForTest(float DeltaTime) { UpdateCameras(DeltaTime); }
	/** The player's HUD: through our controller, or the player's while they are on foot or in the shuttle from here. */
	class AStarshipHUD* PlayerHUD() const;
	/** No way on her: the throttle shut, the warp drive off, and the autopilot's leg ended with them (left on, it would go to warp again
	 *  once the drive was idle). */
	void AllStop();
	/** P: autopilot to the nav target, a warp leg or an impulse approach by range; pressed again it disengages. */
	void ToggleAutopilot();
	/** 8 and 9: the game clock's scale one preset down or up, with a word on screen about what holds it. */
	void StepTimeScale(int32 Direction);
	/** In-game console entry (` opens it): "ship nav target Sirius", "ship autopilot warp", "ship help" lists them.
	 *  The rest of the line is the command. */
	UFUNCTION(Exec) void Ship(const FString& Command);

	// ---- Shuttlecraft ----
	/** The shuttle this ship has out (null while it is in the bay). */
	UPROPERTY(BlueprintReadOnly, Category = "Shuttle") TWeakObjectPtr<AShuttlecraftPawn> ActiveShuttle;
	/** The shuttlebay door in pawn space (cm): the fantail of the engineering hull. A shuttle leaves it astern. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shuttle") FVector ShuttleBayOffset = FVector(-7250.0, 0.0, -1700.0);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shuttle") TSubclassOf<AShuttlecraftPawn> ShuttleClass;
	/** The ship must be below this speed (cm/s) and out of warp to launch. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shuttle") double ShuttleLaunchMaxSpeed = 5.0e4;
	/** C: on the starship, launch the shuttle and fly it; on the shuttle, dock when the bay is in range. */
	UFUNCTION(BlueprintCallable, Category = "Shuttle") virtual void ToggleShuttle();
	UFUNCTION(BlueprintCallable, Category = "Shuttle") bool LaunchShuttle();
	/** The shuttle has slid back into the bay: control returns here and the shuttle is removed. */
	void OnShuttleDocked(AShuttlecraftPawn* Shuttle);
	/** The bay door in world space, X pointing the way a shuttle leaves (astern). */
	FTransform GetShuttleBayTransform() const;
	/** Where the shuttle parks inside the bay, in world space, facing astern; the door transform when there is no bay room. */
	FTransform GetShuttleParkTransform() const;
	/** The clamshell door at the fantail (the Enterprise-A hull only; null on other hulls). */
	UBayDoorsComponent* GetBayDoors() const { return BayDoors; }
	/** Start the bay doors opening or closing. False, with a message, on a hull without them. */
	bool OpenBayDoors(bool bOpen);
	bool AreBayDoorsOpen() const;
	bool AreBayDoorsClosed() const;
	/** The hull's stern material with the door hole masked out of it, swapped in for the painted-door slot. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shuttle") TSoftObjectPtr<UMaterialInterface> SternHullMaterial;
	/** The door's vertical axis on the bay deck, pawn space. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shuttle") FVector BayDoorPivot = FVector(-6330.0, 0.0, -1948.0);
	virtual FString GetCraftName() const { return TEXT("U.S.S. Enterprise"); }
	virtual bool IsShuttle() const { return false; }

	// ---- On foot ----
	/** The crew member out of the craft (null while everyone is aboard). */
	UPROPERTY(BlueprintReadOnly, Category = "Person") TWeakObjectPtr<APersonPawn> ActivePerson;
	/** Debug (fauna watch): the flock the view follows, how far off, and the camera it is seen through; and the kind it
	 *  looks for (-1 any: one asked for, or a sky-jelly after fauna goto floater); and the group the last fauna goto found,
	 *  which the watch after it follows first (while it is drawn and of the kind asked for), forgotten once a watch has
	 *  taken it and by fauna watch off (SlonkFauna::TakeWatched). */
	uint64 FaunaWatchId = 0;
	uint64 FaunaGotoId = 0;
	int32 FaunaWatchKind = -1;
	double FaunaWatchDistCm = 4000.0;
	bool bFaunaWatchLow = false;
	UPROPERTY() TObjectPtr<class ACameraActor> FaunaWatchCamera;
	void TickFaunaWatch();
	/** A camera standing on a world's ground (terrain watch): where, and what it looks at, planet-local cm. */
	struct FGroundWatch { TWeakObjectPtr<class APlanetBody> Planet; FVector FromLocal = FVector::ZeroVector, AtLocal = FVector::ZeroVector; };
	TOptional<FGroundWatch> GroundWatch;
	void TickGroundWatch();
	/** The world whose sea this craft last stirred (APlanetBody::UpdateShipWake), cleared when it flies off it. */
	TWeakObjectPtr<class APlanetBody> WakeBody;
	/** Stepped into the car: the deck buttons come up once the rider is clear of the doors' sensor. */
	bool bLiftPanelPending = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Person") TSubclassOf<APersonPawn> PersonClass;
	/** F: open the airlock and step out onto the hull (or, from a landed shuttle, onto the ground). */
	UFUNCTION(BlueprintCallable, Category = "Person") bool StepOutside();
	/** Whether the craft can let someone out now, and why not. */
	virtual bool CanStepOutside(FString& Reason) const;
	/** Where a person appears: a standing transform (Z up off the surface). The starship's is a hatch on the
	 *  saucer top, found by tracing the Boots channel down onto the hull. */
	virtual FTransform GetAirlockTransform() const;
	/** Whether the person starts with the boots on this hull (the starship) or beside/below the craft (the shuttle). */
	virtual bool PersonStartsOnHull() const { return true; }
	/** The person is back through the airlock: control returns here and the person is removed. */
	void OnPersonBoarded(APersonPawn* Person);

	// ---- The chair and the decks ----
	/** Transporter reach, cm (40,000 km: a high orbit). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Person") double TransporterRangeCm = 4.0e9;
	/** F in the chair: stand up onto the bridge on foot; the senior officer takes the conn until you sit again. */
	UFUNCTION(BlueprintCallable, Category = "Person") bool StandUp();
	/** Back in the chair: the person is removed, the captain has the conn. */
	void SitDown(APersonPawn* Person);
	/** The turbolift to a room: it stops where it has a door (a room off a corridor is reached along it). */
	bool MoveToRoom(APersonPawn* Person, EShipRoom Room);
	/** The turbolift to one of the plan's stops: the car comes, the doors shut, the decks go by, the doors open. */
	bool LiftTo(APersonPawn* Person, int32 Stop);
	/** The turbolift to a deck: the stop there nearest the shaft the rider is in. */
	bool LiftToDeck(APersonPawn* Person, int32 Deck);
	APersonPawn* GetActivePerson() const { return ActivePerson.Get(); }
	UShipInteriorComponent* GetInterior() const { return Interior; }
	UCrewWalkersComponent* GetWalkers() const { return Walkers; }
	/** Whether this craft carries the crew model (the roster lives aboard the player's ship, not the shuttle). */
	bool HasCrewModel() const;
	/** The person's feet have moved: if they have crossed into another room, follow them (the room shown, the HUD). */
	void PersonMoved(APersonPawn* Person);
	/** A room from a console word (bridge, eng, sick, bay, trans, air, corr, rec, mess, quarters, crew, torp, cargo). */
	static EShipRoom RoomFromWord(const FString& Word);
	/** From the transporter pad to the ground under the ship, and back to the pad. */
	bool BeamDown(APersonPawn* Person);
	bool BeamUp(APersonPawn* Person);
	/** From the shuttle bay on foot: the launch sequence, the person boarding the shuttle. */
	bool LaunchShuttleFromBay(APersonPawn* Person);
	/** What the person standing in one of our rooms can do where they stand, and the HUD's word for it. */
	bool PersonUse(APersonPawn* Person);
	/** From the airlock's staging area out onto the hull (the same refusals as the hatch from the chair). */
	bool GoOutside(APersonPawn* Person);
	/** How long each half of a beam takes: the shimmer gathers, the cut, the shimmer thins. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Person") float TransporterSeconds = 1.7f;
	FString PersonUseHint(const APersonPawn* Person) const;
	EShipRoom GetShownRoom() const { return ShownRoom; }
	int32 GetShownPlace() const { return ShownPlace; }
	/** The ship's frame (rotation and position, no scale): the interior and the people aboard live in it. */
	FTransform CraftFrame() const { return FTransform(GetActorQuat(), GetActorLocation()); }

	/** Brightness of the star sphere, 0..1: the game mode fades it into a daylit sky. */
	void SetStarFieldFade(float Fade);
	/** How far the star field shows (1) or is faded out by a world's daylight (0). */
	float GetStarFieldFade() const { return StarFieldFade; }

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components|Defence")
	TObjectPtr<UShieldComponent> Shield;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components|Defence")
	TObjectPtr<UTractorBeamComponent> TractorBeam;

	/** Blinking navigation and formation lights on the hull. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components|FX")
	TObjectPtr<URunningLightsComponent> RunningLights;

	/** Reaction control thrusters: nozzle packages on the saucer rim, round the deflector and on the nacelle caps. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components|FX")
	TObjectPtr<URcsThrusterComponent> Thrusters;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Defence") float MaxShieldStrength = 100.f;
	UPROPERTY(BlueprintReadOnly, Category = "Defence") float ShieldStrength = 100.f;
	/** Four facings: fore, aft, port, starboard. ShieldStrength is their mean; MaxShieldStrength their mean maximum. */
	float ShieldFacing[4] = { 100.f, 100.f, 100.f, 100.f };
	float ShieldFacingMax[4] = { 100.f, 100.f, 100.f, 100.f };
	/** Which facing a world point lies on, from the hull's own axes. */
	int32 ShieldFacingOf(const FVector& WorldPoint) const;
	int32 ShieldFacingOfLocal(const FVector& LocalPoint) const;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Defence") float ShieldRechargePerSecond = 5.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Defence") float ShieldRechargeDelay = 4.f;
	UPROPERTY(BlueprintReadOnly, Category = "Defence") float HullIntegrity = 100.f;
	/** The grid takes this long to go up, and to come down. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Defence") float ShieldRaiseSeconds = 2.5f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Defence") float ShieldLowerSeconds = 1.f;
	/** The shields are to be up: at any alert. (At condition green they are down, and the grid keeps its charge.) A shuttle's
	 *  always are, for dust and weather. */
	UFUNCTION(BlueprintPure, Category = "Starship|Defence") bool ShieldsOrdered() const;
	/** How far up they are, 0 to 1. What they stop goes by it. */
	UFUNCTION(BlueprintPure, Category = "Starship|Defence") float GetShieldsUp() const { return ShieldUp; }
	/** The grid goes up or down in the player's seconds, and takes its charge in the world's. */
	void TickShields(float DeltaTime, float SimDt);
	/** What a hit does, once it is known to have been one: the shields, the hull, the systems, and the watch told of it. */
	void TakeHit(float Applied, const FDamageEvent& DamageEvent, AActor* DamageCauser);
	/** What of this damage the shields stop, and lose the charge for: one facing's, or with -1 (a hit with no place) all four's. */
	float ShieldsStop(int32 Facing, float Damage);
	/** "Down, charged 60%", "Going up", "85%". */
	FString ShieldText() const;

	UFUNCTION(BlueprintPure, Category = "Starship|Defence") float GetShieldFraction() const { return MaxShieldStrength > 0.f ? ShieldStrength / MaxShieldStrength : 0.f; }
	UFUNCTION(BlueprintPure, Category = "Starship|Defence") float GetHullFraction() const { return HullIntegrity / 100.f; }

	/** Engage the tractor beam on the locked target (else the nav target), or release it. */
	UFUNCTION(BlueprintCallable, Category = "Starship|Defence") void ToggleTractorBeam();
	/** Start a scan of the locked target, else the nav target (the ground under a landed craft); cancels a running one. */
	UFUNCTION(BlueprintCallable, Category = "Starship|Science") void ToggleScan();
	/** One loud pulse of the sensors, that shows for a moment what is cloaked close by; the science officer says how it went. */
	UFUNCTION(BlueprintCallable, Category = "Starship|Science") void SensorSweep();
	/** A line in the on-screen message stack (the newest at the foot; what is said in one breath, with no speaker, is one message). */
	/** What `ship help` tells: the commands, a line to each kind. */
	static TConstArrayView<const TCHAR*> ConsoleHelp();
	void ScreenMessage(const FString& Text, FColor Color, float Seconds = 6.f) const;
	virtual UPawnMovementComponent* GetMovementComponent() const override;

	// ---- Components ----

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UBoxComponent> CollisionBox;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> ShipMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStarshipMovementComponent> Movement;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UWarpDriveComponent> WarpDrive;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStarshipWeaponsComponent> Weapons;

	/** Science sensors: scans of the nav or locked target into the science log. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UScienceScannerComponent> Scanner;

	/** The ship as a crewed machine: subsystem integrity and power, alert state, orders, the senior staff. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UShipSystemsComponent> Systems;

	/** What the bridge knows of the ships about her, and the officer who keeps an eye on them. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UContactWatchComponent> Watch;

	/** The ships of the fleet that are with us. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UFleetCompanyComponent> Company;

	/** The helm in a station's harbour: into a berth and out of it by order (DockPilot.h). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<class UDockPilotComponent> DockPilot;

	/** Whoever lies in wait for her, or calls for her; and the probe that is sent to look (SnareComponent.h). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USnareComponent> Snares;

	/** What there is about her that is on no chart, and comes to light (ReadingsComponent.h). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<class UReadingsComponent> Readings;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components|Cameras")
	TObjectPtr<USpringArmComponent> ChaseArm;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components|Cameras")
	TObjectPtr<UCameraComponent> ChaseCamera;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components|Cameras")
	TObjectPtr<UCameraComponent> BridgeCamera;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components|Cameras")
	TObjectPtr<USceneComponent> OrbitPivot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components|Cameras")
	TObjectPtr<UCameraComponent> CinematicCamera;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components|FX")
	TObjectPtr<UWarpStreaksComponent> WarpStreaks;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components|FX")
	TObjectPtr<UPostProcessComponent> PostProcess;

	/** Star field that follows the ship (fixed orientation) so distant systems are never hidden behind a level sky mesh. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components|FX")
	TObjectPtr<UStaticMeshComponent> StarSphere;

	/** Daylight inside an atmosphere: the sky outshines the stars, so the game mode hides the star field. */
	void SetStarFieldHidden(bool bHide);

	/** Stand-in sprites for stars beyond the star sphere (the real sun from across the system). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components|FX")
	TObjectPtr<UDistantStarsComponent> DistantStars;

	/** Procedural bridge set around the bridge camera; only visible in the bridge view. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components|Cameras")
	TObjectPtr<UBridgeInteriorComponent> BridgeInterior;
	/** The rooms you can walk to by turbolift (the bridge is BridgeInterior's set). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components|Cameras")
	TObjectPtr<UShipInteriorComponent> Interior;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<UCrewWalkersComponent> Walkers;
	UPROPERTY() TObjectPtr<UBayDoorsComponent> BayDoors;
	FTimerHandle BayDoorTimer;
	bool bBayDoorsWereClosed = true;
	void SetupBayDoors();
	/** Flag every shadowing part of the craft to cast into the sun's far cascades (used while the player is on foot). */
	void MarkFarShadowCasters();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components|FX")
	TArray<TObjectPtr<UPointLightComponent>> HullLights;

	// ---- Hull ----

	/** Real-world length of the ship. The mesh is scaled so its longest axis matches this. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hull")
	float ShipLengthMeters = 305.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hull")
	float ShipWidthMeters = 142.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hull")
	float ShipHeightMeters = 72.f;

	/** Rotation applied to the mesh so its bow points down +X and its dorsal side is +Z. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hull")
	FRotator MeshRelativeRotation = FRotator::ZeroRotator;

	/** Extra offset applied to the mesh after centring its bounds on the root (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hull")
	FVector MeshCenterOffset = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hull")
	bool bAutoScaleMesh = true;

	/** Scalar parameter on the hull materials that drives the emissive window / grille glow. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hull")
	FName GlowParameterName = TEXT("EmissiveColorMapWeight");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hull")
	float BaseGlowWeight = 1.0f;

	/**
	 * Per material slot multiplier on BaseGlowWeight. The hull plating is not emissive at all; the nacelle slot
	 * (bussards and grilles) runs hot. Slots not listed use 1.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hull")
	TMap<FName, float> SlotGlowWeights;

	/** Material slot whose emissive is driven by impulse throttle (the impulse exhaust grille). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hull")
	FName ThrusterSlotName = TEXT("Thruster");

	/**
	 * Overlay material that draws procedural lit windows on the hull (saucer rim and engineering hull flanks).
	 * The zones below are in pawn space; the mesh's own transform is passed to the material.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hull|Windows")
	TSoftObjectPtr<UMaterialInterface> HullWindowMaterial;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hull|Windows") FVector WindowSaucerCenter = FVector(8050.0, 0.0, 250.0);
	/** Measure the saucer rim's height and thickness from the mesh (overrides the Z and thickness below). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hull|Windows") bool bAutoSaucerRim = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hull|Windows") float WindowSaucerRadius = 7190.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hull|Windows") float WindowSaucerThickness = 450.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hull|Windows") float WindowHullMaxY = 1750.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hull|Windows") float WindowHullMaxZ = 400.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hull|Windows") float WindowHullMinZ = -1700.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hull|Windows") float WindowHullMinX = -6400.f; // End the procedural window rows before the curved shuttle bay cap and its red approach lights.
	/** Forward limit of the engineering-hull window zone: stops short of the deflector housing and dish. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hull|Windows") float WindowHullMaxX = 2200.f;
	/** Keep-out boxes in pawn space: no windows on the deflector housing and dish, nor on the torpedo bay. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hull|Windows") FVector WindowExcludeDeflectorMin = FVector(2000.0, -1900.0, -3700.0);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hull|Windows") FVector WindowExcludeDeflectorMax = FVector(6500.0, 1900.0, 900.0);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hull|Windows") FVector WindowExcludeTorpedoMin = FVector(2600.0, -700.0, -700.0);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hull|Windows") FVector WindowExcludeTorpedoMax = FVector(3500.0, 700.0, 200.0);
	/** Emissive patches drawn by the overlay (pawn space): deflector dish, torpedo bay, and the impulse exhaust when reversing. */
	/** The dish face: x ~3500..3800, radius ~950 about z -1950 (pawn space, from the mesh). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hull|Glow") FVector DeflectorPatchMin = FVector(3300.0, -1100.0, -3000.0);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hull|Glow") FVector DeflectorPatchMax = FVector(3950.0, 1100.0, -850.0);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hull|Glow") FLinearColor DeflectorGlowColor = FLinearColor(0.45f, 0.8f, 1.0f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hull|Glow") float DeflectorGlow = 12.f;
	/**
	 * The torpedo launcher: the small housing at the foot of the neck directly above the deflector dish, facing
	 * forward (pawn space x ~2850..3250, |y| < 350, z -450..-50, from the mesh and confirmed with `slotbox`). The
	 * dark tube mouths inside the box glow red. (An earlier box under the saucer centre had lit panes on the lower
	 * sensor dome instead.)
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hull|Glow") FVector TorpedoPatchMin = FVector(2850.0, -350.0, -450.0);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hull|Glow") FVector TorpedoPatchMax = FVector(3250.0, 350.0, -50.0);
	/**
	 * The two tube doors on the launcher face, measured from the mesh: recessed panes mirrored about the centreline
	 * at |y| = Centre.Y, z = Centre.Z, lying in the plane x = Centre.X; Size = (half width, half height, tube mouth
	 * radius) in cm. The skin material lights the panes and the weapons component fires from the mouths.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hull|Glow") FVector TorpedoTubeCentre = FVector(3069.0, 281.0, -323.0);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hull|Glow") FVector TorpedoTubeSize = FVector(96.0, 39.0, 32.0);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hull|Glow") FLinearColor TorpedoBayGlowColor = FLinearColor(1.0f, 0.12f, 0.05f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hull|Glow") float TorpedoBayGlow = 30.f;
	/** Impulse grille emissive: idle, plus this much at full throttle (sunlit white plating is about 40 in these units). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hull|Glow") float ImpulseGlowIdle = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hull|Glow") float ImpulseGlowFull = 30.f;
	/** Patches only light faces turned toward their direction at least this much (cosine): keeps the torpedo glow off the neck and saucer underside. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hull|Glow") float DeflectorFacing = 0.35f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hull|Glow") float TorpedoFacing = 0.7f;
	/**
	 * The hull's own material: the imported diffuse / glow / normal maps, plus the saturated blue and red details
	 * of the diffuse map (dome, dish, blue window strips, red lamps at the shuttle bay) made emissive. The imported
	 * slot materials only provide the textures.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hull|Glow")
	TSoftObjectPtr<UMaterialInterface> HullSkinMaterial;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hull|Glow") float BlueKeyGlow = 12.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hull|Glow") float RedKeyGlow = 10.f;
	/** Red in the diffuse map is only a lamp in these pawn-space boxes (the stern by the shuttle bay, the torpedo bay); elsewhere it is paint. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hull|Glow") FVector RedKeyTailMin = FVector(-8000.0, -2000.0, -4000.0);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hull|Glow") FVector RedKeyTailMax = FVector(-4800.0, 2000.0, 1800.0);
	/** In reverse the impulse grille's glow and plating are recoloured from orange-red to these. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hull|Glow") FLinearColor ReverseGlowColor = FLinearColor(0.4f, 0.7f, 1.0f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hull|Glow") FLinearColor ReverseBaseTint = FLinearColor(0.4f, 0.55f, 0.9f);
	/** Bridge module windows: a ring of small panes round the bridge, radius and height band in pawn space (radius 0 = none). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hull|Windows") float BridgeWindowRadius = 900.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hull|Windows") float BridgeWindowMinZ = 3150.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hull|Windows") float BridgeWindowMaxZ = 3330.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hull|Windows") float WindowPitch = 700.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hull|Windows") float WindowDeck = 305.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hull|Windows") float WindowGlow = 22.f;
	/** Fraction of windows lit at any moment, and how long a window keeps its state before re-rolling (s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hull|Windows") float WindowOnFraction = 0.4f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hull|Windows") float WindowPeriod = 30.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hull")
	TArray<FStarshipLightSpec> LightSpecs;

	// ---- Cameras ----

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cameras")
	float ChaseDistanceFactor = 1.7f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cameras")
	float ChaseHeightFactor = 0.22f;

	/** Multiplier on the chase distance set with the mouse wheel while free-looking; R resets it to 1. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera", meta = (ClampMin = "0.1", ClampMax = "6.0"))
	float ChaseZoom = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera") float MinChaseZoom = 0.3f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera") float MaxChaseZoom = 4.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cameras")
	float ChaseFOV = 80.f;

	/** Bridge camera position relative to the ship root (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cameras")
	FVector BridgeCameraOffset = FVector(7790.0, 0.0, 3335.0);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cameras")
	float BridgeFOV = 92.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cameras")
	float CinematicDistanceFactor = 2.6f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cameras")
	float CinematicOrbitRate = 5.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cameras")
	float CinematicFOV = 60.f;

	/** How fast free-look springs back to centre when released (1/s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cameras")
	float FreeLookReturnRate = 4.f;

	// ---- Sky ----

	/** Radius of the ship-following star sphere (cm). 5 million km by default. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky")
	double StarSphereRadius = 5.0e11;
	bool bStarFieldHidden = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky")
	TSoftObjectPtr<UMaterialInterface> StarMaterial;

	// ---- Exposure ----

	/** Lock auto-exposure to this EV100 so a black sky never blows the hull out. Set <= -100 to leave exposure automatic. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Exposure")
	float LockedExposureEV = 5.5f;

	// ---- Debug ----

	/**
	 * Remote-control hook for automated testing: set this (e.g. through the editor's object tools while
	 * PIE runs) and the pawn executes it on the next tick, then clears it. Commands:
	 *   throttle <-0.25..1> | impulse <1-4> | stop | warp | warp on | warp off | warpfactor <f>
	 *   phasers on|off | torpedo | target | camera chase|bridge|cinematic | steer <pitch> <yaw> <roll> <seconds>
	 *   look <yaw> <pitch> <seconds> (free-look the active camera) | vert <up -1..1> <seconds> | orbit [on|off]
	 *   rcs <fwd> <right> <up> <seconds> (manoeuvring thrusters)
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug")
	FString DebugCommand;

	/**
	 * A script of debug commands run in order from Tick, for a capture that has to be the same every time (with
	 * -benchmark -fps=24 every frame is a 24th of a second, however long it takes to draw): `-SlonkScript=<file>`
	 * on the command line, or `script <file>`. One command a line; `wait <seconds>` (the app's clock: the capture's,
	 * not the game clock's scale), `waitpilot` (until the autopilot lets go), `waitwarp` (until the drive engages),
	 * `waitfoot` (until the player is on foot: a shuttle home and docked), `waitglide` (until a terrain glide ends),
	 * `waitwalk` (until the person's `walk` arrives), `waitterrain [max s]` (until the ground under the view is drawn as
	 * finely as the view wants, at most that many seconds of real time, 60 by default; it logs how long it took), `quit`;
	 * `#` comments.
	 */
	TArray<FString> ScriptLines;
	int32 ScriptLine = 0;
	double ScriptWaitUntil = 0.0;
	bool bScriptWaitPilot = false;
	bool bScriptWaitWarp = false;
	bool bScriptWaitFoot = false;
	bool bScriptWaitGlide = false;
	bool bScriptWaitWalk = false;
	bool bScriptWaitTerrain = false;
	/** When waitterrain began (real seconds, the app's clock, the frame) and how long it may wait (real seconds). */
	double ScriptWaitTerrainReal = 0.0, ScriptWaitTerrainApp = 0.0, ScriptWaitTerrainMax = 60.0;
	/** When the ground right under the view was first drawn as wanted, seconds into the wait (-1: not yet). */
	double ScriptWaitUnderfoot = -1.0;
	/** And all of it on the screen. */
	double ScriptWaitInSight = -1.0;
	uint64 ScriptWaitTerrainFrame = 0;
	/** The land's fine tiles made, and their making's seconds all told, when waitterrain began. */
	int32 ScriptWaitTilesMade = 0;
	double ScriptWaitTilesSec = 0.0;
	void StartScript(const FString& Path);
	void TickScript();

	/** camera orbit <yaw> <pitch> <seconds>: swing the outside camera's free look to there, easing in and out, and
	 *  hold it (the free look otherwise springs back); a swing to 0 0 (or a whole turn) lets go at the end. */
	FVector2D CameraOrbitFrom = FVector2D::ZeroVector, CameraOrbitTo = FVector2D::ZeroVector;
	float CameraOrbitAge = 0.f, CameraOrbitSeconds = 0.f;
	bool bCameraOrbit = false;

	// ---- Warp FX ----

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Warp FX")
	EWarpVisualMode WarpVisualMode = EWarpVisualMode::Classic;

	/** Post-process material driving both warp looks (parameters: Mode, Strength, ForwardUV, Behind, ...). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Warp FX")
	TSoftObjectPtr<UMaterialInterface> WarpPostProcessMaterial;

	/** How hard the classic look streaks the scene toward the vanishing point (0..1). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Warp FX")
	float ClassicStreakStrength = 0.6f;

	/** Relativistic aberration amount (0..1; 1 = the physical mapping for the effective beta). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Warp FX")
	float RelativisticContraction = 1.0f;

	/** Relativistic Doppler tint amount (0..1). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Warp FX")
	float RelativisticDoppler = 0.85f;

	/**
	 * Above c there is no rest frame to transform into, so the relativistic look uses an effective speed
	 * beta = v / (v + c): 0.5 at warp 1, 0.79 at warp 1.5, 0.91 at warp 2, then on towards 1. This caps it so
	 * the sky does not collapse into a dot at high factors.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Warp FX", meta = (ClampMin = "0.0", ClampMax = "0.995"))
	float RelativisticMaxBeta = 0.93f;
	/** The beta clamp at full transwarp (warp 9.99): the forward crush tightens from warp 9.9's ring to a knot. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Starship|Warp Look")
	float RelativisticTranswarpMaxBeta = 0.99f;
	/** How much stronger the classic view's colour fringe is at full transwarp (1 = double). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Starship|Warp Look")
	float TranswarpFringeBoost = 1.5f;
	/** 0..1 transwarp this frame (warp factor above the drive's TranswarpStart while at warp), for the effects. */
	float TranswarpFrac = 0.f;

	UFUNCTION(BlueprintCallable, Category = "Starship|Warp")
	void SetWarpVisualMode(EWarpVisualMode Mode) { WarpVisualMode = Mode; }

	UFUNCTION(BlueprintCallable, Category = "Starship|Warp")
	void ToggleWarpVisualMode() { WarpVisualMode = WarpVisualMode == EWarpVisualMode::Classic ? EWarpVisualMode::Relativistic : EWarpVisualMode::Classic; }

	UFUNCTION(BlueprintPure, Category = "Starship|Warp")
	EWarpVisualMode GetWarpVisualMode() const { return WarpVisualMode; }

	/**
	 * Scale on the speed of light used by the relativistic view of other ships' warp trips (1 = real). At the real
	 * value the retarded images of a nearby trip fly off at about c and are gone within a frame; around 1e-5 the
	 * splitting and time-reversed images can be watched. Other ships' warp speeds scale with it so the trips stay
	 * superluminal in the same ratio.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Warp")
	float WarpVisualLightSpeedScale = 1.f;

	UFUNCTION(BlueprintPure, Category = "Starship|Warp")
	float GetWarpVisualLightSpeedScale() const { return WarpVisualLightSpeedScale; }

	/** Ship position in universe space (world space plus the floating-origin offset). */
	UFUNCTION(BlueprintPure, Category = "Starship")
	FVector GetUniversePosition() const;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Warp FX")
	float WarpFovBoost = 16.f;

	/** Extra chase-arm length at warp, as a fraction of the normal arm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Warp FX")
	float WarpArmLengthBoost = 0.3f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Warp FX")
	float WarpChromaticAberration = 3.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Warp FX")
	float WarpFlashBloom = 3.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Warp FX")
	FLinearColor WarpFlashTint = FLinearColor(0.75f, 0.85f, 1.3f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Warp FX")
	float WarpRumble = 0.25f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Warp FX")
	float ShakeDecayRate = 3.f;

	// ---- API ----

	UFUNCTION(BlueprintCallable, Category = "Starship|Camera")
	virtual void SetCameraMode(EStarshipCameraMode Mode);

	UFUNCTION(BlueprintCallable, Category = "Starship|Camera")
	void CycleCameraMode();

	UFUNCTION(BlueprintPure, Category = "Starship|Camera")
	EStarshipCameraMode GetCameraMode() const { return CameraMode; }

	// ---- What is on the captain's own display and on the main viewer (BridgeDisplays.cpp) ----

	FBridgeDisplays Displays;
	/** Her bridge has displays that the captain chooses the panel of. */
	bool HasDisplays() const;
	/** The captain sits in the chair there, and sees them from it. */
	bool SitsOnBridge() const;
	/** Another panel on the captain's own: kept for the next time as well. */
	void ShowOnMine(EBridgePanel Which);
	/** Lean to one of them, so that it can be read; or back in the chair. */
	void LeanTo(EBridgeLean To);
	EBridgeLean Leans() const { return LeansTo; }
	/** Leaned to one that has something on it, the captain has that before them and nothing else. (The main viewer with nothing on it is the view ahead.) */
	bool ReadsDisplay() const { return LeansTo == EBridgeLean::Mine || (LeansTo == EBridgeLean::Viewer && Displays.IsViewerUp()); }
	/** Which of them (of UConsoleScreens::Places) is met on a way in the view from the chair, ahead, to starboard and up in it, and where on it; INDEX_NONE for none. */
	int32 GlassUnder(const FVector& InView, FVector2f& OutAt) const;
	/** That way in the view is out of the ship: for who sits on her bridge only through the main viewer. */
	bool IsWayOut(const FVector& InView) const;
	/** Where the corners of each that is up are, in the same view: four to each of them. */
	void GlassInView(TArray<FVector>& OutCorners, TArray<int32>* OutWhich = nullptr) const;
	/** Places the cinematic camera for the Bay mode this frame; false when the craft has no such shots (the mode then drops to Chase). */
	virtual bool UpdateBayCamera(float DeltaTime) { return false; }

	UFUNCTION(BlueprintCallable, Category = "Starship|Camera")
	void SetFreeLook(bool bEnabled) { bFreeLook = bEnabled; }

	UFUNCTION(BlueprintPure, Category = "Starship|Camera")
	bool IsFreeLooking() const { return bFreeLook; }

	/** Yaw/pitch in degrees to add to the free-look camera. */
	UFUNCTION(BlueprintCallable, Category = "Starship|Camera")
	void AddLookInput(float YawDegrees, float PitchDegrees);

	UFUNCTION(BlueprintCallable, Category = "Starship|Camera")
	void ResetCamera();

	/** Wheel zoom for the chase camera: positive steps bring it closer. */
	UFUNCTION(BlueprintCallable, Category = "Starship|Camera")
	void AdjustChaseZoom(float Steps);

	UFUNCTION(BlueprintPure, Category = "Starship|Camera")
	UCameraComponent* GetActiveCamera() const;

	/** Teleport the ship to a safe standoff from an actor (a few radii sunward), facing it, at rest. */
	UFUNCTION(BlueprintCallable, Category = "Starship")
	void JumpToActor(AActor* Target, double TargetRadiusCm, float StandoffRadii = 3.f);

	/** Standoff for jumps to a star, in star radii: close enough that the photosphere fills most of the view. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Starship")
	float StarJumpStandoffRadii = 1.5f;

	/** Jump to the HUD's nav target (cycling to the next body first if none is set). */
	UFUNCTION(BlueprintCallable, Category = "Starship")
	void JumpToNavTarget();

	/** Hold a circular orbit around the nav target (or the nearest planet/star when none is set); call again to release. */
	UFUNCTION(BlueprintCallable, Category = "Starship")
	void ToggleOrbitHold();

	UFUNCTION(BlueprintCallable, Category = "Starship")
	void SetOrbitHold(bool bEnable);

	/** Kick the camera (0..1 is a sensible range; stacks). */
	UFUNCTION(BlueprintCallable, Category = "Starship|Camera")
	void AddCameraShake(float Amplitude);
	/** The chase arm's rotation lag let go until the next frame: the ship's world orientation has jumped with the world
	 *  (going through a wormhole), and the camera must jump with it, not swing after it. */
	void SnapCameraThisFrame();

	UFUNCTION(BlueprintPure, Category = "Starship")
	float GetShipLengthCm() const { return ShipLengthMeters * 100.f; }

	/** True while a debug "steer" command is driving the ship (the controller leaves steering alone). */
	UFUNCTION(BlueprintPure, Category = "Starship")
	/** The controller leaves the steering alone while a debug steer, an order to come about, a height that is kept or the autopilot owns it. */
	/** Making for somewhere: by the autopilot, or by the helm round the station that she has just left. */
	bool IsOnLeg() const;
	bool IsDebugSteering() const { return DebugSteerTime > 0.f || ComeAboutTime > 0.f || AutopilotState != 0 || bKeepsHeight || DockHasHelm(); }
	/** She is being taken into a berth or out of one: the stick, the lifters and the thrusters are the helm's. */
	bool DockHasHelm() const;
	/** How near to what it makes for the autopilot's leg ends, cm from the middle of it. */
	double GetAutopilotStandoff() const { return AutopilotStandoffCm; }
	/** How near is left to what it is: kept by whoever takes the leg up again for her (DockPilot.cpp). */
	bool StandsOffByKind() const { return bStandoffByKind; }
	void StandOffByKind(bool b) { bStandoffByKind = b; }
	/** There is no more to go to: out of warp if she is in it, and all stop. */
	void EndLeg();

	/** All stop, and the helm brings her head round to lie along Dir; the stick is given back when it does, or as soon as it
	 *  is touched. */
	void ComeAbout(const FVector& Dir);
	bool IsComingAbout() const { return ComeAboutTime > 0.f; }
	void BelayComeAbout();
	/** The helm brings her head round to lie along Dir with whatever way she has on her, at warp as well, and says so when it does
	 *  (Goal is what it is called; with none, nothing is said). With something to keep it on, it is kept there, wherever that goes,
	 *  till another order or a hand on the stick. How smartly it is done is a matter of who has the helm. */
	void SteerTo(const FVector& Dir, const FString& Goal = FString(), AActor* On = nullptr);
	/** Where her head is being brought to, or where it is. */
	FVector HeadingFor() const { return IsComingAbout() ? ComeAboutTo : GetActorForwardVector(); }
	/** So far up and to starboard (degrees) of a heading, by the ship's own axes. */
	FVector HeadingOff(const FVector& From, const FVector2D& UpAndOver) const;
	/** What was ordered last of what goes on for a while, for a captain who says "belay that": a scan, by whatever it was begun; an orbit, if
	 *  nothing at all has been ordered since; or anything else of the helm's. */
	enum class ELasting : uint8 { Helm, Scan, Orbit };
	ELasting LastOrder = ELasting::Helm;
	/** What her head is kept on, if anything. */
	AActor* GetNoseOn() const { return bNoseKept && IsComingAbout() ? NoseOn.Get() : nullptr; }
	/** A place by another ship that the helm keeps, wherever she goes, till another order or a hand on the stick (HelmPlaces.cpp). Behind
	 *  her, nose on her, so far off. With her on one side of us (Bearing, degrees from our nose and to starboard): round one that lies still
	 *  at the pace that the captain has set, and running with one that is under way. Or with her: where we were by her when it was
	 *  ordered, on her course and at her speed; or abeam of her as she turns (bHers). Or with a world or a station between us and
	 *  whoever is at us, on whichever side of it that is just now (Screen). */
	enum class EHelmPlace : uint8 { None, Behind, Side, With, Screen };
	struct FHelmPlace
	{
		EHelmPlace Kind = EHelmPlace::None; double RangeCm = 0.0, Bearing = 0.0; bool bHers = false;
		/** Where we are by her (With). The throttle that the captain has set, and the last that the helm has. */
		FVector Offset = FVector::ZeroVector; double Asked = 0.0, Set = 0.0;
		/** Where that was a moment ago, in the world: it goes round with her when she turns. */
		FVector Was = FVector::ZeroVector;
		/** The captain has said how far off; and has had a hand on the throttle since: then it is not the helm's to give. */
		bool bNamed = false, bHand = false;
		/** How fast we go round her is the helm's own, for the captain had no way on us and has not said. */
		bool bOwn = false;
		/** She goes too fast to be gone round, as it was when the order was given. (That we run with her, bRuns, is found when the helm has her: till then a speed that is ordered in the same breath does not end it.) */
		bool bGoes = false;
		/** She has been told that we are there; something is in the way; we run with her; and we go round her as fast as we can, which is less than the captain has asked for. */
		bool bThere = false, bWaits = false, bRuns = false, bMost = false;
		/** It has been said that something is in the way; and for so long (seconds of the captain's) it is not said again, however often it comes and goes. */
		bool bSaid = false; float Quiet = 0.f;
		/** On whichever bearing the strongest of our shields is to her (Side): she is only turned so, and how fast she goes is the captain's. */
		bool bStrong = false;
		/** Away from whoever is at us, as seen from what is between us; and for how long there has been nobody (Screen). */
		FVector Shade = FVector::ZeroVector, Axis = FVector::ZeroVector; float Alone = 0.f;
		/** Who it was last; and she gave us up with that between us (Screen). */
		TWeakObjectPtr<AActor> From; bool bLost = false;
	};
	const FHelmPlace& GetPlace() const { return HelmPlace; }
	/** Keep it (RangeCm 0: as far off as we are, or near enough to see her by). And what there is against it. */
	void KeepPlace(AActor* By, FHelmPlace Its);
	FString WhyNoPlace(const AActor* By, EHelmPlace Kind) const;
	/** The captain gives the speed: what the helm was keeping by the throttle it keeps no longer (to go round one, it is only how fast). */
	void TakeThrottle();
	/** How fast, as the captain has it, whoever has the throttle just now. */
	double SpeedAsked() const;
	/** That, and where the helm had it, how fast she goes by whom we kept our place: none, by one that lies still. */
	double OwnSpeed() const;
	/** From where the distance to somebody is counted: a world's ground, or the middle of a ship. */
	static double PlaceBaseCm(const AActor* By);
	/** The way that it has on it, for us to go by: none, of one that is at us and goes as we do. */
	FVector PlaceWay(const AActor* By) const;
	/** How near to a distance is near enough to be there. */
	static double PlaceNearCm(double RangeCm) { return 0.05 * FMath::Max(RangeCm, 0.0) + 2.0e4; }
	/** At rest, and to go to a distance that was named: she gets under way for it. */
	static void GetUnderWay(FHelmPlace& Its, double Left, double Base);
	/** She is to move after us from now on: then we do not wait for her, by whom we keep our place. */
	void MovesBefore(AActor* Her);
	void AskSpeed(double Throttle);
	/** Evasive (HelmFight.cpp): whatever else she is doing, and whoever steers her, the helm throws her about with the thrusters, across the
	 *  line of fire, so that whoever fires at us points where she was (GunAim.h). How much of it misses is a matter of who has the helm. It
	 *  is over when the captain says so, or when nobody has been at us for a while. Our own phasers are the less steady for it. */
	struct FEvade
	{
		bool bOn = false;
		/** The way that she is thrown (cm/s), for how long yet, and how far she has been thrown off her course altogether (cm). */
		FVector Way = FVector::ZeroVector, Off = FVector::ZeroVector; float Left = 0.f;
		/** Nobody has been at us for so long; a hand is on the thrusters for so long yet; and nothing is said about a torpedo for so long. */
		float Alone = 0.f, Hand = 0.f, Quiet = 0.f;
		/** How she leans: what the helm has put on, and what it is to be (degrees). */
		float Bank = 0.f, BankRate = 0.f, BankTo = 0.f;
		/** Torpedoes that have lost us and are not past us yet, and how many have gone by. */
		TArray<TWeakObjectPtr<class APhotonTorpedo>> Astray; int32 Shaken = 0;
	};
	bool IsEvading() const { return Evading.bOn; }
	const FEvade& GetEvading() const { return Evading; }
	FString WhyNoEvade() const;
	void Evade(bool bOn);
	/** How far off our own gunners point while she is thrown about (cm). */
	FVector AimShake() const { return Evading.bOn ? OwnAim.Off : FVector::ZeroVector; }
	/** Whoever is at us: one that fires before one that only comes on, and the nearest of them. */
	AActor* WhoIsAtUs() const;
	/** Everybody that is. */
	TArray<AActor*> AllAtUs() const;
	/** A beam that is pointed along Ray from there meets her: her hull, or the shields while they are up. Where. */
	bool MeetsBeam(const FVector& From, const FVector& Ray, double Reach, FHitResult& Out) const;
	/** We break off: round to where there is nobody and nothing, full impulse, and to warp as soon as she can. */
	FString WhyNoBreak() const;
	/** Warp: at that factor (0: as the drive is set, and no slower than five). */
	void BreakOff(float Warp = 0.f);
	bool IsBreakingOff() const { return BreakFor >= 0.f; }
	/** Her nose is still coming round for it: what is ordered of her speed now is how fast she goes when it is. After that she has it at once. */
	bool IsTurningAway() const { return IsBreakingOff() && !bBreakAway; }
	/** With so much of full impulse then, and not to warp; with so much more or less of it; or to warp after all. */
	void BreakOnImpulse(double Share) { BreakShare = Share; bBreakWarps = false; }
	double BreakFaster(double By) { return BreakShare = FMath::Clamp(BreakShare + By, 0.1, 1.0); }
	void BreakToWarp() { BreakShare = 1.0; bBreakWarps = true; }
	/** It is given up, with her nose wherever it is, and no going to warp if she is not there yet. */
	void BelayBreak();
	/** Which of our shields is the strongest; the one that is to her already, if it is as good as that. */
	int32 StrongestTo(const AActor* Her) const;
	static double BearingOfFacing(int32 Facing) { return Facing == 1 ? 180.0 : Facing == 2 ? -90.0 : Facing == 3 ? 90.0 : 0.0; }
	/** The nearest world or station that we can have between us and whoever is at us. */
	AActor* NearestCover() const;
	/** Tests: what is drawn by lot, again as it was. */
	void EvadeSeedForTest(int32 Seed) { EvadeRng.Initialize(Seed); }
	/** Tests: the shields up or down, at once. */
	void ShieldsForTest(bool bUp) { ShieldUp = bUp ? 1.f : 0.f; }

	/** As near as we go to anything, centre to centre; and as far off as a place is kept, short of a course. */
	double PlaceClearCm(const AActor* By) const;
	static constexpr double MostPlaceCm = 1.0e11;
	/** "10 kilometres", "350 metres"; "to starboard", "off the port bow". */
	static FString SayRange(double Cm);
	static FString SayPlace(double Deg);

	/** Down or up to a height over the ground (0: as high as we are) and there, on an even keel, as the ground rises and falls; to port or
	 *  starboard, and how fast, as the captain has it. (Or along the canyon under us.) */
	void KeepHeight(double AltitudeCm, bool bCanyon = false);
	FString WhyNoHeight(double AltitudeCm = 0.0) const;
	void LeaveHeight();
	bool KeepsHeight() const { return bKeepsHeight; }
	bool IsAtHeight() const { return bKeepsHeight && bHeightThere; }
	bool FollowsCanyon() const { return bKeepsHeight && bHeightCanyon; }
	double GetHeightCm() const { return HeightCm; }
	static constexpr double MostHeightCm = 1.0e7;
	/** From no higher than this she goes down to one by the lifters. */
	static constexpr double MostDescentCm = 5.0e7;
	/** A way through the sky, brought down (or up) to the horizon; and whether it goes under it. */
	FVector OverGround(const FVector& Dir) const;
	bool IsUnder(const FVector& Dir) const;
	bool IsOverCanyon() const;
	/** What the captain's own hands are doing: the stick, the lifters and the thrusters. */
	void HandOnHelm(const FVector& Stick, float Lift, bool bThrusters);

	/** The last correction that the helm was given (up, and to starboard; degrees): what "a little more" is more of. */
	FVector2D LastTurn = FVector2D::ZeroVector;

	UFUNCTION(BlueprintPure, Category = "Starship")
	bool IsDebugVertical() const { return DebugVerticalTime > 0.f || bHelmLifts || DockHasHelm(); }

	UFUNCTION(BlueprintPure, Category = "Starship")
	bool IsDebugThrusting() const { return DebugThrustTime > 0.f || bHelmThrusts || DockHasHelm(); }

	UFUNCTION()
	void HandleCollision(const FHitResult& Hit);
	/** Her side along something: so many points of the plating, and engineering says so. */
	void Graze(float Points);

protected:
	double LastScrape = -10.0;

	/** Fittings a different hull lays out its own way (the shuttle overrides these). */
	virtual void SetupRunningLights();
	/** Lay the reaction control nozzles out on the hull mesh. */
	virtual void SetupThrusters();
	/** Lay the phaser banks out on the hull mesh. */
	virtual void SetupWeaponBanks();
	/** First look at a console op; true when handled (the shuttle takes "dock" here). */
	virtual bool HandleCraftCommand(const FString& Op, const TArray<FString>& Args);
	/** ship crew ...: the roster from the console (list, files, the captain's actions, dev time). */
	void HandleCrewCommand(const TArray<FString>& Args);
	/** ship mission ...: the board, the inbox, accept/act/abandon, parties, dev spawning. */
	void HandleMissionCommand(const TArray<FString>& Args);
	/** ship fleet ...: the other ships, their missions and people; transfers either way; dev trouble. */
	void HandleFleetCommand(const TArray<FString>& Args);
	void HandleChartCommand(const TArray<FString>& Args);
	/** ship frontier ...: the settlements; a proposal to Starfleet; dev founding. */
	void HandleFrontierCommand(const TArray<FString>& Args);
	/** ship impact ...: the rocks on a course; dev raise/deflect/shatter/hit. */
	void HandleImpactCommand(const TArray<FString>& Args);

private:
	void ApplyHullDimensions();
	void SetupHullMaterials();
	/** A dynamic instance of Parent fed slot Slot's imported textures and, for the hull plating, its roughness and occlusion maps. Not assigned. */
	UMaterialInstanceDynamic* MakeHullSkin(int32 Slot, UMaterialInterface* Parent);
	void SetupHullLights();
	/** Feed this frame's steering and translation to the thruster FX. */
	void UpdateThrusters();
	/** Cache the hull's LOD0 vertices in pawn space for the probes below. */
	void GatherHullVerts();
public:
	const TArray<FVector>& GetHullVerts() const { return HullVerts; }
	/** Whether a mesh's points can be read here: cooked without CPU access they are freed once the graphics card has them,
	 *  and the buffer still points at where they were. */
	static bool PointsReadable(const UStaticMesh& Mesh);
	/** The box round a mesh's own points, in its space; not valid where they cannot be read (PointsReadable). */
	static FBox MeshPointsBox(const UStaticMesh& Mesh);
	/** LOD0 triangle indices into GetHullVerts, when the index buffer is readable; empty otherwise. */
	const TArray<uint32>& GetHullTris() const { return HullTris; }
private:
	/** The hull vertex furthest along Dir inside Region (pawn space), a hair outside the skin; Fallback when the mesh is not CPU-readable. */
	FVector ProbeHull(const FVector& Dir, const FBox& Region, const FVector& Fallback) const;
	/**
	 * Move a fitting onto the nearest hull vertex within Radius whose plating faces roughly along Dir, and cant Dir
	 * out of that plating so a nozzle never fires into or along the skin. False (inputs untouched) when no vertex is near.
	 */
	bool SnapToHull(FVector& Pos, FVector& Dir, float Radius) const;
	void UpdateCameras(float DeltaTime);
	/** Keeps an outside camera (one of the fixed views, or the cinematic orbit) above the ground of the world below:
	 *  Off and Rot are its place and turn in OrbitPivot's frame, aimed at a point AimDistCm along Rot. Where the lens
	 *  would sit under the surface it is raised along the world's radial until it clears it and turned to that same
	 *  point; the lift lets go only as fast as the clearance allows. True when the camera was moved. */
	bool LiftCameraOffGround(FVector& Off, FRotator& Rot, double AimDistCm, float DeltaTime);
	void UpdateWarpEffects(float DeltaTime);
	void UpdateHullGlow(float DeltaTime);
	void AttachStreaksToActiveCamera();
	void ProcessDebugCommand();
	void ApplyExposure();

	UPROPERTY()
	TArray<TObjectPtr<UMaterialInstanceDynamic>> HullMaterials;
	/** The imported material of each hull slot, kept for its textures when a slot's skin is remade (the stern slot's masked skin). */
	UPROPERTY() TArray<TObjectPtr<UMaterialInterface>> HullSlotSources;
	/** The clamshell gores' skin: the stern slot's skin without the hole, kept in step with it. */
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> DoorSkin;
	/** The stern slot the door is cut from, once the doors are built. */
	int32 SternSlotIndex = INDEX_NONE;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> WarpPPMID;
	/** The stars, nebulae and worlds about, listed for the warp view (UDistantStarsComponent::PackLooks). */
	UPROPERTY() TObjectPtr<class UTexture2D> WarpLooksTex;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> HullWindowsMID;
	void ApplyHullWindows(float Scale, const FQuat& Rot, const FVector& RelLoc);
	/** Mesh->pawn transform, key glows and boxes on the skin material instances (needs the instances, so after SetupHullMaterials). */
	void ApplyHullSkinParams();
	/** Debug: write the hull mesh's LOD0 vertices (pawn space, with material slot) to Saved/meshdump.csv. */
	void DumpHullMesh() const;

	float LastStreak = 0.f;
	float LastFlash = 0.f;
	/** Ticks after the cameras have settled (TG_PostUpdateWork) and calls UpdateWarpPostProcess. */
	UPROPERTY() TObjectPtr<UWarpViewComponent> WarpView;

public:
	/** Pushes the camera-dependent warp post-process parameters; runs from WarpView once the camera transforms are final for the frame. */
	void UpdateWarpPostProcess();

private:
	float ShieldRechargeTimer = 0.f;
	float ShieldUp = 0.f;
	float CrushWarnTimer = 0.f;

	int32 ThrusterMaterialIndex = INDEX_NONE;
	EStarshipCameraMode CameraMode = EStarshipCameraMode::Chase;
	/** The kind of place someone is walking (Count: nobody is inside), and the place itself. */
	EShipRoom ShownRoom;
	int32 ShownPlace = INDEX_NONE;
	FTimerHandle LiftTimer;
	FTimerHandle TransportTimer;
	FTimerHandle TransportFadeTimer;
	APersonPawn* SpawnPerson(const FTransform& Where);
	/** Spawn the person standing in a room, at its lift door or its thing to use, possessed. */
	APersonPawn* PutAboard(EShipRoom Room, bool bAtUse);
	void SetInteriorRoom(EShipRoom Room);
public:
	/** Show the interior round a place (the room's kind decides the hull's and the bridge set's visibility). */
	void SetInteriorPlace(int32 Place);
private:
	/** Hull, running lights, the bridge set and the rooms, for the camera mode and whoever is inside. */
	void ApplyViewVisibility();
	/** The player sees the bridge from within: seated at her controls, or on foot there. */
	bool SeesBridge() const;
	/** A room's lift and use spots in the ship's own frame (feet transforms), and the word for the use; null when
	 *  the room has none. Near, also in the ship's frame, picks the nearer of two lifts. */
	const FShipRoom* RoomSpots(EShipRoom Room, FTransform& Lift, FTransform& Use, FString& Label, const FVector* Near = nullptr) const;
	/** The same for any place by index: a generated room's doorway spot, the car's. */
	const FShipRoom* PlaceSpots(int32 Place, EShipRoom Room, FTransform& Lift, FTransform& Use, FString& Label, const FVector* Near = nullptr) const;
	/** The ship's frame as the person keeps it: rotation and location, no scale. */
	/** Black out, do the thing, fade back: the lift ride, the transporter. */
	void FadeThen(TFunction<void()> Then);
	/**
	 * The transporter's shimmer round the person, `Then` at the cut, the shimmer again where they stand (the helmet
	 * view alone washes to blue over the cut). False, with a message, while a transport or a lift ride is already
	 * under way: the two halves and their timers, effects and fades never overlap.
	 */
	bool Transport(APersonPawn* Person, TFunction<void()> Then);
	/** Between a transport's first shimmer and the end of its second. */
	bool bTransporting = false;
	bool bFreeLook = false;
	FVector2D FreeLookAngles = FVector2D::ZeroVector; // (Yaw, Pitch)
	/** Frames left with the chase arm's rotation lag let go (SnapCameraThisFrame). */
	int32 CameraSnapFrames = 0;
	/** The lens within a station: swung so far round her to where there is room for it, and its arm so much shorter than it would be. */
	void TickDockCamera(float DeltaTime);
	double DockArmFree(const FVector& Way, double Full) const;
	float DockYaw = 0.f, DockYawTo = 0.f, DockArm = 1.f, DockLook = 0.f;
	float ShakeAmplitude = 0.f;
	float ShakeTime = 0.f;
	/** What the captain leans to; and how far they are from looking straight ahead (degrees up and to starboard), and how much of it all they see. */
	EBridgeLean LeansTo = EBridgeLean::Back;
	FRotator LeanLook = FRotator::ZeroRotator;
	/** And how far from the chair they are (cm, as the bridge has it). */
	FVector LeanFrom = FVector::ZeroVector;
	float LeanFov = 0.f;
	void UpdateLean(float DeltaTime);
	/** From the view out of the chair to what the displays' places are measured in. */
	FTransform ViewOnBridge() const;
	float OrbitAngle = 0.f;
	/** How far (cm) the fixed or cinematic camera is raised along the radial to stay above the ground. */
	double OutsideCameraLiftCm = 0.0;
	float ChaseArmBaseLength = 0.f;
	FVector ChaseArmBaseSocketOffset = FVector::ZeroVector;
	int32 LastTorpedoesFired = 0;
	FVector DebugSteer = FVector::ZeroVector;
	float DebugSteerTime = 0.f;
	/** Coming about: where to, what is left of the time allowed, and how far off she was last frame (pitch and yaw, degrees). */
	FVector ComeAboutTo = FVector::ZeroVector;
	float ComeAboutTime = 0.f;
	FVector2D ComeAboutWas = FVector2D::ZeroVector;
	FVector2D ComeAboutError() const;
	/** The same with her way on her: what it is to be kept on, what it is called, and how long the helm takes to put it over. */
	TWeakObjectPtr<AActor> NoseOn;
	FString NoseGoal;
	bool bNoseKept = false, bKeepsWay = false;
	float NoseDelay = 0.f;
	/** How good the officer at the helm is, 0 to 1. */
	float HelmWits() const;
	void TickComeAbout(float DeltaTime);
	/** The place that the helm keeps, and by whom; how she leans for it; and whether she has the lifters or the thrusters in hand. */
	FHelmPlace HelmPlace;
	TWeakObjectPtr<AActor> PlaceBy;
	double PlaceRoll = 0.0;
	bool bHelmLifts = false, bHelmThrusts = false, bPlaceMoved = false;
	bool TickPlace(float DeltaTime);
	void ForgetPlace();
	float PlaceClock() const;
	FEvade Evading;
	SlonkAim::FTrack OwnAim;
	FRandomStream EvadeRng;
	void TickEvade(float DeltaTime);
	void Jinks(const FVector& Line, float Wits);
	/** Going round somebody, as far off as she was: then the throttle is the helm's, and the captain's is what was asked. */
	bool IsRounding() const { return HelmPlace.Kind == EHelmPlace::Side && !HelmPlace.bRuns && !HelmPlace.bStrong; }
	/** Seconds since we began to break off; less than none when we do not. And whether she is round and under way. */
	float BreakFor = -1.f; bool bBreakAway = false, bBreakWarps = true; double BreakShare = 1.0;
	void TickBreakOff(float DeltaTime);
	mutable TWeakObjectPtr<AActor> AtUs; mutable uint64 AtUsSeen = 0;
public:
	void HelmSays(const FString& Text) const;
private:
	/** The height that she keeps over the ground, or is on her way to. */
	bool bKeepsHeight = false, bHeightThere = false, bHeightCanyon = false;
	/** The lowest that she has been on her way down, and for how long she has come no lower: on a slope her hull is down before her middle is. */
	double HeightLeast = 0.0; float HeightHeld = 0.f;
	/** We have run into something, and the throttle was shut for that. */
	bool bStruck = false;
	double HeightCm = 0.0;
	FVector HelmHand = FVector::ZeroVector;
	void TickHeight(float DeltaTime);
	double AutopilotStandoffCm = 0.0;
	/** The standoff is what becomes the thing that we go to, and nobody has asked for another: what it is may come out on the way. */
	bool bStandoffByKind = false;
	/** It is for something that was on no chart, and may turn out to be nothing, or go. */
	bool bLegForFind = false;
	double ImpulseStandoffKm(const struct FNavObject& To) const;
	float AutopilotSeconds = 5.f;
	bool bAutopilotWarpEngaged = false;
	/** The autopilot itself dropped out of warp (at the standoff), as against the governor or the player. */
	bool bAutopilotDropped = false;
	/** This leg has had the warp drive engaged, charging included: its throttle since is the autopilot's. */
	bool bAutopilotWasAtWarp = false;
	FVector2D AutopilotPrevError = FVector2D::ZeroVector;
	float AutopilotLogTimer = 0.f;
	/** The factor a warp leg cruises at, picked when the leg begins (0 = not yet). */
	float AutopilotCruiseFactor = 0.f;
	/** Real seconds a warp leg should take at the clock's scale the autopilot drives. */
	float AutopilotRealSeconds = 60.f;
	/** The leg's planned scale and the remaining distances where the scale starts coming down and reaches x1
	 *  (set at the first frame at warp; 0 = not yet). */
	float AutopilotScale0 = 0.f;
	double AutopilotRampCm = 0.0, AutopilotOneCm = 0.0;
	/** Bodies and stations the clock's hold weighs, refreshed every half second. */
	struct FClockBody { TWeakObjectPtr<AActor> Actor; double RadiusCm = 0.0; FString Name; };
	TArray<FClockBody> ClockBodies;
	float ClockScanTimer = 0.f;
	/** On her way out round a world that is between her and her mark, and so a long way under the speed of the leg. */
	bool bAutopilotClimb = false;
	/** The way that a ship has on her: none, for one beside us in company, who goes as we go and says only how she moves by us. */
	static FVector WayOf(const AActor* Other);
	/** What the situation allows the game clock this frame (docs/time-design.md). */
	void TickClock(float DeltaTime);
	/** Finds the station whose harbour the craft is in, if any, for the clock, the drive and the helm's readout. */
	void TickHarbour(float DeltaTime);
	TArray<TWeakObjectPtr<class ASpaceStation>> HarbourStations;
	float HarbourScanTimer = 0.f;
	/** Real seconds since she last moved, or was steered, in a harbour: the clock is held a while past it. */
	float HarbourStill = 0.f;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> StarSphereMID;
	float StarFieldFade = 1.f;
	void TickAutopilot(float DeltaTime);
	FVector2D DebugLook = FVector2D::ZeroVector;
	float DebugLookTime = 0.f;
	/** `ship plan draw <secs> [hide]`: the plan's skeleton (every bay, room, lift shaft and each deck's hull
	 *  outline) as debug lines for a while, the hull hidden meanwhile when asked, for checking the plan's fit. */
	float PlanDrawTime = 0.f;
	bool bPlanDrawHidden = false;
	void DrawPlanSkeleton() const;
	float DebugVertical = 0.f;
	float DebugVerticalTime = 0.f;
	FVector DebugThrust = FVector::ZeroVector;
	float DebugThrustTime = 0.f;
	TArray<FVector> HullVerts;
	TArray<FVector> HullNormals;
	TArray<uint32> HullTris;
};
