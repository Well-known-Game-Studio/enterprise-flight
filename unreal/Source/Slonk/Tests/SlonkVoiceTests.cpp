// Slonk - tests of orders by voice: the sound as the net wants it, everything that may be said, and the way through it that fits
// best. (No test opens a microphone.)

#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "HAL/PlatformMisc.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Components/Border.h"
#include "Components/Overlay.h"
#include "Components/TextBlock.h"
#include "Layout/WidgetPath.h"
#include "SlonkHelmStage.h"
#include "Widgets/CommonActivatableWidgetContainer.h"
#include "Widgets/SVirtualWindow.h"
#include "../CaptainsVoice.h"
#include "../ContactWatch.h"
#include "../FlightDisplay.h"
#include "../LcarsWidgets.h"
#include "../Orders.h"
#include "../PlanetBody.h"
#include "../PointerLayer.h"
#include "../Readings.h"
#include "../ReadingsComponent.h"
#include "../ShipSystemsComponent.h"
#include "../SlonkUIRoot.h"
#include "../StarshipWeaponsComponent.h"
#include "../VoiceEar.h"
#include "../VoiceNet.h"
#include "../VoiceStrip.h"
#include "../VoiceTurn.h"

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
	{
		FSayings Twice(P); Twice.Say(FSayings::First, FSayings::Last, TEXT("the the")); Twice.Finish(); const int32 The = P.Spell(TEXT("the"))[0][0], V = P.Its.Num();
		for (const bool bBetween : { true, false }) { TArray<float> L; auto Step = [&](int32 k) { const int32 At = L.AddUninitialized(V); for (int32 i = 0; i < V; ++i) { L[At + i] = i == k ? -0.05f : -9.f; } }; Step(P.Blank()); Step(The); Step(bBetween ? P.Blank() : The); Step(The); Step(P.Blank()); const FHeard H = Listen(Twice, L, V); TestEqual(*FString::Printf(TEXT("A word that is held is not the word twice (%.1f)"), H.Off()), H.Off() < 2.f, bBetween); }
	}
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
		TArray<FOrder> Heard, Written; ReadAll(Us, H.Text(), Heard); ReadAll(Us, L.Written, Written); TestEqual(*FString::Printf(TEXT("\"%s\", heard as \"%s\" (off by %.1f)"), L.Said, *H.Text(), H.Off()), Ids(Heard), Ids(Written)); TestEqual(*FString::Printf(TEXT("\"%s\" is an order, or a word to somebody of danger, and none"), L.Said), Written.Num() > 0, !FString(L.Said).StartsWith(TEXT("warn")));
	}
	// Grammar and numeric argument both matter. An incorrect number can still
	// resolve to the same order ID and hit the wrong piece of equipment.
	const struct { const TCHAR* Words; const TCHAR* Id; } Exact[] = {
		{ TEXT("target sector three"), TEXT("target.sector") }, { TEXT("aim at sector six"), TEXT("target.sector") },
		{ TEXT("target center mass"), TEXT("target.sector") }, { TEXT("transfer power from phasers to shields"), TEXT("power.route") },
		{ TEXT("reroute power from shields to phasers"), TEXT("power.route") }, { TEXT("emergency power to life support"), TEXT("power.reserve") },
		{ TEXT("secure emergency power"), TEXT("power.secure") }, { TEXT("power report"), TEXT("power.report") },
		{ TEXT("send repair team one to sensors"), TEXT("repair.first") }, { TEXT("send repair team two to warp drive"), TEXT("repair.second") },
		{ TEXT("overdrive communications"), TEXT("power.push") }, { TEXT("overdrive warp drive"), TEXT("power.push") },
		{ TEXT("overdrive shields"), TEXT("power.push") }, { TEXT("push weapons past safe limits"), TEXT("power.push") },
		{ TEXT("end overdrive"), TEXT("power.safe") }, { TEXT("reactor report"), TEXT("power.grid") },
		{ TEXT("conduit report"), TEXT("power.faults") }, { TEXT("engineering casualty report"), TEXT("power.faults") },
		{ TEXT("bypass damaged lines"), TEXT("power.bypass") }, { TEXT("switch shields to starboard"), TEXT("power.starboard") },
		{ TEXT("switch warp drive to port"), TEXT("power.port") }, { TEXT("reroute power around damaged conduits"), TEXT("power.bypass") },
		{ TEXT("use starboard feed for sensors"), TEXT("power.starboard") }, { TEXT("repair shield conduits"), TEXT("repair.first") },
		{ TEXT("send repair team two to warp drive conduits"), TEXT("repair.second") }, { TEXT("repair report"), TEXT("repair.report") },
		{ TEXT("automatic repairs"), TEXT("repair.auto") },
		{ TEXT("emergency bypass to shields"), TEXT("power.jumper") }, { TEXT("emergency bypass to life support"), TEXT("power.jumper") },
		{ TEXT("disconnect bypass"), TEXT("power.unhook") }, { TEXT("engineering advice"), TEXT("power.advice") },
		{ TEXT("what do you recommend"), TEXT("power.advice") }, { TEXT("flush the coolant"), TEXT("power.flush") },
		{ TEXT("flush coolant"), TEXT("power.flush") }, { TEXT("coolant report"), TEXT("power.coolant") },
		{ TEXT("cooling system status"), TEXT("power.coolant") },
		{ TEXT("engineering debrief"), TEXT("crew.debrief") }, { TEXT("open engineering debrief"), TEXT("crew.debrief") },
		{ TEXT("show engineering concerns"), TEXT("crew.debrief") }, { TEXT("hear them out"), TEXT("crew.listen") },
		{ TEXT("listen to their concerns"), TEXT("crew.listen") }, { TEXT("show command history"), TEXT("crew.history") },
		{ TEXT("show officer trust"), TEXT("crew.history") }, { TEXT("show crew reactions"), TEXT("crew.reactions") },
		{ TEXT("crew reaction report"), TEXT("crew.opinion") }, { TEXT("how did the crew react"), TEXT("crew.opinion") },
	};
	for (const auto& Phrase : Exact)
	{
		const SlonkEar::FHeard H = SlonkEar::Listen(S, Clear(P, Phrase.Words), P.Its.Num());
		FOrder Spoken, Expected;
		TestTrue(Phrase.Words, Read(Us, Phrase.Words, Expected) && Expected.Is(Phrase.Id) &&
			Read(Us, H.Text(), Spoken) && Spoken==Expected);
	}
	// A part of a ship, hers or somebody's by name; and as the net writes words that it does not know.
	{
		AActor* Haul = Whom(Us, TEXT("the Long Haul")); Us.Weapons->SetLockedTarget(Haul); TestNotNull(TEXT("Locked on"), Haul);
		const struct { const TCHAR* Said; const TCHAR* Written; int32 Orders = 1; } Parts[] = {
			{ TEXT("target her port nacelle"), TEXT("Target her port nacelle") }, { TEXT("target their engines"), TEXT("Target their engines") }, { TEXT("target the hood's starboard engine"), TEXT("Target the Hood's starboard engine") }, { TEXT("target the u s s hood's weapons"), TEXT("Target the USS Hood's weapons") },
			{ TEXT("target the port nacelle of the hood"), TEXT("Target the port nacelle of the Hood") }, { TEXT("lock phasers on her weapons"), TEXT("Lock phasers on her weapons") }, { TEXT("fire on her port nacelle"), TEXT("Fire on her port nacelle") }, { TEXT("take out her shield generators"), TEXT("Take out her shield generators") },
			{ TEXT("fire a torpedo at her port engine"), TEXT("Fire a torpedo at her port engine") }, { TEXT("target her port nacelle and fire"), TEXT("Target her port nacelle and fire"), 2 }, { TEXT("fire phasers and torpedoes at her engines"), TEXT("Fire phasers and torpedoes at her engines"), 2 },
			{ TEXT("target her port in a cell"), TEXT("Target her port nacelle") }, { TEXT("fire on her port +ness cell"), TEXT("Fire on her port nacelle") }, { TEXT("target the starboard in a cell of the hood"), TEXT("Target the starboard nacelle of the Hood") } };
		for (const auto& L : Parts)
		{
			const SlonkEar::FHeard H = SlonkEar::Listen(S, Clear(P, L.Said), P.Its.Num()); TArray<FOrder> Heard, Written; ReadAll(Us, H.Text(), Heard); ReadAll(Us, L.Written, Written);
			TestTrue(*FString::Printf(TEXT("\"%s\", heard as \"%s\" (off by %.1f): %s, not %s"), L.Said, *H.Text(), H.Off(), *Ids(Heard), *Ids(Written)), Written.Num() == L.Orders && Written[0].A > 0.0 && Heard == Written && H.Off() < 5.f);
		}
		Us.Weapons->SetLockedTarget(nullptr);
	}
	for (const TCHAR* Same : { TEXT("target her"), TEXT("scan that ship"), TEXT("could you raise the shields"), TEXT("i want you to hail the enemy") }) { const SlonkEar::FHeard H = SlonkEar::Listen(S, Clear(P, Same), P.Its.Num()); TestEqual(*FString::Printf(TEXT("Heard as it was said (off by %.1f)"), H.Off()), H.Text(), FString(Same)); TestTrue(TEXT("and surely enough"), H.Off() < 7.f); }
	AddInfo(FString::Printf(TEXT("At the most %.2f ms for 40 ms of sound"), Longest * 1000.0));
	for (const TCHAR* Talk : { TEXT(""), TEXT("good morning captain"), TEXT("what was that") }) { const SlonkEar::FHeard H = SlonkEar::Listen(S, Clear(P, Talk), P.Its.Num()); TestTrue(*FString::Printf(TEXT("\"%s\" is known, and nothing"), Talk), H.Text().IsEmpty() && H.Off() < 3.f); }
	for (const TCHAR* Talk : { TEXT("what do you make of it"), TEXT("the dog needs to go out"), TEXT("i think her shields are down"), TEXT("where are my keys"), TEXT("that was a good shot") }) { const SlonkEar::FHeard H = SlonkEar::Listen(S, Clear(P, Talk), P.Its.Num()); TestTrue(*FString::Printf(TEXT("\"%s\" is nothing that may be said (\"%s\", off by %.1f)"), Talk, *H.Text(), H.Off()), H.Off() > 20.f); }
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkVoicePrivateDebriefTest, "Slonk.Voice.PrivateDebrief", SLONK_TEST_FLAGS)
bool FSlonkVoicePrivateDebriefTest::RunTest(const FString&)
{
	FHelmStage Stage(TEXT("SlonkPrivateDebrief"));
	AStarshipPawn& Us = *Stage.Us;
	const int32 Before = Us.Systems->GetLogRevision();
	FOrder Listen;
	if (!TestTrue(TEXT("recognized"), Read(Us, TEXT("hear them out"), Listen) && Listen.Is(TEXT("crew.listen")))) { return false; }
	TestFalse(TEXT("no open file"), Give(Us, Listen, true));
	TestEqual(TEXT("private feedback stays off the bridge log"), Us.Systems->GetLogRevision(), Before);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkVoiceNetTest, "Slonk.Voice.Net", SLONK_TEST_FLAGS)
