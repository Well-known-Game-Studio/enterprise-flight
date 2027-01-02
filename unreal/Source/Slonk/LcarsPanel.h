// Slonk - the LCARS panel: an activatable CommonUI window with the elbowed Okudagram frame, a column of buttons that
// takes any number of them, and a content area for the panel's own widgets. Design in docs/ui-design.md.

#pragma once

#include "CoreMinimal.h"
#include "CommonActivatableWidget.h"
#include "LcarsTheme.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "LcarsPanel.generated.h"

class UOverlay;
class USizeBox;
class UCanvasPanel;
class UVerticalBox;
class UHorizontalBox;
class UBorder;
class UTextLayoutWidget;
class UButton;
class UScrollBox;
class UTextBlock;
class UProgressBar;
class AStarshipPawn;
class AStarshipHUD;
class ULcarsButton;
class ULcarsList;
class ULcarsReveal;
class USlonkUIRoot;

/** Binds a C++ callable to a UButton's dynamic OnClicked. */
UCLASS()
class ULcarsButtonBinding : public UObject
{
	GENERATED_BODY()

public:
	TFunction<void()> Fn;
	FString Label;
	TWeakObjectPtr<UButton> Button;
	/** (A copy is called: what a button does may take the button away, and its binding with it.) */
	UFUNCTION() void Fire() { if (Fn) { const TFunction<void()> Do = Fn; Do(); } }
};

/**
 * Base of every menu, window and popup. Built entirely in code in Initialize: a dimmed backdrop, then a fixed-size
 * frame (PanelSize, drawn smaller where the window has not the room for it) with the top-left and bottom-left elbows, a
 * title bar, a column of buttons and the black content box whose rounded corner cuts the elbows' inner curve.
 * Subclasses override BuildContent to fill Content, AddTab for their views and AddSidebarButton for their actions; the
 * base adds Close below them. Escape, the B button or Start closes it; while any panel is active CommonUI routes input
 * to the UI with the cursor shown, and the ship's controls are suspended.
 */
UCLASS(Abstract)
class SLONK_API ULcarsPanel : public UCommonActivatableWidget
{
	GENERATED_BODY()

public:
	/** Something said while this is open: it stands where the hints are for a while. What is longer than the line is
	 *  shown a piece at a time, and what is said together one after the other; what is said later takes their place. */
	void Notice(const FString& Text, const FLinearColor& Color, float Seconds);
	ULcarsPanel();
	virtual bool Initialize() override;
	virtual TOptional<FUIInputConfig> GetDesiredInputConfig() const override;
	virtual UWidget* NativeGetDesiredFocusTarget() const override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply NativeOnPreviewMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual void NativeOnActivated() override;
	virtual void NativeOnDeactivated() override;

	UFUNCTION(BlueprintCallable, Category = "LCARS") void Close() { DeactivateWidget(); }
	void SetTitle(const FString& Title);
	/** An action's block, in the lower part of the column; returns the button so its colour or label can change later. */
	UButton* AddSidebarButton(const FString& Label, const FLinearColor& Color, TFunction<void()> OnClick);
	/** A view's block, in the upper part of the column, tall, with a count at its right; returns the tab's number. */
	int32 AddTab(const FString& Label, const FLinearColor& Color, TFunction<void()> OnClick);
	/** Which tab is marked as the one shown (-1: none). */
	void SetTab(int32 Tab);
	int32 GetTab() const { return TabOn; }
	void SetTabCount(int32 Tab, const FString& Count);
	/** Bind any UButton made elsewhere to a callable. */
	void Bind(UButton* Button, TFunction<void()> OnClick, const FString& Label = FString());
	/** Drop the binding of a button that is about to go (a rebuilt list), so the callbacks do not pile up. */
	void Unbind(UButton* Button);
	/** Drop the bindings of every button in a box whose content is about to go. */
	void UnbindIn(UPanelWidget* Box);
	/** Fire the button whose label (as bound, or as currently shown) matches, or press the row of a list that does,
	 *  case-insensitively, a whole match before a beginning; for the console and scripts. */
	bool ClickButton(const FString& Label);
	UVerticalBox* GetContent() const { return Content; }

