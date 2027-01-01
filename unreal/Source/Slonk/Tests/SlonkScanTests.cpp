// Slonk - automation tests for scanning other ships: that they notice it and what each makes of it, the quiet look that they do not
// notice, and what a scan is worth when it comes to a fight.
#include "SlonkHelmStage.h"
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../ContactWatch.h"
#include "../CornerDisplay.h"
#include "../Orders.h"
#include "../PhaserBeam.h"
#include "../ScienceLog.h"
#include "../ScienceScannerComponent.h"
#include "../Standing.h"
#include "../StarshipWeaponsComponent.h"
#include "Engine/GameInstance.h"

#ifndef SLONK_TEST_FLAGS
#define SLONK_TEST_FLAGS (EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
#endif

namespace SlonkScans
{
	using namespace SlonkTest; using namespace SlonkOrders; using C = EStarshipClass;

	/** A ship ahead of ours, with the books of who thinks what of us, and the log, opened anew. */
	struct FScanStage : FHelmStage
	{
		UStandingSubsystem* Books = nullptr; UScienceLogSubsystem* Log = nullptr; UScienceScannerComponent& Eyes;
		explicit FScanStage(const TCHAR* Name) : FHelmStage(Name, 1.f), Eyes(*Us->Scanner)
		{
			World->bActorsInitialized = true; UGameInstance* Outer = NewObject<UGameInstance>();
			Books = NewObject<UStandingSubsystem>(Outer); Books->AddToRoot(); Books->InitForTest(8000.0); UStandingSubsystem::StandIn = Books;
			Log = NewObject<UScienceLogSubsystem>(Outer); Log->AddToRoot(); Log->InitForTest(); UScienceLogSubsystem::StandIn = Log;
		}
		~FScanStage() { UStandingSubsystem::StandIn = nullptr; UScienceLogSubsystem::StandIn = nullptr; Books->RemoveFromRoot(); Log->RemoveFromRoot(); }
		AProceduralStarship* Meet(C Class, const TCHAR* Name, double KmOff, int32 Seed = 7) { AProceduralStarship* S = Add(Class, Name, FVector(KmOff, 0.0, 0.0), Seed); S->Rebuild(); S->Health = S->MaxHealth; Hud->GetNavObjects(true); S->Tick(0.05f); return S; }
		/** Everybody goes on, and so does the scan. How long it took, or till when it was waited for. */
		float Go(float Most, bool bTillDone = true)
		{
			float T = 0.f; const bool bWas = Eyes.IsBusy();
			for (; T < Most && !(bTillDone && bWas && !Eyes.IsBusy()); T += 0.05f) { World->DeltaTimeSeconds = 0.05f; World->TimeSeconds += 0.05; ++GFrameCounter; for (AProceduralStarship* S : Ships) { if (IsValid(S) && !S->IsDying()) { S->Tick(0.05f); } } Us->Watch->TickComponent(0.05f, LEVELTICK_All, nullptr); Eyes.TickComponent(0.05f, LEVELTICK_All, nullptr); }
			return T;
		}
		/** How often somebody who is not aboard has said something to us. */
		int32 Spoken() const { int32 N = 0; for (const FBridgeLogEntry& L : Us->Systems->GetLog()) { N += L.Text.StartsWith(TEXT("\u201c")) ? 1 : 0; } return N; }
		bool Logged(const TCHAR* Text) const { return Us->Systems->GetLog().ContainsByPredicate([&](const FBridgeLogEntry& L) { return L.Text.Contains(Text); }); }
	};
}
using namespace SlonkScans;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkScanShips, "Slonk.Scan.Ships", SLONK_TEST_FLAGS)
bool FSlonkScanShips::RunTest(const FString&)
{
	// A Klingon left alone by a captain who lets well alone.
	{
		FScanStage M(TEXT("SlonkScanLeft")); AProceduralStarship* Kesh = M.Meet(C::D7, TEXT("IKS Kesh"), 100.0); M.Go(2.f, false); TestTrue(TEXT("At peace"), M.Mood(Kesh) == EMood::Calm); const float Before = M.Books->WithShip(*Kesh);
		TestTrue(TEXT("She would mind"), Kesh->Conduct->ResentsScan()); TestTrue(TEXT("The scan begins"), Give(*M.Us, FOrder(TEXT("scan.this"), Kesh))); TestTrue(TEXT("and the captain hears that she may not like it"), M.Logged(TEXT("may not like it")));
		M.Go(2.f, false); TestTrue(TEXT("She objects"), M.Mood(Kesh) == EMood::Warning && M.Spoken() == 1 && Kesh->Conduct->IsJamming() && M.Eyes.IsJammed()); TestTrue(TEXT("with her shields up"), Kesh->bShieldsUp);
		const float Half = M.Eyes.GetProgress(); M.Go(1.f, false); const float Slow = M.Eyes.GetProgress() - Half; TestTrue(*FString::Printf(TEXT("and it goes slower (%.3f in a second)"), Slow), Slow > 0.01f && Slow < 0.12f); TestTrue(TEXT("as Science says"), M.Logged(TEXT("keep our sensors out")));
		TestTrue(TEXT("Called off"), Give(*M.Us, FOrder(TEXT("scan.stop")))); M.Go(8.f, false); TestTrue(TEXT("she is content"), M.Mood(Kesh) == EMood::Calm && !Kesh->Conduct->IsJamming());
		const float After = M.Books->WithShip(*Kesh); TestTrue(*FString::Printf(TEXT("and thinks no worse of us (%.2f, %.2f)"), Before, After), After >= Before - 0.001f); TestFalse(TEXT("Nothing is known of her"), M.Eyes.HasSectorScan(Kesh));
	}
	// And by one who does not.
	{
		FScanStage M(TEXT("SlonkScanDefied")); AProceduralStarship* Kesh = M.Meet(C::D7, TEXT("IKS Kesh"), 100.0); M.Go(2.f, false); Give(*M.Us, FOrder(TEXT("scan.this"), Kesh)); const float Took = M.Go(40.f);
		AddInfo(FString::Printf(TEXT("Against her word the scan took %.1f s"), Took)); TestTrue(TEXT("There is time to think better of it"), Took > 8.f && Took < 20.f); TestTrue(TEXT("Scanned all the same"), M.Eyes.HasSectorScan(Kesh));
		TestTrue(TEXT("She has something to say of it"), M.Spoken() == 2); TestTrue(TEXT("and is not done with us"), M.Mood(Kesh) == EMood::Warning && !Kesh->Conduct->IsJamming());
		TestTrue(TEXT("She will remember it"), M.Books->GetShips().ContainsByPredicate([](const FShipMemory& X) { return X.LastDeed == (uint8)EShipDeed::Scanned && X.Regard < -0.1f; }));
		M.Go(20.f, false); TestTrue(TEXT("Left without an answer she fights for it"), M.Mood(Kesh) == EMood::Fighting);
	}
	// Who does not mind is not put out by it.
	struct FWho { C Class; const TCHAR* Name; bool bSpeaks, bActs; };
	for (const FWho& W : { FWho{ C::Excelsior, TEXT("USS Hood"), false, false }, FWho{ C::Freighter, TEXT("Long Haul"), true, false }, FWho{ C::OrionPirate, TEXT("Red Sky"), true, true }, FWho{ C::RomulanBirdOfPrey, TEXT("Vesper"), true, true } })
	{
		FScanStage M(TEXT("SlonkScanWho")); AProceduralStarship* S = M.Meet(W.Class, W.Name, 100.0); M.Go(2.f, false); TestEqual(*FString::Printf(TEXT("%s: whether she would do something about it"), W.Name), S->Conduct->ResentsScan(), W.bActs);
		Give(*M.Us, FOrder(TEXT("scan.this"), S)); M.Go(3.f, false); TestEqual(*FString::Printf(TEXT("%s: whether she speaks of it"), W.Name), M.Spoken() > 0, W.bSpeaks); TestEqual(*FString::Printf(TEXT("%s: whether she acts on it"), W.Name), M.Mood(S) != EMood::Calm, W.bActs);
		const float Took = M.Go(40.f); TestTrue(*FString::Printf(TEXT("%s is scanned in the end (%.1f s more)"), W.Name, Took), M.Eyes.HasSectorScan(S)); if (!W.bActs) { TestTrue(TEXT("with nothing held against us"), M.Mood(S) == EMood::Calm); }
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkScanQuiet, "Slonk.Scan.Quiet", SLONK_TEST_FLAGS)
bool FSlonkScanQuiet::RunTest(const FString&)
{
	FScanStage M(TEXT("SlonkScanQuiet")); AProceduralStarship* Kesh = M.Meet(C::D7, TEXT("IKS Kesh"), 100.0); M.Go(2.f, false); const FOrder Quiet(TEXT("scan.quiet"), Kesh), Plain(TEXT("scan.this"), Kesh);
	auto Listed = [&] { return About(*M.Us, Kesh).Contains(Quiet); }; TestTrue(TEXT("It is in the list of what can be ordered of her"), Listed());
	TestTrue(TEXT("It begins"), Give(*M.Us, Quiet) && M.Eyes.IsQuiet()); TestFalse(TEXT("It is not to be asked for twice"), Why(*M.Us, Quiet).IsEmpty()); TestTrue(TEXT("but all our sensors are, at any time"), Why(*M.Us, Plain).IsEmpty());
	const float Took = M.Go(60.f); TestTrue(*FString::Printf(TEXT("It takes its time (%.1f s)"), Took), Took > 15.f && Took < 30.f); M.Go(0.3f, false); TestTrue(TEXT("and she knows nothing of it"), M.Mood(Kesh) == EMood::Calm && M.Spoken() == 0);
	TestTrue(TEXT("We know who she is"), UContactWatchComponent::KnownOf(M.Us, Kesh) == EContactKnown::Name); TestFalse(TEXT("but not how she is put together"), M.Eyes.HasSectorScan(Kesh)); TestFalse(TEXT("nor the frequency of her shields"), M.Eyes.IsMatchedTo(Kesh));
	auto Facts = [&]() -> TArray<FString> { const FScanRecord* R = M.Log->GetRecords().FindByPredicate([](const FScanRecord& X) { return X.Label.Contains(TEXT("Kesh")); }); return R ? R->Facts : TArray<FString>(); };
	const TArray<FString> Few = Facts(); TestTrue(TEXT("It is in the log"), Few.Num() >= 3); TestTrue(TEXT("with what she has to fight with"), Few.ContainsByPredicate([](const FString& F) { return F.StartsWith(TEXT("Armed")); })); TestFalse(TEXT("and without who is aboard"), Few.ContainsByPredicate([](const FString& F) { return F.Contains(TEXT("aboard")); }));
	Give(*M.Us, Plain); M.Go(40.f); const TArray<FString> Many = Facts(); TestTrue(TEXT("A scan with everything tells more"), Many.Num() > Few.Num() && Many.ContainsByPredicate([](const FString& F) { return F.Contains(TEXT("aboard")); })); M.Eyes.Cancel();
	FString No; TestTrue(TEXT("Looked at quietly after that"), M.Eyes.BeginScan(Kesh, Kesh->GetDisplayName(), No, true)); M.Go(60.f); TestEqual(TEXT("nothing of it is forgotten"), Facts().Num(), Many.Num());
	// From near by she would notice, and a scan that comes to be from near by is given up.
	{
		FScanStage N(TEXT("SlonkScanNear")); AProceduralStarship* Near = N.Meet(C::D7, TEXT("IKS Kesh"), 20.0), *Hood = N.Meet(C::Excelsior, TEXT("USS Hood"), 60.0, 9); N.Go(1.f, false); TestTrue(TEXT("Not from so near"), Why(*N.Us, FOrder(TEXT("scan.quiet"), Near)).Contains(TEXT("notice"))); TestFalse(TEXT("It is not done either"), Give(*N.Us, FOrder(TEXT("scan.quiet"), Near)) || N.Eyes.IsBusy());
		TestTrue(TEXT("The other, further off"), Give(*N.Us, FOrder(TEXT("scan.quiet"), Hood))); Hood->SetActorLocation(FVector(1.5e6, 0.0, 0.0)); N.Go(1.f, false); TestFalse(TEXT("is let go when she comes too near"), N.Eyes.IsBusy());
	}
	// To aim at a part of her takes all our sensors, whatever they are at.
	{
		FScanStage N(TEXT("SlonkScanAim")); AProceduralStarship* S = N.Meet(C::D7, TEXT("IKS Kesh"), 60.0); N.Go(1.f, false); Give(*N.Us, FOrder(TEXT("scan.quiet"), S)); N.Us->Weapons->SetLockedTarget(S); FOrder O; TestTrue(TEXT("Her port engine"), Read(*N.Us, TEXT("Target her port engine"), O) && Give(*N.Us, O)); TestTrue(TEXT("They are turned on her at once"), N.Eyes.IsBusy() && !N.Eyes.IsQuiet());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkScanMatched, "Slonk.Scan.Matched", SLONK_TEST_FLAGS)
bool FSlonkScanMatched::RunTest(const FString&)
{
	// What a beam of ours takes from her shields, and from what is behind them, with and without the frequency.
	FScanStage M(TEXT("SlonkScanMatched")); AProceduralStarship* Kesh = M.Meet(C::D7, TEXT("IKS Kesh"), 30.0); UScienceScannerComponent& Eyes = M.Eyes; M.Hit(Kesh, 1.f); M.Go(1.f, false); TestTrue(TEXT("She is at us"), UShipConductComponent::IsAtUs(*Kesh) && Kesh->bShieldsUp);
	auto Takes = [&](float Damage, AActor* By) { const float S = Kesh->Shields, H = Kesh->Health; Kesh->TakeHit(Damage, FDamageEvent(), By); return FVector2D(S - Kesh->Shields, H - Kesh->Health); };
	const FVector2D Plain = Takes(10.f, M.Us); TestTrue(TEXT("As it is"), FMath::IsNearlyEqual(Plain.X, 10.0, 0.01) && Plain.Y == 0.0);
	TestTrue(TEXT("In a fight she is scanned as quickly as ever"), Give(*M.Us, FOrder(TEXT("scan.this"), Kesh))); const float Took = M.Go(20.f); TestTrue(*FString::Printf(TEXT("in %.1f s"), Took), Took < 6.f); TestTrue(TEXT("Her shields are known, and the captain hears so"), Eyes.IsMatchedTo(Kesh) && M.Logged(TEXT("frequency of her shields")));
	Kesh->Shields = Kesh->MaxShields; Kesh->bShieldsUp = true; M.Go(5.f, false); TestTrue(TEXT("It keeps till it is used"), Eyes.GetMatchedFor() == UScienceScannerComponent::EdgeSeconds);
	const FVector2D Sharp = Takes(10.f, M.Us); TestTrue(*FString::Printf(TEXT("More from her shields (%.1f), and nothing from her hull"), Sharp.X), FMath::IsNearlyEqual(Sharp.X, 10.0 * UScienceScannerComponent::Edge, 0.01) && Sharp.Y == 0.0);
	AProceduralStarship* Hood = M.Meet(C::Excelsior, TEXT("USS Hood"), 50.0, 9); TestTrue(TEXT("Nobody else has the good of it"), FMath::IsNearlyEqual(Takes(10.f, Hood).X, 10.0, 0.01));
	Kesh->Shields = 5.f; const FVector2D Through = Takes(20.f, M.Us); TestTrue(TEXT("What is over goes through as it would have"), Kesh->Shields == 0.f && FMath::IsNearlyEqual(Through.Y, 15.0, 0.01));
	Kesh->Shields = Kesh->MaxShields; M.Go(UScienceScannerComponent::EdgeSeconds + 1.f, false); TestFalse(TEXT("She finds out in the end"), Eyes.IsMatchedTo(Kesh)); TestTrue(TEXT("and Science says so"), M.Logged(TEXT("changed the frequency"))); TestTrue(TEXT("It is as it was"), FMath::IsNearlyEqual(Takes(10.f, M.Us).X, 10.0, 0.01)); TestTrue(TEXT("and can be had again"), Why(*M.Us, FOrder(TEXT("scan.this"), Kesh)).IsEmpty());
	// The corner has it: nothing to be done while it holds, a button for it when it does not.
	{
		auto Cell = [&](const TCHAR* Text) { FCornerReadout R; SlonkCorner::Draw(*M.Us, ECornerTab::Tactical, R); const FCornerCell* X = R.Things.FindByPredicate([Text](const FCornerCell& Y) { return Y.Text == Text; }); return X ? *X : FCornerCell(); };
		M.Us->Weapons->SetLockedTarget(Kesh); M.Hit(Kesh, 1.f); const FCornerCell Ask = Cell(TEXT("Match")); TestTrue(TEXT("A button to match them again"), Ask.Order == FOrder(TEXT("scan.this"), Kesh) && !Ask.bDull); Give(*M.Us, Ask.Order); TestTrue(TEXT("It shows how far it is"), Cell(TEXT("Scan")).Bar >= 0.f); M.Go(20.f);
		TestTrue(TEXT("and it goes when they are"), Cell(TEXT("Match")).Order.Id.IsNone() && Cell(TEXT("Aim")).Value == TEXT("Center mass"));
	}
	// One who is not ahead of us is scanned when she is, and the captain hears that.
	Kesh->SetActorLocation(FVector(-3.0e6, 0.0, 0.0)); Give(*M.Us, FOrder(TEXT("scan.this"), Kesh)); TestTrue(TEXT("Behind us"), M.Logged(TEXT("has to be ahead of us")) && M.Eyes.IsBusy()); M.Go(1.f, false); TestEqual(TEXT("nothing is seen of her"), M.Eyes.GetProgress(), 0.f); M.Eyes.Cancel(); Kesh->SetActorLocation(FVector(3.0e6, 0.0, 0.0));
	// By the beam itself, with its source.
	FHitResult Hit; Hit.ImpactPoint = Kesh->GetActorLocation(); Kesh->Shields = Kesh->MaxShields; FString No; Eyes.BeginScan(Kesh, Kesh->GetDisplayName(), No); M.Go(20.f); Kesh->Shields = Kesh->MaxShields; Kesh->bShieldsUp = true;
	if (APhaserBeam* Beam = M.World->SpawnActor<APhaserBeam>()) { Beam->ApplyHit(Kesh, 10.f, FVector::ForwardVector, Hit, M.Captain, M.Us); } TestTrue(*FString::Printf(TEXT("A beam fired has the good of it (%.1f)"), Kesh->MaxShields - Kesh->Shields), FMath::IsNearlyEqual(Kesh->MaxShields - Kesh->Shields, 10.f * UScienceScannerComponent::Edge, 0.05f));
	return true;
}
#endif
