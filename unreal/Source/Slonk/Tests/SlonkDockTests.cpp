// Spacedock geometry and door safety checks.
#include "Misc/AutomationTest.h"
#include "../Spacedock.h"
#include "../DockModules.h"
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
	TestFalse(TEXT("Pass above"), InApproach({.53,0,Mid+.07}));
	TestFalse(TEXT("Pass below"), InApproach({.53,0,Mid-.07}));
	TestTrue(TEXT("Inside approach margin"), InApproach({.53,0,Mid-.05}));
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
		auto Blocked = [&](double Y,double Z,double End,double Start=.64)
		{
			const FVector A=LocalPoint(Port,D,{Start,Y,Z});
			const FVector B=LocalPoint(Port,D,{End,Y,Z});
			for (int32 T : Mesh.TriangleIndicesItr())
			{
				FVector V0,V1,V2,Point,Normal;
				Mesh.GetTriVertices(T,V0,V1,V2);
				if (FMath::SegmentTriangleIntersection(A,B,V0,V1,V2,Point,Normal)) { return true; }
			}
			return false;
		};
		for (double Y : {-.029,0.,.029})
		{
			for (double Z : {Mid-.015,Mid,Mid+.015})
			{
				TestFalse(TEXT("Clear flight corridor"),Blocked(Y,Z,.18));
			}
		}
		TestFalse(TEXT("Vault above berth"),Blocked(.001,Mid+.035,.17,.234));
		TestFalse(TEXT("Open well below berth"),Blocked(.001,Mid-.048,.17,.234));
		TestTrue(TEXT("Inner bulkhead"),Blocked(.003,Mid+.002,.08));
		TestTrue(TEXT("Barrel beyond opening"),Blocked(.139,Mid+.002,.27));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkBerthTest, "Slonk.Vessel.Spacedock.Berths",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FSlonkBerthTest::RunTest(const FString&)
{
	using namespace SlonkDock;
	for (int N : {4,7,10})
	{
		const FModule Bay{NewObject<UDynamicMesh>(),NewObject<UDynamicMesh>(),NewObject<UDynamicMesh>(),
			550000.,{.3,-.12,.28},37.*N,.55+.1*N};
		auto Obstructed = [&](FVector From,FVector To)
		{
			const FVector Start=Bay.Point(From), Finish=Bay.Point(To);
			for (auto* Part : {Bay.Hull,Bay.Cool,Bay.Warm})
			{
				const auto& Mesh=Part->GetMeshRef();
				for (int T : Mesh.TriangleIndicesItr())
				{
					FVector V0,V1,V2,Point,Normal;
					Mesh.GetTriVertices(T,V0,V1,V2);
					if (FMath::SegmentTriangleIntersection(Start,Finish,V0,V1,V2,Point,Normal)) { return true; }
				}
			}
			return false;
		};
		Bay.Cradle(N);
		for (double Y : {-.021,.001,.021})
		{
			for (double Z : {-.016,.001,.016})
			{
				TestFalse(TEXT("Drydock clear end to end"),Obstructed({-.14,Y,Z},{.14,Y,Z}));
			}
		}
		TestTrue(TEXT("Drydock overhead spine"),Obstructed({.002,.001,0},{.002,.001,.06}));
		for (auto* Part : {Bay.Hull,Bay.Cool,Bay.Warm}) { Part->Reset(); }
		Bay.Hangar(N);
		for (double Y : {-.015,.001,.015})
		{
			TestFalse(TEXT("Clear entry"),Obstructed({.05,Y,.002},{.006,Y,.002}));
			TestTrue(TEXT("Closed back wall"),Obstructed({.05,Y,.002},{-.01,Y,.002}));
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkServiceRoute, "Slonk.Vessel.Spacedock.Service",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FSlonkServiceRoute::RunTest(const FString&)
{
	using namespace SlonkDock;
	for (int P=0; P<Ports; ++P)
	{
		for (int Seed : {0,1,42,637,-12})
		{
			TestTrue(TEXT("One open berth per port"),OccupiedBerth(Seed,P,1)!=OccupiedBerth(Seed,P,-1));
		}
		for (int Side=0; Side<2; ++Side)
		{
			const int Index=2*P+Side;
			for (double D : {450000.,650000.})
			{
				for (int K=0; K<160; ++K)
				{
					const double Time=.25*K;
					const FTransform Pose=BeePose(Index,Time,D);
					const FVector Local=Bearing(P).UnrotateVector(Pose.GetLocation()/D);
					const FVector Ahead=(BeePose(Index,Time+.01,D).GetLocation()-Pose.GetLocation()).GetSafeNormal();
					TestTrue(TEXT("Tangent heading"),FVector::DotProduct(Ahead,Pose.GetRotation().GetForwardVector())>.999);
					const double Offset=Local.Y*(2*Side-1);
					TestTrue(TEXT("Clear of flight lane and dock ribs"),Offset>.041 && Offset<.049 &&
						Local.X>BerthX-.035 && Local.X<BerthX+.035 && FMath::Abs(Local.Z-Mid)<.013);
				}
			}
		}
	}
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkDockTraffic, "Slonk.Vessel.Spacedock.Traffic",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FSlonkDockTraffic::RunTest(const FString&)
{
	using namespace SlonkDock;
	for (int Side : {-1,1})
	{
		FLane Lane;
		Lane.Side=Side;
		Lane.Advance(9.,true,true);
		TestEqual(TEXT("Pilot blocks departure"),Lane.Clock,-1.);
		TestEqual(TEXT("Tunnel attached"),Lane.Extension(),1.);
		Lane.Advance(60.,false,false);
		Lane.Advance(60.,false,false);
		TestEqual(TEXT("Wait inside closed gate"),Lane.Clock,20.);
		TestTrue(TEXT("Aligned to depart"),Lane.Pose().GetLocation().Equals({TransferX,0,Mid}));
		Lane.Advance(60.,false,true);
		TestEqual(TEXT("Released berth"),Lane.ReservedSide(),0);
		Lane.Advance(60.,false,false);
		Lane.Advance(10.,true,true);
		TestEqual(TEXT("No inbound clearance while occupied"),Lane.Clock,44.);
		Lane.Advance(30.,false,false);
		TestEqual(TEXT("Wait outside closed gate"),Lane.Clock,46.);
		TestEqual(TEXT("Reserved opposite berth"),Lane.ReservedSide(),-Side);
		Lane.Advance(25.,false,true);
		TestTrue(TEXT("Moored at new berth"),Lane.Pose().GetLocation().Equals(Berth(-Side)));
		Lane.Advance(2.,false,true);
		TestTrue(TEXT("Dwell alongside"),Lane.Clock<0 && Lane.Extension()==1.);
		const FVector Turn=PilotTarget({.48,0,Mid},Side);
		const FVector Mouth=PilotTarget(Turn,Side);
		TestTrue(TEXT("Apron first"),Turn.Equals({TransferX,0,Mid}));
		TestTrue(TEXT("Cross outside cradle"),Mouth.Equals({TransferX,Side*BerthY,Mid}));
		TestTrue(TEXT("Enter assigned cradle"),PilotTarget(Mouth,Side).Equals(Berth(Side)));
	}

	for (double Dt : {.025,.12,.5})
	{
		FLane Lane;
		FGate Gate;
		int Crossings=0,Failures=0;
		double LastX=BerthX;
		for (double T=0; T<205.; T+=Dt)
		{
			Lane.Advance(Dt,false,Gate.Aperture>=1.);
			Gate.Step(Dt,Lane.OwnsChannel(),false);
			const FVector P=Lane.Pose().GetLocation();
			if ((P.X-LeafX)*(LastX-LeafX)<0.) { ++Crossings; }
			LastX=P.X;
			if (P.X>.35 && P.X<.50 && (Gate.Aperture<1. || FMath::Abs(P.Y)>.001)) { ++Failures; }
			if (P.X<.295 && FMath::Abs(FMath::Abs(P.Y)-BerthY)>.001) { ++Failures; }
			if (!Lane.Alongside() && Lane.Extension()>.001) { ++Failures; }
		}
		TestTrue(TEXT("Two complete trips"),Crossings>=4);
		TestEqual(TEXT("No early crossing, sideways entry or extended tube"),Failures,0);
	}
	return true;
}

#endif
