#include "CrewSpeech.h"
#include "CrewTempo.h"
#include "CrewSpeechBudget.h"
#include "SlonkSettings.h"
#include "CrewRoster.h"
#include "Async/Async.h"
#include "Components/AudioComponent.h"
#include "HAL/FileManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/SecureHash.h"
#include "Sound/SoundWaveProcedural.h"

namespace BridgeSpeech
{
	constexpr int32 Rate = 24000;
	constexpr int32 MinBytes = Rate * 2 / 5; // same 200 ms minimum as the worker and bank builder
	constexpr int32 MaxBytes = 24 * Rate * 2;

	bool ValidSize(int64 Size)
	{
		return Size >= MinBytes && Size <= MaxBytes && Size % 2 == 0;
	}

	struct FLine
	{
		FString Key, Label, Tone, Job, Failure, File, Live;
		uint32 Actor = 0;
		uint64 Turn = 0, ReplyTo = 0;
		bool bAside = false;
		bool bBank = false;
		double Start = 0.;
		bool bEmergency = false;
		uint8 Weight = 0; // 2 an emergency, 1 a warning
		bool bKept = false; // a piece of what is read out: it waits for the one before it, however long that is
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
		return ValidSize(IFileManager::Get().FileSize(*Path));
	}
}

struct FBridgeSpeechState
{
	FProcHandle Worker;
	FString Queue, Cache, Bank, Collect;
	FString Interpreter, Arguments, WorkingDirectory;
	FString WorkerLog;
	FString Fault; // why there is no voice, or was none for the last new line
	bool bLaunchFailed = false;

	// Shared by the startup prediction and later misses. A silent bridge needs no process.
	bool EnsureWorker()
	{
		if (Worker.IsValid()) { return true; }
		if (bLaunchFailed) { return false; }
		// What the last one said is not what this one died of.
		IFileManager::Get().Delete(*WorkerLog, false, false, true);
		if (FFileHelper::SaveStringToFile(TEXT("1"), *(Queue / TEXT("alive"))))
		{
			Worker = FPlatformProcess::CreateProc(*Interpreter, *Arguments, false, true, true, nullptr, -1, *WorkingDirectory, nullptr);
		}
		bLaunchFailed = !Worker.IsValid();
		if (bLaunchFailed)
		{
			Fault = TEXT("Python could not be started");
			UE_LOG(LogTemp, Warning, TEXT("CrewSpeech could not start synthesis with %s. Keeping cached speech and text."), *Interpreter);
		}
		else { UE_LOG(LogTemp, Log, TEXT("CrewSpeech started synthesis worker.")); }
		return !bLaunchFailed;
	}
	FString Model;
	FCrewSpeechBudget Budget;
	bool bLimitPredictions = false;
	bool bReadLive = false;
	BridgeSpeech::FLine Stream;
	int32 Sent = 0; // raw input bytes, independent of playback speed
	FCrewTempo Tempo;
	int32 SpokenBytes = 0;
	TFuture<TArray<uint8>> Tail;
	double StreamStart = 0.;

	void EndStream()
	{
		if (!Stream.Job.IsEmpty()) { IFileManager::Get().Delete(*Stream.Job); }
		Stream = {};
		Tail.Reset();
		Sent = 0;
	}
	double AsideEnd = 0., Finished = -1.;
	uint64 NextTurn = 1, ForegroundTurn = 0;
	FCrewRecital Recital;
	FCrewMember Reciter;
	float ReciteGap = .3f;
	TFunction<const FCrewMember*()> ElseReads;
	double LeftAt = -1000., CutAt = -1000.; // when what was being read was stopped; and when the captain last called over it
	bool bCut = false;
	double RecitedFrom = 0.;
	bool bReciting = false; // (while a piece of it is being handed over)
	uint32 ForegroundActor = 0, AsideActor = 0;
	TArray<BridgeSpeech::FLine> Pending;
	TMap<FString, int32> NextTake;
	TMap<FString, FString> ForecastJobs;
	struct FPrepared { FString Key, Payload; int32 Attempts = 0; };
	TArray<FPrepared> Watch;
	bool bGather = false;
	double NextPrep = 0.;
	int32 Missing = 0;

