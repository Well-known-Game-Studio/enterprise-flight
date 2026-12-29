#include "VesselDesign.h"
#include "MeshPrims.h"
#include "DynamicMesh/DynamicMeshAttributeSet.h"

namespace SlonkDesign
{
	using namespace SlonkMesh;

	void BuildTellarite(EStarshipClass Class,int32 Seed,float L,UDynamicMesh* H,
		UDynamicMesh* G,UDynamicMesh* W,TArray<FRunningLight>& Lamps)
	{
		TGuardValue<int32> Restore(CurrentMaterialID(),0);
		const bool Freight=Class==EStarshipClass::TellariteFreighter;
		const bool Tug=Class==EStarshipClass::TellariteTug;
		const int Kit=uint32(Seed)%3;
		FRandomStream Rng(Seed);
		const double Span=(Freight?.154:Tug?.249:.204)+Kit*.025+Rng.FRandRange(-.007f,.007f);
		const FVector X=FVector::ForwardVector,Y=FVector::RightVector,Z=FVector::UpVector;
		// Longitudinal frames describe separate armor sections around a structural core.
		struct FFrameSection { double At,Width,Height; };
		auto Shell=[&](int Slot,FVector C,std::initializer_list<FFrameSection> Profile)
		{
			CurrentMaterialID()=Slot;
			TArray<FTransform> Path;
			for (const FFrameSection& F : Profile)
			{
				Path.Emplace(FQuat::Identity,(C+F.At*X)*L,FVector(1,F.Width*L,F.Height*L));
			}
			PF::AppendSweepPolygon(H,Opts(),FTransform::Identity,Scaled({
				{-.52,-1},{.52,-1},{.91,-.69},{1,-.28},{1,.36},{.62,1},{-.62,1},{-1,.36},{-1,-.28},{-.91,-.69}},1,1),Path);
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
				const double Radius=Lateral?Span:Freight?.151:Tug?.19:.172+.016*Kit;
				const FVector Pod=Direction*Radius;
				const double End=Lateral?(Tug?-.13:Freight?-.245:-.105+.039*Kit):-.204;
				Block(2,Pod*.55-X*.356,Lateral?FVector(.135,Radius,.091):FVector(.131,.081,Radius));
				Shell(0,Pod,{{-.479,.039,.041},{-.423,.063,.063},{-.324,.068,.067},
					{End-.038,.047,.048},{End,.031,.029}});
				Port(Pod-X*.487,.041,-1.);
				for (int J=0; J<4; ++J)
				{
					const FVector Rib=Pod-X*(.432-.029*J);
					Pipe(J==1 && (Freight||Tug)?3:2,Rib,Rib+X*.009,.069);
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

		// An offset cargo wheelhouse, a low salvage cab or a broad armored prow.
		const double Bow=Freight?.357:Tug?.169:.266;
		const double Width=Freight?.098:Tug?.13:.146+.019*Kit;
		const double Height=Freight?.08:Tug?.107:.102;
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
			Lamp(W,Cab+FVector(.063,.009*I,.028),{.003,.006,.009});
		}
		Shell(0,Cab+Z*.041,{{-.066,.024,.006},{-.015,.072,.016},{.075,.059,.004}});

		for (double S : {-1.,1.})
		{
			const FVector V=Y*S;
			for (int I=0; I<5; ++I)
			{
				const FVector P=Cab+V*.056+X*(-.005+.013*I)+Z*.028;
				Lamp(W,P,{.008,.003,.006});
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
				Lamp(W,P+V*.013,{Run*.106,.003,.005});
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
						Pipe(0,C-X*Half,C+X*Half,.084);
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
							{Half-.011,.083,.105},{Half,.061,.075}});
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
				Block(2,V*Span*.51+X*.044,{.137,Span,.091});
				Shell(2,Arm,{{-.237,.043,.035},{-.04,.075,.076},{.114,.062,.052},{.383,.039,.044}});
				Shell(3,Arm+Z*.043,{{-.109,.051,.021},{.025,.06,.045},{.129,.045,.021},{.32,.021,.008}});
				Pipe(4,Arm+X*.102+V*.04,Arm+X*.379+V*.037,.012);
				// Recessed winch controls and a covered hydraulic return.
				Block(1,Arm+V*.074+X*.004,{.097,.008,.051});
				for (int J=0; J<4; ++J)
				{
					Block(2,Arm+V*.079+X*(-.031+.023*J),{.017,.006,.044});
					Lamp(W,Arm+V*.083+X*(-.031+.023*J),{.011,.003,.006});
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
			else
			{
				// Cruiser side tubes run in armored saddles along the narrow waist.
				const FVector Tube=V*(Width+.011);
				const double End=.234+.041*Kit;
				Block(2,V*(Width*.55)-X*.089,{.112,Width,.061});
				Pipe(2,Tube-X*.244,Tube+X*End,.047);
				Port(Tube+X*(End+.012),.052,1.);
				for (int J=0; J<6; ++J)
				{
					const FVector Band=Tube+X*(-.174+.056*J);
					Pipe(J==4?4:0,Band,Band+X*.036,.054);
				}
				Pipe(3,Tube-X*.175+Z*.046,Tube+X*.172+Z*.046,.007);
				for (int J=0; J<3; ++J)
				{
					const double A=.342+.023*J;
					Block(2,{A,S*Width*.48,Height*.92},{.018,.031,.024},FRotator(0,12*S,0));
				}
				for (int J=0; J<=Kit; ++J)
				{
					const FVector Cheek=V*(Width*.87)+X*(.304+.042*J);
					Shell(J==1?2:0,Cheek,{{-.029,.016,.044},{-.014,.04,.062},{.015,.04,.062},{.029,.016,.045}});
					Block(1,Cheek+V*.04,{.023,.005,.027});
					Lamp(W,Cheek+V*.043,{.016,.003,.006});
				}
			}
		}
		if (!Tug && !Freight)
		{
			Block(1,{.364,0,.099},{.093,.069,.014});
			for (int J=0; J<6; ++J)
			{
				Block(0,{.332+.013*J,0,.107},{.007,.062,.008});
			}
		}
		if (!Freight)
		{
			const int Count=Tug?4:6;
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
		double Previous=0.;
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
			int Ports=0;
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
					if (Part==G && P.X<-.48)
					{
						if (FMath::Abs(P.Y)>.1) { Ports|=P.Y>0?1:2; }
						else if (FMath::Abs(P.Z)>.1) { Ports|=P.Z>0?4:8; }
						else { Ports|=P.Z>0?16:32; }
					}
				}
			}
			TestEqual(Key+TEXT(" six exhaust positions"),Ports,63);
			TestTrue(Key+TEXT(" length"),FMath::Abs(Bounds.GetSize().X-1.)<.003);
			TestTrue(Key+TEXT(" symmetry"),FMath::Abs(Bounds.Min.Y+Bounds.Max.Y)<.00002);
			if (Previous>0.) { TestEqual(Key+TEXT(" seed and beam"),FMath::IsNearlyEqual(Bounds.Max.Y,Previous,.000001),Seed==66); }
			Previous=Bounds.Max.Y;
		}
	}
	return true;
}
#endif
