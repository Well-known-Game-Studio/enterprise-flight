// Slonk - the mouse as a pointer.
#include "PointerLayer.h"
#include "CloakContact.h"
#include "ContactWatch.h"
#include "LcarsPanel.h"
#include "LcarsTheme.h"
#include "LcarsWidgets.h"
#include "PlanetBody.h"
#include "SpaceVessel.h"
#include "StarshipHUD.h"
#include "StarshipPawn.h"
#include "StarshipPlayerController.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/BorderSlot.h"
#include "Components/ButtonSlot.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Application/SlateUser.h"

// ---------------------------------------------------------------------------------------------------------------------
// What the parts with buttons have in common

ULcarsButton* UOrderWidget::MakeButton(const FString& Name, TFunction<void()> OnClick)
{
	ULcarsButton* B = WidgetTree->ConstructWidget<ULcarsButton>(ULcarsButton::StaticClass());
	ULcarsButtonBinding* To = NewObject<ULcarsButtonBinding>(this); To->Fn = MoveTemp(OnClick); To->Label = Name; To->Button = B; Bound.Add(To);
	B->OnClicked.AddDynamic(To, &ULcarsButtonBinding::Fire);
	return B;
}

void UOrderWidget::DropButtons()
{
	for (ULcarsButtonBinding* B : Bound) { if (B && B->Button.IsValid()) { B->Button->OnClicked.RemoveDynamic(B, &ULcarsButtonBinding::Fire); } }
	Bound.Reset();
}

void UOrderWidget::AdvanceButtons(float Dt) { for (ULcarsButtonBinding* B : Bound) { if (ULcarsButton* L = B ? Cast<ULcarsButton>(B->Button.Get()) : nullptr) { L->Advance(Dt); } } }

void UOrderWidget::EachButton(TFunctionRef<void(ULcarsButton&, const FString&)> Do) const { for (const ULcarsButtonBinding* B : Bound) { if (ULcarsButton* L = B ? Cast<ULcarsButton>(B->Button.Get()) : nullptr) { Do(*L, B->Label); } } }

bool UOrderWidget::PressNamed(const FString& Name)
{
	for (ULcarsButtonBinding* B : TArray<ULcarsButtonBinding*>(ObjectPtrDecay(Bound))) { if (B && B->Button.IsValid() && B->Button->GetIsEnabled() && B->Label.Equals(Name, ESearchCase::IgnoreCase)) { B->Fire(); return true; } }
	return false;
}

USizeBox* UOrderWidget::Sized(UWidget* In, float W, float H)
{
	USizeBox* B = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	if (W > 0.f) { B->SetWidthOverride(W); }
	if (H > 0.f) { B->SetHeightOverride(H); }
	if (In) { B->AddChild(In); }
	return B;
}

AStarshipPlayerController* UOrderWidget::Player() const { return Cast<AStarshipPlayerController>(GetOwningPlayer()); }
TWeakObjectPtr<AStarshipPawn> UOrderWidget::StandInShip;
AStarshipPawn* UOrderWidget::Ship() const { const AStarshipPlayerController* PC = Player(); return PC ? Cast<AStarshipPawn>(PC->GetPawn()) : StandInShip.Get(); }
AStarshipHUD* UOrderWidget::Hud() const { const AStarshipPlayerController* PC = Player(); return PC ? Cast<AStarshipHUD>(PC->GetHUD()) : StandInShip.IsValid() ? StandInShip->PlayerHUD() : nullptr; }

// ---------------------------------------------------------------------------------------------------------------------
// The pane

bool UPointerLayer::Initialize()
{
	const bool bFirst = Super::Initialize();
	if (bFirst && WidgetTree && !WidgetTree->RootWidget && !HasAnyFlags(RF_ClassDefaultObject))
	{
		WidgetTree->RootWidget = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("Root"));
		SetIsFocusable(false); SetTaking(false);
	}
	return bFirst;
}

void UPointerLayer::SetTaking(bool bTake) { const ESlateVisibility V = bTake ? ESlateVisibility::Visible : ESlateVisibility::Collapsed; if (GetVisibility() != V) { SetVisibility(V); } }

AStarshipPlayerController* UPointerLayer::Player() const
{
	if (AStarshipPlayerController* PC = Cast<AStarshipPlayerController>(GetOwningPlayer())) { return PC; }
	return UOrderWidget::StandInShip.IsValid() ? Cast<AStarshipPlayerController>(UOrderWidget::StandInShip->GetController()) : nullptr;
}

