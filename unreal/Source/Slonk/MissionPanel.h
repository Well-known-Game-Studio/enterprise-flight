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
	void FillPeopleAside(int32 Power);
	/** Under the choices: what the chosen one takes, who goes, and the button that carries it out. */
	void FillFoot(const FMission& M, int32 Index);
	/** Act on an option of the open mission and show what came of it. */
	bool Do(int32 Index);
	/** Put a deed before the court: to be heard, or for the judgment. */
	void PutDeed(bool bRest);
	void SetCourse();
	/** The same for a place by its name: a ship, a station, a star, or a world of one. */
	void SetCourseTo(const FString& Dest, const FMission* About, bool bWorld);
	/** The starbase nearest the ship, or empty. */
	FString NearestStarbase() const;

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
	TArray<int32> Might; FString MightKey;
	/** Who can go and how likely they are to carry it changes with the crew, whom the hours go by for while the page is
	 *  open: what the column says of them, worked out again when the crew has changed. */
	mutable FString CrewSays; mutable FString CrewSaysOf;
	FString WhatOfTheCrew() const;
};
