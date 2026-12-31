#include "SpaceCulture.h"
#include "Civilization.h"
#include "SpaceVessel.h"
#include "MeshPrims.h"
#include "CabinGlass.h"
#include "DynamicMesh/DynamicMeshAttributeSet.h"
#include "Misc/AutomationTest.h"

namespace SlonkCulture
{
	using namespace SlonkMesh;

	int32 WorldKey(const FCivilization& People,int32 WorldSeed)
	{
		if (!People.bInhabited || People.bColonists || People.Age!=ETechAge::Starfaring) { return 0; }
		// Use the species rather than traffic order to tie a local encounter
		// to its orbital. Preserve anonymous worlds' original seed mapping.
		if (!People.Species.IsEmpty())
		{
			const uint32 Hash=FCrc::StrCrc32(*People.Species.ToLower());
			const int32 BaseKey=3*(1+int32(Hash%700000000));
			if (People.IsOrganic()) { return BaseKey+2; }
			switch (People.Massing)
			{
			case EMassing::Stacked: return -(BaseKey+1); // Foundry
			case EMassing::Hanging: return -(BaseKey+2); // Kestra
			case EMassing::Buried: return BaseKey+1; // Bastion
			default: break;
			}
			if (People.Figure==ETownFigure::Hex) { return -BaseKey; }
			if (People.Figure==ETownFigure::Rings) { return BaseKey; }
			WorldSeed=int32(Hash&0x7fffffff);
		}
		const int32 Family=People.IsOrganic()?2:int32(uint32(WorldSeed)%2);
		const int32 Base=3*(1+int32(uint32(WorldSeed)%700000000));
		if (!People.IsOrganic() && (uint32(WorldSeed)/2)%5<3)
		{
			return -(Base+int32((uint32(WorldSeed)/2)%5));
		}
		return Base+Family;
	}

	int32 ContactKey(FName Group,const FCivilization* Local)
	{
		if (Local && !Local->Species.IsEmpty() && Group==FName(*Local->Species))
		{
			const int32 LocalKey=WorldKey(*Local,0);
			if (LocalKey) { return LocalKey; }
		}
		const int32 Key=int32(FCrc::StrCrc32(*Group.ToString().ToLower())&0x7fffffff);
		return Key==0?1:((Key&0x10000)?-Key:Key);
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
		const int32 Family=FamilyIndex(Key);
		const FLinearColor Body[]={ {.72f,.685f,.55f},{.195f,.234f,.305f},{.115f,.435f,.37f},
			{.24f,.20f,.69f},{.74f,.68f,.54f},{.48f,.062f,.10f} };
		const FLinearColor Trim[]={ {.72f,.35f,.083f},{.83f,.22f,.042f},{.55f,.83f,.54f},
			{.62f,.78f,.98f},{.85f,.32f,.031f},{.91f,.73f,.42f} };
		const FLinearColor Light[]={ {.035f,.67f,1.f},{1.f,.265f,.015f},{.86f,.092f,1.f},
			{.15f,.94f,1.f},{.08f,.57f,1.f},{.62f,1.f,.09f} };
		const int32 Next=3*(Family/3)+(Family+1)%3;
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
			const int Sides=(Id.Family==1 || Id.Family==3)?6:16;
			CylinderBetween(Slot==-1?G:Slot==-2?W:H,A*L,B*L,R*L,Sides);
		}

