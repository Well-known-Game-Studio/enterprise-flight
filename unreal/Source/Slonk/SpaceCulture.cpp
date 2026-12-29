#include "SpaceCulture.h"
#include "Civilization.h"
#include "SpaceVessel.h"
#include "MeshPrims.h"
#include "DynamicMesh/DynamicMeshAttributeSet.h"
#include "Misc/AutomationTest.h"

namespace SlonkCulture
{
	using namespace SlonkMesh;

	int32 WorldKey(const FCivilization& People,int32 WorldSeed)
	{
		if (!People.bInhabited || People.bColonists || People.Age!=ETechAge::Starfaring) { return 0; }
		const int32 Family=People.IsOrganic()?2:int32(uint32(WorldSeed)%2);
		return 3*(1+int32(uint32(WorldSeed)%700000000))+Family;
	}

	int32 ContactKey(FName Group)
	{
		const int32 Key=int32(FCrc::StrCrc32(*Group.ToString().ToLower())&0x7fffffff);
		return Key?Key:1;
	}

	struct FIdentity
	{
		int32 Family,Arms;
		double Width,Hook;
		FLinearColor Body,Trim,Light,Ports;
	};

	static FIdentity Identity(int32 Key)
	{
		FRandomStream R(Key);
		const int32 Family=uint32(Key)%3;
		const FLinearColor Body[]={ {.72f,.685f,.55f},{.195f,.234f,.305f},{.115f,.435f,.37f} };
		const FLinearColor Trim[]={ {.72f,.35f,.083f},{.83f,.22f,.042f},{.55f,.83f,.54f} };
		const FLinearColor Light[]={ {.035f,.67f,1.f},{1.f,.265f,.015f},{.86f,.092f,1.f} };
		const int32 Next=(Family+1)%3;
		const float Blend=R.FRandRange(.01f,.36f);
		return {Family,2*R.RandRange(2,4),R.FRandRange(.88f,1.14f),R.FRandRange(-.32f,.32f),
			FMath::Lerp(Body[Family],Body[Next],Blend),FMath::Lerp(Trim[Family],Trim[Next],Blend),
			FMath::Lerp(Light[Family],Light[Next],Blend*.68f),FMath::Lerp(FLinearColor::White,Trim[Family],.46f)};
	}

	// Geometry is in fractions of ship length or orbital diameter. Both builders
	// use the same cross sections, collars, illuminated joints and radial rhythm.
	struct FYard
	{
		FIdentity Id;
		int32 Seed;
		double L;
		UDynamicMesh *H,*G,*W;
		const FVector X=FVector::ForwardVector,Y=FVector::RightVector,Z=FVector::UpVector;

		void Stamp(int32 First,int32 Slot)
		{
			auto& M=H->GetMeshRef();
			M.EnableAttributes();
			M.Attributes()->EnableMaterialID();
			for (int32 I=First; I<M.MaxTriangleID(); ++I) { M.Attributes()->GetMaterialID()->SetValue(I,Slot); }
		}

		void Spar(int32 Slot,FVector A,FVector B,double R)
		{
			CurrentMaterialID()=FMath::Max(0,Slot);
			CylinderBetween(Slot==-1?G:Slot==-2?W:H,A*L,B*L,R*L,Id.Family==1?6:16);
		}

		void Shell(int32 Slot,FVector A,FVector B,double Width,double Height)
		{
			const double Length=(B-A).Size();
			TArray<FVector2D> P;
			switch (Id.Family)
			{
			case 0: P=Scaled({{0,0},{.53,.028},{.87,.14},{1,.39},{.91,.66},{.58,.87},{.23,.97},{0,1}},1,Length); break;
			case 1: P=Scaled({{0,0},{.82,.006},{1,.092},{1,.55},{.71,.79},{.23,.986},{0,1}},1,Length); break;
			default: P=Scaled({{0,0},{.23,.056},{.52,.15},{.9,.29},{1,.41},{.96,.53},{.77,.69},{.33,.88},{0,1}},1,Length); break;
			}
			const int32 First=H->GetMeshRef().MaxTriangleID();
			CurrentMaterialID()=Slot;
			const FRotator Rot=FRotationMatrix::MakeFromZX(B-A,FMath::Abs((B-A).Z)>.99*Length?X:Z).Rotator();
			Revolve(H,FTransform(Rot,A*L,FVector(Height,Width,1)*L),MoveTemp(P),Id.Family==1?6:28);
			Stamp(First,Slot);
		}

