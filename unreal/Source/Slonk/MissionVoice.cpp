// Slonk - the mission board by the captain's words: an option by its number, who goes, carry it out, put it to the court, drop it; and
// what of it is read aloud, so that a mission can be played by somebody who does not read the display. What is done here is what the
// buttons do, by the same ways. Design in docs/voice-design.md and docs/missions-design.md.

#include "MissionPanel.h"
#include "Assize.h"
#include "CrewRoster.h"
#include "LcarsProse.h"
#include "Orders.h"
#include "SlonkUIRoot.h"
#include "Standing.h"
#include "StarshipHUD.h"
#include "StarshipPawn.h"

namespace
{
	FString Hours_(float H) { const int32 N = FMath::RoundToInt(H); return N == 1 ? FString(TEXT("an hour")) : FString::Printf(TEXT("%d hours"), N); }
	FString Number_(int32 N) { static const TCHAR* const Is[] = { TEXT("zero"), TEXT("one"), TEXT("two"), TEXT("three"), TEXT("four"), TEXT("five"), TEXT("six"), TEXT("seven"), TEXT("eight"), TEXT("nine"), TEXT("ten"), TEXT("eleven"), TEXT("twelve") }; return N >= 0 && N < UE_ARRAY_COUNT(Is) ? FString(Is[N]) : FString::FromInt(N); }
	/** With a stop at its end, whatever it had there. */
	FString Stopped(FString T) { T.TrimStartAndEndInline(); if (!T.IsEmpty() && T[0] != FChar::ToUpper(T[0])) { T[0] = FChar::ToUpper(T[0]); } return T.IsEmpty() || T.EndsWith(TEXT(".")) || T.EndsWith(TEXT("!")) || T.EndsWith(TEXT("?")) ? T : T + TEXT("."); }
	/** "Rao, Hale and Novak". */
	FString Listed(const TArray<FString>& All) { FString Out; for (int32 i = 0; i < All.Num(); ++i) { Out += (i == 0 ? TEXT("") : i == All.Num() - 1 ? TEXT(" and ") : TEXT(", ")) + All[i]; } return Out; }
	bool IsChecked(const FMissionOption& O) { return !O.bSure && !O.bNeedsSurvey && !O.bNeedsWorks; }
	bool IsOne(const FMissionOption& O) { return O.Does == FName(TEXT("Judge")) || O.Does == FName(TEXT("Officer")); }
	/** Whether it could be done as we are: where we are, and in what time there is. */
	bool IsToBeDone(const UMissionSubsystem& Sub, const FMission& M, const FMissionOption& O) { const FMissionStage* St = M.Current(); return St && (!St->bAtTarget || Sub.IsAtTarget(M)) && Sub.HasHoursFor(M, O); }
	int32 Deeds(const FMission& M) { return M.Kind == EMissionKind::Assize ? SlonkAssize::Taken(M.Gauges).Deeds.Num() : 0; }
}

FString UMissionPanel::Spoken(const FCrewMember& C)
{
	const FString Name = C.LastName.IsEmpty() ? C.FirstName : C.LastName;
	if (C.Department == ECrewDepartment::Medical && C.Rank >= ECrewRank::Lieutenant) { return TEXT("Doctor ") + Name; }
	return (C.Rank == ECrewRank::LieutenantJG ? FString(TEXT("Lieutenant")) : C.Rank == ECrewRank::Chief ? FString(TEXT("Chief")) : UCrewRosterSubsystem::RankName(C.Rank)) + TEXT(" ") + Name;
}

UMissionPanel* UMissionPanel::Bring(const AStarshipPawn& Us)
{
	if (UMissionPanel* P = Up(Us)) { return P; }
	USlonkUIRoot* UI = SlonkOrders::Interface(Us); if (!UI) { return nullptr; }
	UI->CloseAll(); return UI->PushMenu<UMissionPanel>();
}

TArray<int32> UMissionPanel::Numbered(const FMission& M)
{
	// (As they stand on the page: the court's order to rest on a deed is a button there, and no line.)
	TArray<int32> Out; const FMissionStage* St = M.State == EMissionState::Active ? M.Current() : nullptr; if (!St) { return Out; }
	for (int32 i = 0; i < St->Options.Num(); ++i) { if (M.Offers(St->Options[i]) && !(M.Kind == EMissionKind::Assize && UMissionSubsystem::IsStanding(M, St->Options[i]))) { Out.Add(i); } }
	return Out;
}

TArray<UMissionSubsystem::FCourse> UMissionPanel::Ways(const FMission& M) const { const UMissionSubsystem* Sub = Missions(); return Sub && M.State == EMissionState::Active ? Sub->CoursesFor(M) : TArray<UMissionSubsystem::FCourse>(); }

int32 UMissionPanel::Chosen() const
{
	// (Another mission may have been opened since, or this one have gone on, and the page not been filled again.)
	const FMission* M = IsOpen() && Show == Board ? Subject_() : nullptr; const FMissionStage* St = M && M->State == EMissionState::Active ? M->Current() : nullptr;
	return St && OptionMission == M->Id && OptionStage == M->Stage && St->Options.IsValidIndex(Option) && M->Offers(St->Options[Option]) ? Option : -1;
}

