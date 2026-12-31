#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "CrewSpeech.generated.h"

struct FCrewMember;
struct FBridgeSpeechState;
class UAudioComponent;

// What the officer is doing is independent of mood and mixer priority.
enum class ECrewSpeechAct : uint8 { Auto, Report, Warning, Order, Question, Readout, Recovery, Acknowledgement };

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
		bool bAside = false, ECrewSpeechAct Act = ECrewSpeechAct::Auto, uint64 ReplyTo = 0);
	// Resolve predictions synchronously. Only serialized requests survive a watch change.
	void PrepareWatch(TFunctionRef<void()> Gather);
	static float Handoff(const FString& Tone, bool bSameSpeaker, bool bEmergency, bool bReply = false);
	static bool AllowAside(bool bAlarm, bool bOccupied, bool bSameSpeaker, double Age);
	static FString Style(const FCrewMember& Member);
	static FString Response(const FCrewMember& Member, const FString& Text, int32 Take);
	static const TCHAR* Delivery(const FCrewMember& Member, const FString& Text, bool bEmergency);
	static uint32 VoiceSeed(const FCrewMember& Member);
	// A live microphone must not route crew replies back through the command interpreter.
	bool GateMicrophone(bool bCaptainSpeaking);
	static const TCHAR* RedAlert();

private:
	bool Pump(float DeltaTime);
	void StopVoice();
	void StopAside(float Fade);
	UPROPERTY(Transient) TObjectPtr<UAudioComponent> Aside;
	FTSTicker::FDelegateHandle Ticker;
	TSharedPtr<FBridgeSpeechState> State;
	UPROPERTY(Transient) TObjectPtr<UAudioComponent> Playing;
};
