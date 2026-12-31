#include "VesselDesign.h"
#include "MeshPrims.h"
#include "CabinGlass.h"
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
		// Common fittings. Slots are enamel, recesses, exposed metal, copper and ceramic (canopy glazing on interceptors).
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
				SlonkGlass::PaneAt(L,W,C+FVector(.0655,J*.0076,.009)*K,FVector(.002,J%3==0?.003:.005,.004)*K);
			}
			Shell(0,{{C.X-.068*K,C.Y,C.Z+.027*K,.043*K,.012*K},{C.X-.025*K,C.Y,C.Z+.036*K,.063*K,.016*K},
				{C.X+.072*K,C.Y,C.Z+.021*K,.049*K,.004*K}});
			for (double S : {-1.,1.})
			{
				Pipe(3,C+FVector(-.055,S*.056,.018)*K,C+FVector(.061,S*.046,.019)*K,.003*K);
				for (int J=0; J<6; ++J)
				{
					const FVector PortCenter=C+FVector(-.044+.012*J,S*(.069-.0021*J),.002)*K;
					Block(1,PortCenter,FVector(.009,.003,.006)*K,FRotator(0,-10*S,0));
					SlonkGlass::PaneAt(L,W,PortCenter+FVector(0,S*.0016*K,0),FVector(J%3==0?.003:.0055,.0014,.0032)*K,FRotator(0,-10*S,0));
				}
			}
		};

		if (Cargo)
		{
			// Open lattice keel between a tug-like forward wheelhouse and the drive block.
			Shell(0,{{.207,0,0,.047,.038},{.302,0,.017,.129,.088},{.431,0,.011,.111,.067},{.5,0,-.01,.072,.033}});
			Shell(0,{{-.482,0,0,.087,.065},{-.387,0,.006,.164,.093},{-.305,0,0,.135,.065},{-.245,0,0,.04,.04}});
			Block(1,{-.018,0,0},{.63,.084,.104});
			// Stepped forward accommodation decks, projecting bridge and scanner mast.
			const double Deck=.142+.012*Kit;
			Shell(2,{{.257,0,.07,.057,.022},{.304,0,.093,.088,Deck-.093},
				{.379,0,.09,.081,Deck-.09},{.431,0,.061,.056,.029}});
			Block(1,{.354,0,Deck-.013},{.103,.172,.018});
			Block(4,{.354,0,Deck-.002},{.114,.185,.009});
			Bridge({.348,0,Deck+.019},1.37);
			Pipe(2,{.292,0,Deck+.049},{.279,0,Deck+.125},.006);
			Block(3,{.282,0,Deck+.111},{.013,.104,.009});
			Lamp(W,{.279,0,Deck+.126},{.008,.009,.005});
			const int Bays=Kit==0?3:Kit==1?4:5;
			const double Pitch=.542/Bays;
			for (double S : {-1.,1.})
			{
				Drive(S,S*Span,.063,0);
				for (int I=0; I<8; ++I)
				{
					SlonkGlass::PaneAt(L,W,{.313+I*.012,S*.086,Deck-.014},{.007,.003,.005});
				}
				// Sloping machinery casings with banded exhaust trunks.
				const double Flue=S*.064;
				Shell(2,{{-.455,Flue,.05,.022,.011},{-.399,Flue,.085,.047,.038},
					{-.333,Flue,.076,.041,.031},{-.293,Flue,.049,.019,.009}});
				Plate(0,Y*Flue,Z,.05,{{-.393,.098},{-.429,.165},{-.369,.165},{-.329,.098}});
				Block(3,{-.392,Flue,.153},{.064,.055,.011});
				Block(1,{-.399,Flue,.166},{.061,.051,.007});
				for (int I=0; I<5; ++I)
				{
					Block(2,{-.422+.011*I,Flue,.17},{.004,.048,.007});
				}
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
						// Raised filler and return line to the central manifold.
						Pipe(2,C+Z*.061,C+Z*.088,.019);
						Pipe(3,C+Z*.083,C+Z*.09,.022);
						Pipe(2,C+Z*.081,{A,S*.032,.074},.005);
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
						// Loading gantries straddle selected pairs of independent cargo pods.
						if (J%2==0)
						{
							const double Foot=A-.31*Pitch;
							const double Rail=Kit==1?.137:.158;
							Pipe(2,{Foot,S*.03,.048},{A,S*.073,Rail},.011);
							Pipe(3,{A+.32*Pitch,S*.032,.074},{A,S*.073,Rail},.005);
							Block(2,{A,S*(Span+.042)*.5,Rail},{.023,Span+.044,.015});
							Block(3,{A,B,Rail-.012},{.034,.044,.014});
							Pipe(1,{A,B,Rail-.015},{A,B,.084},.004);
						}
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
			// Armored sill, faceted canopy and a dorsal fairing that meets the rear frame.
			Shell(2,{{-.354,0,.051,.047,.018},{-.173,0,.082,.067,.033},{-.064,0,.091,.048,.027}});
			Shell(1,{{-.128,0,.067,.049,.017},{.019,0,.071,.068,.027},
				{.133,0,.055,.049,.019},{.204,0,.039,.021,.012}});
			Shell(4,{{-.081,0,.089,.044,.019},{-.012,0,.102,.055,.036},
				{.072,0,.091,.049,.034},{.164,0,.058,.029,.012}});
			for (double S : {-1.,1.})
			{
				const FVector Rear(-.012,S*.031,.138), Brow(.072,S*.028,.125);
				Pipe(3,{-.081,S*.025,.108},Rear,.003);
				Pipe(2,Rear,Brow,.0028);
				Pipe(3,Brow,{.164,S*.016,.07},.003);
				// Bend each frame at the shoulder of the octagonal sweep.
				const FVector FrontCorner(.072,S*.049,.091+.26*.034);
				const FVector RearCorner(-.012,S*.055,.102+.26*.036);
				Pipe(2,Brow,FrontCorner,.004);
				Pipe(2,FrontCorner,{.072,S*.049,.085},.004);
				Pipe(2,Rear,RearCorner,.005);
				Pipe(2,RearCorner,{-.012,S*.055,.091},.005);
			}
			Block(2,{.072,0,.125},{.007,.057,.005});
			Block(3,{-.012,0,.138},{.008,.064,.006});
			Block(1,{.168,0,.059},{.013,.055,.014});
			Lamp(W,{.175,0,.06},{.002,.037,.003});
			const double Tip=Kit==0?-.12:Kit==1?-.414:.122;
			for (double S : {-1.,1.})
			{
				const FVector V=Y*S;
				Plate(0,{},V,.034,{{-.315,.055},{-.246,Span*.56},{Tip-.045,Span},{Tip+.034,Span},
					{.138,Span*.48},{.297,.035}});
				// Follow both edges of each planform, including the reversed sweep.
				auto Wing=[&](double T,double Across)
				{
					const double Out=Span*(.65+.31*T);
					const double Trailing=FMath::Lerp(-.246,Tip-.045,(Out/Span-.56)/.44);
					const double Leading=FMath::Lerp(.138,Tip+.034,(Out/Span-.48)/.52);
					return FVector2D(FMath::Lerp(Trailing,Leading,Across),Out);
				};
				auto Strip=[&](int Slot,double U,double End,double A,double D)
				{
					Plate(Slot,Z*.017,V,.008,{Wing(U,A),Wing(End,A),Wing(End,D),Wing(U,D)});
				};
				Strip(3,0,1,.84,.94);
				Strip(2,0,1,.08,.23);
				for (int I=0; I<4; ++I)
				{
					const double T=.03+.225*I;
					Strip(I==0?3:1,T,T+.061,.31,.73);
				}
				const double B=.125*S;
				Drive(S,B,.052,-.009);
				Shell(0,{
					{-.24,B,-.009,.039,.026},{-.107,B,.008,.055,.044},{.128,B,.004,.026,.024},{.22,B,0,.01,.012}});
				Plate(0,Y*B+Z*.026,Z+V*.47,.012,{{-.36,.012},{-.378,.099+Kit*.023},
					{-.341,.098+Kit*.023},{-.182,.022},{-.139,.009}});
				Plate(3,Y*B+Z*.026,Z+V*.47,.014,{{-.361,.058},{-.363,.071},{-.29,.059},{-.269,.048}});
				Shell(2,{
					{Tip-.086,S*Span,0,.009,.009},{Tip,S*Span,0,.022,.028},{Tip+.071,S*Span,-.003,.014,.012}});
				Pipe(1,{Tip+.02,S*Span,0},{Tip+.136,S*Span,0},.007);
				Lamp(G,{Tip+.136,S*Span,0},{.004,.009,.009});
				// Mount the intake louvers on a solid shoulder over the engine.
				Shell(2,{{-.288,B,.026,.029,.015},{-.213,B,.041,.046,.023},
					{-.084,B,.041,.043,.023},{.058,B,.022,.025,.013}});
				Block(1,{-.148,B,.064},{.12,.045,.004});
				for (int I=0; I<6; ++I)
				{
					Block(I==0?3:0,{-.196+.019*I,B,.067},{.008,.042,.005},FRotator(0,-17*S,0));
				}
				Shell(1,{{-.109,B,.004,.058,.036},{.006,B,.008,.048,.033},{.033,B,.008,.045,.028}});
				Block(3,{.033,B,.009},{.009,.078,.033});
				Block(1,{.038,B,.009},{.005,.07,.025});
				Lamp(G,{.041,B,.014},{.003,.058,.004});
				Pipe(3,{-.349,B+S*.036,.029},{-.214,B+S*.039,.042},.004);
				Pipe(2,{-.214,B+S*.039,.042},{-.11,B+S*.035,.039},.006);
				// Split heat shields around the drive aperture.
				for (double Q : {-1.,1.})
				{
					Shell(0,{{-.498,B,-.009+Q*.031,.028,.006},{-.45,B,-.009+Q*.048,.042,.012},
						{-.389,B,-.009+Q*.043,.033,.009}});
				}
			}
			return;
		}

		// Raider: an armored central citadel between two swept grappling booms.
		Shell(0,{{-.453,0,-.01,.096,.047},{-.342,0,0,.177,.082},{-.117,0,0,.152,.092},
			{.112,0,-.008,.092,.056},{.232,0,-.044,.056,.038},{.288,0,-.05,.032,.018}});
		Shell(2,{{-.344,0,.059,.106,.024},{-.19,0,.091,.113,.041},{.074,0,.058,.07,.035},{.14,0,.033,.052,.024}});
		// The offset bridge and salvage rack occupy opposite sides of the deck.
		const double Salvage=Kit==1?-1.:(uint32(Seed)/3%2?1.:-1.);
		const double Offset=Kit==1?.037:0.;
		Shell(0,{{-.193,0,.102,.06,.021},{-.099,Offset,.119,.093,.036},
			{.022,Offset,.101,.071,.038},{.102,0,.069,.047,.018}});
		Bridge({-.025,Offset,.151},1.24);
		Plate(2,Y*Offset,Z,.026,{{-.182,.11},{-.219,.211},{-.181,.209},{-.103,.131}});
		Block(1,{-.196,Offset,.203},{.056,.071,.013});
		Lamp(W,{-.167,Offset,.203},{.004,.05,.004});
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
			const FVector V=Y*S;
			const double Elbow=.72*B+.28*Tip;
			const FVector Pivot(.344,Elbow,Jaw*.5);
			Shell(0,{{-.299,B,0,.046,.058},{-.091,B,.017,.078,.071},{.112,B,0,.057,.052},
				{.322,Elbow,Jaw*.5,.044,.037},{.358,Elbow,Jaw*.5,.035,.026}});

			// Layered armor, with mismatched replacement plates on the salvage side.
			for (int I=0; I<4; ++I)
			{
				const double A=-.22+.064*I;
				const double Ht=I==0?.066:I==1?.077:.084;
				const int Finish=S==Salvage && I==Kit?4:(I==1?3:0);
				Shell(Finish,{{A,B,Ht-.008,.048,.011},{A+.014,B,Ht,.058,.013},
					{A+.059,B,Ht-.003,.051,.011}});
			}
			// Static grapple. The knuckle joins the boom to a sloping jaw.
			Pipe(2,Pivot-Z*.049,Pivot+Z*.049,.053);
			for (double Q : {-1.,1.})
			{
				Pipe(3,Pivot+Z*(Q*.048),Pivot+Z*(Q*.054),.041);
				Pipe(1,Pivot+Z*(Q*.053),Pivot+Z*(Q*.057),.029);
				Pipe(2,Pivot+Z*(Q*.056),Pivot+Z*(Q*.06),.016);
			}
			for (double Q : {-1.,1.})
			{
				const FVector Start=FVector(.129,B,.042)+V*(Q*.022);
				const FVector End=Pivot-X*.019+V*(Q*.028)+Z*.034;
				Pipe(2,Start,End,.008);
				Pipe(3,Start,FMath::Lerp(Start,End,.58),.012);
			}
			Shell(2,{{.339,Elbow,Jaw*.5,.036,.029},{.428,FMath::Lerp(Elbow,Tip,.66),Jaw*.83,.034,.025},
				{.477,Tip,Jaw,.027,.019},{.5,Tip,Jaw,.014,.014}});
			const double Reach=Kit==2?.05:Kit==1?.042:.071;
			const FVector Claw(.464,Tip,Jaw);
			Plate(3,Claw,V,.028,{{-.024,.019},{-.008,-Reach},{.011,-Reach},{.025,.013}});
			for (int J=0; J<=Kit; ++J)
			{
				const double T=(J-.5*Kit)*.015;
				Block(1,Claw+X*T-V*Reach,{.012,.017,.037});
			}
			Lamp(G,{.5,Tip,Jaw},{.002,.021,.009});

			// Swivel mount, raised mantlet and separate emitter sleeves.
			const FVector Mount(.068,B,.066);
			Pipe(1,Mount-Z*.027,Mount+Z*.009,.052);
			Pipe(3,Mount+Z*.008,Mount+Z*.015,.044);
			Shell(2,{{.017,B,.087,.024,.009},{.05,B,.093,.042,.025},{.108,B,.09,.036,.019}});
			const int Count=Kit==1?3:Kit==2?1:2;
			for (int J=0; J<Count; ++J)
			{
				const FVector Root=Mount+V*((J-(Count-1)*.5)*.022)+Z*.024;
				const double R=Count==1?.015:.009;
				const FVector Muzzle=Root+X*(Kit==2?.163:.109);
				Pipe(1,Root,Muzzle,R*.71);
				Pipe(0,Root+X*.037,Root+X*.073,R);
				Pipe(3,Muzzle-X*.017,Muzzle,R*.94);
				Lamp(G,Muzzle,{.003,R,R});
			}
			if (S==Salvage)
			{
				// Recovered pressure vessels strapped onto a single outboard cradle.
				const FVector Rack(-.208,S*(Span+.038),.052);
				Block(1,Rack,{.154,.077,.031});
				for (int J=0; J<2; ++J)
				{
					const FVector Tank=Rack+V*(J==0?-.018:.018)+Z*.025;
					Pipe(J==0?2:4,Tank-X*.072,Tank+X*.072,.017);
					for (double Q : {-1.,1.})
					{
						Pipe(3,Tank+X*(Q*.041),Tank+X*(Q*.05),.019);
					}
				}
			}
			Pipe(2,{-.078,B-S*.04,0},{.184,S*.031,-.054},.013);
			Pipe(3,{-.054,B-S*.04,.013},{.177,S*.046,-.04},.005);
			for (int I=0; I<6; ++I)
			{
				Block(I==1?4:1,{-.302+.025*I,S*.144,.056},{.013,.069,.01},FRotator(0,26*S,0));
			}
			for (int I=0; I<3+Kit; ++I)
			{
				const double A=-.099+.043*I;
				Block(2,{A,B+S*.067,.003},{.039,.033,.053});
				Block(1,{A,B+S*.084,.003},{.029,.004,.039});
				// Two lights in a recessed cargo lookout, separated by a mullion.
				for (double PaneOffset : {-.005,.005})
				{
					SlonkGlass::PaneAt(L,W,{A+PaneOffset,B+S*.086,.004},{.007,.002,.003});
				}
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
			FBox Bounds(ForceInit),Glazing(ForceInit);
			int RaiderEmitters=0;
			for (auto* Part : {H,G,W})
			{
				const auto& Mesh=Part->GetMeshRef();
				if (Part==G && Class==EStarshipClass::OrionPirate)
				{
					// Each boxed muzzle contributes two distinct lateral edges.
					TSet<int> Edges;
					for (int V : Mesh.VertexIndicesItr())
					{
						const FVector P=Mesh.GetVertex(V)/L;
						if (P.X>.15 && P.X<.25 && P.Z>.08)
						{
							Edges.Add(FMath::RoundToInt(P.Y*10000.));
						}
					}
					RaiderEmitters=Edges.Num()/2;
				}
				int Mask=0,Bad=0;
				for (int T : Mesh.TriangleIndicesItr())
				{
					const int Slot=Mesh.Attributes()->GetMaterialID()->GetValue(T);
					if (Small && Part==H && Slot==4)
					{
						const auto Tri=Mesh.GetTriangle(T);
						for (int I=0; I<3; ++I) { Glazing+=Mesh.GetVertex(Tri[I]); }
					}
					if (!(Mesh.GetTriArea(T)>.001) || Slot<0 || Slot>4) { ++Bad; }
					else { Mask|=1<<Slot; }
				}
				TestEqual(Key+TEXT(" invalid triangles"),Bad,0);
				TestEqual(Key+TEXT(" material coverage"),Mask,Part==H?31:1);
				for (int V : Mesh.VertexIndicesItr()) { Bounds+=Mesh.GetVertex(V); }
			}
			if (Class==EStarshipClass::OrionPirate)
			{
				const int Expected[]={4,6,2};
				TestEqual(Key+TEXT(" paired emitter banks"),RaiderEmitters,Expected[uint32(Seed)%3]);
			}
			if (Small)
			{
				TestTrue(Key+TEXT(" canopy glazing confined to cockpit"),Glazing.IsValid &&
					Glazing.Min.X>-.09*L && Glazing.Max.X<.17*L && Glazing.GetSize().X>.23*L &&
					Glazing.GetSize().Y<.115*L && Glazing.Min.Z>.04*L && Glazing.Max.Z>.13*L);
			}
			if (Class==EStarshipClass::OrionMerchant)
			{
				const double DeckHeight=(.142+.012*(uint32(Seed)%3))*L;
				TestTrue(Key+TEXT(" mast above wheelhouse"),Bounds.Max.Z>DeckHeight+.12*L &&
					Bounds.Max.Z<DeckHeight+.13*L);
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
