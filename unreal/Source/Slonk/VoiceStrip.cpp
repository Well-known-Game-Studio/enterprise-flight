// Slonk - the strip at the foot of the view for orders by voice: see VoiceStrip.h.

#include "VoiceStrip.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/ButtonSlot.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "FlightDisplay.h"
#include "LcarsTheme.h"
#include "LcarsWidgets.h"
#include "Misc/App.h"
#include "CommonActivatableWidget.h"
#include "SlonkUIRoot.h"
#include "StarshipHUD.h"
#include "StarshipPlayerController.h"

using EIs = FVoiceReadout::EIs;

namespace VoiceFace
{
	static constexpr float Seam = 4.f;
}

FString UVoiceStrip::Written(const FVoiceReadout& R) const
{
	const bool bLittle = Wide < Broad - 20.f;
	switch (R.Is)
	{
	case EIs::Deaf: return bLittle && R.Words.Contains(TEXT(".")) ? R.Words.Left(R.Words.Find(TEXT("."))) : R.Words;
	case EIs::Early: return TEXT("Getting ready");
	case EIs::Rests: return bLittle ? TEXT("Hold to speak") : bPanel ? TEXT("Hold or touch it, and speak") : TEXT("Hold or touch it, or Left Ctrl, and speak");
	case EIs::Listens: return TEXT("Listening");
	case EIs::Speaks: return TEXT("Listening");
	case EIs::Thinks: return TEXT("...");
	case EIs::Heard: return bLittle ? R.Words : FString::Printf(TEXT("\u201c%s\u201d"), *R.Words);
	case EIs::Asks: return FString::Printf(TEXT("Did you say \u201c%s\u201d?%s"), *R.Words, R.bHushed ? TEXT("\nNot listening while the crew speak") : TEXT(""));
	case EIs::Muted: return TEXT("Not listening");
	case EIs::Hushed: return bLittle ? TEXT("Not listening") : TEXT("Not listening while the crew speak");
	case EIs::Again: return bLittle ? TEXT("Say again?") : R.Words;
	default: return R.Words;
	}
}

TWeakObjectPtr<UCaptainsVoice> UVoiceStrip::StandInVoice;
UCaptainsVoice* UVoiceStrip::Voice() const { const AStarshipPlayerController* PC = Player(); return PC ? PC->GetVoice() : StandInVoice.Get(); }

