#include "PhotonTorpedo.h"
#include "FleetCompany.h"
#include "HullScarComponent.h"
#include "CloakContact.h"
#include "StarshipPawn.h"
#include "EngineUtils.h"
#include "Engine/DamageEvents.h"
#include "Components/BoxComponent.h"

#include "Components/PointLightComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "ExplosionEffect.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "SlonkMaterials.h"
#include "UObject/ConstructorHelpers.h"

/** How fast it gathers speed (cm/s2). */
static constexpr double SlonkTorpedoPull = 4.0e4;

APhotonTorpedo::APhotonTorpedo()
{
	PrimaryActorTick.bCanEverTick = true;

	Collision = CreateDefaultSubobject<USphereComponent>(TEXT("Collision"));
	Collision->InitSphereRadius(150.f);
	Collision->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Collision->SetCollisionObjectType(ECC_WorldDynamic);
	Collision->SetCollisionResponseToAllChannels(ECR_Block);
	Collision->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
	Collision->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	Collision->SetNotifyRigidBodyCollision(true);
	Collision->CanCharacterStepUpOn = ECB_No;
	SetRootComponent(Collision);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereFinder(TEXT("/Engine/BasicShapes/Sphere.Sphere"));

	Casing = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Casing"));
	Casing->SetupAttachment(Collision);
	Casing->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Casing->CastShadow = false;
	if (SphereFinder.Succeeded())
	{
		Casing->SetStaticMesh(SphereFinder.Object);
	}

	Halo = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Halo"));
	Halo->SetupAttachment(Collision);
	Halo->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Halo->CastShadow = false;
	Halo->SetTranslucentSortPriority(3);   // (by how near it is, with the steam of the springs)
	if (SphereFinder.Succeeded())
	{
		Halo->SetStaticMesh(SphereFinder.Object);
	}

	Light = CreateDefaultSubobject<UPointLightComponent>(TEXT("Light"));
	Light->SetupAttachment(Collision);
	Light->SetIntensityUnits(ELightUnits::Candelas);
	Light->SetIntensity(400000.f);
	Light->SetAttenuationRadius(25000.f);
	Light->SetLightColor(GlowColor);
	Light->CastShadows = false;

	Movement = CreateDefaultSubobject<UProjectileMovementComponent>(TEXT("Movement"));
	Movement->SetUpdatedComponent(Collision);
	Movement->ProjectileGravityScale = 0.f;
	Movement->bRotationFollowsVelocity = true;
	Movement->bShouldBounce = false;
	Movement->bSweepCollision = true;
	Movement->InitialSpeed = Speed;
	Movement->MaxSpeed = 0.f; // unlimited; homing can add speed

	Trail = CreateDefaultSubobject<UNiagaraComponent>(TEXT("Trail"));
	Trail->SetupAttachment(Collision);
	Trail->SetAutoActivate(false);
	Trail->SetTranslucentSortPriority(3);

	GlowMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(SlonkMaterials::TorpedoPath));
}

int32 APhotonTorpedo::InFlight = 0;

FVector APhotonTorpedo::GetWay() const { return Movement ? Movement->Velocity : FVector::ZeroVector; }

void APhotonTorpedo::BeginPlay()
{
	Super::BeginPlay();
	++InFlight;

	if (UMaterialInterface* Mat = SlonkMaterials::LoadOrFallback(GlowMaterial, TEXT("Torpedo")))
	{
		Casing->SetMaterial(0, Mat);
		Halo->SetMaterial(0, Mat);
	}
	Casing->SetRelativeScale3D(FVector(VisualRadius / 50.f));
	Halo->SetRelativeScale3D(FVector(VisualRadius * 1.8f / 50.f));
	Light->SetLightColor(GlowColor);

	if (UNiagaraSystem* System = TrailSystem.LoadSynchronous())
	{
		Trail->SetAsset(System);
		Trail->Activate(true);
	}

	Collision->OnComponentHit.AddDynamic(this, &APhotonTorpedo::OnHit);
	SetLifeSpan(LifeSeconds);
}

