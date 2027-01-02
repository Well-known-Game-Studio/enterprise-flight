// Slonk - whole campaigns, played by a captain who takes whatever comes at random: nothing may get stuck, close twice, or stay
// open for ever, and what comes up how often is counted; and the ways a mission used to go wrong, one by one. Headless and off
// the disk, in a small galaxy of six stars.

#include "Misc/AutomationTest.h"
#include "../CrewRoster.h"
#include "../Missions.h"
#include "../Fleet.h"
#include "../Exploration.h"
#include "../Frontier.h"
#include "../PlanetBody.h"
#include "../StarSystem.h"
#include "../SpaceTraffic.h"
#include "../SpaceVessel.h"
#include "../Inquest.h"
#include "../Impactor.h"
#include "../StarshipPawn.h"
#include "../ShipSystemsComponent.h"
#include "../WarpDriveComponent.h"
#include "Engine/DamageEvents.h"
#include "EngineUtils.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"

#if WITH_DEV_AUTOMATION_TESTS

#ifndef SLONK_TEST_FLAGS
#define SLONK_TEST_FLAGS (EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
#endif

namespace SlonkCampaign
{
	/** A game instance is told its world by the engine alone. */
	struct FWired : UGameInstance { static FWorldContext*& Of(UGameInstance& G) { return G.*(&FWired::WorldContext); } };

	/** One ship's campaign: her crew, missions, fleet, chart and settlements, and where she is. */
	struct FVoyage
	{
		UWorld* World = nullptr;
		UGameInstance* Outer = nullptr;
		UCrewRosterSubsystem* Roster = nullptr;
		UMissionSubsystem* Missions = nullptr;
		UFleetSubsystem* Fleet = nullptr;
		UExplorationSubsystem* Chart = nullptr;
		UFrontierSubsystem* Frontier = nullptr;
		FMissionShipState Ship;
		FRandomStream Rs;
		explicit FVoyage(int32 Seed) : Rs(Seed * 7919 + 1)
		{
			Outer = NewObject<UGameInstance>(GetTransientPackage()); Outer->AddToRoot();
			// Six charted stars some light-years apart with four worlds each, one of them lived on, and two starbases.
			World = UWorld::CreateWorld(EWorldType::Game, false, *FString::Printf(TEXT("SlonkCampaign%d"), Seed)); World->AddToRoot();
			FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game); Context.SetCurrentWorld(World); FWired::Of(*Outer) = &Context;
			const TCHAR* Names[] = { TEXT("Sol"), TEXT("Vega"), TEXT("Altair"), TEXT("Rigel"), TEXT("Deneb"), TEXT("Mizar") }; const TCHAR* Numbers[] = { TEXT("I"), TEXT("II"), TEXT("III"), TEXT("IV") };
			for (int32 i = 0; i < UE_ARRAY_COUNT(Names); ++i)
			{
				const FVector At = FVector(FMath::Cos(i * 1.1), FMath::Sin(i * 1.1), 0.1 * i) * (i * 2.5 * 9.4607e17);
				AStarSystem* Star = World->SpawnActor<AStarSystem>(At, FRotator::ZeroRotator); Star->SystemName = Names[i]; Star->bCharted = true;
				for (int32 k = 0; k < 4; ++k)
				{
					APlanetBody* P = World->SpawnActor<APlanetBody>(At + FVector(1.5e13 * (k + 1), 0.0, 0.0), FRotator::ZeroRotator);
					P->PlanetName = FString(Names[i]) + TEXT(" ") + Numbers[k]; P->ResolvedArchetype = EPlanetArchetype::Terrestrial; P->Style.NightLightIntensity = k == 1 ? 1.f : 0.f; Star->Planets.Add(P);
				}
				if (i == 0 || i == 3) { ASpaceStation* Base = World->SpawnActor<ASpaceStation>(At + FVector(2.0e13, 0.0, 0.0), FRotator::ZeroRotator); Base->VesselName = i == 0 ? TEXT("Starbase 11") : TEXT("Starbase 24"); }
			}
			Roster = NewObject<UCrewRosterSubsystem>(Outer); Missions = NewObject<UMissionSubsystem>(Outer); Fleet = NewObject<UFleetSubsystem>(Outer);
			Chart = NewObject<UExplorationSubsystem>(Outer); Frontier = NewObject<UFrontierSubsystem>(Outer);
			Roster->AddToRoot(); Missions->AddToRoot(); Fleet->AddToRoot(); Chart->AddToRoot(); Frontier->AddToRoot();
			Roster->InitForTest(Seed); Fleet->InitForTest(Roster, Missions, Seed * 7919 + 13); Missions->InitForTest(Roster, Fleet, Chart, Frontier, Seed);
			Chart->InitForTest(Missions, Frontier); Frontier->InitForTest(Missions, Chart);
			TArray<FString> Stars; for (const FCatalogueEntry& E : Chart->GetCatalogue()) { Stars.Add(E.Designation); }
			for (const FString& D : Stars) { Chart->SetWorldsForTest(D, { D + TEXT(" I"), D + TEXT(" II"), D + TEXT(" III") }, { D + TEXT(" II") }); }
			Ship.SystemName = TEXT("Sol");
		}
		~FVoyage() { FWired::Of(*Outer) = nullptr; GEngine->DestroyWorldContext(World); World->RemoveFromRoot(); World->DestroyWorld(false); for (UObject* O : { (UObject*)Roster, (UObject*)Missions, (UObject*)Fleet, (UObject*)Chart, (UObject*)Frontier, (UObject*)Outer }) { O->RemoveFromRoot(); } }
		void Pass(int32 Hours)
		{
			for (int32 h = 0; h < Hours; ++h) { Roster->LiveHours(1); Tick(); }
		}
		void Tick()
		{
			Missions->AdvanceSeconds(1.f, Ship); Chart->AdvanceSeconds(1.f, Ship); Frontier->AdvanceSeconds(1.f, Ship);
			TArray<FCrewReport> Said; Missions->DrainReports(Said); Reports += Said.Num(); for (const FCrewReport& R : Said) { Heard.Add(R.Text); }
		}
		/** How many of the things said so far have that in them. */
		int32 HeardOf(const TCHAR* What) const { int32 N = 0; for (const FString& H : Heard) { N += H.Contains(What) ? 1 : 0; } return N; }
		const FMission& The(int32 Id) const { return *Missions->Find(Id); }
		int32 Reports = 0; TArray<FString> Heard;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkMissionCampaignsTest, "Slonk.Missions.Campaigns", SLONK_TEST_FLAGS)
