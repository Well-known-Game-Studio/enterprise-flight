#include "StarshipHUD.h"
#include "DockPilot.h"
#include "ConsoleScreens.h"
#include "SectorSchematic.h"
#include "SlonkSettings.h"
#include "CloakContact.h"
#include "ContactWatch.h"
#include "ReadingsComponent.h"
#include "FleetCompany.h"
#include "ShipConduct.h"
#include "Missions.h"
#include "Exploration.h"
#include "Frontier.h"
#include "Impactor.h"
#include "GlassWorld.h"
#include "Leviathan.h"
#include "GameClock.h"
#include "CrewRoster.h"
#include "SlonkLoadSubsystem.h"
#include "SlonkUIRoot.h"
#include "CornerParts.h"
#include "FlightDisplay.h"
#include "VoiceStrip.h"
#include "LcarsTheme.h"
#include "StarshipPlayerController.h"

#include "Blueprint/WidgetLayoutLibrary.h"
#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Font.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/SlateRenderer.h"
#include "RHI.h"
#include "EngineUtils.h"
#include "PlanetBody.h"
#include "Camera/CameraTypes.h"
#include "Engine/LocalPlayer.h"
#include "SceneView.h"
#include "SpaceTarget.h"
#include "BeltField.h"
#include "SpaceVessel.h"
#include "BorgCube.h"
#include "TractorBeamComponent.h"
#include "StarBody.h"
#include "Nebula.h"
#include "Engine/Engine.h"
#include "PersonPawn.h"
#include "GameFramework/PlayerController.h"
#include "StarshipMovementComponent.h"
#include "StarshipPawn.h"
#include "ShipSystemsComponent.h"
#include "ShuttlecraftPawn.h"
#include "StarshipWeaponsComponent.h"
#include "WarpDriveComponent.h"
#include "ScienceScannerComponent.h"
#include "ScienceLog.h"

AStarshipHUD::AStarshipHUD()
{
}

FString AStarshipHUD::FormatSpeed(double CmPerSecond) const
{
	const double KmPerSecond = CmPerSecond / 100000.0;
	if (KmPerSecond >= 1000.0)
	{
		// Fraction of c for the warp readout. 1c = 299,792 km/s.
		return FString::Printf(TEXT("%.0f km/s  (%.2f c)"), KmPerSecond, KmPerSecond / 299792.458);
	}
	if (KmPerSecond >= 1.0)
	{
		return FString::Printf(TEXT("%.2f km/s"), KmPerSecond);
	}
	return FString::Printf(TEXT("%.0f m/s"), CmPerSecond / 100.0);
}

FString AStarshipHUD::FormatDistance(double Cm) const
{
	const double Km = Cm / 100000.0;
	if (Km >= 9.0e10)
	{
		return FString::Printf(TEXT("%.2f ly"), Km / 9.4607e12);
	}
	if (Km >= 2.0e6)
	{
		return FString::Printf(TEXT("%.3f AU"), Km / 149597870.7);
	}
	if (Km >= 1000.0)
	{
		return FString::Printf(TEXT("%.0f km"), Km);
	}
	if (Km >= 1.0)
	{
		return FString::Printf(TEXT("%.1f km"), Km);
	}
	return FString::Printf(TEXT("%.0f m"), Cm / 100.0);
}

void AStarshipHUD::DrawReticle(float Scale)
{
	const float CX = Canvas->ClipX * 0.5f;
	const float CY = Canvas->ClipY * 0.5f;
	const float R = 14.f * Scale;
	const float Gap = 5.f * Scale;
	const FLinearColor C(Accent.R, Accent.G, Accent.B, 0.8f);
	DrawLine(CX - R, CY, CX - Gap, CY, C, 1.5f);
	DrawLine(CX + Gap, CY, CX + R, CY, C, 1.5f);
	DrawLine(CX, CY - R, CX, CY - Gap, C, 1.5f);
	DrawLine(CX, CY + Gap, CX, CY + R, C, 1.5f);
}

void AStarshipHUD::DrawHUD()
{
	Super::DrawHUD();
	if (!Canvas || !PlayerOwner) { return; }
	{
		// Frame timing, smoothed, so performance is visible without console stats.
		const float Dt = GetWorld()->GetDeltaSeconds();
		SmoothedFrameMs = SmoothedFrameMs <= 0.f ? Dt * 1000.f : FMath::Lerp(SmoothedFrameMs, Dt * 1000.f, 0.05f);
		const float GpuMs = FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles());
		SmoothedGpuMs = SmoothedGpuMs <= 0.f ? GpuMs : FMath::Lerp(SmoothedGpuMs, GpuMs, 0.05f);
	}
	// Under a panel there is nothing of it: its figures and marks showed between the blocks of the frame and round it.
	const AStarshipPlayerController* PC = Cast<AStarshipPlayerController>(PlayerOwner);
	const USlonkUIRoot* UI = PC ? PC->GetUIRoot() : nullptr;
	if (UI && UI->IsMenuOpen()) { return; }
	if (const USlonkLoadSubsystem* Load = USlonkLoadSubsystem::Get(this)) { if (!Load->IsInitialLoadDone()) { return; } }

	const AStarshipPawn* Ship = Cast<AStarshipPawn>(PlayerOwner->GetPawn());
	const APersonPawn* Person = Cast<APersonPawn>(PlayerOwner->GetPawn());
	if (!Ship && !Person) { return; }
	TakeAlert(Ship);
	if (Ship) { TurnCorner(*Ship, FMath::Min((float)FApp::GetDeltaTime(), 0.1f)); }

	// Here only what goes with things in the view: the reticle, the markers, the map. The figures are the flight
	// display's (Read), and it says what of the screen it covers. Both measure as the widgets do.
	const float UIScale = FMath::Max(UWidgetLayoutLibrary::GetViewportScale(this), 0.3f);
	Taken.Reset();
	if (const UFlightDisplay* D = UI ? UI->GetFlight() : nullptr)
	{
		TArray<FSlateRect> Covers; D->Covers(Covers);
		if (ShowsFlight() && bShowMinimap && Ship && Corner.Now()==ECornerTab::Tactical && Ship->Weapons && Ship->Weapons->CanSelectSector())
		{
			const float Right=Canvas->SizeX/UIScale-UFlightDisplay::MapEdge;
			const float Bottom=Canvas->SizeY/UIScale-USectorSchematic::Bottom;
			Covers.Add(FSlateRect(Right-USectorSchematic::Width,Bottom-USectorSchematic::Height,Right,Bottom));
		}
		FSlateRect Foot; if (const UVoiceStrip* S = UI->GetStrip(); S && S->Covers(FVector2D(Canvas->SizeX, Canvas->SizeY) / UIScale, Foot)) { Covers.Add(Foot); }
		for (const FSlateRect& R : Covers) { Taken.Add(FBox2D(FVector2D(R.Left, R.Top) * UIScale, FVector2D(R.Right, R.Bottom) * UIScale)); }
	}
	Parts = Taken; TakeGlass(Ship); Reserved = Taken.Num(); Marks.Reset(); MarksAt = GFrameCounter; if (!ShowsFlight()) { return; }
	// (Under what is on the whole of the main viewer nothing is steered by. With a half of it clear her bow is still seen.)
	{ const FVector2D Mid = FVector2D(Canvas->ClipX, Canvas->ClipY) * 0.5, By(16.0 * UIScale, 0.0); if (!IsBehindViewer(Mid - By) || !IsBehindViewer(Mid + By)) { DrawReticle(UIScale); } }
	if (Ship) { DrawHelm(*Ship, UIScale); }

	if (Ship && Ship->Weapons && Ship->Weapons->LockedTarget && SlonkCloak::CanTrack(Ship->Weapons->LockedTarget) && UContactWatchComponent::Has(Ship, Ship->Weapons->LockedTarget))
	{
		// The weapons' lock: the corners of a box. (Not round one that nobody can see any more: it would say where she is.)
		const FVector Screen = Project(Ship->Weapons->GetAimPoint());
		if (Screen.Z > 0.f && !IsBehindGlass(FVector2D(Screen.X, Screen.Y)))
		{
			const float S = 18.f * UIScale;
			const FLinearColor BoxColor(Warning.R, Warning.G, Warning.B, 0.9f);
			for (int32 k = 0; k < 4; ++k)
			{
				const float DX = k & 1 ? 1.f : -1.f, DY = k & 2 ? 1.f : -1.f;
				DrawLine(Screen.X + DX * S, Screen.Y + DY * S, Screen.X + DX * S * 0.4f, Screen.Y + DY * S, BoxColor, 1.5f);
				DrawLine(Screen.X + DX * S, Screen.Y + DY * S, Screen.X + DX * S, Screen.Y + DY * S * 0.4f, BoxColor, 1.5f);
			}
		}
	}
	// (Walking the decks there is nothing to steer by.)
	if (Person && Person->IsAboard()) { return; }
	const AActor* From = Ship ? (const AActor*)Ship : Person;
	if (bShowNavMarkers) { DrawNavMarkers(From, UIScale); }
	if (bShowMinimap && (!Ship || Corner.Now() == ECornerTab::Map)) { DrawMinimap(From, UIScale); }
}

void AStarshipHUD::TurnCorner(const AStarshipPawn& Ship, float Dt)
{
	uint32 Fresh = 0, Needs = 0; CornerLook -= Dt;
	if (CornerLook <= 0.f)
	{
		CornerLook = 0.25f; SlonkCorner::Tend(Ship); TArray<SlonkCorner::FNeed> Now = SlonkCorner::Needs(Ship);
		for (const SlonkCorner::FNeed& N : Now) { if (!CornerNeeds.Contains(N)) { Fresh |= FCornerTurn::Bit(N.Tab); } }
		CornerNeeds = MoveTemp(Now);
	}
	for (const SlonkCorner::FNeed& N : CornerNeeds) { Needs |= FCornerTurn::Bit(N.Tab); }
	const UGameInstance* GI = GetGameInstance(); const USlonkSettingsSubsystem* Set = GI ? GI->GetSubsystem<USlonkSettingsSubsystem>() : nullptr;
	Corner.Tick(Dt, Needs, !Set || Set->DoesCornerTurn(), Fresh);
}

void AStarshipHUD::ReadCorner(FCornerReadout& Out)
{
	AStarshipPawn* Ship = PlayerOwner ? Cast<AStarshipPawn>(PlayerOwner->GetPawn()) : nullptr; const APersonPawn* Person = Ship || !PlayerOwner ? nullptr : Cast<APersonPawn>(PlayerOwner->GetPawn());
	Out.bUp = bShowMinimap && !(Person && Person->IsAboard()); Out.bTabs = Ship != nullptr; Out.Tab = Ship ? Corner.Now() : ECornerTab::Map; Out.bDrawn = IsCornerDrawn() && (Ship || Person);
	if (Out.bUp && Out.bDrawn && Out.Tab == ECornerTab::Map) { SlonkCorner::DrawMap(*this, Ship, Out); }
	if (!Out.bUp || !Ship) { return; }
	for (int32 t = 0; t < (int32)ECornerTab::Count; ++t) { if (Corner.Calls((ECornerTab)t)) { Out.Calls |= FCornerTurn::Bit((ECornerTab)t); } }
	CornerPlaces.Turn(Out.Tab); if (Out.bDrawn) { SlonkCorner::Draw(*Ship, Out.Tab, Out); } else { SlonkCorner::Read(*Ship, Out.Tab, Out); }
}

bool AStarshipHUD::IsCornerDrawn() const
{
	if (CornerDrawnForTest) { return *CornerDrawnForTest; }
	const UGameInstance* GI = GetGameInstance(); const USlonkSettingsSubsystem* Set = GI ? GI->GetSubsystem<USlonkSettingsSubsystem>() : nullptr; return !Set || Set->IsCornerDrawn();
}

const AActor* AStarshipHUD::CornerFrom() const { return PlayerOwner ? PlayerOwner->GetPawn() : nullptr; }
double AStarshipHUD::RangeOfTarget(const AActor* From) { FNavObject O; return From && GetNavTargetInfo(O) ? RangeTo(O, From) : 0.0; }

bool AStarshipHUD::ShowsFlight() const { const AStarshipPawn* Ship = PlayerOwner ? Cast<AStarshipPawn>(PlayerOwner->GetPawn()) : nullptr; return bShowHUD && !(Ship && Ship->ReadsDisplay()); }

double AStarshipHUD::UnitScale() const { return ViewForTest ? 1.0 : FMath::Max(UWidgetLayoutLibrary::GetViewportScale(this), 0.3f); }

AStarshipHUD::FViewNow AStarshipHUD::ViewNow() const
{
	if (ViewForTest) { return *ViewForTest; }
	FViewNow V; if (!PlayerOwner) { return V; }
	int32 W = 0, H = 0; PlayerOwner->GetViewportSize(W, H); if (W > 0 && H > 0) { V.Size = FVector2D(W, H); }
	PlayerOwner->GetPlayerViewPoint(V.Eye, V.Look);
	FMinimalViewInfo Camera; if (const APlayerCameraManager* M = PlayerOwner->PlayerCameraManager) { Camera = M->GetCameraCacheView(); Camera.FOV = M->GetFOVAngle(); }
	const ULocalPlayer* Player = PlayerOwner->GetLocalPlayer(); V.Focal = FocalFor(Camera, Player ? (int32)Player->AspectRatioAxisConstraint.GetValue() : (int32)AspectRatio_MaintainYFOV, V.Size);
	return V;
}

double AStarshipHUD::ViewShape() const { const FVector2D Size = ViewNow().Size; return Size.X / FMath::Max(Size.Y, 1.0); }

double AStarshipHUD::FocalFor(FMinimalViewInfo Camera, int32 Axis, const FVector2D& Size)
{
	Camera.FOV = FMath::Clamp(Camera.FOV, 5.f, 170.f); const FIntRect Whole(0, 0, FMath::Max((int32)Size.X, 1), FMath::Max((int32)Size.Y, 1));
	FSceneViewProjectionData P; P.SetViewRectangle(Whole); FMinimalViewInfo::CalculateProjectionMatrixGivenViewRectangle(Camera, (EAspectRatioAxisConstraint)Axis, Whole, P);
	return P.ProjectionMatrix.M[0][0] * Whole.Width() * 0.5;
}

FVector AStarshipHUD::WayAt(const FVector2D& Px) const
{
	const FViewNow V = ViewNow(); const FVector2D Off = Px - V.Size * 0.5;
	return V.Look.RotateVector(FVector(V.Focal, Off.X, -Off.Y).GetSafeNormal());
}

int32 AStarshipHUD::GlassAt(const FVector2D& Px, FVector2f& OutAt) const
{
	const AStarshipPawn* Ship = PlayerOwner ? Cast<AStarshipPawn>(PlayerOwner->GetPawn()) : nullptr; if (!Ship || IsOnDisplay(Px)) { return INDEX_NONE; }
	const FViewNow V = ViewNow(); const FVector2D Off = Px - V.Size * 0.5; return Ship->GlassUnder(FVector(V.Focal, Off.X, -Off.Y), OutAt);
}

bool AStarshipHUD::IsOutside(const FVector2D& Px) const
{
	const AStarshipPawn* Ship = PlayerOwner ? Cast<AStarshipPawn>(PlayerOwner->GetPawn()) : nullptr; const FViewNow V = ViewNow(); const FVector2D Off = Px - V.Size * 0.5; return !Ship || Ship->IsWayOut(FVector(V.Focal, Off.X, -Off.Y));
}