FVector2D UPointerLayer::At(const FGeometry& G, const FPointerEvent& E) const { return FVector2D(G.AbsoluteToLocal(E.GetScreenSpacePosition())) * G.Scale; }

FReply UPointerLayer::NativeOnMouseButtonDown(const FGeometry& G, const FPointerEvent& E) { return Pressed(G, E, false); }

FReply UPointerLayer::Pressed(const FGeometry& G, const FPointerEvent& E, bool bAgain)
{
	AStarshipPlayerController* PC = Player(); if (!PC) { return FReply::Unhandled(); }
	const bool bWas = PC->IsPointerHeld(), bOurs = HasMouseCapture(); PC->PointerPress(E.GetEffectingButton(), At(G, E), bAgain); bTakenAgain = false;
	// Held to steer or to look, it is the way it goes that counts and not where it is: it stands still, out of sight.
	if (PC->IsPointerHeld() && !bWas)
	{
		const FVector2D On(E.GetScreenSpacePosition()); Stood = FIntPoint(FMath::RoundToInt32(On.X), FMath::RoundToInt32(On.Y));
		bTakenAgain = bOurs; return FReply::Handled().UseHighPrecisionMouseMovement(TakeWidget());
	}
	// (What is ours is not taken again: Slate would first tell us that it is lost, and whatever is held would be let go.)
	return bOurs ? FReply::Handled() : FReply::Handled().CaptureMouse(TakeWidget());
}

FReply UPointerLayer::NativeOnMouseButtonUp(const FGeometry& G, const FPointerEvent& E)
{
	AStarshipPlayerController* PC = Player(); if (!PC) { return FReply::Unhandled(); }
	const bool bWas = PC->IsPointerHeld(); PC->PointerRelease(E.GetEffectingButton(), At(G, E)); bTakenAgain = false;
	// No longer held, it is a pointer again, and where it was; whatever other button is still down is let go of with it.
	if (bWas && !PC->IsPointerHeld())
	{
		FReply R = FReply::Handled().ReleaseMouseCapture(); if (Stood) { R.SetMousePos(*Stood); } Stood.Reset(); return R;
	}
	const bool bAny = E.IsMouseButtonDown(EKeys::LeftMouseButton) || E.IsMouseButtonDown(EKeys::RightMouseButton) || E.IsMouseButtonDown(EKeys::MiddleMouseButton);
	return bAny ? FReply::Handled() : FReply::Handled().ReleaseMouseCapture();
}

FReply UPointerLayer::NativeOnMouseMove(const FGeometry& G, const FPointerEvent& E)
{
	AStarshipPlayerController* PC = Player(); if (!PC) { return FReply::Unhandled(); }
	bTakenAgain = false; PC->PointerMove(At(G, E), FVector2D(E.GetCursorDelta())); return FReply::Handled();
}

FReply UPointerLayer::NativeOnMouseWheel(const FGeometry& G, const FPointerEvent& E)
{
	AStarshipPlayerController* PC = Player(); if (!PC) { return FReply::Unhandled(); }
	PC->PointerWheel(E.GetWheelDelta()); return FReply::Handled();
}

void UPointerLayer::NativeOnMouseLeave(const FPointerEvent& E) { Super::NativeOnMouseLeave(E); if (AStarshipPlayerController* PC = Player()) { PC->PointerGone(); } }
void UPointerLayer::NativeOnMouseCaptureLost(const FCaptureLostEvent& E)
{
	Super::NativeOnMouseCaptureLost(E); if (bTakenAgain) { bTakenAgain = false; return; }
	if (AStarshipPlayerController* PC = Player()) { PC->PointerLetGo(); }
	// (A panel has opened over it. Gone to another program, the pointer is that one's.)
	FSlateApplication& App = FSlateApplication::Get(); const TSharedPtr<FSlateUser> User = App.GetUser(E.UserIndex);
	if (Stood && User && App.IsActive()) { User->SetCursorPosition(FVector2D(*Stood)); }
	Stood.Reset();
}

FCursorReply UPointerLayer::NativeOnCursorQuery(const FGeometry& G, const FPointerEvent& E)
{
	const AStarshipPlayerController* PC = Player(); if (!PC) { return FCursorReply::Unhandled(); }
	return FCursorReply::Cursor(PC->IsPointerHeld() ? EMouseCursor::None : PC->GetPointed() || PC->DoesGlassTake() ? EMouseCursor::Hand : EMouseCursor::Default);
}

