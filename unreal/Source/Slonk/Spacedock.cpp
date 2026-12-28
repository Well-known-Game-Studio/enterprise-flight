#include "Spacedock.h"
#include "DockModules.h"
#include "MeshPrims.h"

namespace SlonkDock
{
	using namespace SlonkMesh;

	void BuildCrown(UDynamicMesh* H, UDynamicMesh* G, UDynamicMesh* W, float D, int32 Seed)
	{
		TGuardValue<int32> Material(CurrentMaterialID(),0);
		// Two separate solids leave a real cavity between them. 96 segments put
		// the ends of each opening on the same vertices as the barrel panels.
		RevolveZ(H,FVector::ZeroVector,Scaled({{0,0},{.07,0},{.30,.12},{.47,.20},{.5,Deck},{.448,Deck},{.33,.203},{.21,.178},{0,.178}},D,D),96);
		RevolveZ(H,FVector::ZeroVector,Scaled({{0,.402},{.21,.402},{.328,.385},{.448,Roof},{.5,Roof},{.47,.37},{.35,.42},{.2,.46},{.08,.48},{0,.48}},D,D),96);
		CylinderZ(H,FVector(0,0,.177)*D,.21f*D,.226f*D,72);

		// Three curved outer walls. Omit 15 degrees at each entrance. The gap
		// behind the thin outer skin houses the two retracted leaves.
		for (int32 Port=0; Port<Ports; ++Port)
		{
			const FRotator Yaw = Bearing(Port);
			auto Place = [&](UDynamicMesh* M, FVector Pos, FVector Size, int32 Slot=0)
			{
				TGuardValue<int32> Use(CurrentMaterialID(), Slot);
				Box(M,Yaw.RotateVector(Pos*D),Size*D,Yaw);
			};
			auto Segment = [&](double Radius, double Degrees)
			{
				const FVector P = FRotator(0,Degrees,0).RotateVector(FVector(Radius*D,0,0));
				return FVector2D(P.X,P.Y);
			};
			TArray<FVector2D> ArcPoints;
			for (int32 J=0; J<=28; ++J) { ArcPoints.Add(Segment(.5,7.5+J*3.75)); }
			for (int32 J=28; J>=0; --J) { ArcPoints.Add(Segment(.494,7.5+J*3.75)); }
			Extrude(H,FVector(0,0,Mid)*D,Yaw.Vector(),Yaw.RotateVector(FVector::YAxisVector),ArcPoints,(Roof-Deck)*D);

			// Pair of recessed door tracks and guide lights on each jamb.
			for (int32 S : {-1,1})
			{
				Place(H,{.501,S*.067,Mid},{.022,.014,.076},1);
				Place(H,{.513,S*.068,Mid},{.005,.008,.072});
				Place(H,{.486,S*.062,Mid},{.022,.005,.06},1);
				for (int32 K=0; K<5; ++K)
				{
					Place(W,{.516,S*.068,Mid+(K-2)*.012},{.0012,.002,.004});
				}
			}
			for (int32 S : {-1,1})
			{
				Place(H,{.501,0,Mid+S*.0325},{.024,.122,.007},1);
				Place(H,{.514,0,Mid+S*.034},{.003,.115,.003});
				for (int32 J=-4; J<=4; ++J)
				{
					Place(G,{.516, J*.012,Mid+S*.034},{.001,.006,.0007});
				}
			}
			// The sill is only a short throat. Inside it the roof rises and
			// the lower shell falls away to form a common annular ship hall.
			const FModule Hall{H,G,W,D,FVector::ZeroVector,Yaw.Yaw};
			const int Berths=4+(int32(uint32(Seed)%3)+Port)%3;
			for (int S : {-1,1})
			{
				Place(H,{.471,S*.057,.263},{.05,.005,.006},1);
				Place(H,{.471,S*.057,.317},{.05,.005,.006},1);
				for (int K=0; K<5; ++K)
				{
					Place(G,{.45+K*.01,S*.054,.264},{.005,.001,.001});
				}
				const double X=.322;
				const double Y=S*.092;
				const double Z=Mid+S*.009;
				FModule{H,G,W,D,Yaw.RotateVector({X,Y,Z}),Yaw.Yaw}.Cradle(Berths);
				// Hanging berths have overhead support, no posts in the lane.
				for (int J : {-1,1})
				{
					const double T=X+J*.032;
					Hall.Brace({T,Y,Z+.032},{T,Y,.40},.006,0);
					Hall.Brace({T,Y,Z+.034},{T,Y+S*.047,.376},.004,2);
				}
				// Continuous traffic galleries with small lit bays below each dock.
				Place(H,{.328,S*.085,.241},{.172,.063,.007},1);
				Place(H,{.33,S*.055,.246},{.174,.007,.007});
				for (int J=0; J<14; ++J)
				{
					const double T=.252+.012*J;
					Place(W,{T,S*.0514,.246},{.008,.0006,.0012});
					Place(H,{T,S*.059,.226},{.004,.006,.029},2);
					if (J%3==0) { Hall.Brace({T,S*.055,.241},{T,S*.094,.19},.004); }
				}
				for (int J=0; J<4; ++J)
				{
					const double T=.262+.046*J;
					Place(H,{T,S*.144,.284},{.015,.02,.166},1);
					Place(H,{T,S*.133,.314},{.02,.011,.026});
					Place(W,{T,S*.127,.32},{.013,.001,.002});
				}
				// Recessed launch bays face the inbound lane across the cradle.
				Place(H,{.346,S*.149,.277},{.057,.009,.026});
				FModule{H,G,W,D,Yaw.RotateVector({.346,S*.145,.277}),Yaw.Yaw-S*90.,.87}.Hangar(Port);
				// Low beacons mark the boundary without a continuous floor.
				Hall.Brace({.248,S*.041,.217},{.442,S*.041,.255},.003);
				for (int K=0; K<10; ++K)
				{
					Place(G,{.255+.02*K,S*.041,.220+.00392*K},{.007,.0015,.0008});
				}
			}
			// Radial structure continues round the entire central tower.
			for (int K=-4; K<4; ++K)
			{
				const double Angle=Yaw.Yaw+15.*K;
				const FModule Rib{H,G,W,D,FVector::ZeroVector,Angle};
				Rib.Brace({.21,0,.402},{.328,0,.385},.006,1);
				Rib.Brace({.328,0,.385},{.448,0,.32},.006,1);
				Rib.Brace({.21,0,.178},{.33,0,.203},.005,1);
				Rib.Brace({.33,0,.203},{.448,0,.26},.005,1);
				for (int J=0; J<4; ++J)
				{
					const double R=.244+.025*J;
					Rib.Light({R,0,.398-(R-.21)*.144},{.009,.002,.002});
				}
				Rib.Part({.211,0,Mid},{.009,.009,.226},1);
				Rib.Part({.217,0,Mid},{.005,.014,.11},0);
				for (int J=-2; J<=2; ++J)
				{
					const double Z=Mid+.034*J;
					Rib.Part({.213,.027,Z},{.01,.042,.014},J==0?2:0);
					Rib.Light({.2184,.027,Z+.002},{.001,.029,.0014},J%2==0);
					Rib.Part({.217,.027,Z-.008},{.009,.044,.003},1);
				}
			}
			// Faceted control rotunda projects from the central core. Its
			// balconies overlook the lane, with feeder shafts at either side.
			const FVector Centre=Yaw.RotateVector({.219,0,Mid});
			RevolveZ(H,Centre*D,Scaled({{0,-.082},{.009,-.08},{.01,-.047},
				{.021,-.036},{.022,-.026},{.016,-.022},{.016,-.014},
				{.028,-.008},{.028,.008},{.019,.012},{.018,.024},
				{.023,.027},{.023,.035},{.013,.041},{.01,.083},{0,.083}},D,D),32);
			for (int J=-1; J<=1; ++J)
			{
				const double Z=Mid+.031*J;
				const double R=J==0?.028:.023;
				for (int S : {-1,1})
				{
					TGuardValue<int32> Slot(CurrentMaterialID(),S==1?0:2);
					CylinderZ(H,(Centre+FVector(0,0,Z-Mid+.005*S-.001))*D,(R+.003)*D,.002*D,32);
				}
				for (int B=-6; B<=6; ++B)
				{
					const FModule Pod{H,G,W,D,Centre,Yaw.Yaw+B*11.25};
					Pod.Part({R,0,Z-Mid},{.002,.0043,.007},1);
					Pod.Light({R+.0011,0,Z-Mid+.001},{.0004,.0034,.0012},J!=0);
					if (B%2==0) { Pod.Light({R+.0011,0,Z-Mid-.0015},{.0004,.002,.0006},true); }
				}
			}
			for (int S : {-1,1})
			{
				Place(H,{.22,.036*S,Mid},{.018,.01,.138},1);
				for (int J=-3; J<=3; ++J)
				{
					Place(H,{.23,.036*S,Mid+J*.018},{.004,.012,.012},0);
					Place(G,{.2322,.036*S,Mid+J*.018},{.0006,.001,.007});
				}
				Hall.Brace({.223,.036*S,Mid+.045},{.232,0,Mid+.032},.004,2);
				Hall.Brace({.223,.036*S,Mid-.045},{.232,0,Mid-.032},.004,2);
				Hall.Brace({.224,.036*S,Mid},{.235,0,Mid},.005,0);
			}
			// A count of luminous bars gives each port a distinct identifier.
			for (int32 J=0; J<=Port; ++J)
			{
				Place(W,{.514, (J-.5*Port)*.005,Mid+.030},{.002,.003,.0013});
			}
		}
		// Repeated shielded window banks, mechanical seams and tapered modules.
		for (int32 J=0; J<48; ++J)
		{
			const double Angle=J*7.5;
			const FRotator Rot(0,Angle,0);
			const FVector Out=Rot.Vector();
			if (J%16>=6 && J%16<=10) { continue; }
			CurrentMaterialID() = 1;
			Box(H,(Out*.5+FVector(0,0,Mid))*D,FVector(.004,.006,.049)*D,Rot);
			for (int32 Sign : {-1,1})
			{
				const double Z=Mid+Sign*.016;
				Box(H,(Out*.5002+FVector(0,0,Z))*D,FVector(.003,.041,.005)*D,Rot);
				CurrentMaterialID() = 0;
				Box(G,(Out*.5019+FVector(0,0,Z))*D,FVector(.0006,.031,.00055)*D,Rot);
				CurrentMaterialID() = 1;
			}
		}
		CurrentMaterialID() = 0;
		for (int32 K=0; K<24; ++K)
		{
			const FRotator R(0,K*15,0);
			Box(H,(R.Vector()*.382+FVector(0,0,.405))*D,FVector(.053,.021,.008)*D,FRotator(-22,K*15,0));
		}
	}

	void BuildLeaf(UDynamicMesh* H, float D)
	{
		TGuardValue<int32> Material(CurrentMaterialID(),1);
		Box(H,FVector::ZeroVector,FVector(.0038,HalfWidth,Roof-Deck-.0004)*D);
		CurrentMaterialID() = 0;
		for (int32 J=0; J<4; ++J)
		{
			for (int32 K=0; K<3; ++K)
			{
				const FVector P(.0021,(J-1.5)*.015,(K-1)*.019);
				Box(H,P*D,FVector(.001,.014,.0178)*D);
				Box(H,(P+FVector(.0006,0,.005))*D,FVector(.0004,.011,.001)*D);
				Box(H,FVector(-.0021,P.Y,P.Z)*D,FVector(.001,.013,.017)*D);
			}
		}
	}
}
