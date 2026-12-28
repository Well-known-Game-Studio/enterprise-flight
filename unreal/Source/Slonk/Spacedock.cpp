#include "Spacedock.h"
#include "DockModules.h"
#include "MeshPrims.h"

namespace SlonkDock
{
	using namespace SlonkMesh;

	void BuildCrown(UDynamicMesh* H, UDynamicMesh* G, UDynamicMesh* W, float D, int32 Seed)
	{
		TGuardValue<int32> Material(CurrentMaterialID(),0);
		// The entrance is set into the inclined upper surface. The profile
		// remains continuous under the doors, including the knife edge.
		RevolveZ(H,FVector::ZeroVector,Scaled({{0,.296},{.143,.296},{.20,.329},
			{.30,.392},{.49,.395},{.5,.398},{.499,.405},{.487,.427},
			{.4625,Deck},{.436,.421},{.31,.404},{.218,.36},{.10,.332},{0,.332}},D,D),120);
		RevolveZ(H,FVector::ZeroVector,Scaled({{0,.516},{.15,.514},{.25,.496},{.343,.469},
			{.3575,Roof},{.208,.536},{.125,.536},{0,.536}},D,D),120);
		// The visible rim is divided into three sectors. A one-sided angular
		// reveal at the ends of each sector holds a pair of sliding panels.
		for (int I=0; I<Ports; ++I)
		{
			const double A=Bearing(I).Yaw;
			FGeometryScriptRevolveOptions Opt;
			Opt.RevolveDegrees=108;
			Opt.DegreeOffset=A+6;
			auto Sector=Scaled({{.4625,Deck},{.3575,Roof},{.343,.469},{.436,.421}},D,D);
			EnsureCCW(Sector);
			PF::AppendRevolvePolygon(H,Opts(),FTransform::Identity,Sector,Opt,0.f,36);
			const FModule Mouth{H,G,W,D,FVector::ZeroVector,A};
			for (int S : {-1,1})
			{
				Mouth.Brace({.355,S*.037,.471},{.46,S*.048,.429},.004);
				Mouth.Brace({.349,S*.037,.465},{.444,S*.043,.427},.007);
				Mouth.Brace({.342,S*.037,.462},{.428,S*.043,.427},.006,0);
				Mouth.Part({.355,0,.471+S*.001},{.004,.076,.0016},1);
				for (int J=0; J<8; ++J)
				{
					const double Z=.432+.0048*J;
					Mouth.Light({.411-Slope*(Z-Mid),S*(.048-.0014*J),Z},{.002,.001,.001},true);
				}
			}
			Mouth.Part({.46,0,.429},{.007,.097,.002},1);
			Mouth.Part({.371,0,.421},{.134,.068,.003},1,FRotator(7,0,0));
			for (int J=-3; J<=3; ++J)
			{
				Mouth.Light({.46,J*.011,.4301},{.003,.006,.0004});
			}
			for (int Side : {-1,1})
			{
				for (int J=0; J<9; ++J)
				{
					Mouth.Light({.43-J*.014,Side*.03,.430-.00172*J},{.006,.001,.0008});
				}
			}
		}
		// Sparse inset lamps and flush grilles along shallow circumferential
		// scoring. Match their pitch to the cone rather than the world axes.
		for (int I=0; I<120; ++I)
		{
			const double A=3.*I;
			const int Sector=I%40;
			const FModule Skin{H,G,W,D,FVector::ZeroVector,A};
			if (Sector==0 || Sector==1 || Sector==39)
			{
				Skin.Part({.405,0,.452},{.016,.019,.0012},1,FRotator(-21.8,0,0));
				Skin.Light({.405,0,.4527},{.002,.016,.0006});
			}
			if (Sector<18 || Sector>22)
			{
				Skin.Part({.434,0,.4405},{.0014,.022,.0008},1,FRotator(-21.8,0,0));
				if (I%3==0) { Skin.Brace({.359,0,.4705},{.462,0,.4293},.00055); }
			}
			if (I%3==0)
			{
				Skin.Brace({.21,0,.5354},{.357,0,.4715},.00055);
				Skin.Part({.297,0,.498},{.011,.008,.001},I%2?1:2,FRotator(-23.5,0,0));
			}
			if (I%2==0) { Skin.Light({.49,0,.395},{.004,.008,.0012}); }
		}
		for (const FVector2D P : {FVector2D(.207,.536),FVector2D(.294,.499),
			FVector2D(.347,.4758),FVector2D(.488,.424),FVector2D(.499,.402)})
		{
			TGuardValue<int32> Slot(CurrentMaterialID(),1);
			TorusZ(H,FVector(0,0,P.Y)*D,P.X*D,.0007*D,120,5);
		}

		// Shallow blue-lit balconies under the lip sit on the underside
		// cone. The gantry floor above them remains a separate solid.
		for (int K=0; K<72; ++K)
		{
			const FModule Plate{H,G,W,D,FVector::ZeroVector,5.*K};
			for (int J=0; J<4; ++J)
			{
				const double R=.159+J*.035;
				const double Z=.296+(R-.143)*.096/.157;
				Plate.Part({R,0,Z},{.003,R*.077,.002},1,FRotator(31,0,0));
				if ((K+J)%4!=0) { Plate.Light({R,0,Z-.0012},{.001,R*.046,.0007}); }
			}
		}

		// The central drum steps back between continuous observation decks.
		CylinderZ(H,FVector(0,0,.33)*D,.095*D,.188*D,80);
		for (int Level=0; Level<6; ++Level)
		{
			const double Z=.365+Level*.025;
			const double R=Level==3?.128:.113+.004*(Level%2);
			RevolveZ(H,FVector(0,0,Z)*D,Scaled({{.094,-.011},{R-.004,-.006},{R,-.005},
				{R,.006},{R-.006,.008},{.094,.011}},D,D),96);
			TGuardValue<int32> Slot(CurrentMaterialID(),1);
			TorusZ(H,FVector(0,0,Z-.005)*D,R*D,.0014*D,96,6);
			for (int J=0; J<72; ++J)
			{
				const FModule Glass{H,G,W,D,FVector::ZeroVector,J*5.};
				Glass.Part({R,0,Z},{.0016,.0091,.0056},1);
				Glass.Light({R+.0009,0,Z+.0007},{.00045,J%4?.007:.004,.0013},(J+Level)%4!=0);
				if (J%6==0)
					{
						Glass.Part({R,0,Z+.002},{.006,.002,.014},0);
						Glass.Brace({R,0,Z-.005},{R-.014,0,Z-.015},.0018,2);
					}
					if (J%3==0)
					{
						Glass.Part({R,-.003,Z+.0046},{.003,.004,.0015},2);
						Glass.Light({R+.001,-.003,Z-.0014},{.0004,.002,.00045});
					}
			}
		}
		for (int I=0; I<36; ++I)
		{
			const FModule Rib{H,G,W,D,FVector::ZeroVector,I*10.};
			Rib.Brace({.105,0,.513},{.25,0,.495},.002);
			Rib.Brace({.25,0,.495},{.337,0,.469},.002);
			Rib.Brace({.11,0,.332},{.218,0,.36},.003);
			Rib.Brace({.218,0,.36},{.31,0,.404},.003);
			for (int J=0; J<5; ++J)
			{
				Rib.Light({.152+.02*J,0,.505-.0025*J},{.009,.0016,.001});
			}
		}
		for (int Port=0; Port<Ports; ++Port)
		{
			const FRotator Yaw=Bearing(Port);
			for (int Side : {-1,1})
			{
				const FVector B=Berth(Side);
				const FModule Dock{H,G,W,D,Yaw.RotateVector(B),Yaw.Yaw};
				Dock.Cradle(4+(int(uint32(Seed)%3)+Port)%3);
				for (int J : {-1,1})
				{
					Dock.Brace({J*.03,0,.032},{J*.03,0,J<0?.051:.039},.004,0);
					Dock.Brace({J*.03,Side*.03,-.017},{J*.03,Side*.049,-.074},.004,1);
				}
				Dock.Part({0,Side*.043,-.01},{.115,.017,.011},1);
				for (int J=-5; J<=5; ++J)
				{
					Dock.Light({J*.01,Side*.0344,-.008},{.007,.0006,.001},true);
				}
				if (OccupiedBerth(Seed,Port,Side))
				{
					// Telescoping side access tunnel to the saucer's outer edge.
					const double Size=FMath::Min(.06,24300./D);
					FRandomStream ShipStream(Seed ^ (Port+37));
					const double X=.21*Size;
					const double Tip=.29*ShipStream.FRandRange(.95f,1.05f)*Size;
					Dock.Part({X,Side*.039,0},{.01,.012,.016},1);
					Dock.Part({X,Side*.031,0},{.006,.012,.005});
					Dock.Part({X,Side*(.026+Tip)*.5,0},{.004,.026-Tip,.0035},2);
					Dock.Part({X,Side*Tip,0},{.005,.002,.004},1);
					for (int J=0; J<4; ++J)
					{
						Dock.Part({X,Side*FMath::Lerp(Tip,.026,.2*(J+1)),0},{.0046,.0006,.004});
					}
					Dock.Light({X,Side*.03,.0026},{.001,.007,.0004},true);
				}
			}
		}
	}

