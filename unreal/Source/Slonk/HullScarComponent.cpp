#include "HullScarComponent.h"
#include "PhaserBeam.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ShieldComponent.h"
#include "SpaceVessel.h"
#include "StarshipPawn.h"
#include "ShipSystemsComponent.h"
#include "Engine/World.h"
#include "Components/StaticMeshComponent.h"
#include "Components/DynamicMeshComponent.h"
#include "Misc/AutomationTest.h"

namespace
{
	constexpr int32 MaxScars = 16;
	constexpr float SealedPlate = .215f;

	float MissingHull(const AActor* Ship)
	{
		if (const AStarshipPawn* Pilot = Cast<AStarshipPawn>(Ship)) { return FMath::Max(0.f, 100.f - Pilot->HullIntegrity); }
		if (const ASpaceVessel* Vessel = Cast<ASpaceVessel>(Ship)) { return FMath::Max(0.f, Vessel->MaxHealth - Vessel->Health); }
		return 0.f;
	}

	float AfterRepairs(float Coverage, float PreviousLoss, float Loss)
	{
		if (Loss <= 0.f) { return 0.f; }
		// While any loss remains, keep the plate and its scorched perimeter.
		return Loss < PreviousLoss ? FMath::Min(Coverage,FMath::Max(SealedPlate,Coverage*(Loss/PreviousLoss))) : Coverage;
	}

	// The player's flight box, a blast origin and some AI contacts can be well outside the plating.
	// Trace only this ship's render hull. Never paint a nearby ship or put a mark in empty space.
	bool FindPlating(UPrimitiveComponent* Hull, FVector Point, FVector Incoming, FHitResult& Contact)
	{
		const FVector Center = Hull->Bounds.Origin;
		const double Reach = 2.1 * Hull->Bounds.SphereRadius;
		const FCollisionQueryParams Query(SCENE_QUERY_STAT(HullScar), true);
		auto Trace = [&](FVector Direction)
		{
			if (!Direction.Normalize()) { return false; }
			return Hull->LineTraceComponent(Contact, Point - Reach * Direction, Point + Reach * Direction, Query);
		};
		return Trace(Incoming) || Trace(Center - Point);
	}
}

FVector SlonkImpact::ShellPoint(const FTransform& Shell, const FVector& Point, const FVector& Incoming)
{
	const FVector P = Shell.InverseTransformPosition(Point);
	const FVector D = Shell.InverseTransformVector(Incoming).GetSafeNormal();
	const double Along = P.Dot(D);
	const double Disc = Along * Along + 2500. - P.SizeSquared();
	if (!D.IsNearlyZero() && Disc >= 0.)
	{
		return Shell.TransformPosition(P - D * (Along + FMath::Sqrt(Disc)));
	}
	return Shell.TransformPosition(P.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector) * 50.);
}

FVector SlonkImpact::BeamEnd(AActor* Target, const FVector& Point, const FVector& Incoming)
{
	const UShieldComponent* Shell = nullptr;
	if (const ASpaceVessel* V = Cast<ASpaceVessel>(Target))
	{
		if (V->bShieldsUp && V->Shields > 0.f) { Shell = V->Shield; }
	}
	else if (const AStarshipPawn* S = Cast<AStarshipPawn>(Target))
	{
		if (S->GetShieldsUp() > 0.f && S->ShieldFacing[S->ShieldFacingOf(Point)] > 0.f) { Shell = S->Shield; }
		else if (S->ShipMesh)
		{
			FHitResult Plating;
			if (FindPlating(S->ShipMesh, Point, Incoming, Plating)) { return Plating.ImpactPoint; }
		}
	}
	return Shell ? ShellPoint(Shell->GetComponentTransform(), Point, Incoming) : Point;
}

FVector SlonkImpact::BeamFrom(const FVector& Start, AActor* Target, const FVector& Point, const FVector& Incoming)
{
	const FVector Entry = BeamEnd(Target, Point, Incoming);
	if ((Entry - Start).Dot(Incoming) >= 0.) { return Entry; }
	return (Point - Start).Dot(Incoming) > 0. ? Point : Start;
}

