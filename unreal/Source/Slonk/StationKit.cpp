#include "StationKit.h"
#include "SpaceVessel.h"
#include "MeshPrims.h"

namespace SlonkStation
{
	using namespace SlonkMesh;

	FLayout Layout(EStationStyle Style, int32 Seed)
	{
		FRandomStream Dice(Seed);
		const int32 Arms = Style == EStationStyle::K7 ? 3 : Dice.RandRange(3,6);
		const int32 Levels = Dice.RandRange(2,4);
		const int32 Bays = Dice.RandRange(6,10);
		const double Reach = Dice.FRandRange(.305f,.345f);
		const double Spread = Dice.FRandRange(.89f,1.10f);
		return { Arms, Levels, Bays, Reach, Spread, Dice.FRand() < .5f };
	}

	namespace
	{
		FVector Rad(double Angle, double Radius, double Z=0)
		{
			return FRotator(0,Angle,0).RotateVector({Radius,0,Z});
		}

		struct FKit
		{
			UDynamicMesh *H, *C, *W;
			float D;
			FLayout L;

			void Plate(FVector P, FVector Extent, double Angle=0, int32 Slot=0) const
			{
				TGuardValue<int32> Use(CurrentMaterialID(), Slot);
				Box(H,P*D,Extent*D,FRotator(0,Angle,0));
			}

			void Beam(FVector A, FVector B, double Width, int32 Slot=1) const
			{
				TGuardValue<int32> Use(CurrentMaterialID(), Slot);
				Box(H,(A+B)*(.5*D),FVector((B-A).Size(),Width,Width)*D,(B-A).Rotation());
			}

			void Drum(FVector Base, double R, double Height, int32 Slot=0, int32 N=32) const
			{
				TGuardValue<int32> Use(CurrentMaterialID(),Slot);
				CylinderZ(H,Base*D,R*D,Height*D,N);
			}

			void Belt(FVector P, double Radius, double Width=.001, int32 Slot=1) const
			{
				TGuardValue<int32> Use(CurrentMaterialID(),Slot);
				TorusZ(H,P*D,Radius*D,Width*D,48,6);
			}

			// Short window groups leave space for unlit structural frames.
			void Ports(FVector P, double Radius, int32 Count, bool Warm=false) const
			{
				TGuardValue<int32> Use(CurrentMaterialID(),0);
				const double Width=Radius*3.2/Count;
				for (int32 I=0; I<Count; ++I)
				{
					if (I%6==0) { continue; }
					const double A=360.*I/Count;
					Box(Warm ? W : C,(P+Rad(A,Radius))*D,FVector(.002,Width,.00125)*D,FRotator(0,A,0));
				}
			}

			void Aerial(FVector Base, double Height) const
			{
				Drum(Base,.005,Height*.32,1,10);
				Drum(Base+FVector(0,0,.31*Height),.0019,Height*.69,0,8);
				Drum(Base+FVector(0,0,.66*Height),.004,.004,2,10);
			}

