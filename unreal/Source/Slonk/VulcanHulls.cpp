#include "VesselDesign.h"
#include "MeshPrims.h"
#include "CabinGlass.h"
#include "DynamicMesh/DynamicMeshAttributeSet.h"

namespace SlonkDesign
{
	using namespace SlonkMesh;

	FTransform VulcanLaunchPose(float Length,float Phase)
	{
		const double T=FMath::Clamp(double(Phase),0.,1.);
		const double Lift=FMath::SmoothStep(.15,.315,FMath::Min(T,1.-T));
		const double U=FMath::SmoothStep(.29,.71,T);
		const double A=2.*PI*U;
		const double S=FMath::Sin(A),C=FMath::Cos(A);
		const FVector P(-.442+.623*S,-.346*(1.-C),.059+.187*Lift+.045*(1.-C));
		const double Yaw=FMath::RadiansToDegrees(FMath::Atan2(-.346*S,.623*C));
		const double Bank=FMath::Square(FMath::Sin(PI*U));
		return FTransform(FRotator(4.*S,Yaw,-22.*Bank),P*Length);
	}

	void BuildVulcan(EStarshipClass Class,int32 Seed,float L,UDynamicMesh* H,
		UDynamicMesh* G,UDynamicMesh* W,TArray<FRunningLight>& Lamps,UDynamicMesh* Rotor,UDynamicMesh* Liner)
	{
		TGuardValue<int32> Restore(CurrentMaterialID(),0);
		const bool Survey=Class==EStarshipClass::VulcanSurvey;
		const int Kit=uint32(Seed)%3;
		const double Variation=FRandomStream(Seed).FRandRange(-.004f,.004f);
		const double R=(Survey?.207+.013*Kit:.182+.006*Kit)+Variation;
		// A combined mesh is still available to callers making static previews.
		UDynamicMesh* Drive=(!Survey && Rotor && Liner)?Rotor:H;
		UDynamicMesh* Emission=Drive==H?G:Liner;
		const double Axis=Survey?-.089:VulcanPivotX;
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
			Band(Drive,0,{{-.63,-1},{.14,-1},{.94,-.52},{1,.24},{.34,1},{-.65,1},{-.84,.7},{-.84,-.7}});
			Band(Drive,1,{{-.85,-.73},{-.69,-.68},{-.69,.68},{-.85,.73},{-.95,.57},{-.95,-.57}});
			Band(Emission,0,{{-.92,-.38},{-.92,.38},{-1,.33},{-1,-.33}});
			Band(Drive,3,{{.91,-.47},{1.035,-.41},{1.035,.19},{.94,.21}});
			for (double S : {-1.,1.})
			{
				Band(Drive,2,{{-.6,S*.96},{.12,S*.96},{.05,S*1.048},{-.5,S*1.048}});
				Band(Emission,0,{{-.37,S*1.04},{-.12,S*1.04},{-.12,S*1.061},{-.37,S*1.061}});
			}
			// Index all radial details from the same frame as the ring.
			for (int I=0; I<Divisions; ++I)
			{
				const double A=2.*PI*I/Divisions;
				const FVector Out=Y*FMath::Cos(A)+Z*FMath::Sin(A);
				const FRotator Rot=FRotationMatrix::MakeFromXY(X,Out).Rotator();
				CurrentMaterialID()=I%4==0?2:0;
				Box(Drive,(C+Out*(Radius+Wall)-X*(.102*HalfLength))*L,
					FVector(HalfLength*1.04,Wall*.201,Radius*.046)*L,Rot);
				CurrentMaterialID()=3;
				Box(Drive,(C+Out*(Radius-.961*Wall))*L,FVector(HalfLength*.962,Wall*.18,.005)*L,Rot);
			}
		};
		if (Class==EStarshipClass::VulcanLaunch)
		{
			// The independent craft and the cruiser attachment share this local origin.
			Lathe(0,{},{{0,-.5},{.063,-.483},{.09,-.39},{.092,-.217},{.128,-.04},
				{.174,.127},{.163,.246},{.101,.382},{.032,.478},{0,.5}},.666,1.);
			Lathe(3,-Z*.054,{{0,-.422},{.065,-.29},{.125,.06},{.097,.27},{0,.45}},.54,1.);
			Lathe(2,Z*.078,{{0,-.114},{.089,.032},{.137,.17},{.102,.291},{0,.416}},.44,1.);
			Lathe(1,Z*.115,{{0,.01},{.084,.12},{.095,.203},{.067,.285},{0,.345}},.56,1.1);
			Lathe(4,Z*.157,{{0,.072},{.032,.152},{.019,.227},{0,.253}},.37,1.);
			// The miniaturized annulus uses the same copper lips as the parent.
			Ring(-.245,.248,.052,.028,16);
			for (double S : {-1.,1.})
			{
				const FVector V=Y*S;
				CurrentMaterialID()=0;
				Extrude(H,{},X,V,Scaled({{-.376,.055},{-.265,.246},{-.21,.246},
					{-.147,.159},{.026,.091}},L,L),L*.037);
				CurrentMaterialID()=2;
				Extrude(H,Z*(.018*L),X,V,Scaled({{-.315,.085},{-.25,.225},
					{-.234,.225},{-.25,.094}},L,L),L*.009);
				const FVector Side=V*.148;
				Lathe(3,Side,{{0,-.04},{.027,.055},{.033,.152},{.027,.235},{0,.332}},1.13,1.);
				for (int J=0; J<6; ++J)
				{
					SlonkGlass::PaneAt(L,W,Side+V*.032+X*(.08+J*.024),{.014,.006,.011});
				}
				Lathe(2,Side+Z*.023,{{0,.002},{.021,.107},{.019,.215},{0,.29}},.6,1.);
				CurrentMaterialID()=2;
				CylinderBetween(H,(X*.177+Z*.11)*L,(X*.177+Z*.16+V*.021)*L,.006*L,10);
				Lamps.Emplace((-X*.245+V*.28)*L,URunningLightsComponent::FormationAmber(),
					ERunningLightMode::Blink,2.1f,0.f,.005*L);
			}
			Lathe(1,{},{{0,-.499},{.054,-.497},{.07,-.475},{0,-.46}},.66,1.);
			Lamp(G,-X*.499,{.003,.079,.023});
			return;
		}

