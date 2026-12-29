#include "VesselDesign.h"
#include "MeshPrims.h"
#include "DynamicMesh/DynamicMeshAttributeSet.h"

namespace SlonkDesign
{
	using namespace SlonkMesh;

	void BuildVulcan(EStarshipClass Class,int32 Seed,float L,UDynamicMesh* H,
		UDynamicMesh* G,UDynamicMesh* W,TArray<FRunningLight>& Lamps)
	{
		TGuardValue<int32> Restore(CurrentMaterialID(),0);
		const bool Survey=Class==EStarshipClass::VulcanSurvey;
		const int Kit=uint32(Seed)%3;
		const double R=(Survey?.207:.241)+.013*Kit+FRandomStream(Seed).FRandRange(-.004f,.004f);
		const double Axis=Survey?-.089:-.154;
		const FVector X=FVector::ForwardVector,Y=FVector::RightVector,Z=FVector::UpVector;
		// UE 5.8 can drop the selected slot when revolving a profile.
		// As in the Romulan generator, stamp only the newly appended faces.
		auto Turn=[](UDynamicMesh* Target,int Slot,FVector Center,TArray<FVector2D> Profile,
			int Steps,float Height,float Width)
		{
			CurrentMaterialID()=Slot;
			const int First=Target->GetMeshRef().MaxTriangleID();
			RevolveX(Target,Center,MoveTemp(Profile),Steps,Height,Width);
			auto& Mesh=Target->GetMeshRef();
			Mesh.EnableAttributes();
			Mesh.Attributes()->EnableMaterialID();
			for (int T=First; T<Mesh.MaxTriangleID(); ++T)
			{
				Mesh.Attributes()->GetMaterialID()->SetValue(T,Slot);
			}
		};
		auto Lathe=[&](int Slot,FVector C,std::initializer_list<FVector2D> Profile,float Height,float Width)
		{
			Turn(H,Slot,C*L,Scaled(Profile,L,L),36,Height,Width);
		};
		auto Lamp=[&](UDynamicMesh* Mesh,FVector C,FVector Size)
		{
			CurrentMaterialID()=0;
			Box(Mesh,C*L,Size*L);
		};

		// The annulus is a closed radial profile. Both lips project past the
		// luminous liner so the channel stays recessed from either direction.
		auto Ring=[&](double Center,double Radius,double HalfLength,double Wall,int Divisions)
		{
			const FVector C=X*Center;
			auto Band=[&](UDynamicMesh* Mesh,int Slot,std::initializer_list<FVector2D> Section)
			{
				TArray<FVector2D> P;
				for (const FVector2D& Point : Section)
				{
					P.Emplace((Radius+Wall*Point.X)*L,HalfLength*Point.Y*L);
				}
				Turn(Mesh,Slot,C*L,MoveTemp(P),96,1.f,1.f);
			};
			Band(H,0,{{-.63,-1},{.14,-1},{.94,-.52},{1,.24},{.34,1},{-.65,1},{-.84,.7},{-.84,-.7}});
			Band(H,1,{{-.85,-.73},{-.69,-.68},{-.69,.68},{-.85,.73},{-.95,.57},{-.95,-.57}});
			Band(G,0,{{-.92,-.38},{-.92,.38},{-1,.33},{-1,-.33}});
			Band(H,3,{{.91,-.47},{1.035,-.41},{1.035,.19},{.94,.21}});
			for (double S : {-1.,1.})
			{
				Band(H,2,{{-.6,S*.96},{.12,S*.96},{.05,S*1.048},{-.5,S*1.048}});
				Band(G,0,{{-.37,S*1.04},{-.12,S*1.04},{-.12,S*1.061},{-.37,S*1.061}});
			}
			// Index all radial details from the same frame as the ring.
			for (int I=0; I<Divisions; ++I)
			{
				const double A=2.*PI*I/Divisions;
				const FVector Out=Y*FMath::Cos(A)+Z*FMath::Sin(A);
				const FRotator Rot=FRotationMatrix::MakeFromXY(X,Out).Rotator();
				CurrentMaterialID()=I%4==0?2:0;
				Box(H,(C+Out*(Radius+Wall)-X*(.102*HalfLength))*L,
					FVector(HalfLength*1.04,Wall*.201,Radius*.046)*L,Rot);
				CurrentMaterialID()=3;
				Box(H,(C+Out*(Radius-.961*Wall))*L,FVector(HalfLength*.962,Wall*.18,.005)*L,Rot);
			}
		};
		const double Depth=Survey?.046:.063;
		if (Kit==1)
		{
			Ring(Axis-.074,R*.88,Depth*.68,.016,24);
			Ring(Axis+.058,R,Depth*.89,.021,32);
		}
		else
		{
			Ring(Axis,R,Depth,.023,32);
			if (Kit==2) { Ring(Axis+.018,R*.721,Depth*.61,.014,24); }
		}

		// A continuous tapered keel carries the command hull and aft vanes.
		Lathe(3,{},{{0,-.5},{.014,-.493},{.038,-.397},{.053,-.303},{.042,-.192},
			{.024,.066},{.036,.224},{.028,.355},{0,.438}},.89,1.04);
		const double Width=Survey?.92:1.38;
		Lathe(0,{},{{0,.036},{.034,.105},{.062,.183},{.078,.266},{.075,.327},
			{.056,.402},{.029,.469},{.008,.498},{0,.5}},.68,Width);
		Lathe(2,Z*.039,{{0,.124},{.032,.21},{.044,.284},{.039,.342},{.017,.399},{0,.429}},.59,Width);
		Lathe(1,Z*.061,{{0,.22},{.024,.264},{.033,.314},{.027,.348},{0,.38}},.39,1.14);
		Lathe(0,Z*.069,{{0,.204},{.035,.266},{.04,.308},{.03,.354},{0,.388}},.37,1.1);
		Lathe(4,Z*.081,{{0,.258},{.013,.293},{.007,.328},{0,.345}},.35,1.);
		Lathe(0,-Z*.026,{{0,-.49},{.032,-.417},{.067,-.331},{.057,-.247},{0,-.103}},.52,Survey?.66:1.32);
		for (double S : {-1.,1.})
		{
			const FVector V=Y*S;
			for (int J=0; J<10; ++J)
			{
				const double A=.265+J*.01;
				const double Wd=A<.314?.024+(A-.264)*.18:.033-(A-.314)*.18;
				Lamp(W,{A,S*Wd*1.13,.061},{.005,.003,.004});
			}
			const FVector Rail=V*(Width*.071);
			Lathe(3,Rail,{{0,.18},{.011,.244},{.015,.303},{.011,.357},{0,.413}},1.24,.87);
			for (int J=0; J<9; ++J) { Lamp(W,Rail+V*.013+X*(.261+.01*J),{.005,.003,.004}); }

			// Each support spans the two possible ring stations, including
			// the smaller aft radius of the tandem layout.
			const FVector Radial=Survey?Z*S:(V*.77+Z*.638).GetSafeNormal();
			const double Shoulder=Kit==1?.08:Depth*.65;
			CurrentMaterialID()=0;
			Extrude(H,X*Axis*L,X,Radial,Scaled({{-.159,.018},{-Shoulder-.01,R*.86},{-Shoulder,R*(Kit==1?.87:1.)},
				{Shoulder,R},{Shoulder+.003,R*.92},{.02,R*.63},{.007,R*.35},{.109,.017}},L,L),.022*L);
			CurrentMaterialID()=2;
			Extrude(H,X*Axis*L,X,Radial,Scaled({{-.116,.039},{-Shoulder+.004,R*.836},
				{-Shoulder+.016,R*.841},{-.081,.045}},L,L),.024*L);
			if (!Survey)
			{
				const FVector Lower=V*.6-Z*.8;
				CurrentMaterialID()=3;
				Extrude(H,X*Axis*L,X,Lower,Scaled({{-.079,.017},{-.025,R},{Shoulder,R},{.04,.021}},L,L),.016*L);
			}
			const FVector Tail=V*(Survey?.037:.073)-Z*.024;
			Lathe(0,Tail,{{0,-.457},{.019,-.436},{.026,-.347},{.018,-.268},{0,-.208}},.82,1.);
			Lamp(G,Tail-X*.441,{.006,.028,.014});
			Lamps.Emplace((X*(Axis+(Kit==1?.058:0.))+V*(R+(Kit==1?.023:.025)))*L,
				URunningLightsComponent::FormationAmber(),ERunningLightMode::Blink,2.6f,0.f,.0016*L);
		}
	}
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVulcanHullsTest,"Slonk.Vessel.VulcanHulls",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVulcanHullsTest::RunTest(const FString&)
{
	for (auto Class : {EStarshipClass::VulcanSurvey,EStarshipClass::VulcanCruiser})
	{
		TestTrue(TEXT("Vulcan plating"),SlonkDesign::IsVulcan(Class) && SlonkDesign::UsesPlating(Class)
			&& !SlonkDesign::IsFleetClass(Class) && !SlonkDesign::IsAndorian(Class));
		const float L=Class==EStarshipClass::VulcanSurvey?18600.f:35200.f;
		double Previous=0.;
		for (int Seed : {60,60,61,62,63,64,65,-1})
		{
			const FString Key=FString::Printf(TEXT("%s %d"),SlonkDesign::ClassName(Class),Seed);
			auto* H=NewObject<UDynamicMesh>();
			auto* G=NewObject<UDynamicMesh>();
			auto* W=NewObject<UDynamicMesh>();
			TArray<FRunningLight> Lamps;
			SlonkDesign::BuildVulcan(Class,Seed,L,H,G,W,Lamps);
			TestEqual(Key+TEXT(" lights"),Lamps.Num(),2);
			FBox Bounds(ForceInit);
			int RingVertices=0;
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
					if (Part==G && P.Y*P.Y+P.Z*P.Z>.12*.12) { ++RingVertices; }
				}
			}
			TestTrue(Key+TEXT(" ring lighting"),RingVertices>1000);
			TestTrue(Key+TEXT(" single or double"),(RingVertices>1800)==(uint32(Seed)%3!=0));
			TestTrue(Key+TEXT(" length"),FMath::Abs(Bounds.GetSize().X-1.)<.002);
			TestTrue(Key+TEXT(" concentric outline"),FMath::Abs(Bounds.GetSize().Y-Bounds.GetSize().Z)<.001);
			if (Seed==60 && Previous>0.) { TestEqual(Key+TEXT(" repeatable span"),Bounds.Max.Y,Previous); }
			Previous=Bounds.Max.Y;
		}
	}
	return true;
}
#endif
