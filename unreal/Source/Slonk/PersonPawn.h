// Slonk - a crew member on foot: walks on worlds under their own gravity, flies a thruster pack in space and
// stands on the hulls with magnetic boots.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "ShipInterior.h"
#include "PersonPawn.generated.h"

class UCapsuleComponent;
class UPointLightComponent;
class UDynamicMeshComponent;
class USkeletalMeshComponent;
class USkeletalMesh;
class UBlendSpace;
class UAnimSequence;
class UAnimationAsset;
class UTexture;
class USpringArmComponent;
class UCameraComponent;
class UMaterialInstanceDynamic;
class URcsThrusterComponent;
class APlanetBody;
class AStarshipPawn;

/** Whose motion the person shares. */
UENUM(BlueprintType)
enum class EPersonFrame : uint8
{
	/** Nothing near: inertial, the thruster pack is the only way about. */
	Free,
	/** Within a world's reach: carried round with its spin, pulled by its gravity, the ground is the floor. */
	Ground,
	/** On or beside a craft: positions are kept in the craft's frame so a parked ship is solid ground. */
	Hull,
	/** Aboard, inside the ship: the deck is the floor, the walls stop you, the craft's frame is the world. */
	Deck
};

UENUM(BlueprintType)
enum class EPersonCamera : uint8
{
	Third,
	Helmet
};

/**
 * Kinematic, like the ships: the pawn integrates its own velocity and moves its root. Standing on a world it
 * walks on the analytic height field (the terrain meshes carry no collision); on a hull it traces the Boots
 * channel against the craft's complex collision and keeps its transform in the craft's frame between ticks;
 * floating it flies the pack with the ship's thruster controls. Gravity is the world's own, from its radius and
 * mean density, so a jump on a small moon goes a long way.
 */
UCLASS()
class SLONK_API APersonPawn : public APawn
{
	GENERATED_BODY()

public:
	APersonPawn();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;

	/** Step out of a craft at Airlock (a standing transform: Z up along the surface). HullOf is the craft whose
	 *  hull the boots start on (null to start on the ground or in the open). */
	void BeginEVA(AStarshipPawn* FromCraft, const FTransform& Airlock, AStarshipPawn* HullOf);

	/** F: back aboard, when on the craft's hull or within BoardRangeCm of its airlock. */
	UFUNCTION(BlueprintCallable, Category = "Person") bool RequestBoard();
	/** F, in general: aboard it uses what you stand at (the chair, a turbolift, the pad, the shuttle, a console);
	 *  beamed down it beams you up; otherwise it boards. */
	UFUNCTION(BlueprintCallable, Category = "Person") bool Use();
	/** What F would do now, for the HUD ("F  sit down"), or empty. */
	FString UseHint() const;
	/** Stand aboard the ship in one of its rooms: feet at the given world transform (Z up), the ship's frame from now on. */
	void PlaceAboard(AStarshipPawn* Ship, EShipRoom InRoom, const FTransform& FeetWorld);
	/** The same, in any of the ship's places by index (the plan's corridors and rooms, the turbolift's car). */
	void PlaceAboard(AStarshipPawn* Ship, int32 PlaceIndex, const FTransform& FeetWorld);
	bool IsAboard() const { return Frame == EPersonFrame::Deck; }
	EShipRoom GetRoom() const { return Room; }
	int32 GetPlace() const { return Place; }
	/** The ship moves the person's place as their feet cross into another (AStarshipPawn::PersonMoved). */
	void SetPlace(int32 InPlace, EShipRoom Kind) { Place = InPlace; Room = Kind; }
	/** The place underfoot by name, and its deck, for the HUD. */
	FString PlaceName() const;
	FString PlaceDeck() const;
	/** The trace channel hulls, decks and buildings block for the boots ("Boots" in DefaultEngine.ini). */
	static constexpr ECollisionChannel BootsChannel = ECC_GameTraceChannel1;
	/** Feet on the floor: the root is HalfHeightCm up the body's axis. */
	FVector FeetLocation() const;
	/** Our transform in the craft's frame while on its hull or its decks (kept between ticks, so it is a frame
	 *  behind nothing: the ship at warp moves a planet's width between one tick and the next). */
	const FTransform& GetHullLocal() const { return HullLocal; }
	FVector FeetInCraft() const { return HullLocal.TransformPosition(FVector(0.0, 0.0, -HalfHeightCm)); }
	/** For filmed runs (the ship's `walk lift|use`): turn toward a point on the deck, in the craft's frame, and walk
	 *  there at a walk, through the same steps and walls as the player's own; stops on arriving, or after 30 s. */
	void ScriptWalkTo(const FVector& CraftTarget) { ScriptWalkTarget = CraftTarget; ScriptWalkTime = 0.f; bScriptWalk = true; }
	bool IsScriptWalking() const { return bScriptWalk; }
	UFUNCTION(BlueprintPure, Category = "Person") bool CanBoard() const;
	UFUNCTION(BlueprintPure, Category = "Person") double DistanceToAirlock() const;

