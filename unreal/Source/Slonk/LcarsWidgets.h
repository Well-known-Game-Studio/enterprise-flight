// Slonk - the pieces the LCARS panels are made of that UMG has not got: a button that moves, a holder whose content
// arrives as if it were being received, a list of any length that keeps only the rows in sight, and the factories that
// set marked text (LcarsProse.h), logs, headings and tags.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Components/Button.h"
#include "Components/ContentWidget.h"
#include "LcarsProse.h"
#include "LcarsTheme.h"
#include "LcarsWidgets.generated.h"

class UBorder;
class UProgressBar;
class UHorizontalBox;
class USizeBox;
class UScrollBox;
class USpacer;
class UTextBlock;
class UVerticalBox;
class ULcarsButtonBinding;
class SLcarsReveal;

/**
 * A block or pill to press. Its colour is white tinted, so that it can go over from one to another; it warms under the
 * pointer and gives a little under the press. Blocks inside it (a list row's wells) can be given skins, and warm with it.
 */
UCLASS()
class SLONK_API ULcarsButton : public UButton
{
	GENERATED_BODY()

public:
	/** (Not focusable: the keys are the panel's, whatever was last pressed.) */
	ULcarsButton() { InitIsFocusable(false); }
	/** Dressed for the first time: the colour is there at once. */
	void Wear(const FLinearColor& InBase, const FVector4& InRadii);
	/** Another colour, gone over to in a moment. */
	void SetBase(const FLinearColor& InBase) { Base = InBase; }
	const FLinearColor& GetBase() const { return Base; }
	void SetRadii(const FVector4& InRadii);
	/** A block of its face that is one colour at rest and another under the pointer (set again, it changes). */
	void SetSkin(UBorder* Border, const FLinearColor& Rest, const FLinearColor& Over);
	/** The arrow keys are on it (or no longer): it is lit, and goes on glowing slowly, wherever the pointer is. */
	void SetHeld(bool bYes) { bHeld = bYes; }
	bool IsHeld() const { return bHeld; }
	/** Moves it on by a frame. */
	void Advance(float Dt);
	/** The label, when the face is not just that. */
	UPROPERTY() TObjectPtr<UTextBlock> Label;

private:
	struct FSkin { TWeakObjectPtr<UBorder> Border; FLinearColor Rest, Over, Now; };
	TArray<FSkin> Skins;
	FLinearColor Base = FLinearColor::White, Now = FLinearColor::Transparent, Set = FLinearColor::Transparent;
	FVector4 Radii = FVector4(0.f, 0.f, 0.f, 0.f);
	float Warm = 0.f, Give = 0.f, SetGive = 0.f;
	bool bDressed = false, bHeld = false;
};

/**
 * Holds one widget, and lets it in from the left as if the line were being received, or slides it into place. It takes
 * its full room from the start, so nothing about it moves while it arrives.
 */
UCLASS()
class SLONK_API ULcarsReveal : public UContentWidget
{
	GENERATED_BODY()

public:
	/** From nothing, after Delay, over Duration (times of the full motion's; see Lcars::Lasts). */
	void Play(float Delay, float Duration = 0.38f);
	/** Where it slides in from (zero: it is wiped in where it stands). */
	FVector2D From = FVector2D::ZeroVector;
	bool bWipe = true;
	virtual void ReleaseSlateResources(bool bReleaseChildren) override;

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void OnSlotAdded(UPanelSlot* InSlot) override;
	virtual void OnSlotRemoved(UPanelSlot* InSlot) override;

private:
	TSharedPtr<SLcarsReveal> Mine;
	double StartAt = -1.0, EndAt = -1.0;
};

/** A row of a list: a coloured cap with a number or a word in it, what it is, a line about it, and a figure at the end. */
struct FLcarsRow
{
	FLinearColor Color = Lcars::Lilac;
	FString Cap, Title, Sub, Due, DueSub;
	/** What it answers to at the console, if not its title. */
	FString Name;
	bool bOn = false;
	/** Not to be had now: its cap is dull. */
	bool bDull = false;
};

/**
 * A list of any length. The rows are all of a height, and only as many are made as are in sight; they are dressed
 * again as the list is scrolled. Narrowed to a strip it shows the caps alone.
 */
UCLASS()
class SLONK_API ULcarsList : public UUserWidget
{
	GENERATED_BODY()

public:
	virtual bool Initialize() override;

	TFunction<int32()> Num;
	TFunction<FLcarsRow(int32)> Row;
	TFunction<void(int32)> OnClick;
	/** What it says with nothing in it. */
	FString Empty;

