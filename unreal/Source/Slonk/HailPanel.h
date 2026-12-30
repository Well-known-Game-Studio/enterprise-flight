// Slonk - a channel to another ship: who she is, how she stands, the last that she said, and what we may say to it with the odds of
// each as whoever speaks for us judges them.
#pragma once

#include "CoreMinimal.h"
#include "FleetAid.h"
#include "LcarsPanel.h"
#include "ShipMind.h"
#include "HailPanel.generated.h"

class UShipConductComponent;

UCLASS()
class SLONK_API UHailPanel : public ULcarsPanel
{
	GENERATED_BODY()

public:
	/** The next ship that could hear us. */
	void Next();
	/** Who is on the channel, if anybody; and whether anything that she said is shown. */
	const UShipConductComponent* OnChannel() const { return With.Get(); }
	bool ShowsWords() const;
	/** Tests: what there is to say, by the names of the rows; and one of them said. */
	TArray<FString> RowNames() const;
	void PressForTest(const FString& Name) { Press(RowNames().IndexOfByKey(Name)); }

protected:
	virtual void BuildContent() override;
	virtual void NativeOnActivated() override;
	virtual void Refresh() override;
	virtual FString PanelTitle() const override { return TEXT("Hailing"); }
	virtual FLinearColor FrameColor() const override { return Lcars::Periwinkle; }
	virtual FVector2D PanelSize() const override { return FVector2D(1360.0, 860.0); }
	virtual FString HintText() const override { return TEXT("Up, Down      Enter: say it      Tab: next ship      Esc: close"); }
	virtual bool OnKey(const FKey& Key, bool bShift) override;

private:
	TWeakObjectPtr<UShipConductComponent> With;
	/** Somebody has been on the channel: the next one is for the captain to choose. */
	bool bHad = false;
	UPROPERTY() TObjectPtr<UVerticalBox> Words;
	UPROPERTY() TObjectPtr<ULcarsList> List;
	FString Shown;
	float Timer = 0.f;
	/** What there is any sense in saying now: something to a captain, and the odds of it; an order to a ship that is with us; a ship of
	 *  the fleet's asked to join us; a call to all who can hear; one to whoever may be out there and does not show herself; and what is
	 *  asked of a ship that calls for help, or told her. */
	enum class EKind : uint8 { Hail, Order, Ask, Call, Dark, Prove, Accuse };
	struct FLine { EKind Kind = EKind::Hail; SlonkMind::EHail Hail = SlonkMind::EHail::Greet; float Odds = 0.f; SlonkAid::EOrder Order = SlonkAid::EOrder::WithUs; FString Sub, Due; bool bDull = false; };
	TArray<FLine> Replies;
	/** How long till somebody could be here, looked for now and then. */
	FString CallSub; float CallTimer = 0.f; bool bNeed = false;
	void Gather();
	/** Whoever has most to say to us is put on the channel. */
	void Pick();
	void Press(int32 Index);
};