void FHullDamage::RepairInYard(float Fraction)
{
	const float Before = 1.f - Integrity;
	if (Before <= 0.f || Fraction <= 0.f || Integrity <= 0.f) { return; }
	Integrity = FMath::Min(1.f, Integrity + Fraction);
	if (Integrity >= 1.f) { Wounds.Reset(); SectorIntegrity.Reset(); return; }
	for (auto& Pair : SectorIntegrity) { Pair.Value = FMath::Lerp(Pair.Value,1.f,Fraction/Before); }
	for (auto& Wound : Wounds)
	{
		Wound.Coverage = AfterRepairs(Wound.Coverage, Before, 1.f - Integrity);
	}
}

UHullScarComponent::UHullScarComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	SetMobility(EComponentMobility::Movable);
	SetFadeScreenSize(.001f);
}

void UHullScarComponent::Strike(UPrimitiveComponent* Hull, FVector Point, FVector Incoming, float Penetration, bool bBlast, const FDamageEvent* Event)
{
	if (!Hull || Penetration <= 0.f || !Hull->GetWorld() || Hull->GetWorld()->GetNetMode() == NM_DedicatedServer) { return; }
	AActor* Ship = Hull->GetOwner();
	if (!Ship || MissingHull(Ship) <= 0.f) { return; }
	FHitResult Contact;
	if (!FindPlating(Hull, Point, Incoming, Contact)) { return; }

	const double Now = Hull->GetWorld()->GetTimeSeconds();
	const float Length = float(Hull->Bounds.SphereRadius * 1.65);
	const float Scale = FMath::Clamp(Length / 30000.f, .08f, 1.5f);
	const FVector Normal = Contact.ImpactNormal.GetSafeNormal();
	TInlineComponentArray<UHullScarComponent*> Marks(Ship);
	UHullScarComponent* Mark = nullptr;
	// A scratch must not displace a disabled engine. Keep the strongest
	// fault on each drive even if the remaining slots are all breaches.
	UHullScarComponent* Evict = nullptr;
	auto Priority = [](const UHullScarComponent* Scar)
	{
		return (Scar->Stage >= 0 ? 101.f : 0.f) + Scar->Coverage * Scar->Energy;
	};
	bool RestoreBlock = !Hull->bReceivesDecals;
	double Nearest = UE_DOUBLE_BIG_NUMBER;
	for (UHullScarComponent* Candidate : Marks)
	{
		if (Candidate->Surface != Hull) { continue; }
		RestoreBlock |= Candidate->bRestoreDecalBlock;
		if (Marks.Num() >= MaxScars)
		{
			const int32 Drive = Candidate->Stage >= 0 ? Candidate->DriveIndex() : INDEX_NONE;
			const bool ProtectedDrive = Drive != INDEX_NONE && !Marks.ContainsByPredicate([&](const UHullScarComponent* Other)
			{
				return Other != Candidate && Other->Stage >= 0 && Other->DriveIndex() == Drive &&
					(Other->Coverage > Candidate->Coverage ||
					(Other->Coverage == Candidate->Coverage && Other->GetUniqueID() < Candidate->GetUniqueID()));
			});
			if (!ProtectedDrive && (!Evict || Priority(Candidate) < Priority(Evict) ||
				(Priority(Candidate) == Priority(Evict) && Candidate->LastStrike < Evict->LastStrike))) { Evict = Candidate; }
		}
		const double Gap = FVector::Dist(Contact.ImpactPoint, Candidate->GetComponentLocation());
		if (Candidate->CutLength==0.f && Candidate->bCrater==bBlast && Gap < Nearest && Gap < Candidate->Radius * .53 && Candidate->GetForwardVector().Dot(Normal) < -.6)
		{
			Mark = Candidate;
			Nearest = Gap;
		}
	}
	const FVector Local = Ship->GetActorTransform().InverseTransformPosition(Contact.ImpactPoint);
	const auto* Beam = Event && Event->GetTypeID()==FPhaserContact::BeamID ? static_cast<const FPhaserContact*>(Event) : nullptr;
	auto* Prev = Beam ? Beam->Previous.Get() : nullptr;
	// Fit a sequence of short capsules in the target's frame. Never bridge a
	// shield interception, change of target, sharp corner or a jump in aim.
	if (Prev && Prev->Surface==Hull && !Prev->bCrater && Now-Prev->LastStrike < .15
		&& Prev->GetForwardVector().Dot(Normal) < -.88)
	{
		const FVector Along = Prev->GetRelativeRotation().RotateVector(FVector::RightVector);
		const FVector Half = Along * (.5 * Prev->CutLength);
		const FVector Tip = Prev->GetRelativeLocation()+Half;
		const FVector Step = Local-Tip;
		const double Distance = Step.Size();
		if (Distance > (Prev->CutLength>0.f ? 1. : 45.)*Scale && Distance < 820.*Scale)
		{
			const bool Extend = Prev->CutLength>0.f && Prev->CutLength+Distance < 1350.*Scale
				&& Step.Dot(Along) > .96*Distance;
			const FVector Start = Extend ? Tip-2.*Half : Tip;
			const FVector Span = Local-Start;
			const FVector In = Ship->GetActorQuat().UnrotateVector(-Normal);
			const FQuat Pose = FRotationMatrix::MakeFromYX(Span,In).ToQuat();
			const FVector Center = (Local+Start)*.5;
			// A shallow first dot becomes the start of a cut. A deep, stationary
			// puncture keeps its own aperture even if the beam then moves on.
			auto* Cut = Extend || (Prev->CutLength==0.f && Prev->Stage<0) ? Prev :
				CreateMark(Hull,Center,Pose,RestoreBlock);
			if (!Cut) { return; }
			if (Cut!=Prev && Marks.Num()>=MaxScars && Evict) { Evict->DestroyComponent(); }
			Cut->SetRelativeLocationAndRotation(Center,Pose);
			Cut->CutLength = float(Span.Size());
			Cut->Energy = FMath::Min(100.f,Cut->Energy+Penetration);
			Cut->Radius = 360.f*Scale;
			Cut->LastStrike = Now;
			Cut->PreviousLoss = MissingHull(Ship);
			Cut->Coverage = 1.f;
			Cut->Heat = 9.f;
			Cut->Finish->SetScalarParameterValue(TEXT("Coverage"),1.f);
			Cut->Finish->SetScalarParameterValue(TEXT("Heat"),Cut->Heat);
			Cut->SizeProjector();
			Beam->Next = Cut;
			return;
		}
	}
	if (!Mark)
	{
		FRandomStream Pattern{int32(GetTypeHash(FIntVector(Local)))};
		FRotator Orientation = (-Normal).Rotation();
		if (bBlast)
		{
			// Keep exposed decks nearly level relative to the ship at any heading.
			const FVector Tangent = FVector::VectorPlaneProject(Ship->GetActorForwardVector(),Normal);
			if (!Tangent.IsNearlyZero()) { Orientation=FRotationMatrix::MakeFromXY(-Normal,Tangent).Rotator(); }
			Orientation.Roll += Pattern.FRandRange(-9.f,9.f);
		}
		else
		{
			// A glancing beam ploughs along the skin. A head-on strike can
			// split in any direction, fixed in ship space for repeatability.
			const FVector Along = FVector::VectorPlaneProject(Incoming.GetSafeNormal(),Normal);
			const bool bGlancing = Along.SizeSquared() > .0484;
			const FVector Axis = bGlancing ? Along : Ship->GetActorForwardVector();
			Orientation = FRotationMatrix::MakeFromXY(-Normal,Axis).Rotator();
			Pattern.GetUnsignedInt();
			Orientation.Roll += bGlancing ? Pattern.FRandRange(-16.f,16.f) : Pattern.FRandRange(-180.f,180.f);
		}
		Mark = CreateMark(Hull, Local, Ship->GetActorQuat().Inverse() * Orientation.Quaternion(), RestoreBlock);
		if (!Mark) { return; }
		const FVector Ray = Mark->GetComponentQuat().UnrotateVector(Incoming.GetSafeNormal());
		Mark->Drift = FVector2D(Ray.Y,Ray.Z);
		if (Marks.Num() >= MaxScars && Evict) { Evict->DestroyComponent(); }
	}
	if (Beam) { Beam->Next = Mark; }
	const bool bOpen = Mark->Stage == 0;
	const int32 PreviousSeverity = Mark->GetBreachSeverity();
	const float PreviousEnergy = Mark->Energy;
	Mark->bCrater |= bBlast;
	Mark->Energy = FMath::Min(100.f, Mark->Energy + Penetration);
	Mark->LastStrike = Now;
	Mark->PreviousLoss = MissingHull(Ship);
	Mark->Coverage = 1.f;
	// Stable variation per contact, independent of frame rate or arrival order.
	FRandomStream SizePattern(Mark->PatternSeed);
	const float Shape = SizePattern.FRandRange(.86f,1.12f);
	const float BlastSize = FMath::Lerp(1160.f,1580.f,FMath::SmoothStep(60.f,100.f,Mark->Energy));
	const float NewRadius = Scale * Shape * (Mark->bCrater ? BlastSize : 560.f) * (.7f + .16f * FMath::Sqrt(Mark->Energy));
	const bool bGrew = NewRadius > Mark->Radius * 1.025f;
	if (bGrew) { Mark->Radius = NewRadius; }
	if (bGrew || (Mark->bCrater && Mark->Energy>60.f && Mark->Energy!=PreviousEnergy))
	{
		Mark->SizeProjector();
	}
	Mark->Heat = Mark->bCrater ? 12.f : 6.f;
	Mark->Finish->SetScalarParameterValue(TEXT("Heat"), Mark->Heat);
	Mark->Finish->SetScalarParameterValue(TEXT("Blast"), Mark->bCrater ? 1.f : 0.f);
	Mark->Finish->SetScalarParameterValue(TEXT("Coverage"), Mark->Coverage);
	// Force a structural rebuild on threshold crossings even when the
	// new radius falls inside the mesh growth tolerance.
	const bool bWorsened = bOpen && Mark->GetBreachSeverity()>PreviousSeverity;
	if (bWorsened) { Mark->BuiltRadius=0.f; }
	const bool bRupture = bWorsened && Mark->GetBreachSeverity()>=2;
	const bool bOpening = (!bOpen || bRupture) && Mark->Energy >= (Mark->bCrater ? 8.f : 12.f) && Ship->HasActorBegunPlay();
	if (bOpening) { Mark->BurstAge = 0.f; }
	Mark->UpdateDetail();
	if (bOpening)
	{
		Mark->StartFire();
		Mark->Eject();
	}
}