bool UMissionPanel::OnMind() const
{
	const FMission* M = IsOpen() && Show < FleetList ? Subject_() : nullptr;
	return M && Mind.Mission == M->Id && Mind.Stage == M->Stage && Mind.Option == Chosen() && (Mind.Option >= 0 || M->State == EMissionState::Offered) && FApp::GetCurrentTime() < Mind.Till;
}

void UMissionPanel::Minds(bool bAsked)
{
	const FMission* M = Subject_(); Mind = FMind(); if (M) { Mind = { M->Id, M->Stage, Chosen(), bAsked, FApp::GetCurrentTime() + 30.0 }; }
}

FString UMissionPanel::AskToAccept(int32 Id, const TCHAR* What)
{
	if (const AStarshipPawn* Us = GetShip(); Us && ULcarsPopup::Up(*Us)) { return ULcarsPopup::Waits(*Us); }
	const FMission* M = Show == Board && IsOpen() ? Subject_() : nullptr; if (!M || M->Id != Id) { Open(Id); } Minds(true); return FString(What) + TEXT(", Captain. Do we accept it?");
}

void UMissionPanel::Told(EAloud What, bool bHeard)
{
	const FMission* M = Show < FleetList ? Subject_() : nullptr; const int32 Now = Chosen(); Mind = FMind(); if (!M || What == EAloud::CameOf || What == EAloud::Ordered) { return; }
	if (const AStarshipPawn* Us = GetShip(); Us && ULcarsPopup::Up(*Us)) { return; }   // (something else is asked, and a yes is for that)
	// ("Who goes?", and then "make it so": that is of what is chosen. A plain yes is for what was asked.)
	const bool bOffer = M->State == EMissionState::Offered && What != EAloud::Who; if (Now < 0 && !bOffer) { return; }
	const bool bAsks = bOffer || (What == EAloud::Takes && Now >= Deeds(*M) && IsToBeDone(*Missions(), *M, M->Current()->Options[Now]));
	Minds(bHeard && bAsks);
}

void UMissionPanel::Tend(float Dt)
{
	Super::Tend(Dt);
	// (It is asked at the end of what is read, and waits for its answer from there.)
	if (Mind.Mission >= 0 && IsTelling()) { Mind.Till = FMath::Max(Mind.Till, FApp::GetCurrentTime() + 20.0); }
}

// ---------------------------------------------------------------------------------------------------------------------
// What is done

bool UMissionPanel::PickNumber(int32 Number, FString& Reply)
{
	// (On another ship's page it is one of hers who is asked for.)
	if (Show == FleetList)
	{
		const UFleetSubsystem* F = Fleet(); const FFleetShip* S = F && IsOpen() ? F->Find(SelectedShip) : nullptr; const int32 N = S && !S->bLost ? S->Notables.Num() : 0; if (Number < 0) { Number = N; }
		if (Number < 1 || Number > N) { Reply = N == 0 ? TEXT("There's nobody there to ask for, Captain.") : TEXT("There's nobody of that number, Captain."); return false; }
		AskFor(SelectedShip, Number - 1); return true;
	}
	const FMission* M = Subject_(); if (!M) { Reply = TEXT("There's no mission open, Captain."); return false; }
	if (M->State == EMissionState::Offered) { Reply = AskToAccept(M->Id, TEXT("It's only an offer yet")); return false; }
	const TArray<int32> Its = Numbered(*M); const TArray<UMissionSubsystem::FCourse> To = Ways(*M); if (Number < 0) { Number = Its.Num() > 0 ? Its.Num() : To.Num(); }   // (the last of them)
	if (To.IsValidIndex(Number - 1 - Its.Num()))
	{
		// (A course for one of the places it may be at: laid in as soon as it is named, as at a press.)
		const UMissionSubsystem::FCourse& Each = To[Number - 1 - Its.Num()]; if (Show != Board || !IsOpen()) { Open(M->Id); M = Subject_(); if (!M) { return false; } }
		SetCourseTo(Each.To, M, Each.bWorld); if (!IsReading()) { Reply = SlonkProse::Plain(CameOf.Text); } Then(EAloud::CameOf); return CameOf.bGood;
	}
	// (Nor does what was chosen before stay so, for whatever is said next would be of that.)
	if (!Its.IsValidIndex(Number - 1)) { Option = -1; Forget(); Reply = Its.Num() == 0 ? FString(TEXT("There's nothing to be chosen in this one, Captain.")) : Its.Num() == 1 ? FString(TEXT("There's only the one option, Captain.")) : FString::Printf(TEXT("There are only %d options, Captain."), Its.Num()); return false; }
	if (Show != Board || !IsOpen()) { Open(M->Id); M = Subject_(); if (!M) { return false; } }
	const FMissionStage& St = *M->Current(); const int32 i = Its[Number - 1]; LetGo();
	if (!UMissionSubsystem::IsStanding(*M, St.Options[i])) { if (Chosen() != i) { Option = -1; ChooseOption(i); } else { Minds(false); } Then(EAloud::Takes); return true; }   // (said again, it stays chosen)
	// An order that stands is given and taken back by being named.
	if (St.bAtTarget && !Missions()->IsAtTarget(*M)) { Reply = FString::Printf(TEXT("We're not in range of %s yet, Captain."), *Missions()->TargetNameOf(*M)); return false; }
	const bool bOk = Do(i), bSays = bOk && !Ordered.IsEmpty(); if (!IsReading()) { Reply = SlonkProse::Plain(bSays ? Ordered : CameOf.Text); } Then(bSays ? EAloud::Ordered : EAloud::CameOf); return bOk;
}

