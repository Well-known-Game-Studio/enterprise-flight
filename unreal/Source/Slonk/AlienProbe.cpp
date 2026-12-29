#include "AlienProbe.h"
#include "MeshPrims.h"
#include "GeometryScript/MeshNormalsFunctions.h"
#include "Components/DynamicMeshComponent.h"
#include "DynamicMesh/DynamicMeshAttributeSet.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "RcsThrusterComponent.h"

namespace SlonkAlienProbes
{
	using namespace SlonkMesh;
	enum EFinish { Lamp=-2, Drive=-1, Shell, Gasket, Trim, Inlay, Edge };
	const FVector X=FVector::ForwardVector,Y=FVector::RightVector,Z=FVector::UpVector;

	struct FSpec { const TCHAR* Label; float Length; bool Cloaks; };
	FSpec Spec(EAlienProbeType Type)
	{
		switch(Type)
		{
		case EAlienProbeType::KlingonScout: return {TEXT("Klingon reconnaissance probe"),295.f,false};
		case EAlienProbeType::KlingonSentry: return {TEXT("Klingon sensor sentry"),385.f,false};
		case EAlienProbeType::RomulanGlider: return {TEXT("Romulan glider probe"),340.f,true};
		case EAlienProbeType::RomulanWatcher: return {TEXT("Romulan surveillance probe"),465.f,true};
		case EAlienProbeType::OrionTalon: return {TEXT("Orion salvage talon"),410.f,false};
		case EAlienProbeType::OrionProspector: return {TEXT("Orion mineral prospector"),485.f,false};
		case EAlienProbeType::AndorianLance: return {TEXT("Andorian reconnaissance lance"),325.f,false};
		case EAlienProbeType::AndorianArc: return {TEXT("Andorian sensor arc"),440.f,false};
		case EAlienProbeType::VulcanMeridian: return {TEXT("Vulcan Meridian survey probe"),415.f,false};
		case EAlienProbeType::VulcanObservatory: return {TEXT("Vulcan deep-space observatory"),540.f,false};
		case EAlienProbeType::TellariteInspector: return {TEXT("Tellarite inspection drone"),365.f,false};
		case EAlienProbeType::TellariteCorer: return {TEXT("Tellarite core sampler"),465.f,false};
		}
		checkNoEntry();
		return {TEXT("Probe"),300.f,false};
	}

	// The stem retracts inside the central pressure casing.
	FVector Socket(EAlienProbeType Type)
	{
		switch(Type)
		{
		case EAlienProbeType::KlingonScout: return {-.216,0,.144};
		case EAlienProbeType::KlingonSentry: return {.235,0,.139};
		case EAlienProbeType::OrionTalon:
		case EAlienProbeType::OrionProspector: return {-.076,0,.124};
		case EAlienProbeType::AndorianLance:
		case EAlienProbeType::AndorianArc: return {.051,0,.101};
		case EAlienProbeType::VulcanMeridian:
		case EAlienProbeType::VulcanObservatory: return {.165,0,.126};
		case EAlienProbeType::TellariteInspector: return {.092,0,.169};
		case EAlienProbeType::TellariteCorer: return {.092,0,.147};
		default: return {.236,0,.112};
		}
	}
	FTransform ScannerPose(EAlienProbeType Type,double Phase,double Time,double Length)
	{
		const double Ease=Phase*Phase*(3.-2.*Phase);
		const double Sweep=Ease*FMath::Sin(2.8*Time)*(Spec(Type).Cloaks?54.:38.);
		return FTransform(FRotator(0,Sweep,0),(Socket(Type)+Z*(.032+.124*Ease))*Length);
	}

	// Shorter outriggers put the top lens in the rotating head's path.
	// Sweep the pods aft as they move inboard to preserve clearance.
	double SentryPodX(double Span)
	{
		return .014-FMath::Max(0.,.374-Span);
	}

	bool IsRingProbe(EAlienProbeType Type)
	{
		return Type==EAlienProbeType::VulcanMeridian || Type==EAlienProbeType::VulcanObservatory;
	}
	bool IsIndustrialProbe(EAlienProbeType Type)
	{
		return Type==EAlienProbeType::TellariteInspector || Type==EAlienProbeType::TellariteCorer;
	}
	double RingRadius(EAlienProbeType Type,int32 Seed,double Side)
	{
		const double R=FRandomStream(Seed).FRandRange(.222f,.248f)+.037*(uint32(Seed)%3u);
		if(Type==EAlienProbeType::VulcanMeridian) { return R; }
		return R*(Side>0?1.21:.87);
	}

	bool HasEquipment(EAlienProbeType Type)
	{
		return IsRingProbe(Type) || IsIndustrialProbe(Type) || Type==EAlienProbeType::OrionTalon || Type==EAlienProbeType::AndorianArc;
	}

	double OutriggerSpan(EAlienProbeType Type,int32 Seed)
	{
		const int Kit=int(uint32(Seed)%3u);
		FRandomStream Stream(Seed);
		if(Type==EAlienProbeType::OrionTalon || Type==EAlienProbeType::OrionProspector)
		{
			return Stream.FRandRange(.222f,.253f)+.043*Kit;
		}
		return Stream.FRandRange(.30f,.336f)+Kit*.061+(Type==EAlienProbeType::AndorianArc?.086:0.);
	}

	FVector PivotPoint(EAlienProbeType Type,int32 Seed,double Side)
	{
		const int Kit=int(uint32(Seed)%3u);
		if(IsRingProbe(Type))
		{
			const double Gap=Type==EAlienProbeType::VulcanMeridian?.04:.114+.019*Kit;
			return X*(-.158+Side*Gap);
		}
		if(IsIndustrialProbe(Type))
		{
			const bool Corer=Type==EAlienProbeType::TellariteCorer;
			const double Span=FRandomStream(Seed).FRandRange(.277f,.30f)+.063*Kit;
			// Keep the pressure pod, piston, head and exhaust on one axis.
			const double Height=(Kit-1)*(Corer?.136:-.102);
			return {Corer?.298:.182+.062*Kit,Side*Span,Height};
		}
		const double Span=OutriggerSpan(Type,Seed);
		if(Type==EAlienProbeType::OrionTalon) { return {.23+.046*Kit,Side*(Span-.022),0}; }
		return {-.182+.28+.053*Kit,Side*Span,.118};
	}

	FTransform EquipmentPose(EAlienProbeType Type,int32 Seed,double Side,double Phase,double Time)
	{
		const double Ease=Phase*Phase*(3.-2.*Phase);
		FVector At=PivotPoint(Type,Seed,Side);
		if(IsRingProbe(Type))
		{
			return FTransform(FRotator(0,0,Side*Time*36.),At*Spec(Type).Length);
		}
		if(IsIndustrialProbe(Type))
		{
			const bool Corer=Type==EAlienProbeType::TellariteCorer;
			if(Corer) { At.X+=.137*Ease; }
			const double Spin=Corer?720.*Ease:65.*Ease*FMath::Sin(2.4*Time);
			return FTransform(FRotator(0,0,Side*Spin),At*Spec(Type).Length);
		}
		const FRotator Rotation=Type==EAlienProbeType::OrionTalon
			?FRotator(0,Side*Ease*46.,0)
			:FRotator(0,Side*Ease*36.*FMath::Sin(Time*2.65),Side*Ease*25.);
		return FTransform(Rotation,PivotPoint(Type,Seed,Side)*Spec(Type).Length);
	}

	struct FSection { double U,Width,Height; };
	struct FPackage
	{
		UDynamicMesh *Skin,*Engines,*Lights;
		TArray<FRcsNozzle>& Ports;
		double L;
		int Kit;
		FRandomStream Stream;
		// Moving meshes carry both emissive slots so their optics stay attached.
		bool bMoving=false;
		int Material(int Slot) const
		{
			if(bMoving && Slot<0) { return Slot==Drive?5:6; }
			return FMath::Max(0,Slot);
		}

