// Slonk - UI root.

#include "SlonkUIRoot.h"
#include "LcarsPanel.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Input/UIActionBindingHandle.h"
#include "CommonInputModeTypes.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Misc/App.h"
#include "StarshipPlayerController.h"

USlonkUIRoot::USlonkUIRoot()
{
	bAutoActivate = true;
	SetIsFocusable(false);
}

bool USlonkUIRoot::Initialize()
{
	const bool bFirst = Super::Initialize();
	if (bFirst && WidgetTree && !WidgetTree->RootWidget && !HasAnyFlags(RF_ClassDefaultObject))
	{
		Root = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("Root"));
		WidgetTree->RootWidget = Root;
		MakeStacks();
		SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	}
	return bFirst;
}

void USlonkUIRoot::MakeStacks()
{
	Root->ClearChildren();
	// The flight display first, so that the panels come over it.
	Flight = CreateWidget<UFlightDisplay>(this, UFlightDisplay::StaticClass());
	if (Flight) { if (UOverlaySlot* S = Root->AddChildToOverlay(Flight)) { S->SetHorizontalAlignment(HAlign_Fill); S->SetVerticalAlignment(VAlign_Fill); } }
	MenuStack = WidgetTree->ConstructWidget<UCommonActivatableWidgetStack>(UCommonActivatableWidgetStack::StaticClass());
	PopupStack = WidgetTree->ConstructWidget<UCommonActivatableWidgetStack>(UCommonActivatableWidgetStack::StaticClass());
	// (A panel opens by its own motion, not by the stack's fade, which left it part clear while it ran.)
	MenuStack->SetTransitionDuration(0.f); PopupStack->SetTransitionDuration(0.f);
	for (UWidget* W : { (UWidget*)MenuStack, (UWidget*)PopupStack })
	{
		if (UOverlaySlot* S = Root->AddChildToOverlay(W)) { S->SetHorizontalAlignment(HAlign_Fill); S->SetVerticalAlignment(VAlign_Fill); }
	}
	BuiltFace = (int32)Lcars::GetTypeface(); BuiltCrowd = ULcarsPanel::Crowd();
}

void USlonkUIRoot::Current()
{
	if (Root && !IsMenuOpen() && (BuiltFace != (int32)Lcars::GetTypeface() || BuiltCrowd != ULcarsPanel::Crowd())) { MakeStacks(); }
}

TOptional<FUIInputConfig> USlonkUIRoot::GetDesiredInputConfig() const
{
	return FUIInputConfig(ECommonInputMode::Game, EMouseCaptureMode::CapturePermanently_IncludingInitialMouseDown, true);
}

ULcarsPanel* USlonkUIRoot::PushMenuClass(TSubclassOf<ULcarsPanel> Class)
{
	Current();
	return (MenuStack && Class) ? MenuStack->AddWidget<ULcarsPanel>(Class) : nullptr;
}

void USlonkUIRoot::TogglePanel(TSubclassOf<ULcarsPanel> Class)
{
	if (UCommonActivatableWidget* Top = TopMenu())
	{
		if (Class && Top->IsA(Class)) { Top->DeactivateWidget(); return; }
	}
	PushMenuClass(Class);
}

void USlonkUIRoot::CloseAll()
{
	if (PopupStack) { PopupStack->ClearWidgets(); }
	if (MenuStack) { MenuStack->ClearWidgets(); }
}

bool USlonkUIRoot::IsMenuOpen() const
{
	return (MenuStack && MenuStack->GetNumWidgets() > 0) || (PopupStack && PopupStack->GetNumWidgets() > 0);
}

void USlonkUIRoot::Message(const UObject* WorldContext, const FString& Text, const FColor& Color, float Seconds, const FString& Speaker)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
	const AStarshipPlayerController* PC = World ? Cast<AStarshipPlayerController>(World->GetFirstPlayerController()) : nullptr;
	if (USlonkUIRoot* UI = PC ? PC->GetUIRoot() : nullptr)
	{
		// (The plain colours these were once printed in, as the frame has them.)
		const FLinearColor C = Color == FColor::Cyan ? Lcars::Sky : Color == FColor::Orange ? Lcars::Orange : Color == FColor::Yellow ? Lcars::Gold : Color == FColor::Red ? Lcars::Red : Color == FColor::Green ? Lcars::Green : Color == FColor::White ? Lcars::Lilac : FLinearColor::FromSRGBColor(Color);
		UI->AddMessage(Text, C, Seconds, Speaker);
	}
	else if (GEngine) { GEngine->AddOnScreenDebugMessage(-1, Seconds, Color, Speaker.IsEmpty() ? Text : Speaker + TEXT(": ") + Text); }
}

void USlonkUIRoot::AddMessage(const FString& Text, const FLinearColor& Color, float Seconds, const FString& Speaker)
{
	if (Text.TrimStartAndEnd().IsEmpty()) { return; }
	if (Text.Len() > 400) { UE_LOG(LogTemp, Display, TEXT("%s"), *Text); }   // (more than the display may have room for)
	const double Now = FApp::GetCurrentTime();
	Messages.RemoveAll([Now](const FFlightMessage& M) { return Now >= M.At + M.Seconds; });
	// The same thing said again while it still stands is the one line, for longer.
	Messages.RemoveAll([&](const FFlightMessage& M) { return M.Text == Text && M.Speaker == Speaker; });
	// What is said in one breath by nobody in particular is one message, a line to each: the lists the console is asked for,
	// which may be longer than the display has room for and are in the log besides. (An alarm stands by itself; with a refusal or a trouble in it, it has the colour of one.)
	const auto Joins = [&](const FFlightMessage& M) { return M.At == Now && M.Speaker.IsEmpty() && Speaker.IsEmpty() && M.Color != Lcars::Red && Color != Lcars::Red; };
	if (Messages.Num() > 0 && Joins(Messages.Last()))
	{
		FFlightMessage Whole = Messages.Pop();
		if (!Whole.Text.Contains(TEXT("\n"))) { UE_LOG(LogTemp, Display, TEXT("%s"), *Whole.Text); }
		UE_LOG(LogTemp, Display, TEXT("%s"), *Text);
		Whole.Text += TEXT("\n") + Text; Whole.Seconds = FMath::Max(Whole.Seconds, Seconds);
		if (Color == Lcars::Orange) { Whole.Color = Color; }
		Messages.RemoveAll([&](const FFlightMessage& M) { return M.Text == Whole.Text && M.Speaker.IsEmpty(); });
		Messages.Add(MoveTemp(Whole));
	}
	else { FFlightMessage& New = Messages.AddDefaulted_GetRef(); New.Speaker = Speaker; New.Text = Text; New.Color = Color; New.At = Now; New.Seconds = Seconds; }
	FFlightMessage& M = Messages.Last();
	M.Seconds = FMath::Max(M.Seconds, FMath::Min(1.5f + M.Text.Len() / 22.f, 14.f));   // (some twenty letters a second is a brisk reader)
	const float Stands = M.Seconds;
	while (Messages.Num() > 24) { Messages.RemoveAt(0); }
	if (ULcarsPanel* P = Cast<ULcarsPanel>(TopMenu())) { P->Notice(Speaker.IsEmpty() ? Text : Speaker + TEXT(": ") + Text, Color, Stands); }
}