/** With a number said in the same breath: whether that is what is chosen. (An order that stands was given when it was named, and so was a course:
 *  then there is nothing more to do, and bDone.) */
bool UMissionPanel::IsThat(int32 Of, bool& bDone, FString& Reply) const
{
	bDone = false; if (Of == 0) { return true; } const FMission* M = Subject_(); const FMissionStage* St = M && M->State == EMissionState::Active ? M->Current() : nullptr; if (!St) { return false; }
	const TArray<int32> Its = Numbered(*M); const int32 k = (Of > 0 ? Of : Its.Num()) - 1; if (!Its.IsValidIndex(k)) { bDone = Ways(*M).IsValidIndex(k - Its.Num()); return false; }   // (it has been said that there is none)
	if (UMissionSubsystem::IsStanding(*M, St->Options[Its[k]])) { bDone = true; return false; }
	if (Its[k] != Chosen()) { Reply = TEXT("Which one, Captain?"); return false; } return true;
}

bool UMissionPanel::CarryOutChosen(int32 Of, FString& Reply)
{
	if (bool bDone = false; !IsThat(Of, bDone, Reply)) { return bDone; }
	const FMission* M = Subject_(); const FMissionStage* St = M && M->State == EMissionState::Active ? M->Current() : nullptr;
	if (!St || !IsOpen()) { Reply = TEXT("There's nothing open to be carried out, Captain."); return false; }
	if (Chosen() < 0) { Reply = TEXT("Which one, Captain?"); return false; }
	if (Option < Deeds(*M)) { Reply = TEXT("Is it only to be heard, or do we rest our case on it, Captain?"); return false; }
	const bool bOk = Do(Option); if (!bOk && !IsReading()) { Reply = SlonkProse::Plain(CameOf.Text); } Then(EAloud::CameOf); return bOk;
}

bool UMissionPanel::PutChosen(bool bRest, int32 Of, FString& Reply)
{
	if (bool bDone = false; !IsThat(Of, bDone, Reply)) { return bDone; }
	const FMission* M = Subject_(); if (!M || M->Kind != EMissionKind::Assize || M->State != EMissionState::Active) { Reply = TEXT("There's no court to put it to, Captain."); return false; }
	if (Chosen() < 0 || Option >= Deeds(*M)) { Reply = TEXT("Which deed, Captain?"); return false; }
	// (At the last sitting it is judged by whatever is put: that button is dark then.)
	if (!bRest && Missions()->PassHoursLeft(*M) <= 1.5) { Reply = TEXT("It's the last sitting, Captain. Whatever we put, she's judged by it."); return false; }
	const int32 Was = CameOf.Serial; PutDeed(bRest); if (!IsReading()) { Reply = SlonkProse::Plain(CameOf.Text); } Then(EAloud::CameOf); return CameOf.Serial != Was && CameOf.bGood;
}

FString UMissionPanel::Concerns(const FMission& M)
{
	if (M.Group.IsNone() || M.Group == FName(TEXT("Unknown"))) { return FString(); }
	return TEXT("the ") + M.Group.ToString() + (SlonkPowers::Called(M.Group) > SlonkPowers::EPower::Starfleet ? TEXT("s") : TEXT(""));
}

void UMissionPanel::PutUpAll()
{
	ShowPage(Board); const UMissionSubsystem* Sub = Missions(); if (!Sub) { return; }
	const int32 First = Rows.IndexOfByPredicate([Sub](int32 Id) { const FMission* M = Sub->Find(Id); return M && M->State == EMissionState::Offered; }); if (First != INDEX_NONE) { Choose(First); }
}

