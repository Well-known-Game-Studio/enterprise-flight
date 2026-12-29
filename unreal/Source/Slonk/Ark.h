// Slonk - where they went: a ship that some of a burned world's people had got away in, and what is to be done about those who are
// still in it. The rules of the mission of that kind (Missions.h, EMissionKind::Ark): the stars there are as they stood in the sky
// of the burned world, what their book says of the one they made for and which of them that leaves, what waits aboard by what burned
// the world, and what comes of how they are gone aboard to, of what they are told and of where they go. Design in
// docs/missions-design.md.

#pragma once

#include "CoreMinimal.h"
#include "Inquest.h"
#include "SpaceTarget.h"
#include "Ark.generated.h"

class APlanetBody;
class AStarshipPawn;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UCapsuleComponent;
class UStaticMeshComponent;

enum class EStarClass : uint8;
enum class EStellarKind : uint8;

/** A star of our chart: where it is (light-years, from anywhere, all from the same place) and what it is. */
struct FArkPlace
{
	FString Name;
	FVector At = FVector::ZeroVector;
	EStarClass Sun, Other;
	EStellarKind Kind;
	/** People of ours have lived by it for a hundred years: a ship like theirs would have been seen. */
	bool bOurs = false;
};

/** The same, as it stood in their sky. */
struct FArkStar
{
	FString Name;
	double Ly = 0.0;
	/** What its sun is to look at: 0 small and red, 1 orange, 2 yellow, 3 white; -1 nothing anybody would go to live by. */
	int32 Hue = -1, Hue2 = -1;
	bool bTwo = false, bOurs = false;
	/** From the brightest star of their sky, in degrees; and how bright, 1 being that one. */
	double Off = 0.0;
	int32 Rank = 0;
};

/** What the book has of the star, a line each: how far she could go; what sun they wanted; whether it had one or two; how far off the
 *  brightest star it stood; and how bright it was. */
enum class EArkLine : uint8 { Reach = 0, Sun, Suns, Side, Bright, Count };

/** How she is gone aboard: docked with, and in at the door; at both ends at once; lain off from dark and silent till they come; in
 *  suits, and nobody let out; in by the engine, and its fire put out first. */
enum class EArkWay : uint8 { None = 0, Door, Ends, Dark, Suits, Engine, Count };

/** What they were told of home: nothing yet; what burned it, as our log has it; what burned it, as it is seen to have been, our log
 *  put right; that there is nobody there; that it does not answer. */
enum class EArkWord : uint8 { Unsaid = 0, Log, True, Gone, Nothing, Count };

/** Where they went from there: home; to a world by the star they are at; on, in their own ship, mended; nowhere, with a buoy by them;
 *  gone away from; or never found. */
enum class EArkFate : uint8 { Open = 0, Home, Settled, Mended, Marked, Left, Missed, Count };

struct FArkCase
{
	static constexpr int32 Started = 4000, Load = 200, Loads = 14;
	EBurnedBy Cause = EBurnedBy::War;
	/** What our log has it was (FInquestCase::Said), and whether Starfleet's people have been over the place since and are sure. */
	int32 Said = FInquestCase::Unsaid;
	bool bSure = false;
	EAshesFate Place = EAshesFate::Open;
	int32 Star = INDEX_NONE;          // where she is, in the chart's order
	int32 Spare = 0;                  // light-years that she could have gone beyond it
	int32 Shift = 0;                  // how far the middle of the places the book gives for its brightness is from its own
	int32 Been = 0;                   // the stars that have been looked at (bits, in that order)
	int32 Lines = 1 | 2;              // the lines that have been read (bits by EArkLine): the first two are the ones anybody would copy out
	bool bSky = false;                // their sky has been laid over our chart
	bool bWorked = false;             // which of the stars there it could be has been worked out for the captain
	int32 Rival = 20;                 // the days from when the book was opened till the other ship that has read it is with her
	int32 People = Started;
	bool bLooked = false;             // she has been gone over from outside
	EArkWay Way = EArkWay::None;
	EArkWord Word = EArkWord::Unsaid;
	EArkFate Fate = EArkFate::Open;
	bool Has(EArkLine L) const { return (Lines & (1 << (int32)L)) != 0; }
	bool operator==(const FArkCase& O) const
	{
		return Cause == O.Cause && Said == O.Said && bSure == O.bSure && Place == O.Place && Star == O.Star && Spare == O.Spare && Shift == O.Shift && Been == O.Been && Lines == O.Lines && bSky == O.bSky && bWorked == O.bWorked && Rival == O.Rival && People == O.People
			&& bLooked == O.bLooked && Way == O.Way && Word == O.Word && Fate == O.Fate;
	}
};

