#include "ScatterInstancesComponent.h"
#include "Engine/StaticMesh.h"

void UScatterInstancesComponent::SetPieces(const TArray<FTransform>& Transforms, TConstArrayView<float> CustomData)
{
	ClearPieces();
	if (Transforms.Num() == 0) { return; }
	const FBox Mesh = GetStaticMesh() ? GetStaticMesh()->GetBounds().GetBox() : FBox(FVector(-50.0), FVector(50.0));
	for (const FTransform& T : Transforms) { LocalBox += Mesh.TransformBy(T); }
	AddInstances(Transforms, false, false, false);
	if (NumCustomDataFloats > 0 && CustomData.Num() == Transforms.Num() * NumCustomDataFloats)
	{
		SetCustomData(0, Transforms.Num() - 1, CustomData);
	}
	UpdateBounds();
}

void UScatterInstancesComponent::ChangePieces(TArray<int32> Remove, const TArray<FTransform>& Add)
{
	if (Remove.Num() > 0)
	{
		Remove.Sort([](int32 A, int32 B) { return A > B; });
		RemoveInstances(Remove, true);
	}
	if (Add.Num() > 0)
	{
		const FBox Mesh = GetStaticMesh() ? GetStaticMesh()->GetBounds().GetBox() : FBox(FVector(-50.0), FVector(50.0));
		for (const FTransform& T : Add) { LocalBox += Mesh.TransformBy(T); }
		AddInstances(Add, false, false, false);
	}
	if (GetInstanceCount() == 0) { LocalBox.Init(); }
	UpdateBounds();
}

void UScatterInstancesComponent::ClearPieces()
{
	LocalBox.Init();
	if (GetInstanceCount() > 0) { ClearInstances(); }
}

FBoxSphereBounds UScatterInstancesComponent::CalcBounds(const FTransform& LocalToWorld) const
{
	if (!LocalBox.IsValid) { return Super::CalcBounds(LocalToWorld); }
	FBoxSphereBounds B(LocalBox.TransformBy(LocalToWorld));
	B.BoxExtent *= BoundsScale;
	B.SphereRadius *= BoundsScale;
	return B;
}