bool UMissionPanel::AcceptThis(FString& Reply, bool bSeen)
{
	const UMissionSubsystem* Sub = Missions(); if (!Sub) { return false; }
	if (const AStarshipPawn* Us = GetShip(); Us && ULcarsPopup::Up(*Us)) { Reply = ULcarsPopup::Waits(*Us); return false; }
	TArray<const FMission*> Waits; for (const FMission* Each : Sub->Open()) { if (Each->State == EMissionState::Offered) { Waits.Add(Each); } }
	// (With the list up it is not said of the one that happens to be lit in it.)
	const bool bThis = IsOpen() && bSeen; const FMission* M = Show < FleetList ? Subject_() : nullptr; if (M && M->State == EMissionState::Active && (bThis || Waits.Num() == 0)) { Reply = TEXT("We have that one in hand already, Captain."); return false; }
	if (!M || M->State != EMissionState::Offered || (!bThis && Waits.Num() > 1))
	{
		// (To be told by their numbers, or one after the other from the first of them.)
		if (Waits.Num() > 1 && (IsOpen() || Show != Board)) { PutUpAll(); }
		if (Waits.Num() != 1) { Reply = Waits.Num() == 0 ? FString(TEXT("Nothing is on offer, Captain.")) : FString::Printf(TEXT("There are %d on offer. Which one, Captain?"), Waits.Num()); return false; }
		M = Waits[0];
	}
	const int32 Id = M->Id; const bool bOk = TakeOn(Id); Open(Id); if (!bOk) { Reply = CameOf.Text; } ToldOf = FIntPoint(-1, -1); Then(EAloud::CameOf); return bOk;
}

TArray<int32> UMissionPanel::MayGo() const
{
	const UMissionSubsystem* Sub = Missions(); const UCrewRosterSubsystem* R = Roster(); const FMission* M = Subject_(); const int32 Now = Chosen();
	if (!Sub || !R || Now < 0 || !(IsChecked(M->Current()->Options[Now]) || IsOne(M->Current()->Options[Now]))) { return {}; }
	const FMissionOption& O = M->Current()->Options[Now]; TArray<int32> All = Sub->WhoMight(*M, O, 24);
	// (Nobody at the head of a department is given to the stones.)
	if (O.Does == FName(TEXT("Judge"))) { All.RemoveAll([R](int32 Id) { const FCrewMember* C = R->Find(Id); return !C || C->bHead; }); if (const int32 J = Sub->AssizeJudge(*M); J >= 0) { All.AddUnique(J); } }
	return All;
}

TArray<int32> UMissionPanel::Going() const
{
	const UMissionSubsystem* Sub = Missions(); const FMission* M = Subject_(); const int32 Now = Chosen(); if (!Sub || Now < 0) { return {}; }
	const FMissionOption& O = M->Current()->Options[Now]; if (O.Does != FName(TEXT("Judge"))) { return Sub->WhoGoes(*M, O); }
	const int32 J = Sub->AssizeJudge(*M); return J >= 0 ? TArray<int32>{ J } : TArray<int32>();
}

bool UMissionPanel::SendOne(int32 Who, bool bGoes, FString& Reply)
{
	UMissionSubsystem* Sub = Missions(); const UCrewRosterSubsystem* R = Roster(); const FCrewMember* C = R ? R->Find(Who) : nullptr; const TArray<int32> May = MayGo();
	if (!Sub || !C || !May.Contains(Who)) { Reply = Chosen() < 0 ? TEXT("On which of them, Captain?") : May.Num() == 0 ? TEXT("Nobody has to be sent for that, Captain.") : TEXT("That's not one of those who can go, Captain."); return false; }
	const FMission* M = Subject_(); const int32 Id = M->Id; const bool bOne = IsOne(M->Current()->Options[Option]); const TArray<int32> On = Going(); Minds(false);   // (whatever comes of it, it is this that is spoken of)
	// (One that the department would send anyway is named by being asked for, where only one goes.)
	if (On.Contains(Who) == bGoes) { Reply = Spoken(*C) + (bGoes ? TEXT(" is going already, Captain.") : TEXT(" is staying here as it is, Captain.")); return true; }
	if (!bGoes && On.Num() == 1)
	{
		// (Where it is one person's to do they are let off it if the captain named them, and then it is for whoever comes next.)
		TArray<int32> Next = M->Party; FString Said; if (bOne && Next.Remove(Who) > 0) { Sub->SetParty(Id, Next, Said); } if (!Going().Contains(Who)) { Then(EAloud::Who); return true; }
		Reply = FString::Printf(TEXT("There'd be nobody left to go but %s, Captain. Name somebody else first."), *Spoken(*C)); return false;
	}
	Swap(Id, Who, bOne, On); Then(EAloud::Who); return true;
}

bool UMissionPanel::LeaveToDepartment(FString& Reply)
{
	const FMission* M = Subject_(); UMissionSubsystem* Sub = Missions(); if (!M || !Sub || M->State != EMissionState::Active) { Reply = TEXT("There's no mission open, Captain."); return false; }
	FString Said; const bool bOk = Sub->SetParty(M->Id, {}, Said); if (Chosen() >= 0) { Minds(false); } Then(EAloud::Who); return bOk;
}

