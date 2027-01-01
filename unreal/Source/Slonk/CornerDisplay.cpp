// Slonk - the corner display.
#include "CornerDisplay.h"
#include "SectorSchematic.h"
#include "FlightDisplay.h"
#include "LcarsPanel.h"
#include "LcarsTheme.h"
#include "LcarsWidgets.h"
#include "SlonkUIRoot.h"
#include "StarshipHUD.h"
#include "StarshipPawn.h"
#include "StarshipPlayerController.h"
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

namespace SlonkCorner
{
	const TCHAR* TabName(ECornerTab T)
	{
		static const TCHAR* const Names[] = { TEXT("Map"), TEXT("Tactical"), TEXT("Systems"), TEXT("Comms"), TEXT("Science"), TEXT("Mission") };
		return Names[FMath::Clamp((int32)T, 0, (int32)ECornerTab::Count - 1)];
	}
	const TCHAR* TabWords(ECornerTab T)
	{
		static const TCHAR* const Words[] = { TEXT("map|system map"), TEXT("tactical|weapons|shields|contacts"), TEXT("systems|damage|power|ships systems"), TEXT("comms|communications|channel"), TEXT("science|sensors|scanner"), TEXT("mission|objective|orders") };
		return Words[FMath::Clamp((int32)T, 0, (int32)ECornerTab::Count - 1)];
	}
}

FLinearColor SlonkCorner::TabColor(ECornerTab T)
{
	static const FLinearColor C[] = { Lcars::Tan, Lcars::Salmon, Lcars::Peach, Lcars::Sky, Lcars::Lilac, Lcars::Gold }; return C[FMath::Clamp((int32)T, 0, (int32)ECornerTab::Count - 1)];
}

void FCornerTurn::Tick(float Dt, uint32 Needs, bool bByItself, uint32 Fresh)
{
	const uint32 New = Needs & (~Last | Fresh); Last = Needs;
	Hold = FMath::Max(Hold - Dt, 0.f);
	// (What came up while the captain was busy with something picked is left to its light on the tab: it does not come up late. But
	// somebody else is another matter.)
	Asked &= Needs & ~Fresh; if (Hold > 0.f) { Asked |= New; }
	const uint32 Open = bByItself ? Needs & ~Asked : 0;
	// The newest of them; and when what is up is over, whichever is still open, or home again after a little.
	for (int32 t = 0; t < (int32)ECornerTab::Count; ++t) { if (Open & New & (1u << t)) { Shown = (ECornerTab)t; Leaving = 0.f; } }
	if (!IsCalled()) { if (Hold <= 0.f && Open && !(Open & Bit(Home))) { Shown = (ECornerTab)FMath::CountTrailingZeros(Open); Leaving = 0.f; } return; }
	if (Open & Bit(Shown)) { Leaving = 0.f; return; }
	Leaving += Dt;
	if (Leaving < LingerSeconds) { return; }
	Leaving = 0.f; Shown = Open ? (ECornerTab)FMath::CountTrailingZeros(Open) : Home;
}