	// ---- the keys ----
	/** A key, or a button of the gamepad: what it does here, and whether it did anything. Held down, it goes on only
	 *  through lists and pages: it does not go on choosing, carrying out or closing. */
	bool PressKey(const FKey& Key, bool bShift = false, bool bRepeat = false);
	/** The arrow keys can be on any button there is, and on any row: Enter presses it. */
	void Hold(UButton* Button);
	void HoldRow(ULcarsList* In, int32 Row);
	void LetGo();
	bool IsHolding() const { return Held.List || Held.Button.IsValid(); }
	/** What is held, by the name it answers to. */
	FString HeldName() const;
	/** Go to the nearest that way, or to the first there is when nothing is held. False when there is nothing that way. */
	bool HoldNext(const FVector2f& Way);
	/** Where widgets are, laid out afresh from the panel down. (What has been scrolled out of sight is not painted, and
	 *  a widget's own geometry is where it was when it last was.) Known keeps what has been found on the way. */
	bool WhereIs(const UWidget* Widget, FSlateRect& Out, TMap<const SWidget*, FGeometry>& Known) const;
	/** Moves everything that moves on by a frame. */
	virtual void Tend(float Dt);
	/** One frame: what it shows read, what moves moved on, and the whole measured again. (NativeTick calls it; a test has no
	 *  ticks.) Scale is the window's, for the first frame, before the panel has a place of its own. */
	void MoveOn(float Dt, float Scale = 1.f);
	/** Read what it shows afresh. Called every frame while active, for panels that show live data. */
	virtual void Refresh() {}

	/** One of the game instance's subsystems. (A test has no game instance, and puts its own in StandIns: the real ones
	 *  read the player's saves, and write them.) */
	template <typename T> T* System() const { return Cast<T>(SystemOf(T::StaticClass())); }
	UGameInstanceSubsystem* SystemOf(UClass* Class) const;
	/** The same for a ship, with no panel up: of the game that she is in. */
	template <typename T> static T* SystemFor(const AStarshipPawn& Us) { return Cast<T>(SystemFor(Us, T::StaticClass())); }
	static UGameInstanceSubsystem* SystemFor(const AStarshipPawn& Us, UClass* Class);
	static TArray<TWeakObjectPtr<UGameInstanceSubsystem>> StandIns;
	/** (And a ship of its own, with no player to fly her.) */
	static TWeakObjectPtr<AStarshipPawn> StandInShip;

	AStarshipPawn* GetShip() const;
	AStarshipHUD* GetHUD() const;
	USlonkUIRoot* GetUIRoot() const;
	/** What came of an order given here: on the hint line, and on the flight display while it still stands. */
	void Say(const FString& Text, bool bGood = true, float Seconds = 10.f) const;
	/** Read to the captain by one of the crew; false when nobody can be heard. (ReadOut: the last that was to be.) */
	bool Tell(const TArray<FString>& Said);
	TArray<FString> ReadOut;
	/** Whether the crew's voices are there to read anything. */
	static bool CanTell(const AStarshipPawn* Us);
	/** Whether the captain is being read to just now. */
	bool IsTelling() const;
	/** (A test has nobody to read: what would be read counts as heard.) */
	static bool bStandInTold;
	/** Whether the captain is listened to, by the settings: what can be said is then named on the hint line. */
	bool IsByVoice() const;

	virtual FVector2D PanelSize() const { return FVector2D(1805.0, 994.0); }
	/** More of everything than there is room for (slonk.UI.Crowd): how much more, or 0. */
	static int32 Crowd();