void APhotonTorpedo::EndPlay(const EEndPlayReason::Type Reason)
{
	InFlight = FMath::Max(InFlight - 1, 0);
	Super::EndPlay(Reason);
}

void APhotonTorpedo::Launch(const FVector& Direction, double InheritedSpeed, AActor* HomingTarget, const FVector& AimDirection)
{
	const FVector Dir = Direction.GetSafeNormal();
	LaunchSpeed = Speed + FMath::Max(0.0, InheritedSpeed); bHaveRel = false;
	Movement->InitialSpeed = LaunchSpeed;
	Movement->Velocity = Dir * LaunchSpeed;
	SetActorRotation(Dir.Rotation());
	// Straight out of the tube first; the turn toward the target is our own, in Tick, so it is a clean bank
	// at a set rate rather than the engine's homing acceleration bending the track from the first frame.
	Movement->bIsHomingProjectile = false;
	SeekTarget = HomingTarget;
	SeekOffset = FVector::ZeroVector;
	SeekDirection = AimDirection.GetSafeNormal();
	bSeeking = (HomingTarget != nullptr) || !SeekDirection.IsNearlyZero();

	if (AActor* MyOwner = GetOwner())
	{
		Collision->IgnoreActorWhenMoving(MyOwner, true);
		Collision->MoveIgnoreActors.AddUnique(MyOwner);
		// (Nor does it burst on one of our own that happens to be in the way.)
		for (AActor* A : UFleetCompanyComponent::SideOf(MyOwner)) { if (A != HomingTarget) { Collision->IgnoreActorWhenMoving(A, true); Collision->MoveIgnoreActors.AddUnique(A); } }
	}
}

double APhotonTorpedo::PaceFor(double AtLaunch, double DistanceCm, double TargetSpeed) const { return FMath::Max(AtLaunch, FMath::Min(FMath::Max(DistanceCm / 6.0, TargetSpeed + 4.0e4), TopSpeed)); }

FVector APhotonTorpedo::Lead(const FVector& To, const FVector& Velocity, double AtSpeed)
{
	// The first time t at which |To + Velocity t| = AtSpeed t. (That first meeting is never on the far side of us from the target.)
	const double A = Velocity.SizeSquared() - AtSpeed * AtSpeed, B = 2.0 * FVector::DotProduct(To, Velocity), C = To.SizeSquared();
	double T = -1.0;
	if (FMath::Abs(A) < 1.0e-6 * FMath::Max(AtSpeed * AtSpeed, 1.0)) { if (B < 0.0) { T = -C / B; } }
	else if (const double D = B * B - 4.0 * A * C; D >= 0.0)
	{
		const double R = FMath::Sqrt(D), T1 = (-B - R) / (2.0 * A), T2 = (-B + R) / (2.0 * A), Lo = FMath::Min(T1, T2), Hi = FMath::Max(T1, T2);
		T = Lo > 0.0 ? Lo : Hi;
	}
	return (T > 0.0 ? To + Velocity * T : To).GetSafeNormal();
}

double APhotonTorpedo::SecondsTo(const FVector& To, double Skin, const FVector& Velocity, double AtLaunch) const
{
	// (The last few seconds are left out of it: they go on the turn from the tube.)
	constexpr double Step = 0.1;
	double Pace = AtLaunch, Run = 0.0;
	for (double T = 0.0; T < LifeSeconds - 4.0; T += Step)
	{
		const double Off = FMath::Max((To + Velocity * T).Size() - Skin, 0.0);
		if (Run >= Off) { return T; }
		Pace = FMath::FInterpConstantTo(Pace, PaceFor(AtLaunch, Off - Run, Velocity.Size()), Step, SlonkTorpedoPull);
		Run += Pace * Step;
	}
	return -1.0;
}

