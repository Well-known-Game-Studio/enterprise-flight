// Spacedock geometry and door safety checks.
#include "Misc/AutomationTest.h"
#include "../Spacedock.h"
#include "../DockModules.h"
#include "../MeshPrims.h"
#include "../SpaceVessel.h"
#include "../StarshipPawn.h"
#include "Engine/World.h"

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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkDockHarbour, "Slonk.Vessel.Spacedock.Harbour",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FSlonkDockHarbour::RunTest(const FString&)
{
	using namespace SlonkDock;
	// The way in, the apron, both berths and the middle: all of it in the harbour, by every entrance; the open round it is not.
	for (int32 Port=0; Port<Ports; ++Port)
	{
		for (double X=.1; X<=1.2; X+=.05) { TestTrue(FString::Printf(TEXT("On the way in at %.2f"),X),InHarbour(LocalPoint(Port,1.,{X,0,Mid}))); }
		for (int Side : {-1,1})
		{
			TestTrue(TEXT("Berth"),InHarbour(LocalPoint(Port,1.,Berth(Side))));
			TestTrue(TEXT("Across the apron"),InHarbour(LocalPoint(Port,1.,{TransferX,Side*BerthY,Mid})));
		}
		TestFalse(TEXT("Far off"),InHarbour(LocalPoint(Port,1.,{1.4,0,Mid})));
		TestFalse(TEXT("Beside the lane"),InHarbour(LocalPoint(Port,1.,{.9,.3,Mid})));
		TestFalse(TEXT("Over the crown"),InHarbour(LocalPoint(Port,1.,{.2,0,Mid+.2})));
		TestFalse(TEXT("By the stem"),InHarbour(LocalPoint(Port,1.,{.2,0,-.2})));
		// Between two entrances: close over the crown's shoulder, and under its lip, is open space.
		const FRotator Off(0,60,0);
		TestFalse(TEXT("Over the shoulder"),InHarbour(LocalPoint(Port,1.,Off.RotateVector({.40,0,.50}))));
		TestFalse(TEXT("Under the lip"),InHarbour(LocalPoint(Port,1.,Off.RotateVector({.43,0,.36}))));
		TestTrue(TEXT("Inside the shoulder"),InHarbour(LocalPoint(Port,1.,Off.RotateVector({.38,0,.44}))));
	}

	// Wherever a ship is told to stand clear she is in the harbour, so the clock is held for her there.
	for (double X=.15; X<1.2; X+=.05) { for (double Y : {-.11,0.,.11}) { for (double Z : {-.06,0.,.06}) { if (InApproach({X,Y,Mid+Z}) || LiesOff({X,Y,Mid+Z})) { TestTrue(TEXT("Told to stand clear, in the harbour"),InHarbour({Bearing(0).RotateVector({X,Y,Mid+Z})})); } } } }

	// A ship in the lane, lying off, at the doors or on the apron, and a service vessel anywhere on her round but the turn outside:
	// the channel comes free without the ship doing a thing, and the vessel comes no nearer to her than she was, or than her berth is.
	for (double X : {1.05,.90,.60,.35})
	{
		for (double Start=.5; Start<70.; Start+=.5)
		{
			if (Start>=32. && Start<=44.) { continue; }
			FLane Lane;
			FGate Gate;
			Lane.Clock=Start;
			Gate.Aperture=1.;
			const FVector Ship(X,0,Mid);
			const double First=(Lane.Pose().GetLocation()-Ship).Size();
			double Nearest=First;
			int Freed=-1;
			for (int K=0; K<1200; ++K)
			{
				if (Lane.Meets(X)) { Lane.Yield(.1); }
				else { Lane.Advance(.1,!Lane.OwnsChannel(),Gate.Aperture>=1.); }
				Gate.Step(.1,true,false);
				// (Past the turn she is out of it, at the outer holding point.)
				if (Lane.Clock<32. || Lane.Clock>44.) { Nearest=FMath::Min(Nearest,(Lane.Pose().GetLocation()-Ship).Size()); }
				if (Freed<0 && !Lane.OwnsChannel()) { Freed=K; }
			}
			const FString What=FString::Printf(TEXT("ship at %.2f, vessel at %.1f s"),X,Start);
			// (All the way back from the holding point's side of the doors is 32 seconds, as it is out.)
			TestTrue(What+TEXT(": the channel comes free in the time she takes to go back"),Freed>=0 && Freed<=320);
			TestFalse(What+TEXT(": and stays free"),Lane.OwnsChannel());
			TestTrue(What+TEXT(": no nearer than she was"),Nearest>=FMath::Min(First,.08)-1e-3);
			// (One just berthed lies there 28 seconds first.)
			bool bAgain=false;
			const double Held=Lane.Clock;
			for (int K=0; K<300; ++K) { Lane.Advance(.1,false,true); bAgain|=Lane.Clock!=Held && Lane.InFlight(); }
			TestTrue(What+TEXT(": on her round again once the ship is gone"),bAgain);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkDockStation, "Slonk.Vessel.Spacedock.Station",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FSlonkDockStation::RunTest(const FString&)
{
	using namespace SlonkDock;
	// A station in a world, ticked, with a ship brought to it.
	UWorld* World=UWorld::CreateWorld(EWorldType::Game,false,TEXT("SlonkDockTest")); World->AddToRoot();
	auto* Station=World->SpawnActor<ASpaceStation>(FVector(3e6,-2e6,1e6),FRotator(0,25,0));
	Station->Seed=42;
	Station->SizeCm=450000.f;
	Station->Style=EStationStyle::Spacedock;
	Station->Rebuild();
	auto* Ship=World->SpawnActor<AStarshipPawn>(FVector(1e9,0,0),FRotator::ZeroRotator);
	const double D=Station->SizeCm;
	auto Put=[&](int Port,const FVector& Q) { Ship->SetActorLocation(Station->GetActorTransform().TransformPosition(LocalPoint(Port,D,Q))); };
	auto Pass=[&](double Seconds) { for (double T=0.; T<Seconds; T+=.1) { Station->Tick(.1f); } };
	auto Turned=[&](ASpaceStation* Which,double Seconds)
	{
		const FRotator Was=Which->GetActorRotation();
		for (double T=0.; T<Seconds; T+=.1) { Which->Tick(.1f); }
		return FMath::Abs(FRotator::NormalizeAxis(Which->GetActorRotation().Yaw-Was.Yaw));
	};

	// A station without gates turns. A Spacedock does while all its gates are shut, which its own traffic lets them be only when a ship
	// in one of the lanes keeps a vessel at home; and never about a ship off an entrance, at the doors or between the bays.
	auto* Plain=World->SpawnActor<ASpaceStation>(FVector(0,1e9,0),FRotator::ZeroRotator);
	Plain->Seed=42;
	Plain->SizeCm=60000.f;
	Plain->Style=EStationStyle::K7;
	Plain->Rebuild();
	TestTrue(TEXT("One without gates turns"),Turned(Plain,100.)>30.);
	for (int Port=0; Port<Ports; ++Port)
	{
		const FRotator Off(0,60,0);
		for (const FVector& Q : {FVector(1.22,0,Mid),FVector(1.1,0,Mid),FVector(.7,0,Mid),FVector(BerthX,BerthY,Mid),Off.RotateVector(FVector(.30,0,Mid))})
		{
			Put(Port,Q);
			TestEqual(FString::Printf(TEXT("Port %d: still for a ship at %.2f, %.2f"),Port,Q.X,Q.Y),Turned(Station,600.),0.);
		}
	}

	// Whatever the service vessel is about, a ship that comes to the doors is given a berth, and following the guidance brings her
	// alongside; and out again, when the bay is free for the next.
	for (int Port=0; Port<Ports; ++Port)
	{
		for (int K=0; K<8; ++K)
		{
			Put(Port,{1.6,0,Mid});
			Pass(13.*K+1.);
			const FString What=FString::Printf(TEXT("Port %d, after %d s"),Port,13*K+1);
			FVector Q(1.18,0,Mid);
			int32 Bay=0,Side=0;
			FVector Target;
			bool bAlongside=false;
			double Waited=0.;
			for (double T=0.; T<240. && !bAlongside; T+=.1)
			{
				Put(Port,Q);
				Station->Tick(.1f);
				Bay=Station->DockingGuidance(Ship,Side,Target,bAlongside);
				if (Bay<0) { Waited+=.1; continue; }
				const FVector Aim=Bay>0 ? Bearing(Port).UnrotateVector(Station->GetActorTransform().InverseTransformPosition(Target)/D) : FVector(.8,0,Mid);
				Q+=(Aim-Q).GetClampedToMaxSize(20000./D*.1);
			}
			TestTrue(What+TEXT(": alongside"),bAlongside);
			TestEqual(What+TEXT(": at the bay she came to"),Bay,Port+1);
			TestTrue(What+TEXT(": waited no longer than a vessel takes to go back"),Waited<33.);
			TestTrue(What+TEXT(": in a berth"),(Q-Berth(Side)).Size()<.006);
			for (double T=0.; T<240. && Q.X<1.25; T+=.1)
			{
				Put(Port,Q);
				Station->Tick(.1f);
				Bay=Station->DockingGuidance(Ship,Side,Target,bAlongside);
				FVector Aim(1.3,0,Mid);
				if (Q.X<TransferX-.005) { Aim={TransferX,Q.Y,Mid}; }
				else if (FMath::Abs(Q.Y)>.002) { Aim={TransferX,0,Mid}; }
				Q+=(Aim-Q).GetClampedToMaxSize(20000./D*.1);
			}
			TestTrue(What+TEXT(": out again"),Q.X>=1.25);
			Station->Tick(.1f);
			TestEqual(What+TEXT(": the bay is free"),Station->DockingGuidance(Ship,Side,Target,bAlongside),0);
		}
	}
	World->RemoveFromRoot(); World->DestroyWorld(false);
	return true;
}

#endif
