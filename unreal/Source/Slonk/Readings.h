// Slonk - readings: what there is at a star that is on nobody's chart till the sensors come upon it. What it is and where, how it is
// told of before anybody knows what it is, what it turns out to be, and what comes of whatever is done about it.
// Nothing of the engine in it. (The things themselves, and what the officers say of them as it happens, are ReadingsComponent.h.)
#pragma once

#include "CoreMinimal.h"
#include "Standing.h"

namespace SlonkReadings
{
	/** A probe of ours that fell silent; one that somebody has set to watch a world; a dead ship; a rock that nobody has charted; something on
	 *  the ground; and nothing at all, that looked like something. */
	enum class EKind : uint8 { LostProbe, SpyProbe, Wreck, Rock, Ground, Ghost, Count };
	/** How far we are with it. */
	enum class EState : uint8 { Unseen, Noticed, MadeOut, Settled };
	/** What has become of it: it is aboard; its memory was read; its people were told; it has a name; we let it be; it went, or was nothing; it was
	 *  destroyed. */
	enum class EEnd : uint8 { None, Taken, Read, Told, Named, Left, Gone, Destroyed };
	/** What somebody's probe does when it finds itself looked at: it runs, blows itself up, hides, calls its people, or says whose it is. */
	enum class EAct : uint8 { Runs, Blows, Hides, Calls, Answers };
	/** What ended a ship. */
	enum class ECause : uint8 { Storm, Reactor, Fight, Boarded, Struck, Nobody, Count };

	/** A world, as far as it matters to what may be about it. */
	struct FWorld
	{
		FString Name;
		bool bGround = false, bPeople = false, bStation = false;
		/** There is something on its ground that somebody would come to see (Landmarks.h). */
		bool bLandmarks = false;
	};

	struct FThing
	{
		EKind Kind = EKind::Ghost;
		/** Which of the system's worlds it is by. */
		int32 World = 0;
		int32 Seed = 0;
		/** What it goes by in our own records, from one visit to the next: the star, the world, and when, if it is not always there. */
		FString Key;
		/** Whose it is (somebody's probe, a wreck), and which of their designs: of ours 0 to 2, of theirs 0 to 11, as the probes are listed. */
		SlonkPowers::EPower Whose = SlonkPowers::EPower::None;
		int32 Design = 0;
		EStarshipClass Class = EStarshipClass::Freighter;
		ECause Cause = ECause::Nobody;
		/** Years since it was sent, or lost; and whether its memory is whole. */
		int32 Years = 0;
		bool bWhole = true;
		/** From the middle of its world: which way, and how far up, in radii of it. */
		FVector Dir = FVector::ForwardVector;
		double Up = 0.5;
		/** A rock's, cm. */
		double RadiusCm = 0.0;
		/** What it is called, once that is known: a ship by the name on her hull. */
		FString Name;
	};

	/** What comes and goes stays this long (stardates: a day each). */
	constexpr double SeasonDays = 40.0;
	/** No more than so many of each at one star. */
	constexpr int32 MostLasting = 3, MostSpies = 2, MostGhosts = 1;
	inline int32 SeasonOf(double Stardate) { return FMath::FloorToInt(Stardate / SeasonDays); }

	/** Everything that there is to be found at a star, the same whenever it is asked within a season: always something. Ly is where the star is, in
	 *  light-years from home: in an empire's space it is theirs who look. */
	SLONK_API TArray<FThing> At(const FString& Star, int32 SystemSeed, TConstArrayView<FWorld> Worlds, const FVector& Ly, int32 Season);
	/** One of a kind, by itself. */
	SLONK_API FThing Make(EKind Kind, int32 Seed, const FVector& Ly = FVector::ZeroVector);

	/** What the sensors make of it while nobody knows what it is. */
	SLONK_API FString Hint(const FThing& T);
	/** What it is listed as, once it is made out. */
	SLONK_API FString NameOf(const FThing& T);
	/** What the science officer says of it then, and what there is to be done about it. */
	SLONK_API FString MadeOut(const FThing& T, const FString& World);
	/** What a scan has to say of it: one that it would notice, or a quiet one. */
	SLONK_API TArray<FString> Facts(const FThing& T, const FString& World, bool bOpen);
	/** What it is worth to science to have made it out. */
	SLONK_API int32 PointsFor(EKind Kind);

	SLONK_API EAct ActOf(const FThing& T);
	/** How long till it has done what it does (s). */
	SLONK_API float SecondsTo(EAct Act);
	/** What the science officer says as it begins. */
	SLONK_API FString Alarm(const FThing& T);

	/** What is done, in full: what the log has of it, what Starfleet and its owners think of that, and what it is worth to science. */
	struct FOutcome { FString Text; int32 Points = 0, Starfleet = 0; float Owners = 0.f; };
	/** It is aboard. bKnew: whoever it belongs to was told that we were at it. */
	SLONK_API FOutcome Taken(const FThing& T, const FString& World, bool bKnew);
	/** Its memory was read where it is. Elsewhere is something that it knew of, and is told with it. */
	SLONK_API FOutcome Read(const FThing& T, const FString& World, const FString& Elsewhere);
	/** Her people were told of a wreck. */
	SLONK_API FOutcome Told(const FThing& T, const FString& World);

	/** So near (cm), and with so clear a view of it, it is seen for what it is without any scan. */
	constexpr double EyeCm = 6.0e6;
	/** From within this a scan can be made of it; and it is come upon within this of its world's middle, or so many of that world's radii. */
	constexpr double ScanCm = 1.0e9, NoticeCm = 8.0e9;
	constexpr double NoticeRadii = 9.0;
	/** Seconds near a world before its secrets begin to tell, for an officer of these wits; and at least so long between two of them. */
	inline float SecondsToNotice(float Wits, int32 Seed) { return FMath::Lerp(70.f, 22.f, FMath::Clamp(Wits, 0.f, 1.f)) * (0.75f + 0.5f * float((uint32)Seed % 101u) / 100.f); }
	constexpr float BetweenSeconds = 150.f;
	/** How long a search of the whole system takes, and the work on a thing (s). */
	constexpr float SearchSeconds = 20.f, TakeSeconds = 6.f, ReadSeconds = 9.f;
	/** From within this its memory can be read by radio; and it can be taken aboard. */
	constexpr double ReadCm = 1.0e8, TakeCm = 1.0e8;
	/** One that blows itself up hurts whoever is nearer than this. */
	constexpr double BlastCm = 2.5e6;
	constexpr float BlastDamage = 60.f;

	/** Which way from its world's middle it is put, when it is to be seen from where we are (From, a way of length 1): where it would be, if that
	 *  is on our side, or as far round toward it as can be seen. */
	SLONK_API FVector InSight(const FVector& Dir, const FVector& From);
}
