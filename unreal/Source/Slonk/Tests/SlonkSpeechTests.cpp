#include "Misc/AutomationTest.h"
#include "../CrewRoster.h"
#include "../CrewSpeech.h"

#if WITH_DEV_AUTOMATION_TESTS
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
	TestEqual(TEXT("pressure and low resolve"), Tone(), FString(TEXT("anxious")));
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

// Opt-in integration test. Record only the game's own output from the non-realtime mixer.
#include "AudioDevice.h"
#include "AudioDeviceHandle.h"
#include "Engine/World.h"
#include "Misc/FileHelper.h"

void StartBridgeMixTest(UWorld* World)
{
	int32 Seconds = 0;
	if (!World || !FParse::Param(FCommandLine::Get(), TEXT("DeterministicAudio")) ||
		!FParse::Value(FCommandLine::Get(), TEXT("CrewMixTest="), Seconds) || Seconds < 1 || Seconds > 60) { return; }
	FAudioDeviceHandle Device = World->GetAudioDevice();
	if (!Device.IsValid()) { return; }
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
#endif