/** The rules, with nothing of the world or the ship in them. */
namespace SlonkArk
{
	constexpr int32 AllLines = (1 << (int32)EArkLine::Count) - 1;
	/** Hours till there is word of them; and days till there is nobody left in her to be found. */
	constexpr double WordHours = 72.0, DaysToFind = 90.0;

	/** Whether anybody got away from a world that burned so. (Of one that was taken, nobody did.) */
	SLONK_API bool Leaves(EBurnedBy Cause);

	/** The chart's stars from one of them (Home, by name: it is in the list, and is left out of what is seen from it: Ly 0, Rank 0). */
	SLONK_API TArray<FArkStar> Sky(const TArray<FArkPlace>& Chart, const FString& Home);
	/** Which of them they made for (Star; none, where there is no star to go to), and how loosely the book has it (Spare, Shift): a sun
	 *  to live by, none of ours, not too near to have been burned with the rest nor too far; one that the first two lines of the book
	 *  leave a choice about, and the whole of it does not, when there is such a one. */
	SLONK_API FArkCase Choose(const TArray<FArkStar>& Sky, uint32 Seed, const TSet<int32>& Not = {});
	/** Light-years she could go: to the star she went to, and some way on. */
	SLONK_API int32 Reach(const FArkStar& Went, const FArkCase& C);
	/** Which way over their sky, in eighths of a turn from the brightest star: 0..3. */
	SLONK_API int32 Side(double Off);
	/** Whether a star is one the book could mean, by one line of it; and by all that has been read, where nobody has been yet. */
	SLONK_API bool Fits(const FArkStar& S, const FArkStar& Went, const FArkCase& C, EArkLine Line);
	SLONK_API bool CouldBe(const TArray<FArkStar>& Sky, const FArkCase& C, int32 Star);
	/** Whether she could have got there at all, which is what the board lists: nobody has said more of it than that. */
	SLONK_API bool InReach(const TArray<FArkStar>& Sky, const FArkCase& C, int32 Star);
	SLONK_API int32 Left(const TArray<FArkStar>& Sky, const FArkCase& C);
	/** A line of the book; and a star as it stood in their sky, for the table. */
	SLONK_API FString LineText(const TArray<FArkStar>& Sky, const FArkCase& C, EArkLine Line);
	SLONK_API FString RowText(const FArkStar& S);
	SLONK_API FString SunsText(const FArkStar& S);

	/** How many are still in her, so many days after the book was opened: the other ship takes them off a load at a time, once she is there. */
	SLONK_API int32 PeopleAfter(const FArkCase& C, double Days);
	/** What became of the other ship, where she was the first to come. */
	SLONK_API FString RivalText(const FArkCase& C, const FString& Rival);

	/** The one way aboard that is safe, by what burned the world; and what is lost by any other. */
	SLONK_API EArkWay SafeWay(EBurnedBy Cause);
	/** People of theirs lost by a way aboard, crew of ours hurt by it, and the blow to the ship. */
	SLONK_API int32 LostBy(const FArkCase& C, EArkWay Way);
	SLONK_API int32 HurtBy(const FArkCase& C, EArkWay Way);
	SLONK_API float BlowBy(const FArkCase& C, EArkWay Way);
	/** She was gone aboard by some other way than the safe one; and by that has no engine any more. */
	inline bool IsHarmed(const FArkCase& C) { return C.Way != EArkWay::None && C.Way != SafeWay(C.Cause); }
	inline bool IsBroken(const FArkCase& C) { return C.Cause == EBurnedBy::Works && IsHarmed(C); }
	/** Our log has it right: it was put down rightly, or Starfleet's people have put it right since. */
	inline bool IsLogRight(const FArkCase& C) { return C.bSure || C.Said == (int32)C.Cause; }
	/** What the log has it was, as it stands now (as FInquestCase::Said). */
	inline int32 LogSays(const FArkCase& C) { return C.bSure ? (int32)C.Cause : C.Said; }
	/** What they were told was so. */
	inline bool KnowsTruth(const FArkCase& C) { return C.Word == EArkWord::True || (C.Word == EArkWord::Log && IsLogRight(C)); }

	/** Her lamps are out: those who were told to hide have been called, or been come to as they had feared; and nobody has told them yet
	 *  that it is long over. */
	inline bool IsHiding(const FArkCase& C, bool bHailed) { return C.Cause == EBurnedBy::Strangers && !KnowsTruth(C) && (C.Way == EArkWay::None ? bHailed : IsHarmed(C)); }

