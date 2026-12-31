#include "CrewSpeech.h"
#include "CrewRoster.h"
#include "Async/Async.h"
#include "Components/AudioComponent.h"
#include "HAL/FileManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "Misc/SecureHash.h"
#include "Sound/SoundWaveProcedural.h"

namespace BridgeSpeech
{
	constexpr int32 Rate = 24000;
	constexpr int32 MaxBytes = 24 * Rate * 2;

	struct FLine
	{
		FString Key, Label, Tone, Job, Failure;
		double Start = 0.;
		bool bEmergency = false;
		bool bCached = false;
	};

	FString Digest(const FString& Value)
	{
		const FTCHARToUTF8 Bytes(*Value);
		FMD5 MD;
		MD.Update(reinterpret_cast<const uint8*>(Bytes.Get()), Bytes.Length());
		uint8 Result[16];
		MD.Final(Result);
		return BytesToHex(Result, 16);
	}

	bool HasClip(const FString& Path)
	{
		const int64 Size = IFileManager::Get().FileSize(*Path);
		return Size > 0 && Size <= MaxBytes && Size % 2 == 0;
	}
}

struct FBridgeSpeechState
{
	FProcHandle Worker;
	FString Queue, Cache;
	TArray<BridgeSpeech::FLine> Pending;
	TMap<FString, int32> NextTake;
	TFuture<TArray<uint8>> Read;
	FString Reading, LastLine;
	double LastAt = -10., End = 0., Pulse = 0., Resume = 0.;
	bool bPlayingAlert = false;

	void Cancel(int32 Index)
	{
		const FString& Job = Pending[Index].Job;
		if (!Job.IsEmpty()) { IFileManager::Get().Delete(*Job); }
		Pending.RemoveAt(Index);
	}
};

const TCHAR* UCrewSpeech::RedAlert()
{
	return TEXT("Red alert. Shields to full, phasers charging, all decks brace.");
}

uint32 UCrewSpeech::VoiceSeed(const FCrewMember& Member)
{
	// A transfer can change a roster slot or rank. Keep the officer's original voice.
	const FString Identity = Member.FullName() + TEXT("|") + Member.Species + TEXT("|") + Member.Home;
	return FCrc::StrCrc32(*Identity);
}

FString UCrewSpeech::Style(const FCrewMember& Member)
{
	const float Discipline = Member.Facet(ECrewFacet::Discipline);
	const float Empathy = Member.Facet(ECrewFacet::Empathy);
	const float Courage = Member.Facet(ECrewFacet::Courage);
	if (Discipline >= 65.f && Discipline >= FMath::Max(Empathy,Courage)) { return TEXT("precise"); }
	if (Empathy >= 62.f && Empathy > Courage) { return TEXT("warm"); }
	if (Courage >= 64.f || Member.Facet(ECrewFacet::Sociability) < 34.f) { return TEXT("brisk"); }
	return TEXT("steady");
}

FString UCrewSpeech::Response(const FCrewMember& Member, const FString& Text, int32 Take)
{
	// Only paraphrase complete, authored reports. Dynamic readings and alarms stay verbatim.
	const FString Manner = Style(Member);
	const int32 Pick = (Take + (Manner == TEXT("precise") ? 1 : Manner == TEXT("warm") ? 2 :
		Manner == TEXT("brisk") ? 3 : 0)) % 4;
	if (Text == TEXT("Grid stable. Conserve coolant and leave the safety limits engaged."))
	{
		static const TCHAR* const Options[] = {
			TEXT("The grid is stable, Captain. I'd save the coolant and keep the safety limits on."),
			TEXT("Grid stable. Maintain safety limits. Conserve coolant."),
			TEXT("We're steady, Captain. Let's keep the limits on and save our coolant."),
			TEXT("Grid's steady. Keep the limits on. Save the coolant.") };
		return Options[Pick];
	}
	if (Text == TEXT("Overdrive off. Safety limits restored."))
	{
		static const TCHAR* const Options[] = {
			TEXT("Overdrive off. Safety limits restored."),
			TEXT("Overdrive disengaged. Safety limits are back in force."),
			TEXT("We're out of overdrive, Captain. The safety limits are back on."),
			TEXT("Overdrive's off. Limits restored.") };
		return Options[Pick];
	}
	if (Text == TEXT("Standing down. Condition green, shields lowered."))
	{
		static const TCHAR* const Options[] = {
			TEXT("Standing down. Condition green, shields lowered."),
			TEXT("Condition green. Shields lowered. Standing down."),
			TEXT("We're standing down, Captain. Condition green. Shields are lowered."),
			TEXT("Standing down. Shields lowered. Condition green.") };
		return Options[Pick];
	}
	return Text;
}