bool FSlonkMissionCampaignsTest::RunTest(const FString& Parameters)
{
	using namespace SlonkCampaign;
	struct FTally { int32 Raised = 0, Done = 0, Failed = 0, Lapsed = 0, Dropped = 0, Open = 0, Acts = 0; double Days = 0.0, Regard = 0.0; TMap<FString, int32> Briefs; };
	TMap<FString, FTally> By;
	const int32 Campaigns = 24, Days = 30;
	double Regard = 0.0, LeastRegard = 1e9, MostRegard = -1e9; int32 Stuck = 0, Reports = 0, Refusals = 0;
	TMap<FString, int32> Refused;
	const double T0 = FPlatformTime::Seconds();
	for (int32 Seed = 1; Seed <= Campaigns; ++Seed)
	{
		FVoyage V(Seed);
		const double Began = V.Roster->GetHours();
		TMap<int32, EMissionState> Was;
		while (V.Roster->GetHours() - Began < Days * 24.0)
		{
			UMissionSubsystem& M = *V.Missions;
			// What is offered is taken one time in five, while there are fewer than three in hand.
			TArray<int32> Offers; for (const FMission* O : M.Open()) { if (O->State == EMissionState::Offered) { Offers.Add(O->Id); } }
			for (const int32 Id : Offers) { FString Said; if (V.Rs.FRand() < 0.2f && M.Active().Num() < 3) { M.Accept(Id, Said); } }
			// What is nearest its end is seen to: gone to, and dealt with.
			const FMission* Next = M.Objective();
			if (!Next)
			{
				V.Ship.bAtWarp = false; V.Ship.bAlongside = V.Rs.FRand() < 0.15f; V.Ship.StationName = V.Ship.bAlongside ? TEXT("Starbase 11") : TEXT(""); V.Ship.bDeepSpace = !V.Ship.bAlongside && V.Rs.FRand() < 0.5f;
				V.Pass(V.Rs.RandRange(1, 6)); continue;
			}
			const int32 Id = Next->Id; const FString Kind = UMissionSubsystem::KindName(Next->Kind) + TEXT("/") + UMissionSubsystem::SourceName(Next->Source);
			V.Ship.bAlongside = false; V.Ship.StationName.Empty();
			if (!M.IsAtTarget(*Next))
			{
				const double D = M.TravelDays(*Next); const FString To = M.TargetNameOf(*Next); const EMissionTarget K = M.TargetKindOf(*Next);
				V.Ship.bAtWarp = true; V.Ship.Nearby.Reset(); V.Ship.SystemName.Empty(); V.Ship.bDeepSpace = false;
				V.Pass(FMath::Clamp(FMath::CeilToInt(D * 24.0), 1, 24 * 12));
				V.Ship.bAtWarp = false;
				if (K == EMissionTarget::Station) { V.Ship.bAlongside = true; V.Ship.StationName = To == TEXT("a starbase") ? TEXT("Starbase 11") : To; V.Ship.Nearby = { V.Ship.StationName }; V.Ship.SystemName = TEXT("Sol"); }
				else if (K == EMissionTarget::System) { V.Ship.SystemName = To; }
				else { V.Ship.Nearby = { To }; V.Ship.SystemName = M.StarBy(To); }
				if (FVector Where; AStarSystem::FindNamedLocation(V.World, To, Where) || AStarSystem::FindNamedLocation(V.World, V.Ship.SystemName, Where)) { V.Ship.Location = Where; }
				V.Tick();
			}
			// (A mission of several parts goes on, or waits for another time.)
			int32 Idle = 0;
			for (int32 Try = 0; Try < 60; ++Try)
			{
				const FMission* N = M.Find(Id);
				if (!N || N->State != EMissionState::Active || !M.IsAtTarget(*N) || !N->Current()) { break; }
				TArray<int32> Can; const FMissionStage* St = N->Current();
				for (int32 i = 0; i < St->Options.Num(); ++i) { if (N->Offers(St->Options[i]) && M.HasHoursFor(*N, St->Options[i])) { Can.Add(i); } }
				if (Can.Num() == 0) { ++Idle; if (Idle > 3) { break; } V.Pass(1); continue; }
				FMissionOutcome Out; FString Said; const int32 Pick = Can[V.Rs.RandRange(0, Can.Num() - 1)];
				if (M.Act(Id, Pick, Out, Said)) { ++By.FindOrAdd(Kind).Acts; } else { ++Refusals; ++Refused.FindOrAdd(Kind + TEXT(": ") + Said.Left(70)); if (++Idle > 12) { break; } V.Pass(1); }
				V.Tick();
			}
			if (const FMission* N = M.Find(Id); N && N->State == EMissionState::Active)
			{
				// It would not end: leave it, by the board or at warp.
				FString Said; const bool bDropped = V.Rs.FRand() < 0.5f && M.Abandon(Id, Said);
				if (!bDropped) { V.Ship.bAtWarp = true; V.Ship.Nearby.Reset(); V.Ship.SystemName.Empty(); V.Pass(2); V.Ship.bAtWarp = false; V.Pass(4); }
			}
			else { V.Pass(V.Rs.RandRange(1, 4)); }
		}
		const double Now = V.Roster->GetStardate();
		for (const FMission& N : V.Missions->GetMissions())
		{
			FTally& T = By.FindOrAdd(UMissionSubsystem::KindName(N.Kind) + TEXT("/") + UMissionSubsystem::SourceName(N.Source));
			++T.Raised; ++T.Briefs.FindOrAdd(N.Brief);
			(N.State == EMissionState::Completed ? T.Done : N.State == EMissionState::Failed ? T.Failed : N.State == EMissionState::Expired ? T.Lapsed : N.State == EMissionState::Abandoned ? T.Dropped : T.Open)++;
			T.Days += (N.IsOpen() ? Now : N.ClosedStardate) - N.OfferedStardate; if (N.Regard != FMission::NoRegard) { T.Regard += N.Regard; }
			if (N.IsOpen() && Now - N.OfferedStardate > 25.0) { ++Stuck; AddInfo(FString::Printf(TEXT("campaign %d: %s (%s) has been open for %.0f days"), Seed, *N.Title, *UMissionSubsystem::KindName(N.Kind), Now - N.OfferedStardate)); }
		}
		const double St = V.Missions->GetStanding(); Regard += St / Campaigns; LeastRegard = FMath::Min(LeastRegard, St); MostRegard = FMath::Max(MostRegard, St); Reports += V.Reports;
	}
	By.ValueSort([](const FTally& A, const FTally& B) { return A.Raised > B.Raised; });
	for (const TPair<FString, FTally>& P : By)
	{
		const FTally& T = P.Value; int32 Most = 0; for (const TPair<FString, int32>& B : T.Briefs) { Most = FMath::Max(Most, B.Value); }
		AddInfo(FString::Printf(TEXT("%-26s %.2f a campaign: done %d, failed %d, lapsed %d, dropped %d, open %d; %.1f acts each, %.1f days, regard %+.1f each; %d different briefs of %d, one of them %d times"), *P.Key, (double)T.Raised / Campaigns, T.Done, T.Failed, T.Lapsed, T.Dropped, T.Open, (double)T.Acts / FMath::Max(T.Raised, 1), T.Days / FMath::Max(T.Raised, 1), T.Regard / FMath::Max(T.Raised, 1), T.Briefs.Num(), T.Raised, Most));
	}
	for (const TPair<FString, int32>& P : Refused) { AddInfo(FString::Printf(TEXT("refused %d times: %s"), P.Value, *P.Key)); }
	AddInfo(FString::Printf(TEXT("all: %d of %d days; regard %.0f at the end (%.0f to %.0f); %d reports a day; %d stuck; %.1f s"), Campaigns, Days, Regard, LeastRegard, MostRegard, Reports / (Campaigns * Days), Stuck, FPlatformTime::Seconds() - T0));
	TestEqual(TEXT("nothing stays open for ever"), Stuck, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkMissionShipGoneTest, "Slonk.Missions.ShipGone", SLONK_TEST_FLAGS)
bool FSlonkMissionShipGoneTest::RunTest(const FString& Parameters)
{
	using namespace SlonkCampaign;
	const EMissionKind Kinds[] = { EMissionKind::Smuggler, EMissionKind::Derelict, EMissionKind::Rescue, EMissionKind::FirstContact };
	for (const EMissionKind Kind : Kinds)
	{
		for (int32 How = 0; How < 3; ++How)   // destroyed by somebody else, destroyed by us, and gone without a word
		{
			FVoyage V(40 + How); UMissionSubsystem::StandIn = V.Missions; V.World->SpawnActor<ASpaceTraffic>(); V.Tick();
			const int32 Id = V.Missions->RaiseEvent(Kind); if (!TestTrue(TEXT("raised"), Id >= 0)) { return false; }
			const FString What = UMissionSubsystem::KindName(Kind) + (How == 0 ? TEXT(", destroyed") : How == 1 ? TEXT(", destroyed by us") : TEXT(", gone"));
			AProceduralStarship* Her = nullptr; for (TActorIterator<AProceduralStarship> It(V.World); It; ++It) { if (It->GetDisplayName() == V.The(Id).TargetName) { Her = *It; } }
			if (!TestNotNull(*(What + TEXT(": she is there")), Her)) { return false; }
			const int32 Was = V.Missions->GetStanding(), Worth = V.The(Id).Standing;
			// (By us: struck by this ship or by something of hers, and the rest is for the ship that dies to tell.)
			const auto Struck = [&V, Her](bool bByOurTorpedo)
			{
				AStarshipPawn* Us = V.World->SpawnActor<AStarshipPawn>(FVector(0.0, 9.0e9, 0.0), FRotator::ZeroRotator); AActor* By = Us;
				if (bByOurTorpedo) { By = V.World->SpawnActor<AActor>(); By->SetOwner(Us); }
				Her->TakeDamage(0.01f, FDamageEvent(), nullptr, By); Her->FailContainment();
			};
			if (How == 0) { Her->FailContainment(); } else if (How == 1) { Struck(Kind == EMissionKind::Derelict || Kind == EMissionKind::Rescue); } else { Her->Destroy(); }
			V.Tick(); V.Missions->AdvanceSeconds(2.f, V.Ship);
			const FMission& M = V.The(Id); const int32 By = V.Missions->GetStanding() - Was;
			TestFalse(*(What + TEXT(": over at once, and nothing waits for it")), M.IsOpen() || UMissionSubsystem::IsInHand(M));
			const bool bEmpty = Kind == EMissionKind::Derelict;
			if (How == 1) { TestEqual(*(What + TEXT(": by whose hand counts")), By, bEmpty ? 0 : Kind == EMissionKind::Rescue ? -2 * Worth : -Worth); }
			else if (How == 2) { TestEqual(*(What + TEXT(": nobody is blamed for a ship that left")), By, 0); }
			else { TestTrue(*(What + TEXT(": it is not held against us as if we had done it")), By == (Kind == EMissionKind::Rescue ? -(Worth / 2) : 0)); }
			const int32 Before = V.Missions->GetStanding(); V.Missions->NoteDestroyed(*Her, true); TestEqual(*(What + TEXT(": once")), V.Missions->GetStanding(), Before);
		}
	}
	// A salvager's claim is her house's: there is another, and as long again till she comes.
	{
		FVoyage V(7); UMissionSubsystem::StandIn = V.Missions; V.World->SpawnActor<ASpaceTraffic>();
		APlanetBody* Burned = nullptr; for (TActorIterator<APlanetBody> It(V.World); It; ++It) { if (It->GetDisplayName() == TEXT("Vega III")) { Burned = *It; } }
		V.Ship.SystemName = TEXT("Vega"); V.Ship.Nearby = { TEXT("Vega III") }; V.Ship.Location = Burned->GetActorLocation() + FVector(0.0, 0.0, Burned->GetRadiusCm() * 3.0); V.Tick();
		const int32 Id = V.Missions->RaiseInquest(TEXT("Vega III")); if (!TestTrue(TEXT("an inquest"), Id >= 0)) { return false; }
		V.Tick(); V.Pass((int32)SlonkInquest::SalvagerHours + 1); V.Missions->AdvanceSeconds(2.f, V.Ship);
		const FString First = V.The(Id).Astern; TestTrue(TEXT("the salvager comes"), V.The(Id).Marks.Contains(TEXT("Here")));
		AProceduralStarship* Her = nullptr; for (TActorIterator<AProceduralStarship> It(V.World); It; ++It) { if (It->GetDisplayName().Contains(First)) { Her = *It; } }
		if (!TestNotNull(TEXT("and is there to be seen"), Her)) { return false; }
		const int32 Was = V.Missions->GetStanding(); V.Missions->NoteDestroyed(*Her, true); Her->Destroy(); V.Missions->AdvanceSeconds(2.f, V.Ship);
		TestTrue(TEXT("still ours to settle"), V.The(Id).State == EMissionState::Active && !V.The(Id).Marks.Contains(TEXT("Here")));
		TestTrue(TEXT("and somebody else is on the way"), V.The(Id).Astern != First && V.The(Id).HoursLeft > SlonkInquest::SalvagerHours - 2.0);
		TestEqual(TEXT("it is held against us"), V.Missions->GetStanding(), Was - 10);
		V.Pass((int32)SlonkInquest::SalvagerHours + 1); TestTrue(TEXT("and she comes too"), V.The(Id).Marks.Contains(TEXT("Here")));
		// And the world of it goes by another name: the ship has not gone anywhere.
		V.Missions->RenameTarget(TEXT("Vega"), TEXT("Brightwater"));
		TestEqual(TEXT("the mission follows the name"), V.The(Id).TargetName, FString(TEXT("Brightwater III")));
		TestTrue(TEXT("and she is still there"), V.Missions->IsAtTarget(V.The(Id)));
		V.Ship.SystemName = TEXT("Brightwater"); V.Ship.Nearby = { TEXT("Brightwater III") }; V.Missions->AdvanceSeconds(2.f, V.Ship); V.Missions->AdvanceSeconds(2.f, V.Ship);
		TestTrue(TEXT("and it goes on"), V.The(Id).State == EMissionState::Active && V.Missions->IsAtTarget(V.The(Id)));
	}
	UMissionSubsystem::StandIn = nullptr;
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkMissionDaysTest, "Slonk.Missions.Days", SLONK_TEST_FLAGS)
bool FSlonkMissionDaysTest::RunTest(const FString& Parameters)
{
	using namespace SlonkCampaign;
	TestEqual(TEXT("under an hour"), UMissionSubsystem::SayHours(0.4), FString(TEXT("less than an hour")));
	TestEqual(TEXT("one"), UMissionSubsystem::SayHours(1.5), FString(TEXT("one hour")));
	TestEqual(TEXT("hours"), UMissionSubsystem::SayHours(30.0), FString(TEXT("30 hours")));
	TestEqual(TEXT("days and hours"), UMissionSubsystem::SayHours(54.0), FString(TEXT("2 days 6 hours")));
	TestEqual(TEXT("days"), UMissionSubsystem::SayHours(24.0 * 9 + 5), FString(TEXT("9 days")));
	// Starfleet's orders, for a ship that is beaten: the days wait till she can go anywhere, and nothing new comes.
	{
		FVoyage V(3); V.Ship.bDeepSpace = false; int32 Id = -1;
		for (int32 h = 0; h < 200 && Id < 0; ++h) { V.Pass(1); for (const FMission* M : V.Missions->Open()) { if (M->Source == EMissionSource::Starfleet && !V.Missions->IsAtTarget(*M) && V.Missions->TargetKindOf(*M) != EMissionTarget::None) { Id = M->Id; } } }
		if (!TestTrue(TEXT("orders"), Id >= 0)) { return false; }
		FString Said; V.Missions->Accept(Id, Said);
		TestTrue(TEXT("and where they begin is where she is told to go"), Said.Contains(V.Missions->TargetNameOf(V.The(Id))));
		int32 Orders = 0; for (const FMission& M : V.Missions->GetMissions()) { Orders += M.Source == EMissionSource::Starfleet ? 1 : 0; }
		const double Left = V.Missions->HoursToDo(V.The(Id)); V.Ship.bCrippled = true; V.Pass(24 * 20);
		TestEqual(TEXT("crippled for twenty days, she has as long as she had"), V.Missions->HoursToDo(V.The(Id)), Left, 1.0);
		int32 Now = 0; for (const FMission& M : V.Missions->GetMissions()) { Now += M.Source == EMissionSource::Starfleet ? 1 : 0; }
		TestEqual(TEXT("and is sent nowhere else"), Now, Orders);
		TestTrue(TEXT("nor is anybody's call put to her that she cannot answer"), V.Missions->RaiseSentry(TEXT("Rigel III")) < 0);
		V.Ship.bCrippled = false; const int32 Warned = V.HeardOf(*V.The(Id).Title); int32 Said1 = 0; double At = -1.0;
		for (int32 h = 0; h < 24 * 30 && V.The(Id).IsOpen(); ++h) { V.Pass(1); V.Missions->AdvanceSeconds(2.f, V.Ship); V.Tick(); if (At < 0.0 && V.The(Id).Marks.Contains(TEXT("Warned"))) { At = V.Missions->HoursToDo(V.The(Id)) - V.Missions->TravelDays(V.The(Id)) * 24.0; } }
		Said1 = V.HeardOf(*V.The(Id).Title) - Warned;
		TestTrue(FString::Printf(TEXT("she is told while there is still time to go (%.1f hours to spare)"), At), At > 3.0 && At <= 6.01);
		TestTrue(TEXT("once, and then that it is too late"), V.The(Id).State == EMissionState::Failed && Said1 >= 2 && Said1 <= 3);
	}
	// The hours spent in a fold are gone, and a call she was on her way to can still be come to after it.
	{
		FVoyage V(9); V.Ship.bDeepSpace = true; V.Tick();
		const int32 Id = V.Missions->RaiseSentry(TEXT("Mizar III")); if (!TestTrue(TEXT("a call"), Id >= 0)) { return false; }
		V.Tick(); const double Left = V.Missions->HoursToDo(V.The(Id));
		const int32 Fold = V.Missions->RaiseEvent(EMissionKind::TimeLoop); if (!TestTrue(TEXT("a fold"), Fold >= 0 && V.Missions->IsHeldInTime())) { return false; }
		V.Pass(200); TestTrue(TEXT("held"), V.Missions->IsHeldInTime());
		const double Way = V.Missions->TravelDays(V.The(Id)) * 24.0, Now = V.Missions->HoursToDo(V.The(Id));
		TestTrue(FString::Printf(TEXT("still calling, and there is the time to go: %.0f hours of %.0f, and %.0f away"), Now, Left, Way), V.The(Id).State == EMissionState::Active && Now < Left - 1.0 && Now > Way + 4.0);
	}
	// A beacon keeps: other things happen in the meantime.
	{
		FVoyage V(5); V.Tick(); const int32 Id = V.Missions->RaiseEvent(EMissionKind::Beacon); if (!TestTrue(TEXT("a beacon"), Id >= 0)) { return false; }
		const int32 Was = V.Missions->GetMissions().Num(); V.Pass(24); int32 Events = 0; for (int32 i = Was; i < V.Missions->GetMissions().Num(); ++i) { Events += V.Missions->GetMissions()[i].Source == EMissionSource::Event ? 1 : 0; }
		TestTrue(TEXT("a beacon unread holds nothing else off"), Events > 0);
	}
	// In a fight, nothing comes at all.
	{
		FVoyage V(5); V.Ship.bUnderFire = true; V.Pass(48); int32 Events = 0; for (const FMission& M : V.Missions->GetMissions()) { Events += M.Source == EMissionSource::Event ? 1 : 0; }
		TestEqual(TEXT("nothing new in a fight"), Events, 0);
	}
	{
		// (Nor what a new star holds; and that is not lost by it. The second star charted brings a first contact for certain only if one was lost.)
		for (int32 Lost = 0; Lost < 2; ++Lost)
		{
			FVoyage V(8); V.Tick(); const auto Contacts = [&V]() { int32 N = 0; for (const FMission& M : V.Missions->GetMissions()) { N += M.Kind == EMissionKind::FirstContact && M.IsOpen() ? 1 : 0; } return N; };
			V.Chart->Chart(V.Chart->GetCatalogue()[0].Designation, false);
			if (Lost == 1) { V.Missions->RaiseEvent(EMissionKind::FirstContact); V.Missions->LoseContacts(); }
			const FString D = V.Chart->GetCatalogue()[2].Designation; V.Ship.SystemName = D; V.Ship.bUnderFire = true;
			for (int32 i = 0; i < 6; ++i) { V.Missions->AdvanceSeconds(1.f, V.Ship); V.Chart->AdvanceSeconds(3.f, V.Ship); }
			TestEqual(TEXT("charted under fire, with nobody coming up"), Contacts(), 0); TestFalse(TEXT("and it is not rolled yet"), V.Chart->Find(D)->bContactRolled);
			TestEqual(TEXT("who was lost is made up for at the next star"), V.Chart->Find(D)->bContactGuaranteed, Lost == 1);
			V.Ship.bUnderFire = false; for (int32 i = 0; i < 6; ++i) { V.Missions->AdvanceSeconds(1.f, V.Ship); V.Chart->AdvanceSeconds(3.f, V.Ship); }
			TestTrue(TEXT("rolled when it is over"), V.Chart->Find(D)->bContactRolled); if (Lost == 1) { TestEqual(TEXT("and there they are"), Contacts(), 1); }
		}
	}
	// One of the fleet's own calls and nobody comes: held against a ship that could have gone, and not against one that could not.
	{
		int32 Ends[2] = { 0, 0 };
		for (int32 Hurt = 0; Hurt < 2; ++Hurt)
		{
			for (int32 Seed = 1; Seed <= 24; ++Seed)
			{
				FVoyage V(Seed); V.Missions->DevQuiet(); V.Fleet->RegisterShip(TEXT("USS Hood"), TEXT("Excelsior"), TEXT("Starbase 11"), TEXT("Sol")); V.Ship.Nearby = { TEXT("USS Hood") }; V.Tick();
				FString Said; if (!TestTrue(TEXT("trouble"), V.Fleet->DevTrouble(TEXT("USS Hood"), Seed % 2 == 0 ? EFleetTrouble::Engineering : EFleetTrouble::Medical, Said))) { return false; }
				V.Tick(); int32 Id = -1; for (const FMission& M : V.Missions->GetMissions()) { if (M.Kind == EMissionKind::Support && M.IsOpen() && M.TargetName == TEXT("USS Hood")) { Id = M.Id; } }
				if (!TestTrue(TEXT("she calls"), Id >= 0)) { return false; }
				V.Ship.Nearby.Reset(); V.Ship.SystemName = TEXT("Deneb"); V.Ship.bCrippled = Hurt == 1; V.Tick();
				const int32 Was = V.Missions->GetStanding(), Failed = V.Missions->GetFailed(), Worth = V.The(Id).Standing; const float Regard = V.Fleet->Find(TEXT("USS Hood"))->Relation;
				for (int32 h = 0; h < 60 && V.The(Id).IsOpen(); ++h) { V.Pass(1); }
				const FFleetShip& Hood = *V.Fleet->Find(TEXT("USS Hood")); if (Hood.Failed == 0) { continue; }   // (she got out of it by herself)
				++Ends[Hurt]; TestFalse(TEXT("it is over"), V.The(Id).IsOpen());
				TestEqual(Hurt ? TEXT("not held against a beaten ship") : TEXT("held against a sound one"), V.Missions->GetStanding() - Was, Hurt ? 0 : -(Worth / 2));
				TestEqual(Hurt ? TEXT("nor counted") : TEXT("and counted"), V.Missions->GetFailed() - Failed, Hurt ? 0 : 1);
				TestTrue(Hurt ? TEXT("and she thinks no worse of us") : TEXT("and she remembers it"), Hurt ? Hood.Relation >= Regard - 0.01f : Hood.Relation < Regard - 0.2f);
				TestEqual(TEXT("and that is what is said"), V.HeardOf(TEXT("Nobody holds it against us")), Hurt);
			}
		}
		AddInfo(FString::Printf(TEXT("calls that nobody came to: %d by a sound ship, %d by a beaten one"), Ends[0], Ends[1]));
		TestTrue(TEXT("enough of them to tell"), Ends[0] > 0 && Ends[1] > 0);
	}
	// (Told by a beaten ship that she cannot come, the caller does not hold that against her either; and the hour that it runs out in may be the mission's own.)
	for (int32 How = 0; How < 4; ++How)   // told so; run out; mended too late, at another star; mended as late, but where she is
	{
		FVoyage V(3); V.Missions->DevQuiet(); V.Fleet->RegisterShip(TEXT("USS Hood"), TEXT("Excelsior"), TEXT("Starbase 11"), TEXT("Sol")); V.Ship.Nearby = { TEXT("USS Hood") }; V.Tick();
		FString Said; V.Fleet->DevTrouble(TEXT("USS Hood"), EFleetTrouble::Engineering, Said); V.Tick(); int32 Id = -1; for (const FMission& M : V.Missions->GetMissions()) { if (M.Kind == EMissionKind::Support && M.IsOpen()) { Id = M.Id; } }
		if (!TestTrue(TEXT("she calls"), Id >= 0)) { return false; }
		V.Ship.Nearby.Reset(); V.Ship.SystemName = TEXT("Deneb"); V.Ship.bCrippled = true; V.Tick(); const int32 Was = V.Missions->GetStanding(), Failed = V.Missions->GetFailed(); const float Regard = V.Fleet->Find(TEXT("USS Hood"))->Relation;
		if (How == 0) { TestFalse(TEXT("nothing to lose by saying so"), V.Missions->DropText(V.The(Id)).Contains(TEXT("*"))); V.Missions->Abandon(Id, Said); const_cast<FFleetShip*>(V.Fleet->Find(TEXT("USS Hood")))->Mission.TroubleHours = 23.5f; V.Pass(1); }
		else
		{
			if (How == 3) { V.Ship.SystemName = TEXT("Sol"); }
			if (How >= 2) { const_cast<FMission&>(V.The(Id)).DeadlineStardate = V.Missions->Stardate() + 5.0 / 24.0; V.Pass(1); TestTrue(TEXT("still calling"), V.The(Id).IsOpen()); V.Ship.bCrippled = false; V.Tick(); }   // (mended with hours left)
			TestEqual(TEXT("what it would cost is said"), V.Missions->DropText(V.The(Id)).Contains(TEXT("*")), How == 3);
			const_cast<FMission&>(V.The(Id)).DeadlineStardate = V.Missions->Stardate() - 0.01; V.Tick();
		}
		TestFalse(TEXT("over"), V.The(Id).IsOpen()); if (How == 3) { TestTrue(TEXT("she could have gone, and is asked why she did not"), V.Missions->GetStanding() < Was && V.Missions->GetFailed() == Failed + 1); continue; }
		TestEqual(TEXT("no regard lost"), V.Missions->GetStanding(), Was); TestEqual(TEXT("no failure"), V.Missions->GetFailed(), Failed); TestTrue(TEXT("and she thinks no worse of us"), V.Fleet->Find(TEXT("USS Hood"))->Relation >= Regard - 0.01f);
		if (How > 0) { TestEqual(TEXT("said once"), V.HeardOf(TEXT("Nobody holds it against us")), 1); TestEqual(TEXT("and her own work is over"), V.Fleet->Find(TEXT("USS Hood"))->Failed, 1); }
	}
	// Orders that begin at a starbase can be carried out from wherever the ship is when they come; and what is filed from anywhere has no way to go.
	for (const EMissionKind Kind : { EMissionKind::Outpost, EMissionKind::Colony, EMissionKind::Starbase })
	{
		FVoyage V(4); V.Missions->DevQuiet(); FVector At; AStarSystem::FindNamedLocation(V.World, TEXT("Mizar"), At); V.Ship.SystemName = TEXT("Mizar"); V.Ship.Location = At; V.Ship.Nearby = { TEXT("Mizar III") }; V.Tick();
		const int32 Id = V.Missions->DevSpawnAt(Kind, EMissionSource::Starfleet, TEXT("Deneb III"), FString()); if (!TestTrue(TEXT("an order"), Id >= 0)) { return false; }
		const double Spare = V.Missions->HoursToDo(V.The(Id)) - V.Missions->WayOf(V.The(Id)).Hours(); TestTrue(FString::Printf(TEXT("%s: two to four days to spare, and no less (%.0f hours)"), *UMissionSubsystem::KindName(Kind), Spare), Spare > 46.0 && Spare < 98.0);
		V.Tick(); TestFalse(TEXT("and nobody presses for an answer yet"), V.The(Id).Marks.Contains(TEXT("Warned")));
		for (int32 h = 0; h < 24 * 5 && !V.The(Id).Marks.Contains(TEXT("Warned")); ++h) { V.Pass(1); }
		TestTrue(*(TEXT("asked for an answer, she hears what it takes: ") + (V.Heard.Num() ? V.Heard.Last() : FString())), V.Heard.Num() > 0 && V.Heard.Last().Contains(TEXT("waiting for an answer")) && V.Heard.Last().Contains(TEXT("by way of a starbase it takes")));
	}
	{
		FVoyage V(4); V.Missions->DevQuiet(); V.Tick(); const int32 Id = V.Missions->DevSpawnAt(EMissionKind::Survey, EMissionSource::Starfleet, TEXT("Mizar III"), FString()); FString Said; V.Missions->Accept(Id, Said);
		FMission& M = const_cast<FMission&>(V.The(Id)); TestTrue(TEXT("a way to go"), V.Missions->WayOf(M).Hours() > 24.0); M.Stage = 1; TestFalse(TEXT("the report"), M.Current()->bAtTarget); TestEqual(TEXT("none to file it"), V.Missions->WayOf(M).Hours(), 0.0);
	}
	// What begins at a starbase and ends at another star is warned of in time for both, and for what has to be built.
	for (const EMissionKind Kind : { EMissionKind::Outpost, EMissionKind::Colony, EMissionKind::Starbase })
	{
		for (int32 Docked = 0; Docked < 2; ++Docked)
		{
			FVoyage V(4); V.Missions->DevQuiet(); V.Tick(); const int32 Id = V.Missions->DevSpawnAt(Kind, EMissionSource::Starfleet, TEXT("Mizar III"), FString()); if (Id < 0) { AddInfo(UMissionSubsystem::KindName(Kind) + TEXT(": none to be had here")); continue; }
			FString Said; V.Missions->Accept(Id, Said); V.Ship.Nearby.Reset(); V.Ship.bAlongside = Docked == 1; if (Docked == 1) { V.Ship.StationName = TEXT("Starbase 11"); V.Ship.Nearby = { TEXT("Starbase 11") }; }
			FVector Mizar; AStarSystem::FindNamedLocation(V.World, TEXT("Mizar III"), Mizar); const double Least = UWarpDriveComponent::HoursFor(FVector::Dist(V.Ship.Location, Mizar), 7.0) + (Kind == EMissionKind::Starbase ? UFrontierSubsystem::StarbaseWorksHours : 0.0);
			double At = -1.0; for (int32 h = 0; h < 24 * 40 && V.The(Id).IsOpen() && At < 0.0; ++h) { V.Pass(1); if (V.The(Id).Marks.Contains(TEXT("Warned"))) { At = V.Missions->HoursToDo(V.The(Id)); } }
			TestTrue(FString::Printf(TEXT("%s%s: warned with %.0f hours left, and it takes %.0f"), *UMissionSubsystem::KindName(Kind), Docked ? TEXT(", alongside") : TEXT(""), At, Least), At >= Least && At <= Least + 7.5);
			const FString Told = V.Heard.Num() ? V.Heard.Last() : FString(); AddInfo(Told);
			TestEqual(TEXT("the way is said as it is"), Told.Contains(TEXT("by way of a starbase")), Docked == 0); TestEqual(TEXT("from where she is"), Told.Contains(TEXT("from here on to ")), Docked == 1);
			TestEqual(TEXT("and the works as works"), Told.Contains(TEXT("the works there take 3 days")), Kind == EMissionKind::Starbase);
			if (Kind != EMissionKind::Starbase) { continue; }
			// With the corps aboard: the works are still to be counted on the way there, and nothing but them when she is there.
			FMission& M = const_cast<FMission&>(V.The(Id)); M.Stage = 1; M.DeadlineStardate += 20.0; V.Ship.bAlongside = false; V.Ship.StationName.Empty(); V.Ship.Nearby.Reset(); V.Tick();
			TestFalse(TEXT("more time, and it is to be said again"), M.Marks.Contains(TEXT("Warned"))); UMissionSubsystem::FWay W = V.Missions->WayOf(M);
			TestEqual(TEXT("the works"), W.Works, UFrontierSubsystem::StarbaseWorksHours); TestTrue(TEXT("and the way"), W.Here > 24.0 && W.On == 0.0 && !W.bVia);
			V.Ship.SystemName = TEXT("Mizar"); V.Ship.Location = Mizar; V.Ship.Nearby = { TEXT("Mizar III") }; V.Tick(); W = V.Missions->WayOf(M); TestTrue(TEXT("at the place"), W.Here == 0.0 && W.On == 0.0 && W.Works > 0.0);
			M.DeadlineStardate = V.Missions->Stardate() + 76.0 / 24.0; V.Tick(); M.Stage = 2; { UMissionSubsystem::FWay G; G.Here = 54.0; G.Works = 18.0; G.bBuilding = true; TestEqual(TEXT("once begun they go on while she flies"), G.Hours(), 54.0); } TestTrue(TEXT("and that is from the keel on"), V.Missions->WayOf(M).bBuilding); M.Stage = 1;
			TestTrue(*(TEXT("only the works are left: ") + V.Heard.Last()), V.Heard.Last().Contains(TEXT("left, and the works take 3 days")) && !V.Heard.Last().Contains(TEXT("from here")));
		}
	}
	// A first contact lost by nothing but the session ending is made up for, once.
	{
		FVoyage V(6); V.Tick(); const int32 Id = V.Missions->RaiseEvent(EMissionKind::FirstContact); if (!TestTrue(TEXT("a contact"), Id >= 0)) { return false; }
		V.Missions->LoseContacts(); TestFalse(TEXT("lost"), V.The(Id).IsOpen());
		TestTrue(TEXT("and made up for"), V.Missions->TakeLostContact()); TestFalse(TEXT("once"), V.Missions->TakeLostContact());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkMissionWhereTest, "Slonk.Missions.WhereAndWhatItCosts", SLONK_TEST_FLAGS)
bool FSlonkMissionWhereTest::RunTest(const FString& Parameters)
{
	using namespace SlonkCampaign;
	// Help, cargo and talks go to somebody; and what the captain is told that dropping it costs is what it costs.
	int32 Seen = 0, Dropped = 0, ToOthers = 0;
	for (int32 Seed = 1; Seed <= 6; ++Seed)
	{
		FVoyage V(Seed * 11);
		// (Of the worlds that are lived on, one is a people's who have not left it, and one a people's who have.)
		for (TActorIterator<APlanetBody> It(V.World); It; ++It) { if (It->GetDisplayName() == TEXT("Vega II")) { It->SetPeople(SlonkCivs::Make(ETechAge::Industrial, 0.f, 0.f, false)); } else if (It->GetDisplayName() == TEXT("Altair II")) { It->SetPeople(SlonkCivs::Make(ETechAge::Starfaring, 0.f, 0.f, false)); } }
		for (int32 Day = 0; Day < 60; ++Day)
		{
			V.Ship.bAlongside = Day % 2 == 0; V.Ship.StationName = V.Ship.bAlongside ? TEXT("Starbase 11") : TEXT(""); V.Pass(12);
			TArray<int32> Ids; for (const FMission* M : V.Missions->Open()) { Ids.Add(M->Id); }
			for (const int32 Id : Ids)
			{
				const FMission& M = V.The(Id);
				if (M.Kind == EMissionKind::Medical || M.Kind == EMissionKind::Delivery || M.Kind == EMissionKind::Diplomacy)
				{
					++Seen; if (M.TargetKind == EMissionTarget::World && !APlanetBody::IsNamedWorldInhabited(V.World, M.TargetName)) { AddError(FString::Printf(TEXT("%s: nobody lives on %s"), *M.Title, *M.TargetName)); }
					if (M.TargetName == TEXT("Vega II")) { AddError(M.Title + TEXT(": they do not know that there is anybody else")); } ToOthers += M.TargetName == TEXT("Altair II") ? 1 : 0;
				}
				if (M.State == EMissionState::Offered && Day % 3 == 0) { FString Said; V.Missions->Accept(Id, Said); }
				if (V.The(Id).Kind == EMissionKind::Impact) { continue; }   // (below)
				if (!V.The(Id).IsOpen() || !V.Missions->WhyNotDrop(V.The(Id)).IsEmpty() || V.Missions->IsAtTarget(V.The(Id))) { continue; }
				// (What it says, by the one number in it.)
				const FString Told = V.Missions->DropText(V.The(Id)); int32 Costs = 0; { int32 A = INDEX_NONE; if (Told.FindChar(TEXT('*'), A)) { Costs = FCString::Atoi(*Told.Mid(A + 1)); } }
				const int32 Was = V.Missions->GetStanding(); FString Said; if (V.Missions->Abandon(Id, Said)) { ++Dropped; TestEqual(*FString::Printf(TEXT("%s: dropping it costs what was said"), *V.The(Id).Title), Was - V.Missions->GetStanding(), Costs); }
			}
		}
	}
	AddInfo(FString::Printf(TEXT("%d calls for help, cargoes and talks; %d dropped"), Seen, Dropped));
	TestTrue(TEXT("enough of them to tell"), Seen > 20 && Dropped > 40); TestTrue(TEXT("and some to a people who have left their world"), ToOthers > 0);
	// Where nobody on any world that is known has left it, an outbreak is aboard a station, and told as one; and Earth asks a starship for neither doctors nor supplies.
	for (int32 Peopled = 0; Peopled < 2; ++Peopled)
	{
		FVoyage V(13); V.Missions->DevQuiet(); V.Ship.SystemName = TEXT("Vega"); V.Tick(); if (Peopled == 0) { for (TActorIterator<APlanetBody> It(V.World); It; ++It) { It->SetPeople(SlonkCivs::Make(ETechAge::Modern, 0.f, 0.f, false)); } }
		int32 Aboard = 0, Worlds = 0;
		for (int32 i = 0; i < 60; ++i)
		{
			const int32 Id = V.Missions->DevSpawnAt(i % 3 == 2 ? EMissionKind::Delivery : EMissionKind::Medical, EMissionSource::Starfleet, FString(), FString()); if (!TestTrue(TEXT("there is always somebody"), Id >= 0)) { return false; }
			const FMission M = V.The(Id); const bool bAboard = M.TargetKind == EMissionTarget::Station; (bAboard ? Aboard : Worlds)++; TestFalse(TEXT("not Earth's star"), M.TargetName.StartsWith(TEXT("Sol ")));
			if (M.Kind == EMissionKind::Medical) { TestEqual(TEXT("told as what it is"), M.Brief.Contains(TEXT("towns")), !bAboard); TestEqual(TEXT("and called so"), M.Title.Contains(TEXT("aboard")), bAboard); }
		}
		TestTrue(FString::Printf(TEXT("%d aboard a station, %d on a world"), Aboard, Worlds), Aboard > 5 && (Peopled == 1 ? Worlds > 5 : Worlds == 0));
	}
	// A rock that is left to itself comes all the same, and what that costs is said before.
	for (int32 Ordered = 0; Ordered < 2; ++Ordered)
	{
		FVoyage V(12); V.Missions->DevQuiet(); V.Tick(); V.Missions->AddStanding(200, TEXT("")); const int32 Id = V.Missions->DevSpawnAt(EMissionKind::Impact, Ordered ? EMissionSource::Starfleet : EMissionSource::Event, TEXT("Rigel II"), FString()); if (!TestTrue(TEXT("a rock"), Id >= 0)) { return false; }
		FString Said; if (Ordered) { V.Missions->Accept(Id, Said); } const FString Rock = V.The(Id).Site, World = V.The(Id).TargetName;
		TArray<int32> Told; { const FString T = V.Missions->DropText(V.The(Id)); TArray<FString> Bits; T.ParseIntoArray(Bits, TEXT("*")); for (const FString& B : Bits) { if (B.IsNumeric()) { Told.Add(FCString::Atoi(*B)); } } }
		if (!TestEqual(TEXT("what it says it costs"), Told.Num(), Ordered ? 2 : 1)) { return false; }
		int32 Was = V.Missions->GetStanding(); TestTrue(TEXT("dropped"), V.Missions->Abandon(Id, Said)); TestEqual(TEXT("now"), Was - V.Missions->GetStanding(), Ordered ? Told[0] : 0);
		Was = V.Missions->GetStanding(); V.Missions->ImpactOutcome(Rock, World, EImpactOutcome::Struck); TestEqual(TEXT("and when it lands"), Was - V.Missions->GetStanding(), Told.Last());
	}
	// What is new is what the board opens on.
	FVoyage V(2); V.Tick(); const int32 First = V.Missions->RaiseEvent(EMissionKind::Anomaly); TestTrue(TEXT("new"), V.Missions->Unseen() && V.Missions->Unseen()->Id == First);
	V.Missions->SeeBoard(); TestNull(TEXT("seen"), V.Missions->Unseen()); const int32 Next = V.Missions->RaiseEvent(EMissionKind::Smuggler); TestTrue(TEXT("and the next"), V.Missions->Unseen() && V.Missions->Unseen()->Id == Next);
	return true;
}

#endif