void AStarshipHUD::TakeGlass(const AStarshipPawn* Ship)
{
	// What is out there is not marked over a display that stands before it.
	TArray<FVector> At; TArray<int32> Which; Viewers.Reset(); if (Ship) { Ship->GlassInView(At, &Which); } const FViewNow V = ViewNow();
	for (int32 i = 0; i + 3 < At.Num(); i += 4)
	{
		FBox2D Its(ForceInit); for (int32 k = 0; k < 4 && At[i + k].X > 1.0; ++k) { Its += V.Size * 0.5 + FVector2D(At[i + k].Y, -At[i + k].Z) * (V.Focal / At[i + k].X); if (k == 3) { Taken.Add(Its); if (UConsoleScreens::LeanOf(Which[i / 4]) == EBridgeLean::Viewer) { Viewers.Add(Its); } } }
	}
}

bool AStarshipHUD::SeenAt(const FVector& Where, FVector2D& OutPx) const
{
	const FViewNow V = ViewNow(); const FVector L = V.Look.UnrotateVector(Where - V.Eye);
	if (L.X <= 1.0e-6 * L.Size()) { return false; }
	OutPx = V.Size * 0.5 + FVector2D(L.Y, -L.Z) * (V.Focal / L.X); return true;
}

AActor* AStarshipHUD::ThingAt(const FVector2D& Px)
{
	// What is written on the glass comes before what is behind it: the marks, the nearest of them to the pointer; then their names.
	const bool bDrawn = IsDrawn(); const double Large = 40.0 * UnitScale(); AActor* Best = nullptr; double Least = 1.0;
	if (bDrawn)
	{
		for (const FNavMark& M : Marks)
		{
			// (What is seen for itself, as large as that, is no mark: what the eye meets there is found below.)
			if (!M.Of.IsValid() || M.Reach > Large) { continue; }
			const double Off = FVector2D::Distance(Px, M.At) / FMath::Max(M.Reach, 1.0); if (Off <= Least) { Least = Off; Best = M.Of.Get(); }
		}
		if (Best) { return Best; }
		for (const FNavMark& M : Marks) { if (M.Of.IsValid() && M.Name.bIsValid && M.Name.IsInside(Px)) { return M.Of.Get(); } }
		if (IsOnDisplay(Px)) { return nullptr; }
	}
	// Then the things themselves: the first that the eye meets that way. (Without the marks a ship is as large as one would be.)
	// (From the chair that is out of the main viewer: a world is not seen through the deck.)
	if (!IsOutside(Px)) { return nullptr; }
	const FViewNow V = ViewNow(); const FVector Way = WayAt(Px); double First = TNumericLimits<double>::Max(), Deep = 0.0, Down = 0.0; AActor* Under = nullptr;
	for (const FNavObject& O : GetNavObjects())
	{
		if (!O.Actor || O.Kind == ENavObjectKind::Belt || O.Kind == ENavObjectKind::Nebula) { continue; }
		const bool bGlobe = O.Kind == ENavObjectKind::Star || O.Kind == ENavObjectKind::Planet || O.Kind == ENavObjectKind::Moon;
		const FVector To = O.Actor->GetActorLocation() - V.Eye; const double Dist = To.Size(), Along = FVector::DotProduct(To, Way), Looks = V.Focal * O.RadiusCm / FMath::Max(Dist, 1.0);
		// (A ship with a mark has been asked for by it. One without, that the captain has put away the marks of, is only there where she can be seen.)
		if (!bGlobe && bDrawn && bShowNavMarkers && (Looks < 4.0 * UnitScale() || Marks.ContainsByPredicate([&](const FNavMark& M) { return M.Of == O.Actor && M.Reach <= Large; }))) { continue; }
		// Near by, she is as she is built, and past her on every side is the sky.
		if (const ASpaceVessel* Ship = bGlobe || Looks <= Large ? nullptr : Cast<ASpaceVessel>(O.Actor)) { const double Meets = Ship->MeetsHull(V.Eye, Way); if (Meets >= 0.0 && Meets < First) { First = Meets; Best = O.Actor; } continue; }
		// (Down in a basin we are nearer to its middle than the world is wide: then it is all that is below us, and above is the sky.)
		if (Dist <= O.RadiusCm) { if (bGlobe && Along > 0.0) { Under = O.Actor; Deep = Dist; Down = Along; } continue; }
		const double Reach = bGlobe ? O.RadiusCm : FMath::Max(O.RadiusCm, Dist * 12.0 * UnitScale() / V.Focal);
		if (Along <= 0.0 || (To - Way * Along).Size() > Reach) { continue; }
		const double Meets = Along - FMath::Sqrt(FMath::Max(Reach * Reach - (To - Way * Along).SizeSquared(), 0.0));
		if (Meets < First) { First = Meets; Best = O.Actor; }
	}
	if (!Under || !Best) { return Under ? Under : Best; }
	// (A ship that way is before the ground, or she is on the far side of all of it: how much nearer to its middle does the way to her go?)
	const double To = FMath::Min(First, Down), Low = FMath::Sqrt(FMath::Max(Deep * Deep - 2.0 * To * Down + To * To, 0.0));
	return (Best->IsA<ASpaceVessel>() || Best->IsA<AStarshipPawn>()) && Deep - Low < 1.0e6 ? Best : Under;
}

void AStarshipHUD::DrawHelm(const AStarshipPawn& Ship, float UIScale)
{
	// Where her head is being brought to: an open cross, there till it is there.
	if (!Ship.IsComingAbout() || Ship.GetNoseOn()) { return; }
	const FVector Screen = Project(ViewNow().Eye + Ship.HeadingFor() * 1.0e7);
	if (Screen.Z <= 0.f || IsBehindGlass(FVector2D(Screen.X, Screen.Y))) { return; }
	const float In = 6.f * UIScale, Out = 17.f * UIScale; const FLinearColor C(Accent.R, Accent.G, Accent.B, 0.95f);
	for (const FVector2D& D : { FVector2D(1.0, 0.0), FVector2D(-1.0, 0.0), FVector2D(0.0, 1.0), FVector2D(0.0, -1.0) }) { DrawLine(Screen.X + D.X * In, Screen.Y + D.Y * In, Screen.X + D.X * Out, Screen.Y + D.Y * Out, C, 2.f); }
}

void AStarshipHUD::TakeAlert(const AStarshipPawn* Ship)
{
	// The marks take the alert's colour: amber at yellow alert, red at red alert.
	Accent = Lcars::Sky;
	if (Ship && Ship->Systems)
	{
		if (Ship->Systems->GetAlert() == EAlertState::Red) { Accent = FLinearColor(1.f, 0.45f, 0.4f); }
		else if (Ship->Systems->GetAlert() == EAlertState::Yellow) { Accent = Lcars::Gold; }
	}
	Warning = Lcars::Orange;
}

FVector2D AStarshipHUD::TextSize(const FString& Text, float Size, bool bCaps) const
{
	if (!FSlateApplication::IsInitialized()) { return FVector2D(Text.Len() * Size * 0.7, Size * 1.4); }
	return FVector2D(FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Text, bCaps ? Lcars::CapsFont(Size) : Lcars::Font(Size)));
}

void AStarshipHUD::Write(const FString& Text, const FLinearColor& Color, float X, float Y, float Size, bool bCaps)
{
	if (!Canvas || Text.IsEmpty()) { return; }
	// (The canvas draws nothing without a font object, though the face it draws is the one in the font info: this one
	// only says that the glyphs are made as they are wanted.)
	if (!CanvasFace) { CanvasFace = NewObject<UFont>(this); CanvasFace->FontCacheType = EFontCacheType::Runtime; }
	FCanvasTextItem Item(FVector2D(X, Y), FText::FromString(Text), bCaps ? Lcars::CapsFont(Size) : Lcars::Font(Size), Color);
	Item.Font = CanvasFace;
	Item.bOutlined = true; Item.OutlineColor = FLinearColor(0.f, 0.f, 0.f, 0.55f * Color.A);   // (to be read over a bright ground as over the night)
	Item.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Item);
}

bool AStarshipHUD::PlaceName(const FString& Text, const FLinearColor& Color, const FVector2D& At, float Off, float Size, const FBox2D& Within, bool bMust)
{
	// Beside the mark if there is room, else to its left, above or under it; and if there is none anywhere, not at all:
	// names in a heap could none of them be read.
	const FVector2D Its = TextSize(Text, Size, true), Pad(3.0, 0.0);
	const FVector2D Ways[4] = { FVector2D(At.X + Off, At.Y - Its.Y * 0.5), FVector2D(At.X - Off - Its.X, At.Y - Its.Y * 0.5), FVector2D(At.X - Its.X * 0.5, At.Y - Off - Its.Y), FVector2D(At.X - Its.X * 0.5, At.Y + Off) };
	for (int32 k = 0; k < 4; ++k)
	{
		const FBox2D Box(Ways[k] - Pad, Ways[k] + Its + Pad);
		if (Box.Min.X < Within.Min.X || Box.Min.Y < Within.Min.Y || Box.Max.X > Within.Max.X || Box.Max.Y > Within.Max.Y) { continue; }
		bool bFree = true;
		for (const FBox2D& T : Taken) { if (T.Intersect(Box)) { bFree = false; break; } }
		if (!bFree) { continue; }
		Taken.Add(Box); Write(Text, Color, Ways[k].X, Ways[k].Y, Size);
		return true;
	}
	if (!bMust) { return false; }
	const FVector2D P(FMath::Clamp(Ways[0].X, Within.Min.X, FMath::Max(Within.Max.X - Its.X, Within.Min.X)), FMath::Clamp(Ways[0].Y, Within.Min.Y, FMath::Max(Within.Max.Y - Its.Y, Within.Min.Y)));
	Taken.Add(FBox2D(P - Pad, P + Its + Pad)); Write(Text, Color, P.X, P.Y, Size);
	return true;
}

// ---------------------------------------------------------------------------------------------
// The readout: what the flight display shows
// ---------------------------------------------------------------------------------------------

/** The hours and such of a mission in hand, in a few words. */
static FString MissionStands(const UMissionSubsystem& Mis, const FMission& M)
{
	const double Left = Mis.PassHoursLeft(M);
	switch (M.Kind)
	{
	case EMissionKind::TimeLoop: return FString::Printf(TEXT("pass %d, %.1f h"), M.Pass + 1, Left);
	case EMissionKind::Leviathan: return Left < 0.5 ? FString(TEXT("against the hull")) : FString::Printf(TEXT("%.0f km off, %.0f h"), ALeviathan::StationCm(Left) / 1.0e5, Left);
	case EMissionKind::GlassWorld: return FString::Printf(TEXT("%.0f h in the lamp"), Left);
	case EMissionKind::LostBoat: return Left < 0.5 ? FString(TEXT("opening")) : FString::Printf(TEXT("opens in %.0f h"), Left);
	case EMissionKind::StarStorm: return Left < 0.99 ? FString(TEXT("there within the hour")) : FString::Printf(TEXT("there in %.0f h"), FMath::FloorToDouble(Left + 0.01));
	case EMissionKind::Inquest: return M.PassHours <= 0.0 ? FString() : M.Marks.Contains(TEXT("Here")) ? FString(TEXT("the salvager is here")) : Left < 0.99 ? FString(TEXT("a salvager within the hour")) : FString::Printf(TEXT("a salvager in %.0f h"), FMath::FloorToDouble(Left + 0.01));
	case EMissionKind::Sentry: return !M.Marks.Contains(TEXT("Come")) ? FString() : M.Marks.Contains(TEXT("Up")) ? FString(M.Marks.Contains(TEXT("Low")) ? TEXT("still to go up past it") : TEXT("nobody under it")) : Left < 0.5 ? FString(TEXT("their boat must lift")) : FString::Printf(TEXT("%.0f h in their boat"), Left);
	case EMissionKind::Ark: { const int32 Days = FMath::FloorToInt32(M.ComeDays + 0.01); return M.Stage == 0 ? FString::Printf(TEXT("%d %s gone"), Days, Days == 1 ? TEXT("day") : TEXT("days")) : M.Marks.Contains(TEXT("Come")) ? FString(TEXT("the old ship is here")) : FString(); }
	case EMissionKind::Hand: { const int32 Days = FMath::Max(FMath::CeilToInt32(M.ComeDays - 0.01), 0); return FString::Printf(TEXT("%d %s to the sale"), Days, Days == 1 ? TEXT("day") : TEXT("days")); }
	case EMissionKind::Assize: return FString::Printf(TEXT("held, %.0f %s"), Left, Left < 1.5 ? TEXT("sitting") : TEXT("sittings"));
	case EMissionKind::Impact: return FString();   // (the rock says that itself)
	default: return M.DeadlineStardate > 0.0 ? TEXT("due in ") + UMissionSubsystem::SayHours(Mis.HoursToDo(M)) : FString();
	}
}

void AStarshipHUD::Read(FFlightReadout& Out)
{
	using namespace Lcars;
	const APawn* Pawn = PlayerOwner ? PlayerOwner->GetPawn() : nullptr;
	const AStarshipPawn* Ship = Cast<AStarshipPawn>(Pawn);
	const APersonPawn* Person = Cast<APersonPawn>(Pawn);
	if (bShowHelp)
	{
		Out.Hints = TEXT("Esc  menu      M  star chart\n-  missions      =  crew\n/  science log      H  controls\nTab  this display");
	}
	if (Person) { ReadPerson(*Person, Out); }
	else if (Ship) { ReadShip(*Ship, Out); }
	else { Out.Title = TEXT("No ship"); return; }
	const AStarshipPawn* Home = Ship ? Ship : Person->Craft.Get();
	if (Home && Home->Systems) { Out.Alert = Home->Systems->GetAlert() == EAlertState::Red ? 2 : Home->Systems->GetAlert() == EAlertState::Yellow ? 1 : 0; }
	ReadView(Ship, Person, Out);

	Out.bMap = bShowMinimap && !(Person && Person->IsAboard());
	Out.bTabs = Ship != nullptr;
	if (Out.bMap)
	{
		const ECornerTab Tab = Ship ? Corner.Now() : ECornerTab::Map; Out.MapColor = SlonkCorner::TabColor(Tab);
		if (Tab == ECornerTab::Map) { Out.MapNote = FormatDistance(MapReachCm(Pawn)); } else { Out.MapName = SlonkCorner::TabName(Tab); Out.MapNote = SlonkCorner::Note(*const_cast<AStarshipPawn*>(Ship), Tab); }
	}
	if (!(Person && Person->IsAboard()) && bShowNavMarkers) { Out.Course = CourseLine(Pawn); Out.CourseColor = NavTargetColor(); }
	if (Ship && Ship->WarpDrive && Ship->WarpDrive->GetState() == EWarpState::Charging) { Out.Charge = Ship->WarpDrive->GetChargeProgress(); }
}

