// Slonk - the mission board by the captain's words: an option by its number, who goes, carry it out, put it to the court, drop it; and
// what of it is read aloud, so that a mission can be played by somebody who does not read the display. What is done here is what the
// buttons do, by the same ways. Design in docs/voice-design.md and docs/missions-design.md.

#include "MissionPanel.h"
#include "Assize.h"
#include "CrewRoster.h"
#include "LcarsProse.h"
#include "Orders.h"
#include "SlonkUIRoot.h"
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

// ---------------------------------------------------------------------------------------------------------------------
// What is done

bool UMissionPanel::PickNumber(int32 Number, FString& Reply)
{
	const FMission* M = Subject_(); if (!M) { Reply = TEXT("There's no mission open, Captain."); return false; }
	if (M->State == EMissionState::Offered) { Reply = TEXT("It's only an offer yet, Captain. Do we accept it?"); return false; }
	const TArray<int32> Its = Numbered(*M); if (Number < 0) { Number = Its.Num(); }   // (the last of them)
	if (!Its.IsValidIndex(Number - 1)) { Reply = Its.Num() == 0 ? FString(TEXT("There's nothing to be chosen in this one, Captain.")) : Its.Num() == 1 ? FString(TEXT("There's only the one option, Captain.")) : FString::Printf(TEXT("There are only %d options, Captain."), Its.Num()); return false; }
	if (Show != Board || !IsOpen()) { Open(M->Id); M = Subject_(); if (!M) { return false; } }
	const FMissionStage& St = *M->Current(); const int32 i = Its[Number - 1]; LetGo();
	if (!UMissionSubsystem::IsStanding(*M, St.Options[i])) { if (Option != i) { ChooseOption(i); } Then(EAloud::Takes); return true; }   // (said again, it stays chosen)
	// An order that stands is given and taken back by being named.
	if (St.bAtTarget && !Missions()->IsAtTarget(*M)) { Reply = FString::Printf(TEXT("We're not in range of %s yet, Captain."), *Missions()->TargetNameOf(*M)); return false; }
	const bool bOk = Do(i); Then(EAloud::CameOf); return bOk;
}

bool UMissionPanel::CarryOutChosen(FString& Reply)
{
	const FMission* M = Subject_(); const FMissionStage* St = M && M->State == EMissionState::Active ? M->Current() : nullptr;
	if (!St || !IsOpen()) { Reply = TEXT("There's nothing open to be carried out, Captain."); return false; }
	if (!St->Options.IsValidIndex(Option)) { Reply = TEXT("Which one, Captain?"); return false; }
	if (Option < Deeds(*M)) { Reply = TEXT("Is it only to be heard, or do we rest our case on it, Captain?"); return false; }
	const bool bOk = Do(Option); if (!bOk && !IsReading()) { Reply = SlonkProse::Plain(CameOf.Text); } Then(EAloud::CameOf); return bOk;
}

bool UMissionPanel::PutChosen(bool bRest, FString& Reply)
{
	const FMission* M = Subject_(); if (!M || M->Kind != EMissionKind::Assize || M->State != EMissionState::Active) { Reply = TEXT("There's no court to put it to, Captain."); return false; }
	if (Option < 0 || Option >= Deeds(*M)) { Reply = TEXT("Which deed, Captain?"); return false; }
	// (At the last sitting it is judged by whatever is put: that button is dark then.)
	if (!bRest && Missions()->PassHoursLeft(*M) <= 1.5) { Reply = TEXT("It's the last sitting, Captain. Whatever we put, she's judged by it."); return false; }
	const int32 Was = CameOf.Serial; PutDeed(bRest); Then(EAloud::CameOf); return CameOf.Serial != Was && CameOf.bGood;
}

bool UMissionPanel::AcceptThis(FString& Reply)
{
	const UMissionSubsystem* Sub = Missions(); if (!Sub) { return false; }
	const FMission* M = Subject_(); if (M && M->State == EMissionState::Active) { Reply = TEXT("We have that one in hand already, Captain."); return false; }
	if (!M || M->State != EMissionState::Offered)
	{
		TArray<const FMission*> Waits; for (const FMission* Each : Sub->Open()) { if (Each->State == EMissionState::Offered) { Waits.Add(Each); } }
		if (Waits.Num() != 1) { Reply = Waits.Num() == 0 ? FString(TEXT("Nothing is on offer, Captain.")) : FString::Printf(TEXT("There are %d on offer. Which one, Captain?"), Waits.Num()); return false; }
		M = Waits[0];
	}
	const int32 Id = M->Id; const bool bOk = TakeOn(Id); Open(Id); if (!bOk) { Reply = CameOf.Text; } ToldOf = FIntPoint(-1, -1); Then(EAloud::CameOf); return bOk;
}