const TCHAR* UCrewSpeech::Delivery(const FCrewMember& Member, const FString& Text, bool bEmergency)
{
	if (bEmergency) { return TEXT("urgent"); }
	const float Resolve = .01f * Member.Facet(ECrewFacet::Resolve);
	// An all-clear after a scare sounds different from the next incoming hit.
	if (Text.StartsWith(TEXT("Standing down.")) || Text.Contains(TEXT("Safety limits restored."))) { return TEXT("relieved"); }
	if (Member.Stress >= .52f + .23f * Resolve) { return TEXT("anxious"); }
	if (Member.Mood < .3f || (Member.Trust < -.2f && Member.Stress > .32f)) { return TEXT("frustrated"); }
	if (Text.Contains(TEXT("restored")) || Text.Contains(TEXT("standing down")) ||
		Text.Contains(TEXT("back online")) || Text.Contains(TEXT("ended safely"))) { return TEXT("relieved"); }
	if (Member.Stress > .36f + .13f * Resolve) { return TEXT("tense"); }
	return TEXT("calm");
}

void UCrewSpeech::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
#if !UE_BUILD_SHIPPING && !UE_SERVER
	FString Root;
	if (!FParse::Value(FCommandLine::Get(), TEXT("CrewVoiceRoot="), Root) || FPaths::IsRelative(Root) ||
		IsRunningCommandlet() || FParse::Param(FCommandLine::Get(), TEXT("nosound"))) { return; }
#if PLATFORM_WINDOWS
	const FString Python = Root / TEXT(".venv/Scripts/python.exe");
#else
	const FString Python = Root / TEXT(".venv/bin/python");
#endif
	const FString Script = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("../tools/crew_speech/worker.py"));
	const FString Base = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("CrewSpeech/v2"));
	const FString Queue = Base / FGuid::NewGuid().ToString();
	if (!FPaths::FileExists(Python) || !FPaths::FileExists(Script) || !FPaths::FileExists(Root / TEXT("voices.bin")) ||
		!FPaths::FileExists(Root / TEXT("kokoro.onnx")) || !IFileManager::Get().MakeDirectory(*Queue, true) ||
		!FFileHelper::SaveStringToFile(TEXT("1"), *(Queue / TEXT("alive"))))
	{
		UE_LOG(LogTemp, Warning, TEXT("CrewSpeech unavailable. Check the voice environment and Saved directory."));
		return;
	}
	const FString Args = FString::Printf(TEXT("-I -u \"%s\" \"%s\" \"%s\""), *Script, *Root, *Queue);
	State = MakeShared<FBridgeSpeechState>();
	State->Queue = Queue;
	State->Cache = Base / TEXT("clips");
	State->Worker = FPlatformProcess::CreateProc(*Python, *Args, false, true, true, nullptr, -1, *Root, nullptr);
	Ticker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UCrewSpeech::Pump), .03f);
	UE_LOG(LogTemp, Log, TEXT("CrewSpeech enabled. Cache %s"), *State->Cache);
#endif
}

void UCrewSpeech::StopVoice()
{
	if (IsValid(Playing)) { Playing->Stop(); }
	Playing = nullptr;
}

void UCrewSpeech::Deinitialize()
{
	FTSTicker::GetCoreTicker().RemoveTicker(Ticker);
	StopVoice();
	if (State)
	{
		if (State->Worker.IsValid())
		{
			if (FPlatformProcess::IsProcRunning(State->Worker)) { FPlatformProcess::TerminateProc(State->Worker); }
			FPlatformProcess::CloseProc(State->Worker);
		}
		IFileManager::Get().DeleteDirectory(*State->Queue, false, true);
		State.Reset();
	}
	Super::Deinitialize();
}

