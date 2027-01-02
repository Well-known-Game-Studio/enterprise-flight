// Slonk - LCARS panel base and popup.

#include "LcarsPanel.h"
#include "LcarsWidgets.h"
#include "SlonkUIRoot.h"
#include "StarshipPawn.h"
#include "PersonPawn.h"
#include "StarshipHUD.h"
#include "StarshipPlayerController.h"
#include "CrewSpeech.h"
#include "LcarsProse.h"
#include "Orders.h"
#include "ShipSystemsComponent.h"
#include "SlonkSettings.h"
#include "CrewRoster.h"
#include "Misc/App.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ScaleBox.h"
#include "Components/ScaleBoxSlot.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/SizeBoxSlot.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Border.h"
#include "Components/BorderSlot.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/TextBlock.h"
#include "Components/TextWidgetTypes.h"
#include "Components/ProgressBar.h"
#include "Components/Spacer.h"
#include "Input/UIActionBindingHandle.h"
#include "CommonInputModeTypes.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/IConsoleManager.h"

static TAutoConsoleVariable<int32> CVarCrowd(TEXT("slonk.UI.Crowd"), 0, TEXT("Dev: so many more buttons in every panel's column, rows in its lists and choices under a mission than there are, to see what a panel does with more than it has room for (nothing is saved). Read when a panel is opened"));

/** The tab's marker beside the content, and the blocks at the ends of a column that is scrolled. */
static constexpr float MarkerW = 12.f, MoreH = 37.f, LeastFiller = 12.f;

ULcarsPanel::ULcarsPanel()
{
	SetIsFocusable(true);
	bAutoActivate = true;
}

int32 ULcarsPanel::Crowd() { return FMath::Clamp(CVarCrowd.GetValueOnGameThread(), 0, 400); }

bool ULcarsPanel::Initialize()
{
	const bool bFirst = Super::Initialize();
	if (bFirst && WidgetTree && !WidgetTree->RootWidget && !HasAnyFlags(RF_ClassDefaultObject))
	{
		BuildFrame();
		BuildContent();
		if (HasClose())
		{
			for (int32 i = 0, N = Crowd(); i < N; ++i) { AddSidebarButton(FString::Printf(TEXT("Spare %d"), i + 1), Lcars::Lilac, []() {}); }
			AddSidebarButton(CloseLabel(), Lcars::Orange, [this]() { Close(); });
		}
	}
	return bFirst;
}

TOptional<FUIInputConfig> ULcarsPanel::GetDesiredInputConfig() const
{
	// A menu: the cursor is free, the ship's controls stop until the panel closes.
	return FUIInputConfig(ECommonInputMode::Menu, EMouseCaptureMode::NoCapture, false);
}

UWidget* ULcarsPanel::NativeGetDesiredFocusTarget() const
{
	return const_cast<ULcarsPanel*>(this);
}

void ULcarsPanel::NativeOnActivated()
{
	Super::NativeOnActivated();
	if (GetOwningPlayer()) { SetFocus(); }
	PlayOpening();
}

void ULcarsPanel::NativeOnDeactivated()
{
	// (The panel is kept, and shown again: what the keys were on is not to be pressed by the first Enter then.)
	LetGo();
	Super::NativeOnDeactivated();
}

bool ULcarsPanel::IsCloseKey(const FKey& Key) const
{
	return Key == EKeys::Escape || Key == EKeys::Gamepad_FaceButton_Right || Key == EKeys::Gamepad_Special_Left;
}

namespace LcarsKeys
{
	/** The left stick is the pad: no panel has another use for it. */
	static FKey AsPad(const FKey& Key)
	{
		return Key == EKeys::Gamepad_LeftStick_Up ? EKeys::Gamepad_DPad_Up : Key == EKeys::Gamepad_LeftStick_Down ? EKeys::Gamepad_DPad_Down
			: Key == EKeys::Gamepad_LeftStick_Left ? EKeys::Gamepad_DPad_Left : Key == EKeys::Gamepad_LeftStick_Right ? EKeys::Gamepad_DPad_Right : Key;
	}
	static FVector2f Way(const FKey& Key)
	{
		if (Key == EKeys::Up || Key == EKeys::Gamepad_DPad_Up) { return FVector2f(0.f, -1.f); }
		if (Key == EKeys::Down || Key == EKeys::Gamepad_DPad_Down) { return FVector2f(0.f, 1.f); }
		if (Key == EKeys::Left || Key == EKeys::Gamepad_DPad_Left) { return FVector2f(-1.f, 0.f); }
		if (Key == EKeys::Right || Key == EKeys::Gamepad_DPad_Right) { return FVector2f(1.f, 0.f); }
		return FVector2f::ZeroVector;
	}
	static bool Presses(const FKey& Key) { return Key == EKeys::Enter || Key == EKeys::SpaceBar || Key == EKeys::Gamepad_FaceButton_Bottom; }
	static bool Reads(const FKey& Key) { return Key == EKeys::PageUp || Key == EKeys::PageDown || Key == EKeys::Gamepad_RightStick_Up || Key == EKeys::Gamepad_RightStick_Down; }
	static bool IsOut(const UWidget* W)
	{
		for (; W; W = W->GetParent()) { const ESlateVisibility V = W->GetVisibility(); if (V == ESlateVisibility::Collapsed || V == ESlateVisibility::Hidden) { return false; } }
		return true;
	}
	static bool IsIn(const UWidget* W, const UPanelWidget* Box)
	{
		for (const UPanelWidget* P = W ? W->GetParent() : nullptr; P; P = P->GetParent()) { if (P == Box) { return true; } }
		return false;
	}
}

bool ULcarsPanel::OnKey(const FKey& Key, bool bShift)
{
	// From tab to tab, round.
	const bool bNext = (Key == EKeys::Tab && !bShift) || Key == EKeys::Gamepad_RightShoulder, bBack = (Key == EKeys::Tab && bShift) || Key == EKeys::Gamepad_LeftShoulder;
	if (LcarsKeys::Reads(Key) && !bNext && !bBack)
	{
		// On through whatever there is to read that is longer than its place.
		const float By = Key == EKeys::PageUp ? -0.85f : Key == EKeys::PageDown ? 0.85f : Key == EKeys::Gamepad_RightStick_Up ? -0.25f : 0.25f;
		Reads.RemoveAll([](const TWeakObjectPtr<UScrollBox>& S) { return !S.IsValid(); });   // (a page filled afresh has others)
		for (const TWeakObjectPtr<UScrollBox>& Each : Reads) { UScrollBox* S = Each.Get(); if (S->GetScrollOffsetOfEnd() > 1.f && LcarsKeys::IsOut(S)) { S->SetScrollOffset(FMath::Clamp(S->GetScrollOffset() + By * (float)S->GetCachedGeometry().GetLocalSize().Y, 0.f, S->GetScrollOffsetOfEnd())); } }
		return true;
	}
	if (!bNext && !bBack) { return false; }
	TArray<int32> Tabs; for (int32 i = 0; i < Side.Num(); ++i) { if (Side[i].bTab) { Tabs.Add(i); } }
	if (Tabs.Num() < 2) { return false; }
	const int32 To = ((TabOn < 0 ? (bNext ? -1 : 0) : TabOn) + (bNext ? 1 : -1) + Tabs.Num()) % Tabs.Num();
	// (What was held was on the page that goes; held by a tab, the keys go along with it.)
	bool bOnTab = false; for (const int32 T : Tabs) { bOnTab = bOnTab || Side[T].Button == Held.Button.Get(); }
	LetGo();
	Side[Tabs[To]].Button->OnClicked.Broadcast();
	if (bOnTab) { Hold(Side[Tabs[To]].Button); }
	return true;
}

FReply ULcarsPanel::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	if (InKeyEvent.IsAltDown()) { return Super::NativeOnKeyDown(InGeometry, InKeyEvent); }   // (Alt and Enter is the window's)
	return PressKey(InKeyEvent.GetKey(), InKeyEvent.IsShiftDown(), InKeyEvent.IsRepeat()) ? FReply::Handled() : Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}

FReply ULcarsPanel::NativeOnPreviewMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	LetGo();   // (the hand is on the mouse)
	return Super::NativeOnPreviewMouseButtonDown(InGeometry, InMouseEvent);
}

// ---------------------------------------------------------------------------------------------------------------------
// The keys

bool ULcarsPanel::PressKey(const FKey& InKey, bool bShift, bool bRepeat)
{
	const FKey Key = LcarsKeys::AsPad(InKey);
	const FVector2f Way = LcarsKeys::Way(Key);
	if (bRepeat && Way.IsZero() && !LcarsKeys::Reads(Key)) { return true; }
	if (IsHolding())
	{
		if (LcarsKeys::Presses(Key)) { PressHeld(); return true; }
		if (!Way.IsZero()) { if (!HoldNext(Way) && LetsGoPast(Way)) { LetGo(); } return true; }
	}
	if (OnKey(Key, bShift)) { return true; }
	if (!Way.IsZero()) { return HoldNext(Way); }
	if (IsCloseKey(Key)) { Close(); return true; }
	return false;
}

void ULcarsPanel::Hold(UButton* Button)
{
	ULcarsButton* B = Cast<ULcarsButton>(Button);
	if (B && B == Held.Button.Get()) { return; }
	LetGo();
	if (!B) { return; }
	Held.Button = B; B->SetHeld(true);
	for (const ULcarsButtonBinding* Each : Bindings) { if (Each && Each->Button.Get() == B) { Held.Name = Each->Label; } }
	for (UPanelWidget* P = B->GetParent(); P; P = P->GetParent()) { if (UScrollBox* S = Cast<UScrollBox>(P)) { S->ScrollWidgetIntoView(B, Lcars::GetMotion() != ELcarsMotion::Off, EDescendantScrollDestination::IntoView, 24.f); break; } }
}

