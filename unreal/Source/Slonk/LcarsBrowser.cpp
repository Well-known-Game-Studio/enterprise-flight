// Slonk - a panel that is a list and what is chosen from it.

#include "LcarsBrowser.h"
#include "Algo/Reverse.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/BorderSlot.h"
#include "Components/ButtonSlot.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Input/Events.h"

/** Between the columns, and what a scroll bar takes of one. */
static constexpr float ColumnGap = 36.f, BarRoom = 24.f, HeadH = 36.f;

void ULcarsBrowser::BuildContent()
{
	UHorizontalBox* Columns = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	if (UVerticalBoxSlot* S = Content->AddChildToVerticalBox(Columns)) { S->SetSize(FSlateChildSize(ESlateSizeRule::Fill)); }

	// The list, under what it is a list of; or, drawn in, under the button that lets it out again.
	UVerticalBox* Left = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	UOverlay* Head = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass());
	ListHead = Lcars::MakeText(WidgetTree, FString(), 15.f, Lcars::Peach, false, true);
	if (UOverlaySlot* S = Head->AddChildToOverlay(ListHead)) { S->SetVerticalAlignment(VAlign_Center); }
	ULcarsButton* Back = nullptr;
	BackBox = MakePill(TEXT("List"), FString(), Lcars::Peach, [this]() { SetOpen(false); }, FVector4(0.f, 0.f, 0.f, 0.f), HeadH - 8.f, ULcarsList::StripW, &Back);
	if (UButtonSlot* S = Cast<UButtonSlot>(Back->GetContentSlot())) { S->SetPadding(FMargin(10.f, 0.f, 4.f, 1.f)); }
	Lcars::FitLabel(Back->Label, ULcarsList::StripW - 14.f, 14.f);
	BackBox->SetVisibility(ESlateVisibility::Collapsed);
	if (UOverlaySlot* S = Head->AddChildToOverlay(BackBox)) { S->SetHorizontalAlignment(HAlign_Left); S->SetVerticalAlignment(VAlign_Top); }
	Left->AddChildToVerticalBox(Sized(Head, 0.f, HeadH));
	List = MakeList();
	List->Num = [this]() { return RowCount() + Crowd(); };
	List->Row = [this](int32 i)
	{
		FLcarsRow R;
		if (i < RowCount()) { R = RowAt(i); R.bOn = i == ChosenRow(); }
		else { const int32 k = i - RowCount() + 1; R.Color = Lcars::Darker(Lcars::Lilac, 0.3f); R.Title = FString::Printf(TEXT("A spare row, number %d, with a name that is a good deal longer than the room there is for one"), k); R.Sub = TEXT("Only for seeing what a list does with more than it can show at once, and with a line longer than its row"); R.Due = FString::Printf(TEXT("%d"), k); R.DueSub = TEXT("spare"); }
		if (R.Cap.IsEmpty()) { R.Cap = FString::FromInt(i + 1); }
		return R;
	};
	List->OnClick = [this](int32 i) { if (i < RowCount()) { Pressed(i); } };
	if (UVerticalBoxSlot* S = Left->AddChildToVerticalBox(List)) { S->SetSize(FSlateChildSize(ESlateSizeRule::Fill)); }
	ListBox = Sized(Left, ListWidth);
	if (UHorizontalBoxSlot* S = Columns->AddChildToHorizontalBox(ListBox)) { S->SetPadding(FMargin(0.f, 0.f, ColumnGap, 0.f)); S->SetVerticalAlignment(VAlign_Fill); }

	// What is read, laid out from the first at the width it will have: the list draws back from over it.
	ReadRoom = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass());
	ReadRoom->SetClipping(EWidgetClipping::ClipToBounds);
	ReadScroll = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("Read"));
	Lcars::StyleScroll(ReadScroll);
	Reading = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("Reading"));
	ReadScroll->AddChild(Reading);
	if (UCanvasPanelSlot* S = ReadRoom->AddChildToCanvas(ReadScroll)) { S->SetAnchors(FAnchors(0.f, 0.f, 0.f, 1.f)); S->SetOffsets(FMargin(0.f, 0.f, 600.f, 0.f)); }
	if (UHorizontalBoxSlot* S = Columns->AddChildToHorizontalBox(ReadRoom)) { S->SetSize(FSlateChildSize(ESlateSizeRule::Fill)); S->SetVerticalAlignment(VAlign_Fill); }

	// What goes with it: something that stays at the top, what may be longer than the column, and something at the foot.
	AsideW = AsideWidth();
	if (AsideW > 0.f)
	{
		AsideTop = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		AsideScroll = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("Aside"));
		Lcars::StyleScroll(AsideScroll);
		Aside = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		AsideScroll->AddChild(Aside);
		AsideFoot = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		UVerticalBox* Whole = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		Whole->AddChildToVerticalBox(AsideTop);
		if (UVerticalBoxSlot* S = Whole->AddChildToVerticalBox(AsideScroll)) { S->SetSize(FSlateChildSize(ESlateSizeRule::Fill)); }
		Whole->AddChildToVerticalBox(AsideFoot);
		AsideWhole = Whole;
		AsideRoom = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass());
		AsideRoom->SetClipping(EWidgetClipping::ClipToBounds);
		if (UCanvasPanelSlot* S = AsideRoom->AddChildToCanvas(Whole)) { S->SetAnchors(FAnchors(0.f, 0.f, 0.f, 1.f)); S->SetOffsets(FMargin(0.f, 0.f, AsideW, 0.f)); }
		AsideBox = Sized(AsideRoom, 1.f);
		AsideBox->SetVisibility(ESlateVisibility::Collapsed);
		if (UHorizontalBoxSlot* S = Columns->AddChildToHorizontalBox(AsideBox)) { S->SetVerticalAlignment(VAlign_Fill); }
	}
	SetWidths();
}

