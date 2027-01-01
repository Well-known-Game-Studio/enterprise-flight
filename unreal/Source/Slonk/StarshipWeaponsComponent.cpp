#include "StarshipWeaponsComponent.h"
#include "HullScarComponent.h"
#include "CloakContact.h"
#include "FleetCompany.h"
#include "GameClock.h"
#include "ContactWatch.h"
#include "ShipSystemsComponent.h"
#include "SpaceVessel.h"
#include "ScienceScannerComponent.h"
#include "ReadingsComponent.h"
#include "StarshipPawn.h"

#include "CollisionQueryParams.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "PhaserBeam.h"
#include "PhotonTorpedo.h"
#include "SpaceTarget.h"
#include "StarshipMovementComponent.h"

UStarshipWeaponsComponent::UStarshipWeaponsComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;

	PhaserBeamClass = APhaserBeam::StaticClass();
	TorpedoClass = APhotonTorpedo::StaticClass();

	// Defaults for a 305 m Constitution-refit hull centred on the root; the pawn lays the banks out on its mesh.
	PhaserBanks = { FPhaserBank(TEXT("DorsalFwd"), FVector(10600.0, 0.0, 2000.0), FVector::UpVector), FPhaserBank(TEXT("VentralFwd"), FVector(10600.0, 0.0, -600.0), FVector::DownVector) };
	// One launcher with two tubes side by side, at the foot of the neck directly above the deflector dish, facing
	// forward. The mouths sit in the two recessed door panes of the refit mesh (|y| 2.8 m, z -3.2 m); the pawn
	// overwrites these from its measured TorpedoTubeCentre when it lays out the hull.
	TorpedoTubeOffsets = { FVector(3170.0, -281.0, -323.0), FVector(3170.0, 281.0, -323.0) };
}

void UStarshipWeaponsComponent::BeginPlay()
{
	Super::BeginPlay();
	PhaserEnergy = 1.f;
}

void UStarshipWeaponsComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	DestroyBeams();
	Super::EndPlay(EndPlayReason);
}

bool UStarshipWeaponsComponent::GetViewRay(FVector& OutOrigin, FVector& OutDirection) const
{
	const APawn* Pawn = Cast<APawn>(GetOwner());
	if (Pawn)
	{
		if (const APlayerController* PC = Cast<APlayerController>(Pawn->GetController()))
		{
			FRotator ViewRot;
			PC->GetPlayerViewPoint(OutOrigin, ViewRot);
			OutDirection = ViewRot.Vector();
			return true;
		}
	}
	if (GetOwner())
	{
		OutOrigin = GetOwner()->GetActorLocation();
		OutDirection = GetOwner()->GetActorForwardVector();
		return true;
	}
	return false;
}

bool UStarshipWeaponsComponent::CanSelectSector() const
{
	const auto* Pilot = Cast<AStarshipPawn>(GetOwner());
	const auto* Vessel = Cast<ASpaceVessel>(LockedTarget.Get());
	return Pilot && Pilot->Scanner && IsValid(Vessel) && Pilot->Scanner->HasSectorScan(Vessel)
		&& SlonkCloak::CanTrack(Vessel) && SlonkCloak::WeaponsFree(Pilot) && !Vessel->IsDying()
		&& Vessel->ActorHasTag(ASpaceTarget::TargetableTag)
		&& UContactWatchComponent::RangeCm(Pilot,Vessel)<=TargetScanRange;
}

bool UStarshipWeaponsComponent::SelectSector(int32 Number)
{
	AskedPart=SlonkSectors::EPart::Count; bToAim=false; bAimWorks=false;
	if (!Number) { SectorTarget.Reset(); Selected=0; return true; }
	auto* Vessel = Cast<ASpaceVessel>(LockedTarget.Get());
	if (!CanSelectSector() || Number<1 || !Vessel->Sectors.Sites.IsValidIndex(Number-1)) { return false; }
	SectorTarget=Vessel;
	SectorRevision=Vessel->Sectors.Revision;
	Selected=Number;
	bAimWorks=Vessel->Sectors.Sites[Number-1].LocalPower()>0.f;
	return true;
}

/** Where we are, as she has it. */
static FVector SeenFrom(const AActor* Us, const AActor& Her) { return Her.GetActorTransform().InverseTransformPosition(Us ? Us->GetActorLocation() : FVector::ZeroVector); }

