#include "Misc/AutomationTest.h"
#include "../CrewRoster.h"
#include "../CrewSpeech.h"
#include "../CrewTempo.h"
#include "../CrewSpeechBudget.h"
#include "../SlonkSettings.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBridgeBudgetTest, "Slonk.Crew.SpeechBudget",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FBridgeBudgetTest::RunTest(const FString&)
{
	FCrewSpeechBudget Budget;
	Budget.Sample(1., 100);
	Budget.Sample(1.5, 105);
	TestFalse(TEXT("ignore a single hitch"), Budget.bBusy);
	Budget.Sample(2., 120);
	Budget.Sample(2.5, 130);
	TestFalse(TEXT("require successive slow windows"), Budget.bBusy);
	Budget.Sample(3., 140);
	TestTrue(TEXT("pause below 22 fps"), Budget.bBusy);
	Budget.Sample(3.5, 152);
	Budget.Sample(4., 164);
	TestTrue(TEXT("remain paused at 24 fps"), Budget.bBusy);
	Budget.Sample(4.5, 178);
	TestTrue(TEXT("wait for sustained recovery"), Budget.bBusy);
	Budget.Sample(5., 193);
	TestFalse(TEXT("resume after recovery"), Budget.bBusy);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBridgePrefsTest, "Slonk.Crew.BridgePreferences",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FBridgePrefsTest::RunTest(const FString&)
{
	using Mode = ECrewReports;
	for (Mode M : { Mode::Off, Mode::Emergencies, Mode::Direct, Mode::All })
	{
		TestEqual(TEXT("alarm"), USlonkSettingsSubsystem::AllowsSpeech(M, true, false), M != Mode::Off);
		TestEqual(TEXT("status"), USlonkSettingsSubsystem::AllowsSpeech(M, false, false), M >= Mode::Direct);
		TestEqual(TEXT("aside"), USlonkSettingsSubsystem::AllowsSpeech(M, false, true), M == Mode::All);
	}
	TArray<uint8> Original;
	for (int32 I = 0; I < 24000; ++I)
	{
		const int16 Sample = int16(12000. * FMath::Sin(2. * UE_DOUBLE_PI * I / 120.));
		Original.Append(reinterpret_cast<const uint8*>(&Sample), 2);
	}
	for (int32 Rate : { 85, 100, 110, 120, 130 })
	{
		FCrewTempo Tempo;
		Tempo.Begin(Rate);
		TArray<uint8> Full = Original;
		Tempo.Process(Full, true);
		TestEqual(TEXT("length"), Full.Num(), 2 * (2400000 / Rate));
		if (Rate == 100) { TestTrue(TEXT("original"), Original == Full); }
		const int16* Samples = reinterpret_cast<const int16*>(Full.GetData());
		int32 Rising = 0;
		for (int32 I = 1; I < Full.Num() / 2; ++I) { if (Samples[I-1] <= 0 && Samples[I] > 0) { ++Rising; } }
		TestTrue(TEXT("preserves pitch"), FMath::Abs(48000.f * Rising / Full.Num() - 200.f) < 3.f);
		Tempo.Begin(Rate);
		TArray<uint8> Stream, Part;
		for (int32 I = 0; I < Original.Num(); I += 1234)
		{
			Part.Reset();
			Part.Append(Original.GetData() + I, FMath::Min(1234, Original.Num() - I));
			Tempo.Process(Part, false);
			Stream.Append(Part);
		}
		Part.Reset();
		Tempo.Process(Part, true);
		Stream.Append(Part);
		TestTrue(TEXT("stream matches cache"), Full == Stream);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBridgeDeliveryTest, "Slonk.Crew.BridgeDelivery",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FBridgeDeliveryTest::RunTest(const FString&)
{
	FCrewMember M;
	M.FirstName = TEXT("Rhys");
	M.LastName = TEXT("Dahl");
	M.Species = TEXT("Human");
	M.Home = TEXT("Earth");
	const uint32 Seed = UCrewSpeech::VoiceSeed(M);
	M.Mood = .65f;
	M.Stress = .2f;
	auto Tone = [&M](){ return FString(UCrewSpeech::Delivery(M, TEXT("Captain, power is low."), false)); };
	TestEqual(TEXT("routine"), Tone(), FString(TEXT("calm")));
	TestEqual(TEXT("recovery"), FString(UCrewSpeech::Delivery(M,TEXT("Power restored."),false)), FString(TEXT("relieved")));
	M.Trust = -.5f;
	M.Stress = .4f;
	TestEqual(TEXT("distrust and pressure"), Tone(), FString(TEXT("frustrated")));
	M.Facets.Init(50.f, int32(ECrewFacet::Count));
	M.Stress = .62f;
	M.Facets[int32(ECrewFacet::Resolve)] = 10.f;
	TestEqual(TEXT("pressure and low resolve"), Tone(), FString(TEXT("worried")));
	M.Stress = .81f;
	TestEqual(TEXT("panic at low resolve"), Tone(), FString(TEXT("anxious")));
	M.Facets[int32(ECrewFacet::Resolve)] = 95.f;
	TestEqual(TEXT("controlled fear at high resolve"), Tone(), FString(TEXT("worried")));
	M.Stress = .62f;
	TestEqual(TEXT("emergency wins"), FString(UCrewSpeech::Delivery(M,UCrewSpeech::RedAlert(),true)), FString(TEXT("urgent")));
	M.Facets[int32(ECrewFacet::Resolve)] = 95.f;
	TestEqual(TEXT("high resolve"), Tone(), FString(TEXT("frustrated")));
	M.Rank = ECrewRank::Commander;
	M.Id = 1032;
	TestEqual(TEXT("same speaker through promotion, reassignment and stress"), UCrewSpeech::VoiceSeed(M), Seed);
	M.FirstName = TEXT("Mara");
	TestNotEqual(TEXT("a different officer"), UCrewSpeech::VoiceSeed(M), Seed);
	return true;
}

// Opt-in integration test. Record only the game's own mix. Device tests disable microphone input.
#include "AudioDevice.h"
#include "AudioDeviceHandle.h"
#include "Engine/World.h"
#include "Misc/FileHelper.h"
#if WITH_EDITOR
#include "CoreGlobals.h"
#include "AudioMixerDevice.h"
#include "AudioMixerPlatformNonRealtime.h"
#endif

void StartBridgeMixTest(UWorld* World)
{
	int32 Seconds = 0;
	const bool bDeviceTest = FParse::Param(FCommandLine::Get(), TEXT("CrewMixDeviceTest")) &&
		FParse::Param(FCommandLine::Get(), TEXT("NoMicrophone"));
	if (!World || (!bDeviceTest && !FParse::Param(FCommandLine::Get(), TEXT("DeterministicAudio"))) ||
		!FParse::Value(FCommandLine::Get(), TEXT("CrewMixTest="), Seconds) || Seconds < 1 || Seconds > 90) { return; }
	FAudioDeviceHandle Device = World->GetAudioDevice();
	if (!Device.IsValid()) { return; }
#if WITH_EDITOR
	// The non-realtime renderer otherwise uses a constant interval captured at startup.
	// A variable frame rate then drops words even though the voice worker kept up.
	// Opt in only for a headless, single-threaded test with automatic rendering disabled.
	if (FParse::Param(FCommandLine::Get(), TEXT("CrewMixClock")))
	{
		const auto* AutoRender = IConsoleManager::Get().FindConsoleVariable(TEXT("au.nrt.RenderEveryTick"));
		if (!Device->IsNonRealtime() || !AutoRender || AutoRender->GetInt() != 0 || IsAudioThreadRunning())
		{
			UE_LOG(LogTemp, Error, TEXT("CrewMixClock requires non-realtime audio, au.nrt.RenderEveryTick 0 and no audio thread."));
			return;
		}
		auto* Mixer = static_cast<Audio::FMixerDevice*>(Device.GetAudioDevice());
		auto* Platform = Mixer->GetAudioMixerPlatform();
		if (!Platform || Platform->GetPlatformApi() != TEXT("NonRealtime")) { return; }
		auto* Renderer = static_cast<Audio::FMixerPlatformNonRealtime*>(Platform);
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda(
			[Device, Renderer, Remaining = float(Seconds)](float Delta) mutable
			{
				if (!Device.IsValid()) { return false; }
				Renderer->RenderAudio(FMath::Min(Delta, Remaining));
				Remaining -= Delta;
				return Remaining > 0.f;
			}));
	}
#endif
	Device->StartRecording(nullptr, float(Seconds + 1));
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Device](float) mutable
	{
		if (Device.IsValid())
		{
			float Channels = 0.f, Rate = 0.f;
			const auto& Mix = Device->StopRecording(nullptr, Channels, Rate);
			const FString Path = FPaths::ProjectSavedDir() / TEXT("BridgeMix.f32");
			FFileHelper::SaveArrayToFile(TArrayView<const uint8>(reinterpret_cast<const uint8*>(Mix.GetData()),
				Mix.Num() * int32(sizeof(float))), *Path);
			UE_LOG(LogTemp, Log, TEXT("BridgeMix %.0f channels %.0f Hz, %d samples"), Channels, Rate, int32(Mix.Num()));
		}
		return false;
	}), float(Seconds));
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBridgePersonalityTest, "Slonk.Crew.BridgePersonality",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FBridgePersonalityTest::RunTest(const FString&)
{
	FCrewMember M;
	M.Facets.Init(50.f, int32(ECrewFacet::Count));
	M.Stress = .49f;
	const FString Report = TEXT("Grid stable. Conserve coolant and leave the safety limits engaged.");
	TestEqual(TEXT("pressure before panic"), FString(UCrewSpeech::Delivery(M, Report, false)), FString(TEXT("tense")));
	M.Stress = .9f;
	TestEqual(TEXT("stand down after danger"), FString(UCrewSpeech::Delivery(M, TEXT("Standing down."), false)), FString(TEXT("relieved")));
	TSet<FString> Versions;
	for (int32 Take = 0; Take < 4; ++Take)
	{
		Versions.Add(UCrewSpeech::Response(M, Report, Take));
		const FString Feed = UCrewSpeech::Response(M, TEXT("Shield power confirmed."), Take);
		TestTrue(TEXT("confirmation describes power, never readiness"), Feed.Contains(TEXT("power")) &&
			Feed.Contains(TEXT("shield")) && !Feed.Contains(TEXT("shields up")));
		TestNotEqual(TEXT("vary adjacent confirmations"), Feed,
			UCrewSpeech::Response(M, TEXT("Shield power confirmed."), (Take + 1) % 4));
		const FString Value = TEXT("Port shields at 17%. Deck 8.");
		TestEqual(TEXT("numbers preserved"), UCrewSpeech::Response(M, Value, Take), Value);
	}
	TestEqual(TEXT("four versions"), Versions.Num(), 4);
	TestEqual(TEXT("baseline"), UCrewSpeech::Style(M), FString(TEXT("steady")));
	M.Facets[int32(ECrewFacet::Courage)] = 80.f;
	TestEqual(TEXT("decisive"), UCrewSpeech::Style(M), FString(TEXT("brisk")));
	M.Facets[int32(ECrewFacet::Empathy)] = 90.f;
	TestEqual(TEXT("empathetic"), UCrewSpeech::Style(M), FString(TEXT("warm")));
	M.Facets[int32(ECrewFacet::Discipline)] = 95.f;
	TestEqual(TEXT("disciplined"), UCrewSpeech::Style(M), FString(TEXT("precise")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBridgeQueueTest, "Slonk.Crew.SpeechQueue",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FBridgeQueueTest::RunTest(const FString&)
{
	// Who gives way when three wait and another line comes. 0 is routine, 1 a warning, 2 an emergency.
	const struct { uint8 Waiting[3]; uint8 New; int32 Out; const TCHAR* What; } Cases[] = {
		{ { 0, 0, 0 }, 0, 0, TEXT("the oldest routine line") }, { { 1, 0, 0 }, 0, 1, TEXT("never a warning for a routine line") },
		{ { 1, 0, 1 }, 1, 1, TEXT("the routine line for a warning") }, { { 1, 1, 1 }, 0, INDEX_NONE, TEXT("a routine line has no claim") },
		{ { 1, 1, 1 }, 1, 0, TEXT("the oldest warning") }, { { 2, 2, 2 }, 1, INDEX_NONE, TEXT("nor a warning before emergencies") },
		{ { 2, 2, 2 }, 2, 0, TEXT("the newest emergency is the one that is true now") }, { { 2, 1, 2 }, 2, 1, TEXT("a warning for an emergency") } };
	for (const auto& C : Cases) { TestEqual(C.What, UCrewSpeech::GiveWay(C.Waiting, C.New), C.Out); }
	TestEqual(TEXT("nobody waits"), UCrewSpeech::GiveWay({}, 0), int32(INDEX_NONE));

	TestTrue(TEXT("the captain says nothing"), UCrewSpeech::MayBegin(false, -1.) && UCrewSpeech::MayBegin(true, -1.));
	TestFalse(TEXT("the captain speaks"), UCrewSpeech::MayBegin(false, 1.) || UCrewSpeech::MayBegin(true, 1.));
	TestFalse(TEXT("and goes on"), UCrewSpeech::MayBegin(false, 9.));
	TestTrue(TEXT("an attack does not wait for ever"), UCrewSpeech::MayBegin(true, 3.5));

	TestEqual(TEXT("the error is the last line"), UCrewSpeech::LastWords(TEXT("Traceback (most recent call last):\r\n  File \"worker.py\", line 17\r\nModuleNotFoundError: No module named 'numpy'\r\n\r\n")),
		FString(TEXT("ModuleNotFoundError: No module named 'numpy'")));
	TestTrue(TEXT("nothing said"), UCrewSpeech::LastWords(TEXT(" \n\n")).IsEmpty());
	TestEqual(TEXT("and not at length"), UCrewSpeech::LastWords(FString::ChrN(900, TEXT('x'))).Len(), 160);
	TestTrue(TEXT("no voices here"), GetDefault<UCrewSpeech>()->Status().Contains(TEXT("No crew voices are set up")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBridgeTimingTest, "Slonk.Crew.BridgeTiming",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FBridgeTimingTest::RunTest(const FString&)
{
	TestTrue(TEXT("overlap with another officer"), UCrewSpeech::AllowAside(false, false, false, .4));
	TestFalse(TEXT("no competing alert"), UCrewSpeech::AllowAside(true, false, false, .4));
	TestFalse(TEXT("no double voice"), UCrewSpeech::AllowAside(false, false, true, .4));
	TestFalse(TEXT("one background voice"), UCrewSpeech::AllowAside(false, true, false, .4));
	TestFalse(TEXT("no stale chatter"), UCrewSpeech::AllowAside(false, false, false, 2.1));
	TestEqual(TEXT("warning does not wait"), UCrewSpeech::Handoff(TEXT("urgent"), true, true), 0.f);
	TestTrue(TEXT("quick confirmation"), UCrewSpeech::Handoff(TEXT("calm"), false, false, true) <
		UCrewSpeech::Handoff(TEXT("calm"), false, false));
	TestEqual(TEXT("same officer needs a breath"), UCrewSpeech::Handoff(TEXT("calm"), true, false, true), .18f);
	TestTrue(TEXT("pressure shortens response"), UCrewSpeech::Handoff(TEXT("tense"), false, false) <
		UCrewSpeech::Handoff(TEXT("relieved"), false, false));
	return true;
}

// Scripted casualty exercise. The chief, pilot and science officer are the ship's actual
// officers. The incident is fictional and changes only the copies used for delivery.
void RunBridgeCue(UShipSystemsComponent* Systems, int32 Index)
{
	using D = ECrewDepartment;
	struct FCue
	{
		D Post;
		float Stress;
		float Mood;
		bool bAlarm;
		const TCHAR* Words;
		bool bAside = false;
		ECrewSpeechAct Act = ECrewSpeechAct::Auto;
	};
	static const FCue Cues[] = {
		{ D::Helm, .1f, .7f, false, TEXT("Khitomer dead ahead. Holding at one quarter impulse.") },
		{ D::Science, .2f, .6f, false, TEXT("Captain, the freighter has stopped transmitting.") },
		{ D::Helm, .5f, .6f, false, TEXT("She's turning across our bow. I can't see her running lights.") },
		{ D::Tactical, .6f, .5f, true, TEXT("Torpedoes! Port side!") },
		{ D::Engineering, .54f, .5f, false, TEXT("Port relay's gone. I'm switching to the reserve feed.") },
		{ D::Helm, .92f, .42f, false, TEXT("Captain, she's still coming. We're losing steering!") },
		{ D::Engineering, .44f, .12f, false, TEXT("I need that circuit open. It's feeding straight into the short!") },
		{ D::Tactical, .84f, .3f, true, TEXT("Port shields down! Brace for impact!") },
		{ D::Science, .51f, .6f, false, TEXT("A gap in the debris. Bearing 014.") },
		{ D::Helm, .91f, .5f, false, TEXT("Come on. Give me the helm.") },
		{ D::Engineering, .82f, .2f, true, TEXT("Reserve feed connected! Try it now!") },
		{ D::Helm, .38f, .7f, false, TEXT("Steering restored. We're clear, Captain.") },
		{ D::Engineering, .26f, .68f, false, TEXT("Port shields back online. The repair team made it out.") },
		{ D::Science, .15f, .65f, false, TEXT("Khitomer is hailing us, Captain.") },
		{ D::Science, .1f, .65f, false, TEXT("Channel open."), true },
		{ D::Helm, .42f, .6f, false, TEXT("Standing by."), true },
		{ D::Tactical, .15f, .58f, false, TEXT("Scanning aft."), true },
		{ D::Engineering, .2f, .65f, false, TEXT("The shields are holding"), false, ECrewSpeechAct::Report },
		{ D::Engineering, .2f, .65f, false, TEXT("The shields are holding"), false, ECrewSpeechAct::Question },
		{ D::Helm, .22f, .65f, false, TEXT("Can you get a fix on that signal?"), false, ECrewSpeechAct::Question },
		{ D::Science, .18f, .63f, false, TEXT("Yes. It's coming from the freighter."), false, ECrewSpeechAct::Acknowledgement },
		{ D::Engineering, .50f, .55f, false, TEXT("Helm, do you still have steering?"), false, ECrewSpeechAct::Question },
		{ D::Helm, .75f, .4f, false, TEXT("Barely. She's pulling hard to port."), false, ECrewSpeechAct::Acknowledgement },
		{ D::Tactical, .48f, .53f, false, TEXT("Can you hold that course?"), false, ECrewSpeechAct::Question },
		{ D::Helm, .34f, .6f, false, TEXT("I can hold it."), false, ECrewSpeechAct::Acknowledgement },
		{ D::Tactical, .54f, .6f, false, TEXT("Helm, hold your course. Wait for my mark."), false, ECrewSpeechAct::Order },
		{ D::Helm, .52f, .6f, false, TEXT("Holding course."), false, ECrewSpeechAct::Acknowledgement },
		{ D::Tactical, .8f, .4f, true, TEXT("Incoming torpedoes! Starboard quarter!"), false, ECrewSpeechAct::Warning },
		{ D::Engineering, .44f, .12f, false, TEXT("Cut the power! That relay is still live."), false, ECrewSpeechAct::Order },
		{ D::Helm, .92f, .4f, false, TEXT("I can't! I've lost the controls!"), false, ECrewSpeechAct::Acknowledgement },
		{ D::Engineering, .54f, .5f, false, TEXT("Switch to the manual bypass. Now."), false, ECrewSpeechAct::Order },
		{ D::Helm, .92f, .4f, false, TEXT("It's jammed. Give me a second!"), false, ECrewSpeechAct::Acknowledgement },
		{ D::Helm, .38f, .7f, false, TEXT("I've got the helm back. We're clear."), false, ECrewSpeechAct::Recovery },
		{ D::Engineering, .24f, .7f, false, TEXT("Good. Keep her steady."), false, ECrewSpeechAct::Acknowledgement },
		{ D::Helm, .52f, .6f, false, TEXT("I'm holding her steady."), false, ECrewSpeechAct::Acknowledgement },
		{ D::Helm, .92f, .4f, false, TEXT("I can't hold this course much longer!"), false, ECrewSpeechAct::Acknowledgement },
		{ D::Helm, .5f, .6f, false, TEXT("We're losing the signal."), false, ECrewSpeechAct::Report },
		{ D::Science, .5f, .6f, false, TEXT("We're losing the signal."), false, ECrewSpeechAct::Report },
		{ D::Helm, .92f, .4f, false, TEXT("We're losing the signal."), false, ECrewSpeechAct::Report },
		{ D::Science, .92f, .4f, false, TEXT("We're losing the signal."), false, ECrewSpeechAct::Report },
		{ D::Science, .3f, .7f, false, TEXT("The signal is steady again."), false, ECrewSpeechAct::Recovery },
		{ D::Helm, .3f, .7f, false, TEXT("The signal is steady again."), false, ECrewSpeechAct::Recovery },
		{ D::Helm, .76f, .5f, false, TEXT("We're losing the signal."), false, ECrewSpeechAct::Report },
		{ D::Science, .76f, .5f, false, TEXT("We're losing the signal."), false, ECrewSpeechAct::Report },
		{ D::Science, .35f, .65f, false, TEXT("Helm, can you bring us any closer?"), false, ECrewSpeechAct::Question },
		{ D::Helm, .32f, .62f, false, TEXT("I can get you another hundred meters."), false, ECrewSpeechAct::Acknowledgement },
		{ D::Science, .28f, .6f, false, TEXT("Bearing 014, mark 006."), false, ECrewSpeechAct::Readout },
		{ D::Engineering, .45f, .6f, false, TEXT("We've lost the port EPS relay."), false, ECrewSpeechAct::Report },
		{ D::Tactical, .34f, .65f, false, TEXT("Can we still go to warp?"), false, ECrewSpeechAct::Question },
		{ D::Engineering, .32f, .6f, false, TEXT("Yes. I can give you warp 3.5."), false, ECrewSpeechAct::Acknowledgement }
	};
	if (Index < 0 || Index >= int32(UE_ARRAY_COUNT(Cues))) { return; }
	const auto& Cue = Cues[Index];
	const auto* Roster = Systems->GetRoster();
	const auto* Head = Roster ? Roster->Head(Cue.Post) : nullptr;
	if (!Head) { return; }
	auto* Speech = UGameInstance::GetSubsystem<UCrewSpeech>(Systems->GetTypedOuter<UGameInstance>());
	if (!Speech && Systems->GetWorld()) { Speech = UGameInstance::GetSubsystem<UCrewSpeech>(Systems->GetWorld()->GetGameInstance()); }
	if (!Speech) { return; }
	FCrewMember Officer = *Head;
	Officer.Stress = Cue.Stress;
	Officer.Mood = Cue.Mood;
	Officer.Trust = .25f;
	UE_LOG(LogTemp, Log, TEXT("BridgeCue %d %s %s"), Index, *Officer.FullName(), *UCrewSpeech::Style(Officer));
	Systems->ReportAs(Officer.Styled(), Cue.Words, FLinearColor::White);
	const uint64 Turn = Speech->Speak(Officer, Cue.Words, Cue.bAlarm, false, nullptr, Cue.bAside, Cue.Act);
	if (Turn && Cue.Act != ECrewSpeechAct::Acknowledgement && Index + 1 < int32(UE_ARRAY_COUNT(Cues)) &&
		Cues[Index + 1].Act == ECrewSpeechAct::Acknowledgement)
	{
		const auto& Answer = Cues[Index + 1];
		if (const auto* Respondent = Roster->Head(Answer.Post))
		{
			FCrewMember Reply = *Respondent;
			Reply.Stress = Answer.Stress;
			Reply.Mood = Answer.Mood;
			Reply.Trust = .25f;
			if (Speech->Speak(Reply, Answer.Words, false, false, nullptr, false, Answer.Act, Turn))
			{
				Systems->ReportAs(Reply.Styled(), Answer.Words, FLinearColor::White);
			}
		}
	}
}
#endif
