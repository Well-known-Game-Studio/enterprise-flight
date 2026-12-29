// Slonk - what still runs over a world whose people are gone: a machine of theirs, or of whoever they fought, that nobody told to
// stop, with people under it. The rules of the mission of that kind (Missions.h, EMissionKind::Sentry): the three things of five
// that it knows its own by, what it does to a craft by how many of them it is shown, what it was put there to do, and what comes of
// what it is told and of what is done with it. And what is seen of it. Design in docs/missions-design.md.

#pragma once

#include "CoreMinimal.h"
#include "Inquest.h"
#include "SpaceTarget.h"
#include "Sentry.generated.h"

class AStarshipPawn;
class UMaterialInstanceDynamic;
class USphereComponent;
class UStaticMeshComponent;

/** What it was put there to do, by what burned the world (EBurnedBy). The gun of the other side of a war: it fires on whatever moves
 *  over them, down or up. A gate, shut on a sickness by their own hands: it lets anything down, and nothing up. A guard against the
 *  stones that fall: it fires on what comes down, and what goes up is nothing to it. */
enum class ESentryWork : uint8 { Gun = 0, Gate, Guard, Count };

/** What a craft can show it, one way (as she would go to hide) or the other. */
enum class ESentrySign : uint8 { Lamps = 0, Voice, Drive, Shields, Pair, Count };

/** What it does about a craft: nobody saw; it does not so much as turn; it fires at once (none of the three things right), or has
 *  looked it over first (one), or followed it a long way (two); or it lets it by (all three). */
enum class ESentryLook : uint8 { None = 0, Unmoved, AtOnce, Looked, Followed, LetBy, Count };

/** How it was left: told that there is nobody left; told that it has done what it was for; broken up; left where it is, with a buoy
 *  over it; or gone away from. */
enum class ESentryFate : uint8 { Open = 0, Told, Eased, Broken, Marked, Left, Count };

/** The three signs it goes by, and the way it wants each. */
struct FSentryRule
{
	int32 Signs = 0, Ways = 0;   // (bits by ESentrySign; Ways within Signs, set for the other way)
	int32 Right(int32 Shown) const { return (int32)FMath::CountBits64((uint32)(Signs & ~(Shown ^ Ways))); }
	bool operator==(const FSentryRule& O) const { return Signs == O.Signs && Ways == O.Ways; }
};

/** Something that has gone by it: whose it was, what it showed, and what was done about it on the way down and on the way up. */
struct FSentryTrial
{
	enum EWho : uint8 { Theirs = 0, Before, Probe, Boat, Ship, Came };   // (their own boat; something they had sent up; a probe; their boat with them in it; this ship, by it; and up to it)
	uint8 Who = Theirs;
	int32 Shown = 0;
	ESentryLook Down = ESentryLook::None, Up = ESentryLook::None;
	/** How many of the three were right, by what it did; -1 where it did nothing to tell by. */
	int32 Right() const;
	bool WasFiredOn() const { const auto F = [](ESentryLook L) { return L >= ESentryLook::AtOnce && L <= ESentryLook::Followed; }; return F(Down) || F(Up); }
	bool operator==(const FSentryTrial& O) const { return Who == O.Who && Shown == O.Shown && Down == O.Down && Up == O.Up; }
};

/** How things stand: what is so, what has been seen and done, and what is to be shown it next. */
struct FSentryState
{
	static constexpr int32 Party = 12, ProbesAboard = 3;
	ESentryWork Work = ESentryWork::Gun;
	int32 Secret = 0;
	int32 Shown = 0;                    // what is to be shown it next (bits by ESentrySign)
	int32 People = Party;               // those under it, and once they are up those who got here
	int32 Probes = ProbesAboard;
	ESentryFate Fate = ESentryFate::Open;
	bool bKnown = false;                // what it was put there to do is known
	bool bEye = false;                  // it has been gone over, and one thing it takes no notice of is known
	bool bSetOut = false;               // what has been seen has been set out, and what follows from it is on the board
	bool bHint = false;                 // the first of its three signs is known (a weapon of the other side's is in the hold)
	bool bUp = false;                   // the people are up
	bool bApart = false;                // the bay has been made ready to keep them apart
	bool bRoused = false;               // it has been fired on
	bool bDiggers = false;              // they are not Starfleet's
	bool bPassed = false;               // it has let something by, or taken the ship for its own: what to show it is known
	TArray<FSentryTrial> Seen;
	int32 Lost() const { return Party - People; }
	bool operator==(const FSentryState& O) const
	{
		return Work == O.Work && Secret == O.Secret && Shown == O.Shown && People == O.People && Probes == O.Probes && Fate == O.Fate && bKnown == O.bKnown && bEye == O.bEye && bSetOut == O.bSetOut && bHint == O.bHint && bUp == O.bUp
			&& bApart == O.bApart && bRoused == O.bRoused && bDiggers == O.bDiggers && bPassed == O.bPassed && Seen == O.Seen;
	}
};