bool UStarshipWeaponsComponent::AimAt(SlonkSectors::EPart Part, SlonkSectors::EWhere Where)
{
	if (!CanSelectSector()) { return false; }
	const ASpaceVessel* Vessel = CastChecked<ASpaceVessel>(LockedTarget.Get());
	const int32 Number = SlonkSectors::FindPart(Vessel->Sectors, Part, Where, SeenFrom(GetOwner(), *Vessel));
	if (!Number || !SelectSector(Number)) { return false; }
	AskedPart = Part; AskedWhere = Where;
	return true;
}

void UStarshipWeaponsComponent::AimWhenScanned(SlonkSectors::EPart Part, SlonkSectors::EWhere Where)
{
	SelectSector(0); AskedPart = Part; AskedWhere = Where; bToAim = LockedTarget != nullptr;
}

FString UStarshipWeaponsComponent::AimText() const
{
	return bToAim ? SlonkSectors::SayPart(AskedPart, AskedWhere) + TEXT(", once scanned") : SectorNumber() ? SectorReadout() : FString();
}

/** What was asked for before she had been scanned is aimed at when she has been; and the captain hears when what we aim at is out. */
void UStarshipWeaponsComponent::KeepAim()
{
	using namespace SlonkSectors;
	const AStarshipPawn* Us = Cast<AStarshipPawn>(GetOwner()); const ASpaceVessel* Her = Cast<ASpaceVessel>(LockedTarget.Get());
	if (!Us || !Her) { return; }
	auto Say = [Us](const FString& Text) { if (Us->Systems && !Us->IsShuttle()) { Us->Systems->Report(EStation::Tactical, Text); } else { Us->ScreenMessage(Text, FColor::Cyan); } };
	const EPart Part = AskedPart; const EWhere Where = AskedWhere; const FVector From = SeenFrom(Us, *Her);
	if (bToAim)
	{
		if (CanSelectSector())
		{
			FString No; FindPart(Her->Sectors, Part, Where, From, &No);
			if (AimAt(Part, Where)) { Say(FString::Printf(TEXT("Scan complete. Aiming at her %s, Captain."), *SaySector(Her->Sectors.Sites[SectorNumber() - 1]))); } else { SelectSector(0); Say(No); }
		}
		else if (!Us->Scanner || !Us->Scanner->IsBusy() || Us->Scanner->GetTarget() != Her) { SelectSector(0); const bool bFar = Us->Scanner && Us->Scanner->HasSectorScan(Her); Say((bFar ? TEXT("She's too far off, Captain. I have no fix on her ") : TEXT("We've lost the scan, Captain. I have no fix on her ")) + SayPart(Part, Where) + TEXT(".")); }
		return;
	}
	const int32 Number = SectorNumber(); if (!Number || !bAimWorks || Her->Sectors.Sites[Number - 1].LocalPower() > 0.f) { return; }
	bAimWorks = false; const FString Out = SaySector(Her->Sectors.Sites[Number - 1]);
	// ("Her engines" are all of them, one after another.)
	if (Part != EPart::Count && Where == EWhere::Anywhere && AimAt(Part, Where)) { Say(FString::Printf(TEXT("Her %s is out. Shifting to the %s."), *Out, *SaySector(Her->Sectors.Sites[SectorNumber() - 1]))); }
	else { Say(FString::Printf(TEXT("Her %s is out, Captain."), *Out)); }
}

int32 UStarshipWeaponsComponent::SectorNumber() const
{
	if (!Selected || SectorTarget.Get()!=LockedTarget.Get() || !CanSelectSector()) { return 0; }
	const auto* Vessel = CastChecked<ASpaceVessel>(LockedTarget.Get());
	return SectorRevision==Vessel->Sectors.Revision && Vessel->Sectors.Sites.IsValidIndex(Selected-1) ? Selected : 0;
}

FString UStarshipWeaponsComponent::SectorReadout() const
{
	const int32 Number=SectorNumber();
	return Number ? CastChecked<ASpaceVessel>(LockedTarget.Get())->Sectors.Sites[Number-1].Readout() : FString(TEXT("Center mass"));
}