void ULcarsPanel::HoldRow(ULcarsList* In, int32 Row)
{
	LetGo();
	if (!In || !In->Num || Row < 0 || Row >= In->Num()) { return; }
	Held.List = In; Held.Row = Row; In->HeldRow = Row; In->Show(Row);
}

void ULcarsPanel::LetGo()
{
	if (ULcarsButton* B = Held.Button.Get()) { B->SetHeld(false); }
	if (Held.List) { Held.List->HeldRow = INDEX_NONE; }
	Held = FHeld();
}

FString ULcarsPanel::HeldName() const
{
	if (Held.List && Held.List->Row && Held.List->Num && Held.Row < Held.List->Num()) { return Held.List->Row(Held.Row).Title; }
	return Held.Button.IsValid() ? Held.Name : FString();
}

void ULcarsPanel::PressHeld()
{
	if (Held.List) { if (Held.List->OnClick && Held.List->Num && Held.Row < Held.List->Num()) { const TFunction<void(int32)> Do = Held.List->OnClick; Do(Held.Row); } return; }
	if (ULcarsButton* B = Held.Button.Get(); B && B->GetIsEnabled()) { B->OnClicked.Broadcast(); }
}

bool ULcarsPanel::IsPressing() const
{
	for (const ULcarsButtonBinding* B : Bindings) { if (const UButton* Button = B ? B->Button.Get() : nullptr) { if (Button->IsPressed()) { return true; } } }
	for (const ULcarsList* L : Lists) { if (L && L->IsPressing()) { return true; } }
	return false;
}

bool ULcarsPanel::WhereIs(const UWidget* Widget, FSlateRect& Out, TMap<const SWidget*, FGeometry>& Known) const
{
	const TSharedPtr<SWidget> Top = GetCachedWidget(), Is = Widget ? Widget->GetCachedWidget() : nullptr;
	if (!Top || !Is) { return false; }
	if (Known.Num() == 0) { Known.Add(Top.Get(), Top->GetCachedGeometry()); }
	// Up to the nearest whose place is known, and down again.
	TArray<TSharedPtr<SWidget>> Path;
	for (TSharedPtr<SWidget> W = Is; W && !Known.Contains(W.Get()); W = W->GetParentWidget()) { Path.Add(W); }
	for (int32 i = Path.Num() - 1; i >= 0; --i)
	{
		const TSharedPtr<SWidget> Parent = Path[i]->GetParentWidget();
		const FGeometry* Of = Parent ? Known.Find(Parent.Get()) : nullptr;
		if (!Of) { return false; }
		FArrangedChildren Children(EVisibility::Visible);
		const FGeometry At = *Of;
		Parent->ArrangeChildren(At, Children);
		for (int32 k = 0; k < Children.Num(); ++k) { Known.Add(&Children[k].Widget.Get(), Children[k].Geometry); }
		if (!Known.Contains(Path[i].Get())) { return false; }
	}
	Out = Known[Is.Get()].GetLayoutBoundingRect();
	return true;
}

TArray<UPanelWidget*> ULcarsPanel::HoldFirstIn(const FVector2f& Way) const
{
	if (Way.X < 0.f) { return { Sidebar.Get(), Content.Get() }; }
	return { Content.Get(), Sidebar.Get() };
}

bool ULcarsPanel::HoldNext(const FVector2f& Way)
{
	TArray<ULcarsButton*> Can;
	for (const ULcarsButtonBinding* B : Bindings)
	{
		ULcarsButton* Button = B ? Cast<ULcarsButton>(B->Button.Get()) : nullptr;
		if (Button && Button != Held.Button.Get() && Button != More[0].Button && Button != More[1].Button && Button->GetIsEnabled() && LcarsKeys::IsOut(Button)) { Can.Add(Button); }
	}
	TArray<ULcarsList*> Rows;
	for (ULcarsList* L : Lists) { if (L && L->Num && L->Num() > 0 && HoldsRowsOf(L) && LcarsKeys::IsOut(L)) { Rows.Add(L); } }
	if (!IsHolding())
	{
		// The first there is: the tab that is shown, in the column; else the first button, and a list when there is none.
		for (const UPanelWidget* Box : HoldFirstIn(Way))
		{
			if (!Box) { continue; }
			if (Box == Sidebar && Side.IsValidIndex(TabOn) && Side[TabOn].bTab) { Hold(Side[TabOn].Button); return true; }
			for (ULcarsButton* B : Can) { if (LcarsKeys::IsIn(B, Box)) { Hold(B); return true; } }
			for (ULcarsList* L : Rows) { if (LcarsKeys::IsIn(L, Box)) { HoldRow(L, FMath::Clamp(L->FirstMade(), 0, L->Num() - 1)); return true; } }
		}
		return false;
	}
	// In a list, along it; and out of it at its ends and at its sides.
	if (Held.List && Way.Y != 0.f) { const int32 To = Held.Row + (Way.Y > 0.f ? 1 : -1); if (To >= 0 && To < Held.List->Num()) { HoldRow(Held.List, To); return true; } }
	TMap<const SWidget*, FGeometry> Known;
	FSlateRect From;
	const UWidget* Now = Held.List ? Held.List->RowWidget(Held.Row) : Held.Button.Get();
	if (!Now || !WhereIs(Now, From, Known)) { return false; }
	float Best = TNumericLimits<float>::Max(); ULcarsButton* To = nullptr; ULcarsList* ToList = nullptr; int32 ToRow = INDEX_NONE;
	auto Weigh = [&](const FSlateRect& R)
	{
		if (R.GetSize().X < 1.f || R.GetSize().Y < 1.f) { return false; }
		const FVector2f A(From.GetCenter()), B(R.GetCenter());
		const bool bAcross = Way.X != 0.f;
		// It lies that way when its middle does, and it does not only overlap what is held.
		const float On = bAcross ? (B.X - A.X) * Way.X : (B.Y - A.Y) * Way.Y;
		const float Gap = bAcross ? (Way.X > 0.f ? R.Left - From.Right : From.Left - R.Right) : (Way.Y > 0.f ? R.Top - From.Bottom : From.Top - R.Bottom);
		if (On < 2.f || Gap < -0.5f * FMath::Min(bAcross ? From.GetSize().X : From.GetSize().Y, bAcross ? R.GetSize().X : R.GetSize().Y)) { return false; }
		const float Aside = bAcross ? FMath::Max3(R.Top - From.Bottom, From.Top - R.Bottom, 0.f) : FMath::Max3(R.Left - From.Right, From.Left - R.Right, 0.f);
		const float Off = bAcross ? FMath::Abs(B.Y - A.Y) : FMath::Abs(B.X - A.X);
		const float Cost = FMath::Max(Gap, 0.f) + 3.f * Aside + 0.15f * Off;
		if (Cost >= Best) { return false; }
		Best = Cost; return true;
	};
	for (ULcarsButton* B : Can) { FSlateRect R; if (WhereIs(B, R, Known) && Weigh(R)) { To = B; } }
	for (ULcarsList* L : Rows)
	{
		if (L == Held.List) { continue; }
		for (int32 i = L->FirstMade(); i < FMath::Min(L->FirstMade() + L->Made(), L->Num()); ++i)
		{
			FSlateRect R; const UWidget* W = L->InSight(i) ? L->RowWidget(i) : nullptr;
			if (W && WhereIs(W, R, Known) && Weigh(R)) { To = nullptr; ToList = L; ToRow = i; }
		}
	}
	if (ToList) { HoldRow(ToList, ToRow); return true; }
	if (To) { Hold(To); return true; }
	return false;
}

void ULcarsPanel::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	// (By the app's step, not the window's: the panels then move at their proper speed in a film taken at a fixed one.)
	MoveOn(FMath::Min((float)FApp::GetDeltaTime(), 0.1f), MyGeometry.Scale);
}

void ULcarsPanel::MoveOn(float Dt, float Scale)
{
	if (IsActivated()) { Refresh(); }
	Tend(Dt);
	// A widget ticks from its own paint, when the frame has been measured already. What has been made, filled or sized here
	// is measured now, or it would be drawn this once with the sizes of the frame before: rows a row out of their places, a
	// page heaped up at its top.
	if (const TSharedPtr<SWidget> Its = Frame ? Frame->GetCachedWidget() : nullptr)
	{
		const FGeometry& G = Its->GetTickSpaceGeometry();
		const float Now = G.GetLocalSize().Y > 1.0 ? G.Scale : Scale;
		Its->MarkPrepassAsDirty(); Its->SlatePrepass(Now);
		if (WrapNew()) { Its->MarkPrepassAsDirty(); Its->SlatePrepass(Now); }
	}
}

