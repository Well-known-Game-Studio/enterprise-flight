// Slonk - the missions panel.

#include "MissionPanel.h"
#include "LcarsPanels.h"
#include "CrewPanel.h"
#include "ContactWatch.h"
#include "Sentry.h"
#include "Ark.h"
#include "SlonkUIRoot.h"
#include "StarshipHUD.h"
#include "CrewRoster.h"
#include "Leviathan.h"
#include "SpaceVessel.h"
#include "Standing.h"
#include "StarshipPawn.h"
#include "Assize.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/BorderSlot.h"
#include "Components/ButtonSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/SizeBoxSlot.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/GameInstance.h"
#include "EngineUtils.h"

namespace
{
	/** So many of a thing, in a word where it is one ("an hour", "3 hours"). */
	FString HoursText(float H) { const int32 N = FMath::RoundToInt(H); return N == 1 ? FString(TEXT("an hour")) : FString::Printf(TEXT("%d hours"), N); }
	FString Sentence(FString T) { if (T.Len() > 0) { T[0] = FChar::ToUpper(T[0]); } return T; }
	FLinearColor RegardColor(float R) { return R < -0.3f ? Lcars::Salmon : R < 0.f ? Lcars::Orange : R < 0.45f ? Lcars::Gold : Lcars::Sky; }
	/** The spare choices of a crowded panel (ULcarsPanel::Crowd) are numbered from here. */
	constexpr int32 SpareOption = 1000;
}

UMissionSubsystem* UMissionPanel::Missions() const { return System<UMissionSubsystem>(); }
UFleetSubsystem* UMissionPanel::Fleet() const { return System<UFleetSubsystem>(); }
UCrewRosterSubsystem* UMissionPanel::Roster() const { return System<UCrewRosterSubsystem>(); }

const FMission* UMissionPanel::Subject_() const
{
	const UMissionSubsystem* M = Missions();
	if (!M || Show >= FleetList) { return nullptr; }
	if (Show == Inbox) { return M->GetInbox().IsValidIndex(SelectedMessage) ? M->Find(M->GetInbox()[SelectedMessage].MissionId) : nullptr; }
	return M->Find(SelectedId);
}

FLinearColor UMissionPanel::StateColor(EMissionState S)
{
	switch (S)
	{
	case EMissionState::Active: return Lcars::Gold;
	case EMissionState::Offered: return Lcars::Sky;
	case EMissionState::Completed: return Lcars::Green;
	case EMissionState::Failed: return Lcars::Salmon;
	default: return Lcars::Lilac;
	}
}

const TCHAR* UMissionPanel::OddsWord(float Odds)
{
	return Odds >= 0.95f ? TEXT("Near certain") : Odds >= 0.7f ? TEXT("Likely") : Odds >= 0.4f ? TEXT("Even") : Odds >= 0.1f ? TEXT("Long odds") : TEXT("Next to none");
}

// ---------------------------------------------------------------------------------------------------------------------
// The panel

void UMissionPanel::BuildContent()
{
	AddTab(TEXT("Board"), Lcars::Gold, [this]() { ShowPage(Board); });
	AddTab(TEXT("Inbox"), Lcars::Periwinkle, [this]() { ShowPage(Inbox); });
	AddTab(TEXT("Log"), Lcars::Lavender, [this]() { ShowPage(Log); });
	AddTab(TEXT("Fleet"), Lcars::Sky, [this]() { ShowPage(FleetList); });
	AddTab(TEXT("Peoples"), Lcars::Tan, [this]() { ShowPage(Others); });
	SetTab(Show);
	AddSidebarButton(TEXT("Crew"), Lcars::Lilac, [this]() { if (USlonkUIRoot* UI = GetUIRoot()) { Close(); UI->PushMenu<UCrewPanel>(); } });
	AddSidebarButton(TEXT("Set Course"), Lcars::Sky, [this]() { SetCourse(); });
	AddSidebarButton(TEXT("Abandon"), Lcars::Salmon, [this]() { if (FString Reply; !AskToDrop(Reply)) { Say(Reply, false); } });
	AddSidebarButton(TEXT("Main Menu"), Lcars::Lavender, [this]() { if (USlonkUIRoot* UI = GetUIRoot()) { Close(); UI->PushMenu<UMainMenuPanel>(); } });

	AddFigure(TEXT("Starfleet's regard"), [this]() { const UMissionSubsystem* M = Missions(); return M ? FString::Printf(TEXT("%+d, %s"), M->GetStanding(), *M->StandingTitle()) : FString(TEXT("-")); });
	AddFigure(TEXT("Completed"), [this]() { const UMissionSubsystem* M = Missions(); return FString::FromInt(M ? M->GetCompleted() : 0); });
	AddFigure(TEXT("Failed"), [this]() { const UMissionSubsystem* M = Missions(); return FString::FromInt(M ? M->GetFailed() : 0); });
	Super::BuildContent();
}

bool UMissionPanel::AskToDrop(FString& Reply)
{
	const FMission* Sel = Subject_();
	if (!Sel || !Sel->IsOpen()) { Reply = TEXT("Nothing chosen that can be abandoned"); return false; }
	const int32 Id = Sel->Id;
	// (What cannot be dropped says so at once, and what can says what that costs. And whatever was asked before waits for no answer any more.)
	if (const FString Why = Missions() ? Missions()->WhyNotDrop(*Sel) : FString(); !Why.IsEmpty()) { Reply = Why; return false; }
	Forget();
	ULcarsPopup::Show(GetUIRoot(), TEXT("Abandon"), FString::Printf(TEXT("Abandon *%s*? %s"), *Sel->Title, *Missions()->DropText(*Sel)), { TEXT("Abandon"), TEXT("Keep it") }, [this, Id](int32 Choice)
	{
		if (Choice != 0) { Tell({}); return; }
		if (UMissionSubsystem* M = Missions()) { FString Said; const bool bOk = M->Abandon(Id, Said); Say(Said, bOk); CameOf.Mission = Id; CameOf.bCourse = false; CameOf.bGood = bOk; CameOf.Tag = bOk ? TEXT("Abandoned") : TEXT("Not done"); CameOf.Text = Sentence(Said); CameOf.Check.Reset(); ++CameOf.Serial; Then(EAloud::CameOf); }
	});
	bPut = true; Tell(IsReading() ? TArray<FString>{ FString::Printf(TEXT("Abandon %s? %s"), *Sel->Title, *Missions()->DropText(*Sel)), TEXT("Abandon it, or keep it, Captain?") } : TArray<FString>());   // (what was left off before is not gone on with either)
	return true;
}

bool UMissionPanel::TakeOn(int32 Id)
{
	UMissionSubsystem* Sub = Missions(); if (!Sub) { return false; }
	FString Reply; const bool bOk = Sub->Accept(Id, Reply); Say(Reply, bOk);
	CameOf.Mission = Id; CameOf.bCourse = false; CameOf.bGood = bOk; CameOf.Tag = bOk ? TEXT("Accepted") : TEXT("Not done"); CameOf.Text = Sentence(Reply); CameOf.Check.Reset(); ++CameOf.Serial;
	return bOk;
}

void UMissionPanel::Open(int32 Id)
{
	const FMission* M = Missions() ? Missions()->Find(Id) : nullptr; if (!M) { return; }
	// (Asked for while it is up, it is open; what is new since then is still to be shown the next time.)
	SelectedId = Id; bAskedFor |= !IsActivated(); ShowPage(M->IsOpen() ? Board : Log); SelectedId = Id; SetOpen(true);
}

void UMissionPanel::NativeOnActivated()
{
	Super::NativeOnActivated();
	Option = -1;   // (nothing is chosen from the last time it was open)
	if (CameOf.bCourse) { CameOf = FCameOf(); }   // (nor is a course laid in then any news: she may be there by now)
	// On what has come up since she was last here; else on the mission to steer by, when nothing is chosen.
	if (UMissionSubsystem* Sub = Missions())
	{
		if (const FMission* New = bAskedFor ? nullptr : Sub->Unseen()) { SelectedId = New->Id; if (Show != Board) { Show = Board; SetTab(Show); } }
		Sub->SeeBoard(); bAskedFor = false;
	}
	if (const UMissionSubsystem* M = Missions()) { if (!M->Find(SelectedId)) { if (const FMission* O = M->Objective()) { SelectedId = O->Id; } else if (M->Open().Num() > 0) { SelectedId = M->Open()[0]->Id; } } }
}

void UMissionPanel::ShowPage(int32 Page)
{
	Page = FMath::Clamp(Page, 0, (int32)Others);
	if (Page != Show) { Show = Page; SetOpen(false); }
	else { SetOpen(false); }   // (the tab pressed again: the whole of its list)
	SetTab(Show);
	GatherRows(); Turned();
	if (ChosenRow() == INDEX_NONE && Rows.Num() > 0 && Show != Inbox) { Choose(0); }   // (a message is read only when it is asked for)
}

void UMissionPanel::SetCourse()
{
	const UMissionSubsystem* M = Missions(); const FMission* Sel = Subject_();
	FString Dest;
	if (Show == FleetList) { Dest = SelectedShip; }
	else if (Sel) { Dest = PlaceOf(GetShip(), *M, *Sel); }
	SetCourseTo(Dest, Sel, Sel && Show < FleetList && M->TargetKindOf(*Sel) == EMissionTarget::World);
}

FString UMissionPanel::PlaceOf(const AStarshipPawn* Ship, const UMissionSubsystem& All, const FMission& M)
{
	const EMissionTarget Kind = All.TargetKindOf(M);
	// (Any starbase will do, where it is any.)
	return Kind == EMissionTarget::None ? FString() : Kind == EMissionTarget::Station && All.TargetNameOf(M) == TEXT("a starbase") ? NearestStarbase(Ship) : All.TargetNameOf(M);
}

bool UMissionPanel::LayCourse(AStarshipPawn& Us, const UMissionSubsystem& All, const FMission& M, FString& Said) { return LayTo(Us.PlayerHUD(), &All, PlaceOf(&Us, All, M), &M, All.TargetKindOf(M) == EMissionTarget::World, Said); }

bool UMissionPanel::LayTo(AStarshipHUD* H, const UMissionSubsystem* M, const FString& Dest, const FMission* Sel, bool bWorld, FString& Said)
{
	bool bOk = false;
	if (Dest.IsEmpty()) { Said = M && Sel && Sel->Kind == EMissionKind::Hand && M->HandMight(*Sel).Num() > 0 ? TEXT("Whose hand it was, the board does not say: choose one of them to make for") : M && Sel && Sel->Kind == EMissionKind::Ark && Sel->Stage == 0 ? (M->ArkMight(*Sel).Num() > 0 ? TEXT("Which star it is, the board does not say: choose one of them to make for") : TEXT("Nobody can say yet which star to make for")) : TEXT("There is no place to make for in this one"); }
	else if (H)
	{
		bOk = H->SetNavTargetByName(Dest);
		// (A world of a star she has not been to since the ship was taken up again is on nobody's chart yet: its star is.)
		const FString Star = !bOk && bWorld && M ? M->StarBy(Dest) : FString();
		if (!Star.IsEmpty() && H->SetNavTargetByName(Star)) { bOk = true; Said = FString::Printf(TEXT("Course laid in for %s. %s will be on the chart when we are there"), *Star, *Dest); }
		else { Said = bOk ? FString::Printf(TEXT("Course laid in for %s"), *Dest) : FString::Printf(TEXT("%s is not on the chart (out of the system, or away)"), *Dest); }
		// (Laid in is not under way: she waits for the word.)
		if (bOk) { Said += TEXT(". Ready to engage"); }
	}
	return bOk;
}

void UMissionPanel::SetCourseTo(const FString& Dest, const FMission* Sel, bool bWorld)
{
	const UMissionSubsystem* M = Missions();
	FString Said; const bool bOk = LayTo(GetHUD(), M, Dest, Sel, bWorld, Said);
	Say(Said, bOk);
	if (Sel) { CameOf.Mission = Sel->Id; CameOf.bGood = bOk; CameOf.Tag = bOk ? TEXT("Course set") : TEXT("No course"); CameOf.Text = Said + TEXT("."); CameOf.Check.Reset(); CameOf.bCourse = true; ++CameOf.Serial; }
}

