// Slonk - tests of what is on no chart: what there is at a star, how it comes to light, and what is done about it.
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "SlonkHelmStage.h"
#include "../AlienProbe.h"
#include "../ContactWatch.h"
#include "../Orders.h"
#include "../PlanetBody.h"
#include "../Readings.h"
#include "../ReadingsComponent.h"
#include "../ScienceLog.h"
#include "../ScienceScannerComponent.h"
#include "../SnareComponent.h"
#include "../SpaceTarget.h"
#include "../StarfleetProbe.h"
#include "../StarshipWeaponsComponent.h"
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
		void Lay(EKind Kind, int32 Seed) { FThing T = Make(Kind, Seed); T.Key = FString::Printf(TEXT("t:%d:%d"), (int32)Kind, Seed); Found.SetForTest({ T }, By); }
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
		bool Order(const TCHAR* Id, AActor* Of = nullptr) { return SlonkOrders::Give(*Us, SlonkOrders::FOrder(Id, Of)); }
		FString Why(const TCHAR* Id, AActor* Of = nullptr) { return SlonkOrders::Why(*Us, SlonkOrders::FOrder(Id, Of)); }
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
		TestTrue(TEXT("A probe"), It->IsA<AStarfleetProbe>()); TestTrue(TEXT("It is what anybody means by it"), M.Found.JustFound() == It && M.Found.ByWord(TEXT("reading")) == It && !M.Found.ByWord(TEXT("probe")));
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
		M.Order(TEXT("scan.search")); M.Go(40.f); TestTrue(TEXT("Once found, there is no more to find"), M.Logged(TEXT("nothing out here that isn't on the chart already")));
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
		FStage M(TEXT("SlonkReadingsSent")); M.Lay(EKind::LostProbe, 77); TestTrue(TEXT("Noticed"), M.Notices()); M.Near(9000.0); TestTrue(TEXT("The probe goes to it of itself"), M.Us->Snares->ProbeText() == TEXT("to reading 1")); TestTrue(TEXT("Sent"), M.Order(TEXT("probe.send"), M.It())); M.Go(20.f); TestTrue(TEXT("Made out by it"), M.One().State == EState::MadeOut); AddInfo(M.Last()); TestTrue(TEXT("Let be"), M.Order(TEXT("reading.leave"), M.It())); M.Go(0.3f); TestTrue(TEXT("It is off the list"), !M.Listed() && M.One().End == EEnd::Left);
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
	FStage M(TEXT("SlonkReadingsSaid")); AStarshipPawn& Us = *M.Us; FOrder O; for (const TCHAR* S : { TEXT("Beam it aboard"), TEXT("Let it be"), TEXT("Read it") }) { TestFalse(*FString::Printf(TEXT("With nothing listed: %s"), S), Read(Us, S, O) && O.Id.ToString().StartsWith(TEXT("reading."))); }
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
}
#endif
