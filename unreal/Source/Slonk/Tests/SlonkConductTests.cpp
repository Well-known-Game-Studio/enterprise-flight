// Slonk - other ships' captains, in real ships: shields and hull, a fight that is flown, a friend that comes, and what is remembered.
#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../SpaceVessel.h"
#include "../HullScarComponent.h"
#include "../Fleet.h"
#include "Kismet/GameplayStatics.h"
#include "Components/DynamicMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "../CrewRoster.h"
#include "../Fleet.h"
#include "../FleetCompany.h"
#include "../FloatingOriginComponent.h"
#include "../GameClock.h"
#include "../PhotonTorpedo.h"
#include "../PhaserBeam.h"
#include "../ShipConduct.h"
#include "../ShipSystemsComponent.h"
#include "../ShuttlecraftPawn.h"
#include "../SpaceTraffic.h"
#include "../Standing.h"
#include "../StarSystem.h"
#include "../StarshipPawn.h"
#include "../StarshipWeaponsComponent.h"
#include "../VesselDesign.h"
#include "../Visitors.h"
#include "SlonkMeeting.h"
#include "Components/BoxComponent.h"
#include "Components/DynamicMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"

#ifndef SLONK_TEST_FLAGS
#define SLONK_TEST_FLAGS (EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
#endif

using namespace SlonkMind;
using SlonkTest::FMeeting;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkImpactHull, "Slonk.Combat.HullScars", SLONK_TEST_FLAGS)
bool FSlonkImpactHull::RunTest(const FString&)
{
	FMeeting Meeting(TEXT("SlonkImpactHull"));
	auto* Ship = Meeting.Add(EStarshipClass::Miranda, TEXT("Test"), FVector(10., 2., 0.), 68);
	Ship->Hull->SetReceivesDecals(false);
	Ship->Hull->bUseAsyncCooking = false;
	Ship->Rebuild();
	Ship->bShieldsUp = true;
	Ship->Shields = 20.f;
	const FVector Aim = Ship->GetActorLocation() + FVector(.2, -.1, 0.) * Ship->SizeCm;
	FHitResult Hit;
	if (!TestTrue(TEXT("Ray reaches the generated saucer"), Ship->Hull->LineTraceComponent(Hit, Aim + FVector::UpVector * Ship->SizeCm,
		Aim - FVector::UpVector * Ship->SizeCm, FCollisionQueryParams(SCENE_QUERY_STAT(TestHullScars), true)))) { return false; }
	const FPointDamageEvent Shot(12.f, Hit, FVector::DownVector, nullptr);
	const FVector Entry = SlonkImpact::BeamEnd(Ship, Hit.ImpactPoint, FVector::DownVector);
	const FVector Muzzle = (Entry + Hit.ImpactPoint) * .5;
	TestTrue(TEXT("Muzzle inside the shell still fires forward"),
		SlonkImpact::BeamFrom(Muzzle, Ship, Hit.ImpactPoint, FVector::DownVector).Z < Muzzle.Z);
	TestTrue(TEXT("Shield intercepts the ray before the hull"), Entry.Z > Hit.ImpactPoint.Z);
	Ship->TakeHit(12.f, Shot, nullptr);
	TestNull(TEXT("Only absorbed damage"), Ship->FindComponentByClass<UHullScarComponent>());
	Ship->TakeHit(12.f, Shot, nullptr);
	auto* Mark = Ship->FindComponentByClass<UHullScarComponent>();
	if (!TestNotNull(TEXT("Penetration marks the plating"), Mark)) { return false; }
	TestTrue(TEXT("Damaged plating accepts the mark"), Ship->Hull->bReceivesDecals != 0);
	TestTrue(TEXT("Mark sits at the actual surface contact"), Mark->GetComponentLocation().Equals(Hit.ImpactPoint, 1.));
	TestTrue(TEXT("Unshielded beam reaches hull"), SlonkImpact::BeamEnd(Ship, Hit.ImpactPoint, FVector::DownVector).Equals(Hit.ImpactPoint));
	const double InitialRadius = Mark->DecalSize.Y;
	Ship->TakeHit(12.f, Shot, nullptr);
	TInlineComponentArray<UHullScarComponent*> Marks(Ship);
	TestTrue(TEXT("Sustained fire grows one wound"), Marks.Num() == 1 && Mark->DecalSize.Y > InitialRadius);
	const FVector Local = Mark->GetRelativeLocation();
	Ship->SetActorLocationAndRotation(FVector(6.e6, 4.e6, -1.e5), FRotator(0., 60., 12.));
	Mark->TickComponent(60.f, LEVELTICK_All, nullptr);
	TestTrue(TEXT("Cold scar follows the ship"), Mark->GetComponentLocation().Equals(Ship->GetActorTransform().TransformPosition(Local), .01));
	Ship->Health = Ship->MaxHealth;
	Mark->TickComponent(.05f, LEVELTICK_All, nullptr);
	TestNull(TEXT("Full repair clears damage"), Ship->FindComponentByClass<UHullScarComponent>());
	TestFalse(TEXT("Repaired hull again blocks ground decals"), Ship->Hull->bReceivesDecals != 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkBreachProgression, "Slonk.Combat.BreachProgression", SLONK_TEST_FLAGS)
bool FSlonkBreachProgression::RunTest(const FString&)
{
	FMeeting Meeting(TEXT("SlonkBreachProgression"));
	auto* Ship = Meeting.Add(EStarshipClass::Miranda,TEXT("Repeated"),FVector(10.,2.,0.),68);
	Ship->Hull->bUseAsyncCooking=false;
	Ship->Rebuild();
	Ship->bShieldsUp=false;
	Ship->Health=Ship->MaxHealth=400.f;
	const FVector Aim = Ship->GetActorLocation()+FVector(.2,-.1,0.)*Ship->SizeCm;
	FHitResult Hit;
	if (!TestTrue(TEXT("Hit on generated saucer"),Ship->Hull->LineTraceComponent(Hit,Aim+FVector::UpVector*Ship->SizeCm,
		Aim-FVector::UpVector*Ship->SizeCm,FCollisionQueryParams(SCENE_QUERY_STAT(TestBreachProgression),true)))) { return false; }
	constexpr float Totals[]={12.f,20.f,21.f,44.f,45.f,79.f,80.f,100.f,112.f};
	constexpr int32 Expected[]={0,0,1,1,2,2,3,3,3};
	FHullDamage Record;
	float Previous=0.f;
	for (int32 I=0; I<UE_ARRAY_COUNT(Totals); ++I)
	{
		const float Amount=Totals[I]-Previous;
		Ship->TakeHit(Amount,FPointDamageEvent(Amount,Hit,FVector::DownVector,nullptr),nullptr);
		UHullScarComponent::Capture(Ship,Record);
		if (!TestEqual(TEXT("One growing opening"),Record.Wounds.Num(),1)) { return false; }
		auto* Scar=Ship->FindComponentByClass<UHullScarComponent>();
		TestEqual(TEXT("Structural loss follows energy thresholds"),Scar->GetBreachSeverity(),Expected[I]);
		TestEqual(TEXT("Visual energy is bounded"),Record.Wounds[0].Energy,FMath::Min(100.f,Totals[I]));
		Previous=Totals[I];
	}
	TestEqual(TEXT("Visual limit leaves gameplay damage unchanged"),Ship->Health,288.f);
	auto* Rebuilt=Meeting.Add(EStarshipClass::Miranda,TEXT("Rebuilt"),FVector(-3.,1.,0.),68);
	UHullScarComponent::Restore(Rebuilt,Record);
	auto* Scar=Rebuilt->FindComponentByClass<UHullScarComponent>();
	if (!TestNotNull(TEXT("Restored opening"),Scar)) { return false; }
	TestEqual(TEXT("Restored collapse"),Scar->GetBreachSeverity(),3);
	TestFalse(TEXT("Reload does not replay blowdown"),Scar->IsVenting() || Scar->IsBurning());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkRepairPersistence, "Slonk.Combat.RepairPersistence", SLONK_TEST_FLAGS)
bool FSlonkRepairPersistence::RunTest(const FString&)
{
	FMeeting Meeting(TEXT("SlonkRepairPersistence"));
	auto* Ship = Meeting.Add(EStarshipClass::Miranda, TEXT("Repair"), FVector(10.,2.,0.), 68);
	Ship->Hull->bUseAsyncCooking = false;
	Ship->Rebuild();
	Ship->bShieldsUp = false;
	const FVector Aim = Ship->GetActorLocation() + FVector(.2,-.1,0.) * Ship->SizeCm;
	FHitResult Contact;
	if (!TestTrue(TEXT("Port saucer contact"), Ship->Hull->LineTraceComponent(Contact, Aim + FVector::UpVector * Ship->SizeCm,
		Aim - FVector::UpVector * Ship->SizeCm, FCollisionQueryParams(SCENE_QUERY_STAT(TestRepair),true)))) { return false; }
	const FVector Incoming = FVector(.6,0.,-.8);
	const FPointDamageEvent Shot(25.f,Contact,Incoming,nullptr);
	Ship->TakeHit(25.f,Shot,nullptr);
	auto* Mark = Ship->FindComponentByClass<UHullScarComponent>();
	if (!TestNotNull(TEXT("Wound created"),Mark)) { return false; }
	TestEqual(TEXT("Exposed framing"),Mark->GetRepairStage(),0);
	const FVector Local = Mark->GetRelativeLocation();
	Ship->Health += 6.f;
	Mark->TickComponent(.05f,LEVELTICK_All,nullptr);
	TestEqual(TEXT("Partial patch"),Mark->GetRepairStage(),1);
	Ship->Health += 6.5f;
	Mark->TickComponent(.05f,LEVELTICK_All,nullptr);
	TestEqual(TEXT("Sealed patch"),Mark->GetRepairStage(),2);

	auto* Save = NewObject<USlonkFleetSaveGame>();
	Save->Ships.AddDefaulted();
	UHullScarComponent::Capture(Ship, Save->Ships[0].Damage);
	Meeting.Us->HullIntegrity = 72.f;
	UHullScarComponent::Capture(Meeting.Us, Save->FlagshipDamage);
	TArray<uint8> Bytes;
	if (!TestTrue(TEXT("Save damaged hulls"), UGameplayStatics::SaveGameToMemory(Save,Bytes))) { return false; }
	auto* Loaded = Cast<USlonkFleetSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes));
	if (!TestNotNull(TEXT("Read fleet"), Loaded) || Loaded->Ships.Num()!=1) { return false; }
	auto* Replacement = Meeting.Add(EStarshipClass::Miranda, TEXT("Rebound"), FVector(-3.,1.,0.),68);
	Replacement->SetActorRotation(FRotator(36.,-100.,0.));
	UHullScarComponent::Restore(Replacement,Loaded->Ships[0].Damage);
	UHullScarComponent::Restore(Replacement,Loaded->Ships[0].Damage);
	TInlineComponentArray<UHullScarComponent*> Marks(Replacement);
	if (!TestEqual(TEXT("No duplicate at rebind"),Marks.Num(),1)) { return false; }
	auto* Patch = Marks[0];
	TestTrue(TEXT("Integrity restored"),FMath::IsNearlyEqual(Ship->Health,Replacement->Health,.001f));
	TestTrue(TEXT("Same section after movement"),Patch->GetRelativeLocation().Equals(Local,.01));
	TestEqual(TEXT("Plate survives save"),Patch->GetRepairStage(),2);
	FHullDamage Rebound;
	UHullScarComponent::Capture(Replacement,Rebound);
	const FVector Ray = Mark->GetComponentQuat().UnrotateVector(Incoming);
	const FVector2D Expected(Ray.Y,Ray.Z);
	TestTrue(TEXT("Oblique scorch keeps its ship-relative direction after loading on a rotated ship"),
		Expected.Size()>.1 && Rebound.Wounds.Num()==1 && Rebound.Wounds[0].Drift.Equals(Expected,.001));
	Meeting.Us->HullIntegrity = 100.f;
	UHullScarComponent::Restore(Meeting.Us,Loaded->FlagshipDamage);
	TestTrue(TEXT("Player damage survives"),FMath::IsNearlyEqual(Meeting.Us->HullIntegrity,72.f));
	Replacement->Health = Replacement->MaxHealth - 2.5f;
	Patch->TickComponent(.05f,LEVELTICK_All,nullptr);
	TestEqual(TEXT("Plate remains visible at 90 percent repaired"),Patch->GetRepairStage(),3);
	Replacement->Health = Replacement->MaxHealth;
	Patch->TickComponent(.05f,LEVELTICK_All,nullptr);
	UHullScarComponent::Capture(Replacement,Loaded->Ships[0].Damage);
	TestTrue(TEXT("Clear the repaired record"), Loaded->Ships[0].Damage.Wounds.IsEmpty() && Loaded->Ships[0].Damage.Integrity==1.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkRakingBeam, "Slonk.Combat.RakingBeam", SLONK_TEST_FLAGS)
bool FSlonkRakingBeam::RunTest(const FString&)
{
	FMeeting M(TEXT("SlonkRakingBeam"));
	auto* S = M.Add(EStarshipClass::Miranda,TEXT("Sweep"),FVector(2.,3.,0.),68);
	S->Hull->bUseAsyncCooking=false;
	S->Rebuild();
	S->bShieldsUp=false;
	auto* Beam=M.World->SpawnActor<APhaserBeam>();
	auto Fire = [&](double X)
	{
		const FVector Aim=S->GetActorLocation()+FVector(X,-.1,0.)*S->SizeCm;
		FHitResult Hit;
		if (!S->Hull->LineTraceComponent(Hit,Aim+FVector::UpVector*S->SizeCm,Aim-FVector::UpVector*S->SizeCm,
			FCollisionQueryParams(SCENE_QUERY_STAT(BeamTest),true))) { return false; }
		Beam->ApplyHit(S,1.f,FVector::DownVector,Hit,nullptr,nullptr);
		return true;
	};
	for (int32 i=0;i<8;++i) { if (!TestTrue(TEXT("Contact on saucer"),Fire(.167+i*.006))) { return false; } }
	FHullDamage Scars;
	UHullScarComponent::Capture(S,Scars);
	double Distance=0.;
	for (const auto& W : Scars.Wounds) { Distance+=W.CutLength; }
	TestTrue(TEXT("Swept contact, not isolated dots"),Distance>.029*S->SizeCm);
	S->bShieldsUp=true;
	S->Shields=20.f;
	Fire(.216);
	S->bShieldsUp=false;
	Fire(.222);
	Fire(.308);
	FHullDamage After;
	UHullScarComponent::Capture(S,After);
	double Length=0.;
	for (const auto& W : After.Wounds) { Length+=W.CutLength; }
	TestTrue(TEXT("Shield and aim jump interrupt the trench"),FMath::IsNearlyEqual(Distance,Length,.01));
	auto* Loaded=M.Add(EStarshipClass::Miranda,TEXT("Sweep reloaded"),FVector(4.,2.,0.),68);
	Loaded->SetActorRotation(FRotator(-20.,70.,14.));
	UHullScarComponent::Restore(Loaded,Scars);
	FHullDamage Rebuilt;
	UHullScarComponent::Capture(Loaded,Rebuilt);
	double Restored=0.;
	for (const auto& W : Rebuilt.Wounds) { Restored+=W.CutLength; }
	TestTrue(TEXT("Cold cuts preserve local lengths"),FMath::IsNearlyEqual(Distance,Restored,.01));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkContainment, "Slonk.Combat.Containment", SLONK_TEST_FLAGS)