FString UMissionPanel::NearestStarbase(const AStarshipPawn* Ship)
{
	if (!Ship) { return FString(); }
	FString Name; double Best = TNumericLimits<double>::Max();
	for (TActorIterator<ASpaceStation> It(Ship->GetWorld()); It; ++It) { const double D = FVector::DistSquared(It->GetActorLocation(), Ship->GetActorLocation()); if (D < Best) { Best = D; Name = It->GetDisplayName(); } }
	return Name;
}

FString UMissionPanel::HintText() const
{
	const FMission* M = Subject_();
	if (IsByVoice() && IsOpen() && Show == Board && M && M->IsOpen())
	{
		if (M->State == EMissionState::Offered) { return TEXT("Say: read it to me      accept it      the next one      back to the list          Esc: close"); }
		return M->Kind == EMissionKind::Assize ? TEXT("Say: read it to me      option one      let the court hear it      rest our case on it      who goes          Esc: close")
			: TEXT("Say: read it to me      option one      carry it out      who goes      set a course for the mission          Esc: close");
	}
	if (!IsOpen() || Show != Board || !M || M->State != EMissionState::Active) { return ULcarsBrowser::HintText(); }
	return M->Kind == EMissionKind::Assize ? TEXT("1 to 9: a deed, or another way      Left, Right: the buttons      Enter: press it      Backspace: the whole board      Esc: close")
		: TEXT("1 to 9: choose      Enter: carry it out      Left, Right: the buttons      Backspace: the whole board      Esc: close");
}

bool UMissionPanel::OnKey(const FKey& Key, bool bShift)
{
	const FMission* M = Subject_(); const FMissionStage* St = M ? M->Current() : nullptr;
	if (IsOpen() && Show == Board && M && M->State == EMissionState::Active && St)
	{
		static const FKey Digits[] = { EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five, EKeys::Six, EKeys::Seven, EKeys::Eight, EKeys::Nine };
		for (int32 k = 0; k < UE_ARRAY_COUNT(Digits); ++k)
		{
			if (Key != Digits[k]) { continue; }
			const TArray<int32> Its = Numbered(*M); if (!Its.IsValidIndex(k)) { FString Reply; if (Ways(*M).IsValidIndex(k - Its.Num())) { PickNumber(k + 1, Reply); } return true; }
			LetGo();   // (Enter is for this one now)
			// (An order that stands is given and taken back at a press, and has nothing to carry out.)
			if (const int32 i = Its[k]; !UMissionSubsystem::IsStanding(*M, St->Options[i])) { ChooseOption(i); } else if (!St->bAtTarget || Missions()->IsAtTarget(*M)) { Do(i); }
			return true;
		}
		if (Key == EKeys::Enter || Key == EKeys::Gamepad_FaceButton_Bottom) { CarryOut(); return true; }
	}
	return Super::OnKey(Key, bShift);
}

void UMissionPanel::Refresh()
{
	const UMissionSubsystem* M = Missions();
	if (!M) { return; }
	// (Once what was asked is answered, whatever was being read is done with: it may end in that question, or in one from before it. What came of it is read after this.)
	{ const AStarshipPawn* Us = GetShip(); const bool bNow = Us && ULcarsPopup::Up(*Us); if (bPut && !bNow) { Tell({}); } bPut = bNow; }
	int32 Closed = 0; for (const FMission& Each : M->GetMissions()) { Closed += Each.IsOpen() ? 0 : 1; }
	SetTabCount(Board, FString::FromInt(M->Open().Num()));
	SetTabCount(Inbox, M->Unread() > 0 ? FString::Printf(TEXT("%d new"), M->Unread()) : FString::FromInt(M->GetInbox().Num()));
	SetTabCount(Log, FString::FromInt(Closed));
	SetTabCount(FleetList, FString::FromInt(Fleet() ? Fleet()->GetShips().Num() : 0));
	SetTabCount(Others, FString::FromInt((int32)SlonkPowers::EPower::Count - 1));
	SetTab(Show);
	// What was chosen on the board has closed: it is in the log, and it goes on being read there.
	if (Show == Board && IsOpen()) { if (const FMission* Sel = M->Find(SelectedId); Sel && !Sel->IsOpen()) { Show = Log; SetTab(Show); } }
	const FMission* Sel = Subject_();
	if (!Sel || Sel->Id != OptionMission || Sel->Stage != OptionStage) { Option = -1; OptionMission = Sel ? Sel->Id : -1; OptionStage = Sel ? Sel->Stage : -1; }
	if (!IsOpen()) { Option = -1; }   // (what was chosen on a page is let go with it)
	const FMissionStage* St = Sel ? Sel->Current() : nullptr;
	if (Option >= 0 && Option < SpareOption && (!St || !St->Options.IsValidIndex(Option) || !Sel->Offers(St->Options[Option]))) { Option = -1; }
	if (Sel && CameOf.Mission >= 0 && CameOf.Mission != Sel->Id) { CameOf.Mission = -1; }
	Super::Refresh();
}

// ---------------------------------------------------------------------------------------------------------------------
// The lists

FString UMissionPanel::ListKey() const
{
	const UMissionSubsystem* M = Missions(); const UFleetSubsystem* F = Fleet();
	if (!M) { return FString(); }
	int32 Here = 0; for (const FMission& Each : M->GetMissions()) { if (Each.IsOpen()) { Here = Here * 2 + (M->IsAtTarget(Each) ? 1 : 0); } }
	const UStandingSubsystem* St = Show == Others ? UStandingSubsystem::Get(this) : nullptr;
	return FString::Printf(TEXT("%d|%d|%d|%d"), Show, M->GetRevision(), Show == FleetList && F ? F->GetRevision() : St ? St->GetRevision() : 0, Here);
}

void UMissionPanel::GatherRows()
{
	Rows.Reset(); ShipNames.Reset();
	const UMissionSubsystem* M = Missions();
	if (!M) { return; }
	if (Show == FleetList)
	{
		const UFleetSubsystem* F = Fleet(); if (!F) { return; }
		TSet<const FFleetShip*> Near; Near.Append(F->Nearby());
		TArray<const FFleetShip*> Ships; for (const FFleetShip& S : F->GetShips()) { Ships.Add(&S); }
		Ships.Sort([&](const FFleetShip& A, const FFleetShip& B) { const bool NA = Near.Contains(&A), NB = Near.Contains(&B); return NA != NB ? NA : A.Name < B.Name; });
		for (const FFleetShip* S : Ships) { Rows.Add(ShipNames.Num()); ShipNames.Add(S->Name); }
		return;
	}
	if (Show == Others) { for (int32 i = 1; i < (int32)SlonkPowers::EPower::Count; ++i) { Rows.Add(i); } return; }
	if (Show == Inbox) { for (int32 i = M->GetInbox().Num() - 1; i >= 0; --i) { Rows.Add(i); } return; }
	TArray<const FMission*> Found;
	for (const FMission& Each : M->GetMissions()) { if (Each.IsOpen() == (Show == Board)) { Found.Add(&Each); } }
	if (Show == Board) { Found.Sort([](const FMission& A, const FMission& B) { return A.State != B.State ? A.State == EMissionState::Active : A.DeadlineStardate != B.DeadlineStardate ? A.DeadlineStardate < B.DeadlineStardate : A.Id < B.Id; }); }
	else { Found.Sort([](const FMission& A, const FMission& B) { return A.ClosedStardate != B.ClosedStardate ? A.ClosedStardate > B.ClosedStardate : A.Id > B.Id; }); }
	for (const FMission* Each : Found) { Rows.Add(Each->Id); }
}

int32 UMissionPanel::ChosenRow() const
{
	if (Show == FleetList) { return ShipNames.IndexOfByKey(SelectedShip); }
	return Rows.IndexOfByKey(Show == Others ? SelectedPeople : Show == Inbox ? SelectedMessage : SelectedId);
}

void UMissionPanel::Choose(int32 Index)
{
	if (!Rows.IsValidIndex(Index)) { return; }
	if (Show == FleetList) { SelectedShip = ShipNames[Index]; return; }
	if (Show == Others) { SelectedPeople = Rows[Index]; return; }
	if (Show != Inbox) { SelectedId = Rows[Index]; return; }
	SelectedMessage = Rows[Index];
	if (UMissionSubsystem* M = Missions()) { M->MarkRead(SelectedMessage); }
}

FString UMissionPanel::ListTitle() const { return Show == Board ? TEXT("On the board") : Show == Inbox ? TEXT("From Starfleet") : Show == Log ? TEXT("What has been done") : Show == Others ? TEXT("What they think of us") : TEXT("The fleet"); }

FString UMissionPanel::EmptyText() const
{
	return Show == Board ? TEXT("Nothing on the board. Starfleet's orders come over subspace; a starbase posts its own; space brings the rest.")
		: Show == Inbox ? TEXT("Nothing from Starfleet yet.") : Show == Log ? TEXT("Nothing done yet.") : TEXT("No other ships known yet.");
}

void UMissionPanel::Due(const FMission& M, FString& Figure, FString& Word) const
{
	const UMissionSubsystem* Sub = Missions();
	if (!M.IsOpen()) { Figure = FString::Printf(TEXT("%.1f"), M.ClosedStardate); Word = TEXT("closed"); return; }
	if (M.Kind == EMissionKind::Sentry && M.State == EMissionState::Active && M.Marks.Contains(TEXT("Up")) && M.Marks.Contains(TEXT("Come")))
	{
		const bool bAny = SlonkSentry::Taken(M.Gauges).People > 0;
		Figure = bAny ? TEXT("Up") : TEXT("None"); Word = bAny ? TEXT("they are out") : TEXT("got out"); return;
	}
	if (M.Kind == EMissionKind::Ark && M.State == EMissionState::Active)
	{
		const int32 Days = FMath::FloorToInt32(M.ComeDays + 0.01);
		if (M.Stage == 0) { Figure = FString::FromInt(Days); Word = Days == 1 ? TEXT("day gone") : TEXT("days gone"); return; }
		if (M.Marks.Contains(TEXT("Come"))) { Figure = TEXT("Here"); Word = TEXT("she is found"); return; }
	}
	if (M.Kind == EMissionKind::Hand && M.State == EMissionState::Active) { const int32 Days = FMath::Max(FMath::CeilToInt32(M.ComeDays - 0.01), 0); Figure = FString::FromInt(Days); Word = Days == 1 ? TEXT("day left") : TEXT("days left"); return; }
	if (M.State == EMissionState::Active && M.PassHours > 0.0 && Sub)
	{
		const double Left = Sub->PassHoursLeft(M); const int32 N = FMath::FloorToInt(Left + 0.01);
		if (M.Kind == EMissionKind::Inquest && M.Marks.Contains(TEXT("Here"))) { Figure = TEXT("Now"); Word = TEXT("she is here"); return; }
		if ((M.Kind == EMissionKind::StarStorm || M.Kind == EMissionKind::Inquest) && Left < 0.99) { Figure = TEXT("<1"); Word = TEXT("hour"); return; }   // (the calendar's hours, and parts of them)
		Figure = Left < 0.5 ? FString(TEXT("Now")) : FString::FromInt(N);
		Word = Left < 0.5 ? TEXT("") : M.Kind == EMissionKind::Assize ? (N == 1 ? TEXT("sitting") : TEXT("sittings")) : N == 1 ? TEXT("hour") : TEXT("hours");
		return;
	}
	// (What is left of it, in hours till there are two days of them.)
	const double Hours = Sub ? Sub->HoursToDo(M) : 0.0; const int32 N = FMath::FloorToInt32(Hours + 0.01), Days = N / 24;
	if (N < 48) { Figure = N < 1 ? FString(TEXT("<1")) : FString::FromInt(N); Word = N <= 1 ? TEXT("hour left") : TEXT("hours left"); }
	else { Figure = FString::FromInt(Days); Word = TEXT("days left"); }
}

/** What an offer that no starbase posted is, and what leaving it means. */
static FString Unposted(const FMission& M)
{
	return M.Source == EMissionSource::Starfleet ? TEXT("Starfleet's orders. Leaving them to lapse is noticed.")
		: M.Source == EMissionSource::Fleet ? TEXT("Nobody's orders: one of the fleet's own could use a hand, and goes on without it if none comes.") : TEXT("Nobody's orders: the captain may take it up, or let it go by.");
}

