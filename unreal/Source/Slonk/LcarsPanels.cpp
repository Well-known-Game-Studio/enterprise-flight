// Slonk - the main menu, controls, settings, science log and the ship's boards.

#include "LcarsPanels.h"
#include "Orders.h"
#include "FleetCompany.h"
#include "SnareComponent.h"
#include "HailPanel.h"
#include "CloakContact.h"
#include "ContactWatch.h"
#include "CrewPanel.h"
#include "CrewSpeech.h"
#include "MissionPanel.h"
#include "SlonkUIRoot.h"
#include "StarChartPanel.h"
#include "StarshipPawn.h"
#include "PersonPawn.h"
#include "ReadingsComponent.h"
#include "ShipInterior.h"
#include "StarshipHUD.h"
#include "StarshipMovementComponent.h"
#include "WarpDriveComponent.h"
#include "StarshipWeaponsComponent.h"
#include "ShipSystemsComponent.h"
#include "MsdPanel.h"
#include "SpaceTarget.h"
#include "SpaceVessel.h"
#include "BorgCube.h"
#include "StarSystem.h"
#include "ScienceLog.h"
#include "ScienceScannerComponent.h"
#include "SlonkSettings.h"
#include "Blueprint/WidgetTree.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/Border.h"
#include "Components/BorderSlot.h"
#include "Components/ButtonSlot.h"
#include "Components/Button.h"
#include "Components/RichTextBlock.h"
#include "Components/TextBlock.h"
#include "Components/WrapBox.h"
#include "Components/WrapBoxSlot.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"

// ---------------------------------------------------------------------------------------------------------------------
// Shared bits

namespace
{
	FString Percent(float F) { return FString::Printf(TEXT("%d%%"), FMath::RoundToInt(F * 100.f)); }
	FLinearColor IntegrityColor(float I) { return I > 0.66f ? Lcars::Green : I > 0.33f ? Lcars::Gold : Lcars::Red; }
	FString KmText(double Cm)
	{
		const double Km = Cm / 1e5;
		if (Km >= 1e6) { return FString::Printf(TEXT("%.2f Mkm"), Km / 1e6); }
		if (Km >= 1000.0) { return FString::Printf(TEXT("%.0f km"), Km); }
		return FString::Printf(TEXT("%.1f km"), Km);
	}
	/** (A ship is called what the bridge has of her.) */
	FString NameOf(const AActor* A) { return UContactWatchComponent::Label(A, A); }
	/** A shield's colour: full, low, or only what the grid would have if it were up. */
	FLinearColor ShieldColor(const AStarshipPawn* S, float F) { const FLinearColor C = F > 0.33f ? Lcars::Sky : Lcars::Red; return S && !S->ShieldsOrdered() ? Lcars::Darker(C, 0.5f) : C; }
	/** What the senior staff reported, the newest first, each with its time and its speaker's colour. */
	void FillBridgeLog(UWidgetTree* Tree, UVerticalBox* Box, const UShipSystemsComponent* Sys, int32 MaxLines, const TArray<EStation>* OnlyStations = nullptr)
	{
		if (!Box || !Sys) { return; }
		Box->ClearChildren();
		const TArray<FBridgeLogEntry>& Log = Sys->GetLog();
		TArray<const FBridgeLogEntry*> Shown;
		for (int32 i = Log.Num() - 1; i >= 0 && Shown.Num() < MaxLines; --i) { if (!OnlyStations || OnlyStations->Contains(Log[i].Station)) { Shown.Add(&Log[i]); } }
		for (int32 i = 0; i < Shown.Num(); ++i)
		{
			const FBridgeLogEntry& E = *Shown[i];
			SlonkProse::FEntry Line; Line.When = FString::Printf(TEXT("%02d:%02d"), (int32)E.Time / 60, (int32)E.Time % 60); Line.Head = E.Speaker; Line.Body = E.Text;
			Box->AddChildToVerticalBox(Lcars::Entry(Tree, Line, {}, i == Shown.Num() - 1, E.Color));
		}
		if (Shown.Num() == 0) { Box->AddChildToVerticalBox(Lcars::Prose(Tree, TEXT("Nothing reported yet."), Lcars::BodyType, Lcars::Dim)); }
	}
	UShipSystemsComponent* SystemsOf(AStarshipPawn* S) { return S ? S->Systems.Get() : nullptr; }
}

// ---------------------------------------------------------------------------------------------------------------------
// Main menu

void UMainMenuPanel::BuildContent()
{
	AddSidebarButton(TEXT("Controls"), Lcars::Lavender, [this]() { if (USlonkUIRoot* UI = GetUIRoot()) { Close(); UI->PushMenu<UControlsPanel>(); } });
	AddSidebarButton(TEXT("Settings"), Lcars::Tan, [this]() { if (USlonkUIRoot* UI = GetUIRoot()) { Close(); UI->PushMenu<USettingsPanel>(); } });
	AddSidebarButton(TEXT("Quit"), Lcars::Salmon, [this]()
	{
		ULcarsPopup::Show(GetUIRoot(), TEXT("End Program"), TEXT("Leave the ship and quit to the desktop?"), { TEXT("Quit"), TEXT("Stay") }, [this](int32 Choice)
		{
			if (Choice == 0) { if (APlayerController* PC = GetOwningPlayer()) { UKismetSystemLibrary::QuitGame(this, PC, EQuitPreference::Quit, false); } }
		});
	});

	UHorizontalBox* Columns = AddColumns(Content);

	// How she is.
	UVerticalBox* Status = AddColumn(Columns, 420.f);
	AStarshipPawn* Ship = GetShip();
	UTextBlock* Name = Lcars::MakeText(WidgetTree, Ship ? Ship->GetCraftName() : TEXT("No vessel"), 32.f, Lcars::Peach, true, true); Name->SetAutoWrapText(true); Name->SetLineHeightPercentage(0.94f);
	Put(Status, Name, 0.f, 4.f);
	AddHeading(Status, TEXT("Status report"), 8.f);
	AddGauge(Status, TEXT("Shields"), [this](FLinearColor& C) { AStarshipPawn* S = GetShip(); const float F = S ? S->GetShieldFraction() : 0.f; C = ShieldColor(S, F); return F; }, [this]() { AStarshipPawn* S = GetShip(); return !S ? FString() : S->ShieldsOrdered() ? Percent(S->GetShieldFraction()) : FString(TEXT("Down")); }, 84.f, 48.f);
	AddGauge(Status, TEXT("Hull"), [this](FLinearColor& C) { AStarshipPawn* S = GetShip(); const float F = S ? S->GetHullFraction() : 0.f; C = IntegrityColor(F); return F; }, [this]() { AStarshipPawn* S = GetShip(); return S ? Percent(S->GetHullFraction()) : FString(); }, 84.f, 48.f);
	auto Fact = [this, Status](const TCHAR* Label, TFunction<FString()> Fn, const FLinearColor& Color = Lcars::Ink)
	{
		Put(Status, Lcars::MakeText(WidgetTree, Label, 13.f, Lcars::Dim, false, true), 10.f, 0.f);
		FLiveText L; L.Fn = MoveTemp(Fn); L.Last = L.Fn(); L.Text = Lcars::MakeText(WidgetTree, L.Last, 16.f, Color, false, false); L.Text->SetAutoWrapText(true);
		Put(Status, L.Text); Live.Add(MoveTemp(L));
	};
	Fact(TEXT("Speed"), [this]()
	{
		AStarshipPawn* S = GetShip(); AStarshipHUD* H = GetHUD();
		if (!S || !S->Movement || !H) { return FString(TEXT("-")); }
		if (S->WarpDrive && S->WarpDrive->IsWarpEngaged()) { return FString::Printf(TEXT("Warp %.1f"), S->WarpDrive->WarpFactor); }
		return H->FormatSpeed(S->Movement->Velocity.Size());
	});
	Fact(TEXT("Star system"), [this]() { AStarshipPawn* S = GetShip(); return S ? UScienceScannerComponent::SystemNameAt(S->GetWorld(), S->GetActorLocation()) : FString(TEXT("-")); });
	Fact(TEXT("Course"), [this]()
	{
		AStarshipHUD* H = GetHUD(); AStarshipPawn* S = GetShip(); FNavObject O;
		if (!H || !S || !H->GetNavTargetInfo(O)) { return FString(TEXT("None laid in")); }
		return FString::Printf(TEXT("%s, %s"), *O.Label, *H->FormatDistance(FMath::Max(FVector::Dist(O.Location, S->GetActorLocation()) - O.RadiusCm, 0.0)));
	});
	Fact(TEXT("Weapons lock"), [this]() { AStarshipPawn* S = GetShip(); const AActor* T = (S && S->Weapons) ? S->Weapons->LockedTarget.Get() : nullptr; return T ? NameOf(T) : FString(TEXT("None")); });

	// Where to, and how things are there.
	UVerticalBox* Right = AddColumn(Columns, 0.f, false);
	struct FTile { FString Label; FLinearColor Color; TFunction<FString()> Line; TFunction<void()> Go; };
	TArray<FTile> Tiles;
	Tiles.Add({ TEXT("Missions"), Lcars::Gold, [this]()
	{
		const UMissionSubsystem* M = System<UMissionSubsystem>(); if (!M) { return FString(); }
		const int32 Open = M->Open().Num(), New = M->Unread();
		return (Open == 0 ? FString(TEXT("Nothing on the board")) : FString::Printf(TEXT("%d on the board"), Open)) + (New > 0 ? FString::Printf(TEXT(", %d new from Starfleet"), New) : FString());
	}, [this]() { if (USlonkUIRoot* UI = GetUIRoot()) { Close(); UI->PushMenu<UMissionPanel>(); } } });
	Tiles.Add({ TEXT("Star Chart"), Lcars::Periwinkle, []() { return FString(TEXT("The sector, the system, the worlds nearby")); }, [this]() { if (USlonkUIRoot* UI = GetUIRoot()) { Close(); UI->PushMenu<UStarChartPanel>(); } } });
	Tiles.Add({ TEXT("Crew"), Lcars::Tan, [this]()
	{
		const UCrewRosterSubsystem* R = System<UCrewRosterSubsystem>(); if (!R) { return FString(); }
		if (R->GetRevision() != CrewRevision) { CrewRevision = R->GetRevision(); const int32 T = R->InTrouble().Num(); CrewLine = FString::Printf(TEXT("%d aboard, morale %s%s"), R->CountAboard(), *Percent(R->Morale()), T > 0 ? *FString::Printf(TEXT(", %d in trouble"), T) : TEXT("")); }   // (counted when something has changed, not every frame)
		return CrewLine;
	}, [this]() { if (USlonkUIRoot* UI = GetUIRoot()) { Close(); UI->PushMenu<UCrewPanel>(); } } });
	Tiles.Add({ TEXT("Science Log"), Lcars::Gold, [this]() { const UScienceLogSubsystem* L = System<UScienceLogSubsystem>(); return L ? FString::Printf(TEXT("%d %s, %d points: %s"), L->GetRecords().Num(), L->GetRecords().Num() == 1 ? TEXT("record") : TEXT("records"), L->TotalPoints(), *L->RatingTitle()) : FString(); }, [this]() { if (USlonkUIRoot* UI = GetUIRoot()) { Close(); UI->PushMenu<UScienceLogPanel>(); } } });
	Tiles.Add({ TEXT("Engineering"), Lcars::Tan, [this]()
	{
		const UShipSystemsComponent* Y = SystemsOf(GetShip()); if (!Y) { return FString(); }
		int32 Worst = 0; for (int32 i = 1; i < (int32)EShipSystem::Count; ++i) { if (Y->GetSystem((EShipSystem)i).Integrity < Y->GetSystem((EShipSystem)Worst).Integrity) { Worst = i; } }
		const float I = Y->GetSystem((EShipSystem)Worst).Integrity;
		return I > 0.995f ? FString(TEXT("Every system whole")) : FString::Printf(TEXT("%s at %s, the worst of them"), *UShipSystemsComponent::SystemName((EShipSystem)Worst), *Percent(I));
	}, [this]() { if (USlonkUIRoot* UI = GetUIRoot()) { Close(); UI->PushMenu<UEngineeringPanel>(); } } });
	Tiles.Add({ TEXT("Tactical"), Lcars::Red, [this]() { AStarshipPawn* S = GetShip(); const UShipSystemsComponent* Y = SystemsOf(S); return Y ? FString::Printf(TEXT("%s, %d torpedoes"), Y->GetAlert() == EAlertState::Red ? TEXT("Red alert") : Y->GetAlert() == EAlertState::Yellow ? TEXT("Yellow alert") : TEXT("Condition green"), S->Weapons ? S->Weapons->TorpedoesCarried : 0) : FString(); }, [this]() { if (USlonkUIRoot* UI = GetUIRoot()) { Close(); UI->PushMenu<UTacticalPanel>(); } } });
	Tiles.Add({ TEXT("Sickbay"), Lcars::Sky, [this]() { const UShipSystemsComponent* Y = SystemsOf(GetShip()); if (!Y) { return FString(); } const FShipCrew& C = Y->GetCrew(); const int32 Hurt = FMath::RoundToInt(C.Injured + C.Critical); return Hurt == 0 ? FString(TEXT("Nobody in the beds")) : FString::Printf(TEXT("%d hurt, %d of them critical"), Hurt, FMath::RoundToInt(C.Critical)); }, [this]() { if (USlonkUIRoot* UI = GetUIRoot()) { Close(); UI->PushMenu<UMedicalPanel>(); } } });
	Tiles.Add({ TEXT("Systems Display"), Lcars::Lilac, []() { return FString(TEXT("The ship in section and in plan")); }, [this]() { if (USlonkUIRoot* UI = GetUIRoot()) { Close(); UI->PushMenu<UMsdPanel>(); } } });
	Tiles.Add({ TEXT("Fleet"), Lcars::Sky, [this]() { const UFleetSubsystem* F = System<UFleetSubsystem>(); if (!F) { return FString(); } int32 Lost = 0; for (const FFleetShip& S : F->GetShips()) { Lost += S.bLost ? 1 : 0; } return FString::Printf(TEXT("%d ships, %d in range%s"), F->GetShips().Num() - Lost, F->Nearby().Num(), Lost > 0 ? *FString::Printf(TEXT(", %d lost"), Lost) : TEXT("")); }, [this]() { if (USlonkUIRoot* UI = GetUIRoot()) { Close(); if (UMissionPanel* P = UI->PushMenu<UMissionPanel>()) { P->ShowPage(UMissionPanel::FleetList); } } } });
	for (int32 i = 0; i < Tiles.Num(); i += 3)
	{
		UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		for (int32 k = i; k < i + 3; ++k)
		{
			UWidget* Is = Tiles.IsValidIndex(k) ? MakeTile(Tiles[k].Label, Tiles[k].Color, Tiles[k].Line, Tiles[k].Go, 132.f) : Sized(nullptr, 0.f, 1.f);
			if (UHorizontalBoxSlot* S = Row->AddChildToHorizontalBox(Is)) { S->SetSize(FSlateChildSize(ESlateSizeRule::Fill)); S->SetPadding(FMargin(0.f, 0.f, k == i + 2 ? 0.f : 14.f, 0.f)); }
		}
		Put(Right, Row, 0.f, 14.f);
	}
	AddHeading(Right, TEXT("Latest from the bridge"), 8.f);
	LogBox = AddColumn(AddColumns(Right), 0.f);
}

