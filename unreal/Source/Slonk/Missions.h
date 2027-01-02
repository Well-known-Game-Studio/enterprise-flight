// Slonk - missions: Starfleet's orders over subspace, a starbase's postings, and what simply happens in space; each
// a few situations resolved by the captain's choice and the crew's checks, emitting the crew's experiences; the
// tracker, the inbox and the log. Design in docs/crew-design.md §4 and docs/missions-design.md. Saved to disk.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "CrewRoster.h"
#include "SpaceWeather.h"
#include "Missions.generated.h"

UENUM(BlueprintType)
enum class EMissionKind : uint8 { Survey = 0, Rescue, Diplomacy, Delivery, Anomaly, Medical, Patrol, Contact, Derelict, Smuggler, Support, Assist, Explore, FirstContact, PreWarp, Beacon, Outpost, Colony, Starbase, Impact, TimeLoop, Leviathan, GlassWorld, LostBoat, Assize, StarStorm, Inquest, Sentry, Ark, Hand, Count UMETA(Hidden) };

UENUM(BlueprintType)
enum class EMissionSource : uint8 { Starfleet = 0, Starbase, Event, Fleet, Count UMETA(Hidden) };

UENUM(BlueprintType)
enum class EMissionState : uint8 { Offered = 0, Active, Completed, Failed, Abandoned, Expired, Count UMETA(Hidden) };

UENUM(BlueprintType)
enum class EMissionTarget : uint8 { None = 0, World, Station, Vessel, System, Count UMETA(Hidden) };

/** One way to take a situation: a check against the crew, and what follows either way. */
USTRUCT(BlueprintType)
struct FMissionOption
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) FString Text;
	UPROPERTY(BlueprintReadOnly) ECrewSkill Skill = ECrewSkill::Command;
	UPROPERTY(BlueprintReadOnly) float Difficulty = 50.f;
	/** The department whose head and second lead the attempt (the party), with the rest picked by the skill. */
	UPROPERTY(BlueprintReadOnly) ECrewDepartment Party = ECrewDepartment::Command;
	/** The experience each outcome is for the crew (empty: none). */
	UPROPERTY(BlueprintReadOnly) FName SuccessTag;
	UPROPERTY(BlueprintReadOnly) FName FailTag;
	UPROPERTY(BlueprintReadOnly) FString SuccessText;
	UPROPERTY(BlueprintReadOnly) FString FailText;
	/** The next stage on each outcome; -1 ends the mission (success / failure by the flags). */
	UPROPERTY(BlueprintReadOnly) int32 NextOnSuccess = -1;
	UPROPERTY(BlueprintReadOnly) int32 NextOnFail = -1;
	UPROPERTY(BlueprintReadOnly) bool bFailEndsMission = false;
	/** Chance on a failure that someone of the party is hurt. */
	UPROPERTY(BlueprintReadOnly) float Risk = 0.f;
	/** Science points a success earns. */
	UPROPERTY(BlueprintReadOnly) int32 Science = 0;
	/** Refused until the science log's survey of the target system is complete; carried without a check then. */
	UPROPERTY(BlueprintReadOnly) bool bNeedsSurvey = false;
	/** Refused while a starbase's works in the target system have hours to go; carried without a check then. */
	UPROPERTY(BlueprintReadOnly) bool bNeedsWorks = false;
	/** Not offered until the mission knows these (FMission::Marks; none for always), nor before this pass of a mission
	 *  that comes round again (FMission::Pass). */
	UPROPERTY(BlueprintReadOnly) FName NeedsMark;
	UPROPERTY(BlueprintReadOnly) FName NeedsMark2;
	UPROPERTY(BlueprintReadOnly) int32 MinPass = 0;
	/** What a success teaches the mission: kept from pass to pass. */
	UPROPERTY(BlueprintReadOnly) FName GivesMark;
	/** The outcome ends the pass: the mission comes round again. */
	UPROPERTY(BlueprintReadOnly) bool bSuccessEndsPass = false;
	UPROPERTY(BlueprintReadOnly) bool bFailEndsPass = false;
	/** Ship's hours the attempt takes, carried or not: the crew live them and the stardate moves. In a mission that
	 *  comes round they come out of the pass, and the option is refused when the pass has fewer left. */
	UPROPERTY(BlueprintReadOnly) float Hours = 0.f;
	/** What the pass must have made ready, and what a success makes ready (FMission::Readied: undone when the pass
	 *  ends). With SaferWhenReady made ready, the option's risk is a third. */
	UPROPERTY(BlueprintReadOnly) FName NeedsReady;
	UPROPERTY(BlueprintReadOnly) FName MakesReady;
	UPROPERTY(BlueprintReadOnly) FName SaferWhenReady;
	/** Not offered once the mission knows this: a way closed by what was learned. */
	UPROPERTY(BlueprintReadOnly) FName NotIfMark;
	/** A wrong guess: it fails whoever makes it, with no check. And what any failure teaches the mission. */
	UPROPERTY(BlueprintReadOnly) bool bWrong = false;
	UPROPERTY(BlueprintReadOnly) FName FailGivesMark;
	/** A wrong guess is a blow to the ship of this many hull points (a third with SaferWhenReady made ready). A right
	 *  guess carries the same figure, so nothing shown of it differs. */
	UPROPERTY(BlueprintReadOnly) float WrongBlow = 0.f;
	/** Carried as ordered, with no check (and so nothing for the crew to learn in the repeating of it). */
	UPROPERTY(BlueprintReadOnly) bool bSure = false;
	/** A failure shortens every pass after it by this many hours (never under three). */
	UPROPERTY(BlueprintReadOnly) float FailShortensPass = 0.f;
	/** The way out this option is, where its success ends the mission (kept in FMission::Exit: what follows from
	 *  the mission depends on it), and Starfleet's regard for that way (0: the mission's own). */
	UPROPERTY(BlueprintReadOnly) FName Exit;
	UPROPERTY(BlueprintReadOnly) int32 ExitStanding = 0;
	/** What the act is by the rules of its own kind of mission, where the kind has rules of its own (a world under
	 *  glass: GlassAfter; one of the ship's own boats: BoatAfter; the assize: AssizeAfter; a storm: StormAfter; an inquest: InquestAfter; what still runs over a burned
	 *  world: SentryAfter; those who got away from one: ArkAfter). */
	UPROPERTY(BlueprintReadOnly) FName Does;
	/** A bold way: whoever goes, and however good they are, it may go wrong all the same (UCrewRosterSubsystem::IllLuck). */
	UPROPERTY(BlueprintReadOnly) bool bBold = false;
	/** The share there is of the mission's regard when it is done this way, and when it goes badly (AThird: a third of that, or more where there
	 *  is more of the mission to come). Less than nothing is held against her. */
	static constexpr float AThird = -99.f;
	UPROPERTY(BlueprintReadOnly) float Pays = 1.f;
	UPROPERTY(BlueprintReadOnly) float PaysIfNot = AThird;
	/** How much the more the people it is about think of the ship for it, done or not (FMission::Group; -1 to 1, as their regard is). */
	UPROPERTY(BlueprintReadOnly) float Theirs = 0.f;
	UPROPERTY(BlueprintReadOnly) float TheirsIfNot = 0.f;
	/** To do nothing about it, by the captain's decision. */
	UPROPERTY(BlueprintReadOnly) bool bLetGo = false;
	/** The ship that it was about is destroyed in it. */
	UPROPERTY(BlueprintReadOnly) bool bEndsHer = false;
	/** What the crew live in it is not about the people that the mission concerns: nobody thinks the better of slavers for freeing those they had. */
	UPROPERTY(BlueprintReadOnly) bool bApart = false;
};