FString UMissionPanel::DueText(const FMission& M) const
{
	const UMissionSubsystem* Sub = Missions();
	if (!M.IsOpen()) { return FString::Printf(TEXT("%.1f to %.1f"), FMath::Min(M.OfferedStardate, M.ClosedStardate), M.ClosedStardate); }
	const double Left = Sub ? Sub->PassHoursLeft(M) : 0.0;
	const bool bOne = Left < 1.5, bNow = Left < 0.5;
	if (M.State == EMissionState::Active)
	{
		switch (M.Kind)
		{
		case EMissionKind::TimeLoop: return FString::Printf(TEXT("Pass %d; the fold closes in %.1f hours"), M.Pass + 1, Left);
		case EMissionKind::Leviathan: return bNow ? FString(TEXT("It lies against the hull")) : FString::Printf(TEXT("%.0f km off; against the hull in %.0f %s work"), ALeviathan::StationCm(Left) / 1.0e5, Left, bOne ? TEXT("hour's") : TEXT("hours'"));
		case EMissionKind::GlassWorld: return FString::Printf(TEXT("The lamp has %.0f %s in it"), Left, bOne ? TEXT("hour") : TEXT("hours"));
		case EMissionKind::Assize: return bOne ? FString(TEXT("It sits once more")) : FString::Printf(TEXT("It sits %.0f times more"), Left);
		case EMissionKind::StarStorm: return Left < 0.99 ? FString(TEXT("It is there within the hour")) : FString::Printf(TEXT("It is there in %.0f %s"), FMath::FloorToDouble(Left + 0.01), Left < 1.99 ? TEXT("hour") : TEXT("hours"));
		case EMissionKind::Inquest:
			if (M.PassHours <= 0.0) { break; }
			return M.Marks.Contains(TEXT("Here")) ? FString::Printf(TEXT("The %s is here"), *M.Astern) : Left < 0.99 ? FString::Printf(TEXT("The %s is here within the hour"), *M.Astern) : FString::Printf(TEXT("The %s is here in %.0f %s"), *M.Astern, FMath::FloorToDouble(Left + 0.01), Left < 1.99 ? TEXT("hour") : TEXT("hours"));
		case EMissionKind::Sentry:
			if (!M.Marks.Contains(TEXT("Come"))) { break; }
			return M.Marks.Contains(TEXT("Up")) ? FString(M.Marks.Contains(TEXT("Low")) ? TEXT("The ship has still to go up past it") : TEXT("There is nobody under it, and no hurry")) : bNow ? FString(TEXT("Their boat's cells are empty")) : FString::Printf(TEXT("Their boat has %.0f %s in its cells"), Left, bOne ? TEXT("hour") : TEXT("hours"));
		case EMissionKind::Ark:
		{
			const int32 Days = FMath::FloorToInt32(M.ComeDays + 0.01);
			if (M.Stage == 0) { return Days <= 0 ? FString(TEXT("The book was opened today")) : FString::Printf(TEXT("%d %s since the book was opened"), Days, Days == 1 ? TEXT("day") : TEXT("days")); }
			if (!M.Marks.Contains(TEXT("Come"))) { break; }
			return TEXT("She is here, and in no hurry");
		}
		case EMissionKind::Hand:
		{
			const int32 Days = FMath::Max(FMath::CeilToInt32(M.ComeDays - 0.01), 0);
			return Days == 0 ? FString(TEXT("The drawer is sold today")) : FString::Printf(TEXT("The drawer is sold in %d %s"), Days, Days == 1 ? TEXT("day") : TEXT("days"));
		}
		case EMissionKind::LostBoat: return bNow ? FString(TEXT("It is opening")) : FString::Printf(TEXT("It opens in %.0f %s work"), Left, bOne ? TEXT("hour's") : TEXT("hours'"));
		default: break;
		}
	}
	if (!Sub) { return FString::Printf(TEXT("Due by stardate %.1f"), M.DeadlineStardate); }
	return FString::Printf(TEXT("Due in %s, by stardate %.1f"), *UMissionSubsystem::SayHours(Sub->HoursToDo(M)), M.DeadlineStardate);
}

FLcarsRow UMissionPanel::RowAt(int32 Index) const
{
	FLcarsRow R;
	const UMissionSubsystem* M = Missions();
	if (!M || !Rows.IsValidIndex(Index)) { return R; }
	if (Show == FleetList)
	{
		const UFleetSubsystem* F = Fleet(); const FFleetShip* S = F ? F->Find(ShipNames[Index]) : nullptr;
		if (!S) { return R; }
		const bool bNear = F->Nearby().Contains(S);
		R.Color = S->bLost ? Lcars::Salmon : S->Mission.Trouble != EFleetTrouble::None ? Lcars::Orange : bNear ? Lcars::Gold : S->Mission.IsActive() ? Lcars::Sky : Lcars::Lavender;
		R.Title = S->Name; R.Sub = FString::Printf(TEXT("NCC-%04d   %s class. %s%s"), S->RegistryNumber, *S->ShipClass, *Sentence(S->bLost ? FString(TEXT("Lost with all hands")) : S->TaskText()), bNear ? TEXT(", in range") : TEXT(""));
		R.Due = FString::Printf(TEXT("%+.0f"), S->Relation * 100.f); R.DueSub = TEXT("regard"); R.bDull = S->bLost;
		return R;
	}
	if (Show == Others)
	{
		const UStandingSubsystem* St = UStandingSubsystem::Get(this); const SlonkPowers::EPower P = (SlonkPowers::EPower)Rows[Index]; const FName Key = SlonkPowers::KeyOf(P);
		if (!St) { return R; }
		const float Now = St->With(Key);
		const FShipMemory* Last = nullptr; int32 Known = 0; for (const FShipMemory& S : St->GetShips()) { if (S.Power == Key) { Known += !S.bLost; if (!Last || S.Stardate >= Last->Stardate) { Last = &S; } } }
		R.Color = RegardColor(Now); R.Title = Sentence(SlonkPowers::PowerName(P));
		R.Sub = Last ? FString::Printf(TEXT("%s. The %s, %s: %s"), Known == 0 ? TEXT("None of their ships is left to remember us") : Known == 1 ? TEXT("One ship remembers us") : *FString::Printf(TEXT("%d ships remember us"), Known), *Last->Name, Last->System.IsEmpty() ? TEXT("somewhere") : *Last->System, *Last->Last) : FString(TEXT("None of their ships has anything to remember us by"));
		R.Due = FString::Printf(TEXT("%+.0f"), Now * 100.f); R.DueSub = SlonkPowers::RegardWord(Now);
		return R;
	}
	if (Show == Inbox)
	{
		if (!M->GetInbox().IsValidIndex(Rows[Index])) { return R; }
		const FStarfleetMessage& Msg = M->GetInbox()[Rows[Index]];
		R.Color = Msg.bRead ? Lcars::Lilac : Lcars::Sky; R.Title = Msg.Subject; R.Sub = Msg.From; R.Due = FString::Printf(TEXT("%.1f"), Msg.Stardate); R.DueSub = Msg.bRead ? TEXT("read") : TEXT("new");
		return R;
	}
	const FMission* Ms = M->Find(Rows[Index]);
	if (!Ms) { return R; }
	R.Color = StateColor(Ms->State); R.Title = Ms->Title;
	FString Place = M->TargetNameOf(*Ms); if (Place.StartsWith(TEXT("a "))) { Place[0] = TEXT('A'); }   // ("A starbase": any of them)
	const FString Where = Ms->TargetKind == EMissionTarget::None || Ms->TargetName.IsEmpty() ? FString() : FString::Printf(TEXT(". %s%s"), *Place, Ms->IsOpen() && M->IsAtTarget(*Ms) ? TEXT(", in range") : TEXT(""));
	R.Sub = FString::Printf(TEXT("%s, %s%s"), *UMissionSubsystem::SourceName(Ms->Source), *UMissionSubsystem::StateName(Ms->State).ToLower(), *Where);
	Due(*Ms, R.Due, R.DueSub);
	return R;
}

// ---------------------------------------------------------------------------------------------------------------------
// The page

FString UMissionPanel::Subject() const { return FString::Printf(TEXT("%d|%s|%d"), Show == Log ? (int32)Board : Show, Show == FleetList ? *SelectedShip : *FString::FromInt(Show == Others ? SelectedPeople : Show == Inbox ? SelectedMessage : SelectedId), CameOf.Serial); }

FString UMissionPanel::PageKey() const
{
	const UMissionSubsystem* M = Missions(); const UFleetSubsystem* F = Fleet(); const FMission* Sel = Subject_();
	if (!M) { return FString(); }
	// (The court's table shows which deed is chosen.)
	const bool bCourt = Sel && Sel->Kind == EMissionKind::Assize && Sel->State == EMissionState::Active;
	const UStandingSubsystem* St = Show == Others ? UStandingSubsystem::Get(this) : nullptr;
	return FString::Printf(TEXT("%d|%d|%d|%d|%d"), Show, M->GetRevision(), Show == FleetList && F ? F->GetRevision() : St ? St->GetRevision() : 0, Sel && Sel->IsOpen() && M->IsAtTarget(*Sel) ? 1 : 0, bCourt ? Option : -1);
}

FString UMissionPanel::AsideKey() const { return PageKey() + FString::Printf(TEXT("|%d|%d|"), Option, MightPage) + WhatOfTheCrew(); }

FString UMissionPanel::WhatOfTheCrew() const
{
	const UMissionSubsystem* Sub = Missions(); const UCrewRosterSubsystem* R = Roster(); const FMission* M = Subject_();
	const FMissionStage* St = Sub && R && Show != Inbox && Show < FleetList && IsOpen() && M && M->State == EMissionState::Active ? M->Current() : nullptr;
	if (!St) { return FString(); }
	const FString Of = FString::Printf(TEXT("%d|%d|%d|%d|%d"), R->GetRevision(), Sub->GetRevision(), M->Id, M->Stage, Option);
	if (Of == CrewSaysOf) { return CrewSays; }
	CrewSaysOf = Of; CrewSays.Reset();
	for (int32 i = 0; i < St->Options.Num(); ++i)
	{
		const FMissionOption& O = St->Options[i];
		if (!M->Offers(O) || O.bSure || O.bNeedsSurvey || O.bNeedsWorks) { continue; }
		CrewSays += FString(OddsWord(Sub->Odds(*M, O))) + TEXT(",");
	}
	if (St->Options.IsValidIndex(Option)) { for (int32 Id : Sub->WhoMight(*M, St->Options[Option], 6)) { const FCrewMember* C = R->Find(Id); CrewSays += FString::Printf(TEXT("%d:%.0f,"), Id, C ? C->Skill(St->Options[Option].Skill) : 0.f); } }
	return CrewSays;
}

void UMissionPanel::GatherNames(const FMission* M)
{
	Names.Reset();
	if (M) { for (const FString& N : { M->TargetName, M->Site, M->Astern, M->Group.IsNone() ? FString() : M->Group.ToString() }) { if (!N.IsEmpty()) { Names.AddUnique(N); } } }
	if (const UFleetSubsystem* F = Fleet()) { for (const FFleetShip& S : F->GetShips()) { Names.AddUnique(S.Name); } }
	// (Of the crew, those the text speaks of: there may be five hundred of them.)
	const UCrewRosterSubsystem* R = Roster();
	if (!R || !M) { return; }
	FString All = M->Brief; for (const FString& L : M->Log) { All += L; } if (const FMissionStage* St = M->Current()) { All += St->Text; } All += CameOf.Text;
	for (const FCrewMember& C : R->GetRoster()) { if (All.Contains(C.FullName(), ESearchCase::CaseSensitive)) { Names.AddUnique(C.FullName()); Names.AddUnique(C.Styled()); } }
}