TArray<AActor*> FCornerPlaces::Settle(ECornerTab For, const TArray<FWho>& Likeliest, int32 Room)
{
	Turn(For);
	// Where each of them stands in the list of the likeliest, for every row that there was.
	TArray<int32> At; TArray<bool> bIn; bIn.Init(false, Likeliest.Num()); int32 Here = 0; const int32 Most = FMath::Clamp(Room, 0, Likeliest.Num());
	for (const TWeakObjectPtr<AActor>& Was : In) { const AActor* A = Was.Get(); const int32 i = A ? Likeliest.IndexOfByPredicate([A](const FWho& X) { return X.A == A; }) : INDEX_NONE; At.Add(i); if (i != INDEX_NONE) { bIn[i] = true; ++Here; } }
	auto Least = [&] { int32 p = 0; for (int32 k = 1; k < At.Num(); ++k) { if (At[k] > At[p]) { p = k; } } return p; };
	auto Put = [&](int32 p, int32 i) { if (At[p] != INDEX_NONE) { bIn[At[p]] = false; --Here; } At[p] = i; if (i != INDEX_NONE) { bIn[i] = true; ++Here; } };
	while (Here > Most) { Put(Least(), INDEX_NONE); }
	for (int32 p = 0; p < At.Num() && Here < Most; ++p) { if (At[p] == INDEX_NONE) { Put(p, bIn.Find(false)); } }
	while (Here < Most) { Put(At.Add(INDEX_NONE), bIn.Find(false)); }
	// Somebody who matters more than the least of them. (Half as far off, and not only nearer: two that keep abreast would change places for ever.)
	for (int32 i = bIn.Find(false); Most > 0 && i != INDEX_NONE; i = bIn.Find(false))
	{
		const int32 p = Least(); const FWho& New = Likeliest[i]; const FWho& Old = Likeliest[At[p]];
		if (i > At[p] || !(New.Rank < Old.Rank || (New.Rank == Old.Rank && New.Far < Old.Far * 0.5))) { break; }
		Put(p, i);
	}
	TArray<AActor*> Out; In.Reset(); for (const int32 i : At) { if (i != INDEX_NONE) { Out.Add(Likeliest[i].A); In.Add(Likeliest[i].A); } }
	return Out;
}

// ---------------------------------------------------------------------------------------------------------------------
// The display

FString FCornerReadout::Shape() const
{
	FString S = FString::Printf(TEXT("%d%d%d%d"), bUp ? 1 : 0, bTabs ? 1 : 0, (int32)Tab, bDrawn ? 1 : 0);
	for (const FCornerRow& R : Rows)
	{
		S += FString::Printf(TEXT("|%d%s"), R.Lines, R.bProse ? TEXT("p") : TEXT(""));
		// (What a button is called and does is its shape; a line that is only read may say another thing.)
		for (const FCornerCell& C : R.Cells) { S += FString::Printf(TEXT("/%s,%u,%g,%g,%u,%g,%d"), *C.Order.Id.ToString(), GetTypeHash(C.Order.Of), C.Order.A, C.Order.B, GetTypeHash(C.Thing), C.Weight, C.Bar >= 0.f ? 1 : 0); if (C.IsButton()) { S += C.Text; } }
	}
	return S;
}

namespace CornerFace
{
	static constexpr float Between = 3.f, TextSize = 12.f;
	static constexpr float RowH = (UFlightDisplay::MapH - Between * (SlonkCorner::Rows - 1)) / SlonkCorner::Rows;
	static FLinearColor TabColor(int32 t) { return SlonkCorner::TabColor((ECornerTab)t); }
	static void Say(UTextBlock* T, const FString& Text) { if (T && T->GetText().ToString() != Text) { T->SetText(FText::FromString(Text)); } }
	static FLinearColor Clear(const FLinearColor& C, float A) { return FLinearColor(C.R, C.G, C.B, A); }
}

