#include "StarshipPlayerController.h"
#include "DockPilot.h"

#include "BridgeInteriorComponent.h"
#include "CaptainsVoice.h"
#include "ConsoleScreens.h"
#include "EnhancedInputComponent.h"
#include "GameClock.h"
#include "EnhancedInputSubsystems.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "InputTriggers.h"
#include "StarshipHUD.h"
#include "StarshipMovementComponent.h"
#include "Engine/Engine.h"
#include "StarshipPawn.h"
#include "PlanetBody.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "PersonPawn.h"
#include "StarshipWeaponsComponent.h"
#include "SlonkUIRoot.h"
#include "LcarsPanels.h"
#include "HailPanel.h"
#include "CrewPanel.h"
#include "MissionPanel.h"
#include "ShipSystemsComponent.h"
#include "MsdPanel.h"
#include "StarChartPanel.h"
#include "Blueprint/UserWidget.h"
#include "WarpDriveComponent.h"
#include "Orders.h"
#include "PointerLayer.h"
#include "SlonkSettings.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/SViewport.h"
#include "Widgets/SWindow.h"

AStarshipPlayerController::AStarshipPlayerController()
{
	bShowMouseCursor = false;
	PrimaryActorTick.bCanEverTick = true;
	Voice = CreateDefaultSubobject<UCaptainsVoice>(TEXT("Voice"));
}

void AStarshipPlayerController::OnVoiceStarted() { Voice->Press(); }
void AStarshipPlayerController::OnVoiceCompleted() { Voice->Release(); }

AStarshipPawn* AStarshipPlayerController::GetStarship() const
{
	return Cast<AStarshipPawn>(GetPawn());
}

APersonPawn* AStarshipPlayerController::GetPerson() const
{
	return Cast<APersonPawn>(GetPawn());
}

namespace
{
	UInputAction* MakeAction(UObject* Outer, const TCHAR* Name, EInputActionValueType Type)
	{
		UInputAction* Action = NewObject<UInputAction>(Outer, Name);
		Action->ValueType = Type;
		return Action;
	}

	FEnhancedActionKeyMapping& Map(UInputMappingContext* Ctx, UInputAction* Action, FKey Key)
	{
		return Ctx->MapKey(Action, Key);
	}

	void MapNegated(UInputMappingContext* Ctx, UInputAction* Action, FKey Key)
	{
		FEnhancedActionKeyMapping& M = Ctx->MapKey(Action, Key);
		UInputModifierNegate* Neg = NewObject<UInputModifierNegate>(Ctx);
		M.Modifiers.Add(Neg);
	}

	void MapAsY(UInputMappingContext* Ctx, UInputAction* Action, FKey Key, bool bNegate)
	{
		FEnhancedActionKeyMapping& M = Ctx->MapKey(Action, Key);
		UInputModifierSwizzleAxis* Swz = NewObject<UInputModifierSwizzleAxis>(Ctx);
		Swz->Order = EInputAxisSwizzle::YXZ;
		M.Modifiers.Add(Swz);
		if (bNegate)
		{
			M.Modifiers.Add(NewObject<UInputModifierNegate>(Ctx));
		}
	}

	void MapWithDeadZone(UInputMappingContext* Ctx, UInputAction* Action, FKey Key, float DeadZone)
	{
		FEnhancedActionKeyMapping& M = Ctx->MapKey(Action, Key);
		UInputModifierDeadZone* DZ = NewObject<UInputModifierDeadZone>(Ctx);
		DZ->LowerThreshold = DeadZone;
		DZ->Type = EDeadZoneType::Radial;
		M.Modifiers.Add(DZ);
	}
}

