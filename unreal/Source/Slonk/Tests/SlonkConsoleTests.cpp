// Slonk - tests of the bridge's consoles: what stands on their glass, where the glass is, and how often it is drawn.
#include "SlonkHelmStage.h"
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
	static TArray<FOnGlass> Words(AStarshipPawn& Us, EConsole Which, FCornerPlaces& Rows, int32& Off)
	{
		FConsoleSheet Sheet; SlonkConsole::Compose(Us, Which, Rows, Sheet); const UConsoleScreens::FPlace* Its = UConsoleScreens::Places().FindByPredicate([Which](const UConsoleScreens::FPlace& P) { return P.What == Which; }); const float To = Its ? Its->Pixels.X / Sheet.Size.X : 2.f; TArray<FOnGlass> Out; Off = 0;
		for (const FConsoleSheet::FPart& P : Sheet.Parts)
		{
			FOkudaInk Pen(To * P.Scale, 1.0); P.Draw(Pen); for (const FOkudaInk::FPoint& A : Pen.Points) { const FVector2f At = P.At + A.At * P.Scale; Off += At.X < -1.f || At.Y < -1.f || At.X > Sheet.Size.X + 1.f || At.Y > Sheet.Size.Y + 1.f ? 1 : 0; }
			for (const FOkudaInk::FWord& W : Pen.Words) { Out.Add({ W.Text, W.Full, FSlateRect(P.At.X + W.Box.Left * P.Scale, P.At.Y + W.Box.Top * P.Scale, P.At.X + W.Box.Right * P.Scale, P.At.Y + W.Box.Bottom * P.Scale), W.bCut }); }
		}
		return Out;
	}

	/** They are all on the glass, whole, and none is over another. Names of ships may be cut short. */
	static void Whole(FAutomationTestBase& T, AStarshipPawn& Us, const FString& On, const TArray<FString>& Names)
	{
		for (int32 c = 0; c < (int32)EConsole::Count; ++c)
		{
			const EConsole Which = (EConsole)c; FCornerPlaces Rows; int32 Off = 0; const TArray<FOnGlass> All = Words(Us, Which, Rows, Off); const FVector2f Size = SlonkConsole::SizeOf(Which); const FString Its = FString::Printf(TEXT("%s, %s (%d)"), *On, SlonkConsole::Name(Which), c); T.TestTrue(*(Its + TEXT(": it says something")), All.Num() > 0);
			// (Of the tactical display the plot has the scope alone: the rest of it is beyond its edge.)
			const bool bPart = Which == EConsole::Plot; T.TestTrue(*FString::Printf(TEXT("%s: all of it is on the glass (%d corners are not)"), *Its, Off), bPart || Off == 0);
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
		C.Set(); for (ELcarsTypeface Face : { ELcarsTypeface::Lcars, ELcarsTypeface::Condensed, ELcarsTypeface::Standard }) { Lcars::SetTypeface(Face); Whole(*this, Us, FString::Printf(TEXT("%s, %s"), C.Name, Lcars::TypefaceName(Face)), Names); } Lcars::SetTypeface(Was);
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
			if (k) { for (int32 c = 0; c < (int32)EConsole::Count; ++c) { int32 Off = 0; Words(*M.Us, (EConsole)c, Rows[c], Off); } }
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
		const FBox* B = Screens.Find(P.Slot); if (!TestNotNull(*FString::Printf(TEXT("%s is on the bridge"), P.Slot), B)) { continue; } const double Broad = B->GetSize().Z < 30.0 ? B->GetSize().Y : FVector2D(B->GetSize()).Size();   // (the ones in the middle lie back, across the ship)
		TestTrue(*FString::Printf(TEXT("%s is where it is said to be (%.0f cm off), and as broad (%.0f and %.0f)"), P.Slot, FVector::Dist(B->GetCenter(), P.At), Broad, P.Broad), FVector::Dist(B->GetCenter(), P.At) < 3.0 && FMath::Abs(Broad - P.Broad) < 8.0);
	}
	for (const TPair<FString, FBox>& S : Screens) { const bool bKeys = S.Key.EndsWith(TEXT("input")) || S.Key == TEXT("B16CHelm") || S.Key == TEXT("B16CNav"); TestTrue(*FString::Printf(TEXT("%s is drawn, or has keys on it"), *S.Key), bKeys || UConsoleScreens::Places().ContainsByPredicate([&](const UConsoleScreens::FPlace& P) { return S.Key == P.Slot; })); }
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

#endif
