// Slonk - a ship's mind: what another captain makes of us, when they warn, fight, run or give in, what they say, and how they
// fly while they are about it. Nothing of the engine in it, so a whole fight can be played out in a test.
#pragma once

#include "CoreMinimal.h"
#include "SpaceVessel.h"

namespace SlonkMind
{
	/** How a captain takes trouble: runs and cries for help; keeps clear; stands on the law; answers a blow with a blow; strikes
	 *  from hiding and is gone; or counts what there is in it. */
	enum class ETemper : uint8 { Meek, Wary, Steady, Proud, Sly, Greedy };
	/** Whose words they are. */
	enum class EVoice : uint8 { Starfleet, Klingon, Romulan, Orion, Andorian, Vulcan, Tellarite, Trader, Stranger, Count };
	enum class EMood : uint8 { Calm, Warning, Fighting, Leaving, Yielded };
	/** What the helm is to do: her own business; lie with her bow to them; attack; get away. */
	enum class EMove : uint8 { Own, Stand, Attack, Away };
	enum class ESay : uint8 { KeepOff, Locked, Protest, Fight, Help, Leave, Yield, Truce, Refuse, Satisfied, Won, Greet, Betrayed, Ambush, Caught, Scanned, Looked, Count };
	/** What we can say to her: a greeting; that we mean no harm, or will hold our fire; that she is to stand down; that we are going;
	 *  and that we strike to her. */
	enum class EHail : uint8 { Greet, Peace, StandDown, Withdraw, Strike, Count };

	/** What a ship of a class is in a fight, and what her captain is. */
	struct SLONK_API FNature
	{
		ETemper Temper = ETemper::Wary;
		EVoice Voice = EVoice::Stranger;
		float Hull = 400.f, Shields = 300.f;
		/** Damage a second while the beam is on, how long it is on, and how long between. */
		float BeamDps = 12.f, BeamSeconds = 1.6f, BeamPause = 3.f;
		double BeamCm = 1.6e6;
		/** None with no damage in it. */
		float TorpedoDamage = 0.f, TorpedoSeconds = 9.f;
		/** A great ship lies off and fires all round; the others make runs, and fire ahead. */
		bool bGreat = false;
		bool bCloaks = false;
		double SpeedCmS = 4.5e4, AccelCmS2 = 2.0e4;
		float TurnRate = 1.1f;
		/** Seconds between telling somebody to go and making them; and from the order to fire to the first shot. */
		float Patience = 25.f, ArmSeconds = 3.f;
		/** How near she will have a ship she has no love for. */
		double SpaceCm = 3.0e7;
		/** What is left of the hull when she breaks off, and when she gives in (0: she never does). */
		float BreakAt = 0.35f, YieldAt = 0.f;
		FLinearColor Weapon = FLinearColor(1.f, 0.55f, 0.15f);
		/** How soon her gunners have found one again that is thrown about (1/s, GunAim.h): the more, the less good it does. */
		float Aim = 0.75f;
		/** Whoever is further off than this has got away from her, unless she comes up with them again. */
		double FarCm() const { return SpaceCm * 1.5 + 2.0e7; }
		bool IsArmed() const { return BeamDps > 0.f || TorpedoDamage > 0.f; }
		/** What she is worth in a fight, by what she deals and what she can take. */
		float Might() const;
		static float MightOf(float DamagePerSecond, float Stands) { return FMath::Sqrt(FMath::Max(DamagePerSecond, 0.f) * FMath::Max(Stands, 0.f)); }
	};
	SLONK_API FNature NatureOf(EStarshipClass Class, int32 Seed);
	/** How much more than her size a ship takes, to stand up to our guns for a while; and so how much more others' weapons do to one
	 *  another than to us, or two of them would be at it all day. */
	constexpr float Stout = 2.6f;

	/** The other ship, as this one sees her. */
	struct FOther
	{
		double RangeCm = 1.0e12;
		/** Her weapons are locked on us. */
		bool bLocked = false;
		/** Her sensors are on us, and she makes no secret of it. */
		bool bScans = false;
		/** At warp, or no longer to be seen. */
		bool bGone = false;
		/** Somebody who is at us with her has us in sight, and tells her. */
		bool bTold = false;
		/** She can fight no more. */
		bool bBeaten = false;
		/** Her worth in a fight against ours, friends on both sides counted: 1 is even. */
		float Might = 1.f;
	};