void AStarshipPlayerController::CreateDefaultInputAssets()
{
	auto Ensure = [this](TObjectPtr<UInputAction>& Slot, const TCHAR* Name, EInputActionValueType Type)
	{
		if (!Slot)
		{
			Slot = MakeAction(this, Name, Type);
		}
	};

	Ensure(IA_SteerMouse, TEXT("IA_SteerMouse"), EInputActionValueType::Axis2D);
	Ensure(IA_SteerStick, TEXT("IA_SteerStick"), EInputActionValueType::Axis2D);
	Ensure(IA_LookStick, TEXT("IA_LookStick"), EInputActionValueType::Axis2D);
	Ensure(IA_Roll, TEXT("IA_Roll"), EInputActionValueType::Axis1D);
	Ensure(IA_YawKeys, TEXT("IA_YawKeys"), EInputActionValueType::Axis1D);
	Ensure(IA_Throttle, TEXT("IA_Throttle"), EInputActionValueType::Axis1D);
	Ensure(IA_ThrottleWheel, TEXT("IA_ThrottleWheel"), EInputActionValueType::Axis1D);
	Ensure(IA_Impulse1, TEXT("IA_Impulse1"), EInputActionValueType::Boolean);
	Ensure(IA_Impulse2, TEXT("IA_Impulse2"), EInputActionValueType::Boolean);
	Ensure(IA_Impulse3, TEXT("IA_Impulse3"), EInputActionValueType::Boolean);
	Ensure(IA_Impulse4, TEXT("IA_Impulse4"), EInputActionValueType::Boolean);
	Ensure(IA_AllStop, TEXT("IA_AllStop"), EInputActionValueType::Boolean);
	Ensure(IA_Reverse, TEXT("IA_Reverse"), EInputActionValueType::Boolean);
	Ensure(IA_WarpToggle, TEXT("IA_WarpToggle"), EInputActionValueType::Boolean);
	Ensure(IA_WarpUp, TEXT("IA_WarpUp"), EInputActionValueType::Boolean);
	Ensure(IA_WarpDown, TEXT("IA_WarpDown"), EInputActionValueType::Boolean);
	Ensure(IA_TimeUp, TEXT("IA_TimeUp"), EInputActionValueType::Boolean);
	Ensure(IA_TimeDown, TEXT("IA_TimeDown"), EInputActionValueType::Boolean);
	Ensure(IA_FirePhasers, TEXT("IA_FirePhasers"), EInputActionValueType::Boolean);
	Ensure(IA_FireTorpedo, TEXT("IA_FireTorpedo"), EInputActionValueType::Boolean);
	Ensure(IA_CycleTarget, TEXT("IA_CycleTarget"), EInputActionValueType::Boolean);
	Ensure(IA_ClearTarget, TEXT("IA_ClearTarget"), EInputActionValueType::Boolean);
	Ensure(IA_CycleCamera, TEXT("IA_CycleCamera"), EInputActionValueType::Boolean);
	Ensure(IA_FreeLook, TEXT("IA_FreeLook"), EInputActionValueType::Boolean);
	Ensure(IA_ResetCamera, TEXT("IA_ResetCamera"), EInputActionValueType::Boolean);
	Ensure(IA_ToggleHUD, TEXT("IA_ToggleHUD"), EInputActionValueType::Boolean);
	Ensure(IA_ToggleHelp, TEXT("IA_ToggleHelp"), EInputActionValueType::Boolean);
	Ensure(IA_ToggleNavMarkers, TEXT("IA_ToggleNavMarkers"), EInputActionValueType::Boolean);
	Ensure(IA_ToggleMinimap, TEXT("IA_ToggleMinimap"), EInputActionValueType::Boolean);
	Ensure(IA_CycleNavTarget, TEXT("IA_CycleNavTarget"), EInputActionValueType::Boolean);
	Ensure(IA_ClearNavTarget, TEXT("IA_ClearNavTarget"), EInputActionValueType::Boolean);
	Ensure(IA_JumpToNavTarget, TEXT("IA_JumpToNavTarget"), EInputActionValueType::Boolean);
	Ensure(IA_ToggleWarpVisuals, TEXT("IA_ToggleWarpVisuals"), EInputActionValueType::Boolean);
	Ensure(IA_Vertical, TEXT("IA_Vertical"), EInputActionValueType::Axis1D);
	Ensure(IA_OrbitHold, TEXT("IA_OrbitHold"), EInputActionValueType::Boolean);
	Ensure(IA_TractorBeam, TEXT("IA_TractorBeam"), EInputActionValueType::Boolean);
	Ensure(IA_Voice, TEXT("IA_Voice"), EInputActionValueType::Boolean);
	Ensure(IA_ThrusterFore, TEXT("IA_ThrusterFore"), EInputActionValueType::Axis1D);
	Ensure(IA_ThrusterSide, TEXT("IA_ThrusterSide"), EInputActionValueType::Axis1D);
	Ensure(IA_CycleNavFilter, TEXT("IA_CycleNavFilter"), EInputActionValueType::Boolean);
	Ensure(IA_Autopilot, TEXT("IA_Autopilot"), EInputActionValueType::Boolean);
	Ensure(IA_Shuttle, TEXT("IA_Shuttle"), EInputActionValueType::Boolean);
	Ensure(IA_Scan, TEXT("IA_Scan"), EInputActionValueType::Boolean);
	Ensure(IA_Sweep, TEXT("IA_Sweep"), EInputActionValueType::Boolean);
	Ensure(IA_ScienceLog, TEXT("IA_ScienceLog"), EInputActionValueType::Boolean);
	Ensure(IA_Engineering, TEXT("IA_Engineering"), EInputActionValueType::Boolean);
	Ensure(IA_Tactical, TEXT("IA_Tactical"), EInputActionValueType::Boolean);
	Ensure(IA_Hail, TEXT("IA_Hail"), EInputActionValueType::Boolean);
	Ensure(IA_Medical, TEXT("IA_Medical"), EInputActionValueType::Boolean);
	Ensure(IA_Crew, TEXT("IA_Crew"), EInputActionValueType::Boolean);
	Ensure(IA_Missions, TEXT("IA_Missions"), EInputActionValueType::Boolean);
	Ensure(IA_Msd, TEXT("IA_Msd"), EInputActionValueType::Boolean);
	Ensure(IA_AlertGreen, TEXT("IA_AlertGreen"), EInputActionValueType::Boolean);
	Ensure(IA_AlertYellow, TEXT("IA_AlertYellow"), EInputActionValueType::Boolean);
	Ensure(IA_AlertRed, TEXT("IA_AlertRed"), EInputActionValueType::Boolean);
	Ensure(IA_Menu, TEXT("IA_Menu"), EInputActionValueType::Boolean);
	Ensure(IA_Away, TEXT("IA_Away"), EInputActionValueType::Boolean);
	Ensure(IA_Sprint, TEXT("IA_Sprint"), EInputActionValueType::Boolean);

	if (MappingContext)
	{
		return;
	}

	UInputMappingContext* Ctx = NewObject<UInputMappingContext>(this, TEXT("IMC_Starship"));

	// Steering: mouse (relative, virtual stick) and gamepad left stick.
	Map(Ctx, IA_SteerMouse, EKeys::MouseX);
	MapAsY(Ctx, IA_SteerMouse, EKeys::MouseY, false);
	MapWithDeadZone(Ctx, IA_SteerStick, EKeys::Gamepad_Left2D, 0.2f);
	MapWithDeadZone(Ctx, IA_LookStick, EKeys::Gamepad_Right2D, 0.2f);

	// Roll: A/D, bumpers.
	MapNegated(Ctx, IA_Roll, EKeys::A);
	Map(Ctx, IA_Roll, EKeys::D);
	MapNegated(Ctx, IA_Roll, EKeys::Gamepad_LeftShoulder);
	Map(Ctx, IA_Roll, EKeys::Gamepad_RightShoulder);

	// Yaw on keys: Q/E.
	MapNegated(Ctx, IA_YawKeys, EKeys::Q);
	Map(Ctx, IA_YawKeys, EKeys::E);

	// Throttle: W/S hold, D-pad up/down, wheel.
	Map(Ctx, IA_Throttle, EKeys::W);
	MapNegated(Ctx, IA_Throttle, EKeys::S);
	Map(Ctx, IA_Throttle, EKeys::Gamepad_DPad_Up);
	MapNegated(Ctx, IA_Throttle, EKeys::Gamepad_DPad_Down);
	Map(Ctx, IA_ThrottleWheel, EKeys::MouseWheelAxis);

	// Impulse presets.
	Map(Ctx, IA_Impulse1, EKeys::One);
	Map(Ctx, IA_Impulse2, EKeys::Two);
	Map(Ctx, IA_Impulse3, EKeys::Three);
	Map(Ctx, IA_Impulse4, EKeys::Four);
	Map(Ctx, IA_AllStop, EKeys::X);
	Map(Ctx, IA_AllStop, EKeys::Zero);
	Map(Ctx, IA_AllStop, EKeys::Gamepad_FaceButton_Right);
	Map(Ctx, IA_Reverse, EKeys::Z);

	// Warp.
	Map(Ctx, IA_WarpToggle, EKeys::J);
	Map(Ctx, IA_WarpToggle, EKeys::Gamepad_FaceButton_Top);
	Map(Ctx, IA_WarpUp, EKeys::RightBracket);
	Map(Ctx, IA_WarpUp, EKeys::Add);
	Map(Ctx, IA_WarpUp, EKeys::Gamepad_DPad_Right);
	Map(Ctx, IA_WarpDown, EKeys::LeftBracket);
	Map(Ctx, IA_WarpDown, EKeys::Subtract);
	Map(Ctx, IA_WarpDown, EKeys::Gamepad_DPad_Left);
	// The clock: 8 slower, 9 faster, beside the alert digits.
	Map(Ctx, IA_TimeUp, EKeys::Nine);
	Map(Ctx, IA_TimeDown, EKeys::Eight);

	// Weapons.
	Map(Ctx, IA_FirePhasers, EKeys::LeftMouseButton);
	Map(Ctx, IA_FirePhasers, EKeys::Gamepad_RightTrigger);
	// On foot: F opens the airlock and boards again; Shift runs.
	Map(Ctx, IA_Away, EKeys::F);
	Map(Ctx, IA_Sprint, EKeys::LeftShift);
	Map(Ctx, IA_FireTorpedo, EKeys::SpaceBar);
	Map(Ctx, IA_FireTorpedo, EKeys::G);
	Map(Ctx, IA_FireTorpedo, EKeys::Gamepad_FaceButton_Bottom);
	Map(Ctx, IA_CycleTarget, EKeys::T);
	Map(Ctx, IA_CycleTarget, EKeys::Gamepad_FaceButton_Left);
	Map(Ctx, IA_ClearTarget, EKeys::Y);

	// Cameras.
	Map(Ctx, IA_CycleCamera, EKeys::V);
	Map(Ctx, IA_CycleCamera, EKeys::Gamepad_RightThumbstick);
	Map(Ctx, IA_FreeLook, EKeys::RightMouseButton);
	Map(Ctx, IA_FreeLook, EKeys::Gamepad_LeftTrigger);
	Map(Ctx, IA_ResetCamera, EKeys::R);
	Map(Ctx, IA_ToggleHUD, EKeys::Tab);
	Map(Ctx, IA_ToggleHelp, EKeys::H);
	Map(Ctx, IA_Menu, EKeys::Escape);
	Map(Ctx, IA_Menu, EKeys::Gamepad_Special_Left);

	// Navigation.
	Map(Ctx, IA_ToggleNavMarkers, EKeys::N);
	Map(Ctx, IA_ToggleMinimap, EKeys::M);
	Map(Ctx, IA_ToggleMinimap, EKeys::Gamepad_Special_Right);
	Map(Ctx, IA_CycleNavTarget, EKeys::L);
	Map(Ctx, IA_CycleNavTarget, EKeys::Gamepad_LeftThumbstick);
	Map(Ctx, IA_ClearNavTarget, EKeys::K);
	Map(Ctx, IA_CycleNavFilter, EKeys::I);
	Map(Ctx, IA_Autopilot, EKeys::P);
	Map(Ctx, IA_Shuttle, EKeys::C);
	Map(Ctx, IA_Scan, EKeys::Enter);
	Map(Ctx, IA_Sweep, EKeys::Backslash);
	Map(Ctx, IA_ScienceLog, EKeys::Slash);
	Map(Ctx, IA_Engineering, EKeys::Comma);
	Map(Ctx, IA_Tactical, EKeys::Period);
	Map(Ctx, IA_Hail, EKeys::BackSpace);
	Map(Ctx, IA_Medical, EKeys::Semicolon);
	Map(Ctx, IA_Crew, EKeys::Equals);
	Map(Ctx, IA_Missions, EKeys::Hyphen);
	Map(Ctx, IA_Msd, EKeys::Apostrophe);
	Map(Ctx, IA_AlertGreen, EKeys::Five);
	Map(Ctx, IA_AlertYellow, EKeys::Six);
	Map(Ctx, IA_AlertRed, EKeys::Seven);
	Map(Ctx, IA_JumpToNavTarget, EKeys::Home);
	Map(Ctx, IA_ToggleWarpVisuals, EKeys::U);

	// Vertical thrusters: Page Up / Page Down (hold). Orbit hold: O.
	Map(Ctx, IA_Vertical, EKeys::PageUp);
	MapNegated(Ctx, IA_Vertical, EKeys::PageDown);
	Map(Ctx, IA_OrbitHold, EKeys::O);
	Map(Ctx, IA_TractorBeam, EKeys::B);
	Map(Ctx, IA_Voice, EKeys::LeftControl);
	// Reaction control thrusters: arrow keys translate the hull (hold), fore/aft and port/starboard.
	Map(Ctx, IA_ThrusterFore, EKeys::Up);
	MapNegated(Ctx, IA_ThrusterFore, EKeys::Down);
	Map(Ctx, IA_ThrusterSide, EKeys::Right);
	MapNegated(Ctx, IA_ThrusterSide, EKeys::Left);

	MappingContext = Ctx;
}

