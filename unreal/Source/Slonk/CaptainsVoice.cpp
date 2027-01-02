// Slonk - orders by voice: see CaptainsVoice.h.

#include "CaptainsVoice.h"
#include "CrewSpeech.h"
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
DEFINE_LOG_CATEGORY(LogSlonkVoice);

// ---------------------------------------------------------------------------------------------------------------------
// The microphone

/** The system's own, whichever that is. It is opened when somebody is first listened to, and gives nothing while it rests. */
class UCaptainsVoice::FMicrophone
{
public:
	explicit FMicrophone(const TSharedPtr<FStandInMicrophone>& InStandIn) : StandIn(InStandIn) {}
	~FMicrophone() { Stop(); if (Its.IsStreamOpen()) { Its.CloseStream(); } }
	bool IsOn() const { return bOn; }
	/** (Where it cannot be begun, or gives nothing any more, for it was pulled out, there has to be another of these: one that has stopped
	 *  for good says of itself that it goes on.) */
	bool Start()
	{
		if (bOn) { return true; }
		if (StandIn) { StandIn->Opened += StandIn->bThere; return bOn = StandIn->bOn = StandIn->bThere; }
		{ FScopeLock Lock(&Shared->Lock); Shared->Raw.Reset(); }
		if (Its.IsStreamOpen()) { return bOn = Its.StartStream(); }
		// (What it gives comes on a thread of its own, which may be there a little longer than we are.)
		Audio::FOnAudioCaptureFunction Takes = [To = Shared](const void* In, int32 Frames, int32 Channels, int32 SampleRate, double, bool)
		{
			FScopeLock Lock(&To->Lock); To->Channels = Channels; To->Rate = SampleRate;
			if (In && Frames > 0 && To->Raw.Num() < SampleRate * Channels * 4) { To->Raw.Append((const float*)In, Frames * Channels); }
		};
		return bOn = Its.OpenAudioCaptureStream(Audio::FAudioCaptureDeviceParams(), MoveTemp(Takes), 1024) && Its.StartStream();
	}
	void Stop() { if (bOn) { bOn = false; if (StandIn) { StandIn->bOn = false; } else { Its.StopStream(); } } }
	void Take(TArray<float>& Out, int32& SampleRate, int32& Channels) { if (StandIn) { Out = MoveTemp(StandIn->Gives); StandIn->Gives.Reset(); SampleRate = Rate; Channels = 1; return; } FScopeLock Lock(&Shared->Lock); Out = MoveTemp(Shared->Raw); Shared->Raw.Reset(); SampleRate = Shared->Rate; Channels = Shared->Channels; }

private:
	struct FShared { FCriticalSection Lock; TArray<float> Raw; int32 Rate = 0, Channels = 0; };
	TSharedRef<FShared> Shared = MakeShared<FShared>();
	TSharedPtr<FStandInMicrophone> StandIn;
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

void UCaptainsVoice::EndPlay(const EEndPlayReason::Type Why)
{
	Microphone.Reset(); Drop(); if (Net) { Net->Finish(); } Super::EndPlay(Why);
}

AStarshipPawn* UCaptainsVoice::Ship() const { const APlayerController* PC = Cast<APlayerController>(GetOwner()); return StandInShip.IsValid() ? StandInShip.Get() : PC ? Cast<AStarshipPawn>(PC->GetPawn()) : nullptr; }

void UCaptainsVoice::StandIn(AStarshipPawn* Of, EVoiceOrders InHow) { StandInShip = Of; StandInHow = InHow; }

void UCaptainsVoice::Drop() { ++Turn; Turns = FTurns(); bHeld = false; Asked.Reset(); Waiting.Reset(); NextLook = 0.0; ShownTill = 0.0; }

bool UCaptainsVoice::Same() { AStarshipPawn* Us = Ship(); if (Us == Spoken.Get()) { return true; } const bool bFirst = Spoken.IsExplicitlyNull(); Spoken = Us; if (!bFirst) { Drop(); Playing.Reset(); } return bFirst; }

bool UCaptainsVoice::Here() const { return StandInShip.IsValid() ? bStandInHere : FApp::IsUnattended() || FApp::HasFocus(); }

EVoiceOrders UCaptainsVoice::How() const
{
	if (StandInShip.IsValid()) { return StandInHow; }
	const UGameInstance* GI = GetWorld() ? GetWorld()->GetGameInstance() : nullptr; const USlonkSettingsSubsystem* Set = GI ? GI->GetSubsystem<USlonkSettingsSubsystem>() : nullptr;
	return Set ? Set->GetVoice() : EVoiceOrders::Off;
}

void UCaptainsVoice::Press(bool bButton)
{
	const EVoiceOrders As = How(); if (As == EVoiceOrders::Off || bHeld) { return; }
	// (Where there was no microphone, to press it is to look again.)
	MicAgain = 0.0; if (bButton && As == EVoiceOrders::Always) { if (bMicFailed && !bMuted) { return; } bMuted = !bMuted; Drop(); Settle(); return; }
	bHeld = true; HeldSince = FPlatformTime::Seconds(); NextLook = 0.0; Turns.Set(FTurns::EMode::Held);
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

void UCaptainsVoice::Show(EIs Is, const FString& Words, float Seconds) { Shown = Is; ShownWords = Words; ShownAt = FPlatformTime::Seconds(); ShownTill = ShownAt + Seconds; }

void UCaptainsVoice::TickComponent(float Dt, ELevelTick TickType, FActorComponentTickFunction* Fn)
{
	Super::TickComponent(Dt, TickType, Fn);
	AStarshipPawn* Us = Ship(); const AStarshipHUD* Hud = Us ? Us->PlayerHUD() : nullptr;
	if (How() == EVoiceOrders::Off || !Us || (Hud && Hud->IsLoading()))
	{
		Drop(); if (Microphone) { Microphone->Stop(); } Playing.Reset(); Spoken = Us; return;
	}
	// Another ship, or the captain at something else, in another window: what was begun here is not gone on with there, or after that.
	Same(); const bool bHere = Here(); if (bWasHere && !bHere) { Drop(); } bWasHere = bHere;
	if (!Net) { Net = FNet::Load(); if (!Net) { bNoNet = true; Net = MakeShared<FNet>(); } }
	bNoNet |= Net->HasFailed(); if (!Net->IsReady()) { return; }
	if (bHeld && FPlatformTime::Seconds() - HeldSince > 20.0) { Release(); }
	if (!bHeld && Turns.Mode() != FTurns::EMode::Once) { Settle(); }
	if (Asked.Num() > 0 && FPlatformTime::Seconds() > ShownTill) { Asked.Reset(); LapsedAt = FPlatformTime::Seconds(); NextLook = 0.0; }
	Listen(Dt); Know(); Next();
}

/** What the microphone gave since the last frame, cut into what was said. */
void UCaptainsVoice::Listen(float Dt)
{
	TArray<float> Raw, At16; bHushed = false;
	if (Playing.Num() > 0)
	{
		// (A recording comes as fast as it was spoken, with a second of nothing behind it.)
		const int32 n = FMath::Min(FMath::CeilToInt32(Dt * PlayingRate) * PlayingChannels, Playing.Num()); PlayRate.Add(TConstArrayView<float>(Playing.GetData(), n), At16); Playing.RemoveAt(0, n, EAllowShrinking::No);
		if (Turns.Mode() == FTurns::EMode::Closed) { Turns.Set(FTurns::EMode::Once); }
	}
	else
	{
		static const bool bNever = FParse::Param(FCommandLine::Get(), TEXT("NoMicrophone")) || FApp::IsUnattended(); const double Now = FPlatformTime::Seconds();
		// (Not while the captain is at something else, in another window: what is said then is said to somebody else.)
		const bool bWants = Turns.Wants() && (StandInMicrophone || (!bNever && !GIsAutomationTesting)) && Here() && Now >= MicAgain;
		if (bWants && !Microphone) { Microphone = MakeShared<FMicrophone>(StandInMicrophone); }
		// (What was half said goes with it: with no sound a turn has no end, and would go on when there is a microphone again. Where it listens
		// all the time it is looked for every few seconds, for there may be nobody who can press anything.)
		auto Lost = [&](const TCHAR* Why) { if (!bMicFailed) { UE_LOG(LogSlonkVoice, Warning, TEXT("%s"), Why); } bMicFailed = true; MicAgain = Now + MicEvery; Microphone.Reset(); Turns = FTurns(); bHeld = false; };
		if (bWants && !Microphone->IsOn()) { ToRate = FToRate(); GaveAt = Now; if (!Microphone->Start()) { Lost(TEXT("There is no microphone that can be opened.")); } }
		else if (!bWants && Microphone && Microphone->IsOn()) { Microphone->Stop(); }
		if (Microphone && Microphone->IsOn())
		{
			int32 Its = 0, Channels = 0; Microphone->Take(Raw, Its, Channels);
			if (Raw.Num() > 0) { bMicFailed = false; GaveAt = Now; if (!ToRate.IsStarted()) { ToRate.Start(Its, Channels); } ToRate.Add(Raw, At16); }
			// (One that was pulled out says nothing of it, and gives nothing. Some take a second or two to begin.)
			else if (Now - GaveAt > MicPatience) { Lost(TEXT("The microphone gives nothing any more.")); }
			// A key or the button cuts the crew short. Where it listens all the time the crew wait for the end of what is said, and of a question; while
			// one of them speaks the microphone hears only that, so nothing counts, nor any order that was begun meanwhile: half of one may be another
			// ("hold your fire"). A recording, above, has no loudspeaker beside it.
			const ECaptainTalk Is = bHeld || Turns.IsCalled() ? ECaptainTalk::Calls : Turns.IsSpeaking() || Asked.Num() > 0 ? ECaptainTalk::Speaks : ECaptainTalk::Silent;
			const UGameInstance* GI = GetWorld() ? GetWorld()->GetGameInstance() : nullptr; UCrewSpeech* Crew = GI ? GI->GetSubsystem<UCrewSpeech>() : nullptr;
			bHushed = StandInCrew ? StandInCrew(Is) : Crew && Crew->GateMicrophone(Is);
			if (bHushed)
			{
				Turns.Deafen(); At16.Reset(); HushedAt = FPlatformTime::Seconds();
				// (There is time yet for an answer when they are done. And what was made of the last order is not to hide for long that the next is not heard.)
				ShownTill = Asked.Num() > 0 ? FMath::Max(ShownTill, FPlatformTime::Seconds() + 3.0) : FMath::Min(ShownTill, ShownAt + 1.5);
			}
		}
	}
	Turns.Add(At16);
	FSaid One; float Ago = 0.f; while (Turns.Take(One.Sound, One.bCalled, &Ago)) { One.Began = WholeFrom = FPlatformTime::Seconds() - Ago; ++Whole; Waiting.Add(MoveTemp(One)); One = FSaid(); if (Waiting.Num() > 4) { Waiting.RemoveAt(0); } }
}

/** Who and what there is to be spoken of, looked at again now and then; when it has changed the ear is told, aside. */
void UCaptainsVoice::Know()
{
	AStarshipPawn* Us = Ship(); const double Now = FPlatformTime::Seconds(); if (bMaking || !Us || (Graph && Now < NextLook)) { return; }
	// (Only while there is somebody to be listened to, or it would be done for nobody.)
	if (Graph && !Turns.Wants() && Waiting.Num() == 0) { return; }
	NextLook = Now + 1.0; SlonkOrders::FAround Is = SlonkOrders::FAround::Of(*Us); Is.bAsked = Asked.Num() > 0; if (Graph && Is == Around) { return; }
	Around = Is; bMaking = true;
	Async(EAsyncExecution::ThreadPool, [Me = TWeakObjectPtr<UCaptainsVoice>(this), Snapshot = MoveTemp(Is), With = Net.ToSharedRef()]
	{
		TSharedRef<FGraph> G = MakeShared<FGraph>(With); SlonkOrders::Speakable(Snapshot, G->Its);
		AsyncTask(ENamedThreads::GameThread, [Me, G] { if (UCaptainsVoice* V = Me.Get()) { V->Graph = G; V->bMaking = false; } });
	});
}

/** The next thing that was said, one after another. */
void UCaptainsVoice::Next()
{
	if (bHearing || bMaking || !Graph || Waiting.Num() == 0) { return; }
	FSaid Queued = MoveTemp(Waiting[0]); Waiting.RemoveAt(0); bHearing = true;
	Async(EAsyncExecution::ThreadPool, [Me = TWeakObjectPtr<UCaptainsVoice>(this), Of = Turn, G = Graph.ToSharedRef(), One = MoveTemp(Queued)]
	{
		TArray<float> Likely; const double T = FPlatformTime::Seconds(); FHeard H; if (G->Net->Likely(One.Sound, Likely)) { H = SlonkEar::Listen(G->Its, Likely, G->Net->Pieces().Its.Num()); }
		AsyncTask(ENamedThreads::GameThread, [Me, Of, H, bCalled = One.bCalled, Began = One.Began, Long = (float)One.Sound.Num() / Rate, Took = FPlatformTime::Seconds() - T]
		{
			if (UCaptainsVoice* V = Me.Get()) { V->bHearing = false; UE_LOG(LogSlonkVoice, Verbose, TEXT("%.1f s, made out in %.0f ms"), Long, Took * 1000.0); if (V->Turn == Of) { V->Made(H, bCalled, Began); } }
		});
	});
}

// ---------------------------------------------------------------------------------------------------------------------
// What is done with it

static bool AnyGrave(const TArray<SlonkOrders::FOrder>& All) { for (const SlonkOrders::FOrder& O : All) { if (SlonkOrders::IsGrave(O)) { return true; } } return false; }

void UCaptainsVoice::Made(const FHeard& H, bool bCalled, double Began)
{
	AStarshipPawn* Us = Ship(); if (!Us || !Same() || How() == EVoiceOrders::Off) { return; }
	// (To her own question, and not to one of the helm's or of the board's. One that lapsed while it was being answered is not answered by anything else.)
	FString Words = H.Text(); const bool bLate = Asked.Num() == 0 && Began < LapsedAt;
	if (Asked.Num() > 0 || bLate) { for (const TCHAR* X : { TEXT("do it"), TEXT("yes do it"), TEXT("make it so"), TEXT("yes make it so"), TEXT("go ahead"), TEXT("yes go ahead"), TEXT("proceed"), TEXT("execute"), TEXT("very well"), TEXT("yes very well"), TEXT("carry it out"), TEXT("yes carry it out") }) { if (Words == X) { Words = TEXT("yes"); break; } } }
	if (bLate && Words == TEXT("yes")) { LapsedAt = 0.0; Show(EIs::Again, TEXT("Say again, Captain?"), 3.f); return; }
	if (Asked.Num() > 0 && (Words == TEXT("yes") || Words == TEXT("no")))
	{
		// (A yes has to be as sure as the order would have had to be, and to have been said since it was asked. A no costs nothing.)
		const bool bYes = Words == TEXT("yes"); const EMade Is = Weigh(H.Off(), true, true, bYes && AnyGrave(Asked), bCalled);
		if (Began >= AskedAt && (Is == EMade::Give || (!bYes && Is == EMade::Ask))) { Answer(bYes); } else if (bCalled) { ShownTill = FMath::Max(ShownTill, FPlatformTime::Seconds() + 5.0); }
		return;
	}
	TArray<SlonkOrders::FOrder> All; const bool bRead = !Words.IsEmpty() && SlonkOrders::ReadAll(*Us, Words, All), bGrave = AnyGrave(All);
	// (What begins right behind one of the crew may be the end of something that was begun under their voice, and that nobody could hear: "don't", and
	// then "fire phasers". What cannot be taken back is asked about then.)
	EMade Do = Weigh(H.Off(), !Words.IsEmpty(), bRead, bGrave, bCalled); if (Do == EMade::Give && bGrave && !bCalled && Began - HushedAt < 0.7) { Do = EMade::Ask; }
	const FString Its = bRead ? SlonkOrders::SayAll(*Us, All) : Words;
	UE_LOG(LogSlonkVoice, Verbose, TEXT("\"%s\", off by %.1f: %s"), *Words, H.Off(), Do == EMade::Give ? TEXT("done") : Do == EMade::Ask ? TEXT("asked about") : Do == EMade::Again ? TEXT("asked for again") : TEXT("nothing to us"));
	if (Do == EMade::Nothing) { return; }
	if (Asked.Num() > 0) { Asked.Reset(); NextLook = 0.0; }
	if (Do == EMade::Again) { Show(EIs::Again, TEXT("Say again, Captain?"), 3.f); return; }
	if (Do == EMade::Ask) { Asked = MoveTemp(All); AskedAt = FPlatformTime::Seconds(); NextLook = 0.0; Show(EIs::Asks, Its, AskFor); return; }
	Show(EIs::Heard, Its, 4.f); SlonkOrders::Hear(*Us, Words);
}

void UCaptainsVoice::Answer(bool bYes)
{
	AStarshipPawn* Us = Ship(); if (!Same()) { return; } const TArray<SlonkOrders::FOrder> All = MoveTemp(Asked); Asked.Reset(); NextLook = 0.0; if (!Us || All.Num() == 0) { return; }
	if (!bYes) { Show(EIs::Again, TEXT("Say again, Captain?"), 3.f); return; }
	Show(EIs::Heard, SlonkOrders::SayAll(*Us, All), 4.f); for (const SlonkOrders::FOrder& O : All) { SlonkOrders::Give(*Us, O); }
}

FVoiceReadout UCaptainsVoice::Read() const
{
	FVoiceReadout R; const EVoiceOrders As = How(); if (As == EVoiceOrders::Off || !Ship()) { return R; }
	R.Level = Turns.Level(); R.bHushed = bHushed || Turns.IsDeaf();
	if (bNoNet) { R.Is = EIs::Deaf; R.Words = TEXT("No voice. It does not run here"); return R; }
	if (!Net || !Net->IsReady()) { R.Is = EIs::Early; return R; }
	const bool bFresh = FPlatformTime::Seconds() < ShownTill;
	if (bFresh && Shown == EIs::Asks && Asked.Num() > 0) { R.Is = EIs::Asks; R.Words = ShownWords; return R; }
	if (bMicFailed) { R.Is = EIs::Deaf; R.Words = TEXT("No microphone. Touch it to look again"); return R; }
	if (Turns.IsSpeaking()) { R.Is = EIs::Speaks; return R; }
	if (bHearing || Waiting.Num() > 0) { R.Is = EIs::Thinks; return R; }
	if (bFresh && Shown != EIs::Asks) { R.Is = Shown; R.Words = ShownWords; return R; }
	R.Is = As == EVoiceOrders::Always && bMuted ? EIs::Muted : R.bHushed ? EIs::Hushed : Turns.Wants() ? EIs::Listens : EIs::Rests; return R;
}

bool UCaptainsVoice::Play(const FString& File)
{
	TArray<uint8> Bytes; FWaveModInfo W; if (!FFileHelper::LoadFileToArray(Bytes, *File) || !W.ReadWaveInfo(Bytes.GetData(), Bytes.Num()) || !W.pBitsPerSample || *W.pBitsPerSample != 16 || !W.pChannels || !W.pSamplesPerSec) { return false; }
	const int16* S = (const int16*)W.SampleDataStart; const int32 n = W.SampleDataSize / 2; PlayingRate = *W.pSamplesPerSec; PlayingChannels = FMath::Max((int32)*W.pChannels, 1);
	Playing.SetNumZeroed(n + PlayingRate * PlayingChannels); for (int32 i = 0; i < n; ++i) { Playing[i] = S[i] / 32768.f; }
	PlayRate.Start(PlayingRate, PlayingChannels); Turns.Hear(); return true;
}
