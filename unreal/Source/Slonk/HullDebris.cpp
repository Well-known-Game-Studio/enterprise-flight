#include "HullDebris.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

#include "SpaceVessel.h"
#include "Components/DynamicMeshComponent.h"
#include "DynamicMeshEditor.h"
#include "UDynamicMesh.h"

AHullDebris::AHullDebris()
{
	PrimaryActorTick.bCanEverTick = true;
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	SetRootComponent(Mesh);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetGenerateOverlapEvents(false);
	Mesh->SetMobility(EComponentMobility::Movable);
	Mesh->CastShadow = false;
	Mesh->bCastDynamicShadow = false;
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeFinder(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (CubeFinder.Succeeded())
	{
		Mesh->SetStaticMesh(CubeFinder.Object);
	}
}

void AHullDebris::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	Age += DeltaTime;
	AddActorWorldOffset(Velocity * DeltaTime);
	AddActorLocalRotation(Tumble * DeltaTime);
	if (Age > LifeSeconds)
	{
		Destroy();
	}
}

void AHullDebris::Scatter(UWorld* World, const FVector& Origin, const FVector& BaseVelocity, float SizeCm, UMaterialInterface* Material, const FLinearColor& Color, int32 Count, int32 Seed)
{
	if (!World)
	{
		return;
	}
	FRandomStream Rng(Seed);
	for (int32 i = 0; i < Count; ++i)
	{
		const FVector Dir = Rng.GetUnitVector();
		FActorSpawnParameters P;
		P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AHullDebris* D = World->SpawnActor<AHullDebris>(AHullDebris::StaticClass(), Origin + Dir * SizeCm * Rng.FRandRange(0.05f, 0.35f), FRotator(Rng.FRandRange(0.f, 360.f), Rng.FRandRange(0.f, 360.f), 0.f), P);
		if (!D)
		{
			continue;
		}
		// Engine cube is 100 cm; fragments are flat-ish plates of varying size.
		const FVector Dims(SizeCm * Rng.FRandRange(0.04f, 0.16f), SizeCm * Rng.FRandRange(0.03f, 0.12f), SizeCm * Rng.FRandRange(0.008f, 0.03f));
		D->Mesh->SetRelativeScale3D(Dims / 100.f);
		D->Velocity = BaseVelocity + Dir * SizeCm * Rng.FRandRange(0.15f, 0.6f);
		D->Tumble = FRotator(Rng.FRandRange(-90.f, 90.f), Rng.FRandRange(-90.f, 90.f), Rng.FRandRange(-90.f, 90.f));
		D->LifeSeconds = Rng.FRandRange(20.f, 40.f);
		if (Material)
		{
			// Scatter also receives the dying vessel's dynamic hull finish.
			// Unreal requires a base material or a constant instance as parent.
			const auto* Finish = Cast<UMaterialInstanceDynamic>(Material);
			auto* Mid = UMaterialInstanceDynamic::Create(Finish ? Finish->Parent.Get() : Material, D);
			if (!Mid) { continue; }
			Mid->SetScalarParameterValue(TEXT("DamageBlackout"),1.f);
			Mid->SetVectorParameterValue(TEXT("HullColor"), Color * 0.6f);
			Mid->SetScalarParameterValue(TEXT("PanelScale"), 400.f / FMath::Max(SizeCm, 1.f));
			D->Mesh->SetMaterial(0, Mid);
		}
	}
}

FVector AHullDebris::BlastSite(ASpaceVessel* Vessel, FRandomStream& Random)
{
	if (Vessel->IsA<AProceduralStarship>() && Vessel->Hull)
	{
		const auto& Hull = Vessel->Hull->GetDynamicMesh()->GetMeshRef();
		for (int32 i=0; i<8 && Hull.TriangleCount()>0; ++i)
		{
			const int32 Face = Random.RandRange(0,Hull.MaxTriangleID()-1);
			if (Hull.IsTriangle(Face))
			{
				return Vessel->Hull->GetComponentTransform().TransformPosition(Hull.GetTriCentroid(Face));
			}
		}
	}
	return Vessel->GetActorLocation() + Random.GetUnitVector()*Vessel->SizeCm*.25;
}

