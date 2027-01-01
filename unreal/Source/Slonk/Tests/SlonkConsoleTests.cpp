// Slonk - tests of the bridge's consoles: what stands on their glass, where the glass is, and how often it is drawn.
#include "SlonkHelmStage.h"
#include "../BridgeInteriorComponent.h"
#include "Camera/CameraComponent.h"
#include "../ConsolePictures.h"
#include "../ConsoleScreens.h"
#include "../ContactWatch.h"
#include "../CornerDisplay.h"
#include "../FlightDisplay.h"
#include "../LcarsTheme.h"
#include "../PersonPawn.h"
#include "../PlanetBody.h"
#include "../ScienceLog.h"
#include "../ScienceScannerComponent.h"
#include "../ShipSystemsComponent.h"
#include "../StarshipWeaponsComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/GameInstance.h"
#include "MeshDescription.h"
#include "Misc/App.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "StaticMeshAttributes.h"

#if WITH_DEV_AUTOMATION_TESTS

#ifndef SLONK_TEST_FLAGS
#define SLONK_TEST_FLAGS (EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
#endif

using namespace SlonkTest;

namespace SlonkConsoleHelpers
{
	/** A word on a console, where it is on the whole of its sheet. */
	struct FOnGlass { FString Text, Full; FSlateRect Box; bool bCut = false; };

	/** All that a console says, as it is drawn at the size that it has; and how many corners of what is drawn are off it. */
	static FVector2f Far = FVector2f::ZeroVector;   // (the last of them)
	static TArray<FOnGlass> Words(AStarshipPawn& Us, EConsole Which, FCornerPlaces& Rows, int32& Off)
	{
		FConsoleSheet Sheet; SlonkConsole::Compose(Us, Which, Rows, Sheet); const UConsoleScreens::FPlace* Its = UConsoleScreens::Places().FindByPredicate([Which](const UConsoleScreens::FPlace& P) { return P.What == Which; }); const float To = Its ? Its->Pixels.X / Sheet.Size.X : 2.f; TArray<FOnGlass> Out; Off = 0;
		for (const FConsoleSheet::FPart& P : Sheet.Parts)
		{
			// (Where only so much of a drawing's breadth is shown, the rest of it is nowhere.)
			FOkudaInk Pen(To * P.Scale, 1.0); P.Draw(Pen); if (P.Room > 0.f) { Pen.Points.RemoveAll([&P](const FOkudaInk::FPoint& A) { return A.At.X > P.Room; }); Pen.Words.RemoveAll([&P](const FOkudaInk::FWord& W) { return W.Box.Left >= P.Room; }); }
			for (const FOkudaInk::FPoint& A : Pen.Points) { const FVector2f At = P.At + A.At * P.Scale; if (At.X < -1.f || At.Y < -1.f || At.X > Sheet.Size.X + 1.f || At.Y > Sheet.Size.Y + 1.f) { ++Off; Far = At; } }
			for (const FOkudaInk::FWord& W : Pen.Words) { Out.Add({ W.Text, W.Full, FSlateRect(P.At.X + W.Box.Left * P.Scale, P.At.Y + W.Box.Top * P.Scale, P.At.X + W.Box.Right * P.Scale, P.At.Y + W.Box.Bottom * P.Scale), W.bCut }); }
		}
		return Out;
	}

	/** They are all on the glass, whole, and none is over another. Names of ships may be cut short. */
	static void Whole(FAutomationTestBase& T, AStarshipPawn& Us, const FString& On, const TArray<FString>& Names, int32 From = 0, int32 To = (int32)EConsole::Count)
	{
		for (int32 c = From; c < To; ++c)
		{
			const EConsole Which = (EConsole)c; FCornerPlaces Rows; int32 Off = 0; const TArray<FOnGlass> All = Words(Us, Which, Rows, Off); const FVector2f Size = SlonkConsole::SizeOf(Which); const FString Its = FString::Printf(TEXT("%s, %s (%d)"), *On, SlonkConsole::Name(Which), c); T.TestTrue(*(Its + TEXT(": it says something")), All.Num() > 0);
			// (The scope is the tactical display's without what that has beside it and under it, which is beyond the edge.)
			const bool bPart = Which == EConsole::Plot ? Us.Displays.Mine == EBridgePanel::Scope : (Which == EConsole::ViewerPort || Which == EConsole::ViewerStarboard) && Us.Displays.Viewer[Which == EConsole::ViewerPort ? 0 : 1] == EBridgePanel::Scope; T.TestTrue(*FString::Printf(TEXT("%s: all of it is on the glass (%d corners are not: one at %.1f, %.1f)"), *Its, Off, Far.X, Far.Y), bPart || Off == 0);
			for (int32 i = 0; i < All.Num(); ++i)
			{
				const FSlateRect& B = All[i].Box; if (bPart && (B.Left >= Size.X || B.Top >= Size.Y)) { continue; }
				if (B.Left < -0.5f || B.Top < -0.5f || B.Right > Size.X + 0.5f || B.Bottom > Size.Y + 0.5f) { T.AddError(FString::Printf(TEXT("%s: \"%s\" is off the glass (%.0f to %.0f, %.0f to %.0f)"), *Its, *All[i].Text, B.Left, B.Right, B.Top, B.Bottom)); }
				if (All[i].bCut && !Names.ContainsByPredicate([&](const FString& N) { return All[i].Full.Contains(N); })) { T.AddError(FString::Printf(TEXT("%s: \"%s\" is all that there is of \"%s\""), *Its, *All[i].Text, *All[i].Full)); }
				for (int32 j = 0; j < i; ++j) { const FSlateRect& A = All[j].Box; const float X = FMath::Min(A.Right, B.Right) - FMath::Max(A.Left, B.Left), Y = FMath::Min(A.Bottom, B.Bottom) - FMath::Max(A.Top, B.Top); if (X > 1.f && Y > 1.f) { T.AddError(FString::Printf(TEXT("%s: \"%s\" is over \"%s\" (by %.0f and %.0f)"), *Its, *All[i].Text, *All[j].Text, X, Y)); } }
			}
		}
	}

	static bool Says(AStarshipPawn& Us, EConsole Which, const TCHAR* What) { FCornerPlaces Rows; int32 Off = 0; return Words(Us, Which, Rows, Off).ContainsByPredicate([What](const FOnGlass& W) { return W.Full.Contains(What, ESearchCase::CaseSensitive); }); }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkConsolesWordsTest, "Slonk.Consoles.Words", SLONK_TEST_FLAGS)