void UMainMenuPanel::Refresh()
{
	const UShipSystemsComponent* Sys = SystemsOf(GetShip());
	if (Sys && Sys->GetLogRevision() != LastLogRevision) { LastLogRevision = Sys->GetLogRevision(); FillBridgeLog(WidgetTree, LogBox, Sys, 20); }
}

// ---------------------------------------------------------------------------------------------------------------------
// Controls

void UControlsPanel::BuildContent()
{
	AddTab(TEXT("Keys"), Lcars::Gold, [this]() { ShowPage(Keys); });
	AddTab(TEXT("Console"), Lcars::Sky, [this]() { ShowPage(Commands); });
	AddSidebarButton(TEXT("Main Menu"), Lcars::Lavender, [this]() { if (USlonkUIRoot* UI = GetUIRoot()) { Close(); UI->PushMenu<UMainMenuPanel>(); } });
	ShowPage(Keys);
}

void UControlsPanel::NativeOnDeactivated()
{
	Super::NativeOnDeactivated();
	ShowPage(Keys);   // (the panel is kept, and it is opened for the keys but by those who ask for the console)
}

void UControlsPanel::NativeOnActivated()
{
	Super::NativeOnActivated();
	ShowPage(GetTab());   // (what the mouse does may have been changed since)
}

bool UControlsPanel::IsPointer() const { const UGameInstance* GI = GetGameInstance(); const USlonkSettingsSubsystem* Set = GI ? GI->GetSubsystem<USlonkSettingsSubsystem>() : nullptr; return !Set || Set->IsPointer(); }

void UControlsPanel::ShowPage(int32 Page)
{
	const bool bNow = IsPointer(); if (GetTab() == Page && (Page != Keys || bNow == bOfPointer)) { return; }
	bOfPointer = bNow; SetTab(Page); Arrive(true);
	Content->ClearChildren();
	PageBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	if (UVerticalBoxSlot* S = Content->AddChildToVerticalBox(PageBox)) { S->SetSize(FSlateChildSize(ESlateSizeRule::Fill)); }
	if (Page == Commands) { BuildCommands(); } else { BuildKeys(); }
}

void UControlsPanel::BuildCommands()
{
	UVerticalBox* All = AddColumn(AddColumns(PageBox), 0.f);
	AddHeading(All, TEXT("Typed at the console"), 0.f);
	AddNote(All, TEXT("The key marked ` opens the console. Every line begins with *ship*; what stands in <these> is yours to fill in, what stands in [these] may be left out, and | is between one way and another."), Lcars::Ink);
	bool bFirst = true;
	for (const TCHAR* Line : AStarshipPawn::ConsoleHelp())
	{
		// "ship nav target <name> | nav next  (what it is for)": what it is about, all of it, and what it is for.
		FString Text = FString(Line).TrimStartAndEnd(), Note; Text.RemoveFromStart(TEXT("ship "));
		int32 Open = INDEX_NONE;
		if (Text.EndsWith(TEXT(")")) && (Open = Text.Find(TEXT("  ("), ESearchCase::CaseSensitive, ESearchDir::FromEnd)) != INDEX_NONE) { Note = Text.Mid(Open + 3).LeftChop(1); Text.LeftInline(Open); }
		FString About = Text; if (int32 At; About.FindChar(TEXT(' '), At)) { About.LeftInline(At); }
		UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		UBorder* Key = Lcars::MakeBlock(WidgetTree, Lcars::Well, Lcars::NoRadii);
		UTextBlock* K = Lcars::MakeText(WidgetTree, About, 15.f, Lcars::Peach, false, true);
		Key->AddChild(K); if (UBorderSlot* S = Cast<UBorderSlot>(K->Slot)) { S->SetPadding(FMargin(10.f, 4.f, 8.f, 5.f)); S->SetVerticalAlignment(VAlign_Top); }
		if (UHorizontalBoxSlot* S = Row->AddChildToHorizontalBox(Sized(Key, 170.f))) { S->SetVerticalAlignment(VAlign_Fill); S->SetPadding(FMargin(0.f, 0.f, 16.f, 0.f)); }
		UVerticalBox* What = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		UTextBlock* W = Lcars::MakeText(WidgetTree, Text, 14.5f, Lcars::Ink, false, false); W->SetAutoWrapText(true); What->AddChildToVerticalBox(W);
		if (!Note.IsEmpty()) { UTextBlock* N = Lcars::MakeText(WidgetTree, Note.Left(1).ToUpper() + Note.Mid(1) + TEXT("."), 13.f, Lcars::Dim, false, false); N->SetAutoWrapText(true); What->AddChildToVerticalBox(N); }
		if (UHorizontalBoxSlot* S = Row->AddChildToHorizontalBox(What)) { S->SetSize(FSlateChildSize(ESlateSizeRule::Fill)); S->SetVerticalAlignment(VAlign_Center); }
		Put(All, Row, bFirst ? 14.f : 0.f, 6.f); bFirst = false;
	}
}

void UControlsPanel::BuildKeys()
{
	struct FRow { const TCHAR* Key; const TCHAR* What; };
	// (The mouse is one of two things, by the setting.)
	static const FRow Pointer[] = {
		{ TEXT("Click"), TEXT("a ship, a world, a station, its name or its dot on the map: what can be ordered of it") },
		{ TEXT("Click the empty view"), TEXT("turn there") },
		{ TEXT("Right button held"), TEXT("steer; with the left button, phasers") },
		{ TEXT("Middle button held"), TEXT("look round; with the wheel, zoom") },
		{ TEXT("Corner display"), TEXT("a tab for each station; what stands on it can be clicked") },
		{ TEXT("Display at the chair"), TEXT("on the bridge: lean over it, and pick what it shows, or what is put on the main viewer") },
	};
	static const FRow Mouse[] = {
		{ TEXT("Mouse"), TEXT("steer") },
		{ TEXT("Left button"), TEXT("phasers (hold)") },
		{ TEXT("Right button held"), TEXT("look round; with the wheel, zoom") },
	};
	static const FRow Flight[] = {
		{ TEXT("Left stick"), TEXT("steer") },
		{ TEXT("A  D / bumpers"), TEXT("roll") },
		{ TEXT("Q  E"), TEXT("yaw") },
		{ TEXT("W  S / wheel"), TEXT("throttle") },
		{ TEXT("1  2  3  4"), TEXT("quarter to full impulse") },
		{ TEXT("X or 0"), TEXT("all stop") },
		{ TEXT("Z"), TEXT("reverse") },
		{ TEXT("PgUp  PgDn"), TEXT("vertical thrusters") },
		{ TEXT("Arrows"), TEXT("RCS thrusters fore/aft, port/starboard") },
		{ TEXT("J / Y button"), TEXT("engage or disengage warp") },
		{ TEXT("[  ]  or  -  +"), TEXT("warp factor") },
		{ TEXT("8  9"), TEXT("the clock: slower, faster (x1 to x3600; held at x1 in a fight, near a body, in a warp transition)") },
		{ TEXT("O"), TEXT("orbit hold round the nav target or nearest body") },
		{ TEXT("P"), TEXT("autopilot to the nav target") },
		{ TEXT("Home"), TEXT("jump to the nav target (dev)") },
		{ TEXT("C"), TEXT("shuttlecraft: launch, or dock within 500 m of the bay") },
		{ TEXT("F"), TEXT("airlock: step out onto the hull, or out of a landed shuttle") },
	};
	static const FRow OnFoot[] = {
		{ TEXT("Mouse"), TEXT("look; in free flight, pitch and yaw") },
		{ TEXT("W  S,  A  D"), TEXT("walk, sidestep; floating, the pack's fore/aft and sideways jets") },
		{ TEXT("Shift"), TEXT("run") },
		{ TEXT("Q  E"), TEXT("turn; in free flight, roll") },
		{ TEXT("Space"), TEXT("jump, as high as the world's gravity allows; on a hull, push off") },
		{ TEXT("PgUp  PgDn"), TEXT("pack: up and down") },
		{ TEXT("X"), TEXT("pack: kill relative motion") },
		{ TEXT("B"), TEXT("magnetic boots on/off: armed, they hold any hull they touch") },
		{ TEXT("F"), TEXT("board: from the hull, or within 10 m of the hatch") },
		{ TEXT("V"), TEXT("third person / helmet view") },
	};
	static const FRow Systems[] = {
		{ TEXT("RT"), TEXT("phasers (hold)") },
		{ TEXT("Space / G / A button"), TEXT("photon torpedo") },
		{ TEXT("T"), TEXT("cycle weapons target") },
		{ TEXT("Y"), TEXT("clear weapons target") },
		{ TEXT("Backspace"), TEXT("hail the nearest ship, or answer the one that hails us") },
		{ TEXT("B"), TEXT("tractor beam on the locked or nav target") },
		{ TEXT("Left Ctrl"), TEXT("hold and speak an order, or touch it first (voice is chosen in the settings)") },
		{ TEXT("Enter"), TEXT("scan the locked or nav target; landed, survey the ground") },
		{ TEXT("\\"), TEXT("sensor sweep: shows for a moment what is cloaked within 12 km") },
		{ TEXT("L"), TEXT("next nav target") },
		{ TEXT("K"), TEXT("clear nav target") },
		{ TEXT("I"), TEXT("nav filter: all, stars, worlds, stations, ships, nebulae") },
		{ TEXT("N"), TEXT("nav markers") },
		{ TEXT("M"), TEXT("star chart") },
		{ TEXT("/"), TEXT("science log") },
		{ TEXT(",  .  ;  '  =  -"), TEXT("engineering, tactical, sickbay boards, master systems display, crew, missions") },
		{ TEXT("5  6  7"), TEXT("condition green (shields down), yellow alert (up), red alert") },
		{ TEXT("H"), TEXT("this list") },
		{ TEXT("Escape"), TEXT("main menu") },
		{ TEXT("V"), TEXT("camera") },
		{ TEXT("LT hold"), TEXT("look round") },
		{ TEXT("R"), TEXT("reset camera and zoom") },
		{ TEXT("Tab"), TEXT("HUD on/off") },
		{ TEXT("U"), TEXT("warp visuals: classic / relativistic") },
		{ TEXT("`"), TEXT("console:  ship <command>  (ship help)") },
	};

	static const FRow Panels[] = {
		{ TEXT("Tab"), TEXT("from one page of a panel to the next (Shift: back)") },
		{ TEXT("Up  Down"), TEXT("the one before in a list, the next") },
		{ TEXT("Left  Right"), TEXT("to the buttons; then the arrows go from one to another") },
		{ TEXT("Enter"), TEXT("press the button that is lit; else open what is chosen, or carry it out") },
		{ TEXT("1  to  9"), TEXT("one of a mission's choices") },
		{ TEXT("PgUp  PgDn"), TEXT("read on, and back; on a chart or a drawing, choose") },
		{ TEXT("Backspace"), TEXT("back to the whole list") },
		{ TEXT("Escape"), TEXT("close") },
	};

	UHorizontalBox* Columns = AddColumns(PageBox);
	auto Group = [&](UVerticalBox* Col, const TCHAR* Heading, const FRow* Rows, int32 N, float PadTop)
	{
		AddHeading(Col, Heading, PadTop);
		for (int32 i = 0; i < N; ++i)
		{
			UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
			UBorder* Key = Lcars::MakeBlock(WidgetTree, Lcars::Well, Lcars::NoRadii);
			UTextBlock* K = Lcars::MakeText(WidgetTree, Rows[i].Key, 13.5f, Lcars::Peach, false, true); K->SetAutoWrapText(true);
			Key->AddChild(K); if (UBorderSlot* S = Cast<UBorderSlot>(K->Slot)) { S->SetPadding(FMargin(10.f, 3.f, 8.f, 4.f)); S->SetVerticalAlignment(VAlign_Center); }
			if (UHorizontalBoxSlot* S = Row->AddChildToHorizontalBox(Sized(Key, 152.f))) { S->SetVerticalAlignment(VAlign_Fill); S->SetPadding(FMargin(0.f, 0.f, 14.f, 0.f)); }
			UTextBlock* W = Lcars::MakeText(WidgetTree, Rows[i].What, 13.5f, Lcars::Ink, false, false); W->SetAutoWrapText(true);
			if (UHorizontalBoxSlot* S = Row->AddChildToHorizontalBox(W)) { S->SetSize(FSlateChildSize(ESlateSizeRule::Fill)); S->SetVerticalAlignment(VAlign_Center); }
			Put(Col, Row, 0.f, 4.f);
		}
	};
	UVerticalBox* First = AddColumn(Columns, 0.f);
	if (bOfPointer) { Group(First, TEXT("The mouse, a pointer"), Pointer, UE_ARRAY_COUNT(Pointer), 0.f); } else { Group(First, TEXT("The mouse, flying"), Mouse, UE_ARRAY_COUNT(Mouse), 0.f); }
	Group(First, TEXT("Helm"), Flight, UE_ARRAY_COUNT(Flight), 18.f);
	Arrive(true);
	UVerticalBox* Middle = AddColumn(Columns, 0.f);
	Group(Middle, TEXT("On foot"), OnFoot, UE_ARRAY_COUNT(OnFoot), 0.f);
	Group(Middle, TEXT("In the panels"), Panels, UE_ARRAY_COUNT(Panels), 18.f);
	Arrive(true);
	Group(AddColumn(Columns, 0.f), TEXT("Tactical, science, navigation"), Systems, UE_ARRAY_COUNT(Systems), 0.f);
}