	/** Console: `away <command>` (the same commands as DebugCommand). */
	UFUNCTION(Exec) void Away(const FString& Command);

	/** Remote-control hook, as the ship's: move <fwd> <right> <s> | vert <up> <s> | steer <pitch> <yaw> <roll> <s> |
	 *  look <yaw> <pitch> | jump | boots on|off | brake | camera third|helmet | sprint on|off | board */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Debug") FString DebugCommand;

	// ---- Per-frame input (consumed each tick) ----
	void SetMoveInput(float Forward, float Right) { MoveInput = FVector2D(FMath::Clamp(Forward, -1.f, 1.f), FMath::Clamp(Right, -1.f, 1.f)); }
	void SetVerticalInput(float Up) { VerticalInput = FMath::Clamp(Up, -1.f, 1.f); }
	/** Turn keys: yaw on the ground, roll in free flight. */
	void SetTurnInput(float Turn) { TurnInput = FMath::Clamp(Turn, -1.f, 1.f); }
	/** Mouse: turns the body and raises the eyes; in free flight it pitches and yaws the whole person. */
	void AddLookInput(float YawDegrees, float PitchDegrees);
	void SetSprint(bool bOn) { bSprint = bOn; }
	void SetFreeLook(bool bOn) { bFreeLook = bOn; }
	void Jump();
	void ToggleBoots();
	/** X: the pack kills relative motion until stopped, or until a jet is asked for. */
	void Brake() { bBraking = true; }
	void CycleCamera();
	void ResetCamera();
	void SetCameraMode(EPersonCamera Mode);
	void AdjustZoom(float Steps);
	EPersonCamera GetCameraMode() const { return CameraMode; }
	/** The figure: the UE5 mannequin, dressed by the crew material, for anything that samples or follows the body. */
	USkeletalMeshComponent* GetFigure() const { return bSuitWorn && PressureSuit ? PressureSuit.Get() : Figure.Get(); }
	/** Outside the ship the figure wears the suit and helmet; aboard, the uniform. */
	bool WearsSuit() const { return Frame != EPersonFrame::Deck; }
	/**
	 * The transporter's hold on the body: Glow 0..1 swaps the suit for the blue shimmer glow (0 restores the suit),
	 * Dissolve 0..1 hides the figure part by part, legs first and the visor last (0 shows it all again).
	 */
	void SetTransportState(float Glow, float Dissolve);
	bool IsFreeLooking() const { return bFreeLook; }

