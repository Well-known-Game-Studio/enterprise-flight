// Glazing for the warm-light mesh. Only modeled windows opt into occupancy.
// UV0 contains a 1x1 tile about (3, 2*index+1) for a rectangular port or
// (5, 2*index+1) for a round one. Ordinary equipment stays in the unit tile.
#pragma once

#include "MeshPrims.h"
#include "DynamicMesh/DynamicMeshAttributeSet.h"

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
	inline void Pane(UDynamicMesh* Part, FVector Centre, FVector Size, FRotator Rotation = FRotator::ZeroRotator, bool FacingOutFromLocalX = false)
	{
		using namespace UE::Geometry;
		auto& Mesh = Part->GetMeshRef();
		Mesh.EnableAttributes();
		auto* Attr = Mesh.Attributes();
		Attr->EnableMaterialID();
		auto* UV = Attr->PrimaryUV();
		auto* Normals = Attr->PrimaryNormals();
		const bool End = FacingOutFromLocalX || Size.X < Size.Y;
		FVector N = Rotation.RotateVector(End ? FVector::ForwardVector : FVector::RightVector);
		if (!FacingOutFromLocalX && Centre.Dot(N) < 0.) { N = -N; }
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
			const int32 Id = Mesh.AppendTriangle(V[I],V[J],V[K]);
			Attr->GetMaterialID()->SetValue(Id,0);
			UV->SetTriangle(Id,FIndex3i(T[I],T[J],T[K]));
			Normals->SetTriangle(Id,FIndex3i(A[I],A[J],A[K]));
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

	inline void PaneAt(double Scale,UDynamicMesh* Part,FVector Centre,FVector Size,
		FRotator Rotation = FRotator::ZeroRotator, bool FacingOutFromLocalX = false)
	{
		Pane(Part,Centre*Scale,Size*Scale,Rotation,FacingOutFromLocalX);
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