// ---------------------------------------------------------------------------------------------------------------------
// Settings

void USettingsPanel::Light(const FChoiceRow& Row)
{
	for (int32 i = 0; i < Row.Buttons.Num(); ++i) { Row.Buttons[i]->SetBase(i == Row.Current ? Lcars::Orange : Lcars::Darker(Lcars::Lilac, 0.35f)); }
}

URichTextBlock* USettingsPanel::AddChoiceRow(UVerticalBox* Into, const FString& Label, const FString& Note, const TArray<FString>& Choices, int32 Current, TFunction<int32(int32)> OnPick)
{
	UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	UVerticalBox* What = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	What->AddChildToVerticalBox(Lcars::MakeText(WidgetTree, Label, 18.f, Lcars::Peach, false, true));
	URichTextBlock* Written = nullptr;
	if (!Note.IsEmpty()) { UWidget* W = Lcars::Prose(WidgetTree, SlonkProse::Marked(Note), Lcars::NoteType, Lcars::Dim); What->AddChildToVerticalBox(W); Written = Cast<URichTextBlock>(W); }
	if (UHorizontalBoxSlot* S = Row->AddChildToHorizontalBox(Sized(What, 470.f))) { S->SetPadding(FMargin(0.f, 0.f, 30.f, 0.f)); }
	// (As many choices to a line as there is room for.)
	UWrapBox* Wrap = WidgetTree->ConstructWidget<UWrapBox>(UWrapBox::StaticClass());
	Wrap->SetInnerSlotPadding(FVector2D(Lcars::Gap, Lcars::Gap));
	const int32 RowIndex = Rows.AddDefaulted();
	Rows[RowIndex].Current = Current;
	for (int32 i = 0; i < Choices.Num(); ++i)
	{
		ULcarsButton* B = nullptr;
		UWidget* Box = MakePill(Choices[i], FString(), Lcars::Lilac, [this, RowIndex, i, OnPick]()
		{
			if (!Rows.IsValidIndex(RowIndex)) { return; }
			Rows[RowIndex].Current = OnPick ? OnPick(i) : i;
			Light(Rows[RowIndex]);
		}, Lcars::AllRound(20.f), 40.f, 0.f, &B);
		if (USizeBox* Z = Cast<USizeBox>(Box)) { Z->SetMinDesiredWidth(126.f); }
		Wrap->AddChildToWrapBox(Box);
		Rows[RowIndex].Buttons.Add(B);
	}
	Light(Rows[RowIndex]);
	if (UHorizontalBoxSlot* S = Row->AddChildToHorizontalBox(Wrap)) { S->SetSize(FSlateChildSize(ESlateSizeRule::Fill)); S->SetVerticalAlignment(VAlign_Center); }
	Put(Into, Row, 4.f, 14.f);
	return Written;
}

FString USettingsPanel::AboutReports() const
{
	const UCrewSpeech* Speech = System<UCrewSpeech>();
	return TEXT("Direct includes station reports and replies, without background remarks. Emergencies keeps urgent calls only. The bridge log stays on. ") + (Speech ? Speech->Status() : FString());
}

void USettingsPanel::NativeOnActivated()
{
	Super::NativeOnActivated();
	// (The page is made once and kept, and the voices may have come or gone since.)
	if (OfReports) { OfReports->SetText(FText::FromString(SlonkProse::Marked(AboutReports()))); }
}

void USettingsPanel::BuildContent()
{
	AddSidebarButton(TEXT("Main Menu"), Lcars::Lavender, [this]() { if (USlonkUIRoot* UI = GetUIRoot()) { Close(); UI->PushMenu<UMainMenuPanel>(); } });
	UVerticalBox* All = AddColumn(AddColumns(Content), 0.f);

	USlonkSettingsSubsystem* Settings = System<USlonkSettingsSubsystem>();
	AddHeading(All, TEXT("Bridge audio"), 0.f);
	OfReports = AddChoiceRow(All, TEXT("Spoken reports"), AboutReports(),
		{ TEXT("Off"), TEXT("Emergencies"), TEXT("Direct"), TEXT("All") },
		Settings ? int32(Settings->GetReports()) : 3, [Settings](int32 Pick)
		{
			if (Settings) { Settings->SetReports(ECrewReports(Pick)); }
			return Pick;
		});
	static constexpr int32 Speeds[] = { 85, 100, 110, 120, 130 };
	const int32 Pace = Settings ? Settings->GetSpeechPercent() : USlonkSettingsSubsystem::DefaultSpeechPercent;
	int32 Selected = 0;
	for (int32 Index = 1; Index < int32(UE_ARRAY_COUNT(Speeds)); ++Index)
	{
		if (FMath::Abs(Speeds[Index] - Pace) < FMath::Abs(Speeds[Selected] - Pace)) { Selected = Index; }
	}
	AddChoiceRow(All, TEXT("Crew pace"), TEXT("Changes speaking speed from the next line. 100% is the original recording. 110% is the default."),
		{ TEXT("85%"), TEXT("100%"), TEXT("110%"), TEXT("120%"), TEXT("130%") },
		Selected, [Settings](int32 Pick)
		{
			if (Settings) { Settings->SetSpeechPercent(Speeds[Pick]); }
			return Pick;
		});
	AddChoiceRow(All, TEXT("Orders by voice"), TEXT("Said as on any bridge: *hail the Long Haul*, *twenty degrees to port*, *ahead one quarter*. The microphone listens while Left Ctrl or the button at the foot of the view is held, or all the time. It is made out on this computer; nothing of it is kept or sent anywhere."), { TEXT("Off"), TEXT("While held"), TEXT("All the time") }, Settings ? (int32)Settings->GetVoice() : 0, [Settings](int32 Pick) { if (Settings) { Settings->SetVoice((EVoiceOrders)Pick); } return Pick; });
	AddHeading(All, TEXT("The panels"));
	AddChoiceRow(All, TEXT("Typeface"), TEXT("*LCARS* sets headings and figures in Antonio, the narrow face of the real displays, and what is to be read in Roboto. The others are the one or the other throughout."), { TEXT("LCARS"), TEXT("Condensed"), TEXT("Standard") }, Settings ? (int32)Settings->GetTypeface() : 0, [this, Settings](int32 Pick)
	{
		if (Settings) { Settings->SetTypeface((ELcarsTypeface)Pick); }
		// Panels take their face when they are built: this one again, in the new type.
		if (USlonkUIRoot* UI = GetUIRoot()) { UI->CloseAll(); UI->PushMenu<USettingsPanel>(); }
		return Pick;
	});
	AddChoiceRow(All, TEXT("Motion"), TEXT("How the panels open and turn from one page to another. *No motion*: everything is simply there."), { TEXT("Full motion"), TEXT("Quick"), TEXT("No motion") }, Settings ? (int32)Settings->GetMotion() : 0, [Settings](int32 Pick) { if (Settings) { Settings->SetMotion((ELcarsMotion)Pick); } return Pick; });

	AddHeading(All, TEXT("The view"));
	AddChoiceRow(All, TEXT("Ground detail"), TEXT("How far the trees, bushes and rocks reach, thinning with distance. Each step about doubles it, and *Horizon* carries the trees past 20 km; each draws more of them on the graphics card."), { TEXT("Near"), TEXT("Far"), TEXT("Farther"), TEXT("Farthest"), TEXT("Horizon") }, Settings ? Settings->GetGroundDetail() : 3, [Settings](int32 Pick) { if (Settings) { Settings->SetGroundDetail(Pick); } return Pick; });
	AStarshipPawn* Ship = GetShip();
	AddChoiceRow(All, TEXT("Warp view"), TEXT("For this flight. U changes it too."), { TEXT("Classic"), TEXT("Relativistic") }, Ship && Ship->GetWarpVisualMode() == EWarpVisualMode::Relativistic ? 1 : 0, [this](int32 Pick) { if (AStarshipPawn* S = GetShip()) { S->SetWarpVisualMode(Pick == 1 ? EWarpVisualMode::Relativistic : EWarpVisualMode::Classic); } return Pick; });

	AddHeading(All, TEXT("The flight display"));
	AddChoiceRow(All, TEXT("The mouse"), TEXT("*A pointer*: click a ship, a world or a station for what can be ordered of it, and the empty view to turn there; hold the right button to steer, the middle one to look round. *Flies*: every movement of it steers."), { TEXT("A pointer"), TEXT("Flies") }, !Settings || Settings->IsPointer() ? 0 : 1, [Settings](int32 Pick) { if (Settings) { Settings->SetPointer(Pick == 0); } return Pick; });
	AddChoiceRow(All, TEXT("Corner display's tabs"), TEXT("Whether it turns by itself to the station that has something that will not wait, a fight or a hail, and back after."), { TEXT("Turns by itself"), TEXT("Stays") }, !Settings || Settings->DoesCornerTurn() ? 0 : 1, [Settings](int32 Pick) { if (Settings) { Settings->SetCornerTurns(Pick == 0); } return Pick; });
	AddChoiceRow(All, TEXT("Corner display drawn"), TEXT("*Drawn*: the ship, her shields and whoever is about her, as the bridge's own displays have them; what is on the drawing can be clicked. *Text only*: the same in rows of words."), { TEXT("Drawn"), TEXT("Text only") }, !Settings || Settings->IsCornerDrawn() ? 0 : 1, [Settings](int32 Pick) { if (Settings) { Settings->SetCornerDrawn(Pick == 0); } return Pick; });
	AStarshipHUD* H = GetHUD();
	AddChoiceRow(All, TEXT("Nav markers"), TEXT("For this flight. N changes it too."), { TEXT("Nav markers on"), TEXT("Off") }, H && H->bShowNavMarkers ? 0 : 1, [this](int32 Pick) { if (AStarshipHUD* Hud = GetHUD()) { Hud->bShowNavMarkers = Pick == 0; } return Pick; });
	AddChoiceRow(All, TEXT("Corner display shown"), TEXT("For this flight."), { TEXT("Shown"), TEXT("Off") }, H && H->bShowMinimap ? 0 : 1, [this](int32 Pick) { if (AStarshipHUD* Hud = GetHUD()) { Hud->bShowMinimap = Pick == 0; } return Pick; });
	AddChoiceRow(All, TEXT("Key hints"), TEXT("For this flight."), { TEXT("Hints on"), TEXT("Off") }, H && H->bShowHelp ? 0 : 1, [this](int32 Pick) { if (AStarshipHUD* Hud = GetHUD()) { Hud->bShowHelp = Pick == 0; } return Pick; });
}

// ---------------------------------------------------------------------------------------------------------------------
// Science log

namespace
{
	enum EScanGroup : int32 { AllScans = 0, Finds, SunScans, WorldScans, VesselScans, SpaceScans, GroundScans, ScanGroups };
	FLinearColor KindColor(EScanKind K)
	{
		switch (K)
		{
		case EScanKind::Star: case EScanKind::Reward: return Lcars::Gold;
		case EScanKind::Moon: return Lcars::Lilac;
		case EScanKind::Station: return Lcars::Peach;
		case EScanKind::Ship: return Lcars::Periwinkle;
		case EScanKind::Hostile: return Lcars::Red;
		case EScanKind::Belt: return Lcars::Tan;
		case EScanKind::Nebula: return Lcars::Lavender;
		case EScanKind::Surface: return Lcars::Orange;
		case EScanKind::Find: return Lcars::Gold;
		default: return Lcars::Sky;
		}
	}
}

const UScienceLogSubsystem* UScienceLogPanel::Log() const { return System<UScienceLogSubsystem>(); }

bool UScienceLogPanel::InGroup(const FScanRecord& R, int32 Group)
{
	switch (Group)
	{
	case Finds: return !R.Discovery.IsEmpty() || R.Kind == EScanKind::Find;
	case SunScans: return R.Kind == EScanKind::Star;
	case WorldScans: return R.Kind == EScanKind::Planet || R.Kind == EScanKind::Moon;
	case VesselScans: return R.Kind == EScanKind::Station || R.Kind == EScanKind::Ship || R.Kind == EScanKind::Hostile;
	case SpaceScans: return R.Kind == EScanKind::Belt || R.Kind == EScanKind::Nebula;
	case GroundScans: return R.Kind == EScanKind::Surface;
	default: return true;
	}
}

void UScienceLogPanel::ShowGroup(int32 Group) { if (Group != Show) { Show = Group; } SetOpen(false); SetTab(Show); GatherRows(); Turned(); if (ChosenRow() == INDEX_NONE && Rows.Num() > 0) { Choose(0); } }

