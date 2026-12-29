#include "Misc/AutomationTest.h"
#include "../StationKit.h"
#include "../ImperialStations.h"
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkImperialYardTest, "Slonk.Vessel.ImperialYards",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FSlonkImperialYardTest::RunTest(const FString&)
{
	using namespace SlonkYards;
	const auto K=EStationStyle::KlingonFortress, R=EStationStyle::RomulanAerie;
	TestTrue(TEXT("Species mapping"),ForSpecies(TEXT("klingon"))==K && ForSpecies(TEXT("Romulan"))==R
		&& ForSpecies(TEXT("Other"))==EStationStyle::NativeOrbital);
	TestTrue(TEXT("Patrols"),Patrol(K,0)==EStarshipClass::Ktinga && Patrol(K,1)==EStarshipClass::D7
		&& Patrol(R,0)==EStarshipClass::RomulanEscort && Patrol(R,1)==EStarshipClass::RomulanScout
		&& Patrol(EStationStyle::NativeOrbital,0)==EStarshipClass::Visitor);
	for(auto Style:{K,R})
	{
		TSet<uint32> Shapes;
		for(int Seed:{67,73,81,67})
		{
			auto* H=NewObject<UDynamicMesh>();
			auto* L=NewObject<UDynamicMesh>();
			auto* W=NewObject<UDynamicMesh>();
			const double D=200000.;
			Geometry(Style,Seed,D,H,L,W);
			uint32 Hash=0;
			int32 Bad=0,Slots=0;
			for(auto* Part:{H,L,W})
			{
				const auto& Mesh=Part->GetMeshRef();
				TestTrue(TEXT("Hull and both emissive meshes"),Mesh.TriangleCount()>0);
				for(int I:Mesh.TriangleIndicesItr())
				{
					if(!(Mesh.GetTriArea(I)>.001)) { ++Bad; }
					const int Slot=Mesh.Attributes()->GetMaterialID()->GetValue(I);
					if(Slot<0 || Slot>(Part==H?3:0)) { ++Bad; }
					else if(Part==H) { Slots|=1<<Slot; }
				}
				for(int I:Mesh.VertexIndicesItr())
				{
					const FVector V=Mesh.GetVertex(I)/D;
					Hash=HashCombineFast(Hash,GetTypeHash(V));
					if(!(V.Size()<.65)) { ++Bad; }
					const bool InLane=Style==K ? V.X>.255 && FMath::Abs(V.Y)<.043 && FMath::Abs(V.Z+.031)<.029 :
						V.X>.07 && FMath::Abs(FMath::Abs(V.Y)-.213)<.035 && FMath::Abs(V.Z)<.026;
					if(InLane) { ++Bad; }
				}
			}
			TestEqual(TEXT("Finite, in bounds, valid materials and unobstructed approach vertices"),Bad,0);
			TestEqual(TEXT("Four hull finishes"),Slots,15);
			// Check the actual faces as well. A bulkhead can span the entire
			// centerline while all its vertices lie outside the approach.
			const auto& Solid=H->GetMeshRef();
			int Blocked=0;
			const int Arms=Style==K?FRandomStream(Seed).RandRange(3,5):2;
			for(int Bay=0;Bay<Arms;++Bay)
			{
				const FRotator Frame(0,Style==K?360.*Bay/Arms:0.,0);
				for(double Offset:{-.023,0.,.023})
				{
					const double Y=Offset+(Style==K?0.:(Bay?.213:-.213));
					const double Z=Style==K?-.031:0.;
					const FVector Start=Frame.RotateVector(FVector(.58,Y,Z))*D;
					const FVector End=Frame.RotateVector(FVector(Style==K?.256:.074,Y,Z))*D;
					for(int I:Solid.TriangleIndicesItr())
					{
						FVector A,B,C,Hit,Normal;
						Solid.GetTriVertices(I,A,B,C);
						if(FMath::SegmentTriangleIntersection(Start,End,A,B,C,Hit,Normal)) { ++Blocked; break; }
					}
				}
			}
			TestEqual(TEXT("Open center and flanking approach rays at every berth"),Blocked,0);
			if(Shapes.Num()==3) { TestTrue(TEXT("Repeatable geometry"),Shapes.Contains(Hash)); }
			Shapes.Add(Hash);
		}
		TestEqual(TEXT("Distinct seeds"),Shapes.Num(),3);
	}
	return true;
}
#endif
