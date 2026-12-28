// Slonk - automation tests for the panels: what is written and how it is set, the captain's odds against the rolls they
// are the odds of, and every panel laid out and painted (headless, with no window) with what it usually has and with a
// good deal more than it has room for: nothing may be out of the captain's reach, whatever there is of it.

#include "Misc/AutomationTest.h"
#include "../Assize.h"
#include "../CrewPanel.h"
#include "../CrewRoster.h"
#include "../Exploration.h"
#include "../FlightDisplay.h"
#include "../Fleet.h"
#include "../Frontier.h"
#include "../LcarsPanels.h"
#include "../LcarsProse.h"
#include "../LcarsWidgets.h"
#include "../MissionPanel.h"
#include "../Missions.h"
#include "../MsdPanel.h"
#include "../StarChartPanel.h"
#include "Components/Button.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Input/HittestGrid.h"
#include "Misc/App.h"
#include "Rendering/DrawElements.h"
#include "Widgets/SVirtualWindow.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags UITestFlags = EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter;

	/** A panel in a window that is nowhere, laid out and painted a frame at a time. The subsystems it reads are made for
	 *  the test (nothing of the player's is read or written) and stand in for a game instance's. */
	struct FUIStage
	{
		UGameInstance* Outer = nullptr;
		UWorld* World = nullptr;
		UCrewRosterSubsystem* Roster = nullptr;
		UMissionSubsystem* Missions = nullptr;
		UFleetSubsystem* Fleet = nullptr;
		UExplorationSubsystem* Exploration = nullptr;
		UFrontierSubsystem* Frontier = nullptr;
		TArray<UObject*> Kept;
		TSharedPtr<SVirtualWindow> Window;
		ULcarsPanel* Panel = nullptr;
		FHittestGrid Grid;
		FVector2D Size = FVector2D(1920.0, 1080.0);
		double Now = 100.0, AppWas = 0.0;
		IConsoleVariable* Crowd = nullptr;
		int32 CrowdWas = 0;
		ELcarsMotion MotionWas;

		explicit FUIStage(int32 Seed = 7, int32 InCrowd = 0)
		{
			Outer = NewObject<UGameInstance>(GetTransientPackage());
			auto Make = [this](auto*& S) { S = NewObject<std::remove_reference_t<decltype(*S)>>(Outer); Kept.Add(S); };
			Make(Roster); Make(Missions); Make(Fleet); Make(Exploration); Make(Frontier);
			Kept.Add(Outer);
			for (UObject* O : Kept) { O->AddToRoot(); }
			Roster->InitForTest(Seed); Fleet->InitForTest(Roster, Missions); Missions->InitForTest(Roster, Fleet, Exploration, Frontier); Exploration->InitForTest(Missions, Frontier); Frontier->InitForTest(Missions, Exploration);
			ULcarsPanel::StandIns = { Roster, Missions, Fleet, Exploration, Frontier };
			World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("SlonkUITest"));
			World->AddToRoot();
			Crowd = IConsoleManager::Get().FindConsoleVariable(TEXT("slonk.UI.Crowd"));
			AppWas = FApp::GetCurrentTime();
			CrowdWas = Crowd->GetInt(); Crowd->Set(InCrowd, ECVF_SetByCode);
			MotionWas = Lcars::GetMotion();
		}
		~FUIStage()
		{
			Drop();
			FApp::SetCurrentTime(AppWas);
			Crowd->Set(CrowdWas, ECVF_SetByCode); Lcars::SetMotion(MotionWas);
			ULcarsPanel::StandIns.Reset();
			World->DestroyWorld(false); World->RemoveFromRoot();
			for (UObject* O : Kept) { O->RemoveFromRoot(); }
		}
		void Drop()
		{
			if (Window) { Window->SetContent(SNullWidget::NullWidget); Window.Reset(); }
			if (Panel) { static_cast<UVisual*>(Panel)->ReleaseSlateResources(true); Panel->RemoveFromRoot(); Panel = nullptr; }
		}
		template <typename T> T* Open(float Seconds = 2.5f)
		{
			Drop();
			T* P = CreateWidget<T>(World, T::StaticClass());
			Panel = P; P->AddToRoot();
			Window = SNew(SVirtualWindow).Size(Size);
			Window->SetContent(P->TakeWidget());
			P->ActivateWidget();
			Frames(Seconds);
			return P;
		}
		/** So long, a frame at a time: what it shows read, what moves moved on, laid out and painted. */
		void Frames(float Seconds, float Dt = 0.05f)
		{
			for (float T = 0.f; T < Seconds; T += Dt)
			{
				Now += Dt;
				FApp::SetCurrentTime(FApp::GetCurrentTime() + Dt);   // (what comes in comes in by the app's clock)
				Panel->Refresh(); Panel->Tend(Dt);
				Window->SlatePrepass(1.f);
				const FGeometry Whole = FGeometry::MakeRoot(Size, FSlateLayoutTransform(1.f));
				FSlateWindowElementList Out(Window);
				Grid.SetHittestArea(FVector2f::ZeroVector, FVector2f(Size)); Grid.Clear();
				Window->Paint(FPaintArgs(nullptr, Grid, FVector2f::ZeroVector, Now, Dt), Whole, FSlateRect(FVector2D::ZeroVector, Size), Out, 0, FWidgetStyle(), true);
			}
		}
		/** The ship in the Sol system, with this in hailing range. */
		void At(const FString& Name) { FMissionShipState Here; Here.SystemName = TEXT("Sol"); Here.Nearby.Add(Name); Missions->AdvanceSeconds(0.f, Here); }
		static FSlateRect Rect(const UWidget* W) { return W->GetCachedGeometry().GetLayoutBoundingRect(); }
		static bool Within(const FSlateRect& A, const FSlateRect& B, float Slack = 1.5f) { return A.Left >= B.Left - Slack && A.Top >= B.Top - Slack && A.Right <= B.Right + Slack && A.Bottom <= B.Bottom + Slack; }
		static FString Said(const FSlateRect& R) { return FString::Printf(TEXT("(%.0f, %.0f to %.0f, %.0f)"), R.Left, R.Top, R.Right, R.Bottom); }
		/** The nearest scroll box a widget is in, if any. */
		static UScrollBox* ScrollOf(const UWidget* W)
		{
			for (const UWidget* P = W ? W->GetParent() : nullptr; P; P = P->GetParent()) { if (const UScrollBox* S = Cast<UScrollBox>(P)) { return const_cast<UScrollBox*>(S); } }
			return nullptr;
		}
		/** Every button that is out is in the frame, or in something that scrolls to it; and is big enough to press. */
		void Reachable(FAutomationTestBase& Test, const FString& What)
		{
			const FSlateRect Frame = Rect(Panel->GetFrame());
			Test.TestTrue(*FString::Printf(TEXT("%s: the frame %s is in the window"), *What, *Said(Frame)), Within(Frame, FSlateRect(FVector2D::ZeroVector, Size)) && Frame.GetSize().Y > 100.0);
			for (const ULcarsButtonBinding* B : Panel->GetBindings())
			{
				const UButton* Button = B ? B->Button.Get() : nullptr;
				const TSharedPtr<SWidget> S = Button ? Button->GetCachedWidget() : nullptr;
				if (!S || !Out(Button)) { continue; }
				const FSlateRect R = Rect(Button); const FVector2f Its(R.GetSize());
				if (Its.X < 1.f && Its.Y < 1.f) { continue; }
				Test.TestTrue(*FString::Printf(TEXT("%s: \"%s\" %s can be pressed"), *What, *B->Label, *Said(R)), Its.X >= 38.f && Its.Y >= 24.f);
				const UScrollBox* In = ScrollOf(Button);
				if (!In) { Test.TestTrue(*FString::Printf(TEXT("%s: \"%s\" %s is in the frame %s"), *What, *B->Label, *Said(R), *Said(Frame)), Within(R, Frame)); continue; }
				// In something that scrolls: no wider than it, and no further along than it goes.
				const FSlateRect View = Rect(In);
				Test.TestTrue(*FString::Printf(TEXT("%s: \"%s\" %s is no wider than what scrolls it %s"), *What, *B->Label, *Said(R), *Said(View)), R.Left >= View.Left - 1.5f && R.Right <= View.Right + 1.5f);
				Test.TestTrue(*FString::Printf(TEXT("%s: \"%s\": what scrolls it is in sight %s"), *What, *B->Label, *Said(View)), Within(View, Frame) && View.GetSize().Y >= 60.0);
				const float Past = R.Bottom - View.Bottom, Before = View.Top - R.Top;
				Test.TestTrue(*FString::Printf(TEXT("%s: \"%s\" is %.0f past the end of its box, which scrolls %.0f more"), *What, *B->Label, Past, In->GetScrollOffsetOfEnd() - In->GetScrollOffset()), Past <= In->GetScrollOffsetOfEnd() - In->GetScrollOffset() + 2.f && Before <= In->GetScrollOffset() + 2.f);
			}
		}
		/** Whether a widget and all it is in are out. */
		static bool Out(const UWidget* W)
		{
			for (; W; W = W->GetParent()) { const ESlateVisibility V = W->GetVisibility(); if (V == ESlateVisibility::Collapsed || V == ESlateVisibility::Hidden) { return false; } }
			return true;
		}
		/** The column of buttons walked from its top to its end by the block that says there are more: each is in sight once. */
		void Walk(FAutomationTestBase& Test, const FString& What)
		{
			const UScrollBox* Side = Panel->GetSideScroll();
			TSet<FString> Seen; int32 Steps = 0;
			auto Look = [&]()
			{
				const FSlateRect View = Rect(Side);
				for (const ULcarsButtonBinding* B : Panel->GetBindings()) { if (const UButton* Button = B ? B->Button.Get() : nullptr) { if (ScrollOf(Button) == Side && Within(Rect(Button), View, 2.f)) { Seen.Add(B->Label); } } }
			};
			Look();
			Test.TestEqual(*(What + TEXT(": nothing above the top")), Panel->MoreButtons(0), 0);
			while (Panel->MoreButtons(1) > 0 && Steps < 60) { ++Steps; Panel->ClickButton(TEXT("More below")); Frames(0.15f); Look(); }
			Test.TestTrue(*FString::Printf(TEXT("%s: the end was come to (%d steps)"), *What, Steps), Panel->MoreButtons(1) == 0 && Steps < 60);
			for (const ULcarsButtonBinding* B : Panel->GetBindings()) { if (const UButton* Button = B ? B->Button.Get() : nullptr) { if (ScrollOf(Button) == Side) { Test.TestTrue(*FString::Printf(TEXT("%s: \"%s\" was in sight on the way"), *What, *B->Label), Seen.Contains(B->Label)); } } }
			while (Panel->MoreButtons(0) > 0 && Steps < 120) { ++Steps; Panel->ClickButton(TEXT("More above")); Frames(0.15f); }
			Test.TestEqual(*(What + TEXT(": and back to the top")), Panel->MoreButtons(0), 0);
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkUIProseTest, "Slonk.UI.Prose", UITestFlags)
bool FSlonkUIProseTest::RunTest(const FString& Parameters)
{
	using namespace SlonkProse;
	const TArray<FBlock> B = Blocks(TEXT("The court sits.\nIt has three seats.\n- The first is Sky.\n- The second hears.\n\nAnd then."));
	TestTrue(TEXT("points are points"), B.ContainsByPredicate([](const FBlock& Each) { return Each.bPoint && Each.Text == TEXT("The first is Sky."); }));
	TestEqual(TEXT("two of them"), B.FilterByPredicate([](const FBlock& Each) { return Each.bPoint; }).Num(), 2);
	TestTrue(TEXT("and the rest is not"), B.Num() >= 4 && !B[0].bPoint && !B.Last().bPoint);
	// Marked words, names, and what would be read as a tag.
	const FString M = Marked(TEXT("The *Reliant* < the Reliant & Reliance"), { TEXT("Reliant") });
	TestFalse(TEXT("no bare bracket or ampersand is left"), Plain(M).Contains(TEXT("&lt;<")));
	TestTrue(TEXT("made safe"), M.Contains(TEXT("&lt;")) && M.Contains(TEXT("&amp;")));
	TestTrue(TEXT("a name is a name"), M.Contains(TEXT("<n>Reliant</>")));
	TestFalse(TEXT("but not in another word"), M.Contains(TEXT("<n>Reliant</>e")) || M.Contains(TEXT("<n>Relian</>")));
	TestTrue(TEXT("and between stars"), M.Contains(TEXT("<b>Reliant</>")));
	// A log.
	const TArray<FEntry> E = Entries({ TEXT("8327.7  The lock: Try the stone - carried."), TEXT("        It gave a little."), TEXT("8327.9  It is over.") });
	TestTrue(TEXT("three lines are two entries"), E.Num() == 2);
	if (E.Num() == 2) { TestEqual(TEXT("when"), E[0].When, TEXT("8327.7")); TestTrue(TEXT("how it came out"), E[0].Mark == EMark::Good); TestTrue(TEXT("what came of it"), E[0].Body.Contains(TEXT("It gave a little."))); TestEqual(TEXT("one with nothing under it"), E[1].When, TEXT("8327.9")); }
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkUIOddsTest, "Slonk.UI.Odds", UITestFlags)
bool FSlonkUIOddsTest::RunTest(const FString& Parameters)
{
	// What the board says of the odds is what the dice do: for each skill, from a thing anybody could do to one nobody could.
	FUIStage S(11);
	for (int32 k = 0; k < (int32)ECrewSkill::Count; ++k)
	{
		const ECrewSkill Skill = (ECrewSkill)k;
		for (const float Difficulty : { 20.f, 60.f, 75.f, 90.f, 120.f })
		{
			// (Two of the middling: each try is lived through by those who make it, so the odds are read afresh every time.)
			const TArray<int32> Who = { S.Roster->GetRoster()[40 + k * 7].Id, S.Roster->GetRoster()[90 + k * 5].Id };
			float Odds = 0.f; int32 Made = 0; constexpr int32 Tries = 600;
			for (int32 i = 0; i < Tries; ++i) { Odds += S.Roster->Chance(Skill, Difficulty, Who, 0.f, NAME_None); Made += S.Roster->Check(Skill, Difficulty, Who).bSuccess ? 1 : 0; }
			// (Four of the standard error at its widest, which is 0.02.)
			TestNearlyEqual(*FString::Printf(TEXT("%s against %.0f"), *UCrewRosterSubsystem::SkillName(Skill), Difficulty), (float)Made / Tries, Odds / Tries, 0.082f);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkUIPanelsTest, "Slonk.UI.Panels", UITestFlags)
bool FSlonkUIPanelsTest::RunTest(const FString& Parameters)
{
	// Every panel, with what it has and with forty more of everything; in a window of the common sizes, and a small one.
	for (const int32 Crowd : { 0, 40 })
	{
		FUIStage S(5, Crowd);
		for (int32 i = 0; i < 6; ++i) { S.Missions->DevSpawn((EMissionKind)i, EMissionSource::Starfleet); }
		for (const FVector2D Size : { FVector2D(1920.0, 1080.0), FVector2D(1280.0, 720.0) })
		{
			S.Size = Size;
			auto Look = [&](auto* P, const TCHAR* Name)
			{
				const FString What = FString::Printf(TEXT("%s, %d more, %.0f wide"), Name, Crowd, Size.X);
				S.Reachable(*this, What); S.Walk(*this, What);
				if (P->GetTab() >= 0 && Crowd == 0) { S.Panel->ClickButton(TEXT("Nothing of that name")); }
			};
			Look(S.Open<UMainMenuPanel>(), TEXT("Main menu"));
			{ UControlsPanel* P = S.Open<UControlsPanel>(); Look(P, TEXT("Controls")); P->ShowPage(UControlsPanel::Commands); S.Frames(1.f); Look(P, TEXT("Controls, the console")); }
			Look(S.Open<USettingsPanel>(), TEXT("Settings"));
			Look(S.Open<UScienceLogPanel>(), TEXT("Science log"));
			Look(S.Open<UEngineeringPanel>(), TEXT("Engineering"));
			Look(S.Open<UTacticalPanel>(), TEXT("Tactical"));
			Look(S.Open<UMedicalPanel>(), TEXT("Sickbay"));
			Look(S.Open<UTurboliftPanel>(), TEXT("Turbolift"));
			Look(S.Open<UCrewPanel>(), TEXT("Crew"));
			Look(S.Open<UMissionPanel>(), TEXT("Missions"));
			Look(S.Open<UMsdPanel>(), TEXT("Systems display"));
			Look(S.Open<UStarChartPanel>(), TEXT("Star chart"));
			// A dialog with a message longer than it has room for, and more buttons than fit side by side.
			ULcarsPopup* Pop = S.Open<ULcarsPopup>(0.f);
			Pop->Title = TEXT("Confirm"); Pop->Buttons = { TEXT("Yes"), TEXT("No"), TEXT("Ask me again") };
			for (int32 i = 0; i < 12 + Crowd; ++i) { Pop->Message += TEXT("It is a long thing to be asked, and there is more of it than there is room for. "); }
			Pop->Populate(); S.Frames(1.f);
			S.Reachable(*this, FString::Printf(TEXT("A dialog, %d more, %.0f wide"), Crowd, Size.X));
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkUIListTest, "Slonk.UI.List", UITestFlags)
bool FSlonkUIListTest::RunTest(const FString& Parameters)
{
	// Five hundred of the crew: a list that makes the rows in sight and no more, comes to its last row, and presses the
	// one it is asked for wherever that is.
	FUIStage S(3);
	UCrewPanel* P = S.Open<UCrewPanel>();
	P->ShowPage(UCrewPanel::Everyone); S.Frames(1.f);
	ULcarsList* L = P->GetList();
	const int32 All = L->Num();
	TestEqual(TEXT("everyone aboard is in it"), All, S.Roster->CountAboard());
	const float View = L->GetScroll()->GetCachedGeometry().GetLocalSize().Y;
	TestTrue(*FString::Printf(TEXT("%d rows made for %.0f of height"), L->Made(), View), L->Made() * L->RowStep() >= View && L->Made() <= FMath::CeilToInt(View / L->RowStep()) + 2);
	TestTrue(TEXT("it scrolls as far as they go"), FMath::IsNearlyEqual(L->GetScroll()->GetScrollOffsetOfEnd() + View, All * L->RowStep(), L->RowStep()));
	L->GetScroll()->SetScrollOffset(L->GetScroll()->GetScrollOffsetOfEnd()); S.Frames(0.3f);
	TestTrue(*FString::Printf(TEXT("the last is made at the end (from %d, %d made, of %d)"), L->FirstMade(), L->Made(), All), L->FirstMade() + L->Made() >= All);
	// Someone from the middle, by name: chosen, opened, and in the strip in sight.
	const FCrewMember& Some = S.Roster->GetRoster()[250];
	TestTrue(TEXT("a row answers to a name out of sight"), P->ClickButton(Some.FullName()));
	S.Frames(1.5f);
	TestEqual(TEXT("and is chosen"), P->GetSelected(), Some.Id);
	TestTrue(TEXT("and open"), P->IsOpen());
	TestTrue(TEXT("the list is a strip"), L->GetCachedGeometry().GetLocalSize().X <= ULcarsList::StripW + 1.f);
	int32 Row = INDEX_NONE; for (int32 i = 0; i < All; ++i) { if (L->Row(i).bOn) { Row = i; } }
	// (Where it is on the screen, not where it should be.)
	auto Seen = [&](int32 Index, const TCHAR* What)
	{
		const UWidget* W = L->RowWidget(Index); const FSlateRect View = S.Rect(L->GetScroll()), R = W ? S.Rect(W) : FSlateRect();
		TestTrue(*FString::Printf(TEXT("%s: row %d %s is in the list %s"), What, Index, *S.Said(R), *S.Said(View)), W && S.Within(R, View) && R.GetSize().Y > 10.0);
	};
	Seen(Row, TEXT("its cap is in sight"));
	S.Reachable(*this, TEXT("A crew file"));
	// Another by the keys, and back to the list, which opens out again.
	P->SetOpen(false); S.Frames(1.5f);
	TestTrue(TEXT("the list is wide again"), L->GetCachedGeometry().GetLocalSize().X > 600.f);
	L->GetScroll()->SetScrollOffset(0.f); S.Frames(0.3f); Seen(0, TEXT("the first, at the top"));
	L->GetScroll()->SetScrollOffset(L->GetScroll()->GetScrollOffsetOfEnd()); S.Frames(0.3f); Seen(All - 1, TEXT("the last, at the end"));
	// Nobody at all.
	P->ShowPage(UCrewPanel::Trouble); S.Frames(0.5f);
	TestEqual(TEXT("those in trouble are those in trouble"), L->Num(), S.Roster->InTrouble().Num());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkUIMissionsTest, "Slonk.UI.Missions", UITestFlags)
bool FSlonkUIMissionsTest::RunTest(const FString& Parameters)
{
	// A mission of every kind, opened: what it says and what can be done about it laid out, each choice chosen in its turn
	// (what it takes and who goes are then shown, with the button that carries it out in sight), with few choices and many.
	for (const int32 Crowd : { 0, 25 })
	{
		FUIStage S(9, Crowd);
		UMissionPanel* P = S.Open<UMissionPanel>();
		for (int32 k = 0; k < (int32)EMissionKind::Count; ++k)
		{
			const EMissionKind Kind = (EMissionKind)k;
			const int32 Id = S.Missions->DevSpawn(Kind, EMissionSource::Event);
			const FMission* M = S.Missions->Find(Id);
			if (!M) { continue; }
			const FString Name = FString::Printf(TEXT("%s, %d more"), *UMissionSubsystem::KindName(Kind), Crowd);
			S.At(M->TargetName);
			P->ShowPage(UMissionPanel::Board); P->SetOpen(false); P->Select(Id); S.Frames(1.2f);
			S.Reachable(*this, Name + TEXT(", in the list"));
			P->SetOpen(true); S.Frames(1.2f);
			TestTrue(*(Name + TEXT(": open")), P->IsOpen() && P->GetSelected() == Id);
			const FSlateRect Frame = S.Rect(P->GetFrame());
			TestTrue(*FString::Printf(TEXT("%s: the page has %.0f of the frame's %.0f"), *Name, S.Rect(P->GetReadScroll()).GetSize().X, Frame.GetSize().X), S.Rect(P->GetReadScroll()).GetSize().X > 0.45f * Frame.GetSize().X);
			S.Reachable(*this, Name);
			const FMissionStage* St = M->Current(); if (!St) { continue; }
			for (int32 i = 0; i < St->Options.Num(); ++i)
			{
				if (!M->Offers(St->Options[i]) || UMissionSubsystem::IsStanding(*M, St->Options[i])) { continue; }
				if (P->GetOption() != i) { P->ChooseOption(i); }
				S.Frames(0.15f);
				TestEqual(*FString::Printf(TEXT("%s: choice %d is chosen"), *Name, i), P->GetOption(), i);
				S.Reachable(*this, FString::Printf(TEXT("%s, choice %d"), *Name, i));
				// What carries it out does not scroll away.
				for (const TCHAR* Label : { TEXT("Carry it out"), TEXT("So order") })
				{
					for (const ULcarsButtonBinding* B : P->GetBindings()) { if (B && B->Label == Label && B->Button.IsValid()) { TestTrue(*FString::Printf(TEXT("%s, choice %d: \"%s\" is in the frame"), *Name, i, Label), !S.ScrollOf(B->Button.Get()) && S.Within(S.Rect(B->Button.Get()), Frame)); } }
				}
			}
			// The log of one that is over: read on its own page.
			FString Reply; S.Missions->Abandon(Id, Reply); S.Frames(1.f);
			S.Reachable(*this, Name + TEXT(", in the log"));
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkUICarryOutTest, "Slonk.UI.CarryOut", UITestFlags)
bool FSlonkUICarryOutTest::RunTest(const FString& Parameters)
{
	// Through the panel, as a captain does it: take a mission on, choose, name who goes, carry it out, and read what came of it.
	FUIStage S(21);
	UMissionPanel* P = S.Open<UMissionPanel>();
	const int32 Id = S.Missions->DevSpawn(EMissionKind::Anomaly, EMissionSource::Event);
	const FMission* M = S.Missions->Find(Id);
	if (!TestNotNull(TEXT("a mission"), M)) { return true; }
	S.At(M->TargetName);
	P->Select(Id); S.Frames(0.3f);
	if (M->State == EMissionState::Offered) { TestTrue(TEXT("accepted at the panel"), P->ClickButton(TEXT("Accept"))); S.Frames(0.3f); }
	TestTrue(TEXT("under way"), M->State == EMissionState::Active);
	P->SetOpen(true); S.Frames(1.f);
	int32 Pick = INDEX_NONE;
	const int32 Stage = M->Stage, Lines = M->Log.Num();
	for (int32 i = 0; i < M->Current()->Options.Num(); ++i) { const FMissionOption& O = M->Current()->Options[i]; if (M->Offers(O) && !O.bSure && !UMissionSubsystem::IsStanding(*M, O) && !O.bNeedsSurvey && !O.bNeedsWorks) { Pick = i; break; } }
	if (Pick == INDEX_NONE) { AddInfo(TEXT("nothing in its first stage that is rolled for")); return true; }
	TestTrue(TEXT("the choice answers to what it says"), P->ClickButton(M->Current()->Options[Pick].Text));
	S.Frames(0.3f);
	TestEqual(TEXT("chosen"), P->GetOption(), Pick);
	TestEqual(TEXT("and nothing done yet"), M->Log.Num(), Lines);
	const TArray<int32> Goes = S.Missions->WhoGoes(*M, M->Current()->Options[Pick]);
	TestTrue(TEXT("somebody goes"), Goes.Num() > 0);
	if (Goes.Num() > 0)
	{
		const FString Name = S.Roster->Find(Goes[0])->Styled();
		TestTrue(TEXT("a card is pressed"), P->ClickButton(Name)); S.Frames(0.3f);
		TestFalse(TEXT("and they stay"), S.Missions->WhoGoes(*M, M->Current()->Options[Pick]).Contains(Goes[0]) && Goes.Num() > 1);
		P->ClickButton(Name); S.Frames(0.3f);
	}
	TestTrue(TEXT("carried out"), P->ClickButton(TEXT("Carry it out")));
	S.Frames(1.f);
	TestTrue(TEXT("it is in the mission's log"), M->Log.Num() > Lines || M->Stage != Stage || !M->IsOpen());
	TestEqual(TEXT("the choice is let go"), P->GetOption(), -1);
	TestTrue(TEXT("what came of it is on the page"), P->GetReading()->GetChildrenCount() > 2);
	S.Reachable(*this, TEXT("After it"));
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// The flight display

namespace
{
	/** The flight display in a window that is nowhere, given what to show. */
	struct FFlightStage
	{
		UWorld* World = nullptr;
		UFlightDisplay* Display = nullptr;
		TSharedPtr<SVirtualWindow> Window;
		FHittestGrid Grid;
		FVector2D Size;
		double AppWas = 0.0;
		ELcarsTypeface FaceWas; ELcarsMotion MotionWas;
		TArray<FFlightMessage> Said;

		FFlightStage(const FVector2D& InSize, ELcarsTypeface Face) : Size(InSize)
		{
			AppWas = FApp::GetCurrentTime(); FaceWas = Lcars::GetTypeface(); MotionWas = Lcars::GetMotion();
			Lcars::SetTypeface(Face);
			World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("SlonkFlightTest")); World->AddToRoot();
			Display = CreateWidget<UFlightDisplay>(World, UFlightDisplay::StaticClass()); Display->AddToRoot();
			Window = SNew(SVirtualWindow).Size(Size);
			Window->SetContent(Display->TakeWidget());
			Frames(nullptr, 0.1f);   // (it learns the window's size from its first)
		}
		~FFlightStage()
		{
			Window->SetContent(SNullWidget::NullWidget); Window.Reset();
			static_cast<UVisual*>(Display)->ReleaseSlateResources(true); Display->RemoveFromRoot();
			World->DestroyWorld(false); World->RemoveFromRoot();
			FApp::SetCurrentTime(AppWas); Lcars::SetTypeface(FaceWas); Lcars::SetMotion(MotionWas);
		}
		void Frames(const FFlightReadout* Now, float Seconds, float Dt = 0.05f)
		{
			for (float T = 0.f; T < Seconds; T += Dt)
			{
				FApp::SetCurrentTime(FApp::GetCurrentTime() + Dt);
				const FGeometry Whole = FGeometry::MakeRoot(Size, FSlateLayoutTransform(1.f));
				Display->NativeTick(Whole, Dt);
				if (Now) { Display->Show(*Now); }
				Display->ShowMessages(Said); Display->Advance(Dt);
				Window->SlatePrepass(1.f);
				FSlateWindowElementList Out(Window);
				Grid.SetHittestArea(FVector2f::ZeroVector, FVector2f(Size)); Grid.Clear();
				Window->Paint(FPaintArgs(nullptr, Grid, FVector2f::ZeroVector, FApp::GetCurrentTime(), Dt), Whole, FSlateRect(FVector2D::ZeroVector, Size), Out, 0, FWidgetStyle(), true);
			}
		}
		void Say(const FString& Speaker, const FString& Text, float Seconds) { FFlightMessage& M = Said.AddDefaulted_GetRef(); M.Speaker = Speaker; M.Text = Text; M.At = FApp::GetCurrentTime() + 0.0001 * Said.Num(); M.Seconds = Seconds; }
	};

	FFlightReadout UsualReadout()
	{
		FFlightReadout R; R.Title = TEXT("U.S.S. Enterprise"); R.Registry = TEXT("NCC-1701-A"); R.Hints = TEXT("Esc  menu     M  star chart     -  missions     =  crew     /  science log     H  controls     Tab  this display");
		FFlightBlock& Helm = R.Left.AddDefaulted_GetRef(); Helm.Name = TEXT("Helm");
		Helm.Add(TEXT("Speed"), TEXT("3021649 km/s  (10.08 c)")); Helm.Add(TEXT("Throttle"), TEXT("FULL IMPULSE")).Bar(1.f, Lcars::Peach);
		Helm.Add(TEXT("Altitude"), TEXT("12.4 km")).With(TEXT("Zoris; the ground 1.2 km above the sea.")); Helm.Add(TEXT("Heading"), TEXT("213, pitch -12, roll +4"), 2); Helm.Add(TEXT("Position"), TEXT("1.000 AU from the star"), 3);
		FFlightBlock& Hull = R.Left.AddDefaulted_GetRef(); Hull.Name = TEXT("Ship");
		Hull.Add(TEXT("Shields"), TEXT("100%")).Bar(1.f, Lcars::Sky); Hull.Add(TEXT("Hull"), TEXT("100%")).Bar(1.f, Lcars::Green);
		FFlightBlock& Arms = R.Left.AddDefaulted_GetRef(); Arms.Name = TEXT("Arms");
		Arms.Add(TEXT("Phasers"), TEXT("100%"), 1).Bar(1.f, Lcars::Gold); Arms.Add(TEXT("Tubes"), TEXT("LOADED"), 1).Bar(1.f, Lcars::Salmon).Bar(0.4f, Lcars::Salmon); Arms.Add(TEXT("Target"), TEXT("none"), 2).With(TEXT("T locks the nearest"));
		FFlightBlock& Duty = R.Left.AddDefaulted_GetRef(); Duty.Name = TEXT("Duty");
		Duty.Add(TEXT("Mission"), TEXT("A LEVIATHAN ALONGSIDE")).With(TEXT("10 km off, 7 h, in range, 1 offered, 7 unread")); Duty.Add(TEXT("Chart"), TEXT("1 of 16 charted"), 3); Duty.Add(TEXT("Science"), TEXT("150 points, Field Researcher"), 2).With(TEXT("the survey of Sol: 0 of 9")); Duty.Add(TEXT("Markers"), TEXT("ALL"), 3).With(TEXT("I  the next kind"));
		FFlightBlock& View = R.Right.AddDefaulted_GetRef(); View.Name = TEXT("View"); View.Add(TEXT("Camera"), TEXT("THIRD PERSON, FREE")); View.Add(TEXT("Frame"), TEXT("120 fps, 8.3 ms"));
		FFlightBlock& Time = R.Right.AddDefaulted_GetRef(); Time.Name = TEXT("Time"); Time.Add(TEXT("Stardate"), TEXT("8328.6")); Time.Add(TEXT("Clock"), TEXT("x1.0")).With(TEXT("x3600 asked; held: red alert"));
		R.bMap = true; R.MapNote = TEXT("19.204 AU"); R.Course = TEXT("ZORIS   1.682 AU   in 12.4 min");
		return R;
	}
	FSlateRect RectOf(const UWidget* W) { return W->GetCachedGeometry().GetLayoutBoundingRect(); }
	bool Apart(const FSlateRect& A, const FSlateRect& B) { return A.Right <= B.Left + 0.5f || B.Right <= A.Left + 0.5f || A.Bottom <= B.Top + 0.5f || B.Bottom <= A.Top + 0.5f; }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkUIFlightTest, "Slonk.UI.Flight", UITestFlags)
bool FSlonkUIFlightTest::RunTest(const FString& Parameters)
{
	for (const FVector2D& Size : { FVector2D(1920.0, 1080.0), FVector2D(1440.0, 1080.0), FVector2D(1280.0, 720.0) })
	{
		for (ELcarsTypeface Face : { ELcarsTypeface::Lcars, ELcarsTypeface::Condensed, ELcarsTypeface::Standard })
		{
			const FString On = FString::Printf(TEXT("%.0f x %.0f, %s"), Size.X, Size.Y, Lcars::TypefaceName(Face));
			FFlightStage Stage(Size, Face);
			const UFlightDisplay* D = Stage.Display;
			const FSlateRect Window(0.f, 0.f, (float)Size.X, (float)Size.Y);
			auto InPlace = [&](const FString& What)
			{
				const FSlateRect L = RectOf(D->LeftPart()), R = RectOf(D->RightPart()), M = RectOf(D->MessagePart());
				TestTrue(*FString::Printf(TEXT("%s, %s: the column %s is in the window"), *On, *What, *FUIStage::Said(L)), FUIStage::Within(L, Window) && L.GetSize().Y > 150.f);
				TestTrue(*FString::Printf(TEXT("%s, %s: the view's part %s is in the window"), *On, *What, *FUIStage::Said(R)), FUIStage::Within(R, Window));
				TestTrue(*FString::Printf(TEXT("%s, %s: what is said %s is in the window"), *On, *What, *FUIStage::Said(M)), FUIStage::Within(M, Window));
				TestTrue(*FString::Printf(TEXT("%s, %s: the column and the view's part are apart"), *On, *What), Apart(L, R));
				TestTrue(*FString::Printf(TEXT("%s, %s: the column %s and what is said %s are apart"), *On, *What, *FUIStage::Said(L), *FUIStage::Said(M)), Apart(L, M));
				TArray<FSlateRect> Covers; D->Covers(Covers);
				auto Told = [&](const FSlateRect& Is) { for (const FSlateRect& C : Covers) { if (FUIStage::Within(Is, C, 2.f)) { return true; } } return false; };
				TestTrue(*FString::Printf(TEXT("%s, %s: the markers are told of the column, and of the view's part"), *On, *What), Told(L) && Told(R));
			};
			auto Whole = [&](const FString& What, const TCHAR* Label)
			{
				const UTextBlock* V = D->ValueOf(Label);
				if (!TestNotNull(*FString::Printf(TEXT("%s, %s: %s is shown"), *On, *What, Label), V)) { return; }
				const FSlateRect R = RectOf(V); const FVector2f Want(V->GetDesiredSize());
				TestTrue(*FString::Printf(TEXT("%s, %s: all of %s %s is there (it wants %.0f x %.0f), in the column"), *On, *What, Label, *FUIStage::Said(R), Want.X, Want.Y), R.GetSize().X >= Want.X - 1.f && R.GetSize().Y >= Want.Y - 1.f && FUIStage::Within(R, RectOf(D->LeftPart())));
			};

			// As it usually is: all of it there.
			FFlightReadout Usual = UsualReadout();
			Stage.Frames(&Usual, 0.3f);
			InPlace(TEXT("usual"));
			if (Size.Y > 1000.0) { TestEqual(*FString::Printf(TEXT("%s: nothing is left out"), *On), D->LeftOut(), 0); }
			for (const TCHAR* L : { TEXT("Speed"), TEXT("Throttle"), TEXT("Shields"), TEXT("Mission") }) { Whole(TEXT("usual"), L); }
			D->EachLabel([&](const UTextBlock& L, float Room) { TestTrue(*FString::Printf(TEXT("%s: the name %s (%.0f) has room before what it names (%.0f)"), *On, *L.GetText().ToString(), L.GetDesiredSize().X, Room), L.GetDesiredSize().X <= Room - 4.f); });

			// A bad day: everything hurt, rocks coming, and names that go on.
			FFlightReadout Bad = UsualReadout(); Bad.Alert = 2;
			Bad.Left[1].Add(TEXT("Damage"), TEXT("Shields 40%, Phasers 12%, Torpedoes 55%*, Warp drive 30%*, Impulse engines 71%, Sensors 60%, Life support 88%"), 0).With(TEXT("* under repair"));
			Bad.Left[1].Add(TEXT("Crew"), TEXT("401 fit, 63 wounded, 21 critical, 17 dead"), 1);
			for (int32 i = 0; i < 14; ++i) { Bad.Left[3].Add(TEXT("Impact"), FString::Printf(TEXT("ALPHA CENTAURI B %d, %d.5 h"), i, i), i < 6 ? 0 : 1).With(TEXT("A rock with a longish name to it will miss by 12.4 km")); }
			Bad.Left[3].Lines[0].Value = TEXT("THE LONG NAME OF A MISSION THAT TAKES TWO LINES OF THE COLUMN OR IT MAY BE THREE");
			for (int32 i = 0; i < 30; ++i) { Stage.Say(TEXT("Lt. Cmdr. Rhys Dahl the elder"), FString::Printf(TEXT("Report %d: life support is back to full, and the port nacelle has been seen to, but it wants watching for the rest of the watch, Captain."), i), 20.f); }
			Stage.Frames(&Bad, 0.6f);
			InPlace(TEXT("a bad day"));
			TestTrue(*FString::Printf(TEXT("%s: some of it is left out (%d), and most of what matters is not"), *On, D->LeftOut()), D->LeftOut() > 0 && D->LinesShown() >= 4);
			for (const TCHAR* L : { TEXT("Speed"), TEXT("Shields"), TEXT("Hull") }) { Whole(TEXT("a bad day"), L); }
			// Of thirty things said the last is there, whole; and of one thing too long, its beginning.
			auto LastIn = [&](const FString& What, bool bWhole)
			{
				const UTextBlock* T = D->LastMessage(); if (!TestNotNull(*FString::Printf(TEXT("%s, %s: something is said"), *On, *What), T)) { return; }
				TestTrue(*FString::Printf(TEXT("%s, %s: the last said is the last"), *On, *What), T->GetText().ToString() == Stage.Said.Last().Text);
				const FSlateRect R = RectOf(T);
				TestTrue(*FString::Printf(TEXT("%s, %s: it %s is in its place %s"), *On, *What, *FUIStage::Said(R), *FUIStage::Said(RectOf(D->MessagePart()))), FUIStage::Within(R, RectOf(D->MessagePart())) && R.GetSize().Y > 15.f);
				if (bWhole) { TestTrue(*FString::Printf(TEXT("%s, %s: and all of it"), *On, *What), R.GetSize().Y >= T->GetDesiredSize().Y - 1.f); }
			};
			LastIn(TEXT("thirty things said"), true);
			TestTrue(*FString::Printf(TEXT("%s: those there is no room for are left out (%d stand)"), *On, D->MessagesShown()), D->MessagesShown() >= 1 && D->MessagesShown() < 30);
			FString Long; for (int32 i = 0; i < 60; ++i) { Long += FString::Printf(TEXT("Line %d of a list that somebody asked for at the console\n"), i); }
			Stage.Say(FString(), Long, 20.f); Stage.Frames(&Bad, 0.5f);
			LastIn(TEXT("a list of sixty lines"), false);
			InPlace(TEXT("a list of sixty lines"));
			TestNull(*FString::Printf(TEXT("%s: what matters least went first"), *On), D->ValueOf(TEXT("Position")));

			// And back: all of it again, and nothing said still standing when its time is over.
			Stage.Frames(&Usual, 21.f, 0.5f);
			InPlace(TEXT("after"));
			TestEqual(*FString::Printf(TEXT("%s: nothing said stands for ever"), *On), D->MessagesShown(), 0);
			if (Size.Y > 1000.0) { TestEqual(*FString::Printf(TEXT("%s: and nothing is left out again"), *On), D->LeftOut(), 0); }
		}
	}

	// The loading screen comes over everything, and goes.
	FFlightStage Stage(FVector2D(1920.0, 1080.0), ELcarsTypeface::Lcars);
	FLoadingReadout Load; Load.bOn = true; Load.Progress = 0.43f; Load.Done = 12; Load.Total = 40; Load.Now = TEXT("Raising the mountains of a world with a name that will not end"); for (int32 i = 0; i < 20; ++i) { Load.Recent.Add(FString::Printf(TEXT("The hull of ship %d"), i)); }
	Stage.Display->ShowLoading(Load); Stage.Frames(nullptr, 0.2f);
	TestTrue(TEXT("the loading screen is up"), Stage.Display->LoadingScreen()->GetVisibility() != ESlateVisibility::Collapsed);
	Load.bOn = false; Stage.Display->ShowLoading(Load); Stage.Frames(nullptr, 1.5f);
	TestTrue(TEXT("and is gone when all is made"), Stage.Display->LoadingScreen()->GetVisibility() == ESlateVisibility::Collapsed);
	return true;
}

#endif
