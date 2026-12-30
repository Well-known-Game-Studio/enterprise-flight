// Slonk - an ambush: somebody who means to surprise us, how she gives herself away beforehand, when she strikes and when she
// thinks better of it, and what can be done about it besides shooting. And a call for help, which may be one, or be what it says.
// Nothing of the engine in it. (Who they are, and where they lie, is SnareComponent.h; what they do at the helm ShipConduct.h.)
#pragma once

#include "CoreMinimal.h"
#include "ShipMind.h"

enum class EStation : uint8;

namespace SlonkSnare
{
	/** One that follows us unseen; one that waits behind a world; and a ship that calls for help. */
	enum class EKind : uint8 { None, Shadow, Lurk, Call };
	enum class EStage : uint8 { Waiting, Struck, Found, Over };
	/** What gives her away. The last three speak for a ship that calls: that she is what she says. */
	enum class ESign : uint8 { Flicker, Wake, Follows, Trail, Carrier, Shelter, Repeats, Register, Reactor, Coached, Listed, Failing, Honest, Count };
	/** How it ended, when nobody struck and nobody was found: she thought better of it; we left her behind; she gave it up; we came
	 *  in time to a ship in trouble; and we did not. */
	enum class EEnd : uint8 { None, ThoughtBetter, LeftBehind, GaveUp, Helped, Late };
	enum class EProof : uint8 { Unclear, Hollow, Honest };

	/** Nobody strikes till this long (s) after what has been told of her was worth this much: there is always something to have gone by. */
	constexpr float GraceSeconds = 25.f, Telling = 0.25f;
	/** A ship that calls: as near as this is close enough for whoever lies by her, and for our people to be sent across; how long it
	 *  takes them; and how long she can wait. */
	constexpr double CloseCm = 6.0e6, AsideCm = 3.0e6;
	constexpr float AsideSeconds = 25.f, CallSeconds = 660.f;
	/** From within this her engines can be read. */
	constexpr double ReadCm = 3.0e8;
	/** As sure as this, and the officer on watch does not wait for the captain. */
	constexpr float Sure = 0.75f;

	/** How it is with us. */
	struct FNow
	{
		/** How quick our people are, 0 to 1, and what is left of the sensors' reach. */
		float Wits = 0.5f, Sensors = 1.f;
		bool bShields = false;
		/** We have left her behind; and nothing comes of it for as long as we are where she cannot follow, or have other things to do. */
		bool bLeft = false, bHeld = false;
		/** We are turning, and whoever follows us has to turn as well. */
		bool bTurning = false;
		/** Our worth in a fight against theirs, friends on both sides counted. */
		float Might = 1.f;
		/** To the ship that calls. */
		double RangeCm = 1.0e12;
	};

	class SLONK_API FSnare
	{
	public:
		/** bMeans: she means us harm, or the call is a false one. */
		void Begin(EKind InKind, SlonkMind::ETemper InTemper, bool bInMeans, int32 Seed);
		void Look(float Dt, const FNow& Now);
		/** She has been seen for what she is: by a sweep, a probe, or our own eyes. */
		void Show();
		/** Said into the dark: that we know she is there. The odds that she comes out, and whether she does. */
		float CallOdds(float Skill) const;
		bool CallOut(float Roll, float Skill);
		/** Asked of a ship that calls, something that only her captain would know. */
		EProof Prove(float Roll, float Skill);
		/** How often she has been asked, and whether we have heard enough. */
		int32 GetAsked() const { return Asked; }
		bool HasAnswered() const { return Told.Contains(ESign::Coached) || Told.Contains(ESign::Honest); }
		/** Told to a ship that calls, that we know her for what she is: the odds are those of calling into the dark. Whether anybody came out.
		 *  Said again with nothing new to go by, it is only noise. */
		bool Accuse(float Roll, float Skill);
		bool CanAccuse() const { return Told.Num() > Accused; }
		/** She was told so, and it was not true. */
		bool WasDoubted() const { return Accused >= 0 && !bMeans; }
		/** Seconds till there is any use in asking again. */
		float DeafLeft() const { return Deaf; }
		/** Near enough to a ship that calls to see it for ourselves: the next thing that her engines tell is told now. */
		void ReadEngines();

