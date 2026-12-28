#include "ProcMeshBuild.h"

#include "Chaos/Convex.h"
#include "DynamicMeshToMeshDescription.h"
#include "Engine/StaticMesh.h"
#include "MeshDescription.h"
#include "PhysicsEngine/BodySetup.h"
#include "StaticMeshAttributes.h"
#include "StaticMeshResources.h"
#include "UObject/Package.h"

void SlonkProcMesh::Describe(const UE::Geometry::FDynamicMesh3& Mesh, FName SlotName, FMeshDescription& Out)
{
	FStaticMeshAttributes Attributes(Out);
	Attributes.Register();
	FDynamicMeshToMeshDescription Converter;
	Converter.Convert(&Mesh, Out, false);
	TPolygonGroupAttributesRef<FName> Slots = Attributes.GetPolygonGroupMaterialSlotNames();
	for (const FPolygonGroupID Group : Out.PolygonGroups().GetElementIDs()) { Slots[Group] = SlotName; }
}

FStaticMaterial SlonkProcMesh::MakeSlot(FName SlotName)
{
	FStaticMaterial Slot(nullptr, SlotName);
#if WITH_EDITORONLY_DATA
	Slot.ImportedMaterialSlotName = SlotName;
#endif
	// How much of the mesh, in cm, a texture laid once across its UVs covers: large, so a texture is streamed in too fine
	// rather than too coarse (few of these meshes' materials have any).
	Slot.UVChannelData = FMeshUVChannelInfo(1000.f);
	return Slot;
}

UStaticMesh* SlonkProcMesh::MakeStaticMesh(FName Name, FName SlotName, TArrayView<const UE::Geometry::FDynamicMesh3> Lods, TArrayView<const float> ScreenSizes, const FVector& BoundsExtension,
	bool bTangents)
{
	TArray<FMeshDescription> MD;
	MD.SetNum(Lods.Num());
	TArray<const FMeshDescription*> Descs;
	for (int32 L = 0; L < Lods.Num(); ++L)
	{
		Describe(Lods[L], SlotName, MD[L]);
		if (bTangents)
		{
			FStaticMeshAttributes Attributes(MD[L]);
			// A tangent at right angles to each normal: the mesh's +x laid on the surface (its +y where the normal runs
			// along x), and the bitangent the normal's cross with it, as the engine builds it.
			TVertexInstanceAttributesConstRef<FVector3f> Normals = Attributes.GetVertexInstanceNormals();
			TVertexInstanceAttributesRef<FVector3f> Tangents = Attributes.GetVertexInstanceTangents();
			TVertexInstanceAttributesRef<float> Signs = Attributes.GetVertexInstanceBinormalSigns();
			for (const FVertexInstanceID V : MD[L].VertexInstances().GetElementIDs())
			{
				const FVector3f N = Normals[V];
				const FVector3f Ax = FMath::Abs(N.X) < 0.9f ? FVector3f::XAxisVector : FVector3f::YAxisVector;
				Tangents[V] = (Ax - N * FVector3f::DotProduct(N, Ax)).GetSafeNormal();
				Signs[V] = 1.f;
			}
		}
		Descs.Add(&MD[L]);
	}
	UStaticMesh* Mesh = NewObject<UStaticMesh>(GetTransientPackage(), Name, RF_Transient);
	Mesh->AddToRoot();
	Mesh->GetStaticMaterials().Add(MakeSlot(SlotName));
	UStaticMesh::FBuildMeshDescriptionsParams Params;
	Params.bFastBuild = true;
	Params.bMarkPackageDirty = false;
	Params.bCommitMeshDescription = false;
	Params.bBuildSimpleCollision = false;
	Mesh->BuildFromMeshDescriptions(Descs, Params);
	if (FStaticMeshRenderData* RD = Mesh->GetRenderData())
	{
		for (int32 L = 0; L < FMath::Min(Lods.Num(), ScreenSizes.Num()); ++L) { RD->ScreenSize[L].Default = ScreenSizes[L]; }
	}
	if (!BoundsExtension.IsZero())
	{
		Mesh->SetPositiveBoundsExtension(BoundsExtension);
		Mesh->SetNegativeBoundsExtension(BoundsExtension);
		Mesh->CalculateExtendedBounds();
	}
	return Mesh;
}

void SlonkProcMesh::MakeHulls(UBodySetup& Body)
{
	Body.CreatePhysicsMeshes();   // (first: it clears what it cannot make)
	for (FKConvexElem& Part : Body.AggGeom.ConvexElems)
	{
		if (Part.GetChaosConvexMesh() || Part.VertexData.Num() < 4) { continue; }
		TArray<Chaos::FConvex::FVec3Type> Points;
		Points.Reserve(Part.VertexData.Num());
		for (const FVector& V : Part.VertexData) { Points.Add(Chaos::FConvex::FVec3Type(V)); }
		Chaos::FConvexPtr Hull(new Chaos::FConvex(Points, 0.0f));
		// (Points all in one plane, or all but on top of each other, make no hull; the engine leaves such a part out as well.)
		if (!Hull->IsValidGeometry())
		{
			UE_LOG(LogTemp, Warning, TEXT("%s: no hull of a part's %d points, so it is not solid"), *Body.GetPathName(), Points.Num());
			continue;
		}
		Part.SetConvexMeshObject(MoveTemp(Hull));
	}
}
