// Slonk - the LCARS panels: main menu, controls, settings, science log, engineering, tactical, medical, turbolift.

#pragma once

#include "CoreMinimal.h"
#include "LcarsBrowser.h"
#include "LcarsPanel.h"
#include "LcarsPanels.generated.h"

class UScrollBox;
enum class EShipSystem : uint8;

/** Escape: how the ship is, the way to every other panel with a word on how things are there, and the bridge's log. */
UCLASS()
class SLONK_API UMainMenuPanel : public ULcarsPanel
{
	GENERATED_BODY()

protected:
	virtual void BuildContent() override;
	virtual void Refresh() override;
	virtual FString PanelTitle() const override { return TEXT("Main Computer"); }
	virtual FString CloseLabel() const override { return TEXT("Resume"); }
	/** The keys that open the other panels in flight open them from here (a menu keeps the ship's own keys from the ship). */
	virtual bool OnKey(const FKey& Key, bool bShift) override
	{
		const TCHAR* To = Key == EKeys::M ? TEXT("Star Chart") : Key == EKeys::Hyphen ? TEXT("Missions") : Key == EKeys::Equals ? TEXT("Crew") : Key == EKeys::Slash ? TEXT("Science Log") : Key == EKeys::H ? TEXT("Controls") : nullptr;
		return To ? ClickButton(To) : Super::OnKey(Key, bShift);
	}
	virtual FString HintText() const override { return TEXT("Escape resumes      M  star chart      -  missions      =  crew      /  science log      H  controls"); }

private:
	UPROPERTY() TObjectPtr<UVerticalBox> LogBox;
	int32 LastLogRevision = -1, CrewRevision = -1;
	FString CrewLine;
};

/** H: every key and what it does, in columns; and on a page of its own what may be typed at the console (`ship help`). */
UCLASS()
class SLONK_API UControlsPanel : public ULcarsPanel
{
	GENERATED_BODY()

public:
	enum EPage { Keys, Commands };
	void ShowPage(int32 Page);

protected:
	virtual void BuildContent() override;
	virtual void NativeOnActivated() override;
	virtual void NativeOnDeactivated() override;
	void BuildKeys();
	/** What the mouse does in flight, and what the keys were last written out for. */
	bool IsPointer() const;
	bool bOfPointer = true;
	void BuildCommands();
	UPROPERTY() TObjectPtr<UVerticalBox> PageBox;
	virtual FString PanelTitle() const override { return TEXT("Helm and Systems Controls"); }
	virtual FLinearColor FrameColor() const override { return Lcars::Periwinkle; }
};

/** Settings: how the panels are set and move, the ground's detail and the HUD's overlays, from the main menu. */
UCLASS()
class SLONK_API USettingsPanel : public ULcarsPanel
{
	GENERATED_BODY()

protected:
	virtual void BuildContent() override;
	virtual FString PanelTitle() const override { return TEXT("Settings"); }
	virtual FLinearColor FrameColor() const override { return Lcars::Tan; }
	virtual FVector2D PanelSize() const override { return FVector2D(1480.0, 900.0); }
	virtual void NativeOnActivated() override;

private:
	/** A row of choices, under what they are of and a word about it; the current one is lit. OnPick gets the index and
	 *  returns the new current index. The word about it is handed back: it may have to be written again. */
	class URichTextBlock* AddChoiceRow(UVerticalBox* Into, const FString& Label, const FString& Note, const TArray<FString>& Choices, int32 Current, TFunction<int32(int32)> OnPick);
	struct FChoiceRow { TArray<ULcarsButton*> Buttons; int32 Current = 0; };
	TArray<FChoiceRow> Rows;
	void Light(const FChoiceRow& Row);
	UPROPERTY() TObjectPtr<class URichTextBlock> OfReports;
	FString AboutReports() const;
};

/** /: the science catalogue, by kind, and the record chosen in full. */
UCLASS()
class SLONK_API UScienceLogPanel : public ULcarsBrowser
{
	GENERATED_BODY()

protected:
	virtual void BuildContent() override;
	virtual void Refresh() override;
	virtual FString PanelTitle() const override { return TEXT("Science Log"); }
	virtual FLinearColor FrameColor() const override { return Lcars::Gold; }
	virtual void GatherRows() override;
	virtual int32 RowCount() const override { return Rows.Num(); }
	virtual FLcarsRow RowAt(int32 Index) const override;
	virtual int32 ChosenRow() const override;
	virtual void Choose(int32 Index) override;
	virtual FString ListTitle() const override;
	virtual FString EmptyText() const override;
	virtual FString ListKey() const override;
	virtual FString Subject() const override { return Selected; }
	virtual FString PageKey() const override { return ListKey(); }
	virtual void FillReading() override;
	virtual void FillAside() override;
	virtual float AsideWidth() const override { return 380.f; }

private:
	const class UScienceLogSubsystem* Log() const;
	void ShowGroup(int32 Group);
	/** Whether a record belongs under a tab. */
	static bool InGroup(const struct FScanRecord& R, int32 Group);
	/** What the list shows: places in the log, the newest first. */
	TArray<int32> Rows;
	int32 Show = 0;
	FString Selected;
	int32 LastCount = -1;
};