void UMissionPanel::FillReading()
{
	const UMissionSubsystem* M = Missions();
	if (!M) { return; }
	const FMission* Sel = Subject_();
	GatherNames(Sel);
	if (Show == FleetList)
	{
		const UFleetSubsystem* F = Fleet(); const FFleetShip* S = F ? F->Find(SelectedShip) : nullptr;
		if (S) { FillShip(*S); } else { PutPara(TEXT("Choose a ship."), Lcars::Dim); }
	}
	else if (Show == Others) { if (SelectedPeople > 0) { FillPeople(SelectedPeople); } else { PutPara(TEXT("Choose a people."), Lcars::Dim); } }
	else if (Show == Inbox)
	{
		if (M->GetInbox().IsValidIndex(SelectedMessage)) { FillMessage(M->GetInbox()[SelectedMessage]); } else { PutPara(TEXT("Choose a message."), Lcars::Dim); }
	}
	else if (Sel && Rows.Contains(Sel->Id)) { FillMission(*Sel); }
	else { PutPara(Rows.Num() > 0 ? TEXT("Choose a mission.") : TEXT(""), Lcars::Dim); }
}

void UMissionPanel::FillMission(const FMission& M)
{
	const UMissionSubsystem* Sub = Missions();
	const bool bOpenPage = IsOpen();
	PutTitle(M.Title);
	const FString Kind = Sentence(FName::NameToDisplayString(UMissionSubsystem::KindName(M.Kind), false).ToLower());   // ("FirstContact" is the console's word for it)
	const FString Where = M.TargetName.IsEmpty() || M.Title.Contains(M.TargetName) ? FString() : Sub->TargetNameOf(M);
	PutMeta(UMissionSubsystem::StateName(M.State), StateColor(M.State), { M.From.IsEmpty() ? Kind : FString::Printf(TEXT("%s, from %s"), *Kind, *M.From), Where, DueText(M) });

	if (CameOf.Mission == M.Id)
	{
		// What came of the last thing done, before anything else.
		UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		const FLinearColor Col = CameOf.bGood ? Lcars::Green : Lcars::Salmon;
		if (UHorizontalBoxSlot* S = Row->AddChildToHorizontalBox(Sized(Lcars::MakeBlock(WidgetTree, Col, Lcars::NoRadii), 7.f))) { S->SetVerticalAlignment(VAlign_Fill); }
		UBorder* Body = Lcars::MakeBlock(WidgetTree, Lcars::Well, Lcars::NoRadii);
		UVerticalBox* In = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		UHorizontalBox* Top = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		Top->AddChildToHorizontalBox(Lcars::Tag(WidgetTree, CameOf.Tag, Col));
		if (!CameOf.Check.IsEmpty()) { UTextBlock* T = Lcars::MakeText(WidgetTree, CameOf.Check, Lcars::NoteType, Lcars::Dim, false, false); T->SetAutoWrapText(true); if (UHorizontalBoxSlot* S = Top->AddChildToHorizontalBox(T)) { S->SetSize(FSlateChildSize(ESlateSizeRule::Fill)); S->SetPadding(FMargin(14.f, 0.f, 0.f, 0.f)); S->SetVerticalAlignment(VAlign_Center); } }
		if (UVerticalBoxSlot* S = In->AddChildToVerticalBox(Top)) { S->SetPadding(FMargin(0.f, 0.f, 0.f, 6.f)); }
		In->AddChildToVerticalBox(Lcars::Prose(WidgetTree, SlonkProse::Marked(CameOf.Text, Names), 16.5f, FLinearColor::White));
		Body->AddChild(In); if (UBorderSlot* S = Cast<UBorderSlot>(In->Slot)) { S->SetPadding(FMargin(18.f, 12.f, 18.f, 14.f)); }
		if (UHorizontalBoxSlot* S = Row->AddChildToHorizontalBox(Body)) { S->SetSize(FSlateChildSize(ESlateSizeRule::Fill)); }
		Put(Reading, Row, 0.f, 16.f);
	}

	PutLead(M.Brief);
	if (!bOpenPage)
	{
		// The summary: enough to know what it is, and the way in.
		if (const FMissionStage* St = M.State == EMissionState::Active ? M.Current() : nullptr)
		{
			int32 N = 0; for (const FMissionOption& O : St->Options) { N += M.Offers(O) ? 1 : 0; }
			PutPara(FString::Printf(TEXT("%s: %s."), *St->Title, N == 1 ? TEXT("one thing the captain might do") : *FString::Printf(TEXT("%d things the captain might do"), N)), Lcars::Dim);
		}
		else if (M.State == EMissionState::Offered) { PutPara(M.Source == EMissionSource::Starbase ? FString::Printf(TEXT("Posted at %s."), *M.PostedAt) : Unposted(M), Lcars::Dim); }
		else if (M.Log.Num() > 0) { const TArray<SlonkProse::FEntry> E = SlonkProse::Entries(M.Log); const SlonkProse::FEntry& Last = E.Last();
			// (One that ran out with nothing done has its brief for its log's first words: once is enough.)
			FString Said = Last.Body.Replace(*M.Brief, TEXT("")).TrimStartAndEnd(); if (!Last.Head.IsEmpty() && Last.Head != M.Brief) { Said = Said.IsEmpty() ? Last.Head : Last.Head + TEXT(": ") + Said; }
			if (!Said.IsEmpty()) { PutPara(Said, Lcars::Dim); }
		}
		UVerticalBox* Pills = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		auto Pill = [&](const TCHAR* Label, const TCHAR* Small, const FLinearColor& Col, TFunction<void()> Fn) { if (UVerticalBoxSlot* S = Pills->AddChildToVerticalBox(MakePill(Label, Small, Col, MoveTemp(Fn), Lcars::AllRound(31.f), 62.f, 456.f))) { S->SetHorizontalAlignment(HAlign_Left); S->SetPadding(FMargin(0.f, 0.f, 0.f, 9.f)); } };
		Pill(M.IsOpen() ? TEXT("Open it") : TEXT("Read it"), TEXT("Enter"), StateColor(M.State), [this]() { SetOpen(true); });
		const int32 Id = M.Id;
		if (M.State == EMissionState::Offered) { Pill(TEXT("Accept"), TEXT("take it on"), Lcars::Orange, [this, Id]() { TakeOn(Id); }); }
		Put(Reading, Pills, 14.f, 0.f);
		return;
	}

	if (const FString Whom = Concerns(M); !Whom.IsEmpty() && M.IsOpen()) { PutPara(FString::Printf(TEXT("It concerns %s. The crew's feelings about them weigh on every attempt, and what happens here will move them."), *Whom), Lcars::Gold); }
	if (M.State == EMissionState::Active)
	{
		if (const FMissionStage* St = M.Current())
		{
			if (M.Kind == EMissionKind::Assize) { FillCourt(M, *St); }
			else { PutHeading(St->Title); PutText(St->Text); }
			if (St->bAtTarget && !Sub->IsAtTarget(M)) { PutPara(FString::Printf(TEXT("Not yet in range of %s. Set course, and close to within hailing distance."), *Sub->TargetNameOf(M)), Lcars::Alarm); }
		}
	}
	else if (M.State == EMissionState::Offered) { PutPara(M.Source == EMissionSource::Starbase ? FString::Printf(TEXT("Posted at %s."), *M.PostedAt) : Unposted(M), Lcars::Dim); }
	// The log, but for the brief said over again at the head of it.
	TArray<FString> Rest = M.Log;
	if (Rest.Num() > 0 && Rest[0].EndsWith(M.Brief)) { Rest.RemoveAt(0); }
	if (Rest.Num() > 0) { PutHeading(M.IsOpen() ? TEXT("The log so far") : TEXT("The log")); PutLog(Rest); }
}

void UMissionPanel::FillCourt(const FMission& M, const FMissionStage& St)
{
	using namespace Lcars;
	const UMissionSubsystem* Sub = Missions();
	const FAssizeState S = SlonkAssize::Taken(M.Gauges);
	const TArray<SlonkProse::FBlock> Text = SlonkProse::Blocks(St.Text);
	for (const SlonkProse::FBlock& B : Text) { if (!B.bPoint) { PutPara(B.Text); } }

	// The deeds, by what can be said for them: what the board's points say in words, to be compared at a glance.
	PutHeading(TEXT("What it has called out of the log"));
	constexpr float CellW = 88.f, HeardW = 104.f;
	auto Across = [this]() { return WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass()); };
	auto Cell = [&](UHorizontalBox* Row, UWidget* Is, float W) { USizeBox* B = Sized(Is, W); if (USizeBoxSlot* Sl = Cast<USizeBoxSlot>(Is->Slot)) { Sl->SetHorizontalAlignment(HAlign_Center); Sl->SetVerticalAlignment(VAlign_Center); } if (UHorizontalBoxSlot* Sl = Row->AddChildToHorizontalBox(B)) { Sl->SetVerticalAlignment(VAlign_Fill); } };
	{
		UHorizontalBox* Heads = Across();
		if (UHorizontalBoxSlot* Sl = Heads->AddChildToHorizontalBox(MakeText(WidgetTree, TEXT("Deed"), SmallCaps, Dim, false, true))) { Sl->SetSize(FSlateChildSize(ESlateSizeRule::Fill)); Sl->SetVerticalAlignment(VAlign_Bottom); }
		for (int32 m = 0; m < SlonkAssize::Measures; ++m) { UTextBlock* T = MakeText(WidgetTree, SlonkAssize::MeasureHead((EMeasure)m), SmallCaps, Dim, false, true); T->SetJustification(ETextJustify::Center); T->SetWrapTextAt(CellW - 8.f); T->SetLineHeightPercentage(0.9f); Cell(Heads, T, CellW); }
		Cell(Heads, MakeText(WidgetTree, TEXT("Heard"), SmallCaps, Dim, false, true), HeardW);
		Put(Reading, Heads, 0.f, 4.f);
	}
	const TArray<int32> Its = Numbered(M);
	for (int32 k = 0; k < S.Deeds.Num() && St.Options.IsValidIndex(k); ++k)
	{
		const FAssizeDeed& D = S.Deeds[k];
		const bool bHeard = D.Lamps >= 0, bOn = Option == k;
		ULcarsButton* B = WidgetTree->ConstructWidget<ULcarsButton>(ULcarsButton::StaticClass());
		B->Wear(FLinearColor::Transparent, Lcars::NoRadii);
		UHorizontalBox* Face = Across();
		if (UHorizontalBoxSlot* Sl = Face->AddChildToHorizontalBox(MakeNumber(Its.IndexOfByKey(k) + 1, bOn ? Sky : bHeard ? Rule : Lilac, Its.Contains(k) ? 8.f : 30.f))) { Sl->SetVerticalAlignment(VAlign_Fill); }
		UBorder* Body = MakeBlock(WidgetTree, Well, Lcars::NoRadii);
		UHorizontalBox* Line = Across();
		UTextBlock* Name = MakeText(WidgetTree, Sub->AssizeDeedText(M, k), 14.5f, bHeard ? Dim : Ink, false, false); Cut(Name);
		if (UHorizontalBoxSlot* Sl = Line->AddChildToHorizontalBox(Name)) { Sl->SetSize(FSlateChildSize(ESlateSizeRule::Fill)); Sl->SetVerticalAlignment(VAlign_Center); }
		for (int32 m = 0; m < SlonkAssize::Measures; ++m) { const bool bYes = ((D.Facts >> m) & 1) != 0; Cell(Line, Sized(MakeBlock(WidgetTree, bYes ? Gold : Hex(0x3D3A4F), AllRound(bYes ? 7.f : 1.f)), bYes ? 31.f : 12.f, bYes ? 14.f : 3.f), CellW); }
		TArray<int32> Lit; if (bHeard) { for (int32 i = 0; i < SlonkAssize::SeatCount; ++i) { Lit.Add((D.Lamps >> i) & 1); } }
		Cell(Line, bHeard ? Lamps(WidgetTree, Lit, 15.f) : MakeText(WidgetTree, FString(), SmallCaps, Dim, false, true), HeardW);
		Body->AddChild(Line); if (UBorderSlot* Sl = Cast<UBorderSlot>(Line->Slot)) { Sl->SetPadding(FMargin(16.f, 0.f, 0.f, 0.f)); Sl->SetVerticalAlignment(VAlign_Fill); }
		if (UHorizontalBoxSlot* Sl = Face->AddChildToHorizontalBox(Body)) { Sl->SetSize(FSlateChildSize(ESlateSizeRule::Fill)); }
		if (UButtonSlot* Sl = Cast<UButtonSlot>(B->AddChild(Face))) { Sl->SetPadding(FMargin(0.f)); Sl->SetHorizontalAlignment(HAlign_Fill); Sl->SetVerticalAlignment(VAlign_Fill); }
		B->SetSkin(Body, bOn ? WellOn : Well, bOn ? Brighter(WellOn, 0.01f) : bHeard ? Well : WellOver);
		Bind(B, [this, k, bHeard]() { if (!bHeard) { ChooseOption(k); } }, Sub->AssizeDeedText(M, k));
		Put(Reading, Sized(B, 0.f, 44.f), 0.f, 5.f);
	}

	PutHeading(TEXT("What the judgment brings"));
	for (int32 White = SlonkAssize::SeatCount; White >= 0; --White)
	{
		TArray<int32> Lit; for (int32 i = 0; i < SlonkAssize::SeatCount; ++i) { Lit.Add(i < White ? 1 : 0); }
		UHorizontalBox* Row = Across();
		USizeBox* L = Sized(Lamps(WidgetTree, Lit, 15.f), 100.f, 27.f);
		if (UHorizontalBoxSlot* Sl = Row->AddChildToHorizontalBox(L)) { Sl->SetVerticalAlignment(VAlign_Top); }
		if (UHorizontalBoxSlot* Sl = Row->AddChildToHorizontalBox(Prose(WidgetTree, SlonkProse::Marked(SlonkAssize::PriceText(White)), BodyType, White == 0 ? Alarm : Ink))) { Sl->SetSize(FSlateChildSize(ESlateSizeRule::Fill)); }
		Put(Reading, Row, 0.f, 7.f);
	}

	PutHeading(TEXT("How it stands"));
	for (const SlonkProse::FBlock& B : Text)
	{
		// (All but the deeds and the prices, which are over it.)
		bool bShown = B.Text.StartsWith(SlonkAssize::PriceText(SlonkAssize::SeatCount));
		for (int32 k = 0; k < S.Deeds.Num() && !bShown; ++k) { bShown = B.Text.StartsWith(Sub->AssizeDeedText(M, k) + TEXT(". For it: ")); }
		if (B.bPoint && !bShown) { PutPoint(B.Text); }
	}
}