void AStarshipPlayerController::BeginPlay()
{
	Super::BeginPlay();

	FInputModeGameOnly Mode;
	SetInputMode(Mode);
	bShowMouseCursor = false;

	if (ULocalPlayer* LP = GetLocalPlayer())
	{
		if (UEnhancedInputLocalPlayerSubsystem* Subsystem = LP->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
		{
			if (MappingContext)
			{
				Subsystem->AddMappingContext(MappingContext, 0);
			}
		}
	}

	// The LCARS layer sits over the Canvas HUD; its root is active for the session and panels stack on it.
	if (!UIRoot && IsLocalController())
	{
		UIRoot = CreateWidget<USlonkUIRoot>(this, USlonkUIRoot::StaticClass());
		if (UIRoot) { UIRoot->SetPointing(WantsPointer()); UIRoot->AddToPlayerScreen(100); }
		if (FSlateApplication::IsInitialized()) { FSlateApplication::Get().OnApplicationActivationStateChanged().AddWeakLambda(this, [this](bool bActive) { if (bActive) { CameBackAt = FPlatformTime::Seconds(); } else { PointerLetGo(); if (UPointerLayer* Pane = UIRoot ? UIRoot->GetPointer() : nullptr) { Pane->Forget(); } } }); }
	}
}

void AStarshipPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	CreateDefaultInputAssets();

	UEnhancedInputComponent* EIC = Cast<UEnhancedInputComponent>(InputComponent);
	if (!EIC)
	{
		UE_LOG(LogTemp, Error, TEXT("StarshipPlayerController: InputComponent is not an EnhancedInputComponent. Check DefaultInput.ini."));
		return;
	}

	EIC->BindAction(IA_SteerMouse, ETriggerEvent::Triggered, this, &AStarshipPlayerController::OnSteerMouse);
	EIC->BindAction(IA_SteerStick, ETriggerEvent::Triggered, this, &AStarshipPlayerController::OnSteerStick);
	EIC->BindAction(IA_SteerStick, ETriggerEvent::Completed, this, &AStarshipPlayerController::OnSteerStickReleased);
	EIC->BindAction(IA_LookStick, ETriggerEvent::Triggered, this, &AStarshipPlayerController::OnLookStick);
	EIC->BindAction(IA_LookStick, ETriggerEvent::Completed, this, &AStarshipPlayerController::OnLookStick);
	EIC->BindAction(IA_Roll, ETriggerEvent::Triggered, this, &AStarshipPlayerController::OnRoll);
	EIC->BindAction(IA_Roll, ETriggerEvent::Completed, this, &AStarshipPlayerController::OnRollReleased);
	EIC->BindAction(IA_YawKeys, ETriggerEvent::Triggered, this, &AStarshipPlayerController::OnYawKeys);
	EIC->BindAction(IA_YawKeys, ETriggerEvent::Completed, this, &AStarshipPlayerController::OnYawKeysReleased);
	EIC->BindAction(IA_Throttle, ETriggerEvent::Triggered, this, &AStarshipPlayerController::OnThrottle);
	EIC->BindAction(IA_Throttle, ETriggerEvent::Completed, this, &AStarshipPlayerController::OnThrottleReleased);
	EIC->BindAction(IA_Away, ETriggerEvent::Started, this, &AStarshipPlayerController::OnAway);
	EIC->BindAction(IA_Sprint, ETriggerEvent::Started, this, &AStarshipPlayerController::OnSprintStarted);
	EIC->BindAction(IA_Sprint, ETriggerEvent::Completed, this, &AStarshipPlayerController::OnSprintCompleted);
	EIC->BindAction(IA_ThrottleWheel, ETriggerEvent::Triggered, this, &AStarshipPlayerController::OnThrottleWheel);
	EIC->BindAction(IA_Impulse1, ETriggerEvent::Started, this, &AStarshipPlayerController::OnImpulse1);
	EIC->BindAction(IA_Impulse2, ETriggerEvent::Started, this, &AStarshipPlayerController::OnImpulse2);
	EIC->BindAction(IA_Impulse3, ETriggerEvent::Started, this, &AStarshipPlayerController::OnImpulse3);
	EIC->BindAction(IA_Impulse4, ETriggerEvent::Started, this, &AStarshipPlayerController::OnImpulse4);
	EIC->BindAction(IA_AllStop, ETriggerEvent::Started, this, &AStarshipPlayerController::OnAllStop);
	EIC->BindAction(IA_Reverse, ETriggerEvent::Started, this, &AStarshipPlayerController::OnReverse);
	EIC->BindAction(IA_WarpToggle, ETriggerEvent::Started, this, &AStarshipPlayerController::OnWarpToggle);
	EIC->BindAction(IA_WarpUp, ETriggerEvent::Started, this, &AStarshipPlayerController::OnWarpUp);
	EIC->BindAction(IA_WarpDown, ETriggerEvent::Started, this, &AStarshipPlayerController::OnWarpDown);
	EIC->BindAction(IA_TimeUp, ETriggerEvent::Started, this, &AStarshipPlayerController::OnTimeUp);
	EIC->BindAction(IA_TimeDown, ETriggerEvent::Started, this, &AStarshipPlayerController::OnTimeDown);
	EIC->BindAction(IA_FirePhasers, ETriggerEvent::Started, this, &AStarshipPlayerController::OnFireKeyStarted);
	EIC->BindAction(IA_FirePhasers, ETriggerEvent::Completed, this, &AStarshipPlayerController::OnFireKeyCompleted);
	EIC->BindAction(IA_FireTorpedo, ETriggerEvent::Started, this, &AStarshipPlayerController::OnFireTorpedo);
	EIC->BindAction(IA_CycleTarget, ETriggerEvent::Started, this, &AStarshipPlayerController::OnCycleTarget);
	EIC->BindAction(IA_ClearTarget, ETriggerEvent::Started, this, &AStarshipPlayerController::OnClearTarget);
	EIC->BindAction(IA_CycleCamera, ETriggerEvent::Started, this, &AStarshipPlayerController::OnCycleCamera);
	EIC->BindAction(IA_FreeLook, ETriggerEvent::Started, this, &AStarshipPlayerController::OnFreeLookStarted);
	EIC->BindAction(IA_FreeLook, ETriggerEvent::Completed, this, &AStarshipPlayerController::OnFreeLookCompleted);
	EIC->BindAction(IA_ResetCamera, ETriggerEvent::Started, this, &AStarshipPlayerController::OnResetCamera);
	EIC->BindAction(IA_ToggleHUD, ETriggerEvent::Started, this, &AStarshipPlayerController::OnToggleHUD);
	EIC->BindAction(IA_ToggleHelp, ETriggerEvent::Started, this, &AStarshipPlayerController::OnToggleHelp);
	EIC->BindAction(IA_ToggleNavMarkers, ETriggerEvent::Started, this, &AStarshipPlayerController::OnToggleNavMarkers);
	EIC->BindAction(IA_ToggleMinimap, ETriggerEvent::Started, this, &AStarshipPlayerController::OnToggleMinimap);
	EIC->BindAction(IA_CycleNavTarget, ETriggerEvent::Started, this, &AStarshipPlayerController::OnCycleNavTarget);
	EIC->BindAction(IA_ClearNavTarget, ETriggerEvent::Started, this, &AStarshipPlayerController::OnClearNavTarget);
	EIC->BindAction(IA_JumpToNavTarget, ETriggerEvent::Started, this, &AStarshipPlayerController::OnJumpToNavTarget);
	EIC->BindAction(IA_Vertical, ETriggerEvent::Triggered, this, &AStarshipPlayerController::OnVertical);
	EIC->BindAction(IA_Vertical, ETriggerEvent::Completed, this, &AStarshipPlayerController::OnVerticalReleased);
	EIC->BindAction(IA_ThrusterFore, ETriggerEvent::Triggered, this, &AStarshipPlayerController::OnThrusterFore);
	EIC->BindAction(IA_ThrusterFore, ETriggerEvent::Completed, this, &AStarshipPlayerController::OnThrusterForeReleased);
	EIC->BindAction(IA_ThrusterSide, ETriggerEvent::Triggered, this, &AStarshipPlayerController::OnThrusterSide);
	EIC->BindAction(IA_ThrusterSide, ETriggerEvent::Completed, this, &AStarshipPlayerController::OnThrusterSideReleased);
	EIC->BindAction(IA_OrbitHold, ETriggerEvent::Started, this, &AStarshipPlayerController::OnOrbitHold);
	EIC->BindAction(IA_TractorBeam, ETriggerEvent::Started, this, &AStarshipPlayerController::OnTractorBeam);
	EIC->BindAction(IA_Voice, ETriggerEvent::Started, this, &AStarshipPlayerController::OnVoiceStarted);
	EIC->BindAction(IA_Voice, ETriggerEvent::Completed, this, &AStarshipPlayerController::OnVoiceCompleted);
	EIC->BindAction(IA_ToggleWarpVisuals, ETriggerEvent::Started, this, &AStarshipPlayerController::OnToggleWarpVisuals);
	EIC->BindAction(IA_CycleNavFilter, ETriggerEvent::Started, this, &AStarshipPlayerController::OnCycleNavFilter);
	EIC->BindAction(IA_Autopilot, ETriggerEvent::Started, this, &AStarshipPlayerController::OnAutopilot);
	EIC->BindAction(IA_Shuttle, ETriggerEvent::Started, this, &AStarshipPlayerController::OnShuttle);
	EIC->BindAction(IA_Scan, ETriggerEvent::Started, this, &AStarshipPlayerController::OnScan);
	EIC->BindAction(IA_Sweep, ETriggerEvent::Started, this, &AStarshipPlayerController::OnSweep);
	EIC->BindAction(IA_ScienceLog, ETriggerEvent::Started, this, &AStarshipPlayerController::OnScienceLog);
	EIC->BindAction(IA_Engineering, ETriggerEvent::Started, this, &AStarshipPlayerController::OnEngineering);
	EIC->BindAction(IA_Tactical, ETriggerEvent::Started, this, &AStarshipPlayerController::OnTactical);
	EIC->BindAction(IA_Hail, ETriggerEvent::Started, this, &AStarshipPlayerController::OnHail);
	EIC->BindAction(IA_Medical, ETriggerEvent::Started, this, &AStarshipPlayerController::OnMedical);
	EIC->BindAction(IA_Crew, ETriggerEvent::Started, this, &AStarshipPlayerController::OnCrew);
	EIC->BindAction(IA_Missions, ETriggerEvent::Started, this, &AStarshipPlayerController::OnMissions);
	EIC->BindAction(IA_Msd, ETriggerEvent::Started, this, &AStarshipPlayerController::OnMsd);
	EIC->BindAction(IA_AlertGreen, ETriggerEvent::Started, this, &AStarshipPlayerController::OnAlertGreen);
	EIC->BindAction(IA_AlertYellow, ETriggerEvent::Started, this, &AStarshipPlayerController::OnAlertYellow);
	EIC->BindAction(IA_AlertRed, ETriggerEvent::Started, this, &AStarshipPlayerController::OnAlertRed);
	EIC->BindAction(IA_Menu, ETriggerEvent::Started, this, &AStarshipPlayerController::OnMenu);
}