void UScienceLogPanel::BuildContent()
{
	const TCHAR* Names_[ScanGroups] = { TEXT("All Records"), TEXT("Discoveries"), TEXT("Stars"), TEXT("Worlds"), TEXT("Vessels"), TEXT("Space"), TEXT("Surface") };
	const FLinearColor Colors[ScanGroups] = { Lcars::Gold, Lcars::Orange, Lcars::Gold, Lcars::Sky, Lcars::Periwinkle, Lcars::Lavender, Lcars::Tan };
	for (int32 i = 0; i < ScanGroups; ++i) { AddTab(Names_[i], Colors[i], [this, i]() { ShowGroup(i); }); }
	SetTab(Show);
	AddSidebarButton(TEXT("Star Chart"), Lcars::Periwinkle, [this]() { if (USlonkUIRoot* UI = GetUIRoot()) { Close(); UI->PushMenu<UStarChartPanel>(); } });
	AddSidebarButton(TEXT("Erase Log"), Lcars::Salmon, [this]()
	{
		ULcarsPopup::Show(GetUIRoot(), TEXT("Erase Science Log"), TEXT("Forget every scan on record? The save file goes too."), { TEXT("Erase"), TEXT("Keep") }, [this](int32 Choice)
		{
			if (Choice != 0) { return; }
			if (UScienceLogSubsystem* L = System<UScienceLogSubsystem>()) { L->Reset(); }
		});
	});
	AddSidebarButton(TEXT("Main Menu"), Lcars::Lavender, [this]() { if (USlonkUIRoot* UI = GetUIRoot()) { Close(); UI->PushMenu<UMainMenuPanel>(); } });

	AddFigure(TEXT("Rating"), [this]()
	{
		const UScienceLogSubsystem* L = Log(); if (!L) { return FString(TEXT("-")); }
		const int32 Next = L->NextRatingPoints();
		return Next > 0 ? FString::Printf(TEXT("%s, %d points, %d to the next"), *L->RatingTitle(), L->TotalPoints(), Next - L->TotalPoints()) : FString::Printf(TEXT("%s, %d points"), *L->RatingTitle(), L->TotalPoints());
	});
	AddFigure(TEXT("Survey"), [this]()
	{
		AStarshipPawn* S = GetShip(); const UScienceLogSubsystem* L = Log(); if (!S || !L) { return FString(TEXT("-")); }
		FString System; TArray<FString> Keys;
		UScienceScannerComponent::SurveyKeys(S->GetWorld(), S->GetActorLocation(), System, Keys);
		if (Keys.Num() == 0) { return FString::Printf(TEXT("none in %s"), *System); }
		TArray<FString> Missing; for (const FString& K : Keys) { if (!L->IsScanned(K)) { FString Sys, Label; K.Split(TEXT("/"), &Sys, &Label); Missing.Add(Label); } }
		// (The first few of what is missing: the row is one line.)
		FString Left; for (int32 i = 0; i < FMath::Min(Missing.Num(), 3); ++i) { Left += (i ? TEXT(", ") : TEXT("; still ")) + Missing[i]; }
		if (Missing.Num() > 3) { Left += FString::Printf(TEXT(" and %d more"), Missing.Num() - 3); }
		return FString::Printf(TEXT("%s %d of %d%s"), *System, Keys.Num() - Missing.Num(), Keys.Num(), *Left);
	});
	Super::BuildContent();
}

void UScienceLogPanel::Refresh()
{
	if (const UScienceLogSubsystem* L = Log(); L && L->GetRecords().Num() != LastCount)
	{
		LastCount = L->GetRecords().Num();
		for (int32 g = 0; g < ScanGroups; ++g) { int32 N = 0; for (const FScanRecord& R : L->GetRecords()) { N += InGroup(R, g) ? 1 : 0; } SetTabCount(g, FString::FromInt(N)); }
	}
	Super::Refresh();
	if (ChosenRow() == INDEX_NONE && Rows.Num() > 0) { Choose(0); }
}

FString UScienceLogPanel::ListKey() const { const UScienceLogSubsystem* L = Log(); return FString::Printf(TEXT("%d|%d|%d"), Show, L ? L->GetRecords().Num() : 0, L ? L->TotalPoints() : 0); }

void UScienceLogPanel::GatherRows()
{
	Rows.Reset();
	const UScienceLogSubsystem* L = Log(); if (!L) { return; }
	for (int32 i = L->GetRecords().Num() - 1; i >= 0; --i) { if (InGroup(L->GetRecords()[i], Show)) { Rows.Add(i); } }
}

FLcarsRow UScienceLogPanel::RowAt(int32 Index) const
{
	FLcarsRow Row; const UScienceLogSubsystem* L = Log();
	if (!L || !Rows.IsValidIndex(Index) || !L->GetRecords().IsValidIndex(Rows[Index])) { return Row; }
	const FScanRecord& R = L->GetRecords()[Rows[Index]];
	Row.Color = KindColor(R.Kind); Row.Title = R.Label;
	Row.Sub = FString::Printf(TEXT("%s, %s%s"), UScienceLogSubsystem::KindName(R.Kind), *R.System, R.Discovery.IsEmpty() ? TEXT("") : *(TEXT(". ") + R.Discovery));
	Row.Due = FString::Printf(TEXT("+%d"), R.Total()); Row.DueSub = R.Total() == 1 ? TEXT("point") : TEXT("points");
	return Row;
}

int32 UScienceLogPanel::ChosenRow() const { const UScienceLogSubsystem* L = Log(); return L ? Rows.IndexOfByPredicate([&](int32 i) { return L->GetRecords().IsValidIndex(i) && L->GetRecords()[i].Key == Selected; }) : INDEX_NONE; }
void UScienceLogPanel::Choose(int32 Index) { const UScienceLogSubsystem* L = Log(); if (L && Rows.IsValidIndex(Index) && L->GetRecords().IsValidIndex(Rows[Index])) { Selected = L->GetRecords()[Rows[Index]].Key; } }
FString UScienceLogPanel::ListTitle() const { return Show == Finds ? TEXT("What was found") : TEXT("What was scanned, the newest first"); }
FString UScienceLogPanel::EmptyText() const { return Show == AllScans ? TEXT("Nothing catalogued yet. Pick a nav target (L), close to sensor range and press Enter.") : Show == Finds ? TEXT("No discoveries on record yet.") : TEXT("Nothing of this kind on record yet."); }

void UScienceLogPanel::FillReading()
{
	const UScienceLogSubsystem* L = Log(); const int32 At = ChosenRow();
	if (!L || At == INDEX_NONE) { return; }
	const FScanRecord& R = L->GetRecords()[Rows[At]];
	PutTitle(R.Label);
	PutMeta(UScienceLogSubsystem::KindName(R.Kind), KindColor(R.Kind), { R.System, FString::Printf(TEXT("+%d points"), R.Total()) });
	if (!R.Discovery.IsEmpty()) { PutLead(FString::Printf(TEXT("*Discovery.* %s"), *R.Discovery)); }
	if (R.Facts.Num() > 0) { PutHeading(TEXT("What the sensors read")); for (const FString& F : R.Facts) { PutPoint(F, KindColor(R.Kind)); } }
}

void UScienceLogPanel::FillAside()
{
	const UScienceLogSubsystem* L = Log(); const int32 At = ChosenRow();
	if (!L || At == INDEX_NONE) { return; }
	const FScanRecord& R = L->GetRecords()[Rows[At]];
	Put(AsideTop, Lcars::MakeText(WidgetTree, TEXT("What it is worth"), 15.f, Lcars::Peach, false, true), 4.f, 0.f);
	PutFact(TEXT("The scan"), FString::Printf(TEXT("%d"), R.Points));
	if (R.Bonus > 0) { PutFact(TEXT("Over and above"), FString::Printf(TEXT("%d"), R.Bonus)); }
	for (const FString& N : R.BonusNotes) { PutPara(N, Lcars::Dim, Aside, 14.f); }
}

// ---------------------------------------------------------------------------------------------------------------------
// Engineering

namespace
{
	constexpr float EngineeringColumnWidth = 720.f;
}