void UMissionPanel::FillMessage(const FStarfleetMessage& Msg)
{
	PutTitle(Msg.Subject);
	PutMeta(TEXT("Message"), Lcars::Periwinkle, { FString::Printf(TEXT("From %s"), *Msg.From), FString::Printf(TEXT("Stardate %.1f"), Msg.Stardate) });
	PutText(Msg.Text, true);
	const FMission* Ms = Missions()->Find(Msg.MissionId);
	if (!Ms) { return; }
	PutHeading(TEXT("The mission it is about"));
	PutPara(FString::Printf(TEXT("*%s*, %s. %s."), *Ms->Title, *UMissionSubsystem::StateName(Ms->State).ToLower(), *DueText(*Ms)));
	const int32 Id = Ms->Id; const bool bOpenMission = Ms->IsOpen();
	UVerticalBox* Pills = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	auto Pill = [&](const TCHAR* Label, const TCHAR* Small, const FLinearColor& Col, TFunction<void()> Fn) { if (UVerticalBoxSlot* S = Pills->AddChildToVerticalBox(MakePill(Label, Small, Col, MoveTemp(Fn), Lcars::AllRound(31.f), 62.f, 456.f))) { S->SetHorizontalAlignment(HAlign_Left); S->SetPadding(FMargin(0.f, 0.f, 0.f, 9.f)); } };
	if (Ms->State == EMissionState::Offered) { Pill(TEXT("Accept"), TEXT("take it on"), Lcars::Orange, [this, Id]() { if (TakeOn(Id)) { Open(Id); } }); }
	Pill(bOpenMission ? TEXT("To the board") : TEXT("To the log"), TEXT("open it there"), StateColor(Ms->State), [this, Id, bOpenMission]() { SelectedId = Id; ShowPage(bOpenMission ? Board : Log); SetOpen(true); });
	Put(Reading, Pills, 10.f, 0.f);
}

void UMissionPanel::FillShip(const FFleetShip& S)
{
	const UFleetSubsystem* F = Fleet(); const UCrewRosterSubsystem* R = Roster();
	for (const FFleetPerson& P : S.Notables) { Names.AddUnique(P.Person.Styled()); }
	PutTitle(S.Name);
	PutMeta(S.bLost ? TEXT("Lost") : S.Mission.Trouble != EFleetTrouble::None ? TEXT("In trouble") : S.Mission.IsActive() ? TEXT("Under way") : TEXT("On station"),
		S.bLost ? Lcars::Salmon : S.Mission.Trouble != EFleetTrouble::None ? Lcars::Orange : S.Mission.IsActive() ? Lcars::Sky : Lcars::Lavender,
		{ FString::Printf(TEXT("NCC-%04d   %s class"), S.RegistryNumber, *S.ShipClass), FString::Printf(TEXT("out of %s, %s"), *S.HomeStation, *S.SystemName), F->Nearby().Contains(&S) ? FString(TEXT("in range")) : FString() });
	if (S.bLost) { PutLead(TEXT("Lost with all hands.")); }
	else if (S.Mission.IsActive())
	{
		PutLead(FString::Printf(TEXT("%s: %s%s."), *Sentence(S.Mission.Title), *S.TaskText(), S.Mission.bFar ? TEXT(", out of the system") : TEXT("")));
		if (S.Mission.Trouble != EFleetTrouble::None) { PutPara(FString::Printf(TEXT("In trouble for %.0f hours: %s.%s"), S.Mission.TroubleHours, *S.Mission.TroubleText, S.Mission.SupportMissionId >= 0 ? TEXT(" Her call for support is on the board.") : TEXT("")), Lcars::Alarm); }
		else if (S.Mission.AssistMissionId >= 0) { PutPara(TEXT("A way to lend a hand is on the board."), Lcars::Gold); }
		else if (S.Mission.bAssisted) { PutPara(TEXT("We lent a hand."), Lcars::Gold); }
	}
	else { PutLead(FString::Printf(TEXT("Alongside %s."), *S.HomeStation)); }
	if (!IsOpen())
	{
		PutPara(FString::Printf(TEXT("Captain %s commanding."), *S.Captain.FullName()), Lcars::Dim);
		UVerticalBox* Pills = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		if (UVerticalBoxSlot* Sl = Pills->AddChildToVerticalBox(MakePill(TEXT("Open it"), TEXT("Enter"), Lcars::Sky, [this]() { SetOpen(true); }, Lcars::AllRound(31.f), 62.f, 456.f))) { Sl->SetHorizontalAlignment(HAlign_Left); }
		Put(Reading, Pills, 14.f, 0.f);
		return;
	}
	PutHeading(TEXT("Senior staff"));
	auto Person = [&](const FString& Who, const FString& What, const FString& Ties) { UTextBlock* V = nullptr; AddRow(Reading, What, Who + (Ties.IsEmpty() ? FString() : FString::Printf(TEXT(" (%s)"), *Ties)), Lcars::Ink, 15.f, &V); };
	Person(FString::Printf(TEXT("%s, %s"), *S.Captain.Styled(), *S.Captain.Species), TEXT("Commanding"), FString());
	for (const FFleetPerson& P : S.Officers) { Person(P.Person.Styled(), P.Person.Posting, UFleetSubsystem::TiesText(P, R)); }
	if (S.Notables.Num() > 0)
	{
		PutHeading(TEXT("People we know aboard"));
		for (const FFleetPerson& P : S.Notables) { Person(FString::Printf(TEXT("%s; %s"), *P.Person.Styled(), *P.Origin), UCrewRosterSubsystem::DepartmentName(P.Person.Department), UFleetSubsystem::TiesText(P, R)); }
	}
	if (S.Log.Num() > 0)
	{
		PutHeading(TEXT("Her log"));
		TArray<FString> Last; for (int32 i = FMath::Max(0, S.Log.Num() - 24); i < S.Log.Num(); ++i) { Last.Add(S.Log[i]); }
		PutLog(Last, true);
	}
}

// ---------------------------------------------------------------------------------------------------------------------
// The column beside it

FString UMissionPanel::Price(const FMission& M, const FMissionOption& O, FLinearColor& Color) const
{
	const UMissionSubsystem* Sub = Missions();
	const bool bRisk = O.Risk > 0.f || O.WrongBlow > 0.f;
	Color = bRisk ? Lcars::Salmon : O.bSure ? Lcars::Lilac : O.Science > 0 ? Lcars::Gold : Lcars::Sky;
	if (M.Kind == EMissionKind::Assize)
	{
		if (O.Does == FName(TEXT("Turn"))) { Color = Lcars::Gold; return TEXT("Risk"); }
		if (O.Does == FName(TEXT("Judge"))) { Color = Lcars::Salmon; return TEXT("For good"); }
		if (O.Does == FName(TEXT("Unheard"))) { Color = Lcars::Lilac; return TEXT("Core cold, 2 days"); }
		if (O.Hours > 0.f) { return TEXT("A sitting"); }
	}
	if (const FString Now = UMissionSubsystem::StandsNow(M, O); !Now.IsEmpty()) { Color = Lcars::Lilac; return Now; }
	if (UMissionSubsystem::IsStanding(M, O)) { const bool bGiven = UMissionSubsystem::IsGiven(M, O); Color = bGiven ? Lcars::Gold : Lcars::Lilac; return bGiven ? TEXT("Take it back") : TEXT(""); }   // (the line says what pressing it would order)
	TArray<FString> Said;
	if (UMissionSubsystem::IsGuess(M, O)) { Said.Add(TEXT("A guess")); }
	else if (!O.bSure && !O.bNeedsSurvey && !O.bNeedsWorks) { Said.Add(OddsWord(Sub->Odds(M, O))); }
	if (O.Hours > 0.f) { Said.Add(FString::Printf(TEXT("%.0f h"), O.Hours)); }
	else if (O.bSure && bRisk) { Said.Add(TEXT("Risk")); }
	// (What it would come to, where that is known: so that what is bold can be set against what is safe.)
	if (UMissionSubsystem::IsWorthKnown(M, O)) { if (const int32 By = UMissionSubsystem::Comes(M, O, true); By != 0) { Said.Add(FString::Printf(TEXT("%+d"), By)); } }
	return FString::Join(Said, TEXT(", "));
}

void UMissionPanel::FillAside()
{
	if (Show == FleetList) { const UFleetSubsystem* F = Fleet(); if (const FFleetShip* S = F ? F->Find(SelectedShip) : nullptr) { FillShipAside(*S); } return; }
	if (Show == Others) { if (SelectedPeople > 0) { FillPeopleAside(SelectedPeople); } return; }
	const FMission* M = Subject_();
	if (!M || Show == Inbox) { return; }
	if (!M->IsOpen()) { FillOutcome(*M); return; }
	if (M->State == EMissionState::Offered)
	{
		const int32 Id = M->Id;
		Put(AsideTop, Lcars::MakeText(WidgetTree, TEXT("The captain's choice"), 15.f, Lcars::Peach, false, true), 4.f, 8.f);
		Put(AsideTop, MakePill(TEXT("Accept"), TEXT("take it on"), Lcars::Orange, [this, Id]() { TakeOn(Id); }, Lcars::AllRound(31.f)));
		PutFact(TEXT("Starfleet's regard for it"), FString::Printf(TEXT("%+d"), M->Standing));
		return;
	}
	if (M->Kind == EMissionKind::Assize) { FillCourtAside(*M); } else { FillChoices(*M); }
}