bool UMissionPanel::ShowOthers(FString& Reply, bool bAloud)
{
	const int32 Now = Chosen(); if (Now < 0) { Reply = TEXT("On which of them, Captain?"); return false; } Mights(*Subject_(), Subject_()->Current()->Options[Now], Now);
	// (Whoever asks for more of them has read the first on the cards, if there are any. To anybody else those are to be read first.)
	const FMission& M = *Subject_(); const bool bCards = !M.Current()->bAtTarget || Missions()->IsAtTarget(M);
	if (bAloud && MightAll.Num() > 0 && MightRead != MightKey && (!bCards || CanTell(GetShip()))) { MightPage = 0; return true; }
	const int32 Pages = FMath::DivideAndRoundUp(MightAll.Num(), 6); if (Pages < 2) { Reply = TEXT("That's everybody who could go, Captain."); return false; }
	MightPage = (MightPage + 1) % Pages; Then(EAloud::Who); return true;
}

const TCHAR* UMissionPanel::PageName(int32 Page) { static const TCHAR* const Is[] = { TEXT("mission list"), TEXT("messages"), TEXT("mission log"), TEXT("fleet"), TEXT("peoples") }; return Is[FMath::Clamp(Page, 0, (int32)Others)]; }

bool UMissionPanel::OpenNewest(FString& Reply)
{
	UMissionSubsystem* Sub = Missions(); const int32 N = Sub ? Sub->GetInbox().Num() : 0; if (Show != Inbox) { ShowPage(Inbox); }
	if (N == 0) { Reply = TEXT("There are no messages, Captain."); return false; }
	int32 At = N - 1; while (At > 0 && Sub->GetInbox()[At].bRead) { --At; } if (Sub->GetInbox()[At].bRead) { At = N - 1; }
	SelectedMessage = At; Sub->MarkRead(At); SetOpen(true); return true;
}

void UMissionPanel::NotThat(FString& Reply)
{
	const FMission* M = Subject_(); Reply = M && M->State == EMissionState::Offered ? TEXT("Aye, Captain. It stays on offer.") : TEXT("Aye, Captain."); if (Option >= 0) { ChooseOption(Option); } Forget(); ToldOf = FIntPoint(-1, -1);
}

FString UMissionPanel::ChosenText(int32 Of) const
{
	const FMission* M = Subject_(); const FMissionStage* St = M && M->State == EMissionState::Active ? M->Current() : nullptr; if (!St) { return FString(); }
	const TArray<int32> Its = Numbered(*M); const int32 k = (Of > 0 ? Of : Its.Num()) - 1, i = Of == 0 ? Chosen() : Its.IsValidIndex(k) ? Its[k] : -1; if (i < 0) { return FString(); }
	return SlonkProse::Plain(i < Deeds(*M) ? Missions()->AssizeDeedText(*M, i) : St->Options[i].Text);
}

uint32 UMissionPanel::WhenIs() const
{
	using namespace SlonkOrders; uint32 N = When::Board; if (const UFleetSubsystem* F = Show == FleetList && IsOpen() ? Fleet() : nullptr) { const FFleetShip* S = F->Find(SelectedShip); return S && !S->bLost && S->Notables.Num() > 0 ? N | When::Lines : N; }
	const FMission* M = Show < FleetList ? Subject_() : nullptr; if (!M || !IsOpen()) { return N; }
	const bool bCourt = M->Kind == EMissionKind::Assize && M->State == EMissionState::Active;
	if (Show == Board && Numbered(*M).Num() + Ways(*M).Num() > 0) { N |= When::Lines; } if (Chosen() >= 0) { N |= When::Chosen; } if (bCourt) { N |= When::Court; }
	if (OnMind()) { N |= When::Fresh; if (Mind.bAsked) { N |= When::Put; } } return N;
}

// ---------------------------------------------------------------------------------------------------------------------
// What is said of it

FString UMissionPanel::InShort(const UMissionSubsystem& All)
{
	const FMission* M = All.Objective(); const int32 Active = All.Active().Num(), Offers = All.Open().Num() - Active;
	auto Count = [](int32 N, const TCHAR* One, const TCHAR* Several) { return FString::Printf(TEXT("%s %s"), *Stopped(Number_(N)).LeftChop(1), N == 1 ? One : Several); };
	if (!M)
	{
		const FMission* O = Offers == 1 ? All.Open()[0] : nullptr;
		return Offers == 0 ? FString(TEXT("No mission in hand, Captain.")) : O ? FString::Printf(TEXT("No mission in hand, Captain. One is on offer: %s."), *O->Title) : FString::Printf(TEXT("No mission in hand, Captain. %s on offer."), *Count(Offers, TEXT("is"), TEXT("are")));
	}
	const FMissionStage* St = M->Current(); const double Left = M->PassHours > 0.0 ? All.PassHoursLeft(*M) : All.HoursToDo(*M);
	// (The court counts sittings. What a pass is in the others the page says.)
	FString T = Stopped(M->Title) + (M->Kind == EMissionKind::Assize ? FString::Printf(TEXT(" It sits %s more, Captain."), Left < 1.5 ? TEXT("once") : *(Number_(FMath::RoundToInt(Left)) + TEXT(" times"))) : FString::Printf(TEXT(" We have %s, Captain."), *UMissionSubsystem::SayHours(Left)));
	TArray<FString> Else;
	if (St && St->bAtTarget && All.TargetKindOf(*M) != EMissionTarget::None) { Else.Add((All.IsAtTarget(*M) ? TEXT("We're in range of ") : TEXT("It's to be done at ")) + All.TargetNameOf(*M) + TEXT(".")); }
	if (Active > 1) { Else.Add(Count(Active - 1, TEXT("more in hand."), TEXT("more in hand."))); } if (Offers > 0) { Else.Add(Count(Offers, TEXT("on offer."), TEXT("on offer."))); }
	// (As much of it as is said in one breath.)
	for (const FString& Each : Else) { if (T.Len() + Each.Len() < 165) { T += TEXT(" ") + Each; } }
	return T;
}