		void Rim(FVector C,double Radius,double Thickness,int32 Slot)
		{
			const int32 First=H->GetMeshRef().MaxTriangleID();
			CurrentMaterialID()=FMath::Max(0,Slot);
			const double R=Radius,T=Thickness;
			RevolveZ(Slot<0?G:H,C*L,Scaled({{R-T,-T*.36},{R-.7*T,-T*.63},{R+.72*T,-T*.63},
				{R+T,-T*.31},{R+T,T*.31},{R+.72*T,T*.63},{R-.7*T,T*.63},{R-T,T*.36}},L,L),
				Id.Family==1?Id.Arms:72);
			if (Slot>=0) { Stamp(First,Slot); }
		}

		void Drive(FVector A,double R)
		{
			Spar(1,A+X*.015,A-X*.009,R);
			Spar(2,A-X*.008,A-X*.014,R*.88);
			Spar(-1,A-X*.013,A-X*.017,R*.68);
			Spar(1,A-X*.016,A-X*.018,R*.39);
			const int Count=Id.Family==1?6:Id.Arms;
			for (int I=0; I<Count; ++I)
			{
				const double T=2.*PI*I/Count;
				const FVector RimPoint=A+R*.94*(Y*FMath::Cos(T)+Z*FMath::Sin(T));
				Spar(2,RimPoint-X*.01,RimPoint+X*(Id.Family==2?.095:.052),R*.104);
			}
		}

		// Relief on a dark shield. The same radial glyph appears at both scales.
		void Crest(FVector C,double R)
		{
			Spar(1,C-Z*R*.45,C,R);
			Rim(C,R*.92,R*.09,2);
			const FVector Face=C+Z*R*.04;
			const int N=Id.Arms/2+1;
			const double Phase=Id.Family*PI/6;
			for (int I=0; I<N; ++I)
			{
				const double A=Phase+2.*PI*I/N;
				const FVector U(FMath::Cos(A),FMath::Sin(A),0),V(-U.Y,U.X,0);
				const FVector Elbow=Face+R*(U*.54+V*Id.Hook);
				Spar(2,Face+U*R*.19,Elbow,R*.073);
				Spar(2,Elbow,Face+U*R*.78,R*.071);
			}
			Spar(-1,C,C+Z*R*.12,R*.2);
		}

		void Bridge()
		{
			const FVector Deck=X*.072+Z*.117;
			Shell(1,Deck-X*.118,Deck+X*.13,.064,.029);
			Shell(0,Deck-X*.103+Z*.015,Deck+X*.114+Z*.016,.058,.025);
			for (int J=-4; J<=4; ++J)
			{
				const FVector P=Deck+Y*(.009*J)+X*(.106-.002*J*J);
				Spar(-2,P-X*.025,P+X*.009,.003);
			}
			Crest(Deck+Z*.043,.039);
		}

		void Equipment(int Kit,FVector V,double Beam)
		{
			if (Kit==0)
			{
				// Flared shoulders with paired recessed emitter rails.
				const FVector A=V*Beam-X*.19,B=V*(Beam+.10)+X*.12;
				Shell(0,A,B,.069,.037);
				Shell(2,A+Z*.022,B+Z*.008,.031,.019);
				for (double S : {-1.,1.})
				{
					const FVector P=B+V*(S*.015)-X*.052;
					Spar(1,P-X*.063,P+X*.13,.012);
					Spar(2,P+X*.08,P+X*.123,.014);
					Spar(-1,P+X*.13,P+X*.135,.008);
				}
			}
			else if (Kit==1)
			{
				// Low slung cargo cradles with three independent canisters.
				for (int J=-1; J<=1; ++J)
				{
					const FVector P=V*Beam+X*(J*.181-.042)-Z*.087;
					Spar(1,P,P+Z*.092,.045);
					Spar(0,P-X*.083,P+X*.083,.076);
					for (double S : {-1.,1.})
					{
						const FVector End=P+X*(S*.066);
						Spar(2,End-X*.007,End+X*.007,.081);
						Spar(1,P+X*(S*.082),P+X*(S*.088),.052);
					}
					Spar(1,P+V*.067,P+V*.082,.029);
					Spar(-2,P+V*.081,P+V*.084,.013);
				}
			}
			else
			{
				// Twin instrument arms and outboard receiver heads.
				const FVector P=V*(Beam+.091)+X*.226;
				Shell(0,V*Beam-X*.055,P,.036,.031);
				Shell(2,P-X*.082,P+X*.069,.041,.034);
				Spar(1,P+X*.033,P+X*.148,.009);
				Spar(-1,P+X*.144,P+X*.156,.011);
				Spar(2,V*Beam-X*.183,Z*.176-X*.192,.012);
			}
		}

