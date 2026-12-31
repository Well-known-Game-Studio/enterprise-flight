// Slonk - the flight display: what is shown over the view when no panel is open. The ship's figures down the left in
// the frame's own blocks, the view and the clock at the right, the map's frame, what is said on the bridge along the
// foot, and the loading screen. The figures are read by AStarshipHUD, which also draws the marks that go with things in
// the view (the reticle, the markers, the map itself); this sets them. Design in docs/ui-design.md.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "LcarsTheme.h"
#include "FlightDisplay.generated.h"

class UBorder;
class UCanvasPanel;
class UHorizontalBox;
class UOverlay;
class USizeBox;
class UTextBlock;
class UVerticalBox;

/** One line of a block: what it is, how it stands, and what there is to say of it. */
struct FFlightLine
{
	FString Label, Value;
	/** In small type under it: a hint of a key, a detail. The first thing to go when there is no room. */
	FString Note;
	FLinearColor Color = Lcars::Ink;
	/** Bars beside the value, each from 0 to 1. */
	TArray<float> Bars;
	FLinearColor BarColor = Lcars::Sky;
	/** 0 is always shown; the higher go first when the column is too tall. */
	int32 Rank = 0;

	FFlightLine() {}
	FFlightLine(const FString& InLabel, const FString& InValue, int32 InRank = 0, const FLinearColor& InColor = Lcars::Ink) : Label(InLabel), Value(InValue), Color(InColor), Rank(InRank) {}
	FFlightLine& With(const FString& InNote) { Note = InNote; return *this; }
	FFlightLine& Bar(float Fraction, const FLinearColor& InColor) { Bars.Add(Fraction); BarColor = InColor; return *this; }
};

struct FFlightBlock
{
	FString Name;
	FLinearColor Color = Lcars::Tan;
	TArray<FFlightLine> Lines;
	FFlightLine& Add(const FString& Label, const FString& Value, int32 Rank = 0, const FLinearColor& Color2 = Lcars::Ink) { return Lines.Emplace_GetRef(Label, Value, Rank, Color2); }
};

/** All that the display shows of the ship, or of somebody on foot, at a moment. */
struct FFlightReadout
{
	FString Title, Registry;
	TArray<FFlightBlock> Left, Right;
	/** At the head of the view: where the course is laid for. Charge from 0 to 1 is the warp drive's, under the reticle
	 *  (below 0: none). */
	FString Course; FLinearColor CourseColor = Lcars::Ink;
	float Charge = -1.f;
	/** Along the head at the right, when the key hints are on. */
	FString Hints;
	/** The map's frame and what stands in it. */
	/** The corner: its head, here, with what is under it (the map, or a station's rows), and whether there are tabs beside it. */
	bool bMap = false, bTabs = false; FString MapName = TEXT("System map"), MapNote; FLinearColor MapColor = Lcars::Tan;
	/** 1 yellow, 2 red: the blocks take its colour. */
	int32 Alert = 0;
};

struct FLoadingReadout
{
	bool bOn = false;
	float Progress = 0.f, Elapsed = 0.f;
	int32 Done = 0, Total = 0;
	FString Now;
	TArray<FString> Recent;
};

/** Something said on the bridge, or by the ship, that stands on the display a while. */
struct FFlightMessage
{
	FString Speaker, Text;
	FLinearColor Color = Lcars::Sky;
	double At = 0.0;
	float Seconds = 5.f;
};

UCLASS()
class SLONK_API UFlightDisplay : public UUserWidget
{
	GENERATED_BODY()

public:
	virtual bool Initialize() override;
	virtual void NativeTick(const FGeometry& Geometry, float Dt) override;

	void Show(const FFlightReadout& Now);
	void ShowLoading(const FLoadingReadout& Now);
	/** What is being said: each line stands its time and fades. */
	void ShowMessages(const TArray<FFlightMessage>& All);
	/** The figures there or not, and what is said (the loading screen is apart from both). */
	void SetShown(bool bShow, bool bSaid);
	/** Moves what moves; the tick calls it. */
	void Advance(float Dt);
	/** Lays it all out afresh, at the window's scale: the last thing the tick does. */
	void Measure(float Scale);

	/** What of the screen it covers, in its own units: the markers' names keep off it. */
	void Covers(TArray<FSlateRect>& Out) const;
	/** The map's place in the window, in Slate units from its bottom right corner. */
	static constexpr float MapW = 344.f;
	static constexpr float MapH = 240.f;
	/** The tabs beside it, as broad as the blocks above them. */
	static constexpr float TabsW = 78.f;
	static constexpr float TabsGap = 5.f;
	/** How far in from the right it stands, for the tabs. */
	static constexpr float MapIn(bool bTabs) { return bTabs ? TabsW + TabsGap : 0.f; }
	static constexpr float MapEdge = 28.f;
	/** How far from the left what is said may reach, at the foot. */
	static constexpr float SaidTo = 648.f;
	static constexpr float MapHead = 31.f;

