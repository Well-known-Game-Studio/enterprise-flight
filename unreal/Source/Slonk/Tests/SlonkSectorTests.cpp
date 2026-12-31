// Generated ship sectors, observed and struck through the normal game interfaces.
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "SlonkMeeting.h"
#include "EngineUtils.h"
#include "Engine/Engine.h"
#include "../PhaserBeam.h"
#include "../PhotonTorpedo.h"
#include "../BorgCube.h"
#include "../CornerDisplay.h"
#include "../FleetCompany.h"
#include "../GameClock.h"
#include "../HullScarComponent.h"
#include "../Orders.h"
#include "../SectorSchematic.h"
#include "../ShipConduct.h"
#include "../SpaceTraffic.h"
#include "../Visitors.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "../ScienceScannerComponent.h"
#include "../StarshipWeaponsComponent.h"
#include "Components/DynamicMeshComponent.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkSectorTest,"Slonk.Vessel.Sectors",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSlonkSectorTest::RunTest(const FString&)
{
	using namespace SlonkOrders;
	using SlonkSectors::ESystem;
	SlonkTest::FMeeting M(TEXT("SlonkSectors"));
	auto* Guns=M.Us->Weapons.Get();
	auto* Scanner=M.Us->Scanner.Get();
	FOrder Words;
	TestTrue(TEXT("numeric sector order"),Read(*M.Us,TEXT("target sector three"),Words) &&
		Words.Id==TEXT("target.sector") && Words.A==3.);
	TestTrue(TEXT("center mass order"),Read(*M.Us,TEXT("target center mass"),Words) &&
		Words.Id==TEXT("target.sector") && Words.A==0.);
	auto* Diagram=NewObject<USectorSchematic>(M.World);
	int32 Count=0;
	for (auto Type : {EStarshipClass::Constitution,EStarshipClass::Ktinga,EStarshipClass::Dderidex,
		EStarshipClass::OrionPirate,EStarshipClass::AndorianCruiser,EStarshipClass::VulcanCruiser,
		EStarshipClass::TellariteCruiser,EStarshipClass::Visitor,EStarshipClass::Auto})
	{
		const bool Cube=Type==EStarshipClass::Auto;
		const FVector Start(1.e6+Count*5.e5,0.,0.);
		ASpaceVessel* Target=nullptr;
		if (Cube) { Target=M.World->SpawnActor<ABorgCube>(Start,FRotator::ZeroRotator); }
		else
		{
			auto* Craft=M.Add(Type,TEXT("Test ship"),Start/1.e5,Count+11);
			if (Type==EStarshipClass::Visitor) { Craft->CivilizationSeed=75; }
			Target=Craft;
		}
		++Count;
		Target->Hull->bUseAsyncCooking=false;
		Target->Rebuild();
		Target->Health=Target->MaxHealth;
		auto& Layout=Target->Sectors;
		auto& Sites=Layout.Sites;
		const bool HasTube=Cube || SlonkMind::NatureOf(Type,Target->Seed).TorpedoDamage>0.f;
		if (!TestEqual(TEXT("sites match loadout"),Sites.Num(),HasTube ? 6 : 5)) { continue; }
		Guns->SetLockedTarget(Target);
		TestFalse(TEXT("cannot borrow earlier scan"),Guns->SelectSector(1));
		FString Reason;
		TestTrue(TEXT("start scan"),Scanner->BeginScan(Target,TEXT("Test ship"),Reason));
		Scanner->TickComponent(.05f,LEVELTICK_All,nullptr);
		TestFalse(TEXT("partial scan"),Guns->CanSelectSector());
		Diagram->Observe(M.Us);
		TestTrue(TEXT("no overlay before scan"),Diagram->GetVisibility()==ESlateVisibility::Collapsed);
		Scanner->TickComponent(120.f,LEVELTICK_All,nullptr);
		TestTrue(TEXT("scan unlocks"),Guns->CanSelectSector());
		if (Count==1)
		{
			auto* Other=M.Add(EStarshipClass::Miranda,TEXT("Other ship"),FVector(5.,4.,0.));
			Other->Rebuild();
			TestTrue(TEXT("initial sector lock"),Guns->SelectSector(2));
			Guns->SetLockedTarget(Target);
			TestEqual(TEXT("repeat order preserves aim"),Guns->SectorNumber(),2);
			TestTrue(TEXT("switch contact by order"),Give(*M.Us,FOrder(TEXT("target.this"),Other),false));
			TestTrue(TEXT("switch back before tick"),Give(*M.Us,FOrder(TEXT("target.this"),Target),false));
			TestEqual(TEXT("old sector does not reactivate"),Guns->SectorNumber(),0);
			TestTrue(TEXT("original scan remains usable"),Guns->CanSelectSector());
		}
		Diagram->Observe(M.Us);
		const TArray<FVector2D> Pins(Diagram->Markers());
		if (!TestEqual(TEXT("each site has a marker"),Pins.Num(),Sites.Num())) { continue; }
		TestFalse(TEXT("map background is inert"),Diagram->SelectAt(FVector2D::ZeroVector));
		for (int32 I=0; I<Pins.Num(); ++I)
		{
			TestTrue(TEXT("marker on map"),Pins[I].X>=18. && Pins[I].X<=USectorSchematic::Width-18. &&
				Pins[I].Y>=44. && Pins[I].Y<=USectorSchematic::Height-44.);
			TestTrue(TEXT("marker selects equipment"),Diagram->SelectAt(Pins[I]) && Guns->SectorNumber()==I+1);
		}
		if (!Cube)
		{
			const FVector Locked=Guns->GetAimPoint();
			TestTrue(TEXT("side control"),Diagram->SelectAt({160.,12.}) && Diagram->IsSideView());
			TestTrue(TEXT("view change keeps lock"),Locked.Equals(Guns->GetAimPoint()));
			for (int32 I=0; I<Sites.Num(); ++I)
			{
				const auto SidePins=Diagram->Markers();
				TestTrue(TEXT("side marker selects equipment"),Diagram->SelectAt(SidePins[I]) && Guns->SectorNumber()==I+1);
				for (int32 J=0; J<I; ++J)
				{
					TestTrue(TEXT("separate side hit boxes"),FVector2D::Distance(SidePins[I],SidePins[J])>=40.);
				}
			}
			TestTrue(TEXT("plan control"),Diagram->SelectAt({85.,12.}) && !Diagram->IsSideView());
		}
		if (Type==EStarshipClass::OrionPirate)
		{
			TestTrue(TEXT("swivel instead of claw"),FMath::Abs(Sites[Sites.Num()-2].Aim.Y)>.18*Target->SizeCm &&
				Sites[Sites.Num()-2].Aim.X<.16*Target->SizeCm);
		}
		if (Type==EStarshipClass::Ktinga)
		{
			TestTrue(TEXT("muzzle under command pod"),Sites[2].Aim.Z<0 && Sites[2].Aim.X>.44*Target->SizeCm);
		}
		FCornerReadout Panel;
		SlonkCorner::Read(*M.Us,ECornerTab::Tactical,Panel);
		TestTrue(TEXT("fits tactical tab"),Panel.Height()<=SlonkCorner::Rows);
		int Buttons=0;
		for (const auto& Row : Panel.Rows)
		{
			for (const auto& Cell : Row.Cells) { if (Cell.Order.Id==TEXT("target.sector")) { ++Buttons; } }
		}
		TestEqual(TEXT("all sites and center mass selectable"),Buttons,Sites.Num()+1);
		Target->SetActorLocationAndRotation(Start+FVector(1.e4,2.e4,0.),FRotator(18.,61.,-32.));
		TSet<FName> Seen;
		for (int32 I=0; I<Sites.Num(); ++I)
		{
			const auto& Site=Sites[I];
			TestFalse(TEXT("unique sector"),Seen.Contains(Site.Id));
			Seen.Add(Site.Id);
			TestTrue(TEXT("select using order"),Give(*M.Us,FOrder(TEXT("target.sector"),Target,I+1),false));
			TestTrue(TEXT("follows rotation and translation"),Guns->GetAimPoint().Equals(Target->GetActorTransform().TransformPosition(Site.Aim),.01));
			TestEqual(TEXT("site can be struck"),Layout.Strike(Site.Aim,1.f,Target->MaxHealth),I);
		}
		Layout.Repair(1.f);
		TestFalse(TEXT("reject unknown sector"),Guns->SelectSector(Sites.Num()+1));
		TestTrue(TEXT("center mass"),Guns->SelectSector(0) && Guns->GetAimPoint().Equals(Target->GetActorLocation()));
		const int32 Battery=Sites.IndexOfByPredicate([](const auto& S){ return S.System==ESystem::Beam; });
		if (!TestTrue(TEXT("weapons present"),Battery!=INDEX_NONE)) { continue; }
		Guns->SelectSector(Battery+1);
		const float Amount=Target->MaxHealth*(Cube ? .05f : .17f);
		FHitResult Hit;
		Hit.Component=Target->Hull;
		Hit.ImpactNormal=Hit.Normal=FVector::UpVector;
		Hit.Location=Hit.ImpactPoint=Guns->GetAimPoint();
		const FPointDamageEvent Shot(Amount,Hit,FVector::DownVector,nullptr);
		Target->bShieldsUp=true;
		Target->Shields=Amount;
		Target->TakeHit(Amount,Shot,nullptr);
		TestEqual(TEXT("shields stopped the shot"),Target->BeamOutput(),1.f);
		Target->Shields=Amount*.5f;
		Target->TakeHit(Amount,Shot,nullptr);
		TestTrue(TEXT("only penetration counted"),Sites[Battery].Integrity>.4f && Sites[Battery].Integrity<.5f);
		Target->TakeHit(Amount,Shot,nullptr);
		TestEqual(TEXT("offline"),Sites[Battery].Integrity,0.f);
		TestEqual(TEXT("unrelated drives unaffected"),Layout.Output(ESystem::Drive),1.f);
		TestEqual(TEXT("redundant banks"),Target->BeamOutput(),.5f);
		TestEqual(TEXT("bank hit leaves tubes online"),Target->LauncherOutput(),HasTube ? 1.f : 0.f);
		if (!Cube)
		{
			FVector Muzzle;
			TestEqual(TEXT("disabled port arc"),Layout.BeamSolution(-FVector::RightVector,Muzzle),0.f);
			TestEqual(TEXT("starboard arc"),Layout.BeamSolution(FVector::RightVector,Muzzle),1.f);
			TestEqual(TEXT("half forward volley"),Layout.BeamSolution(FVector::ForwardVector,Muzzle),.5f);
			TestTrue(TEXT("emission switches to live bank"),Muzzle.Equals(Sites.Last().Aim));
		}
		TestEqual(TEXT("distant blast"),Layout.Strike(FVector(1.e9),Amount,Target->MaxHealth),INDEX_NONE);
		FHullDamage Saved;
		UHullScarComponent::Capture(Target,Saved);
		TestTrue(TEXT("saved by equipment name"),Saved.SectorIntegrity.Contains(Sites[Battery].Id));
		if (Cube)
		{
			Target->ASpaceVessel::Tick(8.f);
			TestFalse(TEXT("eighth second still quiet"),Target->IsRegenerating());
			TestEqual(TEXT("no early power"),Sites[Battery].Integrity,0.f);
			Target->ASpaceVessel::Tick(9.f);
			TestTrue(TEXT("regeneration started"),Target->IsRegenerating());
			TestEqual(TEXT("breaker stays open at ten percent"),Sites[Battery].Power(),0.f);
			Target->bShieldsUp=true;
			Target->Shields=Amount;
			Target->TakeHit(Amount,Shot,nullptr);
			Target->ASpaceVessel::Tick(8.f);
			TestFalse(TEXT("a new strike interrupts regeneration"),Target->IsRegenerating());
			TestTrue(TEXT("shielded hit preserves repair progress"),FMath::IsNearlyEqual(Sites[Battery].Integrity,.1f));
			Target->bShieldsUp=false;
			Target->ASpaceVessel::Tick(36.f);
			TestTrue(TEXT("repair restores partial power"),FMath::IsNearlyEqual(Sites[Battery].Power(),.5f));
			auto* Material=Cast<UMaterialInstanceDynamic>(Target->Hull->GetMaterial(0));
			if (TestNotNull(TEXT("cube hull MID"),Material))
			{
				FLinearColor Loss;
				TestTrue(TEXT("negative loss drives green recovery"),Material->GetVectorParameterValue(
					FMaterialParameterInfo(TEXT("SectorLossA")),Loss) && FMath::IsNearlyEqual(Loss.B,-.5f));
			}
		}
		else { Layout.Regenerate(45.f); }
		TestEqual(TEXT("only Borg regenerate"),Sites[Battery].Integrity,Cube ? .5f : 0.f);
		Saved.RepairInYard((1.f-Saved.Integrity)*.5f);
		Layout.Restore(Saved.SectorIntegrity);
		TestTrue(TEXT("partial repair"),FMath::IsNearlyEqual(Sites[Battery].Integrity,.5f));
		Saved.RepairInYard(1.f);
		TestTrue(TEXT("yard clears faults"),Saved.SectorIntegrity.IsEmpty());
		Layout.Repair(1.f);
		Target->RefreshSectorPower();
		TestFalse(TEXT("repair ends regeneration"),Target->IsRegenerating());
		if (const auto* Mat=Cast<UMaterialInstanceDynamic>(Target->Hull->GetMaterial(0)))
		{
			FLinearColor Loss;
			TestTrue(TEXT("repair resets emergency lights"),Mat->GetVectorParameterValue(
				FMaterialParameterInfo(TEXT("SectorLossA")),Loss) && Loss.R==0.f && Loss.G==0.f && Loss.B==0.f);
		}
		// The two converters feed different banks. Losing a feed must never
		// create a second permanent wound, even across a save or a rebuild.
		const int32 Tube=Sites.IndexOfByPredicate([](const auto& S){ return S.System==ESystem::Launcher; });
		TestEqual(TEXT("launcher matches fit"),Tube!=INDEX_NONE,HasTube);
		if (Tube!=INDEX_NONE)
		{
			Layout.Strike(Sites[Tube].Aim,Amount,Target->MaxHealth);
			TestEqual(TEXT("independent launchers"),Target->LauncherOutput(),Cube ? .5f : 0.f);
			TestEqual(TEXT("tube hit leaves beams online"),Target->BeamOutput(),1.f);
			Layout.Repair(1.f);
		}
		const int32 Port=Sites[0].Aim.Y<0. || Cube ? 0 : 1;
		Layout.Strike(Sites[Port].Aim,Amount,Target->MaxHealth);
		Layout.RoutePower(.2f);
		TestTrue(TEXT("reserves decay gradually"),Target->BeamOutput()<1.f && Target->BeamOutput()>.8f);
		Layout.RoutePower(2.f);
		TestTrue(TEXT("redundant shared feed"),FMath::IsNearlyEqual(Target->LauncherOutput(),Cube ? .8f : HasTube ? .6f : 0.f));
		if (!Cube)
		{
			TestTrue(TEXT("port bank starved but intact"),Sites[Sites.Num()-2].Power()==0.f && Sites[Sites.Num()-2].Integrity==1.f && Sites[Sites.Num()-2].IsStarved());
			TestEqual(TEXT("independent starboard supply"),Sites.Last().Power(),1.f);
			TestTrue(TEXT("reduced shield recharge"),FMath::IsNearlyEqual(Layout.Output(ESystem::Shields),.6f));
		}
		Layout.RoutePower(1.7f);
		TestEqual(TEXT("no early transfer"),Layout.CrossfeedBank(),INDEX_NONE);
		Layout.RoutePower(.6f);
		if (Cube)
		{
			TestEqual(TEXT("distributed cube does not crossfeed"),Layout.CrossfeedBank(),INDEX_NONE);
		}
		else
		{
			const int32 Receiver=Sites.Num()-2;
			TestEqual(TEXT("port receives emergency feed"),Layout.CrossfeedBank(),Receiver);
			TestEqual(TEXT("healthy drive supplies power"),Layout.DonorDrive(),1-Port);
			TestTrue(TEXT("conserves available output"),FMath::IsNearlyEqual(Sites[Receiver].Power(),.35f) &&
				FMath::IsNearlyEqual(Sites.Last().Power(),.65f) && FMath::IsNearlyEqual(Target->BeamOutput(),.5f));
			auto Wounded=Layout;
			Wounded.Sites[Receiver].Integrity=.22f;
			Wounded.RoutePower(1.f);
			TestTrue(TEXT("only divert usable power"),FMath::IsNearlyEqual(Wounded.Sites.Last().Power(),.78f));
			Wounded.Sites[Receiver].Integrity=.1f;
			Wounded.RoutePower(1.f);
			TestTrue(TEXT("broken bank cannot be bypassed"),Wounded.CrossfeedBank()==INDEX_NONE &&
				Wounded.Sites[Receiver].Power()==0.f && Wounded.Sites.Last().Power()==1.f);
			Wounded=Layout;
			Wounded.Sites[1-Port].Integrity=.35f;
			Wounded.RoutePower(1.f);
			TestEqual(TEXT("weak donor isolates"),Wounded.CrossfeedBank(),INDEX_NONE);
			Wounded=Layout;
			Wounded.Repair(.5f);
			TestEqual(TEXT("local power ends transfer"),Wounded.CrossfeedBank(),INDEX_NONE);
		}
		TMap<FName,float> Faults;
		Layout.Save(Faults);
		TestEqual(TEXT("only one physical fault"),Faults.Num(),1);
		Layout.Strike(Sites[1-Port].Aim,Amount,Target->MaxHealth);
		Layout.RoutePower(3.f);
		TestEqual(TEXT("second loss disconnects"),Layout.CrossfeedBank(),INDEX_NONE);
		TestEqual(TEXT("complete beam blackout"),Target->BeamOutput(),0.f);
		TestEqual(TEXT("complete launcher blackout"),Target->LauncherOutput(),0.f);
		Layout.Restore(Faults);
		TestEqual(TEXT("restored faults start isolated"),Layout.CrossfeedBank(),INDEX_NONE);
		TestTrue(TEXT("restored network"),FMath::IsNearlyEqual(Target->BeamOutput(),Cube ? .8f : .5f));
		if (!Cube)
		{
			Layout.Restore({{TEXT("Disruptors"),.28f}});
			TestTrue(TEXT("legacy battery migrates"),FMath::IsNearlyEqual(Target->LauncherOutput(),HasTube ? .28f : 0.f) &&
				FMath::IsNearlyEqual(Target->BeamOutput(),.28f));
		}
		Layout.Repair(1.f);
		TestEqual(TEXT("network restored"),Target->BeamOutput(),1.f);
		const int32 Shield=Sites.IndexOfByPredicate([](const auto& Site){ return Site.System==ESystem::Shields; });
		if (Shield!=INDEX_NONE)
		{
			Layout.Strike(Sites[Shield].Aim,Amount,Target->MaxHealth);
			TestEqual(TEXT("shield grid knocked out"),Layout.Output(ESystem::Shields),0.f);
			Layout.Repair(1.f);
		}
		Guns->SelectSector(Battery+1);
		Hit.Location=Hit.ImpactPoint=Target->GetActorTransform().TransformPosition(Sites[0].Aim);
		FRadialDamageEvent Blast;
		Blast.Origin=Hit.ImpactPoint;
		Target->TakeHit(Amount,Blast,nullptr);
		TestTrue(TEXT("actual blast location wins over lock"),Sites[0].Integrity==0.f && Sites[Battery].Integrity==1.f);
		const float BeforeService=Target->Health;
		Target->ApplyYardRepair(.04f);
		TestTrue(TEXT("partial yard work restores hardware and hull"),Target->Health>BeforeService &&
			Target->IsUnderRepair() && Sites[0].Integrity>0.f && Sites[0].Integrity<1.f);
		Target->ApplyYardRepair(1.f);
		TestTrue(TEXT("service ends at full hull"),Target->Health==Target->MaxHealth &&
			!Target->IsUnderRepair() && Sites[0].Power()==1.f);
		if (auto* Craft=Cast<AProceduralStarship>(Target))
		{
			Craft->bDark=true;
			Guns->TickComponent(.05f,LEVELTICK_All,nullptr);
			TestTrue(TEXT("lost contact releases sector"),!Guns->LockedTarget && Guns->SectorNumber()==0);
		}
		Guns->ClearTarget();
		TestFalse(TEXT("stale click rejected"),Diagram->SelectAt(Pins[0]));
	}
	auto* Tug=M.Add(EStarshipClass::TellariteTug,TEXT("Unarmed"),FVector(40,50,0));
	Tug->Rebuild();
	TestEqual(TEXT("unarmed tug has no weapon markers"),Tug->Sectors.Sites.Num(),3);
	TestTrue(TEXT("unarmed tug cannot fire"),Tug->LauncherOutput()==0.f && Tug->BeamOutput()==0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkBankFireTest,"Slonk.Conduct.IndependentBanks",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSlonkBankFireTest::RunTest(const FString&)
{
	using SlonkSectors::ESystem;
	for (const auto Lost : {ESystem::Beam,ESystem::Launcher})
	{
		SlonkTest::FMeeting M(TEXT("BankDrill"));
		// Burst teardown destroys beam actors during this simulation.
		GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(M.World);
		auto* Ship=M.Add(EStarshipClass::D7,TEXT("Drill"),FVector(11.,1.,0.));
		Ship->Hull->bUseAsyncCooking=false;
		Ship->Rebuild();
		M.Run(1.f);
		for (const auto& Site : Ship->Sectors.Sites)
		{
			if (Site.System==Lost) { Ship->Sectors.Strike(Site.Aim,Ship->MaxHealth,Ship->MaxHealth); }
		}
		M.Hit(Ship,10.f);
		bool SawBeam=false,SawTube=false;
		M.Run(32.f,[&]()
		{
			for (TActorIterator<APhaserBeam> It(M.World); It; ++It) { SawBeam|=It->GetOwner()==Ship; }
			for (TActorIterator<APhotonTorpedo> It(M.World); It; ++It) { SawTube|=It->GetOwner()==Ship; }
		});
		GEngine->DestroyWorldContext(M.World);
		TestEqual(TEXT("D7 actually fires only available beams"),SawBeam,Lost!=ESystem::Beam);
		TestEqual(TEXT("D7 actually launches only available photons"),SawTube,Lost!=ESystem::Launcher);
	}
	return true;
}

// What a ship can still do with her engines, her weapons or her shield grid gone, and what of it is kept.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkDisabledShipTest,"Slonk.Conduct.Disabled",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSlonkDisabledShipTest::RunTest(const FString&)
{
	using SlonkSectors::ESystem;
	using SlonkTest::EMood;
	auto Ready=[](AProceduralStarship* Ship) { Ship->Hull->bUseAsyncCooking=false; Ship->Rebuild(); return Ship; };
	auto Break=[](AProceduralStarship* Ship,ESystem Which)
	{
		for (const auto& Site : Ship->Sectors.Sites)
		{
			if (Site.System==Which) { Ship->Sectors.Strike(Site.Aim,Ship->MaxHealth,Ship->MaxHealth); }
		}
	};
	{
		SlonkTest::FMeeting M(TEXT("DriveDrill"));
		GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(M.World);
		auto* Ship=Ready(M.Add(EStarshipClass::D7,TEXT("Drill"),FVector(40.,1.,0.)));
		Ship->bCanWarp=true;
		M.Hit(Ship,10.f);
		M.Run(1.f);
		TestTrue(TEXT("She fights"),M.Mood(Ship)==EMood::Fighting);
		Break(Ship,ESystem::Drive);
		M.Run(4.f);
		TestTrue(TEXT("Both engines gone, nothing has power"),!Ship->HasDrive() && Ship->BeamOutput()==0.f && Ship->LauncherOutput()==0.f);
		TestEqual(TEXT("but for her thrusters"),Ship->DriveOutput(),.1f);
		M.Run(8.f);
		TestTrue(TEXT("She fights no more"),M.Mood(Ship)==EMood::Leaving);
		M.Run(20.f);
		TestTrue(TEXT("and has no warp to go to"),M.Km(Ship)>20. && !Ship->IsInWarp() && !Ship->IsAway());
		Ship->Sectors.Repair(1.f);
		M.Run(12.f);
		TestTrue(TEXT("With her engines mended she goes"),Ship->IsInWarp() || Ship->IsAway());
		GEngine->DestroyWorldContext(M.World);
	}
	{
		SlonkTest::FMeeting M(TEXT("GunDrill"));
		GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(M.World);
		auto* Ship=Ready(M.Add(EStarshipClass::D7,TEXT("Drill"),FVector(40.,1.,0.)));
		M.Hit(Ship,10.f);
		M.Run(1.f);
		Break(Ship,ESystem::Beam);
		M.Run(9.f);
		TestTrue(TEXT("With a tube left she fights on"),M.Mood(Ship)==EMood::Fighting);
		Break(Ship,ESystem::Launcher);
		M.Run(8.f);
		TestTrue(TEXT("Without it she leaves, with her engines whole"),M.Mood(Ship)==EMood::Leaving && Ship->DriveOutput()==1.f);
		// Whoever fires on her next, she has as little to answer with.
		auto* Friend=M.Add(EStarshipClass::Miranda,TEXT("USS Hood"),FVector(0.,4.,0.));
		M.Us->Company->Ask(*Friend);
		TestTrue(TEXT("The Hood is with us"),UFleetCompanyComponent::SideOf(Friend).Contains(M.Us));
		M.Hit(Ship,5.f,Friend);
		M.Run(1.f);
		TestTrue(TEXT("Hit by one who is with us, it is still us she runs from"),M.Mood(Ship)==EMood::Leaving && Ship->Conduct->GetFoe()==M.Us);
		auto* Other=M.Add(EStarshipClass::OrionPirate,TEXT("Other"),FVector(0.,-9.,0.));
		M.Hit(Ship,5.f,Other);
		M.Run(1.f);
		TestTrue(TEXT("and hit by somebody else, she does not turn on them"),M.Mood(Ship)==EMood::Leaving && Ship->Conduct->GetFoe()==Other);
		GEngine->DestroyWorldContext(M.World);
	}
	{
		// Nor does she keep us company with nothing to fire.
		SlonkTest::FMeeting M(TEXT("CompanyDrill"));
		GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(M.World);
		auto* Company=M.Us->Company.Get();
		auto* Hood=Ready(M.Add(EStarshipClass::Miranda,TEXT("USS Hood"),FVector(0.,150.,0.)));
		auto Run=[&](float Seconds) { M.Run(Seconds,[&]() { Company->TickComponent(.05f,LEVELTICK_All,nullptr); }); };
		auto Disarm=[&]() { Break(Hood,ESystem::Beam); Break(Hood,ESystem::Launcher); };
		Disarm();
		TestTrue(TEXT("Disarmed, she does not come"),!Company->Ask(*Hood) && !Company->Find(Hood));
		Hood->Sectors.Repair(1.f);
		TestTrue(TEXT("Mended, she does"),Company->Ask(*Hood));
		Run(14.f);
		TestTrue(TEXT("and is with us"),Company->Find(Hood) && Company->Find(Hood)->bHere);
		// Somebody who has nothing against us fires on her, and she has got no further than telling them so when her weapons are gone.
		auto* First=M.Add(EStarshipClass::D7,TEXT("First"),FVector(0.,160.,0.),8);
		M.Hit(Hood,5.f,First);
		Run(1.f);
		TestTrue(TEXT("Fired on, she protests"),M.Mood(Hood)==EMood::Warning);
		Disarm();
		Run(3.f);
		TestTrue(TEXT("A few seconds without power she stays"),Company->Find(Hood)!=nullptr);
		Run(6.f);
		TestTrue(TEXT("Longer than that, and she says so and is with us no more"),!Company->Find(Hood) && M.Said(TEXT("USS Hood"))>0);
		TestTrue(TEXT("but on her way to be mended"),Hood->IsInWarp() || Hood->IsAway());
		GEngine->DestroyWorldContext(M.World);
	}
	{
		SlonkTest::FMeeting M(TEXT("StrandedDrill"));
		GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(M.World);
		auto* Traffic=M.World->SpawnActor<ASpaceTraffic>();
		FRandomStream Rng(5);
		auto* Guest=Traffic->CallVisitor(*M.Us,Rng,nullptr,EStarshipClass::OrionPirate);
		if (!TestNotNull(TEXT("Somebody comes"),Guest)) { GEngine->DestroyWorldContext(M.World); return false; }
		Guest->FitOut();
		Guest->RecallTo(FVector(3.e6,0.,0.),1.e7);
		Ready(Guest);
		Break(Guest,ESystem::Drive);
		M.Hit(Guest,5.f);
		auto Run=[&](float Seconds)
		{
			for (float T=0.f; T<Seconds && IsValid(Guest) && !Guest->IsInWarp(); T+=.1f)
			{
				UGameClockSubsystem::Get(M.World)->PassForTest(.1);
				Guest->Tick(.1f);
				Traffic->TickVisitors(.1f);
			}
		};
		Run(1200.f);
		TestTrue(TEXT("With no engine a visitor goes nowhere"),IsValid(Guest) && !Guest->IsInWarp() && Traffic->NumVisitors()==1);
		Guest->Sectors.Repair(1.f);
		Run(300.f);
		TestTrue(TEXT("and with one again it does"),!IsValid(Guest) || Guest->IsInWarp());
		GEngine->DestroyWorldContext(M.World);
	}
	SlonkTest::FMeeting M(TEXT("Disabled"));
	auto* Whole=Ready(M.Add(EStarshipClass::Miranda,TEXT("Whole"),FVector(500.,0.,0.),68));
	auto* Lame=Ready(M.Add(EStarshipClass::Miranda,TEXT("Lame"),FVector(0.,500.,0.),68));
	Break(Lame,ESystem::Drive);
	for (auto* Ship : {Whole,Lame})
	{
		Ship->CruiseSpeed=2.e6;
		Ship->PatrolRadiusCm=1.e9;
		Ship->Velocity=FVector::ZeroVector;
		Ship->Tick(.1f);
	}
	TestTrue(TEXT("A ship about her own business gathers way"),Whole->Velocity.Size()>1000.);
	TestTrue(TEXT("and on thrusters a tenth of it"),FMath::IsNearlyEqual(Lame->Velocity.Size()/Whole->Velocity.Size(),.1,.01));

	Lame->Sectors.Repair(1.f);
	Break(Lame,ESystem::Shields);
	for (auto* Ship : {Whole,Lame})
	{
		Ship->CruiseSpeed=0.;
		Ship->Shields=.5f*Ship->MaxShields;
		for (int32 I=0; I<200; ++I) { Ship->ASpaceVessel::Tick(.1f); }
	}
	TestTrue(TEXT("Shields come back"),Whole->Shields>.55f*Whole->MaxShields);
	TestEqual(TEXT("and with no grid they do not"),Lame->Shields,.5f*Lame->MaxShields);

	// What was broken is broken still on the ship that takes her place when she is next met.
	Break(Lame,ESystem::Launcher);
	Lame->Health=.7f*Lame->MaxHealth;
	FHullDamage Kept;
	UHullScarComponent::Capture(Lame,Kept);
	auto* Again=Ready(M.Add(EStarshipClass::Miranda,TEXT("Again"),FVector(0.,-500.,0.),68));
	TestEqual(TEXT("New from the yard"),Again->LauncherOutput(),1.f);
	UHullScarComponent::Restore(Again,Kept);
	TestTrue(TEXT("The same systems are down"),Again->LauncherOutput()==0.f && Again->Sectors.Output(ESystem::Shields)==0.f);
	TestTrue(TEXT("and the others are not"),Again->BeamOutput()==1.f && Again->HasDrive());
	return true;
}
#endif