// ---------------------------------------------------------------------------------------------------------------------
// The list

bool UOrderList::Initialize()
{
	using namespace Lcars;
	const bool bFirst = Super::Initialize();
	if (!bFirst || !WidgetTree || WidgetTree->RootWidget || HasAnyFlags(RF_ClassDefaultObject)) { return bFirst; }
	SetVisibility(ESlateVisibility::Collapsed); SetIsFocusable(false);
	Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("Root")); WidgetTree->RootWidget = Root;
	Root->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	UVerticalBox* All = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	{
		UBorder* Head = MakeBlock(WidgetTree, Orange, FVector4(17.f, 17.f, 0.f, 0.f)); Head->SetPadding(FMargin(16.f, 3.f, 14.f, 4.f));
		UHorizontalBox* Line = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		Title = MakeText(WidgetTree, FString(), 15.f, Black, true, true); Cut(Title);
		Range = MakeText(WidgetTree, FString(), 12.5f, Black, false, true);
		if (UHorizontalBoxSlot* S = Line->AddChildToHorizontalBox(Title)) { S->SetSize(FSlateChildSize(ESlateSizeRule::Fill)); S->SetVerticalAlignment(VAlign_Center); }
		if (UHorizontalBoxSlot* S = Line->AddChildToHorizontalBox(Range)) { S->SetPadding(FMargin(10.f, 0.f, 0.f, 0.f)); S->SetVerticalAlignment(VAlign_Center); }
		Head->AddChild(Line); Head->SetVerticalAlignment(VAlign_Center);
		All->AddChildToVerticalBox(Sized(Head, 0.f, 34.f));
	}
	Rows = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass()); All->AddChildToVerticalBox(Rows);
	Card = Sized(All, Width, 0.f);
	if (UCanvasPanelSlot* S = Root->AddChildToCanvas(Card)) { S->SetAutoSize(true); }
	return bFirst;
}

void UOrderList::Open(AActor* InThing, const FString& InTitle, const TArray<SlonkOrders::FOrder>& InOrders, const FVector2D& Place, bool bToTheLeft)
{
	using namespace Lcars;
	AStarshipPawn* Us = Ship(); if (!Us || InOrders.Num() == 0) { Shut(); return; }
	Thing = InThing; bOfThing = InThing != nullptr; bQuestion = false; Orders = InOrders; bUp = true; Look = 0.f; Age = 0.f;
	Title->SetText(FText::FromString(InTitle.ToUpper()));
	Rows->ClearChildren(); RowButtons.Reset(); DropButtons();
	for (int32 i = 0; i < Orders.Num(); ++i)
	{
		const FString Its = SlonkOrders::Short(*Us, Orders[i]); const bool bLast = i == Orders.Num() - 1;
		ULcarsButton* B = MakeButton(Its, [this, i]()
		{
			AStarshipPawn* S = Ship(); if (!S || !Orders.IsValidIndex(i)) { return; }
			const SlonkOrders::FOrder O = Orders[i]; Shut(); SlonkOrders::Give(*S, O);
		});
		const FVector4 Radii(0.f, 0.f, bLast ? 12.f : 0.f, bLast ? 12.f : 0.f);
		// (What fires a weapon is told from the rest by its colour.)
		const FLinearColor Mark = Orders[i].Id.ToString().StartsWith(TEXT("weapons.")) ? Salmon : i % 2 ? Lilac : Periwinkle;
		B->Wear(FLinearColor::Transparent, Radii);
		UHorizontalBox* Line = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		if (UHorizontalBoxSlot* S = Line->AddChildToHorizontalBox(Sized(MakeBlock(WidgetTree, Mark, bLast ? FVector4(0.f, 0.f, 0.f, 12.f) : NoRadii), 14.f, 0.f))) { S->SetVerticalAlignment(VAlign_Fill); }
		UBorder* Face = MakeBlock(WidgetTree, Well, bLast ? FVector4(0.f, 0.f, 12.f, 0.f) : NoRadii); Face->SetPadding(FMargin(12.f, 0.f, 12.f, 1.f)); Face->SetVerticalAlignment(VAlign_Center);
		B->Label = MakeText(WidgetTree, Its, 15.f, Ink, false, false); Cut(B->Label); Face->AddChild(B->Label);
		if (UHorizontalBoxSlot* S = Line->AddChildToHorizontalBox(Face)) { S->SetSize(FSlateChildSize(ESlateSizeRule::Fill)); S->SetVerticalAlignment(VAlign_Fill); S->SetPadding(FMargin(3.f, 0.f, 0.f, 0.f)); }
		if (UButtonSlot* S = Cast<UButtonSlot>(B->AddChild(Line))) { S->SetPadding(FMargin(0.f)); S->SetHorizontalAlignment(HAlign_Fill); S->SetVerticalAlignment(VAlign_Fill); }
		B->SetSkin(Face, FLinearColor(Well.R, Well.G, Well.B, 0.94f), WellOver);
		RowButtons.Add(B);
		if (UVerticalBoxSlot* S = Rows->AddChildToVerticalBox(Sized(B, 0.f, RowHeight))) { S->SetPadding(FMargin(0.f, 3.f, 0.f, 0.f)); }
	}
	Refresh();
	// Beside the place, to the right of it and down; the other way where the window ends.
	const FVector2D Size(Width, 34.f + Orders.Num() * (RowHeight + 3.f)); FVector2D Window(1920.0, 1080.0);
	if (const AStarshipHUD* H = Hud()) { Window = H->WindowUnits(); }
	FVector2D P = Place + FVector2D(18.0, -12.0);
	if (bToTheLeft || P.X + Size.X > Window.X - 12.0) { P.X = Place.X - 18.0 - Size.X; }
	P.X = FMath::Clamp(P.X, 12.0, FMath::Max(Window.X - Size.X - 12.0, 12.0)); P.Y = FMath::Clamp(P.Y, 12.0, FMath::Max(Window.Y - Size.Y - 12.0, 12.0));
	if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(Card->Slot)) { S->SetPosition(P); }
	SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	Advance(0.f);
}