void UHullScarComponent::PlateAtSea(AActor* Ship, float RepairPoints)
{
	if (!Ship || RepairPoints<=0.f || MissingHull(Ship)<=0.f) { return; }
	TInlineComponentArray<UHullScarComponent*> Scars(Ship);
	for (auto* Scar : Scars)
	{
		if (!Scar->Finish || Scar->Coverage<=SealedPlate) { continue; }
		Scar->Coverage = FMath::Max(SealedPlate,Scar->Coverage-RepairPoints/5.f);
		Scar->Finish->SetScalarParameterValue(TEXT("Coverage"),Scar->Coverage);
		Scar->FitPlates();
	}
}

void UHullScarComponent::SizeProjector()
{
	const float Reach = CutLength>0.f ? Radius : Radius*1.28f;
	// Above a full photon hit the opening spreads longitudinally. Fade
	// the soot before the curved skin crosses the projector's depth bound.
	const float Aspect = bCrater ? FMath::Lerp(1.f,.52f,FMath::SmoothStep(60.f,100.f,Energy)) : 1.f;
	DecalSize = FVector(Radius*.19f,Reach+CutLength*.5f,Reach*Aspect);
	// Compensate for unequal extents without changing the stored ray.
	const FVector2D Axis(Drift.X,Drift.Y/Aspect);
	const FVector2D Offset=Axis.GetSafeNormal()*Drift.Size();
	Finish->SetVectorParameterValue(TEXT("Drift"),FLinearColor(float(Offset.X),float(Offset.Y),0.f));
	Finish->SetScalarParameterValue(TEXT("Cut"),CutLength/(2.f*Radius));
	MarkRenderStateDirty();
}