int32 APhotonTorpedo::StandDown(const AActor& By, const AActor& Target)
{
	int32 Dead = 0;
	for (TActorIterator<APhotonTorpedo> It(By.GetWorld()); It; ++It)
	{
		APhotonTorpedo* T = *It; const AActor* From = T->GetOwner();
		// (What a craft of ours fired, we fired. And one that is after nobody was meant for her as likely as not.)
		const bool bHis = From == &By || (From && From->IsA<AStarshipPawn>() && By.IsA<AStarshipPawn>());
		if (!bHis || T->bDetonated || (T->SeekTarget.IsValid() && T->SeekTarget.Get() != &Target)) { continue; }
		T->bDetonated = true; T->Destroy(); ++Dead;
	}
	return Dead;
}

bool APhotonTorpedo::Met(AActor& Target, float DeltaTime)
{
	const FVector There = Target.GetActorLocation(), Rel = There - GetActorLocation(), Was = LastRel, Step = Rel - LastRel;
	const bool bHad = bHaveRel;
	LastRel = Rel; bHaveRel = true;
	// (A leap is not a course: she was put somewhere else, or went to warp.)
	if (!bHad || DeltaTime <= 0.f || Step.Size() > 1.0e6) { return false; }
	TargetVelocity += (Step / DeltaTime + Movement->Velocity - TargetVelocity) * FMath::Min(1.f, DeltaTime * 6.f);
	if (Step.IsNearlyZero()) { return false; }
	// Its path, as she sees it.
	FHitResult Hit; FCollisionQueryParams Params(SCENE_QUERY_STAT(TorpedoFuse), false, this);
	if (!Target.ActorLineTraceSingle(Hit, There - Was, There - Rel, Target.IsA<APawn>() ? ECC_Pawn : ECC_Visibility, Params)) { return false; }
	Detonate(Hit.ImpactPoint, &Target);
	return true;
}

void APhotonTorpedo::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	Age += DeltaTime;
	// A seeker that lost its track coasts on its last velocity, even during the straight run.
	if (SeekTarget.IsValid() && !SlonkCloak::CanTrack(SeekTarget.Get()))
	{
		SeekTarget.Reset();
		bSeeking = false;
	}
	if (SeekTarget.IsValid() && Movement && !bDetonated && Met(*SeekTarget, DeltaTime)) { return; }
	if (bSeeking && Age > StraightRunSeconds && Movement && !bDetonated)
	{
		FVector Want = SeekDirection;
		if (SeekTarget.IsValid())
		{
			// Where she will be, not where she is: one that comes on or crosses faster than it can turn is by it before it has turned.
			Want = Lead(SeekTarget->GetActorTransform().TransformPosition(SeekOffset) - GetActorLocation(), TargetVelocity, Movement->Velocity.Size());
		}
		const double CurSpeed = Movement->Velocity.Size();
		if (!Want.IsNearlyZero() && CurSpeed > 1.0)
		{
			const FVector Cur = Movement->Velocity / CurSpeed;
			const float MaxStep = FMath::DegreesToRadians(TurnRateDegPerSecond) * DeltaTime;
			const float Angle = FMath::Acos(FMath::Clamp((float)FVector::DotProduct(Cur, Want), -1.f, 1.f));
			FVector NewDir = Want;
			if (Angle > MaxStep)
			{
				const FVector Axis = FVector::CrossProduct(Cur, Want).GetSafeNormal();
				NewDir = Axis.IsNearlyZero() ? Cur : Cur.RotateAngleAxisRad(MaxStep, Axis);
			}
			// Faster the further it has to go, and always faster than what it is after.
			double Pace = CurSpeed;
			if (SeekTarget.IsValid())
			{
				Pace = FMath::FInterpConstantTo(CurSpeed, PaceFor(LaunchSpeed, FVector::Dist(SeekTarget->GetActorLocation(), GetActorLocation()), TargetVelocity.Size()), (double)DeltaTime, SlonkTorpedoPull);
			}
			Movement->Velocity = NewDir * Pace;
			SetActorRotation(NewDir.Rotation());
		}
	}
	// Pulsing halo.
	const float Pulse = 1.f + 0.25f * FMath::Sin(Age * 30.f);
	Halo->SetRelativeScale3D(FVector(VisualRadius * 1.8f * Pulse / 50.f));
	Light->SetIntensity(400000.f * Pulse);
}