			void Outpost() const
			{
				// The paired flared skirts and narrow waist distinguish the central
				// concourse from the three lower, single-skirt terminal buildings.
				RevolveZ(H,FVector::ZeroVector,Scaled({{0,-.152},{.043,-.15},{.093,-.097},{.094,-.083},
					{.054,-.076},{.054,-.045},{.11,-.033},{.12,-.014},{.12,.001},
					{.085,.009},{.085,.056},{.108,.062},{.108,.074},{.048,.14},
					{.03,.16},{0,.163}},D,D),48);
				for (int Sign : {-1,1})
				{
					Belt({0,0,.028+Sign*.018},.085,.003);
				}
				Ports({0,0,.03},.085,42,true);
				Aerial({0,0,.154},.12);
				Drum({0,0,-.215},.003,.067,1,10);
				for (int I=0; I<L.Arms; ++I)
				{
					const double A=120.*I;
					const FVector P=Rad(A,L.Reach);
					const double R=.133*L.Spread;
					Plate(Rad(A,L.Reach*.5,-.014),{L.Reach-.09,.049,.026},A);
					for (int S : {-1,1})
					{
						const FVector Shift=Rad(A+90,S*.023);
						Beam(Rad(A,.09,-.021)+Shift,Rad(A,L.Reach-.05,-.021)+Shift,.009);
						Beam(Rad(A,.065,-.091)+Shift,Rad(A,L.Reach-.04,-.028)+Shift,.006);
					}
					RevolveZ(H,P*D,Scaled({{0,-.44},{.25,-.42},{.74,-.22},{.99,-.14},
						{1,-.09},{1,.004},{.87,.057},{.59,.091},{.33,.33},
						{.22,.42},{0,.43}},D*R,D*R),48);
					Ports(P+FVector(0,0,-.04*R),R,54);
					Belt(P+FVector(0,0,.004*R),R,.002,2);
					Drum(P+FVector(0,0,.41*R),.024,.012,1);
					Aerial(P+FVector(0,0,.41*R+.011),.065);
					for (int J=0; J<L.Bays; ++J)
					{
						const double B=A+360.*J/L.Bays;
						Beam(P+Rad(B,.34*R,.323*R),P+Rad(B,.6*R,.09*R),.003,2);
					}
					// Freight terminals carry a cargo lift and transfer deck
					// under each skirt. Passenger stations keep the pod clear.
					if (L.bService)
					{
						Drum(P+FVector(0,0,-.126),.026,.087,1,16);
						Drum(P+FVector(0,0,-.139),.064,.023,0,24);
						Ports(P+FVector(0,0,-.127),.064,24,true);
						Belt(P+FVector(0,0,-.139),.064,.003,2);
						for (int S : {-1,1})
						{
							Beam(P+Rad(A+S*90,.046,-.119),P+Rad(A+S*90,.086,-.026),.006);
							Beam(Rad(A,.077,-.108),P+Rad(A+S*90,.024,-.114),.008,0);
						}
					}
					if (I==0 || L.bService)
					{
						Plate(P+Rad(A,R,-.009),{.025,.036,.021},A,1);
						Plate(P+Rad(A,R+.013,-.009),{.002,.029,.014},A,2);
					}
				}
			}