	/** For the tests: the parts, and how many of the lines are left out for want of room. */
	const UWidget* LeftPart() const;
	const UWidget* RightPart() const;
	const UWidget* MessagePart() const;
	const UWidget* LoadingScreen() const { return LoadingPart; }
	/** The words of a line of the column that is shown, by what it is; null when it is left out. */
	const UTextBlock* ValueOf(const FString& Label) const;
	/** The messages there is room for, and the words of the last of them. */
	int32 MessagesShown() const;
	const UTextBlock* LastMessage() const;
	/** Every line's own name, with the width it is given. */
	void EachLabel(TFunctionRef<void(const UTextBlock&, float)> Do) const;
	int32 LeftOut() const { return Hidden; }
	int32 LinesShown() const;
	const UWidget* CourseWidget() const { return CoursePart; }
	const UWidget* MapWidget() const;
	/** How often a side has been built anew. */
	int32 TimesBuilt() const { return Built; }

private:
	struct FLineW { TObjectPtr<UWidget> Whole; TObjectPtr<UTextBlock> Label, Value, Note; TObjectPtr<UHorizontalBox> BarBox; TArray<TObjectPtr<USizeBox>> Fills; TArray<float> Want, Is; TArray<TObjectPtr<UBorder>> FillInk; float BarW = 0.f, LabelW = 0.f; int32 Rank = 0; bool bNote = false; };
	struct FBlockW { TObjectPtr<UWidget> Whole; TObjectPtr<UBorder> Rail; TObjectPtr<UTextBlock> Name; FLinearColor Color; TArray<FLineW> Lines; };
	struct FMessageW { double At = -1.0; FString Text, Speaker; TObjectPtr<UWidget> Whole; TObjectPtr<USizeBox> Room; TObjectPtr<UTextBlock> Words; };

	void Build(UVerticalBox* Into, const TArray<FFlightBlock>& From, TArray<FBlockW>& Out, bool bMirror);
	void Dress(const TArray<FFlightBlock>& From, TArray<FBlockW>& Out);
	void Fit();
	USizeBox* Sized(UWidget* In, float W, float H);
	/** A row with the dark of the wells behind it, from so far in: to be read over a bright ground. */
	UWidget* Backed(UWidget* Head, float From);
	/** A block with one rounded corner that may be rounder than the block is high (Slate rounds a corner within its own
	 *  quarter of the block only): the block goes on past the edge away from the corner, and is cut there. */
	USizeBox* Corner(UBorder* Block, float W, float H, float Radius, bool bFoot);
	/** The room the messages have, from what the column leaves. */
	float MessageRoomNow = 0.f;
	UTextBlock* Words(const FString& Text, float Size, const FLinearColor& Color, bool bBold, bool bUpper);
	/** The shape of a readout: which lines there are. While it holds only words and bars change. */
	static FString ShapeOf(const TArray<FFlightBlock>& Side);
	FLinearColor Dressed(const FLinearColor& C) const;

	UPROPERTY() TObjectPtr<UCanvasPanel> Root;
	UPROPERTY() TObjectPtr<UOverlay> Flight;
	UPROPERTY() TObjectPtr<UWidget> FlightPart;
	UPROPERTY() TObjectPtr<UVerticalBox> LeftBox;
	UPROPERTY() TObjectPtr<UVerticalBox> RightBox;
	UPROPERTY() TObjectPtr<UVerticalBox> LeftBlocks;
	UPROPERTY() TObjectPtr<UVerticalBox> RightBlocks;
	UPROPERTY() TObjectPtr<UTextBlock> TitleText;
	UPROPERTY() TObjectPtr<UTextBlock> RegistryText;
	UPROPERTY() TObjectPtr<UTextBlock> MoreText;
	UPROPERTY() TObjectPtr<UTextBlock> HintsText;
	UPROPERTY() TObjectPtr<UWidget> HintsPart;
	UPROPERTY() TObjectPtr<UWidget> CoursePart;
	UPROPERTY() TObjectPtr<UTextBlock> CourseText;
	UPROPERTY() TObjectPtr<USizeBox> ChargePart;
	UPROPERTY() TObjectPtr<USizeBox> ChargeFill;
	UPROPERTY() TObjectPtr<USizeBox> MapPart;
	UPROPERTY() TObjectPtr<USizeBox> MapCap;
	UPROPERTY() TObjectPtr<UTextBlock> MapTitle;
	UPROPERTY() TObjectPtr<UTextBlock> MapText;
	bool bMapTabs = false;
	/** The first of the three blocks of that head among the Trim. */
	int32 HeadTrim = INDEX_NONE;
	UPROPERTY() TObjectPtr<USizeBox> MessageHold;
	UPROPERTY() TObjectPtr<UVerticalBox> MessageBox;
	UPROPERTY() TArray<TObjectPtr<UBorder>> Trim;
	TArray<FLinearColor> TrimColors;
	UPROPERTY() TObjectPtr<UWidget> LoadingPart;
	UPROPERTY() TArray<TObjectPtr<UBorder>> LoadingCells;
	UPROPERTY() TObjectPtr<UTextBlock> LoadingShare;
	UPROPERTY() TObjectPtr<UTextBlock> LoadingNow;
	UPROPERTY() TObjectPtr<UTextBlock> LoadingCount;
	UPROPERTY() TArray<TObjectPtr<UTextBlock>> LoadingRecent;

	TArray<FBlockW> LeftW, RightW;
	TArray<FMessageW> MessageW;
	FString LeftShape, RightShape;
	int32 Built = 0;
	FVector2D Size = FVector2D(1920.0, 1080.0);
	bool bShown = true;
	int32 Alert = 0, Hidden = 0;
	double Clock = 0.0, NextRead = 0.0;
	float LoadingFade = 0.f; bool bLoading = false;
};
