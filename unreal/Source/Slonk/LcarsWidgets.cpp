// Slonk - the pieces the LCARS panels are made of.

#include "LcarsWidgets.h"
#include "LcarsPanel.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/BorderSlot.h"
#include "Components/ButtonSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ProgressBar.h"
#include "Components/RichTextBlock.h"
#include "Components/ScrollBox.h"
#include "Components/ScrollBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/Spacer.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Widgets/SCompoundWidget.h"
#include "Rendering/DrawElements.h"

// ---------------------------------------------------------------------------------------------------------------------
// The button

void ULcarsButton::SetRadii(const FVector4& InRadii)
{
	// (Whether it was ever dressed is asked outright: the engine's own button is a rounded box too, grey with an outline.)
	if (bDressed && Radii == InRadii) { return; }
	Radii = InRadii; bDressed = true;
	const FSlateBrush Face = Lcars::Rounded(FLinearColor::White, Radii);
	FButtonStyle S;
	S.SetNormal(Face); S.SetHovered(Face); S.SetPressed(Face); S.SetDisabled(Face);
	S.SetNormalPadding(FMargin(0.f)); S.SetPressedPadding(FMargin(0.f));
	SetStyle(S);
}

void ULcarsButton::Wear(const FLinearColor& InBase, const FVector4& InRadii)
{
	SetRadii(InRadii);
	Base = Now = Set = InBase;
	SetBackgroundColor(InBase);
	SetRenderTransformPivot(FVector2D(0.5f, 0.5f));
}

void ULcarsButton::SetSkin(UBorder* Border, const FLinearColor& Rest, const FLinearColor& Over)
{
	for (FSkin& S : Skins) { if (S.Border == Border) { S.Rest = Rest; S.Over = Over; return; } }
	Skins.Add({ Border, Rest, Over, Rest });
	if (Border) { Border->SetBrushColor(Rest); }
}

void ULcarsButton::Advance(float Dt)
{
	const bool bStill = Lcars::GetMotion() == ELcarsMotion::Off;
	auto Toward = [&](float& V, float To, float Seconds) { const float T = Lcars::Lasts(Seconds); V = T <= 0.f ? To : FMath::FInterpConstantTo(V, To, Dt, 1.f / T); };
	const bool bLive = GetIsEnabled(), bOver = bLive && IsHovered();
	const bool bLit = bLive && bHeld;
	Toward(Warm, bOver || bLit ? 1.f : 0.f, bOver || bLit ? 0.10f : 0.22f);
	Toward(Give, IsPressed() ? 1.f : 0.f, 0.08f);
	auto Going = [&](const FLinearColor& From, const FLinearColor& To) { return bStill || From.Equals(To, 0.004f) ? To : FMath::CInterpTo(From, To, Dt, 14.f); };
	Now = Going(Now, Base);
	// (Where the keys are is told from where the pointer is by being brighter, and by its going up and down.)
	const float Glow = !bLit ? 0.f : Lcars::GetMotion() == ELcarsMotion::Full ? 0.5f + 0.5f * FMath::Cos((float)FMath::Fmod(FApp::GetCurrentTime(), 1.6) * UE_TWO_PI / 1.6f) : 1.f;
	const float Up = 0.35f + 0.3f * Glow;
	FLinearColor Want = FMath::Lerp(Now, FLinearColor(Now.R + (1.f - Now.R) * Up, Now.G + (1.f - Now.G) * Up, Now.B + (1.f - Now.B) * Up, Now.A), Warm);
	if (!bLive) { Want = Lcars::Darker(Now, 0.6f); }   // (one that can not be pressed just now is dull)
	if (!Want.Equals(Set, 0.001f)) { Set = Want; SetBackgroundColor(Set); }
	for (FSkin& S : Skins)
	{
		UBorder* B = S.Border.Get();
		if (!B) { continue; }
		S.Now = Going(S.Now, bLive ? Lcars::Brighter(FMath::Lerp(S.Rest, S.Over, Warm), (0.03f + 0.07f * Glow) * (bLit ? Warm : 0.f)) : Lcars::Darker(S.Rest, 0.6f));
		if (!B->GetBrushColor().Equals(S.Now, 0.001f)) { B->SetBrushColor(S.Now); }
	}
	const float K = bStill ? 0.f : Give;
	if (K != SetGive) { SetGive = K; SetRenderScale(FVector2D(1.f - 0.02f * K)); }
}