void AStarshipPlayerController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);
	if (AStarshipPawn* Ship = Cast<AStarshipPawn>(InPawn))
	{
		if (Ship->Movement)
		{
			// Steering is written in PlayerTick; make sure the ship integrates after that.
			Ship->Movement->PrimaryComponentTick.AddPrerequisite(this, PrimaryActorTick);
		}
	}
}

static TAutoConsoleVariable<int32> CVarGroundTSR(TEXT("slonk.AA.GroundTSR"), 1,
	TEXT("Temporal super resolution (r.AntiAliasingMethod 4) with the view within slonk.AA.GroundTSRAltitudeKm of a world's ground, the project's own method elsewhere (1, the default); 0 leaves the method as the project sets it"));
static TAutoConsoleVariable<float> CVarGroundTSRAltitudeKm(TEXT("slonk.AA.GroundTSRAltitudeKm"), 30.f,
	TEXT("How high over a world with ground (km) the view keeps temporal super resolution (slonk.AA.GroundTSR); it lets go a fifth higher"));

void AStarshipPlayerController::UpdateGroundAntiAliasing(float DeltaTime)
{
	AACheckIn -= DeltaTime;
	if (AACheckIn > 0.f) { return; }
	AACheckIn = 0.5f;
	IConsoleVariable* AA = IConsoleManager::Get().FindConsoleVariable(TEXT("r.AntiAliasingMethod"));
	if (!AA || !GetWorld()) { return; }
	if (AASaved < 0) { AASaved = AA->GetInt(); }
	bool bNear = false;
	if (CVarGroundTSR.GetValueOnGameThread() != 0)
	{
		FVector View; FRotator Rot;
		GetPlayerViewPoint(View, Rot);
		const double Limit = (double)CVarGroundTSRAltitudeKm.GetValueOnGameThread() * 1.0e5 * (bGroundAA ? 1.2 : 1.0);
		for (TActorIterator<APlanetBody> It(GetWorld()); It; ++It)
		{
			if (It->HasTerrain() && !It->IsBeyondHorizon() && FVector::Dist(View, It->GetActorLocation()) - It->GetRadiusCm() < Limit) { bNear = true; break; }
		}
	}
	const int32 Want = bNear ? 4 : AASaved;
	if (AA->GetInt() != Want)
	{
		AA->Set(Want, ECVF_SetByCode);
		UE_LOG(LogTemp, Log, TEXT("Anti-aliasing: %s"), bNear ? TEXT("temporal super resolution, near a world's ground") : TEXT("the project's own, away from the ground"));
	}
	bGroundAA = bNear;
}

void AStarshipPlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);
	UpdateGroundAntiAliasing(DeltaTime);
	TickPointer();
	const FVector2D Looked = UIRoot && UIRoot->IsMenuOpen() ? FVector2D::ZeroVector : LookDeltaThisFrame; LookDeltaThisFrame = FVector2D::ZeroVector;

	if (GetPerson())
	{
		PersonTick(DeltaTime);
		return;
	}
	AStarshipPawn* Ship = GetStarship();
	if (!Ship || !Ship->Movement)
	{
		MouseDeltaThisFrame = FVector2D::ZeroVector;
		return;
	}
	if (UIRoot && UIRoot->IsMenuOpen())
	{
		// A panel is up: the mouse belongs to it.
		MouseDeltaThisFrame = FVector2D::ZeroVector;
	}

	float Pitch = 0.f;
	float Yaw = 0.f;

	if (!Looked.IsNearlyZero()) { Ship->AddLookInput(Looked.X * MouseLookSensitivity, Looked.Y * MouseLookSensitivity); }
	if (bFreeLookHeld)
	{
		// Mouse drives the camera instead of the ship; stick keeps steering.
		Ship->AddLookInput(MouseDeltaThisFrame.X * MouseLookSensitivity, MouseDeltaThisFrame.Y * MouseLookSensitivity);
		MouseStick = FVector2D::ZeroVector;
	}
	else
	{
		MouseStick += MouseDeltaThisFrame * MouseSensitivity;
		MouseStick *= FMath::Exp(-MouseReturnRate * DeltaTime);
		MouseStick.X = FMath::Clamp(MouseStick.X, -1.f, 1.f);
		MouseStick.Y = FMath::Clamp(MouseStick.Y, -1.f, 1.f);
		Yaw = MouseStick.X;
		Pitch = bInvertMousePitch ? -MouseStick.Y : MouseStick.Y;
	}
	MouseDeltaThisFrame = FVector2D::ZeroVector;

	if (StickInput.SizeSquared() > 0.0025f)
	{
		Yaw = StickInput.X;
		Pitch = bInvertStickPitch ? -StickInput.Y : StickInput.Y;
	}

	// Right stick always looks.
	if (LookStickInput.SizeSquared() > 0.0025f)
	{
		Ship->AddLookInput(LookStickInput.X * StickLookRate * DeltaTime, LookStickInput.Y * StickLookRate * DeltaTime);
		Ship->SetFreeLook(true);
	}
	else
	{
		Ship->SetFreeLook(bFreeLookHeld);
	}

	// (Whoever takes the stick has to see where she goes, by whichever hand.)
	if (Ship->Leans() != EBridgeLean::Back && FMath::Max3(StickInput.Size(), (double)FMath::Abs(YawKeyInput), (double)FMath::Abs(RollInput)) > 0.3) { Ship->LeanTo(EBridgeLean::Back); }
	// An order to come about is the helm's until the stick is touched.
	if (Ship->IsComingAbout() && FMath::Max3(FMath::Abs(Pitch), FMath::Abs(Yaw + YawKeyInput), FMath::Abs(RollInput)) > 0.15f) { Ship->BelayComeAbout(); }
	Ship->HandOnHelm(FVector(Pitch, FMath::Clamp(Yaw + YawKeyInput, -1.f, 1.f), RollInput), VerticalInput, FMath::Abs(ThrusterFore) + FMath::Abs(ThrusterSide) > 0.15f);
	if (!Ship->IsDebugSteering())
	{
		Ship->Movement->SetSteeringInput(Pitch, FMath::Clamp(Yaw + YawKeyInput, -1.f, 1.f), RollInput);
	}
	if (!Ship->IsDebugVertical())
	{
		Ship->Movement->SetVerticalInput(VerticalInput);
	}
	if (!Ship->IsDebugThrusting())
	{
		Ship->Movement->SetThrusterInput(FVector(ThrusterFore, ThrusterSide, 0.f));
	}
}