void UMissionPanel::FillChoices(const FMission& M)
{
	const UMissionSubsystem* Sub = Missions();
	const FMissionStage* St = M.Current(); if (!St) { return; }
	const bool bHere = !St->bAtTarget || Sub->IsAtTarget(M);
	if (M.PassHours > 0.0)
	{
		// The hours there are, as bars to be seen going.
		const int32 Left = FMath::FloorToInt(Sub->PassHoursLeft(M) + 0.01), Of = FMath::Max(FMath::CeilToInt(M.PassHours), Left);
		FString Figure, Word; Due(M, Figure, Word);
		UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		if (UHorizontalBoxSlot* S = Row->AddChildToHorizontalBox(Lcars::MakeText(WidgetTree, Word.IsEmpty() ? Figure : Figure == TEXT("Now") ? Word : FString::Printf(TEXT("%s %s left"), *Figure, *Word), 14.f, Lcars::Peach, false, true))) { S->SetVerticalAlignment(VAlign_Center); S->SetPadding(FMargin(0.f, 0.f, 18.f, 0.f)); }
		if (UHorizontalBoxSlot* S = Row->AddChildToHorizontalBox(Lcars::Pips(WidgetTree, Left, Of, Left <= 1 ? Lcars::Salmon : Lcars::Orange))) { S->SetSize(FSlateChildSize(ESlateSizeRule::Fill)); S->SetVerticalAlignment(VAlign_Center); }
		Put(AsideTop, Row, 4.f, 12.f);
	}
	Put(AsideTop, Lcars::MakeText(WidgetTree, TEXT("The captain's choice"), 15.f, Lcars::Peach, false, true), 4.f, 8.f);
	// (What can be known of her before anybody is sent.)
	if (UMissionSubsystem::WantsScan(M)) { const bool bDone = UMissionSubsystem::IsScanned(M); PutFact(TEXT("Sensors"), bDone ? TEXT("scanned: better odds") : TEXT("not scanned yet")); }
	const int32 Id = M.Id; const TArray<int32> Its = Numbered(M);
	for (int32 i = 0; i < St->Options.Num(); ++i)
	{
		const FMissionOption& O = St->Options[i];
		// (What nobody aboard knows to try yet is not on the board, nor what has told all it can.)
		if (!M.Offers(O)) { continue; }
		FLinearColor Col; const FString Cost = Price(M, O, Col);
		const bool bStanding = UMissionSubsystem::IsStanding(M, O), bCan = bHere && Sub->HasHoursFor(M, O);
		// (What there is no longer the time for is still to be read, and to be asked about.)
		Put(Aside, MakeChoice(O.Text, bCan ? Cost : bHere ? FString(TEXT("No time")) : Cost, bCan ? Col : Lcars::Darker(Lcars::Lilac, 0.45f), Option == i, [this, i, bStanding, Id]() { if (bStanding) { Do(i); } else { ChooseOption(i); } }, true, FString(), Its.IndexOfByKey(i) + 1), 0.f, 6.f);
	}
	for (int32 i = 0; i < Crowd(); ++i)
	{
		Put(Aside, MakeChoice(FString::Printf(TEXT("A spare choice, number %d, that says rather more about itself than there is room for on the one line"), i + 1), TEXT("Even, 2 h"), Lcars::Lilac, Option == SpareOption + i, [this, i]() { Option = SpareOption + i; }), 0.f, 6.f);
	}
	// (A ship that is at one star or another, and nobody knows which: a course for any of them is laid in from here.)
	const TArray<UMissionSubsystem::FCourse> Courses = Ways(M);
	if (Courses.Num() > 0)
	{
		Put(Aside, Lcars::MakeText(WidgetTree, TEXT("Set course, at warp 7"), 15.f, Lcars::Peach, false, true), 12.f, 8.f);
		int32 Number = Its.Num();
		for (const UMissionSubsystem::FCourse& Each : Courses)
		{
			++Number;
			const double Days = Each.Days; const int32 N = FMath::Max(FMath::RoundToInt32(Days), 1);
			Put(Aside, MakeChoice(Each.To, Days < 0.0 ? FString() : FString::Printf(TEXT("%d %s"), N, N == 1 ? TEXT("day") : TEXT("days")), Lcars::Sky, false, [this, Id, Name = Each.To, bWorld = Each.bWorld]() { SetCourseTo(Name, Missions() ? Missions()->Find(Id) : nullptr, bWorld); }, true, FString(), Number), 0.f, 6.f);
		}
	}
	if (!bHere && Option >= 0 && Option < SpareOption) { Mights(M, St->Options[Option], Option); }   // (there are no cards for them yet, but they can be read)
	if (!bHere) { Put(AsideFoot, MakePill(TEXT("Set course"), Sub->TargetNameOf(M), Lcars::Sky, [this]() { SetCourse(); }, Lcars::AllRound(31.f)), 14.f, 0.f); }
	else if (Option >= 0) { FillFoot(M, Option); }
	else if (!St->Options.ContainsByPredicate([&M](const FMissionOption& O) { return M.Offers(O); })) { PutPara(TEXT("There is nothing more to be done here. The rest is to go and see."), Lcars::Dim, AsideFoot, 14.f); }
	else
	{
		const bool bOrders = St->Options.ContainsByPredicate([&M](const FMissionOption& O) { return M.Offers(O) && UMissionSubsystem::IsStanding(M, O); });
		PutPara(FString(TEXT("Choose one, to see who would go and how likely they are to carry it. ")) + (bOrders ? TEXT("The orders to the ship are given at a press, and taken back at another; nothing else is done till it is carried out.") : TEXT("Nothing is done till it is ordered.")), Lcars::Dim, AsideFoot, 14.f);
	}
}

FString UMissionPanel::TakesText(const FMission& M, const FMissionOption& O)
{
	const bool bGuess = UMissionSubsystem::IsGuess(M, O), bChecked = !O.bSure && !O.bNeedsSurvey && !O.bNeedsWorks;
	FString Takes;
	const FString Skill = UCrewRosterSubsystem::SkillName(O.Skill).ToLower();
	if (bChecked) { Takes = FString::Printf(TEXT("It asks for *%s*, against %.0f."), *Skill, O.Difficulty); }
	else if (O.bNeedsSurvey) { Takes = TEXT("It wants the survey complete, and nothing more."); }
	else if (O.bNeedsWorks) { Takes = TEXT("It wants the works finished, and nothing more."); }
	else { Takes = TEXT("It is an order, and is carried as given."); }
	if (O.Hours > 0.f) { Takes += M.Kind == EMissionKind::Assize ? FString(TEXT(" It is *a sitting* gone.")) : FString::Printf(TEXT(" It takes *%s*."), *HoursText(O.Hours)); }
	if (bGuess) { Takes += TEXT(" It is *one answer of several*, and it may be the wrong one, whoever gives it."); }
	if (O.WrongBlow > 0.f) { Takes += O.Does == FName(TEXT("Fire")) ? TEXT(" It is a blow to the ship, carried or not.") : TEXT(" A wrong one is a blow to the ship."); }
	if (O.Risk > 0.f) { Takes += TEXT(" If it goes badly somebody may be hurt."); }
	if (O.bBold) { Takes += TEXT(" It is *a bold way*: luck has a part in it, whoever goes."); }
	const bool bEnds = O.bFailEndsMission && bChecked && M.PassHours <= 0.0;
	if (UMissionSubsystem::IsWorthKnown(M, O))
	{
		const int32 Well = UMissionSubsystem::Comes(M, O, true), Ill = UMissionSubsystem::Comes(M, O, false);
		if (!bChecked) { Takes += Well > 0 ? FString::Printf(TEXT(" %s *%+d* of Starfleet's regard."), O.NextOnSuccess >= 0 ? TEXT("With the rest done well it comes to") : TEXT("It is worth"), Well) : Well < 0 ? FString::Printf(TEXT(" It costs *%d* of Starfleet's regard."), -Well) : FString(TEXT(" Starfleet will think no more and no less of us for it.")); }
		else
		{
			const FString If = bEnds ? FString() : Ill > 0 ? FString::Printf(TEXT(", and *%+d* if it goes badly"), Ill) : Ill < 0 ? FString::Printf(TEXT(", and it costs *%d* if it goes badly"), -Ill) : FString(TEXT(", and nothing if it goes badly"));
			Takes += Well < 0 ? FString::Printf(TEXT(" It costs *%d* of Starfleet's regard even if it goes well%s."), -Well, *If) : FString::Printf(TEXT(" %s *%+d* of Starfleet's regard%s."), O.NextOnSuccess >= 0 ? TEXT("With the rest done well it comes to") : TEXT("Done well it is worth"), Well, *If);
		}
		// (And what those it is about would make of it.)
		if (SlonkPowers::Called(M.Group) != SlonkPowers::EPower::None)
		{
			const FString Who = M.Group.ToString() + TEXT("s");
			if (O.Theirs != 0.f) { Takes += FString::Printf(TEXT(" The %s would think *%s* of us for it%s."), *Who, O.Theirs > 0.f ? TEXT("the better") : TEXT("the worse"), bChecked && O.TheirsIfNot < 0.f && O.Theirs > 0.f ? TEXT(", and the worse if it goes badly") : TEXT("")); }
			else if (bChecked && O.TheirsIfNot < 0.f) { Takes += FString::Printf(TEXT(" The %s would think *the worse* of us if it goes badly."), *Who); }
		}
	}
	if (bEnds) { Takes += FString::Printf(TEXT(" If it goes badly, that is the *end* of it, and it costs *%d* of Starfleet's regard."), M.FailLoss >= 0 ? M.FailLoss : M.Standing / 2); }
	if (O.Science > 0) { Takes += TEXT(" There is science in it."); }
	return Takes;
}

void UMissionPanel::Swap(int32 Id, int32 Who, bool bOne, const TArray<int32>& On)
{
	UMissionSubsystem* Sub = Missions(); if (!Sub) { return; }
	TArray<int32> Next = On;
	if (bOne)
	{
		// (First of those the captain has named, or off the list again; the others stay named for what else there is to do.)
		const FMission* Now = Sub->Find(Id); Next = Now ? Now->Party : TArray<int32>();
		const bool bWas = Next.Num() > 0 && On.Contains(Who); Next.Remove(Who); if (!bWas) { Next.Insert(Who, 0); }
	}
	else if (Next.Contains(Who)) { Next.Remove(Who); } else { Next.Add(Who); }
	FString Reply; Sub->SetParty(Id, Next, Reply);
}

void UMissionPanel::Mights(const FMission& M, const FMissionOption& O, int32 Index)
{
	const UMissionSubsystem* Sub = Missions(); const UCrewRosterSubsystem* R = Roster(); if (!Sub || !R) { return; }
	const bool bSpare = Index >= SpareOption; const TArray<int32> Now = bSpare ? Sub->WhoMight(M, O, 6) : MayGo(), On = bSpare ? TArray<int32>() : Going();
	const FString Key = FString::Printf(TEXT("%d|%d|%d"), M.Id, M.Stage, Index); if (Key != MightKey) { MightKey = Key; MightPage = 0; MightAll = On; }
	// (Who goes as it stands before those who might. After that the same cards stay in the same places, but for those who can go no longer.)
	MightAll.RemoveAll([R](int32 Id) { const FCrewMember* C = R->Find(Id); return !C || !C->IsFit() || !C->IsAboard(); }); for (int32 Each : On) { MightAll.AddUnique(Each); } for (int32 Each : Now) { if (MightAll.Num() < 24) { MightAll.AddUnique(Each); } }
	MightPage = FMath::Clamp(MightPage, 0, FMath::Max(FMath::DivideAndRoundUp(MightAll.Num(), 6) - 1, 0));
}

