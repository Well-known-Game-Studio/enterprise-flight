// Slonk - tests of the mouse as a pointer, the list of orders that a click opens, and the corner display.
#include "SlonkHelmStage.h"
#include "../ContactWatch.h"
#include "../CornerDisplay.h"
#include "../FlightDisplay.h"
#include "../LcarsTheme.h"
#include "../LcarsWidgets.h"
#include "../PlanetBody.h"
#include "../PointerLayer.h"
#include "../StarshipWeaponsComponent.h"
#include "Blueprint/UserWidget.h"
#include "Components/TextBlock.h"
#include "Input/HittestGrid.h"
#include "Misc/App.h"
#include "Misc/AutomationTest.h"
#include "Rendering/DrawElements.h"
#include "Widgets/SVirtualWindow.h"

#if WITH_DEV_AUTOMATION_TESTS

#ifndef SLONK_TEST_FLAGS
#define SLONK_TEST_FLAGS (EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
#endif

using namespace SlonkTest;

namespace SlonkPointerHelpers
{
	/** One of the display's parts in a window that is nowhere, over the ship of a stage. */
	struct FPart
	{
		TSharedPtr<SVirtualWindow> Window; FHittestGrid Grid; FVector2D Size; double AppWas = FApp::GetCurrentTime(); UOrderWidget* Its = nullptr; ELcarsTypeface FaceWas = Lcars::GetTypeface();
		FPart(FHelmStage& M, UClass* Class, const FVector2D& InSize, ELcarsTypeface Face = ELcarsTypeface::Lcars) : Size(InSize)
		{
			Lcars::SetTypeface(Face); UOrderWidget::StandInShip = M.Us; Its = CreateWidget<UOrderWidget>(M.World, Class); Its->AddToRoot(); Window = SNew(SVirtualWindow).Size(Size); Window->SetContent(Its->TakeWidget());
		}
		~FPart()
		{
			Window->SetContent(SNullWidget::NullWidget); Window.Reset(); static_cast<UVisual*>(Its)->ReleaseSlateResources(true); Its->RemoveFromRoot(); UOrderWidget::StandInShip = nullptr; FApp::SetCurrentTime(AppWas); Lcars::SetTypeface(FaceWas);
		}
		void Frames(TFunctionRef<void(float)> Each, float Seconds = 0.5f, float Dt = 0.05f)
		{
			for (float T = 0.f; T < Seconds; T += Dt)
			{
				FApp::SetCurrentTime(FApp::GetCurrentTime() + Dt); Each(Dt); const FGeometry Whole = FGeometry::MakeRoot(Size, FSlateLayoutTransform(1.f));
				Window->SlatePrepass(1.f); FSlateWindowElementList Out(Window); Grid.SetHittestArea(FVector2f::ZeroVector, FVector2f(Size)); Grid.Clear();
				Window->Paint(FPaintArgs(nullptr, Grid, FVector2f::ZeroVector, FApp::GetCurrentTime(), Dt), Whole, FSlateRect(FVector2D::ZeroVector, Size), Out, 0, FWidgetStyle(), true);
			}
		}
		static FSlateRect RectOf(const UWidget* W) { return W->GetCachedGeometry().GetLayoutBoundingRect(); }
		/** What the mouse would press at the middle of a button. */
		bool Meets(const UWidget& W) const
		{
			const FSlateRect R = RectOf(&W); const FVector2D At((R.Left + R.Right) * 0.5, (R.Top + R.Bottom) * 0.5); const TSharedPtr<SWidget> Its_ = W.GetCachedWidget();
			for (const FWidgetAndPointer& P : const_cast<FHittestGrid&>(Grid).GetBubblePath(FVector2f(At), 0.f, false, INDEX_NONE)) { if (&P.Widget.Get() == Its_.Get()) { return true; } }
			return false;
		}
		/** And whether anything of it is in the way of the mouse there. */
		bool Clear(const FVector2D& At) const { return const_cast<FHittestGrid&>(Grid).GetBubblePath(FVector2f(At), 0.f, false, INDEX_NONE).Num() <= 1; }
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkPointerPickTest, "Slonk.Pointer.Pick", SLONK_TEST_FLAGS)
bool FSlonkPointerPickTest::RunTest(const FString& Parameters)
{
	FHelmStage M(TEXT("SlonkPointer"), 1.f); AStarshipPawn& Us = *M.Us; AStarshipHUD& H = *M.Hud; AStarshipPlayerController& C = *M.Captain; const FVector2D Mid(960.0, 540.0);
	AProceduralStarship* Haul = M.Add(EStarshipClass::Freighter, TEXT("Long Haul"), FVector(200.0, 40.0, 0.0));
	APlanetBody* World = M.World->SpawnActor<APlanetBody>(FVector(6.0e9, 1.5e9, 0.0), FRotator::ZeroRotator); World->RadiusKm = 6000.f; H.GetNavObjects(true);
	AStarshipHUD::FViewNow V; V.Look = FRotator(10.0, 25.0, 0.0); H.ViewForTest = V;
	// A place in the view and the way it is seen in are one thing told twice.
	for (const FVector2D& Px : { Mid, FVector2D(0.0, 0.0), FVector2D(1900.0, 30.0), FVector2D(300.0, 900.0) }) { FVector2D Back; const bool bSeen = H.SeenAt(H.WayAt(Px) * 1.0e9, Back); TestTrue(*FString::Printf(TEXT("%s and back: %s"), *Px.ToString(), *Back.ToString()), bSeen && FVector2D::Distance(Px, Back) < 0.01); }
	TestTrue(TEXT("The middle is the way we look"), H.WayAt(Mid).Equals(V.Look.Vector(), 1.0e-6)); TestTrue(TEXT("Right in the view is right of us, and up is up"), V.Look.UnrotateVector(H.WayAt(FVector2D(1500.0, 540.0))).Y > 0.1 && V.Look.UnrotateVector(H.WayAt(FVector2D(960.0, 100.0))).Z > 0.1);
	{ FVector2D No; TestFalse(TEXT("What is behind us is nowhere in it"), H.SeenAt(-V.Look.Vector() * 1.0e9, No)); }
	// With nothing drawn, the things themselves: a ship where she is, the world behind her where she is not.
	V.Look = FRotator::ZeroRotator; H.ViewForTest = V; FVector2D AtHaul, AtWorld; H.SeenAt(Haul->GetActorLocation(), AtHaul); H.SeenAt(World->GetActorLocation(), AtWorld);
	TestTrue(TEXT("The ship"), H.ThingAt(AtHaul) == Haul && H.ThingAt(AtHaul + FVector2D(9.0, 0.0)) == Haul); TestTrue(TEXT("The world"), H.ThingAt(AtWorld) == World); TestNull(TEXT("Nothing"), H.ThingAt(FVector2D(960.0, 100.0)));
	// She lies before the world, and is what is meant; behind it she is out of sight.
	const FVector HaulWas = Haul->GetActorLocation(); Haul->SetActorLocation(World->GetActorLocation() * 0.01); { FVector2D P; H.SeenAt(Haul->GetActorLocation(), P); TestTrue(TEXT("The ship before the world"), H.ThingAt(P) == Haul); }
	Haul->SetActorLocation(World->GetActorLocation() * 1.5); { FVector2D P; H.SeenAt(Haul->GetActorLocation(), P); TestTrue(TEXT("The world before the ship"), H.ThingAt(P) == World); } Haul->SetActorLocation(HaulWas);
	// As drawn: the marks and their names, the nearest mark to the pointer.
	{
		AStarshipHUD::FNavMark A{ Haul, FVector2D(500.0, 500.0), 13.0, FBox2D(FVector2D(520.0, 490.0), FVector2D(640.0, 510.0)) }, B{ World, FVector2D(515.0, 500.0), 13.0 };
		H.SetMarksForTest({ A, B }); TestTrue(TEXT("The nearer of two marks"), H.ThingAt(FVector2D(505.0, 500.0)) == Haul && H.ThingAt(FVector2D(512.0, 500.0)) == World); TestTrue(TEXT("By her name"), H.ThingAt(FVector2D(600.0, 505.0)) == Haul); TestNull(TEXT("Beside them"), H.ThingAt(FVector2D(505.0, 540.0)));
		GFrameCounter += 10; TestNull(TEXT("Marks of long ago are none"), H.ThingAt(FVector2D(505.0, 500.0)));
	}

	// The empty view clicked: she turns there. (By the mouse's own road: down and up in one place.)
	const FVector2D Sky(1300.0, 300.0); const FVector Way = H.WayAt(Sky);
	C.PointerPress(EKeys::LeftMouseButton, Sky); TestFalse(TEXT("Not before it is let go"), Us.IsComingAbout()); C.PointerRelease(EKeys::LeftMouseButton, Sky + FVector2D(2.0, 1.0));
	TestTrue(TEXT("She comes about"), Us.IsComingAbout()); TestTrue(TEXT("to where was clicked"), FVector::DotProduct(Us.HeadingFor(), Way) > 0.99999); Us.BelayComeAbout();
	// Dragged, it is no click; and with the wheel or the middle button it is another thing altogether.
	C.PointerPress(EKeys::LeftMouseButton, Sky); C.PointerMove(Sky + FVector2D(30.0, 0.0), FVector2D(30.0, 0.0)); C.PointerRelease(EKeys::LeftMouseButton, Sky); TestFalse(TEXT("A drag is no order"), Us.IsComingAbout());
	C.PointerPress(EKeys::MiddleMouseButton, Sky); TestTrue(TEXT("Held"), C.IsPointerHeld()); C.PointerRelease(EKeys::MiddleMouseButton, Sky); TestFalse(TEXT("and let go: a look round is no order"), Us.IsComingAbout() || C.IsPointerHeld());
	C.PointerPress(EKeys::RightMouseButton, Sky); TestTrue(TEXT("Held to steer"), C.IsPointerHeld()); Us.Weapons->LockedTarget = Haul; C.PointerPress(EKeys::LeftMouseButton, Sky); C.PointerRelease(EKeys::LeftMouseButton, Sky); TestFalse(TEXT("With the right button down the left one is the trigger, and picks nothing"), Us.IsComingAbout());
	C.PointerRelease(EKeys::RightMouseButton, Sky); TestFalse(TEXT("Let go"), C.IsPointerHeld() || Us.IsComingAbout()); Us.Weapons->ClearTarget();
	C.PointerPress(EKeys::RightMouseButton, Sky); C.PointerLetGo(); TestFalse(TEXT("Taken away with the button down: let go as well"), C.IsPointerHeld());
	// The middle button looks round, and none of it goes to the helm, not even when the button is up again before the next frame.
	const FVector2D Was = C.GoneToSteer(); C.PointerPress(EKeys::MiddleMouseButton, Sky); C.PointerMove(Sky, FVector2D(120.0, 40.0)); C.PointerRelease(EKeys::MiddleMouseButton, Sky); TestTrue(TEXT("Looked, and not steered"), C.GoneToLook().Equals(FVector2D(120.0, -40.0)) && C.GoneToSteer().Equals(Was));
	C.PointerPress(EKeys::RightMouseButton, Sky); C.PointerMove(Sky, FVector2D(50.0, 10.0)); C.PointerRelease(EKeys::RightMouseButton, Sky); TestTrue(TEXT("Steered, and not looked"), (C.GoneToSteer() - Was).Equals(FVector2D(50.0, -10.0)) && C.GoneToLook().Equals(FVector2D(120.0, -40.0)));
	// On a thing it is no order to turn; and in a held orbit she is asked about first.
	C.PickAt(AtHaul); TestFalse(TEXT("A click on her turns nobody"), Us.IsComingAbout());
	Us.SetActorLocation(World->GetActorLocation() - FVector(World->GetRadiusCm() * 2.0, 0.0, 0.0)); Us.SetOrbitHold(true); if (TestTrue(TEXT("In orbit"), Us.Movement->bOrbitHold)) { C.PickAt(FVector2D(30.0, 30.0)); TestTrue(TEXT("Not out of an orbit by one click"), Us.Movement->bOrbitHold && !Us.IsComingAbout()); }
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkPointerListTest, "Slonk.Pointer.List", SLONK_TEST_FLAGS)
bool FSlonkPointerListTest::RunTest(const FString& Parameters)
{
	using namespace SlonkPointerHelpers;
	FHelmStage M(TEXT("SlonkPointerList"), 1.f); AStarshipPawn& Us = *M.Us; AProceduralStarship* Haul = M.Add(EStarshipClass::Freighter, TEXT("Long Haul"), FVector(20.0, 0.0, 0.0)); M.Hud->GetNavObjects(true);
	for (const FVector2D& Size : { FVector2D(1920.0, 1080.0), FVector2D(1280.0, 720.0) })
	{
		AStarshipHUD::FViewNow V; V.Size = Size; M.Hud->ViewForTest = V; FPart P(M, UOrderList::StaticClass(), Size); UOrderList* L = CastChecked<UOrderList>(P.Its); auto Run = [&](float Dt) { L->Advance(Dt); }; const FSlateRect Window(0.f, 0.f, Size.X, Size.Y);
		// Wherever the click was, all of it is in the window, and every row can be clicked.
		for (const FVector2D& At : { FVector2D(0.3, 0.3), FVector2D(0.99, 0.02), FVector2D(0.99, 0.99), FVector2D(0.01, 0.98) })
		{
			const TArray<SlonkOrders::FOrder> Can = SlonkOrders::About(Us, Haul); L->Open(Haul, TEXT("Long Haul"), Can, At * Size); P.Frames(Run); const FSlateRect R = FPart::RectOf(L->Whole());
			TestTrue(*FString::Printf(TEXT("Clicked at %s: it is up, in the window (%.0f to %.0f, %.0f to %.0f)"), *At.ToString(), R.Left, R.Right, R.Top, R.Bottom), L->IsUp() && R.Left >= 0.f && R.Top >= 0.f && R.Right <= Size.X && R.Bottom <= Size.Y && R.GetSize().Y > 100.f);
			TestFalse(TEXT("and not under the pointer"), R.ContainsPoint(FVector2f(At * Size))); int32 N = 0; L->EachButton([&](ULcarsButton& B, const FString& Name) { ++N; TestTrue(*FString::Printf(TEXT("%s can be clicked"), *Name), P.Meets(B)); TestTrue(*FString::Printf(TEXT("%s is all there"), *Name), B.Label->GetDesiredSize().X <= UOrderList::Width - 40.f); });
			TestEqual(TEXT("A row for each order"), N, Can.Num());
		}
		TestTrue(TEXT("Beside it the mouse goes through to the view"), P.Clear(FVector2D(Size.X * 0.6, Size.Y * 0.3)));
		// A row pressed: it is given, and the list goes.
		TestTrue(TEXT("Pressed"), L->PressNamed(TEXT("Lay in a course"))); TestTrue(TEXT("Laid in"), M.Hud->NavTarget == Haul); TestFalse(TEXT("and it is gone"), L->IsUp()); M.Hud->ClearNavTarget();
		// What can no longer be done goes dull where it stands.
		L->Open(Haul, TEXT("Long Haul"), SlonkOrders::About(Us, Haul), Size * 0.3); P.Frames(Run); const FVector Was = Haul->GetActorLocation(); Haul->SetActorLocation(FVector(3.0e8, 0.0, 0.0)); P.Frames(Run); int32 Dull = 0, N = 0; L->EachButton([&](ULcarsButton& B, const FString& Name) { ++N; Dull += B.GetIsEnabled() ? 0 : 1; });
		TestTrue(*FString::Printf(TEXT("She has drawn off: %d of %d rows are dull, and still there"), Dull, N), Dull > 0 && Dull < N && N == L->Given().Num()); Haul->SetActorLocation(Was);
	}
	// And one that is no more has no list.
	{
		AStarshipHUD::FViewNow V; M.Hud->ViewForTest = V; FPart P(M, UOrderList::StaticClass(), V.Size); UOrderList* L = CastChecked<UOrderList>(P.Its); AProceduralStarship* Other = M.Add(EStarshipClass::Freighter, TEXT("Other"), FVector(20.0, 5.0, 0.0)); L->Open(Other, TEXT("Other"), SlonkOrders::About(Us, Other), FVector2D(500.0, 500.0)); P.Frames([&](float Dt) { L->Advance(Dt); });
		TestTrue(TEXT("Up"), L->IsUp()); M.Ships.Remove(Other); Other->Destroy(); CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS); P.Frames([&](float Dt) { L->Advance(Dt); }); TestFalse(TEXT("She is gone, and it with her"), L->IsUp());
	}
	return true;
}