	/** What there is of her, as it stands now. */
	SLONK_API FString HerText(const FArkCase& C);
	/** What answers a hail; what is seen from outside, gone over; what is found aboard; and what happened, gone aboard wrong. */
	SLONK_API FString HailText(EBurnedBy Cause);
	SLONK_API FString LookText(EBurnedBy Cause);
	SLONK_API FString AboardText(const FArkCase& C);
	SLONK_API FString HarmText(EBurnedBy Cause);
	/** How they took what they were told. */
	SLONK_API FString ToldText(const FArkCase& C);

	/** Starfleet's regard at once, and when there is word. */
	SLONK_API int32 RegardNow(const FArkCase& C);
	SLONK_API int32 RegardLater(const FArkCase& C);
	SLONK_API FString WordText(const FArkCase& C, const FString& Star);
	SLONK_API const TCHAR* FateName(EArkFate Fate);
	/** "three thousand and some": how many there are, as anybody would say it. */
	SLONK_API FString PeopleText(int32 People);

	/** The case asked for with slonk.Ark.Cause (EBurnedBy), -1 for none. */
	SLONK_API int32 DevCause();

	/** The state kept in a mission's own numbers (FMission::Gauges), and taken out of them. */
	SLONK_API void Keep(const FArkCase& C, TArray<int32>& Out);
	SLONK_API FArkCase Taken(const TArray<int32>& In);
}

/** What is seen of her: a mile of a ship that nobody would build now, off the bow at the star she came to. The drum turns and the rest
 *  does not; there are a few lamps along her, and whether they are lit is for those aboard to say. */
UCLASS()
class SLONK_API AArk : public ASpaceTarget
{
	GENERATED_BODY()
public:
	AArk();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	/** (There are people in her. Nothing aboard our ship will let itself be fired at that.) */
	virtual float TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;
	virtual FString GetDisplayName() const override { return TEXT("The old ship"); }

	/** None till the ship is out of warp, well up and going slowly (asked again). */
	static AArk* Spawn(UWorld* World, AStarshipPawn* Ship, EBurnedBy Cause, bool bBroken, int32 MissionId);
	static AArk* FindByMission(UWorld* World, int32 MissionId);
	/** The lamps along her put out, or lit again. */
	void SetDark(bool bInDark) { bDark = bInDark; }
	bool IsDark() const { return bDark; }
	/** The fire that should not be in her engine, put out. */
	void PutOut() { bOut = true; }
	/** Her engine is lit with the ship alongside; or it goes, and the after part of her with it. */
	void Flare(bool bGoes);
	/** It is settled where they go: on, by her own engine, or nowhere in her. */
	void End(EArkFate InFate);
	bool IsOver() const { return EndAge >= 0.f; }

	int32 MissionId = -1;
	static constexpr double LongCm = 1.6e5;                     // a mile, near enough
	static constexpr double DrumCm = 2.6e4;                     // the drum's radius
	static constexpr double FarCm = 4.0e6;                      // so far off the ship has moved on, and finds her again where she comes to rest
	static constexpr double RestCmS = 2.0e4;
	static constexpr double LostSightCm = 1.0e9;
	static constexpr float TurnDegS = 7.9f;                     // (four turns in three minutes: half our weight at her rim)

private:
	static FVector Berth(const AStarshipPawn& Ship);
	static bool IsReady(const AStarshipPawn& Ship, double CmS);
	void Arrive(const FVector& At);
	void TakenRound(const AActor& World, const FQuat& Turn);
	bool IsViewTaken() const;

	UPROPERTY() TObjectPtr<USceneComponent> Frame;
	UPROPERTY() TObjectPtr<USceneComponent> Drum;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Hull;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> After;      // what is lost with the engine
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Ribs;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Lamps;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Wall;               // (the one across the middle of her, where there is one)
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Fire;
	UPROPERTY() TObjectPtr<UCapsuleComponent> Solid;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> LampMat;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> FireMat;
	TWeakObjectPtr<AStarshipPawn> Ship;
	EBurnedBy Cause = EBurnedBy::War;
	EArkFate Fate = EArkFate::Open;
	FVector OffShip = FVector::ZeroVector, Slid = FVector::ZeroVector;
	bool bDark = false, bArriving = true, bGone = false, bGoes = false, bOut = false;
	float ArriveAge = 0.f, FlareAge = -1.f, EndAge = -1.f, Bright = 0.f, Hot = 0.f, Waited = 0.f, Refused = 0.f, BeamCooldown = 0.f;
};