			void Laboratory() const
			{
				// The platform hangs between a shallow observatory and an open
				// truss carrying the instrument drum. Leave daylight between labs.
				const double R=.287*L.Spread;
				// A second lab configuration trades the suspended tanks
				// for outrigger laboratories on braced radial galleries.
				const bool Outriggers = !L.bService;
				RevolveZ(H,FVector::ZeroVector,Scaled({{0,.123},{.68,.123},{.98,.144},{1,.159},
					{.995,.177},{.76,.181},{.73,.216},{.55,.239},{.26,.254},{0,.256}},R*D,D),64);
				Belt({0,0,.151},R*.992,.004);
				Ports({0,0,.167},R,72,true);
				Drum({0,0,.255},.045,.007,1);
				for (int J=0; J<12; ++J)
				{
					const double B=J*30.;
					Beam(Rad(B,.26*R,.254),Rad(B,.55*R,.239),.004,2);
					Beam(Rad(B,.55*R,.239),Rad(B,.73*R,.216),.004,2);
				}
				Drum({0,0,-.35},.025,.48,1);
				Drum({0,0,-.064},.115,.092,0,40);
				Ports({0,0,-.002},.115,36);
				Belt({0,0,-.046},.115,.006);
				for (int I=0; I<L.Arms; ++I)
				{
					const double A=I*360./L.Arms;
					if (Outriggers)
					{
						const FVector P=Rad(A,R*1.31);
						Plate(Rad(A,.67*R,-.018),{1.31*R,.036,.029},A);
						Beam(Rad(A,.066,-.2),P+FVector(0,0,-.032),.012);
						Drum(P+FVector(0,0,-.086),.047,.136,0,20);
						Belt(P+FVector(0,0,-.065),.047,.004,2);
						Ports(P+FVector(0,0,.021),.047,22);
						Aerial(P+FVector(0,0,.049),.069);
					}
					else
					{
						const FVector P=Rad(A,R*.65);
						Drum(P+FVector(0,0,.027),.041,.111,0,16);
						Drum(P+FVector(0,0,.018),.046,.014,1,16);
						Drum(P+FVector(0,0,.01),.021,.012,2,16);
						Beam(P+FVector(0,0,.065),Rad(A,.041,.077),.026);
					}
					for (int S : {-1,1})
					{
						Beam(Rad(A+S*18,.09,.124),Rad(A,.069,-.315),.009);
						Beam(Rad(A,.066,-.309),Rad(A+S*21,.091,-.052),.004,2);
					}
					for (int J=0; J<L.Levels; ++J)
					{
						const double Z=-.095-J*.047;
						Plate(Rad(A,.056,Z),{.079,.032,.027},A);
						Plate(Rad(A,.095,Z),{.008,.033,.023},A,2);
					}
				}
				for (int J=0; J<2*L.Bays; ++J)
				{
					const double B=360.*J/(2*L.Bays);
					Plate(Rad(B,R-.011,.181),{.022,.031,.009},B,1);
					if (J%3==0) { Aerial(Rad(B,R-.011,.184),.048); }
				}
				RevolveZ(H,FVector::ZeroVector,Scaled({{0,-.415},{.105,-.415},{.148,-.384},
					{.148,-.32},{.115,-.304},{.078,-.302},{.054,-.279},{0,-.279}},D,D),48);
				Ports({0,0,-.344},.148,48,true);
				for (int I=0; I<3; ++I) { Belt({0,0,-.379+.009*I},.148,.002); }
				Drum({0,0,-.54},.004,.129,1,10);
				for (int J=0; J<L.Bays; ++J)
				{
					const double A=360.*J/L.Bays;
					Drum(Rad(A,.096,-.458),.012,.052,2,12);
					Drum(Rad(A,.096,-.49),.002,.034,1,8);
				}
			}

			void Campus() const
			{
				// Offset paired stacks share transfer bridges and an underslung
				// service spine. Give each level its own rim, dorsal and reflector.
				const int Tiers=L.Levels;
				for (int S : {-1,1})
				{
					const FVector Root(.235*S,0,0);
					Drum(Root+FVector(0,0,-.32),.044,.57,1);
					for (int I=0; I<Tiers; ++I)
					{
						const double Ht=.178-.125*I;
						const FVector P=Root+FVector(0,0,Ht);
						const double R=(.198-.009*I)*L.Spread;
						RevolveZ(H,P*D,Scaled({{0,-.047},{.28,-.046},{.47,-.029},
							{.97,-.011},{1,-.006},{1,.006},{.95,.012},
							{.49,.023},{.29,.037},{0,.038}},D*R,D),48);
						Belt(P+FVector(0,0,-.006),R,.0016);
						Ports(P+FVector(0,0,.002),R,54,I%2==1);
						Plate(P+FVector(0,.148,.001),{.058,.168,.028},0,1);
						for (int J=0; J<L.Bays; ++J)
						{
							const double A=180.+180.*J/L.Bays;
							Beam(P+Rad(A,.49*R,.023),P+Rad(A,.94*R,.012),.0025,2);
						}
						Plate({0,.212,Ht},{.473,.034,.017},0,2);
					}
					Aerial(Root+FVector(0,0,.248),.097);
					Drum(Root+FVector(0,0,-.35),.061,.064,0);
					Ports(Root+FVector(0,0,-.322),.061,22);
					for (int J=0; J<L.Bays; ++J)
					{
						const double A=360.*J/L.Bays;
						const double Length=J%2==0 ? .129 : .071;
						Drum(Root+Rad(A,.043,-.345-Length),.004,Length,1,8);
					}
				}
				Plate({0,0,-.295},{.472,.065,.044},0,2);
				Plate({0,.209,.002},{.043,.05,.421},0,1);
				Beam({0,.21,-.19},{0,0,-.295},.033);
				for (int S : {-1,1}) { Beam({0,0,-.29},{.234*S,0,-.206},.014); }
			}