void UMissionPanel::FillFoot(const FMission& M, int32 Index)
{
	const UMissionSubsystem* Sub = Missions(); const UCrewRosterSubsystem* R = Roster();
	const FMissionStage* St = M.Current();
	const bool bSpare = Index >= SpareOption;
	if (!St || !R || (!bSpare && !St->Options.IsValidIndex(Index))) { return; }
	const FMissionOption O = bSpare ? FMissionOption() : St->Options[Index];
	const bool bOne = O.Does == FName(TEXT("Judge")) || O.Does == FName(TEXT("Officer")), bChecked = !O.bSure && !O.bNeedsSurvey && !O.bNeedsWorks;
	Put(AsideFoot, Lcars::Heading(WidgetTree, TEXT("What it takes")), 12.f, 4.f);
	const FString Takes = TakesText(M, O);
	Put(AsideFoot, Lcars::Prose(WidgetTree, SlonkProse::Marked(Takes), 14.f), 0.f, 6.f);

	// Who goes: the cards put them on and take them off.
	if (bChecked || bOne)
	{
		// (Six at a time, as they stood when the list was made. Who goes and stands on another six is named under them.)
		Mights(M, O, Index); TArray<int32> Might; for (int32 k = MightPage * 6; k < FMath::Min(MightAll.Num(), MightPage * 6 + 6); ++k) { Might.Add(MightAll[k]); }
		const TArray<int32> On = bSpare ? Sub->WhoGoes(M, O) : Going();
		TArray<FString> Else; for (int32 Id : On) { if (const FCrewMember* C = Might.Contains(Id) ? nullptr : R->Find(Id)) { Else.Add(C->Styled()); } }
		UHorizontalBox* Head = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		if (UHorizontalBoxSlot* S = Head->AddChildToHorizontalBox(Lcars::MakeText(WidgetTree, bOne ? TEXT("Who it would be") : TEXT("Who goes"), 15.f, Lcars::Peach, false, true))) { S->SetSize(FSlateChildSize(ESlateSizeRule::Fill)); S->SetVerticalAlignment(VAlign_Bottom); }
		if (bChecked) { const float Odds = Sub->Odds(M, O); Head->AddChildToHorizontalBox(Lcars::MakeText(WidgetTree, OddsWord(Odds), 18.f, Odds >= 0.4f ? Lcars::Sky : Lcars::Alarm, false, true)); }
		Put(AsideFoot, Head, 4.f, 6.f);
		const int32 Id = M.Id;
		for (int32 i = 0; i < FMath::Min(Might.Num(), 6); i += 3)
		{
			UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
			for (int32 k = i; k < i + 3; ++k)
			{
				const FCrewMember* C = Might.IsValidIndex(k) ? R->Find(Might[k]) : nullptr;
				UWidget* Card = nullptr;
				if (C)
				{
					const int32 Who = C->Id; const bool bOn = On.Contains(Who);
					// (Short, for a card is narrow: the rank and the last name, and their figure at what is asked for.)
					const FString Rank = C->Department == ECrewDepartment::Medical && C->Rank >= ECrewRank::Lieutenant ? FString(TEXT("Dr.")) : UCrewRosterSubsystem::RankShort(C->Rank);
					const FString Short = C->LastName.IsEmpty() ? C->Styled() : (Rank + TEXT(" ") + C->LastName).TrimStart();
					Card = MakeChip(Short, FString::Printf(TEXT("%s %.0f"), bChecked ? *UCrewRosterSubsystem::SkillName(O.Skill) : *UCrewRosterSubsystem::DepartmentName(C->Department), C->Skill(O.Skill)), bOn, [this, Id, Who, On, bOne]() { Swap(Id, Who, bOne, On); }, C->Styled());
				}
				else { Card = Sized(nullptr, 0.f, 1.f); }
				if (UHorizontalBoxSlot* S = Row->AddChildToHorizontalBox(Card)) { S->SetSize(FSlateChildSize(ESlateSizeRule::Fill)); S->SetPadding(FMargin(0.f, 0.f, k == i + 2 ? 0.f : Lcars::Gap, 0.f)); S->SetVerticalAlignment(VAlign_Fill); }
			}
			Put(AsideFoot, Sized(Row, 0.f, 62.f), 0.f, Lcars::Gap);
		}
		if (Else.Num() > 0) { PutPara(TEXT("And going as well: ") + FString::Join(Else, TEXT(", ")) + TEXT("."), Lcars::Dim, AsideFoot, 12.5f); }
		if (MightAll.Num() > 6) { Put(AsideFoot, MakePill(TEXT("Others"), FString::Printf(TEXT("%d of %d"), MightPage + 1, FMath::DivideAndRoundUp(MightAll.Num(), 6)), Lcars::Lilac, [this]() { FString Reply; ShowOthers(Reply); }, Lcars::AllRound(19.f), 38.f), 2.f, 6.f); }
		if (M.Party.Num() > 0) { PutPara(TEXT("As the captain has named them. With nobody named, the department sends its own."), Lcars::Dim, AsideFoot, 12.5f); }
	}
	Put(AsideFoot, MakePill(O.bSure ? TEXT("So order") : TEXT("Carry it out"), O.Hours > 0.f ? (M.Kind == EMissionKind::Assize ? FString(TEXT("a sitting")) : HoursText(O.Hours)) : FString(TEXT("Enter")), Lcars::Orange, [this]() { CarryOut(); }, Lcars::AllRound(31.f)), 6.f, 0.f);
}

void UMissionPanel::FillCourtAside(const FMission& M)
{
	using namespace Lcars;
	const UMissionSubsystem* Sub = Missions();
	const FMissionStage* St = M.Current(); if (!St) { return; }
	const FAssizeState S = SlonkAssize::Taken(M.Gauges);
	const int32 Left = FMath::FloorToInt(Sub->PassHoursLeft(M) + 0.01), DeedCount = S.Deeds.Num();
	// The stones, as their lamps were left by the last deed heard.
	{
		UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		for (int32 i = 0; i < SlonkAssize::SeatCount; ++i)
		{
			const int32 Lamp = S.Lit < 0 ? -1 : (S.Lit >> i) & 1;
			UOverlay* Stone = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass());
			if (UOverlaySlot* Sl = Stone->AddChildToOverlay(Sized(MakeBlock(WidgetTree, Hex(0x3E352F), FVector4(18.f, 16.f, 4.f, 5.f)), 42.f, 122.f))) { Sl->SetHorizontalAlignment(HAlign_Center); Sl->SetVerticalAlignment(VAlign_Bottom); }
			auto Disc = [&](float D, const FLinearColor& C, float Top) { if (UOverlaySlot* Sl = Stone->AddChildToOverlay(Sized(MakeBlock(WidgetTree, C, AllRound(D * 0.5f)), D, D))) { Sl->SetHorizontalAlignment(HAlign_Center); Sl->SetVerticalAlignment(VAlign_Top); Sl->SetPadding(FMargin(0.f, Top, 0.f, 0.f)); } };
			if (Lamp == 1) { Disc(44.f, Hex(0xCDDEFF, 0.10f), 6.f); Disc(32.f, Hex(0xCDDEFF, 0.25f), 12.f); }
			Disc(18.f, Lamp == 1 ? FLinearColor::White : Lamp == 0 ? Hex(0x14110F) : Hex(0xE08A3C), 19.f);
			if (UHorizontalBoxSlot* Sl = Row->AddChildToHorizontalBox(Sized(Stone, 82.f, 130.f))) { Sl->SetVerticalAlignment(VAlign_Bottom); }
		}
		USizeBox* Box = Sized(Row, 0.f, 130.f); if (USizeBoxSlot* Sl = Cast<USizeBoxSlot>(Row->Slot)) { Sl->SetHorizontalAlignment(HAlign_Center); }
		Put(AsideTop, Box);
		Put(AsideTop, Sized(MakeBlock(WidgetTree, Rule, Lcars::NoRadii), 0.f, 2.f), 0.f, 12.f);
	}
	{
		UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		if (UHorizontalBoxSlot* Sl = Row->AddChildToHorizontalBox(MakeText(WidgetTree, TEXT("Sittings left"), 14.f, Dim, false, true))) { Sl->SetSize(FSlateChildSize(ESlateSizeRule::Fill)); Sl->SetVerticalAlignment(VAlign_Center); }
		if (UHorizontalBoxSlot* Sl = Row->AddChildToHorizontalBox(Sized(Pips(WidgetTree, Left, FMath::RoundToInt(M.PassHours), Left <= 1 ? Salmon : Orange), 190.f))) { Sl->SetVerticalAlignment(VAlign_Center); }
		Put(AsideTop, Row, 0.f, 10.f);
	}
	const bool bDeed = Option >= 0 && Option < DeedCount;
	const FString Chosen = bDeed ? FString::Printf(TEXT("*%s* is chosen."), *Sub->AssizeDeedText(M, Option)) : FString(TEXT("Choose a deed to put before it."));
	Put(AsideTop, Prose(WidgetTree, SlonkProse::Marked(Chosen + (Left <= 1 ? TEXT(" It is the last sitting: whatever is put, she is judged by it.") : bDeed ? TEXT(" Put it only to be heard, or let the judgment rest on it.") : TEXT(""))), 14.5f), 0.f, 10.f);
	{
		UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		ULcarsButton* Hear = nullptr; ULcarsButton* Rest = nullptr;
		const FVector4 L(31.f, 0.f, 0.f, 31.f), Rr(0.f, 31.f, 31.f, 0.f);
		if (UHorizontalBoxSlot* Sl = Row->AddChildToHorizontalBox(MakePill(TEXT("Hear it"), TEXT("a sitting"), Sky, [this]() { PutDeed(false); }, L, 62.f, 0.f, &Hear))) { Sl->SetSize(FSlateChildSize(ESlateSizeRule::Fill)); Sl->SetPadding(FMargin(0.f, 0.f, Gap, 0.f)); }
		if (UHorizontalBoxSlot* Sl = Row->AddChildToHorizontalBox(MakePill(TEXT("Rest on it"), TEXT("judgment"), Orange, [this]() { PutDeed(true); }, Rr, 62.f, 0.f, &Rest))) { Sl->SetSize(FSlateChildSize(ESlateSizeRule::Fill)); }
		Hear->SetIsEnabled(bDeed && Left > 1); Rest->SetIsEnabled(bDeed);
		Put(AsideTop, Row, 0.f, 14.f);
	}
	Put(AsideTop, MakeText(WidgetTree, TEXT("Or another way"), 15.f, Peach, false, true), 0.f, 8.f);
	const TArray<int32> Its = Numbered(M);
	for (int32 i = DeedCount; i < St->Options.Num(); ++i)
	{
		const FMissionOption& O = St->Options[i];
		if (!M.Offers(O) || UMissionSubsystem::IsStanding(M, O)) { continue; }   // (resting on it is the button over this)
		FLinearColor Col; const FString Cost = Price(M, O, Col); const bool bCan = Sub->HasHoursFor(M, O);
		Put(Aside, MakeChoice(O.Text, bCan ? Cost : FString(TEXT("No time")), bCan ? Col : Darker(Lilac, 0.45f), Option == i, [this, i]() { ChooseOption(i); }, true, FString(), Its.IndexOfByKey(i) + 1), 0.f, 6.f);
	}
	if (Option >= DeedCount) { FillFoot(M, Option); }
}

void UMissionPanel::FillOutcome(const FMission& M)
{
	Put(AsideTop, Lcars::MakeText(WidgetTree, TEXT("What came of it"), 15.f, Lcars::Peach, false, true), 4.f, 0.f);
	if (M.Regard != FMission::NoRegard) { PutFact(TEXT("Starfleet's regard"), FString::Printf(TEXT("%+d"), M.Regard), true, M.Regard < 0 ? Lcars::Alarm : Lcars::Peach); }
	if (M.ScienceEarned > 0) { PutFact(TEXT("Science"), FString::Printf(TEXT("%d points"), M.ScienceEarned)); }
	if (const double Days = M.ClosedStardate - M.OfferedStardate; Days > 0.0) { PutFact(TEXT("From first to last"), Days >= 1.95 ? FString::Printf(TEXT("%.0f days"), Days) : Days * 24.0 < 1.5 ? FString(TEXT("An hour")) : FString::Printf(TEXT("%.0f hours"), Days * 24.0)); }
	const TArray<SlonkProse::FEntry> E = SlonkProse::Entries(M.Log);
	int32 Carried = 0, Failed = 0; for (const SlonkProse::FEntry& Each : E) { Carried += Each.Tag == TEXT("Carried") ? 1 : 0; Failed += Each.Tag == TEXT("Failed") ? 1 : 0; }
	if (Carried + Failed > 0) { PutFact(TEXT("Attempts"), FString::Printf(TEXT("%d carried, %d failed"), Carried, Failed)); }
	if (const FString Kept = UMissionSubsystem::RememberedText(M); !Kept.IsEmpty()) { PutFact(TEXT("Remembered"), Kept, false); }
}