bool UCornerDisplay::Initialize()
{
	using namespace Lcars; using namespace CornerFace;
	const bool bFirst = Super::Initialize();
	if (!bFirst || !WidgetTree || WidgetTree->RootWidget || HasAnyFlags(RF_ClassDefaultObject)) { return bFirst; }
	// (The widget itself is always there: one that is put away has no tick, and would never come back. What is put away is all that is in it.)
	SetVisibility(ESlateVisibility::SelfHitTestInvisible); SetIsFocusable(false);
	Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("Root")); WidgetTree->RootWidget = Root;
	Root->SetVisibility(ESlateVisibility::Collapsed);
	auto Place = [this](UWidget* W, float FromRight)
	{
		if (UCanvasPanelSlot* S = Root->AddChildToCanvas(W)) { S->SetAnchors(FAnchors(1.f, 1.f)); S->SetAlignment(FVector2D(1.0, 1.0)); S->SetAutoSize(true); S->SetPosition(FVector2D(-FromRight, -UFlightDisplay::MapEdge)); }
	};
	const int32 Tabs = (int32)ECornerTab::Count; const float TabH = (UFlightDisplay::MapH - 4.f * (Tabs - 1)) / Tabs;
	UVerticalBox* Side = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	for (int32 t = 0; t < Tabs; ++t)
	{
		// (Not among the rows' buttons: they are made anew as the rows are, and these stay.)
		ULcarsButton* B = WidgetTree->ConstructWidget<ULcarsButton>(ULcarsButton::StaticClass());
		ULcarsButtonBinding* To = NewObject<ULcarsButtonBinding>(this); To->Label = SlonkCorner::TabName((ECornerTab)t); To->Button = B; TabBound.Add(To);
		To->Fn = [this, t]() { if (AStarshipHUD* H = Hud()) { H->PickTab((ECornerTab)t); Renew(); } };
		B->OnClicked.AddDynamic(To, &ULcarsButtonBinding::Fire);
		const FVector4 Radii(0.f, 0.f, t == Tabs - 1 ? 18.f : 0.f, 0.f);
		B->Wear(FLinearColor::Transparent, Radii);
		UBorder* Block = MakeBlock(WidgetTree, TabColor(t), Radii); Block->SetPadding(FMargin(8.f, 0.f, 9.f, 3.f)); Block->SetVerticalAlignment(VAlign_Bottom); Block->SetHorizontalAlignment(HAlign_Right);
		B->Label = MakeText(WidgetTree, SlonkCorner::TabName((ECornerTab)t), 12.5f, Black, true, true); Block->AddChild(B->Label);
		if (UButtonSlot* S = Cast<UButtonSlot>(B->AddChild(Block))) { S->SetPadding(FMargin(0.f)); S->SetHorizontalAlignment(HAlign_Fill); S->SetVerticalAlignment(VAlign_Fill); }
		B->SetSkin(Block, TabColor(t), Brighter(TabColor(t))); TabButtons.Add(B); TabBlocks.Add(Block);
		if (UVerticalBoxSlot* S = Side->AddChildToVerticalBox(Sized(B, UFlightDisplay::TabsW, TabH))) { S->SetPadding(FMargin(0.f, t ? 4.f : 0.f, 0.f, 0.f)); }
	}
	Rail = Sized(Side, UFlightDisplay::TabsW, UFlightDisplay::MapH); Place(Rail, UFlightDisplay::MapEdge);
	Body = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	// (The one or the other: what is drawn takes the mouse where it is, and does itself what is clicked on it.)
	Picture = WidgetTree->ConstructWidget<UOkudaPicture>(UOkudaPicture::StaticClass()); Picture->SetVisibility(ESlateVisibility::Collapsed);
	Picture->OnTouch = [this](int32 i) { const TSharedPtr<const FCornerReadout> On = Painted; if (On && On->Things.IsValidIndex(i)) { Touched(On->Things[i]); } };
	Picture->Draw([this](FOkudaInk& On) { Painted = Up; if (Up) { SlonkCorner::Paint(On, *Up, Ship()); } });
	UOverlay* Both = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass()); for (UWidget* W : { (UWidget*)Body, (UWidget*)Picture }) { if (UOverlaySlot* S = Both->AddChildToOverlay(W)) { S->SetHorizontalAlignment(HAlign_Fill); S->SetVerticalAlignment(VAlign_Fill); } }
	Face = Sized(Both, UFlightDisplay::MapW, UFlightDisplay::MapH); Place(Face, UFlightDisplay::MapEdge + UFlightDisplay::TabsW + UFlightDisplay::TabsGap);
	Diagram=WidgetTree->ConstructWidget<USectorSchematic>();
	Diagram->SetVisibility(ESlateVisibility::Collapsed);
	if (auto* SlotOnCanvas=Root->AddChildToCanvas(Diagram))
	{
		SlotOnCanvas->SetAnchors(FAnchors(1.f,1.f));
		SlotOnCanvas->SetAlignment(FVector2D(1.,1.));
		SlotOnCanvas->SetPosition(FVector2D(-UFlightDisplay::MapEdge,-USectorSchematic::Bottom));
		SlotOnCanvas->SetSize(FVector2D(USectorSchematic::Width,USectorSchematic::Height));
	}
	return bFirst;
}

bool UCornerDisplay::IsShown() const { return Root && Root->GetVisibility() != ESlateVisibility::Collapsed; }
const UWidget* UCornerDisplay::RailWidget() const { return Rail; }
const UWidget* UCornerDisplay::FaceWidget() const { return Face; }