		void Porthole(FVector A,FVector B,double R)
		{
			SlonkGlass::Port(W,A*L,B*L,R*L,(Id.Family==1 || Id.Family==3)?6:16);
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

		void Rim(FVector C,double Radius,double Thickness,int32 Slot,FQuat Rotation=FQuat::Identity)
		{
			const int32 First=H->GetMeshRef().MaxTriangleID();
			CurrentMaterialID()=FMath::Max(0,Slot);
			const double R=Radius,T=Thickness;
			Revolve(Slot<0?G:H,FTransform(Rotation,C*L),Scaled({{R-T,-T*.36},{R-.7*T,-T*.63},{R+.72*T,-T*.63},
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
				// Inlay follows the raised emblem on the command deck.
				const FVector Lift=Z*R*.066;
				Spar(-1,Face+U*R*.23+Lift,Elbow+Lift,R*.04);
				Spar(-1,Elbow+Lift,Face+U*R*.75+Lift,R*.04);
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
				Porthole(P-X*.025,P+X*.009,.003);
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
					if ((J+I)%5==0) { Spar(2,D+Out*.063,D+Out*.085,.0036); }
					else { Porthole(D+Out*.063,D+Out*.085,.0036); }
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

		void Block(int Slot,FVector C,FVector D,FVector Out=FVector::ZeroVector)
		{
			CurrentMaterialID()=FMath::Max(Slot,0);
			if (Slot==-2) { SlonkGlass::Pane(W,C*L,D*L,{},false,Out); }
			else { Box(Slot==-1?G:H,C*L,D*L); }
		}

		// A ribbed annular drive. Each race has a ceramic outer lip and a
		// luminous inner edge. Keep all three in the same local plane.
		void Race(FVector C,double R,double T,FQuat Rotation,int Count)
		{
			Rim(C,R,T,0,Rotation);
			Rim(C,R-.99*T,T*.19,-1,Rotation);
			Rim(C,R+T,T*.16,2,Rotation);
			for (int I=0; I<Count; ++I)
			{
				const double A=2.*PI*I/Count;
				const FVector U=Rotation.RotateVector({FMath::Cos(A),FMath::Sin(A),0});
				const FVector P=C+U*R;
				Spar(1,P-U*T*1.16,P+U*T*1.21,T*.73);
				Spar(-1,P+U*T*1.2,P+U*T*1.25,T*.48);
				// Paired index marks on the shoulders of each race bearing.
				const FVector Up=Rotation.RotateVector(Z);
				for (double S : {-1.,1.})
				{
					const FVector Mark=P+Up*(S*T*.72);
					Spar(-1,Mark-U*T*.68,Mark+U*T*.64,T*.135);
				}
			}
		}

		void HaloDrive(int Kit,double B)
		{
			if (Kit==0)
			{
				// Canted paired drives meet over the keel.
				for (double S : {-1.,1.})
				{
					const FVector C=-X*.115+Y*S*B;
					const FQuat Q(X,S*.49);
					Race(C,.187,.021,Q,Id.Arms*2);
					Shell(2,C-X*.195,C+X*.186,.029,.031);
					Shell(0,C-X*.13,X*.145,.044,.042);
				}
			}
			else if (Kit==1)
			{
				for (double A : {-.255,.126})
				{
					const FVector C=X*A-Z*.039;
					Race(C,B+.104,.024,FQuat(Y,PI*.5),Id.Arms*3);
					Spar(2,C-Z*(B+.09),C+Z*(B+.09),.012);
				}
			}
			else
			{
				Race(-X*.038,B+.108,.024,FQuat::Identity,Id.Arms*4);
				Race(-X*.038,B+.045,.012,FQuat::Identity,Id.Arms*2);
				for (double S : {-1.,1.})
				{
					Shell(2,-X*.038+Y*S*B,-X*.038+Y*S*(B+.118),.017,.018);
				}
			}
		}

		void BastionWing(int Kit,FVector V,double B)
		{
			// Stagger the armor joints and shorten the nose of the cargo chassis.
			const double Aft=Kit==0?-.444:-.33;
			const double Tip=Kit==0?.403:Kit==1?.117:.29;
			const double Span=B+(Kit==0?.182:Kit==1?.082:.067);
			CurrentMaterialID()=1;
			Extrude(H,{},X,V,Scaled({{Aft,.032},{Aft,Span*.72},{Aft+.099,Span},
				{-.084,Span},{Tip,.086},{Tip,.032}},L,L),L*.058);
			FRandomStream R(Seed);
			for (int J=0; J<5; ++J)
			{
				const double T=J*.18;
				const double Offset=R.FRandRange(.008f,.042f);
				const FVector Start=X*(Aft+Offset+.09*T)+V*(.065+T*(Span-.065));
				const FVector End=X*FMath::Lerp(Tip,-.09,T)+V*(.069+T*(Span-.069));
				Shell(J==3?2:0,Start,End,Span*.115,.044+.022*(1.-T));
				for (int K=0; K<3; ++K)
				{
					const FVector Rib=Start+X*(.031+.019*K);
					Spar(1,Rib-Z*.034,Rib+Z*.047,.009);
					if (K!=1) { Spar(-1,Rib+Z*.046,Rib+Z*.049,.006); }
				}
			}
			if (Kit==0)
			{
				Drive(X*Aft+V*B,.049);
				Shell(0,V*B-X*.35,V*.16+X*.383,.049,.054);
				Spar(-1,V*.16+X*.32,V*.16+X*.393,.011);
			}
			else if (Kit==1)
			{
				for (int I=0; I<3; ++I)
				{
					const FVector P=X*(I*.164-.214)+V*B-Z*.098;
					Block(1,P+Z*.045,{.135,.137,.137});
					Block(0,P,{.153,.171,.134});
					for (double S : {-1.,1.})
					{
						Block(2,P+X*S*.056,{.012,.177,.142});
					}
					Block(1,P+V*.085,{.081,.005,.07});
					for (int J=-1; J<=1; ++J) { Block(-2,P+V*.089+X*.022*J,{.007,.004,.042},V); }
				}
			}
			else
			{
				const FVector End=-X*.327+V*(B+.169);
				Shell(2,V*B,End,.041,.027);
				Block(0,End,{.23,.034,.045});
				for (int J=0; J<6; ++J)
				{
					const FVector P=End+X*(.038*J-.093);
					Spar(1,P,P+V*.085,.007);
					Spar(-1,P+V*.085,P+V*.098,.006);
				}
			}
		}

		// The tapered luminous vein sits on the rounded outer ridge of
		// a Bloom petal. Follow the same stations as the shell profile.
		void Vein(FVector Start,FVector End,double Height,double Sign)
		{
			const FVector Up=FRotationMatrix::MakeFromZX(End-Start,Z).GetUnitAxis(EAxis::X)*Sign;
			const FVector A=FMath::Lerp(Start,End,.29)+Up*(.90*Height);
			const FVector B=FMath::Lerp(Start,End,.41)+Up*Height;
			const FVector C=FMath::Lerp(Start,End,.53)+Up*(.96*Height);
			const FVector D=FMath::Lerp(Start,End,.69)+Up*(.77*Height);
			Spar(-1,A,B,.0028);
			Spar(-1,B,C,.0034);
			Spar(-1,C,D,.0021);
		}

		void BloomWing(int Kit,FVector V,double B)
		{
			const FVector Stem=X*.309+V*.028;
			for (double S : {-1.,1.})
			{
				const FVector Tip=Kit==0?V*(B+.253)-X*.322+Z*S*.079:
					Kit==1?V*B-X*.414+Z*S*.105:V*(B+.089)-X*.196+Z*S*.225;
				Shell(0,Stem,Tip,Kit==0?.133:.091,.046);
				Shell(2,Stem+Z*(S*.025),Tip+Z*(S*.006),.039,.026);
				Vein(Stem+Z*(S*.025),Tip+Z*(S*.006),.026,S);
				const FVector Axis=(Stem-Tip).GetSafeNormal();
				Spar(-1,Tip,Tip+Axis*.064,.009);
				if (Kit==0)
				{
					Shell(0,V*.104-X*.285,Tip,.055,.033);
					Shell(2,Tip,Tip+X*.138,.023,.017);
				}
			}
			if (Kit==1)
			{
				// Fruit-like sacs nestled between two trailing tendrils.
				for (int J=-1; J<=1; ++J)
				{
					const FVector P=V*(B+.032)+X*(.199*J-.023);
					const FVector Axis=(V*.29-Z+X*.21).GetSafeNormal();
					const double Length=J==0?.25:.202;
					Shell(2,P-Axis*.054,P+Axis*Length,.093,.087);
					Shell(0,P-Axis*.013,P+Axis*(Length+.007),.099,.092);
					Shell(2,P+V*.063,P+Axis*Length,.023,.052);
					Spar(-1,P+Axis*(Length-.022),P+Axis*(Length+.01),.013);
				}
			}
			else if (Kit==2)
			{
				const FVector Tip=X*.419+V*(B+.065);
				Shell(0,V*B-X*.179,Tip,.069,.034);
				Shell(2,V*B+Z*.032,Tip,.025,.015);
				Spar(-1,Tip,Tip-X*.047,.009);
			}
		}

		// A faceted double-terminated crystal with a narrow luminous growth band.
		void Crystal(FVector A,FVector B,double R,int Slot=0)
		{
			const double Length=(B-A).Size();
			const FVector Axis=(B-A)/Length;
			const int First=H->GetMeshRef().MaxTriangleID();
			const FQuat Q=FRotationMatrix::MakeFromZ(Axis).ToQuat();
			Revolve(H,FTransform(Q,A*L),Scaled({{0,0},{R*.86,.16},{R,.28},
				{R*.92,.68},{R*.69,.79},{0,1}},L,Length*L),6);
			Stamp(First,Slot);
			const FVector Base=A+Axis*Length*.27;
			Spar(1,Base-Axis*.013,Base+Axis*.013,R*1.035);
			Spar(-1,Base-Axis*.004,Base+Axis*.004,R*1.052);
			for (int J=0; J<3; ++J)
			{
				const double Angle=2.*PI*J/3;
				const FVector Edge=Q.RotateVector({FMath::Cos(Angle),FMath::Sin(Angle),0});
				Spar(2,Base+Edge*R,A+Axis*Length*.686+Edge*R*.923,R*.042);
				// Short cyan facets, set into alternate edges above the growth band.
				Spar(-1,A+Axis*Length*.31+Edge*R*1.035,A+Axis*Length*.48+Edge*R*.998,R*.028);
			}
		}

		void Ports(FVector C,FVector U,FVector V,int Count)
		{
			for (int J=0; J<Count; ++J)
			{
				const FVector P=C+V*((J-.5*(Count-1))*.014);
				Porthole(P-U*.017,P+U*.003,.0036);
			}
		}

		void Prism(int Kit,bool Orbital,FRandomStream& R)
		{
			const int Count=Id.Arms+2*Kit;
			const double Tilt=R.FRandRange(.08,.26);
			if (Orbital)
			{
				Crystal(-Z*.39,Z*.332,.132);
				Spar(1,Z*.252,Z*.323,.042);
				Spar(-1,Z*.291,Z*.303,.048);
				for (int J=0; J<3; ++J)
				{
					const FVector Band=-Z*(.095+.024*J);
					Rim(Band,.132,.011,2);
					Rim(Band-Z*.008,.135,.004,-1);
				}
				Rim({},.166,.043,1);
				Rim(Z*.023,.172,.013,2);
				Crest(Z*.338,.056);
				for (int J=0; J<Count; ++J)
				{
					const double A=J*2.*PI/Count;
					const FVector U(FMath::Cos(A),FMath::Sin(A),0),V(-U.Y,U.X,0);
					const FVector Root=U*.27;
					const double Ht=J%2?-.19:Tilt;
					Crystal(U*.07,U*.493,.069,J%2?0:2);
					Crystal(Root-Z*Ht*.36,Root+U*.083+Z*Ht*1.43,.049);
					Crystal(Root,Root+V*.111-Z*Ht*.68,.031,2);
					Spar(1,U*.166,U*.23,.072);
					Ports(U*.208+Z*.066,Z,V,8);
				}
				return;
			}
			Crystal(-X*.482,X*.5,.105);
			Drive(-X*.482,.066);
			Bridge();
			for (double S : {-1.,1.})
			{
				const FVector V=Y*S;
				const int N=2+Kit+Id.Arms/4+int((uint32(Seed)/3)%2);
				for (int J=0; J<N; ++J)
				{
					const double T=double(J)/(N-1);
					const FVector Base=X*(.25-.48*T)+V*.043;
					const FVector Tip=Base-X*(.34-.148*T)+V*(.16+.20*T)*Id.Width*(N%2?.81:1.)+
						Z*((J%2?-1.:1.)*(.03+Tilt*(Kit==2?.77:.31)));
					Crystal(Base,Tip,.063-.021*T,J==N-1?2:0);
				}
				if (Kit==1)
				{
					for (int J=0; J<3; ++J)
					{
						const FVector A=X*(.15*J-.18)+V*.086;
						Crystal(A,A+V*.091-Z*.226,.071,2);
					}
				}
				if (Kit==0)
				{
					if ((uint32(Seed)/3)%2)
					{
						// Forked interceptor with a crown of opposing crystals.
						Crystal(-X*.201+V*.068,X*.451+V*.288,.071,2);
						Crystal(-X*.128+V*.039,-X*.282+V*.143+Z*.257,.063);
						Crystal(X*.085+V*.055,X*.193+V*.193-Z*.149,.044);
					}
					else { Crystal(-X*.242+V*.085,X*.41+V*.147,.052,2); }
				}
				if (Kit==2) { Crystal(-X*.103+V*.061,-X*.299+V*.136+Z*.255,.043); }
				Ports(X*.041+V*.103,V,X,9);
			}
		}

		// Standardized pressure modules with a raised frame and recessed service door.
		void Module(FVector C,int Panel)
		{
			Block(1,C,{.137,.118,.107});
			Block(Panel,C,{.119,.128,.119});
			for (double S : {-1.,1.})
			{
				Block(2,C+X*S*.049,{.009,.132,.125});
				Block(1,C+Y*S*.065,{.071,.005,.048});
				for (int J=-2; J<=2; ++J)
				{
					Block(-2,C+Y*S*.068+X*.012*J,{.006,.003,.013},Y*S);
				}
			}
			Block(1,C+Z*.061,{.054,.067,.005});
			Block(2,C+Z*.065,{.039,.042,.004});
			for (double S : {-1.,1.})
			{
				Block(-1,C+Z*.064+X*.049*S,{.005,.054,.004});
				Block(-1,C+Y*.068*S-Z*.018,{.049,.003,.003});
			}
		}

		void Girder(FVector A,FVector B,FVector Offset,int Bays)
		{
			for (double S : {-1.,1.}) { Spar(1,A+Offset*S,B+Offset*S,.011); }
			for (int J=0; J<Bays; ++J)
			{
				const FVector P=FMath::Lerp(A,B,double(J)/Bays);
				const FVector Q=FMath::Lerp(A,B,double(J+1)/Bays);
				Spar(2,P+Offset,Q-Offset,.006);
				Spar(2,P-Offset,Q+Offset,.006);
			}
		}

		void Foundry(int Kit,bool Orbital,FRandomStream& R)
		{
			const int N=3+int((uint32(Seed)/3)%3);
			if (Orbital)
			{
				const int Levels=3+Kit;
				const double Top=(Levels-1)*.083;
				Spar(1,-Z*(Top+.093),Z*(Top+.09),.072);
				// Power buses and pressure tanks flank the modular stack.
				for (double S : {-1.,1.})
				{
					const FVector D=(X+Y)*S*.081;
					Spar(2,D-Z*(Top+.069),D+Z*(Top+.065),.017);
					for (int J=0; J<Levels-1; ++J)
					{
						const FVector A=D+Z*(J*.166-Top+.083);
						Spar(1,A-D,A,.014);
						Spar(0,A-Z*.06,A+Z*.06,.034);
						Spar(2,A-Z*.038,A-Z*.029,.037);
					}
				}
				Crest(Z*(Top+.098),.065);
				for (int J=0; J<Levels; ++J)
				{
					const FVector C=Z*(J*.166-Top);
					const FVector U=J%2?Y:X,V=J%2?X:Y;
					Rim(C,.085,.022,2);
					Rim(C+Z*.016,.087,.006,-1);
					Girder(C-U*.451,C+U*.451,Z*.038,11);
					for (double S : {-1.,1.})
					{
						Module(C+U*S*.421,0);
						const FVector Dock=C+U*S*.481;
						Spar(1,Dock,Dock+U*S*.018,.044);
						Spar(-1,Dock+U*S*.016,Dock+U*S*.021,.036);
						Spar(1,Dock+U*S*.019,Dock+U*S*.023,.03);
						if (J==Levels-1)
						{
							Girder(C+U*S*.412,C+U*S*.412+Z*.118,V*.022,3);
							Block(2,C+U*S*.412+Z*.125,{.076,.076,.022});
							Spar(-1,C+U*S*.412+Z*.135,C+U*S*.412+Z*.144,.014);
						}
						for (int K=0; K<1+(N+J)%2; ++K)
						{
							const FVector P=C+U*S*(.173+.148*K);
							Module(P,(K+J)%2?2:0);
							Spar(1,P+V*.046,P+V*.142,.032);
							Spar(2,P+V*.134,P+V*.151,.036);
							Spar(-1,P+V*.15,P+V*.154,.023);
						}
					}
				}
				return;
			}
			Girder(-X*.442,X*.444,Z*.041,12);
			Module(-X*.41,0);
			Module(X*.429,0);
			Drive(-X*.482,.053);
			Block(1,X*.49,{.02,.085,.076});
			Block(-1,X*.498,{.003,.061,.012});
			Module(X*.069,2);
			Block(1,X*.069+Z*.078,{.106,.115,.046});
			Bridge();
			for (double S : {-1.,1.})
			{
				const FVector V=Y*S;
				const double Beam=(Kit==1?.184:Kit==0 && N==3?.248:R.FRandRange(.134,.181))*Id.Width;
				const FVector Tail=V*Beam-X*.425;
				Girder(-X*.325,Tail+X*.087,Z*.034,3);
				Spar(0,Tail,Tail+X*.184,.063);
				Drive(Tail,.06);
				for (int J=0; J<4; ++J)
				{
					const FVector A=Tail+X*(.029+.04*J);
					Spar(J==1?-1:1,A,A+X*.012,.067);
				}
				Girder(V*Beam-X*.294,V*Beam+X*.317,Z*.031,8);
				Girder(X*.222,X*.222+V*Beam,Z*.027,3);
				if (Kit==1)
				{
					for (int J=0; J<4; ++J)
					{
						const FVector P=V*Beam+X*(.149*J-.166);
						Module(P,J%2?0:2);
						if (J<N-1) { Block(1,P-Z*.062,{.11,.08,.025}); Module(P-Z*.128,0); }
					}
				}
				else if (Kit==0)
				{
					Module(V*Beam+X*.26,0);
					if (N==3)
					{
						// A second pressure hull sits above each short weapons rack.
						const FVector Deck=V*Beam-X*.084;
						Girder(Deck,Deck+Z*.158,X*.036,3);
						Module(Deck+Z*.158,2);
						Block(1,Deck+Z*.221,{.076,.089,.017});
						Girder(Deck+Z*.158,Deck+Z*.158-V*(Beam-.007),X*.025,3);
						if (S>0.) { Block(1,-X*.084+Z*.158,{.086,.039,.044}); }
						Spar(0,Deck-X*.063+Z*.158,Deck-X*.194+Z*.158,.043);
						Drive(Deck-X*.194+Z*.158,.043);
					}
					for (int J=0; J<N; ++J)
					{
						const FVector P=V*(Beam+.036*J)-X*.158;
						Spar(0,P,P+X*(.39-.045*J),.028);
						Spar(-1,P+X*(.39-.045*J),P+X*(.401-.045*J),.019);
					}
				}
				else
				{
					Girder(V*Beam,V*.396,X*.034,5);
					Module(V*.362,2);
					for (int J=-2; J<=2; ++J)
					{
						const FVector A=V*.36+X*.025*J;
						Spar(1,A,A+Z*(.174-.023*FMath::Abs(J)),.006);
						Spar(-1,A+Z*(.174-.023*FMath::Abs(J)),A+Z*(.189-.023*FMath::Abs(J)),.007);
					}
				}
			}
		}

		void Kestra(int Kit,bool Orbital,FRandomStream& R)
		{
			// A counterweight on the short side balances the long sail and its drive.
			const FVector V=Y*(Id.Hook<0?-1.:1.)*((uint32(Seed)/3)%2?-1.:1.);
			const double Sweep=R.FRandRange(.16,.31);
			if (Orbital)
			{
				const FVector C=-X*.209;
				Shell(0,C-Z*.354,C+Z*.349,.125,.125);
				Spar(1,C+Z*.26,C+Z*.34,.042);
				for (int J=0; J<12; ++J)
				{
					const double A=2.*PI*J/12;
					const FVector U(FMath::Cos(A),FMath::Sin(A),0);
					Spar(2,C+U*.117-Z*.149,C+U*.117+Z*.149,.009);
					Porthole(C+U*.107+Z*.104,C+U*.13+Z*.104,.005);
				}
				Crest(C+Z*.348,.061);
				for (int J=-2; J<=2; ++J)
				{
					const FVector P=C+Z*(.074*J);
					Rim(P,.144-.012*FMath::Abs(J),.026,J==1?2:0);
					Rim(P+Z*.019,.148-.012*FMath::Abs(J),.006,-1);
				}
				Shell(2,-X*.49,X*.489,.053,.045);
				for (int J=0; J<4+Kit; ++J)
				{
					const FVector A=X*(.072+.066*J);
					const double F=1.-J*.13;
					const FVector Tip=A+V*F*.439+Z*F*Sweep-X*.122;
					Shell(0,A-V*.03,Tip,.058,.025);
					Shell(2,A+Z*.024,Tip+Z*.007,.017,.013);
					Spar(2,A-X*.047,Tip,.007);
					Spar(-1,A-X*.048,Tip-X*.003,.004);
					Spar(-1,Tip,Tip-V*.028,.006);
					Spar(-1,A-V*.112,A-V*.116,.036);
					Spar(1,A,A-V*.111,.028);
					Spar(2,A-V*.098,A-V*.126,.035);
					Spar(-1,A-V*.126,A-V*.131,.021);
					Ports(A+Z*.044,Z,X,5);
				}
				Shell(0,C,C-V*.289-Z*.18,.069,.061);
				Shell(2,C-V*.221-Z*.27,C-V*.221+Z*.073,.061,.052);
				return;
			}
			Shell(0,-X*.482,X*.5,.076,.084);
			Drive(-X*.482,.061);
			Shell(2,-X*.134+Z*.066,X*.245+Z*.081,.062,.039);
			Bridge();
			const FVector Tail=-X*.405+V*(.105+.044*Kit+.62*Sweep);
			Shell(1,Tail,X*.284,.093,.048);
			Shell(0,Tail,Tail+X*(.39+Sweep),.069,.075);
			Drive(Tail,.06);
			for (int J=0; J<3+Kit; ++J)
			{
				const FVector Start=X*(.287-.087*J);
				const FVector Tip=Tail+X*(.069+.058*J)+V*(.088-.018*J)+Z*J*.021;
				Shell(J==1?2:0,Start,Tip,.061,.032);
				Spar(-1,Tip,Tip+X*.032,.005);
				const FVector Band=FMath::Lerp(Start,Tip,.41);
				const FVector Direction=(Tip-Start).GetSafeNormal();
				Spar(-1,Band-Direction*.004,Band+Direction*.004,.033);
			}
			const FVector Balance=X*.193-V*(.129+.033*Kit);
			Shell(2,-X*.146,Balance,.043,.051);
			Shell(0,Balance-X*.122,Balance+X*.211,.077,.074);
			for (int J=-1; J<=1; ++J)
			{
				const FVector P=Balance+X*.031*J;
				Spar(J==0?-1:2,P,P+X*.012,.078);
			}
			for (double S : {-1.,1.}) { Ports(X*.012+Y*S*.074,Y*S,X,9); }
			if (Kit==0)
			{
				Shell(2,-X*.284,X*.019+Z*Sweep,.036,.024);
				Shell(0,-X*.216+V*.037,X*.019+Z*Sweep,.067,.018);
			}
			else if (Kit==1)
			{
				for (int J=0; J<4; ++J)
				{
					const FVector P=-X*(.023+.09*J)-V*.057;
					Shell(2,P+Z*.026,P-V*(.24-.028*J)-Z*.112,.054,.051);
				}
			}
			else
			{
				const FVector C=Tail+X*.26+Z*.154;
				Spar(1,C-Z*.161,C,.023);
				Race(C,.122,.014,FQuat(X,.52),Id.Arms*2);
				Spar(2,C-X*.121,C+X*.121,.008);
			}
		}

		bool NewFamily(int Kit,bool Orbital)
		{
			FRandomStream R(Seed);
			switch (Id.Family)
			{
			case 3: Prism(Kit,Orbital,R); break;
			case 4: Foundry(Kit,Orbital,R); break;
			case 5: Kestra(Kit,Orbital,R); break;
			default: return false;
			}
			return true;
		}

		void Ship()
		{
			const int32 Kit=uint32(Seed)%3;
			if (NewFamily(Kit,false)) { return; }
			const double B=(.174+.043*Kit)*Id.Width;
			const double Ht=Id.Family==1?.089:.074;
			Shell(0,-X*.482,X*.5,.105*Id.Width,Ht);
			Drive(-X*.482,.053);
			Bridge();
			if (Kit==2 && Id.Family!=2) { SurveyArray(); }
			Shell(1,-X*.205+Z*.043,X*.319+Z*.052,.076,.058);
			Shell(2,-X*.16+Z*.065,X*.284+Z*.075,.063,.047);
			Shell(0,-X*.074+Z*.084,X*.225+Z*.09,.052,.038);
			for (int I=0; I<Id.Arms; ++I)
			{
				const double At=-.28+.025*I;
				Spar(I%3==0?2:1,X*At,X*(At+.011),Ht+.011);
			}
			if (Id.Family==0) { HaloDrive(Kit,B); }
			for (double Sign : {-1.,1.})
			{
				const FVector V=Y*Sign;
				const FVector Root=V*B;
				if (Id.Family==1) { BastionWing(Kit,V,B); }
				if (Id.Family==2) { BloomWing(Kit,V,B); }
				if (Id.Family==0 || Kit==0 || (Kit==2 && Id.Family==1)) { Equipment(Kit,V,B); }
				Shell(1,V*.023+X*.064,Root-X*.175,.054,.041);
				const FVector Tail=Root-X*(.303+.059*Kit);
				Shell(0,Tail,Root+X*(Id.Family==1?.31:.171),.055,.052);
				Drive(Tail,.037);
				Spar(2,Tail+X*.092,Tail+X*.119,.056);
				Spar(-1,Tail+X*.12,Tail+X*.13,.055);
				for (int I=0; I<Id.Arms; ++I)
				{
					const FVector P=V*.069+Z*.038+X*(.035+I*.021);
					Porthole(P-V*.015,P+V*.032,.004);
				}
				Spar(-1,Root+Z*.049-X*.136,Root+Z*.049-X*.035,.005);
			}
		}

		void HaloStation(int Kit)
		{
			const double Tilt=.49+.095*Kit;
			Shell(1,-Z*.354,Z*.292,.073,.073);
			Shell(0,-Z*.231,Z*.213,.142,.142);
			Shell(2,Z*.115,Z*.318,.087,.087);
			Crest(Z*.322,.067);
			Race({},.431,.032,FQuat::Identity,Id.Arms*5);
			for (double S : {-1.,1.})
			{
				const FQuat Q(X,Tilt*S);
				const FVector Hub=Z*(S*.082);
				Race(Hub,.302,.021,Q,Id.Arms*3);
				for (int J=0; J<4; ++J)
				{
					const FVector U=Q.RotateVector(J==0?X:J==1?Y:J==2?-X:-Y);
					Shell(2,Hub,Hub+U*.314,.017,.019);
				}
				Rim(Z*(S*.117),.125,.018,2);
				Rim(Z*(S*.135),.12,.008,-1);
			}
			for (int I=0; I<Id.Arms; ++I)
			{
				const double A=2.*PI*I/Id.Arms;
				const FVector U(FMath::Cos(A),FMath::Sin(A),0),V(-U.Y,U.X,0);
				const FVector C=U*.384;
				Shell(0,U*.061,C+U*.049,.04,.023);
				Spar(2,-Z*.191,C-Z*.039,.008);
				Shell(0,C-Z*.122,C+Z*.129,.084,.084);
				Habitat(C,U,V,.119,I);
			}
		}

		void BastionStation(int Kit)
		{
			// Parallel gantries, with a clear approach between the forward ends.
			Block(1,-X*.167,{.203,.62,.107});
			Block(0,-X*.168+Z*.055,{.162,.321,.083});
			Block(0,-X*.18+Z*.152,{.12,.145,.152});
			Block(2,-X*.18+Z*.22,{.138,.156,.021});
			Crest(-X*.18+Z*.24,.062);
			const int Bays=4+Kit;
			for (double S : {-1.,1.})
			{
				const FVector V=Y*S,C=V*.221;
				Block(1,C,{.987,.106,.113});
				Block(2,C-Z*.038,{.995,.115,.015});
				Block(-1,C-V*.056,{.965,.008,.006});
				Block(0,C+X*.41,{.167,.154,.159});
				Block(1,C+X*.492,{.014,.118,.115});
				Block(-1,C+X*.499,{.003,.08,.077});
				Block(1,C+X*.502,{.005,.074,.069});
				for (int J=0; J<Bays; ++J)
				{
					const double T=double(J)/(Bays-1);
					const FVector P=C+X*(-.396+.657*T);
					const double Height=(J%2==0?.203:.119)+.036*(1.-T);
					Block(0,P,{.112,.181,.159});
					Block(1,P+Z*Height*.5,{.086,.107,Height});
					Block(0,P+Z*Height,{.102,.148,.04});
					Block(2,P+Z*(Height-.026),{.099,.14,.012});
					for (double Side : {-1.,1.})
					{
						Block(-1,P+Z*(Height-.025)+V*.071+X*(Side*.033),{.024,.005,.004});
					}
					for (int K=0; K<5; ++K)
					{
						Block(-2,P+Z*(Height+.002)+X*(K*.018-.036)+V*.075,{.009,.004,.008},V);
					}
					const FVector Hook=P+Z*Height-V*.139;
					Block(2,Hook+V*.044,{.032,.162,.018});
					// Preserve the approach envelope even under the lowest crossbeam.
					const FVector Hoist=Hook-V*.031-Z*FMath::Min(.064,Height-.081);
					Spar(1,Hook-V*.031,Hoist,.005);
					Block(-1,Hoist,{.017,.018,.012});
					Spar(2,P+V*.038+Z*.029,P+V*.167-Z*.099,.014);
					Spar(0,P+V*.161-Z*.163,P+V*.161+Z*.028,.048);
					Spar(1,P+V*.161-Z*.08,P+V*.161-Z*.06,.051);
					Spar(2,P+V*.161-Z*.025,P+V*.161-Z*.014,.051);
					Block(1,P+V*.092,{.081,.014,.09});
					Block(-1,P+V*.101,{.062,.008,.048});
					Block(1,P+V*.106,{.058,.006,.043});
					if (J>0)
					{
						const FVector Last=P-X*(.657/(Bays-1));
						Spar(2,Last-Z*.059,P-Z*.145,.009);
						Spar(2,Last-Z*.145,P-Z*.059,.009);
					}
					Block(0,P-Z*.107,{.043,.071,.106});
				}
			}
		}

		void BloomStation(int Kit)
		{
			// Curving branches terminate in luminous calyces. Lower buds
			// alternate with the upper canopy to preserve clearances.
			Shell(0,-Z*.413,Z*.315,.109,.109);
			Shell(2,Z*.123,Z*.324,.075,.075);
			Crest(Z*.309,.056);
			for (int I=0; I<Id.Arms; ++I)
			{
				const double A=2.*PI*I/Id.Arms;
				const FVector U(FMath::Cos(A),FMath::Sin(A),0),V(-U.Y,U.X,0);
				const double Rise=(I%2?-.111:.071)+Kit*.017;
				const FVector Start=-Z*.149+U*.023;
				const FVector Bend=U*.229+V*.115+Z*(Rise-.024);
				const FVector C=U*.396+Z*Rise;
				Shell(0,Start,Bend+U*.069,.069,.044);
				Shell(0,Bend-U*.068,C+U*.041,.064,.047);
				Shell(2,Bend-U*.021,C+Z*.032,.027,.021);
				const FVector Tip=U*.291+V*.098+Z*(Rise+.174);
				Shell(0,U*.037+Z*.144,Tip,.087,.032);
				Shell(2,U*.055+Z*.172,Tip+Z*.009,.024,.014);
				Vein(U*.055+Z*.172,Tip+Z*.009,.014,1.);
				Spar(-1,Tip,Tip-U*.034,.007);
				Shell(0,C-U*.105,C+U*.079,.065,.068);
				Spar(1,C+U*.044,C+U*.072,.044);
				Spar(-1,C+U*.071,C+U*.076,.035);
				Spar(1,C+U*.075,C+U*.078,.027);
				for (int J=0; J<6; ++J)
				{
					const double Angle=2.*PI*J/6.;
					const FVector D=V*FMath::Cos(Angle)+Z*FMath::Sin(Angle);
					const FVector Lip=C+U*.103+D*.063;
					Shell(J%2?2:0,C-U*.044+D*.043,Lip,.024,.027);
					Spar(-1,Lip,Lip-U*.024,.005);
					Spar(-2,C+D*.038,C+D*.073,.004);
				}
				const FVector Bud=U*.172+V*.052-Z*(I%2?.286:.208);
				Shell(2,Start+Z*.034,Bud,.026,.031);
				Shell(0,Bud+Z*.082,Bud-Z*.093,.046,.051);
				Spar(-1,Bud-Z*.07,Bud-Z*.094,.008);
				for (int J=0; J<6; ++J)
				{
					const double T=J*PI/3.;
					const FVector Out=U*FMath::Cos(T)+V*FMath::Sin(T);
					Porthole(Bud+Out*.033,Bud+Out*.05,.003);
				}
			}
		}

		void Station()
		{
			const int Kit=uint32(Seed)%3;
			if (NewFamily(Kit,true)) { return; }
			switch (Id.Family)
			{
			case 0: HaloStation(Kit); break;
			case 1: BastionStation(Kit); break;
			default: BloomStation(Kit); break;
			}
		}

	};

	// Ships and orbitals share a signal colour and cadence. Pick extremal
	// points on the completed skin so even asymmetric variants carry their
	// markers on real structure. Never spend the yard's layout RNG here.
	void Markers(int32 Key,int32 Seed,bool Station,const UDynamicMesh* Hull,double Size,TArray<FRunningLight>& Lights)
	{
		const auto Id=Identity(Key);
		const auto& Mesh=Hull->GetMeshRef();
		if (!Mesh.VertexCount()) { return; }
		const float Period[]={3.6f,2.4f,4.2f,3.1f,4.8f,2.8f};
		const int Count=Station ? Id.Arms : 4;
		const float Offset=float((uint32(Seed)*2654435761u)>>16)/65536.f;
		const bool Chase=Id.Family==2 || Id.Family==5;
		const FLinearColor Tint=Id.Family==4 ? Id.Trim : FMath::Lerp(Id.Light,Id.Ports,.13f);
		for (int I=0; I<Count; ++I)
		{
			const double Angle=2.*PI*I/Count;
			const FVector Axis(FMath::Cos(Angle),FMath::Sin(Angle),Station && I%2 ? -.26 : .26);
			FVector Tip=FVector::ZeroVector;
			double Best=-TNumericLimits<double>::Max();
			for (int32 Vertex : Mesh.VertexIndicesItr())
			{
				const FVector P=Mesh.GetVertex(Vertex);
				const double Depth=P.Dot(Axis);
				if (Depth>Best) { Best=Depth; Tip=P; }
			}
			if (Lights.ContainsByPredicate([&](const FRunningLight& Other)
				{ return FVector::DistSquared(Other.LocalPosition,Tip)<FMath::Square(Size*.025); })) { continue; }
			const bool Fixed=(I%2==0 && !Chase);
			const bool DoubleFlash=Id.Family==1 || Id.Family==3;
			const auto Mode=Fixed ? ERunningLightMode::Steady :
				DoubleFlash ? ERunningLightMode::Strobe : ERunningLightMode::Blink;
			const float Phase=FMath::Frac(Offset+(Chase ? float(I)/Count : 0.f));
			Lights.Emplace(Tip,Fixed ? Id.Ports : Tint,Mode,Period[Id.Family],Phase,float(Size*.00053),1.85f);
		}
	}

	void Build(ASpaceVessel& Vessel,bool Station,UDynamicMesh* Hull,UDynamicMesh* Cool,UDynamicMesh* Warm)
	{
		TGuardValue<int32> Guard(CurrentMaterialID(),0);
		const auto Id=Identity(Vessel.CivilizationSeed);
		Vessel.HullColor=Id.Body;
		Vessel.HullAccentColors={FLinearColor(.036f,.051f,.079f),Id.Trim};
		Vessel.GlowColor=Id.Light;
		Vessel.WarmGlowColor=Id.Ports;
		Vessel.HullMetallic=Id.Family==2?.19f:.48f;
		Vessel.HullRoughness=Id.Family==1 || Id.Family==4?.49f:Id.Family==3?.19f:.34f;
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
	TestEqual(TEXT("constructed"),FamilyIndex(WorldKey(Civ,17)),1);
	for (int32 J=0; J<3; ++J)
	{
		TestEqual(TEXT("new starfaring family"),FamilyIndex(WorldKey(Civ,10+2*J)),3+J);
	}
	Civ.Organic=.91f;
	TestEqual(TEXT("organic"),FamilyIndex(WorldKey(Civ,15)),2);
	Civ.Species=TEXT("Vela");
	auto CheckLocal=[&](int32 Family)
	{
		const int32 Station=WorldKey(Civ,172);
		TestEqual(TEXT("architecture selects family"),FamilyIndex(Station),Family);
		TestEqual(TEXT("same people across traffic seeds"),WorldKey(Civ,734),Station);
		TestEqual(TEXT("local contact matches orbital"),ContactKey(TEXT("vela"),&Civ),Station);
	};
	CheckLocal(2);
	Civ.Organic=0.f;
	Civ.Figure=ETownFigure::Hex;
	CheckLocal(3);
	Civ.Figure=ETownFigure::Rings;
	CheckLocal(0);
	Civ.Massing=EMassing::Stacked;
	CheckLocal(4);
	Civ.Massing=EMassing::Hanging;
	CheckLocal(5);
	Civ.Massing=EMassing::Buried;
	CheckLocal(1);
	TestEqual(TEXT("unrelated contact"),ContactKey(TEXT("Other"),&Civ),ContactKey(TEXT("Other")));
	Civ.bColonists=true;
	TestEqual(TEXT("colonist fallback"),ContactKey(TEXT("Vela"),&Civ),ContactKey(TEXT("Vela")));
	TestEqual(TEXT("colony"),WorldKey(Civ,15),0);
	TestEqual(TEXT("contact key"),ContactKey(TEXT("Vela")),ContactKey(TEXT("vela")));
	for (int32 J=0; J<3; ++J)
	{
		TestEqual(TEXT("legacy key"),FamilyIndex(42+J),J);
		TestEqual(TEXT("new key"),FamilyIndex(-45-J),J+3);
	}
	for (int32 Key : {42,43,44,-45,-46,-47,-17})
	{
		const auto Id=Identity(Key);
		TestTrue(TEXT("repeat identity"),Id.Light==Identity(Key).Light && Id.Arms==Identity(Key).Arms && Id.Hook==Identity(Key).Hook);
		// Compare topology and positions for two escorts at the same length.
		uint32 Escort=0;
		const int32 Samples[]={66,67,68,69,70,71,81,66};
		for (int32 I=0; I<(Id.Family>=3?8:6); ++I)
		{
			const bool Orbital=I>=3 && I<=5;
			TGuardValue<int32> Restore(SlonkMesh::CurrentMaterialID(),0);
			FYard Yard{Id,Samples[I],36000.,NewObject<UDynamicMesh>(),NewObject<UDynamicMesh>(),NewObject<UDynamicMesh>()};
			if (Orbital) { Yard.Station(); } else { Yard.Ship(); }
			TArray<FRunningLight> Lamps;
			Markers(Key,Samples[I],Orbital,Yard.H,Yard.L,Lamps);
			TestTrue(TEXT("perimeter markers"),Lamps.Num()>=3 && Lamps.Num()<=(Orbital ? Id.Arms : 4));
			for (int32 J=0; J<Lamps.Num(); ++J)
			{
				const auto& Lamp=Lamps[J];
				TestTrue(TEXT("valid signal timing"),Lamp.Phase>=0.f && Lamp.Phase<1.f && Lamp.Period>1.f);
				for (int32 K=0; K<J; ++K)
				{
					TestTrue(TEXT("distinct fittings"),FVector::Distance(Lamp.LocalPosition,Lamps[K].LocalPosition)>=Yard.L*.025);
				}
			}
			if (Id.Family>=3 && (I==0 || I>=6))
			{
				const auto& HullMesh=Yard.H->GetMeshRef();
				uint32 Signature=HullMesh.TriangleCount();
				for (int32 V : HullMesh.VertexIndicesItr())
				{
					Signature=HashCombineFast(Signature,GetTypeHash(HullMesh.GetVertex(V)));
				}
				if (I==0) { Escort=Signature; }
				else { TestEqual(TEXT("variant changes and seed replay"),Signature==Escort,I==7); }
			}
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
			const auto Glazing=SlonkGlass::Fit(Yard.W->GetMeshRef(),Yard.H->GetMeshRef(),Yard.L);
			TestEqual(TEXT("windows that look inward"),Glazing.Turned,0);
			TestEqual(TEXT("windows set in nothing"),Glazing.Loose,0);
			if (Orbital)
			{
				if (Id.Family==0)
				{
					TestTrue(TEXT("Halo outer ring"),Bounds.GetSize().Y>.9 && Bounds.Min.Z<-.33);
				}
				else if (Id.Family==1)
				{
					// Conservative clearance check through the forward end of the yard.
					const FBox Approach(FVector(-.05,-.095,-.06),FVector(.55,.095,.06));
					int32 Blockers=0;
					for (auto* Part : {Yard.H,Yard.G,Yard.W})
					{
						const auto& Mesh=Part->GetMeshRef();
						for (int32 T : Mesh.TriangleIndicesItr())
						{
							const auto Tri=Mesh.GetTriangle(T);
							FBox BoxBounds(ForceInit);
							for (int J=0; J<3; ++J) { BoxBounds+=Mesh.GetVertex(Tri[J])/Yard.L; }
							if (Approach.Intersect(BoxBounds)) { ++Blockers; }
						}
					}
					TestEqual(TEXT("Bastion forward channel"),Blockers,0);
				}
				else if (Id.Family==2)
				{
					TestTrue(TEXT("Bloom hanging buds"),Bounds.Min.Z<-.37 && Bounds.Max.Z>.28);
				}
			}
			else if (Id.Family==0 && I==1)
			{
				TestTrue(TEXT("Halo cargo drive clearance"),Bounds.GetSize().Z>.58);
			}
			else if (Id.Family==2 && I==0)
			{
				TestTrue(TEXT("Bloom swept span"),Bounds.GetSize().Y>.78);
			}
			TestTrue(TEXT("nominal scale"),FMath::Abs(Bounds.GetSize().X-1.)<(Orbital?.07:.003));
		}
	}
	return true;
}
#endif