void UCrewSpeech::Speak(const FCrewMember& Member, const FString& Text, bool bEmergency, bool bWarm, FString* Caption)
{
	if (!State || Text.IsEmpty() || !Member.IsFit()) { return; }
	auto& S = *State;
	const double Now = FApp::GetCurrentTime();
	const FString Tone = Delivery(Member, Text, bEmergency);
	const TCHAR* Bank = Member.Pronoun == TEXT("he") ? TEXT("m") : Member.Pronoun == TEXT("she") ? TEXT("f") : TEXT("x");
	FString Phrase = Text.Replace(TEXT("\n"), TEXT(" ")).Replace(TEXT("\r"), TEXT(" ")).TrimStartAndEnd();
	if (Phrase.IsEmpty()) { return; }
	// Keep one sentence of a long readout. All details remain visible in the log.
	if (Phrase.Len() > (bEmergency ? 240 : 170))
	{
		const int32 Break = Phrase.Find(TEXT(". "));
		if (Break == INDEX_NONE || Break >= 170) { return; }
		Phrase.LeftInline(Break + 1);
	}
	const FString Profile = FString::Printf(TEXT("%u\n%s\n%s\n%s\n%s\n"), VoiceSeed(Member), Bank,
		*Member.Species.Replace(TEXT("\n"),TEXT(" ")).Replace(TEXT("\r"),TEXT(" ")), *Tone, *Style(Member));
	const FString Id = BridgeSpeech::Digest(Profile + Phrase);
#if WITH_DEV_AUTOMATION_TESTS
	if (!bWarm && S.LastLine.IsEmpty())
	{
		extern void StartBridgeMixTest(UWorld*);
		StartBridgeMixTest(GetWorld());
	}
#endif
	if (!bWarm && Id == S.LastLine && Now - S.LastAt < 1.2) { return; }
	if (S.NextTake.Num() >= 256) { S.NextTake.Reset(); }
	int32& Take = S.NextTake.FindOrAdd(Id);
	if (!bEmergency && Phrase == Text)
	{
		Phrase = Response(Member, Text, Take);
		if (Caption) { *Caption = Phrase; }
	}
	// One consistent emergency call can be prepared before it is needed.
	const FString Payload = Profile + FString::FromInt(bEmergency ? 0 : Take) + TEXT("\n") + Phrase;
	BridgeSpeech::FLine Line;
	Line.Key = BridgeSpeech::Digest(Payload);
	Line.Label = Member.FullName();
	Line.Tone = Tone;
	Line.Start = Now;
	Line.bEmergency = bEmergency;
	Line.bCached = BridgeSpeech::HasClip(S.Cache / (Line.Key + TEXT(".pcm")));
	if (!bWarm)
	{
		if (bEmergency)
		{
			for (int32 i = S.Pending.Num()-1; i >= 0; --i)
			{
				if (!S.Pending[i].bEmergency) { S.Cancel(i); }
			}
			if (Playing && !S.bPlayingAlert)
			{
				UE_LOG(LogTemp, Log, TEXT("CrewSpeech interrupted routine speech for %s"), *Line.Label);
				StopVoice();
			}
		}
		if (S.Pending.Num() >= 3)
		{
			const int32 Routine = S.Pending.IndexOfByPredicate([](const auto& L){ return !L.bEmergency; });
			if (Routine == INDEX_NONE) { return; }
			S.Cancel(Routine);
		}
		S.LastLine = Id;
		S.LastAt = Now;
		if (!bEmergency) { Take = (Take + 1) % 4; }
	}
	if (!Line.bCached)
	{
		const FString Stem = S.Queue / ((bWarm ? TEXT("2-") : bEmergency ? TEXT("0-") : TEXT("1-")) + Line.Key);
		Line.Failure = Stem + TEXT(".error");
		IFileManager::Get().Delete(*Line.Failure);
		Line.Job = Stem + TEXT(".job");
		const FString Temp = Stem + TEXT(".tmp");
		if (!FFileHelper::SaveStringToFile(Payload, *Temp, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM) ||
			!IFileManager::Get().Move(*Line.Job, *Temp)) { return; }
	}
	if (!bWarm) { S.Pending.Add(MoveTemp(Line)); }
}

