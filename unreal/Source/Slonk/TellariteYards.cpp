#include "TellariteYards.h"
#include "MeshPrims.h"
#include "DynamicMesh/DynamicMeshAttributeSet.h"

namespace SlonkTellariteYards
{
	namespace
	{
		using namespace SlonkMesh;
		enum ESurface { Green=-2, Amber=-1, Armor, Seal, Frame, Bronze, Ceramic };
		const FVector X=FVector::ForwardVector,Y=FVector::RightVector,Z=FVector::UpVector;

		// Dimensions in station diameters. Approach along the X axis from the positive side.
		struct FPlant
		{
			UDynamicMesh *Hull,*Cool,*Warm;
			double D;
			FRandomStream Dice;
			bool Heavy;

			UDynamicMesh* Part(int Slot) const { return Slot==Green ? Cool : Slot==Amber ? Warm : Hull; }

			void Lathe(FVector P,FVector Axis,int Slot,TArray<FVector2D> Section,int Steps=32)
			{
				for(auto& V:Section) { V*=D; }
				auto* Target=Part(Slot);
				const int Id=FMath::Max(0,Slot);
				TGuardValue<int32> Use(CurrentMaterialID(),Id);
				auto& Mesh=Target->GetMeshRef();
				const int First=Mesh.MaxTriangleID();
				Revolve(Target,FTransform(FRotationMatrix::MakeFromZ(Axis).ToQuat(),P*D),MoveTemp(Section),Steps);
				// Revolves can lose their assigned material in UE 5.8.
				Mesh.EnableAttributes();
				Mesh.Attributes()->EnableMaterialID();
				for(int I=First;I<Mesh.MaxTriangleID();++I) { Mesh.Attributes()->GetMaterialID()->SetValue(I,Id); }
			}
			void Drum(FVector P,FVector Axis,double R,double Half,int Slot)
			{
				const double B=FMath::Min(R*.48,Half*.6);
				Lathe(P,Axis,Slot,{{0,-Half},{R-B,-Half},{R-.29*B,-Half+.29*B},{R,-Half+B},
					{R,Half-B},{R-.29*B,Half-.29*B},{R-B,Half},{0,Half}});
			}
			void Band(FVector P,FVector Axis,double R,double Half,int Slot)
			{
				Lathe(P,Axis,Slot,{{R*.79,-Half},{R*.97,-Half},{R,-Half*.65},{R,Half*.65},{R*.97,Half},{R*.79,Half}});
			}
			void Beam(FVector A,FVector B,double Width,int Slot)
			{
				TGuardValue<int32> Use(CurrentMaterialID(),FMath::Max(0,Slot));
				Box(Part(Slot),(A+B)*(.5*D),FVector((B-A).Size(),Width,Width)*D,(B-A).Rotation());
			}
			void Deck(FVector C,double R)
			{
				Drum(C,Z,R,.034,Armor);
				Band(C,Z,R+.005,.012,Seal);
				for(int I=0;I<48;++I)
				{
					const double A=I*PI/24.;
					const FVector Radial(FMath::Cos(A),FMath::Sin(A),0);
					const FVector T=FVector::CrossProduct(Z,Radial);
					const FVector P=C+Radial*(R+.005);
					if(I%6==0) { Beam(P-Z*.018,P+Z*.018,.009,Bronze); }
					else { Beam(P-T*(R*.035),P+T*(R*.035),.004,Amber); }
				}
			}
			void Lock(double Face,double Width,double Rail,int Rows)
			{
				const FVector P=X*Face;
				TGuardValue<int32> Use(CurrentMaterialID(),Frame);
				Extrude(Hull,(P-X*.045)*D,Y,Z,RoundRect(float((Width+.023)*D),float(.094*D),float(.031*D)),float(.09*D));
				CurrentMaterialID()=Seal;
				Extrude(Hull,P*D,Y,Z,RoundRect(float(Width*D),float(.075*D),float(.02*D)),float(.01*D));
				const double Pitch=.123/Rows;
				for(int I=0;I<Rows;++I)
				{
					const FVector C=P+X*.006+Z*(Pitch*(I+.5-Rows*.5));
					Beam(C-Y*(Width-.012),C+Y*(Width-.012),Pitch*.84,I%4?Armor:Bronze);
				}
				for(double S:{-1.,1.})
				{
					const FVector Side=P+Y*(S*(Width+.006));
					Beam(Side-Z*.07,Side+Z*.07,.015,Ceramic);
					for(int I=-3;I<=3;++I)
					{
						const FVector Mark=Side+X*.008+Z*(I*.018);
						Beam(Mark-Z*.006,Mark+Z*.006,.004,I%2?Green:Seal);
					}
					const FVector Base=Side-Z*.073;
					Beam(Base,Base+X*Rail,.021,Frame);
					Drum(Base+X*Rail,X,.018,.023,Bronze);
					Drum(Base+X*(Rail+.023),X,.011,.002,Green);
					for(int J=1;J<8;++J)
					{
						const FVector A=Base+X*(Rail*J/9.)+Z*.011;
						Beam(A-X*.005,A+X*.005,.004,J%3?Green:Amber);
					}
				}
			}
			void Foundry()
			{
				const int Count=Heavy?8:5;
				const double Radius=Dice.FRandRange(.283f,.322f);
				Drum(-X*.05,Z,.186,.213,Frame);
				Deck(-X*.05+Z*.171,.205);
				Deck(-X*.05-Z*.133,.192);
				Drum(-X*.05+Z*.218,Z,.147,.056,Ceramic);
				Band(-X*.05+Z*.261,Z,.132,.009,Bronze);
				for(int I=0;I<Count;++I)
				{
					const double A=.62+(2.*PI-1.24)*I/(Count-1);
					const FVector Out(FMath::Cos(A),FMath::Sin(A),0);
					const FVector P=Out*Radius-X*.05;
					const double Height=Dice.FRandRange(.135f,.186f);
					Beam(-X*.05+Out*.13,P,.086,Frame);
					Drum(P,Z,.084,Height,Armor);
					Band(P,Z,.09,.031,Seal);
					for(double S:{-1.,1.})
					{
						Band(P+Z*(S*.036),Z,.094,.009,Bronze);
						Band(P+Z*(S*.014),Z,.091,.004,Amber);
						const FVector Pipe=P+Z*(Height*S);
						Beam(Pipe,Pipe-Out*.17,.023,Bronze);
						Beam(Pipe-Out*.17,-X*.05+Out*(Radius-.17),.022,Frame);
					}
					const FVector Cap=P+Z*Height;
					Drum(Cap,Z,.059,.049,Frame);
					Band(Cap+Z*.025,Z,.064,.008,Ceramic);
					Drum(Cap+Z*.049,Z,.041,.002,Amber);
					for(int J=-2;J<=2;++J)
					{
						const FVector Bar=Cap+Z*.052+Out*(.014*J);
						const FVector T=FVector::CrossProduct(Out,Z)*.041;
						Beam(Bar-T,Bar+T,.006,Seal);
					}
				}
				Lock(.206,.086,.118,9);
			}
			void Terminal()
			{
				const int Bays=Heavy?6:4;
				Drum(-X*.276,Y,.118,.269,Frame);
				Deck(-X*.272+Z*.118,.14);
				for(double S:{-1.,1.})
				{
					const FVector Side=Y*(S*.196);
					Drum(Side,X,.078,.398,Armor);
					for(double K:{-1.,1.})
					{
						Drum(Side+Z*(K*.077),X,.028,.37,Bronze);
					}
					for(int I=0;I<Bays;++I)
					{
						const FVector P=Side+X*(-.222+.555*I/(Bays-1));
						Band(P,X,.089,.017,Frame);
						for(int J=-1;J<=1;++J)
						{
							const FVector Tank=P+Y*(S*.111)+Z*(.096*J);
							Beam(P,Tank,.034,Seal);
							Drum(Tank,Y,.043,.082,Dice.RandRange(0,2)==0?Bronze:J?Armor:Ceramic);
							Band(Tank+Y*(S*.04),Y,.046,.007,Frame);
							Drum(Tank+Y*(S*.082),Y,.021,.004,Seal);
							Drum(Tank+Y*(S*.086),Y,.009,.002,Amber);
						}
					}
					Drum(Side+X*.392,X,.057,.016,Frame);
					Band(Side+X*.406,X,.044,.005,Bronze);
					for(int I=-2;I<=2;++I)
					{
						const FVector Strip=Side+X*.41+Z*(I*.012);
						Beam(Strip-Y*.024,Strip+Y*.024,.004,Green);
					}
				}
				for(int I=0;I<(Heavy?3:1);++I)
				{
					const FVector Top=X*(Heavy?-.16+.206*I:.062)+Z*.19;
					Beam(Top-Y*.196,Top+Y*.196,.028,Frame);
					for(double S:{-1.,1.})
					{
						const FVector Foot=Top+Y*(.196*S);
						Beam(Foot,Foot-Z*.131,.032,Bronze);
						Beam(Foot-Z*.064,Foot-Y*(S*.064),.014,Ceramic);
					}
					Drum(Top,X,.041,.04,Armor);
					Beam(Top-Z*.03,Top-Z*.078,.016,Seal);
					Beam(Top-Z*.078-Y*.044,Top-Z*.078+Y*.044,.015,Bronze);
				}
				Lock(-.116,.106,.46,7);
			}
			void Mine()
			{
				const FVector C=-X*.046;
				const double Spread=Dice.FRandRange(.254f,.324f);
				Lathe(C,Z,Frame,{{0,-.341},{.064,-.341},{.077,-.223},{.174,-.081},{.148,.097},{.091,.237},{0,.237}},48);
				Deck(C+Z*.111,.167);
				Deck(C+Z*.184,.126);
				Band(C-Z*.094,Z,.177,.024,Bronze);
				for(int J=0;J<5;++J)
				{
					Band(C-Z*(.226+.022*J),Z,.092-.003*J,.008,J%2?Bronze:Armor);
				}
				Drum(C-Z*.342,Z,.046,.004,Green);
				for(double S:{-1.,1.})
				{
					const FVector Tip=C+Y*(S*Spread);
					Beam(C,Tip,.061,Armor);
					Beam(C+Z*.162,Tip,.027,Bronze);
					Beam(C-Z*.156,Tip,.026,Seal);
					Drum(Tip,X,.079,.156,Armor);
					for(int K=-1;K<=1;++K) { Band(Tip+X*(K*.083),X,.085,.012,K?Bronze:Frame); }
					Drum(Tip+X*.155,X,.052,.011,Seal);
					Band(Tip+X*.166,X,.043,.005,Amber);
					if(Heavy)
					{
						Beam(Tip,Tip+Z*.201,.033,Frame);
						Drum(Tip+Z*.164,X,.058,.127,Ceramic);
						Band(Tip+Z*.164,X,.065,.014,Bronze);
					}
				}
				const int Claws=Heavy?6:3;
				for(int I=0;I<Claws;++I)
				{
					const double A=2.*PI*I/Claws;
					const FVector Out(FMath::Cos(A),FMath::Sin(A),0);
					const FVector Knee=C+Out*.209-Z*.307;
					const FVector End=C+Out*.143-Z*.452;
					Beam(C+Out*.134-Z*.082,Knee,.035,Frame);
					Beam(C+Out*.123-Z*.128,Knee-Out*.031,.019,Bronze);
					Drum(Knee,FVector::CrossProduct(Out,Z),.042,.029,Bronze);
					Beam(Knee,End,.027,Armor);
					Beam(End,End-Out*.067,.023,Seal);
					Beam(End-Out*.062,End-Out*.068,.017,Amber);
				}
				Lock(.153,.074,.088,6);
			}
		};
	}

	void Geometry(EStationStyle Style,int32 Seed,double Diameter,UDynamicMesh* Hull,UDynamicMesh* GreenMesh,UDynamicMesh* AmberMesh)
	{
		FPlant Plant{Hull,GreenMesh,AmberMesh,Diameter,FRandomStream(Seed),(Seed&1)!=0};
		switch(Style)
		{
		case EStationStyle::TellariteFoundry: Plant.Foundry(); break;
		case EStationStyle::TellariteTerminal: Plant.Terminal(); break;
		case EStationStyle::TellariteMine: Plant.Mine(); break;
		default: break;
		}
	}
}