		UDynamicMesh* Part(int Slot) const { return bMoving?Skin:Slot==Drive?Engines:Slot==Lamp?Lights:Skin; }
		void Tube(FVector A,FVector B,double Radius,int Slot,int N=16)
		{
			TGuardValue<int32> Use(CurrentMaterialID(),Material(Slot));
			CylinderBetween(Part(Slot),A*L,B*L,float(L*Radius),N);
		}
		void Bar(FVector A,FVector B,double Width,int Slot)
		{
			TGuardValue<int32> Use(CurrentMaterialID(),Material(Slot));
			Box(Part(Slot),(A+B)*(.5*L),FVector((B-A).Size(),Width,Width)*L,(B-A).Rotation());
		}
		void Fairing(FVector Pivot,int Slot,TArray<FSection> Stations)
		{
			TGuardValue<int32> Use(CurrentMaterialID(),Slot);
			const TArray<FVector2D> Bevel={{-.68,-1},{.68,-1},{1,-.44},{1,.4},{.58,1},{-.58,1},{-1,.4},{-1,-.44}};
			TArray<FTransform> Path;
			for(const auto& S:Stations)
			{
				Path.Emplace(FQuat::Identity,(Pivot+X*S.U)*L,FVector(1,L*S.Width,L*S.Height));
			}
			PF::AppendSweepPolygon(Skin,Opts(),FTransform::Identity,Bevel,Path);
		}
		void Lens(FVector Nose,FVector Axis,double R)
		{
			Tube(Nose-Axis*(1.2*R),Nose-Axis*(.19*R),R,Gasket,24);
			Tube(Nose-Axis*(.21*R),Nose-Axis*(.08*R),R*.84,Edge,24);
			Tube(Nose-Axis*(.1*R),Nose,R*.62,Drive,24);
			Tube(Nose-Axis*(.01*R),Nose+Axis*.0008,R*.23,Lamp);
		}
		void Jet(FVector Tail,double R)
		{
			Ports.Emplace(Tail*L,-X,float(R/.07));
			Tube(Tail,Tail+X*(1.4*R),R,Gasket);
			Tube(Tail+X*(.28*R),Tail+X*(.54*R),1.08*R,Edge);
			Tube(Tail-X*.001,Tail+X*.002,.72*R,Drive);
		}
		void Turret(EAlienProbeType Type)
		{
			const bool Curved=Spec(Type).Cloaks;
			Tube(-Z*.183,-Z*.011,.016,Edge);
			Tube(-Z*.095,-Z*.021,.021,Trim);
			Tube(-Z*.039,-Z*.016,.025,Inlay);
			if(IsRingProbe(Type))
			{
				const bool Deep=Type==EAlienProbeType::VulcanObservatory;
				Spindle(FVector::ZeroVector,.58,Deep?1.:1.7,Shell,{{0,-.069},{.037,-.026},{.042,.02},{.021,.05},{0,.054}});
				if(Deep)
				{
					Tube(-X*.019,.044*X,.029,Inlay,24);
					Annulus(.045,.034,.007,.014,Trim);
					Tube(.043*X,.052*X,.028,Gasket,24);
					Tube(.051*X,.054*X,.014,Edge,16);
				}
				else
				{
					for(double Side:{-1.,1.})
					{
						const FVector P=Side*Y*.042;
						Tube(P,P+.051*X,.019,Edge);
						Tube(P+.05*X,P+.056*X,.015,Gasket);
						Tube(P+.055*X,P+.058*X,.008,Trim);
					}
				}
				return;
			}
			if(IsIndustrialProbe(Type))
			{
				Tube(-Z*.028,Z*.028,.047,Trim,10);
				Tube(Z*.019,Z*.031,.05,Inlay,10);
				Tube(Z*.03,Z*.038,.037,Gasket,10);
				Bar(Z*.038-X*.023,Z*.038+X*.023,.009,Edge);
				for(double Side:{-1.,1.})
				{
					const FVector Guard=Side*Y*.044;
					Bar(Guard-X*.015,Guard+X*.046,.012,Shell);
					if(Type==EAlienProbeType::TellariteInspector)
					{
						Tube(Guard,Guard+Z*.051,.006,Trim,8);
						Tube(Guard+Z*.045,Guard+Z*.059,.009,Inlay,8);
					}
				}
				for(double S:{-1.,1.})
				{
					const FVector P=Y*(S*.021);
					Tube(P,P+.052*X,.017,Gasket);
					Tube(P+.051*X,P+.056*X,.012,Edge);
				}
				return;
			}
			if(Type==EAlienProbeType::OrionTalon || Type==EAlienProbeType::OrionProspector)
			{
				Tube(-X*.042,X*.037,.034,Trim,12);
				Tube(X*.024,X*.045,.041,Inlay,12);
				Tube(X*.044,X*.049,.032,Gasket);
				Tube(X*.048,X*.054,.019,Edge);
				Bar(-Y*.053,Y*.053,.023,Shell);
				Tube(Y*.051,Y*.051+Z*.075,.006,Inlay);
				return;
			}
			if(Type==EAlienProbeType::AndorianLance || Type==EAlienProbeType::AndorianArc)
			{
				Fairing(FVector::ZeroVector,Trim,{{-.038,.071,.009},{0,.098,.02},{.037,.058,.011}});
				Bar(X*.033-Y*.057,X*.033+Y*.057,.013,Gasket);
				for(double S:{-1.,1.})
				{
					const FVector Tip(.03,S*.102,.054);
					Bar(Y*(S*.074),Tip,.011,Edge);
					Tube(Tip-X*.009,Tip+X*.019,.009,Inlay);
				}
				return;
			}
			if(Curved)
			{
				Spindle(FVector::ZeroVector,.52,1.38,Trim,{{0,-.058},{.049,-.01},{.038,.03},{0,.047}});
			}
			else
			{
				Fairing(FVector::ZeroVector,Shell,{{-.049,.044,.016},{-.017,.079,.029},{.037,.069,.024}});
			}
			for(double S:{-1.,1.})
			{
				const FVector Sensor=Y*S*(Curved?.042:.054);
				Tube(Sensor-X*.025,Sensor+X*.046,.022,Gasket);
				Tube(Sensor+X*.039,Sensor+X*.05,.019,Edge);
				Tube(Sensor+X*.049,Sensor+X*.052,.014,Inlay);
				Tube(Sensor+X*.051,Sensor+X*.054,.009,Gasket);
			}
		}
		// Orion equipment is built around a common winch and instrument chassis.
		void Orion(bool Cargo,int32 Seed)
		{
			const double Span=OutriggerSpan(EAlienProbeType::OrionTalon,Seed);
			Fairing(FVector::ZeroVector,Shell,{{-.425,.121,.077},{-.332,.171,.105},{-.09,.164,.118},{.089,.11,.074},{.16,.061,.046}});
			Jet(-X*.499,.082);
			Fairing(FVector(-.302,0,.089),Trim,{{-.097,.082,.017},{0,.119,.035},{.117,.071,.016}});
			for(int I=0;I<6;++I)
			{
				const FVector P(-.36+.024*I,0,.119);
				Bar(P-Y*.068,P+Y*.068,.013,I==0?Inlay:Gasket);
			}
			if(Cargo)
			{
				Tube(.105*X,.384*X,.078,Trim,10);
				for(int I=0;I<5;++I)
				{
					const FVector P=X*(.138+.046*I);
					Tube(P,P+.019*X,.088,I%2?Shell:Inlay,10);
				}
				Tube(.344*X,.417*X,.123,Shell,12);
				Tube(.397*X,.435*X,.115,Inlay,12);
				Lens(.4992*X,X,.089);
			}
			else { Lens(.22*X,X,.071); }
			for(double S:{-1.,1.})
			{
				const FVector Pod(-.265,S*Span,0);
				Bar(-X*.28,Pod,.102,Trim);
				Bar(-X*.12,Pod+X*.093,.069,Inlay);
				Fairing(Pod,Shell,{{-.134,.056,.055},{-.067,.082,.084},{.099,.074,.072},{.169,.053,.041}});
				Jet(Pod-X*.197,.056);
				for(int I=0;I<4;++I)
				{
					const FVector Grille=Pod+FVector(-.079+.036*I,.08*S,0);
					Bar(Grille-.024*Z,Grille+.024*Z,.012,I?Gasket:Drive);
				}
				if(Cargo)
				{
					const int Count=2+Kit;
					const double Step=.122;
					const FVector Rail(.011,S*Span,0);
					Bar(Rail-.151*X,Rail+X*(Count*Step-.056),.058,Trim);
					Bar(Rail, X*.092,.048,Inlay);
					for(int I=0;I<Count;++I)
					{
						const FVector Can=Rail+X*(Step*I);
						const double H=.097+.023*((I+Kit)%2);
						Tube(Can-H*Z,Can+H*Z,.057,Shell,12);
						for(double End:{-1.,1.})
						{
							const FVector Lid=Can+End*H*Z;
							Tube(Lid-.026*End*Z,Lid,.061,Inlay,12);
							Tube(Lid-.002*End*Z,Lid+.009*End*Z,.047,Gasket,12);
							Tube(Lid+.008*End*Z,Lid+.014*End*Z,.032,Edge,8);
							Tube(Lid+.013*End*Z,Lid+.018*End*Z,.023,Trim,8);
							const FVector Lock=Lid+.018*End*Z;
							Bar(Lock-X*.018,Lock+X*.018,.007,Inlay);
							Tube(Lid-.037*End*Z,Lid-.03*End*Z,.059,Gasket,12);
						}
						for(double Flank:{-1.,1.})
						{
							const FVector Strap=Can+FVector(Flank*.032,S*.046,0);
							Bar(Strap-Z*(H-.023),Strap+Z*(H-.023),.009,Edge);
						}
						const FVector Tag=Can+Y*(S*.057);
						Bar(Tag-X*.021,Tag+X*.021,.023,Gasket);
						for(int Mark=0;Mark<=I;++Mark)
						{
							const FVector Line=Tag+Y*(S*.012)+X*(.015-.01*Mark);
							Bar(Line-Z*.007,Line+Z*.007,.004,Edge);
						}
						Bar(Tag+Z*.028-X*.015,Tag+Z*.028+X*.015,.007,Lamp);
					}
				}
				else
				{
					const FVector Hinge=PivotPoint(EAlienProbeType::OrionTalon,Seed,S);
					Bar(Pod+.082*X,Hinge,.094,Shell);
					Bar(Pod+.113*X+.048*Z,Hinge+.048*Z,.024,Inlay);
					Tube(Hinge-Z*.061,Hinge+Z*.061,.069,Inlay,12);
					Tube(Hinge+Z*.059,Hinge+Z*.069,.051,Gasket,12);
					Tube(Hinge+Z*.068,Hinge+Z*.074,.026,Edge,8);
					for(int I=0;I<6;++I)
					{
						const FVector Bolt=Hinge+FVector(.038*FMath::Cos(I*PI/3),.038*FMath::Sin(I*PI/3),.068);
						Tube(Bolt,Bolt+.006*Z,.005,Edge,6);
					}
				}
			}
		}