	// For the tests, which look for what cannot be reached.
	UScrollBox* GetSideScroll() const { return SideScroll; }
	USizeBox* GetFrame() const { return Frame; }
	const TArray<TObjectPtr<ULcarsButtonBinding>>& GetBindings() const { return Bindings; }
	/** What stands on the hint line now. */
	FString HintNow() const;
	/** How many buttons are out of sight above (0) and below (1). */
	int32 MoreButtons(int32 End) const { return More[End].Count; }

protected:
	/** Fill Content (and the sidebar). Called once from Initialize after the frame exists. */
	virtual void BuildContent() {}
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual FString PanelTitle() const { return TEXT("LCARS"); }
	virtual FLinearColor FrameColor() const { return Lcars::Tan; }
	/** What stands in the block at the top right, and the line in the bottom bar. */
	virtual FString StatusText() const;
	virtual FString HintText() const { return TEXT("Arrows: go to a button      Enter: press it      Esc: close"); }
	virtual bool HasClose() const { return true; }
	virtual FString CloseLabel() const { return TEXT("Close"); }
	/** Keys that close the panel (Escape and the gamepad's B / Start by default). */
	virtual bool IsCloseKey(const FKey& Key) const;
	/** A key the panel has a use for (before the close keys are looked at). The base goes from tab to tab. */
	virtual bool OnKey(const FKey& Key, bool bShift);
	/** Where to look for the first button to hold when none is, going that way. */
	virtual TArray<UPanelWidget*> HoldFirstIn(const FVector2f& Way) const;
	/** Whether the arrow keys go through this list's rows as they do through buttons (the panel may do it itself). */
	virtual bool HoldsRowsOf(const ULcarsList* In) const { return true; }
	/** Whether to hold nothing any more when there is nothing further that way (the keys then have other work). */
	virtual bool LetsGoPast(const FVector2f& Way) const { return false; }
	/** Hold the button of this name as soon as there is one (what it stands in is about to be filled afresh). */
	void HoldNamed(const FString& Name) { LetGo(); Held.Name = Name; }
	/** The row held in this list, or none. */
	int32 HeldRowIn(const ULcarsList* In) const { return In && Held.List == In ? Held.Row : INDEX_NONE; }
	/** Whether a button or a row is being pressed just now: nothing is to be filled again under the pointer. */
	bool IsPressing() const;

