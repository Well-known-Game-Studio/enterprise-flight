#include "VesselDesign.h"
#include "MeshPrims.h"
#include "CabinGlass.h"
#include "DynamicMesh/DynamicMeshAttributeSet.h"

namespace SlonkDesign
{
	using namespace SlonkMesh;

	void BuildAndorian(EStarshipClass Class,int32 Seed,float L,UDynamicMesh* H,
		UDynamicMesh* G,UDynamicMesh* W,TArray<FRunningLight>& Lamps)
	{
		TGuardValue<int32> Restore(CurrentMaterialID(),0);
		const bool Guard=Class==EStarshipClass::AndorianEscort;
		const bool Patrol=Class==EStarshipClass::AndorianPatrol;
		const int Kit=uint32(Seed)%3;
		FRandomStream Rng(Seed);
		const double Span=(Guard?.294:Patrol?.203:.25)+Kit*.036+Rng.FRandRange(-.009f,.009f);
		const double Beam=(Guard?.099:Patrol?.056:.082)*(Kit==0?.93:Kit==1?1.13:1.);
		const double Machinery=Patrol?.065:Guard?.091:.108;
		const double Intake=Kit==0?.139:Kit==1?.18:.226;
		const double Root=Guard?-.145:Patrol?-.287:-.234;
		const double Pod=Root+(Kit==0?-.067:Kit==1?.028:.125);
		const FVector X=FVector::ForwardVector,Y=FVector::RightVector,Z=FVector::UpVector;

		// Cross sections of the flared keel, deckhouses and outboard drive fairings.
		struct FRing { double At,HalfWidth,Height; };
		auto Body=[&](int Slot,FVector C,std::initializer_list<FRing> Rings)
		{
			CurrentMaterialID()=Slot;
			TArray<FTransform> Frames;
			for (const FRing& Ring : Rings)
			{
				Frames.Emplace(FQuat::Identity,(C+X*Ring.At)*L,FVector(1,L*Ring.HalfWidth,L*Ring.Height));
			}
			PF::AppendSweepPolygon(H,Opts(),FTransform::Identity,Scaled({
				{-.37,-1},{.37,-1},{.85,-.54},{1,-.18},{1,.18},{.66,.82},{.35,1},
				{-.35,1},{-.66,.82},{-1,.18},{-1,-.18},{-.85,-.54}},1,1),Frames);
		};
		auto Plate=[&](int Slot,FVector C,FVector Axis,double Thickness,std::initializer_list<FVector2D> Shape)
		{
			CurrentMaterialID()=Slot;
			Extrude(H,C*L,X,Axis,Scaled(Shape,L,L),Thickness*L);
		};
		auto Block=[&](int Slot,FVector C,FVector Size)
		{
			CurrentMaterialID()=Slot;
			Box(H,C*L,Size*L);
		};
		auto Light=[&](UDynamicMesh* Mesh,FVector C,FVector Size)
		{
			CurrentMaterialID()=0;
			Box(Mesh,C*L,Size*L);
		};
		auto Rod=[&](int Slot,FVector A,FVector B,double Radius)
		{
			CurrentMaterialID()=Slot;
			CylinderBetween(H,A*L,B*L,Radius*L,14);
		};

		// A pinched waist leaves daylight between the bow and the drive pods.
		Body(0,{},{{-.499,.06,.029},{-.41,.108,.058},{Root,.108,.065},
			{.041,Beam*.53,.037},{.208,Beam*.72,.045},{.302,Beam,.067},
			{.382,Beam,.067},{.472,Beam*.46,.031},{.5,.012,.014}});
		Body(3,Z*.038,{{-.424,.05,.011},{Root,.064,.05},{.067,.03,.02},
			{.217,.036,.022},{.332,Beam*.73,.047},{.441,.023,.006}});
		// An inset gallery between the forward armor belt and bridge cap.
		Body(1,Z*.065,{{.247,.021,.006},{.301,Beam*.79,.013},{.383,Beam*.72,.012},{.422,.022,.004}});
		Body(2,Z*.078,{{.241,.026,.009},{.31,Beam*.75,.01},{.368,Beam*.7,.009},{.413,.017,.004}});
		Block(1,{.349,0,.091},{.072,Beam*1.01,.015});
		Body(3,Z*.056,{{.394,.036,.011},{.428,Beam*.46,.009},{.478,.009,.003}});
		Body(2,Z*.049,{{.427,.028,.013},{.477,.012,.011},{.497,.007,.005}});
		Light(G,{.497,0,.049},{.002,.011,.005});
		Body(0,Z*.101,{{.28,.016,.004},{.333,Beam*.65,.013},{.39,Beam*.56,.004}});
		Block(2,{.326,0,.115},{.043,.029,.007});
		Block(1,{.326,0,.119},{.027,.018,.003});
		for (int J=-1; J<=1; ++J) { Block(4,{.326+J*.008,0,.121},{.003,.015,.002}); }
		for (int J=-3; J<=3; ++J) { SlonkGlass::PaneAt(L,W,{.385,J*Beam*.12,.092},{.003,Beam*.069,.004}); }
		for (int J=0; J<6; ++J)
		{
			const double A=Root+.044+.032*J;
			const double Top=FMath::Lerp(.088,.058,(A-Root)/(.067-Root));
			Block(J==0?4:2,{A,0,Top-.006},{.013,.05,.016});
		}
		// Raised enamel shield on the flat part of the spine. The twin barbs
		// flank a separate ice-blue spear, with a dark gap along each edge.
		const FVector Crest(.144,0,.059);
		Plate(1,Crest,Y,.006,{{-.046,0},{-.025,-.027},{.026,-.025},{.052,0},{.026,.025},{-.025,.027}});
		Plate(2,Crest+Z*.003,Y,.003,{{-.029,0},{.008,-.005},{.044,0},{.008,.005}});
		for (double Side : {-1.,1.})
		{
			Plate(4,Crest+Z*.003,Y*Side,.003,{{-.033,.006},{-.021,.02},{.021,.019},
				{.034,.006},{.011,.012},{-.018,.012}});
			// Edge rails and shielded service conduits.
			const FVector Rail=Y*Side*.027;
			Rod(3,Rail+FVector(.056,0,.045),Rail+FVector(.219,0,.046),.006);
			Rod(2,Rail+FVector(.074,0,.05),Rail+FVector(.197,0,.051),.002);
		}
		// A central launch bay on transverse wings, divided tail on the swept variants.
		if (Kit==1)
		{
			Body(3,Z*.054,{{-.483,.051,.019},{-.409,.076,.044},{-.292,.059,.037},{-.202,.027,.01}});
			Block(1,{-.483,0,.054},{.005,.085,.031});
			for (int I=-2; I<=2; ++I) { Block(2,{-.486,0,.054+I*.005},{.002,.067,.003}); }
			Light(W,{-.487,0,.071},{.003,.079,.003});
		}
		if (Patrol)
		{
			// Slotted dorsal scanner on a raked support.
			const double Height=.131+.028*Kit;
			Plate(3,{},Z,.021,{{-.226,.062},{-.245,Height},{-.201,Height},{-.117,.057}});
			Body(2,Z*Height,{{-.31,.018,.008},{-.246,.036,.023},{-.162,.029,.019},{-.107,.014,.005}});
			Light(G,{-.107,0,Height},{.003,.021,.006});
		}
		else if (Kit==1)
		{
			Body(2,Z*.094,{{-.428,.018,.005},{-.364,.041,.013},{-.253,.024,.005}});
		}
		for (double S : {-1.,1.})
		{
			const FVector V=Y*S;
			const FVector C=X*Pod+V*Span;
			// Layered side armor and windows recessed behind projecting brows.
			for (int J=0; J<7; ++J)
			{
				if (J!=3) { SlonkGlass::PaneAt(L,W,{.307+.011*J,S*Beam*(.79-.009*J),.066},{.006,.003,.0027}); }
				SlonkGlass::PaneAt(L,W,{.32+.009*J,S*Beam*.506,.092},{J%3==0?.0025:.005,.002,.003});
			}
			Body(0,V*(Beam*.77)+Z*.029,{{.193,.009,.007},{.277,.029,.022},
				{.364,.028,.022},{.413,.013,.011}});
			Body(2,V*(Beam*.79)-Z*.031,{{.24,.01,.007},{.304,.027,.016},{.392,.016,.01}});
			Rod(4,{.271,S*(Beam*.77+.028),.03},{.357,S*(Beam*.77+.028),.03},.002);
			if (Kit==2)
			{
				Body(3,V*(Beam*.91)-Z*.024,{{.325,.023,.018},{.408,.022,.019},{.468,.009,.007}});
				Light(G,{.469,S*Beam*.91,-.024},{.003,.012,.006});
			}
			else if (Kit==0)
			{
				Plate(2,V*(Beam*.45),Z+V*.61,.009,{{.201,.035},{.178,.121},{.219,.108},{.292,.039}});
			}

			// A stepped engineering sponson and an exposed conduit run either side of the keel.
			const FVector Bank=V*Machinery;
			Body(3,Bank,{{-.482,.023,.027},{-.415,.044,.048},{-.29,.046,.05},{Root+.1,.022,.013}});
			Body(0,Bank+Z*.037,{{-.471,.019,.008},{-.396,.04,.031},{-.309,.038,.028},{Root+.082,.013,.006}});
			for (int J=0; J<4; ++J)
			{
				const FVector Hatch=Bank+X*(-.402+.03*J)+V*.043;
				Block(3,Hatch,{.026,.009,.028});
				Block(J==0?2:1,Hatch+V*.005,{.019,.003,.017});
				Light(W,Hatch+V*.007,{.011,.002,.003});
			}
			Block(1,Bank-X*.482,{.003,.041,.033});
			for (double Q : {-1.,1.})
			{
				Light(G,Bank-X*.484+Z*(Q*.007),{.002,.031,.007});
			}
			Block(1,Bank-X*.357+Z*.065,{.085,.04,.006});
			for (int I=0; I<7; ++I)
			{
				Block(I==0?4:2,Bank-X*(.393-.012*I)+Z*.069,{.005,.037,.005});
			}
			Rod(3,Bank-X*.419+Z*.047-V*.029,Bank-X*.274+Z*.05-V*.025,.009);
			Rod(2,Bank-X*.399+Z*.054-V*.029,Bank-X*.294+Z*.056-V*.025,.004);
			if (Kit!=1)
			{
				const FVector Axis=Z+V*(Kit==0?.4:1.1);
				Plate(0,Bank,Axis,.013,{{-.455,.028},{-.489,.118},{-.451,.112},{-.338,.042}});
				Plate(4,Bank,Axis,.015,{{-.478,.095},{-.481,.104},{-.447,.103},{-.43,.092}});
			}
			const double Chord=Patrol?.062:Guard?.153:.123;
			// Separate structural spar, shoulder plates and contrasting swept leading edge.
			Plate(3,{},V,.043,{{Root-Chord,.044},{Pod-.071,Span},{Pod+.074,Span},{Root+Chord,.043}});
			Plate(0,Z*.021,V,.023,{{Root-Chord*.84,.06},{Pod-.053,Span-.01},
				{Pod+.051,Span-.01},{Root+Chord*.84,.06}});
			Plate(2,Z*.034,V,.007,{{Root-.04,.075},{Pod-.04,Span-.02},
				{Pod-.022,Span-.02},{Root+.016,.075}});
			Plate(4,Z*.033,V,.006,{{Root+Chord*.56,.078},{Pod+.033,Span-.024},
				{Pod+.041,Span-.024},{Root+Chord*.7,.078}});
			if (!Guard && !Patrol)
			{
				Plate(0,-Z*.012,V,.023,{{Root+.018,.043},{Pod+.067,Span},{Pod+.102,Span},{.152,.035}});
				Body(2,V*.079+Z*.041,{{-.392,.016,.011},{Root,.045,.035},{-.061,.021,.014}});
			}
			if (Kit==2)
			{
				// A second leading spar frames a gap between the nacelle and the neck.
				Plate(2,-Z*.008,V,.019,{{.165,.025},{Pod+.09,Span},{Pod+.132,Span},{.228,.035}});
			}
			// Repeated white flight markings along the structural spar.
			for (int J=0; J<=Kit; ++J)
			{
				const double T=.46+.083*J;
				const double Mid=FMath::Lerp(Root,Pod,T);
				const double Out=FMath::Lerp(.06,Span-.01,T);
				Plate(4,Z*.033,V,.004,{{Mid-.004,Out},{Mid+.015,Out+.008},
					{Mid+.035,Out},{Mid+.016,Out+.014}});
			}
			// Twin stern impulse apertures, recessed blue grilles and cap rails.
			const FVector Stern=V*.03-X*.499;
			Block(1,Stern,{.002,.048,.031});
			for (int J=-1; J<=1; ++J) { Light(G,Stern-X*.001+Z*(J*.008),{.002,.039,.004}); }
			Body(0,C,{{-.137,.027,.023},{-.088,.042,.046},{.043,.042,.046},
				{Intake-.048,.031,.031},{Intake,.018,.018}});
			Body(2,C+Z*.036,{{-.121,.013,.004},{-.068,.03,.02},{.035,.023,.018},{.119,.01,.003}});
			// Reinforced grille perimeter and narrow inspection bands.
			for (double Q : {-1.,1.})
			{
				Rod(2,C+FVector(-.089,.041*S,Q*.012),C+FVector(.047,.041*S,Q*.012),.003);
				Block(4,C+X*(.053+.009*Q)+Z*(.05-.002*Q),{.004,.029,.008});
			}
			// Split intake lips, longitudinal cooling channels and segmented tail grille.
			Block(1,C+X*Intake,{.004,.029,.025});
			Light(G,C+X*(Intake+.002),{.002,.021,.011});
			for (double Q : {-1.,1.})
			{
				Body(3,C+Z*(Q*.019),{{.068,.018,.007},{Intake-.028,.026,.011},{Intake+.013,.014,.005}});
				Body(3,C+Z*(Q*.022),{{-.144,.019,.006},{-.115,.033,.014},{-.076,.027,.008}});
				Block(2,C+V*(Q*.013)-X*.024+Z*.054,{.073,.005,.008});
			}
			Block(1,C-X*.024+Z*.055,{.081,.019,.005});
			for (int J=0; J<6; ++J)
			{
				Block(2,C+X*(-.056+.013*J)+Z*.058,{.006,.017,.004});
			}
			Block(1,C+V*.042-X*.022,{.132,.005,.022});
			Light(G,C+V*.045-X*.022,{.121,.002,.01});
			for (int J=0; J<8; ++J) { Block(3,C+V*.046+X*(-.078+.016*J),{.004,.003,.019}); }
			Block(1,C-X*.137,{.003,.047,.029});
			for (int J=-1; J<=1; ++J) { Light(G,C-X*.139+Z*(J*.008),{.003,.036,.004}); }
			Lamps.Emplace((C+V*.044-X*.076+Z*.011)*L,URunningLightsComponent::FormationAmber(),
				ERunningLightMode::Blink,2.f,0.f,.002*L);
			if (Guard)
			{
				const FVector Lance=C-V*.072;
				Body(2,Lance,{{-.052,.019,.018},{.056,.032,.032},{.217,.018,.016}});
				Rod(1,Lance+X*.205,Lance+X*.314,.009);
				Rod(3,Lance+X*.27,Lance+X*.306,.014);
				Light(G,Lance+X*.314,{.003,.012,.012});
			}
			else if (Patrol)
			{
				Rod(2,C+X*.141,C+X*(.26+.04*Kit),.006);
				Light(G,C+X*(.26+.04*Kit),{.009,.014,.014});
			}
			else
			{
				Plate(0,C,Z+V*.65,.016,{{-.105,.019},{-.135,.109},{-.088,.102},{.059,.024}});
				Plate(2,C,Z+V*.65,.018,{{-.117,.076},{-.119,.085},{-.077,.079},{-.057,.068}});
			}
			// Circular bow instruments and two-tier crew windows.
			const FVector Lens=X*.32+V*Beam;
			Rod(3,Lens-V*.012,Lens+V*.006,.024);
			Rod(2,Lens+V*.005,Lens+V*.01,.018);
			CurrentMaterialID()=0;
			CylinderBetween(G,(Lens+V*.009)*L,(Lens+V*.011)*L,.012*L,16);
			Block(1,{.365,S*Beam,0},{.044,.004,.02});
			for (int J=0; J<6; ++J)
			{
				SlonkGlass::PaneAt(L,W,{.348+.006*J,S*(Beam+.002),.006},{.003,.002,.004});
				if (!Patrol) { SlonkGlass::PaneAt(L,W,{.348+.006*J,S*(Beam+.002),-.006},{.003,.002,.004}); }
			}
		}
	}
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAndorianHullsTest,"Slonk.Vessel.AndorianHulls",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAndorianHullsTest::RunTest(const FString&)
{
	for (const auto Class : {EStarshipClass::AndorianEscort,EStarshipClass::AndorianCruiser,EStarshipClass::AndorianPatrol})
	{
		TestTrue(TEXT("Dedicated Andorian class"),SlonkDesign::IsAndorian(Class) && SlonkDesign::UsesPlating(Class)
			&& !SlonkDesign::IsFleetClass(Class) && !SlonkDesign::IsOrion(Class));
		const float L=Class==EStarshipClass::AndorianEscort?15400.f:Class==EStarshipClass::AndorianPatrol?9200.f:32400.f;
		double Previous=0.;
		for (int Seed : {51,51,52,53,54,55,56,57,58,59,-1})
		{
			const FString Key=FString::Printf(TEXT("%s %d"),SlonkDesign::ClassName(Class),Seed);
			auto* H=NewObject<UDynamicMesh>();
			auto* G=NewObject<UDynamicMesh>();
			auto* W=NewObject<UDynamicMesh>();
			TArray<FRunningLight> Lights;
			SlonkDesign::BuildAndorian(Class,Seed,L,H,G,W,Lights);
			TestEqual(Key+TEXT(" navigation lights"),Lights.Num(),2);
			FBox Bounds(ForceInit),Impulse(ForceInit),IntakeLights(ForceInit);
			for (auto* Part : {H,G,W})
			{
				const auto& Mesh=Part->GetMeshRef();
				int Mask=0,Bad=0;
				for (int T : Mesh.TriangleIndicesItr())
				{
					const int Slot=Mesh.Attributes()->GetMaterialID()->GetValue(T);
					if (!(Mesh.GetTriArea(T)>.001) || Slot<0 || Slot>4) { ++Bad; }
					else { Mask|=1<<Slot; }
				}
				TestEqual(Key+TEXT(" invalid triangles"),Bad,0);
				TestEqual(Key+TEXT(" material coverage"),Mask,Part==H?31:1);
				for (int V : Mesh.VertexIndicesItr())
				{
					const FVector P=Mesh.GetVertex(V)/L;
					Bounds+=P;
					if (Part==G && P.X<-.48 && FMath::Abs(P.Y)>.045) { Impulse+=P; }
					if (Part==G && Bounds.Max.Y-FMath::Abs(P.Y)<.085) { IntakeLights+=P; }
				}
			}
			TestTrue(Key+TEXT(" length"),FMath::Abs(Bounds.GetSize().X-1.)<.003);
			TestTrue(Key+TEXT(" symmetry"),FMath::Abs(Bounds.Min.Y+Bounds.Max.Y)<.00002);
			if (Previous>0.) { TestEqual(Key+TEXT(" seed and span"),FMath::IsNearlyEqual(Previous,Bounds.Max.Y,.000001),Seed==51); }
			TestTrue(Key+TEXT(" paired outboard impulse banks"),Impulse.IsValid &&
				Impulse.Min.Y<-.075 && Impulse.Max.Y>.075);
			const double IntakeLengths[]={.139,.18,.226};
			TestTrue(Key+TEXT(" nacelle intake to exhaust span"),IntakeLights.IsValid &&
				IntakeLights.GetSize().X>IntakeLengths[uint32(Seed)%3]+.139);
			Previous=Bounds.Max.Y;
		}
	}
	return true;
}
#endif
