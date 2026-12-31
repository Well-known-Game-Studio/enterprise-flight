// Slonk - the LCARS look for the menu layer: palette, metrics, type, motion, brushes and small widget factories shared
// by every panel. Design in docs/ui-design.md.

#pragma once

#include "CoreMinimal.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Styling/CoreStyle.h"
#include "Fonts/SlateFontInfo.h"

class UWidgetTree;
class UTextBlock;
class UBorder;
class UButton;
class UDataTable;
class UScrollBox;
class UWidget;

/** How the panels are set; a menu setting kept by USlonkSettingsSubsystem (the numbers are the save's: 0 is what a
 *  player who never chose has). */
enum class ELcarsTypeface : uint8
{
	/** Headings, labels and figures in Antonio, the condensed face of the real displays; what is to be read in Roboto. */
	Lcars = 0,
	/** Antonio (SIL OFL) throughout. */
	Condensed = 1,
	/** The engine's Roboto throughout. */
	Standard = 2
};

/** How much the panels move; a menu setting. */
enum class ELcarsMotion : uint8
{
	Full = 0,
	/** The same, over sooner, and nothing pulses. */
	Quick = 1,
	Off = 2
};

namespace Lcars
{
	/** A colour as it is to be seen on the screen (0xRRGGBB). The palette was once written as if these were linear
	 *  figures, and drew pale: its orange came out yellow. */
	inline FLinearColor Hex(uint32 RGB, float A = 1.f)
	{
		FLinearColor C = FLinearColor::FromSRGBColor(FColor((uint8)(RGB >> 16), (uint8)(RGB >> 8), (uint8)RGB));
		C.A = A;
		return C;
	}

	// Palette: the TNG-era Okudagram's.
	const FLinearColor Orange = Hex(0xFF9900);
	const FLinearColor Peach = Hex(0xFFCC99);
	const FLinearColor Lavender = Hex(0xCC99CC);
	const FLinearColor Periwinkle = Hex(0x9999FF);
	const FLinearColor Salmon = Hex(0xCC6666);
	const FLinearColor Gold = Hex(0xFFCC66);
	const FLinearColor Lilac = Hex(0x9999CC);
	const FLinearColor Tan = Hex(0xCC9966);
	const FLinearColor Sky = Hex(0x99CCFF);
	const FLinearColor Red = Hex(0xDD4444);
	const FLinearColor Green = Hex(0x8FD49A);
	const FLinearColor Black(0.f, 0.f, 0.f);
	// The ground the content lies on, the wells rows sit in (at rest, under the pointer, chosen), and rules.
	const FLinearColor Panel = Hex(0x030308);
	const FLinearColor Well = Hex(0x14131D);
	const FLinearColor WellOver = Hex(0x232133);
	const FLinearColor WellOn = Hex(0x22304A);
	const FLinearColor Rule = Hex(0x343145);
	// Ink: what is read, what stands beside it, and what warns (salmon as a block is too dark to read as type).
	const FLinearColor Ink = Hex(0xECE8F2);
	const FLinearColor Dim = Hex(0xA9A5BB);
	const FLinearColor Alarm = Hex(0xFF9D8F);

	constexpr float Gap = 7.f;             // the black seam between blocks
	constexpr float PillR = 22.f;

	/** The frame's measures (Slate units; UMG scales them with the viewport's DPI curve). */
	struct FMetrics
	{
		float SidebarW = 194.f, TopBarH = 48.f, BottomBarH = 31.f;
		float Notch = 58.f;                // how far an elbow reaches past the column, over the content's corner
		float ElbowR = 66.f, ElbowH = 132.f;  // (a rounded box holds its radius to half its smaller side: an elbow is two radii tall)
		float InnerR = 36.f;               // the elbow's concave inner radius, cut by the content box
		float ButtonH = 50.f, ButtonMinH = 37.f;
		float TabH = 74.f, TabMinH = 46.f;
		float LabelSize = 16.f, TitleSize = 33.f;
		FMargin Pad = FMargin(42.f, 18.f, 28.f, 18.f);
	};
	/** The large frame, and the one for a dialog. */
	SLONK_API const FMetrics& MetricsFor(float FrameHeight);

	/** Sizes of type, in points. */
	constexpr float TitleType = 41.f, HeadType = 17.f, LabelType = 14.f, SmallCaps = 12.f;
	constexpr float LeadType = 18.f, BodyType = 15.5f, NoteType = 13.f;