		void MovingPart(EAlienProbeType Type,int32 Seed,double S)
		{
			bMoving=true;
			if(IsRingProbe(Type)) { VulcanRim(Type,Seed,S); return; }
			if(IsIndustrialProbe(Type)) { TellariteTool(Type==EAlienProbeType::TellariteCorer); return; }
			if(Type==EAlienProbeType::OrionTalon)
			{
				const FVector End=FVector(.48,S*(.084+.043*Kit),0)-PivotPoint(Type,Seed,S);
				Bar(FVector::ZeroVector,End-X*.012,.061,Trim);
				Bar(.034*Z,End+.034*Z,.013,Edge);
				Bar(-.031*Z,End-.031*Z,.01,Inlay);
				Lens(End+X*.0192,X,.037);
				for(int I=1;I<=3;++I)
				{
					const FVector P=End*(.215*I);
					Tube(P,P-Y*(S*.057),.013,I==1?Lamp:Inlay,8);
					Tube(P-Y*(S*.052),P-Y*(S*.066),.011,Gasket,8);
				}
			}
			else
			{
				for(double End:{-1.,1.})
				{
					const FVector Pole=Z*(End*(.108+Kit*.034));
					Bar(FVector::ZeroVector,Pole,.023,Trim);
					Tube(Z*(End*.048),Z*(End*.063),.018,Gasket,10);
					Fairing(Pole,Shell,{{-.073,.008,.01},{-.012,.031,.025},{.048,.026,.023},{.087,.013,.012}});
					Lens(Pole+.103*X,X,.02);
					Bar(Pole-.02*X+.03*S*Y,Pole+.045*X+.026*S*Y,.006,Drive);
				}
			}
		}