TArray<int32> UMissionPanel::MayGo() const
{
	const UMissionSubsystem* Sub = Missions(); const UCrewRosterSubsystem* R = Roster(); const FMission* M = Subject_(); const FMissionStage* St = M && M->State == EMissionState::Active ? M->Current() : nullptr;
	if (!Sub || !R || !St || !St->Options.IsValidIndex(Option) || !(IsChecked(St->Options[Option]) || IsOne(St->Options[Option]))) { return {}; }
	const FMissionOption& O = St->Options[Option]; TArray<int32> All = Sub->WhoMight(*M, O, 24);
	// (Nobody at the head of a department is given to the stones.)
	if (O.Does == FName(TEXT("Judge"))) { All.RemoveAll([R](int32 Id) { const FCrewMember* C = R->Find(Id); return !C || C->bHead; }); if (const int32 J = Sub->AssizeJudge(*M); J >= 0) { All.AddUnique(J); } }
	return All;
}

bool UMissionPanel::SendOne(int32 Who, bool bGoes, FString& Reply)
{
	const UMissionSubsystem* Sub = Missions(); const UCrewRosterSubsystem* R = Roster(); const FCrewMember* C = R ? R->Find(Who) : nullptr;
	if (!Sub || !C || !MayGo().Contains(Who)) { Reply = Option < 0 ? TEXT("On which of them, Captain?") : TEXT("That's not one of those who can go, Captain."); return false; }
	const FMission* M = Subject_(); const FMissionOption& O = M->Current()->Options[Option]; const bool bOne = IsOne(O);
	TArray<int32> On = Sub->WhoGoes(*M, O); if (O.Does == FName(TEXT("Judge"))) { On.Reset(); if (const int32 J = Sub->AssizeJudge(*M); J >= 0) { On.Add(J); } }
	// (One that the department would send anyway is named by being asked for, where only one goes.)
	if (On.Contains(Who) == bGoes) { Reply = Spoken(*C) + (bGoes ? TEXT(" is going already, Captain.") : TEXT(" is staying here as it is, Captain.")); return true; }
	if (!bGoes && On.Num() == 1 && !bOne) { Reply = FString::Printf(TEXT("There'd be nobody left to go but %s, Captain. Name somebody else first."), *Spoken(*C)); return false; }
	Swap(M->Id, Who, bOne, On); Then(EAloud::Who); return true;
}

bool UMissionPanel::LeaveToDepartment(FString& Reply)
{
	const FMission* M = Subject_(); UMissionSubsystem* Sub = Missions(); if (!M || !Sub || M->State != EMissionState::Active) { Reply = TEXT("There's no mission open, Captain."); return false; }
	FString Said; const bool bOk = Sub->SetParty(M->Id, {}, Said); Then(EAloud::Who); return bOk;
}

bool UMissionPanel::ShowOthers(FString& Reply)
{
	if (Option < 0) { Reply = TEXT("On which of them, Captain?"); return false; }
	const int32 Pages = FMath::DivideAndRoundUp(MightAll.Num(), 6); if (Pages < 2) { Reply = TEXT("That's everybody who could go, Captain."); return false; }
	MightPage = (MightPage + 1) % Pages; if (MightPage == 0) { MightKey.Reset(); } Then(EAloud::Who); return true;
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
	const FMission* M = Subject_(); Reply = M && M->State == EMissionState::Offered ? TEXT("Aye, Captain. It stays on offer.") : TEXT("Aye, Captain."); if (Option >= 0) { ChooseOption(Option); } ToldOf = FIntPoint(-1, -1);
}

FString UMissionPanel::ChosenText() const
{
	const FMission* M = Subject_(); const FMissionStage* St = M && M->State == EMissionState::Active ? M->Current() : nullptr; if (!St || !St->Options.IsValidIndex(Option)) { return FString(); }
	return SlonkProse::Plain(Option < Deeds(*M) ? Missions()->AssizeDeedText(*M, Option) : St->Options[Option].Text);
}

