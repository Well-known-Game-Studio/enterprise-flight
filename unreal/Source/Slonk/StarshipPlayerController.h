// Slonk - Enhanced Input player controller for the starship. Builds its own input assets if none are assigned.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "InputActionValue.h"
#include "Orders.h"
#include "StarshipPlayerController.generated.h"

class UInputAction;
class UInputMappingContext;
class AStarshipPawn;
class APersonPawn;

UCLASS()
class SLONK_API AStarshipPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	AStarshipPlayerController();

	virtual void BeginPlay() override;
	virtual void SetupInputComponent() override;
	virtual void OnPossess(APawn* InPawn) override;
	virtual void PlayerTick(float DeltaTime) override;
	/** Temporal super resolution near a world's ground, where its fine detail and its lighting on a turning world want
	 *  it, and the project's TAA elsewhere, where TSR costs GPU time for nothing to see (slonk.AA.GroundTSR). Checked
	 *  twice a second. */
	void UpdateGroundAntiAliasing(float DeltaTime);
	float AACheckIn = 0.f;
	/** The method the project set (r.AntiAliasingMethod as found), and whether the view is near the ground. */
	int32 AASaved = -1;
	bool bGroundAA = false;

	// ---- Tuning ----

	/** Mouse pixels -> virtual stick deflection. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input|Mouse")
	float MouseSensitivity = 0.06f;

	/** How fast the virtual stick recentres when the mouse stops (1/s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input|Mouse")
	float MouseReturnRate = 5.f;

	/** Mouse forward = nose down when true (aircraft style). Default: mouse forward = nose up. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input|Mouse")
	bool bInvertMousePitch = false;

	/** Degrees of camera free-look per mouse pixel. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input|Mouse")
	float MouseLookSensitivity = 0.15f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input|Gamepad")
	bool bInvertStickPitch = false;

	/** Degrees per second of camera free-look at full right-stick deflection. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input|Gamepad")
	float StickLookRate = 120.f;

	/** Throttle change per second while holding W/S. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input")
	float ThrottleRate = 0.5f;

	/** Throttle change per mouse-wheel notch. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input")
	float ThrottleWheelStep = 0.05f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input")
	float WarpFactorStep = 0.5f;

	/** Optional authored mapping context. If null, a default keyboard/mouse/gamepad context is generated at runtime. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input")
	TObjectPtr<UInputMappingContext> MappingContext;

	// ---- Actions (generated if unset) ----

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input|Actions") TObjectPtr<UInputAction> IA_SteerMouse;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input|Actions") TObjectPtr<UInputAction> IA_SteerStick;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input|Actions") TObjectPtr<UInputAction> IA_LookStick;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input|Actions") TObjectPtr<UInputAction> IA_Roll;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input|Actions") TObjectPtr<UInputAction> IA_YawKeys;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input|Actions") TObjectPtr<UInputAction> IA_Throttle;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input|Actions") TObjectPtr<UInputAction> IA_ThrottleWheel;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input|Actions") TObjectPtr<UInputAction> IA_Impulse1;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input|Actions") TObjectPtr<UInputAction> IA_Impulse2;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input|Actions") TObjectPtr<UInputAction> IA_Impulse3;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input|Actions") TObjectPtr<UInputAction> IA_Impulse4;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input|Actions") TObjectPtr<UInputAction> IA_AllStop;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input|Actions") TObjectPtr<UInputAction> IA_Reverse;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input|Actions") TObjectPtr<UInputAction> IA_WarpToggle;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input|Actions") TObjectPtr<UInputAction> IA_WarpUp;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input|Actions") TObjectPtr<UInputAction> IA_WarpDown;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input|Actions") TObjectPtr<UInputAction> IA_TimeUp;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input|Actions") TObjectPtr<UInputAction> IA_TimeDown;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input|Actions") TObjectPtr<UInputAction> IA_FirePhasers;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input|Actions") TObjectPtr<UInputAction> IA_FireTorpedo;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input|Actions") TObjectPtr<UInputAction> IA_CycleTarget;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input|Actions") TObjectPtr<UInputAction> IA_ClearTarget;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input|Actions") TObjectPtr<UInputAction> IA_CycleCamera;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input|Actions") TObjectPtr<UInputAction> IA_FreeLook;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input|Actions") TObjectPtr<UInputAction> IA_ResetCamera;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input|Actions") TObjectPtr<UInputAction> IA_ToggleHUD;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input|Actions") TObjectPtr<UInputAction> IA_ToggleHelp;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input|Actions") TObjectPtr<UInputAction> IA_ToggleNavMarkers;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input|Actions") TObjectPtr<UInputAction> IA_ToggleMinimap;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input|Actions") TObjectPtr<UInputAction> IA_CycleNavTarget;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input|Actions") TObjectPtr<UInputAction> IA_ClearNavTarget;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input|Actions") TObjectPtr<UInputAction> IA_JumpToNavTarget;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input|Actions") TObjectPtr<UInputAction> IA_ToggleWarpVisuals;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input|Actions") TObjectPtr<UInputAction> IA_Vertical;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input|Actions") TObjectPtr<UInputAction> IA_OrbitHold;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input|Actions") TObjectPtr<UInputAction> IA_TractorBeam;
	/** Held to give an order by voice, or only touched before one. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input|Actions") TObjectPtr<UInputAction> IA_Voice;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input|Actions") TObjectPtr<UInputAction> IA_ThrusterFore;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input|Actions") TObjectPtr<UInputAction> IA_ThrusterSide;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input|Actions") TObjectPtr<UInputAction> IA_CycleNavFilter;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input|Actions") TObjectPtr<UInputAction> IA_Autopilot;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input|Actions") TObjectPtr<UInputAction> IA_Shuttle;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input|Actions") TObjectPtr<UInputAction> IA_Scan;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input|Actions") TObjectPtr<UInputAction> IA_Sweep;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input|Actions") TObjectPtr<UInputAction> IA_ScienceLog;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input|Actions") TObjectPtr<UInputAction> IA_Menu;
	/** , and . : the Engineering and Tactical panels. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input|Actions") TObjectPtr<UInputAction> IA_Engineering;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input|Actions") TObjectPtr<UInputAction> IA_Tactical;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input|Actions") TObjectPtr<UInputAction> IA_Hail;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input|Actions") TObjectPtr<UInputAction> IA_Medical;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input|Actions") TObjectPtr<UInputAction> IA_Crew;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input|Actions") TObjectPtr<UInputAction> IA_Msd;
	/** - : the missions board. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input|Actions") TObjectPtr<UInputAction> IA_Missions;
	/** 5 6 7: condition green, yellow alert, red alert. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input|Actions") TObjectPtr<UInputAction> IA_AlertGreen;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input|Actions") TObjectPtr<UInputAction> IA_AlertYellow;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input|Actions") TObjectPtr<UInputAction> IA_AlertRed;
	/** F: step outside the craft, or board it again. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input|Actions") TObjectPtr<UInputAction> IA_Away;
	/** Shift: run (on foot). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input|Actions") TObjectPtr<UInputAction> IA_Sprint;
	/** Mouse degrees per pixel when a person looks round. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input|Mouse") float PersonLookSensitivity = 0.12f;

	/** The CommonUI layer: LCARS menus and popups. */
	class USlonkUIRoot* GetUIRoot() const { return UIRoot; }

	// ---- The mouse as a pointer (PointerLayer.h sends what it does here; places are in the view's pixels)

	/** The setting, for whoever flies a ship: on foot the mouse looks round, as ever. */
	bool WantsPointer() const;
	/** The left button picks: a thing, and what can be ordered of it opens beside it; empty space, and the helm turns there. Held,
	 *  the right button steers (the left one then fires the phasers) and the middle one looks round (the wheel then zooms).
	 *  Again: it is the second of two in one place, quick after each other. */
	void PointerPress(const FKey& Button, const FVector2D& At, bool bAgain = false);
	void PointerMove(const FVector2D& At, const FVector2D& By);
	void PointerRelease(const FKey& Button, const FVector2D& At);
	void PointerWheel(float Notches);
	/** It has left the view; and it has been taken from us with a button held. */
	void PointerGone() { if (bPointerStays) { return; } Pointed = nullptr; PointedGlass = INDEX_NONE; bPointerIn = false; }
	void PointerLetGo();
	/** Held to steer or to look: it is not shown. */
	bool IsPointerHeld() const { return bSteerHeld || bLookHeld; }
	/** How far the mouse has gone since the last frame: to steer by, and to look round by. */
	FVector2D GoneToSteer() const { return MouseDeltaThisFrame; }
	FVector2D GoneToLook() const { return LookDeltaThisFrame; }
	/** What is under it. */
	AActor* GetPointed() const { return Pointed.Get(); }
	/** ...or one of the bridge's displays (UConsoleScreens::Places). */
	int32 GetPointedGlass() const { return PointedGlass; }
	/** A click where the pointer is on one of them does something. */
	bool DoesGlassTake() const { return bGlassTakes; }
	/** What a click does (for the console and the tests as well): on a thing, or on the empty view. */
	void PickAt(const FVector2D& At);
	/** A click on a display of the bridge: from the chair the captain leans to it; then what is on it can be clicked as on the corner display, and next to that they sit back (or are asked what else is to be on the main viewer). */
	void PickGlass(int32 Which, const FVector2f& On, const FVector2D& At);
	/** What can be ordered of it, opened at a place in the view; with none given, beside the corner display. */
	void OpenListOf(AActor* Thing, const FVector2D* At = nullptr);
	/** What the bridge asks the captain about, with the answers there are to it, in the middle of the screen. */
	void OfferOrders(const FString& Title, const TArray<SlonkOrders::FOrder>& Orders);
	/** "pointer click 0.5 0.4 [right]", "pointer move 0.2 0.3", "pointer drag 0.5 0.5 200 0 right", "pointer pick Vulcan": the mouse's own
	 *  events, at a place in the window (from 0 to 1), as if it had been moved and pressed. What there is to say against it. */
	FString PointerCommand(const TArray<FString>& Args);
	/** Orders by voice: what listens for them. */
	class UCaptainsVoice* GetVoice() const { return Voice; }
	/** So far that a press is a drag and no click (pixels). */
	static constexpr double ClickSlack = 8.0;
	UPROPERTY() TObjectPtr<class USlonkUIRoot> UIRoot;
	void TickPointer();
	TWeakObjectPtr<AActor> Pointed;
	int32 PointedGlass = INDEX_NONE;
	bool bGlassTakes = false;
	/** A display was being read a frame ago. */
	bool bWasReading = false;
	/** The console has put it where it is, and there it stays until the console says otherwise: the one on the desk is somewhere else. */
	bool bPointerStays = false;
	FVector2D PointerAt = FVector2D::ZeroVector, PressedAt = FVector2D::ZeroVector;
	bool bPointerIn = false, bPressed = false, bSteerHeld = false, bLookHeld = false, bMenuWas = false;
	/** The phasers are firing by its left button: it stops those, and not what somebody else has begun. */
	bool bTrigger = false;
	void LetGoTrigger() { if (bTrigger) { bTrigger = false; OnFirePhasersCompleted(); } }
	/** Whose phasers were started, by the mouse or by a key: whoever gets up from the chair with the trigger held still lets go of those. */
	TWeakObjectPtr<class UStarshipWeaponsComponent> Firing;
	/** When the window was last come back to: the click that did it is no order. */
	double CameBackAt = -1.0;

	UFUNCTION(BlueprintPure, Category = "Starship|Input")
	FVector2D GetVirtualStick() const { return MouseStick; }