void AStarshipPlayerController::PersonTick(float DeltaTime)
{
	APersonPawn* Person = GetPerson();
	if (!Person) { return; }
	if (UIRoot && UIRoot->IsMenuOpen())
	{
		MouseDeltaThisFrame = FVector2D::ZeroVector;
	}
	// The mouse looks: body yaw and eye pitch on a surface, the whole person in free flight. The right stick too.
	Person->SetFreeLook(bFreeLookHeld || LookStickInput.SizeSquared() > 0.0025f);
	FVector2D Look = MouseDeltaThisFrame * (bFreeLookHeld ? MouseLookSensitivity : PersonLookSensitivity);
	if (bInvertMousePitch) { Look.Y = -Look.Y; }
	if (LookStickInput.SizeSquared() > 0.0025f)
	{
		Look += LookStickInput * StickLookRate * DeltaTime;
	}
	Person->AddLookInput(Look.X, Look.Y);
	MouseDeltaThisFrame = FVector2D::ZeroVector;

	// W S walk or thrust fore/aft, A D sidestep (the ship's roll keys), the arrows and the left stick the same;
	// Q E turn, or roll in free flight.
	const bool bStick = StickInput.SizeSquared() > 0.0025f;
	const float Fwd = FMath::Clamp(ThrottleAxis + ThrusterFore + (bStick ? StickInput.Y : 0.f), -1.f, 1.f);
	const float Right = FMath::Clamp(RollInput + ThrusterSide + (bStick ? StickInput.X : 0.f), -1.f, 1.f);
	Person->SetMoveInput(Fwd, Right);
	Person->SetVerticalInput(VerticalInput);
	Person->SetTurnInput(YawKeyInput);
	Person->SetSprint(bSprintHeld);
}

// ---- Handlers ----

void AStarshipPlayerController::OnSteerMouse(const FInputActionValue& Value)
{
	if (UIRoot && UIRoot->IsPointing()) { return; }   // (its pane says how it goes)
	MouseDeltaThisFrame += Value.Get<FVector2D>();
}

// ---- The mouse as a pointer

bool AStarshipPlayerController::WantsPointer() const
{
	const AStarshipPawn* Ship = GetStarship(); if (!Ship) { return false; }
	// (What is on a display is there to be clicked, whatever the mouse does otherwise; nobody flies her with their nose in it.)
	if (Ship->ReadsDisplay()) { return true; }
	const UGameInstance* GI = GetGameInstance(); const USlonkSettingsSubsystem* Set = GI ? GI->GetSubsystem<USlonkSettingsSubsystem>() : nullptr;
	return !Set || Set->IsPointer();
}

void AStarshipPlayerController::TickPointer()
{
	if (!UIRoot) { return; }
	AStarshipHUD* H = Cast<AStarshipHUD>(GetHUD());
	const bool bMenu = UIRoot->IsMenuOpen(), bWas = UIRoot->IsPointing(), bAway = bMenu || (H && H->IsLoading());
	UIRoot->SetPointing(WantsPointer()); if (bWas && !UIRoot->IsPointing()) { PointerLetGo(); }
	// (A button of the mouse that was down when it became a pointer comes up over the pointer's pane, where nobody hears of it: whoever fired with it would fire on. The keys stay as they are.)
	if (!bWas && UIRoot->IsPointing()) { for (const FKey& Key : { EKeys::LeftMouseButton, EKeys::RightMouseButton, EKeys::MiddleMouseButton }) { if (IsInputKeyDown(Key)) { InputKey(FInputKeyEventArgs::CreateSimulated(Key, IE_Released, 0.f)); } } }
	if (bAway) { PointerLetGo(); Pointed = nullptr; if (UOrderList* L = UIRoot->GetOrders()) { L->Shut(); } }
	// (With the mouse free nothing gives the keys back to the view when a panel closes.)
	if (UIRoot->IsPointing() && !bMenu && (bMenuWas || !bWas) && FSlateApplication::IsInitialized()) { FSlateApplication::Get().SetAllUserFocusToGameViewport(); }
	bMenuWas = bMenu;
	// What is under it is looked for every frame: the view goes on under a pointer that stands still.
	const bool bLooks = H && UIRoot->IsPointing() && !bAway && bPointerIn && !IsPointerHeld(); FVector2f On = FVector2f::ZeroVector;
	AStarshipPawn* Ship = GetStarship(); const bool bReading = Ship && Ship->ReadsDisplay();
	PointedGlass = bLooks ? H->GlassAt(PointerAt, On) : INDEX_NONE; Pointed = bLooks && PointedGlass == INDEX_NONE && !bReading ? H->ThingAt(PointerAt) : nullptr;
	// (What was asked about a display is not asked any more once the captain has sat back from it.)
	if (bWasReading && !bReading && UIRoot->GetOrders()) { UIRoot->GetOrders()->Shut(); } bWasReading = bReading;
	// (What is on a display lights up under it once that is near enough to be read.)
	bGlassTakes = PointedGlass != INDEX_NONE;
	if (UConsoleScreens* C = Ship && Ship->HasDisplays() ? Ship->BridgeInterior->GetDisplays() : nullptr)
	{
		const bool bReads = PointedGlass != INDEX_NONE && Ship->Leans() == UConsoleScreens::LeanOf(PointedGlass); C->Point(bReads ? PointedGlass : INDEX_NONE, On);
		if (bReads && Ship->Leans() == EBridgeLean::Mine) { bGlassTakes = C->IsOnSomething(); }
	}
	if (H) { H->Pointed = Pointed; H->PointedAt = PointerAt; }
}

void AStarshipPlayerController::PointerPress(const FKey& Button, const FVector2D& At, bool bAgain)
{
	PointerAt = At; bPointerIn = true;
	if (const AStarshipHUD* H = Cast<AStarshipHUD>(GetHUD()); H && H->IsLoading()) { return; }   // (there is nobody at the helm yet)
	if (Button == EKeys::LeftMouseButton)
	{
		if (bSteerHeld) { bTrigger = true; OnFirePhasersStarted(); return; }
		// (The click on the view that brings the window back is no order to anybody; and two quick ones in one place are one.)
		bPressed = !bAgain && (CameBackAt < 0.0 || FPlatformTime::Seconds() - CameBackAt > 0.25); PressedAt = At;
	}
	// (Whoever takes the stick has to see where she goes.)
	else if (Button == EKeys::RightMouseButton) { bSteerHeld = true; bPressed = false; if (UIRoot && UIRoot->GetOrders()) { UIRoot->GetOrders()->Shut(); } if (AStarshipPawn* Ship = GetStarship()) { Ship->LeanTo(EBridgeLean::Back); } }
	else if (Button == EKeys::MiddleMouseButton) { bLookHeld = bFreeLookHeld = true; bPressed = false; }
}

void AStarshipPlayerController::PointerMove(const FVector2D& At, const FVector2D& By)
{
	// (Up is towards the top of the screen, as the mouse's own axis has it.)
	if (bPointerStays) { return; }
	if (IsPointerHeld()) { (bLookHeld ? LookDeltaThisFrame : MouseDeltaThisFrame) += FVector2D(By.X, -By.Y); return; }
	PointerAt = At; bPointerIn = true;
	if (bPressed && FVector2D::Distance(At, PressedAt) > ClickSlack) { bPressed = false; }
}

void AStarshipPlayerController::PointerRelease(const FKey& Button, const FVector2D& At)
{
	if (Button == EKeys::LeftMouseButton)
	{
		LetGoTrigger();
		if (bPressed && !IsPointerHeld()) { bPressed = false; PickAt(At); }
		bPressed = false;
	}
	else if (Button == EKeys::RightMouseButton) { bSteerHeld = false; LetGoTrigger(); }
	else if (Button == EKeys::MiddleMouseButton) { bLookHeld = bFreeLookHeld = false; }
}

void AStarshipPlayerController::PointerLetGo()
{
	LetGoTrigger();
	if (bLookHeld) { bFreeLookHeld = false; }
	bSteerHeld = bLookHeld = bPressed = false;
}