		// Loft the two halves in increasing Y so the outer faces keep their winding.
		void Andorian(bool Array,int32 Seed)
		{
			const double Span=OutriggerSpan(Array?EAlienProbeType::AndorianArc:EAlienProbeType::AndorianLance,Seed);
			const double Sweep=Array?.28+.053*Kit:.266-.199*Kit;
			Jet(-X*.499,.052);
			if(Array)
			{
				Fairing(FVector::ZeroVector,Shell,{{-.434,.057,.048},{-.29,.106,.077},{.075,.119,.088},{.24,.174,.094},{.336,.15,.074},{.407,.074,.039}});
				Fairing(X*.24+Z*.09,Inlay,{{-.098,.046,.012},{0,.114,.035},{.108,.074,.011}});
				Tube(X*.369,X*.443,.076,Trim,12);
				Lens(X*.4992,X,.069);
				for(double S:{-1.,1.})
				{
					const FVector P(.268,.121*S,.034);
					Fairing(P,Trim,{{-.119,.018,.012},{.019,.056,.045},{.112,.034,.029}});
					Lens(P+X*.135,X,.029);
					for(int I=0;I<4;++I)
					{
						const FVector Rib=P+X*(.024*I)+Z*(.078-.004*I-.034);
						Bar(Rib-.019*Y,Rib+.019*Y,.007,I==0?Drive:Gasket);
					}
				}
			}
			else
			{
				Fairing(FVector::ZeroVector,Shell,{{-.434,.057,.048},{-.291,.113,.08},{.072,.115,.093},{.273,.081,.058},{.396,.031,.027}});
				Fairing(X*.212+Z*.054,Inlay,{{-.103,.048,.019},{0,.058,.025},{.139,.013,.006}});
				Tube(.374*X,.474*X,.021,Trim,10);
				Lens(X*.4992,X,.026);
				for(double S:{-1.,1.})
				{
					const FVector P(.246,.077*S,.012);
					Fairing(P,Trim,{{-.121,.035,.03},{.018,.032,.039},{.164,.009,.008}});
					Bar(P-X*.044+Y*(.033*S),P+X*.102+Y*(.018*S),.008,Drive);
				}
			}
			for(int I=0;I<6;++I)
			{
				const FVector Rib(-.282+.029*I,0,.079+.001*I);
				Bar(Rib-.056*Y,Rib+.056*Y,.011,I==0?Drive:Gasket);
			}
			for(double S:{-1.,1.})
			{
				auto Center=[&](double T)
				{
					const double Bend=Array?T*T:T;
					return FVector(-.182+Sweep*Bend,S*Span*T,Array?.118*T*T:-.056*T);
				};
				auto Chord=[&](double T){ return (Array?.122:.19)*(1.-T)+.053*T; };
				const TArray<FVector2D> Profile={{-1,0},{-.64,-.78},{.53,-1},{1,-.28},{1,.28},{.53,1},{-.64,.78}};
				TArray<FTransform> Path;
				for(int I=0;I<=24;++I)
				{
					const double T=S>0?I/24.:1.-I/24.;
					Path.Emplace(FRotator(0,90,0),Center(T)*L,FVector(1.,Chord(T)*L,(.044-.025*T)*L));
				}
				TGuardValue<int32> Paint(CurrentMaterialID(),Shell);
				PF::AppendSweepPolygon(Skin,Opts(),FTransform::Identity,Profile,Path);
				for(int I=0;I<12;++I)
				{
					auto Strip=[&](double T)
					{
						return Center(T)+X*(.58*Chord(T))+Z*(.036-.021*T);
					};
					Tube(Strip(I/12.),Strip((I+1)/12.),.006,I%4==3?Drive:Trim,8);
				}
				// Follow the wing camber with individual beveled armor panels.
				for(int I=0;I<7;++I)
				{
					const double Start=.345+.083*I;
					TArray<FTransform> Plate;
					for(int J=0;J<=4;++J)
					{
						const double T=Start+.074*(S>0?J:4-J)/4.;
						const FVector P=Center(T)-X*(.062*Chord(T))+Z*(.044-.025*T);
						Plate.Emplace(FRotator(0,90,0),P*L,FVector(1.,Chord(T)*L*.48,.006*L));
					}
					TGuardValue<int32> Finish(CurrentMaterialID(),I==5?Trim:I%3?Shell:Inlay);
					PF::AppendSweepPolygon(Skin,Opts(),FTransform::Identity,Profile,Plate);
					const double T=Start+.038;
					const FVector Stud=Center(T)-X*(.34*Chord(T))+Z*(.049-.025*T);
					Tube(Stud-.004*Z,Stud+.002*Z,.004,Edge,8);
				}
				const FVector Tip=Center(1.);
				Fairing(Tip,Inlay,{{-.124,.027,.03},{-.07,.048,.049},{.064,.043,.039},{.148,.019,.017}});
				Jet(Tip-X*.164,.033);
				Lens(Tip+X*.168,X,.021);
				Bar(Tip+FVector(-.063,.047*S,0),Tip+FVector(.074,.042*S,0),.011,Drive);
				if(Array)
				{
					Tube(Tip-.048*Z,Tip+.048*Z,.033,Trim,12);
				}
				else
				{
					const FVector Fin(-.403,.107*S,.116+.027*Kit);
					Bar({-.24,.062*S,.032},Fin,.033,Trim);
					Bar({-.319,.069*S,.021},Fin,.023,Inlay);
					Tube(Fin,Fin-.033*X,.013,Lamp);
				}

			}
		}
		void Scout()
		{
			const double Reach=Stream.FRandRange(.283f,.309f)+Kit*.099;
			Fairing(FVector::ZeroVector,Shell,{{-.431,.101,.063},{-.313,.156,.102},{-.096,.137,.082},{.044,.065,.045}});
			Jet(-X*.499,.075);
			Fairing(Z*.089,Trim,{{-.329,.067,.012},{-.22,.057,.048},{-.071,.024,.009}});
			Bar(-X*.016,X*.371,.082,Trim);
			for(int I=0;I<5+Kit;++I)
			{
				const FVector C=X*(.067+I*.034);
				Tube(C,C+X*.012,.061,I%3?Shell:Inlay,8);
			}
			Fairing(X*.366,Shell,{{-.093,.044,.045},{-.028,.123,.085},{.048,.106,.071},{.106,.054,.036}});
			Lens(X*.4992,X,.046);
			for(double S:{-1.,1.})
			{
				const FVector Root(-.147,S*.109,0),Tip(-.303+.093*Kit,S*Reach,-.077+.065*Kit);
				Bar(Root,Tip,.054,Shell);
				Bar(Root-X*.058,Tip-X*.036,.049,Shell);
				Bar(Root-X*.074+Z*.027,Tip-X*.042+Z*.027,.008,Edge);
				for(int I=0;I<4;++I)
				{
					const FVector Plate=FMath::Lerp(Root,Tip,.18+.175*I)+Z*.026;
					Bar(Plate-X*.075,Plate+X*.009,.013,Trim);
				}
				Fairing(FVector(-.23,S*.104,.054),Trim,{{-.139,.013,.015},{-.081,.057,.041},{.065,.046,.034},{.123,.013,.009}});
				for(int I=0;I<4;++I)
				{
					const FVector Vent(-.295+.026*I,S*.119,.095-.0015*I);
					Bar(Vent-Y*.018,Vent+Y*.018,.008,Gasket);
				}
				Fairing(FVector(.364,S*.058,.054),Trim,{{-.059,.017,.009},{-.018,.041,.028},{.072,.014,.009}});
				Bar(Root-X*.11,Tip-X*.041,.038,Trim);
				Bar(Root+Z*.031,Tip+Z*.031,.009,Inlay);
				Fairing(Tip,Shell,{{-.13,.028,.022},{-.061,.046,.045},{.12,.041,.038},{.174,.018,.017}});
				Jet(Tip-X*.169,.03);
				Lens(Tip+X*.19,X,.019);
				for(int K=0;K<5;++K)
				{
					const FVector Slit=Tip+FVector(-.05+.029*K,.044*S,0);
					Bar(Slit-Z*.016,Slit+Z*.016,.008,K==0?Lamp:Gasket);
				}
				Bar({.348,.115*S,.008},{.406,.106*S,.008},.011,Drive);
				Tube({.317,.072*S,.03},{.286,S*(.151+.034*Kit),.101},.008,Edge);
			}
		}
		void Sentry()
		{
			const double Span=Stream.FRandRange(.30f,.39f);
			const int Count=3+Kit;
			Fairing(FVector::ZeroVector,Trim,{{-.409,.074,.069},{-.205,.142,.14},{.095,.113,.119},{.267,.097,.094}});
			Jet(-X*.499,.089);
			Tube(X*.172,X*.31,.132,Shell,10);
			Tube(X*.294,X*.324,.116,Inlay,10);
			Tube(X*.319,X*.393,.09,Gasket,10);
			Lens(X*.439,X,.075);
			for(int I=0;I<Count;++I)
			{
				const double A=I*2.*PI/Count;
				const FVector Out=Y*FMath::Sin(A)+Z*FMath::Cos(A),T=FVector::CrossProduct(X,Out);
				const FVector Elbow=Out*(Span*.71)-X*.175,Pod=Out*Span+X*SentryPodX(Span);
				Bar(-X*.216,Elbow,.058,Shell);
				Bar(Elbow,Pod,.048,Trim);
				Tube(Elbow-T*.039,Elbow+T*.039,.043,Inlay);
				for(double S:{-1.,1.})
				{
					Tube(Elbow+T*(S*.039),Elbow+T*(S*.045),.032,Gasket,8);
					Tube(Elbow+T*(S*.044),Elbow+T*(S*.05),.018,Edge,6);
				}
				Bar(Out*.107-X*.201,Out*.109+X*.162,.056,Shell);
				for(int J=0;J<5;++J)
				{
					const FVector Rib=Out*.139+X*(.101-.039*J);
					Tube(Rib-T*.029,Rib+T*.029,.008,J==0?Inlay:Gasket,8);
				}
				Tube(Out*.087+X*.089,Pod,.015,Edge);
				Tube(Pod-X*.131,Pod+X*.116,.055,Shell,8);
				Tube(Pod-X*.107,Pod-X*.069,.06,Gasket,8);
				Lens(Pod+X*.159,X,.049);
				for(int J=-2;J<=2;++J)
				{
					const FVector Rib=Pod+X*(.025*J);
					Tube(Rib,Rib+X*.01,.059,J?Trim:Edge,8);
				}
				const FVector Base=Out*.11+X*.296;
				Tube(Base,Base+X*.204,.009,Edge);
				Tube(Base+X*.16,Base+X*.194,.013,Lamp);
			}
		}
		void Spindle(FVector P,double Height,double Width,int Slot,TArray<FVector2D> Profile)
		{
			for(auto& Point:Profile) { Point*=L; }
			TGuardValue<int32> Use(CurrentMaterialID(),Slot);
			auto& Mesh=Skin->GetMeshRef();
			const int Start=Mesh.MaxTriangleID();
			RevolveX(Skin,P*L,MoveTemp(Profile),36,float(Height),float(Width));
			Mesh.EnableAttributes();
			Mesh.Attributes()->EnableMaterialID();
			for(int I=Start;I<Mesh.MaxTriangleID();++I) { Mesh.Attributes()->GetMaterialID()->SetValue(I,Slot); }
		}
		// The stationary axle supports two independently rotating copper rims.
		void Annulus(double At,double Radius,double Width,double Depth,int Slot)
		{
			Spindle(X*At,1.,1.,Material(Slot),{{Radius-Width,-Depth*.79},{Radius-.69*Width,-Depth},
				{Radius+.68*Width,-Depth},{Radius+Width,-Depth*.52},{Radius+Width,Depth*.52},
				{Radius+.68*Width,Depth},{Radius-.69*Width,Depth},{Radius-Width,Depth*.79}});
		}
		void VulcanRim(EAlienProbeType Type,int32 Seed,double Side)
		{
			const double R=RingRadius(Type,Seed,Side);
			Annulus(0,R,.022,.025,Shell);
			Annulus(0,R-.022,.004,.017,Drive);
			Annulus(0,R+.021,.003,.01,Inlay);
			Annulus(.025*Side,R,.009,.002,Trim);
			Annulus(.022*Side,R+.015,.003,.003,Edge);
			Annulus(.023*Side,R-.015,.003,.003,Gasket);
			const int Count=12+Kit*4;
			for(int I=0;I<Count;++I)
			{
				const double A=2.*PI*I/Count;
				const FVector Out=Y*FMath::Cos(A)+Z*FMath::Sin(A);
				const FVector P=Out*R;
				Bar(P-.018*X+Out*.024,P+.018*X+Out*.024,.009,I%4?Trim:Edge);
				Tube(P+X*(.026*Side),P+X*(.029*Side),.005,I%4?Gasket:Lamp,8);
				if(I%4==0)
				{
					const FVector Node=P+Out*.036;
					const FVector Tangent=FVector::CrossProduct(X,Out);
					Tube(Node-X*.024,Node+X*.024,.019,Inlay,12);
					Tube(Node+X*(Side*.023),Node+X*(Side*.03),.016,Edge,12);
					Tube(Node+X*(Side*.029),Node+X*(Side*.032),.011,Drive,12);
					for(int J=-2;J<=2;++J)
					{
						const FVector Rib=Node+X*(.008*J);
						Tube(Rib,Rib+.004*X,.021,J?Trim:Gasket,12);
					}
					for(double End:{-1.,1.})
					{
						const FVector Shoe=Node+End*Tangent*.039-Out*.012;
						Tube(Node,Shoe,.007,Edge,8);
						Tube(Shoe-Out*.008,Shoe+Out*.008,.009,Trim,10);
					}
				}
			}
		}
		// Raised fictional script on a recessed copper field. Lay out each
		// glyph along the local hull tangent so both sides face outwards.
		void ScriptPanel(FVector Anchor,FVector Normal,int Symbols)
		{
			const FVector Up=FVector::CrossProduct(X,Normal);
			const FRotator Frame=FRotationMatrix::MakeFromXY(X,Normal).Rotator();
			const double Width=Symbols*.022;
			auto Plaque=[&](double Lift,double Inset,int Slot)
			{
				TGuardValue<int32> Use(CurrentMaterialID(),Slot);
				Box(Skin,(Anchor+Normal*Lift)*L,FVector(Width+.016-Inset,.012,.041-Inset)*L,Frame);
			};
			Plaque(-.004,0.,Trim);
			Plaque(-.002,.007,Inlay);
			for(int I=0;I<Symbols;++I)
			{
				const FVector P=Anchor+Normal*.0045+X*((I-(Symbols-1)*.5)*.022);
				const double D=(I+Kit)%2?1.:-1.;
				Tube(P-Up*.011,P+Up*.011,.00165,Edge,6);
				Tube(P+Up*.009,P+X*(D*.007)+Up*.004,.0016,Edge,6);
				Tube(P-Up*.003,P-X*(D*.006)-Up*.007,.0016,Edge,6);
				if((I+Kit)%3==0)
				{
					const FVector Dot=P+X*(D*.006)-Up*.005;
					Tube(Dot-Normal*.001,Dot+Normal*.001,.0025,Lamp,8);
				}
			}
		}
		void Vulcan(EAlienProbeType Type,int32 Seed)
		{
			const bool Observatory=Type==EAlienProbeType::VulcanObservatory;
			const double Beam=Observatory?.116:.158+.018*Kit;
			Spindle(FVector::ZeroVector,.86,1.,Shell,{{0,-.456},{.043,-.43},{.061,-.31},{.052,-.08},
				{.109,.114},{.12,.21},{.081,.331},{.034,.407},{0,.426}});
			Jet(-X*.499,.047);
			for(int I=0;I<5;++I)
			{
				const double At=-.255+.04*I;
				Annulus(At,.059-.0014*I,.004,.011,I==2?Trim:Inlay);
			}
			Spindle(X*.186+Z*.085,.49,1.,Inlay,{{0,-.112},{.07,-.036},{.073,.035},{.044,.092},{0,.145}});

			if(Observatory)
			{
				const double D=.148+.022*Kit;
				Spindle(X*.381,1.,1.,Trim,{{0,-.081},{.081,-.063},{D,-.012},{D,.009},{D-.015,.016},{.061,-.024},{0,-.026}});
				Annulus(.39,D-.012,.009,.009,Inlay);
				Annulus(.39,D-.005,.004,.012,Edge);
				for(int I=0;I<12+6*Kit;++I)
				{
					const double A=2.*PI*I/(12+6*Kit);
					const FVector V=Y*FMath::Cos(A)+Z*FMath::Sin(A);
					Tube(.355*X+V*.061,.397*X+V*(D-.013),.0025,Inlay,8);
					Tube(.386*X+V*(D-.004),.402*X+V*(D-.004),.004,I%3?Trim:Lamp,8);
				}
				Tube(.341*X,.47*X,.018,Gasket);
				Lens(.4992*X,X,.034);
				for(int I=0;I<3;++I)
				{
					const double A=I*2.*PI/3.;
					Tube(.383*X+(Y*FMath::Cos(A)+Z*FMath::Sin(A))*(D-.009),.454*X,.005,Edge,8);
				}
			}
			else
			{
				Spindle(X*.223,.51,1.,Trim,{{0,-.225},{Beam*.66,-.135},{Beam,.015},{Beam*.75,.115},{.048,.21},{0,.231}});
				Lens(.4992*X,X,.057);
				for(double S:{-1.,1.})
				{
					const FVector Tip(.185,S*Beam,0);
					Spindle(Tip,.82,1.,Inlay,{{0,-.152},{.024,-.06},{.029,.023},{.017,.115},{0,.146}});
					Lens(Tip+X*.149,X,.021);
					for(int J=0;J<4;++J)
					{
						const FVector Band=Tip+X*(-.036+.021*J);
						Tube(Band,Band+.009*X,.03,J==2?Edge:Shell,16);
					}
				}
			}
			for(double S:{-1.,1.})
			{
				const double At=PivotPoint(Type,Seed,S).X-S*.04;
				const double R=RingRadius(Type,Seed,S);
				if(Observatory || S<0)
				{
					Annulus(At,R,.019,.013,Inlay);
					for(int I=0;I<3;++I)
					{
						const double A=2.*PI*I/3.;
						const FVector V=Y*FMath::Sin(A)-Z*FMath::Cos(A);
						Bar(At*X+V*.041,At*X+V*(R-.008),.018,Trim);
					}
				}
				const FVector Aft(-.321,.074*S,0);
				Spindle(Aft,.86,1.,Shell,{{0,-.093},{.035,-.068},{.036,.012},{.019,.093},{0,.118}});
				Jet(Aft-X*.112,.034);
				if(Observatory)
				{
					ScriptPanel({.17,.103*S,.045},FVector(0,.83*S,.56).GetSafeNormal(),4);
				}
				else
				{
					const FVector Axis=FVector(0,.43*S,.9).GetSafeNormal();
					ScriptPanel({.218,.59*Beam*S,.386*Beam},Axis,5);
					for(int I=0;I<4;++I)
					{
						const FVector P(.19+.027*I,.82*Beam*S,.228*Beam);
						Tube(P-.018*Z,P+.003*Z,.004,I==0?Lamp:Inlay,8);
					}
				}
				for(int I=0;I<4;++I)
				{
					const FVector Rib=Aft+X*(-.06+.019*I);
					Tube(Rib,Rib+.008*X,.037,I==0?Trim:Inlay);
				}
			}
		}
		void TellariteTool(bool Corer)
		{
			if(Corer)
			{
				Tube(-X*.213,.032*X,.026,Trim);
				Tube(-X*.11,.012*X,.032,Edge);
				for(int I=0;I<5;++I)
				{
					const FVector Collar=-X*(.042+.013*I);
					Tube(Collar,Collar+X*.004,.034,I%2?Gasket:Inlay,16);
				}
				Tube(-X*.039,-X*.022,.041,Gasket,12);
				Tube(-X*.018,.047*X,.046,Inlay,12);
				Tube(.046*X,.076*X,.038,Gasket,12);
				Tube(.074*X,.078*X,.024,Drive);
				for(int I=0;I<8;++I)
				{
					const double A=I*PI/4.;
					const FVector Out=Y*FMath::Sin(A)+Z*FMath::Cos(A);
					Bar(.058*X+Out*.034,.092*X+Out*.034,.013,I%2?Edge:Shell);
					Tube(Out*.045,Out*.049,.006,Lamp,8);
				}
			}
			else
			{
				Tube(-X*.051,.052*X,.089,Trim,20);
				Tube(.051*X,.068*X,.076,Inlay,20);
				Lens(X*.084,X,.047);
				for(int I=0;I<12;++I)
				{
					const double A=I*PI/6.;
					const FVector P=(Y*FMath::Sin(A)+Z*FMath::Cos(A))*.089;
					Bar(P-X*.034,P+X*.032,.013,I%3?Shell:Inlay);
				}
				for(int I=0;I<6;++I)
				{
					const double A=I*PI/3.;
					const FVector Out=(Y*FMath::Sin(A)+Z*FMath::Cos(A))*.068;
					Tube(Out+X*.063,Out+X*.079,.016,Gasket);
					Tube(Out+X*.078,Out+X*.081,.011,I%3?Lamp:Drive);
				}
			}
		}
		void AnnulusAtTool(FVector Tool)
		{
			Spindle(Tool,1.,1.,Trim,{{.05,-.026},{.077,-.036},{.08,-.012},{.064,-.004},{.05,-.004}});
			for(int I=0;I<8;++I)
			{
				const double A=I*PI/4.;
				const FVector P=Tool+(Y*FMath::Sin(A)+Z*FMath::Cos(A))*.058;
				Tube(P-X*.009,P+.003*X,.006,Edge,6);
			}
		}
		void Tellarite(EAlienProbeType Type,int32 Seed)
		{
			const bool Corer=Type==EAlienProbeType::TellariteCorer;
			const double W=Corer?.141:.181;
			Spindle(FVector::ZeroVector,Corer?.88:.81,1.,Shell,{{0,-.451},{.102,-.412},{W,-.213},
				{W,.173},{W*.91,.293},{.086,.388},{0,.423}});
			Jet(-X*.499,.087);
			Tube(X*.352,X*.429,.096,Trim,16);
			Tube(X*.398,X*.44,.099,Inlay,16);
			Lens(X*.4992,X,.083);
			const double Deck=Corer?.121:.143;
			Fairing(Z*(Deck-.025),Trim,{{-.143,.046,.019},{-.039,.095,.049},{.157,.088,.044},{.302,.051,.009}});
			for(int I=0;I<5;++I)
			{
				const FVector P(-.072+.02*I,0,Deck+.021);
				Bar(P-.05*Y,P+.05*Y,.01,I==4?Inlay:Gasket);
			}
			for(int I=0;I<12;++I)
			{
				const double A=I*PI/6.;
				const FVector Stud=(Y*FMath::Cos(A)+Z*FMath::Sin(A))*.091;
				Tube(Stud+.439*X,Stud+.447*X,.006,Edge,6);
			}
			for(int J=0;J<4;++J)
			{
				const FVector P=X*(-.264+.048*J);
				Spindle(P,.835,1.,J==1?Inlay:Trim,{{W-.03,-.017},{W+.012,-.012},{W+.013,.008},{W-.03,.013}});
			}
			for(double S:{-1.,1.})
			{
				const FVector Tool=PivotPoint(Type,Seed,S);
				const FVector Pod(-.148,Tool.Y,Tool.Z);
				Bar(-.159*X,Pod,.127,Trim);
				Bar(.128*X,Pod+.276*X,.084,Inlay);
				Bar(.035*X,Pod+.16*X,.107,Trim);
				Tube(Pod-.084*X+.069*Z,-.095*X+.096*Z,.014,Inlay,10);
				Tube(Pod+.091*X+.068*Z,.082*X+.094*Z,.011,Edge,10);
				Spindle(Pod,1.,1.,Trim,{{0,-.242},{.074,-.228},{.103,-.16},{.096,.115},{.067,.19},{0,.224}});
				Jet(Pod-X*.318,.084);
				for(int I=0;I<4;++I)
				{
					const FVector Rib=Pod+X*(-.164+.066*I);
					Tube(Rib,Rib+X*.038,.105,I==1?Inlay:Shell,16);
				}
				const double Size=Corer?.071:.094;
				Tube(Pod+.08*X,Tool-(Corer?.012:.049)*X,Size,Shell,12);
				Tube(Tool-.103*X,Tool-.051*X,Size+.009,Trim,12);
				Tube(Tool-.093*X,Tool-.082*X,Size+.011,Inlay,12);
				for(double H:{-1.,1.})
				{
					const FVector Offset=Z*(H*Size*.76)+Y*(S*Size*.69);
					Tube(Pod+X*.029+Offset,Tool-X*.062+Offset,.009,Edge,8);
				}
				// Fixed gland encircles the rotating shaft and leaves the
				// optical drum clear of the hydraulic lines on the inspector.
				if(Corer)
				{
					AnnulusAtTool(Tool);
				}
				for(double Height:{-1.,1.})
				{
					const FVector Cap=Pod+Z*(.093*Height);
					Fairing(Cap,Shell,{{-.199,.019,.007},{-.133,.063,.026},{.055,.061,.034},{.118,.034,.009}});
					for(int I=0;I<4;++I)
					{
						const FVector Vent=Cap+X*(-.104+.037*I)+Z*(Height*(.027+.0014*I));
						Bar(Vent-Y*.034,Vent+Y*.034,.009,I==0?Inlay:Gasket);
					}
				}
				const FVector Plate=Pod+Y*S*.103;
				Bar(Plate-X*.099,Plate+.074*X,.042,Gasket);
				for(int I=0;I<5;++I)
				{
					const FVector Stripe=Plate+X*(-.085+.028*I)+Y*(.021*S);
					Bar(Stripe-.016*Z,Stripe+.016*Z+.014*X,.009,I>Kit+1?Edge:Inlay);
				}
				for(double H:{-1.,1.})
				{
					const FVector A=Pod+X*.07+Z*(H*.036)+Y*(S*Size*.86);
					const FVector B=Tool-X*.061+Z*(H*.036)+Y*(S*Size*.86);
					const FVector Coupling=FMath::Lerp(A,B,.57);
					Tube(A,Coupling,.015,Trim,10);
					Tube(Coupling-X*.009,Coupling+X*.009,.017,Inlay,10);
					Tube(Coupling,B,.009,Edge,10);
				}
				const FVector Rail(.038,(W-.011)*S,.041);
				Bar(Rail-.11*X,Rail+.21*X,.026,Inlay);
				for(int I=0;I<3+Kit;++I)
				{
					const FVector P=Rail+X*(I*.042);
					Bar(P+Y*S*.012,P+Y*S*.02,.012,Lamp);
				}
			}
		}
		// Each wing follows a curved path in increasing Y, with a lenticular section.
		void Wing(double S,double Span,double Arch,bool Loop)
		{
			auto Center=[&](double T)
			{
				const double Bend=FMath::Sin(PI*T);
				return FVector(Loop?.12-.267*T:-.006-(.313-.112*Kit)*T*T,S*Span*T,Arch*Bend-.04*T);
			};
			auto Width=[&](double T) { return Loop?.159-.106*T:.224-.174*T+.036*Kit*T*(1.-T); };
			const TArray<FVector2D> Cut={{-1,0},{-.79,-.52},{-.21,-1},{.43,-.84},{.87,-.36},
				{1,0},{.87,.36},{.43,.84},{-.21,1},{-.79,.52}};
			TGuardValue<int32> Use(CurrentMaterialID(),Arch<0?Trim:Shell);
			TArray<FTransform> Path;
			for(int J=0;J<=30;++J)
			{
				const double T=S>0?J/30.:1.-J/30.;
				Path.Emplace(FRotator(0,90,0),Center(T)*L,FVector(1.,Width(T)*L,(.053-.033*T)*L));
			}
			PF::AppendSweepPolygon(Skin,Opts(),FTransform::Identity,Cut,Path);
			const double Face=Arch<0?-1.:1.;
			// Inlaid tapered feathers follow the asymmetric section at each rib.
			const int Count=Loop?17:14+Kit*3;
			for(int I=0;I<Count;++I)
			{
				const double T=.23+.69*I/Count;
				const double H=Face*(.053-.033*T);
				const FVector C=Center(T);
				const double W=Width(T);
				const FVector Spine=C+X*(.21*W)+Z*H;
				const FVector A=C-X*(.43*W)+Z*(.84*H);
				const FVector B=C+X*(.79*W)+Z*(.52*H);
				const int Finish=I%5==0?Edge:I%2?Inlay:Trim;
				Tube(A,Spine,.0048,Finish,8);
				Tube(Spine,B,.0033,Finish,8);
				if(I%5==0) { Tube(Spine,Spine+X*.012,.0036,Lamp,8); }
			}
		}
		void Romulan(bool Loop)
		{
			const double Span=Loop?Stream.FRandRange(.335f,.446f):.321+.104*Kit+Stream.FRandRange(0.f,.017f);
			const double Arch=Loop?.131+.033*Kit:.042+.025*Kit;
			Spindle(FVector::ZeroVector,.72,1.,Shell,{{0,-.445},{.042,-.421},{.088,-.22},{.13,.052},
				{.113,.23},{.094,.329},{.067,.424},{.035,.482},{0,.489}});
			Spindle(X*.197+Z*.057,.54,1.,Trim,{{0,-.17},{.072,-.054},{.088,.03},{.061,.117},{0,.161}});
			Lens(X*.4992,X,.036);
			Jet(-X*.499,.067);
			for(double S:{-1.,1.})
			{
				Wing(S,Span,Arch,Loop);
				if(Loop) { Wing(S,Span,-Arch,true); }
				const FVector Tip(Loop?-.147:-.319+.112*Kit,S*Span,-.04);
				Spindle(Tip,.82,1.,Trim,{{0,-.11},{.034,-.087},{.049,-.02},{.045,.106},{.02,.185},{0,.207}});
				Jet(Tip-X*.144,.033);
				Lens(Tip+X*.208,X,.018);
				Bar(Tip+FVector(-.048,.044*S,0),Tip+FVector(.101,.042*S,0),.009,Drive);
				Tube({.23,.09*S,.024},{.371,.071*S,.009},.012,Inlay);
				Lens({.364,.087*S,.009},Y*S,.025);
				for(int I=0;I<3;++I)
				{
					const FVector Aperture(.396+.02*I,(.075-.008*I)*S,0);
					Lens(Aperture,Y*S,.009);
				}
				for(int J=0;J<Kit+3;++J)
				{
					const FVector P(.123+.024*J,.116*S,0);
					Bar(P-Z*.009,P+Z*.009,.006,Lamp);
				}
			}
			if(Loop)
			{
				for(int I=-1;I<=1;++I)
				{
					const FVector P(-.045,0,.108*I);
					Tube(P-Z*.06,P+Z*.06,.029,Edge);
					Lens(P+X*.036,X,.027);
				}
			}
			else { Tube({-.105,0,.069},{.177,0,.091},.012,Edge); }
		}
	};
	void Generate(EAlienProbeType Type,int32 Seed,UDynamicMesh* Skin,UDynamicMesh* DriveMesh,UDynamicMesh* Lamps,TArray<FRcsNozzle>& Ports)
	{
		FPackage P{Skin,DriveMesh,Lamps,Ports,Spec(Type).Length,int(uint32(Seed)%3u),FRandomStream(Seed)};
		const FVector Mount=Socket(Type);
		P.Tube(Mount-Z*.046,Mount,.049,Trim,12);
		P.Tube(Mount-Z*.009,Mount+Z*.004,.036,Edge);
		switch(Type)
		{
		case EAlienProbeType::KlingonScout: P.Scout(); break;
		case EAlienProbeType::KlingonSentry: P.Sentry(); break;
		case EAlienProbeType::RomulanGlider: P.Romulan(false); break;
		case EAlienProbeType::RomulanWatcher: P.Romulan(true); break;
		case EAlienProbeType::OrionTalon: P.Orion(false,Seed); break;
		case EAlienProbeType::OrionProspector: P.Orion(true,Seed); break;
		case EAlienProbeType::AndorianLance: P.Andorian(false,Seed); break;
		case EAlienProbeType::AndorianArc: P.Andorian(true,Seed); break;
		case EAlienProbeType::VulcanMeridian:
		case EAlienProbeType::VulcanObservatory: P.Vulcan(Type,Seed); break;
		case EAlienProbeType::TellariteInspector:
		case EAlienProbeType::TellariteCorer: P.Tellarite(Type,Seed); break;
		}
	}
}