		void SurveyArray()
		{
			const FVector A=Z*.176-X*.192;
			Spar(1,-X*.192,A,.028);
			Spar(2,A-Z*.019,A+Z*.015,.047);
			Rim(A,.116,.013,0);
			Rim(A,.102,.005,-1);
			for (int J=0; J<Id.Arms; ++J)
			{
				const double Angle=2.*PI*J/Id.Arms;
				const FVector U(FMath::Cos(Angle),FMath::Sin(Angle),0);
				Spar(2,A,A+U*.118,.005);
				Spar(1,A+U*.115,A+U*.115+Z*.042,.004);
				Spar(-2,A+U*.115+Z*.041,A+U*.115+Z*.049,.004);
			}
		}

		void Habitat(FVector C,FVector U,FVector V,double Height,int I)
		{
			// Habitation decks face outward. Keep the axial docking throat clear.
			for (double Sign : {-1.,1.})
			{
				const FVector D=C+Z*Sign*(Height*.54);
				Spar(1,D-Z*.012,D+Z*.012,.078);
				Rim(D+Z*.012,.076,.007,0);
				Rim(D-Z*.012,.076,.007,2);
				for (int J=0; J<18; ++J)
				{
					const double A=J*(2.*PI/18.);
					const FVector Out=U*FMath::Cos(A)+V*FMath::Sin(A);
					Spar((J+I)%5==0?2:-2,D+Out*.063,D+Out*.085,.0036);
				}
			}
			const FVector Face=C+U*.099;
			Spar(0,Face-U*.05,Face,.042);
			Spar(1,Face,Face+U*.009,.036);
			Spar(2,Face+U*.008,Face+U*.013,.027);
			Spar(1,Face+U*.012,Face+U*.014,.022);
			for (double S : {-1.,1.})
			{
				const FVector Guide=Face+V*(S*.032);
				Spar(2,Guide-U*.02,Guide+U*.025,.005);
				Spar(-1,Guide+U*.024,Guide+U*.029,.005);
				const FVector A=U*.252+V*(S*.048)-Z*.051;
				Spar(1,U*.18,A,.013);
				Shell(I%2?0:2,A-U*.066,A+U*.069,.029,.03);
				Spar(1,A-U*.01,A+U*.003,.033);
			}
		}

