#include "Spacedock.h"
#include "MeshPrims.h"

namespace SlonkDock
{
	using namespace SlonkMesh;

	void BuildCrown(UDynamicMesh* H, UDynamicMesh* G, UDynamicMesh* W, float D)
	{
		TGuardValue<int32> Material(CurrentMaterialID(),0);
		// Two separate solids leave a real cavity between them. 96 segments put
		// the ends of each opening on the same vertices as the barrel panels.
		RevolveZ(H,FVector::ZeroVector,Scaled({{0,0},{.07,0},{.30,.12},{.47,.20},{.5,Deck},{0,Deck}},D,D),96);
		RevolveZ(H,FVector::ZeroVector,Scaled({{0,Roof},{.5,Roof},{.47,.37},{.35,.42},{.2,.46},{.08,.48},{0,.48}},D,D),96);
		CylinderZ(H,FVector(0,0,Deck)*D,.21f*D,(Roof-Deck)*D,64);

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
				// Rails and light strips continue into the bay. The first 0.14 D
				// inside the doors is clear of berths and loading arms.
				Place(H,{.393,S*.065,Deck+.002},{.148,.006,.004},1);
				for (int32 K=0; K<10; ++K)
				{
					Place(G,{.462-K*.016,S*.065,Deck+.0043},{.007,.001,.0008});
					Place(G,{.462-K*.016,S*.065,Roof-.0006},{.007,.001,.0014});
				}
				// Service gantries at the inner end of the flight lane.
				for (int32 K=0; K<4; ++K)
				{
					const double X=.265+.019*K;
					Place(H,{X,S*.106,Mid},{.008,.007,.062},1);
					Place(H,{X,S*.093,Mid+.012},{.009,.033,.006});
					Place(W,{X,S*.076,Mid+.012},{.004,.001,.003});
				}
				Place(H,{.293,S*.105,Mid-.01},{.084,.019,.012});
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
			// Keep service decks outside the clear rectangle. Short centre
			// marks and paired cross ties show range even when the bay is empty.
			for (int32 K=0; K<11; ++K)
			{
				const double X=.449-K*.018;
				Place(H,{X,0,Deck+.0002},{.013,.003,.0005},1);
				Place(G,{X,0,Deck+.00055},{.007,.0005,.0003});
				for (int32 S : {-1,1})
				{
					Place(H,{X,S*.047,Deck+.00024},{.001,.028,.0006},1);
					Place(H,{X,S*.039,Roof-.001},{.003,.050,.0025},1);
					Place(G,{X,S*.031,Roof-.0024},{.001,.013,.0005});
					if (K%2 == 0)
					{
						Place(H,{X,S*.061,Mid},{.005,.004,.059},1);
						Place(H,{X,S*.057,Mid+.017},{.006,.006,.016});
						Place(W,{X,S*.0538,Mid+.017},{.003,.0006,.004});
					}
				}
			}
			for (int32 S : {-1,1})
			{
				Place(H,{.344,S*.071,Mid-.015},{.206,.019,.008},1);
				for (int32 K=0; K<36; ++K)
				{
					const double X=.441-K*.0055;
					Place(H,{X,S*.061,Mid-.015},{.005,.002,.005});
					Place(W,{X,S*.0599,Mid-.014},{.003,.0005,.0008});
				}
				Place(H,{.224,0,Mid+S*.021},{.006,.122,.004});
				for (int32 J=-9; J<=9; ++J)
				{
					Place(G,{.2272,J*.006,Mid+S*.021},{.0006,.004,.00055});
				}
			}
			// A count of luminous bars gives each port a distinct identifier.
			for (int32 J=0; J<=Port; ++J)
			{
				Place(W,{.514, (J-.5*Port)*.005,Mid+.030},{.002,.003,.0013});
			}
			Place(H,{.213,0,Mid},{.013,.126,.05},1);
			for (int32 K=-3; K<=3; ++K)
			{
				Place(H,{.221,K*.016,Mid},{.004,.012,.036});
				Place(W,{.2231,K*.016,Mid+.007},{.0006,.008,.001});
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
				Box(H,FVector(.0021,(J-1.5)*.015,(K-1)*.019)*D,FVector(.001,.014,.0178)*D);
			}
		}
	}
}
