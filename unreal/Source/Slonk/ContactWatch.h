// Slonk - the watch: what the bridge knows of the ships about her, no more than her sensors have told it, and what the
// officer on watch says and does about them while the captain has other things to think of.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "ShipSystemsComponent.h"
#include "SpaceVessel.h"
#include "ContactWatch.generated.h"

/** How well a ship is known: something there, what she is, who she is. */
enum class EContactKnown : uint8 { Nothing, Contact, Kind, Name };

namespace SlonkWatch
{
	/** With whole sensors: how far off something is seen to be there, what it is can be made out, and its name read off its hull. */
	constexpr double SeeCm = 5.0e9, KindCm = 3.0e8, ReadCm = 2.5e6;
	/** With nothing threatening for this long, what the watch raised it lowers again; and after longer, it says so of a red alert. */
	/** Seconds without a shot of ours before our next is news again: the banks take that long to fill, and longer when hurt. */
	constexpr float FireSeconds = 30.f;
	constexpr float QuietSeconds = 40.f, ClearSeconds = 60.f;
	/** An order to stand down is not gone against for this long, whatever strikes the ship. */
	constexpr float OrderSeconds = 10.f;

	/** How much of a threat she is: a known foe lying quiet, one coming on, one charging, one firing. */
	enum class ELevel : uint8 { None, Foe, Closing, Charging, Firing };

	/** One ship as the sensors have her now. */
	struct FSeen
	{
		uint32 Id = 0;
		/** Where she is, in our own axes (cm). */
		FVector Local = FVector::ZeroVector;
		FString Name, Kind;
		/** She tells anybody who asks who she is. */
		bool bDeclares = true;
		bool bFoe = false;
		/** We have scanned her; or she is in the science log from another day, and is known again once she can be made out. */
		bool bScanned = false, bOnFile = false;
		/** We have just found her out, where she lay hidden. */
		bool bFound = false;
		/** Cloaked: no more than a distortion of space, or nothing. */
		bool bTrace = false, bHidden = false;
		/** It is the echo of a sweep of ours, and we were looking for it. */
		bool bSwept = false;
		EVesselPosture Posture = EVesselPosture::Passive;
	};

	/** Our own ship, for the officer on watch. */
	struct FShip
	{
		EAlertState Alert = EAlertState::Green;
		bool bAtWarp = false;
		/** Landed, or down in a world's air: strangers going about their own business are not worth a word. */
		bool bLow = false;
		/** An officer has the conn: the captain is about the ship, or off it. */
		bool bCaptainAway = false;
		/** 0 to 1: how quick the officer on watch is. */
		float Wits = 0.5f;
		/** We are firing on a ship. */
		bool bFiring = false;
		/** What is left of the sensors' reach. */
		float Sensors = 1.f;
	};

	/** One ship as the bridge has her. */
	struct FHeld
	{
		uint32 Id = 0;
		int32 Number = 0;
		EContactKnown Known = EContactKnown::Nothing;
		FVector Local = FVector::ZeroVector;
		FString Name, Kind;
		bool bDeclares = true, bFoe = false, bTrace = false, bOnFile = false, bFound = false;
		EVesselPosture Posture = EVesselPosture::Passive;
		/** What has been said of her: that she is there, what she is, and the worst she was seen at. */
		bool bTold = false, bKindTold = false;
		/** She was made out before, went, and has come back. */
		bool bBack = false;
		ELevel Answered = ELevel::None;
		float Noticing = 0.f, Since = 0.f;
		/** A ripple that somebody has still to make something of, as it takes time to: told of by and by, though she be in the open by then. */
		bool bRipple = false;

		double RangeCm() const { return Local.Size(); }
		/** What she is about, as far as it concerns us. */
		ELevel Level() const;
		/** One that would do us harm, made out for what she is, whatever she is about and however far off. */
		bool IsFoe() const { return !bTrace && bFoe && Known >= EContactKnown::Kind; }
		/** What she goes by in a list, and as the one a sentence is about. */
		FString Label() const;
		FString Subject() const;
	};

	struct FLine { EStation From = EStation::Tactical; FString Text; int32 Grade = 0; };

	/** "off the port bow", "dead astern", "above us". */
	SLONK_API FString SayBearing(const FVector& Local);
	/** "40,000 km", to two figures. */
	SLONK_API FString SayRange(double Cm);
	/** "a Klingon D7", "an Orion raider". */
	SLONK_API FString WithArticle(const FString& Kind);
	SLONK_API FString KindOf(const ASpaceVessel& V);
	SLONK_API FString KindOf(EStarshipClass Class);

	/** The watch itself: ships seen in, what is said and what is done out. Nothing of the engine in it. */
	class SLONK_API FWatch
	{
	public:
		void Look(float Dt, TConstArrayView<FSeen> Seen, const FShip& Ship);
		/** A hit. Facing -1 has no place (pressure, a scripted hit); By 0 is nobody known; Left is what the shield there has. */
		/** (A blast is something that went up beside us, and nobody's fire.) */
		void Struck(int32 Facing, uint32 By, float Left, bool bShieldsUp, bool bBlast = false);
		/** The captain's own order: the watch does not go against it for anything it has already seen. */
		void CaptainSets(EAlertState Alert);
		/** There is nobody to be seen, and all the same enough to be going on with (Snare.h): the shields go up, and stay up while it is so. */
		void ExpectRipple() { SinceRipple = 0.f; }
		void Uneasy(bool bNow) { bUneasy = bNow; if (!bNow) { bToldUneasy = false; } }