bool FSlonkContainment::RunTest(const FString&)
{
	FMeeting M(TEXT("SlonkContainment"));
	for (bool bCore : {false,true})
	{
		auto* S=M.Add(EStarshipClass::Constitution,TEXT("Failure"),FVector(bCore?8.:4.,0.,0.),68);
		S->Hull->bUseAsyncCooking=false;
		S->Rebuild();
		S->bCanWarp=true;
		if (!TestEqual(TEXT("Generated drives"),S->DriveZones.Num(),2)) { return false; }
		for (const auto& Axis : S->DriveZones)
		{
			TestEqual(TEXT("Separate nacelle and pylon geometry"),Axis.Structure.Num(),2);
			for (const auto& Range : Axis.Structure) { TestTrue(TEXT("Nonempty face range"),Range.X<Range.Y); }
		}
		FHitResult Hit;
		Hit.ImpactPoint=S->GetActorLocation()+(bCore ? S->CoreLocation() : FVector(.23,0.,.02)*S->SizeCm)-FVector(0.,.055*S->SizeCm,0.);
		const float Lethal = S->MaxHealth+10.f;
		const FPointDamageEvent Shot(Lethal,Hit,FVector::RightVector,nullptr);
		S->bShieldsUp=true;
		S->Shields=Lethal;
		S->TakeHit(Lethal,Shot,nullptr);
		TestFalse(TEXT("Shields prevent rupture"),S->IsDying());
		S->TakeHit(Lethal,Shot,nullptr);
		TestTrue(TEXT("Lethal penetration"),S->IsDying());
		TestEqual(TEXT("Only a core trajectory ruptures containment"),S->HasContainmentFailure(),bCore);
	}
	auto* Scripted=M.Add(EStarshipClass::Ktinga,TEXT("Scripted"),FVector(10.,0.,0.));
	Scripted->FailContainment();
	TestTrue(TEXT("Explicit failure"),Scripted->IsDying() && Scripted->HasContainmentFailure());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkFieldRepair, "Slonk.Combat.StationRepair", SLONK_TEST_FLAGS)
bool FSlonkFieldRepair::RunTest(const FString&)
{
	FMeeting M(TEXT("SlonkStationRepair"));
	auto* S=M.Us;
	auto* Team=S->Systems.Get();
	Team->RestoreDamage(true, {});
	FHullDamage Disabled;
	UHullScarComponent::Capture(S, Disabled);
	Team->RestoreDamage(false, {});
	UHullScarComponent::Restore(S, Disabled);
	TestTrue(TEXT("Disabled systems restored independently of plating"), Team->IsCrippled() && !Disabled.SystemIntegrity.IsEmpty());
	Team->RestoreDamage(false, {});
	FHullDamage Damage;
	Damage.Integrity=.40f;
	auto& W=Damage.Wounds.AddDefaulted_GetRef();
	W.Local=FVector(-1270.,-1450.,-1520.);
	W.Orientation=FVector::RightVector.Rotation().Quaternion();
	W.bCrater=true;
	W.Energy=60.f;
	W.Radius=1810.f;
	UHullScarComponent::Restore(S,Damage);
	auto* Mark=S->FindComponentByClass<UHullScarComponent>();
	if (!TestNotNull(TEXT("Hull breach"),Mark)) { return false; }
	Team->RepairPerSecond=1.f;
	auto Advance=[&](float Seconds)
	{
		// GameClock clamps a hitch. Step through the requested simulated interval.
		constexpr float Step = .05f;
		for (int32 i=0; i<FMath::RoundToInt(Seconds/Step); ++i)
		{
			Team->TickComponent(Step,LEVELTICK_All,nullptr);
			if (IsValid(Mark)) { Mark->TickComponent(Step,LEVELTICK_All,nullptr); }
		}
	};
	Advance(5.f);
	TestEqual(TEXT("Field ceiling"),S->HullIntegrity,95.f);
	TestEqual(TEXT("Full cover stays in space"),Mark->GetRepairStage(),3);
	FHullDamage Saved;
	UHullScarComponent::Capture(S,Saved);
	TestTrue(TEXT("Plates retained in fleet state"),Saved.Wounds.Num()==1 && Saved.Wounds[0].Coverage>.2f);
	auto* Station=M.World->SpawnActor<ASpaceStation>(FVector(2.e5,0.,0.),FRotator::ZeroRotator);
	Team->ResupplySeconds=12.f;
	if (!TestTrue(TEXT("Station takes ship"),Team->BeginResupply())) { return false; }
	Advance(8.f);
	TestEqual(TEXT("Await completion"),S->HullIntegrity,95.f);
	Station->SetActorLocation(FVector(1.e8,0.,0.));
	Advance(6.f);
	TestFalse(TEXT("Break off on leaving station"),Team->IsResupplying());
	TestEqual(TEXT("Interrupted service retains plates"),S->HullIntegrity,95.f);
	Station->SetActorLocation(FVector(2.e5,0.,0.));
	TestTrue(TEXT("Return for service"),Team->BeginResupply());
	Advance(15.f);
	TestEqual(TEXT("Station restores integrity"),S->HullIntegrity,100.f);
	TestNull(TEXT("Finish replaces plates"),S->FindComponentByClass<UHullScarComponent>());
	Damage.Integrity=.98f;
	UHullScarComponent::Restore(S,Damage);
	Mark=S->FindComponentByClass<UHullScarComponent>();
	if (!TestNotNull(TEXT("Small wound restored"),Mark)) { return false; }
	Advance(3.f);
	TestTrue(TEXT("Minor damage stays above the field limit"),FMath::IsNearlyEqual(S->HullIntegrity,98.f,.01f));
	TestEqual(TEXT("Minor breach is sealed without a free refit"),Mark->GetRepairStage(),3);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkDriveFailure, "Slonk.Combat.DriveFailure", SLONK_TEST_FLAGS)