uint32 UMissionPanel::WhenIs() const
{
	using namespace SlonkOrders; uint32 N = When::Board; const FMission* M = Show < FleetList ? Subject_() : nullptr; if (!M || !IsOpen()) { return N; }
	const bool bCourt = M->Kind == EMissionKind::Assize && M->State == EMissionState::Active, bMade = !ChosenText().IsEmpty();
	if (Show == Board && Numbered(*M).Num() > 0) { N |= When::Lines; } if (bMade) { N |= When::Chosen; } if (bCourt) { N |= When::Court; }
	// (Of a deed it is asked which of two, and not yes or no.)
	if (IsReading() && (M->State == EMissionState::Offered || (bMade && Option >= Deeds(*M)))) { N |= When::Put; } return N;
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
	TArray<FString> Is;
	if (M.Kind == EMissionKind::Assize && O.Does == FName(TEXT("Judge"))) { Is.Add(TEXT("for good")); }
	if (M.Kind == EMissionKind::Assize && O.Does == FName(TEXT("Unheard"))) { Is.Add(TEXT("the core cold for two days")); }
	if (UMissionSubsystem::IsGuess(M, O)) { Is.Add(TEXT("a guess")); }
	else if (IsChecked(O)) { const float Odds = Sub->Odds(M, O); Is.Add(Odds >= 0.95f ? TEXT("near certain") : Odds >= 0.7f ? TEXT("likely to work") : Odds >= 0.4f ? TEXT("even odds") : Odds >= 0.1f ? TEXT("long odds") : TEXT("next to no chance")); }
	if (O.Hours > 0.f) { Is.Add(M.Kind == EMissionKind::Assize ? FString(TEXT("a sitting")) : Hours_(O.Hours)); }
	if (O.Risk > 0.f || O.WrongBlow > 0.f) { Is.Add(TEXT("with a risk in it")); }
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
	const TArray<int32> Its = Numbered(M);
	if (Its.Num() == 0) { Out.Add(TEXT("There's nothing more to be done here. The rest is to go and see.")); return; }
	for (int32 n = 0; n < Its.Num(); ++n)
	{
		const FMissionOption& O = St->Options[Its[n]];
		Out.Add(FString::Printf(TEXT("Option %s. %s %s"), *Number_(n + 1), *Stopped(Its[n] < Deeds(M) ? DeedAloud(M, Its[n]) : O.Text), *PriceAloud(M, O)).TrimEnd());
	}
	// (Where she is, if it is at one star or another and nobody knows which.)
	if (const TArray<UMissionSubsystem::FCourse> At = Sub->CoursesFor(M); At.Num() > 0) { TArray<FString> Stars; for (const UMissionSubsystem::FCourse& Each : At) { Stars.Add(Each.To); } Out.Add(FString::Printf(TEXT("We could make for %s."), *Listed(Stars))); }
}