	bool Submit(BridgeSpeech::FLine& Line, const FString& Payload, bool bWarm)
	{
		const bool bEmergency = Line.bEmergency;
		const FString Suffix = FString(TEXT("-")) + FGuid::NewGuid().ToString();
		const FString Stem = Queue / ((bWarm ? (bEmergency ? TEXT("2-") : TEXT("3-")) : bEmergency ? TEXT("0-") : TEXT("1-")) + Line.Key + Suffix);
		if (!bWarm && !Line.bAside) { Line.Live = Stem + TEXT(".live"); }
		Line.Failure = Stem + TEXT(".error");
		IFileManager::Get().Delete(*Line.Failure);
		Line.Job = Stem + TEXT(".job");
		const FString Temp = Stem + TEXT(".tmp");
		bool bThere = FFileHelper::SaveStringToFile(Payload, *Temp, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		// A virus scanner may hold the new file for a moment. (By itself the engine would wait for it for seconds, on the game thread.)
		for (int32 Try = 0; bThere && !IFileManager::Get().Move(*Line.Job, *Temp, true, false, false, true); ++Try)
		{
			if (Try == 3) { bThere = false; } else { FPlatformProcess::Sleep(.004f); }
		}
		if (!bThere) { UE_LOG(LogTemp, Warning, TEXT("CrewSpeech could not write the request for %s. Keeping text."), Line.Label.IsEmpty() ? *Line.Key : *Line.Label); }
		return bThere;
	}

	void PrepareNext(double Now)
	{
		if (Watch.IsEmpty() || Now < NextPrep || Budget.bBusy || bLaunchFailed) { return; }
		NextPrep = Now + .25;
		for (auto It = ForecastJobs.CreateIterator(); It; ++It)
		{
			if (!FPaths::FileExists(It.Value())) { It.RemoveCurrent(); }
		}
		// Only one background job at a time. A live order can displace one
		// between decoder blocks. Retry it when idle, without looping on errors.
		if (!ForecastJobs.IsEmpty()) { return; }
		while (!Watch.IsEmpty())
		{
			auto& Entry = Watch[0];
			const FString Leaf = Entry.Key + TEXT(".pcm");
			const bool bReady = BridgeSpeech::HasClip(Cache / Leaf) || (!Bank.IsEmpty() && BridgeSpeech::HasClip(Bank / Leaf));
			if (bReady || Entry.Attempts >= 2)
			{
				if (!bReady) { ++Missing; }
				Watch.RemoveAt(0);
				continue;
			}
			BridgeSpeech::FLine Line;
			Line.Key = Entry.Key;
			++Entry.Attempts;
			if (EnsureWorker() && Submit(Line, Entry.Payload, true))
			{
				ForecastJobs.Add(Line.Key, Line.Job);
				UE_LOG(LogTemp, Log, TEXT("CrewSpeech preparing %s"), *Line.Key);
			}
			return;
		}
		UE_LOG(LogTemp, Log, TEXT("CrewSpeech watch queue drained missing=%d"), Missing);
	}

	TFuture<TArray<uint8>> Read;
	FString Reading, LastLine;
	double LastAt = -10., End = 0., Pulse = 0., Probe = 0., Resume = 0.;
	double HeldFrom = -1., HeldTill = 0.; // the captain speaks: since when, and till a moment after it was last so
	bool bPlayingAlert = false;

	int32 GiveWay(uint8 New) const
	{
		TArray<uint8, TInlineAllocator<4>> Weights;
		for (const auto& Line : Pending) { Weights.Add(Line.Weight); }
		return UCrewSpeech::GiveWay(Weights, New);
	}

	// The worker writes what went wrong with a line beside the job.
	FString Why(const BridgeSpeech::FLine& Line)
	{
		FString Said;
		if (!Line.Failure.IsEmpty() && FPaths::FileExists(Line.Failure)) { FFileHelper::LoadFileToString(Said, *Line.Failure, FFileHelper::EHashOptions::None, FILEREAD_Silent); }
		Said = UCrewSpeech::LastWords(Said);
		if (!Said.IsEmpty()) { Fault = Said; }
		return Said.IsEmpty() ? TEXT("no reason was given") : Said;
	}

	void Cancel(int32 Index)
	{
		const FString& Job = Pending[Index].Job;
		if (!Job.IsEmpty()) { IFileManager::Get().Delete(*Job); }
		Pending.RemoveAt(Index);
	}

	// What waits of it goes. (What is heard of it just now is for the caller to stop.)
	void EndRecital(bool bHeard)
	{
		if (Recital.bRuns || (bHeard && Recital.Last != 0 && Recital.Last == ForegroundTurn)) { Recital.Stop(bHeard ? ForegroundTurn : 0); LeftAt = FApp::GetCurrentTime(); }
		for (int32 I = Pending.Num() - 1; I >= 0; --I) { if (Pending[I].bKept) { Cancel(I); } }
	}
};

TArray<FString> FCrewRecital::Pieces(const FString& Text, int32 Most)
{
	// The sentences: a full stop is the end of one when something else begins behind it ("2.4 hours" goes on, and so does "Dr. Rao").
	TArray<FString> Said; FString One;
	auto Ends = [&] { One.TrimStartAndEndInline(); if (!One.IsEmpty()) { Said.Add(One); } One.Reset(); };
	for (int32 i = 0; i < Text.Len(); ++i)
	{
		const TCHAR C = Text[i];
		if (C == TEXT('\n') || C == TEXT('\r')) { if (!One.TrimStartAndEnd().IsEmpty() && FChar::IsAlnum(One.TrimEnd()[One.TrimEnd().Len() - 1])) { One.TrimEndInline(); One += TEXT('.'); } Ends(); continue; }
		One += C; if (C != TEXT('.') && C != TEXT('!') && C != TEXT('?')) { continue; }
		while (i + 1 < Text.Len() && (Text[i + 1] == TEXT('"') || Text[i + 1] == TEXT('\'') || Text[i + 1] == TEXT(')') || Text[i + 1] == TCHAR(0x201D))) { One += Text[++i]; }
		if (i + 1 < Text.Len() && !FChar::IsWhitespace(Text[i + 1])) { continue; }
		bool bTitle = false; if (C == TEXT('.')) { for (const TCHAR* X : { TEXT("Dr."), TEXT("Lt."), TEXT("Cmdr."), TEXT("Ens."), TEXT("Capt."), TEXT("Mr."), TEXT("Ms."), TEXT("St."), TEXT("No."), TEXT("j.g."), TEXT("Adm.") }) { bTitle |= One.EndsWith(X, ESearchCase::CaseSensitive) && (One.Len() == FCString::Strlen(X) || !FChar::IsAlnum(One[One.Len() - FCString::Strlen(X) - 1])); } }
		if (!bTitle) { Ends(); }
	}
	Ends();
	TArray<FString> Out;
	for (FString& S : Said)
	{
		if (Out.Num() > 0 && Out.Last().Len() + 1 + S.Len() <= Most) { Out.Last() += TEXT(" ") + S; continue; }
		while (S.Len() > Most)
		{
			// (Where it pauses, as near the end of what there is room for as may be; or between two words.)
			int32 Cut = INDEX_NONE; for (const TCHAR* At : { TEXT("; "), TEXT(": "), TEXT(", ") }) { if (Cut == INDEX_NONE) { const int32 k = S.Find(At, ESearchCase::CaseSensitive, ESearchDir::FromEnd, Most - 1); if (k > Most / 3) { Cut = k + 1; } } }
			if (Cut == INDEX_NONE) { const int32 k = S.Find(TEXT(" "), ESearchCase::CaseSensitive, ESearchDir::FromEnd, Most - 1); Cut = k > 0 ? k : Most; }
			Out.Add(S.Left(Cut).TrimEnd()); S = S.Mid(Cut).TrimStart();
		}
		if (!S.IsEmpty()) { Out.Add(S); }
	}
	return Out;
}

bool UCrewSpeech::CanRecite() const
{
	const UGameInstance* GI = GetGameInstance(); const auto* Prefs = GI ? GI->GetSubsystem<USlonkSettingsSubsystem>() : nullptr;
	return State && !State->bLaunchFailed && (!Prefs || USlonkSettingsSubsystem::AllowsSpeech(Prefs->GetReports(), false, false));
}

bool UCrewSpeech::Recite(const FCrewMember& Reader, const TArray<FString>& Lines, float Gap, TFunction<const FCrewMember*()> Else)
{
	Forget();
	if (!CanRecite() || !Reader.IsFit() || Lines.Num() == 0) { return false; }
	State->Reciter = Reader; State->ElseReads = MoveTemp(Else); State->ReciteGap = Gap; State->RecitedFrom = FApp::GetCurrentTime(); State->Recital.Begin(Lines);
	return true;
}

void UCrewSpeech::Hush()
{
	if (!State) { return; }
	const bool bOurs = Playing && State->Recital.Last != 0 && State->Recital.Last == State->ForegroundTurn;
	State->EndRecital(Playing != nullptr);
	if (bOurs) { StopVoice(); State->ForegroundTurn = 0; State->Finished = FApp::GetCurrentTime(); }
}

bool UCrewSpeech::ReadOn()
{
	if (!CanRecite() || !State->Recital.GoOn()) { return false; }
	State->RecitedFrom = FApp::GetCurrentTime(); State->bCut = false;
	return true;
}

void UCrewSpeech::Forget() { if (State) { Hush(); State->Recital = FCrewRecital(); State->bCut = false; } }
void UCrewSpeech::Settled() { if (State) { State->bCut = false; } }
bool UCrewSpeech::WasCalledOver() const { return State && State->bCut && FApp::GetCurrentTime() - State->CutAt < 6.0; }

// (The last piece is heard for a while after there is nothing more to hand over.)
bool UCrewSpeech::IsReciting() const { return State && (State->Recital.bRuns || (Playing && State->Recital.Last != 0 && State->Recital.Last == State->ForegroundTurn)); }
bool UCrewSpeech::IsHushed() const { return State && State->Recital.IsLeft() && FApp::GetCurrentTime() - State->LeftAt < 90.0; }

// Response gaps are measured from the end of the previous line, including any
// breathing already in its audio. A warning never waits for a conversational pause.
float UCrewSpeech::Handoff(const FString& Tone, bool bSameSpeaker, bool bEmergency, bool bReply)
{
	if (bEmergency) { return 0.f; }
	if (bSameSpeaker) { return .18f; }
	if (bReply) { return Tone == TEXT("calm") ? .08f : .035f; }
	if (Tone == TEXT("anxious") || Tone == TEXT("worried") || Tone == TEXT("tense") || Tone == TEXT("frustrated")) { return .045f; }
	return Tone == TEXT("relieved") ? .26f : .12f;
}

bool UCrewSpeech::AllowAside(bool bAlarm, bool bOccupied, bool bSameSpeaker, double Age)
{
	return !bAlarm && !bOccupied && !bSameSpeaker && Age <= 2.;
}

bool UCrewSpeech::MayBegin(bool bEmergency, double Held)
{
	return Held < 0. || (bEmergency && Held > 3.);
}

int32 UCrewSpeech::GiveWay(TConstArrayView<uint8> Waiting, uint8 New)
{
	int32 Out = INDEX_NONE;
	for (int32 I = 0; I < Waiting.Num(); ++I)
	{
		if (Waiting[I] <= New && (Out == INDEX_NONE || Waiting[I] < Waiting[Out])) { Out = I; }
	}
	return Out;
}

FString UCrewSpeech::LastWords(const FString& Log)
{
	TArray<FString> Lines;
	Log.ParseIntoArrayLines(Lines);
	for (int32 I = Lines.Num() - 1; I >= 0; --I)
	{
		const FString Line = Lines[I].TrimStartAndEnd();
		if (!Line.IsEmpty()) { return Line.Len() > 160 ? Line.Left(157) + TEXT("...") : Line; }
	}
	return FString();
}

FString UCrewSpeech::Status() const
{
	FString Why = State && !State->Fault.IsEmpty() ? State->Fault : Fault;
	if (!Why.IsEmpty())
	{
		Why.RemoveFromEnd(TEXT("."));
		// (An asterisk is a mark of emphasis on the page.)
		return FString::Printf(TEXT("The crew's voices do not work now. %s. The game's log has more."), *Why.Replace(TEXT("*"), TEXT("")));
	}
	if (!State) { return TEXT("No crew voices are set up here, so nothing is spoken."); }
	return State->Worker.IsValid() ? TEXT("The crew's voices are running.") : TEXT("The crew's voices are set up.");
}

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
	if (Text == TEXT("Power balanced across all systems."))
	{
		static const TCHAR* const Options[] = {
			TEXT("Power balanced across all systems."), TEXT("All systems back at balanced power."),
			TEXT("Power's balanced again, Captain."), TEXT("Power's balanced.") };
		return Options[Pick];
	}
	if (Text == TEXT("Shield power confirmed."))
	{
		static const TCHAR* const Options[] = {
			TEXT("Shield power confirmed."), TEXT("Shield power is up."),
			TEXT("I've got the extra power to shields."), TEXT("More power to shields. Confirmed.") };
		return Options[Pick];
	}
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
	if (Member.Stress >= .77f + .12f * Resolve) { return TEXT("anxious"); }
	if (Member.Stress >= .52f + .23f * Resolve) { return TEXT("worried"); }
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
	if (!FParse::Value(FCommandLine::Get(), TEXT("CrewVoiceRoot="), Root) ||
		IsRunningCommandlet() || FParse::Param(FCommandLine::Get(), TEXT("nosound"))) { return; }
	if (FPaths::IsRelative(Root))
	{
		Fault = TEXT("Their folder has to be given in full");
		UE_LOG(LogTemp, Warning, TEXT("CrewSpeech needs an absolute -CrewVoiceRoot, not %s. Keeping text."), *Root);
		return;
	}
	// A backslash at the end would escape the quotation mark behind it.
	FPaths::NormalizeDirectoryName(Root);
	// Only the trusted registry chooses an interpreter. The command line selects a section.
	const FString Tools = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("../tools/crew_speech"));
	FString Model;
	if (!FParse::Value(FCommandLine::Get(), TEXT("CrewVoiceModel="), Model))
	{
		Model = FParse::Param(FCommandLine::Get(), TEXT("CrewQwen")) ? TEXT("qwen") : TEXT("kokoro");
	}
	Model.ToLowerInline();
	FConfigFile Registry;
	Registry.Read(Tools / TEXT("models.ini"));
	FString Environment, Revision, MacOnly, Banks;
	Registry.GetString(*Model, TEXT("MacOnly"), MacOnly);
	Registry.GetString(*Model, TEXT("Banks"), Banks);
	if (Model.IsEmpty() || Model.Len() > 48 || Model.GetCharArray().ContainsByPredicate(
		[](TCHAR C) { return C && !FChar::IsAlnum(C) && C != '_'; }) ||
		!Registry.GetString(*Model, TEXT("Environment"), Environment) ||
		!Registry.GetString(*Model, TEXT("Revision"), Revision) || !Revision.IsNumeric() ||
		(!PLATFORM_MAC && MacOnly == TEXT("yes")))
	{
		Fault = FString::Printf(TEXT("There is no voice \"%s\" for this computer"), *Model);
		UE_LOG(LogTemp, Warning, TEXT("CrewSpeech model %s unavailable on this platform. Keeping text."), *Model);
		return;
	}
