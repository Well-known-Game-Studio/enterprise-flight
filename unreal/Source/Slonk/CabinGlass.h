// Glazing for the warm-light mesh. Only modeled windows opt into occupancy.
// UV0 contains a 1x1 tile about (3, 2*index+1) for a rectangular port or
// (5, 2*index+1) for a round one. Ordinary equipment stays in the unit tile.
#pragma once

#include "MeshPrims.h"
#include "DynamicMesh/DynamicMeshAttributeSet.h"
#include "DynamicMesh/DynamicMeshAABBTree3.h"
#include "Spatial/FastWinding.h"

namespace SlonkGlass
{
	inline FVector2f Tile(const FVector& Centre, bool Round)
	{
		// Hash the position without consuming the ship's layout stream.
		const uint32 X = uint32(FMath::RoundToInt(Centre.X));
		const uint32 Y = uint32(FMath::RoundToInt(Centre.Y));
		const uint32 Z = uint32(FMath::RoundToInt(Centre.Z));
		const uint32 Index = (X*73856093u ^ Y*19349663u ^ Z*83492791u) % 127u;
		return FVector2f(Round ? 5.f : 3.f, 1.f + 2.f*Index);
	}

	// A recessed pane and four angled reveals, ten triangles in place of
	// a twelve-triangle emissive box. No coplanar overlay or extra component.
	// Without a word about it a pane looks out along its shorter side, away from the middle of the ship. One on the inner side of
	// something, on a part set off to one side, or as deep as it is wide, is told which way is Out.
	inline void Pane(UDynamicMesh* Part, FVector Centre, FVector Size, FRotator Rotation = FRotator::ZeroRotator, bool FacingOutFromLocalX = false,
		FVector Out = FVector::ZeroVector)
	{
		using namespace UE::Geometry;
		auto& Mesh = Part->GetMeshRef();
		Mesh.EnableAttributes();
		auto* Attr = Mesh.Attributes();
		Attr->EnableMaterialID();
		auto* UV = Attr->PrimaryUV();
		auto* Normals = Attr->PrimaryNormals();
		const bool Told = !Out.IsZero();
		const bool End = FacingOutFromLocalX || (Told ? FMath::Abs(Out.Dot(Rotation.RotateVector(FVector::ForwardVector))) >
			FMath::Abs(Out.Dot(Rotation.RotateVector(FVector::RightVector))) : Size.X < Size.Y);
		FVector N = Rotation.RotateVector(End ? FVector::ForwardVector : FVector::RightVector);
		if (!FacingOutFromLocalX && (Told ? Out : Centre).Dot(N) < 0.) { N = -N; }
		const FVector Up = Rotation.RotateVector(FVector::UpVector);
		const FVector Across = Up.Cross(N);
		const double Width = End ? Size.Y : Size.X;
		const double Depth = End ? Size.X : Size.Y;
		const double Lip = FMath::Min(Width,Size.Z)*.105;
		const FVector Front = Centre + N*(.5*Depth);
		const FVector2f Offset = Tile(Centre,false);
		int32 V[8], T[8], A[8];
		for (int32 I = 0; I < 8; ++I)
		{
			const double X = (I%4==0 || I%4==3) ? -1. : 1.;
			const double Y = (I%4<2) ? -1. : 1.;
			const double Scale = I < 4 ? .57 : .45;
			const FVector P = Front + (Across*(X*Width)+Up*(Y*Size.Z))*Scale;
			V[I] = Mesh.AppendVertex(P + (I<4 ? N*Lip : FVector::ZeroVector));
			T[I] = UV->AppendElement(Offset + FVector2f(float(X*Scale),float(Y*Scale)));
			A[I] = Normals->AppendElement(FVector3f(N));
		}
		auto Face = [&](int32 I,int32 J,int32 K)
		{
			const int32 Id = Mesh.AppendTriangle(V[I],V[K],V[J]);
			Attr->GetMaterialID()->SetValue(Id,0);
			UV->SetTriangle(Id,FIndex3i(T[I],T[K],T[J]));
			Normals->SetTriangle(Id,FIndex3i(A[I],A[K],A[J]));
		};
		for (int32 I = 0; I < 4; ++I)
		{
			const int32 J = (I+1)%4;
			Face(I,J,J+4);
			Face(I,J+4,I+4);
		}
		Face(4,5,6);
		Face(4,6,7);
	}

#if WITH_DEV_AUTOMATION_TESTS
	/** How the panes of a finished ship are set in her hull, two triangles to a pane. One is turned if it looks into something solid and
	 *  would look out the other way about; and one with nothing behind it stands out from her side like a fin. (A row that runs on
	 *  under some other part of her is only covered there.) */
	struct FFit { int32 All=0, Turned=0, Loose=0, Covered=0; FVector First=FVector::ZeroVector; };
	inline FFit Fit(const UE::Geometry::FDynamicMesh3& Warm,const UE::Geometry::FDynamicMesh3& Hull,double Length)
	{
		using namespace UE::Geometry;
		FFit Found;
		FDynamicMeshAABBTree3 Tree(&Hull);
		TFastWindingTree<FDynamicMesh3> Solid(&Tree);
		const auto* UV=Warm.Attributes()->PrimaryUV();
		for (int32 T : Warm.TriangleIndicesItr())
		{
			if (!UV->IsSetTriangle(T)) { continue; }
			// (The glass is the inner part of its tile, and the reveals reach past the edge of it.)
			bool Glass=true;
			const auto Of=UV->GetTriangle(T);
			for (int32 J=0; J<3; ++J)
			{
				const FVector2f At=UV->GetElement(Of[J]);
				Glass&=FMath::FloorToInt(At.X*.5f)==1 && FMath::Abs(At.X-3.f)<.5f;
			}
			if (!Glass) { continue; }
			const FVector N=Warm.GetTriNormal(T), P=Warm.GetTriCentroid(T), Front=P+N*(Length*2.e-5);
			IMeshSpatial::FQueryOptions Behind;
			Behind.MaxDistance=Length*.0085;
			const bool Inside=Solid.IsInside(Front), Turned=Inside && !Solid.IsInside(P-N*(Length*.005));
			const bool Loose=!Inside && Tree.FindNearestHitTriangle(FRay3d(Front,-N),Behind)==IndexConstants::InvalidID;
			if ((Turned || Loose) && !Found.Turned && !Found.Loose) { Found.First=P/Length; }
			++Found.All; Found.Turned+=Turned; Found.Loose+=Loose; Found.Covered+=Inside && !Turned;
		}
		return Found;
	}
#endif