	/** This ship herself. */
	struct FOwn
	{
		float Shields = 1.f, Hull = 1.f;
		/** She has something left to shoot with; and no engine left at all. */
		bool bArmed = true, bAdrift = false;
		/** What her people, and she, think of the other: -1 a sworn enemy, 1 a friend. */
		float Regard = 0.f;
		/** In space her people call their own. */
		bool bHome = false;
	};

	class SLONK_API FMind
	{
	public:
		// (InSpent: how long there has been nothing aboard to fire, which is so whoever she is up against.)
		void Begin(const FNature& InNature, int32 Seed, float InSpent = 0.f);
		/** She was hit by the other: Share is what it took of all she can take. */
		void Struck(float Share);
		void Think(float Dt, const FOther& Other, const FOwn& Own);
		/** What the odds are that she will take it, 0 to 1, with somebody of this skill (0 to 1) speaking for us. */
		float Odds(EHail Hail, float Skill, const FOther& Other, const FOwn& Own) const;
		/** We have said it. Roll is 0 to 1; whether she took it. */
		bool Hear(EHail Hail, float Roll, float Skill, const FOther& Other, const FOwn& Own);
		/** Whether there is any sense in saying it, as things stand; and whether she will listen to it now. */
		static bool HasSense(EHail Hail, EMood With);
		bool CanHear(EHail Hail) const { return Deaf <= 0.f && HasSense(Hail, Mood); }
		/** She has said what she came to say, and waits for our answer to it, if we are nobody she would have so near. */
		void Meet(const FOther& Other, const FOwn& Own);
		/** A ship of her own people's has been fired on within her sight. */
		void Alarmed();
		/** She has been asked to fight the other, and does till the other is beaten, or gone, or she is told to leave off: she warns
		 *  nobody, and does not make it up because it has gone quiet. She still breaks off when she is hurt. */
		void Ordered();
		/** That is over: she is about her own business again. */
		void Released();
		/** She has lain in wait for the other, and strikes: her weapons are up already, but for these seconds. */
		void Spring(float Arm);
		/** She has been found where she lay, and has to say something; or goes, if it is no longer worth her while. With no harm meant (she was
		 *  only to watch), it comes to nothing worse than words. */
		void Caught(const FOther& Other, bool bHarm = true);
		/** She has been scanned from end to end. Whether that was against her word, and she has something to say of it. */
		bool Looked(const FOther& Other, const FOwn& Own);
		/** She would have something to say to being scanned: none of Starfleet's would, nor one who has given leave, nor a friend. (The
		 *  easy-going have a word for anybody, and an ally may well wonder.) */
		bool MindsScan(const FOwn& Own) const { return Nature.Voice != EVoice::Starfleet && !bLeave && Own.Regard < (IsEasy() || Nature.Voice == EVoice::Andorian ? 0.8f : 0.35f); }
		/** And would do something about it, and not only remark on it. */
		bool ResentsScan(const FOwn& Own) const { return MindsScan(Own) && !IsEasy() && Own.Regard < 0.35f; }
		/** She does what she can to keep our sensors out. */
		bool IsJamming() const { return Mood == EMood::Warning && bScanWarned && !bLooked; }
		bool IsOrdered() const { return bOrdered; }
		bool IsEasy() const { return Nature.Temper == ETemper::Steady || Nature.Temper == ETemper::Meek; }
		/** It has been agreed that there is to be no more of it, or was let be. */
		bool HasTruce() const { return Truce > 0.f && (Mood == EMood::Calm || Mood == EMood::Leaving); }
		/** She has been hit, or one of her own has, and she has not thought about it yet. */
		bool HasBlow() const { return bStruck || bAlarmed; }

		const FNature& GetNature() const { return Nature; }
		EMood GetMood() const { return Mood; }
		float SpentFor() const { return Spent; }
		/** Nothing she carries has been fit to fire for longer than it takes to bring power round to it. */
		bool IsSpent() const { return Spent >= 6.f; }
		EMove GetMove() const { return Move; }
		bool ShieldsUp() const { return bShields; }
		/** Her weapons are up and she means to use them. */
		bool WeaponsFree() const { return Mood == EMood::Fighting && ArmLeft <= 0.f; }
		bool IsArming() const { return Mood == EMood::Fighting && ArmLeft > 0.f; }
		/** Out of sight is where she wants to be, just now. */
		bool WantsCloak() const { return bCloak; }
		/** It was we who fired first. */
		bool WeBegan() const { return bWeBegan; }
		/** She gave in, and was let live. */
		bool WasSpared() const { return bSpared; }
		/** She gave in, and was fired on all the same. */
		bool WasBetrayed() const { return bBetrayed; }
		/** Seconds since she was last hit. */
		float SinceHit() const { return SinceStruck; }
		/** Seconds left before she does something about us (0 with nothing of the kind). */
		float PatienceLeft() const { return Mood == EMood::Warning && bWillAct ? FMath::Max(Patience, 0.f) : 0.f; }
		/** She has said something and waits for what we say to it. */
		bool AwaitsAnswer() const { return bAwaits; }
		/** Seconds till she will listen again, after saying no. */
		float DeafLeft() const { return Deaf; }