FString UMissionPanel::PriceAloud(const FMission& M, const FMissionOption& O) const
{
	const UMissionSubsystem* Sub = Missions(); const FMissionStage* St = M.Current(); const bool bHere = !St || !St->bAtTarget || Sub->IsAtTarget(M);
	if (bHere && !Sub->HasHoursFor(M, O)) { return TEXT("There's no longer the time for it."); }
	if (UMissionSubsystem::IsStanding(M, O)) { return UMissionSubsystem::IsGiven(M, O) ? TEXT("It stands now; say the number to take it back.") : TEXT("It's done as soon as you say the number."); }
	TArray<FString> Is; if (const FString Now = UMissionSubsystem::StandsNow(M, O); !Now.IsEmpty()) { Is.Add(Now); }
	if (M.Kind == EMissionKind::Assize && O.Does == FName(TEXT("Turn"))) { Is.Add(TEXT("a risk")); }
	if (M.Kind == EMissionKind::Assize && O.Does == FName(TEXT("Judge"))) { Is.Add(TEXT("for good")); }
	if (M.Kind == EMissionKind::Assize && O.Does == FName(TEXT("Unheard"))) { Is.Add(TEXT("the core cold for two days")); }
	if (UMissionSubsystem::IsGuess(M, O)) { Is.Add(TEXT("a guess")); }
	else if (IsChecked(O)) { const float Odds = Sub->Odds(M, O); Is.Add(Odds >= 0.95f ? TEXT("near certain") : Odds >= 0.7f ? TEXT("likely to work") : Odds >= 0.4f ? TEXT("even odds") : Odds >= 0.1f ? TEXT("long odds") : TEXT("next to no chance")); }
	if (O.Hours > 0.f) { Is.Add(M.Kind == EMissionKind::Assize ? FString(TEXT("a sitting")) : Hours_(O.Hours)); }
	if (O.Risk > 0.f || O.WrongBlow > 0.f) { Is.Add(TEXT("with a risk in it")); }
	if (UMissionSubsystem::IsWorthKnown(M, O)) { if (const int32 By = UMissionSubsystem::Comes(M, O, true); By != 0) { Is.Add((By > 0 ? TEXT("worth ") : TEXT("at a cost of ")) + Number_(FMath::Abs(By)) + TEXT(" with Starfleet")); } }
	return Is.Num() > 0 ? Stopped(FString::Join(Is, TEXT(", "))) : FString();
}

FString UMissionPanel::DeedAloud(const FMission& M, int32 Deed) const
{
	const FAssizeState S = SlonkAssize::Taken(M.Gauges); const FString Name = Missions()->AssizeDeedText(M, Deed); if (!S.Deeds.IsValidIndex(Deed)) { return Name; }
	const FAssizeDeed& D = S.Deeds[Deed]; return FString::Printf(TEXT("%s. For it: %s"), *Name, *SlonkAssize::FactsText(D.Facts)) + (D.Lamps < 0 ? FString() : TEXT(". Heard: ") + SlonkAssize::LampsText(D.Lamps));
}

void UMissionPanel::TellChoices(const FMission& M, TArray<FString>& Out) const
{
	const UMissionSubsystem* Sub = Missions(); const FMissionStage* St = M.Current(); if (!St || M.State != EMissionState::Active) { return; }
	if (St->bAtTarget && !Sub->IsAtTarget(M)) { Out.Add(FString::Printf(TEXT("We're not in range of %s yet. Order a course for the mission, and we can begin when we're there."), *Sub->TargetNameOf(M))); }
	if (UMissionSubsystem::WantsScan(M)) { Out.Add(UMissionSubsystem::IsScanned(M) ? TEXT("We've scanned her, and that helps.") : TEXT("We haven't scanned her yet. The odds would be better for it.")); }
	const TArray<int32> Its = Numbered(M); const TArray<UMissionSubsystem::FCourse> To = Ways(M);
	if (Its.Num() + To.Num() == 0) { Out.Add(TEXT("There's nothing more to be done here. The rest is to go and see.")); return; }
	for (int32 n = 0; n < Its.Num(); ++n)
	{
		const FMissionOption& O = St->Options[Its[n]];
		Out.Add(FString::Printf(TEXT("Option %s. %s %s"), *Number_(n + 1), *Stopped(Its[n] < Deeds(M) ? DeedAloud(M, Its[n]) : O.Text), *PriceAloud(M, O)).TrimEnd());
	}
	// (Where she is, if it is at one star or another and nobody knows which: with the next numbers.)
	for (int32 n = 0; n < To.Num(); ++n) { const int32 Days = FMath::Max(FMath::RoundToInt32(To[n].Days), 1); Out.Add(FString::Printf(TEXT("Option %s. Set a course for %s%s."), *Number_(Its.Num() + n + 1), *To[n].To, To[n].Days < 0.0 ? TEXT("") : Days == 1 ? TEXT(", a day at warp 7") : *FString::Printf(TEXT(", %s days at warp 7"), *Number_(Days)))); }
}