void AStarshipHUD::ReadView(const AStarshipPawn* Ship, const APersonPawn* Person, FFlightReadout& Out) const
{
	using namespace Lcars;
	FFlightBlock& View = Out.Right.AddDefaulted_GetRef(); View.Name = TEXT("View"); View.Color = Lavender;
	FString Cam; bool bFree = false;
	if (Person) { Cam = Person->GetCameraMode() == EPersonCamera::Helmet || Person->IsAboard() ? TEXT("Helmet") : TEXT("Third person"); bFree = Person->IsFreeLooking() && !Person->IsAboard(); }
	else if (Ship)
	{
		switch (Ship->GetCameraMode())
		{
		case EStarshipCameraMode::Chase: Cam = TEXT("Chase"); break;
		case EStarshipCameraMode::Bridge: Cam = TEXT("Bridge"); break;
		case EStarshipCameraMode::Cinematic: Cam = TEXT("Cinematic"); break;
		case EStarshipCameraMode::Front: Cam = TEXT("Front"); break;
		case EStarshipCameraMode::Port: Cam = TEXT("Port"); break;
		case EStarshipCameraMode::Starboard: Cam = TEXT("Starboard"); break;
		case EStarshipCameraMode::Top: Cam = TEXT("Top"); break;
		case EStarshipCameraMode::Bottom: Cam = TEXT("Bottom"); break;
		case EStarshipCameraMode::Stern: Cam = TEXT("Stern"); break;
		case EStarshipCameraMode::Bay: Cam = TEXT("Bay"); break;
		}
		bFree = Ship->IsFreeLooking();
	}
	View.Add(TEXT("Camera"), bFree ? Cam.ToUpper() + TEXT(", FREE") : Cam.ToUpper(), 0, Peach);
	View.Add(TEXT("Frame"), FString::Printf(TEXT("%.0f fps, %.1f ms"), SmoothedFrameMs > 0.f ? 1000.f / SmoothedFrameMs : 0.f, SmoothedFrameMs), 0, Dim);
	View.Add(TEXT("GPU"), FString::Printf(TEXT("%.1f ms"), SmoothedGpuMs), 0, Dim);

	UGameClockSubsystem* Clock = UGameClockSubsystem::Get(this);
	const UCrewRosterSubsystem* R = GetGameInstance() ? GetGameInstance()->GetSubsystem<UCrewRosterSubsystem>() : nullptr;
	if (!Clock && !R) { return; }
	FFlightBlock& Time = Out.Right.AddDefaulted_GetRef(); Time.Name = TEXT("Time"); Time.Color = Periwinkle;
	if (R) { Time.Add(TEXT("Stardate"), R->StardateText(), 0, Peach); Time.Add(TEXT("Aboard"), FString::Printf(TEXT("%02d:00"), R->GetHourOfDay())); }
	if (Clock)
	{
		// The clock's rate, what holds it below the one asked for, and whether the autopilot has it.
		const float Rate = Clock->GetScale(); const FString Hold = Clock->HoldReason();
		FFlightLine& L = Time.Add(TEXT("Clock"), UGameClockSubsystem::Format(Rate), 0, Rate > 1.5f ? Sky : Lcars::Ink);
		if (!Hold.IsEmpty()) { L.With(FString::Printf(TEXT("%s asked; held: %s"), *UGameClockSubsystem::Format(Clock->GetRequested()), *Hold)); }
		else if (Clock->IsDriven()) { L.With(TEXT("the autopilot's")); }
	}
}