bool FSlonkConsolesWordsTest::RunTest(const FString& Parameters)
{
	using namespace SlonkConsoleHelpers;
	FHelmStage M(TEXT("SlonkConsoles"), 1.f); AStarshipPawn& Us = *M.Us; UShipSystemsComponent& Sys = *Us.Systems; const ELcarsTypeface Was = Lcars::GetTypeface(); ON_SCOPE_EXIT { Lcars::SetTypeface(Was); };
	auto Look = [&]() { M.Hud->GetNavObjects(true); for (int32 i = 0; i < 40; ++i) { Us.Watch->TickComponent(0.05f, LEVELTICK_All, nullptr); } };
	const TArray<FString> Names = { TEXT("KESH'DAR"), TEXT("Kesh'dar"), TEXT("RELIANCE"), TEXT("Reliance"), TEXT("LONG HAUL"), TEXT("BARGE") }; AProceduralStarship* Kesh = nullptr;
	struct FCase { const TCHAR* Name; TFunction<void()> Set; }; const TArray<FCase> Cases =
	{
		{ TEXT("Nobody about"), [&] {} },
		{ TEXT("A Klingon locked at red alert"), [&]
		{
			Kesh = M.Add(EStarshipClass::D7, TEXT("Kesh'dar of the House of Mogh"), FVector(24.0, -3.0, 0.5), 6); M.Add(EStarshipClass::Miranda, TEXT("USS Reliance the seventh of her name"), FVector(-15.0, -12.0, 0.0), 7); M.Add(EStarshipClass::Freighter, TEXT("Long Haul"), FVector(200.0, 30.0, 40.0));
			APlanetBody* World = M.World->SpawnActor<APlanetBody>(FVector(6.0e9, 1.5e9, 0.0), FRotator::ZeroRotator); World->RadiusKm = 6000.f; Look(); Us.Weapons->LockedTarget = Kesh; M.Hud->NavTarget = World; M.Hud->OnChannel = Kesh; Sys.SetAlert(EAlertState::Red);
		} },
		{ TEXT("Much of her broken, and many hurt"), [&]
		{
			for (int32 i = 0; i < (int32)EShipSystem::Count; ++i) { Sys.DevSetIntegrity((EShipSystem)i, 0.1f * i); } Us.ShieldFacing[0] = 0.f; Us.ShieldFacing[2] = 20.f; Us.Weapons->bUnlimitedTorpedoes = false; Us.Weapons->TorpedoesCarried = 3; Sys.Crew.Injured = 61.f; Sys.Crew.Critical = 17.f; Sys.Crew.Dead = 12.f;
			for (const EStation E : { EStation::Tactical, EStation::Engineering, EStation::Science, EStation::Medical, EStation::Helm, EStation::Operations }) { for (int32 k = 0; k < 3; ++k) { Sys.Report(E, FString::Printf(TEXT("A long report, the %d of its kind: the starboard conduit of the warp drive is at sixty-two percent and will not hold, and there is a great deal more to be said about it than there is room for on any console."), k)); } }
		} },
		{ TEXT("Everybody lost"), [&] { Sys.Crew.Injured = Sys.Crew.Critical = 0.f; Sys.Crew.Dead = (float)Sys.Crew.Complement; } },
		{ TEXT("Forty ships about"), [&] { for (int32 i = 0; i < 40; ++i) { const float a = i * 2.4f; M.Add(EStarshipClass::Freighter, *FString::Printf(TEXT("Barge %d"), i), FVector(FMath::Cos(a), FMath::Sin(a), 0.1 * (i % 3)) * FMath::Pow(10.0, 0.5 + 0.09 * i)); } Look(); } },
	};
	for (const FCase& C : Cases)
	{
		C.Set(); for (ELcarsTypeface Face : { ELcarsTypeface::Lcars, ELcarsTypeface::Condensed, ELcarsTypeface::Standard })
		{
			Lcars::SetTypeface(Face); const FString On = FString::Printf(TEXT("%s, %s"), C.Name, Lcars::TypefaceName(Face)); Us.Displays.PutOnViewer(EBridgePanel::Map, 0); Us.Displays.PutOnViewer(EBridgePanel::Map, 1); Whole(*this, Us, On, Names);
			// Each of the panels, on the captain's display and on the main viewer.
			for (int32 p = 0; p < (int32)EBridgePanel::Count; ++p) { Us.Displays.Mine = (EBridgePanel)p; Us.Displays.Viewer[0] = (EBridgePanel)p; const FString Of = On + TEXT(", ") + SlonkPanels::Name((EBridgePanel)p); Whole(*this, Us, Of, Names, (int32)EConsole::Plot, (int32)EConsole::Plot + 1); Whole(*this, Us, Of, Names, (int32)EConsole::ViewerPort, (int32)EConsole::ViewerPort + 1); }
			Us.Displays = FBridgeDisplays();
		}
		Lcars::SetTypeface(Was);
		if (Kesh && Us.Weapons->LockedTarget == Kesh) { TestTrue(*FString::Printf(TEXT("%s: whoever is locked is on the weapons console"), C.Name), Says(Us, EConsole::Weapons, TEXT("Kesh'dar"))); TestTrue(*FString::Printf(TEXT("%s: and the sensors have her"), C.Name), Says(Us, EConsole::Sensors, TEXT("KESH'DAR"))); }
	}
	TestTrue(TEXT("Three torpedoes are three"), Says(Us, EConsole::Weapons, TEXT("3 of "))); for (int32 c = 0; c < (int32)EConsole::Plot; ++c) { TestTrue(*FString::Printf(TEXT("Red alert is on %s (%d)"), SlonkConsole::Name((EConsole)c), c), Says(Us, (EConsole)c, TEXT("RED ALERT"))); } TestTrue(TEXT("Nobody is fit"), Says(Us, EConsole::Environment, TEXT("0 fit for duty")));
	// With the captain out of the chair the ship is one of the things about them, and not one of those about herself.
	{
		FHelmStage K(TEXT("SlonkConsolesAfoot"), 1.f); K.Add(EStarshipClass::Freighter, TEXT("Long Haul"), FVector(20.0, 3.0, 0.0)); APersonPawn* Afoot = K.World->SpawnActor<APersonPawn>(); K.Us->ActivePerson = Afoot; K.Captain->Possess(Afoot); if (!K.World->GetFirstPlayerController()) { K.World->AddController(K.Captain); } K.Hud->GetNavObjects(true); for (int32 i = 0; i < 40; ++i) { K.Us->Watch->TickComponent(0.05f, LEVELTICK_All, nullptr); }
		TestTrue(TEXT("The display is found all the same"), K.Us->PlayerHUD() == K.Hud); TestTrue(TEXT("The ship is one of the things about whoever is on foot"), K.Hud->GetNavObjects().ContainsByPredicate([&](const FNavObject& O) { return O.Actor == K.Us; }));
		const FString Our = K.Hud->GetNavObjects().FindByPredicate([&](const FNavObject& O) { return O.Actor == K.Us; })->Label.ToUpper(); for (const EConsole C : { EConsole::Science, EConsole::ScienceAft, EConsole::Sensors, EConsole::Tactical, EConsole::Navigation }) { TestFalse(*FString::Printf(TEXT("%s: \"%s\" is not about us"), SlonkConsole::Name(C), *Our), Says(*K.Us, C, *Our)); } TestTrue(TEXT("Whoever else is there is"), Says(*K.Us, EConsole::Science, TEXT("LONG HAUL")));
	}
	// What is not in sight any more is not on them, though the lock is held.
	Kesh->SetActorLocation(FVector(4.0e12, 0.0, 0.0)); for (int32 i = 0; i < 400 && UContactWatchComponent::KnownOf(&Us, Kesh) != EContactKnown::Nothing; ++i) { Us.Watch->TickComponent(0.05f, LEVELTICK_All, nullptr); }
	TestTrue(TEXT("Gone from sight, and still locked"), UContactWatchComponent::KnownOf(&Us, Kesh) == EContactKnown::Nothing && Us.Weapons->LockedTarget == Kesh); { UScienceLogSubsystem* Log = NewObject<UScienceLogSubsystem>(NewObject<UGameInstance>()); Log->AddToRoot(); Log->InitForTest(); UScienceLogSubsystem::StandIn = Log; ON_SCOPE_EXIT { UScienceLogSubsystem::StandIn = nullptr; Log->RemoveFromRoot(); }; FFlightReadout Now; M.Hud->Read(Now); bool bTold = false, bRange = false, bScan = false; for (const TArray<FFlightBlock>* Side : { &Now.Left, &Now.Right }) { for (const FFlightBlock& B : *Side) { for (const FFlightLine& L : B.Lines) { if (L.Label == TEXT("Target")) { bTold |= L.Value.Contains(TEXT("out of sight")); bRange |= L.Value.Contains(TEXT("km")); } if (L.Label == TEXT("Scan")) { bScan = L.Note.Contains(TEXT("out of sight")); bRange |= L.Note.Contains(TEXT("km")); } } } } TestTrue(TEXT("The flight display says so, and no scan of her says how far it is"), bTold && bScan && !bRange); FString Why; TestTrue(TEXT("nor does the scanner"), !Us.Scanner->BeginScan(Kesh, TEXT("Kesh'dar"), Why) && Why.Contains(TEXT("out of sight")) && !Why.Contains(TEXT("km"))); } TestFalse(TEXT("How far off she is is not told"), Says(Us, EConsole::Weapons, TEXT("Kesh'dar,")) || Says(Us, EConsole::Weapons, TEXT("nknown contact,"))); { FCornerPlaces Rows; int32 Off = 0; for (const EConsole C : { EConsole::Tactical, EConsole::TacticalAft }) { const TArray<FOnGlass> All = Words(Us, C, Rows, Off); TestTrue(TEXT("nor on the tactical consoles"), All.ContainsByPredicate([](const FOnGlass& W) { return W.Full.Contains(TEXT("out of sight")); }) && !All.ContainsByPredicate([](const FOnGlass& W) { return W.Full.Contains(TEXT("million km")) || W.Full.Contains(TEXT("000,000 km")) || W.Full.Contains(TEXT("dead ahead")); })); } } TestFalse(TEXT("Nor where she is"), Says(Us, EConsole::Sensors, TEXT("KESH'DAR")));
	// Who says what: another's words are not put into the mouth of whoever has the station. The beds are counted as they are everywhere else.
	{
		FHelmStage K(TEXT("SlonkConsolesSaid"), 1.f); UShipSystemsComponent& Y = *K.Us->Systems; Y.Report(EStation::Operations, TEXT("Nobody answers.")); Y.Report(EStation::Medical, TEXT("All is well.")); const FOfficer* O = Y.OfficerAt(EStation::Operations); const FOfficer* Dr = Y.OfficerAt(EStation::Medical);
		if (TestTrue(TEXT("Both are there"), O && Dr)) { TestTrue(TEXT("Operations said it, not the doctor"), Says(*K.Us, EConsole::Environment, *(O->Speaker() + TEXT(": Nobody answers.")))); TestFalse(TEXT("The doctor needs no name before what is the doctor's own"), Says(*K.Us, EConsole::Environment, *(Dr->Speaker() + TEXT(": ")))); }
		// (Whoever had the post before said it, not whoever has it now.)
		{ FOfficer* Now = const_cast<FOfficer*>(Dr); const FOfficer Then = *Now; const FString Old = Then.Speaker(); Now->Name = TEXT("Ada Quill"); if (TestTrue(TEXT("Another has the post"), Now->Speaker() != Old)) { TestTrue(TEXT("and what was said before is still the other's"), Says(*K.Us, EConsole::Environment, *(Old + TEXT(": All is well.")))); } *Now = Then; }
		Y.Crew.Injured = 10.f; Y.Crew.Critical = 2.f; TestTrue(*FString::Printf(TEXT("%d beds are taken"), Y.SickbayInUse()), Y.SickbayInUse() == 5 && Says(*K.Us, EConsole::Environment, TEXT("Sickbay, 5 of ")));
		// What the helm is doing when nobody holds it.
		UStarshipMovementComponent& Move = *K.Us->Movement; TestTrue(TEXT("By hand"), Says(*K.Us, EConsole::Helm, TEXT("BY HAND")) && Says(*K.Us, EConsole::Helm, TEXT("ALL STOP"))); Move.Throttle = 0.005; TestTrue(TEXT("Dead slow is not stopped"), Says(*K.Us, EConsole::Helm, TEXT("DEAD SLOW"))); Move.Throttle = -0.005; TestTrue(TEXT("nor is it ahead"), Says(*K.Us, EConsole::Helm, TEXT("SLOW ASTERN"))); Move.Throttle = 0.0;
		// (Her nose is brought to where it has to be by the same hand that brings her about: what it is for comes first.)
		{
			AProceduralStarship* By = K.Add(EStarshipClass::Freighter, TEXT("Long Haul"), FVector(20.0, 3.0, 0.0)); AStarshipPawn::FHelmPlace P; P.Kind = AStarshipPawn::EHelmPlace::With; P.RangeCm = 2.0e6; K.Us->KeepPlace(By, P); TestTrue(TEXT("Keeping her place"), K.Us->GetPlace().Kind == P.Kind && Says(*K.Us, EConsole::Helm, TEXT("KEEPING PLACE"))); K.Us->BelayComeAbout();
			K.Us->SteerTo(FVector(0.0, 1.0, 0.0), TEXT("her"), By); TestTrue(TEXT("Our nose on her"), K.Us->GetNoseOn() == By && Says(*K.Us, EConsole::Helm, TEXT("NOSE ON HER"))); K.Us->BelayComeAbout(); K.Us->SteerTo(FVector(0.0, 1.0, 0.0)); TestTrue(TEXT("Coming about"), Says(*K.Us, EConsole::Helm, TEXT("COMING ABOUT"))); K.Us->BelayComeAbout(); TestTrue(TEXT("and by hand again"), Says(*K.Us, EConsole::Helm, TEXT("BY HAND"))); By->Destroy();
		}
		Move.bOrbitHold = true; TestTrue(TEXT("In orbit"), Says(*K.Us, EConsole::Helm, TEXT("IN ORBIT")) && !Says(*K.Us, EConsole::Helm, TEXT("BY HAND"))); Move.bFollowingVessel = true; TestTrue(TEXT("In formation"), Says(*K.Us, EConsole::Helm, TEXT("IN FORMATION"))); Move.bOrbitHold = Move.bFollowingVessel = false; Move.bTerrainFollow = true; TestTrue(TEXT("Over the ground"), Says(*K.Us, EConsole::Helm, TEXT("OVER THE GROUND"))); Move.bTerrainFollow = false;
		// What was scanned last is the same on every console and on the corner display, whether anybody looked at them meanwhile or not.
		APlanetBody* World = K.World->SpawnActor<APlanetBody>(FVector(6.0e9, 1.5e9, 0.0), FRotator::ZeroRotator); World->RadiusKm = 6000.f; K.Hud->GetNavObjects(true); TestTrue(TEXT("One world is one world"), Says(*K.Us, EConsole::Sensors, TEXT("1 world, "))); Move.bLanded = true; Move.GroundBody = World; TestTrue(TEXT("Landed"), Says(*K.Us, EConsole::Helm, TEXT("LANDED"))); FString Why; Move.bLanded = false; K.Us->SteerTo(FVector(0.0, 1.0, 0.0), TEXT("it"), World); TestTrue(TEXT("Our nose on a world"), Says(*K.Us, EConsole::Helm, TEXT("NOSE ON IT"))); K.Us->BelayComeAbout(); Move.bLanded = true;
		if (TestTrue(TEXT("The survey is begun"), K.Us->Scanner->BeginSurfaceSurvey(World, Why))) { FCornerPlaces Rows; int32 Off = 0; TestTrue(TEXT("The one that is looked at has it"), Words(*K.Us, EConsole::Science, Rows, Off).ContainsByPredicate([](const FOnGlass& W) { return W.Full.Contains(TEXT("eing scanned")); }));
			K.Us->Scanner->Cancel(); Move.bLanded = false; Move.GroundBody = nullptr; AActor* const On = K.Us->Scanner->JustOn(15.0); TestTrue(TEXT("It is what was scanned last"), On == World); K.World->TimeSeconds += 16.0; TestTrue(TEXT("for a while"), !K.Us->Scanner->JustOn(15.0)); }
	}
	// A long name that is in the way is cut short; one that is told from others by its last word is not.
	for (const TPair<const TCHAR*, const TCHAR*>& N : { TPair<const TCHAR*, const TCHAR*>(TEXT("Kesh'dar of the House of Mogh"), TEXT("KESH'DAR\u2026")), TPair<const TCHAR*, const TCHAR*>(TEXT("Alpha Centauri II"), TEXT("ALPHA CENTAURI II")), TPair<const TCHAR*, const TCHAR*>(TEXT("Starbase 12"), TEXT("STARBASE 12")) })
	{
		FOkudaInk Pen(2.f, 0.0); Pen.Keep(FSlateRect(0.f, 0.f, 98.f, 200.f)); Pen.Keep(FSlateRect(0.f, 0.f, 200.f, 92.f)); Pen.Keep(FSlateRect(0.f, 108.f, 200.f, 200.f)); const float Room = Pen.Measure(TEXT("KESH'DAR\u2026"), 8.f).X + 2.f; Pen.Keep(FSlateRect(105.f + Room, 0.f, 200.f, 200.f)); Pen.Name(N.Key, FVector2f(100.f, 100.f), 5.f, 8.f, FLinearColor::White, FSlateRect(0.f, 0.f, 200.f, 200.f), true);
		TestEqual(*FString::Printf(TEXT("%s, with little room"), N.Key), Pen.Words.Num() ? Pen.Words[0].Full : FString(), FString(N.Value));
	}
	// What one of them costs, with forty ships about.
	for (int32 c = 0; c < (int32)EConsole::Count; ++c) { FCornerPlaces Rows; int32 Off = 0; const double From = FPlatformTime::Seconds(); for (int32 i = 0; i < 20; ++i) { FConsoleSheet Sheet; SlonkConsole::Compose(Us, (EConsole)c, Rows, Sheet); for (const FConsoleSheet::FPart& P : Sheet.Parts) { FOkudaInk Pen(2.8f * P.Scale, 1.0); P.Draw(Pen); } } AddInfo(FString::Printf(TEXT("%s: %.2f ms"), SlonkConsole::Name((EConsole)c), (FPlatformTime::Seconds() - From) * 50.0)); }
	return true;
}