void UMissionPanel::FillPeople(int32 Power)
{
	using namespace SlonkPowers;
	const UStandingSubsystem* St = UStandingSubsystem::Get(this); if (!St) { return; }
	const EPower P = (EPower)Power; const FName Key = KeyOf(P); const float Now = St->With(Key);
	TArray<const FShipMemory*> Known; for (const FShipMemory& S : St->GetShips()) { if (S.Power == Key) { Known.Add(&S); Names.AddUnique(S.Name); } }
	Known.Sort([](const FShipMemory& A, const FShipMemory& B) { return A.Stardate > B.Stardate; });
	PutTitle(Sentence(PowerName(P)));
	int32 Alive = 0; for (const FShipMemory* S : Known) { Alive += !S->bLost; }
	PutMeta(Sentence(RegardWord(Now)), RegardColor(Now), { Alive == 0 ? FString() : FString::Printf(TEXT("%d of their ships %s us"), Alive, Alive == 1 ? TEXT("remembers") : TEXT("remember")) });
	static const TCHAR* About[(int32)EPower::Count] = { TEXT(""),
		TEXT("Our own. A shot fired at one of theirs is a matter for Starfleet as well as for her captain."),
		TEXT("They respect a ship that stands up to them, and a captain who means what is said. In their own space they will ask what we are doing there."),
		TEXT("They would rather watch than be seen, and rather strike than be struck. What they learn about us they keep."),
		TEXT("Traders when it pays, raiders when that pays better. They go after what looks weak, and they know when they are beaten."),
		TEXT("Proud, quick to take offence and quick to come when they are called. They stand with the Federation."),
		TEXT("They fire on nobody who has not fired on them, and they will want to know why. They stand with the Federation."),
		TEXT("They will argue with anybody about anything, and they stand with the Federation, though they will argue about that too.") };
	PutLead(About[Power]);
	if (!IsOpen())
	{
		UVerticalBox* Pills = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		if (UVerticalBoxSlot* Sl = Pills->AddChildToVerticalBox(MakePill(TEXT("Open it"), TEXT("Enter"), Lcars::Sky, [this]() { SetOpen(true); }, Lcars::AllRound(31.f), 62.f, 456.f))) { Sl->SetHorizontalAlignment(HAlign_Left); }
		Put(Reading, Pills, 14.f, 0.f);
		return;
	}
	PutHeading(TEXT("The ships that remember us"));
	if (Known.Num() == 0) { PutPara(TEXT("None yet."), Lcars::Dim); }
	for (const FShipMemory* S : Known)
	{
		const FString Where = S->System.IsEmpty() ? FString() : TEXT(", ") + S->System;
		AddRow(Reading, FString::Printf(TEXT("%s, %s"), *S->Name, (EStarshipClass)S->Class == EStarshipClass::Auto ? TEXT("a station") : *SlonkWatch::KindOf((EStarshipClass)S->Class)), FString::Printf(TEXT("%s%s, stardate %.1f%s"), *Sentence(S->Last), *Where, S->Stardate, S->Times > 1 ? *FString::Printf(TEXT(". We have met %d times"), S->Times) : TEXT("")),
			S->bLost ? Lcars::Dim : S->Regard < -0.2f ? Lcars::Salmon : S->Regard > 0.2f ? Lcars::Green : Lcars::Ink, 15.f);
	}
}

void UMissionPanel::FillPeopleAside(int32 Power)
{
	using namespace SlonkPowers;
	const UStandingSubsystem* St = UStandingSubsystem::Get(this); if (!St) { return; }
	const EPower P = (EPower)Power; const FName Key = KeyOf(P); const float Now = St->With(Key), First = FirstRegard(Key);
	int32 Friends = 0, Enemies = 0, Lost = 0; for (const FShipMemory& S : St->GetShips()) { if (S.Power == Key) { Lost += S.bLost; Friends += !S.bLost && S.Regard > 0.2f; Enemies += !S.bLost && S.Regard < -0.2f; } }
	Put(AsideTop, Lcars::MakeText(WidgetTree, TEXT("How we stand with them"), 15.f, Lcars::Peach, false, true), 4.f, 0.f);
	PutFact(TEXT("Their regard for us"), FString::Printf(TEXT("%+.0f"), Now * 100.f), true, Now < -0.1f ? Lcars::Alarm : Lcars::Peach);
	PutFact(TEXT("For any Starfleet ship"), FString::Printf(TEXT("%+.0f"), First * 100.f));
	PutFact(TEXT("Ships with a kindness to remember"), FString::FromInt(Friends));
	PutFact(TEXT("Ships with a grudge"), FString::FromInt(Enemies));
	PutFact(TEXT("Ships that we destroyed"), FString::FromInt(Lost));
	AddNote(Aside, TEXT("What a people thinks goes back in time to what it was, unless we give them more to think about. A ship does not forget."), Lcars::Dim, Lcars::NoteType, 22.f);
}

void UMissionPanel::FillShipAside(const FFleetShip& S)
{
	Put(AsideTop, Lcars::MakeText(WidgetTree, TEXT("How she stands"), 15.f, Lcars::Peach, false, true), 4.f, 0.f);
	PutFact(TEXT("Her regard for us"), FString::Printf(TEXT("%+.0f"), S.Relation * 100.f), true, S.Relation < 0.f ? Lcars::Alarm : Lcars::Peach);
	PutFact(TEXT("Morale and condition"), FString::Printf(TEXT("%d%%, %d%%"), FMath::RoundToInt(S.Morale * 100.f), FMath::RoundToInt(S.Condition * 100.f)));
	PutFact(TEXT("Aboard, and lost"), FString::Printf(TEXT("%d, %d"), S.Complement, S.Lost));
	PutFact(TEXT("Missions done, and failed"), FString::Printf(TEXT("%d, %d"), S.Done, S.Failed));
	if (S.Notables.Num() == 0 || S.bLost) { return; }
	Put(Aside, Lcars::MakeText(WidgetTree, TEXT("Ask her captain for"), 15.f, Lcars::Peach, false, true), 22.f, 8.f);
	const FString Ship = S.Name; int32 k = 0;
	for (const FFleetPerson& P : S.Notables) { Put(Aside, MakeChoice(P.Person.Styled(), TEXT("Request"), Lcars::Sky, false, [this, Ship, k]() { AskFor(Ship, k); }, true, FString(), k + 1), 0.f, 6.f); ++k; }
}

void UMissionPanel::AskFor(const FString& Ship, int32 Notable)
{
	const UFleetSubsystem* Its = Fleet(); const FFleetShip* S = Its ? Its->Find(Ship) : nullptr; if (!S || S->bLost || !S->Notables.IsValidIndex(Notable)) { return; }
	Forget(); const FString Who = S->Notables[Notable].Person.FullName(), Ask = FString::Printf(TEXT("Ask the %s for *%s*? Her captain may say no, and likes being asked the less for it."), *Ship, *S->Notables[Notable].Person.Styled());
	ULcarsPopup::Show(GetUIRoot(), TEXT("Request"), Ask, { TEXT("Ask"), TEXT("Not now") }, [this, Ship, Who](int32 Choice)
	{
		if (Choice != 0) { Tell({}); return; }
		if (UFleetSubsystem* F = Fleet()) { FString Reply; const bool bOk = F->RequestPerson(Ship, Who, Reply); Say(Reply, bOk); ULcarsPopup::Show(GetUIRoot(), bOk ? TEXT("Granted") : TEXT("Refused"), Sentence(Reply), { TEXT("Very well") }); if (IsReading()) { Tell({ Sentence(Reply) }); } }
	});
	bPut = true; Tell(IsReading() ? TArray<FString>{ Ask, TEXT("Do we ask, Captain?") } : TArray<FString>());
}

// ---------------------------------------------------------------------------------------------------------------------
// What is done

void UMissionPanel::ChooseOption(int32 Index)
{
	const FMission* M = Subject_(); const FMissionStage* St = M ? M->Current() : nullptr;
	if (!St || !St->Options.IsValidIndex(Index)) { return; }
	OptionMission = M->Id; OptionStage = M->Stage;
	Option = Option == Index ? -1 : Index;   // (pressed again, it is let go)
	if (Option >= 0) { Minds(false); } else { Forget(); } Tell({});   // (and what was being read of another is not gone on with)
	// Chosen by the keys, they go on to what carries it out. (The court's deeds have two ways to be put, and stay held.)
	const bool bDeed = M->Kind == EMissionKind::Assize && Index < SlonkAssize::Taken(M->Gauges).Deeds.Num();
	if (Option >= 0 && IsHolding() && !bDeed) { HoldNamed(St->Options[Index].bSure ? TEXT("So order") : TEXT("Carry it out")); }
}

void UMissionPanel::CarryOut()
{
	const FMission* M = Subject_(); const FMissionStage* St = M ? M->Current() : nullptr;
	if (!St || !St->Options.IsValidIndex(Option)) { return; }
	if (M->Kind == EMissionKind::Assize && Option < SlonkAssize::Taken(M->Gauges).Deeds.Num()) { Say(TEXT("A deed is heard, or rested on: by the buttons that say which"), false, 6.f); return; }
	Do(Option);
}

bool UMissionPanel::Do(int32 Index)
{
	UMissionSubsystem* Sub = Missions(); const FMission* M = Subject_();
	if (!Sub || !M) { return false; }
	const FMissionStage* St = M->Current();
	const bool bOrder = St && St->Options.IsValidIndex(Index) && St->Options[Index].bSure;
	const int32 Id = M->Id, Stage = M->Stage;
	// An order given at a press, and taken back at another, is a switch thrown: the page says how things stand now, where it
	// was, and is not begun again. What came of the last thing really done stays at the head of it.
	const bool bThrown = St && St->Options.IsValidIndex(Index) && UMissionSubsystem::IsStanding(*M, St->Options[Index]);
	FMissionOutcome Out; FString Reply; Ordered.Reset(); Mind = FMind();
	const bool bOk = Sub->Act(Id, Index, Out, Reply);
	const FMission* Then = Sub->Find(Id);
	if (bOk && bThrown && Then && Then->IsOpen() && Then->Stage == Stage)
	{
		Say(Out.Text, Out.bSuccess, 8.f); Ordered = Out.Text;
		// (But a refusal does not stay: what it was refused for may be what has just been changed.)
		if (CameOf.Tag == TEXT("Not done")) { CameOf.Mission = -1; }
		// (The line it was given by reads the other way about now, and the keys stay on it.)
		if (const FMissionStage* Now = Then->Current(); IsHolding() && Now && Now->Options.IsValidIndex(Index)) { HoldNamed(Now->Options[Index].Text); }
		Option = -1;
		return true;
	}
	CameOf.Mission = Id; CameOf.bCourse = false; ++CameOf.Serial;
	if (!bOk) { CameOf.bGood = false; CameOf.Tag = TEXT("Not done"); CameOf.Text = Sentence(Reply) + TEXT("."); CameOf.Check.Reset(); Say(Reply, false); return false; }
	CameOf.bGood = Out.bSuccess; CameOf.Tag = bOrder ? TEXT("Ordered") : Out.bSuccess ? TEXT("Carried") : TEXT("Failed"); CameOf.Text = Out.Text; CameOf.Check = bOrder ? FString() : Out.CheckSummary;
	Say(Out.CheckSummary, Out.bSuccess, 12.f);
	Say(SlonkProse::Plain(Out.Text), Out.bSuccess, 14.f);   // (a notice has no way to mark a word)
	Option = -1;
	return true;
}

void UMissionPanel::PutDeed(bool bRest)
{
	UMissionSubsystem* Sub = Missions(); const FMission* M = Subject_(); const FMissionStage* St = M ? M->Current() : nullptr;
	if (!Sub || !St || M->Kind != EMissionKind::Assize) { return; }
	const FAssizeState S = SlonkAssize::Taken(M->Gauges);
	const int32 Deed = Option;
	if (Deed < 0 || Deed >= S.Deeds.Num()) { return; }
	// (At the last sitting it is judged by, whatever is said; before that, say which it is, if it is not said so already.)
	if (Sub->PassHoursLeft(*M) > 1.5 && S.bRests != bRest)
	{
		const int32 Rests = St->Options.IndexOfByPredicate([](const FMissionOption& O) { return O.Does == FName(TEXT("Rests")); });
		if (Rests == INDEX_NONE || !Do(Rests)) { return; }
	}
	Do(Deed);
}