void AStarshipHUD::ReadShip(const AStarshipPawn& Ship, FFlightReadout& Out)
{
	using namespace Lcars;
	const UStarshipMovementComponent* Movement = Ship.Movement;
	const UWarpDriveComponent* Warp = Ship.WarpDrive;
	const UStarshipWeaponsComponent* Weapons = Ship.Weapons;
	const UGameInstance* GI = Ship.GetGameInstance();
	const UMissionSubsystem* Mis = GI ? GI->GetSubsystem<UMissionSubsystem>() : nullptr;
	Out.Title = Ship.IsShuttle() ? Ship.GetCraftName() : FString(TEXT("U.S.S. Enterprise"));
	Out.Registry = Ship.IsShuttle() ? FString() : FString(TEXT("NCC-1701-A"));

	FFlightBlock Helm, Drive, Hull, Arms, Duty;
	Helm.Name = TEXT("Helm"); Helm.Color = Peach; Drive.Name = TEXT("Warp"); Drive.Color = Periwinkle; Hull.Name = TEXT("Ship"); Hull.Color = Sky;
	Arms.Name = TEXT("Arms"); Arms.Color = Salmon; Duty.Name = TEXT("Duty"); Duty.Color = Gold;

	for (const FNavObject& Object : GetNavObjects())
	{
		if (Object.Kind!=ENavObjectKind::Station) { continue; }
		auto* Station=Cast<ASpaceStation>(Object.Actor.Get());
		if (!IsValid(Station)) { continue; }
		int32 Side;
		FVector Target;
		bool Alongside;
		const int32 Bay=Station->DockingGuidance(&Ship,Side,Target,Alongside);
		if (!Bay) { continue; }
		const FVector Offset=Ship.GetActorTransform().InverseTransformPosition(Target);
		const FString Label=FString::Printf(TEXT("Bay %02d%s"),FMath::Abs(Bay),Bay<0?TEXT(""):(Side>0?TEXT(" A"):TEXT(" B")));
		if (Bay<0 && !Station->FitsBerths(Ship)) { Helm.Add(Label,TEXT("TOO LARGE"),0,Orange).With(TEXT("No berth here will take her.")); }
		else if (Bay<0) { Helm.Add(Label,TEXT("STAND CLEAR"),0,Orange).With(TEXT("Another ship has the bay. Lie off until the channel is free.")); }
		else if (const FString Doing=Ship.DockPilot?Ship.DockPilot->Doing():FString(); !Doing.IsEmpty())
		{
			// (What the helm is about: the chevron is for who flies her in by hand.)
			const bool Lies=Ship.DockPilot->IsMoored();
			Helm.Add(Label,Doing,0,Lies?Green:Ship.DockPilot->IsAsked()?Gold:Sky).With(Lies?TEXT("Click the view for your orders, or say \u201cTake us out\u201d."):TEXT("The helm has her. A hand on the stick takes her back."));
		}
		else if (Alongside) { Helm.Add(Label,TEXT("ALONGSIDE"),0,Green); }
		else
		{
			const auto Axis=Offset.GetAbs();
			const TCHAR* Direction=Axis.Z>FMath::Max(Axis.X,Axis.Y)?(Offset.Z>0?TEXT("UP"):TEXT("DOWN"))
				:Axis.Y>Axis.X?(Offset.Y>0?TEXT("STARBOARD"):TEXT("PORT")):(Offset.X>0?TEXT("AHEAD"):TEXT("ASTERN"));
			Helm.Add(Label,FString::Printf(TEXT("%s %.0f m"),Direction,Offset.Size()*.01),0,Sky)
				.With(TEXT("Follow the cyan chevron. Stop at amber and wait for clearance."));
		}
		break;
	}
	if (Movement)
	{
		// Near a world the craft rides its spin, so the figure is speed over the ground.
		FFlightLine& Speed = Helm.Add(TEXT("Speed"), FormatSpeed(Movement->GetSpeed()), 0, Peach);
		if (Movement->GroundCarry > 0.99f) { Speed.With(TEXT("over the ground")); } else if (Movement->GroundCarry > 0.01f) { Speed.With(TEXT("entering the world's frame")); }
		else if (Movement->Harbour.IsValid() && !Movement->bMoored && !Ship.DockHasHelm()) { Speed.With(FString::Printf(TEXT("the drive is held to %s/s in harbour. The arrow keys move her sideways and back."), *FormatDistance(Movement->HarbourMaxSpeed))); }
		const double Throttle = Movement->Throttle;
		const FString Says = Warp && Warp->IsWarpEngaged() ? FString(Warp->WarpFactor > Warp->TranswarpStart + 0.001f ? TEXT("TRANSWARP") : TEXT("WARP"))
			: FMath::IsNearlyZero(Throttle, 0.01) ? FString(Throttle == 0.0 ? TEXT("ALL STOP") : Throttle > 0.0 ? TEXT("DEAD SLOW") : TEXT("DEAD SLOW ASTERN")) : Throttle < 0.0 ? FString(TEXT("REVERSE")) : Throttle >= 0.99 ? FString(TEXT("FULL IMPULSE")) : FString::Printf(TEXT("IMPULSE %d%%"), FMath::RoundToInt(Throttle * 100.0));
		Helm.Add(TEXT("Throttle"), Says).Bar((float)FMath::Abs(Throttle), Throttle < 0 ? Salmon : Peach);
		if (!FMath::IsNearlyZero(Movement->LastVerticalInput)) { Helm.Add(TEXT("Vertical"), Movement->LastVerticalInput > 0.f ? TEXT("UP") : TEXT("DOWN"), 1); }
		if (Movement->bOrbitHold)
		{
			if (Movement->bFollowingVessel)
			{
				const double TargetSpeed = Movement->OrbitBody ? Movement->OrbitBody->GetVelocity().Size() : 0.0;
				Helm.Add(TEXT("Following"), Movement->OrbitBodyName.ToUpper(), 0, Sky).With(FString::Printf(TEXT("%s off, she makes %s/s. O releases, the throttle circles, PgUp and PgDn the range."), *FormatDistance(Movement->OrbitRadius), *FormatDistance(TargetSpeed)));
			}
			else
			{
				const double Period = Movement->GetOrbitPeriod();
				const FString Its = Period <= 0.0 ? FString(TEXT("holding position")) : Period < 120.0 ? FString::Printf(TEXT("once round in %.0f s"), Period) : FString::Printf(TEXT("once round in %.1f min"), Period / 60.0);
				Helm.Add(TEXT("Orbit"), FString::Printf(TEXT("%s, %s up"), *Movement->OrbitBodyName.ToUpper(), *FormatDistance(Movement->OrbitRadius - Movement->OrbitBodyRadius)), 0, Sky).With(Its + TEXT(". O releases, PgUp and PgDn the height."));
			}
		}
		if (Ship.IsEvading()) { const int32 Lost = Ship.GetEvading().Shaken; Helm.Add(TEXT("Evasive"), Ship.GetEvading().Alone > 2.f ? TEXT("NOBODY AT US") : TEXT("ON"), 0, Orange).With(Lost > 0 ? FString::Printf(TEXT("%d torpedo%s shaken off. Our own aim suffers for it."), Lost, Lost == 1 ? TEXT("") : TEXT("es")) : FString(TEXT("Thrown about against their fire. Our own aim suffers for it."))); }
		if (Ship.IsBreakingOff()) { Helm.Add(TEXT("Retreat"), TEXT("GETTING CLEAR"), 0, Orange); }
		// A place that the helm keeps by somebody.
		if (const AStarshipPawn::FHelmPlace& Place = Ship.GetPlace(); Place.Kind != AStarshipPawn::EHelmPlace::None && Ship.GetNoseOn())
		{
			const AActor* By = Ship.GetNoseOn(); const FString Who = UContactWatchComponent::Label(&Ship, By).ToUpper(); const bool bBehind = Place.Kind == AStarshipPawn::EHelmPlace::Behind, bSide = Place.Kind == AStarshipPawn::EHelmPlace::Side;
			if (Place.Kind == AStarshipPawn::EHelmPlace::Screen) { Helm.Add(Place.bThere ? TEXT("In cover") : TEXT("To cover"), FString::Printf(TEXT("BEHIND %s"), *Who), 0, Sky).With(Place.bThere ? TEXT("Out of their sight. The stick takes the helm back.") : TEXT("Going round it. The stick takes the helm back.")); }
			else if (Place.bStrong) { Helm.Add(TEXT("Shield"), FString::Printf(TEXT("%s TO %s"), *UShipSystemsComponent::FacingName(Ship.StrongestTo(By)).ToUpper(), *Who), 0, Sky).With(TEXT("The strongest of them to her. The stick takes the helm back.")); }
			else
			Helm.Add(bBehind ? TEXT("Following") : bSide ? TEXT("Keeping") : TEXT("Alongside"), bSide ? FString::Printf(TEXT("%s %s"), *Who, *AStarshipPawn::SayPlace(Place.Bearing)) : Who, 0, Sky)
				.With(FString::Printf(TEXT("%s off%s. The stick takes the helm back."), *FormatDistance(FVector::Dist(By->GetActorLocation(), Ship.GetActorLocation()) - AStarshipPawn::PlaceBaseCm(By)), Place.bWaits ? TEXT(", with something in the way") : bSide && !Place.bRuns && Place.bMost && Place.bThere ? TEXT(", as fast as we can go round") : Place.bThere ? TEXT("") : *FString::Printf(TEXT(", making it %s"), *FormatDistance(Place.RangeCm - AStarshipPawn::PlaceBaseCm(By)))));
		}
		if (const AShuttlecraftPawn* Shuttle = Cast<AShuttlecraftPawn>(&Ship))
		{
			const AStarshipPawn* Home = Shuttle->Mothership.Get();
			const double Bay = Shuttle->DistanceToBay();
			const FString Does = Shuttle->GetPhase() == EShuttlePhase::Launching ? TEXT("Leaving the bay.") : Shuttle->GetPhase() == EShuttlePhase::Docking ? TEXT("Docking.") : Bay >= 0.0 && Bay <= Shuttle->DockRangeCm ? TEXT("The bay is in range: C docks.") : TEXT("C docks within 500 m of the bay.");
			Helm.Add(TEXT("Home"), Home ? FString::Printf(TEXT("%s%s"), *Home->GetCraftName().ToUpper(), Bay >= 0.0 ? *(TEXT(", ") + FormatDistance(Bay)) : TEXT("")) : FString(TEXT("NO SHIP")), 0, Sky).With(Does);
		}
		if (Movement->GroundBody && Movement->AltitudeAGLCm >= 0.0 && !Movement->bOrbitHold)
		{
			const APlanetBody* World = Cast<APlanetBody>(Movement->GroundBody.Get());
			const FString Name = World ? World->GetDisplayName() : Movement->GroundBody->GetActorNameOrLabel();
			const FString Sea = FString::Printf(TEXT("%s; the ground %s above the sea."), *Name, *FormatDistance(Movement->GroundHeightCm));
			if (Movement->bLanded) { Helm.Add(TEXT("Landed"), Name.ToUpper(), 0, Sky).With(FString::Printf(TEXT("The ground %s above the sea. Throttle or PgUp lifts off."), *FormatDistance(Movement->GroundHeightCm))); }
			else if (Ship.KeepsHeight() && !Ship.IsAtHeight()) { Helm.Add(TEXT("Altitude"), FString::Printf(TEXT("%s, going %s to %s"), *FormatDistance(Movement->AltitudeAGLCm), Ship.GetHeightCm() < Movement->AltitudeAGLCm ? TEXT("down") : TEXT("up"), *FormatDistance(Ship.GetHeightCm())), 0, Sky).With(Sea); }
			else if (Movement->bTerrainFollow) { Helm.Add(TEXT("Following"), FString::Printf(TEXT("THE GROUND, %s up"), *FormatDistance(Movement->HoverAltitudeCm)), 0, Sky).With(Sea + TEXT(" PgUp and PgDn the height.")); }
			else if (World && World->IsGiant() && Movement->AltitudeAGLCm < 1.0e8)
			{
				const float Bar = World->PressureBarAt(Movement->AltitudeAGLCm);
				Helm.Add(TEXT("Altitude"), FormatDistance(Movement->AltitudeAGLCm) + TEXT(" over the deck"), 0, Bar > 3.f ? Alarm : Lcars::Ink).With(FString::Printf(TEXT("%s: no surface under the cloud."), *Name));
				Helm.Add(TEXT("Pressure"), FString::Printf(TEXT("%.2f bar%s"), Bar, Bar > 3.f ? TEXT(", HULL STRESS") : TEXT("")), 0, Bar > 3.f ? Alarm : Lcars::Ink);
			}
			else if (Movement->AltitudeAGLCm < 1.0e8) { Helm.Add(TEXT("Altitude"), FormatDistance(Movement->AltitudeAGLCm), 0).With(Sea); }
		}
		if (Movement->bProximityLimited) { Helm.Add(TEXT("Proximity"), Movement->ProximityBodyName.ToUpper(), 0, Orange).With(FString::Printf(TEXT("closing speed held to %s"), *FormatSpeed(Movement->ProximityCap))); }
		const FRotator Rot = Ship.GetActorRotation();
		Helm.Add(TEXT("Heading"), FString::Printf(TEXT("%03d, pitch %+d, roll %+d"), FMath::RoundToInt(FRotator::ClampAxis(Rot.Yaw)) % 360, FMath::RoundToInt(Rot.Pitch), FMath::RoundToInt(Rot.Roll)), 2);
		Helm.Add(TEXT("Position"), FormatDistance(Ship.GetUniversePosition().Size()) + TEXT(" from the star"), 3);
	}

	if (Warp)
	{
		FString State; FLinearColor StateColor = Lcars::Ink;
		switch (Warp->GetState())
		{
		case EWarpState::Idle: State = TEXT("STANDBY"); break;
		case EWarpState::Charging: State = FString::Printf(TEXT("CHARGING %d%%"), FMath::RoundToInt(Warp->GetChargeProgress() * 100.f)); StateColor = Orange; break;
		case EWarpState::Jumping: State = TEXT("ENGAGING"); StateColor = Orange; break;
		case EWarpState::AtWarp: State = TEXT("AT WARP"); StateColor = Sky; break;
		case EWarpState::Dropping: State = TEXT("DROPPING TO IMPULSE"); StateColor = Orange; break;
		}
		// (A core shut down cold to get out of a fold in time: no warp until it is lit again.)
		if (Mis && Mis->IsDriveCold()) { State = FString::Printf(TEXT("CORE COLD, %.1f h"), Mis->DriveColdHoursLeft()); StateColor = Orange; }
		Drive.Add(TEXT("Warp"), FString::Printf(TEXT("%.1f  %s"), Warp->WarpFactor, *State), 0, StateColor);   // (the factor with the value: it changes every frame of a run)
		FFlightLine& Cruise = Drive.Add(TEXT("Cruise"), FormatSpeed(Warp->GetWarpSpeedForFactor(Warp->WarpFactor)), 2);
		if (Ship.GetWarpVisualMode() == EWarpVisualMode::Relativistic) { Cruise.With(TEXT("relativistic view")); }
	}

	{
		const EAlertState Alert = Ship.Systems ? Ship.Systems->GetAlert() : EAlertState::Green;
		if (Alert != EAlertState::Green) { Hull.Add(TEXT("Condition"), UShipSystemsComponent::AlertName(Alert), 0, Alert == EAlertState::Red ? Alarm : Gold); }
		const float SF = Ship.GetShieldFraction();
		// (Down by order they are nothing to be alarmed at, and down for want of charge they are.)
		const bool bWanted = Ship.ShieldsOrdered(), bUp = bWanted && Ship.GetShieldsUp() >= 1.f;
		FFlightLine& Shields = !bUp ? Hull.Add(TEXT("Shields"), Ship.ShieldText().ToUpper(), bWanted ? 0 : 1, bWanted ? Gold : Dim).Bar(SF * Ship.GetShieldsUp(), Sky)
			: Hull.Add(TEXT("Shields"), SF <= 0.f ? FString(TEXT("GONE")) : FString::Printf(TEXT("%.0f%%"), SF * 100.f), 0, SF <= 0.f ? Alarm : SF < 0.35f ? Gold : Lcars::Ink).Bar(SF, SF < 0.35f ? Salmon : Sky);
		// The facings, when they differ, as fractions of their own maxima.
		float Lo = 1.f, Hi = 0.f; int32 Pct[4];
		for (int32 i = 0; i < 4; ++i) { const float f = Ship.ShieldFacingMax[i] > 0.f ? Ship.ShieldFacing[i] / Ship.ShieldFacingMax[i] : 0.f; Pct[i] = FMath::RoundToInt(f * 100.f); Lo = FMath::Min(Lo, f); Hi = FMath::Max(Hi, f); }
		if (bUp && (Hi - Lo > 0.02f || (Ship.Systems && Ship.Systems->GetReinforcedFacing() >= 0))) { Shields.With(FString::Printf(TEXT("forward %d, aft %d, port %d, starboard %d"), Pct[0], Pct[1], Pct[2], Pct[3])); }
		const float HF = Ship.GetHullFraction();
		Hull.Add(TEXT("Hull"), FString::Printf(TEXT("%.0f%%"), HF * 100.f), 0, HF < 0.35f ? Alarm : Lcars::Ink).Bar(HF, HF < 0.35f ? Salmon : Green);
	}
	if (Ship.Systems)
	{
		if (!Ship.Systems->CaptainHasConn()) { Hull.Add(TEXT("Conn"), Ship.Systems->ConnName().ToUpper(), 1, Sky); }
		// Damaged systems, only when something is hurt.
		FString Hurt; bool bMending = false;
		for (int32 i = 0; i < (int32)EShipSystem::Count; ++i)
		{
			const FShipSystemState& St = Ship.Systems->GetSystem((EShipSystem)i);
			if (St.Integrity >= 0.995f) { continue; }
			Hurt += FString::Printf(TEXT("%s%s %d%%%s"), Hurt.IsEmpty() ? TEXT("") : TEXT(", "), *UShipSystemsComponent::SystemName((EShipSystem)i), FMath::RoundToInt(St.Integrity * 100.f), St.bRepairing ? TEXT("*") : TEXT("")); bMending |= St.bRepairing;
		}
		if (!Hurt.IsEmpty()) { FFlightLine& L = Hull.Add(TEXT("Damage"), Hurt, 0, Orange); if (bMending) { L.With(TEXT("* under repair")); } }
		if (Ship.Systems->IsCrippled()) { Hull.Add(TEXT("Crippled"), TEXT("SHE NEEDS A STATION"), 0, Alarm); }
		const FShipCrew& Crew = Ship.Systems->GetCrew();
		const float Air = Ship.Systems->GetAtmosphere();
		if (Crew.Casualties() > 0)
		{
			FString T = FString::Printf(TEXT("%d fit"), FMath::RoundToInt(Crew.Fit));
			if (Crew.Injured >= 0.5f) { T += FString::Printf(TEXT(", %d wounded"), FMath::RoundToInt(Crew.Injured)); }
			if (Crew.Critical >= 0.5f) { T += FString::Printf(TEXT(", %d critical"), FMath::RoundToInt(Crew.Critical)); }
			if (Crew.Dead >= 0.5f) { T += FString::Printf(TEXT(", %d dead"), FMath::RoundToInt(Crew.Dead)); }
			Hull.Add(TEXT("Crew"), T, 1, Orange);
		}
		if (Air < 0.95f) { Hull.Add(TEXT("Air"), FString::Printf(TEXT("%d%%"), FMath::RoundToInt(Air * 100.f)), 0, Air < 0.6f ? Alarm : Orange).Bar(Air, Air < 0.6f ? Salmon : Orange); }
		if (Ship.Systems->IsResupplying()) { Hull.Add(TEXT("Stores"), FString::Printf(TEXT("coming aboard, %.0f s"), Ship.Systems->ResupplySecondsLeft()), 1, Sky); }
	}

	// Whoever means us harm, where she is and what she is about; else the nearest that will not say who she is.
	if (const UContactWatchComponent* Watch = Ship.IsShuttle() ? nullptr : Ship.Watch.Get())
	{
		const FTransform& Us = Ship.GetActorTransform();
		AActor* Who = nullptr;
		if (const SlonkWatch::FHeld* H = Watch->Threat(&Who))
		{
			const FVector At = Who ? Us.InverseTransformPositionNoScale(Who->GetActorLocation()) : H->Local;
			const SlonkWatch::ELevel L = H->Level();
			const TCHAR* Doing = L == SlonkWatch::ELevel::Firing ? TEXT("firing on us") : L == SlonkWatch::ELevel::Charging ? TEXT("charging weapons") : L == SlonkWatch::ELevel::Closing ? TEXT("coming for us") : TEXT("lying quiet");
			Arms.Add(TEXT("Enemy"), FString::Printf(TEXT("%s, %s"), *H->Label().ToUpper(), *FormatDistance(Who ? UContactWatchComponent::RangeCm(&Ship, Who) : At.Size())), 0, L >= SlonkWatch::ELevel::Charging ? Alarm : Orange).With(FString::Printf(TEXT("%s, %s"), *SlonkWatch::SayBearing(At), Doing));
		}
		else
		{
			// (An enemy a long way off is still one, and comes first.)
			const SlonkWatch::FHeld* Near = nullptr; int32 N = 0;
			for (const SlonkWatch::FHeld& C : Watch->Get().Contacts())
			{
				if (C.bTrace || (C.Known >= EContactKnown::Name && !C.IsFoe())) { continue; }
				++N; if (!Near || C.IsFoe() > Near->IsFoe() || (C.IsFoe() == Near->IsFoe() && C.RangeCm() < Near->RangeCm())) { Near = &C; }
			}
			if (Near) { Arms.Add(Near->IsFoe() ? TEXT("Enemy") : TEXT("Stranger"), FString::Printf(TEXT("%s, %s"), *Near->Label().ToUpper(), *FormatDistance(Near->RangeCm())), 1, Near->IsFoe() ? Orange : Gold).With(SlonkWatch::SayBearing(Near->Local) + (N > 1 ? FString::Printf(TEXT(", and %d more"), N - 1) : FString())); }
		}
	}
	// Somebody who has said something to us, and is waiting.
	if (const UShipConductComponent* Caller = Ship.IsShuttle() ? nullptr : UShipConductComponent::AboutUs(&Ship); Caller && Caller->GetMind().AwaitsAnswer())
	{
		const float Left = Caller->GetMind().PatienceLeft();
		Arms.Add(TEXT("Hail"), UContactWatchComponent::Label(this, Caller->GetOwner()).ToUpper(), 0, Gold).With(Left > 0.f ? FString::Printf(TEXT("waits for an answer, %.0f s; Backspace"), Left) : FString(TEXT("waits for an answer; Backspace")));
	}
	// Whoever is with us, or on her way.
	if (const UFleetCompanyComponent* Company = UFleetCompanyComponent::Of(&Ship))
	{
		bool bFirst = true;
		for (const UFleetCompanyComponent::FMember& M : Company->GetMembers())
		{
			if (!M.Ship.IsValid()) { continue; }
			Arms.Add(bFirst ? TEXT("Company") : TEXT(""), M.Name.RightChop(4).ToUpper(), 1, M.Ship->Health < M.Ship->MaxHealth * 0.5f ? Orange : Ink).With(Company->StateText(M)); bFirst = false;
		}
	}
	if (Weapons)
	{
		const float Charge = Weapons->GetPhaserEnergy();
		Arms.Add(TEXT("Phasers"), Weapons->IsFiringPhasers() ? FString(TEXT("FIRING")) : FString::Printf(TEXT("%.0f%%"), Charge * 100.f), 1, Weapons->IsFiringPhasers() ? Orange : Lcars::Ink).Bar(Charge, Weapons->IsFiringPhasers() ? Orange : Gold);
		// One bar a tube: each reloads on its own.
		const int32 Tubes = FMath::Max(Weapons->GetNumTubes(), 1); int32 Ready = 0;
		for (int32 t = 0; t < Tubes; ++t) { Ready += Weapons->GetTubeReadiness(t) >= 1.f ? 1 : 0; }
		FFlightLine& L = Arms.Add(Tubes > 1 ? TEXT("Tubes") : TEXT("Tube"), Ready == Tubes ? FString(TEXT("LOADED")) : Ready > 0 ? FString::Printf(TEXT("%d LOADED"), Ready) : FString(TEXT("LOADING")), 1);
		for (int32 t = 0; t < Tubes; ++t) { L.Bar(Weapons->GetTubeReadiness(t), Salmon); }
		if (const AActor* Target = Weapons->LockedTarget; Target && SlonkCloak::CanTrack(Target))
		{
			// (A rock or a creature with a name of its own is called by it: an impactor, a leviathan.)
			const FString Name = UContactWatchComponent::Label(this, Target);
			FFlightLine& Line = Arms.Add(TEXT("Target"), FString::Printf(TEXT("%s, %s"), *Name.ToUpper(), UContactWatchComponent::Has(&Ship, Target) ? *FormatDistance(UContactWatchComponent::RangeCm(&Ship, Target)) : TEXT("out of sight")), 0, Orange);
			// (What she has left, if she is a ship that has been made out: her shields and then her hull.)
			if (const ASpaceVessel* V = Cast<ASpaceVessel>(Target); V && UContactWatchComponent::KnownOf(&Ship, V) >= EContactKnown::Kind)
			{
				const float Left = V->Health / FMath::Max(V->MaxHealth, 1.f);
				if (V->bShieldsUp) { Line.Bar(V->Shields / FMath::Max(V->MaxShields, 1.f), Sky); }
				Line.Bar(Left, Sky);
				Line.With(V->HasYielded() ? FString(TEXT("Surrendered")) : V->bShieldsUp ? FString::Printf(TEXT("shields %.0f%%, hull %.0f%%"), 100.f * V->Shields / FMath::Max(V->MaxShields, 1.f), 100.f * Left) : FString::Printf(TEXT("%shull %.0f%%"), V->MaxShields > 0.f ? TEXT("shields down, ") : TEXT(""), 100.f * Left));
			}
			if (const FString Aim = Weapons->AimText(); !Aim.IsEmpty()) { Arms.Add(TEXT("Sector"), Aim.Left(1).ToUpper() + Aim.Mid(1), 0, Gold); }
		}
		else { Arms.Add(TEXT("Target"), TEXT("none"), 2, Dim).With(TEXT("T locks the nearest")); }
		for (TActorIterator<AProceduralStarship> It(GetWorld()); It; ++It)
		{
			if (SlonkCloak::Observe(*It,&Ship)==SlonkCloak::EContact::Trace)
			{
				Arms.Add(TEXT("Distortion"), SlonkCloak::Bearing(Ship,**It), 0, Gold).With(TEXT("Bearing only"));
				break;
			}
		}
	}
	if (Ship.TractorBeam && Ship.TractorBeam->IsBeamActive() && Ship.TractorBeam->Target)
	{
		const AActor* Held = Ship.TractorBeam->Target;
		const FString Name = UContactWatchComponent::Label(this, Held);
		Arms.Add(TEXT("Tractor"), FString::Printf(TEXT("%s, %s"), *Name.ToUpper(), *FormatDistance(Ship.TractorBeam->GetRangeCm())), 0, Sky).With(TEXT("B releases"));
	}

	// A rock on a course in this system: the world, the hours, the miss.
	for (TActorIterator<AImpactor> It(GetWorld()); It; ++It)
	{
		if (FVector::Dist(It->GetActorLocation(), Ship.GetActorLocation()) > 6.0e15) { continue; }
		const bool bHit = It->WillHit();
		Duty.Add(TEXT("Impact"), FString::Printf(TEXT("%s, %.1f h, %s"), *It->GetWorldName().ToUpper(), It->HoursToClosest(), bHit ? TEXT("STRIKES") : TEXT("MISSES")), 0, bHit ? Alarm : Green)
			.With(bHit ? FString::Printf(TEXT("%s is on course to strike"), *It->GetDisplayName()) : FString::Printf(TEXT("%s will miss by %s"), *It->GetDisplayName(), *FormatDistance(It->MissDistanceCm())));
	}
	if (Mis)
	{
		// The mission to steer by, and what is waiting on the board.
		const int32 Offers = Mis->Open().Num() - Mis->Active().Num(), Unread = Mis->Unread();
		TArray<FString> Waiting;
		if (Offers > 0) { Waiting.Add(FString::Printf(TEXT("%d offered"), Offers)); }
		if (Unread > 0) { Waiting.Add(FString::Printf(TEXT("%d unread"), Unread)); }
		if (const FMission* Obj = Mis->Objective())
		{
			const bool bAt = Mis->IsAtTarget(*Obj);
			TArray<FString> Notes;
			if (const FString Its = MissionStands(*Mis, *Obj); !Its.IsEmpty()) { Notes.Add(Its); }
			if (Mis->TargetKindOf(*Obj) != EMissionTarget::None) { Notes.Add(bAt ? FString(TEXT("in range")) : TEXT("at ") + Mis->TargetNameOf(*Obj)); }
			if (Mis->Active().Num() > 1) { Notes.Add(FString::Printf(TEXT("%d more in hand"), Mis->Active().Num() - 1)); }
			Notes.Append(Waiting);
			FFlightLine& L = Duty.Add(TEXT("Mission"), Obj->Title.ToUpper(), 0, bAt ? Gold : Peach);
			if (Notes.Num()) { L.With(FString::Join(Notes, TEXT(", "))); }
		}
		else if (Waiting.Num()) { Duty.Add(TEXT("Missions"), FString::Join(Waiting, TEXT(", ")), 1).With(TEXT("-  opens the board")); }
	}
	if (const UExplorationSubsystem* Ex = GI ? GI->GetSubsystem<UExplorationSubsystem>() : nullptr)
	{
		// New space: the catalogue star the ship is in and how far its chart has come; else the sector's count.
		if (const FCatalogueEntry* E = Ex->Here())
		{
			TArray<FString> Notes;
			Notes.Add(FString::Printf(TEXT("%s, %d worlds"), *UExplorationSubsystem::StateName(E->State).ToLower(), E->Worlds));
			if (!E->Contact.IsEmpty()) { Notes.Add(TEXT("the ") + E->Contact); }
			// What the Federation has here.
			if (const UFrontierSubsystem* Fr = GI->GetSubsystem<UFrontierSubsystem>())
			{
				for (const FSettlement* St : Fr->InSystem(E->Name()))
				{
					if (St->Kind == ESettlementKind::Colony) { Notes.Add(FString::Printf(TEXT("the colony %s, %s"), *St->Name, *FText::AsNumber((int32)St->Population).ToString())); }
					else if (St->Kind == ESettlementKind::Starbase && !St->bCommissioned) { Notes.Add(FString::Printf(TEXT("%s, %.0f h of work left"), *St->Name, FMath::Max(St->WorksHoursLeft, 1.0))); }
					else { Notes.Add(St->Name); }
				}
			}
			Duty.Add(TEXT("Chart"), E->GivenName.IsEmpty() ? E->Designation.ToUpper() : FString::Printf(TEXT("%s, %s"), *E->GivenName.ToUpper(), *E->Designation.ToUpper()), 1, Green).With(FString::Join(Notes, TEXT("; ")));
		}
		else if (Ex->CountCharted() > 0) { Duty.Add(TEXT("Chart"), FString::Printf(TEXT("%d of %d charted"), Ex->CountCharted(), Ex->GetCatalogue().Num()), 3); }
	}
	ReadScience(Ship, Duty);
	Duty.Add(TEXT("Markers"), NavFilterName(), NavFilter == ENavFilter::All ? 3 : 1, NavFilter == ENavFilter::All ? Dim : Sky).With(TEXT("I  the next kind"));

	for (FFlightBlock* B : { &Helm, &Drive, &Hull, &Arms, &Duty }) { if (B->Lines.Num()) { Out.Left.Add(MoveTemp(*B)); } }
}

