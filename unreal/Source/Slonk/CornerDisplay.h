// Slonk - the corner display: at the bottom right of the flight display, the map or one of the bridge's stations, with a tab for
// each. What stands on it can be clicked and is then ordered (Orders.h). It comes up by itself when a station has something that
// will not wait, and goes back after; what the captain has just picked is left alone.
#pragma once

#include "CoreMinimal.h"
#include "Orders.h"
#include "OkudaInk.h"
#include "PointerLayer.h"
#include "CornerDisplay.generated.h"

class UBorder;
class UShipConductComponent;
struct FCornerMap;
class UCanvasPanel;
class USizeBox;
class UTextBlock;
class UVerticalBox;

/** What the corner shows. */
enum class ECornerTab : uint8 { Map, Tactical, Systems, Comms, Science, Mission, Count };

/** Which tab is up, and why. */
struct FCornerTurn
{
	/** The captain picks one: it is up now, whatever else there is, and it is what the display goes back to. */
	void Pick(ECornerTab To) { Home = Shown = To; Hold = HoldSeconds; Asked = Last; Leaving = 0.f; }
	/** Which stations have something that will not wait (a bit for each tab), and whether they may come up for it. Fresh: those with
	 *  something more of the kind, over what they had already. */
	SLONK_API void Tick(float Dt, uint32 Needs, bool bByItself, uint32 Fresh = 0);
	ECornerTab Now() const { return Shown; }
	/** Up by itself, and not because it was picked. */
	bool IsCalled() const { return Shown != Home; }
	/** A tab that has something to say and is not up. */
	bool Calls(ECornerTab T) const { return Shown != T && (Last & Bit(T)) != 0; }
	static uint32 Bit(ECornerTab T) { return 1u << (uint32)T; }

	/** For so long what was picked stays; and so long after the need is over the display goes back. */
	static constexpr float HoldSeconds = 30.f, LingerSeconds = 6.f;

private:
	ECornerTab Home = ECornerTab::Map, Shown = ECornerTab::Map;
	/** Asked: the needs that have been put off or answered by a pick, till they are over. Last: those of the last frame. */
	uint32 Asked = 0, Last = 0;
	float Hold = 0.f, Leaving = 0.f;
};

/** Who stands in which row of a list. Whoever is there stays there, and somebody new takes the place of one who has gone: nobody changes
 *  places under the hand because he has come nearer, or been aimed at. With no room left somebody new takes the place of the least of
 *  them, if he matters more, or is less than half as far off. Turned to anew, the list is made anew, the likeliest first. */
struct FCornerPlaces
{
	/** One that might be on it. The lower the rank the more he matters. */
	struct FWho { AActor* A = nullptr; int32 Rank = 0; double Far = 0.0; };
	/** (The likeliest first: by rank, and then the nearer.) */
	SLONK_API TArray<AActor*> Settle(ECornerTab For, const TArray<FWho>& Likeliest, int32 Room);
	/** This tab is up now. */
	void Turn(ECornerTab To) { if (Tab != To) { Tab = To; In.Reset(); } }
	/** What the scanners were on last, and when (a console's; the display has the HUD's). */
	TWeakObjectPtr<AActor> Read;
	double ReadAt = -1.0e9;
private:
	ECornerTab Tab = ECornerTab::Count;
	TArray<TWeakObjectPtr<AActor>> In;
};

/** How a thing on a drawing looks: a button with an edge of its colour; a lamp, full of its colour when it is lit; words alone; or no way
 *  of its own, but a part of the drawing. */
enum class ECornerLook : uint8 { Edge, Lamp, Bare, Part };

/** One thing on the display: words, a figure, a bar; and, where it can be clicked, what is then ordered or whose list is opened. */
struct FCornerCell
{
	FString Text, Value;
	FLinearColor Color = FLinearColor::White;
	/** 0 to 1; below 0 there is none. */
	float Bar = -1.f;
	/** Its part of the row's breadth. */
	float Weight = 1.f;
	SlonkOrders::FOrder Order;
	/** All that can be ordered of this opens beside it. */
	TWeakObjectPtr<AActor> Thing;
	bool bLit = false, bDull = false;
	/** On a drawing: how it looks, where it is (a part is where the drawing says), and how large its words are. */
	ECornerLook Look = ECornerLook::Edge;
	FSlateRect At = FSlateRect(0.f, 0.f, 0.f, 0.f);
	float Type = 8.5f;