// Only live plate changes run the weld. Restored scars load cold.
void UHullScarComponent::FitPlates()
{
	const int32 Previous = Stage;
	UpdateDetail();
	if (Stage<=0 || Stage==Previous || !Detail) { return; }
	if (!RepairMetal) { RepairMetal = UMaterialInstanceDynamic::Create(Detail->GetMaterial(0),this); }
	if (RepairMetal)
	{
		Detail->SetMaterial(0,RepairMetal);
		WeldAge = 0.f;
		RepairMetal->SetScalarParameterValue(TEXT("WeldAge"), WeldAge);
	}
}

void UHullScarComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!Surface.IsValid() || !Finish) { DestroyComponent(); return; }
	const float Loss = MissingHull(GetOwner());
	const float Remaining = AfterRepairs(Coverage, PreviousLoss, Loss);
	if (Remaining <= 0.f)
	{
		if (bRestoreDecalBlock && Loss <= 0.f) { Surface->SetReceivesDecals(false); }
		DestroyComponent();
		return;
	}
	PreviousLoss = Loss;
	if (RepairMetal && WeldAge<3.f)
	{
		WeldAge += DeltaTime;
		RepairMetal->SetScalarParameterValue(TEXT("WeldAge"), WeldAge);
	}
	if (Remaining != Coverage)
	{
		Coverage = Remaining;
		Finish->SetScalarParameterValue(TEXT("Coverage"), Coverage);
		FitPlates();
	}
	const AProceduralStarship* Vessel = Cast<AProceduralStarship>(GetOwner());
	const bool Show = Surface->IsVisible() && (!Vessel || Vessel->GetCloakPhase() <= 0.f);
	if (IsVisible() != Show) { SetVisibility(Show); }
	if (Detail && Detail->IsVisible() != Show) { Detail->SetVisibility(Show); }
	UpdateIn -= DeltaTime;
	if (UpdateIn <= 0.f)
	{
		UpdateIn = .10f;
		if (GetOwner()->FindComponentByClass<UHullScarComponent>() == this) { RefreshPower(); }
	}
	if (Flame)
	{
		BurnTime += DeltaTime;
		if (Stage != 0 || BurnTime >= 16.f) { StopFire(); }
		else
		{
			if (Flame->IsVisible() != Show) { Flame->SetVisibility(Show); }
			Plasma->SetScalarParameterValue(TEXT("Age"),BurnTime);
		}
	}
	if (BurstAge >= 0.f)
	{
		const float Before = BurstAge;
		BurstAge += DeltaTime;
		if (Show && Stage == 0)
		{
			if (Before < .58f && BurstAge >= .58f) { Pulse(.34f); }
			if (bCrater && Before < 1.12f && BurstAge >= 1.12f) { Pulse(.21f); }
		}
		if (BurstAge >= 5.3f || Stage != 0) { BurstAge = -1.f; }
		UpdateDetail();
		if (Vent && Vent->IsVisible()!=Show) { Vent->SetVisibility(Show); }
		if (Gas) { Gas->SetScalarParameterValue(TEXT("Age"),BurstAge); }
		if (Discharge) { Discharge->SetScalarParameterValue(TEXT("Age"),BurstAge); }
	}
	if (Heat > 0.f)
	{
		const float OldHeat=Heat;
		Heat *= FMath::Exp(-DeltaTime * (bCrater ? .88f : 1.8f));
		if (CutLength>0.f && OldHeat>5.f && Heat<=5.f) { UpdateDetail(); }
		if (Heat < .005f) { Heat = 0.f; }
		Finish->SetScalarParameterValue(TEXT("Heat"), Heat);
	}
}

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkImpactTest, "Slonk.Combat.ImpactPlacement", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FSlonkImpactTest::RunTest(const FString&)
{
	const FTransform Shell(FRotator(15., 60., 0.), FVector(8.e8, 5.e8, 9.e7), FVector(420., 230., 93.));
	const FVector Target = Shell.TransformPosition(FVector(30., 0., 10.));
	const FVector Incoming = Shell.TransformVector(FVector(0., 0., -1.));
	const FVector Entry = SlonkImpact::ShellPoint(Shell, Target, Incoming);
	TestTrue(TEXT("Oblique hit stays on the incoming line and stops at the near face"),
		Shell.InverseTransformPosition(Entry).Equals(FVector(30., 0., 40.), .001));
	TestTrue(TEXT("Central hit produces a finite contact on the surface"),
		Shell.InverseTransformPosition(SlonkImpact::ShellPoint(Shell, Shell.GetLocation(), FVector::ZeroVector)).Equals(FVector(0.,0.,50.), .001));
	TestEqual(TEXT("Half repair"), AfterRepairs(1.f, 60.f, 30.f), .5f);
	TestEqual(TEXT("Another wound cannot restore a repaired scar"), AfterRepairs(.5f, 30.f, 60.f), .5f);
	TestEqual(TEXT("Full repair"), AfterRepairs(.5f, 30.f, 0.f), 0.f);
	return true;
}
#endif

