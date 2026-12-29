#include "VesselDesign.h"
#include "MeshPrims.h"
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
		const double Beam=Guard?.099:Patrol?.056:.082;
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
		Body(2,Z*.074,{{.241,.026,.009},{.31,Beam*.62,.018},{.368,Beam*.58,.016},{.413,.017,.004}});
		Block(1,{.362,0,.089},{.044,Beam*.87,.012});
		Body(0,Z*.096,{{.293,.013,.004},{.343,Beam*.52,.011},{.389,Beam*.43,.003}});
		for (int J=-3; J<=3; ++J) { Light(W,{.384,J*Beam*.106,.089},{.003,Beam*.069,.004}); }
		for (int J=0; J<6; ++J)
		{
			const double A=Root+.044+.032*J;
			const double Top=FMath::Lerp(.088,.058,(A-Root)/(.067-Root));
			Block(J==0?4:2,{A,0,Top-.006},{.013,.05,.016});
		}
		if (Patrol)
		{
			// Slotted dorsal scanner on a raked support.
			const double Height=.131+.028*Kit;
			Plate(3,{},Z,.021,{{-.226,.062},{-.245,Height},{-.201,Height},{-.117,.057}});
			Body(2,Z*Height,{{-.31,.018,.008},{-.246,.036,.023},{-.162,.029,.019},{-.107,.014,.005}});
			Light(G,{-.107,0,Height},{.003,.021,.006});
		}
		else
		{
			Plate(0,{},Z,.019,{{-.429,.026},{-.474,.091+.016*Kit},{-.402,.095+.016*Kit},{-.236,.042}});
		}
		for (double S : {-1.,1.})
		{
			const FVector V=Y*S;
			const FVector C=X*Pod+V*Span;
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
			// Twin stern impulse apertures, recessed blue grilles and cap rails.
			const FVector Stern=V*.03-X*.499;
			Block(1,Stern,{.002,.048,.031});
			for (int J=-1; J<=1; ++J) { Light(G,Stern-X*.001+Z*(J*.008),{.002,.039,.004}); }
			Body(0,C,{{-.137,.027,.023},{-.088,.042,.046},{.043,.042,.046},
				{.113,.026,.029},{.163,.011,.013}});
			Body(2,C+Z*.036,{{-.121,.013,.004},{-.068,.03,.02},{.035,.023,.018},{.119,.01,.003}});
			Block(1,C+V*.042-X*.022,{.132,.005,.022});
			Light(G,C+V*.045-X*.022,{.121,.002,.01});
			for (int J=0; J<8; ++J) { Block(3,C+V*.046+X*(-.078+.016*J),{.004,.003,.019}); }
			Light(G,C-X*.137,{.002,.038,.019});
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
			for (int J=0; J<6; ++J)
			{
				Light(W,{.348+.006*J,S*Beam,.006},{.003,.002,.004});
				if (!Patrol) { Light(W,{.348+.006*J,S*Beam,-.006},{.003,.002,.004}); }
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
			FBox Bounds(ForceInit);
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
				for (int V : Mesh.VertexIndicesItr()) { Bounds+=Mesh.GetVertex(V); }
			}
			TestTrue(Key+TEXT(" length"),FMath::Abs(Bounds.GetSize().X-L)<.003*L);
			TestTrue(Key+TEXT(" symmetry"),FMath::Abs(Bounds.Min.Y+Bounds.Max.Y)<.2);
			if (Previous>0.) { TestEqual(Key+TEXT(" seed and span"),FMath::IsNearlyEqual(Previous,Bounds.Max.Y,.01),Seed==51); }
			Previous=Bounds.Max.Y;
		}
	}
	return true;
}
#endif