	/** What it lists has changed: the rows in sight are dressed again. */
	void Renew();
	/** How far it is towards being a strip of caps: 0, all of it; 1, the strip. */
	float Strip = 0.f;
	/** Moves it on by a frame: the rows in sight, and their colours. */
	void Advance(float Dt);
	/** Scroll so that a row is in sight. */
	void Show(int32 Index);
	/** Whether any of a row is in sight. */
	bool InSight(int32 Index) const;
	/** Whether a row is being pressed just now. */
	bool IsPressing() const;
	/** The row the arrow keys are on (see ULcarsPanel::HoldNext), or none. */
	int32 HeldRow = INDEX_NONE;
	/** Press the row that answers to this name (all of it, or its beginning), in sight or not. */
	bool Click(const FString& Name, bool bWhole);
	UScrollBox* GetScroll() const { return Scroll; }
	/** The first of the rows made now, for the tests. */
	int32 FirstMade() const { return First; }
	/** Rows made, for the tests: never many more than are in sight. */
	int32 Made() const { return Rows.Num(); }
	/** How far down it is on the screen, which is behind its scroll box's own offset while that is on its way there. */
	float ShownOffset() const;
	float RowStep() const { return RowH + SeamH; }
	/** The widget a row is drawn by now, or null when it is out of sight. */
	const UWidget* RowWidget(int32 Index) const;

	// (One to a line: the compiler does not take a list of them in an exported class.)
	static constexpr float FullH = 70.f;
	static constexpr float SeamH = 7.f;
	static constexpr float StripMostH = 110.f;
	static constexpr float StripLeastH = 40.f;
	static constexpr float StripW = 53.f;

private:
	struct FRowWidgets
	{
		USizeBox* Box = nullptr; ULcarsButton* Button = nullptr;
		USizeBox* CapBox = nullptr; UBorder* Cap = nullptr; UTextBlock* CapText = nullptr;
		UBorder* Body = nullptr; UTextBlock* Title = nullptr; UTextBlock* Sub = nullptr;
		USizeBox* DueBox = nullptr; UBorder* Due = nullptr; UTextBlock* DueText = nullptr; UTextBlock* DueSub = nullptr;
		int32 Index = INDEX_NONE;
		bool bStrip = false;
	};
	void Make();
	void Dress(FRowWidgets& W, int32 Index, bool bStrip);
	TArray<FRowWidgets> Rows;
	UPROPERTY() TArray<TObjectPtr<ULcarsButtonBinding>> Presses;
	UPROPERTY() TObjectPtr<UScrollBox> Scroll;
	UPROPERTY() TObjectPtr<UVerticalBox> Stack;
	UPROPERTY() TObjectPtr<UVerticalBox> RowBox;
	UPROPERTY() TObjectPtr<USpacer> Above;
	UPROPERTY() TObjectPtr<USpacer> Below;
	UPROPERTY() TObjectPtr<UTextBlock> EmptyText;
	float RowH = FullH;
	int32 First = 0, Used = 0, Was = 0;
	bool bRenew = true, bStripNow = false;
	int32 ShowIndex = INDEX_NONE, ShowTries = 0;
};

namespace Lcars
{
	/** Marked text (SlonkProse::Marked), wrapped to the width it is given. */
	SLONK_API UWidget* Prose(UWidgetTree* Tree, const FString& Marked, float Size = BodyType, const FLinearColor& Color = Ink);
	/** A point of a board: a small bar of colour, and the text beside it. */
	SLONK_API UWidget* Point(UWidgetTree* Tree, const FString& Marked, const FLinearColor& Color = Lilac, float Size = BodyType);
	/** A heading with a rule run out from it. */
	SLONK_API UWidget* Heading(UWidgetTree* Tree, const FString& Text, const FLinearColor& Color = Orange);
	/** A word on a rounded ground of its colour. */
	SLONK_API UWidget* Tag(UWidgetTree* Tree, const FString& Text, const FLinearColor& Color);
	/** An entry of a log, its time at the left of a rail that runs on to the next (unless it is the last). */
	SLONK_API UWidget* Entry(UWidgetTree* Tree, const SlonkProse::FEntry& E, const TArray<FString>& Names, bool bLast, const FLinearColor& Quiet = Lilac);
	SLONK_API FLinearColor MarkColor(SlonkProse::EMark Mark, const FLinearColor& Quiet = Lilac);
	/** Bars for so many of so many (hours, sittings): the ones left lit. */
	SLONK_API UWidget* Pips(UWidgetTree* Tree, int32 Left, int32 Of, const FLinearColor& Color = Orange);
	/** A bar so far full, square and flat as the panels' blocks are. */
	SLONK_API UProgressBar* Bar(UWidgetTree* Tree, float Full, const FLinearColor& Color);
	/** Three (or so) small lamps: 1 white, 0 out, -1 not lit yet. */
	SLONK_API UWidget* Lamps(UWidgetTree* Tree, const TArray<int32>& State, float Size = 18.f);
}
