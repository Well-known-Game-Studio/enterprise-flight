// Slonk - missions: generation from orders, postings and chance; the stages and their checks; the tracker, the
// inbox and the log.

#include "Missions.h"
#include "Kismet/GameplayStatics.h"
#include "EngineUtils.h"
#include "WarpDriveComponent.h"
#include "StarSystem.h"
#include "PlanetBody.h"
#include "SpaceVessel.h"
#include "SpaceTraffic.h"
#include "StarshipPawn.h"
#include "ShipSystemsComponent.h"
#include "ShuttlecraftPawn.h"
#include "PersonPawn.h"
#include "ScienceLog.h"
#include "Fleet.h"
#include "Exploration.h"
#include "Frontier.h"
#include "Impactor.h"
#include "Leviathan.h"
#include "GlassWorld.h"
#include "Assize.h"
#include "LostBoat.h"
#include "StarStorm.h"
#include "Inquest.h"
#include "Sentry.h"
#include "Ark.h"
#include "Hand.h"
#include "EverydayMissions.h"
#include "Standing.h"
#include "SpaceCulture.h"
#include "SlonkGameMode.h"
#include "Aurora.h"
#include "Civilization.h"

const TCHAR* UMissionSubsystem::SlotName = TEXT("Missions");
namespace
{
	const TCHAR* Admirals[] = { TEXT("Admiral Nogura"), TEXT("Commodore Mendez"), TEXT("Admiral Morrow"), TEXT("Commodore Probert"), TEXT("Admiral Cartwright") };
	template <int N> const TCHAR* Pick(FRandomStream& R, const TCHAR* const (&T)[N]) { return T[R.RandRange(0, N - 1)]; }
	const TCHAR* Pick(FRandomStream& R, TConstArrayView<const TCHAR*> T) { return T[R.RandRange(0, T.Num() - 1)]; }
	FMissionOption Opt(const TCHAR* Text, ECrewSkill Skill, float Diff, ECrewDepartment Party, const TCHAR* STag, const TCHAR* FTag, const TCHAR* SText, const TCHAR* FText, int32 NextS, int32 NextF, bool bFailEnds, float Risk, int32 Science = 0)
	{
		FMissionOption O; O.Text = Text; O.Skill = Skill; O.Difficulty = Diff; O.Party = Party; O.SuccessTag = STag; O.FailTag = FTag; O.SuccessText = SText; O.FailText = FText; O.NextOnSuccess = NextS; O.NextOnFail = NextF; O.bFailEndsMission = bFailEnds; O.Risk = Risk; O.Science = Science; return O;
	}
	FMissionStage Stage(const TCHAR* Title, const FString& Text, bool bAtTarget = true) { FMissionStage S; S.Title = Title; S.Text = Text; S.bAtTarget = bAtTarget; return S; }
	// ---- a fold in time: the lock on the old road -------------------------------------------------------------
	// Its particulars come from the mission's secret: which of the three answers the stone takes (0 its call as
	// given, 1 its call turned about, 2 silence for its length), which of the wrong ones the dead hull gave, which
	// the stone's faces rule out (the other wrong one, so the two together leave the right one), how the call
	// runs, and how many days a ship that rides the closing is thrown.
	int32 LockAnswer(const FMission& M) { return M.Secret % 3; }
	int32 LockHullTried(const FMission& M) { return (LockAnswer(M) + 1 + (M.Secret / 3) % 2) % 3; }
	int32 LockCarvedOut(const FMission& M) { return 3 - LockAnswer(M) - LockHullTried(M); }
	int32 LockDaysThrown(const FMission& M) { return 5 + (M.Secret / 6) % 7; }
	const TCHAR* LockCall(const FMission& M)
	{
		static const TCHAR* Calls[] = { TEXT("long, short, short, long, short"), TEXT("short, short, long, short, long"), TEXT("long, long, short, short, long"), TEXT("short, long, long, short, short") };
		return Calls[(M.Secret / 42) % UE_ARRAY_COUNT(Calls)];
	}
	FName LockRefusedMark(int32 Answer) { static const TCHAR* Marks[] = { TEXT("Refused.Given"), TEXT("Refused.Turned"), TEXT("Refused.Silence") }; return FName(Marks[Answer % 3]); }
	const TCHAR* LockAnswerText(int32 Answer)
	{
		static const TCHAR* Texts[] = { TEXT("Answer: its call as given"), TEXT("Answer: its call turned about"), TEXT("Answer: silence for its length") };
		return Texts[Answer % 3];
	}
	const TCHAR* LockRefusedLine(int32 Answer)
	{
		static const TCHAR* Lines[] = { TEXT("Refused by the stone: its call given back as given."), TEXT("Refused by the stone: its call turned about."), TEXT("Refused by the stone: silence for its length.") };
		return Lines[Answer % 3];
	}
	const TCHAR* LockHullClue(int32 Tried)
	{
		static const TCHAR* Clues[] = {
			TEXT("Her transmitter still runs on a trickle of power, giving the stone's call back to it as given, as it has for longer than the Federation is old. It did not serve her people."),
			TEXT("Her transmitter still runs on a trickle of power, giving the stone's call back to it turned about, as it has for longer than the Federation is old. It did not serve her people."),
			TEXT("Her last order stands in her log, and was kept to the end: show no light, send nothing, keep silence through the stone's call, engines ready. It did not serve her people.") };
		return Clues[Tried % 3];
	}
	const TCHAR* LockCarvedClue(int32 Out)
	{
		static const TCHAR* Clues[] = {
			TEXT("Ship after ship is cut into the stone beside the gate's own mark, and no ship's mark repeats the gate's: to its makers a call given back unchanged was no answer."),
			TEXT("Ship after ship is cut into the stone beside the gate's own mark, and every one faces as the gate's faces: nothing on the stone is turned about. To its makers a thing reversed was a thing refused."),
			TEXT("Ship after ship is cut into the stone beside the gate's own mark, and every one is cut deep, a thing said: none of them passed by keeping still.") };
		return Clues[Out % 3];
	}
	/** The watch of a loop in time, as it reads on this pass: the same every time, then what the passes have left
	 *  (one line a thing known, with what each way out would cost where that can be seen), then what this pass has
	 *  made ready. */
	FString LoopWatchText(const FMission& M)
	{
		auto Has = [&M](const TCHAR* Mark) { return M.Marks.Contains(FName(Mark)); };
		static const TCHAR* Times[] = { TEXT("second"), TEXT("third"), TEXT("fourth"), TEXT("fifth"), TEXT("sixth"), TEXT("seventh"), TEXT("eighth"), TEXT("ninth"), TEXT("tenth"), TEXT("eleventh"), TEXT("twelfth") };
		FString T;
		if (M.Pass == 0)
		{
			T = Has(TEXT("Met")) ? TEXT("A fold in space lies across the course, closing on the ship, and Science knows it at sight: another lock on the old road.")
				: TEXT("A fold in space lies across the course, and it is closing on the ship. Nothing in the catalogue describes it.");
		}
		else
		{
			T = FString::Printf(TEXT("The forenoon watch, for the %s time, though nobody aboard would say so: the same reports in the same words, and the fold closing as before."),
				M.Pass - 1 < UE_ARRAY_COUNT(Times) ? Times[M.Pass - 1] : *FString::Printf(TEXT("%dth"), M.Pass + 1));
			T += Has(TEXT("Echoes")) ? TEXT(" What the last watches learned is in the crew's hands before it is in their heads.") : TEXT(" Some of the crew have the look of people who have heard all of it before.");
		}
		TArray<FString> Known;
		if (Has(TEXT("Curve")))
		{
			Known.Add(TEXT("The fold is a closed curve, and has the ship by her drive's own field: that is what it will tear when it closes. A cold core would give it nothing to hold; and a cold core is half a day in the relighting."));
			if (!Has(TEXT("Anchor"))) { Known.Add(TEXT("The whole of it hangs from a hard point at the seam, which nobody has yet looked at. Break that and the fold would let go all at once: a hard blow to a ship not rigged for it.")); }
		}
		if (Has(TEXT("Hailed"))) { Known.Add(TEXT("A hail comes back before it is sent. No help is coming in.")); }
		if (Has(TEXT("Echoes"))) { Known.Add(TEXT("What a watch learns is carried through the closing, and what it does is undone. A ship might be carried through the same way, and come out wherever the stars had got to by then.")); }
		if (Has(TEXT("Anchor")))
		{
			Known.Add(FString::Printf(TEXT("The stone at the seam is a lock on an old road, of the make of the rings and the standing stones. It calls in five beats (%s) and wants an answer; a wrong one it refuses, and closes the fold hard on the ship that gave it. It could be broken: the fold would let go all at once, a hard blow to a ship not rigged for it; and nothing else of its makers' has ever been found working."), LockCall(M)));
			if (Has(TEXT("Wary"))) { Known.Add(TEXT("Its call is short and hard: word of the stone that was broken seems to have gone down the road.")); }
		}
		if (Has(TEXT("Hull"))) { Known.Add(FString(TEXT("The dead hull. ")) + LockHullClue(LockHullTried(M))); }
		if (Has(TEXT("Faces"))) { Known.Add(FString(TEXT("The stone's faces. ")) + LockCarvedClue(LockCarvedOut(M))); }
		for (int32 k = 0; k < 3; ++k) { if (M.Marks.Contains(LockRefusedMark(k))) { Known.Add(LockRefusedLine(k)); } }
		if (M.Readied.Contains(TEXT("Braced"))) { Known.Add(TEXT("This watch: the forward decks are cleared, and she is rigged for a blow.")); }
		for (const FString& K : Known) { T += TEXT("\n- ") + K; }
		return T;
	}
	// ---- a leviathan alongside ----------------------------------------------------------------------------------
	// A living thing nine kilometres long, cased in rock and wreck, lays itself along the beam and closes on the ship
	// with every hour's work done under it. It wants one thing of her, of four, another each time (the mission's
	// secret): 0 plate for its case, 1 quiet (her drive lies across its hearing of the road), 2 lee from the star's
	// flare, 3 hands to clean what it cannot reach. Three things can be found out (0 its call, 1 its track, 2 what a
	// boat sees), and each strikes out one want it has not, a different one each: the three together leave the one
	// it has, two leave an even pair.
	/** A mission whose acts are paid for in hours it has only so many of (FMission::PassHours, HoursLeft). */
	bool Budgeted(const FMission& M) { return M.PassHours > 0.0; }
	int32 LevWant(const FMission& M) { return M.Secret % 4; }
	int32 LevRuledOut(const FMission& M, int32 Source)
	{
		static const int32 LevPerm[6][3] = { { 0, 1, 2 }, { 0, 2, 1 }, { 1, 0, 2 }, { 1, 2, 0 }, { 2, 0, 1 }, { 2, 1, 0 } };
		return (LevWant(M) + 1 + LevPerm[(M.Secret / 4) % 6][Source % 3]) % 4;
	}
	/** What a finding says: one observation against one reading, silent on the other three. */
	const TCHAR* LevClue(int32 Source, int32 Out)
	{
		static const TCHAR* Clues[3][4] = {
			{ TEXT("It sounds the ship from stem to stern and lets every echo of her plating go by unanswered."),
			  TEXT("The drive's field was run up and down its whole range while we listened. Its call did not change by a beat."),
			  TEXT("When the star flared across every band, its call neither faltered nor fell quiet. The star does not trouble it."),
			  TEXT("Listening close, its plates ride quiet on it: no grind of grit under them when it swims. Its hide is clean.") },
			{ TEXT("Its track passes a hulk by a thousand kilometres: sixty thousand tons of plate adrift. It did not turn its head."),
			  TEXT("It turned for the ship from farther off than her drive can be heard. Something told it she was here; not her engines."),
			  TEXT("It has lain four days in the open glare of this star, and through the last flare it did not alter course."),
			  TEXT("Twice in four days it has rolled through a dust lane, as its kind scour themselves. What tending it needs, it does.") },
			{ TEXT("The boat trailed a ton of scrap plate on a line past its head, twice. It let the plate go by."),
			  TEXT("The boat ran her drive up hard under its head, shut it down, and ran it up again. It did not turn to her drive or from it."),
			  TEXT("The boat laid the lee of her shields over its head a quarter of an hour. It moved out from under, into the glare."),
			  TEXT("The boat put two hands in suits onto its hide. It shut its plates under their boots, and held them shut until they were off.") } };
		return Clues[Source % 3][Out % 4];
	}
	const TCHAR* LevSourceMark(int32 Source) { static const TCHAR* Marks[] = { TEXT("Call"), TEXT("Track"), TEXT("Boat") }; return Marks[Source % 3]; }
	FName LevGiftMark(int32 Gift) { static const TCHAR* Marks[] = { TEXT("Not.Plate"), TEXT("Not.Quiet"), TEXT("Not.Lee"), TEXT("Not.Hands") }; return FName(Marks[Gift % 4]); }
	/** The hours of work a meeting has before it is against the hull: seven, an hour fewer for a ship that broke a
	 *  lock on its road, two for one that burned one of its kind, two for each time this one was left astern; never
	 *  fewer than the dearest gift takes. */
	double LevHours(const FMission& M, int32 TimesLeft)
	{
		return FMath::Max(3.0, 7.0 - (M.Marks.Contains(TEXT("Wary")) ? 1.0 : 0.0) - (M.Marks.Contains(TEXT("Shut")) ? 2.0 : 0.0) - 2.0 * TimesLeft);
	}
	/** Starfleet's regard for a leviathan given what it wanted: the less for each thing given that it did not want,
	 *  for a shot fired into it, and for each time it was left astern to follow. */
	int32 LevGivenRegard(const FMission& M)
	{
		int32 Misread = M.Marks.Contains(TEXT("Fired")) ? 1 : 0;
		for (int32 k = 0; k < 4; ++k) { Misread += M.Marks.Contains(LevGiftMark(k)) ? 1 : 0; }
		return FMath::Max(5, 45 - 12 * Misread - 6 * M.Pass);
	}
	/** The board of a leviathan alongside: how near it is, what each officer makes of it and what each reading would
	 *  cost to act on, what every other way of parting from it costs, then one line a thing known. */
	FString LeviathanText(const FMission& M)
	{
		auto Has = [&M](const TCHAR* Mark) { return M.Marks.Contains(FName(Mark)); };
		const int32 Left = FMath::RoundToInt(FMath::Max(M.HoursLeft, 0.0));
		FString T;
		TArray<FString> Lines;
		if (Left > 0)
		{
			T = FString::Printf(TEXT("It lies %.0f kilometres off the beam, and every hour's work done under it brings it on: %s, and it is against the hull. It has done her no harm. It wants something of her, and four officers read it four ways."),
				ALeviathan::StationCm(M.HoursLeft) / 1.0e5, Left == 1 ? TEXT("one hour's work more") : *FString::Printf(TEXT("%d hours' work"), Left));
			static const TCHAR* Readings[] = {
				TEXT("The operations officer: plate. It wears wreck and wants more. All the lockers' stock and a strake of her own skin: gone, whether it wanted them or not."),
				TEXT("The chief engineer: quiet. Her drive lies across its hearing of the road. A core shut down cold is twelve hours relighting, wanted or not, and a cold ship cannot go to warp."),
				TEXT("The helmsman: lee. The star is working up to a flare. It would lie in her shadow a day and a night, and every other errand a day the nearer."),
				TEXT("The doctor: hands. It is fouled under its plates where it cannot reach. Parties on its hide for a watch, and it can roll on them.") };
			static const TCHAR* Refused[] = { TEXT("Given, and not wanted: plate."), TEXT("Given, and not wanted: quiet."), TEXT("Given, and not wanted: lee."), TEXT("Given, and not wanted: hands.") };
			for (int32 k = 0; k < 4; ++k) { Lines.Add(M.Marks.Contains(LevGiftMark(k)) ? Refused[k] : Readings[k]); }
			Lines.Add(TEXT("The wrong thing given costs an hour more, and is held against her when the right one is found."));
		}
		else
		{
			T = TEXT("It lies along the hull, feeling over her plating. There is no time left for work: stand fast, fire, or run if she can.");
		}
		// What each other way of parting costs, said before it is taken (and none of it telling what it wants).
		Lines.Add(TEXT("Standing fast, it takes what it came for in its own way: a hard blow, people hurt, and if it is plate or quiet it wants, a strake of her skin or the core put out cold."));
		Lines.Add(Has(TEXT("Fired")) ? TEXT("Her guns would turn it. It strikes as it goes; Starfleet will not thank her, and its kind remember.")
			: TEXT("Her guns would turn it. The first shot brings it on and is held against her; it strikes as it goes; Starfleet will not thank her, and its kind remember."));
		Lines.Add(M.Pass >= 2 ? FString(TEXT("Warp, with a lit core, or going down into a world's air, leaves it astern. It has followed her twice, and will not a third time: what it wanted would go unsaid."))
			: FString::Printf(TEXT("Warp, with a lit core, or going down into a world's air, leaves it astern with what has been learned. It will follow%s, and the leaving is held against her when the right thing is given."),
				LevHours(M, M.Pass + 1) < M.PassHours - 0.5 ? TEXT(", with less patience") : TEXT("")));
		if (M.Pass > 0) { Lines.Add(TEXT("It is the same one: the same stone in its case. It has followed her, and comes on faster than when it first came.")); }
		if (Has(TEXT("Road")) && !Has(TEXT("Hailed"))) { Lines.Add(TEXT("The stone in its case is of the road's make, and her mark is on its fellows. It may know the beats.")); }
		if (Has(TEXT("Wary"))) { Lines.Add(TEXT("The stone in its case calls short and hard: word of the broken lock has gone down the road. It comes on the faster.")); }
		if (Has(TEXT("Shut"))) { Lines.Add(TEXT("Every plate on it is shut. Its kind have been burned by a ship before, and it comes on fast.")); }
		if (Has(TEXT("Filed"))) { Lines.Add(TEXT("Communications has the last one's calls on file: this one's was read as it came up.")); }
		static const TCHAR* Sources[] = { TEXT("Its call. "), TEXT("Its track. "), TEXT("The boat. ") };
		for (int32 s = 0; s < 3; ++s) { if (Has(LevSourceMark(s))) { Lines.Add(FString(Sources[s]) + LevClue(s, LevRuledOut(M, s))); } }
		if (Has(TEXT("Fired"))) { Lines.Add(TEXT("It has been fired on, and holds it against her.")); }
		if (Has(TEXT("Hailed"))) { Lines.Add(TEXT("It knew the road's beats, and fell back for them, the once.")); }
		for (const FString& L : Lines) { T += TEXT("\n- ") + L; }
		return T;
	}
	// ---- a world under glass --------------------------------------------------------------------------------------
	// A world four hundred kilometres across under a shell, where a century goes by to the ship's hour and the lamp has
	// eight hours in it. How they stand is kept in the mission's Gauges (SlonkGlass::Keep), and what each hour's work
	// makes of a century of theirs is by what sort of people they are (GlassWorld.h, from the mission's Secret), which
	// is what the captain has to find out: by watching what they do with what is sent, or by an officer who has lived
	// among them.
	const TCHAR* GlassHour(int32 N)
	{
		static const TCHAR* Names[] = { TEXT("first"), TEXT("second"), TEXT("third"), TEXT("fourth"), TEXT("fifth"), TEXT("sixth"), TEXT("seventh"), TEXT("eighth"), TEXT("ninth"), TEXT("tenth"), TEXT("eleventh"), TEXT("twelfth") };
		return Names[FMath::Clamp(N - 1, 0, (int32)UE_ARRAY_COUNT(Names) - 1)];
	}
	EGlassSend GlassSendOf(FName Does)
	{
		for (const TPair<const TCHAR*, EGlassSend>& P : { TPair<const TCHAR*, EGlassSend>(TEXT("Sums"), EGlassSend::Sums), { TEXT("Law"), EGlassSend::Law }, { TEXT("Name"), EGlassSend::Name }, { TEXT("Quiet"), EGlassSend::Quiet }, { TEXT("Tell"), EGlassSend::Tell }, { TEXT("Lamp"), EGlassSend::Lamp } })
		{
			if (Does == FName(P.Key)) { return P.Value; }
		}
		return EGlassSend::None;
	}
	/** Those who would come out to the ship, were she to take off whoever will: by what they take her for; and
	 *  Starfleet's regard for it. */
	int32 GlassWouldCome(int32 Awe) { static const int32 N[] = { 24, 60, 400, 800 }; return N[FMath::Clamp(Awe, 0, 3)]; }
	int32 GlassFewRegard(int32 Awe) { static const int32 N[] = { 8, 12, 18, 22 }; return N[FMath::Clamp(Awe, 0, 3)]; }
	/** Starfleet's regard for a shell opened by the people under it: the less for each war on the way, and for a shot
	 *  fired into it. */
	int32 GlassOpenedRegard(const FMission& M, const FGlassState& S) { return FMath::Max(15, 50 - 8 * S.Wars - (M.Marks.Contains(TEXT("Fired")) ? 12 : 0)); }
	FString GlassStands(const FGlassState& S)
	{
		return FString::Printf(TEXT("they have %s; they live %s; and they take the ship for %s"), SlonkGlass::LearningText(S.Learning), SlonkGlass::ConcordText(S.Concord), SlonkGlass::AweText(S.Awe));
	}
	// ---- one of the ship's own boats, come back ------------------------------------------------------------------------
	// Five standing orders for an hour that is coming, two ways each, and the losses that wait in it (LostBoat.h). What the
	// orders are called in an act, what the board has the captain say to change one, and the questions, each about one.
	FName BoatOrderName(int32 k) { static const TCHAR* N[] = { TEXT("Station"), TEXT("Core"), TEXT("Shields"), TEXT("Bow"), TEXT("Boat") }; return FName(N[FMath::Clamp(k, 0, SlonkBoat::OrderCount - 1)]); }
	const TCHAR* BoatOrderText(int32 k, bool bOther)
	{
		static const TCHAR* T[][2] = {
			{ TEXT("Order: take her close in to it"), TEXT("Order: stand her off again") },
			{ TEXT("Order: the core out cold before it opens"), TEXT("Order: the core stays lit") },
			{ TEXT("Order: shields down as it opens"), TEXT("Order: the shields stay up") },
			{ TEXT("Order: her stern to it"), TEXT("Order: her bow to it") },
			{ TEXT("Order: the old boat out, and the old one in it"), TEXT("Order: the old boat stays in the bay") } };
		return T[FMath::Clamp(k, 0, SlonkBoat::OrderCount - 1)][bOther ? 1 : 0];
	}
	struct FBoatAsk { const TCHAR* Does; const TCHAR* All; EBoatOrder Of; const TCHAR* AllText; };
	const FBoatAsk BoatAsks[] = {
		{ TEXT("AskSeam"), TEXT("All.Station"), EBoatOrder::Station, TEXT("where she stands") },
		{ TEXT("AskHull"), TEXT("All.Core"), EBoatOrder::Core, TEXT("the core") },
		{ TEXT("AskSelf"), TEXT("All.Boat"), EBoatOrder::Boat, TEXT("the boat") } };
	constexpr int32 BoatWholeRegard = 45, BoatCircleRegard = 35, BoatLostLoss = 15, BoatLeftLoss = 10, BoatAsternRegard = 15, BoatAsternLoss = 10;
	constexpr float BoatScorch = 25.f, BoatBlow = 60.f;

	// ---- the assize ----------------------------------------------------------------------------------------------------
	constexpr int32 AssizeRegard[4] = { -15, 0, 15, 40 }, AssizeClosed = 45, AssizeWrong = -20, AssizeUnheard = 5, AssizeSeated = 10;
	constexpr float AssizeBlow = 45.f;
	FName AssizeDeedName(int32 k) { return FName(*FString::Printf(TEXT("Deed%d"), k)); }

	APlanetBody* StormWorld(UWorld* W, const FString& Name)
	{
		if (W && !Name.IsEmpty()) { for (TActorIterator<APlanetBody> It(W); It; ++It) { if (It->GetDisplayName() == Name) { return *It; } } }
		return nullptr;
	}
	constexpr float StormBlow = 60.f, InquestBlow = 45.f;

	FString GlassHours(int32 N) { return N == 1 ? FString(TEXT("one hour")) : FString::Printf(TEXT("%d hours"), N); }
	/** A stage at its own place: a Station with no name is any station the ship is alongside. */
	FMissionStage StageAt(const TCHAR* Title, const FString& Text, EMissionTarget Kind, const FString& Name) { FMissionStage S = Stage(Title, Text, true); S.bOwnTarget = true; S.TargetKind = Kind; S.TargetName = Name; return S; }
}

FString UMissionSubsystem::KindName(EMissionKind K)
{
	static const TCHAR* N[] = { TEXT("Survey"), TEXT("Rescue"), TEXT("Diplomacy"), TEXT("Delivery"), TEXT("Anomaly"), TEXT("Medical"), TEXT("Patrol"), TEXT("Contact"), TEXT("Derelict"), TEXT("Smuggler"), TEXT("Support"), TEXT("Assist"), TEXT("Explore"), TEXT("FirstContact"), TEXT("PreWarp"), TEXT("Beacon"), TEXT("Outpost"), TEXT("Colony"), TEXT("Starbase"), TEXT("Impact"), TEXT("TimeLoop"), TEXT("Leviathan"), TEXT("GlassWorld"), TEXT("LostBoat"), TEXT("Assize"), TEXT("StarStorm"), TEXT("Inquest"), TEXT("Sentry"), TEXT("Ark"), TEXT("Hand") };
	return (int32)K < (int32)EMissionKind::Count ? N[(int32)K] : TEXT("-");
}
FString UMissionSubsystem::SourceName(EMissionSource S) { static const TCHAR* N[] = { TEXT("Starfleet"), TEXT("Starbase"), TEXT("Event"), TEXT("Fleet") }; return (int32)S < 4 ? N[(int32)S] : TEXT("-"); }
FString UMissionSubsystem::StateName(EMissionState S) { static const TCHAR* N[] = { TEXT("Offered"), TEXT("Active"), TEXT("Completed"), TEXT("Failed"), TEXT("Abandoned"), TEXT("Expired") }; return (int32)S < 6 ? N[(int32)S] : TEXT("-"); }
bool UMissionSubsystem::ParseKind(const FString& Word, EMissionKind& Out)
{
	const FString W = Word.ToLower();
	for (int32 i = 0; i < (int32)EMissionKind::Count; ++i) { if (W.Len() >= 3 && KindName((EMissionKind)i).ToLower().StartsWith(W)) { Out = (EMissionKind)i; return true; } }
	return false;
}

// ---- lifetime ----

void UMissionSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Collection.InitializeDependency<UCrewRosterSubsystem>();   // (the calendar is the crew's)
	Load();
	Rng.Initialize((int32)(FDateTime::Now().GetTicks() % 1000003));
}

void UMissionSubsystem::Load()
{
	Missions.Reset(); Inbox.Reset();
	if (UGameplayStatics::DoesSaveGameExist(SlotName, 0))
	{
		if (const USlonkMissionSaveGame* S = Cast<USlonkMissionSaveGame>(UGameplayStatics::LoadGameFromSlot(SlotName, 0)))
		{
			Missions = S->Missions; Inbox = S->Inbox; Legacy = S->Legacy; DriveColdUntilHours = S->DriveColdUntilHours; DriveColdForHours = S->DriveColdForHours; Standing = S->Standing; NextId = S->NextId; NextOrdersHours = S->NextOrdersHours; NextEventHours = S->NextEventHours; Completed = S->Completed; Failed = S->Failed; BoardDays = S->BoardDays; TrustTold = S->TrustTold; TrustAgainHours = S->TrustAgainHours;
			if (S->Rules < USlonkMissionSaveGame::Kept)
			{
				TrustTold = TrustAt(0);   // (nobody has told her yet that it is anything but what any ship starts with)
				int32 Entries = 0; const int32 Back = GiveBack(Missions, Entries); bSaveWanted = true; SaveDelaySeconds = 2.f;
				if (Entries > 0)
				{
					int32 Were = 0; for (const FMission& M : S->Missions) { Were += M.State == EMissionState::Failed ? 1 : 0; } for (const FMission& M : Missions) { Were -= M.State == EMissionState::Failed ? 1 : 0; }
					Standing += Back; Failed = FMath::Max(Failed - Were, 0);
					FStarfleetMessage Msg; Msg.Stardate = Stardate(); Msg.From = TEXT("Starfleet Command"); Msg.Subject = TEXT("The ship's record");
					Msg.Text = FString::Printf(TEXT("We have been over your log. A ship cannot stop for everything that she passes, and nobody had ordered you to; nor can she answer everything that we send. %s been struck out or put right, and our regard for the ship is the higher by %d. A call for help is another matter, and always will be."), Entries == 1 ? TEXT("One entry has") : *FString::Printf(TEXT("%d entries have"), Entries), Back);
					Inbox.Add(Msg); UE_LOG(LogTemp, Log, TEXT("Missions: %d entries struck from the record, standing %+d"), Entries, Back);
				}
			}
			LoseContacts();
			UE_LOG(LogTemp, Log, TEXT("Missions: loaded %d (%d open), standing %d"), Missions.Num(), Open().Num(), Standing);
		}
	}
	SeeBoard();
	++Revision;
}

void UMissionSubsystem::LoseContacts()
{
	for (FMission& M : Missions)
	{
		bool bNeedsHull = false; for (int32 i = M.Stage; i < M.Stages.Num(); ++i) { bNeedsHull |= M.Stages[i].bAtTarget; }
		if (M.IsOpen() && M.Source == EMissionSource::Event && M.TargetKind == EMissionTarget::Vessel && bNeedsHull) { M.State = EMissionState::Expired; M.ClosedStardate = FMath::Max(FMath::Min(Stardate(), M.DeadlineStardate), M.OfferedStardate); M.Log.Add(TEXT("      Contact lost between sessions.")); if (M.Kind == EMissionKind::FirstContact) { M.Marks.AddUnique(TEXT("LostBetween")); } bSaveWanted = true; SaveDelaySeconds = 2.f; }
	}
}

void UMissionSubsystem::Save()
{
	if (bNoDisk) { bSaveWanted = false; return; }
	USlonkMissionSaveGame* S = Cast<USlonkMissionSaveGame>(UGameplayStatics::CreateSaveGameObject(USlonkMissionSaveGame::StaticClass()));
	if (!S) { return; }
	S->Missions = Missions; S->Inbox = Inbox; S->Legacy = Legacy; S->DriveColdUntilHours = DriveColdUntilHours; S->DriveColdForHours = DriveColdForHours; S->Standing = Standing; S->NextId = NextId; S->NextOrdersHours = NextOrdersHours; S->NextEventHours = NextEventHours; S->Completed = Completed; S->Failed = Failed; S->BoardDays = BoardDays; S->Rules = USlonkMissionSaveGame::Kept; S->TrustTold = TrustTold; S->TrustAgainHours = TrustAgainHours;
	UGameplayStatics::SaveGameToSlot(S, SlotName, 0);
	bSaveWanted = false;
}

void UMissionSubsystem::Reset()
{
	if (!bNoDisk) { UGameplayStatics::DeleteGameInSlot(SlotName, 0); }
	// NextId runs on: the science log keeps mission/<id> keys.
	Missions.Reset(); Inbox.Reset(); Legacy.Reset(); DriveColdUntilHours = 0.0; DriveColdForHours = 0.0; Standing = 0; Completed = 0; Failed = 0; TrustTold = -1; TrustAgainHours = 0.0; NextOrdersHours = 0.0; NextEventHours = 0.0; BoardPostedAt.Empty(); BoardDays.Empty();
	if (UFleetSubsystem* F = Fleet()) { F->BoardCleared(); }   // no ship's record points at a mission that is gone
	for (const TPair<int32, TWeakObjectPtr<ASpaceVessel>>& H : EventHulls) { if (H.Value.IsValid() && !H.Value->IsDying()) { H.Value->Destroy(); } }
	for (const TWeakObjectPtr<ASpaceVessel>& H : RetiredHulls) { if (H.IsValid() && !H->IsDying()) { H->Destroy(); } }
	EventHulls.Empty(); RetiredHulls.Empty();
	Dirty(); Save();
}

AStarshipPawn* UMissionSubsystem::CrewedShip() const
{
	// The ship whose people these are, whether the player sits in her chair, flies her shuttle or walks a deck.
	if (!GetWorld()) { return nullptr; }
	APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(GetWorld(), 0);
	AStarshipPawn* Craft = Cast<AStarshipPawn>(PlayerPawn);
	if (!Craft) { if (const APersonPawn* P = Cast<APersonPawn>(PlayerPawn)) { Craft = P->Craft.Get(); } }
	if (const AShuttlecraftPawn* Sh = Cast<AShuttlecraftPawn>(Craft)) { Craft = Sh->Mothership.Get(); }
	if (Craft && Craft->Systems && Craft->Systems->GetRoster()) { return Craft; }
	for (TActorIterator<AStarshipPawn> It(GetWorld()); It; ++It) { if (!It->IsShuttle() && It->Systems && It->Systems->GetRoster()) { return *It; } }
	return nullptr;
}

UFleetSubsystem* UMissionSubsystem::Fleet() const { if (FleetOverride.IsValid()) { return FleetOverride.Get(); } return GetGameInstance() ? GetGameInstance()->GetSubsystem<UFleetSubsystem>() : nullptr; }

void UMissionSubsystem::InitForTest(UCrewRosterSubsystem* InRoster, UFleetSubsystem* InFleet, UExplorationSubsystem* InExploration, UFrontierSubsystem* InFrontier, int32 Seed)
{
	bNoDisk = true; RosterOverride = InRoster; FleetOverride = InFleet; ExplorationOverride = InExploration; FrontierOverride = InFrontier;
	Rng.Initialize(Seed);
}

UCrewRosterSubsystem* UMissionSubsystem::Roster() const
{
	if (RosterOverride.IsValid()) { return RosterOverride.Get(); }
	return GetGameInstance() ? GetGameInstance()->GetSubsystem<UCrewRosterSubsystem>() : nullptr;
}
double UMissionSubsystem::TravelDays(const FMission& M) const
{
	if (M.TargetKind == EMissionTarget::None || M.TargetKind == EMissionTarget::Vessel) { return 0.0; }
	FVector To;
	// (A world of a star she has not been to since the ship was taken up again is as far off as its star.)
	if (!AStarSystem::FindNamedLocation(GetWorld(), M.TargetName, To) && !(M.TargetKind == EMissionTarget::World && AStarSystem::FindNamedLocation(GetWorld(), StarBy(M.TargetName), To))) { return M.TargetKind == EMissionTarget::System ? 2.0 : 0.0; }
	return UWarpDriveComponent::HoursFor(FVector::Dist(Last.Location, To), 7.0) / 24.0;
}

double UMissionSubsystem::DaysTo(const FString& Star) const
{
	FVector To;
	return AStarSystem::FindNamedLocation(GetWorld(), Star, To) ? UWarpDriveComponent::HoursFor(FVector::Dist(Last.Location, To), 7.0) / 24.0 : -1.0;
}

FString UMissionSubsystem::StarBy(const FString& World) const
{
	FString Best;
	for (const FArkPlace& P : ArkChart()) { if (P.Name.Len() > Best.Len() && (World == P.Name || World.StartsWith(P.Name + TEXT(" ")))) { Best = P.Name; } }
	return Best.IsEmpty() ? StarOf(World) : Best;
}

FString UMissionSubsystem::StarOf(const FString& World)
{
	// (A moon has its world's number and its own.)
	FString Star = World; int32 At = INDEX_NONE;
	while (Star.FindLastChar(TEXT(' '), At) && At > 0 && At + 1 < Star.Len())
	{
		bool bNumber = true; for (int32 k = At + 1; k < Star.Len(); ++k) { bNumber = bNumber && (Star[k] == TEXT('I') || Star[k] == TEXT('V') || Star[k] == TEXT('X')); }
		if (!bNumber) { break; }
		Star = Star.Left(At);
	}
	return Star.Len() < World.Len() ? Star : FString();
}

double UMissionSubsystem::DaysToCome(const FMission& M) const
{
	return FMath::Max(M.Kind == EMissionKind::Sentry ? SlonkSentry::DaysToCome : SlonkInquest::DaysToCome, TravelDays(M) + 1.5);
}

double UMissionSubsystem::Stardate() const { const UCrewRosterSubsystem* R = Roster(); return R ? R->GetStardate() : 8305.0; }
double UMissionSubsystem::Hours() const { const UCrewRosterSubsystem* R = Roster(); return R ? R->GetHours() : 0.0; }
UExplorationSubsystem* UMissionSubsystem::Exploration() const
{
	if (ExplorationOverride.IsValid()) { return ExplorationOverride.Get(); }
	return GetGameInstance() ? GetGameInstance()->GetSubsystem<UExplorationSubsystem>() : nullptr;
}
UFrontierSubsystem* UMissionSubsystem::Frontier() const
{
	if (FrontierOverride.IsValid()) { return FrontierOverride.Get(); }
	return GetGameInstance() ? GetGameInstance()->GetSubsystem<UFrontierSubsystem>() : nullptr;
}

void UMissionSubsystem::Think(FMission& M, int32 By)
{
	Standing += By;
	M.Regard = (M.Regard == FMission::NoRegard ? 0 : M.Regard) + By;
}

FString UMissionSubsystem::RememberedText(const FMission& M)
{
	struct FKept { EMissionKind Kind; const TCHAR* Exit; const TCHAR* Text; };
	static const FKept Kept[] = {
		{ EMissionKind::TimeLoop, TEXT("Answered"), TEXT("The old road's locks are known aboard, and have been answered.") },
		{ EMissionKind::TimeLoop, TEXT("Broken"), TEXT("A lock on the old road is broken, and word of it seems to go down the road.") },
		{ EMissionKind::Leviathan, TEXT("Given"), TEXT("It had what it wanted of this ship. The next may know of it.") },
		{ EMissionKind::Leviathan, TEXT("Driven"), TEXT("It was driven off by her guns. The next may know of it.") },
		{ EMissionKind::Leviathan, TEXT("Slipped"), TEXT("It was left astern, and still wants what it wanted.") },
		{ EMissionKind::GlassWorld, TEXT("Opened"), TEXT("What was learned at the opening will serve at the next.") },
		{ EMissionKind::StarStorm, TEXT("Turned"), TEXT("It has been done once now. The next will want an hour less of it.") },
		{ EMissionKind::Assize, TEXT("Honoured"), TEXT("Whatever the road had against her is struck out.") },
		{ EMissionKind::Assize, TEXT("Condemned"), TEXT("It sits once fewer for her, till it has honoured her.") },
		{ EMissionKind::Assize, TEXT("Contempt"), TEXT("It sits once fewer for her, till it has honoured her.") },
		{ EMissionKind::Assize, TEXT("Seated"), TEXT("One of ours sits on it.") },
		{ EMissionKind::Assize, TEXT("Closed"), TEXT("It found against itself. There will be no more of them.") } };
	if (M.IsOpen()) { return FString(); }
	if (M.Kind == EMissionKind::Inquest)
	{
		// (A thing that was let sleep. Nobody can say that it is there; only that nobody has gone to find out.)
		const bool bSettled = M.Marks.Contains(FName(TEXT("Settled"))), bSleeps = M.Exit == FName(TEXT("Quiet"));
		if (bSettled || bSleeps) { return FString(bSettled ? TEXT("What was learned of this glass will serve at the next: an hour less for each look.") : TEXT("")) + (bSettled && bSleeps ? TEXT(" ") : TEXT("")) + (bSleeps ? TEXT("Nobody digs there, and whatever is still there is let sleep.") : TEXT("")); }
	}
	if (M.Kind == EMissionKind::Sentry && M.Marks.Contains(FName(TEXT("Known")))) { return TEXT("What was learned of this one will serve at the next: an hour less to go over it."); }
	// (Only when the old one was given a berth, however it ended.)
	if (M.Kind == EMissionKind::LostBoat && M.Marks.Contains(FName(TEXT("Berthed")))) { return TEXT("Somebody aboard has met such an hour before."); }
	for (const FKept& K : Kept) { if (K.Kind == M.Kind && M.Exit == FName(K.Exit)) { return K.Text; } }
	return FString();
}

void UMissionSubsystem::HearOf(FMission& M, float By)
{
	using namespace SlonkPowers;
	const EPower Whose = Called(M.Group); UStandingSubsystem* St = UStandingSubsystem::Get(this);
	if (By == 0.f || Whose == EPower::None || !St) { return; }
	St->Nudge(Whose, By);
	const FString Text = FString::Printf(TEXT("The %ss will hear of it, and think %s of us for it."), *M.Group.ToString(), By >= 0.12f ? TEXT("much the better") : By > 0.f ? TEXT("the better") : By <= -0.12f ? TEXT("much the worse") : TEXT("the worse"));
	M.Log.Add(TEXT("      ") + Text); Report(Text, By < 0.f ? FLinearColor(1.f, 0.75f, 0.5f) : FLinearColor(0.7f, 1.f, 0.8f), ECrewDepartment::Operations);
}

void UMissionSubsystem::EverydayFollows(FMission& M)
{
	const SlonkEveryday::FLater* L = SlonkEveryday::Later(M);
	M.FollowAtHours = 0.0; Dirty(); if (!L) { return; }
	const FString Text = SlonkEveryday::Named(L->Text, M), From = SlonkEveryday::Named(L->From, M);
	M.Log.Add(FString::Printf(TEXT("%.1f  %s: %s"), Stardate(), *From, *Text));
	Word(M, From, Text);
	if (UCrewRosterSubsystem* R = *L->Felt ? Roster() : nullptr) { FCrewExperience E; E.Tag = L->Felt; E.Intensity = 0.4f; E.Group = L->bApart ? FName() : M.Group; E.Place = M.TargetName; E.Text = FString::Printf(TEXT("%s: %s"), *M.Title, *Text); E.bCaptainsChoice = true; R->Experience(E); }
	Report(FString::Printf(TEXT("There's word about \"%s\", Captain. It's in your inbox."), *M.Title), FLinearColor(0.75f, 0.9f, 1.f), ECrewDepartment::Operations);
	HearOf(M, L->Theirs);
	if (L->Regard != 0) { M.Regard = (M.Regard == FMission::NoRegard ? 0 : M.Regard) + L->Regard; AddStanding(L->Regard, M.Title + TEXT(", and what came of it")); }
}

void UMissionSubsystem::TellTrust()
{
	const int32 Now = TrustAt(Standing);
	if (TrustTold < 0) { TrustTold = Now; Dirty(); return; }   // (a ship starts with what any ship starts with)
	TrustAgainHours = FMath::Min(TrustAgainHours, Hours() + 24.0);   // (a clock begun again does not put it off)
	if (Now == TrustTold || Hours() < TrustAgainHours || IsHeldInTime() || bDevQuiet) { return; }
	static const TCHAR* const Up[] = { TEXT(""),
		TEXT("The board has met, and has let it rest. You will have patrols again. We should like to see how they go."),
		TEXT("That is behind you now. Expect to be sent where there is sickness, and where nobody has been."),
		TEXT("You have done well enough to be sent to talk to people, and to plant the flag. Expect talks, and outposts."),
		TEXT("There are not many ships of which we ask this. From now on you may be asked to take settlers out to a new world, and to see a starbase built.") };
	static const TCHAR* const Down[] = { TEXT("There is to be a board of inquiry. Until it has met you will have surveys and freight, and somebody here will read every report twice."),
		TEXT("There are things in your log that we should like explained. Until they are you will have surveys, freight and patrols."),
		TEXT("Talks and outposts will go to other ships for now. Nobody here is pleased to write this."),
		TEXT("Settlers and starbases will go to other ships for now. It is not a reproach. It is a pause."), TEXT("") };
	FStarfleetMessage Msg; Msg.Stardate = Stardate(); Msg.From = TEXT("Starfleet Command"); Msg.Subject = TEXT("What we shall ask of you"); Msg.Text = Now > TrustTold ? Up[Now] : Down[Now]; Inbox.Add(Msg);
	Report(FString::Printf(TEXT("Starfleet Command has written about what will be asked of us%s, Captain. It's in your inbox."), Now > TrustTold ? TEXT(" from now on") : TEXT(" for the present")), FLinearColor(0.75f, 0.9f, 1.f), ECrewDepartment::Operations);
	TrustTold = Now; TrustAgainHours = Hours() + 24.0; Dirty();
}

int32 UMissionSubsystem::GiveBack(TArray<FMission>& Of, int32& OutEntries)
{
	// (A call for help that nobody answered still counts, for what it counts now.)
	int32 Back = 0; OutEntries = 0;
	for (FMission& M : Of)
	{
		// (Orders that nobody answered count for what they count now, too.)
		if (M.Source == EMissionSource::Starfleet && M.State == EMissionState::Expired && M.Regard != FMission::NoRegard && M.Regard < -Unanswered) { Back += -Unanswered - M.Regard; M.Regard = -Unanswered; ++OutEntries; continue; }
		if (M.Source != EMissionSource::Event || M.State != EMissionState::Failed || !M.Log.ContainsByPredicate([](const FString& L) { return L.Contains(TEXT("the deadline passed")); })) { continue; }
		const int32 Was = M.Regard != FMission::NoRegard ? -M.Regard : M.Standing / 2, Now = LeftToIt(M);
		Back += FMath::Max(Was - Now, 0); M.Regard = -Now; M.State = EMissionState::Expired; ++OutEntries;
		M.Log.Add(TEXT("      Struck from the ship's record since: nobody had ordered it."));
	}
	return Back;
}

bool UMissionSubsystem::HadLately(EMissionKind Kind, double Days) const
{
	return Missions.ContainsByPredicate([&](const FMission& M) { return M.Kind == Kind && M.Source == EMissionSource::Event && M.OfferedStardate > Stardate() - Days && M.OfferedStardate <= Stardate() + 1.0; });
}

void UMissionSubsystem::AddStanding(int32 Delta, const FString& Why)
{
	Standing += Delta;
	Report(FString::Printf(TEXT("%s. Starfleet's regard: %+d."), *Why, Delta), Delta < 0 ? FLinearColor(1.f, 0.6f, 0.4f) : FLinearColor(0.6f, 1.f, 0.6f), ECrewDepartment::Operations);
	Dirty();
}

void UMissionSubsystem::RenameTarget(const FString& OldName, const FString& NewName)
{
	bool bAny = false;
	// Open or closed: the log reads by the name the chart carries now. The system's worlds carry its name with a
	// numeral ("UFC 8752 II"), so a mission at one of them follows the same way the actors do.
	// (And what is round the ship goes by its new name at once, or she would be taken to have left it: it is looked at again only every few seconds.)
	auto Called = [&](FString& N) { if (N == OldName) { N = NewName; } else if (N.StartsWith(OldName + TEXT(" "))) { N = NewName + N.RightChop(OldName.Len()); } };
	for (FString& Near : Last.Nearby) { Called(Near); }
	Called(Last.SystemName); Called(Last.StationName);
	if (AStarshipPawn* Ours = CrewedShip(); Ours && Ours->Systems) { Ours->Systems->LookAround(); }
	for (FMission& M : Missions)
	{
		const bool bSystem = M.TargetName == OldName;
		const bool bWorld = (M.TargetKind == EMissionTarget::World || M.TargetKind == EMissionTarget::System || M.TargetKind == EMissionTarget::Station) && M.TargetName.StartsWith(OldName + TEXT(" "));   // a station named for its world too
		if (!bSystem && !bWorld) { continue; }
		const FString Was = M.TargetName;
		M.TargetName = bSystem ? NewName : NewName + M.TargetName.RightChop(OldName.Len());
		M.Title = M.Title.Replace(*Was, *M.TargetName); bAny = true;
		M.Log.Add(FString::Printf(TEXT("      %s is now %s."), *Was, *M.TargetName));
	}
	// The stages' own places and the site chosen follow the same way.
	auto Follow = [&](FString& N) { if (N == OldName) { N = NewName; bAny = true; } else if (N.StartsWith(OldName + TEXT(" "))) { N = NewName + N.RightChop(OldName.Len()); bAny = true; } };
	for (FMission& M : Missions)
	{
		const FString WasSite = M.Site; Follow(M.Site);
		// (What burned is in what the captain might do as well, and in what it is all about.)
		if (M.Kind == EMissionKind::Hand && M.Site != WasSite) { M.Brief = M.Brief.Replace(*WasSite, *M.Site); if (M.Log.Num() > 0) { M.Log[0] = M.Log[0].Replace(*WasSite, *M.Site); } for (FMissionStage& St : M.Stages) { for (FMissionOption& O : St.Options) { O.Text = O.Text.Replace(*WasSite, *M.Site); } } }
		for (FString& Place : M.Places) { Follow(Place); } FString Group = M.Group.ToString(); if (Group.StartsWith(OldName + TEXT(" "))) { Follow(Group); M.Group = FName(*Group); } for (FMissionStage& St : M.Stages) { if (St.bOwnTarget) { Follow(St.TargetName); } }
	}
	for (FMission& M : Missions) { if (M.IsOpen() && M.Kind == EMissionKind::Ark) { RefreshArk(M); } if (M.IsOpen() && M.Kind == EMissionKind::Hand) { RefreshHand(M); } }   // (their boards have stars and worlds by name)
	if (bAny) { Dirty(); }
}

void UMissionSubsystem::Report(const FString& Text, const FLinearColor& Color, ECrewDepartment From, EReportGrade Grade)
{
	FCrewReport R; R.From = From; R.Text = Text; R.Color = Color; R.Grade = Grade;
	Reports.Add(R);
	UE_LOG(LogTemp, Log, TEXT("Missions: %s"), *Text);
}

FString UMissionSubsystem::StandingTitle() const
{
	if (Standing >= 200) { return TEXT("the fleet's finest"); }
	if (Standing >= 120) { return TEXT("highly regarded"); }
	if (Standing >= 60) { return TEXT("well regarded"); }
	if (Standing >= 20) { return TEXT("in good standing"); }
	if (Standing >= -10) { return TEXT("unremarked"); }
	if (Standing >= -40) { return TEXT("under a cloud"); }
	return TEXT("facing a board of inquiry");
}

int32 UMissionSubsystem::Unread() const { int32 N = 0; for (const FStarfleetMessage& M : Inbox) { if (!M.bRead) { ++N; } } return N; }
void UMissionSubsystem::MarkRead(int32 i) { if (Inbox.IsValidIndex(i) && !Inbox[i].bRead) { Inbox[i].bRead = true; Dirty(); } }

const FMission* UMissionSubsystem::Find(int32 Id) const { for (const FMission& M : Missions) { if (M.Id == Id) { return &M; } } return nullptr; }
TArray<const FMission*> UMissionSubsystem::Open() const { TArray<const FMission*> Out; for (const FMission& M : Missions) { if (M.IsOpen()) { Out.Add(&M); } } return Out; }
TArray<const FMission*> UMissionSubsystem::Active() const { TArray<const FMission*> Out; for (const FMission& M : Missions) { if (M.State == EMissionState::Active) { Out.Add(&M); } } return Out; }

const FMission* UMissionSubsystem::Objective() const
{
	const FMission* Best = nullptr;
	for (const FMission& M : Missions) { if (M.State == EMissionState::Active && (!Best || M.DeadlineStardate < Best->DeadlineStardate)) { Best = &M; } }
	return Best;
}

void UMissionSubsystem::PutCoreOut(double ForHours)
{
	const double Until = Hours() + ForHours;
	if (Until >= DriveColdUntilHours) { DriveColdUntilHours = Until; DriveColdForHours = ForHours; }
}

// ---- the ship's tick ----

void UMissionSubsystem::AdvanceSeconds(float Seconds, const FMissionShipState& Ship, float RealSeconds)
{
	if (RealSeconds < 0.f) { RealSeconds = Seconds; }
	// (The first look after a load is not the drive being engaged.)
	const bool bFirstLook = LastClockHours < 0.0;
	const bool bWasAtWarp = bFirstLook ? Ship.bAtWarp : Last.bAtWarp;
	Last = Ship;
	if (UFleetSubsystem* F = Fleet())
	{
		F->AdvanceSeconds(Seconds, Ship, RealSeconds);
		TArray<FFleetRequest> Q; F->DrainRequests(Q);
		// (No call reaches a ship held in a loop in time, any more than Starfleet's orders do: she could not answer it.)
		const bool bHeld = IsHeldInTime();
		for (const FFleetRequest& R : Q) { int32 Calls = 0; for (const FMission& M : Missions) { if (M.IsOpen() && M.Kind == EMissionKind::Support) { ++Calls; } } if (Calls < 2 && !bHeld) { IssueFleetMission(R); } }
		TArray<FCrewReport> Rep; F->DrainReports(Rep); Reports.Append(Rep);
		if (!bHeld) { OfferAssists(); }
	}
	const double H = Hours();
	// The shared clock went back: the schedules keep their distance to now.
	if (LastClockHours >= 0.0 && H < LastClockHours)
	{
		const double Back = LastClockHours - H; NextOrdersHours -= Back; NextEventHours -= Back; TrustAgainHours -= Back;
		for (FMission& M : Missions) { if (M.FollowAtHours > 0.0) { M.FollowAtHours = FMath::Max(M.FollowAtHours - Back, 1.0e-3); } }
		for (FMission& M : Missions) { if (M.Kind == EMissionKind::StarStorm || M.Kind == EMissionKind::Inquest || M.Kind == EMissionKind::Sentry || M.Kind == EMissionKind::Ark || M.Kind == EMissionKind::Hand) { M.DeadlineStardate -= Back / 24.0; } if (M.Kind == EMissionKind::Ark) { M.OfferedStardate -= Back / 24.0; } }   // (a storm, or a salvager, is as many hours off as it was; and people can keep warm as long)
		if (UWorld* W = GetWorld()) { for (TActorIterator<APlanetBody> It(W); It; ++It) { It->SendStorm(FWorldStorm()); } }   // (and those that have gone by are not to come again)
		DriveColdUntilHours -= Back;
	}
	if (LastClockHours >= 0.0 && H > LastClockHours) { KeepDays(H - LastClockHours, Ship); }
	LastClockHours = H;
	// (A clock begun again between sessions does not lengthen the relighting of a cold core.)
	DriveColdUntilHours = FMath::Min(DriveColdUntilHours, H + (DriveColdForHours > 0.0 ? DriveColdForHours : 12.0));
	if (DriveColdUntilHours != 0.0 && H >= DriveColdUntilHours) { DriveColdUntilHours = 0.0; DriveColdForHours = 0.0; Dirty(); }   // (lit: and no clock begun again puts it out)
	// (Nor does it put off word of a world she went away from: that comes within what its lamp had left.)
	for (FMission& M : Missions) { if (M.FollowAtHours > 0.0) { M.FollowAtHours = FMath::Min(M.FollowAtHours, H + FMath::Max(M.HoursLeft, 1.0)); } }
	if (NextOrdersHours <= 0.0) { NextOrdersHours = H + Rng.FRandRange(2.0, 5.0); }
	if (NextEventHours <= 0.0) { NextEventHours = H + Rng.FRandRange(0.5, 1.5); }
	// Starfleet's orders come over subspace every several ship's hours while fewer than two of theirs are open.
	if (H >= NextOrdersHours)
	{
		NextOrdersHours = H + Rng.FRandRange(6.0, 14.0);
		int32 Theirs = 0; for (const FMission& M : Missions) { if (M.IsOpen() && M.Source == EMissionSource::Starfleet) { ++Theirs; } }
		// (No subspace reaches a ship held in a loop in time: the orders wait for her.)
		// (Nor is a ship sent anywhere that cannot get there.)
		if (Theirs < 2 && !IsHeldInTime() && !Ship.bCrippled && !bDevQuiet) { IssueOrders(); }
	}
	// A starbase's board, once per arrival.
	if (Ship.bAlongside && !Ship.StationName.IsEmpty() && Ship.StationName != BoardPostedAt && !IsHeldInTime()) { BoardPostedAt = Ship.StationName; PostBoard(Ship.StationName); }
	else if (!Ship.bAlongside) { BoardPostedAt.Empty(); }
	// Space: something happens now and then while under way and not already dealing with one.
	if (H >= NextEventHours)
	{
		int32 Events = 0; for (const FMission& M : Missions) { if (IsInHand(M)) { ++Events; } }
		const bool bCame = !Ship.bAlongside && !Ship.bUnderFire && !Ship.bAtWarp && Events == 0 && !bDevQuiet && RollEvent();
		NextEventHours = H + (bCame ? Rng.FRandRange(4.0, 8.0) : Rng.FRandRange(1.0, 3.0));
	}
	TellTrust();
	// (What came of something days ago. Held in a loop in time she hears of it when she is out.)
	for (FMission& M : Missions) { if (M.Telling >= 0 && !M.IsOpen() && M.FollowAtHours > 0.0 && H >= M.FollowAtHours && !IsHeldInTime()) { EverydayFollows(M); } }
	// A cold core does not answer the helm (the ship lets the drive go): Engineering says how long yet.
	if (Ship.bAtWarp && !bWasAtWarp && IsDriveCold()) { Report(FString::Printf(TEXT("The core is cold, Captain: %.0f hours yet before she will go to warp."), FMath::Max(DriveColdHoursLeft(), 1.0)), FLinearColor(1.f, 0.75f, 0.5f), ECrewDepartment::Engineering); }
	// A loop in time comes round the moment the ship runs for it at warp. (Its hours are spent by what is done in
	// them, in Act, and never by the clock; the date the board shows is the one they would run out on.)
	for (FMission& M : Missions)
	{
		if (M.State != EMissionState::Active || M.Kind != EMissionKind::TimeLoop) { continue; }
		if (Ship.bAtWarp && !bWasAtWarp) { ComeRound(M, TEXT("The ship runs for clear space at warp, and every heading bends back into the fold.")); }
		if (M.State == EMissionState::Active) { M.DeadlineStardate = Stardate() + M.HoursLeft / 24.0; }
	}
	// (Taken up again she is moored at a station, or in one: what goes with her waits till she is out, and is not put down on top of it.)
	const auto HasRoom = [this, &Ship]()
	{
		UWorld* W = Ship.bAlongside ? nullptr : GetWorld(); if (!W) { return false; }
		for (TActorIterator<ASpaceStation> It(W); It; ++It) { if (FVector::Dist(It->GetActorLocation(), Ship.Location) < 1.0e7) { return false; } }
		return true;
	};
	// A leviathan alongside is left astern by a ship that goes to warp (a cold core does not go), or down into a
	// world's air, or to ground. Otherwise it waits on the captain: its hours are spent by what is done under it,
	// and its body is put back in the world where a load, or a world not yet ready, left it without one.
	for (FMission& M : Missions)
	{
		if (M.State != EMissionState::Active || M.Kind != EMissionKind::Leviathan) { continue; }
		if (!bFirstLook && ((Ship.bAtWarp && !IsDriveCold()) || !Ship.bClearSpace)) { M.Exit = TEXT("Slipped"); LeaveLeviathan(M); continue; }
		M.DeadlineStardate = Stardate() + M.HoursLeft / 24.0;
		if (GetWorld() && !ALeviathan::FindByMission(GetWorld(), M.Id) && HasRoom()) { SpawnLeviathan(M); }
	}
	// A world under glass is left by a ship that goes to warp, or a long way off: it stands where it is. Its hours too
	// are spent by what is done and not by the clock; but of one she has gone away from, the end is known when it comes.
	GlassLookSeconds -= RealSeconds;
	const bool bLook = GlassLookSeconds <= 0.f;
	if (bLook) { GlassLookSeconds = 1.f; }
	if (bLook)
	{
		// A ship that something is about may have gone, and not waited to say so.
		TArray<int32> Gone;
		if (GetWorld()) { for (const TPair<int32, TWeakObjectPtr<ASpaceVessel>>& Hull : EventHulls) { const ASpaceVessel* Her = Hull.Value.Get(); const AProceduralStarship* Under = Cast<AProceduralStarship>(Her); if (!Her || (Under && !Her->IsDying() && Under->IsAway())) { Gone.Add(Hull.Key); } } }
		for (const int32 Id : Gone) { for (FMission& M : Missions) { if (M.Id == Id && M.IsOpen()) { HullGone(M, EHullGone::Left); } } }
		WarnOfDeadlines();
	}
	for (FMission& M : Missions)
	{
		if (M.Kind != EMissionKind::GlassWorld) { continue; }
		// (No word from astern reaches a ship held in a fold: it is waiting for her when she is out.)
		if (!M.IsOpen()) { if (M.FollowAtHours > 0.0 && H >= M.FollowAtHours && !IsHeldInTime()) { GlassFollows(M); } continue; }
		if (M.State != EMissionState::Active) { continue; }
		AGlassWorld* Body = AGlassWorld::FindByMission(GetWorld(), M.Id);
		// (At warp once she is out of reach of it: a drive engaged with her nose to the glass is stopped by it, as by any
		// world, and she has gone nowhere.)
		if (!bFirstLook && ((Ship.bAtWarp && !IsDriveCold() && (!Body || !Body->InReachOf(Ship.Location))) || (Body && Body->IsLeftBy(Ship.Location)))) { EndGlass(M, TEXT("Left")); continue; }
		M.DeadlineStardate = Stardate() + M.HoursLeft / 24.0;
		if (GetWorld() && !Body) { SpawnGlass(M); }
		// Going out of hail of it at impulse, she is told what going on will be taken for.
		const bool bAstray = Body && Body->IsAtRest() && !Body->InReachOf(Ship.Location);
		if (bAstray && !Body->bToldAstray) { Report(TEXT("We are out of hail of the glass, Captain. Nothing is lost by it yet; but a million kilometres off, we shall have left them to it."), FLinearColor(1.f, 0.85f, 0.5f), ECrewDepartment::Helm); }
		if (Body) { Body->bToldAstray = bAstray; }
		// The board says who would be put down, and whether the core is lit: the crew and the hours change those too.
		if (bLook)
		{
			const FString Text = GlassText(M);
			if (M.Stages.Num() > 0 && !M.Stages[0].Text.Equals(Text, ESearchCase::CaseSensitive)) { M.Stages[0].Text = Text; Dirty(); }
		}
	}
	// The hour one of the ship's own boats came back from goes with her wherever she goes, until she is clear of it at
	// warp, or down in a world's air. (What her orders were worth to the ship astern is known when that hour is past.)
	for (FMission& M : Missions)
	{
		if (M.Kind != EMissionKind::LostBoat) { continue; }
		if (!M.IsOpen()) { if (M.FollowAtHours > 0.0 && H >= M.FollowAtHours && !IsHeldInTime()) { BoatFollows(M); } continue; }
		if (M.State != EMissionState::Active) { continue; }
		if (!bFirstLook && ((Ship.bAtWarp && !IsDriveCold()) || !Ship.bClearSpace)) { EndBoat(M, TEXT("Left")); continue; }
		M.DeadlineStardate = Stardate() + M.HoursLeft / 24.0;
		if (GetWorld() && !ALostBoat::FindByMission(GetWorld(), M.Id) && HasRoom()) { SpawnBoat(M); }
	}
	// The court goes where she goes too, and does not rise till it has judged.
	for (FMission& M : Missions)
	{
		if (M.Kind != EMissionKind::Assize || M.State != EMissionState::Active) { continue; }
		M.DeadlineStardate = Stardate() + M.HoursLeft / 24.0;
		if (GetWorld() && !AAssizeBench::FindByMission(GetWorld(), M.Id) && HasRoom()) { SpawnBench(M); }
		if (bLook && M.Stages.Num() > 0) { if (!M.Stages[0].Text.Equals(AssizeText(M), ESearchCase::CaseSensitive)) { RefreshAssize(M); Dirty(); } }   // (who would be its judge: the crew change that; and a deed goes by the name its star has now)
	}
	// A storm off a star comes by the calendar, whatever is done in the meantime and wherever she is.
	for (int32 i = 0; i < Missions.Num(); ++i)
	{
		FMission& M = Missions[i];
		if (M.Kind != EMissionKind::StarStorm || M.State != EMissionState::Active) { continue; }
		const int32 Was = FMath::FloorToInt(M.HoursLeft + 0.01);
		// (By the hour the world has it, the part of one that is past with it: the stardate counts whole ones.)
		const double Past = Roster() ? Roster()->GetExactHours() - Roster()->GetHours() : 0.0;
		// (A calendar begun again between sessions does not put it off: it is as many hours off as it was. One the star itself threw
		// off comes at its own hour, though, and the calendar may have been put back a day by a crew last written down then.)
		const double Off = (M.DeadlineStardate - Stardate()) * 24.0 - Past;
		if (M.PassHours > 0.0 && Off > M.HoursLeft + (M.Marks.Contains(TEXT("StarsOwn")) ? 48.0 : 1.0)) { M.DeadlineStardate = Stardate() + (FMath::Min(M.HoursLeft, M.PassHours) + Past) / 24.0; Dirty(); }
		M.HoursLeft = FMath::Max((M.DeadlineStardate - Stardate()) * 24.0 - Past, 0.0);
		if (M.HoursLeft <= 1.0e-3) { StormOver(M); ActSaid.Empty(); continue; }
		if (Was != FMath::FloorToInt(M.HoursLeft + 0.01) && M.Stages.Num() > 0) { M.Stages[0].Text = StormText(M); Dirty(); }
	}
	if (bLook) { KeepStorms(); }
	// (Before the calendars turn up, whose they are is looked up, a star at a time.)
	LookUpSeconds -= RealSeconds;
	if (bLook && LookUpSeconds <= 0.f && !Ship.bAtWarp && !Ship.bUnderFire)
	{
		for (const FMission& M : Missions) { if (!M.IsOpen() && M.FollowAtHours > H && M.Marks.Contains(TEXT("Drawer")) && LookUpOne(FString(M.Kind == EMissionKind::Ark ? M.Site : M.TargetName))) { LookUpSeconds = LookUpEvery; break; } }
	}
	// A burned world: there are days to come and look at it, and from when she is there the hours till the salvager is, which
	// are the calendar's too. Once both are there she waits on the captain; and has the place to herself if the ship goes.
	for (int32 i = 0; i < Missions.Num(); ++i)
	{
		FMission& M = Missions[i];
		if (M.Kind != EMissionKind::Inquest) { continue; }
		if (!M.IsOpen())
		{
			const bool bStirring = M.Marks.Contains(TEXT("Stirring"));
			if (M.FollowAtHours > 0.0 && H >= M.FollowAtHours && !IsHeldInTime())
			{
				if (M.Marks.Contains(TEXT("Finding"))) { BookFollows(i); }
				else if (M.Marks.Contains(TEXT("Drawer"))) { HandComes(i); }
				else if (!bStirring) { InquestFollows(M); }
				// (There is one more on the board after that, and this one may be somewhere else by then.)
				else if (RaiseSentry(FString(M.TargetName)) >= 0) { FMission& Was = Missions[i]; Was.Marks.Remove(TEXT("Stirring")); Was.Marks.AddUnique(TEXT("Stirred")); Was.FollowAtHours = Was.HoursLeft = 0.0; Dirty(); }
			}
			// All that is to be heard of it has been, and there are people down there: in a day or three they wake something.
			else if (M.FollowAtHours <= 0.0 && !bStirring && BookTurnsUp(M)) { M.Marks.Add(TEXT("Finding")); M.HoursLeft = SlonkSentry::StirHours(M.Id + 1); M.FollowAtHours = H + M.HoursLeft; Dirty(); }
			else if (M.FollowAtHours <= 0.0 && !bStirring && HandTurnsUp(M)) { M.Marks.Add(TEXT("Drawer")); M.HoursLeft = SlonkSentry::StirHours(M.Id + 2); M.FollowAtHours = H + M.HoursLeft; Dirty(); }
			else if (M.FollowAtHours <= 0.0 && !bStirring && InquestStirs(M)) { M.Marks.Add(TEXT("Stirring")); M.HoursLeft = SlonkSentry::StirHours(M.Id); M.FollowAtHours = H + M.HoursLeft; Dirty(); }
			continue;
		}
		if (M.State != EMissionState::Active) { continue; }
		// (An engine that is tried and has nothing to run on takes her nowhere.)
		const bool bThere = IsAtTarget(M) && (!Ship.bAtWarp || IsDriveCold());
		// (Nothing saved says where the ship was: taken up again she is somewhere else, and nobody ordered her away. She has the days
		// to come back in that she had at first, and what was found is still found.)
		if (bFirstLook && !bThere && M.Marks.Contains(TEXT("Come")))
		{
			M.Marks.Remove(TEXT("Come")); M.Marks.Remove(TEXT("Here")); M.PassHours = M.HoursLeft = 0.0;
			M.ComeDays = DaysToCome(M); M.DeadlineStardate = Stardate() + M.ComeDays;
			RefreshInquest(M); Dirty();
		}
		// (Nor is one she was still on her way to any nearer for being taken up again.)
		else if (bFirstLook && !bThere && M.Source == EMissionSource::Event) { M.ComeDays = FMath::Max(M.ComeDays, DaysToCome(M)); M.DeadlineStardate = FMath::Max(M.DeadlineStardate, Stardate() + DaysToCome(M)); }
		if (!M.Marks.Contains(TEXT("Come")))
		{
			// (Nor does a calendar begun again leave it open for years.)
			if (M.Source == EMissionSource::Event) { M.DeadlineStardate = FMath::Min(M.DeadlineStardate, Stardate() + FMath::Max(M.ComeDays, SlonkInquest::DaysToCome)); }
			// (No buoy calls anybody out of a loop in time, nor does it run out on her there: what she was on her way to has lost the hours
			// spent in it, and can still be come to by a ship that goes straight on.)
			if (IsHeldInTime()) { M.DeadlineStardate = FMath::Max(M.DeadlineStardate, Stardate() + (bThere ? 1.0 / 24.0 : TravelDays(M) + 0.25)); }
			else if (bThere) { BeginInquest(M); }
			else if (Stardate() > M.DeadlineStardate)
			{
				if (InquestBegun(M)) { StripInquest(M); }
				else { Close(M, EMissionState::Expired, TEXT("nobody went to look, and the salvager has it")); }
			}
			continue;
		}
		if (!M.Marks.Contains(TEXT("Here")))
		{
			const double Past = Roster() ? Roster()->GetExactHours() - Roster()->GetHours() : 0.0;
			// (A calendar begun again between sessions does not put her off.)
			if ((M.DeadlineStardate - Stardate()) * 24.0 - Past > M.HoursLeft + 1.0) { M.DeadlineStardate = Stardate() + (M.HoursLeft + Past) / 24.0; Dirty(); }
			const int32 Was = FMath::FloorToInt(M.HoursLeft + 0.01);
			M.HoursLeft = FMath::Max((M.DeadlineStardate - Stardate()) * 24.0 - Past, 0.0);
			// (Nobody is told that she is there who is not there to be asked when they will be done.)
			if (M.HoursLeft <= 1.0e-3) { if (bThere) { SalvagerComes(M); } else { M.Marks.AddUnique(TEXT("Here")); Dirty(); } }
			else if (Was != FMath::FloorToInt(M.HoursLeft + 0.01)) { RefreshInquest(M); Dirty(); }
		}
		if (M.Marks.Contains(TEXT("Here")))
		{
			if (!bThere) { StripInquest(M); continue; }
			if (bLook && GetWorld() && !EventHulls.Contains(M.Id)) { SpawnSalvager(M); }
		}
	}
	// Something still running over a burned world: there are days to come in, and from when she is there the hours are spent by what
	// is done. It stands where it is; and going away from it is going away from whoever is under it.
	for (int32 i = 0; i < Missions.Num(); ++i)
	{
		FMission& M = Missions[i];
		if (M.Kind != EMissionKind::Sentry) { continue; }
		if (!M.IsOpen())
		{
			// (And when all is heard of that, there may be a book.)
			if (M.FollowAtHours > 0.0) { if (H >= M.FollowAtHours && !IsHeldInTime()) { if (M.Marks.Contains(TEXT("Finding"))) { BookFollows(i); } else { SentryFollows(M); } } }
			else if (BookTurnsUp(M)) { M.Marks.Add(TEXT("Finding")); M.HoursLeft = SlonkSentry::StirHours(M.Id + 1); M.FollowAtHours = H + M.HoursLeft; Dirty(); }
			continue;
		}
		if (M.State != EMissionState::Active) { continue; }
		// (An engine that is tried and has nothing to run on takes her nowhere.)
		const bool bThere = IsAtTarget(M) && (!Ship.bAtWarp || IsDriveCold());
		// (Taken up again, she is where she is found, and has gone by nothing to be there.)
		if (bFirstLook)
		{
			const bool bWas = M.Marks.Remove(TEXT("Low")) > 0, bIs = bThere && !Ship.bClearSpace && M.Marks.Contains(TEXT("Come"));
			if (bIs) { M.Marks.Add(TEXT("Low")); }
			if (bIs != bWas) { RefreshSentry(M); Dirty(); }
		}
		// (As with a burned world: taken up again she is somewhere else, and nobody ordered her away.)
		if (bFirstLook && !bThere && M.Marks.Contains(TEXT("Come")))
		{
			M.Marks.Remove(TEXT("Come")); M.PassHours = 0.0;
			M.ComeDays = DaysToCome(M); M.DeadlineStardate = Stardate() + M.ComeDays;
			RefreshSentry(M); Dirty();
		}
		else if (bFirstLook && !bThere && M.Source == EMissionSource::Event) { M.ComeDays = FMath::Max(M.ComeDays, DaysToCome(M)); M.DeadlineStardate = FMath::Max(M.DeadlineStardate, Stardate() + DaysToCome(M)); }
		if (!M.Marks.Contains(TEXT("Come")))
		{
			if (M.Source == EMissionSource::Event) { M.DeadlineStardate = FMath::Min(M.DeadlineStardate, Stardate() + FMath::Max(M.ComeDays, SlonkSentry::DaysToCome)); }
			if (IsHeldInTime()) { M.DeadlineStardate = FMath::Max(M.DeadlineStardate, Stardate() + (bThere ? 1.0 / 24.0 : TravelDays(M) + 0.25)); }
			else if (bThere) { BeginSentry(M); }
			else if (Stardate() > M.DeadlineStardate) { LeaveSentry(M); }
			continue;
		}
		if (!bThere) { LeaveSentry(M); continue; }
		// (With nobody under it there is no hour it has to be done by.)
		M.DeadlineStardate = Stardate() + (M.PassHours > 0.0 ? M.HoursLeft / 24.0 : 1.0);
		const bool bLow = !Ship.bClearSpace;
		if (bLow != M.Marks.Contains(TEXT("Low"))) { if (bLow) { M.Marks.Add(TEXT("Low")); } else { M.Marks.Remove(TEXT("Low")); } SentryPasses(M, !bLow); }
		if (bLook && GetWorld() && !ASentry::FindByMission(GetWorld(), M.Id)) { SpawnSentry(M); }
	}
	// Those who got away: the days since the book was opened, and the stars that she comes to; and, found, whether she is still by them.
	for (int32 i = 0; i < Missions.Num(); ++i)
	{
		FMission& M = Missions[i];
		if (M.Kind != EMissionKind::Ark) { continue; }
		if (!M.IsOpen())
		{
			// (And when all is heard of them, there may be somebody to ask why.)
			if (M.FollowAtHours > 0.0) { if (H >= M.FollowAtHours && !IsHeldInTime()) { if (M.Marks.Contains(TEXT("Drawer"))) { HandComes(i); } else { ArkFollows(M); } } }
			else if (HandTurnsUp(M)) { M.Marks.Add(TEXT("Drawer")); M.HoursLeft = SlonkSentry::StirHours(M.Id + 2); M.FollowAtHours = H + M.HoursLeft; Dirty(); }
			continue;
		}
		if (M.State == EMissionState::Active) { AdvanceArk(M, Ship, bFirstLook, bLook); }
	}
	// Those who burned a world: the days till the calendars are sold, and the worlds that she comes to; and their lamps, on the night.
	for (int32 i = 0; i < Missions.Num(); ++i)
	{
		FMission& M = Missions[i];
		if (M.Kind != EMissionKind::Hand) { continue; }
		if (!M.IsOpen()) { if (M.FollowAtHours > 0.0 && H >= M.FollowAtHours && !IsHeldInTime()) { HandFollows(M); } continue; }
		if (M.State == EMissionState::Active) { AdvanceHand(M, Ship, bLook); }
	}
	if (HushAge >= 0.f)
	{
		HushAge += RealSeconds; if (HushAge > 130.f) { HushAge = -1.f; }
		if (APlanetBody* P = Hushed.Get()) { P->SetLightsLeft(FMath::Min(HushLeaves(), HushStorm)); }   // (a storm may have some of them out as well)
	}
	Expire();
	if (bSaveWanted) { SaveDelaySeconds -= RealSeconds; if (SaveDelaySeconds <= 0.f) { Save(); } }
}

bool UMissionSubsystem::IsHeldInTime() const
{
	for (const FMission& M : Missions) { if (M.State == EMissionState::Active && M.Kind == EMissionKind::TimeLoop) { return true; } }
	return false;
}

bool UMissionSubsystem::IsCompanyAlongside() const
{
	for (const FMission& M : Missions) { if (M.State == EMissionState::Active && M.Kind == EMissionKind::Leviathan) { return true; } }
	return false;
}

bool UMissionSubsystem::IsOffGlassWorld() const
{
	for (const FMission& M : Missions) { if (M.State == EMissionState::Active && M.Kind == EMissionKind::GlassWorld && IsAtTarget(M)) { return true; } }
	return false;
}

bool UMissionSubsystem::IsHourComing() const
{
	for (const FMission& M : Missions) { if (M.State == EMissionState::Active && M.Kind == EMissionKind::LostBoat) { return true; } }
	return false;
}

bool UMissionSubsystem::IsBeforeTheBench() const
{
	for (const FMission& M : Missions) { if (M.State == EMissionState::Active && M.Kind == EMissionKind::Assize) { return true; } }
	return false;
}

bool UMissionSubsystem::IsStormComing() const
{
	for (const FMission& M : Missions) { if (M.State == EMissionState::Active && M.Kind == EMissionKind::StarStorm && IsAtTarget(M)) { return true; } }
	return false;
}

bool UMissionSubsystem::IsAtInquest() const
{
	for (const FMission& M : Missions) { if (M.State == EMissionState::Active && M.Kind == EMissionKind::Inquest && M.Marks.Contains(TEXT("Come")) && IsAtTarget(M)) { return true; } }
	return false;
}

bool UMissionSubsystem::IsAtSentry() const
{
	for (const FMission& M : Missions) { if (M.State == EMissionState::Active && M.Kind == EMissionKind::Sentry && M.Marks.Contains(TEXT("Come")) && IsAtTarget(M)) { return true; } }
	return false;
}

bool UMissionSubsystem::IsAtArk() const
{
	for (const FMission& M : Missions) { if (M.State == EMissionState::Active && M.Kind == EMissionKind::Ark && M.Stage > 0 && M.Marks.Contains(TEXT("Come")) && IsAtTarget(M)) { return true; } }
	return false;
}

bool UMissionSubsystem::IsArkBy(const FString& Star) const
{
	for (const FMission& M : Missions)
	{
		if (M.State != EMissionState::Active || M.Kind != EMissionKind::Ark || M.Stage != 0) { continue; }
		const TArray<FArkStar> Sky = ArkSky(M); const int32 At = SlonkArk::Taken(M.Gauges).Star;
		if (Sky.IsValidIndex(At) && Sky[At].Name == Star) { return true; }
	}
	return false;
}

bool UMissionSubsystem::IsHandAt(const FString& Star) const
{
	for (const FMission& M : Missions)
	{
		if (M.State != EMissionState::Active || M.Kind != EMissionKind::Hand || M.Stage > 1) { continue; }
		const FHandCase C = SlonkHand::Taken(M.Gauges);
		if (M.Places.IsValidIndex(C.Who) && StarBy(M.Places[C.Who]) == Star) { return true; }
	}
	return false;
}

double UMissionSubsystem::PassHoursLeft(const FMission& M) const
{
	return M.State == EMissionState::Active && Budgeted(M) ? FMath::Max(M.HoursLeft, 0.0) : 0.0;
}

void UMissionSubsystem::BeginPass(FMission& M)
{
	// The pass has its hours again: the deadline the board and the HUD show is the pass's own.
	M.HoursLeft = M.PassHours;
	M.DeadlineStardate = Stardate() + M.PassHours / 24.0;
}

bool UMissionSubsystem::HasHoursFor(const FMission& M, const FMissionOption& O) const
{
	// (The court's last sitting is for a deed, or for the court's own: not for the stone, nor for saying which it is.)
	if (M.Kind == EMissionKind::Assize && (O.Does == FName(TEXT("Rests")) || O.Does == FName(TEXT("Stone")))) { return PassHoursLeft(M) > 1.5; }
	// (Those with so many hours of air cannot wait for what takes longer.)
	if (M.Telling >= 0 && M.Source == EMissionSource::Event && M.Stage == 0 && SlonkEveryday::HoursFor(M.Kind, M.Telling) < 24.f) { return (M.DeadlineStardate - Stardate()) * 24.0 + 0.5 >= O.Hours; }
	return O.Hours <= 0.f || !Budgeted(M) || PassHoursLeft(M) + 1.0e-3 >= O.Hours;
}

void UMissionSubsystem::ComeRound(FMission& M, const FString& How)
{
	// What the pass learned it keeps; what it made ready is undone.
	M.Readied.Reset();
	++M.Pass; M.Stage = 0;
	if (!How.IsEmpty()) { M.Log.Add(FString::Printf(TEXT("%.1f  %s"), Stardate(), *How)); }
	// Twelve passes and no way found: nobody aboard is keeping a watch any longer, and a ship nobody is working is
	// drift to the lock. Out, with nothing to show for it but the science, and the core gone cold of itself. (No crew
	// is held for good, whatever its checks.)
	if (M.Pass >= 12)
	{
		M.Exit = TEXT("Worn"); M.Standing = 0;
		PutCoreOut(12.0);
		CompleteOutside(M, TEXT("let go, worn out"), TEXT("After twelve passes of the one watch nobody aboard is keeping it. The core gutters untended, and the fold closes on a ship too still to hold: drift, to the lock, and drift goes free."));
		if (UCrewRosterSubsystem* R = Roster()) { FCrewExperience E; E.Tag = TEXT("Time.Freed"); E.Intensity = 0.3f; E.Text = TEXT("Out of the fold in time, with nothing done to get out"); R->Experience(E); }
		return;
	}
	M.Log.Add(FString::Printf(TEXT("%.1f  The fold closes on the ship. Then it is the forenoon watch again: pass %d."), Stardate(), M.Pass + 1));
	BeginPass(M);
	if (M.Stages.Num() > 0) { M.Stages[0].Text = LoopWatchText(M); }
	// The same report in the same words, every pass; and what the passes have left, after it.
	Report(FString::Printf(TEXT("%s It is on the mission board, Captain."), *M.Brief), FLinearColor(1.f, 0.85f, 0.5f), ECrewDepartment::Science);
	if (!M.Marks.Contains(TEXT("Echoes"))) { Report(TEXT("Captain, sickbay has had three of the crew in this watch, each sure of what would be said before it was said."), FLinearColor(0.75f, 0.9f, 1.f), ECrewDepartment::Medical); }
	// Nobody remembers, and everybody is the wearier for it.
	if (UCrewRosterSubsystem* R = Roster()) { FCrewExperience E; E.Tag = TEXT("Time.Loop"); E.Intensity = 0.3f; E.Text = TEXT("A watch that felt lived before"); R->Experience(E); }
	Dirty();
}

void UMissionSubsystem::LeaveFold(FMission& M, const FMissionOption& O)
{
	// Out of the fold: what follows is the way out's own.
	UCrewRosterSubsystem* R = Roster();
	auto Felt = [R](const TCHAR* Tag, float Intensity, const FString& Text) { if (R) { FCrewExperience E; E.Tag = Tag; E.Intensity = Intensity; E.Text = Text; R->Experience(E); } };
	const FLinearColor Good(0.6f, 1.f, 0.6f), Grave(1.f, 0.75f, 0.5f);
	const int32 Passes = M.Pass + 1;
	if (M.Exit == FName(TEXT("Answered")))
	{
		// The road knows the ship: Science will know the next lock at sight.
		Legacy.AddUnique(TEXT("Lock.Answered"));
		Report(FString::Printf(TEXT("The lock stands open astern, Captain, and our mark is on the stone with the others. %d passes of the one watch, by what it left in the log."), Passes), Good, ECrewDepartment::Science);
		Felt(TEXT("Time.Freed"), 0.6f, TEXT("Through the lock on the old road, by its own leave"));
	}
	else if (M.Exit == FName(TEXT("Cold")))
	{
		// Dead metal goes free, and is twelve hours in the relighting: no warp until then.
		PutCoreOut(12.0);
		Report(FString::Printf(TEXT("We are through, Captain, and dark: %d passes of the one watch behind us. A cold core is twelve hours in the lighting; she has impulse, and nothing more, until then."), Passes), Grave, ECrewDepartment::Engineering);
		Felt(TEXT("Time.Freed"), 0.5f, TEXT("Out of the fold in time: the watch ended at last"));
	}
	else if (M.Exit == FName(TEXT("Broken")))
	{
		// The fold lets go all at once: she takes it on her shields and her frame, the less for being rigged for it;
		// and the road remembers.
		Legacy.AddUnique(TEXT("Lock.Broken"));
		const bool bBraced = M.Readied.Contains(TEXT("Braced"));
		// (The ship's own model of a blow with no place to it: something breaks, and people are hurt.)
		if (AStarshipPawn* Ship = CrewedShip()) { if (Ship->Systems) { const float Blow = bBraced ? 25.f : 70.f; Ship->Systems->OnHit(Blow, Blow); } }
		Report(M.Marks.Contains(TEXT("Anchor")) ? TEXT("The stone is dust, Captain. Whatever road it kept has no gate here now; and what else of its makers' was listening, we cannot say.")
			: TEXT("There is worked stone in the dust, Captain: carved, every piece of it, and older than anything in the catalogue. Whatever that was, somebody made it; and it was working until we came."), Grave, ECrewDepartment::Science);
		Felt(TEXT("Relic.Broken"), 0.6f, TEXT("The only working thing of a vanished people's, and we broke it to get by"));
		Felt(TEXT("Time.Freed"), 0.3f, TEXT("Out of the fold in time"));
	}
	else if (M.Exit == FName(TEXT("Thrown")))
	{
		// Carried through the closing: no hour of the ship's own spent, and the stars days on.
		const int32 Days = LockDaysThrown(M);
		if (R) { R->SkipDays(Days); }
		M.ClosedStardate = Stardate();   // (closed where she came out: the next fold keeps its ten days from there)
		Legacy.AddUnique(TEXT("Lock.Ridden"));
		Report(FString::Printf(TEXT("We are clear of it, Captain. By the pulsars it is stardate %.1f: %d days gone between one breath and the next, and everything we were due for with them."), Stardate(), Days), Grave, ECrewDepartment::Science);
		Felt(TEXT("Time.Lost"), 0.6f, FString::Printf(TEXT("%d days gone that nobody aboard lived"), Days));
		Save();   // (with the roster's own save of the days: the two files do not disagree about them)
	}
	Dirty();
}

void UMissionSubsystem::SpawnLeviathan(FMission& M)
{
	// Its body, on the beam of the ship whose people these are (none in a test, or before the world has her).
	UWorld* W = GetWorld();
	AStarshipPawn* Ship = W ? CrewedShip() : nullptr;
	if (!Ship || M.Site.IsEmpty()) { return; }
	ALeviathan::Spawn(W, Ship, M.Site, M.Id, M.HoursLeft);
}

void UMissionSubsystem::LeviathanOutcome(int32 MissionId, ELeviathanOutcome Outcome)
{
	FMission* MP = nullptr; for (FMission& Each : Missions) { if (Each.Id == MissionId && Each.Kind == EMissionKind::Leviathan && Each.State == EMissionState::Active) { MP = &Each; } }
	if (!MP) { return; }
	FMission& M = *MP;
	if (Outcome == ELeviathanOutcome::Struck)
	{
		// The first shot into it, the once (a body put back after a load has been fired on already): it does not
		// turn, it comes on; and it is held against her as a thing misread is.
		if (M.Marks.Contains(TEXT("Fired"))) { return; }
		M.Marks.Add(TEXT("Fired"));
		M.HoursLeft = FMath::Max(M.HoursLeft - 1.0, 0.0);
		M.Log.Add(FString::Printf(TEXT("%.1f  The ship fired on it. It did not turn: it came on."), Stardate()));
		if (UCrewRosterSubsystem* R = Roster()) { FCrewExperience E; E.Tag = TEXT("Beast.Harmed"); E.Intensity = 0.4f; E.Text = TEXT("The ship fired on a living thing that had done her no harm"); E.bCaptainsChoice = true; R->Experience(E); }
		Report(TEXT("It felt that, Captain. It has not turned: it has come on."), FLinearColor(1.f, 0.75f, 0.5f), ECrewDepartment::Tactical);
		if (M.Stages.Num() > 0) { M.Stages[0].Text = LeviathanText(M); }
		if (ALeviathan* Body = ALeviathan::FindByMission(GetWorld(), M.Id)) { Body->Ripple(ALeviathan::Amber()); }
		Dirty();
		return;
	}
	// Turned by her guns: no regard for it, and what it left adrift is the science (earned before the closing, which
	// pays it).
	M.Exit = TEXT("Driven"); M.Standing = 0; M.ScienceEarned += 120;
	CompleteOutside(M, TEXT("driven off"), TEXT("Plate boils off its flank. It flares white end to end, lashes once along the hull as it turns, and goes. It has left pieces of its case adrift."));
	LeaveLeviathan(M);
}

void UMissionSubsystem::LeviathanAfter(FMission& M, const FMissionOption& O, bool bSuccess)
{
	// What an act on the board costs beyond its hours, and what the creature shows for it.
	UCrewRosterSubsystem* R = Roster();
	ALeviathan* Body = ALeviathan::FindByMission(GetWorld(), M.Id);
	int32 Gift = -1; for (int32 k = 0; k < 4; ++k) { if (O.NotIfMark == LevGiftMark(k)) { Gift = k; } }
	if (Gift >= 0)
	{
		// The wrong thing given costs an hour more: of the work left, and of the stars' time.
		if (O.bWrong) { if (R) { R->LiveHours(1); } M.HoursLeft = FMath::Max(M.HoursLeft - 1.0, 0.0); }
		// What was given is gone, whether it was wanted or not (a check that failed gave nothing): the lockers' stock
		// and a strake of hull; or the core, twelve hours in the relighting from the hour it went cold.
		if (bSuccess || O.bWrong)
		{
			if (Gift == 0) { if (AStarshipPawn* Ship = CrewedShip()) { if (Ship->Systems) { Ship->Systems->Stores.SpareParts = 0.f; } Ship->HullIntegrity = FMath::Max(Ship->HullIntegrity - 35.f, 1.f); } }
			if (Gift == 1) { PutCoreOut(12.0); }
		}
		if (O.bWrong && Body) { Body->Ripple(ALeviathan::Amber()); }
	}
	else if (bSuccess && !O.GivesMark.IsNone())
	{
		// A finding; or the road's beats, for which it gives her room: three hours for the one they took.
		if (O.GivesMark == FName(TEXT("Hailed"))) { M.HoursLeft += 3.0; }
		if (Body) { Body->Ripple(ALeviathan::Pale()); }
	}
	if (M.IsOpen() && M.Stages.Num() > 0) { M.Stages[0].Text = LeviathanText(M); M.DeadlineStardate = Stardate() + M.HoursLeft / 24.0; }
}

void UMissionSubsystem::LeaveLeviathan(FMission& M)
{
	// Parted from: what follows is the way's own.
	UCrewRosterSubsystem* R = Roster();
	auto Felt = [R](const TCHAR* Tag, float Intensity, const FString& Text, bool bChoice) { if (R) { FCrewExperience E; E.Tag = Tag; E.Intensity = Intensity; E.Text = Text; E.bCaptainsChoice = bChoice; R->Experience(E); } };
	const FLinearColor Good(0.6f, 1.f, 0.6f), Grave(1.f, 0.75f, 0.5f);
	AStarshipPawn* Ship = GetWorld() ? CrewedShip() : nullptr;
	ALeviathan* Body = ALeviathan::FindByMission(GetWorld(), M.Id);
	const int32 Want = LevWant(M);
	if (M.Exit == FName(TEXT("Given")))
	{
		// The lee is a day and a night in her shadow, the tending a watch on its hide: lived at once, and every other
		// errand so much the nearer. Its kind know her for it; and what one of them was burned for is unsaid.
		if (R && Want == 2) { R->LiveHours(22); } else if (R && Want == 3) { R->LiveHours(6); }
		Legacy.AddUnique(TEXT("Leviathan.Given")); Legacy.Remove(TEXT("Leviathan.Blooded"));
		Report(TEXT("It has what it came for, Captain, and is gone down its road."), Good, ECrewDepartment::Science);
		if (Body) { Body->Depart(true); }
	}
	else if (M.Exit == FName(TEXT("Taken")))
	{
		// It takes what it came for in its own way: a hard blow by the ship's own model of one (something breaks, and
		// people are hurt); and plate it takes from her skin, quiet by leaning on her until the core is out.
		if (Ship && Ship->Systems) { Ship->Systems->OnHit(60.f, 60.f); }
		if (Ship && Want == 0) { Ship->HullIntegrity = FMath::Max(Ship->HullIntegrity - 35.f, 1.f); }
		if (Want == 1) { PutCoreOut(12.0); }
		Felt(TEXT("Beast.Struck"), 0.7f, TEXT("A leviathan took what it came for from the ship, and nobody stopped it"), false);
		Report(Want == 1 ? TEXT("It has taken what it came for and gone, Captain, and the core has gone with it: twelve hours to relight. Damage and casualties to follow.")
			: TEXT("It has taken what it came for and gone, Captain. Damage and casualties to follow."), Grave, ECrewDepartment::Engineering, EReportGrade::Urgent);
		if (Body) { Body->Lash(); Body->Depart(false); }
	}
	else if (M.Exit == FName(TEXT("Driven")))
	{
		// It strikes as it goes, the lighter blow; the crew carry what was done to it, and its kind remember.
		if (Ship && Ship->Systems) { Ship->Systems->OnHit(35.f, 35.f); }
		Legacy.AddUnique(TEXT("Leviathan.Blooded")); Legacy.Remove(TEXT("Leviathan.Given"));
		Felt(TEXT("Beast.Harmed"), 0.9f, TEXT("A living thing that had done the ship no harm, burned until it turned"), true);
		Report(TEXT("It struck us as it went, Captain. The pieces are aboard for Science."), Grave, ECrewDepartment::Tactical, EReportGrade::Urgent);
		if (Body) { Body->Lash(); Body->Depart(false); }
	}
	else if (M.Exit == FName(TEXT("Slipped")))
	{
		// Left astern: nothing settled, what was learned kept, and the same creature the next of its kind to come. The
		// third time it does not follow (so there is an end to leaving it). No regard either way, and not a mission
		// completed: the board has it as the captain's leaving.
		const bool bLast = M.Pass >= 2;
		const FString Text = bLast ? TEXT("She draws away, and this time it does not follow: it hangs astern a while, then turns back down its road with what it wanted of her unsaid.")
			: TEXT("She draws away, and it falls astern still swimming after her. What it wanted, it wants yet.");
		M.Standing = 0;
		M.Log.Add(FString::Printf(TEXT("      %s"), *Text));
		Close(M, EMissionState::Abandoned, TEXT("left astern"));
		PayScience(M, Text);
		if (!bLast) { Legacy.AddUnique(TEXT("Leviathan.Astern")); }
		Report(bLast ? TEXT("It has turned back to its road, Captain. We shall not see that one again.") : TEXT("It has not turned back to its road, Captain. It is still coming."), FLinearColor(0.75f, 0.9f, 1.f), ECrewDepartment::Helm);
		// (Its body finds the mission closed, and goes of itself.)
	}
	// (Closed where the hours lived on the way out left her: the next of its kind keeps its days from there.)
	M.ClosedStardate = Stardate();
	Dirty();
}

void UMissionSubsystem::SpawnGlass(FMission& M)
{
	// Its body, off the bow of the ship whose people these are (none in a test, or before the world has her).
	UWorld* W = GetWorld();
	AStarshipPawn* Ship = W ? CrewedShip() : nullptr;
	if (!Ship || !AGlassWorld::Spawn(W, Ship, M.TargetName, M.Id, M.Secret)) { return; }
	RefreshGlass(M, true);
}

void UMissionSubsystem::RefreshGlass(FMission& M, bool bAtOnce)
{
	// The board, the date it shows, and the look of the thing, by how they stand.
	if (M.Stages.Num() > 0) { M.Stages[0].Text = GlassText(M); }
	if (M.State == EMissionState::Active) { M.DeadlineStardate = Stardate() + M.HoursLeft / 24.0; }
	if (AGlassWorld* Body = AGlassWorld::FindByMission(GetWorld(), M.Id)) { Body->Show(SlonkGlass::Taken(M.Gauges), (float)(M.HoursLeft / FMath::Max(M.PassHours, 1.0)), bAtOnce); }
}

FString UMissionSubsystem::GlassText(const FMission& M) const
{
	auto Has = [&M](const TCHAR* Mark) { return M.Marks.Contains(FName(Mark)); };
	const FGlassState S = SlonkGlass::Taken(M.Gauges);
	const int32 Left = FMath::RoundToInt(FMath::Max(M.HoursLeft, 0.0));
	FString T = FString::Printf(TEXT("A century goes by under the glass to an hour out here. The lamp has %s in it, and when it goes out they go with it. As they stand, %s."), *GlassHours(Left), *GlassStands(S));
	TArray<FString> Lines;
	// What would open it, said from the start: how they stand against each part of it is the captain's to compare.
	Lines.Add(Has(TEXT("Told")) ? TEXT("The shell opens from inside: two wheels, one at each pole, turned in the same hour. They have been told, and will try it in the first century they are able to: all of them together, if they keep treaties; or, in armed camps, one house over the rest.")
		: TEXT("The shell opens from inside: two wheels, one at each pole, turned in the same hour. That wants flight and wireless, treaties that are kept, and nobody left who takes the ship for a sign or a god: they will not lay a hand to the sky while there is a power in it. And they would have to be told."));
	if (Has(TEXT("Known"))) { Lines.Add(FString::Printf(TEXT("%s, who has lived among them: \"%s\" A war from pole to pole costs them their engines, if engines are all they have, and with more than engines it would be the end of them."), M.Site.IsEmpty() ? TEXT("The officer") : *M.Site, SlonkGlass::TemperText(SlonkGlass::Temper(M.Secret)))); }
	else
	{
		Lines.Add(TEXT("One thing can be sent in an hour, and what a century makes of it is by what sort of people they are. Nobody aboard knows that yet: watch what they do with it. Whatever they learn they can turn on each other: a war from pole to pole costs them their engines, if engines are all they have, and with more than engines it would be the end of them."));
		// (Who it would be: the captain's named party's first, or the science head.)
		const FCrewMember* Who = nullptr;
		if (const UCrewRosterSubsystem* R = Roster())
		{
			FMissionOption Down; Down.Skill = ECrewSkill::Science; Down.Party = ECrewDepartment::Science;
			const TArray<int32> Party = PartyFor(M, Down); if (Party.Num() > 0) { Who = R->Find(Party[0]); }
		}
		const bool bNamed = M.Party.Num() > 0;
		const FString Goes = !Who ? FString(bNamed ? TEXT("Nobody named for it is fit to go.") : TEXT("Nobody is fit to go."))
			: FString::Printf(TEXT("It would be %s, %s."), *Who->Styled(), bNamed ? TEXT("as named") : TEXT("unless a party is named"));
		Lines.Add(FString::Printf(TEXT("An officer put down among them for one minute lives twenty months there, and comes back that much older%s. %s"),
			Has(TEXT("Marks")) ? TEXT(" and knowing them: the wheels carry the marks of the lock we answered, and we know where to set them down") : TEXT(", and knowing them if it goes well. It may go badly"), *Goes));
	}
	if (!Has(TEXT("Fed"))) { Lines.Add(TEXT("The core's whole output would buy the lamp three hours more, the once. The core would be twelve hours relighting, and they would see whose hand it came from.")); }
	// What each other way out costs, said before it is taken.
	Lines.Add(TEXT("The ship's guns would break the shell in a minute. With steam and iron, and no worse than rivals to each other, most would live through the sky coming down; with less, none would; and engines in armed camps would come out shooting. Starfleet would call it what it is."));
	Lines.Add(FString::Printf(TEXT("About %d would come away with us if they were asked, by what they take the ship for. It wants an hour. The rest would stay, and the lamp with them."), GlassWouldCome(S.Awe)));
	Lines.Add(FString::Printf(TEXT("The ship can go: by order%s, or by standing a million kilometres off. %s"), IsDriveCold() ? TEXT("") : TEXT(", at warp"),
		Has(TEXT("Sent")) ? TEXT("What they do with what she has sent them would be theirs to do alone.") : TEXT("Nothing has been sent them, and Starfleet would call that the directive kept. What is left of the lamp would be theirs to live by.")));
	if (Has(TEXT("Trimmed"))) { Lines.Add(TEXT("What was learned at the last one's opening has gone into the trim of this one's lamp: it burns an hour the longer.")); }
	if (Has(TEXT("Wary"))) { Lines.Add(TEXT("The shell is the old road's make, and shut the harder since a lock on it was broken: the lamp burns an hour the shorter.")); }
	if (Has(TEXT("Fired"))) { Lines.Add(TEXT("The ship has fired on the shell. There is no one under it who has not heard of that.")); }
	const int32 First = FMath::Max(M.Chronicle.Num() - 4, 0);
	if (First > 0) { Lines.Add(TEXT("What came of the earlier centuries is in the log below.")); }
	for (int32 k = First; k < M.Chronicle.Num(); ++k) { Lines.Add(M.Chronicle[k]); }
	for (const FString& L : Lines) { T += TEXT("\n- ") + L; }
	return T;
}

void UMissionSubsystem::GlassOutcome(int32 MissionId, EGlassOutcome Outcome)
{
	FMission* MP = nullptr; for (FMission& Each : Missions) { if (Each.Id == MissionId && Each.Kind == EMissionKind::GlassWorld && Each.State == EMissionState::Active) { MP = &Each; } }
	if (!MP) { return; }
	FMission& M = *MP;
	if (Outcome == EGlassOutcome::Broken) { ActSaid.Empty(); BreakGlass(M); ActSaid.Empty(); return; }
	// The first shot into it, the once: it rings for a year of theirs, and there is no explaining it away.
	if (M.Marks.Contains(TEXT("Fired"))) { return; }
	M.Marks.Add(TEXT("Fired")); M.Marks.AddUnique(TEXT("Sent"));
	FGlassState S = SlonkGlass::Taken(M.Gauges);
	S.Awe = FMath::Min(S.Awe + 1, SlonkGlass::MaxAwe); SlonkGlass::Keep(S, M.Gauges);
	M.Log.Add(FString::Printf(TEXT("%.1f  The ship fired on the shell. It rang, and it held."), Stardate()));
	if (UCrewRosterSubsystem* R = Roster()) { FCrewExperience E; E.Tag = TEXT("World.Broken"); E.Intensity = 0.4f; E.Group = M.Group; E.Text = TEXT("The ship fired on a roof with a world of people under it"); E.bCaptainsChoice = true; R->Experience(E); }
	Report(TEXT("The shell rang like a bell, Captain, and held. Under it that will have gone on for a year."), FLinearColor(1.f, 0.75f, 0.5f), ECrewDepartment::Science);
	RefreshGlass(M);
	Dirty();
}

void UMissionSubsystem::GlassAfter(FMission& M, const FMissionOption& O, bool bSuccess)
{
	// What an act comes to by the rules of the kind. (What is to be said of it goes after the option's own words.)
	UCrewRosterSubsystem* R = Roster();
	auto Say = [&](const FString& Text) { ActSaid += (ActSaid.IsEmpty() ? TEXT("") : TEXT(" ")) + Text; M.Log.Add(TEXT("      ") + Text); };
	if (O.Does == FName(TEXT("Break"))) { BreakGlass(M); return; }
	if (O.Does == FName(TEXT("Leave"))) { EndGlass(M, TEXT("Left")); return; }
	if (O.Does == FName(TEXT("Officer")))
	{
		// Twenty months lived in the ship's minute, whatever came of them.
		M.Marks.AddUnique(TEXT("Sent"));
		const FCrewMember* Who = R ? R->Find(ActLead) : nullptr;
		if (Who)
		{
			if (bSuccess) { M.Site = Who->Styled(); }
			// (One of those named for the work, if any were, has been and is let off the rest of it: the others are still named.
			// With nobody else named the work is the departments' again, and their heads', of whom this may be one.)
			const bool bLetOff = M.Party.Remove(ActLead) > 0 && M.Party.Num() > 0;
			Say(FString::Printf(TEXT("%s was gone a minute, and is twenty months older%s."), *Who->Styled(), bLetOff ? TEXT(", and is let off the rest of the work") : TEXT("")));
			R->LiveApart(ActLead, 20, FString::Printf(TEXT("under the glass%s"), M.Group.IsNone() ? TEXT("") : *FString::Printf(TEXT(", among the %s"), *M.Group.ToString())), bSuccess ? ECrewSkill::Diplomacy : ECrewSkill::Security);
		}
		RefreshGlass(M);
		return;
	}
	FGlassState S = SlonkGlass::Taken(M.Gauges);
	const EGlassTemper Temper = SlonkGlass::Temper(M.Secret);
	if (O.Does == FName(TEXT("Few")))
	{
		M.Marks.AddUnique(TEXT("Sent"));
		if (bSuccess) { M.People = GlassWouldCome(S.Awe); Say(FString::Printf(TEXT("%.0f of them are aboard, and the pads are cold. Nobody else is coming."), M.People)); EndGlass(M, TEXT("Few")); return; }
	}
	// An hour of the ship's work is a century of theirs, whatever it was spent on.
	const EGlassSend Send = GlassSendOf(O.Does) == EGlassSend::None ? EGlassSend::Quiet : GlassSendOf(O.Does);
	if (Send != EGlassSend::Quiet) { M.Marks.AddUnique(TEXT("Sent")); }
	if (Send == EGlassSend::Lamp && bSuccess) { M.HoursLeft += SlonkGlass::FedHours; PutCoreOut(12.0); }
	FString Account;
	const EGlassTurn Turn = SlonkGlass::Century(Temper, S, Send, bSuccess, &Account);
	SlonkGlass::Keep(S, M.Gauges);
	Say(Account);
	// (The board's record of it: what was sent, what they made of it, and how it left them. A sending that went in
	// ragged is put down as that.)
	const FString Sent = bSuccess ? FString(SlonkGlass::SendText(Send)) : FString(TEXT("nothing that reached them"));
	M.Chronicle.Add(FString::Printf(TEXT("The %s century, %s. %s After it %s."), GlassHour(S.Centuries), *Sent, *Account, *GlassStands(S)));
	M.Log.Add(FString::Printf(TEXT("      After the %s century %s."), GlassHour(S.Centuries), *GlassStands(S)));
	RefreshGlass(M);
	if (Turn == EGlassTurn::War)
	{
		if (AGlassWorld* Body = AGlassWorld::FindByMission(GetWorld(), M.Id)) { Body->Burn(); }
		if (R) { FCrewExperience E; E.Tag = TEXT("World.Lost"); E.Intensity = 0.4f; E.Group = M.Group; E.Text = TEXT("A war under the glass, watched from the bridge like weather"); R->Experience(E); }
	}
	else if (Turn == EGlassTurn::Opened) { EndGlass(M, TEXT("Opened")); return; }
	else if (Turn == EGlassTurn::Armed) { EndGlass(M, TEXT("Armed")); return; }
	else if (Turn == EGlassTurn::Burned) { EndGlass(M, TEXT("Burned")); return; }
	if (M.HoursLeft < 0.5) { EndGlass(M, TEXT("Dark")); return; }
	if (O.Does == FName(TEXT("Lamp")) && bSuccess) { Report(TEXT("The lamp has three hours more in it, Captain, and the core has gone cold: twelve hours to relight."), FLinearColor(1.f, 0.75f, 0.5f), ECrewDepartment::Engineering); }
}

void UMissionSubsystem::BreakGlass(FMission& M)
{
	// From outside, by the order on the board or by her own guns: what comes of it is by what they are when it goes.
	M.Marks.AddUnique(TEXT("Sent"));
	const FGlassState S = SlonkGlass::Taken(M.Gauges);
	EndGlass(M, S.Learning >= 3 && S.Concord <= 1 ? TEXT("Armed") : SlonkGlass::CanBearBreaking(S) ? TEXT("Cracked") : TEXT("Shattered"));
	M.Marks.AddUnique(TEXT("Broken")); Legacy.AddUnique(TEXT("Glass.Broken"));
}

void UMissionSubsystem::EndGlass(FMission& M, const TCHAR* Exit)
{
	// The one place any of these ends: what it was, what Starfleet makes of it, what the crew carry away from it, what
	// is written of the people, and what is left of the thing in the sky.
	UCrewRosterSubsystem* R = Roster();
	UExplorationSubsystem* X = Exploration();
	AGlassWorld* Body = AGlassWorld::FindByMission(GetWorld(), M.Id);
	const FGlassState S = SlonkGlass::Taken(M.Gauges);
	const FString People = M.Group.IsNone() ? FString(TEXT("people under the glass")) : M.Group.ToString();
	const FLinearColor Good(0.6f, 1.f, 0.6f), Grave(1.f, 0.75f, 0.5f), Plain(0.75f, 0.9f, 1.f);
	const FName Way(Exit);
	M.Exit = Way;
	auto Felt = [&](const TCHAR* Tag, float Intensity, const TCHAR* Text, bool bChoice) { if (R) { FCrewExperience E; E.Tag = Tag; E.Intensity = Intensity; E.Group = M.Group; E.Place = M.TargetName; E.Text = Text; E.bCaptainsChoice = bChoice; R->Experience(E); } };
	auto Contact = [&](int32 Relation, const TCHAR* Note) { if (X && !M.Group.IsNone()) { X->RecordContact(M.Group.ToString(), M.TargetName, Relation, Note); } };   // (at the glass, and not at the star: its people are not that star's)
	auto Done = [&](int32 Regard, const TCHAR* Why, const FString& Text) { M.Standing = Regard; ActSaid += (ActSaid.IsEmpty() ? TEXT("") : TEXT(" ")) + Text; CompleteOutside(M, Why, Text); };
	auto Lost = [&](int32 Loss, const TCHAR* Why, const FString& Text)
	{
		ActSaid += (ActSaid.IsEmpty() ? TEXT("") : TEXT(" ")) + Text;
		M.Log.Add(TEXT("      ") + Text); Close(M, EMissionState::Failed, Why); Think(M, -Loss); ++Failed; PayScience(M, Text);
		Report(FString::Printf(TEXT("%s: failed. Starfleet's regard: %d."), *M.Title, -Loss), FLinearColor(1.f, 0.6f, 0.5f));
	};
	auto Struck = [&](float Blow) { if (AStarshipPawn* Ship = GetWorld() ? CrewedShip() : nullptr) { if (Ship->Systems) { Ship->Systems->OnHit(Blow, Blow); } } };
	if (Way == FName(TEXT("Opened")))
	{
		M.ScienceEarned += 300; Legacy.AddUnique(TEXT("Glass.Opened"));
		Done(GlassOpenedRegard(M, S), TEXT("opened from inside"), FString::Printf(TEXT("Both wheels went round in the one hour. The shell parted from the poles down, and every soul under it was out of doors to see it. They have %s, and a sky."), SlonkGlass::LearningText(S.Learning)));
		Contact(1, TEXT("They opened their own sky, and the first thing in it was the ship"));
		Report(FString::Printf(TEXT("Captain, they are hailing us. It is slow, for the first time: their hour is ours now. The %s send their greetings, and ask how long we have been waiting."), *People), Good, ECrewDepartment::Operations);
		Felt(TEXT("World.Opened"), 0.9f, TEXT("A world opened its own sky, and the ship was there to see it"), true);
		if (Body) { Body->Open(false); }
	}
	else if (Way == FName(TEXT("Armed")))
	{
		M.ScienceEarned += 100; Legacy.AddUnique(TEXT("Glass.Armed"));
		Done(0, TEXT("out, and armed"), TEXT("The shell went, and what came out of it came out in ranks: one house's ships, with the rest of that world burning under them. They fired on the first thing they saw in the sky."));
		Contact(-1, TEXT("Out from under their glass one house over the rest, and shooting"));
		Struck(30.f);
		Report(FString::Printf(TEXT("We are hit, Captain. The %s are out, those who won. They have broken off; I do not think they are done with us."), *People), Grave, ECrewDepartment::Tactical, EReportGrade::Urgent);
		Felt(TEXT("Contact.Hostile"), 0.7f, TEXT("The ones who came out from under the glass came out shooting"), true);
		Felt(TEXT("World.Lost"), 0.4f, TEXT("The rest of that world did not come out at all"), true);
		if (Body) { Body->Burn(); Body->Open(true); }
	}
	else if (Way == FName(TEXT("Cracked")))
	{
		M.ScienceEarned += 150;
		Done(5, TEXT("broken from outside"), TEXT("The shell went in a minute, and the sky fell on them in pieces the size of counties. They had engines, and they had each other's word: most of them lived. It was a year before anyone there looked up again."));
		Contact(0, TEXT("The ship broke their sky to let them out; they have not decided what to call that"));
		Report(FString::Printf(TEXT("They are alive down there, Captain, most of them. The %s have not answered our hail. I do not know that I would."), *People), Grave, ECrewDepartment::Operations);
		Felt(TEXT("World.Broken"), 0.8f, TEXT("The ship broke a world's sky to let the people out"), true);
		if (Body) { Body->Open(true); }
	}
	else if (Way == FName(TEXT("Shattered")))
	{
		Lost(30, TEXT("broken over their heads"), TEXT("The shell went in a minute. Under it were people who had never thought of the sky as a thing that could fall, with nothing to hold it up and nobody to send to. There are no lights."));
		Report(TEXT("Nothing on any band, Captain. There is nobody."), Grave, ECrewDepartment::Operations);
		Felt(TEXT("World.Lost"), 1.f, TEXT("The ship broke the sky over a world, and nobody under it lived"), true);
		if (Body) { Body->Burn(); Body->Open(true); }
	}
	else if (Way == FName(TEXT("Few")))
	{
		M.ScienceEarned += 200; Legacy.AddUnique(TEXT("Glass.Few"));
		Done(GlassFewRegard(S.Awe), TEXT("those who would come taken off"), S.Awe >= 2 ? TEXT("They came up singing, with their old people on their backs, to live in the star. It will be explained to them. The others watch the lamp.")
			: TEXT("They came with one bag each and a great many questions. They are the ones who can say what it was. The others watch the lamp."));
		Contact(1, TEXT("A shipload of them were taken off before their lamp went out"));
		Report(FString::Printf(TEXT("%.0f of the %s aboard, Captain, and quartered where there is room. They have asked for a port on the side the glass is."), M.People, *People), Plain, ECrewDepartment::Operations);
		Felt(TEXT("Rescue"), 0.7f, TEXT("Taken off from under the glass, those who would come"), true);
		Felt(TEXT("World.Lost"), 0.5f, TEXT("And the rest of that world left to its lamp"), true);
	}
	else if (Way == FName(TEXT("Left")))
	{
		// She goes; and what they do with what they have had is known when it is done.
		const bool bSent = M.Marks.Contains(TEXT("Sent"));
		Legacy.AddUnique(TEXT("Glass.Left"));
		int32 After = 0; SlonkGlass::LeftAlone(SlonkGlass::Temper(M.Secret), S, FMath::FloorToInt(M.HoursLeft + 0.01), After);
		M.FollowAtHours = Hours() + FMath::Max(After, 1);
		if (!bSent) { Done(10, TEXT("left as it was found"), TEXT("Nothing was sent them, and nothing was said. A star that did not move is going out of their sky, and that will be in their books.")); }
		else
		{
			const FString Text = TEXT("A star that did not move is going out of their sky. What it sent them they have yet.");
			ActSaid += (ActSaid.IsEmpty() ? TEXT("") : TEXT(" ")) + Text;
			M.Standing = 0; M.Log.Add(TEXT("      ") + Text); Close(M, EMissionState::Abandoned, TEXT("left to them")); PayScience(M, Text);
		}
		Report(TEXT("Science is keeping a glass on it astern, Captain. We shall know how it ends; it will not be long."), Plain, ECrewDepartment::Science);
		if (Body) { Body->LetBe(); }
		if (bSent) { Felt(TEXT("World.Lost"), 0.3f, TEXT("The ship had a hand in that world, and then went away from it"), true); }
	}
	else if (Way == FName(TEXT("Burned")))
	{
		M.ScienceEarned += 60; Legacy.AddUnique(TEXT("Glass.Burned"));
		Lost(20, TEXT("they burned it themselves"), TEXT("It went from one pole to the other between two of the bridge clock's seconds. They had the means, and no house left that would trust another. The lamp goes round over it yet."));
		Report(M.Marks.Contains(TEXT("Sent")) ? TEXT("They have done it to themselves, Captain. With what we sent them, some of it.") : TEXT("They have done it to themselves, Captain."), Grave, ECrewDepartment::Science);
		Felt(TEXT("World.Lost"), 0.9f, TEXT("A world the ship had been talking to burned itself while she watched"), true);
		if (Body) { Body->Burn(); FGlassState Gone = S; Gone.Learning = 0; Body->Show(Gone, (float)(M.HoursLeft / FMath::Max(M.PassHours, 1.0))); }
	}
	else   // Dark
	{
		M.ScienceEarned += 60; Legacy.AddUnique(TEXT("Glass.Dark"));
		Lost(10, TEXT("the lamp went out"), TEXT("The lamp went red, and then it went out. The towns' lights lasted them a few years after it: two minutes, by the bridge clock."));
		Report(TEXT("That was the last of them, Captain."), Grave, ECrewDepartment::Science);
		Felt(TEXT("World.Lost"), 0.8f, TEXT("The lamp went out over a world, and the ship had not got them out"), true);
		if (Body) { FGlassState Gone = S; Gone.Learning = 0; Body->Show(Gone, 0.f); }
	}
	Dirty();
}

void UMissionSubsystem::GlassFollows(FMission& M)
{
	// What became of a world the ship went away from, by what it had been sent: seen from astern.
	M.FollowAtHours = 0.0;
	UCrewRosterSubsystem* R = Roster();
	UExplorationSubsystem* X = Exploration();
	const FString People = M.Group.IsNone() ? FString(TEXT("people under the glass")) : M.Group.ToString();
	auto Felt = [&](const TCHAR* Tag, float Intensity, const TCHAR* Text) { if (R) { FCrewExperience E; E.Tag = Tag; E.Intensity = Intensity; E.Group = M.Group; E.Place = M.TargetName; E.Text = Text; E.bCaptainsChoice = true; R->Experience(E); } };
	int32 After = 0;
	const EGlassTurn Turn = SlonkGlass::LeftAlone(SlonkGlass::Temper(M.Secret), SlonkGlass::Taken(M.Gauges), FMath::FloorToInt(M.HoursLeft + 0.01), After);
	FString Text;
	// (Seen as it is, too, where the ship has not gone out of sight of it after all.)
	AGlassWorld* Body = AGlassWorld::FindByMission(GetWorld(), M.Id);
	const bool bStayed = Body && Body->InReachOf(Last.Location);
	if (Body)
	{
		FGlassState Gone = SlonkGlass::Taken(M.Gauges); Gone.Learning = 0;
		if (Turn == EGlassTurn::Opened) { Body->Open(false); }
		else if (Turn == EGlassTurn::Armed) { Body->Burn(); Body->Open(true); }
		else if (Turn == EGlassTurn::Burned) { Body->Burn(); Body->Show(Gone, 0.3f); }
		else { Body->Show(Gone, 0.f); }
	}
	if (Turn == EGlassTurn::Opened)
	{
		Text = FString::Printf(TEXT("The shell has opened, and from inside. The %s did it by themselves, with %s."), *People, bStayed ? TEXT("the ship looking on") : TEXT("nobody in their sky"));
		Legacy.AddUnique(TEXT("Glass.Opened")); Legacy.Remove(TEXT("Glass.Left"));
		if (X && !M.Group.IsNone()) { X->RecordContact(M.Group.ToString(), M.TargetName, 1, bStayed ? TEXT("They opened their own sky, some hours after the ship had done with it") : TEXT("They opened their own sky, some hours after the ship had left it")); }
		Felt(TEXT("World.Opened"), 0.7f, TEXT("The world the ship had left to itself opened its own sky"));
		M.Regard = (M.Regard == FMission::NoRegard ? 0 : M.Regard) + (30);
		AddStanding(30, FString::Printf(TEXT("%s: %s"), *M.Title, bStayed ? TEXT("opened, after all") : TEXT("word from astern")));
	}
	else if (Turn == EGlassTurn::Armed)
	{
		Text = FString::Printf(TEXT("The shell has gone, and there are ships out of it: one house of the %s, over the rest. They are looking for the star that told them how."), *People);
		Legacy.AddUnique(TEXT("Glass.Armed"));
		if (X && !M.Group.IsNone()) { X->RecordContact(M.Group.ToString(), M.TargetName, -1, TEXT("Out from under their glass one house over the rest, after the ship had left them the means")); }
		Felt(TEXT("Contact.Hostile"), 0.4f, TEXT("What came out from under the glass came out armed, and by our telling"));
	}
	else
	{
		Text = Turn == EGlassTurn::Burned ? TEXT("There was a light under the glass, all of it at once, and now there is none.") : TEXT("The lamp under the glass has gone out.");
		Legacy.AddUnique(Turn == EGlassTurn::Burned ? TEXT("Glass.Burned") : TEXT("Glass.Dark"));
		Felt(TEXT("World.Lost"), M.Marks.Contains(TEXT("Sent")) ? 0.6f : 0.5f, M.Marks.Contains(TEXT("Sent")) ? TEXT("The world the ship spoke to and left is dark") : TEXT("The world the ship found, and passed by, is dark"));
	}
	M.Log.Add(FString::Printf(TEXT("%.1f  %s: %s"), Stardate(), bStayed ? TEXT("Seen from the ship") : TEXT("From astern"), *Text));
	if (!bStayed) { Word(M, TEXT("Long-range sensors"), Text); }
	Report(FString::Printf(TEXT("Captain, the world under glass. %s"), *Text), Turn == EGlassTurn::Opened ? FLinearColor(0.6f, 1.f, 0.6f) : FLinearColor(1.f, 0.75f, 0.5f), ECrewDepartment::Science);
	Dirty();
}

void UMissionSubsystem::SpawnBoat(FMission& M)
{
	// The seam it came through (none in a test, or before the world has the ship).
	UWorld* W = GetWorld();
	AStarshipPawn* Ship = W ? CrewedShip() : nullptr;
	if (!Ship) { return; }
	ALostBoat::Spawn(W, Ship, M.Id, M.Secret, SlonkBoat::Taken(M.Gauges).Orders);
}

void UMissionSubsystem::RefreshBoat(FMission& M)
{
	const FBoatState S = SlonkBoat::Taken(M.Gauges);
	if (M.Stages.Num() > 0)
	{
		M.Stages[0].Text = BoatText(M);
		// (Each order on the board is the one that would change how things stand.)
		for (FMissionOption& O : M.Stages[0].Options) { for (int32 k = 0; k < SlonkBoat::OrderCount; ++k) { if (O.Does == BoatOrderName(k)) { O.Text = BoatOrderText(k, SlonkBoat::Set(S.Orders, (EBoatOrder)k)); } } }
	}
	if (M.State == EMissionState::Active) { M.DeadlineStardate = Stardate() + M.HoursLeft / 24.0; }
	if (ALostBoat* Body = ALostBoat::FindByMission(GetWorld(), M.Id)) { Body->SetOrders(S.Orders); }
}

FString UMissionSubsystem::BoatKnownText(const FMission& M) const
{
	const FBoatHour H = SlonkBoat::Hour(M.Secret);
	const FBoatState S = SlonkBoat::Taken(M.Gauges);
	if (S.Clean == S.Orders + 1) { return TEXT("The recorder has her come through by these."); }
	for (int32 i = 0; i < H.Losses.Num(); ++i)
	{
		if (((S.Known >> i) & 1) == 0 || !H.Losses[i].Hits(S.Orders)) { continue; }
		return FString::Printf(TEXT("She is lost by these: minute %d, %s and %s."), H.Minutes[i], SlonkBoat::StandsText((EBoatOrder)H.Losses[i].A, H.Losses[i].bA), SlonkBoat::StandsText((EBoatOrder)H.Losses[i].B, H.Losses[i].bB));
	}
	return TEXT("Nothing known yet is against these; and nobody has read how they end.");
}

FString UMissionSubsystem::BoatText(const FMission& M) const
{
	const FBoatHour H = SlonkBoat::Hour(M.Secret);
	const FBoatState S = SlonkBoat::Taken(M.Gauges);
	auto Has = [&M](const TCHAR* Mark) { return M.Marks.Contains(FName(Mark)); };
	const int32 Left = FMath::FloorToInt(M.HoursLeft + 0.01);
	FString T = Left > 0 ? FString::Printf(TEXT("The place it came through stands off the %s, a scratch of light fourteen kilometres long, and goes where we go. In %s of work it opens, for eleven minutes, and the ship was lost in one of them. The recorder has a page for however she meets it: change the orders, and it reads otherwise. A page stops at the first thing that takes her."), SlonkBoat::Set(S.Orders, EBoatOrder::Bow) ? TEXT("stern") : TEXT("bow"), *GlassHours(Left))
		: FString(TEXT("It is opening. There is time for orders, and for nothing else."));
	TArray<FString> Lines;
	FString Orders; for (int32 k = 0; k < SlonkBoat::OrderCount; ++k) { Orders += (k == 0 ? TEXT("") : TEXT(", ")) + FString(SlonkBoat::StandsText((EBoatOrder)k, SlonkBoat::Set(S.Orders, (EBoatOrder)k))); }
	Lines.Add(FString::Printf(TEXT("The orders now: %s. %s"), *Orders, *BoatKnownText(M)));
	for (int32 i = 0; i < H.Losses.Num(); ++i) { if (((S.Known >> i) & 1) != 0) { Lines.Add(SlonkBoat::LossLine(H, i)); } }
	for (const FBoatAsk& A : BoatAsks) { if (Has(A.All)) { Lines.Add(FString::Printf(TEXT("There is no more in it that turns on %s."), A.AllText)); } }
	if (S.Clean > 0 && S.Clean != S.Orders + 1)
	{
		FString Good; for (int32 k = 0; k < SlonkBoat::OrderCount; ++k) { Good += (k == 0 ? TEXT("") : TEXT(", ")) + FString(SlonkBoat::StandsText((EBoatOrder)k, SlonkBoat::Set(S.Clean - 1, (EBoatOrder)k))); }
		Lines.Add(FString::Printf(TEXT("Read through to the end, with the ship at the end of it: %s."), *Good));
	}
	Lines.Add(Left <= 0 && S.Pages < SlonkBoat::PagesBorne ? TEXT("The old one has read what there was time for.")
		: S.Pages == 0 ? TEXT("The old one reads the pages out, and has lived one of them. Two more can be borne; after the second there would be no staying on this ship.")
		: S.Pages < SlonkBoat::PagesBorne ? TEXT("The old one will read one page more; and after that could not stay on this ship.")
		: TEXT("The old one will read no more, and will not stay on this ship."));
	Lines.Add(TEXT("What the orders cost if she stands to it, come well or ill: close in, a quarter of her hull scorched; the core out, twelve hours relighting. And if she comes through: shields down, somebody hurt; the old boat out, the old one goes in it, and does not come back. Her stern to it costs nothing."));
	Lines.Add(TEXT("If the orders are wrong, the old one means to put the boat into it before it can have her: a hard blow to the ship even so, people hurt, and the last of the old one."));
	Lines.Add(FString::Printf(TEXT("At warp, or down in a world's air, she is clear of it, and it stays where it is. Starfleet will not like that. The %s, %d aboard, is next on this line and cannot be turned: a buoy would give them our orders as they stand, and they would meet it by those."), *M.Astern, S.Aboard));
	if (Has(TEXT("Road"))) { Lines.Add(TEXT("Her mark is on the road's own stone. One thing more in it was plain to Science at sight.")); }
	if (Has(TEXT("Elder"))) { Lines.Add(TEXT("There is somebody aboard who has met such an hour before, and knew one thing more in it at sight.")); }
	if (Has(TEXT("Wary"))) { Lines.Add(TEXT("The road has had no patience with us since the lock was broken: it opens an hour the sooner.")); }
	for (const FString& L : Lines) { T += TEXT("\n- ") + L; }
	return T;
}

void UMissionSubsystem::BoatOrder(FMission& M, int32 Order, FMissionOutcome& Out)
{
	FBoatState S = SlonkBoat::Taken(M.Gauges);
	S.Orders ^= 1 << Order;
	SlonkBoat::Keep(S, M.Gauges);
	RefreshBoat(M);
	bool bTurns = false;
	if (Order == (int32)EBoatOrder::Bow)
	{
		// (The one of the five that is the helm's: she is brought round so there and then, and it is to be seen.)
		AStarshipPawn* Ship = GetWorld() ? CrewedShip() : nullptr; const ALostBoat* Body = ALostBoat::FindByMission(GetWorld(), M.Id);
		if (Ship && Body) { Ship->ComeAbout(SlonkBoat::Set(S.Orders, EBoatOrder::Bow) ? -Body->GetBearing() : Body->GetBearing()); bTurns = true; }
	}
	FString Now = SlonkBoat::StandsText((EBoatOrder)Order, SlonkBoat::Set(S.Orders, (EBoatOrder)Order)); if (Now.Len() > 0) { Now[0] = FChar::ToUpper(Now[0]); }
	Out.bSuccess = true; Out.bMissionOver = false; Out.CheckSummary = TEXT("So ordered");
	Out.Text = FString::Printf(TEXT("%s%s. %s"), bTurns ? TEXT("All stop, and she comes about. ") : TEXT(""), *Now, *BoatKnownText(M));
	Dirty();
}

void UMissionSubsystem::BoatAfter(FMission& M, const FMissionOption& O, bool bSuccess)
{
	UCrewRosterSubsystem* R = Roster();
	auto Say = [&](const FString& Text) { ActSaid += (ActSaid.IsEmpty() ? TEXT("") : TEXT(" ")) + Text; M.Log.Add(TEXT("      ") + Text); };
	const FBoatHour H = SlonkBoat::Hour(M.Secret);
	FBoatState S = SlonkBoat::Taken(M.Gauges);
	if (O.Does == FName(TEXT("Hour"))) { EndBoat(M, SlonkBoat::FirstLoss(H, S.Orders) >= 0 ? TEXT("Lost") : SlonkBoat::Set(S.Orders, EBoatOrder::Boat) ? TEXT("Circle") : TEXT("Whole")); return; }
	if (O.Does == FName(TEXT("Leave"))) { EndBoat(M, TEXT("Left")); return; }
	if (O.Does == FName(TEXT("Page")))
	{
		++S.Pages;
		const int32 L = SlonkBoat::FirstLoss(H, S.Orders);
		if (L >= 0) { S.Known |= 1 << L; Say(SlonkBoat::LossLine(H, L)); }
		else { S.Clean = S.Orders + 1; Say(TEXT("It runs eleven minutes and does not stop. After them there is an entry for the next watch, with the weather in it. The old one read that out twice.")); }
		if (S.Pages >= SlonkBoat::PagesBorne) { M.Marks.AddUnique(TEXT("Worn")); Say(TEXT("The old one has shut the recorder, and will not read from it again.")); }
		if (R) { FCrewExperience E; E.Tag = TEXT("Time.Loop"); E.Intensity = 0.3f; E.Involved = { S.Officer }; E.Text = TEXT("Heard an hour that had not come yet read out, in their own voice"); R->Experience(E); }
	}
	else if (bSuccess)
	{
		for (const FBoatAsk& A : BoatAsks)
		{
			if (O.Does != FName(A.Does)) { continue; }
			bool bLast = false; const int32 New = SlonkBoat::Find(H, A.Of, S.Known, bLast);
			S.Known |= New;
			for (int32 i = 0; i < H.Losses.Num(); ++i) { if (((New >> i) & 1) != 0) { Say(SlonkBoat::LossLine(H, i)); } }
			if (bLast) { M.Marks.AddUnique(A.All); }
			Say(FString::Printf(TEXT("There is %s in it that turns on %s."), bLast ? TEXT("no more") : TEXT("more"), A.AllText));
		}
	}
	SlonkBoat::Keep(S, M.Gauges);
	RefreshBoat(M);
	if (M.HoursLeft < 0.5) { Report(TEXT("It is opening, Captain. Orders?"), FLinearColor(1.f, 0.85f, 0.5f), ECrewDepartment::Science); }
}

void UMissionSubsystem::EndBoat(FMission& M, const TCHAR* Exit)
{
	// How the hour was met, or not: what it cost, what Starfleet makes of it, and what becomes of the old one.
	UCrewRosterSubsystem* R = Roster();
	AStarshipPawn* Ship = GetWorld() ? CrewedShip() : nullptr;
	ALostBoat* Body = ALostBoat::FindByMission(GetWorld(), M.Id);
	const FBoatHour H = SlonkBoat::Hour(M.Secret);
	const FBoatState S = SlonkBoat::Taken(M.Gauges);
	const FLinearColor Good(0.6f, 1.f, 0.6f), Grave(1.f, 0.75f, 0.5f), Plain(0.75f, 0.9f, 1.f);
	const FName Way(Exit);
	M.Exit = Way;
	const FCrewMember* Now = R ? R->Find(S.Officer) : nullptr;
	const FString Young = Now ? Now->Styled() : M.Site;
	// (A good deal can happen to somebody while it waits, and in it: asked when there is something to be said of them.)
	const auto Up = [&]() { const FCrewMember* C = R ? R->Find(S.Officer) : nullptr; return C && C->IsAboard() && C->IsFit(); };
	const bool bHere = Now && Now->IsAboard(), bGone = Now && (Now->Condition == ECrewCondition::Dead || Now->Condition == ECrewCondition::Transferred);
	auto Felt = [&](const TCHAR* Tag, float Intensity, const TCHAR* Text, bool bChoice) { if (R) { FCrewExperience E; E.Tag = Tag; E.Intensity = Intensity; E.Text = Text; E.bCaptainsChoice = bChoice; R->Experience(E); } };
	auto Said = [&](const FString& Text) { ActSaid += (ActSaid.IsEmpty() ? TEXT("") : TEXT(" ")) + Text; };
	auto Pay = [&](bool bHurt)
	{
		// What the orders cost, come well or ill.
		if (SlonkBoat::Set(S.Orders, EBoatOrder::Station) && Ship) { Ship->HullIntegrity = FMath::Max(Ship->HullIntegrity - BoatScorch, 1.f); }
		if (SlonkBoat::Set(S.Orders, EBoatOrder::Core)) { PutCoreOut(12.0); Report(TEXT("The core is out, Captain, as ordered: twelve hours to relight."), Grave, ECrewDepartment::Engineering); }
		if (bHurt && SlonkBoat::Set(S.Orders, EBoatOrder::Shields) && R && Ship && Ship->Systems)
		{
			TArray<int32> Fit; for (const FCrewMember& C : R->GetRoster()) { if (C.IsFit() && C.IsAboard()) { Fit.Add(C.Id); } }
			if (Fit.Num() > 0)
			{
				const int32 Id = Fit[Rng.RandRange(0, Fit.Num() - 1)];
				if (Ship->Systems->HurtCrewMember(Id, false, false, M.Title)) { if (const FCrewMember* C = R->Find(Id)) { Report(FString::Printf(TEXT("%s was burned by it, Captain, through the bare hull. It will heal."), *C->Styled()), Grave, ECrewDepartment::Medical); } }
			}
		}
	};
	// The old one, with nothing to go back to: a berth aboard, if there is any bearing it.
	auto Berth = [&]()
	{
		if (!Now || S.Pages >= SlonkBoat::PagesBorne) { Report(TEXT("The old one has asked to be set down at the first port that has a garden, Captain, and not to be written to."), Plain, ECrewDepartment::Medical); return; }
		FCrewMember Old = *Now; const FString Full = Now->FullName();   // (kept: the roster may move when somebody joins it)
		Old.Age += S.Years; (Old.LastName.IsEmpty() ? Old.FirstName : Old.LastName) += TEXT(" the elder");
		for (int32 k = 0; k < Old.Skills.Num(); ++k) { Old.Skills[k] = FMath::Min(Old.Skills[k] + (k == (int32)ECrewSkill::Command || Old.Skills[k] >= 55.f ? 15.f : 5.f), 100.f); }
		Old.Backstory = FString::Printf(TEXT("%d years older than the %s of this ship's own company; came in out of an hour in which the ship was lost, and has not said much about the years between."), S.Years, *Full);
		Old.Relationships.Reset(); Old.Wants.Reset(); Old.Suspicions.Reset(); Old.MonthsApart = 0;
		FString Reply;
		if (R->Join(Old, TEXT("Came aboard in a boat that was also in the bay, from the loss of a ship that was not lost."), Reply))
		{
			Legacy.AddUnique(TEXT("Boat.Elder")); M.Marks.AddUnique(TEXT("Berthed"));
			Report(FString::Printf(TEXT("The old one has asked for a berth, Captain, and a watch to stand. %s"), Up() ? *FString::Printf(TEXT("There are two of %s in the book now; the younger has asked not to have the same table."), *Full)
				: bHere ? *FString::Printf(TEXT("There are two of %s in the book now, and one of them is sitting up with the other in sickbay."), *Full) : bGone ? *FString::Printf(TEXT("There is a %s in the book again."), *Full)
				: *FString::Printf(TEXT("There are two of %s in the book now, and the younger does not know it yet."), *Full)), Good, ECrewDepartment::Medical);
		}
	};
	if (Way == FName(TEXT("Whole")) || Way == FName(TEXT("Circle")))
	{
		const bool bCircle = Way == FName(TEXT("Circle"));
		M.Standing = bCircle ? BoatCircleRegard : BoatWholeRegard; M.ScienceEarned += 200;
		Legacy.AddUnique(bCircle ? TEXT("Boat.Circle") : TEXT("Boat.Whole"));
		const FString Text = bCircle ? TEXT("The boat went out to it with the old one at the helm, and it opened, and the boat was not there. She stood to it eleven minutes by orders nobody had ever given. Then it shut, like water.")
			: FString::Printf(TEXT("It opened, and she stood to it by orders the old one had %s. Eleven minutes. Then it was a scratch of light, and then it was not there; and nobody had anything to write in the recorder."), S.Clean == S.Orders + 1 ? TEXT("read out to the end") : TEXT("never heard given"));
		Said(Text);
		CompleteOutside(M, bCircle ? TEXT("come through, and the boat gone back") : TEXT("come through whole"), Text);
		Pay(true);
		if (Body) { Body->Hour(bCircle, 0.f); }
		if (bCircle)
		{
			Report(Up() ? FString::Printf(TEXT("%s was in the bay gallery until the doors shut, Captain, and has gone back on watch. That is a boat somebody will have to take out again, in %d years."), *Young, S.Years)
				: !Now || bGone ? FString::Printf(TEXT("That is a boat %s will have to take out again, Captain, in %d years. I do not see how, as things are."), *Young, S.Years)
				: FString::Printf(TEXT("That is a boat %s will have to take out again, Captain, in %d years, and has not been told so yet."), *Young, S.Years), Plain, ECrewDepartment::Operations);
			Felt(TEXT("Time.Lost"), 0.3f, TEXT("One of our own went back alone to where the ship was lost"), true);
		}
		else { Berth(); }
		Felt(TEXT("Time.Freed"), 0.7f, TEXT("The hour the ship was lost in, come and gone, and the ship here"), true);
	}
	else if (Way == FName(TEXT("Lost")))
	{
		M.ScienceEarned += 60; Legacy.AddUnique(TEXT("Boat.Lost"));
		const FString Text = FString::Printf(TEXT("%s That is how the page would have had it. But the old boat %s, and went in ahead of everything, and the light shut on it."), *SlonkBoat::LossLine(H, SlonkBoat::FirstLoss(H, S.Orders)), SlonkBoat::Set(S.Orders, EBoatOrder::Boat) ? TEXT("was out there already") : TEXT("was out of the bay by then, with nobody's leave"));
		Said(Text); M.Log.Add(TEXT("      ") + Text);
		Close(M, EMissionState::Failed, TEXT("lost, but for the old one")); Think(M, -BoatLostLoss); ++Failed; PayScience(M, Text);
		Report(FString::Printf(TEXT("%s: failed. Starfleet's regard: %d."), *M.Title, -BoatLostLoss), FLinearColor(1.f, 0.6f, 0.5f));
		Pay(false);
		if (Body && Ship) { Body->Hour(true, BoatBlow); }
		else if (Ship && Ship->Systems) { Ship->Systems->OnHit(BoatBlow, BoatBlow); }
		Report(FString::Printf(TEXT("We are still here, Captain. The old one is not. %s"), Up() ? *FString::Printf(TEXT("%s has asked for the recorder."), *Young) : TEXT("The recorder is in the ship's safe.")), Grave, ECrewDepartment::Medical);
		Felt(TEXT("Time.Lost"), 0.7f, TEXT("The ship was lost by her orders, and somebody who had seen it before went in ahead of her"), true);
	}
	else   // Left
	{
		Legacy.AddUnique(TEXT("Boat.Left"));
		const FString Text = FString::Printf(TEXT("She draws clear, and it stays where it is, with a buoy beside it saying five things over and over to whoever comes next. That is the %s."), *M.Astern);
		Said(Text); M.Log.Add(TEXT("      ") + Text);
		M.FollowAtHours = Hours() + FMath::Max(M.HoursLeft, 1.0);
		Close(M, EMissionState::Abandoned, TEXT("left to the next ship")); PayScience(M, Text);
		M.Regard = (M.Regard == FMission::NoRegard ? 0 : M.Regard) + (-BoatLeftLoss);
		AddStanding(-BoatLeftLoss, FString::Printf(TEXT("%s: left where it lay"), *M.Title));
		if (Body) { Body->LeaveIt(); }
		Berth();
		Felt(TEXT("Order.Refused"), 0.3f, TEXT("The ship went away from the hour she was lost in, and left it for another"), true);
	}
	Dirty();
}

bool UMissionSubsystem::IsElderAboard() const
{
	const UCrewRosterSubsystem* R = Remembers(TEXT("Boat.Elder")) ? Roster() : nullptr;
	return R && R->GetRoster().ContainsByPredicate([](const FCrewMember& C) { return C.IsAboard() && C.FullName().EndsWith(TEXT(" the elder")); });
}

void UMissionSubsystem::BoatFollows(FMission& M)
{
	// The ship astern met it by the orders this one left on the buoy.
	M.FollowAtHours = 0.0;
	const FBoatState S = SlonkBoat::Taken(M.Gauges);
	const bool bThrough = SlonkBoat::FirstLoss(SlonkBoat::Hour(M.Secret), S.Orders) < 0;
	const FString Text = bThrough ? FString::Printf(TEXT("The %s met it by the orders on our buoy, and came through, all %d of them. Her master would like to know who wrote them."), *M.Astern, S.Aboard)
		: FString::Printf(TEXT("The %s met it by the orders on our buoy. There were %d aboard."), *M.Astern, S.Aboard);
	M.Log.Add(FString::Printf(TEXT("%.1f  From astern: %s"), Stardate(), *Text));
	Word(M, FString::Printf(TEXT("The buoy we left")), Text);
	Report(FString::Printf(TEXT("Captain, word from astern. %s"), *Text), bThrough ? FLinearColor(0.6f, 1.f, 0.6f) : FLinearColor(1.f, 0.75f, 0.5f), ECrewDepartment::Operations);
	if (UCrewRosterSubsystem* R = Roster()) { FCrewExperience E; E.Tag = bThrough ? TEXT("Rescue") : TEXT("Loss.Civilians"); E.Intensity = bThrough ? 0.5f : 0.7f; E.Text = bThrough ? TEXT("Another ship brought through by orders we left for her") : TEXT("A ship lost by orders we left for her, in an hour that was ours to meet"); E.bCaptainsChoice = true; R->Experience(E); }
	M.Regard = (M.Regard == FMission::NoRegard ? 0 : M.Regard) + (bThrough ? BoatAsternRegard : -BoatAsternLoss);
	AddStanding(bThrough ? BoatAsternRegard : -BoatAsternLoss, FString::Printf(TEXT("%s: the %s"), *M.Title, *M.Astern));
	Dirty();
}

void UMissionSubsystem::SpawnBench(FMission& M)
{
	// Three stones off the bow (none in a test, or before the world has the ship).
	UWorld* W = GetWorld();
	AStarshipPawn* Ship = W ? CrewedShip() : nullptr;
	if (!Ship) { return; }
	if (AAssizeBench* Body = AAssizeBench::Spawn(W, Ship, M.Id)) { Body->Show(SlonkAssize::Taken(M.Gauges).Lit); }
}

int32 UMissionSubsystem::AssizeJudge(const FMission& M) const
{
	// One of those named who could go, else the one with the best head for command of those who are no heads themselves.
	const UCrewRosterSubsystem* R = Roster();
	if (!R) { return -1; }
	for (int32 Id : M.Party) { const FCrewMember* C = R->Find(Id); if (C && !C->bHead && C->IsFit() && C->IsAboard()) { return Id; } }
	if (M.Party.Num() > 0) { return -1; }
	int32 Best = -1; float Most = -1.f;
	for (const FCrewMember& C : R->GetRoster()) { if (!C.bHead && C.IsFit() && C.IsAboard() && C.Skill(ECrewSkill::Command) > Most) { Most = C.Skill(ECrewSkill::Command); Best = C.Id; } }
	return Best;
}

FString UMissionSubsystem::AssizeDeedText(const FMission& M, int32 Deed) const
{
	const FAssizeState S = SlonkAssize::Taken(M.Gauges);
	const auto Name = [this, &S](int32 i) { const FMission* Was = S.Deeds.IsValidIndex(i) ? Find(S.Deeds[i].Mission) : nullptr; return Was ? FString::Printf(TEXT("%s, %.1f"), *Was->Title, Was->ClosedStardate) : FString(TEXT("A thing the log has lost the name of")); };
	const FString T = Name(Deed);
	int32 Same = 0; for (int32 i = 0; i < Deed; ++i) { if (Name(i) == T) { ++Same; } }
	static const TCHAR* Nth[] = { TEXT(""), TEXT(", the second"), TEXT(", the third"), TEXT(", the fourth"), TEXT(", the fifth"), TEXT(", the sixth") };
	return T + Nth[FMath::Clamp(Same, 0, 5)];
}

void UMissionSubsystem::RefreshAssize(FMission& M)
{
	const FAssizeState S = SlonkAssize::Taken(M.Gauges);
	if (M.Stages.Num() > 0)
	{
		M.Stages[0].Text = AssizeText(M);
		for (FMissionOption& O : M.Stages[0].Options)
		{
			if (O.Does == FName(TEXT("Rests"))) { O.Text = S.bRests ? TEXT("Take back: the next is put to be heard only") : TEXT("Rest the case on the next that is put"); }
			for (int32 k = 0; k < S.Deeds.Num(); ++k) { if (O.Does == AssizeDeedName(k)) { O.Text = TEXT("Put before it: ") + AssizeDeedText(M, k); } }
		}
	}
	if (M.State == EMissionState::Active) { M.DeadlineStardate = Stardate() + M.HoursLeft / 24.0; }
}

FString UMissionSubsystem::AssizeText(const FMission& M) const
{
	const FAssizeState S = SlonkAssize::Taken(M.Gauges);
	const int32 Left = FMath::FloorToInt(M.HoursLeft + 0.01);
	FString T = FString::Printf(TEXT("Three stones stand off the bow, five kilometres high, with a lamp at the head of each, and the drive does not answer. It is a court. The old road had one that rode circuit, and nobody has told it that the road is shut. It has the ship's log, and has called what is below out of it, and sits %s, an hour by the ship's clock to a sitting. There are five things that can be said for a deed: that it was well meant, that good came of it, that nobody else paid for it, that it was by her orders, that it was asked of her. Each stone hears one of the five and is deaf to the rest; no two hear the same; they do not say which. A deed that is put is heard, each lamp showing white or going out, and is not heard twice.%s"),
		Left == 1 ? TEXT("once more") : *FString::Printf(TEXT("%d times more"), Left),
		Left > 1 && S.Read < 0 ? TEXT(" Science can try to read what is cut in the stones, but that is a sitting gone too.") : TEXT(""));
	TArray<FString> Lines;
	for (int32 k = 0; k < S.Deeds.Num(); ++k)
	{
		const FAssizeDeed& D = S.Deeds[k];
		Lines.Add(FString::Printf(TEXT("%s. For it: %s.%s"), *AssizeDeedText(M, k), *SlonkAssize::FactsText(D.Facts), D.Lamps < 0 ? TEXT("") : *FString::Printf(TEXT(" Heard: %s."), *SlonkAssize::LampsText(D.Lamps))));
	}
	if (S.Read >= 0)
	{
		EMeasure Hears[SlonkAssize::SeatCount]; SlonkAssize::Seats(M.Secret, Hears);
		static const TCHAR* Which[] = { TEXT("left"), TEXT("middle"), TEXT("right") };
		Lines.Add(FString::Printf(TEXT("Science has it off the stone itself: the %s hears %s."), Which[FMath::Clamp(S.Read, 0, 2)], SlonkAssize::MeasureText(Hears[FMath::Clamp(S.Read, 0, 2)])));
	}
	Lines.Add(Left == 1 ? TEXT("The next is the last, and she is judged by it.") : S.bRests ? TEXT("She rests her case on the next that is put: what the lamps show for it is the judgment.") : TEXT("The next is put to be heard only. When she rests her case on one, what the lamps show for it is the judgment; and at the last sitting she is judged by whatever is put."));
	{ FString Prices; for (int32 White = SlonkAssize::SeatCount; White >= 0; --White) { Prices += (Prices.IsEmpty() ? TEXT("") : TEXT(" ")) + FString(SlonkAssize::PriceText(White)); } Lines.Add(Prices); }
	Lines.Add(TEXT("It can be asked to hear a deed of its own. It shut the road, on those who were on it: well meant, by its own orders, and asked of it; but no good came of it, and others paid. If more lamps go out for that than show white, it has found against itself, and will not sit again on anybody. If not, it will take the asking ill: all that none white would bring her, and the worse thought of at home."));
	{
		const UCrewRosterSubsystem* R = Roster(); const FCrewMember* Who = R ? R->Find(AssizeJudge(M)) : nullptr;
		Lines.Add(FString::Printf(TEXT("It is short of a judge, one of the three being tired%s. It would take one of ours in place of any judgment, and not give them back. %s"), Remembers(TEXT("Court.Seated")) ? TEXT(", and not the one of ours") : TEXT(""), Who ? *FString::Printf(TEXT("That would be %s, unless the captain names another."), *Who->Styled()) : TEXT("There is nobody it would take.")));
	}
	Lines.Add(TEXT("Or its sentence can be taken unheard: two days with the core cold, and no more said."));
	if (M.Marks.Contains(FName(TEXT("Known")))) { Lines.Add(TEXT("It has had this ship before it, and condemned her. It sits once fewer.")); }
	for (const FString& L : Lines) { T += TEXT("\n- ") + L; }
	return T;
}

void UMissionSubsystem::AssizeAfter(FMission& M, const FMissionOption& O, bool bSuccess)
{
	auto Say = [&](const FString& Text) { ActSaid += (ActSaid.IsEmpty() ? TEXT("") : TEXT(" ")) + Text; M.Log.Add(TEXT("      ") + Text); };
	FAssizeState S = SlonkAssize::Taken(M.Gauges);
	AAssizeBench* Body = AAssizeBench::FindByMission(GetWorld(), M.Id);
	if (O.Does == FName(TEXT("Unheard"))) { EndAssize(M, TEXT("Unheard")); return; }
	if (O.Does == FName(TEXT("Judge"))) { EndAssize(M, TEXT("Seated")); return; }
	if (O.Does == FName(TEXT("Turn")))
	{
		const int32 L = SlonkAssize::Lamps(M.Secret, SlonkAssize::OwnFacts);
		if (Body) { Body->Show(L); }
		Say(FString::Printf(TEXT("It hears it. For the shutting of the road: %s."), *SlonkAssize::LampsText(L)));
		EndAssize(M, SlonkAssize::White(L) <= 1 ? TEXT("Closed") : TEXT("Contempt")); return;
	}
	if (O.Does == FName(TEXT("Stone")))
	{
		if (bSuccess)
		{
			S.Read = (M.Secret / 60) % SlonkAssize::SeatCount; M.Marks.AddUnique(TEXT("Stone"));
			EMeasure Hears[SlonkAssize::SeatCount]; SlonkAssize::Seats(M.Secret, Hears);
			static const TCHAR* Which[] = { TEXT("left"), TEXT("middle"), TEXT("right") };
			Say(FString::Printf(TEXT("The %s stone hears %s, and nothing else."), Which[S.Read], SlonkAssize::MeasureText(Hears[S.Read])));
		}
		SlonkAssize::Keep(S, M.Gauges); RefreshAssize(M);
		if (M.HoursLeft < 1.5) { Report(TEXT("It sits once more, Captain, and that will be the judgment."), FLinearColor(1.f, 0.85f, 0.5f), ECrewDepartment::Science); }
		return;
	}
	for (int32 k = 0; k < S.Deeds.Num(); ++k)
	{
		if (O.Does != AssizeDeedName(k)) { continue; }
		const bool bJudged = S.bRests || M.HoursLeft < 0.5;
		S.Deeds[k].Lamps = S.Lit = SlonkAssize::Lamps(M.Secret, S.Deeds[k].Facts);
		M.Marks.AddUnique(FName(*FString::Printf(TEXT("Heard%d"), k)));
		M.Chronicle.Add(FString::Printf(TEXT("%s: %s."), *O.Text, *SlonkAssize::LampsText(S.Deeds[k].Lamps)));
		SlonkAssize::Keep(S, M.Gauges); RefreshAssize(M);
		if (Body) { Body->Show(S.Deeds[k].Lamps); }
		Say(FString::Printf(TEXT("The lamps: %s."), *SlonkAssize::LampsText(S.Deeds[k].Lamps)));
		if (bJudged) { static const TCHAR* Ways[] = { TEXT("Condemned"), TEXT("Sentenced"), TEXT("Free"), TEXT("Honoured") }; EndAssize(M, Ways[SlonkAssize::White(S.Deeds[k].Lamps)]); return; }
		if (M.HoursLeft < 1.5) { Report(TEXT("It sits once more, Captain, and that will be the judgment."), FLinearColor(1.f, 0.85f, 0.5f), ECrewDepartment::Science); }
		return;
	}
}

void UMissionSubsystem::EndAssize(FMission& M, const TCHAR* Exit)
{
	// How it rose: what it found, what that costs or gives, and what the crew make of having been judged.
	UCrewRosterSubsystem* R = Roster();
	AStarshipPawn* Ship = GetWorld() ? CrewedShip() : nullptr;
	AAssizeBench* Body = AAssizeBench::FindByMission(GetWorld(), M.Id);
	const FLinearColor Good(0.6f, 1.f, 0.6f), Grave(1.f, 0.75f, 0.5f), Plain(0.75f, 0.9f, 1.f);
	const FName Way(Exit); const auto Is = [&Way](const TCHAR* N) { return Way == FName(N); };
	auto Felt = [&](const TCHAR* Tag, float Intensity, const TCHAR* Text) { if (R) { FCrewExperience E; E.Tag = Tag; E.Intensity = Intensity; E.Text = Text; E.bCaptainsChoice = true; R->Experience(E); } };
	auto Said = [&](const FString& Text) { ActSaid += (ActSaid.IsEmpty() ? TEXT("") : TEXT(" ")) + Text; };
	auto Struck = [&]() { if (Ship && Ship->Systems) { Ship->Systems->OnHit(AssizeBlow, AssizeBlow); } };
	auto Done = [&](int32 Regard, int32 Science, const TCHAR* Why, const FString& Text) { M.Standing = Regard; M.ScienceEarned += Science; Said(Text); CompleteOutside(M, Why, Text); };
	auto Lost = [&](int32 Regard, const TCHAR* Why, const FString& Text)
	{
		Said(Text); M.Log.Add(TEXT("      ") + Text);
		Close(M, EMissionState::Failed, Why); Think(M, Regard); ++Failed; PayScience(M, Text);
		Report(FString::Printf(TEXT("%s: failed. Starfleet's regard: %d."), *M.Title, Regard), FLinearColor(1.f, 0.6f, 0.5f));
	};
	M.Exit = Way;
	if (Is(TEXT("Honoured")))
	{
		const bool bForgiven = Legacy.Remove(TEXT("Lock.Broken")) > 0; Legacy.Remove(TEXT("Court.Condemned")); Legacy.AddUnique(TEXT("Court.Honoured"));
		Done(AssizeRegard[3], 150, TEXT("heard, and honoured"), FString::Printf(TEXT("All three. They burn a while longer than they need to, and then the stones draw off, and the drive answers.%s"), bForgiven ? TEXT(" What the road had against her for the lock is struck out.") : TEXT("")));
		Felt(TEXT("Captain.Fair"), 0.7f, TEXT("Judged on the ship's own log by something with no reason to be kind, and sent on with honour"));
	}
	else if (Is(TEXT("Free")))
	{
		Legacy.AddUnique(TEXT("Court.Free"));
		Done(AssizeRegard[2], 100, TEXT("heard, and let go"), TEXT("Two to one. It is enough. The stones draw off, and the drive answers."));
		Felt(TEXT("Captain.Fair"), 0.4f, TEXT("Judged on the ship's own log, and let go"));
	}
	else if (Is(TEXT("Sentenced")))
	{
		Legacy.AddUnique(TEXT("Court.Sentenced")); PutCoreOut(24.0);
		Done(AssizeRegard[1], 60, TEXT("heard, and sentenced"), TEXT("One to two. The core goes out by itself, quite gently, and the stones draw off. A day, it seems, is what it comes to."));
		Report(TEXT("The core is cold, Captain. Twenty-four hours to relight, and nothing I do will make it less."), Grave, ECrewDepartment::Engineering);
		Felt(TEXT("Time.Lost"), 0.4f, TEXT("Sentenced to a day adrift, for something in the ship's own log"));
	}
	else if (Is(TEXT("Condemned")) || Is(TEXT("Contempt")))
	{
		const bool bContempt = Is(TEXT("Contempt"));
		Legacy.AddUnique(TEXT("Court.Condemned")); M.ScienceEarned += 40;
		Lost(bContempt ? AssizeWrong : AssizeRegard[0], bContempt ? TEXT("in contempt") : TEXT("heard, and condemned"), bContempt ? TEXT("It has heard it, and does not find against itself. The stones turn a little, all three, and then they strike.") : TEXT("Not one. The stones turn a little, all three, and then they strike."));
		Struck();
		Felt(TEXT("Captain.Unfair"), 0.5f, bContempt ? TEXT("The captain put a court on trial, and it struck the ship for it") : TEXT("The ship was struck for something in her own log"));
	}
	else if (Is(TEXT("Closed")))
	{
		Legacy.AddUnique(TEXT("Court.Closed"));
		Done(AssizeClosed, 250, TEXT("the court found against itself"), TEXT("Nothing happens for a time. Then the lamps go out, and the left stone goes over, slowly, and the middle one, and the right. The drive answers. There will be no more of them."));
		Report(TEXT("I believe it was relieved, Captain. I do not say so in the report."), Good, ECrewDepartment::Science);
		Felt(TEXT("Captain.Fair"), 0.9f, TEXT("The captain put a court on trial by its own law, and it found against itself"));
	}
	else if (Is(TEXT("Seated")))
	{
		const int32 Id = AssizeJudge(M); const FCrewMember* Who = R ? R->Find(Id) : nullptr;
		const FString Name = Who ? Who->Styled() : FString(TEXT("One of ours"));
		FCrewMember Gone; FString Reply;
		if (R) { R->TransferOut(Id, TEXT("bench of the old road's court"), Gone, Reply); }
		Legacy.AddUnique(TEXT("Court.Seated"));
		Done(AssizeSeated, 100, TEXT("one of the crew sits on it"), FString::Printf(TEXT("%s goes over in a boat, with one bag. The middle lamp goes out, and comes up again a different white. The stones draw off."), *Name));
		Report(FString::Printf(TEXT("The boat has come back, Captain, by itself. %s has left the ship's company."), *Name), Plain, ECrewDepartment::Operations);
		Felt(TEXT("Captain.Unfair"), 0.4f, TEXT("One of the crew given to a court to let the ship go"));
	}
	else   // Unheard
	{
		Legacy.AddUnique(TEXT("Court.Unheard")); PutCoreOut(48.0);
		Done(AssizeUnheard, 40, TEXT("its sentence taken unheard"), TEXT("It does not ask why. The core goes out by itself, and the stones draw off."));
		Report(TEXT("The core is cold, Captain. Two days to relight."), Grave, ECrewDepartment::Engineering);
	}
	if (Body) { Body->Rise(Is(TEXT("Closed")), Is(TEXT("Seated"))); }
	Dirty();
}

void UMissionSubsystem::Expire()
{
	const double SD = Stardate();
	for (FMission& M : Missions)
	{
		// (A loop in time the ship is in does not run out: it comes round. Nor does a leviathan alongside: it waits.)
		if (!M.IsOpen() || M.DeadlineStardate <= 0.0 || SD <= M.DeadlineStardate || (Budgeted(M) && M.State == EMissionState::Active)) { continue; }
		if (M.State == EMissionState::Offered || M.Kind == EMissionKind::Assist)
		{
			Close(M, EMissionState::Expired, M.Kind == EMissionKind::Assist ? TEXT("their work went on without us") : TEXT("the offer lapsed"));
			if (M.Kind == EMissionKind::Assist) { if (UFleetSubsystem* F = Fleet()) { F->SetAssistMission(M.TargetName, -1); } }   // her file no longer points at it
			if (M.Source == EMissionSource::Starfleet) { Think(M, -Unanswered); Report(FString::Printf(TEXT("%s: Starfleet's orders went unanswered. Noted at Command. Starfleet's regard: %d."), *M.Title, -Unanswered), FLinearColor(1.f, 0.75f, 0.5f), ECrewDepartment::Operations); }
		}
		else if (M.Source == EMissionSource::Event && M.Kind != EMissionKind::Impact)
		{
			// (Nobody had ordered it. Only a call for help is asked about after.)
			const int32 Loss = LeftToIt(M, false); LetBe(M, EMissionState::Expired, M.Telling >= 0 && M.Stage > 0 ? TEXT("left at that") : SlonkEveryday::LeftAlone);
			Report(M.Title + TEXT(": it is too late to do anything about it now, Captain.") + (Loss > 0 ? FString::Printf(TEXT(" Starfleet's regard: %d."), -Loss) : FString()), FLinearColor(1.f, 0.75f, 0.5f), ECrewDepartment::Command, Loss > 0 ? EReportGrade::Warning : EReportGrade::Routine);
		}
		else if (M.Kind == EMissionKind::Support && IsExcused(M.Id))
		{
			const FString Her = M.TargetName; TooFarGone(M);
			if (UFleetSubsystem* F = Fleet()) { F->SupportResolved(Her, false, false, true); }
		}
		else if (M.Kind == EMissionKind::Impact)
		{
			// The hour came. Where the rock is real it says itself how it ends (held in the beam, or slowed, it may be
			// late): the deadline follows it. Without one, it lands.
			if (const AImpactor* Rock = AImpactor::FindByName(GetWorld(), M.Site)) { M.DeadlineStardate = SD + FMath::Max(Rock->HoursToClosest(), 1.0) / 24.0; Dirty(); }
			else { ImpactOutcome(M.Site, M.TargetName, EImpactOutcome::Struck); }
		}
		else
		{
			Close(M, EMissionState::Failed, TEXT("the deadline passed"));
			const int32 Loss = M.Standing / 2; Think(M, -Loss); ++Failed;
			if (M.Kind == EMissionKind::Support) { if (UFleetSubsystem* F = Fleet()) { F->SupportResolved(M.TargetName, false, true); } }
			Report(M.Title + TEXT(": the deadline has passed. Starfleet will want to know why.") + (Loss > 0 ? FString::Printf(TEXT(" Starfleet's regard: %d."), -Loss) : FString()), FLinearColor(1.f, 0.6f, 0.5f), ECrewDepartment::Command, EReportGrade::Warning);
			if (UCrewRosterSubsystem* R = Roster()) { FCrewExperience E; E.Tag = M.Kind == EMissionKind::Rescue || M.Kind == EMissionKind::Medical ? TEXT("Loss.Civilians") : TEXT("Order.Refused"); E.Intensity = 0.5f; E.Place = M.TargetName; E.Group = M.Group; E.Text = FString::Printf(TEXT("%s left undone"), *M.Title); E.bCaptainsChoice = true; R->Experience(E); }
		}
	}
}

void UMissionSubsystem::PayScience(const FMission& M, const FString& Note)
{
	if (M.ScienceEarned <= 0) { return; }
	if (UScienceLogSubsystem* L = GetGameInstance() ? GetGameInstance()->GetSubsystem<UScienceLogSubsystem>() : nullptr)
	{
		L->AddReward(FString::Printf(TEXT("mission/%d"), M.Id), M.TargetName.IsEmpty() ? FString(TEXT("Mission")) : M.TargetName, M.Title, M.ScienceEarned, Note);
	}
}

void UMissionSubsystem::Close(FMission& M, EMissionState State, const FString& Why)
{
	// A closed incident may be reclassified later. Count its active closure only.
	if (M.State == EMissionState::Active && State != EMissionState::Active && State != EMissionState::Offered)
	{
		if (auto* R = Roster()) { R->RecordMissionTrust(FString::Printf(TEXT("#%d %s"), M.Id, *M.Title), StateName(State)); }
	}
	M.State = State; M.ClosedStardate = Stardate();
	M.Log.Add(FString::Printf(TEXT("%.1f  %s: %s."), Stardate(), *StateName(State), *Why));
	if (M.Source == EMissionSource::Event && M.TargetKind == EMissionTarget::Vessel) { RetireHull(M.Id); }
	Dirty();
}

// ---- a storm on its way ----

FString UMissionSubsystem::StormText(const FMission& M) const
{
	auto Has = [&M](const TCHAR* Mark) { return M.Marks.Contains(FName(Mark)); };
	const FStormCase C = SlonkStarStorm::Taken(M.Gauges);
	const bool bApart = SlonkStarStorm::IsApart(C);
	const int32 Left = FMath::FloorToInt(FMath::Max(M.HoursLeft, 0.0) + 0.01);
	FString T = FString::Printf(TEXT("A cloud of the star's own stuff, with a field wound through it, is coming out at %d kilometres a second, and it is %s. It gets to %s in %s."), C.SpeedKmS, SlonkStarStorm::StrengthName(C.Strength), *M.TargetName, Left < 1 ? TEXT("less than an hour") : *GlassHours(Left));
	TArray<FString> Lines;
	// The rule of it, and then what is known of the two sides of it: what that comes to is the captain's to work out.
	Lines.Add(TEXT("Where a storm's field runs against a world's own lines it takes hold of them, and everything down there with a wire in it feels the pull. Where it runs the same way it slides by. Where it runs across, it gets no grip. Its front, its heart and its tail may each run a different way."));
	Lines.Add(Has(TEXT("Read")) ? FString::Printf(TEXT("The storm. Its front runs %s, its heart %s, its tail %s."), SlonkStarStorm::WayName(SlonkStarStorm::WayNow(C, 0)), SlonkStarStorm::WayName(SlonkStarStorm::WayNow(C, 1)), SlonkStarStorm::WayName(SlonkStarStorm::WayNow(C, 2)))
		: FString(TEXT("The storm. Nobody can tell from here which way its field runs. A probe would have to go through it.")));
	Lines.Add(Has(TEXT("Mapped")) ? FString(TEXT("The world. ")) + SlonkStarStorm::MapText(C.Secret) : FString(TEXT("The world. Which way its own lines run has not been mapped. Not all of them run as the Earth's do.")));
	Lines.Add(Has(TEXT("Heard")) ? FString(TEXT("The people. ")) + SlonkStarStorm::LivesText(C.Folk) : FString(TEXT("The people. What it would do to them goes by how they live, and nobody has listened.")));
	// What can be done, and what each costs.
	if (C.Turned >= 0) { Lines.Add(FString::Printf(TEXT("Its %s has been turned about. There will not be another."), SlonkStarStorm::PartName(C.Turned))); }
	else { Lines.Add(FString::Printf(TEXT("The deflector could take hold of one part of it, the once, and turn it about, so that what ran north runs south. That wants %s. The wrong part turned would be no help to them, or worse than none."), *GlassHours(Has(TEXT("Practised")) ? 4 : 5))); }
	if (C.bDark) { Lines.Add(TEXT("Their lights are out. There is nothing in the wires for it to take hold of, and nobody will have found what is wrong till the night after it has come.")); }
	else if (Has(TEXT("Heard")) && !C.bWarned && (C.Folk == EStormFolk::Wires || C.Folk == EStormFolk::Grid)) { Lines.Add(Has(TEXT("DarkTried")) ? (bApart ? TEXT("Their lights would not go out, and there is a light in the sky they have seen.") : TEXT("Their lights would not go out, and they know whose doing it was.")) : bApart ? TEXT("Their switches could be opened from up here before it comes, and it would look like a fault. A wire with nothing in it does not burn. Done badly, somebody would see the ship.") : TEXT("Their switches could be opened from up here before it comes. A wire with nothing in it does not burn.")); }
	if (C.bWarned) { Lines.Add(TEXT("They have been told, and are getting ready.")); }
	else if (Has(TEXT("WarnTried"))) { Lines.Add(TEXT("They have been told, and did not believe it.")); }
	else if (Has(TEXT("Cold"))) { Lines.Add(TEXT("They can be told, and there is no rule against it. But they have met us, and it did not go well, and they may not believe it.")); }
	else { Lines.Add(bApart ? TEXT("They could be told. It would save most of what can be saved. They would know then that they are not alone, and there is no taking that back: the Directive is plain on it.") : TEXT("They can be told, and would thank us for it: they have crews to bring down and lines to open.")); }
	Lines.Add(TEXT("She could stand in its way with her shields spread, and take half of it herself. It would be a hard blow."));
	Lines.Add(bApart ? TEXT("Or she can stand off, and it will do what it does. That is what her orders are.") : TEXT("Or she can stand off, and it will do what it does."));
	for (const FString& L : Lines) { T += TEXT("\n- ") + L; }
	return T;
}

void UMissionSubsystem::StormAfter(FMission& M, const FMissionOption& O, bool bSuccess)
{
	FStormCase C = SlonkStarStorm::Taken(M.Gauges);
	const bool bApart = SlonkStarStorm::IsApart(C);
	const auto Is = [&O](const TCHAR* N) { return O.Does == FName(N); };
	bool bLast = false;
	for (int32 k = 0; k < SlonkStarStorm::Parts; ++k)
	{
		if (bSuccess && O.Does == FName(*FString::Printf(TEXT("Turn%d"), k))) { C.Turned = k; M.Marks.AddUnique(TEXT("Turned")); Legacy.AddUnique(TEXT("Storm.Turned")); }
		// (A probe put through it after that finds it as it has been left.)
	}
	if (C.Turned >= 0 && M.Stages.Num() > 0) { for (FMissionOption& Q : M.Stages[0].Options) { if (Q.Does == FName(TEXT("Read"))) { Q.SuccessText = SlonkStarStorm::ReadText(C); } } }
	if (Is(TEXT("Dark"))) { M.Marks.AddUnique(TEXT("DarkTried")); C.bDark = bSuccess; C.bSeen |= bApart && !bSuccess; }
	if (Is(TEXT("Warn")))
	{
		M.Marks.AddUnique(TEXT("WarnTried")); C.bWarned = bSuccess; C.bSeen |= bApart && !bSuccess;
		// (Told, they see to their own switches.)
		if (bSuccess) { M.Marks.AddUnique(TEXT("DarkTried")); }
		if (bSuccess && bApart && !M.Site.IsEmpty()) { M.Group = FName(*M.Site); }
		if (bSuccess && bApart) { if (UExplorationSubsystem* X = Exploration()) { X->HaveMet(M.TargetName); } }
	}
	if (Is(TEXT("Stand"))) { C.bStands = true; bLast = true; }
	if (Is(TEXT("Let"))) { bLast = true; }
	SlonkStarStorm::Keep(C, M.Gauges);
	if (bLast)
	{
		// The hours that are left are lived, waiting for it.
		if (UCrewRosterSubsystem* R = Roster()) { R->LiveHours(FMath::CeilToInt(M.HoursLeft - 1.0e-3)); }
		M.HoursLeft = 0.0;
	}
	if (M.HoursLeft <= 1.0e-3) { StormOver(M); return; }
	if (M.Stages.Num() > 0) { M.Stages[0].Text = StormText(M); }
	KeepStorms();
	Dirty();
}

void UMissionSubsystem::StormOver(FMission& M)
{
	// It is there. What it does goes by how it and the world lie, by who they are, and by what has been done about it.
	UCrewRosterSubsystem* R = Roster();
	UExplorationSubsystem* X = Exploration();
	UFrontierSubsystem* F = Frontier();
	const FStormCase C = SlonkStarStorm::Taken(M.Gauges);
	const EStormHarm Harm = SlonkStarStorm::Harm(C);
	const bool bApart = SlonkStarStorm::IsApart(C), bThere = IsAtTarget(M);
	const FString World = M.TargetName;
	M.HoursLeft = 0.0;
	// Known before it came: both sides of the field; or that they have nothing for it to take hold of.
	const bool bKnew = (M.Marks.Contains(TEXT("Read")) && M.Marks.Contains(TEXT("Mapped"))) || (M.Marks.Contains(TEXT("Heard")) && C.Folk == EStormFolk::Fires);
	const FName Way = SlonkStarStorm::WayTaken(C, bKnew);
	const int32 Regard = SlonkStarStorm::Regard(C, bKnew);
	M.Exit = Way;
	auto Felt = [&](const TCHAR* Tag, float Intensity, const TCHAR* Text) { if (R) { FCrewExperience E; E.Tag = Tag; E.Intensity = Intensity; E.Group = M.Group; E.Place = World; E.Text = Text; E.bCaptainsChoice = true; R->Experience(E); } };
	FString Text = SlonkStarStorm::EndText(C, World, bThere);
	// What it did to a colony of ours is counted; what it did to a world of theirs is to be seen from orbit, at night.
	if (Harm >= EStormHarm::Hard && C.Folk != EStormFolk::Fleet)
	{
		const bool bRuin = Harm == EStormHarm::Ruin;
		if (F && F->ColonyWorlds().Contains(World)) { FString Lost; F->Strike(World, false, Lost, bRuin ? 0.5f : 0.05f); Text += TEXT(" ") + Lost; }
		else if (F) { F->ScarWorld(World, bRuin ? 0.25f : 0.7f); }
	}
	if (bThere) { M.ScienceEarned += 60; }
	M.Standing = Regard;
	ActSaid += (ActSaid.IsEmpty() ? TEXT("") : TEXT(" ")) + Text;
	if (Regard >= 0) { CompleteOutside(M, Harm <= EStormHarm::Slight ? TEXT("it went by") : TEXT("it came"), Text); }
	else
	{
		M.Log.Add(TEXT("      ") + Text);
		Close(M, EMissionState::Failed, Harm <= EStormHarm::Slight ? TEXT("it went by") : TEXT("it came")); Think(M, Regard); ++Failed; PayScience(M, Text);
		Report(FString::Printf(TEXT("%s: failed. Starfleet's regard: %d."), *M.Title, Regard), FLinearColor(1.f, 0.6f, 0.5f));
	}
	Report(Text, Harm <= EStormHarm::Slight ? FLinearColor(0.7f, 1.f, 0.8f) : FLinearColor(1.f, 0.75f, 0.5f), ECrewDepartment::Science);
	if (C.bStands && bThere) { if (AStarshipPawn* Ship = GetWorld() ? CrewedShip() : nullptr) { if (Ship->Systems) { const float Blow = StormBlow * SlonkStarStorm::StrengthThere(C); Ship->Systems->OnHit(Blow, Blow); } } }
	// Those who were told are on the record: a people apart as met, and not by the rules.
	if (C.bWarned && !M.Group.IsNone() && C.Folk != EStormFolk::Settlers && X)
	{
		// (Of the system they live in, wherever the ship has got to by now; and those who thought well of us think no worse of us.)
		const FCatalogueEntry* Home = X->EntryForWorld(World);
		const APlanetBody* Theirs = Home ? nullptr : StormWorld(GetWorld(), World);
		const AStarSystem* Sys = Theirs ? AStarSystem::Nearest(GetWorld(), Theirs->GetActorLocation()) : nullptr;
		const FContactRecord* Before = X->ContactWith(M.Group.ToString());
		X->RecordContact(M.Group.ToString(), Home ? Home->Name() : Sys ? Sys->SystemName : Last.SystemName, FMath::Max(Harm <= EStormHarm::Slight ? 1 : 0, Before ? Before->Relation : -MAX_int32), bApart ? TEXT("Told of a storm off their star by a voice from a ship, before they had left their world") : TEXT("Warned of a storm off their star, with an hour in hand"));
		if (bApart) { Legacy.AddUnique(TEXT("Storm.Told")); Felt(TEXT("Contact.First"), 0.7f, TEXT("A world that thought it was alone was told that it is not, to save it")); }
		else { Felt(TEXT("Contact.Friendly"), 0.5f, Harm <= EStormHarm::Slight ? TEXT("The ship gave a world an hour's warning, and it was enough") : TEXT("The ship gave a world an hour's warning, and it was better than none")); }
	}
	// What the crew make of it.
	const bool bDid = Way != FName(TEXT("Let")) && Way != FName(TEXT("Luck")) && Way != FName(TEXT("Called"));
	if (Harm == EStormHarm::Ruin) { Felt(TEXT("World.Lost"), 0.8f, bDid ? TEXT("What the ship did for them was not enough") : TEXT("The ship stood off and watched a world's lights go out")); }
	else if (Harm == EStormHarm::Hard) { Felt(TEXT("Loss.Civilians"), 0.5f, bDid ? TEXT("What the ship did for them was not quite enough") : TEXT("The ship stood off, and people died of a storm she had seen coming")); }
	else if (bDid) { Felt(TEXT("Rescue"), 0.6f, bApart && !C.bWarned && !C.bSeen ? TEXT("A world was kept safe from its own star, and will never know it") : TEXT("A world was kept safe from its own star")); }
	else if (Way == FName(TEXT("Called"))) { Felt(TEXT("Captain.Fair"), 0.3f, TEXT("The captain worked out that the storm would go by, and let it")); }
	KeepStorms();
	Dirty();
}

double UMissionSubsystem::StormArrives(const FMission& M) const { return Hours() + (M.DeadlineStardate - Stardate()) * 24.0; }

bool UMissionSubsystem::TellsOf(const FString& World, double ArrivesS) const
{
	for (const FMission& M : Missions)
	{
		if (M.Kind == EMissionKind::StarStorm && M.State != EMissionState::Offered && M.TargetName == World && FMath::Abs(StormArrives(M) * 3600.0 - ArrivesS) < 120.0) { return true; }
	}
	return false;
}

void UMissionSubsystem::KeepStorms()
{
	UWorld* W = GetWorld();
	const UCrewRosterSubsystem* R = Roster();
	if (!R) { return; }
	// One that is over and yet to come, by more than the moment it is called over in, was over by a calendar since put back. The
	// star's own comes again at its hour, as the star throws it; the board's is done with for good.
	auto IsPutBack = [this, R](const FMission& M) { return !M.IsOpen() && R->GetExactHours() - StormArrives(M) < -0.01; };
	for (FMission& M : Missions)
	{
		if (M.Kind == EMissionKind::StarStorm && !M.Marks.Contains(TEXT("StarsOwn")) && !M.Marks.Contains(TEXT("DoneWith")) && IsPutBack(M)) { M.Marks.Add(TEXT("DoneWith")); Dirty(); }
	}
	if (!W) { return; }
	TMap<APlanetBody*, float> Lights;
	for (const FMission& M : Missions)
	{
		if (M.Kind != EMissionKind::StarStorm || M.State == EMissionState::Offered) { continue; }
		// (By the whole hours the stardate counts, and the part of one that is past; long gone by, there is nothing to keep but
		// that the lights are on again.)
		const double ArrivesHours = StormArrives(M), Since = R->GetExactHours() - ArrivesHours;
		if (Since > 24.0 * 30.0 || IsPutBack(M) || M.Marks.Contains(TEXT("DoneWith"))) { continue; }
		APlanetBody* P = StormWorld(W, M.TargetName);
		if (!P) { continue; }
		const FStormCase C = SlonkStarStorm::Taken(M.Gauges);
		if (Since < C.LastsHours)
		{
			FWorldStorm S; S.ArrivesS = ArrivesHours * 3600.0; S.LastsS = C.LastsHours * 3600.0; S.SpeedKmS = (float)C.SpeedKmS; S.Strength = SlonkStarStorm::StrengthThere(C);
			S.LeftS = S.ArrivesS - (double)P->GetAurora().OrbitAu * AStarSystem::AuCm / 1.0e5 / FMath::Max(C.SpeedKmS, 100);
			const FWorldStorm& Was = P->GetSentStorm();
			if (!FMath::IsNearlyEqual(Was.ArrivesS, S.ArrivesS, 1.0) || !FMath::IsNearlyEqual(Was.Strength, S.Strength, 0.001f)) { P->SendStorm(S); }
		}
		float& L = Lights.FindOrAdd(P, 1.f); L = FMath::Min(L, SlonkStarStorm::LightsLeft(C, Since));
	}
	// (And a people that has put them out itself, for the length of a night of mourning.)
	if (APlanetBody* P = HushAge >= 0.f ? Hushed.Get() : nullptr) { float& L = Lights.FindOrAdd(P, 1.f); HushStorm = L; L = FMath::Min(L, HushLeaves()); }
	// (And any world whose storm is off the board, or long gone by, has its lights again.)
	for (TActorIterator<APlanetBody> It(W); It; ++It) { const float* L = Lights.Find(*It); It->SetLightsLeft(L ? *L : 1.f); }
}

// ---- an inquest on a burned world ----

FString UMissionSubsystem::InquestText(const FMission& M) const
{
	auto Has = [&M](const TCHAR* Mark) { return M.Marks.Contains(FName(Mark)); };
	const FInquestCase C = SlonkInquest::Taken(M.Gauges);
	const int32 Left = FMath::FloorToInt(FMath::Max(M.HoursLeft, 0.0) + 0.01);
	const FString Her = Has(TEXT("Here")) ? FString::Printf(TEXT("The %s is here, an Orion salvager with a claim on the place, and is waiting for us to have done. If we go, it is hers."), *M.Astern)
		: Has(TEXT("Come")) ? FString::Printf(TEXT("An Orion salvager, the %s, has a claim on the place. Her buoy has told her that we are here, and she will be here herself in %s."), *M.Astern, Left < 1 ? TEXT("less than an hour") : *GlassHours(Left))
		: FString(TEXT("There is a salvager's buoy in orbit of it. It will tell somebody when a ship comes."));
	if (M.Stage > 0)
	{
		FString T = C.Said == FInquestCase::Untold ? FString(TEXT("The log has it that we looked, and cannot say what burned them.")) : FString::Printf(TEXT("The log has it as %s. Whether that is so will not be known today."), SlonkInquest::SaidText(C.Said));
		T += TEXT(" What is to be done with the place is another matter. ") + Her;
		TArray<FString> Lines;
		Lines.Add(TEXT("Reported, with a buoy over it, it is Starfleet's. Their people would go through all of it, and we should hear whether we were right."));
		Lines.Add(TEXT("Left out of the log, with everybody kept off it, it is a grave, and that is all. Nobody would dig there, and nobody would ever be told what is there."));
		Lines.Add(TEXT("The best of it could be brought up in two hours. There is more to be learned from it than from a year of surveys. It would be robbing them; and whatever killed them may be down there still."));
		Lines.Add(TEXT("Or it could be left to her. She says that she knows what there is at a star nobody of ours has been to, and that she would sooner trade than quarrel."));
		for (const FString& L : Lines) { T += TEXT("\n- ") + L; }
		return T;
	}
	FString T = FString(TEXT("There is nobody left to say how it was, and somebody ought to. ")) + Her;
	// What each of the four would leave behind it, and what has been found: which of them it was is the captain's to work out.
	T += TEXT("\nWhat each would leave behind it:");
	T += TEXT("\n- A war among themselves: every city in the same hour, from above, and months of seeing it come.");
	T += TEXT("\n- Somebody from outside: one city and then the next, from above, and no warning.");
	T += TEXT("\n- Their own hands, to stop something: one city and then the next, from below, and they knew.");
	T += TEXT("\n- A thing of their own that failed: every city in the same hour, from below, and nobody ready.");
	T += TEXT("\nWhat there is to go on:");
	TArray<FString> Lines;
	Lines.Add(Has(TEXT("When")) ? FString(TEXT("When they burned. ")) + SlonkInquest::FindingText(C, FInquestCase::When) : FString(TEXT("When they burned. Nobody has dated one city against another.")));
	Lines.Add(Has(TEXT("How")) ? FString(TEXT("Which way the fire went. ")) + SlonkInquest::FindingText(C, FInquestCase::How) : FString(TEXT("Which way the fire went. That is under the glass, and somebody would have to cut down to it.")));
	Lines.Add(Has(TEXT("Ready")) ? FString(TEXT("Whether they knew. ")) + SlonkInquest::FindingText(C, FInquestCase::Ready) : FString(TEXT("Whether they knew. There are streets at the edges that did not burn, and nobody has walked down them.")));
	Lines.Add(Has(TEXT("Record")) ? FString(TEXT("The last thing they wrote. ")) + SlonkInquest::FindingText(C, FInquestCase::Record) + (SlonkInquest::Claim(C) == EBurnedBy::Fever ? TEXT(" Nobody writes that of themselves unless it is so.") : TEXT(" That is what they had been told, and they may have been told wrong.")) : FString(TEXT("The last thing they wrote. It is down there somewhere. It would say what they thought was happening to them, which is not the same thing.")));
	if (Has(TEXT("Metal"))) { Lines.Add(FString(TEXT("What is missing. ")) + SlonkInquest::FindingText(C, FInquestCase::Metal)); }
	if (Has(TEXT("Seasoned"))) { Lines.Add(TEXT("Some of us have done this before, on another world. It will go the faster for it.")); }
	for (const FString& L : Lines) { T += TEXT("\n- ") + L; }
	return T;
}

void UMissionSubsystem::RefreshInquest(FMission& M)
{
	if (FMissionStage* St = M.Stages.IsValidIndex(M.Stage) ? &M.Stages[M.Stage] : nullptr) { St->Text = InquestText(M); }
}

bool UMissionSubsystem::IsInHand(const FMission& M)
{
	// (A beacon's signal keeps, and so does where it points: nothing else waits for it.)
	return M.IsOpen() && M.Source == EMissionSource::Event && M.Kind != EMissionKind::Beacon && ((M.Kind != EMissionKind::Inquest && M.Kind != EMissionKind::Sentry && M.Kind != EMissionKind::Ark && M.Kind != EMissionKind::Hand) || M.Marks.Contains(FName(TEXT("Come"))));
}

bool UMissionSubsystem::InquestBegun(const FMission& M)
{
	const FInquestCase C = SlonkInquest::Taken(M.Gauges);
	return M.Marks.Contains(FName(TEXT("Come"))) || C.Found != 0 || C.Said != FInquestCase::Unsaid;
}

void UMissionSubsystem::StripInquest(FMission& M)
{
	FInquestCase C = SlonkInquest::Taken(M.Gauges); C.Fate = EAshesFate::Stripped; SlonkInquest::Keep(C, M.Gauges);
	EndInquest(M);
	ActSaid.Empty();   // (nobody did anything for it to be the answer to)
}

bool UMissionSubsystem::HasInquestAt(const FString& World) const
{
	for (const FMission& M : Missions) { if (M.Kind == EMissionKind::Inquest && M.TargetName == World) { return true; } }
	return false;
}

int32 UMissionSubsystem::RaiseInquest(const FString& World)
{
	// (Asked every couple of seconds in a system that has one: nothing is drawn, and no number used up, till it is raised.)
	if (!Roster() || World.IsEmpty() || Last.bAtWarp || Last.bUnderFire || Last.bAlongside || IsHeldInTime() || HasInquestAt(World)) { return -1; }
	for (const FMission& M : Missions) { if (IsInHand(M) || (M.IsOpen() && M.Kind == EMissionKind::Inquest)) { return -1; } }
	ForcedTarget = World; ForcedSite.Empty();
	const int32 Id = RaiseEvent(EMissionKind::Inquest);
	ForcedTarget.Empty();
	return Id;
}

void UMissionSubsystem::BeginInquest(FMission& M)
{
	const double Past = Roster() ? Roster()->GetExactHours() - Roster()->GetHours() : 0.0;
	M.Marks.AddUnique(TEXT("Come"));
	if (Remembers(TEXT("Burned.Read"))) { M.Marks.AddUnique(TEXT("Seasoned")); }
	M.PassHours = M.HoursLeft = SlonkInquest::SalvagerHours;
	// (So many hours from now, and not from the whole hour before it.)
	M.DeadlineStardate = Stardate() + (M.PassHours + Past) / 24.0;
	Report(FString::Printf(TEXT("The buoy has seen us, Captain, and has called somebody. An Orion salvager, the %s: she says that %s is hers, and that she will be here in %s."), *M.Astern, *M.TargetName, *GlassHours((int32)SlonkInquest::SalvagerHours)), FLinearColor(1.f, 0.85f, 0.5f), ECrewDepartment::Operations);
	RefreshInquest(M);
	Dirty();
}

void UMissionSubsystem::SalvagerComes(FMission& M)
{
	M.HoursLeft = 0.0; M.Marks.AddUnique(TEXT("Here"));
	Report(FString::Printf(TEXT("The %s is here, Captain. She would like to know when we shall be done with her world. If we leave, she goes down."), *M.Astern), FLinearColor(1.f, 0.85f, 0.5f), ECrewDepartment::Operations);
	SpawnSalvager(M);
	RefreshInquest(M);
	Dirty();
}

void UMissionSubsystem::SpawnSalvager(FMission& M)
{
	// Four kilometres off the starboard bow, where she can be seen and is not run into, and never lower than she has any business to be.
	UWorld* W = GetWorld();
	const APlanetBody* World = StormWorld(W, M.TargetName);
	if (!World) { return; }
	TActorIterator<ASpaceTraffic> It(W); ASpaceTraffic* Traffic = It ? *It : nullptr;
	if (!Traffic) { return; }
	AStarshipPawn* Ours = CrewedShip();
	const FRotationMatrix Way(Ours ? Ours->GetActorRotation() : FRotator::ZeroRotator);
	const FVector Centre = World->GetActorLocation();
	FVector Loc = (Ours ? Ours->GetActorLocation() : Last.Location) + Way.TransformVector(FVector(3.8e5, 1.2e5, 0.4e5));
	const double Least = World->GetRadiusCm() + 6.0e6, R = FVector::Dist(Loc, Centre);
	if (R < Least) { Loc = Centre + (Loc - Centre).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector) * Least; }
	if (ASpaceVessel* V = Traffic->SpawnNamedShip(FString::Printf(TEXT("Orion salvager %s"), *M.Astern), Loc, true)) { V->KeepBy(Ours, World); EventHulls.Add(M.Id, V); }
}

void UMissionSubsystem::InquestAfter(FMission& M, const FMissionOption& O, bool bSuccess)
{
	FInquestCase C = SlonkInquest::Taken(M.Gauges);
	const auto Is = [&O](const TCHAR* N) { return O.Does == FName(N); };
	static const TPair<const TCHAR*, FInquestCase::EFinding> Looks[] = { { TEXT("When"), FInquestCase::When }, { TEXT("How"), FInquestCase::How }, { TEXT("Ready"), FInquestCase::Ready }, { TEXT("Record"), FInquestCase::Record }, { TEXT("Metal"), FInquestCase::Metal } };
	if (bSuccess) { for (const auto& L : Looks) { if (Is(L.Key)) { C.Found |= L.Value; } } }
	if (Is(TEXT("Metal")) && bSuccess && C.Cause == EBurnedBy::Taken) { M.Marks.AddUnique(TEXT("NoMetal")); }
	for (int32 k = 0; k < (int32)EBurnedBy::Count; ++k) { if (Is(*FString::Printf(TEXT("Say%d"), k))) { C.Said = k; } }
	if (Is(TEXT("SayNone"))) { C.Said = FInquestCase::Untold; }
	if (Is(TEXT("Seal")) || (Is(TEXT("SealHer")) && bSuccess)) { C.Fate = EAshesFate::Sealed; }
	else if (Is(TEXT("Quiet")) || (Is(TEXT("QuietHer")) && bSuccess)) { C.Fate = EAshesFate::Quiet; }
	else if (Is(TEXT("SealHer")) || Is(TEXT("QuietHer"))) { C.Fate = EAshesFate::Stripped; }
	else if (Is(TEXT("Rob"))) { C.Fate = EAshesFate::Robbed; }
	else if (Is(TEXT("Let"))) { C.Fate = EAshesFate::Let; }
	SlonkInquest::Keep(C, M.Gauges);
	if (C.Fate != EAshesFate::Open) { EndInquest(M); return; }
	if (M.Marks.Contains(TEXT("Come")) && !M.Marks.Contains(TEXT("Here")) && M.HoursLeft <= 1.0e-3) { SalvagerComes(M); }
	RefreshInquest(M);
	Dirty();
}

void UMissionSubsystem::EndInquest(FMission& M)
{
	UCrewRosterSubsystem* R = Roster();
	const FInquestCase C = SlonkInquest::Taken(M.Gauges);
	const FString World = M.TargetName;
	auto Felt = [&](const TCHAR* Tag, float Intensity, const TCHAR* Text) { if (R) { FCrewExperience E; E.Tag = Tag; E.Intensity = Intensity; E.Place = World; E.Text = Text; E.bCaptainsChoice = true; R->Experience(E); } };
	M.Exit = SlonkInquest::FateName(C.Fate);
	if (SlonkInquest::IsSettled(C)) { M.Marks.AddUnique(TEXT("Settled")); Legacy.AddUnique(TEXT("Burned.Read")); }
	FString Text, Why;
	switch (C.Fate)
	{
	case EAshesFate::Sealed:
		Text = TEXT("It is Starfleet's now, and the dead have a buoy to say whose graves they are."); Why = TEXT("reported, and a buoy set");
		Felt(TEXT("Captain.Fair"), 0.3f, TEXT("The ship stopped to ask what had become of a people, and saw that somebody would look after what is left"));
		break;
	case EAshesFate::Quiet:
		Text = TEXT("There is nothing in the log. Those who were down there have been asked not to talk about it, and have not needed asking."); Why = TEXT("left in peace");
		Legacy.AddUnique(TEXT("Burned.Quiet"));
		Felt(TEXT("Captain.Fair"), 0.5f, TEXT("A dead people were left in peace, and the captain told nobody"));
		break;
	case EAshesFate::Robbed:
		Text = SlonkInquest::HarmText(C.Cause); Why = TEXT("the best of it brought up");
		if (Text.IsEmpty()) { Text = TEXT("Nothing that came up with it has done anybody any harm."); }
		Felt(TEXT("Captain.Unfair"), 0.4f, TEXT("The ship came to ask what had become of a people, and went away with their things"));
		if (C.Cause == EBurnedBy::War) { Legacy.AddUnique(TEXT("Burned.Armed")); }
		if (C.Cause == EBurnedBy::Taken) { Legacy.AddUnique(TEXT("Burned.Called")); }
		break;
	case EAshesFate::Let:
	{
		Text = FString::Printf(TEXT("The %s goes down as we go out."), *M.Astern); Why = TEXT("left to the salvager");
		Felt(TEXT("Captain.Unfair"), 0.3f, TEXT("A dead people's cities were left to a salvager"));
		// Her side of it: a star she knows, that is on no chart of ours.
		UExplorationSubsystem* X = Exploration();
		FRandomStream Draw(M.Id * 7919 + C.Years);
		// (Not one that somebody has told us of already.)
		const FCatalogueEntry* E = nullptr;
		for (int32 Try = 0; X && Try < 12 && !(E && E->Worlds == 0); ++Try) { E = X->PickUnknown(Draw, false); }
		if (E && E->Worlds == 0)
		{
			const FString Told = X->ToldOf(FString(E->Designation));
			if (!Told.IsEmpty()) { Text += TEXT(" She was as good as her word. ") + Told; }
		}
		break;
	}
	default:
		Text = FString::Printf(TEXT("The %s has it to herself."), *M.Astern); Why = TEXT("the salvager has it");
		Felt(TEXT("Captain.Unfair"), 0.2f, TEXT("A dead people's cities were left to a salvager, and nobody had stopped her"));
		break;
	}
	ActSaid += (ActSaid.IsEmpty() ? TEXT("") : TEXT(" ")) + Text;
	if (C.Fate == EAshesFate::Stripped) { Report(Text, FLinearColor(1.f, 0.75f, 0.5f), ECrewDepartment::Operations); }
	M.Standing = SlonkInquest::RegardNow(C);
	// (The word that comes of it later is hours off by the clock, and these are they: see AdvanceSeconds on a calendar begun again.)
	const double Word = SlonkInquest::HoursTillWord(C);
	if (Word > 0.0) { M.FollowAtHours = Hours() + Word; }
	M.HoursLeft = Word;
	if (const TWeakObjectPtr<ASpaceVessel>* Hull = EventHulls.Find(M.Id))
	{
		// (Seen off, she goes: straight up from the world, and off the display.)
		const APlanetBody* Under = StormWorld(GetWorld(), World);
		AProceduralStarship* Her = C.Fate == EAshesFate::Sealed || C.Fate == EAshesFate::Quiet ? Cast<AProceduralStarship>(Hull->Get()) : nullptr;
		if (Her && Under) { Her->KeepBy(nullptr, nullptr); Her->WarpTo(Her->GetActorLocation() + (Her->GetActorLocation() - Under->GetActorLocation()).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector) * 1000.0 * AStarSystem::AuCm); }
		RetireHull(M.Id);
	}
	if (C.Said != FInquestCase::Unsaid) { CompleteOutside(M, Why, Text); }
	else
	{
		M.Log.Add(TEXT("      ") + Text);
		Close(M, EMissionState::Failed, Why); Think(M, M.Standing); ++Failed; PayScience(M, Text);
		Report(FString::Printf(TEXT("%s: nobody has said. Starfleet's regard: %+d."), *M.Title, M.Standing), FLinearColor(1.f, 0.6f, 0.5f));
	}
	// What came up with their things, where what killed them could.
	AStarshipPawn* Ship = C.Fate == EAshesFate::Robbed && GetWorld() ? CrewedShip() : nullptr;
	if (Ship && Ship->Systems)
	{
		if (C.Cause == EBurnedBy::War || C.Cause == EBurnedBy::Works) { Ship->Systems->OnHit(InquestBlow, InquestBlow); }
		if (C.Cause == EBurnedBy::Fever && R)
		{
			TArray<int32> Fit; for (const FCrewMember& Who : R->GetRoster()) { if (!Who.bHead && Who.IsFit() && Who.IsAboard()) { Fit.Add(Who.Id); } }
			for (int32 k = 0; k < 3 && Fit.Num() > 0; ++k) { const int32 At = Rng.RandRange(0, Fit.Num() - 1); Ship->Systems->HurtCrewMember(Fit[At], false, k == 0, World); Fit.RemoveAtSwap(At); }
		}
	}
	Dirty();
}

void UMissionSubsystem::InquestFollows(FMission& M)
{
	// Starfleet's people have been over it; or there is word of the salvager who was.
	M.FollowAtHours = 0.0;
	const FInquestCase C = SlonkInquest::Taken(M.Gauges);
	const int32 By = SlonkInquest::RegardLater(C);
	const bool bSealed = C.Fate == EAshesFate::Sealed, bGood = By > 0 || (By == 0 && !SlonkInquest::IsDangerous(C.Cause));
	const FString Text = SlonkInquest::WordText(C, M.Astern);
	M.Log.Add(FString::Printf(TEXT("%.1f  Word of it: %s"), Stardate(), *Text));
	if (bSealed)
	{
		FStarfleetMessage Msg; Msg.Stardate = Stardate(); Msg.From = TEXT("Starfleet Command"); Msg.Subject = FString::Printf(TEXT("Your report on %s"), *M.TargetName); Msg.MissionId = M.Id; Msg.Text = Text;
		Inbox.Add(Msg);
	}
	Report(bSealed ? FString::Printf(TEXT("Captain, Starfleet has been to %s. %s"), *M.TargetName, *Text) : FString::Printf(TEXT("Captain, there is word of that salvager. %s"), *Text), bGood ? FLinearColor(0.6f, 1.f, 0.6f) : FLinearColor(1.f, 0.75f, 0.5f), ECrewDepartment::Operations);
	if (bSealed && C.Said != FInquestCase::Untold)
	{
		static const TCHAR* Known[] = { TEXT("Burned.War"), TEXT("Burned.Strangers"), TEXT("Burned.Fever"), TEXT("Burned.Works"), TEXT("Burned.Taken") };
		Legacy.AddUnique(SlonkInquest::IsRight(C) ? FName(Known[(int32)C.Cause]) : FName(TEXT("Burned.Wrong")));
	}
	if (UCrewRosterSubsystem* R = Roster())
	{
		FCrewExperience E; E.Place = M.TargetName; E.bCaptainsChoice = true;
		if (bSealed && C.Said == FInquestCase::Untold) { E.Tag = By > 0 ? TEXT("Captain.Fair") : TEXT("Captain.Unfair"); E.Intensity = 0.2f; E.Text = By > 0 ? TEXT("The captain had said that it could not be told what became of a people, and with what was known then it could not") : TEXT("Enough had been found to say what became of a people, and the captain had not said it"); }
		else if (bSealed) { E.Tag = By > 0 ? TEXT("Discovery") : TEXT("Order.Refused"); E.Intensity = By > 0 ? 0.5f : 0.4f; E.Text = By > 0 ? TEXT("It was known at last what had become of a people, and this ship had found it out") : TEXT("The ship had said what became of a people, and had not got it right"); }
		else { E.Tag = SlonkInquest::IsDangerous(C.Cause) ? TEXT("Loss.Civilians") : TEXT("Captain.Unfair"); E.Intensity = 0.4f; E.Text = SlonkInquest::IsDangerous(C.Cause) ? TEXT("A salvager's crew met what had killed a world, and nobody had warned them") : TEXT("A dead people's things were sold a street at a time"); }
		R->Experience(E);
	}
	if (By != 0) { M.Regard = (M.Regard == FMission::NoRegard ? 0 : M.Regard) + By; AddStanding(By, FString::Printf(TEXT("%s: %s"), *M.Title, *M.TargetName)); }
	Dirty();
}

// ---- what still runs over a burned world ----

const FMission* UMissionSubsystem::InquestAt(const FString& World) const
{
	for (const FMission& M : Missions) { if (M.Kind == EMissionKind::Inquest && M.TargetName == World) { return &M; } }
	return nullptr;
}

bool UMissionSubsystem::InquestStirs(const FMission& M) const
{
	// (Where nobody was let dig, nothing is woken. Nor where nobody went, and nobody of ours would hear of it.)
	const FInquestCase C = SlonkInquest::Taken(M.Gauges);
	if (M.IsOpen() || M.State == EMissionState::Expired || M.Marks.Contains(TEXT("Stirred")) || C.Fate == EAshesFate::Open || C.Fate == EAshesFate::Quiet || !SlonkSentry::Leaves(C.Cause)) { return false; }
	for (const FMission& Each : Missions) { if (Each.Kind == EMissionKind::Sentry && Each.TargetName == M.TargetName) { return false; } }
	return true;
}

int32 UMissionSubsystem::RaiseSentry(const FString& World)
{
	// (A call: it finds the ship wherever she is, but for one she could not answer, or would not hear for what she has in hand.)
	if (!Roster() || World.IsEmpty() || Last.bUnderFire || IsHeldInTime() || (Last.bCrippled && StarBy(World) != Last.SystemName)) { return -1; }
	for (const FMission& M : Missions) { if (IsInHand(M) || (M.IsOpen() && M.Kind == EMissionKind::Sentry)) { return -1; } }
	ForcedTarget = World; ForcedSite.Empty();
	const int32 Id = RaiseEvent(EMissionKind::Sentry);
	ForcedTarget.Empty();
	return Id;
}

FString UMissionSubsystem::SentryText(const FMission& M) const
{
	auto Has = [&M](const TCHAR* Mark) { return M.Marks.Contains(FName(Mark)); };
	const FSentryState S = SlonkSentry::Taken(M.Gauges);
	const int32 Left = FMath::FloorToInt(FMath::Max(M.HoursLeft, 0.0) + 0.01);
	FString T = Has(TEXT("Met")) ? FString(TEXT("It is a black ring four hundred metres across, with one eye in it, and it keeps the eye on the ground.")) : FString(TEXT("Nobody knows yet what it is. They had taken it for a wreck."));
	if (S.bUp)
	{
		T += S.People > 0 ? TEXT(" There is nobody under it any longer, and no hurry. There is still what to do about it.") : TEXT(" There is nobody under it any longer. There is still what to do about it.");
		if (Has(TEXT("Low"))) { T += S.bRoused ? TEXT(" The ship is under it herself, and has still to go up past it.") : TEXT(" The ship is under it herself, and has still to go up past it. What is shown it then is what is ordered."); }
	}
	else
	{
		T += S.bDiggers ? TEXT(" The twelve under it had no business to be there, and have one boat between them.") : TEXT(" The twelve under it are Starfleet's, and have one boat between them.");
		if (S.Lost() > 0) { T += FString::Printf(TEXT(" There are *%d* of them left."), S.People); }
		T += TEXT(" It has a hole in it, and will lift once; and what is in its cells is all the heat they have.");
		T += !Has(TEXT("Met")) ? FString(TEXT(" They can make it last till we come, and not much longer.")) : Left < 1 ? FString(TEXT(" The cells are as good as empty. There is time for orders, and for nothing else: they must come now.")) : FString::Printf(TEXT(" There is *%s* of it."), *GlassHours(Left));
	}
	// What the ship herself put down, or what Starfleet's people have found since, is a thing to go on.
	if (const FMission* Was = InquestAt(M.TargetName))
	{
		const FInquestCase C = SlonkInquest::Taken(Was->Gauges);
		T += C.Fate == EAshesFate::Sealed ? FString::Printf(TEXT(" What burned the cities was %s: Starfleet's people have been over it, and are sure."), SlonkInquest::SaidText((int32)C.Cause))
			: C.Said >= 0 ? FString::Printf(TEXT(" By our log what burned the cities was %s. Nobody has been over it since who could say."), SlonkInquest::SaidText(C.Said)) : FString(TEXT(" Nobody has ever said what burned the cities."));
	}
	T += TEXT("\nWhat it does: it knows its own by *three things of five*, and wants each of the three one way and not the other. The five are the lamps, the voice, the drive, the shields, and whether there is one craft or two. With none of the three right it fires at once. With one it looks first. With two it follows a long way, and then fires. With all three it lets a craft by.");
	T += TEXT("\nWhat has gone by it:");
	for (const FSentryTrial& Each : S.Seen) { T += TEXT("\n- ") + SlonkSentry::TrialText(Each); }
	if (S.bHint)
	{
		const FSentryRule R = SlonkSentry::Rule(S.Secret); const ESentrySign By = SlonkSentry::HintOf(R);
		T += FString::Printf(TEXT("\n- The weapon in our hold was made by the same people, and has been asked. One of the three it goes by is this: %s."), SlonkSentry::SignText(By, (R.Ways >> (int32)By & 1) != 0));
	}
	if (S.bEye) { T += FString::Printf(TEXT("\n- There is nothing in it that could take notice of %s."), SlonkSentry::SignName(SlonkSentry::BlindOf(SlonkSentry::Rule(S.Secret)))); }
	const int32 Ways = SlonkSentry::Ways(S);
	T += Ways == 1 ? FString::Printf(TEXT("\n- Of the %d ways it could have been made, *one* fits all that."), SlonkSentry::Rules) : FString::Printf(TEXT("\n- Of the %d ways it could have been made, *%d* fit all that."), SlonkSentry::Rules, Ways);
	if (S.bSetOut) { const FString Sure = SlonkSentry::CertainText(S); T += TEXT("\n- Set out, and what follows from it: ") + (Sure.IsEmpty() ? FString(TEXT("nothing for certain yet.")) : Sure); }
	T += S.bKnown ? TEXT("\nWhat it is:") : TEXT("\nWhat it could be:");
	for (int32 k = 0; k < (int32)ESentryWork::Count; ++k) { if (SlonkSentry::CouldBe(S, (ESentryWork)k)) { T += FString(TEXT("\n- ")) + (S.bKnown ? SlonkSentry::WorkText((ESentryWork)k) : SlonkSentry::CouldText((ESentryWork)k)); } }
	if (!S.bRoused)
	{
		const bool bBy = S.bPassed && SlonkSentry::Rule(S.Secret).Right(S.Shown) == 3;
		T += FString::Printf(TEXT("\nWhat would be shown it now: *%s*.%s"), *SlonkSentry::ShownText(S.Shown), bBy ? TEXT(" It lets that by.") : SlonkSentry::HasShown(S, S.Shown) ? TEXT(" It has been shown that before, and fired.") : TEXT(""));
	}
	else { T += TEXT("\nIt has been fired on, and looks at nothing now before it fires."); }
	T += TEXT("\nWhat to think of:");
	if (!S.bUp)
	{
		if (S.bRoused) { T += S.People <= 8 ? FString(TEXT("\n- If they lift, and it fires on them, none of them will get here.")) : TEXT("\n- If they lift, and it fires on them, eight of them are lost."); }
		else { T += TEXT("\n- If they lift, and it fires on them at once, eight of the twelve are lost. If it looks first, five; if it follows, two."); }
		T += Has(TEXT("Low")) ? TEXT("\n- The ship is down there with them, and has still to go up past it, with them or without them. What is shown it then is what is ordered.")
			: TEXT("\n- The ship could go down for them. Whatever was meant for them would land on her, once for each way it cares about.");
		T += TEXT("\n- If we go, they lift when the cells are empty, showing whatever was ordered last.");
	}
	if (Has(TEXT("Asked")) && !S.bRoused) { T += TEXT("\n- It has asked its question, and will believe what it is told. There is nobody to correct it afterwards."); }
	T += S.bRoused && !S.bUp ? TEXT("\n- Fired on again, it would answer again; and there are people under it.") : S.bUp ? TEXT("\n- Fired on, it would answer. A buoy is only as good as what there is to put on it.") : TEXT("\n- Fired on, it would answer, and after that it would look at nothing before it fired; and there are people under it.");
	return T;
}

void UMissionSubsystem::RefreshSentry(FMission& M)
{
	if (M.Stages.Num() == 0) { return; }
	const FSentryState S = SlonkSentry::Taken(M.Gauges);
	// (An order's own words are what pressing it would order.)
	for (FMissionOption& O : M.Stages[0].Options) { for (int32 k = 0; k < SlonkSentry::SignCount; ++k) { if (O.Does == SlonkSentry::OrderName((ESentrySign)k)) { O.Text = SlonkSentry::OrderText((ESentrySign)k, ((S.Shown >> k) & 1) == 0); } } }
	// (Down there with them already, there is no going down, and nothing yet to be shown.)
	const bool bDown = M.Marks.Contains(TEXT("Low"));
	for (FMissionOption& O : M.Stages[0].Options)
	{
		if (O.Does != FName(TEXT("Fetch"))) { continue; }
		O.Text = bDown ? TEXT("Bring them aboard, down here") : TEXT("Go down for them in the ship, showing that");
		O.SuccessText = bDown ? TEXT("The ship is down there with them, and it is a short walk.") : TEXT("She goes down past it, and stands over the camp while they are brought aboard, and comes up again.");
		O.WrongBlow = bDown ? 0.f : SlonkSentry::BlowOf(ESentryLook::Looked);
		O.Hours = bDown ? 0.f : 1.f;
	}
	M.Stages[0].Text = SentryText(M);
}

void UMissionSubsystem::SpawnSentry(FMission& M)
{
	UWorld* W = GetWorld();
	AStarshipPawn* Ship = W ? CrewedShip() : nullptr;
	const APlanetBody* World = StormWorld(W, M.TargetName);
	ASentry* Body = Ship && World ? ASentry::Spawn(W, Ship, World, M.Id) : nullptr;
	if (Body && SlonkSentry::Taken(M.Gauges).bRoused) { Body->Rouse(); }
}

void UMissionSubsystem::BeginSentry(FMission& M)
{
	const FSentryState S = SlonkSentry::Taken(M.Gauges);
	const bool bBefore = M.Marks.Contains(TEXT("Met"));
	M.Marks.AddUnique(TEXT("Come")); M.Marks.AddUnique(TEXT("Met"));
	if (!bBefore) { M.HoursLeft = SlonkSentry::BoatHours; }
	M.PassHours = S.bUp ? 0.0 : SlonkSentry::BoatHours;
	// (Where she is over it as she comes is where she is: she has not gone by it.)
	if (Last.bClearSpace) { M.Marks.Remove(TEXT("Low")); } else { M.Marks.AddUnique(TEXT("Low")); }
	Report(S.bUp ? FString(TEXT("It is where we left it, Captain, with its eye on the ground.")) : FString::Printf(TEXT("There it is, Captain. A black ring, four hundred metres across, with one eye in it, and the eye is on the ground. Their boat has %s left in its cells."), *GlassHours(FMath::FloorToInt(M.HoursLeft + 0.01))), FLinearColor(1.f, 0.85f, 0.5f), ECrewDepartment::Science);
	RefreshSentry(M);
	Dirty();
}

void UMissionSubsystem::SentryOrder(FMission& M, int32 Sign, FMissionOutcome& Out)
{
	FSentryState S = SlonkSentry::Taken(M.Gauges);
	S.Shown ^= 1 << Sign; SlonkSentry::Keep(S, M.Gauges);
	RefreshSentry(M);
	Out.bSuccess = true; Out.bMissionOver = false; Out.CheckSummary = TEXT("So ordered");
	Out.Text = FString::Printf(TEXT("It would be shown this: %s."), *SlonkSentry::ShownText(S.Shown));
	Dirty();
}

void UMissionSubsystem::SentryBlow(FMission& M, float Blow)
{
	if (Blow <= 0.f) { return; }
	AStarshipPawn* Ship = GetWorld() ? CrewedShip() : nullptr;
	if (ASentry* Body = ASentry::FindByMission(GetWorld(), M.Id)) { Body->FireOnShip(); }
	if (Ship && Ship->Systems) { Ship->Systems->OnHit(Blow, Blow); }
}

FString UMissionSubsystem::SentryUp(FMission& M, FSentryState& S)
{
	// Nobody is under it any longer: those who got here are here, and whatever they have with them.
	S.bUp = true; M.PassHours = 0.0; M.HoursLeft = 0.0;
	M.Marks.Remove(TEXT("Under")); M.Marks.AddUnique(TEXT("Up"));
	UCrewRosterSubsystem* R = Roster();
	auto Felt = [&](const TCHAR* Tag, float Intensity, const FString& Text) { if (R) { FCrewExperience E; E.Tag = Tag; E.Intensity = Intensity; E.Place = M.TargetName; E.Text = Text; E.bCaptainsChoice = true; R->Experience(E); } };
	FString T = S.Lost() == 0 ? FString(TEXT("All twelve of them are aboard, and would like something hot.")) : S.People > 1 ? FString::Printf(TEXT("There are %s of the twelve aboard. Nobody has asked them anything yet."), *SlonkSentry::CountText(S.People)) : S.People == 1 ? FString(TEXT("There is one of the twelve aboard. Nobody has asked anything yet.")) : FString(TEXT("There is nobody left down there to bring up."));
	if (S.Lost() > 0) { Felt(TEXT("Loss.Civilians"), FMath::Min(0.3f + 0.06f * S.Lost(), 0.9f), FString::Printf(TEXT("%d of the twelve under the eye at %s were lost"), S.Lost(), *M.TargetName)); }
	else { Felt(TEXT("Rescue"), 0.7f, FString::Printf(TEXT("Twelve people were got out from under the eye at %s, all of them"), *M.TargetName)); }
	if (S.Work == ESentryWork::Gate && S.People > 0)
	{
		const TCHAR* Ill = S.People > 4 ? TEXT("four of them are") : S.People > 1 ? TEXT("all of them are") : TEXT("that one is");
		if (S.bApart) { T += FString::Printf(TEXT(" By the evening watch %s ill with something that is in nobody's books. They have been kept apart in the bay since they came aboard, and nobody else is."), Ill); }
		else
		{
			T += FString::Printf(TEXT(" By the evening watch %s ill with something that is in nobody's books, and so are three of ours."), Ill);
			AStarshipPawn* Ship = GetWorld() ? CrewedShip() : nullptr;
			if (Ship && Ship->Systems && R)
			{
				TArray<int32> Fit; for (const FCrewMember& Who : R->GetRoster()) { if (!Who.bHead && Who.IsFit() && Who.IsAboard()) { Fit.Add(Who.Id); } }
				for (int32 k = 0; k < 3 && Fit.Num() > 0; ++k) { const int32 At = Rng.RandRange(0, Fit.Num() - 1); Ship->Systems->HurtCrewMember(Fit[At], false, k == 0, M.TargetName); Fit.RemoveAtSwap(At); }
			}
			M.Marks.AddUnique(TEXT("Caught"));
		}
	}
	return T;
}

void UMissionSubsystem::SentryPasses(FMission& M, bool bUp)
{
	// The ship herself has gone down past it, or has come up again: what is ordered to be shown it is what she shows.
	FSentryState S = SlonkSentry::Taken(M.Gauges);
	const ESentryLook L = SlonkSentry::Look(S, S.Shown, bUp);
	FSentryTrial* Before = bUp && S.Seen.Num() > 0 && S.Seen.Last().Who == FSentryTrial::Ship && S.Seen.Last().Shown == S.Shown && S.Seen.Last().Up == ESentryLook::None ? &S.Seen.Last() : nullptr;
	if (!S.bRoused)
	{
		FSentryTrial New; New.Who = FSentryTrial::Ship; New.Shown = S.Shown;
		FSentryTrial& T = Before ? *Before : New;
		(bUp ? T.Up : T.Down) = L;
		// (Shown the same twice, going the same way, it does the same, and the board has it already.)
		if (!Before && !SlonkSentry::HasGone(S, S.Shown, bUp)) { S.Seen.Add(New); }
	}
	if (L == ESentryLook::LetBy) { S.bPassed = true; }
	SlonkSentry::Keep(S, M.Gauges);
	const FString Did = L == ESentryLook::Unmoved ? TEXT("It did not so much as turn, Captain.") : L == ESentryLook::LetBy ? TEXT("It turned to look at us, Captain, and has let us by.") : TEXT("It has fired on us, Captain.");
	M.Log.Add(FString::Printf(TEXT("%.1f  The ship %s past it, showing it this: %s. %s"), Stardate(), bUp ? TEXT("came up") : TEXT("went down"), *SlonkSentry::ShownText(S.Shown), L == ESentryLook::Unmoved ? TEXT("It did not turn.") : L == ESentryLook::LetBy ? TEXT("It let her by.") : TEXT("It fired on her.")));
	const float Blow = SlonkSentry::BlowOf(L);
	Report(Did, Blow > 0.f ? FLinearColor(1.f, 0.6f, 0.5f) : FLinearColor(0.75f, 0.9f, 1.f), ECrewDepartment::Tactical);
	SentryBlow(M, Blow);
	RefreshSentry(M);
	Dirty();
}

void UMissionSubsystem::SentryAfter(FMission& M, const FMissionOption& O, bool bSuccess)
{
	FSentryState S = SlonkSentry::Taken(M.Gauges);
	const auto Is = [&O](const TCHAR* N) { return O.Does == FName(N); };
	auto Say = [&](const FString& Text) { if (Text.IsEmpty()) { return; } ActSaid += (ActSaid.IsEmpty() ? TEXT("") : TEXT(" ")) + Text; M.Log.Add(TEXT("      ") + Text); };
	ASentry* Body = ASentry::FindByMission(GetWorld(), M.Id);
	const bool bLow = !Last.bClearSpace;
	if (Is(TEXT("Probe")))
	{
		const FSentryTrial T = SlonkSentry::Past(S, S.Shown);
		S.Seen.Add(T); S.Probes = FMath::Max(S.Probes - 1, 0);
		if (S.Probes == 0) { M.Marks.AddUnique(TEXT("NoProbes")); }
		if (T.Right() == 3) { S.bPassed = true; }
		Say(SlonkSentry::TrialText(T));
		if (S.Probes == 0) { Say(TEXT("That was the last of the probes that could be spared.")); }
		if (Body) { Body->GoesBy(T); }
	}
	else if (Is(TEXT("Sound")) && bSuccess)
	{
		S.bKnown = S.bEye = true; M.Marks.AddUnique(TEXT("Known")); Legacy.AddUnique(TEXT("Runs.Known"));
		Say(FString(SlonkSentry::WorkText(S.Work)) + FString::Printf(TEXT(" And there is nothing in it that could take notice of %s."), SlonkSentry::SignName(SlonkSentry::BlindOf(SlonkSentry::Rule(S.Secret)))));
	}
	else if (Is(TEXT("Hear")) && bSuccess)
	{
		const FSentryTrial T = SlonkSentry::Second(S);
		S.Seen.Insert(T, FMath::Min(1, S.Seen.Num()));
		Say(SlonkSentry::TrialText(T));
	}
	else if (Is(TEXT("SetOut")))
	{
		S.bSetOut = true;
		const FString Sure = SlonkSentry::CertainText(S);
		Say(Sure.IsEmpty() ? FString(TEXT("Nothing follows from it for certain, yet. It will be kept up as more is seen.")) : Sure);
	}
	else if (Is(TEXT("Bay"))) { S.bApart = true; }
	else if (Is(TEXT("Lift")) || (Is(TEXT("Fetch")) && bLow))
	{
		if (!bLow)   // (what it makes of her going up again is still to come)
		{
			const ESentryLook L = SlonkSentry::Look(S, S.Shown, true);
			FSentryTrial T; T.Who = FSentryTrial::Boat; T.Shown = S.Shown; T.Up = L;
			S.People = FMath::Max(S.People - SlonkSentry::LostTo(L), 0);
			if (!S.bRoused) { S.Seen.Add(T); }
			if (L == ESentryLook::LetBy) { S.bPassed = true; }
			Say(L == ESentryLook::Unmoved ? TEXT("The boat comes up through the haze, and it does not so much as turn.") : L == ESentryLook::LetBy ? TEXT("The boat comes up through the haze. It turns to look at them, for what they say was a very long time, and turns back to the ground.")
				: L == ESentryLook::Followed ? TEXT("The boat comes up through the haze. It turns to look, and follows them nearly all the way, and then it fires.") : L == ESentryLook::Looked ? TEXT("The boat comes up through the haze. It turns to look at them, and fires.") : TEXT("The boat comes up through the haze, and it fires at once."));
			if (Body) { Body->GoesBy(T); }
		}
		Say(SentryUp(M, S));
	}
	else if (Is(TEXT("Fetch")))
	{
		FSentryTrial T; T.Who = FSentryTrial::Ship; T.Shown = S.Shown;
		T.Down = SlonkSentry::Look(S, S.Shown, false); T.Up = SlonkSentry::Look(S, S.Shown, true);
		if (T.Right() == 3 && !S.bRoused) { S.bPassed = true; }
		if (!S.bRoused) { S.Seen.Add(T); }
		// (Roused, it looks at nothing, and what it does says nothing of what it was shown.)
		Say(!S.bRoused ? SlonkSentry::TrialText(T) : T.Down != ESentryLook::Unmoved && T.Up != ESentryLook::Unmoved ? FString(TEXT("It fires on her as she goes down, and again as she comes up."))
			: T.Down != ESentryLook::Unmoved ? FString(TEXT("It fires on her as she goes down, and does not turn when she comes up.")) : FString(TEXT("It does not turn when she goes down, and fires on her as she comes up.")));
		SentryBlow(M, FMath::Min(SlonkSentry::BlowOf(T.Down) + SlonkSentry::BlowOf(T.Up), 90.f));
		Say(SentryUp(M, S));
	}
	else if (Is(TEXT("Meet")))
	{
		// (It is something of its own that goes up to it, or it is not: which way it is going does not come into it.)
		FSentryTrial T; T.Who = FSentryTrial::Came; T.Shown = S.Shown;
		static const ESentryLook By[] = { ESentryLook::AtOnce, ESentryLook::Looked, ESentryLook::Followed, ESentryLook::LetBy };
		T.Down = By[FMath::Clamp(SlonkSentry::Rule(S.Secret).Right(S.Shown), 0, 3)];
		if (T.Down == ESentryLook::LetBy)
		{
			S.bPassed = S.bKnown = true; M.Marks.AddUnique(TEXT("Asked")); M.Marks.AddUnique(TEXT("Known")); Legacy.AddUnique(TEXT("Runs.Known"));
			S.Seen.Add(T); M.ScienceEarned += 40;
			Say(SlonkSentry::AsksText(S.Work)); Say(SlonkSentry::WorkText(S.Work));
			if (Body) { Body->Greet(); }
		}
		else { S.Seen.Add(T); Say(SlonkSentry::TrialText(T)); SentryBlow(M, SlonkSentry::BlowOf(T.Down)); }
	}
	else if (Is(TEXT("TellNone")) || Is(TEXT("TellDone")))
	{
		const bool bEased = Is(TEXT("TellDone"));
		S.Fate = bEased ? ESentryFate::Eased : ESentryFate::Told;
		Say(SlonkSentry::ToldText(S.Work, bEased));
		if (!S.bUp) { Say(TEXT("Nothing fires on their boat as it comes up.")); Say(SentryUp(M, S)); }
	}
	else if (Is(TEXT("Fire")))
	{
		SentryBlow(M, SlonkSentry::BlowOf(ESentryLook::Looked));
		if (bSuccess) { SlonkSentry::Keep(S, M.Gauges); BreakSentry(M); return; }
		SentryRoused(M, S);
		if (!S.bUp) { Say(SentryStrikesCamp(M, S)); }
	}
	else if (Is(TEXT("Mark"))) { S.Fate = ESentryFate::Marked; Say(S.bRoused ? TEXT("The buoy says to keep off, and that it has been fired on. There is nothing now that could be shown it.") : SlonkSentry::IsTellable(S) ? TEXT("The buoy says what to show it, in every language the ship has.") : TEXT("The buoy says to keep off. It cannot say what to show it, for nobody knows.")); }
	SlonkSentry::Keep(S, M.Gauges);
	if (S.Fate != ESentryFate::Open) { EndSentry(M); return; }
	RefreshSentry(M);
	Dirty();
}

void UMissionSubsystem::SentryRoused(FMission& M, FSentryState& S)
{
	S.bRoused = true;
	M.Marks.Remove(TEXT("Quiet"));   // (it is past looking at anything, or being told anything)
	if (ASentry* Body = ASentry::FindByMission(GetWorld(), M.Id)) { Body->Rouse(); }
}

FString UMissionSubsystem::SentryStrikesCamp(FMission& M, FSentryState& S)
{
	S.People = FMath::Max(S.People - 3, 0);
	FString T = FString::Printf(TEXT("It has fired on the camp too. There are %d of them now."), S.People);
	if (S.People == 0) { T = TEXT("It has fired on the camp too. ") + SentryUp(M, S); }
	return T;
}

void UMissionSubsystem::BreakSentry(FMission& M)
{
	FSentryState S = SlonkSentry::Taken(M.Gauges);
	S.Fate = ESentryFate::Broken;
	auto Say = [&](const FString& Text) { ActSaid += (ActSaid.IsEmpty() ? TEXT("") : TEXT(" ")) + Text; M.Log.Add(TEXT("      ") + Text); };
	Say(TEXT("The ring comes apart, and the eye goes out. It had been up there since before there were ships."));
	if (!S.bUp) { Say(SentryUp(M, S)); }
	SlonkSentry::Keep(S, M.Gauges);
	EndSentry(M);
}

void UMissionSubsystem::SentryOutcome(int32 MissionId, ESentryOutcome Outcome)
{
	FMission* MP = nullptr; for (FMission& Each : Missions) { if (Each.Id == MissionId && Each.Kind == EMissionKind::Sentry && Each.State == EMissionState::Active) { MP = &Each; } }
	if (!MP) { return; }
	FMission& M = *MP;
	ActSaid.Empty();
	if (Outcome == ESentryOutcome::Broken) { M.Log.Add(FString::Printf(TEXT("%.1f  The ship's guns broke it up."), Stardate())); BreakSentry(M); if (!ActSaid.IsEmpty()) { Report(ActSaid, FLinearColor(1.f, 0.85f, 0.5f), ECrewDepartment::Tactical); } ActSaid.Empty(); return; }
	// The first shot into it rouses it; and each time it is hurt as badly again it answers, and not only the ship.
	FSentryState S = SlonkSentry::Taken(M.Gauges);
	const bool bFirst = Outcome == ESentryOutcome::Struck;
	SentryRoused(M, S);
	M.Log.Add(FString::Printf(TEXT("%.1f  %s"), Stardate(), bFirst ? TEXT("The ship fired on it, and it answered.") : TEXT("It fired again.")));
	FString Text = bFirst ? FString(TEXT("It has answered, Captain, and it is not looking at anything now before it fires.")) : FString(TEXT("It has fired again, Captain."));
	if (!bFirst && !S.bUp) { Text += TEXT(" ") + SentryStrikesCamp(M, S); }
	SlonkSentry::Keep(S, M.Gauges);
	Report(Text, FLinearColor(1.f, 0.6f, 0.5f), ECrewDepartment::Tactical);
	SentryBlow(M, SlonkSentry::BlowOf(ESentryLook::Followed));
	RefreshSentry(M);
	Dirty();
}

void UMissionSubsystem::LeaveSentry(FMission& M)
{
	FSentryState S = SlonkSentry::Taken(M.Gauges);
	S.Fate = ESentryFate::Left;
	// (They lift by the orders as they stand; what comes of it is not known till there is word.)
	if (!S.bUp) { S.People = FMath::Max(S.People - SlonkSentry::LostTo(SlonkSentry::Look(S, S.Shown, true)), 0); }
	SlonkSentry::Keep(S, M.Gauges);
	EndSentry(M);
	ActSaid.Empty();   // (nobody did anything for it to be the answer to)
}

void UMissionSubsystem::EndSentry(FMission& M)
{
	const FSentryState S = SlonkSentry::Taken(M.Gauges);
	UCrewRosterSubsystem* R = Roster();
	auto Felt = [&](const TCHAR* Tag, float Intensity, const TCHAR* Text) { if (R) { FCrewExperience E; E.Tag = Tag; E.Intensity = Intensity; E.Place = M.TargetName; E.Text = Text; E.bCaptainsChoice = true; R->Experience(E); } };
	M.Exit = SlonkSentry::FateName(S.Fate);
	M.Standing = SlonkSentry::RegardNow(S);
	const double Word = SlonkSentry::HoursTillWord(S);
	if (Word > 0.0) { M.FollowAtHours = Hours() + Word; }
	M.PassHours = 0.0; M.HoursLeft = Word;
	if (SlonkSentry::IsSolved(S)) { M.Marks.AddUnique(TEXT("Solved")); }
	if (ASentry* Body = ASentry::FindByMission(GetWorld(), M.Id)) { Body->End(S.Fate, S.Work); }
	FString Text, Why;
	switch (S.Fate)
	{
	case ESentryFate::Told: Text = TEXT("It was told that there is nobody left."); Why = TEXT("told that there is nobody left"); M.ScienceEarned += S.Work == ESentryWork::Gate ? 150 : 80;
		Felt(TEXT("Captain.Fair"), 0.3f, TEXT("The captain told an old machine the truth, and it stopped")); break;
	case ESentryFate::Eased: Text = TEXT("It was told that it has done what it was for."); Why = TEXT("told that it has done what it was for"); M.ScienceEarned += 80;
		Felt(TEXT("Captain.Fair"), 0.3f, TEXT("The captain thanked an old machine for what it had done")); break;
	case ESentryFate::Broken: Text = TEXT("It is in pieces, and nobody will ever ask it anything."); Why = TEXT("broken up"); break;
	case ESentryFate::Marked: Text = TEXT("It is left where it is, with its eye on the ground."); Why = SlonkSentry::IsTellable(S) ? TEXT("left, with a buoy to say what to show it") : TEXT("left, with a buoy to keep ships off"); break;
	default: Text = S.bUp ? TEXT("It is left where it is, and nobody has been told of it.") : M.Marks.Contains(TEXT("Met")) ? TEXT("There were people under it when we went.") : TEXT("There were people under it, and we did not come.");
		Why = S.bUp ? TEXT("left as it was") : M.Marks.Contains(TEXT("Met")) ? TEXT("gone away from, with people under it") : TEXT("not gone to, with people under it");
		if (!S.bUp) { Felt(TEXT("Loss.Civilians"), 0.6f, M.Marks.Contains(TEXT("Met")) ? TEXT("The ship went away from people who had called to her") : TEXT("The ship did not come to twelve people who had called to her")); } break;
	}
	// (What it was told has just been said, with what it did.)
	if (S.Fate != ESentryFate::Told && S.Fate != ESentryFate::Eased) { ActSaid += (ActSaid.IsEmpty() ? TEXT("") : TEXT(" ")) + Text; }
	if (S.Fate == ESentryFate::Left) { Report(Text, FLinearColor(1.f, 0.75f, 0.5f), ECrewDepartment::Operations); }
	if (S.Fate == ESentryFate::Left && !S.bUp)
	{
		M.Log.Add(TEXT("      ") + Text);
		Close(M, EMissionState::Failed, Why); Think(M, M.Standing); ++Failed; PayScience(M, Text);
		Report(FString::Printf(TEXT("%s: %s. Starfleet's regard: %+d."), *M.Title, *Why, M.Standing), FLinearColor(1.f, 0.6f, 0.5f));
	}
	else { CompleteOutside(M, Why, Text); }
	Dirty();
}

void UMissionSubsystem::SentryFollows(FMission& M)
{
	M.FollowAtHours = 0.0;
	const FSentryState S = SlonkSentry::Taken(M.Gauges);
	const int32 By = SlonkSentry::RegardLater(S);
	const FString Text = SlonkSentry::WordText(S, M.TargetName);
	if (Text.IsEmpty()) { return; }
	M.Log.Add(FString::Printf(TEXT("%.1f  Word of it: %s"), Stardate(), *Text));
	FStarfleetMessage Msg; Msg.Stardate = Stardate(); Msg.From = TEXT("Starfleet Command"); Msg.Subject = FString::Printf(TEXT("What was over %s"), *M.TargetName); Msg.MissionId = M.Id; Msg.Text = Text;
	Inbox.Add(Msg);
	Report(FString::Printf(TEXT("Captain, there is word from %s. %s"), *M.TargetName, *Text), By > 0 ? FLinearColor(0.6f, 1.f, 0.6f) : FLinearColor(1.f, 0.75f, 0.5f), ECrewDepartment::Operations);
	if (UCrewRosterSubsystem* R = Roster())
	{
		FCrewExperience E; E.Place = M.TargetName; E.bCaptainsChoice = true; E.Intensity = 0.4f;
		E.Tag = By > 0 ? TEXT("Discovery") : TEXT("Loss.Civilians");
		E.Text = By > 0 ? TEXT("There was good word of the old machine that the ship had dealt with") : TEXT("There was bad word of the old machine that the ship had been to");
		R->Experience(E);
	}
	if (By != 0) { M.Regard = (M.Regard == FMission::NoRegard ? 0 : M.Regard) + By; AddStanding(By, FString::Printf(TEXT("%s: %s"), *M.Title, *M.TargetName)); }
	Dirty();
}

// ---- where they went ----

TArray<FArkPlace> UMissionSubsystem::ArkChart() const
{
	// Our own first, by the sky's own table, and then the catalogue's in its own order: a star keeps its place whatever it is called.
	const UWorld* W = GetWorld();
	const ASlonkGameMode* G = W ? W->GetAuthGameMode<ASlonkGameMode>() : nullptr;
	if (!G) { G = GetDefault<ASlonkGameMode>(); }
	TArray<FArkPlace> Out;
	auto Add = [&Out](const FString& Name, const FStarSystemSpec& Spec, bool bOurs)
	{
		FArkPlace& P = Out.AddDefaulted_GetRef();
		P.Name = Name; P.At = AStarSystem::DirectionFromSky(Spec.RightAscensionHours, Spec.DeclinationDeg) * (double)Spec.DistanceLy;
		P.Sun = Spec.StarClass; P.Other = Spec.CompanionClass; P.Kind = AStarSystem::StellarKindFor(Spec); P.bOurs = bOurs;
	};
	FStarSystemSpec Home; Home.DistanceLy = 0.f; Home.StarClass = EStarClass::G; Home.CompanionClass = EStarClass::None;
	Add(G->HomeSystemName, Home, true); Out[0].Kind = EStellarKind::Ordinary;
	for (const FStarSystemSpec& Spec : G->StarSystems) { Add(Spec.Name, Spec, true); }
	if (const UExplorationSubsystem* X = Exploration()) { for (const FCatalogueEntry& E : X->GetCatalogue()) { Add(E.Name(), E.Spec, false); } }
	return Out;
}

TArray<FArkPlace> UMissionSubsystem::ArkPlaces(int32 Hers) const
{
	TArray<FArkPlace> Chart = ArkChart();
	const UFrontierSubsystem* F = Frontier();
	for (int32 i = 0; i < Chart.Num(); ++i) { Chart[i].bOurs |= i != Hers && F && F->InSystem(Chart[i].Name).Num() > 0; }
	return Chart;
}

FArkCase UMissionSubsystem::ArkStarFor(const FString& World) const
{
	// Not where the ship is, nor where there are people of ours by now, nor where another such ship was. And rather a star that she has
	// not been all over already: something a mile long would have been seen.
	const TArray<FArkStar> Sky = SlonkArk::Sky(ArkPlaces(INDEX_NONE), StarBy(World));
	const APlanetBody* Body = StormWorld(GetWorld(), World);
	const uint32 Seed = Body ? Body->GetAurora().Seed : GetTypeHash(World);
	const UExplorationSubsystem* X = Exploration();
	TSet<int32> Not, Rather;
	for (int32 i = 0; i < Sky.Num(); ++i)
	{
		const FString& Star = Sky[i].Name;
		if (Star == Last.SystemName) { Not.Add(i); }
		if (const FCatalogueEntry* E = X ? X->Find(Star) : nullptr; E && E->State == EChartState::Surveyed) { Rather.Add(i); }
	}
	for (const FMission& M : Missions) { if (M.Kind == EMissionKind::Ark) { Not.Add(SlonkArk::Taken(M.Gauges).Star); } }
	const FArkCase Best = SlonkArk::Choose(Sky, Seed, Not.Union(Rather));
	return Best.Star != INDEX_NONE ? Best : SlonkArk::Choose(Sky, Seed, Not);
}

TArray<FArkStar> UMissionSubsystem::ArkSky(const FMission& M) const { return SlonkArk::Sky(ArkPlaces(SlonkArk::Taken(M.Gauges).Star), StarBy(M.Site)); }

TArray<FArkStar> UMissionSubsystem::ArkMight(const FMission& M) const
{
	const FArkCase C = SlonkArk::Taken(M.Gauges);
	TArray<FArkStar> Out;
	if (M.Kind != EMissionKind::Ark || M.Stage != 0 || !C.bSky) { return Out; }
	const TArray<FArkStar> Sky = ArkSky(M);
	for (int32 i = 0; i < Sky.Num(); ++i) { if ((C.Been & (1 << i)) == 0 && (C.bWorked ? SlonkArk::CouldBe(Sky, C, i) : SlonkArk::InReach(Sky, C, i))) { Out.Add(Sky[i]); } }
	Out.StableSort([](const FArkStar& A, const FArkStar& B) { return A.Ly < B.Ly; });
	return Out;
}

double UMissionSubsystem::ArkDays(const FMission& M) const { return FMath::Max(Stardate() - M.OfferedStardate, M.ComeDays); }

bool UMissionSubsystem::BookTurnsUp(const FMission& M) const
{
	// (Where nobody was let go and look, nobody finds it. Nor is there one from a world that nobody got away from.)
	if (M.IsOpen() || M.State == EMissionState::Expired || M.Marks.Contains(FName(TEXT("Booked")))) { return false; }
	const bool bRing = M.Kind == EMissionKind::Sentry;
	const FMission* Was = bRing ? InquestAt(M.TargetName) : &M;
	if (!Was) { return false; }
	const FInquestCase Q = SlonkInquest::Taken(Was->Gauges);
	if (!SlonkArk::Leaves(Q.Cause) || Q.Fate == EAshesFate::Open || Q.Fate == EAshesFate::Quiet) { return false; }
	if (bRing) { const FSentryState S = SlonkSentry::Taken(M.Gauges); if (S.Fate == ESentryFate::Open || S.People <= 0) { return false; } }
	// (Something is still to wake there, and it is with the last word of that.)
	else if (SlonkSentry::Leaves(Q.Cause)) { return false; }
	for (const FMission& Each : Missions) { if (Each.Kind == EMissionKind::Ark && Each.Site == M.TargetName) { return false; } }
	return true;
}

int32 UMissionSubsystem::RaiseArk(const FString& World)
{
	if (!Roster() || World.IsEmpty() || Last.bUnderFire || IsHeldInTime()) { return -1; }
	for (const FMission& M : Missions) { if (IsInHand(M) || (M.IsOpen() && M.Kind == EMissionKind::Ark)) { return -1; } }
	if (ArkStarFor(World).Star == INDEX_NONE) { return -2; }
	ForcedTarget = World; ForcedSite.Empty();
	const int32 Id = RaiseEvent(EMissionKind::Ark);
	ForcedTarget.Empty();
	return Id;
}

void UMissionSubsystem::BookFollows(int32 Index)
{
	// (There may be one more on the board after it, and this one somewhere else by then.)
	const FString World = Missions[Index].TargetName;
	if (RaiseArk(World) == -1) { return; }   // (asked again)
	FMission& Was = Missions[Index]; Was.Marks.Remove(TEXT("Finding")); Was.Marks.AddUnique(TEXT("Booked")); Was.FollowAtHours = Was.HoursLeft = 0.0; Dirty();
}

FString UMissionSubsystem::ArkText(const FMission& M) const
{
	auto Has = [&M](const TCHAR* Mark) { return M.Marks.Contains(FName(Mark)); };
	const FArkCase C = SlonkArk::Taken(M.Gauges);
	const TArray<FArkStar> Sky = ArkSky(M);
	FString T;
	if (M.Stage == 0)
	{
		const int32 Days = FMath::FloorToInt32(ArkDays(M) + 0.01);
		T = FString::Printf(TEXT("Some of them got away. There was a ship, a mile long, and *four thousand* people went in her; and this is the book of her, kept by those who had built her and were not going. It says where she went, by the names that they had for the stars. She was slow, and she has had %d years."), M.Secret);
		T += FString::Printf(TEXT(" The *%s*, an Orion salvager, has read it too. She sells people their own things back, and what cannot pay she sells to somebody else. She does not know which star it is either."), *M.Astern);
		T += Days <= 0 ? FString(TEXT(" The book was opened today.")) : FString::Printf(TEXT(" It is *%d %s* since the book was opened."), Days, Days == 1 ? TEXT("day") : TEXT("days"));
		T += TEXT("\nWhat the book has of the star:");
		int32 Unread = 0;
		for (int32 k = 0; k < (int32)EArkLine::Count; ++k) { if (C.Has((EArkLine)k)) { T += TEXT("\n- ") + SlonkArk::LineText(Sky, C, (EArkLine)k); } else { ++Unread; } }
		if (Unread > 0) { T += FString::Printf(TEXT("\n- There %s more of it that nobody can read yet."), Unread == 1 ? TEXT("is one page") : *FString::Printf(TEXT("are %s pages"), Unread == 2 ? TEXT("two") : TEXT("three"))); }
		if (!C.bSky) { T += TEXT("\nNobody has laid their sky over our chart yet. How far a star was from them, how bright it stood and how far from the others, is not what it is from here."); }
		else
		{
			T += C.bWorked ? TEXT("\nWhat it could be, by all of that, as they saw it:") : TEXT("\nWhat is on our chart that she could have reached, as they saw it:");
			for (const FArkStar& Each : ArkMight(M)) { T += TEXT("\n- ") + SlonkArk::RowText(Each); }
			T += TEXT("\nStars that people of ours live by are left out: she would have been seen.");
		}
		FString Been; for (int32 i = 0; i < Sky.Num(); ++i) { if ((C.Been & (1 << i)) != 0) { Been += (Been.IsEmpty() ? TEXT("") : TEXT(", ")) + Sky[i].Name; } }
		if (!Been.IsEmpty()) { T += FString::Printf(TEXT("\nWhere we have been, and she is not: *%s*."), *Been); }
		T += TEXT("\nWhat to think of:");
		T += TEXT("\n- There is nobody to ask whether it is right. The only way to know is to go there.");
		T += FString::Printf(TEXT("\n- If the %s is there first she will take them off, a hold at a time, for as long as nobody stops her."), *M.Astern);
		T += FString::Printf(TEXT("\n- *%d days* after the book was opened it will be too late to go."), (int32)SlonkArk::DaysToFind);
		if (Has(TEXT("Pages")) && !Has(TEXT("AllRead"))) { T += FString::Printf(TEXT("\n- The %s has every page of it, and would sell them to us. Starfleet would be paying, and would remark on it."), *M.Astern); }
		return T;
	}
	T = SlonkArk::HerText(C);
	if (M.Stage == 1)
	{
		if (C.People < FArkCase::Started) { T += FString::Printf(TEXT(" The %s was here before us, and there are *%d* fewer in her than there were."), *M.Astern, FArkCase::Started - C.People); }
		T += TEXT("\nWhat is known of her:");
		if (!Has(TEXT("Hailed")) && !C.bLooked) { T += TEXT("\n- Nothing. She has been lying here for longer than there have been ships to find her."); }
		if (Has(TEXT("Hailed"))) { T += TEXT("\n- ") + SlonkArk::HailText(C.Cause); }
		if (C.bLooked) { T += TEXT("\n- ") + SlonkArk::LookText(C.Cause); }
		T += C.bSure ? FString::Printf(TEXT("\n- What burned their home was *%s*: Starfleet's people have been over it, and are sure."), SlonkInquest::SaidText((int32)C.Cause))
			: C.Said >= 0 ? FString::Printf(TEXT("\n- By our log what burned their home was *%s*. Nobody has been over it since who could say."), SlonkInquest::SaidText(C.Said)) : FString(TEXT("\n- Nobody has ever said what burned their home."));
		T += TEXT("\nWhat to think of:");
		T += TEXT("\n- They left while it was happening, or just before. What it was they have with them, in one way or another.");
		T += TEXT("\n- How she is gone aboard cannot be taken back. Done wrong, it is they who pay for it first.");
		T += TEXT("\n- If we go to warp, we have left them.");
		return T;
	}
	T += TEXT("\n") + SlonkArk::AboardText(C);
	const bool bRight = SlonkArk::IsLogRight(C);
	if (!Has(TEXT("Told")))
	{
		T += TEXT("\nThey ask what became of home. They have a day for asking it, and have asked on every one of them.");
		if (C.Said >= 0 && !bRight) { T += FString::Printf(TEXT(" Our log says that it was %s. Nobody who had seen this ship would say so: it was *%s*."), SlonkInquest::SaidText(C.Said), SlonkInquest::SaidText((int32)C.Cause)); }
		else if (!bRight) { T += FString::Printf(TEXT(" Our log could not say. Having seen this ship, it can: it was *%s*."), SlonkInquest::SaidText((int32)C.Cause)); }
		T += TEXT("\nWhat to think of:");
		T += TEXT("\n- What they are told is what they will have. There is nobody else to ask, and they will write it down.");
		if (!bRight) { T += C.Said >= 0 ? TEXT("\n- To put it right, we should have to put our own log right too. Starfleet has read it, and would remark on it.") : TEXT("\n- To tell them what it was, we should have to put it in our own log first. Starfleet has read that log as it is, and would remark on it."); }
		if (C.Cause == EBurnedBy::Works) { T += TEXT("\n- They do not know what it was that they were warming their hands at."); }
		T += TEXT("\n- If we go to warp, we have left them.");
		return T;
	}
	T += FString::Printf(TEXT("\nThey have been told: %s."), C.Word == EArkWord::Nothing ? TEXT("that home does not answer") : C.Word == EArkWord::Gone ? TEXT("that there is nobody there") : *FString::Printf(TEXT("that it was %s"), SlonkInquest::SaidText(C.Word == EArkWord::Log ? SlonkArk::LogSays(C) : (int32)C.Cause)));
	T += TEXT("\nNow it is where they go. What to think of:");
	T += C.Place == EAshesFate::Sealed ? FString::Printf(TEXT("\n- %s has been kept, with a buoy over it. It is glass, mostly. It is theirs."), *M.Site)
		: C.Place == EAshesFate::Robbed ? FString::Printf(TEXT("\n- %s is glass, and the best of what was under it is in our hold."), *M.Site) : FString::Printf(TEXT("\n- %s is glass, and what was under it has been sold."), *M.Site);
	T += Has(TEXT("Ground")) ? FString(TEXT("\n- There is ground here that they could live on. It has nobody on it. They have never stood on any.")) : FString(TEXT("\n- There is no ground here that anybody could live on, or none that is not somebody's."));
	T += C.Cause == EBurnedBy::Fever ? TEXT("\n- They could not be let out among other people, and they know it.") : C.Cause == EBurnedBy::Works ? TEXT("\n- Whatever they are given to keep warm by, it had better not be what they had.") : C.Cause == EBurnedBy::War ? TEXT("\n- Wherever they go, both halves of them go there.") : TEXT("\n- They have not been looked at by strangers before. They would rather not be, much.");
	T += SlonkArk::IsBroken(C) ? TEXT("\n- She has no engine to be mended. If nobody takes them off her, this is where they stay.") : TEXT("\n- The next star that would do for them is nine hundred years off, as she goes. She would have to be mended first.");
	T += TEXT("\n- A buoy costs nobody anything today. Starfleet would ask at once why that was all, and again when it heard how they were found.");
	T += TEXT("\n- If we go to warp, we have left them, whatever they have been told.");
	return T;
}

void UMissionSubsystem::RefreshArk(FMission& M)
{
	if (FMissionStage* St = M.Stages.IsValidIndex(M.Stage) ? &M.Stages[M.Stage] : nullptr) { St->Text = ArkText(M); }
}

void UMissionSubsystem::AdvanceArk(FMission& M, const FMissionShipState& Ship, bool bFirstLook, bool bLook)
{
	// (No word of anything reaches a ship held in a loop in time, nor do the days run out on her there.)
	if (IsHeldInTime()) { M.DeadlineStardate = FMath::Max(M.DeadlineStardate, Stardate() + 1.0 / 24.0); }
	if (M.Stage == 0)
	{
		// The days are the calendar's; one begun again between sessions takes none of them back.
		const int32 Was = FMath::FloorToInt32(M.ComeDays + 0.01);
		const double Now = Stardate() - M.OfferedStardate;
		if (Now < M.ComeDays - 1.0e-3) { M.OfferedStardate = Stardate() - M.ComeDays; M.DeadlineStardate = M.OfferedStardate + SlonkArk::DaysToFind; Dirty(); } else { M.ComeDays = Now; }
		if (FMath::FloorToInt32(M.ComeDays + 0.01) != Was) { RefreshArk(M); Dirty(); }
		// Come to a star, she is there or she is not. (IsArkBy: nothing else comes up there first.)
		if (!Ship.bAtWarp && !IsHeldInTime() && !Ship.SystemName.IsEmpty() && bLook)
		{
			const TArray<FArkStar> Sky = ArkSky(M);
			FArkCase C = SlonkArk::Taken(M.Gauges);
			const int32 Here = Sky.IndexOfByPredicate([&Ship](const FArkStar& S) { return S.Name == Ship.SystemName; });
			if (Here != INDEX_NONE && Here == C.Star) { FindArk(M); return; }
			if (Here != INDEX_NONE && SlonkArk::InReach(Sky, C, Here))
			{
				C.Been |= 1 << Here; SlonkArk::Keep(C, M.Gauges);
				const FString Text = FString::Printf(TEXT("She is not here, Captain. Nothing like her has ever stopped at %s."), *Sky[Here].Name);
				M.Log.Add(FString::Printf(TEXT("%.1f  %s was looked over for her. She is not there."), Stardate(), *Sky[Here].Name));
				Report(Text, FLinearColor(1.f, 0.75f, 0.5f), ECrewDepartment::Science);
				RefreshArk(M); Dirty();
			}
		}
		if (Stardate() > M.DeadlineStardate) { FArkCase C = SlonkArk::Taken(M.Gauges); C.Fate = EArkFate::Missed; SlonkArk::Keep(C, M.Gauges); EndArk(M); }
		return;
	}
	const bool bThere = IsAtTarget(M) && (!Ship.bAtWarp || IsDriveCold());
	// (Taken up again she is somewhere else, and nobody ordered her away: there are the days to come back in.)
	if (bFirstLook && !bThere)
	{
		M.Marks.Remove(TEXT("Come")); M.ComeDays = DaysToCome(M); M.DeadlineStardate = Stardate() + M.ComeDays; Dirty();
	}
	if (!M.Marks.Contains(TEXT("Come")))
	{
		M.DeadlineStardate = FMath::Min(M.DeadlineStardate, Stardate() + M.ComeDays);
		if (bThere && !IsHeldInTime()) { M.Marks.AddUnique(TEXT("Come")); HelmStop = EHelmStop::Rote; Report(TEXT("She is where we left her, Captain, and as she was."), FLinearColor(0.75f, 0.9f, 1.f), ECrewDepartment::Science); Dirty(); }
		else if (Stardate() > M.DeadlineStardate) { LeaveArk(M); }
		return;
	}
	if (!bThere) { LeaveArk(M); return; }
	M.DeadlineStardate = Stardate() + 1.0;
	if (bLook && GetWorld() && !AArk::FindByMission(GetWorld(), M.Id))
	{
		const FArkCase C = SlonkArk::Taken(M.Gauges);
		AArk* Body = AArk::Spawn(GetWorld(), CrewedShip(), C.Cause, SlonkArk::IsBroken(C), M.Id);
		if (Body && C.Way != EArkWay::None) { Body->PutOut(); }
		if (Body) { Body->SetDark(SlonkArk::IsHiding(C, M.Marks.Contains(TEXT("Hailed")))); }
	}
}

void UMissionSubsystem::FindArk(FMission& M)
{
	FArkCase C = SlonkArk::Taken(M.Gauges);
	const TArray<FArkStar> Sky = ArkSky(M);
	C.People = SlonkArk::PeopleAfter(C, ArkDays(M));
	SlonkArk::Keep(C, M.Gauges);
	M.TargetKind = EMissionTarget::System; M.TargetName = Sky.IsValidIndex(C.Star) ? Sky[C.Star].Name : Last.SystemName;
	M.Stage = 1; M.ScienceEarned += 120;
	HelmStop = EHelmStop::Rote;   // (a leg of the autopilot that is not done would go to warp again, and that is going away from her)
	M.Marks.AddUnique(TEXT("Come")); M.Marks.AddUnique(TEXT("Found"));
	M.DeadlineStardate = Stardate() + 1.0;
	const FString Rival = SlonkArk::RivalText(C, M.Astern);
	const FString Text = TEXT("There is something here, Captain. It is a mile long, and as cold as a stone, and there is a drum in the middle of it that turns. That is her. She got here.");
	M.Log.Add(FString::Printf(TEXT("%.1f  She was found, at %s. %s"), Stardate(), *M.TargetName, *Rival));
	Report(Rival.IsEmpty() ? Text : Text + TEXT(" ") + Rival, FLinearColor(0.7f, 1.f, 0.8f), ECrewDepartment::Science);
	if (UCrewRosterSubsystem* R = Roster()) { FCrewExperience E; E.Tag = TEXT("Discovery"); E.Intensity = 0.7f; E.Place = M.TargetName; E.bCaptainsChoice = true; E.Text = FString::Printf(TEXT("The ship that the people of %s had got away in was found, and there were people in her"), *M.Site); R->Experience(E); }
	RefreshArk(M);
	Dirty();
}

void UMissionSubsystem::ArkAfter(FMission& M, const FMissionOption& O, bool bSuccess)
{
	FArkCase C = SlonkArk::Taken(M.Gauges);
	const auto Is = [&O](const TCHAR* N) { return O.Does == FName(N); };
	auto Say = [&](const FString& Text) { if (Text.IsEmpty()) { return; } ActSaid += (ActSaid.IsEmpty() ? TEXT("") : TEXT(" ")) + Text; M.Log.Add(TEXT("      ") + Text); };
	AArk* Body = AArk::FindByMission(GetWorld(), M.Id);
	static const TPair<const TCHAR*, EArkWay> Ways[] = { { TEXT("Door"), EArkWay::Door }, { TEXT("Ends"), EArkWay::Ends }, { TEXT("Dark"), EArkWay::Dark }, { TEXT("Suits"), EArkWay::Suits }, { TEXT("Engine"), EArkWay::Engine } };
	static const TPair<const TCHAR*, EArkWord> Words[] = { { TEXT("TellLog"), EArkWord::Log }, { TEXT("TellTrue"), EArkWord::True }, { TEXT("TellGone"), EArkWord::Gone }, { TEXT("TellNothing"), EArkWord::Nothing } };
	if (Is(TEXT("Read")) && bSuccess)
	{
		for (int32 k = 0; k < (int32)EArkLine::Count; ++k) { if (!C.Has((EArkLine)k)) { C.Lines |= 1 << k; Say(SlonkArk::LineText(ArkSky(M), C, (EArkLine)k)); break; } }
	}
	else if (Is(TEXT("Sky"))) { C.bSky = true; }
	else if (Is(TEXT("Buy")))
	{
		const TArray<FArkStar> Sky = ArkSky(M);
		for (int32 k = 0; k < (int32)EArkLine::Count; ++k) { if (!C.Has((EArkLine)k)) { C.Lines |= 1 << k; Say(SlonkArk::LineText(Sky, C, (EArkLine)k)); } }
		Think(M, -5);
	}
	else if (Is(TEXT("Work")))
	{
		C.bWorked = true;
		const TArray<FArkStar> Sky = ArkSky(M);
		TArray<FString> Can; for (int32 i = 0; i < Sky.Num(); ++i) { if (SlonkArk::CouldBe(Sky, C, i)) { Can.Add(Sky[i].Name); } }
		Say(Can.Num() == 1 ? FString::Printf(TEXT("It is %s, or it is nothing that is on our chart."), *Can[0]) : FString::Printf(TEXT("It could be any of these: %s. More of the book would leave fewer."), *FString::Join(Can, TEXT(", "))));
	}
	else if (Is(TEXT("Hail"))) { Say(SlonkArk::HailText(C.Cause)); }
	else if (Is(TEXT("Look"))) { C.bLooked = true; Say(SlonkArk::LookText(C.Cause)); }
	for (const auto& W : Ways)
	{
		if (!Is(W.Key)) { continue; }
		C.Way = W.Value;
		if (W.Value != SlonkArk::SafeWay(C.Cause))
		{
			const int32 Lost = SlonkArk::LostBy(C, W.Value), Hurt = SlonkArk::HurtBy(C, W.Value); const float Blow = SlonkArk::BlowBy(C, W.Value);
			Say(SlonkArk::HarmText(C.Cause)); C.People -= Lost;
			if (Lost > 0) { Say(FString::Printf(TEXT("There are %d of them the fewer for it."), Lost)); }
			UCrewRosterSubsystem* R = Roster(); AStarshipPawn* Ours = GetWorld() ? CrewedShip() : nullptr;
			if (R && Lost > 0) { FCrewExperience E; E.Tag = TEXT("Loss.Civilians"); E.Intensity = 0.8f; E.Place = M.TargetName; E.bCaptainsChoice = true; E.Text = FString::Printf(TEXT("%d of those in the old ship at %s died of how they were come to"), Lost, *M.TargetName); R->Experience(E); }
			if (R && Ours && Ours->Systems && Hurt > 0)
			{
				TArray<int32> Fit; for (const FCrewMember& Who : R->GetRoster()) { if (!Who.bHead && Who.IsFit() && Who.IsAboard()) { Fit.Add(Who.Id); } }
				for (int32 k = 0; k < Hurt && Fit.Num() > 0; ++k) { const int32 At = Rng.RandRange(0, Fit.Num() - 1); Ours->Systems->HurtCrewMember(Fit[At], false, k == 0, M.TargetName); Fit.RemoveAtSwap(At); }
			}
			if (Ours && Ours->Systems && Blow > 0.f) { Ours->Systems->OnHit(Blow, Blow); }
			if (Body && Blow > 0.f) { Body->Flare(C.Cause == EBurnedBy::Works); }
		}
		else if (Body) { Body->PutOut(); }
		if (!SlonkArk::IsBroken(C)) { M.Marks.AddUnique(TEXT("Engine")); }
		M.Log.Add(TEXT("      ") + SlonkArk::AboardText(C));   // (the board has it from now on)
		if (SlonkArk::LogSays(C) >= 0) { M.Marks.AddUnique(TEXT("Log")); }
		if (!SlonkArk::IsLogRight(C)) { M.Marks.AddUnique(TEXT("Wrong")); }
		FString Ground; if (const UFrontierSubsystem* F = Frontier(); F && F->CanSettle(M.TargetName, Ground)) { M.Marks.AddUnique(TEXT("Ground")); }
	}
	for (const auto& W : Words) { if (Is(W.Key)) { C.Word = W.Value; Say(SlonkArk::ToldText(C)); } }
	if (Body) { Body->SetDark(SlonkArk::IsHiding(C, Is(TEXT("Hail")) || M.Marks.Contains(TEXT("Hailed")))); }
	if (Is(TEXT("Home"))) { C.Fate = EArkFate::Home; }
	else if (Is(TEXT("Settle")))
	{
		// (The ground was looked at when she was gone aboard. The captain can have had it settled since.)
		FString Ground; const UFrontierSubsystem* F = Frontier();
		if (F && F->CanSettle(M.TargetName, Ground)) { C.Fate = EArkFate::Settled; }
		else { M.Marks.Remove(TEXT("Ground")); Say(TEXT("Then somebody sees smoke in it. There are people there already, and they are ours.")); }
	}
	else if (Is(TEXT("Mend")) && bSuccess) { C.Fate = EArkFate::Mended; }
	else if (Is(TEXT("Mark"))) { C.Fate = EArkFate::Marked; }
	SlonkArk::Keep(C, M.Gauges);
	if (C.Lines == SlonkArk::AllLines) { M.Marks.AddUnique(TEXT("AllRead")); }
	if (C.Fate != EArkFate::Open) { EndArk(M); return; }
	RefreshArk(M);
	Dirty();
}

void UMissionSubsystem::LeaveArk(FMission& M)
{
	FArkCase C = SlonkArk::Taken(M.Gauges); C.Fate = EArkFate::Left; SlonkArk::Keep(C, M.Gauges);
	EndArk(M);
	ActSaid.Empty();   // (nobody did anything for it to be the answer to)
}

void UMissionSubsystem::EndArk(FMission& M)
{
	const FArkCase C = SlonkArk::Taken(M.Gauges);
	UCrewRosterSubsystem* R = Roster();
	auto Felt = [&](const TCHAR* Tag, float Intensity, const FString& Text) { if (R) { FCrewExperience E; E.Tag = Tag; E.Intensity = Intensity; E.Place = M.TargetName.IsEmpty() ? M.Site : M.TargetName; E.Text = Text; E.bCaptainsChoice = true; R->Experience(E); } };
	M.Exit = SlonkArk::FateName(C.Fate); M.Standing = SlonkArk::RegardNow(C);
	M.PassHours = 0.0; M.HoursLeft = 0.0;
	if (C.Fate == EArkFate::Missed)
	{
		Report(FString::Printf(TEXT("Captain, the %s has put into an Orion port, and has been selling for a week. Whoever was in that ship, there is nobody in her now."), *M.Astern), FLinearColor(1.f, 0.6f, 0.5f), ECrewDepartment::Operations);
		Felt(TEXT("Loss.Civilians"), 0.5f, FString::Printf(TEXT("There were people of %s still alive somewhere, and the ship did not find them in time"), *M.Site));
		Close(M, EMissionState::Expired, TEXT("not found, by us"));
		Dirty(); return;
	}
	M.HoursLeft = SlonkArk::WordHours; M.FollowAtHours = Hours() + M.HoursLeft;
	if (AArk* Body = AArk::FindByMission(GetWorld(), M.Id)) { Body->End(C.Fate); }
	FString Text, Why;
	switch (C.Fate)
	{
	case EArkFate::Home: Text = TEXT("Starfleet's transports will be here in a week, and will take them. They have begun to pack. They have not much, and they are taking the doors."); Why = TEXT("sent home"); Felt(TEXT("Rescue"), 0.6f, FString::Printf(TEXT("The last people of %s were sent home"), *M.Site)); break;
	case EArkFate::Settled:
	{
		if (UFrontierSubsystem* F = Frontier()) { F->Settle(M.TargetName, C.People, M.Site); }
		Text = TEXT("The first boats go down that evening. They stand about on the ground, and look at the edge of it. Several of them lie down."); Why = TEXT("settled on a world of their own"); Felt(TEXT("Rescue"), 0.7f, FString::Printf(TEXT("The last people of %s were given ground to stand on"), *M.Site)); break;
	}
	case EArkFate::Mended: Text = TEXT("The engine is lit, and burns as it did when they were building it. She will be a long time going out of sight, and they stand at the windows for all of it."); Why = TEXT("mended, and gone on"); Felt(TEXT("Captain.Fair"), 0.5f, TEXT("The captain had an old ship mended for people who wanted to go on, and let them")); break;
	case EArkFate::Marked: Text = TEXT("There is a buoy by them now, that says who they are and that somebody ought to come."); Why = TEXT("left where they are, with a buoy"); break;
	default: Text = C.Way == EArkWay::None ? TEXT("There were people in her when we went.") : TEXT("We had been aboard, and they had begun to know us, and we went."); Why = TEXT("gone away from"); Felt(TEXT("Loss.Civilians"), 0.5f, TEXT("The ship had found four thousand people, and went away from them")); break;
	}
	ActSaid += (ActSaid.IsEmpty() ? TEXT("") : TEXT(" ")) + Text;
	if (C.Fate == EArkFate::Left)
	{
		Report(Text, FLinearColor(1.f, 0.75f, 0.5f), ECrewDepartment::Operations);
		M.Log.Add(TEXT("      ") + Text);
		Close(M, EMissionState::Failed, Why); Think(M, M.Standing); ++Failed; PayScience(M, Text);
		Report(FString::Printf(TEXT("%s: %s. Starfleet's regard: %+d."), *M.Title, *Why, M.Standing), FLinearColor(1.f, 0.6f, 0.5f));
	}
	else { M.ScienceEarned += C.Way == SlonkArk::SafeWay(C.Cause) ? 150 : 60; CompleteOutside(M, Why, Text); }
	Dirty();
}

void UMissionSubsystem::ArkFollows(FMission& M)
{
	M.FollowAtHours = M.HoursLeft = 0.0;
	const FArkCase C = SlonkArk::Taken(M.Gauges);
	const int32 By = SlonkArk::RegardLater(C);
	const FString Text = SlonkArk::WordText(C, M.TargetName);
	M.Log.Add(FString::Printf(TEXT("%.1f  Word of it: %s"), Stardate(), *Text));
	FStarfleetMessage Msg; Msg.Stardate = Stardate(); Msg.From = TEXT("Starfleet Command"); Msg.Subject = FString::Printf(TEXT("Those of %s"), *M.Site); Msg.MissionId = M.Id; Msg.Text = Text;
	Inbox.Add(Msg);
	Report(FString::Printf(TEXT("Captain, there is word of the old ship. %s"), *Text), By > 0 ? FLinearColor(0.6f, 1.f, 0.6f) : FLinearColor(1.f, 0.75f, 0.5f), ECrewDepartment::Operations);
	if (UCrewRosterSubsystem* R = Roster())
	{
		FCrewExperience E; E.Place = M.TargetName; E.bCaptainsChoice = true; E.Intensity = 0.4f; E.Tag = By > 0 ? TEXT("Discovery") : TEXT("Captain.Unfair");
		E.Text = By > 0 ? TEXT("There was good word of the people of the old ship") : TEXT("There was bad word of the people of the old ship");
		R->Experience(E);
	}
	if (By != 0) { M.Regard = (M.Regard == FMission::NoRegard ? 0 : M.Regard) + By; AddStanding(By, FString::Printf(TEXT("%s: %s"), *M.Title, *M.Site)); }
	Dirty();
}

// ---- the same hand ----

const FMission* UMissionSubsystem::ArkFrom(const FString& World) const
{
	const FMission* Of = nullptr; for (const FMission& M : Missions) { if (M.Kind == EMissionKind::Ark && M.Site == World) { Of = &M; } }
	return Of;
}

TArray<FHandWitness> UMissionSubsystem::HandNear(const FString& World, int32 ByTheGlass) const
{
	TArray<FHandWitness> Out;
	const TArray<FArkPlace> Chart = ArkChart(); const FString Star = StarBy(World);
	const FArkPlace* From = Chart.FindByPredicate([&Star](const FArkPlace& P) { return P.Name == Star; });
	if (!From) { return Out; }
	// Two whose records nobody doubts: Vulcan, and Earth where it was looking up by then, or else Andoria.
	auto Ours = [&](const TCHAR* Name, const FVector& At) { FHandWitness& W = Out.AddDefaulted_GetRef(); W.World = Name; W.Ly = FVector::Dist(At, From->At); W.Age = ETechAge::Starfaring; W.bOurs = true; };
	Ours(TEXT("Vulcan"), AStarSystem::DirectionFromSky(4.255f, -7.65f) * 16.3);
	constexpr int32 FirstGuestStar = 2300;
	if (ByTheGlass - FVector::Dist(Chart[0].At, From->At) <= FirstGuestStar) { Ours(TEXT("Earth"), Chart[0].At); } else { Ours(TEXT("Andoria"), AStarSystem::DirectionFromSky(7.655f, 5.225f) * 11.46); }
	if (UExplorationSubsystem* X = Exploration())
	{
		int32 Theirs = 0; const double From0 = FPlatformTime::Seconds();
		for (const TPair<double, FString>& Each : StarsRound(World, SlonkHand::FarthestLy))
		{
			// (Those who live nearest are who there is to ask, and there is no more to be looked up when there are enough of them. Those who
			// lived on the place itself have written nothing since.)
			if (Theirs >= SlonkHand::MostTheirs) { break; }
			for (const FPeopleThere& P : X->PeoplesAt(Each.Value))
			{
				if (P.World == World) { continue; }
				FHandWitness& W = Out.AddDefaulted_GetRef(); W.World = P.World; W.Ly = Each.Key; W.YearDays = P.YearDays; W.Age = (ETechAge)FMath::Clamp(P.Age, 0, (int32)ETechAge::Count - 1); W.bMet = X->ContactWith(P.Species, P.World) != nullptr; ++Theirs;
			}
		}
		if (const double Took = FPlatformTime::Seconds() - From0; Took > 0.02) { UE_LOG(LogTemp, Log, TEXT("Hand: the peoples round %s counted, %d of them, in %.2f s"), *World, Theirs, Took); }
	}
	return Out;
}

TArray<TPair<double, FString>> UMissionSubsystem::StarsRound(const FString& World, double Ly) const
{
	TArray<TPair<double, FString>> Out;
	const UExplorationSubsystem* X = Exploration(); if (!X) { return Out; }
	const TArray<FArkPlace> Chart = ArkChart(); const FString Star = StarBy(World);
	const FArkPlace* From = Chart.FindByPredicate([&Star](const FArkPlace& P) { return P.Name == Star; });
	for (const FCatalogueEntry& E : X->GetCatalogue())
	{
		const FArkPlace* P = From ? Chart.FindByPredicate([&E](const FArkPlace& Each) { return Each.Name == E.Name(); }) : nullptr;
		if (const double Far = P ? FVector::Dist(P->At, From->At) : 1.0e9; Far <= Ly) { Out.Emplace(Far, E.Designation); }
	}
	Out.Sort([](const TPair<double, FString>& A, const TPair<double, FString>& B) { return A.Key < B.Key; });
	return Out;
}

bool UMissionSubsystem::LookUpOne(const FString& World, bool* bOutMissed)
{
	UExplorationSubsystem* X = Exploration(); if (!X) { return false; }
	int32 Theirs = 0;
	for (const TPair<double, FString>& Each : StarsRound(World, SlonkHand::FarthestLy))
	{
		const FCatalogueEntry* E = X->Find(Each.Value);
		// (One that is not in this sky is gone past, as it will be when they turn up.)
		if (E && !E->bPeoplesCounted) { X->PeoplesAt(Each.Value); E = X->Find(Each.Value); if (E && E->bPeoplesCounted) { UE_LOG(LogTemp, Log, TEXT("Hand: who lives by %s looked up, for %s"), *Each.Value, *World); return true; } if (bOutMissed) { *bOutMissed = true; } }
		if (E) { for (const FPeopleThere& P : E->Peoples) { Theirs += P.World == World ? 0 : 1; } }
		if (Theirs >= SlonkHand::MostTheirs) { return false; }
	}
	return false;
}

FHandCase UMissionSubsystem::HandFor(const FString& World, TArray<FString>& OutWorlds, bool bWhereSheIs) const
{
	const APlanetBody* Body = StormWorld(GetWorld(), World);
	const FMission* Was = InquestAt(World);
	const uint32 Seed = Body ? Body->GetAurora().Seed : GetTypeHash(World);
	FInquestCase Q; if (Was) { Q = SlonkInquest::Taken(Was->Gauges); }
	else
	{
		// (Asked of the board: nobody has looked into it, and the place is as good as kept.)
		if (Body && Body->IsGlassed()) { Q.Years = Body->GetPeople().GoneYears; }
		Q.Cause = SlonkInquest::CauseOf(Seed * 31u + (uint32)Q.Years); Q.Fate = EAshesFate::Sealed;
	}
	const int32 Dev = SlonkHand::DevKept();
	if (Dev >= 0) { Q.Cause = Dev == (int32)EHandKept::Count ? EBurnedBy::Taken : EBurnedBy::Strangers; }
	if (!SlonkHand::Asks(Q.Cause)) { Q.Cause = EBurnedBy::Strangers; }
	// (Nobody has burned two; and those who were asked once are not asked again. Nor is it those she is over at this moment.)
	TSet<FString> Not; for (const FMission& M : Missions) { if (M.Kind == EMissionKind::Hand && M.Places.IsValidIndex(SlonkHand::Taken(M.Gauges).Who)) { Not.Add(M.Places[SlonkHand::Taken(M.Gauges).Who]); } }
	if (!bWhereSheIs) { for (const FString& Near : Last.Nearby) { Not.Add(Near); } }
	FHandCase C = SlonkHand::Draw(HandNear(World, Q.Years), Q.Cause, Q.Years, Seed, Not, OutWorlds);
	if (Dev >= 0 && Dev < (int32)EHandKept::Count) { C.Kept = (EHandKept)Dev; }
	C.Place = Q.Fate == EAshesFate::Open ? EAshesFate::Sealed : Q.Fate;
	if (const FMission* Ship = ArkFrom(World); Ship && !Ship->IsOpen()) { const EArkFate F = SlonkArk::Taken(Ship->Gauges).Fate; if (F == EArkFate::Home || F == EArkFate::Settled || F == EArkFate::Mended || F == EArkFate::Marked) { C.Kin = F; } }
	if (C.Cause == EBurnedBy::Taken && C.Rows.Num() > 0)
	{
		// The next star on the way: one that people of ours live by, if there is one that far on; and not home.
		const TArray<FArkPlace> Chart = ArkPlaces(INDEX_NONE); const FString Star = StarBy(World); TArray<int32> Tier[2];
		const FArkPlace* From = Chart.FindByPredicate([&Star](const FArkPlace& P) { return P.Name == Star; });
		for (int32 i = 1; From && i < Chart.Num(); ++i) { if (const double Ly = FVector::Dist(Chart[i].At, From->At); Ly > 5.0 && Ly < SlonkHand::FarthestLy) { Tier[Chart[i].bOurs ? 0 : 1].Add(i); } }
		const TArray<int32>& Of = Tier[0].Num() > 0 ? Tier[0] : Tier[1]; if (Of.Num() > 0) { C.Far = Of[(Seed >> 3) % (uint32)Of.Num()]; }
	}
	return C;
}

TArray<int32> UMissionSubsystem::HandMight(const FMission& M) const
{
	TArray<int32> Out;
	if (M.Kind != EMissionKind::Hand || M.Stage != 0) { return Out; }
	const FHandCase C = SlonkHand::Taken(M.Gauges); const int32 Found = C.bWorked ? SlonkHand::Found(C) : INDEX_NONE;
	if (C.bWorked && Found == INDEX_NONE) { return Out; }   // (it was none of these)
	for (int32 i = 0; i < C.Rows.Num(); ++i) { if (M.Places.IsValidIndex(i) && !C.Rows[i].bOurs && C.HasRead(i) && !C.HasBeen(i) && (Found == INDEX_NONE || Found == i)) { Out.Add(i); } }
	return Out;
}

TArray<UMissionSubsystem::FCourse> UMissionSubsystem::CoursesFor(const FMission& M) const
{
	TArray<FCourse> Out;
	for (const FArkStar& Each : ArkMight(M)) { FCourse& To = Out.AddDefaulted_GetRef(); To.To = Each.Name; To.Days = DaysTo(Each.Name); }
	for (const int32 Each : HandMight(M)) { FCourse& To = Out.AddDefaulted_GetRef(); To.To = M.Places[Each]; To.bWorld = true; To.Days = DaysTo(StarBy(M.Places[Each])); }
	return Out;
}

bool UMissionSubsystem::HandTurnsUp(const FMission& M) const
{
	// After the last word of those who got away; or of the place itself, where there was no such ship to look for. Not where it was left
	// out of the log: then nobody knows that there is anything to ask.
	if (M.IsOpen() || M.Marks.Contains(FName(TEXT("Handed")))) { return false; }
	const bool bShip = M.Kind == EMissionKind::Ark;
	const FString& World = bShip ? M.Site : M.TargetName;
	const FMission* Was = bShip ? InquestAt(World) : &M;
	if (!Was) { return false; }
	const FInquestCase Q = SlonkInquest::Taken(Was->Gauges);
	if (!SlonkHand::Asks(Q.Cause) || Q.Fate == EAshesFate::Open || Q.Fate == EAshesFate::Quiet) { return false; }
	if (!bShip && SlonkArk::Leaves(Q.Cause) && (!M.Marks.Contains(FName(TEXT("Booked"))) || ArkFrom(World))) { return false; }
	for (const FMission& Each : Missions) { if (Each.Kind == EMissionKind::Hand && Each.Site == World) { return false; } }
	return true;
}

int32 UMissionSubsystem::RaiseHand(const FString& World)
{
	if (!Roster() || World.IsEmpty() || Last.bUnderFire || Last.bAtWarp || IsHeldInTime()) { return -1; }
	for (const FMission& M : Missions) { if (IsInHand(M) || (M.IsOpen() && M.Kind == EMissionKind::Hand)) { return -1; } }
	// (Where it could only be those she is over, that passes; but it takes some working out.)
	{ TArray<FString> Worlds; if (HandFor(World, Worlds).Rows.Num() == 0) { return HandFor(World, Worlds, true).Rows.Num() > 0 ? -3 : -2; } }
	ForcedTarget = World; ForcedSite.Empty();
	const int32 Id = RaiseEvent(EMissionKind::Hand);
	ForcedTarget.Empty();
	return Id;
}

void UMissionSubsystem::HandComes(int32 Index)
{
	const FString World = Missions[Index].Kind == EMissionKind::Ark ? Missions[Index].Site : Missions[Index].TargetName;
	// (Not before everybody has been looked up: the days can have gone by at warp, with nobody looking, and to do it all at once is
	// a second's standstill. They come a minute later, and nobody knows of it.)
	bool bMissed = false;
	if (Last.bAtWarp || Last.bUnderFire || LookUpSeconds > 0.f) { return; }
	if (LookUpOne(World, &bMissed)) { LookUpSeconds = LookUpEvery; return; }
	const int32 Got = RaiseHand(World);
	if (Got == -1) { LookUpSeconds = 1.f; return; }   // (asked again, but not at every frame)
	// (Those she is over will not be under her for ever; and a star that is not there to be looked at will be.)
	if (Got == -3 || (Got == -2 && bMissed)) { Missions[Index].FollowAtHours = Hours() + 1.0; return; }
	FMission& Was = Missions[Index]; Was.Marks.Remove(TEXT("Drawer")); Was.Marks.AddUnique(TEXT("Handed")); Was.FollowAtHours = Was.HoursLeft = 0.0; Dirty();
}

FString UMissionSubsystem::HandText(const FMission& M) const
{
	auto Has = [&M](const TCHAR* Mark) { return M.Marks.Contains(FName(Mark)); };
	const FHandCase C = SlonkHand::Taken(M.Gauges);
	const int32 Days = FMath::Max(FMath::CeilToInt32(M.DeadlineStardate - Stardate() - 0.01), 0);
	const FString InDays = Days <= 0 ? FString(TEXT("*today*")) : FString::Printf(TEXT("in *%d %s*"), Days, Days == 1 ? TEXT("day") : TEXT("days"));
	FString T;
	if (M.Stage == 0)
	{
		T = FString::Printf(TEXT("Every people out here has something that it counts its years from. The *%s*, an Orion trader, has a drawer of their calendars: her grandmother was paid in them, when there was nothing else. A good many begin at about the time that %s burned. It would have been seen from all round, as a new star. Whoever burned it came from somewhere, and will have written it down too."), *M.Astern, *M.Site);
		T += TEXT("\nWhat there is so far, of that night:");
		for (int32 i = 0; i < C.Rows.Num(); ++i) { if (C.HasRead(i) && M.Places.IsValidIndex(i)) { T += TEXT("\n- ") + SlonkHand::RowText(C, i, M.Places[i]); } }
		if (const int32 N = SlonkHand::Unread(C); N > 0) { T += N == 1 ? FString(TEXT("\n- There is one more, that nobody can read yet.")) : FString::Printf(TEXT("\n- There are %d more, that nobody can read yet."), N); }
		T += TEXT("\nWhat to think of:");
		T += TEXT("\n- Light goes a light-year in a year. Nobody can have seen that star before its light had got to them.");
		T += FString::Printf(TEXT("\n- By the glass, it burned about *%d years* ago. It cannot be told any nearer than %s."), M.Secret, SlonkHand::GlassUnit(M.Secret) == 10 ? TEXT("ten") : TEXT("a hundred"));
		if (!C.bOurYears) { T += TEXT("\n- They count in years of their own, and no two of those are as long as each other."); }
		T += TEXT("\n- That it was nobody who lives here is an answer as well. If it is the wrong one, somebody else will be selling the right one.");
		T += FString::Printf(TEXT("\n- The %s puts the drawer up for sale %s. After that anybody can do the sum, and tell anybody."), *M.Astern, *InDays);
		return T;
	}
	if (M.Stage == 3)
	{
		const TArray<FArkPlace> Chart = ArkChart(); const FString Star = Chart.IsValidIndex(C.Far) ? Chart[C.Far].Name : FString(TEXT("the next star"));
		T = FString::Printf(TEXT("Nobody had it too soon. They all saw it as anybody would, and it was none of them. But somebody has read on. Every one of those calendars has *a second new star* in it, some years after the first, and most of them have a third. Laid on our chart they are in a line, with %s at the near end of it. There was no war that went that way, and no trade. Something was going by, and stopping."), *M.Site);
		T += FString::Printf(TEXT("\nThe next star on that line is *%s*."), *Star);
		T += Has(TEXT("Traced")) ? TEXT("\nWe have listened along it. There is something there, a very long way off, that talks to itself with one voice; and it is *going away*.") : TEXT("");
		T += TEXT("\nWhat to think of:");
		T += TEXT("\n- Whoever has met this and written it down has been asked by Starfleet not to talk about it. It is to go to Command by hand, and nowhere else.");
		T += FString::Printf(TEXT("\n- There are people who live between here and %s who have never heard of us, nor of this. They could put their lights out. Somebody would have to tell them, and that is not allowed."), *Star);
		if (!Has(TEXT("Traced"))) { T += TEXT("\n- It is not known how long ago the last of it was, or whether it is coming or going. That could be listened for."); }
		T += TEXT("\n- Left out of the log it would cost nothing today, and there are ships that go that way every week.");
		T += FString::Printf(TEXT("\n- The %s puts the drawer up for sale %s. If nothing has been done about it by then, that is as good as having left it out."), *M.Astern, *InDays);
		return T;
	}
	const double Sooner = C.Rows.IsValidIndex(C.Who) ? C.Rows[C.Who].Burned() - C.Years : 0.0;
	if (M.Stage == 1)
	{
		T = FString::Printf(TEXT("This is *%s*. They had the night of the star written down *%d years* before its light was here. They had not seen it. Their ships had come home, and told them."), *M.TargetName, FMath::Max(FMath::RoundToInt32(Sooner), 1));
		T += FString::Printf(TEXT("\nThat was %d years ago. Those who live here now are not they who did it. What do they know about it?"), C.Years);
		T += TEXT("\nWhat we know of how they keep the night:");
		if (!C.bLooked && !C.bHeard) { T += TEXT("\n- Nothing yet. They keep it: it is what they count their years from."); }
		if (C.bLooked) { T += TEXT("\n- ") + SlonkHand::LookText(C.Kept, SlonkHand::HasHuts(C)); }
		if (C.bHeard) { T += TEXT("\n- ") + SlonkHand::HearText(C.Kept); }
		T += TEXT("\nWhat to think of:");
		T += TEXT("\n- There are people who would be glad to be asked, and people who must not know that anybody is asking. How it is done cannot be taken back.");
		T += TEXT("\n- That it was they, we have. Why it was, only they can have; and done wrong, there will be nothing of that left to be had.");
		if (!SlonkHand::IsOpen(C)) { T += TEXT("\n- They have no ships that go from star to star, and have never met us. To call them, or to come as guests, would be the first that they had heard of anybody, and Starfleet would ask about that."); }
		T += FString::Printf(TEXT("\n- The %s puts the drawer up for sale %s. If it is not settled by then, or we give it up, somebody else will be sent, and they will hear of it like that."), *M.Astern, *InDays);
		return T;
	}
	T = SlonkHand::AskedText(C) + TEXT("\n") + SlonkHand::WhyText(C);
	const bool bSecret = Has(TEXT("Secret"));
	if (!Has(TEXT("Said")))
	{
		T += TEXT("\nNow it is what they are told. What to think of:");
		switch (C.Kept)
		{
		case EHandKept::Forgotten: T += TEXT("\n- They do not know. What they have is a feast, and it is a good one. Nobody can be told this, and have the feast as well.");
			T += TEXT("\n- To tell a people from the sky what they are is the first of the things that Starfleet does not do. It would be asked about at once; and to tell a few of them, asked about too."); break;
		case EHandKept::Hidden: T += SlonkHand::IsHarmed(C) ? TEXT("\n- There is nothing to show to anybody now. Those who are told would have our word for it, and nobody else's.") : TEXT("\n- Somebody here has kept this from everybody else for a very long time. If they hear that it has been read, they will see to it that it cannot be read again.");
			T += TEXT("\n- To read it out would very likely be the end of those who lead them. Starfleet would have something to say about that at once."); break;
		case EHandKept::Mourned: T += TEXT("\n- They know what was done. What they have never known is what became of the place since."); break;
		default: T += TEXT("\n- They know what was done, and are glad of it. None of them has ever seen what it looks like."); break;
		}
		T += TEXT("\n- What is to be done about it comes after. ");
		T += C.Kept == EHandKept::Proud ? TEXT("People who are glad of a thing cannot be asked to make up for it.") : TEXT("People can be asked for something only if they know what they are being asked for.");
		return T;
	}
	T += FString::Printf(TEXT("\nWhat they have been told: %s."), C.Word == EHandWord::None ? TEXT("nothing, by us") : C.Word == EHandWord::Few ? TEXT("those who keep it know that we know, and nobody else") : bSecret ? TEXT("all of it, all of them") : TEXT("what is there now"));
	T += TEXT("\nWhat to think of:");
	if (C.Kin != EArkFate::Open)
	{
		T += FString::Printf(TEXT("\n- Those who got away from %s are alive, %s, and have never known who it was. They would want to know why%s. And they would come and ask."), *M.Site,
			C.Kin == EArkFate::Home ? TEXT("and have gone home") : C.Kin == EArkFate::Settled ? TEXT("on a world of their own") : C.Kin == EArkFate::Mended ? TEXT("in their own ship") : TEXT("where we left them"), SlonkHand::HasBook(C) ? TEXT(", and we could tell them") : TEXT(", and we could not say"));
		if (!SlonkHand::IsAware(C)) { T += TEXT(" Those whom they asked would not know what they were being asked about."); }
		else if (!SlonkHand::IsSorry(C)) { T += TEXT(" Those whom they asked would tell them all about it, and be glad to."); }
	}
	T += SlonkHand::IsSorry(C) ? FString::Printf(TEXT("\n- %s is glass from end to end%s, and nobody looks after it. These people could be asked to. Some of them would go."), *M.Site, C.Place == EAshesFate::Let || C.Place == EAshesFate::Stripped ? TEXT(", and has been picked over") : TEXT(""))
		: FString(SlonkHand::IsAware(C) ? TEXT("\n- They cannot be asked for anything, when they are glad of it.") : TEXT("\n- They cannot be asked for anything, when most of them do not know that there is anything to ask about."));
	T += SlonkHand::HasBook(C) ? TEXT("\n- Starfleet would put it away, with the reason, and tell nobody.") : TEXT("\n- Starfleet would put it away. It would ask why it was done, and we could not say.");
	T += C.Place == EAshesFate::Sealed ? FString::Printf(TEXT("\n- To leave it out of our log costs nobody anything today. But there are people of Starfleet's at %s, and they can count as well as we can."), *M.Site) : FString(TEXT("\n- To leave it out of our log costs nobody anything today."));
	T += FString::Printf(TEXT("\n- If it is not settled by the day that the drawer is sold, %s, somebody else will be sent."), *InDays);
	return T;
}

void UMissionSubsystem::RefreshHand(FMission& M)
{
	if (FMissionStage* St = M.Stages.IsValidIndex(M.Stage) ? &M.Stages[M.Stage] : nullptr) { St->Text = HandText(M); }
}

float UMissionSubsystem::HushLeaves() const
{
	// (Over half a minute, and for a minute, and over half a minute.)
	return HushAge < 0.f ? 1.f : FMath::Max(1.f - FMath::SmoothStep(4.f, 30.f, HushAge) + FMath::SmoothStep(95.f, 125.f, HushAge), 0.f);
}

void UMissionSubsystem::AdvanceHand(FMission& M, const FMissionShipState& Ship, bool bLook)
{
	// (No word of anything reaches a ship held in a loop in time, nor do the days run out on her there.)
	if (IsHeldInTime()) { M.DeadlineStardate = FMath::Max(M.DeadlineStardate, Stardate() + 1.0 / 24.0); return; }
	// The board has how many days there are; one begun again between sessions gives none of them back.
	const double Left = FMath::Max(M.DeadlineStardate - Stardate(), 0.0);
	if (Left > M.ComeDays + 1.0e-3) { M.DeadlineStardate = Stardate() + M.ComeDays; Dirty(); }
	else { const bool bDay = FMath::CeilToInt32(Left - 0.01) != FMath::CeilToInt32(M.ComeDays - 0.01); M.ComeDays = Left; if (bDay) { RefreshHand(M); Dirty(); } }
	const auto Over = [&Ship](const FString& World) { return !Ship.bAtWarp && Ship.Nearby.Contains(World); };
	if (M.Stage == 0 && bLook)
	{
		FHandCase C = SlonkHand::Taken(M.Gauges);
		for (int32 i = 0; i < C.Rows.Num(); ++i)
		{
			// (A people whose calendar nobody has read is a people like any other: there is nothing yet to ask them.)
			if (C.Rows[i].bOurs || !C.HasRead(i) || C.HasBeen(i) || !M.Places.IsValidIndex(i) || !Over(M.Places[i])) { continue; }
			C.Been |= 1 << i; SlonkHand::Keep(C, M.Gauges);
			if (i == C.Who) { FindHand(M); return; }
			M.Log.Add(FString::Printf(TEXT("%.1f  %s was gone to. It was not they."), Stardate(), *M.Places[i]));
			Report(FString::Printf(TEXT("They keep the night here as people keep a birthday, Captain, and it is the right night: the one that the light got here. They saw it, as anybody would. It was not the people of %s."), *M.Places[i]), FLinearColor(1.f, 0.75f, 0.5f), ECrewDepartment::Science);
			RefreshHand(M); Dirty();
		}
	}
	if (M.Stage == 1 || M.Stage == 2)
	{
		// (Going away is no answer, and costs nothing but the days: she is in the middle of it only while she is there.)
		const bool bThere = Over(M.TargetName);
		if (bThere != M.Marks.Contains(TEXT("Come"))) { if (bThere) { M.Marks.AddUnique(TEXT("Come")); } else { M.Marks.Remove(TEXT("Come")); } Dirty(); }
	}
	if (Stardate() < M.DeadlineStardate) { return; }
	FHandCase C = SlonkHand::Taken(M.Gauges); C.Fate = M.Stage == 0 ? EHandFate::Missed : EHandFate::Left; SlonkHand::Keep(C, M.Gauges);
	EndHand(M); ActSaid.Empty();
}

void UMissionSubsystem::FindHand(FMission& M)
{
	const FHandCase C = SlonkHand::Taken(M.Gauges);
	M.TargetKind = EMissionTarget::World; M.TargetName = M.Places[C.Who];
	M.Stage = 1; M.ScienceEarned += 120;
	M.Marks.AddUnique(TEXT("Come")); M.Marks.AddUnique(TEXT("Found"));
	const FString Text = TEXT("They have the right year here, Captain, and the wrong night. Its light had not got to them. It was these people.");
	M.Log.Add(FString::Printf(TEXT("%.1f  It was those of %s."), Stardate(), *M.TargetName));
	Report(Text, FLinearColor(0.7f, 1.f, 0.8f), ECrewDepartment::Science);
	if (UCrewRosterSubsystem* R = Roster()) { FCrewExperience E; E.Tag = TEXT("Discovery"); E.Intensity = 0.6f; E.Place = M.TargetName; E.bCaptainsChoice = true; E.Text = FString::Printf(TEXT("It was worked out who had burned %s, and the ship went there"), *M.Site); R->Experience(E); }
	RefreshHand(M); Dirty();
}

void UMissionSubsystem::HandAfter(FMission& M, const FMissionOption& O, bool bSuccess)
{
	FHandCase C = SlonkHand::Taken(M.Gauges);
	const auto Is = [&O](const TCHAR* N) { return O.Does == FName(N); };
	auto Say = [&](const FString& Text) { if (Text.IsEmpty()) { return; } ActSaid += (ActSaid.IsEmpty() ? TEXT("") : TEXT(" ")) + Text; M.Log.Add(TEXT("      ") + Text); };
	static const TPair<const TCHAR*, EHandWay> Ways[] = { { TEXT("Ask"), EHandWay::Ask }, { TEXT("Among"), EHandWay::Among }, { TEXT("Papers"), EHandWay::Papers }, { TEXT("Guests"), EHandWay::Guests } };
	static const TPair<const TCHAR*, EHandWord> Words[] = { { TEXT("All"), EHandWord::All }, { TEXT("Few"), EHandWord::Few }, { TEXT("None"), EHandWord::None } };
	static const TPair<const TCHAR*, EHandFate> Fates[] = { { TEXT("Bring"), EHandFate::Bring }, { TEXT("Amends"), EHandFate::Amends }, { TEXT("Log"), EHandFate::Log }, { TEXT("Quiet"), EHandFate::Quiet }, { TEXT("Coded"), EHandFate::Coded }, { TEXT("Warned"), EHandFate::Warned } };
	if (Is(TEXT("Read")) && bSuccess)
	{
		for (int32 i = 0; i < C.Rows.Num(); ++i) { if (!C.HasRead(i) && M.Places.IsValidIndex(i)) { C.Read |= 1 << i; C.bWorked = false; Say(SlonkHand::RowText(C, i, M.Places[i])); break; } }
	}
	else if (Is(TEXT("Years"))) { C.bOurYears = true; }
	else if (Is(TEXT("Work")))
	{
		C.bWorked = true;
		const int32 Found = SlonkHand::Found(C), Unread = SlonkHand::Unread(C);
		if (M.Places.IsValidIndex(Found)) { Say(FString::Printf(TEXT("It was those of %s. Add to each of the years how far off they are, and all of the others say that it burned in the one year, or later. These say %d years sooner. They had it written down before there was anything to be seen."), *M.Places[Found], FMath::RoundToInt32(SlonkHand::TooSoon(C, Found)))); }
		else { Say(Unread > 0 ? TEXT("Add to each of the years how far off they are, and none of these has it too soon. It was none of them. It could be one of those that nobody has read yet.") : TEXT("Add to each of the years how far off they are, and none of them has it too soon. It was nobody who lives here.")); }
	}
	else if (Is(TEXT("Nobody")))
	{
		if (C.Cause == EBurnedBy::Taken) { C.Been = 0; M.Stage = 3; M.ScienceEarned += 120; Say(TEXT("It is so. And then somebody turns over a page.")); }
		else { C.Fate = EHandFate::Nobody; }
	}
	else if (Is(TEXT("Look"))) { C.bLooked = true; Say(SlonkHand::LookText(C.Kept, SlonkHand::HasHuts(C))); }
	else if (Is(TEXT("Listen"))) { C.bHeard = true; Say(SlonkHand::HearText(C.Kept)); }
	else if (Is(TEXT("Trace")) && bSuccess) { C.bTraced = true; }
	UExplorationSubsystem* X = Exploration();
	// (They know of us now, however it was that they came to; and think of us by how it was gone about.)
	// Those who knew us already think the worse of us by a step for it, or no worse than they did.
	const auto Met = [&](int32 Relation, const TCHAR* Note, bool bWorse = false)
	{
		if (!X) { return; }
		X->HaveMet(M.TargetName);
		const FCivilization* Who = X->NativesHere(M.TargetName); const FString Name = Who && !Who->Species.IsEmpty() ? Who->Species : FString::Printf(TEXT("%s people"), *M.TargetName);
		const FCatalogueEntry* Home = X->EntryForWorld(M.TargetName);
		const FContactRecord* Before = X->ContactWith(Who ? Who->Species : FString(), M.TargetName);
		if (Before) { Relation = bWorse ? FMath::Min(Before->Relation, FMath::Max(Relation, Before->Relation - 1)) : Relation > 0 ? Relation : Before->Relation; }
		const FString By = Before ? Before->Species : Name;
		X->RecordContact(By, Home ? Home->Name() : Last.SystemName, Relation, Note); M.Group = FName(*By);
	};
	for (const auto& W : Ways)
	{
		if (!Is(W.Key)) { continue; }
		C.Way = W.Value;
		const bool bHarmed = SlonkHand::IsHarmed(C);
		Say(SlonkHand::AskedText(C)); Say(SlonkHand::WhyText(C));
		UCrewRosterSubsystem* R = Roster();
		if (bHarmed)
		{
			AStarshipPawn* Ours = GetWorld() ? CrewedShip() : nullptr;
			if (const int32 Hurt = SlonkHand::HurtBy(C.Kept); R && Ours && Ours->Systems && Hurt > 0)
			{
				TArray<int32> Fit; for (const FCrewMember& Who : R->GetRoster()) { if (!Who.bHead && Who.IsFit() && Who.IsAboard()) { Fit.Add(Who.Id); } }
				for (int32 k = 0; k < Hurt && Fit.Num() > 0; ++k) { const int32 At = Rng.RandRange(0, Fit.Num() - 1); Ours->Systems->HurtCrewMember(Fit[At], false, k == 0, M.TargetName); Fit.RemoveAtSwap(At); }
			}
			if (R) { FCrewExperience E; E.Tag = TEXT("Captain.Unfair"); E.Intensity = 0.4f; E.Place = M.TargetName; E.bCaptainsChoice = true; E.Text = FString::Printf(TEXT("Those of %s were asked the wrong way, and what they had to tell is lost"), *M.TargetName); R->Experience(E); }
			Met(C.Kept == EHandKept::Forgotten ? 0 : -1, TEXT("Asked about something that they had done long ago, and asked badly"), true);
		}
		else if (C.Kept == EHandKept::Mourned || C.Kept == EHandKept::Proud) { Met(1, TEXT("Asked about something that they had done long ago, and answered")); }
		if (!bHarmed && C.Kept == EHandKept::Mourned) { Hushed = StormWorld(GetWorld(), M.TargetName); HushAge = Hushed.IsValid() ? 0.f : -1.f; HushStorm = 1.f; KeepStorms(); }
		if (C.Kept == EHandKept::Forgotten || C.Kept == EHandKept::Hidden) { M.Marks.AddUnique(TEXT("Secret")); }
		if (SlonkHand::IsSorry(C)) { M.Marks.AddUnique(TEXT("Sorry")); }
		if (C.Kin != EArkFate::Open) { M.Marks.AddUnique(TEXT("Kin")); }
	}
	for (const auto& W : Words)
	{
		if (!Is(W.Key)) { continue; }
		C.Word = W.Value; Say(SlonkHand::ToldText(C));
		if (SlonkHand::IsSorry(C)) { M.Marks.AddUnique(TEXT("Sorry")); }
		if (C.Word == EHandWord::All && M.Marks.Contains(TEXT("Secret"))) { Met(0, TEXT("Told by a ship what their own people had done, long ago")); Legacy.AddUnique(TEXT("Hand.Told")); }
	}
	for (const auto& W : Fates) { if (Is(W.Key)) { C.Fate = W.Value; } }
	SlonkHand::Keep(C, M.Gauges);
	if (SlonkHand::Unread(C) == 0) { M.Marks.AddUnique(TEXT("AllRead")); }
	if (C.Fate != EHandFate::Open) { EndHand(M); return; }
	RefreshHand(M);
	Dirty();
}

void UMissionSubsystem::EndHand(FMission& M)
{
	const FHandCase C = SlonkHand::Taken(M.Gauges);
	UCrewRosterSubsystem* R = Roster();
	auto Felt = [&](const TCHAR* Tag, float Intensity, const FString& Text) { if (R) { FCrewExperience E; E.Tag = Tag; E.Intensity = Intensity; E.Place = M.TargetName.IsEmpty() ? M.Site : M.TargetName; E.Text = Text; E.bCaptainsChoice = true; R->Experience(E); } };
	M.Exit = SlonkHand::FateName(C.Fate); M.Standing = SlonkHand::RegardNow(C);
	M.PassHours = 0.0; M.HoursLeft = 0.0; M.Marks.Remove(TEXT("Come"));
	if (C.Fate == EHandFate::Missed)
	{
		Report(FString::Printf(TEXT("Captain, the %s has sold her drawer of calendars, and the sum has been done by somebody. There are three answers going about, and they cannot all be right."), *M.Astern), FLinearColor(1.f, 0.6f, 0.5f), ECrewDepartment::Operations);
		Close(M, EMissionState::Expired, TEXT("sold, before we had an answer"));
		Dirty(); return;
	}
	M.HoursLeft = SlonkHand::WordHours; M.FollowAtHours = Hours() + M.HoursLeft;
	const bool bWent = C.Cause == EBurnedBy::Taken;
	FString Text, Why;
	switch (C.Fate)
	{
	case EHandFate::Bring: Text = TEXT("It is written out for them, all that we have, and sent. Two of ours have written it, and neither would let the other sign it."); Why = TEXT("told to those who got away"); Felt(TEXT("Captain.Fair"), 0.5f, FString::Printf(TEXT("Those who got away from %s were told who it was"), *M.Site)); break;
	case EHandFate::Amends: Text = TEXT("They are asked. There is a long silence, and then somebody asks how many could go, and whether they would be let stay."); Why = TEXT("asked to look after it"); Felt(TEXT("Captain.Fair"), 0.6f, FString::Printf(TEXT("Those whose people had burned %s were asked to look after it, and said that they would"), *M.Site)); break;
	case EHandFate::Log: Text = TEXT("It is logged, and sealed, and sent. There is nothing in it that would mean anything to anybody who did not know already."); Why = TEXT("left with Starfleet"); break;
	case EHandFate::Quiet: Text = bWent ? TEXT("It is left out of the log. Two people ask the captain whether that was an order.") : TEXT("It is left out of the log. The calendars go back in the drawer."); Why = TEXT("left out of the log"); if (bWent) { Felt(TEXT("Captain.Unfair"), 0.5f, TEXT("The captain knew that something was going by, and left it out of the log")); } break;
	case EHandFate::Nobody: Text = TEXT("It is put down to nobody who lives here, and the calendars go back in the drawer."); Why = TEXT("put down to nobody"); break;
	case EHandFate::Coded: Text = TEXT("It is written down by hand, once, and goes off in a boat with an officer who has not been told what it is."); Why = TEXT("sent to Command, by hand"); Felt(TEXT("Discovery"), 0.6f, TEXT("The ship found the way that the Borg had gone by, and told Command")); break;
	case EHandFate::Warned: Text = TEXT("It is sent out along the line, on every band that anybody there has, in as few words as will do. It says to put the lights out."); Why = TEXT("those on its way warned"); Legacy.AddUnique(TEXT("Hand.Warned")); Felt(TEXT("Contact.First"), 0.7f, TEXT("Worlds that had never heard of the ship were told by her to put their lights out")); break;
	default:
		Text = bWent ? TEXT("Nothing has been done about it. Whoever buys the calendars is not going to turn over that page.") : TEXT("There has been no word from us of how it was settled. Starfleet is sending somebody else.");
		Why = bWent ? TEXT("nothing done about it") : TEXT("left unsettled");
		if (bWent) { Felt(TEXT("Captain.Unfair"), 0.5f, TEXT("The captain knew that something was going by, and did nothing about it")); }
		break;
	}
	ActSaid += (ActSaid.IsEmpty() ? TEXT("") : TEXT(" ")) + Text;
	if (C.Fate == EHandFate::Bring) { for (FMission& Each : Missions) { if (Each.Kind == EMissionKind::Ark && Each.Site == M.Site) { Each.Log.Add(FString::Printf(TEXT("%.1f  They have been told who it was: those of %s."), Stardate(), *M.TargetName)); } } }
	if (C.Fate == EHandFate::Left)
	{
		Report(Text, FLinearColor(1.f, 0.75f, 0.5f), ECrewDepartment::Operations);
		M.Log.Add(TEXT("      ") + Text);
		Close(M, EMissionState::Failed, Why); Think(M, M.Standing); ++Failed; PayScience(M, Text);
		Report(FString::Printf(TEXT("%s: %s. Starfleet's regard: %+d."), *M.Title, *Why, M.Standing), FLinearColor(1.f, 0.6f, 0.5f));
	}
	else { M.ScienceEarned += SlonkHand::HasBook(C) || C.bTraced ? 150 : C.Fate == EHandFate::Nobody ? 0 : 60; CompleteOutside(M, Why, Text); }
	Dirty();
}

void UMissionSubsystem::HandFollows(FMission& M)
{
	M.FollowAtHours = M.HoursLeft = 0.0;
	const FHandCase C = SlonkHand::Taken(M.Gauges);
	const int32 By = SlonkHand::RegardLater(C);
	const TArray<FArkPlace> Chart = ArkChart();
	const FString Text = SlonkHand::WordText(C, M.Places.IsValidIndex(C.Who) ? M.Places[C.Who] : M.TargetName, M.Site, Chart.IsValidIndex(C.Far) ? Chart[C.Far].Name : FString(TEXT("the next star")), M.Astern);
	M.Log.Add(FString::Printf(TEXT("%.1f  Word of it: %s"), Stardate(), *Text));
	FStarfleetMessage Msg; Msg.Stardate = Stardate(); Msg.From = TEXT("Starfleet Command"); Msg.Subject = FString::Printf(TEXT("Who burned %s"), *M.Site); Msg.MissionId = M.Id; Msg.Text = Text;
	Inbox.Add(Msg);
	Report(FString::Printf(TEXT("Captain, there is word of what burned %s. %s"), *M.Site, *Text), By > 0 ? FLinearColor(0.6f, 1.f, 0.6f) : FLinearColor(1.f, 0.75f, 0.5f), ECrewDepartment::Operations);
	if (UCrewRosterSubsystem* R = Roster())
	{
		FCrewExperience E; E.Place = M.TargetName.IsEmpty() ? M.Site : M.TargetName; E.bCaptainsChoice = true; E.Intensity = 0.4f; E.Tag = By > 0 ? TEXT("Discovery") : TEXT("Captain.Unfair");
		E.Text = By > 0 ? TEXT("There was good word of what had been done about a burned world") : TEXT("There was bad word of what had been done about a burned world");
		R->Experience(E);
	}
	if (By != 0) { M.Regard = (M.Regard == FMission::NoRegard ? 0 : M.Regard) + By; AddStanding(By, FString::Printf(TEXT("%s: %s"), *M.Title, *M.Site)); }
	Dirty();
}

// ---- generation ----

FString UMissionSubsystem::CivilianName(FRandomStream& R) const
{
	return UniqueName(R, [&R]() { return FString::Printf(TEXT("S.S. %s"), Pick(R, SlonkEveryday::Civilians())); });
}

bool UMissionSubsystem::PickTarget(FMission& M, FRandomStream& R)
{
	// A place named from outside (a proposal, a dev rock): taken as given, the kind's own rules aside.
	const bool bExpansion = M.Kind == EMissionKind::Outpost || M.Kind == EMissionKind::Colony || M.Kind == EMissionKind::Starbase;
	if (!ForcedTarget.IsEmpty())
	{
		if (M.Kind == EMissionKind::Ark) { M.Site = ForcedTarget; M.TargetKind = EMissionTarget::None; return ArkStarFor(M.Site).Star != INDEX_NONE; }   // (where from: where to is for the captain to say)
		if (M.Kind == EMissionKind::Hand) { M.Site = ForcedTarget; M.TargetKind = EMissionTarget::None; TArray<FString> Worlds; return HandFor(M.Site, Worlds).Rows.Num() > 0; }
		if (bExpansion && HasOpenExpansion(M.Kind, M.Kind == EMissionKind::Colony ? ForcedSite : ForcedTarget)) { return false; }   // one order a system
		M.TargetName = ForcedTarget; M.Site = ForcedSite;
		M.TargetKind = M.Kind == EMissionKind::Colony || M.Kind == EMissionKind::Impact || M.Kind == EMissionKind::StarStorm || M.Kind == EMissionKind::Inquest || M.Kind == EMissionKind::Sentry ? EMissionTarget::World : EMissionTarget::System;
		return true;
	}
	// The galaxy's own names: a world with a surface in another system for a survey or a plague, a station for a
	// delivery or a parley, a system for a patrol; never where the ship is.
	switch (M.Kind)
	{
	case EMissionKind::Survey: case EMissionKind::Medical: case EMissionKind::Delivery: case EMissionKind::Diplomacy: case EMissionKind::Patrol: break;
	case EMissionKind::Explore:
	{
		// An unknown star of the catalogue, one of the nearest few.
		const UExplorationSubsystem* X = Exploration();
		const FCatalogueEntry* E = X ? X->PickUnknown(R, false) : nullptr;
		if (!E) { return false; }
		M.TargetKind = EMissionTarget::System; M.TargetName = E->Name(); return true;
	}
	case EMissionKind::FirstContact:
	{
		UExplorationSubsystem* X = Exploration();
		if (!X) { return false; }
		// Whose ship she is: the people of a world here, where one has ships and has not been met; else someone from further off.
		FString Name = X->NewSpeciesName(R);
		if (const FCivilization* Who = X->SpacefarersHere()) { Name = Who->Species; }
		M.TargetKind = EMissionTarget::Vessel; M.TargetName = FString::Printf(TEXT("Unknown vessel %d"), M.Id); M.Group = FName(*Name); return true;
	}
	case EMissionKind::PreWarp:
	{
		// The lit world of the system the ship is in.
		const UExplorationSubsystem* X = Exploration();
		const FCatalogueEntry* E = X ? X->Here() : nullptr;
		if (!E || E->PreWarpWorld.IsEmpty()) { return false; }
		M.TargetKind = EMissionTarget::World; M.TargetName = E->PreWarpWorld;
		// By their own name, where the world is here to ask (and no other people went into the records under it).
		const FCivilization* Who = X->NativesHere(E->PreWarpWorld);
		M.Group = Who && !Who->Species.IsEmpty() && !X->ContactWith(Who->Species) ? FName(*Who->Species) : FName(*FString::Printf(TEXT("%s people"), *E->PreWarpWorld)); return true;
	}
	case EMissionKind::Beacon: M.TargetKind = EMissionTarget::None; return true;   // the signal gives the target when decoded
	case EMissionKind::TimeLoop: case EMissionKind::Leviathan: case EMissionKind::LostBoat: case EMissionKind::Assize: M.TargetKind = EMissionTarget::None; return true;   // it is where the ship is
	case EMissionKind::GlassWorld:
	{
		// A world on no chart, where the ship has come upon it; its people named as any new ones are.
		const UExplorationSubsystem* X = Exploration();
		M.TargetKind = EMissionTarget::World; M.TargetName = FString::Printf(TEXT("Sphere %d-%c"), (int32)Stardate(), TCHAR('A' + (M.Id % 26)));
		if (X) { M.Group = FName(*X->NewSpeciesName(R)); }
		return true;
	}
	case EMissionKind::Outpost: case EMissionKind::Colony: case EMissionKind::Starbase:
	{
		// Somewhere the Federation may found it (the frontier's rules); a colony's order names the world.
		const UFrontierSubsystem* F = Frontier();
		const ESettlementKind SK = M.Kind == EMissionKind::Outpost ? ESettlementKind::Outpost : M.Kind == EMissionKind::Colony ? ESettlementKind::Colony : ESettlementKind::Starbase;
		FString World;
		TSet<FString> Busy; for (const FMission& O : Missions) { if (O.IsOpen() && O.Kind == M.Kind) { Busy.Add(O.Kind == EMissionKind::Colony ? O.Site : O.TargetName); } }   // one order of a kind a system
		const FCatalogueEntry* E = F ? F->PickSystem(SK, R, World, &Busy) : nullptr;
		if (!E) { return false; }
		if (M.Kind == EMissionKind::Colony) { M.TargetKind = EMissionTarget::World; M.TargetName = World; M.Site = E->Name(); }
		else { M.TargetKind = EMissionTarget::System; M.TargetName = E->Name(); }
		return true;
	}
	case EMissionKind::Impact: return PickInhabitedWorld(M, R, M.Source == EMissionSource::Event);
	case EMissionKind::StarStorm: return PickInhabitedWorld(M, R, true);
	case EMissionKind::Inquest:
	{
		// The nearest burned world to the ship that nobody has been asked about yet.
		const APlanetBody* Best = nullptr; double BestD = TNumericLimits<double>::Max();
		if (UWorld* World = GetWorld()) { for (TActorIterator<APlanetBody> It(World); It; ++It) { const double Far = It->IsGlassed() && !HasInquestAt(It->GetDisplayName()) ? FVector::Dist(It->GetActorLocation(), Last.Location) : BestD; if (Far < BestD) { BestD = Far; Best = *It; } } }
		if (!Best) { return false; }
		M.TargetKind = EMissionTarget::World; M.TargetName = Best->GetDisplayName(); return true;
	}
	case EMissionKind::Sentry:
	{
		// (Only asked of the board, or for a look at one: the nearest burned world that has not had one.)
		const APlanetBody* Best = nullptr; double BestD = TNumericLimits<double>::Max();
		TSet<FString> Had; for (const FMission& O : Missions) { if (O.Kind == EMissionKind::Sentry) { Had.Add(O.TargetName); } }
		if (UWorld* World = GetWorld()) { for (TActorIterator<APlanetBody> It(World); It; ++It) { const double Far = It->IsGlassed() && !Had.Contains(It->GetDisplayName()) ? FVector::Dist(It->GetActorLocation(), Last.Location) : BestD; if (Far < BestD) { BestD = Far; Best = *It; } } }
		if (!Best) { return false; }
		M.TargetKind = EMissionTarget::World; M.TargetName = Best->GetDisplayName(); return true;
	}
	case EMissionKind::Ark:
	{
		const APlanetBody* Best = nullptr; double BestD = TNumericLimits<double>::Max();
		TSet<FString> Had; for (const FMission& O : Missions) { if (O.Kind == EMissionKind::Ark) { Had.Add(O.Site); } }
		if (UWorld* World = GetWorld()) { for (TActorIterator<APlanetBody> It(World); It; ++It) { const double Far = It->IsGlassed() && !Had.Contains(It->GetDisplayName()) ? FVector::Dist(It->GetActorLocation(), Last.Location) : BestD; if (Far < BestD) { BestD = Far; Best = *It; } } }
		if (!Best) { return false; }
		M.Site = Best->GetDisplayName(); M.TargetKind = EMissionTarget::None; return ArkStarFor(M.Site).Star != INDEX_NONE;
	}
	case EMissionKind::Hand:
	{
		const APlanetBody* Best = nullptr; double BestD = TNumericLimits<double>::Max();
		TSet<FString> Had; for (const FMission& O : Missions) { if (O.Kind == EMissionKind::Hand) { Had.Add(O.Site); } }
		if (UWorld* World = GetWorld()) { for (TActorIterator<APlanetBody> It(World); It; ++It) { const double Far = It->IsGlassed() && !Had.Contains(It->GetDisplayName()) ? FVector::Dist(It->GetActorLocation(), Last.Location) : BestD; if (Far < BestD) { BestD = Far; Best = *It; } } }
		if (!Best) { return false; }
		TArray<FString> Worlds; M.Site = Best->GetDisplayName(); M.TargetKind = EMissionTarget::None; return HandFor(M.Site, Worlds).Rows.Num() > 0;
	}
	default: return true;   // the events bring their own target
	}
	UWorld* W = GetWorld();
	if (!W) { return false; }
	TArray<AStarSystem*> Systems; for (TActorIterator<AStarSystem> It(W); It; ++It) { if (It->bCharted) { Systems.Add(*It); } }   // nowhere nobody has been
	TArray<ASpaceStation*> Stations; for (TActorIterator<ASpaceStation> It(W); It; ++It) { Stations.Add(*It); }
	auto World = [&]() -> bool
	{
		// (Nobody needs telling what a world is like that people live on, where there is another.)
		TArray<APlanetBody*> Worlds, Empty;
		for (AStarSystem* S : Systems) { if (S->SystemName == Last.SystemName && Systems.Num() > 1) { continue; } for (APlanetBody* P : S->Planets) { if (P && P->HasSolidSurface() && !P->IsMoon()) { Worlds.Add(P); if (!P->IsInhabited()) { Empty.Add(P); } } } }
		if (Empty.Num() > 0) { Worlds = Empty; }
		if (Worlds.Num() == 0) { return false; }
		M.TargetKind = EMissionTarget::World; M.TargetName = Worlds[R.RandRange(0, Worlds.Num() - 1)]->GetDisplayName(); return true;
	};
	// (Help, cargo and talks are for somebody: never a world that nobody lives on, nor one whose people do not know that there is anybody else.)
	auto Peopled = [&]() -> bool
	{
		const UExplorationSubsystem* X = Exploration(); TArray<FString> Worlds;
		for (AStarSystem* S : Systems)
		{
			if (S->SystemName == Last.SystemName && Systems.Num() > 1) { continue; }
			if (S->SystemName == TEXT("Sol") && M.Kind != EMissionKind::Diplomacy) { continue; }   // (Earth sends help and cargo, and asks a starship for neither)
			for (APlanetBody* P : S->Planets)
			{
				if (!P || P->IsMoon() || !P->IsInhabited() || (P->HasNatives() && P->GetPeople().Age < ETechAge::Starfaring)) { continue; }
				const FString N = P->GetDisplayName(); const FCatalogueEntry* E = X ? X->EntryForWorld(N) : nullptr;
				if (!(E && E->PreWarpWorld == N)) { Worlds.AddUnique(N); }
			}
		}
		if (const UFrontierSubsystem* F = Frontier()) { for (const FString& C : F->ColonyWorlds()) { if (const FCatalogueEntry* E = X ? X->EntryForWorld(C) : nullptr; !E || E->Name() != Last.SystemName) { Worlds.AddUnique(C); } } }
		if (Worlds.Num() == 0) { return false; }
		M.TargetKind = EMissionTarget::World; M.TargetName = Worlds[R.RandRange(0, Worlds.Num() - 1)]; return true;
	};
	auto Station = [&]() -> bool
	{
		TArray<ASpaceStation*> Others; for (ASpaceStation* S : Stations) { if (S->GetDisplayName() != Last.StationName) { Others.Add(S); } }
		if (Others.Num() == 0) { return false; }
		M.TargetKind = EMissionTarget::Station; M.TargetName = Others[R.RandRange(0, Others.Num() - 1)]->GetDisplayName(); return true;
	};
	auto System = [&]() -> bool
	{
		TArray<AStarSystem*> Others; for (AStarSystem* S : Systems) { if (S->SystemName != Last.SystemName && S->SystemName != TEXT("Sol")) { Others.Add(S); } }   // (home has a fleet of its own)
		if (Others.Num() == 0) { return false; }
		M.TargetKind = EMissionTarget::System; M.TargetName = Others[R.RandRange(0, Others.Num() - 1)]->SystemName; return true;
	};
	switch (M.Kind)
	{
	case EMissionKind::Survey: return World();
	case EMissionKind::Medical: return R.FRand() < 0.6f ? Peopled() || Station() : Station() || Peopled();
	case EMissionKind::Delivery: return R.FRand() < 0.6f ? Station() || Peopled() : Peopled() || Station();
	case EMissionKind::Diplomacy: return R.FRand() < 0.5f ? Station() || Peopled() : Peopled() || Station();
	case EMissionKind::Patrol: return System();
	default: return true;   // the events bring their own target
	}
}

void UMissionSubsystem::TellOne(FMission& M, FRandomStream& R) const
{
	SlonkEveryday::FPlace At; At.bStation = M.TargetKind == EMissionTarget::Station;
	if (M.TargetKind == EMissionTarget::World && GetWorld()) { for (TActorIterator<APlanetBody> It(GetWorld()); It; ++It) { if (It->GetDisplayName() == M.TargetName) { At.bAir = It->Style.bClouds && It->Style.AtmosphereHeightKm > 0.f; break; } } }
	// (Of those that can be true there. The one that is asked for by number is told wherever it is.)
	At.bHome = M.Source == EMissionSource::Event && Last.SystemName == TEXT("Sol"); At.bBase = At.bStation && (M.TargetName.Contains(TEXT("Starbase")) || M.TargetName.Contains(TEXT("Spacedock"))); At.bStar = IsByStar();
	if (M.TargetKind == EMissionTarget::World && GetWorld()) { for (TActorIterator<AStarSystem> It(GetWorld()); It; ++It) { if (It->SystemName == TEXT("Sol")) { for (const APlanetBody* P : It->Planets) { At.bHome |= P && P->GetDisplayName() == M.TargetName; } } } }
	const int32 Telling = DevTelling >= 0 && DevTelling < SlonkEveryday::Tellings(M.Kind) ? DevTelling : SlonkEveryday::Choose(M.Kind, Missions, At, R);
	if (const TConstArrayView<const TCHAR*> Whom = SlonkEveryday::Whom(M.Kind, Telling); Whom.Num() > 0) { M.Group = Pick(R, Whom); }
	SlonkEveryday::Tell(M, Telling, At);
}

FMission UMissionSubsystem::MakeMission(EMissionKind Kind, EMissionSource Source, FRandomStream& R)
{
	FMission M; M.Id = NextId++; M.Kind = Kind; M.Source = Source; M.OfferedStardate = Stardate();
	M.From = Source == EMissionSource::Starfleet ? Pick(R, Admirals) : Source == EMissionSource::Starbase ? FString::Printf(TEXT("%s operations"), *Last.StationName) : TEXT("the bridge");
	if (!PickTarget(M, R)) { M.Id = -1; return M; }   // nowhere to send it: the caller drops it
	// Reachable at any pace: the leg at warp 7, then two to four days to do the thing.
	M.DeadlineStardate = Stardate() + TravelDays(M) + R.FRandRange(2.0, 4.0);
	const FString T = M.TargetName.IsEmpty() ? TEXT("here") : M.TargetName;
	using S = ECrewSkill; using D = ECrewDepartment;
	switch (Kind)
	{
	case EMissionKind::Rescue: case EMissionKind::Derelict: M.TargetKind = EMissionTarget::Vessel; M.TargetName = CivilianName(R); if (Kind == EMissionKind::Rescue) { M.Group = TEXT("Federation"); } TellOne(M, R); break;
	case EMissionKind::Smuggler: M.TargetKind = EMissionTarget::Vessel; M.TargetName = UniqueName(R, [&R]() { return FString::Printf(TEXT("Orion freighter %s"), Pick(R, SlonkEveryday::Orions())); }); M.Group = TEXT("Orion"); TellOne(M, R); break;
	case EMissionKind::Contact: M.TargetKind = EMissionTarget::Vessel; M.TargetName = FString::Printf(TEXT("Unknown contact %d"), M.Id); M.Group = TEXT("Unknown"); TellOne(M, R); break;
	case EMissionKind::Anomaly: M.TargetKind = EMissionTarget::None; TellOne(M, R); break;
	case EMissionKind::Survey: case EMissionKind::Delivery: case EMissionKind::Diplomacy: case EMissionKind::Medical: case EMissionKind::Patrol: case EMissionKind::Explore: TellOne(M, R); break;
	case EMissionKind::FirstContact:
	{
		const FString P = M.Group.ToString();
		// How tall they are beside us, where it is known whose people they are.
		const UExplorationSubsystem* X = Exploration();
		const FCivilization* Who = X ? X->SpacefarersHere(P) : nullptr;
		const float Body = Who ? Who->BodyScale : 1.2f;
		const TCHAR* Tall = Body >= 1.6f ? TEXT("Three of them in the shuttle bay, for they would not have stood upright in the transporter room; the mess hall has never been so quiet, or so warm afterwards.")
			: Body <= 0.7f ? TEXT("Three of them in the transporter room, none of them up to the captain's chest; the mess hall has never been so quiet, or so warm afterwards.")
			: Body < 0.95f ? TEXT("Three of them in the transporter room, a head shorter than the ensign on the console; the mess hall has never been so quiet, or so warm afterwards.")
			: Body < 1.1f ? TEXT("Three of them in the transporter room, able to look the captain in the eye; the mess hall has never been so quiet, or so warm afterwards.")
			: TEXT("Three of them in the transporter room, taller than anyone expected; the mess hall has never been so quiet, or so warm afterwards.");
		M.Title = TEXT("First contact"); M.Standing = 40;
		M.Brief = TEXT("A vessel of no known design has come out of the dark and holds station off the bow, her lights slow and strange. Nobody has met these people. Whatever is said in the next hour will be the first of it.");
		FMissionStage S0 = Stage(TEXT("Approach"), TEXT("She waits. Her hull is nothing in the registers; her drive signature is nothing in the books."));
		S0.Options.Add(Opt(TEXT("Hail on all frequencies, every protocol"), S::Diplomacy, 50.f, D::Command, TEXT("Contact.First"), TEXT("Contact.Hostile"), TEXT("A reply, in mathematics first, then in something like a greeting."), TEXT("Silence, then a burst that scrambles the forward sensors for a minute: a warning, or fear."), 1, 1, false, 0.f));
		S0.Options.Add(Opt(TEXT("Observe and record before speaking"), S::Science, 45.f, D::Science, TEXT("Contact.First"), TEXT(""), TEXT("An hour of patient listening gives the linguists a start; when the ship speaks, it is heard."), TEXT("She grows restless under the sensors; the opening is narrower."), 1, 1, false, 0.f, 100));
		S0.Options.Add(Opt(TEXT("Shields up and hold position"), S::Security, 30.f, D::Security, TEXT("Contact.Hostile"), TEXT("Contact.Hostile"), TEXT("The shields come up; she sees it and her own lights change. The security watch approves and nobody else does."), TEXT("The shields are slow, and she sees that too."), 2, 2, false, 0.f));
		FMissionStage S1 = Stage(TEXT("The exchange"), FString::Printf(TEXT("Words, or something like them, pass. They call themselves the %s. What they want is still the question."), *P));
		S1.Options.Add(Opt(TEXT("Let the linguists work through the night"), S::Science, 50.f, D::Science, TEXT("Contact.First"), TEXT(""), TEXT("By morning there is a grammar and a first conversation: they are travellers, curious, and wary of ships that arm themselves."), TEXT("The language will not open; gestures carry the rest, and gestures can be misread."), 3, 3, false, 0.f, 150));
		S1.Options.Add(Opt(TEXT("Offer the ship's own records: who we are, where we come from"), S::Diplomacy, 50.f, D::Command, TEXT("Contact.Friendly"), TEXT("Contact.Hostile"), TEXT("They answer in kind: a history, their worlds, a star chart none of ours shows."), TEXT("The offer reads as a demand; the exchange cools."), 3, 3, false, 0.f, 100));
		S1.Options.Add(Opt(TEXT("Invite a delegation aboard"), S::Diplomacy, 60.f, D::Command, TEXT("Contact.Friendly"), TEXT("Away.Danger"), Tall, TEXT("Something in the air or the light does them harm and their ship takes them back fast, and angry."), 3, 3, false, 0.2f, 200));
		FMissionStage S2 = Stage(TEXT("A hard start"), TEXT("Her weapons, if that is what they are, are live. Words will have to carry more than they should."));
		S2.Options.Add(Opt(TEXT("Lower the shields and hail"), S::Diplomacy, 60.f, D::Command, TEXT("Contact.First"), TEXT("Contact.Hostile"), TEXT("A long silence, then a reply; the start was bad and they say so, but they stay."), TEXT("She fires once across the bow and goes. The histories will not be kind."), 1, -1, true, 0.1f));
		S2.Options.Add(Opt(TEXT("Hold, and wait for her to speak"), S::Command, 45.f, D::Command, TEXT("Contact.First"), TEXT("Contact.Hostile"), TEXT("She speaks first, a plain carrier wave and a tone, and the linguists have their start."), TEXT("She leaves. The chance goes with her."), 1, -1, true, 0.f));
		FMissionStage S3 = Stage(TEXT("Terms"), FString::Printf(TEXT("The %s are ready to talk about what comes next."), *P));
		S3.Options.Add(Opt(TEXT("Offer a treaty of friendship between their people and the Federation"), S::Diplomacy, 55.f, D::Command, TEXT("Contact.Friendly"), TEXT("Contact.Hostile"), TEXT("Accepted, in their way: a gift of their charts, and the name that they have for us, with leave to use it. First contact, and it holds."), TEXT("They are not ready for treaties; they go, politely, with the door open a crack."), -1, -1, false, 0.f, 400));
		S3.Options.Add(Opt(TEXT("Trade: medical supplies for their charts"), S::Operations, 45.f, D::Operations, TEXT("Contact.Friendly"), TEXT(""), TEXT("Their charts for a hold of supplies; the science officer will be a week reading them."), TEXT("The trade falls through over what a unit of anything is worth."), -1, -1, false, 0.f, 300));
		S3.Options.Add(Opt(TEXT("Part in peace, and leave the rest for the diplomats"), S::Command, 25.f, D::Command, TEXT("Contact.First"), TEXT(""), TEXT("A last exchange of signals and she turns away. The diplomats will have their day."), TEXT("She goes without a word; a start, all the same."), -1, -1, false, 0.f, 150));
		M.Stages = { S0, S1, S2, S3 }; break;
	}
	case EMissionKind::PreWarp:
	{
		M.Title = FString::Printf(TEXT("A civilisation on %s"), *T); M.Standing = 12; M.FailLoss = 30;
		M.Brief = FString::Printf(TEXT("%s has a people of its own: their towns, their roads, a people who have not left their world. The Prime Directive applies. Nothing the ship does here can be undone."), *T);
		// What is to be seen of them from up here, and their name for themselves, where the world is here to look at.
		const UExplorationSubsystem* X = Exploration();
		const FCivilization* Who = X ? X->NativesHere(M.TargetName) : nullptr;
		const FString How = Who ? Who->BuildsHow() : FString(), Named = Who && M.Group == FName(*Who->Species) ? FString::Printf(TEXT(" They call themselves the %s."), *Who->Species) : FString();
		FMissionStage S0 = Stage(TEXT("In orbit"), FString::Printf(TEXT("%s turns below, its lights coming on along the terminator.%s Their sky is clear of anything that might see the ship, so far."), *T,
			How.IsEmpty() ? TEXT("") : *FString::Printf(TEXT(" The long lenses show %s."), *How)));
		S0.Options.Add(Opt(TEXT("Observe from high orbit, sensors passive"), S::Science, 40.f, D::Science, TEXT("Discovery"), TEXT(""), *(FString(TEXT("Days of patient listening: their broadcasts, their cities, their arguments. A people, recorded.")) + Named), TEXT("The sensors catch little through their weather; the record is thin."), -1, -1, false, 0.f, 150));
		S0.Options.Add(Opt(TEXT("A survey party in disguise, on the ground"), S::Science, 60.f, D::Science, TEXT("Away.Routine"), TEXT("Away.Danger"), TEXT("The party walks their streets for a day and comes back with more than any orbit could give."), TEXT("A face seen too closely; the party comes back in a hurry and leaves a story behind."), -1, -1, false, 0.35f, 250));
		S0.Options.Add(Opt(TEXT("Make contact: they are ready"), S::Diplomacy, 70.f, D::Command, TEXT("Contact.First"), TEXT("Contact.Hostile"), TEXT("They were ready. A landing in daylight, a crowd, and a world that will never be the same, for the better. Starfleet asks who gave the order."), TEXT("They were not ready. A world changed by a ship in the sky, and the Directive broken."), -1, -1, true, 0.f, 200));
		S0.Options.Last().Pays = -1.25f;   // (the Directive is broken by it, however it goes)
		M.Stages = { S0 }; break;
	}
	case EMissionKind::Beacon:
	{
		M.Title = TEXT("An ancient beacon"); M.Standing = 15;
		M.Brief = TEXT("Something older than any people known is transmitting from the edge of the system: a pattern, patient, repeating, and pointed somewhere.");
		FMissionStage S0 = Stage(TEXT("The signal"), TEXT("The pattern is mathematics, then coordinates, then something nobody can read."), false);
		S0.Options.Add(Opt(TEXT("Decode the coordinates"), S::Science, 50.f, D::Science, TEXT("Discovery"), TEXT(""), TEXT("It points at a star in the catalogue nobody has visited."), TEXT("The coordinates will not resolve; the signal keeps its secret."), 1, -1, false, 0.f, 100));
		S0.Options.Add(Opt(TEXT("Record it and let Starfleet's cryptographers have it"), S::Operations, 30.f, D::Science, TEXT(""), TEXT(""), TEXT("Recorded; a copy goes home by subspace."), TEXT("Recorded, badly."), -1, -1, false, 0.f, 40));
		FMissionStage S1 = Stage(TEXT("The source"), TEXT("The signal is louder here. Somewhere in this system is what sent it."));
		S1.Options.Add(Opt(TEXT("Search the system for the source"), S::Science, 55.f, D::Science, TEXT("Discovery"), TEXT("Away.Danger"), TEXT("On a dead moon, a structure older than the mountains, still transmitting: a find for the histories."), TEXT("Weeks of searching turn up nothing but the signal; it goes on without them."), -1, -1, false, 0.15f, 500));
		M.Stages = { S0, S1 }; break;
	}
	case EMissionKind::Outpost:
	{
		M.Title = FString::Printf(TEXT("An outpost at %s"), *T); M.Standing = 15;
		M.Brief = FString::Printf(TEXT("Starfleet wants the Federation's flag in %s: an outpost module, a crew of thirty, and a station off one of its worlds. The module waits in a starbase's yard."), *T);
		FMissionStage S0 = StageAt(TEXT("The module"), TEXT("The outpost module is a hundred metres of prefabricated station in the yard, and thirty people with their lives in crates."), EMissionTarget::Station, TEXT(""));
		S0.Options.Add(Opt(TEXT("Take on the module and its crew"), S::Operations, 35.f, D::Operations, TEXT(""), TEXT(""), TEXT("Loaded, lashed and logged; the yard waves them off."), TEXT("Loaded, after a day of arguments about the manifest."), 1, 1, false, 0.f));
		S0.Options.Add(Opt(TEXT("Load it fast and go"), S::Engineering, 45.f, D::Engineering, TEXT(""), TEXT("Away.Danger"), TEXT("Six hours, not a day; the chief says never again."), TEXT("A crate goes adrift in the bay and a hand with it."), 1, 1, false, 0.1f));
		FMissionStage S1 = StageAt(TEXT("The site"), FString::Printf(TEXT("%s's worlds turn below the sensors. The outpost will be off one of them for a century; the choice is the ship's."), *T), EMissionTarget::System, T);
		S1.Options.Add(Opt(TEXT("Survey the worlds for a site"), S::Science, 45.f, D::Science, TEXT("Discovery"), TEXT(""), TEXT("The science watch picks a world with water and a quiet sky."), TEXT("The survey is thin; the first solid world will have to do."), 2, 2, false, 0.f, 80));
		S1.Options.Add(Opt(TEXT("Put it off the first solid ground"), S::Engineering, 35.f, D::Engineering, TEXT(""), TEXT(""), TEXT("Done; it is not elegant."), TEXT("Done, in a worse orbit than meant."), 2, 2, false, 0.f));
		FMissionStage S2 = StageAt(TEXT("Raising the outpost"), TEXT("The module is in orbit off the world; now it becomes a station."), EMissionTarget::System, T);
		S2.Options.Add(Opt(TEXT("Land the module and raise the outpost"), S::Engineering, 50.f, D::Engineering, TEXT("Away.Routine"), TEXT("Away.Danger"), TEXT("The dome is up and the lights are on; the crew's first signal home is a photograph."), TEXT("A strut fails on the way in; a day lost and someone hurt."), -1, 2, false, 0.15f, 60));
		M.Stages = { S0, S1, S2 }; break;
	}
	case EMissionKind::Colony:
	{
		M.Title = FString::Printf(TEXT("Settle %s"), *T); M.Standing = 25;
		M.Brief = FString::Printf(TEXT("Eight hundred settlers have asked Starfleet for %s, and Starfleet has asked the ship: carry them from the starbase where they wait, land them, and see them through their first weeks."), *T);
		FMissionStage S0 = StageAt(TEXT("Embarkation"), TEXT("Eight hundred people and their seed stock, their animals and their arguments, on a starbase's concourse."), EMissionTarget::Station, TEXT(""));
		S0.Options.Add(Opt(TEXT("Embark the settlers and their seed stock"), S::Medicine, 40.f, D::Medical, TEXT(""), TEXT(""), TEXT("Every one of them examined, inoculated and berthed; the ship is a town for a week."), TEXT("Berthed, the examinations half done; sickbay will catch up on the way."), 1, 1, false, 0.f));
		S0.Options.Add(Opt(TEXT("Take the volunteers and the stores there are"), S::Operations, 35.f, D::Operations, TEXT(""), TEXT(""), TEXT("Six hundred of the keenest and what will fit."), TEXT("Five hundred, and short of everything."), 1, 1, false, 0.f));
		FMissionStage S1 = Stage(TEXT("The landing"), FString::Printf(TEXT("%s below, green and brown and blue; the settlers at the viewports have gone quiet."), *T));
		S1.Options.Add(Opt(TEXT("Shuttle them down a hundred at a time"), S::Engineering, 50.f, D::Engineering, TEXT("Away.Routine"), TEXT("Away.Danger"), TEXT("Eight flights, two days, nobody hurt; the last shuttle brings the chief's tools."), TEXT("The sixth flight lands hard; there are injuries, and the settlers help carry."), 2, 2, false, 0.2f));
		S1.Options.Add(Opt(TEXT("Beam them down and the cargo after"), S::Operations, 45.f, D::Operations, TEXT(""), TEXT(""), TEXT("Twenty at a time all day; the transporter chief sleeps for a week."), TEXT("A pattern buffer fault; one group is a long hour in the buffer, and shaken."), 2, 2, false, 0.f));
		FMissionStage S2 = Stage(TEXT("The first weeks"), TEXT("Tents, then prefabs, then the first crop. The ship can stay a while."));
		S2.Options.Add(Opt(TEXT("See them through the first weeks"), S::Medicine, 45.f, D::Medical, TEXT("Away.Routine"), TEXT(""), TEXT("A fever is caught early, a well is sited, a child is born aboard; they will be all right."), TEXT("A fever runs through the camp before it is caught; they will be all right, mostly."), -1, -1, false, 0.f, 100));
		S2.Options.Add(Opt(TEXT("Leave them to it and report"), S::Command, 30.f, D::Command, TEXT(""), TEXT(""), TEXT("They wave the ship off. The chief says they will manage."), TEXT("They watch the ship go."), -1, -1, false, 0.f));
		M.Stages = { S0, S1, S2 }; break;
	}
	case EMissionKind::Starbase:
	{
		M.Title = FString::Printf(TEXT("A starbase for %s"), *T); M.Standing = 40;
		M.DeadlineStardate += UFrontierSubsystem::StarbaseWorksHours / 24.0;   // the works themselves, on top of the leg and the margin
		M.Brief = FString::Printf(TEXT("Starfleet will build a starbase in %s: the construction corps and the first hull sections wait at a starbase, the works take days, and the ship holds the ground."), *T);
		FMissionStage S0 = StageAt(TEXT("The corps"), TEXT("Four hundred of the construction corps and the first hull sections: a starbase in kit form."), EMissionTarget::Station, TEXT(""));
		S0.Options.Add(Opt(TEXT("Embark the construction corps and the hull sections"), S::Engineering, 45.f, D::Engineering, TEXT(""), TEXT(""), TEXT("Embarked; the bay has never been so full."), TEXT("Embarked, over two days instead of one."), 1, 1, false, 0.f));
		FMissionStage S1 = StageAt(TEXT("The keel"), FString::Printf(TEXT("%s, and the place the station will be. The corps are ready."), *T), EMissionTarget::System, T);
		S1.Options.Add(Opt(TEXT("Lay the keel"), S::Engineering, 50.f, D::Engineering, TEXT("Discovery"), TEXT(""), TEXT("The keel is laid, the first section is lit, the works begin."), TEXT("The first section is set wrong and reset; a day lost, then the works begin."), 2, 2, false, 0.f));
		FMissionStage S2 = StageAt(TEXT("The works"), TEXT("The station grows a section a day. The ship holds station while it does."), EMissionTarget::System, T);
		S2.Options.Add(Opt(TEXT("Hold station and guard the works"), S::Tactical, 40.f, D::Security, TEXT(""), TEXT(""), TEXT("A quiet watch; the corps wave."), TEXT("A raider's probe, driven off; the corps lose a day."), 2, 2, false, 0.f));
		S2.Options.Last().Hours = 6.f;
		FMissionOption Cm = Opt(TEXT("Commission the starbase"), S::Command, 0.f, D::Command, TEXT("Discovery"), TEXT(""), TEXT("Her number is read, her flag is up and her patrol ships are out: a home in new space."), TEXT(""), -1, -1, false, 0.f, 100);
		Cm.bNeedsWorks = true; S2.Options.Add(Cm);
		M.Stages = { S0, S1, S2 }; break;
	}
	case EMissionKind::Impact:
	{
		// The rock: named for the stardate, one in three a comet; the hours to its landing budget the deadline (an
		// order's leg counted in).
		const bool bComet = R.FRand() < 0.34f;
		M.Site = FString::Printf(TEXT("%s %d-%c"), bComet ? TEXT("Comet") : TEXT("Asteroid"), (int32)Stardate(), TCHAR('A' + (M.Id % 26)));
		M.ImpactHours = (Source == EMissionSource::Event ? 0.0 : TravelDays(M) * 24.0) + R.FRandRange(20.0, 44.0);
		M.DeadlineStardate = Stardate() + M.ImpactHours / 24.0;
		M.Title = FString::Printf(TEXT("%s: %s"), *M.Site, *T); M.Standing = 35; M.FailLoss = 40;
		M.Brief = FString::Printf(TEXT("%s on a closing course with %s: %s a kilometre or more across, and in %.0f hours it lands. %s has people on it."), *M.Site, *T, bComet ? TEXT("dirty ice") : TEXT("rock"), M.ImpactHours, *T);
		FMissionStage S0 = Stage(TEXT("The track"), TEXT("The sensors have it; the rest is what to do before it arrives."), false);
		S0.Options.Add(Opt(TEXT("Refine its orbit"), S::Science, 40.f, D::Science, TEXT("Discovery"), TEXT(""), TEXT("The track is sure now: the hour, the place, the size of it."), TEXT("The track is rough; the hour is a guess."), 1, 1, false, 0.f, 80));
		S0.Options.Add(Opt(TEXT("Warn the world and begin the evacuation"), S::Operations, 45.f, D::Operations, TEXT(""), TEXT(""), TEXT("The word goes down and the roads fill; if it lands, fewer die."), TEXT("The word goes down and is not believed; some leave."), 1, 1, false, 0.f));
		FMissionStage S1 = StageAt(TEXT("Divert it"), TEXT("The rock turns slowly in the lights, a mountain out of place. There is time for one thing at a time."), EMissionTarget::Vessel, M.Site);
		S1.Options.Add(Opt(TEXT("Tractor it off its course"), S::Engineering, 50.f, D::Engineering, TEXT(""), TEXT(""), TEXT("The beam holds for an hour and the course bends by a hair: enough."), TEXT("The beam loses its grip; the course is what it was."), -1, 1, false, 0.f));
		S1.Options.Add(Opt(TEXT("Break it up with torpedoes"), S::Tactical, 45.f, D::Security, TEXT(""), TEXT(""), TEXT("A spread, placed; the rock comes apart and the pieces go wide."), TEXT("The spread scars it and it rolls on."), -1, 1, false, 0.f));
		S1.Options.Add(Opt(TEXT("A party to plant charges on it"), S::Engineering, 60.f, D::Engineering, TEXT("Away.Routine"), TEXT("Away.Danger"), TEXT("The charges are set in a seam and the rock splits clean."), TEXT("The seam gives early; the party is got off, not all of it whole."), -1, 1, false, 0.3f, 120));
		M.Stages = { S0, S1 }; break;
	}
	case EMissionKind::TimeLoop:
	{
		// A fold in time: a lock left on an old road by the people who raised the rings and the standing stones. It
		// holds a ship with a live drive in one closed watch, which comes round until she is got out of it; and there
		// are four ways out, each with its own price (LeaveFold): answer the stone, go through it cold, break it, or
		// ride the closing and be thrown days on. One stage; an option costs hours of the watch; what it teaches is
		// kept from pass to pass (Marks), what it makes ready is not (Readied). The stone takes one answer of three,
		// another in every fold (Secret): the dead hull and the stone's faces each rule one out, and a wrong answer
		// costs the pass, an hour of every pass after, and a blow to the ship. The twelfth pass is the last (ComeRound).
		M.Title = TEXT("A fold in time"); M.Standing = 40; M.TargetKind = EMissionTarget::None; M.PassHours = 5.0;
		M.Secret = R.RandRange(0, (1 << 20) - 1);
		M.Brief = TEXT("The chronometers have fallen out with the stars: every clock aboard agrees with every other, and none with the pulsars. Science reports a fold in space across the course, closing on the ship. Five hours, at the rate it is going.");
		// What the ship's earlier folds left: one answered, and Science knows the next at sight; one broken, and the
		// next stone is the harder to satisfy.
		const bool bWary = Remembers(TEXT("Lock.Broken"));
		if (Remembers(TEXT("Lock.Answered"))) { M.Marks.Add(TEXT("Met")); M.Marks.Add(TEXT("Curve")); M.Marks.Add(TEXT("Anchor")); }
		if (bWary) { M.Marks.Add(TEXT("Wary")); }
		FMissionOption Scan = Opt(TEXT("Close in and scan the fold"), S::Science, 55.f, D::Science, TEXT("Discovery"), TEXT(""), TEXT("It is a closed curve: space and time bent round to meet themselves, and the ship inside. It has her by the drive's own field, and when it closes the field is what it will tear. There is other metal in the fold, cold and old; and at the seam a hard point the whole of it hangs from, like a net from a float."), TEXT("The sensors return the ship's own echo and nothing else."), 0, 0, false, 0.f, 150);
		Scan.Hours = 2.f; Scan.GivesMark = TEXT("Curve");
		FMissionOption Hail = Opt(TEXT("Hail Starfleet"), S::Operations, 35.f, D::Operations, TEXT(""), TEXT(""), TEXT("The hail comes back to the ship an hour before it was sent, in the communications officer's own voice."), TEXT("No answer, on any band."), 0, 0, false, 0.f, 30);
		Hail.Hours = 1.f; Hail.GivesMark = TEXT("Hailed");
		FMissionOption Doctor = Opt(TEXT("Ask the doctor what ails them"), S::Medicine, 55.f, D::Medical, TEXT(""), TEXT(""), TEXT("It is not memory, the doctor says. It is an echo: what a watch learns is carried into the next, in the hands more than the head. And if the fold carries that through its closing, it might carry a ship."), TEXT("Fatigue, the doctor says, and prescribes sleep."), 0, 0, false, 0.f, 60);
		Doctor.Hours = 1.f; Doctor.MinPass = 1; Doctor.GivesMark = TEXT("Echoes");
		FMissionOption Probe = Opt(TEXT("Send a probe to the hard point"), S::Science, 70.f, D::Science, TEXT("Discovery"), TEXT(""), TEXT(""), TEXT("The probe's track bends away from the seam, and it is lost."), 0, 0, false, 0.f, 120);
		Probe.SuccessText = FString::Printf(TEXT("A stone the size of a shuttle, worked on every face and older than anything in the catalogue: the same hands raised the rings and the standing stones. The fold hangs from it. It is a lock on an old road, and it is calling, five beats over and over: %s. It wants an answer."), LockCall(M));
		Probe.Hours = 3.f; Probe.NeedsMark = TEXT("Curve"); Probe.GivesMark = TEXT("Anchor");
		FMissionOption Hull = Opt(TEXT("Board the dead hull"), S::Science, 65.f, D::Science, TEXT("Away.Routine"), TEXT("Away.Danger"), TEXT(""), TEXT("Every hatch is sealed from within, and the party's air runs short before one is cut. They are brought back with nothing."), 0, 0, false, 0.2f, 80);
		Hull.SuccessText = FString::Printf(TEXT("Another people's ship, of no make in the catalogue, held here as we are and long dead in it. %s"), LockHullClue(LockHullTried(M)));
		Hull.Hours = 2.f; Hull.NeedsMark = TEXT("Curve"); Hull.GivesMark = TEXT("Hull");
		FMissionOption Faces = Opt(TEXT("Read the stone's faces"), S::Science, 75.f, D::Science, TEXT("Discovery"), TEXT(""), LockCarvedClue(LockCarvedOut(M)), TEXT("The marks will not resolve at this range before the hours given to them are gone."), 0, 0, false, 0.f, 100);
		Faces.Hours = 2.f; Faces.NeedsMark = TEXT("Anchor"); Faces.GivesMark = TEXT("Faces");
		FMissionOption Brace = Opt(TEXT("Clear the forward decks and rig for a blow"), S::Security, 35.f, D::Security, TEXT(""), TEXT(""), TEXT("The forward sections are cleared and every hand is at a brace. It is to do again if the watch comes round."), TEXT("The drill goes badly: sections report late, and not all of them."), 0, 0, false, 0.f);
		Brace.Hours = 1.f; Brace.NeedsMark = TEXT("Curve"); Brace.MakesReady = TEXT("Braced");
		FMissionOption Cold = Opt(TEXT("Shut the warp core down cold"), S::Engineering, 65.f, D::Engineering, TEXT(""), TEXT(""), TEXT("With the core cold there is no field for the fold to grip. It closes on dead metal and goes through her like weather: to the lock she is drift, and drift goes free."), TEXT("The core will not go cold in the hours given to it."), -1, 0, false, 0.f, 60);
		Cold.Hours = 4.f; Cold.NeedsMark = TEXT("Curve"); Cold.Exit = TEXT("Cold"); Cold.ExitStanding = 35;
		// (Breaking it needs nothing known but where it is: the quickest way out, and the one taken blind.)
		FMissionOption Break = Opt(TEXT("Torpedo the hard point"), S::Tactical, 75.f, D::Security, TEXT(""), TEXT(""), TEXT("The hard point breaks. The fold lets go all at once and throws the ship clear like a shot from a sling; astern there is dust, and nothing holding anything."), TEXT("The spread bursts short: the fold bends its track away from the seam."), -1, 0, false, 0.2f);
		Break.Hours = 1.f; Break.NeedsMark = TEXT("Curve"); Break.Exit = TEXT("Broken"); Break.ExitStanding = 20; Break.SaferWhenReady = TEXT("Braced");
		FMissionOption Ride = Opt(TEXT("Ride the closing through"), S::Helm, 85.f, D::Helm, TEXT("Discovery"), TEXT(""), TEXT("She holds the fold's own pitch as it closes, and is carried through the closing as the echoes are: out, clear, and no hour of her own spent. The stars' hours are another matter."), TEXT("She slips off the pitch, and the closing takes her as it did before."), -1, 0, false, 0.25f, 150);
		Ride.Hours = 1.f; Ride.NeedsMark = TEXT("Curve"); Ride.NeedsMark2 = TEXT("Echoes"); Ride.Exit = TEXT("Thrown"); Ride.ExitStanding = 30; Ride.bFailEndsPass = true; Ride.SaferWhenReady = TEXT("Braced");
		FMissionOption Run = Opt(TEXT("Come about and run for clear space"), S::Helm, 40.f, D::Helm, TEXT(""), TEXT(""), TEXT("The helm steers a straight line and the stars draw it into a circle: every heading bends back to the same place. Then the fold closes."), TEXT("She runs, and the fold runs with her. Then it closes."), 0, 0, false, 0.f);
		// (An order, not an attempt: there is no check in it, and nothing to be got by repeating it.)
		Run.bSure = true; Run.bSuccessEndsPass = true; Run.bFailEndsPass = true;
		FMissionStage S0 = Stage(TEXT("The forenoon watch"), FString(), false);
		S0.Options = { Scan, Hail, Doctor, Probe, Hull, Faces };
		// The three answers: one is the stone's; the others are refused whoever sends them, and are known for it after.
		for (int32 k = 0; k < 3; ++k)
		{
			FMissionOption Answer = Opt(LockAnswerText(k), S::Operations, bWary ? 95.f : 80.f, D::Operations, TEXT("Discovery"), TEXT(""), TEXT("The stone takes the answer. The fold opens along its seam like a lock gate, and the road beyond it is clear."), TEXT("The answer goes out ragged, out of time with the call. The stone waits: it has not refused."), -1, 0, false, 0.f, 250);
			Answer.Hours = 1.f; Answer.NeedsMark = TEXT("Anchor"); Answer.NotIfMark = LockRefusedMark(k); Answer.Exit = TEXT("Answered"); Answer.ExitStanding = 50;
			Answer.WrongBlow = 25.f; Answer.SaferWhenReady = TEXT("Braced");
			if (k != LockAnswer(M))
			{
				// (Everything the board shows of it is as the right one's: only the stone knows the difference.)
				Answer.bWrong = true; Answer.FailText = TEXT("The stone goes dark: refused. The fold closes at once, and harder than before.");
				Answer.FailGivesMark = LockRefusedMark(k); Answer.bFailEndsPass = true; Answer.FailShortensPass = 1.f;
			}
			S0.Options.Add(Answer);
		}
		S0.Options.Append({ Brace, Cold, Break, Ride, Run });
		M.Stages = { S0 };
		M.Stages[0].Text = LoopWatchText(M);
		break;
	}
	case EMissionKind::Leviathan:
	{
		// A leviathan alongside (the helpers above): one stage, and so many hours of work before it is against the
		// hull. Three findings each strike out one reading of what it wants; four gifts, one of them wanted, each
		// with a price of its own that is paid whether it was wanted or not; and four ways of parting from it
		// (LeaveLeviathan): given what it wants, left to take it, driven off by the ship's own guns, or left astern
		// at warp, to follow. Nothing here waits on the clock: the captain's order ends it, whenever it is given.
		M.Title = TEXT("A leviathan alongside"); M.Standing = 0; M.TargetKind = EMissionTarget::None;
		// One left astern is the same creature come back: the same want, what was learned of it, and less patience.
		const FMission* Was = nullptr;
		// (Only as the thing that happens, alongside at once: an offer of one, which only the console makes, is a
		// stranger, and leaves the one that follows still to come.)
		if (Source == EMissionSource::Event && Remembers(TEXT("Leviathan.Astern")))
		{
			for (const FMission& Old : Missions) { if (Old.Kind == EMissionKind::Leviathan && Old.Exit == FName(TEXT("Slipped"))) { Was = &Old; } }
			Legacy.Remove(TEXT("Leviathan.Astern"));
		}
		if (Was)
		{
			M.Secret = Was->Secret; M.Site = Was->Site; M.Marks = Was->Marks; M.Pass = Was->Pass + 1;
			M.Brief = TEXT("It is back. The leviathan that was left astern has come up with the ship again and laid itself along the starboard beam as before: the same one, by the stone in its case. It is edging in.");
		}
		else
		{
			M.Secret = R.RandRange(0, (1 << 20) - 1);
			M.Site = FString::Printf(TEXT("Leviathan %d-%c"), (int32)Stardate(), TCHAR('A' + (M.Id % 26)));
			M.Brief = TEXT("Something has come up from astern and laid itself along the starboard beam: a living thing nine kilometres long, cased in rock and wreck, pale lights in the seams of its case and one worked stone set among the wreck. It keeps the ship's course and speed to the metre, and it is edging in. It has not said what it wants.");
			// What the ship's earlier meetings left: on the old road (a lock answered, and it may know the beats; one
			// broken, and it comes on the faster, unless its kind have had better of her since), and with its kind (one
			// given what it wanted, and this one's call is read as it comes up; one burned, and this one comes on fast).
			if (Remembers(TEXT("Lock.Answered"))) { M.Marks.Add(TEXT("Road")); }
			if (Remembers(TEXT("Lock.Broken")) && !Remembers(TEXT("Leviathan.Given"))) { M.Marks.Add(TEXT("Wary")); }
			if (Remembers(TEXT("Leviathan.Blooded"))) { M.Marks.Add(TEXT("Shut")); }
			if (Remembers(TEXT("Leviathan.Given"))) { M.Marks.Add(TEXT("Call")); M.Marks.Add(TEXT("Filed")); }
		}
		M.PassHours = LevHours(M, M.Pass);
		M.HoursLeft = M.PassHours;
		FMissionStage S0 = Stage(TEXT("Alongside"), FString(), false);
		// What can be found out: each its hours, each one reading struck out. (Surer checks than the gifts': a crew
		// that carries a gift only three times in four must still do better by finding out than by guessing.)
		FMissionOption Listen = Opt(TEXT("Listen to it across the bands"), S::Operations, 55.f, D::Operations, TEXT("Discovery"), TEXT(""), LevClue(0, LevRuledOut(M, 0)), TEXT("It calls on a dozen bands at once; the hour goes in sorting them."), 0, 0, false, 0.f, 60);
		Listen.Hours = 1.f; Listen.GivesMark = LevSourceMark(0);
		FMissionOption Plot = Opt(TEXT("Plot its course back"), S::Science, 60.f, D::Science, TEXT("Discovery"), TEXT(""), LevClue(1, LevRuledOut(M, 1)), TEXT("The plot is too thin to carry its track past yesterday."), 0, 0, false, 0.f, 80);
		Plot.Hours = 2.f; Plot.GivesMark = LevSourceMark(1);
		FMissionOption Boat = Opt(TEXT("Send a boat down its length"), S::Helm, 65.f, D::Helm, TEXT("Away.Routine"), TEXT("Away.Danger"), LevClue(2, LevRuledOut(M, 2)), TEXT("Its wash throws the boat off twice before she can lie alongside; she comes back with nothing seen."), 0, 0, false, 0.2f, 100);
		Boat.Hours = 2.f; Boat.GivesMark = LevSourceMark(2);
		// (An order: a ship the road knows shows it the road's own beats, and it gives her room, the once.)
		FMissionOption Beats = Opt(TEXT("Show it the road's five beats"), S::Operations, 0.f, D::Operations, TEXT(""), TEXT(""), TEXT("Five beats on the running lights, as the stone gave them. It checks, as its kind check at every lock on the road, and falls back."), TEXT(""), 0, 0, false, 0.f);
		Beats.bSure = true; Beats.Hours = 1.f; Beats.NeedsMark = TEXT("Road"); Beats.GivesMark = TEXT("Hailed");
		S0.Options = { Listen, Plot, Boat, Beats };
		// The four gifts. One is what it wants; the others are done as ordered, and are not (and everything the board
		// shows of a gift is the same whichever it is: only the creature knows the difference).
		struct FLevGift { const TCHAR* Text; S Skill; float Difficulty; D Party; float Hours; float Risk; const TCHAR* FailTag; const TCHAR* Wanted; const TCHAR* NotWanted; const TCHAR* Failed; };
		static const FLevGift Gifts[4] = {
			{ TEXT("Give it plate: the lockers' stock and a strake of hull"), S::Operations, 70.f, D::Operations, 1.f, 0.f, TEXT(""),
				TEXT("It takes the plate as a hand takes a coin, sets it into its case, and turns away down its road."),
				TEXT("The plate drifts down its whole length untouched. It comes on."),
				TEXT("The stock fouls in the lock and is got back aboard.") },
			{ TEXT("Shut the warp core down cold"), S::Engineering, 70.f, D::Engineering, 3.f, 0.f, TEXT(""),
				TEXT("As the field dies its head lifts off the ship, as if a door had shut on a noise. It listens; it finds its road; it goes."),
				TEXT("The core is cold, and it has not slowed. It comes on, and now there is no going to warp."),
				TEXT("The core will not go cold in the hours given to it.") },
			{ TEXT("Lay her lee over it and hold"), S::Helm, 70.f, D::Helm, 2.f, 0.f, TEXT(""),
				TEXT("She spreads her shields head to the star, and it settles into their shadow like a ship into a berth. A day and a night; then it goes."),
				TEXT("Two hours it lies in her shadow, then moves out into the glare. It comes on."),
				TEXT("She cannot be held head to the star so close aboard it.") },
			{ TEXT("Send parties across to tend it"), S::Medicine, 75.f, D::Medical, 2.f, 0.35f, TEXT("Away.Danger"),
				TEXT("It lifts its plates to them down its whole length; under them is a century of grit it could not reach. They work it clean in a watch, and it goes."),
				TEXT("They find nothing under its plates to do, and it rolls to be rid of them. It comes on."),
				TEXT("A plate comes down early; the parties are got off in a hurry.") } };
		for (int32 k = 0; k < 4; ++k)
		{
			const FLevGift& G = Gifts[k];
			const bool bWanted = k == LevWant(M);
			FMissionOption Gift = Opt(G.Text, G.Skill, G.Difficulty, G.Party, TEXT("Beast.Tended"), G.FailTag, G.Wanted, bWanted ? G.Failed : G.NotWanted, -1, 0, false, G.Risk, 200);
			Gift.Hours = G.Hours; Gift.NotIfMark = LevGiftMark(k); Gift.Exit = TEXT("Given"); Gift.ExitStanding = 45;
			if (!bWanted) { Gift.bWrong = true; Gift.FailGivesMark = LevGiftMark(k); }
			S0.Options.Add(Gift);
		}
		// Standing fast: always there, no hours, no check. What it does says what it wanted.
		static const TCHAR* Takes[4] = {
			TEXT("It lays its head along the hull and takes a strake of her plating, lifted like bark, with whatever was behind it. Then it goes."),
			TEXT("It leans on the nacelles until the field dies and the core with it, lifts its head as if listening, and goes."),
			TEXT("It shoulders in under her shields to lie in their shadow, hard against her, and every frame in her feels it. Then it goes."),
			TEXT("It rubs its fouled flank down the length of her, plate grinding on plate. Then it goes.") };
		FMissionOption Stand = Opt(TEXT("Stand fast and let it come"), S::Command, 0.f, D::Command, TEXT(""), TEXT(""), Takes[LevWant(M)], TEXT(""), -1, -1, false, 0.f, 150);
		Stand.bSure = true; Stand.Exit = TEXT("Taken"); Stand.ExitStanding = 10;
		S0.Options.Add(Stand);
		M.Stages = { S0 };
		M.Stages[0].Text = LeviathanText(M);
		break;
	}
	case EMissionKind::GlassWorld:
	{
		// A world under glass (GlassWorld.h, GlassAfter): one stage and one budget, the lamp's hours, each a century of
		// theirs. The board says what would open the shell and how they stand; what an hour's sending makes of a
		// century is by what sort of people they are, one of four, which nothing on the board tells but what they do.
		// Six ways out by the captain's order or by their own hands (EndGlass), each said before it is taken.
		M.Title = TEXT("A world under glass"); M.Standing = 0;
		M.Secret = R.RandRange(0, (1 << 20) - 1);
		const FGlassState Start = SlonkGlass::Start(M.Secret);
		SlonkGlass::Keep(Start, M.Gauges);
		M.Brief = FString::Printf(TEXT("There is a shell of glass off the bow, four hundred kilometres across and on no chart, and there is a world under it: a sea, weather, towns.%s The snows come and go on it every thirty-six seconds: a century goes by in there to our hour. There is no sun under the glass. There is a lamp, that goes round, and it is failing."),
			M.Group.IsNone() ? TEXT("") : *FString::Printf(TEXT(" They call themselves the %s."), *M.Group.ToString()));
		// What the ship's earlier travels left: a lock on the same makers' road answered, and its marks are known; one
		// broken, and this is shut the harder; one of these opened, and the next one's lamp can be trimmed.
		if (Remembers(TEXT("Lock.Answered"))) { M.Marks.Add(TEXT("Marks")); }
		if (Remembers(TEXT("Lock.Broken"))) { M.Marks.Add(TEXT("Wary")); }
		if (Remembers(TEXT("Glass.Opened"))) { M.Marks.Add(TEXT("Trimmed")); }
		M.PassHours = SlonkGlass::LampHours - (M.Marks.Contains(TEXT("Wary")) ? 1.0 : 0.0) + (M.Marks.Contains(TEXT("Trimmed")) ? 1.0 : 0.0);
		M.HoursLeft = M.PassHours;
		FMissionStage S0 = Stage(TEXT("Off the glass"), FString(), true);
		auto Sending = [](const TCHAR* Text, const TCHAR* Does, S Skill, float Difficulty, D Party, const TCHAR* Went, const TCHAR* Ragged, int32 Science)
		{
			FMissionOption O = Opt(Text, Skill, Difficulty, Party, TEXT(""), TEXT(""), Went, Ragged, 0, 0, false, 0.f, Science);
			O.Hours = 1.f; O.Does = Does; return O;
		};
		const TCHAR* Ragged = TEXT("It went in ragged, and what reached them was weather.");
		S0.Options.Add(Sending(TEXT("Send them sums and the working of metals"), TEXT("Sums"), S::Science, 60.f, D::Science, TEXT("It goes in on a band they will find, in an order they can follow."), Ragged, 20));
		S0.Options.Add(Sending(TEXT("Send them how other worlds made their peace"), TEXT("Law"), S::Diplomacy, 60.f, D::Command, TEXT("It goes in: nine worlds' treaties, and what each of them cost."), Ragged, 20));
		S0.Options.Add(Sending(TEXT("Tell them plainly what the ship is"), TEXT("Name"), S::Operations, 60.f, D::Operations, TEXT("It goes in: a ship, her length, her crew's names, and that they are people."), Ragged, 20));
		FMissionOption Quiet = Sending(TEXT("Send nothing for an hour, and watch"), TEXT("Quiet"), S::Science, 0.f, D::Science, TEXT("The hour goes by."), TEXT(""), 0);
		Quiet.bSure = true; S0.Options.Add(Quiet);
		FMissionOption Tell = Sending(TEXT("Tell them that the shell opens, and how"), TEXT("Tell"), S::Operations, 0.f, D::Operations, TEXT("It goes in: two wheels, where they are, and that they must go round together."), TEXT(""), 0);
		Tell.bSure = true; Tell.GivesMark = TEXT("Told"); S0.Options.Add(Tell);
		FMissionOption Down = Opt(TEXT("Put an officer down among them for one minute"), S::Science, 50.f, D::Science, TEXT(""), TEXT(""), TEXT("The beam sets one stranger down at a crossroads with the right boots on; and a minute later takes the same one up again, out of a house with a garden."),
			TEXT("The beam sets one stranger down in the wrong town on the wrong day. It takes the same one up, a minute later, out of a locked room, having learned the language and not much else."), 0, 0, false, M.Marks.Contains(TEXT("Marks")) ? 0.f : 0.3f, 60);
		Down.Does = TEXT("Officer"); Down.GivesMark = TEXT("Known"); Down.bSure = M.Marks.Contains(TEXT("Marks")); S0.Options.Add(Down);
		FMissionOption Lamp = Sending(TEXT("Put the core's output into the lamp"), TEXT("Lamp"), S::Engineering, 60.f, D::Engineering, TEXT("The beam finds the lamp on its round and holds it, and everything the core has goes down it."), TEXT("The beam cannot be held on the lamp as it goes round, and is shut down before it touches the ground."), 40);
		Lamp.GivesMark = TEXT("Fed"); S0.Options.Add(Lamp);
		FMissionOption Few = Opt(TEXT("Take off whoever will come"), S::Operations, 50.f, D::Operations, TEXT(""), TEXT(""), TEXT("Six at a time, and between one six and the next a season goes by down there."), TEXT("The pads cannot be kept in step with a place that runs so fast, and the hour goes in trying."), 0, 0, false, 0.f, 0);
		Few.Hours = 1.f; Few.Does = TEXT("Few"); S0.Options.Add(Few);
		FMissionOption Break = Opt(TEXT("Break the shell from outside"), S::Tactical, 0.f, D::Security, TEXT(""), TEXT(""), TEXT("Phasers, on the ribs, at full power."), TEXT(""), 0, 0, false, 0.f, 0);
		Break.bSure = true; Break.Does = TEXT("Break"); S0.Options.Add(Break);
		FMissionOption Leave = Opt(TEXT("Leave them to it"), S::Command, 0.f, D::Command, TEXT(""), TEXT(""), TEXT("She comes about."), TEXT(""), 0, 0, false, 0.f, 0);
		Leave.bSure = true; Leave.Does = TEXT("Leave"); S0.Options.Add(Leave);
		M.Stages = { S0 };
		M.Stages[0].Text = GlassText(M);
		break;
	}
	case EMissionKind::LostBoat:
	{
		// One of the ship's own boats, back from an hour that is still to come (LostBoat.h, BoatAfter): five standing orders,
		// given or taken back for nothing, and hours of work in which to find out which of them lose her together. A page of
		// the recorder is sure, and costs the one who reads it; a question is a check, and finds what turns on one order.
		// Four ways out (EndBoat), each with its price on the board.
		TArray<int32> Heads;
		if (const UCrewRosterSubsystem* Ros = Roster()) { for (const FCrewMember& C : Ros->GetRoster()) { if ((C.bHead || C.bSecond) && C.IsFit() && C.IsAboard() && !C.FullName().EndsWith(TEXT(" the elder"))) { Heads.Add(C.Id); } } }
		if (Heads.Num() == 0) { M.Id = -1; return M; }   // (nobody for it to bring back)
		M.Title = TEXT("One of our own boats"); M.Standing = 0;
		M.Secret = R.RandRange(0, (1 << 20) - 1);
		if (const int32 Asked = SlonkBoat::DevHour(); Asked >= 0) { M.Secret = Asked; }
		FBoatState B; B.Officer = Heads[R.RandRange(0, Heads.Num() - 1)]; B.Years = R.RandRange(20, 35); B.Aboard = R.RandRange(17, 48);
		const FCrewMember* Who = Roster()->Find(B.Officer);
		M.Site = Who->Styled(); M.Astern = CivilianName(R);
		M.Brief = FString::Printf(TEXT("A boat has come in over the bow, burned black down one side and answering nothing. By the number on it, it is ours, and in the bay at this moment. There is one aboard it: %s, who is also on duty, and is %d years the younger there. The old one says that the ship was lost today, and is very glad to see everybody."), *M.Site, B.Years);
		const FBoatHour H = SlonkBoat::Hour(M.Secret);
		B.Known = 1 << FMath::Max(SlonkBoat::FirstLoss(H, 0), 0);   // (the page that was lived)
		auto OneMore = [&]() { for (int32 i = 0; i < H.Losses.Num(); ++i) { if (((B.Known >> i) & 1) == 0) { B.Known |= 1 << i; return; } } };
		if (Remembers(TEXT("Lock.Answered"))) { M.Marks.Add(TEXT("Road")); OneMore(); }
		if (IsElderAboard()) { M.Marks.Add(TEXT("Elder")); OneMore(); }
		if (Remembers(TEXT("Lock.Broken"))) { M.Marks.Add(TEXT("Wary")); }
		SlonkBoat::Keep(B, M.Gauges);
		M.PassHours = SlonkBoat::HoursBefore - (M.Marks.Contains(TEXT("Wary")) ? 1.0 : 0.0);
		M.HoursLeft = M.PassHours;
		FMissionStage S0 = Stage(TEXT("Before the hour"), FString(), false);
		auto Order = [&S0](const TCHAR* Text, FName Does, const TCHAR* Went) { FMissionOption O = Opt(Text, S::Command, 0.f, D::Command, TEXT(""), TEXT(""), Went, TEXT(""), 0, 0, false, 0.f, 0); O.bSure = true; O.Does = Does; S0.Options.Add(O); };
		for (int32 k = 0; k < SlonkBoat::OrderCount; ++k) { Order(BoatOrderText(k, false), BoatOrderName(k), TEXT("So ordered.")); }
		FMissionOption Page = Opt(TEXT("Have the page read for the orders as they stand"), S::Science, 0.f, D::Science, TEXT(""), TEXT(""), TEXT("The recorder is asked, and the old one reads."), TEXT(""), 0, 0, false, 0.f, 30);
		Page.bSure = true; Page.Hours = 1.f; Page.Does = TEXT("Page"); Page.NotIfMark = TEXT("Worn"); S0.Options.Add(Page);
		// (Hard: a fresh crew carries it nine times in ten, a worn one less. At sixty no fresh crew ever failed.)
		auto Ask = [&S0](const TCHAR* Text, const FBoatAsk& A, S Skill, D Party, const TCHAR* Went, const TCHAR* FailureText) { FMissionOption O = Opt(Text, Skill, 85.f, Party, TEXT(""), TEXT(""), Went, FailureText, 0, 0, false, 0.f, 40); O.Hours = 1.f; O.Does = A.Does; O.NotIfMark = A.All; S0.Options.Add(O); };
		Ask(TEXT("Sound the seam: what turns on where she stands"), BoatAsks[0], S::Science, D::Science, TEXT("It gives back what is dropped into it, a little before it is dropped."), TEXT("What comes back from it is this hour's soundings, in the wrong order."));
		Ask(TEXT("Take the old boat's drive down: what turns on the core"), BoatAsks[1], S::Engineering, D::Engineering, TEXT("The cell remembers what it was near."), TEXT("The cell is fused through, and says only that it was hot."));
		Ask(*FString::Printf(TEXT("Let %s sit down with the old one: what turns on the boat"), *M.Site), BoatAsks[2], S::Medicine, D::Medical, TEXT("They sit an hour with somebody from sickbay by. It is like watching a game of chess with a mirror."), TEXT("They sit an hour, with somebody from sickbay by, and neither can be got to begin."));
		Order(TEXT("Stand to, and meet it by these orders"), TEXT("Hour"), TEXT("All hands."));
		Order(TEXT("Take her clear of it, and leave a buoy with these orders"), TEXT("Leave"), TEXT("She comes about."));
		M.Stages = { S0 };
		RefreshBoat(M);
		break;
	}
	case EMissionKind::Assize:
	{
		// The old road's court (Assize.h, AssizeAfter): six deeds out of the ship's own record, four sittings, three seats that
		// each hear one measure of five. A deed that is put tells something of what the seats hear, and is spent; and the one
		// she rests on is the judgment. Five other ways for it to end, each with its price on the board (EndAssize).
		FAssizeState A; A.Deeds = SlonkAssize::Call(Missions);
		if (A.Deeds.Num() == 0) { M.Id = -1; return M; }   // (nothing on her record that wants answering for)
		M.Title = TEXT("The assize"); M.Standing = 0;
		M.Secret = R.RandRange(0, (1 << 20) - 1);
		if (const int32 Asked = SlonkAssize::DevBench(); Asked >= 0) { M.Secret = Asked; }
		M.Brief = TEXT("All stop, and not by any order of ours. There are three stones off the bow that were not there, with a lamp at the head of each, and Communications has the ship's own log coming back to us from them, read aloud, by nobody.");
		if (Remembers(TEXT("Court.Condemned"))) { M.Marks.Add(TEXT("Known")); }
		SlonkAssize::Keep(A, M.Gauges);
		M.PassHours = SlonkAssize::Sittings - (M.Marks.Contains(TEXT("Known")) ? 1.0 : 0.0);
		M.HoursLeft = M.PassHours;
		FMissionStage S0 = Stage(TEXT("Before the bench"), FString(), false);
		auto Order = [&S0](const FString& Text, FName Does, float Takes, const TCHAR* Went) -> FMissionOption& { FMissionOption O = Opt(*Text, S::Command, 0.f, D::Command, TEXT(""), TEXT(""), Went, TEXT(""), 0, 0, false, 0.f, 0); O.bSure = true; O.Does = Does; O.Hours = Takes; return S0.Options[S0.Options.Add(O)]; };
		for (int32 k = 0; k < A.Deeds.Num(); ++k)
		{
			Order(TEXT("Put before it: ") + AssizeDeedText(M, k), AssizeDeedName(k), 1.f, TEXT("It is read out, to the last line of the log, and there is a silence.")).NotIfMark = FName(*FString::Printf(TEXT("Heard%d"), k));
		}
		Order(TEXT("Rest the case on the next that is put"), TEXT("Rests"), 0.f, TEXT("So ordered."));
		FMissionOption Stone = Opt(TEXT("Have Science read what is cut in the stones"), S::Science, 90.f, D::Science, TEXT(""), TEXT(""), TEXT("It is the same hand as the locks, and worn, and one line of it can be made out."), TEXT("It is the same hand as the locks, and worn past reading."), 0, 0, false, 0.f, 60);
		Stone.Hours = 1.f; Stone.Does = TEXT("Stone"); Stone.NotIfMark = TEXT("Stone"); S0.Options.Add(Stone);
		Order(TEXT("Ask it to hear its own: the shutting of the road"), TEXT("Turn"), 0.f, TEXT("It is put to them in the form they use themselves."));
		Order(TEXT("Offer it a judge out of the crew"), TEXT("Judge"), 0.f, TEXT("It is a long time answering."));
		Order(TEXT("Take its sentence unheard"), TEXT("Unheard"), 0.f, TEXT("The captain has nothing to say to it."));
		M.Stages = { S0 };
		RefreshAssize(M);
		break;
	}
	case EMissionKind::StarStorm:
	{
		// A storm off a star, on its way to a world with people on it (StarStorm.h, StormAfter): one stage, and the hours till it
		// gets there, which are the calendar's. Which part of it bites is worked out from two readings; what it would do goes by
		// who they are; and there are five things to be done about it, or nothing (StormOver), each with its price on the board.
		const APlanetBody* World = StormWorld(GetWorld(), M.TargetName);
		const bool bTold = StormToTell.Strength > 0.f;
		// (A star that never flares throws nothing off, and a world with no field of its own has no lines for it to run against.)
		if (World && !bTold && World->GetAurora().Star.FlaresPerDay < 0.01f) { M.Id = -1; return M; }
		if (World && !World->GetAurora().Field.HasField()) { M.Id = -1; return M; }
		static const FCivilization Ours = SlonkCivs::Colonists();
		const FCivilization& Who = World && World->HasNatives() ? World->GetPeople() : Ours;
		FStormCase C; C.Folk = SlonkStarStorm::FolkOf(Who);
		// Which way its field is wound falls with the storm; which way the world's own runs is the world's, and does not change.
		const uint32 Way = (World ? World->GetAurora().Seed : GetTypeHash(M.TargetName)) * 2654435761u;
		C.Secret = R.RandRange(0, 3) | ((Way >> 31) << 2);
		C.Strength = bTold ? StormToTell.Strength : R.FRandRange(0.6f, 1.f);
		// (By the whole hours the stardate counts, so that the calendar's hour of it is the star's own.)
		M.PassHours = bTold ? FMath::Max(StormToTell.ArrivesS / 3600.0 - Hours(), 1.0) : R.FRandRange(9.f, 14.f);
		float Speed = bTold ? StormToTell.SpeedKmS : 900.f + 1300.f * C.Strength;
		if (World && !bTold)
		{
			// (None is told of where it could not be told of in time.)
			Speed = SlonkStarStorm::SpeedFor((double)World->GetAurora().OrbitAu * AStarSystem::AuCm / 1.0e5, C.Strength, M.PassHours);
			if (Speed <= 0.f) { M.Id = -1; return M; }
		}
		// (So many hours from now, and not from the whole hour before it.)
		if (!bTold && Roster()) { M.PassHours += Roster()->GetExactHours() - Roster()->GetHours(); }
		C.SpeedKmS = FMath::Max(FMath::FloorToInt(Speed / 10.f) * 10, 10);
		C.LastsHours = FMath::Clamp(bTold ? FMath::RoundToInt(StormToTell.LastsS / 3600.0) : 24, 6, 96);
		// (A people that has not left its world may have met us all the same: spoken to since they were ready for it, or told of
		// a storm before this one. They are under the name they were met by.)
		const UExplorationSubsystem* X = Exploration();
		const FString AsFound = FString::Printf(TEXT("%s people"), *M.TargetName);
		const bool bAsFound = X && X->ContactWith(AsFound);
		C.bKnown = bAsFound || (X && !Who.Species.IsEmpty() && X->ContactWith(Who.Species));
		if (const int32 Asked = SlonkStarStorm::DevCase(); Asked >= 0) { C.Folk = (EStormFolk)(Asked / 8); C.Secret = Asked % 8; }
		SlonkStarStorm::Keep(C, M.Gauges);
		C = SlonkStarStorm::Taken(M.Gauges);   // (as it is kept, so that what is said of it here is what is said of it on the board)
		M.Secret = C.Secret;
		const bool bApart = SlonkStarStorm::IsApart(C);
		M.Site = !Who.Species.IsEmpty() && !bAsFound ? Who.Species : AsFound;   // (their name for themselves: known to the board once they have been heard or spoken to)
		if (C.Folk == EStormFolk::Fleet && !Who.Species.IsEmpty()) { M.Group = FName(*Who.Species); }
		if (C.Folk == EStormFolk::Settlers) { M.Group = TEXT("Federation"); }
		if (bTold) { M.Marks.Add(TEXT("StarsOwn")); }
		if (C.bKnown && SlonkStarStorm::IsApart(C.Folk)) { M.Group = FName(*M.Site); }
		// (Those who have met us, and think ill of us for it, are no surer to believe it than strangers.)
		const FContactRecord* Met = X && !M.Group.IsNone() && C.Folk != EStormFolk::Settlers ? X->ContactWith(M.Group.ToString()) : nullptr;
		const bool bCold = Met && Met->Relation < 0;
		if (bCold) { M.Marks.Add(TEXT("Cold")); }
		M.Title = TEXT("A storm on its way"); M.Standing = 0;
		M.HoursLeft = M.PassHours;
		M.Brief = FString::Printf(TEXT("The star has thrown off a storm, %s, and %s is in the way of it. It gets there at stardate %.1f. %s"), SlonkStarStorm::StrengthName(C.Strength), *M.TargetName, Stardate() + M.PassHours / 24.0,
			bApart ? TEXT("There are people there who have never left their world, and have no notion that it is coming.") : SlonkStarStorm::IsApart(C.Folk) ? TEXT("There are people there who have never left their world. They know of us, and they do not know of this.") : C.Folk == EStormFolk::Fleet ? TEXT("There are people there, and ships of theirs in orbit.") : TEXT("There is a colony of ours there."));
		FMissionStage S0 = Stage(TEXT("Before it comes"), FString(), true);
		auto Act = [&S0](const FString& Text, const TCHAR* Does, S Skill, float Difficulty, D Party, float Hours, const FString& Went, const TCHAR* FailureText, int32 Science) -> FMissionOption&
		{
			FMissionOption O = Opt(*Text, Skill, Difficulty, Party, TEXT(""), TEXT(""), *Went, FailureText, 0, 0, false, 0.f, Science);
			O.Hours = Hours; O.Does = Does; O.bSure = Difficulty <= 0.f; return S0.Options.Add_GetRef(O);
		};
		// (Fresh crews carry the readings nine times in ten and more, the deflector and the switches four in five, and are believed
		// three times in four: there is nobody aboard as good at talking as the engineers are at engines.)
		Act(TEXT("Put a probe through it, and read its field"), TEXT("Read"), S::Science, 87.f, D::Science, 3.f, SlonkStarStorm::ReadText(C), TEXT("The probe goes in at the front and does not come out. What it sent back is a roar."), 60).GivesMark = TEXT("Read");
		Act(TEXT("Map the world's own field"), TEXT("Map"), S::Science, 85.f, D::Science, 2.f, SlonkStarStorm::MapText(C.Secret), TEXT("The readings from the two poles disagree by half a world. It will have to be done again."), 40).GivesMark = TEXT("Mapped");
		Act(TEXT("Listen to how they live"), TEXT("Listen"), S::Operations, 0.f, D::Operations, 2.f, SlonkStarStorm::LivesText(C.Folk), TEXT(""), 30).GivesMark = TEXT("Heard");
		for (int32 k = 0; k < SlonkStarStorm::Parts; ++k)
		{
			Act(FString::Printf(TEXT("Turn its %s about with the deflector"), SlonkStarStorm::PartName(k)), *FString::Printf(TEXT("Turn%d"), k), S::Engineering, 84.f, D::Engineering, Remembers(TEXT("Storm.Turned")) ? 4.f : 5.f,
				FString::Printf(TEXT("The dish runs up until the deck plates sing. A long way off toward the star the %s of it rolls over, slowly, like something asleep."), SlonkStarStorm::PartName(k)), TEXT("The beam will not hold it. It slides off, and the hours are gone."), 40).NotIfMark = TEXT("Turned");
		}
		// (There is nothing to put out where there is nothing lit; and those who know a ship when they see one can be asked to do it.)
		if (C.Folk == EStormFolk::Wires || C.Folk == EStormFolk::Grid)
		{
			FMissionOption& Out = Act(TEXT("Put their lights out from orbit, before it comes"), TEXT("Dark"), S::Operations, 84.f, D::Operations, 4.f, TEXT("One breaker, and then the one that would have caught it, and then the one after that. When it comes there will be nothing in the wires for it to take hold of, and it will look like bad luck."),
				bApart ? TEXT("Half of it goes and half of it holds; and somebody in a power house looks up, and there is a light in the sky that is not on any of their charts.") : TEXT("Half of it goes and half of it holds; and somebody in a power house looks up, and knows very well whose light that is."), 0);
			Out.NeedsMark = TEXT("Heard"); Out.NotIfMark = TEXT("DarkTried");
		}
		Act(bApart ? TEXT("Tell them") : TEXT("Tell them it is coming"), TEXT("Warn"), S::Diplomacy, bApart || bCold ? 54.f : 0.f, D::Command, 1.f, bApart ? TEXT("In their own words, on every set they have, a voice says what is coming, and at what hour, and what to do. It is asked who it is. It says.") : TEXT("They have it. They ask how long, and then they stop talking and start work."),
			bApart ? TEXT("A voice speaks to them out of the sky, and they do what most people would: they look for the wire. By the time they have done looking it will be over.") : TEXT("They hear the ship out, and ask what she wants for it. By the time they have done asking it will be over."), 0).NotIfMark = TEXT("WarnTried");
		Act(TEXT("Stand in its way"), TEXT("Stand"), S::Command, 0.f, D::Command, 0.f, TEXT("She goes round to the side it is coming from, and spreads her shields as wide as they will go."), TEXT(""), 0);
		Act(TEXT("Stand off, and let it come"), TEXT("Let"), S::Command, 0.f, D::Command, 0.f, TEXT("She stands off, with every sensor she has turned on it."), TEXT(""), 0);
		if (Remembers(TEXT("Storm.Turned"))) { M.Marks.Add(TEXT("Practised")); }
		M.Stages = { S0 };
		M.Stages[0].Text = StormText(M);
		break;
	}
	case EMissionKind::Inquest:
	{
		// A world whose people are gone and whose cities are glass (Inquest.h, InquestAfter): what burned them is the world's own and
		// does not change; there are more ways to look into it than there are hours before a salvager is there; what it is put down
		// to is the captain's word, and nobody can say till days later whether it was right; and then there is what to do with it.
		const APlanetBody* World = StormWorld(GetWorld(), M.TargetName);
		FInquestCase C;
		if (World && World->IsGlassed()) { C.Years = World->GetPeople().GoneYears; }
		const uint32 Own = (World ? World->GetAurora().Seed : GetTypeHash(M.TargetName)) * 31u + (uint32)C.Years;
		C.Cause = SlonkInquest::CauseOf(Own); C.Secret = (int32)((Own * 2654435769u) >> 30);
		if (const int32 Asked = SlonkInquest::DevCase(); Asked >= 0) { C.Cause = (EBurnedBy)(Asked / 4); C.Secret = Asked % 4; }
		SlonkInquest::Keep(C, M.Gauges);
		M.Secret = C.Secret;
		M.Astern = UniqueName(R, [&R]() { return FString(Pick(R, SlonkEveryday::Orions())); });
		M.Title = TEXT("Who burned them"); M.Standing = 0;
		M.Brief = FString::Printf(TEXT("There were cities on %s, and every one of them was burned to glass some %d years ago. Nobody has ever said by whom. There is a salvager's buoy in orbit of it."), *M.TargetName, C.Years);
		FMissionStage S0 = Stage(TEXT("Under the glass"), FString(), true), S1 = Stage(TEXT("What is owed them"), FString(), true);
		auto Act = [](FMissionStage& To, const FString& Text, const FString& Does, S Skill, float Difficulty, D Party, float Hours, const FString& Went, const TCHAR* FailureText, int32 Science, int32 Next) -> FMissionOption&
		{
			FMissionOption O = Opt(*Text, Skill, Difficulty, Party, TEXT(""), TEXT(""), *Went, FailureText, Next, Next, false, 0.f, Science);
			O.Hours = Hours; O.Does = FName(*Does); O.bSure = Difficulty <= 0.f; return To.Options.Add_GetRef(O);
		};
		// Any two of the first three leave one thing it could be; and there are not the hours for all of it, with anything gone wrong.
		const float Look = Remembers(TEXT("Burned.Read")) ? 2.f : 3.f;
		using F = FInquestCase;
		Act(S0, TEXT("Date the glass, city by city"), TEXT("When"), S::Science, 86.f, D::Science, Look, SlonkInquest::FindingText(C, F::When), TEXT("The dates will not agree with each other by a century. It will have to be done again."), 80, 0).GivesMark = TEXT("When");
		Act(S0, TEXT("Cut down through the middle of one"), TEXT("How"), S::Engineering, 83.f, D::Engineering, Look, SlonkInquest::FindingText(C, F::How), TEXT("The drill goes in, and what comes up is powder. It will have to be done again."), 80, 0).GivesMark = TEXT("How");
		FMissionOption& Streets = Act(S0, TEXT("Send a party through what is left of the streets"), TEXT("Ready"), S::Security, 83.f, D::Security, Look, SlonkInquest::FindingText(C, F::Ready), TEXT("A floor lets go under them. They come back with cut hands, and nothing to say."), 60, 0);
		Streets.GivesMark = TEXT("Ready"); Streets.FailTag = TEXT("Away.Danger"); Streets.Risk = 0.25f;
		Act(S0, TEXT("Find the last thing they wrote, and read it"), TEXT("Record"), S::Operations, 83.f, D::Operations, 1.f, SlonkInquest::FindingText(C, F::Record), TEXT("There is writing, and there is a great deal of it, and an hour is not enough to make out a word."), 40, 0).GivesMark = TEXT("Record");
		Act(S0, TEXT("Look for whatever ought to be there and is not"), TEXT("Metal"), S::Science, 84.f, D::Science, Remembers(TEXT("Burned.Taken")) ? 1.f : 2.f, SlonkInquest::FindingText(C, F::Metal), TEXT("The list of what ought to be there is not finished when the time is up."), 60, 0).GivesMark = TEXT("Metal");
		static const TCHAR* Puts[] = { TEXT("Put it down to a war among themselves"), TEXT("Put it down to somebody from outside"), TEXT("Put it down to their own hands, to stop something there"), TEXT("Put it down to a thing of their own that failed"), TEXT("Put it down to the Borg") };
		for (int32 k = 0; k < (int32)EBurnedBy::Count; ++k)
		{
			FMissionOption& Say = Act(S0, Puts[k], FString::Printf(TEXT("Say%d"), k), S::Command, 0.f, D::Command, 0.f, FString::Printf(TEXT("It goes into the log as %s."), SlonkInquest::SaidText(k)), TEXT(""), 0, 1);
			// (Nobody aboard would say it on less.)
			if (k == (int32)EBurnedBy::Taken) { Say.NeedsMark = TEXT("NoMetal"); }
		}
		Act(S0, TEXT("Say that it cannot be told"), TEXT("SayNone"), S::Command, 0.f, D::Command, 0.f, TEXT("It goes into the log that we looked, and cannot say."), TEXT(""), 0, 1);
		// What is done with the place: simple while there is nobody else there, and not when there is.
		Act(S1, TEXT("Report it, and set a buoy over it"), TEXT("Seal"), S::Operations, 0.f, D::Operations, 0.f, TEXT("The buoy says whose graves these are and that nobody is to touch them, in every language the ship has. Starfleet's people will be three days."), TEXT(""), 0, 1).NotIfMark = TEXT("Here");
		Act(S1, TEXT("See the salvager off, report it, and set a buoy"), TEXT("SealHer"), S::Security, 83.f, D::Security, 0.f, TEXT("She looks at the phasers, and then at her papers, and goes. The buoy says whose graves these are. Starfleet's people will be three days."), TEXT("She says that her papers are as good as ours, and goes down. There is no firing on her for it."), 0, 1).NeedsMark = TEXT("Here");
		Act(S1, TEXT("Leave it out of the log, and keep everybody off it"), TEXT("Quiet"), S::Command, 0.f, D::Command, 0.f, TEXT("The salvager's buoy is taken in, and the log has a day in it with nothing much done. Somebody has put flowers on the glass."), TEXT(""), 0, 1).NotIfMark = TEXT("Here");
		Act(S1, TEXT("See the salvager off, and leave it out of the log"), TEXT("QuietHer"), S::Security, 83.f, D::Security, 0.f, TEXT("She looks at the phasers, and then at her papers, and goes; and the log has a day in it with nothing much done. Somebody has put flowers on the glass."), TEXT("She says that her papers are as good as ours, and goes down. There is no firing on her for it."), 0, 1).NeedsMark = TEXT("Here");
		Act(S1, TEXT("Bring up the best of what they left"), TEXT("Rob"), S::Engineering, 0.f, D::Engineering, 2.f, TEXT("The hold is full by the end of it, and there are things in it that nobody will understand for years."), TEXT(""), 250, 1);
		Act(S1, TEXT("Leave it to the salvager"), TEXT("Let"), S::Command, 0.f, D::Command, 0.f, TEXT("She had expected an argument."), TEXT(""), 0, 1);
		M.Stages = { S0, S1 };
		RefreshInquest(M);
		break;
	}
	case EMissionKind::Sentry:
	{
		// Something that was left running over a burned world, and people under it (Sentry.h, SentryAfter): five things it could go by,
		// three that it does; what it was put there for is what burned them; and it can be learned, or paid for, or argued with.
		const APlanetBody* World = StormWorld(GetWorld(), M.TargetName);
		const FMission* Was = InquestAt(M.TargetName);
		const uint32 Seed = World ? World->GetAurora().Seed : GetTypeHash(M.TargetName);
		FInquestCase C; if (Was) { C = SlonkInquest::Taken(Was->Gauges); } else { C.Cause = SlonkInquest::CauseOf(Seed * 31u + (uint32)(World && World->IsGlassed() ? World->GetPeople().GoneYears : C.Years)); C.Fate = EAshesFate::Sealed; }
		FSentryState Now;
		uint32 Own = (Seed * 37u + 11u) * 2654435761u; Own ^= Own >> 15;
		Now.Secret = (int32)(Own % (uint32)SlonkSentry::Secrets); Now.Work = SlonkSentry::WorkOf(C.Cause);
		if (const int32 Asked = SlonkSentry::DevCase(); Asked >= 0) { Now.Work = (ESentryWork)(Asked / 100); Now.Secret = Now.Secret / SlonkSentry::Rules * SlonkSentry::Rules + Asked % 100; }
		Now.bDiggers = C.Fate != EAshesFate::Sealed;
		// (What was brought up from under a war is a weapon, and one of the same make.)
		Now.bHint = C.Fate == EAshesFate::Robbed && C.Cause == EBurnedBy::War && Now.Work == ESentryWork::Gun;
		Now.Seen.Add(SlonkSentry::First(Now)); Now.Shown = Now.Seen[0].Shown;   // (what they showed it last)
		SlonkSentry::Keep(Now, M.Gauges);
		M.Secret = Now.Secret;
		M.Title = TEXT("What still runs"); M.Standing = 0;
		M.Brief = Now.bDiggers ? FString::Printf(TEXT("There is a call from %s, where there ought to be nobody: twelve people, with cutting gear and no papers. There is something in the sky over them that they had taken for a wreck, and it has fired on their boat. They can keep warm for some days."), *M.TargetName)
			: FString::Printf(TEXT("The people Starfleet sent to %s are calling. There is something in the sky over them that they had taken for a wreck, and it has fired on their boat. There are twelve of them. They can keep warm for some days."), *M.TargetName);
		M.Marks.Add(TEXT("Under")); M.Marks.Add(TEXT("Quiet"));
		FMissionStage S0 = Stage(TEXT("Under its eye"), FString(), true);
		auto Act = [&S0](const TCHAR* Text, FName Does, S Skill, float Difficulty, D Party, float Hours, const TCHAR* Went, const TCHAR* FailureText, int32 Science) -> FMissionOption&
		{
			FMissionOption O = Opt(Text, Skill, Difficulty, Party, TEXT(""), TEXT(""), Went, FailureText, 0, 0, false, 0.f, Science);
			O.Hours = Hours; O.Does = Does; O.bSure = Difficulty <= 0.f; return S0.Options.Add_GetRef(O);
		};
		for (int32 k = 0; k < SlonkSentry::SignCount; ++k) { Act(TEXT(""), SlonkSentry::OrderName((ESentrySign)k), S::Command, 0.f, D::Command, 0.f, TEXT("So ordered."), TEXT(""), 0).NeedsMark = TEXT("Quiet"); }
		const float Blow = SlonkSentry::BlowOf(ESentryLook::Looked);
		FMissionOption& Probe = Act(TEXT("Send a probe down past it and up again, showing that"), TEXT("Probe"), S::Operations, 0.f, D::Operations, 1.f, TEXT("The probe goes down past it, near enough to be seen."), TEXT(""), 20);
		Probe.NeedsMark = TEXT("Quiet"); Probe.NotIfMark = TEXT("NoProbes");
		// (Hard, as an inquest's are: a fresh crew carries each about nine times in ten.)
		Act(TEXT("Go over it with everything the ship can see by"), TEXT("Sound"), S::Science, 86.f, D::Science, Remembers(TEXT("Runs.Known")) ? 1.f : 2.f, TEXT("It is old, and it was made with care, and it is all there."), TEXT("It is black to everything. What comes back is the shape of it, and nothing of what is inside."), 80).NotIfMark = TEXT("Known");
		FMissionOption& Hear = Act(TEXT("Have the people down there tell it all again"), TEXT("Hear"), S::Operations, 83.f, D::Operations, 1.f, TEXT("It comes out the second time that there was something before the boat."), TEXT("They tell it all again, all of them at once, and it is the same as it was."), 20);
		Hear.GivesMark = TEXT("Heard"); Hear.NeedsMark = TEXT("Under");
		Act(TEXT("Have it all set out, and what follows from it"), TEXT("SetOut"), S::Science, 0.f, D::Science, 1.f, TEXT("It goes up on the board in the briefing room, in three colours."), TEXT(""), 0).GivesMark = TEXT("SetOut");
		FMissionOption& Bay = Act(TEXT("Make the bay ready to keep them apart when they come"), TEXT("Bay"), S::Medicine, 0.f, D::Medical, 1.f, TEXT("The bay is sealed off, with twelve beds in it."), TEXT(""), 0);
		Bay.NeedsMark = TEXT("Under"); Bay.GivesMark = TEXT("Apart");
		FMissionOption& Lift = Act(TEXT("Have them come up now, showing that"), TEXT("Lift"), S::Command, 0.f, D::Command, 0.f, TEXT("They are told what to show it, and to come."), TEXT(""), 0);
		Lift.NeedsMark = TEXT("Under"); Lift.NotIfMark = TEXT("Low");
		FMissionOption& Fetch = Act(TEXT("Go down for them in the ship, showing that"), TEXT("Fetch"), S::Helm, 0.f, D::Helm, 1.f, TEXT("She goes down past it, and stands over the camp while they are brought aboard, and comes up again."), TEXT(""), 0);
		Fetch.NeedsMark = TEXT("Under"); Fetch.WrongBlow = Blow;
		FMissionOption& Meet = Act(TEXT("Take the ship up to it, showing that"), TEXT("Meet"), S::Helm, 0.f, D::Helm, 1.f, TEXT("She goes up to it dead slow, until it fills the forward screen."), TEXT(""), 0);
		Meet.NeedsMark = TEXT("Quiet"); Meet.NotIfMark = TEXT("Asked"); Meet.WrongBlow = Blow;
		for (const bool bDone : { false, true })
		{
			FMissionOption& Tell = Act(bDone ? TEXT("Tell it that it has done what it was for") : TEXT("Tell it that there is nobody left"), bDone ? TEXT("TellDone") : TEXT("TellNone"), S::Command, 0.f, D::Command, 0.f, TEXT("It is told, in what is left of the words they used."), TEXT(""), 0);
			Tell.NeedsMark = TEXT("Asked"); Tell.NeedsMark2 = TEXT("Quiet");
		}
		Act(TEXT("Open fire on it"), TEXT("Fire"), S::Tactical, 84.f, D::Tactical, 0.f, TEXT("It gets one shot off."), TEXT("It takes the phasers full on the ring, and it is still there."), 0).WrongBlow = Blow;
		Act(TEXT("Leave it there, and set a buoy by it"), TEXT("Mark"), S::Operations, 0.f, D::Operations, 0.f, TEXT("The buoy is set, a good way off."), TEXT(""), 0).NeedsMark = TEXT("Up");
		M.Stages = { S0 };
		RefreshSentry(M);
		break;
	}
	case EMissionKind::Ark:
	{
		// A book, and in it a star by another people's names (Ark.h, ArkAfter): which one is for the captain to say, by going there; how
		// they are come to when they are found is settled by what burned their home; and then there is what they are told, and where they go.
		const APlanetBody* World = StormWorld(GetWorld(), M.Site);
		const FMission* Was = InquestAt(M.Site);
		FArkCase C;
		if (Was) { const FInquestCase Q = SlonkInquest::Taken(Was->Gauges); C.Cause = Q.Cause; C.Said = Q.Said; C.Place = Q.Fate; M.Secret = Q.Years; }
		else
		{
			// (Asked of the board: nobody has looked into it, and the place is as good as kept.)
			M.Secret = World && World->IsGlassed() ? World->GetPeople().GoneYears : FInquestCase().Years;
			C.Cause = SlonkInquest::CauseOf((World ? World->GetAurora().Seed : GetTypeHash(M.Site)) * 31u + (uint32)M.Secret); C.Place = EAshesFate::Sealed;
		}
		if (const int32 Asked = SlonkArk::DevCause(); Asked >= 0) { C.Cause = (EBurnedBy)Asked; }
		if (!SlonkArk::Leaves(C.Cause)) { C.Cause = EBurnedBy::War; }
		C.bSure = Was && C.Place == EAshesFate::Sealed;
		{ const FArkCase To = ArkStarFor(M.Site); C.Star = To.Star; C.Spare = To.Spare; C.Shift = To.Shift; }
		const TArray<FArkStar> Sky = ArkSky(M);
		if (SlonkArk::DevCause() >= 0) { UE_LOG(LogTemp, Log, TEXT("Ark: dev: she is at %s"), Sky.IsValidIndex(C.Star) ? *Sky[C.Star].Name : TEXT("no star")); }
		// (She who had a claim on the place has read it, and is as long on the way as anybody would be, when she has made up her mind.)
		C.Rival = FMath::CeilToInt32((Sky.IsValidIndex(C.Star) ? UWarpDriveComponent::HoursFor(Sky[C.Star].Ly * AStarSystem::LightYearCm, 7.0) / 24.0 : 10.0) + (C.Place == EAshesFate::Sealed ? 14.0 : 6.0));
		if (C.Place == EAshesFate::Robbed) { C.Lines |= 1 << (int32)EArkLine::Suns; }
		if (C.Place == EAshesFate::Let || C.Place == EAshesFate::Stripped) { M.Marks.Add(TEXT("Pages")); }
		SlonkArk::Keep(C, M.Gauges);
		// (Hers is the claim, and she has read it; but where the place was hers to empty, word has come of what she took from it, and only
		// what strangers had done was safe to take. Then it is somebody she had sold the book to.)
		const bool bLost = Was && (C.Place == EAshesFate::Let || C.Place == EAshesFate::Stripped) && SlonkInquest::Taken(Was->Gauges).Cause != EBurnedBy::Strangers;
		M.Astern = Was && !bLost && !Was->Astern.IsEmpty() ? Was->Astern : UniqueName(R, [&R]() { return FString(Pick(R, SlonkEveryday::Orions())); });
		M.Title = TEXT("Where they went"); M.Standing = 0;
		M.Brief = C.Place == EAshesFate::Robbed ? FString::Printf(TEXT("Among what we brought up from under %s there is a book, and somebody has made out what it is. It is about a ship, and four thousand people who were not there when it burned."), *M.Site)
			: C.Place == EAshesFate::Sealed ? FString::Printf(TEXT("Starfleet's people at %s have found a book under the glass, and have sent us what they can read of it. It is about a ship, and four thousand people who were not there when it burned."), *M.Site)
			: FString::Printf(TEXT("There is a book for sale that came from under %s. The first pages are shown to anybody who asks. It is about a ship, and four thousand people who were not there when it burned."), *M.Site);
		FMissionStage S0 = Stage(TEXT("The book"), FString(), true), S1 = Stage(TEXT("Alongside her"), FString(), true), S2 = Stage(TEXT("What is owed them"), FString(), true);
		auto Act = [](FMissionStage& To, const FString& Text, const TCHAR* Does, S Skill, float Difficulty, D Party, float Hours, const TCHAR* Went, const TCHAR* FailureText, int32 Science, int32 Next) -> FMissionOption&
		{
			FMissionOption O = Opt(*Text, Skill, Difficulty, Party, TEXT(""), TEXT(""), Went, FailureText, Next, Next, false, 0.f, Science);
			O.Hours = Hours; O.Does = Does; O.bSure = Difficulty <= 0.f; return To.Options.Add_GetRef(O);
		};
		// (A fresh crew carries each of the two that can be missed about nine times in ten.)
		Act(S0, TEXT("Read more of the book"), TEXT("Read"), S::Operations, 85.f, D::Operations, 2.f, TEXT("Another page of it comes clear."), TEXT("It is two hours before anybody is sure of it: the page is a list of what they took with them to eat."), 30, 0).NotIfMark = TEXT("AllRead");
		Act(S0, TEXT("Lay their sky over our chart"), TEXT("Sky"), S::Science, 0.f, D::Science, 1.f, TEXT("The lamps in the briefing room are put out, and there it is: their night, with our names on it."), TEXT(""), 40, 0).GivesMark = TEXT("Sky");
		FMissionOption& Buy = Act(S0, FString::Printf(TEXT("Buy the rest of it from the %s"), *M.Astern), TEXT("Buy"), S::Diplomacy, 0.f, D::Command, 1.f, TEXT("She says that it is a pleasure, and counts it twice."), TEXT(""), 0, 0);
		Buy.NeedsMark = TEXT("Pages"); Buy.NotIfMark = TEXT("AllRead");
		FMissionOption& Work = Act(S0, TEXT("Have it worked out which of them it could be"), TEXT("Work"), S::Science, 0.f, D::Science, 24.f, TEXT("It takes them a day, and all of the briefing room."), TEXT(""), 0, 0);
		Work.NeedsMark = TEXT("Sky"); Work.GivesMark = TEXT("Worked");
		Act(S1, TEXT("Hail her"), TEXT("Hail"), S::Diplomacy, 0.f, D::Command, 0.f, TEXT("She is called on every band that they are known to have had."), TEXT(""), 0, 1).GivesMark = TEXT("Hailed");
		Act(S1, TEXT("Go over her from outside"), TEXT("Look"), S::Science, 0.f, D::Science, 1.f, TEXT("She is gone over from end to end, at a walk, with everything the ship can see by."), TEXT(""), 60, 1).GivesMark = TEXT("Looked");
		Act(S1, TEXT("Dock with her, and go in at the door"), TEXT("Door"), S::Command, 0.f, D::Command, 1.f, TEXT("There is a door, with a bell by it. They ring it."), TEXT(""), 0, 2);
		Act(S1, TEXT("Send two boats, and go in at both ends in the same minute"), TEXT("Ends"), S::Command, 0.f, D::Command, 1.f, TEXT("Two boats go across, and there is a knock at each end of her in the same minute."), TEXT(""), 0, 2);
		Act(S1, TEXT("Put our lamps out, lie off, and let them come to us"), TEXT("Dark"), S::Helm, 0.f, D::Helm, 3.f, TEXT("The ship puts her lamps out and lies still. It is three hours before a boat comes, with one very small light in it."), TEXT(""), 0, 2);
		Act(S1, TEXT("Go across in suits, and let nobody in or out"), TEXT("Suits"), S::Medicine, 0.f, D::Medical, 2.f, TEXT("They go across in suits, and say through the glass why nobody is to shake hands."), TEXT(""), 0, 2);
		Act(S1, TEXT("Go in by the engine, and put its fire out first"), TEXT("Engine"), S::Engineering, 0.f, D::Engineering, 2.f, TEXT("They go in by the engine, with everything the ship has for putting out a fire."), TEXT(""), 0, 2);
		struct FTold { const TCHAR* Does; const TCHAR* Text; const TCHAR* Went; const TCHAR* Needs; };
		static const FTold Told[] = {
			{ TEXT("TellLog"), TEXT("Tell them what burned it, as our log has it"), TEXT("They are told all of it, as the log has it."), TEXT("Log") },
			{ TEXT("TellTrue"), TEXT("Tell them what it was, and put our log right"), TEXT("They are told all of it, as it can be seen to have been."), TEXT("Wrong") },
			{ TEXT("TellGone"), TEXT("Tell them only that there is nobody there now"), TEXT("They are told that there is nobody there now."), nullptr },
			{ TEXT("TellNothing"), TEXT("Tell them only that home does not answer"), TEXT("They are told that home does not answer."), nullptr } };
		for (const FTold& Each : Told) { FMissionOption& Tell = Act(S2, Each.Text, Each.Does, S::Command, 0.f, D::Command, 0.f, Each.Went, TEXT(""), 0, 2); Tell.GivesMark = TEXT("Told"); if (Each.Needs) { Tell.NeedsMark = Each.Needs; } }
		Act(S2, TEXT("Have them taken home"), TEXT("Home"), S::Command, 0.f, D::Command, 0.f, TEXT("They are asked whether they would like to go home, and they take some time to understand the question."), TEXT(""), 0, 2).NeedsMark = TEXT("Told");
		FMissionOption& Settle = Act(S2, TEXT("Find them ground here, and put them down on it"), TEXT("Settle"), S::Operations, 0.f, D::Operations, 8.f, TEXT("There is a valley with a river in it. They are shown a picture of it, and ask how it is kept from falling out."), TEXT(""), 0, 2);
		Settle.NeedsMark = TEXT("Told"); Settle.NeedsMark2 = TEXT("Ground");
		FMissionOption& Mend = Act(S2, TEXT("Mend her, and let them go on"), TEXT("Mend"), S::Engineering, 84.f, D::Engineering, 4.f, TEXT("She is as good as when they built her, and that was good."), TEXT("There is a part of her that nobody aboard either ship can put a name to, and it is that part. It will have to be tried again."), 80, 2);
		Mend.NeedsMark = TEXT("Told"); Mend.NeedsMark2 = TEXT("Engine");
		Act(S2, TEXT("Leave them where they are, and set a buoy by them"), TEXT("Mark"), S::Operations, 0.f, D::Operations, 0.f, TEXT("The buoy is set. They ask what it is for."), TEXT(""), 0, 2).NeedsMark = TEXT("Told");
		M.Stages = { S0, S1, S2 };
		RefreshArk(M);
		break;
	}
	case EMissionKind::Hand:
	{
		// A drawer of calendars, and in one of them a night that nobody could have seen yet (Hand.h, HandAfter): whose it is, the captain
		// says by going there; how they are asked is settled by how they keep it; and then there is what they are told, and what is done.
		// Or it was none of them, and there is something else in the calendars.
		const FHandCase C = HandFor(M.Site, M.Places);
		const FMission* Was = InquestAt(M.Site); const FMission* Ship = ArkFrom(M.Site);
		if (Was) { M.Secret = SlonkInquest::Taken(Was->Gauges).Years; }
		else { const APlanetBody* World = StormWorld(GetWorld(), M.Site); M.Secret = World && World->IsGlassed() ? World->GetPeople().GoneYears : FInquestCase().Years; }
		SlonkHand::Keep(C, M.Gauges);
		if (SlonkHand::DevKept() >= 0) { UE_LOG(LogTemp, Log, TEXT("Hand: dev: it was %s, %d years ago"), M.Places.IsValidIndex(C.Who) ? *M.Places[C.Who] : TEXT("none of them"), C.Years); }
		// (She who had the claim on the place, and then the book. But a taken world is not safe to have emptied.)
		const bool bLost = C.Cause == EBurnedBy::Taken && (C.Place == EAshesFate::Let || C.Place == EAshesFate::Stripped);
		M.Astern = Ship && !Ship->Astern.IsEmpty() ? Ship->Astern : Was && !bLost && !Was->Astern.IsEmpty() ? Was->Astern : UniqueName(R, [&R]() { return FString(Pick(R, SlonkEveryday::Orions())); });
		if (SlonkHand::Unread(C) == 0) { M.Marks.Add(TEXT("AllRead")); }
		M.Title = TEXT("The same hand"); M.Standing = 0;
		M.Brief = FString::Printf(TEXT("The %s has a drawer of old calendars for sale, from every people round about, and nobody has ever wanted them. Somebody aboard has seen that a good many of them begin at the same time. It is when %s burned."), *M.Astern, *M.Site);
		FMissionStage S0 = Stage(TEXT("The drawer of calendars"), FString(), true), S1 = Stage(TEXT("Over their world"), FString(), true), S2 = Stage(TEXT("What is owed"), FString(), true), S3 = Stage(TEXT("What went by"), FString(), true);
		auto Act = [](FMissionStage& To, const FString& Text, const TCHAR* Does, S Skill, float Difficulty, D Party, float Hours, const TCHAR* Went, const TCHAR* FailureText, int32 Science, int32 Next) -> FMissionOption&
		{
			FMissionOption O = Opt(*Text, Skill, Difficulty, Party, TEXT(""), TEXT(""), Went, FailureText, Next, Next, false, 0.f, Science);
			O.Hours = Hours; O.Does = Does; O.bSure = Difficulty <= 0.f; return To.Options.Add_GetRef(O);
		};
		Act(S0, TEXT("Have another of the calendars read"), TEXT("Read"), S::Science, 85.f, D::Science, 2.f, TEXT("One more of them is made out."), TEXT("It is two hours before anybody is sure of it: it is not a calendar. It is what they were owed for fish."), 30, 0).NotIfMark = TEXT("AllRead");
		Act(S0, TEXT("Have all of it put in our own years"), TEXT("Years"), S::Science, 0.f, D::Science, 1.f, TEXT("It is a matter of how long it takes each of them to go round its sun, and then of a good deal of paper."), TEXT(""), 40, 0).GivesMark = TEXT("Years");
		FMissionOption& Work = Act(S0, TEXT("Have it worked out whose it was"), TEXT("Work"), S::Science, 0.f, D::Science, 24.f, TEXT("It takes them a day. They do it twice."), TEXT(""), 0, 0);
		Work.NeedsMark = TEXT("Years");
		Act(S0, TEXT("Say that it was nobody who lives here"), TEXT("Nobody"), S::Command, 0.f, D::Command, 0.f, TEXT("The captain says that it was none of them."), TEXT(""), 0, 0).NeedsMark = TEXT("Years");
		Act(S1, TEXT("Go over where they live, from up here"), TEXT("Look"), S::Science, 0.f, D::Science, 1.f, TEXT("They are gone over, one place after another, with nobody the wiser."), TEXT(""), 40, 1).GivesMark = TEXT("Looked");
		Act(S1, TEXT("Listen to them for a night"), TEXT("Listen"), S::Operations, 0.f, D::Operations, 3.f, TEXT("They are listened to, from dusk on."), TEXT(""), 40, 1).GivesMark = TEXT("Heard");
		Act(S1, TEXT("Call those who lead them, and ask"), TEXT("Ask"), S::Diplomacy, 0.f, D::Command, 1.f, TEXT("They are called, and asked what they know about that night."), TEXT(""), 0, 2);
		Act(S1, TEXT("Go down among them, dressed as they are, and ask nobody anything"), TEXT("Among"), S::Science, 0.f, D::Science, 6.f, TEXT("Four of ours go down at dusk, in what people wear there."), TEXT(""), 0, 2);
		Act(S1, TEXT("Go in by night where such a thing would be kept, and read it"), TEXT("Papers"), S::Tactical, 0.f, D::Tactical, 3.f, TEXT("Two of ours go down in the dark, with a lamp and no names on them."), TEXT(""), 0, 2);
		Act(S1, TEXT("Send a party down to be their guests, and be told about it"), TEXT("Guests"), S::Command, 0.f, D::Command, 5.f, TEXT("They go down in their best, and say that they have heard so much about it."), TEXT(""), 0, 2);
		struct FTold { const TCHAR* Does; const TCHAR* Text[4]; const TCHAR* Went; };
		static const FTold Told[] = {
			{ TEXT("All"), { TEXT("Tell all of them what the song is about"), TEXT("Tell all of them what was hidden"), TEXT("Tell them what is left there, and show them"), TEXT("Show them what it looks like now") }, TEXT("It is done in the open, with everybody listening.") },
			{ TEXT("Few"), { TEXT("Tell those who keep the song, and nobody else"), TEXT("Tell those who lead them that we know"), TEXT(""), TEXT("") }, TEXT("It is done in a small room.") },
			{ TEXT("None"), { TEXT("Tell nobody here"), TEXT("Tell nobody here"), TEXT("Say that we have heard them, and nothing else"), TEXT("Say nothing about it") }, TEXT("It is left at that.") } };
		for (const FTold& Each : Told)
		{
			FMissionOption& Tell = Act(S2, Each.Text[(int32)C.Kept], Each.Does, S::Command, 0.f, D::Command, 0.f, Each.Went, TEXT(""), 0, 2); Tell.GivesMark = TEXT("Said");
			if (FCString::Strcmp(Each.Does, TEXT("Few")) == 0) { Tell.NeedsMark = TEXT("Secret"); }
		}
		FMissionOption& Bring = Act(S2, TEXT("Tell those who got away who it was"), TEXT("Bring"), S::Diplomacy, 0.f, D::Command, 0.f, TEXT("They have asked every day for all that time what became of home."), TEXT(""), 0, 2); Bring.NeedsMark = TEXT("Said"); Bring.NeedsMark2 = TEXT("Kin");
		FMissionOption& Amends = Act(S2, FString::Printf(TEXT("Ask these people to look after what is left of %s"), *M.Site), TEXT("Amends"), S::Diplomacy, 0.f, D::Command, 0.f, TEXT("They are told that nobody could make them."), TEXT(""), 0, 2); Amends.NeedsMark = TEXT("Said"); Amends.NeedsMark2 = TEXT("Sorry");
		Act(S2, TEXT("Send it to Starfleet, and leave it there"), TEXT("Log"), S::Command, 0.f, D::Command, 0.f, TEXT("The log is made up."), TEXT(""), 0, 2).NeedsMark = TEXT("Said");
		Act(S2, TEXT("Leave it out of the log"), TEXT("Quiet"), S::Command, 0.f, D::Command, 0.f, TEXT("Nobody writes anything."), TEXT(""), 0, 2).NeedsMark = TEXT("Said");
		Act(S3, TEXT("Listen along that line, with everything we have"), TEXT("Trace"), S::Science, 84.f, D::Science, 6.f, TEXT("The ship lies still with everything turned off that can be. In the fifth hour there is something."), TEXT("Six hours, and there is nothing but the stars. It can be tried again."), 80, 3).GivesMark = TEXT("Traced");
		Act(S3, TEXT("Send it to Command by hand, and say nothing of it to anybody"), TEXT("Coded"), S::Command, 0.f, D::Command, 0.f, TEXT("There are nine people aboard who know of it. They are asked to forget it."), TEXT(""), 0, 3);
		Act(S3, TEXT("Warn those who live along the line"), TEXT("Warned"), S::Diplomacy, 0.f, D::Command, 1.f, TEXT("The captain has it put in the log whose order this was."), TEXT(""), 0, 3);
		Act(S3, TEXT("Leave it out of the log"), TEXT("Quiet"), S::Command, 0.f, D::Command, 0.f, TEXT("Nobody writes anything."), TEXT(""), 0, 3);
		M.Stages = { S0, S1, S2, S3 };
		M.ComeDays = SlonkHand::DaysToSale; M.DeadlineStardate = Stardate() + M.ComeDays;
		RefreshHand(M);
		break;
	}
	default: break;
	}
	// (What begins at a starbase and ends at another star has the days for both legs, and not only for the straight way there.)
	if (Kind == EMissionKind::Outpost || Kind == EMissionKind::Colony || Kind == EMissionKind::Starbase) { const FWay W = WayOf(M); M.DeadlineStardate += FMath::Max((W.Here + W.On) / 24.0 - TravelDays(M), 0.0); }
	return M;
}

bool UMissionSubsystem::FreeForStorm() const
{
	if (Last.bAtWarp || Last.bUnderFire || Last.bAlongside || IsHeldInTime() || IsArkBy(Last.SystemName) || IsHandAt(Last.SystemName)) { return false; }
	for (const FMission& M : Missions)
	{
		if (IsInHand(M)) { return false; }
		if (M.Kind == EMissionKind::StarStorm && M.ClosedStardate > Stardate() - 10.0 && M.ClosedStardate < Stardate() + 2.0) { return false; }   // (one closed at a date days off yet was closed by a calendar since begun again; within a day or two it is this one, put back a little, and the star's next storm would be the same)
	}
	return true;
}

int32 UMissionSubsystem::RaiseStorm(const FString& World, const FWorldStorm& Storm)
{
	const UCrewRosterSubsystem* R = Roster();
	if (!R || World.IsEmpty() || Storm.Strength < SlonkStarStorm::LeastStrength || !FreeForStorm()) { return -1; }
	const double Left = Storm.ArrivesS / 3600.0 - R->GetExactHours();
	if (Left < SlonkStarStorm::LeastHours || Left > SlonkStarStorm::MostHours) { return -1; }
	// (Nothing is drawn, and no number used up, for a world no storm is told of at: this is asked every few seconds.)
	if (const APlanetBody* P = StormWorld(GetWorld(), World); P && !P->GetAurora().Field.HasField()) { return -1; }
	StormToTell = Storm; ForcedTarget = World; ForcedSite.Empty();
	const int32 Id = RaiseEvent(EMissionKind::StarStorm);
	StormToTell = FWorldStorm(); ForcedTarget.Empty();
	return Id;
}

int32 UMissionSubsystem::RaiseEvent(EMissionKind Kind)
{
	FRandomStream R(Rng.RandRange(1, 1 << 20));
	FMission M = MakeMission(Kind, EMissionSource::Event, R);
	if (M.Id < 0) { return -1; }
	M.State = EMissionState::Active; if (Kind != EMissionKind::Impact) { M.DeadlineStardate = Stardate() + (Kind == EMissionKind::Beacon ? 10.0 : 2.0); }
	if (Kind == EMissionKind::Inquest || Kind == EMissionKind::Sentry) { M.ComeDays = DaysToCome(M); M.DeadlineStardate = Stardate() + M.ComeDays; }
	if (Kind == EMissionKind::Ark) { M.ComeDays = 0.0; M.DeadlineStardate = Stardate() + SlonkArk::DaysToFind; }
	if (Kind == EMissionKind::Hand) { M.ComeDays = SlonkHand::DaysToSale; M.DeadlineStardate = Stardate() + M.ComeDays; }
	M.Log.Add(FString::Printf(TEXT("%.1f  %s"), Stardate(), *M.Brief));
	Place(M);
	Missions.Add(M);
	Report(FString::Printf(TEXT("%s It is on the mission board, Captain."), *M.Brief), FLinearColor(1.f, 0.85f, 0.5f), ECrewDepartment::Science);
	Dirty();
	return M.Id;
}

void UMissionSubsystem::AfterOption(FMission& M, const FMissionOption& O, bool bSuccess, bool bOver, bool bSucceeded)
{
	UExplorationSubsystem* X = Exploration();
	switch (M.Kind)
	{
	case EMissionKind::Beacon:
		// Decoded: the signal names the nearest unknown star; with none left it has said all it can.
		if (M.Stage == 1 && M.TargetKind == EMissionTarget::None && bSuccess && !bOver)
		{
			FRandomStream R(M.Id);
			const FCatalogueEntry* E = X ? X->PickUnknown(R, true) : nullptr;
			if (E)
			{
				M.TargetKind = EMissionTarget::System; M.TargetName = E->Name();
				// The leg is budgeted like any order's: the deadline grows to cover it, never shrinks.
				M.DeadlineStardate = FMath::Max(M.DeadlineStardate, Stardate() + TravelDays(M) + 3.0);
				M.Log.Add(FString::Printf(TEXT("      The coordinates resolve to %s, %.1f light-years out."), *E->Name(), E->Spec.DistanceLy));
				Report(FString::Printf(TEXT("The beacon points at %s, Captain: %.1f light-years, uncharted."), *E->Name(), E->Spec.DistanceLy), FLinearColor(0.7f, 1.f, 0.8f), ECrewDepartment::Science);
			}
			else
			{
				M.Log.Add(TEXT("      The coordinates point beyond the catalogue; there is nowhere to follow them yet."));
				Close(M, EMissionState::Completed, TEXT("the signal read, its source beyond reach")); Think(M, M.Standing / 2); ++Completed;
				PayScience(M, TEXT("The signal read; its source beyond the catalogue."));
				Report(FString::Printf(TEXT("%s: complete. Starfleet's regard: %+d."), *M.Title, M.Standing / 2), FLinearColor(0.6f, 1.f, 0.6f));
			}
		}
		break;
	case EMissionKind::Explore:
		// Filed: a system still unnamed takes the catalogue's own name.
		if (bOver && bSucceeded && X) { if (const FCatalogueEntry* E = X->Find(M.TargetName)) { if (E->GivenName.IsEmpty()) { FString Reply; X->Name(E->Designation, TEXT(""), Reply); } } }
		break;
	case EMissionKind::FirstContact:
		if (bOver && X)
		{
			const int32 Relation = !bSucceeded ? -1 : bSuccess ? 1 : 0;
			X->RecordContact(M.Group.ToString(), Last.SystemName, Relation, O.Text);
			if (UStandingSubsystem* St = UStandingSubsystem::Get(this)) { St->Nudge(SlonkPowers::KeyOfPeople(SlonkCulture::ContactKey(M.Group, X->SpacefarersHere(M.Group.ToString()))), Relation < 0 ? -0.35f : Relation > 0 ? 0.3f : 0.f); }
			if (!bSucceeded) { Report(FString::Printf(TEXT("The %s are recorded as hostile. The next ship to meet them will know."), *M.Group.ToString()), FLinearColor(1.f, 0.6f, 0.5f), ECrewDepartment::Science); }
			else { Report(FString::Printf(TEXT("The %s are in the record: first contact at %s, %s."), *M.Group.ToString(), *Last.SystemName, bSuccess ? TEXT("friendly") : TEXT("wary")), FLinearColor(0.7f, 1.f, 0.8f), ECrewDepartment::Science); }
		}
		break;
	case EMissionKind::PreWarp:
		if (bOver && X && O.SuccessTag == TEXT("Contact.First")) { X->RecordContact(M.Group.ToString(), Last.SystemName, bSuccess ? 1 : -1, O.Text); }
		break;
	case EMissionKind::Outpost:
	{
		UFrontierSubsystem* F = Frontier();
		// The site: the survey's pick (the habitable first), else the first solid ground; then the outpost itself.
		if (M.Stage == 2 && M.Site.IsEmpty() && X)
		{
			if (const FCatalogueEntry* E = X->Find(M.TargetName))
			{
				TArray<FString> Free; for (const FString& W : E->SolidWorlds) { if (!(E->IsLit(W) || APlanetBody::IsNamedWorldInhabited(GetWorld(), W))) { Free.Add(W); } }   // never in someone's sky
				if (Free.Num() > 0) { M.Site = bSuccess ? Free[0] : Free.Last(); }
			}
		}
		if (bOver && bSucceeded && F) { F->Found(ESettlementKind::Outpost, M.TargetName, M.Site); }
		break;
	}
	case EMissionKind::Colony:
	{
		// The settlers are down once the landing is behind them: the colony is theirs from then (lit, counted, worth
		// defending), whatever the first weeks bring.
		UFrontierSubsystem* F = Frontier();
		// The embarkation: the volunteers are six hundred, five hundred when it goes badly; the full expedition eight.
		if (M.Stage == 1 && !bOver && O.Skill == ECrewSkill::Operations) { M.People = bSuccess ? 600.0 : 500.0; }
		if (F && ((M.Stage == 2 && !bOver) || (bOver && bSucceeded)) && !F->Find(M.Site, ESettlementKind::Colony)) { F->Found(ESettlementKind::Colony, M.Site, M.TargetName, M.People); }
		break;
	}
	case EMissionKind::Starbase:
	{
		UFrontierSubsystem* F = Frontier();
		if (!F) { break; }
		if (M.Stage == 2 && !bOver && !F->Find(M.TargetName, ESettlementKind::Starbase))
		{
			// The keel: the order was given when Starfleet's regard allowed it, and it holds (bOrdered). Should the
			// founding fail all the same, the stage is held and the bridge told, rather than works that do not exist.
			if (!F->Found(ESettlementKind::Starbase, M.TargetName, TEXT(""), 0.0, true))
			{
				FString W2, Why; F->CanFound(ESettlementKind::Starbase, M.TargetName, W2, Why, true);
				M.Stage = 1; M.Log.Add(FString::Printf(TEXT("      The keel is not laid: %s."), *Why));
				Report(FString::Printf(TEXT("%s: the keel cannot be laid. %s."), *M.Title, *Why), FLinearColor(1.f, 0.75f, 0.5f), ECrewDepartment::Engineering);
			}
		}
		if (bOver && bSucceeded) { FString Why; F->Commission(M.TargetName, Why); }
		break;
	}
	case EMissionKind::TimeLoop:
		if (bOver && bSucceeded) { LeaveFold(M, O); }
		break;
	case EMissionKind::Leviathan:
		LeviathanAfter(M, O, bSuccess);
		if (bOver && bSucceeded) { LeaveLeviathan(M); }
		break;
	case EMissionKind::GlassWorld: GlassAfter(M, O, bSuccess); break;
	case EMissionKind::LostBoat: BoatAfter(M, O, bSuccess); break;
	case EMissionKind::Assize: AssizeAfter(M, O, bSuccess); break;
	case EMissionKind::StarStorm: StormAfter(M, O, bSuccess); break;
	case EMissionKind::Inquest: InquestAfter(M, O, bSuccess); break;
	case EMissionKind::Sentry: SentryAfter(M, O, bSuccess); break;
	case EMissionKind::Ark: ArkAfter(M, O, bSuccess); break;
	case EMissionKind::Hand: HandAfter(M, O, bSuccess); break;
	case EMissionKind::Impact:
	{
		if (M.Stage == 1 && !bOver && bSuccess && O.Skill == ECrewSkill::Operations) { M.bEvacuated = true; }
		if (bOver && bSucceeded)
		{
			// The crew did it: the rock goes wide or comes apart in the world.
			if (AImpactor* Rock = AImpactor::FindByName(GetWorld(), M.Site)) { if (O.Skill == ECrewSkill::Engineering && O.Risk <= 0.f) { Rock->DevDeflect(); } else { Rock->Shatter(); } }
			else { M.bRockResolved = true; }   // no actor to say so (a past session's rock): the crew's word is the end of it
		}
		break;
	}
	default: break;
	}
}

void UMissionSubsystem::IssueOrders()
{
	FRandomStream R(Rng.RandRange(1, 1 << 20));
	static const EMissionKind Kinds[] = { EMissionKind::Survey, EMissionKind::Diplomacy, EMissionKind::Medical, EMissionKind::Patrol, EMissionKind::Survey, EMissionKind::Delivery, EMissionKind::Explore, EMissionKind::Explore, EMissionKind::Explore, EMissionKind::Outpost, EMissionKind::Colony, EMissionKind::Starbase, EMissionKind::Impact };
	// What is asked of her goes by what Starfleet thinks of her, and is not the same thing twice running.
	const int32 Before = Missions.FindLastByPredicate([](const FMission& Each) { return Each.Source == EMissionSource::Starfleet; });
	TArray<EMissionKind> Asked; for (const EMissionKind Each : Kinds) { if (IsAskedAt(Each, TrustAt(Standing)) && !(Missions.IsValidIndex(Before) && Missions[Before].Kind == Each)) { Asked.Add(Each); } }
	FMission M; M.Id = -1;
	while (M.Id < 0 && Asked.Num() > 0) { const EMissionKind Kind = Asked[R.RandRange(0, Asked.Num() - 1)]; M = MakeMission(Kind, EMissionSource::Starfleet, R); if (M.Id < 0) { Asked.Remove(Kind); } }
	if (M.Id < 0) { M = MakeMission(EMissionKind::Survey, EMissionSource::Starfleet, R); }   // nothing left to chart or found, nowhere in danger
	if (M.Id < 0) { return; }
	M.State = EMissionState::Offered;
	Place(M);
	Missions.Add(M);
	FStarfleetMessage Msg; Msg.Stardate = Stardate(); Msg.From = M.From; Msg.Subject = M.Title; Msg.MissionId = M.Id;
	Msg.Text = FString::Printf(TEXT("To the %s. %s Report completion by stardate %.1f. %s, Starfleet Command."), *(Roster() ? Roster()->GetShipName() : FString(TEXT("Enterprise"))), *M.Brief, M.DeadlineStardate, *M.From);
	Inbox.Add(Msg);
	Report(FString::Printf(TEXT("Subspace message from Starfleet Command, Captain: %s. In your inbox."), *M.Title), FLinearColor(0.75f, 0.9f, 1.f), ECrewDepartment::Operations);
	Dirty();
}

void UMissionSubsystem::PostBoard(const FString& StationName)
{
	FRandomStream R(GetTypeHash(StationName) ^ (int32)(Hours() / 24.0));
	static const EMissionKind Kinds[] = { EMissionKind::Delivery, EMissionKind::Survey, EMissionKind::Diplomacy, EMissionKind::Medical, EMissionKind::Explore, EMissionKind::Outpost, EMissionKind::Colony };
	const int32 Day = (int32)(Hours() / 24.0);
	if (const int32* Posted = BoardDays.Find(StationName)) { if (*Posted == Day) { return; } }
	BoardDays.Add(StationName, Day);
	int32 Posted = 0;
	TArray<EMissionKind> Left(Kinds, UE_ARRAY_COUNT(Kinds));
	while (Posted < 3 && Left.Num() > 0)
	{
		const EMissionKind Kind = Left[R.RandRange(0, Left.Num() - 1)]; Left.Remove(Kind);   // (three sorts of thing)
		FMission M = MakeMission(Kind, EMissionSource::Starbase, R);
		if (M.Id < 0) { continue; }
		M.State = EMissionState::Offered; M.PostedAt = StationName; M.DeadlineStardate = Stardate() + FMath::Max(TravelDays(M), WayOf(M).Hours() / 24.0) + R.FRandRange(1.5, 3.0);
		Missions.Add(M); ++Posted;
	}
	if (Posted > 0) { Report(FString::Printf(TEXT("%s has %d assignments posted for any ship that will take them; they are on the mission board."), *StationName, Posted), FLinearColor(0.75f, 0.9f, 1.f), ECrewDepartment::Operations); }
	Dirty();
}

bool UMissionSubsystem::RollEvent()
{
	FRandomStream R(Rng.RandRange(1, 1 << 20));
	// (Nothing of a kind that she has had in the last two days.)
	static const TPair<EMissionKind, float> Met[] = { { EMissionKind::Anomaly, 0.3f }, { EMissionKind::Rescue, 0.25f }, { EMissionKind::Derelict, 0.2f }, { EMissionKind::Smuggler, 0.17f }, { EMissionKind::Contact, 0.08f } };
	SlonkEveryday::FPlace Here; Here.bHome = Last.SystemName == TEXT("Sol"); Here.bStar = IsByStar(); const auto May = [&](EMissionKind Each) { return !HadLately(Each, 2.0) && SlonkEveryday::FitsAny(Each, Here); };
	float X = 0.f; for (const auto& Each : Met) { if (May(Each.Key)) { X += Each.Value; } } const bool bAny = X > 0.f; X *= R.FRand();
	EMissionKind Kind = EMissionKind::Anomaly; for (const auto& Each : Met) { if (May(Each.Key)) { Kind = Each.Key; X -= Each.Value; if (X <= 0.f) { break; } } }
	// Where there is a world with people on it, one time in six the sky throws something at it.
	FMission M; M.Id = -1;
	// Once in a long while the ship runs into a fold in time: one event in sixteen, and none within ten days of the
	// last. (A draw of its own, off the event's seed, so every other event falls as it did before there were any.)
	FRandomStream Odd((int32)HashCombine((uint32)R.GetInitialSeed(), 0x7f4a7c15u));
	const float OddDraw = Odd.FRand();
	bool bLoopLately = false;
	for (const FMission& Was : Missions) { bLoopLately |= Was.Kind == EMissionKind::TimeLoop && (Was.IsOpen() || Was.ClosedStardate > Stardate() - 10.0); }
	// And once in as long a while something of the old road's comes alongside: the next sixteenth of the same draw,
	// none within ten days of the last, and only in open space with a core that could take her away from it. One that
	// was left astern is the next of its kind, once two days are out, whatever the draw (a fold on its own sixteenth
	// still comes first).
	const bool bFollowed = Remembers(TEXT("Leviathan.Astern"));
	bool bLeviathanLately = false;
	for (const FMission& Was : Missions) { bLeviathanLately |= Was.Kind == EMissionKind::Leviathan && (Was.IsOpen() || Was.ClosedStardate > Stardate() - (bFollowed ? 2.0 : 10.0)); }
	const bool bLeviathan = !bLeviathanLately && Last.bClearSpace && !IsDriveCold() && (bFollowed || (OddDraw >= 0.0625f && OddDraw < 0.125f));
	// And as seldom a world under glass: the sixteenth after that, none within ten days of the last, and only where there
	// is nothing else about that it could have been seen from, with a core that could take her away from it.
	bool bGlassLately = false;
	for (const FMission& Was : Missions) { bGlassLately |= Was.Kind == EMissionKind::GlassWorld && (Was.IsOpen() || Was.ClosedStardate > Stardate() - 10.0); }
	const bool bGlass = !bGlassLately && Last.bClearSpace && Last.bDeepSpace && !IsDriveCold() && OddDraw >= 0.125f && OddDraw < 0.1875f;
	// And as seldom one of her own boats, back from an hour that is still to come: the sixteenth after that, on the same terms
	// as the leviathan.
	bool bBoatLately = false;
	for (const FMission& Was : Missions) { bBoatLately |= Was.Kind == EMissionKind::LostBoat && (Was.IsOpen() || Was.ClosedStardate > Stardate() - 10.0); }
	const bool bBoat = !bBoatLately && Last.bClearSpace && !IsDriveCold() && OddDraw >= 0.1875f && OddDraw < 0.25f;
	// And as seldom the road's own court: the sixteenth after that, none within twenty days of the last nor after it has
	// closed itself, and only for a ship with enough on her record to be heard on.
	bool bCourtLately = Remembers(TEXT("Court.Closed"));
	for (const FMission& Was : Missions) { bCourtLately |= Was.Kind == EMissionKind::Assize && (Was.IsOpen() || Was.ClosedStardate > Stardate() - 20.0); }
	const bool bCourt = !bCourtLately && Last.bClearSpace && !IsDriveCold() && OddDraw >= 0.25f && OddDraw < 0.3125f && SlonkAssize::Call(Missions).Num() > 0;
	// And as seldom a storm off the star the ship is at, where there are people in the way of it: the sixteenth after that, on
	// the terms any of them is brought to her. (Looked for with the draw's own stream, so where there is nobody the event is
	// the one that would have fallen.)
	bool bStorm = false;
	if (OddDraw >= 0.3125f && OddDraw < 0.375f && FreeForStorm())
	{
		FMission Way; Way.Kind = EMissionKind::StarStorm;
		if (PickInhabitedWorld(Way, Odd, true)) { ForcedTarget = Way.TargetName; bStorm = true; }
	}
	if (bStorm) { M = MakeMission(EMissionKind::StarStorm, EMissionSource::Event, Odd); ForcedTarget.Empty(); }
	if (M.Id >= 0) {}
	else if (OddDraw < 0.0625f && !bLoopLately && !IsDriveCold()) { M = MakeMission(EMissionKind::TimeLoop, EMissionSource::Event, R); }
	else if (bLeviathan) { M = MakeMission(EMissionKind::Leviathan, EMissionSource::Event, R); }
	else if (bGlass) { M = MakeMission(EMissionKind::GlassWorld, EMissionSource::Event, R); }
	else if (bBoat) { M = MakeMission(EMissionKind::LostBoat, EMissionSource::Event, R); }
	else if (bCourt) { M = MakeMission(EMissionKind::Assize, EMissionSource::Event, R); }
	else if (R.FRand() < 0.17f && !HadLately(EMissionKind::Impact, 4.0)) { M = MakeMission(EMissionKind::Impact, EMissionSource::Event, R); }
	if (M.Id < 0 && bAny) { M = MakeMission(Kind, EMissionSource::Event, R); }
	if (M.Id < 0) { return false; }
	M.State = EMissionState::Active; if (M.Kind != EMissionKind::Impact) { M.DeadlineStardate = Stardate() + SlonkEveryday::HoursFor(M.Kind, M.Telling) / 24.0; }
	M.Log.Add(FString::Printf(TEXT("%.1f  %s"), Stardate(), *M.Brief));
	Place(M);
	Missions.Add(M);
	Report(FString::Printf(TEXT("%s It is on the mission board, Captain."), *M.Brief), FLinearColor(1.f, 0.85f, 0.5f),
		M.Kind == EMissionKind::Anomaly || M.Kind == EMissionKind::Contact || M.Kind == EMissionKind::Impact || M.Kind == EMissionKind::TimeLoop || M.Kind == EMissionKind::Leviathan || M.Kind == EMissionKind::GlassWorld || M.Kind == EMissionKind::LostBoat || M.Kind == EMissionKind::Assize || M.Kind == EMissionKind::StarStorm ? ECrewDepartment::Science : ECrewDepartment::Operations);
	Dirty();
	return true;
}

void UMissionSubsystem::Place(FMission& M)
{
	if (M.TargetKind == EMissionTarget::Vessel && M.Source == EMissionSource::Event) { SpawnEventVessel(M, M.TargetName); }
	if (M.Kind == EMissionKind::Impact) { SpawnImpactor(M, M.ImpactHours); }
	if (M.Kind == EMissionKind::TimeLoop && M.State == EMissionState::Active) { BeginPass(M); }
	if (M.Kind == EMissionKind::Leviathan && M.State == EMissionState::Active) { BeginPass(M); SpawnLeviathan(M); HelmStop = EHelmStop::Rote; }
	if (M.Kind == EMissionKind::GlassWorld && M.State == EMissionState::Active) { BeginPass(M); SpawnGlass(M); HelmStop = EHelmStop::All; }
	if (M.Kind == EMissionKind::LostBoat && M.State == EMissionState::Active) { BeginPass(M); SpawnBoat(M); HelmStop = EHelmStop::Rote; }
	if (M.Kind == EMissionKind::Assize && M.State == EMissionState::Active) { BeginPass(M); SpawnBench(M); HelmStop = EHelmStop::All; }
	if (M.Kind == EMissionKind::StarStorm && M.State == EMissionState::Active) { BeginPass(M); KeepStorms(); }
}

bool UMissionSubsystem::HasOpenExpansion(EMissionKind Kind, const FString& System) const
{
	for (const FMission& M : Missions) { if (M.IsOpen() && M.Kind == Kind && (M.Kind == EMissionKind::Colony ? M.Site : M.TargetName) == System) { return true; } }
	return false;
}

void UMissionSubsystem::RestoreImpactors()
{
	// The rock of an open impact mission, where it would be by now on the course its seed gives: the hours left to
	// the deadline. One whose hour has passed lands at the next tick (Expire finds no rock).
	UWorld* W = GetWorld();
	if (!W) { return; }
	int32 N = 0;
	TArray<TPair<FString, FString>> Landed;
	for (FMission& M : Missions)
	{
		// Open or closed: a rock abandoned, or whose offer lapsed, is still out there until it is done with.
		if (M.Kind != EMissionKind::Impact || M.bRockResolved || M.Site.IsEmpty() || AImpactor::FindByName(W, M.Site)) { continue; }
		const double HoursLeft = (M.DeadlineStardate - Stardate()) * 24.0;
		if (HoursLeft <= 0.0) { Landed.Emplace(M.Site, M.TargetName); continue; }   // its hour passed between sessions
		SpawnImpactor(M, HoursLeft); ++N;
	}
	for (const TPair<FString, FString>& L : Landed) { ImpactOutcome(L.Key, L.Value, EImpactOutcome::Struck); }
	if (N > 0) { UE_LOG(LogTemp, Log, TEXT("Missions: %d rocks back on their courses"), N); }
}

bool UMissionSubsystem::PickInhabitedWorld(FMission& M, FRandomStream& R, bool bHere)
{
	// A world with people: one lit at night in a charted system, or a colony of ours; never one already under a rock.
	TSet<FString> Taken; for (const FMission& O : Missions) { if (O.Kind == EMissionKind::Impact && !O.bRockResolved) { Taken.Add(O.TargetName); } }   // until the rock is done with, open mission or not
	TArray<FString> Worlds;
	if (UWorld* W = GetWorld())
	{
		for (TActorIterator<APlanetBody> It(W); It; ++It)
		{
			if (It->IsMoon() || !It->IsInhabited() || Taken.Contains(It->GetDisplayName())) { continue; }
			const AStarSystem* Sys = AStarSystem::Nearest(W, It->GetActorLocation());
			if (!Sys || !Sys->bCharted || (Sys->SystemName == Last.SystemName) != bHere) { continue; }
			Worlds.AddUnique(It->GetDisplayName());
		}
	}
	if (const UFrontierSubsystem* F = Frontier())
	{
		const UExplorationSubsystem* X = Exploration();
		for (const FString& C : F->ColonyWorlds())
		{
			const FCatalogueEntry* E = X ? X->EntryForWorld(C) : nullptr;
			if (Taken.Contains(C) || (E && (E->Name() == Last.SystemName) != bHere)) { continue; }
			Worlds.AddUnique(C);
		}
	}
	if (Worlds.Num() == 0) { return false; }
	M.TargetKind = EMissionTarget::World; M.TargetName = Worlds[R.RandRange(0, Worlds.Num() - 1)];
	return true;
}

void UMissionSubsystem::SpawnImpactor(FMission& M, double HoursToImpact)
{
	UWorld* W = GetWorld();
	if (!W || M.Site.IsEmpty()) { return; }
	APlanetBody* Target = nullptr;
	for (TActorIterator<APlanetBody> It(W); It; ++It) { if (It->GetDisplayName() == M.TargetName) { Target = *It; break; } }
	if (!Target) { return; }
	if (AImpactor* Rock = AImpactor::Spawn(W, Target, M.Site, HoursToImpact, M.Site.StartsWith(TEXT("Comet")), M.Id * 131 + 7)) { Rock->MissionId = M.Id; }
}

void UMissionSubsystem::CompleteOutside(FMission& M, const FString& Why, const FString& Text)
{
	M.Log.Add(FString::Printf(TEXT("      %s"), *Text));
	Close(M, EMissionState::Completed, Why);
	Think(M, M.Standing); ++Completed;
	PayScience(M, Text);
	Report(FString::Printf(TEXT("%s: complete. Starfleet's regard: %+d."), *M.Title, M.Standing), FLinearColor(0.6f, 1.f, 0.6f));
}

void UMissionSubsystem::ImpactOutcome(const FString& Rock, const FString& World, EImpactOutcome Outcome)
{
	// The mission for the rock: the open one, else the closed one (abandoned by the captain; or completed as averted
	// before the rock was bent back): a landing counts against it either way.
	FMission* MP = nullptr; for (FMission& M : Missions) { if (M.IsOpen() && M.Kind == EMissionKind::Impact && M.Site == Rock) { MP = &M; } }
	if (!MP) { for (FMission& M : Missions) { if (M.Kind == EMissionKind::Impact && M.Site == Rock) { MP = &M; } } }
	if (MP) { MP->bRockResolved = true; }
	if (Outcome != EImpactOutcome::Struck)
	{
		if (MP && MP->IsOpen()) { CompleteOutside(*MP, Outcome == EImpactOutcome::Averted ? TEXT("the rock goes wide") : TEXT("the rock broken up"), Outcome == EImpactOutcome::Averted ? FString::Printf(TEXT("%s will miss %s. The world never knew."), *Rock, *World) : FString::Printf(TEXT("%s is in pieces, and the pieces go wide of %s."), *Rock, *World)); }
		Dirty();
		return;
	}
	// It lands. The world is marked, the colony counts its dead, Starfleet's regard falls, and the crew carry it.
	if (MP && MP->State == EMissionState::Failed) { return; }   // it has landed once already
	const bool bEvacuated = MP && MP->bEvacuated;
	FString Text;
	UFrontierSubsystem* F = Frontier();
	const bool bColony = F && F->ColonyWorlds().Contains(World);
	if (F) { F->Strike(World, bEvacuated, Text); }   // a colony's lights are its own: dimmed by its scar
	if (!bColony && F) { F->ScarWorld(World, bEvacuated ? 0.5f : 0.25f); }   // a world of theirs: the scar kept and put back next session
	Report(FString::Printf(TEXT("%s has struck %s. %s"), *Rock, *World, *Text), FLinearColor(1.f, 0.4f, 0.3f), ECrewDepartment::Science, EReportGrade::Urgent);
	if (UCrewRosterSubsystem* R = Roster())
	{
		FCrewExperience E; E.Tag = TEXT("Loss.Civilians"); E.Intensity = bEvacuated ? 0.6f : 0.9f; E.Place = World; E.Text = FString::Printf(TEXT("%s struck %s"), *Rock, *World);
		R->Experience(E);
	}
	if (MP)
	{
		MP->Log.Add(FString::Printf(TEXT("      %s"), *Text));
		Close(*MP, EMissionState::Failed, MP->IsOpen() ? TEXT("the rock landed") : TEXT("the rock landed after all"));
		const int32 Loss = MP->FailLoss >= 0 ? MP->FailLoss : MP->Standing / 2;
		Think(*MP, -Loss); ++Failed;
		Report(FString::Printf(TEXT("%s: failed. Starfleet's regard: %d."), *MP->Title, -Loss), FLinearColor(1.f, 0.6f, 0.5f));
	}
	Dirty();
}

void UMissionSubsystem::SpawnEventVessel(FMission& M, const FString& Name)
{
	// A hull a few hundred kilometres off the bow, holding station, named for the mission.
	UWorld* W = GetWorld();
	if (!W) { return; }
	TActorIterator<ASpaceTraffic> It(W); ASpaceTraffic* Traffic = It ? *It : nullptr;
	if (!Traffic) { return; }
	const FVector Dir = FVector(Rng.FRandRange(0.6f, 1.f), Rng.FRandRange(-0.5f, 0.5f), Rng.FRandRange(-0.2f, 0.2f)).GetSafeNormal();
	const FVector Loc = Last.Location + Dir * Rng.FRandRange(0.8e7, 1.8e7);   // within the 300 km the ship counts as nearby
	const bool bAlien = M.Kind == EMissionKind::Contact || M.Kind == EMissionKind::FirstContact;
	if (ASpaceVessel* V = Traffic->SpawnNamedShip(Name, Loc, !bAlien, bAlien, M.Group)) { EventHulls.Add(M.Id, V); if (AProceduralStarship* Hull = Cast<AProceduralStarship>(V); Hull && M.Kind == EMissionKind::Derelict) { Hull->Aboard = 0; } }
}

void UMissionSubsystem::NoteDestroyed(const ASpaceVessel& Her, bool bOurs)
{
	int32 Id = -1; for (const TPair<int32, TWeakObjectPtr<ASpaceVessel>>& H : EventHulls) { if (H.Value.Get() == &Her) { Id = H.Key; } }
	for (FMission& M : Missions) { if (M.Id == Id && M.IsOpen()) { HullGone(M, bOurs ? EHullGone::ByUs : EHullGone::Destroyed); return; } }
}

void UMissionSubsystem::HullGone(FMission& M, EHullGone How)
{
	const bool bOurs = How == EHullGone::ByUs, bLeft = How == EHullGone::Left;
	if (M.Kind == EMissionKind::Inquest)
	{
		// The claim is her house's and not hers alone: somebody else comes, and there are as many hours again till then.
		const FString Was = M.Astern;
		EventHulls.Remove(M.Id); M.Marks.Remove(TEXT("Here"));
		M.Astern = UniqueName(Rng, [this]() { return FString(Pick(Rng, SlonkEveryday::Orions())); });
		M.PassHours = M.HoursLeft = SlonkInquest::SalvagerHours;
		M.DeadlineStardate = Stardate() + (M.HoursLeft + (Roster() ? Roster()->GetExactHours() - Roster()->GetHours() : 0.0)) / 24.0;
		const FString Text = FString::Printf(TEXT("The %s is gone, and her buoy has told somebody of that too. Another of her house, the %s, will be here in %s."), *Was, *M.Astern, *GlassHours((int32)SlonkInquest::SalvagerHours));
		M.Log.Add(FString::Printf(TEXT("%.1f  %s"), Stardate(), *Text));
		Report(TEXT("Captain: ") + Text.Left(1).ToLower() + Text.Mid(1), FLinearColor(1.f, 0.85f, 0.5f), ECrewDepartment::Operations);
		if (bOurs) { AddStanding(-10, FString::Printf(TEXT("The %s had papers for what she was doing, and was destroyed for it"), *Was)); }
		RefreshInquest(M); Dirty();
		return;
	}
	// (Once her people are aboard, or what was wanted of her is had, she is not needed any more.)
	const FMissionStage* St = M.Current();
	if (!St || !St->bAtTarget) { return; }
	FString Text, Why; int32 Loss = 0;
	switch (M.Kind)
	{
	case EMissionKind::Rescue:
		Text = bLeft ? FString::Printf(TEXT("The %s has gone on without us."), *M.TargetName) : FString::Printf(TEXT("The %s is gone, and everybody who called to us was aboard her."), *M.TargetName);
		Why = bLeft ? TEXT("she did not wait") : TEXT("she was destroyed with her people aboard"); Loss = bLeft ? 0 : bOurs ? M.Standing * 2 : M.Standing / 2; break;
	case EMissionKind::Derelict:
		Text = FString::Printf(TEXT("There is nothing left of the %s to board. What became of her crew will not be known."), *M.TargetName); Why = TEXT("there is nothing left of her"); break;
	case EMissionKind::Smuggler:
		Text = bLeft ? FString(TEXT("She has run for it, and whatever was in her holds has gone with her.")) : FString(TEXT("What was in her holds is all round us in pieces, and so is whoever was carrying it.")); Why = bLeft ? TEXT("she ran") : TEXT("she was destroyed"); Loss = bOurs ? M.Standing : 0; break;
	case EMissionKind::Contact: case EMissionKind::FirstContact:
		Text = bLeft ? FString(TEXT("They have gone, and nobody got as far as a word with them.")) : bOurs ? FString(TEXT("They came to see who we were, and they have seen.")) : FString(TEXT("They are gone, and nobody will ever know what they came to say.")); Why = bLeft ? TEXT("they have gone") : bOurs ? TEXT("we destroyed them") : TEXT("they were destroyed"); Loss = bOurs ? M.Standing : 0;
		if (UExplorationSubsystem* X = Exploration(); X && bOurs && M.Kind == EMissionKind::FirstContact) { X->RecordContact(M.Group.ToString(), Last.SystemName, -1, TEXT("The first ship of theirs that we met was destroyed by us")); }
		break;
	default: Text = FString::Printf(TEXT("The %s is gone."), *M.TargetName); Why = TEXT("she is gone"); break;
	}
	M.Log.Add(TEXT("      ") + Text);
	Close(M, Loss > 0 ? EMissionState::Failed : EMissionState::Expired, Why);
	Report(Text, FLinearColor(1.f, 0.75f, 0.5f), ECrewDepartment::Operations);
	if (Loss > 0) { Think(M, -Loss); ++Failed; Report(FString::Printf(TEXT("%s: failed. Starfleet's regard: %d."), *M.Title, -Loss), FLinearColor(1.f, 0.6f, 0.5f)); }
	Dirty();
}

bool UMissionSubsystem::TakeLostContact()
{
	bool bAny = false;
	for (FMission& M : Missions) { if (M.Kind == EMissionKind::FirstContact && M.Marks.Remove(TEXT("LostBetween")) > 0) { bAny = true; } }
	if (bAny) { Dirty(); }
	return bAny;
}

void UMissionSubsystem::KeepDays(double Hours, const FMissionShipState& Ship)
{
	if (!Ship.bCrippled || IsHeldInTime()) { return; }   // (the stars' time goes on in a loop, and takes what it takes)
	for (FMission& M : Missions)
	{
		// (Mended when there are only hours left, she could not have gone either.)
		if (M.Kind == EMissionKind::Support && M.IsOpen() && !IsAtTarget(M) && HoursToDo(M) < 6.0 && !M.Marks.Contains(TEXT("Beaten"))) { M.Marks.Add(TEXT("Beaten")); Dirty(); }
		// (A rock, a storm and a sale come when they come, and a ship in trouble has the air that she has.)
		if (!M.IsOpen() || M.DeadlineStardate <= 0.0 || Budgeted(M) || M.Kind == EMissionKind::Impact || M.Kind == EMissionKind::StarStorm || M.Kind == EMissionKind::Ark || M.Kind == EMissionKind::Hand) { continue; }
		if (M.Source == EMissionSource::Fleet || TargetKindOf(M) == EMissionTarget::None || TargetKindOf(M) == EMissionTarget::Vessel || IsAtTarget(M)) { continue; }
		M.DeadlineStardate += Hours / 24.0;
	}
}

UMissionSubsystem::FWay UMissionSubsystem::WayOf(const FMission& M) const
{
	FWay W; const FMissionStage* Now = M.Current();
	// (A report is filed from wherever the ship is.)
	if (M.State == EMissionState::Active && Now && !Now->bAtTarget) { return W; }
	const FString At = TargetNameOf(M); FVector From = Last.Location, To;
	const auto Leg = [&From](const FVector& Next) { const double H = UWarpDriveComponent::HoursFor(FVector::Dist(From, Next), 7.0); From = Next; return H; };
	if (M.State == EMissionState::Active && IsAtTarget(M)) {}
	else if (TargetKindOf(M) == EMissionTarget::Station && At == TEXT("a starbase"))
	{
		double Least = TNumericLimits<double>::Max();
		if (UWorld* World = GetWorld()) { for (TActorIterator<ASpaceStation> It(World); It; ++It) { const double D = FVector::Dist(It->GetActorLocation(), Last.Location); if (D < Least) { Least = D; To = It->GetActorLocation(); } } }
		if (Least < TNumericLimits<double>::Max()) { W.Here = Leg(To); W.bVia = true; }
	}
	else if (At == M.TargetName) { W.Here = M.TargetName.IsEmpty() ? 0.0 : TravelDays(M) * 24.0; }
	else if (AStarSystem::FindNamedLocation(GetWorld(), At, To)) { W.Here = Leg(To); }
	if (At != M.TargetName && !M.TargetName.IsEmpty()) { W.On = AStarSystem::FindNamedLocation(GetWorld(), M.TargetName, To) || AStarSystem::FindNamedLocation(GetWorld(), StarBy(M.TargetName), To) ? Leg(To) : TravelDays(M) * 24.0; }
	if (M.Kind == EMissionKind::Starbase) { const UFrontierSubsystem* F = Frontier(); W.bBuilding = M.Stage >= 2; W.Works = M.Stage < 2 ? UFrontierSubsystem::StarbaseWorksHours : F ? F->WorksHoursLeft(M.TargetName) : 0.0; }
	return W;
}

void UMissionSubsystem::WarnOfDeadlines()
{
	if (IsHeldInTime()) { return; }   // (nobody could do anything about it)
	const bool bFirst = !bWaysLookedAt; bWaysLookedAt = true;
	for (FMission& M : Missions)
	{
		const bool bOffer = M.State == EMissionState::Offered;
		if (!M.IsOpen() || Budgeted(M) || (bOffer && M.Source != EMissionSource::Starfleet && M.Source != EMissionSource::Starbase) || M.Kind == EMissionKind::Impact || M.Kind == EMissionKind::StarStorm || M.Kind == EMissionKind::Ark || M.Kind == EMissionKind::Hand) { continue; }
		const FWay W = WayOf(M); double Left = HoursToDo(M); const double Way = W.Hours();
		// (At the best that she can do, which is twice as fast, and with the works to come after.)
		const bool bTooFar = W.Here + W.On >= 2.0 && Left < (W.Here + W.On) * 0.5 + W.Works;
		// (Taken up again she may lie at a dock a long way from where she was left, and then there is so much longer for it. In a game from before
		// the way was kept there is time enough.)
		const double Travel = W.Here + W.On;
		if (bFirst && Left > 0.0 && (M.Source == EMissionSource::Starfleet || M.Source == EMissionSource::Starbase))
		{
			const double More = M.WayHours >= 0.0 ? Travel - M.WayHours : Left < Way ? Way + 24.0 - Left : 0.0;
			if (More > 1.0) { M.DeadlineStardate += More / 24.0; M.WayHours = Travel; Dirty(); continue; }
		}
		// (Kept as she goes, and nothing on the board to be drawn again for it.)
		if (FMath::Abs(Travel - M.WayHours) >= 1.0) { M.WayHours = Travel; if (!bSaveWanted) { bSaveWanted = true; SaveDelaySeconds = 2.f; } }
		if (bOffer)
		{
			if (bTooFar)
			{
				const bool bOrders = M.Source == EMissionSource::Starfleet; Close(M, EMissionState::Expired, TEXT("another ship was sent"));
				if (bOrders) { Think(M, -Unanswered); Report(FString::Printf(TEXT("%s: we could not get there in time any more, Captain. Starfleet has sent somebody else. Starfleet's regard: %d."), *M.Title, -Unanswered), FLinearColor(1.f, 0.75f, 0.5f), ECrewDepartment::Operations); }
				continue;
			}
			if (M.Source != EMissionSource::Starfleet) { continue; }
		}
		// (Once there is time enough again, by more days or by a fast passage, it is said again when that is nearly gone.)
		if (Left > Way + 18.0 && M.Marks.Remove(TEXT("Warned")) > 0) { Dirty(); }
		if (Left <= 0.0 || Left > Way + 6.0 || M.Marks.Contains(TEXT("Warned"))) { continue; }
		M.Marks.Add(TEXT("Warned")); Dirty();
		FString Far;
		if (W.bVia && W.Here + W.On >= 1.0) { Far = FString::Printf(TEXT(", and by way of a starbase it takes %s at warp seven to reach %s"), *SayHours(W.Here + W.On), *M.TargetName); }
		else if (W.Here >= 1.0) { Far = FString::Printf(TEXT(", and %s is %s from here at warp seven"), *TargetNameOf(M), *SayHours(W.Here)); }
		else if (W.On >= 1.0) { Far = FString::Printf(TEXT(", and it is %s from here on to %s at warp seven"), *SayHours(W.On), *M.TargetName); }
		if (W.Works >= 1.0) { Far += FString::Printf(TEXT(", and the works %stake %s%s"), Far.IsEmpty() ? TEXT("") : TEXT("there "), *SayHours(W.Works), M.Stage < 2 ? TEXT("") : TEXT(" more")); }
		Report(bOffer ? FString::Printf(TEXT("Captain, Starfleet is still waiting for an answer. %s: %s left to do it in%s. Left unanswered, it is noted."), *M.Title, *SayHours(Left), *Far)
			: FString::Printf(TEXT("Captain, %s: %s left%s."), *M.Title, *SayHours(Left), *Far), FLinearColor(1.f, 0.85f, 0.5f), ECrewDepartment::Operations, EReportGrade::Warning);
	}
}

void UMissionSubsystem::Word(const FMission& M, const FString& From, const FString& Text)
{
	FStarfleetMessage Msg; Msg.Stardate = Stardate(); Msg.From = From; Msg.Subject = M.Title; Msg.MissionId = M.Id; Msg.Text = Text;
	Inbox.Add(Msg);
}

void UMissionSubsystem::RetireHull(int32 MissionId)
{
	// A closed encounter's hull stays a while (the freighter limping, the derelict drifting); the oldest beyond
	// three leave the world, so the encounters do not pile up hulls for the rest of the session.
	TWeakObjectPtr<ASpaceVessel> V;
	if (EventHulls.RemoveAndCopyValue(MissionId, V) && V.IsValid()) { RetiredHulls.Add(V); }
	while (RetiredHulls.Num() > 3)
	{
		TWeakObjectPtr<ASpaceVessel> Old = RetiredHulls[0]; RetiredHulls.RemoveAt(0);
		if (Old.IsValid() && !Old->IsDying()) { Old->Destroy(); }
	}
}

FString UMissionSubsystem::UniqueName(FRandomStream& R, TFunction<FString()> Make) const
{
	FString N;
	for (int32 Try = 0; Try < 24; ++Try)
	{
		N = Make();
		bool bUsed = false; for (const FMission& M : Missions) { bUsed |= M.TargetName == N || M.Astern == N; }   // (nor one that is, or was, next on a line)
		if (!bUsed) { return N; }
	}
	return FString::Printf(TEXT("%s (%d)"), *N, NextId);
}

void UMissionSubsystem::IssueFleetMission(const FFleetRequest& Q)
{
	using S = ECrewSkill; using D = ECrewDepartment;
	FMission M; M.Id = NextId++; M.Source = EMissionSource::Fleet; M.OfferedStardate = Stardate();
	M.TargetKind = EMissionTarget::Vessel; M.TargetName = Q.ShipName; M.Group = TEXT("Federation"); M.From = Q.ShipName;
	if (Q.bSupport)
	{
		// Still in that trouble? A long jump of the clock can queue a call her own people have since answered.
		const FFleetShip* FS = Fleet() ? Fleet()->Find(Q.ShipName) : nullptr;
		if (!FS || FS->bLost || FS->Mission.Task != EFleetTask::OnStation || FS->Mission.Trouble != Q.Trouble || FS->Mission.TroubleText != Q.Text) { return; }
		const float Left = FMath::Max(1.f, 24.f - FS->Mission.TroubleHours);
		M.Kind = EMissionKind::Support; M.Standing = 15; M.State = EMissionState::Active; M.DeadlineStardate = Stardate() + Left / 24.0;
		M.Title = FString::Printf(TEXT("Support the %s"), *Q.ShipName);
		M.Brief = FString::Printf(TEXT("The %s, on %s, signals that %s. She is asking for support from any ship that can reach her within the day."), *Q.ShipName, *Q.MissionTitle, *Q.Text);
		FMissionStage S0 = Stage(TEXT("Alongside"), FString::Printf(TEXT("The %s is close enough to help. %s."), *Q.ShipName, *Q.Text));
		switch (Q.Trouble)
		{
		case EFleetTrouble::Engineering:
			S0.Options.Add(Opt(TEXT("Send a damage-control party across"), S::Engineering, 55.f, D::Engineering, TEXT("Rescue"), TEXT("Away.Danger"), TEXT("Our engineers have her core stable and her lights back; her captain sends his thanks."), TEXT("The party cannot get at it in time and comes back burned."), -1, -1, true, 0.3f));
			S0.Options.Add(Opt(TEXT("Tractor her clear and feed her power"), S::Helm, 48.f, D::Helm, TEXT("Rescue"), TEXT(""), TEXT("Towed clear with a power lead across, she has time to put it right herself."), TEXT("The tow parts and the lead with it; she is no better off."), -1, -1, true, 0.f));
			break;
		case EFleetTrouble::Medical:
			S0.Options.Add(Opt(TEXT("Send the medical staff across"), S::Medicine, 55.f, D::Medical, TEXT("Rescue"), TEXT("Loss.Civilians"), TEXT("Our doctors turn her sickbay around; the worst of it is over by the next watch."), TEXT("It is beyond our people too; they come back having buried some of hers."), -1, -1, true, 0.2f));
			S0.Options.Add(Opt(TEXT("Supplies and protocols by transporter"), S::Medicine, 45.f, D::Medical, TEXT("Rescue"), TEXT("Loss.Civilians"), TEXT("With our stores and a protocol that works, her own surgeon gets ahead of it."), TEXT("Not enough, not in time."), -1, -1, true, 0.f));
			break;
		case EFleetTrouble::Hostiles:
			S0.Options.Add(Opt(TEXT("Close and drive them off"), S::Tactical, 55.f, D::Tactical, TEXT("Rescue"), TEXT("Combat.FriendlyLost"), TEXT("Two Starfleet ships are more than they bargained for; they break off and run."), TEXT("They do not run; the exchange costs both ships before they go."), -1, -1, true, 0.2f));
			S0.Options.Add(Opt(TEXT("Hail them and talk them down"), S::Diplomacy, 55.f, D::Command, TEXT("Parley.Held"), TEXT("Parley.Failed"), TEXT("Talked out of it, with a face-saving line about salvage law."), TEXT("They are not in a talking mood, and she takes another hit while we try."), -1, -1, true, 0.f));
			break;
		default:
			S0.Options.Add(Opt(TEXT("Beam a security party across"), S::Security, 55.f, D::Security, TEXT("Rescue"), TEXT("Away.Danger"), TEXT("Our people reach hers and bring everyone out together."), TEXT("The party is caught in the same trap and gets out by the skin of its teeth."), -1, -1, true, 0.4f));
			S0.Options.Add(Opt(TEXT("Lock on through the interference and beam her people out"), S::Operations, 52.f, D::Operations, TEXT("Rescue"), TEXT("Loss.Civilians"), TEXT("The transporter chief finds them where hers could not; every one comes through."), TEXT("The lock will not hold; not all of them make it."), -1, -1, true, 0.1f));
			break;
		}
		M.Stages = { S0 };
		M.Log.Add(FString::Printf(TEXT("%.1f  %s"), Stardate(), *M.Brief));
		if (UFleetSubsystem* F = Fleet()) { F->SetSupportMission(Q.ShipName, M.Id); }
	}
	else
	{
		M.Kind = EMissionKind::Assist; M.Standing = 6; M.State = EMissionState::Offered; M.DeadlineStardate = Stardate() + FMath::Max(1.f, Q.HoursLeft) / 24.0;
		M.Title = FString::Printf(TEXT("Lend a hand: the %s"), *Q.ShipName);
		M.Brief = FString::Printf(TEXT("The %s is at work nearby, %s. We are close enough to share it; her captain would not say no."), *Q.ShipName, *Q.MissionTitle);
		FMissionStage S0 = Stage(TEXT("Alongside"), FString::Printf(TEXT("The %s has her hands full with %s."), *Q.ShipName, *Q.MissionTitle));
		switch (Q.TheirKind)
		{
		case EMissionKind::Survey: S0.Options.Add(Opt(TEXT("Put the science watch on it with hers"), S::Science, 45.f, D::Science, TEXT("Contact.Friendly"), TEXT(""), TEXT("Two ships' sensors finish the chart in half the time."), TEXT("Our data does not match hers and costs her a day."), -1, -1, false, 0.f, 60)); break;
		case EMissionKind::Diplomacy: S0.Options.Add(Opt(TEXT("Sit in on the talks"), S::Diplomacy, 50.f, D::Command, TEXT("Contact.Friendly"), TEXT("Parley.Failed"), TEXT("A second captain at the table changes the room."), TEXT("Two captains at the table and the other side plays them off each other."), -1, -1, false, 0.f)); break;
		case EMissionKind::Medical: S0.Options.Add(Opt(TEXT("Send doctors across"), S::Medicine, 50.f, D::Medical, TEXT("Contact.Friendly"), TEXT(""), TEXT("Two sickbays' worth of hands; the colony is through the worst."), TEXT("Our doctors are a day behind hers and little use."), -1, -1, false, 0.1f)); break;
		case EMissionKind::Patrol: S0.Options.Add(Opt(TEXT("Sweep the system together"), S::Tactical, 45.f, D::Tactical, TEXT("Contact.Friendly"), TEXT(""), TEXT("Two ships sweep what one could not; the flag is well shown."), TEXT("We get in each other's way."), -1, -1, false, 0.f)); break;
		case EMissionKind::Rescue: S0.Options.Add(Opt(TEXT("Take a share of the survivors"), S::Operations, 48.f, D::Operations, TEXT("Rescue"), TEXT("Loss.Civilians"), TEXT("Her sickbay and ours between them have room for everyone."), TEXT("A transporter fault on our side loses time she did not have."), -1, -1, false, 0.1f)); break;
		default: S0.Options.Add(Opt(TEXT("Transfer stores across"), S::Operations, 40.f, D::Operations, TEXT("Contact.Friendly"), TEXT(""), TEXT("Our stores make up what she was short of."), TEXT("A pad fault spoils half of it."), -1, -1, false, 0.f)); break;
		}
		S0.Options.Add(Opt(TEXT("Hail and exchange officers for the day"), S::Command, 40.f, D::Command, TEXT("Contact.Friendly"), TEXT(""), TEXT("Officers dine across; the work goes on with two ships' worth of ideas."), TEXT("A pleasant evening, and nothing done."), -1, -1, false, 0.f));
		M.Stages = { S0 };
		if (UFleetSubsystem* F = Fleet()) { F->SetAssistMission(Q.ShipName, M.Id); }
	}
	Missions.Add(M);
	if (Q.bSupport) { Report(FString::Printf(TEXT("%s's call for support is on the mission board, Captain; she has a day."), *Q.ShipName), FLinearColor(1.f, 0.85f, 0.5f), ECrewDepartment::Operations); }
	else { Report(FString::Printf(TEXT("The %s is at work close by (%s); the board has a way to lend a hand."), *Q.ShipName, *Q.MissionTitle), FLinearColor(0.75f, 0.9f, 1.f), ECrewDepartment::Operations); }
	Dirty();
}

void UMissionSubsystem::OfferAssists()
{
	UFleetSubsystem* F = Fleet();
	if (!F) { return; }
	for (const FFleetShip* S : F->Nearby())
	{
		if (!F->WantsAssist(*S)) { continue; }
		FFleetRequest Q; Q.ShipName = S->Name; Q.bSupport = false; Q.MissionTitle = S->Mission.Title; Q.TheirKind = S->Mission.Kind; Q.HoursLeft = S->Mission.HoursLeft;
		IssueFleetMission(Q);
	}
}

void UMissionSubsystem::TooFarGone(FMission& M)
{
	Close(M, EMissionState::Expired, TEXT("no help could come"));
	Report(M.Title + TEXT(": it is too late, Captain. Nobody holds it against us: they know what state we are in."), FLinearColor(1.f, 0.6f, 0.5f), ECrewDepartment::Command, EReportGrade::Warning);
}

void UMissionSubsystem::FleetWorkOver(int32 MissionId, bool bTheirSuccess)
{
	for (FMission& M : Missions)
	{
		if (M.Id != MissionId || !M.IsOpen()) { continue; }
		if (M.Kind == EMissionKind::Assist) { Close(M, EMissionState::Expired, bTheirSuccess ? TEXT("they finished without us") : TEXT("their work came to nothing before we lent a hand")); }
		else if (IsExcused(M.Id)) { TooFarGone(M); }
		else { Close(M, EMissionState::Failed, TEXT("the ship could not wait")); Think(M, -(M.Standing / 2)); ++Failed; Report(FString::Printf(TEXT("%s: too late; she has given up waiting for us."), *M.Title), FLinearColor(1.f, 0.6f, 0.5f)); }
	}
}

void UMissionSubsystem::FleetWithdraw(int32 MissionId, const FString& Why)
{
	for (FMission& M : Missions)
	{
		if (M.Id != MissionId || !M.IsOpen()) { continue; }
		Close(M, EMissionState::Expired, Why);
		Report(FString::Printf(TEXT("%s: withdrawn; %s."), *M.Title, *Why), FLinearColor(0.75f, 0.9f, 1.f), ECrewDepartment::Operations);
	}
}

int32 UMissionSubsystem::DevSpawn(EMissionKind Kind, EMissionSource Source) { return DevSpawnAt(Kind, Source, FString(), FString()); }

int32 UMissionSubsystem::DevSpawnAt(EMissionKind Kind, EMissionSource Source, const FString& Target, const FString& Site)
{
	FRandomStream R(Rng.RandRange(1, 1 << 20));
	if (Kind == EMissionKind::Support || Kind == EMissionKind::Assist) { return -2; }   // the fleet raises these (ship fleet trouble / mission)
	ForcedTarget = Target; ForcedSite = Site;
	FMission M = MakeMission(Kind, Source, R);
	ForcedTarget.Empty(); ForcedSite.Empty();
	if (M.Id < 0) { return -1; }
	if (M.TargetKind == EMissionTarget::Vessel && Source != EMissionSource::Event) { return -2; }   // its hull only exists as an encounter
	if (Source == EMissionSource::Event)
	{
		M.State = EMissionState::Active; if (Kind != EMissionKind::Impact) { M.DeadlineStardate = Stardate() + SlonkEveryday::HoursFor(M.Kind, M.Telling) / 24.0; }
		if (Kind == EMissionKind::Inquest || Kind == EMissionKind::Sentry) { M.ComeDays = DaysToCome(M); M.DeadlineStardate = Stardate() + M.ComeDays; }
		if (Kind == EMissionKind::Ark) { M.ComeDays = 0.0; M.DeadlineStardate = Stardate() + SlonkArk::DaysToFind; }
		if (Kind == EMissionKind::Hand) { M.ComeDays = SlonkHand::DaysToSale; M.DeadlineStardate = Stardate() + M.ComeDays; }
		M.Log.Add(FString::Printf(TEXT("%.1f  %s"), Stardate(), *M.Brief));
	}
	else
	{
		M.State = EMissionState::Offered;
		if (Source == EMissionSource::Starfleet) { FStarfleetMessage Msg; Msg.Stardate = Stardate(); Msg.From = M.From; Msg.Subject = M.Title; Msg.MissionId = M.Id; Msg.Text = M.Brief; Inbox.Add(Msg); }
		else { M.PostedAt = Last.StationName.IsEmpty() ? TEXT("the board") : Last.StationName; }
	}
	Place(M);
	Missions.Add(M);
	Dirty();
	return M.Id;
}

// ---- the captain ----

bool UMissionSubsystem::Accept(int32 Id, FString& OutReply)
{
	for (FMission& M : Missions)
	{
		if (M.Id != Id) { continue; }
		if (M.State != EMissionState::Offered) { OutReply = FString::Printf(TEXT("%s is %s"), *M.Title, *StateName(M.State).ToLower()); return false; }
		M.State = EMissionState::Active; M.Marks.Remove(TEXT("Warned"));   // (that was of the offer)
		if (M.Kind == EMissionKind::TimeLoop) { BeginPass(M); }
		if (M.Kind == EMissionKind::Leviathan) { BeginPass(M); SpawnLeviathan(M); HelmStop = EHelmStop::Rote; }
		if (M.Kind == EMissionKind::GlassWorld) { BeginPass(M); SpawnGlass(M); HelmStop = EHelmStop::All; }
		if (M.Kind == EMissionKind::LostBoat) { BeginPass(M); SpawnBoat(M); HelmStop = EHelmStop::Rote; }
		if (M.Kind == EMissionKind::Assize) { BeginPass(M); SpawnBench(M); HelmStop = EHelmStop::All; }
		if (M.Kind == EMissionKind::StarStorm) { BeginPass(M); KeepStorms(); }
		M.Log.Add(FString::Printf(TEXT("%.1f  Accepted%s."), Stardate(), M.Source == EMissionSource::Starbase ? *(TEXT(" at ") + M.PostedAt) : TEXT("")));
		for (FStarfleetMessage& Msg : Inbox) { if (Msg.MissionId == Id) { Msg.bRead = true; } }
		// (Where it begins, which for some is a starbase and not the place it is all about.)
		OutReply = FString::Printf(TEXT("%s accepted%s"), *M.Title, TargetKindOf(M) == EMissionTarget::None || TargetNameOf(M).IsEmpty() || IsAtTarget(M) ? TEXT("") : *FString::Printf(TEXT("; make for %s%s"), *TargetNameOf(M), TargetNameOf(M) != M.TargetName && !M.TargetName.IsEmpty() ? *FString::Printf(TEXT(" first, and then for %s"), *M.TargetName) : TEXT("")));
		Dirty();
		return true;
	}
	OutReply = TEXT("No such mission"); return false;
}

FString UMissionSubsystem::WhyNotDrop(const FMission& M) const
{
	if (M.State != EMissionState::Active) { return FString(); }
	switch (M.Kind)
	{
	case EMissionKind::TimeLoop: return TEXT("There is nowhere to leave it for: the fold is all round the ship");
	case EMissionKind::Leviathan: return FString(IsDriveCold() ? TEXT("It is alongside, and the core is cold: there is no leaving it at warp until she is lit") : TEXT("It is alongside: take her to warp, or down into a world's air, and it is left astern"));
	case EMissionKind::GlassWorld: return FString(IsDriveCold() ? TEXT("It stands where it is: leave them to it by the order on the board (the core is cold, and she will not go to warp)") : TEXT("It stands where it is: leave them to it by the order on the board, or take her to warp"));
	case EMissionKind::LostBoat: return FString(IsDriveCold() ? TEXT("It goes where the ship goes, and the core is cold: there is no getting clear of it until she is lit") : TEXT("It goes where the ship goes: take her clear of it by the order on the board, or at warp"));
	case EMissionKind::Assize: return TEXT("It has the ship, and does not rise till it has judged her: its sentence can be taken unheard, by the order on the board");
	case EMissionKind::StarStorm: return TEXT("It is coming whether we watch or not: stand off and let it come by the order on the board, or go where you were going, and it will be known how it went");
	default: return FString();
	}
}

const FMission* UMissionSubsystem::Unseen() const
{
	const FMission* New = nullptr; for (const FMission& M : Missions) { if (M.IsOpen() && M.Id > SeenTo && (!New || M.Id > New->Id)) { New = &M; } }
	return New;
}

bool UMissionSubsystem::IsExcused(int32 Id) const
{
	const FMission* M = Find(Id); if (!M) { return false; }
	// (Mended with hours left, she could still go to somebody who is in the same system, and not to another star.)
	const UFleetSubsystem* F = Last.bCrippled ? nullptr : Fleet(); const FFleetShip* Her = F ? F->Find(M->TargetName) : nullptr;
	return (Last.bCrippled || (M->Marks.Contains(TEXT("Beaten")) && !(Her && Her->SystemName == Last.SystemName))) && M->IsOpen() && M->Source == EMissionSource::Fleet && !IsAtTarget(*M);
}

int32 UMissionSubsystem::LeftToIt(const FMission& M, bool bDropped)
{
	if (M.Source != EMissionSource::Event) { return 0; }
	if (M.Kind == EMissionKind::Rescue) { return M.Telling >= 0 && M.Stage > 0 ? 0 : M.Standing / 3; }   // (who is aboard already is not left to anything)
	const FMissionOption* O = bDropped ? LettingGo(M) : nullptr; return O ? FMath::Max(-Comes(M, *O, true), 0) : 0;
}

const FMissionOption* UMissionSubsystem::LettingGo(const FMission& M)
{
	if (M.Telling < 0 || M.Source != EMissionSource::Event || M.Stage != 0 || M.Stages.Num() == 0) { return nullptr; }
	return M.Stages[0].Options.FindByPredicate([](const FMissionOption& O) { return O.bLetGo; });
}

void UMissionSubsystem::LetBe(FMission& M, EMissionState As, const FString& Why)
{
	// (To drop it is to let it go, and comes to the same. To give no order at all is not to have given a bad one; but the same people think the same of
	// it, and as much is heard of it after.)
	const int32 Loss = LeftToIt(M, As == EMissionState::Abandoned); const bool bCall = M.Kind == EMissionKind::Rescue && M.Stage == 0; FName Tag = bCall ? FName(TEXT("Loss.Civilians")) : FName();
	bool bApart = false; if (const FMissionOption* O = LettingGo(M)) { bApart = O->bApart; Tag = O->SuccessTag; M.Exit = O->Exit; HearOf(M, O->Theirs); }
	Close(M, As, Why); if (Loss > 0) { Think(M, -Loss); }
	if (UCrewRosterSubsystem* R = Tag.IsNone() ? nullptr : Roster()) { FCrewExperience E; E.Tag = Tag; E.Intensity = bCall ? 0.7f : 0.6f; E.Place = M.TargetName; E.Group = bApart ? FName() : M.Group; E.Text = M.Title + (As == EMissionState::Expired ? TEXT(" left undone") : TEXT(" abandoned")); E.bCaptainsChoice = true; R->Experience(E); }
	ComesLater(M);
}

void UMissionSubsystem::ComesLater(FMission& M)
{
	const SlonkEveryday::FLater* L = M.Telling >= 0 ? SlonkEveryday::Later(M) : nullptr; if (!L) { return; }
	M.HoursLeft = L->Days * 24.0 * Rng.FRandRange(0.85, 1.15); M.FollowAtHours = Hours() + M.HoursLeft; Dirty();
}

FString UMissionSubsystem::DropText(const FMission& M) const
{
	if (M.Kind == EMissionKind::Impact)
	{
		// (It is on its way whether anybody has it in hand or not.)
		return FString::Printf(TEXT("The rock comes all the same. %sIf it lands, that costs *%d* of Starfleet's regard, and everybody will know that we left it."), M.State == EMissionState::Active && M.Source != EMissionSource::Event ? *FString::Printf(TEXT("Dropping it costs *%d* of Starfleet's regard now. "), M.Standing / 2) : TEXT(""), M.FailLoss >= 0 ? M.FailLoss : M.Standing / 2);
	}
	if (M.Source == EMissionSource::Fleet && IsExcused(M.Id)) { return Last.bCrippled ? TEXT("We are in no state to go to her, and she knows it. Nobody will hold it against us.") : TEXT("We were in no state to go to her while there was time, and she knows it. Nobody will hold it against us."); }
	if (M.Kind == EMissionKind::Support) { return FString::Printf(TEXT("One of the fleet's own asked for us. Leaving her to it costs *%d* of Starfleet's regard, and she will remember it."), M.Standing / 2); }
	if (M.State == EMissionState::Offered) { return M.Source == EMissionSource::Starfleet ? TEXT("It has not been taken on: saying no now costs nothing. Left unanswered, it is noted.") : TEXT("It has not been taken on: saying no costs nothing."); }
	if ((M.Kind == EMissionKind::Inquest && InquestBegun(M)) || (M.Kind == EMissionKind::Hand && M.Stage > 0) || (M.Kind == EMissionKind::Ark && M.Stage > 0)) { return TEXT("What has been found is left as it is, and it will be known that we did so."); }
	if (M.Kind == EMissionKind::Sentry) { return TEXT("There are people under it who called. They are left to it, and it will be known that we did so."); }
	if (const int32 Loss = LeftToIt(M); Loss > 0) { return FString::Printf(TEXT("%s costs *%d* of Starfleet's regard, and the crew will know."), M.Kind == EMissionKind::Rescue ? TEXT("They called for help, and we heard them. To leave them to it") : TEXT("Nobody ordered it, but we have seen what it is. To leave it at that"), Loss); }
	if (M.Telling >= 0 && M.Source == EMissionSource::Event && M.Stage > 0) { return TEXT("What has been done is done. It ends there, and Starfleet's regard stays as it is."); }
	if (M.Telling >= 0 && M.Source == EMissionSource::Event) { const FMissionOption* O = LettingGo(M); return FString(TEXT("Nobody ordered it, so Starfleet will not hold it against the ship.")) + (O && !O->SuccessTag.IsNone() ? TEXT(" The crew will know that it was left.") : TEXT("")); }
	if (M.Source == EMissionSource::Event) { return TEXT("Nobody ordered it, so Starfleet will not hold it against the ship. The crew will know that it was left."); }
	return FString::Printf(TEXT("It was taken on, and dropping it costs *%d* of Starfleet's regard. The crew will know."), M.Standing / 2);
}

FString UMissionSubsystem::SayHours(double H)
{
	const int32 N = FMath::FloorToInt32(FMath::Max(H, 0.0) + 0.01);
	if (N < 1) { return TEXT("less than an hour"); }
	if (N < 36) { return GlassHours(N); }
	const int32 Days = N / 24, Over = N % 24;
	const FString D = Days == 1 ? FString(TEXT("1 day")) : FString::Printf(TEXT("%d days"), Days);
	return Over == 0 || Days >= 5 ? D : D + TEXT(" ") + (Over == 1 ? FString(TEXT("1 hour")) : FString::Printf(TEXT("%d hours"), Over));
}

double UMissionSubsystem::HoursToDo(const FMission& M) const { return FMath::Max((M.DeadlineStardate - Stardate()) * 24.0, 0.0); }

bool UMissionSubsystem::Abandon(int32 Id, FString& OutReply)
{
	for (FMission& M : Missions)
	{
		if (M.Id != Id) { continue; }
		if (!M.IsOpen()) { OutReply = FString::Printf(TEXT("%s is already %s"), *M.Title, *StateName(M.State).ToLower()); return false; }
		if (const FString Why = WhyNotDrop(M); !Why.IsEmpty()) { OutReply = Why; return false; }
		// (Gone to, and left with nothing done about it: the salvager has it, as if the ship had gone away.)
		if (M.Kind == EMissionKind::Inquest && M.State == EMissionState::Active && InquestBegun(M))
		{
			StripInquest(M);
			OutReply = FString::Printf(TEXT("It is left to the %s"), *M.Astern); return true;
		}
		// (People have called, and nobody is coming: they lift by themselves, whatever they show it.)
		if (M.Kind == EMissionKind::Sentry && M.State == EMissionState::Active) { LeaveSentry(M); OutReply = SlonkSentry::Taken(M.Gauges).bUp ? TEXT("It is left as it was") : TEXT("They are left to it"); return true; }
		if (M.Kind == EMissionKind::Ark && M.State == EMissionState::Active && M.Stage > 0) { LeaveArk(M); OutReply = TEXT("They are left where they are"); return true; }
		// (It is known who it was, or what; and nothing is settled: somebody else will have to see to it.)
		if (M.Kind == EMissionKind::Hand && M.State == EMissionState::Active && M.Stage > 0) { FHandCase C = SlonkHand::Taken(M.Gauges); C.Fate = EHandFate::Left; SlonkHand::Keep(C, M.Gauges); EndHand(M); ActSaid.Empty(); OutReply = C.Cause == EBurnedBy::Taken ? TEXT("Nothing is done about it") : TEXT("It is left for somebody else to settle"); return true; }
		if (M.Telling >= 0 && M.Source == EMissionSource::Event && M.State == EMissionState::Active) { LetBe(M, EMissionState::Abandoned, TEXT("by the captain's decision")); OutReply = FString::Printf(TEXT("%s abandoned"), *M.Title); return true; }
		const bool bWasActive = M.State == EMissionState::Active, bExcused = IsExcused(M.Id);
		Close(M, EMissionState::Abandoned, TEXT("by the captain's decision"));
		if (bWasActive && M.Source != EMissionSource::Event && !bExcused) { Think(M, -(M.Standing / 2)); ++Failed; }
		if (const int32 Loss = bWasActive ? LeftToIt(M) : 0; Loss > 0) { Think(M, -Loss); }   // (a call from before there were several ways to tell one)
		// She is told no help is coming and goes on alone with the day she has left; only its end counts as no help came.
		if (M.Kind == EMissionKind::Support) { if (UFleetSubsystem* F = Fleet()) { F->SupportDeclined(M.TargetName, bExcused); } }
		if (M.Kind == EMissionKind::Assist) { if (UFleetSubsystem* F = Fleet()) { F->SetAssistMission(M.TargetName, -1); } }
		if (bWasActive && !bExcused) { if (UCrewRosterSubsystem* R = Roster()) { FCrewExperience E; E.Tag = M.Kind == EMissionKind::Rescue || M.Kind == EMissionKind::Medical ? TEXT("Loss.Civilians") : TEXT("Order.Refused"); E.Intensity = M.Kind == EMissionKind::Rescue ? 0.7f : 0.3f; E.Place = M.TargetName; E.Group = M.Group; E.Text = FString::Printf(TEXT("%s abandoned"), *M.Title); E.bCaptainsChoice = true; R->Experience(E); } }
		OutReply = FString::Printf(TEXT("%s abandoned"), *M.Title);
		return true;
	}
	OutReply = TEXT("No such mission"); return false;
}

bool UMissionSubsystem::SetParty(int32 Id, const TArray<int32>& Ids, FString& OutReply)
{
	for (FMission& M : Missions)
	{
		if (M.Id != Id) { continue; }
		M.Party = Ids; Dirty();
		if (M.Kind == EMissionKind::GlassWorld && M.IsOpen()) { RefreshGlass(M); }   // (the board says who would go)
		OutReply = FString::Printf(TEXT("%d named for %s"), Ids.Num(), *M.Title); return true;
	}
	OutReply = TEXT("No such mission"); return false;
}

EMissionTarget UMissionSubsystem::TargetKindOf(const FMission& M) const
{
	const FMissionStage* St = M.Current();
	return St && St->bOwnTarget ? St->TargetKind : M.TargetKind;
}

FString UMissionSubsystem::TargetNameOf(const FMission& M) const
{
	const FMissionStage* St = M.Current();
	if (St && St->bOwnTarget) { return St->TargetKind == EMissionTarget::Station && St->TargetName.IsEmpty() ? TEXT("a starbase") : St->TargetName; }
	return M.TargetName;
}

bool UMissionSubsystem::IsAtTarget(const FMission& M) const
{
	const FMissionStage* St = M.Current();
	const bool bOwn = St && St->bOwnTarget;
	const EMissionTarget K = bOwn ? St->TargetKind : M.TargetKind;
	const FString& N = bOwn ? St->TargetName : M.TargetName;
	switch (K)
	{
	case EMissionTarget::None: return true;
	case EMissionTarget::System: return Last.SystemName == N;
	case EMissionTarget::Station: if (N.IsEmpty()) { return Last.bAlongside; } break;
	default: break;
	}
	for (const FString& Near : Last.Nearby) { if (Near == N) { return true; } }
	return false;
}

TArray<int32> UMissionSubsystem::PartyFor(const FMission& M, const FMissionOption& O) const
{
	// The captain's named party, else the option's department: its head and second and the two best at the skill.
	UCrewRosterSubsystem* R = Roster();
	if (!R) { return {}; }
	TArray<int32> Out;
	for (int32 Id : M.Party) { const FCrewMember* C = R->Find(Id); if (C && C->IsFit() && C->IsAboard()) { Out.AddUnique(Id); } }
	if (M.Party.Num() > 0) { return Out; }   // the captain named them: nobody else goes in their place, even if none can
	if (const FCrewMember* H = R->Head(O.Party)) { if (H->IsFit()) { Out.Add(H->Id); } }
	if (const FCrewMember* S = R->Second(O.Party)) { if (S->IsFit()) { Out.Add(S->Id); } }
	TArray<TPair<float, int32>> Best;
	for (const FCrewMember& C : R->GetRoster()) { if (C.IsFit() && C.IsAboard() && !Out.Contains(C.Id)) { Best.Add({ C.Skill(O.Skill), C.Id }); } }
	Best.Sort([](const TPair<float, int32>& A, const TPair<float, int32>& B) { return A.Key > B.Key; });
	for (int32 i = 0; i < Best.Num() && Out.Num() < 4; ++i) { Out.Add(Best[i].Value); }
	return Out;
}

TArray<int32> UMissionSubsystem::WhoGoes(const FMission& M, const FMissionOption& O) const
{
	TArray<int32> Party = PartyFor(M, O);
	// (What is only an order given wants nobody in particular: a named party none of whom can stand does not stop it.)
	if (Party.Num() == 0 && O.bSure && M.Party.Num() > 0 && O.Does != FName(TEXT("Officer"))) { FMission Anybody; Anybody.Id = M.Id; Party = PartyFor(Anybody, O); }
	if (O.Does == FName(TEXT("Officer")) && Party.Num() > 1) { Party.SetNum(1); }   // (one goes, and goes alone)
	return Party;
}

TArray<int32> UMissionSubsystem::WhoMight(const FMission& M, const FMissionOption& O, int32 Most) const
{
	TArray<int32> Out = WhoGoes(M, O);
	UCrewRosterSubsystem* R = Roster();
	if (!R) { return Out; }
	FMission Own; Own.Id = M.Id;
	for (int32 Id : PartyFor(Own, O)) { if (Out.Num() < Most) { Out.AddUnique(Id); } }   // (whom the department would send, when others are named)
	TArray<TPair<float, int32>> Best;
	for (const FCrewMember& C : R->GetRoster()) { if (C.IsFit() && C.IsAboard() && !Out.Contains(C.Id)) { Best.Add({ UCrewRosterSubsystem::Able(C, O.Skill, M.Group), C.Id }); } }
	Best.Sort([](const TPair<float, int32>& A, const TPair<float, int32>& B) { return A.Key != B.Key ? A.Key > B.Key : A.Value < B.Value; });
	for (int32 i = 0; i < Best.Num() && Out.Num() < Most; ++i) { Out.Add(Best[i].Value); }
	return Out;
}

TWeakObjectPtr<UMissionSubsystem> UMissionSubsystem::StandIn;

void UMissionSubsystem::NoteScan(const FString& Ship)
{
	for (FMission& M : Missions)
	{
		if (!M.IsOpen() || M.TargetName != Ship || !WantsScan(M) || IsScanned(M)) { continue; }
		M.Marks.Add(FName(TEXT("Scanned"))); M.Log.Add(FString::Printf(TEXT("%.1f  She has been scanned: whoever deals with her knows what to look for."), Stardate())); Dirty();
	}
}

float UMissionSubsystem::Odds(const FMission& M, const FMissionOption& O) const
{
	const UCrewRosterSubsystem* R = Roster();
	if (!R) { return 0.f; }
	const TArray<int32> Party = WhoGoes(M, O);
	if (Party.Num() == 0) { return 0.f; }
	// (Work already done carries without a check, as an order does: see Act.)
	return O.bSure || O.bNeedsSurvey || O.bNeedsWorks ? 1.f : R->Chance(O.Skill, O.Difficulty, Party, FromScan(M), M.Group, O.bBold);
}

int32 UMissionSubsystem::Comes(const FMission& M, const FMissionOption& O, bool bSuccess)
{
	if (!bSuccess && O.bFailEndsMission) { return -(M.FailLoss >= 0 ? M.FailLoss : M.Standing / 2); }
	// (What is not told from the everyday ones pays what it did, or a third of it where it was done badly.)
	if (M.Telling < 0 && O.Pays == 1.f) { return bSuccess ? M.Standing : M.Standing / 3; }
	return FMath::RoundToInt32(M.Standing * M.Worth * SlonkEveryday::Share(O, bSuccess));
}

int32 UMissionSubsystem::TrustAt(int32 Regard) { return Regard >= 60 ? 4 : Regard >= 20 ? 3 : Regard >= -10 ? 2 : Regard >= -40 ? 1 : 0; }

bool UMissionSubsystem::IsAskedAt(EMissionKind Kind, int32 Trust)
{
	switch (Kind)
	{
	case EMissionKind::Colony: case EMissionKind::Starbase: return Trust >= 4;
	case EMissionKind::Diplomacy: case EMissionKind::Outpost: return Trust >= 3;
	case EMissionKind::Medical: case EMissionKind::Explore: return Trust >= 2;
	case EMissionKind::Patrol: return Trust >= 1;
	default: return true;   // (a rock on its way to people is anybody's)
	}
}

bool UMissionSubsystem::IsGuess(const FMission& M, const FMissionOption& O)
{
	// By what all of them have, right or wrong: the one way out, that more than one of the options is said to be.
	const FMissionStage* St = M.Current();
	if (!St || O.Exit.IsNone()) { return false; }
	int32 N = 0; for (const FMissionOption& Each : St->Options) { if (Each.Exit == O.Exit) { ++N; } }
	return N > 1;
}

bool UMissionSubsystem::IsStanding(const FMission& M, const FMissionOption& O)
{
	if (M.Kind == EMissionKind::Assize) { return O.Does == FName(TEXT("Rests")); }
	if (M.Kind == EMissionKind::LostBoat) { for (int32 k = 0; k < SlonkBoat::OrderCount; ++k) { if (O.Does == BoatOrderName(k)) { return true; } } }
	if (M.Kind == EMissionKind::Sentry) { for (int32 k = 0; k < SlonkSentry::SignCount; ++k) { if (O.Does == SlonkSentry::OrderName((ESentrySign)k)) { return true; } } }
	return false;
}

FString UMissionSubsystem::StandsNow(const FMission& M, const FMissionOption& O)
{
	if (M.Kind == EMissionKind::Sentry) { for (int32 k = 0; k < SlonkSentry::SignCount; ++k) { if (O.Does == SlonkSentry::OrderName((ESentrySign)k)) { return SlonkSentry::NowText((ESentrySign)k, ((SlonkSentry::Taken(M.Gauges).Shown >> k) & 1) != 0); } } }
	return FString();
}

bool UMissionSubsystem::IsGiven(const FMission& M, const FMissionOption& O)
{
	if (M.Kind == EMissionKind::Assize) { return O.Does == FName(TEXT("Rests")) && SlonkAssize::Taken(M.Gauges).bRests; }
	if (M.Kind == EMissionKind::LostBoat) { const FBoatState S = SlonkBoat::Taken(M.Gauges); for (int32 k = 0; k < SlonkBoat::OrderCount; ++k) { if (O.Does == BoatOrderName(k)) { return SlonkBoat::Set(S.Orders, (EBoatOrder)k); } } }
	return false;
}

void UMissionSubsystem::Hurt(const FMission& M, const TArray<int32>& Party, float Risk)
{
	// A failure with risk: someone of the party is wounded, now and then killed, through the ship's medical model.
	if (Party.Num() == 0 || Rng.FRand() >= Risk) { return; }
	UCrewRosterSubsystem* R = Roster();
	AStarshipPawn* Ship = CrewedShip();
	if (!R || !Ship || !Ship->Systems) { return; }
	const int32 Id = Party[Rng.RandRange(0, Party.Num() - 1)];
	const FCrewMember* C = R->Find(Id);
	if (!C) { return; }
	const bool bKilled = Risk > 0.3f && Rng.FRand() < 0.25f;
	// (Where there is no place named, the mission's own name; a leviathan by its own, as the HUD has it.)
	const FString Where = !M.TargetName.IsEmpty() ? M.TargetName : M.Kind == EMissionKind::Leviathan && !M.Site.IsEmpty() ? M.Site : M.Title;
	if (!Ship->Systems->HurtCrewMember(Id, bKilled, Rng.FRand() < 0.35f, Where)) { return; }
	Report(FString::Printf(TEXT("%s %s on %s."), *C->Styled(), bKilled ? TEXT("was killed") : TEXT("is hurt"), *Where), FLinearColor(1.f, 0.5f, 0.4f), ECrewDepartment::Medical);
}

bool UMissionSubsystem::Act(int32 Id, int32 Option, FMissionOutcome& Out, FString& OutReply)
{
	FMission* MP = nullptr; for (FMission& M : Missions) { if (M.Id == Id) { MP = &M; } }
	if (!MP) { OutReply = TEXT("No such mission"); return false; }
	FMission& M = *MP;
	if (M.State != EMissionState::Active) { OutReply = FString::Printf(TEXT("%s is %s"), *M.Title, *StateName(M.State).ToLower()); return false; }
	const FMissionStage* St = M.Current();
	if (!St || !St->Options.IsValidIndex(Option)) { OutReply = TEXT("No such option"); return false; }
	if (St->bAtTarget && !IsAtTarget(M)) { const FString Where = TargetNameOf(M); OutReply = Where == TEXT("a starbase") ? FString(TEXT("It is done at a starbase; make for one first")) : FString::Printf(TEXT("%s is not in range; make for %s first"), *Where, *Where); return false; }
	if ((M.Kind == EMissionKind::Inquest || M.Kind == EMissionKind::Sentry) && !M.Marks.Contains(TEXT("Come"))) { OutReply = IsHeldInTime() ? TEXT("Nothing begun down there would outlast the loop") : TEXT("We have only now come to it"); return false; }
	if (M.Kind == EMissionKind::Ark && (IsHeldInTime() || (M.Stage > 0 && !M.Marks.Contains(TEXT("Come"))))) { OutReply = IsHeldInTime() ? TEXT("Nothing that was read or done in here would outlast the loop") : TEXT("We have only now come back to them"); return false; }
	if (M.Kind == EMissionKind::Hand && IsHeldInTime()) { OutReply = TEXT("Nothing that was read or done in here would outlast the loop"); return false; }
	UCrewRosterSubsystem* R = Roster();
	if (!R) { OutReply = TEXT("No crew"); return false; }
	const FMissionOption O = St->Options[Option];
	const bool bLeviathan = M.Kind == EMissionKind::Leviathan, bGlass = M.Kind == EMissionKind::GlassWorld, bBoat = M.Kind == EMissionKind::LostBoat, bCourt = M.Kind == EMissionKind::Assize, bStorm = M.Kind == EMissionKind::StarStorm, bInquest = M.Kind == EMissionKind::Inquest, bSentry = M.Kind == EMissionKind::Sentry, bArk = M.Kind == EMissionKind::Ark || M.Kind == EMissionKind::Hand;
	if (!M.Offers(O))
	{
		OutReply = bInquest ? (M.Learned(O) ? TEXT("That has been looked into: it is on the board") : TEXT("That cannot be done as things stand")) : bCourt ? TEXT("That has been heard: it is on the board") : bBoat ? TEXT("There is no more to be had that way: it is on the board") : bSentry || bArk ? (M.Learned(O) || M.Closed(O) ? TEXT("That is done already: it is on the board") : TEXT("That cannot be done as things stand")) : bGlass || bStorm ? TEXT("That is done already: it is on the board") : M.Learned(O) ? (bLeviathan ? TEXT("That is known already: it is on the board") : TEXT("That is known already: it is in the watch's report"))
			: M.Closed(O) ? (bLeviathan ? TEXT("That was given, and not wanted") : TEXT("That way is closed: it was tried, and refused"))
			: M.Done(O) ? TEXT("That is done already, this watch") : TEXT("Nobody aboard knows to try that yet");
		return false;
	}
	if (!HasHoursFor(M, O))
	{
		OutReply = M.Telling >= 0 ? FString::Printf(TEXT("There is not the time: it wants %s, and they have %s"), *GlassHours(FMath::RoundToInt(O.Hours)), *SayHours((M.DeadlineStardate - Stardate()) * 24.0))
			: bInquest ? FString::Printf(TEXT("There is not the time: it wants %s, and the %s is %s"), *GlassHours(FMath::RoundToInt(O.Hours)), *M.Astern, M.Marks.Contains(TEXT("Here")) ? TEXT("here") : PassHoursLeft(M) < 0.99 ? TEXT("less than one off") : *(GlassHours(FMath::FloorToInt(PassHoursLeft(M) + 0.01)) + TEXT(" off")))
			: bCourt ? FString(O.Does == FName(TEXT("Rests")) ? TEXT("The next is the last: she is judged by it, whatever she says") : TEXT("There is one sitting left, and it is for a deed"))
			: bStorm ? FString::Printf(TEXT("There is not the time: it wants %s, and the storm is there in %s"), *GlassHours(FMath::RoundToInt(O.Hours)), PassHoursLeft(M) < 0.99 ? TEXT("less than one") : *GlassHours(FMath::FloorToInt(PassHoursLeft(M) + 0.01)))
			: bSentry ? FString::Printf(TEXT("There is not the time: it wants %s, and their boat has %s in its cells"), *GlassHours(FMath::RoundToInt(O.Hours)), PassHoursLeft(M) < 0.99 ? TEXT("nothing") : *GlassHours(FMath::FloorToInt(PassHoursLeft(M) + 0.01)))
			: bBoat ? FString(TEXT("There is no time for it: the hour is come. There is time for orders, and for nothing else")) : bLeviathan ? FString::Printf(TEXT("There is not the time: it wants %s, and it is against the hull %s"), O.Hours < 1.5f ? TEXT("an hour's work") : *FString::Printf(TEXT("%.0f hours' work"), O.Hours),
				PassHoursLeft(M) < 0.5 ? TEXT("now") : *FString::Printf(TEXT("in %.0f"), PassHoursLeft(M)))
			: FString::Printf(TEXT("There is not the time left in this watch: it wants %.0f hours, and the fold closes in %.1f"), O.Hours, PassHoursLeft(M));
		return false;
	}
	if (O.bNeedsSurvey)
	{
		const UScienceLogSubsystem* L = GetGameInstance() ? GetGameInstance()->GetSubsystem<UScienceLogSubsystem>() : nullptr;
		const UExplorationSubsystem* X = Exploration();
		const FCatalogueEntry* E = X ? X->Find(M.TargetName) : nullptr;
		const bool bSurveyed = (E && E->State == EChartState::Surveyed) || (L && L->IsSystemSurveyed(M.TargetName));
		if (!bSurveyed) { OutReply = FString::Printf(TEXT("The survey of %s is not complete: the star is to be scanned, and every world of it"), *M.TargetName); return false; }
	}
	if (bBoat)
	{
		// (An order is a word and takes no time, given or taken back; and a page is not read twice, nor one that is known.)
		for (int32 k = 0; k < SlonkBoat::OrderCount; ++k) { if (O.Does == BoatOrderName(k)) { BoatOrder(M, k, Out); OutReply = Out.Text; return true; } }
		const FBoatState B = SlonkBoat::Taken(M.Gauges);
		if (O.Does == FName(TEXT("Page")) && B.Clean == B.Orders + 1) { OutReply = TEXT("It has been read, Captain: by these orders she comes through"); return false; }
		if (O.Does == FName(TEXT("Page")) && SlonkBoat::KnownLost(SlonkBoat::Hour(M.Secret), B.Orders, B.Known)) { OutReply = TEXT("There is no need to read it: she is lost by these orders, by what is on the board already"); return false; }
		if (O.Does == FName(TEXT("Leave")) && IsDriveCold()) { OutReply = TEXT("The core is cold, Captain: she cannot be got clear of it"); return false; }
		if (O.Does == FName(TEXT("AskSelf"))) { const FCrewMember* Young = R->Find(B.Officer); if (!Young || !Young->IsAboard() || !Young->IsFit()) { OutReply = FString::Printf(TEXT("%s is in no case to sit down with anybody"), *M.Site); return false; } }
	}
	if (bSentry)
	{
		// (What it is to be shown is a word too, and costs nothing till something shows it.)
		for (int32 k = 0; k < SlonkSentry::SignCount; ++k) { if (O.Does == SlonkSentry::OrderName((ESentrySign)k)) { SentryOrder(M, k, Out); OutReply = Out.Text; return true; } }
		const FSentryState Now = SlonkSentry::Taken(M.Gauges);
		if (O.Does == FName(TEXT("Probe")) && SlonkSentry::IsSpent(Now, Now.Shown)) { OutReply = TEXT("It has been shown that already, Captain, and what it did is on the board"); return false; }
		if (O.Does == FName(TEXT("Meet")) && Now.Seen.ContainsByPredicate([&Now](const FSentryTrial& T) { return T.Who == FSentryTrial::Came && T.Shown == Now.Shown; })) { OutReply = TEXT("We have been up to it showing that, Captain, and it fired"); return false; }
		static const FName FromAbove[] = { TEXT("Probe"), TEXT("Meet"), TEXT("Fire"), TEXT("Mark"), TEXT("TellNone"), TEXT("TellDone") };
		if (!Last.bClearSpace) { for (const FName& Each : FromAbove) { if (O.Does == Each) { OutReply = TEXT("Not from down here, Captain: she would have to go up past it first"); return false; } } }
	}
	if (bCourt)
	{
		// (Whether she rests on the next is a word, given or taken back.)
		if (O.Does == FName(TEXT("Rests")))
		{
			FAssizeState A = SlonkAssize::Taken(M.Gauges); A.bRests = !A.bRests; SlonkAssize::Keep(A, M.Gauges); RefreshAssize(M);
			Out.bSuccess = true; Out.bMissionOver = false; Out.CheckSummary = TEXT("So ordered"); Out.Text = A.bRests ? TEXT("She rests her case on the next that is put.") : TEXT("The next is put to be heard, and no more.");
			OutReply = Out.Text; Dirty(); return true;
		}
		if (O.Does == FName(TEXT("Judge")) && AssizeJudge(M) < 0) { OutReply = TEXT("There is nobody it would take: no head of a department, and nobody who is not fit"); return false; }
	}
	if (O.Does == FName(TEXT("Lamp")) && IsDriveCold()) { OutReply = TEXT("The core is cold, Captain: there is nothing in it to give them"); return false; }
	TArray<int32> Party = WhoGoes(M, O);
	if (Party.Num() == 0) { OutReply = M.Party.Num() > 0 ? TEXT("None of those named is fit and aboard: name somebody else") : TEXT("Nobody fit to send"); return false; }
	if (O.bNeedsWorks)
	{
		const UFrontierSubsystem* F = Frontier();
		const double Left = F ? F->WorksHoursLeft(M.TargetName) : 0.0;
		if (!F || !F->Find(M.TargetName, ESettlementKind::Starbase)) { OutReply = TEXT("No keel has been laid"); return false; }
		if (Left > 0.0) { OutReply = FString::Printf(TEXT("The works need another %.0f hours of ship's time"), FMath::Max(Left, 1.0)); return false; }
	}
	// The work already done is not rolled for: a survey on file, a station built, carry without a check.
	FCrewCheck C;
	if (O.bNeedsSurvey || O.bNeedsWorks) { C.bSuccess = true; C.Margin = 100.f; C.BestId = Party[0]; C.Summary = O.bNeedsSurvey ? TEXT("the survey on file") : TEXT("the works complete"); }
	// (A wrong guess is wrong whoever makes it; and what is only an order given is carried as given.)
	else if (O.bWrong) { C.bSuccess = false; C.Margin = -100.f; C.BestId = Party[0]; C.Summary = bLeviathan ? TEXT("Done as ordered. It was not what it wanted") : TEXT("Sent true, and in time. It was not the answer"); }
	else if (O.bSure) { C.bSuccess = true; C.Margin = 100.f; C.BestId = Party[0]; C.Summary = TEXT("Done as ordered"); }
	else { C = R->Check(O.Skill, O.Difficulty, Party, FromScan(M), M.Group, O.bBold); }
	ActLead = Party[0]; ActSaid.Empty();
	Out.bSuccess = C.bSuccess; Out.CheckSummary = C.Summary; Out.Text = C.bSuccess ? O.SuccessText : O.FailText;
	M.Log.Add(FString::Printf(TEXT("%.1f  %s: %s %s"), Stardate(), *St->Title, *O.Text, C.bSuccess ? TEXT("- carried.") : TEXT("- failed.")));
	M.Log.Add(FString::Printf(TEXT("      %s"), *Out.Text));
	// The crew live it.
	const FName Tag = C.bSuccess ? O.SuccessTag : O.FailTag;
	if (!Tag.IsNone())
	{
		FCrewExperience E; E.Tag = Tag; E.Intensity = C.bSuccess ? 0.6f : 0.7f; E.Involved = Party; E.Group = O.bApart ? FName() : M.Group; E.Place = M.TargetName; E.bCaptainsChoice = true;
		E.Text = FString::Printf(TEXT("%s: %s"), *M.Title, *Out.Text);
		R->Experience(E);
	}
	HearOf(M, C.bSuccess ? O.Theirs : O.TheirsIfNot);
	if (TWeakObjectPtr<ASpaceVessel> Her; O.bEndsHer && EventHulls.RemoveAndCopyValue(M.Id, Her)) { if (AProceduralStarship* Hull = Cast<AProceduralStarship>(Her.Get())) { Hull->bReading = true; Hull->FailContainment(); } }   // (and it is no news to anybody)
	if (!C.bSuccess) { Hurt(M, Party, O.Risk * (!O.SaferWhenReady.IsNone() && M.Readied.Contains(O.SaferWhenReady) ? 0.33f : 1.f)); }
	// The hours it took are lived, carried or not: the stardate moves, and a pass has that much less of itself.
	if (O.Hours > 0.f) { R->LiveHours(FMath::RoundToInt(O.Hours)); M.HoursLeft = FMath::Max(M.HoursLeft - O.Hours, 0.0); }
	// A wrong guess can be a blow to the ship, the less for her being rigged for one (her own model of a blow with
	// no place to it: something breaks, and people are hurt).
	if (!C.bSuccess && O.bWrong && O.WrongBlow > 0.f)
	{
		if (AStarshipPawn* Struck = CrewedShip()) { if (Struck->Systems) { const float Blow = O.WrongBlow * (!O.SaferWhenReady.IsNone() && M.Readied.Contains(O.SaferWhenReady) ? 0.33f : 1.f); Struck->Systems->OnHit(Blow, Blow); } }
	}
	// What the mission learns it keeps (and is not offered again, so its science is earned the once); what it makes
	// ready lasts the pass; and a failure can teach too, or cost every pass after it.
	if (C.bSuccess && O.Science > 0) { M.ScienceEarned += O.Science; }
	if (C.bSuccess && !O.GivesMark.IsNone()) { M.Marks.AddUnique(O.GivesMark); }
	if (C.bSuccess && !O.MakesReady.IsNone()) { M.Readied.AddUnique(O.MakesReady); }
	if (!C.bSuccess && !O.FailGivesMark.IsNone()) { M.Marks.AddUnique(O.FailGivesMark); }
	if (!C.bSuccess && O.FailShortensPass > 0.f) { M.PassHours = FMath::Max(3.0, M.PassHours - O.FailShortensPass); }
	// A loop in time: the outcome may end the pass, and so do its hours, spent, unless this was the way out; then
	// the watch begins again.
	if (M.Kind == EMissionKind::TimeLoop)
	{
		const bool bWayOut = (C.bSuccess ? O.NextOnSuccess : O.NextOnFail) < 0;
		const bool bEndsPass = C.bSuccess ? O.bSuccessEndsPass : O.bFailEndsPass;
		if (bEndsPass || (!bWayOut && PassHoursLeft(M) <= 1.0e-3))
		{
			ComeRound(M, bEndsPass ? FString() : FString(TEXT("The watch's hours are spent.")));
			Out.bMissionOver = !M.IsOpen(); OutReply = Out.Text;   // (the twelfth pass is the last: ComeRound)
			Dirty();
			return true;
		}
		if (M.Stages.Num() > 0) { M.Stages[0].Text = LoopWatchText(M); }
	}
	// Onward, or the end.
	const int32 Next = C.bSuccess ? O.NextOnSuccess : O.NextOnFail;
	if (Next >= 0 && M.Stages.IsValidIndex(Next)) { if (M.Telling >= 0) { M.Worth *= SlonkEveryday::Share(O, C.bSuccess); } M.Stage = Next; Out.bMissionOver = false;
		if (M.Telling >= 0) { M.DeadlineStardate = FMath::Max(M.DeadlineStardate, Stardate() + 6.0 / 24.0); }   // (what was begun in time may be seen through)
		AfterOption(M, O, C.bSuccess, false, true); Out.bMissionOver = !M.IsOpen(); if (!ActSaid.IsEmpty()) { Out.Text += TEXT(" ") + ActSaid; ActSaid.Empty(); } }
	else
	{
		const bool bSucceeded = C.bSuccess || !O.bFailEndsMission;
		Out.bMissionOver = true;
		if (bSucceeded)
		{
			// The way out that was taken, and Starfleet's regard for it; a loop left in few passes is the better
			// seamanship.
			M.Exit = O.Exit;
			if (O.ExitStanding > 0) { M.Standing = O.ExitStanding; }
			if (M.Kind == EMissionKind::TimeLoop) { M.Standing = FMath::Max(10, M.Standing - 3 * M.Pass); }
			// A leviathan given what it wanted: the less for every misreading on the way to it.
			if (bLeviathan && M.Exit == FName(TEXT("Given"))) { M.Standing = LevGivenRegard(M); }
			const int32 By = Comes(M, O, C.bSuccess);
			if (!C.bSuccess) { M.Marks.AddUnique(SlonkEveryday::WentIll); }
			// (To do nothing about it is to leave it, as if it had been dropped.)
			Close(M, O.bLetGo ? EMissionState::Abandoned : EMissionState::Completed, O.bLetGo ? TEXT("by the captain's decision") : C.bSuccess ? TEXT("carried through") : TEXT("done, though not well"));
			Think(M, By); if (!O.bLetGo) { ++Completed; }
			PayScience(M, Out.Text);
			Report(FString::Printf(TEXT("%s: %s. Starfleet's regard%s."), *M.Title, O.bLetGo ? TEXT("left at that") : TEXT("complete"), By == 0 ? TEXT(" stays as it was") : *FString::Printf(TEXT(": %+d"), By)), By < 0 ? FLinearColor(1.f, 0.75f, 0.5f) : FLinearColor(0.6f, 1.f, 0.6f));
			ComesLater(M);
		}
		else
		{
			const int32 Loss = M.FailLoss >= 0 ? M.FailLoss : M.Standing / 2;
			Close(M, EMissionState::Failed, Out.Text);
			Think(M, -Loss); ++Failed;
			Report(FString::Printf(TEXT("%s: failed. Starfleet's regard: %d."), *M.Title, -Loss), FLinearColor(1.f, 0.6f, 0.5f));
		}
		AfterOption(M, O, C.bSuccess, true, bSucceeded);
		// The fleet hears of it once our side is closed, so her own closing of the work finds nothing open.
		if (UFleetSubsystem* F = Fleet()) { if (M.Kind == EMissionKind::Support) { F->SupportResolved(M.TargetName, C.bSuccess, false); } else if (M.Kind == EMissionKind::Assist) { F->AssistResolved(M.TargetName, C.bSuccess); } }
	}
	OutReply = Out.Text;
	Dirty();
	return true;
}