bool ULcarsPanel::WrapNew()
{
	auto Painted = [](const UTextLayoutWidget& T) { const TSharedPtr<SWidget> Is = T.GetCachedWidget(); return Is && Is->GetCachedGeometry().GetLocalSize().X >= 1.f; };
	Told.RemoveAll([&](const TWeakObjectPtr<UTextLayoutWidget>& T) { if (T.IsValid() && !Painted(*T)) { return false; } if (T.IsValid()) { T->SetWrapTextAt(0.f); } return true; });
	// (Before the panel has been painted once nothing in it has a place yet: the first frame of all is let in, not laid out.)
	if (!bPutIn || !WidgetTree || !GetCachedWidget() || GetCachedWidget()->GetCachedGeometry().GetLocalSize().X < 1.f) { return false; }
	bPutIn = false;
	bool bAny = false; TMap<const SWidget*, FGeometry> Known; FSlateRect At;
	WidgetTree->ForEachWidget([&](UWidget* W)
	{
		UTextLayoutWidget* T = Cast<UTextLayoutWidget>(W);
		if (!T || !T->GetAutoWrapText() || T->GetWrapTextAt() > 0.f || !T->GetCachedWidget() || Painted(*T) || !WhereIs(T, At, Known)) { return; }
		// (How wide a thing is does not hang on how high the things over it are, so it is right already.)
		const float Wide = (float)Known[T->GetCachedWidget().Get()].GetLocalSize().X;
		if (Wide >= 1.f) { T->SetWrapTextAt(Wide); Told.Add(T); bAny = true; }
	});
	return bAny;
}