	// ---- State (for the HUD) ----
	UPROPERTY(BlueprintReadOnly, Category = "Person") EPersonFrame Frame = EPersonFrame::Free;
	/** Feet on a surface: the ground, or a hull with the boots holding. */
	UPROPERTY(BlueprintReadOnly, Category = "Person") bool bGrounded = false;
	UPROPERTY(BlueprintReadOnly, Category = "Person") bool bBootsArmed = true;
	/** Velocity relative to the frame (cm/s). */
	UPROPERTY(BlueprintReadOnly, Category = "Person") FVector Velocity = FVector::ZeroVector;
	/** Height of the feet above the ground, cm; negative without a world near. */
	UPROPERTY(BlueprintReadOnly, Category = "Person") double AltitudeCm = -1.0;
	/** Local gravity, cm/s^2 (0 in the open). */
	UPROPERTY(BlueprintReadOnly, Category = "Person") double GravityCmS2 = 0.0;
	/** Peak height of the last jump, cm (for the HUD's sense of the gravity). */
	UPROPERTY(BlueprintReadOnly, Category = "Person") double LastJumpHeightCm = 0.0;
	/** The craft we came from, and the one the boots are on or near. */
	UPROPERTY(BlueprintReadOnly, Category = "Person") TWeakObjectPtr<AStarshipPawn> Craft;
	UPROPERTY(BlueprintReadOnly, Category = "Person") TWeakObjectPtr<AStarshipPawn> HullCraft;
	UPROPERTY(BlueprintReadOnly, Category = "Person") TWeakObjectPtr<APlanetBody> GroundPlanet;
	/** The kind of place we stand in while aboard, and the place itself (an index into the ship's interior). */
	UPROPERTY(BlueprintReadOnly, Category = "Person") EShipRoom Room = EShipRoom::Count;
	int32 Place = INDEX_NONE;
	/** Put down by the transporter: F beams back up while the ship is in range. */
	UPROPERTY(BlueprintReadOnly, Category = "Person") bool bBeamedDown = false;
	FString FrameDescription() const;