	/** The current typeface; panels read it when they are built. */
	SLONK_API ELcarsTypeface GetTypeface();
	SLONK_API void SetTypeface(ELcarsTypeface Face);
	const TCHAR* TypefaceName(ELcarsTypeface Face);
	SLONK_API ELcarsMotion GetMotion();
	SLONK_API void SetMotion(ELcarsMotion Motion);
	const TCHAR* MotionName(ELcarsMotion Motion);
	/** A time of the full motion's as the setting has it: itself, the shorter, or none. */
	inline float Lasts(float Seconds) { const ELcarsMotion M = GetMotion(); return M == ELcarsMotion::Full ? Seconds : M == ELcarsMotion::Quick ? Seconds * 0.4f : 0.f; }
	/** The ease of everything that moves: quick away, slow to rest. */
	inline float Ease(float T) { const float U = 1.f - FMath::Clamp(T, 0.f, 1.f); return 1.f - U * U * U; }

	/** Type to be read. */
	SLONK_API FSlateFontInfo Font(float Size, bool bBold = false, int32 Tracking = 0);
	/** Type for headings, labels and figures. */
	SLONK_API FSlateFontInfo CapsFont(float Size, bool bBold = false, int32 Tracking = 30);

	/** A box with per-corner radii (TL, TR, BR, BL). */
	inline FSlateBrush Rounded(const FLinearColor& Color, const FVector4& Radii)
	{
		return FSlateRoundedBoxBrush(Color, Radii);
	}
	const FVector4 NoRadii(0.f, 0.f, 0.f, 0.f);
	inline FVector4 AllRound(float R = PillR) { return FVector4(R, R, R, R); }
	inline FSlateBrush Block(const FLinearColor& Color) { return Rounded(Color, FVector4(0.f, 0.f, 0.f, 0.f)); }

	inline FLinearColor Brighter(const FLinearColor& C, float K = 0.18f) { return FLinearColor(FMath::Min(C.R + K, 1.f), FMath::Min(C.G + K, 1.f), FMath::Min(C.B + K, 1.f), C.A); }
	inline FLinearColor Darker(const FLinearColor& C, float K = 0.25f) { return FLinearColor(C.R * (1.f - K), C.G * (1.f - K), C.B * (1.f - K), C.A); }

	/** Text: in capitals it is a label (CapsFont), else it is to be read (Font). */
	UTextBlock* MakeText(UWidgetTree* Tree, const FString& Text, float Size, const FLinearColor& Color, bool bBold = true, bool bUpper = true);
	/** Too long for its place it ends in three points. (The engine cuts by what clips the text, so it is to clip itself: else it runs on under what stands beside it.) */
	SLONK_API UTextBlock* Cut(UTextBlock* T);
	/** A filled block or pill. */
	UBorder* MakeBlock(UWidgetTree* Tree, const FLinearColor& Color, const FVector4& Radii);
	/** A block or pill to press, its label in black at its bottom right; OutLabel receives the text block. (A
	 *  ULcarsButton: the panel that holds it moves it, see ULcarsPanel::Tend.) */
	UButton* MakeButton(UWidgetTree* Tree, const FString& Label, const FLinearColor& Color, UTextBlock** OutLabel = nullptr, const FVector4* Radii = nullptr);
	/** Recolour a button made by MakeButton; it goes over to the colour in a moment. */
	void SetButtonColor(UButton* Button, const FLinearColor& Color, const FVector4* Radii = nullptr);
	/** What a button's label says now (empty when its face is not a plain label). */
	FString LabelOf(const UButton* Button);
	void SetLabel(UButton* Button, const FString& Text);
	/** Set a label at this size, or at as much less as gets it into the room there is (but no less than Least). */
	void FitLabel(UTextBlock* Text, float Room, float Size, bool bBold = true, float Least = 9.f);

	/** A line cut into pieces that each fit a room of this width, between words. */
	TArray<FString> Fitting(const FString& Text, const FSlateFontInfo& Font, float Room);

	/** The styles marked text is set in at this size: b (gold, bold), n (a name), good, bad, dim, sky. Kept for the session. */
	UDataTable* TextStyles(float Size);
	/** A scroll box in the panels' manner: a thin bar in the frame's tan, and its text fading out at an edge with more past it. */
	void StyleScroll(UScrollBox* Box);
}