		EKind GetKind() const { return Kind; }
		EStage GetStage() const { return Stage; }
		EEnd GetEnd() const { return End; }
		bool MeansHarm() const { return bMeans; }
		bool IsOn() const { return Kind != EKind::None && Stage == EStage::Waiting; }
		/** What has been told of her, and how sure it makes us that there is somebody who means us harm, 0 to 1. */
		const TArray<ESign>& GetTold() const { return Told; }
		float Suspicion() const;
		/** Seconds since there was enough told to go by, and since it began. */
		float SinceFirst() const { return First; }
		float GetAge() const { return Age; }
		/** Of the time that it takes to get people across to her, how much is done, 0 to 1. */
		float Aside() const { return FMath::Clamp(AsideFor / AsideSeconds, 0.f, 1.f); }

		/** The signs that have not been spoken of yet: emptied by whoever speaks of them. */
		TArray<ESign> Signs;

	private:
		EKind Kind = EKind::None;
		EStage Stage = EStage::Waiting;
		EEnd End = EEnd::None;
		SlonkMind::ETemper Temper = SlonkMind::ETemper::Sly;
		FRandomStream Rng;
		bool bMeans = false;
		/** The signs still to come, in their order; and those told. */
		TArray<ESign> Left, Told;
		float Age = 0.f, NextSign = 0.f, StrikeIn = 0.f, First = 0.f, Waited = 0.f, CloseFor = 0.f, AsideFor = 0.f, Settle = 6.f, Deaf = 0.f;
		int32 Asked = 0;
		/** How much had been told of her when she was last accused; below nothing, that she has not been. */
		int32 Accused = -1;
		/** One is bolder than another: what our worth may be, with our shields up, for one that is in it for what there is to be had. */
		float Nerve = 0.9f;
		void Tell(ESign Sign);
		/** The next that can be told as things are. */
		bool TellNext(const FNow& Now);
		void Finish(EEnd How);
		bool Would(const FNow& Now) const;
	};

	/** What a sign is worth: above nothing that there is somebody, below it that there is not. */
	SLONK_API float WorthOf(ESign Sign);
	SLONK_API EStation StationOf(ESign Sign);
	/** What is said of it. At is where from us, World the world she lies behind, Caller the ship that calls. */
	SLONK_API FString SignText(ESign Sign, const FString& At, const FString& World, const FString& Caller, int32 Pick);

	/** Whether the straight way from one place to another goes through a ball. */
	SLONK_API bool IsBehind(const FVector& From, const FVector& To, const FVector& Centre, double Radius);
	/** Round a world, between the far side of it as seen from us (0) and a place beside us (1): Rel is where we are from its middle, Side any
	 *  way across that; Low is as near to its middle as the way goes, Off how far to that side of us it ends. */
	SLONK_API FVector Round(double At, const FVector& Rel, const FVector& Side, double Low, double Off);
	/** Off the mark at once, and gently at the end of it. */
	inline double Hurry(double U) { return 1.0 - FMath::Cube(1.0 - FMath::Clamp(U, 0.0, 1.0)); }

	/** What comes of itself, by whose space it is and how far from home: the chance of each, for one caller who would otherwise be a visitor. */
	struct FOdds { float Shadow = 0.f, Lurk = 0.f, Call = 0.f, False = 0.f; };
	SLONK_API FOdds OddsAt(const FVector& Ly);
	/** Seconds from one who lay in wait for us to the next: it is not to be a habit. (A ship in trouble keeps no such count.) */
	constexpr float ApartSeconds = 1500.f;
	/** Which of them it is, if any: Roll 0 to 1, SinceLast the seconds since anybody lay in wait. */
	SLONK_API EKind Draw(const FOdds& Odds, float SinceLast, float Roll);
}