FString AStarshipPlayerController::PointerCommand(const TArray<FString>& Args)
{
	auto Word = [&](int32 i) { return Args.IsValidIndex(i) ? Args[i].ToLower() : FString(); };
	const FString What = Word(1); USlonkSettingsSubsystem* Set = GetGameInstance() ? GetGameInstance()->GetSubsystem<USlonkSettingsSubsystem>() : nullptr;
	if (What == TEXT("on") || What == TEXT("off")) { if (Set) { Set->SetPointer(What == TEXT("on")); } return FString(); }
	const UGameViewportClient* Client = GetLocalPlayer() ? GetLocalPlayer()->ViewportClient.Get() : nullptr; const TSharedPtr<SViewport> View = Client ? Client->GetGameViewportWidget() : nullptr; const TSharedPtr<SWindow> Window = Client ? Client->GetWindow() : nullptr;
	AStarshipHUD* H = Cast<AStarshipHUD>(GetHUD()); if (!View || !Window || !H || !FSlateApplication::IsInitialized()) { return TEXT("pointer: there is no window"); }
	if (What == TEXT("key"))
	{
		// (To whoever has the keys, as one that is pressed on the desk: "ui key" gives it to the open panel, whoever has them.)
		FSlateApplication& Keys = FSlateApplication::Get(); const FKey Its(*(Args.IsValidIndex(2) ? Args[2] : FString())); if (!Its.IsValid()) { return TEXT("pointer: there is no such key"); }
		const TSharedPtr<SWidget> Who = Keys.GetUserFocusedWidget(0); const FKeyEvent Pressed(Its, FModifierKeysState(), 0, false, 0, 0); const bool bDone = Keys.ProcessKeyDownEvent(Pressed); Keys.ProcessKeyUpEvent(Pressed);
		const ULcarsPanel* Top = !UIRoot ? nullptr : UIRoot->TopPopup() ? Cast<ULcarsPanel>(UIRoot->TopPopup()) : Cast<ULcarsPanel>(UIRoot->TopMenu());
		UE_LOG(LogTemp, Log, TEXT("pointer: key %s to %s, %s; open is %s, on \"%s\""), *Its.ToString(), Who ? *Who->GetTypeAsString() : TEXT("nobody"), bDone ? TEXT("taken") : TEXT("not taken"), Top ? *Top->GetClass()->GetName() : TEXT("nothing"), Top ? *Top->HeldName() : TEXT("")); return FString();
	}
	const FGeometry G = View->GetTickSpaceGeometry(); FVector2D Uv(FCString::Atod(*Word(2)), FCString::Atod(*Word(3))); FString Which = Word(4); FVector2D By = FVector2D::ZeroVector;
	if (What == TEXT("pick"))
	{
		FString Name; for (int32 i = 2; i < Args.Num(); ++i) { Name += (i > 2 ? TEXT(" ") : TEXT("")) + Args[i]; }
		AActor* A = GetStarship() ? SlonkOrders::Whom(*GetStarship(), Name) : nullptr; if (!A) { return TEXT("pointer: there is nothing called ") + Name; }
		const AStarshipHUD::FNavMark* M = H->GetMarks().FindByPredicate([A](const AStarshipHUD::FNavMark& X) { return X.Of == A; }); FVector2D Px;
		if (!H->SeenAt(A->GetActorLocation(), Px)) { return TEXT("pointer: it is not in the view"); }
		if (M) { UE_LOG(LogTemp, Log, TEXT("pointer: %s is marked at %s, and seen at %s"), *Name, *M->At.ToString(), *Px.ToString()); Px = M->At; }
		Uv = Px / H->ViewNow().Size; Which = TEXT("left");
	}
	if (What == TEXT("drag")) { By = FVector2D(FCString::Atod(*Word(4)), FCString::Atod(*Word(5))); Which = Word(6); }
	// ("fire": the right one held and moved, with the left one down as well.)
	const bool bFire = Which == TEXT("fire"); const FKey Key = bFire || Which == TEXT("right") ? EKeys::RightMouseButton : Which == TEXT("middle") ? EKeys::MiddleMouseButton : EKeys::LeftMouseButton;
	const FVector2D At = FVector2D(G.LocalToAbsolute(G.GetLocalSize() * FVector2f(Uv))); FSlateApplication& App = FSlateApplication::Get(); const FModifierKeysState None;
	auto Event = [&](const FVector2D& Where, const FVector2D& From, const TSet<FKey>& Down, const FKey& Its) { return FPointerEvent(0, FSlateApplicationBase::CursorPointerIndex, Where, From, Down, Its, 0.f, None); };
	bPointerStays = false; App.ProcessMouseMoveEvent(Event(At, At - FVector2D(1.0, 0.0), {}, EKeys::Invalid), true);
	bPointerStays = What == TEXT("move") && Word(4) == TEXT("stay"); if (What == TEXT("move")) { return FString(); }
	if (What == TEXT("release")) { App.ProcessMouseButtonUpEvent(Event(At, At, {}, Key)); return FString(); }
	if (What != TEXT("click") && What != TEXT("pick") && What != TEXT("drag") && What != TEXT("press")) { return TEXT("pointer on|off | click <x> <y> [right|middle] | press <x> <y> | release <x> <y> | key <key> | move <x> <y> [stay] | drag <x> <y> <dx> <dy> [button, or fire: both, till the next click] | pick <name>   (x and y from 0 to 1)"); }
	CameBackAt = -1.0;
	App.ProcessMouseButtonDownEvent(Window->GetNativeWindow(), Event(At, At, { Key }, Key));
	// (Not as one that Slate has made up for itself: those do not reach whoever holds the mouse.)
	if (bFire) { App.ProcessMouseButtonDownEvent(Window->GetNativeWindow(), Event(At, At, { Key, EKeys::LeftMouseButton }, EKeys::LeftMouseButton)); }
	if (!By.IsNearlyZero()) { App.ProcessMouseMoveEvent(Event(At + By, At, { Key }, EKeys::Invalid), false); }
	const AStarshipPawn* Craft = GetStarship();
	UE_LOG(LogTemp, Log, TEXT("pointer: %s at %.0f %.0f%s%s"), *What, At.X, At.Y, IsPointerHeld() ? TEXT(", held") : TEXT(""), Craft && Craft->Weapons && Craft->Weapons->IsFiringPhasers() ? TEXT(", firing") : TEXT(""));
	// (What is fired goes on: a console has no finger to keep on the button.)
	if (bFire || What == TEXT("press")) { return FString(); }
	App.ProcessMouseButtonUpEvent(Event(At + By, At + By, {}, Key));
	return FString();
}

void AStarshipPlayerController::PointerWheel(float Notches) { OnThrottleWheel(FInputActionValue(Notches)); }

void AStarshipPlayerController::PickAt(const FVector2D& At)
{
	AStarshipPawn* Ship = GetStarship(); AStarshipHUD* H = Cast<AStarshipHUD>(GetHUD()); if (!Ship || !H) { return; }
	UOrderList* L = UIRoot ? UIRoot->GetOrders() : nullptr;
	FVector2f On; const int32 Glass = H->GlassAt(At, On); AActor* Thing = Glass == INDEX_NONE && !Ship->ReadsDisplay() ? H->ThingAt(At) : nullptr;   // (the world that is under the bridge's floor is not what is beside a display)

	// (With a list open a click elsewhere closes it, and no more; on another thing it opens that one's.)
	if (L && L->IsUp())
	{
		// (Things stand on a display as well.)
		const AActor* There = Thing; if (Glass != INDEX_NONE && Ship->HasDisplays() && Ship->Leans() == UConsoleScreens::LeanOf(Glass)) { if (const TOptional<FCornerCell> Its = Ship->BridgeInterior->GetDisplays()->TouchAt(*Ship, Glass, On)) { There = Its->Thing.Get(); } }
		const bool bSame = L->About() == There; L->Shut(); if (!There || bSame) { return; }
	}
	if (Glass != INDEX_NONE) { PickGlass(Glass, On, At); return; }
	if (Thing) { OpenListOf(Thing, &At); return; }
	if (H->IsOnDisplay(At)) { return; }
	// (Leaned to a display, a click beside it is no heading.)
	if (Ship->Leans() != EBridgeLean::Back) { Ship->LeanTo(EBridgeLean::Back); return; }
	// (On the bridge only what is seen through the main viewer is a way to go: the ceiling is none.)
	if (!H->IsOutside(At)) { return; }
	// (In a dock there is nowhere to turn to by a click: what can be ordered there is asked about.)
	if (L && Ship->DockPilot && Ship->DockPilot->GetDock() && Ship->Movement->Harbour == Ship->DockPilot->GetDock() && (Ship->DockPilot->IsMoored() || Ship->DockPilot->IsBusy())) { OpenListOf(Ship->DockPilot->GetDock(), &At); return; }
	SlonkOrders::FOrder Turn(TEXT("helm.dir")); Turn.Dir = H->WayAt(At);
	if (!SlonkOrders::Why(*Ship, Turn).IsEmpty()) { return; }   // (on the ground the view is there to be looked at)
	// Free, she turns there. Holding an orbit, or on a leg, she is asked about first: a click is too little to end either by.
	const bool bLeg = Ship->IsOnLeg(), bBusy = bLeg || Ship->Movement->bOrbitHold;
	if (!bBusy) { SlonkOrders::Give(*Ship, Turn, false); return; }
	if (L) { L->Open(nullptr, bLeg ? TEXT("Under way") : TEXT("Holding"), { Turn, SlonkOrders::FOrder(bLeg ? TEXT("helm.belay") : TEXT("orbit.leave"), nullptr, 0.0, bLeg ? 2.0 : 0.0) }, At / FMath::Max(H->UnitScale(), 0.01)); }
}