void ULcarsBrowser::NativeOnActivated()
{
	Super::NativeOnActivated();
	LastList = TEXT("?"); LastRow = -2; Reread();
}

void ULcarsBrowser::NativeOnDeactivated()
{
	// (Put away, there is nothing more to be read of it.)
	StopReading(); if (ReadOut.Num() > 0) { Tell({}); }
	Super::NativeOnDeactivated();
}

void ULcarsBrowser::SetOpen(bool bYes)
{
	if (bYes && ChosenRow() == INDEX_NONE) { return; }
	if (bOpen == bYes) { return; }
	bOpen = bYes;
	LetGo();   // (what is held on a page is let go with it: Enter is not to do it again from the other)
	SetWidths();
	if (List) { List->Show(ChosenRow()); }
}

void ULcarsBrowser::Pressed(int32 Index)
{
	const bool bSame = Index == ChosenRow();
	if (bOpen) { if (bSame) { SetOpen(false); } else { Choose(Index); } return; }
	Choose(Index);
	if (OpensOnPress() || bSame) { SetOpen(true); }
}

FString ULcarsBrowser::HintText() const
{
	if (IsByVoice()) { return bOpen ? TEXT("Say: read it to me      the next one      scroll down      back to the list          Esc: close") : TEXT("Say: open number one      the last one      scroll down          Enter: open      Esc: close"); }
	return bOpen ? TEXT("Backspace: the whole list      Up, Down: the one before, the next      Left, Right: the buttons      Page Up, Page Down: read on      Esc: close")
		: TEXT("Up, Down: choose      Enter: open      Left: the buttons      Tab: the next page      Esc: close");
}

bool ULcarsBrowser::OnKey(const FKey& Key, bool bShift)
{
	const int32 N = RowCount(), At = ChosenRow();
	auto Go = [&](int32 To) { if (N > 0) { Choose(FMath::Clamp(To, 0, N - 1)); if (List) { List->Show(ChosenRow()); } } return true; };
	const float View = List && List->GetScroll() ? List->GetScroll()->GetCachedGeometry().GetLocalSize().Y : 0.f;
	const int32 Page = FMath::Max(FMath::FloorToInt(View / (List ? List->RowStep() : 1.f)) - 1, 1);
	auto Read = [&](float By) { const float H = ReadScroll->GetCachedGeometry().GetLocalSize().Y; ReadScroll->SetScrollOffset(FMath::Clamp(ReadScroll->GetScrollOffset() + By * H, 0.f, ReadScroll->GetScrollOffsetOfEnd())); return true; };
	if (Key == EKeys::Up || Key == EKeys::Gamepad_DPad_Up) { return Go(At < 0 ? 0 : At - 1); }
	if (Key == EKeys::Down || Key == EKeys::Gamepad_DPad_Down) { return Go(At < 0 ? 0 : At + 1); }
	if (Key == EKeys::Gamepad_RightStick_Up) { return Read(-0.25f); }
	if (Key == EKeys::Gamepad_RightStick_Down) { return Read(0.25f); }
	if (Key == EKeys::PageUp) { return bOpen ? Read(-0.85f) : Go(At - Page); }
	if (Key == EKeys::PageDown) { return bOpen ? Read(0.85f) : Go(At + Page); }
	if (Key == EKeys::Home) { return bOpen ? Read(-1.0e4f) : Go(0); }
	if (Key == EKeys::End) { return bOpen ? Read(1.0e4f) : Go(N - 1); }
	if (!bOpen && (Key == EKeys::Enter || Key == EKeys::Gamepad_FaceButton_Bottom)) { SetOpen(true); return true; }
	if (bOpen && (Key == EKeys::BackSpace || Key == EKeys::Gamepad_FaceButton_Right)) { SetOpen(false); return true; }
	return Super::OnKey(Key, bShift);
}

