#pragma once

#include "CoreMinimal.h"
#include "CrewRecital.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "CrewSpeech.generated.h"

struct FCrewMember;
struct FBridgeSpeechState;
class UAudioComponent;

// What the officer is doing is independent of mood and mixer priority.
enum class ECrewSpeechAct : uint8 { Auto, Report, Warning, Order, Question, Readout, Recovery, Acknowledgement };

/** What the captain is at, for the crew to wait for or give way to: nothing; saying something where the microphone is always open, or
 *  about to answer a question; or holding the key, which cuts the crew short. */
enum class ECaptainTalk : uint8 { Silent, Speaks, Calls };

/** Optional development voice output. The regular bridge log is always immediate. */
UCLASS()
class SLONK_API UCrewSpeech : public UGameInstanceSubsystem
{
	GENERATED_BODY()
public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	// Only pass actual roster members, never names inferred from incoming transmissions.
	uint64 Speak(const FCrewMember& Member, const FString& Text, bool bEmergency, bool bWarm = false, FString* Caption = nullptr,
		bool bAside = false, ECrewSpeechAct Act = ECrewSpeechAct::Auto, uint64 ReplyTo = 0, bool bWarning = false);
	// Resolve predictions synchronously. Only serialized requests survive a watch change.
	void PrepareWatch(TFunctionRef<void()> Gather);
	static float Handoff(const FString& Tone, bool bSameSpeaker, bool bEmergency, bool bReply = false);
	static bool AllowAside(bool bAlarm, bool bOccupied, bool bSameSpeaker, double Age);
	static FString Style(const FCrewMember& Member);
	static FString Response(const FCrewMember& Member, const FString& Text, int32 Take);
	static const TCHAR* Delivery(const FCrewMember& Member, const FString& Text, bool bEmergency);
	static uint32 VoiceSeed(const FCrewMember& Member);
	// A live microphone must not route crew replies back through the command interpreter. True while a crew
	// member speaks. Nobody begins to while the captain does.
	bool GateMicrophone(ECaptainTalk Captain);
	// Whether a waiting line may begin. Held is how long the captain has kept the crew waiting, or negative.
	// An emergency breaks in after a few seconds: a noisy room must not keep an attack from the captain.
	static bool MayBegin(bool bEmergency, double Held);
	// Which of the waiting lines (by weight, oldest first) goes when there is no room for one of weight New:
	// the oldest of the lightest. INDEX_NONE if all of them matter more.
	static int32 GiveWay(TConstArrayView<uint8> Waiting, uint8 New);
	/** One of the crew reads this to the captain, who asked for it. False when nobody can be heard here, or not now. (Gap: how long it is
	 *  quiet between two pieces. Where the microphone is always open, that is when the captain can be heard.)
	 *  (Else: who goes on with it, if the one who began can not.) */
	bool Recite(const FCrewMember& Reader, const TArray<FString>& Lines, float Gap = .3f, TFunction<const FCrewMember*()> Else = nullptr);
	bool CanRecite() const;
	/** Enough of that; and on from where it was. */
	void Hush();
	bool ReadOn();
	bool IsReciting() const;
	/** It was stopped before its end, and not long ago. */
	bool IsHushed() const;
	/** The captain called, and it was stopped for that: what they say next may be about it. And it has been done, whatever it was. */
	bool WasCalledOver() const;
	void Settled();
	/** There is no more of it, and nothing to go on with. */
	void Forget();
	// What a worker said last before it ended, which for Python is the error itself.
	static FString LastWords(const FString& Log);
	// For the Settings page: whether the voices run here, and why not.
	FString Status() const;
	static const TCHAR* RedAlert();

private:
	bool Pump(float DeltaTime);
	void StopVoice();
	void StopAside(float Fade);
	UPROPERTY(Transient) TObjectPtr<UAudioComponent> Aside;
	FTSTicker::FDelegateHandle Ticker;
	TSharedPtr<FBridgeSpeechState> State;
	FString Fault; // why the voices never got as far as a state
	UPROPERTY(Transient) TObjectPtr<UAudioComponent> Playing;
};