FVector UStarshipWeaponsComponent::GetAimPoint() const
{
	if (IsValid(LockedTarget) && SlonkCloak::CanTrack(LockedTarget))
	{
		if (const int32 Number=SectorNumber())
		{
			const auto* Ship=CastChecked<ASpaceVessel>(LockedTarget.Get());
			return Ship->GetActorTransform().TransformPosition(Ship->Sectors.Sites[Number-1].Aim);
		}
		return LockedTarget->GetActorLocation();
	}
	FVector Origin, Dir;
	if (GetViewRay(Origin, Dir))
	{
		// Aim through the centre of the screen: trace from the view origin so the reticle is honest.
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(PhaserAim), false);
		Params.AddIgnoredActor(GetOwner());
		for (AActor* A : UFleetCompanyComponent::SideOf(GetOwner())) { if (A != LockedTarget) { Params.AddIgnoredActor(A); } }
		if (GetWorld() && GetWorld()->LineTraceSingleByChannel(Hit, Origin, Origin + Dir * PhaserRange * 2.0, ECC_Visibility, Params))
		{
			// Blind fire can still collide, but the reticle cannot range a hidden hull.
			if (SlonkCloak::CanTrack(Hit.GetActor())) { return Hit.ImpactPoint; }
		}
		return Origin + Dir * PhaserRange * 2.0;
	}
	return FVector::ZeroVector;
}

void UStarshipWeaponsComponent::StartPhasers()
{
	bPhasersFiring = SlonkCloak::WeaponsFree(GetOwner()) && SlonkCloak::CanTrack(LockedTarget); Burst = 0.f; BurstOn.Reset();
}

void UStarshipWeaponsComponent::FirePhasersFor(float Seconds) { StartPhasers(); Burst = bPhasersFiring ? Seconds : 0.f; }

void UStarshipWeaponsComponent::StopPhasers()
{
	bPhasersFiring = false; Burst = 0.f; BurstOn.Reset();
	DestroyBeams();
}

void UStarshipWeaponsComponent::DestroyBeams()
{
	for (APhaserBeam* Beam : ActiveBeams)
	{
		if (Beam)
		{
			Beam->Destroy();
		}
	}
	ActiveBeams.Reset();
}