void ULcarsPanel::Tend(float Dt)
{
	auto Put = [](UTextBlock* T, const FString& S) { if (T && !T->GetText().ToString().Equals(S, ESearchCase::CaseSensitive)) { T->SetText(FText::FromString(S)); return true; } return false; };
	for (FLiveText& L : Live)
	{
		if (!L.Text || !L.Fn) { continue; }
		const FString Now = L.Fn();
		if (Now != L.Last) { L.Last = Now; L.Text->SetText(FText::FromString(Now)); }
	}
	for (FLiveBar& B : LiveBars)
	{
		FLinearColor C = B.Color.A > 0.f ? B.Color : Lcars::Sky;
		const float To = FMath::Clamp(B.Fn ? B.Fn(C) : 0.f, 0.f, 1.f), T = Lcars::Lasts(0.45f);
		if (B.Now != To) { B.Now = T <= 0.f || FMath::Abs(To - B.Now) < 0.002f ? To : FMath::FInterpTo(B.Now, To, Dt, 3.f / T); B.Bar->SetPercent(B.Now); }
		if (!C.Equals(B.Color)) { B.Color = C; B.Bar->SetFillColorAndOpacity(C); if (B.Cap) { B.Cap->SetBrushColor(C); } }
	}
	Put(StatusLabel, StatusText().ToUpper());
	const double Now = FApp::GetCurrentTime();
	while (Notices.Num() > 0 && Notices[0].Until >= 0.0 && Now >= Notices[0].Until) { Notices.RemoveAt(0); }
	const bool bNotice = Notices.Num() > 0;
	if (bNotice && Notices[0].Until < 0.0) { Notices[0].Until = Now + Notices[0].Seconds; }
	if (HintLabel && (bNotice || HintLabel->GetColorAndOpacity().GetSpecifiedColor() != Lcars::Dim)) { HintLabel->SetColorAndOpacity(FSlateColor(bNotice ? Notices[0].Color : Lcars::Dim)); }
	Put(HintLabel, bNotice ? Notices[0].Text : HintText());

	// What the keys are on, when what it stood in has been filled afresh: the one of the same name.
	if (Held.List && (!Held.List->Num || Held.List->Num() == 0)) { LetGo(); }
	else if (Held.List) { Held.Row = FMath::Min(Held.Row, Held.List->Num() - 1); Held.List->HeldRow = Held.Row; }
	else if (!Held.Name.IsEmpty() && (!Held.Button.IsValid() || !Held.Button->GetIsEnabled() || !LcarsKeys::IsOut(Held.Button.Get())))
	{
		const FString Name = Held.Name; ULcarsButton* Again = nullptr;
		for (const ULcarsButtonBinding* B : Bindings) { ULcarsButton* L = B && B->Label == Name ? Cast<ULcarsButton>(B->Button.Get()) : nullptr; if (L && L->GetIsEnabled() && LcarsKeys::IsOut(L)) { Again = L; break; } }
		LetGo(); Hold(Again);
	}

	for (ULcarsButtonBinding* B : Bindings) { if (ULcarsButton* L = B ? Cast<ULcarsButton>(B->Button.Get()) : nullptr) { L->Advance(Dt); } }
	for (ULcarsList* L : Lists) { if (L) { L->Advance(Dt); } }

	// The column: labels set to their room, the shown tab's marker out, and the count of what is out of sight.
	const Lcars::FMetrics& M = Lcars::MetricsFor((float)PanelSize().Y);
	const float View = SidebarHeight - (bCrowded ? 2.f * (MoreH + Lcars::Gap) : 0.f), At = SideScroll ? SideScroll->GetScrollOffset() : 0.f;
	int32 Out[2] = { 0, 0 }, Tab = 0;
	float Y = 0.f;
	for (FSideItem& S : Side)
	{
		const FString Is = S.Label->GetText().ToString() + TEXT("|") + (S.Count ? S.Count->GetText().ToString() : FString());
		if (S.Fitted != Is)
		{
			S.Fitted = Is;
			const float Size = M.LabelSize + (S.bTab ? 1.5f : 0.f) - (S.Height < 42.f ? 1.5f : 0.f);
			const float CountW = S.Count && !S.Count->GetText().IsEmpty() ? 11.f * S.Count->GetText().ToString().Len() + 8.f : 0.f;
			Lcars::FitLabel(S.Label, M.SidebarW - 28.f - CountW, Size);
		}
		const bool bOn = S.bTab && Tab == TabOn;
		if (S.bTab) { ++Tab; }
		const float Want = bOn ? MarkerW : 0.f, T = Lcars::Lasts(0.2f);
		if (S.Mark && S.MarkW != Want)
		{
			S.MarkW = T <= 0.f ? Want : FMath::FInterpConstantTo(S.MarkW, Want, Dt, MarkerW / T);
			S.Mark->SetWidthOverride(S.MarkW);
			S.Mark->SetVisibility(S.MarkW > 0.f ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
		}
		if (bCrowded) { const float Mid = Y + S.Height * 0.5f; if (Mid < At) { ++Out[0]; } else if (Mid > At + View) { ++Out[1]; } }
		Y += S.Height + Lcars::Gap;
	}
	for (int32 e = 0; e < 2; ++e)
	{
		FMore& E = More[e];
		if (!E.Box) { continue; }
		E.Count = Out[e];
		if (!bCrowded) { continue; }
		Put(E.Label, Out[e] == 0 ? FString() : FString::Printf(TEXT("%d MORE %s"), Out[e], e == 0 ? TEXT("ABOVE") : TEXT("BELOW")));
		E.Button->SetBase(Out[e] == 0 ? Lcars::Darker(Lcars::Lilac, 0.75f) : Lcars::Peach);
	}
}

TArray<TWeakObjectPtr<UGameInstanceSubsystem>> ULcarsPanel::StandIns;
TWeakObjectPtr<AStarshipPawn> ULcarsPanel::StandInShip;

UGameInstanceSubsystem* ULcarsPanel::SystemOf(UClass* Class) const
{
	for (const TWeakObjectPtr<UGameInstanceSubsystem>& S : StandIns) { if (S.IsValid() && S->IsA(Class)) { return S.Get(); } }
	const UWorld* W = GetWorld(); UGameInstance* G = W ? W->GetGameInstance() : nullptr;
	return G ? G->GetSubsystemBase(Class) : nullptr;
}

UGameInstanceSubsystem* ULcarsPanel::SystemFor(const AStarshipPawn& Us, UClass* Class)
{
	for (const TWeakObjectPtr<UGameInstanceSubsystem>& S : StandIns) { if (S.IsValid() && S->IsA(Class)) { return S.Get(); } }
	const UGameInstance* GI = Us.GetGameInstance(); return GI ? GI->GetSubsystemBase(Class) : nullptr;
}

AStarshipPawn* ULcarsPanel::GetShip() const
{
	APawn* P = GetOwningPlayerPawn();
	if (AStarshipPawn* S = Cast<AStarshipPawn>(P)) { return S; }
	// On foot the boards still answer for the ship we came from.
	if (const APersonPawn* Person = Cast<APersonPawn>(P)) { return Person->Craft.Get(); }
	return StandInShip.Get();
}
AStarshipHUD* ULcarsPanel::GetHUD() const { APlayerController* PC = GetOwningPlayer(); return PC ? Cast<AStarshipHUD>(PC->GetHUD()) : nullptr; }
USlonkUIRoot* ULcarsPanel::GetUIRoot() const { AStarshipPlayerController* PC = Cast<AStarshipPlayerController>(GetOwningPlayer()); return PC ? PC->GetUIRoot() : nullptr; }

void ULcarsPanel::Notice(const FString& Text, const FLinearColor& Color, float Seconds)
{
	const double Now = FApp::GetCurrentTime();
	if (Now - NoticeAt > 0.25) { Notices.Reset(); }
	NoticeAt = Now;
	// Each as long as it takes to read, and as long as was asked if there is nothing else to come. (A long list is on the
	// flight display too, and in the log: the line gives the first of it, and then the keys again.)
	const auto Reading = [](const FString& Piece) { return 1.5f + Piece.Len() / 22.f; };
	if (Notices.Num() > 0)
	{
		FNotice& Before = Notices.Last(); const float Enough = FMath::Min(Before.Seconds, Reading(Before.Text));
		if (Before.Until >= 0.0) { Before.Until = FMath::Min(Before.Until, Now + Enough); }
		Before.Seconds = Enough;
	}
	const TArray<FString> Pieces = Lcars::Fitting(Text, Lcars::Font(Lcars::NoteType), HintRoom);
	for (int32 i = 0; i < Pieces.Num() && Notices.Num() < 10; ++i)
	{
		const bool bLast = i == Pieces.Num() - 1;
		Notices.Add({ Pieces[i] + (bLast ? TEXT("") : TEXT(" ...")), Color, bLast && i == 0 ? Seconds : Reading(Pieces[i]) });
	}
}

FString ULcarsPanel::HintNow() const { return HintLabel ? HintLabel->GetText().ToString() : FString(); }

void ULcarsPanel::Say(const FString& Text, bool bGood, float Seconds) const
{
	if (AStarshipPawn* S = GetShip()) { S->ScreenMessage(Text, bGood ? FColor::Cyan : FColor::Orange, Seconds); }
}

static UCrewSpeech* VoicesOf(const AStarshipPawn* Us) { const UGameInstance* GI = Us ? Us->GetGameInstance() : nullptr; return GI ? GI->GetSubsystem<UCrewSpeech>() : nullptr; }

bool ULcarsPanel::bStandInTold = false;

bool ULcarsPanel::IsTelling() const { const UCrewSpeech* V = VoicesOf(GetShip()); return V && V->IsReciting(); }

bool ULcarsPanel::CanTell(const AStarshipPawn* Us) { const UCrewSpeech* V = VoicesOf(Us); return V && V->CanRecite() && Us->Systems && !Us->IsShuttle() && Us->Systems->SpeakerAt(EStation::Operations); }

bool ULcarsPanel::IsByVoice() const { const AStarshipPawn* Us = GetShip(); const USlonkSettingsSubsystem* Set = Us ? SystemFor<USlonkSettingsSubsystem>(*Us) : nullptr; return Set && Set->GetVoice() != EVoiceOrders::Off; }

bool ULcarsPanel::Tell(const TArray<FString>& Said)
{
	ReadOut.Reset(); if (Said.Num() == 0) { if (UCrewSpeech* V = VoicesOf(GetShip())) { V->Forget(); } return false; }   // (whoever it was that read, and whether or not anybody could now)
	for (const FString& S : Said) { ReadOut.Append(FCrewRecital::Pieces(SlonkProse::Plain(S))); }
	const AStarshipPawn* Us = GetShip(); if (!CanTell(Us)) { return bStandInTold; }
	// (Where the microphone is always open nothing is heard while one of the crew speaks: it is between two pieces that the captain can be.)
	const USlonkSettingsSubsystem* Set = Us->GetGameInstance()->GetSubsystem<USlonkSettingsSubsystem>();
	return VoicesOf(Us)->Recite(*Us->Systems->SpeakerAt(EStation::Operations), ReadOut, Set && Set->GetVoice() == EVoiceOrders::Always ? 1.2f : 0.3f,
		[Who = TWeakObjectPtr<const AStarshipPawn>(Us)]() { return Who.IsValid() && Who->Systems ? Who->Systems->SpeakerAt(EStation::Operations) : nullptr; });
}

FString ULcarsPanel::StatusText() const
{
	const UWorld* W = GetWorld();
	const UCrewRosterSubsystem* R = System<UCrewRosterSubsystem>();
	return R ? FString::Printf(TEXT("Stardate %s"), *R->StardateText()) : FString();
}

void ULcarsPanel::SetTitle(const FString& Title)
{
	if (TitleText) { TitleText->SetText(FText::FromString(Title.ToUpper())); }
}

void ULcarsPanel::Bind(UButton* Button, TFunction<void()> OnClick, const FString& Label)
{
	if (!Button) { return; }
	ULcarsButtonBinding* B = NewObject<ULcarsButtonBinding>(this);
	B->Fn = MoveTemp(OnClick);
	B->Label = Label;
	B->Button = Button;
	Bindings.Add(B);
	Button->OnClicked.AddDynamic(B, &ULcarsButtonBinding::Fire);
}

void ULcarsPanel::Unbind(UButton* Button)
{
	for (int32 i = Bindings.Num() - 1; i >= 0; --i)
	{
		ULcarsButtonBinding* B = Bindings[i];
		if (!B || B->Button.Get() == Button || !B->Button.IsValid())
		{
			if (B && B->Button.IsValid()) { B->Button->OnClicked.RemoveDynamic(B, &ULcarsButtonBinding::Fire); }
			Bindings.RemoveAt(i);
		}
	}
}

void ULcarsPanel::UnbindIn(UPanelWidget* Box)
{
	if (!Box) { return; }
	for (int32 i = Bindings.Num() - 1; i >= 0; --i)
	{
		ULcarsButtonBinding* B = Bindings[i];
		UButton* Button = B ? B->Button.Get() : nullptr;
		bool bIn = !Button;
		for (const UPanelWidget* P = Button ? Button->GetParent() : nullptr; P && !bIn; P = P->GetParent()) { bIn = P == Box; }
		if (!bIn) { continue; }
		if (Button) { Button->OnClicked.RemoveDynamic(B, &ULcarsButtonBinding::Fire); }
		if (Button && Button == Held.Button.Get()) { Held.Button = nullptr; }   // (its name is kept: see Tend)
		Bindings.RemoveAt(i);
	}
}

bool ULcarsPanel::ClickButton(const FString& Label)
{
	const FString Want = Label.TrimStartAndEnd();
	if (Want.IsEmpty()) { return false; }
	for (const bool bWhole : { true, false })
	{
		for (ULcarsButtonBinding* B : Bindings)
		{
			UButton* Button = B ? B->Button.Get() : nullptr;
			if (!Button || !Button->GetIsEnabled()) { continue; }
			const FString Shown = Lcars::LabelOf(Button);
			if (bWhole ? B->Label.Equals(Want, ESearchCase::IgnoreCase) || Shown.Equals(Want, ESearchCase::IgnoreCase) : B->Label.StartsWith(Want, ESearchCase::IgnoreCase) || Shown.StartsWith(Want, ESearchCase::IgnoreCase))
			{
				Button->OnClicked.Broadcast();
				return true;
			}
		}
		for (ULcarsList* L : Lists) { if (L && L->Click(Want, bWhole)) { return true; } }
	}
	return false;
}

ULcarsList* ULcarsPanel::MakeList()
{
	ULcarsList* L = CreateWidget<ULcarsList>(this, ULcarsList::StaticClass());
	if (L) { Lists.Add(L); }
	return L;
}

// ---------------------------------------------------------------------------------------------------------------------
// The column of buttons

void ULcarsPanel::FitSidebar()
{
	const int32 N = Side.Num();
	if (N == 0 || SidebarHeight <= 0.f || !SideRoom) { return; }
	const Lcars::FMetrics& M = Lcars::MetricsFor((float)PanelSize().Y);
	float Full = -Lcars::Gap, Least = -Lcars::Gap;
	for (const FSideItem& S : Side) { Full += (S.bTab ? M.TabH : M.ButtonH) + Lcars::Gap; Least += (S.bTab ? M.TabMinH : M.ButtonMinH) + Lcars::Gap; }
	// How far between the least and the full height there is room for.
	const float K = Full <= SidebarHeight ? 1.f : Least >= SidebarHeight ? 0.f : (SidebarHeight - Least) / (Full - Least);
	const bool bWas = bCrowded;
	bCrowded = Least > SidebarHeight;
	float Used = -Lcars::Gap;
	for (FSideItem& S : Side)
	{
		const float H = S.bTab ? FMath::Lerp(M.TabMinH, M.TabH, K) : FMath::Lerp(M.ButtonMinH, M.ButtonH, K);
		if (S.Height != H) { S.Height = H; S.Box->SetHeightOverride(H); S.Fitted.Reset(); }
		Used += H + Lcars::Gap;
	}
	const bool bFills = SidebarHeight - Used >= LeastFiller + Lcars::Gap;
	SidebarFiller->SetVisibility(bFills ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	SideRoom->SetMinDesiredHeight(bCrowded ? 0.f : SidebarHeight);
	for (FMore& E : More) { E.Box->SetVisibility(bCrowded ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed); }
	if (bWas && !bCrowded) { SideScroll->SetScrollOffset(0.f); }
}

UButton* ULcarsPanel::AddSide(const FString& Label, const FLinearColor& Color, TFunction<void()> OnClick, bool bTab)
{
	using namespace Lcars;
	if (!Sidebar) { return nullptr; }
	const FMetrics& M = MetricsFor((float)PanelSize().Y);
	FSideItem S; S.bTab = bTab;
	S.Button = WidgetTree->ConstructWidget<ULcarsButton>(ULcarsButton::StaticClass());
	S.Button->Wear(Color, FVector4(0.f, 0.f, 0.f, 0.f));
	UHorizontalBox* Face = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	S.Label = MakeText(WidgetTree, Label, M.LabelSize, Black, true, true);
	S.Button->Label = S.Label;
	if (UHorizontalBoxSlot* Sl = Face->AddChildToHorizontalBox(S.Label)) { Sl->SetSize(FSlateChildSize(ESlateSizeRule::Fill)); Sl->SetVerticalAlignment(VAlign_Bottom); }
	if (bTab)
	{
		S.Count = MakeText(WidgetTree, FString(), M.LabelSize - 2.f, Black, false, true);
		if (UHorizontalBoxSlot* Sl = Face->AddChildToHorizontalBox(S.Count)) { Sl->SetVerticalAlignment(VAlign_Bottom); }
	}
	if (UButtonSlot* Sl = Cast<UButtonSlot>(S.Button->AddChild(Face))) { Sl->SetHorizontalAlignment(HAlign_Fill); Sl->SetVerticalAlignment(VAlign_Bottom); Sl->SetPadding(FMargin(14.f, 0.f, 14.f, bTab ? 5.f : 3.f)); }
	S.Reveal = WidgetTree->ConstructWidget<ULcarsReveal>(ULcarsReveal::StaticClass());
	S.Reveal->bWipe = false; S.Reveal->From = FVector2D(-(M.SidebarW + Gap), 0.f);
	S.Reveal->AddChild(S.Button);
	S.Box = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	S.Box->SetWidthOverride(M.SidebarW);
	S.Box->AddChild(S.Reveal);
	UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	Row->AddChildToHorizontalBox(S.Box);
	if (bTab)
	{
		S.Mark = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		S.Mark->SetWidthOverride(0.f); S.Mark->SetVisibility(ESlateVisibility::Hidden);
		S.Mark->AddChild(MakeBlock(WidgetTree, Color, FVector4(0.f, 6.f, 6.f, 0.f)));
		if (UHorizontalBoxSlot* Sl = Row->AddChildToHorizontalBox(S.Mark)) { Sl->SetPadding(FMargin(Gap, 0.f, 0.f, 0.f)); Sl->SetVerticalAlignment(VAlign_Fill); }
	}
	// The views, the plain block that takes up what room is left, the actions.
	int32 Tabs = 0; for (const FSideItem& Each : Side) { Tabs += Each.bTab ? 1 : 0; }
	Sidebar->InsertChildAt(bTab ? Tabs : Sidebar->GetChildrenCount(), Row);
	if (UVerticalBoxSlot* Sl = Cast<UVerticalBoxSlot>(Row->Slot)) { Sl->SetPadding(FMargin(0.f, 0.f, 0.f, Gap)); Sl->SetSize(FSlateChildSize(ESlateSizeRule::Automatic)); }
	Side.Insert(S, bTab ? Tabs : Side.Num());
	Bind(S.Button, MoveTemp(OnClick), Label);
	++SidebarButtons;
	FitSidebar();
	return S.Button;
}

UButton* ULcarsPanel::AddSidebarButton(const FString& Label, const FLinearColor& Color, TFunction<void()> OnClick)
{
	return AddSide(Label, Color, MoveTemp(OnClick), false);
}

int32 ULcarsPanel::AddTab(const FString& Label, const FLinearColor& Color, TFunction<void()> OnClick)
{
	int32 Tabs = 0; for (const FSideItem& S : Side) { Tabs += S.bTab ? 1 : 0; }
	AddSide(Label, Color, MoveTemp(OnClick), true);
	return Tabs;
}

void ULcarsPanel::SetTab(int32 Tab)
{
	if (TabOn == Tab) { return; }
	TabOn = Tab;
	if (bCrowded && Side.IsValidIndex(Tab)) { SideScroll->ScrollWidgetIntoView(Side[Tab].Box, Lcars::GetMotion() != ELcarsMotion::Off, EDescendantScrollDestination::IntoView, 40.f); }
}

void ULcarsPanel::SetTabCount(int32 Tab, const FString& Count)
{
	if (!Side.IsValidIndex(Tab) || !Side[Tab].Count) { return; }
	const FString Up = Count.ToUpper();
	if (!Side[Tab].Count->GetText().ToString().Equals(Up, ESearchCase::CaseSensitive)) { Side[Tab].Count->SetText(FText::FromString(Up)); }
}

// ---------------------------------------------------------------------------------------------------------------------
// The content

UTextBlock* ULcarsPanel::AddLine(UVerticalBox* Into, const FString& Text, float Size, const FLinearColor& Color, bool bBold, bool bUpper, float PadTop)
{
	UTextBlock* T = Lcars::MakeText(WidgetTree, Text, Size, Color, bBold, bUpper);
	T->SetAutoWrapText(true);
	Put(Into, T, PadTop, 2.f);
	return T;
}

UHorizontalBox* ULcarsPanel::AddRow(UVerticalBox* Into, const FString& Label, const FString& Value, const FLinearColor& ValueColor, float Size, UTextBlock** OutValue)
{
	UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	UTextBlock* L = Lcars::MakeText(WidgetTree, Label, Size - 1.f, Lcars::Dim, false, true);
	UTextBlock* V = Lcars::MakeText(WidgetTree, Value, Size, ValueColor, false, false);
	V->SetAutoWrapText(true);
	USizeBox* Min = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	Min->SetMinDesiredWidth(200.f);
	Min->AddChild(L);
	if (UHorizontalBoxSlot* S = Row->AddChildToHorizontalBox(Min)) { S->SetSize(FSlateChildSize(ESlateSizeRule::Automatic)); S->SetPadding(FMargin(0.f, 0.f, 16.f, 0.f)); }
	if (UHorizontalBoxSlot* S = Row->AddChildToHorizontalBox(V)) { S->SetSize(FSlateChildSize(ESlateSizeRule::Fill)); }
	Put(Into, Row, 2.f, 3.f);
	if (OutValue) { *OutValue = V; }
	return Row;
}

void ULcarsPanel::AddLiveRow(UVerticalBox* Into, const FString& Label, TFunction<FString()> Value, const FLinearColor& ValueColor, float Size)
{
	FLiveText L;
	L.Fn = MoveTemp(Value);
	L.Last = L.Fn ? L.Fn() : FString();
	AddRow(Into, Label, L.Last, ValueColor, Size, &L.Text);
	Live.Add(MoveTemp(L));
}

void ULcarsPanel::AddFigure(const FString& Label, TFunction<FString()> Value)
{
	if (!Figures)
	{
		Figures = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		Content->InsertChildAt(0, Figures);
		if (UVerticalBoxSlot* S = Cast<UVerticalBoxSlot>(Figures->Slot)) { S->SetPadding(FMargin(0.f, 0.f, 0.f, 12.f)); }
	}
	auto Upper = [Value = MoveTemp(Value)]() { return Value().ToUpper(); };
	FLiveText L; L.Fn = Upper; L.Last = Upper();
	L.Text = Lcars::MakeText(WidgetTree, L.Last, 17.f, Lcars::Peach, false, true);
	if (UHorizontalBoxSlot* S = Figures->AddChildToHorizontalBox(Lcars::MakeText(WidgetTree, Label, 14.f, Lcars::Dim, false, true))) { S->SetVerticalAlignment(VAlign_Bottom); S->SetPadding(FMargin(0.f, 0.f, 10.f, 1.f)); }
	if (UHorizontalBoxSlot* S = Figures->AddChildToHorizontalBox(L.Text)) { S->SetVerticalAlignment(VAlign_Bottom); S->SetPadding(FMargin(0.f, 0.f, 34.f, 0.f)); }
	Live.Add(MoveTemp(L));
}

void ULcarsPanel::Put(UVerticalBox* Into, UWidget* Widget, float PadTop, float PadBottom, bool bFill)
{
	if (!Into || !Widget) { return; }
	bPutIn = true;
	UWidget* Is = Widget;
	if (bArrive && !bFill && Lcars::GetMotion() != ELcarsMotion::Off)
	{
		// (A long page does not keep the reader waiting: past the first of it, it comes in together.)
		ULcarsReveal* R = WidgetTree->ConstructWidget<ULcarsReveal>(ULcarsReveal::StaticClass());
		R->AddChild(Widget);
		R->Play(0.055f * FMath::Min(Arrived++, 14));
		Is = R;
	}
	if (UVerticalBoxSlot* S = Into->AddChildToVerticalBox(Is)) { S->SetPadding(FMargin(0.f, PadTop, 0.f, PadBottom)); S->SetSize(FSlateChildSize(bFill ? ESlateSizeRule::Fill : ESlateSizeRule::Automatic)); }
}

USizeBox* ULcarsPanel::Sized(UWidget* Widget, float Width, float Height)
{
	USizeBox* B = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	if (Width > 0.f) { B->SetWidthOverride(Width); }
	if (Height > 0.f) { B->SetHeightOverride(Height); }
	if (Widget) { B->AddChild(Widget); }
	return B;
}

UWidget* ULcarsPanel::MakePill(const FString& Label, const FString& Small, const FLinearColor& Color, TFunction<void()> OnClick, const FVector4& Radii, float Height, float Width, ULcarsButton** OutButton)
{
	using namespace Lcars;
	ULcarsButton* B = WidgetTree->ConstructWidget<ULcarsButton>(ULcarsButton::StaticClass());
	B->Wear(Color, Radii);
	UHorizontalBox* Face = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	B->Label = MakeText(WidgetTree, Label, Height >= 56.f ? 17.f : 15.f, Black, true, true);
	Cut(B->Label);
	if (UHorizontalBoxSlot* S = Face->AddChildToHorizontalBox(B->Label)) { S->SetSize(FSlateChildSize(ESlateSizeRule::Fill)); S->SetVerticalAlignment(VAlign_Bottom); }
	if (!Small.IsEmpty()) { if (UHorizontalBoxSlot* S = Face->AddChildToHorizontalBox(MakeText(WidgetTree, Small, 13.f, Black, false, true))) { S->SetVerticalAlignment(VAlign_Bottom); S->SetPadding(FMargin(8.f, 0.f, 0.f, 1.f)); } }
	if (UButtonSlot* S = Cast<UButtonSlot>(B->AddChild(Face))) { S->SetHorizontalAlignment(HAlign_Fill); S->SetVerticalAlignment(VAlign_Bottom); S->SetPadding(FMargin(Radii.X > 0.0 ? 27.f : 18.f, 0.f, Radii.Y > 0.0 ? 24.f : 16.f, Height >= 56.f ? 6.f : 4.f)); }
	Bind(B, MoveTemp(OnClick), Label);
	if (OutButton) { *OutButton = B; }
	return Sized(B, Width, Height);
}

UWidget* ULcarsPanel::MakeNumber(int32 Number, const FLinearColor& Color, float Width)
{
	UBorder* Bar = Lcars::MakeBlock(WidgetTree, Color, Lcars::NoRadii); if (Number <= 0) { return Sized(Bar, Width); }
	UTextBlock* T = Lcars::MakeText(WidgetTree, FString::FromInt(Number), 15.f, FLinearColor::Black, false, true); T->SetJustification(ETextJustify::Right);
	Bar->AddChild(T); if (UBorderSlot* S = Cast<UBorderSlot>(T->Slot)) { S->SetPadding(FMargin(0.f, 0.f, 6.f, 2.f)); S->SetHorizontalAlignment(HAlign_Right); S->SetVerticalAlignment(VAlign_Bottom); }
	return Sized(Bar, Width + 22.f);
}

UWidget* ULcarsPanel::MakeChoice(const FString& Text, const FString& Price, const FLinearColor& Color, bool bOn, TFunction<void()> OnClick, bool bEnabled, const FString& Name, int32 Number)
{
	using namespace Lcars;
	const FVector4 Square(0.f, 0.f, 0.f, 0.f);
	ULcarsButton* B = WidgetTree->ConstructWidget<ULcarsButton>(ULcarsButton::StaticClass());
	B->Wear(FLinearColor::Transparent, Square);
	UHorizontalBox* Face = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	if (UHorizontalBoxSlot* S = Face->AddChildToHorizontalBox(MakeNumber(Number, Color, bOn ? 16.f : 10.f))) { S->SetVerticalAlignment(VAlign_Fill); }
	UBorder* Body = MakeBlock(WidgetTree, Well, Square);
	UHorizontalBox* Line = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	UTextBlock* T = MakeText(WidgetTree, Text, 14.5f, Ink, false, false); T->SetAutoWrapText(true);
	if (UHorizontalBoxSlot* S = Line->AddChildToHorizontalBox(T)) { S->SetSize(FSlateChildSize(ESlateSizeRule::Fill)); S->SetVerticalAlignment(VAlign_Center); }
	if (!Price.IsEmpty()) { if (UHorizontalBoxSlot* S = Line->AddChildToHorizontalBox(MakeText(WidgetTree, Price, 13.f, Color.Equals(Salmon) ? Alarm : Color, false, true))) { S->SetVerticalAlignment(VAlign_Center); S->SetPadding(FMargin(14.f, 0.f, 0.f, 0.f)); } }
	Body->AddChild(Line);
	if (UBorderSlot* S = Cast<UBorderSlot>(Line->Slot)) { S->SetPadding(FMargin(14.f, 8.f, 14.f, 9.f)); S->SetVerticalAlignment(VAlign_Center); }
	if (UHorizontalBoxSlot* S = Face->AddChildToHorizontalBox(Body)) { S->SetSize(FSlateChildSize(ESlateSizeRule::Fill)); S->SetVerticalAlignment(VAlign_Fill); }
	if (UButtonSlot* S = Cast<UButtonSlot>(B->AddChild(Face))) { S->SetPadding(FMargin(0.f)); S->SetHorizontalAlignment(HAlign_Fill); S->SetVerticalAlignment(VAlign_Fill); }
	B->SetSkin(Body, bOn ? WellOn : Well, bOn ? Brighter(WellOn, 0.01f) : WellOver);
	B->SetIsEnabled(bEnabled);
	Bind(B, MoveTemp(OnClick), Name.IsEmpty() ? Text : Name);
	USizeBox* Box = Sized(B, 0.f); Box->SetMinDesiredHeight(50.f);
	return Box;
}

UWidget* ULcarsPanel::MakeChip(const FString& Text, const FString& Sub, bool bOn, TFunction<void()> OnClick, const FString& Name)
{
	using namespace Lcars;
	const FVector4 Square(0.f, 0.f, 0.f, 0.f);
	ULcarsButton* B = WidgetTree->ConstructWidget<ULcarsButton>(ULcarsButton::StaticClass());
	B->Wear(FLinearColor::Transparent, Square);
	UVerticalBox* Face = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	Face->AddChildToVerticalBox(Sized(MakeBlock(WidgetTree, bOn ? Sky : Hex(0x3B384C), Square), 0.f, 5.f));
	UBorder* Body = MakeBlock(WidgetTree, Well, Square);
	UVerticalBox* Lines = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	UTextBlock* T = MakeText(WidgetTree, Text, 14.f, bOn ? Ink : Dim, false, false); T->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
	UTextBlock* U = MakeText(WidgetTree, Sub, 11.5f, Dim, false, false); U->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
	Lines->AddChildToVerticalBox(T); Lines->AddChildToVerticalBox(U);
	Body->AddChild(Lines); Body->SetClipping(EWidgetClipping::ClipToBounds);
	if (UBorderSlot* S = Cast<UBorderSlot>(Lines->Slot)) { S->SetPadding(FMargin(11.f, 6.f, 8.f, 8.f)); }
	if (UVerticalBoxSlot* S = Face->AddChildToVerticalBox(Body)) { S->SetSize(FSlateChildSize(ESlateSizeRule::Fill)); }
	if (UButtonSlot* S = Cast<UButtonSlot>(B->AddChild(Face))) { S->SetPadding(FMargin(0.f)); S->SetHorizontalAlignment(HAlign_Fill); S->SetVerticalAlignment(VAlign_Fill); }
	B->SetSkin(Body, bOn ? WellOn : Well, bOn ? Brighter(WellOn, 0.01f) : WellOver);
	Bind(B, MoveTemp(OnClick), Name.IsEmpty() ? Text : Name);
	return B;
}

UHorizontalBox* ULcarsPanel::AddColumns(UVerticalBox* Into)
{
	UHorizontalBox* C = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	if (UVerticalBoxSlot* S = Into->AddChildToVerticalBox(C)) { S->SetSize(FSlateChildSize(ESlateSizeRule::Fill)); }
	return C;
}

UVerticalBox* ULcarsPanel::AddColumn(UHorizontalBox* Into, float Width, bool bScroll, UScrollBox** OutScroll)
{
	UVerticalBox* Column = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	UWidget* Is = Column;
	if (bScroll)
	{
		UScrollBox* Scroll = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass());
		Lcars::StyleScroll(Scroll);
		Scroll->AddChild(Column);
		if (OutScroll) { *OutScroll = Scroll; }
		Reads.Add(Scroll);
		Is = Scroll;
	}
	const bool bFirst = Into->GetChildrenCount() == 0;
	if (UHorizontalBoxSlot* S = Into->AddChildToHorizontalBox(Width > 0.f ? Sized(Is, Width) : Is))
	{
		S->SetSize(FSlateChildSize(Width > 0.f ? ESlateSizeRule::Automatic : ESlateSizeRule::Fill)); S->SetVerticalAlignment(VAlign_Fill);
		S->SetPadding(FMargin(bFirst ? 0.f : 36.f, 0.f, 0.f, 0.f));
	}
	return Column;
}

void ULcarsPanel::AddHeading(UVerticalBox* Into, const FString& Text, float PadTop) { Put(Into, Lcars::Heading(WidgetTree, Text), PadTop, 8.f); }

void ULcarsPanel::AddNote(UVerticalBox* Into, const FString& Text, const FLinearColor& Color, float Size, float PadTop) { Put(Into, Lcars::Prose(WidgetTree, SlonkProse::Marked(Text), Size, Color), PadTop, 6.f); }

UWidget* ULcarsPanel::AddGauge(UVerticalBox* Into, const FString& Label, TFunction<float(FLinearColor&)> Level, TFunction<FString()> Text, float LabelW, float TextW, UWidget* Extra)
{
	using namespace Lcars;
	const FVector4 Square(0.f, 0.f, 0.f, 0.f);
	FLiveBar B; B.Fn = MoveTemp(Level);
	UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	B.Cap = MakeBlock(WidgetTree, Sky, Square);
	if (UHorizontalBoxSlot* S = Row->AddChildToHorizontalBox(Sized(B.Cap, 10.f))) { S->SetVerticalAlignment(VAlign_Fill); }
	UBorder* Body = MakeBlock(WidgetTree, Well, Square);
	UHorizontalBox* Line = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	UTextBlock* Name = MakeText(WidgetTree, Label, 15.f, Peach, false, true); FitLabel(Name, LabelW - 8.f, 15.f, false);
	if (UHorizontalBoxSlot* S = Line->AddChildToHorizontalBox(Sized(Name, LabelW))) { S->SetVerticalAlignment(VAlign_Center); }
	B.Bar = Bar(WidgetTree, 0.f, Sky);
	if (UHorizontalBoxSlot* S = Line->AddChildToHorizontalBox(Sized(B.Bar, 0.f, 13.f))) { S->SetSize(FSlateChildSize(ESlateSizeRule::Fill)); S->SetVerticalAlignment(VAlign_Center); S->SetPadding(FMargin(0.f, 0.f, 18.f, 0.f)); }
	if (Text)
	{
		FLiveText L; L.Fn = MoveTemp(Text); L.Last = L.Fn();
		L.Text = MakeText(WidgetTree, L.Last, 14.f, Ink, false, false); Cut(L.Text);
		if (UHorizontalBoxSlot* S = Line->AddChildToHorizontalBox(TextW > 0.f ? (UWidget*)Sized(L.Text, TextW) : L.Text)) { S->SetVerticalAlignment(VAlign_Center); }
		Live.Add(MoveTemp(L));
	}
	if (Extra) { if (UHorizontalBoxSlot* S = Line->AddChildToHorizontalBox(Extra)) { S->SetVerticalAlignment(VAlign_Center); S->SetPadding(FMargin(14.f, 0.f, 0.f, 0.f)); } }
	Body->AddChild(Line);
	if (UBorderSlot* S = Cast<UBorderSlot>(Line->Slot)) { S->SetPadding(FMargin(16.f, 0.f, 14.f, 0.f)); S->SetVerticalAlignment(VAlign_Center); }
	if (UHorizontalBoxSlot* S = Row->AddChildToHorizontalBox(Body)) { S->SetSize(FSlateChildSize(ESlateSizeRule::Fill)); S->SetVerticalAlignment(VAlign_Fill); }
	LiveBars.Add(MoveTemp(B));
	Put(Into, Sized(Row, 0.f, 50.f), 0.f, Gap);
	return Row;
}

UWidget* ULcarsPanel::MakeTile(const FString& Label, const FLinearColor& Color, TFunction<FString()> Line, TFunction<void()> OnClick, float Height)
{
	using namespace Lcars;
	const FVector4 Square(0.f, 0.f, 0.f, 0.f);
	ULcarsButton* B = WidgetTree->ConstructWidget<ULcarsButton>(ULcarsButton::StaticClass());
	B->Wear(FLinearColor::Transparent, Square);
	UHorizontalBox* Face = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	UBorder* Cap = MakeBlock(WidgetTree, Color, FVector4(Height * 0.25f, 0.f, 0.f, Height * 0.25f));
	if (UHorizontalBoxSlot* S = Face->AddChildToHorizontalBox(Sized(Cap, Height * 0.5f))) { S->SetVerticalAlignment(VAlign_Fill); S->SetPadding(FMargin(0.f, 0.f, Gap, 0.f)); }
	UBorder* Body = MakeBlock(WidgetTree, Well, Square); Body->SetClipping(EWidgetClipping::ClipToBounds);
	UVerticalBox* Lines = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	Lines->AddChildToVerticalBox(MakeText(WidgetTree, Label, Height > 120.f ? 26.f : 21.f, Color, false, true));
	if (Line)
	{
		FLiveText L; L.Fn = MoveTemp(Line); L.Last = L.Fn();
		L.Text = MakeText(WidgetTree, L.Last, Height > 120.f ? BodyType : NoteType, Dim, false, false); L.Text->SetAutoWrapText(true);
		Lines->AddChildToVerticalBox(L.Text);
		Live.Add(MoveTemp(L));
	}
	Body->AddChild(Lines);
	if (UBorderSlot* S = Cast<UBorderSlot>(Lines->Slot)) { S->SetPadding(FMargin(16.f, 6.f, 12.f, 8.f)); S->SetVerticalAlignment(VAlign_Center); }
	if (UHorizontalBoxSlot* S = Face->AddChildToHorizontalBox(Body)) { S->SetSize(FSlateChildSize(ESlateSizeRule::Fill)); S->SetVerticalAlignment(VAlign_Fill); }
	if (UButtonSlot* S = Cast<UButtonSlot>(B->AddChild(Face))) { S->SetPadding(FMargin(0.f)); S->SetHorizontalAlignment(HAlign_Fill); S->SetVerticalAlignment(VAlign_Fill); }
	B->SetSkin(Body, Well, WellOver);
	B->SetSkin(Cap, Color, Brighter(Color));
	Bind(B, MoveTemp(OnClick), Label);
	return Sized(B, 0.f, Height);
}

FVector2D ULcarsPanel::ContentRoom() const
{
	const Lcars::FMetrics& M = Lcars::MetricsFor((float)PanelSize().Y);
	return FVector2D(PanelSize().X - M.SidebarW - Lcars::Gap - M.Pad.Left - M.Pad.Right, PanelSize().Y - M.TopBarH - M.BottomBarH - M.Pad.Top - M.Pad.Bottom);
}

// ---------------------------------------------------------------------------------------------------------------------
// The frame

void ULcarsPanel::BuildFrame()
{
	using namespace Lcars;
	const FVector2D Size = PanelSize();
	const float W = (float)Size.X, H = (float)Size.Y;
	const FLinearColor FrameCol = FrameColor();
	const FMetrics& M = MetricsFor(H);
	const FVector4 Square(0.f, 0.f, 0.f, 0.f);

	Root = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("Root"));
	WidgetTree->RootWidget = Root;

	// Dim the game behind the panel.
	UBorder* Backdrop = MakeBlock(WidgetTree, FLinearColor(0.f, 0.f, 0.001f, 0.62f), Square);
	if (UOverlaySlot* S = Root->AddChildToOverlay(Backdrop)) { S->SetHorizontalAlignment(HAlign_Fill); S->SetVerticalAlignment(VAlign_Fill); }

	// The frame at its own size, or as much smaller as gets the whole of it into the window.
	UScaleBox* Fits = WidgetTree->ConstructWidget<UScaleBox>(UScaleBox::StaticClass(), TEXT("Fits"));
	Fits->SetStretch(EStretch::ScaleToFit); Fits->SetStretchDirection(EStretchDirection::DownOnly);
	if (UOverlaySlot* S = Root->AddChildToOverlay(Fits)) { S->SetHorizontalAlignment(HAlign_Fill); S->SetVerticalAlignment(VAlign_Fill); S->SetPadding(FMargin(12.f)); }
	this->Frame = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("Frame"));
	this->Frame->SetWidthOverride(W);
	this->Frame->SetHeightOverride(H);
	if (UScaleBoxSlot* S = Cast<UScaleBoxSlot>(Fits->AddChild(this->Frame))) { S->SetHorizontalAlignment(HAlign_Center); S->SetVerticalAlignment(VAlign_Center); }

	Canvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("Canvas"));
	this->Frame->AddChild(Canvas);
	auto Place = [this](UWidget* Widget, float X, float Y, float SW, float SH, int32 Z) -> UCanvasPanelSlot*
	{
		UCanvasPanelSlot* S = Canvas->AddChildToCanvas(Widget);
		if (S) { S->SetAutoSize(false); S->SetPosition(FVector2D(X, Y)); S->SetSize(FVector2D(SW, SH)); S->SetZOrder(Z); }
		return S;
	};
	// A block of the frame, wiped in when the panel opens, in the order they are made.
	auto Piece = [this](UWidget* Is) { ULcarsReveal* R = WidgetTree->ConstructWidget<ULcarsReveal>(ULcarsReveal::StaticClass()); R->AddChild(Is); Bars.Add(R); return R; };

	// Elbows: the top-left and bottom-left corners, reaching under the content box's rounded corners.
	Place(Piece(MakeBlock(WidgetTree, FrameCol, FVector4(M.ElbowR, 0.f, 0.f, 0.f))), 0.f, 0.f, M.SidebarW + M.Notch, M.ElbowH, 0);
	Place(Piece(MakeBlock(WidgetTree, FrameCol, FVector4(0.f, 0.f, 0.f, M.ElbowR))), 0.f, H - M.ElbowH, M.SidebarW + M.Notch, M.ElbowH, 0);

	const float BarX = M.SidebarW + M.Notch + Gap;
	auto MakeBar = [&](float Y, float BarH) { UHorizontalBox* Bar = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass()); Place(Bar, BarX, Y, W - BarX, BarH, 0); return Bar; };
	auto Seg = [&](UHorizontalBox* Bar, UBorder* Is, float Fixed, bool bLast = false)
	{
		USizeBox* B = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		if (Fixed > 0.f) { B->SetWidthOverride(Fixed); }
		B->AddChild(Is);
		if (UHorizontalBoxSlot* S = Bar->AddChildToHorizontalBox(Piece(B))) { S->SetSize(FSlateChildSize(Fixed > 0.f ? ESlateSizeRule::Automatic : ESlateSizeRule::Fill)); S->SetPadding(FMargin(0.f, 0.f, bLast ? 0.f : Gap, 0.f)); S->SetVerticalAlignment(VAlign_Fill); }
		return Is;
	};
	const float Wide = W >= 1200.f ? 1.f : 0.45f;
	{
		// Top bar: two blocks, the title in the gap, a long block, the block that says when it is, and a rounded end.
		UHorizontalBox* Bar = MakeBar(0.f, M.TopBarH);
		if (Wide == 1.f) { Seg(Bar, MakeBlock(WidgetTree, FrameCol, Square), 144.f); }
		Seg(Bar, MakeBlock(WidgetTree, Lavender, Square), 77.f * Wide);
		TitleText = MakeText(WidgetTree, PanelTitle(), M.TitleSize, Orange, true, true);
		if (UHorizontalBoxSlot* S = Bar->AddChildToHorizontalBox(Piece(TitleText))) { S->SetPadding(FMargin(10.f, 0.5f * (M.TopBarH - M.TitleSize) - 0.473f * M.TitleSize, 12.f + Gap, 0.f)); S->SetVerticalAlignment(VAlign_Top); }   // (its capitals in the middle of the bar: a line of it is taller than the bar is)
		Seg(Bar, MakeBlock(WidgetTree, Lavender, Square), 0.f);
		StatusLabel = MakeText(WidgetTree, FString(), M.LabelSize - 2.f, Black, false, true);
		if (Wide == 1.f)
		{
			UBorder* When = Seg(Bar, MakeBlock(WidgetTree, Periwinkle, Square), 276.f);
			When->AddChild(StatusLabel);
			if (UBorderSlot* S = Cast<UBorderSlot>(StatusLabel->Slot)) { S->SetHorizontalAlignment(HAlign_Right); S->SetVerticalAlignment(VAlign_Bottom); S->SetPadding(FMargin(8.f, 0.f, 14.f, 3.f)); }
		}
		Seg(Bar, MakeBlock(WidgetTree, Orange, FVector4(0.f, M.TopBarH * 0.5f, M.TopBarH * 0.5f, 0.f)), 70.f, true);
	}
	{
		// Bottom bar: a block, what the keys do, and blocks to the end.
		UHorizontalBox* Bar = MakeBar(H - M.BottomBarH, M.BottomBarH);
		Seg(Bar, MakeBlock(WidgetTree, FrameCol, Square), 168.f * Wide);
		HintLabel = MakeText(WidgetTree, FString(), NoteType, Dim, false, false);
		// (Never so long that it pushes the blocks after it out of the frame.)
		HintLabel->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
		USizeBox* HintBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		const float Room = FMath::Max(W - BarX - (168.f + 180.f) * Wide - 48.f - 5.f * Gap - 32.f - 60.f, 80.f);
		HintRoom = Room - 24.f;   // (what is said is cut to it, with room for the dots)
		HintBox->SetMaxDesiredWidth(Room); HintBox->AddChild(HintLabel); HintBox->SetClipping(EWidgetClipping::ClipToBounds);
		if (UHorizontalBoxSlot* S = Bar->AddChildToHorizontalBox(Piece(HintBox))) { S->SetPadding(FMargin(16.f, 0.f, 16.f + Gap, 0.f)); S->SetVerticalAlignment(VAlign_Center); }
		Seg(Bar, MakeBlock(WidgetTree, Lilac, Square), 0.f);
		Seg(Bar, MakeBlock(WidgetTree, Salmon, Square), 180.f * Wide);
		Seg(Bar, MakeBlock(WidgetTree, FrameCol, FVector4(0.f, M.BottomBarH * 0.5f, M.BottomBarH * 0.5f, 0.f)), 48.f, true);
	}

	// The column between the elbows: the buttons in a box that scrolls when it must, with a block at each end then.
	const float SideY = M.ElbowH + Gap;
	SidebarHeight = H - 2.f * SideY;
	UVerticalBox* Column = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("Column"));
	Place(Column, 0.f, SideY, M.SidebarW + Gap + MarkerW, SidebarHeight, 2);
	auto MakeMore = [&](int32 End)
	{
		FMore& E = More[End];
		E.Box = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		E.Box->SetHeightOverride(MoreH); E.Box->SetWidthOverride(M.SidebarW); E.Box->SetVisibility(ESlateVisibility::Collapsed);
		E.Button = WidgetTree->ConstructWidget<ULcarsButton>(ULcarsButton::StaticClass());
		E.Button->Wear(Peach, Square);
		E.Label = MakeText(WidgetTree, FString(), 13.f, Black, true, true); E.Button->Label = E.Label;
		if (UButtonSlot* S = Cast<UButtonSlot>(E.Button->AddChild(E.Label))) { S->SetHorizontalAlignment(HAlign_Center); S->SetVerticalAlignment(VAlign_Center); }
		E.Box->AddChild(E.Button);
		Bind(E.Button, [this, End]()
		{
			const float View = SidebarHeight - 2.f * (MoreH + Lcars::Gap);
			const float To = SideScroll->GetScrollOffset() + (End == 0 ? -1.f : 1.f) * View * 0.8f;
			SideScroll->SetScrollOffset(FMath::Clamp(To, 0.f, SideScroll->GetScrollOffsetOfEnd()));
		}, End == 0 ? TEXT("More above") : TEXT("More below"));
		if (UVerticalBoxSlot* S = Column->AddChildToVerticalBox(E.Box)) { S->SetHorizontalAlignment(HAlign_Left); S->SetPadding(End == 0 ? FMargin(0.f, 0.f, 0.f, Gap) : FMargin(0.f, Gap, 0.f, 0.f)); }
	};
	MakeMore(0);
	SideScroll = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("Side"));
	StyleScroll(SideScroll);
	SideScroll->SetScrollBarVisibility(ESlateVisibility::Collapsed);
	if (UVerticalBoxSlot* S = Column->AddChildToVerticalBox(SideScroll)) { S->SetSize(FSlateChildSize(ESlateSizeRule::Fill)); }
	MakeMore(1);
	SideRoom = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	SideRoom->SetMinDesiredHeight(SidebarHeight);
	SideScroll->AddChild(SideRoom);
	Sidebar = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("Sidebar"));
	SideRoom->AddChild(Sidebar);
	SidebarFiller = MakeBlock(WidgetTree, Darker(Lilac, 0.62f), Square);
	if (UVerticalBoxSlot* S = Sidebar->AddChildToVerticalBox(SidebarFiller)) { S->SetSize(FSlateChildSize(ESlateSizeRule::Fill)); S->SetPadding(FMargin(0.f, 0.f, MarkerW + Gap, Gap)); }

	// Content box: near-black, its left corners rounded so the elbows show their inner curve round it.
	ContentBorder = MakeBlock(WidgetTree, Panel, FVector4(M.InnerR, 0.f, 0.f, M.InnerR));
	ContentBorder->SetPadding(M.Pad);
	Place(ContentBorder, M.SidebarW + Gap, M.TopBarH, W - M.SidebarW - Gap, H - M.TopBarH - M.BottomBarH, 1);
	Content = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("Content"));
	ContentBorder->AddChild(Content);
}