	FCornerCell() {}
	FCornerCell(const FString& InText, const FString& InValue, const FLinearColor& InColor, float InWeight = 1.f) : Text(InText), Value(InValue), Color(InColor), Weight(InWeight) {}
	bool IsButton() const { return !Order.Id.IsNone() || Thing.IsValid(); }
	FCornerCell& Does(const SlonkOrders::FOrder& O) { Order = O; return *this; }
	FCornerCell& Opens(AActor* A) { Thing = A; return *this; }
	FCornerCell& Gauge(float Share) { Bar = Share; return *this; }
	FCornerCell& Lit(bool b) { bLit = b; return *this; }
	FCornerCell& Dull(bool b) { bDull = b; return *this; }
};

/** A row of it; prose is set as it is written, in the height of as many rows as it is given, and ends in dots where there is more. */
struct FCornerRow
{
	TArray<FCornerCell> Cells;
	int32 Lines = 1;
	bool bProse = false;
	FCornerCell& Add(const FCornerCell& C) { return Cells.Add_GetRef(C); }
};

struct FCornerReadout
{
	/** There at all; and with its tabs (on foot there is only the map). */
	bool bUp = false, bTabs = false;
	ECornerTab Tab = ECornerTab::Map;
	/** The tabs that have something to say (FCornerTurn::Bit). */
	uint32 Calls = 0;
	TArray<FCornerRow> Rows;
	/** Who stands in which of its rows is kept here; with nothing, where the corner keeps its own. */
	FCornerPlaces* Places = nullptr;
	/** A drawing in place of the rows: what can be clicked on it (FOkudaInk::FSpot::Which numbers these), what is drawn, and where a word
	 *  about what the pointer is on stands. */
	bool bDrawn = false;
	TArray<FCornerCell> Things;
	TFunction<void(FOkudaInk&, const TArray<FCornerCell>&)> Picture;
	FSlateRect HintAt = FSlateRect(0.f, 0.f, 0.f, 0.f);
	int32 Put(const FCornerCell& C, float X, float Y, float W, float H, ECornerLook Look = ECornerLook::Edge, float Type = 8.5f) { FCornerCell& N = Things.Add_GetRef(C); N.At = FSlateRect(X, Y, X + W, Y + H); N.Look = Look; N.Type = Type; return Things.Num() - 1; }
	int32 Part(const FCornerCell& C) { return Put(C, 0.f, 0.f, 0.f, 0.f, ECornerLook::Part); }
	/** One of them by what is ordered with it, or by whose list it opens. */
	const FCornerCell* Its(TFunctionRef<bool(const FCornerCell&)> Is) const { return Things.FindByPredicate(Is); }
	FCornerRow& Row() { return Rows.AddDefaulted_GetRef(); }
	void Prose(int32 Lines, const FString& Text, const FLinearColor& Color) { FCornerRow& R = Row(); R.Lines = Lines; R.bProse = true; R.Add(FCornerCell(Text, FString(), Color)); }
	int32 Height() const { int32 N = 0; for (const FCornerRow& R : Rows) { N += R.Lines; } return N; }
	/** What it is made of. While that holds only words, figures and lights change, and nothing moves from under the pointer. */
	FString Shape() const;
};

namespace SlonkCorner
{
	/** So many rows there is room for. */
	constexpr int32 Rows = 8;
	SLONK_API const TCHAR* TabName(ECornerTab T);
	/** What a captain may call it, with a bar between. */
	SLONK_API const TCHAR* TabWords(ECornerTab T);
	/** The colour that is its own, on the tab and at the head. */
	SLONK_API FLinearColor TabColor(ECornerTab T);

