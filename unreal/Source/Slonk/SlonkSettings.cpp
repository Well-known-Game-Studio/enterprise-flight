// Slonk - settings subsystem.

#include "SlonkSettings.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"

const TCHAR* USlonkSettingsSubsystem::SlotName = TEXT("Settings");

namespace
{
	/** The ground detail goes to the terrain through its console variable (UPlanetTerrainComponent watches it). */
	void ApplyGroundDetail(int32 Levels)
	{
		if (IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(TEXT("slonk.Scatter.FarLevels"))) { V->Set(Levels, ECVF_SetByGameSetting); }
	}
}

void USlonkSettingsSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (UGameplayStatics::DoesSaveGameExist(SlotName, 0))
	{
		if (const USlonkSettingsSaveGame* S = Cast<USlonkSettingsSaveGame>(UGameplayStatics::LoadGameFromSlot(SlotName, 0)))
		{
			Typeface = (ELcarsTypeface)FMath::Min((int32)S->Typeface, 2);
			Motion = (ELcarsMotion)FMath::Min((int32)S->Motion, 2);
			// A save from before GroundReach: its 2 (unsaved, so its default, or its farthest) is today's default; less was
			// a choice to keep.
			const int32 Legacy = S->GroundDetail == 2 ? DefaultGroundDetail : (int32)S->GroundDetail;
			GroundDetail = FMath::Clamp(S->GroundReach > 0 ? (int32)S->GroundReach - 1 : Legacy, 0, 4);
			bPointer = S->MouseFlies == 0; bCornerTurns = S->CornerStays == 0; bCornerDrawn = S->CornerWords == 0; if (S->CaptainsPanel > 0 && S->CaptainsPanel <= (uint8)EBridgePanel::Count) { CaptainsPanel = (EBridgePanel)(S->CaptainsPanel - 1); } Voice = (EVoiceOrders)FMath::Min((int32)S->Voice, 2);
			if (S->Reports >= 1 && S->Reports <= 4) { Reports = ECrewReports(S->Reports - 1); }
			if (S->SpeechPercent) { SpeechPercent = FMath::Clamp(int32(S->SpeechPercent), 85, 130); }
		}
	}
	Lcars::SetTypeface(Typeface);
	Lcars::SetMotion(Motion);
	ApplyGroundDetail(GroundDetail);
	UE_LOG(LogTemp, Log, TEXT("Settings: typeface %s, motion %s, ground detail %d"), Lcars::TypefaceName(Typeface), Lcars::MotionName(Motion), GroundDetail);
}

void USlonkSettingsSubsystem::SetTypeface(ELcarsTypeface Face)
{
	Typeface = Face;
	Lcars::SetTypeface(Face);
	Save();
}

void USlonkSettingsSubsystem::SetMotion(ELcarsMotion InMotion)
{
	Motion = InMotion;
	Lcars::SetMotion(InMotion);
	Save();
}

void USlonkSettingsSubsystem::SetGroundDetail(int32 Levels)
{
	GroundDetail = FMath::Clamp(Levels, 0, 4);
	ApplyGroundDetail(GroundDetail);
	Save();
}

void USlonkSettingsSubsystem::SetPointer(bool bIs) { bPointer = bIs; Save(); }
void USlonkSettingsSubsystem::SetCornerTurns(bool bDoes) { bCornerTurns = bDoes; Save(); }
void USlonkSettingsSubsystem::SetCornerDrawn(bool bIs) { bCornerDrawn = bIs; Save(); }
void USlonkSettingsSubsystem::SetCaptainsPanel(EBridgePanel Which) { if (Which != CaptainsPanel && Which < EBridgePanel::Count) { CaptainsPanel = Which; Save(); } }
void USlonkSettingsSubsystem::SetVoice(EVoiceOrders InVoice) { Voice = InVoice; Save(); }

void USlonkSettingsSubsystem::SetReports(ECrewReports Mode)
{
	if (Mode <= ECrewReports::All) { Reports = Mode; Save(); }
}

void USlonkSettingsSubsystem::SetSpeechPercent(int32 Percent)
{
	SpeechPercent = FMath::Clamp(Percent, 85, 130);
	Save();
}

void USlonkSettingsSubsystem::Save() const
{
	USlonkSettingsSaveGame* S = Cast<USlonkSettingsSaveGame>(UGameplayStatics::CreateSaveGameObject(USlonkSettingsSaveGame::StaticClass()));
	if (!S) { return; }
	S->Typeface = (uint8)Typeface;
	S->Motion = (uint8)Motion;
	S->GroundDetail = (uint8)FMath::Min(GroundDetail, 2);
	S->GroundReach = (uint8)(GroundDetail + 1);
	S->MouseFlies = bPointer ? 0 : 1; S->CornerStays = bCornerTurns ? 0 : 1; S->CornerWords = bCornerDrawn ? 0 : 1; S->CaptainsPanel = (uint8)CaptainsPanel + 1; S->Voice = (uint8)Voice;
	S->Reports = uint8(Reports) + 1;
	S->SpeechPercent = uint8(SpeechPercent);
	UGameplayStatics::SaveGameToSlot(S, SlotName, 0);
}