void APhotonTorpedo::OnHit(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit)
{
	if (OtherActor == GetOwner())
	{
		return;
	}
	Detonate(Hit.ImpactPoint.IsNearlyZero() ? GetActorLocation() : FVector(Hit.ImpactPoint), OtherActor);
}

void APhotonTorpedo::Detonate(const FVector& Location, AActor* DirectHit)
{
	if (bDetonated)
	{
		return;
	}
	bDetonated = true;

	// Resolve the flash before spending the shield charge. Radial damage still
	// uses the original collision, so the existing range and falloff are unchanged.
	DirectVictim = DirectHit;
	const FVector Burst = DirectHit ? SlonkImpact::BeamEnd(DirectHit, Location, GetActorForwardVector()) : Location;
	TArray<AActor*> Ignore;
	if (AActor* MyOwner = GetOwner())
	{
		Ignore.Add(MyOwner);
	}
	// (One of our own that is beside it takes no harm, unless it was meant for her.)
	for (AActor* A : UFleetCompanyComponent::SideOf(GetOwner())) { if (A != SeekTarget.Get()) { Ignore.AddUnique(A); } }
	// The starships take the burst directly. The engine's radial damage traces the visibility channel to each
	// victim, which a hull's box ignores, so it fakes its contact at the box's centre and then scales the damage by
	// the distance to that centre: a hull three hundred metres long takes nothing from a burst off its rim. Each hull
	// in reach gets the event with the real nearest point of its box as the contact.
	if (UWorld* World = GetWorld())
	{
		for (TActorIterator<AStarshipPawn> It(World); It; ++It)
		{
			AStarshipPawn* Ship = *It;
			if (!Ship || Ignore.Contains(Ship) || !Ship->CollisionBox || Ship->IsActorBeingDestroyed()) { continue; }
			const FTransform& BoxT = Ship->CollisionBox->GetComponentTransform();
			const FVector E = Ship->CollisionBox->GetUnscaledBoxExtent();
			const FVector L = BoxT.InverseTransformPosition(Location);
			const FVector Closest = BoxT.TransformPosition(FVector(FMath::Clamp(L.X, -E.X, E.X), FMath::Clamp(L.Y, -E.Y, E.Y), FMath::Clamp(L.Z, -E.Z, E.Z)));
			const double Dist = FVector::Dist(Closest, Location);
			if (Dist > DamageRadius) { continue; }
			FRadialDamageEvent Event;
			Event.Origin = Location;
			Event.Params = FRadialDamageParams(Damage, Damage, 0.f, DamageRadius, 1.f);
			FHitResult Hit;
			Hit.Init(Location, Closest);
			Hit.bBlockingHit = true;
			Hit.Location = Closest;
			Hit.ImpactPoint = Closest;
			Hit.ImpactNormal = Dist > 1.0 ? (Location - Closest) / Dist : FVector::UpVector;
			Hit.Normal = Hit.ImpactNormal;
			Hit.Component = Ship->CollisionBox;
			Hit.HitObjectHandle = FActorInstanceHandle(Ship);
			Event.ComponentHits.Add(Hit);
			Ship->TakeDamage(Damage, Event, GetInstigatorController(), this);
			Ignore.Add(Ship);
		}
	}
	UGameplayStatics::ApplyRadialDamage(this, Damage, Location, DamageRadius, nullptr, Ignore, this, GetInstigatorController(), /*bDoFullDamage*/ true);
	AExplosionEffect::SpawnExplosion(GetWorld(), Burst, ExplosionRadius, 1.0f);
	Destroy();
}