USTRUCT(BlueprintType)
struct FMissionStage
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) FString Title;
	UPROPERTY(BlueprintReadOnly) FString Text;
	UPROPERTY(BlueprintReadOnly) TArray<FMissionOption> Options;
	/** The ship must be at the target to act on it. */
	UPROPERTY(BlueprintReadOnly) bool bAtTarget = true;
	/** The stage's own place in place of the mission's (a starbase to load at, then the system): a Station with no
	 *  name is any station the ship is alongside. */
	UPROPERTY(BlueprintReadOnly) bool bOwnTarget = false;
	UPROPERTY(BlueprintReadOnly) EMissionTarget TargetKind = EMissionTarget::None;
	UPROPERTY(BlueprintReadOnly) FString TargetName;
};

USTRUCT(BlueprintType)
struct FMission
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) int32 Id = -1;
	UPROPERTY(BlueprintReadOnly) EMissionKind Kind = EMissionKind::Survey;
	UPROPERTY(BlueprintReadOnly) EMissionSource Source = EMissionSource::Starfleet;
	UPROPERTY(BlueprintReadOnly) EMissionState State = EMissionState::Offered;
	UPROPERTY(BlueprintReadOnly) FString Title;
	UPROPERTY(BlueprintReadOnly) FString Brief;
	UPROPERTY(BlueprintReadOnly) FString From;
	UPROPERTY(BlueprintReadOnly) EMissionTarget TargetKind = EMissionTarget::None;
	UPROPERTY(BlueprintReadOnly) FString TargetName;
	/** The people or power concerned, if any. */
	UPROPERTY(BlueprintReadOnly) FName Group;
	UPROPERTY(BlueprintReadOnly) int32 Stage = 0;
	UPROPERTY(BlueprintReadOnly) TArray<FMissionStage> Stages;
	UPROPERTY(BlueprintReadOnly) double OfferedStardate = 0.0;
	UPROPERTY(BlueprintReadOnly) double DeadlineStardate = 0.0;
	UPROPERTY(BlueprintReadOnly) double ClosedStardate = 0.0;
	/** Starfleet's regard for a success (and the loss of a failure, half). */
	UPROPERTY(BlueprintReadOnly) int32 Standing = 10;
	/** What it came to, all told, when it was closed and since (NoRegard: not closed, or closed before this was kept). */
	static constexpr int32 NoRegard = MIN_int32;
	UPROPERTY(BlueprintReadOnly) int32 Regard = NoRegard;
	/** An everyday mission: which of the ways that its kind is told in this is (SlonkEveryday; -1: not one of them), and the share of its regard
	 *  that is left by what has been done so far. */
	UPROPERTY(BlueprintReadOnly) int32 Telling = -1;
	UPROPERTY(BlueprintReadOnly) float Worth = 1.f;
	/** The loss of a failure when it is not half (a breach of the Prime Directive); -1 for half. */
	UPROPERTY(BlueprintReadOnly) int32 FailLoss = -1;
	UPROPERTY(BlueprintReadOnly) int32 ScienceEarned = 0;
	/** The crew the captain named for the attempt; empty for the department's own. */
	UPROPERTY(BlueprintReadOnly) TArray<int32> Party;
	UPROPERTY(BlueprintReadOnly) TArray<FString> Log;
	/** The station that posted it, for a starbase's board. */
	UPROPERTY(BlueprintReadOnly) FString PostedAt;
	/** The world chosen for an outpost; the rock's name for an impact. */
	UPROPERTY(BlueprintReadOnly) FString Site;
	/** An impact: the world was warned and is emptying. */
	UPROPERTY(BlueprintReadOnly) bool bEvacuated = false;
	/** An impact: hours of ship's time from the making to the rock's landing. */
	UPROPERTY(BlueprintReadOnly) double ImpactHours = 0.0;
	/** What still runs, or an inquest: the days there were to come in, by how far off she was when it was raised (or taken up again).
	 *  Where they went: the days that have gone by since the book was opened, till she is found; and then the same.
	 *  The same hand: the days that are left till the calendars are sold. */
	UPROPERTY(BlueprintReadOnly) double ComeDays = 0.0;
	/** An impact: the rock itself is done with (gone wide, broken or landed), whatever became of the mission. */
	UPROPERTY() bool bRockResolved = false;
	/** A colony: the settlers embarked (0 for the eight hundred). */
	UPROPERTY() double People = 0.0;
	/** A mission that comes round again (a loop in time): which pass this is, from 0; what it has learned, kept from
	 *  pass to pass; how many hours a pass has, and how many this one has left. The hours are spent by what is done
	 *  in them (FMissionOption::Hours), never by the clock: the board can be read at leisure. Any mission with hours
	 *  to a pass is budgeted so (a leviathan alongside has the one pass: its Pass counts the times the same creature
	 *  was left astern, and its hours are the work that can be done before it is against the hull). */
	UPROPERTY(BlueprintReadOnly) int32 Pass = 0;
	UPROPERTY(BlueprintReadOnly) TArray<FName> Marks;
	UPROPERTY(BlueprintReadOnly) double PassHours = 0.0;
	UPROPERTY(BlueprintReadOnly) double HoursLeft = 0.0;
	/** What this pass has made ready: undone when it ends. */
	UPROPERTY(BlueprintReadOnly) TArray<FName> Readied;
	/** The way the mission was got out of, where there is more than one. */
	UPROPERTY(BlueprintReadOnly) FName Exit;
	/** The particulars rolled for this one (which answer is the right one, and the like). */
	UPROPERTY() int32 Secret = 0;
	/** How things stand in a mission that keeps a state of its own (SlonkGlass::Keep, SlonkBoat::Keep, SlonkAssize::Keep, SlonkStarStorm::Keep, SlonkInquest::Keep, SlonkSentry::Keep, SlonkArk::Keep, SlonkHand::Keep), and what
	 *  has come of each act so far, a line an act, for the board. */
	UPROPERTY() TArray<int32> Gauges;
	UPROPERTY(BlueprintReadOnly) TArray<FString> Chronicle;
	/** The same hand: the worlds whose calendars there are, in the order of its rows (SlonkHand::Keep). */
	UPROPERTY() TArray<FString> Places;
	/** The ship's hour at which what follows from a mission she went away from is known (0: nothing to come). */
	UPROPERTY() double FollowAtHours = 0.0;
	/** How many hours away it was at warp 7 when that was last looked at: a ship taken up again lies at a dock, and not where she was left. */
	UPROPERTY() double WayHours = -1.0;
	/** Another ship it will come to, if this one goes away from it: the next to meet an hour, or a salvager with a claim. */
	UPROPERTY() FString Astern;
	bool Knows(FName Mark) const { return Mark.IsNone() || Marks.Contains(Mark); }
	/** What the option would teach is known already: there is nothing in asking again. */
	bool Learned(const FMissionOption& O) const { return !O.GivesMark.IsNone() && Marks.Contains(O.GivesMark); }
	/** The way is closed: something the mission has learned rules the option out. */
	bool Closed(const FMissionOption& O) const { return !O.NotIfMark.IsNone() && Marks.Contains(O.NotIfMark); }
	/** What the option would make ready is ready already this pass. */
	bool Done(const FMissionOption& O) const { return !O.MakesReady.IsNone() && Readied.Contains(O.MakesReady); }
	/** The option is one the captain can take now: the pass has come, the mission knows what it takes and has ready
	 *  what it needs, and the option has something still to tell or to do. */
	bool Offers(const FMissionOption& O) const
	{
		return Pass >= O.MinPass && Knows(O.NeedsMark) && Knows(O.NeedsMark2) && (O.NeedsReady.IsNone() || Readied.Contains(O.NeedsReady))
			&& !Learned(O) && !Closed(O) && !Done(O);
	}
	bool IsOpen() const { return State == EMissionState::Offered || State == EMissionState::Active; }
	const FMissionStage* Current() const { return Stages.IsValidIndex(Stage) ? &Stages[Stage] : nullptr; }
};

