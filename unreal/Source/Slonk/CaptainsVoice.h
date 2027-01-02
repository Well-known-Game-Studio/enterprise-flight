// Slonk - orders by voice: listens while the captain holds a key or a button, or all the time, has the net and the ear make words
// of it (VoiceNet, VoiceEar), and does what was said, asks whether it was that, or asks for it again. Off until it is chosen in the
// settings; the microphone is open only while somebody is listened to, and nothing that it hears is kept or leaves the computer. (What
// was made of it can be had in the log, for whoever wants to know why it was not understood: the console's `log LogSlonkVoice verbose`.)
// Design in docs/voice-design.md.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "CrewSpeech.h"
#include "Orders.h"
#include "SlonkSettings.h"
#include "VoiceTurn.h"
#include "CaptainsVoice.generated.h"

class AStarshipPawn;
namespace SlonkEar { class FNet; struct FHeard; }

DECLARE_LOG_CATEGORY_EXTERN(LogSlonkVoice, Log, All);

/** What the strip at the foot of the view shows of it. */
struct FVoiceReadout
{
	enum class EIs : uint8 { Away, Deaf, Early, Rests, Listens, Speaks, Thinks, Heard, Asks, Again, Muted, Hushed };
	EIs Is = EIs::Away;
	FString Words;
	float Level = 0.f;
	/** It does not listen just now, whatever else there is to say: one of the crew speaks. */
	bool bHushed = false;
};

/** Tests: a microphone that is none. */
struct FStandInMicrophone
{
	bool bThere = true, bOn = false;
	int32 Opened = 0;
	/** What it hears, at the rate of the net. */
	TArray<float> Gives;
};

UCLASS()
class SLONK_API UCaptainsVoice : public UActorComponent
{
	GENERATED_BODY()

public:
	UCaptainsVoice();
	virtual void TickComponent(float Dt, ELevelTick TickType, FActorComponentTickFunction* Fn) override;
	virtual void EndPlay(const EEndPlayReason::Type Why) override;

	/** The key, or the strip's button, goes down and comes up. Held, all of it is for the bridge; only touched, the next thing that is
	 *  said is. (Button: where it listens all the time, that one stops it and lets it go on again.) */
	void Press(bool bButton = false);
	void Release();
	/** What the captain says to "Did you say...?". */
	void Answer(bool bYes);
	FVoiceReadout Read() const;
	bool IsAsking() const { return Asked.Num() > 0; }

	/** A recording, as if it came from the microphone just now; false when it cannot be read. */
	bool Play(const FString& File);
	/** What was made of something that was said, and when that began: an answer is one only to a question that stood then. */
	void Made(const SlonkEar::FHeard& Heard, bool bCalled, double Began = TNumericLimits<double>::Max());
	/** Tests: the ship that is spoken to, and how it listens, where there is no player. */
	void StandIn(AStarshipPawn* Of, EVoiceOrders InHow);
	/** Tests: whether this window has the keyboard. */
	bool bStandInHere = true;
	TSharedPtr<FStandInMicrophone> StandInMicrophone;
	/** Tests: the crew, as UCrewSpeech::GateMicrophone has them. */
	TFunction<bool(ECaptainTalk)> StandInCrew;
	/** For how long a question stands; how long a microphone may give nothing at all; and after how long another is looked for. */
	float AskFor = 10.f, MicPatience = 4.f, MicEvery = 5.f;
	/** Tests: how many things were said, from beginning to end, and when the last of them was begun. */
	int32 Whole = 0;
	double WholeFrom = 0.0;

private:
	struct FGraph;
	class FMicrophone;
	AStarshipPawn* Ship() const;
	EVoiceOrders How() const;
	void Listen(float Dt);
	void Know();
	void Next();
	void Show(FVoiceReadout::EIs Is, const FString& Words, float Seconds);
	void Settle();
	/** Everything under way is forgotten: what was half said, what is being made out, and what was asked. */
	void Drop();
	/** Whether it is the ship that was spoken to till now (another one takes nothing over), and this window that the captain is at. */
	bool Same();
	bool Here() const;

	TSharedPtr<SlonkEar::FNet> Net;
	TSharedPtr<FMicrophone> Microphone;
	/** Everything that may be said, as it was when it was last looked for; and whether it is being made anew. */
	TSharedPtr<const FGraph> Graph;
	SlonkOrders::FAround Around;
	bool bMaking = false, bHearing = false, bMuted = false, bHeld = false, bMicFailed = false, bNoNet = false, bWasHere = true, bHushed = false;
	double NextLook = 0.0, HeldSince = 0.0;
	/** The microphone: when it last gave anything, and when one that failed is tried again. */
	double GaveAt = 0.0, MicAgain = 0.0;
	/** What is being made out belongs to this turn, or is dropped. */
	uint32 Turn = 0;
	TWeakObjectPtr<AStarshipPawn> Spoken;
	SlonkEar::FTurns Turns;
	SlonkEar::FToRate ToRate, PlayRate;
	struct FSaid { TArray<float> Sound; bool bCalled = false; double Began = 0.0; };
	TArray<FSaid> Waiting;
	/** What was asked about, till it is answered or forgotten. */
	TArray<SlonkOrders::FOrder> Asked;
	double AskedAt = 0.0, LapsedAt = 0.0;
	FVoiceReadout::EIs Shown = FVoiceReadout::EIs::Rests;
	FString ShownWords;
	double ShownTill = 0.0, ShownAt = 0.0;
	/** When one of the crew was last speaking. */
	double HushedAt = 0.0;
	/** What is left of a recording that is played to it. */
	TArray<float> Playing;
	int32 PlayingRate = 0, PlayingChannels = 0;
	TWeakObjectPtr<AStarshipPawn> StandInShip;
	EVoiceOrders StandInHow = EVoiceOrders::Off;
};