// ---------------------------------------------------------------------------------------------------------------------
// The holder

/** Clips and moves its one child by how much of it has come in. */
class SLcarsReveal : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SLcarsReveal) {}
	SLATE_END_ARGS()
	void Construct(const FArguments&) { SetCanTick(false); }
	void SetContent(const TSharedRef<SWidget>& In) { ChildSlot[In]; }

	double StartAt = -1.0, EndAt = -1.0;
	FVector2f From = FVector2f::ZeroVector;
	bool bWipe = true;

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const override
	{
		// (The app's time, not the window's: a film taken at a fixed step runs by it.)
		const double At = FApp::GetCurrentTime();
		if (At >= EndAt) { return SCompoundWidget::OnPaint(Args, Geo, Cull, Out, Layer, Style, bEnabled); }
		// (Not come in yet, it is there to be pressed all the same: painted, and clear. So it is while it comes in, after what
		// is seen of it: the pointer finds a widget where it was last painted, and as much of it as was not clipped.)
		FWidgetStyle Clear = Style; Clear.BlendColorAndOpacityTint(FLinearColor(1.f, 1.f, 1.f, 0.f));
		if (At <= StartAt) { return SCompoundWidget::OnPaint(Args, Geo, Cull, Out, Layer, Clear, bEnabled); }
		const float T = Lcars::Ease((float)((At - StartAt) / FMath::Max(EndAt - StartAt, 1e-4)));
		const FVector2f Size = Geo.GetLocalSize();
		const FGeometry Moved = From.IsZero() ? Geo : Geo.MakeChild(Size, FSlateLayoutTransform(From * (1.f - T)));
		FWidgetStyle Faded = Style; Faded.BlendColorAndOpacityTint(FLinearColor(1.f, 1.f, 1.f, FMath::Clamp(T * 1.6f, 0.f, 1.f)));
		if (bWipe) { Out.PushClip(FSlateClippingZone(Geo.MakeChild(FVector2f(Size.X * T, Size.Y + 8.f), FSlateLayoutTransform(FVector2f(0.f, -4.f))))); }
		Layer = SCompoundWidget::OnPaint(Args, Moved, Cull, Out, Layer, Faded, bEnabled);
		if (bWipe) { Out.PopClip(); }
		return SCompoundWidget::OnPaint(Args, Geo, Cull, Out, Layer, Clear, bEnabled);
	}
};

TSharedRef<SWidget> ULcarsReveal::RebuildWidget()
{
	Mine = SNew(SLcarsReveal);
	Mine->StartAt = StartAt; Mine->EndAt = EndAt; Mine->From = FVector2f(From); Mine->bWipe = bWipe;
	if (UWidget* C = GetContent()) { Mine->SetContent(C->TakeWidget()); }
	return Mine.ToSharedRef();
}

void ULcarsReveal::ReleaseSlateResources(bool bReleaseChildren)
{
	Super::ReleaseSlateResources(bReleaseChildren);
	Mine.Reset();
}

void ULcarsReveal::OnSlotAdded(UPanelSlot* InSlot) { if (Mine && InSlot && InSlot->Content) { Mine->SetContent(InSlot->Content->TakeWidget()); } }
void ULcarsReveal::OnSlotRemoved(UPanelSlot* InSlot) { if (Mine) { Mine->SetContent(SNullWidget::NullWidget); } }

void ULcarsReveal::Play(float Delay, float Duration)
{
	const double At = FApp::GetCurrentTime();
	StartAt = At + Lcars::Lasts(Delay); EndAt = StartAt + Lcars::Lasts(Duration);
	if (Mine) { Mine->StartAt = StartAt; Mine->EndAt = EndAt; Mine->From = FVector2f(From); Mine->bWipe = bWipe; }
}

// ---------------------------------------------------------------------------------------------------------------------
// The list

