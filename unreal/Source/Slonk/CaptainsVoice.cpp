// Slonk - orders by voice: see CaptainsVoice.h.

#include "CaptainsVoice.h"
#include "Async/Async.h"
#include "Audio.h"
#include "AudioCaptureCore.h"
#include "Engine/GameInstance.h"
#include "HAL/IConsoleManager.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "ShipSystemsComponent.h"
#include "StarshipHUD.h"
#include "StarshipPawn.h"
#include "StarshipPlayerController.h"
#include "VoiceEar.h"
#include "VoiceNet.h"

using namespace SlonkEar;
using EIs = FVoiceReadout::EIs;

// ---------------------------------------------------------------------------------------------------------------------
// The microphone

/** The system's own, whichever that is. It is opened when somebody is first listened to, and gives nothing while it rests. */
class UCaptainsVoice::FMicrophone
{
public:
	~FMicrophone() { if (Its.IsStreamOpen()) { Its.AbortStream(); } }
	bool IsOn() const { return bOn; }
	/** (One that was pulled out, or is the system's no longer, is looked for once more.) */
	bool Start()
	{
		if (bOn) { return true; }
		{ FScopeLock Lock(&Shared->Lock); Shared->Raw.Reset(); }
		if (Its.IsStreamOpen() && Its.StartStream()) { return bOn = true; }
		if (Its.IsStreamOpen()) { Its.AbortStream(); }
		// (What it gives comes on a thread of its own, which may be there a little longer than we are.)
		Audio::FOnAudioCaptureFunction Takes = [To = Shared](const void* In, int32 Frames, int32 Channels, int32 SampleRate, double, bool)
		{
			FScopeLock Lock(&To->Lock); To->Channels = Channels; To->Rate = SampleRate;
			if (In && Frames > 0 && To->Raw.Num() < SampleRate * Channels * 4) { To->Raw.Append((const float*)In, Frames * Channels); }
		};
		return bOn = Its.OpenAudioCaptureStream(Audio::FAudioCaptureDeviceParams(), MoveTemp(Takes), 1024) && Its.StartStream();
	}
	void Stop() { if (bOn) { bOn = false; Its.StopStream(); } }
	void Take(TArray<float>& Out, int32& SampleRate, int32& Channels) { FScopeLock Lock(&Shared->Lock); Out = MoveTemp(Shared->Raw); Shared->Raw.Reset(); SampleRate = Shared->Rate; Channels = Shared->Channels; }

private:
	struct FShared { FCriticalSection Lock; TArray<float> Raw; int32 Rate = 0, Channels = 0; };
	TSharedRef<FShared> Shared = MakeShared<FShared>();
	Audio::FAudioCapture Its;
	bool bOn = false;
};

/** Everything that may be said, with the net whose pieces it is made of. */
struct UCaptainsVoice::FGraph
{
	TSharedRef<FNet> Net;
	FSayings Its;
	explicit FGraph(const TSharedRef<FNet>& In) : Net(In), Its(In->Pieces()) {}
};

// ---------------------------------------------------------------------------------------------------------------------
// Listening

UCaptainsVoice::UCaptainsVoice()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void UCaptainsVoice::EndPlay(const EEndPlayReason::Type Why) { Microphone.Reset(); Super::EndPlay(Why); }

AStarshipPawn* UCaptainsVoice::Ship() const { const APlayerController* PC = Cast<APlayerController>(GetOwner()); return StandInShip.IsValid() ? StandInShip.Get() : PC ? Cast<AStarshipPawn>(PC->GetPawn()) : nullptr; }

void UCaptainsVoice::StandIn(AStarshipPawn* Of, EVoiceOrders InHow) { StandInShip = Of; StandInHow = InHow; }