#if PLATFORM_WINDOWS
	const FString Python = Root / Environment / TEXT("Scripts/python.exe");
#else
	const FString Python = Root / Environment / TEXT("bin/python");
#endif
	const FString Script = Tools / TEXT("worker.py");
	const FString Base = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() /
		TEXT("CrewSpeech") / Model / Revision);
	const FString Queue = Base / FGuid::NewGuid().ToString();
	if (!IFileManager::Get().MakeDirectory(*Queue, true) ||
		!FFileHelper::SaveStringToFile(TEXT("1"), *(Queue / TEXT("alive"))))
	{
		Fault = TEXT("Nothing can be written to the Saved folder");
		UE_LOG(LogTemp, Warning, TEXT("CrewSpeech unavailable. Check the voice environment and Saved directory."));
		return;
	}
	const FString Args = FString::Printf(TEXT("-I -u \"%s\" \"%s\" \"%s\" %s"), *Script, *Root, *Queue, *Model);
	State = MakeShared<FBridgeSpeechState>();
	State->Queue = Queue;
	State->Model = Model;
	State->bLimitPredictions = Model == TEXT("qwen") && !FParse::Param(FCommandLine::Get(), TEXT("CrewVoiceUnthrottled"));
	if (const auto* Prefs = GetGameInstance()->GetSubsystem<USlonkSettingsSubsystem>())
	{
		UE_LOG(LogTemp, Log, TEXT("CrewPrefs loaded reports=%d pace=%d"), int32(Prefs->GetReports()), Prefs->GetSpeechPercent());
	}
	State->Cache = Base / TEXT("clips");
	State->WorkerLog = Base / TEXT("worker.log");
	// A bank is an optional, explicitly selected set of offline performances. The
	// normal cache remains independent so disabling it never changes anyone's voice.
	FString Bank;
	if ((Banks == TEXT("yes") || Banks == TEXT("versioned")) && FParse::Value(FCommandLine::Get(), TEXT("CrewVoiceBank="), Bank) && !Bank.IsEmpty() &&
		Bank.Len() <= 48 && !Bank.GetCharArray().ContainsByPredicate([](TCHAR C) { return C && !FChar::IsAlnum(C) && C != '-' && C != '_'; }))
	{
		State->Bank = Root / TEXT("Banks") / Bank;
		if (Banks == TEXT("versioned")) { State->Bank = State->Bank / Model / Revision; }
	}
	// Explicit development rehearsal. Save exact payloads locally, without starting inference.
	if (FParse::Param(FCommandLine::Get(), TEXT("CrewVoiceCollect")))
	{
		State->Collect = Base / TEXT("requests");
		if (!IFileManager::Get().MakeDirectory(*State->Collect, true))
		{
			UE_LOG(LogTemp, Error, TEXT("CrewSpeech could not create rehearsal directory"));
		}
		UE_LOG(LogTemp, Log, TEXT("CrewSpeech silent rehearsal %s"), *State->Collect);
	}
	if (!FPaths::FileExists(Python) || !FPaths::FileExists(Script))
	{
		State->bLaunchFailed = true;
		State->Fault = FPaths::FileExists(Script) ? TEXT("There is no Python in their folder") : TEXT("tools/crew_speech is missing");
		UE_LOG(LogTemp, Warning, TEXT("CrewSpeech interpreter or worker missing: %s. Using prepared clips and text."),
			FPaths::FileExists(Script) ? *Python : *Script);
	}
	State->Interpreter = Python;
	State->Arguments = Args;
	State->WorkingDirectory = Root;
	Ticker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UCrewSpeech::Pump), .03f);
	UE_LOG(LogTemp, Log, TEXT("CrewSpeech enabled. Cache %s"), *State->Cache);