void UStarshipWeaponsComponent::UpdatePhasers(float DeltaTime)
{
	AActor* Owner = GetOwner();
	UWorld* World = GetWorld();
	if (!Owner || !World)
	{
		return;
	}

	const bool bWantFire = SlonkCloak::WeaponsFree(Owner) && bPhasersFiring && PhaserEnergy > 0.f;
	if (!bWantFire)
	{
		FiringBanks.Reset();
		if (ActiveBeams.Num() > 0)
		{
			DestroyBeams();
		}
		const float Recharge = PhaserRechargeSeconds > 0.f ? DeltaTime / PhaserRechargeSeconds : 1.f;
		PhaserEnergy = FMath::Min(1.f, PhaserEnergy + Recharge);
		return;
	}

	// (With the ship thrown about, the gunners are out by what they have not made up for yet.)
	const AStarshipPawn* Thrown = Cast<AStarshipPawn>(Owner);
	const FVector AimPoint = (BurstOn.IsValid() ? BurstOn->GetActorTransform().TransformPosition(BurstAim) : GetAimPoint()) + (Thrown ? Thrown->AimShake() : FVector::ZeroVector);
	const FTransform ShipTransform = Owner->GetActorTransform();

	// Rank the banks by how squarely they face the aim point. A bank looking the other way cannot bear at all,
	// so a target astern is engaged from the stern banks and one below from the ventral saucer banks.
	struct FChoice { int32 Bank; double Cos; };
	TArray<FChoice> Choices;
	const double MinCos = FMath::Cos(FMath::DegreesToRadians(FMath::Clamp(PhaserBankArc, 1.f, 179.f)));
	for (int32 i = 0; i < PhaserBanks.Num(); ++i)
	{
		const FVector Centre = ShipTransform.TransformPosition(PhaserBanks[i].Offset);
		const FVector Dir = (AimPoint - Centre).GetSafeNormal();
		const FVector Normal = ShipTransform.TransformVectorNoScale(PhaserBanks[i].Normal).GetSafeNormal();
		const double Cos = FVector::DotProduct(Dir, Normal);
		if (Cos >= MinCos)
		{
			Choices.Add({ i, Cos });
		}
	}
	Choices.Sort([](const FChoice& A, const FChoice& B) { return A.Cos > B.Cos; });
	const int32 NumFiring = FMath::Min(Choices.Num(), FMath::Max(MaxFiringBanks, 1));

	// One beam from every emitter of each firing bank (a dual bank fires twin beams), each carrying its share of
	// the bank's damage.
	struct FShot { int32 Bank; FVector Start; FVector Dir; float Share; };
	TArray<FShot> Shots;
	FiringBanks.Reset();
	for (int32 k = 0; k < NumFiring; ++k)
	{
		const FPhaserBank& Bank = PhaserBanks[Choices[k].Bank];
		const int32 NumEmitters = FMath::Max(Bank.Emitters.Num(), 1);
		for (int32 e = 0; e < NumEmitters; ++e)
		{
			const FVector Start = ShipTransform.TransformPosition(Bank.Emitters.IsValidIndex(e) ? Bank.Emitters[e] : Bank.Offset);
			Shots.Add({ Choices[k].Bank, Start, (AimPoint - Start).GetSafeNormal(), 1.f / NumEmitters });
		}
		FiringBanks.Add(Choices[k].Bank);
	}

	// Spawn beams lazily, one per shot.
	while (ActiveBeams.Num() < Shots.Num())
	{
		FActorSpawnParameters Params;
		Params.Owner = Owner;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		APhaserBeam* Beam = World->SpawnActor<APhaserBeam>(PhaserBeamClass ? *PhaserBeamClass : APhaserBeam::StaticClass(), ShipTransform, Params);
		if (!Beam)
		{
			break;
		}
		ActiveBeams.Add(Beam);
	}

	bool bAnyFired = false; const TArray<AActor*> Side = UFleetCompanyComponent::SideOf(Owner);
	for (int32 Slot = 0; Slot < ActiveBeams.Num(); ++Slot)
	{
		APhaserBeam* Beam = ActiveBeams[Slot];
		if (!Beam)
		{
			continue;
		}
		if (Slot >= Shots.Num())
		{
			Beam->SetActorHiddenInGame(true);
			continue;
		}
		const FShot& C = Shots[Slot];
		Beam->SetActorHiddenInGame(false);

		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(PhaserBeam), false);
		Params.AddIgnoredActor(Owner);
		for (AActor* A : Side) { if (A != PhaserTarget()) { Params.AddIgnoredActor(A); } }
		const FVector TraceEnd = C.Start + C.Dir * PhaserRange;
		const bool bHit = World->LineTraceSingleByChannel(Hit, C.Start, TraceEnd, ECC_Visibility, Params);
		const FVector End = bHit ? SlonkImpact::BeamFrom(C.Start, Hit.GetActor(), Hit.ImpactPoint, C.Dir) : TraceEnd;
		Beam->SetBeam(C.Start, End, bHit);
		bAnyFired = true;

		if (bHit && Hit.GetActor())
		{
			AController* Instigator = Cast<APawn>(Owner) ? Cast<APawn>(Owner)->GetController() : nullptr;
			Beam->ApplyHit(Hit.GetActor(), PhaserDamagePerSecond * DeltaTime * C.Share, C.Dir, Hit, Instigator, Owner);
		}
	}

	if (bAnyFired)
	{
		const float Drain = PhaserFireSeconds > 0.f ? DeltaTime / PhaserFireSeconds : 1.f;
		PhaserEnergy = FMath::Max(0.f, PhaserEnergy - Drain);
	}
}

float UStarshipWeaponsComponent::GetTorpedoReadiness() const
{
	float Best = TorpedoTubeOffsets.Num() > 0 ? 0.f : 1.f;
	for (int32 i = 0; i < TorpedoTubeOffsets.Num(); ++i)
	{
		Best = FMath::Max(Best, GetTubeReadiness(i));
	}
	return Best;
}

float UStarshipWeaponsComponent::GetTubeReadiness(int32 Tube) const
{
	if (!TubeTimers.IsValidIndex(Tube) || TorpedoCooldown <= 0.f)
	{
		return 1.f;
	}
	return FMath::Clamp(1.f - TubeTimers[Tube] / TorpedoCooldown, 0.f, 1.f);
}

static double SurfaceDistance(const AActor& A, double ToCentre);

