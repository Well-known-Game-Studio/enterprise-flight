// Slonk - orders by voice: listens while the captain holds a key or a button, or all the time, has the net and the ear make words
// of it (VoiceNet, VoiceEar), and does what was said, asks whether it was that, or asks for it again. Off until it is chosen in the
// settings; the microphone is open only while somebody is listened to, and nothing that it hears is kept or leaves the computer.
// Design in docs/voice-design.md.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Orders.h"
#include "SlonkSettings.h"
#include "VoiceTurn.h"
#include "CaptainsVoice.generated.h"

class AStarshipPawn;
namespace SlonkEar { class FNet; struct FHeard; }

/** What the strip at the foot of the view shows of it. */
struct FVoiceReadout
{
	enum class EIs : uint8 { Away, Deaf, Early, Rests, Listens, Speaks, Thinks, Heard, Asks, Again, Muted };
	EIs Is = EIs::Away;
	FString Words;
	float Level = 0.f;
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
	/** What was made of something that was said. */
	void Made(const SlonkEar::FHeard& Heard, bool bCalled);
	/** Tests: the ship that is spoken to, and how it listens, where there is no player. */
	void StandIn(AStarshipPawn* Of, EVoiceOrders InHow);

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

	TSharedPtr<SlonkEar::FNet> Net;
	TSharedPtr<FMicrophone> Microphone;
	/** Everything that may be said, as it was when it was last looked for; and whether it is being made anew. */
	TSharedPtr<const FGraph> Graph;
	SlonkOrders::FAround Around;
	bool bMaking = false, bHearing = false, bMuted = false, bHeld = false, bMicFailed = false, bNoNet = false;
	double NextLook = 0.0, HeldSince = 0.0;
	SlonkEar::FTurns Turns;
	SlonkEar::FToRate ToRate, PlayRate;
	struct FSaid { TArray<float> Sound; bool bCalled = false; };
	TArray<FSaid> Waiting;
	/** What was asked about, till it is answered or forgotten. */
	TArray<SlonkOrders::FOrder> Asked;
	FVoiceReadout::EIs Shown = FVoiceReadout::EIs::Rests;
	FString ShownWords;
	double ShownTill = 0.0;
	/** What is left of a recording that is played to it. */
	TArray<float> Playing;
	int32 PlayingRate = 0, PlayingChannels = 0;
	TWeakObjectPtr<AStarshipPawn> StandInShip;
	EVoiceOrders StandInHow = EVoiceOrders::Off;
};
