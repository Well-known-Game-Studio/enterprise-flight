// Slonk - a town's buildings: the engine's instances in a tree of clusters, but for its testing of the clusters one by one
// for what hides them.
//
// The engine boxes a few of the clusters (six and more, of 256 instances and more) when the primitive is made, in the world,
// and asks each frame whether anything stands before each box. It never moves the boxes: on a world that turns under its
// towns, as ours do, they are left behind at the ground's speed, hundreds of metres a second, and in half a minute lie under
// it. From then on every building of a kind there are many of was gone from most views until the towns were laid out again.
// So the set is tested as one, by its own bounds, which do move with it, as a kind there are few of always was.

#pragma once

#include "CoreMinimal.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "TownInstancesComponent.generated.h"

UCLASS(ClassGroup = (Slonk))
class SLONK_API UTownInstancesComponent : public UHierarchicalInstancedStaticMeshComponent
{
	GENERATED_BODY()

public:
	virtual FPrimitiveSceneProxy* CreateSceneProxy() override;

	/** Puts a component of an absolute scale at a place on its parent, cm, whose scale (a world's sphere's) that is not in. */
	static void PlaceAt(USceneComponent& C, const FVector& LocalCm, const FVector& ParentScale);
};