	// ---- Tunables ----
	UPROPERTY(EditAnywhere, Category = "Person|Walk") float WalkSpeedCm = 200.f;
	UPROPERTY(EditAnywhere, Category = "Person|Walk") float RunSpeedCm = 500.f;
	UPROPERTY(EditAnywhere, Category = "Person|Walk") float WalkAccelCm = 900.f;
	/** Take-off speed of a jump (cm/s): half a metre on Earth, three on a small moon. */
	UPROPERTY(EditAnywhere, Category = "Person|Walk") float JumpSpeedCm = 320.f;
	/** Steepest slope the legs will climb, degrees. */
	UPROPERTY(EditAnywhere, Category = "Person|Walk") float MaxSlopeDeg = 50.f;
	/** Thruster pack: acceleration and top speed relative to the frame (cm/s^2, cm/s). */
	UPROPERTY(EditAnywhere, Category = "Person|Pack") float JetAccelCm = 250.f;
	UPROPERTY(EditAnywhere, Category = "Person|Pack") float JetMaxSpeedCm = 2500.f;
	/** Attitude rates in free flight, deg/s, and how quickly they answer (1/s). */
	UPROPERTY(EditAnywhere, Category = "Person|Pack") float TurnRateDeg = 90.f;
	UPROPERTY(EditAnywhere, Category = "Person|Pack") float TurnResponse = 6.f;
	/** X: the pack kills relative motion at this rate (1/s). */
	UPROPERTY(EditAnywhere, Category = "Person|Pack") float BrakeRate = 3.f;
	/** Push-off speed when jumping free of a hull (cm/s). */
	UPROPERTY(EditAnywhere, Category = "Person|Boots") float PushOffSpeedCm = 150.f;
	/** How far the boots reach for a hull below the feet (cm), and how high a step they take. */
	UPROPERTY(EditAnywhere, Category = "Person|Boots") float BootReachCm = 110.f;
	UPROPERTY(EditAnywhere, Category = "Person|Boots") float StepUpCm = 50.f;
	/** The boot lamps' colour and light (candela) while holding a hull and while only armed. */
	UPROPERTY(EditAnywhere, Category = "Person|Boots") FLinearColor BootLightColor = FLinearColor(0.3f, 0.8f, 1.f);
	UPROPERTY(EditAnywhere, Category = "Person|Boots") float BootLightHolding = 16.f;
	UPROPERTY(EditAnywhere, Category = "Person|Boots") float BootLightArmed = 4.f;
	/** Boarding reach from the airlock, cm. */
	UPROPERTY(EditAnywhere, Category = "Person") float BoardRangeCm = 1000.f;
	// ---- The figure ----
	/** The Game Animation Sample's mannequin and clips (its skeleton is the UEFN one, so the set goes together). */
	UPROPERTY(EditAnywhere, Category = "Person|Figure") TSoftObjectPtr<USkeletalMesh> FigureMesh;
	/** The mannequin's own maps, when its material keeps them to itself. */
	UPROPERTY(EditAnywhere, Category = "Person|Figure") TSoftObjectPtr<UTexture> FigureBaseMap;
	UPROPERTY(EditAnywhere, Category = "Person|Figure") TSoftObjectPtr<UTexture> FigureNormalMap;
	/** Idle / walk / run loops by direction (x, degrees) and speed (y, cm/s). */
	UPROPERTY(EditAnywhere, Category = "Person|Figure") TSoftObjectPtr<UBlendSpace> LocomotionBlend;
	UPROPERTY(EditAnywhere, Category = "Person|Figure") TSoftObjectPtr<UAnimSequence> JumpAnim;
	UPROPERTY(EditAnywhere, Category = "Person|Figure") TSoftObjectPtr<UAnimSequence> FallAnim;
	UPROPERTY(EditAnywhere, Category = "Person|Figure") TSoftObjectPtr<UAnimSequence> LandAnim;
	UPROPERTY(EditAnywhere, Category = "Person|Figure") TSoftObjectPtr<UAnimSequence> LandMovingAnim;
	/** Idle breaks, played now and then while standing; turns in place by angle (45, 90, 135, 180: left then right). */
	UPROPERTY(EditAnywhere, Category = "Person|Figure") TArray<TSoftObjectPtr<UAnimSequence>> IdleBreaks;
	UPROPERTY(EditAnywhere, Category = "Person|Figure") TArray<TSoftObjectPtr<UAnimSequence>> TurnAnims;
	/** Starts and stops (walk, run): the first part of each clip covers the step into and out of the loop. */
	UPROPERTY(EditAnywhere, Category = "Person|Figure") TSoftObjectPtr<UAnimSequence> WalkStartAnim;
	UPROPERTY(EditAnywhere, Category = "Person|Figure") TSoftObjectPtr<UAnimSequence> RunStartAnim;
	UPROPERTY(EditAnywhere, Category = "Person|Figure") TSoftObjectPtr<UAnimSequence> WalkStopAnim;
	UPROPERTY(EditAnywhere, Category = "Person|Figure") TSoftObjectPtr<UAnimSequence> RunStopAnim;
	/** Play the sample's step-into and step-out-of-the-walk clips at a start and a stop. They are forward clips, and the
	 *  single-node player cannot cross-fade them into the loop, so by default the blend space alone carries the start
	 *  and stop (its idle sample at speed 0 and its input smoothing), in whatever direction. Motion matching's job later. */
	UPROPERTY(EditAnywhere, Category = "Person|Figure") bool bStepIntoWalk = false;
	/** How much of a start or stop clip plays before the loop takes over (s), and how often the idle breaks (s, min..max). */
	UPROPERTY(EditAnywhere, Category = "Person|Figure") float StartClipSeconds = 0.5f;
	UPROPERTY(EditAnywhere, Category = "Person|Figure") float StopClipSeconds = 0.7f;
	UPROPERTY(EditAnywhere, Category = "Person|Figure") FVector2D IdleBreakEvery = FVector2D(9.f, 18.f);
	/** Standing, the feet stay planted while the body turns up to this far; past it a turn-in-place clip plays. */
	UPROPERTY(EditAnywhere, Category = "Person|Figure") float TurnInPlaceDeg = 40.f;
	/** M_Crew: the mannequin's maps coloured by rest-pose height; Glow and Dissolve for the transporter. */
	UPROPERTY(EditAnywhere, Category = "Person|Figure") TSoftObjectPtr<UMaterialInterface> CrewMaterial;
	/** The uniform aboard (The Wrath of Khan's maroon jacket over black), the suit outside, the skin. */
	UPROPERTY(EditAnywhere, Category = "Person|Figure") FLinearColor UniformTorso = FLinearColor(0.36f, 0.05f, 0.07f);
	UPROPERTY(EditAnywhere, Category = "Person|Figure") FLinearColor UniformLegs = FLinearColor(0.03f, 0.03f, 0.035f);
	UPROPERTY(EditAnywhere, Category = "Person|Figure") FLinearColor SuitColor = FLinearColor(0.85f, 0.85f, 0.88f);
	UPROPERTY(EditAnywhere, Category = "Person|Figure") FLinearColor SuitTrim = FLinearColor(0.22f, 0.23f, 0.27f);
	UPROPERTY(EditAnywhere, Category = "Person|Figure") FLinearColor SkinColor = FLinearColor(0.72f, 0.52f, 0.42f);
	UPROPERTY(EditAnywhere, Category = "Person|Figure") FLinearColor HairColor = FLinearColor(0.09f, 0.06f, 0.045f);
	/** The head's centre over the feet in the rest pose (cm): where the helmet sits. */
	UPROPERTY(EditAnywhere, Category = "Person|Figure") float HeadHeightCm = 166.f;
	UPROPERTY(EditAnywhere, Category = "Person|Camera") float ThirdPersonDistanceCm = 380.f;
	UPROPERTY(EditAnywhere, Category = "Person|Camera") float ThirdPersonFOV = 90.f;
	UPROPERTY(EditAnywhere, Category = "Person|Camera") float HelmetFOV = 100.f;