bool UStarshipWeaponsComponent::FireTorpedo()
{
	AActor* Owner = GetOwner();
	UWorld* World = GetWorld();
	if (!Owner || !World || TorpedoTubeOffsets.Num() == 0 || !SlonkCloak::WeaponsFree(Owner) ||
		(LockedTarget && (!IsValid(LockedTarget) || !SlonkCloak::CanTrack(LockedTarget))))
	{
		return false;
	}
	if (TubeTimers.Num() != TorpedoTubeOffsets.Num())
	{
		TubeTimers.Init(0.f, TorpedoTubeOffsets.Num());
	}
	// Tubes alternate; a tube still reloading is skipped, so with two tubes a pair goes out back to back.
	int32 TubeIndex = INDEX_NONE;
	for (int32 k = 0; k < TorpedoTubeOffsets.Num(); ++k)
	{
		const int32 Candidate = (NextTube + k) % TorpedoTubeOffsets.Num();
		if (TubeTimers[Candidate] <= 0.f)
		{
			TubeIndex = Candidate;
			break;
		}
	}
	if (TubeIndex == INDEX_NONE || (!bUnlimitedTorpedoes && TorpedoesCarried <= 0))
	{
		return false;
	}
	// (One sent after somebody it cannot come up with is one thrown away.)
	if (IsValid(LockedTarget))
	{
		const APhotonTorpedo* Kind = GetDefault<APhotonTorpedo>(TorpedoClass ? *TorpedoClass : APhotonTorpedo::StaticClass());
		const FVector To = LockedTarget->GetActorLocation() - Owner->GetActorLocation(); const double Off = SurfaceDistance(*LockedTarget, To.Size());
		if (Kind->SecondsTo(To, To.Size() - Off, LockVelocity, Kind->Speed + FMath::Max(0.0, FVector::DotProduct(OwnVelocity(), Owner->GetActorForwardVector()))) < 0.0)
		{
			const AStarshipPawn* Us = Cast<AStarshipPawn>(Owner);
			const bool bFar = Off > APhotonTorpedo::ReachCm;
			if (Us && Us->Systems) { Us->Systems->Report(EStation::Tactical, FString::Printf(TEXT("The target is %s off%s"), *SlonkWatch::SayRange(Off), bFar ? *FString::Printf(TEXT(", Captain. The torpedoes reach %s."), *SlonkWatch::SayRange(APhotonTorpedo::ReachCm)) : TEXT(" and going, Captain. A torpedo would not come up with her."))); }
			return false;
		}
	}
	NextTube = (TubeIndex + 1) % TorpedoTubeOffsets.Num();

	const FTransform ShipTransform = Owner->GetActorTransform();
	const FVector Tube = ShipTransform.TransformPosition(TorpedoTubeOffsets[TubeIndex]);
	// Straight out of the tube along the hull's axis; the torpedo itself banks toward the target once clear.
	const FVector ShipForward = ShipTransform.GetUnitAxis(EAxis::X);
	const FVector AimDir = (GetAimPoint() - Tube).GetSafeNormal();

	FActorSpawnParameters Params;
	Params.Owner = Owner;
	Params.Instigator = Cast<APawn>(Owner);
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	APhotonTorpedo* Torpedo = World->SpawnActor<APhotonTorpedo>(TorpedoClass ? *TorpedoClass : APhotonTorpedo::StaticClass(), Tube, ShipForward.Rotation(), Params);
	if (!Torpedo)
	{
		return false;
	}

	double ShipSpeed = 0.0;
	if (const UStarshipMovementComponent* Movement = Owner->FindComponentByClass<UStarshipMovementComponent>())
	{
		ShipSpeed = FVector::DotProduct(Movement->Velocity, ShipForward);
	}
	Torpedo->Launch(ShipForward, ShipSpeed, LockedTarget, AimDir);
	if (SectorNumber()) { Torpedo->SetLocalAim(LockedTarget->GetActorTransform().InverseTransformPosition(GetAimPoint())); }
	// The tube is inside our own hull volume: make sure our sweep never treats the torpedo as a wall.
	if (UPrimitiveComponent* Root = Cast<UPrimitiveComponent>(Owner->GetRootComponent()))
	{
		Root->IgnoreActorWhenMoving(Torpedo, true);
	}
	TubeTimers[TubeIndex] = TorpedoCooldown;
	++TorpedoesFired;
	if (!bUnlimitedTorpedoes) { TorpedoesCarried = FMath::Max(0, TorpedoesCarried - 1); }
	return true;
}

/** How far off a target is from its surface: what is as large as a small world is never near by its middle. */
static double SurfaceDistance(const AActor& A, double ToCentre)
{
	const ASpaceTarget* T = Cast<ASpaceTarget>(&A);
	return T ? FMath::Max(ToCentre - T->Radius, 0.0) : ToCentre;
}