			void Shipyard() const
			{
				// Equipment belts start below the entire entrance assembly.
				const double R=.155*L.Spread;
				for (int I=0; I<24; ++I)
				{
					const double A=I*15.;
					Beam(Rad(A,.08,.48),Rad(A,.20,.46),.0025,1);
					Beam(Rad(A,.20,.46),Rad(A,.35,.42),.0025,1);
					Plate(Rad(A,.355,.418),{.022,.012,.008},A,2);
					Drum(Rad(A,.052,.478),.004,I%3==0?.057:.031,0,8);
				}
				Belt({0,0,.46},.2,.002);
				Belt({0,0,.42},.35,.003);
				Ports({0,0,-.482},.19,72,true);
				for (int I=0; I<L.Levels; ++I)
				{
					const double Z=-.192-I*.048;
					Drum({0,0,Z},R,.032,0,48);
					Belt({0,0,Z+.006},R,.004);
					Ports({0,0,Z+.021},R,48,I%2==0);
				}
				for (int I=0; I<2*L.Bays; ++I)
				{
					const double A=I*180./L.Bays;
					Plate(Rad(A,.105,-.099),{.039,.019,.136},A,1);
					Beam(Rad(A,.091,-.143),Rad(A,.241,.104),.014);
					Plate(Rad(A,.217,.069),{.045,.026,.087},A);
					Drum(Rad(A,.217,.012),.012,.03,2,10);
					if ((I%2==0) == L.bService)
					{
						Aerial(Rad(A,.153,.455),.056);
					}
				}
				for (int I=0; I<L.Arms; ++I)
				{
					const double A=360.*I/L.Arms;
					const double Length=L.bService ? .27 : .17;
					Plate(Rad(A,.10+.5*Length,-.178),{Length+.058,.026,.022},A,1);
					Beam(Rad(A,.091,-.262),Rad(A,.127+Length,-.18),.013,2);
					Plate(Rad(A,.128+Length,-.178),{.03,.054,.049},A);
					Plate(Rad(A,.144+Length,-.178),{.003,.047,.039},A,1);
					Box(W,Rad(A,.146+Length,-.165)*D,FVector(.001,.027,.002)*D,FRotator(0,A,0));
				}
				for (int I=0; I<4; ++I)
				{
					const double Z=.108+.033*I;
					const double Radius=Z<.12 ? Z*2.5 : .3+(Z-.12)*2.125;
					Belt({0,0,Z},Radius,.002,1);
				}
			}