void UEngineeringPanel::BuildContent()
{
	auto Issue=[this](const TCHAR* Id,int32 To=0,int32 From=0)
	{
		if (AStarshipPawn* S=GetShip()) { SlonkOrders::Give(*S,SlonkOrders::FOrder(Id,nullptr,To,From),false); }
	};
	StopButton=AddSidebarButton(TEXT("End overdrive"),Lcars::Red,[Issue]() { Issue(TEXT("power.safe")); });
	AddSidebarButton(TEXT("Reactor report"),Lcars::Gold,[Issue]() { Issue(TEXT("power.grid")); });
	AddSidebarButton(TEXT("Bypass damage"), Lcars::Gold, [Issue]() { Issue(TEXT("power.bypass")); });
	AddSidebarButton(TEXT("Conduit report"), Lcars::Sky, [Issue]() { Issue(TEXT("power.faults")); });
	AddSidebarButton(TEXT("Balance Power"), Lcars::Tan, [this,Issue]() { PendingSource=INDEX_NONE; Issue(TEXT("power.even")); });
	AutoRepairButton = AddSidebarButton(TEXT("Auto Repair"), Lcars::Peach, [Issue]() { Issue(TEXT("repair.auto")); });
	AddSidebarButton(TEXT("Status Report"), Lcars::Lilac, [Issue]() { Issue(TEXT("report")); });
	ResupplyButton = AddSidebarButton(TEXT("Resupply"), Lcars::Periwinkle, [this]() { if (UShipSystemsComponent* Y = SystemsOf(GetShip())) { Y->BeginResupply(); } });
	AddSidebarButton(TEXT("Tactical"), Lcars::Red, [this]() { if (USlonkUIRoot* UI = GetUIRoot()) { Close(); UI->PushMenu<UTacticalPanel>(); } });
	AddSidebarButton(TEXT("Sickbay"), Lcars::Sky, [this]() { if (USlonkUIRoot* UI = GetUIRoot()) { Close(); UI->PushMenu<UMedicalPanel>(); } });
	AddSidebarButton(TEXT("Main Menu"), Lcars::Lavender, [this]() { if (USlonkUIRoot* UI = GetUIRoot()) { Close(); UI->PushMenu<UMainMenuPanel>(); } });

	AddFigure(TEXT("Chief engineer"), [this]() { const UShipSystemsComponent* Y = SystemsOf(GetShip()); const FOfficer* O = Y ? Y->OfficerAt(EStation::Engineering) : nullptr; return O ? O->Speaker() : FString(TEXT("post empty")); });
	AddFigure(TEXT("Condition"), [this]() { const UShipSystemsComponent* Y = SystemsOf(GetShip()); return Y ? FString(Y->GetAlert() == EAlertState::Red ? TEXT("Red alert") : Y->GetAlert() == EAlertState::Yellow ? TEXT("Yellow alert") : TEXT("Green")) : FString(TEXT("-")); });
	AddFigure(TEXT("Hull"), [this]() { AStarshipPawn* S = GetShip(); return S ? Percent(S->GetHullFraction()) : FString(TEXT("-")); });

	AddFigure(TEXT("Reactor"), [this]()
	{
		const auto* Y=SystemsOf(GetShip());
		if (!Y || Y->ReactorRating()<=0.f) { return FString(TEXT("Offline")); }
		return FString::Printf(TEXT("%.0f%%  /  %.2f of %.2f"),100.f*Y->Output()/Y->ReactorRating(),Y->Output(),Y->ReactorRating());
	});
	AddFigure(TEXT("Coolant"), [this]()
	{
		const auto* Y=SystemsOf(GetShip());
		return Y ? FString::Printf(TEXT("%d / %d"),Y->GridState().Coolant,FGridCondition{}.Coolant) : FString();
	});
	AddFigure(TEXT("Resupply"), [this]()
	{
		const UShipSystemsComponent* Y = SystemsOf(GetShip()); if (!Y) { return FString(); }
		if (Y->IsResupplying()) { return FString::Printf(TEXT("Under way, %.0f s"), Y->ResupplySecondsLeft()); }
		FString Why;
		if (Y->CanResupply(Why)) { return FString(TEXT("Available")); }
		return Why.StartsWith(TEXT("too fast")) ? FString(TEXT("All stop required")) : Why;
	});
	UHorizontalBox* Columns = AddColumns(Content);
	UVerticalBox* Left = AddColumn(Columns, 0.f);
	AddHeading(Left, TEXT("Systems   /   Integrity"), 0.f);
	AddLiveRow(Left,TEXT("Repair priorities"),[this]()
	{
		const auto* Y=SystemsOf(GetShip());
		if (!Y) { return FString(); }
		auto Priority=[](EShipSystem System)
		{
			return System==EShipSystem::Count ? FString(TEXT("Auto")) : UShipSystemsComponent::SystemName(System);
		};
		return FString::Printf(TEXT("1   %s      /      2   %s"),*Priority(Y->GetRepairPriority()),*Priority(Y->SecondPriority()));
	},Lcars::Sky);
	Rows.SetNum((int32)EShipSystem::Count);
	for (int32 i = 0; i < (int32)EShipSystem::Count; ++i)
	{
		const EShipSystem Sy = (EShipSystem)i; const FString Name = UShipSystemsComponent::SystemName(Sy);
		// Match the row order and height of the power gauges opposite.
		UHorizontalBox* Orders = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		auto Order = [&](const TCHAR* Label, const FString& Whole, TFunction<void()> Fn)
		{
			ULcarsButton* B = nullptr; const bool bFirst = Orders->GetChildrenCount() == 0;
			UWidget* Box = MakePill(Label, FString(), Lcars::Lilac, [](){}, bFirst ? FVector4(18.f, 0.f, 0.f, 18.f) : Orders->GetChildrenCount()==1 ? FVector4(0,0,0,0) : FVector4(0.f, 18.f, 18.f, 0.f), 37.f, 94.f, &B);
			if (auto* Face=Cast<UButtonSlot>(B->GetContentSlot())) { Face->SetPadding(FMargin(5.f,0.f,5.f,4.f)); }
			B->Label->SetJustification(ETextJustify::Center);
			Unbind(B); Bind(B, MoveTemp(Fn), Whole);   // (it answers to the whole of what it orders)
			if (UHorizontalBoxSlot* S = Orders->AddChildToHorizontalBox(Box)) { S->SetPadding(FMargin(bFirst ? 0.f : 3.f, 0.f, 0.f, 0.f)); }
			return B;
		};
		Rows[i].PowerButton = Order(TEXT("Power"), FString::Printf(TEXT("Power to %s"), *Name), [this,Issue,i]()
		{
			if (PendingSource==INDEX_NONE) { Issue(TEXT("power.to"),i); }
			else { Issue(TEXT("power.route"),i,PendingSource); PendingSource=INDEX_NONE; }
		});
		Rows[i].Bypass=Order(TEXT("Bypass"),TEXT("Emergency bypass to ")+Name,[this,Issue,i,Sy]()
		{
			const auto* Y=SystemsOf(GetShip());
			Issue(Y && Y->BypassLoad()==Sy ? TEXT("power.unhook") : TEXT("power.jumper"),i);
		});
		Rows[i].RepairButton = Order(TEXT("Team 1"), FString::Printf(TEXT("Repair %s"), *Name), [Issue,i]() { Issue(TEXT("repair.first"),i); });
		AddGauge(Left, Name, [this, Sy](FLinearColor& C) { const UShipSystemsComponent* Y = SystemsOf(GetShip()); const float F = Y ? Y->GetSystem(Sy).Integrity : 0.f; C = IntegrityColor(F); return F; },
			[this, Sy]()
			{
				const auto* Y=SystemsOf(GetShip());
				if (!Y) { return FString(); }
				const int32 Team=Y->WorkingTeam(Sy);
				const FString Condition=Percent(Y->GetSystem(Sy).Integrity);
				return Team ? Condition+FString::Printf(TEXT("   T%d"),Team) : Condition;
			}, 133.f, 78.f, Orders);
	}
	// Two horizontal supply rails. Each system has one closed breaker.
	AddHeading(Left,TEXT("EPS conduits   /   Select a feed"),8.f);
	const FVector4 Square(0,0,0,0);
	Put(Left,Sized(Lcars::MakeBlock(WidgetTree,Lcars::Peach,Square),0.f,6.f));
	auto* Network=WidgetTree->ConstructWidget<UHorizontalBox>();
	Put(Left,Network);
	auto* Key=WidgetTree->ConstructWidget<UVerticalBox>();
	Network->AddChildToHorizontalBox(Sized(Key,100.f));
	for (int32 Feed=0; Feed<2; ++Feed)
	{
		TrunkReadout[Feed]=Lcars::MakeText(WidgetTree,TEXT(""),14.f,Feed==0 ? Lcars::Peach : Lcars::Sky);
		Put(Key,TrunkReadout[Feed],Feed==0 ? 0.f : 38.f);
	}
	static const TCHAR* const Labels[]={TEXT("Shields"),TEXT("Phasers"),TEXT("Tubes"),TEXT("Warp"),TEXT("Impulse"),TEXT("Sensors"),TEXT("Life sup.")};
	static_assert(UE_ARRAY_COUNT(Labels)==int32(EShipSystem::Count));
	for (int32 I=0; I<Rows.Num(); ++I)
	{
		auto* Node=WidgetTree->ConstructWidget<UVerticalBox>();
		auto* Cell=Network->AddChildToHorizontalBox(Node);
		Cell->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		Cell->SetPadding(FMargin(4.f,3.f));
		auto Wire=[&](int32 Feed)
		{
			auto* Line=Lcars::MakeBlock(WidgetTree,Lcars::Dim,Square);
			Rows[I].Branch[Feed]=Line;
			Node->AddChildToVerticalBox(Sized(Line,9.f,14.f))->SetHorizontalAlignment(HAlign_Center);
		};
		auto Breaker=[&](int32 Feed)
		{
			auto*& Button=Rows[I].Breakers[Feed];
			auto* Tile=MakePill(TEXT("100%"),FString(),Lcars::Sky,[](){},Square,38.f,0.f,&Button);
			if (auto* Face=Cast<UButtonSlot>(Button->GetContentSlot())) { Face->SetPadding(FMargin(3.f,0.f,3.f,4.f)); }
			Button->Label->SetJustification(ETextJustify::Center);
			const FString Which=Feed==0 ? TEXT(" to port") : TEXT(" to starboard");
			Unbind(Button);
			Bind(Button,[Issue,I,Feed]() { Issue(Feed==0 ? TEXT("power.port") : TEXT("power.starboard"),I); },
				TEXT("Switch ")+UShipSystemsComponent::SystemName(EShipSystem(I))+Which);
			Put(Node,Tile);
		};
		Breaker(0);
		Wire(0);
		auto* Name=Lcars::MakeText(WidgetTree,Labels[I],14.f,Lcars::Ink);
		Name->SetJustification(ETextJustify::Center);
		Put(Node,Name);
		Wire(1);
		Breaker(1);
	}
	Put(Left,Sized(Lcars::MakeBlock(WidgetTree,Lcars::Sky,Square),0.f,6.f),0.f,6.f);
	for (int32 Team=1; Team<=2; ++Team)
	{
		AddLiveRow(Left,FString::Printf(TEXT("Team %d"),Team),[this,Team]()
		{
			const auto* Y=SystemsOf(GetShip());
			return Y ? Y->TeamStatus(Team) : FString();
		},Lcars::Sky);
	}
	AddLiveRow(Left,TEXT("Stores"),[this]()
	{
		auto* S=GetShip();
		const auto* Y=SystemsOf(S);
		if (!Y || !S->Weapons) { return FString(); }
		const auto& Stores=Y->GetStores();
		return FString::Printf(TEXT("Torpedoes %d / %d     Parts %s     Medical %s"),S->Weapons->TorpedoesCarried,
			Stores.TorpedoCapacity,*Percent(Stores.SpareParts),*Percent(Stores.MedicalSupplies));
	});


	UVerticalBox* Right = AddColumn(Columns, EngineeringColumnWidth, false);
	AddHeading(Right,TEXT("Power distribution"),0.f);
	AddLiveRow(Right,TEXT("Route"),[this]()
	{
		const auto* Y=SystemsOf(GetShip());
		if (PendingSource!=INDEX_NONE) { return UShipSystemsComponent::SystemName(EShipSystem(PendingSource))+TEXT("   /   Choose destination with Power"); }
		if (!Y) { return FString(); }
		if (Y->Recipient()==EShipSystem::Count)
		{
			return Y->BypassLoad()==EShipSystem::Count ? FString(TEXT("Local feeds")) :
				TEXT("Emergency bypass to ")+Y->SystemName(Y->BypassLoad()).ToLower();
		}
		const FString From=Y->Donor()==EShipSystem::Count ? FString(TEXT("Shared")) : Y->SystemName(Y->Donor());
		return From+TEXT("   >   ")+Y->SystemName(Y->Recipient());
	},Lcars::Sky);
	for (int32 I=0; I<Rows.Num(); ++I)
	{
		const auto Bus=EShipSystem(I);
		const FString Name=UShipSystemsComponent::SystemName(Bus);
		auto* Actions=WidgetTree->ConstructWidget<UHorizontalBox>();
		auto Control=[&](const TCHAR* Label,const FString& Full,TFunction<void()> Fn)
		{
			ULcarsButton* B=nullptr;
			auto* Box=MakePill(Label,FString(),Lcars::Sky,[](){},FVector4(0,0,0,0),37.f,79.f,&B);
			if (auto* Face=Cast<UButtonSlot>(B->GetContentSlot())) { Face->SetPadding(FMargin(6.f,0.f,6.f,4.f)); }
			B->Label->SetJustification(ETextJustify::Center);
			Unbind(B);
			Bind(B,MoveTemp(Fn),Full);
			Actions->AddChildToHorizontalBox(Box)->SetPadding(FMargin(3.f,0.f,0.f,0.f));
			return B;
		};
		Rows[I].Source=Control(TEXT("From"),TEXT("Power from ")+Name,[this,I]()
		{
			PendingSource=PendingSource==I ? INDEX_NONE : I;
		});
		Rows[I].Reserve=Control(TEXT("Aux"),TEXT("Emergency power to ")+Name,[this,I,Bus,Issue]()
		{
			const auto* Y=SystemsOf(GetShip());
			Issue(Y && Y->EmergencyLoad()==Bus ? TEXT("power.secure") : TEXT("power.reserve"),I);
		});
		Rows[I].Second=Control(TEXT("Team 2"),TEXT("Team two to ")+Name,[I,Issue]() { Issue(TEXT("repair.second"),I); });
		Rows[I].Push=Control(TEXT("Push"),TEXT("Overdrive ")+Name,[this,Bus,Name]()
		{
			AStarshipPawn* ShipNow=GetShip();
			auto* Y=SystemsOf(ShipNow);
			if (!Y) { return; }
			const FString No=Y->CheckOverdrive(Bus);
			if (!No.IsEmpty()) { Y->Report(EStation::Engineering,No); return; }
			const FString Load=Bus==EShipSystem::Sensors ? FString(TEXT("sensors and communications")) : Name.ToLower();
			ULcarsPopup::Show(GetUIRoot(),TEXT("Exceed safe limits?"),
				TEXT("Overdrive ")+Load+TEXT(" for up to 15 seconds. Heat raises the risk of a trip that damages the reactor and other systems' power supply."),
				// (The answer that does nothing comes last, where the keys begin.)
				{TEXT("Overdrive"),TEXT("Cancel")},[Weak=TWeakObjectPtr<AStarshipPawn>(ShipNow),Bus](int32 Choice)
				{
					if (Choice==0 && Weak.IsValid()) { SlonkOrders::Give(*Weak.Get(),SlonkOrders::FOrder(TEXT("power.push"),nullptr,int32(Bus)),false); }
				});
		});
		AddGauge(Right,Bus==EShipSystem::Sensors ? FString(TEXT("Sensors / comm")) : Name,[this,Bus](FLinearColor& Color)
		{
			const auto* Y=SystemsOf(GetShip());
			if (!Y) { return 0.f; }
			const float Draw=Y->GetSystem(Bus).Power;
			Color=Draw<=0.f ? Lcars::Red : Y->EmergencyLoad()==Bus || Y->BypassLoad()==Bus ? Lcars::Gold :
				Y->Recipient()==Bus ? Lcars::Green : Draw<.999f ? Lcars::Orange : Lcars::Sky;
			return Draw/2.f;
		},[this,Bus]()
		{
			const auto* Y=SystemsOf(GetShip());
			return Y ? Percent(Y->GetSystem(Bus).Power) : FString();
		},133.f,58.f,Actions);
	}
	AddGauge(Right,TEXT("Battery"),[this](FLinearColor& Color)
	{
		const auto* Y=SystemsOf(GetShip());
		Color=Y && Y->ReserveCharge()>.2f ? Lcars::Gold : Lcars::Red;
		return Y ? Y->ReserveCharge() : 0.f;
	},[this]()
	{
		const auto* Y=SystemsOf(GetShip());
		if (!Y) { return FString(); }
		const FString Load=Y->EmergencyLoad()!=EShipSystem::Count ? Y->SystemName(Y->EmergencyLoad()) :
			Y->ReserveCharge()>=1.f ? TEXT("Ready") : Y->IsUnderFire() ? TEXT("Holding") : TEXT("Charging");
		return Percent(Y->ReserveCharge())+TEXT("   ")+Load;
	},133.f,225.f);
	AddLiveRow(Right,TEXT("Overdrive"),[this]()
	{
		const auto* Y=SystemsOf(GetShip());
		return Y ? Y->LimitStatus() : FString();
	},Lcars::Gold);
	auto* Controls=WidgetTree->ConstructWidget<UHorizontalBox>();
	Put(Right,Controls,6.f);
	auto Action=[&](const TCHAR* Label,const TCHAR* Id,FLinearColor Shade)
	{
		ULcarsButton* Button=nullptr;
		const bool bAdvice=FCString::Strcmp(Id,TEXT("power.advice"))==0;
		auto* Box=MakePill(bAdvice ? TEXT("Ask chief") : Label,FString(),Shade,[](){},FVector4(0,0,0,0),38.f,0.f,&Button);
		Unbind(Button);
		Bind(Button,[Issue,Id]() { Issue(Id); },Label);
		Button->Label->SetJustification(ETextJustify::Center);
		if (auto* Face=Cast<UButtonSlot>(Button->GetContentSlot())) { Face->SetPadding(FMargin(4.f,0.f,4.f,4.f)); }
		auto* Cell=Controls->AddChildToHorizontalBox(Box);
		Cell->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		Cell->SetPadding(FMargin(2.f,0.f));
	};
	Action(TEXT("Engineering advice"),TEXT("power.advice"),Lcars::Lilac);
	Action(TEXT("Repair report"),TEXT("repair.report"),Lcars::Sky);
	Action(TEXT("Coolant report"),TEXT("power.coolant"),Lcars::Peach);
	Action(TEXT("Flush coolant"),TEXT("power.flush"),Lcars::Gold);
	AddHeading(Right,TEXT("Bridge log"),10.f);
	LogBox = AddColumn(AddColumns(Right), 0.f);
}