bool UCrewSpeech::GateMicrophone(bool bCaptainSpeaking)
{
	if (!State) { return false; }
	if (bCaptainSpeaking)
	{
		StopVoice();
		State->Resume = FApp::GetCurrentTime() + .18;
		return false;
	}
	return Playing != nullptr;
}

bool UCrewSpeech::Pump(float DeltaTime)
{
	auto& S = *State;
	const double Now = FApp::GetCurrentTime();
	if (Now >= S.Pulse)
	{
		if (!S.Worker.IsValid() || !FPlatformProcess::IsProcRunning(S.Worker))
		{
			UE_LOG(LogTemp, Warning, TEXT("CrewSpeech worker exited. Continuing with bridge text."));
			StopVoice();
			if (S.Worker.IsValid()) { FPlatformProcess::CloseProc(S.Worker); }
			IFileManager::Get().DeleteDirectory(*S.Queue, false, true);
			State.Reset();
			return false;
		}
		FFileHelper::SaveStringToFile(TEXT("1"), *(S.Queue / TEXT("alive")));
		S.Pulse = Now + 10.;
	}
	if (Playing && Now >= S.End)
	{
		// The mixer may have fallen behind the wall clock. Drain the remaining samples,
		// with a deadline in case an audio device has stopped rendering.
		auto* Wave = IsValid(Playing) ? Cast<USoundWaveProcedural>(Playing->GetSound()) : nullptr;
		if (!Wave || Wave->GetAvailableAudioByteCount() == 0 || Now > S.End + 1.) { StopVoice(); }
	}
	while (!S.Pending.IsEmpty() && Now - S.Pending[0].Start > (S.Pending[0].bEmergency ? 12. : 8.))
	{
		UE_LOG(LogTemp, Log, TEXT("CrewSpeech expired %s"), *S.Pending[0].Label);
		S.Cancel(0);
	}
	if (Playing || Now < S.Resume || S.Pending.IsEmpty()) { return true; }
	const auto& Line = S.Pending[0];
	if (!S.Read.IsValid())
	{
		const FString File = S.Cache / (Line.Key + TEXT(".pcm"));
		if (!BridgeSpeech::HasClip(File))
		{
			if (Line.bCached || (!Line.Failure.IsEmpty() && FPaths::FileExists(Line.Failure)))
			{
				UE_LOG(LogTemp, Warning, TEXT("CrewSpeech unavailable for %s. Keeping text."), *Line.Label);
				S.Cancel(0);
			}
			return true;
		}
		S.Reading = Line.Key;
		S.Read = Async(EAsyncExecution::ThreadPool, [File]()
		{
			TArray<uint8> Samples;
			FFileHelper::LoadFileToArray(Samples, *File);
			return Samples;
		});
		return true;
	}
	if (!S.Read.IsReady()) { return true; }
	TArray<uint8> PCM = S.Read.Get();
	S.Read.Reset();
	// An alert may have replaced the pending line while a cache read was in flight.
	if (S.Reading != Line.Key) { return true; }
	if (PCM.Num() > 0 && PCM.Num() <= BridgeSpeech::MaxBytes && PCM.Num() % 2 == 0)
	{
		auto* Wave = NewObject<USoundWaveProcedural>(this);
		Wave->SetSampleRate(BridgeSpeech::Rate);
		Wave->NumChannels = 1;
		Wave->Duration = float(PCM.Num()) / (2 * BridgeSpeech::Rate);
		Wave->SoundGroup = SOUNDGROUP_Voice;
		Wave->QueueAudio(PCM.GetData(), PCM.Num());
		Playing = UGameplayStatics::CreateSound2D(GetGameInstance(), Wave, .85f);
		if (Playing)
		{
			S.End = Now + Wave->Duration + .14;
			S.bPlayingAlert = Line.bEmergency;
			Playing->Play();
			UE_LOG(LogTemp, Log, TEXT("CrewSpeech play %s %s %s %s delay=%.3f duration=%.3f"),
				*Line.Label, *Line.Tone, Line.bCached ? TEXT("hit") : TEXT("miss"), *Line.Key,
				Now - Line.Start, Wave->Duration);
		}
	}
	S.Pending.RemoveAt(0);
	return true;
}
