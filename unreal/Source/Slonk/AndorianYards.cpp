#include "AndorianYards.h"
#include "MeshPrims.h"

namespace SlonkAndorianYards
{
	namespace
	{
		using namespace SlonkMesh;

		// Metres are supplied by the station at build time. All coordinates below
		// are fractions of its diameter, with the open approach facing +X.
		enum ESurface { Blue=-2, White=-1, Navy, Seam, Ice, Steel, Porcelain };
		struct FFrame { FVector P; double Width, Height; };

		struct FWorks
		{
			UDynamicMesh *H,*B,*W;
			double D;
			FRandomStream Dice;

			UDynamicMesh* Part(int Slot) const { return Slot==Blue ? B : Slot==White ? W : H; }
			void Panel(FVector P,FVector Size,int Slot) const
			{
				TGuardValue<int32> Use(CurrentMaterialID(),FMath::Max(0,Slot));
				Box(Part(Slot),P*D,Size*D);
			}
			void Strut(FVector A,FVector End,double Width,int Slot) const
			{
				TGuardValue<int32> Use(CurrentMaterialID(),FMath::Max(0,Slot));
				Box(Part(Slot),(A+End)*(.5*D),FVector((End-A).Size(),Width,Width)*D,(End-A).Rotation());
			}
			void Sweep(const TArray<FFrame>& Frames,int Slot,bool Across=false) const
			{
				TGuardValue<int32> Use(CurrentMaterialID(),FMath::Max(0,Slot));
				const TArray<FVector2D> Cut={{-.43,-1},{.43,-1},{.87,-.58},{1,-.17},{1,.17},
					{.68,.82},{.36,1},{-.36,1},{-.68,.82},{-1,.17},{-1,-.17},{-.87,-.58}};
				TArray<FTransform> Path;
				for(const auto& F:Frames)
				{
					Path.Emplace(FRotator(0,Across?90.:0.,0),F.P*D,FVector(1.,D*F.Width,D*F.Height));
				}
				PF::AppendSweepPolygon(Part(Slot),Opts(),FTransform::Identity,Cut,Path);
			}
			void Collar(FVector P,double Radius,double Height,int Slot) const
			{
				TGuardValue<int32> Use(CurrentMaterialID(),FMath::Max(0,Slot));
				CylinderZ(Part(Slot),P*D,float(Radius*D),float(Height*D),24);
			}
			void Command(FVector P,double Height)
			{
				const FVector Z=FVector::UpVector;
				const int Decks=Dice.RandRange(3,5);
				Collar(P,.056,Height,Steel);
				for(int I=0;I<Decks;++I)
				{
					const double R=.093-.008*I;
					const FVector Base=P+Z*(I*Height/Decks);
					Collar(Base,R,.008,Ice);
					Collar(Base+Z*.008,R-.006,.014,Navy);
					for(int J=0;J<40;++J)
					{
						if(J%5==0) { continue; }
						const FRotator Turn(0,9.*J,0);
						const FVector A=Base+Turn.RotateVector({R-.006,0,.015});
						Strut(A, A+Turn.RotateVector({0,.006,0}),.0022,White);
					}
				}
				Collar(P+Z*Height,.061,.013,Ice);
				Collar(P+Z*(Height+.013),.037,.01,Seam);
				for(double S:{-1.,1.})
				{
					const FVector A=P+FVector(0,S*.033,Height+.009);
					const FVector Tip=A+FVector(-.021,S*.023,.064);
					Strut(A,Tip,.007,Steel);
					Strut(Tip,Tip+Z*.018,.003,Porcelain);
					Panel(Tip+Z*.018,{.003,.003,.004},Blue);
				}
			}
			// Recessed pressure doors with an illuminated brow and paired guide rails.
			void Lock(double X,double End,double Half)
			{
				Panel({X,0,0},{.034,2*Half+.026,.113},Seam);
				for(int I=-5;I<=5;++I)
				{
					const double Y=I*.17*Half;
					Panel({X+.018,Y,0},{.006,Half*.161,.078},Steel);
					for(double Z:{-.023,0.,.023})
					{
						Panel({X+.022,Y,Z},{.003,Half*.133,.017},I%2?Navy:Ice);
					}
					Panel({X+.024,Y,.033},{.002,Half*.08,.002},White);
				}
				Panel({X+.021,0,.046},{.01,2*Half,.005},Blue);
				for(double S:{-1.,1.})
				{
					const double Y=S*Half;
					Panel({(End+X)*.5,Y,-.045},{End-X,.016,.019},Ice);
					Panel({End,Y,-.045},{.012,.024,.029},Steel);
					for(int J=0;J<9;++J)
					{
						Panel({X+(End-X)*(.13+.103*J),Y,-.034},{.009,.006,.003},J%3?Blue:White);
					}
				}
			}
			void Battery(FVector P)
			{
				// A stepped, faceted fairing and twin projector tubes.
				Sweep({{P+FVector(-.116,0,0),.019,.017},{P+FVector(-.055,0,0),.043,.042},
					{P+FVector(.052,0,0),.039,.028},{P+FVector(.087,0,0),.021,.018}},Navy);
				Panel(P+FVector(.085,0,0),{.011,.043,.027},Seam);
				for(double S:{-1.,1.})
				{
					const FVector A=P+FVector(.088,S*.012,0);
					Strut(A,A+FVector(.056,0,0),.009,Ice);
					Panel(A+FVector(.056,0,0),{.003,.008,.008},Blue);
					for(int J=0;J<7;++J)
					{
						Panel(P+FVector(-.047+.014*J,S*(.042-.0005*J),0),{.008,.004,.004},White);
					}
				}
				Strut(P+FVector(-.085,0,.016),P+FVector(-.041,0,.078),.015,Ice);
				Strut(P+FVector(-.04,0,.032),P+FVector(-.041,0,.078),.012,Steel);
			}
			// Sweep both sides in increasing Y so their winding and caps agree.
			void Shield(double Span,double Reach,double Z,double Lift)
			{
				for(int Layer=0;Layer<4;++Layer)
				{
					TArray<FFrame> Frames;
					for(int I=-24;I<=24;++I)
					{
						const double T=I/24.,U=FMath::Abs(T);
						const double Chord=.13-.097*U,Thick=.044-.027*U;
						FVector P(-.108+Reach*T*T,Span*T,Z+Lift*U*U);
						double Width=Chord,Height=Thick;
						if(Layer==1) { P.X+=Chord*.96; Width=.009; Height=.009; }
						if(Layer==2) { P.X+=Chord*.96+.009; Width=.002; Height=.002; }
						if(Layer==3) { P.Z+=Thick*.98; Width=Chord*.23; Height=.003; }
						Frames.Add({P,Width,Height});
					}
					Sweep(Frames,Layer==0?Navy:Layer==1?Seam:Layer==2?Blue:Ice,true);
				}
				for(double S:{-1.,1.})
				{
					Battery({-.108+Reach,S*Span,Z+Lift});
					for(int J=1;J<6;++J)
					{
						const double U=J*.146;
						const FVector P(-.108+Reach*U*U,Span*U*S,Z+Lift*U*U+.044-.027*U);
						Strut(P+FVector(-.03,0,0),P+FVector(.027,0,0),.006,Steel);
					}
				}
			}
			void Rampart()
			{
				const double Reach=Dice.FRandRange(.204f,.346f);
				const double Lift=Dice.FRandRange(.046f,.129f);
				Sweep({{{-.306,0,0},.03,.023},{{-.167,0,0},.123,.104},{{.042,0,0},.107,.081},
					{{.108,0,0},.092,.054}},Steel);
				Shield(.441,Reach,.037,Lift);
				Shield(.313,.37-Reach*.42,-.059,-.11);
				Command({-.092,0,.077},.121);
				Lock(.107,.28,.083);
			}
			void Forge()
			{
				const int Ribs=Dice.RandRange(4,7);
				const double Rise=Dice.FRandRange(.119f,.19f);
				Shield(.352,.252,-.115,.091);
				Sweep({{{-.378,0,0},.037,.035},{{-.302,0,0},.169,.105},{{-.126,0,0},.161,.069}},Navy);
				Command({-.245,0,.079},.102);
				Lock(-.134,.429,.116);
				for(double S:{-1.,1.})
				{
					const double Y=.16*S;
					Sweep({{{-.268,Y,-.042},.067,.059},{{.24,Y,-.047},.053,.057},{{.43,Y,-.046},.037,.027}},Steel);
					Strut({-.12,.15*S,-.061},{.13,.332*S,-.031},.042,Ice);
					for(int I=0;I<Ribs;++I)
					{
						const double X=-.092+.459*I/(Ribs-1);
						const double Ht=Rise*(1.-.26*I/(Ribs-1));
						const FVector Foot(X,Y,-.02),Elbow(X-.032,Y*.97,Ht*.74),Tip(X-.044,S*.049,Ht);
						Panel(Foot,{.053,.089,.047},Ice);
						Strut(Foot,Elbow,.029,Navy);
						Strut(Elbow,Tip,.022,Ice);
						Strut(Elbow-FVector(0,0,.032),Tip,.008,Steel);
						Panel(Tip,{.036,.031,.02},Seam);
						Panel(Tip-FVector(0,0,.011),{.021,.017,.004},White);
						Panel(Foot+FVector(.004,.045*S,0),{.028,.003,.008},Blue);
					}
					for(int J=0;J<3;++J)
					{
						const FVector P(-.18,.23*S,-.063+.047*J);
						Strut(P,P+FVector(.281,0,0),.032,Steel);
						for(int K=0;K<6;++K)
						{
							Panel(P+FVector(.039*K,S*.016,0),{.021,.004,.005},Blue);
						}
						Strut(P,P-FVector(0,.08*S,0),.026,Ice);
					}
				}
			}
			void Watch()
			{
				const double Span=Dice.FRandRange(.274f,.393f);
				const double Ht=Dice.FRandRange(.161f,.203f);
				const FVector Core(-.108,0,0);
				Collar(Core-FVector(0,0,.292),.076,.292+Ht,Steel);
				for(int J=-4;J<=3;++J)
				{
					const FVector P=Core+FVector(0,0,J*.048);
					Collar(P,.091,.024,Navy);
					Collar(P+FVector(0,0,.005),.092,.002,Blue);
				}
				Command(Core+FVector(0,0,Ht),.101);
				Shield(Span,.165,.118,.068);
				Shield(.466-Span*.41,.29,-.16,-.053);
				for(double S:{-1.,1.})
				{
					Strut({-.108,S*Span,.185},{.182,S*(.466-Span*.41),-.213},.016,Ice);
					Strut({-.074,S*.043,-.239},{-.127,S*.097,-.379},.015,Ice);
					Panel({-.127,S*.097,-.379},{.009,.009,.009},Blue);
				}
				Lock(-.029,.172,.074);
			}
		};
	}

	void Geometry(EStationStyle Style,int32 Seed,double Diameter,UDynamicMesh* Hull,UDynamicMesh* BlueMesh,UDynamicMesh* WhiteMesh)
	{
		FWorks Yard{Hull,BlueMesh,WhiteMesh,Diameter,FRandomStream(Seed)};
		switch(Style)
		{
		case EStationStyle::AndorianRampart: Yard.Rampart(); break;
		case EStationStyle::AndorianForge: Yard.Forge(); break;
		case EStationStyle::AndorianWatch: Yard.Watch(); break;
		default: break;
		}
	}
}
