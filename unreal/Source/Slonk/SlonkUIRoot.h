// Slonk - the UI root: the always-active CommonUI layer that owns the menu and popup stacks.

#pragma once

#include "CoreMinimal.h"
#include "CommonActivatableWidget.h"
#include "Widgets/CommonActivatableWidgetContainer.h"
#include "FlightDisplay.h"
#include "PointerLayer.h"
#include "CornerDisplay.h"
#include "SlonkUIRoot.generated.h"

class UOverlay;
class ULcarsPanel;

/**
 * Added to the player's screen by the controller and activated for the whole session. Its own input config is the
 * game's: the mouse free, a pointer, while the ship is flown with it so (AStarshipPlayerController::WantsPointer), else
 * captured and the cursor hidden. Any LCARS panel pushed onto a stack takes over with a menu config until it
 * closes, when CommonUI falls back to this.
 */
UCLASS()
class SLONK_API USlonkUIRoot : public UCommonActivatableWidget
{
	GENERATED_BODY()

public:
	USlonkUIRoot();
	virtual bool Initialize() override;
	virtual TOptional<FUIInputConfig> GetDesiredInputConfig() const override;

	template <typename T>
	T* PushMenu() { Current(); return MenuStack ? MenuStack->AddWidget<T>(T::StaticClass()) : nullptr; }
	template <typename T>
	T* PushPopup(TFunctionRef<void(T&)> Init) { Current(); return PopupStack ? PopupStack->AddWidget<T>(T::StaticClass(), Init) : nullptr; }
	ULcarsPanel* PushMenuClass(TSubclassOf<ULcarsPanel> Class);
	/** Open the panel, or close it if it is the one on top. */
	void TogglePanel(TSubclassOf<ULcarsPanel> Class);
	UFUNCTION(BlueprintCallable, Category = "UI") void CloseAll();
	UFUNCTION(BlueprintPure, Category = "UI") bool IsMenuOpen() const;
	UCommonActivatableWidget* TopMenu() const { return MenuStack ? MenuStack->GetActiveWidget() : nullptr; }
	UFlightDisplay* GetFlight() const { return Flight; }
	UPointerLayer* GetPointer() const { return Pointer; }
	UOrderList* GetOrders() const { return Orders; }
	class UVoiceStrip* GetStrip() const { return Strip; }
	UCornerDisplay* GetCorner() const { return Corner; }
	/** Whether the mouse is a pointer over the view: its pane is there to take it, and the config is the one for it. */
	void SetPointing(bool bPoint);
	bool IsPointing() const { return bPointing; }
	/** Something said, for this long at least (longer if it takes longer to read): on the flight display, and on the
	 *  open panel's hint line. To the player's own root; without one, as the engine shows its messages. */
	static void Message(const UObject* WorldContext, const FString& Text, const FColor& Color, float Seconds, const FString& Speaker = FString());
	void AddMessage(const FString& Text, const FLinearColor& Color, float Seconds, const FString& Speaker);
	const TArray<FFlightMessage>& GetMessages() const { return Messages; }
	UCommonActivatableWidget* TopPopup() const { return PopupStack ? PopupStack->GetActiveWidget() : nullptr; }

private:
	/** The stacks keep the panels they have shown and show them again. A panel reads the typeface (and how crowded it
	 *  is to be) when it is built: when one of those has changed and nothing is open, new stacks, and new panels. */
	void Current();
	void MakeStacks();
	int32 BuiltFace = -1, BuiltCrowd = 0;
	TArray<FFlightMessage> Messages;
	UPROPERTY() TObjectPtr<UOverlay> Root;
	bool bPointing = false;
	UPROPERTY() TObjectPtr<UPointerLayer> Pointer;
	UPROPERTY() TObjectPtr<UFlightDisplay> Flight;
	UPROPERTY() TObjectPtr<UCornerDisplay> Corner;
	UPROPERTY() TObjectPtr<UVoiceStrip> Strip;
	UPROPERTY() TObjectPtr<UOrderList> Orders;
	UPROPERTY() TObjectPtr<UCommonActivatableWidgetStack> MenuStack;
	UPROPERTY() TObjectPtr<UCommonActivatableWidgetStack> PopupStack;
};
