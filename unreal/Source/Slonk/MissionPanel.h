// Slonk - the missions panel: the board (offers and what is under way), the inbox from Starfleet, the log of what was
// done, the fleet and the other peoples, each a list that draws in when one of its items is opened; the open mission's page, with the
// captain's choices in the column beside it, who would go and how likely they are to carry it; and the court's own page.

#pragma once

#include "CoreMinimal.h"
#include "LcarsBrowser.h"
#include "Missions.h"
#include "Fleet.h"
#include "MissionPanel.generated.h"

class UCrewRosterSubsystem;

/** - : missions. */
UCLASS()
class SLONK_API UMissionPanel : public ULcarsBrowser
{
	GENERATED_BODY()

public:
	/** The pages, in the order of their tabs. */
	enum EShow : int32 { Board = 0, Inbox, Log, FleetList, Others };
	void Select(int32 Id) { SelectedId = Id; bAskedFor = true; }
	void ShowPage(int32 Page);
	int32 GetPage() const { return Show; }
	int32 GetSelected() const { return SelectedId; }
	int32 GetOption() const { return Option; }
	/** Choose one of the open mission's options, by its place in the stage: who would go and what it takes are shown. */
	void ChooseOption(int32 Index);
	/** Carry out what is chosen. */
	void CarryOut();

	// ---- By the captain's words (MissionVoice.cpp). Each has something to say when it is not done (Reply), and is then false.
	/** The board, if it is what is up on this ship's display; and the same put up, if it is not. */
	static UMissionPanel* Up(const AStarshipPawn& Us) { return Cast<UMissionPanel>(ULcarsBrowser::Up(Us)); }
	static UMissionPanel* Bring(const AStarshipPawn& Us);
	/** A mission's options in the order of their numbers, as they stand on its page and as the keys have them. */
	static TArray<int32> Numbered(const FMission& M);
	/** What stands after them with the next numbers: the places that a course can be laid in for, where nobody knows which of them it is. */
	TArray<UMissionSubsystem::FCourse> Ways(const FMission& M) const;
	/** The mission that is open, or is spoken of in the message that is. */
	const FMission* GetMission() const { return Subject_(); }
	/** The option that is chosen of the mission and the stage that is open now, by its place in the stage; or -1. */
	int32 Chosen() const;
	/** Something else was ordered: what was asked of the captain here waits for no answer any more. */
	void Forget() { Mind = FMind(); }
	/** The captain had heard enough before it was asked: what is chosen is still to be carried out, but a yes is for nothing now. */
	void Unask() { Mind.bAsked = false; }
	/** It is asked of the captain (What) whether to accept this one: it is opened, and a yes is for that. What is said: that, or that something else is
	 *  being asked already. */
	FString AskToAccept(int32 Id, const TCHAR* What);
	/** Open this one, wherever it is by now: on the board, or in the log. */
	void Open(int32 Id);
	bool PickNumber(int32 Number, FString& Reply);
	/** (Of: the number that was said in the same breath, -1 for the last; 0 when none was. If that is not what is chosen nothing is done.) */
	bool CarryOutChosen(int32 Of, FString& Reply);
	/** The deed that is chosen, before the court: heard only, or the judgment to rest on it. */
	bool PutChosen(bool bRest, int32 Of, FString& Reply);
	/** Whose people it is about, as they are spoken of ("the Klingons"); nothing where it is about nobody, or nobody knows. */
	static FString Concerns(const FMission& M);
	/** What an option wants, and what it comes to, in sentences. */
	static FString TakesText(const FMission& M, const FMissionOption& O);
	/** The whole board, with the first of what is on offer lit, to be told by their numbers or gone through. */
	void PutUpAll();
	/** Accept the one that is open, or the only one there is on offer. (Seen: the board was up when it was ordered, so "it" is the one that is
	 *  open there, if one is.) */
	bool AcceptThis(FString& Reply, bool bSeen = true);
	/** Ask whether to drop it, and say what that costs. */
	bool AskToDrop(FString& Reply);
	/** Who may be sent on what is chosen; one of them sent, or left here; nobody named; and the next six of them shown. */
	TArray<int32> MayGo() const;
	/** And who would go on it as it stands. */
	TArray<int32> Going() const;
	bool SendOne(int32 Who, bool bGoes, FString& Reply);
	bool LeaveToDepartment(FString& Reply);
	/** The newest message, or the newest that has not been read. */
	bool OpenNewest(FString& Reply);
	/** Said no to what one of the crew asked of it: what is chosen is let go. */
	void NotThat(FString& Reply);
	/** What is chosen, in its own words; or what has this number. */
	FString ChosenText(int32 Of = 0) const;
	static const TCHAR* PageName(int32 Page);
	/** What can be ordered of it as it is now (SlonkOrders::When). */
	uint32 WhenIs() const;
	/** (Asked aloud, the first of them are read before the next.) */
	bool ShowOthers(FString& Reply, bool bAloud = false);
	/** A course for where a mission is to be done: what is to be said about it, and whether there is one. */
	static bool LayCourse(AStarshipPawn& Us, const UMissionSubsystem& All, const FMission& M, FString& Said);
	/** In a sentence or two, for the captain who asks what the orders are. */
	static FString InShort(const UMissionSubsystem& All);
	/** Somebody as they are spoken of: "Lieutenant Rao". */
	static FString Spoken(const FCrewMember& C);

