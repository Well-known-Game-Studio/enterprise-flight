#include "VesselDesign.h"
#include "MeshPrims.h"
#include "DynamicMesh/DynamicMeshAttributeSet.h"

namespace SlonkDesign
{
	using namespace SlonkMesh;

	void BuildRomulan(EStarshipClass Class, int32 Seed, float L, UDynamicMesh* H,
		UDynamicMesh* G, UDynamicMesh* W, TArray<FRunningLight>& Lamps)
	{
		TGuardValue<int32> Restore(CurrentMaterialID(),0);
		const bool Classic=Class==EStarshipClass::RomulanBirdOfPrey;
		const bool Large=Class==EStarshipClass::Dderidex;
		FRandomStream R(Seed);
		const double Span=(Classic?.579:Large?.326:.423)*R.FRandRange(.97f,1.03f);
		const double Rise=(Large?.142:.074)*R.FRandRange(.95f,1.05f);
		const int Count=R.RandRange(7,10);
		const FVector X=FVector::ForwardVector, Y=FVector::RightVector, Z=FVector::UpVector;
		// Slots are shell, recessed grille, secondary armor, feathers and inlay.
		auto Panel=[&](int Slot, FVector P, FVector Size, FRotator Rot=FRotator::ZeroRotator)
		{
			CurrentMaterialID()=Slot;
			Box(H,P*L,Size*L,Rot);
		};
		auto Light=[&](UDynamicMesh* M,FVector P,FVector Size,FRotator Rot=FRotator::ZeroRotator)
		{
			CurrentMaterialID()=0;
			Box(M,P*L,Size*L,Rot);
		};
		auto Plate=[&](int Slot,FVector P,FVector U,FVector V,double Depth,std::initializer_list<FVector2D> Shape)
		{
			CurrentMaterialID()=Slot;
			Extrude(H,P*L,U,V,Scaled(Shape,L,L),L*Depth);
		};
		auto Turn=[&](int Slot,FVector P,bool Axial,std::initializer_list<FVector2D> Profile)
		{
			CurrentMaterialID()=Slot;
			const int First=H->GetMeshRef().MaxTriangleID();
			if (Axial) { RevolveX(H,P*L,Scaled(Profile,L,L),32); }
			else { RevolveZ(H,P*L,Scaled(Profile,L,L),72); }
			auto& Mesh=H->GetMeshRef();
			Mesh.EnableAttributes();
			Mesh.Attributes()->EnableMaterialID();
			for (int T=First; T<Mesh.MaxTriangleID(); ++T) { Mesh.Attributes()->GetMaterialID()->SetValue(T,Slot); }
		};
		struct FStation { double At, Width, Height, Center; };
		auto Body=[&](int Slot,double Offset,std::initializer_list<FStation> Profile)
		{
			CurrentMaterialID()=Slot;
			TArray<FTransform> Path;
			for (auto P : Profile)
			{
				Path.Emplace(FQuat::Identity,FVector(P.At,Offset,P.Center)*L,FVector(1,P.Width*L,P.Height*L));
			}
			PF::AppendSweepPolygon(H,Opts(),FTransform::Identity,RoundRect(1,1,.74,4),Path);
		};
		if (Classic)
		{
			const FVector C(.19,0,0);
			Turn(0,C,false,{{0,-.078},{.205,-.078},{.245,-.049},{.297,-.022},{.31,-.009},
				{.31,.009},{.299,.023},{.223,.055},{.126,.073},{0,.073}});
			Turn(2,C,false,{{.304,-.007},{.311,-.006},{.311,.006},{.304,.007}});
			Turn(2,C,false,{{0,.07},{.109,.071},{.096,.078},{0,.078}});
			Turn(0,C,false,{{0,.077},{.078,.077},{.054,.093},{.032,.099},{0,.1}});
			Plate(0,{},X,Z,.024,{{-.175,.02},{-.17,.074},{-.098,.186},{-.068,.19},{.103,.074},{.093,.012}});
			Plate(2,{},X,Z,.026,{{-.153,.072},{-.092,.175},{-.076,.175},{-.122,.071}});
			Body(0,0,{{-.215,.025,.019,.023},{-.139,.071,.043,.03},{.004,.098,.061,.021},{.152,.067,.045,.04}});
			for (int I=-23; I<=23; ++I)
			{
				const FRotator Rot(0,I*6.,0);
				if (I%4) { Light(W,C+Rot.Vector()*.311,{.003,.008,.004},Rot); }
			}
			Panel(1,{.498,0,-.006},{.005,.052,.023});
			Light(G,{.5,0,-.006},{.002,.038,.008});
			// A ventral bird assembled from nested, tapered vanes on the flat belly.
			Plate(3,-Z*.0785,X,Y,.002,{{.004,-.062},{.121,-.026},{.228,-.046},{.292,-.025},
				{.325,-.014},{.348,.012},{.303,.015},{.253,.043},{.129,.032},{.008,.064},{.041,0}});
			Plate(4,-Z*.08,X,Y,.0018,{{.018,-.041},{.148,-.013},{.249,-.012},{.279,0},
				{.224,.016},{.157,.009},{.027,.044},{.074,0}});
			Plate(4,-Z*.08,X,Y,.0018,{{.309,-.009},{.321,-.011},{.334,.005},{.314,.002}});
			for (double S : {-1.,1.})
			{
				Plate(0,{},X,Y*S,.045,{{-.323,Span},{-.014,Span},{.224,.222},{.079,.162},{-.063,.145}});
				Plate(2,Z*.024,X,Y*S,.006,{{-.279,Span-.029},{-.075,Span-.03},{.141,.264},{.022,.235}});
				for (int I=0; I<Count; ++I)
				{
					const double V=.038+I*.014;
					const double A=.269-I*.003;
					Plate(I%3?3:4,-Z*.0793,X,Y*S,.0014,{{A,V-.012},{A+.025,V+.001},
						{.13+I*.005,V+.002},{.088+I*.004,V-.002}});
				}
				Plate(3,-Z*.0803,X,Y*S,.0013,{{.19,.023},{.263,.159},{.303,.138},{.274,.038}});
				Plate(4,-Z*.081,X,Y*S,.0013,{{.231,.04},{.267,.142},{.284,.134},{.26,.052}});
				for (int J=0; J<3; ++J)
				{
					const double D=.027*J;
					Plate(2,Z*.068,X,Y*S,.007,{{.105+D,.034},{.115+D,.036},{.174+D,.127},{.164+D,.128}});
				}
				for (int I=0; I<6; ++I)
				{
					const double A=.149-I*.037;
					Plate(I==2?4:3,-Z*.023,X,Y*S,.002,{{A,.265},{A-.025,.269},{A-.209,Span-.054},{A-.179,Span-.046}});
				}
				const FVector Engine(0,S*Span,0);
				Turn(0,Engine,true,{{0,-.5},{.034,-.496},{.052,-.462},{.061,-.32},{.061,.045},{.052,.076},{0,.076}});
				Turn(1,Engine,true,{{.054,.035},{.063,.035},{.063,.06},{.054,.06}});
				CurrentMaterialID()=0;
				RevolveX(G,Engine*L,Scaled({{0,.073},{.05,.073},{.045,.094},{.029,.113},{0,.12}},L,L),28);
				for (int I=0; I<5; ++I)
				{
					Panel(2,Engine+FVector(-.409+I*.016,S*.056,0),{.008,.007,.028});
				}
				Lamps.Emplace((Engine+FVector(-.372,S*.059,.012))*L,URunningLightsComponent::FormationAmber(),ERunningLightMode::Blink,2.f,0.f,.002f*L);
			}
			return;
		}

		// Sweep each shell continuously through the centerline. Its thickness decays
		// toward both edges. Narrow overlapping covers follow the same station curve.
		for (double Side : {1.,-1.})
		{
			const bool Lower=Side<0;
			auto Shell=[&](int Slot,double Start,double Width,double Depth)
			{
				TArray<FTransform> Path;
				for (int I=-20; I<=20; ++I)
				{
					const double T=I*.05;
					const double U=T*T;
					const double Sweep=FMath::Abs(T);
					const double Arch=Large?FMath::Sqrt(1.-.99*U):1.-.91*Sweep;
					double Fore=Large?.314-.338*U:.282-.441*Sweep;
					double Aft=Large?-.482+.168*U:-.229-.119*Sweep-.19*FMath::Max(0.,1.-Sweep*3.2);
					if (Lower)
					{
						Fore-=Large?.036:.192*(1.-Sweep);
						Aft+=Large?.028:.047;
					}
					const double Center=Side*Rise*Arch;
					const double Half=(Large?.028:.024)*(1.-.56*U);
					const double F=Start+Width*.5;
					const double Mid=FMath::Lerp(Aft,Fore,F);
					const double Lift=Depth>0 ? Side*(Half*(1.-FMath::Pow(2.*F-1.,2.))+.0006) : 0.;
					Path.Emplace(FRotator(0,90,0).Quaternion(),FVector(Mid,T*Span,Center+Lift)*L,
						FVector(1,(Fore-Aft)*Width*.5*L,(Depth>0?Depth:Half)*L));
				}
				CurrentMaterialID()=Slot;
				PF::AppendSweepPolygon(H,Opts(),FTransform::Identity,Scaled({
					{-1,0},{-.85,-.29},{-.55,-.71},{-.26,-.94},{0,-1},{.26,-.94},{.55,-.71},{.85,-.29},
					{1,0},{.85,.29},{.55,.71},{.26,.94},{0,1},{-.26,.94},{-.55,.71},{-.85,.29}},1,1),Path);
			};
			Shell(0,0,1,0);
			for (int J=0; J<Count; ++J)
			{
				Shell(J%4==0?2:J%3==1?3:0,.072+J*.85/Count,.78/Count,.0036);
				if (J%2==1) { Shell(2,.066+J*.85/Count,.009,.0031); }
			}
		}

		if (Large)
		{
			// Tall forward shield, broad brow, inverted lower prow and narrow aft spine.
			Body(0,0,{{.184,.026,.031,.137},{.274,.072,.059,.122},{.327,.108,.125,.046},
				{.38,.119,.137,.008},{.432,.09,.101,-.021},{.484,.031,.036,-.046},{.5,.012,.012,-.052}});
			Body(2,0,{{.176,.028,.019,-.14},{.27,.061,.029,-.124},{.347,.089,.053,-.09},{.424,.067,.03,-.071}});
			Body(3,0,{{.251,.044,.024,.14},{.324,.088,.043,.122},{.385,.11,.033,.092},{.453,.046,.017,.037}});
			Body(0,0,{{-.5,.013,.026,0},{-.474,.037,.123,0},{-.419,.065,.155,.003},{-.37,.047,.123,0},
				{-.346,.02,.034,0}});
			Body(2,0,{{-.475,.022,.016,.119},{-.41,.06,.031,.134},{-.228,.024,.012,.151}});
			Body(1,0,{{.439,.045,.024,.014},{.46,.039,.022,.009},{.48,.013,.01,-.005}});
			Light(G,{.478,0,-.004},{.006,.024,.006});
		}
		else
		{
			// Stormwing, a speculative intermediate cruiser with a low, forked tail.
			Body(0,0,{{.006,.035,.024,.059},{.156,.092,.061,.042},{.289,.145,.074,.004},
				{.387,.129,.059,-.004},{.469,.053,.032,-.016},{.5,.014,.012,-.024}});
			Body(2,0,{{.003,.029,.018,-.069},{.136,.061,.02,-.05},{.306,.12,.037,-.029},{.401,.074,.024,-.03}});
			Body(3,0,{{.073,.014,.016,.081},{.234,.063,.031,.066},{.395,.045,.012,.046}});
			Plate(2,{},X,Z,.027,{{-.416,.062},{-.408,.104},{-.329,.15},{-.255,.062}});
			Body(2,0,{{-.356,.032,.026,.064},{-.20,.044,.037,.074},{-.024,.028,.027,.076},{.115,.014,.011,.08}});
			Light(G,{.499,0,-.023},{.003,.019,.007});
		}

		for (double S : {-1.,1.})
		{
			if (!Large)
			{
				Body(0,S*.079,{{-.5,.008,.018,.01},{-.429,.031,.069,0},{-.376,.027,.078,0},{-.293,.011,.018,.06}});
				Light(G,{-.497,S*.079,.011},{.006,.014,.012});
				Plate(0,Y*(S*.079),X,Z,.024,{{-.481,.015},{-.45,.134},{-.376,.182},{-.391,.053}});
				Plate(4,Y*(S*.079),X,Z,.025,{{-.453,.104},{-.448,.123},{-.392,.164},{-.399,.15}});
				Body(2,S*.092,{{-.338,.009,.013,.052},{-.23,.036,.031,.054},{-.03,.031,.027,.044},{.16,.01,.011,.019}});
			}
			// Recessed propulsion channels are bounded above and below by the shell tips.
			const double B=S*Span;
			const double D=Large?0.:-.084;
			Body(2,B,{{-.39+D,.009,.009,0},{-.336+D,.029,.026,0},{-.23+D,.033,.04,0},
				{-.082+D,.036,.042,0},{.004+D,.023,.023,.001},{.03+D,.009,.008,.002}});
			Body(0,B,{{-.343+D,.017,.017,.016},{-.235+D,.028,.025,.026},{-.086+D,.033,.022,.029},{.005+D,.011,.008,.017}});
			Panel(1,{-.178+D,B+S*.034,0},{.2,.007,.029});
			Light(G,{-.178+D,B+S*.038,0},{.188,.003,.009});
			Light(G,{.029+D,B,.002},{.004,.015,.01});
			for (int J=0; J<=10; ++J)
			{
				Panel(2,{-.27+D+J*.0184,B+S*.039,0},{.002,.003,.022},FRotator(23,0,0));
			}
			const double EyeX=Large?.377:.321;
			const double EyeY=Large?.115:.138;
			const double EyeZ=Large?.022:.006;
			const FVector Brow(EyeX,S*EyeY,EyeZ);
			Body(2,S*(EyeY-.012),{{EyeX-.084,.004,.009,EyeZ+.051},{EyeX-.038,.017,.024,EyeZ+.019},
				{EyeX,.021,.024,EyeZ},{EyeX+.055,.008,.01,EyeZ-.014}});
			// Sink the light strip into a sloped armored cheek, with a solid window reveal.
			const FRotator Cant(-13,0,0);
			const FVector Gallery=Brow+FVector(0,0,Large?-.03:-.022);
			Panel(2,Gallery-Y*(S*.008),{.093,.031,Large?.043:.024},Cant);
			Panel(1,Gallery+Y*(S*.007),{.078,.003,Large?.031:.014},Cant);
			Panel(1,Brow+Y*(S*.009),{.065,.006,.014},FRotator(-17,0,0));
			Light(G,Brow+Y*(S*.012),{.049,.003,.005},FRotator(-17,0,0));
			Panel(4,Brow+Y*(S*.012)+Z*.01,{.063,.003,.0025},FRotator(-17,0,0));
			for (int Row=0; Row<(Large?5:2); ++Row)
			{
				for (int J=0; J<17; ++J)
				{
					if (J%6==5 || (J+Row*3)%7==0) { continue; }
					const double A=J*.004-.032;
					Light(W,Gallery+Cant.RotateVector({A,S*.0088,(Large?2.-Row:.5-Row)*.0056}),
						{.00145,.0016,.00125},Cant);
				}
			}
			if (Large)
			{
				// Swept brow caps and stepped chin emphasize the hooked profile.
				Body(2,S*.062,{{.257,.012,.009,.139},{.326,.032,.023,.129},
					{.396,.027,.018,.096},{.432,.009,.006,.056}});
				Body(3,S*.048,{{.313,.009,.009,-.109},{.374,.04,.022,-.097},
					{.442,.014,.015,-.08},{.481,.004,.004,-.054}});
				for (int J=0; J<6; ++J)
				{
					Panel(2,{.36+.009*J,S*(.105-.001*J),.069-.004*J},{.005,.009,.024},FRotator(27,0,0));
				}
				Body(2,S*.028,{{-.486,.007,.051,0},{-.447,.026,.106,0},{-.397,.035,.092,0},{-.368,.013,.038,0}});
			}
			Lamps.Emplace(FVector(-.302+D,B+S*.031,.007)*L,URunningLightsComponent::FormationAmber(),
				ERunningLightMode::Blink,2.7f,0.f,.0013f*L);
		}
	}
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRomulanHullTest,"Slonk.Vessel.RomulanHulls",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRomulanHullTest::RunTest(const FString&)
{
	for (const auto Class : {EStarshipClass::RomulanBirdOfPrey,EStarshipClass::RomulanStormwing,EStarshipClass::Dderidex})
	{
		TestFalse(TEXT("Separate from Starfleet"),SlonkDesign::IsFleetClass(Class));
		const float L=Class==EStarshipClass::Dderidex?135300.f:Class==EStarshipClass::RomulanBirdOfPrey?13100.f:34000.f;
		double Span=0;
		for (int Seed : {17,17,14,24})
		{
			auto* H=NewObject<UDynamicMesh>();
			auto* G=NewObject<UDynamicMesh>();
			auto* W=NewObject<UDynamicMesh>();
			TArray<FRunningLight> Lamps;
			SlonkDesign::BuildRomulan(Class,Seed,L,H,G,W,Lamps);
			FBox Bounds(ForceInit);
			int Bad=0;
			const FBox Tunnel(FVector(-.27,-.21,-.058)*L,FVector(.11,.21,.058)*L);
			for (auto* Part : {H,G,W})
			{
				const auto& Mesh=Part->GetMeshRef();
				const auto* IDs=Mesh.Attributes()->GetMaterialID();
				int Mask=0;
				for (int T : Mesh.TriangleIndicesItr())
				{
					const int Slot=IDs->GetValue(T);
					if (!(Mesh.GetTriArea(T)>.001) || Slot<0 || Slot>(Part==H?4:0)) { ++Bad; }
					else { Mask|=1<<Slot; }
					if (Class==EStarshipClass::Dderidex)
					{
						FBox Box(ForceInit);
						const auto Tri=Mesh.GetTriangle(T);
						for (int V : {Tri.A,Tri.B,Tri.C}) { Box+=Mesh.GetVertex(V); }
						if (Box.Intersect(Tunnel)) { ++Bad; }
					}
				}
				TestEqual(TEXT("Material coverage"),Mask,Part==H?31:1);
				for (int V : Mesh.VertexIndicesItr()) { Bounds+=Mesh.GetVertex(V); }
			}
			TestEqual(TEXT("Invalid triangles or blocked central opening"),Bad,0);
			TestTrue(TEXT("Length"),FMath::Abs(Bounds.GetSize().X-L)<.003*L);
			TestTrue(TEXT("Symmetric span"),FMath::Abs(Bounds.Min.Y+Bounds.Max.Y)<.2);
			TestEqual(TEXT("Engine lights"),Lamps.Num(),2);
			if (Span>0.) { TestEqual(TEXT("Seed repeatability"),FMath::IsNearlyEqual(Span,Bounds.Max.Y,.01),Seed==17); }
			Span=Bounds.Max.Y;
		}
	}
	return true;
}
#endif