		void Ship()
		{
			const int32 Kit=uint32(Seed)%3;
			const double B=(.174+.043*Kit)*Id.Width;
			const double Ht=Id.Family==1?.089:.074;
			Shell(0,-X*.482,X*.5,.105*Id.Width,Ht);
			Drive(-X*.482,.053);
			Bridge();
			if (Kit==2) { SurveyArray(); }
			Shell(1,-X*.205+Z*.043,X*.319+Z*.052,.076,.058);
			Shell(2,-X*.16+Z*.065,X*.284+Z*.075,.063,.047);
			Shell(0,-X*.074+Z*.084,X*.225+Z*.09,.052,.038);
			for (int I=0; I<Id.Arms; ++I)
			{
				const double At=-.28+.025*I;
				Spar(I%3==0?2:1,X*At,X*(At+.011),Ht+.011);
			}
			if (Id.Family==0)
			{
				const FVector Center=-X*.042;
				const double Radius=B+.086;
				Rim(Center,Radius,.026,0);
				Rim(Center,Radius+.025,.006,-1);
				Rim(Center,Radius-.033,.01,2);
				if (Kit==2) { Rim(Center,Radius-.068,.014,0); }
				for (int I=0; I<Id.Arms; ++I)
				{
					const double A=2.*PI*I/Id.Arms;
					const FVector U(FMath::Cos(A),FMath::Sin(A),0);
					Shell(2,Center+U*(Radius-.092),Center+U*(Radius+.036),.015,.021);
				}
			}
			for (double Sign : {-1.,1.})
			{
				const FVector V=Y*Sign;
				const FVector Root=V*B;
				Equipment(Kit,V,B);
				if (Id.Family==1)
				{
					const FVector Shoulder=Root-X*.245;
					for (int J=0; J<4; ++J)
					{
						const FVector A=Shoulder+X*(.036*J)+Z*.038;
						Spar(J==0?2:1,A-V*.039,A+V*.035,.009);
					}
					if (Kit!=0)
					{
						const FVector Peak=Shoulder+Z*(Kit==1?.126:.078);
						Shell(2,Shoulder+X*.18,Peak,.018,.045);
						Shell(0,Shoulder+X*.195,Peak+Z*.009,.024,.036);
						Spar(-1,Peak,Peak+X*.035,.008);
					}
				}
				if (Id.Family==1)
				{
					// Swept, stepped vanes with a contrasting leading edge.
					for (int J=0; J<=Kit; ++J)
					{
						const FVector A=V*(B-.05*J)-X*(.36-.02*J)+Z*(.032*J);
						const FVector Tip=X*(.227+.054*J)+V*.039;
						Shell(2,A,Tip,.079,.037);
						Shell(0,A+Z*.012,Tip-X*.048+Z*.009,.076,.036);
					}
				}
				else if (Id.Family==2)
				{
					for (double Up : {-1.,1.})
					{
						const FVector Tip=Root*.96-X*(.34+.046*Kit)+Z*Up*(.107+.032*Kit);
						const FVector Stem=X*.29+V*.038;
						Shell(0,Stem,Tip,.097,.036);
						Shell(2,Stem+Z*(Up*.023),Tip+Z*(Up*.008),.043,.018);
						Spar(-1,Tip,Tip+X*.046,.011);
					}
				}
				Shell(1,V*.023+X*.064,Root-X*.175,.054,.041);
				const FVector Tail=Root-X*(.303+.059*Kit);
				Shell(0,Tail,Root+X*(Id.Family==1?.31:.171),.055,.052);
				Drive(Tail,.037);
				Spar(2,Tail+X*.092,Tail+X*.119,.056);
				Spar(-1,Tail+X*.12,Tail+X*.13,.055);
				for (int I=0; I<Id.Arms; ++I)
				{
					const FVector P=V*.069+Z*.038+X*(.035+I*.021);
					Spar(-2,P-V*.015,P+V*.032,.004);
				}
				Spar(-1,Root+Z*.049-X*.136,Root+Z*.049-X*.035,.005);
			}
		}

		void Station()
		{
			const int32 Kit=uint32(Seed)%3;
			const double R=.396;
			Shell(1,-Z*.321,Z*.301,.089,.089);
			Shell(0,-Z*.212,Z*.241,.15,.15);
			Shell(2,Z*.131,Z*.302,.087,.087);
			Spar(1,Z*.22,Z*.306,.051);
			Crest(Z*.322,.067);
			for (int I=-2; I<=2; ++I)
			{
				const double At=.031*I;
				Rim(Z*At,.151,.016,I==0?2:0);
				Rim(Z*(At+.011),.156,.004,-1);
			}
			if (Id.Family!=2)
			{
				Rim({},R,.048,0);
				Rim({},R+.046,.007,-1);
				Rim({},R-.054,.014,2);
				if (Id.Family==0)
				{
					Rim(Z*.118,.253,.029,0);
					Rim(Z*.118,.28,.005,-1);
					Rim(-Z*.082,.32,.019,2);
				}
			}
			for (int I=0; I<Id.Arms; ++I)
			{
				const double A=2.*PI*I/Id.Arms;
				const FVector U(FMath::Cos(A),FMath::Sin(A),0),V(-U.Y,U.X,0);
				const FVector C=U*R;
				const double Reach=(I%2?.117:.18)+.024*Kit;
				Shell(1,U*.062,C+U*.032,.047,.043);
				Shell(0,U*.09+Z*.023,C+Z*.019,.038,.032);
				Spar(2,U*.091-Z*.162,C-Z*.017,.012);
				if (Id.Family==0)
				{
					Spar(1,U*.11+Z*.088,U*.269+Z*.118,.019);
					Spar(0,U*.318-Z*.082,C,.013);
				}
				if (Id.Family==2)
				{
					for (double S : {-1.,1.})
					{
						const FVector Tip=C+V*.108+Z*(S*Reach);
						Shell(0,Z*(S*.087)+U*.05,Tip,.111*Id.Width,.058);
						Shell(2,Z*(S*.133)+U*.077,Tip,.055,.027);
						Spar(-1,Tip,Tip-U*.042,.009);
					}
				}
				const double Height=Id.Family==1?Reach*1.42:Reach*.74;
				if (Id.Family==1)
				{
					for (double S : {-1.,1.})
					{
						const FVector Belt=C+Z*(Height*.41*S);
						Spar(1,Belt-Z*.012,Belt+Z*.012,.089);
						Spar(-1,Belt-Z*.003,Belt+Z*.003,.091);
						Spar(2,Belt+Z*.009,Belt+Z*.016,.09);
					}
				}
				Shell(0,C-Z*Height,C+Z*Height,.084*Id.Width,.084*Id.Width);
				Spar(1,C-Z*.027,C+Z*.027,.091);
				Spar(2,C+Z*.022,C+Z*.034,.092);
				Spar(-1,C-Z*.008,C+Z*.008,.093);
				Habitat(C,U,V,Height,I);
				Spar(-2,C+Z*(Height-.013),C+Z*(Height+.007),.012);
				for (int J=-2; J<=2; ++J)
				{
					const FVector Port=C+V*(J*.016)-Z*.017;
					Spar(-2,Port+U*.066,Port+U*.093,.0035);
				}
			}
		}
	};