TArray<UPanelWidget*> ULcarsBrowser::HoldFirstIn(const FVector2f& Way) const
{
	// Left is the column of buttons; right, what there is to do about what is being read.
	if (Way.X < 0.f) { return { Sidebar.Get() }; }
	if (!bOpen) { return { Reading.Get() }; }
	return { Aside.Get(), AsideTop.Get(), AsideFoot.Get(), Reading.Get() };
}

void ULcarsBrowser::Refresh()
{
	Super::Refresh();
	if (!List || IsPressing()) { return; }   // (nothing goes from under the pointer while it presses)
	if (const FString Key = ListKey(); Key != LastList)
	{
		// What it lists has changed: the chosen one is followed to its new place if it was in sight, and if it was not the
		// list has been scrolled away from it, and stays where it is.
		const bool bFollow = LastRow == -2 || List->InSight(LastRow);
		LastList = Key; GatherRows(); List->Empty = EmptyText(); List->Renew();
		if (!bFollow) { LastRow = ChosenRow(); }
	}
	if (const int32 Row = ChosenRow(); Row != LastRow) { const bool bNewList = LastRow == -2; LastRow = Row; List->Renew(); List->Show(bNewList ? FMath::Max(Row, 0) : Row); }
	if (bOpen && ChosenRow() == INDEX_NONE) { SetOpen(false); }   // (what was open has gone)
	if (const FString Is = ListTitle().ToUpper(); !ListHead->GetText().ToString().Equals(Is, ESearchCase::CaseSensitive)) { ListHead->SetText(FText::FromString(Is)); }
	if (bReadSoon && !bOpen && ChosenRow() != INDEX_NONE) { SetOpen(true); }   // (what is read is opened: what may be said about it is said of a page)
	const FString About = Subject() + (bOpen ? TEXT("|open") : TEXT("|list"));
	const bool bNew = About != LastSubject;
	LastSubject = About;
	// (Another page was turned to: the one that was being read is over.)
	if (bNew && !bReadSoon && ReadOut.Num() > 0) { Tell({}); }
	if (const FString Key = PageKey(); bNew || Key != LastPage)
	{
		LastPage = Key;
		UnbindIn(Reading); Reading->ClearChildren();
		Arrive(bNew); FillReading();
		if (bNew) { ReadScroll->SetScrollOffset(0.f); }
	}
	if (const FString Key = AsideW > 0.f ? AsideKey() : LastAside; AsideW > 0.f && (bNew || Key != LastAside))
	{
		LastAside = Key;
		if (bOpen)   // (it keeps what it had while it is drawn in)
		{
			for (UVerticalBox* Box : { AsideTop.Get(), Aside.Get(), AsideFoot.Get() }) { UnbindIn(Box); Box->ClearChildren(); }
			Arrive(bNew); FillAside();
			if (bNew) { AsideScroll->SetScrollOffset(0.f); }
		}
	}
	if (bReadSoon) { bReadSoon = false; Told(ReadWhat, Tell(Aloud(ReadWhat))); }
}

void ULcarsBrowser::SetWidths()
{
	// The page and the column are laid out for where they are going, not for where they are.
	const float Room = ContentRoom().X - ColumnGap;
	const float Taken = bOpen && AsideW > 0.f ? AsideW + ColumnGap : 0.f;
	const float Read = FMath::Min(Room - (bOpen ? ULcarsList::StripW : ListWidth) - Taken, ReadMost + BarRoom);
	if (Read != SetRead) { SetRead = Read; if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(ReadScroll->Slot)) { S->SetOffsets(FMargin(0.f, 0.f, Read, 0.f)); } }
}

