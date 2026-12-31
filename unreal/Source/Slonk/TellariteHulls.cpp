#include "VesselDesign.h"
#include "MeshPrims.h"
#include "CabinGlass.h"
#include "DynamicMesh/DynamicMeshAttributeSet.h"

namespace SlonkDesign
{
	using namespace SlonkMesh;

	// Cruiser shells use oval sections. Keep machined edges on the thermal collars.
	static void BuildTellariteCruiser(int Kit,double Span,float L,UDynamicMesh* H,
		UDynamicMesh* G,UDynamicMesh* W,TArray<FRunningLight>& Lamps)
	{
		const FVector X=FVector::ForwardVector,Y=FVector::RightVector,Z=FVector::UpVector;
		using FProfile=std::initializer_list<FVector2D>;
		auto Turn=[&](int Slot,FVector C,FProfile Profile,double Height,double Width,bool Smooth=true)
		{
			TArray<FVector2D> P=Scaled(Profile,L,L);
			// Cut the longitudinal corners twice, preserving poles and the
			// tangent of the first and last edges. Keep machined rims sharp.
			for (int Pass=0; Smooth && Pass<2; ++Pass)
			{
				TArray<FVector2D> Q;
				Q.Reserve(2*P.Num());
				Q.Add(P[0]);
				for (int I=1; I<P.Num(); ++I)
				{
					Q.Add(P[I-1]*.75+P[I]*.25);
					Q.Add(P[I-1]*.25+P[I]*.75);
				}
				Q.Add(P.Last());
				P=MoveTemp(Q);
			}
			CurrentMaterialID()=Slot;
			const int First=H->GetMeshRef().MaxTriangleID();
			RevolveX(H,C*L,MoveTemp(P),Smooth?40:32,Height,Width);
			// Preserve material IDs on the revolved sections in UE 5.8.
			auto& Mesh=H->GetMeshRef();
			Mesh.EnableAttributes();
			Mesh.Attributes()->EnableMaterialID();
			for (int I=First; I<Mesh.MaxTriangleID(); ++I) { Mesh.Attributes()->GetMaterialID()->SetValue(I,Slot); }
		};
		auto Pipe=[&](int Slot,FVector A,FVector B,double R)
		{
			CurrentMaterialID()=Slot;
			CylinderBetween(H,A*L,B*L,R*L,24);
		};
		auto Glow=[&](FVector A,FVector B,double R)
		{
			CurrentMaterialID()=0;
			CylinderBetween(G,A*L,B*L,R*L,32);
		};
		auto Port=[&](FVector Face,FVector D,double R)
		{
			Pipe(2,Face-D*.029,Face-D*.004,R);
			Pipe(0,Face-D*.012,Face-D*.002,R*.935);
			Pipe(1,Face-D*.005,Face,R*.821);
			Glow(Face-D*.001,Face+D*.001,R*.675);
			Pipe(2,Face,Face+D*.002,R*.402);
			Glow(Face+D*.001,Face+D*.0025,R*.216);
		};
		auto Vent=[&](int Slot,FVector C,FVector Size,FRotator Rot=FRotator::ZeroRotator)
		{
			CurrentMaterialID()=Slot;
			Box(H,C*L,Size*L,Rot);
		};

		// The compact ship has a long waist. The broad ship carries its
		// armor farther back, with an extra pair of lateral blisters.
		const double Beam=1.07+.245*Kit;
		const double Start=.156-.058*Kit;
		const double Height=Kit==0?.91:Kit==1?1.12:.96;
		Turn(2,{},{{0,-.487},{.083,-.484},{.148,-.41},{.155,-.282},
			{.116,-.162},{.081,-.082},{.067,.084},{.086,.21},{0,.315}},1.,1.09);
		Turn(0,{},{{0,Start-.029},{.071,Start},{.104,Start+.073},{.119,.296},
			{.109,.388},{.074,.459},{.041,.496},{0,.5}},Height,Beam);
		// Interleaved dorsal brow, recessed seam and lower mandible.
		Turn(1,Z*.025,{{0,Start},{.081,Start+.068},{.118,.285},{.11,.38},
			{.077,.451},{.04,.489},{0,.496}},Height*.8,Beam*1.028);
		Turn(0,Z*.042,{{0,Start-.008},{.082,Start+.058},{.119,.284},{.113,.37},
			{.085,.437},{.045,.484},{0,.494}},Height*.76,Beam*1.055);
		Turn(0,-Z*.039,{{0,Start+.028},{.087,.247},{.11,.336},{.094,.405},
			{.05,.468},{0,.481}},.705,Beam);
		Turn(2,Z*.098,{{0,.165},{.061,.227},{.074,.306},{.054,.375},{0,.417}},.57,1.19);
		Turn(0,Z*.114,{{0,.181},{.057,.242},{.064,.316},{.039,.371},{0,.394}},.59,1.17);
		Pipe(1,{.302,0,.145},{.302,0,.153},.019);
		Glow({.302,0,.152},{.302,0,.155},.01);
		// The middle hull has a raised two-tier command deck.
		if (Kit==1)
		{
			Turn(2,Z*.114,{{0,.036},{.048,.117},{.062,.212},{.046,.305},{0,.338}},1.,1.41);
			Turn(1,Z*.152,{{0,.086},{.044,.154},{.045,.222},{0,.282}},.7,1.36);
			Turn(4,Z*.165,{{0,.082},{.042,.149},{.049,.213},{0,.281}},.6,1.44);
		}
		const FVector DishNormal=FVector(.71,0,-.704).GetSafeNormal();
		Port({.451,0,-.087},DishNormal,.067);
		Glow({.282,0,-.098},{.282,0,-.119},.027);

		for (int J=0; J<5; ++J)
		{
			const double A=-.142+.043*J;
			const double R=.112-.006*J;
			Turn(J==3?4:0,X*A,{{R-.027,-.019},{R-.004,-.019},{R,-.013},
				{R,.008},{R-.006,.016},{R-.027,.016}},1.,1.,false);
		}
		for (double S : {-1.,1.})
		{
			const FVector V=Y*S;
			Port(-X*.497+Z*(S*.054),-X,.051);
			for (const FVector D : {V,Z*S})
			{
				const bool Side=D.Y!=0.;
				const double End=Side?-.139+.064*Kit:Kit==2?-.079:-.222;
				const double Rise=Kit==0?.132:Kit==1?.18:.211;
				const FVector Pod=D*(Side?Span:Rise);
				Turn(2,Pod*.55,{{0,-.461},{.072,-.421},{.09,-.301},{.054,-.214},{0,-.169}},
					Side?.84:1.58,Side?1.76:.82);
				Turn(0,Pod,{{0,-.478},{.046,-.477},{.073,-.422},{.078,-.32},
					{.069,End-.076},{.045,End-.013},{.023,End},{0,End+.002}},1.,Side?1.:1.18);
				Port(Pod-X*.49,-X,.049);
				for (int J=0; J<3; ++J)
				{
					const double R=.058+.006*J;
					Turn(J==1?1:2,Pod-X*(.46-.016*J),{{R-.013,-.006},{R,-.006},
						{R+.002,0},{R,.006},{R-.013,.006}},1.,Side?1.:1.18,false);
				}
				// Overlapping service panels wrap around each housing.
				for (int J=0; J<3; ++J)
				{
					const double A=-.321+.026*J;
					const double R=.0785-.001*J;
					Turn(J==0?4:0,Pod+X*A,{{R-.014,0},{R,0},{R+.002,.004},
						{R,.022},{R-.014,.022}},1.,Side?1.:1.18,false);
				}
				// Cooling grilles follow the pod crown, with separate outer lips.
				const FVector Rail=Pod+D*.074-X*.353;
				Vent(1,Rail,Side?FVector(.115,.008,.05):FVector(.115,.05,.008));
				for (int J=0; J<9; ++J)
				{
					Vent(J==0?4:2,Rail+D*.005+X*(J*.012-.048),
						Side?FVector(.005,.006,.046):FVector(.005,.046,.006));
				}
				for (double Q : {-1.,1.})
				{
					const FVector Edge=Rail-D*.005+(Side?Z:Y)*(.028*Q);
					Pipe(0,Edge-X*.061,Edge+X*.06,.006);
				}
				Pipe(1,Pod+X*(End-.014),Pod+X*(End+.003),.024);
				CurrentMaterialID()=0;
				CylinderBetween(W,(Pod+X*(End+.002))*L,(Pod+X*(End+.005))*L,L*.014,20);
			}
			Lamps.Emplace((V*(Span+.083)-X*.401)*L,URunningLightsComponent::FormationAmber(),
				ERunningLightMode::Blink,2.2f,0.f,.002*L);

			const double End=.174+.059*Kit;
			const FVector Tube=V*(Span-.029)+Z*(Kit==0?.027:Kit==1?-.014:-.054);
			Turn(2,Tube*.62,{{0,-.227},{.046,-.165},{.052,-.039},{.035,.112},{0,.169}},.94,1.94);
			Pipe(1,Tube-X*.263,Tube+X*End,.054);
			Glow(Tube-X*.201,Tube+X*(End-.009),.055);
			const int Count=6+Kit;
			const double Pitch=(End+.202)/Count;
			for (int J=0; J<Count; ++J)
			{
				const FVector Band=Tube+X*(-.202+Pitch*J);
				Turn(J%3==1?2:0,Band,{{.051,0},{.061,0},{.066,.008},
					{.066,Pitch-.012},{.062,Pitch-.006},{.051,Pitch-.006}},1.,1.,false);
			}
			for (double Q : {-1.,1.})
			{
				const FVector Line=Tube+V*.045+Z*(Q*.048);
				Pipe(2,Line-X*.211,Line+X*(End-.015),.007);
				Pipe(3,Line-X*.118,Line+X*.064,.008);
			}
			Port(Tube+X*(End+.011),X,.061);
			const FVector Cheek=V*(Beam*.101)-Z*.016;
			Turn(2,Cheek,{{0,.206},{.024,.272},{.028,.344},{.012,.395},{0,.414}},1.34,1.);
			for (int I=0; I<6; ++I)
			{
				const FVector A=Cheek+X*(.274+.013*I+(I>=3?.012:0.))+V*.025;
				Pipe(1,A-V*.009,A+V*.004,.0046);
				CurrentMaterialID()=0;
				SlonkGlass::Port(W,(A+V*.003)*L,(A+V*.005)*L,(I%3==1?.003:.0022)*L,10);
			}
			if (Kit==2)
			{
				Turn(0,Tube+Z*.071,{{0,-.139},{.053,-.056},{.079,.125},{.057,.212},{0,.275}},1.23,1.);
			}
		}
	}