bool ULcarsList::Initialize()
{
	const bool bFirst = Super::Initialize();
	if (bFirst && WidgetTree && !WidgetTree->RootWidget && !HasAnyFlags(RF_ClassDefaultObject))
	{
		Scroll = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("Rows"));
		Lcars::StyleScroll(Scroll);
		WidgetTree->RootWidget = Scroll;
		Stack = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		Scroll->AddChild(Stack);
		EmptyText = Lcars::MakeText(WidgetTree, FString(), Lcars::BodyType, Lcars::Dim, false, false);
		EmptyText->SetAutoWrapText(true); EmptyText->SetVisibility(ESlateVisibility::Collapsed);
		Stack->AddChildToVerticalBox(EmptyText);
		Above = WidgetTree->ConstructWidget<USpacer>(USpacer::StaticClass()); Stack->AddChildToVerticalBox(Above);
		// (The rows in a box of their own: one put in among others by its place goes to the end of a box that is already on the screen.)
		Stack->AddChildToVerticalBox(RowBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass()));
		Below = WidgetTree->ConstructWidget<USpacer>(USpacer::StaticClass()); Stack->AddChildToVerticalBox(Below);
	}
	return bFirst;
}

void ULcarsList::Make()
{
	using namespace Lcars;
	FRowWidgets W;
	auto Sized = [this]() { return WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass()); };
	W.Box = Sized();
	W.Button = WidgetTree->ConstructWidget<ULcarsButton>(ULcarsButton::StaticClass());
	W.Button->Wear(FLinearColor::Transparent, FVector4(0.f, 0.f, 0.f, 0.f));
	W.Box->AddChild(W.Button);
	UHorizontalBox* Across = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	if (UButtonSlot* S = Cast<UButtonSlot>(W.Button->AddChild(Across))) { S->SetPadding(FMargin(0.f)); S->SetHorizontalAlignment(HAlign_Fill); S->SetVerticalAlignment(VAlign_Fill); }
	// The cap.
	W.CapBox = Sized(); W.CapBox->SetWidthOverride(StripW);
	W.Cap = MakeBlock(WidgetTree, Lilac, FVector4(26.f, 0.f, 0.f, 26.f));
	W.CapText = MakeText(WidgetTree, FString(), 13.f, Black, false, true);
	W.Cap->AddChild(W.CapText);
	if (UBorderSlot* S = Cast<UBorderSlot>(W.CapText->Slot)) { S->SetHorizontalAlignment(HAlign_Right); S->SetVerticalAlignment(VAlign_Bottom); S->SetPadding(FMargin(0.f, 0.f, 8.f, 5.f)); }
	W.CapBox->AddChild(W.Cap);
	if (UHorizontalBoxSlot* S = Across->AddChildToHorizontalBox(W.CapBox)) { S->SetVerticalAlignment(VAlign_Fill); S->SetPadding(FMargin(0.f, 0.f, SeamH, 0.f)); }
	// The body: what it is, and the line under it. (Cut short with dots, where it is longer than the row.)
	W.Body = MakeBlock(WidgetTree, Well, FVector4(0.f, 0.f, 0.f, 0.f));
	UVerticalBox* Lines = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	W.Title = MakeText(WidgetTree, FString(), 18.f, Ink, false, false); W.Title->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
	W.Sub = MakeText(WidgetTree, FString(), NoteType, Dim, false, false); W.Sub->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
	Lines->AddChildToVerticalBox(W.Title); Lines->AddChildToVerticalBox(W.Sub);
	W.Body->AddChild(Lines);
	if (UBorderSlot* S = Cast<UBorderSlot>(Lines->Slot)) { S->SetVerticalAlignment(VAlign_Center); S->SetPadding(FMargin(17.f, 0.f, 12.f, 1.f)); }
	W.Body->SetClipping(EWidgetClipping::ClipToBounds);
	if (UHorizontalBoxSlot* S = Across->AddChildToHorizontalBox(W.Body)) { S->SetSize(FSlateChildSize(ESlateSizeRule::Fill)); S->SetVerticalAlignment(VAlign_Fill); S->SetPadding(FMargin(0.f, 0.f, SeamH, 0.f)); }
	// The figure.
	W.DueBox = Sized(); W.DueBox->SetMinDesiredWidth(108.f);
	W.Due = MakeBlock(WidgetTree, Well, FVector4(0.f, 0.f, 0.f, 0.f));
	UVerticalBox* Figure = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	W.DueText = MakeText(WidgetTree, FString(), 16.f, Peach, false, true); W.DueSub = MakeText(WidgetTree, FString(), SmallCaps, Dim, false, true);
	if (UVerticalBoxSlot* S = Figure->AddChildToVerticalBox(W.DueText)) { S->SetHorizontalAlignment(HAlign_Right); }
	if (UVerticalBoxSlot* S = Figure->AddChildToVerticalBox(W.DueSub)) { S->SetHorizontalAlignment(HAlign_Right); }
	W.Due->AddChild(Figure);
	if (UBorderSlot* S = Cast<UBorderSlot>(Figure->Slot)) { S->SetVerticalAlignment(VAlign_Center); S->SetHorizontalAlignment(HAlign_Right); S->SetPadding(FMargin(12.f, 0.f, 16.f, 1.f)); }
	W.DueBox->AddChild(W.Due);
	if (UHorizontalBoxSlot* S = Across->AddChildToHorizontalBox(W.DueBox)) { S->SetVerticalAlignment(VAlign_Fill); }

	const int32 At = Rows.Num();
	ULcarsButtonBinding* Press = NewObject<ULcarsButtonBinding>(this);
	Press->Button = W.Button;
	Press->Fn = [this, At]() { if (Rows.IsValidIndex(At) && Rows[At].Index != INDEX_NONE && OnClick) { OnClick(Rows[At].Index); } };
	W.Button->OnClicked.AddDynamic(Press, &ULcarsButtonBinding::Fire);
	Presses.Add(Press);
	RowBox->AddChildToVerticalBox(W.Box);
	if (UVerticalBoxSlot* S = Cast<UVerticalBoxSlot>(W.Box->Slot)) { S->SetPadding(FMargin(0.f, 0.f, 0.f, SeamH)); }
	Rows.Add(W);
}