	/** Half the capsule height: the root sits this far above the feet (cm). */
	static constexpr float HalfHeightCm = 90.f;
	static constexpr float EyeHeightCm = 74.f; // above the root

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<UCapsuleComponent> Body;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<USkeletalMeshComponent> Figure;
	/** The EVA helmet with its visor, following the figure's head while the suit is worn. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<UDynamicMeshComponent> Helmet;
	/** The magnetic boots' lamps: a small blue light at each foot, bright while the boots hold a hull, dim when armed. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<UPointLightComponent> BootLightL;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<UPointLightComponent> BootLightR;
	/** A dark cap for hair, over the mannequin's crown while the helmet is off. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<UDynamicMeshComponent> Hair;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<USpringArmComponent> CameraArm;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<UCameraComponent> ThirdCamera;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<UCameraComponent> HelmetCamera;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<URcsThrusterComponent> Jets;

private:
	void BuildFigure();
	void UpdateFigure(float DeltaTime);
	void UpdateCamera(float DeltaTime);
	void ProcessDebugCommand();
	void Message(const FString& Text, FColor Color, float Seconds = 6.f) const;

	void FindWorld();
	void CarryWithWorld(float DeltaTime);
	void TickWalking(float DeltaTime);
	void TickHull(float DeltaTime);
	void TickDeck(float DeltaTime);
	void TickFloating(float DeltaTime);
	/** Integrate the pack and gravity for one tick of floating; returns the new location. */
	FVector IntegrateFloating(float DeltaTime, const FVector& Up, bool bFeetDown);
	/** Boots armed and a hull within reach: plant the feet on it. */
	bool TryStick(bool bAhead = true);
	bool TraceBoots(const FVector& Start, const FVector& End, FHitResult& Hit) const;
	/** Anything the boots channel blocks: a hull or a building. */
	bool TraceSolid(const FVector& Start, const FVector& End, FHitResult& Hit) const;
	void SetFrame(EPersonFrame NewFrame);
	void StandOn(const FVector& Feet, const FVector& Normal, bool bSnapUp);
	FVector CraftVelocity(const AStarshipPawn* C) const;
	double SurfaceRadiusAt(const FVector& WorldPos) const;