bool UVoiceStrip::Initialize()
{
	using namespace Lcars; using namespace VoiceFace;
	const bool bFirst = Super::Initialize();
	if (!bFirst || !WidgetTree || WidgetTree->RootWidget || HasAnyFlags(RF_ClassDefaultObject)) { return bFirst; }
	SetVisibility(ESlateVisibility::SelfHitTestInvisible); SetIsFocusable(false);
	Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("Root")); WidgetTree->RootWidget = Root; Root->SetVisibility(ESlateVisibility::Collapsed);
	UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	auto Pill = [this](const FString& Name, const FString& Label, const FLinearColor& C, const FVector4& Radii, TFunction<void()> Do)
	{
		ULcarsButton* B = MakeButton(Name, MoveTemp(Do)); B->Wear(C, Radii); B->Label = MakeText(WidgetTree, Label, 14.f, Black, true, true); B->Label->SetJustification(ETextJustify::Center);
		if (UButtonSlot* S = Cast<UButtonSlot>(B->AddChild(B->Label))) { S->SetPadding(FMargin(0.f)); S->SetHorizontalAlignment(HAlign_Center); S->SetVerticalAlignment(VAlign_Center); }
		return B;
	};
	Speak = Pill(TEXT("Voice"), TEXT("Voice"), Peach, FVector4(High * 0.5f, 0.f, 0.f, High * 0.5f), [] {});
	Speak->OnPressed.AddDynamic(this, &UVoiceStrip::Down); Speak->OnReleased.AddDynamic(this, &UVoiceStrip::Up);
	SpeakRoom = Sized(Speak, ButtonW, High); Row->AddChildToHorizontalBox(SpeakRoom);
	Face = MakeBlock(WidgetTree, FLinearColor(Panel.R, Panel.G, Panel.B, 0.78f), FVector4(0.f, High * 0.5f, High * 0.5f, 0.f)); Face->SetPadding(FMargin(0.f));
	UOverlay* On = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass()); Face->AddChild(On);
	Words = MakeText(WidgetTree, FString(), 15.f, Ink, false, false); Cut(Words);
	if (UOverlaySlot* S = On->AddChildToOverlay(Words)) { S->SetHorizontalAlignment(HAlign_Fill); S->SetVerticalAlignment(VAlign_Center); S->SetPadding(FMargin(12.f, 0.f, 14.f, 2.f)); }
	LevelInk = MakeBlock(WidgetTree, Sky, FVector4(0.f, 0.f, 0.f, 0.f)); Level = Sized(LevelInk, 1.f, 3.f);
	if (UOverlaySlot* S = On->AddChildToOverlay(Level)) { S->SetHorizontalAlignment(HAlign_Left); S->SetVerticalAlignment(VAlign_Bottom); }
	Room = Sized(Face, 0.f, High);
	Yes = Sized(Pill(TEXT("Yes"), TEXT("Yes"), Green, FVector4(0.f, 0.f, 0.f, 0.f), [this] { if (UCaptainsVoice* V = Voice()) { V->Answer(true); } }), 0.f, High);
	No = Sized(Pill(TEXT("No"), TEXT("No"), Salmon, FVector4(0.f, High * 0.5f, High * 0.5f, 0.f), [this] { if (UCaptainsVoice* V = Voice()) { V->Answer(false); } }), 0.f, High);
	for (USizeBox* B : { Room.Get(), Yes.Get(), No.Get() }) { if (UHorizontalBoxSlot* S = Row->AddChildToHorizontalBox(B)) { S->SetPadding(FMargin(Seam, 0.f, 0.f, 0.f)); S->SetSize(FSlateChildSize(ESlateSizeRule::Fill)); } }
	Over = MakeBlock(WidgetTree, FLinearColor(Panel.R, Panel.G, Panel.B, 0.86f), FVector4(10.f, 10.f, 10.f, 10.f)); Over->SetPadding(FMargin(14.f, 6.f, 14.f, 8.f));
	Question = MakeText(WidgetTree, FString(), 17.f, Gold, false, false); Question->SetAutoWrapText(false); Question->SetWrapTextAt(Broad - 30.f); Question->SetJustification(ETextJustify::Center); Over->AddChild(Question);
	UVerticalBox* Both = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass()); if (UVerticalBoxSlot* S = Both->AddChildToVerticalBox(Over)) { S->SetPadding(FMargin(0.f, 0.f, 0.f, Seam)); } Both->AddChildToVerticalBox(Row);
	for (UWidget* W : { (UWidget*)Over, (UWidget*)Yes, (UWidget*)No }) { W->SetVisibility(ESlateVisibility::Collapsed); }
	Whole = Sized(Both, Broad, 0.f);
	if (UCanvasPanelSlot* S = Root->AddChildToCanvas(Whole)) { S->SetAnchors(FAnchors(0.5f, 1.f)); S->SetAlignment(FVector2D(0.5, 1.0)); S->SetAutoSize(true); S->SetPosition(FVector2D(0.0, -Edge)); }
	return bFirst;
}

// (Nothing here takes the keys, and Slate gives them to the view then: with a panel open they are the panel's, and go back to it.)
FReply UVoiceStrip::NativeOnPreviewMouseButtonDown(const FGeometry& G, const FPointerEvent& E) { bTouched = true; return Super::NativeOnPreviewMouseButtonDown(G, E); }
void UVoiceStrip::Down() { if (UCaptainsVoice* V = Voice()) { V->Press(true); } }
void UVoiceStrip::Up() { if (UCaptainsVoice* V = Voice()) { V->Release(); } }
bool UVoiceStrip::IsShown() const { return Root && Root->GetVisibility() != ESlateVisibility::Collapsed; }
bool UVoiceStrip::Covers(const FVector2D& Window, FSlateRect& Out) const
{
	if (!IsShown() || !Whole) { return false; }
	const float At = (float)Window.X * 0.5f + Mid, Foot = (float)Window.Y - Edge, Tall = FMath::Max((float)Whole->GetDesiredSize().Y, High);
	Out = FSlateRect(At - Wide * 0.5f, Foot - Tall, At + Wide * 0.5f, Foot); return true;
}

const UWidget* UVoiceStrip::WholeWidget() const { return Whole; }