	void BuildLeaf(UDynamicMesh* H,float D)
	{
		TGuardValue<int32> Material(CurrentMaterialID(),1);
		const double Pitch=-FMath::RadiansToDegrees(FMath::Atan(1./Slope));
		const double Length=(Roof-Deck)*FMath::Sqrt(1.+Slope*Slope);
		Box(H,FVector::ZeroVector,FVector(Length,HalfWidth,.002)*D,FRotator(Pitch,0,0));
		CurrentMaterialID()=0;
		for (int J=-2; J<=2; ++J)
		{
			const double X=J*.0205;
			Box(H,FVector(X,0,.001-X/Slope)*D,FVector(.021,.039,.001)*D,FRotator(Pitch,0,0));
		}
	}
}

namespace SlonkDock
{
	FTransform BeePose(int Index,double Seconds,double Diameter)
	{
		const int Port=Index/2;
		const int Side=Index%2?1:-1;
		const FRotator Frame=Bearing(Port);
		// Patrol the lane-facing side of the gantry. The tangent determines
		// heading even at the ends of the ellipse. No component physics drift.
		const double T=Seconds*(.205+.015*Port)+Index*1.71;
		const double C=FMath::Cos(T),S=FMath::Sin(T);
		const FVector P(BerthX+.041*C,Side*(.045+.003*S),Mid+.012*S);
		const FVector V(-.041*S,Side*.003*C,.012*C);
		return FTransform(Frame.RotateVector(V).Rotation(),Frame.RotateVector(P*Diameter));
	}

	void BuildBee(UDynamicMesh* Mesh)
	{
		TGuardValue<int32> Slot(CurrentMaterialID(),0);
		// Centimetres. Keep the tug the same size at every starbase.
		Box(Mesh,{0,0,0},{390,242,174});
		Box(Mesh,{-138,0,58},{138,260,158});
		CurrentMaterialID()=1;
		Box(Mesh,{115,0,50},{180,221,144},FRotator(-13,0,0));
		for (int S : {-1,1})
		{
			CurrentMaterialID()=0;
			Box(Mesh,{-10,139.*S,-33},{345,72,105});
			Box(Mesh,{180,109.*S,-86},{163,25,27});
			CurrentMaterialID()=1;
			CylinderX(Mesh,{-211,139.*S,-32},37,57,10);
			CurrentMaterialID()=2;
			Box(Mesh,{178,139.*S,-31},{32,42,17});
			CylinderX(Mesh,{-215,139.*S,-32},21,7,10);
		}
		CurrentMaterialID()=3;
		Box(Mesh,{-102,0,147},{28,51,24});
	}
}