/** , : the chief engineer's board. Every system's integrity and power share, the orders to divert power and send the
 *  damage-control team, the stores, and the bridge log of what the senior staff reported. */
UCLASS()
class SLONK_API UEngineeringPanel : public ULcarsPanel
{
	GENERATED_BODY()

protected:
	virtual void BuildContent() override;
	virtual void Refresh() override;
	virtual void NativeOnDeactivated() override;
	virtual FString PanelTitle() const override { return TEXT("Engineering"); }
	virtual FLinearColor FrameColor() const override { return Lcars::Tan; }

private:
	struct FSystemRow
	{
		ULcarsButton* PowerButton = nullptr;
		ULcarsButton* RepairButton = nullptr;
		ULcarsButton* Source = nullptr;
		ULcarsButton* Reserve = nullptr;
		ULcarsButton* Bypass = nullptr;
		ULcarsButton* Push = nullptr;
		ULcarsButton* Second = nullptr;
		ULcarsButton* Breakers[2] = {};
		UBorder* Branch[2] = {};
		int32 Displayed[2] = { -1, -1 };
	};
	UTextBlock* TrunkReadout[2] = {};
	UButton* StopButton = nullptr;
	int32 PendingSource = INDEX_NONE;
	TArray<FSystemRow> Rows;
	UPROPERTY() TObjectPtr<UVerticalBox> LogBox;
	int32 LastLogCount = -1;
	UPROPERTY() TObjectPtr<UButton> AutoRepairButton;
	UPROPERTY() TObjectPtr<UButton> ResupplyButton;
};

/** The turbolift: where to, from wherever the crew member stands. Opened with F at a lift door. */
UCLASS()
class SLONK_API UTurboliftPanel : public ULcarsPanel
{
	GENERATED_BODY()

protected:
	virtual void BuildContent() override;
	virtual void NativeOnActivated() override;
	virtual FString PanelTitle() const override { return TEXT("Turbolift"); }
	virtual FLinearColor FrameColor() const override { return Lcars::Tan; }
	virtual FVector2D PanelSize() const override { return FVector2D(1240.0, 900.0); }
	/** (Tab does not go from stop to stop: each is a journey.) */
	virtual bool OnKey(const FKey& Key, bool bShift) override { return false; }
	virtual FString HintText() const override { return TEXT("Up, Down: a stop      Enter: go there      F at any lift door: this panel      Esc: stay here"); }

private:
	UPROPERTY() TObjectPtr<ULcarsList> Decks;
	TArray<bool> Reached;
	FString Here;
};

/** ; : the chief medical officer's board. The crew by condition, sickbay and its supplies, life support and the air,
 *  the senior staff and who is standing in for whom, triage, and the medical and operations reports. */
UCLASS()
class SLONK_API UMedicalPanel : public ULcarsPanel
{
	GENERATED_BODY()

protected:
	virtual void BuildContent() override;
	virtual void Refresh() override;
	virtual FString PanelTitle() const override { return TEXT("Sickbay and Life Support"); }
	virtual FLinearColor FrameColor() const override { return Lcars::Sky; }

private:
	UPROPERTY() TObjectPtr<UButton> TriageButton;
	UPROPERTY() TObjectPtr<UButton> ResupplyButton;
	UPROPERTY() TObjectPtr<UVerticalBox> LogBox;
	UPROPERTY() TObjectPtr<UVerticalBox> StaffBox;
	int32 LastLogRevision = -1;
	FString LastStaff;
	void FillStaff();
};

/** . : the tactical officer's board. Alert state, shields and weapons, the locked target, and the contacts in range,
 *  any of which can be locked by pressing it. */
UCLASS()
class SLONK_API UTacticalPanel : public ULcarsPanel
{
	GENERATED_BODY()

protected:
	virtual void BuildContent() override;
	virtual void Refresh() override;
	virtual FString PanelTitle() const override { return TEXT("Tactical"); }
	virtual FLinearColor FrameColor() const override { return Lcars::Red; }

public:
	/** Whom the bridge has within reach, and how far off each is, the nearest first. */
	static void FindContacts(const AStarshipPawn& Us, TArray<TPair<AActor*, double>>& Out);

private:
	struct FContact { TWeakObjectPtr<AActor> Actor; double Distance = 0.0; };
	TArray<FContact> Contacts;
	UPROPERTY() TObjectPtr<ULcarsList> List;
	UPROPERTY() TArray<TObjectPtr<UButton>> AlertButtons;
	TArray<ULcarsButton*> ReinforceButtons;
	float ContactsTimer = 0.f;
	void GatherContacts();
	/** The torpedo tubes there are, each with how near it is to ready. */
	void ShowTubes();
	UPROPERTY() TObjectPtr<UVerticalBox> Tubes;
	FLcarsRow ContactRow(int32 Index) const;
	void Press(int32 Index);
};