EVoiceOrders UCaptainsVoice::How() const
{
	if (StandInShip.IsValid()) { return StandInHow; }
	const UGameInstance* GI = GetWorld() ? GetWorld()->GetGameInstance() : nullptr; const USlonkSettingsSubsystem* Set = GI ? GI->GetSubsystem<USlonkSettingsSubsystem>() : nullptr;
	return Set ? Set->GetVoice() : EVoiceOrders::Off;
}

void UCaptainsVoice::Press(bool bButton)
{
	const EVoiceOrders As = How(); if (As == EVoiceOrders::Off || bHeld) { return; }
	if (bButton && As == EVoiceOrders::Always) { bMuted = !bMuted; Settle(); return; }
	bHeld = true; HeldSince = FPlatformTime::Seconds(); bMicFailed = false; NextLook = 0.0; Turns.Set(FTurns::EMode::Held);
}

void UCaptainsVoice::Release()
{
	if (!bHeld) { return; }
	bHeld = false;
	// (Who can press a button and not hold it has only to touch it.)
	if (FPlatformTime::Seconds() - HeldSince < 0.35) { Turns.Set(FTurns::EMode::Once); } else { Settle(); }
}

/** As it listens when nobody holds anything. */
void UCaptainsVoice::Settle() { Turns.Set(How() == EVoiceOrders::Always && !bMuted ? FTurns::EMode::Open : FTurns::EMode::Closed); }

void UCaptainsVoice::Show(EIs Is, const FString& Words, float Seconds) { Shown = Is; ShownWords = Words; ShownTill = FPlatformTime::Seconds() + Seconds; }

void UCaptainsVoice::TickComponent(float Dt, ELevelTick TickType, FActorComponentTickFunction* Fn)
{
	Super::TickComponent(Dt, TickType, Fn);
	AStarshipPawn* Us = Ship(); const AStarshipHUD* Hud = Us ? Us->PlayerHUD() : nullptr;
	if (How() == EVoiceOrders::Off || !Us || (Hud && Hud->IsLoading()))
	{
		if (Turns.Wants()) { bHeld = false; Turns = FTurns(); } if (Microphone) { Microphone->Stop(); } Asked.Reset(); Waiting.Reset(); Playing.Reset(); return;
	}
	if (!Net) { Net = FNet::Load(); if (!Net) { bNoNet = true; Net = MakeShared<FNet>(); } }
	bNoNet |= Net->HasFailed(); if (!Net->IsReady()) { return; }
	if (bHeld && FPlatformTime::Seconds() - HeldSince > 20.0) { Release(); }
	if (!bHeld && Turns.Mode() != FTurns::EMode::Once) { Settle(); }
	if (Asked.Num() > 0 && FPlatformTime::Seconds() > ShownTill) { Asked.Reset(); NextLook = 0.0; }
	Listen(Dt); Know(); Next();
}

/** What the microphone gave since the last frame, cut into what was said. */
void UCaptainsVoice::Listen(float Dt)
{
	TArray<float> Raw, At16;
	if (Playing.Num() > 0)
	{
		// (A recording comes as fast as it was spoken, with a second of nothing behind it.)
		const int32 n = FMath::Min(FMath::CeilToInt32(Dt * PlayingRate) * PlayingChannels, Playing.Num()); PlayRate.Add(TConstArrayView<float>(Playing.GetData(), n), At16); Playing.RemoveAt(0, n, EAllowShrinking::No);
		if (Turns.Mode() == FTurns::EMode::Closed) { Turns.Set(FTurns::EMode::Once); }
	}
	else
	{
		static const bool bNone = FParse::Param(FCommandLine::Get(), TEXT("NoMicrophone")) || FApp::IsUnattended() || GIsAutomationTesting;
		// (Not while the captain is at something else, in another window: what is said then is said to somebody else.)
		const bool bWants = Turns.Wants() && !bNone && !bMicFailed && FApp::HasFocus();
		if (bWants && !Microphone) { Microphone = MakeShared<FMicrophone>(); }
		if (bWants && !Microphone->IsOn())
		{
			ToRate = FToRate(); if (!Microphone->Start()) { bMicFailed = true; UE_LOG(LogTemp, Warning, TEXT("Voice: there is no microphone that can be opened.")); }
		}
		else if (!bWants && Microphone && Microphone->IsOn()) { Microphone->Stop(); }
		if (Microphone && Microphone->IsOn())
		{
			int32 Its = 0, Channels = 0; Microphone->Take(Raw, Its, Channels);
			if (Raw.Num() > 0) { if (!ToRate.IsStarted()) { ToRate.Start(Its, Channels); } ToRate.Add(Raw, At16); }
		}
	}
	Turns.Add(At16);
	FSaid One; while (Turns.Take(One.Sound, One.bCalled)) { Waiting.Add(MoveTemp(One)); One = FSaid(); if (Waiting.Num() > 4) { Waiting.RemoveAt(0); } }
}

