#include "SpaceVessel.h"
#include "HullScarComponent.h"
#include "ShipConduct.h"
#include "VesselDesign.h"
#include "StarshipPawn.h"
#include "ScienceScannerComponent.h"
#include "SnareComponent.h"
#include "WarpDriveComponent.h"
#include "PhaserBeam.h"
#include "Components/DynamicMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
	constexpr auto PulsePath = TEXT("/Game/Slonk/Materials/Plating/M_SensorSweep.M_SensorSweep");
	constexpr float SweepSeconds = 2.5f;
	constexpr float ReturnSeconds = 1.45f;
	constexpr double SweepRadius = 12.e5;

	FVector FlankPoint(FVector Start, FVector End, FVector Side, double Progress)
	{
		const double U = FMath::SmoothStep(0.,1.,Progress);
		return FMath::Lerp(Start,End,U) + Side*(4.*U*(1.-U));
	}
}

bool UScienceScannerComponent::ActiveSweep()
{
	auto* Pilot = Cast<AStarshipPawn>(GetOwner());
	if (!Pilot || SweepCooldown>0.f || (Pilot->WarpDrive && Pilot->WarpDrive->IsWarpEngaged())) { return false; }
	if (!SweepMesh)
	{
		auto* Sphere = LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere"));
		auto* Mat = LoadObject<UMaterialInterface>(nullptr,PulsePath);
		if (!Sphere || !Mat) { return false; }
		SweepMesh = NewObject<UStaticMeshComponent>(Pilot);
		SweepMesh->SetupAttachment(Pilot->GetRootComponent());
		SweepMesh->SetStaticMesh(Sphere);
		SweepMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		SweepMesh->SetGenerateOverlapEvents(false);
		SweepMesh->SetCastShadow(false);
		SweepMID = UMaterialInstanceDynamic::Create(Mat,this);
		SweepMesh->SetMaterial(0,SweepMID);
		SweepMesh->SetVisibility(false);
		SweepMesh->RegisterComponent();
	}
	SweepHits.Reset();
	SweepAge = 0.f;
	SweepCooldown = 8.f;
	return true;
}

double UScienceScannerComponent::SweepReachCm() const { return SweepAge<0.f ? -1. : SweepRadius*FMath::Min(1.f,SweepAge/SweepSeconds); }

void UScienceScannerComponent::TickSweep(float DeltaTime)
{
	SweepCooldown = FMath::Max(0.f,SweepCooldown-DeltaTime);
	if (SweepAge<0.f) { return; }
	auto* Pilot = CastChecked<AStarshipPawn>(GetOwner());
	const bool AtWarp = Pilot->WarpDrive && Pilot->WarpDrive->IsWarpEngaged();
	SweepAge += DeltaTime;
	const float U = FMath::Min(1.f,SweepAge/SweepSeconds);
	if (!AtWarp)
	{
		const double Radius = SweepRadius*U;
		SweepMesh->SetWorldScale3D(FVector(FMath::Max(1.,Radius/50.)));
		SweepMID->SetScalarParameterValue(TEXT("Progress"),U);
		for (TActorIterator<AProceduralStarship> It(GetWorld()); It; ++It)
		{
			if (It->IsAway() || It->IsDying() || SweepHits.Contains(*It)) { continue; }
			if (FVector::DistSquared(It->GetActorLocation(),Pilot->GetActorLocation())<=Radius*Radius)
			{
				SweepHits.Add(*It);
				It->SweepReturn(Pilot);
				if (USnareComponent* Snares = USnareComponent::Of(Pilot)) { Snares->Swept(**It); }
			}
		}
	}
	if (AtWarp || U>=1.f) { SweepAge = -1.f; }
	SweepMesh->SetVisibility(SweepAge>=0.f);
}

void AProceduralStarship::SweepReturn(AActor* Observer)
{
	if (!Observer || !CloakField || CloakPhase<1.f || bBeyondHorizon || IsAway()) { return; }
	if (!ReturnMID)
	{
		auto* Mat = LoadObject<UMaterialInterface>(nullptr,PulsePath);
		if (!Mat) { return; }
		ReturnMID = UMaterialInstanceDynamic::Create(Mat,this);
		ReturnMID->SetScalarParameterValue(TEXT("EchoLength"),SizeCm);
	}
	EchoObserver = Observer;
	EchoTime = ReturnSeconds;
	ReturnMID->SetScalarParameterValue(TEXT("Progress"),0.f);
	CloakField->SetOverrideRenderMaterial(ReturnMID);
	CloakField->SetVisibility(true);
}