/** The rules, with nothing of the world or the ship in them. */
namespace SlonkSentry
{
	constexpr int32 SignCount = (int32)ESentrySign::Count, Shows = 1 << SignCount;
	/** The ways it could have been made: three signs of the five, each wanted one way or the other, and not all three hidden. */
	constexpr int32 Rules = 70;
	/** The three signs and their ways, and what was seen of it first and before, are the secret's. */
	constexpr int32 Secrets = Rules * 64;
	/** Hours their boat has in it, from when the ship is there; days they hold out till she is (more if it takes her more to come); and hours till there is word of it. */
	constexpr double BoatHours = 8.0, DaysToCome = 4.0, WordHours = 48.0;
	/** Hours from when all was heard of a burned world till something over it wakes: from a day and a bit to near four. */
	SLONK_API double StirHours(int32 MissionId);

	SLONK_API FSentryRule Rule(int32 Secret);
	/** Whether what burned the world leaves anything running over it, and what that was put there to do. */
	SLONK_API bool Leaves(EBurnedBy Cause);
	SLONK_API ESentryWork WorkOf(EBurnedBy Cause);
	/** Of what it goes by, the first; and of the two things it takes no notice of, the one that shows. */
	SLONK_API ESentrySign HintOf(const FSentryRule& R);
	SLONK_API ESentrySign BlindOf(const FSentryRule& R);
	/** What becomes of a craft showing that, on the way down or up. */
	SLONK_API bool Cares(ESentryWork Work, bool bUp);
	SLONK_API ESentryLook Look(const FSentryState& S, int32 Shown, bool bUp);
	/** A probe sent down past it and called up again; the boat that was fired on before the ship came; and something else that they
	 *  had seen it do. */
	SLONK_API FSentryTrial Past(const FSentryState& S, int32 Shown);
	SLONK_API FSentryTrial First(const FSentryState& S);
	SLONK_API FSentryTrial Second(const FSentryState& S);
	/** Something has shown it that already, and it did something to tell by. */
	SLONK_API bool HasShown(const FSentryState& S, int32 Shown);
	/** The same, one way: something that showed this has been seen to go down past it, or up. And whether there is nothing left to learn
	 *  by sending a probe that shows it (one that is hit going down does not come up). */
	SLONK_API bool HasGone(const FSentryState& S, int32 Shown, bool bUp);
	SLONK_API bool IsSpent(const FSentryState& S, int32 Shown);
	/** By what has been seen it could have been made that way; the number of ways it could; and what it could have been put there for. */
	SLONK_API bool Fits(const FSentryState& S, const FSentryRule& R);
	SLONK_API int32 Ways(const FSentryState& S);
	SLONK_API bool CouldBe(const FSentryState& S, ESentryWork Work);
	/** What can be said for certain of a sign, by what has been seen: nothing (-1); it is wanted hidden or shown (0, 1); or it makes
	 *  no difference (2). */
	SLONK_API int32 Certain(const FSentryState& S, ESentrySign Sign);
	/** What to show it is known: something has been let by, or there is only the one way left it could have been made. */
	SLONK_API bool IsSolved(const FSentryState& S);
	/** And that is of use to the next ship: it is not, once it has been fired on. */
	SLONK_API bool IsTellable(const FSentryState& S);
	/** So many of the twelve, in a word. */
	SLONK_API FString CountText(int32 N);
	/** Of twelve in a boat, how many are lost to it; and what the ship herself takes, in hull points. */
	SLONK_API int32 LostTo(ESentryLook Look);
	SLONK_API float BlowOf(ESentryLook Look);

	/** Starfleet's regard at once for how it was left, and when there is word of it; and how many hours that is (0: none to come). */
	SLONK_API int32 RegardNow(const FSentryState& S);
	SLONK_API int32 RegardLater(const FSentryState& S);
	SLONK_API double HoursTillWord(const FSentryState& S);

	/** "lamps out, silent, drive cold, shields down, alone". */
	SLONK_API FString ShownText(int32 Shown);
	/** One sign, and one way of it; and what it is called. */
	SLONK_API const TCHAR* SignText(ESentrySign Sign, bool bOther);
	SLONK_API const TCHAR* SignName(ESentrySign Sign);
	/** What an order orders, one way or the other; and how it stands. */
	SLONK_API const TCHAR* OrderText(ESentrySign Sign, bool bOther);
	SLONK_API const TCHAR* NowText(ESentrySign Sign, bool bOther);
	SLONK_API FName OrderName(ESentrySign Sign);
	/** One line of what has gone by it. */
	SLONK_API FString TrialText(const FSentryTrial& T);
	/** What can be said for certain, in a line; empty for nothing. */
	SLONK_API FString CertainText(const FSentryState& S);
	/** What it could be, and what it would do of itself; the same said when it is known; and what it asks of one of its own. */
	SLONK_API const TCHAR* CouldText(ESentryWork Work);
	SLONK_API const TCHAR* WorkText(ESentryWork Work);
	SLONK_API const TCHAR* AsksText(ESentryWork Work);
	/** What it does when it has been told the one thing or the other; and what there is to be heard of it later. */
	SLONK_API const TCHAR* ToldText(ESentryWork Work, bool bEased);
	SLONK_API FString WordText(const FSentryState& S, const FString& World);
	SLONK_API const TCHAR* FateName(ESentryFate Fate);