void AStarshipPlayerController::PickGlass(int32 Which, const FVector2f& On, const FVector2D& At)
{
	using SlonkOrders::FOrder;
	AStarshipPawn* Ship = GetStarship(); AStarshipHUD* H = Cast<AStarshipHUD>(GetHUD()); UConsoleScreens* C = Ship && Ship->HasDisplays() ? Ship->BridgeInterior->GetDisplays() : nullptr; if (!C || !H) { return; }
	const EBridgeLean To = UConsoleScreens::LeanOf(Which); if (Ship->Leans() != To) { Ship->LeanTo(To); return; }
	if (const TOptional<FCornerCell> Its = C->TouchAt(*Ship, Which, On))
	{
		if (Its->bDull) { return; }
		if (!Its->Order.Id.IsNone()) { SlonkOrders::Give(*Ship, Its->Order); } else { OpenListOf(Its->Thing.Get(), &At); }
		return;
	}
	// Beside all of it. The captain's own display has at its head what it can show, and a click between two keys was meant for one of them: nothing comes of it. Of the main viewer that is asked.
	UOrderList* L = UIRoot ? UIRoot->GetOrders() : nullptr; if (To == EBridgeLean::Mine || !L) { return; }
	const int32 Half = UConsoleScreens::Places()[Which].What == EConsole::ViewerPort ? 0 : 1; TArray<FOrder> Can = { FOrder(TEXT("look.back")), FOrder(TEXT("viewer.clear"), nullptr, 0.0, Half + 1) };
	for (int32 p = 0; p < (int32)EBridgePanel::Count; ++p) { if (Ship->Displays.Viewer[Half] != (EBridgePanel)p) { Can.Add(FOrder(TEXT("panel.viewer"), nullptr, p, Half + 1)); } }
	L->Open(nullptr, TEXT("Main viewer"), Can, At / FMath::Max(H->UnitScale(), 0.01));
}

void AStarshipPlayerController::OpenListOf(AActor* Thing, const FVector2D* At)
{
	AStarshipPawn* Ship = GetStarship(); AStarshipHUD* H = Cast<AStarshipHUD>(GetHUD()); UOrderList* L = UIRoot ? UIRoot->GetOrders() : nullptr; if (!Ship || !H || !L || !Thing) { return; }
	const TArray<SlonkOrders::FOrder> Can = SlonkOrders::About(*Ship, Thing); const FString Name = UOrderList::NameOf(*Ship, Thing);
	if (Can.Num() == 0) { L->Shut(); return; }
	const FVector2D Window = H->WindowUnits(), Corner(Window.X - UFlightDisplay::MapEdge - UFlightDisplay::MapIn(true) - UFlightDisplay::MapW, Window.Y - UFlightDisplay::MapEdge - UFlightDisplay::MapH - UFlightDisplay::MapHead);
	L->Open(Thing, Name, Can, At ? *At / FMath::Max(H->UnitScale(), 0.01) : Corner, !At);
}

void AStarshipPlayerController::OfferOrders(const FString& Title, const TArray<SlonkOrders::FOrder>& Orders)
{
	const AStarshipHUD* H = Cast<AStarshipHUD>(GetHUD()); UOrderList* L = UIRoot ? UIRoot->GetOrders() : nullptr; if (!H || !L) { return; }
	const FVector2D Window = H->WindowUnits();
	// (Beside her, and not over her.)
	L->Open(nullptr, Title, Orders, FVector2D(Window.X * 0.6, Window.Y * 0.42)); L->bQuestion = true;
}

void AStarshipPlayerController::OnSteerStick(const FInputActionValue& Value)
{
	StickInput = Value.Get<FVector2D>();
}

void AStarshipPlayerController::OnSteerStickReleased(const FInputActionValue& Value)
{
	StickInput = FVector2D::ZeroVector;
}

void AStarshipPlayerController::OnLookStick(const FInputActionValue& Value)
{
	LookStickInput = Value.Get<FVector2D>();
}

void AStarshipPlayerController::OnRoll(const FInputActionValue& Value)
{
	RollInput = Value.Get<float>();
}

void AStarshipPlayerController::OnRollReleased(const FInputActionValue& Value)
{
	RollInput = 0.f;
}

void AStarshipPlayerController::OnYawKeys(const FInputActionValue& Value)
{
	YawKeyInput = Value.Get<float>();
}

void AStarshipPlayerController::OnYawKeysReleased(const FInputActionValue& Value)
{
	YawKeyInput = 0.f;
}

void AStarshipPlayerController::OnThrottleReleased(const FInputActionValue& Value)
{
	ThrottleAxis = 0.f;
}

void AStarshipPlayerController::OnAway()
{
	// On foot: use what you stand at (or board, or beam up). In the chair: stand up. In the shuttle: the hatch.
	if (APersonPawn* Person = GetPerson()) { Person->Use(); }
	else if (AStarshipPawn* Ship = GetStarship()) { if (Ship->IsShuttle()) { Ship->StepOutside(); } else { Ship->StandUp(); } }
}

void AStarshipPlayerController::OnSprintStarted() { bSprintHeld = true; }
void AStarshipPlayerController::OnSprintCompleted() { bSprintHeld = false; }

void AStarshipPlayerController::OnThrottle(const FInputActionValue& Value)
{
	ThrottleAxis = Value.Get<float>();
	if (AStarshipPawn* Ship = GetStarship())
	{
		Ship->AskSpeed(Ship->SpeedAsked() + Value.Get<float>() * ThrottleRate * GetWorld()->GetDeltaSeconds());
	}
}

void AStarshipPlayerController::OnThrottleWheel(const FInputActionValue& Value)
{
	if (APersonPawn* Person = GetPerson()) { Person->AdjustZoom(Value.Get<float>()); return; }
	if (AStarshipPawn* Ship = GetStarship())
	{
		// While free-looking the wheel frames the shot instead of changing speed.
		if (bFreeLookHeld)
		{
			Ship->AdjustChaseZoom(Value.Get<float>());
		}
		else
		{
			Ship->AskSpeed(Ship->SpeedAsked() + Value.Get<float>() * ThrottleWheelStep);
		}
	}
}

void AStarshipPlayerController::OnImpulse1() { if (AStarshipPawn* Ship = GetStarship()) Ship->AskSpeed(0.25); }
void AStarshipPlayerController::OnImpulse2() { if (AStarshipPawn* Ship = GetStarship()) Ship->AskSpeed(0.5); }
void AStarshipPlayerController::OnImpulse3() { if (AStarshipPawn* Ship = GetStarship()) Ship->AskSpeed(0.75); }
void AStarshipPlayerController::OnImpulse4() { if (AStarshipPawn* Ship = GetStarship()) Ship->AskSpeed(1.0); }

void AStarshipPlayerController::OnAllStop()
{
	if (APersonPawn* Person = GetPerson()) { Person->Brake(); return; }
	if (AStarshipPawn* Ship = GetStarship()) { Ship->AllStop(); }
}

void AStarshipPlayerController::OnReverse()
{
	if (AStarshipPawn* Ship = GetStarship())
	{
		Ship->AskSpeed(-Ship->Movement->ReverseThrottleLimit);
	}
}

void AStarshipPlayerController::OnWarpToggle()
{
	if (AStarshipPawn* Ship = GetStarship())
	{
		// The player taking the drive back ends the autopilot's leg: left on, it would go to warp again.
		if (Ship->AutopilotState != 0) { Ship->SetAutopilot(0, 0.0, 0.f); }
		Ship->LastOrder = AStarshipPawn::ELasting::Helm;
		if (Ship->WarpDrive)
		{
			Ship->WarpDrive->ToggleWarp();
		}
	}
}

void AStarshipPlayerController::OnWarpUp()
{
	if (AStarshipPawn* Ship = GetStarship())
	{
		if (Ship->WarpDrive)
		{
			Ship->WarpDrive->AdjustWarpFactor(WarpFactorStep);
		}
	}
}

void AStarshipPlayerController::OnWarpDown()
{
	if (AStarshipPawn* Ship = GetStarship())
	{
		if (Ship->WarpDrive)
		{
			Ship->WarpDrive->AdjustWarpFactor(-WarpFactorStep);
		}
	}
}

void AStarshipPlayerController::OnTimeUp()
{
	if (AStarshipPawn* Ship = GetStarship()) { Ship->StepTimeScale(1); }
	else if (UGameClockSubsystem* C = UGameClockSubsystem::Get(this)) { C->StepRequested(1); }
}

void AStarshipPlayerController::OnTimeDown()
{
	if (AStarshipPawn* Ship = GetStarship()) { Ship->StepTimeScale(-1); }
	else if (UGameClockSubsystem* C = UGameClockSubsystem::Get(this)) { C->StepRequested(-1); }
}

void AStarshipPlayerController::OnFireKeyStarted()
{
	// (While the mouse is a pointer its pane says when it is the trigger. What gets by that is a press on some part of the display.)
	if (UIRoot && UIRoot->IsPointing() && (IsInputKeyDown(EKeys::LeftMouseButton) || WasInputKeyJustPressed(EKeys::LeftMouseButton))) { return; }
	bFireKey = true; OnFirePhasersStarted();
}