UHullScarComponent* UHullScarComponent::CreateMark(UPrimitiveComponent* Hull, const FVector& Local, const FQuat& Orientation, bool bRestore)
{
	UMaterialInterface* Parent = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Slonk/Materials/M_HullScar.M_HullScar"));
	if (!Parent) { return nullptr; }
#if WITH_EDITOR
	// A pending decal shader draws a solid rectangle over the whole projector.
	if (FApp::CanEverRender()) { Parent->EnsureIsComplete(); }
#endif
	auto* Mark = NewObject<UHullScarComponent>(Hull->GetOwner(), NAME_None, RF_Transient);
	Mark->Surface = Hull;
	Mark->bRestoreDecalBlock = bRestore;
	if (!Hull->bReceivesDecals) { Hull->SetReceivesDecals(true); }
	Mark->SetupAttachment(Hull->GetOwner()->GetRootComponent());
	Mark->SetAbsolute(false, false, true);
	Mark->SetRelativeLocationAndRotation(Local, Orientation);
	Mark->PatternSeed = int32(GetTypeHash(FIntVector(Local)));
	FRandomStream Pattern(Mark->PatternSeed);
	Mark->Finish = UMaterialInstanceDynamic::Create(Parent, Mark);
	Mark->Finish->SetScalarParameterValue(TEXT("Seed"), Pattern.FRandRange(1.f, 99.f));
	Mark->SetDecalMaterial(Mark->Finish);
	Mark->RegisterComponent();
	return Mark;
}