void UOrderList::Shut() { if (!bUp) { return; } bUp = false; Thing = nullptr; SetVisibility(ESlateVisibility::Collapsed); }

FString UOrderList::Heading() const { return Title ? Title->GetText().ToString() : FString(); }

FString UOrderList::NameOf(AStarshipPawn& Us, AActor* Of) { FString N = SlonkOrders::Named(Us, Of); N.RemoveFromStart(TEXT("the ")); return N; }

void UOrderList::Refresh()
{
	AStarshipPawn* Us = Ship();
	if (!Us || (bOfThing && !Thing.IsValid()) || (bQuestion && !SlonkOrders::Why(*Us, Orders[0]).IsEmpty())) { Shut(); return; }
	// (A ship that the bridge has lost sight of is not to be followed by what stands at the head of a list.)
	if (const ASpaceVessel* V = Cast<ASpaceVessel>(Thing.Get()); V && (!SlonkCloak::CanTrack(V) || !UContactWatchComponent::Has(Us, V))) { Shut(); return; }
	// The rows stay where they are: what can no longer be done goes dull, and nothing takes its place under the hand.
	for (int32 i = 0; i < RowButtons.Num() && i < Orders.Num(); ++i) { const bool bCan = SlonkOrders::Why(*Us, Orders[i]).IsEmpty(); if (RowButtons[i]->GetIsEnabled() != bCan) { RowButtons[i]->SetIsEnabled(bCan); } }
	// (A ship seen first as a contact is known by her name later.)
	if (Thing.IsValid()) { const FString Name = NameOf(*Us, Thing.Get()).ToUpper(); if (Title->GetText().ToString() != Name) { Title->SetText(FText::FromString(Name)); } }
	FString Far; if (const AActor* A = Thing.Get()) { const APlanetBody* P = Cast<APlanetBody>(A); Far = SlonkWatch::SayRange(P ? FMath::Max(FVector::Dist(P->GetActorLocation(), Us->GetActorLocation()) - P->GetRadiusCm(), 0.0) : UContactWatchComponent::RangeCm(Us, A)); }
	if (Range->GetText().ToString() != Far) { Range->SetText(FText::FromString(Far)); }
}

void UOrderList::Advance(float Dt)
{
	if (!bUp) { return; }
	Look -= Dt; if (Look <= 0.f) { Look = 0.25f; Refresh(); }
	const float Full = Lcars::Lasts(0.16f); Age += Dt; const float T = Full <= 0.f ? 1.f : Lcars::Ease(Age / Full);
	Card->SetRenderOpacity(T); Card->SetRenderTranslation(FVector2D(-10.f * (1.f - T), 0.f));
	AdvanceButtons(Dt);
}

void UOrderList::NativeTick(const FGeometry& Geometry, float Dt) { Super::NativeTick(Geometry, Dt); Advance(Dt); }