/** Who and what there is to be spoken of, looked at again now and then; when it has changed the ear is told, aside. */
void UCaptainsVoice::Know()
{
	AStarshipPawn* Us = Ship(); const double Now = FPlatformTime::Seconds(); if (bMaking || !Us || (Graph && Now < NextLook)) { return; }
	// (Only while there is somebody to be listened to, or it would be done for nobody.)
	if (Graph && !Turns.Wants() && Waiting.Num() == 0) { return; }
	NextLook = Now + 1.0; SlonkOrders::FAround Is = SlonkOrders::FAround::Of(*Us); Is.bAsked = Asked.Num() > 0; if (Graph && Is == Around) { return; }
	Around = Is; bMaking = true;
	Async(EAsyncExecution::ThreadPool, [Me = TWeakObjectPtr<UCaptainsVoice>(this), Is = MoveTemp(Is), With = Net.ToSharedRef()]
	{
		TSharedRef<FGraph> G = MakeShared<FGraph>(With); SlonkOrders::Speakable(Is, G->Its);
		AsyncTask(ENamedThreads::GameThread, [Me, G] { if (UCaptainsVoice* V = Me.Get()) { V->Graph = G; V->bMaking = false; } });
	});
}

/** The next thing that was said, one after another. */
void UCaptainsVoice::Next()
{
	if (bHearing || bMaking || !Graph || Waiting.Num() == 0) { return; }
	FSaid One = MoveTemp(Waiting[0]); Waiting.RemoveAt(0); bHearing = true;
	Async(EAsyncExecution::ThreadPool, [Me = TWeakObjectPtr<UCaptainsVoice>(this), G = Graph.ToSharedRef(), One = MoveTemp(One)]
	{
		TArray<float> Likely; const double T = FPlatformTime::Seconds(); FHeard H; if (G->Net->Likely(One.Sound, Likely)) { H = SlonkEar::Listen(G->Its, Likely, G->Net->Pieces().Its.Num()); }
		AsyncTask(ENamedThreads::GameThread, [Me, H, bCalled = One.bCalled, Long = (float)One.Sound.Num() / Rate, Took = FPlatformTime::Seconds() - T]
		{
			if (UCaptainsVoice* V = Me.Get()) { V->bHearing = false; UE_LOG(LogTemp, Verbose, TEXT("Voice: %.1f s, made out in %.0f ms"), Long, Took * 1000.0); V->Made(H, bCalled); }
		});
	});
}

// ---------------------------------------------------------------------------------------------------------------------
// What is done with it

