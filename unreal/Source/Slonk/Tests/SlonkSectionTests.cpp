// Slonk tests - a part of a ship by what it is called: which it is, how it is asked for, and what is done when she has not been scanned.
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "SlonkHelmStage.h"
#include "../ContactWatch.h"
#include "../CornerDisplay.h"
#include "../FleetCompany.h"
#include "../Orders.h"
#include "../PhaserBeam.h"
#include "../ScienceScannerComponent.h"
#include "../SectorNames.h"
#include "../SpaceTarget.h"
#include "../StarshipHUD.h"
#include "../StarshipWeaponsComponent.h"
#include "Components/DynamicMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "EngineUtils.h"

using namespace SlonkOrders;

// (The names are taken in here and in each test, and not for the whole file: stations have layouts as well.)
namespace SlonkSectionHelpers
{
	using namespace SlonkSectors;
	static FSector Site(const TCHAR* Id, ESystem System, const FVector& At, float Integrity = 1.f) { FSector S; S.Id = Id; S.System = System; S.Aim = At; S.Radius = 100.0; S.Integrity = Integrity; return S; }
	/** What was last said on the bridge. */
	static FString Last(const AStarshipPawn& Us) { const auto& Log = Us.Systems->GetLog(); return Log.Num() > 0 ? Log.Last().Text : FString(); }
	static bool Heard(const AStarshipPawn& Us, const TCHAR* Part) { return Us.Systems->GetLog().ContainsByPredicate([Part](const FBridgeLogEntry& L) { return L.Text.Contains(Part); }); }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkSectionPickTest, "Slonk.Orders.SectionPick", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FSlonkSectionPickTest::RunTest(const FString&)
{
	using namespace SlonkSectionHelpers;
	FLayout Ship; Ship.Sites = { Site(TEXT("Port drive"), ESystem::Drive, { -500.0, -400.0, 0.0 }), Site(TEXT("Stbd drive"), ESystem::Drive, { -500.0, 400.0, 0.0 }), Site(TEXT("Fore tube"), ESystem::Launcher, { 900.0, 0.0, -40.0 }),
		Site(TEXT("Shield grid"), ESystem::Shields, { 100.0, 0.0, 200.0 }), Site(TEXT("Port bank"), ESystem::Beam, { 300.0, -250.0, 0.0 }), Site(TEXT("Stbd bank"), ESystem::Beam, { 300.0, 250.0, 0.0 }) };
	const FVector Port(0.0, -1.0e5, 0.0), Starboard(0.0, 1.0e5, 0.0), Ahead(1.0e5, 0.0, 0.0); FString No;
	TestEqual(TEXT("Her engines are the one on our side"), FindPart(Ship, EPart::Engines, EWhere::Anywhere, Port), 1); TestEqual(TEXT("whichever that is"), FindPart(Ship, EPart::Engines, EWhere::Anywhere, Starboard), 2);
	TestEqual(TEXT("One that was named is that one, however far round"), FindPart(Ship, EPart::Engines, EWhere::Starboard, Port), 2); TestEqual(TEXT("The banks as well"), FindPart(Ship, EPart::Banks, EWhere::Anywhere, Starboard), 6);
	TestEqual(TEXT("From ahead of her the nearest of her weapons is the tube"), FindPart(Ship, EPart::Weapons, EWhere::Anywhere, Ahead), 3); TestEqual(TEXT("and abeam a bank"), FindPart(Ship, EPart::Weapons, EWhere::Anywhere, Port), 5);
	TestEqual(TEXT("There is one grid, wherever it is looked for"), FindPart(Ship, EPart::Shields, EWhere::Port, Port), 4); TestEqual(TEXT("A tube forward"), FindPart(Ship, EPart::Tubes, EWhere::Fore, Port), 3);
	TestEqual(TEXT("and none aft"), FindPart(Ship, EPart::Tubes, EWhere::Aft, Port, &No), 0); TestEqual(TEXT("which is said"), No, FString(TEXT("She has no aft torpedo tube, Captain.")));
	// What is out is passed over, and what has no power left before what has.
	Ship.Sites[0].Integrity = 0.1f; TestEqual(TEXT("With that one out, the other"), FindPart(Ship, EPart::Engines, EWhere::Anywhere, Port), 2);
	TestEqual(TEXT("Named, it is out"), FindPart(Ship, EPart::Engines, EWhere::Port, Port, &No), 0); TestEqual(TEXT("as is said"), No, FString(TEXT("Her port engine is out already, Captain.")));
	Ship.Sites[1].Integrity = 0.f; FindPart(Ship, EPart::Engines, EWhere::Anywhere, Port, &No); TestEqual(TEXT("Both of them"), No, FString(TEXT("Her engines are out already, Captain.")));
	Ship.Sites[4].Supply = 0.f; TestEqual(TEXT("A bank with no feed is left for one that has"), FindPart(Ship, EPart::Banks, EWhere::Anywhere, Port), 6); TestEqual(TEXT("unless it was asked for"), FindPart(Ship, EPart::Banks, EWhere::Port, Port), 5);
	const FLayout None; TestEqual(TEXT("Of nothing, nothing"), FindPart(None, EPart::Weapons, EWhere::Anywhere, Port, &No), 0); TestEqual(TEXT("and it is said"), No, FString(TEXT("She has no weapons, Captain.")));
	TestEqual(TEXT("In whole words"), SaySector(Ship.Sites[1]), FString(TEXT("starboard drive")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkSectionWordsTest, "Slonk.Orders.SectionWords", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FSlonkSectionWordsTest::RunTest(const FString&)
{
	using namespace SlonkSectionHelpers;
	SlonkTest::FHelmStage M(TEXT("SlonkSectionWords")); AStarshipPawn& Us = *M.Us;
	AActor* Hood = M.Add(EStarshipClass::Excelsior, TEXT("USS Hood"), FVector(0.0, 20.0, 0.0)); AActor* Foe = M.Add(EStarshipClass::Ktinga, TEXT("IKS Korrath"), FVector(30.0, 0.0, 0.0)); Us.Weapons->SetLockedTarget(Foe);
	// (Whose she is can be said when she has been made out, and not before.)
	TestTrue(TEXT("Nobody knows yet that she is a Klingon"), Whom(Us, TEXT("the Klingon")) == nullptr); Us.Watch->NoteScan(Foe); for (int32 i = 0; i < 40; ++i) { Us.Watch->TickComponent(0.1f, LEVELTICK_All, nullptr); } TestTrue(TEXT("Now they do"), Whom(Us, TEXT("the Klingon")) == Foe && Whom(Us, TEXT("the Klingon ship")) == Foe && Whom(Us, TEXT("the Romulan")) == nullptr);
	struct FCase { const TCHAR* Said; const TCHAR* Id; EPart Part; EWhere Where; AActor* Of; };
	const FCase All[] = {
		{ TEXT("Target her port nacelle"), TEXT("target.part"), EPart::Engines, EWhere::Port, Foe }, { TEXT("target the starboard engine"), TEXT("target.part"), EPart::Engines, EWhere::Starboard, Foe }, { TEXT("Target their engines."), TEXT("target.part"), EPart::Engines, EWhere::Anywhere, Foe },
		{ TEXT("target her weapons"), TEXT("target.part"), EPart::Weapons, EWhere::Anywhere, Foe }, { TEXT("target their weapons systems"), TEXT("target.part"), EPart::Weapons, EWhere::Anywhere, Foe }, { TEXT("Aim for her shield generators"), TEXT("target.part"), EPart::Shields, EWhere::Anywhere, Foe },
		{ TEXT("Lock phasers on that ship's torpedo tubes"), TEXT("target.part"), EPart::Tubes, EWhere::Anywhere, Foe }, { TEXT("Lock phasers on the enemy's torpedo tubes"), TEXT("target.part"), EPart::Tubes, EWhere::Anywhere, Foe }, { TEXT("lock on to her port disruptors"), TEXT("target.part"), EPart::Banks, EWhere::Port, Foe }, { TEXT("Target the Klingon's warp drive"), TEXT("target.part"), EPart::Engines, EWhere::Anywhere, Foe },
		{ TEXT("Target the Hood's port nacelle"), TEXT("target.part"), EPart::Engines, EWhere::Port, Hood }, { TEXT("target the hoods phasers"), TEXT("target.part"), EPart::Banks, EWhere::Anywhere, Hood }, { TEXT("target the starboard nacelle of the Hood"), TEXT("target.part"), EPart::Engines, EWhere::Starboard, Hood }, { TEXT("target the forward launcher"), TEXT("target.part"), EPart::Tubes, EWhere::Fore, Foe },
		{ TEXT("Fire on her port nacelle"), TEXT("weapons.phasers"), EPart::Engines, EWhere::Port, Foe }, { TEXT("fire phasers at her engines"), TEXT("weapons.phasers"), EPart::Engines, EWhere::Anywhere, Foe }, { TEXT("Concentrate your fire on the port engine"), TEXT("weapons.phasers"), EPart::Engines, EWhere::Port, nullptr }, { TEXT("Take out her weapons!"), TEXT("weapons.phasers"), EPart::Weapons, EWhere::Anywhere, Foe },
		{ TEXT("knock her shields out"), TEXT("weapons.phasers"), EPart::Shields, EWhere::Anywhere, Foe }, { TEXT("Disable their engines"), TEXT("weapons.phasers"), EPart::Engines, EWhere::Anywhere, Foe }, { TEXT("Fire a torpedo at her port engine"), TEXT("weapons.torpedo"), EPart::Engines, EWhere::Port, Foe }, { TEXT("put a photon torpedo into her engines"), TEXT("weapons.torpedo"), EPart::Engines, EWhere::Anywhere, Foe } };
	for (const FCase& C : All)
	{
		FOrder O; const bool bRead = Read(Us, C.Said, O);
		TestTrue(*FString::Printf(TEXT("\"%s\" is %s, of part %d there %d (%s %.0f %.0f)"), C.Said, C.Id, (int32)C.Part + 1, (int32)C.Where, *O.Id.ToString(), O.A, O.B), bRead && O.Is(C.Id) && O.A == (int32)C.Part + 1 && O.B == (int32)C.Where && O.Of == C.Of);
	}
	// "The enemy's" while we are locked on a friend is not hers.
	{ FOrder O; Us.Weapons->SetLockedTarget(Hood); TestFalse(TEXT("The Hood is no enemy"), Read(Us, TEXT("Fire on the enemy's engines"), O) && O.Of == Hood); Us.Weapons->SetLockedTarget(Foe); }
	// Two in one breath: what was aimed at is what is fired at.
	TArray<FOrder> Two; auto Reads = [&](const TCHAR* Said) { Two.Reset(); return ReadAll(Us, Said, Two); };
	TestTrue(TEXT("Aim, and fire at that"), Reads(TEXT("Target her port nacelle and fire!")) && Two.Num() == 2 && Two[1].Is(TEXT("weapons.phasers")) && Two[1].A == 1.0 && Two[1].B == 1.0 && Two[1].Of == Foe);
	TestTrue(TEXT("Both, at the same"), Reads(TEXT("Fire phasers and torpedoes at her engines")) && Two.Num() == 2 && Two[0].A == 1.0 && Two[1].A == 1.0 && Two[1].Is(TEXT("weapons.torpedo"))); TestTrue(TEXT("whichever is first"), Reads(TEXT("Fire phasers at her engines and torpedoes")) && Two.Num() == 2 && Two[0].A == 1.0 && Two[1].A == 1.0);
	TestTrue(TEXT("Locked on, her engines, fire"), Reads(TEXT("Lock on to the Hood, target her engines, fire")) && Two.Num() == 3 && Two[1].Of == Hood && Two[2].Of == Hood && Two[2].A == 1.0); TestTrue(TEXT("Another ship after that is the whole of her"), Reads(TEXT("Target her engines, then lock on to the Hood and fire")) && Two.Num() == 3 && Two[2].Of == Hood && Two[2].A == 0.0);
	// And what is something else, or nothing.
	const struct { const TCHAR* Said; const TCHAR* Id; } Still[] = { { TEXT("Target the Hood"), TEXT("target.this") }, { TEXT("target her"), TEXT("target.this") }, { TEXT("Fire on her"), TEXT("weapons.phasers") }, { TEXT("target sector three"), TEXT("target.sector") }, { TEXT("target center mass"), TEXT("target.sector") }, { TEXT("Don't fire on her engines"), TEXT("weapons.cease") }, { TEXT("lock phasers"), TEXT("target.nearest") }, { TEXT("full power to weapons"), TEXT("power.to") } };
	for (const auto& [Said, Id] : Still)
	{
		FOrder O; const bool bRead = Read(Us, Said, O); TestTrue(*FString::Printf(TEXT("\"%s\" is %s still (%s %.0f)"), Said, Id, *O.Id.ToString(), O.A), bRead && O.Is(Id) && (O.A == 0.0 || !O.Id.ToString().StartsWith(TEXT("weapons."))));
	}
	// A comma or an "and" between: it is of something else. And what is ours, or comes at us, is no part of hers.
	auto Is = [&](const TCHAR* Said, std::initializer_list<const TCHAR*> Ids) { Two.Reset(); const bool bRead = ReadAll(Us, Said, Two); FString Got; bool bSame = bRead && Two.Num() == (int32)Ids.size(); int32 i = 0; for (const FOrder& O : Two) { Got += O.Id.ToString() + FString::Printf(TEXT(":%.0f "), O.A); bSame = bSame && O.Is(Ids.begin()[i++]) && (O.A == 0.0 || O.Is(TEXT("power.to"))); } TestTrue(*FString::Printf(TEXT("\"%s\" has no part of her in it (%s)"), Said, *Got), bSame); };
	Is(TEXT("Fire on her and lower the shields"), { TEXT("weapons.phasers"), TEXT("shields.down") }); Is(TEXT("Target the Hood, and lower our shields"), { TEXT("target.this"), TEXT("shields.down") }); Is(TEXT("Fire phasers at her and torpedoes"), { TEXT("weapons.phasers"), TEXT("weapons.torpedo") });
	Is(TEXT("Fire torpedoes at the Hood and phasers"), { TEXT("weapons.torpedo"), TEXT("weapons.phasers") }); Is(TEXT("Fire on her, weapons!"), { TEXT("weapons.phasers") }); Is(TEXT("Lock on the Hood, weapons"), { TEXT("target.this") });
	for (const TCHAR* Not : { TEXT("Disable our ship's weapons"), TEXT("Disable the ship's weapons"), TEXT("Disable this ship's weapons"), TEXT("Fire at the enemy torpedoes!"), TEXT("Take our ship's shields out"), TEXT("Put torpedoes in the ship's torpedo tubes"), TEXT("Target our engines"), TEXT("Target our port nacelle"), TEXT("Fire on our ship"), TEXT("Fire at the torpedoes!"), TEXT("Shoot at the torpedoes"), TEXT("Fire phasers at the torpedoes"), TEXT("Set a course for Klingon") }) { Two.Reset(); TestFalse(*FString::Printf(TEXT("\"%s\" is no order"), Not), ReadAll(Us, Not, Two)); }
	TestTrue(TEXT("Her torpedoes are a part of her"), Reads(TEXT("Take out her torpedoes")) && Two.Num() == 1 && Two[0].A == 3.0);
	// What was aimed at is what is fired at, however it is said; till something else is aimed at.
	TestTrue(TEXT("Her engines, and fire on her"), Reads(TEXT("Target the Hood's engines and fire on her")) && Two.Num() == 2 && Two[1].Of == Hood && Two[1].A == 1.0); TestTrue(TEXT("Somebody else is the whole of her"), Reads(TEXT("Target the Hood's engines. Fire on the Klingon")) && Two.Num() == 2 && Two[1].Of == Foe && Two[1].A == 0.0);
	TestTrue(TEXT("Then a sector"), Reads(TEXT("Target her engines, target sector three, fire")) && Two.Num() == 3 && Two[2].Of == Foe && Two[2].A == 0.0); TestTrue(TEXT("or the middle"), Reads(TEXT("Target her engines. Target center mass and fire")) && Two.Num() == 3 && Two[2].A == 0.0);
	TestTrue(TEXT("At two parts of her the torpedo goes first"), Reads(TEXT("Fire phasers at her engines and torpedoes at her shields")) && Two.Num() == 2 && Two[0].Is(TEXT("weapons.torpedo")) && Two[0].A == 4.0 && Two[1].Is(TEXT("weapons.phasers")) && Two[1].A == 1.0);
	// "Her", once the next one is locked on, is that one.
	AActor* Near = M.Add(EStarshipClass::Miranda, TEXT("Long Haul"), FVector(5.0, 5.0, 0.0)); TestTrue(TEXT("Who is next"), Us.Weapons->Nearest() == Near && Us.Weapons->NextAfter(Foe) != Foe && Us.Weapons->NextAfter(Foe) != nullptr);
	TestTrue(TEXT("The nearest, and her engines"), Reads(TEXT("Lock on the nearest ship and fire at her engines")) && Two.Num() == 2 && Two[1].Of == Near && Two[1].A == 1.0); TestTrue(TEXT("The next, and her engines"), Reads(TEXT("Next target. Target her engines.")) && Two.Num() == 2 && Two[1].Of == Us.Weapons->NextAfter(Foe));
	TestTrue(TEXT("and to fire on her"), Reads(TEXT("Next target and fire on her")) && Two.Num() == 2 && Two[1].Of == Us.Weapons->NextAfter(Foe) && Two[1].A == 0.0); TestTrue(TEXT("The one after the next"), Reads(TEXT("Next target, next target, fire")) && Two.Num() == 3 && Two[2].Of == Us.Weapons->NextAfter(Us.Weapons->NextAfter(Foe)));
	// To fire on a ship is to lock on to her, and what comes after is said of that.
	TestTrue(TEXT("The one after her"), Reads(TEXT("Fire on the Hood. Next target. Fire.")) && Two.Num() == 3 && Two[0].Of == Hood && Two[2].Of == Us.Weapons->NextAfter(Hood)); TestTrue(TEXT("A torpedo as well"), Reads(TEXT("Target the Hood. Fire on the Klingon. Fire torpedoes.")) && Two.Num() == 3 && Two[2].Of == Foe);
	TestTrue(TEXT("and at the same part of her"), Reads(TEXT("Fire phasers at her engines and fire torpedoes")) && Two.Num() == 2 && Two[1].Of == Foe && Two[1].A == 1.0); TestTrue(TEXT("but of nobody else"), Reads(TEXT("Fire on her engines. Fire torpedoes at the Hood")) && Two.Num() == 2 && Two[1].Of == Hood && Two[1].A == 0.0);
	TestTrue(TEXT("Who is next is settled when it is said"), Reads(TEXT("Fire torpedoes at the Hood. Next target. Fire.")) && Two[1].Of == Us.Weapons->NextAfter(Hood) && Two[2].Of == Two[1].Of); TestTrue(TEXT("and by itself when it is done"), Reads(TEXT("Next target")) && !Two[0].Of.IsValid());
	Us.Weapons->SetLockedTarget(Foe); AActor* const Then = Us.Weapons->NextAfter(Hood); TestTrue(TEXT("It is that one who is locked on to"), Give(Us, FOrder(TEXT("target.next"), Then)) && Us.Weapons->LockedTarget == Then); Us.Weapons->SetLockedTarget(Foe);
	// "Lock phasers" is on whom we have. The nearest is somebody else here.
	const struct { const TCHAR* Said; AActor* At; double Part; } Bare[] = { { TEXT("Target the Hood. Lock weapons. Fire!"), Hood, 0.0 }, { TEXT("Lock phasers and fire on her"), Foe, 0.0 }, { TEXT("Target the Klingon, lock phasers and fire"), Foe, 0.0 }, { TEXT("Target her engines, lock phasers, fire"), Foe, 1.0 } };
	for (const auto& X : Bare) { TestTrue(X.Said, Reads(X.Said) && Two.Last().Is(TEXT("weapons.phasers")) && Two.Last().Of == X.At && Two.Last().A == X.Part); }
	TestTrue(TEXT("and it stays so"), Hear(Us, TEXT("Lock phasers")) && Us.Weapons->LockedTarget == Foe); TestTrue(TEXT("\"Lock phasers. Fire.\""), Reads(TEXT("Lock phasers. Fire.")) && Two.Num() == 2 && (!Two[1].Of.IsValid() || Two[1].Of == Foe));
	Us.Weapons->ClearTarget(); TestTrue(TEXT("Of nobody it is the nearest"), Reads(TEXT("Lock phasers. Fire.")) && Two[1].Of == Near && Hear(Us, TEXT("Lock phasers")) && Us.Weapons->LockedTarget == Near); Us.Weapons->SetLockedTarget(Foe); TestTrue(TEXT("and said outright it is always"), Reads(TEXT("Lock on the nearest ship and fire")) && Two.Last().Of == Near);
	// A ship that comes to fly with us while we are locked on to her is nobody to fire at. Then it is the nearest that is not ours.
	{
		AProceduralStarship* With = M.Add(EStarshipClass::Excelsior, TEXT("USS Yorktown"), FVector(6.0, -6.0, 0.0)); Us.Weapons->SetLockedTarget(With);
		TestTrue(TEXT("Hers till she comes with us"), Reads(TEXT("Lock phasers. Fire.")) && (!Two[1].Of.IsValid() || Two[1].Of == With) && Hear(Us, TEXT("Lock phasers")) && Us.Weapons->LockedTarget == With);
		if (TestTrue(TEXT("She comes with us"), Us.Company->Ask(*With) && UFleetCompanyComponent::SideOf(&Us).Contains(With))) { TestTrue(TEXT("and is not fired at"), Reads(TEXT("Lock phasers. Fire.")) && Two[1].Of == Near && Hear(Us, TEXT("Lock phasers")) && Us.Weapons->LockedTarget == Near); }
		With->Destroy(); Us.Weapons->SetLockedTarget(Foe);
	}
	TestTrue(TEXT("Her torpedoes, the other way round"), Reads(TEXT("Target the torpedoes of the Hood")) && Two[0].Of == Hood && Two[0].A == 3.0); TestTrue(TEXT("A Klingon ship"), Reads(TEXT("Fire on Klingon ship")) && Two[0].Of == Foe);
	// (Said without "her" it may be meant for our own; and nobody shoots at a ship's part for a question.)
	for (const TCHAR* Not : { TEXT("take out the engines"), TEXT("disable shields"), TEXT("destroy the phasers"), TEXT("Are her engines out?"), TEXT("her port nacelle"), TEXT("target her port"), TEXT("target the Nimrod's engines"), TEXT("do not target her engines") }) { Two.Reset(); TestFalse(*FString::Printf(TEXT("\"%s\" is no order"), Not), ReadAll(Us, Not, Two)); }
	FString Answer; ReadAll(Us, TEXT("target the Nimrod's engines"), Two, &Answer); TestTrue(TEXT("Whom we do not know we say so of"), Answer.Contains(TEXT("Nimrod")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkSectionAimTest, "Slonk.Orders.SectionAim", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FSlonkSectionAimTest::RunTest(const FString&)
{
	using namespace SlonkSectionHelpers;
	SlonkTest::FHelmStage M(TEXT("SlonkSectionAim")); AStarshipPawn& Us = *M.Us; UStarshipWeaponsComponent& Arms = *Us.Weapons; UScienceScannerComponent& Eyes = *Us.Scanner;
	AProceduralStarship* Foe = M.Add(EStarshipClass::Ktinga, TEXT("Klingon"), FVector(6.0, 0.0, 0.0)); AProceduralStarship* Other = M.Add(EStarshipClass::Miranda, TEXT("Long Haul"), FVector(8.0, 2.0, 0.0));
	for (AProceduralStarship* S : { Foe, Other }) { S->Hull->bUseAsyncCooking = false; S->Rebuild(); S->Health = S->MaxHealth; }
	auto Goes = [&](float Dt) { Eyes.TickComponent(Dt, LEVELTICK_All, nullptr); Arms.TickComponent(0.05f, LEVELTICK_All, nullptr); };
	auto Id = [&]() { const int32 n = Arms.SectorNumber(); return n > 0 ? Cast<ASpaceVessel>(Arms.LockedTarget)->Sectors.Sites[n - 1].Id.ToString() : FString(); };

	TestFalse(TEXT("With nothing locked there is nothing to fire at"), Hear(Us, TEXT("Fire on her engines")));
	// Not scanned yet: she is scanned, and aimed at when that is done. Nothing is fired in the meantime, nor afterwards by itself.
	Arms.SetLockedTarget(Foe); TestFalse(TEXT("Not a shot at what cannot be seen"), Hear(Us, TEXT("Fire on her port nacelle")));
	TestTrue(TEXT("She is being scanned for it"), Eyes.IsBusy() && Eyes.GetTarget() == Foe && Arms.IsToAim() && !Arms.IsFiringPhasers()); TestTrue(*FString::Printf(TEXT("and it is said (%s)"), *Last(Us)), Last(Us).Contains(TEXT("Scanning her first")) && Last(Us).Contains(TEXT("port engine")) && Last(Us).Contains(TEXT("Holding fire")));
	TestEqual(TEXT("It stands on the display"), Arms.AimText(), FString(TEXT("port engine, once scanned"))); Goes(0.05f); TestTrue(TEXT("It takes its time"), Arms.IsToAim());
	Goes(300.f); TestEqual(TEXT("Then it is aimed at"), Id(), FString(TEXT("Port drive"))); TestTrue(TEXT("and it is said"), Heard(Us, TEXT("Scan complete. Aiming at her port drive"))); TestFalse(TEXT("and not fired at"), Arms.IsFiringPhasers());
	TestTrue(TEXT("Told again, we fire"), Hear(Us, TEXT("Fire phasers"))); TestTrue(TEXT("at that"), Arms.IsFiringPhasers() && Id() == TEXT("Port drive")); Arms.StopPhasers();
	// A burst goes on for no part that has yet to be found, nor on to another ship.
	Us.Weapons->SetLockedTarget(Other); TestTrue(TEXT("Fire on her"), Hear(Us, TEXT("Fire phasers")) && Arms.IsFiringPhasers()); Hear(Us, TEXT("Fire on her port nacelle")); TestTrue(TEXT("Held is held"), Last(Us).Contains(TEXT("Holding fire")) && !Arms.IsFiringPhasers()); Eyes.Cancel();
	Hear(Us, TEXT("Fire phasers")); TestTrue(TEXT("Again"), Arms.IsFiringPhasers()); Arms.SetLockedTarget(Foe); TestTrue(TEXT("It was not meant for the next one, and is finished on her"), Arms.IsFiringPhasers() && Arms.PhaserTarget() == Other && Arms.LockedTarget == Foe);
	// (A bank that looks ahead: the ship of this stage has been fitted with none.)
	FPhaserBank Bank; Bank.Offset = FVector(20000.0, 0.0, 0.0); Bank.Normal = FVector::ForwardVector; Arms.PhaserBanks = { Bank };
	auto Fires = [&](float For) { for (float T = 0.f; T < For; T += 0.05f) { Arms.TickComponent(0.05f, LEVELTICK_All, nullptr); } };
	auto BeamsOn = [&](const AActor* At) { int32 n = 0; for (TActorIterator<APhaserBeam> It(M.World); It; ++It) { if (It->GetOwner() != &Us || It->IsHidden()) { continue; } if (FVector::DotProduct(It->Beam->GetUpVector(), (At->GetActorLocation() - It->GetActorLocation()).GetSafeNormal()) < 0.999) { return false; } ++n; } return n > 0; };
	Fires(1.f); TestTrue(TEXT("The beams are on her, not on him"), Arms.IsFiringPhasers() && BeamsOn(Other) && !BeamsOn(Foe));
	Fires(2.5f); TestTrue(TEXT("and then it is over"), !Arms.IsFiringPhasers() && Arms.PhaserTarget() == Foe);
	// A part of the second that has yet to be scanned holds the fire on her, and not on the first; and one that is lost takes none of it along.
	Hear(Us, TEXT("Fire phasers")); Arms.SetLockedTarget(Other); Hear(Us, TEXT("Fire torpedoes at her weapons")); TestTrue(TEXT("Held for her, and he is fired on still"), Arms.IsToAim() && Arms.IsFiringPhasers() && Arms.PhaserTarget() == Foe); Eyes.Cancel();
	Other->Tags.Remove(ASpaceTarget::TargetableTag); Fires(0.2f); TestTrue(TEXT("Without her as well"), !Arms.LockedTarget && Arms.IsFiringPhasers() && BeamsOn(Foe)); Other->Tags.Add(ASpaceTarget::TargetableTag); Arms.SetLockedTarget(Other);
	Hear(Us, TEXT("Fire phasers")); TestTrue(TEXT("Told to, they shift, and say so"), Last(Us).Contains(TEXT("Shifting phasers")) && Arms.PhaserTarget() == Other);
	Hear(Us, TEXT("Fire phasers")); TestEqual(TEXT("and only then"), Last(Us), FString(TEXT("Firing phasers."))); Arms.ClearTarget(); TestFalse(TEXT("With the lock given up it is over at once"), Arms.IsFiringPhasers()); Arms.SetLockedTarget(Foe);
	// Known now, it is done at once.
	TestTrue(TEXT("The other one"), Hear(Us, TEXT("Target her starboard nacelle"))); TestEqual(TEXT("at once"), Id(), FString(TEXT("Stbd drive"))); TestEqual(TEXT("and said so"), Last(Us), FString(TEXT("Aiming at her starboard drive.")));
	TestTrue(TEXT("By number it is what it always was"), Give(Us, FOrder(TEXT("target.sector"), Foe, 1))); TestEqual(TEXT("said in words"), Last(Us), FString(TEXT("Aiming at her port drive."))); TestTrue(TEXT("The middle of her"), Hear(Us, TEXT("Target center mass")) && Arms.SectorNumber() == 0);
	// "Her engines": one, then the other, and then we hear that it is done.
	Us.SetActorLocation(FVector(6.0e5, -3.0e5, 0.0)); TestTrue(TEXT("Her engines"), Hear(Us, TEXT("Target her engines"))); TestEqual(TEXT("The one that is on our side"), Id(), FString(TEXT("Port drive")));
	auto Out = [&](const TCHAR* Which) { for (FSector& S : Foe->Sectors.Sites) { if (S.Id == Which) { S.Integrity = 0.f; } } Goes(0.05f); };
	Out(TEXT("Port drive")); TestEqual(TEXT("With that out, the other"), Id(), FString(TEXT("Stbd drive"))); TestTrue(TEXT("and it is said"), Last(Us) == TEXT("Her port drive is out. Shifting to the starboard drive."));
	Out(TEXT("Stbd drive")); TestEqual(TEXT("and then there is no more to shift to"), Last(Us), FString(TEXT("Her starboard drive is out, Captain."))); const int32 Lines = Us.Systems->GetLogRevision(); Goes(0.05f); Goes(0.05f); TestEqual(TEXT("It is said once"), Us.Systems->GetLogRevision(), Lines);
	TestFalse(TEXT("Asked for again"), Hear(Us, TEXT("Target her engines"))); TestEqual(TEXT("they are out"), Last(Us), FString(TEXT("Her engines are out already, Captain.")));
	// One that was named, or picked out by hand, is not shifted from.
	TestTrue(TEXT("A bank"), Hear(Us, TEXT("Target her port disruptor"))); Out(TEXT("Port bank")); TestTrue(TEXT("is out, and that is all"), Last(Us) == TEXT("Her port bank is out, Captain.") && Id() == TEXT("Port bank"));

	// Somebody else: a scan of her own, and her name on the order.
	FOrder O(TEXT("target.part"), Other, 1.0, 1.0); TestEqual(TEXT("How it is put"), Say(Us, O), FString(TEXT("Aim at the Long Haul's port engine"))); TestEqual(TEXT("and with no name"), Say(Us, FOrder(TEXT("weapons.phasers"), nullptr, 5.0)), FString(TEXT("Fire phasers at her weapons")));
	TestTrue(TEXT("From one to another"), Hear(Us, TEXT("Target the Long Haul's engines"))); TestTrue(TEXT("She is locked on, and scanned"), Arms.LockedTarget == Other && Eyes.GetTarget() == Other && Arms.IsToAim());
	// What puts an end to it: the scan stopped, another lock, another aim.
	Eyes.Cancel(); Goes(0.05f); TestTrue(TEXT("Without a scan there is no aim"), !Arms.IsToAim() && Last(Us).Contains(TEXT("lost the scan")));
	TestTrue(TEXT("Once more"), Hear(Us, TEXT("Target her engines")) && Arms.IsToAim()); Arms.SetLockedTarget(Foe); TestFalse(TEXT("Another lock, and it is forgotten"), Arms.IsToAim()); Goes(300.f); TestEqual(TEXT("for good"), Arms.SectorNumber(), 0);
	// Astern of us she cannot be scanned till we turn, and that is said.
	Eyes.Cancel(); AProceduralStarship* Behind = M.Add(EStarshipClass::Miranda, TEXT("Slow Boat"), FVector(-6.0, -3.0, 0.0)); Behind->Hull->bUseAsyncCooking = false; Behind->Rebuild(); Behind->Health = Behind->MaxHealth;
	Hear(Us, TEXT("Target the Slow Boat's engines")); TestTrue(*FString::Printf(TEXT("She has to be ahead of us (%s)"), *Last(Us)), Last(Us).Contains(TEXT("Bring her ahead of us")) && Arms.IsToAim());

	// The corner has it: what is aimed at with a way back to the whole of her, and before the scan a way to one.
	auto Cell = [&](const TCHAR* Text) { FCornerReadout R; SlonkCorner::Draw(Us, ECornerTab::Tactical, R); const FCornerCell* C = R.Things.FindByPredicate([Text](const FCornerCell& X) { return X.Text == Text; }); return C ? *C : FCornerCell(); };
	Arms.SetLockedTarget(Foe); FCornerCell C = Cell(TEXT("Aim")); TestTrue(TEXT("The whole of her"), C.Value == TEXT("Center mass") && !C.bLit); Give(Us, FOrder(TEXT("target.sector"), Foe, 4)); C = Cell(TEXT("Aim"));
	TestTrue(*FString::Printf(TEXT("What is aimed at (%s)"), *C.Value), C.bLit && C.Value == Arms.SectorReadout() && C.Order == FOrder(TEXT("target.sector"), Foe, 0.0)); Give(Us, C.Order); TestEqual(TEXT("A click takes it off"), Arms.SectorNumber(), 0);
	Eyes.Cancel(); Arms.SetLockedTarget(Behind); C = Cell(TEXT("Scan sectors")); TestTrue(TEXT("Not scanned yet, she can be"), C.Order == FOrder(TEXT("scan.this"), Behind) && !C.bDull); Hear(Us, TEXT("Target her port engine")); C = Cell(TEXT("Scanning")); TestTrue(*FString::Printf(TEXT("and what that is for (%s)"), *C.Value), C.Value == TEXT("Port engine"));
	return true;
}
#endif