void AProceduralStarship::TickSweepReturn(float DeltaTime)
{
	EchoTime = FMath::Max(0.f,EchoTime-DeltaTime);
	if (CloakPhase<1.f || !EchoObserver.IsValid() || IsAway() || bBeyondHorizon) { EchoTime=0.f; }
	if (EchoTime>0.f)
	{
		ReturnMID->SetScalarParameterValue(TEXT("Progress"),1.f-EchoTime/ReturnSeconds);
		return;
	}
	CloakField->SetOverrideRenderMaterial(CloakFieldMID);
	CloakField->SetVisibility(!bBeyondHorizon && !IsAway() && CloakPhase>.1f && CloakPhase<1.f);
	EchoObserver.Reset();
}

bool AProceduralStarship::Declares() const
{
	return bDeclares && !SlonkDesign::IsKlingon(ShipClass) && !SlonkDesign::IsRomulan(ShipClass) && !SlonkDesign::IsOrion(ShipClass);
}

EVesselPosture AProceduralStarship::GetPosture() const
{
	// Out of her cloak on an attack she has a moment before she fires. (Cloaked she is not seen to be about anything.)
	if (IsCloakActive()) { return EVesselPosture::Passive; }
	if (!AmbushTarget.IsValid()) { return Conduct ? Conduct->GetPosture() : EVesselPosture::Passive; }
	return VolleyBeam.IsValid() ? EVesselPosture::Firing : EVesselPosture::Charging;
}

void AProceduralStarship::StartAmbush(AStarshipPawn* Pilot)
{
	// Explicitly paired ships only. An unmatched ship keeps its normal evasion.
	if (!Pilot || GetDistanceTo(Pilot)>SweepRadius) { return; }
	for (TActorIterator<AProceduralStarship> It(GetWorld()); It; ++It)
	{
		auto* Wing = *It;
		if (Wing==this || Wing->AmbushPair!=AmbushPair || !Wing->bAutoEvade ||
			!FMath::IsNearlyEqual(Wing->CloakSeconds,CloakSeconds) ||
			!SlonkDesign::IsRomulan(Wing->ShipClass) || Wing->IsAway() || Wing->bBeyondHorizon ||
			Wing->bTractored || Wing->IsCloakActive() || Wing->EvadeCooldown>0.f ||
			Wing->GetDistanceTo(Pilot)>SweepRadius || !Wing->SetCloaked(true)) { continue; }
		Wing->bEvading = true;
		Wing->EvadeRemaining = EvadeRemaining;
		const FVector Right = Pilot->GetActorRightVector();
		double Sign = FVector::DotProduct(GetActorLocation()-Wing->GetActorLocation(),Right)>=0. ? 1. : -1.;
		for (auto* Ship : {this,Wing})
		{
			Ship->AmbushTarget = Pilot;
			Ship->AttackStart = Ship->ToUniverse(Ship->GetActorLocation());
			Ship->AttackEnd = Ship->ToUniverse(Pilot->GetActorLocation()-Pilot->GetActorForwardVector()*86000.
				+Right*(Sign*102000.)+Pilot->GetActorUpVector()*(Sign*21000.));
			Ship->Outward = Right*(Sign*146000.)+Pilot->GetActorUpVector()*(Sign*69000.);
			Ship->VolleyTime = Ship==this ? 0.f : -.32f;
			Sign *= -1.;
		}
		return;
	}
}

