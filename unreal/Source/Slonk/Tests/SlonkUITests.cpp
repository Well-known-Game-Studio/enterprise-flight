// Slonk - automation tests for the panels: what is written and how it is set, the captain's odds against the rolls they
// are the odds of, and every panel laid out and painted (headless, with no window) with what it usually has and with a
// good deal more than it has room for: nothing may be out of the captain's reach, whatever there is of it.

#include "Misc/AutomationTest.h"
#include "../FleetCompany.h"
#include "../Assize.h"
#include "../CrewPanel.h"
#include "../CrewRoster.h"
#include "../Exploration.h"
#include "../FlightDisplay.h"
#include "../Fleet.h"
#include "../Frontier.h"
#include "../HailPanel.h"
#include "../LcarsPanels.h"
#include "../LcarsProse.h"
#include "../LcarsWidgets.h"
#include "../MissionPanel.h"
#include "../Missions.h"
#include "../Sentry.h"
#include "../ShipConduct.h"
#include "../ShipSystemsComponent.h"
#include "../SpaceVessel.h"
#include "../StarshipPawn.h"
#include "../ContactWatch.h"
#include "../StarshipWeaponsComponent.h"
#include "../VesselDesign.h"
#include "../Ark.h"
#include "../Hand.h"
#include "../MsdPanel.h"
#include "../SlonkUIRoot.h"
#include "../SnareComponent.h"
#include "../SpaceTraffic.h"
#include "../StarChartPanel.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/RichTextBlock.h"
#include "Components/VerticalBox.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Input/HittestGrid.h"
#include "Misc/App.h"
#include "Rendering/DrawElements.h"
#include "Input/Events.h"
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
		/** So long, a frame at a time, in the game's order: laid out, then (from the paint) what it shows read and what moves
		 *  moved on, and painted. */
		void Frames(float Seconds, float Dt = 0.05f)
		{
			for (float T = 0.f; T < Seconds; T += Dt)
			{
				Now += Dt;
				FApp::SetCurrentTime(FApp::GetCurrentTime() + Dt);   // (what comes in comes in by the app's clock)
				Window->SlatePrepass(1.f);
				Panel->MoveOn(Dt);
				const FGeometry Whole = FGeometry::MakeRoot(Size, FSlateLayoutTransform(1.f));
				FSlateWindowElementList Out(Window);
				Grid.SetHittestArea(FVector2f::ZeroVector, FVector2f(Size)); Grid.Clear();
				Window->Paint(FPaintArgs(nullptr, Grid, FVector2f::ZeroVector, Now, Dt), Whole, FSlateRect(FVector2D::ZeroVector, Size), Out, 0, FWidgetStyle(), true);
			}
		}
		/** The ship in the Sol system, with this in hailing range. */
		void At(const FString& Name, const FString& System = TEXT("Sol")) { FMissionShipState Here; Here.SystemName = System; Here.Nearby.Add(Name); Missions->AdvanceSeconds(System == TEXT("Sol") ? 0.f : 1.5f, Here); }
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
			// (Laid out afresh from the panel down: what is scrolled out of sight is not painted, and has no place of its own.)
			TMap<const SWidget*, FGeometry> Known;
			const FSlateRect Frame = Rect(Panel->GetFrame());
			Test.TestTrue(*FString::Printf(TEXT("%s: the frame %s is in the window"), *What, *Said(Frame)), Within(Frame, FSlateRect(FVector2D::ZeroVector, Size)) && Frame.GetSize().Y > 100.0);
			for (const ULcarsButtonBinding* B : Panel->GetBindings())
			{
				const UButton* Button = B ? B->Button.Get() : nullptr;
				const TSharedPtr<SWidget> S = Button ? Button->GetCachedWidget() : nullptr;
				if (!S || !Out(Button)) { continue; }
				FSlateRect R;
				if (!Test.TestTrue(*FString::Printf(TEXT("%s: \"%s\" has a place"), *What, *B->Label), Panel->WhereIs(Button, R, Known))) { continue; }
				const FVector2f Its(R.GetSize());
				if (IsMore(*B) && Its.Y < 1.f) { continue; }   // (there only when there are more than fit)
				Test.TestTrue(*FString::Printf(TEXT("%s: \"%s\" %s can be pressed"), *What, *B->Label, *Said(R)), Its.X >= 38.f && Its.Y >= 24.f);
				const UScrollBox* In = ScrollOf(Button);
				if (!In) { Test.TestTrue(*FString::Printf(TEXT("%s: \"%s\" %s is in the frame %s"), *What, *B->Label, *Said(R), *Said(Frame)), Within(R, Frame)); continue; }
				// In something that scrolls: no wider than it, and no further along than it goes.
				FSlateRect View; Panel->WhereIs(In, View, Known);
				Test.TestTrue(*FString::Printf(TEXT("%s: \"%s\" %s is no wider than what scrolls it %s"), *What, *B->Label, *Said(R), *Said(View)), R.Left >= View.Left - 1.5f && R.Right <= View.Right + 1.5f);
				Test.TestTrue(*FString::Printf(TEXT("%s: \"%s\": what scrolls it is in sight %s"), *What, *B->Label, *Said(View)), Within(View, Frame) && View.GetSize().Y >= 60.0);
				const float Past = R.Bottom - View.Bottom, Before = View.Top - R.Top;
				Test.TestTrue(*FString::Printf(TEXT("%s: \"%s\" is %.0f past the end of its box, which scrolls %.0f more"), *What, *B->Label, Past, In->GetScrollOffsetOfEnd() - In->GetScrollOffset()), Past <= In->GetScrollOffsetOfEnd() - In->GetScrollOffset() + 2.f && Before <= In->GetScrollOffset() + 2.f);
			}
		}
		/** Every button that is out, on and in sight is what the pointer finds at its middle: painted, and under nothing else. */
		void Found(FAutomationTestBase& Test, const FString& What)
		{
			TMap<const SWidget*, FGeometry> Known; const FSlateRect Frame = Rect(Panel->GetFrame()); int32 Looked = 0;
			for (const ULcarsButtonBinding* B : Panel->GetBindings())
			{
				const UButton* Button = B ? B->Button.Get() : nullptr; const TSharedPtr<SWidget> Is = Button ? Button->GetCachedWidget() : nullptr;
				if (!Is || !Out(Button) || !Button->GetIsEnabled()) { continue; }
				FSlateRect R, View = Frame; const UScrollBox* In = ScrollOf(Button);
				if (!Panel->WhereIs(Button, R, Known) || (In && !Panel->WhereIs(In, View, Known))) { continue; }
				if (IsMore(*B) && R.GetSize().Y < 4.f) { continue; }
				if (!Test.TestTrue(*FString::Printf(TEXT("%s: \"%s\" %s has a size"), *What, *B->Label, *Said(R)), R.GetSize().X >= 4.f && R.GetSize().Y >= 4.f)) { continue; }
				if (!Within(R, View)) { continue; }
				auto Finds = [&](const FVector2f& At) { return Grid.GetBubblePath(At, 0.f, false, INDEX_NONE).ContainsByPredicate([&](const FWidgetAndPointer& W) { return &W.Widget.Get() == Is.Get(); }); };
				++Looked;
				Test.TestTrue(*FString::Printf(TEXT("%s: the pointer finds \"%s\" %s"), *What, *B->Label, *Said(R)), Finds(FVector2f(R.GetCenter())));
			}
			Test.TestTrue(*FString::Printf(TEXT("%s: there were buttons to look for (%d)"), *What, Looked), Looked > 3);
		}
		static bool IsMore(const ULcarsButtonBinding& B) { return B.Label == TEXT("More above") || B.Label == TEXT("More below"); }
		/** Every button there is come to by the arrow keys, from wherever they begin, and in sight when they are on it. */
		void ByTheKeys(FAutomationTestBase& Test, const FString& What)
		{
			const FKey Ways[] = { EKeys::Left, EKeys::Right, EKeys::Up, EKeys::Down };
			TSet<UButton*> Come; TArray<UButton*> Next;
			auto Held = [&]() -> UButton* { for (const ULcarsButtonBinding* B : Panel->GetBindings()) { if (ULcarsButton* L = B ? Cast<ULcarsButton>(B->Button.Get()) : nullptr) { if (L->IsHeld()) { return L; } } } return nullptr; };
			auto Found = [&]() { if (UButton* H = Held()) { if (!Come.Contains(H)) { Come.Add(H); Next.Add(H); } } };
			// From a place, one step each way; a list on the way is gone through, and left at each end and side of it.
			auto Steps = [&](TFunctionRef<void()> From)
			{
				for (const FKey& Way : Ways)
				{
					From(); Panel->PressKey(Way); Found();
					if (!Panel->IsHolding() || Held()) { continue; }
					for (const FKey& Out : Ways) { From(); Panel->PressKey(Way); for (int32 i = 0; i < 80 && Panel->IsHolding() && !Held(); ++i) { Panel->PressKey(Out); } Found(); }
				}
			};
			Steps([&]() { Panel->LetGo(); });
			while (Next.Num() > 0)
			{
				UButton* From = Next.Pop();
				Panel->Hold(From); Frames(0.4f);
				if (const UScrollBox* In = ScrollOf(From)) { Test.TestTrue(*FString::Printf(TEXT("%s: the keys are on \"%s\" %s, and it is in sight %s"), *What, *Panel->HeldName(), *Said(Rect(From)), *Said(Rect(In))), Within(Rect(From), Rect(In), 2.f)); }
				Steps([&]() { Panel->LetGo(); Panel->Hold(From); });
			}
			Panel->LetGo();
			for (const ULcarsButtonBinding* B : Panel->GetBindings())
			{
				UButton* Button = B ? B->Button.Get() : nullptr;
				if (Button && Out(Button) && Button->GetIsEnabled() && !IsMore(*B)) { Test.TestTrue(*FString::Printf(TEXT("%s: the keys come to \"%s\""), *What, *B->Label), Come.Contains(Button)); }
			}
		}
		/** Whether these words stand anywhere on the panel, whole. */
		bool Reads(const FString& Words) const
		{
			bool bFound = false;
			Panel->WidgetTree->ForEachWidget([&](UWidget* W) { const UTextBlock* T = Cast<UTextBlock>(W); bFound = bFound || (T && Out(T) && T->GetText().ToString().Equals(Words, ESearchCase::IgnoreCase)); });
			return bFound;
		}
		/** And these somewhere in the text of the page, a paragraph of it or its line of what is due. */
		bool Tells(const FString& Words) const
		{
			bool bFound = false;
			Panel->WidgetTree->ForEachWidget([&](UWidget* W) { const UTextBlock* T = Cast<UTextBlock>(W); const URichTextBlock* P = Cast<URichTextBlock>(W); bFound = bFound || (T && T->GetText().ToString().Contains(Words)) || (P && P->GetText().ToString().Contains(Words)); });
			return bFound;
		}
		/** The rows of a list cover all of the place it has, each where it is seen to be. */
		bool Covered(const ULcarsList* L) const
		{
			const FSlateRect View = Rect(L->GetScroll()); float Top = View.Bottom, Foot = View.Top; int32 Good = 0;
			for (int32 i = L->FirstMade(); i < L->FirstMade() + L->Made() && i < L->Num(); ++i)
			{
				const UWidget* W = L->RowWidget(i); const FSlateRect R = W ? Rect(W) : FSlateRect();
				if (R.Bottom <= View.Top || R.Top >= View.Bottom || R.GetSize().Y < 10.f) { continue; }
				Top = FMath::Min(Top, R.Top); Foot = FMath::Max(Foot, R.Bottom); ++Good;
			}
			return Good > 0 && Top <= View.Top + L->RowStep() * 0.2f && Foot >= View.Bottom - L->RowStep() * 0.2f;
		}
		/** How far the row furthest from its own place is from it: a row is painted where a list of all of them would have it. */
		float Astray(const ULcarsList* L) const
		{
			const FSlateRect View = Rect(L->GetScroll()), All = Rect(L->GetScroll()->GetChildAt(0));
			const float Scale = View.GetSize().Y / FMath::Max((float)L->GetScroll()->GetCachedGeometry().GetLocalSize().Y, 1.f); float Most = 0.f;
			for (int32 i = L->FirstMade(); i < FMath::Min(L->FirstMade() + L->Made(), L->Num()); ++i)
			{
				const UWidget* W = L->RowWidget(i); if (!W) { continue; }
				const FSlateRect R = Rect(W); const float Is = All.Top + i * L->RowStep() * Scale;
				if (Is + L->RowStep() * Scale < View.Top || Is > View.Bottom) { continue; }   // (out of sight, and not painted)
				Most = FMath::Max(Most, FMath::Abs(R.Top - Is));
			}
			return Most;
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
	const FString M = Marked(TEXT("The *Reliant* < the Reliant & Reliants > all"), { TEXT("Reliant") });
	FString Bare = M; for (const TCHAR* Ours : { TEXT("<n>"), TEXT("<b>"), TEXT("</>"), TEXT("&lt;"), TEXT("&gt;"), TEXT("&amp;") }) { Bare.ReplaceInline(Ours, TEXT("")); }
	TestFalse(*FString::Printf(TEXT("no bare bracket or ampersand is left in \"%s\""), *M), Bare.Contains(TEXT("<")) || Bare.Contains(TEXT(">")) || Bare.Contains(TEXT("&")));
	TestTrue(TEXT("made safe"), M.Contains(TEXT("&lt;")) && M.Contains(TEXT("&amp;")));
	TestTrue(TEXT("a name is a name"), M.Contains(TEXT("<n>Reliant</>")));
	TestTrue(TEXT("but not in another word"), M.Contains(TEXT(" Reliants")));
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkUICrewReactionsTest, "Slonk.UI.CrewReactions", UITestFlags)
bool FSlonkUICrewReactionsTest::RunTest(const FString&)
{
	if (!FSlateApplication::IsInitialized()) { return true; }
	FUIStage S;
	auto* P=S.Open<UCrewPanel>();
	P->ShowPage(UCrewPanel::Reactions);
	S.Frames(.5f);
	TestEqual(TEXT("no earlier selection leaks in"),P->GetSelected(),INDEX_NONE);
	FCommandDecision D;
	D.Load=EShipSystem::Impulse;
	D.Seconds=6.f;
	D.Heat=.4f;
	S.Roster->NoteDecision(D);
	S.Frames(.5f);
	auto* First=S.Roster->FindMutable(P->GetSelected());
	if (!TestNotNull(TEXT("first observer selected"),First)) { return false; }
	TestTrue(TEXT("file has an explanation"),First->Reaction.Sequence==1 && !First->Reaction.Reason.IsEmpty());
	First->Condition=ECrewCondition::Away;
	D.Load=EShipSystem::Shields;
	D.Result=EShipOrderResult::Trip;
	S.Roster->NoteDecision(D);
	S.Frames(.5f);
	const auto* Second=S.Roster->Find(P->GetSelected());
	TestTrue(TEXT("new decision replaces the absent observer"),Second && Second!=First &&
		Second->Reaction.Sequence==2 && Second->Reaction.Order.Contains(TEXT("tripped")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkUIDebriefTest, "Slonk.UI.Debrief", UITestFlags)
bool FSlonkUIDebriefTest::RunTest(const FString&)
{
	if (!FSlateApplication::IsInitialized()) { return true; }
	FUIStage S;
	auto* P = S.Open<UCrewPanel>();
	FString Answer;
	TestFalse(TEXT("nothing to discuss yet"), P->OpenDebrief());
	FCommandDecision D;
	D.Load = EShipSystem::Phasers;
	D.Seconds = 7.f;
	D.Heat = .45f;
	S.Roster->NoteDecision(D);
	TestFalse(TEXT("voice must have a visible account"), P->DiscussSelected(Answer));
	TestTrue(TEXT("open engineering debrief"),P->OpenDebrief());
	S.Frames(1.f);
	const auto* Engineer = S.Roster->DebriefOfficer();
	TestTrue(TEXT("the selected engineer witnessed the decision"),Engineer && Engineer->Id == P->GetSelected());
	TestTrue(TEXT("listen with the button"),P->ClickButton(TEXT("Hear them out")));
	S.Frames(.5f);
	TestTrue(TEXT("voice cannot double a click"),Engineer && !Engineer->Reaction.FollowUp.IsEmpty() && !P->DiscussSelected(Answer));
	S.Roster->NoteDecision(D);
	TestFalse(TEXT("no acting on an unseen update"), P->DiscussSelected(Answer));
	S.Frames(.5f);
	TestTrue(TEXT("new decision now visible"), P->DiscussSelected(Answer));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkUICommandHistoryTest, "Slonk.UI.CommandHistory", UITestFlags)
bool FSlonkUICommandHistoryTest::RunTest(const FString&)
{
	if (!FSlateApplication::IsInitialized()) { return true; }
	FUIStage S;
	auto* P = S.Open<UCrewPanel>();
	FCommandDecision D;
	D.Load = EShipSystem::Sensors; D.Result = EShipOrderResult::Flushed; D.Heat = .45f; D.Seconds = 7.f;
	S.Roster->NoteDecision(D);
	TestTrue(TEXT("engineer available"), P->OpenDebrief());
	S.Frames(.5f);
	FString Reply;
	const int32 Id = P->GetSelected();
	TestTrue(TEXT("discussion"), P->DiscussSelected(Reply));
	S.Frames(.5f);
	TestTrue(TEXT("history from private file"), P->ClickButton(TEXT("Command history")));
	S.Frames(.5f);
	S.Roster->NoteAdviceAction(ECrewAdvice::CheckCoolant);
	S.Roster->RecordMissionTrust(TEXT("Survey"), TEXT("Completed"));
	S.Frames(.5f);
	TestTrue(TEXT("same witness remains visible"), P->GetSelected()==Id && S.Roster->Find(Id)->Captain.Followed==1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkUIEngineeringTest, "Slonk.UI.Engineering", UITestFlags)
bool FSlonkUIEngineeringTest::RunTest(const FString&)
{
	if (!FSlateApplication::IsInitialized()) { return true; }
	FUIStage S;
	AStarshipPawn* Us=S.World->SpawnActor<AStarshipPawn>();
	ULcarsPanel::StandInShip=Us;
	auto* Panel=S.Open<UEngineeringPanel>();
	auto* Sys=Us->Systems.Get();
	TestTrue(TEXT("chief responds"),Panel->ClickButton(TEXT("Engineering advice")) && Sys->GetLog().Last().Text.Contains(TEXT("stable")));
	TestTrue(TEXT("coolant available"),Panel->ClickButton(TEXT("Coolant report")) && Sys->GetLog().Last().Text.Contains(TEXT("4 of 4")));
	Sys->DamageConduit(EShipSystem::Sensors,0,1.f);
	Sys->DamageConduit(EShipSystem::Sensors,1,1.f);
	TestTrue(TEXT("connect bypass"),Panel->ClickButton(TEXT("Emergency bypass to Sensors")) && Sys->BypassLoad()==EShipSystem::Sensors);
	TestTrue(TEXT("remove bypass"),Panel->ClickButton(TEXT("Emergency bypass to Sensors")) && Sys->BypassLoad()==EShipSystem::Count);
	Sys->RestoreDamage(false,{});
	TestTrue(TEXT("grid readout"),Panel->ClickButton(TEXT("Reactor report")) && Sys->GetLog().Last().Text.Contains(TEXT("Reactor")));
	Sys->BeginOverdrive(EShipSystem::Impulse,1.f);
	TestTrue(TEXT("restore limits"),Panel->ClickButton(TEXT("End overdrive")) && Sys->PushedSystem()==EShipSystem::Count);
	Sys->DamageConduit(EShipSystem::Shields,0,.9f);
	TestTrue(TEXT("operate starboard breaker"),Panel->ClickButton(TEXT("Switch Shields to starboard")) &&
		Sys->Conduits(EShipSystem::Shields).Active==1);
	Sys->DamageConduit(EShipSystem::Warp,1,.7f);
	TestTrue(TEXT("bulk bypass"),Panel->ClickButton(TEXT("Bypass damage")) && Sys->Conduits(EShipSystem::Warp).Active==0);
	TestTrue(TEXT("report"),Panel->ClickButton(TEXT("Conduit report")) && Sys->GetLog().Last().Text.Contains(TEXT("Warp")));
	TestTrue(TEXT("select source and load"),Panel->ClickButton(TEXT("Power from Phasers")) &&
		Panel->ClickButton(TEXT("Power to Shields")) && Sys->Donor()==EShipSystem::Phasers && Sys->Recipient()==EShipSystem::Shields);
	TestTrue(TEXT("reserve"),Panel->ClickButton(TEXT("Emergency power to Sensors")) && Sys->EmergencyLoad()==EShipSystem::Sensors);
	TestTrue(TEXT("second team"),Panel->ClickButton(TEXT("Team two to Warp drive")) && Sys->SecondPriority()==EShipSystem::Warp);
	TestTrue(TEXT("restore defaults"),Panel->ClickButton(TEXT("Balance Power")) && Panel->ClickButton(TEXT("Auto Repair")) &&
		Sys->Recipient()==EShipSystem::Count && Sys->EmergencyLoad()==EShipSystem::Count && Sys->SecondPriority()==EShipSystem::Count);
	// A source chosen, and the board shut on it: opened again it is not kept in hand.
	Panel->ActivateWidget();
	TestTrue(TEXT("a source"),Panel->ClickButton(TEXT("Power from Phasers")));
	Panel->DeactivateWidget();
	Panel->ActivateWidget();
	TestTrue(TEXT("is let go with the board"),Panel->ClickButton(TEXT("Power to Shields")) && Sys->Recipient()==EShipSystem::Shields && Sys->Donor()==EShipSystem::Count);
	ULcarsPanel::StandInShip=nullptr;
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
			Look(S.Open<UHailPanel>(), TEXT("Hailing"));
			Look(S.Open<UMedicalPanel>(), TEXT("Sickbay"));
			Look(S.Open<UTurboliftPanel>(), TEXT("Turbolift"));
			Look(S.Open<UCrewPanel>(), TEXT("Crew"));
			{ UMissionPanel* P = S.Open<UMissionPanel>(); Look(P, TEXT("Missions")); P->ShowPage(UMissionPanel::Others); S.Frames(1.f); Look(P, TEXT("Missions, the peoples")); }
			Look(S.Open<UMsdPanel>(), TEXT("Systems display"));
			Look(S.Open<UStarChartPanel>(), TEXT("Star chart"));
			// A dialog with a message longer than it has room for, and more buttons than fit side by side.
			ULcarsPopup* Pop = S.Open<ULcarsPopup>(0.f);
			Pop->Title = TEXT("Confirm"); Pop->Buttons = { TEXT("Yes"), TEXT("No"), TEXT("Ask me again") };
			for (int32 i = 0; i < 12 + Crowd; ++i) { Pop->Message += TEXT("It is a long thing to be asked, and there is more of it than there is room for. "); }
			Pop->Populate(); S.Frames(1.f);
			S.Reachable(*this, FString::Printf(TEXT("A dialog, %d more, %.0f wide"), Crowd, Size.X));
			S.ByTheKeys(*this, FString::Printf(TEXT("A dialog, %d more, %.0f wide"), Crowd, Size.X));
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkUIHailTest, "Slonk.UI.Hail", UITestFlags)
bool FSlonkUIHailTest::RunTest(const FString& Parameters)
{
	// The channel, opened, turned from one ship to another, closed, and opened again upon other company.
	FUIStage S(5);
	AStarshipPawn* Us = S.World->SpawnActor<AStarshipPawn>(FVector::ZeroVector, FRotator::ZeroRotator); Us->Systems->bCrewModel = false; ULcarsPanel::StandInShip = Us;
	auto Add = [&S](EStarshipClass Class, const TCHAR* Name, double Km)
	{
		AProceduralStarship* V = S.World->SpawnActor<AProceduralStarship>(FVector(Km * 1.0e5, 0.0, 0.0), FRotator::ZeroRotator);
		V->ShipClass = Class; V->Seed = 7; V->VesselName = Name; V->SizeCm = SlonkDesign::WorkingLength(Class); V->bCanWarp = false; V->PatrolRadiusCm = 0.0; V->CruiseSpeed = 0.0; V->FitOut(); return V;
	};
	AProceduralStarship* A = Add(EStarshipClass::Miranda, TEXT("USS Reliance"), 50.0), *B = Add(EStarshipClass::Constitution, TEXT("USS Potemkin"), 100.0);
	UHailPanel* P = S.Open<UHailPanel>();
	TestTrue(TEXT("The nearer of two"), P->OnChannel() == A->Conduct && !P->ShowsWords());
	TestTrue(TEXT("She answers us"), UShipConductComponent::HailFrom(*Us, *A->Conduct, SlonkMind::EHail::Greet));
	P->Next(); TestTrue(TEXT("The other, who has said nothing"), P->OnChannel() == B->Conduct && !P->ShowsWords());
	P->Next(); TestTrue(TEXT("The first again, and what she said"), P->OnChannel() == A->Conduct && P->ShowsWords());
	P->Next(); TestTrue(TEXT("which is not the other's"), P->OnChannel() == B->Conduct && !P->ShowsWords());
	P->Next(); S.Reachable(*this, TEXT("Hailing, with somebody there"));
	// Closed with the one on it, and she is gone when it is opened again.
	P->DeactivateWidget(); A->SetActorLocation(FVector(9.0e8, 0.0, 0.0)); P->ActivateWidget();
	TestTrue(TEXT("Opened again it is whoever is there now"), P->OnChannel() == B->Conduct && !P->ShowsWords());
	// And nobody is changed for another under the captain's hand.
	P->DeactivateWidget(); A->SetActorLocation(FVector(2.0e6, 0.0, 0.0)); P->ActivateWidget(); TestTrue(TEXT("The nearer, back again"), P->OnChannel() == A->Conduct);
	// She is asked to join us, does, and is told what to do; and somebody else can always be called.
	const FString Join(TEXT("Join us for a while")), Call(TEXT("Any Starfleet ship: who can join us?")), Cover = SlonkAid::OrderText(SlonkAid::EOrder::Cover), Attack = SlonkAid::OrderText(SlonkAid::EOrder::Attack), Go = SlonkAid::OrderText(SlonkAid::EOrder::Go);
	TestTrue(TEXT("She can be asked"), P->RowNames().Contains(Join) && P->RowNames().Last() == Call && !P->RowNames().Contains(Cover));
	P->PressForTest(Join); TestTrue(TEXT("She is coming, and can be told not to"), Us->Company->Find(A) && P->RowNames() == TArray<FString>({ Go, Call }));
	for (int32 i = 0; i < 80; ++i) { Us->Company->TickComponent(0.25f, LEVELTICK_All, nullptr); }
	P->Next(); P->Next(); TestTrue(TEXT("With us she takes orders"), P->OnChannel() == A->Conduct && P->RowNames().Num() == (int32)SlonkAid::EOrder::Count + 1 && P->RowNames().Contains(Attack) && !P->RowNames().Contains(Join));
	S.Reachable(*this, TEXT("Hailing, with a ship of our own company"));
	P->PressForTest(Cover); TestTrue(TEXT("and does as she is told"), A->Conduct->GetOrder() == SlonkAid::EOrder::Cover);
	P->PressForTest(Attack); TestTrue(TEXT("but not with nothing to attack"), A->Conduct->GetOrder() == SlonkAid::EOrder::Cover);
	P->PressForTest(Go); TestTrue(TEXT("Let go, she is asked again like anybody"), !Us->Company->Find(A) && P->RowNames().Contains(Join));
	// With nobody near, there is still the call.
	P->DeactivateWidget(); for (AProceduralStarship* V : { A, B }) { V->SetActorLocation(FVector(9.0e8, 0.0, 0.0)); } P->ActivateWidget();
	TestTrue(TEXT("Nobody within hail, and the call is there"), !P->OnChannel() && P->RowNames() == TArray<FString>({ Call }));
	S.Reachable(*this, TEXT("Hailing, with nobody there"));
	P->PressForTest(Call); TestEqual(TEXT("Called, one comes"), Us->Company->GetMembers().Num(), 1);
	// A ship that calls for help can be asked whether she means it, however far off she is; and nobody is called to out of the dark with nothing to go by.
	S.World->SpawnActor<ASpaceTraffic>(); FRandomStream Rng(9); const FString Dark(TEXT("Whoever is out there, show yourself")), Prove(TEXT("Ask her what only her captain would know")), Accuse(TEXT("We know what this is: come out"));
	P->DeactivateWidget(); TestTrue(TEXT("Somebody calls"), Us->Snares->Set(SlonkSnare::EKind::Call, Rng, true)); P->ActivateWidget();
	TestTrue(*(TEXT("She can be asked, and told: ") + FString::Join(P->RowNames(), TEXT(" | "))), P->OnChannel() == Us->Snares->GetCaller()->Conduct && P->RowNames().Contains(Prove) && P->RowNames().Contains(Accuse) && !P->RowNames().Contains(Dark));
	S.Reachable(*this, TEXT("Hailing a ship that calls for help"));
	// Asked with the keys until she has answered, and once more: the row is where it was, and nobody is told that she lies.
	Us->Snares->RollForTest = 0.f; P->PressKey(EKeys::Down); for (int32 i = 0; i < 40 && P->HeldName() != Prove; ++i) { P->PressKey(P->HeldName().IsEmpty() ? EKeys::Right : EKeys::Down); }
	if (TestEqual(TEXT("The keys are on it"), P->HeldName(), Prove)) { P->PressKey(EKeys::Enter); TestTrue(TEXT("She has answered"), Us->Snares->Get().HasAnswered() && P->HeldName() == Prove); P->PressKey(EKeys::Enter); P->PressKey(EKeys::Enter); TestTrue(TEXT("and has not been accused"), Us->Snares->Get().IsOn() && P->HeldName() == Prove && P->RowNames().Contains(Accuse)); }
	for (int32 i = 0; i < 200; ++i) { Us->Snares->Run(0.1f); }
	Us->Snares->RollForTest = 0.99f; P->DeactivateWidget(); P->ActivateWidget(); P->PressForTest(Accuse); TestTrue(TEXT("They sit it out"), Us->Snares->Get().IsOn() && !Us->Snares->Get().CanAccuse()); auto Told = [Us]() { int32 N = 0; for (const FBridgeLogEntry& L : Us->Systems->GetLog()) { N += L.Text.Contains(TEXT("This has gone on long enough")); } return N; };
	const int32 Once = Told(); P->PressForTest(Accuse); TestTrue(TEXT("and are not told the same again at once"), Once > 0 && Told() == Once);
	Us->Snares->Clear(); Us->Snares->RollForTest = 0.f; TestTrue(TEXT("Somebody else calls"), Us->Snares->Set(SlonkSnare::EKind::Call, Rng, true));
	P->DeactivateWidget(); P->ActivateWidget(); P->PressForTest(Accuse); TestTrue(TEXT("and those behind her come out"), Us->Snares->Get().GetStage() == SlonkSnare::EStage::Found && !P->RowNames().Contains(Accuse));
	P->DeactivateWidget(); Us->Snares->Clear(); TestTrue(TEXT("Somebody follows us"), Us->Snares->Set(SlonkSnare::EKind::Shadow, Rng, true)); P->ActivateWidget(); TestFalse(TEXT("Nothing to go by, nobody to call to"), P->RowNames().Contains(Dark));
	for (int32 i = 0; i < 4000 && !Us->Snares->HasSuspicion(); ++i) { Us->Snares->Run(0.1f); }
	P->DeactivateWidget(); P->ActivateWidget(); TestTrue(TEXT("and with something there is"), P->RowNames().Contains(Dark)); P->PressForTest(Dark);
	TestTrue(TEXT("Called to once, she is let think"), Us->Snares->Get().GetStage() == SlonkSnare::EStage::Found || Us->Snares->Get().DeafLeft() > 0.f);
	// On the tactical board one that we are locked on has her range for as long as the watch has her.
	P->DeactivateWidget(); Us->Snares->Clear(); AProceduralStarship* Gone = Add(EStarshipClass::D7, TEXT("Kesh'dar"), 9.0e5); Us->Weapons->LockedTarget = Gone; S.Open<UTacticalPanel>(); TestTrue(TEXT("Out of sight she has none"), S.Tells(TEXT("Out of sight.")));
	Gone->SetActorLocation(FVector(3.0e6, 0.0, 0.0)); for (int32 i = 0; i < 40; ++i) { Us->Watch->TickComponent(0.05f, LEVELTICK_All, nullptr); } S.Frames(1.f); const FString Far = FString::Printf(TEXT("%.1f km"), UContactWatchComponent::RangeCm(Us, Gone) / 1.0e5);
	TestTrue(TEXT("The watch has her again"), UContactWatchComponent::Has(Us, Gone)); TestFalse(TEXT("and she is in sight on the board"), S.Tells(TEXT("Out of sight."))); TestTrue(*FString::Printf(TEXT("%s off"), *Far), S.Tells(Far));
	ULcarsPanel::StandInShip = nullptr;
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkUIKeysTest, "Slonk.UI.Keys", UITestFlags)
bool FSlonkUIKeysTest::RunTest(const FString& Parameters)
{
	// No mouse at all: every button of every panel come to by the arrows, with few of them and with more than fit.
	for (const int32 Crowd : { 0, 12 })
	{
		FUIStage S(13, Crowd);
		for (int32 i = 0; i < 4; ++i) { S.Missions->DevSpawn((EMissionKind)i, EMissionSource::Starfleet); }
		auto Go = [&](ULcarsPanel* P, const TCHAR* Name) { S.ByTheKeys(*this, FString::Printf(TEXT("%s, %d more"), Name, Crowd)); };
		Go(S.Open<UMainMenuPanel>(), TEXT("Main menu"));
		Go(S.Open<UControlsPanel>(), TEXT("Controls"));
		Go(S.Open<USettingsPanel>(), TEXT("Settings"));
		Go(S.Open<UScienceLogPanel>(), TEXT("Science log"));
		Go(S.Open<UEngineeringPanel>(), TEXT("Engineering"));
		Go(S.Open<UTacticalPanel>(), TEXT("Tactical"));
		Go(S.Open<UHailPanel>(), TEXT("Hailing"));
		Go(S.Open<UMedicalPanel>(), TEXT("Sickbay"));
		Go(S.Open<UTurboliftPanel>(), TEXT("Turbolift"));
		Go(S.Open<UMsdPanel>(), TEXT("Systems display"));
		Go(S.Open<UStarChartPanel>(), TEXT("Star chart"));
		{ UCrewPanel* P = S.Open<UCrewPanel>(); Go(P, TEXT("Crew")); P->SetOpen(true); S.Frames(1.f); Go(P, TEXT("A crew file")); }
		{ UMissionPanel* P = S.Open<UMissionPanel>(); Go(P, TEXT("Missions")); }
	}

	// Held down, a key goes along a list, and does nothing twice.
	{
		FUIStage S(3);
		UCrewPanel* P = S.Open<UCrewPanel>(); P->ShowPage(UCrewPanel::Everyone); S.Frames(1.f);
		ULcarsList* L = P->GetList();
		auto At = [&]() { for (int32 i = 0; i < L->Num(); ++i) { if (L->Row(i).bOn) { return i; } } return (int32)INDEX_NONE; };
		const int32 From = At();
		P->PressKey(EKeys::Down); for (int32 i = 0; i < 30; ++i) { P->PressKey(EKeys::Down, false, true); S.Frames(0.05f); }
		TestEqual(TEXT("down the list, the key held"), At(), From + 31);
		S.Frames(0.5f); TestTrue(TEXT("and the list has gone with it"), L->InSight(From + 31) && S.Covered(L));
		P->PressKey(EKeys::Enter); S.Frames(1.f); TestTrue(TEXT("Enter opens"), P->IsOpen());
		P->PressKey(EKeys::BackSpace); S.Frames(1.f); TestFalse(TEXT("Backspace shuts"), P->IsOpen());
		P->PressKey(EKeys::Enter, false, true); S.Frames(0.3f); TestFalse(TEXT("a key that is only still down opens nothing"), P->IsOpen());
	}

	// From the main menu, the keys it names.
	{
		FUIStage S(3);
		UMainMenuPanel* P = S.Open<UMainMenuPanel>(0.5f);
		for (const FKey& Key : { EKeys::M, EKeys::Hyphen, EKeys::Equals, EKeys::Slash, EKeys::H }) { TestTrue(*FString::Printf(TEXT("%s, from the main menu"), *Key.ToString()), P->PressKey(Key)); }
	}

	// The left stick chooses in a list as the arrows do.
	{
		FUIStage S(3);
		UCrewPanel* P = S.Open<UCrewPanel>(); P->ShowPage(UCrewPanel::Everyone); S.Frames(1.f);
		const int32 Was = P->GetSelected(); P->PressKey(EKeys::Gamepad_LeftStick_Down); S.Frames(0.2f);
		TestTrue(TEXT("the stick goes down the list"), P->GetSelected() != Was);
		TestFalse(TEXT("and to no button"), P->IsHolding());
	}

	// What the keys were on is let go with its page and with its panel: Enter does not do it again from another place.
	{
		FUIStage S(3);
		UCrewPanel* P = S.Open<UCrewPanel>(); P->SetOpen(true); S.Frames(1.f);
		P->PressKey(EKeys::Right); TestTrue(TEXT("held, on the page"), P->IsHolding());
		P->PressKey(EKeys::BackSpace); TestFalse(TEXT("let go when it is shut"), P->IsHolding());
		P->PressKey(EKeys::Enter); S.Frames(1.f); TestTrue(TEXT("so Enter opens it"), P->IsOpen());
		P->PressKey(EKeys::Right); S.Frames(0.2f); TestTrue(TEXT("held again"), P->IsHolding());
		P->DeactivateWidget(); TestFalse(TEXT("let go when the panel is shut"), P->IsHolding());
		P->ActivateWidget(); S.Frames(0.3f); TestFalse(TEXT("and when it is shown again"), P->IsHolding());
		// Held by a tab, the keys go along with it; held by anything else, it is let go.
		P->SetOpen(false); S.Frames(1.f); P->PressKey(EKeys::Left); const FString Tab = P->HeldName(); TestFalse(TEXT("a tab is held"), Tab.IsEmpty());
		P->PressKey(EKeys::Tab); S.Frames(0.2f); TestTrue(*FString::Printf(TEXT("the next is (\"%s\", then \"%s\")"), *Tab, *P->HeldName()), P->IsHolding() && P->HeldName() != Tab);
	}

	// A dialog: the keys begin on the answer that does nothing, and the one pressed is the one they are on.
	for (const bool bOther : { false, true })
	{
		FUIStage S(3); int32 Got = -1;
		ULcarsPopup* Pop = S.Open<ULcarsPopup>(0.f);
		Pop->Title = TEXT("Confirm"); Pop->Message = TEXT("Let the reserves go?"); Pop->Buttons = { TEXT("Let them go"), TEXT("Keep them") }; Pop->OnChoice = [&Got](int32 i) { Got = i; };
		Pop->Populate(); S.Frames(1.f);
		TestEqual(TEXT("a dialog begins on its last answer"), Pop->HeldName(), FString(TEXT("Keep them")));
		if (bOther) { Pop->PressKey(EKeys::Left); S.Frames(0.2f); TestEqual(TEXT("the arrow goes to the other"), Pop->HeldName(), FString(TEXT("Let them go"))); }
		else { Pop->LetGo(); Pop->PressKey(EKeys::Left); TestEqual(TEXT("after the mouse, the arrows begin on the last again"), Pop->HeldName(), FString(TEXT("Keep them"))); }
		Pop->PressKey(EKeys::Enter);
		TestEqual(TEXT("and Enter gives it"), Got, bOther ? 0 : 1);
	}

	// What was chosen on a page is not carried out from another, nor when the page is come back to.
	{
		FUIStage S(21);
		UMissionPanel* P = S.Open<UMissionPanel>();
		const int32 Id = S.Missions->DevSpawn(EMissionKind::Anomaly, EMissionSource::Event); const FMission* M = S.Missions->Find(Id);
		if (!TestNotNull(TEXT("a mission"), M)) { return true; }
		S.At(M->TargetName); FString Reply; if (M->State == EMissionState::Offered) { S.Missions->Accept(Id, Reply); }
		S.Frames(0.2f); P->Select(Id); P->SetOpen(true); S.Frames(1.f);
		TestTrue(TEXT("it is open"), P->IsOpen() && P->GetSelected() == Id && M->State == EMissionState::Active);
		const int32 Lines = M->Log.Num();
		P->PressKey(EKeys::One); S.Frames(0.3f);
		TestTrue(TEXT("a number chooses"), P->GetOption() >= 0);
		P->PressKey(EKeys::BackSpace); S.Frames(1.f);
		TestEqual(TEXT("the page shut, nothing is chosen"), P->GetOption(), -1);
		P->PressKey(EKeys::Enter); S.Frames(1.f);
		TestTrue(TEXT("Enter opens it"), P->IsOpen());
		P->PressKey(EKeys::Enter); S.Frames(0.5f);
		TestEqual(TEXT("and carries out nothing that was not chosen"), M->Log.Num(), Lines);
		S.ByTheKeys(*this, TEXT("A mission, open"));
		P->PressKey(EKeys::One); S.Frames(0.3f); const int32 Chosen = P->GetOption();
		P->PressKey(EKeys::One, false, true); TestEqual(TEXT("a number still down does not let it go"), P->GetOption(), Chosen);
		S.ByTheKeys(*this, TEXT("A mission, a choice made"));
		TestEqual(TEXT("the arrows choose nothing by themselves"), P->GetOption(), Chosen);
		// Chosen by the arrows and Enter, a second Enter carries it out, as the hint says; and a number is what Enter is for
		// whatever was held.
		P->ChooseOption(Chosen); S.Frames(0.3f); TestEqual(TEXT("let go"), P->GetOption(), -1);
		UButton* Line = nullptr; for (const ULcarsButtonBinding* B : P->GetBindings()) { if (B && B->Label == M->Current()->Options[Chosen].Text) { Line = B->Button.Get(); } }
		if (TestNotNull(TEXT("its line"), Line))
		{
			P->Hold(Line); P->PressKey(EKeys::Enter); S.Frames(0.3f);
			TestEqual(TEXT("chosen by Enter"), P->GetOption(), Chosen);
			const FString On = P->HeldName(); TestTrue(*FString::Printf(TEXT("the keys are on what carries it out (\"%s\")"), *On), On == TEXT("Carry it out") || On == TEXT("So order"));
			P->PressKey(EKeys::One); TestFalse(TEXT("a number lets go of what is held"), P->IsHolding());
			if (P->GetOption() < 0) { P->PressKey(EKeys::One); }
			S.Frames(0.3f); P->PressKey(EKeys::Enter); S.Frames(0.5f);
			TestTrue(TEXT("and Enter carries it out"), M->Log.Num() > Lines || !M->IsOpen());
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkUITalkTest, "Slonk.UI.Talk", UITestFlags)
bool FSlonkUITalkTest::RunTest(const FString& Parameters)
{
	// What comes back from an order: all of it to be read, a piece at a time when it is more than the line has room for.
	FUIStage S(5);
	UMainMenuPanel* P = S.Open<UMainMenuPanel>();
	const FString Rest = P->HintNow();
	TestTrue(TEXT("the keys are on the hint line"), Rest.Contains(TEXT("Esc")));
	FString Long; for (int32 i = 0; i < 60; ++i) { Long += FString::Printf(TEXT("word%d "), i); }
	P->Notice(Long, Lcars::Sky, 6.f); P->Notice(TEXT("The second thing said"), Lcars::Red, 6.f);
	TSet<FString> Read; bool bSecond = false; float Took = 0.f;
	for (; Took < 60.f; Took += 0.1f) { S.Frames(0.1f, 0.1f); const FString Now = P->HintNow(); TArray<FString> W; Now.ParseIntoArrayWS(W); for (const FString& Each : W) { Read.Add(Each); } bSecond |= Now.Contains(TEXT("The second thing said")); if (Now == Rest) { break; } }
	int32 Missing = 0; for (int32 i = 0; i < 60; ++i) { Missing += Read.Contains(FString::Printf(TEXT("word%d"), i)) ? 0 : 1; }
	TestEqual(TEXT("every word of a long answer has stood there"), Missing, 0);
	TestTrue(TEXT("and what was said with it"), bSecond);
	TestTrue(*FString::Printf(TEXT("and then the keys again (%.0f s)"), Took), Took > 3.f && Took < 40.f);
	P->Notice(TEXT("An old thing"), Lcars::Sky, 9.f); S.Frames(0.5f); P->Notice(TEXT("A new thing"), Lcars::Sky, 9.f); S.Frames(0.2f);
	TestEqual(TEXT("what is said later takes its place"), P->HintNow(), FString(TEXT("A new thing")));

	// Said together, each stands as long as it takes to read, however long was asked; and a list of any length ends.
	S.Frames(12.f); TestEqual(TEXT("the keys again"), P->HintNow(), Rest);
	for (int32 i = 0; i < 40; ++i) { P->Notice(FString::Printf(TEXT("Thing %d"), i), Lcars::Sky, 14.f); }
	bool bThird = false; for (Took = 0.f; Took < 120.f && P->HintNow() != Rest || Took == 0.f; Took += 0.1f) { S.Frames(0.1f, 0.1f); bThird |= Took < 8.f && P->HintNow() == TEXT("Thing 2"); }
	TestTrue(TEXT("the third of them within a few seconds"), bThird);
	TestTrue(*FString::Printf(TEXT("and the keys again in time (%.0f s)"), Took), Took < 40.f);

	// On the bridge: what is said in one breath is one message, in its order; an alarm is by itself; and said again it is
	// said once.
	USlonkUIRoot* Root = CreateWidget<USlonkUIRoot>(S.World, USlonkUIRoot::StaticClass());
	if (!TestNotNull(TEXT("the bridge's own part"), Root)) { return true; }
	Root->AddToRoot();
	auto Say = [&](const TCHAR* Text, const FLinearColor& Color, const TCHAR* Who = TEXT("")) { Root->AddMessage(Text, Color, 5.f, Who); };
	Say(TEXT("The list:"), Lcars::Sky); Say(TEXT("one"), Lcars::Ink); Say(TEXT("two"), Lcars::Ink); Say(TEXT("Hull stress"), Lcars::Red); Say(TEXT("No such place"), Lcars::Orange); Say(TEXT("three"), Lcars::Ink); Say(TEXT("Aye, Captain."), Lcars::Sky, TEXT("Helm")); Say(TEXT("Aye, Captain."), Lcars::Sky, TEXT("Tactical"));
	const int32 All = 5;
	TestEqual(TEXT("a list, an alarm, another list and two answers are five"), Root->GetMessages().Num(), All);
	if (Root->GetMessages().Num() == All) { TestTrue(TEXT("a list with a refusal in it has its colour"), Root->GetMessages()[2].Color == Lcars::Orange && Root->GetMessages()[2].Text == TEXT("No such place\nthree")); }
	if (Root->GetMessages().Num() == All) { TestEqual(TEXT("the list in its order"), Root->GetMessages()[0].Text, FString(TEXT("The list:\none\ntwo"))); }
	FApp::SetCurrentTime(FApp::GetCurrentTime() + 1.0);
	Say(TEXT("The list:"), Lcars::Sky); Say(TEXT("one"), Lcars::Ink); Say(TEXT("two"), Lcars::Ink);
	TestEqual(TEXT("and asked for again it is there once"), Root->GetMessages().Num(), All);
	if (Root->GetMessages().Num() == All) { TestEqual(TEXT("as the last said"), Root->GetMessages().Last().Text, FString(TEXT("The list:\none\ntwo"))); }
	static_cast<UVisual*>(Root)->ReleaseSlateResources(true); Root->RemoveFromRoot();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkUIMotionTest, "Slonk.UI.Motion", UITestFlags)
bool FSlonkUIMotionTest::RunTest(const FString& Parameters)
{
	// Whatever is set to move: there to be pressed from the first frame, all of it out at the end, and a list never blank.
	for (const ELcarsMotion Motion : { ELcarsMotion::Full, ELcarsMotion::Quick, ELcarsMotion::Off })
	{
		FUIStage S(3); Lcars::SetMotion(Motion);
		const FString On = FString::Printf(TEXT("motion %d"), (int32)Motion);
		UMissionPanel* Board = S.Open<UMissionPanel>(0.05f);
		S.Reachable(*this, On + TEXT(", missions, the first frame"));
		for (int32 i = 0; i < 12; ++i) { S.Found(*this, FString::Printf(TEXT("%s, missions, frame %d"), *On, i + 1)); S.Frames(0.05f); }
		S.Frames(2.f); S.Reachable(*this, On + TEXT(", missions")); S.Found(*this, On + TEXT(", missions"));
		{
			const double T0 = FPlatformTime::Seconds(); for (int32 i = 0; i < 200; ++i) { Board->GetFrame()->ForceLayoutPrepass(); }
			AddInfo(FString::Printf(TEXT("the board measured in %.3f ms"), (FPlatformTime::Seconds() - T0) * 5.0));
		}
		UCrewPanel* P = S.Open<UCrewPanel>(); P->ShowPage(UCrewPanel::Everyone); S.Frames(1.f);
		ULcarsList* L = P->GetList(); UScrollBox* Box = L->GetScroll();
		TestTrue(*(On + TEXT(": the list is covered")), S.Covered(L));
		// The wheel, turned faster than it scrolls; and back up.
		int32 Blank = 0; float Off = 0.f; const TSharedRef<SWidget> Slate = Box->TakeWidget();
		for (const float Turn : { -1.f, 1.f })
		{
			for (int32 i = 0; i < 40; ++i)
			{
				const FGeometry G = Slate->GetCachedGeometry(); const FVector2D Mid(G.GetLayoutBoundingRect().GetCenter());
				Slate->OnMouseWheel(G, FPointerEvent(0, Mid, Mid, TSet<FKey>(), EKeys::MouseWheelAxis, Turn, FModifierKeysState()));
				S.Frames(0.05f); Blank += S.Covered(L) ? 0 : 1; Off = FMath::Max(Off, S.Astray(L));
			}
			for (int32 i = 0; i < 10; ++i) { S.Frames(0.05f); Blank += S.Covered(L) ? 0 : 1; }
			if (Turn < 0.f) { TestTrue(*FString::Printf(TEXT("%s: the wheel scrolls it (%.0f)"), *On, Box->GetScrollOffset()), Box->GetScrollOffset() > 200.f); }
		}
		TestEqual(*(On + TEXT(": frames with a blank in the list")), Blank, 0);
		TestTrue(*FString::Printf(TEXT("%s: every row in its place while it scrolls (%.1f off)"), *On, Off), Off < 1.5f);
		// Scrolled somewhere, and then the crew changes: it stays there.
		Box->SetScrollOffset(3000.f); S.Frames(1.f);
		const int32 First = L->FirstMade();
		S.Roster->WoundMember(S.Roster->GetRoster()[300].Id, false, false, TEXT("a test")); S.Frames(0.5f);
		TestTrue(*FString::Printf(TEXT("%s: the list keeps its place when what is in it changes (%.0f)"), *On, Box->GetScrollOffset()), FMath::Abs(Box->GetScrollOffset() - 3000.f) < 2.f && FMath::Abs(L->FirstMade() - First) <= 1);
		// A row's own place far off is gone to without going through all the rest.
		P->PressKey(EKeys::Down); S.Frames(Motion == ELcarsMotion::Off ? 0.1f : 0.6f);
		TestTrue(*(On + TEXT(": the keys bring back the chosen one")), S.Covered(L) && L->FirstMade() < First);
		// From far down a long list to a short one and back: no frame of either with a blank in it.
		Box->SetScrollOffset(12000.f); S.Frames(1.f); Blank = 0;
		for (const int32 Page : { (int32)UCrewPanel::Staff, (int32)UCrewPanel::Everyone })
		{
			P->ShowPage(Page);
			for (int32 i = 0; i < 12; ++i) { S.Frames(0.05f); const FSlateRect View = S.Rect(Box); Blank += L->Num() * L->RowStep() < View.GetSize().Y || S.Covered(L) ? 0 : 1; }
		}
		TestEqual(*(On + TEXT(": frames with a blank when the list is another")), Blank, 0);
		// Somebody's file opened from far down, and shut: the rows in their places on every frame of the fold.
		// (Opened in the same breath as it is gone to, before the list has moved.)
		auto Chosen = [&]() { for (int32 i = 0; i < L->Num(); ++i) { if (L->Row(i).bOn) { return i; } } return (int32)INDEX_NONE; };
		for (int32 i = 0; i < 14; ++i) { P->PressKey(EKeys::PageDown); }
		Off = 0.f; Blank = 0; int32 Lost = 0;
		for (const bool bOpen : { true, false }) { P->SetOpen(bOpen); for (int32 i = 0; i < 16; ++i) { S.Frames(0.05f); Off = FMath::Max(Off, S.Astray(L)); Blank += S.Covered(L) ? 0 : 1; Lost += L->InSight(Chosen()) ? 0 : 1; } }
		TestEqual(*(On + TEXT(": frames of the fold without the one that is chosen")), Lost, 0);
		TestTrue(*FString::Printf(TEXT("%s: every row in its place while it folds (%.1f off, row %d)"), *On, Off, L->FirstMade()), Off < 1.5f && L->FirstMade() > 50);
		TestEqual(*(On + TEXT(": frames with a blank while it folds")), Blank, 0);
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
		const UWidget* W = L->RowWidget(Index); const FSlateRect ListBounds = S.Rect(L->GetScroll()), R = W ? S.Rect(W) : FSlateRect();
		TestTrue(*FString::Printf(TEXT("%s: row %d %s is in the list %s"), What, Index, *S.Said(R), *S.Said(ListBounds)), W && S.Within(R, ListBounds) && R.GetSize().Y > 10.0);
	};
	Seen(Row, TEXT("its cap is in sight"));
	S.Reachable(*this, TEXT("A crew file"));
	// Another by the keys, and back to the list, which opens out again.
	P->SetOpen(false); S.Frames(1.5f);
	TestTrue(TEXT("the list is wide again"), L->GetCachedGeometry().GetLocalSize().X > 600.f);
	L->GetScroll()->SetScrollOffset(0.f); S.Frames(0.3f); Seen(0, TEXT("the first, at the top"));
	L->GetScroll()->SetScrollOffset(L->GetScroll()->GetScrollOffsetOfEnd()); S.Frames(0.3f); Seen(All - 1, TEXT("the last, at the end"));
	// In trouble: somebody's file stays open, and theirs, when they are out of it; and then the next is chosen.
	for (int32 i : { 200, 220, 240 }) { S.Roster->WoundMember(S.Roster->GetRoster()[i].Id, false, false, TEXT("a test")); }
	P->ShowPage(UCrewPanel::Trouble); S.Frames(0.5f);
	TestTrue(TEXT("those in trouble are those in trouble"), L->Num() == S.Roster->InTrouble().Num() && L->Num() >= 3);
	P->PressKey(EKeys::Down); S.Frames(0.2f);
	const int32 Whose = P->GetSelected(); FString NextName = L->Num() > 2 ? L->Row(2).Title : FString();
	P->SetOpen(true); S.Frames(1.f);
	if (FCrewMember* Well = S.Roster->FindMutable(Whose)) { Well->Condition = ECrewCondition::Fit; Well->Stress = 0.1f; for (float& N : Well->Needs) { N = 0.9f; } }
	S.Roster->WoundMember(S.Roster->GetRoster()[10].Id, false, false, TEXT("a test")); S.Frames(0.5f);
	TestFalse(TEXT("they are out of trouble"), S.Roster->InTrouble().Contains(Whose));
	TestTrue(TEXT("and their file is still the one open"), P->GetSelected() == Whose && P->IsOpen());
	P->SetOpen(false); S.Frames(1.f);
	TestTrue(TEXT("shut, it is somebody else who is chosen, in their place"), P->GetSelected() != Whose && S.Roster->InTrouble().Contains(P->GetSelected()));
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
		S.Missions->DevQuiet();   // (hours go by in this, and what is on the page is to be all that comes up)
		UMissionPanel* P = S.Open<UMissionPanel>();
		for (int32 k = 0; k < (int32)EMissionKind::Count; ++k)
		{
			// (The inquest first, what still runs, where they went, and the same hand: their hours are not begun in a loop in time, and the loop, once
			// here, stays.)
			static_assert((int32)EMissionKind::Inquest + 4 == (int32)EMissionKind::Count, "the four that are opened first are the last four there are");
			const EMissionKind Kind = k == 0 ? EMissionKind::Inquest : k == 1 ? EMissionKind::Sentry : k == 2 ? EMissionKind::Ark : k == 3 ? EMissionKind::Hand : (EMissionKind)(k - 4);
			// (There is no burned world here to find one at: one is named.)
			const bool bBurned = Kind == EMissionKind::Inquest || Kind == EMissionKind::Sentry || Kind == EMissionKind::Ark || Kind == EMissionKind::Hand;
			if (Kind == EMissionKind::Hand)
			{
				// (Nor is there anybody by any of the stars, till somebody is.)
				TArray<FString> Stars; for (const FCatalogueEntry& E : S.Exploration->GetCatalogue()) { Stars.Add(E.Designation); }
				for (int32 n = 0; n < Stars.Num(); ++n) { TArray<FPeopleThere> There; if (n > 0) { FPeopleThere& One = There.AddDefaulted_GetRef(); One.World = Stars[n] + TEXT(" III"); One.YearDays = 40.0 + 97.3 * (n * 5 % 11); One.Age = n % 5; } S.Exploration->SetPeoplesForTest(Stars[n], There); }
				IConsoleManager::Get().FindConsoleVariable(TEXT("slonk.Hand.Kept"))->Set((int32)EHandKept::Hidden, ECVF_SetByCode);
			}
			const int32 Id = bBurned ? S.Missions->DevSpawnAt(Kind, EMissionSource::Event, Kind == EMissionKind::Inquest ? FString(TEXT("Ashfall II")) : Kind == EMissionKind::Sentry ? FString(TEXT("Ashfall III")) : S.Exploration->GetCatalogue()[0].Designation + TEXT(" II"), FString()) : S.Missions->DevSpawn(Kind, EMissionSource::Event);
			IConsoleManager::Get().FindConsoleVariable(TEXT("slonk.Hand.Kept"))->Set(-1, ECVF_SetByCode);
			const FMission* M = S.Missions->Find(Id);
			if (!M) { TestTrue(*FString::Printf(TEXT("%s: one to open"), *UMissionSubsystem::KindName(Kind)), !bBurned); continue; }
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
				S.Frames(0.05f); S.Found(*this, FString::Printf(TEXT("%s, choice %d, its first frame"), *Name, i));
				S.Frames(0.1f);
				TestEqual(*FString::Printf(TEXT("%s: choice %d is chosen"), *Name, i), P->GetOption(), i);
				S.Reachable(*this, FString::Printf(TEXT("%s, choice %d"), *Name, i));
				// What carries it out does not scroll away.
				for (const TCHAR* Label : { TEXT("Carry it out"), TEXT("So order") })
				{
					for (const ULcarsButtonBinding* B : P->GetBindings()) { if (B && B->Label == Label && B->Button.IsValid()) { TestTrue(*FString::Printf(TEXT("%s, choice %d: \"%s\" is in the frame"), *Name, i, Label), !S.ScrollOf(B->Button.Get()) && S.Within(S.Rect(B->Button.Get()), Frame)); } }
				}
			}
			// An order to the ship is given at a press, and says that the next takes it back.
			for (int32 i = 0; i < St->Options.Num() && Kind == EMissionKind::LostBoat; ++i)
			{
				if (!M->Offers(St->Options[i]) || !UMissionSubsystem::IsStanding(*M, St->Options[i])) { continue; }
				S.Frames(0.2f); TestFalse(*(Name + TEXT(": no order is given yet")), S.Reads(TEXT("Take it back")));
				const FString Was = St->Options[i].Text;
				if (!TestTrue(*(Name + TEXT(": the order is given")), P->ClickButton(Was))) { break; }
				S.Frames(0.4f);
				TestTrue(*FString::Printf(TEXT("%s: it is given (now \"%s\")"), *Name, *St->Options[i].Text), UMissionSubsystem::IsGiven(*M, St->Options[i]) && St->Options[i].Text != Was);
				TestTrue(*(Name + TEXT(": it can be taken back")), S.Reads(TEXT("Take it back")));
				break;
			}
			// What is to be shown the thing over a burned world is given so too, and says how it stands, either way.
			if (Kind == EMissionKind::Sentry)
			{
				TestTrue(*(Name + TEXT(": the hours there are")), S.Reads(TEXT("8 hours left")));
				const FMissionOption& Lamps = St->Options[0]; const FString Was = Lamps.Text, Stood = UMissionSubsystem::StandsNow(*M, Lamps);
				TestTrue(*(Name + TEXT(": how the lamps are")), !Stood.IsEmpty() && S.Reads(*Stood));
				// The page is read on where it was, and is laid out in its first frame as it stays: neither typed out again nor heaped up.
				auto Places = [&]() { TArray<float> T; TMap<const SWidget*, FGeometry> Known; FSlateRect R; for (const UVerticalBox* In : { P->GetReading(), P->GetAside() }) { for (const UWidget* W : In->GetAllChildren()) { T.Add(P->WhereIs(W, R, Known) ? R.Top : -1.f); T.Add(R.GetSize().Y); } } return T; };
				P->GetReadScroll()->SetScrollOffset(40.f); S.Frames(0.2f);
				const float Along = P->GetReadScroll()->GetScrollOffset();
				if (TestTrue(*(Name + TEXT(": the order is given")), P->ClickButton(Was)))
				{
					S.Frames(0.05f); const TArray<float> First = Places();
					TestTrue(*(Name + TEXT(": it is there at once")), S.Reads(*UMissionSubsystem::StandsNow(*M, Lamps)) && Lamps.Text != Was);
					int32 Comes = 0; for (const UVerticalBox* In : { P->GetReading(), P->GetAside() }) { for (const UWidget* W : In->GetAllChildren()) { Comes += W->IsA<ULcarsReveal>() ? 1 : 0; } }
					TestEqual(*(Name + TEXT(": nothing on the page is let in anew")), Comes, 0);
					S.Frames(0.4f); const TArray<float> Then = Places(); const FString Stands = UMissionSubsystem::StandsNow(*M, Lamps);
					TestEqual(*(Name + TEXT(": read on from where it was")), P->GetReadScroll()->GetScrollOffset(), Along, 0.5f);
					float Off = First.Num() == Then.Num() ? 0.f : 1.0e6f; for (int32 n = 0; n < First.Num() && Off < 1.0e6f; ++n) { Off = FMath::Max(Off, FMath::Abs(First[n] - Then[n])); }
					TestTrue(*FString::Printf(TEXT("%s: laid out as it stays from its first frame (%d places, %.1f off)"), *Name, First.Num(), Off), First.Num() > 20 && Off < 1.f);
					TestTrue(*FString::Printf(TEXT("%s: \"%s\" is \"%s\" now"), *Name, *Stood, *Stands), Stands != Stood && Lamps.Text != Was && S.Reads(*Stands));
				}
				S.Reachable(*this, Name + TEXT(", ordered"));
				// What is refused says so at the head of the page, till what it was refused for is changed.
				const auto Probe = [&]() { P->ChooseOption(SlonkSentry::SignCount); S.Frames(0.1f); return P->ClickButton(TEXT("Carry it out")) || P->ClickButton(TEXT("So order")); };
				if (TestTrue(*(Name + TEXT(": a probe is sent")), Probe()))
				{
					S.Frames(0.4f);
					if (Probe()) { S.Frames(0.4f); }   // (shown the same again, there is nothing to learn by it)
					TestTrue(*(Name + TEXT(": a second like it is refused")), S.Reads(TEXT("Not done")));
					P->ClickButton(Lamps.Text); S.Frames(0.4f);
					TestFalse(*(Name + TEXT(": and that is not said of what is ordered now")), S.Reads(TEXT("Not done")));
				}
			}
			// The days that have gone by, their sky laid out star by star, and then the ship herself: each page with every choice on it.
			if (Kind == EMissionKind::Ark)
			{
				TestTrue(*(Name + TEXT(": no days gone yet")), S.Tells(TEXT("The book was opened today")));
				const auto Do = [&](const TCHAR* Does) { const TArray<FMissionOption>& O = M->Current()->Options; FMissionOutcome Out; FString Said; const int32 i = O.IndexOfByPredicate([Does](const FMissionOption& Each) { return Each.Does == FName(Does); }); return i != INDEX_NONE && S.Missions->Act(Id, i, Out, Said); };
				const auto Choices = [&](const FString& Page)
				{
					S.Frames(1.2f); S.Reachable(*this, Page);
					for (int32 i = 0; i < M->Current()->Options.Num(); ++i) { if (M->Offers(M->Current()->Options[i])) { P->ChooseOption(i); S.Frames(0.15f); S.Reachable(*this, FString::Printf(TEXT("%s, choice %d"), *Page, i)); } }
				};
				TestTrue(*(Name + TEXT(": their sky")), Do(TEXT("Sky"))); Choices(Name + TEXT(", their sky"));
				const TArray<FArkStar> Sky = S.Missions->ArkSky(*M); const FString Star = Sky[SlonkArk::Taken(M->Gauges).Star].Name;
				TestTrue(*(Name + TEXT(": the star is there to be read")), S.Tells(Star));
				for (const FArkStar& Each : S.Missions->ArkMight(*M)) { TestTrue(*FString::Printf(TEXT("%s: a course can be laid in for %s"), *Name, *Each.Name), S.Reads(*Each.Name)); }
				S.At(FString(), Star); S.Frames(0.3f); S.At(FString(), Star);
				TestEqual(*(Name + TEXT(": found")), M->Stage, 1); Choices(Name + TEXT(", alongside"));
				TestTrue(*(Name + TEXT(": and it says so")), S.Tells(TEXT("She is here, and in no hurry")));
				Do(TEXT("Hail")); Do(TEXT("Look")); Choices(Name + TEXT(", looked over"));
				Do(TEXT("Door")); Choices(Name + TEXT(", aboard")); Do(TEXT("TellGone")); Choices(Name + TEXT(", told"));
			}
			// The drawer, with every calendar in it; over their world; and each page of what comes of asking.
			if (Kind == EMissionKind::Hand)
			{
				TestTrue(*(Name + TEXT(": the days there are")), S.Tells(TEXT("The drawer is sold in 60 days")));
				const auto Do = [&](const TCHAR* Does) { const TArray<FMissionOption>& O = M->Current()->Options; FMissionOutcome Out; FString Said; const int32 i = O.IndexOfByPredicate([Does](const FMissionOption& Each) { return Each.Does == FName(Does); }); return i != INDEX_NONE && S.Missions->Act(Id, i, Out, Said); };
				const auto Choices = [&](const FString& Page)
				{
					S.Frames(1.2f); S.Reachable(*this, Page);
					for (int32 i = 0; i < M->Current()->Options.Num(); ++i) { if (M->Offers(M->Current()->Options[i])) { P->ChooseOption(i); S.Frames(0.15f); S.Reachable(*this, FString::Printf(TEXT("%s, choice %d"), *Page, i)); } }
				};
				for (int32 n = 0; n < 60 && SlonkHand::Unread(SlonkHand::Taken(M->Gauges)) > 0; ++n) { Do(TEXT("Read")); }
				Choices(Name + TEXT(", all read")); TestTrue(*(Name + TEXT(": in our own years")), Do(TEXT("Years"))); Choices(Name + TEXT(", in our own years"));
				for (const UMissionSubsystem::FCourse& Each : S.Missions->CoursesFor(*M)) { TestTrue(*FString::Printf(TEXT("%s: a course can be laid in for %s"), *Name, *Each.To), S.Reads(*Each.To)); }
				TestTrue(*(Name + TEXT(": more than one to choose from")), S.Missions->CoursesFor(*M).Num() > 1);
				const FString Theirs = M->Places[SlonkHand::Taken(M->Gauges).Who];
				const FString Star = S.Missions->StarBy(Theirs); S.At(Theirs, Star); S.Frames(0.3f); S.At(Theirs, Star);
				TestEqual(*(Name + TEXT(": found")), M->Stage, 1); Choices(Name + TEXT(", over their world"));
				Do(TEXT("Look")); Do(TEXT("Listen")); Choices(Name + TEXT(", looked over"));
				Do(TEXT("Papers")); Choices(Name + TEXT(", asked")); Do(TEXT("All")); Choices(Name + TEXT(", told"));
			}
			// The hours there are till the salvager comes, and that she has.
			if (Kind == EMissionKind::Inquest)
			{
				TestTrue(*(Name + TEXT(": the hours there are")), S.Reads(TEXT("10 hours left")));
				const FString World = M->TargetName; FCrewShipState Clock; S.Roster->DevAdvanceHours(11, Clock); S.At(World); S.Frames(1.2f);
				TestTrue(*(Name + TEXT(": and that she is here")), S.Reads(TEXT("She is here")));
				S.Reachable(*this, Name + TEXT(", with the salvager there"));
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
		if (Goes.Num() > 1) { TestFalse(TEXT("and they stay"), S.Missions->WhoGoes(*M, M->Current()->Options[Pick]).Contains(Goes[0])); } else { AddInfo(TEXT("one goes alone: nobody to leave behind")); }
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
				// (As in the game: the frame is measured, and the display's tick comes after, with the paint.)
				Window->SlatePrepass(1.f);
				Display->NativeTick(Whole, Dt);
				if (Now) { Display->Show(*Now); }
				Display->ShowMessages(Said); Display->Advance(Dt); Display->Measure(1.f);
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
				const FSlateRect C = RectOf(D->CourseWidget()), Map = RectOf(D->MapWidget());
				TestTrue(*FString::Printf(TEXT("%s, %s: the course %s is in the window, between the two"), *On, *What, *FUIStage::Said(C)), FUIStage::Within(C, Window) && Apart(C, L) && Apart(C, R));
				TestTrue(*FString::Printf(TEXT("%s, %s: the map's head %s is in the window, under the view's part"), *On, *What, *FUIStage::Said(Map)), FUIStage::Within(Map, Window) && Apart(Map, R) && Apart(Map, L));
				TArray<FSlateRect> Covers; D->Covers(Covers);
				auto Told = [&](const FSlateRect& Is) { for (const FSlateRect& Cover : Covers) { if (FUIStage::Within(Is, Cover, 2.f)) { return true; } } return false; };
				TestTrue(*FString::Printf(TEXT("%s, %s: the markers are told of the column, of the view's part and of the course"), *On, *What), Told(L) && Told(R) && Told(C));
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

			// Another line at each side: there, and all of it, in the frame it comes in; and the figures change without the
			// display being made again.
			{
				FFlightReadout More = Usual; More.Left[2].Add(TEXT("Lock"), TEXT("BORG CUBE, 12 km"), 0); More.Right[0].Add(TEXT("Zoom"), TEXT("x4"));
				const float WasL = RectOf(D->LeftPart()).GetSize().Y, WasR = RectOf(D->RightPart()).GetSize().Y;
				Stage.Frames(&More, 0.04f);
				const float NowL = RectOf(D->LeftPart()).GetSize().Y, NowR = RectOf(D->RightPart()).GetSize().Y;
				TestTrue(*FString::Printf(TEXT("%s: a line more is there at once (%.0f from %.0f, %.0f from %.0f)"), *On, NowL, WasL, NowR, WasR), NowR > WasR && (NowL > WasL || D->LeftOut() > 0));
				Stage.Frames(&More, 0.3f);
				TestTrue(*FString::Printf(TEXT("%s: and it was all there was to come (%.0f, %.0f)"), *On, RectOf(D->LeftPart()).GetSize().Y, RectOf(D->RightPart()).GetSize().Y), FMath::IsNearlyEqual(NowL, (float)RectOf(D->LeftPart()).GetSize().Y, 0.5f) && FMath::IsNearlyEqual(NowR, (float)RectOf(D->RightPart()).GetSize().Y, 0.5f));
				const int32 Times = D->TimesBuilt();
				for (int32 i = 0; i < 10; ++i) { More.Left[0].Lines[0].Value = FString::Printf(TEXT("%d km/s"), 3021649 - 1000 * i); More.Right[1].Lines[0].Value = FString::Printf(TEXT("8328.%d"), i); Stage.Frames(&More, 0.04f); }
				TestEqual(*FString::Printf(TEXT("%s: figures that change are the same lines"), *On), D->TimesBuilt(), Times);
				More.Right[0].Lines.Pop(); Stage.Frames(&More, 0.04f);
				TestEqual(*FString::Printf(TEXT("%s: a line fewer at one side makes only that side again"), *On), D->TimesBuilt(), Times + 1);
			}

			// Two things said, and the first goes: the other stays where it stands on every frame of that.
			{
				Stage.Say(TEXT("Helm"), TEXT("Course laid in, and it is a long one, with a good deal to be said about it on the way there."), 1.f); Stage.Say(TEXT("Tactical"), TEXT("Nothing in range."), 8.f);
				Stage.Frames(&Usual, 0.6f); const int32 Were = D->MessagesShown(); float Most = 0.f; const float At = RectOf(D->LastMessage()).Top;
				for (int32 i = 0; i < 24; ++i) { Stage.Frames(&Usual, 0.05f); Most = FMath::Max(Most, FMath::Abs(RectOf(D->LastMessage()).Top - At)); }
				TestTrue(*FString::Printf(TEXT("%s: one goes (%d, then %d), and the other does not move (%.1f)"), *On, Were, D->MessagesShown(), Most), Were == 2 && D->MessagesShown() == 1 && Most < 0.6f);
				Stage.Said.Reset(); Stage.Frames(&Usual, 0.1f);
			}

			// A bad day: everything hurt, rocks coming, and names that go on.
			FFlightReadout Bad = UsualReadout(); Bad.Alert = 2; Bad.Course = TEXT("ALPHA CENTAURI B 12   1.682 AU   in 12.4 min (24 s real)   AUTOPILOT, WARP   catalogued");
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
			// With the figures put away, what is said is said; and it is not while a panel is open, which says it itself.
			Stage.Display->SetShown(false, true); Stage.Say(TEXT("Helm"), TEXT("Hull stress, Captain. Climb."), 5.f); Stage.Frames(nullptr, 0.5f);
			LastIn(TEXT("the figures put away"), true);
			TestFalse(*FString::Printf(TEXT("%s: and they are"), *On), FUIStage::Out(D->LeftPart()));
			Stage.Display->SetShown(false, false); TestFalse(*FString::Printf(TEXT("%s: over a panel nothing is said twice"), *On), FUIStage::Out(D->MessagePart()));
			Stage.Display->SetShown(true, true); Stage.Frames(&Usual, 0.2f);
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
