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
			bool Reinforced;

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
						Panel({X+.022,Y,Z},{.003,Half*.151,.021},I==0?Seam:Navy);
						if(I!=0)
						{
							const double Offset=I>0?.004:-.004;
							Strut({X+.024,Y-.066*Half,Z-Offset},{X+.024,Y+.066*Half,Z+Offset},.0026,Ice);
						}
					}
					Panel({X+.024,Y,.033},{.002,Half*.08,.002},White);
				}
				Sweep({{{X-.01,0,.051},Half+.023,.016},{{X+.03,0,.051},Half+.011,.011},
					{{X+.043,0,.052},Half*.77,.006}},Ice);
				Panel({X+.032,0,.04},{.01,1.65*Half,.003},Blue);
				Panel({X+.024,0,0},{.002,.003,.059},Blue);
				for(double S:{-1.,1.})
				{
					const double Y=S*Half;
					Panel({(End+X)*.5,Y,-.045},{End-X,.016,.019},Ice);
					Panel({End,Y,-.045},{.012,.024,.029},Steel);
					Panel({End+.006,Y,-.045},{.003,.018,.019},Seam);
					for(int K=-1;K<=1;++K)
					{
						Panel({End+.008,Y,-.045+.006*K},{.002,.014,.002},K?Blue:White);
					}
					Panel({X+.017,Y,.002},{.019,.015,.087},Ice);
					Panel({X+.027,Y,.002},{.002,.006,.056},White);
					for(int J=0;J<9;++J)
					{
						Panel({X+(End-X)*(.13+.103*J),Y,-.034},{.009,.006,.003},J%3?Blue:White);
					}
				}
			}
			// Armored traverse base with an inset bearing and two separately sleeved barrels.
			void Turret(FVector P,double Scale)
			{
				const FVector Up=FVector::UpVector*Scale;
				Collar(P,.032*Scale,.013*Scale,Seam);
				Collar(P+Up*.013,.029*Scale,.004*Scale,Blue);
				Collar(P+Up*.017,.031*Scale,.006*Scale,Steel);
				const FVector Pivot=P+Up*.031;
				Sweep({{Pivot+FVector(-.028,0,0)*Scale,.019*Scale,.012*Scale},
					{Pivot,.031*Scale,.017*Scale},{Pivot+FVector(.022,0,0)*Scale,.022*Scale,.011*Scale}},Ice);
				for(double S:{-1.,1.})
				{
					const FVector A=Pivot+FVector(.015,.012*S,0)*Scale;
					const FVector Axis=FVector(1,0,.17)*Scale;
					Strut(A,A+Axis*.058,.007*Scale,Seam);
					Strut(A,A+Axis*.027,.012*Scale,Navy);
					Strut(A+Axis*.051,A+Axis*.059,.009*Scale,Steel);
					Strut(A+Axis*.059,A+Axis*.061,.006*Scale,Blue);
				}
			}
			void Battery(FVector P)
			{
				// A stepped, faceted fairing and twin projector tubes.
				Sweep({{P+FVector(-.116,0,0),.019,.017},{P+FVector(-.055,0,0),.043,.042},
					{P+FVector(.052,0,0),.039,.028},{P+FVector(.087,0,0),.021,.018}},Navy);
				Turret(P+FVector(.009,0,.028),.78);
				Panel(P+FVector(.085,0,0),{.011,.043,.027},Seam);
				for(double S:{-1.,1.})
				{
					const FVector A=P+FVector(.088,S*.012,0);
					Strut(A,A+FVector(.056,0,0),.009,Ice);
					Strut(A,A+FVector(.024,0,0),.017,Steel);
					Strut(A+FVector(.044,0,0),A+FVector(.055,0,0),.013,Seam);
					for(int I=0;I<4;++I)
					{
						const FVector Root=P+FVector(-.06+.032*I,.03*S,.007);
						Sweep({{Root,.012,.016},{Root+FVector(.019,0,0),.016,.013},
							{Root+FVector(.03,0,-.004),.012,.011}},I%2?Steel:Ice);
					}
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
				for(int Layer=0;Layer<3;++Layer)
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
						Frames.Add({P,Width,Height});
					}
					Sweep(Frames,Layer==0?Navy:Layer==1?Seam:Blue,true);
				}
				// Each shell follows the changing chord and leaves a narrow exposed hull seam.
				const int Plates=Dice.RandRange(10,15);
				for(double S:{-1.,1.})
				{
					Battery({-.108+Reach,S*Span,Z+Lift});
					for(int J=0;J<Plates;++J)
					{
						TArray<FFrame> Shell;
						for(int K=0;K<=4;++K)
						{
							const double U=.92*(J+.04+.23*(S>0?K:4-K))/Plates;
							const double Chord=.13-.097*U,Thick=.044-.027*U;
							const FVector P(-.108+Reach*U*U,Span*U*S,Z+Lift*U*U+.65*Thick);
							const double Edge=(K==0||K==4)?.82:1.;
							Shell.Add({P,Chord*.84*Edge,Thick*.57*Edge});
						}
						Sweep(Shell,J%4==1?Steel:Ice,true);
						const auto& Mid=Shell[2];
						const FVector Top=Mid.P+FVector(0,0,Mid.Height);
						Strut(Top-FVector(.30*Mid.Width,0,0),Top+FVector(.30*Mid.Width,0,0),.0036,Seam);
						if(J%3==1) { Panel(Top+FVector(0,0,.002),{.32*Mid.Width,.002,.001},White); }
					}
				}
			}
			void Rampart()
			{
				// With the outer barrel at Y=.457 and maximum elevation Z=.17,
				// keep its muzzle (X=Reach+.0375) inside the .61 station envelope.
				const double Reach=FMath::Min(double(Dice.FRandRange(.204f,.346f)),.327);
				const double Lift=Dice.FRandRange(.046f,.129f);
				Sweep({{{-.306,0,0},.03,.023},{{-.167,0,0},.123,.104},{{.042,0,0},.107,.081},
					{{.108,0,0},.092,.054}},Steel);
				Shield(.441,Reach,.037,Lift);
				Shield(.313,.37-Reach*.42,-.059,-.11);
				Command({-.092,0,.077},.121);
				if(Reinforced)
				{
					// Elevated outboard fire-control decks, clear of the berth.
					for(double S:{-1.,1.})
					{
						const FVector Root(-.108+Reach*.25,S*.2205,.037+Lift*.25);
						const FVector Deck=Root+FVector(-.082,S*.031,.093);
						Strut(Root,Deck,.047,Navy);
						Strut(Root+FVector(-.049,0,0),Deck,.021,Ice);
						Sweep({{Deck-FVector(.092,0,0),.018,.013},{Deck,.054,.029},
							{Deck+FVector(.088,0,0),.034,.018}},Steel);
						Turret(Deck+FVector(0,0,.018),1.32);
						Panel(Deck+FVector(.089,0,0),{.004,.039,.005},White);
					}
				}
				Lock(.107,.28,.083);
			}
			void Forge()
			{
				const int Ribs=Dice.RandRange(4,5)+(Reinforced?2:0);
				const double Rise=Dice.FRandRange(.119f,.19f);
				Shield(Reinforced?.405:.325,Reinforced?.312:.197,-.115,.091);
				Sweep({{{-.378,0,0},.037,.035},{{-.302,0,0},.169,.105},{{-.126,0,0},.161,.069}},Navy);
				Command({-.245,0,.079},.102);
				Lock(-.134,.429,.116);
				for(double S:{-1.,1.})
				{
					const double Y=.16*S;
					Sweep({{{-.268,Y,-.042},.067,.059},{{.24,Y,-.047},.053,.057},{{.43,Y,-.046},.037,.027}},Steel);
					Strut({-.12,.15*S,-.061},{.13,.332*S,-.031},.042,Ice);
					Panel({.431,Y,-.046},{.004,.049,.031},Seam);
					for(int K=-2;K<=2;++K)
					{
						Panel({.434,Y,-.046+.006*K},{.003,.035,.002},K==0?White:Blue);
					}
					if(Reinforced)
					{
						// External heat exchanger and its feed and return pipes.
						for(double X:{.138,.306})
						{
							const FVector Base(X,Y,-.049),Joint(X,.24*S,.046);
							Strut(Base,Joint,.024,Steel);
							Strut(Joint,Joint-FVector(0,.08*S,0),.013,Ice);
						}
						const FVector Pipe(.108,.24*S,.046);
						Strut(Pipe,Pipe+FVector(.235,0,0),.039,Navy);
						for(int K=0;K<12;++K)
						{
							const FVector Ring=Pipe+FVector(.007+.02*K,0,0);
							Panel(Ring,{.008,.059,.063},K%3?Steel:Ice);
							Panel(Ring+FVector(0,0,.032),{.005,.036,.002},Blue);
						}
					}
					for(int I=0;I<Ribs;++I)
					{
						const double X=-.092+.459*I/(Ribs-1);
						const double Ht=Rise*(1.-.26*I/(Ribs-1));
						const FVector Foot(X,Y,-.02),Elbow(X-.032,Y*.97,Ht*.74),Tip(X-.044,S*.049,Ht);
						Panel(Foot,{.053,.089,.047},Ice);
						Strut(Foot,Elbow,.029,Navy);
						Strut(Elbow,Tip,.022,Ice);
						const FVector Jack=Foot+FVector(-.021,0,.018);
						const FVector Pin=Elbow-FVector(.013,0,.009);
						Strut(Jack,Pin,.008,Porcelain);
						Strut(Jack,Jack+(Pin-Jack)*.52,.014,Steel);
						for(double Side:{-1.,1.})
						{
							const FVector Hub=Elbow+FVector(Side*.016,0,0);
							Panel(Hub,{.01,.038,.036},Steel);
							Panel(Hub+FVector(Side*.006,0,0),{.004,.024,.022},Navy);
							Panel(Hub+FVector(Side*.009,0,0),{.002,.013,.011},Blue);
						}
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
					const FVector Upper(.057,S*Span,.186),Lower(.182,S*(.466-Span*.41),-.213);
					const FVector Knee=Reinforced?FVector(.038,S*.454,0):(Upper+Lower)*.5;
					Strut(Upper,Knee,.016,Ice);
					Strut(Knee,Lower,.017,Steel);
					if(Reinforced)
					{
						Battery(Knee);
						Strut(Upper-FVector(.064,0,0),Knee-FVector(.069,0,0),.012,Navy);
						Strut(Lower-FVector(.064,0,0),Knee-FVector(.069,0,0),.012,Navy);
					}
					for(int I=1;I<6;++I)
					{
						const FVector Node=Knee+((I%2?Upper:Lower)-Knee)*(I*.16);
						Panel(Node,{.025,.026,.027},Navy);
						Panel(Node+FVector(.013,0,0),{.002,.016,.006},Blue);
					}
					Strut({-.074,S*.043,-.239},{-.127,S*.097,-.379},.015,Ice);
					Panel({-.127,S*.097,-.379},{.009,.009,.009},Blue);
				}
				if(!Reinforced)
				{
					// Segmented ventral listening array supported by radial spars.
					for(int I=0;I<24;++I)
					{
						const FRotator Turn(0,15.*I,0);
						const FVector Rim=Core+Turn.RotateVector({.178,0,-.263});
						if(I%4==0) { Strut(Core-FVector(0,0,.225),Rim,.012,Steel); }
						const FVector Side=Turn.RotateVector({0,.024,0});
						Strut(Rim-Side,Rim+Side,.018,Navy);
						const FVector Lens=Rim+Turn.RotateVector({.009,0,0});
						Strut(Lens-Side*.82,Lens+Side*.82,.005,I%4?Blue:White);
					}
				}
				Lock(-.029,.172,.074);
			}
		};
	}

	void Geometry(EStationStyle Style,int32 Seed,double Diameter,UDynamicMesh* Hull,UDynamicMesh* BlueMesh,UDynamicMesh* WhiteMesh)
	{
		FWorks Yard{Hull,BlueMesh,WhiteMesh,Diameter,FRandomStream(Seed),(Seed&1)!=0};
		switch(Style)
		{
		case EStationStyle::AndorianRampart: Yard.Rampart(); break;
		case EStationStyle::AndorianForge: Yard.Forge(); break;
		case EStationStyle::AndorianWatch: Yard.Watch(); break;
		default: break;
		}
	}
}
