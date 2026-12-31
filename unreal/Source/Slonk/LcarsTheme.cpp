// Slonk - the LCARS look: type, motion and the small widget factories.

#include "LcarsTheme.h"
#include "LcarsWidgets.h"
#include "Blueprint/WidgetTree.h"
#include "Components/TextBlock.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/RichTextBlock.h"
#include "Components/ScrollBox.h"
#include "Engine/DataTable.h"
#include "Engine/Texture2D.h"
#include "Styling/SlateTypes.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/SlateRenderer.h"
#include "Misc/Paths.h"

namespace Lcars
{
	static ELcarsTypeface CurrentTypeface = ELcarsTypeface::Lcars;
	static ELcarsMotion CurrentMotion = ELcarsMotion::Full;
	ELcarsTypeface GetTypeface() { return CurrentTypeface; }
	void SetTypeface(ELcarsTypeface Face) { CurrentTypeface = Face; }
	const TCHAR* TypefaceName(ELcarsTypeface Face) { return Face == ELcarsTypeface::Condensed ? TEXT("Condensed") : Face == ELcarsTypeface::Standard ? TEXT("Standard") : TEXT("LCARS"); }
	ELcarsMotion GetMotion() { return CurrentMotion; }
	void SetMotion(ELcarsMotion Motion) { CurrentMotion = Motion; }
	const TCHAR* MotionName(ELcarsMotion Motion) { return Motion == ELcarsMotion::Off ? TEXT("Off") : Motion == ELcarsMotion::Quick ? TEXT("Quick") : TEXT("Full"); }

	const FMetrics& MetricsFor(float FrameHeight)
	{
		static const FMetrics Large;
		static const FMetrics Small = []
		{
			FMetrics M;
			M.SidebarW = 150.f; M.TopBarH = 38.f; M.BottomBarH = 24.f; M.Notch = 40.f; M.ElbowR = 46.f; M.ElbowH = 92.f; M.InnerR = 24.f;
			M.ButtonH = 44.f; M.ButtonMinH = 32.f; M.TabH = 54.f; M.TabMinH = 40.f; M.LabelSize = 14.f; M.TitleSize = 24.f;
			M.Pad = FMargin(32.f, 18.f, 24.f, 18.f);
			return M;
		}();
		return FrameHeight < 520.f ? Small : Large;
	}

