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

		// The survey spine passes through the drive. On the cruiser the load
		// path instead runs around the aperture through an elliptical collar.
		auto Plate=[&](int Slot,FVector Center,FVector V,double Thickness,std::initializer_list<FVector2D> P)
		{
			CurrentMaterialID()=Slot;
			Extrude(H,Center*L,X,V,Scaled(P,L,L),Thickness*L);
		};
		auto Hub=[&](int Slot,FVector A,FVector B,double Radius)
		{
			CurrentMaterialID()=Slot;
			CylinderBetween(H,A*L,B*L,Radius*L,28);
		};
		const double Belt=R+.054;
		if (Survey)
		{
			Lathe(3,{},{{0,-.5},{.012,-.494},{.031,-.417},{.037,-.31},{.024,-.156},
				{.017,.038},{.026,.216},{0,.44}},.91,1.);
			Lathe(0,{},{{0,-.013},{.026,.096},{.048,.208},{.053,.291},{.042,.368},
				{.016,.461},{.005,.497},{0,.5}},.73,1.02);
			Lathe(2,Z*.028,{{0,.094},{.026,.208},{.033,.279},{.028,.343},{0,.436}},.42,1.);
			Lathe(0,-Z*.012,{{0,-.494},{.029,-.445},{.048,-.346},{.036,-.269},{0,-.163}},.69,1.17);
			Lathe(2,Z*.028,{{0,-.441},{.024,-.366},{.02,-.293},{0,-.192}},.48,1.02);
			// Paired swept blades narrow at mid-span and flare into each rim.
			for (double S : {-1.,1.})
			{
				const FVector V=Z*S;
				auto Blade=[&](double Center,double Reach,double Half)
				{
					const FVector Base=X*Center;
					Plate(0,Base,V,.016,{{-.162,.011},{-.108,Reach*.36},{-.057,Reach*.78},
						{-Half,Reach},{Half,Reach},{.009,Reach*.8},{-.015,Reach*.57},
						{-.028,Reach*.36},{.014,.012}});
					Plate(2,Base,V,.018,{{-.132,.024},{-.087,Reach*.42},{-.041,Reach*.79},
						{-.011,Reach*.951},{-.032,Reach*.69},{-.079,Reach*.285},{-.099,.024}});
				};
				if (Kit==1)
				{
					Blade(Axis-.074,R*.88,.018);
					Blade(Axis+.058,R,.026);
				}
				else { Blade(Axis,R,.026); }
			}
		}
		else
		{
			// Scale local X independently so the outer structure meets the bow
			// and stern at the same stations on all three ring sizes.
			auto Collar=[&](int Slot,std::initializer_list<FVector2D> Section)
			{
				TArray<FVector2D> Profile;
				for (auto P : Section) { Profile.Emplace((Belt+P.X)*L,P.Y*L); }
				const int First=H->GetMeshRef().MaxTriangleID();
				CurrentMaterialID()=Slot;
				RevolveZ(H,X*(Axis*L),MoveTemp(Profile),96,FVector(.303/Belt,1,1));
				auto& M=H->GetMeshRef();
				for (int T=First; T<M.MaxTriangleID(); ++T) { M.Attributes()->GetMaterialID()->SetValue(T,Slot); }
			};
			Collar(0,{{-.027,-.009},{-.016,-.026},{.008,-.031},{.026,-.016},{.033,0},
				{.023,.019},{.005,.031},{-.017,.023},{-.027,.009}});
			Collar(3,{{.029,-.007},{.034,-.006},{.034,.006},{.029,.007}});
			Collar(2,{{-.014,.022},{-.009,.03},{.006,.033},{.014,.023}});
			Collar(4,{{-.028,-.003},{-.026,-.004},{-.026,.004},{-.028,.003}});
			Lathe(0,{},{{0,.078},{.052,.131},{.107,.178},{.139,.245},{.135,.305},
				{.097,.381},{.041,.462},{.009,.497},{0,.5}},.39,1.);
			Lathe(3,-Z*.028,{{0,.12},{.06,.194},{.084,.258},{.069,.344},{0,.462}},.47,1.);
			Lathe(2,Z*.035,{{0,.139},{.068,.212},{.094,.268},{.081,.323},{.027,.418},{0,.469}},.28,1.);
			Lathe(0,Z*.051,{{0,.173},{.045,.236},{.055,.306},{.024,.387},{0,.432}},.35,1.13);
			Lathe(3,{},{{0,-.5},{.052,-.492},{.116,-.446},{.072,-.408},{0,-.377}},.37,1.);
			Lathe(2,Z*.031,{{0,-.481},{.043,-.453},{.038,-.422},{0,-.395}},.36,1.);
		}

		const double Deck=Survey?.041:.069;
		const double Width=Survey?.76:1.26;
		Lathe(1,Z*Deck,{{0,.216},{.024,.26},{.033,.314},{.027,.348},{0,.38}},.35,Width);
		Lathe(0,Z*(Deck+.009),{{0,.205},{.035,.266},{.04,.308},{.03,.354},{0,.388}},.32,Width);
		Lathe(4,Z*(Deck+.019),{{0,.258},{.013,.293},{.007,.328},{0,.345}},.35,Width);
		for (double S : {-1.,1.})
		{
			const FVector V=Y*S;
			for (int J=0; J<10; ++J)
			{
				const double A=.265+J*.01;
				const double Wd=A<.314?.024+(A-.26)/6.:.033-(A-.314)*.18;
				Lamp(W,{A,S*Wd*Width,Deck},{.005,.003,.004});
			}
			const FVector Rail=V*(Survey?.046:.129);
			Lathe(3,Rail,{{0,.173},{.011,.228},{.015,.274},{.012,.319},{0,.38}},1.25,.9);
			for (int J=0; J<10; ++J)
			{
				Lamp(W,Rail+V*.013+X*(.238+.008*J),{.005,.003,.004});
			}
			if (Survey)
			{
				Lathe(2,Rail+Z*.011,{{0,.187},{.009,.243},{.01,.299},{0,.354}},.72,1.);
				const FVector Tail=V*.046-Z*.013;
				Lathe(0,Tail,{{0,-.475},{.017,-.453},{.023,-.347},{.017,-.285},{0,-.209}},.92,1.);
				Hub(1,Tail-X*.469,Tail-X*.447,.016);
				Lamp(G,Tail-X*.47,{.003,.023,.011});
				for (int J=0; J<6; ++J)
				{
					Hub(J==0?4:3,Tail-X*(.42-.017*J),Tail-X*(.414-.017*J),.023);
				}
			}
			else
			{
				// Lateral bearings connect each drive, including the inner
				// concentric ring, to the outer hull without crossing the aperture.
				const FVector C=X*Axis;
				auto Bearing=[&](double At,double Rad)
				{
					Hub(3,X*At+V*Rad,X*At+V*Belt,.022);
					Hub(2,X*At+V*(Rad+.013),X*At+V*(Rad+.024),.027);
				};
				Bearing(Axis+(Kit==1?.058:0.),R);
				if (Kit==1) { Bearing(Axis-.074,R*.88); }
				if (Kit==2) { Bearing(Axis+.018,R*.721); }
				Hub(3,C+V*(Belt+.011),C+V*(Belt+.036),.034);
				Hub(2,C+V*(Belt+.035),C+V*(Belt+.04),.026);
				Hub(1,C+V*(Belt+.039),C+V*(Belt+.042),.016);
				const FVector Tail=V*.075;
				Lathe(0,Tail,{{0,-.498},{.026,-.48},{.043,-.443},{.026,-.405},{0,-.381}},.91,1.);
				Hub(1,Tail-X*.497,Tail-X*.478,.021);
				Lamp(G,Tail-X*.498,{.002,.033,.012});
				Plate(0,Z*.009,V,.029,{{.032,.176},{.113,.072},{.208,.058},{.275,.117},{.16,.141}});
				Plate(2,Z*.023,V,.009,{{.055,.164},{.137,.118},{.221,.116},{.149,.134}});
				for (int J=0; J<12; ++J)
				{
					const double A=(.21+.041*J)*PI;
					const FVector P=C+X*(.337*FMath::Cos(A))+V*((Belt+.034)*FMath::Sin(A));
					Lamp(W,P,{.005,.005,.003});
				}
			}
			const FVector Nav=Survey ? X*(Axis+(Kit==1?.058:0.))+V*(R+(Kit==1?.023:.025))
				: X*Axis+V*(Belt+.042);
			Lamps.Emplace(Nav*L,URunningLightsComponent::FormationAmber(),ERunningLightMode::Blink,2.6f,0.f,.0016*L);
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
			bool Spine=false;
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
					if (Part==H && P.X>-.315 && P.X<.04 && P.Y*P.Y+P.Z*P.Z<.01) { Spine=true; }
					if (Part==G && P.Y*P.Y+P.Z*P.Z>.12*.12) { ++RingVertices; }
				}
			}
			TestTrue(Key+TEXT(" ring lighting"),RingVertices>1000);
			TestTrue(Key+TEXT(" single or double"),(RingVertices>1800)==(uint32(Seed)%3!=0));
			TestTrue(Key+TEXT(" length"),FMath::Abs(Bounds.GetSize().X-1.)<.002);
			const bool IsSurvey=Class==EStarshipClass::VulcanSurvey;
			TestEqual(Key+TEXT(" central spine"),Spine,IsSurvey);
			const double ExtraBeam=Bounds.GetSize().Y-Bounds.GetSize().Z;
			TestTrue(Key+TEXT(" drive clearance"),IsSurvey?FMath::Abs(ExtraBeam)<.001:ExtraBeam>.13);
			if (Seed==60 && Previous>0.) { TestEqual(Key+TEXT(" repeatable span"),Bounds.Max.Y,Previous); }
			Previous=Bounds.Max.Y;
		}
	}
	return true;
}
#endif