	/** A labelled row of text under Content: "LABEL   value". OutValue receives the value block. */
	UHorizontalBox* AddRow(UVerticalBox* Into, const FString& Label, const FString& Value, const FLinearColor& ValueColor = Lcars::Ink, float Size = 15.f, UTextBlock** OutValue = nullptr);
	/** A row whose value is re-read every frame while the panel is up. */
	void AddLiveRow(UVerticalBox* Into, const FString& Label, TFunction<FString()> Value, const FLinearColor& ValueColor = Lcars::Ink, float Size = 15.f);
	struct FLiveText { UTextBlock* Text = nullptr; TFunction<FString()> Fn; FString Last; };
	TArray<FLiveText> Live;
	UTextBlock* AddLine(UVerticalBox* Into, const FString& Text, float Size, const FLinearColor& Color, bool bBold = true, bool bUpper = false, float PadTop = 0.f);
	/** The row of figures at the head of the content: "STARFLEET'S REGARD  +46". Read again every frame. */
	void AddFigure(const FString& Label, TFunction<FString()> Value);
	/** Put a widget under what a box has, let in from the left after what was put before it (since Arrive began). */
	void Put(UVerticalBox* Into, UWidget* Widget, float PadTop = 0.f, float PadBottom = 0.f, bool bFill = false);
	/** Whether what is put from now on arrives, or is simply there (the same thing read again). */
	void Arrive(bool bYes) { bArrive = bYes; Arrived = 0; }
	/** A list this panel keeps: moved on with the rest, and its rows to be pressed by name. */
	ULcarsList* MakeList();
	/** A large button with its label at the left and a word more at the right ("HEAR IT   a sitting"), of a height and,
	 *  if it is not to fill what it is put in, a width. The widget to put; OutButton is the button in it. */
	UWidget* MakePill(const FString& Label, const FString& Small, const FLinearColor& Color, TFunction<void()> OnClick, const FVector4& Radii, float Height = 62.f, float Width = 0.f, ULcarsButton** OutButton = nullptr);
	/** A line to choose: a bar of its colour, what it is, and what it costs in a word or two; it takes the lines it needs. */
	UWidget* MakeChoice(const FString& Text, const FString& Price, const FLinearColor& Color, bool bOn, TFunction<void()> OnClick, bool bEnabled = true, const FString& Name = FString(), int32 Number = 0);
	/** The bar at the left of a line, with the number that the line goes by, if it has one: the key for it, and what the captain says. */
	UWidget* MakeNumber(int32 Number, const FLinearColor& Color, float Width);
	/** A small card to put on or take off: who, and what they are. */
	UWidget* MakeChip(const FString& Text, const FString& Sub, bool bOn, TFunction<void()> OnClick, const FString& Name = FString());
	/** A widget held to a size (0: its own). */
	USizeBox* Sized(UWidget* Widget, float Width, float Height = 0.f);
	/** Columns side by side, over the rest of a box; and one of them, of a width (0: what the others leave). It scrolls
	 *  when there is more in it than it has room for, unless what is put in it is to fill it. */
	UHorizontalBox* AddColumns(UVerticalBox* Into);
	UVerticalBox* AddColumn(UHorizontalBox* Into, float Width, bool bScroll = true, UScrollBox** OutScroll = nullptr);
	void AddHeading(UVerticalBox* Into, const FString& Text, float PadTop = 18.f);
	/** A line or more to be read, wrapped, with *marked* words. */
	void AddNote(UVerticalBox* Into, const FString& Text, const FLinearColor& Color = Lcars::Dim, float Size = Lcars::NoteType, float PadTop = 0.f);
	/** A measured thing: a well with its name, a bar that follows it and what there is to say of it, all read again
	 *  every frame. Level gives how full the bar is and may give its colour; Extra goes at the end of the well. */
	UWidget* AddGauge(UVerticalBox* Into, const FString& Label, TFunction<float(FLinearColor&)> Level, TFunction<FString()> Text, float LabelW = 170.f, float TextW = 0.f, UWidget* Extra = nullptr);
	/** A destination: a block of its colour, its name, and a line about it read again every frame. */
	UWidget* MakeTile(const FString& Label, const FLinearColor& Color, TFunction<FString()> Line, TFunction<void()> OnClick, float Height = 104.f);
	struct FLiveBar { UProgressBar* Bar = nullptr; UBorder* Cap = nullptr; TFunction<float(FLinearColor&)> Fn; float Now = 0.f; FLinearColor Color = FLinearColor::Transparent; };
	TArray<FLiveBar> LiveBars;
	/** The columns that scroll (AddColumn), for the keys that read on. */
	TArray<TWeakObjectPtr<UScrollBox>> Reads;

	UPROPERTY() TObjectPtr<UOverlay> Root;
	UPROPERTY() TObjectPtr<USizeBox> Frame;
	UPROPERTY() TObjectPtr<UCanvasPanel> Canvas;
	UPROPERTY() TObjectPtr<UScrollBox> SideScroll;
	UPROPERTY() TObjectPtr<UVerticalBox> Sidebar;
	UPROPERTY() TObjectPtr<UBorder> SidebarFiller;
	UPROPERTY() TObjectPtr<UBorder> ContentBorder;
	UPROPERTY() TObjectPtr<UVerticalBox> Content;
	UPROPERTY() TObjectPtr<UHorizontalBox> Figures;
	UPROPERTY() TObjectPtr<UTextBlock> TitleText;
	UPROPERTY() TArray<TObjectPtr<ULcarsButtonBinding>> Bindings;
	UPROPERTY() TArray<TObjectPtr<ULcarsList>> Lists;
	int32 SidebarButtons = 0;
	/** The room inside the content box (the frame's measures less its padding). */
	FVector2D ContentRoom() const;

private:
	void BuildFrame();
	/** Text that wraps goes by the width it was last painted at, and has none till it has been: it would be measured as one
	 *  long line, and what is under it drawn over the rest of it, for a frame. Told here what width it is to have, if any was
	 *  put in since; it goes by its own again once it has been painted. True when the frame is to be measured again. */
	bool WrapNew();
	TArray<TWeakObjectPtr<UTextLayoutWidget>> Told;
	bool bPutIn = false;
	/** Size the column's buttons: full height when they fit; between that and the least that can be read, evenly, when
	 *  they do not; and past that the column scrolls, with a block at each end that tells how many are out of sight. */
	void FitSidebar();
	void PlayOpening();
	UButton* AddSide(const FString& Label, const FLinearColor& Color, TFunction<void()> OnClick, bool bTab);