bool FSlonkVoiceNetTest::RunTest(const FString&)
{
	double T = FPlatformTime::Seconds(); const TSharedPtr<SlonkEar::FNet> Net = SlonkEar::FNet::Load(); TestTrue(TEXT("The net is there"), Net.IsValid()); if (!Net) { return false; }
	const double Here = FPlatformTime::Seconds() - T; const bool bRuns = Net->Wait(); if (!TestTrue(FString::Printf(TEXT("and runs (after %.0f s: %s)"), FPlatformTime::Seconds() - T, Net->Stage()), bRuns)) { return false; } AddInfo(FString::Printf(TEXT("%.0f ms on this thread, ready after %.0f"), Here * 1000.0, (FPlatformTime::Seconds() - T) * 1000.0));
	// The rising pitch once more: no words, and it says so.
	TArray<float> X; X.SetNum(8000); for (int32 i = 0; i < X.Num(); ++i) { const double S = i / 16000.0; X[i] = (float)(0.3 * FMath::Sin(2.0 * UE_DOUBLE_PI * (200.0 * S + 1500.0 * S * S)) * (0.2 + 0.8 * (i % 2000) / 2000.0)); }
	TArray<float> L; const int32 V = Net->Pieces().Its.Num(); TestTrue(TEXT("It has listened"), Net->Likely(X, L)); TestEqual(TEXT("Thirteen steps"), L.Num(), 13 * V); if (L.Num() != 13 * V) { return false; }
	int32 Silent = 0; for (int32 s = 0; s < 13; ++s) { double Sum = 0.0; int32 Top = 0; for (int32 k = 0; k < V; ++k) { Sum += FMath::Exp(L[s * V + k]); if (L[s * V + k] > L[s * V + Top]) { Top = k; } } TestNearlyEqual(TEXT("It is one or another of them"), Sum, 1.0, 0.01); Silent += Top == Net->Pieces().Blank(); }
	TestTrue(TEXT("Hardly a word in it"), Silent >= 11);
	// Of another length, and again of the first.
	X.SetNum(24000); TestTrue(TEXT("Longer"), Net->Likely(X, L) && L.Num() == 38 * V); X.SetNum(8000); TestTrue(TEXT("and as it was"), Net->Likely(X, L) && L.Num() == 13 * V);

	// The recordings of a trial, when there are any: -SlonkVoiceTrial=<folder>, with a "trial.txt" in it (a file and what is said in it to a
	// line, with a bar between; nothing behind the bar is talk that is no order), or several with a semicolon between.
	FString Where; if (!FParse::Value(FCommandLine::Get(), TEXT("SlonkVoiceTrial="), Where)) { Where = FPlatformMisc::GetEnvironmentVariable(TEXT("SLONK_VOICE_TRIAL")); } TArray<FString> Folders; Where.ParseIntoArray(Folders, TEXT(";")); if (Folders.Num() == 0) { return true; }
	FHelmStage M(TEXT("SlonkVoiceTrial")); AStarshipPawn& Us = *M.Us; M.Add(EStarshipClass::Miranda, TEXT("Long Haul"), FVector(30.0, 0.0, 0.0)); M.Add(EStarshipClass::Excelsior, TEXT("USS Hood"), FVector(0.0, 20.0, 0.0)); AActor* Foe = M.Add(EStarshipClass::D7, TEXT("Klingon"), FVector(0.0, -30.0, 0.0));
	// (Locked on to her where "her" has to be somebody: SLONK_VOICE_FOE.)
	if (FPlatformMisc::GetEnvironmentVariable(TEXT("SLONK_VOICE_FOE")).Len() > 0) { Us.Weapons->SetLockedTarget(Foe); Us.Watch->NoteScan(Foe); for (int32 i = 0; i < 40; ++i) { Us.Watch->TickComponent(0.1f, LEVELTICK_All, nullptr); } }
	// (With a wreck and a lost probe near us that are on no chart: SLONK_VOICE_FIND.)
	if (FPlatformMisc::GetEnvironmentVariable(TEXT("SLONK_VOICE_FIND")).Len() > 0)
	{
		APlanetBody* By = M.World->SpawnActor<APlanetBody>(FVector(6.0e8, 0.0, 0.0), FRotator::ZeroRotator); By->RadiusKm = 3000.f; SlonkReadings::FThing One = SlonkReadings::Make(SlonkReadings::EKind::Wreck, 9), Two = SlonkReadings::Make(SlonkReadings::EKind::LostProbe, 4); One.Key = TEXT("t:1"); Two.Key = TEXT("t:2"); Us.Readings->SetForTest({ One, Two }, By); for (int32 i = 0; i < 4000; ++i) { Us.Readings->Run(0.1f); }
		for (const auto& H : Us.Readings->GetAll()) { if (H.It.IsValid()) { Us.SetActorLocation(H.It->GetActorLocation() + FVector(-3.0e6, 0.0, 0.0)); for (int32 i = 0; i < 30; ++i) { Us.Readings->Run(0.1f); } } } M.Hud->GetNavObjects(true);
	}
	T = FPlatformTime::Seconds(); SlonkEar::FSayings S(Net->Pieces()); Speakable(FAround::Of(Us), S); const FString Head = FString::Printf(TEXT("%d states, %d arcs, made in %.0f ms\n"), S.States(), S.Arcs(), (FPlatformTime::Seconds() - T) * 1000.0);
	for (const FString& Folder : Folders)
	{
	TArray<FString> Lines; if (!FFileHelper::LoadFileToStringArray(Lines, *(Folder / TEXT("trial.txt")))) { AddError(TEXT("No trial in ") + Folder); continue; }
	FString Report = Head; double NetMs = 0.0, Search = 0.0, Most = 0.0; int32 n = 0;
	for (const FString& Line : Lines)
	{
		FString File, Said; if (!Line.Split(TEXT("|"), &File, &Said)) { continue; } if (!Wave(Folder / File, X)) { AddError(TEXT("Cannot read ") + File); continue; }
		// (Cut out of the sound as the game does it.)
		{ SlonkEar::FTurns Turn; Turn.Set(SlonkEar::FTurns::EMode::Once); X.AddZeroed(SlonkEar::Rate); Turn.Add(X); bool bCalled = false; if (!Turn.Take(X, bCalled)) { Report += FString::Printf(TEXT("%s|%s||99|nobody spoke|\n"), *File, *Said); continue; } }
		T = FPlatformTime::Seconds(); Net->Likely(X, L); const double T1 = FPlatformTime::Seconds(); const SlonkEar::FHeard H = SlonkEar::Listen(S, L, V); const double T2 = FPlatformTime::Seconds(); NetMs += (T1 - T) * 1000.0; Search += (T2 - T1) * 1000.0; Most = FMath::Max(Most, (T2 - T1) * 1000.0); ++n;
		TArray<FOrder> Heard, Written; ReadAll(Us, H.Text(), Heard); ReadAll(Us, Said, Written);
		Report += FString::Printf(TEXT("%s|%s|%s|%.1f|%s|%s\n"), *File, *Said, *H.Text(), H.Off(), *Ids(Heard), *Ids(Written));
	}
	Report += FString::Printf(TEXT("%d of them: the net %.0f ms each, the search %.0f and at the most %.0f\n"), n, NetMs / FMath::Max(1, n), Search / FMath::Max(1, n), Most);
	FFileHelper::SaveStringToFile(Report, *(Folder / TEXT("heard.txt")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkVoiceTurnsTest, "Slonk.Voice.Turns", SLONK_TEST_FLAGS)
bool FSlonkVoiceTurnsTest::RunTest(const FString&)
{
	using namespace SlonkEar;
	// To the net's rate, from what microphones give, in pieces of any length: a tone stays what it was, and one that is too high for it is gone.
	for (const int32 From : { 48000, 44100, 96000, 22050, 16000, 8000 }) for (const double Hz : { 1000.0, 3000.0, 11000.0 })
	{
		if (Hz >= From * 0.45) { continue; }
		FToRate R; R.Start(From, 2); TArray<float> In, Out; for (int32 i = 0; i < From; ++i) { const float V = (float)(0.5 * FMath::Sin(UE_DOUBLE_TWO_PI * Hz * i / From)); In.Add(V * 1.5f); In.Add(V * 0.5f); }
		for (int32 At = 0, k = 0; At < In.Num(); ++k) { const int32 n = FMath::Min(2 * (300 + (k * 37) % 500), In.Num() - At); R.Add(TConstArrayView<float>(In).Slice(At, n), Out); At += n; }
		const FString On = FString::Printf(TEXT("%d a second, %.0f Hz"), From, Hz); TestTrue(*(On + FString::Printf(TEXT(": as long as it was (%d)"), Out.Num())), FMath::Abs(Out.Num() - Rate) < 40); if (Out.Num() < 12000) { return false; }
		// (How much of it there is of that tone, whatever its phase, and how much of anything else.)
		double A = 0.0, B = 0.0, All = 0.0; const int32 n = 8000; for (int32 i = 0; i < n; ++i) { const double V = Out[2000 + i], P = UE_DOUBLE_TWO_PI * Hz * i / Rate; A += V * FMath::Sin(P); B += V * FMath::Cos(P); All += V * V; }
		const double Is = 2.0 * FMath::Sqrt(A * A + B * B) / n, Rest = FMath::Sqrt(FMath::Max(All / n - Is * Is / 2.0, 0.0));
		if (Hz < 8000.0) { TestNearlyEqual(*(On + TEXT(": as loud as it was")), Is, 0.5, 0.02); TestTrue(*(On + FString::Printf(TEXT(": and nothing else (%.4f)"), Rest)), Rest < 0.01); }
		else { TestTrue(*(On + FString::Printf(TEXT(": gone (%.4f)"), FMath::Sqrt(All / n))), FMath::Sqrt(All / n) < 0.02); }
	}

	// A room, a voice in it, a hum, a door.
	FRandomStream Dice(5); auto Room = [&](TArray<float>& To, double Seconds, double Db) { const float A = (float)FMath::Pow(10.0, Db / 20.0) * 1.732f; for (int32 i = 0; i < Seconds * Rate; ++i) { To.Add(A * Dice.FRandRange(-1.f, 1.f)); } };
	auto Voice = [&](TArray<float>& To, double Seconds, double Db) { const double A = FMath::Pow(10.0, Db / 20.0); for (int32 i = 0; i < Seconds * Rate; ++i) { const double T = (double)i / Rate; To.Add((float)(A * (0.15 + FMath::Abs(FMath::Sin(UE_DOUBLE_PI * 4.0 * T))) * FMath::Sin(UE_DOUBLE_TWO_PI * 180.0 * T + 2.0 * FMath::Sin(UE_DOUBLE_TWO_PI * 540.0 * T)))); } };
	struct FGot { TArray<float> Long, Ago; TArray<bool> Called; }; auto Run = [&](FTurns& T, const TArray<float>& In) { FGot G; for (int32 At = 0; At < In.Num(); At += 777) { T.Add(TConstArrayView<float>(In).Slice(At, FMath::Min(777, In.Num() - At))); TArray<float> One; bool b = false; float Ago = 0.f; while (T.Take(One, b, &Ago)) { G.Long.Add((float)One.Num() / Rate); G.Called.Add(b); G.Ago.Add(Ago); } } return G; };
	for (const double Quiet : { -62.0, -48.0, -120.0 })
	{
		const FString On = FString::Printf(TEXT("A room of %.0f dB"), Quiet);
		{ TArray<float> X; Room(X, 1.2, Quiet); Voice(X, 1.25, -22.0); Room(X, 1.5, Quiet); FTurns T; T.Set(FTurns::EMode::Open); const FGot G = Run(T, X); TestEqual(*(On + TEXT(": somebody spoke, once")), G.Long.Num(), 1); if (G.Long.Num() == 1) { TestTrue(*(On + FString::Printf(TEXT(": all of it, and a little on either side (%.2f s)"), G.Long[0])), G.Long[0] > 1.6f && G.Long[0] < 2.05f); TestFalse(TEXT("To whom, nobody knows"), G.Called[0]); TestNearlyEqual(*(On + TEXT(": and when it began")), G.Ago[0], 1.25f + 0.7f, 0.12f); } }
		{ TArray<float> X; Room(X, 1.0, Quiet); Voice(X, 1.0, -22.0); Room(X, 0.4, Quiet); Voice(X, 1.0, -22.0); Room(X, 1.2, Quiet); Voice(X, 0.75, -25.0); Room(X, 1.2, Quiet); FTurns T; T.Set(FTurns::EMode::Open); TestEqual(*(On + TEXT(": a breath does not end it, and a pause does")), Run(T, X).Long.Num(), 2); }
		{ TArray<float> X; Voice(X, 1.25, -22.0); Room(X, 1.2, Quiet); FTurns T; T.Set(FTurns::EMode::Open); const FGot G = Run(T, X); TestTrue(*FString::Printf(TEXT("%s: from the first moment on, and all of it (%.2f s)"), *On, G.Long.Num() ? G.Long[0] : 0.f), G.Long.Num() == 1 && G.Long[0] > 1.4f); }
		{ TArray<float> X; Room(X, 1.0, Quiet); Voice(X, 0.06, -12.0); Room(X, 2.0, Quiet); FTurns T; T.Set(FTurns::EMode::Open); TestEqual(*(On + TEXT(": a door")), Run(T, X).Long.Num(), 0); }
	}
	{ TArray<float> X; Room(X, 12.0, -30.0); FTurns T; T.Set(FTurns::EMode::Open); TestEqual(TEXT("A loud room, and nobody in it"), Run(T, X).Long.Num(), 0); TestTrue(TEXT("It is still listened to"), T.Wants()); TArray<float> Y; Voice(Y, 1.0, -8.0); Room(Y, 1.5, -30.0); TestEqual(TEXT("and somebody loud"), Run(T, Y).Long.Num(), 1); }
	{ TArray<float> X; Room(X, 3.0, -60.0); Room(X, 9.0, -35.0); FTurns T; T.Set(FTurns::EMode::Open); TestEqual(TEXT("A room that gets loud"), Run(T, X).Long.Num(), 0); }
	{ TArray<float> X; Room(X, 1.0, -60.0); Voice(X, 1.0, -22.0); Room(X, 1.0, -60.0); Voice(X, 1.0, -22.0); Room(X, 1.0, -60.0); FTurns T; T.Set(FTurns::EMode::Once); const FGot G = Run(T, X); TestTrue(TEXT("The next thing that is said, and no other; it was meant for us"), G.Long.Num() == 1 && G.Called[0]); TestFalse(TEXT("Then it is over"), T.Wants()); }
	{ TArray<float> X; Room(X, 1.0, -60.0); for (int32 i = 0; i < 24; ++i) { Voice(X, 1.0, -22.0); } FTurns T; T.Set(FTurns::EMode::Once); Run(T, X); TestFalse(TEXT("Only touched, and somebody who never ends: nor does it go on for ever"), T.Wants()); }
	{ TArray<float> X; Room(X, 7.5, -60.0); FTurns T; T.Set(FTurns::EMode::Once); TestEqual(TEXT("Nobody says anything"), Run(T, X).Long.Num(), 0); TestFalse(TEXT("It does not wait for ever"), T.Wants()); }
	{
		TArray<float> X; Voice(X, 1.0, -45.0); FTurns T; T.Set(FTurns::EMode::Held); TestEqual(TEXT("Held: not before it is let go"), Run(T, X).Long.Num(), 0); TestTrue(TEXT("somebody speaks"), T.IsSpeaking()); T.Set(FTurns::EMode::Closed); TestTrue(TEXT("The end of the word is still to come"), T.Wants());
		TArray<float> Y; Room(Y, 0.6, -60.0); const FGot G = Run(T, Y); TestTrue(TEXT("All of it, however quiet"), G.Long.Num() == 1 && G.Called[0] && G.Long[0] > 1.2f && G.Long[0] < 1.3f && FMath::IsNearlyEqual(G.Ago[0], 1.24f, 0.05f)); TestFalse(TEXT("and no more"), T.Wants());
	}
	{ TArray<float> X, Y; Room(X, 0.2, -60.0); Room(Y, 0.8, -60.0); Voice(Y, 1.0, -22.0); Room(Y, 1.0, -60.0); FTurns T; T.Set(FTurns::EMode::Held); Run(T, X); T.Set(FTurns::EMode::Once); const FGot G = Run(T, Y); TestTrue(TEXT("Only touched: the next thing that is said"), G.Long.Num() == 1 && G.Called[0]); }

		// One of the crew speaks out of the loudspeakers: what was begun before that, or during it, is no order any more, and what is said after it is.
		for (const double Quiet : { -62.0, -48.0, -120.0 })
		{
			const FString On = FString::Printf(TEXT("The crew speak, in a room of %.0f dB"), Quiet); auto Hears = [&](FTurns& T, double Before, double Pause, double Rest, double Behind) { TArray<float> X, Y; Room(X, 1.5, Quiet); if (Before > 0.0) { Voice(X, Before, -22.0); } Run(T, X); T.Deafen(); if (Pause > 0.0) { Room(Y, Pause, Quiet); } if (Rest > 0.0) { Voice(Y, Rest, -22.0); } Room(Y, 1.2, Quiet); if (Behind > 0.0) { Voice(Y, Behind, -22.0); Room(Y, 1.2, Quiet); } return Run(T, Y); };
			{ FTurns T; T.Set(FTurns::EMode::Open); TestEqual(*(On + TEXT(": the beginning of an order")), Hears(T, 0.6, 0.5, 0.0, 0.0).Long.Num(), 0); TestFalse(TEXT("and then it listens"), T.IsDeaf()); }
			{ FTurns T; T.Set(FTurns::EMode::Open); TestEqual(*(On + TEXT(": the end of one")), Hears(T, 0.0, 0.0, 0.8, 0.0).Long.Num(), 0); }
			{ FTurns T; T.Set(FTurns::EMode::Open); TestEqual(*(On + TEXT(": the end of one, after the gap between two words")), Hears(T, 0.0, 0.1, 0.8, 0.0).Long.Num(), 0); }
			{ FTurns T; T.Set(FTurns::EMode::Open); const FGot G = Hears(T, 0.0, 0.3, 1.25, 0.0); TestTrue(*FString::Printf(TEXT("%s: an answer that comes at once, and all of it (%.2f s)"), *On, G.Long.Num() ? G.Long[0] : 0.f), G.Long.Num() == 1 && G.Long[0] > 1.5f); }
			{ FTurns T; T.Set(FTurns::EMode::Open); TestEqual(*(On + TEXT(": not the end of one, but the next")), Hears(T, 0.0, 0.0, 0.8, 1.0).Long.Num(), 1); }
			// (Whoever was heard to begin may stop to think, and go on: that is the end of one still, for as long as in any other order.)
			for (const double Thinks : { 0.3, 0.55 }) { FTurns T; T.Set(FTurns::EMode::Open); TestEqual(*FString::Printf(TEXT("%s: begun before, and gone on with after %.2f s"), *On, Thinks), Hears(T, 0.6, Thinks, 1.25, 0.0).Long.Num(), 0); }
			for (const double Thinks : { 0.3, 0.55 }) { FTurns T; T.Set(FTurns::EMode::Open); TArray<float> X, Y; Room(X, 1.5, Quiet); Run(T, X); T.Deafen(); T.Deafen(); Voice(Y, 0.5, -22.0); Room(Y, Thinks, Quiet); Voice(Y, 1.25, -22.0); Room(Y, 1.2, Quiet); TestEqual(*FString::Printf(TEXT("%s: begun while they spoke, and gone on with after %.2f s"), *On, Thinks), Run(T, Y).Long.Num(), 0); }
			{ FTurns T; T.Set(FTurns::EMode::Open); TArray<float> X, Y; Room(X, 1.5, Quiet); Run(T, X); T.Deafen(); Voice(Y, 0.12, -30.0); Room(Y, 0.35, Quiet); Voice(Y, 1.25, -22.0); Room(Y, 1.2, Quiet); TestEqual(*(On + TEXT(": what is left of them in the room is not the captain")), Run(T, Y).Long.Num(), 1); }
			{ FTurns T; T.Set(FTurns::EMode::Open); TArray<float> X, Y; Room(X, 1.5, Quiet); Run(T, X); T.Deafen(); T.Hear(); Voice(Y, 1.25, -22.0); Room(Y, 1.2, Quiet); TestEqual(*(On + TEXT(": a recording is no microphone")), Run(T, Y).Long.Num(), 1); }
		}
		{ TArray<float> X, Y; Room(X, 1.0, -60.0); Voice(Y, 1.0, -22.0); FTurns T; T.Set(FTurns::EMode::Open); Run(T, X); T.Deafen(); TestFalse(TEXT("Not meant for anybody"), T.IsCalled()); T.Set(FTurns::EMode::Held); TestTrue(TEXT("The key: it listens at once"), T.IsCalled() && !T.IsDeaf()); Run(T, Y); T.Deafen(); TestTrue(TEXT("and nobody interrupts that"), T.IsSpeaking() && !T.IsDeaf()); T.Set(FTurns::EMode::Open); TestTrue(TEXT("nor the end of the word"), T.IsCalled()); T.Deafen(); TestEqual(TEXT("All of it"), Run(T, X).Long.Num(), 1); }

	// What is done with it.
	const struct { float Off; bool bWords, bRead, bGrave, bCalled; EMade Is; const TCHAR* What; } Cases[] = {
		{ 1.f, true, true, false, false, EMade::Give, TEXT("sure") }, { 6.f, true, true, false, false, EMade::Give, TEXT("sure enough") }, { 6.f, true, true, true, false, EMade::Ask, TEXT("not sure enough to fire") }, { 1.f, true, true, true, false, EMade::Give, TEXT("sure enough to fire") },
		{ 13.f, true, true, false, false, EMade::Ask, TEXT("perhaps") }, { 13.f, true, true, true, true, EMade::Ask, TEXT("perhaps, with the key held") }, { 25.f, true, true, false, false, EMade::Nothing, TEXT("somebody talks") }, { 25.f, true, true, true, true, EMade::Again, TEXT("mumbled with the key held") },
		{ 2.f, true, false, false, false, EMade::Nothing, TEXT("clear, and nothing to be made of it") }, { 2.f, true, false, false, true, EMade::Give, TEXT("the same with the key held: the bridge says what it lacks") }, { 13.f, true, false, false, false, EMade::Nothing, TEXT("neither") }, { 0.f, false, false, false, true, EMade::Nothing, TEXT("silence") }, { 30.f, false, false, false, true, EMade::Again, TEXT("words that nobody knows") }, { 30.f, false, false, false, false, EMade::Nothing, TEXT("and in the room") } };
	for (const auto& C : Cases) { TestEqual(C.What, (int32)Weigh(C.Off, C.bWords, C.bRead, C.bGrave, C.bCalled), (int32)C.Is); }
	return true;
}

namespace SlonkVoiceHelpers
{
	/** Words that were heard, so far from sure. */
	static SlonkEar::FHeard Heard(const TCHAR* Words, float Off) { SlonkEar::FHeard H; TArray<FString> All; FString(Words).ParseIntoArrayWS(All); int32 At = 0; for (const FString& W : All) { SlonkEar::FHeard::FWord X; X.Its = W; X.From = At; X.Upto = At + 5; X.bOpens = At == 0; At += 8; H.Words.Add(X); } H.Fits = -Off; return H; }
	struct FVoiceStage : FHelmStage
	{
		UCaptainsVoice* V = nullptr;
		FVoiceStage(const TCHAR* Name, EVoiceOrders How) : FHelmStage(Name, 1.f) { V = NewObject<UCaptainsVoice>(Captain); V->RegisterComponentWithWorld(World); V->StandIn(Us, How); }
		void Goes(float Dt = 0.05f) { V->TickComponent(Dt, LEVELTICK_All, nullptr); FTaskGraphInterface::Get().ProcessThreadUntilIdle(ENamedThreads::GameThread); }
		/** Till it is so, for so long at the most. */
		bool Till(TFunctionRef<bool()> Is, double Most = 60.0) { const double End = FPlatformTime::Seconds() + Most; while (!Is() && FPlatformTime::Seconds() < End) { Goes(0.01f); FPlatformProcess::Sleep(0.002f); } return Is(); }
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkVoiceBridgeTest, "Slonk.Voice.Bridge", SLONK_TEST_FLAGS)
bool FSlonkVoiceBridgeTest::RunTest(const FString&)
{
	using EIs = FVoiceReadout::EIs;
	FVoiceStage M(TEXT("SlonkVoiceBridge"), EVoiceOrders::Off); AStarshipPawn& Us = *M.Us; UCaptainsVoice& V = *M.V; M.Add(EStarshipClass::Excelsior, TEXT("USS Hood"), FVector(0.0, 20.0, 0.0)); auto Is = [&V] { return (int32)V.Read().Is; };
	V.Press(); M.Goes(); TestEqual(TEXT("Nobody listens until it is chosen"), Is(), (int32)EIs::Away); V.Release();
	V.StandIn(&Us, EVoiceOrders::Held); TestTrue(TEXT("It gets ready"), M.Till([&] { return Is() == (int32)EIs::Rests; }));

	// Sure: done. Perhaps: asked, and nothing done till it is answered.
	Us.Movement->SetThrottle(0.0); V.Made(Heard(TEXT("ahead one quarter impulse"), 1.f), true); TestNearlyEqual(TEXT("Sure of it: done"), (float)Us.Movement->Throttle, 0.25f, 0.01f); TestEqual(TEXT("and shown"), V.Read().Words, FString(TEXT("Ahead one quarter impulse")));
	V.Made(Heard(TEXT("all stop"), 13.f), true); TestNearlyEqual(TEXT("Perhaps: not done"), (float)Us.Movement->Throttle, 0.25f, 0.01f); TestEqual(TEXT("but asked about"), Is(), (int32)EIs::Asks); TestEqual(TEXT("by name"), V.Read().Words, FString(TEXT("All stop")));
	V.Made(Heard(TEXT("yes"), 2.f), false); TestNearlyEqual(TEXT("Yes: done"), (float)Us.Movement->Throttle, 0.f, 0.01f); TestFalse(TEXT("and asked no more"), V.IsAsking());
	V.Made(Heard(TEXT("ahead one half impulse"), 13.f), true); V.Made(Heard(TEXT("no"), 2.f), false); TestNearlyEqual(TEXT("No: not done"), (float)Us.Movement->Throttle, 0.f, 0.01f); TestFalse(TEXT("nor asked"), V.IsAsking());
	V.Made(Heard(TEXT("ahead one half impulse"), 13.f), true); V.Made(Heard(TEXT("do it"), 1.f), true); TestNearlyEqual(TEXT("Do it: as good as a yes"), (float)Us.Movement->Throttle, 0.5f, 0.01f); TestFalse(TEXT("and to that question"), V.IsAsking()); Us.Movement->SetThrottle(0.0);
	V.Made(Heard(TEXT("ahead one half impulse"), 13.f), true); V.Answer(true); TestNearlyEqual(TEXT("The button is as good as the word"), (float)Us.Movement->Throttle, 0.5f, 0.01f); V.Answer(true); V.Made(Heard(TEXT("yes"), 1.f), true); TestNearlyEqual(TEXT("A yes to nothing"), (float)Us.Movement->Throttle, 0.5f, 0.01f);
	V.Made(Heard(TEXT("ahead one quarter impulse"), 13.f), true); V.Made(Heard(TEXT("all stop"), 1.f), true); TestNearlyEqual(TEXT("Something else instead: that"), (float)Us.Movement->Throttle, 0.f, 0.01f); TestFalse(TEXT("and the other is forgotten"), V.IsAsking());
	V.Made(Heard(TEXT("ahead one half impulse"), 13.f), true); V.Made(Heard(TEXT("ahead one quarter impulse"), 40.f), false); TestTrue(TEXT("Talk in the room is no answer"), V.IsAsking()); V.Answer(false);
	// What cannot be taken back wants more, and so does the yes to it.
	Us.Systems->SetAlert(EAlertState::Red); V.Made(Heard(TEXT("lower the shields"), 6.f), true); TestTrue(TEXT("Not on a guess"), V.IsAsking() && Us.Systems->GetAlert() == EAlertState::Red); V.Made(Heard(TEXT("yes"), 6.f), true); TestTrue(TEXT("nor on a yes that may be none"), V.IsAsking() && Us.Systems->GetAlert() == EAlertState::Red);
	V.Made(Heard(TEXT("yes"), 1.f), true, FPlatformTime::Seconds() - 60.0); TestTrue(TEXT("nor on one that was said before it was asked"), V.IsAsking() && Us.Systems->GetAlert() == EAlertState::Red); V.Made(Heard(TEXT("yes"), 1.f), false); TestTrue(TEXT("but on a yes"), !V.IsAsking() && Us.Systems->GetAlert() == EAlertState::Green);
	V.Made(Heard(TEXT("fire phasers at the hood"), 10.f), true); TestTrue(TEXT("A shot"), V.IsAsking()); TestTrue(*FString::Printf(TEXT("is asked about with whom it is at: %s"), *V.Read().Words), V.Read().Words.Contains(TEXT("Hood"))); V.Answer(false); TestTrue(TEXT("and with a no nothing is locked"), Us.Weapons->LockedTarget == nullptr);
	// A question stands for a while, and no longer.
	V.AskFor = 0.05f; V.Made(Heard(TEXT("ahead one half impulse"), 13.f), true); FPlatformProcess::Sleep(0.1f); M.Goes(); V.Answer(true); TestNearlyEqual(TEXT("A yes that comes too late"), (float)Us.Movement->Throttle, 0.f, 0.01f); V.AskFor = 10.f;
	// The captain goes to another window: what was half said is not gone on with after that, nor is a question.
	V.Press(); M.Goes(); FPlatformProcess::Sleep(0.4f); V.Release(); M.Goes(); TestEqual(TEXT("The end of the word is still to come"), Is(), (int32)EIs::Listens); V.bStandInHere = false; M.Goes(); TestEqual(TEXT("Away: no more of it"), Is(), (int32)EIs::Rests); V.bStandInHere = true; M.Goes(); TestEqual(TEXT("nor when the captain is back"), Is(), (int32)EIs::Rests);
	V.Press(); V.Release(); M.Goes(); TestEqual(TEXT("Touched"), Is(), (int32)EIs::Listens); V.Made(Heard(TEXT("ahead one half impulse"), 13.f), true); V.bStandInHere = false; M.Goes(); V.bStandInHere = true; M.Goes(); TestTrue(TEXT("Away: neither"), Is() == (int32)EIs::Rests && !V.IsAsking());
	// Into another ship: what was asked in this one is not done by that one.
	{
		AStarshipPawn* Other = M.World->SpawnActor<AStarshipPawn>(FVector(0.0, 0.0, 5.0e6), FRotator::ZeroRotator); if (!TestNotNull(TEXT("Another ship"), Other)) { return false; }
		Other->Movement->SetThrottle(0.0); V.Made(Heard(TEXT("ahead one half impulse"), 13.f), true); TestTrue(TEXT("Asked in this one"), V.IsAsking()); V.StandIn(Other, EVoiceOrders::Held); V.Answer(true); TestNearlyEqual(TEXT("not done by the other"), (float)Other->Movement->Throttle, 0.f, 0.01f); TestFalse(TEXT("and forgotten"), V.IsAsking());
		V.StandIn(&Us, EVoiceOrders::Held); V.Made(Heard(TEXT("ahead one half impulse"), 1.f), true); TestNearlyEqual(TEXT("nor what was said to the other by this one"), (float)Us.Movement->Throttle, 0.f, 0.01f); M.Goes(); Other->Destroy();
	}
	// Switched off while it was being made out.
	V.StandIn(&Us, EVoiceOrders::Off); V.Made(Heard(TEXT("ahead one half impulse"), 1.f), true); TestNearlyEqual(TEXT("Switched off: nothing"), (float)Us.Movement->Throttle, 0.f, 0.01f); V.StandIn(&Us, EVoiceOrders::Held); M.Goes();
	// Two at once are asked about together.
	{ SlonkEar::FHeard H = Heard(TEXT("ahead one half impulse all stop"), 13.f); H.Words[4].bOpens = true; V.Made(H, true); TestEqual(TEXT("Both"), V.Read().Words, FString(TEXT("Ahead half impulse, and all stop"))); V.Answer(false); }
	V.Made(Heard(TEXT("ahead one half impulse"), 40.f), true); TestEqual(TEXT("Too far off, and meant for us"), Is(), (int32)EIs::Again); TestNearlyEqual(TEXT("nothing is done"), (float)Us.Movement->Throttle, 0.f, 0.01f);

	// All the time: the button stops it, and the key still works.
	V.StandIn(&Us, EVoiceOrders::Always); TestTrue(TEXT("It listens"), M.Till([&] { return Is() == (int32)EIs::Listens; })); V.Press(true); V.Release(); M.Goes(); TestEqual(TEXT("The button: no more"), Is(), (int32)EIs::Muted); V.Press(true); V.Release(); M.Goes(); TestEqual(TEXT("and again"), Is(), (int32)EIs::Listens);
	V.StandIn(&Us, EVoiceOrders::Held); M.Goes(); TestEqual(TEXT("Only while it is held"), Is(), (int32)EIs::Rests); V.Press(); TestEqual(TEXT("Held"), Is(), (int32)EIs::Listens); V.Release(); M.Goes(); TestEqual(TEXT("Only touched: it waits for the next thing"), Is(), (int32)EIs::Listens);
	V.StandIn(&Us, EVoiceOrders::Off); M.Goes(); TestEqual(TEXT("and off again"), Is(), (int32)EIs::Away);

	// Recordings of a trial, when there are any, the whole way: as a microphone gives them.
	TArray<FString> Folders; FPlatformMisc::GetEnvironmentVariable(TEXT("SLONK_VOICE_TRIAL")).ParseIntoArray(Folders, TEXT(";")); if (Folders.Num() == 0) { return true; } const FString Where = Folders[0];
	V.StandIn(&Us, EVoiceOrders::Held); M.Till([&] { return Is() == (int32)EIs::Rests; }); auto Say = [&](const TCHAR* File) { TestTrue(File, V.Play(Where / File)); for (int32 i = 0; i < 160; ++i) { M.Goes(0.05f); } M.Till([&] { return Is() != (int32)EIs::Thinks && Is() != (int32)EIs::Listens && Is() != (int32)EIs::Speaks; }); };
	Say(TEXT("Zira.yes.01.wav")); AddInfo(FString::Printf(TEXT("Heard: %s (%d)"), *V.Read().Words, Is())); TestEqual(TEXT("Heard"), Is(), (int32)EIs::Heard);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkVoiceMicrophoneTest, "Slonk.Voice.Microphone", SLONK_TEST_FLAGS)
bool FSlonkVoiceMicrophoneTest::RunTest(const FString&)
{
	// When it is open, with one that is none.
	using EIs = FVoiceReadout::EIs; FVoiceStage M(TEXT("SlonkVoiceMicrophone"), EVoiceOrders::Off); UCaptainsVoice& V = *M.V; const TSharedPtr<FStandInMicrophone> Mic = V.StandInMicrophone = MakeShared<FStandInMicrophone>(); auto Is = [&V] { return (int32)V.Read().Is; }; FRandomStream Dice(3);
	auto Goes = [&](float Seconds, float Loud = 0.001f, bool bGives = true) { for (float T = 0.f; T < Seconds; T += 0.05f) { if (Mic->bOn && bGives) { for (int32 i = 0; i < 800; ++i) { Mic->Gives.Add(Loud * Dice.FRandRange(-1.f, 1.f)); } } M.Goes(0.05f); } };
	auto Hold = [&](float Loud) { V.Press(); Goes(0.5f, Loud); FPlatformProcess::Sleep(0.4f); V.Release(); };
	Goes(0.5f); V.Press(); Goes(0.5f); V.Release(); TestEqual(TEXT("Off: never"), Mic->Opened, 0);
	V.StandIn(M.Us, EVoiceOrders::Held); if (!TestTrue(TEXT("It gets ready"), M.Till([&] { return Is() == (int32)EIs::Rests; }))) { return false; } Goes(1.f); TestEqual(TEXT("At rest: not"), Mic->Opened, 0);
	V.Press(); Goes(0.5f); TestTrue(TEXT("Held: open"), Mic->bOn); FPlatformProcess::Sleep(0.4f); V.Release(); const double LetGo = FPlatformTime::Seconds(); Goes(0.1f); TestTrue(TEXT("a moment longer"), Mic->bOn); Goes(0.5f); TestFalse(TEXT("and shut"), Mic->bOn);
	// (It was over somewhen since the button was let go, and half a second of sound and the moment longer before that it was begun.)
	{ const double Now = FPlatformTime::Seconds(); TestEqual(TEXT("One thing was said"), V.Whole, 1); TestTrue(*FString::Printf(TEXT("and it was begun when the button was pressed (%.2f to %.2f s before it was over)"), LetGo - V.WholeFrom, Now - V.WholeFrom), V.WholeFrom > LetGo - 1.0 && V.WholeFrom < Now - 0.5); }
	V.Press(); V.Release(); Goes(3.f); TestTrue(TEXT("Touched: it waits"), Mic->bOn); Goes(5.f); TestFalse(TEXT("but not for ever"), Mic->bOn);
	V.Press(); Goes(0.3f); V.bStandInHere = false; Goes(0.1f); TestFalse(TEXT("In another window: not"), Mic->bOn); Goes(1.f); V.bStandInHere = true; const int32 Before = Mic->Opened; Goes(2.f); TestEqual(TEXT("nor by itself when the captain is back"), Mic->Opened, Before);

	// None there: said, and not opened by itself when there is one.
	V.MicEvery = 0.05f; Mic->bThere = false; V.Press(); V.Release(); Goes(0.1f); TestEqual(TEXT("There is none"), Is(), (int32)EIs::Deaf); Mic->bThere = true; FPlatformProcess::Sleep(0.1f); Goes(1.f); TestEqual(TEXT("One comes: nobody is listened to who did not ask for it"), Mic->Opened, Before);
	V.Press(); Goes(0.2f); TestEqual(TEXT("Asked for, it is there"), Is(), (int32)EIs::Speaks); FPlatformProcess::Sleep(0.4f); V.Release(); Goes(1.f); M.Till([&] { return Is() != (int32)EIs::Thinks; });
	// Pulled out in the middle of a word: what was said till then is not gone on with.
	V.MicPatience = 0.05f; V.Press(); Goes(0.5f, 0.3f); FPlatformProcess::Sleep(0.1f); Goes(0.2f, 0.f, false); TestEqual(TEXT("It gives nothing any more"), Is(), (int32)EIs::Deaf); TestFalse(TEXT("It is let go"), Mic->bOn); const int32 Then = Mic->Opened, Till = V.Whole; FPlatformProcess::Sleep(0.4f); V.Release(); Goes(1.f); TestEqual(TEXT("and not taken up again"), Mic->Opened, Then); TestEqual(TEXT("nor is anything made of it"), V.Whole, Till);

	// All the time: it is looked for again, by itself or when the button is touched, which stops nothing then; and stopped it is shut.
	V.StandIn(M.Us, EVoiceOrders::Always); V.MicPatience = 4.f; Goes(0.3f); TestTrue(TEXT("All the time"), Mic->bOn && Is() == (int32)EIs::Listens);
	V.bStandInHere = false; Goes(0.3f); TestFalse(TEXT("but not while the captain is in another window"), Mic->bOn); V.bStandInHere = true; Goes(0.3f); TestTrue(TEXT("and again after"), Mic->bOn && Is() == (int32)EIs::Listens);
	V.MicPatience = 0.05f; Mic->bThere = false; FPlatformProcess::Sleep(0.1f); Goes(0.2f, 0.f, false); TestEqual(TEXT("Pulled out"), Is(), (int32)EIs::Deaf);
	V.MicPatience = 4.f; Mic->bThere = true; FPlatformProcess::Sleep(0.1f); Goes(0.3f); TestTrue(TEXT("and put in again"), Mic->bOn && Is() == (int32)EIs::Listens);
	// And what was half said there is not gone on with when it is back. (What is said to its end is one thing.)
	{
		const int32 Yet = V.Whole; Goes(0.6f, 0.3f); TestEqual(TEXT("Somebody speaks"), Is(), (int32)EIs::Speaks); V.MicPatience = 0.05f; Mic->bThere = false; FPlatformProcess::Sleep(0.1f); Goes(0.2f, 0.f, false);
		V.MicPatience = 4.f; Mic->bThere = true; FPlatformProcess::Sleep(0.1f); Goes(2.f); TestTrue(TEXT("It is back"), Mic->bOn); TestEqual(TEXT("and nothing was said"), V.Whole, Yet);
		Goes(0.6f, 0.3f); Goes(2.f); TestEqual(TEXT("and now something was"), V.Whole, Yet + 1);
		// (What was made of it comes when it comes, and till then the strip says that and no more.)
		// (However long that takes: the microphone gives nothing in the meantime, and is not to be taken for one that was pulled out.)
		V.MicPatience = 1000.f; TestTrue(TEXT("and it was made out"), M.Till([&] { return Is() != (int32)EIs::Thinks; }) && Is() != (int32)EIs::Deaf);
	}
	// The crew speak: they wait for the captain, and while one of them does speak it is not listened to, and says so.
	{
		bool bOne = false; ECaptainTalk Last = ECaptainTalk::Silent; V.StandInCrew = [&](ECaptainTalk Is) { Last = Is; return bOne && Is != ECaptainTalk::Calls; }; V.MicPatience = 1000.f; Goes(1.5f); const int32 Yet = V.Whole;
		TestTrue(TEXT("Nobody says anything"), Last == ECaptainTalk::Silent && Is() == (int32)EIs::Listens); Goes(0.6f, 0.3f); TestTrue(TEXT("The captain does: they are told"), Last == ECaptainTalk::Speaks && Is() == (int32)EIs::Speaks);
		bOne = true; Goes(0.3f, 0.3f); TestEqual(TEXT("One of them breaks in"), Is(), (int32)EIs::Hushed); bOne = false; Goes(0.5f, 0.3f); TestEqual(TEXT("and the captain goes on: not half of it"), Is(), (int32)EIs::Hushed); Goes(1.5f); TestEqual(TEXT("It listens again"), Is(), (int32)EIs::Listens); TestEqual(TEXT("and nothing was said"), V.Whole, Yet);
		Goes(0.6f, 0.3f); Goes(1.5f); TestEqual(TEXT("and now something was"), V.Whole, Yet + 1); M.Till([&] { return Is() != (int32)EIs::Thinks; });
		bOne = true; Goes(0.3f); V.Press(); Goes(0.5f, 0.3f); TestTrue(TEXT("The key cuts them short"), Last == ECaptainTalk::Calls && Is() == (int32)EIs::Speaks); FPlatformProcess::Sleep(0.4f); V.Release(); Goes(0.15f); TestTrue(TEXT("and they wait for the end of the word"), Last == ECaptainTalk::Calls); bOne = false; Goes(1.f); TestEqual(TEXT("All of it"), V.Whole, Yet + 2); M.Till([&] { return Is() != (int32)EIs::Thinks; });
		V.AskFor = 1.f; V.Made(Heard(TEXT("ahead one half impulse"), 13.f), false); Goes(0.1f); TestTrue(TEXT("A question: they wait for the answer"), V.IsAsking() && Last == ECaptainTalk::Speaks); bOne = true; Goes(0.1f); TestTrue(TEXT("One of them breaks in all the same, and the question says so"), Is() == (int32)EIs::Asks && V.Read().bHushed); FPlatformProcess::Sleep(1.05f); bOne = false; Goes(0.1f); TestTrue(TEXT("and there is time yet for the answer"), V.IsAsking()); V.Answer(false); Goes(1.f);
		V.Made(Heard(TEXT("ahead one half impulse"), 13.f), false); Goes(0.1f); FPlatformProcess::Sleep(1.05f); Goes(0.1f); TestTrue(TEXT("and no longer than it stands"), !V.IsAsking() && Last == ECaptainTalk::Silent); V.AskFor = 10.f;
		bOne = true; Goes(0.1f); const double Ended = FPlatformTime::Seconds(); bOne = false; Goes(0.1f);
		UShipSystemsComponent* Sys = M.Us->Systems; Sys->SetAlert(EAlertState::Red); V.Made(Heard(TEXT("lower the shields"), 0.f), false, Ended + 0.4); TestTrue(TEXT("Right behind them it may be the end of something else: asked about"), V.IsAsking() && Sys->GetAlert() == EAlertState::Red); V.Answer(false);
		V.Made(Heard(TEXT("lower the shields"), 0.f), false, Ended + 1.0); TestTrue(TEXT("A second later it is an order"), !V.IsAsking() && Sys->GetAlert() != EAlertState::Red);
		V.Made(Heard(TEXT("ahead one half impulse"), 0.f), false); bOne = true; Goes(0.1f); TestTrue(TEXT("What was made of the order stands, and that it is not listened to now"), Is() == (int32)EIs::Heard && V.Read().bHushed); FPlatformProcess::Sleep(1.55f); Goes(0.1f); TestEqual(TEXT("and then the second is all there is to say"), Is(), (int32)EIs::Hushed); bOne = false; Goes(1.f); TestTrue(TEXT("till they are done"), Is() == (int32)EIs::Listens && !V.Read().bHushed); V.StandInCrew = nullptr;
	}
	V.MicEvery = 1000.f; V.MicPatience = 0.05f; Mic->bThere = false; FPlatformProcess::Sleep(0.1f); Goes(0.2f, 0.f, false); V.MicPatience = 4.f; Mic->bThere = true; Goes(0.3f); TestFalse(TEXT("Not yet"), Mic->bOn); V.Press(true); V.Release(); Goes(0.3f); TestTrue(TEXT("The button: look now"), Mic->bOn && Is() == (int32)EIs::Listens);
	V.Press(true); V.Release(); Goes(0.2f); TestTrue(TEXT("The button again: no more"), !Mic->bOn && Is() == (int32)EIs::Muted); V.StandIn(M.Us, EVoiceOrders::Off); Goes(0.2f); TestFalse(TEXT("Off"), Mic->bOn);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkVoiceStripTest, "Slonk.Voice.Strip", SLONK_TEST_FLAGS)
bool FSlonkVoiceStripTest::RunTest(const FString&)
{
	using EIs = FVoiceReadout::EIs; if (!FSlateApplication::IsInitialized()) { return true; }
	FVoiceStage M(TEXT("SlonkVoiceStrip"), EVoiceOrders::Held); UCaptainsVoice& V = *M.V; M.Till([&] { return V.Read().Is == EIs::Rests; }); const ELcarsTypeface FaceWas = Lcars::GetTypeface();
	for (const FVector2D& Size : { FVector2D(1920.0, 1080.0), FVector2D(1728.0, 1080.0), FVector2D(1440.0, 1080.0), FVector2D(1350.0, 1080.0), FVector2D(2560.0, 1080.0) }) for (const ELcarsTypeface Face : { ELcarsTypeface::Lcars, ELcarsTypeface::Standard })
	{
		Lcars::SetTypeface(Face); UOrderWidget::StandInShip = M.Us; UVoiceStrip::StandInVoice = nullptr; UVoiceStrip* W = CreateWidget<UVoiceStrip>(M.World, UVoiceStrip::StaticClass()); W->AddToRoot();
		{
			const TSharedRef<SVirtualWindow> Window = SNew(SVirtualWindow).Size(Size); Window->SetContent(W->TakeWidget()); FHittestGrid Grid;
			auto Draw = [&](const FVoiceReadout& R) { for (int32 i = 0; i < 3; ++i) { W->Show(R); W->Advance(0.05f); Window->SlatePrepass(1.f); FSlateWindowElementList Out(Window); Grid.SetHittestArea(FVector2f::ZeroVector, FVector2f(Size)); Grid.Clear(); Window->Paint(FPaintArgs(nullptr, Grid, FVector2f::ZeroVector, 0.0, 0.05f), FGeometry::MakeRoot(Size, FSlateLayoutTransform(1.f)), FSlateRect(FVector2D::ZeroVector, Size), Out, 0, FWidgetStyle(), true); } };
			const FString On = FString::Printf(TEXT("%.0f wide, %s"), Size.X, Lcars::TypefaceName(Face)); FVoiceReadout R; W->Stand(Size, false); Draw(R); TestFalse(*(On + TEXT(": not there until it is chosen")), W->IsShown()); FSlateRect On0; TestFalse(*(On + TEXT(": and takes no room")), W->Covers(Size, On0));
			for (const EIs As : { EIs::Rests, EIs::Listens, EIs::Speaks, EIs::Thinks, EIs::Heard, EIs::Asks, EIs::Again, EIs::Deaf, EIs::Muted, EIs::Hushed, EIs::Early }) for (const bool bLong : { false, true })
			{
				if (bLong && As != EIs::Asks && As != EIs::Deaf) { continue; }
				R.Is = As; R.Level = 0.8f; R.Words = As == EIs::Heard || As == EIs::Asks ? (bLong ? TEXT("Reinforce the forward shield, target Contact 2, Klingon D7, and fire phasers") : TEXT("Come to 213 mark 15")) : As == EIs::Deaf ? (bLong ? TEXT("No voice. It does not run here") : TEXT("No microphone. Touch it to look again")) : TEXT("Say again, Captain?"); Draw(R); TestTrue(*(On + TEXT(": there")), W->IsShown());
				const FSlateRect Is = W->WholeWidget()->GetCachedGeometry().GetLayoutBoundingRect(); FSlateRect Said; TestTrue(*FString::Printf(TEXT("%s: the markers are told of all of it"), *On), W->Covers(Size, Said) && FMath::Abs(Said.Left - Is.Left) < 1.f && FMath::Abs(Said.Right - Is.Right) < 1.f && FMath::Abs(Said.Top - Is.Top) < 1.f && FMath::Abs(Said.Bottom - Is.Bottom) < 1.f); if (Size.X > 1900.0) { TestNearlyEqual(*(On + TEXT(": in the middle")), (Is.Left + Is.Right) * 0.5f, (float)Size.X * 0.5f, 1.f); } TestTrue(*(On + TEXT(": clear of what is said")), Is.Left > UFlightDisplay::SaidTo); TestTrue(*(On + TEXT(": clear of the corner display")), Is.Right < Size.X - UFlightDisplay::MapEdge - UFlightDisplay::MapW - UFlightDisplay::TabsW - UFlightDisplay::TabsGap);
				const UTextBlock* T = W->WordsText(); if (Size.X > 1400.0 || As != EIs::Heard) TestTrue(*FString::Printf(TEXT("%s: room for \"%s\" (%.0f of %.0f)"), *On, *T->GetText().ToString(), T->GetDesiredSize().X, T->GetCachedGeometry().GetLocalSize().X), T->GetDesiredSize().X <= T->GetCachedGeometry().GetLocalSize().X + 1.f && T->GetDesiredSize().Y <= T->GetCachedGeometry().GetLocalSize().Y + 1.f); if (As == EIs::Asks && Size.X > 1500.0) { TestEqual(*(On + TEXT(": in as many lines as it needs")), T->GetDesiredSize().Y > 30.f, bLong); }
				int32 Seen = 0; W->EachButton([&](ULcarsButton& B, const FString& Name) { const TSharedPtr<SWidget> S = B.GetCachedWidget(); const FSlateRect At = B.GetCachedGeometry().GetLayoutBoundingRect(); bool bMeets = false; if (S && B.GetParent()->IsVisible()) { for (const FWidgetAndPointer& P : Grid.GetBubblePath(FVector2f((At.Left + At.Right) * 0.5f, (At.Top + At.Bottom) * 0.5f), 0.f, false, INDEX_NONE)) { bMeets |= &P.Widget.Get() == S.Get(); } } Seen += bMeets; }); TestEqual(*(On + TEXT(": buttons to be pressed")), Seen, As == EIs::Asks ? 3 : 1);
			}
			// Under a panel: below its frame, which is so high as any of them is, or as much smaller as the window makes it.
			R.Is = EIs::Rests; W->Stand(Size, true); Draw(R); const FSlateRect Under = W->WholeWidget()->GetCachedGeometry().GetLayoutBoundingRect(); const float Frame = 994.f * (float)FMath::Min(1.0, FMath::Min((Size.X - 24.0) / 1805.0, (Size.Y - 24.0) / 994.0));
			TestTrue(*FString::Printf(TEXT("%s: under a panel it is below the frame (%.0f, %.0f)"), *On, Under.Top, Under.Bottom), Under.Top > (Size.Y + Frame) * 0.5f && Under.Bottom < Size.Y); TestFalse(*(On + TEXT(": and says nothing of a key that does nothing there")), W->WordsText()->GetText().ToString().Contains(TEXT("Ctrl"))); TestEqual(*(On + TEXT(": nothing of the panel shows through a question")), W->Plate()->GetBrushColor().A, 1.f); W->Stand(Size, false); TestTrue(*(On + TEXT(": and of the view a little")), W->Plate()->GetBrushColor().A < 0.9f);
			Window->SetContent(SNullWidget::NullWidget);
		}
		// What the buttons do.
		UVoiceStrip::StandInVoice = &V; V.Made(Heard(TEXT("ahead one half impulse"), 13.f), true); TestTrue(TEXT("Yes"), W->PressNamed(TEXT("Yes"))); TestNearlyEqual(TEXT("is done"), (float)M.Us->Movement->Throttle, 0.5f, 0.01f); V.Made(Heard(TEXT("all stop"), 13.f), true); TestTrue(TEXT("No"), W->PressNamed(TEXT("No"))); TestTrue(TEXT("is not"), M.Us->Movement->Throttle > 0.4 && !V.IsAsking());
		static_cast<UVisual*>(W)->ReleaseSlateResources(true); W->RemoveFromRoot();
	}
	// Among the others: over the panels, for whoever is listened to under one, and under the list of orders, whose rows may lie over it.
	USlonkUIRoot* Root = CreateWidget<USlonkUIRoot>(M.World, USlonkUIRoot::StaticClass()); Root->AddToRoot(); const UOverlay* All = Cast<UOverlay>(Root->GetRootWidget()); if (TestNotNull(TEXT("The whole of it"), All))
	{
		int32 Panels = -1; for (int32 i = 0; i < All->GetChildrenCount(); ++i) { if (All->GetChildAt(i)->IsA<UCommonActivatableWidgetContainerBase>()) { Panels = i; } } const int32 Its = All->GetChildIndex(Root->GetStrip()), List = All->GetChildIndex(Root->GetOrders());
		TestTrue(*FString::Printf(TEXT("Panels %d, strip %d, orders %d"), Panels, Its, List), Panels >= 0 && Its > Panels && List > Its);
	}
	static_cast<UVisual*>(Root)->ReleaseSlateResources(true); Root->RemoveFromRoot();
	UOrderWidget::StandInShip = nullptr; UVoiceStrip::StandInVoice = nullptr; Lcars::SetTypeface(FaceWas); return true;
}

#endif