USTRUCT(BlueprintType)
struct FStarfleetMessage
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) double Stardate = 0.0;
	UPROPERTY(BlueprintReadOnly) FString From;
	UPROPERTY(BlueprintReadOnly) FString Subject;
	UPROPERTY(BlueprintReadOnly) FString Text;
	UPROPERTY(BlueprintReadOnly) int32 MissionId = -1;
	UPROPERTY(BlueprintReadOnly) bool bRead = false;
};

/** What the mission system needs to know of the ship each tick. */
struct FMissionShipState
{
	FVector Location = FVector::ZeroVector;
	FString SystemName;
	TArray<FString> Nearby;
	bool bAlongside = false;
	FString StationName;
	bool bAtWarp = false;
	/** Shot at a moment ago, or with somebody closing who means her harm: nothing new is put to a captain who is fighting. */
	bool bUnderFire = false;
	/** Beaten, and not yet mended at a station: a slow warp is all she has, and she can be somewhere else only in weeks. */
	bool bCrippled = false;
	/** In open space: not landed, and not down in a world's air (where nothing kilometres long can follow). */
	bool bClearSpace = true;
	/** No world, star or station for thirty thousand kilometres about (where a thing the size of a small moon could
	 *  not have been passed over). */
	bool bDeepSpace = false;
};

/** What an act came to, for the console and the panel. */
USTRUCT(BlueprintType)
struct FMissionOutcome
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) bool bSuccess = false;
	UPROPERTY(BlueprintReadOnly) FString Text;
	UPROPERTY(BlueprintReadOnly) FString CheckSummary;
	UPROPERTY(BlueprintReadOnly) bool bMissionOver = false;
};

struct FFleetRequest;
class UFleetSubsystem;
class UExplorationSubsystem;
class UFrontierSubsystem;
class APlanetBody;
enum class EImpactOutcome : uint8;
/** What the ship's own guns did to a leviathan alongside: the first shot into it, and the shot that turned it. */
enum class ELeviathanOutcome : uint8 { Struck = 0, Driven };
/** What they did to the shell of a world under glass: the first shot into it, and the shot that broke it. */
enum class EGlassOutcome : uint8 { Struck = 0, Broken };
/** And what they did to a thing left running over a burned world: the first shot into it, as much again, and the shot that broke it. */
enum class ESentryOutcome : uint8 { Struck = 0, Again, Broken };
struct FSentryState;
struct FArkCase;
struct FArkPlace;
struct FArkStar;
struct FHandCase;
struct FHandWitness;
/** What the helm is to do about something that has just come up: let go of the rote, or take all the way off her. */
enum class EHelmStop : uint8 { None = 0, Rote, All };

UCLASS()
class SLONK_API USlonkMissionSaveGame : public USaveGame
{
	GENERATED_BODY()
public:
	UPROPERTY() TArray<FMission> Missions;
	UPROPERTY() TArray<FStarfleetMessage> Inbox;
	UPROPERTY() int32 Standing = 0;
	UPROPERTY() int32 NextId = 1;
	UPROPERTY() double NextOrdersHours = 0.0;
	UPROPERTY() double NextEventHours = 0.0;
	UPROPERTY() int32 Completed = 0;
	UPROPERTY() int32 Failed = 0;
	/** The day each station last posted its board. */
	UPROPERTY() TMap<FString, int32> BoardDays;
	/** What earlier missions left behind them for later ones, and the hour a cold core is lit again. */
	UPROPERTY() TArray<FName> Legacy;
	UPROPERTY() double DriveColdUntilHours = 0.0;
	/** How long that relighting was to take when the core went out (0 in a save from before it was kept: twelve). */
	UPROPERTY() double DriveColdForHours = 0.0;
	/** By which rules it was kept (Kept: these), and what the ship was last told that she can expect of Starfleet. */
	static constexpr int32 Kept = 1;
	UPROPERTY() int32 Rules = 0;
	UPROPERTY() int32 TrustTold = -1;
	UPROPERTY() double TrustAgainHours = 0.0;
};

/**
 * The missions: generated from Starfleet's orders (over subspace, at intervals), a starbase's board (on arrival),
 * and what happens in space (sporadic, on the clock while under way); tracked through their stages; resolved by
 * the captain's choice and the crew's checks; logged. One per game, saved to the "Missions" slot.
 */