#endif
}

void UCrewSpeech::StopVoice()
{
	if (State) { State->EndStream(); }
	if (IsValid(Playing)) { Playing->Stop(); }
	Playing = nullptr;
}

void UCrewSpeech::StopAside(float Fade)
{
	if (IsValid(Aside))
	{
		if (Fade > 0.f) { Aside->FadeOut(Fade, 0.f); }
		else { Aside->Stop(); }
	}
	Aside = nullptr;
}

void UCrewSpeech::Deinitialize()
{
	FTSTicker::GetCoreTicker().RemoveTicker(Ticker);
	StopVoice();
	StopAside(0.f);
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

void UCrewSpeech::PrepareWatch(TFunctionRef<void()> Gather)
{
	if (!State || State->bLaunchFailed || !State->Collect.IsEmpty() || FParse::Param(FCommandLine::Get(), TEXT("CrewVoiceOnDemand"))) { return; }
	auto& S = *State;
	if (!S.Bank.IsEmpty() && !FParse::Param(FCommandLine::Get(), TEXT("CrewVoicePrepare"))) { return; }
	S.Watch.Reset();
	S.Missing = 0;
	TGuardValue<bool> Guard(S.bGather, true);
	Gather();
	if (S.Watch.IsEmpty()) { return; }
	// Start loading weights now. Decoder work waits for idle frames.
	S.EnsureWorker();
	S.NextPrep = FApp::GetCurrentTime() + 1.5;
	UE_LOG(LogTemp, Log, TEXT("CrewSpeech watch requests=%d"), S.Watch.Num());
}

uint64 UCrewSpeech::Speak(const FCrewMember& Member, const FString& Text, bool bEmergency, bool bWarm, FString* Caption, bool bAside, ECrewSpeechAct Act, uint64 ReplyTo, bool bWarning)
{
	if (!State || Text.IsEmpty() || !Member.IsFit()) { return 0; }
	auto& S = *State;
	const double Now = FApp::GetCurrentTime();
	const auto* Prefs = GetGameInstance()->GetSubsystem<USlonkSettingsSubsystem>();
	// Keep immediate captions and the receiving station's text confirmation.
	// Muted lines never create jobs or advance the spoken take counter.
	if (Prefs && !USlonkSettingsSubsystem::AllowsSpeech(Prefs->GetReports(), bEmergency, bAside))
	{
		return bWarm ? 0 : S.NextTurn++;
	}
	if (bWarm && !bEmergency && FParse::Param(FCommandLine::Get(), TEXT("CrewVoiceOnDemand"))) { return 0; }
	const FString Tone = !bEmergency && Act == ECrewSpeechAct::Recovery ? TEXT("relieved") : Delivery(Member, Text, bEmergency);
	const TCHAR* Bank = Member.Pronoun == TEXT("he") ? TEXT("m") : Member.Pronoun == TEXT("she") ? TEXT("f") : TEXT("x");
	FString Phrase = Text.Replace(TEXT("\n"), TEXT(" ")).Replace(TEXT("\r"), TEXT(" ")).TrimStartAndEnd();
	if (Phrase.IsEmpty()) { return 0; }
	// Keep one sentence of a long readout. All details remain visible in the log.
	if (Phrase.Len() > (bEmergency ? 240 : 170))
	{
		const int32 Break = Phrase.Find(TEXT(". "));
		if (Break == INDEX_NONE || Break >= 170) { return 0; }
		Phrase.LeftInline(Break + 1);
	}
	const FString Profile = FString::Printf(TEXT("%u\n%s\n%s\n%s\n%s\n"), VoiceSeed(Member), Bank,
		*Member.Species.Replace(TEXT("\n"),TEXT(" ")).Replace(TEXT("\r"),TEXT(" ")), *Tone, *Style(Member));
	// Automatic delivery retains the seven-field bank key and the original take seed.
	static const TCHAR* const Acts[] = { TEXT(""), TEXT("\nreport"), TEXT("\nwarning"), TEXT("\norder"),
		TEXT("\nquestion"), TEXT("\nreadout"), TEXT("\nrecovery"), TEXT("\nacknowledgement") };
	if (int32(Act) >= int32(UE_ARRAY_COUNT(Acts))) { return 0; }
	const TCHAR* Direction = Acts[int32(Act)];
	const FString Id = BridgeSpeech::Digest(Profile + Phrase + Direction);
#if WITH_DEV_AUTOMATION_TESTS
	if (!bWarm && S.Collect.IsEmpty() && S.LastLine.IsEmpty())
	{
		extern void StartBridgeMixTest(UWorld*);
		StartBridgeMixTest(GetWorld());
	}
#endif
	if (!bWarm && !S.bReciting && Id == S.LastLine && Now - S.LastAt < 1.2) { return 0; }
	if (!bWarm && S.NextTake.Num() >= 256) { S.NextTake.Reset(); }
	const int32 Take = S.NextTake.FindRef(Id);
	if (!bEmergency && Phrase == Text)
	{
		Phrase = Response(Member, Text, Take);
		if (Caption) { *Caption = Phrase; }
	}
	// One consistent emergency call can be prepared before it is needed.
	const FString Payload = Profile + FString::FromInt(bEmergency ? 0 : Take) + TEXT("\n") + Phrase + Direction;
	BridgeSpeech::FLine Line;
	Line.Key = BridgeSpeech::Digest(Payload);
	Line.Label = Member.FullName();
	Line.Tone = Tone;
	Line.Start = Now;
	Line.bEmergency = bEmergency;
	Line.Weight = bEmergency ? 2 : bWarning ? 1 : 0;
	Line.Actor = VoiceSeed(Member);
	Line.Turn = bWarm ? 0 : S.NextTurn++;
	Line.ReplyTo = ReplyTo;
	Line.bKept = S.bReciting;
	if (ReplyTo)
	{
		// Only the immediately preceding direct turn can invite an answer.
		const int32 Before = S.Pending.FindLastByPredicate([](const auto& Each) { return !Each.bKept; }); const bool bQueued = Before != INDEX_NONE;
		const uint64 Parent = bQueued ? S.Pending[Before].Turn : S.ForegroundTurn;
		const uint32 Speaker = bQueued ? S.Pending[Before].Actor : S.ForegroundActor;
		if (ReplyTo != Parent || Speaker == Line.Actor || S.Pending.Num() >= 3) { return 0; }
	}
	Line.bAside = bAside && !bEmergency;
	if (Line.bAside && (!AllowAside(Playing && S.bPlayingAlert, Aside != nullptr,
		Playing && S.ForegroundActor == Line.Actor, 0.) || !S.Pending.IsEmpty())) { return 0; }
	if (!S.Collect.IsEmpty())
	{
		const FString Request = S.Collect / (Line.Key + TEXT(".request"));
		if (!FFileHelper::SaveStringToFile(Payload, *Request, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
		{
			UE_LOG(LogTemp, Error, TEXT("CrewSpeech failed to collect %s"), *Line.Key);
			return 0;
		}
		if (!bWarm)
		{
			S.LastLine = Id;
			S.LastAt = Now;
			if (!bEmergency) { S.NextTake.Add(Id, (Take + 1) % 4); }
			// Preserve the reply check even though this rehearsal has no audio queue.
			if (!Line.bAside) { S.ForegroundTurn = Line.Turn; S.ForegroundActor = Line.Actor; }
		}
		UE_LOG(LogTemp, Log, TEXT("CrewSpeech collected %s %s"), *Line.Key, *Tone);
		return Line.Turn;
	}
	if (S.bGather && bWarm)
	{
		S.Watch.Add({Line.Key, Payload});
		return 0;
	}
	const FString Leaf = Line.Key + TEXT(".pcm");
	Line.bBank = !S.Bank.IsEmpty() && BridgeSpeech::HasClip(S.Bank / Leaf);
	Line.File = (Line.bBank ? S.Bank : S.Cache) / Leaf;
	Line.bCached = Line.bBank || BridgeSpeech::HasClip(Line.File);
	if (!bWarm && S.Pending.Num() >= 3 && S.GiveWay(Line.Weight) == INDEX_NONE) { return 0; }
	// With a selected bank, leave the GPU idle until a genuine miss.
	// Keep missing red alert preparation at its existing priority.
	if (bWarm && !S.Bank.IsEmpty() && (Line.bCached || !bEmergency)) { return 0; }
	// Even when the alert is cached, load the model during bridge setup so
	// a new order will not wait for the Python interpreter and Metal weights.
	if (bWarm && Line.bCached && !S.Worker.IsValid() && !FParse::Param(FCommandLine::Get(), TEXT("CrewVoiceOnDemand")))
	{
		S.EnsureWorker();
	}
	if (!Line.bCached)
	{
		if (bWarm && !bEmergency)
		{
			for (auto It = S.ForecastJobs.CreateIterator(); It; ++It)
			{
				if (!FPaths::FileExists(It.Value())) { It.RemoveCurrent(); }
			}
			if (S.Budget.bBusy)
			{
				UE_LOG(LogTemp, Log, TEXT("CrewSpeech skipped prediction under load %s"), *Line.Key);
				return 0;
			}
			if (S.ForecastJobs.Contains(Line.Key) || S.ForecastJobs.Num() >= 4) { return 0; }
		}
		if (!S.EnsureWorker() || !S.Submit(Line, Payload, bWarm))
		{
			// There may be a prepared clip of the next reading.
			if (!bWarm && !bEmergency) { S.NextTake.Add(Id, (Take + 1) % 4); }
			return 0;
		}
		if (bWarm && !bEmergency)
		{
			S.ForecastJobs.Add(Line.Key, Line.Job);
			UE_LOG(LogTemp, Log, TEXT("CrewSpeech predicted %s"), *Line.Key);
		}
	}
	if (bWarm) { return 0; }
	// Nobody is cut short, and nothing dropped, before the new line is there or on its way.
	if (bEmergency)
	{
		S.EndRecital(Playing != nullptr);
		for (int32 i = S.Pending.Num()-1; i >= 0; --i)
		{
			if (!S.Pending[i].bEmergency) { S.Cancel(i); }
		}
		StopAside(.06f);
		if (Playing && !S.bPlayingAlert)
		{
			UE_LOG(LogTemp, Log, TEXT("CrewSpeech interrupted routine speech for %s"), *Line.Label);
			// A rapid release prevents a click when a call cuts through a vowel.
			S.EndStream();
			if (IsValid(Playing)) { Playing->FadeOut(.09f, 0.f); }
			Playing = nullptr;
			S.Finished = Now;
		}
	}
	// A slow, uncached side remark must never hold up a direct reply.
	if (!Line.bAside && !S.Pending.IsEmpty() && S.Pending[0].bAside) { S.Cancel(0); }
	if (S.Pending.Num() >= 3)
	{
		const int32 Out = S.GiveWay(Line.Weight);
		UE_LOG(LogTemp, Log, TEXT("CrewSpeech dropped %s for a later report"), *S.Pending[Out].Label);
		if (S.Pending[Out].bKept) { S.Recital.Turn = 0; }   // (that piece is asked for again, as often as that takes)
		S.Cancel(Out);
	}
	S.LastLine = Id;
	S.LastAt = Now;
	if (!bEmergency) { S.NextTake.Add(Id, (Take + 1) % 4); }
	const uint64 Turn = Line.Turn;
	// (Whatever there is to be reported goes before the next piece of what is being read.)
	const int32 Kept = Line.bKept ? INDEX_NONE : S.Pending.IndexOfByPredicate([](const auto& Each) { return Each.bKept; });
	S.Pending.Insert(MoveTemp(Line), Kept == INDEX_NONE ? S.Pending.Num() : Kept);
	return Turn;
}

bool UCrewSpeech::GateMicrophone(ECaptainTalk Captain)
{
	if (!State) { return false; }
	auto& S = *State;
	const double Now = FApp::GetCurrentTime();
	if (Captain == ECaptainTalk::Calls)
	{
		S.bCut |= IsReciting(); if (S.bCut) { S.CutAt = Now; }
		S.EndRecital(Playing != nullptr);
		StopVoice();
		StopAside(0.f);
		S.ForegroundTurn = 0;
		S.Resume = Now + .18;
		return false;
	}
	if (Captain == ECaptainTalk::Speaks)
	{
		// The microphone may be shut or the pawn changed before this is said to be over, so it runs out by itself.
		if (Now >= S.HeldTill) { S.HeldFrom = Now; }
		S.HeldTill = Now + .18;
	}
	return Playing != nullptr || Aside != nullptr;
}

// The worker appends to a private file while synthesizing. Once it publishes the
// finished clip the remainder can be read from the cache at exactly the same offset.
static bool FeedBridgeStream(FBridgeSpeechState& S, UAudioComponent* Component, double Now)
{
	auto* Wave = IsValid(Component) ? Cast<USoundWaveProcedural>(Component->GetSound()) : nullptr;
	if (!Wave || Now - S.StreamStart > 30. || FPaths::FileExists(S.Stream.Failure)) { return false; }
	auto Append = [&](TArray<uint8>& Samples, bool bFlush)
	{
		S.Tempo.Process(Samples, bFlush);
		if (Samples.IsEmpty()) { return; }
		if (Wave->GetAvailableAudioByteCount() == 0)
		{
			UE_LOG(LogTemp, Warning, TEXT("CrewSpeech stream buffer empty %s"), *S.Stream.Key);
		}
		Wave->QueueAudio(Samples.GetData(), Samples.Num());
		S.SpokenBytes += Samples.Num();
		S.End = FMath::Max(S.End, Now) + double(Samples.Num()) / (2 * BridgeSpeech::Rate);
	};
	if (S.Tail.IsValid())
	{
		if (!S.Tail.IsReady()) { return true; }
		TArray<uint8> Samples = S.Tail.Get();
		S.Tail.Reset();
		if (Samples.Num() > 0)
		{
			if (S.Sent + Samples.Num() > BridgeSpeech::MaxBytes || Samples.Num() % 2) { return false; }
			S.Sent += Samples.Num();
			Append(Samples, false);
		}
	}
	const bool bFinal = BridgeSpeech::HasClip(S.Stream.File);
	const FString File = bFinal ? S.Stream.File : S.Stream.Live;
	const int64 Size = IFileManager::Get().FileSize(*File);
	if (Size > BridgeSpeech::MaxBytes || (bFinal && Size < S.Sent)) { return false; }
	if (bFinal && Size == S.Sent)
	{
		TArray<uint8> Remainder;
		Append(Remainder, true);
		UE_LOG(LogTemp, Log, TEXT("CrewSpeech complete %s duration=%.3f"), *S.Stream.Key,
			double(S.SpokenBytes) / (2 * BridgeSpeech::Rate));
		S.EndStream();
	}
	else if (Size > S.Sent && Size % 2 == 0)
	{
		S.Tail = Async(EAsyncExecution::ThreadPool, [File, Size, Offset = S.Sent]()
		{
			TArray<uint8> Data;
			TUniquePtr<FArchive> Reader(IFileManager::Get().CreateFileReader(*File));
			if (Reader && Reader->TotalSize() >= Size)
			{
				Reader->Seek(Offset);
				Data.SetNumUninitialized(int32(Size) - Offset);
				Reader->Serialize(Data.GetData(), Data.Num());
				if (Reader->IsError()) { Data.Reset(); }
			}
			return Data;
		});
	}
	return true;
}

bool UCrewSpeech::Pump(float DeltaTime)
{
	auto& S = *State;
	const double Now = FApp::GetCurrentTime();
	if (S.bLimitPredictions)
	{
		const bool bWasBusy = S.Budget.bBusy;
		S.Budget.Sample(FPlatformTime::Seconds(), GFrameCounter);
		if (S.Budget.bBusy != bWasBusy)
		{
			UE_LOG(LogTemp, Log, TEXT("CrewSpeech predictions %s"), S.Budget.bBusy ? TEXT("paused") : TEXT("resumed"));
			if (S.Budget.bBusy)
			{
				// Deleting a speculative job stops it at the next decoder block.
				// Preserve work already promoted by a matching live request.
				for (auto It = S.ForecastJobs.CreateIterator(); It; ++It)
				{
					if (S.Pending.ContainsByPredicate([&](const auto& Line) { return Line.Key == It.Key(); })) { continue; }
					IFileManager::Get().Delete(*It.Value());
					It.RemoveCurrent();
				}
			}
		}
	}
	// If the worker dies, a missing line must not hold up prepared speech.
	// Poll more often while waiting for synthesis than on an idle bridge.
	const bool bWaiting = !S.Stream.Live.IsEmpty() || (!S.Pending.IsEmpty() && !S.Pending[0].bCached);
	if (S.Worker.IsValid() && (Now >= S.Pulse || (bWaiting && Now >= S.Probe)))
	{
		S.Probe = Now + .5;
		if (!FPlatformProcess::IsProcRunning(S.Worker))
		{
			int32 Code = -1;
			if (!FPlatformProcess::GetProcReturnCode(S.Worker, &Code)) { Code = -1; }
			FPlatformProcess::CloseProc(S.Worker);
			S.Worker = FProcHandle();
			if (Code == 0)
			{
				// It ends by itself when it has not heard of the game for a while: the computer slept, or the game stood still.
				UE_LOG(LogTemp, Log, TEXT("CrewSpeech worker ended. It starts again with the next new line."));
			}
			else
			{
				FString Said;
				FFileHelper::LoadFileToString(Said, *S.WorkerLog, FFileHelper::EHashOptions::None, FILEREAD_Silent);
				S.bLaunchFailed = true;
				// Python ends with 1 after an error of its own, which is the last line. A crash leaves something else there, or nothing.
				S.Fault = Code == 1 ? LastWords(Said) : FString();
				if (S.Fault.IsEmpty()) { S.Fault = FString::Printf(TEXT("Their program ended with code %d"), Code); }
				UE_LOG(LogTemp, Warning, TEXT("CrewSpeech worker exited with code %d: %s. Using prepared clips and text. See %s"), Code, *S.Fault, *S.WorkerLog);
			}
			S.ForecastJobs.Reset();
			S.Watch.Reset();
			S.Read.Reset();
			if (!S.Stream.Live.IsEmpty() && !BridgeSpeech::HasClip(S.Stream.File))
			{
				StopVoice();
				S.ForegroundTurn = 0;
				S.Finished = Now;
			}
			for (int32 I = S.Pending.Num() - 1; I >= 0; --I)
			{
				if (!BridgeSpeech::HasClip(S.Pending[I].File)) { S.Cancel(I); }
			}
			IFileManager::Get().DeleteDirectory(*S.Queue, false, true);
		}
		else if (Now >= S.Pulse)
		{
			FFileHelper::SaveStringToFile(TEXT("1"), *(S.Queue / TEXT("alive")));
			S.Pulse = Now + 10.;
		}
	}
	const auto* Prefs = GetGameInstance()->GetSubsystem<USlonkSettingsSubsystem>();
	const ECrewReports Mode = Prefs ? Prefs->GetReports() : ECrewReports::All;
	if (Mode < ECrewReports::Direct && !S.ForecastJobs.IsEmpty())
	{
		for (const auto& Job : S.ForecastJobs) { IFileManager::Get().Delete(*Job.Value); }
		S.ForecastJobs.Reset();
	}
	if (Aside && (Now >= S.AsideEnd || Mode != ECrewReports::All)) { StopAside(0.f); }
	if (Playing && !USlonkSettingsSubsystem::AllowsSpeech(Mode, S.bPlayingAlert, false))
	{
		StopVoice();
		S.ForegroundTurn = 0;
		S.Finished = Now;
	}
	for (int32 I = S.Pending.Num() - 1; I >= 0; --I)
	{
		const auto& Waiting = S.Pending[I];
		if (!USlonkSettingsSubsystem::AllowsSpeech(Mode, Waiting.bEmergency, Waiting.bAside)) { S.Cancel(I); }
	}
	if (!S.Stream.Live.IsEmpty() && !FeedBridgeStream(S, Playing, Now))
	{
		UE_LOG(LogTemp, Warning, TEXT("CrewSpeech stream stopped %s: %s. Keeping text."), *S.Stream.Key, *S.Why(S.Stream));
		StopVoice();
		S.ForegroundTurn = 0;
		S.Finished = Now;
	}
	if (Playing && S.Stream.Live.IsEmpty() && Now >= S.End)
	{
		// The mixer may have fallen behind the wall clock. Drain the remaining samples,
		// with a deadline in case an audio device has stopped rendering.
		auto* Wave = IsValid(Playing) ? Cast<USoundWaveProcedural>(Playing->GetSound()) : nullptr;
		if (!Wave || Wave->GetAvailableAudioByteCount() == 0 || Now > S.End + 1.) { StopVoice(); S.Finished = S.End; }
	}
	// A slow live first line can consume most of the ordinary timeout.
	// Give its answer a short window after the speaker actually finishes.
	while (!S.Pending.IsEmpty() && Now - S.Pending[0].Start > (S.Pending[0].bEmergency ? 12. : 8.))
	{
		if (S.Pending[0].bKept && (Playing || Now < FMath::Max(S.Finished, S.HeldTill) + 10.)) { break; }
		if (S.Pending[0].ReplyTo && S.Pending[0].ReplyTo == S.ForegroundTurn &&
			(Playing || Now < S.Finished + 1.5)) { break; }
		UE_LOG(LogTemp, Log, TEXT("CrewSpeech expired %s"), *S.Pending[0].Label);
		S.Cancel(0);
	}
	if (Mode >= ECrewReports::Direct && !Playing && !Aside && S.Pending.IsEmpty() &&
		Now >= S.Resume && Now >= S.Finished + .5)
	{
		S.PrepareNext(Now);
	}
	if (S.Recital.Wants(S.ForegroundTurn, S.Recital.Turn != 0 && S.Pending.ContainsByPredicate([&S](const auto& Line) { return Line.Turn == S.Recital.Turn; })) && S.Pending.Num() < 3)
	{
		// (Who began to read may be hurt by now, or gone. Then somebody else goes on with it, or it is left.)
		const UGameInstance* GI = GetGameInstance(); const UCrewRosterSubsystem* R = GI ? GI->GetSubsystem<UCrewRosterSubsystem>() : nullptr; const FCrewMember* Is = R ? R->Find(S.Reciter.Id) : nullptr;
		const bool bCan = !R || (Is && Is->IsFit() && Is->IsAboard()); const FCrewMember* const Else = bCan || !S.ElseReads ? nullptr : S.ElseReads(); if (Else) { S.Reciter = *Else; }
		if (bCan || Else)
		{
			TGuardValue<bool> Hands(S.bReciting, true);
			const FString Piece = S.Recital.Lines[S.Recital.At]; S.Recital.Gave(Speak(S.Reciter, Piece, false, false, nullptr, false, ECrewSpeechAct::Readout));
		}
		else { S.EndRecital(Playing != nullptr); }
	}
	if (Now < S.Resume || S.Pending.IsEmpty() || !MayBegin(S.Pending[0].bEmergency, Now < S.HeldTill ? Now - S.HeldFrom : -1.)) { return true; }
	const auto& Line = S.Pending[0];
	// If the parent expired, failed, or was interrupted, discard its answer.
	if (Line.ReplyTo && Line.ReplyTo != S.ForegroundTurn)
	{
		S.Cancel(0);
		return true;
	}
	const bool Same = S.ForegroundActor == Line.Actor;
	if (Line.bAside && !AllowAside(Playing && S.bPlayingAlert, Aside != nullptr, Playing && Same, Now - Line.Start))
	{
		S.Cancel(0);
		return true;
	}
	// Prefetch even while another officer is talking. Only the start of playback waits.
	if (!S.Read.IsValid())
	{
		S.bReadLive = !Line.Live.IsEmpty() && !BridgeSpeech::HasClip(Line.File) && BridgeSpeech::HasClip(Line.Live);
		const FString File = S.bReadLive ? Line.Live : Line.File;
		if (!BridgeSpeech::HasClip(File))
		{
			if (Line.bCached || (!Line.Failure.IsEmpty() && FPaths::FileExists(Line.Failure)))
			{
				UE_LOG(LogTemp, Warning, TEXT("CrewSpeech unavailable for %s: %s. Keeping text."), *Line.Label, Line.bCached ? TEXT("the prepared clip is gone") : *S.Why(Line));
				S.Cancel(0);
			}
			return true;
		}
		S.Reading = Line.Job.IsEmpty() ? Line.Key : Line.Job;
		S.Read = Async(EAsyncExecution::ThreadPool, [File]()
		{
			TArray<uint8> Samples;
			FFileHelper::LoadFileToArray(Samples, *File);
			return Samples;
		});
		return true;
	}
	if (!S.Read.IsReady()) { return true; }
	const FString& Request = Line.Job.IsEmpty() ? Line.Key : Line.Job;
	if (!Line.bAside && S.Reading == Request &&
		(Playing || Now < S.Finished + (Line.bKept ? S.ReciteGap : Handoff(Line.Tone, Same, Line.bEmergency, Line.ReplyTo != 0)))) { return true; }
	// (The captain has just said something: what it was is not made out yet, and may be that this is enough.)
	if (Line.bKept && S.HeldTill > S.RecitedFrom && Now < S.HeldTill + 1.5) { return true; }
	TArray<uint8> PCM = S.Read.Get();
	S.Read.Reset();
	// An alert may have replaced the pending line while a cache read was in flight.
	if (S.Reading != Request) { return true; }
	// Publication may have renamed the live file during this read. Retry from cache.
	if (S.bReadLive && PCM.IsEmpty()) { return true; }
	if (BridgeSpeech::ValidSize(PCM.Num()))
	{
		// An aside can overlap a live report. Never reset that report's stretch state.
		FCrewTempo Local;
		auto& Tempo = S.bReadLive ? S.Tempo : Local;
		const int32 RawBytes = PCM.Num();
		Tempo.Begin(Prefs ? Prefs->GetSpeechPercent() : 100);
		Tempo.Process(PCM, !S.bReadLive);
		if (PCM.IsEmpty()) { S.Cancel(0); return true; }
		auto* Wave = NewObject<USoundWaveProcedural>(this);
		Wave->SetSampleRate(BridgeSpeech::Rate);
		Wave->NumChannels = 1;
		Wave->Duration = float(PCM.Num()) / (2 * BridgeSpeech::Rate);
		const float Buffered = Wave->Duration;
		if (S.bReadLive) { Wave->Duration = INDEFINITELY_LOOPING_DURATION; }
		Wave->SoundGroup = SOUNDGROUP_Voice;
		Wave->QueueAudio(PCM.GetData(), PCM.Num());
		if (Aside && (Line.bEmergency || S.AsideActor == Line.Actor)) { StopAside(.05f); }
		auto* Component = UGameplayStatics::CreateSound2D(GetGameInstance(), Wave, Line.bAside ? .33f : .85f);
		if (Component)
		{
			if (Line.bAside)
			{
				Aside = Component;
				S.AsideActor = Line.Actor;
				S.AsideEnd = Now + Wave->Duration + .06;
				Component->SetLowPassFilterEnabled(true);
				Component->SetLowPassFilterFrequency(4600.f);
			}
			else
			{
				Playing = Component;
				S.ForegroundActor = Line.Actor;
				S.ForegroundTurn = Line.Turn;
				S.End = Now + Buffered;
				if (S.bReadLive)
				{
					S.Stream = Line;
					S.StreamStart = Now;
					S.Sent = RawBytes;
					S.SpokenBytes = PCM.Num();
				}
				S.bPlayingAlert = Line.bEmergency;
			}
			Component->Play();
			if (!Line.bCached && !S.bLaunchFailed) { S.Fault.Reset(); }
			UE_LOG(LogTemp, Log, TEXT("CrewSpeech play %s %s %s %s delay=%.3f duration=%.3f lane=%s source=%s"),
				*Line.Label, *Line.Tone, Line.bCached ? TEXT("hit") : TEXT("miss"), *Line.Key,
				Now - Line.Start, Buffered, Line.bAside ? TEXT("aside") : TEXT("direct"),
				S.bReadLive ? TEXT("stream") : Line.bBank ? TEXT("bank") : *S.Model);
		}
	}
	S.Pending.RemoveAt(0);
	return true;
}