bool UCornerDisplay::IsHeld() const { bool bHeld = false; EachButton([&bHeld](ULcarsButton& B, const FString&) { bHeld |= B.IsPressed(); }); return bHeld || (Picture && Picture->IsHeld()); }

void UCornerDisplay::Touched(const FCornerCell& C)
{
	AStarshipPawn* S = Ship(); if (!S || C.bDull) { return; }
	if (!C.Order.Id.IsNone()) { SlonkOrders::Give(*S, C.Order); } else if (AStarshipPlayerController* PC = Player()) { PC->OpenListOf(C.Thing.Get()); }
	Renew();
}

void UCornerDisplay::Show(const FCornerReadout& Now)
{
	const ESlateVisibility Vis = Now.bUp && (Now.bTabs || Now.bDrawn) ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed;
	if (Root->GetVisibility() != Vis) { Root->SetVisibility(Vis); }
	Diagram->Observe(Now.bUp && Now.bTabs && Now.Tab==ECornerTab::Tactical ? Cast<AStarshipPawn>(GetOwningPlayerPawn()) : nullptr);
	Calls = Now.Calls;
	if (Vis == ESlateVisibility::Collapsed) { Picture->Forget(); Up.Reset(); return; }
	const FString Its = Now.Shape();
	if (Its != Shape)
	{
		// (Between the button going down and coming up nothing is changed: the click would be lost, or be another's.)
		if (IsHeld()) { return; }
		if (Now.Tab != Tab) { Age = 0.f; }
		Shape = Its; Tab = Now.Tab; Build(Now);
	}
	if (!Now.bDrawn) { Up.Reset(); Dress(Now); } else if (!Picture->IsHeld()) { Up = MakeShared<FCornerReadout>(Now); }
	for (int32 t = 0; t < TabButtons.Num(); ++t)
	{
		// The one that is up is lit, and the others are dull beside it.
		const FLinearColor C = CornerFace::TabColor(t), Is = t == (int32)Tab ? C : FLinearColor(C.R * 0.42f, C.G * 0.42f, C.B * 0.42f, 1.f);
		TabButtons[t]->SetSkin(TabBlocks[t], Is, Lcars::Brighter(Is));
	}
}