AActor* UStarshipWeaponsComponent::NextAfter(const AActor* From) const
{
	if (!SlonkCloak::WeaponsFree(GetOwner())) { return nullptr; }
	AActor* Owner = GetOwner();
	UWorld* World = GetWorld();
	if (!Owner || !World)
	{
		return nullptr;
	}

	// (A ship that flies beside us is always the nearest, and never the one that is meant: whoever does mean it says so on the channel.)
	const TArray<AActor*> Side = UFleetCompanyComponent::SideOf(Owner);
	const FVector ShipLoc = Owner->GetActorLocation();
	const FVector Forward = Owner->GetActorForwardVector();

	const UReadingsComponent* Finds = UReadingsComponent::Of(this);   // (a wreck or a rock that we have found is nobody to fight: whoever wants it says so)

	struct FCandidate { AActor* Actor; double Score; };
	TArray<FCandidate> Candidates;
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AActor* A = *It;
		if (A == Owner || !IsValid(A) || !A->ActorHasTag(ASpaceTarget::TargetableTag) || !SlonkCloak::CanTrack(A) || Side.Contains(A) || (Finds && Finds->Find(A)))
		{
			continue;
		}
		const FVector To = A->GetActorLocation() - ShipLoc;
		const double Dist = To.Size(), Near = SurfaceDistance(*A, Dist);
		if (Near > TargetScanRange || Dist <= 0.0)
		{
			continue;
		}
		// Prefer things in front, then close.
		const double Cos = FVector::DotProduct(To / Dist, Forward);
		const double Score = (1.0 - Cos) * 1.0e6 + Near / TargetScanRange;
		Candidates.Add({ A, Score });
	}
	if (Candidates.Num() == 0)
	{
		return nullptr;
	}
	Candidates.Sort([](const FCandidate& L, const FCandidate& R) { return L.Score < R.Score; });

	int32 CurrentIndex = INDEX_NONE;
	for (int32 i = 0; i < Candidates.Num(); ++i)
	{
		if (Candidates[i].Actor == From)
		{
			CurrentIndex = i;
			break;
		}
	}
	return Candidates[(CurrentIndex + 1) % Candidates.Num()].Actor;
}

void UStarshipWeaponsComponent::CycleTarget()
{
	SetLockedTarget(NextAfter(LockedTarget));
}

/** She is still there to be fired at: not gone, dying, hidden, or off at warp. */
static bool CanHold(const AActor* A)
{
	const AProceduralStarship* Craft = Cast<AProceduralStarship>(A);
	return IsValid(A) && A->ActorHasTag(ASpaceTarget::TargetableTag) && SlonkCloak::CanTrack(A) && !(Craft && Craft->IsInWarp());
}

void UStarshipWeaponsComponent::SetLockedTarget(AActor* NewTarget)
{
	// Several orders may run in a single frame. Invalidate immediately,
	// even when the final order returns to the first contact.
	// A burst that was ordered at one ship is not for another: it is finished where it was aimed. (With the lock given up, it is over.)
	if (NewTarget!=LockedTarget && Burst>0.f && BurstOn.IsExplicitlyNull())
	{
		if (NewTarget && CanHold(LockedTarget)) { BurstAim=LockedTarget->GetActorTransform().InverseTransformPosition(GetAimPoint()); BurstOn=LockedTarget; } else { StopPhasers(); }
	}
	else if (!NewTarget && Burst>0.f) { StopPhasers(); }
	if (!NewTarget || NewTarget!=LockedTarget) { SelectSector(0); }
	LockedTarget = NewTarget;
}

void UStarshipWeaponsComponent::ClearTarget()
{
	SetLockedTarget(nullptr);
}

AActor* UStarshipWeaponsComponent::Nearest() const
{
	if (!SlonkCloak::WeaponsFree(GetOwner())) { return nullptr; }
	AActor* Owner = GetOwner();
	UWorld* World = GetWorld();
	if (!Owner || !World)
	{
		return nullptr;
	}
	const TArray<AActor*> Side = UFleetCompanyComponent::SideOf(Owner);
	const FVector ShipLoc = Owner->GetActorLocation();
	const UReadingsComponent* Finds = UReadingsComponent::Of(this);
	AActor* Best = nullptr;
	double BestDist = TargetScanRange;
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AActor* A = *It;
		if (A == Owner || !IsValid(A) || !A->ActorHasTag(ASpaceTarget::TargetableTag) || !SlonkCloak::CanTrack(A) || Side.Contains(A) || (Finds && Finds->Find(A)))
		{
			continue;
		}
		const double Dist = SurfaceDistance(*A, FVector::Dist(A->GetActorLocation(), ShipLoc));
		if (Dist < BestDist)
		{
			BestDist = Dist;
			Best = A;
		}
	}
	return Best;
}