	struct FSideItem
	{
		USizeBox* Box = nullptr; ULcarsButton* Button = nullptr; UTextBlock* Label = nullptr; UTextBlock* Count = nullptr;
		USizeBox* Mark = nullptr; ULcarsReveal* Reveal = nullptr;
		bool bTab = false; float Height = 0.f, MarkW = 0.f; FString Fitted;
	};
	TArray<FSideItem> Side;
	struct FMore { USizeBox* Box = nullptr; ULcarsButton* Button = nullptr; UTextBlock* Label = nullptr; int32 Count = 0; };
	FMore More[2];
	USizeBox* SideRoom = nullptr;
	TArray<ULcarsReveal*> Bars;
	UPROPERTY() TObjectPtr<UTextBlock> StatusLabel;
	UPROPERTY() TObjectPtr<UTextBlock> HintLabel;
	struct FNotice { FString Text; FLinearColor Color; float Seconds = 0.f; double Until = -1.0; };
	TArray<FNotice> Notices;
	double NoticeAt = -1.0;
	float HintRoom = 0.f;
	void PressHeld();
	/** What the keys are on. A button is known again by its name when what it stood in has been filled afresh. */
	struct FHeld { TWeakObjectPtr<ULcarsButton> Button; FString Name; TObjectPtr<ULcarsList> List; int32 Row = INDEX_NONE; } Held;
	float SidebarHeight = 0.f;
	bool bCrowded = false, bArrive = true;
	int32 TabOn = -1, Arrived = 0;
};

/** A small LCARS dialog: a title, a message and a row of buttons; the callback gets the index pressed. */
UCLASS()
class SLONK_API ULcarsPopup : public ULcarsPanel
{
	GENERATED_BODY()

public:
	/** Push a popup onto the UI root's popup stack. */
	static ULcarsPopup* Show(USlonkUIRoot* UI, const FString& Title, const FString& Message, const TArray<FString>& Buttons, TFunction<void(int32)> OnChoice = nullptr);

	FString Title = TEXT("Confirm");
	FString Message;
	TArray<FString> Buttons;
	TFunction<void(int32)> OnChoice;
	void Populate();
	/** As if its button had been pressed. */
	void Answer(int32 Index);
	/** The one that waits for an answer on this ship's display, if one does. */
	static ULcarsPopup* Up(const AStarshipPawn& Us);
	/** What is said of anything that has to wait for it: that it is asked, or that it is there to be read. Nothing, if there is none. */
	static FString Waits(const AStarshipPawn& Us);
	/** (A test has no display: what is asked is asked in this one.) */
	static TWeakObjectPtr<ULcarsPopup> StandInUp;
	virtual FVector2D PanelSize() const override { return FVector2D(820.0, 380.0); }

protected:
	virtual FString PanelTitle() const override { return Title; }
	virtual FLinearColor FrameColor() const override { return Lcars::Salmon; }
	virtual FString StatusText() const override { return FString(); }
	virtual FString HintText() const override { return FString(); }
	virtual bool HasClose() const override { return false; }
	/** When nothing is held (the mouse has been used), the arrows begin again on the last answer. */
	virtual bool OnKey(const FKey& Key, bool bShift) override;

private:
	TWeakObjectPtr<UButton> LastAnswer;
};