TArray<FString> UMissionPanel::Aloud(EAloud What) const
{
	const UMissionSubsystem* Sub = Missions(); const UCrewRosterSubsystem* R = Roster(); const FMission* M = Subject_(); TArray<FString> Out;
	// (Whatever is heard again while a question waits on the display ends with that question, and not with another that a yes would seem to be for.)
	const AStarshipPawn* const Us = GetShip(); const ULcarsPopup* const Put = Us ? ULcarsPopup::Up(*Us) : nullptr;
	const auto Asks = [Put, Us](const TCHAR* It) { return Put && Put->Buttons.Num() < 2 ? ULcarsPopup::Waits(*Us) : Put ? FString::Printf(TEXT("But first, Captain, what was asked: %s?"), *FString::Join(Put->Buttons, TEXT(", or ")).ToLower()) : FString(It); };
	// (The fleet and the peoples are read as they stand on the page; and then who of hers could be asked for.)
	if (!Sub || Show >= FleetList)
	{
		Out = Super::Aloud(What); const UFleetSubsystem* F = Show == FleetList ? Fleet() : nullptr; const FFleetShip* S = F ? F->Find(SelectedShip) : nullptr; if (!S || S->bLost || S->Notables.Num() == 0) { return Out; }
		FString T = TEXT("We could ask her captain for one of hers."); for (int32 k = 0; k < S->Notables.Num(); ++k) { T += FString::Printf(TEXT(" Number %s, %s."), *Number_(k + 1), *Spoken(S->Notables[k].Person)); } Out.Add(T); return Out;
	}
	if (Show == Inbox)
	{
		if (!Sub->GetInbox().IsValidIndex(SelectedMessage)) { return { Sub->GetInbox().Num() == 0 ? TEXT("There are no messages, Captain.") : TEXT("Which message, Captain?") }; }
		const FStarfleetMessage& Msg = Sub->GetInbox()[SelectedMessage]; Out = { FString::Printf(TEXT("From %s. %s"), *Msg.From, *Stopped(Msg.Subject)), Msg.Text };
		if (M) { Out.Add(M->State == EMissionState::Offered ? TEXT("The mission is on offer. ") + Asks(TEXT("Do we accept it, Captain?")) : FString::Printf(TEXT("The mission is %s."), *UMissionSubsystem::StateName(M->State).ToLower())); }
		return Out;
	}
	if (!M) { return { Rows.Num() == 0 ? TEXT("The board is empty, Captain.") : TEXT("Which mission, Captain?") }; }
	const FMissionStage* St = M->State == EMissionState::Active ? M->Current() : nullptr; const FMissionOption* O = St && Chosen() >= 0 ? &St->Options[Option] : nullptr;
	auto Situation = [&]
	{
		if (!St) { return; } FString T = St->Text; ToldOf = FIntPoint(M->Id, M->Stage);
		// (A deed that can still be put is told with its number, and not twice.)
		for (int32 k : Numbered(*M)) { if (k < Deeds(*M)) { TArray<FString> Lines; T.ParseIntoArray(Lines, TEXT("\n")); const FString Its = TEXT("- ") + Sub->AssizeDeedText(*M, k) + TEXT(". For it"); Lines.RemoveAll([&Its](const FString& L) { return L.StartsWith(Its, ESearchCase::CaseSensitive); }); T = FString::Join(Lines, TEXT("\n")); } }
		// (Nor is there anything to be said of the mark that a point has before it.)
		T.ReplaceInline(TEXT("\n- "), TEXT("\n")); Out.Add((St->Title == M->Title ? FString() : Stopped(St->Title) + TEXT(" ")) + T);
	};
	auto Goes = [&]
	{
		if (!IsChecked(*O) && !IsOne(*O)) { return FString(TEXT("Nobody has to be sent. It's an order, and is carried as given.")); }
		TArray<FString> Is; for (int32 Id : Going()) { if (const FCrewMember* C = R ? R->Find(Id) : nullptr) { Is.Add(Spoken(*C)); } }
		return Is.Num() == 0 ? FString(TEXT("Nobody is named to go.")) : Listed(Is) + TEXT(" would go.");
	};
	switch (What)
	{
	case EAloud::Takes:
		if (!O) { break; }
		Out.Add(Stopped(Option < Deeds(*M) ? Sub->AssizeDeedText(*M, Option) : O->Text) + TEXT(" ") + PriceAloud(*M, *O));
		if (Option < Deeds(*M)) { Out.Add(TEXT("Shall the court only hear it, or do we rest our case on it?")); break; }
		Out.Add(TakesText(*M, *O)); if (IsChecked(*O) || IsOne(*O)) { Out.Add(Goes()); }
		// (What can't be done yet is not asked about.)
		Out.Add(IsToBeDone(*Sub, *M, *O) ? Asks(TEXT("Carry it out, Captain?")) : Sub->HasHoursFor(*M, *O) ? FString::Printf(TEXT("But we're not in range of %s yet."), *Sub->TargetNameOf(*M)) : FString(TEXT("But there's no longer the time for it."))); break;
	case EAloud::Ordered: if (!Ordered.IsEmpty()) { Out.Add(Stopped(SlonkProse::Plain(Ordered))); } break;
	case EAloud::Who:
	{
		if (!O) { Out.Add(TEXT("On which of them, Captain?")); break; }
		FString T = Goes(); if (IsChecked(*O)) { T += TEXT(" ") + PriceAloud(*M, *O); } Out.Add(T); if (!IsChecked(*O) && !IsOne(*O)) { break; } MightRead = MightKey;
		// (Six at a time, as they stand on the cards.)
		TArray<FString> Else; const TArray<int32> On = Going(); for (int32 k = MightPage * 6; k < FMath::Min(MightAll.Num(), MightPage * 6 + 6); ++k) { const FCrewMember* C = On.Contains(MightAll[k]) || !R ? nullptr : R->Find(MightAll[k]); if (C) { Else.Add(FString::Printf(TEXT("%s, %.0f"), *Spoken(*C), C->Skill(O->Skill))); } }
		if (Else.Num() > 0) { Out.Add(FString::Printf(TEXT("By their %s there are also: %s."), *UCrewRosterSubsystem::SkillName(O->Skill).ToLower(), *FString::Join(Else, TEXT("; ")))); }
		break;
	}
	case EAloud::Choices: TellChoices(*M, Out); if (!St) { Out.Add(M->State == EMissionState::Offered ? TEXT("It's only an offer yet. ") + Asks(TEXT("Do we accept it, Captain?")) : FString(TEXT("That one is closed, Captain."))); } break;
	case EAloud::CameOf:
		if (CameOf.Mission == M->Id && !CameOf.Text.IsEmpty()) { Out.Add(Stopped(CameOf.Text)); } if (CameOf.Mission == M->Id && CameOf.bCourse) { break; }
		if (!M->IsOpen()) { Out.Add(FString::Printf(TEXT("That is the end of it: %s.%s"), *UMissionSubsystem::StateName(M->State).ToLower(), M->Regard == FMission::NoRegard || M->Regard == 0 ? TEXT("") : *FString::Printf(TEXT(" Starfleet's regard for us is %s by %d."), M->Regard > 0 ? TEXT("up") : TEXT("down"), FMath::Abs(M->Regard)))); break; }
		// What there is to do now: all of it where that is new, and how much of it there is where it is not.
		if (St && ToldOf != FIntPoint(M->Id, M->Stage)) { Situation(); TellChoices(*M, Out); }
		else if (St) { Out.Add(Stopped(DueText(*M))); const int32 N = Numbered(*M).Num() + Ways(*M).Num(); Out.Add(N == 0 ? FString(TEXT("There's nothing more to be done here. The rest is to go and see.")) : N == 1 ? FString(TEXT("There's one thing more to be done. Ask for the options to hear it.")) : FString::Printf(TEXT("There are %s things to be done. Ask for the options to hear them."), *Number_(N))); }
		break;
	default:
		Out.Add(FString::Printf(TEXT("%s %s"), *Stopped(M->Title), *Stopped(M->IsOpen() ? DueText(*M) : UMissionSubsystem::StateName(M->State)))); Out.Add(M->Brief);
		if (const FString Whom = Concerns(*M); !Whom.IsEmpty() && M->IsOpen()) { Out.Add(FString::Printf(TEXT("It concerns %s. The crew's feelings about them weigh on it, and what happens will move them."), *Whom)); }
		if (M->State == EMissionState::Offered) { if (M->Standing != 0) { Out.Add(FString::Printf(TEXT("Starfleet's regard for it would be %s."), *Number_(M->Standing))); } Out.Add(Asks(TEXT("Do we accept it, Captain?"))); break; }
		if (!St) { const TArray<SlonkProse::FEntry> E = SlonkProse::Entries(M->Log); if (E.Num() > 0 && !E.Last().Body.IsEmpty() && E.Last().Body != M->Brief) { Out.Add(Stopped(E.Last().Body)); } break; }
		Situation(); TellChoices(*M, Out); Out.Add(Asks(TEXT("What are your orders, Captain?"))); break;
	}
	return Out;
}
