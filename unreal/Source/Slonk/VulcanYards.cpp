#include "VulcanYards.h"
#include "MeshPrims.h"
#include "DynamicMesh/DynamicMeshAttributeSet.h"

namespace SlonkVulcanYards
{
	FCopperFinish FinishFor(int32 Seed)
	{
		// Use an independent draw so a finish change never moves architectural elements.
		const float Age=float(FRandomStream(int32(uint32(Seed)*5u)).FRand());
		return {FMath::Lerp(FLinearColor(.72f,.30f,.125f),FLinearColor(.315f,.063f,.05f),Age),
			FMath::Lerp(FLinearColor(.93f,.59f,.255f),FLinearColor(.67f,.268f,.112f),Age),
			FMath::Lerp(FLinearColor(.36f,.105f,.047f),FLinearColor(.15f,.037f,.034f),Age),
			.29f+.23f*Age};
	}

	namespace
	{
		using namespace SlonkMesh;
		enum EFinish { Ember=-2, Amber=-1, Copper, Obsidian, Gold, Oxide, Ivory };
		const FVector X=FVector::ForwardVector, Z=FVector::UpVector;

		// Dimensions are in station diameters. All three approaches run down +X toward the origin.
		struct FSite
		{
			UDynamicMesh *Hull,*Red,*Windows;
			double D;
			FRandomStream Stream;
			bool Extended;

			UDynamicMesh* Part(int Slot) const { return Slot==Ember ? Red : Slot==Amber ? Windows : Hull; }

