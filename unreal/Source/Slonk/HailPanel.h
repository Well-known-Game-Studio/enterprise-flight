// Slonk - a channel to another ship: who she is, how she stands, the last that she said, and what we may say to it with the odds of
// each as whoever speaks for us judges them.
#pragma once

#include "CoreMinimal.h"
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
	/** What there is any sense in saying to her now, and the odds of each. */
	struct FReply { SlonkMind::EHail Hail; float Odds; };
	TArray<FReply> Replies;
	void Gather();
	/** Whoever has most to say to us is put on the channel. */
	void Pick();
	void Press(int32 Index);
};