TArray<FString> UMissionPanel::Aloud(EAloud What) const
{
	const UMissionSubsystem* Sub = Missions(); const UCrewRosterSubsystem* R = Roster(); const FMission* M = Subject_(); TArray<FString> Out;
	// (The fleet and the peoples are read as they stand on the page.)
	if (!Sub || Show >= FleetList) { return Super::Aloud(What); }
	if (Show == Inbox)
	{
		if (!Sub->GetInbox().IsValidIndex(SelectedMessage)) { return { Sub->GetInbox().Num() == 0 ? TEXT("There are no messages, Captain.") : TEXT("Which message, Captain?") }; }
		const FStarfleetMessage& Msg = Sub->GetInbox()[SelectedMessage]; Out = { FString::Printf(TEXT("From %s. %s"), *Msg.From, *Stopped(Msg.Subject)), Msg.Text };
		if (M) { Out.Add(M->State == EMissionState::Offered ? FString(TEXT("The mission is on offer. Do we accept it, Captain?")) : FString::Printf(TEXT("The mission is %s."), *UMissionSubsystem::StateName(M->State).ToLower())); }
		return Out;
	}
	if (!M) { return { Rows.Num() == 0 ? TEXT("The board is empty, Captain.") : TEXT("Which mission, Captain?") }; }
	const FMissionStage* St = M->State == EMissionState::Active ? M->Current() : nullptr; const FMissionOption* O = St && St->Options.IsValidIndex(Option) ? &St->Options[Option] : nullptr;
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
		TArray<int32> On = Sub->WhoGoes(*M, *O); if (O->Does == FName(TEXT("Judge"))) { On.Reset(); if (const int32 J = Sub->AssizeJudge(*M); J >= 0) { On.Add(J); } }
		TArray<FString> Is; for (int32 Id : On) { if (const FCrewMember* C = R ? R->Find(Id) : nullptr) { Is.Add(Spoken(*C)); } }
		return Is.Num() == 0 ? FString(TEXT("Nobody is named to go.")) : Listed(Is) + (Is.Num() == 1 ? TEXT(" would go.") : TEXT(" would go."));
	};
	switch (What)
	{
	case EAloud::Takes:
		if (!O) { break; }
		Out.Add(Stopped(Option < Deeds(*M) ? Sub->AssizeDeedText(*M, Option) : O->Text) + TEXT(" ") + PriceAloud(*M, *O));
		if (Option < Deeds(*M)) { Out.Add(TEXT("Shall the court only hear it, or do we rest our case on it?")); break; }
		Out.Add(TakesText(*M, *O)); if (IsChecked(*O) || IsOne(*O)) { Out.Add(Goes()); } Out.Add(TEXT("Carry it out, Captain?")); break;
	case EAloud::Who:
	{
		if (!O) { Out.Add(TEXT("On which of them, Captain?")); break; }
		FString T = Goes(); if (IsChecked(*O)) { T += TEXT(" ") + PriceAloud(*M, *O); } Out.Add(T);
		// (Six at a time, as they stand on the cards.)
		TArray<FString> Else; const TArray<int32> All = MayGo(), On = Sub->WhoGoes(*M, *O); for (int32 k = MightPage * 6; k < FMath::Min(All.Num(), MightPage * 6 + 6); ++k) { const FCrewMember* C = On.Contains(All[k]) || !R ? nullptr : R->Find(All[k]); if (C) { Else.Add(FString::Printf(TEXT("%s, %.0f"), *Spoken(*C), C->Skill(O->Skill))); } }
		if (Else.Num() > 0) { Out.Add(FString::Printf(TEXT("By their %s there are also: %s."), *UCrewRosterSubsystem::SkillName(O->Skill).ToLower(), *FString::Join(Else, TEXT("; ")))); }
		break;
	}
	case EAloud::Choices: TellChoices(*M, Out); if (!St) { Out.Add(M->State == EMissionState::Offered ? TEXT("It's only an offer yet. Do we accept it, Captain?") : TEXT("That one is closed, Captain.")); } break;
	case EAloud::CameOf:
		if (CameOf.Mission == M->Id && !CameOf.Text.IsEmpty()) { Out.Add(Stopped(CameOf.Text)); }
		if (!M->IsOpen()) { Out.Add(FString::Printf(TEXT("That is the end of it: %s.%s"), *UMissionSubsystem::StateName(M->State).ToLower(), M->Regard == FMission::NoRegard || M->Regard == 0 ? TEXT("") : *FString::Printf(TEXT(" Starfleet's regard for us is %s by %d."), M->Regard > 0 ? TEXT("up") : TEXT("down"), FMath::Abs(M->Regard)))); break; }
		// What there is to do now: all of it where that is new, and how much of it there is where it is not.
		if (St && ToldOf != FIntPoint(M->Id, M->Stage)) { Situation(); TellChoices(*M, Out); }
		else if (St) { Out.Add(Stopped(DueText(*M))); const int32 N = Numbered(*M).Num(); Out.Add(N == 1 ? FString(TEXT("There's one thing more to be done. Ask for the options to hear it.")) : FString::Printf(TEXT("There are %s things to be done. Ask for the options to hear them."), *Number_(N))); }
		break;
	default:
		Out.Add(FString::Printf(TEXT("%s %s"), *Stopped(M->Title), *Stopped(M->IsOpen() ? DueText(*M) : UMissionSubsystem::StateName(M->State)))); Out.Add(M->Brief);
		if (M->State == EMissionState::Offered) { Out.Add(TEXT("Do we accept it, Captain?")); break; }
		if (!St) { const TArray<SlonkProse::FEntry> E = SlonkProse::Entries(M->Log); if (E.Num() > 0 && !E.Last().Body.IsEmpty() && E.Last().Body != M->Brief) { Out.Add(Stopped(E.Last().Body)); } break; }
		Situation(); TellChoices(*M, Out); Out.Add(TEXT("What are your orders, Captain?")); break;
	}
	return Out;
}
