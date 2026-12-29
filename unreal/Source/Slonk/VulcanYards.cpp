#include "VulcanYards.h"
#include "MeshPrims.h"
#include "DynamicMesh/DynamicMeshAttributeSet.h"

namespace SlonkVulcanYards
{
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
					if(I%6==0) { Line(C-Axis*(Depth*.39),C+Axis*(Depth*.39),.009,Gold); }
					else { Line(C-Tangent*(R*.015),C+Tangent*(R*.015),.0027,Amber); }
				}
			}
			void Port(double Front)
			{
				const FVector P=X*Front;
				Turn(P,X,Oxide,{{0,-.151},{.078,-.141},{.092,-.071},{.078,-.009},{.062,0},{0,0}});
				Turn(P,X,Obsidian,{{0,-.003},{.064,-.003},{.061,.004},{0,.004}});
				Ring(P,X,.073,.009,.014,48);
				for(int I=0;I<12;++I)
				{
					const double A=I*PI/6.;
					const FVector Out(0,FMath::Sin(A),FMath::Cos(A));
					Line(P+X*.005+Out*.014,P+X*.005+Out*.059,.002,I%3?Oxide:Gold);
					Line(P+X*.011+Out*.075,P+X*.037+Out*.081,.006,I%3?Copper:Ivory);
				}
				Turn(P+X*.006,X,Gold,{{0,-.003},{.016,-.003},{.012,.003},{0,.003}},32);
				Turn(P+X*.009,X,Ember,{{0,-.001},{.008,-.001},{.007,.002},{0,.002}},32);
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
				}
				for(int I=0;I<3;++I) { Ring(Z*(.112+.042*I),Z,.149-.026*I,.012,.014,60); }
				Port(.155);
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
					for(int J=0;J<9;++J)
					{
						const FVector Tip=Out*(R-.034)+X*(-.2+.05*J);
						Line(Tip,Tip-Out*.024,.012,Obsidian);
						Line(Tip-Out*.024-X*.012,Tip-Out*.024+X*.012,.005,Amber);
					}
				}
				Port(-.249);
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
				Port(.067);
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
