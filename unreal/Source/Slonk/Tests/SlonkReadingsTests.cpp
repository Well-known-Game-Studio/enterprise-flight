// Slonk - tests of what is on no chart: what there is at a star, how it comes to light, and what is done about it.
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "SlonkHelmStage.h"
#include "../AlienProbe.h"
#include "../ContactWatch.h"
#include "../Orders.h"
#include "../PlanetBody.h"
#include "../Readings.h"
#include "../LcarsPanels.h"
#include "../ReadingsComponent.h"
#include "../ScienceLog.h"
#include "../ScienceScannerComponent.h"
#include "../SnareComponent.h"
#include "../ShipConduct.h"
#include "../ShuttlecraftPawn.h"
#include "../SpaceTarget.h"
#include "../StarfleetProbe.h"
#include "../StarshipWeaponsComponent.h"
#include "../WarpDriveComponent.h"
#include "Engine/GameInstance.h"

// (Inside the readings' own names: the snares have an EKind and an EEnd as well, and may be compiled in one piece with this.)
namespace SlonkReadings
{
using SlonkPowers::EPower;
static constexpr EAutomationTestFlags READINGS_TEST_FLAGS = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;

namespace SlonkReadingsTest
{
	static TArray<FWorld> Star(int32 i)
	{
		TArray<FWorld> W; FRandomStream R(i * 17 + 3); const int32 N = R.RandRange(1, 9);
		for (int32 k = 0; k < N; ++k) { FWorld& X = W.AddDefaulted_GetRef(); X.Name = FString::Printf(TEXT("World %d"), k); X.bGround = R.FRand() < 0.7f; X.bPeople = R.FRand() < 0.1f; X.bStation = R.FRand() < 0.15f; X.bLandmarks = X.bGround && R.FRand() < 0.2f; }
		return W;
	}
	static const TCHAR* Word(EKind K) { static const TCHAR* Of[] = { TEXT("lost probe"), TEXT("spy probe"), TEXT("wreck"), TEXT("rock"), TEXT("ground"), TEXT("ghost") }; return Of[(int32)K]; }
	static int32 SeedOf(EKind Kind, TFunctionRef<bool(const FThing&)> Is) { for (int32 i = 1; i < 5000; ++i) { if (Is(Make(Kind, i))) { return i; } } return 0; }

