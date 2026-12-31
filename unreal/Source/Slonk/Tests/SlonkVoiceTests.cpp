// Slonk - tests of orders by voice: the sound as the net wants it, everything that may be said, and the way through it that fits
// best. (No test opens a microphone.)

#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "HAL/PlatformMisc.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "SlonkHelmStage.h"
#include "../Orders.h"
#include "../VoiceEar.h"
#include "../VoiceNet.h"

#ifndef SLONK_TEST_FLAGS
#define SLONK_TEST_FLAGS (EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
#endif

using namespace SlonkOrders;
using namespace SlonkTest;

namespace SlonkVoiceHelpers
{
	static bool Pieces(SlonkEar::FPieces& Out) { FString S; return FFileHelper::LoadFileToString(S, *(FPaths::ProjectContentDir() / TEXT("Slonk/Voice/orders.txt"))) && Out.Read(S); }
	/** What the net would make of words that are said very clearly: a step for each piece, and a silence after it. (A "," in them is a
	 *  short pause and a "." a long one.) */
	static TArray<float> Clear(const SlonkEar::FPieces& P, const FString& Said)
	{
		TArray<float> Out; const int32 V = P.Its.Num(); auto Step = [&](int32 k) { const int32 At = Out.AddUninitialized(V); for (int32 i = 0; i < V; ++i) { Out[At + i] = i == k ? -0.05f : -9.f; } };
		TArray<FString> All; Said.ToLower().ParseIntoArrayWS(All); for (int32 i = 0; i < 3; ++i) { Step(P.Blank()); }
		for (FString W : All)
		{
			const int32 Pause = W.RemoveFromEnd(TEXT(".")) || W.RemoveFromEnd(TEXT("!")) ? 25 : W.RemoveFromEnd(TEXT(",")) ? 8 : 1;
			const TArray<TArray<int32>> Ways = P.Spell(W); if (Ways.Num() > 0) { for (int32 k : Ways[0]) { Step(k); Step(P.Blank()); } } for (int32 i = 0; i < Pause; ++i) { Step(P.Blank()); }
		}
		return Out;
	}
	static FString Ids(const TArray<FOrder>& All) { FString S; for (const FOrder& O : All) { S += FString::Printf(TEXT("%s%s"), S.IsEmpty() ? TEXT("") : TEXT(" "), *O.Id.ToString()); if (O.A != 0.0 || O.B != 0.0) { S += FString::Printf(TEXT(":%.4g"), O.A); if (O.B != 0.0) { S += FString::Printf(TEXT("/%.4g"), O.B); } } if (O.Of.IsValid()) { S += TEXT("@") + O.Of->GetName(); } } return S; }
	/** 16 bits, one channel, 16000 a second. */
	static bool Wave(const FString& File, TArray<float>& Out)
	{
		TArray<uint8> B; if (!FFileHelper::LoadFileToArray(B, *File) || B.Num() < 44) { return false; }
		int32 At = 12; while (At + 8 <= B.Num()) { int32 Long; FMemory::Memcpy(&Long, &B[At + 4], 4); if (FMemory::Memcmp(&B[At], "data", 4) == 0) { const int32 n = FMath::Min(Long, B.Num() - At - 8) / 2; Out.SetNum(n); for (int32 i = 0; i < n; ++i) { int16 S; FMemory::Memcpy(&S, &B[At + 8 + i * 2], 2); Out[i] = S / 32768.f; } return true; } if (Long < 0) { return false; } At += 8 + Long + (Long & 1); }
		return false;
	}
}
using namespace SlonkVoiceHelpers;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkVoiceSoundTest, "Slonk.Voice.Sound", SLONK_TEST_FLAGS)
bool FSlonkVoiceSoundTest::RunTest(const FString&)
{
	// A pitch that rises and swells, and what the net's own makers would have given it for that.
	TArray<float> X; X.SetNum(8000); for (int32 i = 0; i < X.Num(); ++i) { const double T = i / 16000.0; X[i] = (float)(0.3 * FMath::Sin(2.0 * UE_DOUBLE_PI * (200.0 * T + 1500.0 * T * T)) * (0.2 + 0.8 * (i % 2000) / 2000.0)); }
	TArray<float> B; const int32 n = SlonkEar::Bands(X, B); TestEqual(TEXT("A hundred frames a second, and one"), n, 51); if (n != 51) { return false; }
	const struct { int32 Band, Frame; float Is; } Known[] = { { 0, 3, -0.012f }, { 5, 10, -0.278f }, { 12, 25, 0.86f }, { 30, 40, -0.277f }, { 47, 50, 2.97f }, { 60, 20, -0.457f }, { 79, 45, -0.45f } };
	for (const auto& K : Known) { TestNearlyEqual(*FString::Printf(TEXT("Band %d, frame %d"), K.Band, K.Frame), B[K.Band * n + K.Frame], K.Is, 0.01f); }
	// Nothing at all is no trouble.
	TestEqual(TEXT("No sound"), SlonkEar::Bands(TConstArrayView<float>(), B), 1); for (float V : B) { if (!FMath::IsFinite(V)) { AddError(TEXT("Not a number")); break; } }
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkVoiceSearchTest, "Slonk.Voice.Search", SLONK_TEST_FLAGS)
bool FSlonkVoiceSearchTest::RunTest(const FString&)
{
	SlonkEar::FPieces P; TestTrue(TEXT("The list of pieces"), Pieces(P)); if (P.Its.Num() == 0) { return false; } TestEqual(TEXT("How many"), P.Its.Num(), 1025);
	auto Spelt = [&](const TCHAR* W) { TArray<FString> S; for (const TArray<int32>& By : P.Spell(W)) { FString One; for (int32 k : By) { One += (One.IsEmpty() ? TEXT("") : TEXT("+")) + P.Its[k]; } S.Add(One.Replace(TEXT("\x2581"), TEXT("_"))); } return FString::Join(S, TEXT(" ")); };
	TestEqual(TEXT("Put together"), Spelt(TEXT("Phasers")), FString(TEXT("_ph+as+ers _ph+as+er+s _ph+a+s+ers"))); TestEqual(TEXT("in one piece"), Spelt(TEXT("the")), FString(TEXT("_the"))); TestEqual(TEXT("and not at all"), P.Spell(TEXT("caf\x00e9")).Num(), 0);
	TestFalse(TEXT("A list with a hole in it"), SlonkEar::FPieces().Read(TEXT("<unk> 0\ns 1\na 3\n<blk> 4")));

	using namespace SlonkEar; FSayings S(P); const int32 A = S.State(), B = S.State(); S.Opens(A);
	S.Pass(FSayings::First, A); S.Say(A, B, TEXT("raise")); S.Say(A, B, TEXT("lower the")); S.Say(B, FSayings::Last, TEXT("shields")); S.Say(B, FSayings::Last, TEXT("bigger shields"), TEXT("more")); S.Say(A, FSayings::Last, TEXT("all stop")); S.Say(A, FSayings::Last, TEXT("caf\x00e9")); S.Pass(FSayings::Last, A, 2.f); S.Finish();
	TestEqual(TEXT("What cannot be said"), S.Lost.Num(), 1);
	auto Hear = [&](const TCHAR* Said) { return Listen(S, Clear(P, Said), P.Its.Num()); };
	TestEqual(TEXT("One of them"), Hear(TEXT("raise shields")).Text(), FString(TEXT("raise shields"))); TestEqual(TEXT("another"), Hear(TEXT("lower the shields")).Text(), FString(TEXT("lower the shields")));
	TestEqual(TEXT("Written otherwise than it is said"), Hear(TEXT("raise bigger shields")).Text(), FString(TEXT("raise more")));
	// (The same piece twice running, with a silence between: "all stop, all".)
	TestEqual(TEXT("One behind the other"), Hear(TEXT("all stop all stop raise shields")).Text(), FString(TEXT("all stop, all stop, raise shields"))); TestEqual(TEXT("with a pause"), Hear(TEXT("all stop. raise shields")).Text(), FString(TEXT("all stop. raise shields")));
	TestTrue(TEXT("Sure of that"), Hear(TEXT("raise shields")).Off() < 1.f); TestTrue(TEXT("and not of what nobody may say"), Hear(TEXT("the kids are home from school")).Off() > 20.f || Hear(TEXT("the kids are home from school")).Words.Num() == 0);
	TestTrue(TEXT("Nothing said"), Hear(TEXT("")).Off() > 15.f); TestEqual(TEXT("No sound at all"), Listen(S, TConstArrayView<float>(), P.Its.Num()).Words.Num(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkVoiceSayingsTest, "Slonk.Voice.Sayings", SLONK_TEST_FLAGS)
bool FSlonkVoiceSayingsTest::RunTest(const FString&)
{
	SlonkEar::FPieces P; if (!Pieces(P)) { AddError(TEXT("No list of pieces")); return false; }
	FHelmStage M(TEXT("SlonkVoiceSayings")); AStarshipPawn& Us = *M.Us; M.Add(EStarshipClass::Miranda, TEXT("Long Haul"), FVector(30.0, 0.0, 0.0)); M.Add(EStarshipClass::Excelsior, TEXT("USS Hood"), FVector(0.0, 20.0, 0.0)); M.Add(EStarshipClass::Miranda, TEXT("Pagh'tor 12"), FVector(0.0, -60.0, 0.0));
	const FAround Around = FAround::Of(Us); AddInfo(FString::Join(Around.Things, TEXT(" | "))); double T = FPlatformTime::Seconds(); SlonkEar::FSayings S(P); Speakable(Around, S); const double Made = FPlatformTime::Seconds() - T;
	AddInfo(FString::Printf(TEXT("%d states and %d arcs, made in %.0f ms; not to be said: %s"), S.States(), S.Arcs(), Made * 1000.0, *FString::Join(S.Lost, TEXT(" "))));
	// Said (as it sounds), and written: it is heard so that it is read as if it had been written.
	const struct { const TCHAR* Said; const TCHAR* Written; } All[] = {
		{ TEXT("red alert"), TEXT("Red alert") }, { TEXT("go to yellow alert please"), TEXT("Go to yellow alert, please") }, { TEXT("raise the shields"), TEXT("Raise the shields") }, { TEXT("reinforce the forward shield"), TEXT("Reinforce the forward shield") }, { TEXT("divert power to engines"), TEXT("Divert power to engines") },
		{ TEXT("twenty degrees to port"), TEXT("20 degrees to port") }, { TEXT("come to starboard thirty degrees"), TEXT("Come to starboard 30 degrees") }, { TEXT("hard to port"), TEXT("Hard to port") }, { TEXT("a little to starboard"), TEXT("A little to starboard") }, { TEXT("come to two one three mark one five"), TEXT("Come to 213 mark 15") }, { TEXT("heading zero four five"), TEXT("Heading 045") }, { TEXT("come to two seventy"), TEXT("Come to 270") },
		{ TEXT("steady as she goes"), TEXT("Steady as she goes") }, { TEXT("ahead one quarter impulse"), TEXT("Ahead one quarter impulse") }, { TEXT("all stop"), TEXT("All stop") }, { TEXT("ahead warp factor two point five"), TEXT("Ahead warp factor 2.5") }, { TEXT("hail the long haul"), TEXT("Hail the Long Haul") }, { TEXT("open a channel to the hood"), TEXT("Open a channel to the Hood") }, { TEXT("open a channel to the u s s hood"), TEXT("Open a channel to the USS Hood") },
		{ TEXT("scan pagh'tor twelve"), TEXT("Scan Pagh'tor 12") }, { TEXT("target the hood and fire phasers"), TEXT("Target the Hood and fire phasers") }, { TEXT("target the hood fire phasers"), TEXT("Target the Hood, fire phasers") }, { TEXT("hold your fire"), TEXT("Hold your fire") }, { TEXT("don't fire"), TEXT("Don't fire") }, { TEXT("set a course for the hood warp six engage"), TEXT("Set a course for the Hood, warp 6. Engage.") },
		{ TEXT("tell the long haul to stand down"), TEXT("Tell the Long Haul to stand down") }, { TEXT("tell everyone to hold fire"), TEXT("Tell everyone to hold fire") }, { TEXT("show me tactical"), TEXT("Show me tactical") }, { TEXT("mister sulu ahead one quarter impulse"), TEXT("Mr. Sulu, ahead one quarter impulse") }, { TEXT("could you raise the shields"), TEXT("Could you raise the shields?") }, { TEXT("stop. fire!"), TEXT("Stop! Fire!") },
		{ TEXT("warn everyone fire"), TEXT("Warn everyone, fire!") }, { TEXT("red alert raise shields target the hood"), TEXT("Red alert, raise shields, target the Hood") }, { TEXT("raise the shields lieutenant"), TEXT("Raise the shields, Lieutenant") } };
	double Longest = 0.0; for (const auto& L : All)
	{
		const TArray<float> Likely = Clear(P, L.Said); T = FPlatformTime::Seconds(); const SlonkEar::FHeard H = SlonkEar::Listen(S, Likely, P.Its.Num()); const double Took = FPlatformTime::Seconds() - T; Longest = FMath::Max(Longest, Took / FMath::Max(1, H.Steps));
		TArray<FOrder> Heard, Written; ReadAll(Us, H.Text(), Heard); ReadAll(Us, L.Written, Written); TestEqual(*FString::Printf(TEXT("\"%s\", heard as \"%s\" (off by %.1f)"), L.Said, *H.Text(), H.Off()), Ids(Heard), Ids(Written));
	}
	AddInfo(FString::Printf(TEXT("At the most %.2f ms for 40 ms of sound"), Longest * 1000.0));
	for (const TCHAR* Talk : { TEXT(""), TEXT("good morning captain"), TEXT("what was that") }) { const SlonkEar::FHeard H = SlonkEar::Listen(S, Clear(P, Talk), P.Its.Num()); TestTrue(*FString::Printf(TEXT("\"%s\" is known, and nothing"), Talk), H.Text().IsEmpty() && H.Off() < 3.f); }
	for (const TCHAR* Talk : { TEXT("what do you make of it"), TEXT("the dog needs to go out"), TEXT("i think her shields are down"), TEXT("where are my keys"), TEXT("that was a good shot") }) { const SlonkEar::FHeard H = SlonkEar::Listen(S, Clear(P, Talk), P.Its.Num()); TestTrue(*FString::Printf(TEXT("\"%s\" is nothing that may be said (\"%s\", off by %.1f)"), Talk, *H.Text(), H.Off()), H.Off() > 20.f); }
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkVoiceNetTest, "Slonk.Voice.Net", SLONK_TEST_FLAGS)
bool FSlonkVoiceNetTest::RunTest(const FString&)
{
	double T = FPlatformTime::Seconds(); const TSharedPtr<SlonkEar::FNet> Net = SlonkEar::FNet::Load(); TestTrue(TEXT("The net is there"), Net.IsValid()); if (!Net) { return false; }
	const double Here = FPlatformTime::Seconds() - T; TestTrue(TEXT("and runs"), Net->Wait()); if (!Net->IsReady()) { return false; } AddInfo(FString::Printf(TEXT("%.0f ms on this thread, ready after %.0f"), Here * 1000.0, (FPlatformTime::Seconds() - T) * 1000.0));
	// The rising pitch once more: no words, and it says so.
	TArray<float> X; X.SetNum(8000); for (int32 i = 0; i < X.Num(); ++i) { const double S = i / 16000.0; X[i] = (float)(0.3 * FMath::Sin(2.0 * UE_DOUBLE_PI * (200.0 * S + 1500.0 * S * S)) * (0.2 + 0.8 * (i % 2000) / 2000.0)); }
	TArray<float> L; const int32 V = Net->Pieces().Its.Num(); TestTrue(TEXT("It has listened"), Net->Likely(X, L)); TestEqual(TEXT("Thirteen steps"), L.Num(), 13 * V); if (L.Num() != 13 * V) { return false; }
	int32 Silent = 0; for (int32 s = 0; s < 13; ++s) { double Sum = 0.0; int32 Top = 0; for (int32 k = 0; k < V; ++k) { Sum += FMath::Exp(L[s * V + k]); if (L[s * V + k] > L[s * V + Top]) { Top = k; } } TestNearlyEqual(TEXT("It is one or another of them"), Sum, 1.0, 0.01); Silent += Top == Net->Pieces().Blank(); }
	TestTrue(TEXT("Hardly a word in it"), Silent >= 11);
	// Of another length, and again of the first.
	X.SetNum(24000); TestTrue(TEXT("Longer"), Net->Likely(X, L) && L.Num() == 38 * V); X.SetNum(8000); TestTrue(TEXT("and as it was"), Net->Likely(X, L) && L.Num() == 13 * V);

	// The recordings of a trial, when there are any: -SlonkVoiceTrial=<folder>, with a "trial.txt" in it (a file and what is said in it to a
	// line, with a bar between; nothing behind the bar is talk that is no order).
	FString Where; if (!FParse::Value(FCommandLine::Get(), TEXT("SlonkVoiceTrial="), Where)) { Where = FPlatformMisc::GetEnvironmentVariable(TEXT("SLONK_VOICE_TRIAL")); } TArray<FString> Lines; if (Where.IsEmpty() || !FFileHelper::LoadFileToStringArray(Lines, *(Where / TEXT("trial.txt")))) { return true; }
	FHelmStage M(TEXT("SlonkVoiceTrial")); AStarshipPawn& Us = *M.Us; M.Add(EStarshipClass::Miranda, TEXT("Long Haul"), FVector(30.0, 0.0, 0.0)); M.Add(EStarshipClass::Excelsior, TEXT("USS Hood"), FVector(0.0, 20.0, 0.0)); M.Add(EStarshipClass::D7, TEXT("Klingon"), FVector(0.0, -60.0, 0.0));
	T = FPlatformTime::Seconds(); SlonkEar::FSayings S(Net->Pieces()); Speakable(FAround::Of(Us), S); FString Report = FString::Printf(TEXT("%d states, %d arcs, made in %.0f ms\n"), S.States(), S.Arcs(), (FPlatformTime::Seconds() - T) * 1000.0);
	double NetMs = 0.0, Search = 0.0, Most = 0.0; int32 n = 0;
	for (const FString& Line : Lines)
	{
		FString File, Said; if (!Line.Split(TEXT("|"), &File, &Said)) { continue; } if (!Wave(Where / File, X)) { AddError(TEXT("Cannot read ") + File); continue; }
		T = FPlatformTime::Seconds(); Net->Likely(X, L); const double T1 = FPlatformTime::Seconds(); const SlonkEar::FHeard H = SlonkEar::Listen(S, L, V); const double T2 = FPlatformTime::Seconds(); NetMs += (T1 - T) * 1000.0; Search += (T2 - T1) * 1000.0; Most = FMath::Max(Most, (T2 - T1) * 1000.0); ++n;
		TArray<FOrder> Heard, Written; ReadAll(Us, H.Text(), Heard); ReadAll(Us, Said, Written);
		Report += FString::Printf(TEXT("%s|%s|%s|%.1f|%s|%s\n"), *File, *Said, *H.Text(), H.Off(), *Ids(Heard), *Ids(Written));
	}
	Report += FString::Printf(TEXT("%d of them: the net %.0f ms each, the search %.0f and at the most %.0f\n"), n, NetMs / FMath::Max(1, n), Search / FMath::Max(1, n), Most);
	FFileHelper::SaveStringToFile(Report, *(Where / TEXT("heard.txt")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM); return true;
}

#endif
