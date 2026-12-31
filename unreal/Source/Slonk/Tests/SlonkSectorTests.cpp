// Generated ship sectors, observed and struck through the normal game interfaces.
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "SlonkMeeting.h"
#include "../BorgCube.h"
#include "../CornerDisplay.h"
#include "../HullScarComponent.h"
#include "../Orders.h"
#include "../SectorSchematic.h"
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
		if (!TestTrue(TEXT("drive and weapon sites"),Sites.Num()>=4)) { continue; }
		Guns->LockedTarget=Target;
		TestFalse(TEXT("cannot borrow earlier scan"),Guns->SelectSector(1));
		FString Reason;
		TestTrue(TEXT("start scan"),Scanner->BeginScan(Target,TEXT("Test ship"),Reason));
		Scanner->TickComponent(.05f,LEVELTICK_All,nullptr);
		TestFalse(TEXT("partial scan"),Guns->CanSelectSector());
		Diagram->Observe(M.Us);
		TestTrue(TEXT("no overlay before scan"),Diagram->GetVisibility()==ESlateVisibility::Collapsed);
		Scanner->TickComponent(120.f,LEVELTICK_All,nullptr);
		TestTrue(TEXT("scan unlocks"),Guns->CanSelectSector());
		Diagram->Observe(M.Us);
		const auto Pins=Diagram->Markers();
		if (!TestEqual(TEXT("each site has a marker"),Pins.Num(),Sites.Num())) { continue; }
		TestFalse(TEXT("map background is inert"),Diagram->SelectAt(FVector2D::ZeroVector));
		for (int32 I=0; I<Pins.Num(); ++I)
		{
			TestTrue(TEXT("marker on map"),Pins[I].X>=18. && Pins[I].X<=USectorSchematic::Width-18. &&
				Pins[I].Y>=44. && Pins[I].Y<=USectorSchematic::Height-44.);
			TestTrue(TEXT("marker selects equipment"),Diagram->SelectAt(Pins[I]) && Guns->SectorNumber()==I+1);
		}
		if (Type==EStarshipClass::OrionPirate)
		{
			TestTrue(TEXT("swivel instead of claw"),FMath::Abs(Sites[2].Aim.Y)>.18*Target->SizeCm &&
				Sites[2].Aim.X<.16*Target->SizeCm);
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
		const int32 Battery=Sites.IndexOfByPredicate([](const auto& S){ return S.System==ESystem::Weapons; });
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
		TestEqual(TEXT("shields stopped the shot"),Target->WeaponOutput(),1.f);
		Target->Shields=Amount*.5f;
		Target->TakeHit(Amount,Shot,nullptr);
		TestTrue(TEXT("only penetration counted"),Sites[Battery].Integrity>.4f && Sites[Battery].Integrity<.5f);
		Target->TakeHit(Amount,Shot,nullptr);
		TestEqual(TEXT("offline"),Sites[Battery].Integrity,0.f);
		TestEqual(TEXT("unrelated drives unaffected"),Layout.Output(ESystem::Drive),1.f);
		TestEqual(TEXT("redundant banks"),Target->WeaponOutput(),Cube ? .75f : 0.f);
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
		if (auto* Craft=Cast<AProceduralStarship>(Target))
		{
			Craft->bDark=true;
			Guns->TickComponent(.05f,LEVELTICK_All,nullptr);
			TestTrue(TEXT("lost contact releases sector"),!Guns->LockedTarget && Guns->SectorNumber()==0);
		}
		Guns->ClearTarget();
		TestFalse(TEXT("stale click rejected"),Diagram->SelectAt(Pins[0]));
	}
	return true;
}
#endif