	virtual FVector2D PanelSize() const override { return FVector2D(1805.0, 994.0); }

protected:
	virtual void BuildContent() override;
	virtual void Refresh() override;
	virtual void NativeOnActivated() override;
	virtual bool OnKey(const FKey& Key, bool bShift) override;
	virtual FString PanelTitle() const override { return TEXT("Missions"); }
	virtual FString HintText() const override;

	virtual void GatherRows() override;
	virtual int32 RowCount() const override { return Rows.Num(); }
	virtual bool OpensOnStep() const override { return Show == Board; }
	virtual FLcarsRow RowAt(int32 Index) const override;
	virtual int32 ChosenRow() const override;
	virtual void Choose(int32 Index) override;
	virtual FString ListTitle() const override;
	virtual FString EmptyText() const override;
	virtual FString ListKey() const override;
	virtual FString Subject() const override;
	virtual FString PageKey() const override;
	virtual FString AsideKey() const override;
	virtual void FillReading() override;
	virtual void FillAside() override;
	virtual float AsideWidth() const override { return 446.f; }
	virtual TArray<FString> Aloud(EAloud What) const override;
	virtual void Told(EAloud What, bool bHeard) override;
	virtual void Tend(float Dt) override;

private:
	UMissionSubsystem* Missions() const;
	UFleetSubsystem* Fleet() const;
	UCrewRosterSubsystem* Roster() const;
	/** The mission the page is about: the one chosen, or the one the chosen message is about. */
	const FMission* Subject_() const;
	static FLinearColor StateColor(EMissionState S);
	/** What is left of it, or when it is due: the figure, and the word under it. */
	void Due(const FMission& M, FString& Figure, FString& Word) const;
	/** The same in a phrase ("It sits 4 times more"). */
	FString DueText(const FMission& M) const;
	/** What an option costs, in a word or two, and the colour that goes with it. */
	FString Price(const FMission& M, const FMissionOption& O, FLinearColor& Color) const;
public:
	static const TCHAR* OddsWord(float Odds);
private:
	void GatherNames(const FMission* M);