void UEngineeringPanel::NativeOnDeactivated()
{
	Super::NativeOnDeactivated();
	PendingSource=INDEX_NONE;   // (the panel is kept, and a source chosen on it is let go when it shuts)
}

void UEngineeringPanel::Refresh()
{
	UShipSystemsComponent* Sys = SystemsOf(GetShip());
	if (!Sys) { return; }
	const bool bPushing=Sys->PushedSystem()!=EShipSystem::Count;
	Lcars::SetButtonColor(StopButton,bPushing ? Lcars::Orange : Lcars::Darker(Lcars::Red,.4f));
	for (int32 Feed=0; Feed<2; ++Feed)
	{
		const float Limit=Sys->TrunkRating(Feed);
		const float Ratio=Limit>0.f ? Sys->TrunkDraw(Feed)/Limit : 0.f;
		const FString Load=Limit>0.f ? Percent(Ratio) : FString(TEXT("OFF"));
		const FString Label=FString(Feed==0 ? TEXT("PORT") : TEXT("STARBOARD"))+TEXT("\n")+Load;
		auto* Readout=TrunkReadout[Feed];
		if (Readout && Readout->GetText().ToString()!=Label)
		{
			Readout->SetText(FText::FromString(Label));
			Readout->SetColorAndOpacity(Ratio>1.f || Limit<=0.f ? Lcars::Red : Feed==0 ? Lcars::Peach : Lcars::Sky);
		}
	}
	const EShipSystem RepairPriority = Sys->GetRepairPriority();
	const FLinearColor Quiet = Lcars::Darker(Lcars::Lilac, 0.35f);
	for (int32 i = 0; i < Rows.Num(); ++i)
	{
		const auto Bus=EShipSystem(i);
		const auto& Pair=Sys->Conduits(Bus);
		for (int32 Feed=0; Feed<2; ++Feed)
		{
			auto* Button=Rows[i].Breakers[Feed];
			const bool bActive=Pair.Active==Feed;
			const float Health=Pair.Health[Feed];
			const auto Rail=Feed==0 ? Lcars::Peach : Lcars::Sky;
			const auto Color=Health<=.25f ? Lcars::Red : Health<1.f ? Lcars::Gold : Rail;
			Button->SetBase(bActive ? Color : Lcars::Darker(Color,.46f));
			Rows[i].Branch[Feed]->SetBrushColor(bActive ? Color : Lcars::Well);
			const int32 Value=Health>0.f && Health<1.f ? FMath::Clamp(FMath::RoundToInt(100.f*Health),1,99) : Health>0.f ? 100 : 0;
			if (Rows[i].Displayed[Feed]!=Value)
			{
				Rows[i].Displayed[Feed]=Value;
				Button->Label->SetText(FText::FromString(Value==0 ? FString(TEXT("CUT")) : FString::Printf(TEXT("%d%%"),Value)));
			}
		}
		if (Rows[i].Bypass)
		{
			const bool bPossible=Pair.Health[Pair.BestSide()]<.5f && Sys->CheckBypass(Bus).IsEmpty();
			Rows[i].Bypass->SetBase(Sys->BypassLoad()==Bus ? Lcars::Gold : bPossible ? Lcars::Sky : Quiet);
		}
		if (Rows[i].Push) { Rows[i].Push->SetBase(Sys->PushedSystem()==Bus ? Lcars::Red : Sys->CheckOverdrive(Bus).IsEmpty() ? Lcars::Peach : Quiet); }
		if (Rows[i].PowerButton) { Rows[i].PowerButton->SetBase(Sys->Recipient()==Bus ? Lcars::Orange : PendingSource!=INDEX_NONE ? Lcars::Sky : Quiet); }
		if (Rows[i].Source) { Rows[i].Source->SetBase(PendingSource==i ? Lcars::Peach : Sys->Donor()==Bus ? Lcars::Orange : Quiet); }
		if (Rows[i].Reserve) { Rows[i].Reserve->SetBase(Sys->EmergencyLoad()==Bus ? Lcars::Gold : Quiet); }
		if (Rows[i].Second) { Rows[i].Second->SetBase(Sys->SecondPriority()==Bus ? Lcars::Orange : Quiet); }
		if (Rows[i].RepairButton) { Rows[i].RepairButton->SetBase(RepairPriority == (EShipSystem)i ? Lcars::Orange : Quiet); }
	}
	Lcars::SetButtonColor(AutoRepairButton, RepairPriority == EShipSystem::Count && Sys->SecondPriority()==EShipSystem::Count ? Lcars::Orange : Lcars::Peach);
	FString Why; const bool bCan = Sys->IsResupplying() || Sys->CanResupply(Why);
	Lcars::SetButtonColor(ResupplyButton, bCan ? Lcars::Periwinkle : Lcars::Darker(Lcars::Periwinkle, 0.55f));
	if (Sys->GetLogRevision() != LastLogCount)
	{
		LastLogCount = Sys->GetLogRevision();
		FillBridgeLog(WidgetTree, LogBox, Sys, 40);
		// Newly inserted reports don't have cached geometry until after the
		// first paint. Reserve the clock, timeline rail and scrollbar now.
		UWidgetTree::ForWidgetAndChildren(LogBox,[](UWidget* Widget)
		{
			if (auto* Body=Cast<URichTextBlock>(Widget))
			{
				Body->SetWrapTextAt(EngineeringColumnWidth-88.f-54.f-36.f);
			}
		});
	}
}

// ---------------------------------------------------------------------------------------------------------------------
// Tactical

void UTacticalPanel::BuildContent()
{
	AlertButtons.Add(AddSidebarButton(TEXT("Red Alert"), Lcars::Red, [this]() { if (UShipSystemsComponent* Y = SystemsOf(GetShip())) { Y->SetAlert(EAlertState::Red); } }));
	AlertButtons.Add(AddSidebarButton(TEXT("Yellow Alert"), Lcars::Gold, [this]() { if (UShipSystemsComponent* Y = SystemsOf(GetShip())) { Y->SetAlert(EAlertState::Yellow); } }));
	AlertButtons.Add(AddSidebarButton(TEXT("Condition Green"), Lcars::Green, [this]() { if (UShipSystemsComponent* Y = SystemsOf(GetShip())) { Y->SetAlert(EAlertState::Green); } }));
	AddSidebarButton(TEXT("Next Target"), Lcars::Periwinkle, [this]()
	{
		AStarshipPawn* S = GetShip(); if (!S || !S->Weapons) { return; }
		S->Weapons->CycleTarget();
		if (S->Systems) { S->Systems->Report(EStation::Tactical, S->Weapons->LockedTarget ? FString::Printf(TEXT("Target locked: %s."), *NameOf(S->Weapons->LockedTarget)) : TEXT("No targets in range.")); }
	});
	AddSidebarButton(TEXT("Lock Nearest"), Lcars::Periwinkle, [this]() { AStarshipPawn* S = GetShip(); if (S && S->Weapons) { S->Weapons->LockNearest(); } });
	AddSidebarButton(TEXT("Call for Help"), Lcars::Gold, [this]() { if (UFleetCompanyComponent* C = UFleetCompanyComponent::Of(GetShip())) { C->Call(); } });
	AddSidebarButton(TEXT("Sensor Sweep"), Lcars::Sky, [this]() { if (AStarshipPawn* S = GetShip()) { S->SensorSweep(); } });
	AddSidebarButton(TEXT("Send a Probe"), Lcars::Sky, [this]() { if (USnareComponent* S = USnareComponent::Of(GetShip())) { S->SendProbe(); } });
	AddSidebarButton(TEXT("Clear Target"), Lcars::Lilac, [this]() { AStarshipPawn* S = GetShip(); if (S && S->Weapons) { S->Weapons->ClearTarget(); } });
	AddSidebarButton(TEXT("Fire Torpedo"), Lcars::Salmon, [this]()
	{
		AStarshipPawn* S = GetShip(); if (!S || !S->Weapons) { return; }
		const bool bFired = S->Weapons->FireTorpedo();
		const bool bEmpty = !S->Weapons->bUnlimitedTorpedoes && S->Weapons->TorpedoesCarried <= 0;
		// (Anything else that is in the way of it has been said already.)
		if (S->Systems && (bFired || bEmpty || S->Weapons->GetTorpedoReadiness() < 1.f)) { S->Systems->Report(EStation::Tactical, bFired ? TEXT("Torpedo away.") : bEmpty ? TEXT("Magazine's empty, Captain.") : TEXT("Tubes reloading.")); }
	});
	AddSidebarButton(TEXT("Hail"), Lcars::Periwinkle, [this]() { if (USlonkUIRoot* UI = GetUIRoot()) { Close(); UI->PushMenu<UHailPanel>(); } });
	AddSidebarButton(TEXT("Engineering"), Lcars::Tan, [this]() { if (USlonkUIRoot* UI = GetUIRoot()) { Close(); UI->PushMenu<UEngineeringPanel>(); } });
	AddSidebarButton(TEXT("Main Menu"), Lcars::Lavender, [this]() { if (USlonkUIRoot* UI = GetUIRoot()) { Close(); UI->PushMenu<UMainMenuPanel>(); } });

	AddFigure(TEXT("Tactical officer"), [this]() { const UShipSystemsComponent* Y = SystemsOf(GetShip()); const FOfficer* O = Y ? Y->OfficerAt(EStation::Tactical) : nullptr; return O ? O->Speaker() : FString(TEXT("post empty")); });
	AddFigure(TEXT("Condition"), [this]() { const UShipSystemsComponent* Y = SystemsOf(GetShip()); return Y ? FString(Y->GetAlert() == EAlertState::Red ? TEXT("Red alert") : Y->GetAlert() == EAlertState::Yellow ? TEXT("Yellow alert") : TEXT("Green")) : FString(TEXT("-")); });

	UHorizontalBox* Columns = AddColumns(Content);
	UVerticalBox* Left = AddColumn(Columns, 0.f);
	AddHeading(Left, TEXT("Target"), 0.f);
	{
		FLiveText L; L.Fn = [this]() { AStarshipPawn* S = GetShip(); const AActor* T = S && S->Weapons ? S->Weapons->LockedTarget.Get() : nullptr; return T ? NameOf(T).ToUpper() : FString(TEXT("NONE LOCKED")); }; L.Last = L.Fn();
		L.Text = Lcars::MakeText(WidgetTree, L.Last, 26.f, Lcars::Orange, false, true); Put(Left, L.Text); Live.Add(MoveTemp(L));
		FLiveText D; D.Fn = [this]()
		{
			AStarshipPawn* S = GetShip(); const AActor* T = S && S->Weapons ? S->Weapons->LockedTarget.Get() : nullptr;
			if (!T) { return FString(TEXT("Press a contact at the right to lock it.")); }
			const ASpaceVessel* V = Cast<ASpaceVessel>(T); const ABorgCube* Borg = Cast<ABorgCube>(T);
			if (!UContactWatchComponent::Has(S, T)) { return FString(TEXT("Out of sight.")); }
			return KmText(UContactWatchComponent::RangeCm(S, T)) + (V && UContactWatchComponent::KnownOf(S, V) >= EContactKnown::Kind ? FString::Printf(TEXT("%s, hull %s%s"), V->MaxShields > 0.f ? *(V->bShieldsUp ? TEXT(", shields ") + Percent(V->Shields / V->MaxShields) : FString(TEXT(", shields down"))) : TEXT(""), *Percent(V->Health / FMath::Max(V->MaxHealth, 1.f)), V->HasYielded() ? TEXT(", surrendered") : TEXT("")) : FString()) + (Borg && Borg->IsHostile() ? TEXT(", an enemy") : TEXT(""));
		}; D.Last = D.Fn();
		D.Text = Lcars::MakeText(WidgetTree, D.Last, 15.f, Lcars::Ink, false, false); Put(Left, D.Text, 0.f, 4.f); Live.Add(MoveTemp(D));
	}
	// The shields, facing by facing, each with the order to reinforce it; and the grid as a whole, with the order to even it.
	AddHeading(Left, TEXT("Shields"));
	const TCHAR* Names_[5] = { TEXT("Forward"), TEXT("Aft"), TEXT("Port"), TEXT("Starboard"), TEXT("Even") };
	ReinforceButtons.Init(nullptr, 5);
	auto Reinforce = [&](int32 i)
	{
		ULcarsButton* B = nullptr; const int32 V = i < 4 ? i : -1;
		UWidget* Box = MakePill(i < 4 ? TEXT("Reinforce") : TEXT("Even them"), FString(), Lcars::Lilac, [](){}, Lcars::AllRound(18.f), 37.f, 136.f, &B);
		Unbind(B); Bind(B, [this, V]() { if (UShipSystemsComponent* Y = SystemsOf(GetShip())) { Y->ReinforceShields(V); } }, FString::Printf(TEXT("Reinforce %s"), Names_[i]));
		ReinforceButtons[i] = B; return Box;
	};
	AddGauge(Left, TEXT("The grid"), [this](FLinearColor& C) { AStarshipPawn* S = GetShip(); const float F = S ? S->GetShieldFraction() : 0.f; C = ShieldColor(S, F); return F; },
		[this]() { AStarshipPawn* S = GetShip(); if (!S) { return FString(); } const FShipSystemState St = S->Systems ? S->Systems->GetSystem(EShipSystem::Shields) : FShipSystemState(); return FString::Printf(TEXT("%s, emitters %s"), *S->ShieldText(), *Percent(St.Integrity)); }, 130.f, 200.f, Reinforce(4));
	for (int32 i = 0; i < 4; ++i)
	{
		AddGauge(Left, Names_[i], [this, i](FLinearColor& C) { AStarshipPawn* S = GetShip(); const float F = S ? S->ShieldFacing[i] / FMath::Max(S->ShieldFacingMax[i], 1.f) : 0.f; const UShipSystemsComponent* Y = SystemsOf(S); C = Y && Y->GetReinforcedFacing() == i ? (S->ShieldsOrdered() ? Lcars::Orange : Lcars::Darker(Lcars::Orange, 0.5f)) : ShieldColor(S, F); return F; },
			[this, i]() { AStarshipPawn* S = GetShip(); return S ? FString::Printf(TEXT("%.0f of %.0f"), S->ShieldFacing[i], S->ShieldFacingMax[i]) : FString(); }, 130.f, 200.f, Reinforce(i));
	}
	AddGauge(Left, TEXT("Hull"), [this](FLinearColor& C) { AStarshipPawn* S = GetShip(); const float F = S ? S->GetHullFraction() : 0.f; C = IntegrityColor(F); return F; }, [this]() { AStarshipPawn* S = GetShip(); return S ? Percent(S->GetHullFraction()) : FString(); }, 130.f, 200.f);

	AddHeading(Left, TEXT("Weapons"));
	AddGauge(Left, TEXT("Phasers"), [this](FLinearColor& C) { AStarshipPawn* S = GetShip(); C = Lcars::Orange; return S && S->Weapons ? S->Weapons->GetPhaserEnergy() : 0.f; },
		[this]() { AStarshipPawn* S = GetShip(); if (!S || !S->Weapons) { return FString(); } const FShipSystemState St = S->Systems ? S->Systems->GetSystem(EShipSystem::Phasers) : FShipSystemState(); return S->Weapons->IsFiringPhasers() ? FString(TEXT("FIRING")) : FString::Printf(TEXT("%s, banks %s"), *Percent(S->Weapons->GetPhaserEnergy()), *Percent(St.Integrity)); }, 130.f, 200.f);
	Tubes = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	Put(Left, Tubes);
	ShowTubes();
	AddLiveRow(Left, TEXT("Magazine"), [this]() { AStarshipPawn* S = GetShip(); if (!S || !S->Weapons) { return FString(); } return FString::Printf(TEXT("%d torpedoes%s, %d fired"), S->Weapons->TorpedoesCarried, S->Weapons->TorpedoesCarried <= 0 && !S->Weapons->bUnlimitedTorpedoes ? TEXT(", empty") : TEXT(""), S->Weapons->GetTorpedoesFired()); });

	UVerticalBox* Right = AddColumn(Columns, 540.f, false);
	AddHeading(Right, TEXT("Contacts"), 0.f);
	{
		// What there is to be wary of that is on no list.
		FLiveText L; L.Fn = [this]() { const USnareComponent* S = USnareComponent::Of(GetShip()); return S ? S->Board() : FString(USnareComponent::NothingText); }; L.Last = L.Fn();
		L.Text = Lcars::MakeText(WidgetTree, L.Last, 15.f, Lcars::Ink, false, false); Put(Right, L.Text, 0.f, 6.f); Live.Add(MoveTemp(L));
	}
	List = MakeList();
	List->Empty = TEXT("No contacts within sensor reach.");
	List->Num = [this]() { return Contacts.Num() + Crowd(); };
	List->Row = [this](int32 i) { if (i < Contacts.Num()) { return ContactRow(i); } FLcarsRow R; R.Title = FString::Printf(TEXT("A spare contact, number %d"), i - Contacts.Num() + 1); R.Sub = TEXT("ahead, only for seeing what a list does"); R.Due = TEXT("0.0 km"); return R; };
	List->OnClick = [this](int32 i) { Press(i); };
	Put(Right, List, 0.f, 0.f, true);
	GatherContacts();
}