bool AProceduralStarship::TickAmbush(float DeltaTime)
{
	auto* Pilot = AmbushTarget.Get();
	if (!Pilot || bTractored || bBeyondHorizon || IsAway() || !bAutoEvade ||
		(Pilot->WarpDrive && Pilot->WarpDrive->IsWarpEngaged()) || Pilot->GetDistanceTo(this)>SweepRadius)
	{
		AmbushTarget.Reset();
		return false;
	}
	const double T = bEvading ? 1.-EvadeRemaining/6. : 1.;
	const FVector Next = ToWorld(FlankPoint(AttackStart,AttackEnd,Outward,T));
	const FVector Previous = GetActorLocation();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(Ambush),false,this);
	if (!Previous.Equals(Next,1.) && GetWorld()->SweepTestByChannel(Previous,Next,FQuat::Identity,ECC_Pawn,
		FCollisionShape::MakeSphere(GetBoundingRadiusCm()),Params))
	{
		AmbushTarget.Reset();
		return false;
	}
	Velocity = (Next-Previous)/FMath::Max(.0001f,DeltaTime);
	WreckVelocity = Velocity;
	const FVector Toward = Pilot->GetActorLocation()-Next;
	const FVector Travel = FlankPoint(AttackStart,AttackEnd,Outward,T+.01)-Next;
	FRotator Face = (T<.80 && !Travel.IsNearlyZero() ? Travel : Toward).Rotation();
	Face.Roll = 24.*FMath::Sin(2.*UE_DOUBLE_PI*T);
	SetActorLocationAndRotation(Next,FQuat::Slerp(GetActorQuat(),Face.Quaternion(),FMath::Min(1.f,DeltaTime*3.f)));
	if (IsCloakActive()) { return true; }

	// Stagger one short burst per ship, subject to facing, range and actual obstruction.
	VolleyTime += DeltaTime;
	if (VolleyTime>.76f || Toward.Size()>3.e5 || Toward.Size()<SizeCm*.6)
	{
		AmbushTarget.Reset();
		return false;
	}
	if (VolleyTime<=0.f || GetActorForwardVector().Dot(Toward.GetSafeNormal())<.97) { return true; }
	// Match the illuminated forward emitters in RomulanHulls.cpp.
	const double PortZ = ShipClass==EStarshipClass::RomulanBirdOfPrey ? -.006 :
		ShipClass==EStarshipClass::RomulanStormwing ? -.023 : -.044;
	const FVector Start = GetActorTransform().TransformPosition(FVector(.5,0.,PortZ)*SizeCm);
	const FVector Dir = (Pilot->GetActorLocation()-Start).GetSafeNormal();
	FHitResult Hit;
	if (!GetWorld()->LineTraceSingleByChannel(Hit,Start,Pilot->GetActorLocation(),ECC_Pawn,Params)
		|| Hit.GetActor()!=Pilot) { return true; }
	auto* Beam = VolleyBeam.Get();
	if (!Beam)
	{
		Beam = GetWorld()->SpawnActorDeferred<APhaserBeam>(APhaserBeam::StaticClass(),FTransform(Start),this);
		if (!Beam) { return true; }
		Beam->BeamColor = FLinearColor(.07f,1.f,.32f);
		Beam->BeamThickness = 420.f;
		Beam->FinishSpawning(FTransform(Start));
		VolleyBeam = Beam;
	}
	Beam->SetBeam(Start, SlonkImpact::BeamFrom(Start, Pilot, Hit.ImpactPoint, Dir), true);
	Beam->SetLifeSpan(.09f);
	UGameplayStatics::ApplyPointDamage(Pilot,12.f*DeltaTime,Dir,Hit,nullptr,this,nullptr);
	return true;
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRomulanAmbushTest,"Slonk.Vessel.RomulanAmbush",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRomulanAmbushTest::RunTest(const FString&)
{
	auto* Material = LoadObject<UMaterialInterface>(nullptr,PulsePath);
	if (!TestNotNull(TEXT("Sweep and echo material"),Material)) { return false; }
	TestTrue(TEXT("Additive wave"),Material->GetBlendMode()==BLEND_Additive);
	for (const auto* Key : {TEXT("Progress"),TEXT("EchoLength")})
	{
		float Default = -1.f;
		TestTrue(Key,Material->GetScalarParameterValue(FHashedMaterialParameterInfo(Key),Default) && Default==0.f);
	}
	const FVector Start(560000.,96000.,0.);
	const FVector End(-86000.,102000.,21000.);
	const FVector Side(0.,146000.,69000.);
	TestTrue(TEXT("No jump on engagement"),FlankPoint(Start,End,Side,0.).Equals(Start));
	TestTrue(TEXT("Stops on assigned flank"),FlankPoint(Start,End,Side,1.).Equals(End));
	for (int I=0; I<=120; ++I)
	{
		const FVector P = FlankPoint(Start,End,Side,I/120.);
		TestTrue(TEXT("Test route clears the player"),P.Size()>1.2e5 && P.Y>90000.);
	}
	return true;
}
#endif
