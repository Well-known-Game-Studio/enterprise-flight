// Determinism and geometry checks for generated vessel designs.
#include "Misc/AutomationTest.h"
#include "../VesselDesign.h"
#include "../Fleet.h"
#include "../MeshPrims.h"
#include "DynamicMesh/DynamicMeshAttributeSet.h"

#if WITH_DEV_AUTOMATION_TESTS
#define SLONK_VESSEL_FLAGS (EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkVesselIdentity, "Slonk.Vessel.Identity", SLONK_VESSEL_FLAGS)
bool FSlonkVesselIdentity::RunTest(const FString&)
{
	using namespace SlonkDesign;
	const FRecipe First = Patrol(TEXT("USS Reliant"), nullptr);
	TestTrue(TEXT("Named class"), First.Class == EStarshipClass::Miranda);
	TestTrue(TEXT("Explorer"), Patrol(TEXT("USS Hood"), nullptr).Class == EStarshipClass::Excelsior);
	TestTrue(TEXT("Refit"), Patrol(TEXT("USS Exeter"), nullptr).Class == EStarshipClass::Constitution);
	FFleetShip Record;
	Record.ShipClass = TEXT("Constitution");
	TestTrue(TEXT("Legacy class takes priority"), Patrol(TEXT("USS Reliant"), &Record).Class == EStarshipClass::Constitution);
	Record.HullSeed = 8765;
	Record.HullLengthCm = 30713.f;
	Record.HullVersion = 1;
	const FRecipe Loaded = Patrol(TEXT("USS Amended"), &Record);
	TestEqual(TEXT("Stored seed"), Loaded.Seed, Record.HullSeed);
	TestEqual(TEXT("Stored length"), Loaded.LengthCm, Record.HullLengthCm);
	Record.bLost = true;
	TestTrue(TEXT("Successor does not inherit lost hull"), Patrol(TEXT("USS Reliant"), &Record).Seed != Record.HullSeed);
	TSet<EStarshipClass> Classes;
	for (int32 K=2; K<1002; ++K)
	{
		const FString Name = FString::Printf(TEXT("USS Hood %d"), K);
		const auto A = Patrol(Name, nullptr);
		Patrol(TEXT("USS Exeter"), nullptr);
		const auto B = Patrol(Name, nullptr);
		if (A.Class != B.Class || A.Seed != B.Seed || A.LengthCm != B.LengthCm) { return false; }
		Classes.Add(A.Class);
	}
	TestEqual(TEXT("Numbered names use the full fleet"), Classes.Num(), 3);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkVesselGeometry, "Slonk.Vessel.EncounterGeometry", SLONK_VESSEL_FLAGS)
bool FSlonkVesselGeometry::RunTest(const FString&)
{
	using namespace SlonkDesign;
	for (auto Type : { EStarshipClass::Freighter, EStarshipClass::Visitor })
	{
		TSet<int32> Counts;
		for (int32 Seed=0; Seed<1000; ++Seed)
		{
			const auto A = Layout(Type, Seed);
			const auto B = Layout(Type, Seed);
			if (A.Count != B.Count || A.Span != B.Span || A.Rake != B.Rake ||
				A.Count < 3 || A.Count > 6 || A.Rake <= 0.f || A.Span <= A.Rake) { return false; }
			const bool bNew = !Counts.Contains(A.Count);
			Counts.Add(A.Count);
			if (!bNew && Seed >= 8) { continue; }

			UDynamicMesh* H = NewObject<UDynamicMesh>();
			UDynamicMesh* G = NewObject<UDynamicMesh>();
			UDynamicMesh* W = NewObject<UDynamicMesh>();
			TArray<FRunningLight> Lamps;
			const float L = Type == EStarshipClass::Freighter ? 24300.f : 63000.f;
			BuildEncounter(Type,A,L,H,G,W,Lamps);
			TestEqual(TEXT("Lamp count"), Lamps.Num(), Type == EStarshipClass::Freighter ? 3 : A.Count);
			TestEqual(TEXT("Builder restores material context"), SlonkMesh::CurrentMaterialID(), 0);
			for (auto* Part : { H,G,W })
			{
				const auto& M = Part->GetMeshRef();
				TestTrue(TEXT("Nonempty mesh"), M.TriangleCount() > 0);
				TestTrue(TEXT("Budget per part"), M.TriangleCount() < 25000);
				for (const int32 V : M.VertexIndicesItr())
				{
					const auto P = M.GetVertex(V);
					if (P.ContainsNaN() || P.Size() > L*.6) { AddError(TEXT("Vertex outside encounter envelope")); return false; }
				}
				for (const int32 T : M.TriangleIndicesItr())
				{
					if (!(M.GetTriArea(T) > .001)) { AddError(FString::Printf(TEXT("Degenerate triangle %d on %s, seed %d"), T, ClassName(Type), Seed)); return false; }
					if (M.HasAttributes() && M.Attributes()->HasMaterialID())
					{
						const int32 Slot = M.Attributes()->GetMaterialID()->GetValue(T);
						if (Slot < 0 || Slot > (Part == H ? 2 : 0)) { AddError(TEXT("Unbound material")); return false; }
					}
				}
			}
		}
		TestEqual(TEXT("All module counts exercised"), Counts.Num(), 4);
	}
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkVesselProfiles, "Slonk.Vessel.RevolvedProfiles", SLONK_VESSEL_FLAGS)
bool FSlonkVesselProfiles::RunTest(const FString&)
{
	for (bool bRing : { false, true })
	{
		UDynamicMesh* H = NewObject<UDynamicMesh>();
		const double Inner = bRing ? 50.0 : 0.0;
		SlonkMesh::RevolveZ(H, FVector::ZeroVector, { {Inner,-20.}, {100.,-20.}, {100.,20.}, {Inner,20.} }, 32);
		const auto& Mesh = H->GetMeshRef();
		TestTrue(TEXT("Profile closed"), Mesh.IsClosed());
		TestEqual(TEXT("No axis edge"), Mesh.TriangleCount(), 32 * (bRing ? 8 : 4));
		for (const int32 T : Mesh.TriangleIndicesItr())
		{
			if (!(Mesh.GetTriArea(T) > .001)) { AddError(TEXT("Zero-area cap")); return false; }
		}
	}
	return true;
}

#undef SLONK_VESSEL_FLAGS
#endif