void UStarshipWeaponsComponent::LockNearest()
{
	SetLockedTarget(Nearest());
}

/** A ship that we are locked on to has gone to warp: that is said. */
void UStarshipWeaponsComponent::LostContact() const
{
	const AProceduralStarship* Craft = Cast<AProceduralStarship>(LockedTarget); const AStarshipPawn* Us = Cast<AStarshipPawn>(GetOwner());
	if (Craft && Craft->IsInWarp() && Us && Us->Systems) { Us->Systems->Report(EStation::Tactical, FString::Printf(TEXT("%s has gone to warp. We've lost the lock."), *UContactWatchComponent::Label(Us, Craft))); }
}

void UStarshipWeaponsComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (Burst > 0.f && ((Burst -= DeltaTime) <= 0.f || (!BurstOn.IsExplicitlyNull() && !CanHold(BurstOn.Get())))) { StopPhasers(); }

	// Somebody who is lost while a burst is being finished on another takes none of it along.
	if (BurstOn.IsValid() && LockedTarget && !CanHold(LockedTarget) && SlonkCloak::WeaponsFree(GetOwner())) { LostContact(); SelectSector(0); LockedTarget = nullptr; }
	// Drop the held trigger too. Blind fire needs a fresh command after loss of lock.
	if ((IsValid(LockedTarget) && !SlonkCloak::CanTrack(LockedTarget)) || !SlonkCloak::WeaponsFree(GetOwner()))
	{
		if (bPhasersFiring) { StopPhasers(); }
		ClearTarget();
	}
	// A lock does not outlive its target: gone, dying, or out of the system on a run (the tag goes with it).
	if (LockedTarget && (!IsValid(LockedTarget) || !LockedTarget->ActorHasTag(ASpaceTarget::TargetableTag)))
	{
		ClearTarget();
	}
	if (Selected && !SectorNumber()) { SelectSector(0); }
	// Nor is there any holding a ship that has gone to warp.
	if (const AProceduralStarship* Craft = Cast<AProceduralStarship>(LockedTarget); Craft && Craft->IsInWarp())
	{
		if (bPhasersFiring) { StopPhasers(); }
		LostContact();
		ClearTarget();
	}
	KeepAim();
	if (TubeTimers.Num() != TorpedoTubeOffsets.Num())
	{
		TubeTimers.Init(0.f, TorpedoTubeOffsets.Num());
	}
	for (float& Timer : TubeTimers)
	{
		Timer = FMath::Max(0.f, Timer - DeltaTime);
	}
	FollowLock(DeltaTime);
	UpdatePhasers(DeltaTime);
}

FVector UStarshipWeaponsComponent::OwnVelocity() const
{
	const UStarshipMovementComponent* Movement = GetOwner() ? GetOwner()->FindComponentByClass<UStarshipMovementComponent>() : nullptr;
	return Movement ? FVector(Movement->Velocity) : FVector::ZeroVector;
}

void UStarshipWeaponsComponent::FollowLock(float DeltaTime)
{
	AActor* T = LockedTarget;
	if (!IsValid(T) || !GetOwner()) { LockWas = nullptr; LockVelocity = FVector::ZeroVector; return; }
	const FVector Rel = T->GetActorLocation() - GetOwner()->GetActorLocation();
	const bool bNew = LockWas.Get() != T;
	if (bNew) { LockWas = T; LockVelocity = FVector::ZeroVector; }
	else if (const float Went = UGameClockSubsystem::Sim(this, DeltaTime); Went > 0.f)
	{
		// (By the clock that ships move by, which may be running fast. And a leap is not a course.)
		const FVector V = (Rel - LockLast) / Went;
		if (V.Size() < 1.0e7) { LockVelocity += (V + OwnVelocity() - LockVelocity) * FMath::Min(1.f, DeltaTime * 4.f); }
	}
	LockLast = Rel;
}
