// Slonk - the everyday missions: what is come across on the way, and Starfleet's ordinary orders. Each kind is told in
// several ways, which differ in how things stand, in what each way out of them costs, and in what comes of it days later.
// The texts and the figures are here; Missions.cpp deals them out, plays them and keeps them. Design in docs/missions-design.md.

#pragma once

#include "CoreMinimal.h"
#include "Missions.h"

namespace SlonkEveryday
{
	/** How many ways a kind is told in: none, where it is not one of these. */
	int32 Tellings(EMissionKind Kind);

	/** What the place is like, for what cannot be told of everywhere. */
	struct FPlace
	{
		bool bStation = false, bAir = true;
		/** At home, by Earth; at a starbase, which wants for little; and near a star, for a thing that is met with. */
		bool bHome = false, bBase = false, bStar = true;
	};
	bool Fits(EMissionKind Kind, int32 Telling, const FPlace& At);
	/** Whether there is any way to tell one there. */
	bool FitsAny(EMissionKind Kind, const FPlace& At);
	/** How long a thing that is met with waits for anybody to do something about it: a day, unless it says itself that it cannot. */
	float HoursFor(EMissionKind Kind, int32 Telling);
	/** Whose ships or people it could be about, told that way; none where it is about nobody in particular. */
	TConstArrayView<const TCHAR*> Whom(EMissionKind Kind, int32 Telling);

	/** The one to tell now: of those that fit, one that has been told the fewest times so far, and not the last one again. */
	int32 Choose(EMissionKind Kind, const TArray<FMission>& Told, const FPlace& At, FRandomStream& R);

	/** The mission as it is told that way: its title, its brief, its situations and what it is worth. Where it is, who it is about
	 *  and what ship it is of are in it already. */
	void Tell(FMission& M, int32 Telling, const FPlace& At);

	/** What is heard of it days later, by the way it was got out of; null where that is the end of it. */
	struct FLater
	{
		EMissionKind Kind; int32 Telling; const TCHAR* Exit;
		float Days; const TCHAR* From; const TCHAR* Text;
		/** What it does to Starfleet's regard, to that of the people it was about, and to the crew (an experience, or none). */
		int32 Regard; float Theirs; const TCHAR* Felt;
		/** It comes of it whether that way went well or badly; else only when it went well. */
		bool bEither = false;
		/** What the crew feel about it is not about those people. */
		bool bApart = false;
	};
	/** What a mission has on it when the last thing done in it went badly. */
	extern const TCHAR* const WentIll;
	/** What the log says of something that was met with, and that nothing was done about in time. */
	extern const TCHAR* const LeftAlone;
	const FLater* Later(const FMission& M);
	TConstArrayView<FLater> AllLater();
	/** With the names in it. */
	FString Named(const TCHAR* Text, const FMission& M);

	/** The share of what a mission is worth that is left of it after this option, carried or not. */
	float Share(const FMissionOption& O, bool bSuccess);

	/** Names for ships that are nobody's but their own: freighters and the like, and the Orion houses'. */
	TConstArrayView<const TCHAR*> Civilians();
	TConstArrayView<const TCHAR*> Orions();
}