UCLASS()
class SLONK_API UMissionSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()
public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	/** Driven by the ship each tick; the clock is the crew roster's. */
	/** Seconds are the world's (scaled); RealSeconds the frame's, for the save delay (Seconds when left out). */
	void AdvanceSeconds(float Seconds, const FMissionShipState& Ship, float RealSeconds = -1.f);
	/** Days a ship at warp 7 needs from where we are to the mission's target (0 for one with no place to go). */
	double TravelDays(const FMission& M) const;
	/** The star a world goes round, by the world's name ("Vashti" of "Vashti II"): empty when it is not named so. */
	static FString StarOf(const FString& World);
	/** The same by the chart, where the star may have been given a name that ends as a world's does ("Sigma V"). */
	FString StarBy(const FString& World) const;
	/** How long an inquest, or what still runs, waits for her to come: some days, and never fewer than it takes. */
	double DaysToCome(const FMission& M) const;
	/** The sector's own happenings (exploration): an event of this kind now, active at once; -1 when it cannot be made. */
	int32 RaiseEvent(EMissionKind Kind);
	/** A storm off its star is on its way to a world with people on it (SpaceWeather.h): brought to the captain when it is hard
	 *  enough to matter and there are hours enough left to do something about it, and not so many that nobody would start; -1
	 *  when it is not. Asked every couple of seconds while one is on its way. */
	int32 RaiseStorm(const FString& World, const FWorldStorm& Storm);
	/** There is a burned world in the system the ship has come into: brought to the captain, the once for each, when there is nothing
	 *  else in hand; -1 when it is not. Asked every couple of seconds while she is there. */
	int32 RaiseInquest(const FString& World);
	/** There are people under something that still runs over a burned world, and they are calling: -1 when the ship could not answer,
	 *  or has something else in hand. */
	int32 RaiseSentry(const FString& World);
	/** The book of a ship that some of a burned world's people got away in, on the board now. -1 where the ship has something in hand,
	 *  or there is one open; -2 where there is no star that it could be of. */
	int32 RaiseArk(const FString& World);
	/** The stars that a book could mean, ours first and then the catalogue's; and the sky of the world that a mission's book is from. */
	TArray<FArkPlace> ArkChart() const;
	TArray<FArkStar> ArkSky(const FMission& M) const;
	/** Where she might be, as the board has it, nearest their world first: what she could have reached, or what the book still fits, less where we have been. None till their sky is on the chart. */
	TArray<FArkStar> ArkMight(const FMission& M) const;
	/** The calendars of those who live round about a burned world, on the board now: -1 where the ship has something in hand, or there is
	 *  one open; -2 where there is nobody that it could have been, or too few to tell by; -3 where it could only be those she is over. */
	int32 RaiseHand(const FString& World);
	/** Whose hand it might have been, by what has been read, in the order of the rows; less where we have been. None once they are found. */
	TArray<int32> HandMight(const FMission& M) const;
	/** Where the board of a mission that is at one of several places has a course to, each with its days. */
	struct FCourse { FString To; bool bWorld = false; double Days = -1.0; };
	TArray<FCourse> CoursesFor(const FMission& M) const;
	/** The days that it is to a star from where the ship is, at warp 7; -1 where there is none of that name. */
	double DaysTo(const FString& Star) const;
	/** Something of space's own that the ship is in the middle of, so that nothing else is brought to her. (A burned world that she
	 *  has not gone to is not.) */
	static bool IsInHand(const FMission& M);
	/** Whether a storm that gets to a world then (seconds of the calendar) is one the board has, open or over. */
	bool TellsOf(const FString& World, double ArrivesS) const;
	/** Regard from outside the missions (a system charted). */
	void AddStanding(int32 Delta, const FString& Why);
	/** A place was named: open missions pointed at it follow. */
	void RenameTarget(const FString& OldName, const FString& NewName);
	/** What a load does to what was going on round the ship: a hull is not there any more, and whoever was in it is lost to her. */
	void LoseContacts();
	/** A ship of the world has been destroyed (bOurs: by this one, or one of her craft): a mission that is about her hears of it. */
	void NoteDestroyed(const class ASpaceVessel& Her, bool bOurs);
	/** Whether a first contact was lost by nothing but the session ending in the middle of it; asked once, and then it is made up for. */
	bool TakeLostContact();
	/** Whether the ship is fighting, or about to be. */
	bool IsInAFight() const { return Last.bUnderFire; }
	/** The ship is held in a loop in time: no orders reach her and nothing else happens to her until it is broken. */
	bool IsHeldInTime() const;
	/** A leviathan lies alongside: its hours are spent by what is done under it, never by the clock, so the clock
	 *  runs at x1 while it is there. */
	bool IsCompanyAlongside() const;
	/** The ship lies off a world under glass, within reach of it: a century goes by in there to her hour, and the
	 *  hours are spent by what is done, so the clock runs at x1. */
	bool IsOffGlassWorld() const;
	/** One of her own boats has come back from an hour that is still to come, and the place it came through keeps station on
	 *  her: that hour is brought on by what is done, so the clock runs at x1. */
	bool IsHourComing() const;
	/** The old road's court has the ship before it: the drive does not answer, and its sittings are spent by what is put to it,
	 *  so the clock runs at x1. */
	bool IsBeforeTheBench() const;
	/** The ship lies at a world with a storm on its way to it: what can be done is done in hours, and the board is read in
	 *  minutes, so the clock runs at x1. (Its hours are the calendar's: it comes when it comes, wherever she is.) */
	bool IsStormComing() const;
	/** The ship is at a burned world and somebody else is on the way to it: as with a storm, the clock runs at x1. */
	bool IsAtInquest() const;
	/** The ship is by something that still runs over a burned world: hours spent by what is done, at x1. */
	bool IsAtSentry() const;
	/** She lies by a ship full of people who got away from a burned world. */
	bool IsAtArk() const;
	/** She has something on her hands that nobody else is to break in upon: any of those that hold the clock at x1. */
	bool HasHandsFull() const { return IsHeldInTime() || IsCompanyAlongside() || IsOffGlassWorld() || IsHourComing() || IsBeforeTheBench() || IsStormComing() || IsAtInquest() || IsAtSentry() || IsAtArk(); }
	/** One of them is by this star, and has not been found yet. */
	bool IsArkBy(const FString& Star) const;
	/** Those who burned a world live by this star, and have not been asked about it yet (whether or not anybody has read what they wrote:
	 *  whom they have met by then is in what they know). */
	bool IsHandAt(const FString& Star) const;
	/** Something has just come alongside: the helm's rote is to be let go, the once (an autopilot leg that went to
	 *  warp of itself would leave it astern unasked). Or it stands where it is, and she must stop to be by it. */
	EHelmStop TakeHelmStop() { const EHelmStop Stop = HelmStop; HelmStop = EHelmStop::None; return Stop; }
	/** Ship's hours left of the pass of a mission that comes round again (0 for any other). */
	double PassHoursLeft(const FMission& M) const;
	/** The pass has the hours the option takes (always, for a mission that does not come round). */
	bool HasHoursFor(const FMission& M, const FMissionOption& O) const;
	/** What the ship's earlier missions left behind them for later ones: a lock on the old road answered
	 *  (Lock.Answered: every later fold's stone is known at sight, and a leviathan may know the road's beats) or
	 *  broken (Lock.Broken: every later stone is the harder to answer, and a leviathan comes on the faster).
	 *  Lock.Ridden is kept too; nothing reads it yet. A leviathan given what it wanted (Leviathan.Given: the next
	 *  one's call is read as it comes up) or driven off by her guns (Leviathan.Blooded: the next comes on fast); each
	 *  of the two unsays the other. One left astern (Leviathan.Astern) is the same creature come back: the mark is
	 *  spent when it does. */
	/*  And what became of the worlds under glass she has met, one mark a way: Glass.Opened (the lamp of the next is the
	 *  better trimmed for what was learned there), Glass.Broken, Glass.Few, Glass.Left, Glass.Armed, Glass.Burned,
	 *  Glass.Dark; nothing reads the rest yet. And how she met the hour one of her own boats came back from: Boat.Whole,
	 *  Boat.Circle, Boat.Lost, Boat.Left; and Boat.Elder, somebody aboard who has met it before (while they are aboard the next
	 *  such hour is that much better known, as it is to a ship the road has let by; one that broke a lock on it has an hour
	 *  less). And how the road's court found her: Court.Honoured (which unsays Lock.Broken), Court.Free, Court.Sentenced,
	 *  Court.Condemned (a sitting fewer the next time), Court.Unheard, Court.Seated (one of hers sits on it), and Court.Closed
	 *  (it found against itself, and there are no more of them). And of the storms off a star: Storm.Turned, one has been
	 *  turned about (the next takes an hour less of the deflector's), and Storm.Told, a people apart was told of one.
	 *  And of the burned worlds: Burned.Read, enough was found at one to say what did it (each look at the next takes an hour less);
	 *  what one of them turned out to be, once Starfleet had been over it and it was as our log had it: Burned.War,
	 *  Burned.Strangers, Burned.Fever, Burned.Works, Burned.Taken (the next time, what is missing is looked for in half the
	 *  time); Burned.Wrong, it was not; Burned.Quiet, one was left in peace and out of the log; Burned.Armed, a weapon of
	 *  theirs was brought up; Burned.Called, something was that called for whoever made it. Nothing reads the rest yet. */
	bool Remembers(FName What) const { return Legacy.Contains(What); }
	const TArray<FName>& GetLegacy() const { return Legacy; }
	/** The warp core is cold after a shutdown: the drive does not answer until it is lit again. */
	bool IsDriveCold() const { return Hours() < DriveColdUntilHours; }
	double DriveColdHoursLeft() const { return FMath::Max(DriveColdUntilHours - Hours(), 0.0); }
	/** An expansion order (outpost, colony, starbase) for the system is open already. */
	bool HasOpenExpansion(EMissionKind Kind, const FString& System) const;
	/** A session's start, the planets in: the rocks of the open impact missions, where they would be by now. */
	void RestoreImpactors();
	double Stardate() const;

	// ---- the captain ----
	bool Accept(int32 Id, FString& OutReply);
	bool Abandon(int32 Id, FString& OutReply);
	/** Why the captain cannot simply drop it; empty where that can be done. */
	FString WhyNotDrop(const FMission& M) const;
	/** The newest of what has come up since the captain last had the board open; null for nothing. */
	const FMission* Unseen() const;
	void SeeBoard() { SeenTo = NextId - 1; }
	/** What dropping it costs, as the captain is told before it is done. */
	FString DropText(const FMission& M) const;
	/** So many hours as they are said: "less than an hour", "19 hours", "2 days 6 hours". */
	static FString SayHours(double H);
	/** One of the fleet's own called, and this ship is beaten and could not have gone: nobody holds that against her. */
	bool IsExcused(int32 Id) const;
	/** What is still to be flown and built before the last of a mission can be done, in hours at warp seven: to where it is at now, on from
	 *  there to the star it is all about (some begin at a starbase), and the works there, which once begun (bBuilding) go on
	 *  while she is away. Nothing, for what can be done from anywhere. */
	struct FWay { double Here = 0.0, On = 0.0, Works = 0.0; bool bVia = false, bBuilding = false; double Hours() const { return bBuilding ? FMath::Max(Here + On, Works) : Here + On + Works; } };
	FWay WayOf(const FMission& M) const;
	/** How long there is to do it in, in hours. */
	double HoursToDo(const FMission& M) const;
	/** Take an option of the current stage; the party is the mission's named one or the department's own. */
	bool Act(int32 Id, int32 Option, FMissionOutcome& Out, FString& OutReply);
	bool SetParty(int32 Id, const TArray<int32>& Ids, FString& OutReply);
	/** Who would go if this option were taken now: the captain's named party, else the department's own. */
	TArray<int32> WhoGoes(const FMission& M, const FMissionOption& O) const;
	/** Those the captain might pick from for it: who would go, then the best of the rest at the skill, up to so many. */
	TArray<int32> WhoMight(const FMission& M, const FMissionOption& O, int32 Most) const;
	/** The chance (0..1) that those who would go carry it off. For one answer of several (IsGuess) it is the chance that it is
	 *  properly given: whether it is the right one is not in it, and nothing here tells. */
	float Odds(const FMission& M, const FMissionOption& O) const;
	/** What it comes to with Starfleet when this option is the last of it, or when the rest goes well. */
	static int32 Comes(const FMission& M, const FMissionOption& O, bool bSuccess);
	/** Whether what it comes to is known beforehand, to be said: the everyday ones, and where an option has a share of its own. */
	static bool IsWorthKnown(const FMission& M, const FMissionOption& O) { return M.Telling >= 0 || O.Pays != 1.f; }
	/** How far Starfleet trusts the ship by what it thinks of her, 0 to 4, and whether it would ask her for this. */
	static int32 TrustAt(int32 Regard);
	/** What it costs to leave orders unanswered; and to leave alone something that was met with: a third of what it is worth for a call for help, what
	 * it comes to to let it go where there is an order for that, and for the rest nothing. Who only lets its day go by has given no such order, and pays
	 * for a call for help alone (and hears what came of it, as the others do). */
	static constexpr int32 Unanswered = 2;
	static int32 LeftToIt(const FMission& M, bool bDropped = true);
	/** The order that lets an everyday thing go, if it has one and nothing has been done about it yet. */
	static const FMissionOption* LettingGo(const FMission& M);
	/** Nobody is asked to answer for what nobody had ordered: what an older game took for that, which comes to this much, in so many entries. */
	static int32 GiveBack(TArray<FMission>& Of, int32& OutEntries);
	static bool IsAskedAt(EMissionKind Kind, int32 Trust);
	/** A ship met on the way, that there is nothing known of but what can be seen: our sensors can tell those who deal with her what
	 *  they are going into. Whether she has been scanned, and what it is worth to them. */
	static constexpr float ScanWorth = 8.f;
	static bool WantsScan(const FMission& M) { return M.Source == EMissionSource::Event && M.Stage == 0 && M.TargetKind == EMissionTarget::Vessel && (M.Kind == EMissionKind::Rescue || M.Kind == EMissionKind::Derelict || M.Kind == EMissionKind::Smuggler || M.Kind == EMissionKind::Contact); }
	static bool IsScanned(const FMission& M) { return M.Marks.Contains(FName(TEXT("Scanned"))); }
	static float FromScan(const FMission& M) { return WantsScan(M) && IsScanned(M) ? ScanWorth : 0.f; }
	/** A ship of this name has been scanned, quietly or not. */
	void NoteScan(const FString& Ship);
	/** For tests, where there is no game to ask for them. */
	static TWeakObjectPtr<UMissionSubsystem> StandIn;
	/** One of several answers, of which not all can be right. */
	static bool IsGuess(const FMission& M, const FMissionOption& O);
	/** An order that stands until it is taken back, and takes no time: how she is to meet an hour, how she puts her case. */
	static bool IsStanding(const FMission& M, const FMissionOption& O);
	/** How such an order stands, in a word or two, where neither way of it is the one she would be in without it; empty elsewhere. */
	static FString StandsNow(const FMission& M, const FMissionOption& O);
	/** The standing order is given. */
	static bool IsGiven(const FMission& M, const FMissionOption& O);
	/** The ship is at the mission's target now (by the last state's neighbourhood): the stage's own place if it has one. */
	bool IsAtTarget(const FMission& M) const;
	/** The place the current stage wants (the stage's own, else the mission's); "a starbase" for any station. */
	FString TargetNameOf(const FMission& M) const;
	EMissionTarget TargetKindOf(const FMission& M) const;
	/** The rock reported in from the world: missed, broken, or landed. The mission closes either way. */
	void ImpactOutcome(const FString& Rock, const FString& World, EImpactOutcome Outcome);
	/** The leviathan of this mission reported in from the world: the ship has fired on it, or her guns have turned it. */
	void LeviathanOutcome(int32 MissionId, ELeviathanOutcome Outcome);
	/** The shell of this mission's world reported in: the ship has fired on it, or her guns have broken it. */
	void GlassOutcome(int32 MissionId, EGlassOutcome Outcome);
	/** The thing over this mission's burned world reported in: the ship has fired on it, or her guns have broken it. */
	void SentryOutcome(int32 MissionId, ESentryOutcome Outcome);
	double Hours() const;
	/** Dev: an order, a posting or an event of this kind, now. */
	/** Returns the new id; -1 when nothing could be made (no target in reach), -2 when the kind brings its own hull and so only happens as an event. */
	int32 DevSpawn(EMissionKind Kind, EMissionSource Source);
	/** The same with the target named (a proposal's system, a rock's world); Site for a colony's system. */
	int32 DevSpawnAt(EMissionKind Kind, EMissionSource Source, const FString& Target, const FString& Site);
	/** Dev and tests: an earlier mission's leaving, as if it had happened (see Remembers). */
	void DevRemember(FName What) { Legacy.AddUnique(What); }
	/** As if the game had just been loaded: nothing is known of where the ship was. */
	void DevTakeUpAgain() { LastClockHours = -1.0; }
	/** Dev: nothing comes up by itself for the rest of the session, so that one of them can be played or filmed alone. */
	void DevQuiet() { bDevQuiet = true; }
	/** The way the next ones of an everyday kind are told, where there is such a one (-1: as it falls). */
	void DevTell(int32 Telling) { DevTelling = Telling; }
	bool IsDevQuiet() const { return bDevQuiet; }
	void DevPutCoreOut(double ForHours) { PutCoreOut(ForHours); }
	/** The fleet ship's own work ended (done or failed): whatever of ours was on it closes. */
	void FleetWorkOver(int32 MissionId, bool bTheirSuccess);
	/** A fleet ship's request or offer is withdrawn (she managed, she is lost, she was recalled): closed, nothing owed. */
	void FleetWithdraw(int32 MissionId, const FString& Why);

	/** Who of ours the court would take for a judge: one of the named party, else the best head for command among those
	 *  who are not heads themselves; -1 for nobody. */
	int32 AssizeJudge(const FMission& M) const;
	/** A deed it has called, by its name and its date; two of a name are told apart. */
	FString AssizeDeedText(const FMission& M, int32 Deed) const;

	// ---- queries ----
	const TArray<FMission>& GetMissions() const { return Missions; }
	const TArray<FStarfleetMessage>& GetInbox() const { return Inbox; }
	const FMission* Find(int32 Id) const;
	TArray<const FMission*> Open() const;
	TArray<const FMission*> Active() const;
	int32 GetStanding() const { return Standing; }
	FString StandingTitle() const;
	int32 Unread() const;
	void MarkRead(int32 MessageIndex);
	int32 GetRevision() const { return Revision; }
	int32 GetCompleted() const { return Completed; }
	int32 GetFailed() const { return Failed; }
	/** Lines for the bridge log since the last call. */
	void DrainReports(TArray<FCrewReport>& Out) { Out = MoveTemp(Reports); Reports.Reset(); }
	/** The active mission to steer by, if any (the nearest deadline with a target). */
	const FMission* Objective() const;

	static FString KindName(EMissionKind K);
	static FString SourceName(EMissionSource S);
	/** What a mission has left behind it for the ones to come, where it has (see Remembers). */
	static FString RememberedText(const FMission& M);
	static FString StateName(EMissionState S);
	static bool ParseKind(const FString& Word, EMissionKind& Out);

	UFUNCTION(BlueprintCallable, Category = "Missions") void Reset();
	/** Tests: wired to these systems directly, no save slot, a fixed seed. */
	void InitForTest(UCrewRosterSubsystem* InRoster, UFleetSubsystem* InFleet, UExplorationSubsystem* InExploration = nullptr, UFrontierSubsystem* InFrontier = nullptr, int32 Seed = 11);
	void Save();

