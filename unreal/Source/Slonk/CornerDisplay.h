// Slonk - the corner display: at the bottom right of the flight display, the map or one of the bridge's stations, with a tab for
// each. What stands on it can be clicked and is then ordered (Orders.h). It comes up by itself when a station has something that
// will not wait, and goes back after; what the captain has just picked is left alone.
#pragma once

#include "CoreMinimal.h"
#include "Orders.h"
#include "PointerLayer.h"
#include "CornerDisplay.generated.h"

class UBorder;
class UShipConductComponent;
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
	/** Which stations have something that will not wait (a bit for each tab), and whether they may come up for it. */
	SLONK_API void Tick(float Dt, uint32 Needs, bool bByItself);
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

	FCornerCell() {}
	FCornerCell(const FString& InText, const FString& InValue, const FLinearColor& InColor, float InWeight = 1.f) : Text(InText), Value(InValue), Color(InColor), Weight(InWeight) {}
	bool IsButton() const { return !Order.Id.IsNone() || Thing.IsValid(); }
	FCornerCell& Does(const SlonkOrders::FOrder& O) { Order = O; return *this; }
	FCornerCell& Opens(AActor* A) { Thing = A; return *this; }
	FCornerCell& Gauge(float Share) { Bar = Share; return *this; }
	FCornerCell& Lit(bool b) { bLit = b; return *this; }
	FCornerCell& Dull(bool b) { bDull = b; return *this; }
};

/** A row of it; prose takes the height of several. */
struct FCornerRow
{
	TArray<FCornerCell> Cells;
	int32 Lines = 1;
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
	FCornerRow& Row(int32 Lines = 1) { FCornerRow& R = Rows.AddDefaulted_GetRef(); R.Lines = Lines; return R; }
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

	/** What a station's tab shows of the ship now (the map is the HUD's own); and a word for the head. */
	SLONK_API void Read(AStarshipPawn& Us, ECornerTab Tab, FCornerReadout& Out);
	SLONK_API FString Note(AStarshipPawn& Us, ECornerTab Tab);
	/** Which stations have something that will not wait: somebody who waits for an answer, somebody who means us harm. */
	SLONK_API uint32 Needs(const AStarshipPawn& Us);
	/** Whom we are talking to: who was called, while they can hear us, or whoever waits for an answer. */
	SLONK_API UShipConductComponent* Channel(const AStarshipPawn& Us);
}

/** The display itself: the tabs down the side, as the view's blocks stand over them, and the rows of the one that is up. */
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
	/** Every row's words with the room that they have, for the tests. */
	void EachText(TFunctionRef<void(const UTextBlock&, const UTextBlock*, float)> Do) const;
	int32 TimesBuilt() const { return Built; }

private:
	struct FCellW { TObjectPtr<UBorder> Ground; TObjectPtr<UTextBlock> Text, Value; TObjectPtr<USizeBox> Fill; TObjectPtr<UBorder> FillInk; TWeakObjectPtr<ULcarsButton> Button; float Width = 0.f; bool bLit = false; };
	void Build(const FCornerReadout& Now);
	void Dress(const FCornerReadout& Now);
	bool IsHeld() const;
	FString Shape;
	double NextRead = 0.0;
	int32 Built = 0;
	uint32 Calls = 0;
	ECornerTab Tab = ECornerTab::Count;
	float Age = 0.f;
	TArray<FCellW> Cells;
	UPROPERTY() TObjectPtr<UCanvasPanel> Root;
	UPROPERTY() TObjectPtr<USizeBox> Rail;
	UPROPERTY() TObjectPtr<USizeBox> Face;
	UPROPERTY() TObjectPtr<UVerticalBox> Body;
	UPROPERTY() TArray<TObjectPtr<ULcarsButton>> TabButtons;
	UPROPERTY() TArray<TObjectPtr<UBorder>> TabBlocks;
	UPROPERTY() TArray<TObjectPtr<ULcarsButtonBinding>> TabBound;
};
