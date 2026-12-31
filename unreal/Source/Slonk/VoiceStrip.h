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
	/** What is written for a state of it: less where there is less room, and no key where none is heard. */
	FString Written(const FVoiceReadout& R) const;
	void Advance(float Dt);
	bool IsShown() const;
	/** What of a window this large it stands on, for the markers to keep off: nothing where it is not shown. */
	bool Covers(const FVector2D& Window, FSlateRect& Out) const;
	/** Where it stands in a window that large: in the middle of the foot, or as near to it as what is said and the corner display leave it
	 *  room; and under a panel at the very edge, below its frame. */
	void Stand(const FVector2D& Window, bool bUnder);
	/** How broad it is there, at the least and at the most. */
	static constexpr float Narrow = 220.f;
	/** What it says just now, and in what room. */
	const UTextBlock* WordsText() const { return Is.Is == FVoiceReadout::EIs::Asks ? Question : Words; }
	const UWidget* WholeWidget() const;
	/** What lies behind a question. */
	const UBorder* Plate() const { return Over; }
	static constexpr float Broad = 470.f;
	static constexpr float High = 32.f;
	/** Tests: what it is the strip of, where there is no player. */
	static TWeakObjectPtr<UCaptainsVoice> StandInVoice;

protected:
	virtual FReply NativeOnPreviewMouseButtonDown(const FGeometry& G, const FPointerEvent& E) override;

private:
	UFUNCTION() void Down();
	UFUNCTION() void Up();
	UCaptainsVoice* Voice() const;
	FVoiceReadout Is;
	float ButtonW = 88.f, Bar = 0.f, Mid = 0.f, Wide = Broad, Edge = 28.f;
	bool bPanel = false, bTouched = false;
	UPROPERTY() TObjectPtr<UCanvasPanel> Root;
	UPROPERTY() TObjectPtr<USizeBox> Whole;
	UPROPERTY() TObjectPtr<UTextBlock> Words;
	/** A question stands over the row, as many lines as it needs, and its answers have the row to themselves. */
	UPROPERTY() TObjectPtr<UBorder> Over;
	UPROPERTY() TObjectPtr<UTextBlock> Question;
	UPROPERTY() TObjectPtr<USizeBox> Room;
	UPROPERTY() TObjectPtr<USizeBox> Level;
	UPROPERTY() TObjectPtr<UBorder> LevelInk;
	UPROPERTY() TObjectPtr<UBorder> Face;
	UPROPERTY() TObjectPtr<ULcarsButton> Speak;
	UPROPERTY() TObjectPtr<USizeBox> SpeakRoom;
	UPROPERTY() TObjectPtr<USizeBox> Yes;
	UPROPERTY() TObjectPtr<USizeBox> No;
};
