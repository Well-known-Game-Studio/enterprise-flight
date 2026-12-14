// Slonk - automation tests for a world's sphere meshes (APlanetBody::BuildFarMeshes, BuildDetailMesh): the box-built unit
// sphere's normals each along its vertex, so the cloud shell's terminator, lit by them, draws no line along the box's
// edges. Under "Slonk.Planet.Mesh."; tools/run_tests.sh runs them headless.

#include "Misc/AutomationTest.h"
#include "../PlanetBody.h"
#include "UDynamicMesh.h"
#include "DynamicMesh/DynamicMesh3.h"
#include "DynamicMesh/DynamicMeshAttributeSet.h"
#include "GeometryScript/MeshNormalsFunctions.h"
#include "GeometryScript/MeshPrimitiveFunctions.h"
#include "UObject/Package.h"

#if WITH_DEV_AUTOMATION_TESTS

#ifndef SLONK_TEST_FLAGS
#define SLONK_TEST_FLAGS (EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
#endif

namespace SlonkPlanetMeshTestHelpers
{
	/** The widest angle, degrees, between any of the mesh's normals and its vertex's direction from the middle. */
	double WorstNormalDeg(UDynamicMesh* Mesh)
	{
		double Worst = 0.0;
		Mesh->ProcessMesh([&Worst](const UE::Geometry::FDynamicMesh3& M)
		{
			if (!M.HasAttributes() || !M.Attributes()->PrimaryNormals()) { Worst = 180.0; return; }
			const UE::Geometry::FDynamicMeshNormalOverlay* N = M.Attributes()->PrimaryNormals();
			for (const int32 E : N->ElementIndicesItr())
			{
				const FVector3d V = UE::Geometry::Normalized(M.GetVertex(N->GetParentVertex(E)));
				const FVector3d Nm = UE::Geometry::Normalized(FVector3d(N->GetElement(E)));
				Worst = FMath::Max(Worst, FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(V.Dot(Nm), -1.0, 1.0))));
			}
		});
		return Worst;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkPlanetMeshSphereNormalsTest, "Slonk.Planet.Mesh.SphereNormals", SLONK_TEST_FLAGS)
bool FSlonkPlanetMeshSphereNormalsTest::RunTest(const FString& Parameters)
{
	// The shell's sphere as BuildFarMeshes makes it (a box of 40 steps a side pushed onto the unit sphere): its normals set
	// by SlonkSetSphereNormals all lie along their vertices, within a thousandth of a degree, where recomputed from the
	// triangles those along the box's edges leaned into their own face (logged).
	using namespace SlonkPlanetMeshTestHelpers;
	UDynamicMesh* Mesh = NewObject<UDynamicMesh>(GetTransientPackage());
	FGeometryScriptPrimitiveOptions Options;
	UGeometryScriptLibrary_MeshPrimitiveFunctions::AppendSphereBox(Mesh, Options, FTransform::Identity, 1.f, 40, 40, 40);
	FGeometryScriptCalculateNormalsOptions NormalOptions;
	UGeometryScriptLibrary_MeshNormalsFunctions::RecomputeNormals(Mesh, NormalOptions);
	const double Recomputed = WorstNormalDeg(Mesh);
	SlonkSetSphereNormals(Mesh);
	const double Set = WorstNormalDeg(Mesh);
	AddInfo(FString::Printf(TEXT("the sphere's normals off their vertices by at most %.3f degrees recomputed from its triangles, %.5f as set"), Recomputed, Set));
	TestTrue(TEXT("each normal along its vertex, so no seam along the box's edges"), Set < 1.0e-3);
	return true;
}

#endif
