// Slonk - UI root.

#include "SlonkUIRoot.h"
#include "LcarsPanel.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Input/UIActionBindingHandle.h"
#include "CommonInputModeTypes.h"
#include "Engine/GameViewportClient.h"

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