void AStarshipHUD::ReadPerson(const APersonPawn& Person, FFlightReadout& Out)
{
	using namespace Lcars;
	const AStarshipPawn* Craft = Person.Craft.Get();
	const FString Name = Craft ? Craft->GetCraftName().ToUpper() : FString(TEXT("NO SHIP"));
	FFlightBlock Suit, Hull, Keys;
	Hull.Name = TEXT("Ship"); Hull.Color = Sky; Keys.Name = TEXT("Keys"); Keys.Color = Lilac;
	if (Person.IsAboard())
	{
		// Walking the decks: where we are, who has the ship, how she is, and what F does here.
		Out.Title = TEXT("Aboard"); Out.Registry = Name;
		Suit.Name = FString::Printf(TEXT("Deck %s"), *Person.PlaceDeck()); Suit.Color = Peach;
		Suit.Add(TEXT("Here"), Person.PlaceName().ToUpper(), 0, Peach);
		if (const FString Hint = Person.UseHint(); !Hint.IsEmpty())
		{
			// ("F  the chair": the key and what it does; or only a word on what is near.)
			const bool bDoes = Hint.StartsWith(TEXT("F "));
			Suit.Add(bDoes ? TEXT("F") : TEXT("Near"), bDoes ? Hint.Mid(2).TrimStart() : Hint, 0, bDoes ? Gold : Dim);
		}
		if (Craft && Craft->Systems)
		{
			const EAlertState A = Craft->Systems->GetAlert();
			if (A != EAlertState::Green) { Hull.Add(TEXT("Condition"), UShipSystemsComponent::AlertName(A), 0, A == EAlertState::Red ? Alarm : Gold); }
			Hull.Add(TEXT("Conn"), Craft->Systems->ConnName().ToUpper());
			const float SF = Craft->GetShieldFraction(), HF = Craft->GetHullFraction();
			const bool bUp = Craft->ShieldsOrdered();
			Hull.Add(TEXT("Shields"), Craft->ShieldText().ToUpper(), bUp ? 0 : 1, bUp ? Lcars::Ink : Dim).Bar(SF * Craft->GetShieldsUp(), SF < 0.35f ? Salmon : Sky);
			Hull.Add(TEXT("Hull"), FString::Printf(TEXT("%.0f%%"), HF * 100.f)).Bar(HF, HF < 0.35f ? Salmon : Green);
			Hull.Add(TEXT("Speed"), FormatSpeed(Craft->Movement ? Craft->Movement->GetSpeed() : 0.0), 1);
		}
		Keys.Add(TEXT("Move"), TEXT("W A S D, Shift runs, Q E turn"), 2, Dim);
		Keys.Add(TEXT("Boards"), TEXT(",  .  ;  '"), 2, Dim).With(TEXT("engineering, tactical, sickbay, the systems display"));
	}
	else
	{
		Out.Title = TEXT("Away team"); Out.Registry = Name;
		Suit.Name = TEXT("Suit"); Suit.Color = Peach;
		Suit.Add(TEXT("Here"), Person.FrameDescription(), 0, Peach);
		// Speed relative to what we stand on or float beside; height of the feet when a world is under us.
		Suit.Add(TEXT("Speed"), FormatSpeed(Person.Velocity.Size()));
		if (const APlanetBody* P = Person.GroundPlanet.Get())
		{
			Suit.Add(TEXT("Gravity"), FString::Printf(TEXT("%.2f g"), Person.GravityCmS2 / 981.0)).With(FString::Printf(TEXT("%.1f m/s\u00B2 on %s"), Person.GravityCmS2 / 100.0, *P->GetDisplayName()));
			if (Person.AltitudeCm >= 0.0 && !(Person.bGrounded && Person.Frame == EPersonFrame::Ground)) { Suit.Add(TEXT("Height"), FormatDistance(Person.AltitudeCm)); }
			if (Person.LastJumpHeightCm > 5.0) { Suit.Add(TEXT("Last jump"), FString::Printf(TEXT("%.2f m"), Person.LastJumpHeightCm / 100.0), 2, Dim); }
		}
		else { Suit.Add(TEXT("Gravity"), TEXT("none")); }
		Suit.Add(TEXT("Boots"), Person.bBootsArmed ? (Person.Frame == EPersonFrame::Hull && Person.bGrounded ? TEXT("HOLDING") : TEXT("ARMED")) : TEXT("OFF"), 0, Person.bBootsArmed ? Sky : Dim).With(TEXT("B  on and off"));
		if (Craft && Person.bBeamedDown)
		{
			const double D = FVector::Dist(Person.GetActorLocation(), Craft->GetActorLocation());
			const bool bIn = D <= Craft->TransporterRangeCm;
			Hull.Add(TEXT("Beam up"), FormatDistance(D), 0, bIn ? Gold : Dim).With(bIn ? TEXT("F  beams up") : TEXT("out of the transporter's range"));
		}
		else if (Craft)
		{
			const bool bCan = Person.CanBoard();
			Hull.Add(TEXT("Airlock"), FormatDistance(FMath::Max(Person.DistanceToAirlock(), 0.0)), 0, bCan ? Gold : Lcars::Ink).With(bCan ? TEXT("F  boards") : TEXT("F boards from the hull, or within 10 m of the hatch"));
		}
		if (!Person.bGrounded) { Keys.Add(TEXT("Pack"), TEXT("W A S D, PgUp, PgDn"), 2, Dim).With(TEXT("X brakes, Q and E roll")); }
		else { Keys.Add(TEXT("Move"), TEXT("W A S D, Shift runs, Q E turn"), 2, Dim).With(TEXT("Space jumps")); }
		Keys.Add(TEXT("Markers"), NavFilterName(), 3, NavFilter == ENavFilter::All ? Dim : Sky).With(TEXT("I  the next kind"));
	}
	if (!bShowHelp) { Keys.Lines.RemoveAll([](const FFlightLine& L) { return L.Label != TEXT("Markers"); }); }   // (which of the marks are shown is no hint of a key)
	for (FFlightBlock* B : { &Suit, &Hull, &Keys }) { if (B->Lines.Num()) { Out.Left.Add(MoveTemp(*B)); } }
}

static TAutoConsoleVariable<float> CVarLoading(TEXT("slonk.UI.Loading"), -1.f, TEXT("Dev: shows the loading screen as it is at that much done, 0 to 1 (below 0: only while the game loads)"));

void AStarshipHUD::ReadLoading(FLoadingReadout& Out) const
{
	if (const float Shown = CVarLoading.GetValueOnGameThread(); Shown >= 0.f)
	{
		Out.bOn = true; Out.Progress = FMath::Min(Shown, 1.f); Out.Elapsed = 12.f; Out.Total = 40; Out.Done = FMath::FloorToInt(Out.Progress * 40.f);
		Out.Now = TEXT("Raising the mountains of Zoris"); Out.Recent = { TEXT("The hull"), TEXT("The bridge and the decks under it"), TEXT("The sky"), TEXT("The worlds of this system") };
		return;
	}
	const USlonkLoadSubsystem* Load = USlonkLoadSubsystem::Get(this);
	Out.bOn = Load && Load->HasBegun() && !Load->IsInitialLoadDone();
	if (!Out.bOn) { return; }
	Out.Progress = Load->GetProgress(); Out.Elapsed = Load->GetElapsedSeconds(); Out.Done = Load->GetTasksDone(); Out.Total = Load->GetTasksTotal();
	Out.Now = Load->GetCurrentLabel(); Out.Recent = Load->GetRecentLabels();
}

bool AStarshipHUD::IsLoading() const { FLoadingReadout L; ReadLoading(L); return L.bOn; }

double AStarshipHUD::RangeTo(const FNavObject& O, const AActor* From, bool* bOver) const
{
	// (A world's radius is its sea's: over high ground that is kilometres out.)
	const AStarshipPawn* Ship = Cast<AStarshipPawn>(From); const APersonPawn* Person = Cast<APersonPawn>(From);
	const bool bShip = Ship && Ship->Movement && O.Actor && Ship->Movement->GroundBody == O.Actor && Ship->Movement->AltitudeAGLCm >= 0.0 && Ship->Movement->AltitudeAGLCm < 1.0e8;
	const bool bPerson = Person && O.Actor && Person->GroundPlanet.Get() == O.Actor.Get() && Person->AltitudeCm < 1.0e8;   // (standing, a hair to either side of nought)
	if (bOver) { *bOver = bShip || bPerson; }
	if (bShip) { return FMath::Max((double)Ship->Movement->AltitudeAGLCm, 0.0); }
	if (bPerson) { return FMath::Max(Person->AltitudeCm, 0.0); }
	return From ? FMath::Max(FVector::Dist(O.Location, From->GetActorLocation()) - O.RadiusCm, 0.0) : 0.0;
}

FString AStarshipHUD::CourseLine(const AActor* From) const
{
	const FNavObject* O = NavTarget.IsValid() && From ? NavObjects.FindByPredicate([this](const FNavObject& N) { return N.Actor == NavTarget.Get(); }) : nullptr;
	if (!O) { return FString(); }
	const FVector Here = From->GetActorLocation();
	const double Dist = RangeTo(*O, From);
	const AStarshipPawn* Ship = Cast<AStarshipPawn>(From);
	const double Closing = Ship && Ship->Movement ? FVector::DotProduct(Ship->Movement->Velocity, (O->Location - Here).GetSafeNormal()) : 0.0;
	FString Text = FString::Printf(TEXT("%s   %s"), *O->Label.ToUpper(), *FormatDistance(Dist));
	if (Closing > 1.0)
	{
		// The ship's time, and the real time after it when the clock runs faster.
		auto Span = [](double S) { return S < 90.0 ? FString::Printf(TEXT("%.0f s"), S) : S < 5400.0 ? FString::Printf(TEXT("%.1f min"), S / 60.0) : S < 72.0 * 3600.0 ? FString::Printf(TEXT("%.1f h"), S / 3600.0) : FString::Printf(TEXT("%.1f d"), S / 86400.0); };
		const double Seconds = Dist / Closing; const float Rate = UGameClockSubsystem::ScaleOf(this);
		Text += TEXT("   in ") + Span(Seconds); if (Rate > 1.05f) { Text += FString::Printf(TEXT(" (%s real)"), *Span(Seconds / Rate)); }
	}
	if (Ship && Ship->AutopilotState > 0) { Text += Ship->AutopilotState == 1 ? TEXT("   AUTOPILOT, WARP") : TEXT("   AUTOPILOT, IMPULSE"); }
	if (IsScanned(*O)) { Text += TEXT("   catalogued"); }
	return Text;
}

double AStarshipHUD::MapReachCm(const AActor* From) const
{
	// Fit the farthest body of this system (or the ship) with a margin; the other suns, light-years out, would
	// shrink the system to a point (the catalogue puts a dozen in the sky), so they fall off the map's edge.
	double Reach = From ? FVector::Dist2D(From->GetActorLocation(), StarLocation) : 1.0;
	for (const FNavObject& O : NavObjects) { const double D = FVector::Dist2D(O.Location, StarLocation); if (D < FarSystemCm) { Reach = FMath::Max(Reach, D); } }
	return FMath::Max3(Reach, BeltRadiusCm, 1.0);
}

// ---------------------------------------------------------------------------------------------
// Navigation: markers and minimap
// ---------------------------------------------------------------------------------------------

