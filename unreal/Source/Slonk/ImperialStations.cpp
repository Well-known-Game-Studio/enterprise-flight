#include "ImperialStations.h"
#include "MeshPrims.h"
#include "OrionYards.h"
#include "AndorianYards.h"
#include "VulcanYards.h"
#include "TellariteYards.h"
#include "VesselDesign.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace SlonkYards
{
	using namespace SlonkMesh;

	EStationStyle ForSpecies(const FString& Species,int32 Seed)
	{
		if (Species.Equals(TEXT("Klingon"),ESearchCase::IgnoreCase)) { return EStationStyle::KlingonFortress; }
		if (Species.Equals(TEXT("Romulan"),ESearchCase::IgnoreCase)) { return EStationStyle::RomulanAerie; }
		if (Species.Equals(TEXT("Tellarite"),ESearchCase::IgnoreCase))
		{
			const EStationStyle Sites[]={EStationStyle::TellariteFoundry,EStationStyle::TellariteTerminal,EStationStyle::TellariteMine};
			return Sites[uint32(Seed)%3u];
		}
		if (Species.Equals(TEXT("Vulcan"),ESearchCase::IgnoreCase))
		{
			const EStationStyle Sites[]={EStationStyle::VulcanConsulate,EStationStyle::VulcanShipyard,EStationStyle::VulcanObservatory};
			return Sites[uint32(Seed)%3u];
		}
		if (Species.Equals(TEXT("Andorian"),ESearchCase::IgnoreCase))
		{
			const EStationStyle Sites[]={EStationStyle::AndorianRampart,EStationStyle::AndorianForge,EStationStyle::AndorianWatch};
			return Sites[uint32(Seed)%3u];
		}
		if (Species.Equals(TEXT("Orion"),ESearchCase::IgnoreCase))
		{
			const uint32 Draw=uint32(Seed)%5u;
			if (Draw==1u) { return EStationStyle::OrionRefuge; }
			return Draw==2u || Draw==4u ? EStationStyle::OrionSalvage : EStationStyle::OrionExchange;
		}
		return EStationStyle::NativeOrbital;
	}

	const TCHAR* YardName(EStationStyle S)
	{
		switch(S)
		{
		case EStationStyle::KlingonFortress: return TEXT("Klingon Fortress");
		case EStationStyle::RomulanAerie: return TEXT("Romulan Aerie");
		case EStationStyle::TellariteFoundry: return TEXT("Tellarite Foundry");
		case EStationStyle::TellariteTerminal: return TEXT("Tellarite Cargo Terminal");
		case EStationStyle::TellariteMine: return TEXT("Tellarite Mining Station");
		case EStationStyle::VulcanConsulate: return TEXT("Vulcan Consulate");
		case EStationStyle::VulcanShipyard: return TEXT("Vulcan Shipyard");
		case EStationStyle::VulcanObservatory: return TEXT("Vulcan Observatory");
		case EStationStyle::AndorianRampart: return TEXT("Andorian Rampart");
		case EStationStyle::AndorianForge: return TEXT("Andorian Forge");
		case EStationStyle::AndorianWatch: return TEXT("Andorian Watchtower");
		case EStationStyle::OrionExchange: return TEXT("Orion Exchange");
		case EStationStyle::OrionSalvage: return TEXT("Orion Breakers");
		case EStationStyle::OrionRefuge: return TEXT("Orion Storage Depot");
		default: return TEXT("Orbital");
		}
	}

	EStarshipClass Patrol(EStationStyle S,int32 Index,int32 StationSeed)
	{
		if (S==EStationStyle::KlingonFortress) { return Index%2 ? EStarshipClass::D7 : EStarshipClass::Ktinga; }
		if (S==EStationStyle::RomulanAerie)
		{
			// Rotate the regular pair by station without consuming the traffic stream.
			constexpr EStarshipClass Ships[]={EStarshipClass::RomulanEscort,EStarshipClass::RomulanScout,EStarshipClass::RomulanStormwing};
			constexpr uint32 N=UE_ARRAY_COUNT(Ships);
			return Ships[(uint32(StationSeed)%N+uint32(Index)%N)%N];
		}
		if (IsTellariteYard(S))
		{
			if (Index%2) { return S==EStationStyle::TellariteMine ? EStarshipClass::TellariteFreighter : EStarshipClass::TellariteTug; }
			return S==EStationStyle::TellariteTerminal ? EStarshipClass::TellariteFreighter : EStarshipClass::TellariteCruiser;
		}
		if (IsVulcanYard(S))
		{
			return Index%2 ? EStarshipClass::VulcanSurvey : EStarshipClass::VulcanCruiser;
		}
		if (IsAndorianYard(S))
		{
			if (Index%2) { return EStarshipClass::AndorianEscort; }
			return S==EStationStyle::AndorianWatch ? EStarshipClass::AndorianPatrol : EStarshipClass::AndorianCruiser;
		}
		if (IsOrionYard(S))
		{
			if (Index%2) { return EStarshipClass::OrionInterceptor; }
			return S==EStationStyle::OrionRefuge ? EStarshipClass::OrionPirate : EStarshipClass::OrionMerchant;
		}
		return EStarshipClass::Visitor;
	}

	void Finish(UMaterialInstanceDynamic* Mat,EStationStyle S,float Diameter,int32 Seed,int32 Slot)
	{
		if (IsTellariteYard(S))
		{
			SlonkDesign::TellariteFinish(Mat,Diameter,Seed,Slot==5?0:Slot);
			if (Mat && (Slot==0 || Slot==3 || Slot==5))
			{
				const float Wear=SlonkTellariteYards::Wear(Seed);
				Mat->SetScalarParameterValue(TEXT("PlateStrength"),Slot==5?1.f:.79f);
				Mat->SetScalarParameterValue(TEXT("PlateContrast"),.34f+.24f*Wear);
				Mat->SetScalarParameterValue(TEXT("PlateCourses"),Slot==3?24.f:41.f);
				Mat->SetScalarParameterValue(TEXT("Roughness"),(Slot==5?.68f:Slot==3?.31f:.42f)+Wear*.15f);
				Mat->SetVectorParameterValue(TEXT("PlateTint"),FLinearColor(1.18f,.93f,.71f));
			}
			return;
		}
		if (IsVulcanYard(S))
		{
			SlonkDesign::VulcanFinish(Mat,Diameter,Seed,Slot);
			if (Mat && Slot==0)
			{
				Mat->SetScalarParameterValue(TEXT("Roughness"),SlonkVulcanYards::FinishFor(Seed).Roughness);
				Mat->SetScalarParameterValue(TEXT("PlateCourses"),36.f);
				Mat->SetScalarParameterValue(TEXT("PlateContrast"),.45f);
			}
			return;
		}
		if (IsAndorianYard(S)) { SlonkDesign::AndorianFinish(Mat,Diameter,Seed,Slot); return; }
		if (IsOrionYard(S)) { SlonkOrionYards::Finish(Mat,S,Diameter,Seed,Slot); return; }
		const bool Green=S==EStationStyle::RomulanAerie;
		Mat->SetScalarParameterValue(TEXT("PlateStyle"),Green?4.f:3.f);
		Mat->SetScalarParameterValue(TEXT("PlateRadius"),Diameter*.34f);
		Mat->SetScalarParameterValue(TEXT("PlateCourses"),Green?32.f:26.f);
		Mat->SetScalarParameterValue(TEXT("PlateStrength"),Slot==1?0.f:.94f);
		Mat->SetScalarParameterValue(TEXT("PlateSeed"),float(uint32(Seed)%1024));
		Mat->SetScalarParameterValue(TEXT("PlateRadial"),0.f);
		Mat->SetScalarParameterValue(TEXT("PlateShear"),Green?-.23f:.24f);
		Mat->SetScalarParameterValue(TEXT("PlateContrast"),.34f);
		Mat->SetScalarParameterValue(TEXT("Metallic"),Slot==3?.68f:Green?.37f:.49f);
		Mat->SetScalarParameterValue(TEXT("Roughness"),Slot==1?.72f:Green?.32f:.52f);
	}

	// Local X points out of a berth. Coordinates are fractions of station diameter.
	struct FYard
	{
		UDynamicMesh *H,*L,*W;
		double D;
		double Yaw=0;
		FVector At(FVector P) const { return FRotator(0,Yaw,0).RotateVector(P)*D; }
		void Block(FVector P,FVector Size,int Slot=0,double Turn=0) const
		{
			TGuardValue<int32> Use(CurrentMaterialID(),FMath::Max(0,Slot));
			Box(Slot==-1?L:Slot==-2?W:H,At(P),Size*D,FRotator(0,Yaw+Turn,0));
		}
		void Body(TArray<FVector2D> Profile,int Slot,int Sides=48,FVector P=FVector::ZeroVector) const
		{
			TGuardValue<int32> Use(CurrentMaterialID(),FMath::Max(0,Slot));
			for (auto& V:Profile) { V*=D; }
			RevolveZ(Slot==-1?L:H,At(P),MoveTemp(Profile),Sides);
		}
		void Blade(TArray<FVector2D> Shape,double Width,double Side,int Slot) const
		{
			TGuardValue<int32> Use(CurrentMaterialID(),Slot);
			for (auto& V:Shape) { V*=D; }
			Extrude(H,At({0,Side,0}),At({1,0,0})/D,FVector::UpVector,MoveTemp(Shape),Width*D);
		}
		void Ports(double Radius,double Z,int N)
		{
			TGuardValue<double> Reset(Yaw,0.);
			for(int I=0;I<N;++I)
			{
				Yaw=360.*I/N;
				if(I%7!=0 && I%11!=0) { Block({Radius,0,Z},{.002,3.*Radius/N,.0016},-2); }
			}
		}
		// Structural members share the same station-local frame as the docking arms.
		void Member(FVector A,FVector B,double Width,int Slot) const
		{
			TGuardValue<int32> Use(CurrentMaterialID(),Slot);
			Box(H,At((A+B)*.5),FVector((B-A).Size(),Width,Width)*D,At(B-A).Rotation());
		}

		void Gantry(double Reach,double Sign,int Arms)
		{
			const double Y=.086*Sign;
			// Twin lift towers, with catwalks looking down into the repair slot.
			for(int J=0;J<2;++J)
			{
				const double X=.17+J*.028, Top=.202-.057*J+.014*(Arms-3);
				Blade({{X-.014,.012},{X+.014,.012},{X+.011,Top-.047},{X-.006,Top}},.019,Y,2);
				for(int K=0;K<4;++K)
				{
					const double Z=.046+.023*K;
					Block({X,Y,Z},{.032,.024,.006},K==2?3:1);
					Block({X+.016,Y,Z},{.0018,.014,.002},-2);
				}
				Block({X-.006,Y,Top-.006},{.005,.006,.005},-1);
			}
			// Exposed service pipes and diagonal bracing along the outer face.
			const double Outer=.117*Sign;
			for(double Z:{-.089,-.049})
			{
				Member({.225,Outer,Z},{Reach-.022,Outer,Z},.008,3);
			}
			const double Pitch=(Reach-.284)/6.;
			for(int K=0;K<6;++K)
			{
				const double X=.267+K*Pitch;
				Member({X,Outer,K%2?-.049:-.089},{X+Pitch,Outer,K%2?-.089:-.049},.005,1);
			}
			// Outboard handling crane. The inner passage stays open.
			const double X=Reach-.064;
			Blade({{X-.03,-.065},{X+.022,-.048},{X+.012,.026},{X-.007,.059}},.026,Y,0);
			Block({X,Y,.043},{.044,.03,.015},1);
			Block({X+.022,Y,.043},{.002,.022,.003},-2);
			Member({X,Y,.056},{X-.067,Y,.086},.009,2);
			Member({X,Y,.031},{X-.067,Y,.086},.004,3);
			Block({X-.066,Y,.082},{.011,.015,.009},3);
			Block({X-.066,Y,.076},{.006,.008,.003},-1);
		}

		void Fortress(FRandomStream& R)
		{
			const int Arms=R.RandRange(3,5);
			const double Crown=R.FRandRange(.175f,.264f);
			const double Reach=R.FRandRange(.405f,.49f);
			Body({{0,-.315},{.029,-.315},{.042,-.24},{.085,-.215},{.085,-.18},{.06,-.155},
				{.066,-.087},{.129,-.055},{.13,.052},{.103,.09},{.076,.105},{.055,Crown},{0,Crown}},0,12);
			for(int I=0;I<4;++I)
			{
				const double Z=.085+I*(Crown-.084)/4.,A=.112-.013*I;
				Body({{0,Z},{A,Z},{A,Z+.014},{A-.013,Z+.027},{0,Z+.027}},I%2?2:0);
				Ports(A,Z+.008,64);
			}
			Body({{0,Crown},{.042,Crown},{.032,Crown+.028},{.011,Crown+.034},{.006,Crown+.082},{0,Crown+.082}},3,8);
			for(double Z:{-.242,-.163,-.124,-.101})
			{
				const double A=Z<-.2?.051:.074;
				Body({{0,Z},{A,Z},{A,Z+.009},{0,Z+.009}},1,24);
				Body({{0,Z+.003},{A+.001,Z+.003},{A+.001,Z+.006},{0,Z+.006}},-1,24);
			}
			for(int I=0;I<Arms;++I)
			{
				Yaw=360.*I/Arms;
				Blade({{.05,-.055},{.153,-.105},{.215,-.084},{.24,.028},{.129,.077},{.086,.14}},.135,0,0);
				Blade({{.067,.078},{.19,.044},{.145,.106},{.083,.178}},.048,0,2);
				// Armored eyebrow over the bay, with a sawtooth radiator bank.
				for(int J=-3;J<=3;++J)
				{
					const double X=.224-.009*FMath::Abs(J);
					Blade({{.121,.064},{X,.025},{X,.046},{.126,.104}},.014,J*.016,J%2?0:2);
					Block({X,J*.016,.035},{.003,.01,.003},-2);
				}
				for(double Side:{-1.,1.})
				{
					Member({.058,Side*.025,-.174},{.29,Side*.089,-.094},.016,2);
					Member({.09,Side*.036,-.10},{.246,Side*.086,-.103},.011,3);
				}
				// Recessed hatch, sill and paired independent repair booms.
				Block({.23,0,-.031},{.03,.139,.103},1);
				for(int J=-4;J<=4;++J)
				{
					Block({.246,.013*J,-.032},{.004,.012,.072},2);
				}
				// Raised ribs, black inset shutters and alternating lock indicators.
				for(int J=-4;J<=4;++J)
				{
					Block({.248,.013*J,-.033},{.0016,.009,.057},1);
					for(int K=0;K<5;++K)
					{
						Block({.249,.013*J,-.055+.011*K},{.001,.0075,.0086},J%2?0:2);
					}
					Block({.249,.013*J,-.001},{.002,.006,.0016},J%3?-2:-1);
				}
				for(int J=0;J<8;++J)
				{
					Block({.249+.012*J,0,-.078},{.0108,.098,.002},J%2?2:1);
					Block({.249+.012*J,0,-.0768},{.006,.0013,.0008},-2);
				}
				Block({.248,0,.009},{.006,.117,.003},-1);
				Block({.285,0,-.083},{.117,.145,.009},2);
				for(double Sign:{-1.,1.})
				{
					const double Y=.086*Sign;
					Blade({{.103,-.036},{.215,-.112},{Reach-.07,-.117},{Reach,-.069},{Reach-.018,-.032},
						{.299,-.041},{.194,.055},{.131,.069}},.048,Y,0);
					Blade({{.14,.042},{.275,-.026},{.239,.021},{.16,.072}},.035,Y,3);
					Block({.281,Y*.67,-.078},{.083,.003,.0016},-2);
					for(int J=0;J<7;++J)
					{
						const double X=.267+J*(Reach-.284)/6.;
						Block({X,Y,-.038},{.014,.045,.012},1);
						for(int K=-1;K<=1;++K)
						{
							Block({X,Y+K*.012,-.031},{.009,.008,.003},K==0?3:2);
						}
						Block({X,Y,-.071},{.013,.056,.06},J%3?2:3);
						Block({X,Y*.667,-.053},{.006,.003,.004},-1);
						Block({X,Y*1.33,-.068},{.008,.003,.0025},-2);
					}
					Gantry(Reach,Sign,Arms);
				}
			}
		}

		// Sweep a lenticular section along a curved planform. Local Y spans the
		// wing and local X measures the chord, so the outer feathers taper freely.
		template<class F> void Foil(int Slot,int Steps,F Section) const
		{
			TGuardValue<int32> Use(CurrentMaterialID(),FMath::Max(0,Slot));
			TArray<FVector2D> Lens;
			for(int I=0;I<12;++I)
			{
				const double A=I*UE_DOUBLE_PI/6.;
				Lens.Add({FMath::Cos(A),FMath::Sin(A)});
			}
			TArray<FTransform> Path;
			for(int I=0;I<=Steps;++I)
			{
				FVector P;
				double Width,Height;
				Section(double(I)/Steps,P,Width,Height);
				Path.Emplace(FRotator(0,Yaw+90.,0),At(P),FVector(1.,Width*D,Height*D));
			}
			PF::AppendSweepPolygon(Slot==-1?L:H,Opts(),FTransform::Identity,Lens,Path);
		}
		// Feather vanes follow the upper and lower pressure hulls. Vary the
		// trailing edge and seam spacing independently of the window rhythm.
		void Vanes(double Sign,double Sweep,double Rise,int Count)
		{
			for(double Side:{-1.,1.})
			{
				for(int J=0;J<Count;++J)
				{
					const double Start=.11+.78*J/Count;
					for(int Layer=0;Layer<2;++Layer)
					{
						Foil(Layer?3:J%3?2:0,8,[&](double U,FVector& P,double& B,double& Ht)
						{
							const double T=Side*(Start+.744*U/Count),A=1.-T*T;
							const double Chord=.142-.12*T*T;
							const double Span=FMath::Sin(UE_DOUBLE_PI*U);
							const double Leading=.66-.47*U;
							P={.135-Sweep*T*T+Chord*(Leading-(Layer?0.:.42)),
								.495*T,Sign*(Rise*A+(.042-.035*T*T)*(Layer?.92:.91))};
							B=Layer?.003*A+.0005:Chord*(.04+.53*Span);
							Ht=Layer?.002+.006*A:.003+.011*A*Span;
						});
					}
				}
			}
		}

		void Aerie(FRandomStream& R)
		{
			const double Sweep=R.FRandRange(.235f,.365f),Rise=R.FRandRange(.105f,.176f);
			const int Plumes=R.RandRange(8,13);
			auto Point=[&](double T,double Sign)
			{
				return FVector(.135-Sweep*T*T,.495*T,Sign*Rise*(1.-T*T));
			};
			for(double Sign:{1.,-1.})
			{
				Foil(Sign>0?0:2,64,[&](double U,FVector& P,double& B,double& Ht)
				{
					const double T=2*U-1;
					P=Point(T,Sign); B=.142-.12*T*T; Ht=.042-.035*T*T;
				});
				Vanes(Sign,Sweep,Rise,Plumes);
				for(int Band=0;Band<2;++Band)
				{
					Foil(Band?3:1,52,[&](double U,FVector& P,double& B,double& Ht)
					{
						const double T=(2*U-1)*.98;
						P=Point(T,Sign)+FVector((.142-.12*T*T)*(Band?.64:.97),0,Sign*(Band?.78:.0)*(.042-.035*T*T));
						B=Band?.006:.012; Ht=Band?.002:.006;
					});
				}
				for(int J=-Plumes;J<Plumes;++J)
				{
					Foil(J%3?0:2,8,[&](double U,FVector& P,double& B,double& Ht)
					{
						const double T=(J+.06+.88*U)/Plumes,A=1.-T*T;
						P=Point(T,Sign)+FVector(-(.066+.087*(J>=0?U:1.-U))*A,0,Sign*.026*A);
						B=.081*A+.004; Ht=.021*A+.002;
					});
				}
				for(int I=-56;I<=56;++I)
				{
					if(I%6==0) { continue; }
					const double T=I/59.;
					const FVector P=Point(T,Sign)+FVector(.142-.12*T*T+.009,0,0);
					Block(P,{.003,.005,.0019},-2,FMath::RadiansToDegrees(FMath::Atan2(2.*T*(Sweep+.12),.495)));
				}
			}
			// The central spindle bridges both crescents. A suspended pearl at
			// either end leads into a stepped, illuminated collar.
			Body({{0,-Rise-.089},{.033,-Rise-.063},{.05,-Rise},{.042,-.082},{.065,-.047},
				{.065,.047},{.042,.082},{.061,Rise},{.036,Rise+.074},{0,Rise+.103}},2,48,{.115,0,0});
			for(double Sign:{-1.,1.})
			{
				const double Z=Sign*(Rise+.051);
				Body({{0,Z-.006},{.051,Z-.006},{.051,Z+.006},{0,Z+.006}},3,48,{.115,0,0});
				Body({{0,Z-.002},{.052,Z-.002},{.052,Z+.002},{0,Z+.002}},-1,48,{.115,0,0});
			}
			// Long-span yards carry a raised secondary observation crescent.
			if (Sweep>.32)
			{
				Foil(2,44,[&](double U,FVector& P,double& B,double& Ht)
				{
					const double T=2*U-1;
					P={.073-.093*T*T,.344*T,Rise*(1.04-.52*T*T)+.094*(1.-T*T)};
					B=.049-.034*T*T; Ht=.014-.009*T*T;
				});
			}
			if (Rise<.13)
			{
				Body({{0,-Rise-.168},{.01,-Rise-.164},{.03,-Rise-.084},{.048,-Rise-.066},
					{.053,-Rise-.055},{.03,-Rise-.035},{0,-Rise-.035}},2,40,{.115,0,0});
			}
			for(int Ring=0;Ring<5;++Ring)
			{
				const double Z=(Ring-2)*.018;
				Body({{0,Z-.004},{.069,Z-.004},{.069,Z+.004},{0,Z+.004}},Ring==2?3:1,48,{.115,0,0});
				Body({{0,Z-.001},{.07,Z-.001},{.07,Z+.001},{0,Z+.001}},-1,48,{.115,0,0});
			}
			for(double Side:{-1.,1.})
			{
				// Open forward approach with dark rear lock and lit curved sill.
				const double Y=.213*Side,X=.135-Sweep*.185;
				Block({X-.095,Y,0},{.019,.135,.084},1);
				// Layered pressure doors echo the taper of the wing feathers.
				for(int K=-6;K<=6;++K)
				{
					const double T=K/6.;
					Block({X-.084,Y+.008*T*6,0},{.004,.0075,.079-.019*T*T},K%2?0:2);
					for(double Z:{-1.,1.})
					{
						Block({X-.0815,Y+.008*K,Z*(.034-.009*T*T)},{.0016,.006,.002},-1);
						Block({X-.0815,Y+.008*K,Z*(.029-.009*T*T)},{.0014,.007,.003},3);
					}
				}
				Block({X-.081,Y,0},{.003,.003,.055},1);
				for(int K=-2;K<=2;++K) { Block({X-.079,Y,K*.006},{.0014,.002,.002},-2); }
				for(double S:{-1.,1.})
				{
					Block({X-.097,Y+S*.063,0},{.036,.015,1.82*Rise},2);
					for(int K=-3;K<=3;++K)
					{
						Block({X-.078,Y+S*.063,K*.015},{.005,.016,.008},3);
						Block({X-.075,Y+S*.063,K*.015},{.002,.009,.002},-2);
					}
					for(int Rail=0;Rail<2;++Rail)
					{
						Foil(Rail?-1:2,24,[&](double U,FVector& P,double& B,double& Ht)
						{
							const double T=2*U-1.;
							P={X+(Rail?.117:.015)-.044*T*T,Y+.067*T,S*(.052-.019*T*T)};
							B=Rail?.003:.106; Ht=Rail?.0016:.009;
						});
					}
					for(int I=0;I<6;++I)
					{
						Block({X-.088+.027*I,Y+.045*S,-.034},{.013,.005,.004},3);
						Block({X-.088+.027*I,Y+.045*S,-.0315},{.009,.002,.0016},-2);
					}
				}
				// Paired spindle-shaped outriggers tie the tips together.
				const FVector Tip=Point(.87*Side,0);
				const double Depth=Rise*.37;
				Body({{0,-Depth},{.024,-Depth*.64},{.032,0},{.024,Depth*.64},{0,Depth}},1,32,Tip);
				for(double Z:{-.013,0.,.013})
				{
					Body({{0,Z-.004},{.034,Z-.004},{.034,Z+.004},{0,Z+.004}},3,32,Tip);
					Body({{0,Z-.0013},{.035,Z-.0013},{.035,Z+.0013},{0,Z+.0013}},-1,32,Tip);
				}
				// Saddle the lock with tapered ribs that meet the inner wings.
				for(double Z:{-1.,1.})
				{
					Foil(2,24,[&](double U,FVector& P,double& B,double& Ht)
					{
						const double T=2*U-1.;
						P={X-.062-.027*T*T,Y+.099*T,Z*(.068+(Rise*.79-.068)*T*T)};
						B=.034-.018*T*T; Ht=.012-.005*T*T;
					});
				}
			}
		}
	};

	void Geometry(EStationStyle S,int32 Seed,double Diameter,UDynamicMesh* Hull,UDynamicMesh* Lights,UDynamicMesh* Windows)
	{
		if (IsTellariteYard(S)) { SlonkTellariteYards::Geometry(S,Seed,Diameter,Hull,Lights,Windows); return; }
		if (IsVulcanYard(S)) { SlonkVulcanYards::Geometry(S,Seed,Diameter,Hull,Lights,Windows); return; }
		if (IsAndorianYard(S)) { SlonkAndorianYards::Geometry(S,Seed,Diameter,Hull,Lights,Windows); return; }
		if (IsOrionYard(S)) { SlonkOrionYards::Geometry(S,Seed,Diameter,Hull,Lights,Windows); return; }
		FYard Yard{Hull,Lights,Windows,Diameter};
		FRandomStream R(Seed);
		if(S==EStationStyle::RomulanAerie) { Yard.Aerie(R); }
		else if(S==EStationStyle::KlingonFortress) { Yard.Fortress(R); }
	}
	void Build(ASpaceStation& Station,UDynamicMesh* Hull,UDynamicMesh* Lights,UDynamicMesh* Windows)
	{
		const auto S=Station.GetBuiltStyle();
		if(IsTellariteYard(S))
		{
			const float Wear=SlonkTellariteYards::Wear(Station.Seed);
			const float Steel=.406f-.135f*Wear;
			Station.HullColor={Steel*1.08f,Steel*1.045f,Steel*.98f};
			Station.HullAccentColors={{.036f,.045f,.047f},{.144f,.181f,.206f},{.62f-.24f*Wear,.302f-.15f*Wear,.086f},{.69f,.65f,.52f},{.145f,.082f,.059f}};
			Station.GlowColor={.098f,1.f,.32f};
			Station.WarmGlowColor={1.f,.36f,.102f};
		}
		else if(IsVulcanYard(S))
		{
			const auto Patina=SlonkVulcanYards::FinishFor(Station.Seed);
			Station.HullColor=Patina.Body;
			Station.HullAccentColors={{.055f,.027f,.028f},Patina.Trim,Patina.Recess,{.85f,.63f,.395f}};
			Station.GlowColor={1.f,.028f,.009f};
			Station.WarmGlowColor={1.f,.65f,.31f};
		}
		else if(IsAndorianYard(S))
		{
			Station.HullColor=S==EStationStyle::AndorianForge ? FLinearColor(.20f,.31f,.406f) : FLinearColor(.128f,.226f,.37f);
			Station.HullAccentColors={{.024f,.052f,.094f},{.35f,.54f,.66f},{.095f,.142f,.205f},{.73f,.81f,.83f}};
			Station.GlowColor={.046f,.44f,1.f};
			Station.WarmGlowColor={.69f,.88f,1.f};
		}
		else if(IsOrionYard(S)) { SlonkOrionYards::Palette(Station,S); }
		else if(S==EStationStyle::RomulanAerie)
		{
			Station.HullColor={.096f,.343f,.216f};
			Station.HullAccentColors={{.018f,.048f,.04f},{.15f,.46f,.33f},{.52f,.403f,.154f}};
			Station.GlowColor={.12f,1.f,.41f};
			Station.WarmGlowColor={.62f,.97f,.91f};
		}
		else
		{
			Station.HullColor={.265f,.279f,.193f};
			Station.HullAccentColors={{.038f,.036f,.032f},{.146f,.151f,.118f},{.52f,.195f,.065f}};
			Station.GlowColor={1.f,.036f,.009f};
			Station.WarmGlowColor={1.f,.59f,.193f};
		}
		Geometry(S,Station.Seed,Station.SizeCm,Hull,Lights,Windows);
	}
}