		const double Depth=Survey?.046:.044;
		if (Kit==1)
		{
			Ring(Axis-(Survey?.074:.052),R*.88,Depth*.68,.016,24);
			Ring(Axis+(Survey?.058:.046),R,Depth*.89,.021,32);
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
		const double Belt=.295+.013*Kit+Variation;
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
			Lathe(3,{},{{0,-.5},{.052,-.492},{.116,-.446},{.072,-.408},{0,-.396}},.19,1.);

		}

		if (!Survey)
		{
			// Open-topped well. Its floor sits below the paired side coamings.
			const FVector DeckCenter(-.442,0,.023);
			CurrentMaterialID()=1;
			Box(H,DeckCenter*L,FVector(.096,.072,.01)*L);
			for (double S : {-1.,1.})
			{
				const FVector Wall=Y*(S*.044);
				Lathe(0,Wall+Z*.024,{{0,-.499},{.015,-.482},{.018,-.443},
					{.014,-.407},{0,-.386}},2.13,1.);
				Lathe(2,Wall+Z*.054,{{0,-.483},{.009,-.463},{.011,-.439},
					{.008,-.414},{0,-.402}},1.,1.);
				for (int I=0; I<5; ++I)
				{
					SlonkGlass::PaneAt(L,W,{-.471+.014*I,S*.034,.052},{.008,.003,.003},{},false,Y*-S);   // (over the deck between the walls)
				}
				CurrentMaterialID()=3;
				Box(H,FVector(-.432,S*.011,.036)*L,FVector(.029,.007,.017)*L);
				CurrentMaterialID()=4;
				Box(H,FVector(-.432,S*.011,.045)*L,FVector(.024,.006,.002)*L);
				Lamp(G,{-.443,S*.024,.029},{.067,.002,.002});
			}
			for (int I=0; I<8; ++I)
			{
				CurrentMaterialID()=3;
				Box(H,FVector(-.478+.01*I,0,.028)*L,FVector(.003,.042,.002)*L);
			}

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
				if (J%4!=3) { SlonkGlass::PaneAt(L,W,{A,S*Wd*Width,Deck},{.004,.003,.0027}); }
			}
			// Paired copper cartouches with a central glyph and two smaller
			// strokes on the raised command deck.
			const FVector Mark=X*.302+V*(Width*.022)+Z*(Deck+.018);
			Hub(3,Mark-Z*.005,Mark+Z*.002,.009);
			Hub(4,Mark+Z*.001,Mark+Z*.0026,.006);
			Hub(1,Mark+Z*.0025,Mark+Z*.003,.003);
			for (int I=1; I<=2; ++I)
			{
				const FVector Dot=Mark-X*(.007+.008*I)-Z*(.001*I);
				Hub(2,Dot-Z*.005,Dot+Z*.003,.003);
			}
			const FVector Rail=V*(Survey?.046:.129);
			Lathe(3,Rail,{{0,.173},{.011,.228},{.015,.274},{.012,.319},{0,.38}},1.25,.9);
			for (int J=0; J<10; ++J)
			{
				if (J!=4 && J!=5) { SlonkGlass::PaneAt(L,W,Rail+V*.013+X*(.238+.008*J),{.0038,.003,.0024}); }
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
				// The yoke turns with both rings. Only the coaxial spindle
				// enters the fixed bearing, so the tandem pair cannot shear.
				const double Joint=R+.026;
				auto Shaft=[&](int Slot,FVector A,FVector B,double Radius)
				{
					CurrentMaterialID()=Slot;
					CylinderBetween(Drive,A*L,B*L,Radius*L,24);
				};
				const FVector Pin=C+V*Joint;
				Shaft(3,Pin-V*.01,C+V*(Belt-.048),.017);
				Hub(2,C+V*(Belt-.056),C+V*Belt,.024);
				Hub(1,C+V*(Belt-.058),C+V*(Belt-.052),.026);
				if (Kit==1)
				{
					Shaft(2,Pin-X*.064,Pin+X*.058,.017);
					Shaft(3,C-X*.052+V*(R*.88),Pin-X*.052,.016);
					Shaft(3,C+X*.046+V*R,Pin+X*.046,.016);
				}
				else
				{
					Shaft(2,C+V*R,Pin,.021);
					if (Kit==2) { Shaft(3,C+X*.018+V*(R*.721),Pin,.013); }
				}
				Hub(3,C+V*(Belt+.011),C+V*(Belt+.036),.034);
				Hub(2,C+V*(Belt+.035),C+V*(Belt+.04),.026);
				Hub(1,C+V*(Belt+.039),C+V*(Belt+.042),.016);
				// Recessed radiator cassettes above the twin impulse pods.
				for (int J=0; J<6; ++J)
				{
					const FVector Slot(-.461+.007*J,S*.075,.036);
					CurrentMaterialID()=J==0?2:1;
					Box(H,Slot*L,FVector(.004,.027,.008)*L);
				}
				for (int J=0; J<24; ++J)
				{
					const double A=PI*(J+.5)/24.;
					const FVector Radial=X*FMath::Cos(A)+V*FMath::Sin(A);
					const FVector Center=C+FVector(.303*Radial.X,Belt*Radial.Y,.029);
					CurrentMaterialID()=J%6==0?4:3;
					Box(H,Center*L,FVector(.024,.002,.008)*L,FRotationMatrix::MakeFromX(Radial).Rotator());
				}
				const FVector Tail=V*.075;
				Lathe(0,Tail,{{0,-.498},{.026,-.48},{.043,-.443},{.026,-.405},{0,-.395}},.91,1.);
				Hub(1,Tail-X*.497,Tail-X*.478,.021);
				Lamp(G,Tail-X*.498,{.002,.033,.012});
				Plate(0,Z*.009,V,.029,{{.032,.176},{.113,.072},{.208,.058},{.275,.117},{.16,.141}});
				Plate(2,Z*.023,V,.009,{{.055,.164},{.137,.118},{.221,.116},{.149,.134}});
				for (int J=0; J<12; ++J)
				{
					const double A=(.21+.041*J)*PI;
					const FVector P=C+X*(.337*FMath::Cos(A))+V*((Belt+.034)*FMath::Sin(A));
					// Square to the belt, all the way round it.
					const FVector Outward=X*(FMath::Cos(A)/.337)+V*(FMath::Sin(A)/(Belt+.034));
					if (J%4!=3) { SlonkGlass::PaneAt(L,W,P,{.004,.0038,.0022},FRotationMatrix::MakeFromXZ(Outward,Z).Rotator(),true); }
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
			TestTrue(Key+TEXT(" drive clearance"),IsSurvey?FMath::Abs(ExtraBeam)<.001:ExtraBeam>.20);
			if (Seed==60 && Previous>0.) { TestEqual(Key+TEXT(" repeatable span"),Bounds.Max.Y,Previous); }
			Previous=Bounds.Max.Y;
		}
	}
	return true;
}
#include "Spatial/MeshAABBTree3.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVulcanTravelTest,"Slonk.Vessel.VulcanTravel",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVulcanTravelTest::RunTest(const FString&)
{
	using namespace UE::Geometry;
	using FTree=TMeshAABBTree3<FDynamicMesh3>;
	constexpr float L=35200.f;
	for (int Seed : {63,64,65})
	{
		auto Make=[](){ return NewObject<UDynamicMesh>(); };
		auto *Hull=Make(), *Glow=Make(), *Warm=Make(), *Drive=Make(), *Liner=Make();
		TArray<FRunningLight> Lamps;
		SlonkDesign::BuildVulcan(EStarshipClass::VulcanCruiser,Seed,L,Hull,Glow,Warm,Lamps,Drive,Liner);
		auto& Fixed=Hull->GetMeshRef();
		// Exclude the two intentionally engaged spindle sockets only.
		TArray<int> Sockets;
		for (int T : Fixed.TriangleIndicesItr())
		{
			const FVector P=Fixed.GetTriCentroid(T)/L;
			if (FMath::Abs(P.Y)>.21 && FVector2D(P.X-SlonkDesign::VulcanPivotX,P.Z).Size()<.027)
			{
				Sockets.Add(T);
			}
		}
		for (int T : Sockets) { Fixed.RemoveTriangle(T); }
		FTree Shell(&Fixed,true);
		const FVector Pivot(SlonkDesign::VulcanPivotX*L,0,0);
		for (auto* Part : {Drive,Liner})
		{
			TestTrue(TEXT("Separate moving mesh"),Part->GetMeshRef().TriangleCount()>100);
			FTree Moving(&Part->GetMeshRef(),true);
			for (int Step=0; Step<=36; ++Step)
			{
				const FTransform Pose=SlonkDesign::VulcanDrivePose(L,Step/36.f);
				TestTrue(TEXT("Bearing axis remains fixed"),Pose.TransformPosition(Pivot).Equals(Pivot,.01));
				if (Step==36) { TestTrue(TEXT("Ring stows horizontally"),Pose.TransformVector(FVector::ForwardVector).Equals(FVector::UpVector,.001)); }
				if (Shell.TestIntersection(Moving,[&](const FVector3d& P){ return Pose.TransformPosition(P); }))
				{
					AddError(FString::Printf(TEXT("Drive intersects fixed hull, seed %d step %d"),Seed,Step));
					break;
				}
			}
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVulcanSortieTest,"Slonk.Vessel.VulcanSortie",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVulcanSortieTest::RunTest(const FString&)
{
	using namespace UE::Geometry;
	using FTree=TMeshAABBTree3<FDynamicMesh3>;
	constexpr float L=35200.f;
	constexpr float Size=L*SlonkDesign::VulcanLaunchScale;
	auto Make=[](){ return NewObject<UDynamicMesh>(); };
	auto *Body=Make(), *Engine=Make(), *Windows=Make();
	TArray<FRunningLight> Lights;
	SlonkDesign::BuildVulcan(EStarshipClass::VulcanLaunch,63,Size,Body,Engine,Windows,Lights);
	TestEqual(TEXT("Launch lights"),Lights.Num(),2);
	FBox Bounds(ForceInit);
	for (auto* Part : {Body,Engine,Windows})
	{
		const auto& Mesh=Part->GetMeshRef();
		int Mask=0,Bad=0;
		for (int T : Mesh.TriangleIndicesItr())
		{
			const int Slot=Mesh.Attributes()->GetMaterialID()->GetValue(T);
			if (!(Mesh.GetTriArea(T)>.001) || Slot<0 || Slot>4) { ++Bad; }
			else { Mask|=1<<Slot; }
		}
		TestEqual(TEXT("Launch triangles"),Bad,0);
		TestEqual(TEXT("Launch slots"),Mask,Part==Body?31:1);
		for (int V : Mesh.VertexIndicesItr()) { Bounds+=Mesh.GetVertex(V); }
	}
	TestTrue(TEXT("Standalone length"),FMath::Abs(Bounds.GetSize().X-Size)<.002*Size);
	const auto Dock=SlonkDesign::VulcanLaunchPose(L,0.f);
	TestTrue(TEXT("Recovered in original berth"),Dock.Equals(SlonkDesign::VulcanLaunchPose(L,1.f),.01));
	for (int Seed : {63,64,65})
	{
		auto *Shell=Make(), *Ring=Make(), *Liner=Make();
		Lights.Reset();
		SlonkDesign::BuildVulcan(EStarshipClass::VulcanCruiser,Seed,L,Shell,Make(),Make(),Lights,Ring,Liner);
		FTree Fixed(&Shell->GetMeshRef(),true),Moving(&Ring->GetMeshRef(),true),Channel(&Liner->GetMeshRef(),true);
		for (auto* Part : {Body,Engine,Windows})
		{
			FTree Craft(&Part->GetMeshRef(),true);
			for (int I=0; I<=120; ++I)
			{
				const float Phase=I/120.f;
				const FTransform Flight=SlonkDesign::VulcanLaunchPose(L,Phase);
				const auto Relative=Flight.GetRelativeTransform(SlonkDesign::VulcanDrivePose(L,SlonkDesign::VulcanCycleFold(Phase)));
				auto InDrive=[&](const FVector3d& P){return Relative.TransformPosition(P);};
				if (Fixed.TestIntersection(Craft,[&](const FVector3d& P){return Flight.TransformPosition(P);})
					|| Moving.TestIntersection(Craft,InDrive) || Channel.TestIntersection(Craft,InDrive))
				{
					AddError(FString::Printf(TEXT("Launch collision seed %d step %d"),Seed,I));
					break;
				}
			}
		}
	}
	return true;
}
#endif
