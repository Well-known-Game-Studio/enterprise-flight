#include "VesselDesign.h"
#include "MeshPrims.h"
#include "DynamicMesh/DynamicMeshAttributeSet.h"

namespace SlonkDesign
{
	using namespace SlonkMesh;

	void BuildOrion(EStarshipClass Class, int32 Seed, float L, UDynamicMesh* H,
		UDynamicMesh* G, UDynamicMesh* W, TArray<FRunningLight>& Lamps, TArray<FHullFloodlight>& Floods)
	{
		TGuardValue<int32> Restore(CurrentMaterialID(),0);
		const bool Cargo=Class==EStarshipClass::OrionMerchant;
		const bool Fast=Class==EStarshipClass::OrionInterceptor;
		const int Kit=uint32(Seed)%3;
		FRandomStream Random(Seed);
		const double Span=(Fast?.258:Cargo?.126:.227)+Kit*(Cargo?.009:.042)+Random.FRandRange(-.009f,.009f);
		const FVector X=FVector::ForwardVector,Y=FVector::RightVector,Z=FVector::UpVector;
		// Common fittings. Slots are enamel, recesses, exposed metal, copper and ceramic.
		auto Block=[&](int Slot,FVector P,FVector Size,FRotator Rot=FRotator::ZeroRotator)
		{
			CurrentMaterialID()=Slot;
			Box(H,P*L,Size*L,Rot);
		};
		auto Lamp=[&](UDynamicMesh* Mesh,FVector P,FVector Size)
		{
			CurrentMaterialID()=0;
			Box(Mesh,P*L,Size*L);
		};
		auto Pipe=[&](int Slot,FVector A,FVector B,double Radius)
		{
			CurrentMaterialID()=Slot;
			CylinderBetween(H,A*L,B*L,Radius*L,10);
		};
		auto Plate=[&](int Slot,FVector Base,FVector V,double Depth,std::initializer_list<FVector2D> Outline)
		{
			CurrentMaterialID()=Slot;
			Extrude(H,Base*L,X,V,Scaled(Outline,L,L),Depth*L);
		};
		// Hard chines and a narrower shoulder at the top of each section.
		struct FSection { double At,Side,Up,Width,Height; };
		auto Shell=[&](int Slot,std::initializer_list<FSection> Sections)
		{
			CurrentMaterialID()=Slot;
			TArray<FTransform> Path;
			for (const auto& P : Sections)
			{
				Path.Emplace(FQuat::Identity,FVector(P.At,P.Side,P.Up)*L,FVector(1,P.Width*L,P.Height*L));
			}
			PF::AppendSweepPolygon(H,Opts(),FTransform::Identity,Scaled({
				{-.68,-1},{.68,-1},{1,-.43},{1,.26},{.57,1},{-.57,1},{-1,.26},{-1,-.43}},1,1),Path);
		};
		auto Drive=[&](double S,double B,double R,double Up)
		{
			const FVector C(0,B,Up);
			Shell(2,{{-.5,B,Up,R*.73,R*.71},{-.452,B,Up,R,R},{-.32,B,Up,R,R},
				{-.234,B,Up,R*.78,R*.76},{-.174,B,Up,R*.45,R*.39}});
			Shell(0,{{-.433,B,Up+R*.46,R*.94,R*.43},{-.35,B,Up+R*.49,R*1.05,R*.78},
				{-.232,B,Up+R*.38,R*.84,R*.53},{-.139,B,Up,R*.22,R*.21}});
			// A deep drive throat bounded by a lip and an outer bank of vanes.
			Block(1,C-X*.499,{.003,R*1.28,R*.81});
			for (int J=-1; J<=1; ++J)
			{
				Lamp(G,C-X*.5006+Z*(R*J*.225),{.0015,R*(J==0?1.06:.86),R*.13});
			}
			Block(1,C+FVector(-.38,S*R,0),{.124,.007,R*.78});
			Lamp(G,C+FVector(-.38,S*(R+.0036),0),{.116,.002,R*.27});
			for (int J=0; J<9; ++J)
			{
				Block(J==0?3:2,C+FVector(-.436+.014*J,S*(R+.004),0),{.004,.004,R*.8},FRotator(24,0,0));
			}
			for (int J=0; J<3; ++J)
			{
				if (J==0) { Pipe(3,C+Z*(.83*R)-X*.46,C+Z*(.83*R)-X*.452,R*.41); }
				Pipe(J==1?3:2,C+FVector(-.41,S*(.24*J-.24)*R,1.04*R),
					C+FVector(-.265,S*(.24*J-.24)*R,1.07*R),.067*R);
			}
			Lamps.Emplace((C+FVector(-.418,S*(R+.005),R*.32))*L,URunningLightsComponent::FormationAmber(),
				ERunningLightMode::Blink,2.3f,0.f,.002f*L);
		};
		auto Bridge=[&](FVector C,double K)
		{
			Shell(2,{{C.X-.108*K,C.Y,C.Z,.023*K,.019*K},{C.X-.047*K,C.Y,C.Z,.069*K,.041*K},
				{C.X+.032*K,C.Y,C.Z,.055*K,.033*K},{C.X+.063*K,C.Y,C.Z-.009*K,.036*K,.012*K}});
			Block(1,C+X*(.048*K)+Z*(.009*K),FVector(.035,.095,.019)*K);
			for (int J=-5; J<=5; ++J)
			{
				Lamp(W,C+FVector(.0655,J*.0076,.009)*K,FVector(.002,.005,.006)*K);
			}
			Shell(0,{{C.X-.068*K,C.Y,C.Z+.027*K,.043*K,.012*K},{C.X-.025*K,C.Y,C.Z+.036*K,.063*K,.016*K},
				{C.X+.072*K,C.Y,C.Z+.021*K,.049*K,.004*K}});
			for (double S : {-1.,1.})
			{
				Pipe(3,C+FVector(-.055,S*.056,.018)*K,C+FVector(.061,S*.046,.019)*K,.003*K);
				for (int J=0; J<6; ++J)
				{
					Lamp(W,C+FVector(-.044+.012*J,S*(.069-.0021*J),.002)*K,FVector(.005,.003,.004)*K);
				}
			}
		};

		if (Cargo)
		{
			// Open lattice keel between a tug-like forward wheelhouse and the drive block.
			Shell(0,{{.207,0,0,.047,.038},{.302,0,.017,.129,.088},{.431,0,.011,.111,.067},{.5,0,-.01,.072,.033}});
			Shell(0,{{-.482,0,0,.087,.065},{-.387,0,.006,.164,.093},{-.305,0,0,.135,.065},{-.245,0,0,.04,.04}});
			Block(1,{-.018,0,0},{.63,.084,.104});
			Bridge({.368,0,.086},1.12);
			const int Bays=Kit==0?3:Kit==1?4:5;
			const double Pitch=.542/Bays;
			for (double S : {-1.,1.})
			{
				Drive(S,S*Span,.063,0);
				Pipe(3,{-.37,S*.032,.074},{.354,S*.032,.074},.008);
				Pipe(2,{-.33,S*.031,-.058},{.31,S*.031,-.058},.011);
				for (int J=0; J<Bays; ++J)
				{
					const double A=-.285+(J+.5)*Pitch;
					const double B=S*Span;
					const FVector C(A,B,0);
					const int Enamel=Random.RandRange(0,3)==0?4:0;
					Block(2,{A,S*.061,0},{.043,.111,.123});
					Pipe(2,{A-Pitch*.5,S*.03,.054},{A+Pitch*.5,S*.03,.083},.006);
					if (Kit==0 || (Kit==2 && J%2))
					{
						Pipe(Enamel,C-X*(Pitch*.442),C+X*(Pitch*.442),.071);
						for (int Q : {-1,1})
						{
							const FVector Collar=C+X*(Pitch*.31*Q);
							Pipe(3,Collar-X*.005,Collar+X*.005,.075);
							Pipe(2,C+X*(Q*Pitch*.43),C+X*(Q*Pitch*.483),.05);
						}
						Pipe(2,C-Z*.012+Y*(S*.07)-X*(Pitch*.39),C-Z*.012+Y*(S*.07)+X*(Pitch*.39),.005);
					}
					else
					{
						const double Ht=Kit==1?.081:.09;
						const double Len=.455*Pitch;
						Shell(Enamel,{{A-Len,B,0,.058,Ht*.86},{A-Len+.01,B,0,.073,Ht},
							{A+Len-.01,B,0,.073,Ht},{A+Len,B,0,.058,Ht*.86}});
						Block(1,C+Y*(S*.073),{Len*1.52,.004,.044});
						for (int Q=-2; Q<=2; ++Q)
						{
							Block(Q==0?3:2,C+FVector(Q*Len*.31,S*.076,0),{.009,.004,.038});
						}
						for (int Q : {-1,1})
						{
							Block(3,C+FVector(Q*Len*.63,0,Ht),{.009,.091,.009});
						}
					}
				}
				Block(4,{.281,S*.104,.048},{.041,.038,.022});
				Floods.Emplace(FVector(.261,S*.106,.055)*L,FVector(.196,S*.114,.074)*L,.043*L,9.f);
			}
			return;
		}

		if (Fast)
		{
			// Low pursuit craft with a diamond prow, recessed canopy and canted stabilizers.
			Shell(0,{{-.443,0,0,.045,.031},{-.31,0,0,.128,.067},{-.12,0,.004,.118,.074},
				{.139,0,.002,.074,.054},{.397,0,-.009,.036,.025},{.5,0,-.013,.009,.01}});
			Shell(1,{{-.126,0,.063,.041,.01},{.012,0,.077,.061,.034},
				{.084,0,.071,.045,.026},{.182,0,.041,.03,.009}});
			Shell(2,{{-.338,0,.052,.061,.021},{-.124,0,.083,.056,.031},{-.016,0,.098,.017,.011}});
			Lamp(W,{.082,0,.093},{.023,.061,.004});
			const double Tip=Kit==0?-.12:Kit==1?-.414:.122;
			for (double S : {-1.,1.})
			{
				const FVector V=Y*S;
				Plate(0,{},V,.034,{{-.315,.055},{-.246,Span*.56},{Tip-.045,Span},{Tip+.034,Span},
					{.138,Span*.48},{.297,.035}});
				Plate(2,Z*.019,V,.009,{{-.247,.068},{Tip-.018,Span-.02},{Tip+.011,Span-.022},{.048,.091}});
				Plate(3,Z*.018,V,.005,{{.106,Span*.48},{Tip+.018,Span-.021},{Tip+.029,Span-.02},{.132,Span*.48}});
				const double B=.125*S;
				Drive(S,B,.052,-.009);
				Shell(0,{
					{-.24,B,-.009,.039,.026},{-.107,B,.008,.055,.044},{.128,B,.004,.026,.024},{.22,B,0,.01,.012}});
				Plate(0,Y*B+Z*.026,Z+V*.47,.012,{{-.36,.012},{-.378,.099+Kit*.023},
					{-.341,.098+Kit*.023},{-.182,.022},{-.139,.009}});
				Plate(4,Y*B+Z*.026,Z+V*.47,.014,{{-.361,.058},{-.363,.071},{-.29,.059},{-.269,.048}});
				Shell(2,{
					{Tip-.086,S*Span,0,.009,.009},{Tip,S*Span,0,.022,.028},{Tip+.071,S*Span,-.003,.014,.012}});
				Pipe(1,{Tip+.02,S*Span,0},{Tip+.136,S*Span,0},.007);
				Lamp(G,{Tip+.136,S*Span,0},{.004,.009,.009});
				Pipe(3,{-.103,S*.052,.069},{.182,S*.036,.042},.0035);
				for (int I=0; I<5; ++I)
				{
					Block(1,{-.192+.019*I,B,.055},{.009,.044,.005},FRotator(0,-24*S,0));
				}
			}
			return;
		}

		// Raider: an armored central citadel between two swept grappling booms.
		Shell(0,{{-.453,0,-.01,.096,.047},{-.342,0,0,.177,.082},{-.117,0,0,.152,.092},
			{.112,0,-.008,.092,.056},{.232,0,-.044,.056,.038},{.288,0,-.05,.032,.018}});
		Shell(2,{{-.344,0,.059,.106,.024},{-.19,0,.091,.113,.041},{.074,0,.058,.07,.035},{.14,0,.033,.052,.024}});
		Bridge({-.012,Kit==1?.037:0.,.095},1.28);
		Plate(2,{},Z,.021,{{-.419,.045},{-.431,.149+Kit*.023},{-.358,.144+Kit*.023},{-.219,.055}});
		Plate(3,{},Z,.024,{{-.403,.078},{-.399,.128},{-.375,.128},{-.341,.08}});
		for (double S : {-1.,1.})
		{
			const double B=S*Span;
			const double Tip=S*(Kit==0?.128:Kit==1?.203:.069);
			const double Jaw=Kit==2?-.108:Kit==0?-.052:.036;
			Drive(S,B,.074,0);
			Plate(2,{},Y*S,.082,{{-.395,.078},{-.38,Span},{-.108,Span+.02},{.064,.112},{.026,.051}});
			Plate(0,Z*.043,Y*S,.025,{{-.351,.103},{-.334,Span-.02},{-.179,Span},{.028,.098}});
			Shell(0,{{-.299,B,0,.046,.058},{-.091,B,.017,.078,.071},{.112,B,0,.057,.052},
				{.344,B*.72+Tip*.28,Jaw*.5,.045,.037},{.475,Tip,Jaw,.026,.021},{.5,Tip,Jaw,.011,.009}});
			Shell(3,{{-.17,B,.06,.023,.009},{-.048,B,.083,.043,.011},{.128,B,.043,.024,.009},
				{.349,B*.72+Tip*.28,Jaw*.5+.034,.011,.005}});
			Block(1,{.491,Tip,Jaw},{.018,.036,.022});
			Lamp(G,{.5,Tip,Jaw},{.002,.021,.009});
			Pipe(2,{-.078,B-S*.04,0},{.184,S*.031,-.054},.013);
			Pipe(3,{-.054,B-S*.04,.013},{.177,S*.046,-.04},.005);
			for (int I=0; I<6; ++I)
			{
				Block(I==1?4:1,{-.302+.025*I,S*.151,.056},{.013,.069,.01},FRotator(0,26*S,0));
			}
			for (int I=0; I<3+Kit; ++I)
			{
				const double A=-.099+.043*I;
				Block(2,{A,B+S*.067,.003},{.039,.033,.053});
				Block(1,{A,B+S*.084,.003},{.029,.004,.039});
				Lamp(W,{A,B+S*.086,.004},{.018,.003,.004});
			}
			Block(2,{-.036,S*.101,.079},{.035,.022,.027});
			Floods.Emplace(FVector(-.036,S*.112,.084)*L,FVector(-.122,B,.074)*L,.055*L,9.f);
		}
	}
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOrionHullsTest,"Slonk.Vessel.OrionHulls",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FOrionHullsTest::RunTest(const FString&)
{
	for (const auto Class : {EStarshipClass::OrionPirate,EStarshipClass::OrionMerchant,EStarshipClass::OrionInterceptor})
	{
		TestTrue(TEXT("Orion materials only"),SlonkDesign::IsOrion(Class) && SlonkDesign::UsesPlating(Class)
			&& !SlonkDesign::IsFleetClass(Class) && !SlonkDesign::IsRomulan(Class) && !SlonkDesign::IsKlingon(Class));
		const bool Small=Class==EStarshipClass::OrionInterceptor;
		const float L=Small?4800.f:Class==EStarshipClass::OrionPirate?17200.f:24800.f;
		double Previous=0.;
		for (int Seed : {42,42,43,44,45,46,47,48,49,50,-1})
		{
			const FString Key=FString::Printf(TEXT("%s %d"),SlonkDesign::ClassName(Class),Seed);
			auto* H=NewObject<UDynamicMesh>();
			auto* G=NewObject<UDynamicMesh>();
			auto* W=NewObject<UDynamicMesh>();
			TArray<FRunningLight> Lights;
			TArray<FHullFloodlight> Floods;
			SlonkDesign::BuildOrion(Class,Seed,L,H,G,W,Lights,Floods);
			TestEqual(Key+TEXT(" navigation lights"),Lights.Num(),2);
			TestEqual(Key+TEXT(" deck lamps"),Floods.Num(),Small?0:2);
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
			TestTrue(Key+TEXT(" engine symmetry"),FMath::Abs(Bounds.Min.Y+Bounds.Max.Y)<.2);
			if (Previous>0.) { TestEqual(Key+TEXT(" seed and span"),FMath::IsNearlyEqual(Previous,Bounds.Max.Y,.01),Seed==42); }
			Previous=Bounds.Max.Y;
		}
	}
	return true;
}
#endif
