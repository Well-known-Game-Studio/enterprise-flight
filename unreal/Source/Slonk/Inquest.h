// Slonk - an inquest on a people who are gone, their cities burned to glass (SlonkCivs::Perish). The rules of the mission of that
// kind (Missions.h, EMissionKind::Inquest): what burned them, what each thing that can be looked into would show of it, what those
// leave it could have been, and what comes of what is said and of what is done with the place. Design in docs/missions-design.md.

#pragma once

#include "CoreMinimal.h"

/** What burned them. */
enum class EBurnedBy : uint8 { War = 0, Strangers, Fever, Works, Taken, Count };

/** What was done with the place once it had been said: sealed for Starfleet's people; kept quiet, and everybody kept off it; its
 *  best things taken; left to the salvager; or stripped by her with the ship gone from it. */
enum class EAshesFate : uint8 { Open = 0, Sealed, Quiet, Robbed, Let, Stripped, Count };

/** How things stand: what is so, what has been found out, what was said and what was done. */
struct FInquestCase
{
	/** What has been looked into (FInquestCase::Found). When: whether they burned in an hour or through a day; How: whether the fire
	 *  came down on them or up from under them; Ready: whether they had been getting ready for something; Record: the last thing
	 *  they wrote; Metal: whether anything is missing. */
	enum EFinding : int32 { When = 1, How = 2, Ready = 4, Record = 8, Metal = 16 };
	EBurnedBy Cause = EBurnedBy::War;
	/** Which of four things their last record says (SlonkInquest::Claim). */
	int32 Secret = 0;
	int32 Years = 2400;
	int32 Found = 0;
	/** What it was put down to: a cause, Unsaid while nothing has been, or Untold for "it cannot be told". */
	static constexpr int32 Unsaid = -1, Untold = -2;
	int32 Said = Unsaid;
	EAshesFate Fate = EAshesFate::Open;
	bool Has(EFinding F) const { return (Found & F) != 0; }
	bool operator==(const FInquestCase& O) const { return Cause == O.Cause && Secret == O.Secret && Years == O.Years && Found == O.Found && Said == O.Said && Fate == O.Fate; }
};

/** The rules, with nothing of the world or the ship in them. */
namespace SlonkInquest
{
	/** Hours there are before the salvager is there, from when her buoy sees the ship; and days there are to come and look. */
	constexpr double SalvagerHours = 10.0, DaysToCome = 3.0;
	/** Hours till Starfleet's people have been over a place that was sealed, and till there is word of one left to a salvager. */
	constexpr double SealedHours = 72.0, StrippedHours = 48.0;

	/** What burned the cities of the world with that seed: the same whoever asks and whenever. In eight, two wars, two from outside,
	 *  two by their own hand, one accident, and one that was taken. */
	SLONK_API EBurnedBy CauseOf(uint32 WorldSeed);

	/** The three things of which any two settle it (all but that a taken world looks like one burned from outside, to anybody who
	 *  does not read the reports with care). */
	SLONK_API bool InAnHour(EBurnedBy Cause);
	SLONK_API bool FromAbove(EBurnedBy Cause);
	SLONK_API bool GotReady(EBurnedBy Cause);
	/** What the last of their records has it was. It is what they believed, or were told: right half the time. But nobody writes
	 *  that they did it themselves who did not. */
	SLONK_API EBurnedBy Claim(const FInquestCase& C);

	/** Whether that could be what it was, by what has been found. */
	SLONK_API bool Fits(const FInquestCase& C, EBurnedBy Could);
	/** Whether what has been found leaves only one thing it could be. (Whose work a taken world is counts as open from when there is
	 *  something odd in a report, till what is missing has been counted.) */
	SLONK_API bool IsSettled(const FInquestCase& C);
	/** What was said is what it was. */
	SLONK_API bool IsRight(const FInquestCase& C);
	/** What killed them is still there to kill whoever carries it off: everything but fire from a sky that is empty now. */
	SLONK_API bool IsDangerous(EBurnedBy Cause);

	/** Starfleet's regard for what was done with the place, at once; and for what was said, when their people have been over it. */
	SLONK_API int32 RegardNow(const FInquestCase& C);
	SLONK_API int32 RegardLater(const FInquestCase& C);
	/** Whether there is anything to be heard of it later, and after how many hours. */
	SLONK_API double HoursTillWord(const FInquestCase& C);

	/** What a finding showed. */
	SLONK_API FString FindingText(const FInquestCase& C, FInquestCase::EFinding Finding);
	/** "a war among themselves"; "nobody can tell what" for Untold. */
	SLONK_API const TCHAR* SaidText(int32 Said);
	/** What it was, told by those who have been over it. */
	SLONK_API const TCHAR* TruthText(EBurnedBy Cause);
	/** What comes back days later. Salvager: whose claim it was. */
	SLONK_API FString WordText(const FInquestCase& C, const FString& Salvager);
	/** What was brought up with their things by somebody who did not know what killed them. */
	SLONK_API const TCHAR* HarmText(EBurnedBy Cause);
	SLONK_API const TCHAR* FateName(EAshesFate Fate);
	/** The case asked for with slonk.Inquest.Case (cause * 4 + secret), -1 for none. */
	SLONK_API int32 DevCase();

	/** The state kept in a mission's own numbers (FMission::Gauges), and taken out of them. */
	SLONK_API void Keep(const FInquestCase& C, TArray<int32>& Out);
	SLONK_API FInquestCase Taken(const TArray<int32>& In);
}