void AStarshipPlayerController::OnFireKeyCompleted() { if (bFireKey) { bFireKey = false; OnFirePhasersCompleted(); } }

void AStarshipPlayerController::OnFirePhasersStarted()
{
	if (AStarshipPawn* Ship = GetStarship())
	{
		if (Ship->Weapons)
		{
			Firing = Ship->Weapons.Get(); Ship->Weapons->StartPhasers();
		}
	}
}

void AStarshipPlayerController::OnFirePhasersCompleted()
{
	if (UStarshipWeaponsComponent* Its = Firing.Get()) { Its->StopPhasers(); }
	Firing = nullptr;
}

void AStarshipPlayerController::OnFireTorpedo()
{
	if (APersonPawn* Person = GetPerson()) { Person->Jump(); return; }
	if (AStarshipPawn* Ship = GetStarship())
	{
		if (Ship->Weapons)
		{
			Ship->Weapons->FireTorpedo();
		}
	}
}

void AStarshipPlayerController::OnCycleTarget()
{
	if (AStarshipPawn* Ship = GetStarship())
	{
		if (Ship->Weapons)
		{
			Ship->Weapons->CycleTarget();
		}
	}
}

void AStarshipPlayerController::OnClearTarget()
{
	if (AStarshipPawn* Ship = GetStarship())
	{
		if (Ship->Weapons)
		{
			Ship->Weapons->ClearTarget();
		}
	}
}

void AStarshipPlayerController::OnCycleCamera()
{
	if (APersonPawn* Person = GetPerson()) { Person->CycleCamera(); return; }
	if (AStarshipPawn* Ship = GetStarship())
	{
		Ship->CycleCameraMode();
	}
}

void AStarshipPlayerController::OnFreeLookStarted()
{
	bFreeLookHeld = true;
}

void AStarshipPlayerController::OnFreeLookCompleted()
{
	bFreeLookHeld = false;
}

void AStarshipPlayerController::OnResetCamera()
{
	if (APersonPawn* Person = GetPerson()) { Person->ResetCamera(); return; }
	if (AStarshipPawn* Ship = GetStarship())
	{
		Ship->ResetCamera();
	}
}

void AStarshipPlayerController::OnToggleHUD()
{
	if (AHUD* H = GetHUD())
	{
		H->ShowHUD();
	}
}

void AStarshipPlayerController::OnToggleHelp()
{
	if (UIRoot) { UIRoot->TogglePanel(UControlsPanel::StaticClass()); }
}

void AStarshipPlayerController::OnToggleNavMarkers()
{
	if (AStarshipHUD* H = Cast<AStarshipHUD>(GetHUD())) { H->ToggleNavMarkers(); }
}

void AStarshipPlayerController::OnToggleMinimap()
{
	// M opens the full star chart; the minimap toggle lives in its sidebar and in "ship nav map".
	if (UIRoot) { UIRoot->TogglePanel(UStarChartPanel::StaticClass()); }
}

void AStarshipPlayerController::OnCycleNavTarget()
{
	if (AStarshipHUD* H = Cast<AStarshipHUD>(GetHUD())) { H->CycleNavTarget(); }
}

void AStarshipPlayerController::OnClearNavTarget()
{
	if (AStarshipHUD* H = Cast<AStarshipHUD>(GetHUD())) { H->ClearNavTarget(); }
}

void AStarshipPlayerController::OnJumpToNavTarget()
{
	if (AStarshipPawn* Ship = GetStarship())
	{
		Ship->JumpToNavTarget();
	}
}

void AStarshipPlayerController::OnToggleWarpVisuals()
{
	if (AStarshipPawn* Ship = GetStarship())
	{
		Ship->ToggleWarpVisualMode();
	}
}

void AStarshipPlayerController::OnVertical(const FInputActionValue& Value)
{
	VerticalInput = Value.Get<float>();
}

void AStarshipPlayerController::OnVerticalReleased(const FInputActionValue& Value)
{
	VerticalInput = 0.f;
}

void AStarshipPlayerController::OnThrusterFore(const FInputActionValue& Value) { ThrusterFore = Value.Get<float>(); }
void AStarshipPlayerController::OnThrusterForeReleased(const FInputActionValue& Value) { ThrusterFore = 0.f; }
void AStarshipPlayerController::OnThrusterSide(const FInputActionValue& Value) { ThrusterSide = Value.Get<float>(); }
void AStarshipPlayerController::OnThrusterSideReleased(const FInputActionValue& Value) { ThrusterSide = 0.f; }

void AStarshipPlayerController::OnOrbitHold()
{
	if (AStarshipPawn* Ship = GetStarship())
	{
		Ship->ToggleOrbitHold();
	}
}

void AStarshipPlayerController::OnCycleNavFilter()
{
	if (AStarshipHUD* H = Cast<AStarshipHUD>(GetHUD()))
	{
		H->CycleNavFilter();
	}
}

void AStarshipPlayerController::OnAutopilot()
{
	if (AStarshipPawn* Ship = GetStarship())
	{
		const UDockPilotComponent* Pilot = Ship->DockPilot; const bool bHad = Pilot && Pilot->HasCourse(); Ship->ToggleAutopilot(); Ship->LastOrder = AStarshipPawn::ELasting::Helm;
		// (From a dock she is taken out first, and that is said; and so is that there is no course after all.)
		const AStarshipHUD* H = Cast<AStarshipHUD>(GetHUD());
		if (Pilot && bHad != Pilot->HasCourse()) { Ship->HelmSays(bHad ? FString(Pilot->IsInside() ? TEXT("Course belayed, Captain. I'll stop her outside the doors.") : TEXT("Course belayed, Captain. All stop.")) : Pilot->SayCourse(H && H->NavTarget.IsValid() ? SlonkOrders::Named(*Ship, H->NavTarget.Get()) : FString(TEXT("open space")))); }
	}
}

void AStarshipPlayerController::OnShuttle()
{
	if (AStarshipPawn* Ship = GetStarship())
	{
		Ship->ToggleShuttle();
	}
}

void AStarshipPlayerController::OnScan()
{
	if (AStarshipPawn* Ship = GetStarship())
	{
		Ship->ToggleScan();
	}
}

void AStarshipPlayerController::OnSweep()
{
	if (AStarshipPawn* Ship = GetStarship()) { Ship->SensorSweep(); }
}

void AStarshipPlayerController::OnScienceLog()
{
	if (UIRoot) { UIRoot->TogglePanel(UScienceLogPanel::StaticClass()); }
}

void AStarshipPlayerController::OnEngineering()
{
	if (UIRoot) { UIRoot->TogglePanel(UEngineeringPanel::StaticClass()); }
}

void AStarshipPlayerController::OnTactical()
{
	if (UIRoot) { UIRoot->TogglePanel(UTacticalPanel::StaticClass()); }
}

void AStarshipPlayerController::OnHail()
{
	if (UIRoot) { UIRoot->TogglePanel(UHailPanel::StaticClass()); }
}

void AStarshipPlayerController::OnMedical()
{
	if (UIRoot) { UIRoot->TogglePanel(UMedicalPanel::StaticClass()); }
}

void AStarshipPlayerController::OnCrew()
{
	if (UIRoot) { UIRoot->TogglePanel(UCrewPanel::StaticClass()); }
}

void AStarshipPlayerController::OnMissions()
{
	if (UIRoot) { UIRoot->TogglePanel(UMissionPanel::StaticClass()); }
}

void AStarshipPlayerController::OnMsd()
{
	if (UIRoot) { UIRoot->TogglePanel(UMsdPanel::StaticClass()); }
}

void AStarshipPlayerController::OnAlertGreen() { if (AStarshipPawn* S = Cast<AStarshipPawn>(GetPawn())) { if (S->Systems) { S->Systems->SetAlert(EAlertState::Green); } } }
void AStarshipPlayerController::OnAlertYellow() { if (AStarshipPawn* S = Cast<AStarshipPawn>(GetPawn())) { if (S->Systems) { S->Systems->SetAlert(EAlertState::Yellow); } } }
void AStarshipPlayerController::OnAlertRed() { if (AStarshipPawn* S = Cast<AStarshipPawn>(GetPawn())) { if (S->Systems) { S->Systems->SetAlert(EAlertState::Red); } } }

void AStarshipPlayerController::OnMenu()
{
	if (!UIRoot) { return; }
	// (The list of orders is the first thing to go.)
	if (UOrderList* L = UIRoot->GetOrders(); L && L->IsUp()) { L->Shut(); return; }
	if (UIRoot->IsMenuOpen()) { UIRoot->CloseAll(); } else { UIRoot->PushMenu<UMainMenuPanel>(); }
}

void AStarshipPlayerController::OnTractorBeam()
{
	if (APersonPawn* Person = GetPerson()) { Person->ToggleBoots(); return; }
	if (AStarshipPawn* Ship = Cast<AStarshipPawn>(GetPawn()))
	{
		Ship->ToggleTractorBeam();
	}
}