	void Build(ASpaceVessel& Vessel,bool Station,UDynamicMesh* Hull,UDynamicMesh* Cool,UDynamicMesh* Warm)
	{
		TGuardValue<int32> Guard(CurrentMaterialID(),0);
		const auto Id=Identity(Vessel.CivilizationSeed);
		Vessel.HullColor=Id.Body;
		Vessel.HullAccentColors={FLinearColor(.036f,.051f,.079f),Id.Trim};
		Vessel.GlowColor=Id.Light;
		Vessel.WarmGlowColor=Id.Ports;
		Vessel.HullMetallic=Id.Family==2?.19f:.48f;
		Vessel.HullRoughness=Id.Family==1?.49f:.34f;
		FYard Yard{Id,Vessel.Seed,Vessel.SizeCm,Hull,Cool,Warm?Warm:Cool};
		if (Station) { Yard.Station(); } else { Yard.Ship(); }
	}
}

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSpaceCultureTest,"Slonk.Vessel.SpaceCulture",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FSpaceCultureTest::RunTest(const FString&)
{
	using namespace SlonkCulture;
	FCivilization Civ;
	TestEqual(TEXT("empty world"),WorldKey(Civ,15),0);
	Civ.bInhabited=true;
	TestEqual(TEXT("prewarp"),WorldKey(Civ,15),0);
	Civ.Age=ETechAge::Starfaring;
	TestEqual(TEXT("constructed"),WorldKey(Civ,15)%3,1);
	Civ.Organic=.91f;
	TestEqual(TEXT("organic"),WorldKey(Civ,15)%3,2);
	Civ.bColonists=true;
	TestEqual(TEXT("colony"),WorldKey(Civ,15),0);
	TestEqual(TEXT("contact key"),ContactKey(TEXT("Vela")),ContactKey(TEXT("vela")));
	for (int32 Key : {42,43,44,-17})
	{
		const auto Id=Identity(Key);
		TestTrue(TEXT("repeat identity"),Id.Light==Identity(Key).Light && Id.Arms==Identity(Key).Arms && Id.Hook==Identity(Key).Hook);
		for (int32 I=0; I<6; ++I)
		{
			TGuardValue<int32> Restore(SlonkMesh::CurrentMaterialID(),0);
			FYard Yard{Id,I,36000.,NewObject<UDynamicMesh>(),NewObject<UDynamicMesh>(),NewObject<UDynamicMesh>()};
			if (I>=3) { Yard.Station(); } else { Yard.Ship(); }
			int32 Bad=0;
			TestTrue(TEXT("equipment or habitat lighting"),Yard.W->GetMeshRef().TriangleCount()>300);
			FBox Bounds(ForceInit);
			for (auto* Part : {Yard.H,Yard.G,Yard.W})
			{
				const auto& Mesh=Part->GetMeshRef();
				int32 Mask=0;
				for (int32 T : Mesh.TriangleIndicesItr())
				{
					const int32 Slot=Mesh.Attributes()->GetMaterialID()->GetValue(T);
					if (Slot<0 || Slot>2 || !(Mesh.GetTriArea(T)>.001)) { ++Bad; }
					else { Mask|=1<<Slot; }
				}
				for (int32 V : Mesh.VertexIndicesItr()) { Bounds+=Mesh.GetVertex(V)/Yard.L; }
				TestEqual(TEXT("material coverage"),Mask,Part==Yard.H?7:1);
			}
			TestEqual(TEXT("triangle quality"),Bad,0);
			TestTrue(TEXT("nominal scale"),FMath::Abs(Bounds.GetSize().X-1.)<(I>=3?.07:.003));
		}
	}
	return true;
}
#endif