void UTacticalPanel::ShowTubes()
{
	// As many as the craft there is now has: this panel is opened from a shuttle as well, which has none.
	const AStarshipPawn* Ship = GetShip();
	const int32 N = Ship && Ship->Weapons ? Ship->Weapons->GetNumTubes() : 0;
	for (int32 t = Tubes->GetChildrenCount(); t < N; ++t)
	{
		AddGauge(Tubes, FString::Printf(TEXT("Tube %d"), t + 1), [this, t](FLinearColor& C) { AStarshipPawn* S = GetShip(); const float F = S && S->Weapons ? S->Weapons->GetTubeReadiness(t) : 0.f; C = F >= 1.f ? Lcars::Green : Lcars::Gold; return F; },
			[this, t]() { AStarshipPawn* S = GetShip(); if (!S || !S->Weapons) { return FString(); } const float F = S->Weapons->GetTubeReadiness(t); return F >= 1.f ? FString(TEXT("Ready")) : FString::Printf(TEXT("Loading, %s"), *Percent(F)); }, 130.f, 200.f);
	}
	for (int32 t = 0; t < Tubes->GetChildrenCount(); ++t) { Tubes->GetChildAt(t)->SetVisibility(t < N ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed); }
}

void UTacticalPanel::GatherContacts()
{
	// (Whoever the keys are on is followed: two at one distance change places.)
	const int32 HeldRow = HeldRowIn(List); const TWeakObjectPtr<AActor> On = Contacts.IsValidIndex(HeldRow) ? Contacts[HeldRow].Actor : nullptr;
	const bool bFollow = Contacts.IsValidIndex(HeldRow);
	Contacts.Reset();
	const AStarshipPawn* S = GetShip(); if (!S) { return; }
	TArray<TPair<AActor*, double>> Found; FindContacts(*S, Found);
	for (const TPair<AActor*, double>& F : Found) { Contacts.Add({ F.Key, F.Value }); }
	if (bFollow) { const int32 To = Contacts.IndexOfByPredicate([&](const FContact& C) { return C.Actor == On; }); if (To == INDEX_NONE) { LetGo(); } else if (To != HeldRow) { HoldRow(List, To); } }
	if (List) { List->Renew(); }
}

void UTacticalPanel::FindContacts(const AStarshipPawn& Us, TArray<TPair<AActor*, double>>& Out)
{
	const AStarshipPawn* S = &Us;
	TArray<AActor*> Found; UGameplayStatics::GetAllActorsWithTag(S->GetWorld(), ASpaceTarget::TargetableTag, Found);
	const double Reach = S->Weapons ? S->Weapons->TargetScanRange * 20.0 : 3e9;		// 3,000 km
	for (AActor* A : Found)
	{
		if (!A || A==S) { continue; }
		// (What nobody has made out yet is for science, and what we have let be is for nobody.)
		if (const UReadingsComponent::FHeld* H = S->Readings ? S->Readings->Find(A) : nullptr; H && (!H->IsListed() || H->State < SlonkReadings::EState::MadeOut)) { continue; }
		const auto Contact = SlonkCloak::Observe(A,S);
		if (Contact==SlonkCloak::EContact::Lost) { continue; }
		// (One that keeps to herself is there from as far off as the bridge has her, and not before.)
		const ASpaceVessel* V = Cast<ASpaceVessel>(A); const bool bKeeps = V && !V->Declares();
		if (bKeeps && Contact==SlonkCloak::EContact::Track && !UContactWatchComponent::Has(S,A)) { continue; }
		const double D = UContactWatchComponent::RangeCm(S,A);
		if (D<=Reach || bKeeps) { Out.Add({ A, Contact==SlonkCloak::EContact::Trace ? Reach : D }); }
	}
	Out.Sort([](const TPair<AActor*, double>& A, const TPair<AActor*, double>& B) { return A.Value < B.Value; });
}

FLcarsRow UTacticalPanel::ContactRow(int32 Index) const
{
	FLcarsRow R; AStarshipPawn* S = GetShip(); const AActor* A = Contacts[Index].Actor.Get();
	if (!S || !A) { return R; }
	const ASpaceVessel* V = Cast<ASpaceVessel>(A); const bool bStation = Cast<ASpaceStation>(A) != nullptr;
	const UContactWatchComponent* Watch = UContactWatchComponent::Of(S); const SlonkWatch::FHeld* Known = Watch ? Watch->Find(A) : nullptr;
	const SlonkWatch::ELevel Level = Known ? Known->Level() : SlonkWatch::ELevel::None; const bool bHostile = Level != SlonkWatch::ELevel::None || (Known && Known->IsFoe());
	const auto Contact = SlonkCloak::Observe(A,S);
	if (Contact==SlonkCloak::EContact::Lost) { return R; }
	if (Contact==SlonkCloak::EContact::Trace)
	{
		R.Title = TEXT("Sensor distortion");
		R.Sub = SlonkCloak::Bearing(*S,*A);
		R.Due = TEXT("Bearing only");
		R.DueSub = TEXT("No lock");
		R.Color = Lcars::Gold;
		return R;
	}
	R.bOn = S->Weapons && S->Weapons->LockedTarget == A;
	R.Color = bHostile ? Lcars::Red : R.bOn ? Lcars::Orange : bStation ? Lcars::Peach : V ? Lcars::Periwinkle : Lcars::Lilac;
	// (The number is the one the bridge calls her by, and nothing else has one.)
	R.Title = NameOf(A); if (Known && Known->Number > 0 && Known->Known < EContactKnown::Name && !Known->IsFoe()) { R.Cap = FString::FromInt(Known->Number); }
	// (Its bearing from the ship's own axes, as an officer says it; and of a stranger too far off to make out, no more than that.)
	FString Bearing = SlonkWatch::SayBearing(S->GetActorTransform().InverseTransformPositionNoScale(A->GetActorLocation())); Bearing.RemoveFromStart(TEXT("off the ")); Bearing = Bearing.Left(1).ToUpper() + Bearing.Mid(1);
	const bool bMadeOut = !Known || Known->Known >= EContactKnown::Kind;
	static const TCHAR* Doing[5] = { TEXT(""), TEXT(", lying quiet"), TEXT(", coming for us"), TEXT(", charging weapons"), TEXT(", firing on us") };
	R.Sub = !bMadeOut ? Bearing + TEXT(", not made out yet") : FString::Printf(TEXT("%s%s%s%s"), *Bearing, bStation ? TEXT(", station") : V ? TEXT("") : TEXT(", contact"), V && V->HasYielded() ? TEXT(", surrendered") : Doing[(int32)Level], V ? *FString::Printf(TEXT(", hull %s"), *Percent(V->Health / FMath::Max(V->MaxHealth, 1.f))) : TEXT(""));
	if (!bHostile && !R.bOn && Known && Known->Known < EContactKnown::Name) { R.Color = Lcars::Ink; }
	// ("Contact 12, Romulan Bird-of-Prey" is longer than the row: what she is above, and the number she goes by below.)
	if (Known && Known->Known == EContactKnown::Kind && !Known->IsFoe()) { R.Name = R.Title; R.Title = Known->Kind.Left(1).ToUpper() + Known->Kind.Mid(1); R.Sub = FString::Printf(TEXT("Contact %d, %s"), Known->Number, *(R.Sub.Left(1).ToLower() + R.Sub.Mid(1))); }
	R.Due = KmText(Contacts[Index].Distance); R.DueSub = R.bOn ? TEXT("locked") : TEXT("");
	return R;
}

void UTacticalPanel::Press(int32 Index)
{
	AStarshipPawn* S = GetShip();
	if (!S || !S->Weapons || !Contacts.IsValidIndex(Index)) { return; }
	AActor* A = Contacts[Index].Actor.Get(); if (!A) { return; }
	if (SlonkCloak::Observe(A,S)!=SlonkCloak::EContact::Track)
	{
		if (S->Systems) { S->Systems->Report(EStation::Tactical,TEXT("Insufficient signal for a weapons lock.")); }
		return;
	}
	const bool bLocked = S->Weapons->LockedTarget == A;
	if (bLocked) { S->Weapons->ClearTarget(); } else { S->Weapons->SetLockedTarget(A); }
	if (S->Systems) { S->Systems->Report(EStation::Tactical, bLocked ? FString(TEXT("Target released.")) : FString::Printf(TEXT("Target locked: %s."), *NameOf(A))); }
	if (List) { List->Renew(); }
}

void UTacticalPanel::Refresh()
{
	if (const UShipSystemsComponent* Sys = SystemsOf(GetShip()))
	{
		const FLinearColor Cols[3] = { Lcars::Red, Lcars::Gold, Lcars::Green };
		const int32 Lit = Sys->GetAlert() == EAlertState::Red ? 0 : Sys->GetAlert() == EAlertState::Yellow ? 1 : 2, On = Sys->GetReinforcedFacing();
		for (int32 i = 0; i < AlertButtons.Num(); ++i) { Lcars::SetButtonColor(AlertButtons[i], i == Lit ? Cols[i] : Lcars::Darker(Cols[i], 0.7f)); }
		for (int32 i = 0; i < ReinforceButtons.Num(); ++i) { if (ReinforceButtons[i]) { ReinforceButtons[i]->SetBase((i < 4 ? i : -1) == On ? Lcars::Orange : Lcars::Darker(Lcars::Lilac, 0.35f)); } }
	}
	ShowTubes();
	ContactsTimer -= GetWorld() ? GetWorld()->GetDeltaSeconds() : 0.016f;
	if (ContactsTimer <= 0.f && !IsPressing()) { ContactsTimer = 0.5f; GatherContacts(); }
}

// ---------------------------------------------------------------------------------------------------------------------
// Medical