	/** The Enterprise over a world, with these things about it. */
	struct FStage : SlonkTest::FHelmStage
	{
		UStandingSubsystem* Books = nullptr; UScienceLogSubsystem* Log = nullptr; UReadingsSubsystem* Mind = nullptr; APlanetBody* By = nullptr; UReadingsComponent& Found;
		explicit FStage(const TCHAR* Name) : FHelmStage(Name, 1.f), Found(*Us->Readings)
		{
			World->bActorsInitialized = true; UGameInstance* Outer = NewObject<UGameInstance>();
			Books = NewObject<UStandingSubsystem>(Outer); Books->AddToRoot(); Books->InitForTest(8000.0); UStandingSubsystem::StandIn = Books;
			Log = NewObject<UScienceLogSubsystem>(Outer); Log->AddToRoot(); Log->InitForTest(); UScienceLogSubsystem::StandIn = Log;
			Mind = NewObject<UReadingsSubsystem>(Outer); Mind->AddToRoot(); Mind->InitForTest(8000.0); UReadingsSubsystem::StandIn = Mind;
			By = World->SpawnActor<APlanetBody>(FVector(6.0e8, 0.0, 0.0), FRotator::ZeroRotator); By->RadiusKm = 3000.f; Hud->GetNavObjects(true);
		}
		~FStage() { UStandingSubsystem::StandIn = nullptr; UScienceLogSubsystem::StandIn = nullptr; UReadingsSubsystem::StandIn = nullptr; for (UObject* O : TArray<UObject*>{ Books, Log, Mind }) { O->RemoveFromRoot(); } }
		static FThing Of(EKind Kind, int32 Seed) { FThing T = Make(Kind, Seed); T.Key = FString::Printf(TEXT("t:%d:%d"), (int32)Kind, Seed); return T; }
		/** (With bRecall as it is for whoever comes back to them.) */
		void Lay(EKind Kind, int32 Seed, bool bRecall = false) { Found.SetForTest({ Of(Kind, Seed) }, By, bRecall); Hud->GetNavObjects(true); }
		void LayAll(const TArray<TPair<EKind, int32>>& Those) { TArray<FThing> All; for (const auto& X : Those) { All.Add(Of(X.Key, X.Value)); } Found.SetForTest(All, By); }
		const UReadingsComponent::FHeld& One() const { return Found.GetAll()[0]; }
		AActor* It() const { return One().It.Get(); }
		float Go(float Most, TFunctionRef<bool()> Till = []() { return false; })
		{
			float T = 0.f; for (; T < Most && !Till(); T += 0.1f) { World->DeltaTimeSeconds = 0.1f; World->TimeSeconds += 0.1; ++GFrameCounter; Found.Run(0.1f); Us->Scanner->TickComponent(0.1f, LEVELTICK_All, nullptr); Us->Snares->Run(0.1f); } Hud->GetNavObjects(true); return T;
		}
		bool Notices() { return Go(200.f, [this]() { return One().State != EState::Unseen; }) < 199.f; }
		/** From so far off (km), with it ahead. */
		void Near(double Km) { const FVector At = It()->GetActorLocation(), Out = (At - By->GetActorLocation()).GetSafeNormal(); Us->SetActorLocationAndRotation(At + Out * Km * 1.0e5, (-Out).ToOrientationQuat()); Hud->GetNavObjects(true); }
		bool Logged(const TCHAR* Text) const { return Us->Systems->GetLog().ContainsByPredicate([&](const FBridgeLogEntry& L) { return L.Text.Contains(Text); }); }
		FString Last() const { return Us->Systems->GetLog().Num() ? Us->Systems->GetLog().Last().Text : FString(); }
		const FNavObject* Listed() const { return Hud->GetNavObjects().FindByPredicate([](const FNavObject& O) { return O.Kind == ENavObjectKind::Reading; }); }
		bool Order(const TCHAR* Id, AActor* Of = nullptr, double A = 0.0) { return SlonkOrders::Give(*Us, SlonkOrders::FOrder(Id, Of, A)); }
		FString Why(const TCHAR* Id, AActor* Of = nullptr, double A = 0.0) { return SlonkOrders::Why(*Us, SlonkOrders::FOrder(Id, Of, A)); }
		bool Can(const TCHAR* Id, AActor* Of) { return SlonkOrders::About(*Us, Of).ContainsByPredicate([Id](const SlonkOrders::FOrder& O) { return O.Is(Id); }); }
	};
}
using namespace SlonkReadingsTest;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkReadingsThere, "Slonk.Readings.There", READINGS_TEST_FLAGS)
bool FSlonkReadingsThere::RunTest(const FString&)
{
	int32 Of[(int32)EKind::Count] = {}, Worlds = 0, With = 0, Whose[(int32)EPower::Count] = {}, Same = 0, Spies = 0, Most = 0; TSet<FString> Keys;
	for (int32 i = 0; i < 400; ++i)
	{
		const TArray<FWorld> W = Star(i); const TArray<FThing> A = At(TEXT("s"), 1000 + i * 7, W, FVector::ZeroVector, 200), B = At(TEXT("s"), 1000 + i * 7, W, FVector::ZeroVector, 200), C = At(TEXT("s"), 1000 + i * 7, W, FVector::ZeroVector, 201);
		TestTrue(TEXT("There is always something that is there"), A.ContainsByPredicate([](const FThing& T) { return T.Kind != EKind::Ghost; })); TestEqual(TEXT("The same when it is asked again"), A.Num(), B.Num());
		TSet<int32> Had; Worlds += W.Num(); Most = FMath::Max(Most, A.Num());
		for (int32 k = 0; k < A.Num(); ++k)
		{
			const FThing& T = A[k]; if (k < B.Num()) { TestTrue(TEXT("down to where it is"), B[k].Key == T.Key && B[k].Name == T.Name && B[k].Dir == T.Dir && B[k].Kind == T.Kind); }
			++Of[(int32)T.Kind]; Had.Add(T.World); bool bHad = false; Keys.Add(T.Key, &bHad); TestFalse(*(TEXT("A key of its own: ") + T.Key), bHad); TestTrue(TEXT("by one of the worlds"), W.IsValidIndex(T.World)); TestTrue(TEXT("a way of length 1"), FMath::IsNearlyEqual(T.Dir.Size(), 1.0, 1e-6));
			const bool bPasses = T.Kind == EKind::SpyProbe || T.Kind == EKind::Ghost; const bool bThen = C.ContainsByPredicate([&T](const FThing& X) { return X.Key == T.Key; }); TestEqual(*FString::Printf(TEXT("What stays is there in the next season, and what goes is not (%s)"), Word(T.Kind)), bThen, !bPasses);
			if (T.Kind == EKind::SpyProbe) { ++Spies; ++Whose[(int32)T.Whose]; TestTrue(TEXT("One of its makers' designs"), T.Design >= 0 && T.Design < 12 && T.Whose == (EPower)TArray<EPower>{ EPower::Klingon, EPower::Romulan, EPower::Orion, EPower::Andorian, EPower::Vulcan, EPower::Tellarite }[T.Design / 2]); }
			if (T.Kind == EKind::Ground) { TestTrue(TEXT("On ground that has it"), W[T.World].bLandmarks); } if (T.Kind == EKind::Wreck) { TestFalse(TEXT("A ship with a name"), T.Name.IsEmpty()); }
		}
		With += Had.Num(); auto Count = [&A](TFunctionRef<bool(EKind)> Is) { int32 N = 0; for (const FThing& T : A) { N += Is(T.Kind) ? 1 : 0; } return N; };
		TestTrue(TEXT("Never a crowd of them"), Count([](EKind K) { return K == EKind::LostProbe || K == EKind::Wreck || K == EKind::Rock; }) <= MostLasting && Count([](EKind K) { return K == EKind::SpyProbe; }) <= MostSpies && Count([](EKind K) { return K == EKind::Ghost; }) <= MostGhosts);
	}
	FString S; for (int32 k = 0; k < (int32)EKind::Count; ++k) { S += FString::Printf(TEXT("%s %d, "), Word((EKind)k), Of[k]); TestTrue(*FString::Printf(TEXT("%s is among them"), Word((EKind)k)), Of[k] >= 20); }
	AddInfo(FString::Printf(TEXT("400 stars, %d worlds, %d with something, at most %d at a star: %s"), Worlds, With, Most, *S)); TestTrue(TEXT("Something by a third to a half of the worlds"), With > Worlds * 0.33 && With < Worlds * 0.6);
	int32 All = 0; for (int32 N : Of) { All += N; } TestTrue(TEXT("Nothing at all is seldom what it is"), Of[(int32)EKind::Ghost] < All * 0.2); for (int32 k = (int32)EPower::Klingon; k <= (int32)EPower::Tellarite; ++k) { TestTrue(*FString::Printf(TEXT("People %d look on"), k), Whose[k] > 0); }
	// In somebody's space it is mostly they who look.
	FVector Deep = FVector::ZeroVector; for (int32 i = 0; i < 4000 && SlonkPowers::Holder(Deep) != EPower::Klingon; ++i) { FRandomStream R(i); Deep = R.VRand() * R.FRandRange(5.f, 200.f); }
	if (TestTrue(TEXT("The Klingons have some space"), SlonkPowers::Holder(Deep) == EPower::Klingon)) { int32 Theirs = 0; for (int32 i = 0; i < 400; ++i) { Theirs += Make(EKind::SpyProbe, i, Deep).Whose == EPower::Klingon; } TestTrue(*FString::Printf(TEXT("There most are theirs (%d of 400)"), Theirs), Theirs > 220 && Theirs < 380); }
	TestEqual(TEXT("With no worlds there is nothing"), At(TEXT("s"), 5, {}, FVector::ZeroVector, 1).Num(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkReadingsWords, "Slonk.Readings.Words", READINGS_TEST_FLAGS)
bool FSlonkReadingsWords::RunTest(const FString&)
{
	auto Fit = [this](const FString& S, const TCHAR* What) { TestTrue(*FString::Printf(TEXT("%s: \"%s\""), What, *S), !S.IsEmpty() && !S.Contains(TEXT("%")) && !S.Contains(TEXT("  ")) && !(TEXT(" ") + S.ToLower()).Contains(TEXT(" the the "))); };
	TSet<FString> Told; for (int32 k = 0; k < (int32)EKind::Count; ++k) { for (int32 i = 1; i < 60; ++i)
	{
		const FThing T = Make((EKind)k, i * 131); const FString H = Hint(T), M = MadeOut(T, TEXT("Vega II")); Fit(H, TEXT("Hint")); Fit(NameOf(T), TEXT("Name")); Fit(M, TEXT("Made out")); if (!Told.Contains(M) && i < 12) { AddInfo(FString::Printf(TEXT("%s | %s | %s"), Word(T.Kind), *H, *M)); } Told.Add(M);
		TestFalse(TEXT("The first word of it does not say whose it is, or that it is a probe"), H.Contains(TEXT("probe")) || H.Contains(TEXT("wreck")) || H.Contains(TEXT("Klingon")) || H.Contains(TEXT("Romulan")));
		if (T.Kind != EKind::Ghost) { const TArray<FString> Open = Facts(T, TEXT("Vega II"), true), Quiet = Facts(T, TEXT("Vega II"), false); TestTrue(TEXT("Something to put in the log"), Open.Num() >= 2); TestTrue(TEXT("no more of it quietly"), Quiet.Num() <= Open.Num() && Quiet.Num() > 0); TestEqual(TEXT("and of a spy less"), Quiet.Num() < Open.Num(), T.Kind == EKind::SpyProbe); for (const FString& F : Open) { Fit(F, TEXT("Fact")); } TestTrue(TEXT("Worth something"), PointsFor(T.Kind) > 0); }
		if (T.Kind == EKind::SpyProbe) { Fit(Alarm(T), TEXT("Alarm")); Fit(Taken(T, TEXT("Vega II"), true).Text, TEXT("Taken")); TestTrue(TEXT("Research that says whose it is is not ours to take"), (Taken(T, TEXT("x"), false).Starfleet < 0) == (ActOf(T) == EAct::Answers)); if (ActOf(T) != EAct::Answers) { TestTrue(TEXT("They mind, if they know of it"), Taken(T, TEXT("x"), true).Owners < 0.f && Taken(T, TEXT("x"), false).Owners == 0.f); } }
		if (T.Kind == EKind::LostProbe) { Fit(Read(T, TEXT("Vega II"), TEXT("There is more.")).Text, TEXT("Read")); TestTrue(TEXT("A whole memory is worth more"), (Read(T, TEXT("x"), FString()).Points > 50) == T.bWhole); } if (T.Kind == EKind::Wreck) { Fit(SlonkReadings::Told(T, TEXT("Vega II")).Text, TEXT("Told")); }
	} }
	// Each people's do what they were made to do.
	for (const auto& X : { TPair<int32, EAct>(0, EAct::Runs), TPair<int32, EAct>(1, EAct::Blows), TPair<int32, EAct>(2, EAct::Hides), TPair<int32, EAct>(3, EAct::Hides), TPair<int32, EAct>(5, EAct::Calls), TPair<int32, EAct>(9, EAct::Answers) }) { const int32 i = SeedOf(EKind::SpyProbe, [&](const FThing& T) { return T.Design == X.Key; }); TestTrue(*FString::Printf(TEXT("Design %d"), X.Key), i > 0 && ActOf(Make(EKind::SpyProbe, i)) == X.Value); }
	// On our side of the world, and where it would be if it is there already.
	FRandomStream R(4); for (int32 i = 0; i < 500; ++i) { const FVector D = R.VRand(), F = R.VRand(), P = InSight(D, F); const double Off = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(P | F, -1.0, 1.0))), Was = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(D | F, -1.0, 1.0))); TestTrue(TEXT("To be seen"), Off < 55.01 && FMath::IsNearlyEqual(P.Size(), 1.0, 1e-6)); if (Was < 55.0) { TestTrue(TEXT("Not moved"), P.Equals(D, 1e-9)); } } TestTrue(TEXT("Right behind it"), (InSight(-FVector::UpVector, FVector::UpVector) | FVector::UpVector) > 0.5);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkReadingsFound, "Slonk.Readings.Found", READINGS_TEST_FLAGS)