	inline void PaneAt(double Scale,UDynamicMesh* Part,FVector Centre,FVector Size,
		FRotator Rotation = FRotator::ZeroRotator, bool FacingOutFromLocalX = false, FVector Out = FVector::ZeroVector)
	{
		Pane(Part,Centre*Scale,Size*Scale,Rotation,FacingOutFromLocalX,Out);
	}

	// Keep the existing cylinder and project the cap coordinates along its axis.
	inline void Port(UDynamicMesh* Part,FVector From,FVector To,double Radius,int32 Sides)
	{
		auto& Mesh = Part->GetMeshRef();
		TGuardValue<int32> SlotGuard(SlonkMesh::CurrentMaterialID(),0);
		const int32 First = Mesh.MaxVertexID();
		SlonkMesh::CylinderBetween(Part,From,To,float(Radius),Sides);
		const FVector Axis = (To-From).GetSafeNormal();
		FVector U, V;
		Axis.FindBestAxisVectors(U,V);
		auto* UV = Mesh.Attributes()->PrimaryUV();
		const FVector2f Offset = Tile(To,true);
		for (int32 I=First; I<Mesh.MaxVertexID(); ++I)
		{
			const FVector D = (Mesh.GetVertex(I)-To)/Radius;
			TArray<int32> Elements;
			UV->GetVertexElements(I,Elements);
			for (const int32 E : Elements) { UV->SetElement(E, Offset + FVector2f(float(.5*D.Dot(U)),float(.5*D.Dot(V)))); }
		}
	}
}
