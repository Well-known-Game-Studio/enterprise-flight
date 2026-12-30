// Damage to local power circuits, derived from the surviving open wounds.
#include "HullScarComponent.h"
#include "SpaceVessel.h"
#include "StarshipPawn.h"
#include "Components/DynamicMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"

namespace
{
	using FZone = AProceduralStarship::FDriveZone;

	TConstArrayView<FZone> Drives(const AActor* Ship)
	{
		if (const auto* Vessel = Cast<AProceduralStarship>(Ship)) { return Vessel->DriveZones; }
		if (const auto* Pilot = Cast<AStarshipPawn>(Ship); Pilot && !Pilot->IsShuttle())
		{
			// Imported Constitution refit, in flight-box coordinates (cm).
			static const FZone Pair[] = {
				{{-13000,-3670,2400},{-2600,-3670,2400},1450.},
				{{-13000, 3670,2400},{-2600, 3670,2400},1450.}
			};
			return MakeArrayView(Pair);
		}
		return {};
	}

	struct FCircuits
	{
		FZone Zones[4];
		FLinearColor Fault = FLinearColor::Transparent;
		int32 Count = 0;
		bool bBlackout = false;

		void Apply(UMeshComponent* Mesh, const FTransform& ToShip) const
		{
			if (!Mesh) { return; }
			static const FName From[] = {TEXT("DamageFromA"),TEXT("DamageFromB"),TEXT("DamageFromC"),TEXT("DamageFromD")};
			static const FName To[] = {TEXT("DamageToA"),TEXT("DamageToB"),TEXT("DamageToC"),TEXT("DamageToD")};
			auto Local = [&](FVector V)
			{
				V = ToShip.InverseTransformPosition(V);
				return FLinearColor(V.X,V.Y,V.Z);
			};
			FLinearColor Extent = FLinearColor::Transparent;
			for (int32 Slot = -1; Slot < Mesh->GetNumMaterials(); ++Slot)
			{
				auto* Mat = Cast<UMaterialInstanceDynamic>(Slot < 0 ? Mesh->GetOverlayMaterial() : Mesh->GetMaterial(Slot));
				if (!Mat) { continue; }
				if (bBlackout) { Mat->SetScalarParameterValue(TEXT("DamageBlackout"),1.f); continue; }
				for (int32 i=0; i<Count; ++i)
				{
					Mat->SetVectorParameterValue(From[i],Local(Zones[i].A));
					Mat->SetVectorParameterValue(To[i],Local(Zones[i].B));
					Extent.Component(i) = float(ToShip.GetScale3D().GetAbsMax()/Zones[i].Radius);
				}
				Mat->SetVectorParameterValue(TEXT("DamageExtent"),Extent);
				Mat->SetVectorParameterValue(TEXT("DamageFault"),Fault);
			}
		}

		void Send(AActor* Ship) const
		{
			if (auto* V = Cast<AProceduralStarship>(Ship))
			{
				for (auto* Mesh : {V->Hull.Get(), V->Glow.Get(), V->GlowWarm.Get()})
				{
					Apply(Mesh,FTransform::Identity);
				}
			}
			else if (auto* Pilot = Cast<AStarshipPawn>(Ship); Pilot && !Pilot->IsShuttle() && Pilot->ShipMesh)
			{
				Apply(Pilot->ShipMesh,Pilot->ShipMesh->GetComponentTransform().GetRelativeTransform(Ship->GetActorTransform()));
			}
		}
	};
}

void UHullScarComponent::Blackout(AActor* Ship)
{
	FCircuits Off;
	Off.bBlackout = true;
	Off.Send(Ship);
}

int32 UHullScarComponent::DriveIndex() const
{
	return DriveAt(GetOwner(), GetRelativeLocation());
}

int32 UHullScarComponent::DriveAt(const AActor* Ship, const FVector& Local)
{
	const auto Axes = Drives(Ship);
	for (int32 i=0; i<Axes.Num(); ++i)
	{
		const auto& Axis = Axes[i];
		if (FMath::PointDistToSegment(Local,Axis.A,Axis.B) <= Axis.Radius) { return i; }
	}
	return INDEX_NONE;
}