FLinearColor AStarshipHUD::KindColor(ENavObjectKind Kind) const
{
	switch (Kind)
	{
	case ENavObjectKind::Star: return FLinearColor(1.f, 0.85f, 0.45f);
	case ENavObjectKind::Planet: return FLinearColor(0.55f, 0.85f, 1.f);
	case ENavObjectKind::Moon: return FLinearColor(0.75f, 0.75f, 0.8f);
	case ENavObjectKind::Belt: return FLinearColor(0.7f, 0.6f, 0.5f);
	case ENavObjectKind::Station: return FLinearColor(0.6f, 1.f, 0.7f);
	case ENavObjectKind::Ship: return FLinearColor(1.f, 0.95f, 0.6f);
	case ENavObjectKind::Hostile: return FLinearColor(1.f, 0.3f, 0.25f);
	case ENavObjectKind::Stranger: return FLinearColor(0.93f, 0.93f, 1.f);
	case ENavObjectKind::Reading: return FLinearColor(0.45f, 1.f, 0.88f);
	case ENavObjectKind::Nebula: return FLinearColor(0.9f, 0.55f, 0.95f);
	default: return Warning;
	}
}

void AStarshipHUD::GatherNavObjects(bool bForce)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	// Walking every actor each frame is wasteful; bodies barely move between refreshes.
	const double Now = World->GetTimeSeconds();
	if (!bForce && NavObjects.Num() > 0 && Now - LastNavGatherTime < 0.25)
	{
		// Discard the precise position as soon as its track degrades, even between gathers.
		NavObjects.RemoveAll([this](const FNavObject& O)
		{
			if (SlonkCloak::CanTrack(O.Actor)) { return false; }
			if (O.Actor == NavTarget.Get()) { NavTarget = nullptr; }
			return true;
		});
		for (FNavObject& O : NavObjects)
		{
			if (O.Actor)
			{
				O.Location = O.Actor->GetActorLocation();
			}
		}
		return;
	}
	LastNavGatherTime = Now;
	NavObjects.Reset();

	bool bHaveStar = false;
	// Every star is listed; the nearest one is the system's sun for the markers.
	const APawn* OwnPawn = GetOwningPlayerController() ? GetOwningPlayerController()->GetPawn() : nullptr;
	const FVector Here = OwnPawn ? OwnPawn->GetActorLocation() : FVector::ZeroVector;
	double BestStarD = TNumericLimits<double>::Max();
	for (TActorIterator<AStarBody> It(World); It; ++It)
	{
		FNavObject O;
		O.Actor = *It;
		O.Label = It->StarName.IsEmpty() ? It->GetActorNameOrLabel() : It->StarName;
		O.Kind = ENavObjectKind::Star;
		O.Location = It->GetActorLocation();
		O.RadiusCm = It->GetRadiusCm();
		NavObjects.Add(O);
		const double D = FVector::DistSquared(O.Location, Here);
		if (!bHaveStar || D < BestStarD)
		{
			StarLocation = O.Location;
			BestStarD = D;
			bHaveStar = true;
		}
	}
	if (!bHaveStar)
	{
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			if (It->ActorHasTag(APlanetBody::StarTag))
			{
				FNavObject O;
				O.Actor = *It;
				O.Label = It->GetActorNameOrLabel();
				O.Kind = ENavObjectKind::Star;
				O.Location = It->GetActorLocation();
				O.RadiusCm = It->GetComponentsBoundingBox().GetExtent().GetMax();
				NavObjects.Add(O);
				StarLocation = O.Location;
				bHaveStar = true;
				break;
			}
		}
	}
	if (!bHaveStar)
	{
		StarLocation = FVector::ZeroVector;
	}

	for (TActorIterator<APlanetBody> It(World); It; ++It)
	{
		FNavObject O;
		O.Actor = *It;
		O.Label = It->GetDisplayName();
		O.Kind = It->IsMoon() ? ENavObjectKind::Moon : ENavObjectKind::Planet;
		O.Location = It->GetActorLocation();
		O.RadiusCm = It->GetRadiusCm();
		NavObjects.Add(O);
	}

	for (TActorIterator<ANebula> It(World); It; ++It)
	{
		FNavObject O;
		O.Actor = *It;
		O.Label = It->GetDisplayName();
		O.Kind = ENavObjectKind::Nebula;
		O.Location = It->GetActorLocation();
		O.RadiusCm = It->GetRadiusCm();
		NavObjects.Add(O);
	}

	// Stations, then ships.
	for (TActorIterator<ASpaceStation> It(World); It; ++It)
	{
		FNavObject O;
		O.Actor = *It;
		O.Label = It->GetDisplayName();
		O.Kind = ENavObjectKind::Station;
		O.Location = It->GetActorLocation();
		O.RadiusCm = It->GetBoundingRadiusCm();
		NavObjects.Add(O);
	}
	for (TActorIterator<AImpactor> It(World); It; ++It)
	{
		FNavObject O;
		O.Actor = *It;
		O.Label = It->GetDisplayName();
		O.Kind = ENavObjectKind::Target;
		O.Location = It->GetActorLocation();
		O.RadiusCm = It->Radius;
		NavObjects.Add(O);
	}
	for (TActorIterator<AGlassWorld> It(World); It; ++It)
	{
		FNavObject O;
		O.Actor = *It;
		O.Label = It->GetDisplayName();
		O.Kind = ENavObjectKind::Target;
		O.Location = It->GetActorLocation();
		O.RadiusCm = It->Radius;
		NavObjects.Add(O);
	}
	// What was on no chart.
	if (const UReadingsComponent* Found = UReadingsComponent::Of(this))
	{
		for (const UReadingsComponent::FHeld& H : Found->GetAll())
		{
			if (!H.IsListed()) { if (H.It.IsValid() && NavTarget.Get() == H.It.Get()) { NavTarget = nullptr; } continue; }   // (let be: no course is for it)
			FNavObject O; O.Actor = H.It.Get(); O.Label = UReadingsComponent::LabelOf(H); O.Kind = ENavObjectKind::Reading; O.Location = O.Actor->GetActorLocation(); O.RadiusCm = UReadingsComponent::SizeOf(H); NavObjects.Add(O);
		}
	}
	// Ships: those that say who they are, and of the rest what the bridge has of them.
	const UContactWatchComponent* Watch = UContactWatchComponent::Of(this);
	auto KindOfShip = [Watch](const ASpaceVessel* V)
	{
		const SlonkWatch::FHeld* H = Watch ? Watch->Find(V) : nullptr;
		if (H && (H->IsFoe() || H->Level() != SlonkWatch::ELevel::None)) { return ENavObjectKind::Hostile; }
		return H && H->Known < EContactKnown::Name ? ENavObjectKind::Stranger : ENavObjectKind::Ship;
	};
	for (TActorIterator<ABorgCube> It(World); It; ++It)
	{
		if (!UContactWatchComponent::Has(this, *It)) { if (NavTarget.Get() == Cast<AActor>(*It)) { NavTarget = nullptr; } continue; }
		FNavObject O;
		O.Actor = *It;
		O.Label = UContactWatchComponent::Label(this, *It);
		O.Kind = KindOfShip(*It);
		O.Location = It->GetActorLocation();
		O.RadiusCm = It->GetBoundingRadiusCm();
		NavObjects.Add(O);
	}
	for (TActorIterator<AProceduralStarship> It(World); It; ++It)
	{
		if (It->bReading) { continue; }
		if (It->IsAway() || !SlonkCloak::CanTrack(*It) || !UContactWatchComponent::Has(this, *It)) { if (NavTarget.Get() == Cast<AActor>(*It)) { NavTarget = nullptr; } continue; }   // out of the system on a run
		FNavObject O;
		O.Actor = *It;
		O.Label = UContactWatchComponent::Label(this, *It);
		O.Kind = KindOfShip(*It);
		O.Location = It->GetActorLocation();
		O.RadiusCm = It->GetBoundingRadiusCm();
		NavObjects.Add(O);
	}
	// The player's other craft: from the shuttle, the starship is the way home.
	for (TActorIterator<AStarshipPawn> It(World); It; ++It)
	{
		if (*It == OwnPawn) { continue; }
		FNavObject O;
		O.Actor = *It;
		O.Label = It->GetCraftName();
		O.Kind = ENavObjectKind::Ship;
		O.Location = It->GetActorLocation();
		// No standoff radius: the range shown is to the ship itself, which is what the shuttle pilot steers by.
		O.RadiusCm = 0.0;
		NavObjects.Add(O);
	}

	// The belt field (if the level has one) is the nav target; it parks itself on the belt nearest the ship.
	TActorIterator<ABeltField> FieldIt(World);
	if (FieldIt)
	{
		BeltRadiusCm = FieldIt->BeltRadiusCm;
		FNavObject O;
		O.Actor = *FieldIt;
		O.Label = TEXT("Asteroid belt");
		O.Kind = ENavObjectKind::Belt;
		O.Location = FieldIt->GetActorLocation();
		O.RadiusCm = FieldIt->CellSizeCm;
		NavObjects.Add(O);
		return;
	}

	// Otherwise the belt is the average orbit radius of the PCG belt asteroids, plus the nearest rock as a marker.
	double BeltSum = 0.0;
	int32 BeltCount = 0;
	ASpaceTarget* NearestRock = nullptr;
	double NearestDist = TNumericLimits<double>::Max();
	const AActor* Ship = PlayerOwner ? PlayerOwner->GetPawn() : nullptr;
	for (TActorIterator<ASpaceTarget> It(World); It; ++It)
	{
		if (!It->GetActorNameOrLabel().StartsWith(TEXT("BeltAsteroid")))
		{
			continue;
		}
		BeltSum += FVector::Dist2D(It->GetActorLocation(), StarLocation);
		++BeltCount;
		if (Ship)
		{
			const double D = FVector::DistSquared(It->GetActorLocation(), Ship->GetActorLocation());
			if (D < NearestDist)
			{
				NearestDist = D;
				NearestRock = *It;
			}
		}
	}
	BeltRadiusCm = BeltCount > 0 ? BeltSum / BeltCount : 0.0;
	if (NearestRock)
	{
		FNavObject O;
		O.Actor = NearestRock;
		O.Label = TEXT("Asteroid belt");
		O.Kind = ENavObjectKind::Belt;
		O.Location = NearestRock->GetActorLocation();
		O.RadiusCm = NearestRock->Radius;
		NavObjects.Add(O);
	}
}

bool AStarshipHUD::SetNavTargetActor(AActor* Actor)
{
	GatherNavObjects(true);
	for (const FNavObject& O : NavObjects)
	{
		if (O.Actor == Actor)
		{
			NavTarget = Actor;
			return true;
		}
	}
	return false;
}

bool AStarshipHUD::SetNavTargetByName(const FString& Name)
{
	GatherNavObjects(true);
	// An exact label wins ("Caerulea" is the giant, not whichever of its moons the list happens to hold first),
	// the nearest of several exact matches (patrol ships share names across systems), then a substring match
	// for shorthand.
	const APawn* OwnPawn = GetOwningPlayerController() ? GetOwningPlayerController()->GetPawn() : nullptr;
	const FVector Here = OwnPawn ? OwnPawn->GetActorLocation() : FVector::ZeroVector;
	AActor* Exact = nullptr;
	double ExactD = TNumericLimits<double>::Max();
	for (const FNavObject& O : NavObjects)
	{
		if (O.Actor && O.Label.Equals(Name, ESearchCase::IgnoreCase))
		{
			const double D = FVector::DistSquared(O.Location, Here);
			if (D < ExactD) { ExactD = D; Exact = O.Actor; }
		}
	}
	if (Exact)
	{
		NavTarget = Exact;
		return true;
	}
	for (const FNavObject& O : NavObjects)
	{
		if (O.Actor && (O.Actor->GetName().Contains(Name) || O.Label.Contains(Name)))
		{
			NavTarget = O.Actor;
			return true;
		}
	}
	return false;
}

void AStarshipHUD::CycleNavTarget()
{
	GatherNavObjects(true);
	if (NavObjects.Num() == 0)
	{
		NavTarget = nullptr;
		return;
	}
	int32 Index = INDEX_NONE;
	for (int32 i = 0; i < NavObjects.Num(); ++i)
	{
		if (NavObjects[i].Actor == NavTarget.Get())
		{
			Index = i;
			break;
		}
	}
	// Order: star, planets, moons, belt; wrap to "none" after the last entry. Bodies of other systems are
	// skipped (their star is the way there).
	const APawn* OwnPawn = GetOwningPlayerController() ? GetOwningPlayerController()->GetPawn() : nullptr;
	const FVector Here = OwnPawn ? OwnPawn->GetActorLocation() : FVector::ZeroVector;
	for (int32 Next = Index + 1; Next < NavObjects.Num(); ++Next)
	{
		if (IsNavListed(NavObjects[Next], FVector::Dist(NavObjects[Next].Location, Here)) && PassesNavFilter(NavObjects[Next].Kind))
		{
			NavTarget = NavObjects[Next].Actor;
			return;
		}
	}
	NavTarget = nullptr;
}

bool AStarshipHUD::PassesNavFilter(ENavObjectKind Kind) const
{
	switch (NavFilter)
	{
	case ENavFilter::Stars: return Kind == ENavObjectKind::Star;
	case ENavFilter::Worlds: return Kind == ENavObjectKind::Planet;
	case ENavFilter::Moons: return Kind == ENavObjectKind::Moon;
	case ENavFilter::Stations: return Kind == ENavObjectKind::Station;
	case ENavFilter::Ships: return Kind == ENavObjectKind::Ship || Kind == ENavObjectKind::Hostile || Kind == ENavObjectKind::Stranger || Kind == ENavObjectKind::Reading;
	case ENavFilter::Nebulae: return Kind == ENavObjectKind::Nebula || Kind == ENavObjectKind::Belt;
	default: return true;
	}
}

void AStarshipHUD::CycleNavFilter()
{
	NavFilter = static_cast<ENavFilter>((static_cast<uint8>(NavFilter) + 1) % 7);
}

bool AStarshipHUD::SetNavFilterByName(const FString& Name)
{
	const FString N = Name.ToLower();
	if (N == TEXT("all") || N == TEXT("off") || N == TEXT("none")) { NavFilter = ENavFilter::All; }
	else if (N.StartsWith(TEXT("star")) || N.StartsWith(TEXT("sun"))) { NavFilter = ENavFilter::Stars; }
	else if (N.StartsWith(TEXT("world")) || N.StartsWith(TEXT("planet")) || N.StartsWith(TEXT("bod"))) { NavFilter = ENavFilter::Worlds; }
	else if (N.StartsWith(TEXT("moon"))) { NavFilter = ENavFilter::Moons; }
	else if (N.StartsWith(TEXT("station")) || N.StartsWith(TEXT("base"))) { NavFilter = ENavFilter::Stations; }
	else if (N.StartsWith(TEXT("ship")) || N.StartsWith(TEXT("vessel"))) { NavFilter = ENavFilter::Ships; }
	else if (N.StartsWith(TEXT("nebula")) || N.StartsWith(TEXT("belt")) || N.StartsWith(TEXT("field"))) { NavFilter = ENavFilter::Nebulae; }
	else { return false; }
	return true;
}

FString AStarshipHUD::NavFilterName() const
{
	switch (NavFilter)
	{
	case ENavFilter::Stars: return TEXT("STARS");
	case ENavFilter::Worlds: return TEXT("WORLDS");
	case ENavFilter::Moons: return TEXT("MOONS");
	case ENavFilter::Stations: return TEXT("STATIONS");
	case ENavFilter::Ships: return TEXT("SHIPS");
	case ENavFilter::Nebulae: return TEXT("NEBULAE & BELTS");
	default: return TEXT("ALL");
	}
}

