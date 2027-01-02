// Slonk - the everyday missions: that every way each is told in reads as it should and can be got through, that what is bold can go
// wrong and is worth it, that each pays what was said, that peoples hear of it, that what comes of it is heard days later, and how often
// anything comes. Headless and off the disk.

#include "Misc/AutomationTest.h"
#include "SlonkVoyage.h"
#include "../EverydayMissions.h"
#include "../MissionPanel.h"
#include "../Standing.h"
#include "../SpaceCulture.h"
#include "../Assize.h"

#if WITH_DEV_AUTOMATION_TESTS

#ifndef SLONK_TEST_FLAGS
#define SLONK_TEST_FLAGS (EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
#endif

namespace SlonkEverydayTest
{
	using K = EMissionKind;
	constexpr K Kinds[] = { K::Anomaly, K::Rescue, K::Derelict, K::Smuggler, K::Contact, K::Survey, K::Delivery, K::Diplomacy, K::Medical, K::Patrol, K::Explore };
	bool IsMet(K Kind) { return Kind == K::Anomaly || Kind == K::Rescue || Kind == K::Derelict || Kind == K::Smuggler || Kind == K::Contact; }
	FString Name(K Kind, int32 n) { return FString::Printf(TEXT("%s %d"), *UMissionSubsystem::KindName(Kind), n + 1); }
	/** One of them made by hand, wherever it is. */
	FMission Made(K Kind, int32 n, bool bStation)
	{
		FMission M; M.Id = 1; M.Kind = Kind; const auto Whom = SlonkEveryday::Whom(Kind, n); M.Group = Whom.Num() > 0 ? FName(Whom[n % Whom.Num()]) : Kind == K::Smuggler ? FName(TEXT("Orion")) : FName();
		M.TargetKind = bStation ? EMissionTarget::Station : IsMet(Kind) ? EMissionTarget::Vessel : EMissionTarget::World; M.TargetName = bStation ? TEXT("Starbase 24") : Kind == K::Smuggler ? TEXT("Orion freighter Kessa") : IsMet(Kind) ? TEXT("S.S. Calypso") : TEXT("Rigel II");
		SlonkEveryday::FPlace At; At.bStation = bStation; SlonkEveryday::Tell(M, n, At); return M;
	}
	/** The regard of the peoples, for a world that is no game's. */
	struct FPowers
	{
		UStandingSubsystem* St = NewObject<UStandingSubsystem>(NewObject<UGameInstance>());
		FPowers() { St->AddToRoot(); St->InitForTest(8000.0); UStandingSubsystem::StandIn = St; }
		~FPowers() { UStandingSubsystem::StandIn = nullptr; St->RemoveFromRoot(); }
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkEverydayTextsTest, "Slonk.Missions.EverydayTexts", SLONK_TEST_FLAGS)
bool FSlonkEverydayTextsTest::RunTest(const FString& Parameters)
{
	using namespace SlonkEverydayTest;
	TSet<FString> Titles, Briefs; int32 Ways = 0, Bolds = 0, Stories = 0;
	TSet<const SlonkEveryday::FLater*> Used;
	for (const K Kind : Kinds)
	{
		TestTrue(UMissionSubsystem::KindName(Kind) + TEXT(": at least three ways to tell it"), SlonkEveryday::Tellings(Kind) >= 3);
		for (int32 n = 0; n < SlonkEveryday::Tellings(Kind); ++n)
		{
			++Stories;
			for (int32 Station = 0; Station < (Kind == K::Medical || Kind == K::Delivery || Kind == K::Diplomacy ? 2 : 1); ++Station)
			{
				const FMission M = Made(Kind, n, Station == 1); const FString Is = Name(Kind, n) + (Station ? TEXT(" aboard a station") : TEXT(""));
				TestTrue(Is + TEXT(": a title, a brief, and something to do"), !M.Title.IsEmpty() && !M.Brief.IsEmpty() && M.Stages.Num() > 0 && M.Standing > 0);
				if (!Station) { bool bHad = false; Titles.Add(M.Title, &bHad); TestFalse(Is + TEXT(": a title of its own"), bHad); Briefs.Add(M.Brief, &bHad); TestFalse(Is + TEXT(": a brief of its own"), bHad); }
				TArray<FString> Said = { M.Title, M.Brief };
				TSet<FName> Exits;
				for (int32 s = 0; s < M.Stages.Num(); ++s)
				{
					const FMissionStage& St = M.Stages[s]; Said.Append({ St.Title, St.Text }); TestTrue(Is + TEXT(": more ways than one out of ") + St.Title, St.Options.Num() >= (s == 0 ? 2 : 1));
					bool bPlain = false, bWhole = false; TSet<FString> Texts; float Boldest = 0.f, Surest = 0.f;
					for (const FMissionOption& O : St.Options)
					{
						++Ways; Said.Append({ O.Text, O.SuccessText }); if (!O.bNeedsSurvey) { Said.Add(O.FailText); } bool bHad = false; Texts.Add(O.Text, &bHad); TestFalse(Is + TEXT(": two ways of one text"), bHad);
						bPlain |= !O.bBold; Bolds += O.bBold ? 1 : 0;
						for (const int32 Next : { O.NextOnSuccess, O.NextOnFail }) { TestTrue(Is + TEXT(": on to what there is"), Next == -1 || (Next > s && M.Stages.IsValidIndex(Next))); }
						if (!O.Exit.IsNone())
						{
							Exits.Add(O.Exit, &bHad); TestFalse(Is + TEXT(": no two ways out by one name, ") + O.Exit.ToString(), bHad); TestTrue(Is + TEXT(": a way out is the end of it"), O.NextOnSuccess < 0 && O.NextOnFail < 0);
							FMission Out = M; Out.Exit = O.Exit; const SlonkEveryday::FLater* L = SlonkEveryday::Later(Out); if (L) { Used.Add(L); }
							Out.Marks.Add(SlonkEveryday::WentIll); TestTrue(Is + TEXT(": gone badly, only what comes of it all the same"), SlonkEveryday::Later(Out) == (L && L->bEither ? L : nullptr));
							if (L) { Said.Append({ SlonkEveryday::Named(L->Text, M), SlonkEveryday::Named(L->From, M) }); TestTrue(Is + TEXT(": in some days"), L->Days >= 2.f && L->Days <= 10.f); }
						}
						if (O.bBold) { TestTrue(Is + TEXT(": it can go wrong, and that is worth less: ") + O.Text, !O.bSure && O.Pays > 0.f && SlonkEveryday::Share(O, false) < SlonkEveryday::Share(O, true)); }
						(O.bBold ? Boldest : Surest) = FMath::Max(O.bBold ? Boldest : Surest, O.Pays); bWhole |= O.Pays == 1.f;
						if (O.bLetGo) { TestTrue(Is + TEXT(": to let it go is an order, and worth next to nothing"), O.bSure && O.Pays <= 0.1f); }
					}
					TestTrue(Is + TEXT(": a way without luck in it, out of ") + St.Title, bPlain);
					// (To risk it has to be worth more than not to. Where there is a world to be charted, the boat is quick instead.)
					if (Boldest > 0.f && !(Kind == K::Explore && s == 0)) { TestTrue(FString::Printf(TEXT("%s: the boldest way out of %s is worth more than the surest (%.2f, %.2f)"), *Is, *St.Title, Boldest, Surest), Boldest > Surest); }
					// (What is said of the first of it, "with the rest done well", has to be a thing that can come true.)
					if (s > 0) { TestTrue(Is + TEXT(": the rest of it can be worth all that there is, in ") + St.Title, bWhole); }
				}
				for (const FString& T : Said)
				{
					if (T.IsEmpty() || T.Contains(TEXT("{")) || T.Contains(TEXT("}")) || T.Contains(TEXT("  ")) || T.Contains(TEXT("..")) || T.Contains(TEXT("S.S. S.S.")) || T.Contains(TEXT(" a Orion")) || T.Contains(TEXT(" a Andorian"))) { AddError(Is + TEXT(": \"") + T + TEXT("\"")); }
				}
			}
		}
	}
	for (const SlonkEveryday::FLater& L : SlonkEveryday::AllLater()) { TestTrue(FString::Printf(TEXT("%s: %s comes of something"), *Name(L.Kind, L.Telling), L.Exit), Used.Contains(&L)); }
	// No name is there twice.
	TSet<FString> Ships; for (const auto& Names : { SlonkEveryday::Civilians(), SlonkEveryday::Orions() }) { for (const TCHAR* N : Names) { bool bHad = false; Ships.Add(N, &bHad); TestFalse(FString(TEXT("a name of its own: ")) + N, bHad); } }
	AddInfo(FString::Printf(TEXT("%d stories, %d ways, %d of them bold; %d things heard later; %d ships' names"), Stories, Ways, Bolds, Used.Num(), Ships.Num()));
	// Told in turn: each once before any is told again, and never the same twice running.
	for (const K Kind : Kinds)
	{
		TArray<FMission> Told; FRandomStream R((int32)Kind + 3); const int32 N = SlonkEveryday::Tellings(Kind);
		for (int32 i = 0; i < N * 4; ++i) { FMission M; M.Kind = Kind; M.Telling = SlonkEveryday::Choose(Kind, Told, SlonkEveryday::FPlace(), R); TestTrue(TEXT("not the same again"), i == 0 || M.Telling != Told.Last().Telling); Told.Add(M); if ((i + 1) % N == 0) { TSet<int32> Of; for (int32 k = i - N + 1; k <= i; ++k) { Of.Add(Told[k].Telling); } if (i < N) { TestEqual(UMissionSubsystem::KindName(Kind) + TEXT(": all of them first"), Of.Num(), N); } } }
	}
	// What can be told by Earth, at a starbase, and between the stars.
	{
		using namespace SlonkEveryday; FPlace Home; Home.bHome = true; FPlace Base; Base.bStation = Base.bBase = true; FPlace Out; Out.bStar = false;
		TestTrue(TEXT("no strangers by Earth, nor dead stars"), !FitsAny(K::Contact, Home) && !Fits(K::Anomaly, 1, Home) && FitsAny(K::Anomaly, Home) && FitsAny(K::Rescue, Home) && FitsAny(K::Smuggler, Home) && Fits(K::Diplomacy, 1, Home) && !Fits(K::Diplomacy, 2, Home));
		TestTrue(TEXT("a starbase has light, and doctors"), !Fits(K::Delivery, 0, Base) && !Fits(K::Medical, 1, Base)); for (const K Kind : { K::Delivery, K::Medical, K::Diplomacy }) { int32 N = 0; for (int32 n = 0; n < Tellings(Kind); ++n) { N += Fits(Kind, n, Base) ? 1 : 0; } TestTrue(TEXT("and there are two at least to choose from"), N >= 2); }
		TestTrue(TEXT("nobody falls into a star where there is none"), !Fits(K::Rescue, 2, Out) && Fits(K::Rescue, 0, Out));
		TArray<FMission> Had; FRandomStream Any(2); for (int32 i = 0; i < 9; ++i) { FMission M; M.Kind = K::Delivery; M.Telling = Choose(K::Delivery, Had, Base, Any); TestTrue(TEXT("one that fits, and not the same again"), Fits(K::Delivery, M.Telling, Base) && (i == 0 || M.Telling != Had.Last().Telling)); Had.Add(M); }
	}
	SlonkEveryday::FPlace Bare; Bare.bAir = false; FRandomStream R(5); TArray<FMission> Told; for (int32 i = 0; i < 12; ++i) { FMission M; M.Kind = K::Survey; M.Telling = SlonkEveryday::Choose(K::Survey, Told, Bare, R); TestTrue(TEXT("no weather where there is no air"), M.Telling < 2); Told.Add(M); }
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkEverydayRiskTest, "Slonk.Missions.EverydayRisk", SLONK_TEST_FLAGS)
bool FSlonkEverydayRiskTest::RunTest(const FString& Parameters)
{
	using namespace SlonkEverydayTest; using namespace SlonkCampaign;
	// What is bold goes wrong between one time in ten and one in four, for most crews; what is careful seldom does. By what the board says of it.
	TArray<float> Bold, Careful; TMap<FString, FVector2f> Each; int32 Low = 0;
	for (int32 Seed = 1; Seed <= 10; ++Seed)
	{
		FVoyage V(Seed * 3); V.Missions->DevQuiet(); V.Tick();
		for (const K Kind : Kinds)
		{
			for (int32 n = 0; n < SlonkEveryday::Tellings(Kind); ++n)
			{
				const FMission M = Made(Kind, n, false);
				for (const FMissionStage& St : M.Stages) { for (const FMissionOption& O : St.Options)
				{
					if (O.bSure) { continue; } const float P = V.Missions->Odds(M, O); (O.bBold ? Bold : Careful).Add(1.f - P);
					if (O.bBold) { FVector2f& E = Each.FindOrAdd(Name(Kind, n) + TEXT(": ") + O.Text.Left(40)); E.X += (1.f - P) / 10.f; Low += P < 0.5f ? 1 : 0; }
				} }
			}
		}
	}
	const auto At = [](TArray<float>& A, float Q) { A.Sort(); return A[FMath::Clamp(FMath::RoundToInt32(Q * (A.Num() - 1)), 0, A.Num() - 1)]; };
	const float B10 = At(Bold, 0.1f), B50 = At(Bold, 0.5f), B90 = At(Bold, 0.9f), C50 = At(Careful, 0.5f), C90 = At(Careful, 0.9f);
	AddInfo(FString::Printf(TEXT("bold, of %d: fails %.0f%% (tenth), %.0f%% (half), %.0f%% (ninetieth), %.0f%% at the worst; careful, of %d: %.0f%%, %.0f%% and %.0f%% at the worst; %d bold ones likelier to fail than not"), Bold.Num(), B10 * 100.f, B50 * 100.f, B90 * 100.f, Bold.Last() * 100.f, Careful.Num(), C50 * 100.f, C90 * 100.f, Careful.Last() * 100.f, Low));
	for (const auto& E : Each) { AddInfo(FString::Printf(TEXT("  %.0f%%  %s"), E.Value.X * 100.f, *E.Key)); }
	TestTrue(TEXT("what is bold can go wrong, and mostly does not"), B10 >= 0.0999f && B50 >= 0.10f && B50 <= 0.25f && B90 <= 0.4f);
	TestTrue(TEXT("what is careful is the safer"), C50 < B10 && C90 <= B50);
	// And it goes as it is said to. One crew, three thousand tries at each; the crew is as it was before every one.
	FVoyage V(5); V.Missions->DevQuiet(); V.Tick();
	TArray<int32> Ids; for (const FCrewMember& C : V.Roster->GetRoster()) { if (C.Department == ECrewDepartment::Engineering && C.IsFit() && Ids.Num() < 3) { Ids.Add(C.Id); } }
	for (const float Over : { 10.f, 20.f, 35.f, 60.f })
	{
		const float Base = V.Roster->Even(ECrewSkill::Engineering, 0.f, Ids), Hard = Base - Over;
		for (int32 Is = 0; Is < 2; ++Is)
		{
			const float Said = V.Roster->Chance(ECrewSkill::Engineering, Hard, Ids, 0.f, NAME_None, Is == 1), Plain = V.Roster->Chance(ECrewSkill::Engineering, Hard, Ids), By = V.Roster->Even(ECrewSkill::Engineering, Hard, Ids); int32 Done = 0, Luck = 0; const int32 Tries = 3000; double Want = 0.0;
			for (int32 i = 0; i < Tries; ++i)
			{
				// (They grow by it, and tire of it: so the chance is asked before each.)
				const float Now = V.Roster->Even(ECrewSkill::Engineering, 0.f, Ids) - Over; Want += V.Roster->Chance(ECrewSkill::Engineering, Now, Ids, 0.f, NAME_None, Is == 1);
				const FCrewCheck C = V.Roster->Check(ECrewSkill::Engineering, Now, Ids, 0.f, NAME_None, Is == 1); Done += C.bSuccess ? 1 : 0; Luck += C.Summary.Contains(TEXT("luck")) ? 1 : 0;
				if (Is == 0 && C.Summary.Contains(TEXT("luck"))) { AddError(TEXT("luck in what is not bold")); }
			}
			const float Of = (float)Done / Tries, Off = FMath::Abs(Of - (float)(Want / Tries));
			TestTrue(FString::Printf(TEXT("%.0f over, %s: said %.1f%%, was %.1f%%"), Over, Is ? TEXT("bold") : TEXT("plain"), Said * 100.f, Of * 100.f), Off < 0.03f);
			if (Is) { TestTrue(TEXT("and luck had its part in it"), Luck > 60 && FMath::IsNearlyEqual(Said, Plain * (1.f - UCrewRosterSubsystem::IllLuck(By)), 0.001f)); }
		}
	}
	TestTrue(TEXT("one in four to one in ten"), FMath::IsNearlyEqual(UCrewRosterSubsystem::IllLuck(0.f), 0.25f) && FMath::IsNearlyEqual(UCrewRosterSubsystem::IllLuck(99.f), 0.10f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkEverydayPayTest, "Slonk.Missions.EverydayPay", SLONK_TEST_FLAGS)
bool FSlonkEverydayPayTest::RunTest(const FString& Parameters)
{
	using namespace SlonkEverydayTest; using namespace SlonkCampaign;
	// Each way out of each, done well and done badly: Starfleet's regard moves by what the board said that it would; the people it is about think
	// the better or the worse of us as it says; to let it go is not to have done it; and what comes of it is heard, once, when its days are out.
	int32 Gone = 0, Later = 0, Nothing = 0, Held = 0; FPowers P;
	FVoyage V(9); V.Missions->DevQuiet(); V.Tick();
	for (TActorIterator<APlanetBody> It(V.World); It; ++It) { It->Style.bClouds = true; It->Style.AtmosphereHeightKm = 100.f; }
	struct FDue { int32 Id; double Hours; int32 Regard; bool bHeard; FString Text; int32 Had; }; TArray<FDue> Due;
	for (const K Kind : Kinds)
	{
		for (int32 n = 0; n < SlonkEveryday::Tellings(Kind); ++n)
		{
			V.Missions->DevTell(n); const int32 First = V.Missions->DevSpawn(Kind, IsMet(Kind) ? EMissionSource::Event : EMissionSource::Starfleet); if (!TestTrue(Name(Kind, n) + TEXT(": spawned"), First >= 0)) { continue; }
			const FMission As = V.The(First); TestEqual(Name(Kind, n) + TEXT(": told as it was asked for"), As.Telling, n); { FString Said; const_cast<FMission&>(V.The(First)).State = EMissionState::Expired; }
			// (Each way of the first of it, well and badly, and where there is more to come each way of that, well and badly.)
			const int32 More = As.Stages.Num() > 1 ? As.Stages[1].Options.Num() * 2 : 1;
			for (int32 i = 0; i < As.Stages[0].Options.Num() * 2; ++i) { for (int32 k = 0; k < More; ++k)
			{
				if (k > 0 && (i % 2 == 0 ? As.Stages[0].Options[i / 2].NextOnSuccess : As.Stages[0].Options[i / 2].NextOnFail) < 0) { break; }
				const int32 Id = V.Missions->DevSpawn(Kind, IsMet(Kind) ? EMissionSource::Event : EMissionSource::Starfleet); FMission& M = const_cast<FMission&>(V.The(Id)); M.State = EMissionState::Active;
				const int32 Done = V.Missions->GetCompleted(), Failed = V.Missions->GetFailed(); int32 Option = i / 2; bool bWell = i % 2 == 0; float Worth = 1.f;
				for (int32 Step = 0; Step < 4 && V.The(Id).IsOpen(); ++Step)
				{
					FMission& Now = const_cast<FMission&>(V.The(Id)); FMissionStage& St = Now.Stages[Now.Stage]; St.bAtTarget = false; FMissionOption& O = St.Options[Option]; O.Risk = 0.f; O.bNeedsSurvey = false; const FMissionOption Read = O;
					if (!O.bSure) { O.bSure = bWell; O.bWrong = !bWell; } const bool bGood = O.bSure;
					const FString Is = Name(Kind, n) + TEXT(", ") + O.Text + (bGood ? TEXT(" (well)") : TEXT(" (badly)")); const FMissionOption Way = O;
					const int32 Was = V.Missions->GetStanding(), Said = UMissionSubsystem::Comes(Now, O, bGood); const FString Board = UMissionPanel::TakesText(Now, Read); const int32 Written = FMath::Abs(Said); const FName Group = Now.Group; const float Theirs = P.St->With(Group);
					FMissionOutcome Out; FString Reply; if (!TestTrue(Is + TEXT(": done: ") + Reply, V.Missions->Act(Id, Option, Out, Reply))) { break; }
					const float By = bGood ? Way.Theirs : Way.TheirsIfNot; const float Moved = P.St->With(Group) - Theirs;
					TestTrue(FString::Printf(TEXT("%s: what they think of it (%+.3f for %+.3f)"), *Is, Moved, By), FMath::IsNearlyEqual(Moved, FMath::Clamp(Theirs + By, -1.f, 1.f) - Theirs, 0.02f));
					Worth *= SlonkEveryday::Share(Way, bGood);
					if (V.The(Id).IsOpen()) { TestEqual(Is + TEXT(": nothing till it is over"), V.Missions->GetStanding(), Was); TestTrue(Is + TEXT(": and it is worth what is left of it"), FMath::IsNearlyEqual(V.The(Id).Worth, Worth, 0.001f)); Option = k / 2; bWell = k % 2 == 0; continue; }
					// (And that is what stood on the board, of those that are to be made sure of by somebody.)
					TestTrue(Is + TEXT(": it was to be read there: ") + Board, Said == 0 ? Board.Contains(TEXT("no more and no less")) || Board.Contains(TEXT("nothing if it goes badly")) : Board.Contains(FString::Printf(TEXT("*%+d*"), Said)) || Board.Contains(FString::Printf(TEXT("*%d*"), Written)));
					++Gone; TestEqual(Is + TEXT(": what the board said"), V.Missions->GetStanding() - Was, Said); Nothing += Said == 0 ? 1 : 0; Held += Said < 0 ? 1 : 0;
					const FMission& Over = V.The(Id); const bool bLost = !bGood && Way.bFailEndsMission;
					TestTrue(Is + TEXT(": over as what it was"), Over.State == (bLost ? EMissionState::Failed : Way.bLetGo ? EMissionState::Abandoned : EMissionState::Completed) && V.Missions->GetCompleted() - Done == (bLost || Way.bLetGo ? 0 : 1) && V.Missions->GetFailed() - Failed == (bLost ? 1 : 0));
					TestTrue(Is + TEXT(": and it is on its record"), Over.Regard == Said || (Said == 0 && Over.Regard == FMission::NoRegard));
					if (const SlonkEveryday::FLater* L = bLost ? nullptr : SlonkEveryday::Later(Over)) { ++Later; Due.Add({ Id, V.Roster->GetExactHours() + Over.HoursLeft, L->Regard, false, SlonkEveryday::Named(L->Text, Over), Over.Regard == FMission::NoRegard ? 0 : Over.Regard }); TestTrue(Is + TEXT(": in its days"), FMath::Abs(Over.HoursLeft / 24.0 - L->Days) <= L->Days * 0.151); }
					else { TestEqual(Is + TEXT(": nothing more of it"), Over.FollowAtHours, 0.0); }
				}
				TestFalse(Name(Kind, n) + TEXT(": over"), V.The(Id).IsOpen());
			} }
		}
	}
	AddInfo(FString::Printf(TEXT("%d ways gone: %d come to nothing, %d are held against her, %d are heard of again"), Gone, Nothing, Held, Later));
	TestTrue(TEXT("to do nothing is worth nothing, and some things are held against her"), Nothing > 8 && Held > 1 && Later > 30);
	// The days go by, and word comes.
	V.Missions->DevTell(-1); const int32 Mail = V.Missions->GetInbox().Num(); const double Began = V.Roster->GetExactHours();   // (and what was done took its hours: some of it is due)
	for (int32 h = 0; h < 24 * 13; ++h)
	{
		V.Pass(1);
		for (FDue& D : Due)
		{
			const bool bHeard = V.The(D.Id).FollowAtHours == 0.0; if (bHeard == D.bHeard) { continue; } D.bHeard = true;
			const double Off = V.Roster->GetExactHours() - FMath::Max(D.Hours, Began); if (Off < -1.0 || Off > 2.0) { AddError(FString::Printf(TEXT("%s: heard of %+.0f hours off its time"), *V.The(D.Id).Title, Off)); }
			TestTrue(V.The(D.Id).Title + TEXT(": in the log, and in the inbox"), V.The(D.Id).Log.ContainsByPredicate([&D](const FString& L) { return L.Contains(D.Text); }) && V.Missions->GetInbox().ContainsByPredicate([&D](const FStarfleetMessage& Msg) { return Msg.MissionId == D.Id && Msg.Text.Contains(D.Text); }));
		}
	}
	int32 Unheard = 0; for (const FDue& D : Due) { Unheard += D.bHeard ? 0 : 1; } TestEqual(TEXT("all of it heard of"), Unheard, 0);
	int32 Words = 0; for (int32 i = Mail; i < V.Missions->GetInbox().Num(); ++i) { Words += Due.ContainsByPredicate([&](const FDue& D) { return D.Id == V.Missions->GetInbox()[i].MissionId; }) ? 1 : 0; } TestEqual(TEXT("once each"), Words, Due.Num());
	for (const FDue& D : Due) { const int32 Has = V.The(D.Id).Regard; TestEqual(V.The(D.Id).Title + TEXT(": and Starfleet thinks what was said"), (Has == FMission::NoRegard ? 0 : Has) - D.Had, D.Regard); }
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkEverydayLeftTest, "Slonk.Missions.EverydayLeft", SLONK_TEST_FLAGS)
bool FSlonkEverydayLeftTest::RunTest(const FString& Parameters)
{
	using namespace SlonkEverydayTest; using namespace SlonkCampaign;
	// To drop a thing that was met with comes to what it comes to to let it go by order. To let its day go by costs what a call for help costs, or
	// nothing; but what came of it is heard all the same, and the same people think the same of it.
	int32 Asked = 0, Heard = 0; FPowers P;
	for (const K Kind : Kinds)
	{
		for (int32 n = 0; IsMet(Kind) && n < SlonkEveryday::Tellings(Kind); ++n)
		{
			int32 By[3] = {}; double Word[3] = {}; float Theirs[3] = {}; bool bOrder = false;
			for (int32 How = 0; How < 3; ++How)   // by order, dropped, and its day gone by
			{
				FVoyage V(21 + How); V.Missions->DevQuiet(); V.Tick(); V.Missions->DevTell(n); const int32 Id = V.Missions->DevSpawn(Kind, EMissionSource::Event); if (!TestTrue(Name(Kind, n) + TEXT(": spawned"), Id >= 0)) { return false; }
				FMission& M = const_cast<FMission&>(V.The(Id)); const FMissionOption* O = UMissionSubsystem::LettingGo(M); const int32 Price = UMissionSubsystem::LeftToIt(M, How != 2); bOrder = O != nullptr; const FName Group = M.Group; const float Were = P.St->With(Group); const int32 Was = V.Missions->GetStanding(); FString Said;
				if (How == 0) { if (!O) { continue; } M.Stages[0].bAtTarget = false; FMissionOutcome Out; TestTrue(Name(Kind, n) + TEXT(": by order"), V.Missions->Act(Id, (int32)(O - M.Stages[0].Options.GetData()), Out, Said)); }
				else if (How == 1) { const FString Text = V.Missions->DropText(M); TestEqual(Name(Kind, n) + TEXT(": the price is said before: ") + Text, Text.Contains(FString::Printf(TEXT("*%d*"), Price)), Price > 0); TestTrue(Name(Kind, n) + TEXT(": dropped"), V.Missions->Abandon(Id, Said)); }
				else { V.Roster->LiveHours(FMath::CeilToInt((M.DeadlineStardate - V.Missions->Stardate()) * 24.0) + 1); V.Missions->AdvanceSeconds(1.f, V.Ship); }
				const FMission& Over = V.The(Id); TestTrue(Name(Kind, n) + TEXT(": over, and not failed"), Over.State == (How == 2 ? EMissionState::Expired : EMissionState::Abandoned) && V.Missions->GetFailed() == 0);
				By[How] = V.Missions->GetStanding() - Was; Word[How] = Over.FollowAtHours; Theirs[How] = P.St->With(Group) - Were; if (How > 0) { TestEqual(Name(Kind, n) + TEXT(": at the price that was said"), By[How], -Price); }
			}
			TestTrue(Name(Kind, n) + TEXT(": no dearer to have given no order"), By[2] >= By[1] && By[2] == (Kind == K::Rescue ? By[1] : 0)); TestEqual(Name(Kind, n) + TEXT(": heard of either way"), Word[1] > 0.0, Word[2] > 0.0);
			if (!bOrder) { continue; } ++Asked; Heard += Word[0] > 0.0 ? 1 : 0;
			TestTrue(FString::Printf(TEXT("%s: no better than by order (%d, %d)"), *Name(Kind, n), By[0], By[1]), By[1] == FMath::Min(By[0], 0)); TestEqual(Name(Kind, n) + TEXT(": and heard of as by order"), Word[1] > 0.0, Word[0] > 0.0);
			TestTrue(FString::Printf(TEXT("%s: and they think the same of it (%.3f, %.3f, %.3f)"), *Name(Kind, n), Theirs[0], Theirs[1], Theirs[2]), FMath::Sign(Theirs[0]) == FMath::Sign(Theirs[1]) && FMath::Sign(Theirs[0]) == FMath::Sign(Theirs[2]));
		}
	}
	TestTrue(FString::Printf(TEXT("%d can be let go by order, %d of them are heard of"), Asked, Heard), Asked >= 6 && Heard >= 4);
	// A call that was answered, and left when they are aboard, is no call left alone.
	{
		FVoyage V(5); V.Missions->DevQuiet(); V.Tick(); V.Missions->DevTell(0); const int32 Id = V.Missions->DevSpawn(K::Rescue, EMissionSource::Event); FMission& M = const_cast<FMission&>(V.The(Id)); TestTrue(TEXT("it costs to leave them"), UMissionSubsystem::LeftToIt(M) > 0);
		// (And what was begun in time may be seen through, though the first of it took all the time that there was.)
		M.Stages[0].bAtTarget = false; M.Stages[0].Options[0].bSure = true; M.Stages[0].Options[0].Hours = 5.f; M.DeadlineStardate = V.Missions->Stardate() + 3.0 / 24.0; FMissionOutcome Out; FString Said; V.Missions->Act(Id, 0, Out, Said); V.Missions->AdvanceSeconds(1.f, V.Ship);
		TestTrue(TEXT("they are aboard, and there is time to see to them"), V.The(Id).IsOpen() && V.The(Id).Stage == 1); TestEqual(TEXT("and nobody is left to anything"), UMissionSubsystem::LeftToIt(V.The(Id)), 0);
		const int32 Was = V.Missions->GetStanding(); V.Missions->Abandon(Id, Said); TestEqual(TEXT("dropped there, nothing is held against us"), V.Missions->GetStanding(), Was);
	}
	// Two hundred people with nine hours of air have nine hours, and what takes eight of them cannot wait.
	{
		FVoyage V(5); V.Missions->DevQuiet(); V.Tick(); V.Missions->DevTell(1); const int32 Id = V.Missions->DevSpawn(K::Rescue, EMissionSource::Event); FMission& M = const_cast<FMission&>(V.The(Id)); M.Stages[0].bAtTarget = false; const FMissionOption& Eight = M.Stages[0].Options[0]; if (!TestTrue(TEXT("eight hours' work"), Eight.Hours == 8.f)) { return false; }
		TestTrue(TEXT("nine hours"), FMath::IsNearlyEqual((M.DeadlineStardate - V.Missions->Stardate()) * 24.0, 9.0, 0.1)); TestTrue(TEXT("time enough"), V.Missions->HasHoursFor(M, Eight)); V.Roster->LiveHours(3); TestFalse(TEXT("and then not"), V.Missions->HasHoursFor(M, Eight));
		FMissionOutcome Out; FString Said; TestFalse(TEXT("it is refused"), V.Missions->Act(Id, 0, Out, Said)); TestTrue(Said, Said.Contains(TEXT("not the time"))); TestTrue(TEXT("but there is time to take them aboard"), V.Missions->HasHoursFor(M, M.Stages[0].Options[1]));
	}
	// Orders that were given where she lay are not lost by her being taken up again at a dock a long way off: and after that the days are the days.
	for (int32 First = 0; First < 3; ++First)   // (in the middle of a voyage; and taken up again, with little time and with some)
	{
		FVoyage V(12); V.Missions->DevQuiet(); if (First == 0) { V.Tick(); } const int32 Id = V.Missions->DevSpawn(K::Survey, EMissionSource::Starfleet); if (!TestTrue(TEXT("orders"), Id >= 0)) { return false; } FMission& M = const_cast<FMission&>(V.The(Id));
		const double Way = V.Missions->TravelDays(M); if (!TestTrue(FString::Printf(TEXT("for a place that is some way off (%.1f days)"), Way), Way > 0.2)) { return false; } M.DeadlineStardate = V.Missions->Stardate() + Way * (First == 2 ? 0.7 : 0.4); const int32 Was = V.Missions->GetStanding();
		V.Missions->AdvanceSeconds(2.f, V.Ship); TestEqual(First ? TEXT("just taken up again she has the days for it") : TEXT("in the middle of a voyage it goes to another ship"), V.The(Id).State == EMissionState::Offered, First > 0); TestEqual(TEXT("at the price of orders unanswered, or none"), V.Missions->GetStanding() - Was, First ? 0 : -UMissionSubsystem::Unanswered);
		if (First) { TestTrue(TEXT("enough of them"), V.The(Id).DeadlineStardate - V.Missions->Stardate() > Way); }
	}
	// And so many as she has been put back, where that is known: none for one who lay at the dock all the time, however often she is taken up again.
	for (int32 Back = 0; Back < 2; ++Back)
	{
		FVoyage V(12); V.Missions->DevQuiet(); const int32 Id = V.Missions->DevSpawn(K::Survey, EMissionSource::Starfleet); FMission& M = const_cast<FMission&>(V.The(Id)); M.State = EMissionState::Active; const double Way = V.Missions->WayOf(M).Here + V.Missions->WayOf(M).On;
		M.WayHours = Back ? Way - 30.0 : Way; M.DeadlineStardate = V.Missions->Stardate() + 20.0 / 24.0; const double Due = M.DeadlineStardate; V.Missions->AdvanceSeconds(2.f, V.Ship);
		TestTrue(FString::Printf(TEXT("%.1f hours more"), (V.The(Id).DeadlineStardate - Due) * 24.0), FMath::IsNearlyEqual((V.The(Id).DeadlineStardate - Due) * 24.0, Back ? 30.0 : 0.0, 0.05)); TestTrue(TEXT("and it is known how far it is"), FMath::IsNearlyEqual(V.The(Id).WayHours, Way, 1.0));
		const double Then = V.The(Id).DeadlineStardate; for (int32 i = 0; i < 5; ++i) { V.Missions->AdvanceSeconds(2.f, V.Ship); } TestEqual(TEXT("once"), V.The(Id).DeadlineStardate, Then);
	}
	// Between the stars nothing falls into one. (The sensors call that deep space.)
	{
		FVoyage V(3); V.Missions->DevQuiet(); V.Ship.SystemName = TEXT("Deep space"); V.Tick();
		for (int32 i = 0; i < 12; ++i) { const int32 Id = V.Missions->DevSpawn(K::Rescue, EMissionSource::Event); if (Id < 0) { continue; } TestTrue(V.The(Id).Title, V.The(Id).Telling != 2); const_cast<FMission&>(V.The(Id)).State = EMissionState::Completed; }
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkEverydayPaceTest, "Slonk.Missions.EverydayPace", SLONK_TEST_FLAGS)
bool FSlonkEverydayPaceTest::RunTest(const FString& Parameters)
{
	using namespace SlonkEverydayTest; using namespace SlonkCampaign;
	// How often something comes to a ship that sees to each thing as it comes, and to one that lets them all go by: no kind again within two
	// days, and nobody's regard lost by what nobody had ordered, but for the calls for help.
	for (int32 Seen = 0; Seen < 2; ++Seen)
	{
		TArray<double> Gaps; TMap<FString, int32> Of; int32 Events = 0, Calls = 0; const int32 Ships = 8, Days = 30; double Regard = 0.0;
		for (int32 Seed = 1; Seed <= Ships; ++Seed)
		{
			FVoyage V(Seed * 17); V.Ship.bDeepSpace = false; V.Ship.Nearby.Reset(); V.Ship.SystemName = TEXT("Vega"); double Last = -1.0; TMap<EMissionKind, double> When; int32 Known = 0, Lost = 0; TSet<FString> Briefs;
			for (int32 h = 0; h < Days * 24; ++h)
			{
				V.Pass(1); const TArray<FMission>& All = V.Missions->GetMissions();
				for (; Known < All.Num(); ++Known)
				{
					const FMission& M = All[Known]; if (M.Source != EMissionSource::Event) { continue; } ++Events; ++Of.FindOrAdd(UMissionSubsystem::KindName(M.Kind)); const double Now = V.Roster->GetExactHours();
					if (Last >= 0.0) { Gaps.Add(Now - Last); } Last = Now;
					if (M.Telling >= 0) { const double* Before = When.Find(M.Kind); if (Before && Now - *Before < 47.0) { AddError(FString::Printf(TEXT("%s again after %.0f hours"), *UMissionSubsystem::KindName(M.Kind), Now - *Before)); } When.Add(M.Kind, Now); Calls += M.Kind == K::Rescue ? 1 : 0; Lost += M.Kind == K::Rescue ? UMissionSubsystem::LeftToIt(M) : 0; }
					// (What is not one of these wants a ship about, to come to an end.)
					if (Seen || M.Telling < 0) { FMission& Mine = const_cast<FMission&>(M); Mine.State = EMissionState::Completed; Mine.ClosedStardate = V.Missions->Stardate(); }
				}
				for (const FMission& M : All) { if (M.Source == EMissionSource::Starfleet && M.IsOpen()) { const_cast<FMission&>(M).State = EMissionState::Completed; } }   // (the orders are another matter)
			}
			if (!Seen) { int32 Events_ = 0; for (const FMission& M : V.Missions->GetMissions()) { if (M.Telling >= 0 && M.Source == EMissionSource::Event && !M.IsOpen()) { TestTrue(M.Title + TEXT(": left, and no more than that"), M.State == EMissionState::Expired); const SlonkEveryday::FLater* L = SlonkEveryday::Later(M); TestEqual(M.Title + TEXT(": at the price that it had, and what came of it"), M.Regard == FMission::NoRegard ? 0 : M.Regard, -UMissionSubsystem::LeftToIt(M, false) + (L && M.FollowAtHours == 0.0 ? L->Regard : 0)); ++Events_; } } TestTrue(TEXT("some"), Events_ > 5); }
			Regard += (double)V.Missions->GetStanding() / Ships;
		}
		Gaps.Sort(); double Mean = 0.0; for (const double G : Gaps) { Mean += G / Gaps.Num(); }
		FString Each; for (const auto& E : Of) { Each += FString::Printf(TEXT(" %s %.1f"), *E.Key, (double)E.Value / Ships); }
		AddInfo(FString::Printf(TEXT("%s: %.1f events a day; %.1f hours from one to the next (a tenth under %.1f, half under %.1f, a tenth over %.1f); regard %+.0f after %d days; to a ship:%s"), Seen ? TEXT("seen to at once") : TEXT("all let go by"), (double)Events / (Ships * Days), Mean, Gaps[Gaps.Num() / 10], Gaps[Gaps.Num() / 2], Gaps[Gaps.Num() * 9 / 10], Regard, Days, *Each));
		if (!Seen) { TestTrue(FString::Printf(TEXT("to let it all go by is not liked, and is not the end of her (%.0f)"), Regard), Regard < -10.0 && Regard > -60.0); }
		if (Seen) { TestTrue(TEXT("never on top of each other, and not a day apart either"), Gaps[0] >= 3.9 && Mean >= 5.0 && Mean <= 12.0); }
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkEverydayTrustTest, "Slonk.Missions.EverydayTrust", SLONK_TEST_FLAGS)
bool FSlonkEverydayTrustTest::RunTest(const FString& Parameters)
{
	using namespace SlonkEverydayTest; using namespace SlonkCampaign; using M_ = UMissionSubsystem;
	// What Starfleet sends her goes by what it thinks of her, and is not the same twice running; and she is told when that changes, and not
	// over and over.
	TestTrue(TEXT("five steps of it"), M_::TrustAt(60) == 4 && M_::TrustAt(59) == 3 && M_::TrustAt(20) == 3 && M_::TrustAt(0) == 2 && M_::TrustAt(-10) == 2 && M_::TrustAt(-11) == 1 && M_::TrustAt(-40) == 1 && M_::TrustAt(-41) == 0);
	for (const int32 Regard : { -60, -20, 0, 40, 90 })
	{
		TSet<K> Sent; int32 Orders = 0, Twice = 0; K Before = K::Count; const int32 Trust = M_::TrustAt(Regard);
		for (int32 Seed = 1; Seed <= 3; ++Seed)
		{
			FVoyage V(Seed * 5 + Trust); V.Missions->AddStanding(Regard, TEXT("")); int32 Known = 0; Before = K::Count;
			for (int32 h = 0; h < 24 * 40; ++h)
			{
				V.Pass(1); const TArray<FMission>& All = V.Missions->GetMissions();
				for (; Known < All.Num(); ++Known)
				{
					FMission& M = const_cast<FMission&>(All[Known]); if (M.Source != EMissionSource::Starfleet) { M.State = EMissionState::Completed; M.ClosedStardate = V.Missions->Stardate(); continue; } ++Orders; Sent.Add(M.Kind); Twice += M.Kind == Before ? 1 : 0; Before = M.Kind;
					if (!M_::IsAskedAt(M.Kind, Trust)) { AddError(FString::Printf(TEXT("%s asked of a ship at %d"), *M_::KindName(M.Kind), Regard)); } M.State = EMissionState::Completed; M.ClosedStardate = V.Missions->Stardate();
				}
			}
		}
		FString Is; for (const K Kind : Sent) { Is += TEXT(" ") + M_::KindName(Kind); } AddInfo(FString::Printf(TEXT("at %+d: %d orders, of %d kinds:%s"), Regard, Orders, Sent.Num(), *Is));
		TestTrue(TEXT("enough of them, and of as many kinds as she is trusted with"), Orders > 30 && Sent.Num() >= (Trust == 0 ? 2 : Trust + 2)); TestTrue(FString::Printf(TEXT("not the same twice running (%d)"), Twice), Twice == 0);
	}
	{
		FVoyage V(3); V.Pass(2); const auto Letters = [&V]() { int32 N = 0; for (const FStarfleetMessage& Msg : V.Missions->GetInbox()) { N += Msg.Subject == TEXT("What we shall ask of you") ? 1 : 0; } return N; };
		TestEqual(TEXT("nothing said at first"), Letters(), 0); V.Missions->AddStanding(25, TEXT("")); V.Pass(1); TestEqual(TEXT("told when it is more"), Letters(), 1);
		V.Missions->AddStanding(-10, TEXT("")); V.Pass(3); TestEqual(TEXT("not again in the hour"), Letters(), 1); V.Missions->AddStanding(10, TEXT("")); V.Pass(30); TestEqual(TEXT("nor when it is what it was"), Letters(), 1);
		V.Missions->AddStanding(-60, TEXT("")); V.Pass(2); TestEqual(TEXT("and when it is less"), Letters(), 2); TestTrue(TEXT("by what it is"), V.Missions->GetInbox().Last().Text.Contains(TEXT("patrols")));
	}
	// A starbase's board has three sorts of thing on it.
	for (int32 Seed = 1; Seed <= 5; ++Seed)
	{
		FVoyage V(Seed); V.Missions->DevQuiet(); V.Ship.bAlongside = true; V.Ship.StationName = TEXT("Starbase 11"); V.Ship.Nearby = { TEXT("Starbase 11") }; V.Pass(2);
		TSet<K> On; int32 N = 0; for (const FMission& M : V.Missions->GetMissions()) { if (M.Source == EMissionSource::Starbase) { ++N; On.Add(M.Kind); } } TestTrue(FString::Printf(TEXT("%d on the board, of %d sorts"), N, On.Num()), N == 3 && On.Num() == 3);
	}
	// What an older game held against her is given back: what nobody had ordered, and all but what a call for help costs now.
	{
		TArray<FMission> Of; const auto Add = [&Of](K Kind, EMissionSource Source, int32 Worth, const TCHAR* Why) { FMission& M = Of.AddDefaulted_GetRef(); M.Id = Of.Num(); M.Kind = Kind; M.Source = Source; M.Standing = Worth; M.State = EMissionState::Failed; M.Regard = -(Worth / 2); M.Log = { FString(TEXT("8000.1  Closed: ")) + Why }; };
		Add(K::Anomaly, EMissionSource::Event, 8, TEXT("the deadline passed")); Add(K::Rescue, EMissionSource::Event, 15, TEXT("the deadline passed")); Add(K::Derelict, EMissionSource::Event, 10, TEXT("the deadline passed"));
		Add(K::Survey, EMissionSource::Starfleet, 10, TEXT("the deadline passed")); Add(K::Smuggler, EMissionSource::Event, 8, TEXT("she is gone"));
		Add(K::Diplomacy, EMissionSource::Starfleet, 20, TEXT("unanswered")); Of.Last().State = EMissionState::Expired; Of.Last().Regard = -5; Add(K::Patrol, EMissionSource::Starfleet, 10, TEXT("unanswered")); Of.Last().State = EMissionState::Expired; Of.Last().Regard = -M_::Unanswered;
		int32 N = 0; const int32 Back = M_::GiveBack(Of, N); TestEqual(TEXT("four entries"), N, 4); TestEqual(TEXT("and what they cost"), Back, 4 + (7 - 5) + 5 + (5 - M_::Unanswered));
		TestTrue(TEXT("orders, and what was done, stay"), Of[3].State == EMissionState::Failed && Of[4].State == EMissionState::Failed && Of[0].State == EMissionState::Expired && Of[1].Regard == -5 && Of[2].Regard == 0);
		TestEqual(TEXT("once"), M_::GiveBack(Of, N), 0); TestEqual(TEXT("and no more entries"), N, 0);
	}
	// A people met for the first time has it in its own ships' heads how that went.
	{
		FPowers P; FVoyage V(6); V.Missions->DevQuiet(); V.Tick();
		for (int32 How = 0; How < 2; ++How)
		{
			const int32 Id = V.Missions->DevSpawn(K::FirstContact, EMissionSource::Event); if (!TestTrue(TEXT("a first contact"), Id >= 0)) { return false; }
			const FName Group = V.The(Id).Group; const FName Key = SlonkPowers::KeyOfPeople(SlonkCulture::ContactKey(Group, V.Chart->SpacefarersHere(Group.ToString()))); const float Was = P.St->With(Key);
			for (int32 Step = 0; Step < 6 && V.The(Id).IsOpen(); ++Step)
			{
				FMission& M = const_cast<FMission&>(V.The(Id)); FMissionStage& St = M.Stages[M.Stage]; St.bAtTarget = false; const int32 Which = How == 1 && Step == 0 ? St.Options.Num() - 1 : 0;   // (shields up, and then a hail that is not believed)
				 FMissionOption& O = St.Options[Which]; O.Risk = 0.f; O.bSure = How == 0; O.bWrong = How == 1; FMissionOutcome Out; FString Said; if (!V.Missions->Act(Id, Which, Out, Said)) { AddError(Said); break; }
			}
			const float Now = P.St->With(Key); AddInfo(FString::Printf(TEXT("a first contact gone %s: %s, %.2f to %.2f"), How ? TEXT("badly") : TEXT("well"), *Key.ToString(), Was, Now)); TestTrue(TEXT("their ships know of it"), How == 0 ? Now > Was + 0.1f : Now < Was);
		}
	}
	return true;
}

#endif