		const FHeld* Find(uint32 Id) const { return Held.FindByPredicate([Id](const FHeld& H) { return H.Id == Id; }); }
		const TArray<FHeld>& Contacts() const { return Held; }
		/** The worst of them, the nearest of the worst; null with none. */
		const FHeld* Threat() const;
		ELevel Worst() const { const FHeld* H = Threat(); return H ? H->Level() : ELevel::None; }

		/** What came of it since these were last emptied. */
		TArray<FLine> Lines;
		bool bRaise = false, bStandDown = false;

	private:
		TArray<FHeld> Held;
		/** Those that went from the board in the last ten minutes: who comes back is not somebody new. */
		TArray<FHeld> Gone;
		int32 LastNumber = 0;
		/** The alert is the watch's own raising. */
		bool bRaised = false;
		bool bHadThreat = false, bSaidClear = false;
		float Quiet = 0.f, SinceOrder = 1000.f, SinceHit = 1000.f, SinceShieldTold = 1000.f, SinceRipple = 1000.f, SinceFired = 1000.f, Gather = 0.f;
		bool bUneasy = false, bToldUneasy = false;
		/** Green by the captain's order; and the order was given with our own guns going, which are then no news. */
		bool bGreenOrdered = false, bFireKnown = false;
		// Hits since the last look.
		bool bStruck = false, bStruckPlaced = false, bStruckBare = false, bStruckBlast = false;
		int32 StruckFacing = -1; uint32 StruckBy = 0; float StruckFor = 0.f;
		float FacingLeft[4] = { 1.f, 1.f, 1.f, 1.f };
		/** What has been said of each shield: nothing, that it is low, that it is gone. */
		int32 FacingTold[4] = { 0, 0, 0, 0 };

		void Say(EStation From, const FString& Text, int32 Grade) { Lines.Add({ From, Text, Grade }); }
		/** The end of a line that raises the shields, when it does. */
		FString Raise(const FShip& Ship);
		void Threats(float Dt, const FShip& Ship);
		void Strangers(float Dt, const FShip& Ship);
		void Hits(float Dt, const FShip& Ship);
	};

	/** Seconds for an officer of these wits to see a thing for what it is. */
	inline float Delay(float Wits) { return FMath::Lerp(2.4f, 0.5f, FMath::Clamp(Wits, 0.f, 1.f)); }
}

UCLASS(ClassGroup = (Slonk))
class SLONK_API UContactWatchComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	UContactWatchComponent();
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** The Enterprise's watch, from wherever the captain is (null with no ship). */
	static UContactWatchComponent* Of(const UObject* Context);
	/** How far off it is, to its nearest side: what every display and every officer says of a ship. */
	static double RangeCm(const AActor* From, const AActor* A);
	/** What the bridge calls it: a ship as well as she is known, anything else by its name. */
	static FString Label(const UObject* Context, const AActor* A);
	/** How well the bridge knows it: anything but a ship that keeps to herself, as well as can be. */
	static EContactKnown KnownOf(const UObject* Context, const AActor* A);
	/** Whether the bridge has it at all: everything but a ship that keeps to herself and has not been seen. */
	static bool Has(const UObject* Context, const AActor* A);

	const SlonkWatch::FHeld* Find(const AActor* A) const;
	const SlonkWatch::FWatch& Get() const { return Watch; }
	/** The worst threat there is, and who she is. */
	const SlonkWatch::FHeld* Threat(AActor** OutActor = nullptr) const;
	/** Somebody means us harm at this moment, and not merely lies there. */
	bool IsThreatened() const { return Watch.Worst() >= SlonkWatch::ELevel::Closing; }

	/** The scanner has done with her: there is no more doubt who she is. */
	void NoteScan(const AActor* A) { if (A) { Note(A).bScanned = true; } }
	/** She was hidden and is found: we know what she is, and that she shimmers on her way out of it is no news. */
	void NoteFound(const AActor* A) { if (A) { FNote& N = Note(A); N.bScanned = N.bFound = true; Watch.ExpectRipple(); } }
	void Struck(int32 Facing, const AActor* By, float Left, bool bShieldsUp, bool bBlast = false);
	void CaptainSets(EAlertState Alert) { Watch.CaptainSets(Alert); }
	void Uneasy(bool bNow) { Watch.Uneasy(bNow); }

private:
	SlonkWatch::FWatch Watch;
	/** What each ship goes by in the watch (a number no other ever has), and whether we have scanned her or have her on file. */
	struct FNote { uint32 Id = 0; bool bScanned = false, bOnFile = false, bFound = false; };
	TMap<TWeakObjectPtr<const AActor>, FNote> Notes;
	uint32 LastId = 0;
	FNote& Note(const AActor* A);
	TMap<uint32, TWeakObjectPtr<AActor>> Actors;
	float Timer = 0.f;
	int32 TorpedoesSeen = 0;
	void Look(float Dt);
};