void UCornerDisplay::Build(const FCornerReadout& Now)
{
	using namespace Lcars; using namespace CornerFace;
	// (The plain face is broader than the others, and is set smaller for it: the cells are as wide as they are.)
	const float Type = GetTypeface() == ELcarsTypeface::Standard ? 10.f : TextSize;
	++Built; Body->ClearChildren(); Cells.Reset(); DropButtons();
	Face->SetVisibility(Now.Tab == ECornerTab::Map && !Now.bDrawn ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
	// (The map is clicked through: what is on it is among the marks of the view.)
	Picture->Forget(); Picture->SetVisibility(!Now.bDrawn ? ESlateVisibility::Collapsed : Now.Tab == ECornerTab::Map ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Visible);
	Rail->SetVisibility(Now.bTabs ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed); if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(Face->Slot)) { S->SetPosition(FVector2D(-(UFlightDisplay::MapEdge + UFlightDisplay::MapIn(Now.bTabs)), -UFlightDisplay::MapEdge)); }
	if (Now.bDrawn) { return; }
	AStarshipPawn* Us = Ship(); int32 Used = 0;
	for (const FCornerRow& R : Now.Rows)
	{
		if (Used + R.Lines > SlonkCorner::Rows) { break; }
		const float H = RowH * R.Lines + Between * (R.Lines - 1);
		float All = 0.f; for (const FCornerCell& C : R.Cells) { All += C.Weight; }
		const float Room = UFlightDisplay::MapW - Between * FMath::Max(R.Cells.Num() - 1, 0);
		UHorizontalBox* Line = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		for (int32 c = 0; c < R.Cells.Num(); ++c)
		{
			const FCornerCell& C = R.Cells[c]; FCellW W; W.Width = Room * C.Weight / FMath::Max(All, 0.01f);
			W.Ground = MakeBlock(WidgetTree, Clear(Panel, 0.72f), NoRadii);
			UOverlay* Over = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass());
			UHorizontalBox* Said = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
			W.Text = MakeText(WidgetTree, FString(), R.bProse ? TextSize + 0.5f : Type, Ink, false, !R.bProse); Cut(W.Text);
			if (R.bProse) { W.Text->SetAutoWrapText(false); W.Text->SetWrapTextAt(W.Width - 20.f); W.Text->SetTextOverflowPolicy(ETextOverflowPolicy::MultilineEllipsis); }
			W.Value = MakeText(WidgetTree, FString(), Type, Ink, false, true);
			if (UHorizontalBoxSlot* S = Said->AddChildToHorizontalBox(W.Text)) { S->SetSize(FSlateChildSize(ESlateSizeRule::Fill)); S->SetVerticalAlignment(R.bProse ? VAlign_Fill : VAlign_Center); }
			if (UHorizontalBoxSlot* S = Said->AddChildToHorizontalBox(W.Value)) { S->SetPadding(FMargin(6.f, 0.f, 0.f, 0.f)); S->SetVerticalAlignment(VAlign_Center); }
			const float Side = W.Width < 60.f ? 5.f : W.Width < 90.f ? 7.f : 9.f;
			if (UOverlaySlot* S = Over->AddChildToOverlay(Said)) { S->SetHorizontalAlignment(HAlign_Fill); S->SetVerticalAlignment(VAlign_Fill); S->SetPadding(FMargin(Side, R.bProse ? 4.f : 0.f, Side, C.Bar >= 0.f || R.bProse ? 4.f : 1.f)); }
			if (C.Bar >= 0.f)
			{
				W.FillInk = MakeBlock(WidgetTree, C.Color, NoRadii); W.Fill = Sized(W.FillInk, 1.f, 3.f);
				if (UOverlaySlot* S = Over->AddChildToOverlay(W.Fill)) { S->SetHorizontalAlignment(HAlign_Left); S->SetVerticalAlignment(VAlign_Bottom); }
			}
			W.Ground->SetPadding(FMargin(0.f)); W.Ground->AddChild(Over);
			UWidget* Whole = W.Ground;
			if (C.IsButton())
			{
				const SlonkOrders::FOrder Order = C.Order; const TWeakObjectPtr<AActor> Thing = C.Thing;
				ULcarsButton* B = MakeButton(!Order.Id.IsNone() && Us ? SlonkOrders::Say(*Us, Order) : C.Text, [this, Order, Thing]()
				{
					AStarshipPawn* S = Ship(); if (!S) { return; }
					if (!Order.Id.IsNone()) { SlonkOrders::Give(*S, Order); }
					else if (AStarshipPlayerController* PC = Player()) { PC->OpenListOf(Thing.Get()); }
					Renew();
				});
				B->Wear(FLinearColor::Transparent, NoRadii);
				if (UButtonSlot* S = Cast<UButtonSlot>(B->AddChild(W.Ground))) { S->SetPadding(FMargin(0.f)); S->SetHorizontalAlignment(HAlign_Fill); S->SetVerticalAlignment(VAlign_Fill); }
				B->SetSkin(W.Ground, Clear(Well, 0.92f), WellOver); B->Label = W.Text; W.Button = B; Whole = B;
			}
			if (UHorizontalBoxSlot* S = Line->AddChildToHorizontalBox(Sized(Whole, W.Width, H))) { S->SetPadding(FMargin(c ? Between : 0.f, 0.f, 0.f, 0.f)); }
			Cells.Add(W);
		}
		if (UVerticalBoxSlot* S = Body->AddChildToVerticalBox(Sized(Line, UFlightDisplay::MapW, H))) { S->SetPadding(FMargin(0.f, Used ? Between : 0.f, 0.f, 0.f)); }
		Used += R.Lines;
	}
	// (Under the last of them the ground goes on to the foot, so that the display is one piece.)
	if (Used < SlonkCorner::Rows && Used > 0)
	{
		const int32 Left = SlonkCorner::Rows - Used;
		if (UVerticalBoxSlot* S = Body->AddChildToVerticalBox(Sized(MakeBlock(WidgetTree, Clear(Panel, 0.72f), NoRadii), UFlightDisplay::MapW, RowH * Left + Between * (Left - 1)))) { S->SetPadding(FMargin(0.f, Between, 0.f, 0.f)); }
	}
}