/** The corner display's rows stay as they were, however often the consoles are drawn. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkConsolesCornerTest, "Slonk.Consoles.Corner", SLONK_TEST_FLAGS)
bool FSlonkConsolesCornerTest::RunTest(const FString& Parameters)
{
	using namespace SlonkConsoleHelpers;
	auto Read = [](AStarshipHUD& Hud, ECornerTab T) { Hud.PickTab(T); FCornerReadout R; Hud.ReadCorner(R); TArray<FString> Out; for (const FCornerCell& C : R.Things) { Out.Add(C.Text + TEXT("|") + C.Value + TEXT("|") + C.Order.Id.ToString()); } return Out; };
	// (The same ships about two bridges, at the same times; on the one of them the consoles are drawn.)
	TArray<FString> Is[2]; for (int32 k = 0; k < 2; ++k)
	{
		FHelmStage M(*FString::Printf(TEXT("SlonkConsolesCorner%d"), k), 1.f); M.Hud->CornerDrawnForTest = true; TArray<AProceduralStarship*> All; for (int32 i = 0; i < 9; ++i) { All.Add(M.Add(EStarshipClass::Freighter, *FString::Printf(TEXT("Barge %d"), i), FVector(10.0 + 3.0 * i, 4.0 * i, 0.0))); } M.Hud->GetNavObjects(true); FCornerPlaces Rows[(int32)EConsole::Count];
		for (int32 f = 0; f < 60; ++f)
		{
			// (They pass one another, so that the nearest is not always the same.)
			for (int32 i = 0; i < All.Num(); ++i) { All[i]->SetActorLocation(FVector(1.0e6 + 3.0e5 * ((i * 5 + f) % 9), 4.0e5 * i, 0.0)); } M.Us->Watch->TickComponent(0.05f, LEVELTICK_All, nullptr);
			if (k) { M.Us->Displays.Mine = EBridgePanel::Comms; M.Us->Displays.Viewer[0] = EBridgePanel::Science; M.Us->Displays.Viewer[1] = EBridgePanel::Tactical; for (int32 c = 0; c < (int32)EConsole::Count; ++c) { int32 Off = 0; Words(*M.Us, (EConsole)c, Rows[c], Off); } }
			for (const ECornerTab T : { ECornerTab::Tactical, ECornerTab::Comms, ECornerTab::Science }) { Is[k].Append(Read(*M.Hud, T)); }
		}
	}
	int32 Other = 0; for (int32 i = 0; i < FMath::Min(Is[0].Num(), Is[1].Num()); ++i) { Other += Is[0][i] != Is[1][i] ? 1 : 0; } TestTrue(*FString::Printf(TEXT("The same rows at the same times (%d and %d of them, %d not)"), Is[0].Num(), Is[1].Num(), Other), Is[0].Num() > 100 && Is[0].Num() == Is[1].Num() && Other == 0);
	return true;
}

/** Each of them is a screen of the modelled bridge, where it is said to be; and every screen of it that shows figures is one of them. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkConsolesPlacesTest, "Slonk.Consoles.Places", SLONK_TEST_FLAGS)
bool FSlonkConsolesPlacesTest::RunTest(const FString& Parameters)
{
	TSet<EConsole> Whats; for (const UConsoleScreens::FPlace& P : UConsoleScreens::Places()) { Whats.Add(P.What); TestTrue(*FString::Printf(TEXT("%s is as broad for its height as its picture"), P.Slot), FMath::Abs((float)P.Pixels.X / P.Pixels.Y / (SlonkConsole::SizeOf(P.What).X / SlonkConsole::SizeOf(P.What).Y) - 1.f) < 0.01f); } TestEqual(TEXT("Every picture has a screen, and each another"), Whats.Num(), (int32)EConsole::Count); TestEqual(TEXT("and no screen has none"), UConsoleScreens::Places().Num(), (int32)EConsole::Count);
#if WITH_EDITOR
	UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Slonk/Bridge/VI/SM_BridgeVI.SM_BridgeVI")); const FMeshDescription* D = Mesh ? Mesh->GetMeshDescription(0) : nullptr; if (!TestNotNull(TEXT("The modelled bridge"), D)) { return false; }
	FStaticMeshConstAttributes Of(*D); const auto At = Of.GetVertexPositions(); const auto Slots = Of.GetPolygonGroupMaterialSlotNames(); TMap<FString, FBox> Screens;
	for (const FPolygonGroupID G : D->PolygonGroups().GetElementIDs()) { FString Slot = Slots[G].ToString(); if (!Slot.RemoveFromStart(TEXT("Screen_"))) { continue; } FBox& B = Screens.FindOrAdd(Slot, FBox(ForceInit)); for (const FTriangleID Tri : D->GetPolygonGroupTriangles(G)) { for (const FVertexID V : D->GetTriangleVertices(Tri)) { B += FVector(At[V]); } } }
	for (const UConsoleScreens::FPlace& P : UConsoleScreens::Places())
	{
		if (P.What == EConsole::ViewerPort || P.What == EConsole::ViewerStarboard) { continue; } const FBox* B = Screens.Find(P.Slot); if (!TestNotNull(*FString::Printf(TEXT("%s is on the bridge"), P.Slot), B)) { continue; } const double Broad = B->GetSize().Z < 30.0 ? B->GetSize().Y : FVector2D(B->GetSize()).Size();   // (the ones in the middle lie back, across the ship)
		TestTrue(*FString::Printf(TEXT("%s is where it is said to be (%.0f cm off), and as broad (%.0f and %.0f)"), P.Slot, FVector::Dist(B->GetCenter(), P.At), Broad, P.Broad), FVector::Dist(B->GetCenter(), P.At) < 3.0 && FMath::Abs(Broad - P.Broad) < 8.0);
	}
	for (const TPair<FString, FBox>& S : Screens) { const bool bKeys = S.Key.EndsWith(TEXT("input")) || S.Key == TEXT("B16CHelm") || S.Key == TEXT("B16CNav"); TestTrue(*FString::Printf(TEXT("%s is drawn, or has keys on it"), *S.Key), bKeys || UConsoleScreens::Places().ContainsByPredicate([&](const UConsoleScreens::FPlace& P) { return S.Key == P.Slot; })); }
	// Those that the captain chooses the panel of are found by where they stand. The one in the set lies as it is said to: its picture's corners are where the set has them.
	const auto Uvs = Of.GetVertexInstanceUVs(); int32 Corners = 0; FVector Corner, Across, Down;
	for (const FPolygonGroupID G : D->PolygonGroups().GetElementIDs()) { if (Slots[G].ToString() != TEXT("Screen_Schematic")) { continue; } for (const FTriangleID Tri : D->GetPolygonGroupTriangles(G)) { for (const FVertexInstanceID V : D->GetTriangleVertexInstances(Tri)) { const FVector Is(At[D->GetVertexInstanceVertex(V)]); const FVector2f Uv = Uvs.Get(V, 0); const int32 i = UConsoleScreens::Places().IndexOfByPredicate([](const UConsoleScreens::FPlace& P) { return P.What == EConsole::Plot; }); ++Corners; TestTrue(*FString::Printf(TEXT("The captain's display at %.2f, %.2f of its picture"), Uv.X, Uv.Y), UConsoleScreens::FaceOf(i, Corner, Across, Down) && FVector::Dist(Corner + Across * Uv.X + Down * Uv.Y, Is) < 0.5); } } } TestTrue(TEXT("It has corners"), Corners >= 6);
	// And nothing of the set stands between the chair and any of them. (In the corners of the main viewer its frame is round.)
	int32 Hidden = 0, Looks = 0;
	for (int32 k = 0; k < 2 * UConsoleScreens::Places().Num(); ++k)
	{
		// (From the chair, and from where the captain leans to it.)
		const int32 i = k / 2; if (!UConsoleScreens::FaceOf(i, Corner, Across, Down)) { continue; }
		FVector Eye = GetDefault<UBridgeInteriorComponent>()->GetEyeOffset(); if (k % 2) { FRotator Look; float Fov = 0.f; UConsoleScreens::LookTo(*GetDefault<AStarshipPawn>(), UConsoleScreens::LeanOf(i), Eye, Look, Fov); }
		for (const float U : { 0.03f, 0.25f, 0.5f, 0.75f, 0.97f }) { for (const float V : { 0.03f, 0.5f, 0.97f })
		{
			if ((U < 0.1f || U > 0.9f) && V != 0.5f) { continue; } const FVector To = Corner + Across * U + Down * V, Way = To - Eye; ++Looks; bool bHid = false; FString By;
			for (const FPolygonGroupID G : D->PolygonGroups().GetElementIDs()) { for (const FTriangleID Tri : D->GetPolygonGroupTriangles(G)) { const auto Three = D->GetTriangleVertices(Tri); FVector Met, N; if (!bHid && FMath::SegmentTriangleIntersection(Eye, Eye + Way * 0.995, FVector(At[Three[0]]), FVector(At[Three[1]]), FVector(At[Three[2]]), Met, N)) { bHid = true; By = Slots[G].ToString() + TEXT(" at ") + Met.ToCompactString(); } } }
			if (bHid) { ++Hidden; AddError(FString::Printf(TEXT("%s at %.2f, %.2f is behind %s"), UConsoleScreens::Places()[i].Slot, U, V, *By)); }
		} }
	}
	TestTrue(*FString::Printf(TEXT("All that was looked at is in sight (%d of %d not)"), Hidden, Looks), Hidden == 0 && Looks == 66);
#endif
	UConsoleScreens* None = NewObject<UConsoleScreens>(); if (!FApp::CanEverRender()) { TestNull(TEXT("Where nothing can be drawn they stay as they are painted"), None->GlassOf(TEXT("Helm"))); } TestNull(TEXT("The keys are not one of them"), None->GlassOf(TEXT("B16CHelm")));
	return true;
}

/** From the captain's chair: what is behind is not drawn, what is before is drawn often enough, and never more than two in a frame. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkConsolesDueTest, "Slonk.Consoles.Due", SLONK_TEST_FLAGS)
bool FSlonkConsolesDueTest::RunTest(const FString& Parameters)
{
	const FTransform Bridge(FRotator(12.f, 140.f, -7.f), FVector(4.0e9, -2.0e9, 7.0e8)); const FVector Chair(-130.0, 0.0, 165.0); const TConstArrayView<UConsoleScreens::FPlace> All = UConsoleScreens::Places();
	for (const float Yaw : { 0.f, 50.f, -50.f, 180.f })
	{
		for (const double Dt : { 1.0 / 30.0, 1.0 / 60.0, 1.0 / 144.0 })
		{
			const FVector Eye = Bridge.TransformPosition(Chair), Look = Bridge.TransformVectorNoScale(FRotator(0.f, Yaw, 0.f).Vector()); TArray<double> Since; Since.Init(1.0e9, All.Num()); TArray<int32> Times; Times.SetNumZeroed(All.Num()); TArray<double> Longest; Longest.SetNumZeroed(All.Num()); TArray<TPair<int32, double>> Late; double T = 0.0; int32 Sum = 0;
			for (; T < 10.0; T += Dt) { for (double& S : Since) { S += Dt; } UConsoleScreens::Due(Bridge, Eye, Look, UConsoleScreens::HalfOf(92.0, 16.0 / 9.0), Since, Late); for (int32 i = 0; i < FMath::Min(Late.Num(), UConsoleScreens::AtOnce); ++i) { const int32 k = Late[i].Key; if (T > 1.0) { Longest[k] = FMath::Max(Longest[k], Since[k]); } Since[k] = 0.0; ++Times[k]; ++Sum; } }
			for (int32 i = 0; i < All.Num(); ++i)
			{
				const double Off = FMath::RadiansToDegrees(FMath::Acos(FVector::DotProduct((All[i].At - Chair).GetSafeNormal(), FRotator(0.f, Yaw, 0.f).Vector()))); const FString On = FString::Printf(TEXT("Looking %.0f, %.0f frames a second, %s %.0f degrees off: %d times in ten seconds"), Yaw, 1.0 / Dt, All[i].Slot, Off, Times[i]);
				if (Off < 50.0) { TestTrue(*(On + FString::Printf(TEXT(", at most %.2f s apart"), Longest[i])), Times[i] >= 45 && Longest[i] < 0.25); } else if (Off > 100.0) { TestEqual(*On, Times[i], 0); } TestTrue(*(On + TEXT(" is not too often")), Times[i] <= 310);
			}
			AddInfo(FString::Printf(TEXT("Looking %.0f at %.0f frames a second: %.1f drawn a second"), Yaw, 1.0 / Dt, Sum / 10.0));
		}
	}
	// Under way, turning, and across her own nose: the eye that the ship has in a frame is that of the frame before, and the same consoles are due as at rest.
	for (const double Speed : { 0.0, 7.8e5, 3.0e9 }) { for (const float Yaw : { 0.f, 90.f, 180.f })
	{
		UConsoleScreens* C = NewObject<UConsoleScreens>(); TArray<double> Since; Since.Init(1.0e9, All.Num()); TArray<TPair<int32, double>> Late; TSet<int32> Rest, Way; UConsoleScreens::Due(Bridge, Bridge.TransformPosition(Chair), Bridge.TransformVectorNoScale(FRotator(0.f, Yaw, 0.f).Vector()), 0.9, Since, Late); for (const TPair<int32, double>& L : Late) { Rest.Add(L.Key); }
		FTransform Was = Bridge; int32 Wrong = 0; for (uint64 f = 1; f <= 60; ++f)
		{
			const FTransform Now(FRotator(12.f, 140.f + 0.4f * f, -7.f), Bridge.GetLocation() + Bridge.TransformVectorNoScale(FVector(0.3, 0.9, 0.3).GetSafeNormal()) * Speed * (f / 60.0)); C->Choose(Now, 1000 + f, Was.TransformPosition(Chair), Was.TransformVectorNoScale(FRotator(0.f, Yaw, 0.f).Vector()), 0.9, Since, Late); if (f > 1) { Way.Reset(); for (const TPair<int32, double>& L : Late) { Way.Add(L.Key); } Wrong += Way.Num() != Rest.Num() || Way.Difference(Rest).Num() ? 1 : 0; } Was = Now;
		}
		TestTrue(*FString::Printf(TEXT("Looking %.0f at %.1f km/s: the %d that are due at rest are due in every frame (not in %d)"), Yaw, Speed / 1.0e5, Rest.Num(), Wrong), Rest.Num() > 2 && Rest.Num() < All.Num() && Wrong == 0);
		// (And after a while away from the bridge it is where it is.)
		TestTrue(TEXT("Come back to it, the bridge is where it is"), C->Stood(Bridge, 5000).Equals(Bridge));
	} }
	// How far a view reaches: into the corners of a window of 16 to 9, and further in a broad one.
	TestTrue(TEXT("The corners of a view"), FMath::IsNearlyEqual(FMath::RadiansToDegrees(UConsoleScreens::HalfOf(90.0, 16.0 / 9.0)), 48.9, 0.2) && UConsoleScreens::HalfOf(90.0, 32.0 / 9.0) > UConsoleScreens::HalfOf(90.0, 16.0 / 9.0) + 0.2 && UConsoleScreens::HalfOf(90.0, 1.0) > UConsoleScreens::HalfOf(90.0, 16.0 / 9.0));
	return true;
}

/** What the captain has on their own display and on the main viewer: chosen by a click and by an order, read by leaning to it, and nothing there taken for what is behind it. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkConsolesChosenTest, "Slonk.Consoles.Chosen", SLONK_TEST_FLAGS)
bool FSlonkConsolesChosenTest::RunTest(const FString& Parameters)
{
	using SlonkOrders::FOrder;
	// Where one goes that is put on the main viewer with no side said.
	{
		FBridgeDisplays D; TestTrue(TEXT("The captain has the scope, and the view ahead is clear"), D.Mine == EBridgePanel::Scope && !D.IsViewerUp()); D.PutOnViewer(EBridgePanel::Map); TestTrue(TEXT("The first goes to starboard"), !D.Viewer[0] && D.Viewer[1] == EBridgePanel::Map); D.PutOnViewer(EBridgePanel::Comms); TestTrue(TEXT("and another takes its place"), !D.Viewer[0] && D.Viewer[1] == EBridgePanel::Comms);
		D.PutOnViewer(EBridgePanel::Power, 0); TestTrue(TEXT("Two at once"), D.Viewer[0] == EBridgePanel::Power && D.Viewer[1] == EBridgePanel::Comms); D.PutOnViewer(EBridgePanel::Helm); TestTrue(TEXT("The one put up last makes room"), D.Viewer[0] == EBridgePanel::Helm && D.Viewer[1] == EBridgePanel::Comms);
		D.ClearViewer(0); D.PutOnViewer(EBridgePanel::Ship); TestTrue(TEXT("With that side cleared the one that is there makes room"), !D.Viewer[0] && D.Viewer[1] == EBridgePanel::Ship); D.ClearViewer(); TestFalse(TEXT("All of it cleared"), D.IsViewerUp());
	}
	const ELcarsMotion Moves = Lcars::GetMotion(); ON_SCOPE_EXIT { Lcars::SetMotion(Moves); }; Lcars::SetMotion(ELcarsMotion::Full);
	FHelmStage M(TEXT("SlonkChosen"), 1.f); AStarshipPawn& Us = *M.Us; AStarshipHUD& H = *M.Hud; AStarshipPlayerController& PC = *M.Captain; Us.BridgeInterior->Build(); AStarshipHUD::FViewNow V; H.ViewForTest = V;
	// (Far out, and turned any way: where she is makes no odds to what is where on her bridge.)
	Us.SetActorLocationAndRotation(FVector(4.0e9, -2.0e9, 7.0e8), FRotator(20.0, 130.0, -35.0)); if (!TestTrue(TEXT("Her bridge has them"), Us.HasDisplays())) { return false; } UConsoleScreens& C = *Us.BridgeInterior->GetDisplays();
	FVector2D Window(1920.0, 1080.0);
	auto Turn = [&](float Seconds)
	{
		V.Size = Window; H.ViewForTest = V; for (float T = 0.f; T < Seconds; T += 1.f / 30.f) { Us.CamerasForTest(1.f / 30.f); } const UCameraComponent* Cam = Us.GetActiveCamera(); FMinimalViewInfo Seen; Seen.FOV = Cam->FieldOfView; Seen.AspectRatio = Cam->AspectRatio;
		V.Eye = Cam->GetComponentLocation(); V.Look = Cam->GetComponentRotation(); V.Focal = AStarshipHUD::FocalFor(Seen, (int32)AspectRatio_MaintainYFOV, V.Size); H.ViewForTest = V;
	};
	auto Index = [](EConsole What) { return UConsoleScreens::Places().IndexOfByPredicate([What](const UConsoleScreens::FPlace& P) { return P.What == What; }); };
	// Where a place of one of them is in the window.
	auto Px = [&](EConsole What, FVector2f On) { TArray<FVector> At; Us.GlassInView(At); int32 k = 0; for (int32 i = 0; i < Index(What); ++i) { FVector A, B, D; k += UConsoleScreens::IsUp(Us, i) && UConsoleScreens::FaceOf(i, A, B, D) ? 4 : 0; } if (!At.IsValidIndex(k + 3)) { return FVector2D(-1.0); } const FVector Is = At[k] + (At[k + 1] - At[k]) * On.X + (At[k + 2] - At[k]) * On.Y; return V.Size * 0.5 + FVector2D(Is.Y, -Is.Z) * (V.Focal / Is.X); };
	auto Is = [&](const TCHAR* What, EConsole Which, FVector2f On) { FVector2f Got(-1.f); const FVector2D At = Px(Which, On); const int32 k = H.GlassAt(At, Got); TestTrue(*FString::Printf(TEXT("%s: at %.0f, %.0f is %s at %.2f, %.2f (got %d at %.2f, %.2f)"), What, At.X, At.Y, SlonkConsole::Name(Which), On.X, On.Y, k, Got.X, Got.Y), k == Index(Which) && FVector2f::Distance(Got, On) < 0.01f); };
	// From outside there is no glass to be clicked.
	Us.SetCameraMode(EStarshipCameraMode::Chase); Turn(0.1f); { TArray<FVector> At; Us.GlassInView(At); FVector2f On; TestTrue(TEXT("Seen from outside she has no displays"), At.Num() == 0 && H.GlassAt(V.Size * 0.5, On) == INDEX_NONE && !Us.SitsOnBridge()); Us.LeanTo(EBridgeLean::Mine); TestTrue(TEXT("and nobody leans to them"), Us.Leans() == EBridgeLean::Back); }
	Us.SetCameraMode(EStarshipCameraMode::Bridge); Turn(0.1f); TestTrue(TEXT("In the chair"), Us.SitsOnBridge()); for (const FVector2f On : { FVector2f(0.5f, 0.5f), FVector2f(0.05f, 0.05f), FVector2f(0.95f, 0.9f) }) { Is(TEXT("From the chair"), EConsole::Plot, On); }
	{ FVector2f On; TestTrue(TEXT("The clear main viewer is the view ahead"), H.GlassAt(V.Size * 0.5, On) == INDEX_NONE); } Us.AddLookInput(-14.f, -9.f); Us.SetFreeLook(true); Turn(0.1f); Is(TEXT("Looking round"), EConsole::Plot, FVector2f(0.3f, 0.7f)); Us.AddLookInput(14.f, 9.f); Us.SetFreeLook(false); Turn(0.1f);
	// A click on the captain's leans them to it, and chooses nothing, wherever on it that was; then it is before them, all of it.
	auto Settled = [&](const TCHAR* What, TConstArrayView<EConsole> All, double Least) { FBox2D B(ForceInit); for (const EConsole W : All) { for (const FVector2f On : { FVector2f(0.f, 0.f), FVector2f(1.f, 0.f), FVector2f(0.f, 1.f), FVector2f(1.f, 1.f) }) { B += Px(W, On); } } const FVector2D Mid = B.GetCenter() - V.Size * 0.5; TestTrue(*FString::Printf(TEXT("%s: it fills %.2f of the breadth and %.2f of the height, %.0f and %.0f from the middle"), What, B.GetSize().X / V.Size.X, B.GetSize().Y / V.Size.Y, Mid.X, Mid.Y), B.GetSize().X / V.Size.X > Least && B.Min.X > 0.0 && B.Min.Y > 0.0 && B.Max.X < V.Size.X && B.Max.Y < V.Size.Y && FMath::Abs(Mid.X) < 40.0 && FMath::Abs(Mid.Y) < 60.0); };
	const EBridgePanel Had = Us.Displays.Mine; PC.PickAt(Px(EConsole::Plot, FVector2f(0.1f, 0.03f))); TestTrue(TEXT("The captain leans to it"), Us.Leans() == EBridgeLean::Mine && Us.Displays.Mine == Had && !Us.IsComingAbout()); const double From = V.Focal; Turn(0.1f); TestTrue(TEXT("not at once"), V.Focal > From * 1.05 && V.Focal < From * 3.0); Turn(1.5f); Settled(TEXT("Leaned to the captain's display"), { EConsole::Plot }, 0.45); Is(TEXT("Leaned to it"), EConsole::Plot, FVector2f(0.2f, 0.6f));
	// Its keys, by what stands on them; and what is on the panel itself.
	auto Find = [&](EConsole What, TFunctionRef<bool(const FCornerCell&)> Its) -> TOptional<FVector2f>
	{
		FCornerPlaces Rows; FConsoleSheet S; SlonkConsole::Compose(Us, What, Rows, S);
		for (const FConsoleSheet::FPart& P : S.Parts) { if (!P.Cells) { continue; } FOkudaInk Pen(3.f, 1.0); P.Draw(Pen); for (const FOkudaInk::FSpot& Spot : Pen.Spots) { if (P.Cells->IsValidIndex(Spot.Which) && Its((*P.Cells)[Spot.Which])) { return (P.At + Spot.Middle() * P.Scale) / S.Size; } } } return {};
	};
	auto Click = [&](const TCHAR* What, EConsole Where, TFunctionRef<bool(const FCornerCell&)> Its) { const TOptional<FVector2f> On = Find(Where, Its); if (!TestTrue(*FString::Printf(TEXT("%s is there"), What), On.IsSet())) { return; } const TOptional<FCornerCell> Cell = C.TouchAt(Us, Index(Where), *On); TestTrue(*FString::Printf(TEXT("%s is what is touched there"), What), Cell && Its(*Cell)); PC.PickAt(Px(Where, *On)); };
	for (int32 p = (int32)EBridgePanel::Count - 1; p >= 0; --p) { Click(SlonkPanels::Name((EBridgePanel)p), EConsole::Plot, [p](const FCornerCell& X) { return X.Order.Is(TEXT("panel.mine")) && X.Order.A == p; }); TestTrue(*FString::Printf(TEXT("%s is on the captain's display, and they lean to it still"), SlonkPanels::Name((EBridgePanel)p)), Us.Displays.Mine == (EBridgePanel)p && Us.Leans() == EBridgeLean::Mine); }
	Us.Displays.Mine = EBridgePanel::Tactical; Click(TEXT("Red alert"), EConsole::Plot, [](const FCornerCell& X) { return X.Order.Is(TEXT("alert.red")); }); TestTrue(TEXT("Red alert"), Us.Systems->GetAlert() == EAlertState::Red);
	auto ToViewer = [](const FCornerCell& X) { return X.Order.Is(TEXT("panel.viewer")); }; auto Clear = [](const FCornerCell& X) { return X.Order.Is(TEXT("viewer.clear")); };
	Click(TEXT("To the main viewer"), EConsole::Plot, ToViewer); TestTrue(TEXT("It is on both"), Us.Displays.Viewer[1] == EBridgePanel::Tactical && Us.Displays.Mine == EBridgePanel::Tactical && !Us.Displays.Viewer[0]); Click(TEXT("Clear"), EConsole::Plot, Clear); TestTrue(TEXT("and off it"), !Us.Displays.IsViewerUp()); const int32 Told = Us.Systems->GetLog().Num(); Click(TEXT("Clear, with nothing there"), EConsole::Plot, Clear); TestTrue(TEXT("does nothing, and nobody says anything"), Us.Systems->GetLog().Num() == Told && Us.Leans() == EBridgeLean::Mine);
	// A second goes beside the first, a third in the place of the last; and what is up there is taken down by the same key.
	for (const EBridgePanel P : { EBridgePanel::Tactical, EBridgePanel::Map, EBridgePanel::Power }) { Us.Displays.Mine = P; Click(TEXT("To the main viewer"), EConsole::Plot, ToViewer); } TestTrue(TEXT("Two of the three"), Us.Displays.Viewer[1] == EBridgePanel::Tactical && Us.Displays.Viewer[0] == EBridgePanel::Power); Us.Displays.Mine = EBridgePanel::Tactical; TestFalse(TEXT("Nothing is put up twice"), Find(EConsole::Plot, ToViewer).IsSet());
	Click(TEXT("Off the main viewer"), EConsole::Plot, [](const FCornerCell& X) { return X.Order.Is(TEXT("viewer.clear")) && X.Order.B == 2.0; }); TestTrue(TEXT("That one, and not the other"), !Us.Displays.Viewer[1] && Us.Displays.Viewer[0] == EBridgePanel::Power); Us.Displays.ClearViewer(INDEX_NONE);
	// The flight display is out of the way as long as there is something to be read; the view ahead has it, looked at closely or not.
	TestFalse(TEXT("Nothing of the flight display stands before it"), H.ShowsFlight());
	// Next to what there is to click, a hair off a key, nothing comes of it; next to the display the captain sits back, and that is no heading for the helm.
	Us.Displays.Mine = EBridgePanel::Power; { const FVector2f Bare(0.99f, 0.995f); TestFalse(TEXT("There is nothing there"), C.TouchAt(Us, Index(EConsole::Plot), Bare).IsSet()); PC.PickAt(Px(EConsole::Plot, Bare)); } TestTrue(TEXT("Nothing comes of a miss"), Us.Leans() == EBridgeLean::Mine && Us.Displays.Mine == EBridgePanel::Power); PC.PickAt(FVector2D(60.0, 540.0)); TestTrue(TEXT("The captain sits back"), Us.Leans() == EBridgeLean::Back && H.ShowsFlight()); Us.LeanTo(EBridgeLean::Viewer); TestTrue(TEXT("A clear main viewer is the view ahead"), H.ShowsFlight()); Us.LeanTo(EBridgeLean::Back); Turn(1.5f); TestTrue(TEXT("as they sat"), FMath::IsNearlyEqual(V.Focal, From, 1.0));
	Us.LeanTo(EBridgeLean::Mine); Turn(1.5f); PC.PickAt(FVector2D(60.0, 540.0)); TestTrue(TEXT("Beside it as well, and she does not turn"), Us.Leans() == EBridgeLean::Back && !Us.IsComingAbout()); Turn(1.5f);
	// Through the main viewer a click is a heading, as in any other view; on the ceiling it is none.
	PC.PickAt(FVector2D(960.0, 120.0)); TestFalse(TEXT("Nobody steers for the ceiling"), Us.IsComingAbout()); PC.PickAt(FVector2D(900.0, 500.0)); TestTrue(TEXT("Out there she turns"), Us.IsComingAbout()); Us.BelayComeAbout();
	// The main viewer: each half where it is, and leaned to as it is filled.
	Us.Displays.PutOnViewer(EBridgePanel::Tactical); Turn(0.1f); Is(TEXT("From the chair"), EConsole::ViewerStarboard, FVector2f(0.5f, 0.5f)); { FVector2f On; TestTrue(TEXT("The other half is the view ahead still"), H.GlassAt(FVector2D(960.0 - 120.0, 540.0), On) == INDEX_NONE); } PC.PickAt(Px(EConsole::ViewerStarboard, FVector2f(0.5f, 0.5f))); TestTrue(TEXT("The captain leans to the main viewer"), Us.Leans() == EBridgeLean::Viewer); Turn(1.5f); Settled(TEXT("One half"), { EConsole::ViewerStarboard }, 0.5);
	Us.Displays.PutOnViewer(EBridgePanel::Scope, 0); Turn(1.5f); Settled(TEXT("Both halves"), { EConsole::ViewerPort, EConsole::ViewerStarboard }, 0.75); Is(TEXT("Leaned to both"), EConsole::ViewerPort, FVector2f(0.9f, 0.2f)); Is(TEXT("Leaned to both"), EConsole::ViewerStarboard, FVector2f(0.1f, 0.9f)); Click(TEXT("Yellow alert"), EConsole::ViewerStarboard, [](const FCornerCell& X) { return X.Order.Is(TEXT("alert.yellow")); }); TestTrue(TEXT("Yellow alert"), Us.Systems->GetAlert() == EAlertState::Yellow);
	// (Of the scope what is beside it is not there to be clicked either, though it is on the drawing that it is cut from.)
	{ int32 N = 0; for (int32 i = 0; i < 20; ++i) { for (int32 j = 0; j < 20; ++j) { const TOptional<FCornerCell> X = C.TouchAt(Us, Index(EConsole::ViewerPort), FVector2f((i + 0.5f) / 20.f, (j + 0.5f) / 20.f)); N += X && X->Order.Id.ToString().StartsWith(TEXT("alert.")) ? 1 : 0; } } TestEqual(TEXT("No alert is to be had from the scope"), N, 0); }
	// Taking the stick, going to another view, or getting up, is sitting back.
	PC.PointerPress(EKeys::RightMouseButton, FVector2D(960.0, 300.0)); TestTrue(TEXT("Who takes the stick sits back"), Us.Leans() == EBridgeLean::Back); PC.PointerLetGo(); Us.LeanTo(EBridgeLean::Viewer); Us.SetCameraMode(EStarshipCameraMode::Chase); Us.SetCameraMode(EStarshipCameraMode::Bridge); TestTrue(TEXT("and who has been away"), Us.Leans() == EBridgeLean::Back); Turn(0.04f); TestTrue(TEXT("at once"), FMath::IsNearlyEqual(V.Focal, From, 1.0));
	// The same by order; and from outside it is told.
	auto Give = [&](const FOrder& O) { return SlonkOrders::Give(Us, O); }; auto Said = [&](const TCHAR* What) { const TArray<FBridgeLogEntry>& L = Us.Systems->GetLog(); return L.Num() > 0 && L.Last().Text.Contains(What); };
	TestTrue(TEXT("Let me see the main viewer"), Give(FOrder(TEXT("look.viewer"))) && Us.Leans() == EBridgeLean::Viewer); TestTrue(TEXT("One side cleared, the other is still looked at"), Give(FOrder(TEXT("viewer.clear"), nullptr, 0.0, 1.0)) && !Us.Displays.Viewer[0] && Us.Displays.Viewer[1].IsSet() && Us.Leans() == EBridgeLean::Viewer); TestTrue(TEXT("There is nothing to port to be cleared"), !Give(FOrder(TEXT("viewer.clear"), nullptr, 0.0, 1.0)) && Said(TEXT("nothing on that side")));
	TestTrue(TEXT("The view ahead"), Give(FOrder(TEXT("view.reset"))) && !Us.Displays.IsViewerUp() && Us.Leans() == EBridgeLean::Back && Us.GetCameraMode() == EStarshipCameraMode::Bridge); TestTrue(TEXT("and once more it is the ship from behind"), Give(FOrder(TEXT("view.reset"))) && Us.GetCameraMode() == EStarshipCameraMode::Chase);
	TestTrue(TEXT("From outside, on screen is the corner display"), Give(FOrder(TEXT("panel.screen"), nullptr, (double)EBridgePanel::Power)) && H.GetCorner().Now() == ECornerTab::Systems && !Us.Displays.IsViewerUp()); TestTrue(TEXT("The captain's own is told"), Give(FOrder(TEXT("panel.mine"), nullptr, (double)EBridgePanel::Map)) && Us.Displays.Mine == EBridgePanel::Map && Said(TEXT("Map is on your display"))); TestTrue(TEXT("and the main viewer's"), Give(FOrder(TEXT("panel.viewer"), nullptr, (double)EBridgePanel::Helm, 1.0)) && Us.Displays.Viewer[0] == EBridgePanel::Helm && Said(TEXT("Helm is on the port side of the main viewer")));
	TestTrue(TEXT("Let me see my display, from outside"), Give(FOrder(TEXT("look.mine"))) && Us.GetCameraMode() == EStarshipCameraMode::Bridge && Us.Leans() == EBridgeLean::Mine); { const int32 Lines = Us.Systems->GetLog().Num(); TestTrue(TEXT("On the bridge, on screen is the main viewer"), Give(FOrder(TEXT("panel.screen"), nullptr, (double)EBridgePanel::Comms)) && Us.Displays.Viewer[0] == EBridgePanel::Comms && Us.Systems->GetLog().Num() == Lines); }
	// Over a world: it is behind all that is beside the display, and it is no more to be clicked through the deck than through the back wall.
	{
		APlanetBody* World = M.World->SpawnActor<APlanetBody>(FVector::ZeroVector, FRotator::ZeroRotator); World->RadiusKm = 6000.f; World->PlanetName = TEXT("Selene"); const double R = World->GetRadiusCm(), Far = R + 3.0e7; World->SetActorLocation(Us.GetActorLocation() - Us.GetActorUpVector() * Far); H.GetNavObjects(true);
		auto Before = [&](const FVector2D& At) { return FMath::Acos(FVector::DotProduct(H.WayAt(At), (World->GetActorLocation() - V.Eye).GetSafeNormal())) < FMath::Asin(R / FVector::Dist(World->GetActorLocation(), V.Eye)); };
		Us.Displays.ClearViewer(); Us.Displays.Mine = EBridgePanel::Map; Us.LeanTo(EBridgeLean::Mine); Turn(2.f); const FVector2D Beside(60.0, 540.0); TestTrue(TEXT("The world is that way"), Before(Beside)); TestNull(TEXT("and is not met through the deck"), H.ThingAt(Beside)); PC.PickAt(Beside); TestTrue(TEXT("The captain sits back with a world under them"), Us.Leans() == EBridgeLean::Back);
		Turn(2.f); const FVector2D Deck(300.0, 1070.0); TestTrue(TEXT("From the chair it is under the deck"), Before(Deck)); TestNull(TEXT("and not met there either"), H.ThingAt(Deck));
		// On the map it can be clicked, as in the corner.
		Us.LeanTo(EBridgeLean::Mine); Turn(2.f); Click(TEXT("The world on the map"), EConsole::Plot, [World](const FCornerCell& X) { return X.Thing == World; }); TestTrue(TEXT("It is read still"), Us.Leans() == EBridgeLean::Mine); World->Destroy(); H.GetNavObjects(true);
	}
	// On the scope the one that matters is over whoever is beside her, and it is she who is clicked.
	{
		const FVector Here = Us.GetActorLocation() / 1.0e5; AProceduralStarship* Foe = M.Add(EStarshipClass::D7, TEXT("Kor"), Here + FVector(40.0, 0.0, 0.0)); AProceduralStarship* Other = M.Add(EStarshipClass::Freighter, TEXT("Beside"), Here + FVector(41.0, 0.2, 0.0)); H.GetNavObjects(true); auto Has = [&Us](const AActor* A) { return UContactWatchComponent::Has(&Us, A); }; for (int32 i = 0; i < 400 && !(Has(Foe) && Has(Other)); ++i) { Us.Watch->TickComponent(0.05f, LEVELTICK_All, nullptr); }
		auto Whose = [](const FCornerCell& X) -> const AActor* { return X.Thing.IsValid() ? X.Thing.Get() : X.Order.Of.Get(); };
		for (AProceduralStarship* Locked : { Foe, Other })
		{
			const AProceduralStarship* Beside = Locked == Foe ? Other : Foe; Us.Weapons->LockedTarget = Locked; Us.Displays.Mine = EBridgePanel::Scope; Us.LeanTo(EBridgeLean::Mine); Turn(2.f); int32 Hers = 0, Theirs = 0;
			TestTrue(TEXT("Both are on the scope"), Find(EConsole::Plot, [&](const FCornerCell& X) { return Whose(X) == Locked; }).IsSet() && Find(EConsole::Plot, [&](const FCornerCell& X) { return Whose(X) == Beside; }).IsSet());
			for (float U = 0.02f; U < 1.f; U += 0.01f) { for (float W = 0.2f; W < 1.f; W += 0.01f) { if (const TOptional<FCornerCell> X = C.TouchAt(Us, Index(EConsole::Plot), FVector2f(U, W))) { Hers += Whose(*X) == Locked ? 1 : 0; Theirs += Whose(*X) == Beside ? 1 : 0; } } }
			TestTrue(*FString::Printf(TEXT("%s is met on the scope (%d), and the other only beside her (%d)"), *Locked->VesselName, Hers, Theirs), Hers > 20 && Theirs * 4 < Hers);
		}
		Us.Weapons->LockedTarget = nullptr; Foe->Destroy(); M.Ships.Remove(Foe); Other->Destroy(); M.Ships.Remove(Other); H.GetNavObjects(true); Us.LeanTo(EBridgeLean::Back); Turn(2.f);
	}
	// Looked down from there, the captain does not stand on their head.
	Us.AddLookInput(0.f, -80.f); Us.SetFreeLook(true); Turn(0.1f); TestTrue(TEXT("The right way up"), Us.GetActiveCamera()->GetRelativeRotation().Pitch > -89.0 && Us.GetActiveCamera()->GetRelativeTransform().TransformVectorNoScale(FVector::UpVector).Z > 0.0); Us.AddLookInput(0.f, 80.f); Us.SetFreeLook(false); Turn(1.f);
	// In windows of other shapes all of it is there to be read.
	Us.Displays.PutOnViewer(EBridgePanel::Tactical, 0); Us.Displays.PutOnViewer(EBridgePanel::Map, 1);
	for (const FVector2D& Its : { FVector2D(1280.0, 960.0), FVector2D(1280.0, 1024.0), FVector2D(1920.0, 1200.0), FVector2D(1080.0, 1920.0), FVector2D(2560.0, 1080.0), FVector2D(3840.0, 1080.0) })
	{
		Window = Its; for (const EBridgeLean To : { EBridgeLean::Mine, EBridgeLean::Viewer })
		{
			Us.LeanTo(To); Turn(3.f); FBox2D B(ForceInit); for (const EConsole W : { EConsole::Plot, EConsole::ViewerPort, EConsole::ViewerStarboard }) { if (UConsoleScreens::LeanOf(Index(W)) == To) { for (const FVector2f On : { FVector2f(0.f, 0.f), FVector2f(1.f, 0.f), FVector2f(0.f, 1.f), FVector2f(1.f, 1.f) }) { B += Px(W, On); } } }
			TestTrue(*FString::Printf(TEXT("In %.0f by %.0f it is from %.0f, %.0f to %.0f, %.0f"), Its.X, Its.Y, B.Min.X, B.Min.Y, B.Max.X, B.Max.Y), B.Min.X >= 0.0 && B.Min.Y >= 0.0 && B.Max.X <= Its.X && B.Max.Y <= Its.Y && FMath::Max(B.GetSize().X / Its.X, B.GetSize().Y / Its.Y) > 0.55);   // (as in a window of 16 to 9, where the captain's own has 0.57 of the height)
		}
	}
	Window = FVector2D(1920.0, 1080.0); Us.Displays.ClearViewer(); Us.LeanTo(EBridgeLean::Back); Turn(1.f);
	// One taken down: on the side that was named, or wherever it is. And "that" is what is there by then.
	{
		auto Hear = [&](const TCHAR* What) { TArray<FOrder> All; SlonkOrders::ReadAll(Us, What, All); for (const FOrder& O : All) { Give(O); } return All.Num(); }; using EP = EBridgePanel;
		Us.Displays.PutOnViewer(EP::Map, 0); Us.Displays.PutOnViewer(EP::Map, 1); Hear(TEXT("Take the map off the port side of the main viewer")); TestTrue(TEXT("The one to port"), !Us.Displays.Viewer[0] && Us.Displays.Viewer[1] == EP::Map); Hear(TEXT("Take the map off the port side of the main viewer")); TestTrue(TEXT("It is not there, and the other stays"), Us.Displays.Viewer[1] == EP::Map && Said(TEXT("isn't on the port side")));
		Us.Displays.PutOnViewer(EP::Map, 0); Hear(TEXT("Take the map off the main viewer")); TestFalse(TEXT("Both of them"), Us.Displays.IsViewerUp()); Us.Displays.Mine = EP::Power; TestEqual(TEXT("Two orders in a breath"), Hear(TEXT("Tactical on my display and put that on the main viewer")), 2); TestTrue(TEXT("What was asked for just before"), Us.Displays.Mine == EP::Tactical && Us.Displays.Viewer[1] == EP::Tactical); Us.Displays.ClearViewer();
	}
	// On the map it is the nearest that is met, and of two in one place the bigger, whichever was drawn first. Everywhere else what was drawn last is over the rest.
	{
		FOkudaInk Pen; auto At = [&Pen](float X) { const FOkudaInk::FSpot* S = Pen.SpotAt(FVector2f(X, 10.f)); return S ? S->Which : INDEX_NONE; };
		Pen.TouchNear(4, FVector2f(10.05f, 10.f), 8.f, 1.5f); Pen.TouchNear(0, FVector2f(10.f, 10.f), 8.f, 3.4f); Pen.TouchNear(1, FVector2f(10.1f, 10.f), 8.f, 2.2f); Pen.TouchNear(2, FVector2f(11.5f, 10.f), 8.f, 2.2f); TestTrue(TEXT("The nearest"), At(10.f) == 0 && At(10.2f) == 0 && At(7.f) == 0 && At(11.5f) == 2 && At(13.f) == 2 && At(30.f) == INDEX_NONE);
		Pen.Touch(3, 8.f, 8.f, 2.5f, 4.f); TestTrue(TEXT("A key over them is over them"), At(10.f) == 3 && At(11.5f) == 2); Pen.Touch(5, FVector2f(40.f, 10.f), 0.f, 9.f); Pen.Touch(6, FVector2f(41.f, 10.f), 0.f, 9.f); TestTrue(TEXT("On a scope whoever was drawn last"), At(40.f) == 6 && At(41.f) == 6 && At(31.5f) == 5);
	}
	// With the panels' motion off there is no leaning on the way.
	Us.LeanTo(EBridgeLean::Back); Turn(2.f); Lcars::SetMotion(ELcarsMotion::Off); Us.LeanTo(EBridgeLean::Mine); Turn(0.03f); Settled(TEXT("With the motion off, at once"), { EConsole::Plot }, 0.45);
	// The other bridges have no such displays.
	Us.BridgeInterior->SetStyle(EBridgeStyle::Original); Turn(0.1f); TestTrue(TEXT("The old bridge has none"), !Us.HasDisplays() && Us.Leans() == EBridgeLean::Back); TestTrue(TEXT("and says so"), !Give(FOrder(TEXT("panel.mine"))) && Said(TEXT("dark")));
	return true;
}

#endif