void ULcarsPanel::PlayOpening()
{
	for (int32 i = 0; i < Bars.Num(); ++i) { Bars[i]->Play(0.055f * FMath::Max(i - 1, 0), 0.45f); }
	for (int32 i = 0; i < Side.Num(); ++i) { Side[i].Reveal->Play(0.12f + 0.038f * FMath::Min(i, 16), 0.35f); }
}

// ---------------------------------------------------------------------------------------------------------------------
// Popup

ULcarsPopup* ULcarsPopup::Show(USlonkUIRoot* UI, const FString& InTitle, const FString& InMessage, const TArray<FString>& InButtons, TFunction<void(int32)> InOnChoice)
{
	auto Ask = [&](ULcarsPopup& P)
	{
		P.Title = InTitle;
		P.Message = InMessage;
		P.Buttons = InButtons;
		P.OnChoice = MoveTemp(InOnChoice);
		P.Populate();
	};
	if (!UI) { if (StandInUp.IsValid()) { Ask(*StandInUp); } return StandInUp.Get(); }
	return UI->PushPopup<ULcarsPopup>(Ask);
}

TWeakObjectPtr<ULcarsPopup> ULcarsPopup::StandInUp;

ULcarsPopup* ULcarsPopup::Up(const AStarshipPawn& Us)
{
	if (StandInUp.IsValid()) { return StandInUp->Buttons.Num() > 0 ? StandInUp.Get() : nullptr; }
	const USlonkUIRoot* UI = SlonkOrders::Interface(Us); return UI ? Cast<ULcarsPopup>(UI->TopPopup()) : nullptr;
}