protected:
	void CreateDefaultInputAssets();
	AStarshipPawn* GetStarship() const;
	APersonPawn* GetPerson() const;
	void PersonTick(float DeltaTime);

	// Handlers
	void OnSteerMouse(const FInputActionValue& Value);
	void OnSteerStick(const FInputActionValue& Value);
	void OnSteerStickReleased(const FInputActionValue& Value);
	void OnLookStick(const FInputActionValue& Value);
	void OnRoll(const FInputActionValue& Value);
	void OnRollReleased(const FInputActionValue& Value);
	void OnYawKeys(const FInputActionValue& Value);
	void OnYawKeysReleased(const FInputActionValue& Value);
	void OnThrottle(const FInputActionValue& Value);
	void OnThrottleWheel(const FInputActionValue& Value);
	void OnImpulse1();
	void OnImpulse2();
	void OnImpulse3();
	void OnImpulse4();
	void OnAllStop();
	void OnReverse();
	void OnWarpToggle();
	void OnWarpUp();
	void OnWarpDown();
	void OnTimeUp();
	void OnTimeDown();
	void OnFireKeyStarted();
	void OnFireKeyCompleted();
	bool bFireKey = false;
	void OnFirePhasersStarted();
	void OnFirePhasersCompleted();
	void OnFireTorpedo();
	void OnCycleTarget();
	void OnClearTarget();
	void OnCycleCamera();
	void OnFreeLookStarted();
	void OnFreeLookCompleted();
	void OnResetCamera();
	void OnToggleHUD();
	void OnToggleHelp();
	void OnToggleNavMarkers();
	void OnToggleMinimap();
	void OnCycleNavTarget();
	void OnClearNavTarget();
	void OnJumpToNavTarget();
	void OnToggleWarpVisuals();
	void OnVertical(const FInputActionValue& Value);
	void OnVerticalReleased(const FInputActionValue& Value);
	void OnThrusterFore(const FInputActionValue& Value);
	void OnThrusterForeReleased(const FInputActionValue& Value);
	void OnThrusterSide(const FInputActionValue& Value);
	void OnThrusterSideReleased(const FInputActionValue& Value);
	void OnOrbitHold();
	void OnTractorBeam();
	void OnVoiceStarted();
	void OnVoiceCompleted();
	UPROPERTY() TObjectPtr<UCaptainsVoice> Voice;
	void OnCycleNavFilter();
	void OnAutopilot();
	void OnShuttle();
	void OnScan();
	void OnSweep();
	void OnScienceLog();
	void OnMenu();
	void OnEngineering();
	void OnTactical();
	void OnHail();
	void OnMedical();
	void OnCrew();
	void OnMsd();
	void OnMissions();
	void OnAlertGreen();
	void OnAlertYellow();
	void OnAlertRed();
	void OnThrottleReleased(const FInputActionValue& Value);
	void OnAway();
	void OnSprintStarted();
	void OnSprintCompleted();

private:
	FVector2D MouseDeltaThisFrame = FVector2D::ZeroVector;
	/** (Kept by itself, so that what is left of a look when the button comes up does not turn the ship.) */
	FVector2D LookDeltaThisFrame = FVector2D::ZeroVector;
	FVector2D MouseStick = FVector2D::ZeroVector;
	FVector2D StickInput = FVector2D::ZeroVector;
	FVector2D LookStickInput = FVector2D::ZeroVector;
	float RollInput = 0.f;
	float YawKeyInput = 0.f;
	float VerticalInput = 0.f;
	float ThrusterFore = 0.f;
	float ThrusterSide = 0.f;
	bool bFreeLookHeld = false;
	float ThrottleAxis = 0.f;
	bool bSprintHeld = false;
};