void UMedicalPanel::BuildContent()
{
	TriageButton = AddSidebarButton(TEXT("Triage: Critical First"), Lcars::Sky, [this]()
	{
		UShipSystemsComponent* Y = SystemsOf(GetShip()); if (!Y) { return; }
		Y->SetTriage(Y->GetTriage() == ETriage::CriticalFirst ? ETriage::WalkingWounded : ETriage::CriticalFirst);
	});
	ResupplyButton = AddSidebarButton(TEXT("Resupply"), Lcars::Periwinkle, [this]() { if (UShipSystemsComponent* Y = SystemsOf(GetShip())) { Y->BeginResupply(); } });
	AddSidebarButton(TEXT("Power to Life Support"), Lcars::Lilac, [this]() { if (UShipSystemsComponent* Y = SystemsOf(GetShip())) { Y->DivertPower(EShipSystem::LifeSupport); } });
	AddSidebarButton(TEXT("Crew"), Lcars::Tan, [this]() { if (USlonkUIRoot* UI = GetUIRoot()) { Close(); UI->PushMenu<UCrewPanel>(); } });
	AddSidebarButton(TEXT("Engineering"), Lcars::Tan, [this]() { if (USlonkUIRoot* UI = GetUIRoot()) { Close(); UI->PushMenu<UEngineeringPanel>(); } });
	AddSidebarButton(TEXT("Tactical"), Lcars::Red, [this]() { if (USlonkUIRoot* UI = GetUIRoot()) { Close(); UI->PushMenu<UTacticalPanel>(); } });
	AddSidebarButton(TEXT("Main Menu"), Lcars::Lavender, [this]() { if (USlonkUIRoot* UI = GetUIRoot()) { Close(); UI->PushMenu<UMainMenuPanel>(); } });

	AddFigure(TEXT("Chief medical officer"), [this]() { const UShipSystemsComponent* Y = SystemsOf(GetShip()); const FOfficer* O = Y ? Y->OfficerAt(EStation::Medical) : nullptr; return O ? O->Speaker() : FString(TEXT("post empty")); });

	UHorizontalBox* Columns = AddColumns(Content);
	UVerticalBox* Left = AddColumn(Columns, 0.f);
	AddHeading(Left, TEXT("The crew, the air and the stores"), 0.f);
	constexpr float LabelW = 130.f, TextW = 380.f;
	AddGauge(Left, TEXT("Fit for duty"), [this](FLinearColor& C) { const UShipSystemsComponent* Y = SystemsOf(GetShip()); const float F = Y && Y->GetCrew().Complement ? Y->GetCrew().Fit / Y->GetCrew().Complement : 0.f; C = IntegrityColor(F); return F; }, [this]()
	{
		const UShipSystemsComponent* Y = SystemsOf(GetShip()); if (!Y) { return FString(); } const FShipCrew& C = Y->GetCrew();
		return FString::Printf(TEXT("%d of %d; %d wounded, %d critical, %d dead"), FMath::RoundToInt(C.Fit), C.Complement, FMath::RoundToInt(C.Injured), FMath::RoundToInt(C.Critical), FMath::RoundToInt(C.Dead));
	}, LabelW, TextW);
	AddGauge(Left, TEXT("Sickbay"), [this](FLinearColor& C) { const UShipSystemsComponent* Y = SystemsOf(GetShip()); const float F = Y && Y->GetCrew().SickbayBeds ? (float)Y->SickbayInUse() / Y->GetCrew().SickbayBeds : 0.f; C = F < 0.8f ? Lcars::Sky : Lcars::Red; return F; }, [this]()
	{
		const UShipSystemsComponent* Y = SystemsOf(GetShip()); if (!Y) { return FString(); } const FShipCrew& C = Y->GetCrew();
		return FString::Printf(TEXT("%d of %d beds, treating %.0f a minute%s"), Y->SickbayInUse(), C.SickbayBeds, Y->TreatRatePerSecond() * 60.f, C.Critical > C.SickbayBeds ? TEXT(", critical cases waiting") : TEXT(""));
	}, LabelW, TextW);
	AddGauge(Left, TEXT("Atmosphere"), [this](FLinearColor& C) { const UShipSystemsComponent* Y = SystemsOf(GetShip()); const float F = Y ? Y->GetAtmosphere() : 0.f; C = F < 0.6f ? Lcars::Red : Lcars::Sky; return F; }, [this]()
	{
		const UShipSystemsComponent* Y = SystemsOf(GetShip()); if (!Y) { return FString(); }
		const FShipSystemState& LS = Y->GetSystem(EShipSystem::LifeSupport); const float A = Y->GetAtmosphere(), T = Y->AtmosphereTarget();
		const TCHAR* Trend = A >= 0.95f ? TEXT("") : T > A + 0.01f ? TEXT(", recovering") : T < A - 0.01f ? (A < 0.6f ? TEXT(", decks losing air") : TEXT(", falling")) : TEXT(", holding low");
		return FString::Printf(TEXT("%s; life support %s at %s power%s"), *Percent(A), *Percent(LS.Integrity), *Percent(LS.Power), Trend);
	}, LabelW, TextW);
	AddGauge(Left, TEXT("Supplies"), [this](FLinearColor& C) { const UShipSystemsComponent* Y = SystemsOf(GetShip()); const float F = Y ? Y->GetStores().MedicalSupplies : 0.f; C = IntegrityColor(F); return F; }, [this]() { const UShipSystemsComponent* Y = SystemsOf(GetShip()); return Y ? Percent(Y->GetStores().MedicalSupplies) : FString(); }, LabelW, TextW);
	AddLiveRow(Left, TEXT("Station"), [this]()
	{
		const UShipSystemsComponent* Y = SystemsOf(GetShip()); if (!Y) { return FString(); }
		if (Y->IsResupplying()) { return FString::Printf(TEXT("Resupplying, %.0f s: wounded going across, replacements coming aboard"), Y->ResupplySecondsLeft()); }
		FString Why; AActor* St = nullptr;
		return Y->CanResupply(Why, &St) ? FString::Printf(TEXT("%s alongside, resupply available"), St ? *NameOf(St) : TEXT("A station")) : Why;
	});
	AddHeading(Left, TEXT("Senior staff"));
	StaffBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	Left->AddChildToVerticalBox(StaffBox);

	UVerticalBox* Right = AddColumn(Columns, 500.f, false);
	AddHeading(Right, TEXT("Sickbay and operations log"), 0.f);
	LogBox = AddColumn(AddColumns(Right), 0.f);
}

void UMedicalPanel::FillStaff()
{
	const UShipSystemsComponent* Y = SystemsOf(GetShip());
	if (!StaffBox || !Y) { return; }
	StaffBox->ClearChildren();
	for (const FOfficer& O : Y->GetOfficers())
	{
		const FString Status = O.bLost ? FString::Printf(TEXT("%s %s, lost; %s acting"), *O.Rank, *O.Name, *O.Acting)
			: O.bInjured ? FString::Printf(TEXT("%s %s, in sickbay for %.0f s; %s acting"), *O.Rank, *O.Name, O.RecoverSeconds, *O.Acting)
			: FString::Printf(TEXT("%s %s"), *O.Rank, *O.Name);
		Arrive(false);
		AddRow(StaffBox, UShipSystemsComponent::StationName(O.Station), Status, O.bLost ? Lcars::Alarm : O.bInjured ? Lcars::Gold : Lcars::Ink);
	}
}

void UMedicalPanel::Refresh()
{
	UShipSystemsComponent* Sys = SystemsOf(GetShip());
	if (!Sys) { return; }
	Lcars::SetLabel(TriageButton, Sys->GetTriage() == ETriage::CriticalFirst ? TEXT("Triage: Critical First") : TEXT("Triage: Walking Wounded"));
	FString Why; const bool bCan = Sys->IsResupplying() || Sys->CanResupply(Why);
	Lcars::SetButtonColor(ResupplyButton, bCan ? Lcars::Periwinkle : Lcars::Darker(Lcars::Periwinkle, 0.55f));
	// Staff list: rebuild when any status changes (the recovery countdown counts as a change every few seconds).
	FString Key = TEXT("|");
	for (const FOfficer& O : Sys->GetOfficers()) { Key += FString::Printf(TEXT("%s%d%d%d|"), *O.Name, O.bInjured, O.bLost, (int32)(O.RecoverSeconds / 5.f)); }
	if (Key != LastStaff) { LastStaff = Key; FillStaff(); }
	if (Sys->GetLogRevision() != LastLogRevision)
	{
		LastLogRevision = Sys->GetLogRevision();
		static const TArray<EStation> Who = { EStation::Medical, EStation::Operations };
		FillBridgeLog(WidgetTree, LogBox, Sys, 30, &Who);
	}
}

// ---------------------------------------------------------------------------------------------------------------------
// The turbolift

void UTurboliftPanel::BuildContent()
{
	// The sidebar: the rooms with sets of their own, deck by deck (sickbay, the transporter room and the rec deck
	// open off deck G's corridor, which is their stop).
	struct FStop { EShipRoom Room; const TCHAR* Label; FLinearColor Color; };
	const FStop All[] = {
		{ EShipRoom::Bridge, TEXT("Bridge"), Lcars::Peach },
		{ EShipRoom::Airlock, TEXT("Airlock"), Lcars::Lavender },
		{ EShipRoom::Mess, TEXT("Officers' Mess"), Lcars::Tan },
		{ EShipRoom::Quarters, TEXT("Quarters"), Lcars::Lilac },
		{ EShipRoom::CrewQuarters, TEXT("Crew Quarters"), Lcars::Periwinkle },
		{ EShipRoom::Corridor, TEXT("Sickbay Corridor"), Lcars::Sky },
		{ EShipRoom::TorpedoBay, TEXT("Torpedo Bay"), Lcars::Red },
		{ EShipRoom::Engineering, TEXT("Engineering"), Lcars::Gold },
		{ EShipRoom::ShuttleBay, TEXT("Shuttle Bay"), Lcars::Lilac },
		{ EShipRoom::CargoBay, TEXT("Cargo Bay"), Lcars::Tan },
	};
	for (const FStop& S : All)
	{
		const EShipRoom Room = S.Room;
		AddTab(S.Label, S.Color, [this, Room]()
		{
			APersonPawn* P = Cast<APersonPawn>(GetOwningPlayerPawn());
			AStarshipPawn* Craft = P ? P->Craft.Get() : nullptr;
			Close();
			if (P && Craft) { Craft->MoveToRoom(P, Room); }
		});
	}
	AddFigure(TEXT("You are on"), [this]() { const APersonPawn* Me = Cast<APersonPawn>(GetOwningPlayerPawn()); return Me && Me->IsAboard() ? FString::Printf(TEXT("deck %s, %s"), *Me->PlaceDeck(), *Me->PlaceName()) : FString(TEXT("the bridge, in the chair")); });

	// The decks, A to U: a row for each, the plans' word on what is there; one the car does not stop at is dull.
	AddHeading(Content, TEXT("Decks"), 0.f);
	Decks = MakeList();
	auto Plan = [this]() -> const FShipPlan* { AStarshipPawn* S = GetShip(); const UShipInteriorComponent* In = S ? S->Interior.Get() : nullptr; return In ? &In->GetPlan() : nullptr; };
	Decks->Empty = TEXT("Choose a room on the left.");
	Decks->Num = [Plan]() { const FShipPlan* P = Plan(); return P ? P->Decks.Num() : 0; };
	Decks->Row = [this, Plan](int32 i)
	{
		FLcarsRow R; const FShipPlan* P = Plan(); if (!P || !P->Decks.IsValidIndex(i)) { return R; }
		const FDeckSpec& D = P->Decks[i]; const bool bStops = Reached.IsValidIndex(i) && Reached[i];
		R.Name = D.Label(); R.Cap = FString::Chr(D.Letter); R.Title = D.Label().Len() > 1 ? D.Label() : TEXT("Deck ") + D.Label(); R.Sub = D.Headline;
		R.Color = D.Section == EDeckSection::Saucer ? Lcars::Sky : D.Section == EDeckSection::Dorsal ? Lcars::Lilac : Lcars::Gold;
		R.bOn = D.Label() == Here; R.bDull = !bStops; R.Due = R.bOn ? TEXT("Here") : bStops ? TEXT("") : TEXT("No stop");
		return R;
	};
	Decks->OnClick = [this](int32 i)
	{
		if (!Reached.IsValidIndex(i) || !Reached[i]) { return; }
		APersonPawn* P = Cast<APersonPawn>(GetOwningPlayerPawn());
		AStarshipPawn* Craft = P ? P->Craft.Get() : nullptr;
		Close();
		if (P && Craft) { Craft->LiftToDeck(P, i); }
	};
	Put(Content, Decks, 0.f, 0.f, true);
}

void UTurboliftPanel::NativeOnActivated()
{
	Super::NativeOnActivated();
	// Where the car stops depends on where one is standing, and that is another place each time.
	const APersonPawn* Me = Cast<APersonPawn>(GetOwningPlayerPawn());
	const AStarshipPawn* Ship = GetShip(); const UShipInteriorComponent* In = Ship ? Ship->Interior.Get() : nullptr;
	const EShipRoom HereStop = UShipInteriorComponent::LiftStop(Me ? Me->GetRoom() : EShipRoom::Count);
	const EShipRoom Rooms[] = { EShipRoom::Bridge, EShipRoom::Airlock, EShipRoom::Mess, EShipRoom::Quarters, EShipRoom::CrewQuarters, EShipRoom::Corridor, EShipRoom::TorpedoBay, EShipRoom::Engineering, EShipRoom::ShuttleBay, EShipRoom::CargoBay };
	int32 On = -1; for (int32 i = 0; i < UE_ARRAY_COUNT(Rooms); ++i) { if (Rooms[i] == HereStop) { On = i; } }
	SetTab(On);
	Here = Me ? Me->PlaceDeck() : FString();
	Reached.Reset();
	if (In) { const FVector Feet = Me && Me->IsAboard() ? Me->FeetInCraft() : FVector::ZeroVector; for (int32 d = 0; d < In->GetPlan().Decks.Num(); ++d) { Reached.Add(In->GetPlan().StopsOnDeck(d, Feet).Num() > 0); } }
	if (Decks) { Decks->Renew(); for (int32 d = 0; In && d < In->GetPlan().Decks.Num(); ++d) { if (In->GetPlan().Decks[d].Label() == Here) { Decks->Show(d); } } }
}
