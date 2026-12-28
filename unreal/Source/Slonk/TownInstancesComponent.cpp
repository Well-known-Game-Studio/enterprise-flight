#include "TownInstancesComponent.h"

FPrimitiveSceneProxy* UTownInstancesComponent::CreateSceneProxy()
{
	// (How many boxes the last tree was built with, which the proxy lays out by.)
	OcclusionLayerNumNodes = 0;
	return Super::CreateSceneProxy();
}

void UTownInstancesComponent::PlaceAt(USceneComponent& C, const FVector& LocalCm, const FVector& ParentScale)
{
	// The component keeps its own scale, but its relative location is scaled by its parent's. (Set as it is: the engine's own
	// setter takes a place within 1e-4 of the old one for the same, and in the units of a root scaled to the world that is
	// 640 m on an Earth. Towns laid out anew that near the last stood beside their own streets.)
	C.SetRelativeLocation_Direct(LocalCm / ParentScale.ComponentMax(FVector(UE_SMALL_NUMBER)));
	C.UpdateComponentToWorld();
}