FLinearColor AStarshipHUD::NavTargetColor() const
{
	const float Pulse = 0.5f + 0.5f * FMath::Sin(NavTime * 4.f);
	return FMath::Lerp(FLinearColor(1.f, 1.f, 1.f, 1.f), FLinearColor(Accent.R, Accent.G, Accent.B, 1.f), Pulse * 0.7f);
}

bool AStarshipHUD::IsNavListed(const FNavObject& O, double Dist) const
{
	return O.Kind == ENavObjectKind::Star || O.Kind == ENavObjectKind::Nebula || Dist < FarSystemCm;
}

void AStarshipHUD::DrawCircle(float CX, float CY, float R, const FLinearColor& Color, int32 Segments, float Thickness)
{
	DrawEllipse(CX, CY, R, R, Color, Segments, Thickness);
}

void AStarshipHUD::DrawArc(float CX, float CY, float R, float FromDeg, float ToDeg, const FLinearColor& Color, int32 Segments, float Thickness)
{
	float PX = CX + R * FMath::Cos(FMath::DegreesToRadians(FromDeg)), PY = CY + R * FMath::Sin(FMath::DegreesToRadians(FromDeg));
	for (int32 i = 1; i <= Segments; ++i)
	{
		const float A = FMath::DegreesToRadians(FMath::Lerp(FromDeg, ToDeg, (float)i / Segments));
		const float X = CX + R * FMath::Cos(A), Y = CY + R * FMath::Sin(A);
		DrawLine(PX, PY, X, Y, Color, Thickness);
		PX = X; PY = Y;
	}
}

void AStarshipHUD::DrawEllipse(float CX, float CY, float RX, float RY, const FLinearColor& Color, int32 Segments, float Thickness)
{
	float PX = CX + RX, PY = CY;
	for (int32 i = 1; i <= Segments; ++i)
	{
		const float A = 2.f * PI * i / Segments;
		const float X = CX + RX * FMath::Cos(A);
		const float Y = CY + RY * FMath::Sin(A);
		DrawLine(PX, PY, X, Y, Color, Thickness);
		PX = X;
		PY = Y;
	}
}

/** A star of the catalogue nobody has been to yet: by its system's chart, not its label (a charted system keeps
 *  its catalogue number until it is named). */
static bool IsUnchartedStar(const FNavObject& O)
{
	if (O.Kind != ENavObjectKind::Star || !O.Actor) { return false; }
	const AStarSystem* Sys = Cast<AStarSystem>(O.Actor->GetAttachParentActor());
	return Sys && !Sys->bCharted;
}

void AStarshipHUD::DrawNavMarkers(const AActor* Ship, float UIScale)
{
	GatherNavObjects();
	if (!Canvas || !Ship) { return; }
	const FVector ShipLoc = Ship->GetActorLocation();
	const float CX = Canvas->ClipX * 0.5f, CY = Canvas->ClipY * 0.5f;
	const float EdgeMargin = 36.f * UIScale;
	NavTime += GetWorld()->GetDeltaSeconds();
	Taken.Add(FBox2D(FVector2D(CX, CY) - FVector2D(14.f * UIScale), FVector2D(CX, CY) + FVector2D(14.f * UIScale)));   // (the reticle)
	const double FocalPx = ViewNow().Focal;

	// The marks are drawn as they are come to; their names after, those that matter most first, each where there is
	// room for it.
	struct FName_ { FString Text; FLinearColor Color; FVector2D At; float Off, Size; int32 Rank; double Dist; bool bTick; int32 Mark; };
	TArray<FName_> Names;
	auto RankOf = [](const FNavObject& O) { switch (O.Kind) { case ENavObjectKind::Hostile: return 1; case ENavObjectKind::Stranger: case ENavObjectKind::Ship: case ENavObjectKind::Reading: return 2; case ENavObjectKind::Station: return 3; case ENavObjectKind::Planet: return 4; case ENavObjectKind::Star: return IsUnchartedStar(O) ? 9 : 5; case ENavObjectKind::Moon: return 6; case ENavObjectKind::Nebula: return 7; default: return 8; } };

	for (const FNavObject& O : NavObjects)
	{
		const bool bIsNavTarget = NavTarget.IsValid() && O.Actor == NavTarget.Get(), bPointed = Pointed.IsValid() && O.Actor == Pointed.Get();
		bool bOver = false; const double Dist = FVector::Dist(O.Location, ShipLoc), Range = RangeTo(O, Ship, &bOver);
		if (bOver) { continue; }   // (the world under us wants no pointing out)
		// Another system's planets and stations all project onto its star from here: only the star is marked.
		if (!bIsNavTarget && !IsNavListed(O, Dist)) { continue; }
		if (!bIsNavTarget && !PassesNavFilter(O.Kind)) { continue; }
		FLinearColor Color = KindColor(O.Kind);
		// An uncharted sun of the catalogue is a fainter thing on the display until the ship has been there.
		if (IsUnchartedStar(O)) { Color = FLinearColor(Color.R * 0.6f, Color.G * 0.6f, Color.B * 0.6f, Color.A * 0.75f); }
		if (bIsNavTarget) { Color = NavTargetColor(); }
		else if (bPointed) { Color = FLinearColor(1.f, 1.f, 1.f, 1.f); }

		// Project; Project() returns Z > 0 when in front of the camera.
		const FVector Screen = Project(O.Location);
		const bool bInFront = Screen.Z > 0.f;
		const bool bOnScreen = bInFront && Screen.X >= 0.f && Screen.X <= Canvas->ClipX && Screen.Y >= 0.f && Screen.Y <= Canvas->ClipY;

		// Under the display's own parts a mark could not be told from what is written there. An enemy is pointed at from the
		// edge of them, as if it were out of the view.
		const FVector2D At(Screen.X, Screen.Y);
		// (Behind what is on the main viewer nothing is marked, nor pointed at: it is straight ahead, and the captain has put that there. The captain's own display lies low, and what is
		// behind it is pointed at from there like what is behind the other parts, the nav target as well.)
		if (bOnScreen && IsBehindViewer(At)) { continue; }
		bool bUnder = false, bGlass = false; for (int32 k = 0; k < Reserved && bOnScreen; ++k) { const bool bIn = Taken[k].IsInside(At); bUnder |= bIn; bGlass |= bIn && k >= Parts.Num(); }
		if (bUnder && !bIsNavTarget && O.Kind != ENavObjectKind::Hostile) { continue; }

		if (bOnScreen && (!bUnder || (bIsNavTarget && !bGlass)))
		{
			// A diamond on what is far, and round a ship or a station; a world near enough to be seen as one is its own
			// mark, and the course's ring goes round it. What fills the view has none. (A nebula or a belt has no edge
			// to be seen by, however near.)
			const bool bGlobe = O.Kind == ENavObjectKind::Star || O.Kind == ENavObjectKind::Planet || O.Kind == ENavObjectKind::Moon;
			const double Body = O.Kind == ENavObjectKind::Nebula || O.Kind == ENavObjectKind::Belt ? 0.0 : Dist > O.RadiusCm ? FocalPx * O.RadiusCm / FMath::Sqrt(FMath::Max(Dist * Dist - O.RadiusCm * O.RadiusCm, 1.0)) : 1.0e6;
			const bool bLarge = Body > 22.f * UIScale, bDisc = bGlobe && bLarge;
			if (Body > Canvas->ClipY * 0.46f) { continue; }
			const float S = bDisc ? (float)Body : FMath::Max((float)Body, (bIsNavTarget ? 14.f : 8.f) * UIScale);
			if (!bDisc)
			{
				const float Thick = bIsNavTarget ? 2.5f : bPointed ? 2.f : 1.f;
				DrawLine(Screen.X - S, Screen.Y, Screen.X, Screen.Y - S, Color, Thick);
				DrawLine(Screen.X, Screen.Y - S, Screen.X + S, Screen.Y, Color, Thick);
				DrawLine(Screen.X + S, Screen.Y, Screen.X, Screen.Y + S, Color, Thick);
				DrawLine(Screen.X, Screen.Y + S, Screen.X - S, Screen.Y, Color, Thick);
			}
			float Off = S + 5.f * UIScale;
			// (Under the pointer a world has a ring, as a mark has its own.)
			if (bPointed && bDisc && !bIsNavTarget) { DrawCircle(Screen.X, Screen.Y, S + 6.f * UIScale, FLinearColor(1.f, 1.f, 1.f, 0.7f), 64, 1.5f); }
			Marks.Add({ O.Actor, At, FMath::Max(S, 13.f * UIScale) });
			if (!bLarge) { Taken.Add(FBox2D(At - FVector2D(S), At + FVector2D(S))); }
			if (bIsNavTarget)
			{
				// The nav target's own mark: a broken ring round it with four diagonal ticks, pulsing between white and
				// the accent, and its label in the larger font. Apart from the kind-coloured diamonds, and from the
				// orange corner box of the weapons lock.
				const float R = bLarge ? S + 14.f * UIScale : S * 1.5f + 8.f * UIScale, Half = bLarge ? 14.f : 32.f;
				for (int32 q = 0; q < 4; ++q)
				{
					const float Mid = 45.f + 90.f * q;
					DrawArc(Screen.X, Screen.Y, R, Mid - Half, Mid + Half, Color, 10, 2.f);
					const float A = FMath::DegreesToRadians(Mid);
					DrawLine(Screen.X + R * FMath::Cos(A), Screen.Y + R * FMath::Sin(A), Screen.X + (R + 7.f * UIScale) * FMath::Cos(A), Screen.Y + (R + 7.f * UIScale) * FMath::Sin(A), Color, 2.f);
				}
				Off = R + 10.f * UIScale;
			}
			Names.Add({ FString::Printf(TEXT("%s   %s"), *O.Label, *FormatDistance(Range)), Color, At, Off, (bIsNavTarget ? 14.f : 11.5f) * UIScale, bIsNavTarget || bPointed ? 0 : RankOf(O), Dist, IsScanned(O), Marks.Num() - 1 });
			continue;
		}

		// Off-screen: arrow on the screen edge pointing toward it. Behind the camera flips the direction.
		FVector2D Dir(Screen.X - CX, Screen.Y - CY);
		if (!bInFront) { Dir *= -1.f; }
		if (Dir.IsNearlyZero()) { Dir = FVector2D(0.f, -1.f); }
		Dir.Normalize();
		// Intersect with the inset rectangle, and come in from there past what the display has at the edge.
		const float HalfW = CX - EdgeMargin, HalfH = CY - EdgeMargin;
		const float TX = FMath::Abs(Dir.X) > KINDA_SMALL_NUMBER ? HalfW / FMath::Abs(Dir.X) : TNumericLimits<float>::Max();
		const float TY = FMath::Abs(Dir.Y) > KINDA_SMALL_NUMBER ? HalfH / FMath::Abs(Dir.Y) : TNumericLimits<float>::Max();
		const bool bEnemy = O.Kind == ENavObjectKind::Hostile;
		const float A = (bIsNavTarget ? 14.f : bEnemy ? 13.f : 8.f) * UIScale, Clear = 16.f * UIScale;
		float Tm = FMath::Min(TX, TY);
		FVector2D P(CX + Dir.X * Tm, CY + Dir.Y * Tm);
		for (int32 Try = 0; Try < 2; ++Try)
		{
			for (int32 k = 0; k < Reserved; ++k)
			{
				const FBox2D B = Taken[k].ExpandBy(Clear);
				if (!B.IsInside(P)) { continue; }
				// The nearest crossing of that part's edge on the way in to the middle.
				float In = 0.f;
				if (Dir.X != 0.0) { for (double X : { B.Min.X, B.Max.X }) { const float t = (float)((X - CX) / Dir.X); const double Y = CY + Dir.Y * t; if (t > 0.f && t < Tm && Y >= B.Min.Y - 1.0 && Y <= B.Max.Y + 1.0) { In = FMath::Max(In, t); } } }
				if (Dir.Y != 0.0) { for (double Y : { B.Min.Y, B.Max.Y }) { const float t = (float)((Y - CY) / Dir.Y); const double X = CX + Dir.X * t; if (t > 0.f && t < Tm && X >= B.Min.X - 1.0 && X <= B.Max.X + 1.0) { In = FMath::Max(In, t); } } }
				if (In > 0.f) { Tm = In - 1.f; P = FVector2D(CX + Dir.X * Tm, CY + Dir.Y * Tm); }
			}
		}
		Taken.Add(FBox2D(P - FVector2D(A), P + FVector2D(A)));
		Marks.Add({ O.Actor, P, FMath::Max(A, 13.f * UIScale) });
		const FVector2D Perp(-Dir.Y, Dir.X);
		if (bIsNavTarget)
		{
			// Double chevron for the nav target, in its pulsing colour.
			for (int32 k = 0; k < 2; ++k)
			{
				const FVector2D Tip = P + Dir * (A - k * A * 0.6f);
				const FVector2D L = Tip - Dir * A * 0.6f + Perp * A * 0.75f;
				const FVector2D R = Tip - Dir * A * 0.6f - Perp * A * 0.75f;
				DrawLine(Tip.X, Tip.Y, L.X, L.Y, Color, 2.5f);
				DrawLine(Tip.X, Tip.Y, R.X, R.Y, Color, 2.5f);
			}
		}
		else
		{
			const FVector2D Tip = P + Dir * A;
			const FVector2D L = P - Dir * A * 0.4f + Perp * A * 0.6f;
			const FVector2D R = P - Dir * A * 0.4f - Perp * A * 0.6f;
			DrawLine(Tip.X, Tip.Y, L.X, L.Y, Color, 1.5f);
			DrawLine(Tip.X, Tip.Y, R.X, R.Y, Color, 1.5f);
			DrawLine(L.X, L.Y, R.X, R.Y, Color, 1.5f);
		}
		// (Of the suns out of sight only those the ship has been to are named: the chart has the rest.)
		if (bIsNavTarget || bEnemy || (O.Kind == ENavObjectKind::Star && !IsUnchartedStar(O))) { Names.Add({ FString::Printf(TEXT("%s   %s"), *O.Label, *FormatDistance(Range)), Color, P - Dir * A * 0.5f, A + 8.f * UIScale, (bIsNavTarget ? 14.f : 11.5f) * UIScale, bIsNavTarget ? 0 : 5, Dist, false, Marks.Num() - 1 }); }
	}

	Names.Sort([](const FName_& A, const FName_& B) { return A.Rank != B.Rank ? A.Rank < B.Rank : A.Dist < B.Dist; });
	const float Rim = 6.f * UIScale;
	const FBox2D Within(FVector2D(Rim, Rim), FVector2D(Canvas->ClipX - Rim, Canvas->ClipY - Rim));
	for (const FName_& N : Names)
	{
		if (!PlaceName(N.Text, N.Color, N.At, N.Off, N.Size, Within, N.Rank == 0)) { continue; }
		const FBox2D& B = Taken.Last();
		if (Marks.IsValidIndex(N.Mark)) { Marks[N.Mark].Name = B; }
		if (!N.bTick) { continue; }
		DrawTick(B.Min.X + 4.f * UIScale, B.Max.Y + 3.f * UIScale, 7.f * UIScale, N.Color);
	}
	// (A world that fills the view has no mark: it is named where the pointer is on it.)
	if (Pointed.IsValid() && !Marks.ContainsByPredicate([this](const FNavMark& M) { return M.Of == Pointed; }))
	{
		if (const FNavObject* O = NavObjects.FindByPredicate([this](const FNavObject& X) { return X.Actor == Pointed.Get(); })) { PlaceName(FString::Printf(TEXT("%s   %s"), *O->Label, *FormatDistance(RangeTo(*O, Ship))), FLinearColor::White, PointedAt, 22.f * UIScale, 11.5f * UIScale, Within, true); }
	}
}

