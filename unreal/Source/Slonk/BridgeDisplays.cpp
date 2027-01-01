// Slonk - the displays on the bridge that the captain chooses the panel of.
#include "BridgeDisplays.h"
#include "BridgeInteriorComponent.h"
#include "ConsoleScreens.h"
#include "LcarsTheme.h"
#include "SlonkSettings.h"
#include "StarshipPawn.h"
#include "Camera/CameraComponent.h"
#include "Engine/GameInstance.h"

static_assert((int32)EBridgePanel::Map == (int32)ECornerTab::Map && (int32)EBridgePanel::Mission == (int32)ECornerTab::Mission && (int32)EBridgePanel::Scope == (int32)ECornerTab::Count, "The first of the panels are the corner display's tabs, in their order");

void FBridgeDisplays::PutOnViewer(EBridgePanel P, int32 Half)
{
	// (One that was put up last, and has been taken off again since, is no place to put the next: then it goes where there is one.)
	if (Half != 0 && Half != 1) { Half = Viewer[Last].IsSet() ? Last : Viewer[1 - Last].IsSet() ? 1 - Last : 1; }
	Viewer[Half] = P; Last = Half;
}

void FBridgeDisplays::ClearViewer(int32 Half)
{
	for (int32 h = 0; h < 2; ++h) { if (Half == h || (Half != 0 && Half != 1)) { Viewer[h].Reset(); } }
}

namespace SlonkPanels
{
	struct FPanel { const TCHAR* Name; const TCHAR* Words; ECornerTab Tab; };
	static const FPanel& At(EBridgePanel P)
	{
		// (Whatever the corner's tabs are called, these are as well: the same words are said of both.)
		static const FPanel All[(int32)EBridgePanel::Count] =
		{
			{ TEXT("Map"), TEXT("map|system map|navigation"), ECornerTab::Map }, { TEXT("Tactical"), TEXT("tactical|shields|contacts"), ECornerTab::Tactical }, { TEXT("Systems"), TEXT("systems|damage|ships systems|engineering"), ECornerTab::Systems },
			{ TEXT("Comms"), TEXT("comms|communications|channel"), ECornerTab::Comms }, { TEXT("Science"), TEXT("science|scanner"), ECornerTab::Science }, { TEXT("Mission"), TEXT("mission|objective|orders"), ECornerTab::Mission },
			{ TEXT("Scope"), TEXT("scope|plot|tactical plot"), ECornerTab::Tactical }, { TEXT("Weapons"), TEXT("weapons|phasers|torpedoes"), ECornerTab::Tactical }, { TEXT("Power"), TEXT("power"), ECornerTab::Systems }, { TEXT("Decks"), TEXT("decks|environment|life support"), ECornerTab::Systems },
			{ TEXT("Sensors"), TEXT("sensors|sky"), ECornerTab::Science }, { TEXT("Ship"), TEXT("ship|ships status|hull"), ECornerTab::Systems }, { TEXT("Helm"), TEXT("helm"), ECornerTab::Map }, { TEXT("Course"), TEXT("course"), ECornerTab::Map },
		};
		return All[FMath::Clamp((int32)P, 0, (int32)EBridgePanel::Count - 1)];
	}

	const TCHAR* Name(EBridgePanel P) { return At(P).Name; }
	const TCHAR* Words(EBridgePanel P) { return At(P).Words; }
	ECornerTab TabOf(EBridgePanel P) { return At(P).Tab; }

	FLinearColor Color(EBridgePanel P)
	{
		switch (P) { case EBridgePanel::Power: case EBridgePanel::Ship: return Lcars::Peach; case EBridgePanel::Decks: return Lcars::Green; case EBridgePanel::Helm: case EBridgePanel::Course: return Lcars::Tan; default: return SlonkCorner::TabColor(TabOf(P)); }
	}
}

// ---------------------------------------------------------------------------------------------------------------------
// The captain and the displays

bool AStarshipPawn::HasDisplays() const { return BridgeInterior && BridgeInterior->GetDisplays(); }

bool AStarshipPawn::SitsOnBridge() const { return CameraMode == EStarshipCameraMode::Bridge && !ActivePerson.IsValid() && IsPlayerControlled(); }

void AStarshipPawn::ShowOnMine(EBridgePanel Which)
{
	Displays.Mine = Which;
	if (USlonkSettingsSubsystem* Set = GetGameInstance() ? GetGameInstance()->GetSubsystem<USlonkSettingsSubsystem>() : nullptr) { Set->SetCaptainsPanel(Which); }
}

void AStarshipPawn::LeanTo(EBridgeLean To) { if (To == EBridgeLean::Back || (SitsOnBridge() && HasDisplays())) { LeansTo = To; } }

FTransform AStarshipPawn::ViewOnBridge() const
{
	// (As the one stands to the other: where in space she is may be this frame's for her and the last one's for the picture.)
	return BridgeCamera->GetComponentTransform().GetRelativeTransform(BridgeInterior->GetSetTransform());
}

void AStarshipPawn::UpdateLean(float DeltaTime)
{
	// (Somebody who has left the chair leans to nothing when they are back in it.)
	if (LeansTo != EBridgeLean::Back && !(SitsOnBridge() && HasDisplays())) { LeansTo = EBridgeLean::Back; }
	FRotator Look = FRotator::ZeroRotator; float Fov = BridgeFOV; FVector From = FVector::ZeroVector;
	if (LeansTo != EBridgeLean::Back) { const FVector Chair = BridgeInterior->GetEyeOffset(); From = Chair; UConsoleScreens::LookTo(*this, LeansTo, From, Look, Fov); From -= Chair; }
	const float Near = LeanFov <= 0.f || Lcars::Lasts(1.f) <= 0.f ? 1.f : 1.f - FMath::Exp(-9.f * DeltaTime);
	LeanLook = FMath::Lerp(LeanLook, Look, Near); LeanFrom = FMath::Lerp(LeanFrom, From, (double)Near); LeanFov = FMath::Lerp(LeanFov, Fov, Near);
}

int32 AStarshipPawn::GlassUnder(const FVector& InView, FVector2f& OutAt) const
{
	if (!SitsOnBridge() || !HasDisplays()) { return INDEX_NONE; }
	const FTransform To = ViewOnBridge(); return UConsoleScreens::Met(*this, To.GetLocation(), To.TransformVectorNoScale(InView), OutAt);
}

bool AStarshipPawn::IsWayOut(const FVector& InView) const
{
	if (!SitsOnBridge() || !HasDisplays()) { return true; }
	const FTransform To = ViewOnBridge(); FVector2f At; const int32 i = UConsoleScreens::Met(*this, To.GetLocation(), To.TransformVectorNoScale(InView), At, true); return UConsoleScreens::LeanOf(i) == EBridgeLean::Viewer && !UConsoleScreens::IsUp(*this, i);
}

void AStarshipPawn::GlassInView(TArray<FVector>& OutCorners, TArray<int32>* OutWhich) const
{
	OutCorners.Reset(); if (OutWhich) { OutWhich->Reset(); } if (!SitsOnBridge() || !HasDisplays()) { return; }
	const FTransform To = ViewOnBridge(); FVector Corner, Across, Down;
	for (int32 i = 0; i < UConsoleScreens::Places().Num(); ++i) { if (UConsoleScreens::IsUp(*this, i) && UConsoleScreens::FaceOf(i, Corner, Across, Down)) { if (OutWhich) { OutWhich->Add(i); } for (const FVector& C : { Corner, Corner + Across, Corner + Down, Corner + Across + Down }) { OutCorners.Add(To.InverseTransformPosition(C)); } } }
}
