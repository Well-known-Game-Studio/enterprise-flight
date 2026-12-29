#include "Misc/AutomationTest.h"
#include "../StationKit.h"
#include "../VesselDesign.h"
#include "../MeshPrims.h"
#include "DynamicMesh/DynamicMeshAttributeSet.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkStationTest, "Slonk.Vessel.StationFamilies",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FSlonkStationTest::RunTest(const FString&)
{
	using namespace SlonkStation;
	TSet<EStationStyle> Families;
	FRandomStream Draw(275);
	for (int I=0; I<512; ++I) { Families.Add(SlonkDesign::ResolveStation(EStationStyle::Auto, Draw)); }
	TestEqual(TEXT("All families spawn"), Families.Num(),6);
	for (auto Style : Families)
	{
		TSet<int> Variants;
		for (int Seed=0; Seed<64; ++Seed)
		{
			const FLayout A=Layout(Style,Seed), B=Layout(Style,Seed);
			TestTrue(TEXT("Deterministic attachment points"), A.Reach==B.Reach && A.Arms==B.Arms
				&& A.Spread==B.Spread && A.Bays==B.Bays && A.Levels==B.Levels && A.bService==B.bService);
			if (Style==EStationStyle::K7) { TestEqual(TEXT("K7 arm symmetry"), A.Arms,3); }
			Variants.Add(A.Arms*1000+A.Bays*10+A.Levels);
		}
		TestTrue(TEXT("Seed changes the structure"),Variants.Num()>=8);
		for (int Seed : {42,637})
		{
			auto* H=NewObject<UDynamicMesh>();
			auto* C=NewObject<UDynamicMesh>();
			auto* W=NewObject<UDynamicMesh>();
			SlonkStation::Build(H,C,W,Style,Seed,200000.f);
			int Bad=0;
			const bool Dock=Style==EStationStyle::Spacedock;
			bool HasBlue=false,HasPlate=false;
			for (auto* Part : {H,C,W})
			{
				const auto& Mesh=Part->GetMeshRef();
				for (int I : Mesh.TriangleIndicesItr())
				{
					if (!(Mesh.GetTriArea(I)>.001)) { ++Bad; }
					if (Mesh.HasAttributes() && Mesh.Attributes()->HasMaterialID())
					{
						const int Slot=Mesh.Attributes()->GetMaterialID()->GetValue(I);
						HasBlue|=Part==C && Slot==1;
						HasPlate|=Part==H && Slot==3;
						const int Last=Part==H ? (Dock?3:2) : (Dock && Part==C ? 1:0);
						if (Slot<0 || Slot>Last) { ++Bad; }
					}
				}
				for (int I : Mesh.VertexIndicesItr())
				{
					if (!(Mesh.GetVertex(I).Size() < 200000.)) { ++Bad; }
				}
			}
			TestEqual(TEXT("Spacedock blue glazing"),HasBlue,Dock);
			TestEqual(TEXT("Spacedock weathered panels"),HasPlate,Dock);
			TestEqual(TEXT("Valid faces, material slots and bounds"),Bad,0);
			TestTrue(TEXT("Geometry budget"), H->GetMeshRef().TriangleCount()>100 && H->GetMeshRef().TriangleCount()<40000);
		}
	}
	return true;
}
#endif