void UHullScarComponent::OnComponentDestroyed(bool bDestroyingHierarchy)
{
	if (!bDestroyingHierarchy && IsValid(GetOwner()) && !GetOwner()->IsActorBeingDestroyed())
	{
		Coverage = 0.f;
		RefreshPower();
	}
	StopFire();
	ClearVent();
	if (IsValid(Detail)) { Detail->DestroyComponent(); }
	Detail = nullptr;
	Super::OnComponentDestroyed(bDestroyingHierarchy);
}

void UHullScarComponent::Capture(AActor* Ship, FHullDamage& Data)
{
	Data.Wounds.Reset();
	Data.SystemIntegrity.Reset();
	Data.ConduitHealth.Reset();
	Data.StarboardFeeds = Data.MovedFeeds = 0;
	Data.Grid=FGridCondition{};
	Data.ReserveCharge = 1.f;
	Data.SectorIntegrity.Reset();
	Data.bCrippled = false;
	if (const auto* Pilot = Cast<AStarshipPawn>(Ship); Pilot && Pilot->Systems)
	{
		Data.bCrippled = Pilot->Systems->IsCrippled();
		Data.Grid=Pilot->Systems->GridState();
		Data.ReserveCharge = Pilot->Systems->ReserveCharge();
		Data.MovedFeeds = Pilot->Systems->MovedFeeds();
		for (int32 I = 0; I < static_cast<int32>(EShipSystem::Count); ++I)
		{
			const auto& Pair=Pilot->Systems->Conduits(EShipSystem(I));
			Data.ConduitHealth.Add(Pair.Health[0]);
			Data.ConduitHealth.Add(Pair.Health[1]);
			if (Pair.Active==1) { Data.StarboardFeeds |= uint8(1u<<I); }
			Data.SystemIntegrity.Add(Pilot->Systems->GetSystem(static_cast<EShipSystem>(I)).Integrity);
		}
	}
	const auto* Vessel = Cast<ASpaceVessel>(Ship);
	const float Capacity = Vessel ? Vessel->MaxHealth : 100.f;
	const float Loss = MissingHull(Ship);
	Data.Integrity = Capacity > 0.f ? FMath::Clamp(1.f - Loss / Capacity, 0.f, 1.f) : 1.f;
	if (Loss <= 0.f || Data.Integrity <= 0.f) { return; }
	if (Vessel) { Vessel->Sectors.Save(Data.SectorIntegrity); }
	TInlineComponentArray<UHullScarComponent*> Scars(Ship);
	Scars.Sort([](const UHullScarComponent& A, const UHullScarComponent& B) { return A.LastStrike < B.LastStrike; });
	for (auto* Scar : Scars)
	{
		if (!Scar->Surface.IsValid()) { continue; }
		auto& Record = Data.Wounds.AddDefaulted_GetRef();
		Record.Local = Scar->GetRelativeLocation();
		Record.CutLength = Scar->CutLength;
		Record.TextureSeed = Scar->PatternSeed;
		Record.Drift = Scar->Drift;
		Record.Orientation = Scar->GetRelativeRotation().Quaternion();
		Record.Coverage = AfterRepairs(Scar->Coverage, Scar->PreviousLoss, Loss);
		Record.Energy = Scar->Energy;
		Record.Radius = Scar->Radius;
		Record.bCrater = Scar->bCrater;
	}
}

