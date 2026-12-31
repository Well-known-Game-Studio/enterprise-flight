// Slonk - the strip at the foot of the view for orders by voice: the button that is held or touched to speak, how loud it is, what
// was heard, and "Did you say...?" with a yes and a no to press. There only while voice is chosen in the settings.
#pragma once

#include "CoreMinimal.h"
#include "CaptainsVoice.h"
#include "PointerLayer.h"
#include "VoiceStrip.generated.h"

class UBorder;
class UCanvasPanel;
class USizeBox;
class UTextBlock;

UCLASS()
class SLONK_API UVoiceStrip : public UOrderWidget
{
	GENERATED_BODY()

public:
	virtual bool Initialize() override;
	virtual void NativeTick(const FGeometry& Geometry, float Dt) override;
	void Show(const FVoiceReadout& Now);
	void Advance(float Dt);
	bool IsShown() const;
	/** What it says just now, and in what room. */
	const UTextBlock* WordsText() const { return Is.Is == FVoiceReadout::EIs::Asks ? Question : Words; }
	const UWidget* WholeWidget() const { return Whole; }
	/** Its place: as broad as this, in the middle of the foot. */
	static constexpr float Broad = 470.f;
	static constexpr float High = 32.f;
	/** Tests: what it is the strip of, where there is no player. */
	static TWeakObjectPtr<UCaptainsVoice> StandInVoice;

private:
	UFUNCTION() void Down();
	UFUNCTION() void Up();
	UCaptainsVoice* Voice() const;
	FVoiceReadout Is;
	float Bar = 0.f;
	UPROPERTY() TObjectPtr<UCanvasPanel> Root;
	UPROPERTY() TObjectPtr<UWidget> Whole;
	UPROPERTY() TObjectPtr<UTextBlock> Words;
	/** A question stands over the row, as many lines as it needs, and its answers have the row to themselves. */
	UPROPERTY() TObjectPtr<UBorder> Over;
	UPROPERTY() TObjectPtr<UTextBlock> Question;
	UPROPERTY() TObjectPtr<USizeBox> Room;
	UPROPERTY() TObjectPtr<USizeBox> Level;
	UPROPERTY() TObjectPtr<UBorder> LevelInk;
	UPROPERTY() TObjectPtr<UBorder> Face;
	UPROPERTY() TObjectPtr<ULcarsButton> Speak;
	UPROPERTY() TObjectPtr<USizeBox> Yes;
	UPROPERTY() TObjectPtr<USizeBox> No;
};
