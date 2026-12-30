// Slonk - the same hand: who it was that burned a world, told by the calendars of those who live round about. The rules of the
// mission of that kind (Missions.h, EMissionKind::Hand): what each people has written down of the night that a new star came, which
// of them had it written down before its light can have got to them, how they keep that night, and what comes of how they are asked
// about it, of what they are told and of what is done about it. And where nobody had it too soon, what it was that went by. Design
// in docs/missions-design.md.

#pragma once

#include "CoreMinimal.h"
#include "Ark.h"

enum class ETechAge : uint8;

/** A people who may have something written: where they live (as it is called), how far that is from the world that burned, and how
 *  long a year of theirs is. */
struct FHandWitness
{
	FString World;
	double Ly = 0.0, YearDays = 365.25;
	ETechAge Age;
	/** Known to us, and in our own library, in our own years. */
	bool bOurs = false;
	/** They have met us before this. */
	bool bMet = false;
};

/** What one of them has written: so many of their years since the night of the star. */
struct FHandRow
{
	int32 Tenths = 0;                 // light-years from the world that burned, in tenths
	int32 YearTenths = 3653;          // a year of theirs, in tenths of our days
	int32 Count = 0;                  // years of theirs since the night
	int32 Age = 0;
	bool bOurs = false;
	double Ly() const { return Tenths / 10.0; }
	/** The same in our own years, to the nearest. */
	int32 YearsAgo() const { return FMath::RoundToInt32(Count * (YearTenths / 10.0) / 365.25); }
	/** When it must have burned, for them to have seen it on the night that its light got to them: years ago. */
	double Burned() const { return YearsAgo() + Ly(); }
	bool operator==(const FHandRow& O) const { return Tenths == O.Tenths && YearTenths == O.YearTenths && Count == O.Count && Age == O.Age && bOurs == O.bOurs; }
};

/** How they keep the night, those who did it: as a feast, and nobody knows what for; as nothing, by order; as a night of mourning,
 *  with every lamp out; or as a victory. */
enum class EHandKept : uint8 { Forgotten = 0, Hidden, Mourned, Proud, Count };

/** Why they had done it: a ship was being built there that nobody could account for; it was an answer to somebody; it was the wrong
 *  star; or they wanted the place. */
enum class EHandWhy : uint8 { Fear = 0, Answer, Mistake, Want, Count };

/** How they are asked: those who lead them are called, and asked; among them, dressed as they are; by night, where it is written
 *  down, and nobody asked; or as guests, on the night. */
enum class EHandWay : uint8 { None = 0, Ask, Among, Papers, Guests, Count };

/** Who of them is told what is known: nobody has been yet; all of them; those who keep it, or who lead them; nobody. */
enum class EHandWord : uint8 { Unsaid = 0, All, Few, None, Count };

/** What it comes to: those who got away are told who it was; those who did it look after what is left; it goes to Starfleet, and
 *  there it stays; or it is left out of the log. That it was nobody who lives here. Gone away from; never found. And of what went by:
 *  to Command by hand; or those on its way are warned. */
enum class EHandFate : uint8 { Open = 0, Bring, Amends, Log, Quiet, Nobody, Left, Missed, Coded, Warned, Count };

struct FHandCase
{
	EBurnedBy Cause = EBurnedBy::Strangers;     // (Strangers, or Taken: then it was none of them)
	int32 Years = 2400;                         // since it burned, to the year
	int32 Who = INDEX_NONE;                     // whose hand it was, in the rows
	TArray<FHandRow> Rows;                      // in the order that they are read in: ours first, that nobody has to read
	int32 Read = 0, Been = 0;                   // the rows that have been read, and the worlds that have been gone to (bits)
	bool bOurYears = false;                     // all of it has been put in our own years
	bool bWorked = false;                       // whose it could be has been worked out for the captain
	EHandKept Kept = EHandKept::Forgotten;
	EHandWhy Why = EHandWhy::Fear;
	bool bMet = false;                          // those who did it had met us before this
	bool bLooked = false, bHeard = false;       // their cities have been gone over from up here; and they have been listened to
	EHandWay Way = EHandWay::None;
	EHandWord Word = EHandWord::Unsaid;
	EHandFate Fate = EHandFate::Open;
	EAshesFate Place = EAshesFate::Sealed;      // what was done with the burned world
	EArkFate Kin = EArkFate::Open;              // where those who got away from it are (Open: there are none to be told)
	int32 Far = INDEX_NONE;                     // the star that is next on the way of what went by, in the chart's order
	bool bTraced = false;                       // it has been listened for along that way
	bool HasRead(int32 i) const { return (Read & (1 << i)) != 0; }
	bool HasBeen(int32 i) const { return (Been & (1 << i)) != 0; }
	bool operator==(const FHandCase& O) const
	{
		return Cause == O.Cause && Years == O.Years && Who == O.Who && Rows == O.Rows && Read == O.Read && Been == O.Been && bOurYears == O.bOurYears && bWorked == O.bWorked && Kept == O.Kept && Why == O.Why
			&& bLooked == O.bLooked && bHeard == O.bHeard && Way == O.Way && Word == O.Word && Fate == O.Fate && Place == O.Place && Kin == O.Kin && Far == O.Far && bTraced == O.bTraced && bMet == O.bMet;
	}
};

