#include "TellariteYards.h"
#include "MeshPrims.h"
#include "DynamicMesh/DynamicMeshAttributeSet.h"

namespace SlonkTellariteYards
{
	namespace
	{
		using namespace SlonkMesh;
		enum ESurface { Green=-2, Amber=-1, Armor, Seal, Frame, Bronze, Ceramic, Scale };
		enum class EGate { Blast, Freight, Ore };
		const FVector X=FVector::ForwardVector,Y=FVector::RightVector,Z=FVector::UpVector;

		// Dimensions in station diameters. Approach along the X axis from the positive side.
		struct FPlant
		{
			UDynamicMesh *Hull,*Cool,*Warm;
			double D;
			FRandomStream Dice;
			bool Heavy;
			int Kit;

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
			// Separate curved plates leave the darker backing visible in each joint.
			void Jacket(FVector P,FVector Axis,double R,double Half,int Count)
			{
				const auto Basis=FRotationMatrix::MakeFromZ(Axis);
				TGuardValue<int32> Use(CurrentMaterialID(),Armor);
				const double Lip=FMath::Min(.009,Half*.38);
				const TArray<FVector2D> Profile={{-.003,-Half},{Lip*.56,-Half},{Lip,-Half*.72},
					{Lip,Half*.72},{Lip*.56,Half},{-.003,Half}};
				for(int I=0;I<Count;++I)
				{
					TArray<FTransform> Path;
					for(int J=0;J<=4;++J)
					{
						const double A=2.*PI*(I+.038+.231*J)/Count;
						const FVector Out=Basis.TransformVector({FMath::Cos(A),FMath::Sin(A),0});
						const FVector Tangent=FVector::CrossProduct(Axis,Out);
						Path.Emplace(FRotationMatrix::MakeFromYZ(Out,-Axis).ToQuat(),(P+Out*R)*D,FVector(D));
						if(J==2 && I%2==0)
						{
							const FVector Rib=P+Out*(R+Lip);
							Beam(Rib-Tangent*.009,Rib+Tangent*.009,.003,Bronze);
						}
					}
					CurrentMaterialID()=(I+Kit)%7==1?Scale:(I+Kit)%4==0?Ceramic:Armor;
					PF::AppendSweepPolygon(Hull,Opts(),FTransform::Identity,Profile,Path);
				}
			}
			void Ram(FVector A,FVector B,double R)
			{
				const FVector Axis=(B-A).GetSafeNormal();
				const double L=(B-A).Size();
				Lathe(A,Axis,Frame,{{0,0},{R,0},{R,L*.57},{R*.74,L*.61},{0,L*.61}},12);
				Band(A+Axis*(L*.54),Axis,R*1.19,L*.047,Bronze);
				Drum(A+Axis*(L*.79),Axis,R*.61,L*.23,Ceramic);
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
			void Lock(double Face,double Width,double Rail,EGate Gate)
			{
				const FVector P=X*Face;
				TGuardValue<int32> Use(CurrentMaterialID(),Frame);
				Extrude(Hull,(P-X*.045)*D,Y,Z,RoundRect(float((Width+.023)*D),float(.094*D),float(.031*D)),float(.09*D));
				CurrentMaterialID()=Seal;
				Extrude(Hull,P*D,Y,Z,RoundRect(float(Width*D),float(.075*D),float(.02*D)),float(.01*D));
				if(Gate==EGate::Blast)
				{
					for(double S:{-1.,1.})
					{
						CurrentMaterialID()=Scale;
						Extrude(Hull,(P+X*.008+Y*(S*.04))*D,Y,Z,RoundRect(float(.038*D),float(.067*D),float(.013*D)),float(.009*D));
						const FVector Joint=P+X*.015+Y*(S*.011);
						for(double K:{-1.,1.})
						{
							Beam(Joint,Joint+Y*(S*.055)+Z*(K*.05),.012,Armor);
							Beam(Joint+Z*(K*.032),Joint+Y*(S*.023)+Z*(K*.052),.006,Bronze);
						}
						Beam(Joint-Z*.058,Joint+Z*.058,.008,Bronze);
						Beam(Joint+X*.004-Z*.041,Joint+X*.004+Z*.041,.003,Amber);
					}
					Beam(P+Z*.082-Y*Width,P+Z*.082+Y*Width,.032,Seal);
					for(int J=-6;J<=6;++J)
					{
						const FVector Vent=P+X*.016+Y*(.012*J)+Z*.082;
						Beam(Vent-Z*.009,Vent+Z*.009,.005,J%2?Amber:Bronze);
					}
				}
				else if(Gate==EGate::Freight)
				{
					for(int I=-6;I<=6;++I)
					{
						const FVector C=P+X*.009+Y*(I*.015);
						Beam(C-Z*.058,C+Z*.058,.013,I%3?Armor:Scale);
					}
					for(double S:{-1.,1.})
					{
						const FVector Cross=P+X*.017+Z*(S*.044);
						Beam(Cross-Y*.098,Cross+Y*.098,.009,Bronze);
						Beam(Cross+X*.005-Y*.064,Cross+X*.005+Y*.064,.003,Green);
					}
				}
				else
				{
					Drum(P+X*.008,X,.069,.006,Scale);
					Band(P+X*.016,X,.066,.006,Bronze);
					Band(P+X*.015,X,.052,.003,Amber);
					for(int I=0;I<8;++I)
					{
						const FVector Radial=Y*FMath::Cos(I*PI/4.)+Z*FMath::Sin(I*PI/4.);
						const FVector C=P+X*.017;
						Beam(C+Radial*.009,C+Radial*.04,.008,Frame);
						Drum(C+Radial*.059,X,.004,.006,Ceramic);
					}
					Drum(P+X*.018,X,.018,.005,Armor);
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
					Drum(P,Z,.084,Height,Frame);
					const FVector Across=FVector::CrossProduct(Z,Out);
					for(double Sign:{-1.,1.})
					{
						Jacket(P+Z*(Sign*.077),Z,.084,.031,10+Kit);
						const FVector Feed=P+Out*.079+Across*(.037*Sign);
						Beam(Feed-Z*.097,Feed+Z*.102,.011,Bronze);
						Beam(Feed+Z*.098,P+Z*Height+Across*(Sign*.037),.011,Scale);
					}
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
				const FVector Roof=-X*.05+Z*.274;
				Drum(Roof,Z,.111,.019,Scale);
				for(int I=0;I<Kit+2;++I)
				{
					const double A=2.*PI*I/(Kit+2);
					const FVector Stack=Roof+FVector(.076*FMath::Cos(A),.076*FMath::Sin(A),0);
					const double Height=.071+.025*(I%2);
					Drum(Stack,Z,.034,Height,Frame);
					Band(Stack+Z*(Height-.02),Z,.038,.009,Bronze);
					Drum(Stack+Z*Height,Z,.019,.002,Amber);
					Band(Stack+Z*Height,Z,.029,.008,Scale);
				}
				Lock(.206,.086,.118,EGate::Blast);
			}
			void Terminal()
			{
				const int Bays=Heavy?6:4;
				Drum(-X*.276,Y,.118,.269,Frame);
				Deck(-X*.272+Z*.118,.14);
				for(double S:{-1.,1.})
				{
					const FVector Side=Y*(S*.196);
					Drum(Side,X,.078,.398,Frame);
					Jacket(Side+X*.362,X,.072,.022,12);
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
							if(J==1 && (I+Kit)%3==0) { continue; }
							const FVector Tank=P+Y*(S*.111)+Z*(.096*J);
							if((I+J+Kit+3)%2==0)
							{
								TGuardValue<int32> Use(CurrentMaterialID(),J?Armor:Scale);
								Extrude(Hull,Tank*D,X,Z,RoundRect(float(.045*D),float(.04*D),float(.012*D)),float(.163*D));
								Beam(P,Tank,.027,Frame);
								const FVector Door=Tank+Y*(.082*S);
								for(double Sign:{-1.,1.})
								{
									const FVector Rail=Door+X*(Sign*.032);
									Beam(Rail-Z*.036,Rail+Z*.036,.008,Bronze);
									Beam(Rail,Tank+X*(Sign*.032)-Y*(S*.08),.009,Seal);
								}
								Beam(Door-Z*.027,Door+Z*.027,.006,Frame);
								continue;
							}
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
					Drum(Top,X,.041,.04,Scale);
					Band(Top+X*.024,X,.045,.009,Bronze);
					Drum(Top+X*.04,X,.024,.004,Frame);
					for(double S:{-1.,1.})
					{
						const FVector Joint=Top+Y*(S*.093);
						Drum(Joint,X,.022,.028,Bronze);
						Ram(Joint,Top+Y*(S*.038)-Z*.077,.011);
						Beam(Top+Y*(S*.042)-Z*.078,Top+Y*(S*.042)-Z*.099,.009,Ceramic);
						Beam(Joint+X*.03-Y*.011,Joint+X*.03+Y*.011,.005,Amber);
					}
					Beam(Top-Z*.03,Top-Z*.078,.016,Seal);
					Beam(Top-Z*.078-Y*.044,Top-Z*.078+Y*.044,.015,Bronze);
				}
				Lock(-.116,.106,.46,EGate::Freight);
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
					Drum(Tip,X,.079,.156,Frame);
					for(double K:{-1.,1.}) { Jacket(Tip+X*(K*.043),X,.079,.028,10); }
					const FVector Rotor=Tip+X*.171;
					for(int I=0;I<8;++I)
					{
						const double A=I*PI*.25;
						const FVector V=Y*FMath::Cos(A)+Z*FMath::Sin(A);
						Beam(Rotor+V*.011,Rotor+V*.041+FVector::CrossProduct(V,X)*.012,.011,Bronze);
					}
					Drum(Rotor,X,.017,.014,Frame);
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
				const double Reach=.183+Kit*.026;
				Drum(C+Z*.24,Z,.076,.023,Scale);
				for(int I=0;I<=Kit;++I)
				{
					const FVector Foot=C+Z*.254+Y*((I-Kit*.5)*.039);
					const FVector Beacon=Foot+Z*(.052+.026*I);
					Beam(Foot,Beacon,.011,Armor);
					Drum(Beacon,Z,.009,.005,Amber);
				}
				for(int I=0;I<Claws;++I)
				{
					const double A=2.*PI*I/Claws;
					const FVector Out(FMath::Cos(A),FMath::Sin(A),0);
					const FVector Knee=C+Out*Reach-Z*.307;
					const FVector End=C+Out*.143-Z*.452;
					Beam(C+Out*.134-Z*.082,Knee,.035,Frame);
					Beam(C+Out*.123-Z*.128,Knee-Out*.031,.019,Bronze);
					Drum(Knee,FVector::CrossProduct(Out,Z),.042,.029,Bronze);
					const FVector Across=FVector::CrossProduct(Out,Z);
					for(double S:{-1.,1.})
					{
						Drum(Knee+Across*(S*.03),Across,.027,.006,Scale);
						Drum(Knee+Across*(S*.037),Across,.013,.004,Armor);
						Ram(C+Out*.116-Z*.142+Across*(S*.021),Knee+Across*(S*.021),.013);
					}
					Beam(Knee,End,.027,Armor);
					Beam(End,End-Out*.043+Z*.028,.017,Bronze);
					Beam(End,End-Out*.067,.023,Seal);
					Beam(End-Out*.062,End-Out*.068,.017,Amber);
				}
				Lock(.153,.074,.088,EGate::Ore);
			}
		};
	}

	void Geometry(EStationStyle Style,int32 Seed,double Diameter,UDynamicMesh* Hull,UDynamicMesh* GreenMesh,UDynamicMesh* AmberMesh)
	{
		FPlant Plant{Hull,GreenMesh,AmberMesh,Diameter,FRandomStream(Seed),(Seed&1)!=0,int((uint32(Seed)/6u)%3u)};
		switch(Style)
		{
		case EStationStyle::TellariteFoundry: Plant.Foundry(); break;
		case EStationStyle::TellariteTerminal: Plant.Terminal(); break;
		case EStationStyle::TellariteMine: Plant.Mine(); break;
		default: break;
		}
	}
}
