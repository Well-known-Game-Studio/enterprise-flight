#include "Spacedock.h"
#include "DockModules.h"
#include "MeshPrims.h"

namespace SlonkDock
{
	using namespace SlonkMesh;

	// Flush enamel number panels follow the upper course of the crown.
	// Viewed on approach, positive local Y is screen left.
	static void BayNumber(const FModule& Mouth,int Port)
	{
		const FRotator Pitch(-23.5,0,0);
		auto Mark=[&](double X,double Y,double L,double W,int Slot,double Rise)
		{
			const double R=.332+X;
			const double Z=.536-(R-.208)*.065/.1495;
			Mouth.Part({R,Y,Z+Rise},{L,W,.00038},Slot,Pitch);
		};
		Mark(0,0,.023,.035,1,.00046);
		Mark(0,0,.021,.033,3,.00098);
		// Seven segments, ordered clockwise from the top, then the centre.
		constexpr int Digits[]={0x3f,0x06,0x5b,0x4f};
		for (int Column=0; Column<2; ++Column)
		{
			const double Y=Column==0?.006:-.006;
			const int Mask=Digits[Column==0?0:Port+1];
			for (int J=0; J<7; ++J)
			{
				if (!(Mask & (1<<J))) { continue; }
				if (J%3==0)
				{
					Mark(J==0?-.006:J==3?.006:0.,Y,.0013,.008,1,.00146);
				}
				else
				{
					Mark(J==1||J==5?-.003:.003,Y+(J<3?-.0034:.0034),.0048,.0013,1,.00146);
				}
			}
		}
	}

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
			BayNumber(Mouth,I);
			for (int S : {-1,1})
			{
				// Stepped coaming outside the leaf pockets. Keep both lower rails
				// beyond the flight corridor as the aperture narrows toward the roof.
				Mouth.Brace({.354,S*.041,.472},{.459,S*.052,.430},.0038,3);
				Mouth.Brace({.352,S*.039,.469},{.457,S*.050,.427},.003,1);
				for (int K=0; K<6; ++K)
				{
					const double R=.364+.017*K;
					const double Y=S*(R*.105+.002);
					Mouth.Part({R,Y,.472-(R-.354)*.4},{.002,.006,.0028},0,FRotator(-21.8,0,0));
				}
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
		FRandomStream FinishPattern(Seed ^ 0x51ed);
		for (int I=0; I<120; ++I)
		{
			const double A=3.*I;
			const int Sector=I%40;
			const FModule Skin{H,G,W,D,FVector::ZeroVector,A};
			// Lay each course against its own conical segment. The five omitted
			// sectors span the gate opening and both pockets at the door line.
			const FRotator Pitch(-21.8,0,0);
			if (Sector<18 || Sector>22)
			{
				if (Sector==0 || Sector==1 || Sector==39 || Sector==10 || Sector==30)
				{
					Skin.Part({.405,0,.4522},{.017,.0205,.0016},1,Pitch);
					for (int J : {-1,1})
					{
						Skin.Blue({.405,J*.0047,.4532},{.003,.0086,.0006},Pitch.Pitch);
						Skin.Part({.405+J*.007,0,.4534-J*.0028},{.002,.0205,.0016},3,Pitch);
					}
				}
				else if (FinishPattern.FRand()<.65f)
				{
					const double R=.402+FinishPattern.FRandRange(-.004f,.004f);
					Skin.Part({R,0,.42925+(.4625-R)*.4},{.024,.019,.00065},3,Pitch);
				}
				Skin.Part({.434,0,.4405},{.0014,.022,.0008},1,Pitch);
				if (I%3==0) { Skin.Brace({.359,0,.4705},{.462,0,.4293},.00055); }
				for (int J=0; J<3; ++J)
				{
					const double R=.443+.005*J;
					const double Length=FinishPattern.RandRange(2,8)*.0024;
					Skin.Part({R,0,.4293+(.4625-R)*.4},{.002,Length,.00055},J==1?1:3,Pitch);
				}
			}
			else if (Sector==18 || Sector==22)
			{
				// Light the fixed jambs from the hull, outside the moving leaves.
				const FModule Guide{H,G,W,D,FVector::ZeroVector,A+(Sector==18?-1.3:1.3)};
				for (int J=0; J<9; ++J)
				{
					const double R=.37+J*.01;
					Guide.Part({R,0,.4297+(.4625-R)*.4},{.009,.003,.0016},1,Pitch);
					Guide.Blue({R,0,.4306+(.4625-R)*.4},{.005,.0017,.0006},Pitch.Pitch);
				}
			}
			const FRotator Upper(-23.5,0,0);
			if (I%3==0 && Sector!=20) { Skin.Brace({.21,0,.5354},{.357,0,.4715},.00055); }
			for (int J=0; J<5; ++J)
			{
				const int Pattern=FinishPattern.RandRange(0,16);
				if (Pattern<5 || (J==4 && FMath::Abs(Sector-20)<=1)) { continue; }
				const double R=.222+J*.028+FinishPattern.FRandRange(-.002f,.002f);
				const double Z=.53625-(R-.208)*.065/.1495;
				Skin.Part({R,0,Z},{.014+.0007*(Pattern%9),R*.047,.0008},3,Upper);
				if (Pattern%7==0)
				{
					Skin.Part({R+.003,0,Z-.00076},{.0014,R*.036,.0005},1,Upper);
				}
			}
			// Low service hatches around the antenna platform.
			if (I%2==0)
			{
				Skin.Part({.14,0,.5364},{.027,.012,.001},3);
				Skin.Part({.194,0,.5363},{.013,.017,.0008},3);
				if (I%6==0)
				{
					Skin.Part({.14,0,.537},{.006,.009,.0007},1);
					Skin.Blue({.14,0,.5375},{.001,.004,.0005});
				}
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
			// Radial access covers and paired service channels under the overhang.
			if (K%2==0)
			{
				Plate.Brace({.303,0,.391},{.464,0,.3936},.002,3);
				for (int Side : {-1,1})
				{
					Plate.Brace({.316,Side*.005,.392},{.445,Side*.005,.3938},.0013,1);
				}
				for (int B=0; B<3; ++B)
				{
					const double R=.33+.05*B;
					const double Z=.392+(R-.30)*.003/.19;
					Plate.Part({R,0,Z-.0016},{.013,.019,.0038},1);
					Plate.Part({R,0,Z-.004},{.009,.014,.0016},3);
					if ((K/2+B)%3==0) { Plate.Blue({R,0,Z-.005},{.002,.009,.0006}); }
				}
			}
			for (int J=0; J<4; ++J)
			{
				const double R=.159+J*.035;
				const double Z=.296+(R-.143)*.096/.157;
				Plate.Part({R,0,Z},{.003,R*.077,.002},1,FRotator(31,0,0));
				if ((K+J)%4!=0) { Plate.Blue({R,0,Z-.00135},{.001,R*.046,.0008},31.); }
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
				Dock.Cradle(4+(int(uint32(Seed)%2)+Port)%2);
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
				Dock.Part({0,Side*.039,0},{.048,.012,.016},1);
				Dock.Light({0,Side*.0328,.005},{.04,.0008,.001},true);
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
			TGuardValue<int32> Slot(CurrentMaterialID(),1);
			for (int Side : {-1,1})
			{
				Box(H,FVector(X,.016*Side,.00166-X/Slope)*D,FVector(.018,.001,.0005)*D,FRotator(Pitch,0,0));
			}
		}
	}
}

namespace SlonkDock
{
	double FLane::Extension() const
	{
		return 1.-FMath::SmoothStep(0.,2.,Clock)+FMath::SmoothStep(70.,72.,Clock);
	}

	void FLane::Advance(double Seconds,bool Blocked,bool Clear)
	{
		if (Seconds<=0.) { return; }
		// Stop at permission boundaries even across a long simulation tick.
		if (Clock<=0. && Blocked) { return; }
		if (Clock>=44. && Clock<70. && Blocked) { return; }
		if (Clock>0. && Clock<32. && Blocked) { return; }
		double Next=Clock+Seconds;
		if (Clock<=0.) { Next=FMath::Min(Next,2.); }
		if (!Clear && Clock<32.) { Next=FMath::Min(Next,FMath::Max(20.,Clock)); }
		if (Clock<32.) { Next=FMath::Min(Next,32.); }
		else if (Clock<44.) { Next=FMath::Min(Next,44.); }
		else if (Clock==44.)
		{
			Side=-Side;
			Next=FMath::Min(Next,46.);
		}
		if (Clock>=44. && !Clear) { Next=FMath::Min(Next,FMath::Max(46.,Clock)); }
		Clock=Next>=72. ? -28. : Next;
	}

	bool FLane::Meets(double X) const
	{
		if (Clock>0. && Clock<32.) { return X>Pose().GetLocation().X; }
		return Clock>44. && Clock<58. && X<Pose().GetLocation().X;
	}

	void FLane::Yield(double Seconds)
	{
		// The way she came, backwards. At the berth she stays a while, or she would be off again behind the other's stern.
		if (Clock>0. && Clock<32.) { Clock=Clock>Seconds ? Clock-Seconds : -8.; }
		else if (Clock>44. && Clock<58.) { Clock=FMath::Max(44.,Clock-Seconds); }
	}

	FTransform FLane::Pose() const
	{
		const auto Ease=[this](double A,double B){ return FMath::SmoothStep(A,B,Clock); };
		double X=BerthX,Y=Side*BerthY,Yaw=180.;
		if (Clock<20.)
		{
			X=FMath::Lerp(BerthX,TransferX,Ease(2,8));
			Y*=1.-Ease(8,14);
			Yaw=180.*(1.-Ease(14,20));
		}
		else if (Clock<32.)
		{
			X=FMath::Lerp(TransferX,.97,Ease(20,32));
			Y=0.; Yaw=0.;
		}
		else if (Clock<=44.)
		{
			const double Angle=PI*Ease(32,44);
			X=.97+.16*FMath::Sin(Angle);
			Y=.16*(1.-FMath::Cos(Angle));
			Yaw=FMath::RadiansToDegrees(Angle);
		}
		else if (Clock<58.)
		{
			// Blend back onto the approach axis well before the mouth.
			const double U=Ease(46,58);
			X=FMath::Lerp(.97,TransferX,U);
			const double V=FMath::Min(1.,U/.56);
			Y=.32*(1.-FMath::SmoothStep(0.,1.,V));
			Yaw+=FMath::RadiansToDegrees(FMath::Atan(.32*6.*V*(1.-V)/(.56*(.97-TransferX))));
		}
		else
		{
			Y*=Ease(58,64);
			X=FMath::Lerp(TransferX,BerthX,Ease(64,70));
		}
		return FTransform(FRotator(0,Yaw,0),FVector(X,Y,Mid));
	}

	FTransform BeePose(int Index,double Seconds,double Diameter)
	{
		const int Port=Index/2;
		const int Side=Index%2?1:-1;
		const FRotator Frame=Bearing(Port);
		// Patrol the lane-facing side of the gantry. The tangent determines
		// heading even at the ends of the ellipse. No component physics drift.
		const double T=Seconds*(.205+.015*Port)+Index*1.71;
		const double C=FMath::Cos(T),S=FMath::Sin(T);
		const FVector P(BerthX+.034*C,Side*(.045+.003*S),Mid+.012*S);
		const FVector V(-.034*S,Side*.003*C,.012*C);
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