	FVector2D MoveInput = FVector2D::ZeroVector;
	float VerticalInput = 0.f;
	float TurnInput = 0.f;
	FVector2D LookDelta = FVector2D::ZeroVector;
	bool bSprint = false;
	bool bDebugSprint = false; // the harness's sprint, held until "sprint off"
	bool bFreeLook = false;
	bool bBraking = false;
	bool bJumpQueued = false;
	FVector2D FreeLookAngles = FVector2D::ZeroVector;
	float LookPitch = 0.f;
	float Zoom = 1.f;
	bool bFigureShown = true;
	EPersonCamera CameraMode = EPersonCamera::Third;
	EPersonCamera CameraBeforeDeck = EPersonCamera::Third;
	FRotator TurnRates = FRotator::ZeroRotator;

	/** The person's transform in the hull craft's frame, kept between ticks while Frame == Hull. */
	FTransform HullLocal;
	float StickGrace = 0.f;
	/** The ground planet's rotation when we last rode it: the carry follows the world's actual turn since then. */
	TWeakObjectPtr<APlanetBody> CarryPlanet;
	FQuat CarryPlanetQuat = FQuat::Identity;
	float WalkPhase = 0.f;
	float Stride = 0.f;
	float Limber = 0.f;      // 0 standing, 1 floating (limbs loose)
	double JumpStartRadius = 0.0;
	FVector LastJetDemand = FVector::ZeroVector;
	FVector LastTorqueDemand = FVector::ZeroVector;

	TArray<TWeakObjectPtr<APlanetBody>> Planets;
	float PlanetScanTimer = 0.f;

	// Debug drives (seconds remaining).
	FVector2D DebugMove = FVector2D::ZeroVector; float DebugMoveTime = 0.f;
	float DebugVertical = 0.f; float DebugVerticalTime = 0.f;
	FVector DebugSteer = FVector::ZeroVector; float DebugSteerTime = 0.f;
	FVector2D DebugLook = FVector2D::ZeroVector; float DebugLookTime = 0.f;
	/** A scripted walk aboard (ScriptWalkTo): the point in the craft's frame, and how long it has been going. */
	bool bScriptWalk = false;
	FVector ScriptWalkTarget = FVector::ZeroVector;
	float ScriptWalkTime = 0.f;
	void TickScriptWalk(float DeltaTime);

	/** The crew material per slot (head and legs, torso), each with its own mannequin maps. */
	UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> CrewMIDs;
	UPROPERTY() TObjectPtr<USkeletalMeshComponent> PressureSuit;
	UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> SuitMIDs;
	UPROPERTY(EditAnywhere, Category = "Person|Figure") TSoftObjectPtr<USkeletalMesh> PressureSuitMesh;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> TrimMID;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> HairMID;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> VisorMID;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> TransportMID;
	bool bIntegratedCrew = false;
	bool bTransportGlow = false;
	float TransportDissolve = 0.f;
	enum class EFigureAnim : uint8 { Locomotion, Start, Stop, IdleBreak, Turn, Jump, Fall, Land };
	EFigureAnim FigureAnim = EFigureAnim::Locomotion;
	float OneShotLeft = 0.f;
	bool bWasGrounded = true;
	float LastSpeed = 0.f;
	float IdleSeconds = 0.f;
	float NextIdleBreak = 12.f;
	/** The heading the planted feet point along while standing (degrees of actor yaw), and the figure's offset from the body. */
	float StandYaw = 0.f;
	float FigureYawOffset = 0.f;
	float TurnUnwind = 0.f;
	float TurnSeconds = 1.f;
	FVector LastFigureLocation = FVector::ZeroVector;
	bool bSuitWorn = false;
	/** Colours and helmet for the frame: the uniform aboard, the suit outside. */
	void ApplyUniform();
	void ApplyFigureVisibility();
	void PlayFigure(EFigureAnim Anim, UAnimationAsset* Asset = nullptr, float Seconds = 0.f);
};