	/** What a station's tab shows of the ship now, in words (the map is the HUD's own); the same as a drawing; the map as one, for whoever
	 *  is on foot as well (no ship; Own: as it was laid out for this drawing, and not the one that is up); and a word for the head. */
	SLONK_API void Read(AStarshipPawn& Us, ECornerTab Tab, FCornerReadout& Out);
	SLONK_API void Draw(AStarshipPawn& Us, ECornerTab Tab, FCornerReadout& Out);
	SLONK_API void DrawMap(class AStarshipHUD& Hud, AStarshipPawn* Us, FCornerReadout& Out, TSharedPtr<const FCornerMap> Own = nullptr);
	/** All of a drawing: the picture, what stands on it to be clicked, and what that would do where the pointer is. */
	SLONK_API void Paint(FOkudaInk& Ink, const FCornerReadout& Now, AStarshipPawn* Us);
	SLONK_API FString Note(AStarshipPawn& Us, ECornerTab Tab);
	/** What will not wait, and whose station it is: everybody who waits for an answer of ours, everybody who means us harm. */
	struct FNeed { ECornerTab Tab; uint32 Who; bool operator==(const FNeed& O) const { return Tab == O.Tab && Who == O.Who; } };
	SLONK_API TArray<FNeed> Needs(const AStarshipPawn& Us);
	/** She has said something to us, and waits for what we say to it. */
	SLONK_API bool Waits(const UShipConductComponent& Her);
	/** Whom we are talking to: who was called, while they can hear us; else whoever waits for an answer, if the captain has not closed that call. */
	SLONK_API UShipConductComponent* Channel(const AStarshipPawn& Us);
	/** Whoever has gone out of hail is off the channel; and a call that was closed is forgotten when it is over. */
	SLONK_API void Tend(const AStarshipPawn& Us);
}

/** The display itself: the tabs down the side, as the view's blocks stand over them, and the rows or the drawing of the one that is up. */
UCLASS()
class SLONK_API UCornerDisplay : public UOrderWidget
{
	GENERATED_BODY()

public:
	virtual bool Initialize() override;
	virtual void NativeTick(const FGeometry& Geometry, float Dt) override;
	void Show(const FCornerReadout& Now);
	void Advance(float Dt);
	/** What was ordered shows at once. */
	void Renew() { NextRead = 0.0; }
	bool IsShown() const;
	const UWidget* RailWidget() const;
	const UWidget* FaceWidget() const;
	/** Every row's words with the room that they have and what they stand on, for the tests. */
	void EachText(TFunctionRef<void(const UTextBlock&, const UTextBlock*, float, const UWidget&)> Do) const;
	int32 TimesBuilt() const { return Built; }
	/** The drawing, when it is one. */
	const UOkudaPicture* PictureWidget() const { return Picture; }

private:
	struct FCellW { TObjectPtr<UBorder> Ground; TObjectPtr<UTextBlock> Text, Value; TObjectPtr<USizeBox> Fill; TObjectPtr<UBorder> FillInk; TWeakObjectPtr<ULcarsButton> Button; float Width = 0.f; bool bLit = false; };
	void Build(const FCornerReadout& Now);
	void Dress(const FCornerReadout& Now);
	bool IsHeld() const;
	void Touched(const FCornerCell& C);
	/** What is up, and what was last drawn: a click is on that. */
	TSharedPtr<const FCornerReadout> Up, Painted;
	FString Shape;
	double NextRead = 0.0;
	int32 Built = 0;
	uint32 Calls = 0;
	ECornerTab Tab = ECornerTab::Count;
	float Age = 0.f;
	TArray<FCellW> Cells;
	UPROPERTY() TObjectPtr<UCanvasPanel> Root;
	UPROPERTY() TObjectPtr<class USectorSchematic> Diagram;
	UPROPERTY() TObjectPtr<USizeBox> Rail;
	UPROPERTY() TObjectPtr<USizeBox> Face;
	UPROPERTY() TObjectPtr<UVerticalBox> Body;
	UPROPERTY() TObjectPtr<UOkudaPicture> Picture;
	UPROPERTY() TArray<TObjectPtr<ULcarsButton>> TabButtons;
	UPROPERTY() TArray<TObjectPtr<UBorder>> TabBlocks;
	UPROPERTY() TArray<TObjectPtr<ULcarsButtonBinding>> TabBound;
};