void UCornerDisplay::Dress(const FCornerReadout& Now)
{
	using namespace Lcars; using namespace CornerFace;
	int32 i = 0;
	for (const FCornerRow& R : Now.Rows) { for (const FCornerCell& C : R.Cells)
	{
		if (!Cells.IsValidIndex(i)) { return; }
		FCellW& W = Cells[i++];
		Say(W.Text, R.bProse ? C.Text : C.Text.ToUpper()); Say(W.Value, C.Value);
		const ESlateVisibility Figure = C.Value.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible; if (W.Value->GetVisibility() != Figure) { W.Value->SetVisibility(Figure); }
		W.Text->SetColorAndOpacity(C.bLit ? Orange : C.bDull ? Dim : C.IsButton() ? Ink : C.Value.IsEmpty() && C.Bar < 0.f ? C.Color : Dim); W.Value->SetColorAndOpacity(C.bDull ? Dim : C.Color);
		if (W.Fill) { W.Fill->SetWidthOverride(FMath::Max(W.Width * FMath::Clamp(C.Bar, 0.f, 1.f), 0.01f)); W.FillInk->SetBrushColor(C.Color); }
		if (ULcarsButton* B = W.Button.Get())
		{
			if (B->GetIsEnabled() == C.bDull) { B->SetIsEnabled(!C.bDull); }
			if (W.bLit != C.bLit) { W.bLit = C.bLit; B->SetSkin(W.Ground, C.bLit ? WellOn : Clear(Well, 0.92f), WellOver); }
		}
	} }
}

void UCornerDisplay::EachText(TFunctionRef<void(const UTextBlock&, const UTextBlock*, float, const UWidget&)> Do) const { for (const FCellW& W : Cells) { Do(*W.Text, W.Value, W.Width, *W.Ground); } }

void UCornerDisplay::Advance(float Dt)
{
	if (!IsShown()) { return; }
	const float Full = Lcars::Lasts(0.2f); Age += Dt; const float T = Full <= 0.f ? 1.f : Lcars::Ease(Age / Full);
	Face->SetRenderOpacity(T); Face->SetRenderTranslation(FVector2D(14.f * (1.f - T), 0.f));
	// A tab that has something to say comes and goes (with no motion wanted it is simply bright).
	const float Beat = Lcars::Lasts(1.f) <= 0.f ? 1.f : 0.5f + 0.5f * (float)FMath::Sin(FApp::GetCurrentTime() * 5.0);
	for (int32 t = 0; t < TabButtons.Num(); ++t)
	{
		TabButtons[t]->Advance(Dt);
		if (t != (int32)Tab && (Calls & (1u << t))) { const FLinearColor C = CornerFace::TabColor(t); TabBlocks[t]->SetBrushColor(FMath::Lerp(FLinearColor(C.R * 0.42f, C.G * 0.42f, C.B * 0.42f, 1.f), C, Beat)); }
	}
	AdvanceButtons(Dt);
}

void UCornerDisplay::NativeTick(const FGeometry& Geometry, float Dt)
{
	Super::NativeTick(Geometry, Dt);
	const AStarshipPlayerController* PC = Player(); AStarshipHUD* H = Hud(); const USlonkUIRoot* UI = PC ? PC->GetUIRoot() : nullptr;
	if (H && FApp::GetCurrentTime() >= NextRead)
	{
		NextRead = FApp::GetCurrentTime() + 0.15;
		// (Under a panel there is nothing of it, nor while the game is got ready; in the tests there is a ship and no interface.)
		FCornerReadout Now; if (H->ShowsFlight() && !H->IsLoading() && (UI ? !UI->IsMenuOpen() : StandInShip.IsValid())) { H->ReadCorner(Now); }
		Show(Now);
	}
	Advance((float)FMath::Min(FApp::GetDeltaTime(), 0.1));
}