void UCaptainsVoice::Made(const FHeard& H, bool bCalled)
{
	AStarshipPawn* Us = Ship(); if (!Us) { return; }
	const FString Words = H.Text();
	if (Asked.Num() > 0 && (Words == TEXT("yes") || Words == TEXT("no")) && H.Off() < 9.f) { Answer(Words == TEXT("yes")); return; }
	TArray<SlonkOrders::FOrder> All; const bool bRead = !Words.IsEmpty() && SlonkOrders::ReadAll(*Us, Words, All); bool bGrave = false; for (const SlonkOrders::FOrder& O : All) { bGrave |= SlonkOrders::IsGrave(O); }
	const EMade Do = Weigh(H.Off(), !Words.IsEmpty(), bRead, bGrave, bCalled); const FString Its = bRead ? SlonkOrders::SayAll(*Us, All) : Words;
	UE_LOG(LogTemp, Log, TEXT("Voice: \"%s\", off by %.1f: %s"), *Words, H.Off(), Do == EMade::Give ? TEXT("done") : Do == EMade::Ask ? TEXT("asked about") : Do == EMade::Again ? TEXT("asked for again") : TEXT("nothing to us"));
	if (Do == EMade::Nothing) { return; }
	if (Asked.Num() > 0) { Asked.Reset(); NextLook = 0.0; }
	if (Do == EMade::Again) { Show(EIs::Again, TEXT("Say again, Captain?"), 3.f); return; }
	if (Do == EMade::Ask) { Asked = MoveTemp(All); NextLook = 0.0; Show(EIs::Asks, Its, 10.f); return; }
	Show(EIs::Heard, Its, 4.f); SlonkOrders::Hear(*Us, Words);
}

void UCaptainsVoice::Answer(bool bYes)
{
	AStarshipPawn* Us = Ship(); const TArray<SlonkOrders::FOrder> All = MoveTemp(Asked); Asked.Reset(); NextLook = 0.0; if (!Us || All.Num() == 0) { return; }
	if (!bYes) { Show(EIs::Again, TEXT("Say again, Captain?"), 3.f); return; }
	Show(EIs::Heard, SlonkOrders::SayAll(*Us, All), 4.f); for (const SlonkOrders::FOrder& O : All) { SlonkOrders::Give(*Us, O); }
}

FVoiceReadout UCaptainsVoice::Read() const
{
	FVoiceReadout R; const EVoiceOrders As = How(); if (As == EVoiceOrders::Off || !Ship()) { return R; }
	R.Level = Turns.Level();
	if (bNoNet) { R.Is = EIs::Deaf; R.Words = TEXT("Voice does not run on this computer"); return R; }
	if (!Net || !Net->IsReady()) { R.Is = EIs::Early; return R; }
	const bool bFresh = FPlatformTime::Seconds() < ShownTill;
	if (bFresh && Shown == EIs::Asks && Asked.Num() > 0) { R.Is = EIs::Asks; R.Words = ShownWords; return R; }
	if (bMicFailed) { R.Is = EIs::Deaf; R.Words = TEXT("No microphone. Touch it to look again"); return R; }
	if (Turns.IsSpeaking()) { R.Is = EIs::Speaks; return R; }
	if (bHearing || Waiting.Num() > 0) { R.Is = EIs::Thinks; return R; }
	if (bFresh && Shown != EIs::Asks) { R.Is = Shown; R.Words = ShownWords; return R; }
	R.Is = As == EVoiceOrders::Always && bMuted ? EIs::Muted : Turns.Wants() ? EIs::Listens : EIs::Rests; return R;
}

bool UCaptainsVoice::Play(const FString& File)
{
	TArray<uint8> Bytes; FWaveModInfo W; if (!FFileHelper::LoadFileToArray(Bytes, *File) || !W.ReadWaveInfo(Bytes.GetData(), Bytes.Num()) || !W.pBitsPerSample || *W.pBitsPerSample != 16 || !W.pChannels || !W.pSamplesPerSec) { return false; }
	const int16* S = (const int16*)W.SampleDataStart; const int32 n = W.SampleDataSize / 2; PlayingRate = *W.pSamplesPerSec; PlayingChannels = FMath::Max((int32)*W.pChannels, 1);
	Playing.SetNumZeroed(n + PlayingRate * PlayingChannels); for (int32 i = 0; i < n; ++i) { Playing[i] = S[i] / 32768.f; }
	PlayRate.Start(PlayingRate, PlayingChannels); return true;
}
