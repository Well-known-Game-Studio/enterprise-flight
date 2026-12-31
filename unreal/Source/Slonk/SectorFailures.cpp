#include "SpaceVessel.h"
#include "ExplosionEffect.h"
#include "Components/DynamicMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"

void ASpaceVessel::ApplyYardRepair(float HullFraction)
{
	const float Missing = MaxHealth - Health;
	if (HullFraction<=0.f || Missing<=0.f || Health<=0.f || bDying) { return; }
	const float Restored = HullFraction * MaxHealth;
	Sectors.Repair(FMath::Min(1.f, Restored / Missing));
	Health = Restored>=Missing ? MaxHealth : Health+Restored;
	RepairDisplay = Health<MaxHealth ? 2.2f : 0.f;
	RefreshSectorPower();
}

// Breaker trips vent stored energy. These are cosmetic and never apply a
// second round of damage. Keep both the queue and the bursts in hull space.
void ASpaceVessel::TickSecondaries(float Seconds)
{
	if (!Secondaries.Num()) { return; }
	if (bDying || IsHidden() || !Hull || !Hull->IsVisible() || CloakPhase>0.f || !GetWorld()->HasBegunPlay())
	{
		Secondaries.Reset();
		return;
	}
	const auto* Craft = Cast<AProceduralStarship>(this);
	constexpr float Times[] = {.24f,.73f,1.30f};
	for (int32 I=Secondaries.Num()-1; I>=0; --I)
	{
		FSecondary& Failure = Secondaries[I];
		const int32 Site = Failure.Index;
		if (!Sectors.Sites.IsValidIndex(Site) || Sectors.Sites[Site].LocalPower()>0.f)
		{
			Secondaries.RemoveAtSwap(I);
			continue;
		}
		const bool Drive = Sectors.Sites[Site].System==SlonkSectors::ESystem::Drive;
		const int32 Last = Drive ? 2 : 1;
		const float Before = Failure.Age;
		Failure.Age += Seconds;
		// At accelerated time emit at most one burst per site per frame.
		for (int32 J=Last; J>=0; --J)
		{
			if (Before>=Times[J] || Failure.Age<Times[J] || Failure.Age>Times[Last]+.5f) { continue; }
			FVector Point = Failure.Impact;
			if (Drive && Craft && Craft->DriveZones.IsValidIndex(Site))
			{
				const auto& Zone = Craft->DriveZones[Site];
				const FVector Axis = Zone.B-Zone.A;
				const FVector Foot = FMath::ClosestPointOnSegment(Point,Zone.A,Zone.B);
				const FVector Normal = (Point-Foot).GetSafeNormal(1.,FVector(0.,Foot.Y<0.?-1.:1.,0.));
				const double Direction = FVector::DotProduct(Foot-Zone.A,Axis)>.5*Axis.SizeSquared() ? -1. : 1.;
				Point = Foot+Axis*(Direction*.205*J)+Normal*(Zone.Radius*.67);
			}
			else if (J)
			{
				Point = FMath::Lerp(Point,Sectors.Sites[Site].Aim,.44);
			}
			const FTransform At(GetActorTransform().TransformPosition(Point));
			auto* Fx = GetWorld()->SpawnActorDeferred<AExplosionEffect>(AExplosionEffect::StaticClass(),At,
				this,nullptr,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
			if (!Fx) { break; }
			Fx->MaxRadius = FMath::Min(2200.f, SizeCm*(Drive?.043f:.032f))*(J==1?1.f:.73f);
			Fx->Duration = J==1?.51f:.38f;
			Fx->Color = Drive ? FLinearColor(.17f,.65f,1.f) : FLinearColor(1.f,.31f,.046f);
			Fx->Intensity = 13.f;
			Fx->LightIntensity = 1.4e5f;
			Fx->Shockwave->SetHiddenInGame(true);
			Fx->FinishSpawning(At);
			Fx->Light->SetAttenuationRadius(4.f*Fx->MaxRadius);
			Fx->AttachToActor(this,FAttachmentTransformRules::KeepWorldTransform);
			break;
		}
		if (Failure.Age>=Times[Last]) { Secondaries.RemoveAtSwap(I); }
	}
}