float UHullScarComponent::Thrust(const AActor* Ship)
{
	const auto* Mark = Ship ? Ship->FindComponentByClass<UHullScarComponent>() : nullptr;
	return Mark ? Mark->Available : 1.f;
}

void UHullScarComponent::RefreshPower()
{
	AActor* Ship = GetOwner();
	const auto* Vessel = Cast<AProceduralStarship>(Ship);
	if ((Vessel && Vessel->IsDying()) || (!Vessel && !Ship->IsA<AStarshipPawn>())) { return; }
	const double Length = Vessel ? Vessel->SizeCm : 30500.;
	const auto Axes = Drives(Ship);
	TInlineComponentArray<UHullScarComponent*> Marks(Ship);
	Marks.Sort([](const UHullScarComponent& A, const UHullScarComponent& B)
	{
		return A.Coverage*A.Energy > B.Coverage*B.Energy;
	});
	FCircuits Power;
	float Lost = 0.f;
	uint32 Offline = 0;
	// Reserve one circuit per affected drive before spending the remaining slots on compartments.
	for (bool bDrive : {true,false})
	{
		for (const auto* Mark : Marks)
		{
			if (Power.Count == 4) { break; }
			if (Mark->Stage < 0 || Mark->Coverage <= .065f) { continue; }
			const int32 Index = Mark->DriveIndex();
			if (bDrive != (Index != INDEX_NONE)) { continue; }
			const FVector P = Mark->GetRelativeLocation();
			const float Phase = GetWorld()->GetTimeSeconds() + .137f*(Mark->PatternSeed & 63);
			const float Pulse = FMath::Sin(Phase*2.7f) + .41f*FMath::Sin(Phase*14.7f);
			const float Severity = FMath::SmoothStep(.07f,.90f,Mark->Coverage);
			const float Restart = FMath::SmoothStep(.46f,1.18f,Pulse);
			const float Fault = Severity*(1.f-Restart*(bDrive ? .88f : .38f));
			if (bDrive)
			{
				if ((Offline & (1u<<Index)) != 0) { continue; }
				Offline |= (1u<<Index);
				Power.Zones[Power.Count] = Axes[Index];
				Lost += .9f*Fault/Axes.Num();
			}
			else { Power.Zones[Power.Count] = {P,P,FMath::Max(.092*Length,2.65*Mark->Radius)}; }
			Power.Fault.Component(Power.Count++) = Fault;
		}
	}
	for (auto* Mark : Marks) { Mark->Available = 1.f-Lost; }
	Power.Send(Ship);
}

void UHullScarComponent::StartFire()
{
	StopFire();
	auto* Material = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Slonk/Materials/M_PlasmaFire.M_PlasmaFire"));
	auto* Box = LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!Material || !Box) { return; }
	BurnTime = 0.f;
	Flame = NewObject<UStaticMeshComponent>(GetOwner(),NAME_None,RF_Transient);
	Flame->SetupAttachment(this);
	Flame->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Flame->SetGenerateOverlapEvents(false);
	Flame->SetReceivesDecals(false);
	Flame->SetCastShadow(false);
	Flame->SetStaticMesh(Box);
	Plasma = UMaterialInstanceDynamic::Create(Material,Flame);
	Plasma->SetScalarParameterValue(TEXT("Seed"),float(PatternSeed & 255));
	Plasma->SetScalarParameterValue(TEXT("Drive"),DriveIndex()!=INDEX_NONE ? 1.f : 0.f);
	Flame->SetMaterial(0,Plasma);
	Flame->SetRelativeLocation(FVector(-Radius*.72,0.,0.));
	Flame->SetRelativeScale3D(FVector(Radius*.0144));
	Flame->RegisterComponent();
}

void UHullScarComponent::StopFire()
{
	if (IsValid(Flame)) { Flame->DestroyComponent(); }
	Flame = nullptr;
	Plasma = nullptr;
}