void UVoiceStrip::Stand(const FVector2D& Window, bool bUnder)
{
	if (!Whole || Window.X < 1.0) { return; }
	const float W = (float)Window.X, From = UFlightDisplay::SaidTo + 12.f, To = W - UFlightDisplay::MapEdge - UFlightDisplay::MapW - UFlightDisplay::TabsW - UFlightDisplay::TabsGap - 12.f;
	// (Under a panel there is neither of those, and the frame of one leaves some forty units at the foot.)
	const float NewWide = bUnder ? Broad : FMath::Clamp(To - From, Narrow, Broad), NewMid = bUnder ? 0.f : FMath::Max(FMath::Min(W * 0.5f, To - NewWide * 0.5f), From + NewWide * 0.5f) - W * 0.5f, NewEdge = bUnder ? 5.f : 28.f;
	if (NewWide == Wide && NewMid == Mid && NewEdge == Edge && bUnder == bPanel) { return; }
	Wide = NewWide; Mid = NewMid; Edge = NewEdge; bPanel = bUnder; Whole->SetWidthOverride(Wide); ButtonW = Wide < 260.f ? 56.f : 88.f; SpeakRoom->SetWidthOverride(ButtonW); Question->SetWrapTextAt(Wide - 30.f);
	// (A question lies over the foot of the panel, where its keys are written: nothing of them is to show through.)
	Over->SetBrushColor(FLinearColor(Lcars::Panel.R, Lcars::Panel.G, Lcars::Panel.B, bUnder ? 1.f : 0.86f));
	if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(Whole->Slot)) { S->SetPosition(FVector2D(Mid, -Edge)); }
}

void UVoiceStrip::Show(const FVoiceReadout& Now)
{
	using namespace Lcars;
	Is = Now; const ESlateVisibility Vis = Now.Is == EIs::Away ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible;
	if (Root->GetVisibility() != Vis) { Root->SetVisibility(Vis); }
	if (Now.Is == EIs::Away) { return; }
	const FText Line = FText::FromString(Written(Now)); UTextBlock* To = Now.Is == EIs::Asks ? Question : Words; if (!To->GetText().EqualTo(Line)) { To->SetText(Line); }
	const bool bAsks = Now.Is == EIs::Asks, bOn = Now.Is == EIs::Listens || Now.Is == EIs::Speaks, bDull = Now.Is == EIs::Deaf || Now.Is == EIs::Early || Now.Is == EIs::Muted || Now.bHushed;
	Words->SetColorAndOpacity(FSlateColor(Now.Is == EIs::Heard ? Sky : Now.Is == EIs::Again ? Gold : Now.Is == EIs::Deaf ? Alarm : bOn ? Ink : Dim));
	Speak->SetBase(Now.Is == EIs::Speaks ? Orange : bDull ? Darker(Lilac, 0.4f) : bOn ? Gold : Peach);
	auto There = [](UWidget* W, bool bIs) { const ESlateVisibility As = bIs ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed; if (W->GetVisibility() != As) { W->SetVisibility(As); } };
	There(Over, bAsks); There(Yes, bAsks); There(No, bAsks); There(Room, !bAsks);
}

void UVoiceStrip::Advance(float Dt)
{
	if (!IsShown()) { return; }
	const bool bOn = Is.Is == EIs::Listens || Is.Is == EIs::Speaks; const float To = bOn ? Is.Level : 0.f;
	Bar = FMath::FInterpTo(Bar, To, Dt, 18.f); Level->SetWidthOverride(FMath::Max(1.f, Bar * (Wide - ButtonW - VoiceFace::Seam - High))); LevelInk->SetRenderOpacity(bOn ? 1.f : 0.f);
	AdvanceButtons(Dt);
}

void UVoiceStrip::NativeTick(const FGeometry& Geometry, float Dt)
{
	Super::NativeTick(Geometry, Dt);
	const AStarshipPlayerController* PC = Player(); const AStarshipHUD* H = Hud(); USlonkUIRoot* UI = PC ? PC->GetUIRoot() : nullptr; const UCaptainsVoice* V = Voice();
	// (It stays when the rest of the display is put away, and under a panel: who is listened to has to see it, and what was made of it.)
	if (V) { Stand(FVector2D(Geometry.GetLocalSize()), UI && UI->IsMenuOpen()); Show(H && !H->IsLoading() ? V->Read() : FVoiceReadout()); }
	if (bTouched) { bTouched = false; if (UCommonActivatableWidget* Top = !UI ? nullptr : UI->TopPopup() ? UI->TopPopup() : UI->TopMenu()) { Top->SetFocus(); } }
	Advance((float)FMath::Min(FApp::GetDeltaTime(), 0.1));
}