	void BuildTellarite(EStarshipClass Class,int32 Seed,float L,UDynamicMesh* H,
		UDynamicMesh* G,UDynamicMesh* W,TArray<FRunningLight>& Lamps)
	{
		TGuardValue<int32> Restore(CurrentMaterialID(),0);
		const bool Freight=Class==EStarshipClass::TellariteFreighter;
		const bool Tug=Class==EStarshipClass::TellariteTug;
		const int Kit=uint32(Seed)%3;
		FRandomStream Rng(Seed);
		const double Span=(Freight?.154:Tug?.249:.204)+Kit*.025+Rng.FRandRange(-.007f,.007f);
		if (!Freight && !Tug)
		{
			BuildTellariteCruiser(Kit,Span,L,H,G,W,Lamps);
			return;
		}
		const FVector X=FVector::ForwardVector,Y=FVector::RightVector,Z=FVector::UpVector;
		// Longitudinal frames describe separate armor sections around a structural core.
		struct FFrameSection { double At,Width,Height; };
		auto Shell=[&](int Slot,FVector C,std::initializer_list<FFrameSection> Profile,double Roundness=.915)
		{
			CurrentMaterialID()=Slot;
			TArray<FTransform> Path;
			auto Frame=[&](const FFrameSection& A,const FFrameSection& B,double T)
			{
				const double At=FMath::Lerp(A.At,B.At,T);
				const double Width=FMath::Lerp(A.Width,B.Width,T);
				const double Height=FMath::Lerp(A.Height,B.Height,T);
				Path.Emplace(FQuat::Identity,(C+At*X)*L,FVector(1,Width*L,Height*L));
			};
			// Keep the mounting faces fixed and soften each intermediate shoulder.
			const auto* Prev=Profile.begin();
			Frame(*Prev,*Prev,0.);
			for (const auto* Next=Prev+1; Next!=Profile.end(); ++Next)
			{
				Frame(*Prev,*Next,.25);
				Frame(*Prev,*Next,.75);
				Prev=Next;
			}
			Frame(*Prev,*Prev,0.);
			PF::AppendSweepPolygon(H,Opts(),FTransform::Identity,RoundRect(1,1,Roundness,7),Path);
		};
		auto Block=[&](int Slot,FVector C,FVector D,FRotator Rot=FRotator::ZeroRotator)
		{
			CurrentMaterialID()=Slot;
			Box(H,C*L,D*L,Rot);
		};
		auto Lamp=[&](UDynamicMesh* M,FVector C,FVector D)
		{
			CurrentMaterialID()=0;
			Box(M,C*L,D*L);
		};
		auto Pipe=[&](int Slot,FVector A,FVector B,double R)
		{
			CurrentMaterialID()=Slot;
			CylinderBetween(H,A*L,B*L,R*L,16);
		};
		auto Port=[&](FVector C,double R,double Sign)
		{
			const FVector D=X*Sign;
			Pipe(2,C-D*.021,C,R);
			Pipe(1,C-D*.001,C+D*.002,R*.815);
			CurrentMaterialID()=0;
			CylinderBetween(G,(C+D*.001)*L,(C+D*.003)*L,R*L*.64,20);
			Pipe(2,C+D*.002,C+D*.004,R*.26);
		};
		// Four peripheral thrust pods and two stacked core nozzles.
		Shell(2,{},{{-.488,.085,.115},{-.418,.131,.139},{-.314,.128,.132},{-.208,.068,.076}});
		for (double S : {-1.,1.})
		{
			const FVector V=Y*S;
			Port(-X*.496+Z*(S*.054),.048,-1.);
			for (FVector Direction : {V,Z*S})
			{
				const bool Lateral=Direction.Y!=0.;
				const double Radius=Lateral?Span:Freight?.151:.19;
				const FVector Pod=Direction*Radius;
				const double End=Lateral?(Tug?-.13:-.245):-.204;
				Shell(2,Pod*.55,{{-.448,.037,.033},{-.355,Lateral?Radius*.62:.057,Lateral?.058:Radius*.62},
					{-.237,.038,.034}});
				Shell(0,Pod,{{-.479,.039,.041},{-.423,.063,.063},{-.324,.068,.067},
					{End-.038,.047,.048},{End,.031,.029}});
				Port(Pod-X*.487,.041,-1.);
				for (int J=0; J<4; ++J)
				{
					const FVector Rib=Pod-X*(.432-.029*J);
					Pipe(J==1?3:2,Rib,Rib+X*.009,.069);
				}
				Block(1,Pod+X*End,{.007,.049,.036});
				Lamp(W,Pod+X*(End+.004),{.004,.035,.012});
				Block(1,Pod+Direction*.064-X*.36,Lateral?FVector(.101,.011,.044):FVector(.101,.044,.011));
				for (int I=0; I<6; ++I)
				{
					Block(I==0?4:2,Pod+Direction*.07-X*(.401-.016*I),
						Lateral?FVector(.007,.007,.04):FVector(.007,.04,.007));
				}
			}
			Lamps.Emplace((V*(Span+.074)-X*.401)*L,URunningLightsComponent::FormationAmber(),
				ERunningLightMode::Blink,2.2f,0.f,.002*L);
		}

		// An offset cargo wheelhouse or a low salvage cab.
		const double Bow=Freight?.357:.169;
		const double Width=Freight?.098:.13;
		const double Height=Freight?.08:.107;
		const double Nose=Tug?.294:.496;
		Shell(1,{},{{-.318,.064,.079},{-.116,.071,.071},{Bow,.067,.064}});
		Shell(0,{},{{Bow-.122,.06,.054},{Bow-.051,Width*.86,Height*.89},
			{Bow,Width,Height},{Nose-.087,Width*.92,Height*.93},{Nose,Width*.48,Height*.52}});
		Port(X*Nose-Z*.013,Freight?.034:.043,1.);
		const FVector Cab(Bow+.012,Freight?.017:0,Height);
		Shell(2,Cab,{{-.103,.027,.011},{-.042,.072,.033},{.034,.066,.028},{.081,.036,.007}});
		Block(1,Cab+FVector(.026,0,.028),{.073,.112,.023});
		for (int I=-5; I<=5; ++I)
		{
			SlonkGlass::PaneAt(L,W,Cab+FVector(.063,.009*I,.028),{.003,.006,.009});
		}
		Shell(4,Cab+Z*.041,{{-.066,.024,.006},{-.015,.072,.016},{.028,.071,.014},{.075,.059,.004}});
		for (int I=0; I<3; ++I)
		{
			const double A=Bow-.08+.022*I;
			const double R=.88+.054*I;
			Shell(I==0?2:0,{},{{A,Width*(R-.09),Height*(R-.09)},
				{A+.005,Width*R,Height*R},{A+.018,Width*R,Height*R}});
		}

		for (double S : {-1.,1.})
		{
			const FVector V=Y*S;
			for (int I=0; I<5; ++I)
			{
				const FVector P=Cab+V*.056+X*(-.005+.013*I)+Z*.028;
				SlonkGlass::PaneAt(L,W,P,{I==2?.004:.007,.003,.004});
			}
			// Layered cheek rails and a strip of inset cabin ports.
			const double Aft=Bow+.007;
			const double Run=Nose-.093-Aft;
			const FVector CheekStart(Aft,S*Width,.016);
			const FVector CheekEnd(Aft+Run,S*Width*.926,.016);
			Pipe(2,CheekStart,CheekEnd,.013);
			Pipe(2,CheekStart-Z*.038,CheekEnd-Z*.038,.009);
			for (int J=0; J<5; ++J)
			{
				const FVector P=FMath::Lerp(CheekStart,CheekEnd,(J+.5)/5.);
				SlonkGlass::PaneAt(L,W,P+V*.013,{Run*(J%2?.063:.094),.003,.0036},{},false,V);
			}
			if (Freight)
			{
				const int Count=3+Kit;
				const double Pitch=.493/Count;
				for (int J=0; J<Count; ++J)
				{
					const FVector C=V*Span+X*(-.216+Pitch*(J+.5));
					const double Half=Pitch*.455;
					Block(2,C-V*(Span*.51),{.05,Span,.107});
					if (Kit==1 || (Kit==2 && J%2==0))
					{
						Shell(0,C,{{-Half,.056,.056},{-Half*.8,.084,.084},{0,.086,.086},
							{Half*.8,.084,.084},{Half,.056,.056}},.998);
						for (double Q : {-1.,1.})
						{
							const FVector Band=C+X*(Half*.65*Q);
							Pipe(3,Band-X*.005,Band+X*.005,.089);
						}
						Pipe(2,C+Z*.079,C+Z*.098,.023);
						Pipe(3,C+Z*.093,C+Z*.101,.026);
					}
					else
					{
						Shell(J%2?4:0,C,{{-Half,.061,.075},{-Half+.011,.083,.105},
							{Half-.011,.083,.105},{Half,.061,.075}},.38);
						Block(1,C+V*.083,{Half*1.48,.005,.049});
						for (int I=-2; I<=2; ++I)
						{
							Block(I==0?3:2,C+V*.086+X*(Half*I*.28),{.007,.005,.042});
						}
						for (double Q : {-1.,1.}) { Block(3,C+Z*.105+X*(Half*.53*Q),{.008,.104,.008}); }
					}
				}
				for (int J=0; J<=Count; ++J)
				{
					const double A=-.216+Pitch*J;
					Block(2,{A,S*.063,.049},{.013,.059,.074});
					Pipe(2,{A,S*.033,.071},{A,S*(Span-.052),.082},.007);
				}
				Pipe(3,V*.042-X*.299+Z*.07,V*.042+X*.32+Z*.07,.012);
			}
			else if (Tug)
			{
				// Twin tractor booms with replaceable tools at the knuckles.
				const FVector Arm=V*Span;
				Shell(2,V*Span*.51,{{-.053,Span*.29,.022},{.031,Span*.64,.068},{.142,Span*.38,.024}});
				Shell(2,Arm,{{-.237,.043,.035},{-.04,.075,.076},{.114,.062,.052},{.383,.039,.044}});
				Shell(3,Arm+Z*.043,{{-.109,.051,.021},{.025,.06,.045},{.129,.045,.021},{.32,.021,.008}});
				Pipe(4,Arm+X*.102+V*.04,Arm+X*.379+V*.037,.012);
				// Recessed winch controls and a covered hydraulic return.
				Block(1,Arm+V*.074+X*.004,{.097,.008,.051});
				for (int J=0; J<4; ++J)
				{
					Block(2,Arm+V*.079+X*(-.031+.023*J),{.017,.006,.044});
					if (J==0) { Lamp(G,Arm+V*.083-X*.031,{.004,.003,.004}); }
				}
				Pipe(2,Arm+V*.06+X*.079,Arm+V*.042+X*.351,.013);
				Pipe(3,Arm+V*.07+X*.095,Arm+V*.054+X*.335,.004);
				Block(1,V*Span*.62+X*.044+Z*.045,{.087,.077,.01});
				for (int J=0; J<5; ++J)
				{
					Block(0,V*Span*.62+X*(.012+.016*J)+Z*.052,{.008,.073,.009});
				}
				const FVector Hinge=Arm+X*.38;
				Pipe(2,Hinge-Z*.061,Hinge+Z*.061,.057);
				Pipe(3,Hinge+Z*.06,Hinge+Z*.067,.039);
				Pipe(1,Hinge+Z*.066,Hinge+Z*.071,.023);
				if (Kit==1)
				{
					Port(Arm+X*.496,.063,1.);
					Pipe(3,Hinge,Arm+X*.48,.041);
				}
				else
				{
					const FVector D=Kit==0?V:Z;
					for (double Q : {-1.,1.})
					{
						const FVector Tooth=Arm+X*.48+D*(.054*Q);
						Pipe(3,Hinge,Tooth,.019);
						Block(2,Tooth,{.04,.047,.055});
						Lamp(G,Tooth+X*.02,{.002,.017,.019});
					}
				}
			}
		}
		if (Tug)
		{
			const int Count=4;
			for (int I=0; I<Count; ++I)
			{
				const FVector Center=X*(-.187+.045*I);
				Pipe(I==Count-1?4:2,Center,Center+X*.032,.086);
				Block(0,Center+Z*.081+X*.016,{.031,.094,.024});
			}
		}
	}
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTellariteHullsTest,"Slonk.Vessel.TellariteHulls",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTellariteHullsTest::RunTest(const FString&)
{
	for (auto Class : {EStarshipClass::TellariteCruiser,EStarshipClass::TellariteFreighter,EStarshipClass::TellariteTug})
	{
		TestTrue(TEXT("Tellarite plating"),SlonkDesign::IsTellarite(Class) && SlonkDesign::UsesPlating(Class)
			&& !SlonkDesign::IsFleetClass(Class) && !SlonkDesign::IsAndorian(Class));
		const float L=Class==EStarshipClass::TellariteCruiser?23200.f:Class==EStarshipClass::TellariteTug?11600.f:28200.f;
		double Previous=0., PreviousHeight=0.;
		for (int Seed : {66,66,67,68,69,70,71,72,73,74,-1})
		{
			const FString Key=FString::Printf(TEXT("%s %d"),SlonkDesign::ClassName(Class),Seed);
			auto* H=NewObject<UDynamicMesh>();
			auto* G=NewObject<UDynamicMesh>();
			auto* W=NewObject<UDynamicMesh>();
			TArray<FRunningLight> Lamps;
			SlonkDesign::BuildTellarite(Class,Seed,L,H,G,W,Lamps);
			TestEqual(Key+TEXT(" lights"),Lamps.Num(),2);
			FBox Bounds(ForceInit);
			int Ports=0, Tubes=0, BowVertices=0;
			bool Dish=false;
			for (auto* Part : {H,G,W})
			{
				const auto& M=Part->GetMeshRef();
				int Mask=0,Bad=0;
				for (int T : M.TriangleIndicesItr())
				{
					const int Slot=M.Attributes()->GetMaterialID()->GetValue(T);
					if (!(M.GetTriArea(T)>.001) || Slot<0 || Slot>4) { ++Bad; }
					else { Mask|=1<<Slot; }
				}
				TestEqual(Key+TEXT(" invalid triangles"),Bad,0);
				TestEqual(Key+TEXT(" material coverage"),Mask,Part==H?31:1);
				for (int V : M.VertexIndicesItr())
				{
					const FVector P=M.GetVertex(V)/L;
					Bounds+=P;
					if (Part==G && P.X>.15 && FMath::Abs(P.Y)>.12) { Tubes|=P.Y>0?1:2; }
					if (Part==G && P.X>.42 && P.Z<-.085) { Dish=true; }
					if (Part==H && P.X>.415) { ++BowVertices; }
					if (Part==G && P.X<-.48)
					{
						if (FMath::Abs(P.Y)>.1) { Ports|=P.Y>0?1:2; }
						else if (FMath::Abs(P.Z)>.1) { Ports|=P.Z>0?4:8; }
						else { Ports|=P.Z>0?16:32; }
					}
				}
			}
			TestEqual(Key+TEXT(" six exhaust positions"),Ports,63);
			if (Class==EStarshipClass::TellariteCruiser)
			{
				if (PreviousHeight>0. && Seed!=66)
				{
					TestTrue(Key+TEXT(" distinct side profiles"),FMath::Abs(Bounds.GetSize().Z-PreviousHeight)>.035);
				}
				PreviousHeight=Bounds.GetSize().Z;
				TestEqual(Key+TEXT(" lateral emitters"),Tubes,3);
				TestTrue(Key+TEXT(" ventral deflector"),Dish);
				TestTrue(Key+TEXT(" curved prow"),BowVertices>500);
			}
			TestTrue(Key+TEXT(" length"),FMath::Abs(Bounds.GetSize().X-1.)<.003);
			TestTrue(Key+TEXT(" symmetry"),FMath::Abs(Bounds.Min.Y+Bounds.Max.Y)<.00002);
			if (Previous>0.) { TestEqual(Key+TEXT(" seed and beam"),FMath::IsNearlyEqual(Bounds.Max.Y,Previous,.000001),Seed==66); }
			Previous=Bounds.Max.Y;
		}
	}
	return true;
}
#endif
