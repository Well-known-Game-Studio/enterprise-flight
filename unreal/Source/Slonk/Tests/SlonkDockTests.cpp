// Spacedock geometry and door safety checks.
#include "Misc/AutomationTest.h"
#include "../Spacedock.h"
#include "../MeshPrims.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkDockClearance, "Slonk.Vessel.Spacedock.Clearance",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FSlonkDockClearance::RunTest(const FString&)
{
	using namespace SlonkDock;
	FGate Gate;
	TestTrue(TEXT("Approach from space"), InApproach({.8,0,Mid}));
	TestTrue(TEXT("Depart from berth"), InApproach({BerthX,0,Mid}));
	TestFalse(TEXT("Pass above"), InApproach({.53,0,.4}));
	TestTrue(TEXT("Off-axis wing in pocket"), InThreshold({LeafX,.14,Mid}));
	TestEqual(TEXT("Closed seam"), Gate.Offset(), .5*HalfWidth);
	Gate.Step(6.,true,false);
	TestTrue(TEXT("Clear of jambs"), Gate.Offset()-.5*HalfWidth > HalfWidth);
	Gate.Step(12.,false,true);
	Gate.Step(7.,false,false);
	TestEqual(TEXT("Hold for stern"), Gate.Aperture,1.);
	Gate.Step(2.,false,false);
	TestTrue(TEXT("Closing"), Gate.Aperture<1. && Gate.Aperture>0.);
	Gate.Step(1.,false,true);
	TestTrue(TEXT("Reverse on obstruction"), Gate.Aperture>.75);
	Gate.Step(20.,false,false);
	TestEqual(TEXT("Reset"), Gate.Aperture,0.);

	constexpr float D=400000;
	auto* H=NewObject<UDynamicMesh>();
	BuildCrown(H,NewObject<UDynamicMesh>(),NewObject<UDynamicMesh>(),D);
	const auto& Mesh=H->GetMeshRef();
	int32 Degenerate=0;
	for (int32 T : Mesh.TriangleIndicesItr()) { if (!(Mesh.GetTriArea(T)>.001)) { ++Degenerate; } }
	TestEqual(TEXT("Valid faces"),Degenerate,0);
	for (int32 Port=0; Port<Ports; ++Port)
	{
		auto Blocked = [&](double Y,double Z,double End)
		{
			const FVector A=LocalPoint(Port,D,{.64,Y,Z});
			const FVector B=LocalPoint(Port,D,{End,Y,Z});
			for (int32 T : Mesh.TriangleIndicesItr())
			{
				FVector V0,V1,V2,Point,Normal;
				Mesh.GetTriVertices(T,V0,V1,V2);
				if (FMath::SegmentTriangleIntersection(A,B,V0,V1,V2,Point,Normal)) { return true; }
			}
			return false;
		};
		for (double Y : {-.045,0.,.045})
		{
			for (double Z : {Mid-.02,Mid,Mid+.02})
			{
				TestFalse(TEXT("Clear flight corridor"),Blocked(Y,Z,.30));
			}
		}
		TestTrue(TEXT("Inner bulkhead"),Blocked(.003,Mid+.002,.18));
		TestTrue(TEXT("Barrel beyond opening"),Blocked(.139,Mid+.002,.39));
	}
	return true;
}
#endif