bool FSlonkReadingsFound::RunTest(const FString&)
{
	// A probe of ours: noticed as we lie by the world, listed by a number, scanned from far off, read, and beamed aboard.
	{
		FStage M(TEXT("SlonkReadingsProbe")); const int32 Seed = SeedOf(EKind::LostProbe, [](const FThing& T) { return T.bWhole; }); M.Lay(EKind::LostProbe, Seed); TestNull(TEXT("On no list"), M.Listed()); TestFalse(TEXT("nor to be spoken of"), M.Found.HasAny());
		const float Took = M.Go(200.f, [&]() { return M.One().State != EState::Unseen; }); AddInfo(FString::Printf(TEXT("Noticed after %.0f s: %s"), Took, *M.Last())); TestTrue(TEXT("Noticed in a minute or so, not at once"), Took > 10.f && Took < 100.f); TestTrue(TEXT("The captain hears of it"), M.Logged(TEXT("on no chart")));
		const FNavObject* O = M.Listed(); if (!TestNotNull(TEXT("Listed"), O)) { return false; } AActor* It = M.It(); TestTrue(TEXT("by a number"), O->Label == TEXT("Reading 1") && O->Actor == It); TestTrue(TEXT("and as no ship"), !M.Hud->GetNavObjects().ContainsByPredicate([&](const FNavObject& X) { return X.Actor == It && X.Kind != ENavObjectKind::Reading; }));
		const double Off = FVector::Dist(It->GetActorLocation(), M.By->GetActorLocation()); TestTrue(TEXT("Over the ground, and under three radii"), Off > M.By->GetRadiusCm() * 1.2 && Off < M.By->GetRadiusCm() * 3.0); TestTrue(TEXT("on our side of it"), ((It->GetActorLocation() - M.By->GetActorLocation()).GetSafeNormal() | (M.Us->GetActorLocation() - M.By->GetActorLocation()).GetSafeNormal()) > 0.5);
		TestTrue(TEXT("A probe"), It->IsA<AStarfleetProbe>()); TestTrue(TEXT("It is what anybody means by it"), M.Found.OnMind() == It && M.Found.ByWord(TEXT("reading")) == It && !M.Found.ByWord(TEXT("probe")));
		TestFalse(TEXT("Not to be taken before we know what it is"), M.Why(TEXT("reading.take"), It).IsEmpty()); TestTrue(TEXT("Nothing of that is offered"), !M.Can(TEXT("reading.take"), It) && M.Can(TEXT("scan.this"), It) && M.Can(TEXT("scan.quiet"), It) && M.Can(TEXT("course.go"), It) && M.Can(TEXT("reading.leave"), It) && !M.Can(TEXT("hail.open"), It));
		M.Near(3000.0); TestEqual(TEXT("It can be scanned from three thousand kilometres"), M.Why(TEXT("scan.this"), It), FString()); TestTrue(TEXT("Scanning"), M.Order(TEXT("scan.this"), It)); M.Go(40.f, [&]() { return !M.Us->Scanner->IsBusy(); });
		TestTrue(TEXT("Made out"), M.One().State == EState::MadeOut && M.Logged(TEXT("one of ours"))); AddInfo(M.Last()); O = M.Listed(); TestTrue(TEXT("Listed as what it is"), O && O->Label == M.One().T.Name); TestTrue(TEXT("In the log"), M.Log->GetRecords().ContainsByPredicate([&](const FScanRecord& R) { return R.Kind == EScanKind::Find && R.Label == M.One().T.Name && R.Points == PointsFor(EKind::LostProbe) && R.Facts.Num() > 1; })); TestTrue(TEXT("and it is the probe now"), M.Found.ByWord(TEXT("probe")) == It);
		TestFalse(TEXT("Too far off to be taken"), M.Why(TEXT("reading.take"), It).IsEmpty()); M.Near(400.0); M.Us->ShieldsForTest(true); TestTrue(TEXT("Not through our shields"), M.Why(TEXT("reading.take"), It).Contains(TEXT("shields"))); M.Us->ShieldsForTest(false);
		TestTrue(TEXT("Read where it is"), M.Order(TEXT("reading.read"), It)); TestTrue(TEXT("It takes a while"), M.Found.Doing() == UReadingsComponent::EWork::Read && M.Go(20.f, [&]() { return M.Found.Doing() == UReadingsComponent::EWork::None; }) > 5.f); TestTrue(TEXT("Read"), M.One().End == EEnd::Read && M.Logged(TEXT("It's all there"))); TestTrue(TEXT("and worth it"), M.Log->GetRecords().ContainsByPredicate([](const FScanRecord& R) { return R.Kind == EScanKind::Find && R.Points == 90 && R.Key.StartsWith(TEXT("reading/")); }));
		TestFalse(TEXT("Once"), M.Why(TEXT("reading.read"), It).IsEmpty()); TestTrue(TEXT("It is there still"), M.Listed() != nullptr); TestTrue(TEXT("Beamed aboard"), M.Order(TEXT("reading.take"), It)); M.Go(10.f); TestTrue(TEXT("It is aboard"), M.One().End == EEnd::Taken && !IsValid(It) && M.Logged(TEXT("is aboard"))); TestNull(TEXT("and off the list"), M.Listed()); TestTrue(TEXT("And stays so"), M.Mind->Find(M.One().T.Key) && M.Mind->Find(M.One().T.Key)->End == (uint8)EEnd::Taken);
	}
	// Nobody has time for it with an enemy at us; and with the sensors in good hands it is quicker.
	{
		FStage M(TEXT("SlonkReadingsBusy")); M.Lay(EKind::Wreck, 9); M.Us->SetActorLocation(FVector(-2.0e10, 0.0, 0.0)); M.Go(200.f); TestTrue(TEXT("Nothing is noticed from two hundred thousand kilometres"), M.One().State == EState::Unseen); TestTrue(TEXT("Unless it is searched for"), M.Order(TEXT("scan.search"))); TestFalse(TEXT("Once at a time"), M.Why(TEXT("scan.search")).IsEmpty());
		const float Took = M.Go(60.f, [&]() { return M.Found.Doing() == UReadingsComponent::EWork::None; }); TestTrue(*FString::Printf(TEXT("A search takes a while (%.0f s)"), Took), Took > 12.f && Took < 30.f); TestTrue(TEXT("and finds it"), M.One().State == EState::Noticed && M.Logged(TEXT("one thing that isn't on the chart"))); AddInfo(M.Last());
		M.Order(TEXT("scan.search")); M.Go(40.f); TestTrue(TEXT("Once found, there is no more to find"), M.Logged(TEXT("nothing in the open that isn't on the chart already")));
		// A wreck that is come close to is seen for what it is; and her people are told.
		AActor* It = M.It(); const AProceduralStarship* Hull = Cast<AProceduralStarship>(It); if (!TestNotNull(TEXT("A ship"), Hull)) { return false; } TestTrue(TEXT("with nobody aboard"), Hull->Aboard == 0 && Hull->Declares() && Hull->GetDisplayName() == TEXT("Reading 1")); M.Near(2000.0); M.Go(2.f); TestTrue(TEXT("From far off it is a reading"), M.One().State == EState::Noticed); M.Near(40.0); M.Go(2.f); TestTrue(TEXT("From near by it is a wreck"), M.One().State == EState::MadeOut && Hull->GetDisplayName().StartsWith(TEXT("Wreck of the "))); AddInfo(M.Last());
		for (int32 i = 0; i < 20; ++i) { M.Us->Watch->TickComponent(0.05f, LEVELTICK_All, nullptr); } TestNull(TEXT("The watch has nothing to say of her"), M.Us->Watch->Find(Hull)); const float Was = M.Books->With(SlonkPowers::KeyOf(M.One().T.Whose)); TestTrue(TEXT("Her people are told"), M.Order(TEXT("reading.tell"), It)); AddInfo(M.Last()); if (M.One().T.Whose != EPower::Starfleet) { TestTrue(TEXT("and think the better of us"), M.Books->With(SlonkPowers::KeyOf(M.One().T.Whose)) > Was); } TestTrue(TEXT("She is there still"), M.Listed() != nullptr); TestFalse(TEXT("They are told once"), M.Why(TEXT("reading.tell"), It).IsEmpty());
	}
	// A rock is named; a ghost is nothing.
	{
		FStage M(TEXT("SlonkReadingsRock")); M.Lay(EKind::Rock, 12); TestTrue(TEXT("Noticed"), M.Notices()); AActor* It = M.It(); TestTrue(TEXT("A rock"), It && It->IsA<ASpaceTarget>()); EScanKind K; TestTrue(TEXT("to be scanned as a find"), UScienceScannerComponent::ClassifyTarget(It, K) && K == EScanKind::Find); M.Near(3000.0); M.Order(TEXT("scan.this"), It); M.Go(40.f, [&]() { return !M.Us->Scanner->IsBusy(); }); TestTrue(TEXT("Made out"), M.One().State == EState::MadeOut); AddInfo(M.Last()); TestTrue(TEXT("Named"), M.Order(TEXT("reading.name"), It)); AddInfo(M.Last()); TestTrue(TEXT("Its name is on the chart"), M.One().Name.EndsWith(TEXT("Rock")) && (M.Go(0.3f), M.Listed() && M.Listed()->Label == M.One().Name)); TestFalse(TEXT("once"), M.Why(TEXT("reading.name"), It).IsEmpty()); TestFalse(TEXT("It is not to be had aboard"), M.Why(TEXT("reading.take"), It).IsEmpty());
		M.Lay(EKind::Ghost, 3); M.Go(160.f); TestTrue(TEXT("Something"), M.Notices() && M.Listed()); M.Near(3000.0); M.Order(TEXT("scan.this"), M.It()); const int32 Logged = M.Log->GetRecords().Num(); M.Go(40.f, [&]() { return !M.Us->Scanner->IsBusy(); }); TestTrue(TEXT("is nothing"), M.One().State == EState::Settled && M.One().End == EEnd::Gone && !M.Listed()); TestEqual(TEXT("and not in the log"), M.Log->GetRecords().Num(), Logged); AddInfo(M.Last());
	}
	// Left, it is off the list; and a probe of ours finds out what a thing is.
	{
		FStage M(TEXT("SlonkReadingsSent")); M.Lay(EKind::LostProbe, 77); TestTrue(TEXT("Noticed"), M.Notices()); M.Near(9000.0); TestTrue(TEXT("The probe goes to it of itself"), M.Us->Snares->ProbeText() == TEXT("to reading 1")); TestTrue(TEXT("Sent"), M.Order(TEXT("probe.send"), M.It())); M.Go(20.f); TestTrue(TEXT("Made out by it"), M.One().State == EState::MadeOut); AddInfo(M.Last()); TestTrue(TEXT("Let be"), M.Order(TEXT("reading.leave"), M.It())); M.Go(0.3f); TestTrue(TEXT("It is off the list, and there still"), !M.Listed() && M.One().bLet && IsValid(M.It()) && M.One().State == EState::MadeOut); TestTrue(TEXT("Nobody notices it again"), M.Go(600.f, [&]() { return M.One().IsListed(); }) > 599.f); M.Order(TEXT("scan.search")); M.Go(40.f); TestTrue(TEXT("till somebody looks for it"), M.Listed() && M.Listed()->Label == M.One().T.Name && !M.One().bLet);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkReadingsSpies, "Slonk.Readings.Spies", READINGS_TEST_FLAGS)
bool FSlonkReadingsSpies::RunTest(const FString&)
{
	auto Of = [](int32 Design) { return SeedOf(EKind::SpyProbe, [Design](const FThing& T) { return T.Design == Design; }); };
	// Looked at quietly it knows nothing, and can be had whole.
	{
		FStage M(TEXT("SlonkReadingsQuiet")); M.Lay(EKind::SpyProbe, Of(1)); TestTrue(TEXT("Noticed"), M.Notices()); AActor* It = M.It(); M.Near(600.0); TestTrue(TEXT("Nobody says that it would not notice"), M.Order(TEXT("scan.quiet"), It)); const float Took = M.Go(90.f, [&]() { return !M.Us->Scanner->IsBusy(); }); TestTrue(*FString::Printf(TEXT("A quiet scan is slow (%.0f s)"), Took), Took > 20.f); TestTrue(TEXT("Made out"), M.One().State == EState::MadeOut && M.One().ActFor < 0.f && !M.One().bKnew); AddInfo(M.Last());
		M.Go(60.f); TestTrue(TEXT("It goes on as it was"), IsValid(It) && M.One().State == EState::MadeOut); TestFalse(TEXT("It would not be read"), M.Why(TEXT("reading.read"), It).IsEmpty()); const float Was = M.Books->With(TEXT("Klingon")); TestTrue(TEXT("Beamed aboard"), M.Order(TEXT("reading.take"), It)); M.Go(10.f); TestTrue(TEXT("Had"), M.One().End == EEnd::Taken); TestTrue(TEXT("and they do not know"), FMath::IsNearlyEqual(M.Books->With(TEXT("Klingon")), Was, 1e-4f)); AddInfo(M.Last());
	}
	// Looked at openly each does what it was made to do.
	struct FCase { int32 Design; const TCHAR* Says; EEnd End; float Least, Most; }; static const FCase Cases[] = { { 0, TEXT("in a hurry"), EEnd::Gone, 5.f, 12.f }, { 1, TEXT("blown itself to pieces"), EEnd::Gone, 15.f, 25.f }, { 2, TEXT("I've lost it"), EEnd::Gone, 5.f, 14.f }, { 5, TEXT("told them"), EEnd::None, 10.f, 20.f }, { 9, TEXT("It's answering"), EEnd::None, 0.f, 5.f } };
	for (const FCase& C : Cases)
	{
		FStage M(*FString::Printf(TEXT("SlonkReadingsSpy%d"), C.Design)); M.Lay(EKind::SpyProbe, Of(C.Design)); if (!TestTrue(TEXT("Noticed"), M.Notices())) { continue; } AActor* It = M.It(); M.Near(600.0); M.Order(TEXT("scan.this"), It); M.Go(40.f, [&]() { return !M.Us->Scanner->IsBusy(); }); TestTrue(TEXT("It knows"), M.One().bKnew); const FVector From = It->GetActorLocation(); const float Hull = M.Us->Systems ? M.Us->HullIntegrity : 0.f;
		const float Took = M.Go(40.f, [&]() { return M.Logged(C.Says); }); AddInfo(FString::Printf(TEXT("Design %d, after %.1f s: %s"), C.Design, Took, *M.Last())); TestTrue(*FString::Printf(TEXT("Design %d does it in its own time (%.1f s)"), C.Design, Took), Took >= C.Least && Took <= C.Most); TestTrue(TEXT("and is gone, or is not"), M.One().End == C.End && (C.End == EEnd::Gone) == !IsValid(It)); TestEqual(TEXT("From six hundred kilometres nobody is hurt"), M.Us->HullIntegrity, Hull);
	}
	// Near one that blows itself up it is felt; taken first, it is ours, and they know.
	{
		FStage M(TEXT("SlonkReadingsBlast")); M.Lay(EKind::SpyProbe, Of(1)); M.Notices(); AActor* It = M.It(); M.Near(8.0); M.Order(TEXT("scan.this"), It); M.Go(40.f, [&]() { return !M.Us->Scanner->IsBusy(); }); const float Hull = M.Us->HullIntegrity, Shield = M.Us->ShieldStrength; M.Go(30.f, [&]() { return M.One().End != EEnd::None; }); AddInfo(FString::Printf(TEXT("Felt: %s (hull %.1f then %.1f, shields %.1f then %.1f)"), *M.Last(), Hull, M.Us->HullIntegrity, Shield, M.Us->ShieldStrength)); TestTrue(TEXT("It was felt"), M.Logged(TEXT("near enough to feel it")) && (M.Us->HullIntegrity < Hull || M.Us->ShieldStrength < Shield));
		M.Lay(EKind::SpyProbe, Of(1)); M.Go(160.f); M.Notices(); It = M.It(); M.Near(600.0); const float Was = M.Books->With(TEXT("Klingon")); M.Order(TEXT("scan.this"), It); M.Go(40.f, [&]() { return !M.Us->Scanner->IsBusy(); }); TestTrue(TEXT("There is time to take it"), M.Order(TEXT("reading.take"), It)); M.Go(8.f); TestTrue(TEXT("Taken before it went"), M.One().End == EEnd::Taken); TestTrue(TEXT("and they know who has it"), M.Books->With(TEXT("Klingon")) < Was - 0.05f); AddInfo(M.Last());
	}
	// Shot to pieces, it is no ship of anybody's, and nobody remembers us by it.
	{
		FStage M(TEXT("SlonkReadingsShot")); M.Lay(EKind::SpyProbe, Of(0)); M.Notices(); ASpaceVessel* V = Cast<ASpaceVessel>(M.It()); if (!TestNotNull(TEXT("A probe"), V)) { return false; } M.Near(40.0); M.Go(2.f); M.Order(TEXT("target.this"), V); TestTrue(TEXT("It can be locked on"), M.Us->Weapons->LockedTarget == V); V->TakeHit(1.0e6f, FDamageEvent(), M.Us); M.Go(1.f); TestTrue(TEXT("The end of it"), M.One().End == EEnd::Destroyed && M.Logged(TEXT("That's the end of"))); TestEqual(TEXT("It is among no ships that remember us"), M.Books->GetShips().Num(), 0); AddInfo(M.Last());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkReadingsSaid, "Slonk.Readings.Said", READINGS_TEST_FLAGS)
bool FSlonkReadingsSaid::RunTest(const FString&)
{
	using namespace SlonkOrders;
	FStage M(TEXT("SlonkReadingsSaid")); AStarshipPawn& Us = *M.Us; FOrder O; for (const TCHAR* S : { TEXT("Beam it aboard"), TEXT("Read it"), TEXT("Read its memory") }) { TestFalse(*FString::Printf(TEXT("With nothing listed: %s"), S), Read(Us, S, O) && O.Id.ToString().StartsWith(TEXT("reading."))); }
	for (const TCHAR* S : { TEXT("Search the system"), TEXT("Scan the whole system"), TEXT("Long-range scan"), TEXT("Run a long range scan of the system"), TEXT("Look for anything that's not on the charts"), TEXT("See what else is out there") }) { TestTrue(S, Read(Us, S, O) && O.Is(TEXT("scan.search"))); }
	TestTrue(TEXT("A sweep is a sweep"), Read(Us, TEXT("Long range sweep"), O) && O.Is(TEXT("scan.sweep")));
	M.Lay(EKind::LostProbe, 4); M.Notices(); AActor* It = M.It(); auto Is = [&](const TCHAR* Said, const TCHAR* Id, bool bIt = true) { const bool b = Read(Us, Said, O); TestTrue(*FString::Printf(TEXT("\"%s\" is %s (%s, %s)"), Said, Id, b ? *O.Id.ToString() : TEXT("nothing"), *Named(Us, O.Of.Get())), b && O.Is(Id) && (!bIt || O.Of == It)); };
	Is(TEXT("Scan it"), TEXT("scan.this")); Is(TEXT("Scan reading one"), TEXT("scan.this")); Is(TEXT("Scan reading 1 quietly"), TEXT("scan.quiet")); Is(TEXT("Set a course for reading one"), TEXT("course.lay")); Is(TEXT("Send a probe to reading one"), TEXT("probe.send")); Is(TEXT("Launch a probe"), TEXT("probe.send"), false); Is(TEXT("Ignore it"), TEXT("reading.leave")); Is(TEXT("Leave it alone"), TEXT("reading.leave"));
	M.Near(40.0); M.Go(2.f); TestTrue(TEXT("It is a probe"), M.One().State == EState::MadeOut); const FString Name = M.One().T.Name;
	Is(TEXT("Take us to reading one"), TEXT("course.go")); Is(TEXT("Beam reading one aboard"), TEXT("reading.take")); TestTrue(TEXT("The number is heard as well"), FAround::Of(Us).Things.Contains(TEXT("Reading 1")));
	Is(TEXT("Beam the probe aboard"), TEXT("reading.take")); Is(TEXT("Beam it aboard"), TEXT("reading.take"), false); TestTrue(TEXT("It is the one that can be"), Why(Us, O).IsEmpty() && M.Found.Likeliest(UReadingsComponent::EWork::Take) == It); Is(*FString::Printf(TEXT("Bring %s aboard"), *Name), TEXT("reading.take")); Is(TEXT("Read its memory"), TEXT("reading.read"), false); Is(TEXT("Download the memory of the probe"), TEXT("reading.read")); Is(TEXT("Read the probe's memory"), TEXT("reading.read"), false);
	M.Lay(EKind::Wreck, 9); M.Go(160.f); M.Notices(); It = M.It(); M.Near(30.0); M.Go(2.f); Is(TEXT("Tell her people about the wreck"), TEXT("reading.tell")); Is(TEXT("Report the wreck to Starfleet"), TEXT("reading.tell")); Is(TEXT("Scan the wreck"), TEXT("scan.this")); Is(TEXT("Take us to the Patient Ox"), TEXT("course.go")); Is(TEXT("Tell her people about the Patient Ox"), TEXT("reading.tell")); TestTrue(TEXT("The ear knows her by it"), FAround::Of(Us).Things.Contains(TEXT("Patient Ox"))); M.Lay(EKind::Rock, 12); M.Go(160.f); M.Notices(); It = M.It(); M.Near(30.0); M.Go(2.f); Is(TEXT("Name it after yourself"), TEXT("reading.name"), false); Is(TEXT("Name the rock after you"), TEXT("reading.name"));
	// What is listed can be ordered by what the order calls itself, of whatever kind it is.
	for (const auto& X : { TPair<EKind, int32>(EKind::LostProbe, 4), TPair<EKind, int32>(EKind::SpyProbe, 6), TPair<EKind, int32>(EKind::Wreck, 9), TPair<EKind, int32>(EKind::Rock, 12) }) { M.Lay(X.Key, X.Value); M.Go(160.f); M.Notices(); It = M.It(); for (int32 k = 0; k < 2; ++k) { for (const TCHAR* Id : { TEXT("reading.take"), TEXT("reading.read"), TEXT("reading.tell"), TEXT("reading.name"), TEXT("reading.leave"), TEXT("scan.this"), TEXT("scan.quiet"), TEXT("course.go"), TEXT("probe.send") }) { const FOrder Of(Id, It); FOrder Back; TestTrue(*(FString(TEXT("In its own words: ")) + Say(Us, Of)), Read(Us, Say(Us, Of), Back) && Back.Id == Of.Id && Back.Of == It); } M.Near(30.0); M.Go(2.f); } TestTrue(TEXT("Made out"), M.One().State == EState::MadeOut); }
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkReadingsMeant, "Slonk.Readings.Meant", READINGS_TEST_FLAGS)
bool FSlonkReadingsMeant::RunTest(const FString&)
{
	// Two of them about, and a ship: what "it" is, and what "her" is; and nothing is done with for a word that was about something else.
	using namespace SlonkOrders;
	FStage M(TEXT("SlonkReadingsMeant")); AStarshipPawn& Us = *M.Us; FOrder O; M.LayAll({ { EKind::LostProbe, 4 }, { EKind::Wreck, 9 } });
	AProceduralStarship* Ship = M.Add(EStarshipClass::Freighter, TEXT("Long Haul"), FVector(0.0, 900.0, 0.0)); Ship->Rebuild(); M.Hud->GetNavObjects(true);
	M.Order(TEXT("scan.search")); M.Go(40.f); if (!TestEqual(TEXT("Both are found"), M.Found.GetAll().FilterByPredicate([](const UReadingsComponent::FHeld& H) { return H.IsListed(); }).Num(), 2)) { return false; }
	AActor* One = nullptr; AActor* Two = nullptr; for (const UReadingsComponent::FHeld& H : M.Found.GetAll()) { (H.Number == 1 ? One : Two) = H.It.Get(); }
	auto Is = [&](const TCHAR* Said, const TCHAR* Id, AActor* Of) { const bool b = Read(Us, Said, O); TestTrue(*FString::Printf(TEXT("\"%s\" is %s of %s (%s of %s)"), Said, Id, *Named(Us, Of), b ? *O.Id.ToString() : TEXT("nothing"), *Named(Us, O.Of.Get())), b && O.Is(Id) && O.Of == Of); };
	auto Not = [&](const TCHAR* Said) { const bool b = Read(Us, Said, O); TestFalse(*FString::Printf(TEXT("\"%s\" has done with nothing (%s of %s)"), Said, b ? *O.Id.ToString() : TEXT("nothing"), *Named(Us, O.Of.Get())), b && O.Id.ToString().StartsWith(TEXT("reading."))); };
	TestNull(TEXT("Of two that come up together neither is \"it\""), M.Found.OnMind());
	for (const TCHAR* S : { TEXT("Leave it alone"), TEXT("Leave her alone"), TEXT("Let her be"), TEXT("Let it be"), TEXT("Forget it"), TEXT("Forget her"), TEXT("Ignore them"), TEXT("Leave them alone") }) { Not(S); }
	TestFalse(TEXT("Nor is anything let be that nobody has named"), M.Why(TEXT("reading.leave")).IsEmpty()); Is(TEXT("Scan her"), TEXT("scan.this"), Ship); Is(TEXT("Leave reading two alone"), TEXT("reading.leave"), Two); Is(TEXT("Hail her"), TEXT("hail.open"), Ship);
	// What an order was about is what is spoken of.
	M.Near(9000.0); TestTrue(TEXT("A course for the first"), M.Order(TEXT("course.lay"), One)); TestTrue(TEXT("It is for it"), M.Hud->NavTarget == One); TestTrue(TEXT("It is what is spoken of"), M.Found.OnMind() == One);
	Is(TEXT("Scan it"), TEXT("scan.this"), One); Is(TEXT("Take us to it"), TEXT("course.go"), One); Is(TEXT("Leave it alone"), TEXT("reading.leave"), One); Is(TEXT("Forget it"), TEXT("reading.leave"), One);
	Is(TEXT("Scan her"), TEXT("scan.this"), Ship); Is(TEXT("Scan that ship"), TEXT("scan.this"), Ship); Is(TEXT("Hail her"), TEXT("hail.open"), Ship); for (const TCHAR* S : { TEXT("Leave her alone"), TEXT("Let her be"), TEXT("Forget them") }) { Not(S); }
	// Once the captain has spoken of something else, "it" is that.
	TestTrue(TEXT("A course for the world"), M.Order(TEXT("course.lay"), M.By)); TestNull(TEXT("Nobody is speaking of the reading"), M.Found.OnMind()); Is(TEXT("Scan it"), TEXT("scan.this"), M.By); Not(TEXT("Forget it")); Not(TEXT("Leave it alone")); M.Hud->NavTarget = nullptr;
	TestTrue(TEXT("The first again"), M.Order(TEXT("course.lay"), One)); M.Us->Weapons->SetLockedTarget(Ship); Not(TEXT("Leave it alone")); Not(TEXT("Forget it")); M.Us->Weapons->ClearTarget(); Is(TEXT("Leave it alone"), TEXT("reading.leave"), One); Is(TEXT("Follow that contact"), TEXT("helm.follow"), Ship); M.Hud->NavTarget = nullptr;
	// In one breath it is what was named in it.
	TArray<FOrder> All; TestTrue(TEXT("The ship, and then it"), ReadAll(Us, TEXT("Scan the Long Haul, then take us to it"), All) && All.Num() == 2 && All[1].Is(TEXT("course.go")) && All[1].Of == Ship); All.Reset();
	const bool bLeft = ReadAll(Us, TEXT("Scan the Long Haul, then leave it alone"), All); TestFalse(TEXT("It was not the ship that was to be let be, nor the reading"), bLeft && All.ContainsByPredicate([](const FOrder& X) { return X.Is(TEXT("reading.leave")); })); All.Reset();
	TestTrue(TEXT("The reading, and then it"), ReadAll(Us, TEXT("Scan reading two, then take us to it"), All) && All.Num() == 2 && All[1].Of == Two);
	M.Go(95.f); TestNull(TEXT("After a while nobody is speaking of it"), M.Found.OnMind()); M.Us->Weapons->SetLockedTarget(Ship); Is(TEXT("Scan it"), TEXT("scan.this"), Ship); Not(TEXT("Leave it alone")); M.Us->Weapons->ClearTarget();
	M.Hud->NavTarget = Two; Is(TEXT("Leave it alone"), TEXT("reading.leave"), Two); TestTrue(TEXT("Let be"), M.Order(TEXT("reading.leave"), Two)); M.Hud->GetNavObjects(true); TestTrue(TEXT("No course is for it then"), !M.Hud->NavTarget.IsValid());
	// With her known for a wreck, "her" can be she, if it is she who was named; and they are told of her.
	M.Found.MakeOutForTest(*Two); M.Order(TEXT("scan.search")); M.Go(40.f); Is(TEXT("Tell them about the wreck"), TEXT("reading.tell"), Two); All.Reset(); TestTrue(TEXT("The wreck, and then her"), ReadAll(Us, TEXT("Scan the wreck, then leave her alone"), All) && All.Num() == 2 && All[1].Is(TEXT("reading.leave")) && All[1].Of == Two);
	// From the shuttle they are the same things, and no more is to be seen of them.
	AShuttlecraftPawn* Boat = M.World->SpawnActor<AShuttlecraftPawn>(One->GetActorLocation() + FVector(0.0, 0.0, 4.0e6), FRotator::ZeroRotator); M.Captain->Possess(Boat); M.Hud->GetNavObjects(true);
	TestTrue(TEXT("The wreck, said from there"), Read(*Boat, TEXT("Scan the wreck"), O) && O.Of == Two); TestTrue(TEXT("The ear as well"), FAround::Of(*Boat).bFinds); { TArray<TPair<AActor*, double>> Seen; UTacticalPanel::FindContacts(*Boat, Seen); TestFalse(TEXT("Nothing that is not made out is a contact there"), Seen.ContainsByPredicate([One](const TPair<AActor*, double>& C) { return C.Key == One; })); } M.Captain->Possess(M.Us); Boat->Destroy(); M.Hud->GetNavObjects(true);
	// With no ship about, a wreck is "her".
	Ship->Destroy(); M.Ships.Reset(); M.Hud->GetNavObjects(true); M.Order(TEXT("helm.nose"), Two); Is(TEXT("Take us to her"), TEXT("course.go"), Two); Is(TEXT("Scan her"), TEXT("scan.this"), Two);
	// The ear listens for what can be done with them only while there is one.
	TestTrue(TEXT("There is one"), FAround::Of(Us).bFinds); M.Found.SetForTest({}, M.By); M.Hud->GetNavObjects(true); TestFalse(TEXT("There is none"), FAround::Of(Us).bFinds);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkReadingsUnknown, "Slonk.Readings.Unknown", READINGS_TEST_FLAGS)
bool FSlonkReadingsUnknown::RunTest(const FString&)
{
	// Before it is made out, nothing that anybody can ask, click or read tells one of them from another.
	FString First; const TCHAR* const Ids[] = { TEXT("target.this"), TEXT("hail.open"), TEXT("helm.follow"), TEXT("tractor.on"), TEXT("reading.take"), TEXT("reading.read"), TEXT("reading.tell"), TEXT("reading.name") };
	for (const auto& X : { TPair<EKind, int32>(EKind::LostProbe, 4), TPair<EKind, int32>(EKind::SpyProbe, 6), TPair<EKind, int32>(EKind::Wreck, 9), TPair<EKind, int32>(EKind::Rock, 12), TPair<EKind, int32>(EKind::Ground, 5), TPair<EKind, int32>(EKind::Ghost, 3) })
	{
		FStage M(*FString::Printf(TEXT("SlonkReadingsUnknown%d"), (int32)X.Key)); const FString What = Word(X.Key);
		// (As it was when we left: what is on the ground can be had like that without ground.)
		FReadingRecord R; R.State = (uint8)EState::Noticed; R.Number = 7; R.Dir = FVector(-1.0, 0.05, 0.02).GetSafeNormal() * (X.Key == EKind::Ground ? 1.0 : 1.5); M.Mind->Note(FString::Printf(TEXT("t:%d:%d"), (int32)X.Key, X.Value), R); M.Lay(X.Key, X.Value, true); AActor* It = M.It(); if (!TestNotNull(*(What + TEXT(" is there")), It)) { continue; }
		M.Near(40.0); if (ASpaceVessel* V = Cast<ASpaceVessel>(It)) { TestTrue(*(What + TEXT(": no more than a contact")), UContactWatchComponent::KnownOf(M.Us, V) == EContactKnown::Contact); }
		TestEqual(*(What + TEXT(" by its number")), UContactWatchComponent::Label(M.Us, It), FString(TEXT("Reading 7"))); if (const ASpaceTarget* T = Cast<ASpaceTarget>(It)) { TestEqual(TEXT("by itself as well"), T->GetDisplayName(), FString(TEXT("Reading 7"))); } if (const ASpaceVessel* V = Cast<ASpaceVessel>(It)) { TestEqual(TEXT("by itself as well"), V->GetDisplayName(), FString(TEXT("Reading 7"))); }
		FString All; for (const TCHAR* Id : Ids) { const FString No = M.Why(Id, It); TestFalse(*(What + TEXT(" refused: ") + Id), No.IsEmpty()); All += FString(Id) + TEXT(": ") + No + TEXT("\n"); } for (const FName& Id : SlonkOrders::All()) { const FString No = M.Why(*Id.ToString(), It); All += Id.ToString() + (No.IsEmpty() ? FString(TEXT(" can be done\n")) : TEXT(": ") + No + TEXT("\n")); } for (const SlonkOrders::FOrder& O : SlonkOrders::About(*M.Us, It)) { All += O.Id.ToString() + TEXT(" ") + SlonkOrders::Say(*M.Us, O) + TEXT("\n"); }
		for (const SlonkOrders::FOrder& O : { SlonkOrders::FOrder(TEXT("orbit.hold"), It), SlonkOrders::FOrder(TEXT("helm.circle"), It, 500.0), SlonkOrders::FOrder(TEXT("helm.nose"), It), SlonkOrders::FOrder(TEXT("course.lay"), It) }) { All += SlonkOrders::Say(*M.Us, O) + TEXT(": "); SlonkOrders::Give(*M.Us, O); All += M.Last() + TEXT("\n"); M.Us->BelayComeAbout(); M.Us->SetOrbitHold(false); M.Hud->NavTarget = nullptr; M.Near(40.0); }
		TArray<TPair<AActor*, double>> Contacts; UTacticalPanel::FindContacts(*M.Us, Contacts); All += Contacts.ContainsByPredicate([It](const TPair<AActor*, double>& C) { return C.Key == It; }) ? TEXT("among the contacts\n") : TEXT("no contact\n"); All += M.Us->Weapons->Nearest() == It ? TEXT("nearest\n") : TEXT("not nearest\n"); M.Us->Weapons->CycleTarget(); All += M.Us->Weapons->LockedTarget == It ? TEXT("locked\n") : TEXT("not locked\n");
		if (First.IsEmpty()) { First = All; AddInfo(All); TestTrue(TEXT("It is nobody to fight"), All.Contains(TEXT("no contact")) && All.Contains(TEXT("not nearest")) && All.Contains(TEXT("not locked"))); } TestEqual(*(What + TEXT(" is as the others are")), All, First);
		// And then it is what it is.
		if (X.Key == EKind::Ghost) { continue; } M.Found.MakeOutForTest(*It); TestFalse(*(What + TEXT(" has its own name")), UContactWatchComponent::Label(M.Us, It).StartsWith(TEXT("Reading"))); TestEqual(TEXT("which is the one on the list"), UContactWatchComponent::Label(M.Us, It), UReadingsComponent::LabelOf(M.One())); if (ASpaceVessel* V = Cast<ASpaceVessel>(It)) { TestTrue(*(What + TEXT(": known")), UContactWatchComponent::KnownOf(M.Us, V) != EContactKnown::Contact); }
		TestEqual(*(What + TEXT(" can be locked on to, if it is not on the ground: ") + M.Why(TEXT("target.this"), It)), M.Why(TEXT("target.this"), It).IsEmpty(), X.Key != EKind::Ground); TestFalse(*(What + TEXT(" answers nobody")), M.Why(TEXT("hail.open"), It).IsEmpty()); M.Us->Weapons->ClearTarget(); M.Us->Weapons->CycleTarget(); TestTrue(TEXT("Nobody locks on to it unasked"), M.Us->Weapons->LockedTarget != It);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkReadingsDead, "Slonk.Readings.Dead", READINGS_TEST_FLAGS)
bool FSlonkReadingsDead::RunTest(const FString&)
{
	// A dead ship that is fired on is a dead ship: she raises nothing, calls nobody, and nobody takes it amiss.
	{
		FStage M(TEXT("SlonkReadingsDeadCloak")); M.Lay(EKind::Wreck, SeedOf(EKind::Wreck, [](const FThing& T) { return T.Class == EStarshipClass::RomulanScout; })); M.Order(TEXT("scan.search")); M.Go(40.f); AProceduralStarship* Her = Cast<AProceduralStarship>(M.It()); if (!TestNotNull(TEXT("A Romulan"), Her)) { return false; } Her->Rebuild(); TestFalse(TEXT("There is nobody to cloak her"), Her->SetCloaked(true) || Her->IsCloakActive());
		AProceduralStarship* Live = M.Add(EStarshipClass::RomulanScout, TEXT("Decius"), FVector(0.0, 300.0, 0.0), Her->Seed); Live->Rebuild();
		// No window lit, no drive and no lamp on the one; on the other there are.
		auto Shines = [](const AActor* A) { float Most = 0.f; TInlineComponentArray<UMeshComponent*> Parts(A); for (UMeshComponent* P : Parts) { for (int32 i = 0; i < P->GetNumMaterials(); ++i) { if (UMaterialInstanceDynamic* Mat = Cast<UMaterialInstanceDynamic>(P->GetMaterial(i))) { for (const TCHAR* Lit : { TEXT("WindowGlow"), TEXT("Intensity") }) { float V = 0.f; if (Mat->GetScalarParameterValue(FName(Lit), V)) { Most = FMath::Max(Most, V); } } } } } return Most; };
		TestEqual(TEXT("Nothing of her shines"), Shines(Her), 0.f); TestTrue(TEXT("The other does"), Shines(Live) > 0.f); TestTrue(TEXT("One with somebody aboard can"), Live->SetCloaked(true));
	}
	for (const bool bMission : { false, true })
	{
		FStage M(bMission ? TEXT("SlonkReadingsDeadOne") : TEXT("SlonkReadingsDeadWreck")); AProceduralStarship* Her = nullptr;
		if (bMission) { Her = M.Add(EStarshipClass::D7, TEXT("Silent One"), FVector(40.0, 0.0, 0.0)); Her->Rebuild(); Her->Aboard = 0; }
		else { const int32 Seed = SeedOf(EKind::Wreck, [](const FThing& T) { return T.Class == EStarshipClass::D7; }); M.Lay(EKind::Wreck, Seed); M.Order(TEXT("scan.search")); M.Go(40.f); Her = Cast<AProceduralStarship>(M.It()); M.Near(40.0); M.Go(2.f); }
		if (!TestTrue(TEXT("A Klingon, and nobody aboard"), Her && Her->Aboard == 0 && Her->Conduct)) { continue; } AProceduralStarship* Friend = M.Add(EStarshipClass::D7, TEXT("Qel'mar"), FVector::ZeroVector, 11); Friend->SetActorLocation(Her->GetActorLocation() + FVector(0.0, 2.0e7, 0.0)); Friend->Rebuild(); M.Hud->GetNavObjects(true);
		const float Was = M.Books->With(TEXT("Klingon")); float Most = 0.f; bool bWoke = false, bFriend = false; Her->Shields = Her->MaxShields; Her->bShieldsUp = true;
		for (int32 i = 0; i < 400; ++i) { if (i % 100 == 5) { Her->TakeHit(Her->MaxHealth * 0.02f, FDamageEvent(), M.Us); } M.World->DeltaTimeSeconds = 0.05f; M.World->TimeSeconds += 0.05; ++GFrameCounter; Her->Tick(0.05f); Friend->Tick(0.05f); Most = FMath::Max(Most, Her->Shields); bWoke |= Her->Conduct->IsEngaged() || Her->bShieldsUp; bFriend |= Friend->Conduct->IsEngaged(); }
		TestEqual(TEXT("She has no shields"), Most, 0.f); TestFalse(TEXT("She does not wake"), bWoke); TestFalse(TEXT("nor does anybody take her part"), bFriend); TestEqual(TEXT("Nobody thinks the less of us"), M.Books->With(TEXT("Klingon")), Was); TestEqual(TEXT("or remembers it"), M.Books->GetShips().Num(), 0); TestTrue(TEXT("She is no one to talk to"), !UShipConductComponent::InHail(*M.Us).Contains(Her->Conduct) && !M.Why(TEXT("hail.open"), Her).IsEmpty());
		// (So that we know that they would have.)
		Friend->TakeHit(Friend->MaxHealth * 0.02f, FDamageEvent(), M.Us); for (int32 i = 0; i < 40; ++i) { Friend->Tick(0.05f); } TestTrue(TEXT("The one with somebody aboard minds"), Friend->Conduct->IsEngaged());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkReadingsKept, "Slonk.Readings.Kept", READINGS_TEST_FLAGS)
bool FSlonkReadingsKept::RunTest(const FString&)
{
	auto Look = [](FStage& M, const TCHAR* How) { M.Near(3000.0); M.Order(How, M.It()); M.Go(90.f, [&]() { return !M.Us->Scanner->IsBusy(); }); };
	auto Scans = [](const FStage& M) { return M.Log->GetRecords().FilterByPredicate([](const FScanRecord& R) { return R.Kind == EScanKind::Find && R.Key.StartsWith(TEXT("find/")); }); };
	// Called something else, it is the same rock; and one that is scanned openly after a quiet look has more to it.
	{
		FStage M(TEXT("SlonkReadingsTwice")); M.Lay(EKind::Rock, 12); M.Notices(); Look(M, TEXT("scan.this")); TestTrue(TEXT("In the log"), M.Log->IsScanned(UScienceScannerComponent::KeyFor(M.It(), TEXT("whatever")))); M.Order(TEXT("reading.name"), M.It()); const int32 Was = M.Log->TotalPoints(); Look(M, TEXT("scan.this")); TestEqual(TEXT("One rock, one scan"), Scans(M).Num(), 1); TestEqual(TEXT("paid for once"), M.Log->TotalPoints(), Was);
		TestEqual(TEXT("The name is the rock's own"), CastChecked<ASpaceTarget>(M.It())->GetDisplayName(), M.One().Name);
		FStage S(TEXT("SlonkReadingsOpenly")); S.Lay(EKind::SpyProbe, SeedOf(EKind::SpyProbe, [](const FThing& T) { return T.Design == 9; })); S.Notices(); Look(S, TEXT("scan.quiet")); if (!TestEqual(TEXT("Logged"), Scans(S).Num(), 1)) { return false; } const int32 Little = Scans(S)[0].Facts.Num(); Look(S, TEXT("scan.this")); const int32 More = Scans(S)[0].Facts.Num(); TestTrue(TEXT("An open look adds to it"), More > Little); FScanRecord Less = Scans(S)[0]; Less.Facts.SetNum(Little); S.Log->Add(Less); TestEqual(TEXT("and a quiet one takes nothing away"), Scans(S)[0].Facts.Num(), More);
	}
	// What we let be is let be when we come back, and there; and one that knew of us is not.
	{
		FStage M(TEXT("SlonkReadingsBack")); M.Lay(EKind::LostProbe, 4); M.Notices(); const FVector Dir = M.One().Dir; M.Order(TEXT("reading.leave"), M.It()); M.Lay(EKind::LostProbe, 4, true); TestTrue(TEXT("Still let be"), M.One().bLet && IsValid(M.It()) && !M.Listed() && M.One().Dir.Equals(Dir, 1e-6)); M.Order(TEXT("scan.search")); M.Go(40.f); M.Lay(EKind::LostProbe, 4, true); M.Go(0.3f); TestTrue(TEXT("Found again, and back on the list for good"), !M.One().bLet && M.Listed() && M.Listed()->Label == TEXT("Reading 1")); Look(M, TEXT("scan.this")); M.Order(TEXT("reading.leave"), M.It()); M.Go(0.3f); TestTrue(TEXT("Let be again"), M.Listed() == nullptr); Look(M, TEXT("scan.this")); M.Lay(EKind::LostProbe, 4, true); TestTrue(TEXT("Whoever scans it has it on the list again, and for good"), !M.One().bLet && M.Listed());
		for (const auto& X : { TPair<int32, bool>(0, true), TPair<int32, bool>(1, true), TPair<int32, bool>(2, true), TPair<int32, bool>(5, false), TPair<int32, bool>(9, false) })
		{
			const int32 Seed = SeedOf(EKind::SpyProbe, [&](const FThing& T) { return T.Design == X.Key; }); FStage S(*FString::Printf(TEXT("SlonkReadingsKnew%d"), X.Key)); S.Lay(EKind::SpyProbe, Seed); S.Notices(); Look(S, TEXT("scan.quiet")); S.Lay(EKind::SpyProbe, Seed, true); TestTrue(TEXT("One that knew nothing is where it was"), IsValid(S.It()) && S.One().State == EState::MadeOut && !S.One().bKnew);
			Look(S, TEXT("scan.this")); TestTrue(TEXT("It knows"), S.One().bKnew && S.One().End == EEnd::None); S.Lay(EKind::SpyProbe, Seed, true); TestEqual(*FString::Printf(TEXT("Design %d is gone when we come back, or is not"), X.Key), !IsValid(S.It()) && S.One().End == EEnd::Gone, X.Value); if (!X.Value) { TestTrue(TEXT("and has not forgotten"), S.One().bKnew); }
		}
	}
	// Let be while we are at it, it is let be by everybody: the scan, the probe on its way, the course, the lock.
	{
		FStage M(TEXT("SlonkReadingsOff")); M.Lay(EKind::SpyProbe, SeedOf(EKind::SpyProbe, [](const FThing& T) { return T.Design == 0; })); M.Notices(); AActor* It = M.It(); M.Near(3000.0); M.Order(TEXT("scan.this"), It); M.Go(1.f); TestTrue(TEXT("At it"), M.Us->Scanner->IsBusy()); M.Order(TEXT("reading.leave"), It); M.Go(40.f); if (!TestTrue(TEXT("Nothing comes of the scan"), !M.Us->Scanner->IsBusy() && M.One().bLet && M.One().State == EState::Noticed && !M.One().bKnew)) { return false; }
		M.Near(40.0); M.Go(2.f); TestTrue(TEXT("Nor of going past it"), M.One().bLet && M.One().State == EState::Noticed); M.Near(3000.0);
		M.Order(TEXT("scan.search")); M.Go(40.f); TestTrue(TEXT("On the list again"), M.One().IsListed()); M.Near(3000.0); TestTrue(TEXT("A probe to it"), M.Order(TEXT("probe.send"), It)); M.Go(2.f); M.Order(TEXT("reading.leave"), It); M.Go(40.f); TestTrue(TEXT("Nor of the probe"), M.One().bLet && M.One().State == EState::Noticed);
		M.Order(TEXT("scan.search")); M.Go(40.f); M.Near(900.0); M.Hud->NavTarget = It; M.Us->ToggleAutopilot(); for (int32 i = 0; i < 48; ++i) { M.Frame(); } TestTrue(TEXT("Under way to it"), M.Us->AutopilotState == 2 && M.Us->Movement->Throttle > 0.0); M.Order(TEXT("reading.leave"), It); M.Frame(); TestTrue(TEXT("She stops, and has no course"), M.Us->AutopilotState == 0 && M.Us->Movement->Throttle == 0.0 && !M.Hud->NavTarget.IsValid());
		M.Order(TEXT("scan.search")); M.Go(40.f); M.Near(40.0); M.Go(1.f); TestTrue(TEXT("Locked on"), M.Order(TEXT("target.this"), It) && M.Us->Weapons->LockedTarget == It); M.Order(TEXT("reading.leave"), It); TestTrue(TEXT("Weapons off it"), !M.Us->Weapons->LockedTarget);
		// At warp to it, she comes out of it.
		M.Order(TEXT("scan.search")); M.Go(40.f); M.Near(40.0); M.Hud->NavTarget = It; M.Us->SetAutopilot(1, 1.0e5, 1.f); M.Us->WarpDrive->EngageWarp(); TestTrue(TEXT("Her drive is going"), M.Us->WarpDrive->IsWarpEngaged()); M.Order(TEXT("reading.leave"), It); if (!TestTrue(TEXT("And is let go"), M.Us->AutopilotState == 0 && (!M.Us->WarpDrive->IsWarpEngaged() || M.Us->WarpDrive->GetState() == EWarpState::Dropping))) { return false; }
		// And what turns out to be nothing is nowhere to go on to.
		M.Lay(EKind::Ghost, 3); M.Order(TEXT("scan.search")); M.Go(40.f); M.Near(900.0); It = M.It(); if (!TestNotNull(TEXT("An echo"), It)) { return false; } M.Hud->NavTarget = It; M.Us->ToggleAutopilot(); for (int32 i = 0; i < 48; ++i) { M.Frame(); } TestTrue(TEXT("Under way to it"), M.Us->AutopilotState == 2 && M.Us->Movement->Throttle > 0.0); M.Found.MakeOutForTest(*It); M.Hud->GetNavObjects(true); M.Frame(); TestTrue(TEXT("It was nothing, and she stops"), M.Us->AutopilotState == 0 && M.Us->Movement->Throttle == 0.0);
	}
	// As near to it as is said, and there she stops; and no nearer than is good for her.
	for (const bool bRock : { false, true })
	{
		FStage M(TEXT("SlonkReadingsNearer")); M.Lay(bRock ? EKind::Rock : EKind::Wreck, 9); M.Order(TEXT("scan.search")); M.Go(40.f); M.Found.MakeOutForTest(*M.It()); M.Near(60.0); AActor* It = M.It(); const double Rock = bRock ? M.One().T.RadiusCm : 0.0;
		auto Off = [&]() { return (FVector::Dist(It->GetActorLocation(), M.Us->GetActorLocation()) - Rock) / 1.0e5; }; auto There = [&]() { for (int32 i = 0; i < 24 * 120 && M.Us->AutopilotState != 0; ++i) { M.Frame(); } return M.Us->AutopilotState == 0; };
		TestTrue(TEXT("Closer"), M.Order(TEXT("helm.range"), It, 20000.0) && M.Last().Contains(TEXT("closing to 20 kilometres")) && M.Us->AutopilotState == 2); TestTrue(*FString::Printf(TEXT("She is there: %.2f km"), Off()), There() && FMath::Abs(Off() - 20.0) < 1.1);
		TestEqual(TEXT("No need of it twice"), M.Why(TEXT("helm.range"), It, 20000.0), FString(TEXT("We're as near as that already, Captain."))); TestTrue(TEXT("Nor to go back for it"), M.Why(TEXT("helm.range"), It, 50000.0).Contains(TEXT("nearer than that")));
		TestTrue(TEXT("Too close"), M.Order(TEXT("helm.range"), It, 50.0) && M.Last().Contains(TEXT("closer than I'd take her"))); if (bRock) { There(); M.Near(Rock / 1.0e5 + 0.2); TestTrue(TEXT("Nearer is asked for than is good for her, and she is nearer already"), M.Why(TEXT("helm.range"), It, 100.0).Contains(TEXT("as near as that"))); M.Near(Rock / 1.0e5 + 5.0); M.Order(TEXT("helm.range"), It, 50.0); } TestTrue(*FString::Printf(TEXT("As near as is good for her: %.2f km"), Off()), There() && Off() > (bRock ? 1.4 : 0.15) && Off() < (bRock ? 2.6 : 2.0) && M.Us->HullIntegrity == 100.f);
	}
	// To shoot at what we have read is as bad as before we had.
	{
		FStage M(TEXT("SlonkReadingsSpite")); M.Lay(EKind::SpyProbe, SeedOf(EKind::SpyProbe, [](const FThing& T) { return T.Design == 9; })); M.Notices(); Look(M, TEXT("scan.this")); M.Near(40.0); TestTrue(TEXT("Read"), M.Order(TEXT("reading.read"), M.It())); M.Go(20.f); TestTrue(TEXT("Done with"), M.One().End == EEnd::Read); const float Was = M.Books->With(TEXT("Vulcan")); Cast<ASpaceVessel>(M.It())->TakeHit(1.0e6f, FDamageEvent(), M.Us); M.Go(1.f); TestTrue(TEXT("The end of it"), M.One().End == EEnd::Destroyed && M.Logged(TEXT("That's the end of"))); TestTrue(TEXT("and they think the less of us"), M.Books->With(TEXT("Vulcan")) < Was);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkReadingsReached, "Slonk.Readings.Reached", READINGS_TEST_FLAGS)
bool FSlonkReadingsReached::RunTest(const FString&)
{
	// The ship comes to five kilometres of what nobody knows, and to a few hundred metres of a probe, though it was made out on the way.
	{
		FStage M(TEXT("SlonkReadingsReached")); M.Lay(EKind::LostProbe, 4); M.Notices(); AActor* It = M.It(); M.Near(900.0); M.Hud->NavTarget = It; M.Us->ToggleAutopilot(); TestTrue(TEXT("On her way"), M.Us->AutopilotState == 2); TestTrue(TEXT("to five kilometres of it"), FMath::IsNearlyEqual(M.Us->GetAutopilotStandoff(), 5.0e5, 1.0)); M.Found.MakeOutForTest(*It); M.Hud->GetNavObjects(true);
		float T = 0.f; for (; T < 200.f && M.Us->AutopilotState != 0; T += 1.f / 24.f) { M.Frame(); } const double Off = FVector::Dist(It->GetActorLocation(), M.Us->GetActorLocation()) / 1.0e5; AddInfo(FString::Printf(TEXT("There after %.0f s, %.2f km off"), T, Off)); TestTrue(*FString::Printf(TEXT("She stops beside it (%.2f km)"), Off), M.Us->AutopilotState == 0 && Off < 0.8 && Off > 0.3);
		M.Near(900.0); M.Hud->NavTarget = It; M.Us->SetAutopilot(2, 40.0, 0.5f); M.Frame(); TestTrue(TEXT("Where somebody has said how near, that is how near"), FMath::IsNearlyEqual(M.Us->GetAutopilotStandoff(), 4.0e6, 1.0)); M.Us->SetAutopilot(0, 0.0, 0.f);
		M.Near(300.0); TestTrue(TEXT("Told to go right to it she gets there, as near as makes no odds"), M.Leg(It, 0.0, 200.f) > 0.f && FVector::Dist(It->GetActorLocation(), M.Us->GetActorLocation()) < 1.5e5);
	}
	// From the shuttle it can be seen as well as from the ship; and what has been towed somewhere goes round from there.
	{
		FStage M(TEXT("SlonkReadingsBoat")); M.Lay(EKind::Wreck, 9); M.Notices(); AActor* It = M.It(); M.Near(5000.0); M.Go(2.f); TestTrue(TEXT("From far off it is a reading"), M.One().State == EState::Noticed); AShuttlecraftPawn* Boat = M.World->SpawnActor<AShuttlecraftPawn>(It->GetActorLocation() + FVector(0.0, 0.0, 3.0e6), FRotator::ZeroRotator); M.Us->ActiveShuttle = Boat; M.Go(2.f); TestTrue(TEXT("The shuttle goes near, and it is made out"), M.One().State == EState::MadeOut); M.Us->ActiveShuttle = nullptr;
		const FVector Middle = M.By->GetActorLocation(), Towed = It->GetActorLocation() + FVector(0.0, 0.0, 8.0e7); It->SetActorLocation(Towed); const FQuat Turn(FVector::UpVector, 0.1); M.Found.TakenRound(*M.By, Turn); TestTrue(TEXT("It goes round from where it is"), It->GetActorLocation().Equals(Middle + Turn.RotateVector(Towed - Middle), 100.0));
	}
	return true;
}
}
#endif