bool FSlonkDriveFailure::RunTest(const FString&)
{
	FMeeting Meeting(TEXT("SlonkDriveFailure"));
	int32 Seed = 23;
	for (auto Family : {EStarshipClass::Miranda,EStarshipClass::Constitution,EStarshipClass::Excelsior,
		EStarshipClass::D7,EStarshipClass::Ktinga,EStarshipClass::KtingaFlagship})
	{
		auto* Ship = Meeting.Add(Family,TEXT("Engine"),FVector(Seed,2.,0.),Seed);
		++Seed;
		Ship->Hull->bUseAsyncCooking = false;
		Ship->Rebuild();
		if (!TestEqual(TEXT("Two distinct engine zones"),Ship->DriveZones.Num(),2)) { return false; }
		FHullDamage Record;
		Record.Integrity = .6f;
		auto& Wound = Record.Wounds.AddDefaulted_GetRef();
		const auto& Axis = Ship->DriveZones[0];
		Wound.Local = (Axis.A + Axis.B)*.5;
		Wound.Energy = 45.f;
		Wound.Radius = 580.f;
		for (int32 I = 1; I < 16; ++I)
		{
			auto& Scratch = Record.Wounds.AddDefaulted_GetRef();
			Scratch.Local = FVector(I * 20., 0., 0.);
			Scratch.Energy = 1.f;
			Scratch.Radius = 10.f;
		}
		UHullScarComponent::Restore(Ship,Record);
		auto* Mark = Ship->FindComponentByClass<UHullScarComponent>();
		if (!TestNotNull(TEXT("Restored damaged drive"),Mark)) { return false; }
		const float Single = UHullScarComponent::Thrust(Ship);
		TestTrue(TEXT("One engine affected"),Single >= .549f && Single < 1.f);
		TestFalse(TEXT("Reload never reignites fire"),Mark->IsBurning());
		UHullScarComponent::Strike(Ship->Hull, Ship->GetActorLocation() + FVector(0,0,800), FVector::UpVector, 2.f, false, nullptr);
		{
			FHullDamage Capped;
			UHullScarComponent::Capture(Ship, Capped);
			TestEqual(TEXT("Wound budget maintained"), Capped.Wounds.Num(), 16);
			TestEqual(TEXT("A fresh scratch cannot repair the drive"), UHullScarComponent::Thrust(Ship), Single);
		}
		auto* Lamps = Cast<UMaterialInstanceDynamic>(Ship->Glow->GetMaterial(1));
		if (!TestNotNull(TEXT("Separate engine lighting"),Lamps)) { return false; }
		const FHashedMaterialParameterInfo Mask(TEXT("DamageFault"));
		FLinearColor Fault;
		TestTrue(TEXT("One lighting fault follows the drive"),
			Lamps->GetVectorParameterValue(Mask,Fault) && FMath::IsNearlyEqual(1.f-.45f*Fault.R,Single)
			&& Fault.G==0.f && Fault.B==0.f && Fault.A==0.f);
		Ship->Health = Ship->MaxHealth*.92f;
		Mark->TickComponent(.25f,LEVELTICK_All,nullptr);
		TestTrue(TEXT("Temporary repairs restore most output"),UHullScarComponent::Thrust(Ship)>Single);
		Ship->Health = Ship->MaxHealth;
		Mark->TickComponent(.25f,LEVELTICK_All,nullptr);
		TestEqual(TEXT("Full repair restores thrust"),UHullScarComponent::Thrust(Ship),1.f);
		TestTrue(TEXT("Full repair clears the lighting mask"),
			Lamps->GetVectorParameterValue(Mask,Fault) && Fault == FLinearColor::Transparent);
	}
	FHullDamage Flagship;
	Flagship.Integrity = .7f;
	for (double Y : {-3670.,3670.})
	{
		auto& Wound = Flagship.Wounds.AddDefaulted_GetRef();
		Wound.Local = FVector(-8700.,Y,2400.);
		Wound.Energy = 45.f;
		Wound.Radius = 510.f;
	}
	UHullScarComponent::Restore(Meeting.Us,Flagship);
	TestTrue(TEXT("Flagship retains some control"),UHullScarComponent::Thrust(Meeting.Us) >= .099f && UHullScarComponent::Thrust(Meeting.Us) < .90f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkBreachRestore, "Slonk.Combat.ColdBreach", SLONK_TEST_FLAGS)
bool FSlonkBreachRestore::RunTest(const FString&)
{
	FMeeting Meeting(TEXT("SlonkColdBreach"));
	auto* Ship = Meeting.Add(EStarshipClass::Miranda, TEXT("Cold hull"), FVector(-2.,3.,0.), 68);
	Ship->Hull->bUseAsyncCooking = false;
	Ship->Rebuild();
	FHullDamage Saved;
	Saved.Integrity = .5f;
	auto& Wound = Saved.Wounds.AddDefaulted_GetRef();
	Wound.bCrater = true;
	Wound.Local = FVector(4200.,-1100.,780.);
	Wound.Orientation = FVector::DownVector.Rotation().Quaternion();
	Wound.Radius = 1900.f;
	Wound.Energy = 60.f;
	UHullScarComponent::Restore(Ship,Saved);
	auto* Scar = Ship->FindComponentByClass<UHullScarComponent>();
	if (!TestNotNull(TEXT("Reconstructed breach"),Scar)) { return false; }
	TestFalse(TEXT("Load never replays decompression"),Scar->IsVenting());
	TestEqual(TEXT("Large impact reaches third panel"),Scar->GetSpreadSteps(),3);
	Scar->TickComponent(2.f,LEVELTICK_All,nullptr);
	TestTrue(TEXT("No extra hull loss during visual propagation"), FMath::IsNearlyEqual(Ship->Health,.5f*Ship->MaxHealth));
	Ship->Health = Ship->MaxHealth*.625f;
	Scar->TickComponent(.1f,LEVELTICK_All,nullptr);
	TestEqual(TEXT("Outer plates repaired first"),Scar->GetSpreadSteps(),1);
	Ship->Health = Ship->MaxHealth*.75f;
	Scar->TickComponent(.1f,LEVELTICK_All,nullptr);
	TestEqual(TEXT("Sealed breach has no displaced neighbours"),Scar->GetSpreadSteps(),0);
	TestFalse(TEXT("Patch remains cold"),Scar->IsVenting());
	UHullScarComponent::Capture(Ship,Saved);
	if (!TestEqual(TEXT("A chain stays one wound"),Saved.Wounds.Num(),1)) { return false; }
	TestEqual(TEXT("Coverage remains on the parent"),Saved.Wounds[0].Coverage,.5f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkConductShields, "Slonk.Conduct.Shields", SLONK_TEST_FLAGS)
bool FSlonkConductShields::RunTest(const FString&)
{
	FMeeting M(TEXT("SlonkConductShields"));
	AProceduralStarship* S = M.Add(EStarshipClass::Miranda, TEXT("USS Test"), FVector(5000.0, 0.0, 0.0));
	const float Hull = S->Health, Shields = S->Shields;
	TestTrue(*FString::Printf(TEXT("Fitted out by her class: hull %.0f, shields %.0f"), Hull, Shields), Hull > 500.f && Shields > 500.f && S->MaxHealth == Hull);
	M.Hit(S, 50.f, S);
	TestTrue(TEXT("With the shields down the hull has it"), S->Health == Hull - 50.f && S->Shields == Shields);
	S->bShieldsUp = true; M.Hit(S, 50.f, S);
	TestTrue(TEXT("With them up they do"), S->Health == Hull - 50.f && S->Shields == Shields - 50.f);
	M.Hit(S, Shields, S);
	TestTrue(TEXT("What they cannot stop goes through"), S->Shields == 0.f && FMath::IsNearlyEqual(S->Health, Hull - 100.f, 0.1f));
	M.Run(7.f); TestEqual(TEXT("Not back yet"), S->Shields, 0.f);
	M.Run(40.f); TestTrue(*FString::Printf(TEXT("Coming back, slowly: %.0f"), S->Shields), S->Shields > Shields * 0.1f && S->Shields < Shields * 0.5f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkConductFight, "Slonk.Conduct.Fight", SLONK_TEST_FLAGS)
bool FSlonkConductFight::RunTest(const FString&)
{
	// A Klingon that we fire on comes for us, fires, and is talked out of it.
	FMeeting M(TEXT("SlonkConductFight"));
	AProceduralStarship* S = M.Add(EStarshipClass::D7, TEXT("Qor'vath"), FVector(120.0, 30.0, 0.0));
	M.Run(10.f);
	TestTrue(TEXT("Left alone she minds her own business"), M.Mood(S) == EMood::Calm && S->GetPosture() == EVesselPosture::Passive && M.Said(TEXT("Klingon")) == 0);
	M.Hit(S, 30.f); M.Run(1.f);
	TestTrue(TEXT("Fired on, she fights"), M.Mood(S) == EMood::Fighting && S->GetPosture() == EVesselPosture::Charging && S->bShieldsUp);
	TestTrue(TEXT("and says so"), M.Said(TEXT("Klingon")) == 1);
	TestTrue(TEXT("We began it"), S->bWeBegan && S->LossExperience(true).Tag == TEXT("Combat.StrangerLost"));
	double Nearest = 1.0e9, Fastest = 0.0; float Firing = 0.f, First = 0.f, T = 0.f; bool bThrough = false;
	M.Run(90.f, [&]() { T += 0.05f; Nearest = FMath::Min(Nearest, M.Km(S)); Fastest = FMath::Max(Fastest, S->Velocity.Size() / 1.0e5); if (S->GetPosture() == EVesselPosture::Firing) { Firing += 0.05f; if (First == 0.f) { First = T; } } bThrough |= M.Km(S) * 1.0e5 < S->GetBoundingRadiusCm() + 1.0e4; });
	AddInfo(FString::Printf(TEXT("Nearest %.1f km, fastest %.1f km/s, first fired after %.0f s, firing for %.0f s of 90; now at %.1f km"), Nearest, Fastest, First, Firing, M.Km(S)));
	TestTrue(TEXT("She came in"), Nearest < 8.0 && !bThrough);
	TestTrue(TEXT("and opened fire"), First > 3.f && First < 60.f && Firing > 10.f);
	S->bHasHitUs = true;
	TestTrue(TEXT("We hail her"), S->Conduct->CanHail(EHail::Peace) && S->Conduct->OddsOf(EHail::Peace, 0.8f) > 0.f && UShipConductComponent::AboutUs(M.Us) == S->Conduct);
	TestTrue(TEXT("and she takes it"), S->Conduct->Hail(EHail::Peace, 0.f, 0.8f));
	TestTrue(TEXT("Over and done with"), M.Mood(S) == EMood::Calm && !S->bHasHitUs && !S->bWeBegan && S->GetPosture() == EVesselPosture::Passive && !UShipConductComponent::AboutUs(M.Us));
	M.Run(20.f); TestTrue(TEXT("and it stays so"), M.Mood(S) == EMood::Calm);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkConductHelp, "Slonk.Conduct.Help", SLONK_TEST_FLAGS)
bool FSlonkConductHelp::RunTest(const FString&)
{
	// A freighter runs and calls; a starship near by takes it up with us, and one of another people does not.
	FMeeting M(TEXT("SlonkConductHelp"));
	AProceduralStarship* Trader = M.Add(EStarshipClass::Freighter, TEXT("Long Haul"), FVector(40.0, 0.0, 0.0)), *Patrol = M.Add(EStarshipClass::Miranda, TEXT("USS Reliance"), FVector(200.0, 100.0, 0.0)), *D7 = M.Add(EStarshipClass::D7, TEXT("Jaghar"), FVector(-150.0, 0.0, 0.0));
	AProceduralStarship* Event = M.Add(EStarshipClass::Excelsior, TEXT("A mission's ship"), FVector(0.0, 90.0, 0.0)); Event->bStays = true;
	M.Run(1.f); M.Hit(Trader, 40.f); M.Run(2.f);
	TestTrue(TEXT("She runs"), M.Mood(Trader) == EMood::Leaving && M.Said(TEXT("Long Haul")) == 1);
	TestTrue(TEXT("The patrol has something to say"), M.Mood(Patrol) == EMood::Warning && M.Said(TEXT("USS Reliance")) == 1);
	TestTrue(TEXT("The Klingon has not"), M.Mood(D7) == EMood::Calm);
	TestTrue(TEXT("nor the one that is there for something else"), M.Mood(Event) == EMood::Calm);
	const double Was = M.Km(Trader); M.Run(6.f); TestTrue(*FString::Printf(TEXT("Getting away, %.0f km and then %.0f"), Was, M.Km(Trader)), M.Km(Trader) > Was + 1.0);
	for (int32 k = 0; k < 6; ++k) { M.Hit(Patrol, 40.f); M.Run(1.f); }
	TestTrue(TEXT("Fired on herself, and again, the patrol fights"), M.Mood(Patrol) == EMood::Fighting);
	const FVector At = Event->GetActorLocation(); for (int32 k = 0; k < 6; ++k) { M.Hit(Event, 40.f); M.Run(1.f); }
	TestTrue(TEXT("The mission's ship fights where she lies"), M.Mood(Event) == EMood::Fighting && Event->GetActorLocation().Equals(At, 1.0));
	M.Run(12.f);
	TestTrue(TEXT("and those who never wanted it leave off when we do"), M.Mood(Event) == EMood::Calm && M.Mood(Patrol) == EMood::Calm);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkConductOthers, "Slonk.Conduct.Others", SLONK_TEST_FLAGS)
bool FSlonkConductOthers::RunTest(const FString&)
{
	// Two others at each other: it is flown, fired and ended without us.
	FMeeting M(TEXT("SlonkConductOthers"));
	AProceduralStarship* D7 = M.Add(EStarshipClass::D7, TEXT("Mek'tal"), FVector(1000.0, 0.0, 0.0), 3), *Fleet = M.Add(EStarshipClass::Constitution, TEXT("USS Potemkin"), FVector(1060.0, 0.0, 0.0), 5);
	D7->Conduct->SetFoe(Fleet); M.Hit(D7, 200.f, Fleet); for (int32 k = 0; k < 4; ++k) { M.Hit(Fleet, 60.f, D7); M.Run(1.f); }
	TestTrue(TEXT("Both at it"), M.Mood(D7) == EMood::Fighting && M.Mood(Fleet) == EMood::Fighting && D7->Conduct->GetFoe() == Fleet && Fleet->Conduct->GetFoe() == D7);
	double Closest = 1.0e9; float T = 0.f, Over = 0.f, Hers = 1.f, Ours = 1.f;
	M.Run(400.f, [&]() { T += 0.05f; if (!IsValid(D7) || !IsValid(Fleet)) { return; } if (Over == 0.f) { Closest = FMath::Min(Closest, FVector::Dist(D7->GetActorLocation(), Fleet->GetActorLocation())); } if (Over == 0.f && (M.Mood(D7) != EMood::Fighting || M.Mood(Fleet) != EMood::Fighting)) { Over = T; Hers = D7->Health / D7->MaxHealth; Ours = Fleet->Health / Fleet->MaxHealth; } });
	AddInfo(FString::Printf(TEXT("Over after %.0f s; nearest %.1f km; the Klingon's hull %.0f%%, ours %.0f%%"), Over, Closest / 1.0e5, 100.f * Hers, 100.f * Ours));
	TestTrue(TEXT("They hurt each other"), Hers < 0.79f && Ours < 0.9f);
	TestTrue(TEXT("and it ended"), Over > 20.f && Over < 399.f);
	TestTrue(TEXT("Never one through the other"), Closest > D7->GetBoundingRadiusCm() + Fleet->GetBoundingRadiusCm());
	TestEqual(TEXT("None of it said to us"), M.Said(TEXT("Klingon")) + M.Said(TEXT("Potemkin")), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkStanding, "Slonk.Conduct.Standing", SLONK_TEST_FLAGS)
bool FSlonkStanding::RunTest(const FString&)
{
	using namespace SlonkPowers;
	FMeeting M(TEXT("SlonkStanding"));
	UStandingSubsystem* St = NewObject<UStandingSubsystem>(NewObject<UGameInstance>()); St->InitForTest(8000.0);
	AProceduralStarship* D7 = M.Add(EStarshipClass::D7, TEXT("Qor'vath"), FVector(100.0, 0.0, 0.0)), *Other = M.Add(EStarshipClass::Ktinga, TEXT("Jaghar"), FVector(200.0, 0.0, 0.0)), *Raider = M.Add(EStarshipClass::OrionPirate, TEXT("Fair Share"), FVector(300.0, 0.0, 0.0));
	const float First = St->With(TEXT("Klingon"));
	TestTrue(TEXT("Klingons to begin with"), First < -0.1f && First > -0.5f && St->WithShip(*D7) == First);
	St->Note(EShipDeed::FiredOn, *D7, TEXT("Sol"));
	TestTrue(*FString::Printf(TEXT("Fired on: her people %.2f, herself %.2f, another of them %.2f"), St->With(TEXT("Klingon")), St->WithShip(*D7), St->WithShip(*Other)), St->With(TEXT("Klingon")) < First && St->WithShip(*D7) < St->WithShip(*Other) - 0.3f);
	TestEqual(TEXT("Nothing to the Orions"), St->With(TEXT("Orion")), FirstRegard(TEXT("Orion")));
	const FShipMemory* R = St->Remembers(TEXT("Qor'vath"));
	TestTrue(TEXT("She is remembered"), R && R->System == TEXT("Sol") && R->Times == 1 && !R->bLost && R->Class == (uint8)EStarshipClass::D7);
	St->Note(EShipDeed::Spared, *Raider, TEXT("Sirius"));
	TestTrue(TEXT("One let go is a friend of sorts"), St->WithShip(*Raider) > 0.4f);
	// A kindness counts once in a day, whatever comes between; and for less from whoever made it needful.
	{
		const float Once = St->WithShip(*Raider); St->Note(EShipDeed::Talked, *Raider, TEXT("Sirius")); const float Twice = St->WithShip(*Raider);
		TestTrue(TEXT("Another kindness is another"), Twice > Once + 0.1f || Twice >= 1.f);
		const float People = St->With(TEXT("Orion")); St->Note(EShipDeed::Spared, *Raider, TEXT("Sirius")); St->Note(EShipDeed::Talked, *Raider, TEXT("Sirius"));
		TestTrue(TEXT("Both of them again are neither"), St->With(TEXT("Orion")) == People && St->WithShip(*Raider) == Twice);
		St->SetStardateForTest(8001.5); St->Note(EShipDeed::Spared, *Raider, TEXT("Sirius")); TestTrue(TEXT("till another day"), St->With(TEXT("Orion")) > People); St->SetStardateForTest(8000.0);
		AProceduralStarship* A = M.Add(EStarshipClass::VulcanCruiser, TEXT("T'Lar"), FVector(400.0, 0.0, 0.0)), *B = M.Add(EStarshipClass::VulcanCruiser, TEXT("Suurok"), FVector(500.0, 0.0, 0.0)); B->bWeBegan = true;
		St->Note(EShipDeed::Spared, *A, TEXT("Sol")); St->Note(EShipDeed::Spared, *B, TEXT("Sol")); const float Full = St->Remembers(TEXT("T'Lar"))->Regard, Less = St->Remembers(TEXT("Suurok"))->Regard;
		TestTrue(*FString::Printf(TEXT("Mercy from whoever began it: %.2f, and else %.2f"), Less, Full), FMath::IsNearlyEqual(Less, Full * 0.4f, 0.001f) && Full > 0.f);
	}
	const float Low = St->With(TEXT("Klingon")); St->SetStardateForTest(8000.0 + HalfBack);
	TestEqual(TEXT("Half of it forgotten in time"), St->With(TEXT("Klingon")), (Low + First) * 0.5f, 0.01f);
	St->Note(EShipDeed::Murdered, *Other, TEXT("Sol"));
	TestTrue(TEXT("Not soon forgiven"), St->With(TEXT("Klingon")) < -0.7f && St->Remembers(TEXT("Jaghar"))->bLost);

	// Whose space is whose: nobody's at home, and an empire to either side.
	int32 K = 0, Ro = 0, None = 0; FRandomStream Rng(4);
	for (int32 i = 0; i < 2000; ++i) { const EPower P = Holder(Rng.GetUnitVector() * 20.0); K += P == EPower::Klingon; Ro += P == EPower::Romulan; None += P == EPower::None; }
	TestTrue(*FString::Printf(TEXT("Klingon %d, Romulan %d, nobody's %d"), K, Ro, None), K > 300 && Ro > 300 && None > 800 && Holder(FVector(4.0, 1.0, 0.0)) == EPower::None);
	TSet<FString> Names; for (int32 i = 0; i < 200; ++i) { Names.Add(ShipName(EStarshipClass::D7, i)); }
	TestTrue(TEXT("Names of their own, the same each time"), Names.Num() >= 15 && ShipName(EStarshipClass::D7, 5) == ShipName(EStarshipClass::D7, 5) && ShipName(EStarshipClass::Miranda, 5).IsEmpty());
	TestTrue(TEXT("Sides"), AreTogether(*D7, *Other) && !AreTogether(*D7, *Raider));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkConductDeeds, "Slonk.Conduct.Deeds", SLONK_TEST_FLAGS)
bool FSlonkConductDeeds::RunTest(const FString&)
{
	// What is written down of a meeting, and that nothing is which did not happen.
	UStandingSubsystem* St = NewObject<UStandingSubsystem>(NewObject<UGameInstance>()); St->InitForTest(8000.0); UStandingSubsystem::StandIn = St;
	auto Last = [St](const TCHAR* Name) { const FShipMemory* R = St->Remembers(Name); return R ? (int32)R->LastDeed : -1; };
	auto Torpedoes = [](const FMeeting& M) { int32 N = 0; for (TActorIterator<APhotonTorpedo> It(M.World); It; ++It) { N += IsValid(*It) ? 1 : 0; } return N; };
	{
		// A threat taken back is no kindness.
		FMeeting M(TEXT("SlonkDeedsThreat")); AProceduralStarship* S = M.Add(EStarshipClass::Constitution, TEXT("USS Potemkin"), FVector(60.0, 0.0, 0.0));
		M.Run(1.f); M.Us->Weapons->LockedTarget = S; M.Run(6.f); TestTrue(TEXT("She asks why"), M.Mood(S) == EMood::Warning); M.Us->Weapons->LockedTarget = nullptr;
		TestTrue(TEXT("We say we mean no harm"), S->Conduct->Hail(EHail::Peace, 0.f, 0.8f) && M.Mood(S) == EMood::Calm); TestEqual(TEXT("and nothing is made of it"), Last(TEXT("USS Potemkin")), -1);
	}
	{
		// Fired on, and talked round, with one of ours still in flight and one of hers.
		FMeeting M(TEXT("SlonkDeedsPeace")); AProceduralStarship* S = M.Add(EStarshipClass::D7, TEXT("Qor'vath"), FVector(30.0, 0.0, 0.0));
		M.Us->Weapons->LockedTarget = S; M.Us->Weapons->TickComponent(0.05f, LEVELTICK_All, nullptr); TestTrue(TEXT("One of ours is on its way"), M.Us->Weapons->FireTorpedo());
		M.Hit(S, 30.f); M.Run(1.f); TestTrue(TEXT("She fights"), M.Mood(S) == EMood::Fighting); TestEqual(TEXT("fired on"), Last(TEXT("Qor'vath")), (int32)EShipDeed::FiredOn);
		FActorSpawnParameters P; P.Owner = S; APhotonTorpedo* Hers = M.World->SpawnActor<APhotonTorpedo>(S->GetActorLocation() - FVector(3.0e4, 0.0, 0.0), FRotator::ZeroRotator, P); Hers->Launch(-FVector::ForwardVector, 0.0, M.Us, -FVector::ForwardVector);
		TestTrue(TEXT("Two in flight"), Torpedoes(M) == 2);
		TestTrue(TEXT("She takes our word"), S->Conduct->Hail(EHail::Peace, 0.f, 0.8f)); TestEqual(TEXT("and it is written down"), Last(TEXT("Qor'vath")), (int32)EShipDeed::Talked);
		TestEqual(TEXT("Neither goes any further"), Torpedoes(M), 0);
		M.Run(20.f); TestTrue(TEXT("and it holds"), M.Mood(S) == EMood::Calm && St->Remembers(TEXT("Qor'vath"))->Times == 2);
	}
	{
		// One that strikes with a torpedo of ours on its way to her is not struck by it; let go, she is still one that struck.
		FMeeting M(TEXT("SlonkDeedsSpared")); AProceduralStarship* S = M.Add(EStarshipClass::OrionPirate, TEXT("Fair Share"), FVector(30.0, 0.0, 0.0));
		M.Hit(S, 10.f); M.Run(0.5f); M.Us->Weapons->LockedTarget = S; M.Us->Weapons->TickComponent(0.05f, LEVELTICK_All, nullptr); TestTrue(TEXT("Fired"), M.Us->Weapons->FireTorpedo() && Torpedoes(M) == 1);
		S->Shields = 0.f; S->Health = S->MaxHealth * 0.12f; for (int32 k = 0; k < 20 && M.Mood(S) != EMood::Yielded; ++k) { M.Hit(S, 0.5f); M.Run(0.3f); }
		TestTrue(TEXT("She strikes"), M.Mood(S) == EMood::Yielded && S->HasYielded() && S->HadStruck()); TestEqual(TEXT("and it is called off"), Torpedoes(M), 0);
		M.Us->Weapons->LockedTarget = nullptr; M.Run(63.f);
		TestTrue(TEXT("Let go"), M.Mood(S) == EMood::Leaving); TestEqual(TEXT("which is written down"), Last(TEXT("Fair Share")), (int32)EShipDeed::Spared);
		// (Though it had been she who began it.)
		S->bWeBegan = false; S->bHasHitUs = true;
		TestTrue(TEXT("She is nobody's prisoner now, and to shoot her would be murder"), !S->HasYielded() && S->HadStruck() && S->LossDeed() == EShipDeed::Murdered && S->LossExperience(true).Tag != TEXT("Combat.EnemyDestroyed"));
	}
	{
		// Fired on after she has struck, she runs, and is not at our mercy any more; but she struck.
		FMeeting M(TEXT("SlonkDeedsBetrayed")); AProceduralStarship* S = M.Add(EStarshipClass::OrionPirate, TEXT("Even Odds"), FVector(30.0, 0.0, 0.0));
		S->Shields = 0.f; S->Health = S->MaxHealth * 0.12f; for (int32 k = 0; k < 20 && M.Mood(S) != EMood::Yielded; ++k) { M.Hit(S, 0.5f); M.Run(0.3f); }
		M.Run(3.f); M.Hit(S, 0.5f); M.Run(0.5f); TestTrue(TEXT("She runs, with her shields up"), M.Mood(S) == EMood::Leaving && !S->HasYielded() && S->HadStruck());
	}
	{
		// A shot fired into a warning is not called back because she has thought no more of it; and one who never struck is an enemy like another.
		FMeeting M(TEXT("SlonkDeedsShot")); AProceduralStarship* S = M.Add(EStarshipClass::Constitution, TEXT("USS Farragut"), FVector(30.0, 0.0, 0.0));
		M.Us->Weapons->LockedTarget = S; M.Run(6.f); TestTrue(TEXT("She asks why"), M.Mood(S) == EMood::Warning);
		M.Us->Weapons->TickComponent(0.05f, LEVELTICK_All, nullptr); TestTrue(TEXT("We fire"), M.Us->Weapons->FireTorpedo()); M.Us->Weapons->LockedTarget = nullptr;
		M.Run(8.f); TestTrue(TEXT("She is satisfied, too soon"), M.Mood(S) == EMood::Calm); TestEqual(TEXT("and it is still on its way"), Torpedoes(M), 1);
		TestTrue(TEXT("Not one that struck"), !S->HadStruck() && S->LossDeed() == EShipDeed::Destroyed);
	}
	{
		// Asked to go, by one with a grudge, and gone.
		FMeeting M(TEXT("SlonkDeedsWent")); AProceduralStarship* S = M.Add(EStarshipClass::Ktinga, TEXT("Jaghar"), FVector(150.0, 0.0, 0.0)); St->Note(EShipDeed::FiredOn, *S, TEXT("Sol"));
		M.Run(3.f); TestTrue(TEXT("She wants us further off"), M.Mood(S) == EMood::Warning); M.Us->SetActorLocation(FVector(-900.0e5, 0.0, 0.0)); M.Run(8.f);
		TestTrue(TEXT("and has what she wanted"), M.Mood(S) == EMood::Calm); TestEqual(TEXT("which is to our credit"), Last(TEXT("Jaghar")), (int32)EShipDeed::Withdrew);
	}
	UStandingSubsystem::StandIn = nullptr;
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkConductBeaten, "Slonk.Conduct.Beaten", SLONK_TEST_FLAGS)
bool FSlonkConductBeaten::RunTest(const FString&)
{
	// A lost fight is not the end of the ship: she is crippled, something is taken, and whoever did it goes.
	FMeeting M(TEXT("SlonkConductBeaten"));
	UShipSystemsComponent* Y = M.Us->Systems; Y->bCrewModel = true; M.Us->Weapons->bUnlimitedTorpedoes = false; M.Us->Weapons->TorpedoesCarried = 90;
	AProceduralStarship* S = M.Add(EStarshipClass::Ktinga, TEXT("Jaghar"), FVector(12.0, 4.0, 0.0));
	M.Hit(S, 30.f); M.Run(1.f);
	TestTrue(TEXT("She fights"), M.Mood(S) == EMood::Fighting && !Y->IsCrippled());
	const float Fit = Y->GetCrew().Fit;
	for (int32 k = 0; k < 12; ++k) { M.Us->TakeHit(100.f, FDamageEvent(), S); }
	TestTrue(*FString::Printf(TEXT("Crippled and not lost: hull %.0f"), M.Us->HullIntegrity), Y->IsCrippled() && M.Us->HullIntegrity >= 1.f && M.Us->HullIntegrity < 5.f);
	TestTrue(*FString::Printf(TEXT("People hurt: %.0f of %.0f fit"), Y->GetCrew().Fit, Fit), Y->GetCrew().Fit < Fit - 20.f && Y->GetCrew().Fit > Fit * 0.3f);
	TestEqual(TEXT("Two torpedoes in three taken, once"), M.Us->Weapons->TorpedoesCarried, 30);
	M.Run(2.f);
	TestTrue(TEXT("She has won, says so and goes"), M.Mood(S) == EMood::Leaving && S->GetPosture() == EVesselPosture::Passive && M.Said(TEXT("Klingon")) >= 2);

	// Her own people can mend her so far and no further.
	Y->Stores.SpareParts = 1.f; for (int32 k = 0; k < 20000; ++k) { Y->TickComponent(0.5f, LEVELTICK_All, nullptr); Y->Stores.SpareParts = FMath::Max(Y->Stores.SpareParts, 0.5f); }
	TestTrue(*FString::Printf(TEXT("Mended as far as it goes: phasers %.2f, warp %.2f, hull %.0f"), Y->GetSystem(EShipSystem::Phasers).Integrity, Y->GetSystem(EShipSystem::Warp).Integrity, M.Us->HullIntegrity),
		FMath::IsNearlyEqual(Y->GetSystem(EShipSystem::Phasers).Integrity, 0.25f, 0.01f) && FMath::IsNearlyEqual(Y->GetSystem(EShipSystem::Warp).Integrity, 0.45f, 0.01f) && FMath::IsNearlyEqual(M.Us->HullIntegrity, 40.f, 0.5f));
	TestTrue(TEXT("Still crippled"), Y->IsCrippled());
	// (She can be fired on again, and it is the same defeat.)
	for (int32 k = 0; k < 8; ++k) { M.Us->TakeHit(100.f, FDamageEvent(), S); }
	TestEqual(TEXT("Nothing more taken"), M.Us->Weapons->TorpedoesCarried, 30);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkConductStruck, "Slonk.Conduct.Struck", SLONK_TEST_FLAGS)
bool FSlonkConductStruck::RunTest(const FString&)
{
	// Giving in costs what they came for, and nobody's life.
	FMeeting M(TEXT("SlonkConductStruck"));
	UShipSystemsComponent* Y = M.Us->Systems; Y->Stores.SpareParts = Y->Stores.MedicalSupplies = 1.f;
	// (In a bad way already, or a pirate would think better of it.)
	M.Us->HullIntegrity = 35.f; for (float& F : M.Us->ShieldFacing) { F = 0.f; }
	AProceduralStarship* S = M.Add(EStarshipClass::OrionPirate, TEXT("Fair Share"), FVector(12.0, 4.0, 0.0));
	M.Hit(S, 30.f); M.Run(1.f);
	TestTrue(TEXT("She fights, and will hear it"), M.Mood(S) == EMood::Fighting && S->Conduct->CanHail(EHail::Strike));
	TestTrue(TEXT("We strike"), UShipConductComponent::HailFrom(*M.Us, *S->Conduct, EHail::Strike));
	TestTrue(TEXT("The lockers are the poorer"), FMath::IsNearlyEqual(Y->GetStores().SpareParts, 0.2f, 0.01f) && FMath::IsNearlyEqual(Y->GetStores().MedicalSupplies, 0.2f, 0.01f));
	TestTrue(TEXT("and that is all"), !Y->IsCrippled() && M.Us->HullIntegrity == 35.f);
	TestTrue(TEXT("She goes"), M.Mood(S) == EMood::Leaving);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkConductStation, "Slonk.Conduct.Station", SLONK_TEST_FLAGS)
bool FSlonkConductStation::RunTest(const FString&)
{
	// A station fired on puts up her shields, says so, and her patrol takes it up.
	FMeeting M(TEXT("SlonkConductStation"));
	ASpaceStation* St = M.World->SpawnActor<ASpaceStation>(FVector(4.0e6, 0.0, 0.0), FRotator::ZeroRotator); St->VesselName = TEXT("Starbase 11"); St->Health = St->MaxHealth;
	AProceduralStarship* Patrol = M.Add(EStarshipClass::Miranda, TEXT("USS Reliance"), FVector(90.0, 60.0, 0.0)), *D7 = M.Add(EStarshipClass::D7, TEXT("Jaghar"), FVector(-150.0, 100.0, 0.0));
	M.Run(1.f);
	for (int32 k = 0; k < 10; ++k) { St->TakeHit(60.f, FDamageEvent(), M.Us); }
	TestTrue(*FString::Printf(TEXT("Her shields have most of it: hull %.0f, shields %.0f"), St->Health, St->Shields), St->bShieldsUp && St->Health > St->MaxHealth - 100.f && St->Shields < St->MaxShields - 400.f);
	TestEqual(TEXT("She says so, once"), M.Said(TEXT("Starbase 11")), 1);
	M.Run(1.f);
	TestTrue(TEXT("The patrol minds"), M.Mood(Patrol) == EMood::Warning && M.Mood(D7) == EMood::Calm);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkConductBeam, "Slonk.Conduct.Beam", SLONK_TEST_FLAGS)
bool FSlonkConductBeam::RunTest(const FString&)
{
	// A beam hits every frame, and her second is a second for all that, however many frames there are to it.
	for (const float Dt : { 1.f / 30.f, 1.f / 120.f })
	{
		FMeeting M(TEXT("SlonkConductBeam"));
		AProceduralStarship* S = M.Add(EStarshipClass::Constitution, TEXT("USS Patience"), FVector(10.0, 0.0, 0.0));
		float Fought = -1.f;
		for (float T = 0.f; T < 8.f && Fought < 0.f; T += Dt) { M.Hit(S, 2.f * Dt); S->Tick(Dt); if (M.Mood(S) == EMood::Fighting) { Fought = T; } }
		TestTrue(*FString::Printf(TEXT("A Starfleet captain under a feather of a beam gives us the time to see our mistake, at %.0f frames a second: %.1f s"), 1.f / Dt, Fought), Fought > 2.f && Fought < 4.f);
	}
	// One that is there for a mission, hit once by mistake, is herself again before long.
	FMeeting M(TEXT("SlonkConductStays"));
	AProceduralStarship* F = M.Add(EStarshipClass::Freighter, TEXT("Good Intent"), FVector(10.0, 0.0, 0.0)); F->bStays = true;
	M.Hit(F, 5.f); M.Run(1.f); TestTrue(TEXT("Hit, a freighter would be gone if she could"), M.Mood(F) == EMood::Leaving);
	M.Run(20.f); TestTrue(TEXT("and gets over it"), M.Mood(F) == EMood::Calm && !UShipConductComponent::AboutUs(M.Us) && M.Km(F) < 11.0);
	// Crippled, we are let be; and firing on somebody all the same, we are not.
	AProceduralStarship* K = M.Add(EStarshipClass::D7, TEXT("Jaghar"), FVector(0.0, 12.0, 0.0));
	M.Us->Systems->Beaten(*K, false); M.Us->HullIntegrity = 40.f;
	M.Hit(K, 20.f); M.Run(3.f); TestTrue(TEXT("A crippled ship that fires is fought"), M.Mood(K) == EMood::Fighting);
	M.Us->HullIntegrity = 1.f; M.Run(0.5f); TestTrue(TEXT("till she has nothing left"), M.Mood(K) == EMood::Leaving);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkConductArrives, "Slonk.Conduct.Arrives", SLONK_TEST_FLAGS)
bool FSlonkConductArrives::RunTest(const FString&)
{
	// Out of warp close to us and with something to say about it, she is all the way out before she says it.
	FMeeting M(TEXT("SlonkConductArrives"));
	AProceduralStarship* K = M.Add(EStarshipClass::D7, TEXT("Jaghar"), FVector(1.0e8, 0.0, 0.0));
	M.Us->Weapons->LockedTarget = K;
	K->WarpTo(FVector(6.0e6, 0.0, 0.0));
	auto Fly = [&](float Seconds) { for (float T = 0.f; T < Seconds; T += 0.05f) { UGameClockSubsystem::Get(M.World)->PassForTest(0.05); K->Tick(0.05f); } };
	for (int32 i = 0; i < 40 && K->IsInWarp(); ++i) { Fly(5.f); }
	TestFalse(TEXT("She is here"), K->IsInWarp()); TestTrue(*FString::Printf(TEXT("and near: %.0f km"), M.Km(K)), M.Km(K) < 100.0);
	M.Us->Weapons->LockedTarget = K; Fly(8.f);
	TestTrue(TEXT("She has something to say"), M.Mood(K) == EMood::Warning);
	TestTrue(TEXT("and has come all the way out of warp"), K->GetWarpPhase() != EShipWarpPhase::Arriving);

	// Those who come by go again, whatever was between us, and others come.
	ASpaceTraffic* Traffic = M.World->SpawnActor<ASpaceTraffic>(); FRandomStream Rng(5);
	AProceduralStarship* V = Traffic->CallVisitor(*M.Us, Rng, nullptr, EStarshipClass::OrionPirate);
	if (!TestNotNull(TEXT("Somebody comes"), V)) { return false; }
	V->FitOut(); V->RecallTo(FVector(3.0e6, 0.0, 0.0), 1.0e7); M.Hit(V, 20.f);
	int32 Left = 1; float T = 0.f;
	for (; T < 1500.f && Left > 0; T += 0.1f) { UGameClockSubsystem::Get(M.World)->PassForTest(0.1); if (IsValid(V)) { V->Tick(0.1f); } Traffic->TickVisitors(0.1f); Left = Traffic->NumVisitors(); }
	TestEqual(*FString::Printf(TEXT("One we fired on runs, and is gone after %.0f s"), T), Left, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkConductVisitors, "Slonk.Conduct.Visitors", SLONK_TEST_FLAGS)
bool FSlonkConductVisitors::RunTest(const FString&)
{
	using namespace SlonkPowers;
	// Who comes by, by whose space it is.
	FRandomStream Rng(11);
	auto Count = [&](const FVector& Ly) { TMap<EPower, int32> N; for (int32 i = 0; i < 1000; ++i) { N.FindOrAdd(Of(SlonkVisits::Caller(Ly, Rng)))++; } return N; };
	TMap<EPower, int32> Home = Count(FVector(2.0, 1.0, 0.0)), Klingon = Count(FVector(0.35, 0.93, 0.1) * 20.0), Romulan = Count(FVector(-0.8, -0.55, 0.15) * 20.0), Between = Count(FVector(0.0, 0.0, 20.0));
	AddInfo(FString::Printf(TEXT("At home: %d Klingon, %d Romulan, %d Orion; between: %d, %d, %d"), Home.FindRef(EPower::Klingon), Home.FindRef(EPower::Romulan), Home.FindRef(EPower::Orion), Between.FindRef(EPower::Klingon), Between.FindRef(EPower::Romulan), Between.FindRef(EPower::Orion)));
	TestTrue(TEXT("At home, friends"), Home.FindRef(EPower::Klingon) + Home.FindRef(EPower::Romulan) < 80);
	TestTrue(TEXT("In an empire, its own"), Klingon.FindRef(EPower::Klingon) > 600 && Klingon.FindRef(EPower::Romulan) == 0 && Romulan.FindRef(EPower::Romulan) > 800);
	TestTrue(TEXT("Between them, anybody"), Between.FindRef(EPower::Klingon) > 60 && Between.FindRef(EPower::Romulan) > 60 && Between.FindRef(EPower::Orion) > 150 && Between.FindRef(EPower::Starfleet) > 60);

	// Every one of them has something to say of everything that can have passed between us.
	const EShipDeed Deeds[] = { EShipDeed::FiredOn, EShipDeed::DroveThem, EShipDeed::Spared, EShipDeed::Talked, EShipDeed::Withdrew, EShipDeed::BeatUs, EShipDeed::Helped, EShipDeed::Scanned };
	for (int32 v = 0; v < (int32)EVoice::Count; ++v)
	{
		for (const EShipDeed D : Deeds)
		{
			const FString W = SlonkVisits::Recollection((EVoice)v, D, TEXT("at Sirius"));
			const bool bDumb = (EVoice)v == EVoice::Starfleet || ((EVoice)v == EVoice::Stranger && D != EShipDeed::Scanned) || ((EVoice)v == EVoice::Trader && (D == EShipDeed::BeatUs || D == EShipDeed::Scanned));
			TestTrue(*FString::Printf(TEXT("Voice %d of deed %d: %s"), v, (int32)D, *W), bDumb == W.IsEmpty() && !W.Contains(TEXT("{")));
		}
	}

	// Who comes back: not the lost, nor one that has had her say, nor at once, nor Starfleet.
	UStandingSubsystem* St = NewObject<UStandingSubsystem>(NewObject<UGameInstance>()); St->InitForTest(8000.0);
	FMeeting M(TEXT("SlonkConductVisitors"));
	AProceduralStarship* Raider = M.Add(EStarshipClass::OrionPirate, TEXT("Fair Share"), FVector(300.0, 0.0, 0.0)), *Fleet = M.Add(EStarshipClass::Miranda, TEXT("USS Reliance"), FVector(0.0, 300.0, 0.0));
	St->Note(EShipDeed::Spared, *Raider, TEXT("Sirius")); St->Note(EShipDeed::FiredOn, *Fleet, TEXT("Sirius"));
	TestNull(TEXT("Not at once"), SlonkVisits::WhoComesBack(St->GetShips(), 8000.1, TEXT("Sol"), false, Rng));
	const FShipMemory* Back = SlonkVisits::WhoComesBack(St->GetShips(), 8003.0, TEXT("Sol"), false, Rng);
	TestTrue(TEXT("The one we let go"), Back && Back->Name == TEXT("Fair Share"));
	St->Note(EShipDeed::BeatUs, *Raider, TEXT("Sirius")); TestNull(TEXT("One that beat us waits till we are mended"), SlonkVisits::WhoComesBack(St->GetShips(), 8003.0, TEXT("Sol"), true, Rng));
	TestNotNull(TEXT("and then comes"), SlonkVisits::WhoComesBack(St->GetShips(), 8003.0, TEXT("Sol"), false, Rng));
	St->SpokenOf(TEXT("Fair Share")); TestNull(TEXT("and once"), SlonkVisits::WhoComesBack(St->GetShips(), 8003.0, TEXT("Sol"), false, Rng));

	// A ship comes out of the dark, is what was asked for, and passes the time of day.
	ASpaceTraffic* Traffic = M.World->SpawnActor<ASpaceTraffic>();
	AProceduralStarship* Friend = nullptr;
	for (int32 Try = 0; Try < 20 && !(Friend && FVector::Dist(Friend->HomeLocation, M.Us->GetActorLocation()) > 0.0 && Friend->PatrolRadiusCm < 2.0e7); ++Try) { Friend = Traffic->CallVisitor(*M.Us, Rng, nullptr, EStarshipClass::AndorianCruiser); }
	if (!TestNotNull(TEXT("Somebody comes"), Friend)) { return false; }
	TestTrue(TEXT("under a name of her own, at warp"), Friend->GetBuiltClass() == EStarshipClass::AndorianCruiser && !Friend->GetDisplayName().IsEmpty() && Friend->IsInWarp());
	const FShipMemory Again = *Back; const int32 HerSeed = Raider->Seed;
	TestNull(TEXT("Nobody comes who is here already"), Traffic->CallVisitor(*M.Us, Rng, &Again));
	Raider->Destroy(); AProceduralStarship* Known = Traffic->CallVisitor(*M.Us, Rng, &Again);
	TestTrue(TEXT("and one that we have met is who she was"), Known && Known->GetDisplayName() == TEXT("Fair Share") && Known->Seed == HerSeed && Known->GetBuiltClass() == EStarshipClass::OrionPirate);
	Friend->FitOut(); Friend->SetActorLocation(FVector(4.0e7, 0.0, 0.0)); Friend->RecallTo(FVector(4.0e7, 0.0, 0.0), 1.0e7); M.Ships.Add(Friend); M.Run(2.f);
	TestEqual(TEXT("A friend says good day"), M.Said(*Friend->GetDisplayName()), 1);
	M.Run(10.f); TestEqual(TEXT("once"), M.Said(*Friend->GetDisplayName()), 1);
	return true;
}
namespace
{
	/** The same, with the ships that are with us seen to, and time going by for those at warp. */
	struct FCompanyStage : FMeeting
	{
		using FMeeting::FMeeting;
		void Go(float Seconds, TFunctionRef<void()> Each = []() {})
		{
			UGameClockSubsystem* Clock = UGameClockSubsystem::Get(Us);
			Run(Seconds, [&]() { Each(); Us->Company->TickComponent(0.05f, LEVELTICK_All, nullptr); if (Clock) { Clock->PassForTest(0.05); } });
		}
		/** How far she is from the place she is to keep, in kilometres. */
		double OffPlace(const AProceduralStarship* S) const { const UFleetCompanyComponent::FMember* M = Us->Company->Find(S); return M ? (S->GetActorLocation() - Us->GetActorTransform().TransformPositionNoScale(UShipConductComponent::PlaceOf(M->Place))).Size() / 1.0e5 : -1.0; }
		/** To somewhere else in no time, with the world shifted so that we are in the middle of it, as the nav computer's jump does. */
		void Jump(const FVector& To) { Us->SetActorLocation(To); NewObject<UFloatingOriginComponent>(Us)->ShiftWorld(-To); }
		/** Here and with us at once. */
		void Join(AProceduralStarship* S) { Us->Company->Ask(*S); S->SetActorLocation(Us->GetActorLocation() + FVector(0.0, 4.0e5, 0.0)); Go(14.f); }
		/** One that is at us, and began it. */
		AProceduralStarship* Raider(const TCHAR* Name, const FVector& Km) { AProceduralStarship* S = Add(EStarshipClass::D7, Name, Km); Hit(S, 40.f); Run(2.f); S->bWeBegan = false; S->bHasHitUs = true; return S; }
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkCompanyRecord, "Slonk.Company.Record", SLONK_TEST_FLAGS)
bool FSlonkCompanyRecord::RunTest(const FString&)
{
	// The fleet's own books: what she was at waits for her, and what we did together is written down.
	UGameInstance* Outer = NewObject<UGameInstance>(GetTransientPackage()); Outer->AddToRoot();
	UFleetSubsystem* F = NewObject<UFleetSubsystem>(Outer); F->AddToRoot();
	UCrewRosterSubsystem* Crew = NewObject<UCrewRosterSubsystem>(Outer); Crew->AddToRoot(); Crew->InitForTest(7); F->InitForTest(Crew, nullptr); UFleetSubsystem::StandIn = F;
	{
		FCompanyStage M(TEXT("SlonkCompanyRecord"));
		AProceduralStarship* Hood = M.Add(EStarshipClass::Excelsior, TEXT("USS Hood"), FVector(0.0, 60.0, 0.0));
		F->RegisterShip(TEXT("USS Hood"), TEXT("Excelsior"), TEXT("Starbase 11"), TEXT("Sol")); F->RegisterShip(TEXT("USS Reliant"), TEXT("Miranda"), TEXT("Starbase 11"), TEXT("Sol"));
		FFleetShip* R = const_cast<FFleetShip*>(F->Find(TEXT("USS Hood"))), *Other = const_cast<FFleetShip*>(F->Find(TEXT("USS Reliant")));
		if (!TestTrue(TEXT("Both are on the books"), R && Other)) { UFleetSubsystem::StandIn = nullptr; F->RemoveFromRoot(); Crew->RemoveFromRoot(); Outer->RemoveFromRoot(); return false; }
		R->Relation = 0.f; R->Condition = 1.f; R->Mission = FFleetMission(); R->Mission.Task = EFleetTask::OnStation; R->Mission.Kind = EMissionKind::Patrol; R->Mission.Title = TEXT("a patrol"); R->Mission.TargetName = TEXT("Starbase 11"); R->Mission.HoursLeft = 5.f; Other->Mission = R->Mission;
		// For company she does not leave her work; for a fight she does.
		TestFalse(TEXT("She has work"), M.Us->Company->Ask(*Hood)); TestTrue(TEXT("and is not ours"), !R->bWithUs && M.Us->Company->GetMembers().Num() == 0);
		AProceduralStarship* A = M.Raider(TEXT("IKS Gorkon"), FVector(30.0, 0.0, 0.0)); TestTrue(TEXT("We are in need"), M.Us->Company->InNeed());
		TestTrue(TEXT("Now she comes"), M.Us->Company->Ask(*Hood)); TestTrue(TEXT("and it is written down"), R->bWithUs && R->Log.Num() > 0);
		FMissionShipState Here; Here.SystemName = TEXT("Sol");
		auto Hours = [&](int32 N) { F->AdvanceSeconds(1.f, Here); FCrewShipState Quiet; Crew->DevAdvanceHours(N, Quiet); F->AdvanceSeconds(1.f, Here); };
		Hours(3); TestTrue(TEXT("Three hours pass for another ship"), Other->Mission.HoursLeft < 4.f || Other->Mission.Trouble != EFleetTrouble::None);
		TestTrue(TEXT("Her work waits for her"), R->Mission.Task == EFleetTask::OnStation && FMath::IsNearlyEqual(R->Mission.HoursLeft, 5.f) && R->Mission.Title == TEXT("a patrol"));
		M.Go(40.f); const UFleetCompanyComponent::FMember* Mate = M.Us->Company->Find(Hood); const bool bFought = Mate && Mate->bFought;
		TestTrue(TEXT("She fought by us"), bFought);
		Hood->Health = Hood->MaxHealth * 0.6f; TestTrue(TEXT("Told to go she goes"), M.Us->Company->Give(*Hood, SlonkAid::EOrder::Go));
		TestTrue(TEXT("thinking better of us, and with what the fight did to her"), !R->bWithUs && FMath::IsNearlyEqual(R->Relation, 0.1f, 0.001f) && FMath::IsNearlyEqual(R->Condition, 0.6f, 0.01f));
		Hours(3); TestTrue(TEXT("and her own life goes on"), R->Mission.HoursLeft < 4.f || R->Mission.Trouble != EFleetTrouble::None);
		// An idle assignment alone cannot repair a hull out in space.
		R->Mission = FFleetMission(); R->NextMissionHours = 1.0e9; R->Actor = Hood;
		const float Hurt = Hood->Health;
		FHullDamage Away;
		Away.Integrity = .5f;
		Away.Wounds.AddDefaulted();
		Away.RepairInYard(.04f);
		TestTrue(TEXT("Unloaded hull and wound mend together"), FMath::IsNearlyEqual(Away.Integrity,.54f) && Away.Wounds[0].Coverage < 1.f);
		Away.RepairInYard(.5f);
		TestTrue(TEXT("Completed yard work clears the record"), Away.Wounds.IsEmpty());
		Hours(1);
		TestEqual(TEXT("No yard out in space"), Hood->Health, Hurt);
		// Finish the departure ordered above before putting the ship back on home patrol.
		Hood->SetAway(false);
		Hood->RecallTo(Hood->GetActorLocation(), 0.0);
		TestFalse(TEXT("Patrol no longer fighting"), Hood->Conduct->IsEngaged());
		const FVector YardOrigin = Hood->GetActorLocation() - FVector(0., 0., 420000.);
		ASpaceStation* Yard = M.World->SpawnActor<ASpaceStation>(YardOrigin, FRotator::ZeroRotator);
		Yard->VesselName = R->HomeStation;
		Yard->Style = EStationStyle::Spacedock;
		Yard->SizeCm = 1000000.f;
		Yard->Health = Yard->MaxHealth;
		TestTrue(TEXT("Alongside at home"), Yard->InHarbour(Hood->GetActorLocation()));
		Hours(1);
		Yard->Style = EStationStyle::Regula;
		Yard->SetActorLocation(Hood->GetActorLocation() + FVector(1.5e7,0.,0.));
		Hours(4);
		TestTrue(TEXT("Routine patrol at an ordinary station receives service"), Hood->Health >= Hurt + Hood->MaxHealth * .19f);
		Yard->Style = EStationStyle::Spacedock;
		R->Actor = nullptr;
		AddInfo(FString::Printf(TEXT("The yard: %.2f of her on the books, %.2f of her hull"), R->Condition, Hood->Health / Hood->MaxHealth));
		TestTrue(TEXT("Her hull is mended with her record"), Hood->Health > Hurt + Hood->MaxHealth * 0.1f && FMath::IsNearlyEqual(Hood->Health / Hood->MaxHealth, R->Condition, 0.01f));
		{
			R->Condition = 1.f; R->Actor = Hood; R->Mission = Other->Mission; R->Mission.Task = EFleetTask::OnStation; R->Mission.HoursLeft = 500.f; Hood->Health = Hood->MaxHealth * 0.05f; Hours(1);
			TestTrue(TEXT("Out at her work nobody mends her"), Hood->Health < Hood->MaxHealth * 0.06f && R->Condition < 0.2f);
			// (Nor with no work, in the middle of a fight.)
			R->Mission = FFleetMission(); R->NextMissionHours = 1.0e9; Hood->RecallTo(A->GetActorLocation() + FVector(0.0, 2.0e6, 0.0), 0.0); M.Hit(Hood, 1.f, A); M.Go(0.4f); TestTrue(TEXT("In a fight"), Hood->Conduct->IsEngaged()); const float Now = Hood->Health;
			Yard->SetActorLocation(Hood->GetActorLocation() - FVector(0., 0., 420000.));
			TestTrue(TEXT("Fighting inside the harbour"), Yard->InHarbour(Hood->GetActorLocation()));
			Hours(1); TestEqual(TEXT("nor in a fight"), Hood->Health, Now);
			Yard->Destroy();
			Hood->Conduct->SetFoe(nullptr); R->Actor = nullptr;
		}
		// Nobody asked her: she saw it, came in, and when it has been quiet for a minute goes back to what she left.
		{
			A->Destroy(); M.Ships.Remove(A); R->Condition = 1.f; Hood->Health = Hood->MaxHealth; R->Mission = Other->Mission; R->Mission.Task = EFleetTask::OnStation; R->Mission.Trouble = EFleetTrouble::None; R->Mission.Kind = EMissionKind::Patrol; R->Mission.HoursLeft = 500.f; R->Mission.bAssistOffered = false;
			TestTrue(TEXT("At her work she could be offered a hand"), F->WantsAssist(*R));
			// (Those who were sent away stay away for a while.)
			M.Go(185.f); Hood->bCanWarp = false; Hood->RecallTo(M.Us->GetActorLocation() + FVector(0.0, 1.0e7, 0.0), 0.0);
			AProceduralStarship* B = M.Raider(TEXT("IKS Kruge"), FVector(30.0, 0.0, 0.0)); M.Go(3.f); const UFleetCompanyComponent::FMember* Came = M.Us->Company->Find(Hood);
			if (TestTrue(TEXT("She comes in of her own accord"), Came && Came->bLeftWork && Came->bNeed && R->bWithUs))
			{
				TestFalse(TEXT("and with us needs no other hand"), F->WantsAssist(*R));
				B->Destroy(); M.Ships.Remove(B); M.Us->Company->Give(*Hood, SlonkAid::EOrder::Hold); M.Go(40.f); TestNotNull(TEXT("She stays a while"), M.Us->Company->Find(Hood));
				M.Go(30.f); TestTrue(TEXT("and then goes back, told to hold or not"), M.Us->Company->GetMembers().Num() == 0 && !R->bWithUs);
			}
			// One that cannot fight is not left so soon.
			M.Go(185.f); Hood->bCanWarp = false; Hood->RecallTo(M.Us->GetActorLocation() + FVector(0.0, 1.0e7, 0.0), 0.0);
			AProceduralStarship* K = M.Add(EStarshipClass::D7, TEXT("IKS Klaa"), FVector(5.0e6, 0.0, 0.0)); M.Us->Systems->Beaten(*K, false); TestTrue(TEXT("Crippled"), M.Us->Systems->IsCrippled() && M.Us->Company->InNeed() && !M.Us->Company->UnderAttack());
			R->Mission.Task = EFleetTask::OnStation; R->Mission.Trouble = EFleetTrouble::None; TestTrue(TEXT("She comes for that too"), M.Us->Company->Ask(*Hood)); M.Go(110.f);
			TestTrue(TEXT("and stays longer than a minute"), M.Us->Company->Find(Hood) && M.Us->Company->Find(Hood)->bHere);
			M.Us->Company->Give(*Hood, SlonkAid::EOrder::Go);
		}
		// Lost with us.
		R->Mission = FFleetMission(); R->Condition = 1.f; Hood->Health = Hood->MaxHealth; Hood->SetActorLocation(M.Us->GetActorLocation() + FVector(0.0, 5.0e6, 0.0));
		const float Thought = Other->Relation; M.Join(Hood); TestTrue(TEXT("With us again"), R->bWithUs && M.Us->Company->Find(Hood) && M.Us->Company->Find(Hood)->bHere);
		M.Hit(Hood, 1.0e6f); M.Go(0.5f);
		TestTrue(TEXT("Gone, and off our company"), M.Us->Company->GetMembers().Num() == 0 && !R->bWithUs); TestTrue(TEXT("It is said"), M.Us->Systems->GetLog().ContainsByPredicate([](const auto& E) { return E.Text.Contains(TEXT("We've lost the Hood")); }));
		TestTrue(TEXT("and the other captains have heard"), FMath::IsNearlyEqual(Other->Relation, Thought - 0.05f, 0.001f));
	}
	UFleetSubsystem::StandIn = nullptr; F->RemoveFromRoot(); Crew->RemoveFromRoot(); Outer->RemoveFromRoot();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkCompanyCalled, "Slonk.Company.Called", SLONK_TEST_FLAGS)
bool FSlonkCompanyCalled::RunTest(const FString&)
{
	{
		FCompanyStage M(TEXT("SlonkCompanyNobody"));
		TestFalse(TEXT("With nobody at this star nobody comes"), M.Us->Company->Call());
		TestTrue(TEXT("and we are told"), M.Us->Systems->GetLog().Num() >= 2 && M.Us->Company->GetMembers().Num() == 0);
	}
	FCompanyStage M(TEXT("SlonkCompanyCalled"));
	AProceduralStarship* Far = M.Add(EStarshipClass::Miranda, TEXT("USS Reliant"), FVector(9.0e8, 0.0, 0.0)), *Hood = M.Add(EStarshipClass::Excelsior, TEXT("USS Hood"), FVector(0.0, 2.0e4, 0.0));
	M.Add(EStarshipClass::Freighter, TEXT("SS Botany"), FVector(0.0, 100.0, 0.0));
	AProceduralStarship* Kept = M.Add(EStarshipClass::Constitution, TEXT("USS Yorktown"), FVector(0.0, 50.0, 0.0)); Kept->bStays = true;
	const TArray<UFleetCompanyComponent::FOffer> All = M.Us->Company->Offers(false);
	TestTrue(TEXT("Two could be asked: not a freighter, nor one that is there for the sake of something else"), All.Num() == 2 && All[0].Ship.Get() == Hood && All[1].Ship.Get() == Far);
	TestTrue(TEXT("Called"), M.Us->Company->Call()); TestEqual(TEXT("she answers"), M.Said(TEXT("USS Hood")), 1);
	TestFalse(TEXT("Nobody is called twice in a breath"), M.Us->Company->Call());
	M.Go(5.f); TestTrue(TEXT("She takes a moment to get under way"), M.Km(Hood) > 1.0e4);
	M.Go(20.f);
	const UFleetCompanyComponent::FMember* Mate = M.Us->Company->Find(Hood);
	if (!TestTrue(TEXT("She is with us"), Mate && Mate->bHere && Hood->Conduct->IsCompany())) { return false; }
	M.Go(30.f); AddInfo(FString::Printf(TEXT("%.2f km from her place beside us"), M.OffPlace(Hood)));
	TestTrue(TEXT("and in her place"), M.OffPlace(Hood) < 0.3);
	// As we go, she goes: slowly, and very fast.
	double Worst = 0.0, Speed = 0.0;
	// (We move first, as in the game she is made to wait for us.)
	for (int32 i = 0; i < 400; ++i) { Speed = FMath::Min(Speed * 1.05 + 1.0e3, 1.0e9); M.Us->SetActorLocation(M.Us->GetActorLocation() + FVector(Speed * 0.05, 0.0, 0.0)); M.Go(0.05f); Worst = FMath::Max(Worst, M.OffPlace(Hood)); }
	TestTrue(TEXT("She waits for us to move"), Hood->PrimaryActorTick.GetPrerequisites().ContainsByPredicate([&M](const FTickPrerequisite& P) { const UObject* O = P.PrerequisiteObject.Get(); return O == (const UObject*)M.Us || O == (const UObject*)M.Us->Movement.Get(); }));
	AddInfo(FString::Printf(TEXT("%.2f km from it at %.0f km/s"), Worst, Speed / 1.0e5));
	TestTrue(TEXT("She stays there whatever we do"), Worst < 0.5 && Speed > 1.0e8);
	// With the clock run fast we go tens of thousands of kilometres in a frame, and whoever looks in the middle of it finds her that far off.
	bool bWarped = false; Worst = 0.0;
	for (int32 i = 0; i < 60; ++i) { M.Us->SetActorLocation(M.Us->GetActorLocation() + FVector(3.0e9, 0.0, 0.0)); M.Us->Company->TickComponent(0.25f, LEVELTICK_All, nullptr); M.Go(0.05f); Worst = FMath::Max(Worst, M.OffPlace(Hood)); bWarped |= Hood->IsInWarp(); }
	TestTrue(TEXT("nor does she lose us with the clock run fast"), Worst < 0.5 && !bWarped && Hood->Conduct->IsBeside());
	double Nearest = 1.0e9;
	M.Go(20.f, [&]() { M.Us->SetActorRotation((M.Us->GetActorQuat() * FQuat(FVector::UpVector, 0.02)).GetNormalized()); Nearest = FMath::Min(Nearest, M.Km(Hood)); });
	TestTrue(TEXT("and does not run us down when we turn"), Nearest > 0.6);
	// (Nor we her: at speed we go further in a frame than she is from us, and she has not moved yet.)
	{
		Hood->Hull->bUseAsyncCooking = false; Hood->Rebuild(); Hood->FitOut(); M.World->bActorsInitialized = true;
		const FVector At = M.Us->GetActorLocation(), Through = (Hood->GetActorLocation() - At) * 2.0; FHitResult Hit;
		M.Us->SetActorLocation(At + Through, true, &Hit); TestFalse(TEXT("Going past where she was we do not run into her"), Hit.bBlockingHit); M.Us->SetActorLocation(At);
		// (As we would if she were anybody else.)
		Hood->Conduct->GoWithUs(false); M.Us->SetActorLocation(At + Through, true, &Hit); TestTrue(TEXT("as we would into anybody else"), Hit.bBlockingHit); M.Us->SetActorLocation(At); Hood->Conduct->GoWithUs(true); M.Go(1.f);
	}
	// Gone somewhere else at this star, we are come after.
	M.Us->SetActorLocation(M.Us->GetActorLocation() + FVector(0.0, 0.0, 3.0e9)); M.Go(40.f);
	TestTrue(TEXT("She comes after us"), M.Us->Company->Find(Hood) && M.OffPlace(Hood) < 1.0);
	// From a craft of ours it is the same company, and a craft has none of its own.
	{
		AShuttlecraftPawn* Boat = M.World->SpawnActor<AShuttlecraftPawn>(M.Us->GetActorLocation() + FVector(0.0, 0.0, 1.0e7), FRotator::ZeroRotator);
		if (TestNotNull(TEXT("A craft"), Boat)) { TestTrue(TEXT("The Enterprise's company"), UFleetCompanyComponent::Of(Boat) == M.Us->Company); TestFalse(TEXT("Nobody is asked to keep company with a shuttle"), Boat->Company && Boat->Company->Ask(*Far)); Boat->Destroy(); }
	}
	// Let go, she goes back.
	TestTrue(TEXT("Let go"), M.Us->Company->Give(*Hood, SlonkAid::EOrder::Go)); TestFalse(TEXT("She is nobody's"), Hood->Conduct->IsCompany()); M.Go(8.f);
	TestTrue(TEXT("she goes"), M.Us->Company->GetMembers().Num() == 0 && FVector::Dist(Hood->GetActorLocation(), FVector(0.0, 2.0e9, 0.0)) < 1.0e6);
	TestTrue(TEXT("and is solid to us again"), !M.Us->CollisionBox->GetMoveIgnoreActors().Contains(Hood));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkCompanyMet, "Slonk.Company.Met", SLONK_TEST_FLAGS)
bool FSlonkCompanyMet::RunTest(const FString&)
{
	{
		// We do not stop for her: a quarter of the speed of light, and she comes out of warp by us and stays.
		FCompanyStage M(TEXT("SlonkCompanyMoving")); AProceduralStarship* Hood = M.Add(EStarshipClass::Excelsior, TEXT("USS Hood"), FVector(0.0, 2.0e5, 0.0));
		TestTrue(TEXT("Asked"), M.Us->Company->Ask(*Hood)); double Worst = 0.0; int32 Warps = 0; bool bWas = false; float Here = 0.f;
		M.Go(60.f, [&]()
		{
			M.Us->SetActorLocation(M.Us->GetActorLocation() + FVector(7.5e9 * 0.05, 0.0, 0.0));
			if (Hood->IsInWarp() && !bWas) { ++Warps; } bWas = Hood->IsInWarp();
			const UFleetCompanyComponent::FMember* Mate = M.Us->Company->Find(Hood); if (Mate && Mate->bHere) { Here += 0.05f; }
		});
		// (Seen when she has moved and we not yet again.)
		M.Go(5.f, [&]() { Worst = FMath::Max(Worst, M.OffPlace(Hood)); M.Us->SetActorLocation(M.Us->GetActorLocation() + FVector(7.5e9 * 0.05, 0.0, 0.0)); });
		AddInfo(FString::Printf(TEXT("%d warps, with us for %.0f s, %.2f km from her place"), Warps, Here, Worst));
		TestTrue(TEXT("She finds us on the move, the first time"), Warps == 1 && Here > 20.f); TestTrue(TEXT("and is beside us"), Hood->Conduct->IsBeside() && Worst >= 0.0 && Worst < 1.0);
	}
	{
		// She comes into a fight, and is not whisked back to our side at the end of it.
		FCompanyStage M(TEXT("SlonkCompanyIntoIt")); AProceduralStarship* Hood = M.Add(EStarshipClass::Excelsior, TEXT("USS Hood"), FVector(0.0, 2.0e5, 0.0));
		AProceduralStarship* Foe = M.Raider(TEXT("IKS Test"), FVector(15.0, 0.0, 0.0)); TestTrue(TEXT("Called for help"), M.Us->Company->Ask(*Hood));
		float Fought = 0.f; bool bStill = false; M.Go(40.f, [&]() { const UFleetCompanyComponent::FMember* Mate = M.Us->Company->Find(Hood); if (Mate && Mate->bHere && Hood->Conduct->IsEngaged()) { Fought += 0.05f; bStill |= Fought > 0.5f && Hood->IsMeeting(); } });
		TestTrue(TEXT("She is in it"), Fought > 5.f); TestFalse(TEXT("and flies there herself"), bStill);
		if (!Foe->IsDying()) { Foe->Destroy(); } M.Ships.Remove(Foe); Hood->SetActorLocation(M.Us->GetActorLocation() + FVector(0.0, -6.0e6, 0.0));
		FVector Was = Hood->GetActorLocation(); double Jump = 0.0; M.Go(3.f, [&]() { Jump = FMath::Max(Jump, FVector::Dist(Was, Hood->GetActorLocation())); Was = Hood->GetActorLocation(); });
		AddInfo(FString::Printf(TEXT("The fight over, she goes no more than %.2f km in a frame"), Jump / 1.0e5)); TestTrue(TEXT("It is over, and she comes back to us as a ship does"), !Hood->Conduct->IsEngaged() && Hood->Conduct->IsBeside() && Jump > 0.0 && Jump < 3.0e5);
	}
	{
		// Two stars: nobody is asked from the other, and nobody follows us there.
		FCompanyStage M(TEXT("SlonkCompanyStars"));
		for (const TPair<FString, FVector>& At : { TPair<FString, FVector>(TEXT("Sol"), FVector(0.0, 0.0, -1.0e12)), TPair<FString, FVector>(TEXT("Vega"), FVector(1.0e18, 0.0, 0.0)) }) { AStarSystem* Star = M.World->SpawnActor<AStarSystem>(At.Value, FRotator::ZeroRotator); Star->SystemName = At.Key; }
		AProceduralStarship* Hood = M.Add(EStarshipClass::Excelsior, TEXT("USS Hood"), FVector(0.0, 60.0, 0.0)); M.Add(EStarshipClass::Miranda, TEXT("USS Reliant"), FVector(1.0e13, 0.0, 0.0));
		const TArray<UFleetCompanyComponent::FOffer> All = M.Us->Company->Offers(true); TestTrue(TEXT("Only who is at this star"), All.Num() == 1 && All[0].Ship.Get() == Hood);
		M.Join(Hood); TestTrue(TEXT("With us"), Hood->Conduct->IsCompany());
		M.Us->Company->Give(*Hood, SlonkAid::EOrder::Hold); M.Go(1.f); M.Us->SetActorLocation(FVector(1.0e18, 0.0, 5.0e9)); M.Go(1.f);
		TestTrue(TEXT("Gone to another, we have left her behind"), M.Us->Company->GetMembers().Num() == 0 && !Hood->Conduct->IsCompany()); TestTrue(TEXT("and she says so"), M.Us->Systems->GetLog().ContainsByPredicate([](const auto& E) { return E.Text.Contains(TEXT("left us behind")); }));
		// And the same from one moment to the next, with her at our side (the world is shifted, and she is out of all sight).
		M.Us->SetActorLocation(FVector::ZeroVector); Hood->SetActorLocation(FVector(0.0, 4.0e5, 0.0)); M.Join(Hood); M.Go(5.f); TestTrue(TEXT("Beside us again"), Hood->Conduct->IsBeside());
		M.Jump(FVector(1.0e18, 0.0, 5.0e9)); TestTrue(TEXT("Out of all sight"), Hood->IsBeyondHorizon()); M.Go(1.f); TestTrue(TEXT("Jumped away from, she is left behind as well"), M.Us->Company->GetMembers().Num() == 0);
	}
	{
		// In a fight of her own, she leaves it at that when we are gone.
		FCompanyStage M(TEXT("SlonkCompanyHerOwn")); AProceduralStarship* Hood = M.Add(EStarshipClass::Excelsior, TEXT("USS Hood"), FVector(0.0, 60.0, 0.0)); M.Join(Hood);
		AProceduralStarship* Foe = M.Add(EStarshipClass::D7, TEXT("IKS Test"), FVector(20.0, 0.0, 0.0)); M.Hit(Foe, 40.f, Hood); M.Hit(Hood, 40.f, Foe); M.Go(3.f);
		TestTrue(TEXT("The two of them are at it"), Hood->Conduct->GetFoe() == Foe && Foe->Conduct->GetFoe() == Hood && Hood->Conduct->IsEngaged());
		M.Jump(FVector(0.0, 0.0, 4.0e13)); M.Go(60.f); TestTrue(TEXT("Jumped away from, she comes after us"), M.Us->Company->Find(Hood) && Hood->Conduct->IsBeside() && M.OffPlace(Hood) < 1.0);
	}
	{
		// Gone on to another star while she is on her way, we are not come upon there.
		FCompanyStage M(TEXT("SlonkCompanyOn")); for (const TPair<FString, FVector>& At : { TPair<FString, FVector>(TEXT("Sol"), FVector(0.0, 0.0, -1.0e12)), TPair<FString, FVector>(TEXT("Vega"), FVector(1.0e18, 0.0, 0.0)) }) { AStarSystem* Star = M.World->SpawnActor<AStarSystem>(At.Value, FRotator::ZeroRotator); Star->SystemName = At.Key; }
		AProceduralStarship* Hood = M.Add(EStarshipClass::Excelsior, TEXT("USS Hood"), FVector(0.0, 3.0e8, 0.0)); TestTrue(TEXT("Asked"), M.Us->Company->Ask(*Hood));
		for (int32 i = 0; i < 80 && Hood->GetWarpPhase() != EShipWarpPhase::Travelling; ++i) { M.Go(0.25f); } TestTrue(TEXT("On her way"), Hood->GetWarpPhase() == EShipWarpPhase::Travelling);
		M.Us->SetActorLocation(FVector(1.0e18, 0.0, 5.0e9)); M.Go(60.f); TestTrue(TEXT("She is not there"), M.Us->Company->GetMembers().Num() == 0 && M.Km(Hood) > 1.0e10);
	}
	{
		// Lost before she was with us, nothing of it is left.
		FCompanyStage M(TEXT("SlonkCompanyBefore")); AProceduralStarship* Hood = M.Add(EStarshipClass::Excelsior, TEXT("USS Hood"), FVector(0.0, 2.0e4, 0.0)); TestTrue(TEXT("Asked"), M.Us->Company->Ask(*Hood)); M.Go(1.f);
		TestTrue(TEXT("We go by each other from the first"), M.Us->CollisionBox->GetMoveIgnoreActors().Contains(Hood)); M.Hit(Hood, 1.0e6f, Hood); M.Go(0.5f);
		TestTrue(TEXT("Gone, and no more so"), M.Us->Company->GetMembers().Num() == 0 && !M.Us->CollisionBox->GetMoveIgnoreActors().Contains(Hood));
	}
	{
		// The same within one system: she comes after us.
		FCompanyStage M(TEXT("SlonkCompanyJump")); AProceduralStarship* Hood = M.Add(EStarshipClass::Excelsior, TEXT("USS Hood"), FVector(0.0, 60.0, 0.0)); M.Join(Hood); M.Go(5.f); TestTrue(TEXT("Beside us"), Hood->Conduct->IsBeside());
		M.Jump(FVector(0.0, 0.0, 4.0e13)); TestTrue(TEXT("and then out of all sight"), Hood->IsBeyondHorizon()); bool bCame = false;
		M.Go(60.f, [&]() { bCame |= Hood->IsInWarp(); }); TestTrue(TEXT("Jumped away from, she comes after"), bCame && M.Us->Company->Find(Hood) && Hood->Conduct->IsBeside() && M.OffPlace(Hood) < 1.0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkCompanyOrders, "Slonk.Company.Orders", SLONK_TEST_FLAGS)
bool FSlonkCompanyOrders::RunTest(const FString&)
{
	using SlonkAid::EOrder;
	{
		// Beside us in a fight that somebody else began.
		FCompanyStage M(TEXT("SlonkCompanyFight")); AProceduralStarship* Mate = M.Add(EStarshipClass::Excelsior, TEXT("USS Hood"), FVector(0.0, 60.0, 0.0)); M.Join(Mate);
		if (!TestTrue(TEXT("With us"), Mate->Conduct->IsCompany())) { return false; }
		TestTrue(TEXT("and minding nobody"), M.Mood(Mate) == EMood::Calm && !Mate->Conduct->IsEngaged());
		M.Us->Weapons->LockedTarget = Mate; M.Go(8.f); TestTrue(TEXT("Our lock on her is nothing to her"), !Mate->Conduct->IsEngaged()); M.Us->Weapons->LockedTarget = nullptr;
		M.Us->Company->Give(*Mate, EOrder::Hold);
		AProceduralStarship* Foe = M.Raider(TEXT("IKS Test"), FVector(12.0, 0.0, 0.0));
		M.Go(3.f); TestTrue(TEXT("Told to hold, she holds"), !Mate->Conduct->IsEngaged() && Foe->Conduct->IsAboutUs());
		M.Us->Company->Give(*Mate, EOrder::WithUs);
		const float Was = Foe->Shields + Foe->Health; bool bPeace = false;
		M.Go(25.f, [&]() { bPeace |= !Foe->IsDying() && Foe->Conduct->IsAboutUs() && !Foe->HadStruck() && !Mate->Conduct->IsEngaged() && Mate->Conduct->GetFoe() == nullptr; });
		TestFalse(TEXT("nor leaves off while they are still at us"), bPeace);
		TestTrue(TEXT("With us, she fights whoever fights us"), Foe->IsDying() || Foe->Shields + Foe->Health < Was * 0.9f);
		TestTrue(TEXT("and had fought"), M.Us->Company->Find(Mate) && M.Us->Company->Find(Mate)->bFought);
	}
	{
		// She is beside us, and our weapons are for somebody else.
		FCompanyStage M(TEXT("SlonkCompanyAim")); AProceduralStarship* Mate = M.Add(EStarshipClass::Constitution, TEXT("USS Potemkin"), FVector(0.0, 60.0, 0.0)); M.Join(Mate); M.Go(20.f);
		TestTrue(TEXT("She is the nearest"), M.Km(Mate) < 3.0);
		UStarshipWeaponsComponent* Guns = M.Us->Weapons; Guns->LockNearest(); TestNull(TEXT("With nobody else about we lock nobody"), Guns->LockedTarget.Get());
		AProceduralStarship* Trader = M.Add(EStarshipClass::Freighter, TEXT("SS Botany"), FVector(20.0, 0.0, 0.0));
		Guns->LockNearest(); TestTrue(TEXT("The nearest that is not with us"), Guns->LockedTarget == Trader);
		Guns->CycleTarget(); TestTrue(TEXT("and there is no other"), Guns->LockedTarget == Trader);
		const TArray<AActor*> Side = UFleetCompanyComponent::SideOf(Mate); TestTrue(TEXT("We are of one side, whichever is asked"), Side.Num() == 2 && Side.Contains(M.Us) && Side.Contains(Mate) && UFleetCompanyComponent::SideOf(M.Us).Num() == 2 && UFleetCompanyComponent::SideOf(Trader).Num() == 0);
		// (Of something that can be hit.)
		for (AProceduralStarship* V : { Mate, Trader }) { V->Hull->bUseAsyncCooking = false; V->Rebuild(); V->FitOut(); }
		M.World->bActorsInitialized = true;
		// She has come between us and what we fire at.
		{
			const FVector Kept = Mate->GetActorLocation(); Mate->SetActorLocation(M.Us->GetActorLocation() + FVector(5.0e5, 0.0, 0.0)); Trader->SetActorLocation(M.Us->GetActorLocation() + FVector(1.0e6, 0.0, 0.0));
			const float Hers = Mate->Health + Mate->Shields, Theirs = Trader->Health + Trader->Shields;
			// (Her banks are found on her hull when play begins; here she is given the one that bears ahead.)
			Guns->PhaserBanks = { FPhaserBank(TEXT("Fwd"), FVector(1.06e4, 0.0, 2.0e3), FVector::ForwardVector) };
			Guns->LockedTarget = Trader; Guns->StartPhasers(); for (int32 i = 0; i < 20; ++i) { Guns->TickComponent(0.05f, LEVELTICK_All, nullptr); }
			Guns->StopPhasers();
			TestEqual(TEXT("Our beam goes by her"), Mate->Health + Mate->Shields, Hers); TestTrue(TEXT("and to where it was meant to go"), Trader->Health + Trader->Shields < Theirs);
			Mate->SetActorLocation(Kept); Trader->SetActorLocation(FVector(2.0e6, 0.0, 0.0));
		}
		// A torpedo that bursts beside her does her no harm, unless it was meant for her.
		for (const bool bMeant : { false, true })
		{
			FActorSpawnParameters P; P.Owner = M.Us; APhotonTorpedo* T = M.World->SpawnActor<APhotonTorpedo>(Mate->GetActorLocation() + FVector(3.0e4, 0.0, 0.0), FRotator::ZeroRotator, P);
			const float Was = Mate->Health + Mate->Shields; T->DamageRadius = 1.0e5f; T->Launch(FVector::ForwardVector, 0.0, bMeant ? (AActor*)Mate : Trader, FVector::ForwardVector); T->BurstForTest();
			TestEqual(bMeant ? TEXT("Meant for her it hurts her") : TEXT("Not meant for her it does not"), Mate->Health + Mate->Shields < Was, bMeant);
		}
		TestTrue(TEXT("What her people think of us does not hang on whether she is busy with us"), M.Add(EStarshipClass::Miranda, TEXT("USS Reliant"), FVector(0.0, 0.0, 90.0))->Conduct->RegardForUs() > 0.35f);
	}
	{
		// Whom she will not fire on.
		FCompanyStage M(TEXT("SlonkCompanyWill")); AProceduralStarship* Mate = M.Add(EStarshipClass::Constitution, TEXT("USS Potemkin"), FVector(0.0, 60.0, 0.0)); M.Join(Mate);
		AProceduralStarship* Trader = M.Add(EStarshipClass::Freighter, TEXT("SS Botany"), FVector(20.0, 0.0, 0.0)), *Friend = M.Add(EStarshipClass::Miranda, TEXT("USS Reliant"), FVector(20.0, 20.0, 0.0));
		TestFalse(TEXT("Nothing, with nothing locked"), M.Us->Company->Give(*Mate, EOrder::Attack));
		M.Us->Weapons->LockedTarget = Trader; TestFalse(TEXT("Not a trader"), M.Us->Company->Give(*Mate, EOrder::Attack));
		M.Us->Weapons->LockedTarget = Friend; TestFalse(TEXT("nor one of our own"), M.Us->Company->Give(*Mate, EOrder::Attack));
		M.Us->Weapons->LockedTarget = nullptr; M.Go(4.f); TestTrue(TEXT("She has fired on nobody"), !Mate->Conduct->IsEngaged() && Trader->Health == Trader->MaxHealth && Friend->Health == Friend->MaxHealth);
		// Fired on by us, she is with us no longer.
		M.Hit(Mate, 30.f); M.Go(1.f); TestTrue(TEXT("Nor does she stay to be shot at by us"), M.Us->Company->GetMembers().Num() == 0 && !Mate->Conduct->IsCompany() && Mate->Conduct->IsAboutUs());
	}
	{
		// Two at us: one for us, and one for her.
		FCompanyStage M(TEXT("SlonkCompanyTwo")); AProceduralStarship* Mate = M.Add(EStarshipClass::Excelsior, TEXT("USS Hood"), FVector(0.0, 60.0, 0.0)); M.Join(Mate);
		AProceduralStarship* A = M.Raider(TEXT("IKS One"), FVector(10.0, 3.0, 0.0)), *B = M.Raider(TEXT("IKS Two"), FVector(14.0, -3.0, 0.0));
		M.Us->Weapons->LockedTarget = A; M.Us->Company->Give(*Mate, EOrder::Cover); M.Go(1.f); TestTrue(TEXT("To cover us she takes the other"), Mate->Conduct->GetFoe() == B);
		M.Us->Company->Give(*Mate, EOrder::WithUs); M.Go(1.f); TestTrue(TEXT("With us she takes ours"), Mate->Conduct->GetFoe() == A);
		M.Us->Weapons->LockedTarget = B; TestTrue(TEXT("Sent for one of them"), M.Us->Company->Give(*Mate, EOrder::Attack)); M.Us->Weapons->LockedTarget = A; M.Go(1.f); TestTrue(TEXT("she keeps at that one, whatever we are at"), Mate->Conduct->GetFoe() == B);
		B->Destroy(); M.Ships.Remove(B); M.Go(1.f); TestTrue(TEXT("and with that one gone she is with us again"), Mate->Conduct->GetOrder() == EOrder::WithUs && Mate->Conduct->GetFoe() == A);
		// Badly hurt, she breaks off.
		Mate->Health = Mate->MaxHealth * (Mate->Conduct->GetMind().GetNature().BreakAt - 0.01f); M.Go(2.f); TestTrue(TEXT("Hurt, she breaks off and says so"), M.Us->Company->GetMembers().Num() == 0 && !Mate->Conduct->IsCompany());
		TestTrue(TEXT("and means it"), M.Mood(Mate) == EMood::Leaving); const double Was = M.Km(Mate); bool bBack = false;
		M.Go(30.f, [&]() { bBack |= Mate->Conduct->IsCompany(); });
		AddInfo(FString::Printf(TEXT("Breaking off she went from %.0f to %.0f km"), Was, M.Km(Mate)));
		TestTrue(TEXT("She is not back the next moment, but on her way out of it"), !bBack && M.Km(Mate) > Was + 20.0);
	}
	{
		// One that sees it comes without being asked; not if we began it.
		FCompanyStage M(TEXT("SlonkCompanySees")); AProceduralStarship* Near = M.Add(EStarshipClass::Constitution, TEXT("USS Potemkin"), FVector(0.0, 200.0, 0.0));
		AProceduralStarship* Foe = M.Raider(TEXT("IKS Test"), FVector(12.0, 0.0, 0.0)); Foe->bWeBegan = true;
		M.Go(3.f); TestTrue(TEXT("We began it, and she stays out of it"), !Near->Conduct->IsCompany());
		Foe->bWeBegan = false; M.Go(3.f); TestTrue(TEXT("They began it, and she comes in"), Near->Conduct->IsCompany());
		// Sent away in the middle of it, she goes, and does not come in again for having seen it.
		TestTrue(TEXT("Sent away"), M.Us->Company->Give(*Near, EOrder::Go)); bool bBack = false; M.Go(10.f, [&]() { bBack |= Near->Conduct->IsCompany(); }); TestFalse(TEXT("she stays away"), bBack);
	}
	{
		// It is over between them and us, and so for her as well.
		FCompanyStage M(TEXT("SlonkCompanyPeace")); AProceduralStarship* Mate = M.Add(EStarshipClass::Excelsior, TEXT("USS Hood"), FVector(0.0, 60.0, 0.0)); M.Join(Mate);
		AProceduralStarship* Foe = M.Raider(TEXT("IKS Test"), FVector(20.0, 0.0, 0.0)); M.Us->Weapons->LockedTarget = Foe;
		TestTrue(TEXT("Sent at her"), M.Us->Company->Give(*Mate, EOrder::Attack)); M.Go(1.f); TestTrue(TEXT("she goes at her"), Mate->Conduct->GetFoe() == Foe && Mate->Conduct->GetOrder() == EOrder::Attack);
		M.Us->Weapons->LockedTarget = nullptr;
		FActorSpawnParameters P; P.Owner = Mate; APhotonTorpedo* T = M.World->SpawnActor<APhotonTorpedo>(Mate->GetActorLocation() + FVector(3.0e5, 0.0, 0.0), FRotator::ZeroRotator, P); T->Launch(FVector::ForwardVector, 0.0, Foe, FVector::ForwardVector);
		bool bTook = false; for (int32 i = 0; i < 40 && !bTook; ++i) { if (Foe->Conduct->CanHail(EHail::Peace)) { bTook = Foe->Conduct->Hail(EHail::Peace, 0.f, 0.9f); } if (!bTook) { M.Go(0.5f); } }
		if (TestTrue(TEXT("They take our word"), bTook))
		{
			M.Go(1.f); TestTrue(TEXT("What our friend had on its way goes no further"), !IsValid(T) && APhotonTorpedo::StandDown(*Mate, *Foe) == 0);
			TestTrue(TEXT("and she leaves off, without being told"), Mate->Conduct->GetOrder() == EOrder::WithUs && Mate->Conduct->GetFoe() == nullptr && !Mate->Conduct->IsEngaged());
			M.Hit(Foe, 5.f, Mate); M.Go(2.f); TestTrue(TEXT("One last hit from her does not begin it again"), !Foe->Conduct->IsEngaged() && Foe->Conduct->GetFoe() != Mate);
		}
	}
	{
		// Peace with one that is on her way out of it already.
		FCompanyStage M(TEXT("SlonkCompanyLeaving")); AProceduralStarship* Mate = M.Add(EStarshipClass::Excelsior, TEXT("USS Hood"), FVector(0.0, 60.0, 0.0)); M.Join(Mate);
		AProceduralStarship* Foe = M.Raider(TEXT("IKS Test"), FVector(20.0, 0.0, 0.0)); M.Us->Weapons->LockedTarget = Foe; M.Us->Company->Give(*Mate, EOrder::Attack);
		Foe->Health = Foe->MaxHealth * (Foe->Conduct->GetMind().GetNature().BreakAt - 0.02f); M.Go(0.5f); TestTrue(TEXT("She runs"), M.Mood(Foe) == EMood::Leaving && Foe->Conduct->IsAboutUs());
		TestTrue(TEXT("and our friend is after her"), Mate->Conduct->GetFoe() == Foe && Mate->Conduct->GetOrder() == EOrder::Attack);
		bool bTook = false; for (int32 i = 0; i < 10 && !bTook; ++i) { bTook = Foe->Conduct->CanHail(EHail::Peace) && Foe->Conduct->Hail(EHail::Peace, 0.f, 0.9f); if (!bTook) { M.Go(0.2f); } }
		if (TestTrue(TEXT("They take our word"), bTook))
		{
			M.Go(0.5f); TestTrue(TEXT("Our friend lets her go"), Mate->Conduct->GetOrder() == EOrder::WithUs && Mate->Conduct->GetFoe() == nullptr);
			M.Us->Weapons->LockedTarget = Foe; TestFalse(TEXT("and is not to be sent after her again"), M.Us->Company->Give(*Mate, EOrder::Attack));
		}
	}
	{
		// One that has struck to a friend of ours has struck to us, and to fire on her is what it always is.
		FCompanyStage M(TEXT("SlonkCompanyToHer")); AProceduralStarship* Mate = M.Add(EStarshipClass::Excelsior, TEXT("USS Hood"), FVector(0.0, 60.0, 0.0)); M.Join(Mate);
		AProceduralStarship* Foe = M.Add(EStarshipClass::OrionPirate, TEXT("Fair Share"), FVector(20.0, 0.0, 0.0)); M.Hit(Foe, 10.f, Mate); M.Go(2.f);
		Foe->Shields = 0.f; Foe->Health = Foe->MaxHealth * 0.05f; M.Hit(Foe, 1.f, Mate);
		FActorSpawnParameters P; P.Owner = M.Us; APhotonTorpedo* T = M.World->SpawnActor<APhotonTorpedo>(M.Us->GetActorLocation() + FVector(-3.0e5, 0.0, 0.0), FRotator::ZeroRotator, P); T->Launch(FVector::ForwardVector, 0.0, Foe, FVector::ForwardVector);
		M.Go(0.5f);
		if (TestTrue(TEXT("She strikes to our friend"), M.Mood(Foe) == EMood::Yielded && Foe->Conduct->GetFoe() == Mate))
		{
			TestFalse(TEXT("Our torpedo is stood down"), IsValid(T));
			M.Go(2.f); M.Hit(Foe, 0.5f); M.Go(0.5f); TestTrue(TEXT("Fired on by us she has been betrayed, and runs"), M.Mood(Foe) == EMood::Leaving && Foe->HadStruck());
		}
	}
	{
		// Told that we are going, a raider holds her fire, and our friend with her.
		FCompanyStage M(TEXT("SlonkCompanyGoing")); AProceduralStarship* Mate = M.Add(EStarshipClass::Excelsior, TEXT("USS Hood"), FVector(0.0, 60.0, 0.0)); M.Join(Mate);
		AProceduralStarship* Foe = M.Raider(TEXT("IKS Test"), FVector(20.0, 0.0, 0.0)); M.Us->Weapons->LockedTarget = Foe; M.Us->Company->Give(*Mate, EOrder::Attack); M.Go(1.f);
		bool bTook = false; for (int32 i = 0; i < 20 && !bTook; ++i) { bTook = Foe->Conduct->CanHail(EHail::Withdraw) && Foe->Conduct->Hail(EHail::Withdraw, 0.f, 0.9f); if (!bTook) { M.Go(0.2f); } }
		if (TestTrue(TEXT("She will let us go"), bTook)) { TestTrue(TEXT("Our friend leaves off at once"), Mate->Conduct->GetFoe() == nullptr && Mate->Conduct->GetOrder() == EOrder::WithUs); M.Go(3.f); TestTrue(TEXT("and does not begin it again"), M.Mood(Foe) == EMood::Warning && Foe->Conduct->GetFoe() == M.Us && !Mate->Conduct->IsEngaged()); }
	}
	{
		// One that thinks no more of our friend is still whom our torpedo was meant for.
		FCompanyStage M(TEXT("SlonkCompanyStill")); AProceduralStarship* Mate = M.Add(EStarshipClass::Excelsior, TEXT("USS Hood"), FVector(0.0, 60.0, 0.0)); M.Join(Mate); M.Us->Company->Give(*Mate, EOrder::Hold);
		AProceduralStarship* Foe = M.Add(EStarshipClass::D7, TEXT("IKS Test"), FVector(30.0, 0.0, 0.0)); Foe->Conduct->Alarm(Mate); M.Go(0.4f); TestTrue(TEXT("She has words with our friend"), M.Mood(Foe) == EMood::Warning && Foe->Conduct->GetFoe() == Mate);
		FActorSpawnParameters P; P.Owner = M.Us; APhotonTorpedo* T = M.World->SpawnActor<APhotonTorpedo>(FVector(-3.0e5, 0.0, 0.0), FRotator::ZeroRotator, P); T->Launch(FVector::ForwardVector, 0.0, Foe, FVector::ForwardVector);
		for (int32 i = 0; i < 60 && M.Mood(Foe) == EMood::Warning; ++i) { M.Go(0.5f); }
		TestTrue(TEXT("She thinks no more of it"), M.Mood(Foe) == EMood::Calm); TestTrue(TEXT("and what we sent goes on"), IsValid(T));
	}
	{
		// A craft of ours is of our side: nor does its beam go for a friend.
		FCompanyStage M(TEXT("SlonkCompanyCraft")); AProceduralStarship* Mate = M.Add(EStarshipClass::Excelsior, TEXT("USS Hood"), FVector(0.0, 60.0, 0.0)); M.Join(Mate);
		AShuttlecraftPawn* Boat = M.World->SpawnActor<AShuttlecraftPawn>(Mate->GetActorLocation() + FVector(0.0, 0.0, 1.0e5), FRotator::ZeroRotator); const TArray<AActor*> Side = UFleetCompanyComponent::SideOf(Boat);
		TestTrue(TEXT("The ship, the friend and the craft"), Side.Num() == 3 && Side.Contains(M.Us) && Side.Contains(Mate) && Side.Contains(Boat));
		if (Boat->Weapons) { Boat->Weapons->LockNearest(); TestNull(TEXT("The craft locks on neither"), Boat->Weapons->LockedTarget.Get()); }
	}
	{
		// Busy with a raider, she sees all the same that we fire on a friend of hers.
		FCompanyStage M(TEXT("SlonkCompanySeen")); AProceduralStarship* Mate = M.Add(EStarshipClass::Excelsior, TEXT("USS Hood"), FVector(0.0, 60.0, 0.0)); M.Join(Mate);
		AProceduralStarship* Foe = M.Raider(TEXT("IKS Test"), FVector(20.0, 0.0, 0.0)), *Hers = M.Add(EStarshipClass::AndorianCruiser, TEXT("Kumari"), FVector(0.0, -30.0, 0.0)); M.Go(3.f); TestTrue(TEXT("She fights for us"), Mate->Conduct->GetFoe() == Foe);
		M.Hit(Hers, 40.f); M.Go(1.f); TestTrue(TEXT("and leaves us for that"), !Mate->Conduct->IsCompany() && M.Us->Company->GetMembers().Num() == 0);
	}
	{
		// Hit by us in the middle of a fight, she has done with us.
		FCompanyStage M(TEXT("SlonkCompanyWronged")); AProceduralStarship* Mate = M.Add(EStarshipClass::Excelsior, TEXT("USS Hood"), FVector(0.0, 60.0, 0.0)); M.Join(Mate);
		AProceduralStarship* Foe = M.Raider(TEXT("IKS Test"), FVector(20.0, 0.0, 0.0)); M.Go(4.f); TestTrue(TEXT("She fights for us"), Mate->Conduct->GetFoe() == Foe && Mate->Conduct->IsEngaged());
		M.Hit(Mate, 40.f); M.Go(1.f); TestTrue(TEXT("and leaves us for it"), !Mate->Conduct->IsCompany() && M.Us->Company->GetMembers().Num() == 0 && Mate->Conduct->IsAboutUs());
	}
	{
		// A friend of hers and a Klingon at us together: the Klingon is enough to bring her in, whichever is seen first.
		FCompanyStage M(TEXT("SlonkCompanyBoth")); AProceduralStarship* Hers = M.Add(EStarshipClass::AndorianCruiser, TEXT("Kumari"), FVector(20.0, 5.0, 0.0)); M.Hit(Hers, 40.f); M.Go(3.f); Hers->bHasHitUs = true; Hers->bWeBegan = false;
		AProceduralStarship* Near = M.Add(EStarshipClass::Constitution, TEXT("USS Potemkin"), FVector(0.0, 200.0, 0.0)); M.Go(2.f); TestTrue(TEXT("The Andorian is at us"), Hers->GetPosture() != EVesselPosture::Passive && Hers->bHasHitUs); TestFalse(TEXT("Not for the friend"), Near->Conduct->IsCompany());
		M.Raider(TEXT("IKS Test"), FVector(12.0, 0.0, 0.0)); Hers->bWeBegan = false; M.Go(2.f); TestTrue(TEXT("for the Klingon she comes"), Near->Conduct->IsCompany());
		// (The Andorian began it.)
		M.Hit(Hers, 40.f); M.Go(1.f); TestTrue(TEXT("and does not hold it against us that we fire back at the Andorian"), Near->Conduct->IsCompany() && Near->Conduct->GetFoe() != M.Us && Near->Conduct->GetFoe() != Hers);
	}
	{
		// One that strikes to us has struck to her too.
		FCompanyStage M(TEXT("SlonkCompanyStrikes")); AProceduralStarship* Mate = M.Add(EStarshipClass::Excelsior, TEXT("USS Hood"), FVector(0.0, 60.0, 0.0)); M.Join(Mate);
		AProceduralStarship* Foe = M.Add(EStarshipClass::OrionPirate, TEXT("Fair Share"), FVector(20.0, 0.0, 0.0)); M.Hit(Foe, 10.f); M.Go(2.f); Foe->bHasHitUs = true; Foe->bWeBegan = false; M.Go(1.f);
		Foe->Shields = 0.f; Foe->Health = Foe->MaxHealth * 0.05f; M.Hit(Foe, 1.f); M.Go(0.5f);
		if (TestTrue(TEXT("She strikes"), M.Mood(Foe) == EMood::Yielded)) { M.Go(2.f); TestTrue(TEXT("and is let be"), !Mate->Conduct->IsEngaged()); M.Hit(Foe, 0.5f, Mate); M.Go(1.f); TestTrue(TEXT("What was on its way does not undo it"), M.Mood(Foe) == EMood::Yielded && Foe->Conduct->GetFoe() == M.Us); }
	}
	{
		// Friends of hers: she fires on none of them, and does not come to us against them.
		FCompanyStage M(TEXT("SlonkCompanyFriends")); AProceduralStarship* Mate = M.Add(EStarshipClass::Constitution, TEXT("USS Potemkin"), FVector(0.0, 60.0, 0.0)); M.Join(Mate);
		AProceduralStarship* Hers = M.Add(EStarshipClass::AndorianCruiser, TEXT("Kumari"), FVector(20.0, 0.0, 0.0));
		// (She is a long way off when it begins, and does not see it.)
		M.Us->Company->Give(*Mate, EOrder::Hold); Mate->SetActorLocation(FVector(0.0, UShipConductComponent::HelpCm * 3.0, 0.0)); M.Hit(Hers, 40.f); M.Go(4.f);
		Mate->SetActorLocation(FVector(0.0, 4.0e5, 0.0)); M.Us->Company->Give(*Mate, EOrder::WithUs); M.Go(1.f); TestTrue(TEXT("Still with us"), Mate->Conduct->IsCompany());
		TestTrue(TEXT("We have fired on an Andorian, and she is at us"), Hers->Conduct->IsAboutUs() && Hers->bWeBegan); Hers->bHasHitUs = true; M.Go(2.f);
		TestTrue(TEXT("Who is with us does not fire on her"), Mate->Conduct->GetFoe() == nullptr);
		M.Us->Weapons->LockedTarget = Hers; TestFalse(TEXT("nor when she is told to"), M.Us->Company->Give(*Mate, EOrder::Attack));
		AProceduralStarship* Other = M.Add(EStarshipClass::Miranda, TEXT("USS Reliant"), FVector(0.0, -300.0, 0.0));
		if (Hers->GetPosture() != EVesselPosture::Passive) { TestFalse(TEXT("Nobody comes to us against a friend"), M.Us->Company->Ask(*Other)); TestTrue(TEXT("and it is said why"), M.Us->Systems->GetLog().ContainsByPredicate([](const auto& E) { return E.Text.Contains(TEXT("one of our own")); })); }
		else { AddError(TEXT("The Andorian let us be")); }
		// With her there to see it, she is with us no longer.
		M.Hit(Hers, 40.f); M.Go(1.f); TestTrue(TEXT("Seeing it done she leaves us"), !Mate->Conduct->IsCompany() && M.Us->Company->GetMembers().Num() == 0 && Mate->Conduct->GetFoe() != Hers);
	}
	return true;
}

#endif