			void Turn(FVector P,FVector Axis,int Slot,TArray<FVector2D> Profile,int Steps=72)
			{
				for(auto& Point:Profile) { Point*=D; }
				UDynamicMesh* Target=Part(Slot);
				const int Material=FMath::Max(0,Slot);
				TGuardValue<int32> Use(CurrentMaterialID(),Material);
				const int First=Target->GetMeshRef().MaxTriangleID();
				Revolve(Target,FTransform(FRotationMatrix::MakeFromZ(Axis).ToQuat(),P*D),MoveTemp(Profile),Steps);
				// UE 5.8 can discard the selected slot on revolved faces.
				auto& Mesh=Target->GetMeshRef();
				Mesh.EnableAttributes();
				Mesh.Attributes()->EnableMaterialID();
				for(int I=First;I<Mesh.MaxTriangleID();++I) { Mesh.Attributes()->GetMaterialID()->SetValue(I,Material); }
			}
			void Line(FVector A,FVector B,double Width,int Slot)
			{
				TGuardValue<int32> Use(CurrentMaterialID(),FMath::Max(0,Slot));
				Box(Part(Slot),(A+B)*(.5*D),FVector((B-A).Size(),Width,Width)*D,(B-A).Rotation());
			}
			// A tapered curved spar with a continuous spine.
			void Arch(FVector A,FVector Bend,FVector B,double Width,int Slot)
			{
				TGuardValue<int32> Use(CurrentMaterialID(),Slot);
				TArray<FTransform> Path;
				const FVector Normal=FVector::CrossProduct(Bend-A,B-Bend).GetSafeNormal();
				for(int I=0;I<=16;++I)
				{
					const double T=I/16.;
					const FVector L=FMath::Lerp(A,Bend,T),R=FMath::Lerp(Bend,B,T);
					const double Radius=D*Width*(1.-.55*T);
					Path.Emplace(FRotationMatrix::MakeFromXY(R-L,Normal).ToQuat(),FMath::Lerp(L,R,T)*D,FVector(1.,Radius,Radius*.5));
				}
				PF::AppendSweepPolygon(Hull,Opts(),FTransform::Identity,{{-1,0},{-.55,-.88},{.3,-1},{1,0},{.55,.88},{-.3,1}},Path);
			}
			// Red light is recessed between two lips. The windows follow the outer circumference.
			void Ring(FVector P,FVector Axis,double R,double W,double Depth,int Count)
			{
				Turn(P,Axis,Copper,{{R-W*.75,-Depth},{R,-Depth},{R+W,-Depth*.27},{R+W,Depth*.27},
					{R,Depth},{R-W*.75,Depth},{R-W,Depth*.62},{R-W,-Depth*.62}},96);
				Turn(P,Axis,Obsidian,{{R+.95*W,-Depth*.24},{R+1.03*W,-Depth*.21},{R+1.03*W,Depth*.21},{R+.95*W,Depth*.24}},96);
				for(double S:{-1.,1.})
				{
					const FVector Edge=P+Axis*(Depth*S);
					Turn(Edge,Axis,Gold,{{R-W*.67,-.003},{R-W*.21,-.003},{R-W*.21,.003},{R-W*.67,.003}},96);
					Turn(Edge,Axis,Ember,{{R-W*.87,-.001},{R-W*.73,-.001},{R-W*.73,.001},{R-W*.87,.001}},96);
				}
				const auto Basis=FRotationMatrix::MakeFromZ(Axis);
				for(int I=0;I<Count;++I)
				{
					const double A=2.*PI*I/Count;
					const FVector Out=Basis.TransformVector({FMath::Cos(A),FMath::Sin(A),0});
					const FVector Tangent=FVector::CrossProduct(Axis,Out);
					const FVector C=P+Out*(R+1.035*W);
					if(R>.19 && I%4==0)
					{
						for(double S:{-1.,1.})
						{
							const FVector Rim=P+Out*(R-.46*W)+Axis*(Depth+.003)*S;
							Line(Rim-Out*(.19*W),Rim+Out*(.19*W),.006,I%8?Oxide:Ivory);
							Line(C+Axis*(S*Depth*.29),P+Out*R+Axis*(S*Depth),.004,Oxide);
						}
					}
					if(I%6==0) { Line(C-Axis*(Depth*.39),C+Axis*(Depth*.39),.009,Gold); }
					else { Line(C-Tangent*(R*.015),C+Tangent*(R*.015),.0027,Amber); }
				}
			}
			// Relief cut from a local outline, centred on the given plane.
			void Plate(FVector P,FVector U,FVector V,TArray<FVector2D> Outline,double Thickness,int Slot)
			{
				TGuardValue<int32> Use(CurrentMaterialID(),Slot);
				for(auto& Point:Outline) { Point*=D; }
				Extrude(Hull,P*D,U,V,MoveTemp(Outline),float(Thickness*D));
			}
			// Decorative station identifiers derived from the cruiser cartouches.
			void Inscription(FVector P,int Code)
			{
				const FVector Y=FVector::RightVector;
				Plate(P,Y,Z,{{-.009,-.027},{0,-.039},{.009,-.027},{.009,.027},{0,.039},{-.009,.027}},.012,Gold);
				Plate(P+X*.006,Y,Z,{{-.007,-.026},{0,-.034},{.007,-.026},{.007,.026},{0,.034},{-.007,.026}},.002,Obsidian);
				const FVector Face=P+X*.0074;
				Line(Face-Z*.028,Face+Z*.028,.0013,Ivory);
				for(int I=0;I<4;++I)
				{
					const FVector Base=Face+Z*(.021-.014*I);
					const FVector Side=Y*((Code&(1<<I))?.0046:-.0046);
					Line(Base+Z*.004,Base+Side,.0015,Ivory);
					Line(Base+Side,Base-Z*.004,.0014,Gold);
					Turn(Base-Side*.68+X*.0006,X,Amber,{{0,-.001},{.00135,-.001},{.00135,.001},{0,.001}},12);
				}
			}
			void Port(double Front,int Blades)
			{
				const FVector P=X*Front;
				Turn(P,X,Oxide,{{0,-.151},{.078,-.141},{.092,-.071},{.078,-.009},{.062,0},{0,0}});
				Turn(P,X,Obsidian,{{0,-.003},{.064,-.003},{.061,.004},{0,.004}});
				Ring(P,X,.073,.009,.014,48);
				const FVector Y=FVector::RightVector;
				for(double S:{-1.,1.})
				{
					Inscription(P+X*.016+Y*(S*.072),Blades+(S>0?2:1));
					for(int J=-1;J<=1;++J)
					{
						const FVector Guide=P+X*.017+Z*(.063*S)+Y*(J*.012);
						Line(Guide-X*.008,Guide+X*.012,.006,Gold);
						Line(Guide+X*.012,Guide+X*.014,.004,Amber);
					}
				}
				if(Blades==0)
				{
					// Split foundry doors with a stepped centre seam and armored lintel.
					for(double S:{-1.,1.})
					{
						Plate(P+X*.008,Y*S,Z,{{.002,-.051},{.031,-.051},{.051,-.026},{.051,.026},{.031,.051},{.002,.051}},.009,Oxide);
						for(int I=-3;I<=3;++I)
						{
							const FVector Root=P+X*.013+Z*(I*.013)+Y*(S*.005);
							Line(Root,Root+Y*(S*(.043-.004*FMath::Abs(I))),.003,Copper);
						}
						Line(P+X*.014+Y*(.005*S)-Z*.043,P+X*.014+Y*(.005*S)+Z*.043,.002,Amber);
						Line(P+Z*(.05*S)+X*.014-Y*.03,P+Z*(.05*S)+X*.014+Y*.03,.009,Gold);
					}
					return;
				}
				for(int I=0;I<Blades;++I)
				{
					const double A=I*2.*PI/Blades;
					const FVector Out=Y*FMath::Sin(A)+Z*FMath::Cos(A);
					const FVector Side=FVector::CrossProduct(X,Out);
					const double Ratio=FMath::Tan(PI/Blades)*.91;
					Plate(P+X*.007,Out,Side,{{.015,-.012*Ratio},{.055,-.055*Ratio},{.055,.055*Ratio},
						{.029,.027*Ratio},{.015,.009*Ratio}},.005,I%2?Oxide:Copper);
					Line(P+X*.010+Out*.023,P+X*.010+Out*.052+Side*(.03*Ratio),.0017,Gold);
				}
				if(Blades==8)
				{
					// Public entrance framed by a double pointed arch.
					for(double S:{-1.,1.})
					{
						Arch(P+X*.017+Y*(S*.056)-Z*.024,P+X*.047+Y*(S*.061)+Z*.042,P+X*.026+Z*.083,.011,Ivory);
					}
				}
				else { Ring(P+X*.013,X,.032,.004,.005,24); }
				Turn(P+X*.012,X,Gold,{{0,-.009},{.019,-.009},{.017,.003},{0,.003}},32);
				Turn(P+X*.015,X,Obsidian,{{0,-.001},{.014,-.001},{.012,.002},{0,.002}},32);
				Turn(P+X*.017,X,Ember,{{0,-.001},{.007,-.001},{.005,.002},{0,.002}},32);
			}
			void Gantry(FVector Base,FVector Out,double S)
			{
				const FVector Side=FVector::CrossProduct(X,Out);
				const FVector Elbow=Base-Out*.041+X*(.039*S);
				const FVector Head=Elbow-Out*.039-X*(.017*S);
				Line(Base,Elbow,.023,Oxide);
				Line(Elbow,Head,.014,Gold);
				Line(Base-X*(.023*S),Head,.006,Obsidian);
				Line(Base-X*(.023*S),FMath::Lerp(Base-X*(.023*S),Head,.57),.011,Copper);
				Turn(Elbow,Side,Obsidian,{{0,-.021},{.013,-.021},{.018,-.012},{.018,.012},{.013,.021},{0,.021}},24);
				for(double Sign:{-1.,1.})
				{
					Turn(Elbow+Side*(Sign*.021),Side,Gold,{{0,-.002},{.009,-.002},{.009,.002},{0,.002}},16);
					const FVector Jaw=Head+Side*(Sign*.018);
					Line(Head,Jaw,.012,Oxide);
					Line(Jaw-X*.015,Jaw+X*.015,.008,Gold);
					Line(Jaw-Out*.004-X*.011,Jaw-Out*.004+X*.011,.003,Amber);
				}
			}
			void Consulate()
			{
				const double R=Stream.FRandRange(.362f,.423f);
				const int Count=Extended?6:3;
				Turn(FVector::ZeroVector,Z,Copper,{{0,-.27},{.027,-.219},{.062,-.09},{.098,.03},{.136,.117},{.109,.179},{.045,.231},{0,.248}});
				Ring(Z*.133,Z,R,.045,.047,132);
				if(Extended) { Ring(-Z*.147,Z,R*.72,.027,.026,96); }
				for(int I=0;I<Count;++I)
				{
					const double A=2.*PI*(I+.5)/Count;
					const FVector Out(FMath::Cos(A),FMath::Sin(A),0);
					Arch(Z*.114,Z*.25+Out*(R*.69),Z*.127+Out*R,.042,Gold);
					if(Extended) { Arch(-Z*.092,-Z*.21+Out*.175,Out*(R*.72)-Z*.147,.025,Oxide); }
					const FVector Base=Out*R+Z*.129;
					Turn(Base,Z,Oxide,{{0,-.094},{.035,-.055},{.061,0},{.045,.051},{.019,.09},{0,.109}},36);
					Ring(Base+Z*.043,Z,.048,.007,.009,30);
					Ring(Base+Z*.071,Z,.035,.006,.006,24);
					Turn(Base+Z*.082,Z,Gold,{{0,-.006},{.031,-.006},{.017,.016},{.006,.021},{0,.06}},32);
					for(int J=0;J<8;++J)
					{
						const double Angle=J*PI*.25;
						const FVector Rib(FMath::Cos(Angle),FMath::Sin(Angle),0);
						Arch(Base+Rib*.046+Z*.047,Base+Rib*.038+Z*.086,Base+Rib*.006+Z*.101,.004,Ivory);
					}
				}
				for(int I=0;I<3;++I) { Ring(Z*(.112+.042*I),Z,.149-.026*I,.012,.014,60); }
				Turn(Z*.231,Z,Gold,{{0,-.012},{.07,-.012},{.055,.011},{.022,.024},{.009,.07},{0,.089}},48);
				Ring(Z*.238,Z,.059,.007,.006,48);
				Port(.155,8);
			}
			void Shipyard()
			{
				const int Count=Extended?4:2;
				const double R=Stream.FRandRange(.209f,.256f);
				for(int I=0;I<Count;++I)
				{
					const double T=double(I)/(Count-1);
					Ring(X*(-.245+.519*T),X,R,.032,I==0?.074:.045,96);
				}
				for(int I=0;I<3;++I)
				{
					const double A=2.*PI*I/3.;
					const FVector Out(0,FMath::Sin(A),FMath::Cos(A));
					const FVector Root=Out*R;
					Arch(-X*.363,Out*R-X*.423,Root-X*.239,.052,Oxide);
					Arch(Root-X*.264,Root+Out*.11,Root+X*.298,.046,Gold);
					Turn(Root,X,Copper,{{0,-.41},{.022,-.354},{.042,-.254},{.032,.236},{.026,.329},{0,.413}},40);
					for(double S:{-1.,1.})
					{
						Gantry(Root+X*(S*.147)-Out*.025,Out,S);
						const FVector Rail=Root+Out*.051+X*(.072*S);
						Turn(Rail,X,Oxide,{{0,-.069},{.029,-.056},{.029,.056},{0,.069}},32);
						for(int K=-3;K<=3;++K)
						{
							Turn(Rail+X*(K*.015),X,K%2?Gold:Copper,{{.027,-.004},{.039,-.003},{.039,.003},{.027,.004}},24);
						}
					}
					for(int J=0;J<9;++J)
					{
						const FVector Tip=Out*(R-.034)+X*(-.2+.05*J);
						Line(Tip,Tip-Out*.024,.012,Obsidian);
						Line(Tip-Out*.024-X*.012,Tip-Out*.024+X*.012,.005,Amber);
					}
				}
				Port(-.249,0);
			}
			void Observatory()
			{
				const FVector C=-X*.084;
				const double R=Stream.FRandRange(.299f,.358f);
				Turn(C,Z,Oxide,{{0,-.49},{.018,-.403},{.049,-.21},{.101,-.035},{.089,.108},{.037,.274},{.016,.435},{0,.501}});
				for(double S:{-1.,1.})
				{
					const FVector Pole=C+Z*(S*.246);
					Ring(Pole,Z,.065,.028,.026,48);
					for(int J=0;J<6;++J)
					{
						const FVector Radial(FMath::Cos(J*PI/3.),FMath::Sin(J*PI/3.),0);
						const FVector Lens=Pole+Radial*.085;
						Turn(Lens,Radial,Copper,{{0,-.018},{.023,-.018},{.014,.016},{.022,.043},{.017,.046},{0,.02}},32);
						Turn(Lens+Radial*.036,Radial,Amber,{{0,-.009},{.009,0},{.007,.004},{0,.006}},20);
					}
					Ring(C+Z*(S*.127),Z,.076,.014,.012,48);
					for(double Side:{-1.,1.})
					{
						Arch(Pole,Pole+FVector(0,Side*.154,.023*S),C+FVector(0,Side*.033,.394*S),.023,Gold);
					}
				}
				const int Count=Extended?2:1;
				for(int I=0;I<Count;++I)
				{
					const FVector Axis=FVector(1,I==0?.64:-.64,.19).GetSafeNormal();
					const double Radius=I==0?R:R*.71;
					Ring(C,Axis,Radius,.026,.033,108);
					const FVector Lateral=FVector::CrossProduct(Z,Axis).GetSafeNormal();
					for(double S:{-1.,1.})
					{
						Arch(C+Z*(.107*S),C+Lateral*(S*.169)+Z*(S*.16),C+Lateral*(Radius*S),.031,Copper);
					}
				}
				Port(.067,12);
			}
		};
	}

	void Geometry(EStationStyle Style,int32 Seed,double Diameter,UDynamicMesh* Hull,UDynamicMesh* Red,UDynamicMesh* AmberMesh)
	{
		FSite Site{Hull,Red,AmberMesh,Diameter,FRandomStream(Seed),(Seed&1)!=0};
		switch(Style)
		{
		case EStationStyle::VulcanConsulate: Site.Consulate(); break;
		case EStationStyle::VulcanShipyard: Site.Shipyard(); break;
		case EStationStyle::VulcanObservatory: Site.Observatory(); break;
		default: break;
		}
	}
}
