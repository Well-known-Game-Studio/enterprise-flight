// Slonk - the mouse as a pointer: the clear pane over the view that takes the mouse while the ship is flown, and the short
// list of orders that opens beside a thing that is clicked. What a click, a drag or the wheel does is the controller's
// (AStarshipPlayerController::PointerPress and those after it); what is under the pointer the HUD's (AStarshipHUD::ThingAt).
// Design in docs/orders-design.md.
#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Orders.h"
#include "PointerLayer.generated.h"

class AStarshipPawn;
class AStarshipPlayerController;
class UBorder;
class UCanvasPanel;
class ULcarsButton;
class ULcarsButtonBinding;
class USizeBox;
class UTextBlock;
class UVerticalBox;

/** Buttons for the parts of the flight display: made, bound, and moved on by a frame. */
UCLASS(Abstract)
class SLONK_API UOrderWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** Every button there is, with what it is called: for the tests, and for whoever presses one by name. */
	void EachButton(TFunctionRef<void(ULcarsButton&, const FString&)> Do) const;
	bool PressNamed(const FString& Name);
	/** Tests: the ship that it is of, where there is no player. */
	static TWeakObjectPtr<AStarshipPawn> StandInShip;

protected:
	/** A press on any of it is meant for it, and where there is nothing to be pressed as well: the view has a trigger behind it. */
	virtual FReply NativeOnMouseButtonDown(const FGeometry& G, const FPointerEvent& E) override { return FReply::Handled(); }
	virtual FReply NativeOnMouseButtonDoubleClick(const FGeometry& G, const FPointerEvent& E) override { return FReply::Handled(); }
	ULcarsButton* MakeButton(const FString& Name, TFunction<void()> OnClick);
	void DropButtons();
	void AdvanceButtons(float Dt);
	USizeBox* Sized(UWidget* In, float W, float H);
	AStarshipPlayerController* Player() const;
	AStarshipPawn* Ship() const;
	class AStarshipHUD* Hud() const;

private:
	UPROPERTY() TArray<TObjectPtr<ULcarsButtonBinding>> Bound;
};

UCLASS()
class SLONK_API UPointerLayer : public UUserWidget
{
	GENERATED_BODY()

public:
	virtual bool Initialize() override;
	/** There to take the mouse, or as if it were not. */
	void SetTaking(bool bTake);
	/** The window has been left: the pointer is somebody else's now, and is not to be put back where it was. */
	void Forget() { Stood.Reset(); bTakenAgain = false; }

protected:
	virtual FReply NativeOnMouseButtonDown(const FGeometry& G, const FPointerEvent& E) override;
	virtual FReply NativeOnMouseButtonDoubleClick(const FGeometry& G, const FPointerEvent& E) override { return Pressed(G, E, true); }
	virtual FReply NativeOnMouseButtonUp(const FGeometry& G, const FPointerEvent& E) override;
	virtual FReply NativeOnMouseMove(const FGeometry& G, const FPointerEvent& E) override;
	virtual FReply NativeOnMouseWheel(const FGeometry& G, const FPointerEvent& E) override;
	virtual void NativeOnMouseLeave(const FPointerEvent& E) override;
	virtual void NativeOnMouseCaptureLost(const FCaptureLostEvent& E) override;
	virtual FCursorReply NativeOnCursorQuery(const FGeometry& G, const FPointerEvent& E) override;

private:
	AStarshipPlayerController* Player() const;
	FReply Pressed(const FGeometry& G, const FPointerEvent& E, bool bAgain);
	/** Where in the view it is, in the pixels that the HUD draws by. */
	FVector2D At(const FGeometry& G, const FPointerEvent& E) const;
	/** Where on the screen the pointer stood when it was held, to steer or to look: it is there again when it is let go. (Held, it
	 *  is only out of sight. The system's own goes on with the hand, out of the window if need be.) */
	TOptional<FIntPoint> Stood;
	/** The mouse is taken a second time, for the way it goes: the loss that Slate tells us of then is of our own doing. */
	bool bTakenAgain = false;
};

/** The orders that can be given about a thing, beside the place that was clicked. */
UCLASS()
class SLONK_API UOrderList : public UOrderWidget
{
	GENERATED_BODY()

public:
	virtual bool Initialize() override;
	virtual void NativeTick(const FGeometry& Geometry, float Dt) override;

	/** Open it at a place (in Slate units, from the top left). With no thing it is of the way that was pointed at. */
	void Open(AActor* InThing, const FString& InTitle, const TArray<SlonkOrders::FOrder>& InOrders, const FVector2D& Place, bool bToTheLeft = false);
	void Shut();
	bool IsUp() const { return bUp; }
	AActor* About() const { return Thing.Get(); }
	const TArray<SlonkOrders::FOrder>& Given() const { return Orders; }
	void Advance(float Dt);
	const UWidget* Whole() const { return Card; }
	/** What stands at its head. */
	FString Heading() const;
	/** The name that a list goes by. */
	static FString NameOf(AStarshipPawn& Us, AActor* Of);

	/** Somebody asked it, and it is gone when what it begins with is no longer to be answered. */
	bool bQuestion = false;

	static constexpr float Width = 296.f;
	static constexpr float RowHeight = 33.f;

private:
	void Refresh();
	TWeakObjectPtr<AActor> Thing;
	bool bUp = false, bOfThing = false;
	float Look = 0.f, Age = 0.f;
	TArray<SlonkOrders::FOrder> Orders;
	UPROPERTY() TObjectPtr<UCanvasPanel> Root;
	UPROPERTY() TObjectPtr<UWidget> Card;
	UPROPERTY() TObjectPtr<UTextBlock> Title;
	UPROPERTY() TObjectPtr<UTextBlock> Range;
	UPROPERTY() TObjectPtr<UVerticalBox> Rows;
	UPROPERTY() TArray<TObjectPtr<ULcarsButton>> RowButtons;
};