namespace
{
	AHullDebris* LaunchPiece(AProceduralStarship* Ship, UE::Geometry::FDynamicMesh3& Part)
	{
		const FTransform Pose = Ship->Hull->GetComponentTransform();
		const FVector Center = Part.GetBounds().Center();
		auto* Chunk = Ship->GetWorld()->SpawnActor<AHullDebris>(Pose.TransformPosition(Center),Pose.Rotator());
		if (!Chunk) { return nullptr; }
		Chunk->Mesh->SetStaticMesh(nullptr);
		auto* Skin = NewObject<UDynamicMeshComponent>(Chunk,NAME_None,RF_Transient);
		Skin->SetupAttachment(Chunk->Mesh);
		// Rotate around each piece without shifting procedural plating in mesh space.
		Skin->SetRelativeLocation(-Center);
		Skin->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Skin->SetGenerateOverlapEvents(false);
		Skin->SetCastShadow(false);
		Skin->SetReceivesDecals(false);
		Skin->ConfigureMaterialSet(Ship->Hull->GetMaterials());
		Skin->GetDynamicMesh()->SetMesh(MoveTemp(Part));
		Skin->RegisterComponent();
		return Chunk;
	}
}

bool AHullDebris::Shed(AProceduralStarship* Ship, int32 Drive)
{
	using namespace UE::Geometry;
	if (!Ship || !Ship->DriveZones.IsValidIndex(Drive) || !Ship->Hull ||
		Ship->GetNetMode()==NM_DedicatedServer || !Ship->Hull->WasRecentlyRendered(.4f)) { return false; }
	const auto& Hull = Ship->Hull->GetDynamicMesh()->GetMeshRef();
	const auto& Engine = Ship->DriveZones[Drive];
	TArray<int32> Faces;
	for (const auto& Range : Engine.Structure)
	{
		for (int32 Id=Range.X; Id<Range.Y; ++Id)
		{
			if (Hull.IsTriangle(Id)) { Faces.Add(Id); }
		}
	}
	if (Faces.IsEmpty()) { return false; }
	FDynamicMesh3 Part;
	Part.EnableMatchingAttributes(Hull);
	FDynamicMeshEditor Editor(&Part);
	FMeshIndexMappings Maps;
	FDynamicMeshEditResult Result;
	Editor.AppendTriangles(&Hull,Faces,Maps,Result,false);
	auto* Chunk=LaunchPiece(Ship,Part);
	if (!Chunk) { return false; }
	const double Side = FMath::Sign(Engine.A.Y);
	const double Up = FMath::Sign(Engine.A.Z);
	Chunk->Velocity = Ship->WreckVelocity + Ship->GetActorQuat().RotateVector(FVector(-.085,Side*.24,.13*Up)*Ship->SizeCm);
	Chunk->Tumble = FRotator(-19.*Up,14.*Side,41.*Side);
	Chunk->LifeSeconds = 9.f;
	return true;
}

// Preserve the generated material IDs, overlays and normals on nearby ships.
void AHullDebris::BreakApart(AProceduralStarship* Ship, const FVector& Drift)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(Slonk_BreakApart);
	using namespace UE::Geometry;
	if (!Ship || !Ship->Hull || Ship->GetNetMode()==NM_DedicatedServer || !Ship->Hull->WasRecentlyRendered(.4f)) { return; }
	const double L = Ship->SizeCm;
	const auto& Source = Ship->Hull->GetDynamicMesh()->GetMeshRef();
	if (L <= 0. || Source.TriangleCount() > 180000 || Source.TriangleCount() < 100) { return; }
	TArray<TUniquePtr<FDynamicMesh3>> Pieces;
	const auto Section = [&](int32 Face)
	{
		if (Ship->IsSeveredFace(Face)) { return -1; }
		const FVector P = Source.GetTriCentroid(Face)/L;
		const int32 Bank = P.Y < -.105 ? 0 : P.Y > .105 ? 2 : 1;
		const double Course = P.X + .27*P.Y - .31*P.Z;
		return 3*(Course < -.26 ? 0 : Course < -.02 ? 1 : Course < .22 ? 2 : 3) + Bank;
	};
	if (!FDynamicMeshEditor::SplitMesh(&Source,Pieces,false,Section)) { return; }
	FRandomStream R(Ship->Seed);
	const FTransform Pose = Ship->Hull->GetComponentTransform();
	for (auto& Piece : Pieces)
	{
		if (!Piece) { continue; }
		auto& Part = *Piece;
		if (Part.TriangleCount() < 24) { continue; }
		const FVector Center = Part.GetBounds().Center();
		auto* Chunk = LaunchPiece(Ship,Part);
		if (!Chunk) { continue; }
		const FVector Out = Pose.TransformVector(Center).GetSafeNormal()+R.GetUnitVector()*.53;
		Chunk->Velocity = Drift + Out * (L*R.FRandRange(.18f,.42f));
		Chunk->Tumble = FRotator(R.FRandRange(-79.f,79.f),R.FRandRange(-45.f,45.f),R.FRandRange(-96.f,96.f));
		Chunk->LifeSeconds = R.FRandRange(6.f,9.f);
	}
}