FVector2D AStarshipHUD::MinimapProject(const FVector& Relative, double Scale, const FVector2D& Mid, float YawDeg) const
{
	// Rotate the orbital plane so "up" on the map is north (or the ship's heading), then tilt it.
	const FVector R = FRotator(0.f, -YawDeg, 0.f).RotateVector(Relative);
	const float Tilt = FMath::DegreesToRadians(MinimapTilt);
	const double X = R.Y * Scale;                                   // east to the right
	const double Y = -R.X * Scale * FMath::Cos(Tilt) - R.Z * Scale * FMath::Sin(Tilt); // north up, height lifts the dot
	return Mid + FVector2D(X, Y);
}

const FCornerMap& AStarshipHUD::LayMap(const AActor* From, const FVector2D& At, float UIScale)
{
	if (!Map) { Map = MakeShared<FCornerMap>(); }
	MapAt = GFrameCounter; MakeMap(From, *Map);
	for (const FCornerMap::FBody& B : Map->Bodies) { Marks.Add({ B.Of, At + FVector2D(B.At) * UIScale, 9.f * UIScale }); }
	return *Map;
}

TSharedRef<const FCornerMap> AStarshipHUD::MapFor(const AActor* From)
{
	GatherNavObjects(); const TSharedRef<FCornerMap> M = MakeShared<FCornerMap>(); MakeMap(From, *M); return M;
}

void AStarshipHUD::MakeMap(const AActor* From, FCornerMap& M) const
{
	M = FCornerMap(); if (!From) { return; }
	constexpr double W = UFlightDisplay::MapW, H = UFlightDisplay::MapH; const FVector2D Mid(W * 0.5, H * 0.52); const double MaxR = MapReachCm(From), Scale = (W * 0.46) / MaxR; const float Yaw = bMinimapHeadingUp ? From->GetActorRotation().Yaw : 0.f;
	M.Mid = FVector2f(Mid); M.Flat = FMath::Cos(FMath::DegreesToRadians(MinimapTilt)); M.Belt = (float)(BeltRadiusCm * Scale);
	// Orbit rings: one for each distinct radius of a world's orbit.
	for (const FNavObject& O : NavObjects) { if (O.Kind == ENavObjectKind::Planet) { const float R = (float)(FVector::Dist2D(O.Location, StarLocation) * Scale); if (R < W && !M.Orbits.ContainsByPredicate([R](float E) { return FMath::Abs(E - R) < R * 0.05f; })) { M.Orbits.Add(R); } } }
	auto Put = [&](const FVector& Where, FVector2f& P, FVector2f& Foot) { const FVector Rel = Where - StarLocation; P = FVector2f(MinimapProject(Rel, Scale, Mid, Yaw)); Foot = FVector2f(MinimapProject(FVector(Rel.X, Rel.Y, 0.0), Scale, Mid, Yaw)); };
	for (const FNavObject& O : NavObjects)
	{
		if (O.Kind == ENavObjectKind::Belt || O.Actor == From) { continue; }   // (the ship has a mark of her own)
		FCornerMap::FBody B; Put(O.Location, B.At, B.Foot); if (B.At.X < 0.f || B.At.X > W || B.At.Y < 0.f || B.At.Y > H) { continue; }   // off the map (another system's sun)
		B.bTo = NavTarget.IsValid() && O.Actor == NavTarget.Get(); B.bPointed = Pointed.IsValid() && O.Actor == Pointed.Get();
		// The filter applies here too; the suns stay as the map's frame.
		if (!B.bTo && O.Kind != ENavObjectKind::Star && !PassesNavFilter(O.Kind)) { continue; }
		// An uncharted sun of the catalogue is a fainter thing on the display until the ship has been there.
		B.Of = O.Actor; B.Kind = O.Kind; B.Name = O.Label; B.Color = KindColor(O.Kind); if (IsUnchartedStar(O)) { B.bFaint = true; B.Color = FLinearColor(B.Color.R * 0.6f, B.Color.G * 0.6f, B.Color.B * 0.6f, B.Color.A * 0.75f); }
		B.Orbit = O.Kind == ENavObjectKind::Planet ? (float)(FVector::Dist2D(O.Location, StarLocation) * Scale) : 0.f; B.bScanned = IsScanned(O);
		M.Bodies.Add(MoveTemp(B));
	}
	Put(From->GetActorLocation(), M.Ship, M.Foot); M.Tip = FVector2f(MinimapProject(From->GetActorLocation() - StarLocation + From->GetActorForwardVector() * (MaxR * 0.08), Scale, Mid, Yaw)); M.bThere = true;
}

void AStarshipHUD::DrawMinimap(const AActor* Ship, float UIScale)
{
	if (!Canvas || !Ship)
	{
		return;
	}
	if (!bShowNavMarkers)
	{
		GatherNavObjects();
	}
	// (Under its head, which the flight display draws.)
	const float W = UFlightDisplay::MapW * UIScale, H = UFlightDisplay::MapH * UIScale;
	const float X0 = Canvas->ClipX - W - (UFlightDisplay::MapEdge + UFlightDisplay::MapIn(Cast<AStarshipPawn>(Ship) != nullptr)) * UIScale, Y0 = Canvas->ClipY - H - UFlightDisplay::MapEdge * UIScale;
	const FCornerMap& M = LayMap(Ship, FVector2D(X0, Y0), UIScale);
	// (Drawn, it is the corner display's, as every tab is.)
	if (IsCornerDrawn()) { return; }
	auto On = [&](const FVector2f& P) { return FVector2D(X0, Y0) + FVector2D(P) * UIScale; };
	{
		FCanvasTileItem Bg(FVector2D(X0, Y0), FVector2D(W, H), FLinearColor(0.f, 0.004f, 0.018f, 0.72f));
		Bg.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(Bg);
	}
	// The map's names keep off each other, as the view's do.
	TArray<FBox2D> InView = MoveTemp(Taken); Taken.Reset();
	struct FMapName { FString Text; FLinearColor Color; FVector2D At; float Off; int32 Rank; };
	TArray<FMapName> Names;

	const FVector2D Mid = On(M.Mid);
	const FLinearColor OrbitColor(0.4f, 0.6f, 0.8f, 0.35f);
	for (const float R : M.Orbits) { DrawEllipse(Mid.X, Mid.Y, R * UIScale, R * UIScale * M.Flat, OrbitColor, 64, 1.f); }
	if (M.Belt > 0.f)
	{
		const FLinearColor BeltColor(0.7f, 0.6f, 0.5f, 0.5f);
		// Dashed: draw every other segment.
		const int32 Segments = 72; const float R = M.Belt * UIScale;
		for (int32 i = 0; i < Segments; i += 2)
		{
			const float A0 = 2.f * PI * i / Segments, A1 = 2.f * PI * (i + 1) / Segments;
			DrawLine(Mid.X + R * FMath::Cos(A0), Mid.Y + R * M.Flat * FMath::Sin(A0), Mid.X + R * FMath::Cos(A1), Mid.Y + R * M.Flat * FMath::Sin(A1), BeltColor, 2.f);
		}
	}

	// Bodies: a vertical stem from the orbital plane shows height; dot size follows radius.
	for (const FCornerMap::FBody& B : M.Bodies)
	{
		const FVector2D P = On(B.At), Base = On(B.Foot); const FLinearColor& Color = B.Color; const float Dot = (B.Kind == ENavObjectKind::Star ? 5.f : B.Kind == ENavObjectKind::Moon ? 1.5f : 3.f) * UIScale;
		if (FMath::Abs(P.Y - Base.Y) > 1.f)
		{
			DrawLine(Base.X, Base.Y, P.X, P.Y, FLinearColor(Color.R, Color.G, Color.B, 0.3f), 1.f);
		}
		if (B.bTo)
		{
			DrawCircle(P.X, P.Y, Dot + 5.f * UIScale, NavTargetColor(), 16, 2.f);
		}
		else if (B.bPointed) { DrawCircle(P.X, P.Y, Dot + 4.f * UIScale, FLinearColor::White, 16, 1.5f); }
		Canvas->K2_DrawPolygon(nullptr, P, FVector2D(Dot, Dot), 12, Color);
		if (B.bTo || B.Kind == ENavObjectKind::Star || B.Kind == ENavObjectKind::Planet)
		{
			Names.Add({ B.Name, B.bTo ? NavTargetColor() : FLinearColor(Color.R, Color.G, Color.B, 0.85f), P, Dot + (B.bTo ? 8.f : 3.f) * UIScale, B.bTo ? 0 : B.Kind == ENavObjectKind::Star ? 2 : 3 });
		}
	}

	// The ship: blinking dot with a heading tick and its own stem.
	{
		const FVector2D P = On(M.Ship), Base = On(M.Foot), Tip = On(M.Tip);
		const float Blink = 0.6f + 0.4f * FMath::Sin(NavTime * 8.f);
		const FLinearColor ShipColor(Accent.R, Accent.G, Accent.B, Blink);
		DrawLine(Base.X, Base.Y, P.X, P.Y, FLinearColor(Accent.R, Accent.G, Accent.B, 0.35f), 1.f);
		DrawLine(P.X, P.Y, Tip.X, Tip.Y, ShipColor, 1.5f);
		Canvas->K2_DrawPolygon(nullptr, P, FVector2D(3.f * UIScale, 3.f * UIScale), 10, ShipColor);
		Names.Add({ TEXT("YOU"), FLinearColor(Accent.R, Accent.G, Accent.B, 1.f), P, 6.f * UIScale, 1 });
	}

	Names.StableSort([](const FMapName& A, const FMapName& B) { return A.Rank < B.Rank; });
	const FBox2D Within(FVector2D(X0 + 2.f, Y0 + 2.f), FVector2D(X0 + W - 2.f, Y0 + H - 2.f));
	for (const FMapName& N : Names) { PlaceName(N.Text, N.Color, N.At, N.Off, 9.5f * UIScale, Within, N.Rank <= 1); }
	Taken = MoveTemp(InView);
}

bool AStarshipHUD::GetNavTargetInfo(FNavObject& Out)
{
	if (!NavTarget.IsValid())
	{
		return false;
	}
	GatherNavObjects(true);
	for (const FNavObject& O : NavObjects)
	{
		if (O.Actor == NavTarget.Get())
		{
			Out = O;
			return true;
		}
	}
	return false;
}

// ---------------------------------------------------------------------------------------------------------------------
// Science

UScienceLogSubsystem* AStarshipHUD::ScienceLog() const
{
	const UWorld* World = GetWorld();
	return World && World->GetGameInstance() ? World->GetGameInstance()->GetSubsystem<UScienceLogSubsystem>() : UScienceLogSubsystem::StandIn.Get();
}

bool AStarshipHUD::IsScanned(const FNavObject& O) const
{
	const UScienceLogSubsystem* Log = ScienceLog();
	return Log && O.Actor && Log->IsScanned(UScienceScannerComponent::KeyFor(O.Actor, O.Label));
}

void AStarshipHUD::DrawTick(float X, float Y, float Size, const FLinearColor& Color)
{
	DrawLine(X, Y, X + Size * 0.4f, Y + Size * 0.5f, Color, 1.5f);
	DrawLine(X + Size * 0.4f, Y + Size * 0.5f, X + Size, Y - Size * 0.5f, Color, 1.5f);
}

/** What is being scanned, as the bridge calls it: a ship's own name is only known when the scan is done. */
static FString ShownLabel(const UScienceScannerComponent* Scanner)
{
	const AActor* A = Scanner->GetTarget();
	return Cast<ASpaceVessel>(A) ? UContactWatchComponent::Label(Scanner, A) : Scanner->GetTargetLabel();
}

void AStarshipHUD::ReadScience(const AStarshipPawn& Ship, FFlightBlock& Into)
{
	using namespace Lcars;
	UScienceLogSubsystem* Log = ScienceLog();
	if (!Log) { return; }
	FString System; TArray<FString> Keys;
	UScienceScannerComponent::SurveyKeys(GetWorld(), Ship.GetActorLocation(), System, Keys);
	FFlightLine& Points = Into.Add(TEXT("Science"), FString::Printf(TEXT("%d points, %s"), Log->TotalPoints(), *Log->RatingTitle()), 2);
	if (Keys.Num() > 0) { Points.With(FString::Printf(TEXT("the survey of %s: %d of %d"), *System, Log->CountScanned(Keys), Keys.Num())); }

	const UScienceScannerComponent* Scanner = Ship.Scanner;
	if (Scanner && Scanner->IsBusy())
	{
		const bool bHeld = Scanner->GetState() == EScanState::Held;
		Into.Add(TEXT("Scan"), FString::Printf(TEXT("%d%%"), FMath::RoundToInt(Scanner->GetProgress() * 100.f)), 0, bHeld ? Orange : Sky).Bar(Scanner->GetProgress(), bHeld ? Orange : Sky)
			.With(bHeld ? FString::Printf(TEXT("%s: held, %s"), *ShownLabel(Scanner), *Scanner->GetStatusText()) : ShownLabel(Scanner));
		return;
	}
	// Idle: say what Enter would scan and whether it is in range.
	if (Ship.Movement && Ship.Movement->bLanded) { Into.Add(TEXT("Scan"), TEXT("the landing site"), 1, Gold).With(TEXT("Enter surveys it")); return; }
	AActor* Candidate = Ship.Weapons ? Ship.Weapons->LockedTarget.Get() : nullptr;
	FString Label = Candidate ? Candidate->GetActorNameOrLabel() : FString();
	if (const ASpaceVessel* V = Cast<ASpaceVessel>(Candidate)) { Label = V->GetDisplayName(); }
	if (const ASpaceTarget* Tg = Cast<ASpaceTarget>(Candidate)) { Label = Tg->GetDisplayName(); }   // a rock by its name, as the scan files it
	if (!Candidate)
	{
		FNavObject Info;
		if (GetNavTargetInfo(Info)) { Candidate = Info.Actor; Label = Info.Label; }
		if (const ASpaceVessel* V = Cast<ASpaceVessel>(Candidate)) { Label = V->GetDisplayName(); }
	}
	EScanKind Kind;
	if (Scanner && Candidate && UScienceScannerComponent::ClassifyTarget(Candidate, Kind))
	{
		double Dist, Range;
		const bool bIn = Scanner->InRange(Candidate, Kind, Dist, Range);
		// (A ship nobody has put a name to yet is not said to be in the log, though it may turn out that she is.)
		const bool bDone = UContactWatchComponent::KnownOf(this, Candidate) == EContactKnown::Name && Log->IsScanned(UScienceScannerComponent::KeyFor(Candidate, Label));
		Into.Add(TEXT("Scan"), (Cast<ASpaceVessel>(Candidate) ? UContactWatchComponent::Label(this, Candidate) : Label).ToUpper(), 1, bIn && !bDone ? Gold : Dim).With(bDone ? FString(TEXT("catalogued")) : bIn ? FString(TEXT("in range: Enter scans it")) : !UContactWatchComponent::Has(&Ship, Candidate) ? FString(TEXT("out of sight")) : FString::Printf(TEXT("close to %s; %s now"), *FormatDistance(Range), *FormatDistance(FMath::Max(Dist, 0.0))));
	}
}