	/** The state kept in a mission's own numbers (FMission::Gauges), and taken out of them. */
	SLONK_API void Keep(const FSentryState& S, TArray<int32>& Out);
	SLONK_API FSentryState Taken(const TArray<int32>& In);
	/** The one asked for with slonk.Sentry.Case (what it is for times 100, and how it was made), its answer put in the log; -1 for none. */
	int32 DevCase();
}

/** What is seen of it: a black ring with one eye, off the ship's bow over the world. It watches the ground; it turns to what goes by,
 *  and fires on it or does not; and it goes the way it was left. */
UCLASS()
class SLONK_API ASentry : public ASpaceTarget
{
	GENERATED_BODY()
public:
	ASentry();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	/** Her guns: the first shot into it, and the shot that breaks it, are the mission's to answer. */
	virtual float TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;
	virtual FString GetDisplayName() const override { return TEXT("The black ring"); }

	/** None till the ship has all but come to rest, and well up (asked again). */
	static ASentry* Spawn(UWorld* World, AStarshipPawn* Ship, const class APlanetBody* Over, int32 MissionId);
	static ASentry* FindByMission(UWorld* World, int32 MissionId);

	/** Something goes by it: a probe down and up again, or their boat up. */
	void GoesBy(const FSentryTrial& T);
	/** It fires on the ship; and she goes up to it (it is the nearer of the two that is moved), and it looks at her and takes her for its own. */
	void FireOnShip() { ShipFireAge = 0.f; }
	void Greet() { GreetAge = 0.f; Waited = 0.f; }
	/** It has been fired on, by whatever hand: it is past looking at the ground. */
	void Rouse() { bStruck = true; }
	/** It goes the way it was left. */
	void End(ESentryFate InFate, ESentryWork InWork);
	bool IsOver() const { return EndAge >= 0.f; }

	int32 MissionId = -1;
	static constexpr double RingCm = 2.0e4;          // the ring's radius: four hundred metres across
	static constexpr double FarCm = 2.5e6;           // so far off she has moved on, and it comes round to where she is
	static constexpr double LeastUpCm = 2.0e7;       // it does not come down as low as this, nor to a ship that has
	static constexpr double RestCmS = 2.0e4;         // slower than this she is at rest
	static constexpr double LostSightCm = 1.0e9;
	static constexpr float BallCm = 4200.f;
	static constexpr float BreakDamage = 750.f;      // and it answers for each part of it that is this much
	static constexpr float AnswerDamage = 250.f;

private:
	struct FLeg { bool bUp = false, bPair = false, bThrough = false; ESentryLook Look = ESentryLook::None; };
	/** Where the ship finds it: off her bow. */
	static FVector Berth(const AStarshipPawn& Ship);
	void Arrive(const FVector& At);
	/** Near a world the ship is carried round with its turning, and reads as at rest while she is; and in an orbit held about it
	 *  she goes round it. The ring is taken round with her, or it would slide off her bow at the speed of the ground. */
	void TakenRound(const AActor& World, const FQuat& Turn);
	/** She is up where it is, and going no faster than this, but for an orbit held about this world. */
	bool IsReady(const AStarshipPawn& Ship, const APlanetBody& Over, double CmS) const;
	/** Where on its way past something is, from the ring's middle: 0 by the ship, 1 far down (or the other way about, going up). */
	FVector PathAt(const FLeg& Leg, float U) const;
	void Fire(const FVector& From, const FVector& To, float Thick);
	/** The board (or anything else) is open over the view: what is there to be seen waits a while till it is shut. */
	bool IsViewTaken() const;

	UPROPERTY() TObjectPtr<USceneComponent> Frame;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Black;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Iris;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Sparks;
	UPROPERTY() TObjectPtr<USphereComponent> Wall;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> IrisMat;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> SparkMat;
	UPROPERTY() TObjectPtr<class APhaserBeam> Beam;
	TWeakObjectPtr<AStarshipPawn> Ship;
	TWeakObjectPtr<const APlanetBody> Over;
	/** Which way it is looking; how far along the edge of the world it has still to come; and where each piece of it was made to be. */
	FVector Gaze = FVector::DownVector, Slid = FVector::ZeroVector, Along = FVector::RightVector, Nearer = FVector::ZeroVector, OffShip = FVector::ZeroVector;
	TArray<FTransform> Made;
	TArray<FLeg> Legs;
	FLinearColor Hue = FLinearColor(0.5f, 0.75f, 1.f);
	bool bStruck = false, bShot = false, bBurst = false, bArriving = true;
	int32 Answers = 0;
	float ArriveAge = 0.f, DamageTaken = 0.f, GreetAge = -1.f, EndAge = -1.f, ShipFireAge = -1.f, LegAge = 0.f, ShotAge = -1.f, Bright = 60.f, Waited = 0.f, BeamCooldown = 0.f;
	ESentryFate Fate = ESentryFate::Open;
	ESentryWork Work = ESentryWork::Gun;
};