		/** What she has said since this was last emptied. */
		TArray<ESay> Says;

	private:
		FNature Nature;
		EMood Mood = EMood::Calm;
		EMove Move = EMove::Own;
		bool bShields = false, bCloak = false, bWeBegan = false, bSpared = false, bBetrayed = false, bAwaits = false;
		/** Her patience running out will come to something: she is not only telling us. */
		bool bWillAct = false;
		bool bStruck = false, bToldLocked = false, bAlarmed = false, bOrdered = false;
		/** She has spoken of being scanned; it is what she warns us of; she was scanned all the same; and we may, as she has said since. */
		bool bToldScanned = false, bScanWarned = false, bLooked = false, bLeave = false;
		float ScannedFor = 0.f;
		/** Found where she lay in wait, she has no surprise to count on, and waits to hear what we make of it. */
		bool bCaught = false, bOnlyWatched = false;
		/** How long the other has been out of her reach. */
		float FarFor = 0.f;
		float Taken = 0.f, SinceFirst = 1000.f, SinceStruck = 1000.f, InMood = 0.f, Patience = 0.f, ArmLeft = 0.f;
		float LockedFor = 0.f, Content = 0.f, Truce = 0.f, Deaf = 0.f, CloakLeft = 0.f;
		/** Seconds for which nothing she carries has been fit to fire. */
		float Spent = 0.f;
		int32 Refusals = 0;
		/** How often we have said that we are going, and are still here. */
		int32 Promises = 0;

		void Enter(EMood To);
		void Say(ESay What) { Says.Add(What); }
		void Warn(ESay What, bool bAct);
		void Fight();
		void Leave(ESay What);
		void Yield();
		void Peace(ESay What, float Seconds);
		/** What she does about a first blow. */
		void Provoked(const FOther& Other, const FOwn& Own);
		/** The other is nearer than she will have it. */
		bool Unwelcome(const FOther& Other, const FOwn& Own, double Margin = 1.0) const;
		bool WouldFire(const FOther& Other) const;
		/** She has weapons, and they work: or are only waiting for power to be brought round from the other engine, which takes some seconds. */
		bool Able() const { return Nature.IsArmed() && !IsSpent(); }
		/** The same, of one that has been found out: most of them had counted on the surprise. */
		bool Dares(const FOther& Other) const { return WouldFire(Other) && !bOnlyWatched && !(bCaught && Nature.Temper != ETemper::Proud && Other.Might > 0.9f); }
	};

	/** The helm in a fight. All of it is as seen from the other ship: where she is from it, and how she moves past it. */
	class SLONK_API FHelm
	{
	public:
		void Begin(int32 Seed) { Rng.Initialize(Seed); bBegun = false; }
		/** Rel and Vel are moved on by Dt; OutFace is where her bow should be. Keep is as near as she may come to the other's middle. */
		void Fly(float Dt, const FNature& Nature, EMove Move, double Keep, FVector& Rel, FVector& Vel, FVector& OutFace, float Thrust = 1.f);
		bool IsRunIn() const { return bIn; }
	private:
		FRandomStream Rng;
		FVector Goal = FVector::ZeroVector, From = FVector::ForwardVector, Around = FVector::UpVector;
		EMove Last = EMove::Own;
		bool bBegun = false, bIn = true;
		float Leg = 0.f;
		void NextLeg(const FNature& Nature, double Keep, const FVector& Rel, const FVector& Vel);
	};

	/** What she says, in her own people's way of saying it. Pick chooses among the ways there are. */
	SLONK_API FString Speech(EVoice Voice, ESay What, int32 Pick);
	/** What we say, for the list and for the log. */
	SLONK_API FString HailText(EHail Hail, EMood Mood);
}