			void Relay() const
			{
				const double Span=.383*L.Spread;
				// An open triangular backbone carries the dish arrays. Run each
				// chord continuously and alternate the orientation of its bracing.
				auto Joint=[&](int I,int J)
				{
					const FVector P=Rad(90.+120.*J,.046);
					return FVector(Span*(2.*I/L.Bays-1.),P.X,P.Y);
				};
				for(int J=0; J<3; ++J)
				{
					Beam(Joint(0,J),Joint(L.Bays,J),.011,0);
					for(int I=0; I<=L.Bays; ++I)
					{
						Beam(Joint(I,J),Joint(I,J+1),.005,2);
						if(I<L.Bays)
						{
							Beam(Joint(I,J),Joint(I+1,J+(I%2?1:-1)),.004,0);
						}
					}
				}
				for(int S : {-1,1})
				{
					const double X=S*Span;
					Plate({X,0,0},{.052,.107,.13},0,1);
					Plate({X,0,.066},{.061,.118,.019},0);
					Plate({X,0,-.072},{.038,.083,.04},0,2);
					Drum({X,0,-.251},.005,.166,0,10);
					Aerial({X,0,.074},.172);
					for (int K : {-1,1})
					{
						Plate({X,.051*K,.004},{.042,.012,.091},0);
						Beam({X,K*.044,.052},{X,0,.163},.004,2);
						Aerial({X,K*.041,.075},.071);
						Beam({X,0,-.208},{X,K*.038,-.077},.004,2);
						Box(W,FVector(X,.057*K,.021)*D,FVector(.034,.002,.003)*D);
					}
					const FVector Base(X+S*.047,0,.056);
					Beam({X,0,.053},Base,.014);
					Revolve(H,FTransform(FRotator(0,S>0?0:180,0).Quaternion()*FRotator(67,0,0).Quaternion(),Base*D),
						Scaled({{0,-.012},{.035,-.005},{.076,.019},{.076,.023},{.035,.003},{0,-.003}},D,D),32);
					Beam(Base,Base+FVector(S*.058,0,.024),.003,0);
				}
				for(int I=0; I<L.Levels; ++I)
				{
					const double X=(I-.5*(L.Levels-1))*.122;
					Plate({X,0,.014},{.084,.093,.08},0,1);
					Drum({X,0,.048},.048,.016,0,24);
					Ports({X,0,.057},.048,24);
					Drum({X,0,-.127},.023,.108,0,12);
					Aerial({X,0,.062},I%2?.095:.164);
					for (int S : {-1,1})
					{
						Beam({X,0,.021},{X,.154*S,.021},.018);
						Drum({X,.154*S,-.012},.033,.048,0,16);
						Ports({X,.154*S,.018},.033,14,true);
						Aerial({X,.154*S,.035},.063);
						Beam({X,0,-.095},{X,.15*S,.021},.005,0);
					}
				}
			}

			void Wheel(int Spokes) const
			{
				for (int I=0; I<Spokes; ++I)
				{
					const double A=I*360./Spokes;
					for (int S : {-1,1})
					{
						Beam(Rad(A,.068,S*.099),Rad(A,.445,S*.023),.009);
						Beam(Rad(A,.25,S*.068),Rad(A,.28),.008,2);
						Plate(Rad(A,.246,S*.063),{.08,.028,.022},A);
					}
					Drum(Rad(A,.365,-.052),.037,.104,1,16);
					Ports(Rad(A,.365,.032),.037,16,true);
					for (int J=0; J<L.Levels; ++J)
					{
						const double B=A+(J+.5)*360./(Spokes*L.Levels);
						Plate(Rad(B,.466,.052),{.055,.069,.029},B,2);
						Plate(Rad(B,.466,.068),{.044,.056,.007},B);
						if (J==0) { Aerial(Rad(B,.466,.07),.065); }
					}
				}
				if (L.bService)
				{
					Belt(FVector::ZeroVector,.29,.018,2);
					Belt({0,0,.017},.29,.003);
				}
			}
		};
	}

	void Build(UDynamicMesh* Hull, UDynamicMesh* Cool, UDynamicMesh* Warm,
		EStationStyle Style, int32 Seed, float Diameter)
	{
		TGuardValue<int32> Slot(CurrentMaterialID(),0);
		const FKit Kit{Hull,Cool,Warm,Diameter,Layout(Style,Seed)};
		switch (Style)
		{
		case EStationStyle::K7: Kit.Outpost(); break;
		case EStationStyle::Regula: Kit.Laboratory(); break;
		case EStationStyle::Campus: Kit.Campus(); break;
		case EStationStyle::Spacedock: Kit.Shipyard(); break;
		case EStationStyle::Relay: Kit.Relay(); break;
		case EStationStyle::Ring: Kit.Wheel(Kit.L.Arms); break;
		default: break;
		}
	}
}