	/** Antonio, both faces loaded from their TTFs into one composite font and picked by name (as the engine's own
	 *  default font is). It sits tight and small on its body: a third of the tracking, and a tenth more size to match
	 *  Roboto's presence. */
	static FSlateFontInfo AntonioFont(float Size, bool bBold, int32 Tracking)
	{
		static const TSharedRef<const FCompositeFont> Antonio = []
		{
			TSharedRef<FCompositeFont> Composite = MakeShared<FCompositeFont>();
			Composite->DefaultTypeface
				.AppendFont(TEXT("Regular"), FPaths::ProjectContentDir() / TEXT("UI/Fonts/Antonio-Regular.ttf"), EFontHinting::Default, EFontLoadingPolicy::LazyLoad)
				.AppendFont(TEXT("Bold"), FPaths::ProjectContentDir() / TEXT("UI/Fonts/Antonio-Bold.ttf"), EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
			// (It has no dots to end a line that is cut, among others: those are Roboto's.)
			Composite->FallbackTypeface.Typeface
				.AppendFont(TEXT("Regular"), FPaths::EngineContentDir() / TEXT("Slate/Fonts/Roboto-Regular.ttf"), EFontHinting::Default, EFontLoadingPolicy::LazyLoad)
				.AppendFont(TEXT("Bold"), FPaths::EngineContentDir() / TEXT("Slate/Fonts/Roboto-Bold.ttf"), EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
			return Composite;
		}();
		FSlateFontInfo F(Antonio, Size * 1.1f, bBold ? TEXT("Bold") : TEXT("Regular"));
		F.LetterSpacing = Tracking;
		return F;
	}
	static FSlateFontInfo RobotoFont(float Size, bool bBold, int32 Tracking)
	{
		FSlateFontInfo F = FCoreStyle::GetDefaultFontStyle(bBold ? TEXT("Bold") : TEXT("Regular"), Size);
		F.LetterSpacing = Tracking;
		return F;
	}
	FSlateFontInfo Font(float Size, bool bBold, int32 Tracking) { return CurrentTypeface == ELcarsTypeface::Condensed ? AntonioFont(Size, bBold, Tracking / 3) : RobotoFont(Size, bBold, Tracking); }
	FSlateFontInfo CapsFont(float Size, bool bBold, int32 Tracking) { return CurrentTypeface == ELcarsTypeface::Standard ? RobotoFont(Size, true, Tracking) : AntonioFont(Size, bBold, Tracking); }

	UTextBlock* MakeText(UWidgetTree* Tree, const FString& Text, float Size, const FLinearColor& Color, bool bBold, bool bUpper)
	{
		UTextBlock* T = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		T->SetText(FText::FromString(bUpper ? Text.ToUpper() : Text));
		T->SetFont(bUpper ? CapsFont(Size, bBold) : Font(Size, bBold));
		T->SetColorAndOpacity(FSlateColor(Color));
		return T;
	}

	UTextBlock* Cut(UTextBlock* T) { T->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis); T->SetClipping(EWidgetClipping::ClipToBounds); return T; }

	UBorder* MakeBlock(UWidgetTree* Tree, const FLinearColor& Color, const FVector4& Radii)
	{
		// (White, and tinted by the border's own colour, so that what fades it has the one colour to set.)
		UBorder* B = Tree->ConstructWidget<UBorder>(UBorder::StaticClass());
		B->SetBrush(Rounded(FLinearColor::White, Radii));
		B->SetBrushColor(Color);
		B->SetPadding(FMargin(0.f));
		return B;
	}

	UButton* MakeButton(UWidgetTree* Tree, const FString& Label, const FLinearColor& Color, UTextBlock** OutLabel, const FVector4* Radii)
	{
		ULcarsButton* B = Tree->ConstructWidget<ULcarsButton>(ULcarsButton::StaticClass());
		B->Wear(Color, Radii ? *Radii : AllRound(5.f));
		UTextBlock* T = MakeText(Tree, Label, LabelType, Black, true, true);
		if (UButtonSlot* S = Cast<UButtonSlot>(B->AddChild(T)))
		{
			// LCARS puts the label in the block's bottom-right corner.
			S->SetHorizontalAlignment(HAlign_Right);
			S->SetVerticalAlignment(VAlign_Bottom);
			S->SetPadding(FMargin(10.f, 2.f, 14.f, 5.f));
		}
		if (OutLabel) { *OutLabel = T; }
		return B;
	}

	void SetButtonColor(UButton* Button, const FLinearColor& Color, const FVector4* Radii)
	{
		if (ULcarsButton* B = Cast<ULcarsButton>(Button)) { B->SetBase(Color); if (Radii) { B->SetRadii(*Radii); } }
	}

	FString LabelOf(const UButton* Button)
	{
		if (const ULcarsButton* B = Cast<ULcarsButton>(Button)) { if (B->Label) { return B->Label->GetText().ToString(); } }
		const UTextBlock* T = Button ? Cast<UTextBlock>(Button->GetChildAt(0)) : nullptr;
		return T ? T->GetText().ToString() : FString();
	}
	void SetLabel(UButton* Button, const FString& Text)
	{
		UTextBlock* T = nullptr;
		if (ULcarsButton* B = Cast<ULcarsButton>(Button)) { T = B->Label; }
		if (!T && Button) { T = Cast<UTextBlock>(Button->GetChildAt(0)); }
		const FString Up = Text.ToUpper();
		if (T && !T->GetText().ToString().Equals(Up, ESearchCase::CaseSensitive)) { T->SetText(FText::FromString(Up)); }
	}

	void FitLabel(UTextBlock* Text, float Room, float Size, bool bBold, float Least)
	{
		if (!Text) { return; }
		float At = Size;
		if (FSlateApplication::IsInitialized() && Room > 0.f)
		{
			const TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
			const FString Is = Text->GetText().ToString();
			while (At > Least && Measure->Measure(Is, CapsFont(At, bBold)).X > Room) { At = FMath::Max(At - 0.5f, Least); }
		}
		Text->SetFont(CapsFont(At, bBold));
	}

	TArray<FString> Fitting(const FString& Text, const FSlateFontInfo& Font, float Room)
	{
		TArray<FString> Words; Text.ParseIntoArrayWS(Words);
		TArray<FString> Out;
		if (!FSlateApplication::IsInitialized() || Room <= 0.f) { Out.Add(FString::Join(Words, TEXT(" "))); return Out; }
		const TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
		for (const FString& W : Words)
		{
			const FString With = Out.Num() > 0 ? Out.Last() + TEXT(" ") + W : W;
			if (Out.Num() > 0 && Measure->Measure(With, Font).X <= Room) { Out.Last() = With; } else { Out.Add(W); }
		}
		return Out;
	}

	UDataTable* TextStyles(float Size)
	{
		// One table for a size and a face, made when it is first asked for. (Rooted: a handful in a session, and the
		// text blocks that use them come and go.)
		static TMap<int32, UDataTable*> Made;
		const int32 Key = FMath::RoundToInt(Size * 10.f) * 4 + (int32)CurrentTypeface;
		if (UDataTable** Had = Made.Find(Key)) { return *Had; }
		UDataTable* Table = NewObject<UDataTable>(GetTransientPackage());
		Table->AddToRoot();
		Table->RowStruct = FRichTextStyleRow::StaticStruct();
		auto Row = [&](const TCHAR* Tag, const FLinearColor& Color, bool bBold)
		{
			FRichTextStyleRow R;
			R.TextStyle.SetFont(Font(Size, bBold)).SetColorAndOpacity(FSlateColor(Color)).SetShadowOffset(FVector2D::ZeroVector);
			Table->AddRow(FName(Tag), R);
		};
		Row(TEXT("Default"), Ink, false);
		Row(TEXT("b"), Gold, true);
		Row(TEXT("n"), Gold, false);
		Row(TEXT("good"), Green, true);
		Row(TEXT("bad"), Alarm, true);
		Row(TEXT("sky"), Sky, true);
		Row(TEXT("dim"), Dim, false);
		Made.Add(Key, Table);
		return Table;
	}

	/** The panel's own ground coming up from nothing, to be laid over the edge of a scroll box. */
	static UTexture2D* EdgeFade(bool bDown)
	{
		static UTexture2D* Made[2] = { nullptr, nullptr };
		UTexture2D*& T = Made[bDown ? 1 : 0];
		if (T) { return T; }
		constexpr int32 W = 4, H = 64;
		T = UTexture2D::CreateTransient(W, H, PF_B8G8R8A8);
		if (!T) { return nullptr; }
		T->AddToRoot();
		T->SRGB = true;
		const FColor Ground = Panel.ToFColor(true);
		if (FColor* Px = (FColor*)T->GetPlatformData()->Mips[0].BulkData.Lock(LOCK_READ_WRITE))
		{
			for (int32 y = 0; y < H; ++y)
			{
				const float K = (float)(bDown ? y : H - 1 - y) / (H - 1);
				const uint8 A = (uint8)FMath::RoundToInt(255.f * K * K * (3.f - 2.f * K));
				for (int32 x = 0; x < W; ++x) { Px[y * W + x] = FColor(Ground.R, Ground.G, Ground.B, A); }
			}
		}
		T->GetPlatformData()->Mips[0].BulkData.Unlock();
		T->UpdateResource();
		return T;
	}

	void StyleScroll(UScrollBox* Box)
	{
		if (!Box) { return; }
		FScrollBoxStyle S = Box->GetWidgetStyle();
		auto Edge = [](bool bDown) { FSlateBrush B; if (UTexture2D* T = EdgeFade(bDown)) { B.SetResourceObject(T); B.DrawAs = ESlateBrushDrawType::Image; } else { B.DrawAs = ESlateBrushDrawType::NoDrawType; } B.ImageSize = FVector2D(16.f, 64.f); return B; };
		S.SetTopShadowBrush(Edge(false)); S.SetBottomShadowBrush(Edge(true));
		Box->SetWidgetStyle(S);
		FScrollBarStyle B = Box->GetWidgetBarStyle();
		FSlateBrush None; None.DrawAs = ESlateBrushDrawType::NoDrawType;
		B.SetVerticalBackgroundImage(None); B.SetVerticalTopSlotImage(Rounded(Hex(0x1C1A26), AllRound(3.f))); B.SetVerticalBottomSlotImage(Rounded(Hex(0x1C1A26), AllRound(3.f)));
		B.SetNormalThumbImage(Rounded(Tan, AllRound(3.f))); B.SetHoveredThumbImage(Rounded(Peach, AllRound(3.f))); B.SetDraggedThumbImage(Rounded(Orange, AllRound(3.f)));
		B.SetThickness(7.f);
		Box->SetWidgetBarStyle(B);
		Box->SetScrollbarThickness(FVector2D(7.f, 7.f));
		Box->SetScrollbarPadding(FMargin(8.f, 0.f, 0.f, 0.f));
		Box->SetAllowOverscroll(false);
		Box->SetAnimateWheelScrolling(GetMotion() != ELcarsMotion::Off);
		Box->SetWheelScrollMultiplier(2.f);
	}
}