void UHullScarComponent::Restore(AActor* Ship, const FHullDamage& Data)
{
	// Never roll back a hit taken between spawn and the first registry scan.
	if (!Ship || MissingHull(Ship) > 0.f || !(Data.Integrity > 0.f && Data.Integrity <= 1.f)
		|| Ship->FindComponentByClass<UHullScarComponent>()) { return; }
	UPrimitiveComponent* Hull = nullptr;
	if (auto* Vessel = Cast<ASpaceVessel>(Ship))
	{
		Hull = Vessel->Hull;
		Vessel->Health = Vessel->MaxHealth * Data.Integrity;
		if (Data.Integrity<1.f) { Vessel->Sectors.Restore(Data.SectorIntegrity); Vessel->RefreshSectorPower(); }
	}
	else if (auto* Player = Cast<AStarshipPawn>(Ship))
	{
		if (Player->Systems && (Data.bCrippled || !Data.SystemIntegrity.IsEmpty() || Data.ReserveCharge<1.f || !Data.ConduitHealth.IsEmpty()))
		{
			Player->Systems->RestoreDamage(Data.bCrippled, Data.SystemIntegrity, Data.ReserveCharge);
			Player->Systems->RestoreGrid(Data.Grid);
			Player->Systems->RestoreConduits(Data.ConduitHealth,Data.StarboardFeeds,Data.MovedFeeds);
		}
		Hull = Player->ShipMesh;
		Player->HullIntegrity = FMath::Max(1.f, 100.f * Data.Integrity);
	}
	if (Data.Integrity >= 1.f || !Hull || Ship->GetNetMode() == NM_DedicatedServer) { return; }
	const bool bBlock = !Hull->bReceivesDecals;
	for (int32 i = FMath::Max(0, Data.Wounds.Num() - MaxScars); i < Data.Wounds.Num(); ++i)
	{
		const auto& Record = Data.Wounds[i];
		if (Record.Local.ContainsNaN() || Record.Orientation.ContainsNaN() || !Record.Orientation.IsNormalized()
			|| !(Record.Radius > 0.f && Record.Radius < 6000.f) || !(Record.Coverage > 0.f && Record.Coverage <= 1.f)
			|| !(Record.Energy > 0.f && Record.Energy <= 100.f)) { continue; }
		auto* Scar = CreateMark(Hull, Record.Local, Record.Orientation, bBlock);
		if (!Scar) { break; }
		Scar->LastStrike = double(i - Data.Wounds.Num());
		Scar->Radius = Record.Radius;
		if (!Record.Drift.ContainsNaN() && Record.Drift.SizeSquared() <= 1.0001) { Scar->Drift = Record.Drift; }
		if (!Record.bCrater && Record.CutLength>0.f && Record.CutLength<3000.f)
		{
			Scar->CutLength = Record.CutLength;
			Scar->PatternSeed = Record.TextureSeed;
			FRandomStream Pattern(Scar->PatternSeed);
			Scar->Finish->SetScalarParameterValue(TEXT("Seed"), Pattern.FRandRange(1.f,99.f));
		}
		Scar->PreviousLoss = MissingHull(Ship);
		Scar->Coverage = Record.Coverage;
		Scar->Energy = Record.Energy;
		Scar->bCrater = Record.bCrater;
		Scar->SizeProjector();
		Scar->Finish->SetScalarParameterValue(TEXT("Blast"), Record.bCrater ? 1.f : 0.f);
		Scar->Finish->SetScalarParameterValue(TEXT("Coverage"), Record.Coverage);
		Scar->UpdateDetail();
	}
	if (auto* First = Ship->FindComponentByClass<UHullScarComponent>()) { First->RefreshPower(); }
}