void ULcarsBrowser::Tend(float Dt)
{
	const float T = Lcars::Lasts(0.5f);
	auto Toward = [&](float& V, float To) { V = T <= 0.f ? To : FMath::FInterpConstantTo(V, To, Dt, 1.f / T); };
	Toward(Drawn, bOpen ? 1.f : 0.f);
	Toward(Beside, bOpen && AsideW > 0.f ? 1.f : 0.f);
	if (List)
	{
		// (Eased from whichever end it left.)
		const float K = bOpen ? Lcars::Ease(Drawn) : 1.f - Lcars::Ease(1.f - Drawn), W = FMath::Lerp(ListWidth, ULcarsList::StripW, K);
		if (W != SetList) { SetList = W; ListBox->SetWidthOverride(W); }
		List->Strip = K;
		const bool bStrip = K > 0.5f;
		ListHead->SetVisibility(bStrip ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
		BackBox->SetVisibility(bStrip ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
	}
	if (AsideBox)
	{
		const float K = bOpen ? Lcars::Ease(Beside) : 1.f - Lcars::Ease(1.f - Beside), W = K * (AsideW + ColumnGap);
		if (W != SetAside)
		{
			SetAside = W;
			AsideBox->SetVisibility(W > 0.5f ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
			// (Drawn right in, it is empty: nothing in it is to be pressed by its name. It is filled again when it is next let out.)
			if (!bOpen && W <= 0.5f) { for (UVerticalBox* Box : { AsideTop.Get(), Aside.Get(), AsideFoot.Get() }) { UnbindIn(Box); Box->ClearChildren(); } }
			AsideBox->SetWidthOverride(FMath::Max(W, 1.f));
			if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(AsideWhole->Slot)) { S->SetOffsets(FMargin(ColumnGap, 0.f, AsideW, 0.f)); }
		}
	}
	Super::Tend(Dt);
}

// ---------------------------------------------------------------------------------------------------------------------
// Setting the page

void ULcarsBrowser::PutTitle(const FString& Title)
{
	UTextBlock* T = Lcars::MakeText(WidgetTree, Title, bOpen ? Lcars::TitleType : 32.f, Lcars::Peach, true, true);
	T->SetAutoWrapText(true); T->SetLineHeightPercentage(0.94f);
	Put(Reading, T, 0.f, 4.f);
}

void ULcarsBrowser::PutMeta(const FString& State, const FLinearColor& Color, const TArray<FString>& Rest)
{
	UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	if (!State.IsEmpty()) { if (UHorizontalBoxSlot* S = Row->AddChildToHorizontalBox(Lcars::Tag(WidgetTree, State, Color))) { S->SetVerticalAlignment(VAlign_Top); S->SetPadding(FMargin(0.f, 1.f, 18.f, 0.f)); } }
	FString All; for (const FString& R : Rest) { if (!R.IsEmpty()) { All += (All.IsEmpty() ? TEXT("") : TEXT("      ")) + R; } }
	UTextBlock* T = Lcars::MakeText(WidgetTree, All, 14.f, Lcars::Dim, false, true); T->SetAutoWrapText(true);
	if (UHorizontalBoxSlot* S = Row->AddChildToHorizontalBox(T)) { S->SetSize(FSlateChildSize(ESlateSizeRule::Fill)); S->SetVerticalAlignment(VAlign_Center); }
	Put(Reading, Row, 2.f, 14.f);
}

void ULcarsBrowser::PutHeading(const FString& Text, UVerticalBox* Into)
{
	Put(Into ? Into : Reading.Get(), Lcars::Heading(WidgetTree, Text), 20.f, 6.f);
}

void ULcarsBrowser::PutLead(const FString& Text) { Put(Reading, Lcars::Prose(WidgetTree, SlonkProse::Marked(Text, Names), bOpen ? Lcars::LeadType : 16.5f, FLinearColor::White), 0.f, 8.f); }

void ULcarsBrowser::PutPara(const FString& Text, const FLinearColor& Color, UVerticalBox* Into, float Size) { Put(Into ? Into : Reading.Get(), Lcars::Prose(WidgetTree, SlonkProse::Marked(Text, Names), Size, Color), 0.f, 8.f); }

void ULcarsBrowser::PutPoint(const FString& Text, const FLinearColor& Color) { Put(Reading, Lcars::Point(WidgetTree, SlonkProse::Marked(Text, Names), Color), 2.f, 6.f); }

void ULcarsBrowser::PutText(const FString& Text, bool bLead)
{
	for (const SlonkProse::FBlock& B : SlonkProse::Blocks(Text)) { if (B.bPoint) { PutPoint(B.Text); } else if (bLead) { PutLead(B.Text); bLead = false; } else { PutPara(B.Text); } }
}

void ULcarsBrowser::PutLog(const TArray<FString>& Log, bool bNewestFirst)
{
	TArray<SlonkProse::FEntry> Entries = SlonkProse::Entries(Log);
	if (bNewestFirst) { Algo::Reverse(Entries); }
	for (int32 i = 0; i < Entries.Num(); ++i) { Put(Reading, Lcars::Entry(WidgetTree, Entries[i], Names, i == Entries.Num() - 1)); }
}

void ULcarsBrowser::PutFact(const FString& Label, const FString& Value, bool bFigure, const FLinearColor& Color)
{
	Put(Aside, Lcars::MakeText(WidgetTree, Label, 13.f, Lcars::Dim, false, true), 12.f, 0.f);
	if (bFigure) { UTextBlock* T = Lcars::MakeText(WidgetTree, Value, 21.f, Color, false, true); T->SetAutoWrapText(true); Put(Aside, T); }
	else { PutPara(Value, Lcars::Ink, Aside, 14.5f); }
}