/** Every word on the display is all there, but for the names, which may be cut: and then by themselves, not by running under what is beside them. */
static void Whole(FAutomationTestBase& T, const UCornerDisplay& D, const FCornerReadout& R, const FString& On)
{
	struct FIs { bool bName = false; int32 Lines = 1; }; TArray<FIs> Cells;
	for (const FCornerRow& Row : R.Rows) { for (int32 c = 0; c < Row.Cells.Num(); ++c) { const FCornerCell& C = Row.Cells[c]; Cells.Add({ C.Order.Of.IsValid() && !C.Order.Is(TEXT("hail.say")) && !C.Order.Is(TEXT("company.ask")) && !C.Order.Is(TEXT("company.order")) ? true : Row.Cells.IsValidIndex(c + 1) && Row.Cells[c + 1].Thing.IsValid(), Row.Lines }); } }
	int32 i = 0;
	D.EachText([&](const UTextBlock& Text, const UTextBlock* Value, float Room)
	{
		if (!Cells.IsValidIndex(i)) { T.AddError(On + TEXT(": more texts than there are cells")); return; }
		const FIs Is = Cells[i++]; if (Is.Lines > 1) { return; }
		const FString Name = Text.GetText().ToString(), Figure = Value ? Value->GetText().ToString() : FString(); const float Its = Figure.IsEmpty() ? 0.f : (float)Value->GetDesiredSize().X + 6.f, Sides = Room < 60.f ? 10.f : Room < 90.f ? 14.f : 18.f, All = (float)Text.GetDesiredSize().X + Its + Sides;
		if (!Is.bName) { T.TestTrue(*FString::Printf(TEXT("%s: all of \"%s %s\" is there (%.0f in %.0f)"), *On, *Name, *Figure, All, Room), All <= Room); return; }
		T.TestTrue(*FString::Printf(TEXT("%s: \"%s\" has room for some of it beside \"%s\" (%.0f of %.0f)"), *On, *Name, *Figure, Room - Its - Sides, Room), Room - Its - Sides > 80.f || All <= Room);
		T.TestTrue(*FString::Printf(TEXT("%s: \"%s\" is cut where its place ends"), *On, *Name), Text.GetClipping() == EWidgetClipping::ClipToBounds);
	});
	T.TestEqual(On + TEXT(": a text for each cell"), i, Cells.Num());
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkPointerCornerTest, "Slonk.Pointer.Corner", SLONK_TEST_FLAGS)
bool FSlonkPointerCornerTest::RunTest(const FString& Parameters)
{
	using namespace SlonkPointerHelpers;
	FHelmStage M(TEXT("SlonkCorner"), 1.f); AStarshipPawn& Us = *M.Us; AStarshipHUD& H = *M.Hud;
	AProceduralStarship* Haul = M.Add(EStarshipClass::Freighter, TEXT("Long Haul"), FVector(20.0, 0.0, 0.0)); for (int32 i = 0; i < 9; ++i) { M.Add(EStarshipClass::Miranda, *FString::Printf(TEXT("USS Reliance the %dth of her name"), i + 2), FVector(30.0 + i, 10.0, 0.0), i); } H.GetNavObjects(true);
	auto Now = [&]() { FCornerReadout R; H.ReadCorner(R); return R; };
	for (const FVector2D& Size : { FVector2D(1920.0, 1080.0), FVector2D(1440.0, 1080.0), FVector2D(1280.0, 720.0) }) { for (ELcarsTypeface Face : { ELcarsTypeface::Lcars, ELcarsTypeface::Condensed, ELcarsTypeface::Standard })
	{
		FPart P(M, UCornerDisplay::StaticClass(), Size, Face); UCornerDisplay* D = CastChecked<UCornerDisplay>(P.Its); auto Run = [&](float Dt) { D->Show(Now()); D->Advance(Dt); };
		for (int32 t = 0; t < (int32)ECornerTab::Count; ++t)
		{
			const ECornerTab Tab = (ECornerTab)t; const FString On = FString::Printf(TEXT("%.0f x %.0f, %s, %s"), Size.X, Size.Y, Lcars::TypefaceName(Face), SlonkCorner::TabName(Tab)); H.PickTab(Tab); H.OnChannel = nullptr; P.Frames(Run);
			const FCornerReadout R = Now(); TestTrue(*FString::Printf(TEXT("%s: %d rows are no more than there is room for"), *On, R.Height()), R.Height() <= SlonkCorner::Rows && (Tab == ECornerTab::Map || R.Rows.Num() > 0));
			const FSlateRect Rail = FPart::RectOf(D->RailWidget()); TestTrue(*FString::Printf(TEXT("%s: the tabs are at the edge"), *On), FMath::IsNearlyEqual(Rail.Right, Size.X - UFlightDisplay::MapEdge, 1.f) && FMath::IsNearlyEqual(Rail.Bottom, Size.Y - UFlightDisplay::MapEdge, 1.f) && FMath::IsNearlyEqual(Rail.GetSize().Y, UFlightDisplay::MapH, 1.f));
			// The map is to be clicked through; the rows are not, and each of their buttons can be pressed.
			const FVector2D InFace(Rail.Left - UFlightDisplay::TabsGap - 40.f, Rail.Top + 14.f); if (Tab == ECornerTab::Map) { TestTrue(*(On + TEXT(": the mouse goes through to the map")), P.Clear(InFace)); continue; }
			const FSlateRect F = FPart::RectOf(D->FaceWidget()); TestTrue(*FString::Printf(TEXT("%s: the rows stand beside the tabs, as high as they are (%.0f, %.0f)"), *On, F.GetSize().X, F.GetSize().Y), F.Right <= Rail.Left && FMath::IsNearlyEqual(F.GetSize().Y, UFlightDisplay::MapH, 1.f) && FMath::IsNearlyEqual(F.GetSize().X, UFlightDisplay::MapW, 1.f));
			D->EachButton([&](ULcarsButton& B, const FString& Name) { if (B.GetIsEnabled()) { const FSlateRect Is = FPart::RectOf(&B); TestTrue(*FString::Printf(TEXT("%s: \"%s\" can be clicked (%.0f to %.0f, %.0f to %.0f)"), *On, *Name, Is.Left, Is.Right, Is.Top, Is.Bottom), P.Meets(B)); } });
			// A figure is never cut; a name may be, and then it stops short of what is beside it.
			Whole(*this, *D, Now(), On);
			D->EachText([&](const UTextBlock& T, const UTextBlock* Value, float Room) { const float Its = Value && !Value->GetText().IsEmpty() ? (float)Value->GetDesiredSize().X : 0.f; TestTrue(*FString::Printf(TEXT("%s: %s with \"%s\" (%.0f) beside it has room (%.0f)"), *On, *T.GetText().ToString(), Value ? *Value->GetText().ToString() : TEXT(""), Its, Room), Its <= 0.f || Its + 38.f < Room); });
			// Figures change and nothing is made again.
			const int32 Times = D->TimesBuilt(); Us.ShieldFacing[2] = 40.f + t; P.Frames(Run, 0.3f); TestEqual(*(On + TEXT(": the same rows")), D->TimesBuilt(), Times);
		}
	} }
	// What is clicked is done, and is seen to be.
	FPart P(M, UCornerDisplay::StaticClass(), FVector2D(1920.0, 1080.0)); UCornerDisplay* D = CastChecked<UCornerDisplay>(P.Its); auto Run = [&](float Dt) { D->Show(Now()); D->Advance(Dt); };
	auto Row = [&](const TCHAR* Text) -> FCornerCell { for (const FCornerRow& R : Now().Rows) { for (const FCornerCell& C : R.Cells) { if (C.Text.StartsWith(Text)) { return C; } } } return FCornerCell(); };
	H.PickTab(ECornerTab::Tactical); P.Frames(Run);
	TestTrue(TEXT("Yellow alert"), D->PressNamed(TEXT("Yellow alert")) && Us.Systems->GetAlert() == EAlertState::Yellow && Row(TEXT("Yellow")).bLit); P.Frames(Run); TestTrue(TEXT("The port shield"), D->PressNamed(TEXT("Reinforce the port shield")) && Us.Systems->GetReinforcedFacing() == 2 && Row(TEXT("Port")).bLit); P.Frames(Run);
	TestTrue(TEXT("Clicked again they are even"), D->PressNamed(TEXT("Even the shields")) && Us.Systems->GetReinforcedFacing() == -1); P.Frames(Run);
	TestTrue(TEXT("Locked on her"), D->PressNamed(TEXT("Lock weapons on the Long Haul")) && Us.Weapons->LockedTarget == Haul && Row(TEXT("Long Haul")).bLit); TestTrue(TEXT("She heads the list of ships"), Now().Rows[3].Cells[0].Text.StartsWith(TEXT("Long Haul"))); P.Frames(Run); TestTrue(TEXT("and let go"), D->PressNamed(TEXT("Release the lock")) && !Us.Weapons->LockedTarget);
	H.PickTab(ECornerTab::Systems); P.Frames(Run); TestTrue(TEXT("The sensors first"), D->PressNamed(TEXT("Repair sensors first")) && Us.Systems->GetRepairPriority() == EShipSystem::Sensors); P.Frames(Run); TestTrue(TEXT("As the chief sees fit"), D->PressNamed(TEXT("Repair as you see fit")) && Us.Systems->GetRepairPriority() == EShipSystem::Count);
	// A ship called: she is on the channel, and what can be said to her is there; said, she answers.
	H.PickTab(ECornerTab::Comms); P.Frames(Run); TestTrue(TEXT("Hailed"), D->PressNamed(TEXT("Hail the Long Haul")) && H.OnChannel == Haul && SlonkCorner::Channel(Us) == Haul->Conduct); P.Frames(Run); TestTrue(TEXT("Her name at the head"), Now().Rows[0].Cells[0].Text.StartsWith(TEXT("Long Haul")) && Now().Rows[0].Cells[1].Thing == Haul);
	bool bSaid = false; for (const FCornerRow& R : Now().Rows) { for (const FCornerCell& C : R.Cells) { if (C.Order.Is(TEXT("hail.say")) && !bSaid) { bSaid = true; TestTrue(*FString::Printf(TEXT("\"%s\" said"), *C.Text), D->PressNamed(C.Text)); } } } TestTrue(TEXT("Something could be said"), bSaid); P.Frames(Run);
	TestTrue(*FString::Printf(TEXT("She answers: %s"), *Haul->Conduct->GetLastWords()), !Haul->Conduct->GetLastWords().IsEmpty() && Now().Rows[1].Cells[0].Text.Contains(Haul->Conduct->GetLastWords()));
	// However it stands between us and a Klingon, all that can be said to him is there, and how he is.
	{
		FHelmStage K(TEXT("SlonkCornerTalk"), 1.f); AProceduralStarship* D7 = K.Add(EStarshipClass::D7, TEXT("Kesh'dar of the House of Mogh"), FVector(25.0, 0.0, 0.0)); K.Hud->GetNavObjects(true); TSet<FString> Words;
		auto Look = [&](const TCHAR* How, EMood Mood)
		{
			K.Hud->OnChannel = D7; if (!TestTrue(*FString::Printf(TEXT("%s (%d)"), How, (int32)K.Mood(D7)), K.Mood(D7) == Mood)) { return; }
			for (ELcarsTypeface Face : { ELcarsTypeface::Lcars, ELcarsTypeface::Condensed, ELcarsTypeface::Standard })
			{
				FPart Q(K, UCornerDisplay::StaticClass(), FVector2D(1920.0, 1080.0), Face); UCornerDisplay* C = CastChecked<UCornerDisplay>(Q.Its); K.Hud->PickTab(ECornerTab::Comms); FCornerReadout R; Q.Frames([&](float Dt) { R = FCornerReadout(); K.Hud->ReadCorner(R); C->Show(R); C->Advance(Dt); });
				Whole(*this, *C, R, FString::Printf(TEXT("%s, %s"), Lcars::TypefaceName(Face), How)); if (TestTrue(*FString::Printf(TEXT("%s: he is on the channel (%s)"), How, R.Rows.Num() ? *R.Rows[0].Cells[0].Text : TEXT("no rows")), R.Rows.Num() > 1 && R.Rows[0].Cells.Num() == 2 && R.Rows[0].Cells[1].Thing == D7)) { Words.Add(R.Rows[0].Cells[0].Value); }
			}
		};
		auto Go = [&](float Seconds) { K.Run(Seconds, [&]() { K.Us->Watch->TickComponent(0.05f, LEVELTICK_All, nullptr); }); };
		Go(1.f); Look(TEXT("At peace"), EMood::Calm); K.Us->Weapons->LockedTarget = D7; Go(6.f); Look(TEXT("He asks why"), EMood::Warning); K.Hit(D7, 40.f); Go(0.5f); Look(TEXT("He fights"), EMood::Fighting);
		AddInfo(TEXT("How he is: ") + FString::Join(Words, TEXT(", "))); TestTrue(TEXT("Another word for each"), Words.Num() >= 3);
	}
	// A list that is open on a ship goes by her name when it is known.
	{
		FHelmStage K(TEXT("SlonkCornerName"), 1.f); AProceduralStarship* Haul_ = K.Add(EStarshipClass::Freighter, TEXT("Long Haul"), FVector(25.0, 0.0, 0.0)); K.Hud->GetNavObjects(true); FPart Q(K, UOrderList::StaticClass(), FVector2D(1920.0, 1080.0)); UOrderList* L = CastChecked<UOrderList>(Q.Its);
		L->Open(Haul_, TEXT("Contact 1, freighter"), SlonkOrders::About(*K.Us, Haul_), FVector2D(500.0, 500.0)); Q.Frames([&](float Dt) { L->Advance(Dt); }); TestEqual(TEXT("By her name"), L->Heading(), FString(TEXT("LONG HAUL")));
	}
	// On foot, or with the display put away, there are no tabs.
	H.bShowMinimap = false; P.Frames(Run); TestTrue(TEXT("Put away, but not itself: it would have no tick to come back by"), !D->IsShown() && D->GetVisibility() != ESlateVisibility::Collapsed); H.PickTab(ECornerTab::Science); P.Frames(Run); TestTrue(TEXT("Asked for, it is there again"), D->IsShown());
	return true;
}

#endif