FString ULcarsPopup::Waits(const AStarshipPawn& Us)
{
	const ULcarsPopup* P = Up(Us); return !P ? FString() : P->Buttons.Num() > 1 ? TEXT("It's been asked, Captain: yes or no?") : TEXT("There's a notice on the display first, Captain.");
}

void ULcarsPopup::Answer(int32 Index)
{
	if (!Buttons.IsValidIndex(Index)) { return; }
	TFunction<void(int32)> Cb = OnChoice; if (StandInUp == this) { Buttons.Reset(); OnChoice = nullptr; } else { Close(); }
	if (Cb) { Cb(Index); }
}

void ULcarsPopup::Populate()
{
	if (!Content) { return; }
	UnbindIn(Content);
	Content->ClearChildren();
	SetTitle(Title);
	Arrive(true);
	// (A message of any length: it scrolls over the row of buttons.)
	UScrollBox* Scroll = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass());
	Lcars::StyleScroll(Scroll);
	Scroll->AddChild(Lcars::Prose(WidgetTree, SlonkProse::Marked(Message), Lcars::LeadType));
	Put(Content, Scroll, 6.f, 14.f, true);
	UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	if (UVerticalBoxSlot* S = Content->AddChildToVerticalBox(Row)) { S->SetHorizontalAlignment(HAlign_Right); }
	static const FLinearColor Colors[] = { Lcars::Orange, Lcars::Periwinkle, Lcars::Lavender, Lcars::Gold };
	for (int32 i = 0; i < Buttons.Num(); ++i)
	{
		const FVector4 Radii = Lcars::AllRound(Lcars::PillR);
		UButton* B = Lcars::MakeButton(WidgetTree, Buttons[i], Colors[i % UE_ARRAY_COUNT(Colors)], nullptr, &Radii);
		if (UButtonSlot* S = Cast<UButtonSlot>(B->GetContentSlot())) { S->SetPadding(FMargin(24.f, 2.f, 22.f, 6.f)); }
		USizeBox* Box = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		Box->SetHeightOverride(48.f); Box->SetMinDesiredWidth(160.f);
		Box->AddChild(B);
		if (UHorizontalBoxSlot* S = Row->AddChildToHorizontalBox(Box)) { S->SetPadding(FMargin(Lcars::Gap, 0.f, 0.f, 0.f)); }
		const int32 Index = i;
		Bind(B, [this, Index]() { Answer(Index); }, Buttons[i]);
		// (The keys are on the last from the start: every dialog has the answer that does nothing there.)
		if (i == Buttons.Num() - 1) { Hold(B); LastAnswer = B; }
	}
}

bool ULcarsPopup::OnKey(const FKey& Key, bool bShift)
{
	if (!LcarsKeys::Way(Key).IsZero() && LastAnswer.IsValid()) { Hold(LastAnswer.Get()); return true; }
	return Super::OnKey(Key, bShift);
}
