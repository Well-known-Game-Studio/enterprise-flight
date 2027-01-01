// Slonk - player settings that persist between sessions (how the LCARS panels are set and move, the ground's detail),
// with a save slot behind them.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "GameFramework/SaveGame.h"
#include "BridgeDisplays.h"
#include "LcarsTheme.h"
#include "SlonkSettings.generated.h"

/** Orders by voice (CaptainsVoice.h): none, while a key or the button is held, or whatever is said. */
UENUM()
enum class EVoiceOrders : uint8 { Off, Held, Always };

enum class ECrewReports : uint8 { Off, Emergencies, Direct, All };

UCLASS()
class SLONK_API USlonkSettingsSaveGame : public USaveGame
{
	GENERATED_BODY()

public:
	/** ELcarsTypeface: 0 is the default, and what a save that chose nothing says. (Until the panels had two faces of type
	 *  together, 0 was Roboto throughout, their default then: those saves get the new default too.) */
	UPROPERTY() uint8 Typeface = 0;
	/** ELcarsMotion. */
	UPROPERTY() uint8 Motion = 0;
	/** The ground detail as saves before GroundReach kept it. A save keeps only what differs from these defaults, so this
	 *  default must stay what those builds had (2, their default and their farthest): a save without it said 2. */
	UPROPERTY() uint8 GroundDetail = 2;
	/** The ground's rocks and plants drawn this many thinned levels beyond their own (slonk.Scatter.FarLevels), plus
	 *  one: 0, the default, never differs from a saved value, so every save keeps it and a later change of the settings'
	 *  default cannot move a player's choice. 0 in a save from before it. */
	UPROPERTY() uint8 GroundReach = 0;
	/** 1: the mouse flies the ship, and is no pointer. */
	UPROPERTY() uint8 MouseFlies = 0;
	/** 1: the corner display stays on the tab that was picked, whatever there is to be seen on another. */
	UPROPERTY() uint8 CornerStays = 0;
	/** 1: the corner display in words alone. */
	UPROPERTY() uint8 CornerWords = 0;
	/** EVoiceOrders. */
	UPROPERTY() uint8 Voice = 0;
	// Zero means an older save. Store mode plus one so Off survives a restart.
	UPROPERTY() uint8 Reports = 0;
	UPROPERTY() uint8 SpeechPercent = 0;
	/** What the captain had on their own display on the bridge (EBridgePanel), plus one; 0 in a save from before it. */
	UPROPERTY() uint8 CaptainsPanel = 0;
};

/** Loads the settings at start-up, applies them, and saves on every change. */
UCLASS()
class SLONK_API USlonkSettingsSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	ELcarsTypeface GetTypeface() const { return Typeface; }
	void SetTypeface(ELcarsTypeface Face);
	/** How much the panels move. */
	ELcarsMotion GetMotion() const { return Motion; }
	void SetMotion(ELcarsMotion InMotion);

	/** How far the ground's rocks and plants reach: 0 near (each class on its own levels), 1 far, 2 farther, 3
	 *  farthest, 4 to the horizon. Each step about doubles the trees' reach; Horizon takes as many more of their levels
	 *  as the world needs (they snap to its chunk sizes) for the trees to reach 20 km and more
	 *  (SlonkScatter::HorizonTreeReachCm). Each costs the GPU its drawing and the workers its building; the trees past a
	 *  couple of kilometres are a handful of triangles apiece (SlonkPlants' far crown). */
	int32 GetGroundDetail() const { return GroundDetail; }
	void SetGroundDetail(int32 Levels);
	/** Whether the mouse is a pointer on the flight display (held on the right button it steers), or steers all the time. */
	bool IsPointer() const { return bPointer; }
	void SetPointer(bool bIs);
	/** Whether the corner display changes to another tab by itself, when that has something that will not wait. */
	bool DoesCornerTurn() const { return bCornerTurns; }
	void SetCornerTurns(bool bDoes);
	/** Whether it is drawn, or in words alone. */
	bool IsCornerDrawn() const { return bCornerDrawn; }
	void SetCornerDrawn(bool bIs);
	/** What the captain's own display on the bridge shows, as it was chosen the last time. */
	EBridgePanel GetCaptainsPanel() const { return CaptainsPanel; }
	void SetCaptainsPanel(EBridgePanel Which);
	/** Whether orders are taken by voice, and when the microphone listens for them. */
	EVoiceOrders GetVoice() const { return Voice; }
	void SetVoice(EVoiceOrders InVoice);
	ECrewReports GetReports() const { return Reports; }
	int32 GetSpeechPercent() const { return SpeechPercent; }
	void SetReports(ECrewReports Mode);
	void SetSpeechPercent(int32 Percent);
	static constexpr int32 DefaultSpeechPercent = 110;
	static bool AllowsSpeech(ECrewReports Mode, bool bEmergency, bool bAside)
	{
		return Mode == ECrewReports::All || (Mode == ECrewReports::Direct && !bAside) ||
			(bEmergency && Mode != ECrewReports::Off);
	}
	/** What a player who has not chosen gets. */
	static constexpr int32 DefaultGroundDetail = 3;

private:
	void Save() const;
	ELcarsTypeface Typeface = ELcarsTypeface::Lcars;
	ELcarsMotion Motion = ELcarsMotion::Full;
	int32 GroundDetail = DefaultGroundDetail;
	bool bPointer = true, bCornerTurns = true, bCornerDrawn = true;
	EBridgePanel CaptainsPanel = FBridgeDisplays().Mine;
	EVoiceOrders Voice = EVoiceOrders::Off;
	ECrewReports Reports = ECrewReports::All;
	int32 SpeechPercent = DefaultSpeechPercent;
	static const TCHAR* SlotName;
};