void ULcarsList::Dress(FRowWidgets& W, int32 Index, bool bStrip)
{
	using namespace Lcars;
	W.Index = Index; W.bStrip = bStrip;
	const FLcarsRow R = Row(Index);
	auto Put = [](UTextBlock* T, const FString& S) { if (!T->GetText().ToString().Equals(S, ESearchCase::CaseSensitive)) { T->SetText(FText::FromString(S)); } };
	Put(W.CapText, R.Cap.ToUpper()); Put(W.Title, R.Title); Put(W.Sub, R.Sub); Put(W.DueText, R.Due.ToUpper()); Put(W.DueSub, R.DueSub.ToUpper());
	const ESlateVisibility Rest = bStrip ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible;
	W.Sub->SetVisibility(R.Sub.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	W.DueSub->SetVisibility(R.DueSub.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	W.Body->SetVisibility(Rest);
	W.DueBox->SetVisibility(R.Due.IsEmpty() ? ESlateVisibility::Collapsed : Rest);
	W.CapBox->SetVisibility(ESlateVisibility::HitTestInvisible);
	// (In a strip the caps are all there is: the one that is open stands out by being whole, and the rest are dull.)
	const FLinearColor Cap = bStrip && !R.bOn ? Darker(R.Color, 0.62f) : R.bDull ? Darker(R.Color, 0.5f) : R.Color;
	W.Button->SetSkin(W.Cap, Cap, bStrip && !R.bOn ? Darker(R.Color, 0.2f) : Brighter(Cap, 0.12f));
	W.Button->SetSkin(W.Body, R.bOn ? WellOn : Well, R.bOn ? Brighter(WellOn, 0.01f) : WellOver);
	W.Button->SetSkin(W.Due, R.bOn ? WellOn : Well, R.bOn ? Brighter(WellOn, 0.01f) : WellOver);
	W.CapBox->SetWidthOverride(bStrip && !R.bOn ? StripW - 10.f : StripW);
}

void ULcarsList::Renew() { bRenew = true; }

const UWidget* ULcarsList::RowWidget(int32 Index) const
{
	for (const FRowWidgets& W : Rows) { if (W.Index == Index && Index != INDEX_NONE) { return W.Box; } }
	return nullptr;
}

void ULcarsList::Show(int32 Index) { ShowIndex = Index; ShowTries = 3; }

bool ULcarsList::InSight(int32 Index) const
{
	const float ViewH = Scroll ? Scroll->GetCachedGeometry().GetLocalSize().Y : 0.f, Offset = Scroll ? Scroll->GetScrollOffset() : 0.f, Top = Index * RowStep();
	return Index >= 0 && ViewH > 1.f && Top + RowH > Offset && Top < Offset + ViewH;
}

bool ULcarsList::IsPressing() const { return Rows.ContainsByPredicate([](const FRowWidgets& W) { return W.Button && W.Button->IsPressed(); }); }

float ULcarsList::ShownOffset() const
{
	if (!Scroll || !Stack || Stack->GetCachedGeometry().GetLocalSize().Y < 1.f) { return Scroll ? Scroll->GetScrollOffset() : 0.f; }
	return FMath::Max(-(float)Scroll->GetCachedGeometry().AbsoluteToLocal(Stack->GetCachedGeometry().GetAbsolutePosition()).Y, 0.f);
}

void ULcarsList::Advance(float Dt)
{
	if (!Scroll || !Num || !Row) { return; }
	const int32 N = Num();
	const float ViewH = Scroll->GetCachedGeometry().GetLocalSize().Y;
	const float View = ViewH > 1.f ? ViewH : 700.f;   // (before it has been laid out)
	// A strip's caps share the column's height out between them, tall for a few and never less than can be pressed.
	const float StripH = FMath::Clamp(View / FMath::Max(N, 1) - SeamH, StripLeastH, StripMostH);
	const float Want = FMath::Lerp(FullH, StripH, FMath::Clamp(Strip, 0.f, 1.f));
	const bool bStrip = Strip > 0.65f;
	const bool bSized = !FMath::IsNearlyEqual(Want, RowH, 0.05f);
	const bool bOther = N != Was; Was = N;
	float Offset = Scroll->GetScrollOffset();
	if (bSized) { Offset *= (Want + SeamH) / RowStep(); RowH = Want; Scroll->SetScrollOffset(Offset); }   // (the same rows stay in sight)
	if (bOther) { Offset = FMath::Clamp(Offset, 0.f, FMath::Max(N * RowStep() - View, 0.f)); Scroll->SetScrollOffset(Offset); }   // (a shorter list ends sooner)
	const float Step = RowStep();
	if (ShowTries > 0 && ViewH > 1.f)
	{
		// To the row that is to be in sight, before the rows are made for where it is; on every frame while they fold. (And
		// more than once after: the scroll box knows how far it goes only when they have been laid out.)
		if (!bSized) { --ShowTries; }
		if (ShowIndex >= 0 && ShowIndex < N)
		{
			const float Top = ShowIndex * Step, End = Top + RowH, Room = FMath::Min(Step, FMath::Max(ViewH - RowH, 0.f) * 0.5f), Most = FMath::Max(N * Step - ViewH, 0.f);
			const float To = FMath::Min(Top - Room < Offset ? FMath::Max(Top - Room, 0.f) : End + Room > Offset + ViewH ? End + Room - ViewH : Offset, Most);
			if (!FMath::IsNearlyEqual(To, Offset, 0.5f)) { Offset = To; Scroll->SetScrollOffset(Offset); }
		}
	}
	// The wheel sends the scroll box on ahead of what is on the screen, which follows: there are rows for all there is
	// between the two. Sent further than that (to the other end of the list, say), it is there at once.
	const float Shown = bSized || bOther ? Offset : ShownOffset();
	const bool bFar = FMath::Abs(Shown - Offset) > 1.5f * View;
	Scroll->SetScrollAnimationInterpolationSpeed(bFar || bSized || bOther || Lcars::GetMotion() == ELcarsMotion::Off ? 0.f : 15.f);
	const float From = bFar ? Offset : FMath::Min(Shown, Offset), Over = bFar ? 0.f : FMath::Abs(Shown - Offset);
	const int32 Fit = FMath::Min(FMath::CeilToInt((View + Over) / Step) + 2, N);
	const int32 At = FMath::Clamp(FMath::FloorToInt(From / Step), 0, FMath::Max(N - Fit, 0));
	const bool bMade = Rows.Num() < Fit;
	while (Rows.Num() < Fit) { Make(); }
	if (bRenew || bMade || bSized || At != First || Fit != Used || bStrip != bStripNow)
	{
		const bool bAll = bRenew || bMade || bStrip != bStripNow;
		// (A strip is as narrow as its caps: a bar beside them would take a third of them. The wheel still turns it, and its end fades where there is more.)
		if (bStrip != bStripNow) { Scroll->SetScrollBarVisibility(bStrip ? ESlateVisibility::Collapsed : ESlateVisibility::Visible); }
		First = At; Used = Fit; bStripNow = bStrip; bRenew = false;
		Above->SetSize(FVector2D(1.f, At * Step)); Below->SetSize(FVector2D(1.f, FMath::Max(N - At - Fit, 0) * Step));
		for (int32 i = 0; i < Rows.Num(); ++i)
		{
			FRowWidgets& W = Rows[i];
			const bool bUsed = i < Fit;
			W.Box->SetVisibility(bUsed ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
			if (!bUsed) { W.Index = INDEX_NONE; continue; }
			W.Box->SetHeightOverride(RowH);
			if (bAll || W.Index != At + i) { Dress(W, At + i, bStrip); }
		}
		EmptyText->SetVisibility(N == 0 && !bStrip ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		if (N == 0 && !EmptyText->GetText().ToString().Equals(Empty)) { EmptyText->SetText(FText::FromString(Empty)); }
	}
	for (FRowWidgets& W : Rows) { if (W.Index != INDEX_NONE) { W.Button->SetHeld(W.Index == HeldRow); W.Button->Advance(Dt); } }
}

bool ULcarsList::Click(const FString& Name, bool bWhole)
{
	if (!Num || !Row || !OnClick || Name.IsEmpty()) { return false; }
	for (int32 i = 0, N = Num(); i < N; ++i)
	{
		const FLcarsRow R = Row(i);
		const FString& Is = R.Name.IsEmpty() ? R.Title : R.Name;
		if (bWhole ? Is.Equals(Name, ESearchCase::IgnoreCase) || R.Title.Equals(Name, ESearchCase::IgnoreCase) : Is.StartsWith(Name, ESearchCase::IgnoreCase) || R.Title.StartsWith(Name, ESearchCase::IgnoreCase))
		{
			OnClick(i);
			return true;
		}
	}
	return false;
}

// ---------------------------------------------------------------------------------------------------------------------
// The factories

namespace Lcars
{
	UWidget* Prose(UWidgetTree* Tree, const FString& Marked, float Size, const FLinearColor& Color)
	{
		URichTextBlock* T = Tree->ConstructWidget<URichTextBlock>(URichTextBlock::StaticClass());
		T->SetTextStyleSet(TextStyles(Size));
		if (!Color.Equals(Ink)) { T->SetDefaultColorAndOpacity(FSlateColor(Color)); }
		T->SetAutoWrapText(true);
		T->SetLineHeightPercentage(1.22f);
		T->SetText(FText::FromString(Marked));
		return T;
	}

	UWidget* Point(UWidgetTree* Tree, const FString& Marked, const FLinearColor& Color, float Size)
	{
		UHorizontalBox* Row = Tree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		USizeBox* Bar = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass()); Bar->SetWidthOverride(14.f); Bar->SetHeightOverride(6.f);
		Bar->AddChild(MakeBlock(Tree, Color, AllRound(3.f)));
		if (UHorizontalBoxSlot* S = Row->AddChildToHorizontalBox(Bar)) { S->SetVerticalAlignment(VAlign_Top); S->SetPadding(FMargin(2.f, Size * 0.80f, 14.f, 0.f)); }
		if (UHorizontalBoxSlot* S = Row->AddChildToHorizontalBox(Prose(Tree, Marked, Size))) { S->SetSize(FSlateChildSize(ESlateSizeRule::Fill)); }
		return Row;
	}

	UWidget* Heading(UWidgetTree* Tree, const FString& Text, const FLinearColor& Color)
	{
		UHorizontalBox* Row = Tree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		if (UHorizontalBoxSlot* S = Row->AddChildToHorizontalBox(MakeText(Tree, Text, HeadType, Color, false, true))) { S->SetVerticalAlignment(VAlign_Center); S->SetPadding(FMargin(0.f, 0.f, 15.f, 0.f)); }
		USizeBox* Line = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass()); Line->SetHeightOverride(2.f);
		Line->AddChild(MakeBlock(Tree, Rule, FVector4(0.f, 0.f, 0.f, 0.f)));
		if (UHorizontalBoxSlot* S = Row->AddChildToHorizontalBox(Line)) { S->SetSize(FSlateChildSize(ESlateSizeRule::Fill)); S->SetVerticalAlignment(VAlign_Center); }
		return Row;
	}

	UWidget* Tag(UWidgetTree* Tree, const FString& Text, const FLinearColor& Color)
	{
		UBorder* B = MakeBlock(Tree, Color, AllRound(13.f));
		UTextBlock* T = MakeText(Tree, Text, 13.f, Black, false, true);
		B->AddChild(T);
		if (UBorderSlot* S = Cast<UBorderSlot>(T->Slot)) { S->SetPadding(FMargin(12.f, 1.f, 12.f, 2.f)); S->SetVerticalAlignment(VAlign_Center); }
		return B;
	}

	FLinearColor MarkColor(SlonkProse::EMark Mark, const FLinearColor& Quiet)
	{
		return Mark == SlonkProse::EMark::Good ? Green : Mark == SlonkProse::EMark::Bad ? Salmon : Mark == SlonkProse::EMark::Done ? Sky : Quiet;
	}

	UWidget* Entry(UWidgetTree* Tree, const SlonkProse::FEntry& E, const TArray<FString>& Names, bool bLast, const FLinearColor& Quiet)
	{
		const FLinearColor Color = MarkColor(E.Mark, Quiet);
		UHorizontalBox* Row = Tree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		USizeBox* WhenBox = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass()); WhenBox->SetWidthOverride(88.f);
		UTextBlock* When = MakeText(Tree, E.When, 17.f, Peach, false, true); When->SetJustification(ETextJustify::Right);
		WhenBox->AddChild(When);
		if (UHorizontalBoxSlot* S = Row->AddChildToHorizontalBox(WhenBox)) { S->SetVerticalAlignment(VAlign_Top); }
		// The rail: a line the height of the entry, and the entry's mark on it.
		UOverlay* Rail = Tree->ConstructWidget<UOverlay>(UOverlay::StaticClass());
		if (!bLast)
		{
			USizeBox* Line = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass()); Line->SetWidthOverride(2.f);
			Line->AddChild(MakeBlock(Tree, Rule, FVector4(0.f, 0.f, 0.f, 0.f)));
			if (UOverlaySlot* S = Rail->AddChildToOverlay(Line)) { S->SetHorizontalAlignment(HAlign_Center); S->SetVerticalAlignment(VAlign_Fill); S->SetPadding(FMargin(0.f, 14.f, 0.f, 0.f)); }
		}
		USizeBox* Dot = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass()); Dot->SetWidthOverride(14.f); Dot->SetHeightOverride(14.f);
		Dot->AddChild(MakeBlock(Tree, Color, AllRound(7.f)));
		if (UOverlaySlot* S = Rail->AddChildToOverlay(Dot)) { S->SetHorizontalAlignment(HAlign_Center); S->SetVerticalAlignment(VAlign_Top); S->SetPadding(FMargin(0.f, 8.f, 0.f, 0.f)); }
		if (UHorizontalBoxSlot* S = Row->AddChildToHorizontalBox(Rail)) { S->SetVerticalAlignment(VAlign_Fill); S->SetPadding(FMargin(20.f, 0.f, 20.f, 0.f)); }
		UVerticalBox* Text = Tree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		if (!E.Head.IsEmpty())
		{
			UHorizontalBox* Top = Tree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
			UTextBlock* Head = MakeText(Tree, E.Head, 16.f, Ink, true, false); Head->SetAutoWrapText(true);
			if (UHorizontalBoxSlot* S = Top->AddChildToHorizontalBox(Head)) { S->SetSize(FSlateChildSize(E.Tag.IsEmpty() ? ESlateSizeRule::Fill : ESlateSizeRule::Automatic)); S->SetVerticalAlignment(VAlign_Center); }
			if (!E.Tag.IsEmpty()) { if (UHorizontalBoxSlot* S = Top->AddChildToHorizontalBox(Tag(Tree, E.Tag, Color))) { S->SetPadding(FMargin(12.f, 0.f, 0.f, 0.f)); S->SetVerticalAlignment(VAlign_Center); } }
			if (UVerticalBoxSlot* S = Text->AddChildToVerticalBox(Top)) { S->SetPadding(FMargin(0.f, 2.f, 0.f, 2.f)); }
		}
		if (!E.Body.IsEmpty()) { if (UVerticalBoxSlot* S = Text->AddChildToVerticalBox(Prose(Tree, SlonkProse::Marked(E.Body, Names)))) { S->SetPadding(FMargin(0.f, E.Head.IsEmpty() ? 3.f : 0.f, 0.f, 0.f)); } }
		if (UHorizontalBoxSlot* S = Row->AddChildToHorizontalBox(Text)) { S->SetSize(FSlateChildSize(ESlateSizeRule::Fill)); S->SetPadding(FMargin(0.f, 0.f, 0.f, 18.f)); }
		return Row;
	}

	UWidget* Pips(UWidgetTree* Tree, int32 Left, int32 Of, const FLinearColor& Color)
	{
		UHorizontalBox* Row = Tree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		const int32 N = FMath::Clamp(Of, 1, 24);
		for (int32 i = 0; i < N; ++i)
		{
			USizeBox* B = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass()); B->SetHeightOverride(14.f);
			const FVector4 Radii(i == 0 ? 7.f : 0.f, i == N - 1 ? 7.f : 0.f, i == N - 1 ? 7.f : 0.f, i == 0 ? 7.f : 0.f);
			B->AddChild(MakeBlock(Tree, i < Left ? Color : Hex(0x2E2B3B), Radii));
			if (UHorizontalBoxSlot* S = Row->AddChildToHorizontalBox(B)) { S->SetSize(FSlateChildSize(ESlateSizeRule::Fill)); S->SetVerticalAlignment(VAlign_Center); S->SetPadding(FMargin(0.f, 0.f, i == N - 1 ? 0.f : N > 12 ? 3.f : 5.f, 0.f)); }
		}
		return Row;
	}

	UProgressBar* Bar(UWidgetTree* Tree, float Full, const FLinearColor& Color)
	{
		UProgressBar* B = Tree->ConstructWidget<UProgressBar>(UProgressBar::StaticClass());
		FProgressBarStyle Style = B->GetWidgetStyle();
		Style.BackgroundImage = Block(Hex(0x2E2B3B)); Style.FillImage = Block(FLinearColor::White); Style.MarqueeImage = Block(FLinearColor::White);
		Style.EnableFillAnimation = false;
		B->SetWidgetStyle(Style);
		B->SetBorderPadding(FVector2D::ZeroVector);
		B->SetFillColorAndOpacity(Color);
		B->SetPercent(Full);
		return B;
	}

	UWidget* Lamps(UWidgetTree* Tree, const TArray<int32>& State, float Size)
	{
		UHorizontalBox* Row = Tree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		for (int32 i = 0; i < State.Num(); ++i)
		{
			UOverlay* O = Tree->ConstructWidget<UOverlay>(UOverlay::StaticClass());
			auto Disc = [&](float D, const FLinearColor& C) { USizeBox* B = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass()); B->SetWidthOverride(D); B->SetHeightOverride(D); B->AddChild(MakeBlock(Tree, C, AllRound(D * 0.5f))); if (UOverlaySlot* S = O->AddChildToOverlay(B)) { S->SetHorizontalAlignment(HAlign_Center); S->SetVerticalAlignment(VAlign_Center); } };
			const bool bWhite = State[i] == 1;
			Disc(Size * 1.5f, bWhite ? Hex(0xC8DCFF, 0.22f) : FLinearColor::Transparent);
			Disc(Size, bWhite ? FLinearColor::White : Hex(0x57536B));
			if (!bWhite) { Disc(Size - 5.f, State[i] == 0 ? Hex(0x0C0B11) : Panel); }
			if (UHorizontalBoxSlot* S = Row->AddChildToHorizontalBox(O)) { S->SetVerticalAlignment(VAlign_Center); }
		}
		return Row;
	}
}