/** The rules, with nothing of the world or the ship in them. */
namespace SlonkHand
{
	/** Hours till there is word of what was done; days till the calendars are anybody's to buy; and how far round they are looked for. */
	constexpr double WordHours = 72.0, DaysToSale = 60.0, FarthestLy = 30.0;
	/** How many years too soon a night has to be for anybody to be sure of it; and the most peoples there are to read of. */
	constexpr double SureYears = 4.0;
	constexpr int32 MostRows = 8, MostTheirs = 6;

	/** Whether there is anybody to look for, or anything: a world that was burned from outside, or taken. */
	SLONK_API bool Asks(EBurnedBy Cause);
	/** A year of a world that goes round so far from a star of so many suns' mass, in our days. */
	SLONK_API double YearDays(double OrbitAu, double Suns);

	/** What each of them has written, whose hand it was, how they keep it and why it was: from those there are (Near), the years since
	 *  by the glass (to its hundred, or its ten) and a seed. Nobody in Not is it. Rather so that the first to have written of it is not
	 *  who it was. No rows, where nobody could have been it, or there are too few to tell by. */
	SLONK_API FHandCase Draw(const TArray<FHandWitness>& Near, EBurnedBy Cause, int32 ByTheGlass, uint32 Seed, const TSet<FString>& Not, TArray<FString>& OutWorlds);
	/** How the years by the glass are rounded. */
	inline int32 GlassUnit(int32 Years) { return Years < 1000 ? 10 : 100; }

	/** How many years sooner a row has it than anybody could have seen it there, by all the others that have been read. */
	SLONK_API double TooSoon(const FHandCase& C, int32 Row);
	/** Whose it is by what has been read: the one row that has it too soon, or none. */
	SLONK_API int32 Found(const FHandCase& C);
	SLONK_API int32 Unread(const FHandCase& C);

	/** What is written, a line for each people; what is found where it was not they; and how those who did it keep it, seen from up here
	 *  and listened to for a night. */
	SLONK_API FString RowText(const FHandCase& C, int32 Row, const FString& World);
	SLONK_API FString LookText(EHandKept Kept, bool bHuts = false);
	SLONK_API FString HearText(EHandKept Kept);
	/** The one way of asking that has an answer, by how they keep it; and what comes of any other. */
	SLONK_API EHandWay SafeWay(EHandKept Kept);
	inline bool IsHarmed(const FHandCase& C) { return C.Way != EHandWay::None && C.Way != SafeWay(C.Kept); }
	/** What they had written of why, read; it is lost by any way but the one. */
	inline bool HasBook(const FHandCase& C) { return C.Way != EHandWay::None && !IsHarmed(C); }
	/** All of them know what was done, whether or not they have been told by us; and it is no matter of pride to them: only then can
	 *  they be asked for anything. */
	inline bool IsAware(const FHandCase& C) { return C.Kept == EHandKept::Mourned || C.Kept == EHandKept::Proud || C.Word == EHandWord::All; }
	inline bool IsSorry(const FHandCase& C) { return C.Kept == EHandKept::Mourned || C.Word == EHandWord::All; }
	/** They live in huts, and have no squares to put anything up in; they are nobody's secret, having ships of their own or having met
	 *  us; and to call them, or come to dinner, was the first that they had heard of anybody. */
	SLONK_API bool HasHuts(const FHandCase& C);
	SLONK_API bool IsOpen(const FHandCase& C);
	inline bool IsFirst(const FHandCase& C) { return (C.Way == EHandWay::Ask || C.Way == EHandWay::Guests) && !IsOpen(C); }
	SLONK_API int32 HurtBy(EHandKept Kept);
	SLONK_API FString AskedText(const FHandCase& C);
	SLONK_API FString HarmText(EHandKept Kept, EHandWay Way);
	SLONK_API FString WhyText(const FHandCase& C);
	/** How they took what they were told. */
	SLONK_API FString ToldText(const FHandCase& C);

	/** Starfleet's regard at once, and when there is word. */
	SLONK_API int32 RegardNow(const FHandCase& C);
	SLONK_API int32 RegardLater(const FHandCase& C);
	/** The word itself: World is theirs who did it, Site the one that burned, Star the next on the way of what went by. */
	SLONK_API FString WordText(const FHandCase& C, const FString& World, const FString& Site, const FString& Star, const FString& Seller);
	SLONK_API const TCHAR* FateName(EHandFate Fate);

	/** The case asked for with slonk.Hand.Kept (EHandKept; 4 for a world that was taken), -1 for none. */
	SLONK_API int32 DevKept();

	/** The state kept in a mission's own numbers (FMission::Gauges), and taken out of them. */
	SLONK_API void Keep(const FHandCase& C, TArray<int32>& Out);
	SLONK_API FHandCase Taken(const TArray<int32>& In);
}
