// Slonk - tests of the mouse as a pointer, the list of orders that a click opens, and the corner display.
#include "SlonkHelmStage.h"
#include "../ContactWatch.h"
#include "../CloakContact.h"
#include "../CornerDisplay.h"
#include "../CornerParts.h"
#include "../FleetCompany.h"
#include "../FlightDisplay.h"
#include "../LcarsTheme.h"
#include "../LcarsWidgets.h"
#include "../PlanetBody.h"
#include "../ShuttlecraftPawn.h"
#include "../ScienceLog.h"
#include "../ScienceScannerComponent.h"
#include "../PointerLayer.h"
#include "../SnareComponent.h"
#include "../SpaceTraffic.h"
#include "../StarshipWeaponsComponent.h"
#include "Blueprint/UserWidget.h"
#include "Camera/CameraTypes.h"
#include "Components/TextBlock.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Application/SlateUser.h"
#include "Fonts/FontMeasure.h"
#include "HAL/IConsoleManager.h"
#include "Input/HittestGrid.h"
#include "Layout/WidgetPath.h"
#include "Misc/App.h"
#include "Misc/AutomationTest.h"
#include "Rendering/DrawElements.h"
#include "SceneView.h"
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
		TSharedPtr<SVirtualWindow> Window; FHittestGrid Grid; FVector2D Size; double AppWas = FApp::GetCurrentTime(); UUserWidget* Its = nullptr; ELcarsTypeface FaceWas = Lcars::GetTypeface();
		/** How many pixels there are to one of the display's units: 2/3 in a window of 720 lines. */
		float Scale = 1.f;
		FPart(FHelmStage& M, UClass* Class, const FVector2D& InSize, ELcarsTypeface Face = ELcarsTypeface::Lcars) : Size(InSize)
		{
			Lcars::SetTypeface(Face); UOrderWidget::StandInShip = M.Us; Its = CreateWidget<UUserWidget>(M.World, Class); Its->AddToRoot(); Window = SNew(SVirtualWindow).Size(Size); Window->SetContent(Its->TakeWidget());
		}
		~FPart()
		{
			Window->SetContent(SNullWidget::NullWidget); Window.Reset(); static_cast<UVisual*>(Its)->ReleaseSlateResources(true); Its->RemoveFromRoot(); UOrderWidget::StandInShip = nullptr; FApp::SetCurrentTime(AppWas); Lcars::SetTypeface(FaceWas);
		}
		void Frames(TFunctionRef<void(float)> Each, float Seconds = 0.5f, float Dt = 0.05f)
		{
			for (float T = 0.f; T < Seconds; T += Dt)
			{
				FApp::SetCurrentTime(FApp::GetCurrentTime() + Dt); Each(Dt); const FGeometry Whole = FGeometry::MakeRoot(Size / Scale, FSlateLayoutTransform(Scale));
				Window->SlatePrepass(Scale); FSlateWindowElementList Out(Window); Grid.SetHittestArea(FVector2f::ZeroVector, FVector2f(Size)); Grid.Clear();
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

	/** A hand on a mouse of its own, over such a window: what it does goes the way that Slate sends it, with all that Slate does about who
	 *  has the mouse. (The one on the desk is not touched.) */
	struct FHand
	{
		FPart& P; TSharedRef<FSlateVirtualUserHandle> Its = FSlateApplication::Get().FindOrCreateVirtualUser(7); TSet<FKey> Down; FVector2D At = FVector2D::ZeroVector;
		explicit FHand(FPart& In) : P(In) {}
		~FHand() { User()->ReleaseAllCapture(); }
		TSharedRef<FSlateUser> User() const { return FSlateApplication::Get().GetUser(Its->GetUserIndex()).ToSharedRef(); }
		FWidgetPath Path() { TArray<FWidgetAndPointer> Under = P.Grid.GetBubblePath(FVector2f(At), 0.f, false, INDEX_NONE); return FWidgetPath(Under); }
		FPointerEvent Event(const FVector2D& From, const FKey& Key) const { return FPointerEvent((uint32)Its->GetUserIndex(), FSlateApplicationBase::CursorPointerIndex, At, From, Down, Key, 0.f, FModifierKeysState()); }
		/** Whether anybody had a use for it. What nobody has goes to the view, and there it is a trigger. */
		bool Press(const FKey& Key, bool bAgain = false) { Down.Add(Key); return (bAgain ? FSlateApplication::Get().RoutePointerDoubleClickEvent(Path(), Event(At, Key)) : FSlateApplication::Get().RoutePointerDownEvent(Path(), Event(At, Key))).IsEventHandled(); }
		void Release(const FKey& Key) { Down.Remove(Key); FSlateApplication::Get().RoutePointerUpEvent(Path(), Event(At, Key)); }
		/** To the middle of something. (A button is pressed by who is seen to be over it.) */
		void Over(const UWidget* W) { const FSlateRect R = FPart::RectOf(W); Move(FVector2D((R.Left + R.Right) * 0.5, (R.Top + R.Bottom) * 0.5) - At); }
		void Move(const FVector2D& By) { const FVector2D From = At; At += By; User()->SetCursorPosition(At); FSlateApplication::Get().RoutePointerMoveEvent(Path(), Event(From, EKeys::Invalid), false); }
		bool Has() const { return User()->HasCursorCapture(); }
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
	// Down in a basin, nearer to the world's middle than it is wide: it is what is below, and above is the sky, with whoever is in it.
	{
		const AStarshipHUD::FViewNow Was = V; V.Eye = World->GetActorLocation() - FVector(World->GetRadiusCm() * 0.9995, 0.0, 0.0); V.Look = FRotator(0.0, 180.0, 0.0); H.ViewForTest = V; TestNull(TEXT("Up from a basin is the sky"), H.ThingAt(Mid));
		Haul->SetActorLocation(V.Eye - FVector(5.0e5, 0.0, 0.0)); H.GetNavObjects(true); TestTrue(TEXT("and a ship that is in it"), H.ThingAt(Mid) == Haul); Haul->SetActorLocation(HaulWas); H.GetNavObjects(true); V.Look = FRotator::ZeroRotator; H.ViewForTest = V; TestTrue(TEXT("Down is the world"), H.ThingAt(Mid) == World);
		Haul->SetActorLocation(V.Eye + FVector(2.0 * World->GetRadiusCm(), 0.0, 0.0)); H.GetNavObjects(true); TestTrue(TEXT("and not who is on the far side of it"), H.ThingAt(Mid) == World); Haul->SetActorLocation(V.Eye + FVector(2.0e5, 0.0, 0.0)); H.GetNavObjects(true); TestTrue(TEXT("but who is before the ground"), H.ThingAt(Mid) == Haul); Haul->SetActorLocation(HaulWas); H.GetNavObjects(true); V = Was; H.ViewForTest = V;
	}
	// As drawn: the marks and their names, the nearest mark to the pointer.
	{
		AStarshipHUD::FNavMark A{ Haul, FVector2D(500.0, 500.0), 13.0, FBox2D(FVector2D(520.0, 490.0), FVector2D(640.0, 510.0)) }, B{ World, FVector2D(515.0, 500.0), 13.0 };
		H.SetMarksForTest({ A, B }); TestTrue(TEXT("The nearer of two marks"), H.ThingAt(FVector2D(505.0, 500.0)) == Haul && H.ThingAt(FVector2D(512.0, 500.0)) == World); TestTrue(TEXT("By her name"), H.ThingAt(FVector2D(600.0, 505.0)) == Haul); TestNull(TEXT("Beside them"), H.ThingAt(FVector2D(505.0, 540.0)));
		// What the display has drawn over the view is no part of it; put away, it is.
		const FBox2D Part(FVector2D(900.0, 60.0), FVector2D(1100.0, 160.0)); const FVector2D Under(960.0, 100.0); H.SetMarksForTest({}, { Part }); C.PickAt(Under); TestFalse(TEXT("Nobody turns to a figure"), Us.IsComingAbout());
		GFrameCounter += 10; TestNull(TEXT("Marks of long ago are none"), H.ThingAt(FVector2D(505.0, 500.0))); C.PickAt(Under); TestTrue(TEXT("With the display put away that is the sky"), Us.IsComingAbout()); Us.BelayComeAbout();
	}
	// Near by, a ship is as large as she is built: she is met wherever she can be seen, with a mark round her or too near for one, and past
	// her on every side is the sky.
	{
		AProceduralStarship* Near = M.Add(EStarshipClass::Excelsior, TEXT("USS Hood"), FVector(20.0, 0.0, 0.0)); Near->SetActorRotation(FRotator(0.0, 90.0, 0.0)); Near->Rebuild(); const double Length = Near->SizeCm;
		for (const double Fills : { 0.3, 0.7 })
		{
			Near->SetActorLocation(FVector(Length * V.Focal / (V.Size.X * Fills), 0.0, 0.0)); H.GetNavObjects(true); FVector2D At; H.SeenAt(Near->GetActorLocation(), At); const double Half = V.Size.X * Fills * 0.5; int32 Along = 0, Over = 0;
			for (const bool bMarked : { false, true })
			{
				if (bMarked) { H.SetMarksForTest(Fills < 0.5 ? TArray<AStarshipHUD::FNavMark>{ { Near, At, Half * 1.2 } } : TArray<AStarshipHUD::FNavMark>()); }
				Along = Over = 0; for (int32 i = -9; i <= 9; ++i) { Along += H.ThingAt(At + FVector2D(Half * i / 10.0, 0.0)) == Near ? 1 : 0; Over += H.ThingAt(At + FVector2D(Half * i / 10.0, -Half * 0.75)) == Near ? 1 : 0; }
				TestTrue(*FString::Printf(TEXT("She fills %.0f%% of the view%s: met at %d of 19 places along her, and at %d of 19 well over her"), Fills * 100.0, bMarked ? TEXT(", with the marks drawn") : TEXT(""), Along, Over), Along >= 17 && Over == 0);
			}
			GFrameCounter += 10;
		}
		// From within the box that she is built in, a click is for the view.
		{ const AStarshipHUD::FViewNow Was = V; V.Eye = Near->GetActorLocation(); H.ViewForTest = V; TestFalse(TEXT("Nobody picks what is all round"), H.ThingAt(Mid) == Near); V = Was; H.ViewForTest = V; }
		// Far off, and put away with the marks of her kind: she is a dot like any other, and the click is for the helm. (With no marks at all she can be found.)
		Near->SetActorLocation(FVector(3.0e7, 0.0, 0.0)); H.GetNavObjects(true); H.SetMarksForTest({}); TestNull(TEXT("Put away, and too far to be seen"), H.ThingAt(Mid)); GFrameCounter += 10; TestTrue(TEXT("With no marks drawn she is found"), H.ThingAt(Mid) == Near);
		M.Ships.Remove(Near); Near->Destroy(); H.GetNavObjects(true);
	}
	// While the game is got ready there is nobody to turn her.
	if (IConsoleVariable* Loading = IConsoleManager::Get().FindConsoleVariable(TEXT("slonk.UI.Loading")))
	{
		const float Was = Loading->GetFloat(); Loading->Set(0.5f, ECVF_SetByCode); TestTrue(TEXT("Loading"), H.IsLoading()); const FVector2D There(1300.0, 300.0);
		C.PointerPress(EKeys::LeftMouseButton, There); C.PointerRelease(EKeys::LeftMouseButton, There); C.PointerPress(EKeys::RightMouseButton, There); TestFalse(TEXT("No click and no hand is of any use yet"), Us.IsComingAbout() || C.IsPointerHeld()); C.PointerRelease(EKeys::RightMouseButton, There);
		Loading->Set(Was, ECVF_SetByCode); TestFalse(TEXT("and then it is"), H.IsLoading());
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkPointerViewTest, "Slonk.Pointer.View", SLONK_TEST_FLAGS)
bool FSlonkPointerViewTest::RunTest(const FString& Parameters)
{
	// Where a thing is seen, and the way that a place is seen in, are the same as in the picture that the engine makes: in a window of any
	// shape, through any lens, and whichever way the field of view is kept.
	FHelmStage M(TEXT("SlonkPointerView"), 1.f); AStarshipHUD& H = *M.Hud;
	for (const FIntPoint& Size : { FIntPoint(1920, 1080), FIntPoint(1440, 1080), FIntPoint(1280, 1024), FIntPoint(3440, 1440), FIntPoint(1080, 1920) }) { for (const float Fov : { 40.f, 90.f, 110.f }) { for (const EAspectRatioAxisConstraint Axis : { AspectRatio_MaintainYFOV, AspectRatio_MaintainXFOV })
	{
		FMinimalViewInfo Camera; Camera.FOV = Fov; Camera.Location = FVector(3.0e5, -2.0e5, 1.0e5); Camera.Rotation = FRotator(-20.0, 130.0, 0.0);
		AStarshipHUD::FViewNow V; V.Eye = Camera.Location; V.Look = Camera.Rotation; V.Size = FVector2D(Size); V.Focal = AStarshipHUD::FocalFor(Camera, (int32)Axis, V.Size); H.ViewForTest = V;
		const FIntRect Whole(FIntPoint::ZeroValue, Size); FSceneViewProjectionData P; P.SetViewRectangle(Whole); P.ViewOrigin = Camera.Location; P.ViewRotationMatrix = FInverseRotationMatrix(Camera.Rotation) * FMatrix(FPlane(0, 0, 1, 0), FPlane(1, 0, 0, 0), FPlane(0, 1, 0, 0), FPlane(0, 0, 0, 1));
		FMinimalViewInfo::CalculateProjectionMatrixGivenViewRectangle(Camera, Axis, Whole, P); double Worst = 0.0; int32 Seen = 0;
		for (const FVector2D& Uv : { FVector2D(0.5, 0.5), FVector2D(0.05, 0.05), FVector2D(0.95, 0.2), FVector2D(0.3, 0.9) })
		{
			const FVector2D Px = Uv * V.Size; const FVector There = V.Eye + H.WayAt(Px) * 4.0e7; FVector2D Theirs, Ours; if (!FSceneView::ProjectWorldToScreen(There, Whole, P.ComputeViewProjectionMatrix(), Theirs) || !H.SeenAt(There, Ours)) { continue; }
			++Seen; Worst = FMath::Max3(Worst, FVector2D::Distance(Theirs, Px), FVector2D::Distance(Theirs, Ours));
		}
		TestTrue(*FString::Printf(TEXT("%d x %d, %.0f degrees, by its %s: at most %.2f pixels off, %d places"), Size.X, Size.Y, Fov, Axis == AspectRatio_MaintainYFOV ? TEXT("height") : TEXT("breadth"), Worst, Seen), Seen == 4 && Worst < 1.0);
	} } }
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkPointerButtonsTest, "Slonk.Pointer.Buttons", SLONK_TEST_FLAGS)
bool FSlonkPointerButtonsTest::RunTest(const FString& Parameters)
{
	using namespace SlonkPointerHelpers; const FKey Left = EKeys::LeftMouseButton, Right = EKeys::RightMouseButton, Middle = EKeys::MiddleMouseButton;
	FHelmStage M(TEXT("SlonkPointerButtons"), 1.f); AStarshipPawn& Us = *M.Us; AStarshipPlayerController& C = *M.Captain; AProceduralStarship* Haul = M.Add(EStarshipClass::Freighter, TEXT("Long Haul"), FVector(20.0, 0.0, 0.0)); M.Hud->GetNavObjects(true);
	AStarshipHUD::FViewNow V; M.Hud->ViewForTest = V; FPart P(M, UPointerLayer::StaticClass(), V.Size); CastChecked<UPointerLayer>(P.Its)->SetTaking(true); P.Frames([](float) {}, 0.1f); FHand Hand(P); const FVector2D Sky(1300.0, 300.0);
	auto Fires = [&]() { return Us.Weapons->IsFiringPhasers(); }; auto Steered = [&, Was = C.GoneToSteer()]() mutable { const FVector2D By = C.GoneToSteer() - Was; Was = C.GoneToSteer(); return By; }; Us.Weapons->LockedTarget = Haul; Hand.At = Sky;
	// Held to steer, with the trigger pulled twice: she goes on being steered all the while.
	TestTrue(TEXT("The pane has it"), Hand.Press(Right) && C.IsPointerHeld() && Hand.Has()); Hand.Move(FVector2D(40.0, 0.0)); TestTrue(TEXT("Steered"), Steered().Equals(FVector2D(40.0, 0.0), 0.01));
	for (int32 i = 0; i < 2; ++i)
	{
		Hand.Press(Left); TestTrue(TEXT("The trigger, and still steered"), Fires() && C.IsPointerHeld() && Hand.Has()); Hand.Move(FVector2D(0.0, 30.0)); TestTrue(TEXT("while it fires"), Steered().Equals(FVector2D(0.0, -30.0), 0.01) && Fires());
		Hand.Release(Left); TestTrue(TEXT("Let go: no fire, and still steered"), !Fires() && C.IsPointerHeld()); Hand.Move(FVector2D(10.0, 0.0)); TestTrue(TEXT("after it"), Steered().Equals(FVector2D(10.0, 0.0), 0.01));
	}
	Hand.Release(Right); TestTrue(TEXT("Let go, and it is where it was taken"), !C.IsPointerHeld() && !Hand.Has() && FVector2D::Distance(FVector2D(Hand.User()->GetCursorPosition()), Sky) < 1.0); TestFalse(TEXT("None of it was a click"), Us.IsComingAbout());
	// The left button first: then it is no trigger, and no click either; the other holds.
	Hand.At = Sky; Hand.Press(Left); Hand.Press(Right); TestTrue(TEXT("Held to steer, the left one down before it"), C.IsPointerHeld() && Hand.Has() && !Fires()); Steered(); Hand.Move(FVector2D(25.0, 0.0)); TestTrue(TEXT("and steered"), Steered().Equals(FVector2D(25.0, 0.0), 0.01));
	Hand.Release(Right); Hand.Release(Left); TestFalse(TEXT("All let go, and nobody turns"), C.IsPointerHeld() || Us.IsComingAbout() || Hand.Has());
	// Both of the others: held till the last of them is up.
	Hand.At = Sky; Hand.Press(Middle); Hand.Press(Right); Hand.Release(Middle); TestTrue(TEXT("One up, one down"), C.IsPointerHeld() && Hand.Has()); Hand.Release(Right); TestFalse(TEXT("Both up"), C.IsPointerHeld() || Hand.Has());
	// The right one up with the trigger still pulled: it is no trigger any more.
	Hand.At = Sky; Hand.Press(Right); Hand.Press(Left); Hand.Release(Right); TestFalse(TEXT("No fire without the hand on the helm"), Fires() || C.IsPointerHeld()); Hand.Release(Left); TestFalse(TEXT("and no click"), Us.IsComingAbout());
	// It is taken from us (a panel opens): all is let go.
	Hand.At = Sky; Hand.Press(Right); Hand.Press(Left); Hand.User()->ReleaseAllCapture(); TestFalse(TEXT("Taken away"), Fires() || C.IsPointerHeld()); Hand.Down.Reset();
	// He gets up from the chair with the trigger still pulled: what he lets go of then is hers.
	Hand.At = Sky; Hand.Press(Right); Hand.Press(Left); TestTrue(TEXT("Firing"), Fires()); C.UnPossess(); C.PointerRelease(Left, Sky); TestFalse(TEXT("Out of the chair, and she does not fire on by herself"), Fires()); C.Possess(&Us); Hand.Release(Left); Hand.Release(Right); TestTrue(TEXT("Back in it"), C.GetPawn() == &Us);
	// What somebody else has begun is not stopped by a click, nor by a look round.
	Us.Weapons->FirePhasersFor(3.f); Hand.At = Sky; Hand.Press(Left); Hand.Release(Left); TestTrue(TEXT("A click: she turns, and they fire as they were told to"), Fires() && Us.IsComingAbout()); Us.BelayComeAbout();
	Hand.Press(Right); Hand.Release(Right); TestTrue(TEXT("Steered, and they fire"), Fires()); Us.Weapons->StopPhasers();
	// Two quick clicks in one place are one.
	Hand.Press(Left); Hand.Release(Left); TestTrue(TEXT("One"), Us.IsComingAbout()); Us.BelayComeAbout(); Hand.Press(Left, true); Hand.Release(Left); TestFalse(TEXT("and the second of them is nothing"), Us.IsComingAbout()); Hand.Press(Left); Hand.Release(Left); TestTrue(TEXT("A third is one again"), Us.IsComingAbout()); Us.BelayComeAbout();
	Hand.Press(Right); Hand.Press(Left, true); TestTrue(TEXT("but the trigger may be pulled as quickly as one likes"), Fires()); Hand.Release(Left); Hand.Release(Right); Us.Weapons->ClearTarget();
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
		// Nor has one that the bridge has lost: what stands at its head would tell where she is.
		L->Open(Haul, TEXT("Long Haul"), SlonkOrders::About(Us, Haul), FVector2D(500.0, 500.0)); P.Frames([&](float Dt) { L->Advance(Dt); }); TestTrue(TEXT("Up"), L->IsUp()); FHand Hand(P); const FSlateRect R = FPart::RectOf(L->Whole());
		// (A click on its head, where there is nothing to be pressed, goes no further: behind it is a trigger.)
		Hand.At = FVector2D(R.Left + 60.0, R.Top + 15.0); TestTrue(TEXT("The list keeps what is clicked on it"), Hand.Press(EKeys::LeftMouseButton)); Hand.Release(EKeys::LeftMouseButton); TestTrue(TEXT("and stays"), L->IsUp());
		AProceduralStarship* Bird = M.Add(EStarshipClass::RomulanBirdOfPrey, TEXT("Raptor"), FVector(22.0, 3.0, 0.0)); for (int32 i = 0; i < 40; ++i) { Us.Watch->TickComponent(0.05f, LEVELTICK_All, nullptr); } L->Open(Bird, TEXT("Contact 2"), SlonkOrders::About(Us, Bird), FVector2D(500.0, 500.0)); P.Frames([&](float Dt) { L->Advance(Dt); }); const bool bWas = L->IsUp();
		if (TestTrue(TEXT("Up"), bWas) && TestTrue(TEXT("and she cloaks"), Bird->BeginCloaked() && !SlonkCloak::CanTrack(Bird))) { P.Frames([&](float Dt) { L->Advance(Dt); }); TestFalse(TEXT("Out of sight, and no list of her"), L->IsUp()); }
	}
	return true;
}

/** Every word on the display is all there, but for the names, which may be cut: and then by themselves, not by running under what is beside them. */
static void Whole(FAutomationTestBase& T, const UCornerDisplay& D, const FCornerReadout& R, const FString& On)
{
	struct FIs { bool bName = false, bProse = false; }; TArray<FIs> Cells;
	for (const FCornerRow& Row : R.Rows) { for (int32 c = 0; c < Row.Cells.Num(); ++c) { const FCornerCell& C = Row.Cells[c]; Cells.Add({ C.Order.Of.IsValid() && !C.Order.Is(TEXT("hail.say")) && !C.Order.Is(TEXT("company.ask")) && !C.Order.Is(TEXT("company.order")) ? true : Row.Cells.IsValidIndex(c + 1) && Row.Cells[c + 1].Thing.IsValid(), Row.bProse }); } }
	int32 i = 0;
	D.EachText([&](const UTextBlock& Text, const UTextBlock* Value, float Room, const UWidget& Ground)
	{
		if (!Cells.IsValidIndex(i)) { T.AddError(On + TEXT(": more texts than there are cells")); return; }
		const FIs Is = Cells[i++];
		if (Is.bProse)
		{
			// (It may be longer than its place: then it ends there, in dots, and nothing of it is over what is under it. And nothing is marked in it.)
			const FSlateRect In = SlonkPointerHelpers::FPart::RectOf(&Text), On_ = SlonkPointerHelpers::FPart::RectOf(&Ground); const FString Said = Text.GetText().ToString();
			T.TestTrue(*FString::Printf(TEXT("%s: \"%s\" keeps to its place (%.0f to %.0f in %.0f to %.0f)"), *On, *Said.Left(30), In.Top, In.Bottom, On_.Top, On_.Bottom), In.Top >= On_.Top && In.Bottom <= On_.Bottom && In.GetSize().Y > 14.f && Text.GetClipping() == EWidgetClipping::ClipToBounds && !Said.IsEmpty() && !Said.Contains(TEXT("*")) && !Said.Contains(TEXT("\n")));
			return;
		}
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
			D->EachText([&](const UTextBlock& T, const UTextBlock* Value, float Room, const UWidget&) { const float Its = Value && !Value->GetText().IsEmpty() ? (float)Value->GetDesiredSize().X : 0.f; TestTrue(*FString::Printf(TEXT("%s: %s with \"%s\" (%.0f) beside it has room (%.0f)"), *On, *T.GetText().ToString(), Value ? *Value->GetText().ToString() : TEXT(""), Its, Room), Its <= 0.f || Its + 38.f < Room); });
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
	TestTrue(TEXT("Locked on her"), D->PressNamed(TEXT("Lock weapons on the Long Haul")) && Us.Weapons->LockedTarget == Haul && Row(TEXT("Long Haul")).bLit); P.Frames(Run); TestTrue(TEXT("and let go"), D->PressNamed(TEXT("Release the lock")) && !Us.Weapons->LockedTarget);
	H.PickTab(ECornerTab::Systems); P.Frames(Run); TestTrue(TEXT("The sensors first"), D->PressNamed(TEXT("Repair sensors first")) && Us.Systems->GetRepairPriority() == EShipSystem::Sensors); P.Frames(Run); TestTrue(TEXT("As the chief sees fit"), D->PressNamed(TEXT("Repair as you see fit")) && Us.Systems->GetRepairPriority() == EShipSystem::Count);
	// Nobody changes places under the hand: not for being locked, nor for coming nearer. There are more of them than there is room for, and
	// that is said; one from beyond the edge that is locked is there, in place of another; and one that goes leaves the rest as they were.
	{
		H.PickTab(ECornerTab::Map); Now(); H.PickTab(ECornerTab::Tactical); auto Names = [&]() { TArray<FString> N; const FCornerReadout R = Now(); for (int32 i = 3; i < R.Rows.Num(); ++i) { N.Add(R.Rows[i].Cells[0].Text); } return N; }; const TArray<FString> Was = Names(); TArray<FVector> Places; for (const AProceduralStarship* S : M.Ships) { Places.Add(S->GetActorLocation()); }
		if (TestEqual(TEXT("Four of them, and the rest on the board"), Was.Num(), 5)) { const FCornerCell More = Now().Rows.Last().Cells[0]; TestTrue(*FString::Printf(TEXT("%s: %s"), *More.Text, *More.Value), More.Value == TEXT("6 more") && More.Order.Is(TEXT("board"))); }
		auto ShipOf = [&](const FString& Name) { return M.Ships.FindByPredicate([&](const AProceduralStarship* S) { return Name.Contains(S->GetDisplayName().Replace(TEXT("USS "), TEXT(""))); }); };
		if (AProceduralStarship** Third = Was.Num() > 2 ? ShipOf(Was[2]) : nullptr) { Us.Weapons->LockedTarget = *Third; TestTrue(TEXT("The third of them locked, and all where they were"), Names() == Was); (*Third)->SetActorLocation(FVector(3.0e5, 0.0, 0.0)); TestTrue(TEXT("Nearer than any other, and still there"), Names() == Was); } else { AddError(TEXT("There is no third ship")); }
		AProceduralStarship* Far = nullptr; for (AProceduralStarship* S : M.Ships) { if (!Was.ContainsByPredicate([&](const FString& N) { return N.Contains(S->GetDisplayName().Replace(TEXT("USS "), TEXT(""))); })) { Far = S; } }
		if (TestNotNull(TEXT("One that is not shown"), Far)) { Us.Weapons->LockedTarget = Far; const TArray<FString> With = Names(); int32 Same = 0; for (int32 i = 0; i < 4; ++i) { Same += With[i] == Was[i] ? 1 : 0; } TestTrue(*FString::Printf(TEXT("Locked from the board she is shown, and %d of the others are where they were"), Same), Same == 3 && With.ContainsByPredicate([&](const FString& N) { return N.Contains(Far->GetDisplayName().Replace(TEXT("USS "), TEXT(""))); })); }
		Us.Weapons->ClearTarget(); for (int32 i = 0; i < M.Ships.Num(); ++i) { M.Ships[i]->SetActorLocation(Places[i]); } H.PickTab(ECornerTab::Map); Now(); H.PickTab(ECornerTab::Tactical); TestTrue(TEXT("Turned to anew it is made anew"), Names() == Was);
		// One that is not shown draws a little nearer than the last that is, and it changes nothing; at half as far off she is news.
		{
			using FWho = FCornerPlaces::FWho; FCornerPlaces At; AActor* A = M.Ships[0]; AActor* B = M.Ships[1]; AActor* E = M.Ships[2]; const auto T = ECornerTab::Tactical; using FActors = TArray<AActor*>;
			TestTrue(TEXT("The two likeliest"), At.Settle(T, { FWho{ A, 3, 10.0 }, FWho{ B, 3, 20.0 }, FWho{ E, 3, 21.0 } }, 2) == FActors({ A, B })); TestTrue(TEXT("Abreast of her, and past"), At.Settle(T, { FWho{ A, 3, 10.0 }, FWho{ E, 3, 19.0 }, FWho{ B, 3, 20.0 } }, 2) == FActors({ A, B }));
			TestTrue(TEXT("Under half as far off"), At.Settle(T, { FWho{ E, 3, 9.0 }, FWho{ A, 3, 10.0 }, FWho{ B, 3, 20.0 } }, 2) == FActors({ A, E })); TestTrue(TEXT("and she is not turned out as easily"), At.Settle(T, { FWho{ A, 3, 10.0 }, FWho{ B, 3, 20.0 }, FWho{ E, 3, 30.0 } }, 2) == FActors({ A, E }));
			TestTrue(TEXT("One that means harm is there at once, however far"), At.Settle(T, { FWho{ B, 1, 90.0 }, FWho{ A, 3, 10.0 }, FWho{ E, 3, 30.0 } }, 2) == FActors({ A, B })); TestTrue(TEXT("With less room the least of them goes"), At.Settle(T, { FWho{ B, 1, 90.0 }, FWho{ A, 3, 10.0 } }, 1) == FActors({ B })); TestTrue(TEXT("Gone, and with more room"), At.Settle(T, { FWho{ A, 3, 10.0 }, FWho{ E, 3, 30.0 } }, 5) == FActors({ A, E })); TestTrue(TEXT("None at all"), At.Settle(T, {}, 5).Num() == 0 && At.Settle(T, { FWho{ A, 3, 1.0 } }, 0).Num() == 0);
		}
		// The hails and what there is to scan as well.
		for (const ECornerTab T : { ECornerTab::Comms, ECornerTab::Science }) { H.PickTab(T); auto Things = [&]() { TArray<const AActor*> Out; for (const FCornerRow& R : Now().Rows) { for (const FCornerCell& C : R.Cells) { if (C.Thing.IsValid()) { Out.Add(C.Thing.Get()); } } } return Out; }; const TArray<const AActor*> Then = Things(); TestTrue(TEXT("Several of them"), Then.Num() >= 4); Haul->SetActorLocation(FVector(3.2e6, 0.0, 0.0)); TestTrue(*FString::Printf(TEXT("%s: another is nearer now, and nobody moves"), SlonkCorner::TabName(T)), Things() == Then); Haul->SetActorLocation(Places[0]); }
		bool bSaid = false; for (const FCornerCell& C : [&]() { H.PickTab(ECornerTab::Comms); return Now().Rows.Last().Cells; }()) { bSaid |= C.Value.EndsWith(TEXT(" more")); } TestTrue(TEXT("More in hail than there is room for: it says so"), bSaid);
	}
	// With the button down on one of its rows nothing changes, whatever comes up. A click on what is dull, or only to be read, goes no further.
	{
		Us.Systems->SetAlert(EAlertState::Green); H.PickTab(ECornerTab::Tactical); P.Frames(Run); FHand Hand(P); const ULcarsButton* On = nullptr; const ULcarsButton* Dull = nullptr; D->EachButton([&](ULcarsButton& B, const FString& Name) { if (Name == TEXT("Yellow alert")) { On = &B; } if (!B.GetIsEnabled() && !Dull) { Dull = &B; } });
		if (TestTrue(TEXT("There are both"), On && Dull))
		{
			Hand.Over(Dull); TestTrue(TEXT("Dull, and all the same it keeps the click"), Hand.Press(EKeys::LeftMouseButton) && Hand.Press(EKeys::LeftMouseButton, true)); Hand.Release(EKeys::LeftMouseButton); const int32 Times = D->TimesBuilt();
			Hand.Over(On); Hand.Press(EKeys::LeftMouseButton); TestTrue(TEXT("Down on it"), On->IsPressed()); H.PickTab(ECornerTab::Systems); P.Frames(Run, 0.3f); TestEqual(TEXT("Another tab comes up, and waits"), D->TimesBuilt(), Times);
			Hand.Release(EKeys::LeftMouseButton); TestTrue(TEXT("The click is what it was"), Us.Systems->GetAlert() == EAlertState::Yellow); P.Frames(Run, 0.3f); TestTrue(TEXT("and now the tab is up"), D->TimesBuilt() > Times);
		}
	}
	// A long text keeps to its rows, however long, and is set as it is written.
	// (The display is given it, and does not read the ship.)
	UOrderWidget::StandInShip = nullptr;
	for (const int32 Lines : { 1, 2, 3 })
	{
		FCornerReadout R; R.bUp = R.bTabs = true; R.Tab = ECornerTab::Mission; FString Long; for (int32 i = 0; i < 12; ++i) { Long += TEXT("The Long Haul has been adrift for nine days, and somebody aboard is still answering. "); } R.Prose(Lines, Long, Lcars::Ink); while (R.Height() < SlonkCorner::Rows) { R.Row().Add(FCornerCell(TEXT("Under it"), FString(), Lcars::Ink)); }
		P.Frames([&](float Dt) { D->Show(R); D->Advance(Dt); }); Whole(*this, *D, R, FString::Printf(TEXT("A long text in %d rows"), Lines));
	}
	UOrderWidget::StandInShip = &Us;
	// Loading, there is none of it. (By its own clock, as the game has it.)
	if (IConsoleVariable* Loading = IConsoleManager::Get().FindConsoleVariable(TEXT("slonk.UI.Loading")))
	{
		const float Was = Loading->GetFloat(); auto Tick = [&](float Dt) { D->NativeTick(FGeometry(), Dt); }; P.Frames(Tick); TestTrue(TEXT("There"), D->IsShown()); Loading->Set(0.5f, ECVF_SetByCode); P.Frames(Tick); TestFalse(TEXT("Not on the loading screen"), D->IsShown()); Loading->Set(Was, ECVF_SetByCode); P.Frames(Tick); TestTrue(TEXT("and there again"), D->IsShown());
	}
	// A ship called: she is on the channel, and what can be said to her is there; said, she answers.
	H.PickTab(ECornerTab::Comms); P.Frames(Run); TestTrue(TEXT("Hailed"), D->PressNamed(TEXT("Hail the Long Haul")) && H.OnChannel == Haul && SlonkCorner::Channel(Us) == Haul->Conduct); P.Frames(Run); TestTrue(TEXT("Her name at the head"), Now().Rows[0].Cells[0].Text.StartsWith(TEXT("Long Haul")) && Now().Rows[0].Cells[1].Thing == Haul);
	bool bSaid = false; for (const FCornerRow& R : Now().Rows) { for (const FCornerCell& C : R.Cells) { if (C.Order.Is(TEXT("hail.say")) && !bSaid) { bSaid = true; TestTrue(*FString::Printf(TEXT("\"%s\" said"), *C.Text), D->PressNamed(C.Text)); } } } TestTrue(TEXT("Something could be said"), bSaid); P.Frames(Run);
	TestTrue(*FString::Printf(TEXT("She answers: %s"), *Haul->Conduct->GetLastWords()), !Haul->Conduct->GetLastWords().IsEmpty() && Now().Rows[1].Cells[0].Text.Contains(Haul->Conduct->GetLastWords()));
	TestTrue(TEXT("The channel closed"), D->PressNamed(TEXT("Close the channel")) && !H.OnChannel.IsValid() && !SlonkCorner::Channel(Us) && SlonkOrders::Why(Us, SlonkOrders::FOrder(TEXT("hail.close"))).Contains(TEXT("no channel"))); P.Frames(Run); TestTrue(TEXT("and the others are there to be called"), Now().Rows[0].Cells[0].Text.StartsWith(TEXT("Hail ")));
	// One of ours, with us: everything that she can be told is there.
	{
		FHelmStage K(TEXT("SlonkCornerMate"), 1.f); AProceduralStarship* Hood = K.Add(EStarshipClass::Excelsior, TEXT("USS Hood"), FVector(0.0, 4.0, 0.0)); K.Us->Company->Ask(*Hood); for (int32 i = 0; i < 600 && !Hood->Conduct->IsBeside(); ++i) { K.Us->Company->TickComponent(0.05f, LEVELTICK_All, nullptr); Hood->Tick(0.05f); }
		K.Hud->GetNavObjects(true); K.Hud->OnChannel = Hood;
		for (ELcarsTypeface Face : { ELcarsTypeface::Lcars, ELcarsTypeface::Condensed, ELcarsTypeface::Standard })
		{
			FPart Q(K, UCornerDisplay::StaticClass(), FVector2D(1920.0, 1080.0), Face); UCornerDisplay* C = CastChecked<UCornerDisplay>(Q.Its); K.Hud->PickTab(ECornerTab::Comms); FCornerReadout R; Q.Frames([&](float Dt) { R = FCornerReadout(); K.Hud->ReadCorner(R); C->Show(R); C->Advance(Dt); });
			int32 Told = 0; for (const FCornerRow& W : R.Rows) { for (const FCornerCell& X : W.Cells) { Told += X.Order.Is(TEXT("company.order")) ? 1 : 0; } } TestEqual(*FString::Printf(TEXT("%s: all five orders"), Lcars::TypefaceName(Face)), Told, (int32)SlonkAid::EOrder::Count); TestTrue(TEXT("in the room there is"), R.Height() <= SlonkCorner::Rows); Whole(*this, *C, R, FString::Printf(TEXT("%s, with us"), Lcars::TypefaceName(Face)));
		}
	}
	// However it stands between us and a Klingon, all that can be said to him is there, and how he is.
	{
		FHelmStage K(TEXT("SlonkCornerTalk"), 1.f); AProceduralStarship* D7 = K.Add(EStarshipClass::D7, TEXT("Kesh'dar of the House of Mogh"), FVector(25.0, 0.0, 0.0)); K.Hud->GetNavObjects(true); TSet<FString> Words;
		auto Look = [&](const TCHAR* How, EMood Mood)
		{
			K.Hud->OnChannel = D7; if (!TestTrue(*FString::Printf(TEXT("%s (%d)"), How, (int32)K.Mood(D7)), K.Mood(D7) == Mood)) { return; }
			for (ELcarsTypeface Face : { ELcarsTypeface::Lcars, ELcarsTypeface::Condensed, ELcarsTypeface::Standard })
			{
				FPart Q(K, UCornerDisplay::StaticClass(), FVector2D(1920.0, 1080.0), Face); UCornerDisplay* C = CastChecked<UCornerDisplay>(Q.Its); K.Hud->PickTab(ECornerTab::Comms); FCornerReadout R; Q.Frames([&](float Dt) { R = FCornerReadout(); K.Hud->ReadCorner(R); C->Show(R); C->Advance(Dt); });
				Whole(*this, *C, R, FString::Printf(TEXT("%s, %s"), Lcars::TypefaceName(Face), How)); if (TestTrue(*FString::Printf(TEXT("%s: he is on the channel (%s)"), How, R.Rows.Num() ? *R.Rows[0].Cells[0].Text : TEXT("no rows")), R.Rows.Num() > 1 && R.Rows[0].Cells.Num() == 3 && R.Rows[0].Cells[1].Thing == D7 && R.Rows[0].Cells[2].Order.Is(TEXT("hail.close")))) { Words.Add(R.Rows[0].Cells[0].Value); }
			}
		};
		auto Go = [&](float Seconds) { K.Run(Seconds, [&]() { K.Us->Watch->TickComponent(0.05f, LEVELTICK_All, nullptr); }); };
		Go(1.f); Look(TEXT("At peace"), EMood::Calm); K.Us->Weapons->LockedTarget = D7; Go(6.f); Look(TEXT("He asks why"), EMood::Warning); K.Hit(D7, 40.f); Go(0.5f); Look(TEXT("He fights"), EMood::Fighting);
		AddInfo(TEXT("How he is: ") + FString::Join(Words, TEXT(", "))); TestTrue(TEXT("Another word for each"), Words.Num() >= 3);
	}
	// While we talk to one ship another has something to say to us: she can be seen to wait, and be turned to. A call that is closed stays
	// closed till she has something new to say; whoever has gone is off the channel; and one that has struck asks for nothing.
	{
		FHelmStage K(TEXT("SlonkCornerWaits"), 1.f); AProceduralStarship* Trader = K.Add(EStarshipClass::Freighter, TEXT("Long Haul"), FVector(20.0, 0.0, 0.0)); AProceduralStarship* D7 = K.Add(EStarshipClass::D7, TEXT("Kesh'dar"), FVector(25.0, 3.0, 0.0)); AStarshipHUD& Hud = *K.Hud; Hud.GetNavObjects(true);
		auto Go = [&](float Seconds) { K.Run(Seconds, [&]() { K.Us->Watch->TickComponent(0.05f, LEVELTICK_All, nullptr); }); }; auto Read = [&]() { FCornerReadout R; Hud.ReadCorner(R); return R; }; auto Give = [&](const TCHAR* Id, AActor* Of = nullptr) { return SlonkOrders::Give(*K.Us, SlonkOrders::FOrder(Id, Of)); };
		auto Calls = [&](ECornerTab T) { return SlonkCorner::Needs(*K.Us).ContainsByPredicate([T](const SlonkCorner::FNeed& N) { return N.Tab == T; }); };
		Go(1.f); TestFalse(TEXT("Nobody needs anything"), Calls(ECornerTab::Comms) || Calls(ECornerTab::Tactical)); TestTrue(TEXT("The trader called"), Give(TEXT("hail.open"), Trader)); K.Us->Weapons->LockedTarget = D7; Go(6.f); K.Us->Weapons->ClearTarget();
		if (TestTrue(TEXT("The Klingon asks what we are about"), SlonkCorner::Waits(*D7->Conduct)))
		{
			TestTrue(TEXT("Comms has something that will not wait"), Calls(ECornerTab::Comms)); TestTrue(TEXT("We are still talking to the trader"), SlonkCorner::Channel(*K.Us) == Trader->Conduct); const FCornerReadout R = Read(); TestTrue(TEXT("and he is over her, waiting"), R.Rows[0].Cells[0].Order.Is(TEXT("hail.open")) && R.Rows[0].Cells[0].Order.Of == D7 && R.Rows[0].Cells[0].Value.StartsWith(TEXT("waiting")) && R.Rows[1].Cells[1].Thing == Trader && R.Height() <= SlonkCorner::Rows);
			TestTrue(TEXT("Closed, it is he"), Give(TEXT("hail.close")) && SlonkCorner::Channel(*K.Us) == D7->Conduct); TestTrue(TEXT("Closed again, it is nobody"), Give(TEXT("hail.close")) && !SlonkCorner::Channel(*K.Us)); SlonkCorner::Tend(*K.Us); TestTrue(TEXT("and stays so, while he waits"), !SlonkCorner::Channel(*K.Us) && Hud.HungUp.Contains(D7));
			const FCornerReadout L = Read(); TestTrue(TEXT("On the list he is told from the others"), L.Rows.ContainsByPredicate([&](const FCornerRow& W) { return W.Cells[0].Order.Of == D7 && W.Cells[0].Value.StartsWith(TEXT("waiting")); }));
			// Answered from the list, he is on the channel from then on, whatever he says to it.
			SlonkOrders::FOrder Say(TEXT("hail.say"), D7, (double)(int32)SlonkMind::EHail::Peace); TestTrue(TEXT("Answered"), SlonkOrders::Give(*K.Us, Say) && Hud.OnChannel == D7 && SlonkCorner::Channel(*K.Us) == D7->Conduct); Go(1.f); TestTrue(TEXT("and still on it"), SlonkCorner::Channel(*K.Us) == D7->Conduct);
		}
		const FVector Was = D7->GetActorLocation(); D7->SetActorLocation(FVector(9.0e8, 0.0, 0.0)); Go(0.2f); SlonkCorner::Tend(*K.Us); D7->SetActorLocation(Was); Go(0.2f); TestTrue(TEXT("Gone out of hail and back: off the channel"), Hud.OnChannel != D7);
		// More are within hail than there are rows: the one we have locked is among them, however far off she is.
		{
			FHelmStage Q(TEXT("SlonkCornerHail"), 1.f); AProceduralStarship* Far = nullptr; for (int32 i = 0; i < 9; ++i) { Far = Q.Add(EStarshipClass::Freighter, *FString::Printf(TEXT("Barge %c"), TEXT('A') + i), FVector(20.0 + 2.0 * i, 3.0 * i, 0.0)); } Q.Hud->GetNavObjects(true); Q.Hud->PickTab(ECornerTab::Comms);
			auto Listed = [&](const AActor* A) { FCornerReadout R; Q.Hud->ReadCorner(R); return R.Rows.ContainsByPredicate([A](const FCornerRow& W) { return W.Cells[0].Order.Is(TEXT("hail.open")) && W.Cells[0].Order.Of == A; }); };
			TestFalse(TEXT("The farthest has no row"), Listed(Far)); Q.Us->Weapons->LockedTarget = Far; TestTrue(TEXT("Locked on, she has"), Listed(Far)); Q.Us->Weapons->LockedTarget = nullptr; TestTrue(TEXT("and keeps it"), Listed(Far));
		}
		// Two that wait, and both calls closed: neither comes back for the other's sake, nor for that of a trader who is called meanwhile.
		{
			AProceduralStarship* One = K.Add(EStarshipClass::D7, TEXT("Mok'bara"), FVector(23.0, -4.0, 0.0), 12); AProceduralStarship* Two = K.Add(EStarshipClass::D7, TEXT("Dak'ruun"), FVector(24.0, 4.0, 0.0), 11); K.World->SpawnActor<ASpaceTraffic>(); D7->SetActorLocation(FVector(9.0e8, 0.0, 0.0)); Go(0.5f); Hud.GetNavObjects(true);
			// (Somebody whom nobody sees has been after us since before any of it: with our hands full she would keep away.)
			FRandomStream Rng(3); USnareComponent* Dark = K.Us->Snares; Dark->Clear(); TestTrue(TEXT("Somebody follows us"), Dark->Set(SlonkSnare::EKind::Shadow, Rng, true)); for (int32 i = 0; i < 4000 && !Dark->HasSuspicion(); ++i) { Dark->Run(0.1f); } TestTrue(TEXT("and the bridge suspects it"), Dark->HasSuspicion());
			auto Both = [&]() { return SlonkCorner::Waits(*One->Conduct) && SlonkCorner::Waits(*Two->Conduct); }; for (int32 i = 0; i < 4 && !Both(); ++i) { K.Us->Weapons->LockedTarget = i % 2 ? One : Two; Go(3.5f); } K.Us->Weapons->ClearTarget(); Hud.HungUp.Reset(); Hud.OnChannel = nullptr;
			const bool bOne = SlonkCorner::Waits(*One->Conduct), bTwo = SlonkCorner::Waits(*Two->Conduct);
			if (TestTrue(*FString::Printf(TEXT("Both of them wait (%d %d)"), bOne, bTwo), bOne && bTwo))
			{
				TestTrue(TEXT("Both closed"), Give(TEXT("hail.close")) && Give(TEXT("hail.close"))); SlonkCorner::Tend(*K.Us); TestTrue(TEXT("and nobody is on the channel"), !SlonkCorner::Channel(*K.Us) && Hud.HungUp.Num() == 2); const FCornerReadout R = Read(); TestTrue(TEXT("The list is there"), R.Rows[0].Cells[0].Text.StartsWith(TEXT("Hail ")));
				TestTrue(TEXT("The trader called, and closed"), Give(TEXT("hail.open"), Trader) && SlonkCorner::Channel(*K.Us) == Trader->Conduct && Give(TEXT("hail.close"))); TestTrue(TEXT("and still nobody is"), !SlonkCorner::Channel(*K.Us)); TestTrue(TEXT("One of the two called: it is he"), Give(TEXT("hail.open"), Two) && SlonkCorner::Channel(*K.Us) == Two->Conduct && !Hud.HungUp.Contains(Two) && Hud.HungUp.Contains(One));
			}
			// He fights, the other waits, and somebody is out there that cannot be seen: all of it is there, and the call for help too.
			K.Hit(Two, 30.f); Go(0.5f); Hud.OnChannel = Two;
			Hud.PickTab(ECornerTab::Comms); const FCornerReadout R = Read(); auto Has = [&](const TCHAR* Id) { return R.Rows.ContainsByPredicate([&](const FCornerRow& W) { return W.Cells.ContainsByPredicate([&](const FCornerCell& X) { return X.Order.Is(Id); }); }); };
			AddInfo(FString::Printf(TEXT("%d rows; the other %s; a suspicion: %d; he is %d"), R.Height(), SlonkCorner::Waits(*One->Conduct) ? TEXT("waits") : TEXT("does not wait"), Dark->HasSuspicion(), (int32)K.Mood(Two)));
			TestTrue(*FString::Printf(TEXT("%d rows, and in them the call for help and the one to whoever is there"), R.Height()), R.Height() <= SlonkCorner::Rows && Has(TEXT("help.call")) && Has(TEXT("dark.callout")) && Has(TEXT("hail.say")) && Has(TEXT("board")));
			for (ELcarsTypeface Face : { ELcarsTypeface::Lcars, ELcarsTypeface::Condensed, ELcarsTypeface::Standard }) { FPart Q(K, UCornerDisplay::StaticClass(), FVector2D(1920.0, 1080.0), Face); UCornerDisplay* W = CastChecked<UCornerDisplay>(Q.Its); Q.Frames([&](float Dt) { W->Show(R); W->Advance(Dt); }); Whole(*this, *W, R, FString::Printf(TEXT("%s, all of it at once"), Lcars::TypefaceName(Face))); }
			Dark->Clear(); Hud.OnChannel = nullptr; Two->SetActorLocation(FVector(9.0e8, 0.0, 0.0)); Go(0.2f);
		}
		// He fights, and is a threat; a second is another.
		K.Hit(D7, 30.f); Go(4.f); TestTrue(TEXT("A threat"), Calls(ECornerTab::Tactical)); const int32 One = SlonkCorner::Needs(*K.Us).Num(); AProceduralStarship* Other = K.Add(EStarshipClass::D7, TEXT("Vor'nak"), FVector(26.0, -3.0, 0.0), 9); K.Hit(Other, 30.f); Go(4.f); TestTrue(TEXT("Two of them"), SlonkCorner::Needs(*K.Us).Num() > One);
	}
	// One that has struck waits for our mercy, and not for an answer: she calls nobody to the board, and can be told what there is to tell her.
	{
		FHelmStage K(TEXT("SlonkCornerStruck"), 1.f); AProceduralStarship* Pirate = K.Add(EStarshipClass::OrionPirate, TEXT("Fair Share"), FVector(30.0, 0.0, 0.0)); K.Hud->GetNavObjects(true); auto Go = [&](float Seconds) { K.Run(Seconds, [&]() { K.Us->Watch->TickComponent(0.05f, LEVELTICK_All, nullptr); }); };
		K.Hit(Pirate, 10.f); Go(0.5f); Pirate->Shields = 0.f; Pirate->Health = Pirate->MaxHealth * 0.12f; for (int32 i = 0; i < 20 && K.Mood(Pirate) != EMood::Yielded; ++i) { K.Hit(Pirate, 0.5f); Go(0.3f); }
		if (TestTrue(TEXT("She strikes"), K.Mood(Pirate) == EMood::Yielded)) { TestFalse(TEXT("and waits for no answer"), SlonkCorner::Waits(*Pirate->Conduct) || SlonkCorner::Needs(*K.Us).ContainsByPredicate([](const SlonkCorner::FNeed& N) { return N.Tab == ECornerTab::Comms; })); K.Hud->OnChannel = Pirate; K.Hud->PickTab(ECornerTab::Comms); FCornerReadout R; K.Hud->ReadCorner(R); TestTrue(*FString::Printf(TEXT("How she is: %s"), R.Rows.Num() ? *R.Rows[0].Cells[0].Value : TEXT("no rows")), R.Rows.Num() > 2 && !R.Rows[0].Cells[0].Value.IsEmpty() && !R.Rows[0].Cells[0].Value.StartsWith(TEXT("waiting"))); }
	}
	// Something more of the same kind, long after the captain has turned to something else: it comes up for that.
	{
		using enum ECornerTab; const uint32 Fight = FCornerTurn::Bit(Tactical); FCornerTurn C; C.Tick(0.1f, Fight, true); C.Pick(Systems); for (int32 i = 0; i < 600; ++i) { C.Tick(0.1f, Fight, true); } TestTrue(TEXT("The first was put off"), C.Now() == Systems); C.Tick(0.1f, Fight, true, Fight); TestTrue(TEXT("The second is news"), C.Now() == Tactical && C.IsCalled());
		FCornerTurn B; B.Tick(0.1f, Fight, true); B.Pick(Systems); B.Tick(0.1f, Fight, true, Fight); TestTrue(TEXT("but not in the middle of something"), B.Now() == Systems && B.Calls(Tactical));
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

/** A drawing: every word is on it, whole, but for names, and none is over another; and every button has a place of its own under the pointer. */
static void Drawn(FAutomationTestBase& T, const UCornerDisplay& D, const FCornerReadout& R, const TArray<FString>& Names, const FString& On)
{
	const FOkudaInk& Pen = D.PictureWidget()->Last(); if (!T.TestTrue(*FString::Printf(TEXT("%s: it is drawn (%d words, %d corners)"), *On, Pen.Words.Num(), Pen.Points.Num()), Pen.Words.Num() > 0 && Pen.Points.Num() > 100)) { return; }
	int32 Off = 0; FVector2f Worst = FVector2f::ZeroVector; for (const FOkudaInk::FPoint& P : Pen.Points) { if (P.At.X < -1.f || P.At.Y < -1.f || P.At.X > UFlightDisplay::MapW + 1.f || P.At.Y > UFlightDisplay::MapH + 1.f) { ++Off; Worst = P.At; } } T.TestTrue(*FString::Printf(TEXT("%s: all of it is on the display (%d corners are not, one at %.0f, %.0f)"), *On, Off, Worst.X, Worst.Y), Off == 0);
	for (int32 i = 0; i < Pen.Words.Num(); ++i)
	{
		const FOkudaInk::FWord& W = Pen.Words[i]; const FSlateRect& B = W.Box; T.TestTrue(*FString::Printf(TEXT("%s: \"%s\" is on the display (%.0f to %.0f, %.0f to %.0f)"), *On, *W.Text, B.Left, B.Right, B.Top, B.Bottom), B.Left >= -0.5f && B.Right <= UFlightDisplay::MapW + 0.5f && B.Top >= -0.5f && B.Bottom <= UFlightDisplay::MapH + 0.5f);
		// (By the renderer's own word for it, at the size that it has on the screen.)
		const float Broad = (float)FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(W.Text, W.Font, Pen.Pixels).X / Pen.Pixels; if (Broad > B.Right - B.Left + 1.f || (W.Room > 0.f && Broad > W.Room + 1.f)) { T.AddError(FString::Printf(TEXT("%s: \"%s\" is %.1f broad on the screen, and was taken for %.1f (room for %.0f)"), *On, *W.Text, Broad, B.Right - B.Left, W.Room)); }
		if (W.bCut && !Names.ContainsByPredicate([&](const FString& N) { return W.Full.Contains(N); })) { T.AddError(FString::Printf(TEXT("%s: \"%s\" is all that there is of \"%s\" (room for %.0f)"), *On, *W.Text, *W.Full, W.Room)); }
		for (int32 j = 0; j < i; ++j) { const FSlateRect& A = Pen.Words[j].Box; const float X = FMath::Min(A.Right, B.Right) - FMath::Max(A.Left, B.Left), Y = FMath::Min(A.Bottom, B.Bottom) - FMath::Max(A.Top, B.Top); if (X > 1.f && Y > 1.f) { T.AddError(FString::Printf(TEXT("%s: \"%s\" is over \"%s\" (by %.0f and %.0f)"), *On, *W.Text, *Pen.Words[j].Text, X, Y)); } }
	}
	for (int32 i = 0; i < R.Things.Num(); ++i)
	{
		const FCornerCell& C = R.Things[i]; if (!C.IsButton()) { continue; } int32 Met = 0; bool bThere = false;
		for (const FOkudaInk::FSpot& S : Pen.Spots) { bThere |= S.Which == i; } for (float X = 1.f; X < UFlightDisplay::MapW; X += 2.f) { for (float Y = 1.f; Y < UFlightDisplay::MapH; Y += 2.f) { const FOkudaInk::FSpot* S = Pen.SpotAt(FVector2f(X, Y)); Met += S && S->Which == i ? 1 : 0; } }
		// (Of a crowd at one place on a scope only the first can be met. A button has a place to itself.)
		T.TestTrue(*FString::Printf(TEXT("%s: \"%s %s\" can be clicked (%d square units)"), *On, *C.Text, *C.Order.Id.ToString(), Met * 4), bThere && (Met >= 20 || (C.Look == ECornerLook::Part && (C.Order.Of.IsValid() || C.Thing.IsValid()))));
	}
}

/** Whatever can be ordered on the rows can be on the drawing. */
static void SameOrders(FAutomationTestBase& T, AStarshipHUD& H, const FString& On)
{
	FCornerReadout Words, Picture; H.CornerDrawnForTest = false; H.ReadCorner(Words); H.CornerDrawnForTest = true; H.ReadCorner(Picture); int32 N = 0; T.TestTrue(*(On + TEXT(": the one in words, the other drawn")), !Words.bDrawn && Words.Rows.Num() > 0 && Picture.bDrawn && Picture.Rows.Num() == 0 && Picture.Picture);
	for (const FCornerRow& R : Words.Rows) { for (const FCornerCell& C : R.Cells)
	{
		if (C.Order.Id.IsNone()) { continue; } ++N; const FCornerCell* As = Picture.Its([&](const FCornerCell& X) { return X.Order == C.Order; });
		// (Not needed: the board that has the rest of a list, where all of them are drawn; a lock to let go, when there is none. What is out
		// of the scanners' reach has instead all that can be ordered of it.)
		if (!As && ((C.Order.Is(TEXT("board")) && C.Value.EndsWith(TEXT(" more"))) || (C.bDull && C.Order.Is(TEXT("target.clear"))))) { continue; }
		if (!As && C.bDull && C.Order.Is(TEXT("scan.this"))) { T.TestNotNull(*FString::Printf(TEXT("%s: \"%s\" is there to be asked about"), *On, *C.Text), Picture.Its([&](const FCornerCell& X) { return X.Thing == C.Order.Of; })); continue; }
		if (T.TestNotNull(*FString::Printf(TEXT("%s: \"%s\" (%s) is there"), *On, *C.Text, *C.Order.Id.ToString()), As)) { T.TestEqual(*FString::Printf(TEXT("%s: \"%s\" is as dull"), *On, *C.Text), As->bDull, C.bDull); if (!C.Order.Is(TEXT("target.clear"))) { T.TestEqual(*FString::Printf(TEXT("%s: \"%s\" is as lit"), *On, *C.Text), As->bLit, C.bLit); } }
	} }
	T.TestTrue(*FString::Printf(TEXT("%s: there were some (%d)"), *On, N), N > 0);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkPointerDrawnTest, "Slonk.Pointer.Drawn", SLONK_TEST_FLAGS)
bool FSlonkPointerDrawnTest::RunTest(const FString& Parameters)
{
	using namespace SlonkPointerHelpers;
	FHelmStage M(TEXT("SlonkDrawn"), 1.f); AStarshipPawn& Us = *M.Us; AStarshipHUD& H = *M.Hud; H.CornerDrawnForTest = true;
	AProceduralStarship* Haul = M.Add(EStarshipClass::Freighter, TEXT("Long Haul"), FVector(20.0, 3.0, 0.0)); AProceduralStarship* Hood = M.Add(EStarshipClass::Excelsior, TEXT("USS Hood"), FVector(-40.0, 30.0, 0.0), 5); AProceduralStarship* Kesh = M.Add(EStarshipClass::D7, TEXT("Kesh'dar of the House of Mogh"), FVector(4.0, -60.0, 25.0), 6); M.Add(EStarshipClass::Miranda, TEXT("USS Reliance the seventh of her name"), FVector(-15.0, -12.0, 0.0), 7);
	APlanetBody* World = M.World->SpawnActor<APlanetBody>(FVector(6.0e9, 1.5e9, 0.0), FRotator::ZeroRotator); World->RadiusKm = 6000.f; H.GetNavObjects(true); for (int32 i = 0; i < 40; ++i) { Us.Watch->TickComponent(0.05f, LEVELTICK_All, nullptr); }
	const TArray<FString> Names = { TEXT("KESH'DAR"), TEXT("RELIANCE"), TEXT("LONG HAUL"), TEXT("HOOD") };
	auto Now = [&]() { FCornerReadout R; H.ReadCorner(R); return R; };
	struct FCase { const TCHAR* Name; ECornerTab Tab; TFunction<void()> Set; }; const TArray<FCase> Cases =
	{
		{ TEXT("nobody locked"), ECornerTab::Tactical, [&] { Us.Weapons->ClearTarget(); } }, { TEXT("a Klingon locked, a shield down to a third"), ECornerTab::Tactical, [&] { Us.Weapons->LockedTarget = Kesh; Us.ShieldFacing[0] = Us.ShieldFacingMax[0] * 0.3f; Us.Systems->ReinforceShields(3); } },
		{ TEXT("all in order"), ECornerTab::Systems, [&] { Us.Weapons->ClearTarget(); } }, { TEXT("the torpedoes first"), ECornerTab::Systems, [&] { Us.Systems->SetRepairPriority(EShipSystem::Torpedoes); } },
		{ TEXT("no channel"), ECornerTab::Comms, [&] { H.OnChannel = nullptr; } }, { TEXT("the Klingon called"), ECornerTab::Comms, [&] { H.OnChannel = Kesh; } }, { TEXT("the freighter called"), ECornerTab::Comms, [&] { H.OnChannel = Haul; } },
		{ TEXT("nothing scanned"), ECornerTab::Science, [&] { H.OnChannel = nullptr; } }, { TEXT("no mission"), ECornerTab::Mission, [&] {} },
	};
	for (const FCase& C : Cases) { C.Set(); H.PickTab(C.Tab); SameOrders(*this, H, FString::Printf(TEXT("%s, %s"), SlonkCorner::TabName(C.Tab), C.Name)); }
	// (Windows of 1080, 720 and 2160 lines: the display is as large on all of them, and its type has as many pixels as there are.)
	for (const FVector2D& Size : { FVector2D(1920.0, 1080.0), FVector2D(1280.0, 720.0), FVector2D(3840.0, 2160.0) }) { for (ELcarsTypeface Face : { ELcarsTypeface::Lcars, ELcarsTypeface::Condensed, ELcarsTypeface::Standard })
	{
		FPart P(M, UCornerDisplay::StaticClass(), Size, Face); P.Scale = (float)Size.Y / 1080.f; UCornerDisplay* D = CastChecked<UCornerDisplay>(P.Its); auto Run = [&](float Dt) { D->Show(Now()); D->Advance(Dt); };
		for (const FCase& C : Cases)
		{
			const FString On = FString::Printf(TEXT("%.0f x %.0f, %s, %s, %s"), Size.X, Size.Y, Lcars::TypefaceName(Face), SlonkCorner::TabName(C.Tab), C.Name); C.Set(); H.PickTab(C.Tab); P.Frames(Run); const FSlateRect Rail = FPart::RectOf(D->RailWidget()), F = FPart::RectOf(D->PictureWidget());
			TestTrue(*FString::Printf(TEXT("%s: it stands beside the tabs, as large as the rows (%.0f, %.0f)"), *On, F.GetSize().X, F.GetSize().Y), F.Right <= Rail.Left && FMath::IsNearlyEqual(F.GetSize().Y, UFlightDisplay::MapH * P.Scale, 1.f) && FMath::IsNearlyEqual(F.GetSize().X, UFlightDisplay::MapW * P.Scale, 1.f)); Drawn(*this, *D, Now(), Names, On);
			// Figures change and nothing is made again.
			const int32 Times = D->TimesBuilt(); Us.ShieldFacing[2] = 40.f + (float)(int32)C.Tab; P.Frames(Run, 0.2f); TestEqual(*(On + TEXT(": the same display")), D->TimesBuilt(), Times);
		}
	} }

	auto Drawing = [](AStarshipPawn& Of, const FCornerReadout& R, float Pixels = 1.f) { FOkudaInk Pen(Pixels, 0.0); Pen.bMoves = false; SlonkCorner::Paint(Pen, R, &Of); return Pen; }; auto Says = [](const FOkudaInk& Pen, const TCHAR* What) { return Pen.Words.ContainsByPredicate([What](const FOkudaInk::FWord& W) { return W.Full.Contains(What); }); };
	// Nobody at all, one, and forty; and what a frame of it takes.
	for (const int32 Many : { 0, 1, 40 })
	{
		FHelmStage K(TEXT("SlonkDrawnMany"), 1.f); K.Hud->CornerDrawnForTest = true; TArray<FString> All; for (int32 i = 0; i < Many; ++i) { All.Add(FString::Printf(TEXT("Barge %d"), i)); const float a = i * 2.4f; K.Add(EStarshipClass::Freighter, *All.Last(), FVector(FMath::Cos(a), FMath::Sin(a), 0.1 * (i % 3)) * FMath::Pow(10.0, 0.5 + 0.09 * i)); All.Last().ToUpperInline(); } K.Hud->GetNavObjects(true); for (int32 i = 0; i < 40; ++i) { K.Us->Watch->TickComponent(0.05f, LEVELTICK_All, nullptr); }
		FPart Q(K, UCornerDisplay::StaticClass(), FVector2D(1920.0, 1080.0)); UCornerDisplay* E = CastChecked<UCornerDisplay>(Q.Its);
		for (const ECornerTab T : { ECornerTab::Tactical, ECornerTab::Systems, ECornerTab::Comms, ECornerTab::Science, ECornerTab::Mission })
		{
			K.Hud->PickTab(T); FCornerReadout R; Q.Frames([&](float Dt) { R = FCornerReadout(); K.Hud->ReadCorner(R); E->Show(R); E->Advance(Dt); }, 0.2f); Drawn(*this, *E, R, All, FString::Printf(TEXT("%s with %d about"), SlonkCorner::TabName(T), Many));
			if (Many == 40) { for (const float Pixels : { 1.f, 2.f }) { Drawing(*K.Us, R, Pixels); const double From = FPlatformTime::Seconds(); for (int32 i = 0; i < 100; ++i) { Drawing(*K.Us, R, Pixels); } AddInfo(FString::Printf(TEXT("%s with forty about, %.0f pixels to a unit: %.3f ms a frame"), SlonkCorner::TabName(T), Pixels, (FPlatformTime::Seconds() - From) * 10.0)); } }
		}
	}
	// What is not known of a ship is not told by her drawing; nor is where she is once she has gone from sight, though the button be down on something.
	{
		FHelmStage K(TEXT("SlonkDrawnUnknown"), 1.f); K.Hud->CornerDrawnForTest = true; AProceduralStarship* Far = K.Add(EStarshipClass::D7, TEXT("Vor'nak"), FVector(9000.0, 0.0, 0.0)); K.Hud->GetNavObjects(true); for (int32 i = 0; i < 40; ++i) { K.Us->Watch->TickComponent(0.05f, LEVELTICK_All, nullptr); } K.Us->Weapons->LockedTarget = Far;
		auto Read = [&]() { K.Hud->PickTab(ECornerTab::Tactical); FCornerReadout R; K.Hud->ReadCorner(R); return R; }; const EContactKnown Known = UContactWatchComponent::KnownOf(K.Us, Far); TestTrue(*FString::Printf(TEXT("Far off she is not made out (%d)"), (int32)Known), Known < EContactKnown::Kind);
		{ const FOkudaInk Pen = Drawing(*K.Us, Read()); TestTrue(TEXT("It says so, and not how strong she is"), Says(Pen, TEXT("ot made out yet")) && Says(Pen, TEXT("not known")) && !Says(Pen, TEXT("Klingon")) && !Says(Pen, TEXT("KLINGON"))); }
		// (And when the watch has lost her altogether, though the lock is held.)
		Far->SetActorLocation(FVector(4.0e12, 0.0, 0.0)); for (int32 i = 0; i < 400 && UContactWatchComponent::KnownOf(K.Us, Far) != EContactKnown::Nothing; ++i) { K.Us->Watch->TickComponent(0.05f, LEVELTICK_All, nullptr); } { TestTrue(TEXT("Lost, and still locked"), UContactWatchComponent::KnownOf(K.Us, Far) == EContactKnown::Nothing && K.Us->Weapons->LockedTarget == Far); const FOkudaInk Pen = Drawing(*K.Us, Read()); TestTrue(TEXT("What she is is not told, but that she is out of sight"), Says(Pen, TEXT("ut of sight")) && !Says(Pen, TEXT("ot made out yet")) && !Says(Pen, TEXT("lingon")) && !Says(Pen, TEXT("KLINGON"))); }
		Far->SetActorLocation(FVector(3.0e6, 0.0, 0.0)); K.Hud->GetNavObjects(true); for (int32 i = 0; i < 400 && UContactWatchComponent::KnownOf(K.Us, Far) < EContactKnown::Kind; ++i) { K.Us->Watch->TickComponent(0.05f, LEVELTICK_All, nullptr); }
		const FCornerReadout Near = Read(); { const FOkudaInk Pen = Drawing(*K.Us, Near); TestTrue(TEXT("Near by she is"), !Says(Pen, TEXT("not known")) && Says(Pen, TEXT("lingon"))); }
		auto OnScope = [&](const FCornerReadout& R) { const FOkudaInk Pen = Drawing(*K.Us, R); return Pen.Spots.ContainsByPredicate([&](const FOkudaInk::FSpot& P) { const FCornerCell& C = R.Things[P.Which]; return C.Look == ECornerLook::Part && (C.Order.Of == Far || C.Thing == Far); }); };
		K.Hud->PickTab(ECornerTab::Science); FCornerReadout Reads; K.Hud->ReadCorner(Reads); TestTrue(TEXT("She is on both scopes"), OnScope(Near) && OnScope(Reads)); Far->bDark = true; TestFalse(TEXT("Dark, she is gone from a drawing that was read before"), OnScope(Near)); TestFalse(TEXT("and from the scanners' too"), OnScope(Reads)); Far->bDark = false;
		// (Dark within five kilometres she is a trace; farther off she is nothing, and a trace that was read is gone as well.)
		Far->SetActorLocation(FVector(4.0e5, 0.0, 0.0)); Far->bDark = true; const FCornerReadout Trace = Read(); auto Traced = [&]() { return Drawing(*K.Us, Trace).Words.ContainsByPredicate([](const FOkudaInk::FWord& W) { return W.Full == TEXT("DISTORTION") && W.At.X < 200.f; }); }; TestTrue(TEXT("A trace is on the scope"), Traced());
		// (And whoever can be clicked is over it: the farthest is drawn at the edge, where the traces are.)
		{
			AProceduralStarship* Barge = K.Add(EStarshipClass::Freighter, TEXT("Slow Barge"), FVector(600.0, 0.0, 0.0)); K.Hud->GetNavObjects(true); for (int32 i = 0; i < 40; ++i) { K.Us->Watch->TickComponent(0.05f, LEVELTICK_All, nullptr); } const FCornerReadout Both = Read(); const FOkudaInk Pen = Drawing(*K.Us, Both); const FOkudaInk::FSpot* Hers = Pen.Spots.FindByPredicate([&](const FOkudaInk::FSpot& P) { const FCornerCell& C = Both.Things[P.Which]; return P.bRing && C.Look == ECornerLook::Part && (C.Order.Of == Barge || C.Thing == Barge); });
			if (TestNotNull(TEXT("The barge is on the scope"), Hers)) { int32 Over = 0; for (const FOkudaInk::FSpot& P : Pen.Spots) { Over += P.bRing && &P != Hers && P.To < 10.f && FVector2f::Distance(P.At, Hers->At) < 9.f ? 1 : 0; } TestTrue(TEXT("with the trace about her"), Over > 0); TestTrue(TEXT("and it is she who is clicked"), Pen.SpotAt(Hers->At) == Hers); }
			Barge->Destroy(); K.Ships.Remove(Barge);
		}
		 Far->SetActorLocation(FVector(4.0e6, 0.0, 0.0)); TestFalse(TEXT("and is not when there is none"), Traced()); Far->bDark = false;
	}
	// What has just been scanned stays up for as long as it takes to read it; then the likeliest is there.
	{
		H.PickTab(ECornerTab::Science); auto About = [&]() { const FCornerReadout R = Now(); const FCornerCell* C = R.Its([](const FCornerCell& X) { return X.Look == ECornerLook::Edge && X.Thing.IsValid(); }); return C ? C->Thing.Get() : nullptr; }; const AActor* First = About(); TestTrue(TEXT("Somebody else is the likeliest"), First && First != Kesh);
		FString Why; Kesh->SetActorLocation(FVector(4.0e6, 0.0, 0.0)); if (TestTrue(*FString::Printf(TEXT("The scan is begun (%s)"), *Why), Us.Scanner->BeginScan(Kesh, Kesh->GetDisplayName(), Why)))
		{
			TestTrue(TEXT("It is about her"), About() == Kesh); for (int32 i = 0; i < 4000 && Us.Scanner->IsBusy(); ++i) { Us.Scanner->TickComponent(0.05f, LEVELTICK_All, nullptr); } TestTrue(TEXT("Done, and the scanners have let go of her"), !Us.Scanner->IsBusy() && !Us.Scanner->GetTarget()); TestTrue(TEXT("What was found is still up"), About() == Kesh);
			const double Was = M.World->TimeSeconds; M.World->TimeSeconds += 14.0; TestTrue(TEXT("A while later as well"), About() == Kesh); M.World->TimeSeconds += 2.0; TestTrue(TEXT("and then the next"), About() && About() != Kesh); M.World->TimeSeconds = Was; Us.Scanner->NoteOn(nullptr);
		}
	}
	// Landed, it is about the ground under us, which has an entry of its own in the log; and what was just read is told from the log though it be out of reach by now.
	{
		UScienceLogSubsystem* Log = NewObject<UScienceLogSubsystem>(NewObject<UGameInstance>()); Log->AddToRoot(); Log->InitForTest(); UScienceLogSubsystem::StandIn = Log; ON_SCOPE_EXIT { UScienceLogSubsystem::StandIn = nullptr; Log->RemoveFromRoot(); };
		APlanetBody* Moon = M.World->SpawnActor<APlanetBody>(FVector(-9.0e9, 2.0e9, 0.0), FRotator::ZeroRotator); Moon->RadiusKm = 1500.f; Moon->PlanetName = TEXT("Selene"); H.PickTab(ECornerTab::Science); H.GetNavObjects(true); Us.Scanner->NoteOn(nullptr);
		auto Note = [&](const APlanetBody& Of, const TCHAR* More, const TCHAR* Fact) { FScanRecord Is; Is.Label = Of.GetDisplayName() + More; Is.Key = UScienceScannerComponent::KeyFor(&Of, Is.Label); Is.Facts = { Fact }; Log->Add(Is); }; auto Tells = [&](const TCHAR* What) { return Says(Drawing(Us, Now()), What); };
		auto About = [&]() { const FCornerReadout R = Now(); const FCornerCell* C = R.Its([](const FCornerCell& X) { return X.Look == ECornerLook::Edge && X.Thing.IsValid(); }); return C ? C->Thing.Get() : nullptr; };
		Note(*World, TEXT(""), TEXT("Round from afar")); Us.Movement->bLanded = true; Us.Movement->GroundBody = World;
		TestTrue(TEXT("Landed, it is about the world that we stand on"), About() == World); TestTrue(TEXT("and its ground is not surveyed"), Tells(TEXT("ot surveyed yet")) && !Tells(TEXT("Round from afar")));
		FString Why; if (TestTrue(TEXT("The survey is begun"), Us.Scanner->BeginSurfaceSurvey(World, Why)))
		{
			TestTrue(TEXT("It is being done"), About() == World && Tells(TEXT("eing scanned")));
			// (What it finds is written down by us, to know it again.)
			UScienceLogSubsystem::StandIn = nullptr; for (int32 i = 0; i < 4000 && Us.Scanner->IsBusy(); ++i) { Us.Scanner->TickComponent(0.05f, LEVELTICK_All, nullptr); } UScienceLogSubsystem::StandIn = Log; Note(*World, TEXT(" surface"), TEXT("Basalt underfoot")); TestTrue(TEXT("and it is done"), !Us.Scanner->IsBusy() && About() == World && Tells(TEXT("asalt underfoot"))); Us.Movement->bLanded = false; Us.Movement->GroundBody = nullptr; TestTrue(TEXT("Off the ground again, what was found there is still up"), About() == World && Tells(TEXT("asalt underfoot"))); Us.Movement->bLanded = true; Us.Movement->GroundBody = World; Us.Scanner->NoteOn(nullptr); TestTrue(TEXT("and so it stays"), About() == World && Tells(TEXT("asalt underfoot")));
		}
		Note(*Moon, TEXT(""), TEXT("Craters on craters")); Us.Scanner->NoteOn(Moon); TestTrue(TEXT("A moon, read from the ground"), About() == Moon && Tells(TEXT("raters on craters")) && !Tells(TEXT("ot surveyed yet")));
		Us.Movement->bLanded = false; Us.Movement->GroundBody = nullptr; Moon->SetActorLocation(FVector(-9.0e14, 0.0, 0.0)); H.GetNavObjects(true); TestFalse(TEXT("Far behind us it is not about"), SlonkCorner::ThingsAbout(Us).ContainsByPredicate([&](const SlonkCorner::FThing& X) { return X.A == Moon; })); TestTrue(TEXT("and what was read of it is still up"), About() == Moon && Tells(TEXT("raters on craters")) && Tells(TEXT("SELENE")));
		Us.Scanner->NoteOn(nullptr); Moon->Destroy(); H.GetNavObjects(true);
	}
	// In the shuttle it is the shuttle.
	{
		AShuttlecraftPawn* Boat = M.World->SpawnActor<AShuttlecraftPawn>(FVector(0.0, 0.0, 1.0e6), FRotator::ZeroRotator); H.PickTab(ECornerTab::Map); H.LayMapForTest(); FCornerReadout R; SlonkCorner::DrawMap(H, Boat, R); const FOkudaInk Pen = Drawing(*Boat, R); TestTrue(TEXT("The shuttle, on the map"), Says(Pen, TEXT("SHUTTLE")) && !Says(Pen, TEXT("ENTERPRISE")));
		// (Every corner of an outline is on the drawing of the one, and is not on that of the other.)
		auto Lines = [](const FOkudaInk& Pen, const FHullDrawing& Hull, const FVector2f& At, float Long, bool bUp) { int32 N = 0; for (const FVector2f& V : Hull.Points) { const FVector2f Is = FOkudaInk::OnShip(At, Long, bUp, V); N += Pen.Points.ContainsByPredicate([&](const FOkudaInk::FPoint& Q) { return Q.At.Equals(Is, 0.02f); }) ? 1 : 0; } return (float)N / Hull.Points.Num(); };
		for (AStarshipPawn* Craft : { &Us, (AStarshipPawn*)Boat })
		{
			// (Her rooms are laid out as the game begins; without them there is nothing on her drawing.)
			Craft->Systems->BuildCompartments(); TestTrue(TEXT("She has rooms"), Craft->Systems->GetCompartments().Num() > 10); for (const FCompartment& Room : Craft->Systems->GetCompartments()) { const float Long = Craft->GetShipLengthCm(); TestTrue(*FString::Printf(TEXT("%s: %s is aboard (%.2f of her length from the middle, %.2f up)"), Craft == Boat ? TEXT("The shuttle") : TEXT("The ship"), *Room.Name, Room.Center.X / Long, Room.Center.Z / Long), FMath::Abs(Room.Center.X) < Long * 0.55f && FMath::Abs(Room.Center.Z) < Long * 0.3f); }
			const bool bBoat = Craft == Boat; FCornerReadout Above, Side; SlonkCorner::Draw(*Craft, ECornerTab::Tactical, Above); SlonkCorner::Draw(*Craft, ECornerTab::Systems, Side); const FOkudaInk A = Drawing(*Craft, Above), B = Drawing(*Craft, Side); const FVector2f Mid(107.f, 112.f), Flank(UFlightDisplay::MapW * 0.5f, 47.f);
			for (const FOkudaInk* Its : { &A, &B }) { int32 Off = 0; for (const FOkudaInk::FPoint& P : Its->Points) { Off += P.At.X < -1.f || P.At.Y < -1.f || P.At.X > UFlightDisplay::MapW + 1.f || P.At.Y > UFlightDisplay::MapH + 1.f ? 1 : 0; } TestEqual(*FString::Printf(TEXT("%s, %s: corners that are off the display"), bBoat ? TEXT("The shuttle") : TEXT("The ship"), Its == &A ? TEXT("from above") : TEXT("from the side")), Off, 0); }
			const float Ship = Lines(A, FHullDrawing::Plan(), Mid, 78.f, true), Shuttle = Lines(A, FHullDrawing::ShuttlePlan(), Mid, 78.f, true), ShipSide = Lines(B, FHullDrawing::Profile(), Flank, 268.f, false), ShuttleSide = Lines(B, FHullDrawing::ShuttleProfile(), Flank, 200.f, false);
			TestTrue(*FString::Printf(TEXT("%s: of the ship's corners %.2f and %.2f, of the shuttle's %.2f and %.2f"), bBoat ? TEXT("The shuttle") : TEXT("The ship"), Ship, ShipSide, Shuttle, ShuttleSide), bBoat ? Shuttle > 0.99f && ShuttleSide > 0.99f && Ship < 0.3f && ShipSide < 0.3f : Ship > 0.99f && ShipSide > 0.99f && Shuttle < 0.3f && ShuttleSide < 0.3f);
		}
		Boat->Destroy();
	}

	// By the hand: what is on the drawing is what can be clicked.
	FPart P(M, UCornerDisplay::StaticClass(), FVector2D(1920.0, 1080.0)); UCornerDisplay* D = CastChecked<UCornerDisplay>(P.Its); auto Run = [&](float Dt) { D->Show(Now()); D->Advance(Dt); }; FHand Hand(P);
	auto Place = [&](TFunctionRef<bool(const FCornerCell&)> Is, FVector2D& At) { const FCornerReadout R = Now(); const FCornerCell* C = R.Its(Is); if (!C) { return false; } const int32 i = (int32)(C - R.Things.GetData()); const FSlateRect F = FPart::RectOf(D->PictureWidget()); const FOkudaInk& Pen = D->PictureWidget()->Last(); for (float X = 1.f; X < UFlightDisplay::MapW; X += 1.f) { for (float Y = 1.f; Y < UFlightDisplay::MapH; Y += 1.f) { const FOkudaInk::FSpot* S = Pen.SpotAt(FVector2f(X, Y)); if (S && S->Which == i && Pen.SpotAt(FVector2f(X + 3.f, Y + 3.f)) == S) { At = FVector2D(F.Left + X + 1.5f, F.Top + Y + 1.5f); return true; } } } return false; };
	auto Click = [&](const TCHAR* What, TFunctionRef<bool(const FCornerCell&)> Is) { FVector2D At; if (!TestTrue(*FString::Printf(TEXT("%s: there"), What), Place(Is, At))) { return; } Hand.Move(At - Hand.At); P.Frames(Run, 0.1f); TestTrue(*FString::Printf(TEXT("%s: the press is taken"), What), Hand.Press(EKeys::LeftMouseButton)); P.Frames(Run, 0.1f); Hand.Release(EKeys::LeftMouseButton); P.Frames(Run, 0.2f); };
	auto Orders = [](const TCHAR* Id, const AActor* Of = nullptr, double A = 0.0) { return [=](const FCornerCell& C) { return C.Order.Is(Id) && C.Order.Of == Of && C.Order.A == A; }; };
	Us.Weapons->ClearTarget(); Us.Systems->ReinforceShields(-1); H.PickTab(ECornerTab::Tactical); P.Frames(Run);
	Click(TEXT("Red alert"), Orders(TEXT("alert.red"))); TestTrue(TEXT("Red alert"), Us.Systems->GetAlert() == EAlertState::Red);
	for (int32 f = 0; f < 4; ++f) { Click(TEXT("A side of her shields"), Orders(TEXT("shields.reinforce"), nullptr, f)); TestEqual(TEXT("is the one that is strengthened"), Us.Systems->GetReinforcedFacing(), f); } Click(TEXT("The same again"), Orders(TEXT("shields.even"))); TestEqual(TEXT("and they are even"), Us.Systems->GetReinforcedFacing(), -1);
	{
		// A mark on the scope, and not only the button in the column: she is locked; and with another tab come up meanwhile the click is what it was.
		auto Mark = [&](const AActor* A) { return [A](const FCornerCell& C) { return C.Look == ECornerLook::Part && C.Order.Of == A; }; }; Click(TEXT("The Hood on the scope"), Mark(Hood)); TestTrue(TEXT("is locked"), Us.Weapons->LockedTarget == Hood); TestTrue(TEXT("and her mark has now all that can be ordered of her"), Now().Its([&](const FCornerCell& C) { return C.Look == ECornerLook::Part && C.Thing == Hood; }) != nullptr);
		FVector2D At; if (TestTrue(TEXT("The freighter"), Place(Mark(Haul), At))) { Hand.Move(At - Hand.At); P.Frames(Run, 0.1f); Hand.Press(EKeys::LeftMouseButton); const int32 Times = D->TimesBuilt(); H.PickTab(ECornerTab::Systems); P.Frames(Run, 0.3f); TestEqual(TEXT("Another tab comes up, and waits"), D->TimesBuilt(), Times); Hand.Release(EKeys::LeftMouseButton); TestTrue(TEXT("The click is what it was"), Us.Weapons->LockedTarget == Haul); P.Frames(Run, 0.3f); TestTrue(TEXT("and now the tab is up"), D->TimesBuilt() > Times); H.PickTab(ECornerTab::Tactical); P.Frames(Run); }
		// Down on one thing and up on another is nothing; nor is the other button, though it goes no further.
		if (TestTrue(TEXT("The Hood"), Place(Mark(Hood), At))) { Hand.Move(At - Hand.At); Hand.Press(EKeys::LeftMouseButton); Hand.Move(FVector2D(-60.0, 40.0)); Hand.Release(EKeys::LeftMouseButton); TestTrue(TEXT("Let go beside her she is left alone"), Us.Weapons->LockedTarget == Haul && !Hand.Has()); Hand.Move(At - Hand.At); TestTrue(TEXT("The right button is kept"), Hand.Press(EKeys::RightMouseButton)); Hand.Release(EKeys::RightMouseButton); TestTrue(TEXT("and does nothing"), Us.Weapons->LockedTarget == Haul); }
		// What is dull says why, and does nothing.
		Us.Weapons->ClearTarget(); P.Frames(Run); const FCornerReadout R = Now(); const FCornerCell* Dull = R.Its([](const FCornerCell& C) { return C.bDull && C.IsButton(); }); if (TestNotNull(TEXT("Something is dull"), Dull)) { const FSlateRect F = FPart::RectOf(D->PictureWidget()); Hand.Move(FVector2D(F.Left + Dull->At.GetCenter().X, F.Top + Dull->At.GetCenter().Y) - Hand.At); P.Frames(Run, 0.15f); const FString Why = SlonkOrders::Why(Us, Dull->Order); TestTrue(*FString::Printf(TEXT("Why not: %s"), *Why), D->PictureWidget()->Last().Words.ContainsByPredicate([&](const FOkudaInk::FWord& W) { return W.Full == Why; })); TestTrue(TEXT("It keeps the click"), Hand.Press(EKeys::LeftMouseButton)); Hand.Release(EKeys::LeftMouseButton); }
	}
	H.PickTab(ECornerTab::Systems); P.Frames(Run); Click(TEXT("The sensors' column"), Orders(TEXT("repair.first"), nullptr, (int32)EShipSystem::Sensors)); TestTrue(TEXT("they come first"), Us.Systems->GetRepairPriority() == EShipSystem::Sensors); const float Was = Us.Systems->GetSystem(EShipSystem::Warp).Power; Click(TEXT("The power of the warp drive"), Orders(TEXT("power.to"), nullptr, (int32)EShipSystem::Warp)); TestTrue(TEXT("she has more of it"), Us.Systems->GetSystem(EShipSystem::Warp).Power > Was);
	// The map is drawn, and the mouse goes through to it: what is on it is among the marks of the view.
	{
		H.PickTab(ECornerTab::Map); auto Map = [&](float Dt) { H.LayMapForTest(); ++GFrameCounter; Run(Dt); }; P.Frames(Map); const FSlateRect F = FPart::RectOf(D->PictureWidget()); TestTrue(TEXT("Nothing is in the way of the mouse"), P.Clear(FVector2D(F.Left + 40.0, F.Top + 40.0))); const FCornerMap* Is = H.GetMap();
		if (TestTrue(TEXT("There is a map"), Is && Is->bThere)) { TestTrue(TEXT("with the world on it, among the marks"), Is->Bodies.ContainsByPredicate([&](const FCornerMap::FBody& B) { return B.Of == World; }) && H.GetMarks().ContainsByPredicate([&](const AStarshipHUD::FNavMark& K) { return K.Of == World; })); TestTrue(TEXT("and us"), D->PictureWidget()->Last().Words.ContainsByPredicate([](const FOkudaInk::FWord& W) { return W.Full == TEXT("ENTERPRISE"); })); }
		H.CornerDrawnForTest = false; P.Frames(Run); TestTrue(TEXT("In words alone, the display is the HUD's own there"), D->FaceWidget()->GetVisibility() == ESlateVisibility::Collapsed); H.CornerDrawnForTest = true;
	}
	// A side of the shields on the drawing is the side that a shot from there falls on.
	{
		int32 Wrong = 0, Asked = 0; for (float a = 0.f; a < 360.f; a += 3.f) { const FVector2f W = FOkudaInk::Way(a); const int32 Is = Us.ShieldFacingOfLocal(FVector(-W.Y, W.X, 0.0) * 1.0e6); int32 As = INDEX_NONE; for (int32 f = 0; f < 4; ++f) { float A, B; FOkudaInk::SideOf(FHullDrawing::Plan(), f, A, B); if (FMath::Fmod(a - A + 720.f, 360.f) <= B - A) { As = f; } } ++Asked; Wrong += Is != As ? 1 : 0; }
		TestTrue(*FString::Printf(TEXT("%d of %d ways are another side on the drawing than in a fight"), Wrong, Asked), Wrong <= Asked / 20);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkOkudaInkTest, "Slonk.Lcars.Ink", SLONK_TEST_FLAGS)
bool FSlonkOkudaInkTest::RunTest(const FString& Parameters)
{
	using V2 = FVector2f; auto Area = [](const FOkudaInk& Pen, bool bSolid) { double A = 0.0; for (int32 i = 0; i + 2 < Pen.Tris.Num(); i += 3) { const FOkudaInk::FPoint& P = Pen.Points[Pen.Tris[i]]; const FOkudaInk::FPoint& Q = Pen.Points[Pen.Tris[i + 1]]; const FOkudaInk::FPoint& R = Pen.Points[Pen.Tris[i + 2]]; const double Its = 0.5 * FMath::Abs((Q.At.X - P.At.X) * (R.At.Y - P.At.Y) - (Q.At.Y - P.At.Y) * (R.At.X - P.At.X)); A += Its * (bSolid ? 1.0 : (P.Color.A + Q.Color.A + R.Color.A) / 765.0); } return A; };
	// As much ink as there is shape, whatever its size and the screen's.
	for (const float Pixels : { 0.67f, 1.f, 1.5f, 2.f })
	{
		auto Of = [&](const TCHAR* What, double Want, double Off, TFunctionRef<void(FOkudaInk&)> Draw) { FOkudaInk Pen(Pixels, 0.0); Draw(Pen); const double Is = Area(Pen, false); TestTrue(*FString::Printf(TEXT("%s at %.2f pixels: %.1f for %.1f"), What, Pixels, Is, Want), FMath::Abs(Is - Want) <= Off); };
		const FLinearColor C = FLinearColor::White; Of(TEXT("A box"), 600.0, 40.0, [&](FOkudaInk& Pen) { Pen.Box(3.f, 4.f, 30.f, 20.f, C); }); Of(TEXT("A disc"), PI * 100.0, 8.0, [&](FOkudaInk& Pen) { Pen.Disc(V2(20.f, 20.f), 10.f, C); }); Of(TEXT("A line"), 100.0, 4.0, [&](FOkudaInk& Pen) { Pen.Line(V2(0.f, 0.f), V2(30.f, 40.f), C, 2.f); }); Of(TEXT("A hair"), 20.0, 2.0, [&](FOkudaInk& Pen) { Pen.Line(V2(0.f, 0.f), V2(30.f, 40.f), C, 0.4f); });
		Of(TEXT("A ring"), 2.0 * PI * 30.0 * 3.0, 12.0, [&](FOkudaInk& Pen) { Pen.Ring(V2(50.f, 50.f), 30.f, C, 3.f); }); Of(TEXT("Half a ring"), PI * 30.0 * 3.0, 8.0, [&](FOkudaInk& Pen) { Pen.Arc(V2(50.f, 50.f), 30.f, 20.f, 200.f, C, 3.f); }); Of(TEXT("Dashes"), 60.0, 4.0, [&](FOkudaInk& Pen) { const V2 P[3] = { V2(0.f, 0.f), V2(50.f, 0.f), V2(50.f, 50.f) }; Pen.Dashed(P, 6.f, 4.f, C, 1.f); }); Of(TEXT("Dashes on their way"), 60.0, 5.0, [&](FOkudaInk& Pen) { const V2 P[3] = { V2(0.f, 0.f), V2(50.f, 0.f), V2(50.f, 50.f) }; Pen.Dashed(P, 6.f, 4.f, C, 1.f, -7.3f); });
		// Of a row of blocks as many are lit as there is of it, to a part of one.
		for (const float Share : { 0.f, 0.31f, 0.5f, 1.f }) { FOkudaInk Pen(Pixels, 0.0); Pen.Blocks(5.f, 5.f, 100.f, 8.f, 10, Share, FLinearColor::White, false, FLinearColor(0.f, 0.f, 0.f, 0.f), 2.f); const double Is = Area(Pen, false); TestTrue(*FString::Printf(TEXT("%.0f%% of ten blocks at %.2f: %.0f"), Share * 100.f, Pixels, Is), FMath::Abs(Is - 800.0 * 0.82 * Share) < 90.0); }
	}
	// The ship: her outline is covered once, no more and no less; and she is as she is from either side.
	for (const FHullDrawing* Ship : { &FHullDrawing::Plan(), &FHullDrawing::Profile(), &FHullDrawing::ShuttlePlan(), &FHullDrawing::ShuttleProfile() })
	{
		double Ring = 0.0, Covered = 0.0; for (const TArray<V2>& R : Ship->Outline) { double A = 0.0; for (int32 i = 0; i < R.Num(); ++i) { const V2& P = R[i]; const V2& Q = R[(i + 1) % R.Num()]; A += P.X * Q.Y - Q.X * P.Y; } Ring += FMath::Abs(A) * 0.5; } int32 Out = 0;
		for (int32 i = 0; i + 2 < Ship->Tris.Num(); i += 3) { const V2& A = Ship->Points[Ship->Tris[i]]; const V2& B = Ship->Points[Ship->Tris[i + 1]]; const V2& C = Ship->Points[Ship->Tris[i + 2]]; const double Its = 0.5 * FMath::Abs((B.X - A.X) * (C.Y - A.Y) - (B.Y - A.Y) * (C.X - A.X)); Covered += Its; Out += Its > 1.0e-5 && !Ship->Has((A + B + C) / 3.f) ? 1 : 0; }
		TestTrue(*FString::Printf(TEXT("Covered: %.5f of %.5f, %d outside"), Covered, Ring, Out), Ring > 0.05 && FMath::IsNearlyEqual(Covered, Ring, Ring * 0.002) && Out == 0); int32 In = 0; for (float Y = -0.25f; Y < 0.25f; Y += 0.01f) { In += Ship->Outside(V2(0.1f, Y)) == 0.f ? 1 : 0; } TestTrue(*FString::Printf(TEXT("What is in her is not outside (%d), and what is ahead of her is as far off as it is (%.3f)"), In, Ship->Outside(V2(1.5f, 0.f))), In >= 3 && FMath::IsNearlyEqual(Ship->Outside(V2(1.5f, 0.f)), 1.f, 0.03f));
	}
	{ int32 Odd = 0; for (float X = -0.48f; X < 0.5f; X += 0.02f) { for (float Y = 0.01f; Y < 0.25f; Y += 0.02f) { Odd += FHullDrawing::Plan().Has(V2(X, Y)) != FHullDrawing::Plan().Has(V2(X, -Y)) ? 1 : 0; } } TestTrue(*FString::Printf(TEXT("The one side of her is as the other (%d places are not)"), Odd), Odd <= 6); }
	// A sector is met where it is and nowhere else, across the top as well.
	{ FOkudaInk Pen; Pen.Touch(1, V2(50.f, 50.f), 10.f, 40.f, -30.f, 30.f); Pen.Touch(2, 45.f, 20.f, 10.f, 10.f); auto At = [&](float X, float Y) { const FOkudaInk::FSpot* S = Pen.SpotAt(V2(X, Y)); return S ? S->Which : 0; }; TestTrue(TEXT("The sector"), At(50.f, 32.f) == 1 && At(38.f, 25.f) == 1 && At(62.f, 25.f) == 1); TestTrue(TEXT("The box that lies on it"), At(50.f, 25.f) == 2); TestTrue(TEXT("Beside them"), At(50.f, 45.f) == 0 && At(50.f, 70.f) == 0 && At(80.f, 40.f) == 0 && At(50.f, 5.f) == 0); }
	return true;
}

#endif