	void FillMission(const FMission& M);
	void FillMessage(const FStarfleetMessage& Msg);
	void FillShip(const FFleetShip& S);
	/** What a people thinks of us, and what has passed between us and the ships of theirs that remember it. */
	void FillPeople(int32 Power);
	void FillCourt(const FMission& M, const FMissionStage& St);
	void FillChoices(const FMission& M);
	void FillCourtAside(const FMission& M);
	void FillOutcome(const FMission& M);
	void FillShipAside(const FFleetShip& S);
	/** Ask another ship's captain for one of theirs, by the place in the list; the captain is asked first. */
	void AskFor(const FString& Ship, int32 Notable);
	void FillPeopleAside(int32 Power);
	/** Under the choices: what the chosen one takes, who goes, and the button that carries it out. */
	void FillFoot(const FMission& M, int32 Index);
	/** Act on an option of the open mission and show what came of it. */
	bool Do(int32 Index);
	/** Put a deed before the court: to be heard, or for the judgment. */
	void PutDeed(bool bRest);
	void SetCourse();
	/** Take on an offer, and show what was said to that. */
	bool TakeOn(int32 Id);
	/** What an option takes, in sentences; and what it costs and how likely it is to be carried, as it is said. */
	FString PriceAloud(const FMission& M, const FMissionOption& O) const;
	FString DeedAloud(const FMission& M, int32 Deed) const;
	void TellChoices(const FMission& M, TArray<FString>& Out) const;
	/** One of the cards pressed: on, or off. */
	void Swap(int32 Id, int32 Who, bool bOne, const TArray<int32>& On);
	/** The same for a place by its name: a ship, a station, a star, or a world of one. */
	void SetCourseTo(const FString& Dest, const FMission* About, bool bWorld);
	/** The starbase nearest the ship, or empty. */
	static FString NearestStarbase(const AStarshipPawn* Ship);
	/** Where a mission is to be done, as it is on the chart; or empty. And a course for a place by its name. */
	static FString PlaceOf(const AStarshipPawn* Ship, const UMissionSubsystem& All, const FMission& M);
	static bool LayTo(AStarshipHUD* H, const UMissionSubsystem* M, const FString& Dest, const FMission* About, bool bWorld, FString& Said);

	/** What the list shows: mission ids, places in the inbox, places in ShipNames, or peoples (SlonkPowers::EPower). */
	TArray<int32> Rows;
	TArray<FString> ShipNames;
	int32 Show = Board;
	int32 SelectedId = -1, SelectedMessage = -1;
	/** Somebody asked for the one that is chosen: it is not put aside for what is new. */
	bool bAskedFor = false;
	FString SelectedShip;
	int32 SelectedPeople = -1;
	/** The option chosen, and the mission and stage it is of. */
	int32 Option = -1, OptionMission = -1, OptionStage = -1;
	/** What came of the last act, over the page until another is done or another mission looked at. */
	struct FCameOf { int32 Mission = -1; bool bGood = true, bCourse = false; FString Tag, Text, Check; int32 Serial = 0; } CameOf;
	/** Who might go for the option chosen, in the order they were first shown: the cards do not change places as they are pressed. */
	TArray<int32> MightAll; FString MightKey;
	/** A question or a notice is up on the display, or was at the last look. */
	bool bPut = false;
	/** (And for which option they were read.) */
	mutable FString MightRead;
	void Mights(const FMission& M, const FMissionOption& O, int32 Index);
	/** Which six of them, counted from the likeliest. */
	int32 MightPage = 0;
	/** What the captain has before them to say yes or no to: what was chosen last, or an offer; whether it was asked aloud; and till when that
	 *  stands. (Anybody may say "yes" in the room.) */
	struct FMind { int32 Mission = -1, Stage = -1, Option = -1; bool bAsked = false; double Till = 0.0; } Mind;
	bool OnMind() const;
	/** What is open now, and chosen of it, is what is spoken of for the next half minute. */
	void Minds(bool bAsked);
	bool IsThat(int32 Of, bool& bDone, FString& Reply) const;
	/** What came of an order that stands, which the page does not say again. */
	FString Ordered;
	/** The stage that was last read to the captain, and of which mission. */
	mutable FIntPoint ToldOf = FIntPoint(-1, -1);
	/** Who can go and how likely they are to carry it changes with the crew, whom the hours go by for while the page is
	 *  open: what the column says of them, worked out again when the crew has changed. */
	mutable FString CrewSays; mutable FString CrewSaysOf;
	FString WhatOfTheCrew() const;
};