private:
	void Load();
	UCrewRosterSubsystem* Roster() const;
	UFleetSubsystem* Fleet() const;
	UExplorationSubsystem* Exploration() const;
	UFrontierSubsystem* Frontier() const;
	/** What an option carried or failed does beyond the stage (a beacon decoded, a chart filed, a contact's record). */
	void AfterOption(FMission& M, const FMissionOption& O, bool bSuccess, bool bOver, bool bSucceeded);
	/** A fleet ship's request for support, or its work nearby, becomes a mission on the board. */
	void IssueFleetMission(const FFleetRequest& Q);
	void OfferAssists();
	class AStarshipPawn* CrewedShip() const;
	void Report(const FString& Text, const FLinearColor& Color = FLinearColor(0.75f, 0.9f, 1.f), ECrewDepartment From = ECrewDepartment::Command, EReportGrade Grade = EReportGrade::Routine);
	/** Any change: the panels refresh and a save follows in a couple of seconds. */
	void Dirty() { ++Revision; bSaveWanted = true; SaveDelaySeconds = 2.f; }
	// generation
	FMission MakeMission(EMissionKind Kind, EMissionSource Source, FRandomStream& R);
	bool PickTarget(FMission& M, FRandomStream& R);
	void IssueOrders();
	/** What the place of a mission is like, for what it can be told about; and an everyday mission made as it is to be told now. */
	void TellOne(FMission& M, FRandomStream& R) const;
	/** Word gets to the people a mission is about, and they think the more or the less of us for it. */
	void HearOf(FMission& M, float By);
	/** Nothing (more) is done about something met with: dropped, or its day run out. It has come to what letting it go comes to. */
	void LetBe(FMission& M, EMissionState As, const FString& Why);
	/** What came of it is heard some days on, where there is anything to be heard. */
	void ComesLater(FMission& M);
	/** What came of an everyday mission, days later. */
	void EverydayFollows(FMission& M);
	/** What Starfleet will ask of her, when that has changed. */
	void TellTrust();
	bool HadLately(EMissionKind Kind, double Days) const;
	void PostBoard(const FString& StationName);
	/** Whether anything came. */
	bool RollEvent();
	void SpawnEventVessel(FMission& M, const FString& Name);
	/** What a mission brings into the world when it is made (an encounter's hull, an impact's rock). */
	void Place(FMission& M);
	void SpawnImpactor(FMission& M, double HoursToImpact);
	/** An inhabited world (a lit one in a charted system, a colony of ours): here, or anywhere but here. */
	bool PickInhabitedWorld(FMission& M, FRandomStream& R, bool bHere);
	/** A loop in time comes round: the pass begins again, with what the mission has learned. */
	void ComeRound(FMission& M, const FString& How);
	void BeginPass(FMission& M);
	/** Out of a fold in time: what follows from the way out that was taken (FMission::Exit). */
	void LeaveFold(FMission& M, const FMissionOption& O);
	/** A leviathan alongside: its body in the world; what an act on the board costs beyond its hours and shows on the
	 *  creature; and what follows from the way it was parted from (FMission::Exit). */
	void SpawnLeviathan(FMission& M);
	void LeviathanAfter(FMission& M, const FMissionOption& O, bool bSuccess);
	void LeaveLeviathan(FMission& M);
	/** A world under glass: its body in the world; the board of it; what an act came to by the rules of its centuries
	 *  (GlassWorld.h); the way it ended (FMission::Exit); and what became of one the ship went away from. */
	void SpawnGlass(FMission& M);
	void RefreshGlass(FMission& M, bool bAtOnce = false);
	FString GlassText(const FMission& M) const;
	void GlassAfter(FMission& M, const FMissionOption& O, bool bSuccess);
	void BreakGlass(FMission& M);
	void EndGlass(FMission& M, const TCHAR* Exit);
	void GlassFollows(FMission& M);
	/** One of the ship's own boats, come back (LostBoat.h): the seam in the world; the board of it and the orders' own
	 *  words on it; an order given or taken back; what an act came to; how the hour went; and how it went with the ship
	 *  astern, where this one had gone away from it. */
	void SpawnBoat(FMission& M);
	void RefreshBoat(FMission& M);
	FString BoatText(const FMission& M) const;
	/** What is known of the orders as they stand. */
	FString BoatKnownText(const FMission& M) const;
	void BoatOrder(FMission& M, int32 Order, FMissionOutcome& Out);
	void BoatAfter(FMission& M, const FMissionOption& O, bool bSuccess);
	void EndBoat(FMission& M, const TCHAR* Exit);
	void BoatFollows(FMission& M);
	/** Somebody aboard who came in a boat like it and stayed (Boat.Elder is remembered; this is whether they are here still). */
	bool IsElderAboard() const;
	/** The assize (Assize.h): the bench in the world; the board of it and the acts' own words on it; whom it would take for
	 *  a judge; what an act came to; and how it rose. */
	void SpawnBench(FMission& M);
	void RefreshAssize(FMission& M);
	FString AssizeText(const FMission& M) const;
	/** One of the deeds it has called, by its title and the day it closed; and which, where two would read the same. */
	void AssizeAfter(FMission& M, const FMissionOption& O, bool bSuccess);
	void EndAssize(FMission& M, const TCHAR* Exit);
	/** A storm on its way (StarStorm.h): the board of it; what an act came to; how it went when it got there; and, kept up each
	 *  second for as long as there is anything to see of them, the storms themselves on the worlds they are for, and what they
	 *  or the ship have done to the lights there. */
	FString StormText(const FMission& M) const;
	void StormAfter(FMission& M, const FMissionOption& O, bool bSuccess);
	void StormOver(FMission& M);
	void KeepStorms();
	/** The calendar's hour a storm's mission has it arrive at. */
	double StormArrives(const FMission& M) const;
	/** No storm lately, nothing else in hand, and the ship free to see to one. */
	bool FreeForStorm() const;
	/** A burned world (Inquest.h): the board of it, and the same put on the stage in hand; whether this world has had one; the ship
	 *  there, and the salvager called; the salvager there; what an act came to; how it was left; and the word that came of it. */
	FString InquestText(const FMission& M) const;
	void RefreshInquest(FMission& M);
	bool HasInquestAt(const FString& World) const;
	/** She has been there and something has come of it; and it is left to the salvager. */
	static bool InquestBegun(const FMission& M);
	void StripInquest(FMission& M);
	void BeginInquest(FMission& M);
	void SalvagerComes(FMission& M);
	void SpawnSalvager(FMission& M);
	void InquestAfter(FMission& M, const FMissionOption& O, bool bSuccess);
	void EndInquest(FMission& M);
	void InquestFollows(FMission& M);
	/** What still runs over a burned world (Sentry.h): the inquest that was held there, and whether anything is going to wake of it;
	 *  the thing in the world; the board of it and the orders' own words on it; the ship there; an order given; a shot at the ship;
	 *  the people brought up, or some of them; the ship herself gone by it, down or up; what an act came to; the thing fired on, and
	 *  what it does to the camp for it; broken up; gone away from; how it was left; and the word that came of it. */
	const FMission* InquestAt(const FString& World) const;
	bool InquestStirs(const FMission& M) const;
	void SpawnSentry(FMission& M);
	FString SentryText(const FMission& M) const;
	void RefreshSentry(FMission& M);
	void BeginSentry(FMission& M);
	void SentryOrder(FMission& M, int32 Sign, FMissionOutcome& Out);
	void SentryBlow(FMission& M, float Blow);
	FString SentryUp(FMission& M, FSentryState& S);
	void SentryPasses(FMission& M, bool bUp);
	void SentryAfter(FMission& M, const FMissionOption& O, bool bSuccess);
	void SentryRoused(FMission& M, FSentryState& S);
	FString SentryStrikesCamp(FMission& M, FSentryState& S);
	void BreakSentry(FMission& M);
	void LeaveSentry(FMission& M);
	void EndSentry(FMission& M);
	void SentryFollows(FMission& M);
	/** Where they went (Ark.h): the star that they made for (none: INDEX_NONE); the days
	 *  since the book was opened; whether there is one to turn up at a place, and the board told of it; the words of the board; the
	 *  days going by, a star come to; she found; what an act came to; gone away from; how it was left; and the word that came of it. */
	FArkCase ArkStarFor(const FString& World) const;
	/** The chart, with every star that people of ours live by by now marked so (but not Hers: she was there before them). */
	TArray<FArkPlace> ArkPlaces(int32 Hers) const;
	double ArkDays(const FMission& M) const;
	bool BookTurnsUp(const FMission& M) const;
	void BookFollows(int32 Index);
	FString ArkText(const FMission& M) const;
	void RefreshArk(FMission& M);
	void AdvanceArk(FMission& M, const FMissionShipState& Ship, bool bFirstLook, bool bLook);
	void FindArk(FMission& M);
	void ArkAfter(FMission& M, const FMissionOption& O, bool bSuccess);
	void LeaveArk(FMission& M);
	void EndArk(FMission& M);
	void ArkFollows(FMission& M);
	/** The same hand (Hand.h): who lives round about, and what each of them has written; the last ship that got away from there; whether
	 *  the calendars turn up, and the board told of them; the words of the board; the days going by, a world come to; they found; what an
	 *  act came to; how it was left; and the word that came of it. */
	TArray<FHandWitness> HandNear(const FString& World, int32 ByTheGlass) const;
	/** The stars of the catalogue round about a world, from the nearest: how far, and which. */
	TArray<TPair<double, FString>> StarsRound(const FString& World, double Ly) const;
	/** Who lives by one more of them is looked up, if there is need to: it takes a tenth of a second, and there are days for it.
	 *  Whether one was; and whether there was one that could not be, not being in the sky. */
	bool LookUpOne(const FString& World, bool* bOutMissed = nullptr);
	static constexpr float LookUpEvery = 15.f;
	FHandCase HandFor(const FString& World, TArray<FString>& OutWorlds, bool bWhereSheIs = false) const;
	const FMission* ArkFrom(const FString& World) const;
	bool HandTurnsUp(const FMission& M) const;
	void HandComes(int32 Index);
	FString HandText(const FMission& M) const;
	void RefreshHand(FMission& M);
	void AdvanceHand(FMission& M, const FMissionShipState& Ship, bool bLook);
	void FindHand(FMission& M);
	void HandAfter(FMission& M, const FMissionOption& O, bool bSuccess);
	void EndHand(FMission& M);
	void HandFollows(FMission& M);
	/** The lamps of a world put out for its night of mourning, and lit again after it (seconds since; under 0 for none). */
	TWeakObjectPtr<APlanetBody> Hushed;
	float HushAge = -1.f;
	/** What a storm leaves the same world of its lamps, meanwhile; and how long till the next star is looked up. */
	float HushStorm = 1.f, LookUpSeconds = 0.f;
	float HushLeaves() const;
	/** The storm the mission being made is of (RaiseStorm); none with no strength. */
	FWorldStorm StormToTell;
	/** Closed from outside the captain's choices (the rock missed): complete, paid, reported. */
	void CompleteOutside(FMission& M, const FString& Why, const FString& Text);
	void Expire();
	FString CivilianName(FRandomStream& R) const;
	void Close(FMission& M, EMissionState State, const FString& Why);
	/** The science a completed mission earned, into the science log once (by the mission's reward key). */
	void PayScience(const FMission& M, const FString& Note);
	/** Starfleet thinks this much the better (or worse) of her for a mission; the mission keeps the figure. */
	void Think(FMission& M, int32 By);
	TArray<int32> PartyFor(const FMission& M, const FMissionOption& O) const;
	void Hurt(const FMission& M, const TArray<int32>& Party, float Risk);

	UPROPERTY() TArray<FMission> Missions;
	UPROPERTY() TArray<FStarfleetMessage> Inbox;
	int32 Standing = 0;
	int32 NextId = 1;
	int32 Completed = 0, Failed = 0;
	double NextOrdersHours = 0.0, NextEventHours = 0.0;
	int32 Revision = 0;
	FMissionShipState Last;
	FString BoardPostedAt;
	TMap<FString, int32> BoardDays;
	UPROPERTY() TArray<FCrewReport> Reports;
	FRandomStream Rng;
	/** The hull each open encounter spawned, by mission id; retired when the mission closes. Not saved. */
	TMap<int32, TWeakObjectPtr<class ASpaceVessel>> EventHulls;
	/** Hulls of closed encounters, oldest first; beyond a few the oldest is removed from the world. */
	TArray<TWeakObjectPtr<class ASpaceVessel>> RetiredHulls;
	void RetireHull(int32 MissionId);
	/** What became of a ship that a mission is about. */
	enum class EHullGone : uint8 { Left, Destroyed, ByUs };
	/** She is gone, and nobody is left to deal with: the mission ends with her, and how it ends is by whose hand. */
	void HullGone(FMission& M, EHullGone How);
	/** Days that went by while she was too badly hurt to go anywhere are not counted against what she is to travel to. */
	void KeepDays(double Hours, const FMissionShipState& Ship);
	/** What is nearly out of time is said once, while there is still time to go. */
	/** In some star's system, and not between them. */
	bool IsByStar() const { return !Last.SystemName.IsEmpty() && Last.SystemName != TEXT("Deep space"); }
	void WarnOfDeadlines();
	/** It is over, and nobody is to blame for it. */
	void TooFarGone(FMission& M);
	/** A later word of something closed, in the inbox as well as said. */
	void Word(const FMission& M, const FString& From, const FString& Text);
	/** A name no open or closed mission has used. */
	FString UniqueName(FRandomStream& R, TFunction<FString()> Make) const;
	bool bSaveWanted = false;
	bool bNoDisk = false;
	TWeakObjectPtr<UCrewRosterSubsystem> RosterOverride;
	TWeakObjectPtr<UFleetSubsystem> FleetOverride;
	TWeakObjectPtr<UExplorationSubsystem> ExplorationOverride;
	TWeakObjectPtr<UFrontierSubsystem> FrontierOverride;
	/** A target named from outside for the mission being made (DevSpawnAt). */
	FString ForcedTarget, ForcedSite;
	float SaveDelaySeconds = 0.f;
	/** The clock's last reading, to notice it going back (a new complement starts it over). */
	double LastClockHours = -1.0;
	/** The newest mission there was when the board was last open (or the ship taken up again). Not saved. */
	int32 SeenTo = 0;
	bool bDevQuiet = false;
	int32 DevTelling = -1;
	/** Whether the ways to where the missions are have been looked at since she was taken up again. */
	bool bWaysLookedAt = false;
	int32 TrustTold = -1;
	double TrustAgainHours = 0.0;
	/** What earlier missions left behind them (saved), and the ship's hour a cold core is lit again (saved). */
	TArray<FName> Legacy;
	double DriveColdUntilHours = 0.0, DriveColdForHours = 0.0;
	/** The core goes out, and takes so long to light; one that is out for longer already stays so. */
	void PutCoreOut(double ForHours);
	EHelmStop HelmStop = EHelmStop::None;
	/** Who led the act in hand, and what is to be said of it after the option's own words (GlassAfter). */
	int32 ActLead = -1;
	/** When the boards of what is out there with the ship are next gone over: a second between. */
	float GlassLookSeconds = 0.f;
	FString ActSaid;
	static const TCHAR* SlotName;
};
