#include "OrionYards.h"
#include "MeshPrims.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace SlonkOrionYards
{
	using namespace SlonkMesh;
	void Palette(ASpaceStation& Station,EStationStyle Style)
	{
		const bool Depot=Style==EStationStyle::OrionRefuge;
		const bool Breaker=Style==EStationStyle::OrionSalvage;
		Station.HullColor=Depot ? FLinearColor(.12f,.165f,.144f) : Breaker ?
			FLinearColor(.32f,.24f,.158f) : FLinearColor(.11f,.328f,.26f);
		Station.HullAccentColors={{.041f,.05f,.059f},{.217f,.257f,.244f},{.59f,.268f,.074f},
			{.56f,.526f,.378f},{.274f,.076f,.048f},{.073f,.231f,.252f}};
		Station.GlowColor=Depot ? FLinearColor(.93f,.08f,.018f) : FLinearColor(.04f,.94f,.77f);
		Station.WarmGlowColor={1.f,.53f,.12f};
	}

	void Finish(UMaterialInstanceDynamic* Mat,EStationStyle Style,float Diameter,int32 Seed,int32 Slot)
	{
		Mat->SetScalarParameterValue(TEXT("PlateStyle"),3.f);
		Mat->SetScalarParameterValue(TEXT("PlateRadius"),Diameter*.25f);
		Mat->SetScalarParameterValue(TEXT("PlateCourses"),22.f);
		Mat->SetScalarParameterValue(TEXT("PlateSeed"),float(uint32(Seed)%1024u));
		Mat->SetScalarParameterValue(TEXT("PlateStrength"),Slot==1?.12f:.85f);
		Mat->SetScalarParameterValue(TEXT("PlateRadial"),0.f);
		Mat->SetScalarParameterValue(TEXT("PlateContrast"),Style==EStationStyle::OrionSalvage?.41f:.24f);
		Mat->SetScalarParameterValue(TEXT("Metallic"),Slot==3?.68f:.39f);
		Mat->SetScalarParameterValue(TEXT("Roughness"),Style==EStationStyle::OrionExchange?.37f:.59f);
	}

	namespace
	{
		// +X points out of a berth. All pieces use fractions of the nominal diameter.
		struct FWharf
		{
			UDynamicMesh *Shell,*Cool,*Warm;
			double Scale;
			FRandomStream Dice;
			double Angle=0.;
			FVector Point(FVector V) const { return FRotator(0,Angle,0).RotateVector(V)*Scale; }
			enum { Marker=-1, Lamp=-2, Steel=1, Iron=2, Brass=3, Canvas=4, Rust=5, Teal=6 };
			void BoxAt(FVector P,FVector Size,int Slot) const
			{
				TGuardValue<int32> Use(CurrentMaterialID(),FMath::Max(Slot,0));
				Box(Slot==Marker?Cool:Slot==Lamp?Warm:Shell,Point(P),Size*Scale,FRotator(0,Angle,0));
			}
			void Bar(FVector A,FVector B,double W,int Slot) const
			{
				TGuardValue<int32> Use(CurrentMaterialID(),Slot);
				Box(Shell,Point((A+B)*.5),FVector((A-B).Size(),W,W)*Scale,Point(B-A).Rotation());
			}
			void Drum(FVector P,double R,double Height,int Slot,int Steps=16) const
			{
				TGuardValue<int32> Use(CurrentMaterialID(),Slot);
				CylinderZ(Shell,Point(P),float(R*Scale),float(Height*Scale),Steps);
			}
			void Pump(FVector P,double Radius,double Height)
			{
				Drum(P,Radius,Height,Iron);
				Drum(P+FVector(0,0,Height*.74),Radius*1.07,Height*.14,Brass);
				Drum(P+FVector(0,0,Height),Radius*.74,Height*.24,Steel);
				Drum(P+FVector(0,0,Height*1.24),Radius*.41,Height*.09,Teal);
			}
			void Cargo(FVector P)
			{
				const int Paint=Dice.RandRange(Brass,Teal);
				BoxAt(P,{.061,.034,.03},Paint);
				for(double X:{-.026,.026})
				{
					BoxAt(P+FVector(X,0,0),{.004,.036,.032},Steel);
				}
				for(double S:{-1.,1.})
				{
					BoxAt(P+FVector(0,S*.017,0),{.04,.001,.019},Iron);
					BoxAt(P+FVector(0,S*.0177,.002),{.033,.0006,.008},Paint);
				}
				BoxAt(P+FVector(.031,0,0),{.002,.025,.021},Iron);
				BoxAt(P+FVector(.032,0,.006),{.001,.012,.003},Canvas);
			}
			void Rack(FVector P,int Rows,int MaxStack)
			{
				BoxAt(P,{Rows*.067,.044,.012},Steel);
				for(int I=0;I<Rows;++I)
				{
					const int Stack=Dice.RandRange(1,MaxStack);
					for(int J=0;J<Stack;++J)
					{
						Cargo(P+FVector((I-.5*(Rows-1))*.067,0,.022+.0325*J));
					}
				}
			}
			void Berth(double Lock,double End,double Half,double Z,bool Quiet)
			{
				const double Length=End-Lock;
				BoxAt({Lock,0,Z},{.03,2*Half+.017,.097},Steel);
				for(int I=-4;I<=4;++I)
				{
					BoxAt({Lock+.016,I*Half*.21,Z},{.005,Half*.196,.066},Iron);
					for(double Row:{-.016,0.,.016})
					{
						BoxAt({Lock+.019,I*Half*.21,Z+Row},{.002,Half*.16,.012},Steel);
						BoxAt({Lock+.0202,I*Half*.21,Z+Row},{.001,Half*.12,.007},I%2?Iron:0);
					}
					BoxAt({Lock+.019,I*Half*.21,Z+.026},{.002,.006,.002},Quiet?Marker:Lamp);
				}
				for(double S:{-1.,1.})
				{
					const double Y=S*Half;
					BoxAt({Lock+.5*Length,Y,Z-.043},{Length,.019,.021},Iron);
					BoxAt({End,Y,Z-.04},{.016,.026,.037},Brass);
					BoxAt({End+.008,Y,Z-.04},{.003,.019,.026},Steel);
					BoxAt({End+.01,Y,Z-.035},{.002,.014,.003},Lamp);
					Bar({Lock,Y,Z-.056},{End,Y,Z-.056},.006,Brass);
					for(int J=0;J<7;++J)
					{
						const double X=Lock+(.1+.14*J)*Length;
						BoxAt({X,Y,Z-.031},{.012,.011,.004},Quiet?Lamp:Marker);
						BoxAt({X,Y,Z-.059},{.009,.024,.015},Steel);
					}
				}
			}
			void Exchange()
			{
				const int Piers=Dice.RandRange(3,5);
				const int Decks=Dice.RandRange(3,5);
				Drum({0,0,-.218},.067,.394,Steel,24);
				Drum({0,0,-.135},.104,.127,Teal,24);
				Drum({0,0,-.061},.173,.124,0,32);
				for(int I=0;I<Decks;++I)
				{
					const double Z=.062+.033*I;
					const double R=.192-.021*I;
					Drum({0,0,Z},R,.009,Brass,48);
					Drum({0,0,Z+.009},R-.015,.025,0,48);
					for(int J=0;J<48;++J)
					{
						Angle=7.5*J;
						BoxAt({R-.015,0,Z+.021},{.004,.079*R,.006},J%5?Lamp:Marker);
					}
				}
				Drum({0,0,.061+.033*Decks},.069,.042,Canvas,24);
				Drum({0,0,.093+.033*Decks},.073,.007,Steel,24);
				Pump({0,0,.103+.033*Decks},.029,.038);
				// Elevated freight offices and balconies lie between adjacent piers.
				for(int J=0;J<Piers;++J)
				{
					Angle=(J+.5)*360./Piers;
					BoxAt({.177,0,.004},{.097,.107,.083},Iron);
					for(int Level=0;Level<3;++Level)
					{
						const double Z=-.022+.024*Level;
						BoxAt({.228,0,Z},{.008,.113,.016},Steel);
						BoxAt({.234,0,Z},{.007,.097,.004},Level==2?Marker:Lamp);
						BoxAt({.223,0,Z-.01},{.044,.117,.004},Brass);
					}
					Pump({.196,0,.045},.025,.036);
					Bar({.066,0,-.14},{.213,0,-.034},.021,Iron);
				}
				for(int J=0;J<7;++J)
				{
					Angle=J*360./7.;
					const double H=Dice.FRandRange(.044f,.139f);
					BoxAt({.046,0,.086+.033*Decks+.5*H},{.007,.007,H},Iron);
					BoxAt({.046,0,.086+.033*Decks+H},{.005,.005,.005},Marker);
				}
				for(int I=0;I<Piers;++I)
				{
					Angle=360.*I/Piers;
					Berth(.195,.421,.085,0.,false);
					BoxAt({.17,0,-.014},{.065,.194,.089},0);
					for(double S:{-1.,1.})
					{
						Bar({.046,.036*S,-.161},{.359,.087*S,-.049},.017,Brass);
						Rack({.298,S*.111,-.037},4,3);
						BoxAt({.204,S*.117,-.056},{.066,.077,.028},Iron);
					}
				}
			}
			void Refuge()
			{
				// The sealed street side reads as a stack of tanks. The narrow
				// approach on the reverse runs under a loaded freight shelf.
				const int Tanks=Dice.RandRange(5,7);
				BoxAt({-.112,0,0},{.265,.58,.176},Steel);
				for(int I=0;I<Tanks;++I)
				{
					const double Y=(I-.5*(Tanks-1))*.108;
					const double H=Dice.FRandRange(.222f,.402f);
					Drum({-.243,Y,-H*.5},.051,H,I%2?Iron:0);
					for(double V:{-.47,-.28,.28,.47})
					{
						Drum({-.243,Y,H*V},.054,.009,V<0?Steel:Brass);
					}
					Pump({-.243,Y,H*.5},.027,.023);
					Bar({-.243,Y,H*.5+.022},{-.189,Y,H*.5+.022},.009,Iron);
					Bar({-.189,Y,H*.5+.022},{-.189,Y,.079},.009,Brass);
					for(double S:{-1.,1.})
					{
						Bar({-.291,Y+.017*S,-.44*H},{-.291,Y+.017*S,.44*H},.005,Steel);
					}
					BoxAt({-.296,Y,.23*H},{.006,.023,.027},Iron);
					BoxAt({-.30,Y,.23*H},{.003,.014,.002},Lamp);
					Bar({-.24,Y,-.036},{-.042,Y*.68,-.066},.028,Iron);
				}
				Berth(.025,.279,.073,0.,true);
				for(double S:{-1.,1.})
				{
					BoxAt({.088,.157*S,0},{.245,.163,.175},0);
					Rack({.067,.219*S,.09},4,2);
					for(int I=0;I<5;++I)
					{
						const double Y=S*(.112+.041*I);
						Bar({-.162,Y,.078},{.21,Y*.73,.103},.027,I%2?Iron:Steel);
						Bar({-.146,Y,-.067},{.203,Y*.74,-.099},.024,Iron);
					}
					Bar({.177,S*.084,-.081},{.272,S*.074,-.042},.014,Steel);
					// Stowed segmented shutters leave the tunnel clear.
					for(int J=0;J<5;++J)
					{
						const double Y=S*(.093+J*.032);
						BoxAt({.216,Y,-.034},{.013,.029,.074},Steel);
						for(int K=0;K<3;++K)
						{
							BoxAt({.224,Y,-.059+K*.023},{.006,.023,.018},J%2?Iron:0);
						}
						BoxAt({.212,Y,.052},{.016,.016,.056},Iron);
						BoxAt({.221,Y,.047},{.004,.011,.029},J==0?Rust:Steel);
					}
					for(double Z:{-.076,.022,.077})
					{
						BoxAt({.219,S*.157,Z},{.016,.17,.007},Brass);
					}
					for(int J=0;J<8;++J)
					{
						BoxAt({-.113+J*.042,S*(J<4?.286:.239),0},{.022,.013,.156},Iron);
						BoxAt({-.113+J*.042,S*(J<4?.294:.247),.05},{.014,.005,.005},Lamp);
					}
					BoxAt({.212,S*.157,.012},{.006,.115,.01},Steel);
					BoxAt({.216,S*.157,.012},{.003,.051,.003},Lamp);
				}
				BoxAt({.083,0,.083},{.265,.186,.027},Iron);
				for(int J=-1;J<=1;++J) { Rack({.062,J*.048,.102},4,2); }
			}
			void Salvage()
			{
				const int Stations=Dice.RandRange(4,7);
				BoxAt({-.258,0,-.012},{.147,.506,.145},Iron);
				Drum({-.256,-.155,.04},.07,.167,0);
				Drum({-.256,-.155,.175},.078,.019,Brass);
				Pump({-.256,-.155,.206},.049,.047);
				for(int J=0;J<20;++J)
				{
					const double A=J*UE_DOUBLE_PI/10.;
					const FVector Shift(.07*FMath::Cos(A),.07*FMath::Sin(A),0);
					BoxAt(FVector(-.256,-.155,.156)+Shift,{.009,.009,.005},Lamp);
				}
				for(int J=0;J<3;++J) { Pump({-.26,.116+.05*J,.06},.022,.084-.017*J); }
				Berth(-.174,.435,.128,0.,false);
				for(double Side:{-1.,1.})
				{
					const double Y=Side*.169;
					BoxAt({.116,Y,-.068},{.676,.075,.043},Steel);
					Rack({-.275,Y*.43,.066},3,3);
					Rack({.103,Y*1.13,-.041},8,2);
					for(int J=0;J<Stations;++J)
					{
						const double X=-.134+.533*J/(Stations-1);
						const double H=Dice.FRandRange(.113f,.229f);
						BoxAt({X,Y,-.034},{.055,.077,.039},Iron);
						Bar({X,Y,-.03},{X,Side*.143,H},.016,Brass);
						Bar({X-.031,Y,-.038},{X,Side*.143,H*.76},.009,Iron);
						Bar({X,Side*.143,H},{X,Side*.054,H-.042},.016,Brass);
						Bar({X,Side*.143,H-.064},{X,Side*.054,H-.042},.007,Iron);
						BoxAt({X,Side*.143,H-.006},{.047,.036,.029},Iron);
						BoxAt({X+.024,Side*.143,H-.006},{.003,.019,.004},Marker);
						for(double S:{-1.,1.})
						{
							Bar({X+.014*S,Side*.175,-.029},{X+.014*S,Side*.145,H-.01},.004,Steel);
						}
						BoxAt({X,Side*.054,H-.046},{.019,.026,.022},Steel);
						BoxAt({X,Side*.054,H-.058},{.012,.016,.004},Lamp);
					}
				}
				// The lower ribs cradle stripped hull sections below the clear flight lane.
				for(double S:{-1.,1.})
				{
					Bar({-.17,S*.049,-.111},{.285,S*.049,-.111},.013,Brass);
					Bar({-.18,S*.208,-.066},{.45,S*.208,-.066},.01,Brass);
				}
				for(int I=0;I<8;++I)
				{
					const double X=-.142+.073*I;
					if(I<6 && I!=3)
					{
						// Severed rings and surviving spars of a disassembled drive.
						TGuardValue<int32> Use(CurrentMaterialID(),I%2?Rust:Iron);
						RevolveX(Shell,Point({X,0,-.097}),{{.038*Scale,-.024*Scale},{.058*Scale,-.022*Scale},
							{.058*Scale,.017*Scale},{.049*Scale,.024*Scale},{.038*Scale,.023*Scale}},16);
					}
					BoxAt({X,0,-.159},{.016,.175,.018},Iron);
					for(double S:{-1.,1.}) { Bar({X,.083*S,-.159},{X,.167*S,-.065},.016,Iron); }
				}
			}
		};
	}

	void Geometry(EStationStyle Style,int32 Seed,double Diameter,UDynamicMesh* Hull,UDynamicMesh* Lights,UDynamicMesh* Windows)
	{
		FWharf Yard{Hull,Lights,Windows,Diameter,FRandomStream(Seed)};
		switch(Style)
		{
		case EStationStyle::OrionExchange: Yard.Exchange(); break;
		case EStationStyle::OrionRefuge: Yard.Refuge(); break;
		case EStationStyle::OrionSalvage: Yard.Salvage(); break;
		default: break;
		}
	}
}