AAlienProbe::AAlienProbe()
{
	SizeCm=SlonkAlienProbes::Spec(Design).Length;
	WindowGlow=0.f;
	MaxHealth=8.f;
	HullMetallic=.46f;
	HullRoughness=.41f;
	GlowIntensity=10.f;
	Scanner=CreateDefaultSubobject<UDynamicMeshComponent>(TEXT("SensorHead"));
	Scanner->SetupAttachment(Hull);
	Scanner->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Scanner->SetGenerateOverlapEvents(false);
	Scanner->SetCastShadow(false);
	Engines=CreateDefaultSubobject<URcsThrusterComponent>(TEXT("ProbeExhaust"));
	Engines->SetupAttachment(Root);
	Engines->MaxLights=0;
	Engines->Intensity=15.f;
	Engines->FlareIntensity=20.f;
	Engines->AttackRate=11.f;
	Engines->DecayRate=9.f;
}

AAlienProbe* AAlienProbe::SpawnProbe(UWorld* World,const FTransform& Pose,EAlienProbeType Type,int32 DesignSeed)
{
	if(!World) { return nullptr; }
	auto* Probe=World->SpawnActorDeferred<AAlienProbe>(StaticClass(),Pose,nullptr,nullptr,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if(Probe)
	{
		Probe->Design=Type;
		Probe->Seed=DesignSeed;
		Probe->SizeCm=SlonkAlienProbes::Spec(Type).Length;
		Probe->VesselName=SlonkAlienProbes::Spec(Type).Label;
		Probe->FinishSpawning(Pose);
	}
	return Probe;
}

void AAlienProbe::BuildMeshes(UDynamicMesh* HullMesh,UDynamicMesh* GlowMesh,FRandomStream& Rng)
{
	ReleaseCloakVisuals();
	bConceal=false;
	const auto Data=SlonkAlienProbes::Spec(Design);
	SizeCm=Data.Length;
	const bool Vulcan=SlonkAlienProbes::IsRingProbe(Design);
	const bool Tellarite=SlonkAlienProbes::IsIndustrialProbe(Design);
	if(Vulcan)
	{
		HullColor={.53f,.152f,.085f};
		HullAccentColors={{.055f,.027f,.028f},{.71f,.364f,.164f},{.255f,.063f,.035f},{.85f,.63f,.395f}};
		GlowColor={.135f,.62f,1.f};
		WarmGlowColor={1.f,.65f,.31f};
	}
	else if(Tellarite)
	{
		HullColor={.389f,.376f,.353f};
		HullAccentColors={{.036f,.045f,.047f},{.144f,.181f,.206f},{.62f,.302f,.086f},{.69f,.65f,.52f}};
		GlowColor={.098f,1.f,.32f};
		WarmGlowColor={1.f,.36f,.102f};
	}
	else if(Design==EAlienProbeType::OrionTalon || Design==EAlienProbeType::OrionProspector)
	{
		HullColor=Design==EAlienProbeType::OrionTalon?FLinearColor(.105f,.365f,.297f):FLinearColor(.31f,.345f,.239f);
		HullAccentColors={{.038f,.047f,.051f},{.185f,.222f,.207f},{.535f,.261f,.09f},{.53f,.495f,.356f}};
		GlowColor={.47f,.22f,1.f};
		WarmGlowColor={1.f,.60f,.18f};
	}
	else if(Design==EAlienProbeType::AndorianLance || Design==EAlienProbeType::AndorianArc)
	{
		HullColor={.135f,.245f,.415f};
		HullAccentColors={{.024f,.052f,.094f},{.35f,.54f,.66f},{.095f,.142f,.205f},{.73f,.81f,.83f}};
		GlowColor={.058f,.61f,1.f};
		WarmGlowColor={.75f,.94f,1.f};
	}
	else if(Data.Cloaks)
	{
		HullColor={.119f,.356f,.229f};
		HullAccentColors={{.021f,.042f,.047f},{.043f,.151f,.128f},{.238f,.484f,.226f},{.49f,.325f,.12f}};
		GlowColor={.052f,1.f,.382f};
		WarmGlowColor={1.f,.75f,.37f};
	}
	else
	{
		HullColor={.206f,.253f,.177f};
		HullAccentColors={{.032f,.039f,.04f},{.083f,.121f,.108f},{.47f,.057f,.023f},{.47f,.38f,.161f}};
		GlowColor={1.f,.047f,.018f};
		WarmGlowColor={1.f,.471f,.123f};
	}
	TArray<FRcsNozzle> Ports;
	SlonkAlienProbes::Generate(Design,Seed,HullMesh,GlowMesh,WarmMesh,Ports);
	const bool Orion=Design==EAlienProbeType::OrionTalon || Design==EAlienProbeType::OrionProspector;
	const bool Andorian=Design==EAlienProbeType::AndorianArc || Design==EAlienProbeType::AndorianLance;
	Engines->SetPlumeTint(Vulcan || Tellarite?GlowColor:Orion?FLinearColor(.46f,.066f,1.f):Andorian?FLinearColor(.046f,.57f,1.f):FLinearColor(.85f,.92f,1.f));
	Engines->PlumeWidth=SizeCm*(Vulcan?.083f:Tellarite?.127f:Orion?.124f:Andorian?.085f:.105f);
	Engines->PlumeLength=SizeCm*(Vulcan?.29f:Tellarite?.159f:Orion?.204f:Andorian?.326f:.221f);
	Engines->FlareSize=Orion?.52f:Andorian?.34f:.4f;
	Engines->SetNozzles(Ports);
	SetEnginePower(PowerSetting);
}

void AAlienProbe::OnMeshesBuilt()
{
	for(int I=0;I<AccentMIDs.Num();++I)
	{
		if(auto* Mat=AccentMIDs[I].Get())
		{
			Mat->SetScalarParameterValue(TEXT("Roughness"),I==0?.59f:I==3?.30f:.41f);
			Mat->SetScalarParameterValue(TEXT("Metallic"),I==3?.71f:.36f);
		}
	}
	auto* Mesh=Scanner->GetDynamicMesh();
	Mesh->Reset();
	TArray<FRcsNozzle> Unused;
	SlonkAlienProbes::FPackage Builder{Mesh,nullptr,nullptr,Unused,SizeCm,0,FRandomStream(Seed)};
	Builder.Turret(Design);
	FGeometryScriptCalculateNormalsOptions Normals;
	FGeometryScriptSplitNormalsOptions Split;
	Split.OpeningAngleDeg=28.f;
	UGeometryScriptLibrary_MeshNormalsFunctions::ComputeSplitNormals(Mesh,Split,Normals);
	Scanner->NotifyMeshUpdated();
	IncludeMovingExtent(.55f*SizeCm);
	BuildEquipment();
	PoseScanner();
	SetMainVisible(!bBeyondHorizon);
}

void AAlienProbe::BuildEquipment()
{
	using namespace SlonkAlienProbes;
	for(auto& Part:Equipment) { if(Part) { Part->DestroyComponent(); } }
	Equipment.Reset();
	if(!HasEquipment(Design)) { return; }
	TArray<UMaterialInterface*> Slots={HullMID.Get()};
	for(auto& Accent:AccentMIDs) { Slots.Add(Accent.Get()); }
	Slots.Add(GlowMID.Get());
	Slots.Add(WarmMID.Get());
	for(double Side:{-1.,1.})
	{
		auto* Part=NewObject<UDynamicMeshComponent>(this,NAME_None,RF_Transient);
		Part->SetupAttachment(Hull);
		Part->SetMobility(EComponentMobility::Movable);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetGenerateOverlapEvents(false);
		Part->SetCastShadow(false);
		auto* Data=Part->GetDynamicMesh();
		TArray<FRcsNozzle> Unused;
		FPackage Builder{Data,nullptr,nullptr,Unused,SizeCm,int(uint32(Seed)%3u),FRandomStream(Seed)};
		Builder.MovingPart(Design,Seed,Side);
		FGeometryScriptCalculateNormalsOptions Normals;
		FGeometryScriptSplitNormalsOptions Split;
		Split.OpeningAngleDeg=28.f;
		UGeometryScriptLibrary_MeshNormalsFunctions::ComputeSplitNormals(Data,Split,Normals);
		Part->ConfigureMaterialSet(Slots);
		Part->RegisterComponent();
		Part->NotifyMeshUpdated();
		Equipment.Add(Part);
	}
	IncludeMovingExtent(.85f*SizeCm);
	PoseEquipment();
}

void AAlienProbe::PoseEquipment()
{
	const double Phase=Design==EAlienProbeType::OrionTalon?JawPhase:Extension;
	for(int I=0;I<Equipment.Num();++I)
	{
		Equipment[I]->SetRelativeTransform(SlonkAlienProbes::EquipmentPose(Design,Seed,I?1.:-1.,Phase,SlonkAlienProbes::IsRingProbe(Design)?RingTime:ScanTime));
	}
}

void AAlienProbe::PoseScanner()
{
	Scanner->SetRelativeTransform(SlonkAlienProbes::ScannerPose(Design,Extension,ScanTime,SizeCm));
}

void AAlienProbe::SetEnginePower(float Power)
{
	PowerSetting=FMath::Clamp(Power,0.f,1.f);
	Engines->SetDemand(FVector::ZeroVector,FVector(PowerSetting*(1.f-FMath::SmoothStep(0.f,.16f,CloakPhase)),0,0));
}

bool AAlienProbe::SetProbeCloaked(bool bEnable)
{
	if(!bBuilt || bDying || !SlonkAlienProbes::Spec(Design).Cloaks) { return false; }
	if(bEnable && !PrepareCloak()) { return false; }
	bConceal=bEnable;
	return true;
}

void AAlienProbe::SetMainVisible(bool bVisible)
{
	Super::SetMainVisible(bVisible && CloakPhase<1.f);
	Scanner->SetVisibility(bVisible && CloakPhase<1.f);
	for(auto& Part:Equipment) { Part->SetVisibility(bVisible && CloakPhase<1.f); }
	if(Scanner->GetMaterial(0)!=Hull->GetMaterial(0))
	{
		TArray<UMaterialInterface*> Slots;
		for(int I=0;I<=AccentMIDs.Num();++I) { Slots.Add(Hull->GetMaterial(I)); }
		Scanner->ConfigureMaterialSet(Slots);
	}
	const bool Lit=bVisible && CloakPhase<.19f;
	Glow->SetVisibility(Lit);
	GlowWarm->SetVisibility(Lit);
	Engines->SetVisibility(Lit,true);
	if(CloakField) { CloakField->SetVisibility(bVisible && CloakPhase>.1f && CloakPhase<1.f); }
}

void AAlienProbe::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if(bDying)
	{
		SetEnginePower(0.f);
		ReleaseCloakVisuals();
		return;
	}
	if(Design==EAlienProbeType::OrionTalon && JawPhase!=(bJawOpen?1.f:0.f))
	{
		JawPhase=FMath::FInterpConstantTo(JawPhase,bJawOpen?1.f:0.f,DeltaSeconds,1.1f);
		PoseEquipment();
	}
	if(SlonkAlienProbes::IsRingProbe(Design))
	{
		RingTime=FMath::Fmod(RingTime+DeltaSeconds*(.6f+PowerSetting),10.f);
		PoseEquipment();
	}
	if(bScanning || Extension>0.f)
	{
		Extension=FMath::FInterpConstantTo(Extension,bScanning?1.f:0.f,DeltaSeconds,.9f);
		ScanTime=Extension>0.f?ScanTime+DeltaSeconds:0.f;
		PoseScanner();
		if(Design==EAlienProbeType::AndorianArc || SlonkAlienProbes::IsIndustrialProbe(Design)) { PoseEquipment(); }
	}
	const float Target=bConceal?1.f:0.f;
	if(CloakPhase==Target) { return; }
	CloakPhase=FMath::FInterpConstantTo(CloakPhase,Target,DeltaSeconds,1.f/FMath::Max(.1f,TransitionSeconds));
	RevealWeight=FMath::FInterpConstantTo(RevealWeight,1.f-Target,DeltaSeconds,6.f);
	if(CloakPhase==Target) { RevealWeight=0.f; }
	ApplyCloak();
	SetEnginePower(PowerSetting);
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlonkAlienProbeTest,"Slonk.Vessel.AlienProbes",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FSlonkAlienProbeTest::RunTest(const FString&)
{
	using namespace SlonkAlienProbes;
	TSet<uint32> Shapes;
	for(auto Type:{EAlienProbeType::KlingonScout,EAlienProbeType::KlingonSentry,EAlienProbeType::RomulanGlider,EAlienProbeType::RomulanWatcher,
		EAlienProbeType::OrionTalon,EAlienProbeType::OrionProspector,EAlienProbeType::AndorianLance,EAlienProbeType::AndorianArc,
		EAlienProbeType::VulcanMeridian,EAlienProbeType::VulcanObservatory,EAlienProbeType::TellariteInspector,EAlienProbeType::TellariteCorer})
	{
		const double Length=Spec(Type).Length;
		TestEqual(TEXT("Only Romulan probes cloak"),Spec(Type).Cloaks,Type==EAlienProbeType::RomulanGlider || Type==EAlienProbeType::RomulanWatcher);
		auto* Head=NewObject<UDynamicMesh>();
		TArray<FRcsNozzle> Dummy;
		FPackage Instrument{Head,nullptr,nullptr,Dummy,Length,0,FRandomStream(0)};
		Instrument.Turret(Type);
		const auto& SensorMesh=Head->GetMeshRef();
		TestTrue(TEXT("Sensor generated"),SensorMesh.TriangleCount()>0);
		const auto Home=ScannerPose(Type,0.,1.,Length);
		const auto Raised=ScannerPose(Type,1.,1.,Length);
		TestTrue(TEXT("Centered when stowed"),Home.GetRotation().Equals(FQuat::Identity));
		TestTrue(TEXT("Scanner slews"),!Raised.GetRotation().Equals(FQuat::Identity));
		TestTrue(TEXT("Telescoping stroke"),FMath::IsNearlyEqual(Raised.GetLocation().Z-Home.GetLocation().Z,.124*Length,.001));
		for(double Step:{0.,.25,.5,.75,1.})
		{
			const FTransform Pose=ScannerPose(Type,Step,Step*2.,Length);
			double Radius=0.;
			for(int I:SensorMesh.VertexIndicesItr())
			{
				Radius=FMath::Max(Radius,Pose.TransformPosition(SensorMesh.GetVertex(I)).Size());
			}
			TestTrue(TEXT("Sensor stays in bounds"),Radius<Length*.55);
		}
		if(Type==EAlienProbeType::KlingonSentry)
		{
			// Bound the swept housing by its aft and upper limits, then check
			// each stepped lens cylinder against that envelope.
			double Aft=1.,Top=0.;
			for(int Angle=-38;Angle<=38;++Angle)
			{
				const FRotator Yaw(0,Angle,0);
				for(int Id:SensorMesh.VertexIndicesItr())
				{
					const FVector Point=(Raised.GetLocation()+Yaw.RotateVector(SensorMesh.GetVertex(Id)))/Length;
					Aft=FMath::Min(Aft,Point.X);
					Top=FMath::Max(Top,Point.Z);
				}
			}
			double Gap=1.;
			for(int Step=0;Step<=900;++Step)
			{
				const double Span=.30+Step*.0001;
				const double Nose=SentryPodX(Span)+.159;
				auto CheckClearance=[&](double Front,double Radius)
				{
					Gap=FMath::Min(Gap,FMath::Max(Aft-Front,Span-Radius-Top));
				};
				CheckClearance(Nose-.19*.049,.049);
				CheckClearance(Nose-.08*.049,.84*.049);
				CheckClearance(Nose,.62*.049);
				CheckClearance(Nose+.0008,.23*.049);
			}
			TestTrue(FString::Printf(TEXT("Sentry lens clearance %.2f cm"),Gap*Length),Gap*Length>1.);
		}
		for(int SeedValue:{0,1,2,99,101,-1})
		{
			uint32 First=0;
			for(int Pass=0;Pass<2;++Pass)
			{
				auto* Body=NewObject<UDynamicMesh>();
				auto* Cool=NewObject<UDynamicMesh>();
				auto* Warm=NewObject<UDynamicMesh>();
				TArray<FRcsNozzle> Ports;
				Generate(Type,SeedValue,Body,Cool,Warm,Ports);
				TestEqual(TEXT("Engine layout"),Ports.Num(),Type==EAlienProbeType::KlingonSentry?1:3);
				for(const auto& Port:Ports)
				{
					TestTrue(TEXT("Aft exhaust direction"),Port.Size>0 && Port.ExhaustDir.Equals(-X));
					// The Arc's forward-swept tip engines can sit ahead of the actor origin.
					if(Type==EAlienProbeType::AndorianArc && FMath::Abs(Port.Position.Y)>.38*Length)
					{
						const double TipX=-.182+.28+.053*(uint32(SeedValue)%3u);
						TestTrue(TEXT("Arc nozzle behind receiver"),FMath::Abs(Port.Position.X/Length-(TipX-.164))<.0001);
						TestTrue(TEXT("Arc nozzle on raised wing"),FMath::Abs(Port.Position.Z/Length-.118)<.0001);
						const auto& HullGeometry=Body->GetMeshRef();
						int Obstructions=0;
						for(int Id:HullGeometry.VertexIndicesItr())
						{
							const FVector Delta=HullGeometry.GetVertex(Id)-Port.Position;
							if(Delta.X<-.001*Length && FMath::Square(Delta.Y)+FMath::Square(Delta.Z)<FMath::Square(.033*Length))
							{
								++Obstructions;
							}
						}
						TestEqual(TEXT("Clear Arc exhaust path"),Obstructions,0);
					}
					else { TestTrue(TEXT("Rear nozzle"),Port.Position.X<0); }
				}
				FBox Bounds(ForceInit);
				int Invalid=0;
				uint32 Hash=0;
				for(auto* Part:{Body,Cool,Warm})
				{
					const auto& Mesh=Part->GetMeshRef();
					TSet<int> Slots;
					for(int I:Mesh.TriangleIndicesItr())
					{
						const int Id=Mesh.Attributes()->GetMaterialID()->GetValue(I);
						Slots.Add(Id);
						if(Id<0 || Id>(Part==Body?4:0) || !(Mesh.GetTriArea(I)>.00001)) { ++Invalid; }
						Hash=HashCombineFast(Hash,GetTypeHash(Id));
					}
					TestEqual(TEXT("Populated finishes"),Slots.Num(),Part==Body?5:1);
					for(int I:Mesh.VertexIndicesItr())
					{
						const FVector V=Mesh.GetVertex(I);
						Bounds+=V;
						if(!(V.Size()<Length*.78)) { ++Invalid; }
						Hash=HashCombineFast(Hash,GetTypeHash(V));
					}
				}
				if(HasEquipment(Type))
				{
					for(double Side:{-1.,1.})
					{
						auto* Part=NewObject<UDynamicMesh>();
						FPackage Builder{Part,nullptr,nullptr,Ports,Length,int(uint32(SeedValue)%3u),FRandomStream(SeedValue)};
						Builder.MovingPart(Type,SeedValue,Side);
						const auto& Mesh=Part->GetMeshRef();
						TSet<int> Slots;
						for(int I:Mesh.TriangleIndicesItr())
						{
							const int Id=Mesh.Attributes()->GetMaterialID()->GetValue(I);
							Slots.Add(Id);
							if(Id<0 || Id>6 || !(Mesh.GetTriArea(I)>.00001)) { ++Invalid; }
						}
						TestTrue(TEXT("Moving optics"),Slots.Contains(5) && Slots.Contains(6));
						const FTransform Rest=EquipmentPose(Type,SeedValue,Side,0.,0.);
						if(IsIndustrialProbe(Type))
						{
							const FVector Center=Rest.GetLocation();
							int MatchingNozzles=0;
							for(const auto& Port:Ports)
							{
								const FVector Axis=Center-Port.Position;
								if(Axis.X>0 && FMath::Abs(Axis.Y)<.01 && FMath::Abs(Axis.Z)<.01) { ++MatchingNozzles; }
							}
							TestEqual(TEXT("One aligned pod nozzle per tool"),MatchingNozzles,1);
						}
						for(int I:Mesh.VertexIndicesItr())
						{
							const FVector Point=Rest.TransformPosition(Mesh.GetVertex(I));
							Bounds+=Point;
							Hash=HashCombineFast(Hash,GetTypeHash(Point));
						}
						for(int Step=0;Step<=12;++Step)
						{
							const auto Pose=EquipmentPose(Type,SeedValue,Side,Step/12.,Step*.35);
							for(int I:Mesh.VertexIndicesItr())
							{
								const FVector Point=Pose.TransformPosition(Mesh.GetVertex(I));
								if(Type==EAlienProbeType::TellariteCorer)
								{
									const FVector Offset=(Point-Rest.GetLocation())/Length;
									if(Offset.X>=-.036 && Offset.X<=-.004 && FVector2D(Offset.Y,Offset.Z).Size()>.0498) { ++Invalid; }
								}
								if(IsRingProbe(Type) && FMath::Abs(Point.X-Rest.GetLocation().X)>.033*Length) { ++Invalid; }
								const bool Crosses=!IsRingProbe(Type) && Point.Y*Side<=0;
								const bool InsideRing=IsRingProbe(Type) && FVector2D(Point.Y,Point.Z).Size()<(RingRadius(Type,SeedValue,Side)-.028)*Length;
								if(Crosses || InsideRing || Point.Size()>.85*Length) { ++Invalid; }
							}
						}
					}
				}
				TestEqual(TEXT("Valid geometry"),Invalid,0);
				TestTrue(TEXT("Nominal length"),FMath::Abs(Bounds.GetSize().X-Length)<.02);
				if(Pass) { TestEqual(TEXT("Repeatable layout"),Hash,First); }
				else { First=Hash; Shapes.Add(Hash); }
			}
		}
	}
	TestEqual(TEXT("Distinct hulls"),Shapes.Num(),72);
	return true;
}
#endif
